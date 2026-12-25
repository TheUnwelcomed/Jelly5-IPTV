/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: the name in lights, where the wordmark stands. The letters are the
 * neon sign's in TheUnwelcomed's design (a grid of 4 by 6), with digits and a few signs added in the
 * same hand, so it can say whatever the viewer has typed. Each theme lights them its own way.
 */
#pragma once

#include "gfx/gfx.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ui {

class Sign {
public:
    enum Style {
        Tubes,      /* neon: comes on letter by letter, one tube or another not quite well */
        Bulbs,      /* a cinema's: light bulbs, and a light that runs along them */
        Pixels,     /* a games arcade's: big square dots */
        Motes,      /* glowing plankton, that gathers into the letters */
    };
    struct Look {
        Style    style = Tubes;
        uint32_t color = 0xffff2d3fu, core = 0xfffff1eeu, off = 0xff3a1018u;
        float    lit = 1;               /* 0: it is day, nobody has switched it on */
        bool     ill = false;           /* the server does not answer: it flickers out */
    };
    static constexpr int kMost = 14;    /* letters */

    /* What it says: letters, digits, spaces and - . ! ? & + ' ; anything else is left out, small
     * letters are the large ones, and those with an accent go without. */
    static std::string readable(const std::string &text);
    void says(const std::string &text);
    const std::string &text() const { return m_text; }

    float width(float height) const;    /* so high */
    /* since: seconds since it was switched on (or changed); breath: 0..1, the jellyfish's beat. */
    void draw(float x, float top, float height, const Look &look, double now, double since, float breath, float opacity);
    /* The middle of the top of its letters, for one who wants to sit there. */
    gfx::Point seat(int letter, float x, float top, float height) const;
    int letters() const { return (int)m_letters.size(); }
    /* One of them by itself: its strokes on that grid (6 high), and how wide it is. */
    static std::vector<std::vector<gfx::Point>> strokes(char c, float *wide);

private:
    struct Letter {
        float x = 0, wide = 4;                              /* in the grid's measure, from the sign's left */
        std::vector<std::vector<gfx::Point>> strokes;
        gfx::Drawing dark, glow, core;                      /* Tubes: made once for a size and a colour */
        std::vector<gfx::Point> dots;                       /* the others: along its strokes, evenly */
        int first = 0;
    };
    void make_tubes(float unit, const Look &look);
    float power(int letter, const Look &look, double now, double since, float breath) const;

    std::string m_text;
    std::vector<Letter> m_letters;
    float m_wide = 0, m_unit = 0;
    uint32_t m_for = 0;
    int m_dots = 0;
    Style m_dots_for = Tubes;
    mutable gfx::Drawing m_live, m_live_light;
};

} // namespace ui
