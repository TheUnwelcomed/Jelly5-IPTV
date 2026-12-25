/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_USEARCH_V1: the jellyfish of the indexers' button. It is the one of the
 * stack's own pages, a red wire-frame bell with circuit traces for tentacles, but all the way
 * round, and it has a small games console, drawn in the same hand. Both live in the button's
 * end as in an aquarium.
 *
 * Nothing it does is a film. It swims by the push of its own beats, turns before it goes
 * somewhere and glides after; its tentacles are ropes in the water. What it does next it
 * decides from how lively it is just then, where it and the console are, what it did last, and
 * chance: circles the console, rests by it or on it, peeks over the edge, pokes it, goes out
 * over the button for a swim, tumbles, sits on the edge, takes the console out with it, lets
 * it hang in the water, drops it and goes after it. It starts at a key that is typed, gets
 * used to typing and beats along with it, looks where the focus goes, and falls asleep by the
 * console when nothing happens for long. With the focus on the button it goes for the console
 * at once, takes it out and keeps hold of it, its lights on. In the sheet it is out looking
 * while the indexers are asked.
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/anim.h"
#include "ui/jelly_large.h"

#include <cstdint>

namespace ui {
namespace jelly {

/* Where one lives: how far the middle of its rim goes each way, in its own measures (its
 * bell is 78 wide). In a button's end it is small, there is a floor, and an edge to sit on. */
struct Room {
    bool button = true;
    float left = -205, right = 46, low = -20, high = 160;
};

} // namespace jelly

class Jelly {
public:
    /* A key was typed. */
    void stir();
    /* At home in the right end of `button` (92 high), and over it: up to 145 above, and from
     * 300 before that end to 50 past it. look: where the viewer is on the screen. */
    void draw_in_button(const gfx::Rect &button, bool focused, gfx::Point look, double now, float dt, float opacity = 1);
    /* On its own, about `middle`, its bell `size` wide. Asking: it looks around there, and
     * rings go out from it, as far as `reach`. */
    void draw_alone(gfx::Point middle, float size, float reach, bool asking, double now, float dt, float opacity);

    /* Out in the open (ui/adrift.h), it and its console: there is no floor, and everything is
     * its full size. It does there what it does over the button, or what it is asked to. */
    using Vec = jelly::Vec;
    void put(Vec at, double now, bool with_console);       /* there, at once */
    void live(const jelly::Room &room, double now, float dt);
    void lead(Vec there, float pace, float eager = 1);     /* it goes there, and stays, until */
    void let_be();                                         /* it is left to itself again */
    void hand_over(Vec speed);                             /* it lets go of the console, which goes that way */
    void box_to(Vec foot, float turn = 0, float lean = 0); /* and that goes there by itself, and stays, until */
    void box_free() { m_box_kept = false; }
    void aim_box(float lean) { m_box_aims = true, m_box_place_lean = lean; }       /* it holds it that way, or lets it lie so */
    void aim_no_more() { m_box_aims = false; }
    void light_box(float on) { m_box_lit = on; }           /* its lights: 0 as they are .. 1 all of them */
    void look_at(Vec there, double until);                 /* it leans that way */
    void flash(float much) { m_flash = std::max(m_flash, much); }
    void whirl(float much) { m_twist += much; }            /* it turns about itself */
    /* Something else hangs from there than that tentacle, so long and so heavy (1: as one of those):
     * what draws it follows its rope. */
    void hang(int rope, float length, float weight = 1) { m_hung[rope] = length, m_weight[rope] = weight, m_bare |= 1u << rope; }
    /* Something pulls at it there, or strikes it: 0 its root .. 1 its end. */
    void tug(int rope, float where, Vec much);
    const Vec *rope(int which) const { return m_rope[which]; }
    void beat_on() { m_haste = std::max(m_haste, 7.f); }   /* it is done with this beat soon, and begins the next */
    float spin() const { return m_spin; }
    /* The two of them, as jelly_large.h draws them; label: a picture on its bell, so much of it;
     * name: letters round it. */
    void draw_large(const jelly::View &view, const gfx::Texture *label = nullptr, float label_in = 0, const jelly::OnBell *name = nullptr) const;
    /* The two of them as they are in the button, in lines; line: how wide those are. */
    void draw_small(const jelly::View &view, float line);
    void turn_steadily(float rate) { m_steady = rate; }    /* round and round, radians a second, */
    void spread(float much) { m_spread = much; }           /* its tentacles thrown outwards, 0..1 */
    Vec at() const { return m_at; }
    Vec up() const { return m_up; }
    float cartridge = -1;                                  /* the golden one, in its console's slot: jelly::Shine::gold */
    float beats() const { return m_beat; }                 /* where in a beat it is, 0..1, */
    float depth() const { return m_depth; }                /* and how deep a one */
    jelly::Stand console() const { return jelly::Stand(m_box, 1, m_box_turn, m_box_lean); }
    bool holds() const { return m_box_is == Held; }

private:

