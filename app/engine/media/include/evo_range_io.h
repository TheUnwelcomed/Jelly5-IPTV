/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_MANYCONN_V1: one file read over several HTTP connections at once.
 *
 * The console grants a connection a 512 KB receive window, however much is asked
 * for (measured, JELLY5_RCVBUF_V1), and TCP carries one window a round trip: from a
 * server 128 ms away that is 31 Mbit/s. A 4K Blu-ray remux plays at 50 to 100, so it
 * could not be played directly from there at any setting, on a line that carries
 * several hundred: a phone, whose window grows to several MB, plays the same file.
 *
 * So the file is fetched in chunks, each a Range request of its own, by up to
 * EVO_RANGE_CONNS connections that stay open from one chunk to the next, and handed
 * to the reader in order. Six windows are 190 Mbit/s at that distance.
 *
 * The chunks are as long as one connection brings in two seconds (EVO_RANGE_CHUNK_S),
 * 512 KB to 8 MB, and 1 MB at the start and after a seek: the reader waits for the
 * chunk it is at, so on a slow line long chunks would mean waiting for one of them at
 * a sixth of the speed.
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

#define EVO_RANGE_CONNS       6                    /* the most connections at once */
#define EVO_RANGE_SLOTS       8                    /* chunks held: one per connection, the one being read, one behind */
#define EVO_RANGE_CHUNK_MAX   (8 * 1024 * 1024)
#define EVO_RANGE_CHUNK_FIRST (1024 * 1024)
#define EVO_RANGE_CHUNK_MIN   (512 * 1024)
#define EVO_RANGE_CHUNK_S     2.0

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
    int       (*stop)(void *opaque);   /* not 0: the reader is to give up waiting now */
    void       *opaque;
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

/* While the reader still reads elsewhere: it is at `pos` there now. The fetching keeps
 * ahead of it. Returns how many bytes from `pos` on are here already; -1 when they will
 * not come. */
int evo_range_follow(evo_range_io *r, int64_t pos);

/* Stops the fetching and lets go of everything; at most a tenth of a second. */
void evo_range_close(evo_range_io *r);

/* Connections fetching right now, connections in use, and bytes received so far. */
void evo_range_stats(evo_range_io *r, int *busy, int *conns, int64_t *received);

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

/* How many connections to begin with: two and a half times what the file plays at, at
 * what one connection brings from a server 128 ms away, and two at least. */
int evo_range_first_conns(int64_t bitrate);

/* The next chunk's length, from what one connection brings (bytes/s, 0 unknown) and
 * whether the reader is only just here. */
int evo_range_chunk_bytes(double rate, int just_here);

#ifdef __cplusplus
}
#endif
