/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_FRIENDS_V1: set_game.h has what this is.
 */
#include "ui/set_game.h"

#include <algorithm>

namespace ui {

float SetGame::chance()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

void SetGame::live(Brood &brood, gfx::Point screen, double now, float dt)
{
    const Brood::One *p = brood.player();
    if (!p || !p->who) {
        m_who = 0, m_gold = -1;
        return;
    }
    if (p->who != m_who) {              /* somebody sat down */
        m_who = p->who;
        m_seed ^= (uint32_t)(int64_t)(now * 1e6) | 1;
        m_left = 1 + (int)(2.99f * chance());
        m_wait = 1.2f;
        m_game = adrift::DriftGame();
    }
    if (m_wait > 0) {
        m_wait -= dt;
        if (m_wait > 0)
            return;
        m_game.start((uint32_t)(chance() * 4e9f));
        m_gold = -1;
        m_gold_at = !friends::has_cartridge() && chance() < 0.4f ? 4 + (int)(14 * chance()) : -1;
    }
    const bool was = m_game.out();
    const int ate = m_game.ate();
    if (m_game.it_would_beat()) {
        m_game.beat();
        brood.press(m_who, m_game.ate() != ate ? 0.5f : 0.2f);
    }
    m_game.step(dt);
    if (m_gold_at >= 0 && m_game.past() >= m_gold_at)
        m_gold_at = -1, m_gold = 0;
    if (m_gold >= 0) {
        const bool half = m_gold < 0.5f;
        m_gold += dt / 1.5f;
        if (half && m_gold >= 0.5f)
            brood.thrill(screen, 460);      /* did you see that? */
        if (m_gold > 1)
            m_gold = -1;
    }
    if (m_game.out() && !was) {
        if (friends::Friend *f = friends::by(m_who))
            f->best = std::max(f->best, m_game.score()), f->games++;
    }
    if (m_game.out() && m_game.over() > 1.9f) {
        if (--m_left > 0)
            m_wait = 0.9f;
        else
            brood.enough(m_who, m_game.score() < 500), m_who = 0;
    }
}

} // namespace ui
