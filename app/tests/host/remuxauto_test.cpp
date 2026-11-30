/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of the automatic live remux's rule (src/live_remux.h): splices fed at
 * given times, and when the channel goes over to the server's remux.
 */
#include "live_remux.h"

#include <cstdio>
#include <vector>

static int s_failed = 0;

/* The splices at these times; the index of the one that made it go over, or -1. */
static int over_at(const std::vector<double> &times)
{
    live_remux::Watch w;
    for (size_t i = 0; i < times.size(); i++)
        if (live_remux::splice(w, times[i]))
            return (int)i;
    return -1;
}

static void expect(const char *what, const std::vector<double> &times, int want)
{
    const int got = over_at(times);
    if (got != want) {
        std::printf("FAIL %s: over at splice %d, expected %d\n", what, got, want);
        s_failed++;
    }
}

int main()
{
    expect("three splices in a minute", {0, 30, 60}, 2);
    expect("one stall's run of reconnects is one splice", {0, 2, 4, 6, 9.9}, -1);
    expect("a run, then two more: three", {0, 2, 4, 30, 60}, 4);
    expect("every 8 s: over at the third counted (0, 16, 32)", {0, 8, 16, 24, 32}, 4);
    expect("every 3 s: over at 24 s (0, 12, 24 counted)", {0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30}, 8);
    expect("Nicktoons, 7 jumps in 100 s", {5, 19, 33, 48, 62, 77, 91}, 2);
    expect("a lone :443 cut", {0}, -1);
    expect("two cuts in two minutes", {0, 90}, -1);
    expect("three, too far apart (140 s)", {0, 70, 140}, -1);
    expect("the last three within the window", {0, 70, 140, 189}, 3);
    expect("exactly 120 s is within", {0, 60, 120}, 2);
    expect("10 s after the last one counts", {0, 10, 20}, 2);
    expect("just under 10 s after does not count", {0, 9.99, 19.98}, -1);   /* 0, 19.98 counted; no third */
    {
        live_remux::Watch w;
        live_remux::splice(w, 100);
        live_remux::splice(w, 150);
        const bool over = live_remux::splice(w, 200);
        if (!over || live_remux::first_of_last(w) != 100) {
            std::printf("FAIL first_of_last: %d %.1f\n", over, live_remux::first_of_last(w));
            s_failed++;
        }
    }
    if (s_failed)
        return 1;
    std::printf("remuxauto: ok\n");
    return 0;
}
