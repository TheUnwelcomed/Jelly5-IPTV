/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: two scenes of ui/adrift.h that are places in the dark: Live TV's sets, and
 * Search with the console for a torch.
 */
#include "app/i18n.h"
#include "gfx/gfx_vector.h"
#include "ui/adrift_stage.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {
namespace adrift {

using namespace jelly;

namespace {

/* What that is, under it, and what ✕ does with it. */
void caption(float x, float y, const Adrift::Title &t, const std::string &does, bool asks, float a)
{
    if (a <= 0)
        return;
    x = within(x, 330, gfx::W - 330), y = std::min(y, gfx::H - 176);
    gfx::glow({x, y + 18}, 340, 130, alpha(0xff080306u, 0.88f * a));
    if (asks)
        gfx::text(x, y - 42, T("Noe for i kveld?"), {gfx::SemiBold, 20}, alpha(kCore, a), 1);
    gfx::text(x, y, t.name, {gfx::Bold, 36, 560}, alpha(kText, a), 1);
    gfx::text(x, y + 32, t.line, {gfx::Medium, 21, 560}, alpha(kText2, a), 1);
    draw_pad_hints(x, y + 74, {{PadButton::Cross, does}}, 1, 28, a);
}

/* --- Live TV ------------------------------------------------------------------------------------ */

/* Small sets hang in the dark. The rings from its bell go out over the water, and what they reach
 * comes on: snow first, then a channel. Now and then it swims to one and tunes it, and stays to
 * watch; the others go out again when they have had nobody for a while. */
class OnAirScene : public Scene {
public:
    void begin(Stage &s) override
    {
        s.cards.clear();             /* (what was on the screen goes dark with it) */
        s.size = 4.5f;
        for (int i = 0; i < kSets; i++) {
            Set &o = m_set[i];
            const float w = 2 * kPi * ((float)i + 0.5f) / kSets + s.between(-0.16f, 0.16f);
            o.home = {158 * std::cos(w), 3 + 72 * std::sin(w), -14 + 46 * (float)(i * 2 % 3 - 1) + s.between(-9, 9)};
            o.size = s.between(0.86f, 1.14f);
            o.own = 1500 + 20 * (uint32_t)i;
            o.yaw = s.between(-0.8f, 0.8f);
            o.title = next(s);
        }
        /* none before another, and the middle left to the jellyfish */
        for (int step = 0; step < 60; step++)
            for (Set &o : m_set) {
                Vec push;
                for (const Set &e : m_set)
                    push = push + apart(o, e, o.home, e.home, 0);
                const float in = std::hypot(o.home.x / 86, o.home.y / 62);
                if (in < 1 && in > 0.01f)
                    push = push + Vec{o.home.x, 1.2f * o.home.y, 0} * (0.5f * (1 / in - 1));
                o.home.x = within(o.home.x + 0.4f * push.x, -174, 174), o.home.y = within(o.home.y + 0.4f * push.y, -72, 66);
            }
        for (Set &o : m_set)
            o.at = o.home + Vec{o.home.x * 0.5f, -60, -80};
        comes_up(s);
        m_next = s.now + 9;
    }

    void live(Stage &s) override
    {
        m_for += s.dt / 0.62f;
        Set *o = m_at >= 0 ? &m_set[m_at] : nullptr;
        switch (m_step) {
        case Comes:
            if (comes(s, {0, 6, 14}, 0.8))
                go(Roams), s.jelly.let_be();
            break;
        case Roams:
            if (s.now > m_next && pick(s))
                go(Goes);
            break;
        case Goes: {
            const Vec by = beside(*o);
            s.jelly.lead(by, 104, 1.3f);
            s.jelly.look_at(o->at, s.t + 0.3);
            if (size(s.jelly.at() - by) < 15 || m_for > 6.5f) {
                tune(s, *o);
                s.jelly.flash(0.9f);
                o->rolls += (o->at.x > s.jelly.at().x ? -1.f : 1.f) * 0.9f;
                go(Watches);
            }
            break;
        }
        case Watches:
            s.jelly.lead(beside(*o) + Vec{0, 5 * drift(s.t * 0.2, 1480), 0}, 60);
            s.jelly.look_at(o->at, s.t + 0.3);
            o->off_at = std::max(o->off_at, s.now + 3);
            if (m_for > kWatched) {
                go(Roams);
                s.jelly.let_be();
                m_next = s.now + s.between(6, 13);
            }
            break;
        }
        if (m_step != Comes)
            s.jelly.live({false, -66, 66, -22, 44}, s.t, s.dt);
        if (s.watch_beat() && s.beats % 2 == 0 && m_step != Comes)
            s.rings.push_back({s.jelly.at() - s.jelly.up() * 4, 26});
        reach(s);
        s.drift_rings();
        m_name = clamp01(m_name + (m_step == Watches && m_for > 1.3f && m_for < kWatched - 0.5f ? 1.6f : -2.4f) * s.dt / 0.62f);
        const float beat = s.jelly.beats(), jet = beat > 0.04f && beat < 0.34f ? std::sin(kPi * (beat - 0.04f) / 0.30f) * s.jelly.depth() : 0.f;
        m_on_air = 0;
        for (int i = 0; i < kSets; i++)
            drift_set(s, m_set[i], m_step == Watches && i == m_at, jet), m_on_air += m_set[i].on > 0.6f;
    }

    void draw(const Stage &s) override
    {
        s.shafts(0.35f);
        s.motes(false);
        const Set *order[kSets];
        for (int i = 0; i < kSets; i++)
            order[i] = &m_set[i];
        const auto near = [&](const Set *o) { return s.how_near(o->at) + 140 * o->near; };
        std::sort(order, order + kSets, [&](const Set *a, const Set *b) { return near(a) < near(b); });
        const float it = s.how_near(s.jelly.at());
        for (const Set *o : order)
            if (near(o) <= it)
                draw_set(s, *o);
        s.draw_rings();
        gfx::push_opacity(s.here);
        s.jelly.draw_large(s.view);
        gfx::pop_opacity();
        for (const Set *o : order)
            if (near(o) > it)
                draw_set(s, *o);
        if (m_name > 0 && m_at >= 0)
            name(s, m_set[m_at], smoothstep(m_name) * s.here);
        s.motes(true);
    }

