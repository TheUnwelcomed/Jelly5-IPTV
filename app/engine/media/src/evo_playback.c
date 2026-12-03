/*
 * evo_playback.c — the playback session: video decode/pace/present loop, the
 * media clock, the video thread. Track A step A7 of
 * docs/modularisation-plan.md §5.
 *
 * prospero_media_clock_seconds, present_pp_frame, convert_frame_via_sws,
 * prospero_video_queue_drain_nonkey, decode_next_video_frame and
 * video_decode_thread_func are lifted verbatim from main.c. The A/V-sync
 * pacing block inside decode_next_video_frame is unchanged.
 */
#include "evo_playback.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <libavcodec/avcodec.h>   /* JELLY5_HWWATCH_V5: FF_THREAD_* */
#include <libavformat/avformat.h>
#include <libavutil/cpu.h>     /* JELLY5_HWWATCH_V5: av_cpu_count */
#include <libavutil/frame.h>
#include <libavutil/mathematics.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>

#include "pp_playback.h"
#include "pp_frame.h"
#include "pp_stage_breadcrumb.h"

#include "evo_vdec.h"
#include "evo_packet_queue.h"
#include "evo_demux.h"
#include "evo_audio_out.h"
#include "evo_direct_mem.h"
#include "evo_boot_trace.h"   /* JELLY5_AVLATE_V1: one line per catch-up */
#include "evo_late_skip.h"    /* JELLY5_AVLATE_V3: the decision itself */

#ifndef SCREEN_PLAYER
#define SCREEN_PLAYER 2
#endif

#define WIDTH  1920
#define HEIGHT 1080

/* ---------------------------------------------------------------------------
 * TRANSITIONAL: state still owned by main.c. Replaced by evo_pb_*() at A8.
 * ------------------------------------------------------------------------ */
extern int                 player_paused;
extern int                 screen;
extern double              media_duration_sec;
extern int                 playback_profile;
/* Start-of-stream pre-buffer hold - see the note in Bridge.cpp. */
extern volatile int        pb_prebuffer_hold;
extern volatile int        pb_scrub_hold;
extern int                 nuvio_stream_live;   /* evo_stream_io.c: the player opened a Live TV channel */
extern struct SwsContext  *play_sws;
extern AVFormatContext    *play_fmt;

extern evo_vdec           *g_vdec;   /* the live video decoder (A6, owned by main.c) */
extern int                 g_vdec_force_ffmpeg;   /* JELLY5_HWWATCH_V5: the software decoder from here on */
extern pp_playback         g_pp_pb;
extern int                 g_first_frame_bc_done;

extern int       dbg_video_frames;
extern int       dbg_video_thread_alive;
extern int       dbg_swaps;
extern long long dbg_last_pts;
extern int       perf_decode_frames;

long long      now_ms(void);
void           toast(const char *title, const char *msg);
pp_aspect_mode prospero_view_mode_to_aspect(void);

/* ---------------------------------------------------------------------------
 * Playback session state (exported via evo_playback.h).
 * ------------------------------------------------------------------------ */
double first_video_pts_seconds = -1.0;
double video_clock_seconds = 0.0;
/* JELLY5_AVLATE_V1: pictures not shown because they were late against the sound */
volatile long long video_late_skips = 0;
/* JELLY5_AVLATE_V3: what the late-picture skip remembers between pictures (the video
 * thread only). Starts as evo_late_skip_reset() leaves it. */
static evo_late_skip g_late_skip = {
    .late_since = -1.0, .last_step = -1.0, .pts0 = INT64_MIN,
    .quiet_s = EVO_LATE_SKIP_QUIET_S, .shift_mark = -1,
};
/* JELLY5_AVDIAG_V2: the late-picture skip's switch: Settings, Direkte-TV, "Hopp over
 * sene bilder" (set at each playback start), in every build since the row moved there
 * (6af06e5; before, a diagnostic build's only). 0 off; 1 live TV only, as without the
 * switch; 2 every stream, films and episodes too. The log says which at each open and
 * seek, and the line every 5 s shows lateskip=...(off) where it does not act. */
static volatile int g_late_skip_mode = 1;

/* JELLY5_AVLATE_V4: the skip is for live TV. A channel's picture settles
 * behind the sound after a reconnect, a rebuffer or a provider's pause, and
 * nothing else brings it back. A film or an episode is not like that, and a
 * decoder that cannot keep up (AV1 on the CPU, heavy 4K) is a film's case. So
 * the skip acts only on a stream the player opened as live (nuvio_stream_live:
 * Jellyfin's IsInfiniteStream or a LiveStreamId; a recording still being made
 * plays as a title, so it is not live here). */
static int late_skip_applies(void)
{
    if (g_late_skip_mode == 0)   /* JELLY5_AVDIAG_V2: the switch */
        return 0;
    if (g_late_skip_mode == 2)
        return 1;
    return nuvio_stream_live != 0;
}
/* Keyframes handed to the decoder: a silent hardware decoder that has not
 * been given one yet is waiting, not broken. */
volatile long long video_keys_sent = 0;
/* JELLY5_HWWATCH_V2: ...and refused. One that refuses them is not waiting. */
volatile long long video_keys_refused = 0;
double video_fps = 60.0;
int    video_decode_ready = 0;
int    video_decode_done = 0;

/* Sustained decoder failure. The decode loop keeps feeding packets to a
 * decoder that returns fatal on every receive; the state corrupts (POC errors)
 * and it eventually faults. Instead: count the streak, and once it is clearly
 * not recoverable, raise this flag so main.c ends playback with a toast rather
 * than crashing. Reset per open in start_video_playback.
 *
 * NOTE: this fires for the hardware (sceVideodec2) backend too, so the toast
 * must not say "software". A stream whose SPS/PPS the HW decoder rejects after
 * a seek is the common trigger (#57). */
int    g_pb_decode_fatal = 0;
static int s_vdec_fatal_streak = 0;
#define EVO_VDEC_FATAL_STREAK_LIMIT 16
int evo_pb_decode_fatal(void) { return g_pb_decode_fatal; }

/* Clear the fatal state AND the streak counter. start_video_playback() calls
 * this on every (re)open — clearing only g_pb_decode_fatal leaves the streak
 * latched at the limit, so the first transient fatal after a reopen (e.g. the
 * FFmpeg-fallback reopen for #57) would re-trip it immediately. */
void evo_pb_live_guards_reset(void);

void evo_pb_reset_decode_fatal(void)
{
    g_pb_decode_fatal   = 0;
    s_vdec_fatal_streak = 0;
    evo_pb_live_guards_reset();   /* JELLY5_SPLICE_V1: every (re)open */
}

#ifdef EVO_APP_MODULE
extern void pp_stage_bc(const char *stage_id, const char *detail);
#endif

