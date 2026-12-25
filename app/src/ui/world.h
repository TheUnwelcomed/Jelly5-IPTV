/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: the place behind the pages, one for each theme (ui/theme.h). There
 * is one of it for the app, and one more for each window of it in the settings: each lives for
 * itself, and nothing in it is a film.
 */
#pragma once

#include "gfx/gfx.h"

#include <cstdint>
#include <memory>

namespace ui {

/* A light and what goes with it. */
struct Glowing {
    uint32_t line = 0xffff2d3fu;            /* the colour itself: a line, a letter's edge */
    uint32_t deep = 0xff7a0010u;            /* in the dark */
    uint32_t core = 0xffff5564u;            /* near its middle */
    uint32_t pale = 0xffe8e6e3u;            /* what it is lit up in */
};
Glowing glowing(uint32_t rgb);
/* A colour made for the red light, in another. */
uint32_t hued(uint32_t c, uint32_t neon);
uint32_t blend(uint32_t a, uint32_t b, float t);

class World {
public:
    struct See {
        double now = 0;
        float dt = 0;
        float night = 1;                    /* a place that has a day and a night: how much of the night it is */
        float hour = 22;                    /* 0..24 */
        float day_gone = 0.4f;              /* 0 it has just begun .. 1 the night comes on; below 0 or past 1: it is night */
        float calm = 1;                     /* 1: things to read stand before it */
        gfx::Rect eye{0, 0, 0, 0};          /* what the viewer is on */
        double eye_since = 0;
        gfx::Rect quiet{0, 0, 0, 0};        /* something to read, with nothing between it and the water */
        gfx::Rect open[3];                  /* where the water is open: no page's things stand there */
        int opens = 0;
        bool pictured = false;              /* the page's ground is a title's picture: only what is near is drawn */
        int life = 1, mood = 1;
        uint32_t neon = 0xffff2d3fu;
        int season = 0;                     /* 1 December's lights, 2 October's pumpkins, 3 New Year's Eve */
        bool window = false;                /* it is one in the settings: small */
        int best = 0;                       /* the best score in the console's own game */
    };
    virtual ~World() = default;
    virtual void live(const See &s) = 0;
    /* All of it; then what is near, which may go over a title's picture too. */
    virtual void back(const See &s, float strength) = 0;
    virtual void near(const See &s, float strength) = 0;
    /* Over everything the page has: who comes to the glass. */
    virtual void glass(const See &s, float strength) { (void)s, (void)strength; }
};

std::unique_ptr<World> make_sea();          /* theme::Station and theme::Reef */
std::unique_ptr<World> make_premiere();
std::unique_ptr<World> make_arcade();
std::unique_ptr<World> make_abyss();

} // namespace ui
