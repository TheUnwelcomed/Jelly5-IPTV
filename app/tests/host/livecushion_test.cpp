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

int main()
{
    test_rule();
    test_plays();
    if (failures) {
        std::printf("livecushion: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("livecushion: ok\n");
    return 0;
}
