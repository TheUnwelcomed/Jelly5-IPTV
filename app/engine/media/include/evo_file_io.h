/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_MANYCONN_V2: the file a play reads from the server, over one connection or
 * several (evo_range_io.h has the why).
 *
 * A play starts as it always has, on the one connection FFmpeg makes with the app's own
 * options. When the player has spent more than half its time waiting for that connection
 * and got less than twice what the file plays at, the file goes on over several from a
 * little further on; the one goes on until they are there, so nothing waits for them.
 * When the several fail it is back to one, at the same byte. The demuxer sees the same
 * file throughout: this is the AVIOContext it reads.
 *
 * JELLY5_QUICKSTART_V1: from a server the last film needed several from, the next one is
 * read over several from its first byte. Opening a film is mostly jumping about in it (its
 * head, its index at the end, the place to go on from), and FFmpeg makes a connection anew
 * for each jump: four round trips, half a second at 131 ms. On 2026-12-24 a 4K film took 7.1 s
 * from there to its first picture that way.
 *
 * Only for a file with a length on a server that can seek, of EVO_FILE_IO_MIN_BITRATE or
 * more. Everything else (live TV, transcodes, music, a file on a disk) is opened as before.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include <libavformat/avio.h>   /* in here: FFmpeg's headers do not say extern "C" themselves */

#define EVO_FILE_IO_MIN_BITRATE 10000000   /* below this, one connection does from anywhere */

typedef struct evo_file_io evo_file_io;

/* Is `url`, a file that plays at `bitrate` bits/s, one to open here? */
int evo_file_io_wanted(const char *url, int64_t bitrate);

/* Opens it on one connection. `headers` ("Name: value\r\n" each) and `user_agent` are
 * what evo_stream_io_apply_network_options gives FFmpeg, for the several. NULL with *rc
 * 0: the server gives no length or cannot seek, so it is for the caller to open; NULL
 * with *rc below 0: FFmpeg's error. `cb` is asked during every wait. `size`: how long it
 * is, when that is known (0 not): what lets it be read over several from the start. */
evo_file_io *evo_file_io_open(const char *url, int64_t bitrate, int64_t size, const char *headers,
                              const char *user_agent, const AVIOInterruptCB *cb, int *rc);

/* The demuxer has opened the file and gone to where it plays from: from here on it reads
 * on in order, and as much as there is room for is fetched ahead of it. From any thread. */
void evo_file_io_running(void);

/* The server one connection was too slow for the last time ("https://host:port"), what the
 * file there played at, what the one brought (bits/s), and how many it came to: for the app
 * to keep from one start of its own to the next. recall: 0 when there is none. */
void evo_file_io_remember(const char *host, int64_t bitrate, double rate, int conns);
int  evo_file_io_recall(char host[128], int64_t *bitrate, double *rate, int *conns);

/* For AVFormatContext.pb, set before avformat_open_input: FFmpeg then leaves closing it
 * to evo_file_io_close, after avformat_close_input. */
AVIOContext *evo_file_io_pb(evo_file_io *f);
void evo_file_io_close(evo_file_io *f);

/* For the panel and the log, from any thread: the connections the file being played is
 * read over (0: none is read here), and the bytes the player has had over them. */
int     evo_file_io_conns(void);
int64_t evo_file_io_bytes(void);

/* Asked now and then while a file is read, on the thread that reads it: does the player
 * have next to nothing left? What it waits for then comes before what comes after. Set
 * once, before the first file; NULL: it is never in a hurry. */
void evo_file_io_set_hungry(int (*hungry)(void));

#ifdef __cplusplus
}
#endif