    std::string says(const Stage &) const override
    {
        char n[8];
        std::snprintf(n, sizeof n, "%02d", m_on_air);
        return T("direkte-TV på drift") + std::string(" : ") + n + " " + T("på lufta");
    }
    int offers() const override { return m_step == Watches && m_name > 0.6f ? m_set[m_at].title : -1; }

private:
    enum Step { Comes, Roams, Goes, Watches } m_step = Comes;
    static constexpr int kSets = 9;
    static constexpr float kWatched = 11;
    /* Its measures, half of each: the box, and the tube in its face with where the middle of that is. */
    static constexpr float kW = 25, kH = 18.5f, kD = 14, kTubeW = 16.8f, kTubeH = 13.2f, kTubeX = -5.2f, kTubeY = 0.6f;
    static constexpr int kRound = 32;

    struct Set {
        Vec home, at, speed;
        float size = 1, yaw = 0, yaws = 0, pitch = 0, roll = 0, rolls = 0;
        float near = 0;              /* 1: it is being watched, and has come forward */
        int title = -1;              /* the channel on it */
        float on = 0;                /* 0 dark .. 1 there is a picture */
        bool lit = false;            /* where that is going */
        double off_at = 0;
        float spot = 0;              /* what is left on the tube of one that went off */
        float snow = 1;              /* 1 nothing but .. 0 none */
        double clears = 0;
        uint32_t own = 0;
    };

    void go(Step step) { m_step = step, m_for = 0; }

    /* How far one keeps from another, as the viewer sees them; name: how much of its name the other
     * has under it. */
    static Vec apart(const Set &o, const Set &e, Vec at, Vec there, float name)
    {
        if (&o == &e)
            return {};
        const float wide = 28 * (o.size + e.size * (1 + 0.3f * e.near)), high = 25 * (o.size + e.size * (1 + 0.3f * e.near)) + 9 * name;
        const float x = (at.x - there.x) / wide, y = (at.y - there.y + 9 * name) / high, far = std::sqrt(std::sqrt(x * x * x * x + y * y * y * y));
        if (far >= 1)
            return {};
        const float l = std::max(0.05f, std::hypot(x, y));
        return Vec{x / l * wide, y / l * high, 0} * (1 - far);
    }

    int next(Stage &s)
    {
        const int n = (int)s.titles.size();
        if (n == 0)
            return -1;
        const int from = std::min(n - 1, (int)(s.chance() * (float)n));
        for (int i = 0; i < n; i++) {        /* one that is on none of the others */
            const int k = (from + i) % n;
            if (!std::any_of(m_set, m_set + kSets, [&](const Set &o) { return o.title == k; }))
                return k;
        }
        return from;
    }

    void tune(Stage &s, Set &o)
    {
        o.title = next(s);
        o.snow = 1;
        o.clears = s.now + s.between(0.5f, 0.9f);
        o.lit = true;
        o.spot = 0;
        o.off_at = s.now + s.between(11, 22);
    }

    /* Where it stays by that one: on the side towards the middle, a little higher. */
    Vec beside(const Set &o) const { return o.at + Vec{(o.home.x > 0 ? -1.f : 1.f) * (54 + 30 * o.size), 14, 26}; }

    bool pick(Stage &s)
    {
        float best = -1e9f;
        int found = -1;
        for (int i = 0; i < kSets; i++) {
            if (i == m_at)
                continue;
            const float good = s.between(0, 90) + (m_set[i].lit ? 22.f : 0.f) - 0.5f * std::fabs(m_set[i].at.y);
            if (good > best)
                best = good, found = i;
        }
        m_at = found;
        return found >= 0;
    }

    /* What a ring gets to this step. */
    void reach(Stage &s)
    {
        for (const Stage::Ring &r : s.rings)
            for (Set &o : m_set) {
                const float dx = o.at.x - r.at.x, dz = o.at.z - r.at.z, l = std::hypot(dx, dz), after = r.far + 78 * s.dt;
                if (l < r.far || l >= after)
                    continue;
                const float much = 1 - after / 290;
                o.speed = o.speed + Vec{dx / std::max(l, 1.f) * 13, 9, dz / std::max(l, 1.f) * 13} * much;
                o.yaws += (o.own & 32 ? 1.f : -1.f) * 0.8f * much;
                if (!o.lit && s.chance() < 0.5f)
                    tune(s, o);
                else if (o.lit && s.chance() < 0.2f)
                    o.snow = std::max(o.snow, 0.75f), o.clears = std::max(o.clears, s.now + 0.12);
            }
    }

    void drift_set(Stage &s, Set &o, bool watched, float jet)
    {
        o.near = ease(o.near, watched ? 1.f : 0.f, 1.6f, s.dt);
        const Vec wander{9 * drift(s.t * 0.11, o.own), 7 * drift(s.t * 0.13, o.own + 1), 9 * drift(s.t * 0.09, o.own + 2)};
        const Vec there = o.home + wander + Vec{-0.30f * o.home.x, 6 - 0.5f * o.home.y, 52 - 0.4f * o.home.z} * o.near;
        Vec push = (there - o.at) * 0.9f - o.speed * 1.3f;
        const Vec from = o.at - s.jelly.at();
        const float far = size(from), keep = 62 * o.size;
        if (far < keep)
            push = push + unit(from) * ((keep - far) * 5);
        if (far < 120)
            push = push + (unit(from) * 0.8f - s.jelly.up() * 0.5f) * (90 * jet * (1 - far / 120));
        for (const Set &e : m_set)
            push = push + apart(o, e, o.at, e.at, e.near) * (o.near > e.near ? 0.5f : 3.5f);
        push.y -= std::max(0.f, o.at.y - 70) * 5 + std::min(0.f, o.at.y + 78) * 5;
        push.x -= std::max(0.f, o.at.x - 180) * 4 + std::min(0.f, o.at.x + 180) * 4;
        o.speed = at_most(o.speed + push * s.dt, 90);
        o.at = o.at + o.speed * s.dt;
        const float yaw = (1 - o.near) * (0.55f * drift(s.t * 0.12, o.own + 3) - 0.0022f * o.at.x), roll = 0.13f * drift(s.t * 0.17, o.own + 4) - 0.004f * dot(o.speed, s.view.right);
        o.yaws += ((yaw - o.yaw) * 2.2f - o.yaws * 1.4f) * s.dt;
        o.yaw += o.yaws * s.dt;
        o.rolls += ((roll - o.roll) * 7 - o.rolls * 1.5f) * s.dt;
        o.roll += o.rolls * s.dt;
        o.pitch = (1 - 0.7f * o.near) * (0.10f + 0.12f * drift(s.t * 0.14, o.own + 5));
        /* on, off, and the channel through the snow */
        const float dt = s.dt / 0.62f;
        if (o.lit && s.now > o.off_at && !s.leaves)
            o.lit = false, o.spot = 1;
        o.on = clamp01(o.on + (o.lit ? 1.15f : -4.2f) * dt);
        o.spot = std::max(0.f, o.spot - 0.75f * dt);
        const float ghost = 0.05f + 0.22f * smoothstep((drift(s.now * 0.23, o.own + 6) - 0.55f) / 0.3f);       /* not all of them come in well */
        if (s.now > o.clears)
            o.snow = ease(o.snow, o.near > 0.5f ? 0.03f : ghost, 5, dt);
    }

