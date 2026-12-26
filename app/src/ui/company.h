/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_HALL_V1: PS VR2: those who live there, all round the viewer in the cinema of
 * Atlantis (ui/hall.h). They are the friends of the TV (ui/friends.h), each with its own mind
 * (ui/brood.h): the same sea, only that it goes all the way round and has a real depth. They swim about
 * him, over the rows and under the dome, take the seats beside him, gather to see what is on, and come
 * up to look at who it is; far out over the city go the others of their kind, hundreds of them.
 */
#pragma once

#include "ui/hall_seen.h"

namespace ui {

class Brood;

namespace company {

struct Around {
    double now = 0;
    float dt = 0;
    bool film = false, page = false;    /* a film is on; a page floats before him */
    float house = 1;                    /* the lamps: 1 all of them .. 0 */
    float asleep = 0;                   /* 1: nobody has touched anything for long */
};
/* The place is shown; and is given back. */
void enter(double now);
void leave();
void live(const Around &a);
/* Which way he looks (to the right, up, behind): whom he looks at for long knows it. */
void looked(float x, float y, float z);
float looks_to();                       /* so many degrees to the right of the screen */
/* Something to eat, before him: it sinks, and they come for it. */
void feed();

/* Swarm: the far ones, over the city. Below: those that are lower than the hill he sits on, before that
 * is drawn. Around_: the others that are farther than `beyond` (metres) and have not been drawn for this
 * eye yet, the farthest first. Before: those that are nearer than the page and in front of it, over it. */
enum Which { Swarm, Below, Around_, Before };
void draw(const hall::Sees &e, Which which, float beyond, const uint32_t white[8]);

const Brood *brood();                   /* the friends, */
const Brood *others();                  /* and those that nobody knows */

} // namespace company
} // namespace ui
