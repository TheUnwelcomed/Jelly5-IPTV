/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: what the jellyfish's small console does by itself while a theme is
 * on. It starts, with a line for each thing that comes up, when the app does; and a film that is
 * being opened goes into it as a disc.
 */
#pragma once

#include "gfx/gfx.h"
#include "ui/jelly_draw.h"

#include <string>
#include <vector>

namespace ui {

/* A thing that comes up at the start: its name, how it is, and whether that is all. */
struct StartLine {
    enum How { Waits, There, Missing } how = Waits;
    std::string name, state;
};
/* Those lines, one after the other as they would be written, from `at` (the first line's baseline) down.
 * age: seconds since the app was there. */
void draw_start_lines(const std::vector<StartLine> &lines, gfx::Point at, double age, double now, float opacity);

/* `picture` as a disc, into the console that stands at `foot` (so many pixels to a unit of its: it is
 * 46 high); since: seconds since it was asked for. It goes on running after. */
void draw_film_in(const gfx::Texture *picture, gfx::Point foot, float size, double since, double now, float opacity);

/* JELLY5_FRIENDS_V1: the golden cartridge, in the slot on top of a console that stands so; in: how far
 * down it is, 1 all the way (what is left of it can still be seen). Rings of light go out from it. */
void draw_cartridge(const jelly::View &view, const jelly::Stand &stand, double now, float line, float strength, float in = 1, bool rings = true);

} // namespace ui
