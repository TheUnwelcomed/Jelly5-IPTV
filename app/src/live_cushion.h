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

/*
 * JELLY5_LIVEHOLD_V1 (Innstillinger, Direkte-TV, Direkte-TV-buffer): a channel's
 * picture starts once this much of it is held, and it plays that far behind what
 * arrives from then on, as a phone or a browser does on the server's HLS: there
 * the player starts three segments from the newest (RFC 8216, 6.3.3), 18 s with
 * Jellyfin's 6 s segments, and nothing ever brings it closer. Jelly5 started on 2
 * to 3 s. An IPTV feed comes in bursts with pauses between: on 2026-11-29 Cartoon
 * Network West, which a phone and a browser played through, held 7 to 13 s in
 * Jelly5 and stopped each time the feed paused for longer than was held (at 444,
 * 744 and 1171 s); the stack's proxy measured pauses of 9.8 s in two minutes of
 * it, and of up to 16.4 s in 86 hours of all channels.
 *
 * The wait is short where the feed brings a head start, as a provider's
 * connection does (it begins some 20 s back and sends that at once): in 20 of 37
 * channel starts in the logs of 2026-11-2x, 18 s of the channel had arrived
 * within 10 s of the button, in 15 of them within 6 s. Where it comes no faster
 * than it airs, every second held is a second waited, so the wait is bounded: half
 * the buffer, and not under the 8 s a start could always wait. What is short of
 * the buffer then is made up by the first pause, once (a stop adds its length to
 * the distance behind live, and nothing takes it back). 0: off, the cushion a
 * start always had, and the setting's default: the user's long test of the version
 * without this (6696872, 2026-12-23) found live TV steady as it was. The same at a
 * reopen (the connection broke off, the decoder was changed): it joins the channel
 * where it airs, with nothing held.
 */

/* What a channel's start (or reopen) waits to hold: the buffer asked for, and not
 * less than `base_us`, the cushion it always waited for. */
inline long long start_hold_us(int hold_s, long long base_us)
{
    const long long hold = hold_s > 0 ? hold_s * 1000000LL : 0;
    return hold > base_us ? hold : base_us;
}

/* ...and for how long at most, ms. */
inline int start_wait_ms(int hold_s)
{
    const int half = hold_s > 0 ? hold_s * 500 : 0;
    return half > 8000 ? half : 8000;
}

} // namespace live_cushion
