/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: the drowned television station, TheUnwelcomed's design, drawn anew
 * here: masts whose beacons still blink, dishes that look up at nothing, a set that shows static, a
 * small boat with a lamp. Here a games console lies beside the set, still plugged in; and the
 * boat's lamp comes after what the viewer has chosen.
 *
 * It is a place, not a picture: the same one at night, and in the sunlight with a reef grown over
 * it. What stands still is drawn once (gfx::Drawing).
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/adrift_game.h"

#include <cstdint>
#include <vector>

namespace ui {

class Station {
public:
    /* Its colours, for the hour. */
    struct Look {
        uint32_t water[4];              /* from the surface down, at 0, 0.5, 0.82 and 1 */
        uint32_t glow, floor_glow;      /* the light about the jellyfish, and up from the sea bed */
        uint32_t shaft;                 /* light from above */
        uint32_t grid;                  /* the lines behind it all */
        uint32_t haze, far, hills, near, ground;    /* what stands there, from the farthest on */
        uint32_t line;                  /* what is drawn in lines: the boat, the set */
        uint32_t beacon;                /* clear: they are off */
        float reef = 0;                 /* 0 bare .. 1 all grown over */
        uint32_t neon = 0xffff2d3fu;    /* the light of the place */
    };
    static Look night(uint32_t neon = 0xffff2d3fu);
    static Look day();
    /* So much of the one, so much of the other. */
    static Look between(const Look &a, const Look &b, float t);
    /* All of it so much darker: behind something to read. */
    static Look darker(const Look &a, float k);

    /* What stands there: far off, and nearer, down at the edge of the screen. It is made once for a
     * look; two looks are kept, so one can come over the other as the day ends. */
    void back(const Look &look, float strength, float dx = 0);
    void front(const Look &look, float strength, float dx = 0);
    /* What moves in it: the beacons, the set and the console, the kelp. */
    void moving(const Look &look, double now, float strength, float dx = 0);
    /* The water goes that way, so hard (-1..1); and how much has grown there since the first day (0..1). */
    void tide(float current, float grown) { m_current = current, m_grown = grown; }
    /* What is on the television, if somebody plays; gold: how far across something of gold is, below 0
     * nothing. And whether there is a cartridge of that in the console. */
    void show(const adrift::DriftGame *game, float gold, bool cartridge) { m_game = game, m_gold = gold, m_cartridge = cartridge; }
    /* December: lights along the cables and up the masts. */
    void lights(double now, float strength, float dx = 0) const;

    /* The boat's lamp: it looks there, or by itself now here, now there. on: how bright. */
    void lamp_to(gfx::Point there, bool at_all) { m_there = there, m_aimed = at_all; }
    /* Where it is to lie; not at_all: where it likes. */
    void moor(gfx::Point there, bool at_all) { m_mooring = there, m_moored = at_all; }
    void boat(const Look &look, double now, float dt, float strength);
    /* How much of its light falls on a place. */
    float lit(gfx::Point p) const;
    /* It has come to rest: nothing in it moves but what always does. */
    bool settled() const { return m_still; }

    static constexpr gfx::Point kSet{816, 1046}, kConsole{958, 1050};
    static float floor(float x);        /* how high the sea bed is there */

private:
    struct Skin {
        gfx::Drawing back, front;
        uint32_t of = 0;                /* the look it was drawn for */
        int used = 0;
    };
    Skin &skin(const Look &look);
    void build(Skin &k, const Look &look);
    void set(const Look &look, double now, float strength, float dx);
    void kelp(const Look &look, double now, float strength, float dx);

    Skin m_skin[2];
    int m_uses = 0;
    gfx::Drawing m_near;
    std::vector<gfx::Point> m_beacons;
    std::vector<gfx::Point> m_strung;   /* where the lights hang */
    const adrift::DriftGame *m_game = nullptr;
    float m_gold = -1;
    bool m_cartridge = false;
    float m_current = 0, m_grown = 0;

    gfx::Point m_there{960, 300}, m_lamp;
    bool m_aimed = false, m_still = false, m_born = false;
    float m_angle = -1.1f, m_turning = 0, m_face = 1, m_on = 0;
    gfx::Point m_boat{355, 799}, m_mooring;
    bool m_moored = false;
};

/* A piece of coral, a branch at a time: from there up, so high to its first fork; `more` forks on. */
void draw_coral(gfx::Drawing &d, float x, float y, float h, float way, float wide, int more, uint32_t color, uint32_t tip, uint32_t seed);

} // namespace ui
