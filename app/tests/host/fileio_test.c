/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of JELLY5_MANYCONN_V1 from end to end: evo_stream_io_open, FFmpeg's own
 * demuxers and evo_file_io.c, against rangeio_server.py. What comes out - every packet,
 * its place, its times and its bytes, in order and after seeks - has to be what the
 * same file gives read from the disk, whatever the server does meanwhile.
 *
 *   fileio-test make FILE.mkv FILE.mp4 FILE.ts
 *   fileio-test run FILE PORT TLS_PORT
 *   fileio-test film SECONDS QUALITY FILE.mkv    (a longer one; 6.7: some 40 Mbit/s)
 *   fileio-test play URL BITRATE MANY [START]    plays it in real time, as the player does
 */
#include "evo_file_io.h"
#include "evo_range_io.h"
#include "evo_stream_io.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/adler32.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* The engine's parts this test stands in for. */
extern char nuvio_stream_headers[4096];
extern char nuvio_stream_user_agent[512];
extern int nuvio_stream_live, nuvio_stream_many;
extern int64_t nuvio_stream_bitrate, nuvio_stream_size;
void *evo_direct_mem_calloc(size_t n, size_t size) { return calloc(n, size); }
void evo_direct_mem_free(void *p) { free(p); }
int evo_pb_late_skip_off(void) { return 0; }
static char said[1 << 16];
void test_bt(const char *fmt, ...)   /* evo_bt, by the stub evo_boot_trace.h that fileio.sh writes */
{
    const size_t n = strlen(said);
    va_list ap;
    va_start(ap, fmt);
    if (n < sizeof said - 400) {
        vsnprintf(said + n, sizeof said - n - 2, fmt, ap);
        strcat(said, "\n");
    }
    va_end(ap);
}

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

/* As in rangeio_test.c: how long something took, only said on a busy host. */
#define CHECK_TIME(cond, ...)                         \
    do {                                              \
        if (!(cond) && getenv("LOOSE_TIMES")) {       \
            printf("slow here (line %d): ", __LINE__);\
            printf(__VA_ARGS__);                      \
            printf("\n");                             \
        } else {                                      \
            CHECK(cond, __VA_ARGS__);                 \
        }                                             \
    } while (0)

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* --- the test files: noise in MPEG-2 and AC-3, some 45 MB ---------------------------- */

static double quality = 2;       /* the MPEG-2 quantizer */
static int64_t film_frames = 200;

static AVCodecContext *encoder(enum AVCodecID id)
{
    const AVCodec *c = avcodec_find_encoder(id);
    AVCodecContext *e = avcodec_alloc_context3(c);
    if (id == AV_CODEC_ID_MPEG2VIDEO) {
        e->width = 640;
        e->height = 352;
        e->pix_fmt = AV_PIX_FMT_YUV420P;
        e->time_base = (AVRational){1, 24};
        e->framerate = (AVRational){24, 1};
        e->gop_size = 12;
        e->flags |= AV_CODEC_FLAG_QSCALE;
        e->global_quality = (int)(FF_QP2LAMBDA * quality);
        e->strict_std_compliance = FF_COMPLIANCE_UNOFFICIAL;
    } else {
        e->sample_fmt = AV_SAMPLE_FMT_FLTP;
        e->sample_rate = 48000;
        e->bit_rate = 192000;
        av_channel_layout_default(&e->ch_layout, 2);
        e->time_base = (AVRational){1, 48000};
    }
    e->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (avcodec_open2(e, c, NULL) < 0)
        exit(3);
    return e;
}