static void note_vdec_result(int fatal)
{
    if (!fatal) {
        s_vdec_fatal_streak = 0;
        return;
    }
    if (++s_vdec_fatal_streak < EVO_VDEC_FATAL_STREAK_LIMIT || g_pb_decode_fatal)
        return;
    g_pb_decode_fatal = 1;
    video_decode_done = 1;   /* stop the demux/decode loop */
#ifdef EVO_APP_MODULE
    pp_stage_bc("P8_VDEC_FATAL", "decode failed repeatedly - ending playback");
#endif
    toast("PLAYBACK", "Video decode failed - can't play this file");
}

extern volatile double evo_av_offset_s;   /* Jelly5: the audio delay (below) */
volatile int video_thread_running = 0;
pthread_t    video_thread;

/*
 * 1 while the decode thread is idling (paused / off-screen / not ready) and is
 * therefore NOT inside pp_playback_push_frame. Kept as a debug/diagnostic
 * signal; the VO reconfigure it used to guard (#32) went with the CPU present
 * path in GL-4.
 */
volatile int video_decode_parked = 1;
/* Set by a seek (evo_demux.c) for as long as it needs the decoder to itself:
 * the decode thread parks and stays out of evo_vdec_* until it clears. */
volatile int video_decode_hold = 0;

AVPacket *video_video_pending_pkt = NULL;
pthread_mutex_t video_frame_mutex = PTHREAD_MUTEX_INITIALIZER;

uint32_t *video_frame_pixels = NULL;   /* aliases into the ring; read by main.c's legacy renderers */
int video_frame_w = 0;
int video_frame_h = 0;
int video_frame_loaded = 0;

/*
 * Internal to convert_frame_via_sws — nothing outside touches the ring.
 *
 * #6: this is the exotic-pixel-format swscale fallback (evo_vdec_receive() == 2
 * or the product backend inactive) — the product path presents through
 * pp_playback's display model, not this ring. Backed by the evo_direct_mem
 * slab and grow-only: the buffers are (re)allocated only when a frame arrives
 * larger than the current slot size, so a seek or a same-resolution re-open
 * reuses them and playback never churns the heap. Count trimmed 8 -> 3
 * (VIDEO_ROTATE_BUFFERS) — enough for one presented + one just-written + one
 * in-flight without the legacy renderer tearing.
 */
static uint32_t *video_rotate_pixels[VIDEO_ROTATE_BUFFERS] = {0};
static size_t    video_rotate_slot_bytes = 0;
static int video_rotate_index = 0;

/*
 * The same ring, for the exotic-pixel-format fallback that still reaches the
 * screen. swscale brings anything the pipeline does not take natively - 4:2:2,
 * 4:4:4, 10-bit 4:4:4, GBRP, paletted - down to planar 4:2:0 at the source's
 * bit depth, which pp_frame does take.
 *
 * Three slots because pp_playback_push_frame BORROWS the planes rather than
 * copying them: one being displayed, one just written, one in flight.
 *
 * Plain malloc, NOT evo_direct_mem_alloc: evo_agc_blit_yuv stages a software
 * frame into the transient ring anyway, so these never need to be GPU-visible,
 * and direct memory is write-combined - the CPU reads it back at about
 * 50 MB/s. Allocated there first, the 10-bit planar UV-to-RG16 interleave took
 * 111 ms a frame and the clip ran at 8 fps.
 */
static uint8_t *video_sw420_buf[VIDEO_ROTATE_BUFFERS] = {0};
static size_t   video_sw420_slot_bytes = 0;
static int      video_sw420_index = 0;
static int      video_sw420_w = 0, video_sw420_h = 0, video_sw420_fmt = -1;
static struct SwsContext *video_sw420_sws = NULL;

/*
 * Jelly5: sets the ring outgrew (a stream that changes resolution mid-way, as
 * MPEG-2 4:2:2 broadcast recordings do SD <-> HD). pp_playback borrows the
 * planes and the render thread copies them after it lets go of the lock, so a
 * set is freed only once a newer one has taken over and the published frame
 * is not in it; the rest go when the file closes (evo_playback_release_sw_scaler).
 */
typedef struct sw420_retired {
    struct sw420_retired *next;
    uint8_t *buf[VIDEO_ROTATE_BUFFERS];
    size_t   slot_bytes;
} sw420_retired;
static sw420_retired *video_sw420_retired = NULL;

static void sw420_free_set(uint8_t **set)
{
    for (int i = 0; i < VIDEO_ROTATE_BUFFERS; i++) {
        free(set[i]);
        set[i] = NULL;
    }
}

static int sw420_set_holds(const sw420_retired *r, const uint8_t *p)
{
    for (int i = 0; p && i < VIDEO_ROTATE_BUFFERS; i++)
        if (r->buf[i] && p >= r->buf[i] && p < r->buf[i] + r->slot_bytes)
            return 1;
    return 0;
}

/* Frees the retired sets older than `keep` that the published frame is not in
 * (all of them with keep == NULL and the file closed). */
static void sw420_reap(const sw420_retired *keep, const uint8_t *shown)
{
    sw420_retired **pp = &video_sw420_retired;
    while (*pp) {
        sw420_retired *r = *pp;
        if (r != keep && !sw420_set_holds(r, shown)) {
            *pp = r->next;
            sw420_free_set(r->buf);
            free(r);
        } else {
            pp = &r->next;
        }
    }
}

static int present_pp_frame(const pp_frame *pf);
static int convert_frame_via_sws(AVFrame *frame);
static int convert_frame_to_pp420(AVFrame *frame, pp_frame *out);
static void prospero_video_queue_drain_nonkey(int max_packets);

double prospero_media_clock_seconds(void)
{
    double audio_rel = audio_clock_seconds;
    double video_rel = 0.0;

    if (first_video_pts_seconds >= 0.0)
        video_rel = video_clock_seconds - first_video_pts_seconds;
    else if (video_clock_seconds > 0.0)
        video_rel = video_clock_seconds;
    if (video_rel < 0.0)
        video_rel = 0.0;

    /*
     * Prefer audio when a playable track is open and the out clock has
     * started. Otherwise drive UI/resume from video so silent E-AC3
     * files still move the progress bar.
     */
    if (audio_stream_index >= 0 && audio_handle >= 1 && audio_rel >= 0.05)
        return audio_rel;
    return video_rel;
}


/*
 * present_pp_frame — job 4 of the old decode_next_video_frame (§5): hand a
 * decoded pp_frame to the product playback pipeline. The VO-ready gate and the
 * first-frame breadcrumb are kept verbatim from convert_frame_to_rgb().
 * Returns 1 when the frame was pushed, 0 when dropped (VO not ready).
 */