    /* The outline of a box with round corners, clockwise from the upper left. */
    static gfx::Point rounded(float hw, float hh, float r, int i)
    {
        static const float sx[4] = {-1, 1, 1, -1}, sy[4] = {1, 1, -1, -1};
        const int each = kRound / 4, corner = i / each % 4;
        const float w = kPi - (float)corner * kPi / 2 - kPi / 2 * (float)(i % each) / (float)(each - 1);
        return {sx[corner] * (hw - r) + r * std::cos(w), sy[corner] * (hh - r) + r * std::sin(w)};
    }

    void draw_set(const Stage &s, const Set &o) const
    {
        const float a = s.here, light = 0.42f + 0.58f * smoothstep((s.how_near(o.at) + 100) / 170);
        if (a <= 0.004f)
            return;
        const float cy = std::cos(o.yaw), sy = std::sin(o.yaw), cp = std::cos(o.pitch), sp = std::sin(o.pitch), cr = std::cos(o.roll), sr = std::sin(o.roll);
        const float big = o.size * (1 + 0.30f * o.near);
        const auto turned = [&](Vec v) {
            const float x = v.x * cr - v.y * sr, y0 = v.x * sr + v.y * cr, y = y0 * cp - v.z * sp, z = y0 * sp + v.z * cp;
            return Vec{x * cy + z * sy, y, z * cy - x * sy};
        };
        const auto on = [&](float x, float y, float z) { return s.view(o.at + s.view.room(turned({x, y, z}) * big)); };
        const float px = s.view.near(o.at) / 4.6f * big;
        const uint32_t wire = gfx::mesh_mix(kRed, kBone, 0.30f + 0.25f * light);

        /* its own light on the water round it */
        const float shine = smoothstep(o.on) * (0.82f + 0.18f * drift(s.now * 7, o.own + 7));
        const gfx::Point mid = on(kTubeX, kTubeY, kD);
        if (shine > 0) {
            gfx::glow(mid, 235 * px, 185 * px, alpha(kRed, 0.17f * shine * a * light));
            gfx::glow(mid, 150 * px, 120 * px, alpha(kCore, 0.13f * shine * a * light));
        }

        /* the box: its back, its sides, its face */
        gfx::Tinted side[2 * kRound];
        gfx::Inked back[kRound], front[kRound], inner[kRound];
        uint16_t tri[6 * kRound];
        int m = 0;
        for (int i = 0; i < kRound; i++) {
            const gfx::Point f = rounded(kW, kH, 5, i), b = rounded(kW * 0.74f, kH * 0.76f, 4, i);
            const gfx::Point p = on(f.x, f.y, kD), q = on(b.x, b.y + 0.8f, -kD);
            const float up = clamp01(0.5f + 0.5f * f.y / kH);
            const uint32_t skin = alpha(gfx::mesh_mix(0xff12060au, kRed, 0.05f + 0.17f * up * light), 0.95f * a);
            side[2 * i] = {p.x, p.y, skin}, side[2 * i + 1] = {q.x, q.y, alpha(gfx::mesh_mix(0xff0c0407u, kRed, 0.03f + 0.08f * up * light), 0.95f * a)};
            front[i] = {p.x, p.y, 1.9f * px, alpha(wire, a * (0.45f + 0.5f * light))};
            back[i] = {q.x, q.y, 1.2f * px, alpha(kRed, a * (0.22f + 0.22f * light))};
            const int n = (i + 1) % kRound;
            wound_later(tri, m, i, n);
        }
        /* (which way round each piece is shows only now that all of them are there) */
        uint16_t t[6 * kRound];
        int nt = 0;
        for (int i = 0; i < m; i += 3)
            wound(side, tri[i], tri[i + 1], tri[i + 2], t, nt);
        gfx::Point rear[kRound];
        for (int i = 0; i < kRound; i++)
            rear[i] = {back[i].x, back[i].y};
        gfx::shape(rear, kRound, on(0, 0, -kD), alpha(0xff0d0508u, 0.95f * a), alpha(0xff090305u, 0.95f * a));
        gfx::surface(side, 2 * kRound, t, nt);
        gfx::line(back, kRound, true);
        for (const int i : {4, 12, 20, 28}) {
            const gfx::Inked e[2] = {{front[i].x, front[i].y, 1.4f * px, alpha(wire, a * (0.25f + 0.35f * light))}, {back[i].x, back[i].y, 1.1f * px, alpha(kRed, a * (0.15f + 0.2f * light))}};
            gfx::line(e, 2);
        }

        tube(s, o, on, a, light, px);

        /* the face round the tube */
        gfx::Tinted face[2 * kRound];
        for (int i = 0; i < kRound; i++) {
            const gfx::Point in = rounded(kTubeW, kTubeH, 4.6f, i), p = on(kTubeX + in.x, kTubeY + in.y, kD);
            const float lit = shine * 0.16f;
            face[2 * i] = {front[i].x, front[i].y, alpha(gfx::mesh_mix(0xff1a090eu, kRed, 0.06f * light), 0.98f * a)};
            face[2 * i + 1] = {p.x, p.y, alpha(gfx::mesh_mix(0xff1e0a10u, kCore, lit), 0.98f * a)};
            inner[i] = {p.x, p.y, 1.5f * px, alpha(gfx::mesh_mix(wire, kCore, shine), a * (0.45f + 0.45f * std::max(light, shine)))};
        }
        nt = 0;
        for (int i = 0; i < m; i += 3)
            wound(face, tri[i], tri[i + 1], tri[i + 2], t, nt);
        gfx::surface(face, 2 * kRound, t, nt);
        gfx::line(inner, kRound, true);
        gfx::line(front, kRound, true);
        /* two knobs, the upper one turned as it is tuned, and where the sound comes out */
        for (int k = 0; k < 2; k++) {
            constexpr int kDots = 14;
            gfx::Inked ring[kDots];
            const float x = 18.4f, y = k ? 1.2f : 9.2f, r = 3.1f, w = k ? 0.8f : 0.7f * (float)o.title + 2.2f * o.snow;
            for (int i = 0; i < kDots; i++) {
                const float v = 2 * kPi * (float)i / kDots;
                const gfx::Point p = on(x + r * std::cos(v), y + r * std::sin(v), kD + 0.6f);
                ring[i] = {p.x, p.y, 1.4f * px, alpha(wire, a * (0.40f + 0.45f * light))};
            }
            gfx::line(ring, kDots, true);
            const gfx::Point c = on(x, y, kD + 0.8f), e = on(x + 0.8f * r * std::cos(w), y + 0.8f * r * std::sin(w), kD + 0.8f);
            const gfx::Inked hand[2] = {{c.x, c.y, 1.4f * px, alpha(kCore, 0.8f * a * light)}, {e.x, e.y, 1.4f * px, alpha(kCore, 0.8f * a * light)}};
            gfx::line(hand, 2);
        }
        for (int k = 0; k < 4; k++) {
            const float y = -5.2f - 2.3f * (float)k;
            const gfx::Point l = on(15.4f, y, kD), r = on(21.4f, y, kD);
            const gfx::Inked slit[2] = {{l.x, l.y, 1.2f * px, alpha(kRed, 0.6f * a * light)}, {r.x, r.y, 1.2f * px, alpha(kRed, 0.6f * a * light)}};
            gfx::line(slit, 2);
        }
        /* its aerial: two threads that look for something in the water, a light at the end of each */
        for (int k = 0; k < 2; k++) {
            const float way = k ? 1.f : -1.f;
            gfx::Inked rod[9];
            for (int i = 0; i < 9; i++) {
                const float v = (float)i / 8, sway = 5 * v * v * drift(s.t * 0.5 + 0.3 * v, o.own + 8 + (uint32_t)k) - 0.06f * v * v * dot(o.speed, s.view.right);
                const gfx::Point p = on(way * (1.5f + 17 * v * (0.75f + 0.25f * v)) + sway, kH + 22 * v - 3 * v * v, -2 - 5 * v);
                rod[i] = {p.x, p.y, (1.7f - 0.6f * v) * px, alpha(wire, a * (0.40f + 0.5f * light))};
            }
            gfx::line(rod, 9);
            const gfx::Point tip{rod[8].x, rod[8].y};
            if (shine > 0)
                gfx::glow(tip, 20 * px, 20 * px, alpha(kCore, 0.4f * shine * a * light));
            draw_spot(tip, 2.7f * px, alpha(gfx::mesh_mix(kRed, 0xffffe8eau, shine), a * (0.5f + 0.5f * light)));
        }
    }

