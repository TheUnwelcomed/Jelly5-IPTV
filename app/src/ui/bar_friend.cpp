/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: bar_friend.h has what this is.
 */
#include "ui/bar_friend.h"
#include "ui/jelly_draw.h"

#include <algorithm>
#include <cmath>

namespace ui {

using jelly::Vec;

double BarFriend::s_elsewhere = -10;

namespace {
constexpr float kSize = 0.56f;              /* pixels to one of its measures: its bell is 44 wide here */
}

float BarFriend::chance()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

void BarFriend::draw(const gfx::Rect &tab, bool busy, gfx::Point home, float a, float dy, double now, float dt)
{
    const jelly::View view{{gfx::W / 2, home.y + dy}, kSize};
    const float hx = (home.x - gfx::W / 2) / kSize;
    if (!m_born) {
        m_born = true;
        m_seed ^= (uint32_t)(int64_t)(now * 1e6) | 1;
        m_jelly.put({hx - 6, 44, 0}, now, true);
        m_jelly.box_to({hx, 0, 0}, -0.5f);
        m_jelly.let_be();
        m_until = now + 5 + 12 * chance();
        m_in = 0;
    }
    /* Its place on the tab: the right corner, its rim just over the edge. */
    const Vec seat{(tab.x + tab.w - 7 - gfx::W / 2) / kSize, (home.y - (tab.y - 6)) / kSize, 12}, by{hx + 34, 52, 8};
    const Vec at = m_jelly.at();
    const auto far = [&](const Vec &p) { return std::hypot(p.x - at.x, p.y - at.y); };
    if (std::fabs(seat.x - m_seat) > 40) {      /* he went to another: it takes a moment to see that */
        m_seat = seat.x;
        m_noticed = now + 0.15 + 0.5 * chance();
    }
    const bool moved = m_noticed > 0 && now > m_noticed;
    if (moved)
        m_noticed = -1;
    switch (m_is) {
    case Home:
        if (now > m_until || (moved && busy && chance() < 0.6f)) {
            m_is = Going;
            m_carries = m_jelly.holds() && chance() < 0.5f;
            if (!m_carries)
                m_jelly.box_to({hx, 0, 0}, -0.5f);
            m_jelly.flash(0.5f);
        }
        break;
    case Going:
        m_jelly.lead(seat, 200, 1.5f);
        if (far(seat) < 14) {
            m_is = Sits;
            m_until = now + 12 + 26 * chance();
        }
        break;
    case Sits:
        m_jelly.lead(seat, 60);
        if (far(seat) > 60)
            m_is = Going, m_jelly.flash(0.4f);
        else if (now > m_until && !busy)
            m_is = Homeward;
        break;
    case Homeward:
        m_jelly.lead(by, 150, 1.3f);
        if (far(by) < 24) {
            m_is = Home;
            m_until = now + 18 + 45 * chance();
            if (m_carries)
                m_jelly.box_to({hx, 0, 0}, -0.5f);
            else
                m_jelly.box_free();
            m_carries = false;
            m_jelly.let_be();
        }
        break;
    }
    /* At home it has a little water of its own; out, all of the bar's. */
    jelly::Room room;
    room.button = false;
    if (m_is == Home)
        room.left = hx - 62, room.right = hx + 58, room.low = 6, room.high = 74;
    else
        room.left = (30 - gfx::W / 2) / kSize, room.right = (gfx::W - 30 - gfx::W / 2) / kSize, room.low = -10, room.high = 150;
    m_jelly.live(room, now, dt);

    /* One and the same cannot be in two places. */
    m_in += ((now - s_elsewhere < 0.4 ? 0.f : 1.f) - m_in) * (1 - std::exp(-5 * dt));
    if (a * m_in < 0.02f || gfx::vr_scene())
        return;
    gfx::push_opacity(a * m_in);
    gfx::push_life();
    m_jelly.draw_small(view, 1.35f);
    gfx::pop_life();
    gfx::pop_opacity();
}

} // namespace ui
