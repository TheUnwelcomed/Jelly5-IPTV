/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1, JELLY5_CINEMA_V1: the cinema of Atlantis. It went down with the city, in a day and
 * a night, and what they made there does not grow old: the gold is as it was, the lamps burn, and the
 * curtain is drawn for every film. Zeus and Poseidon still stand on each side of it. It belongs to the
 * jellyfish now. They sit in the shells in front and on the stone behind, and watch.
 *
 * The place is a picture in layers of light (ui/cinema.h). Here is what the light does: the screen
 * throws the colours of the title the viewer is on over all of it, the lamps burn and are turned down
 * while a film runs, what grows there breathes and lights up as somebody swims by, the net of light
 * from the surface wanders over the marble, and when there is a storm up there it is Zeus who throws
 * the lightning.
 */
#include "ui/world.h"
#include "gfx/art.h"
#include "ui/anim.h"
#include "ui/attic.h"
#include "ui/brood.h"
#include "ui/cinema.h"
#include "ui/hermit.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/small_console.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ui {
namespace {

using gfx::Inked;
using gfx::Placed;
using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

const Brood::Ink kInks[6] = {
    {0xffffb84au, 0xff2a1404u, 0xffffe09au, 0xfffff6e0u, 1.10f}, {0xff27d9ffu, 0xff02121eu, 0xff8df0ffu, 0xffe6fdffu, 1.10f},
    {0xffff5fa8u, 0xff20040fu, 0xffffb0d4u, 0xffffecf5u, 1.05f}, {0xff2bf0b4u, 0xff021812u, 0xff9dffe0u, 0xffe8fff6u, 1.10f},
    {0xffb06bffu, 0xff100522u, 0xffdcb8ffu, 0xfff6ecffu, 1.10f}, {0xffff7a3cu, 0xff2a0c02u, 0xffffc090u, 0xfffff0e4u, 1.05f}};

/* Where things are, on the picture (assets/cinema/source/atlantis.cpp tells). */
constexpr Point kShell[7] = {{145.7f, 920.2f}, {367.9f, 948.7f}, {646.9f, 968.4f}, {960.0f, 975.5f}, {1273.1f, 968.4f}, {1552.1f, 948.7f}, {1774.3f, 920.2f}};
constexpr Point kBolt[2] = {{1528.4f, 185.5f}, {1735.9f, 60.2f}};
constexpr Point kTips[6] = {{373.3f, 36.1f}, {310.6f, 6.0f}, {245.2f, 21.9f}, {408.2f, 600.1f}, {436.1f, 571.7f}, {468.5f, 574.1f}};
constexpr Point kFrame[2][2] = {{{213.2f, 587.8f}, {300.0f, 722.1f}}, {{1617.0f, 587.8f}, {1710.1f, 722.1f}}};
constexpr Point kConsole{1118, 1010};
constexpr float kLedge = 1069;

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}
uint32_t grey(float v)
{
    const uint32_t c = (uint32_t)(255 * clamp01(v) + 0.5f);
    return 0xff000000u | c << 16 | c << 8 | c;
}
uint32_t times(uint32_t c, float k)
{
    k = std::max(0.f, k);
    const auto part = [&](int s) { return (uint32_t)std::min(255.f, (float)((c >> s) & 255) * k + 0.5f) << s; };
    return 0xff000000u | part(16) | part(8) | part(0);
}

/* The net of light that the surface throws on everything: 0..1, 0.25 on the whole. */
float net_at(float x, float y, double now)
{
    const float t = (float)std::fmod(now * 0.42, 2000 * (double)kPi);
    const float a = std::sin(x * 0.0105f + 1.9f * std::sin(y * 0.0082f + t) + 0.7f * t), b = std::sin(y * 0.0140f - 1.6f * std::sin(x * 0.0071f - 0.8f * t) + 0.5f * t);
    const float v = 1 - std::min(1.f, 0.9f * std::fabs(a + b));
    return v * v * v;
}

