/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: the small jellyfish that live behind the pages. Each is as alive
 * as the one in the Search button (ui/jelly.h), only simpler made, for there may be a dozen.
 *
 * Its body swims: the bell pushes it the way its top points, and only while it closes; between
 * two beats it glides and sinks. So it comes in arcs, overshoots, and holds itself up by beating.
 * Its mind has a character it is born with (bold or shy, lazy or not, sociable or not) and moods
 * that come and go. It knows places to sit and things to see, tires of what it has looked at for
 * long and comes back to it later; it follows another, plays catch, says hello in light, comes to
 * the glass to look at the viewer, peeks out from behind the poster he has chosen, scatters when
 * something rushes by, and gets used to that. Nothing in it repeats.
 */
#pragma once

#include "gfx/gfx.h"

#include <cstdint>
#include <vector>

namespace ui {

/* What they know of the place they live in. */
struct Sea {
    struct Spot {
        gfx::Point at;
        float wide = 0;                 /* how much room there is */
    };
    gfx::Rect room{40, 60, 1840, 900};
    std::vector<Spot> seats;            /* where one can sit */
    std::vector<Spot> sights;           /* what there is to see */
    std::vector<gfx::Point> food;       /* what there is to eat: whoever has it takes it out of here */
    gfx::Rect quiet{0, 0, 0, 0};        /* there is something to read there: they keep off it */
    gfx::Rect chosen{0, 0, 0, 0};       /* what the viewer is on, if anything, */
    double chosen_since = 0;            /* and since when */
    gfx::Point lamp;                    /* where a light falls */
    float lamp_on = 0;
    float late = 0;                     /* 1: it is the middle of the night, they are sleepy */
};

class Brood {
public:
    /* Their colours. */
    struct Ink {
        uint32_t line = 0xffff2d3fu, deep = 0xff7a0010u, core = 0xffff5564u, pale = 0xffe8e6e3u;
        float glow = 1;
    };
    /* So many of them; lively: 0 sleepy .. 1 playful. They come and go by themselves. */
    void set(int many, float lively);
    void live(const Sea &sea, double now, float dt);
    /* Something rushed by there: so much, as far as that. The water goes along with it. */
    void rush(gfx::Point at, gfx::Point way, float reach, float much);
    /* The far ones, the near ones, or those at the glass: before all else. */
    enum Which { Far, Near, AtGlass };
    void draw(const Ink &ink, Which which, float strength, float dx = 0) const { draw(&ink, 1, which, strength, dx); }
    /* Each in one of these colours, always its own. */
    void draw(const Ink *inks, int n, Which which, float strength, float dx = 0) const;
    int many() const { return (int)m_all.size(); }

    struct One {
        /* --- what it is born with */
        uint32_t seed = 1, own = 0;
        float bold = 0.5f, lazy = 0.5f, social = 0.5f, nosy = 0.5f;
        float size = 40;                /* how wide its bell is when it is half way to the viewer */
        int ropes = 6;

        /* --- its body */
        gfx::Point at, v;
        float z = 0.4f, vz = 0;         /* 0 far off .. 1 at the glass */
        float angle = 0, turning = 0;   /* its top: 0 up, to the right from there */
        float beat = 0, haste = 1, depth = 0.6f, effort = 0.3f;
        float spin = 0, spinning = 0.3f;
        gfx::Point rim, rim_v;          /* its rim behind its top */
        static constexpr int kRopes = 7, kKnots = 7;
        gfx::Point rope[kRopes][kKnots], rope_v[kRopes][kKnots];
        bool hung = false;
        float seen = 0;                 /* it comes out of the dark, or goes */
        bool leaves = false;

        /* --- how it is */
        float energy = 0.6f, mood = 0.6f, used = 0, asleep = 0;
        double mood_until = 0, startled = -100, slept = 0;
        float flash = 0;
        struct Light {
            float t = 1, speed = 0.6f, wait = 1;
        } light[3];
        std::vector<float> bored;       /* of each sight */
        float tired_of_glass = 0;

        /* --- what it is at */
        enum Act { Drift, Roam, Look, Sit, Nap, Follow, Catch, Loop, Flee, Hello, Glass, Peek, Bask, Eat } act = Roam, before = Drift;
        double since = 0, until = 0;
        gfx::Point to;
        float to_z = 0.4f, pace = 1, wait = 0;
        int legs = 0, other = -1, spot = -1, told = 0;
        float side = 1, way = 0;
        float hunger = 0.5f;            /* 1: it goes for what there is */
        bool chased = false;

        float chance();
        float between(float a, float b) { return a + (b - a) * chance(); }
        float s() const { return size * (0.55f + 0.9f * z); }       /* as it is seen now */
    };
    const std::vector<One> &all() const { return m_all; }

private:
    void born(One &o, const Sea &sea, double now, bool at_once);
    void decide(One &o, const Sea &sea, double now);
    void begin(One &o, One::Act a, const Sea &sea, double now);
    void act(One &o, const Sea &sea, double now, float dt);
    void mood(One &o, const Sea &sea, double now, float dt);
    void swim(One &o, gfx::Point there, float pace, float dt, double now);
    void trail(One &o, float dt, double now);
    int nearest(const One &o, float within, bool awake) const;

    std::vector<One> m_all;
    int m_many = 0;
    float m_lively = 0.5f;
    uint32_t m_next = 1;
    double m_born_at = 0;
    bool m_started = false;
    mutable gfx::Drawing m_drawing[3];
};

} // namespace ui
