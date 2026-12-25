/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: small fish, in shoals. Nobody leads them. Each keeps near the
 * others and goes as they go, but not too near; together they are after somewhere to be; and
 * what rushes by, or a jellyfish that comes too close, scatters them until they find together.
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/brood.h"

#include <cstdint>
#include <vector>

namespace ui {

class Shoals {
public:
    struct Fish {
        gfx::Point at, v;
        float size = 10, tail = 0, own = 0, fright = 0;
        int shoal = 0;
    };
    /* room: where they may be; quiet: where they are not to be. */
    void live(const gfx::Rect &room, const gfx::Rect &quiet, const std::vector<Brood::One> &jellies, double now, float dt);
    void rush(gfx::Point at, gfx::Point way, float reach);
    /* water: what they are seen through; so much of that. */
    void draw(uint32_t water, float strength, float dx = 0) const;

private:
    static constexpr int kShoals = 3;
    struct Shoal {
        gfx::Point to;
        double until = 0;
    } m_shoal[kShoals];
    std::vector<Fish> m_all;
    uint32_t m_seed = 77;
    float chance();
    mutable gfx::Drawing m_drawing;
};

} // namespace ui
