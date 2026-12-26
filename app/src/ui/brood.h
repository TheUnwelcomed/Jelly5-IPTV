/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1 and JELLY5_FRIENDS_V1: the small jellyfish that live behind the
 * pages: the minds of them; their bodies are in ui/medusa.h, and who they are in ui/friends.h.
 *
 * Each has a character it is born with (bold or shy, lazy or not, sociable or not, curious or not)
 * and moods that come and go. The page is their reef: they sit on the edges of the posters and hold
 * on as those go by, hide behind them and look out, and go through the gaps between them. They know
 * places to sit and things to see, tire of what they have looked at for long and come back to it
 * later; follow the ones they like, play catch, say hello in light, sleep beside a friend, eat what
 * there is, come to see what the viewer has stopped at, and to the glass to look at him, and go for
 * his finger on it, or away from it. They scatter when something rushes by, and get used to that.
 * What they do with one another they remember. Nothing in it repeats.
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/friends.h"
#include "ui/medusa.h"
#include "ui/world.h"

#include <cstdint>
#include <vector>

namespace ui {

/* What they know of the place they live in. */
struct Sea {
    struct Spot {
        gfx::Point at;
        float wide = 0;                 /* how much room there is */
        float z = -1;                   /* how near it is; -1: as near as they are when they do that */
    };
    gfx::Rect room{40, 60, 1840, 900};
    float floor = gfx::H, floor_z = 0.55f;      /* its bottom */
    gfx::Rect view{0, 0, gfx::W, gfx::H};       /* what the viewer has before him */
    float passes = 0.50f, passes_z = -1;        /* where the great ones go by: so far down the room, and how near */
    void (*keep)(Medusa &o, bool held, float dt) = nullptr;     /* where one cannot be, whatever it wants: it is put right */
    std::vector<Spot> seats;            /* where one can sit */
    std::vector<Spot> sights;           /* what there is to see */
    std::vector<gfx::Point> food;       /* what there is to eat: whoever has it takes it out of here */
    float food_z = 0.5f;                /* and how near it is */
    std::vector<gfx::Rect> cards;       /* what the page has before them: posters */
    gfx::Rect quiet{0, 0, 0, 0};        /* there is something to read there: they keep off it */
    gfx::Rect chosen{0, 0, 0, 0};       /* what the viewer is on, if anything, */
    double chosen_since = 0;            /* and since when */
    gfx::Point lamp;                    /* where a light falls */
    float lamp_on = 0;
    gfx::Point finger;                  /* where the viewer has a finger on the glass, */
    float finger_on = 0;                /* if he has */
    gfx::Point lure;                    /* and something there that the rare ones like */
    bool lured = false;
    gfx::Point pad;                     /* where one sits that plays the game on the console there, */
    bool game = false;                  /* if there is one; */
    bool on_show = false;               /* somebody is at it: there is something to watch */
    float late = 0;                     /* 1: it is the middle of the night, they are sleepy */

    /* What every place has alike, from what the viewer has before him. */
    void look(const World::See &s);
};

/* How the water goes there: slowly, and never the same way for long. Pixels a second. */
gfx::Point current_at(gfx::Point at, double now);
/* JELLY5_TIDES_V1: and now and then it takes hold of everybody: so hard, -1..1. */
void current_is(float much);

class Brood {
public:
    struct One;
    /* The light of the place. */
    struct Ink {
        uint32_t line = 0xffff2d3fu, deep = 0xff7a0010u, core = 0xffff5564u, pale = 0xffe8e6e3u;
        float glow = 1;
    };
    /* So many of them; lively: 0 sleepy .. 1 playful. ours: those that live here (ui/friends.h), and
     * who comes by; else some that nobody knows. They come and go by themselves. */
    void set(int many, float lively, bool ours = false);
    /* Of those that nobody knows: how many are of the kinds that one does not see every day (0..1). */
    void mixed(float much) { m_mixed = much; }
    void live(const Sea &sea, double now, float dt);
    /* The viewer looks at that one, and has for a while: it knows. */
    void look_at(uint32_t own, double now);
    /* Something rushed by there: so much, as far as that. The water goes along with it. */
    void rush(gfx::Point at, gfx::Point way, float reach, float much);
    /* Which of the food was eaten in the last live(), the highest first. */
    const std::vector<int> &eaten() const { return m_eaten; }
    /* Whoever sits at the console and plays, or nobody; it is told what it does there, and when it
     * has had enough. */
    const One *player() const;
    void press(uint32_t who, float pleased);
    void enough(uint32_t who, bool disgusted);
    /* There was something to see there: those near it start. */
    void thrill(gfx::Point at, float reach);
    /* JELLY5_EVENING_V1: something they do all together, one evening or another (ui/adrift_evening.cpp).
     * Lanterns: each fetches a light from where the console is, carries it up and lets it go. Race: twice
     * round, once somebody says go. Sky: they come up and look at what goes on there. */
    enum Event { Nothing, Lanterns, Race, Sky };
    void all_to(Event e);
    Event event() const { return m_event; }
    void go(double now) { m_go = now; }
    /* Lights that have been let go since that was last asked: where, and whose. */
    struct Light {
        gfx::Point at;
        uint32_t own = 1;
    };
    std::vector<Light> let_go();
    /* The way the race takes, u once round it; how far each is, the first one first; and who won. */
    static gfx::Point course(float u);
    static constexpr float kRounds = 2;
    std::vector<const One *> places() const;
    uint32_t winner() const { return m_winner; }

