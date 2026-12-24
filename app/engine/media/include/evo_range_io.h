/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_MANYCONN_V2: one file read over several HTTP connections at once.
 *
 * The console grants a connection a 512 KB receive window, however much is asked
 * for (measured, JELLY5_RCVBUF_V1), and TCP carries one window a round trip: from a
 * server 128 ms away that is 31 Mbit/s. A 4K Blu-ray remux plays at 50 to 100, so it
 * could not be played directly from there at any setting, on a line that carries
 * several hundred: a phone, whose window grows to several MB, plays the same file.
 *
 * So the file is fetched in pieces, each a Range request of its own, by up to
 * EVO_RANGE_CONNS connections that stay open from one piece to the next, into a window
 * of the file that the reader takes them from in order.
 *
 * V1 did it with six connections and room for eight chunks of up to 8 MB. On 2026-12-24
 * a film of 50.6 Mbit/s came in at 47 that way, at 90 one moment and 2 the next, and
 * stopped to buffer six times in eleven minutes. A line made to be like it (135 ms, one
 * packet in 3000 lost, 200 Mbit/s, the server's TCP on CUBIC) carried 59 Mbit/s and said
 * why. One lost packet costs a connection a third of its speed for seconds, and six
 * connections do not make up for that. And the reader takes the bytes in order: with
 * room for eight chunks all the others soon stood waiting for the slowest one, and then
 * began again as slowly as TCP begins. So now, for 126 Mbit/s over the same line:
 *  - as many connections as the file turns out to need, EVO_RANGE_CONNS at most;
 *  - a window of up to 128 MB, so that the fast ones always have something to go on with;
 *  - a connection is asked for its next piece while the one before still comes, so that
 *    it never lies idle for a round trip (HTTP/1.1 allows it; a server that does not
 *    take it well is asked one at a time);
 *  - pieces as long as that connection brings in two seconds, so that a slow one holds
 *    little;
 *  - what the reader is at is taken over from a connection that is slow with it.
 *
 * It only ever helps out: evo_file_io.c starts it when the one connection FFmpeg
 * opened is too slow for the file, and goes back to that connection when this fails.
 * So whatever this cannot do (a redirect, a server that ignores Range, a login in the
 * URL) is a failure here and no more than that.
 *
 * No FFmpeg in here, so that a host test runs it against a server of its own
 * (app/tests/host/rangeio.sh).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EVO_RANGE_CONNS       12                   /* the most connections at once */
#define EVO_RANGE_WINDOW      (128LL << 20)        /* the most of the file it holds */
#define EVO_RANGE_PIECE_MIN   (256 * 1024)
#define EVO_RANGE_PIECE_FIRST (512 * 1024)         /* while nothing is known of the line */
#define EVO_RANGE_PIECE_MAX   (4 * 1024 * 1024)
#define EVO_RANGE_PIECE_S     2.0                  /* a piece is what its connection brings in so long... */
#define EVO_RANGE_HURRY_S     0.7                  /* ...or this, while the player has next to nothing */
#define EVO_RANGE_PIECE_PEEK  (64 * 1024)          /* a piece while the reader only looks here and there */

/* What evo_range_read returns besides a byte count (> 0). */
#define EVO_RANGE_END      0    /* at the file's end */
#define EVO_RANGE_STOPPED (-1)  /* the caller's stop() said so */
#define EVO_RANGE_FAILED  (-2)  /* the bytes at this place do not come (evo_range_why) */

typedef struct evo_range_io evo_range_io;

typedef struct evo_range_config {
    const char *url;          /* http:// or https://, no login in it */
    const char *headers;      /* more request headers, "Name: value\r\n" each; or NULL */
    const char *user_agent;   /* or NULL */
    int64_t     size;         /* the file's length, bytes */
    int64_t     bitrate;      /* what the file plays at on average, bits/s */
    int64_t     window;       /* bytes it may hold; 0: EVO_RANGE_WINDOW */
    int       (*stop)(void *opaque);   /* not 0: the reader is to give up waiting now */
    int       (*hungry)(void *opaque); /* not 0: the player has next to nothing left; or NULL. Both
                                        * are asked by the reader's thread, in evo_range_read. */
    void       *opaque;
    int         conns;        /* connections to begin with; 0: by the bitrate (evo_range_first_conns) */
} evo_range_config;

/* Starts fetching `cfg->url` from byte `pos` on. NULL when it cannot (the URL, the
 * name, memory, threads). Looks the server's name up, so it may block as long as that
 * takes. */
evo_range_io *evo_range_open(const evo_range_config *cfg, int64_t pos);

/* The next bytes in order, as many as are there and at most `size`; waits for the
 * first. One thread reads and seeks. */
int evo_range_read(evo_range_io *r, uint8_t *buf, int size);

/* The next read's place. Costs nothing where the bytes are held or on their way. */
void evo_range_seek(evo_range_io *r, int64_t pos);

/* JELLY5_QUICKSTART_V1: nothing is fetched further than `bytes` ahead of the reader's place,
 * and in small pieces: for a reader that jumps about, as a demuxer does while it opens a
 * file. Most connections then have nothing to do, and one is free for each place it jumps
 * to: a round trip, where a new connection takes four. 0: as far as there is room again. */
void evo_range_limit(evo_range_io *r, int64_t bytes);

/* While the reader still reads elsewhere: it is at `pos` there now. The fetching keeps
 * ahead of it. Returns how many bytes from `pos` on are here already; -1 when they will
 * not come. */
int evo_range_follow(evo_range_io *r, int64_t pos);

/* Stops the fetching and lets go of everything; at most a tenth of a second. */
void evo_range_close(evo_range_io *r);

/* Connections fetching right now, connections in use, and bytes received so far. */
void evo_range_stats(evo_range_io *r, int *busy, int *conns, int64_t *received);

/* The same for the log, over the time since the last call (evo_range_numbers). */
typedef struct evo_range_counts {
    int     conns;        /* in use */
    double  bringing;     /* of them, how many were bringing bytes, on average */
    double  mbps;         /* over all of them, Mbit/s */
    double  waited;       /* how much of the time the reader stood waiting, 0 to 1 */
    int64_t ahead;        /* bytes held from the reader's place on, without a gap */
    int64_t window;       /* bytes it can hold */
    int     rtt_ms;       /* a round trip: the shortest connect there was */
    int     answer_ms;    /* what the server took over an answer besides, on average; -1 none came */
    int     taken_over;   /* pieces taken from a connection that was slow with them */
    int     lost;         /* connections that broke, or were given up */
} evo_range_counts;
void evo_range_numbers(evo_range_io *r, evo_range_counts *out);

/* Why it failed, in a few words for the log; never the URL. */
const char *evo_range_why(evo_range_io *r);

/* 1 when it was the server's own answer that ended it: no use trying again. */
int evo_range_refused(evo_range_io *r);

/* --- the pure parts, for the host test --------------------------------------- */

typedef struct evo_range_target {
    int  tls;
    char host[256];
    char port[8];
    char path[4096];   /* with its query, "/" at least */
} evo_range_target;

/* Takes an http(s) URL apart. 0 when it is one this can fetch. */
int evo_range_parse_url(const char *url, evo_range_target *out);

typedef struct evo_range_head {
    int     status;
    int     chunked;          /* Transfer-Encoding: chunked */
    int     close;            /* the connection ends with this answer */
    int64_t length;           /* Content-Length, -1 none */
    int64_t from, to, total;  /* Content-Range, -1 none (total also for "*") */
} evo_range_head;

/* Reads an answer's head, `n` bytes up to and with the empty line. 0 when it is one. */
int evo_range_parse_head(const char *head, int n, evo_range_head *out);

/* How many connections to begin with: three times what the file plays at, at what one
 * connection brings from a server 128 ms away, and two at least. */
int evo_range_first_conns(int64_t bitrate);

/* The next piece's length, from what its connection brings (bytes/s, 0 unknown) and
 * whether the player is short of film. */
int evo_range_piece_bytes(double rate, int hurry);

#ifdef __cplusplus
}
#endif