static int make(char **names, int n)
{
    AVCodecContext *enc[2] = {encoder(AV_CODEC_ID_MPEG2VIDEO), encoder(AV_CODEC_ID_AC3)};
    AVFormatContext *out[4] = {0};
    for (int i = 0; i < n; i++) {
        if (avformat_alloc_output_context2(&out[i], NULL, NULL, names[i]) < 0)
            return 1;
        for (int k = 0; k < 2; k++) {
            AVStream *st = avformat_new_stream(out[i], NULL);
            avcodec_parameters_from_context(st->codecpar, enc[k]);
            st->time_base = enc[k]->time_base;
            st->avg_frame_rate = enc[k]->framerate;
        }
        if (avio_open(&out[i]->pb, names[i], AVIO_FLAG_WRITE) < 0 || avformat_write_header(out[i], NULL) < 0)
            return 1;
    }
    AVFrame *f[2] = {av_frame_alloc(), av_frame_alloc()};
    f[0]->format = enc[0]->pix_fmt;
    f[0]->width = enc[0]->width;
    f[0]->height = enc[0]->height;
    f[0]->quality = enc[0]->global_quality;
    f[1]->format = enc[1]->sample_fmt;
    f[1]->nb_samples = enc[1]->frame_size;
    av_channel_layout_copy(&f[1]->ch_layout, &enc[1]->ch_layout);
    f[1]->sample_rate = 48000;
    if (av_frame_get_buffer(f[0], 0) < 0 || av_frame_get_buffer(f[1], 0) < 0)
        return 1;
    AVPacket *pkt = av_packet_alloc();
    uint32_t x = 1;
    int64_t at[2] = {0, 0};
    const int64_t frames = film_frames;
    for (int done = 0; done < 2;) {
        const int k = av_compare_ts(at[0], enc[0]->time_base, at[1], enc[1]->time_base) <= 0 ? 0 : 1;
        const int end = av_compare_ts(at[k], enc[k]->time_base, frames, enc[0]->time_base) >= 0;
        if (!end) {
            av_frame_make_writable(f[k]);
            for (int p = 0; p < (k ? 2 : 3); p++)
                for (int y = 0; y < (k ? 1 : p ? 176 : 352); y++)
                    for (int c = 0; c < (k ? f[1]->nb_samples : p ? 320 : 640); c++) {
                        x = x * 1664525u + 1013904223u;
                        if (k)
                            ((float *)f[1]->data[p])[c] = (float)(x >> 20) / 8192.0f - 0.25f;
                        else
                            f[0]->data[p][y * f[0]->linesize[p] + c] = (uint8_t)(x >> 24);
                    }
            f[k]->pts = at[k];
            at[k] += k ? f[1]->nb_samples : 1;
        }
        if (avcodec_send_frame(enc[k], end ? NULL : f[k]) < 0 && !end)
            return 1;
        while (avcodec_receive_packet(enc[k], pkt) == 0) {
            for (int i = 0; i < n; i++) {
                AVPacket *q = av_packet_clone(pkt);
                q->stream_index = k;
                if (!q->duration)
                    q->duration = k ? f[1]->nb_samples : 1;
                av_packet_rescale_ts(q, enc[k]->time_base, out[i]->streams[k]->time_base);
                if (av_interleaved_write_frame(out[i], q) < 0)
                    return 1;
                av_packet_free(&q);
            }
            av_packet_unref(pkt);
        }
        if (end) {
            done++;
            at[k] = INT64_MAX / 2;
        }
    }
    for (int i = 0; i < n; i++) {
        av_write_trailer(out[i]);
        avio_closep(&out[i]->pb);
        avformat_free_context(out[i]);
    }
    av_packet_free(&pkt);
    for (int k = 0; k < 2; k++) {
        av_frame_free(&f[k]);
        avcodec_free_context(&enc[k]);
    }
    return 0;
}

/* --- what a file's packets are ------------------------------------------------------- */

typedef struct { int stream, size, flags; int64_t pts, dts, pos; uint32_t sum; } seen;
typedef struct { seen *p; int n, room; } list;

static void note(list *l, const AVPacket *pkt)
{
    if (l->n == l->room)
        l->p = realloc(l->p, sizeof *l->p * (size_t)(l->room = l->room ? l->room * 2 : 1024));
    l->p[l->n++] = (seen){pkt->stream_index, pkt->size, pkt->flags, pkt->pts, pkt->dts, pkt->pos,
                          av_adler32_update(1, pkt->data, (size_t)pkt->size)};
}

