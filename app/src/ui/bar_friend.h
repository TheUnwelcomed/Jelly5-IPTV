/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: the jellyfish from the search bar, and its console, at home beside
 * the name at the top of every page. It is the same creature (ui/jelly.h) and does as it likes
 * there; now and then it swims over to the tab the viewer is on and sits down on its corner, comes
 * along when he goes to another, and goes home again when it has seen enough. Sometimes it takes
 * the console with it.
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/jelly.h"

namespace ui {

class BarFriend {
public:
    /* tab: the one the viewer is on; busy: he is going from one to another just now; home: where the
     * console stands (its foot). a: how much of the bar there is, dy: how far it has slid. */
    void draw(const gfx::Rect &tab, bool busy, gfx::Point home, float a, float dy, double now, float dt);
    /* It is down in the indexers' button (ui/search.cpp), this frame. */
    static void elsewhere(double now) { s_elsewhere = now; }

private:
    enum Is { Home, Going, Sits, Homeward };
    float chance();

    static double s_elsewhere;
    Jelly m_jelly;
    bool m_born = false, m_carries = false;
    Is m_is = Home;
    double m_until = 0, m_noticed = -1;
    float m_seat = 0, m_in = 0;
    uint32_t m_seed = 5;
};

} // namespace ui
