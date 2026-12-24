/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_MANYCONN_V2: evo_file_io.h has the why and the rules.
 */
#include "evo_file_io.h"
#include "evo_boot_trace.h"
#include "evo_range_io.h"
#include "evo_stream_io.h"

#include <libavutil/avstring.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define FILE_BUFFER      (128 * 1024)
#define FILE_METER_S     1.0               /* a look at the one connection... */
#define FILE_METER_LOW_S 3.0               /* ...a longer one for a file it may well be enough for */
#define FILE_METER_KNOWN_S 0.3             /* ...and a short one when it was too slow the last time */
#define FILE_LOW_BITRATE 25000000
#define FILE_NEAR        (8 * 1024 * 1024) /* a seek this short is a part of reading on (MP4) */
#define FILE_LEAD        2.25              /* the several begin where the one will be when it has taken this many
                                            * times as long as it took to open: opening, and TCP's slow start */
#define FILE_LEAD_MIN    (256 * 1024)
#define FILE_LEAD_MAX    (8 * 1024 * 1024)
#define FILE_HELD        (256 * 1024)      /* they take over once they hold so much at the reader's place... */
#define FILE_LATE_S      12.0              /* ...and are given up when they have not by then */
#define FILE_AGAIN_S     30.0              /* the several failed: not again before this */
#define FILE_FAILS       3                 /* ...and after so many, not at all */
#define FILE_SAY_S       5.0               /* a line in the log so often (a diagnostic build) */
#define FILE_PEEK        (768 * 1024)      /* so far ahead of the demuxer while it opens the file */
#define FILE_PEEK_MOST   (6 * 1024 * 1024) /* and when it has read so much in a row it is past that */

struct evo_file_io {
    char           *url, *headers, *user_agent;
    AVIOInterruptCB cb;
    int64_t         size, bitrate;
    AVIOContext    *pb;       /* the demuxer's */
    AVIOContext    *one;      /* FFmpeg's connection; NULL once the several have taken over */
    evo_range_io   *many;     /* with `one` still there: on their way */
    int64_t         pos;      /* the next byte for pb */

    double  open_s;           /* how long `one` took to open */
    double  meter_since, meter_waited;   /* the look at `one`... */
    int64_t meter_bytes;
    double  half_at;          /* ...and at the second half of it alone, past TCP's slow start */
    int64_t half_bytes;
    double  many_since;       /* when the several were started, or sent elsewhere before they took over */
    int64_t many_lead;        /* how far ahead of the one */
    double  many_after;       /* no several before this time */
    int     many_fails;       /* FILE_FAILS: never for this file */

    int     size_told;        /* `size` is what the app said, no connection has confirmed it yet */
    int     peeking;          /* the several fetch little ahead: the demuxer is still opening the file */
    int64_t in_a_row;         /* bytes read since the last jump */

    double  told_at;          /* the panel's numbers */
    double  said_at;          /* the log's */
};

static int     s_conns;
static int64_t s_bytes;
static int   (*s_hungry)(void);
/* What one connection was too slow for the last time: a file like it on the same server
 * is not looked at for a whole second first. (One file is opened at a time.) */
static char    s_slow_host[128];
static int64_t s_slow_bitrate;
static double  s_slow_rate;                /* ...and what it brought, bits/s, */
static int     s_slow_conns;               /* and how many it was read over in the end */
static pthread_mutex_t s_slow_lock = PTHREAD_MUTEX_INITIALIZER;
static int     s_running;                  /* atomic: evo_file_io_running() since the last open */

void evo_file_io_set_hungry(int (*hungry)(void)) { s_hungry = hungry; }

int evo_file_io_conns(void) { return __atomic_load_n(&s_conns, __ATOMIC_RELAXED); }
int64_t evo_file_io_bytes(void) { return __atomic_load_n(&s_bytes, __ATOMIC_RELAXED); }