/* Up to `max` packets from where `fmt` is; what the last read said. */
static int read_packets(AVFormatContext *fmt, list *l, int max)
{
    AVPacket *pkt = av_packet_alloc();
    int rc = 0;
    while (max-- > 0 && (rc = av_read_frame(fmt, pkt)) >= 0) {
        note(l, pkt);
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    return rc;
}

static int same(const list *a, const list *b, const char *what)
{
    for (int i = 0; i < a->n && i < b->n; i++) {
        const seen *x = &a->p[i], *y = &b->p[i];
        if (x->stream != y->stream || x->size != y->size || x->flags != y->flags || x->pts != y->pts || x->dts != y->dts ||
            x->pos != y->pos || x->sum != y->sum) {
            CHECK(0, "%s: packet %d: stream %d size %d flags %d pts %lld pos %lld sum %08x, from the disk %d %d %d %lld %lld %08x", what, i,
                  y->stream, y->size, y->flags, (long long)y->pts, (long long)y->pos, y->sum, x->stream, x->size, x->flags,
                  (long long)x->pts, (long long)x->pos, x->sum);
            return 0;
        }
    }
    CHECK(a->n == b->n, "%s: %d packets, from the disk %d", what, b->n, a->n);
    return a->n == b->n;
}

/* --- the runs ------------------------------------------------------------------------- */

static const char *file;
static int port, tls_port;
static int counted[3];   /* the server's requests, connections, the most at once */

static void server_counts(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    char b[1024] = "";
    int n = 0;
    counted[0] = counted[1] = counted[2] = -1;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 && send(fd, "GET /stats HTTP/1.1\r\nHost: a\r\n\r\n", 32, 0) == 32) {
        ssize_t k;
        while (n < (int)sizeof b - 1 && (k = recv(fd, b + n, sizeof b - 1 - (size_t)n, 0)) > 0) {
            b[n += (int)k] = 0;
            const char *body = strstr(b, "\r\n\r\n");
            if (body && strchr(body + 4, '\n')) {
                sscanf(body + 4, "%d %d %d", &counted[0], &counted[1], &counted[2]);
                counted[1]--;   /* this one */
                break;
            }
        }
    }
    close(fd);
}

static AVFormatContext *open_disk(void)
{
    AVFormatContext *fmt = NULL;
    AVDictionary *o = NULL;
    av_dict_set(&o, "probesize", "4194304", 0);
    av_dict_set(&o, "analyzeduration", "4000000", 0);
    if (avformat_open_input(&fmt, file, NULL, &o) < 0 || avformat_find_stream_info(fmt, NULL) < 0)
        exit(3);
    av_dict_free(&o);
    return fmt;
}

static AVFormatContext *open_net(int tls, const char *path, evo_stream_io_ctx_t **io)
{
    char url[300];
    snprintf(url, sizeof url, "%s://127.0.0.1:%d/%s%sstatic=true&ApiKey=secretkey", tls ? "https" : "http", tls ? tls_port : port, path,
             strchr(path, '?') ? "&" : "?");
    AVFormatContext *fmt = NULL;
    *io = NULL;
    const int rc = evo_stream_io_open(url, &fmt, NULL, io);
    CHECK(rc >= 0, "%s: opens (%s)", path, av_err2str(rc));
    if (rc < 0)
        return NULL;
    CHECK(avformat_find_stream_info(fmt, NULL) >= 0, "%s: its streams", path);
    return fmt;
}

static void close_net(AVFormatContext *fmt, evo_stream_io_ctx_t *io)
{
    avformat_close_input(&fmt);
    evo_stream_io_close(io);
    CHECK(evo_file_io_conns() == 0, "closed: no connections");
    CHECK(!strstr(said, "secretkey") && !strstr(said, "127.0.0.1"), "neither the key nor the server in the log:\n%s", said);
}

/* The whole file over the network. -> bits/s */
static double whole(const list *disk, int tls, const char *path, int64_t bitrate, const char *log_has)
{
    evo_stream_io_ctx_t *io;
    said[0] = 0;
    nuvio_stream_bitrate = bitrate;
    server_counts();
    const double t = now_s();
    AVFormatContext *fmt = open_net(tls, path, &io);
    if (!fmt)
        return 0;
    list l = {0};
    const int rc = read_packets(fmt, &l, 1 << 30);
    const double took = now_s() - t;
    const int64_t bytes = avio_size(fmt->pb);
    CHECK(rc == AVERROR_EOF, "%s: ended with %s", path, av_err2str(rc));
    same(disk, &l, path);
    close_net(fmt, io);
    server_counts();
    printf("  %-28s %s %5.1f s %4.0f Mbit/s, %2d requests, %2d connections, %d at once\n", path, tls ? "https" : "http ", took,
           (double)bytes * 8 / took / 1e6, counted[0], counted[1], counted[2]);
    if (log_has)
        CHECK(strstr(said, log_has) != NULL, "%s: the log says \"%s\":\n%s", path, log_has, said);
    free(l.p);
    return (double)bytes * 8 / took;
}

