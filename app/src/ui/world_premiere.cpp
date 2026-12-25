/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: a cinema before the film: a curtain that is never quite still, the projector's
 * light over everybody's heads with the dust in it, and the seats, seen from the last row. Some are
 * taken: they come and sit down, look, and swim off again when they have had enough. The hall is lit
 * by what the viewer is on, as if that were on the screen.
 */
#include "ui/world.h"
#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>

namespace ui {
namespace {

using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

const Brood::Ink kGold{0xffffbe55u, 0xff6b3a0cu, 0xffffe2a0u, 0xfffff8e4u, 1.05f};
constexpr int kSeats = 11;
float seat_x(int i) { return 60 + 180 * (float)i; }
constexpr float kSeatTop = 942;

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}

class PremiereWorld : public World {
public:
    void live(const See &s) override
    {
        static const int kMany[3] = {0, 5, 10}, kSmall[3] = {2, 4, 7};
        static const float kLively[3] = {0.1f, 0.45f, 0.9f};
        const int life = std::max(0, std::min(2, s.life)), mood = std::max(0, std::min(2, s.mood));
        m_brood.set(s.window ? kSmall[life] : kMany[life], kLively[mood]);
        if (!m_known) {
            m_known = true;
            m_sea.room = {40, 80, 1840, 900};
            for (int i = 0; i < kSeats; i++)
                if (i != 5)
                    for (int twice = 0; twice < 2; twice++)     /* (there is always one free, and they like to sit) */
                        m_sea.seats.push_back({{seat_x(i), kSeatTop - 4}, 40});
            m_sea.sights = {{{960, 430}, 260}, {{960, 940}, 60}};
        }
        m_sea.quiet = s.quiet;
        m_sea.chosen = s.eye, m_sea.chosen_since = s.eye_since;
        const Point eye{s.eye.x + s.eye.w / 2, s.eye.y + s.eye.h / 2};
        const bool there = s.eye.w > 0;
        if (there && m_there) {
            const Point by{eye.x - m_eye.x, eye.y - m_eye.y};
            const float far = std::hypot(by.x, by.y), k = std::min(1.f, 260 / std::max(1.f, far));
            if (far > 30)
                m_brood.rush(eye, {by.x * k, by.y * k}, 380, 0.4f);
        }
        m_there = there, m_eye = eye;
        m_sea.lamp = {1240, 360}, m_sea.lamp_on = 0.8f;
        m_brood.live(m_sea, s.now, s.dt);
    }

    void back(const See &s, float strength) override
    {
        const float k = 1 - 0.40f * s.calm;
        curtain(s, k, strength);
        /* the light of the film, from the screen that is behind the viewer's back */
        const float flicker = 0.86f + 0.14f * drift(s.now * 2.3, 9900) + 0.10f * drift(s.now * 0.6, 9910);
        gfx::push_light();
        gfx::glow({960, 420}, 1050, 560, alpha(0xffff9a4au, 0.13f * flicker * k * strength));
        gfx::pop_light();
        m_brood.draw(kGold, Brood::Far, strength * (0.55f + 0.45f * k));
        beam(s, flicker, k * strength);
    }

