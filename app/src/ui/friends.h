/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_FRIENDS_V1: who lives behind the pages. They are the same ones every time the
 * app is opened, and in every theme: each has a name (his own for it, if he gives it one), a
 * character it was born with, an age it grows by, others it likes better than the rest, and it gets
 * used to the viewer the more it sees of him. While the app is closed their time goes on. Now and
 * then one more is born, until it is as crowded as it should be.
 *
 * And who only comes by: the rare ones, and how rare they are; and the book of those that were seen.
 *
 * All of it is on the render thread. What is kept is text (saved()); the main loop writes it down.
 */
#pragma once

#include "ui/medusa.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ui {
namespace friends {

struct Friend {
    uint32_t id = 0;                    /* what it is born with comes from this; never 0 */
    int kind = Kind::Wire;
    std::string name;
    int64_t born = 0;                   /* seconds, UTC */
    int lives = 1;                      /* (there is one that begins again when it is old) */
    float tame = 0;                     /* how used to the viewer it is, 0..1 */
    int games = 0, naps = 0, meals = 0, looks = 0, wins = 0;       /* what it has been up to */
    int best = 0;                       /* and its best score at the console */
    std::map<uint32_t, float> likes;    /* the others, 0..1 */

    float trait(int which) const;       /* 0..1, as it was born: */
    float bold() const { return trait(1); }
    float lazy() const { return trait(2); }
    float social() const { return trait(3); }
    float nosy() const { return trait(4); }
    float grown(int64_t now) const;     /* 0.36 newly born .. 1 */
    float size(int64_t now) const;      /* how wide its bell is, half way to the viewer */
    int days(int64_t now) const { return (int)((now - born) / 86400); }
    uint32_t best_friend() const;       /* whom it likes best, if anyone: 0 nobody */
};

constexpr int kFirst = 9, kMost = 14;   /* so many to begin with; and when it is full */

/* What was kept, or if there is nothing (or nothing that makes sense) the first of them. */
void begin(const std::string &kept, int64_t now, uint32_t seed);
bool began();
std::string saved();
/* Something was changed that should be kept, since that was last asked. */
bool changed();

const std::vector<Friend> &all();
Friend *by(uint32_t id);
/* Not too long, and nothing that cannot be drawn; empty: one of ours again. */
void rename(uint32_t id, const std::string &name);
/* It swims off for good: there is room for another. The last three stay. */
bool let_go(uint32_t id);
/* a and b have had to do with each other: they like each other so much better. */
void met(uint32_t a, uint32_t b, float much);

/* --- who comes by --------------------------------------------------------------------------------- */

struct Visit {
    int kind = -1;                      /* -1: nobody */
    float size = 40;
    uint32_t seed = 1;
};
/* How likely each kind is just now, of all that come (they add up to 1); 0: not now. */
float chance_of(int kind, int season, bool lured);
/* Once a frame, while there is somebody to see it. season: World::See's; lured: there is
 * something about that they like. */
void tick(float dt, int64_t now, int season, bool lured);
/* Who is just about to come, once: whoever asks takes it in. */
Visit visit();
/* That one, as soon as it can be. */
void call(int kind);
/* It liked it here, and stays. false: it is full. */
bool stays(const Visit &who, int64_t now);

/* --- the book --------------------------------------------------------------------------------------- */

struct Page {
    int times = 0;
    int64_t first = 0, last = 0;
    float least = 0, most = 0;          /* the smallest and the largest there was, of its usual size */
};
const Page &page(int kind);
/* It has been seen; true: for the first time ever. of: how large it was, of its usual size. */
bool seen(int kind, int64_t now, float of = 1);
int met_kinds();
/* How many days it is since the first of them was seen: things have grown since. */
int days_here(int64_t now);
/* The last that was new, for a notice about it; -1: none. Taken once. */
int news();

const char *rarity_name(int rarity);    /* (translated) */
uint32_t rarity_colour(int rarity);

/* --- the item ---------------------------------------------------------------------------------------- */

/* Won in the game that the jellyfish plays (ui/adrift_arcade.cpp), and not spoken of before: a golden
 * cartridge. In the console it calls the rare ones. */
bool has_cartridge();
void win_cartridge();
/* He begins a game. After how many corals the gold is to come by, or -1: not in this one. Nobody can
 * tell; but it comes more often the more he has tried in earnest, and tried() says that he did. */
int gold_after();
void tried(int corals);
bool cartridge_in();
void put_cartridge(bool in);

} // namespace friends
} // namespace ui