/* A layer of the picture (or of its front row), each place of it in the light it has just now. */
template <typename Light> void lay(const gfx::Texture *t, float top, int nx, int ny, float dy, Light light)
{
    static Placed p[2048];
    static uint16_t tri[6 * 2048];
    int m = 0;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            const float u = (float)i / (float)nx, v = (float)j / (float)ny, x = gfx::W * u, y = top + (gfx::H - top) * v;
            p[j * (nx + 1) + i] = {x, y + dy, u, v, light(x, y)};
            if (i < nx && j < ny) {
                const int o = j * (nx + 1) + i, n = nx + 1;
                for (const int e : {o, o + 1, o + n, o + 1, o + n + 1, o + n})
                    tri[m++] = (uint16_t)e;
            }
        }
    gfx::picture(t, p, (nx + 1) * (ny + 1), tri, m);
}

class PremiereWorld : public World {
public:
    PremiereWorld() : m_place(Cinema::the()) {}

    void live(const See &s) override
    {
        static const int kMany[3] = {0, 7, friends::kMost}, kSmall[3] = {2, 4, 7};
        static const float kLively[3] = {0.1f, 0.45f, 0.9f};
        const int life = std::max(0, std::min(2, s.life)), mood = std::max(0, std::min(2, s.mood));
        m_place->tick();
        m_up = m_place->there() ? std::min(1.f, m_up + s.dt / 0.6f) : 0;
        m_film.live(s);
        m_brood.set(s.window ? kSmall[life] : kMany[life], kLively[mood], !s.window);
        m_sea.look(s);
        if (!m_known) {
            m_known = true;
            m_sea.room = {40, 80, 1840, 930};
            for (int i = 0; i < 7; i++)
                if (i != 3)
                    m_sea.seats.push_back({{kShell[i].x, kShell[i].y - 16}, 46});
            for (const Point &p : {Point{150, 625}, Point{262, 690}, Point{390, 742}, Point{1790, 668}, Point{1846, 756}, Point{1500, 742}, Point{640, 808}})
                m_sea.seats.push_back({p, 30});         /* the stone behind, his head, and a column that lies there */
            m_sea.sights = {{{960, 510}, 300}, {{960, 520}, 200}, {{330, 330}, 90}, {{1640, 330}, 90}, {{960, 930}, 90}};
            m_motes.resize(s.window ? 90 : 240);
            for (size_t i = 0; i < m_motes.size(); i++)
                m_motes[i] = {{noise((float)i * 1.3f) * 2000, noise((float)i * 2.9f) * 1140}, noise((float)i * 4.7f)};
        }
        const Point eye{s.eye.x + s.eye.w / 2, s.eye.y + s.eye.h / 2};
        const bool there = s.eye.w > 0;
        if (there && m_there) {
            const Point by{eye.x - m_eye.x, eye.y - m_eye.y};
            const float far = std::hypot(by.x, by.y), k = std::min(1.f, 260 / std::max(1.f, far));
            if (far > 30)
                m_brood.rush(eye, {by.x * k, by.y * k}, 380, 0.4f);
        }
        m_there = there, m_eye = eye;
        m_sea.lamp = {960, 520}, m_sea.lamp_on = 0.7f;
        m_sea.lure = {kConsole.x, kConsole.y - 90};
        m_brood.live(m_sea, s.now, s.dt);
        if (s.food)
            for (const int i : m_brood.eaten())
                s.food->erase(s.food->begin() + i);
        if (s.life > 0)
            m_crab.live([](float) { return kLedge; }, 70, 1850, kConsole.x, m_brood, s.now, s.dt);
        /* the bolt has another way each time it is thrown, and crackles in his hand in between */
        if (s.tide.bolt > m_bolt + 0.2f || s.now > m_crackle_at) {
            m_crackle = s.now, m_crackle_at = s.now + 3 + 5 * noise((float)std::fmod(s.now, 977.0));
            m_way++;
        }
        m_bolt = s.tide.bolt;
    }

