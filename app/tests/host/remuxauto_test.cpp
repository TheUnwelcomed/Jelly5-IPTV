/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of the automatic live remux's rule (src/live_remux.h): splices fed at
 * given times, and when the channel goes over to the server's remux; the playlist
 * entry its warm-up asks for (first_entry); the channels whose remux failed lately
 * (Failures); and where a channel starts (starts_on_remux, remembers).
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
    {
        const std::string master = "https://h/jellyfin/videos/abc/master.m3u8?&DeviceId=d&ApiKey=k";
        struct Case { const char *what, *m3u, *want; } cases[] = {
            {"Jellyfin's master, its variant beside it",
             "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=4000000,CODECS=\"avc1.640028,mp4a.40.2\"\nlive.m3u8?DeviceId=d&ApiKey=k\n",
             "https://h/jellyfin/videos/abc/live.m3u8?DeviceId=d&ApiKey=k"},
            {"CRLF and a trailing space", "#EXTM3U\r\n#EXT-X-STREAM-INF:BANDWIDTH=1\r\nmain.m3u8?x=1 \r\n",
             "https://h/jellyfin/videos/abc/main.m3u8?x=1"},
            {"from the server's root", "#EXTM3U\n/jellyfin/videos/abc/live.m3u8?x", "https://h/jellyfin/videos/abc/live.m3u8?x"},
            {"a whole URL", "#EXTM3U\nhttp://other:8096/v.m3u8\n", "http://other:8096/v.m3u8"},
            {"no entry", "#EXTM3U\n#EXT-X-ENDLIST\n\n", ""},
            {"empty", "", ""},
        };
        for (const Case &k : cases) {
            const std::string got = live_remux::first_entry(k.m3u, master);
            if (got != k.want) {
                std::printf("FAIL first_entry %s: '%s'\n", k.what, got.c_str());
                s_failed++;
            }
        }
    }
    {
        using live_remux::failed_lately;
        const double end = live_remux::kFailedS;
        live_remux::Failures f;
        struct Check { const char *what; bool got, want; };
        std::vector<Check> checks;
        checks.push_back({"none failed yet", failed_lately(f, "cn", 0), false});
        live_remux::failed(f, "cn", 100);
        checks.push_back({"failed just now", failed_lately(f, "cn", 100), true});
        checks.push_back({"just before the window ends", failed_lately(f, "cn", 100 + end - 0.01), true});
        checks.push_back({"when the window ends", failed_lately(f, "cn", 100 + end), false});
        checks.push_back({"another channel", failed_lately(f, "boom", 101), false});
        live_remux::failed(f, "cn", 200);   /* again: the window starts over */
        checks.push_back({"failed again: from the second", failed_lately(f, "cn", 100 + end + 50), true});
        live_remux::failed(f, "boom", 200 + end);   /* cn's has run out by then */
        checks.push_back({"an old one is let go", f.at.count("cn") == 0 && f.at.count("boom") == 1, true});
        checks.push_back({"the new one stays", failed_lately(f, "boom", 200 + end + 1), true});
        for (const Check &c : checks)
            if (c.got != c.want) {
                std::printf("FAIL Failures %s: %d\n", c.what, c.got);
                s_failed++;
            }
    }
    {
        /* V5: where a channel starts, and what Automatisk remembers */
        using namespace live_remux;
        struct Start { const char *what; int mode; bool moved, failed, want; } starts[] = {
            {"Av, never", kOff, true, false, false},
            {"Automatisk, a channel it has not moved", kAutomatic, false, false, false},
            {"Automatisk, a channel it moved", kAutomatic, true, false, true},
            {"Automatisk, moved but its remux failed lately", kAutomatic, true, true, false},
            {"Alltid", kAlways, false, false, true},
            {"Alltid, its remux failed lately", kAlways, false, true, false},
        };
        for (const Start &k : starts)
            if (starts_on_remux(k.mode, k.moved, k.failed) != k.want) {
                std::printf("FAIL starts_on_remux %s\n", k.what);
                s_failed++;
            }
        if (remembers(kAlways) || remembers(kOff) || !remembers(kAutomatic)) {
            std::printf("FAIL remembers: only what Automatisk chose\n");
            s_failed++;
        }
    }
    if (s_failed)
        return 1;
    std::printf("remuxauto: ok\n");
    return 0;
}
