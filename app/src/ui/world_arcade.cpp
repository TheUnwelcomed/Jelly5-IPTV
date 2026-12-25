/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: a games arcade: a sun in stripes, mountains of wire, a grid that comes towards
 * the viewer, and the jellyfish in square dots. They are no sprites: each is one of the brood
 * (ui/brood.h), with its mind and its ropes in the water, only seen through a coarse screen. What
 * lies about is theirs to eat, and they get points for it.
 */
#include "ui/world.h"
#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/sign.h"
#include "ui/small_console.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace ui {
namespace {

using gfx::Point;
using jelly::clamp01;
using jelly::kPi;

constexpr float kHorizon = 664;

struct Dots {
    uint32_t line, fill, core, pale;
};
const Dots kDots[4] = {{0xffff45ecu, 0xff5b1178u, 0xffffb7f8u, 0xffffffffu}, {0xff3deaffu, 0xff0f3f80u, 0xffb8faffu, 0xffffffffu},
                       {0xffffd447u, 0xff7a3a10u, 0xfffff2b8u, 0xffffffffu}, {0xff5bff9du, 0xff0c5a48u, 0xffcfffe0u, 0xffffffffu}};

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}

class ArcadeWorld : public World {
public:
    void live(const See &s) override
    {
        static const int kMany[3] = {0, 7, friends::kMost}, kSmall[3] = {2, 4, 6};
        static const float kLively[3] = {0.25f, 0.7f, 1.f};
        const int life = std::max(0, std::min(2, s.life)), mood = std::max(0, std::min(2, s.mood));
        m_brood.set(s.window ? kSmall[life] : kMany[life], kLively[mood], !s.window);
        m_sea.look(s);
        if (!m_known) {
            m_known = true;
            m_seed ^= (uint32_t)(int64_t)(s.now * 1e6) | 1;
            m_sea.room = {40, 90, 1840, 920};
            m_sea.sights = {{{960, 470}, 220}, {{960, 1000}, 70}};
        }
        const Point eye{s.eye.x + s.eye.w / 2, s.eye.y + s.eye.h / 2};
        const bool there = s.eye.w > 0;
        if (there && m_there) {
            const Point by{eye.x - m_eye.x, eye.y - m_eye.y};
            const float far = std::hypot(by.x, by.y), k = std::min(1.f, 260 / std::max(1.f, far));
            if (far > 30)
                m_brood.rush(eye, {by.x * k, by.y * k}, 420, 0.5f);
        }
        m_there = there, m_eye = eye;
        /* something to eat, always some of it, one now and then worth more */
        const size_t want = life == 0 ? 0 : s.window ? 7 : 12;
        while (m_food.size() < want) {
            Food f;
            f.at = {120 + chance() * 1680, 180 + chance() * 780};
            f.from = s.now + 0.4 + (m_began ? 1 + 3 * chance() : 0);
            f.big = chance() < 0.13f;
            m_food.push_back(f);
        }
        m_began = true;
        /* (first what he has dropped in, then what lies about here) */
        const int his = (int)m_sea.food.size();
        for (const Food &f : m_food)
            m_sea.food.push_back(s.now > f.from ? f.at : Point{-9000, -9000});
        m_sea.lure = {960, 900};
        m_brood.live(m_sea, s.now, s.dt);
        for (const int i : m_brood.eaten()) {
            if (i < his) {
                s.food->erase(s.food->begin() + i);
                continue;
            }
            const Food &f = m_food[(size_t)(i - his)];
            const int points = f.big ? 100 : 10;
            m_score += points;
            m_pops.push_back({f.at, s.now, points});
            m_food.erase(m_food.begin() + (i - his));
        }
        m_high = std::max(std::max(m_high, s.best), m_score);
        while (!m_pops.empty() && s.now - m_pops.front().since > 1.1)
            m_pops.erase(m_pops.begin());
        m_grid = (float)std::fmod(m_grid + s.dt * 0.34f, 1.0);
        m_time = s.now;
    }