    void back(const See &s, float strength) override
    {
        const float k = 1 - 0.42f * s.calm;
        gfx::push_opacity(strength);
        gfx::fill({0, 0, gfx::W, gfx::H}, 0xff010206u);
        if (s.tide.passing.what != Tides::Passing::Nobody && !s.window) {      /* (behind the city: its lights are before it) */
            m_far.clear();
            Tides::Passing p = s.tide.passing;
            p.deep *= 0.5f;
            draw_passing(m_far, p, {0, -70, gfx::W, 520}, times(0xff04141eu, k), times(0xff0e3a50u, k), s.now);
            m_far.draw();
        }
        if (m_up > 0) {
            m_film.draw(s);
            if (k < 1)
                gfx::fill({620, 318, 680, 384}, alpha(0xff000000u, 1 - k));
            bills(s, k);
            gfx::push_opacity(m_up);
            gfx::push_light();
            lights(s, k, [&](Cinema::Layer l) { return m_place->whole(l); }, 0, 0);
            gfx::pop_light();
            gfx::pop_opacity();
            sparks(s, k);
        }
        plankton(s, k);
        gfx::pop_opacity();
        m_brood.draw(kInks, 6, Brood::Far, strength * (0.60f + 0.40f * k), 0, std::max(0.45f, s.own));
    }

    void near(const See &s, float strength) override
    {
        m_brood.draw(kInks, 6, Brood::Near, strength, 0, std::max(0.45f, s.own));
        if (m_up <= 0)
            return;
        /* the front row: it stands before those who sit in it */
        const float k = 1 - 0.25f * s.calm, dy = s.pictured ? 78.f : 0.f, top = m_place->row_top();
        gfx::push_opacity(strength * m_up);
        lay(m_place->behind_row(), top, 24, 3, dy, [&](float, float) { return 0xffffffffu; });
        gfx::push_light();
        lights(s, k, [&](Cinema::Layer l) { return m_place->row(l); }, top, dy);
        gfx::pop_light();
        gfx::pop_opacity();
        console(s, strength * m_up, dy);
        if (s.life > 0)
            m_crab.draw([](float) { return kLedge; }, Hermit::Vase, 1.35f, s.now, strength * m_up * (0.65f + 0.35f * k));
    }
    void glass(const See &s, float strength) override { m_brood.draw(kInks, 6, Brood::AtGlass, strength * 0.9f, 0, std::max(0.45f, s.own)); }
    const Brood *brood() const override { return &m_brood; }

private:
    /* All of its light. */
    template <typename Of> void lights(const See &s, float k, Of of, float top, float dy)
    {
        const bool row = top > 0;
        const int nx = 28, ny = row ? 4 : 16;
        const float day = s.day_gone < 0 || s.day_gone > 1 ? 0.f : smoothstep(clamp01(6 * std::min(s.day_gone, 1 - s.day_gone))), storm = s.tide.storm, bolt = s.tide.bolt, house = m_film.house();
        const float own = 0.88f + 0.22f * day - 0.20f * storm;
        lay(of(Cinema::Day), top, 8, row ? 2 : 5, dy, [&](float, float) { return blend(grey(own * k), times(0xffffe8d4u, own * k), 0.5f * std::max(0.f, s.tide.warm)); });
        /* the lamps burn; before a film they are turned down */
        const float on = (0.66f + 0.34f * house) * k;
        lay(of(Cinema::Lamps), top, nx, ny, dy, [&](float x, float y) {
            const uint32_t own = 9300 + (uint32_t)(x / 240) + 9 * (uint32_t)(y / 270);
            const float burns = 0.90f + (0.09f + 0.07f * storm) * drift(s.now * 2.6 + x * 0.003, own) + 0.05f * drift(s.now * 6.1, own + 100);
            return grey(on * burns);
        });
        /* what grows there: it breathes, and lights up as somebody goes by */
        const float alive = (0.62f + 0.16f * s.tide.grown + 0.22f * s.tide.bloom) * (0.35f + 0.65f * k);
        lay(of(Cinema::Glows), top, nx, ny, dy, [&](float x, float y) {
            float by = 0;
            for (const Brood::One &o : m_brood.all()) {
                const float dx = (o.at.x - x) / 230, dz = (o.at.y - y) / 230, l = dx * dx + dz * dz;
                if (l < 1)
                    by += (1 - l) * (1 - l) * o.seen;
            }
            return grey(alive * (0.86f + 0.24f * drift(s.now * 0.42 + x * 0.002 - y * 0.0013, 9400 + (uint32_t)(x / 320))) + 0.42f * std::min(1.2f, by) * k);
        });
        /* the film, on all of it */
        for (const float more : {1.f, 0.55f})       /* (it is brighter than a picture can be) */
            lay(of(Cinema::Screen), top, 14, row ? 2 : 6, dy, [&](float x, float) { return times(m_film.light(x / gfx::W), more * k); });
        /* the light from above, in a net that wanders; and when it is lightning, all of it */
        const float calm = (0.20f + 0.34f * day) * (1 - 0.6f * storm);
        lay(of(Cinema::Sun), top, 54, row ? 6 : 30, dy, [&](float x, float y) { return blend(grey((calm * (0.35f + 1.6f * net_at(x, y, s.now)) + 0.95f * bolt) * k), 0xffffffffu, 0.f); });
    }

