/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of JELLY5_LIVEOUTAGE_V1 (evo_live_outage.h): which failed opens of a
 * live channel's HLS are waited out, and for how long.
 */
#include "evo_live_outage.h"

#include <stdio.h>

static int failures;

#define CHECK(cond, what)                                   \
    do {                                                    \
        if (!(cond)) {                                      \
            printf("FAIL: %s (line %d)\n", what, __LINE__); \
            failures++;                                     \
        }                                                   \
    } while (0)

/* libavutil's other codes, as libavutil/error.h defines them */
#define AVERROR_EXIT FFERRTAG('E', 'X', 'I', 'T')
#define AVERROR_INVALIDDATA FFERRTAG('I', 'N', 'D', 'A')
#define AVERROR_HTTP_BAD_REQUEST FFERRTAG(0xF8, '4', '0', '0')
#define AVERROR_HTTP_UNAUTHORIZED FFERRTAG(0xF8, '4', '0', '1')
#define AVERROR_HTTP_FORBIDDEN FFERRTAG(0xF8, '4', '0', '3')
#define AVERROR_HTTP_NOT_FOUND FFERRTAG(0xF8, '4', '0', '4')
#define AVERROR_HTTP_OTHER_4XX FFERRTAG(0xF8, '4', 'X', 'X')

static void test_errors(void)
{
    /* the server away */
    CHECK(evo_live_outage_error(AVERROR(ECONNREFUSED)), "refused (the front end down)");
    CHECK(evo_live_outage_error(AVERROR(ECONNRESET)), "reset");
    CHECK(evo_live_outage_error(AVERROR(ECONNABORTED)), "aborted");
    CHECK(evo_live_outage_error(AVERROR(ETIMEDOUT)), "timed out");
    CHECK(evo_live_outage_error(AVERROR(EHOSTUNREACH)), "host unreachable");
    CHECK(evo_live_outage_error(AVERROR(ENETUNREACH)), "network unreachable");
    CHECK(evo_live_outage_error(AVERROR(ENETDOWN)), "network down");
    CHECK(evo_live_outage_error(AVERROR(EHOSTDOWN)), "host down");
    CHECK(evo_live_outage_error(AVERROR(EPIPE)), "broken pipe");
    CHECK(evo_live_outage_error(AVERROR(EIO)), "i/o error (a name that did not resolve, a TLS handshake cut)");
    CHECK(evo_live_outage_error(AVERROR_EOF), "closed before it answered");
    CHECK(evo_live_outage_error(AVERROR_HTTP_SERVER_ERROR), "5xx from the front end");
    /* the server's own answer, a stop, or something else */
    CHECK(!evo_live_outage_error(AVERROR_HTTP_NOT_FOUND), "404: a segment the server no longer has");
    CHECK(!evo_live_outage_error(AVERROR_HTTP_FORBIDDEN), "403");
    CHECK(!evo_live_outage_error(AVERROR_HTTP_UNAUTHORIZED), "401: the token refused");
    CHECK(!evo_live_outage_error(AVERROR_HTTP_BAD_REQUEST), "400");
    CHECK(!evo_live_outage_error(AVERROR_HTTP_OTHER_4XX), "another 4xx");
    CHECK(!evo_live_outage_error(AVERROR_EXIT), "a stop or a deadline");
    CHECK(!evo_live_outage_error(AVERROR_INVALIDDATA), "invalid data");
    CHECK(!evo_live_outage_error(AVERROR(ENOMEM)), "out of memory");
    CHECK(!evo_live_outage_error(0), "no failure");
    CHECK(!evo_live_outage_error(1024), "a byte count");
}

static void test_wait(void)
{
    CHECK(evo_live_outage_again(AVERROR(ECONNREFUSED), 0.0), "the first refusal is waited out");
    CHECK(evo_live_outage_again(AVERROR(ECONNREFUSED), EVO_LIVE_OUTAGE_WAIT_S - 0.01), "...up to the limit");
    CHECK(!evo_live_outage_again(AVERROR(ECONNREFUSED), EVO_LIVE_OUTAGE_WAIT_S), "...and no longer");
    CHECK(!evo_live_outage_again(AVERROR_HTTP_NOT_FOUND, 0.0), "a 404 is not waited for");
    CHECK(!evo_live_outage_again(AVERROR_EXIT, 0.0), "a stop is not waited for");
    CHECK(!evo_live_outage_again(AVERROR(ECONNREFUSED), -1.0), "a clock that went back: not asked again");
    CHECK(EVO_LIVE_OUTAGE_EVERY_S > 0.0 && EVO_LIVE_OUTAGE_EVERY_S < EVO_LIVE_OUTAGE_WAIT_S, "asks again several times");
}

/* The open as evo_stream_io.c makes it: ask, and while it fails with an outage ask
 * again every EVO_LIVE_OUTAGE_EVERY_S. The server is away for `away_s`, then
 * answers. -> the seconds the open took, or -1 when it gave up. */
static double open_through(double away_s, int *tries)
{
    double t = 0.0;
    *tries = 0;
    for (;;) {
        (*tries)++;
        const int err = t < away_s ? AVERROR(ECONNREFUSED) : 0;
        if (err >= 0)
            return t;
        if (!evo_live_outage_again(err, t))
            return -1.0;
        t += EVO_LIVE_OUTAGE_EVERY_S;
    }
}

static void test_outages(void)
{
    int tries;
    /* the outages measured on 2026-11-29 and 11-30: 9.7 to 13.8 s */
    const double seen[] = {9.7, 10.6, 10.8, 11.4, 11.8, 13.8};
    for (unsigned i = 0; i < sizeof seen / sizeof seen[0]; i++) {
        const double took = open_through(seen[i], &tries);
        CHECK(took >= seen[i] && took < seen[i] + EVO_LIVE_OUTAGE_EVERY_S + 1e-9,
              "an outage seen is waited out, the open made within a second of the server's return");
    }
    CHECK(open_through(0.0, &tries) == 0.0 && tries == 1, "a server that answers: one try, no wait");
    CHECK(open_through(45.0, &tries) < 0.0 && tries == (int)(EVO_LIVE_OUTAGE_WAIT_S / EVO_LIVE_OUTAGE_EVERY_S) + 1,
          "a longer outage: given up after the limit, as before this wait");
}

int main(void)
{
    test_errors();
    test_wait();
    test_outages();
    if (failures) {
        printf("liveoutage: %d failure(s)\n", failures);
        return 1;
    }
    printf("liveoutage: ok\n");
    return 0;
}