    void back(const See &s, float strength) override
    {
        const float k = 1 - 0.45f * s.calm;
        const auto dim = [&](uint32_t c) { return (c & 0xff000000u) | (blend(0xff000000u, c, k) & 0xffffffu); };
        /* the sky */
        const float y[5] = {0, 0.30f * kHorizon, 0.66f * kHorizon, 0.90f * kHorizon, kHorizon};
        const uint32_t c[5] = {0xff04010cu, 0xff0c0424u, 0xff2a0a4cu, 0xff64146cu, 0xffa02478u};
        gfx::Tinted p[10];
        uint16_t t[24];
        int n = 0;
        for (int i = 0; i < 5; i++) {
            p[2 * i] = {0, y[i], alpha(dim(c[i]), strength)}, p[2 * i + 1] = {gfx::W, y[i], alpha(dim(c[i]), strength)};
            if (i < 4)
                for (const int e : {2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 1, 2 * i + 3, 2 * i + 2})
                    t[n++] = (uint16_t)e;
        }
        gfx::surface(p, 10, t, n);
        gfx::fill_vgradient({0, kHorizon, gfx::W, gfx::H - kHorizon}, alpha(dim(0xff2c0a52u), strength), alpha(dim(0xff050112u), strength));
        if (!m_still.good() || m_still.empty() || m_dim != k)
            still(k);
        /* JELLY5_TIDES_V1: who goes by does so on a machine that could only draw lines, a few times a second */
        if (s.tide.passing.what != Tides::Passing::Nobody && !s.window) {
            const double beat = std::floor(s.now * 12) / 12;
            Tides::Passing p = s.tide.passing;
            p.deep *= 0.6f, p.go = std::floor(p.go * 300) / 300;
            const uint32_t c = kDots[p.what % 4].line;
            m_live.clear();
            draw_passing(m_live, p, {0, 60, gfx::W, 520}, 0xff0c0424u, 0xff0c0424u, beat, dim(c));
            gfx::push_light();
            m_live.draw(0, 0, strength * (0.42f + 0.10f * (float)std::sin(std::fmod(s.now * 40, 2.0 * (double)kPi))));
            gfx::pop_light();
        }
        if (s.tide.bolt > 0.01f) {
            gfx::push_light();
            gfx::fill_vgradient({0, 0, gfx::W, kHorizon}, alpha(0xffb060ffu, 0.30f * s.tide.bolt * strength * k), alpha(0xffff40c0u, 0.16f * s.tide.bolt * strength * k));
            gfx::pop_light();
        }
        /* stars that go on and off by turns, as they did when there was memory for so many */
        m_live.clear();
        for (int i = 0; i < 110; i++) {
            const float a = noise(i * 1.7f), b = noise(i * 3.3f), z = noise(i * 5.9f), on = std::fmod((float)std::fmod(s.now, 1000.0) * (0.2f + 0.5f * z) + a * 9, 1.f);
            const float r = z > 0.85f ? 2.6f : 1.7f, x = std::floor(a * 480) * 4, yy = std::floor(b * b * 150) * 4 + 4;
            dot(m_live, x, yy, r, alpha(z > 0.6f ? 0xffb8d8ffu : 0xffd8b8ffu, (on < 0.12f ? 0.2f : 0.75f) * (0.4f + 0.6f * z) * k));
        }
        m_live.draw(0, 0, strength);
        gfx::push_light();
        gfx::glow({960, 470}, 560, 430, alpha(0xffff3d9cu, 0.26f * k * strength));
        gfx::pop_light();
        m_still.draw(0, 0, strength);
        floor(k, strength);
        console(s, k * strength);
        m_brood_far(s, k * strength);
    }

