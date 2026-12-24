/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_FRESH_V1: when what the screens show is asked for again, so that what
 * came into the library while the app is open is seen without starting it again.
 *
 * The server says over its socket that the library changed (LibraryChanged; up to half a
 * minute after the last of what a scan added). What it could not say is found all the same:
 * the socket was down, the console slept, a long scan is still under way. So rows older than
 * a few minutes are asked for again while they are looked at, and at once when a tab is
 * opened onto rows more than a minute old.
 *
 * Only the deciding is here (host-tested, tests/host/fresh.sh); main.cpp does the asking.
 */
#pragma once

#include <ctime>

namespace fresh {

constexpr double kSettle = 2;        /* such messages come in a row: once for all of them */
constexpr double kBetween = 15;      /* never more often than this */
constexpr double kAgain = 60;        /* what did not come: asked for again so much later */
constexpr time_t kOld = 5 * 60;      /* old, while looked at */
constexpr time_t kOldTab = 60;       /* old, as a tab is opened */

class Clock {
public:
    /* A new sign-in: its rows are on their way. */
    void start(double now, unsigned said)
    {
        m_seen = said;
        m_asked = now;
        m_due = -1;
        m_changed = false;
    }
    /* loaded: when the rows last came, by the wall clock (the time a console sleeps counts);
     * 0: not yet. */
    void tab_opened(double now, time_t wall, time_t loaded)
    {
        if (loaded > 0 && older(wall, loaded, kOldTab))
            m_due = now;
    }
    /* What was asked for did not come: once more, in a while. */
    void again(double now)
    {
        if (m_due < 0)
            m_due = now + kAgain;
    }
    /* Each pass of the main loop. said: how many times the server said so. looking: somebody
     * is (not the screensaver, not without the server). True: ask now. */
    bool ask(double now, time_t wall, unsigned said, time_t loaded, bool looking)
    {
        if (said != m_seen) {
            m_seen = said;
            m_changed = true;
            if (m_due < 0)
                m_due = now + kSettle;
        }
        if (!looking || now - m_asked < kBetween)
            return false;
        const bool old = loaded > 0 && older(wall, loaded, kOld) && now - m_asked >= kAgain;
        if (!old && (m_due < 0 || now < m_due))
            return false;
        m_asked = now;
        m_due = -1;
        return true;
    }
    /* Once after ask(): whether the server had said so (else only the time had passed). */
    bool take_changed()
    {
        const bool c = m_changed;
        m_changed = false;
        return c;
    }

private:
    /* (a clock set back counts too: which is right is not known then) */
    static bool older(time_t wall, time_t loaded, time_t than) { return wall - loaded > than || wall < loaded - 5; }

    unsigned m_seen = 0;
    double m_due = -1, m_asked = -1e9;
    bool m_changed = false;
};

} // namespace fresh
