/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: Innstillinger, Tema. Each theme is a window with its place alive in
 * it; the one that has the focus is what the whole app looks like for as long as it has. Cross
 * chooses it for the day, the night, or both. Beside them, what else there is to set.
 */
#pragma once

#include "ui/screen.h"
#include "ui/theme.h"

#include <string>
#include <vector>

namespace ui {

class ThemeScreen : public Screen {
public:
    enum Row { When, From, To, NeonLight, SignText, Life, Mood, Friends, Cartridge, Music, Sounds, Blocks, Dim, Tube, Seasons, LightBar, Alone, Rows };

    ThemeScreen();
    ~ThemeScreen() override;            /* nothing is tried on any more; the keyboard's callback points here */
    void activate() override;
    Action input(uint32_t pressed) override;
    void draw(double now, float dt) override;
    bool animating() const override { return true; }
    float nav_alpha() const override { return 0.f; }

private:
    void change(Row r, int dir);
    std::string value(Row r) const;
    void keep();                        /* what is chosen: at once, and in the settings */
    gfx::Rect window_at(int i) const;
    static std::vector<Row> rows();     /* those there are: not everybody has all of them */
    Row row() const;                    /* the one the focus is on */

    theme::Choice m_choice;
    int m_window = 0, m_row = 0;
    bool m_rows = false;                /* the focus is among the rows */
    bool m_night = false;               /* it is, by the clock */
    int m_ask = -1;                     /* the question over a window: 0 by day, 1 by night, 2 both */
    Anim m_asking;
    Lifts m_lifts;
    Drop m_drop, m_ask_drop;
    double m_now = 0;
    int m_minutes = 5;                  /* Alone */
};

/* As the settings have it. */
theme::Choice theme_choice();

} // namespace ui
