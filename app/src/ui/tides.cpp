/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_TIDES_V1: the weather (tides.h); those who go by are in passing.cpp.
 */
#include "ui/tides.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>

namespace ui {

using jelly::drift;

static float ease(float v, float to, float rate, float dt) { return v + (to - v) * (1 - std::exp(-rate * dt)); }

/* --- the weather ------------------------------------------------------------------------------------------ */

float Weather::chance()
{
    if (!m_seed)
        m_seed = 0x5a17u ^ (uint32_t)(int64_t)(m_began * 1009) ^ (uint32_t)m_is.days * 7919u;
    m_seed |= 1;
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

void Weather::live(double now, float dt, int days)
{
    m_is.days = std::max(0, days);
    m_is.grown = 1 - std::exp(-(float)m_is.days / 24.f);
    if (m_began <= 0) {                 /* it begins in fair weather */
        m_began = now;
        m_until = now + 70 + 120 * chance();
        m_next_at = now + 25 + 60 * chance();
    }
    if (now > m_until) {
        const int was = m_kind;
        if (m_wants >= 0) {
            m_kind = m_wants;
            m_wants = -1;
        } else if (m_kind != Calm) {    /* after each a quiet while */
            m_kind = Calm;
        } else {                        /* never the same one twice */
            do
                m_kind = Storm + (int)(2.999f * chance());
            while (m_kind == m_was);
        }
        m_was = was != Calm ? was : m_was;
        m_way = chance() < 0.5f ? -1.f : 1.f;
        m_until = now + (m_kind == Calm ? 100 + 200 * chance() : 80 + 110 * chance());
        m_bolt_at = now + 6;
    }
    m_is.storm = ease(m_is.storm, m_kind == Storm ? 1.f : 0.f, 0.22f, dt);
    m_is.bloom = ease(m_is.bloom, m_kind == Bloom ? 1.f : 0.f, 0.25f, dt);
    m_is.current = ease(m_is.current, m_kind == Current ? m_way * (0.75f + 0.25f * drift(now * 0.4, 4100)) : 0.12f * drift(now * 0.03, 4101), 0.35f, dt);
    m_is.warm = drift(now / 240, 4102);
    m_is.bolt = ease(m_is.bolt, 0, 5.5f, dt);
    if (m_is.storm > 0.55f && now > m_bolt_at) {        /* twice, mostly, and then not for a while */
        m_is.bolt = 0.65f + 0.35f * chance();
        m_bolt_at = now + (chance() < 0.55f ? 0.14 + 0.16 * chance() : 3.5 + 11 * chance());
    }
    Tides::Passing &p = m_is.passing;
    if (p.what != Tides::Passing::Nobody) {
        p.go += dt / (float)m_takes;
        if (p.go >= 1)
            p = Tides::Passing(), m_next_at = now + 45 + 130 * chance();
    } else if (now > m_next_at) {
        static const float often[Tides::Passing::Whats] = {0, 0.17f, 0.16f, 0.17f, 0.10f, 0.09f, 0.13f, 0.11f, 0.05f, 0.02f};
        float at = chance();
        int what = Tides::Passing::Whale;
        for (int i = 1; i < Tides::Passing::Whats; i++)
            if ((at -= often[i]) <= 0) {
                what = i;
                break;
            }
        p.what = (Tides::Passing::What)(m_next > 0 ? m_next : what);
        m_next = -1;
        p.go = 0;
        p.side = chance() < 0.5f ? -1.f : 1.f;
        p.deep = chance();
        p.own = m_seed;
        static const float takes[Tides::Passing::Whats] = {1, 46, 34, 38, 52, 26, 40, 44, 42, 26};
        m_takes = takes[p.what] * (0.85f + 0.3f * chance());
    }
}

} // namespace ui