    /* The bolt in his hand, the tips of the tridents, the pearls round the screen, and the fire on top. */
    void sparks(const See &s, float k)
    {
        gfx::Drawing &d = m_sparks;
        d.clear();
        const float bolt = s.tide.bolt, age = (float)(s.now - m_crackle), crackle = std::max(bolt, 0.55f * std::exp(-7 * age) * (0.5f + 0.5f * std::sin(age * 90)));
        const Point mid{(kBolt[0].x + kBolt[1].x) / 2, (kBolt[0].y + kBolt[1].y) / 2};
        const float breath = 0.5f + 0.5f * (float)std::sin(std::fmod(s.now * 1.3, 2.0 * kPi));
        d.glow(mid, 190, 120, alpha(0xff58c8ffu, (0.16f + 0.06f * breath + 0.55f * crackle) * k));
        if (bolt > 0.03f)
            d.glow(mid, 900, 620, alpha(0xffb8e4ffu, 0.30f * bolt * k));
        if (crackle > 0.02f)
            for (int i = 0; i < (bolt > 0.1f ? 5 : 2); i++) {
                Inked p[15];
                const float own = (float)(m_way * 7 + i) + std::floor(age * 18) * 0.37f;
                const Point a = kBolt[i & 1], b = i < 2 ? kBolt[(i + 1) & 1] : Point{a.x + (i % 2 ? 420.f : -460.f) * (0.5f + noise(own)), a.y - 60 + 380 * noise(own + 3)};
                for (int j = 0; j < 15; j++) {
                    const float t = (float)j / 14, wild = (i < 2 ? 26.f : 60.f) * std::sin(kPi * std::min(1.f, 1.2f * t));
                    p[j] = {a.x + (b.x - a.x) * t + wild * (noise(own * 3.1f + (float)j) - 0.5f), a.y + (b.y - a.y) * t + 2 * wild * (noise(own * 5.3f + (float)j) - 0.5f), 3.4f * (1.1f - 0.8f * t * (i < 2 ? 0.f : 1.f)), alpha(0xffe8f8ffu, crackle * k)};
                }
                d.line(p, 15);
                for (Inked &q : p)
                    q.width = 26, q.color = alpha(0xff50b8ffu, 0.40f * crackle * k);
                d.line(p, 15, false, true);
            }
        for (int i = 0; i < 6; i++)
            d.glow(kTips[i], 34, 40, alpha(0xff3cc8ffu, (0.30f + 0.20f * drift(s.now * 0.8 + 0.7 * (i % 3), 9500) + 0.35f * s.tide.bloom + 0.3f * std::fabs(s.tide.current)) * k));
        /* a light runs along the pearls, twice as fast before the film */
        const float run = (float)std::fmod(s.now * (0.35 + 0.5 * m_film.house()), 1.0);
        const auto pearl = [&](Point at, int i) {
            const float w = 0.5f + 0.5f * std::cos(2 * kPi * (run - (float)i / 7)), on = std::pow(w, 5.f);
            d.glow(at, 15, 15, alpha(0xffffc870u, (0.10f + 0.62f * on) * k));
        };
        int n = 0;
        for (int i = 0; i < 28; i++)
            pearl({609.6f + 25.95f * (float)i, 304.7f}, n++);
        for (int i = 14; i > 0; i--)
            pearl({1315.1f - 0.33f * (float)i, 714.3f - 27.4f * (float)i}, n++);
        for (int i = 27; i >= 0; i--)
            pearl({604.8f + 26.31f * (float)i, 714.3f}, n++);
        for (int i = 1; i < 15; i++)
            pearl({604.9f + 0.33f * (float)i, 714.3f - 27.4f * (float)i}, n++);
        /* whose it was, over it all: one sign after the other */
        for (int i = 0; i < 4; i++) {
            const float at = (float)std::fmod(s.now * 0.16, 1.0) * 6 - (float)i;
            d.glow({868 + 62 * (float)i, 193}, 50, 40, alpha(0xffff8c30u, (0.16f + 0.05f * drift(s.now * 3, 9520 + (uint32_t)i) + 0.24f * std::exp(-2.5f * at * at)) * k));
        }
        for (int i = 0; i < 9; i++) {           /* and the fire on its top */
            const float t = (float)std::fmod(s.now * 0.9 + (double)noise((float)i * 3.3f), 1.0);
            d.glow({960 + 16 * drift(s.now * 1.4 + i, 9530) * (0.4f + t), 6 - 46 * t}, 24 * (1 - 0.6f * t), 30 * (1 - 0.5f * t), alpha(blend(0xffffd070u, 0xffff5a20u, t), 0.34f * (1 - t) * k));
        }
        gfx::push_light();
        d.draw();
        gfx::pop_light();
    }