    static void wound_later(uint16_t *t, int &m, int i, int n)
    {
        for (const int k : {2 * i, 2 * n, 2 * i + 1, 2 * n, 2 * n + 1, 2 * i + 1})
            t[m++] = (uint16_t)k;
    }

    /* What is on the tube. */
    template <class On> void tube(const Stage &s, const Set &o, const On &on, float a, float light, float px) const
    {
        constexpr int kX = 8, kY = 6, kAll = (kX + 1) * (kY + 1);
        /* a place on the glass, -1..1 both ways; it is domed */
        const auto glass = [&](float x, float y) { return on(kTubeX + (kTubeW + 0.6f) * x, kTubeY + (kTubeH + 0.6f) * y, kD - 1.2f + 2.2f * (1 - 0.5f * (x * x + y * y))); };
        static uint16_t tri[6 * kX * kY];
        static bool made = false;
        if (!made) {
            made = true;
            int m = 0;
            for (int j = 0; j < kY; j++)
                for (int i = 0; i < kX; i++) {
                    const int q = j * (kX + 1) + i, n = q + kX + 1;
                    for (const int k : {q, q + 1, n, q + 1, n + 1, n})
                        tri[m++] = (uint16_t)k;
                }
        }
        gfx::Tinted dark[kAll];
        for (int j = 0; j <= kY; j++)
            for (int i = 0; i <= kX; i++) {
                const float x = 2 * (float)i / kX - 1, y = 1 - 2 * (float)j / kY, d = 0.6f * x + 0.8f * y - 0.75f + 1.5f * o.yaw;
                const gfx::Point p = glass(x, y);
                dark[j * (kX + 1) + i] = {p.x, p.y, alpha(gfx::mesh_mix(0xff0a0406u, kCore, 0.13f * light * std::exp(-7 * d * d)), a)};
            }
        gfx::surface(dark, kAll, tri, 6 * kX * kY);
        if (o.on <= 0) {
            if (o.spot > 0) {
                const gfx::Point p = glass(0, 0);
                const float k = o.spot * o.spot;
                gfx::glow(p, (8 + 26 * k) * px, (8 + 26 * k) * px, alpha(kCore, 0.9f * k * a));
                draw_spot(p, (0.8f + 1.8f * k) * px, alpha(0xfffff0f1u, std::min(1.f, 2 * k) * a));
            }
            return;
        }
        const float wide = smoothstep(o.on / 0.38f), high = std::max(0.03f, smoothstep((o.on - 0.32f) / 0.5f)), flash = 1 - smoothstep((o.on - 0.3f) / 0.7f);
        const float roll = o.snow > 0.3f ? 0.05f * drift(s.now * 13, o.own + 9) : 0;
        /* the channel: what airs on it, or its logo on its own ground, or a card */
        const Adrift::Title *title = o.title >= 0 && o.title < (int)s.titles.size() ? &s.titles[(size_t)o.title] : nullptr;
        const gfx::Texture *pic = title && !title->card.empty() ? art::get(title->card, 640, 360) : nullptr;
        gfx::Placed q[kAll];
        gfx::Tinted g[kAll];
        const auto fits = [&](const gfx::Texture *t, float whole, bool cover, float *ku, float *kv) {
            const float ia = (float)std::max(1, gfx::texture_width(t)) / (float)std::max(1, gfx::texture_height(t)), ra = kTubeW / kTubeH;
            const bool across = (ia > ra) != cover;
            *ku = (across ? 1 : ia / ra) * whole, *kv = (across ? ra / ia : 1) * whole;
        };
        const float clear = 1 - 0.85f * o.snow;
        if (pic) {
            float ku, kv;
            fits(pic, 1, true, &ku, &kv);
            const int k = (int)(255 * clear * (1 - 0.3f * flash));
            for (int j = 0; j <= kY; j++)
                for (int i = 0; i <= kX; i++) {
                    const float x = 2 * (float)i / kX - 1, y = 1 - 2 * (float)j / kY;
                    const gfx::Point p = glass(x * wide, y * high);
                    q[j * (kX + 1) + i] = {p.x, p.y, 0.5f + 0.5f * x / ku, 0.5f - 0.5f * y / kv, alpha(0xff000000u | (uint32_t)(k * 0x010101), a)};
                }
            gfx::picture(pic, q, kAll, tri, 6 * kX * kY);
        } else {
            const uint32_t own = title ? 0x9e3779b9u * (uint32_t)(o.title + 1) : 0;
            const uint32_t top = gfx::mesh_mix(kDeep, kRed, 0.25f + 0.5f * (float)(own & 255) / 255), foot = gfx::mesh_mix(0xff14060au, kDeep, 0.4f + 0.5f * (float)(own >> 8 & 255) / 255);
            for (int j = 0; j <= kY; j++)
                for (int i = 0; i <= kX; i++) {
                    const float x = 2 * (float)i / kX - 1, y = 1 - 2 * (float)j / kY;
                    const gfx::Point p = glass(x * wide, y * high);
                    g[j * (kX + 1) + i] = {p.x, p.y, alpha(gfx::mesh_mix(gfx::mesh_mix(foot, top, 0.5f + 0.5f * y), 0xffffe6e8u, 0.8f * flash), a * (0.35f + 0.65f * clear))};
                }
            gfx::surface(g, kAll, tri, 6 * kX * kY);
            if (!title)
                card(glass, wide, high, a * clear);
        }
        const gfx::Texture *logo = title && !pic && !title->poster.empty() ? art::get(title->poster, 320, 320) : nullptr;
        if (logo) {
            float ku, kv;
            fits(logo, 0.68f, false, &ku, &kv);
            const int k = (int)(255 * clear);
            for (int j = 0; j <= kY; j++)
                for (int i = 0; i <= kX; i++) {
                    const float x = 2 * (float)i / kX - 1, y = 1 - 2 * (float)j / kY;
                    const gfx::Point p = glass(x * ku * wide + roll, y * kv * high);
                    q[j * (kX + 1) + i] = {p.x, p.y, (float)i / kX, (float)j / kY, alpha(0xff000000u | (uint32_t)(k * 0x010101), a * high)};
                }
            gfx::picture(logo, q, kAll, tri, 6 * kX * kY);
        }
        if (o.snow > 0.02f)
            snow(s, o, glass, wide, high, a);
        /* a light that wanders down it, and what the glass mirrors */
        const float sweep = 1.3f - 2.6f * (float)std::fmod(s.now * 0.21 + 0.13 * o.own, 1.0);
        for (int j = 0; j <= kY; j++)
            for (int i = 0; i <= kX; i++) {
                const float x = 2 * (float)i / kX - 1, y = 1 - 2 * (float)j / kY, d = 0.6f * x + 0.8f * y - 0.75f + 1.5f * o.yaw, w = (y - sweep) * 3;
                const float dim = 0.22f * (x * x * x * x + y * y * y * y), l = 0.10f * std::exp(-6 * d * d) + 0.07f * std::exp(-w * w) * high;
                g[j * (kX + 1) + i] = {dark[j * (kX + 1) + i].x, dark[j * (kX + 1) + i].y, l > dim ? alpha(0xffffffffu, a * (l - dim)) : alpha(0xff000000u, a * (dim - l))};
            }
        gfx::surface(g, kAll, tri, 6 * kX * kY);
        if (high < 0.5f) {           /* the line it begins and ends as */
            const gfx::Point l = glass(-0.94f * wide, 0), r = glass(0.94f * wide, 0);
            const gfx::Inked bright[2] = {{l.x, l.y, 3.2f * px, alpha(0xfffff4f5u, a * (1 - 2 * high))}, {r.x, r.y, 3.2f * px, alpha(0xfffff4f5u, a * (1 - 2 * high))}};
            gfx::line(bright, 2);
        }
    }