static int present_pp_frame(const pp_frame *pf)
{
    if (!g_first_frame_bc_done) {
        char d[80];
        snprintf(d, sizeof(d), "fmt=%d %ux%u", (int)pf->format, pf->width, pf->height);
        pp_stage_bc_checkpoint("009_FIRST_FRAME_ENTER", d);
        g_first_frame_bc_done = 1;
    }
    g_pp_pb.aspect = prospero_view_mode_to_aspect();
    g_pp_pb.stats.aspect = (int)g_pp_pb.aspect;
    pp_clock_set_speed(&g_pp_pb.clock, evo_audio_play_speed());   /* Jelly5: the picture keeps the sound's speed */
    (void)pp_playback_push_frame(&g_pp_pb, (pp_frame *)pf);
    video_frame_loaded = pp_playback_has_display(&g_pp_pb);
    return 1;
}

/*
 * convert_frame_via_sws — the legacy swscale RGBA path, used only when the
 * decoder hands back an exotic pixel format evo_vdec can't map to pp_frame
 * (evo_vdec_receive() == 2), or when the product backend is inactive. Verbatim
 * from the tail of the old convert_frame_to_rgb().
 */
static int convert_frame_via_sws(AVFrame *frame)
{
    if (!frame || frame->width <= 0 || frame->height <= 0) return 0;

    {
        static int s_sws_warned;
        if (!s_sws_warned) {
            const char *pn = av_get_pix_fmt_name((enum AVPixelFormat)frame->format);
            char msg[80];
            snprintf(msg, sizeof(msg), "slow path fmt=%s", pn ? pn : "?");
            toast("CONVERT", msg);
            s_sws_warned = 1;
        }
    }

    if (video_frame_w != frame->width || video_frame_h != frame->height || video_rotate_pixels[0] == NULL) {
        size_t need = (size_t)frame->width * (size_t)frame->height * 4u;

        pthread_mutex_lock(&video_frame_mutex);

        /* Grow-only: keep the existing slots when the new frame fits. */
        if (need > video_rotate_slot_bytes || video_rotate_pixels[0] == NULL) {
            for (int i = 0; i < VIDEO_ROTATE_BUFFERS; i++) {
                evo_direct_mem_free(video_rotate_pixels[i]);
                video_rotate_pixels[i] = NULL;
            }
            video_rotate_slot_bytes = 0;

            for (int i = 0; i < VIDEO_ROTATE_BUFFERS; i++) {
                video_rotate_pixels[i] = (uint32_t *)evo_direct_mem_alloc(need);
                if (!video_rotate_pixels[i]) {
                    for (int j = 0; j < i; j++) {
                        evo_direct_mem_free(video_rotate_pixels[j]);
                        video_rotate_pixels[j] = NULL;
                    }
                    video_frame_pixels = NULL;
                    video_frame_loaded = 0;
                    pthread_mutex_unlock(&video_frame_mutex);
                    return 0;
                }
            }
            video_rotate_slot_bytes = need;
        }

        video_frame_w = frame->width;
        video_frame_h = frame->height;
        video_rotate_index = 0;
        video_frame_loaded = 0;

        video_frame_pixels = video_rotate_pixels[0];
        pthread_mutex_unlock(&video_frame_mutex);
    }

    /* Jelly5: per frame (cached), not once: a stream that changes its size or
     * pixel format mid-way (a new SPS) otherwise read past the new frame's
     * planes with the first frame's geometry. */
    play_sws = sws_getCachedContext(
        play_sws,
        frame->width, frame->height, frame->format,
        frame->width, frame->height, AV_PIX_FMT_RGBA,
        SWS_BILINEAR, NULL, NULL, NULL
    );
    if (!play_sws) return 0;

    int write_index = (video_rotate_index + 1) % VIDEO_ROTATE_BUFFERS;

    uint8_t *dst_data[4] = {(uint8_t*)video_rotate_pixels[write_index], NULL, NULL, NULL};
    int dst_linesize[4] = {video_frame_w * 4, 0, 0, 0};

    sws_scale(play_sws, (const uint8_t * const*)frame->data,
              frame->linesize, 0, frame->height,
              dst_data, dst_linesize);

    pthread_mutex_lock(&video_frame_mutex);
    video_rotate_index = write_index;
    video_frame_pixels = video_rotate_pixels[video_rotate_index];
    video_frame_loaded = 1;
    dbg_swaps++;
    pthread_mutex_unlock(&video_frame_mutex);

    return 1;
}


/*
 * Exotic pixel format -> planar 4:2:0 the renderer can actually show.
 * From EVO Player 9354813.
 *
 * evo_vdec_receive() returns 2 for anything pp_map_avframe does not recognise:
 * the frame decoded fine, it just is not one of YUV420P / NV12 / YUV420P10LE.
 * That used to fall through to convert_frame_via_sws(), which writes RGBA into
 * video_frame_pixels - a buffer nothing has read since the CPU presentation
 * path was removed in GL-4/GL-6. So those files decoded at full speed, the
 * clock ran, the position advanced, and the screen stayed black. A 10-bit
 * 4:4:4 H.264 file (profile 244, yuv444p10le) is the case that found it.
 *
 * 10-bit sources stay 10-bit (PP_FRAME_YUV420P10); only chroma resolution is
 * lost, which beats showing nothing.
 */
