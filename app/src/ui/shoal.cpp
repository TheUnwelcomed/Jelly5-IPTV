/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: shoal.h has what this is.
 */
#include "ui/shoal.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>

namespace ui {

using gfx::Point;
using jelly::drift;
using jelly::kPi;

float Shoals::chance()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

void Shoals::live(const gfx::Rect &room, const gfx::Rect &quiet, const std::vector<Brood::One> &jellies, double now, float dt)
{
    const auto somewhere = [&] {
        Point p;
        for (int i = 0; i < 8; i++) {
            p = {room.x + (0.04f + 0.92f * chance()) * room.w, room.y + (0.10f + 0.80f * chance()) * room.h};
            if (quiet.w <= 0 || p.x < quiet.x - 60 || p.x > quiet.x + quiet.w + 60 || p.y < quiet.y - 40 || p.y > quiet.y + quiet.h + 40)
                break;
        }
        return p;
    };
    if (m_all.empty()) {
        m_seed ^= (uint32_t)(int64_t)(now * 1e6) | 1;
        for (int s = 0; s < kShoals; s++) {
            const Point at = somewhere();
            for (int i = 0; i < 13; i++) {
                Fish f;
                f.at = {at.x + 90 * (chance() - 0.5f), at.y + 60 * (chance() - 0.5f)};
                f.v = {40 * (chance() - 0.5f), 10 * (chance() - 0.5f)};
                f.size = 8.5f + 5 * chance() + (s == 1 ? 3.5f : 0);
                f.own = chance();
                f.shoal = s;
                m_all.push_back(f);
            }
        }
    }
    for (int s = 0; s < kShoals; s++) {
        Point mid{0, 0};
        int n = 0;
        for (const Fish &f : m_all)
            if (f.shoal == s)
                mid.x += f.at.x, mid.y += f.at.y, n++;
        mid.x /= (float)n, mid.y /= (float)n;
        if (now > m_shoal[s].until || std::hypot(mid.x - m_shoal[s].to.x, mid.y - m_shoal[s].to.y) < 110) {
            m_shoal[s].to = somewhere();
            m_shoal[s].until = now + 8 + 14 * chance();
        }
    }
    static std::vector<Point> push;
    push.assign(m_all.size(), {0, 0});
    for (size_t i = 0; i < m_all.size(); i++) {
        Fish &f = m_all[i];
        Point a{0, 0}, with{0, 0}, mid{0, 0};
        float n = 0;
        for (size_t j = 0; j < m_all.size(); j++) {
            const Fish &o = m_all[j];
            const Point d{o.at.x - f.at.x, o.at.y - f.at.y};
            const float l = std::hypot(d.x, d.y);
            if (i == j || l > 150)
                continue;
            if (l < 2.5f * f.size) {                    /* too near */
                const float k = 260 * (1 - l / (2.5f * f.size)) / std::max(1.f, l);
                a.x -= d.x * k, a.y -= d.y * k;
            }
            if (o.shoal == f.shoal)
                with.x += o.v.x, with.y += o.v.y, mid.x += d.x, mid.y += d.y, n++;
        }
        if (n > 0) {
            a.x += 1.5f * (with.x / n - f.v.x) + 0.55f * mid.x / n;
            a.y += 1.5f * (with.y / n - f.v.y) + 0.55f * mid.y / n;
        }
        const Point to{m_shoal[f.shoal].to.x - f.at.x, m_shoal[f.shoal].to.y - f.at.y};
        const float far = std::max(1.f, std::hypot(to.x, to.y));
        a.x += 46 * to.x / far, a.y += 34 * to.y / far;
        a.x += 40 * drift(now * 0.4, 9100 + (uint32_t)i), a.y += 30 * drift(now * 0.37, 9300 + (uint32_t)i);
        for (const Brood::One &o : jellies) {
            const Point d{f.at.x - o.at.x, f.at.y - o.at.y};
            const float l = std::hypot(d.x, d.y), near = 1.1f * o.s() + 26;
            if (l < near) {
                const float k = 900 * (1 - l / near) / std::max(1.f, l);
                a.x += d.x * k, a.y += d.y * k;
            }
        }
        if (quiet.w > 0 && f.at.x > quiet.x - 50 && f.at.x < quiet.x + quiet.w + 50 && f.at.y > quiet.y - 40 && f.at.y < quiet.y + quiet.h + 40) {
            const float up = f.at.y - quiet.y, down = quiet.y + quiet.h - f.at.y, right = quiet.x + quiet.w - f.at.x;
            if (right < std::min(up, down) * 1.6f)
                a.x += 420;
            else
                a.y += up < down ? -420.f : 420.f;
        }
        push[i] = a;
    }
    for (size_t i = 0; i < m_all.size(); i++) {
        Fish &f = m_all[i];
        f.v.x += push[i].x * dt, f.v.y += push[i].y * dt;
        const float l = std::max(1e-3f, std::hypot(f.v.x, f.v.y)), pace = 62 + 26 * f.own, most = pace + 330 * f.fright, least = 0.45f * pace;
        const float to = std::max(least, std::min(most, l)), k = 1 + (to / l - 1) * (1 - std::exp(-(l > most ? 5.f : 3.f) * dt));
        f.v.x *= k, f.v.y *= k * (1 - 0.35f * dt);        /* they like it level */
        f.at.x += f.v.x * dt, f.at.y += f.v.y * dt;
        f.fright *= std::exp(-1.5f * dt);
        f.tail += dt * (5 + 0.16f * l);
    }
}

void Shoals::rush(Point at, Point way, float reach)
{
    for (Fish &f : m_all) {
        const Point d{f.at.x - at.x, f.at.y - at.y};
        const float l = std::max(1.f, std::hypot(d.x, d.y)), k = smoothstep(1.15f - l / reach);
        if (k <= 0.02f)
            continue;
        f.fright = std::min(1.f, f.fright + k);
        f.v.x += k * (300 * d.x / l + 0.6f * way.x), f.v.y += k * (240 * d.y / l + 0.6f * way.y);
    }
}

void Shoals::draw(uint32_t water, float strength, float dx) const
{
    static const uint32_t kBack[kShoals] = {0xffffc857u, 0xffff7d5cu, 0xffbfefffu}, kBelly[kShoals] = {0xfffff0b8u, 0xffffd6b0u, 0xffffffffu};
    gfx::Drawing &d = m_drawing;
    d.clear();
    for (const Fish &f : m_all) {
        const float l = std::max(1e-3f, std::hypot(f.v.x, f.v.y));
        Point along{f.v.x / l, 0.7f * f.v.y / l};
        const float m = std::max(1e-3f, std::hypot(along.x, along.y));
        along = {along.x / m, along.y / m};
        const float side = along.x < 0 ? -1.f : 1.f;    /* its back stays up */
        const Point up{along.y * side, -along.x * side};
        const auto at = [&](float x, float y) { return Point{f.at.x + (along.x * x + up.x * y) * f.size, f.at.y + (along.y * x + up.y * y) * f.size}; };
        const float wag = 0.30f * std::sin(f.tail);
        const uint32_t back = blend(kBack[f.shoal], water, 0.32f - 0.22f * f.own), belly = blend(kBelly[f.shoal], water, 0.38f - 0.22f * f.own);
        const Point tail[4] = {at(-0.72f, 0), at(-1.42f, 0.46f + wag), at(-1.20f, wag), at(-1.42f, -0.46f + wag)};
        d.shape(tail, 4, at(-1.05f, 0.5f * wag), alpha(back, 0.9f), alpha(back, 0.9f));
        Point body[14];
        for (int i = 0; i < 14; i++) {
            const float w = 2 * kPi * (float)i / 14, x = std::cos(w), thick = 0.40f * std::sin(w) * (x > 0 ? 1 - 0.18f * x : 1 + 0.42f * x);
            body[i] = at(x * 0.95f, thick);
        }
        d.shape(body, 14, f.at, back, belly);
        d.glow(at(0.60f, 0.09f), 0.16f * f.size + 0.6f, 0.16f * f.size + 0.6f, 0xff0c1c26u);
    }
    d.draw(dx, 0, strength);
}

} // namespace ui
