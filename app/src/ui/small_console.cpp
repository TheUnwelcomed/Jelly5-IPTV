/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: small_console.h has what this is.
 */
#include "ui/small_console.h"
#include "gfx/gfx_vector.h"
#include "ui/anim.h"
#include "ui/jelly_large.h"
#include "ui/screen.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>

namespace ui {

using namespace jelly;

void draw_start_lines(const std::vector<StartLine> &lines, gfx::Point at, double age, double now, float opacity)
{
    constexpr float kStep = 34, kWide = 250;
    double t = age - 0.35;           /* each is written once the one before is */
    gfx::push_life();
    gfx::glow({at.x + kWide * 0.8f, at.y + kStep * 0.5f * (float)lines.size() - 24}, 1.35f * kWide, 0.85f * kStep * (float)lines.size(), alpha(0xff080306u, 0.88f * opacity * smoothstep(clamp01((float)t / 0.4f))));
    for (size_t i = 0; i < lines.size() && t > 0; i++, t -= 0.16) {
        const StartLine &l = lines[i];
        const float y = at.y + kStep * (float)i, in = clamp01((float)t / 0.14f), a = opacity * in;
        const gfx::TextStyle st{gfx::Medium, 21}, bold{gfx::SemiBold, 21};
        gfx::text(at.x + 10 * (1 - smoothstep(in)), y, "//", st, alpha(kRed, 0.55f * a));
        const float w = gfx::text(at.x + 34 + 10 * (1 - smoothstep(in)), y, l.name, st, alpha(kBone, 0.72f * a));
        /* dots up to where it says how it is */
        for (float x = at.x + 34 + w + 12; x < at.x + kWide - 8; x += 9)
            draw_spot({x, y - 6}, 1.1f, alpha(kRed, 0.45f * a * clamp01((float)t / 0.14f - (x - at.x) / kWide)));
        const float said = clamp01((float)(t - 0.12) / 0.14f), pulse = 0.55f + 0.45f * std::sin((float)std::fmod(now * 5, 2.0 * kPi));
        const uint32_t c = l.how == StartLine::There ? kCore : l.how == StartLine::Missing ? 0xffffb84du : kBone;
        if (l.how == StartLine::There)
            gfx::glow({at.x + kWide + 8, y - 7}, 22, 22, alpha(kRed, 0.5f * a * said));
        draw_spot({at.x + kWide + 8, y - 7}, 4, alpha(c, a * said * (l.how == StartLine::Waits ? pulse : 1)));
        gfx::text(at.x + kWide + 26, y, l.state, bold, alpha(c, a * said * (l.how == StartLine::Waits ? 0.45f + 0.4f * pulse : 0.95f)));
    }
    gfx::pop_life();
}

/* The part of a disc over the slot it goes into: its middle so far over that. */
static void draw_disc(const View &view, Vec slot, Vec along, float r, float high, float turned, const gfx::Texture *t, float a)
{
    const float half = high >= 0 ? r : std::sqrt(std::max(0.f, r * r - high * high));
    if (high <= -r || half < 0.2f || a <= 0)
        return;
    constexpr int kAcross = 22;
    gfx::Placed q[3 * (kAcross + 1)];
    gfx::Tinted shine[3 * (kAcross + 1)];
    gfx::Inked rim[2 * (kAcross + 1)];
    uint16_t tri[12 * kAcross];
    int m = 0, n = 0;
    float ku = 1, kv = 1;                /* the middle of the picture, square */
    if (t) {
        const float ia = (float)std::max(1, gfx::texture_width(t)) / (float)std::max(1, gfx::texture_height(t));
        ku = ia > 1 ? 1 / ia : 1, kv = ia > 1 ? 1 : ia;
    }
    const float ct = std::cos(turned), st = std::sin(turned);
    for (int i = 0; i <= kAcross; i++) {
        const float x = half * -std::cos(kPi * (float)i / kAcross), bow = std::sqrt(std::max(0.f, r * r - x * x));
        const float top = std::max(0.f, high + bow), low = std::max(0.f, high - bow);
        for (int k = 0; k < 3; k++) {
            const float y = top + (low - top) * (float)k / 2;
            const gfx::Point p = view(slot + along * x + Vec{0, y, 0});
            const float dx = x / r, dy = (y - high) / r, w = std::atan2(dy, dx);
            const int o = 3 * i + k;
            q[o] = {p.x, p.y, 0.5f + 0.5f * ku * (dx * ct - dy * st), 0.5f - 0.5f * kv * (dx * st + dy * ct), alpha(0xffe8e8e8u, a)};
            shine[o] = {p.x, p.y, alpha(0xffffffffu, a * 0.34f * std::pow(std::fabs(std::cos(w - 0.9f)), 18.f) * std::min(1.f, std::hypot(dx, dy) * 1.6f))};
        }
        const gfx::Point p = view(slot + along * x + Vec{0, top, 0});
        rim[n++] = {p.x, p.y, 1.8f, alpha(kBone, 0.85f * a)};
        if (i)
            for (int k = 0; k < 2; k++) {
                const int o = 3 * (i - 1) + k, e = 3 * i + k;
                for (const int v : {o, e, o + 1, e, e + 1, o + 1})
                    tri[m++] = (uint16_t)v;
            }
    }
    if (t) {
        gfx::picture(t, q, 3 * (kAcross + 1), tri, m);
    } else {
        gfx::Tinted plain[3 * (kAcross + 1)];
        for (int i = 0; i < 3 * (kAcross + 1); i++)
            plain[i] = {q[i].x, q[i].y, alpha(0xff3a1420u, a)};
        gfx::surface(plain, 3 * (kAcross + 1), tri, m);
    }
    gfx::surface(shine, 3 * (kAcross + 1), tri, m);
    gfx::line(rim, n);
    for (const float ring : {0.32f * r, 0.12f * r}) {
        if (high - ring < 0)
            continue;
        gfx::Inked c[24];
        for (int i = 0; i < 24; i++) {
            const float w = 2 * kPi * (float)i / 24;
            const gfx::Point p = view(slot + along * (ring * std::cos(w)) + Vec{0, high + ring * std::sin(w), 0});
            c[i] = {p.x, p.y, 1.6f, alpha(kBone, 0.8f * a)};
        }
        gfx::line(c, 24, true);
    }
}

void draw_film_in(const gfx::Texture *picture, gfx::Point foot, float size, double since, double now, float opacity)
{
    const float a = opacity * smoothstep(clamp01((float)(since - 0.1) / 0.5f));
    if (a <= 0.005f)
        return;
    const View view = View::from(foot, size, 0.24f, 0);
    const Stand stand({0, 0, 0}, 1, 1.12f, 0);
    const float t = (float)std::min(since, 1e4) - 0.35f;
    constexpr float kR = 14.5f;
    /* it comes down, stays over the slot a moment, and is drawn in */
    const float down = smoothstep(clamp01(t / 0.6f)), in = smoothstep(clamp01((t - 0.85f) / 0.75f));
    const float high = 58 + (kR + 3 - 58) * down - (2 * kR + 4) * in + 0.5f * std::sin(3 * t) * (1 - in);
    const float on = smoothstep(clamp01((t - 1.45f) / 0.35f)), flash = t > 1.4f ? std::exp(-2.6f * (t - 1.4f)) : 0;
    const float breath = 0.75f + 0.25f * std::sin(2.6f * t);
    const Vec slot = stand(shaped({0, kHigh, 0})), along = unit(stand(shaped({0, kHigh, kHalfD})) - stand(shaped({0, kHigh, -kHalfD})));
    gfx::push_opacity(a);
    gfx::push_life();
    const gfx::Point heart = view(stand(shaped({0, kHigh * 0.5f, 0})));
    gfx::glow(heart, 60 * size, 52 * size, alpha(kRed, 0.16f + 0.20f * on * breath + 0.3f * flash));
    Shine shine;
    shine.now = now;
    shine.on = std::max(0.25f, on * breath + flash);
    shine.fan = on > 0 ? 4 * (t - 1.45f) + 0.8f * std::exp(-2 * (t - 1.45f)) : 0;
    draw_large_console(view, stand, {30, 90, 60}, 0.9f + 0.5f * flash, shine);
    if (in < 1) {
        gfx::push_plain();
        draw_disc(view, slot, along, kR, high, 1.4f * t + 9 * in * in, picture, 1);
        gfx::pop_plain();
        const gfx::Point l = view(slot - along * kR), r = view(slot + along * kR);
        const gfx::Inked lit[2] = {{l.x, l.y, 2.4f, alpha(kCore, down)}, {r.x, r.y, 2.4f, alpha(kCore, down)}};
        gfx::line(lit, 2);       /* the slot it goes into */
    }
    if (flash > 0.02f)
        gfx::glow(view(slot), 40 * size * (1.2f - 0.5f * flash), 22 * size, alpha(0xffffd9dcu, 0.6f * flash));
    gfx::pop_life();
    gfx::pop_opacity();
}

/* --- JELLY5_FRIENDS_V1 ------------------------------------------------------------------------------ */

void draw_cartridge(const jelly::View &view, const jelly::Stand &stand, double now, float line, float strength, float in, bool rings)
{
    using jelly::Vec;
    using gfx::Point;
    constexpr float kPi = jelly::kPi;
    constexpr float half = 9.5f, thin = 2.4f, high = 24;
    const float foot = jelly::kHigh - 11 * in + 6 * (1 - in);
    /* (as the console is shaped at its top, all the way up) */
    const Vec z = jelly::unit(jelly::shaped({0, jelly::kHigh, 1}) - jelly::shaped({0, jelly::kHigh, 0})), x = jelly::unit(jelly::shaped({1, jelly::kHigh, 0}) - jelly::shaped({0, jelly::kHigh, 0}));
    const Vec mid = jelly::shaped({0, jelly::kHigh, 0});
    const auto at = [&](float a, float up, float b) { return view(stand(Vec{mid.x, 0, mid.z} + x * a + Vec{z.x, 0, z.z} * b + Vec{0, foot + up, 0})); };
    const float hid = in > 0.5f ? 9.f : 0.f;        /* (what is in the slot is not drawn) */
    const auto c = [&](uint32_t colour, float a) { return alpha(colour, a * strength); };
    if (rings)
        for (int i = 0; i < 2; i++) {
            const float t = (float)std::fmod(now / 3.4 + 0.5 * i, 1.0), far = view.size * stand.scale * (20 + 150 * t);
            const Point m = at(0, 0.7f * high, 0);
            gfx::Inked p[48];
            for (int k = 0; k < 48; k++)
                p[k] = {m.x + far * std::cos(2 * kPi * (float)k / 48), m.y + 0.62f * far * std::sin(2 * kPi * (float)k / 48), 1.4f * line * (1 - 0.5f * t), c(0xffffd36au, 0.55f * (1 - t) * (1 - t) * std::min(1.f, 8 * t))};
            gfx::push_light();
            gfx::line(p, 48, true);
            gfx::pop_light();
        }
    const float wide = view.size * stand.scale;
    gfx::push_light();
    gfx::glow(at(0, 0.6f * high, 0), 36 * wide, 32 * wide, c(0xffffb52eu, 0.42f + 0.10f * (float)std::sin(now * 1.9)));
    gfx::pop_light();
    /* A slab with a notch in one corner, seen from outside: of all its faces those that look this way. */
    const auto looks = [&](Vec n) { return jelly::dot(stand.turned(n), view.eye); };
    const Vec up{0, 1, 0}, along{z.x, 0, z.z};
    const auto face = [&](const Point *q, int n, float to, uint32_t bright, uint32_t dark) {
        Point m{0, 0};
        for (int k = 0; k < n; k++)
            m.x += q[k].x / (float)n, m.y += q[k].y / (float)n;
        const uint32_t col = blend(dark, bright, std::max(0.f, std::min(1.f, 0.25f + 0.85f * to)));
        gfx::shape(q, n, m, c(blend(col, 0xffffffffu, 0.10f), 1), c(col, 1));
        gfx::stroke(q, n, 0.55f * line, c(0xffffe9a8u, 0.75f), c(0xffffd36au, 0.75f), true);
    };
    /* its edge, all the way round: (along, up) from corner to corner, and which way each looks */
    const float edge[6][2] = {{-half, hid}, {-half, high}, {half - 4, high}, {half, high - 4}, {half, hid}, {-half, hid}};
    for (int k = 0; k < 5; k++) {
        if (k == 4 && hid > 0)
            continue;                   /* (it stands on that) */
        const float da = edge[k + 1][0] - edge[k][0], du = edge[k + 1][1] - edge[k][1], l = std::hypot(da, du);
        const float to = looks(along * (-du / l) + up * (da / l));
        if (to <= 0)
            continue;
        const Point q[4] = {at(-thin, edge[k][1], edge[k][0]), at(thin, edge[k][1], edge[k][0]), at(thin, edge[k + 1][1], edge[k + 1][0]), at(-thin, edge[k + 1][1], edge[k + 1][0])};
        face(q, 4, to, k == 1 ? 0xfffff0c0u : 0xffffd76cu, 0xff9a5c0cu);
    }
    for (const float side : {-1.f, 1.f}) {
        const float to = looks(x * side);
        if (to <= 0)
            continue;
        const Point q[5] = {at(side * thin, hid, -half), at(side * thin, high, -half), at(side * thin, high, half - 4), at(side * thin, high - 4, half), at(side * thin, hid, half)};
        face(q, 5, to, 0xffffd560u, 0xffb06c10u);
        /* a light that wanders over it */
        const float go = (float)std::fmod(now * 0.42, 1.9) * 2 * half - 1.5f * half;
        const auto in = [&](float b) { return std::max(-half, std::min(half - 4, b)); };
        const Point gleam[4] = {at(side * (thin + 0.05f), hid, in(go - 5)), at(side * (thin + 0.05f), high, in(go)), at(side * (thin + 0.05f), high, in(go + 2.5f)), at(side * (thin + 0.05f), hid, in(go - 2.5f))};
        gfx::shape(gleam, 4, {(gleam[0].x + gleam[2].x) / 2, (gleam[0].y + gleam[2].y) / 2}, c(0xffffffffu, 0.55f * to), c(0xffffffffu, 0.30f * to));
        const Point l[4] = {at(side * (thin + 0.1f), hid + 2.5f, -half + 2.6f), at(side * (thin + 0.1f), high - 6.5f, -half + 2.6f), at(side * (thin + 0.1f), high - 6.5f, half - 2.6f), at(side * (thin + 0.1f), hid + 2.5f, half - 2.6f)};
        gfx::shape(l, 4, at(side * thin, (high + hid) / 2 - 1, 0), c(0xff6a1a28u, 1), c(0xff2c0810u, 1));
        gfx::stroke(l, 4, 0.5f * line, c(0xffffd36au, 0.8f), c(0xffffd36au, 0.8f), true);
        for (int k = 0; k < 3; k++) {   /* and grooves over it */
            const Point g[2] = {at(side * (thin + 0.1f), high - 1.6f - 1.5f * (float)k, -half + 2.6f), at(side * (thin + 0.1f), high - 1.6f - 1.5f * (float)k, half - 5.2f)};
            gfx::stroke(g, 2, 0.45f * line, c(0xff8a540cu, 0.8f), c(0xff8a540cu, 0.8f));
        }
        /* on it, one of them */
        const float my = (high + hid) / 2 - 0.4f, r = hid > 0 ? 2.6f : 4.0f;
        const auto on = [&](float a, float b) { return at(side * (thin + 0.2f), my + b, a); };
        Point bell[12];
        for (int k = 0; k < 12; k++) {
            const float w = kPi * (float)k / 11;
            bell[k] = on(-r * std::cos(w), 0.92f * r * std::sin(w));
        }
        gfx::shape(bell, 12, on(0, 0.45f * r), c(0xfffff4c8u, 1), c(0xffffbe3cu, 1));
        for (int k = -2; k <= 2; k++) {
            Point t[5];
            for (int e = 0; e < 5; e++)
                t[e] = on(0.40f * r * (float)k + 0.10f * r * (float)std::sin(now * 2.2 - e * 0.9 + k), -0.33f * r * (float)e);
            gfx::stroke(t, 5, 0.7f * line, c(0xffffdc86u, 1), c(0xffffb040u, 0.15f));
        }
    }
}

} // namespace ui
