/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_CINEMA_V1: figures in the manner of the painters of Athens, who left them in
 * the orange of the clay on a black glaze, with thin lines in them, some white and some wine red.
 * Here they move. The cinema of Atlantis (ui/world_premiere.cpp) has its walls painted by them, its
 * films drawn by them, and its frames and panels hemmed with their borders.
 */
#pragma once

#include "gfx/gfx.h"
#include "gfx/gfx_vector.h"

#include <cstdint>

namespace ui {
namespace attic {

struct Paint {
    uint32_t clay = 0xffe8702cu, ink = 0xff0d0b0eu, white = 0xfff0e2c8u, wine = 0xff8a2028u;
};
/* The same, all of it so much to be seen. */
Paint faded(const Paint &c, float a);

/* Where a figure stands: its own right is `way`, and it leans over by `turn`; round: how much of its
 * width is left where it goes round a vase. */
struct Pose {
    gfx::Point at;
    float size = 100, way = 1, turn = 0, round = 1;
    gfx::Point operator()(float u, float v) const;
};

/* t: its own time, in seconds. */
void medusa(gfx::Drawing &d, const Pose &p, double t, const Paint &c, bool rich = true);        /* size: half its width; at: its rim */
void dolphin(gfx::Drawing &d, const Pose &p, double t, const Paint &c, float bend = 0);         /* size: its length */
void ship(gfx::Drawing &d, const Pose &p, double t, const Paint &c, float wind = 1);            /* size: its length */
void octopus(gfx::Drawing &d, const Pose &p, double t, const Paint &c, float awake = 1);        /* size: the length of an arm */
void fish(gfx::Drawing &d, const Pose &p, double t, const Paint &c, bool white = false);
/* One arm of something larger, up from below: curl 0..1. */
void arm(gfx::Drawing &d, gfx::Point foot, float high, float side, float curl, double t, const Paint &c);

/* --- the borders, from one place to another; high: to the left of that way */
/* The Greek key; run: it goes along by itself, so many of its own lengths. */
void key(gfx::Drawing &d, gfx::Point from, gfx::Point to, float high, uint32_t c, float run = 0);
void waves(gfx::Drawing &d, gfx::Point from, gfx::Point to, float high, uint32_t c, float run = 0, float rises = 1);
void tongues(gfx::Drawing &d, gfx::Point from, gfx::Point to, float high, uint32_t c, uint32_t between);
void disc(gfx::Drawing &d, gfx::Point at, float r, uint32_t c, float ry = 0);

} // namespace attic
} // namespace ui
