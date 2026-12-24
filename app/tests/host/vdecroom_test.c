/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of JELLY5_VDECROOM_V1 (evo_vdec_native.c): the console's decoder calls are
 * played by a decoder that only counts, and its direct memory by one that hands out the
 * first stretch long enough, as the console's does. The sizes are those the console's
 * log gave for 1080p; a 4K Main10 decoder's are taken so that it needs what it needed
 * there: it fits once the first time, and not again when small things have settled in
 * between.
 */
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "evo_vdec.h"
#include "evo_vdec_native.h"
#include "sce/sce_videodec2.h"

#include <libavcodec/avcodec.h>

static int failures;
#define CHECK(cond, ...)                              \
    do {                                              \
        if (!(cond)) {                                \
            printf("FAIL (line %d): ", __LINE__);     \
            printf(__VA_ARGS__);                      \
            printf("\n");                             \
            failures++;                               \
        }                                             \
    } while (0)

/* --- the console's memory ------------------------------------------------------------ */

#define MB (1024LL * 1024)
#define TOTAL (3072 * MB)
typedef struct { int64_t at, len; } stretch;
static stretch s_used[4096];
static int s_n;

int64_t sceKernelGetDirectMemorySize(void) { return TOTAL; }

int sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t len, size_t align, int type, int64_t *start)
{
    (void)type;
    int64_t at = from;
    if (to > TOTAL)
        to = TOTAL;
    for (int i = 0; i <= s_n; i++) {   /* (kept in order) */
        at = (at + (int64_t)align - 1) / (int64_t)align * (int64_t)align;
        const int64_t end = i < s_n ? s_used[i].at : to;
        if (at + (int64_t)len <= end) {
            memmove(s_used + i + 1, s_used + i, sizeof s_used[0] * (size_t)(s_n - i));
            s_used[i] = (stretch){at, (int64_t)len};
            s_n++;
            *start = at;
            return 0;
        }
        if (i < s_n && s_used[i].at + s_used[i].len > at)
            at = s_used[i].at + s_used[i].len;
    }
    return (int)0x80020023;
}

int sceKernelReleaseDirectMemory(int64_t start, size_t len)
{
    for (int i = 0; i < s_n; i++)
        if (s_used[i].at == start && s_used[i].len == (int64_t)len) {
            memmove(s_used + i, s_used + i + 1, sizeof s_used[0] * (size_t)(--s_n - i));
            return 0;
        }
    CHECK(0, "released what was not taken: %lld, %zu", (long long)start, len);
    return -1;
}

static int64_t largest_free(void)
{
    int64_t at = 0, most = 0;
    for (int i = 0; i <= s_n; i++) {
        const int64_t end = i < s_n ? s_used[i].at : TOTAL;
        most = end - at > most ? end - at : most;
        if (i < s_n)
            at = s_used[i].at + s_used[i].len;
    }
    return most;
}

int sceKernelMapDirectMemory(void **addr, size_t len, int prot, int flags, int64_t start, size_t align)
{
    (void)prot; (void)flags; (void)start; (void)align;
    *addr = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return *addr == MAP_FAILED ? -1 : 0;
}
int sceKernelMunmap(void *addr, size_t len) { return munmap(addr, len); }

static int64_t s_flex = 700 * MB;
int sceKernelMapNamedFlexibleMemory(void **addr, size_t len, int prot, int flags, const char *name)
{
    (void)name;
    if ((int64_t)len > s_flex)
        return (int)0x8002000c;
    s_flex -= (int64_t)len;
    return sceKernelMapDirectMemory(addr, len, prot, flags, 0, 0);
}
int sceKernelReleaseFlexibleMemory(void *addr, size_t len) { (void)addr; s_flex += (int64_t)len; return 0; }
int sceKernelAvailableFlexibleMemorySize(size_t *n) { *n = (size_t)s_flex; return 0; }
int sceKernelConfiguredFlexibleMemorySize(size_t *n) { *n = (size_t)(1024 * MB); return 0; }

/* --- the console's decoder -------------------------------------------------------------- */

static int s_decoders, s_queues, s_last_depth;
int sceSysmoduleLoadModule(uint16_t id) { (void)id; return 0; }
int32_t sceVideodec2QueryComputeMemoryInfo(SceVideodec2ComputeMemoryInfo *m) { m->cpu_gpu_size = 4704 * 1024; return 0; }
int32_t sceVideodec2AllocateComputeQueue(const SceVideodec2ComputeConfigInfo *c, const SceVideodec2ComputeMemoryInfo *m, void **q)
{
    (void)c; (void)m;
    s_queues++;
    *q = malloc(1);
    return 0;
}
int32_t sceVideodec2ReleaseComputeQueue(void *q) { s_queues--; free(q); return 0; }

