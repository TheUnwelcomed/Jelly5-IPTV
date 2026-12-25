/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_FRIENDS_V1: a hermit crab. It has moved into what it found: in the cinema of
 * Atlantis a small vase that an Athenian painted, on the reef somebody's box of popcorn. It walks
 * about, stops, has a meal, and is not at home to anyone larger than itself.
 */
#pragma once

#include "gfx/gfx.h"
#include "gfx/gfx_vector.h"
#include "ui/brood.h"

#include <cstdint>

namespace ui {

class Hermit {
public:
    enum House { Vase, Box };
    /* How high the ground is there. */
    using Ground = float (*)(float x);
    /* It keeps between these two, and off `not_there` (its lap). */
    void live(Ground ground, float from, float to, float not_there, const Brood &others, double now, float dt);
    void draw(Ground ground, House house, float size, double now, float strength);

private:
    float chance();
    enum Does { Walks, Stands, Eats, Hides } m_does = Stands;
    float m_x = -1, m_way = 1, m_look = 1, m_walk = 0, m_hid = 0, m_eats = 0;
    double m_until = 0, m_meal = 0;
    uint32_t m_seed = 0x2545f491u;
    gfx::Drawing m_is;
};

} // namespace ui