static void seeks(int tls, const char *path)
{
    evo_stream_io_ctx_t *io;
    nuvio_stream_bitrate = 80000000;
    AVFormatContext *disk = open_disk(), *net = open_net(tls, path, &io);
    if (!net)
        return;
    unsigned x = 5;
    const int64_t dur = disk->duration;
    for (int i = 0; i < 24; i++) {
        x = x * 1103515245u + 12345u;
        const int64_t to = i == 20 ? 0 : i == 21 ? dur - 200000 : (int64_t)((double)(x >> 8) / (1 << 24) * (double)dur);
        const int a = av_seek_frame(disk, -1, to, AVSEEK_FLAG_BACKWARD), b = av_seek_frame(net, -1, to, AVSEEK_FLAG_BACKWARD);
        CHECK(a >= 0 && b >= 0, "%s: seek %d: %d, from the disk %d", path, i, b, a);
        list p = {0}, q = {0};
        const int n = i % 5 == 4 ? 400 : 20 + (int)(x >> 28);
        read_packets(disk, &p, n);
        read_packets(net, &q, n);
        char what[80];
        snprintf(what, sizeof what, "%s: seek %d to %.1f s", path, i, (double)to / 1e6);
        const int ok = same(&p, &q, what);
        free(p.p);
        free(q.p);
        if (!ok)
            break;
    }
    avformat_close_input(&disk);
    close_net(net, io);
}

/* A server that goes away for longer than the readers wait: the read fails, and a seek
 * back to that place afterwards goes on, as demux_recover does it. */
static void broken_off(void)
{
    evo_stream_io_ctx_t *io;
    FILE *f = fopen(file, "rb");
    static uint8_t a[200000], b[200000];
    said[0] = 0;
    nuvio_stream_bitrate = 80000000;
    server_counts();
    AVFormatContext *fmt = open_net(0, "away?rtt=8&win=100000&from=9&for=16", &io);
    if (!fmt || !f)
        return;
    AVIOContext *pb = fmt->pb;
    int broke = 0, tries = 0;
    int64_t at = 1000000;
    avio_seek(pb, at, SEEK_SET);
    const double began = now_s();
    while (now_s() - began < 60.0) {
        const int n = avio_read(pb, a, sizeof a);
        if (n > 0) {
            fseek(f, (long)at, SEEK_SET);
            CHECK(fread(b, 1, (size_t)n, f) == (size_t)n && memcmp(a, b, (size_t)n) == 0, "after a break: the right bytes at %lld", (long long)at);
            at += n;
        }
        if (n > 0 && !pb->error)
            continue;
        if (n == AVERROR_EOF || (n <= 0 && at >= avio_size(pb)))
            break;
        broke++;
        do {
            pb->error = 0;
            pb->eof_reached = 0;
            usleep(500 * 1000);
            tries++;
        } while (avio_seek(pb, at - 300000, SEEK_SET) < 0 && now_s() - began < 60.0);
        at -= 300000;
    }
    CHECK(at == avio_size(pb), "after a break: to the end (%lld of %lld, %d breaks, %d tries)", (long long)at, (long long)avio_size(pb), broke, tries);
    CHECK(broke > 0, "after a break: there was one");
    printf("  a server away for 16 s: %d break(s), %d tries, all bytes right\n", broke, tries);
    fclose(f);
    close_net(fmt, io);
}

/* The player's side of a film, in real time: it starts on 2 s held, stops when nothing is
 * and goes on with 3, 6, then 10 s, reads 30 s ahead at most. What fileio.sh play shows. */
