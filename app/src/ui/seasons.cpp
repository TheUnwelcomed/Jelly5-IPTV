/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: seasons.h has what this is.
 */
#include "ui/seasons.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>

namespace ui {

using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

static float within(float v, float a, float b) { return std::max(a, std::min(b, v)); }

float Fireworks::chance()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

void Fireworks::live(double now, float dt, float a, float b, bool few)
{
    (void)dt;
    if (m_now <= 0) {
        m_seed ^= (uint32_t)(int64_t)(now * 1e6) | 1;
        m_next = now + 1.2;
    }
    m_now = now;
    m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [&](const One &o) { return now - o.bursts > 3.4; }), m_all.end());
    for (One &o : m_all)
        if (!o.open && now >= o.bursts) {
            o.open = true;
            m_burst = o.at, m_has_burst = true;
        }
    if (now < m_next || (int)m_all.size() >= (few ? 3 : 6))
        return;
    m_next = now + a + (b - a) * chance() * chance();
    static const uint32_t kColour[7] = {0xffffc34au, 0xffff4a5au, 0xff5be0ffu, 0xffff7ad0u, 0xff7dffa0u, 0xfffff0d8u, 0xffb48cffu};
    static const Point kFrom[3] = {{190, 640}, {1480, 760}, {1742, 620}};     /* the masts' heads */
    One o;
    o.from = kFrom[std::min(2, (int)(chance() * 3))];
    o.at = {within(o.from.x + 900 * (chance() - 0.5f), 170, 1750), 130 + 300 * chance()};
    o.up = now;
    o.bursts = now + 0.9 + 0.5 * chance();
    o.reach = 130 + 150 * chance();
    o.color = kColour[std::min(6, (int)(chance() * 7))], o.other = kColour[std::min(6, (int)(chance() * 7))];
    o.own = 8000 + (uint32_t)(chance() * 900) * 4;
    const float s = chance();
    o.shape = s < 0.55f ? 0 : s < 0.75f ? 1 : 2;
    m_all.push_back(o);
}

bool Fireworks::burst(Point *at)
{
    if (!m_has_burst)
        return false;
    m_has_burst = false;
    *at = m_burst;
    return true;
}

void Fireworks::draw(float strength) const
{
    if (strength <= 0.01f || m_all.empty())
        return;
    gfx::Tinted p[4 * kSparks * 3];
    uint16_t t[6 * kSparks * 3];
    gfx::push_light();
    for (const One &o : m_all) {
        if (m_now < o.bursts) {      /* on its way up, slower and slower */
            const float u = clamp01((float)((m_now - o.up) / (o.bursts - o.up)));
            gfx::Inked trail[10];
            for (int i = 0; i < 10; i++) {
                const float v = std::max(0.f, u - 0.020f * (float)(9 - i)), e = 1 - (1 - v) * (1 - v);
                const Point q{o.from.x + (o.at.x - o.from.x) * v + 7 * std::sin(17 * v + (float)o.own), o.from.y + (o.at.y - o.from.y) * e};
                trail[i] = {q.x, q.y, 1 + 0.35f * (float)i, alpha(0xffffe2b8u, strength * 0.085f * (float)i * (1 - 0.6f * u))};
            }
            gfx::line(trail, 10);
            gfx::glow({trail[9].x, trail[9].y}, 16, 16, alpha(0xffffd9a0u, 0.7f * strength));
            continue;
        }
        const float s = (float)(m_now - o.bursts), life = clamp01(1 - s / 3.2f);
        if (s < 0.9f)
            gfx::glow(o.at, o.reach * 1.9f, o.reach * 1.7f, alpha(o.color, 0.34f * strength * (1 - s / 0.9f) * (1 - s / 0.9f)));
        if (s < 0.25f)
            gfx::glow(o.at, 70, 70, alpha(0xffffffffu, strength * (1 - s / 0.25f)));
        int n = 0;
        for (int i = 0; i < kSparks; i++) {
            const float a = std::fabs(std::sin((float)(o.own + (uint32_t)i) * 12.9898f) * 43758.5453f), b = std::fabs(std::sin((float)(o.own + (uint32_t)i) * 78.233f) * 24634.6345f);
            const float ra = a - std::floor(a), rb = b - std::floor(b);
            float w = 2 * kPi * ((float)i + 0.6f * ra) / kSparks, far = 1, hang = 1;
            if (o.shape == 0) {          /* a ball, seen from anywhere */
                far = std::sqrt(clamp01(1 - (1 - 2 * rb) * (1 - 2 * rb)));
            } else if (o.shape == 1) {   /* a ring */
                far = 0.94f + 0.12f * rb;
            } else if (i < 26) {         /* a bell: the upper half, */
                w = kPi + kPi * (float)i / 25;
                far = 0.95f + 0.1f * rb;
            } else {                     /* and what hangs from it */
                w = kPi * (0.12f + 0.76f * (float)((i - 26) % 5) / 4);
                far = 0.35f + 0.75f * (float)((i - 26) / 5) / 3;
                hang = 2.4f;
            }
            const float out = o.reach * far * (1 - std::exp(-3.4f * s)), fall = 13 * hang * s * s;
            const Point at{o.at.x + out * std::cos(w) * (o.shape == 1 ? 1.25f : 1.f) + 5 * drift(m_now * 0.9, o.own + (uint32_t)i), o.at.y + out * std::sin(w) * (o.shape == 1 ? 0.42f : 0.92f) + fall};
            const float twinkle = s > 1.2f ? 0.45f + 0.55f * std::fabs(std::sin(23 * s + 9 * ra)) : 1, on = strength * std::pow(life, 1.4f) * twinkle;
            const float r = (1.5f + 2.1f * life) * (0.75f + 0.5f * rb);
            const uint32_t c = blend(i % 3 ? o.color : o.other, 0xffffffffu, 0.55f * std::exp(-2 * s));
            /* a spark: a soft one, a bright one, and a tail the way it came */
            const float back = std::max(0.f, 26 * std::exp(-2.6f * s)), dx = std::cos(w), dy = std::sin(w);
            const auto quad = [&](Point m, float x, float y, float a_) {
                const uint32_t k = alpha(c, a_);
                p[4 * n] = {m.x, m.y - y, k}, p[4 * n + 1] = {m.x + x, m.y, k}, p[4 * n + 2] = {m.x, m.y + y, k}, p[4 * n + 3] = {m.x - x, m.y, k};
                const uint16_t e = (uint16_t)(4 * n), one[6] = {e, (uint16_t)(e + 1), (uint16_t)(e + 2), e, (uint16_t)(e + 2), (uint16_t)(e + 3)};
                std::copy(one, one + 6, t + 6 * n++);
            };
            quad(at, 3.2f * r, 3.2f * r, 0.20f * on);
            quad(at, r, r, on);
            if (back > 2) {
                const Point m{at.x - dx * back, at.y - dy * back}, side{-dy * r * 0.7f, dx * r * 0.7f};
                p[4 * n] = {at.x + side.x, at.y + side.y, alpha(c, 0.6f * on)}, p[4 * n + 1] = {at.x - side.x, at.y - side.y, alpha(c, 0.6f * on)};
                p[4 * n + 2] = {m.x - 0.2f * side.x, m.y - 0.2f * side.y, alpha(c, 0)}, p[4 * n + 3] = {m.x + 0.2f * side.x, m.y + 0.2f * side.y, alpha(c, 0)};
                const uint16_t e = (uint16_t)(4 * n), one[6] = {e, (uint16_t)(e + 1), (uint16_t)(e + 2), e, (uint16_t)(e + 2), (uint16_t)(e + 3)};
                std::copy(one, one + 6, t + 6 * n++);
            }
        }
        gfx::surface(p, 4 * n, t, 6 * n);
    }
    gfx::pop_light();
}

