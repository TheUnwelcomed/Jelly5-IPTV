/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: what the scenes of ui/adrift.h have in common: the water with its light and
 * what floats in it, the jellyfish, the pictures, and from where it is all seen.
 */
#pragma once

#include "gfx/gfx_tone.h"
#include "ui/adrift.h"
#include "ui/jelly.h"

#include <cstdint>

namespace ui {
namespace adrift {

using jelly::Vec;
using jelly::View;

/* A picture that floats: a pane of glass with it on, or bent into a bell. */
struct Card {
    art::Shown pic;
    int title = -1;                     /* which of the stage's titles it is, if one */
    bool home = false;                  /* its place on the screen is pic.r */
    double lifts = 0;                   /* when it comes off there (the viewer's time) */
    float off = 0;                      /* 0 there .. 1 afloat */
    float w = 40, h = 23;               /* how large it is afloat */
    Vec at, speed;
    float yaw = 0, pitch = 0, roll = 0; /* 0: it faces the viewer; radians */
    float yaws = 0, pitches = 0, rolls = 0;     /* how fast those go */
    float bend = 0;                     /* 1: as a bell is, */
    float squeeze = 0;                  /* pulled in */
    float light = 1;                    /* how much of it is seen, */
    float lit = 0;                      /* and a flash on it */
    float faint = 1;                    /* 0: not there at all */
    float gold = -1;                    /* no picture but a ticket: 0 plain card .. 1 gold; below 0: it is none */
    /* round the jellyfish: where, how fast, how far out and how high */
    float way = 0, lap = 0, wide = 160, deep = 110, high = 0;
    float disc = 0;                     /* 1: it is a disc, */
    float held = 0;                     /* 1: it is in something, that way: its right and its up, as the viewer has them */
    Vec along{1, 0, 0}, upright{0, 1, 0};
    bool led = false;                   /* the scene moves it itself */
    uint32_t own = 0;                   /* its own drift */
};

struct Stage {
    /* the viewer's time, and theirs: what is large moves slowly */
    double now = 0, t = 0;
    float dt = 0;
    double began = 0;
    float here = 0;                     /* how much of the scene there is: 0 the screen .. 1 all */
    bool leaves = false;

    Jelly jelly;
    jelly::Room room{false, -118, 118, -24, 52};
    std::vector<Card> cards;
    std::vector<Adrift::Title> titles;
    /* The music that plays: its cover is that card; -1: none does. */
    struct Playing {
        int card = -1;
        double gone = 0, lasts = 0;
        bool paused = false;
    } playing;

    /* the viewer: how large a unit is, how far from above and how far round */
    float size = 4.6f, above = 0.35f, round = 0;
    gfx::Point middle{gfx::W / 2, gfx::H / 2 + 6};
    View view;

    uint32_t seed = 1;
    float chance();                     /* 0..1 */
    float between(float a, float b) { return a + (b - a) * chance(); }
    /* A place on the screen, so far towards the viewer from the middle of the stage. */
    Vec from_screen(float x, float y, float near = 0) const;

    void look();                        /* from where it is seen, this frame */
    void ground(float grid, float light) const;
    void shafts(float strength) const;
    void motes(bool near) const;

    /* Rings that go out from it, on the water: each lights up what it reaches. */
    struct Ring {
        Vec at;
        float far = 0;
    };
    std::vector<Ring> rings;
    int beats = 0;                      /* of its bell so far */
    float beat_was = 0;
    float hush = 0;                     /* 1: the pictures keep back, in the dark */
    bool watch_beat();                  /* a new one has begun */
    void drift_rings();                 /* a step of them, and what they reach */
    void draw_rings() const;

    /* Pictures of the titles that were not on the screen, up out of the dark, until there are so many;
     * kind: of those alone (Adrift::Title::Kind). */
    void more_cards(size_t least, float ratio, int kind = -1);

    /* A picture thrown up in light: w and h of the stage's, about `middle`; open: 0 none .. 1 all of
     * it. And the light it hangs in, from the top of the console. */
    struct Thrown {
        Vec middle;
        float w = 172, h = 97, open = 0;
        gfx::Point corner[4];           /* where they are on the screen, from the upper left round */
    };
    void place_light(Thrown &p) const;
    void draw_beam(const Thrown &p, float strength) const;
    void draw_light(const Thrown &p, const gfx::Texture *picture, float strength) const;
    void draw_light_lines(const Thrown &p, float strength) const;
    /* The name of what is on it, over its foot; right: on that side. */
    void draw_offer(const Thrown &p, const Adrift::Title &title, bool right) const;

