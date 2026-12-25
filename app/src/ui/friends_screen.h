/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_FRIENDS_V1: Innstillinger, Tema, Vennene. Who lives behind the pages: a window on
 * the one that is chosen, wherever it is just now and whatever it is doing, and what there is to say
 * about it; he can give it another name. And the book of the kinds that have come by: those not
 * met yet are only a shadow.
 */
#pragma once

#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/friends.h"
#include "ui/screen.h"

#include <string>
#include <vector>

namespace ui {

/* What one of them is doing this very moment, in words. */
std::string what_it_does(const Brood &all, const Brood::One &o);

class FriendsScreen : public Screen {
public:
    FriendsScreen();
    ~FriendsScreen() override;          /* the keyboard's callback points here */
    Action input(uint32_t pressed) override;
    void draw(double now, float dt) override;
    bool animating() const override { return true; }
    float nav_alpha() const override { return 0.f; }

private:
    void draw_friends(double now, float dt, float a);
    void draw_book(double now, float dt, float a);

    bool m_book = false;
    int m_row = 0, m_cell = 0;
    Anim m_scroll;                      /* the book's rows that are above */
    Medusa m_large;                     /* the one he is on, as large as it can be */
    int m_large_of = -1;
    int m_goes = 0;                     /* asked once whether that one is to go: once more, and it does */
    double m_asked = -10, m_now = 0;
    gfx::Point m_eye{960, 540};         /* where the window looks */
    float m_zoom = 3;
    bool m_looked = false;
    Anim m_turn;                        /* 0 the friends .. 1 the book */
    Drop m_drop;
    Medusa m_portrait;
    uint32_t m_portrait_of = 0;
    std::vector<Medusa> m_kinds;
    gfx::Drawing m_d, m_light;
    std::string m_said;                 /* what has just been done, for a moment */
    double m_said_at = -10;
};

} // namespace ui