    /* Snow: no two frames the same. */
    template <class Glass> void snow(const Stage &s, const Set &o, const Glass &glass, float wide, float high, float a) const
    {
        constexpr int kX = 20, kY = 15;
        static gfx::Tinted p[4 * kX * kY];
        static uint16_t t[6 * kX * kY];
        gfx::Point at[(kX + 1) * (kY + 1)];
        for (int j = 0; j <= kY; j++)
            for (int i = 0; i <= kX; i++)
                at[j * (kX + 1) + i] = glass((2 * (float)i / kX - 1) * wide, (1 - 2 * (float)j / kY) * high);
        uint32_t seed = (uint32_t)(int64_t)(s.now * 24) * 2654435761u ^ o.own * 40503u;
        seed |= 1;
        const float strength = a * std::min(1.f, o.snow * 1.25f);
        int n = 0;
        for (int j = 0; j < kY; j++) {
            const float band = 0.62f + 0.38f * drift(s.now * 3 + 0.35 * j, o.own + 10);
            for (int i = 0; i < kX; i++) {
                seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
                const float v = (float)(seed >> 8 & 0xffff) / 65535.f;
                const int g = (int)(18 + 225 * v * v * band);
                const uint32_t c = alpha(0xff000000u | (uint32_t)(g << 16 | (int)((float)g * 0.90f) << 8 | (int)((float)g * 0.93f)), strength);
                const int k = j * (kX + 1) + i;
                const gfx::Point q[4] = {at[k], at[k + 1], at[k + kX + 2], at[k + kX + 1]};
                for (int e = 0; e < 4; e++)
                    p[4 * n + e] = {q[e].x, q[e].y, c};
                const uint16_t b = (uint16_t)(4 * n), one[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
                std::copy(one, one + 6, t + 6 * n++);
            }
        }
        gfx::surface(p, 4 * n, t, 6 * n);
    }

    /* For a set with no channel to show: bars, and a circle. */
    template <class Glass> void card(const Glass &glass, float wide, float high, float a) const
    {
        static const uint32_t kBars[7] = {0xffffe8eau, 0xffffb7bdu, 0xffff8089u, 0xffff4b57u, 0xffd2202fu, 0xff8f1420u, 0xff4d0b14u};
        for (int i = 0; i < 7; i++) {
            const float x0 = (-0.78f + 1.56f * (float)i / 7) * wide, x1 = (-0.78f + 1.56f * (float)(i + 1) / 7) * wide;
            const gfx::Point p[4] = {glass(x0, 0.55f * high), glass(x1, 0.55f * high), glass(x1, -0.55f * high), glass(x0, -0.55f * high)};
            gfx::Tinted q[4];
            for (int k = 0; k < 4; k++)
                q[k] = {p[k].x, p[k].y, alpha(kBars[i], a)};
            static const uint16_t t[6] = {0, 1, 2, 0, 2, 3};
            gfx::surface(q, 4, t, 6);
        }
        gfx::Inked ring[36];
        for (int i = 0; i < 36; i++) {
            const float w = 2 * kPi * (float)i / 36;
            const gfx::Point p = glass(0.66f * std::cos(w) * wide, 0.84f * std::sin(w) * high);
            ring[i] = {p.x, p.y, 2, alpha(0xffffffffu, 0.7f * a)};
        }
        gfx::line(ring, 36, true);
    }

    void name(const Stage &s, const Set &o, float a) const
    {
        if (o.title < 0)
            return;
        const gfx::Point at = s.view(o.at);
        caption(at.x, at.y + s.view.near(o.at) * o.size * 1.3f * (kH + 5) + 44, s.titles[(size_t)o.title], T("Se nå"), false, a);
    }

    Set m_set[kSets];
    float m_for = 0, m_name = 0;
    double m_next = 0;
    int m_at = -1, m_on_air = 0;
};

/* --- Search --------------------------------------------------------------------------------------- */

/* The library hangs about in the dark. It goes from one to the next, the console in its tentacles
 * for a torch, and only what the light falls on is seen. Now and then it finds something. */
class TorchScene : public Scene {
public:
    void begin(Stage &s) override
    {
        s.more_cards(kMany, 0.67f);
        s.size = 4.5f;
        const int n = (int)s.cards.size(), across = n > 10 ? 6 : 5, down = std::max(1, (n + across - 1) / across);
        std::vector<int> place;
        for (int i = 0; i < across * down; i++)
            place.push_back(i);
        for (size_t i = place.size(); i > 1; i--)
            std::swap(place[i - 1], place[std::min(i - 1, (size_t)(s.chance() * (float)i))]);
        m_hangs.resize((size_t)n);
        for (int i = 0; i < n; i++) {
            Card &c = s.cards[(size_t)i];
            Hangs &h = m_hangs[(size_t)i];
            const int x = place[(size_t)i] % across, y = place[(size_t)i] / across;
            const float ratio = c.pic.r.h > 0 ? c.pic.r.w / c.pic.r.h : 0.67f;
            c.w = ratio > 1.2f ? 46.f : ratio > 0.85f ? 38.f : 33.f;
            c.w *= s.between(0.92f, 1.08f);
            c.h = c.w / ratio;
            h.w = c.w, h.h = c.h;
            h.home = {-172 + 344 * ((float)x + 0.5f) / (float)across + s.between(-9, 9) + (y % 2 ? 9.f : -9.f), 66 - 132 * ((float)y + 0.5f) / (float)down + s.between(-8, 8), s.between(-70, 0)};
            c.led = true;
            c.own = 1700 + 16 * (uint32_t)i;
            c.light = 1;
            c.at = c.home ? s.from_screen(c.pic.r.x + c.pic.r.w / 2, c.pic.r.y + c.pic.r.h / 2) : h.home + Vec{0, -30, -40};
            c.lifts = s.now + (c.home ? 0.2 + s.between(0, 1) : 1.2 + s.between(0, 2));
            c.yaw = c.home ? 0 : s.between(-0.6f, 0.6f);
        }
        comes_up(s);
        s.torch.open = 0.17f;
    }

