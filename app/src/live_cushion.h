/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_LIVECUSHION_V4: the step a live channel's next refill takes on
 * the cushion ladder (nuvio_player.cpp, live_cushion_us: 2, 3, 4, 6 and 8 s for a
 * raw stream; 3, 4, 6 and 8 s for a playlist). It went back to the first after
 * 120 s without a stall, so a channel whose feed falls behind every few minutes
 * refilled 2 s every time and stalled again: on 2026-11-29 Cartoon Network West
 * played directly stopped at 8, 444, 744 and 1171 s, each one "rebuffer #1", where
 * a phone and a browser, which stay further behind live, play it through. The feed
 * is the same feed all evening, so the step is kept and comes down one for every ten
 * minutes without a stall: a channel that keeps stalling ends up held further
 * behind live, about as far as a phone holds it, and one that stalled once comes
 * back to the short cushion. Tested by tests/host/livecushion.sh.
 */
#pragma once

namespace live_cushion {

constexpr int kTopStep = 4;            /* the ladder's last step (a playlist's is 3: live_cushion_us clamps) */
constexpr double kStepDownS = 600.0;   /* a step down for every this long without a stall */

/* The step the next refill takes: `step` refills so far, the last one began
 * `quiet_s` ago. */
inline int step_after(int step, double quiet_s)
{
    if (step > kTopStep)
        step = kTopStep;
    if (step <= 0 || !(quiet_s > 0.0))
        return step > 0 ? step : 0;
    const double down = quiet_s / kStepDownS;
    return down >= step ? 0 : step - static_cast<int>(down);
}

} // namespace live_cushion