    /* The far ones, the near ones, or those at the glass: before all else. */
    enum Which { Far, Near, AtGlass };
    /* Each in the light of the place, one of these, always its own; natural: how much of that is
     * its own colours. What is rare always has its own. */
    void draw(const Ink *inks, int n, Which which, float strength, float dx = 0, float natural = 0) const;
    void draw(const Ink &ink, Which which, float strength, float natural = 0) const { draw(&ink, 1, which, strength, 0, natural); }

    struct One : Medusa {
        uint32_t seed = 1;
        uint32_t who = 0;               /* a friend's number; 0: nobody in particular */
        /* --- what it is born with */
        float bold = 0.5f, lazy = 0.5f, social = 0.5f, nosy = 0.5f;

        /* --- how it is */
        float seen = 0;                 /* it comes out of the dark, or goes */
        bool leaves = false, fades = false;
        float energy = 0.6f, mood = 0.6f, used = 0, tame = 0;
        double mood_until = 0, startled = -100, slept = 0;
        std::vector<float> bored;       /* of each sight */
        float tired_of_glass = 0, tired_of_finger = 0;
        float hunger = 0.5f;            /* 1: it goes for what there is */

        /* --- it only comes by */
        bool guest = false;
        float of = 1;                   /* its size, of the usual */
        double until_home = 0;
        float met = 0;                  /* how long it has been in sight */
        bool noted = false;

        /* --- what it is at */
        enum Act { Drift, Roam, Look, Sit, Nap, Follow, Catch, Loop, Flee, Hello, Glass, Peek, Bask, Eat, Hide, Finger, Play, Procession, Pass, Together } act = Roam, before = Drift;
        double since = 0, until = 0;
        gfx::Point to;
        float to_z = 0.4f, pace = 1, wait = 0;
        int legs = 0, spot = -1, told = 0;
        int other = -1;
        float side = 1, way = 0;
        bool chased = false;
        gfx::Rect card{0, 0, 0, 0};     /* the poster it is at; w 0: none */
        float shaken = 0;
        float run = 0;                  /* how far it is in what they do together */
        bool carries = false;           /* a light */

        float chance();
        float between(float a, float b) { return a + (b - a) * chance(); }
    };
    const std::vector<One> &all() const { return m_all; }
    /* What that one looks like there: in the light of the place, but so much of it its own. */
    static Coat coat_of(const One &o, const Ink *inks, int n, float natural);
    const One *find(uint32_t who) const;

private:
    void born(One &o, const Sea &sea, double now, bool at_once);
    void come(const Sea &sea, double now);
    void decide(One &o, const Sea &sea, double now);
    void begin(One &o, One::Act a, const Sea &sea, double now);
    void act(One &o, const Sea &sea, double now, float dt);
    void mood(One &o, const Sea &sea, double now, float dt);
    bool hold_on(One &o, const Sea &sea, double now, float dt);
    gfx::Point open_water(One &o, const Sea &sea, float far) const;
    bool with_all(One &o, const Sea &sea, double now, float dt, gfx::Point *goal, float *pace, float *hurry);
    Event m_event = Nothing;
    double m_go = 0;                    /* the race: when it began, 0: it has not */
    uint32_t m_winner = 0;
    std::vector<Light> m_let_go;
    int friend_near(const One &o, float within) const;
    void together(One &a, One &b, float much);

    std::vector<One> m_all;
    std::vector<int> m_eaten;
    bool m_fed = false;                 /* there is something to eat */
    int m_many = 0;
    float m_lively = 0.5f;
    bool m_ours = false;
    float m_mixed = 0;
    uint32_t m_next = 1;
    double m_born_at = 0;
    bool m_started = false;
    int m_great = -1;                   /* the one that all the others follow, if it is here */
    double m_now = 0;
    mutable gfx::Drawing m_drawing[3], m_light[3];
};

} // namespace ui
