/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_LIVEOUTAGE_V1: a live channel played through the server's HLS (its
 * remux) waits out a server that has stopped answering, rather than giving up
 * on the playlist or the segment it was fetching. Kept apart from
 * evo_stream_io.c so that a host test can run it (app/tests/host/liveoutage.sh).
 *
 * The server's address refused every connection for 10 to 14 s at least six
 * times between 2026-11-29 19:32 and 2026-11-30 01:29 (its web front end going
 * away and coming back: "Connection refused" on :443, then the app's remote
 * socket listening again). A phone or a browser rides over that: it plays the
 * server's HLS from what it holds and asks for the pieces it missed once the
 * server is back. Jelly5's direct stream cannot: Jellyfin starts a reconnected
 * live stream 20000 bytes before the end of what it has, so the picture jumped
 * 8 to 10 s ahead (+8.10 s on Cartoon Network HD, +10.58 s on Cartoon Network
 * West), and the cushion was gone with it. The server's HLS keeps its segments
 * (the stack's remux lists the last 40), so nothing is lost if the player keeps
 * asking: on 2026-11-29 a remux through a 13.8 s outage fetched the 17.5 s it had
 * missed in one go, and played on where it was. FFmpeg's HLS demuxer gives up on
 * a playlist it cannot load and skips a segment it cannot open, so each open of
 * one asks again here, every EVO_LIVE_OUTAGE_EVERY_S, for up to
 * EVO_LIVE_OUTAGE_WAIT_S, while the player plays from its buffer. A stop or a
 * deadline (the interrupt callback) ends the wait at once; an answer from the
 * server (a 404 for a segment it no longer has, a refusal of the token) is not
 * waited for.
 */
#pragma once

#include <errno.h>

#ifdef __cplusplus
extern "C" {
#endif

/* libavutil's error codes, for a build without its headers (the host test).
 * The same definitions as libavutil/error.h and libavutil/macros.h. */
#ifndef MKTAG
#define MKTAG(a, b, c, d) ((a) | ((b) << 8) | ((c) << 16) | ((unsigned)(d) << 24))
#endif
#ifndef FFERRTAG
#define FFERRTAG(a, b, c, d) (-(int)MKTAG(a, b, c, d))
#endif
#ifndef AVERROR
#define AVERROR(e) (-(e))
#endif
#ifndef AVERROR_EOF
#define AVERROR_EOF FFERRTAG('E', 'O', 'F', ' ')
#endif
#ifndef AVERROR_HTTP_SERVER_ERROR
#define AVERROR_HTTP_SERVER_ERROR FFERRTAG(0xF8, '5', 'X', 'X')
#endif

/* The longest one open waits for the server, and how often it asks again. Three
 * times the longest outage seen; Jellyfin keeps an HLS job for a minute without a
 * request, so the stream is still there when the server answers. */
#define EVO_LIVE_OUTAGE_WAIT_S  30.0
#define EVO_LIVE_OUTAGE_EVERY_S 1.0

/* 1 when an open failed because the server is away (refused, reset, timed out,
 * unreachable, cut off before it answered, or a 5xx from the front end in
 * front of it): worth asking again. 0 for everything the server said itself
 * (404, 403, 401, any other 4xx), a stop (AVERROR_EXIT) and anything else. */
static inline int evo_live_outage_error(int err)
{
    if (err >= 0)
        return 0;
    return err == AVERROR(ECONNREFUSED) || err == AVERROR(ECONNRESET) || err == AVERROR(ECONNABORTED) ||
           err == AVERROR(ETIMEDOUT) || err == AVERROR(EHOSTUNREACH) || err == AVERROR(ENETUNREACH) ||
           err == AVERROR(ENETDOWN) || err == AVERROR(EHOSTDOWN) || err == AVERROR(EPIPE) ||
           err == AVERROR(EIO) || err == AVERROR_EOF || err == AVERROR_HTTP_SERVER_ERROR;
}

/* 1 when an open that failed with `err`, `waited_s` after this wait began, is to
 * be asked again. */
static inline int evo_live_outage_again(int err, double waited_s)
{
    return evo_live_outage_error(err) && waited_s >= 0.0 && waited_s < EVO_LIVE_OUTAGE_WAIT_S;
}

#ifdef __cplusplus
}
#endif