int32_t sceVideodec2QueryDecoderMemoryInfo(const SceVideodec2DecoderConfigInfo *c, SceVideodec2DecoderMemoryInfo *m)
{
    const double k = (double)c->max_width * c->max_height / (1920.0 * 1088.0);
    double gpu, both, frame, cpu;   /* KB, at 1080p, from the log */
    if (c->codec_type == SCE_VIDEODEC2_CODEC_AVC) { gpu = 112352; both = 37856; frame = 3280; cpu = 48992; }
    else if (c->codec_type == SCE_VIDEODEC2_CODEC_VP9) { gpu = 69872; both = 105136; frame = 3280; cpu = 5648; }
    else if (c->profile == 1) { gpu = 45216; both = 51584; frame = 3280; cpu = 31792; }
    else {
        gpu = 83904 * (c->pipeline_depth > 1 ? 1.25 : 1.0);
        both = 29248 * (c->pipeline_depth > 1 ? 1.8 : 1.0);
        frame = 6128;
        cpu = 22288 * (c->pipeline_depth > 1 ? 1.5 : 1.0);
    }
    m->gpu_size = (uint64_t)(gpu * k) * 1024;
    m->cpu_gpu_size = (uint64_t)(both * k) * 1024;
    m->max_frame_size = (uint64_t)(frame * k) * 1024;
    m->cpu_size = (uint64_t)(cpu * k) * 1024;
    m->frame_alignment = 256;
    return 0;
}
int32_t sceVideodec2CreateDecoder(const SceVideodec2DecoderConfigInfo *c, const SceVideodec2DecoderMemoryInfo *m, void **d)
{
    CHECK(m->cpu && m->gpu && m->cpu_gpu, "a decoder with all its memory");
    s_decoders++;
    s_last_depth = (int)c->pipeline_depth;
    *d = malloc(1);
    return 0;
}
int32_t sceVideodec2DeleteDecoder(void *d) { s_decoders--; free(d); return 0; }
int32_t sceVideodec2Reset(void *d) { (void)d; return 0; }
int32_t sceVideodec2Decode(void *d, SceVideodec2InputData *i, SceVideodec2FrameBuffer *f, SceVideodec2OutputInfo *o)
{ (void)d; (void)i; (void)f; (void)o; return -1; }
int32_t sceVideodec2Flush(void *d, SceVideodec2FrameBuffer *f, SceVideodec2OutputInfo *o) { (void)d; (void)f; (void)o; return -1; }

/* --- the engine's -------------------------------------------------------------------------- */

int g_pb_decode_fatal, video_decode_done;
int evo_pb_late_skip_off(void) { return 1; }
void toast(const char *title, const char *msg) { (void)title; (void)msg; }
void sceKernelDebugOutText(int ch, const char *t) { (void)ch; (void)t; }
static char s_said[1 << 18];
void evo_boot_log(const char *fmt, ...)
{
    const size_t n = strlen(s_said);
    va_list ap;
    va_start(ap, fmt);
    if (n + 512 < sizeof s_said) {
        vsnprintf(s_said + n, sizeof s_said - n, fmt, ap);
        strcat(s_said, "\n");
    }
    va_end(ap);
}

static evo_vdec_native *film(int codec, int w, int h, int ten)
{
    AVCodecParameters *p = avcodec_parameters_alloc();
    p->codec_type = AVMEDIA_TYPE_VIDEO;
    p->codec_id = (enum AVCodecID)codec;
    p->width = w;
    p->height = h;
    p->format = ten ? AV_PIX_FMT_YUV420P10LE : AV_PIX_FMT_YUV420P;
    evo_vdec_open_params o;
    memset(&o, 0, sizeof o);
    o.backend = EVO_VDEC_BACKEND_NATIVE;
    o.avctx_params = p;
    o.width = w;
    o.height = h;
    evo_vdec_native *v = evo_vdec_native_open(&o);
    avcodec_parameters_free(&p);
    return v;
}

static int all_there(void)
{
    return evo_vdec_native_supports(AV_CODEC_ID_H264, FF_PROFILE_UNKNOWN, 8, 1920, 1080) &&
           evo_vdec_native_supports(AV_CODEC_ID_HEVC, FF_PROFILE_UNKNOWN, 8, 3840, 2160) &&
           evo_vdec_native_supports(AV_CODEC_ID_VP9, FF_PROFILE_UNKNOWN, 8, 1920, 1080) &&
           evo_vdec_native_supports(AV_CODEC_ID_HEVC, FF_PROFILE_HEVC_MAIN_10, 10, 3840, 1600);
}