    void live(Stage &s) override
    {
        const float dt = s.dt / 0.62f;
        m_for += dt;
        Card *c = m_card >= 0 ? &s.cards[(size_t)m_card] : nullptr;
        switch (m_step) {
        case Comes:
            if (comes(s, {20, 34, 34}, 0.9)) {
                m_step = Seeks, m_for = 0;
                pick(s);
            }
            break;
        case Seeks:
            if (!c)
                break;
            s.jelly.lead(m_stand, 78, 1.1f);
            s.jelly.look_at(c->at, s.t + 0.3);
            if (m_for > 1.2f && std::fabs(off_by(s, *c)) < 0.10f && size(s.jelly.at() - m_stand) < 34)
                m_steady += dt;
            else
                m_steady = std::max(0.f, m_steady - dt);
            if (m_steady > 0.5f || m_for > 9) {
                m_finds = ++m_reads % 3 == 0 && c->title >= 0;
                m_step = Reads, m_for = 0, m_steady = 0;
                if (m_finds) {
                    c->lit = 0.8f;
                    s.jelly.flash(1);
                }
            }
            break;
        case Reads:
            if (m_finds)
                m_stand = by(*c);
            s.jelly.lead(m_stand, 60);
            s.jelly.look_at(c->at, s.t + 0.3);
            if (m_for > (m_finds ? kFound : m_long)) {
                m_step = Seeks, m_for = 0, m_finds = false;
                pick(s);
            }
            break;
        }
        if (m_step != Comes)
            s.jelly.live({false, -150, 150, -34, 74}, s.t, s.dt);
        s.jelly.light_box(1);

        /* where the light goes: after what it is looking for, by way of here and there */
        const float strays = m_step == Reads ? 0.f : 0.55f * (1 - smoothstep((m_for - 0.6f) / 2.2f));
        const float to = c ? aim(s, *c) + strays * drift(s.t * 0.7, 1690) : 1.7f + 0.5f * drift(s.t * 0.4, 1691);
        m_aims += ((to - m_aim) * 9 - m_aims * 5) * s.dt;
        m_aim += m_aims * s.dt;
        s.jelly.aim_box(m_aim);
        const Stand held = s.jelly.console();
        const Vec top = held(shaped({0, kHigh, 0})), past = held({0, kHigh + 60, 0});
        const gfx::Point from = s.view(top), on = s.view(past);
        const float l = std::max(1.f, std::hypot(on.x - from.x, on.y - from.y));
        s.torch.from = from, s.torch.way = {(on.x - from.x) / l, (on.y - from.y) / l};
        /* it comes on with a stutter; and it has a loose contact */
        const float in = m_step == Comes ? 0.f : 1.f;
        m_power = ease(m_power, in, 3, dt);
        if (s.now > m_fails)
            m_fails = s.now + s.between(7, 21), m_failing = s.now + s.between(0.15f, 0.5f);
        const bool bad = (m_power > 0.02f && m_power < 0.75f) || s.now < m_failing;
        s.torch.strength = m_power * (bad && drift(s.now * 23, 1692) < 0.1f ? 0.25f : 0.95f + 0.05f * drift(s.now * 3, 1693));
        s.torch.open = ease(s.torch.open, m_step == Reads ? 0.215f : 0.17f, 2, dt);
        m_shows = clamp01(m_shows + (m_finds && m_step == Reads && m_for > 0.8f && m_for < kFound - 0.5f ? 1.8f : -3.f) * dt);

        for (size_t i = 0; i < s.cards.size(); i++)
            drift_card(s, s.cards[i], m_hangs[i], m_finds && (int)i == m_card);
    }

