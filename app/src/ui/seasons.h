/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: what a season brings to the sea of ui/world_sea.cpp besides December's
 * lights (ui/station.h): fireworks on New Year's Eve, pumpkins on the sea bed in late October.
 */
#pragma once

#include "gfx/gfx.h"

#include <cstdint>
#include <vector>

namespace ui {

/* They go up from the masts, and under water they fall slowly. */
class Fireworks {
public:
    /* a, b: seconds between two of them, at least and at most; few: for a small window. */
    void live(double now, float dt, float a, float b, bool few);
    void draw(float strength) const;
    /* Where one burst just now, for who takes fright: true once for each. */
    bool burst(gfx::Point *at);

private:
    static constexpr int kSparks = 46;
    struct One {
        gfx::Point from, at;
        double up = 0, bursts = 0;       /* when it left, and when it opens */
        float reach = 200;
        uint32_t color = 0, other = 0, own = 0;
        int shape = 0;                   /* 0 a ball, 1 a ring, 2 a jellyfish: a bell, and threads that hang from it */
        bool open = false;
    };
    float chance();
    std::vector<One> m_all;
    double m_next = 0, m_now = 0;
    uint32_t m_seed = 0x9e3779b9u;
    gfx::Point m_burst;
    bool m_has_burst = false;
};

/* A few pumpkins on the sea bed, a light in each. */
void draw_pumpkins(double now, float strength);

} // namespace ui