    void near(const See &s, float strength) override
    {
        m_live.clear();
        m_light.clear();
        /* what there is to eat */
        for (const Food &f : m_food) {
            const float on = clamp01((float)(s.now - f.from) * 5), blink = f.big && std::fmod(s.now, 0.5) > 0.32 ? 0.25f : 1.f;
            if (on <= 0)
                continue;
            const float r = f.big ? 9.f : 4.5f;
            const uint32_t c = f.big ? 0xffff5b5bu : 0xffffe14du;
            dot(m_live, f.at.x, f.at.y, r * on, alpha(c, blink));
            if (f.big)
                dot(m_live, f.at.x, f.at.y - 12, 3, alpha(0xff5bff9du, blink));
            m_light.glow(f.at, 4 * r, 4 * r, alpha(c, 0.35f * on * blink));
        }
        for (const Brood::One &o : m_brood.all())
            if (o.z > 0.5f && o.z < 1.0f)
                sprite(o, 1);
        flush(strength);
        m_pop_signs.resize(m_pops.size());
        for (size_t i = 0; i < m_pops.size(); i++) {
            const float at = (float)(s.now - m_pops[i].since) / 1.1f;
            char text[8];
            std::snprintf(text, sizeof text, "%d", m_pops[i].points);
            m_pop_signs[i].says(text);
            const Sign::Look look{Sign::Pixels, 0xffffe14du, 0xfffffbdcu, 0, 1, false};
            m_pop_signs[i].draw(m_pops[i].at.x - m_pop_signs[i].width(20) / 2, m_pops[i].at.y - 34 - 42 * at, 20, look, s.now, 9, 0, strength * clamp01(3 - 3 * at));
        }
        score(s, strength);
    }

    void glass(const See &, float strength) override
    {
        m_live.clear();
        m_light.clear();
        for (const Brood::One &o : m_brood.all())
            if (o.z >= 1.0f)
                sprite(o, 1);
        flush(strength);
    }
    const Brood *brood() const override { return &m_brood; }

private:
    struct Food {
        Point at;
        double from = 0;
        bool big = false;
    };
    struct Pop {
        Point at;
        double since;
        int points;
    };

    float chance()
    {
        m_seed ^= m_seed << 13;
        m_seed ^= m_seed >> 17;
        m_seed ^= m_seed << 5;
        return (float)(m_seed >> 8) / 16777216.f;
    }

    static void dot(gfx::Drawing &d, float x, float y, float r, uint32_t c)
    {
        const gfx::Tinted p[4] = {{x - r, y - r, c}, {x + r, y - r, c}, {x + r, y + r, c}, {x - r, y + r, c}};
        static const uint16_t t[6] = {0, 1, 2, 0, 2, 3};
        d.surface(p, 4, t, 6);
    }

    void flush(float strength)
    {
        m_live.draw(0, 0, strength);
        gfx::push_light();
        m_light.draw(0, 0, strength);
        gfx::pop_light();
    }

    void m_brood_far(const See &, float strength)
    {
        m_live.clear();
        m_light.clear();
        for (const Brood::One &o : m_brood.all())
            if (o.z <= 0.5f)
                sprite(o, 0.85f);
        flush(strength);
    }

