/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_LIVEREMUX_V2: when a channel played directly has been spliced by
 * reconnects often enough to go over to the server's remux (Innstillinger, Direkte-TV,
 * Pakk om på serveren: Automatisk). A splice is a reconnect that brought the stream back
 * from another point (evo_demux_splices); a reconnect that brought nothing back (the
 * server away) is none, so an outage goes on retrying the direct stream as before.
 *
 * Three splices within two minutes, each counted at least 10 s after the last one
 * counted: one stall's run of reconnects is one, a channel that reconnects every few
 * seconds goes over within about 30 s (2026-11-29: Nicktoons jumped 7 times in 100 s),
 * and a host's lone :443 cut, or two in the two minutes, keeps direct play.
 * Tested by tests/host/remuxauto.sh.
 */
#pragma once

namespace live_remux {

constexpr int kSplices = 3;
constexpr double kWindowS = 120.0;
constexpr double kApartS = 10.0;

struct Watch {
    double at[kSplices] = {};   /* when the last kSplices counted splices came (a ring) */
    int count = 0;              /* splices counted so far */
};

/* A splice at now_s. True when it is time to go over to the server's remux. */
inline bool splice(Watch &w, double now_s)
{
    if (w.count > 0 && now_s - w.at[(w.count - 1) % kSplices] < kApartS)
        return false;   /* the same run of reconnects */
    w.at[w.count % kSplices] = now_s;
    w.count++;
    return w.count >= kSplices && now_s - w.at[w.count % kSplices] <= kWindowS;
}

/* The first of the splices that made splice() true: the span they came in. */
inline double first_of_last(const Watch &w) { return w.at[w.count % kSplices]; }

} // namespace live_remux