int main(void)
{
    /* what is there before the first film: the screens' pictures, frame buffers, the heap */
    int64_t boot, rings, bit;
    CHECK(sceKernelAllocateDirectMemory(0, TOTAL, (size_t)(1222 * MB), 0x4000, 3, &boot) == 0, "boot");
    CHECK(evo_vdec_native_probe() == 1 && s_decoders == 4 && all_there(), "four decoders at the start (%d)", s_decoders);
    printf("  free after the start: %lld MB in one stretch\n", (long long)(largest_free() / MB));

    /* A 4K film first thing. */
    evo_vdec_native *v = film(AV_CODEC_ID_HEVC, 3840, 1600, 1);
    CHECK(v && s_last_depth == 4 && !evo_vdec_native_shallow() && !strstr(s_said, "put away"), "the first film: depth 4, and nothing put away");
    /* its packets, for good */
    CHECK(sceKernelAllocateDirectMemory(0, TOTAL, (size_t)(562 * MB), 0x10000, 11, &rings) == 0, "the packets");
    evo_vdec_native_close(v);
    CHECK(s_decoders == 4 && s_queues == 4 && all_there(), "and all four are there after it");

    /* On with the evening: channels, films, and a little of the heap settling in each time. */
    int away = 0;
    for (int i = 0; i < 60; i++) {
        if (i % 3 == 0)
            CHECK(sceKernelAllocateDirectMemory(0, TOTAL, (size_t)(2 * MB), 0x10000, 11, &bit) == 0, "a bit of heap");
        v = film(AV_CODEC_ID_H264, 1920, 1080, 0);
        CHECK(v != NULL, "%d: a channel plays", i);
        evo_vdec_native_close(v);
        s_said[0] = 0;
        v = film(AV_CODEC_ID_HEVC, 3840, i % 5 ? 1600 : 2160, 1);
        CHECK(v != NULL && s_last_depth == 4 && !evo_vdec_native_shallow(), "%d: the film at depth %d (%lld MB in one stretch)", i,
              s_last_depth, (long long)(largest_free() / MB));
        away += strstr(s_said, "put away") != NULL;
        /* (what is put away is still promised: it is made when it is asked for) */
        CHECK(all_there(), "%d: nothing is said to be missing meanwhile", i);
        if (v)
            evo_vdec_native_close(v);
        CHECK(s_decoders == 4 && s_queues == 4 && all_there(), "%d: all four back (%d)", i, s_decoders);
    }
    printf("  60 films of 4K, all at full depth; idle decoders made room for %d of them\n", away);
    CHECK(away > 0, "the test never ran out of room: it shows nothing");

    /* No room at all, whatever is put away: the shallow one, and it says so. */
    static int64_t hog[64];
    int hogs = 0;
    while (hogs < 64 && sceKernelAllocateDirectMemory(0, TOTAL, (size_t)(24 * MB), 0x10000, 11, &hog[hogs]) == 0)
        hogs++;
    s_said[0] = 0;
    v = film(AV_CODEC_ID_HEVC, 3840, 2160, 1);
    printf("  with %d MB more taken: %s\n", hogs * 24, !v ? "no hardware decoder" : evo_vdec_native_shallow() ? "a shallow one" : "a full one");
    CHECK(v == NULL || evo_vdec_native_shallow() == (s_last_depth == 1), "it knows which it got");
    if (v)
        evo_vdec_native_close(v);
    for (int i = 0; i < hogs; i++)
        sceKernelReleaseDirectMemory(hog[i], (size_t)(24 * MB));
    /* ...and once there is room again, everything is as it was */
    v = film(AV_CODEC_ID_H264, 1280, 720, 0);
    CHECK(v != NULL, "a channel after that");
    if (v)
        evo_vdec_native_close(v);
    v = film(AV_CODEC_ID_HEVC, 3840, 1600, 1);
    CHECK(v != NULL && !evo_vdec_native_shallow(), "and a 4K film");
    if (v)
        evo_vdec_native_close(v);
    CHECK(s_decoders == 4 && s_queues == 4 && all_there(), "all four at the end (%d)", s_decoders);

    if (failures) {
        printf("vdecroom: %d failure(s)\n", failures);
        return 1;
    }
    printf("vdecroom: ok\n");
    return 0;
}