static int play(const char *url, int64_t bitrate, int many, double from)
{
    static const double targets[] = {2, 3, 6, 10};
    evo_stream_io_ctx_t *io = NULL;
    AVFormatContext *fmt = NULL;
    nuvio_stream_many = many;
    nuvio_stream_bitrate = bitrate;
    const double began = now_s();
    if (evo_stream_io_open(url, &fmt, NULL, &io) < 0 || avformat_find_stream_info(fmt, NULL) < 0)
        return 1;
    if (from > 0)
        av_seek_frame(fmt, -1, (int64_t)(from * 1e6), AVSEEK_FLAG_BACKWARD);
    const double dur = (double)fmt->duration / 1e6;
    double at = from, held = from, last = now_s(), first = 0, stopped = 0, told = 0;
    int stops = 0, playing = 0, end = 0;
    AVPacket *pkt = av_packet_alloc();
    while (at < dur - 0.1) {
        const double t = now_s();
        if (playing)
            at += t - last;
        else if (first > 0)
            stopped += t - last;
        last = t;
        if (!playing && (end || held - at >= targets[stops < 3 ? stops : 3])) {
            playing = 1;
            if (first <= 0) {
                first = t - began;
                printf("  the first picture after %.1f s\n", first);
            }
        } else if (playing && held <= at && !end) {
            playing = 0;
            stops++;
            printf("  %5.1f s: stopped at %.1f s of the film (stop %d)\n", t - began, at, stops);
        }
        if (t - told >= 10.0) {
            told = t;
            printf("  %5.1f s: at %.1f s, %.1f s held, %d connection(s)\n", t - began, at, held - at, evo_file_io_conns());
        }
        if (end || held - at >= 30.0) {
            usleep(5000);
        } else if (av_read_frame(fmt, pkt) < 0) {
            end = 1;
        } else {
            if (pkt->stream_index == 0 && pkt->pts != AV_NOPTS_VALUE) {
                const double p = (double)pkt->pts * av_q2d(fmt->streams[0]->time_base);
                held = p > held ? p : held;
            }
            av_packet_unref(pkt);
        }
    }
    printf("  %d stop(s), %.1f s spent stopped\n%s", stops, stopped, said);
    av_packet_free(&pkt);
    avformat_close_input(&fmt);
    evo_stream_io_close(io);
    return 0;
}

static void *abort_soon(void *io)
{
    usleep(1500 * 1000);
    evo_stream_io_abort(io);
    return NULL;
}

/* A stop while the reader waits for a server that sends nothing. */
static void stops(const char *path)
{
    evo_stream_io_ctx_t *io;
    pthread_t th;
    nuvio_stream_bitrate = 80000000;
    AVFormatContext *fmt = open_net(0, path, &io);
    if (!fmt)
        return;
    pthread_create(&th, NULL, abort_soon, io);
    const double t = now_s();
    list l = {0};
    const int rc = read_packets(fmt, &l, 1 << 30);
    const double took = now_s() - t;
    CHECK(rc < 0, "%s: a stop ends it (%s)", path, av_err2str(rc));
    CHECK_TIME(took < 1.8, "%s: ...at once (%.2f s after the start)", path, took);
    pthread_join(th, NULL);
    const double c = now_s();
    close_net(fmt, io);
    CHECK_TIME(now_s() - c < 0.3, "%s: and it closes at once (%.2f s)", path, now_s() - c);
    free(l.p);
}

/* JELLY5_QUICKSTART_V1: a server that is known to need several gets them from the first byte, and
 * where that does not work out it is as before. */
