/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_HALL_V1: PS VR2: a seat in the cinema of Atlantis. It is the place of the theme
 * Premiere, from within and all round (assets/cinema/source/seat.cpp has built and lit it): what is far
 * off, the hall, the hill one sits on, the seats beside and one's own, each a surface with its own
 * pictures on it that is as far away everywhere as what is painted there. So each eye sees it from where
 * it is, and a head that leans looks round the columns.
 *
 * Its light comes in two pictures: as it is with all the lamps on, and what the screen throws into it.
 * The first goes down when a film begins; the second has the colours of the film, each side its own.
 *
 * Who lives there is in ui/company.h.
 */
#pragma once

#include <cstdint>

extern "C" {
#include "evo_agc_runtime.h"
}

namespace ui {
namespace hall {

/* Where things are there: metres from between the eyes, to the right, up, behind. */
struct Place {
    float x = 0, y = 0, z = 0;
};
/* The screen: so far ahead, from here to there. */
constexpr float kScreenFar = 12.2f, kScreenX = 7.35f, kScreen0 = -2.65f, kScreen1 = 5.62f;
/* The hill one sits on, under one's eyes: so far down, so far round (its middle is behind). */
constexpr float kDeck = -1.25f, kHill = 3.3f, kHillZ = 2.35f, kFloor = -5.0f;

struct Now {
    double now = 0;
    float dt = 0;
    bool wanted = false;                /* the headset is on, and this is the room that was chosen */
    bool film = false;                  /* something plays: the lights go down, */
    bool rests = false;                 /* or stands still: and come up a little */
    bool page = false;                  /* a page floats before it: it steps back a little */
    float asleep = 0;                   /* 1: nobody has touched anything for long: the place is alone with him */
    /* what is on the screen while no film is (hall_show.cpp): its light, from the left to the right, and
     * whether the lamps are up for it */
    uint32_t screen[3] = {0xff000000u, 0xff000000u, 0xff000000u};
    float lamps = 1;
};
/* Once a frame, on the render thread, before that is drawn. The place is unpacked on a thread of its
 * own the first time it is wanted, and given back a while after it was wanted last. */
void tick(const Now &n);
/* It is there, and shown in the room's stead. */
bool on();
/* For one eye (the engine calls it: evo_agc_vr_set_hall). */
void draw(const evo_agc_vr_eye_t *eye, int when);
/* Something for the log, once: that it is there, or is not to be had; and what it costs now and then. */
const char *news();
/* 1 all the lamps .. 0 a film is on. */
float house();
/* The light the screen throws, u from its left to its right (0xffrrggbb). */
uint32_t thrown(float u);
/* The kinds of places there are (pack_seat.py has them in this order). */
enum Mark { Lamp0, Lamp1, Lamp2, Lamp3, Lamp4, Lamp5, Torch, Lantern, Gate, BesideL, BesideR, StoolL, StoolR, Table, Head, Bolt, Tip, HillMid, Sign0, Sign1, Left0, Left1, Right0, Right1, Marks };
/* (hall_show.cpp) Before each frame that may be the headset's, in the menus and in the player alike: tick()
 * with what the app knows. film: something plays there; page: there is a page to read; asleep as above;
 * still: the film is paused. */
void frame(float dt, bool film, bool page, float asleep, bool still = false);
/* While the menus are up, first of all in a frame: what the big screen shows is drawn, and taken there:
 * the title he is on; and else the house's own programme (ui/cinema.h). */
void show(double now, float dt);

/* So many of that kind there are; and where. */
int marks(Mark kind);
Place mark(Mark kind, int i);

} // namespace hall
} // namespace ui