    void near(const See &s, float strength) override
    {
        m_brood.draw(kGold, Brood::Near, strength);
        seats(s, strength);
    }
    void glass(const See &, float strength) override { m_brood.draw(kGold, Brood::AtGlass, strength * 0.9f); }

private:
    /* Folds of velvet: each a little by itself, and a breath of air that goes along them all. */
    void curtain(const See &s, float k, float strength)
    {
        constexpr int nx = 240, ny = 5;
        static gfx::Tinted p[(nx + 1) * (ny + 1)];
        static uint16_t t[6 * nx * ny];
        const auto dim = [&](uint32_t c) { return alpha((c & 0xff000000u) | (blend(0xff000000u, c, k) & 0xffffffu), strength); };
        int m = 0;
        for (int j = 0; j <= ny; j++) {
            const float v = (float)j / ny;
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / nx * 27;
                const float air = 0.34f * v * (drift(s.now * 0.16 - u * 0.06, 9950) + 0.5f * drift(s.now * 0.31 - u * 0.11, 9960));
                const float fold = u + air + 0.22f * std::sin(u * 0.9f), f = 0.5f + 0.5f * std::cos(2 * kPi * fold);
                const float shine = std::pow(f, 2.2f), mid = std::exp(-std::pow(((float)i / nx - 0.5f) / 0.42f, 2.f)), fall = 1 - 0.55f * v * v;
                uint32_t c = blend(0xff1a0309u, 0xff7c1428u, clamp01((0.16f + 0.84f * shine) * (0.40f + 0.60f * mid) * fall));
                c = blend(c, 0xffe0563cu, 0.16f * std::pow(f, 9.f) * mid * fall);
                p[j * (nx + 1) + i] = {gfx::W * (float)i / nx, gfx::H * v, dim(c)};
                if (i < nx && j < ny) {
                    const int o = j * (nx + 1) + i, w = nx + 1;
                    for (const int e : {o, o + 1, o + w, o + 1, o + w + 1, o + w})
                        t[m++] = (uint16_t)e;
                }
            }
        }
        gfx::surface(p, (nx + 1) * (ny + 1), t, m);
    }

    void beam(const See &s, float flicker, float strength)
    {
        const Point from{1980, -60};
        constexpr int n = 14;
        gfx::Tinted p[3 * (n + 1)];
        uint16_t t[12 * n];
        int m = 0;
        for (int i = 0; i <= n; i++) {
            const float f = (float)i / n, w = kPi * (0.77f + 0.145f * f), edge = std::pow(std::max(0.f, std::sin(kPi * f)), 1.4f) * (0.80f + 0.20f * std::sin(f * 21 + (float)s.now * 0.5f));
            const Point way{std::cos(w), -std::cos(kPi / 2 + w)};
            for (int j = 0; j < 3; j++) {
                const float l = j == 0 ? 60 : j == 1 ? 1100 : 2300;
                p[3 * i + j] = {from.x + way.x * l, from.y + way.y * l, alpha(0xffffe3b0u, edge * flicker * (j == 0 ? 0.40f : j == 1 ? 0.13f : 0.02f))};
            }
            if (i < n)
                for (int j = 0; j < 2; j++)
                    for (const int e : {3 * i + j, 3 * i + j + 1, 3 * i + j + 3, 3 * i + j + 1, 3 * i + j + 4, 3 * i + j + 3})
                        t[m++] = (uint16_t)e;
        }
        gfx::push_opacity(strength);
        gfx::push_light();
        gfx::surface(p, 3 * (n + 1), t, m);
        /* the dust, that is only there where the light is */
        m_dust.clear();
        const int many = s.window ? 60 : 130;
        for (int i = 0; i < many; i++) {
            const float a = noise(i * 1.3f), b = noise(i * 2.9f), z = noise(i * 4.7f);
            const float x = (float)std::fmod(a * 2000 + s.now * (6 + 9 * z), 2000.0) - 40 + 50 * drift(s.now * 0.2, 13000 + (uint32_t)i), y = b * 1100 + 60 * drift(s.now * 0.17, 14000 + (uint32_t)i);
            const float w = std::atan2(y - from.y, from.x - x), f = (w - kPi * 0.085f) / (kPi * 0.145f);       /* where in the light */
            const float in = f > 0 && f < 1 ? std::sin(kPi * f) : 0;
            if (in > 0.05f)
                m_dust.glow({x, y}, 2 + 3.4f * z, 2 + 3.4f * z, alpha(0xfffff0d0u, in * (0.35f + 0.5f * drift(s.now * 0.9, 15000 + (uint32_t)i)) * flicker));
        }
        m_dust.draw();
        gfx::pop_light();
        gfx::pop_opacity();
    }

