/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_FRIENDS_V1: see hermit.h.
 */
#include "ui/hermit.h"
#include "ui/anim.h"
#include "ui/attic.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>

namespace ui {

using gfx::Inked;
using gfx::Point;
using jelly::drift;
using jelly::kPi;

float Hermit::chance()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

void Hermit::live(Ground ground, float from, float to, float not_there, const Brood &others, double now, float dt)
{
    if (m_x < from || m_x > to) {
        m_seed ^= (uint32_t)(int64_t)(now * 997) | 1;
        m_x = from + (to - from) * (0.1f + 0.8f * chance());
        m_way = m_look = chance() < 0.5f ? -1.f : 1.f;
        m_until = now + 2;
    }
    const Point at{m_x, ground(m_x) - 16};
    bool near = false;
    for (const Brood::One &o : others.all())
        near |= std::hypot(o.at.x - at.x, o.at.y - at.y) < 0.8f * o.s() + 46 && o.s() > 34;
    if (near && m_does != Hides)
        m_does = Hides, m_until = now + 2.5 + 3 * chance();
    if (now > m_until && !near) {
        const float a = chance();
        m_does = a < 0.52f ? Walks : a < 0.78f || now < m_meal ? Stands : Eats;
        m_until = now + (m_does == Walks ? 4 + 9 * chance() : m_does == Eats ? 5 + 3 * chance() : 1.5 + 3 * chance());
        if (m_does == Eats)
            m_meal = now + 25;
        if (m_does == Walks && chance() < 0.35f)
            m_way = -m_way;
    }
    if (m_x < from + 30 || m_x > to - 30)
        m_way = m_x < (from + to) / 2 ? 1.f : -1.f;
    const float ahead = m_x + 60 * m_way;
    if (std::fabs(ahead - not_there) < 96 && std::fabs(m_x - not_there) > std::fabs(ahead - not_there))
        m_way = -m_way;
    const float pace = m_does == Walks ? 30 + 12 * drift(now * 0.7, 9500) : 0;
    m_x += m_way * pace * dt;
    m_walk = (float)std::fmod(m_walk + pace * dt * 0.42f, 2 * kPi);
    const auto ease = [&](float &v, float want, float rate) { v += (want - v) * (1 - std::exp(-rate * dt)); };
    ease(m_hid, m_does == Hides ? 1.f : 0.f, m_does == Hides ? 14.f : 2.2f);
    ease(m_eats, m_does == Eats ? 1.f : 0.f, 4);
    ease(m_look, m_way, 5);
}

void Hermit::draw(Ground ground, House house, float size, double now, float strength)
{
    if (m_x < 0 || strength <= 0.01f)
        return;
    gfx::Drawing &d = m_is;
    const float out = 1 - m_hid, y0 = ground(m_x), tilt = 0.5f * std::atan2(ground(m_x + 14) - ground(m_x - 14), 28.f), lift = 9 * out + 1.2f * std::fabs(std::sin(m_walk)) * out;
    gfx::push_place(m_x, y0, size);         /* (drawn about where it stands) */
    d.clear();
    const Point foot{0, -lift};
    const auto in = [&](float x, float y) { return Point{foot.x + x * std::cos(tilt) - y * std::sin(tilt), foot.y + x * std::sin(tilt) + y * std::cos(tilt)}; };
    const auto low = [&](float x) { return (ground(m_x + x * size) - y0) / size; };
    const uint32_t red = 0xffe8603cu, dark = 0xff9a2c1cu;
    for (int i = 0; i < 6 && out > 0.15f; i++) {    /* its legs, those that are ahead first */
        const float side = i % 2 ? 1.f : -1.f, k = (float)(i / 2), step = std::sin(m_walk + 2.1f * k + (i % 2 ? kPi : 0.f)), reach = (11 + 5 * k) * out;
        const Point a = in(side * (3 + 2 * k), -2), b = in(side * (6 + reach * 0.62f), -7 - 3 * std::max(0.f, step)), e{side * (8 + reach) + 3.5f * step * m_way, low(side * (8 + reach)) - 1 - 3 * std::max(0.f, step)};
        const Inked p[3] = {{a.x, a.y, 3.2f, dark}, {b.x, b.y, 3.0f, red}, {e.x, e.y, 1.6f, 0xffffb090u}};
        d.line(p, 3);
    }
    /* the house, open towards where it is going */
    const float lean = (house == Box ? -0.62f : -0.95f) * m_look - 0.10f * std::sin(m_walk) * out;
    const auto wall = [&](float x, float y) {
        const float cs = std::cos(lean), sn = std::sin(lean);
        return in(x * cs - y * sn - 3 * m_look, -5 + x * sn + y * cs);
    };
    const float near = m_look > 0 ? 1.f : -1.f;
    if (out > 0.12f) {                              /* it looks out of it */
        const Point m = in(near * 13 * out, -7);
        d.glow(m, 11 * out + 2, 9 * out + 2, red), d.glow({m.x, m.y - 1}, 7 * out, 5 * out, 0xffff9470u);
        for (const float e : {-1.f, 1.f}) {
            const float up = 12 * out + 1.5f * drift(now * 0.9 + e, 9510);
            const Point a{m.x + 2.5f * e, m.y - 5}, b{m.x + 4.2f * e + 2 * near, m.y - 5 - up};
            const Inked p[2] = {{a.x, a.y, 2.0f, red}, {b.x, b.y, 1.8f, red}};
            d.line(p, 2);
            const bool blinks = std::fmod(now + 0.03 * e, 4.7) < 0.12;
            d.glow(b, 3.4f, blinks ? 1.f : 3.4f, 0xff140a0au);
            if (!blinks)
                d.glow({b.x + 0.8f, b.y - 1}, 1.2f, 1.2f, 0xffffffffu);
        }
        for (const float e : {-1.f, 1.f}) {         /* one claw is always the larger */
            const float big = e * near > 0 ? 1.25f : 0.9f, chew = m_eats * (0.5f + 0.5f * std::sin((float)std::fmod(now * 7, 2.0 * kPi)));
            const Point hand{m.x + near * (11 - 5 * m_eats) * out + 7 * e, m.y + (3 - 7 * m_eats) * out + 2 * std::sin(m_walk + e)};
            const Inked arm[2] = {{m.x + 4 * e, m.y + 3, 3.4f, dark}, {hand.x, hand.y, 3.2f, red}};
            d.line(arm, 2);
            d.glow(hand, 5.4f * big, 4.6f * big, red);
            for (const float f : {-1.f, 1.f}) {
                const float g = (near > 0 ? 0.f : kPi) + f * (0.30f + 0.28f * chew + 0.10f * std::sin((float)std::fmod(now * 0.9, 2.0 * kPi) + e));
                const Inked claw[2] = {{hand.x, hand.y, 3.2f * big, red}, {hand.x + 9 * big * std::cos(g), hand.y + 9 * big * std::sin(g), 1.2f, 0xffffc0a8u}};
                d.line(claw, 2);
            }
            if (m_eats > 0.4f && e > 0)
                d.glow({hand.x + 8 * near, hand.y - 1}, 5, 4.6f, alpha(0xfffff0b8u, m_eats));
        }
    }
    if (house == Box) {
        for (int i = 0; i < 6; i++) {
            const float a = -1 + (float)i / 3, b = a + 1.f / 3;
            const Point q[4] = {wall(a * 12, -36), wall(b * 12, -36), wall(b * 17, 0), wall(a * 17, 0)};
            d.shape(q, 4, {(q[0].x + q[2].x) / 2, (q[0].y + q[2].y) / 2}, i % 2 ? 0xffb82c3eu : 0xfff0e6d4u, i % 2 ? 0xff6c1826u : 0xffb6a48au);
        }
        const Point rim[2] = {wall(-17, 0), wall(17, 0)};
        const Inked r[2] = {{rim[0].x, rim[0].y, 2, 0xfffff8ecu}, {rim[1].x, rim[1].y, 2, 0xfffff8ecu}};
        d.line(r, 2);
    } else {
        /* a small amphora, that lies on its side with its mouth to the front */
        static const float kForm[9][2] = {{2, 11}, {-2, 8.5f}, {-8, 8}, {-13, 12}, {-20, 17}, {-29, 17.5f}, {-38, 13}, {-45, 7}, {-49, 8}};
        gfx::Tinted p[2 * 9];
        uint16_t t[6 * 8];
        int m = 0;
        for (int i = 0; i < 9; i++) {
            const Point a = wall(-kForm[i][1], kForm[i][0]), b = wall(kForm[i][1], kForm[i][0]);
            p[2 * i] = {a.x, a.y, 0xff17110fu}, p[2 * i + 1] = {b.x, b.y, 0xff2c1d17u};
            if (i < 8)
                for (const int e : {0, 1, 3, 0, 3, 2})
                    t[m++] = (uint16_t)(2 * i + e);
        }
        d.surface(p, 18, t, m);
        for (const float s : {-1.f, 1.f}) {
            Inked e[9], h[8];
            for (int i = 0; i < 9; i++) {
                const Point a = wall(s * kForm[i][1], kForm[i][0]);
                e[i] = {a.x, a.y, 1.6f, 0xff3a261cu};
            }
            d.line(e, 9);
            for (int i = 0; i < 8; i++) {
                const float w = kPi * (float)i / 7;
                const Point a = wall(s * (9 + 8 * std::sin(w)), -9 + 7.5f * std::cos(w));
                h[i] = {a.x, a.y, 2.6f, 0xff1c1411u};
            }
            d.line(h, 8);
        }
        const Point k0 = wall(-16.5f, -20), k1 = wall(16.5f, -20), f0 = wall(-13.5f, -37), f1 = wall(13.5f, -37), m0 = wall(-11, 1), m1 = wall(11, 1);
        attic::key(d, k0, k1, 6.5f, 0xffe8702cu);
        for (const auto &l : {std::pair<Point, Point>{f0, f1}, {m0, m1}}) {
            const Inked e[2] = {{l.first.x, l.first.y, 2.2f, 0xffe8702cu}, {l.second.x, l.second.y, 2.2f, 0xffe8702cu}};
            d.line(e, 2);
        }
        attic::fish(d, {wall(0, -31), 19, near, tilt + lean}, now, {});
    }
    d.draw(0, 0, strength);
    gfx::pop_place();
}

} // namespace ui
