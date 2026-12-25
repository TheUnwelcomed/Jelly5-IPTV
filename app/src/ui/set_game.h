/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_FRIENDS_V1: the console on the sea bed is still plugged into the old
 * television, and now and then one of the friends sits down on it and plays: the game of
 * ui/adrift_game.h, for real. What it does with its bell is what the little one on the screen does;
 * how well it does is up to it, and its best is remembered. Others come to watch, and the next one
 * has a go. This says when, and what is on the screen.
 *
 * Once in a while something of gold goes by on it, very quickly. That is all that is ever said
 * about that.
 */
#pragma once

#include "ui/adrift_game.h"
#include "ui/brood.h"

namespace ui {

class SetGame {
public:
    /* screen: where the television is. */
    void live(Brood &brood, gfx::Point screen, double now, float dt);
    /* What is on it; null: nobody plays. */
    const adrift::DriftGame *on() const { return m_who ? &m_game : nullptr; }
    /* How far across the screen the gold is, 0..1; below 0: it is not there. */
    float gold() const { return m_gold; }

private:
    float chance();
    adrift::DriftGame m_game;
    uint32_t m_who = 0, m_seed = 3;
    int m_left = 0, m_gold_at = -1;
    float m_wait = 0, m_gold = -1;
};

} // namespace ui