    void draw(const Stage &s) override
    {
        dust(s, false);
        s.draw_cards(false);
        /* what it holds the light on is not behind another; and what it has found is before the light */
        const Card *held = m_card >= 0 && s.cards[(size_t)m_card].off > 0 ? &s.cards[(size_t)m_card] : nullptr;
        const bool before = m_card >= 0 && m_hangs[(size_t)m_card].near > 0.3f;
        if (held && !before)
            s.draw_card(*held);
        beam(s);
        if (held && before)
            s.draw_card(*held);
        gfx::push_opacity(s.here);
        s.jelly.draw_large(s.view);
        gfx::pop_opacity();
        s.draw_cards(true);
        dust(s, true);
        if (m_shows > 0 && m_card >= 0)
            found(s, s.cards[(size_t)m_card], smoothstep(m_shows) * s.here);
    }

    std::string says(const Stage &s) const override
    {
        char n[16];
        std::snprintf(n, sizeof n, "%02d", (int)s.cards.size());
        return T("leter i mørket") + std::string(" : ") + n + " " + T("titler");
    }
    int offers() const override { return m_shows > 0.6f && m_card >= 0 ? m_title : -1; }

private:
    enum Step { Comes, Seeks, Reads } m_step = Comes;
    static constexpr size_t kMany = 17;
    static constexpr float kFound = 9.5f;
    struct Hangs {
        Vec home;
        float w = 33, h = 49, near = 0;
    };

    /* How the console has to lean for its top to point there, as the viewer sees it. */
    static float lean_to(const Stage &s, Vec to)
    {
        const gfx::Point a = s.view(s.jelly.console().at + Vec{0, 4, 0}), b = s.view(to);
        return -std::atan2(b.x - a.x, (a.y - b.y) / std::cos(s.above));
    }
    float aim(const Stage &s, const Card &c) const { return m_aim + std::remainder(lean_to(s, c.at) - m_aim, 2 * kPi); }
    float off_by(const Stage &s, const Card &c) const { return std::remainder(lean_to(s, c.at) - m_aim, 2 * kPi); }

    void pick(Stage &s)
    {
        float best = -1e9f;
        int found = -1;
        for (size_t i = 0; i < s.cards.size(); i++) {
            if ((int)i == m_card || std::find(std::begin(m_had), std::end(m_had), (int)i) != std::end(m_had))
                continue;
            const float good = s.between(0, 100) - 0.35f * size(s.cards[i].at - s.jelly.at());
            if (good > best)
                best = good, found = (int)i;
        }
        m_card = found;
        m_long = s.between(1.3f, 2.8f);
        if (found < 0)
            return;
        m_had[m_hads++ % 5] = found;
        const Card &c = s.cards[(size_t)found];
        m_title = c.title;
        /* it stays beside it, higher up, so that the light goes down and to the side */
        m_side = std::fabs(c.at.x) < 40 ? (s.jelly.at().x > c.at.x ? 1.f : -1.f) : c.at.x > 0 ? -1.f : 1.f;
        m_off = {s.between(88, 112), s.between(44, 62), s.between(28, 46)};
        m_stand = by(c);
    }
    Vec by(const Card &c) const { return {within(c.at.x + m_side * m_off.x, -146, 146), within(c.at.y + m_off.y, -20, 72), m_off.z}; }