static void quick(const list *disk)
{
    char host[2][64], got[128];
    int64_t rate = 0;
    double one = 0;
    int conns = 0;
    FILE *f = fopen(file, "rb");
    fseek(f, 0, SEEK_END);
    const int64_t bytes = ftell(f);
    fclose(f);
    snprintf(host[0], sizeof host[0], "http://127.0.0.1:%d", port);
    snprintf(host[1], sizeof host[1], "https://127.0.0.1:%d", tls_port);
    evo_file_io_remember(host[0], 80000000, 5e6, 8);
    CHECK(evo_file_io_recall(got, &rate, &one, &conns) && !strcmp(got, host[0]) && rate == 80000000 && one == 5e6 && conns == 8,
          "what was remembered is recalled (%s, %lld, %.0f, %d)", got, (long long)rate, one, conns);

    nuvio_stream_size = bytes;
    for (int tls = 0; tls < 2; tls++) {
        evo_file_io_remember(host[tls], 80000000, 5e6, 8);
        whole(disk, tls, "ok?rtt=20&win=80000", 80000000, "over 8 connections from the start");
        CHECK(!strstr(said, "too slow") && !strstr(said, "failed"), "known: no look at one connection first:\n%s", said);
        evo_file_io_remember(host[tls], 80000000, 5e6, 8);
        seeks(tls, "ok?rtt=8&win=100000");
    }
    /* opened as the player does it - its head, its index, the place it plays from: each jump
     * goes over a connection that is there already. (Over one each is a connection made anew:
     * four round trips, which this server's --rtt does not show.) */
    int made[2];
    for (int known = 0; known < 2; known++) {
        evo_file_io_remember(known ? host[0] : "", 80000000, 5e6, 8);
        evo_stream_io_ctx_t *io;
        nuvio_stream_bitrate = 80000000;
        server_counts();
        AVFormatContext *net = open_net(0, "ok?rtt=40", &io);
        if (!net)
            return;
        list l = {0};
        for (int i = 1; i < 6; i++) {
            av_seek_frame(net, -1, net->duration * i / 7, AVSEEK_FLAG_BACKWARD);
            read_packets(net, &l, 3);
        }
        evo_file_io_running();
        read_packets(net, &l, 60);
        free(l.p);
        close_net(net, io);
        server_counts();
        made[known] = counted[1];
    }
    CHECK(made[1] <= evo_range_first_conns(80000000), "five jumps while it is opened: only the connections it began with (%d)", made[1]);
    printf("  five jumps while it is opened: %d connections made, %d without knowing\n", made[1], made[0]);

    evo_file_io_remember(host[0], 80000000, 5e6, 8);
    whole(disk, 0, "close?rtt=8&win=100000", 80000000, "from the start");
    evo_file_io_remember(host[1], 80000000, 5e6, 8);
    whole(disk, 1, "cut?rtt=8&win=100000", 80000000, "from the start");
    evo_file_io_remember(host[0], 80000000, 5e6, 8);
    whole(disk, 0, "busy?rtt=8&win=100000", 80000000, "from the start");
    whole(disk, 0, "whole?rtt=8&win=100000", 80000000, "the server answered 404");
    if (!strstr(file, ".mp4"))              /* (its index is at its end: without Range nothing can play it) */
        whole(disk, 0, "norange?rtt=8", 80000000, "the server answered 200");
    evo_file_io_remember(host[0], 80000000, 5e6, 8);
    nuvio_stream_size = bytes - 4000;       /* told wrong: the server's own word counts */
    whole(disk, 0, "ok?rtt=8&win=100000", 80000000, "another part than the one asked for");
    evo_file_io_remember(host[0], 80000000, 5e6, 8);
    nuvio_stream_size = bytes + 70000;
    whole(disk, 0, "ok?rtt=8&win=100000", 80000000, "another part than the one asked for");
    evo_file_io_remember(host[0], 80000000, 5e6, 8);
    nuvio_stream_size = bytes;              /* another server, or a file that asks for much less: a look first */
    nuvio_stream_bitrate = 80000000;
    evo_file_io_remember("http://example.net", 80000000, 5e6, 8);
    whole(disk, 0, "ok", 80000000, "over one connection, and over several");
    evo_file_io_remember(host[0], 80000000, 5e6, 8);
    whole(disk, 0, "ok", 30000000, "over one connection, and over several");
    {                                       /* not there at all: the open says so, and soon */
        evo_file_io_remember(host[0], 80000000, 5e6, 8);
        nuvio_stream_bitrate = 80000000;
        char url[300];
        snprintf(url, sizeof url, "http://127.0.0.1:%d/none?static=true", port);
        AVFormatContext *fmt = NULL;
        evo_stream_io_ctx_t *io = NULL;
        const double t = now_s();
        const int rc = evo_stream_io_open(url, &fmt, NULL, &io);
        CHECK(rc < 0, "a file that is not there does not open");
        CHECK_TIME(now_s() - t < 5, "...and says so at once (%.1f s)", now_s() - t);
        if (rc >= 0) {
            avformat_close_input(&fmt);
            evo_stream_io_close(io);
        }
    }
    evo_file_io_remember("", 0, 0, 0);
    nuvio_stream_size = 0;
}

