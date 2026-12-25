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

} // namespace ui