    void seats(const See &s, float strength)
    {
        if (!m_seats.good() || m_seats.empty()) {
            m_seats.clear();
            for (int i = 0; i < kSeats; i++) {
                const float x = seat_x(i), w = 73, y = kSeatTop;
                Point q[26];
                int n = 0;
                for (int e = 0; e <= 20; e++) {
                    const float a = kPi * (1 - (float)e / 20), cx = std::cos(a), cy = std::max(0.f, std::sin(a));
                    q[n++] = {x + w * (cx < 0 ? -1.f : 1.f) * std::pow(std::fabs(cx), 0.42f), y + 46 - 46 * std::pow(cy, 0.62f)};
                }
                q[n++] = {x + w + 3, gfx::H + 30};
                q[n++] = {x - w - 3, gfx::H + 30};
                m_seats.shape(q, n, {x, y + 90}, 0xff3a0a16u, 0xff100306u);
                gfx::Inked rim[21];
                for (int e = 0; e <= 20; e++)
                    rim[e] = {q[e].x, q[e].y, 2.2f, alpha(0xffffb866u, 0.12f + 0.55f * std::sin(kPi * (float)e / 20))};
                m_seats.line(rim, 21);
                for (int b = 0; b < 3; b++) {       /* buttons in the back of it */
                    const Point at{x - 34 + 34 * (float)b, y + 62 + (b == 1 ? 9.f : 0.f)};
                    m_seats.glow(at, 9, 9, 0x70000000u);
                    m_seats.glow(at, 3, 3, 0xb0d08a40u);
                }
            }
            m_seats.glow({gfx::W / 2, gfx::H + 40}, 1500, 60, 0x60000000u);
        }
        m_seats.draw(0, 0, strength);
        /* one is the console's, with something to eat beside it */
        const float breath = 0.5f + 0.5f * (float)std::sin(s.now * 1.1);
        const jelly::View view = jelly::View::from({seat_x(5), kSeatTop + 5}, 1.55f, 0.10f, 0);
        gfx::push_opacity(strength);
        gfx::pop_plain();
        gfx::push_life();
        jelly::draw_console(view, jelly::Stand({0, 0, 0}, 1, 0.42f, 0.10f), {60, 80, 40}, 0.5f, 0.3f + 0.6f * breath, 1.6f);
        gfx::pop_life();
        gfx::push_plain();
        popcorn({seat_x(5) + 52, kSeatTop - 1}, s.now);
        gfx::pop_opacity();
    }

    void popcorn(Point at, double now)
    {
        gfx::Drawing &d = m_corn;
        d.clear();
        constexpr float h = 36, top = 17, foot = 12;
        for (int i = 0; i < 6; i++) {       /* a striped bucket */
            const float a = -1 + (float)i / 3, b = a + 1.f / 3;
            const Point q[4] = {{at.x + a * top, at.y - h}, {at.x + b * top, at.y - h}, {at.x + b * foot, at.y}, {at.x + a * foot, at.y}};
            d.shape(q, 4, {(q[0].x + q[2].x) / 2, at.y - h / 2}, i % 2 ? 0xffc8283au : 0xfffff0dcu, i % 2 ? 0xff7a1422u : 0xffc8ae90u);
        }
        for (int i = 0; i < 11; i++) {
            const float a = noise(i * 7.1f), b = noise(i * 3.7f);
            d.glow({at.x - top + 3 + (2 * top - 6) * a, at.y - h - 2 - 7 * b * (1 - std::fabs(2 * a - 1))}, 6, 5.5f, 0xfffff0b8u);
        }
        const double go = std::fmod(now, 7.0);     /* one jumps out */
        if (go < 0.9)
            d.glow({at.x + 22 * (float)go, at.y - h - 8 - 90 * (float)(go * (0.9 - go))}, 5, 5, 0xfffff0b8u);
        d.draw();
    }

    Brood m_brood;
    Sea m_sea;
    gfx::Drawing m_seats, m_dust, m_corn;
    bool m_known = false, m_there = false;
    Point m_eye;
};

} // namespace

std::unique_ptr<World> make_premiere() { return std::make_unique<PremiereWorld>(); }

} // namespace ui
