/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_SOUND_V1: the sound of the place, and of what he does there. There is no recording
 * in it: every sound is made here, as it is needed. And nobody has written the music. Each theme has its
 * instruments, its scale and its chords, and goes from one to the next as it likes; those who live there
 * play it. Each has a note of its own, high for the small ones and low for the large, and it sounds as
 * its bell beats, tuned to the chord of the moment. So it is never the same twice, and it is quiet when
 * they are asleep.
 *
 * It is silent as soon as something plays, and without a theme. The menus' own sounds are apart from it.
 * What makes them (render) knows nothing of the console: app/sound_port.cpp takes it from here to its
 * speakers, and the tests into a file.
 */
#pragma once

#include <cstdint>

namespace ui {

class Brood;
struct Tides;

namespace sound {

/* How loud: 0 off, 1 low, 2 middle, 3 high. */
void levels(int music, int effects);

/* Once a frame, by who draws: what the place is like now. crowd: who lives there, or null; nearest: one to
 * listen to, a friend's number (0: nobody in particular). asleep: 0 awake, 1 the small hours (softer), 2
 * nobody has been there for a long time, and they are silent. */
void tick(int theme, const Brood *crowd, uint32_t nearest, const Tides &tides, float asleep, double now, float dt);

enum Effect {
    Move,          /* the focus went on to another; pitch: -1 down the screen .. 1 up */
    Choose, Back, Page, Refuse,
    Bubble,        /* something dropped in, a touch of the glass */
    Eat, Bump, Glint,           /* the console's own game: a point, the wall, something of gold */
    Count, Go, Won,             /* a race: three lights, the start, and somebody's victory */
    Prize,         /* what is found once */
    Lantern,       /* one is let go */
    Gather,        /* very many find together */
    Curtain,       /* velvet, drawn */
    Static,        /* an old set between two stations */
    Light,         /* it comes on, down in the dark */
    Effects
};
/* x: where on the screen, 0 left .. 1 right; pitch: -1..1, higher or lower than it usually is. */
void play(Effect e, float x = 0.5f, float pitch = 0, float loud = 1);

/* Something is on its way that will have a sound of its own: the music goes down like the light in a
 * cinema, and stays there until tick() is called again; the port may go as soon as it is down. */
void ebb();

/* JELLY5_HALL_V1: PS VR2: those who live there are all round him, and he looks that way (degrees to his
 * right): each is heard from where it is. */
void around(bool is, float ahead = 0);

/* The focus is there now, on the screen's 1920 by 1080: said by whatever draws it, as often as it likes. */
void focus_at(float x, float y);
/* These buttons were pressed in a menu; and once a frame, when all of it is drawn: Move is heard where the
 * focus has gone to, if it went somewhere because of them. */
void pressed(uint32_t buttons, double now);
void drawn(double now);

/* Something else has the speakers (a film, a channel, music): it is quiet in a moment. */
void hush(bool is);
bool hushed();
/* There is anything to be heard at all, now or in a moment: else the port may be closed. */
bool wanted();

/* The next so many frames, 48000 a second, left and right by turns. From one thread alone. */
void render(float *out, int frames);
/* It has gone quite silent. */
bool silent();

} // namespace sound
} // namespace ui