static double now_s(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

int evo_file_io_wanted(const char *url, int64_t bitrate)
{
    return url && bitrate >= EVO_FILE_IO_MIN_BITRATE &&
           (strncasecmp(url, "http://", 7) == 0 || strncasecmp(url, "https://", 8) == 0) &&
           strstr(url, "static=true") && !evo_stream_io_url_is_playlist(url) &&
           !strstr(url, "liveStreamId=") && !strstr(url, "LiveStreamId=");
}

static int stopped(void *opaque)
{
    const evo_file_io *f = opaque;
    return f->cb.callback && f->cb.callback(f->cb.opaque);
}

static int hungry(void *opaque)
{
    (void)opaque;
    return s_hungry && s_hungry();
}

/* "https://host:port", as much of it as fits. */
static void host_of(const char *url, char out[128])
{
    const char *p = strstr(url, "//");
    snprintf(out, 128, "%.*s", (int)(p ? p + 2 - url + (int)strcspn(p + 2, "/?#") : 0), url);
}

static int known_slow(const evo_file_io *f)
{
    char host[128];
    host_of(f->url, host);
    pthread_mutex_lock(&s_slow_lock);
    const int known = s_slow_bitrate > 0 && f->bitrate >= s_slow_bitrate / 2 && strcmp(host, s_slow_host) == 0;
    pthread_mutex_unlock(&s_slow_lock);
    return known;
}

/* As many as the last file like it came to, fewer for one that plays at less; 0 not known. */
static int known_conns(const evo_file_io *f)
{
    pthread_mutex_lock(&s_slow_lock);
    const double part = s_slow_bitrate > 0 ? (double)f->bitrate / (double)s_slow_bitrate : 1.0;
    const int n = part >= 0.8 ? s_slow_conns : (int)((double)s_slow_conns * part + 0.999);
    pthread_mutex_unlock(&s_slow_lock);
    return n;
}

void evo_file_io_remember(const char *host, int64_t bitrate, double rate, int conns)
{
    pthread_mutex_lock(&s_slow_lock);
    snprintf(s_slow_host, sizeof s_slow_host, "%s", host ? host : "");
    s_slow_bitrate = host && host[0] && bitrate >= EVO_FILE_IO_MIN_BITRATE ? bitrate : 0;
    s_slow_rate = rate > 0.0 ? rate : 0.0;
    s_slow_conns = conns < 0 ? 0 : conns > EVO_RANGE_CONNS ? EVO_RANGE_CONNS : conns;
    pthread_mutex_unlock(&s_slow_lock);
}

int evo_file_io_recall(char host[128], int64_t *bitrate, double *rate, int *conns)
{
    pthread_mutex_lock(&s_slow_lock);
    const int known = s_slow_bitrate > 0;
    snprintf(host, 128, "%s", s_slow_host);
    *bitrate = s_slow_bitrate;
    *rate = s_slow_rate;
    *conns = s_slow_conns;
    pthread_mutex_unlock(&s_slow_lock);
    return known;
}

void evo_file_io_running(void) { __atomic_store_n(&s_running, 1, __ATOMIC_RELEASE); }

/* How much of the file the several may hold: what flexible memory has to spare once the
 * decoders have theirs (evo_range_io.c takes it from there), 128 MB of it at most. */
static int64_t many_window(void)
{
#ifdef EVO_APP_MODULE
    extern int sceKernelAvailableFlexibleMemorySize(size_t *out);
    size_t spare = 0;
    if (sceKernelAvailableFlexibleMemorySize(&spare) == 0) {
        const int64_t some = ((int64_t)spare - (128LL << 20)) / 3;
        return some < (16LL << 20) ? (16LL << 20) : some;
    }
#endif
    return 0;
}

static void meter_reset(evo_file_io *f)
{
    f->meter_since = f->meter_waited = f->half_at = 0.0;
    f->meter_bytes = f->half_bytes = 0;
}

/* --- the one connection -------------------------------------------------------- */

static int one_open(evo_file_io *f, int64_t at)
{
    AVDictionary *o = NULL;
    evo_stream_io_apply_network_options(&o, f->url);
    if (at > 0)
        av_dict_set_int(&o, "offset", at, 0);
    AVIOContext *one = NULL;
    const double t = now_s();
    const int rc = avio_open2(&one, f->url, AVIO_FLAG_READ, &f->cb, &o);
    av_dict_free(&o);
    if (rc < 0)
        return rc;
    f->open_s = now_s() - t;
    one->pos = at;   /* (http began there; the context thinks it is at 0) */
    f->one = one;
    f->pos = at;
    if (f->size_told) {        /* the several could not have it: perhaps for being told wrong */
        const int64_t real = avio_size(one);
        f->size = real > 0 ? real : f->size;
        f->size_told = 0;
    }
    meter_reset(f);
    __atomic_store_n(&s_conns, 1, __ATOMIC_RELAXED);
    return 0;
}

static void one_close(evo_file_io *f)
{
    if (f->one)
        avio_closep(&f->one);
}

/* --- the several --------------------------------------------------------------- */

static void many_close(evo_file_io *f)
{
    int conns = 0;
    int64_t had = 0;
    evo_range_stats(f->many, NULL, &conns, &had);
    if (had > (32 << 20)) {        /* (a film that was only looked at says nothing) */
        pthread_mutex_lock(&s_slow_lock);
        s_slow_conns = conns;
        pthread_mutex_unlock(&s_slow_lock);
    }
    evo_range_close(f->many);
    f->many = NULL;
    f->peeking = 0;
    f->told_at = 0.0;
}

/* The demuxer jumps about no more. */
static void many_run(evo_file_io *f)
{
    if (f->peeking && (__atomic_load_n(&s_running, __ATOMIC_ACQUIRE) || f->in_a_row > FILE_PEEK_MOST)) {
        f->peeking = 0;
        evo_range_limit(f->many, 0);
    }
}

/* JELLY5_QUICKSTART_V1: over several from the first byte, to a server where that was needed
 * before. 0: it is opened over one, as any other. */
static int many_first(evo_file_io *f, int64_t size)
{
    if (size <= 0 || !known_slow(f))
        return 0;
    const evo_range_config cfg = {f->url, f->headers, f->user_agent, size, f->bitrate, many_window(),
                                  stopped, hungry, f, known_conns(f)};
    if (!(f->many = evo_range_open(&cfg, 0)))
        return 0;
    evo_range_limit(f->many, FILE_PEEK);
    f->peeking = f->size_told = 1;
    f->size = size;
    f->pos = 0;
    f->said_at = now_s();
    return 1;
}

/* They failed: `one` goes on, or is opened again by the caller. */
static void many_lost(evo_file_io *f)
{
    const int refused = evo_range_refused(f->many);
    f->many_fails = refused ? FILE_FAILS : f->many_fails + 1;
    f->many_after = now_s() + FILE_AGAIN_S;
    evo_bt("nuvio: net: several connections failed at byte %lld of %lld (%s) - on over one%s", (long long)f->pos,
           (long long)f->size, evo_range_why(f->many), f->many_fails >= FILE_FAILS ? ", for the rest of this file" : "");
    many_close(f);
    meter_reset(f);
}

/* `one` brings `rate` bits/s, which is too little: the several start a little ahead. */
static void many_start(evo_file_io *f, double rate)
{
    /* (after a short look TCP has only just begun: the one will be faster than that by then) */
    const double by_then = known_slow(f) && s_slow_rate > rate ? s_slow_rate : rate;
    int64_t lead = (int64_t)(by_then / 8.0 * FILE_LEAD * f->open_s);
    lead = lead < FILE_LEAD_MIN ? FILE_LEAD_MIN : lead > FILE_LEAD_MAX ? FILE_LEAD_MAX : lead;
    const int64_t from = f->pos + lead;
    if (from >= f->size)
        return;   /* the end of the file: one does for that */
    /* Where FFmpeg was sent on to, if it was: the several follow no redirect. */
    uint8_t *location = NULL;
    if (av_opt_get(f->one, "location", AV_OPT_SEARCH_CHILDREN, &location) < 0)
        location = NULL;
    const evo_range_config cfg = {location ? (const char *)location : f->url, f->headers, f->user_agent,
                                  f->size, f->bitrate, many_window(), stopped, hungry, f, 0};
    f->many = evo_range_open(&cfg, from);
    av_free(location);
    if (!f->many) {
        f->many_fails = FILE_FAILS;
        evo_bt("nuvio: net: one connection brings %.1f Mbit/s, a file of %.1f - and several could not be started",
               rate / 1e6, (double)f->bitrate / 1e6);
        return;
    }
    f->many_since = f->said_at = now_s();
    f->many_lead = lead;
    char host[128];
    host_of(f->url, host);
    evo_file_io_remember(host, f->bitrate, by_then, known_conns(f));
    evo_bt("nuvio: net: one connection brings %.1f Mbit/s, too slow for a file of %.1f - on over %d from byte %lld of %lld",
           rate / 1e6, (double)f->bitrate / 1e6, evo_range_first_conns(f->bitrate), (long long)from, (long long)f->size);
}

/* `n` more bytes came over `one`, `waited` s after they were asked for. */
static void meter(evo_file_io *f, int n, double waited)
{
    const double t = now_s();
    if (f->meter_since <= 0.0)
        f->meter_since = t - waited;
    f->meter_waited += waited;
    f->meter_bytes += n;
    const double took = t - f->meter_since;
    const double look = known_slow(f) ? FILE_METER_KNOWN_S : f->bitrate >= FILE_LOW_BITRATE ? FILE_METER_S : FILE_METER_LOW_S;
    if (took < look) {
        if (f->half_at <= 0.0 && took >= look / 2.0) {
            f->half_at = t;
            f->half_bytes = f->meter_bytes;
        }
        return;
    }
    double rate = (double)f->meter_bytes * 8.0 / took;
    if (f->half_at > 0.0 && t - f->half_at > look / 4.0) {
        const double late = (double)(f->meter_bytes - f->half_bytes) * 8.0 / (t - f->half_at);
        rate = late > rate ? late : rate;
    }
    if (f->meter_waited > took / 2.0 && rate < 2.0 * (double)f->bitrate && !f->many && f->many_fails < FILE_FAILS &&
        t >= f->many_after)
        many_start(f, rate);
    meter_reset(f);
}

#if defined(JELLY5_LOG_HOST) || defined(JELLY5_AVDIAG)
/* What holds a film back, for the log: a line that loses packets shows as a long round trip
 * with all of them bringing little; a server that is slow with the file as a long part of
 * its own, or as few of them bringing. */
static void say_numbers(evo_file_io *f, double t)
{
    if (t - f->said_at < FILE_SAY_S)
        return;
    f->said_at = t;
    evo_range_counts k;
    evo_range_numbers(f->many, &k);
    evo_bt("nuvio: net: %d connections, %.1f of them bringing %.1f Mbit/s; waited for %.0f %% of the time, %.1f of %lld MB ahead; "
           "round trip %d ms, the server's part %d ms; %d taken over, %d lost",
           k.conns, k.bringing, k.mbps, k.waited * 100.0, (double)k.ahead / 1048576.0, (long long)(k.window >> 20),
           k.rtt_ms, k.answer_ms, k.taken_over, k.lost);
}
#else
#define say_numbers(f, t) ((void)(f), (void)(t))
#endif

/* --- pb's callbacks (the demuxer's thread) --------------------------------------- */

static int given(evo_file_io *f, int n)
{
    f->pos += n;
    f->in_a_row += n;
    __atomic_fetch_add(&s_bytes, n, __ATOMIC_RELAXED);
    return n;
}

static int file_read(void *opaque, uint8_t *buf, int size)
{
    evo_file_io *f = opaque;
    for (;;) {
        if (f->pos >= f->size)
            return AVERROR_EOF;
        if (f->many && f->one) {   /* the several are on their way */
            const int held = evo_range_follow(f->many, f->pos);
            if (held >= FILE_HELD) {
                evo_range_seek(f->many, f->pos);
                one_close(f);
            } else if (held < 0 || now_s() - f->many_since > FILE_LATE_S) {
                many_lost(f);
            }
        }
        if (f->many && !f->one) {
            many_run(f);
            const int n = evo_range_read(f->many, buf, size);
            if (n > 0) {
                const double t = now_s();
                if (t - f->told_at > 0.25) {
                    int conns = 0;
                    evo_range_stats(f->many, NULL, &conns, NULL);
                    __atomic_store_n(&s_conns, conns, __ATOMIC_RELAXED);
                    f->told_at = t;
                }
                say_numbers(f, t);
                return given(f, n);
            }
            if (n == EVO_RANGE_STOPPED)
                return AVERROR_EXIT;
            many_lost(f);   /* (an end before the file's own is no less of a failure) */
        }
        if (!f->one) {
            const int rc = one_open(f, f->pos);
            if (rc < 0)
                return rc;
        }
        const double t = now_s();
        const int n = avio_read_partial(f->one, buf, size);
        if (n > 0) {
            given(f, n);
            meter(f, n, now_s() - t);
            return n;
        }
        if (n == AVERROR_EXIT) {   /* a stop or a deadline: the connection is as it was */
            f->one->error = 0;
            f->one->eof_reached = 0;
            return n;
        }
        /* Broken off, after FFmpeg's own reconnects. As before the demuxer thread takes it
         * from here (demux_recover), with a connection made anew. */
        one_close(f);
        return n == 0 || n == AVERROR_EOF ? AVERROR(EIO) : n;
    }
}

static int64_t file_seek(void *opaque, int64_t offset, int whence)
{
    evo_file_io *f = opaque;
    if (whence & AVSEEK_SIZE)
        return f->size;
    whence &= ~AVSEEK_FORCE;
    if (whence == SEEK_CUR)
        offset += f->pos;
    else if (whence == SEEK_END)
        offset += f->size;
    else if (whence != SEEK_SET)
        return AVERROR(EINVAL);
    if (offset < 0)
        return AVERROR(EINVAL);
    if (offset == f->pos)
        return offset;
    f->in_a_row = 0;
    if (f->one) {
        const int near = offset > f->pos - FILE_NEAR && offset < f->pos + FILE_NEAR;
        const double t = now_s();
        const int64_t rc = avio_seek(f->one, offset, SEEK_SET);
        if (rc < 0)
            return rc;
        if (near && f->meter_since > 0.0)
            f->meter_waited += now_s() - t;
        else
            meter_reset(f);
        if (f->many && !near) {   /* they have yet to show that they come: ahead of the one there too */
            const int64_t ahead = offset + f->many_lead;
            evo_range_seek(f->many, ahead < f->size ? ahead : f->size);
            f->many_since = now_s();
        }
    } else if (f->many) {
        evo_range_seek(f->many, offset < f->size ? offset : f->size);
    } else if (offset < f->size) {
        const int rc = one_open(f, offset);
        if (rc < 0)
            return rc;
    }
    f->pos = offset;
    return offset;
}

/* --- open and close ------------------------------------------------------------ */

static void file_free(evo_file_io *f)
{
    if (f->many)
        many_close(f);
    one_close(f);
    if (f->pb) {
        av_freep(&f->pb->buffer);
        avio_context_free(&f->pb);
    }
    av_free(f->url);
    av_free(f->headers);
    av_free(f->user_agent);
    av_free(f);
    __atomic_store_n(&s_conns, 0, __ATOMIC_RELAXED);
}

/* Header lines, each with its line's end (FFmpeg adds a missing last one too). */
static char *header_lines(const char *headers)
{
    const size_t n = headers ? strlen(headers) : 0;
    if (!n)
        return av_strdup("");
    return av_asprintf("%s%s", headers, headers[n - 1] == '\n' ? "" : "\r\n");
}

evo_file_io *evo_file_io_open(const char *url, int64_t bitrate, int64_t size, const char *headers,
                              const char *user_agent, const AVIOInterruptCB *cb, int *rc)
{
    *rc = AVERROR(ENOMEM);
    evo_file_io *f = av_mallocz(sizeof *f);
    if (!f)
        return NULL;
    f->bitrate = bitrate;
    if (cb)
        f->cb = *cb;
    f->url = av_strdup(url);
    f->headers = header_lines(headers);
    f->user_agent = av_strdup(user_agent ? user_agent : "");
    uint8_t *buffer = av_malloc(FILE_BUFFER);
    f->pb = buffer ? avio_alloc_context(buffer, FILE_BUFFER, 0, f, file_read, NULL, file_seek) : NULL;
    if (!f->pb)
        av_free(buffer);
    if (!f->url || !f->headers || !f->user_agent || !f->pb) {
        file_free(f);
        return NULL;
    }
    __atomic_store_n(&s_bytes, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&s_running, 0, __ATOMIC_RELEASE);
    if (many_first(f, size)) {
        *rc = 0;
        evo_bt("nuvio: net: a file of %.1f Mbit/s, %.1f GB: over %d connections from the start, as the last one from there",
               (double)bitrate / 1e6, (double)f->size / 1e9, known_conns(f));
        return f;
    }
    *rc = one_open(f, 0);
    if (*rc < 0) {
        file_free(f);
        return NULL;
    }
    f->size = avio_size(f->one);
    if (f->size <= 0 || !(f->one->seekable & AVIO_SEEKABLE_NORMAL)) {
        *rc = 0;
        file_free(f);
        return NULL;
    }
    evo_bt("nuvio: net: a file of %.1f Mbit/s, %.1f GB: over one connection, and over several where that is too slow",
           (double)bitrate / 1e6, (double)f->size / 1e9);
    return f;
}

AVIOContext *evo_file_io_pb(evo_file_io *f) { return f->pb; }

void evo_file_io_close(evo_file_io *f)
{
    if (f)
        file_free(f);
}