    /* The two frames outside: what the viewer was on lately. Before that, two the house has painted itself. */
    void bills(const See &s, float k)
    {
        const size_t many = s.bills ? s.bills->size() : 0;
        for (int side = 0; side < 2; side++) {
            const Point a = kFrame[side][0], b = kFrame[side][1];
            const gfx::Rect r{a.x + 4, a.y + 3, b.x - a.x - 8, b.y - a.y - 6};
            gfx::fill(r, 0xff0d0a0du);
            gfx::push_scissor(r);
            gfx::Drawing &d = m_bill[side];
            d.clear();
            const Point m{r.x + r.w / 2, r.y + r.h / 2};
            if (side)
                attic::ship(d, {{m.x, m.y + 10}, 62, -1, 0.05f * std::sin((float)std::fmod(s.now * 0.9, 2.0 * kPi))}, s.now, {});
            else
                attic::medusa(d, {{m.x, m.y - 12}, 24}, s.now, {});
            attic::key(d, {r.x, r.y + r.h - 3}, {r.x + r.w, r.y + r.h - 3}, 9, 0xffe8702cu), attic::key(d, {r.x, r.y + 12}, {r.x + r.w, r.y + 12}, 9, 0xffe8702cu);
            d.draw(0, 0, 0.85f * k);
            if (many > (size_t)side) {          /* (each of them for a while) */
                const double turn = s.now / 34 + 0.5 * side;
                const size_t at = ((size_t)turn * 2 + (size_t)side) % std::max<size_t>(1, many - (many % 2 && many > 1 ? 1 : 0));
                const World::Title &t = (*s.bills)[at];
                if (const gfx::Texture *p = t.poster.empty() ? nullptr : art::get(t.poster, 480, 720)) {
                    const float in = smoothstep(clamp01((float)(turn - std::floor(turn)) * 20)) * smoothstep(clamp01((float)(1 - turn + std::floor(turn)) * 20));
                    const uint32_t c = alpha(times(0xffffeedcu, (0.80f + 0.05f * drift(s.now * 2, 9540 + (uint32_t)side)) * k), in);
                    const Placed q[4] = {{r.x, r.y, 0, 0, c}, {r.x + r.w, r.y, 1, 0, c}, {r.x + r.w, r.y + r.h, 1, 1, times(c, 0.8f) & (0x00ffffffu | (c & 0xff000000u))}, {r.x, r.y + r.h, 0, 1, times(c, 0.8f) & (0x00ffffffu | (c & 0xff000000u))}};
                    static const uint16_t tri[6] = {0, 1, 2, 0, 2, 3};
                    gfx::picture(p, q, 4, tri, 6);
                }
            }
            gfx::pop_scissor();
        }
    }