static int convert_frame_to_pp420(AVFrame *frame, pp_frame *out)
{
    if (!frame || !out || frame->width <= 0 || frame->height <= 0)
        return 0;

    const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get((enum AVPixelFormat)frame->format);
    const int depth = desc ? desc->comp[0].depth : 8;
    const int ten = depth > 8;
    const int bpp = ten ? 2 : 1;
    const enum AVPixelFormat dst_fmt = ten ? AV_PIX_FMT_YUV420P10LE : AV_PIX_FMT_YUV420P;

    const int w = frame->width, h = frame->height;
    const int cw = (w + 1) / 2, ch = (h + 1) / 2;
    /* 64-byte rows: swscale's SIMD paths want the alignment, and the texture
     * descriptors take any pitch. */
    const int yp = ((w * bpp) + 63) & ~63;
    const int cp = ((cw * bpp) + 63) & ~63;
    const size_t need = (size_t)yp * (size_t)h + 2u * (size_t)cp * (size_t)ch;

    if (need > video_sw420_slot_bytes || !video_sw420_buf[0]) {
        /* Jelly5: the new set first, and the old one retired, never freed
         * here: the frame on screen may be in it (see sw420_retired). */
        uint8_t *fresh[VIDEO_ROTATE_BUFFERS] = {0};
        for (int i = 0; i < VIDEO_ROTATE_BUFFERS; i++) {
            fresh[i] = (uint8_t *)malloc(need);
            if (!fresh[i]) {
                sw420_free_set(fresh);
                return 0;
            }
        }
        sw420_retired *old = NULL;
        if (video_sw420_buf[0]) {
            old = (sw420_retired *)calloc(1, sizeof *old);
            if (!old) {
                sw420_free_set(fresh);
                return 0;
            }
            memcpy(old->buf, video_sw420_buf, sizeof old->buf);
            old->slot_bytes = video_sw420_slot_bytes;
            old->next = video_sw420_retired;
            video_sw420_retired = old;
        }
        sw420_reap(old, pp_playback_shown_plane(&g_pp_pb));
        memcpy(video_sw420_buf, fresh, sizeof video_sw420_buf);
        video_sw420_slot_bytes = need;
        video_sw420_index = 0;
    }

    if (!video_sw420_sws || video_sw420_w != w || video_sw420_h != h ||
        video_sw420_fmt != frame->format) {
        if (video_sw420_sws)
            sws_freeContext(video_sw420_sws);
        video_sw420_sws = sws_getContext(w, h, (enum AVPixelFormat)frame->format,
                                         w, h, dst_fmt,
                                         SWS_BILINEAR, NULL, NULL, NULL);
        if (!video_sw420_sws)
            return 0;
        video_sw420_w = w;
        video_sw420_h = h;
        video_sw420_fmt = frame->format;
        {
            const char *sn = av_get_pix_fmt_name((enum AVPixelFormat)frame->format);
            const char *dn = av_get_pix_fmt_name(dst_fmt);
            char d[96];
            snprintf(d, sizeof d, "%s -> %s (not a native format)",
                     sn ? sn : "?", dn ? dn : "?");
            pp_stage_bc("SWSCALE_420", d);
        }
    }

    video_sw420_index = (video_sw420_index + 1) % VIDEO_ROTATE_BUFFERS;
    uint8_t *base = video_sw420_buf[video_sw420_index];
    uint8_t *dst_data[4] = { base,
                             base + (size_t)yp * (size_t)h,
                             base + (size_t)yp * (size_t)h + (size_t)cp * (size_t)ch,
                             NULL };
    int dst_linesize[4] = { yp, cp, cp, 0 };

    if (sws_scale(video_sw420_sws, (const uint8_t * const *)frame->data,
                  frame->linesize, 0, h, dst_data, dst_linesize) <= 0)
        return 0;

    /* pp_map_avframe already filled width/height/pts_us/color_trc before it
     * gave up on the format. */
    out->format = ten ? PP_FRAME_YUV420P10 : PP_FRAME_YUV420P;
    out->planes[0] = dst_data[0];
    out->planes[1] = dst_data[1];
    out->planes[2] = dst_data[2];
    out->strides[0] = yp;
    out->strides[1] = cp;
    out->strides[2] = cp;
    return 1;
}

/* Sized to the closed file's geometry, like play_sws. The plane ring stays:
 * it is grow-only, so a same-size re-open reuses it. */
void evo_playback_release_sw_scaler(void)
{
    if (video_sw420_sws) {
        sws_freeContext(video_sw420_sws);
        video_sw420_sws = NULL;
    }
    video_sw420_w = video_sw420_h = 0;
    video_sw420_fmt = -1;
    /* Jelly5: called once the file is closed (pp_playback_on_file_close), so
     * nothing shows a retired set any more. */
    sw420_reap(NULL, NULL);
}

static void prospero_video_queue_drain_nonkey(int max_packets)
{
    /*
     * Drop only non-keyframes so the decoder never waits on a full flush
     * (flush → freeze until next key every few seconds).
     */
    int n = 0;
    while (n < max_packets) {
        AVPacket *drop = packet_queue_pop(&video_packet_queue);
        if (!drop)
            break;
        if (drop->flags & AV_PKT_FLAG_KEY) {
            /* Put keyframe back as pending so we don't skip the GOP start */
            if (!video_video_pending_pkt)
                video_video_pending_pkt = drop;
            else
                av_packet_free(&drop);
            break;
        }
        av_packet_free(&drop);
        n++;
    }
}



/*
 * JELLY5_AVLATE_V6 (rule 7 in evo_late_skip.h): drop the queued pictures up to
 * the first keyframe at the sound, pts_us + behind_s, or no more than
 * EVO_LATE_SKIP_CUT_EARLY_S before it. The decode thread's own: it is the
 * queue's only consumer. Returns how many packets went (the one in hand
 * counted), -1 when no such keyframe is queued yet; *key_s, its pts in s.
 */
static int s_splice_wait;   /* JELLY5_SPLICE_V1, below */

static int video_cut_to_sound(int64_t pts_us, double behind_s, double *key_s)
{
    if (!play_fmt || video_stream_index < 0)
        return -1;
    const AVRational tb = play_fmt->streams[video_stream_index]->time_base;
    const int64_t want_us = pts_us + (int64_t)((behind_s - EVO_LATE_SKIP_CUT_EARLY_S) * 1000000.0);
    const int64_t min_pts = av_rescale_q(want_us, (AVRational){ 1, 1000000 }, tb);
    AVPacket *held = video_video_pending_pkt;
    if (held && (held->flags & AV_PKT_FLAG_KEY) && !(held->flags & AV_PKT_FLAG_CORRUPT) &&
        held->pts != AV_NOPTS_VALUE && held->pts >= min_pts) {
        *key_s = (double)held->pts * av_q2d(tb);
        return 0;
    }
    int64_t key_pts = AV_NOPTS_VALUE;
    const int at = packet_queue_find_key(&video_packet_queue, min_pts, &key_pts);
    if (at < 0)
        return -1;
    int dropped = at;
    if (held) {
        av_packet_free(&video_video_pending_pkt);
        dropped++;
    }
    packet_queue_drop_front(&video_packet_queue, at);
    s_splice_wait = 0;   /* it lands on a keyframe */
    *key_s = (double)key_pts * av_q2d(tb);
    return dropped;
}

/*
 * JELLY5_SPLICE_V1. A reconnect starts a live stream over at the server's live
 * point, in the middle of a group of pictures: what comes before the next
 * keyframe refers to pictures the decoder never had. FFmpeg's decoder makes
 * damaged pictures of them ("co located POCs unavailable"), and twice on Live
 * TV (2026-11-29, 1080p60 H.264) the hardware decoder refused every packet
 * from such a splice on (JELLY5_HWWATCH_V2). So from the packet the demuxer
 * marked (EVO_PKT_FLAG_SPLICE) the decoder is given nothing until a whole
 * keyframe: the picture holds instead, no longer than that group would have
 * shown. At most SPLICE_WAIT_MAX_S of the stream, or SPLICE_WAIT_MAX_PACKETS
 * without timestamps: a stream that does not mark its keyframes is fed on as
 * before. A packet marked corrupt only, with no reconnect, is fed as before.
 * Only where the late-picture skip acts (live TV; its Settings switch in a
 * diagnostic build).
 */
