/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: how the app looks, and when. A theme is a place: its colours
 * (gfx/gfx_tone.h), what its panels are made of, what lives behind the pages (ui/world.h), and
 * how the name over them is lit. There is one for the day and one for the night, by the console's
 * clock; the one turns into the other over a minute, so nobody who reads something sees it jump.
 *
 * The pages know nothing of it. They lay their ground and tell (page), draw their panels and
 * posters as ever, and say what the viewer is on (eye_on); the rest is done here. With the theme
 * Glass all of it comes to nothing, and the app looks as it always did. In PS VR2 it does too:
 * there the room is the theme.
 */
#pragma once

#include "gfx/gfx_tone.h"
#include "gfx/gfx.h"
#include "ui/sign.h"

#include <cstdint>
#include <memory>
#include <string>

namespace ui {

class World;

namespace theme {

enum Kind {
    Glass,         /* the app's own look */
    Station,       /* the drowned television station, at night */
    Reef,          /* the same place in the sunlight, grown over */
    Premiere,      /* a cinema of velvet and gold */
    Arcade,        /* a games arcade: neon, a grid to the horizon, everything in square dots */
    Abyss,         /* the deep sea: black, and what glows in it */
    Kinds
};
enum When { ByClock, AlwaysDay, AlwaysNight };
enum Neon { Red, Amber, Green, Aqua, Violet, Pink, FromPoster, Neons };

/* What the viewer has chosen (Innstillinger, Tema). */
struct Choice {
    int day = Glass, night = Station, when = ByClock;
    int from = 20 * 60, to = 7 * 60;        /* the night, in minutes of the day */
    int neon = Red;                         /* the night's light */
    int life = 1;                           /* 0 nobody but the two friends, 1 a few more, 2 a whole brood */
    int mood = 1;                           /* 0 sleepy, 1 curious, 2 playful */
    bool dim = true;                        /* pictures are calmer at night */
    bool tube = false;                      /* an old television's lines and glow over it all */
    bool seasons = true;                    /* lights on the masts in December, and so on */
    bool light_bar = true;                  /* the controller's light goes along */
    std::string sign;                       /* what the lights at the top say; empty: Jelly5's name */
    int best = 0;                           /* the best score in the console's own game (ui/adrift_game.h) */
};

/* Whether it is night at that minute of the day (0..1439); over midnight too. */
inline bool is_night(int minute, int from, int to)
{
    return from <= to ? minute >= from && minute < to : minute >= from || minute < to;
}

const char *name_of(int kind);
/* What a theme is, in a line. */
const char *words_of(int kind);

void choose(const Choice &c);
const Choice &choice();
/* The app in that one for as long as somebody looks at it in the settings; below 0: no more. */
void try_on(int kind);

/* Once a frame, before anything is drawn; minute: of the day. true: something in it moves. */
bool tick(double now, float dt, int minute, int month, int day);
/* What prevails, and that it has a place of its own. */
int  kind();
bool has_world();
double now();                               /* of the last tick */

/* --- the pages say */
/* The page's ground is laid: what lives there goes over it now. calm: 1 with a page full of things
 * to read on it, 0 with nobody reading. */
void page(float calm = 1);
/* The page's ground is a title's own picture: less of it, and only what does not hide it. */
void over_picture(float strength = 1);
/* Something to read stands there on the page's bare ground: nobody swims before it. */
void quiet(const gfx::Rect &r);
/* And there is so much of it, and so small, that the place itself is dimmed behind it: so much, its
 * edges `soft` wide. */
void veil(const gfx::Rect &r, float much, float soft);
/* What the viewer is on: he looks there. */
void eye_on(const gfx::Rect &r);
/* The colour of the picture he is on (a BlurHash's first one), for a neon that goes along with it. */
void eye_colour(uint32_t rgb);
/* Everything is drawn: what is between that and the viewer. */
void over_all();

/* --- the shared pieces (ui/screen.cpp) */
/* A panel in its way. Returns how much of it is still to be glass: 0 none. */
float panel(const gfx::Rect &r, float radius, float a, bool shadow, float lift);
/* Round a poster that has the focus so much; before: under it, else over it. */
void chosen(const gfx::Rect &r, float radius, float lift, float a, bool before);
/* The name, where the wordmark stands (its letters `size` high in type); returns its width, or 0:
 * the wordmark is to be drawn, `rest` of it. */
float brand(float x, float baseline, float size, float a, float *rest);
float brand_wide(float size);               /* how wide that is; 0: there is none */
/* The glass drop is there: at night the console's line of light stands in it. moving: 0..1. */
void drop(const gfx::Rect &r, float moving, float a);
/* The console's standby light: it breathes, and is amber while the server does not answer. */
void standby(gfx::Point at, float a);
/* The server answers, or not: a sign without a server flickers out. */
void server_is(bool there);

/* --- for the settings */
/* A theme as a place to look into, the size of `r`: its own, alive as long as it is asked for. */
void window(int kind, const gfx::Rect &r, float radius, bool looked_at, float a);
uint32_t neon_colour(int neon);
Sign::Look sign_look(int kind);
/* The page is to go adrift now (ui/adrift.h), as if nobody were there; the main loop takes it. */
void leave_alone();
bool take_alone();
/* What is drawn there has the colours of the theme's own jellyfish, on a black ground; and the
 * theme's own again. */
gfx::Tone life_tone();
void tones_back();
/* How much the night's theme dims pictures just now, 0..1 (Pictures at night). */
float dimmed();
/* The controller's light, 0xRRGGBB; 0: as ever. */
uint32_t light_bar();

} // namespace theme
} // namespace ui