    /* What drifts in the water: it has the colour of the light it is in. */
    void plankton(const See &s, float k)
    {
        m_dust.clear();
        for (size_t i = 0; i < m_motes.size(); i++) {
            const Mote &m = m_motes[i];
            const uint32_t own = 12000 + 2 * (uint32_t)i;
            const float x = (float)std::fmod(m.at.x + s.now * (3 + 6 * m.z) * (s.tide.current >= 0 ? 1 : -1) + 60 * s.tide.current * (float)std::sin(s.now * 0.05) + 20000, 2000.0) - 40 + 30 * drift(s.now * 0.10, own), y = m.at.y - 30 + 26 * drift(s.now * 0.09, own + 1);
            const float to = std::hypot((x - 960) / 620, (y - 520) / 420), lit = std::max(0.f, 1.25f - to), tw = 0.5f + 0.5f * drift(s.now * (0.3 + 0.5 * m.z), own);
            const uint32_t c = blend(m.z > 0.6f ? 0xff39c8f0u : 0xffffb060u, blend(m_film.light(x / gfx::W), 0xffffffffu, 0.35f), clamp01(lit));
            const float a = (0.10f + 0.34f * tw * tw + 0.30f * lit * m_film.titled() + 0.45f * s.tide.bloom * tw) * (0.4f + 0.6f * m.z) * k;
            const float r = 2.6f + 4.2f * m.z;
            m_dust.glow({x, y}, r, r, alpha(c, a));
        }
        gfx::push_light();
        m_dust.draw();
        gfx::pop_light();
    }

    /* It has a place of its own in the front row, beside the best seat. */
    void console(const See &s, float strength, float dy)
    {
        const float breath = 0.5f + 0.5f * (float)std::sin(std::fmod(s.now * 1.1, 2.0 * kPi));
        const jelly::View view = jelly::View::from({kConsole.x, kConsole.y + dy}, 1.45f, 0.10f, 0);
        const jelly::Stand stand({0, 0, 0}, 1, -0.38f, 0.06f);
        gfx::push_opacity(strength);
        gfx::pop_plain();
        gfx::push_life();
        jelly::draw_console(view, stand, {-60, 80, 40}, 0.5f, 0.3f + 0.6f * breath, 1.6f);
        gfx::pop_life();
        gfx::push_plain();
        if (s.lured)
            draw_cartridge(view, stand, s.now, 1.6f, 1);
        gfx::pop_opacity();
    }

    struct Mote {
        Point at;
        float z = 0;
    };
    std::shared_ptr<Cinema> m_place;
    Programme m_film;
    Brood m_brood;
    Sea m_sea;
    Hermit m_crab;
    std::vector<Mote> m_motes;
    gfx::Drawing m_dust, m_far, m_sparks, m_bill[2];
    float m_up = 0, m_bolt = 0;
    double m_crackle = -100, m_crackle_at = 0;
    int m_way = 0;
    bool m_known = false, m_there = false;
    Point m_eye;
};

} // namespace

std::unique_ptr<World> make_premiere() { return std::make_unique<PremiereWorld>(); }

} // namespace ui