    void drift_card(Stage &s, Card &c, Hangs &h, bool found)
    {
        c.lit = std::max(0.f, c.lit - 0.9f * s.dt);
        if (c.off <= 0)
            return;
        h.near = ease(h.near, found ? 1.f : 0.f, 1.8f, s.dt);
        const Vec there = h.home + Vec{5 * drift(s.t * 0.13, c.own), 5 * drift(s.t * 0.12, c.own + 1), 6 * drift(s.t * 0.1, c.own + 2)} +
                          Vec{-0.36f * h.home.x, 16 - 0.6f * h.home.y, 34 - h.home.z} * h.near;
        Vec push = (there - c.at) * (1.1f * smoothstep(c.off)) - c.speed * 1.5f;
        const Vec from = c.at - s.jelly.at();
        const float far = size(Vec{from.x, from.y, 0}), keep = 44 + 0.4f * c.w;
        if (far < keep && !found)
            push = push + unit(Vec{from.x, from.y, -10}) * ((keep - far) * 3.5f);
        c.speed = at_most(c.speed + push * s.dt, 100);
        c.at = c.at + c.speed * s.dt;
        const float grown = 1 + 0.36f * h.near;
        c.w = h.w * grown, c.h = h.h * grown;
        c.yaw = ease(c.yaw, (1 - h.near) * (0.34f * drift(s.t * 0.11, c.own + 3) - 0.02f * within(dot(c.speed, s.view.right), -20, 20)), 2, s.dt);
        c.pitch = ease(c.pitch, (1 - h.near) * 0.14f * drift(s.t * 0.12, c.own + 4), 2, s.dt);
        c.roll = ease(c.roll, (1 - h.near) * 0.12f * drift(s.t * 0.09, c.own + 5), 2, s.dt);
        c.light = ease(c.light, 0.035f + 0.25f * h.near, s.leaves ? 0 : 1.6f, s.dt);
    }

    /* The light in the water. */
    void beam(const Stage &s) const
    {
        const Stage::Light &t = s.torch;
        const float a = t.strength * s.here;
        if (a <= 0.01f)
            return;
        constexpr int kLong = 12, kAcross = 8;
        gfx::Tinted p[(kLong + 1) * (kAcross + 1)];
        uint16_t tri[6 * kLong * kAcross];
        int m = 0;
        for (int j = 0; j <= kLong; j++) {
            const float v = std::pow((float)j / kLong, 1.4f), d = t.far * 0.94f * v, half = 17 + t.open * d;
            for (int i = 0; i <= kAcross; i++) {
                const float u = 2 * (float)i / kAcross - 1, x = 1.05f * u * half;
                const float part = std::pow(1 - u * u, 1.35f) * std::pow(1 - v, 1.5f) * (0.93f + 0.07f * drift(s.now * 0.7 + d * 0.004, 1694));
                p[j * (kAcross + 1) + i] = {t.from.x + t.way.x * d - t.way.y * x, t.from.y + t.way.y * d + t.way.x * x, alpha(gfx::mesh_mix(0xffffe9ebu, kCore, std::min(1.f, 1.6f * v)), 0.37f * a * part)};
            }
        }
        for (int j = 0; j < kLong; j++)
            for (int i = 0; i < kAcross; i++) {
                const int o = j * (kAcross + 1) + i, n = o + kAcross + 1;
                wound(p, o, o + 1, n, tri, m);
                wound(p, o + 1, n + 1, n, tri, m);
            }
        gfx::surface(p, (kLong + 1) * (kAcross + 1), tri, m);
        gfx::glow(t.from, 120, 120, alpha(0xffffdfe2u, 0.65f * a));
        gfx::glow(t.from, 34, 34, alpha(0xfffff6f6u, 0.9f * a));
    }

    /* Specks everywhere, that only the light shows. */
    void dust(const Stage &s, bool near) const
    {
        constexpr int kMotes = 260;
        gfx::Tinted p[4 * kMotes];
        uint16_t t[6 * kMotes];
        int n = 0;
        for (int i = near ? kMotes : 0; i < (near ? kMotes + 70 : kMotes); i++) {
            const auto part = [&](uint32_t k) { return 0.5f + 0.5f * drift(i * 17.0 + 0.5 * k, 1650 + k); };
            const float x = gfx::W * (1.5f * part(1) - 0.25f) + 24 * drift(s.now * 0.09, 1660 + (uint32_t)(i % 30)), fall = (float)std::fmod(part(2) * 5 + s.now * (0.006 + 0.010 * part(3)), 1.0);
            const float y = gfx::H * (1.1f * fall - 0.05f), size = (near ? 2.6f : 1.1f) + (near ? 3.2f : 1.5f) * part(4);
            const float light = s.torch_at({x, y}) * (0.35f + 0.65f * part(5)) * (near ? 0.35f : 0.9f) + 0.03f * s.here * part(5);
            if (light < 0.012f)
                continue;
            const uint32_t c = alpha(gfx::mesh_mix(kCore, 0xfffff2f2u, part(6)), light);
            p[4 * n] = {x, y - size, c}, p[4 * n + 1] = {x + size, y, c}, p[4 * n + 2] = {x, y + size, c}, p[4 * n + 3] = {x - size, y, c};
            const uint16_t b = (uint16_t)(4 * n), one[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
            std::copy(one, one + 6, t + 6 * n++);
        }
        if (n)
            gfx::surface(p, 4 * n, t, 6 * n);
    }

    void found(const Stage &s, const Card &c, float a) const
    {
        if (c.title < 0)
            return;
        const gfx::Point at = s.view(c.at);
        caption(at.x, at.y + s.view.near(c.at) * c.h / 2 + 84, s.titles[(size_t)c.title], T("Åpne"), true, a);
    }

    std::vector<Hangs> m_hangs;
    float m_for = 0, m_steady = 0, m_long = 2, m_shows = 0, m_aim = 1.7f, m_aims = 0, m_power = 0;
    double m_fails = 0, m_failing = 0;
    int m_card = -1, m_title = -1, m_had[5] = {-1, -1, -1, -1, -1}, m_hads = 0, m_reads = 0;
    bool m_finds = false;
    Vec m_stand, m_off;
    float m_side = 1;
};

} // namespace

std::unique_ptr<Scene> make_on_air() { return std::make_unique<OnAirScene>(); }
std::unique_ptr<Scene> make_torch() { return std::make_unique<TorchScene>(); }

} // namespace adrift
} // namespace ui