    /* One of them on a screen of large dots: which of them its bell covers, and its ropes. */
    void sprite(const Brood::One &o, float strength)
    {
        const float S = o.s(), a = o.seen * strength * (0.45f + 0.55f * clamp01(o.z)) * (1 - 0.35f * o.asleep);
        if (a < 0.03f)
            return;
        const float px = std::max(3.f, std::round(S / 13));     /* so many dots across */
        const Kind &kind = kind_of(o.kind);
        Dots ink = kDots[o.own % 4];
        if (kind.rarity >= Kind::Uncommon) {        /* (those that are rare have their own) */
            const Coat coat = own_coat(o.kind, o.own);
            ink = {coat.line, blend(coat.rim, 0xff000000u, 0.35f), coat.inner, 0xffffffffu};
        }
        const float q = std::max(0.f, o.closed()), wide = 0.5f * (1 - 0.20f * q), high = (kind.dome > 1.2f ? 0.64f : 0.46f) * (1 + 0.20f * q);
        /* it leans in steps of an eighth of a quarter: a turn of less was not drawn in those days */
        const float turn = std::round(o.leaning() / (kPi / 16)) * (kPi / 16), cs = std::cos(turn), sn = std::sin(turn);
        const Point mid{std::round(o.at.x / px) * px, std::round(o.at.y / px) * px};
        constexpr int R = 13;
        uint8_t cell[2 * R + 1][2 * R + 1] = {};
        for (int j = -R; j <= R; j++)
            for (int i = -R; i <= R; i++) {
                const float dx = (float)i * px / S, dy = (float)j * px / S, x = dx * cs + dy * sn, y = dx * sn - dy * cs;     /* its own: right, up */
                const float t = clamp01((y + 0.06f) / (high + 0.06f)), w = wide * std::pow(std::max(0.f, 1 - std::pow(t, 2.3f)), 0.55f) * 1.04f;
                if (y < -0.07f || y > high || std::fabs(x) > w)
                    continue;
                cell[j + R][i + R] = 1;
                if (y > 0.18f * high && y < 0.62f * high && std::fabs(x) < 0.20f)
                    cell[j + R][i + R] = 3;
                if (y > 0.55f * high && y < 0.80f * high && x < -0.10f && x > -0.30f)
                    cell[j + R][i + R] = 4;
            }
        const auto in = [&](int j, int i) { return j >= 0 && i >= 0 && j <= 2 * R && i <= 2 * R && cell[j][i]; };
        for (int j = 0; j <= 2 * R; j++)
            for (int i = 0; i <= 2 * R; i++) {
                if (!cell[j][i])
                    continue;
                const bool edge = !in(j - 1, i) || !in(j + 1, i) || !in(j, i - 1) || !in(j, i + 1);
                const uint32_t c = edge ? ink.line : cell[j][i] == 3 ? blend(ink.fill, ink.core, 0.55f + 0.45f * std::max(q, o.flash)) : cell[j][i] == 4 ? ink.pale : ink.fill;
                dot(m_live, mid.x + (float)(i - R) * px, mid.y + (float)(j - R) * px, 0.46f * px, alpha(c, a * (cell[j][i] == 1 && !edge ? 0.85f : 1.f)));
            }
        /* the ropes, each dot once */
        for (int k = 0; k < o.ropes(); k++) {
            int lx = 1 << 30, ly = 0, n = 0;
            for (int j = 0; j + 1 < Medusa::kKnots; j++) {
                const Point u = o.knot(k, j), v = o.knot(k, j + 1);
                const int steps = std::max(1, (int)std::ceil(std::hypot(v.x - u.x, v.y - u.y) / (0.7f * px)));
                for (int e = 0; e < steps; e++) {
                    const float t = (float)e / (float)steps;
                    const int x = (int)std::lround((u.x + (v.x - u.x) * t) / px), y = (int)std::lround((u.y + (v.y - u.y) * t) / px);
                    if (x == lx && y == ly)
                        continue;
                    lx = x, ly = y, n++;
                    if (n < 2)
                        continue;
                    /* now and then a light goes down one of them */
                    const float go = (float)std::fmod(m_time * (0.5 + 0.09 * (k % 3)) + 0.37 * k + 0.13 * (o.own % 7), 3.0);
                    const bool lit = std::fabs(go * (Medusa::kKnots - 1) - ((float)j + t)) < 0.35f;
                    dot(m_live, (float)x * px, (float)y * px, 0.42f * px, alpha(lit ? ink.pale : k % 3 == 1 ? ink.core : ink.line, a * (lit ? 1.f : n % 2 ? 0.9f : 0.55f)));
                }
            }
        }
        m_light.glow({mid.x, mid.y - 0.25f * S}, 1.2f * S, 1.1f * S, alpha(ink.line, (0.20f + 0.25f * o.flash) * a));
    }