    /* A small one: a picture that woke, bent into a bell, with threads of its own. */
    struct Little {
        size_t card = 0;                /* its bell */
        float wake = 0;                 /* 0 a picture yet .. 1 awake */
        float beat = 0, haste = 1, depth = 1, effort = 0.5f;
        Vec up{0, 1, 0};                /* which way its top is */
        Vec there;                      /* where it wants to be, */
        float pace = 60;                /* and how fast it goes for it */
        static constexpr int kThreads = 7, kKnots = 6;
        Vec thread[kThreads][kKnots], drag[kThreads][kKnots];
        bool hung = false;
        uint32_t own = 0;
    };
    void swim_little(Little &l);        /* a step of it: its card goes with it */
    void draw_threads(const Little &l) const;

    /* The pictures: a step of all that float round the jellyfish; one drawn; all of them that
     * are behind it, or before it. */
    void drift_cards();
    void draw_card(const Card &c, float opacity = 1) const;
    void draw_cards(bool before) const;

    /* A torch, as the viewer sees it: where its light comes from, and which way it goes. While there
     * is one, a picture is only seen where it falls. */
    struct Light {
        float strength = 0;             /* 0: no torch, 1: all of it */
        gfx::Point from, way{1, 0};
        float open = 0.20f;             /* how wide: so much to a side for each step forward */
        float far = 1250;               /* pixels, and there is none left of it */
    } torch;
    float torch_at(gfx::Point p) const; /* 0..1 */
    float how_near(Vec p) const { return jelly::dot(p, view.eye); }
};

class Scene {
public:
    virtual ~Scene() = default;
    virtual void begin(Stage &s) = 0;
    virtual void live(Stage &s) = 0;                       /* a step of s.dt */
    virtual void draw(const Stage &s) = 0;
    virtual std::string says(const Stage &) const { return ""; }
    virtual int offers() const { return -1; }              /* a title, just now */
    virtual void end(Stage &) {}                           /* the viewer is back */
    virtual bool input(Stage &, uint32_t) { return false; }        /* a button that is the scene's own */
    virtual const gfx::Tone *tone() const { return nullptr; }      /* its own colours; null: those of the theme's jellyfish */
    virtual bool ground(const Stage &) { return false; }           /* it has drawn a place of its own */
    virtual bool ended(const Stage &) const { return false; }      /* it has shown all it has: another may come */
    virtual bool busy(const Stage &) const { return false; }       /* the viewer is at it: not now */
};

std::unique_ptr<Scene> make_scene(Adrift::Kind kind);
std::unique_ptr<Scene> make_golden();
std::unique_ptr<Scene> make_on_air();
std::unique_ptr<Scene> make_torch();
std::unique_ptr<Scene> make_arcade();
std::unique_ptr<Scene> make_evening();
/* For who wants to look at one part of it alone (previews and tests): 0.. , -1: as it comes. */
extern int evening_only;

/* Up from below the stage, its console in its tentacles; */
void comes_up(Stage &s);
/* and on its way there from outside of its room: true once it is. */
bool comes(Stage &s, Vec there, double after);

/* A triangle, whichever way round its corners come. */
template <class P> void wound(const P *p, int a, int b, int c, uint16_t *t, int &m)
{
    const float way = (p[b].x - p[a].x) * (p[c].y - p[a].y) - (p[b].y - p[a].y) * (p[c].x - p[a].x);
    t[m++] = (uint16_t)a, t[m++] = (uint16_t)(way >= 0 ? b : c), t[m++] = (uint16_t)(way >= 0 ? c : b);
}

/* value goes to `to`, `rate` of what is missing a second. */
inline float ease(float value, float to, float rate, float dt) { return value + (to - value) * (1 - std::exp(-rate * dt)); }
inline Vec ease(Vec value, Vec to, float rate, float dt) { return value + (to - value) * (1 - std::exp(-rate * dt)); }
inline float within(float v, float a, float b) { return std::max(a, std::min(b, v)); }

} // namespace adrift
} // namespace ui
