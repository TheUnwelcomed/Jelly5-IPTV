/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_ADRIFT_V1: what the app turns into when nobody has touched a button for a
 * while. The pictures that were on the screen lift off, and the jellyfish of ui/jelly.h comes up
 * among them with its console, as large as life. Each tab has a scene of its own:
 *
 *   Orbit   (Home)     the pictures go round it. Now and then it takes one to the console, which
 *                      throws that title's own picture up in light: something to watch
 *   Tickets (Movies)   another one, of gold: the name laid round its bell, its tentacles strips of
 *                      blank tickets, that its beats print with films, shows and stations
 *   Brood   (Shows)    a row of small ones swims after it, each with a show on its bell
 *   Record  (Music)    seen from above it turns as a record does, covers going round it; and with
 *                      music on, on any tab: then the cover on it is what plays
 *   OnAir   (Live TV)  small sets hang in the dark, and come on as its rings reach them
 *   Torch   (Search)   in the dark, with the console for a torch
 *   Arcade  (Settings) with nobody looking, it plays; and whoever comes by may, with ✕
 *
 * Any other button brings the screen back, and is only that; the pictures fly home.
 */
#pragma once

#include "gfx/art.h"

#include <memory>
#include <string>
#include <vector>

namespace ui {

namespace adrift {
struct Stage;
class Scene;
} // namespace adrift

class Adrift {
public:
    enum Kind { Orbit, Tickets, Brood, Record, OnAir, Torch, Arcade, kKinds };

    /* A title of the library: the picture the screens show it with, its poster, and the large one
     * it is offered with; the server's id for it. */
    struct Title {
        std::string id, name, line;
        std::string card, poster, backdrop;
        enum Kind { Film, Show, Station } kind = Film;        /* a station: its poster is its logo */
    };

    Adrift();
    ~Adrift();
    /* shown: what art::draw drew in the last frame. */
    void start(Kind kind, const std::vector<art::Shown> &shown, std::vector<Title> titles, double now);
    /* elsewhere: not back to the screen it came over; that is another by now. */
    void stop(double now, bool elsewhere = false);
    bool on() const { return m_stage != nullptr; }
    /* The screen it came over is still seen, or again: draw it first. */
    bool over_screen(double now) const;
    void draw(double now, float dt);
    /* The music that plays just now (an empty one: none does): so many seconds of it are gone. */
    void plays(const Title &track, double gone, double lasts, bool paused);
    /* More of them, that were not known when it began. */
    void add(const std::vector<Title> &titles);
    /* The title it is offering just now, else null. */
    const Title *offers() const;
    /* These buttons were pressed: true if they were for the scene itself (Arcade lets the viewer
     * play); any other brings the screen back. */
    bool input(uint32_t pressed);

private:
    std::unique_ptr<adrift::Stage> m_stage;
    std::unique_ptr<adrift::Scene> m_scene;
    double m_began = 0, m_ends = 0;      /* m_ends: 0 while it goes on */
    bool m_elsewhere = false;
};

} // namespace ui