    /* The sun and the mountains: made once. */
    void still(float k)
    {
        gfx::Drawing &d = m_still;
        d.clear();
        m_dim = k;
        const auto dim = [&](uint32_t c) { return (c & 0xff000000u) | (blend(0xff000000u, c, k) & 0xffffffu); };
        constexpr float r = 236, x0 = 960, y0 = 520;
        const auto colour = [&](float y) { const float t = (y - (y0 - r)) / (2 * r); return dim(t < 0.5f ? blend(0xffffe45cu, 0xffff8a3cu, t * 2) : blend(0xffff8a3cu, 0xffff2f92u, t * 2 - 1)); };
        const auto half = [&](float y) { return std::sqrt(std::max(0.f, r * r - (y - y0) * (y - y0))); };
        for (float y = y0 - r; y < kHorizon;) {     /* strips of it, with more and more missing between them */
            const float t = (y - (y0 - r)) / (2 * r), gap = t < 0.36f ? 0 : 3 + 20 * (t - 0.36f), bar = t < 0.36f ? 0.36f * 2 * r : 24 - 8 * t;
            const float y1 = std::min(kHorizon, y + bar);
            gfx::Tinted p[26];
            uint16_t q[72];
            int m = 0;
            constexpr int rows = 12;             /* closer together at the top, where it is most round */
            for (int i = 0; i <= rows; i++) {
                const float f = (float)i / rows, v = y + (y1 - y) * (y < y0 - r + 1 ? f * f : f), w = half(v);
                p[2 * i] = {x0 - w, v, colour(v)}, p[2 * i + 1] = {x0 + w, v, colour(v)};
                if (i < rows)
                    for (const int e : {2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 1, 2 * i + 3, 2 * i + 2})
                        q[m++] = (uint16_t)e;
            }
            d.surface(p, 2 * rows + 2, q, m);
            y = y1 + gap;
        }
        for (int range = 0; range < 2; range++) {    /* mountains of wire, on both sides */
            for (const float side : {-1.f, 1.f}) {
                Point top[15];
                const int n = 15;
                for (int i = 0; i < n; i++) {
                    const float f = (float)i / (n - 1), x = side < 0 ? -20 + f * 800 : 1940 - f * 800;
                    const float rise = (range ? 78.f : 150.f) * (1 - std::pow(f, 1.4f)) * (0.35f + 0.65f * noise((float)i * 2.1f + (range ? 7.f : 1.f) + (side > 0 ? 31.f : 0.f)));
                    top[i] = {x, kHorizon - (i == n - 1 ? 0 : rise)};
                }
                if (side > 0)
                    std::reverse(top, top + n);
                d.below(top, n, kHorizon, dim(range ? 0xff1a0838u : 0xff12062au), dim(range ? 0xff260c4cu : 0xff1c0a3cu));
                gfx::Inked p[15];
                const uint32_t c = alpha(dim(range ? 0xffff4de0u : 0xff8a4dffu), 0.9f);
                for (int i = 0; i < n; i++)
                    p[i] = {top[i].x, top[i].y, range ? 2.2f : 1.6f, c};
                d.line(p, n);
                for (int i = 0; i + 1 < n; i++) {
                    const gfx::Inked w[3] = {{top[i].x, top[i].y, 1.1f, alpha(c, 0.7f)}, {(top[i].x + top[i + 1].x) / 2, (std::max(top[i].y, top[i + 1].y) + kHorizon) / 2, 1.1f, alpha(c, 0.4f)}, {top[i + 1].x, kHorizon, 1.1f, alpha(c, 0.2f)}};
                    d.line(w, 3);
                }
            }
        }
    }

