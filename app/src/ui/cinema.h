/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_CINEMA_V1: the cinema of Atlantis. The place itself is a picture, painted once
 * (assets/cinema/source) and kept apart by where its light comes from: the water's own, a flash from
 * above, the lamps, what glows by itself, and the screen. Each is lit here for itself, every frame, so
 * the lamps burn, the growth breathes, and the whole place has the colours of the film that is on.
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/world.h"

#include <cstdint>
#include <memory>
#include <string>

namespace ui {

/* The picture of it: one for all who show it, there for as long as somebody does. */
class Cinema {
public:
    enum Layer { Day, Sun, Screen, Lamps, Glows, Layers };
    static std::shared_ptr<Cinema> the();
    ~Cinema();
    /* Once a frame: it is unpacked on a thread of its own, and goes to the GPU one piece at a time. */
    void tick();
    bool there() const { return m_up == kPieces; }
    const gfx::Texture *whole(Layer l) const { return m_whole[l]; }
    /* The front row, which stands before those who are in there: what of each light falls on it, and
     * what is behind it (black where it stands). It reaches from there down to the lowest line. */
    const gfx::Texture *row(Layer l) const { return m_row[l]; }
    const gfx::Texture *behind_row() const { return m_row[Layers]; }
    float row_top() const { return m_top; }

private:
    struct Job;
    static constexpr int kPieces = 2 * Layers + 1;
    std::shared_ptr<Job> m_job;
    gfx::Texture *m_whole[Layers] = {};
    gfx::Texture *m_row[Layers + 1] = {};
    float m_top = 1080;
    int m_up = 0;
};

/* The colours of a picture from its left to its right, n of them, by its BlurHash; false: that is none. */
bool colours_across(const std::string &hash, int n, uint32_t *out);

/* --- what is on: the film he is on; and with nobody there, the house's own programme: a curtain that
 * is drawn, a countdown in the numbers they had, and films by the painters of Athens, another one at
 * every hour. */
class Programme {
public:
    Programme() = default;
    /* How large the pictures of titles are that it asks for: as large as they are seen. */
    Programme(int wide, int high) : m_wide(wide), m_high(high) {}
    /* Where the screen is, on that picture. */
    static constexpr gfx::Point kCorner[4] = {{628.2f, 322.8f}, {1291.8f, 322.8f}, {1296.0f, 697.6f}, {624.0f, 697.6f}};
    void live(const World::See &s);
    void draw(const World::See &s, const gfx::Point *corner = kCorner) const;
    /* What it throws on the place, u from its left to its right. */
    uint32_t light(float u) const;
    /* The lights in the house: 1 before the film .. 0 while it runs. */
    float house() const { return m_house; }
    /* Somebody watches a title there (and not the house's own). */
    float titled() const { return std::max(m_show[0].on, m_show[1].on); }

private:
    int m_wide = 960, m_high = 540;
    enum Phase { Closed, Opens, Leader, Film, End, Closes };
    struct Show {
        World::Title title;
        float on = 0;
        double since = 0;
        uint32_t light[3] = {};
        bool wanted = false;
    } m_show[2];
    int m_now = 0;
    Phase m_phase = Closed;
    double m_since = 0, m_last = 0;
    int m_film = -1, m_ran = 0;
    float m_house = 1, m_open = 0;
    uint32_t m_light[3] = {0xff000000u, 0xff000000u, 0xff000000u};
};

/* Two halves of velvet on 1920 by 1080, with a hem of gold; open: 0 closed .. 1 aside. emblem: how much
 * of the one in gold is on it. How far each half has been drawn aside there. */
float draw_velvet(float open, double now, float emblem);

/* The films (cinema_films.cpp): on 1920 by 1080, t seconds from their beginning. */
constexpr int kFilms = 4;
float film_length(int which);
void draw_film(int which, double t);
void draw_leader(float t);                      /* five seconds, counted down */
void draw_the_end(float t);
/* The light such a film throws, all in all. */
uint32_t film_light(int which, double t);

} // namespace ui
