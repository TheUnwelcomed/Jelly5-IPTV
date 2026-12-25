/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: the deep sea, where no light comes down. Black, on a screen that can be, and
 * nothing in it but what glows: plankton, that lights up where something moves the water (a
 * jellyfish's beat, or the viewer going from one thing to the next), and the jellyfish, each in a
 * colour of its own. Now and then something very large goes by. It is seen by its lights along its
 * side, and by the plankton that is not to be seen while it is before it.
 */
#include "ui/world.h"
#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/small_console.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ui {
namespace {

using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

const Brood::Ink kInks[5] = {
    {0xff27d9ffu, 0xff02121eu, 0xff8df0ffu, 0xffe6fdffu, 1.15f}, {0xff2bf0b4u, 0xff021812u, 0xff9dffe0u, 0xffe8fff6u, 1.15f},
    {0xff5a7bffu, 0xff050a22u, 0xffaebfffu, 0xffeef1ffu, 1.15f}, {0xffb06bffu, 0xff100522u, 0xffdcb8ffu, 0xfff6ecffu, 1.15f},
    {0xffff5fa8u, 0xff20040fu, 0xffffb0d4u, 0xffffecf5u, 1.1f}};

struct Mote {
    Point at, off, v;
    float z = 0.5f, lit = 0, own = 0;
    int kind = 0;
};

/* Something large. t: 0 its nose .. 1 its tail; how far its back and its belly are from its middle
 * there, in its lengths. */
float back_of(float t) { return 0.115f * std::pow(std::max(0.f, std::sin(kPi * std::pow(clamp01(t * 0.97f + 0.02f), 0.55f))), 0.9f) * (1 - 0.35f * t); }
float belly_of(float t) { return 0.105f * std::pow(std::max(0.f, std::sin(kPi * std::pow(clamp01(t * 0.98f + 0.015f), 0.48f))), 0.8f) * (1 - 0.55f * t); }

class AbyssWorld : public World {
public:
    void live(const See &s) override
    {
        static const int kMany[3] = {0, 7, friends::kMost}, kSmall[3] = {2, 4, 6};
        static const float kLively[3] = {0.1f, 0.45f, 0.9f};
        const int life = std::max(0, std::min(2, s.life)), mood = std::max(0, std::min(2, s.mood));
        m_brood.set(s.window ? kSmall[life] : kMany[life], kLively[mood], !s.window);
        m_sea.look(s);
        if (m_motes.empty()) {
            m_seed ^= (uint32_t)(int64_t)(s.now * 1e6) | 1;
            m_sea.room = {40, 80, 1840, 930};
            m_sea.sights = {{kLure, 90}};
            m_sea.seats = {{{1290, 1030}, 30}, {{520, 1036}, 30}};
            m_motes.resize(s.window ? 330 : 900);
            for (Mote &m : m_motes) {
                m.at = {chance() * 2000 - 40, chance() * 1140 - 30};
                m.z = 0.25f + 0.75f * chance() * chance();
                m.own = chance();
                const float k = chance();
                m.kind = k < 0.52f ? 0 : k < 0.74f ? 1 : k < 0.9f ? 2 : 3;
            }
            m_next = s.now + (s.window ? 3 : 25 + 40 * chance());
        }
        const float dt = s.dt;
        m_sea.late *= 0.6f;                 /* (it is always night down here) */
        m_sea.lure = {kLure.x, kLure.y - 60};
        m_brood.live(m_sea, s.now, dt);
        if (s.food)
            for (const int i : m_brood.eaten())
                s.food->erase(s.food->begin() + i);

        /* what moves the water: the viewer... */
        const Point eye{s.eye.x + s.eye.w / 2, s.eye.y + s.eye.h / 2};
        const bool there = s.eye.w > 0;
        if (there && m_there) {
            const Point by{eye.x - m_eye.x, eye.y - m_eye.y};
            const float far = std::hypot(by.x, by.y);
            if (far > 30) {
                const float k = std::min(1.f, 260 / far);
                m_brood.rush(eye, {by.x * k, by.y * k}, 420, 0.5f);
                for (Mote &m : m_motes) {       /* a wake, all the way */
                    const Point p{m.at.x + m.off.x, m.at.y + m.off.y};
                    const float t = clamp01(((p.x - m_eye.x) * by.x + (p.y - m_eye.y) * by.y) / (far * far));
                    const Point d{p.x - m_eye.x - by.x * t, p.y - m_eye.y - by.y * t};
                    const float l = std::max(1.f, std::hypot(d.x, d.y)), near = smoothstep(1.2f - l / (0.6f * s.eye.w + 90));
                    m.lit = std::max(m.lit, near * (0.45f + 0.55f * m.own));
                    m.v.x += near * (k * by.x * 0.9f + 160 * d.x / l), m.v.y += near * (k * by.y * 0.9f + 160 * d.y / l);
                }
            }
        }
        m_there = there, m_eye = eye;
        /* ...the jellyfish... */
        for (const Brood::One &o : m_brood.all()) {
            const float push = o.beat > 0.03f && o.beat < 0.33f ? std::sin(kPi * (o.beat - 0.03f) / 0.30f) * o.depth : 0, S = o.s();
            if (push < 0.05f || o.z < 0.2f)
                continue;
            const Point down{-o.up.x, o.up.y}, jet{o.at.x + down.x * 0.6f * S, o.at.y + down.y * 0.6f * S};
            for (Mote &m : m_motes) {
                const Point d{m.at.x + m.off.x - jet.x, m.at.y + m.off.y - jet.y};
                const float l = std::hypot(d.x, d.y);
                if (l > 2.2f * S)
                    continue;
                const float near = smoothstep(1 - l / (2.2f * S));
                m.lit = std::max(m.lit, near * push * (0.5f + 0.5f * m.own));
                m.v.x += near * push * (down.x * 5.5f + d.x / std::max(1.f, l) * 2.5f) * S * dt, m.v.y += near * push * (down.y * 5.5f + d.y / std::max(1.f, l) * 2.5f) * S * dt;
            }
        }
        /* ...and the large one. */
        if (m_large < 0 && s.now > m_next) {
            m_large = 0;
            m_way = chance() < 0.5f ? -1.f : 1.f;
            m_level = s.window ? 420 : 330 + 380 * chance();
            m_length = 1050 + 350 * chance();
        }
        if (m_large >= 0) {
            m_large += dt * (s.window ? 74.f : 58.f);
            if (m_large > gfx::W + 2 * m_length + 300) {
                m_large = -1;
                m_next = s.now + (s.window ? 14 : 110) + (s.window ? 10 : 160) * chance();
            }
        }
        m_flow += 42.0 * s.tide.current * dt, m_flow = std::fmod(m_flow, 1e6);
        const float hold = std::exp(-1.7f * dt), fade = std::exp(-0.85f * dt), back = 0.55f * dt;
        for (Mote &m : m_motes) {
            m.v.x *= hold, m.v.y *= hold;
            m.off.x += m.v.x * dt, m.off.y += m.v.y * dt;
            m.off.x -= m.off.x * back * 0.5f, m.off.y -= m.off.y * back * 0.5f;
            m.lit *= fade;
        }
    }

    void back(const See &s, float strength) override
    {
        gfx::fill({0, 0, gfx::W, gfx::H}, alpha(0xff000000u, strength));
        /* (not quite nothing: where the lure is there is a little water to be seen) */
        const float breath = 0.5f + 0.5f * (float)std::sin(s.now * 0.8), calm = 1 - 0.12f * s.calm;
        gfx::push_light();
        gfx::glow({kLure.x, kLure.y + 30}, 620, 210, alpha(0xff0a5a78u, (0.16f + 0.10f * breath) * strength * calm));
        gfx::pop_light();
        plankton(s, strength * calm);
        if (m_large >= 0)
            large(s, strength * calm);
        else if (s.tide.passing.what != Tides::Passing::Nobody && !s.window) {
            /* JELLY5_TIDES_V1: the others that go by are seen by what they are drawn round with */
            static const uint32_t kLight[Tides::Passing::Whats] = {0, 0xff2fb6ffu, 0xff5a8cffu, 0xff34ffc2u, 0xffb8d8ffu, 0xffff6a9cu, 0xff7ae4ffu, 0xff46d8ffu, 0xffff7a5cu, 0xffffc25au};
            const uint32_t c = kLight[s.tide.passing.what];
            m_whale.clear();
            draw_passing(m_whale, s.tide.passing, {0, 120, gfx::W, 700}, 0xff000000u, 0xff000000u, s.now, c);
            gfx::push_light();
            m_whale.draw(0, 0, strength * calm * (0.34f + 0.12f * drift(s.now * 0.6, 7710)));
            gfx::pop_light();
        }
        if (s.tide.bolt > 0.01f) {              /* a storm, very far up */
            gfx::push_light();
            gfx::fill_vgradient({0, 0, gfx::W, 620}, alpha(0xff3c78b4u, 0.26f * s.tide.bolt * strength * calm), alpha(0xff3c78b4u, 0));
            gfx::pop_light();
        }
        m_brood.draw(kInks, 5, Brood::Far, strength * calm, 0, s.own);
        console(s, strength * calm, breath);
    }

    void near(const See &s, float strength) override { m_brood.draw(kInks, 5, Brood::Near, strength, 0, s.own); }
    void glass(const See &s, float strength) override { m_brood.draw(kInks, 5, Brood::AtGlass, strength * 0.9f, 0, s.own); }
    const Brood *brood() const override { return &m_brood; }

private:
    static constexpr Point kLure{960, 1000};

    float chance()
    {
        m_seed ^= m_seed << 13;
        m_seed ^= m_seed >> 17;
        m_seed ^= m_seed << 5;
        return (float)(m_seed >> 8) / 16777216.f;
    }

    /* Where the large one's middle is, t of the way along it: it swims with its tail. */
    Point spine(float t, double now) const
    {
        const float nose = m_way > 0 ? m_large - m_length * 0.1f : gfx::W - m_large + m_length * 0.1f;
        const float sway = 0.052f * m_length * t * t * (float)std::sin(now * 1.25 - 3.1 * t) + 14 * drift(now * 0.1, 7700);
        return {nose - m_way * m_length * t, m_level + sway};
    }

    /* 0 beside it .. 1 behind it */
    float hidden(Point p, double now) const
    {
        if (m_large < 0)
            return 0;
        const Point nose = spine(0, now);
        const float t = (nose.x - p.x) * m_way / m_length;
        if (t <= -0.01f || t >= 1.02f)
            return 0;
        const Point m = spine(t, now);
        const float y = (m.y - p.y) / m_length, edge = y > 0 ? back_of(t) : belly_of(t);
        return smoothstep((edge - std::fabs(y)) / 0.012f + 0.5f);
    }

    void plankton(const See &s, float strength)
    {
        static const uint32_t kColour[4] = {0xff2ee6ffu, 0xff4b7dffu, 0xff34ffc2u, 0xffc07bffu};
        m_drawing.clear();
        for (const Mote &m : m_motes) {
            const uint32_t own = 12000 + (uint32_t)(&m - m_motes.data()) * 2;
            Point p{(float)std::fmod(m.at.x + s.now * (2 + 5 * m.z) + m_flow * m.z + 40000.0, 2000.0) - 40 + m.off.x + 26 * m.z * drift(s.now * 0.10, own), m.at.y + m.off.y + 22 * m.z * drift(s.now * 0.09, own + 1)};
            const float seen = 1 - hidden(p, s.now);
            const float tw = std::max(0.f, drift(s.now * (0.25 + 0.4 * m.own), own)), a = clamp01(0.16f + (0.40f + 0.45f * s.tide.bloom) * tw * tw + (0.95f + 0.5f * s.tide.bloom) * m.lit) * (0.40f + 0.60f * m.z) * seen;
            if (a < 0.015f)
                continue;
            const float r = (3.0f + 5.2f * m.z) * (1 + 1.1f * m.lit);
            const uint32_t c = blend(kColour[m.kind], 0xffffffffu, 0.55f * m.lit), edge = alpha(c, 0);
            const gfx::Tinted q[5] = {{p.x, p.y, alpha(c, a)}, {p.x - r, p.y, edge}, {p.x, p.y - r, edge}, {p.x + r, p.y, edge}, {p.x, p.y + r, edge}};
            static const uint16_t t[12] = {0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 1};
            m_drawing.surface(q, 5, t, 12);
            if (m.lit > 0.25f)
                m_drawing.glow(p, 3.4f * r, 3.4f * r, alpha(kColour[m.kind], 0.30f * m.lit * seen));
        }
        gfx::push_light();
        m_drawing.draw(0, 0, strength);
        gfx::pop_light();
    }

    void large(const See &s, float strength)
    {
        gfx::Drawing &d = m_whale;
        d.clear();
        const float in = clamp01(m_large / 300);
        const auto on = [&](float t, float y) {      /* y: in its lengths, up */
            const Point a = spine(t - 0.01f, s.now), b = spine(t + 0.01f, s.now), m = spine(t, s.now);
            const float l = std::max(1e-3f, std::hypot(b.x - a.x, b.y - a.y));
            const Point up{-(b.y - a.y) / l * m_way, (b.x - a.x) / l * m_way};       /* across it, up */
            return Point{m.x + up.x * y * m_length * (up.y > 0 ? -1.f : 1.f), m.y + up.y * y * m_length * (up.y > 0 ? -1.f : 1.f)};
        };
        /* its edge, only just: a line of light where the back is, brighter as its own lights go by */
        for (int side = 0; side < 2; side++) {
            gfx::Inked p[40];
            for (int i = 0; i < 40; i++) {
                const float t = 0.005f + 0.985f * (float)i / 39;
                const Point q = on(t, side ? -belly_of(t) : back_of(t));
                const float wave = 0.5f + 0.5f * std::sin(9 * t - (float)s.now * 1.5f);
                p[i] = {q.x, q.y, 1.6f, alpha(0xff1d9ec4u, (0.10f + 0.16f * wave) * in * (side ? 0.6f : 1.f))};
            }
            d.line(p, 40);
        }
        /* its tail and its fin */
        const Point root = on(0.985f, 0), a = spine(0.97f, s.now + 0.35);
        const float flap = 0.055f * m_length * (float)std::sin(s.now * 1.25 - 3.9);
        for (const float up : {-1.f, 1.f}) {
            const gfx::Inked p[5] = {{root.x, root.y, 1.6f, alpha(0xff1d9ec4u, 0.22f * in)}, {root.x - m_way * 34, root.y + up * 26 + flap * 0.4f, 1.6f, alpha(0xff1d9ec4u, 0.22f * in)},
                                     {root.x - m_way * 104, root.y + up * 74 + flap, 1.4f, alpha(0xff1d9ec4u, 0.16f * in)}, {root.x - m_way * 72, root.y + up * 22 + flap * 0.8f, 1.4f, alpha(0xff1d9ec4u, 0.16f * in)},
                                     {root.x - m_way * 52, root.y + flap * 0.6f, 1.4f, alpha(0xff1d9ec4u, 0.20f * in)}};
            d.line(p, 5);
        }
        (void)a;
        {
            const Point f = on(0.27f, -0.065f);
            const float w = 22 * (float)std::sin(s.now * 0.7);
            const gfx::Inked p[4] = {{f.x, f.y, 1.6f, alpha(0xff1d9ec4u, 0.24f * in)}, {f.x - m_way * 70, f.y + 78 + w, 1.4f, alpha(0xff1d9ec4u, 0.16f * in)}, {f.x - m_way * 128, f.y + 96 + w * 1.4f, 1.2f, alpha(0xff1d9ec4u, 0.10f * in)}, {f.x - m_way * 74, f.y + 26 + w * 0.4f, 1.4f, alpha(0xff1d9ec4u, 0.16f * in)}};
            d.line(p, 4, true);
        }
        /* its lights: two rows and a scatter, and a wave that goes down them */
        for (int row = 0; row < 3; row++)
            for (int i = 0; i < 30; i++) {
                const float t = 0.09f + 0.84f * (float)i / 29 + (row == 2 ? 0.013f : 0), wide = row == 0 ? 0.42f * back_of(t) : row == 1 ? -0.30f * belly_of(t) : -0.74f * belly_of(t);
                const Point q = on(t, wide);
                const float go = (float)std::fmod(s.now * 0.42 + 0.12 * row - 0.9 * t + 10, 1.0), wave = std::exp(-std::pow((go - 0.5f) / 0.13f, 2.f));
                const float a = (0.16f + 0.84f * wave) * in * (row == 2 ? 0.55f : 1.f), r = (row == 2 ? 2.2f : 3.4f) * (1 + 0.5f * wave) * (1.1f - 0.5f * t);
                const uint32_t c = row == 1 ? 0xff57ffd2u : 0xff43d6ffu;
                d.glow(q, 5.2f * r, 5.2f * r, alpha(c, 0.30f * a));
                d.glow(q, 1.7f * r, 1.7f * r, alpha(blend(c, 0xffffffffu, 0.6f), a));
            }
        const Point e = on(0.075f, 0.012f);
        d.glow(e, 15, 15, alpha(0xff8fe9ffu, 0.20f * in));
        d.glow(e, 5, 5, alpha(0xffe8fdffu, 0.55f * in));
        gfx::push_light();
        d.draw(0, 0, strength);
        gfx::pop_light();
    }

    /* On the sea bed, all alone: a console, and its light goes on and off as if it slept. It is what
     * they come down here to look at. */
    void console(const See &s, float strength, float breath)
    {
        const jelly::View view = jelly::View::from({kLure.x, kLure.y + 46}, 1.9f, 0.16f, 0);
        const jelly::Stand stand({0, 0, 0}, 1.f, -0.62f, 0.10f);
        gfx::push_opacity(0.24f + 0.10f * breath);
        gfx::pop_plain();
        gfx::push_life();
        jelly::draw_console(view, stand, {0, 60, 40}, strength * 0.35f, 0.35f + 0.65f * breath, 1.6f);
        gfx::pop_life();
        gfx::push_plain();
        if (s.lured)
            draw_cartridge(view, stand, s.now, 1.6f, 2.2f);      /* (all but dark, but for that) */
        gfx::pop_opacity();
        const Point on = view(stand({0, 24, 0}));
        gfx::push_light();
        gfx::glow({kLure.x, on.y + 6}, 120, 88, alpha(0xff2fc8ffu, (0.10f + 0.30f * breath) * strength));
        gfx::glow({kLure.x, on.y + 6}, 26, 40, alpha(0xffd8f7ffu, (0.10f + 0.40f * breath) * strength));
        gfx::pop_light();
    }

    Brood m_brood;
    Sea m_sea;
    std::vector<Mote> m_motes;
    gfx::Drawing m_drawing, m_whale;
    uint32_t m_seed = 4711;
    bool m_there = false;
    Point m_eye;
    float m_large = -1, m_way = 1, m_level = 500, m_length = 1200;
    double m_next = 0, m_flow = 0;
};

} // namespace

std::unique_ptr<World> make_abyss() { return std::make_unique<AbyssWorld>(); }

} // namespace ui