    /* The grid comes on and on. */
    void floor(float k, float strength)
    {
        m_live.clear();
        const float foot = gfx::H - kHorizon;
        for (int i = 0; i < 15; i++) {
            const float z = 0.42f * std::pow(1.33f, (float)i + m_grid) / std::pow(1.33f, 11.f), y = kHorizon + foot * z;
            if (y > gfx::H + 4)
                continue;
            const float a = clamp01(z * 5) * 0.85f, w = 1 + 3.2f * z;
            const gfx::Inked p[2] = {{0, y, w, alpha(0xff33e3ffu, a)}, {gfx::W, y, w, alpha(0xff33e3ffu, a)}};
            m_live.line(p, 2);
        }
        for (int i = -16; i <= 16; i++) {
            const float x = 960 + (float)i * 34, x1 = 960 + (float)i * 330;
            const gfx::Inked p[4] = {{x, kHorizon + 1, 0.9f, alpha(0xffb44dffu, 0.10f)}, {x + (x1 - x) * 0.12f, kHorizon + foot * 0.12f, 1.2f, alpha(0xffc84dffu, 0.6f)}, {x + (x1 - x) * 0.5f, kHorizon + foot * 0.5f, 2.2f, alpha(0xffff4de0u, 0.8f)}, {x1, gfx::H, 3.6f, alpha(0xffff4de0u, 0.85f)}};
            m_live.line(p, 4);
        }
        m_live.draw(0, 0, strength * k);
        gfx::push_light();
        gfx::fill_vgradient({0, kHorizon - 3, gfx::W, 5}, alpha(0xffff9ae8u, 0.8f * strength * k), alpha(0xffff9ae8u, 0.4f * strength * k));
        gfx::glow({960, kHorizon}, 1200, 70, alpha(0xffff4dc8u, 0.35f * strength * k));
        gfx::pop_light();
    }

    /* Whose arcade it is: it stands where the grid begins, and its light counts the seconds. */
    void console(const See &s, float strength)
    {
        const jelly::View view = jelly::View::from({960, 1046}, 1.7f, 0.18f, 0);
        const float breath = 0.5f + 0.5f * (float)std::sin(s.now * 2.4);
        gfx::push_opacity(strength);
        gfx::pop_plain();
        gfx::push_life();
        jelly::draw_console(view, jelly::Stand({0, 0, 0}, 1, -0.5f, 0.13f), {-60, 40, 60}, 0.6f, 0.45f + 0.55f * breath, 1.7f);
        gfx::pop_life();
        gfx::push_plain();
        if (s.lured)
            draw_cartridge(view, jelly::Stand({0, 0, 0}, 1, -0.5f, 0.13f), s.now, 1.7f, 1);
        gfx::pop_opacity();
    }

    void score(const See &s, float strength)
    {
        if (s.life == 0)
            return;
        char text[16];
        std::snprintf(text, sizeof text, "%06d", m_score % 1000000);
        m_now_sign.says(text);
        std::snprintf(text, sizeof text, "HI %06d", m_high % 1000000);
        m_high_sign.says(text);
        const Sign::Look a{Sign::Pixels, 0xff35e8ffu, 0xffe8fdffu, 0, 1, false}, b{Sign::Pixels, 0xffff3df0u, 0xffffe0fcu, 0, 1, false};
        const float high = s.window ? 34.f : 15.f;
        m_now_sign.draw(120, gfx::H - 26 - high, high, a, s.now, 9, 0, strength * 0.9f);
        m_high_sign.draw(gfx::W - 120 - m_high_sign.width(high), gfx::H - 26 - high, high, b, s.now, 9, 0, strength * 0.9f);
    }

    Brood m_brood;
    Sea m_sea;
    std::vector<Food> m_food;
    std::vector<Pop> m_pops;
    std::vector<Sign> m_pop_signs;
    Sign m_now_sign, m_high_sign;
    gfx::Drawing m_still, m_live, m_light;
    float m_dim = -1, m_grid = 0;
    double m_time = 0;
    int m_score = 0, m_high = 4000;
    uint32_t m_seed = 1983;
    bool m_known = false, m_there = false, m_began = false;
    Point m_eye;
};

} // namespace

std::unique_ptr<World> make_arcade() { return std::make_unique<ArcadeWorld>(); }

} // namespace ui
