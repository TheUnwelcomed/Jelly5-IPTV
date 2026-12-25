/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_EVENING_V1: a smack: that is what a great many jellyfish together are called.
 * More than a hundred very small ones, that find together into something - the time, a whale that
 * swims, a heart that beats, the name of somebody who lives there - hold it for a while, and drift
 * apart again. Each of them swims there by itself.
 */
#pragma once

#include "gfx/gfx.h"
#include "gfx/gfx_vector.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ui {

class Smack {
public:
    enum What { Loose, Words, Whale, Heart, Medusa, Star, Tree, Wave, Galaxy, Ring, Pumpkin, Burst, Note, Anchor, Whats };
    static constexpr int kMany = 132;
    /* Where they are to be, all of them somewhere in there, or coming from outside of it. */
    void begin(const gfx::Rect &room, uint32_t seed);
    /* What they are to be now, in that place; words: what it says, when it is that (letters, digits,
     * and a colon). */
    void into(What w, const std::string &words, const gfx::Rect &place, double now);
    What is() const { return m_what; }
    void live(double now, float dt);
    /* light: what the place glows in. */
    void draw(double now, float strength, uint32_t light);

private:
    struct One {
        gfx::Point at, v, up{0, -1};
        float beat = 0, size = 9, z = 0.5f, own = 0;
        int mark = -1;
        uint32_t color = 0xffffffffu, to = 0xffffffffu;
    };
    struct Mark {
        gfx::Point at;                  /* -1..1 from the middle of the place, by half its height */
        uint32_t color = 0;             /* 0: the place's own light */
        float along = 0;                /* where in it, 0..1: for what moves in it */
        int part = 0;
    };
    void line(const gfx::Point *p, int n, float each, uint32_t color, int part = 0, bool closed = false);
    gfx::Point now_at(const Mark &m, double now) const;
    float chance();

    std::vector<One> m_all;
    std::vector<Mark> m_marks;
    What m_what = Loose;
    double m_since = 0;
    gfx::Rect m_room{0, 0, 1920, 1080}, m_place{460, 240, 1000, 560};
    uint32_t m_seed = 1;
    gfx::Drawing m_bodies, m_light;
};

} // namespace ui
