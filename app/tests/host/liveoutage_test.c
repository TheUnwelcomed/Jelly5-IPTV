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

/* A server that is away from `from` to `until` (seconds on the test's clock), and
 * answers a segment it no longer has with a 404 when `gone`. */
struct server {
    double from, until;
    int gone;
};

static int answer(const struct server *sv, double t)
{
    if (t >= sv->from && t < sv->until)
        return AVERROR(ECONNREFUSED);
    return sv->gone ? AVERROR_HTTP_NOT_FOUND : 0;
}

/* One open as evo_stream_io.c's hook makes it: ask, and while the outage rule says
 * so wait EVO_LIVE_OUTAGE_EVERY_S and ask again. *t moves with the waits. -> what
 * the open returned to the demuxer. */
static int hook_open(evo_live_outage *o, const struct server *sv, double *t, int *asked)
{
    int ret = answer(sv, *t);
    (*asked)++;
    while (ret < 0 && ret != AVERROR_EXIT && evo_live_outage_failed(o, ret, *t)) {
        *t += EVO_LIVE_OUTAGE_EVERY_S;
        ret = answer(sv, *t);
        (*asked)++;
    }
    if (ret >= 0)
        evo_live_outage_answered(o);
    return ret;
}

static void test_outages(void)
{
    /* the outages measured on 2026-11-29 and 11-30: 9.7 to 13.8 s */
    const double seen[] = {9.7, 10.6, 10.8, 11.4, 11.8, 13.8};
    for (unsigned i = 0; i < sizeof seen / sizeof seen[0]; i++) {
        evo_live_outage o = {0};
        const struct server sv = {100.0, 100.0 + seen[i], 0};
        double t = 100.0;
        int asked = 0;
        CHECK(hook_open(&o, &sv, &t, &asked) == 0, "an outage seen is waited out by the one open");
        CHECK(t - 100.0 >= seen[i] && t - 100.0 < seen[i] + EVO_LIVE_OUTAGE_EVERY_S + 1e-9,
              "...which is made within a second of the server's return");
        CHECK(!o.on && !o.spent && !o.tries, "...and leaves no outage behind");
    }
    {
        evo_live_outage o = {0};
        const struct server sv = {0.0, 0.0, 0};
        double t = 5.0;
        int asked = 0;
        CHECK(hook_open(&o, &sv, &t, &asked) == 0 && asked == 1 && t == 5.0, "a server that answers: one try, no wait");
    }
}

/* An outage longer than the wait: 30 s in all, however many opens fall in it. */
static void test_long_outage(void)
{
    evo_live_outage o = {0};
    const struct server sv = {50.0, 50.0 + 300.0, 0};
    double t = 50.0;
    int asked = 0;
    CHECK(hook_open(&o, &sv, &t, &asked) == AVERROR(ECONNREFUSED), "a long outage: the open fails in the end");
    CHECK(t - 50.0 >= EVO_LIVE_OUTAGE_WAIT_S - 1e-9 && t - 50.0 <= EVO_LIVE_OUTAGE_WAIT_S + EVO_LIVE_OUTAGE_EVERY_S,
          "...after the whole wait");
    CHECK(o.on && o.spent, "...and its wait is spent");
    /* the demuxer asks again by itself (a reload, the next segment): at once now */
    for (int i = 0; i < 20; i++) {
        const double before = t;
        asked = 0;
        CHECK(hook_open(&o, &sv, &t, &asked) == AVERROR(ECONNREFUSED) && asked == 1 && t == before,
              "a later open in the same outage fails at once: 30 s in all, not 30 s each");
        t += 0.005;   /* (the demux loop's own pause) */
    }
    /* the server back: the open succeeds, and the next outage has its whole wait again */
    t = 400.0;
    asked = 0;
    CHECK(hook_open(&o, &sv, &t, &asked) == 0 && !o.on && !o.spent, "the server back: no outage");
    const struct server next = {500.0, 512.0, 0};
    t = 500.0;
    asked = 0;
    CHECK(hook_open(&o, &next, &t, &asked) == 0 && t >= 512.0 && t < 513.0 + 1e-9,
          "the next outage is waited out with its whole wait");
}

