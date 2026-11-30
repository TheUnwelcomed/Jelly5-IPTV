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

#include <string>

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

/* JELLY5_LIVEREMUX_V3: an HLS playlist's first line that is not a tag (Jellyfin's master
 * names its variant so), resolved against the playlist's own URL; empty when none. */
inline std::string first_entry(const std::string &m3u, const std::string &base)
{
    for (size_t at = 0; at < m3u.size();) {
        const size_t end = m3u.find('\n', at);
        std::string line = m3u.substr(at, end == std::string::npos ? std::string::npos : end - at);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (!line.empty() && line[0] != '#') {
            if (line.rfind("http://", 0) == 0 || line.rfind("https://", 0) == 0)
                return line;
            const std::string path = base.substr(0, base.find('?'));
            if (line[0] == '/') {   /* from the server's root */
                const size_t scheme = path.find("://");
                return path.substr(0, path.find('/', scheme == std::string::npos ? 0 : scheme + 3)) + line;
            }
            return path.substr(0, path.rfind('/') + 1) + line;
        }
        if (end == std::string::npos)
            break;
        at = end + 1;
    }
    return std::string();
}

} // namespace live_remux