#define SPLICE_WAIT_MAX_S       3.0
#define SPLICE_WAIT_MAX_PACKETS 240
static int     s_splice_dropped;
static const char *s_splice_cause = "a reconnect";   /* JELLY5_HWWATCH_V5: or the decoder switch */
static int64_t s_splice_from = AV_NOPTS_VALUE;   /* the stream's time base */
static int64_t s_splice_last = AV_NOPTS_VALUE;

/* 1: drop `p` (the next video packet for the decoder) */
static int splice_drop(const AVPacket *p)
{
    const int key = (p->flags & AV_PKT_FLAG_KEY) && !(p->flags & AV_PKT_FLAG_CORRUPT);
    const int64_t at = p->dts != AV_NOPTS_VALUE ? p->dts : p->pts;
    if (!s_splice_wait) {
        if (!(p->flags & EVO_PKT_FLAG_SPLICE) || key || !late_skip_applies())
            return 0;
        s_splice_wait = 1;
        s_splice_dropped = 0;
        s_splice_from = s_splice_last = at;
    } else {
        double span = 0.0;
        if (at != AV_NOPTS_VALUE && s_splice_last != AV_NOPTS_VALUE && play_fmt && video_stream_index >= 0) {
            const double tb = av_q2d(play_fmt->streams[video_stream_index]->time_base);
            /* the splice may jump the timestamps too: a jump is not time waited */
            const double step = (double)(at - s_splice_last) * tb;
            if (step > 1.0 || step < -1.0)
                s_splice_from += at - s_splice_last;
            span = (double)(at - s_splice_from) * tb;
        }
        if (at != AV_NOPTS_VALUE)
            s_splice_last = at;
        if (key || s_splice_dropped >= SPLICE_WAIT_MAX_PACKETS || span > SPLICE_WAIT_MAX_S) {
            evo_bt("nuvio: stream spliced by %s - %d packet(s) dropped %s", s_splice_cause, s_splice_dropped,
                   key ? "up to the next keyframe" : "with no keyframe in sight, fed on");
            s_splice_wait = 0;
            return 0;
        }
    }
    s_splice_dropped++;
    return 1;
}

/* A new stream or a seek: nothing waits for a keyframe (the decoder starts at one). */
void evo_pb_live_guards_reset(void)
{
    s_splice_wait = 0;
    s_splice_dropped = 0;
    s_splice_cause = "a reconnect";
    s_splice_from = s_splice_last = AV_NOPTS_VALUE;
}

/*
 * JELLY5_HWWATCH_V5: the hardware decoder gave up on a live channel, and the
 * software decoder takes over where the stream is, instead of the channel
 * being reopened on it. The reopen joined the channel again where it aired,
 * with nothing to show for 3 to 11 s, and lost what the player held (Cartoon
 * Network: 6.6 s on 2026-11-30). Here the sound plays on, the queued packets
 * stay, and the picture holds until the first keyframe in them. The player's
 * watchdog asks (evo_pb_video_to_software, any thread); the decode thread does
 * it between pictures, as the decoder's only user. The hardware decoder is
 * closed with the playback, not now: the picture on screen can still be its
 * memory, and another thread may hold the pointer it read.
 */
static volatile int s_sw_wanted = 0;
static volatile int s_sw_result = 0;   /* 1: done; -1: the software decoder did not open */
static evo_vdec *s_vdec_retired = NULL;

int evo_pb_video_to_software(void)
{
    evo_vdec *v = g_vdec;
    if (!v || evo_vdec_active(v) != EVO_VDEC_BACKEND_NATIVE || video_stream_index < 0 || !play_fmt)
        return 0;
    s_sw_result = 0;
    __atomic_store_n(&s_sw_wanted, 1, __ATOMIC_RELEASE);
    return 1;
}

int evo_pb_video_to_software_result(void) { return s_sw_result; }

void evo_pb_retired_vdec_close(void)
{
    __atomic_store_n(&s_sw_wanted, 0, __ATOMIC_RELEASE);
    s_sw_result = 0;
    if (s_vdec_retired) {
        evo_vdec_close(s_vdec_retired);
        s_vdec_retired = NULL;
    }
}

static void video_to_software_now(void)
{
    __atomic_store_n(&s_sw_wanted, 0, __ATOMIC_RELEASE);
    if (!g_vdec || evo_vdec_active(g_vdec) != EVO_VDEC_BACKEND_NATIVE || !play_fmt || video_stream_index < 0)
        return;
    AVCodecParameters *par = play_fmt->streams[video_stream_index]->codecpar;
    evo_vdec_open_params vp;
    memset(&vp, 0, sizeof vp);
    vp.backend = EVO_VDEC_BACKEND_FFMPEG;
    vp.codec_id = par->codec_id;
    vp.width = par->width;
    vp.height = par->height;
    vp.avctx_params = par;
    /* threads as PlaybackController's open gives the software decoder: 4 for a picture of
     * 1080p and under, every core it can get (8 to 16) for a larger one */
    vp.thread_count = 4;
    if ((long)par->width * (long)par->height > 1920L * 1088L) {
        const int cpus = av_cpu_count();
        vp.thread_count = cpus < 8 ? 8 : (cpus > 16 ? 16 : cpus);
    }
    vp.thread_type = par->codec_id == AV_CODEC_ID_HEVC ? FF_THREAD_FRAME : FF_THREAD_SLICE;
    vp.flag2_fast = par->codec_id == AV_CODEC_ID_HEVC;
    vp.skip_loop_filter = EVO_VDEC_KEEP;
    vp.skip_frame = EVO_VDEC_KEEP;
    vp.skip_idct = EVO_VDEC_KEEP;
    evo_vdec_backend chosen = EVO_VDEC_BACKEND_NATIVE;
    evo_vdec *sw = evo_vdec_open(&vp, &chosen);
    if (!sw || chosen != EVO_VDEC_BACKEND_FFMPEG) {
        if (sw)
            evo_vdec_close(sw);
        s_sw_result = -1;
        evo_bt("nuvio: the software decoder did not open in place");
        return;
    }
    if (s_vdec_retired)
        evo_vdec_close(s_vdec_retired);
    s_vdec_retired = g_vdec;
    g_vdec = sw;
    g_vdec_force_ffmpeg = 1;   /* a reopen of this playback stays there */
    s_vdec_fatal_streak = 0;
    /* from a keyframe: the packet in hand, else the first one queued, else the next to come */
    int dropped = 0, at = 0;
    AVPacket *held = video_video_pending_pkt;
    if (held && !((held->flags & AV_PKT_FLAG_KEY) && !(held->flags & AV_PKT_FLAG_CORRUPT))) {
        av_packet_free(&video_video_pending_pkt);
        held = NULL;
        dropped = 1;
    }
    if (!held) {
        int64_t key_pts = AV_NOPTS_VALUE;
        at = packet_queue_find_key(&video_packet_queue, INT64_MIN, &key_pts);
        if (at > 0) {
            packet_queue_drop_front(&video_packet_queue, at);
            dropped += at;
        } else if (at < 0) {
            s_splice_wait = 1;   /* none queued yet: wait for it as after a reconnect */
            s_splice_dropped = 0;
            s_splice_cause = "the switch to the software decoder";
            s_splice_from = s_splice_last = AV_NOPTS_VALUE;
        }
    }
    s_sw_result = 1;
    evo_bt("nuvio: the software decoder took over in place - %d packet(s) dropped%s", dropped,
           at < 0 ? ", waiting for the next keyframe" : " to the next keyframe");
}

