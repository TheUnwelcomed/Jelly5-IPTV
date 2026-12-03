/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of JELLY5_LIVECUSHION_V4 (src/live_cushion.h): the step a live
 * channel's next refill takes.
 */
#include "live_cushion.h"

#include <cmath>
#include <cstdio>

static int failures;

#define CHECK(cond, what)                                        \
    do {                                                         \
        if (!(cond)) {                                           \
            std::printf("FAIL: %s (line %d)\n", what, __LINE__); \
            failures++;                                          \
        }                                                        \
    } while (0)

using live_cushion::kStepDownS;
using live_cushion::kTopStep;
using live_cushion::step_after;

/* The refill ladder as nuvio_player.cpp has it for a raw stream (live_cushion_us). */
static double raw_cushion_s(int step)
{
    static const double kRaw[] = {2, 3, 4, 6, 8};
    return kRaw[step < 0 ? 0 : step > kTopStep ? kTopStep : step];
}

/* A play: stalls at the given seconds; the step each refill takes, as the player
 * counts them (step_after, then one more refill). */
static int play(const double *at, int n, int *steps)
{
    int rebuffers = 0;
    double last = -1e9;
    for (int i = 0; i < n; i++) {
        rebuffers = step_after(rebuffers, at[i] - last);
        steps[i] = rebuffers;
        rebuffers++;
        last = at[i];
    }
    return rebuffers;
}

static void test_rule()
{
    CHECK(step_after(0, 1e9) == 0, "the first refill takes the first step");
    CHECK(step_after(3, 30.0) == 3, "a stall soon after: the step is kept");
    CHECK(step_after(3, 300.0) == 3, "five minutes after (it went back to the first at 120 s): kept");
    CHECK(step_after(3, kStepDownS - 1.0) == 3, "...just under ten minutes: kept");
    CHECK(step_after(3, kStepDownS) == 2, "ten minutes without a stall: one down");
    CHECK(step_after(3, 2.5 * kStepDownS) == 1, "twenty-five minutes: two down");
    CHECK(step_after(3, 3 * kStepDownS) == 0, "thirty: back to the first");
    CHECK(step_after(3, 1e9) == 0, "hours: the first");
    CHECK(step_after(9, 10.0) == kTopStep, "more refills than steps: the last step");
    CHECK(step_after(9, kStepDownS) == kTopStep - 1, "...and down from the last, not from the count");
    CHECK(step_after(-2, 10.0) == 0, "never under the first");
    CHECK(step_after(2, 0.0) == 2, "no time since: kept");
    CHECK(step_after(2, -5.0) == 2, "a clock that went back: kept");
    CHECK(step_after(2, std::nan("")) == 2, "no time at all: kept");
}

static void test_plays()
{
    int steps[8];
    /* Cartoon Network West played directly, 2026-11-29: stops at 8, 444, 744, 1171 s.
     * Before V4 each one was the first step (2 s); now each takes the next. */
    const double west[] = {8, 444, 744, 1171};
    play(west, 4, steps);
    CHECK(steps[0] == 0 && steps[1] == 1 && steps[2] == 2 && steps[3] == 3, "a feed that falls behind every few minutes climbs");
    CHECK(raw_cushion_s(steps[3]) == 6.0, "...to 6 s by its fourth stop");
    /* A channel that stalls once, and again an hour later: the short cushion again. */
    const double once[] = {30, 3630};
    play(once, 2, steps);
    CHECK(steps[0] == 0 && steps[1] == 0, "one stall an hour: the first step both times");
    /* A run of stalls (a feed at about 0.6x, 2026-11-29): to the top and kept there. */
    const double run[] = {10, 25, 40, 60, 80, 100, 120, 140};
    play(run, 8, steps);
    CHECK(steps[0] == 0 && steps[4] == kTopStep && steps[7] == kTopStep, "a run of stalls reaches the last step and stays");
    /* After the run, twenty minutes without a stall: two steps down. */
    int r = play(run, 8, steps);
    CHECK(step_after(r, 140 + 2 * kStepDownS - 140) == kTopStep - 2, "twenty quiet minutes after a run: two down");
}

/* JELLY5_LIVEHOLD_V1: what a channel's start waits to hold, and for how long. */
static void test_hold()
{
    using live_cushion::start_hold_us;
    using live_cushion::start_wait_ms;
    const long long raw = 2000000, list = 3000000;   /* the cushion a start always waited for */
    CHECK(start_hold_us(0, raw) == raw && start_hold_us(0, list) == list, "off: the cushion a start always had");
    CHECK(start_wait_ms(0) == 8000, "...and the 8 s it could always wait");
    CHECK(start_hold_us(-5, raw) == raw && start_wait_ms(-5) == 8000, "a value under 0: as off");
    CHECK(start_hold_us(18, raw) == 18000000 && start_hold_us(18, list) == 18000000, "18 s: that much is held");
    CHECK(start_wait_ms(18) == 9000, "...waited for half as long at most");
    CHECK(start_wait_ms(6) == 8000 && start_wait_ms(12) == 8000, "a short buffer: the 8 s a start could always wait");
    CHECK(start_wait_ms(24) == 12000 && start_wait_ms(30) == 15000, "24 and 30 s: 12 and 15 s");
    CHECK(start_hold_us(1, list) == list, "never under the cushion it always waited for");
    CHECK(live_cushion::kHoldDefaultS == 18, "the default: three 6 s segments, a phone's distance behind live");

    /* A start as the player and the demuxer make it: content comes in as `got(t)` seconds
     * of the channel by t seconds after the open; the picture starts when the buffer is
     * held or the wait is over. -> the wait, and what is held then. */
    struct Start { double waited, held; };
    auto start = [](int hold_s, double head_start_s, double rate) {
        const double need = start_hold_us(hold_s, 2000000) / 1e6, limit = start_wait_ms(hold_s) / 1e3;
        for (double t = 0.0;; t += 0.1) {
            const double got = head_start_s + rate * t;
            if (got >= need || t >= limit)
                return Start{t, got};
        }
    };
    /* a provider's connection that begins 25 s back and sends that at once (20 of 37
     * starts in the logs): no wait to speak of, and the whole buffer held */
    const Start burst = start(18, 25.0, 1.0);
    CHECK(burst.waited < 0.2 && burst.held >= 18.0, "a head start of 25 s: starts at once with 18 s held");
    /* a feed with no head start, at the speed it airs: waits the 9 s, holds what came */
    const Start plain = start(18, 0.0, 1.0);
    CHECK(plain.waited >= 9.0 && plain.waited < 9.2 && plain.held >= 9.0 && plain.held < 9.3,
          "no head start: the wait ends at 9 s, with 9 s held");
    /* part of a head start: the rest comes at the speed it airs */
    const Start part = start(18, 12.0, 1.0);
    CHECK(part.waited >= 5.9 && part.waited < 6.2 && part.held >= 18.0, "12 s of head start: 6 s more for the rest");
    /* off: as a start always was */
    const Start off = start(0, 0.0, 1.0);
    CHECK(off.waited >= 1.9 && off.waited < 2.2 && off.held < 2.2, "off: 2 s held after 2 s");
    /* a feed that is paused as the channel opens: the wait ends, the start is not held up */
    const Start paused = start(18, 1.0, 0.0);
    CHECK(paused.waited >= 9.0 && paused.waited < 9.2, "a feed that sends nothing: started after the wait all the same");
}

int main()
{
    test_rule();
    test_plays();
    test_hold();
    if (failures) {
        std::printf("livecushion: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("livecushion: ok\n");
    return 0;
}