/* Opens one after the other in one outage (a playlist reload, then segments) share its wait. */
static void test_shared_wait(void)
{
    evo_live_outage o = {0};
    double t = 10.0;
    /* by hand: failures at 10, 18 and 26 s (opens that took 8 s each to fail), then past 40 s */
    CHECK(evo_live_outage_failed(&o, AVERROR(ETIMEDOUT), t) == 1 && o.tries == 1 && o.since == 10.0, "the first failure begins it");
    CHECK(evo_live_outage_failed(&o, AVERROR_EOF, 18.0) == 1 && o.since == 10.0, "the second is the same outage");
    CHECK(evo_live_outage_failed(&o, AVERROR(ECONNREFUSED), 26.0) == 1, "...and the third");
    CHECK(evo_live_outage_failed(&o, AVERROR(ECONNREFUSED), 40.5) == 0 && o.spent, "30 s after the first: no more waiting");
    CHECK(evo_live_outage_failed(&o, AVERROR(ECONNREFUSED), 41.0) == 0, "...nor for the next open");
}

static void test_answers_and_stops(void)
{
    /* the server back with a 404 for the segment asked for (it is gone): not waited
     * for, and the outage is over */
    evo_live_outage o = {0};
    const struct server sv = {20.0, 31.0, 1};
    double t = 20.0;
    int asked = 0;
    CHECK(hook_open(&o, &sv, &t, &asked) == AVERROR_HTTP_NOT_FOUND, "back with a 404: handed on");
    CHECK(t >= 31.0 && t < 32.0 + 1e-9 && !o.on && !o.spent, "...as soon as it answers, and the outage is over");
    /* a 404 with no outage: one try */
    t = 60.0;
    asked = 0;
    CHECK(hook_open(&o, &sv, &t, &asked) == AVERROR_HTTP_NOT_FOUND && asked == 1 && t == 60.0, "a 404 is never waited for");
    /* a stop while an outage is on leaves it as it is (the stream is closing) */
    evo_live_outage p = {0};
    CHECK(evo_live_outage_failed(&p, AVERROR(ECONNREFUSED), 5.0) == 1, "an outage begins");
    CHECK(evo_live_outage_failed(&p, AVERROR_EXIT, 6.0) == 0 && p.on && !p.spent && p.tries == 1, "a stop: not waited for, nothing changed");
    CHECK(evo_live_outage_failed(&p, 0, 7.0) == 0 && p.on, "no failure: nothing changed");
    /* a spent outage ends with the server's own answer too */
    evo_live_outage q = {0};
    q.on = q.spent = 1;
    q.tries = 31;
    CHECK(evo_live_outage_failed(&q, AVERROR_HTTP_FORBIDDEN, 99.0) == 0 && !q.on && !q.spent, "the server's own answer ends a spent outage");
}

/* A clock that does not move (clock_gettime failing reads 0): the tries bound it. */
static void test_stuck_clock(void)
{
    evo_live_outage o = {0};
    int waits = 0;
    while (evo_live_outage_failed(&o, AVERROR(ECONNREFUSED), 0.0) && waits < 1000)
        waits++;
    CHECK(waits == EVO_LIVE_OUTAGE_MAX_TRIES && o.spent, "a clock that stands still: as many tries as fit in the wait, no more");
    evo_live_outage back = {0};
    CHECK(evo_live_outage_failed(&back, AVERROR(ECONNREFUSED), 100.0) == 1, "an outage begins");
    CHECK(evo_live_outage_failed(&back, AVERROR(ECONNREFUSED), 90.0) == 0 && back.spent, "a clock that went back: no more waiting");
}

int main(void)
{
    test_errors();
    test_wait();
    test_outages();
    test_long_outage();
    test_shared_wait();
    test_answers_and_stops();
    test_stuck_clock();
    if (failures) {
        printf("liveoutage: %d failure(s)\n", failures);
        return 1;
    }
    printf("liveoutage: ok\n");
    return 0;
}