static double evo_mono_s(void)   /* JELLY5_AVLATE_V2: a clock for the late-picture skip */
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

int decode_next_video_frame(void)
{
    if (!video_decode_ready || player_paused) return 0;
    if (__atomic_load_n(&s_sw_wanted, __ATOMIC_ACQUIRE))   /* JELLY5_HWWATCH_V5 */
        video_to_software_now();

    /*
     * Audio-master pacing:
     *  - If video is AHEAD of audio: wait (full remaining gap, chunked) so
     *    picture is not "very fast".
     *  - If video is slightly late: present now (no freeze).
     *  - If video is badly late: drain non-keys, still present this frame.
     *  - Always convert (skip-convert = frozen picture).
     *  - Never avcodec_flush mid-stream.
     */
    for (int attempts = 0; attempts < 48; attempts++) {
        /* A seek (or pause) set player_paused and is waiting for this thread
         * to park before it flushes the decoder - get out between calls
         * rather than after up to 47 more of them. */
        if (player_paused || video_decode_hold)
            return 1;
        pp_frame pf;
        int recv_ret = evo_vdec_receive(g_vdec, &pf);   /* job 1 — pure decode */
        note_vdec_result(recv_ret < 0);
        if (g_pb_decode_fatal)
            return 0;
        if (recv_ret >= 1) {
            double video_rel = 0.0;
            double audio_rel = 0.0;
            double behind = 0.0;
            int wait_iters = 0;

            dbg_video_frames++;
            dbg_last_pts = pf.pts_us;   /* now microseconds (was raw stream PTS) */
            perf_decode_frames++;

            /*
             * #32: in the seek-discard window every frame between the keyframe
             * and the seek target is dropped by pp_playback_push_frame(). Pacing
             * them to the frame rate (the branches below) makes a seek across a
             * long 4K GOP take ~GOP-length wall time - the slow GTA-trailer
             * seek. Decode + discard as fast as the decoder returns instead;
             * sceVideodec2Decode is synchronous so this can't outrun it.
             */
            int seek_discarding = g_pp_pb.active && g_pp_pb.seek_discarding &&
                                  pf.pts_us < g_pp_pb.seek_target_us;

            /*
             * job 2 — media clock from the frame PTS (already microseconds).
             *
             * Frames inside the discard window are decoded only to reach the
             * target; none of them is shown. Latching first_video_pts_seconds
             * on one of them anchors the relative video clock at the keyframe
             * while the audio clock restarts at the target, so the instant the
             * picture resumes video_rel reads a whole run-up ahead of
             * audio_rel and the audio-master wait below freezes the picture
             * until audio covers the difference - the post-seek hitch. Anchor
             * on the first frame that is actually presented instead. The seek
             * path zeroes video_clock_seconds, so the UI position falls back
             * to the seek target while the window is open.
             */
            if (pf.pts_us != INT64_MIN && !seek_discarding) {
                video_clock_seconds = (double)pf.pts_us / 1000000.0;
                if (first_video_pts_seconds < 0.0) {
                    first_video_pts_seconds = video_clock_seconds;
                    /* JELLY5_AVLATE_V3: the first picture after an open or a seek
                     * (both put first_video_pts_seconds back to -1) - what the
                     * late-picture skip read on the old timeline is void. */
                    evo_late_skip_reset(&g_late_skip);
#ifdef JELLY5_AVDIAG
                    {
                        static const char *const mode_said[] = {"OFF (Settings)", "live TV only",
                                                                "every stream (Settings)"};
                        evo_bt("nuvio: late-picture skip, splice and decoder guards %s - %s for this stream",
                               mode_said[g_late_skip_mode >= 0 && g_late_skip_mode <= 2 ? g_late_skip_mode : 1],
                               late_skip_applies() ? "on" : "off");
                    }
#endif
                }
            }

            video_rel = 0.0;
            if (first_video_pts_seconds >= 0.0)
                video_rel = video_clock_seconds - first_video_pts_seconds;
            if (video_rel < 0.0)
                video_rel = 0.0;
            audio_rel = audio_clock_seconds - evo_av_offset_s;   /* Jelly5: the audio delay setting */
            behind = audio_rel - video_rel; /* >0 => video late; <0 => video early */

            if (seek_discarding) {
                /* no pacing - the frame is about to be thrown away */
            } else if (audio_rel > 0.05 &&
                       video_rel >= EVO_AV_SYNC_SETTLE_SEC) {
                /*
                 * Outside the cold-start window (EVO_AV_SYNC_SETTLE_SEC - see
                 * evo_audio_out.h for why a freshly reset clock pair must not
                 * throttle each other):
                 *
                 * Video ahead of audio: wait for audio, but NEVER freeze the
                 * picture if audio clock stops (underrun / 44.1k stall).
                 * Y2JB-class clips froze ~2s in when wait never broke out.
                 */
                double audio_at_wait = audio_rel;
                int stuck_iters = 0;

                while (behind < -0.008 &&
                       !player_paused &&
                       video_decode_ready &&
                       wait_iters < 100) {
                    int sleep_us = (int)((-behind) * 1000000.0);
                    if (sleep_us > 15000)
                        sleep_us = 15000;
                    if (sleep_us < 500)
                        sleep_us = 500;
                    usleep(sleep_us);
                    audio_rel = audio_clock_seconds - evo_av_offset_s;
                    behind = audio_rel - video_rel;
                    wait_iters++;
                    if (audio_rel <= audio_at_wait + 0.0005)
                        stuck_iters++;
                    else {
                        audio_at_wait = audio_rel;
                        stuck_iters = 0;
                    }
                    /* ~120ms with no audio progress → present anyway */
                    if (stuck_iters >= 8)
                        break;
                }

                /* Badly late vs audio: drop queued non-keys, still show frame.
                 * When g_pp_pb is active, pp_clock handles late frame dropping
                 * at presentation time; dropping demux packets breaks decoder GOP integrity. */
                if (behind > 0.45 && !g_pp_pb.active)
                    prospero_video_queue_drain_nonkey(24);
                /*
                 * JELLY5_AVLATE_V3. Nothing above or in pp_clock brings a picture
                 * that has settled behind the sound back to it: this gate only
                 * waits for the sound, the drain is off while g_pp_pb is active,
                 * and pp_clock paces against wall time. So such a picture is not
                 * shown and the next one is decoded at once, until the picture
                 * is back with the sound. When a picture counts as late, and
                 * when skipping stands down because it cannot gain on the sound
                 * (a decoder that cannot keep up), is in evo_late_skip.h. Live
                 * streams only (late_skip_applies, V4).
                 */
                if (late_skip_applies()) {
                    static const char *const why_said[] = {
                        "", " - cut short by a pause or a hold", " - cut short by a jump in the sound's timestamps",
                    };
                    evo_late_skip_note note;
                    const double now_mono = evo_mono_s();
                    /* rule 5: a jump in the sound's timestamps is in the clock before it is heard */
                    const int settled = evo_late_skip_sound_settled(&g_late_skip, audio_clock_shift,
                                                                    audio_samples_decoded,
                                                                    audio_samples_played, now_mono);
                    const int skip = evo_late_skip_step(&g_late_skip, behind, pf.pts_us,
                                                        video_fps > 1.0 ? 1.0 / video_fps : 0.04,
                                                        (double)evo_audio_play_speed(), settled,
                                                        now_mono, &note);
                    /* rule 6: the run moved the picture up to the sound and pp_clock's
                     * timeline is where it was; left there, the picture would wait
                     * the gain away and the skipping start over. The timeline goes
                     * on the picture that is about to be shown. */
                    if (note.reanchor && g_pp_pb.active && g_pp_pb.clock.started &&
                        pf.pts_us != INT64_MIN && !pp_clock_is_paused(&g_pp_pb.clock))
                        pp_clock_reanchor(&g_pp_pb.clock, pf.pts_us);
                    if (note.what == EVO_LATE_NOTE_ENDED && note.settled)   /* rule 8 (JELLY5_AVLATE_V8) */
                        evo_bt("nuvio: picture had settled up to %.2f s behind the sound - %d frame(s) skipped to "
                               "catch up (now %+.2f s)%s", note.worst_s, note.skipped, -behind, why_said[note.why]);
                    else if (note.what == EVO_LATE_NOTE_ENDED)
                        evo_bt("nuvio: picture was %.2f s behind the sound - %d frame(s) skipped to catch up (now %+.2f s)%s",
                               note.worst_s, note.skipped, -behind, why_said[note.why]);
                    else if (note.what == EVO_LATE_NOTE_STOOD_DOWN)
                        evo_bt("nuvio: picture %.2f s behind the sound, but pictures come at %.1fx - %d frame(s) skipped, no skipping for %.0f s",
                               note.worst_s, note.rate, note.skipped, note.quiet_s);
                    /* rule 7 (JELLY5_AVLATE_V6): seconds behind, the queue is cut to the
                     * keyframe at the sound instead of racing the picture there */
                    if (pf.pts_us != INT64_MIN &&
                        evo_late_skip_cut_due(&g_late_skip, behind, settled, now_mono)) {
                        double key_s = 0.0;
                        const int cut = video_cut_to_sound(pf.pts_us, behind, &key_s);
                        if (cut >= 0) {
                            evo_late_skip_cut_done(&g_late_skip, now_mono);
                            evo_bt("nuvio: picture %.2f s behind the sound - %d packet(s) cut, on to the keyframe %.2f s ahead",
                                   behind, cut, key_s - (double)pf.pts_us / 1000000.0);
                        } else {
                            evo_late_skip_cut_later(&g_late_skip, now_mono);
                        }
                    }
                    if (skip) {
                        video_late_skips++;
                        return 1;              /* the frame stays unshown; the next call decodes the next */
                    }
                }
            } else if (video_fps > 1.0 && !g_pp_pb.active) {
                /*
                 * Audio not running yet: pace by nominal frame interval so
                 * we don't race through the open before audio primes.
                 */
                static double s_last_present_host = -1.0;
                struct timespec ts;
                double now_s, target_s, frame_s;

                /* Reset host pacer on a fresh open (no first video PTS yet) */
                if (first_video_pts_seconds < 0.0 &&
                    audio_samples_played == 0)
                    s_last_present_host = -1.0;

                clock_gettime(CLOCK_MONOTONIC, &ts);
                now_s = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
                frame_s = 1.0 / video_fps;
                if (frame_s < 0.016)
                    frame_s = 0.016;
                if (frame_s > 0.050)
                    frame_s = 0.050;
                if (s_last_present_host > 0.0) {
                    target_s = s_last_present_host + frame_s;
                    if (now_s < target_s) {
                        int sleep_us = (int)((target_s - now_s) * 1000000.0);
                        if (sleep_us > 40000)
                            sleep_us = 40000;
                        if (sleep_us > 500)
                            usleep(sleep_us);
                    }
                }
                clock_gettime(CLOCK_MONOTONIC, &ts);
                s_last_present_host =
                    (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
            }


            /* jobs 3+4 — present. Always show something (skip = frozen). */
            if (recv_ret == 1 && g_pp_pb.active) {
                present_pp_frame(&pf);
            } else {
                AVFrame *af = (AVFrame *)evo_vdec_ffmpeg_avframe(g_vdec);
                /* An exotic pixel format still has to reach the screen: bring
                 * it down to planar 4:2:0 and present it like any other frame.
                 * convert_frame_via_sws() only fills the legacy RGBA buffer,
                 * which nothing has drawn since GL-4. */
                if (recv_ret == 2 && g_pp_pb.active && convert_frame_to_pp420(af, &pf))
                    present_pp_frame(&pf);
                else
                    convert_frame_via_sws(af);
            }

            /*
             * One line per seek, the moment the discard window closes: what
             * the settle cost and how far apart the two clocks are when the
             * picture comes back. A healthy seek reads vrel ~= arel; a large
             * arel - vrel gap is audio replaying the run-up to the target.
             */
            {
                static int s_was_discarding = 0;
                int now_discarding = g_pp_pb.active && g_pp_pb.seek_discarding;
                if (s_was_discarding && !now_discarding) {
                    pp_playback_stats st;
                    char d[128];
                    pp_playback_get_stats(&g_pp_pb, &st);
                    snprintf(d, sizeof d,
                             "ms=%llu disc=%llu pts=%.3f vrel=%.3f arel=%.3f aq=%d",
                             (unsigned long long)st.seek_to_first_frame_ms,
                             (unsigned long long)st.frames_discarded_seek,
                             (double)pf.pts_us / 1000000.0,
                             video_rel, (double)audio_clock_seconds,
                             audio_queue_count);
                    pp_stage_bc("SEEK_SETTLE", d);
                }
                s_was_discarding = now_discarding;
            }
            /* evo_vdec_receive() unrefs its scratch frame on the next call. */
            return 1;
        }

        if (!video_video_pending_pkt) {
            video_video_pending_pkt = packet_queue_pop(&video_packet_queue);
            /* JELLY5_SPLICE_V1: after a reconnect, nothing until a keyframe */
            while (video_video_pending_pkt && splice_drop(video_video_pending_pkt)) {
                av_packet_free(&video_video_pending_pkt);
                video_video_pending_pkt = packet_queue_pop(&video_packet_queue);
            }
        }

        if (!video_video_pending_pkt) {
            /*
             * End of stream: flush the decoder once so buffered pictures still
             * come out (the native backend holds a small PTS-reorder window;
             * FFmpeg buffers frame-threaded latency). Send a NULL AU, loop back
             * so evo_vdec_receive() drains the tail, then stop. s_eof_drained
             * re-arms as soon as the stream is no longer at EOF (seek/replay).
             */
            static int s_eof_drained = 0;
            if (!video_decode_done) {
                s_eof_drained = 0;
                usleep(100);
                return 1;
            }
            if (!s_eof_drained) {
                s_eof_drained = 1;
                evo_vdec_send(g_vdec, NULL, 0, INT64_MIN);
                continue;
            }
            return 0;
        }

        int64_t send_pts_us = INT64_MIN;
        if (video_video_pending_pkt->pts != AV_NOPTS_VALUE && play_fmt &&
            video_stream_index >= 0)
            send_pts_us = av_rescale_q(
                video_video_pending_pkt->pts,
                play_fmt->streams[video_stream_index]->time_base,
                (AVRational){ 1, 1000000 });

        int send_ret = evo_vdec_send(g_vdec, video_video_pending_pkt->data,
                                     video_video_pending_pkt->size, send_pts_us);

        if (send_ret == 0) {
            if (video_video_pending_pkt->flags & AV_PKT_FLAG_KEY)
                video_keys_sent++;
            av_packet_free(&video_video_pending_pkt);
            continue;
        }

        if (send_ret > 0) {   /* EAGAIN: keep the packet pending, drain first */
            usleep(50);
            continue;
        }

        /* send_ret < 0 — fatal for this packet. */
        if (video_video_pending_pkt->flags & AV_PKT_FLAG_KEY)
            video_keys_refused++;   /* JELLY5_HWWATCH_V2: the player's watchdog reads it */
        note_vdec_result(1);
        if (g_pb_decode_fatal)
            return 0;
        av_packet_free(&video_video_pending_pkt);
    }

    return 1;
}


void *video_decode_thread_func(void *arg) {
    long long next_ms = 0;
    double frame_ms = 33.333;

    while (video_thread_running) {
        if (
            player_paused ||
            video_decode_hold ||
            pb_prebuffer_hold ||
            pb_scrub_hold ||
            screen != SCREEN_PLAYER ||
            !video_decode_ready
        ) {
            video_decode_parked = 1;
            /* Parked: paused, off the player screen, or not ready. 1 ms was
             * 1000 pointless wakeups a second; 5 ms is still well inside a
             * frame, so nothing notices on resume. */
            usleep(5000);
            next_ms = 0;
            continue;
        }

        video_decode_parked = 0;
        dbg_video_thread_alive++;

        /* Audio-master wait is inside decode_next_video_frame. */
        decode_next_video_frame();
        usleep(playback_profile >= 2 ? 100 : 200);
    }

    return NULL;
}


/* ---- §4 façade ---- */
int evo_pb_is_active(void)          { return video_decode_ready; }
int evo_pb_is_paused(void)          { return player_paused; }
int evo_pb_is_eof(void)            { return video_decode_done; }
double evo_pb_position_s(void)      { return prospero_media_clock_seconds(); }
double evo_pb_duration_s(void)      { return media_duration_sec; }
/* Jelly5: how late the sound arrives at the viewer (a soundbar's or receiver's
 * delay), in seconds; the picture is held back by as much, so they meet again.
 * Negative when the sound is early. */
volatile double evo_av_offset_s = 0.0;
void evo_pb_set_av_offset(double seconds) { evo_av_offset_s = seconds; }
double evo_pb_audio_clock_s(void)   { return (double)audio_clock_seconds; }
double evo_pb_audio_clock_shift_s(void) { return (double)audio_clock_shift / 48000.0; }   /* JELLY5_AVDIAG_V1 */
/* JELLY5_AVDIAG_V1: video_rel - audio_rel of decode_next_video_frame(). The raw clocks do
 * not compare: the picture's is its timestamp, the sound's starts from 0 at an open or seek. */
/* JELLY5_AVDIAG_V2: the switch (Settings, Direkte-TV): 0 off, 1 live TV only, 2 every stream. */
void evo_pb_set_late_skip(int mode)
{
    g_late_skip_mode = mode < 0 || mode > 2 ? 1 : mode;
}

/* 1 when the skip does not act on the stream playing (the 5-s log line). */
int evo_pb_late_skip_off(void)
{
    return !late_skip_applies();
}

double evo_pb_av_s(void)
{
    if (first_video_pts_seconds < 0.0)
        return 0.0;
    return (video_clock_seconds - first_video_pts_seconds) - ((double)audio_clock_seconds - evo_av_offset_s);
}
double evo_pb_video_clock_s(void)   { return video_clock_seconds; }
long long evo_pb_video_keys_sent(void) { return video_keys_sent; }
long long evo_pb_video_keys_refused(void) { return video_keys_refused; }   /* JELLY5_HWWATCH_V2 */
long long evo_pb_video_late_skips(void) { return video_late_skips; }   /* JELLY5_AVLATE_V1 */
void evo_pb_reset_late_skips(void) { video_late_skips = 0; }            /* JELLY5_AVLATE_V5 */
double evo_pb_video_fps(void)       { return video_fps; }
int evo_pb_active_backend(void)     { return (int)evo_vdec_active(g_vdec); }

void evo_pb_queue_depth(int *vpkts, int *apkts, int *ablocks)
{
    if (vpkts)  *vpkts  = packet_queue_count(&video_packet_queue);
    if (apkts)  *apkts  = packet_queue_count(&audio_packet_queue);
    if (ablocks) *ablocks = audio_queue_count;
}
