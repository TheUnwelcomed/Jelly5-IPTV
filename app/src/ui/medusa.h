/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_FRIENDS_V1: one jellyfish, of whatever kind: what it is made of, how it gets
 * about, and what it looks like. What it wants is not here (ui/brood.h).
 *
 * It is made as they are. Its bell is a sheet of one length that is bent: pulled together it is
 * narrower and taller, let go it opens a little wider than it was; its edge is soft, and comes
 * after. It pushes itself off only while it closes, the way its top points, in any direction
 * there is, towards the viewer too; it turns by pulling harder on one side. What hangs from it are
 * ropes that slip through the water along themselves and drag across it, so they follow where it
 * has been; they are long when it lets itself sink, and short when it is afraid.
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/jelly_draw.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace ui {

/* The kinds there are. */
struct Kind {
    enum Id {
        /* they live here */
        Wire, Moon, Nettle, Thimble, Cannonball, Spotted, Blue, Blubber,
        /* uncommon */
        Upside, Box, Comb, Lantern, Striped, Immortal, Crown, Redeye, Paper, Balloon,
        /* rare */
        Alien, Mane, Static, Crystal, Record, Flower, Alarm, Helmet, Sail, Neon, Lava, Tape, Plan,
        /* epic */
        TestCard, Stars, Ghost, Disco, Clock, Storm, Glitch, Burst, Mended,
        /* legendary */
        Ticket, Aurora, Eclipse, Phantom, Chain,
        /* and one that is mythical */
        Sky,
        /* rare, and in their season only */
        Snow, Pumpkin, Spark,
        Kinds
    };
    enum Rarity { Common, Uncommon, Rare, Epic, Legendary, Mythical };
    enum Hangs { Thread, Circuit, Tickets, Antenna, Beads, Bulbs, Curtain, Dots, Sparks, Vine, Folded, Rain, Ribbon, Raised, Links, Loose };

    const char *key;                    /* (as it is kept: never another) */
    const char *name;                   /* (in Norwegian: for T()) */
    const char *words;                  /* what there is to know about it */
    Rarity rarity;
    int season;                         /* 0 all year, else World::See's */
    float small, large;                 /* how wide its bell is, half way to the viewer */
    /* its bell: how steep its edge is at rest (radians), how flat its top, how far it closes; in how
     * many lobes it ends and how deep they are; 1: it has four sides */
    float dome, blunt, pull;
    float tall, wide;                   /* and drawn out, up or to the side */
    int lobes;
    float scallop, square;
    int ribs;
    /* what hangs from it, how many and how long (in bells) */
    int threads;
    float thread;
    Hangs hangs;
    int arms;
    float arm;
    int fringe;                         /* and how many short hairs round its edge */
    /* how it swims: how hard it pushes, how much the water holds it, how it sinks, how quickly it beats
     * (0: it does not, it glides), and how much of a beat it takes to close */
    float power, hold, sink, quick, close;
    float upright = 0;                  /* 1: its top is always up, wherever it goes */
};
const Kind &kind_of(int id);
/* -1: none is kept as that. */
int kind_kept_as(const std::string &key);
/* One of those that are so rare, of all the year; chance: 0..1. */
int any_of(Kind::Rarity rarity, float chance);

/* What it wears. */
struct Coat {
    uint32_t top = 0xff7a0010u, rim = 0xffb01020u;      /* its glass, at its top and at its edge, */
    float thin = 0.40f, thick = 0.70f;                  /* so much of it seen straight through, and along it */
    uint32_t line = 0xffff2d3fu;                        /* its outline and its ribs, */
    float wire = 1;                                     /* and how much of those is seen */
    uint32_t inner = 0xffff5564u, light = 0xffff2d3fu;  /* what is in it, and the light about it */
    float glow = 1;
    uint32_t thread = 0xffff2d3fu, tip = 0xffff2d3fu, arm = 0xffe8e6e3u;
};
/* Its own, as nature has it; or that of the place it is in, in four colours. */
Coat own_coat(int kind, uint32_t own);
Coat lit_coat(uint32_t line, uint32_t deep, uint32_t core, uint32_t pale, float glow);
Coat between(const Coat &a, const Coat &b, float t);

class Medusa {
public:
    using Vec = jelly::Vec;             /* to the right, up, towards the viewer */
    static constexpr int kRopes = 12, kKnots = 8;
    static constexpr float kDeep = 760; /* so many pixels from the farthest to the glass */
    static float s_closer;              /* they are drawn so many times larger than they say: as finely as that takes */

    int kind = Kind::Wire;
    uint32_t own = 1;                   /* no two are alike */
    float size = 40;                    /* how wide its bell is, half way to the viewer */

    gfx::Point at;                      /* the middle of its rim, on the screen */
    float z = 0.4f;                     /* 0 far off .. 1 at the glass */
    Vec v;                              /* pixels a second */
    Vec up{0, 1, 0};                    /* where its top points */
    float spinning = 0.3f;              /* about itself */
    float beat = 0, haste = 1, depth = 0.6f, effort = 0.3f, asleep = 0;
    float reach = 1;                    /* how long its ropes are just now, of what they are */
    float flash = 0;
    bool lies = false;                  /* some lie on their back, once they are there */

    /* It is there, just so, and has been: everything hangs still. */
    void put(gfx::Point there, float deep, uint32_t seed);
    float s() const { return size * (s_round ? kNear * std::exp(kNearer * z) : 0.55f + 0.9f * z); }     /* how wide it is as it is seen now */

    /* JELLY5_HALL_V1: they are all round the viewer, not before him (ui/company.h): where one is are angles
     * then, kDegree pixels to a degree to his right and down from straight ahead; and z says how many
     * metres away, so that each keeps its true size wherever it goes. */
    static constexpr float kDegree = 40.f / 3, kNear = 0.625f, kNearer = 1.94f, kMetres = 5.0f, kLeast = -0.30f;
    static bool s_round;
    static float metres(float z) { return kMetres / (kNear * std::exp(kNearer * z)); }
    static float as_near(float metres) { return std::log(kMetres / (kNear * std::max(0.05f, metres))) / kNearer; }
    /* How it is seen: from the front and a little above; or, with `on`, by an eye that is there from its
     * middle (in its own pixels: to its right, up, towards the viewer), on a picture through its middle that
     * goes that way to the right and up, and looks to `to`. */
    struct Eye {
        bool on = false;
        Vec from, right{1, 0, 0}, up{0, 1, 0}, to{0, 0.342f, 0.940f};
    };
    static Eye s_eye;
    float real() const { return s_round ? 0.91f * size : s(); }                 /* and how large it is, wherever it is */
    /* Towards there, at that pace (in bells a second); hurry: how sharply it turns; held: it holds on
     * to something, and hangs there. */
    void swim(gfx::Point there, float deep, float pace, float hurry, bool held, gfx::Point current, double now, float dt);
    void push(Vec much) { v = v + much; }
    void tumble(Vec much) { m_turning = m_turning + much; }

    /* d: as it is; light: what of it adds to what is behind it. strength: 0..1 */
    void draw(gfx::Drawing &d, gfx::Drawing &light, const Coat &coat, float strength, double now) const;

    /* Only the shape of it, in the coat's own dark. */
    void draw_shadow(gfx::Drawing &d, const Coat &coat, float strength) const;

    /* How high its bell is; and how much of a beam there is under it, if it is of that kind. */
    float high() const;
    float beam() const { return m_beam; }
    bool down() const { return lies && up.y < -0.6f; }
    /* How far closed it is, 0..1; and its ropes' places on the screen. */
    float closed() const { return m_q; }
    int ropes() const;
    gfx::Point knot(int rope, int k) const { return seen(m_rope[rope][k] - middle()); }
    /* A place on it, in bells: to its right as it is seen, and up from its rim. */
    gfx::Point on(float x, float y) const;
    float leaning() const { return std::atan2(up.x, up.y); }    /* on the screen: 0 up, to the right from there */

private:
    struct Shape;
    void shape(Shape &o, int down, int round) const;
    Vec middle() const { return {at.x, -at.y, z * kDeep}; }
    gfx::Point seen(Vec p) const;
    Vec root(int rope, Vec *way) const;
    float long_(int rope) const;
    void dart(gfx::Point there, float deep, float pace, bool held, gfx::Point current, double now, float dt);
    void draw_alien(gfx::Drawing &d, gfx::Drawing &light, const Shape &o, const Coat &c, float a, double now, bool front) const;
    void trail(float was, gfx::Point current, double now, float h, int steps);
    void shed(double now, float dt);
    struct Basket {
        gfx::Point corner[4];
    };
    Basket basket() const;
    void draw_rope(gfx::Drawing &d, gfx::Drawing &light, const Coat &c, int rope, float a, double now) const;
    void draw_arm(gfx::Drawing &d, const Coat &c, int rope, float a, double now) const;
    void draw_inside(gfx::Drawing &d, gfx::Drawing &light, const Shape &o, const Coat &c, float a, double now) const;

    Vec m_side{1, 0, 0};                /* across it: the first of its ribs is there */
    Vec m_turning;                      /* radians a second */
    Vec m_pull;                         /* the side it pulls harder on, and how much */
    Vec m_dart;                         /* where the strange one is off to, and at what pace; */
    int64_t m_leg = 0;
    float m_beam = 0;
    float m_q = 0, m_curl = 0;          /* how far closed, and how far its edge is behind */
    Vec m_rope[kRopes][kKnots], m_rope_v[kRopes][kKnots];
    bool m_hung = false;
    struct Crumb {                      /* what comes off some of them */
        gfx::Point at, v;
        float t = 1, lasts = 1, r = 1;
    } m_crumb[20];
    float m_crumbs = 0;
};

} // namespace ui