    enum Act {
        Circle,      /* round the console */
        Rest,        /* down by it, or on it like a hat */
        Peek,        /* up in the button, half its bell over the edge */
        Poke,        /* a tentacle out at the console, and back */
        Roam,        /* over the button, here and there */
        Tumble,      /* head over heels */
        Dangle,      /* on the button's edge, its tentacles in it */
        Watch,       /* some way off, looking at the console */
        Take,        /* to the console, and its tentacles round it */
        Carry,       /* off with it */
        LetGo, Drop, /* it hangs in the water; it falls home */
        Bring,       /* home with it, and down on its foot */
        Led,         /* where it was asked to go */
    };
    enum Box { Stands, Held, Adrift, Falls };

    float chance();                                         /* 0..1 */
    float between(float a, float b) { return a + (b - a) * chance(); }
    void wake_up(double now);
    void mood(double now, float dt);
    void beat(float dt);
    void swim(Vec there, float pace, float sure, float eager, float dt);
    void turn(float held, float dt);
    void trail(const jelly::Body &body, const jelly::Stand *box, float dt);
    void decide();
    void begin(Act a);
    void act(bool focused, float dt);
    void move_box(float dt);
    void ring_at(float x);
    Vec somewhere();                                        /* in its room */
    float its_scale(Vec at) const;
    float box_scale(Vec at) const;
    jelly::Body body(float k) const;
    void draw_it(const jelly::View &view, const jelly::Body &body, const jelly::Stand *box, float line);

    /* --- itself */
    bool m_born = false;
    jelly::Room m_room;
    uint32_t m_seed = 1;
    double m_now = 0;
    float m_beat = 0;             /* where in a beat of its bell it is, 0..1; */
    float m_haste = 1, m_depth = 1;      /* no two are alike: how quick this one is, and how deep */
    float m_effort = 0;           /* how hard it is swimming, 0..1 */
    Vec m_at{0, 37, 0}, m_speed;  /* the middle of its rim, from the console's place in the button */
    float m_lift = 0;             /* upwards, that it has yet to get: it is lighter for what it let go of */
    Vec m_push;                   /* what its next beats are to make good */
    Vec m_up{0, 1, 0};            /* which way its top is */
    Vec m_wobble, m_wobble_speed; /* its rim behind its top */
    float m_spin = 0, m_whirl = 0, m_twist = 0;    /* turned about itself, how fast besides, and what is yet to be added to that */
    Vec m_glance;                 /* what it leans towards */
    double m_glance_until = 0;
    gfx::Point m_look;            /* where the viewer was last */
    Vec m_rope[jelly::kRopes][jelly::kNodes], m_rope_speed[jelly::kRopes][jelly::kNodes];

    /* --- how it is */
    float m_energy = 0.6f, m_mood = 0.6f;    /* how lively, and where that is going */
    double m_mood_until = 0;
    double m_stirred = 0;         /* the last sign of the viewer */
    float m_used = 0;             /* used to the typing, 0..1 */
    float m_asleep = 0;
    struct Light {
        float t = 1, speed = 0.5f, wait = 0;
        bool up = false;
    } m_light[jelly::kTentacles];

    /* --- what it is at */
    Act m_act = Circle, m_before = Rest;
    float m_for = 0, m_until = 6; /* seconds at it, and how many it will be */
    Vec m_to;                     /* where to */
    float m_pace = 60;            /* pixels a second */
    float m_eager = 1;
    float m_wait = 0;
    int m_left = 0;               /* legs of the way, or pokes */
    float m_side = 1;             /* which way round, or which side */
    float m_way = 2.4f, m_lap = 0.8f, m_wide = 1, m_high = 37;    /* round it: where, how fast, how far out, how high */

    /* --- the console */
    Box m_box_is = Stands;
    Vec m_box, m_box_speed, m_box_was;       /* its foot */
    float m_box_home = 0, m_box_level = 96;  /* where in the button it stands; how high it hangs */
    float m_box_turn = 0, m_box_turning = 0, m_box_lean = 0, m_box_leaning = 0;
    float m_wrap = 0;             /* 1: its tentacles are round it */
    float m_low[jelly::kTentacles] = {}; /* how far down each has it, */
    float m_grip_side = 1;        /* and which way round */
    float m_reach = 0;            /* 1: one of them touches it */
    int m_reaching = 0;
    double m_handled = 0;         /* when it last had it */
    bool m_box_aims = false;      /* held, it leans as it is told */
    bool m_box_kept = false;      /* it goes to a place, and stays there: */
    Vec m_box_place;
    float m_box_place_turn = 0, m_box_place_lean = 0, m_box_lit = 0;
    float m_flash = 0, m_on = 0;  /* its lights */
    float m_fan = 0;              /* and the wheel in it */
    float m_hung[jelly::kRopes] = {};      /* what hangs there instead of a tentacle, how long, */
    float m_weight[jelly::kRopes] = {};    /* and how heavy */
    unsigned m_bare = 0;
    float m_steady = 0, m_spread = 0;

    /* --- rings: on the water at the button's edge, and out from it */
    struct Ring {
        float t = 1;
        Vec at;
    } m_ripple[3], m_ping[3];
    int m_next_ripple = 0, m_next_ping = 0;
    double m_ping_at = 0;
};

} // namespace ui
