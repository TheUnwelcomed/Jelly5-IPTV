/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_TIDES_V1: what goes on out there that nobody decides. A storm comes over the
 * sea and goes again; some nights the water itself shines where something moves; the current turns and
 * takes hold of everybody; and now and then something large goes by, far out. It is one weather for
 * all the places a theme is, and each has it in its own way. And while the days go, things grow.
 */
#pragma once

#include "gfx/gfx.h"
#include "gfx/gfx_vector.h"

#include <cstdint>

namespace ui {

struct Tides {
    float storm = 0;                    /* 0..1: how much of one there is over the sea */
    float bolt = 0;                     /* its lightning, just now */
    float bloom = 0;                    /* 0..1: the water shines where something moves */
    float current = 0;                  /* -1..1: how hard the water goes, and which way */
    float warm = 0;                     /* -1..1: the light is colder or warmer than it usually is */
    float grown = 0;                    /* 0 the first day .. 1 after a long while */
    int days = 0;

    /* Somebody large that goes by. */
    struct Passing {
        enum What { Nobody, Whale, Ray, Turtle, Sunfish, Squid, Herring, Shark, Oarfish, SeaHorse, Whats } what = Nobody;
        float go = 0;                   /* 0 not here yet .. 1 gone again */
        float side = 1;                 /* the way it goes: 1 to the right */
        float deep = 0.5f;              /* 0 high up .. 1 far down */
        uint32_t own = 1;
    } passing;
};

/* What changes it: once a frame. days: since somebody first lived there. */
class Weather {
public:
    void live(double now, float dt, int days);
    const Tides &is() const { return m_is; }
    /* For whoever wants to see one: that kind, now. */
    enum Kind { Calm, Storm, Bloom, Current, Kinds };
    void turn_to(Kind kind) { m_wants = kind, m_until = 0; }
    void pass(Tides::Passing::What what) { m_next = what, m_next_at = 0; }

private:
    float chance();
    Tides m_is;
    uint32_t m_seed = 0;
    int m_kind = Calm, m_wants = -1, m_was = Calm;
    double m_until = 0, m_bolt_at = 0, m_next_at = 0, m_began = 0, m_takes = 1;
    int m_next = -1;
    float m_way = 1;
};

/* Whoever passes, within that much of the screen; dark and pale: as it is seen through that much water.
 * line: only the lines of it, in that colour (0: filled). */
void draw_passing(gfx::Drawing &d, const Tides::Passing &p, const gfx::Rect &room, uint32_t dark, uint32_t pale, double now, uint32_t line = 0);

} // namespace ui