int main(int argc, char **argv)
{
    av_log_set_level(AV_LOG_FATAL);
    if (argc >= 3 && !strcmp(argv[1], "make"))
        return make(argv + 2, argc - 2);
    if (argc == 5 && !strcmp(argv[1], "film")) {
        film_frames = (int64_t)(atof(argv[2]) * 24);
        quality = atof(argv[3]);
        return make(argv + 4, 1);
    }
    if (argc >= 5 && !strcmp(argv[1], "play")) {
        setvbuf(stdout, NULL, _IOLBF, 0);
        return play(argv[2], atoll(argv[3]), atoi(argv[4]), argc > 5 ? atof(argv[5]) : 0);
    }
    if (argc != 5 || strcmp(argv[1], "run"))
        return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    file = argv[2];
    port = atoi(argv[3]);
    tls_port = atoi(argv[4]);
    snprintf(nuvio_stream_headers, sizeof nuvio_stream_headers, "X-Test: 1\r\n");
    snprintf(nuvio_stream_user_agent, sizeof nuvio_stream_user_agent, "Jelly5 host test");
    list disk = {0};
    AVFormatContext *d = open_disk();
    read_packets(d, &disk, 1 << 30);
    printf(" %s: %d packets, %.0f MB\n", d->iformat->name, disk.n, (double)avio_size(d->pb) / 1e6);
    avformat_close_input(&d);

    /* off, and as before: FFmpeg's one connection */
    nuvio_stream_many = 0;
    const double before = whole(&disk, 0, "ok?rtt=20&win=80000", 80000000, NULL);
    /* (two for a moment at a seek: FFmpeg makes the new connection before it lets go of the old) */
    CHECK(counted[2] <= 2 && !strstr(said, "nuvio: net:"), "the setting off: one connection, as before (%d)", counted[2]);
    nuvio_stream_many = 1;
    const double now = whole(&disk, 0, "ok?rtt=20&win=80000", 80000000, "too slow for a file of 80.0");
    CHECK_TIME(now > before * 2.5, "faster than one connection: %.0f and %.0f Mbit/s", now / 1e6, before / 1e6);
    printf("%s", said);
    whole(&disk, 1, "ok?rtt=20&win=80000", 80000000, "too slow for a file of 80.0");
    /* a server next door, or a file that asks for less: never more than the one */
    whole(&disk, 0, "ok", 80000000, NULL);
    CHECK(counted[2] <= 2 && !strstr(said, "too slow for"), "a fast server: one connection at a time (%d)", counted[2]);
    whole(&disk, 0, "ok?rtt=20&win=80000", 9000000, NULL);
    CHECK(counted[2] <= 2 && !strstr(said, "nuvio: net:"), "a file of 9 Mbit/s: FFmpeg's own connection (%d)", counted[2]);
    nuvio_stream_live = 1;
    said[0] = 0;
    nuvio_stream_bitrate = 80000000;
    evo_stream_io_ctx_t *io;
    AVFormatContext *live = open_net(0, "ok?rtt=20&win=80000", &io);
    CHECK(evo_file_io_conns() == 0 && !strstr(said, "nuvio: net:"), "a live channel: FFmpeg's own connection");
    if (live)
        close_net(live, io);
    nuvio_stream_live = 0;
    /* a server that misbehaves */
    whole(&disk, 0, "close?rtt=8&win=100000", 80000000, "too slow");
    whole(&disk, 1, "cut?rtt=8&win=100000", 80000000, "too slow");
    whole(&disk, 0, "short?rtt=8&win=100000", 80000000, "too slow");
    whole(&disk, 0, "busy?rtt=8&win=100000", 80000000, "too slow");
    whole(&disk, 0, "whole?rtt=8&win=100000", 80000000, "the server answered 404");
    CHECK(strstr(said, "for the rest of this file") != NULL, "a server that refuses parts: the one connection does it all");
    /* the several slow to start: the one goes on meanwhile, and they still take over */
    const double late = whole(&disk, 0, "late?rtt=20&win=80000", 80000000, "too slow");
    CHECK(!strstr(said, "failed"), "parts that come late: they take over all the same");
    CHECK_TIME(late > before * 1.8, "...and are worth it: %.0f and %.0f Mbit/s", late / 1e6, before / 1e6);
    /* and never there: the one is not held up by them */
    const double mute = whole(&disk, 0, "mute?rtt=20&win=80000", 80000000, "several connections failed");
    CHECK_TIME(mute > before * 0.9, "parts that never come: as fast as the one is alone (%.0f, %.0f Mbit/s)", mute / 1e6, before / 1e6);
    seeks(0, "ok?rtt=8&win=100000");
    seeks(1, "cut?rtt=8&win=200000");
    stops("stall?rtt=8&win=100000");
    broken_off();
    quick(&disk);
    free(disk.p);
    if (failures) {
        printf("fileio: %d failure(s)\n", failures);
        return 1;
    }
    printf("fileio: ok\n");
    return 0;
}
