/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_ADRIFT_V1: the jellyfish of ui/jelly.h seen from close by, a few hundred
 * pixels across: the same one, with what there is no room for in a button. Its bell is glass
 * that catches light, with the four rings of a moon jelly in it; its arms are lace; a light
 * runs down it with every beat, and on down the tentacles.
 */
#pragma once

#include "ui/jelly_draw.h"

namespace ui {
namespace jelly {

/* Something that is laid round its bell: letters. */
class OnBell {
public:
    virtual ~OnBell() = default;
    /* near: on the side towards the viewer, else on the far one, seen through it. */
    virtual void draw(const View &view, const Body &body, bool near, float light, double now) const = 0;
};

/* How it is lit just now. */
struct Shine {
    double now = 0;
    float glow = 0.6f;               /* its own light, 0 to a little over 1 */
    float wave = 2;                  /* where on its bell this beat's light is: 0 its top .. 1 its rim, then gone */
    float wound = 0;                 /* 1: its tentacles are round the console */
    float awake = 1;
    float light[kTentacles] = {};    /* how far down each tentacle a light is, 0..1 */
    float on = 0;                    /* the console's own light */
    float fan = 0;                   /* how far the wheel in it has turned (radians) */
    const gfx::Texture *label = nullptr;     /* a picture on its bell, seen from above, */
    float label_in = 0;              /* and how much of it there is */
    const OnBell *name = nullptr;
    float gold = -1;                 /* a golden cartridge in the console's slot, so far down (1: all the way); below 0: none */
    unsigned bare = 0;               /* a bit for each tentacle that is not drawn: something else hangs there */
};

/* All of it, and the console if it has one by it (else null). */
void draw_large(const View &view, const Body &body, const Vec (*rope)[kNodes], const Stand *box, const Shine &shine);
void draw_large_bell(const View &view, const Body &body, const Shine &shine);
/* lamp: where the jellyfish is, and how strong its light. */
void draw_large_console(const View &view, const Stand &stand, Vec lamp, float strength, const Shine &shine);

} // namespace jelly
} // namespace ui