void draw_pumpkins(double now, float strength)
{
    if (strength <= 0.01f)
        return;
    static const struct {
        float x, y, r, lean;
    } kAll[5] = {{262, 1026, 34, -0.10f}, {332, 1040, 22, 0.14f}, {688, 1046, 27, 0.05f}, {1416, 1032, 38, 0.08f}, {1500, 1046, 24, -0.16f}};
    for (int i = 0; i < 5; i++) {
        const auto &k = kAll[i];
        const float c = std::cos(k.lean), s = std::sin(k.lean);
        const auto on = [&](float x, float y) { return Point{k.x + (x * c - y * s) * k.r, k.y + (x * s + y * c) * k.r}; };
        const float light = 0.62f + 0.25f * drift(now * 2.7, 8800 + (uint32_t)i) + 0.13f * drift(now * 9, 8810 + (uint32_t)i);
        gfx::push_light();
        gfx::glow(on(0, 0), 3.4f * k.r, 2.9f * k.r, alpha(0xffff8a1eu, 0.34f * light * strength));
        gfx::pop_light();
        /* its ribs, the outer ones first */
        for (const float x : {-0.62f, 0.62f, -0.32f, 0.32f, 0.f}) {
            Point rib[22];
            for (int e = 0; e < 22; e++) {
                const float w = 2 * kPi * (float)e / 22;
                rib[e] = on(x + 0.46f * std::cos(w), 0.78f * std::sin(w) * (1 - 0.12f * std::fabs(x)));
            }
            gfx::shape(rib, 22, on(x, 0), alpha(blend(0xffb8450fu, 0xff2a0d06u, 0.25f + 0.5f * std::fabs(x)), strength), alpha(0xff3a1408u, strength));
            gfx::stroke(rib, 22, 1.4f, alpha(0xffff9a3cu, 0.42f * strength), alpha(0xffff9a3cu, 0.42f * strength), true);
        }
        const Point stalk[4] = {on(-0.05f, -0.74f), on(0.02f, -0.92f), on(0.10f, -1.02f), on(0.24f, -1.06f)};
        gfx::stroke(stalk, 4, 0.15f * k.r, alpha(0xff5f8a3au, 0.9f * strength), alpha(0xff5f8a3au, 0.9f * strength));
        /* and what the light comes out of */
        const uint32_t hot = alpha(blend(0xffff8a1eu, 0xfffff0b0u, 0.35f + 0.5f * light), strength), low = alpha(0xffff9a2au, strength);
        for (const float side : {-1.f, 1.f}) {
            const Point eye[3] = {on(side * 0.30f, -0.34f), on(side * 0.46f, -0.04f), on(side * 0.14f, -0.06f)};
            gfx::shape(eye, 3, {(eye[0].x + eye[1].x + eye[2].x) / 3, (eye[0].y + eye[1].y + eye[2].y) / 3}, hot, low);
        }
        for (int e = 0; e < 5; e++) {        /* a mouth of five teeth */
            const float x0 = -0.50f + 0.20f * (float)e, x1 = x0 + 0.20f, up0 = 0.16f + 0.10f * (1 - 4 * x0 * x0), up1 = 0.16f + 0.10f * (1 - 4 * x1 * x1), mid = (x0 + x1) / 2;
            const Point tooth[4] = {on(x0, up0), on(mid, e % 2 ? up0 + 0.10f : up0), on(x1, up1), on(mid, (e % 2 ? up0 + 0.30f : up0 + 0.20f))};
            gfx::shape(tooth, 4, {(tooth[0].x + tooth[2].x) / 2, (tooth[1].y + tooth[3].y) / 2}, hot, low);
        }
    }
}

} // namespace ui
