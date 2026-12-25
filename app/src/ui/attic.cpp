/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_CINEMA_V1: see attic.h. The same figures are painted on the walls of the cinema, by
 * assets/cinema/source/attic.py.
 */
#include "ui/attic.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>

namespace ui {
namespace attic {

using gfx::Drawing;
using gfx::Inked;
using gfx::Point;
using jelly::clamp01;
using jelly::kPi;

namespace {

/* Where a sine is at t, for any t. */
float wave(double t, double every, float at = 0) { return std::sin((float)(std::fmod(t / every, 1.0) * 2 * (double)kPi) + at); }

/* Through all of p, softly: so many points to a stretch. */
int curve(const Point *p, int n, int each, Point *o, int most)
{
    int m = 0;
    for (int i = 0; i + 1 < n; i++) {
        const Point a = p[std::max(0, i - 1)], b = p[i], c = p[i + 1], d = p[std::min(n - 1, i + 2)];
        for (int k = 0; k < each && m < most - 1; k++) {
            const float t = (float)k / (float)each, t2 = t * t, t3 = t2 * t;
            const auto at = [&](float a, float b, float c, float d) { return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3); };
            o[m++] = {at(a.x, b.x, c.x, d.x), at(a.y, b.y, c.y, d.y)};
        }
    }
    o[m++] = p[n - 1];
    return m;
}
/* A line that thins out. */
void taper(Drawing &d, const Point *p, int n, float w0, float w1, uint32_t c)
{
    Inked q[96];
    n = std::min(n, 96);
    for (int i = 0; i < n; i++)
        q[i] = {p[i].x, p[i].y, std::max(0.4f, w0 + (w1 - w0) * (float)i / (float)std::max(1, n - 1)), c};
    d.line(q, n);
}
void thin(Drawing &d, const Point *p, int n, float w, uint32_t c) { taper(d, p, n, w, w, c); }

} // namespace

Paint faded(const Paint &c, float a) { return {alpha(c.clay, a), alpha(c.ink, a), alpha(c.white, a), alpha(c.wine, a)}; }

Point Pose::operator()(float u, float v) const
{
    const float c = std::cos(turn), s = std::sin(turn);
    return {at.x + round * size * (way * u * c - v * s), at.y + size * (way * u * s + v * c)};
}

void disc(Drawing &d, Point at, float r, uint32_t c, float ry)
{
    Point p[14];
    ry = ry > 0 ? ry : r;
    const int n = r > 5 ? 14 : 8;
    for (int i = 0; i < n; i++)
        p[i] = {at.x + r * std::cos(2 * kPi * (float)i / (float)n), at.y + ry * std::sin(2 * kPi * (float)i / (float)n)};
    d.shape(p, n, at, c, c);
}

void medusa(Drawing &d, const Pose &p, double t, const Paint &c, bool rich)
{
    const double goes = std::fmod(t, 1.9) / 1.9;
    const float shut = goes < 0.30 ? smoothstep((float)goes / 0.30f) : smoothstep(1 - (float)(goes - 0.30) / 0.70f);
    const float w = 1 - 0.17f * shut, h = 0.98f + 0.10f * shut, S = p.size;
    const auto trail = [&](float k, float own) { return 0.10f * k * wave(t - 0.16 * k, 3.8, own) + 0.045f * wave(t - 0.10 * k, 1.9, own); };
    for (int i = 0; i < 7; i++) {           /* what hangs from it */
        const float f = ((float)i / 6 - 0.5f) * 2;
        Point q[7], o[37];
        q[0] = p(f * w * 0.86f, 0.02f);
        for (int k = 1; k < 7; k++)
            q[k] = p(f * w * (0.86f - 0.05f * (float)k) * (1 + 0.10f * shut * (float)k / 6) + trail((float)k, 0.4f * (float)i), 0.38f * (float)k * (1 - 0.10f * std::fabs(f)) * (1 + 0.05f * shut));
        taper(d, o, curve(q, 7, 6, o, 37), S * 0.085f, S * 0.018f, i % 2 ? c.white : c.clay);
    }
    for (int i = -1; i < 2; i++) {          /* and its arms, in frills */
        Point q[9], o[41];
        q[0] = p((float)i * 0.20f * w, -0.05f);
        for (int k = 1; k < 9; k++)
            q[k] = p((float)i * 0.22f + 0.09f * std::sin((float)k * 1.7f + (float)i) + 0.7f * trail((float)k, (float)i), 0.21f * (float)k);
        const int n = curve(q, 9, 5, o, 41);
        taper(d, o, n, S * 0.21f, S * 0.035f, c.clay);
        thin(d, o, n, S * 0.022f, c.ink);
    }
    Point q[90];
    int n = 0;
    for (int k = 0; k <= 34; k++) {
        const float a = kPi * (float)k / 34;
        q[n++] = p(-w * std::cos(a), -h * std::pow(std::max(0.f, std::sin(a)), 0.85f));
    }
    for (int k = 0; k < 9; k++)
        for (int j = 1; j < 6; j++) {
            const float e = (float)j / 6;
            q[n++] = p(w * (1 - 2 * ((float)k + e) / 9), 0.11f * std::sin(kPi * e));
        }
    d.shape(q, n, p(0, -0.35f), c.clay, c.clay);
    for (int k = -3; k <= 3; k++) {         /* its ribs */
        const float f = (float)k / 3.6f;
        for (int j = 0; j < 12; j++) {
            const float a = kPi / 2 * 0.97f * (float)j / 11;
            q[j] = p(w * f * std::sin(a), -0.94f * h * std::pow(std::max(0.f, std::cos(a)), 0.9f));
        }
        thin(d, q, 12, S * 0.022f, c.ink);
    }
    for (const float y : {0.20f, 0.30f}) {
        for (int k = 0; k < 19; k++) {
            const float a = kPi * (float)(k + 1) / 20;
            q[k] = p(-0.985f * w * std::cos(a), -y * h - 0.10f * std::sin(a));
        }
        thin(d, q, 19, S * 0.022f, c.ink);
    }
    if (rich && S > 24) {
        for (int k = -4; k <= 4; k++)
            disc(d, p(0.205f * (float)k * w, -0.25f * h - 0.10f * std::cos((float)k / 4.6f * 1.5f)), 0.036f * S, c.white);
        disc(d, p(0, -0.97f * h), 0.06f * S, c.white);
    }
}

void dolphin(Drawing &d, const Pose &p, double t, const Paint &c, float bend)
{
    static const Point kBack[7] = {{-0.56f, 0.08f}, {-0.44f, -0.02f}, {-0.30f, -0.13f}, {-0.05f, -0.19f}, {0.18f, -0.13f}, {0.36f, 0.00f}, {0.47f, 0.14f}};
    static const Point kBelly[7] = {{0.45f, 0.18f}, {0.30f, 0.10f}, {0.10f, 0.06f}, {-0.12f, 0.06f}, {-0.30f, 0.08f}, {-0.42f, 0.10f}, {-0.56f, 0.10f}};
    static const Point kTop[5] = {{-0.06f, -0.17f}, {0.00f, -0.30f}, {0.09f, -0.35f}, {0.08f, -0.24f}, {0.13f, -0.14f}};
    static const Point kFin[5] = {{-0.20f, 0.05f}, {-0.16f, 0.18f}, {-0.06f, 0.24f}, {-0.08f, 0.13f}, {-0.08f, 0.05f}};
    static const Point kTail[7] = {{0.44f, 0.15f}, {0.56f, 0.06f}, {0.66f, 0.06f}, {0.56f, 0.17f}, {0.60f, 0.30f}, {0.50f, 0.27f}, {0.43f, 0.17f}};
    const float beat = 0.05f * wave(t, 0.85);
    const auto at = [&](Point q) { return p(-q.x, q.y + bend * q.x * q.x * 1.3f + beat * std::max(0.f, q.x) * std::max(0.f, q.x) * 4); };     /* (they were drawn looking to the left) */
    const auto part = [&](const Point *k, int n, Point centre) {
        Point o[64], q[64];
        const int m = curve(k, n, 8, o, 64);
        for (int i = 0; i < m; i++)
            q[i] = at(o[i]);
        d.shape(q, m, at(centre), c.clay, c.clay);
    };
    part(kTail, 7, {0.52f, 0.15f});
    part(kTop, 5, {0.04f, -0.20f});
    part(kFin, 5, {-0.12f, 0.12f});
    Point o[96], q[96];
    int n = curve(kBack, 7, 6, o, 48);
    n += curve(kBelly, 7, 6, o + n, 48);
    for (int i = 0; i < n; i++)
        q[i] = at(o[i]);
    d.shape(q, n, at({-0.05f, -0.045f}), c.clay, c.clay);
    static const Point kLine[5] = {{-0.54f, 0.09f}, {-0.36f, 0.055f}, {-0.10f, 0.035f}, {0.14f, 0.035f}, {0.36f, 0.11f}};
    n = curve(kLine, 5, 6, o, 48);
    for (int i = 0; i < n; i++)
        q[i] = at(o[i]);
    thin(d, q, n, 0.013f * p.size, c.ink);
    disc(d, at({-0.37f, -0.015f}), 0.022f * p.size, c.white), disc(d, at({-0.37f, -0.015f}), 0.010f * p.size, c.ink);
    if (p.size > 120)
        for (int k = 0; k < 5; k++)
            disc(d, at({-0.16f + 0.10f * (float)k, 0.045f + 0.004f * (float)k}), 0.011f * p.size, c.white);
}

void ship(Drawing &d, const Pose &p, double t, const Paint &c, float wind)
{
    const float l = p.size;
    /* those who row: all together */
    const float row = wave(t, 2.4), dip = 0.5f + 0.5f * wave(t, 2.4, kPi / 2);
    for (int k = 0; k < 11; k++) {
        const float u = -0.36f + 0.068f * (float)k;
        const Point o[2] = {p(u, 0.10f), p(u - 0.075f * row, 0.31f - 0.05f * dip)};
        thin(d, o, 2, 0.013f * l, c.clay);
        disc(d, o[1], 0.016f * l, c.clay, 0.010f * l);
    }
    const Point oar[2] = {p(-0.44f, -0.02f), p(-0.63f + 0.02f * row, 0.26f)};
    thin(d, oar, 2, 0.022f * l, c.clay);
    /* its hull: thick in the middle, and a neck at each end */
    static const Point kKeel[9] = {{0.62f, -0.02f}, {0.50f, 0.03f}, {0.30f, 0.09f}, {0.05f, 0.10f}, {-0.20f, 0.095f}, {-0.42f, 0.03f}, {-0.54f, -0.12f}, {-0.54f, -0.29f}, {-0.45f, -0.35f}};
    static const float kThick[9] = {0.02f, 0.09f, 0.125f, 0.13f, 0.125f, 0.09f, 0.05f, 0.034f, 0.016f};
    Point o[80];
    const int n = curve(kKeel, 9, 8, o, 80);
    Inked q[80];
    for (int i = 0; i < n; i++) {
        const float at = 8 * (float)i / (float)(n - 1);
        const int k = std::min(7, (int)at);
        const Point s = p(o[i].x, o[i].y);
        q[i] = {s.x, s.y, l * (kThick[k] + (kThick[k + 1] - kThick[k]) * (at - (float)k)), c.clay};
    }
    d.line(q, n);
    const Point belt[4] = {p(0.50f, 0.055f), p(0.28f, 0.105f), p(-0.20f, 0.110f), p(-0.40f, 0.050f)};
    thin(d, belt, 4, 0.012f * l, c.ink);
    disc(d, p(0.50f, 0.015f), 0.030f * l, c.white), disc(d, p(0.505f, 0.015f), 0.015f * l, c.ink);        /* it can see */
    for (int k = 0; k < 6; k++)
        disc(d, p(-0.33f + 0.13f * (float)k, 0.035f), 0.026f * l, k % 2 ? c.wine : c.white), disc(d, p(-0.33f + 0.13f * (float)k, 0.035f), 0.009f * l, c.ink);
    /* mast and sail */
    const Point mast[2] = {p(0.03f, 0.05f), p(0.03f, -0.66f)}, yard[2] = {p(-0.29f, -0.60f), p(0.35f, -0.60f)};
    thin(d, mast, 2, 0.020f * l, c.clay);
    thin(d, yard, 2, 0.020f * l, c.clay);
    const float full = 0.045f * wind * (1 + 0.35f * wave(t, 3.7));
    const Point kSail[7] = {{-0.27f, -0.585f}, {-0.30f + full, -0.36f}, {-0.25f + full, -0.13f}, {0.03f + 1.4f * full, -0.09f}, {0.31f + full, -0.13f}, {0.34f + 1.6f * full, -0.36f}, {0.33f, -0.585f}};
    Point e[64];
    int m = curve(kSail, 7, 6, e, 64);
    for (int i = 0; i < m; i++)
        e[i] = p(e[i].x, e[i].y);
    d.shape(e, m, p(0.03f, -0.36f), c.white, c.white);
    for (const float u : {-0.24f, -0.10f, 0.03f, 0.17f, 0.31f}) {
        const Point s[2] = {p(0.03f, -0.655f), p(u, -0.60f)};
        thin(d, s, 2, 0.007f * l, c.clay);
    }
    Paint dark = c;                         /* whose it is */
    dark.clay = c.ink, dark.ink = c.white, dark.white = c.wine;
    medusa(d, {p(0.035f + full, -0.33f), 0.115f * l, p.way, p.turn, p.round}, t * 0.8, dark, false);
}

void octopus(Drawing &d, const Pose &p, double t, const Paint &c, float awake)
{
    static const float kArm[4][5] = {{1.02f, -0.52f, 0.30f, 2.6f, -1}, {1.34f, 0.12f, 0.33f, 3.3f, -1}, {0.98f, 0.72f, 0.28f, 3.9f, -1}, {0.36f, 0.98f, 0.20f, 4.3f, -1}};
    const float r = p.size;
    for (const float s : {-1.f, 1.f})
        for (int i = 0; i < 4; i++) {
            const float *k = kArm[i], own = 1.7f * (float)i + (s > 0 ? 0.f : 2.3f);
            const float sway = awake * 0.10f * wave(t, 4.6, own), lift = awake * 0.12f * wave(t, 3.9, own + 1), more = 1.15f + 0.45f * (0.5f + 0.5f * wave(t, 6.1, own)) * awake + 0.4f * (1 - awake);
            const Point mid{s * (k[0] + sway) * (0.62f + 0.38f * awake), k[1] * (0.4f + 0.6f * awake) + lift + 0.30f * (1 - awake)};
            Point q[56];
            int n = 0;
            const Point a{s * 0.18f, 0.16f}, b{s * (0.30f + 0.12f * (float)i), 0.05f + 0.20f * (float)i};
            const float st = s > 0 ? k[3] : kPi - k[3];
            const Point e{mid.x + k[2] * std::cos(st), mid.y + k[2] * std::sin(st)}, in[3] = {a, b, e};
            n = curve(in, 3, 7, q, 20) - 1;
            for (int j = 0; j <= 34; j++) {
                const float g = (float)j / 34, w = st + k[4] * s * 2 * kPi * more * g, l = k[2] * (1 - 0.88f * g);
                q[n++] = {mid.x + l * std::cos(w), mid.y + l * std::sin(w)};
            }
            for (int j = 0; j < n; j++)
                q[j] = p(q[j].x, q[j].y);
            taper(d, q, n, r * 0.17f, r * 0.045f, c.clay);
            if (r > 40)
                for (int j = 6; j < n - 8; j += 6)
                    disc(d, q[j], r * 0.022f, c.ink);
        }
    const float breath = 1 + 0.035f * wave(t, 3.1);
    static const Point kHead[8] = {{-0.26f, 0.20f}, {-0.36f, -0.10f}, {-0.34f, -0.50f}, {-0.16f, -0.84f}, {0.16f, -0.84f}, {0.34f, -0.50f}, {0.36f, -0.10f}, {0.26f, 0.20f}};
    Point q[64];
    const int n = curve(kHead, 8, 7, q, 64);
    for (int i = 0; i < n; i++)
        q[i] = p(q[i].x * breath, q[i].y * breath);
    d.shape(q, n, p(0, -0.25f), c.clay, c.clay);
    const float open = awake * (std::fmod(t, 5.3) < 0.16 ? 0.1f : 1.f);
    for (const float s : {-1.f, 1.f}) {
        disc(d, p(s * 0.16f, -0.06f), 0.10f * r, c.white, std::max(0.018f, 0.10f * open) * r);
        disc(d, p(s * 0.16f + 0.025f * wave(t, 7.3), -0.06f), 0.055f * r, c.ink, std::max(0.010f, 0.055f * open) * r);
    }
    for (int k = 0; k < 5; k++) {
        const float x = 0.20f - 0.02f * (float)k, y = -0.30f - 0.11f * (float)k;
        const Point e[3] = {p(-x, y), p(0, y - 0.05f), p(x, y)};
        thin(d, e, 3, 0.018f * r, c.ink);
    }
}

void fish(Drawing &d, const Pose &p, double t, const Paint &c, bool white)
{
    static const Point kBody[7] = {{-0.5f, 0}, {-0.2f, -0.17f}, {0.15f, -0.11f}, {0.32f, 0}, {0.15f, 0.11f}, {-0.2f, 0.17f}, {-0.5f, 0}};
    const uint32_t col = white ? c.white : c.clay;
    const float beat = 0.07f * wave(t, 0.5, p.at.y);
    Point q[40];
    const int n = curve(kBody, 7, 4, q, 40) - 1;
    for (int i = 0; i < n; i++)
        q[i] = p(-q[i].x, q[i].y);
    d.shape(q, n, p(0.05f, 0), col, col);
    const Point tail[4] = {p(-0.24f, 0), p(-0.5f, -0.18f + beat), p(-0.43f, beat), p(-0.5f, 0.18f + beat)};
    d.shape(tail, 4, p(-0.40f, 0.6f * beat), col, col);
    disc(d, p(0.33f, -0.03f), 0.035f * p.size, c.ink);
    if (p.size > 30) {
        const Point gill[3] = {p(0.22f, -0.12f), p(0.18f, 0), p(0.22f, 0.12f)};
        thin(d, gill, 3, 0.022f * p.size, c.ink);
    }
}

void arm(Drawing &d, Point foot, float high, float side, float curl, double t, const Paint &c)
{
    Point q[80];
    int n = 0;
    const float r = 0.20f * high, sway = 0.10f * high * wave(t, 5.2, foot.x);
    const Point mid{foot.x + side * 0.28f * high + sway, foot.y - high + r};
    for (int j = 0; j <= 24; j++) {         /* up, */
        const float g = (float)j / 24, e = smoothstep(g);
        q[n++] = {foot.x + (mid.x - side * r - foot.x) * e * e - side * 0.09f * high * std::sin(kPi * g) + 0.05f * high * g * wave(t - 0.5 * g, 2.6, foot.x), foot.y + (mid.y - foot.y) * g};
    }
    for (int j = 1; j <= 40; j++) {         /* and round */
        const float g = (float)j / 40, w = (side > 0 ? kPi : 0) + side * 2 * kPi * (0.55f + 0.95f * curl) * g, l = r * (1 - 0.82f * g);
        q[n++] = {mid.x + l * std::cos(w), mid.y + l * std::sin(w)};
    }
    taper(d, q, n, 0.12f * high, 0.022f * high, c.clay);
    for (int j = 4; j < n - 8; j += 5)
        disc(d, q[j], high * (0.017f - 0.008f * (float)j / (float)n), c.ink);
}

/* --- the borders ----------------------------------------------------------------------------------- */

void key(Drawing &d, Point from, Point to, float high, uint32_t c, float run)
{
    /* a line that goes in and out again: these pieces of it, on 8 by 7 */
    static const float kPiece[7][4] = {{0, 6, 8, 1}, {0.5f, 0, 1, 6.5f}, {0.5f, 0, 6.5f, 1}, {6, 0, 1, 4.6f}, {2.6f, 3.6f, 4.4f, 1}, {2.6f, 2, 1, 2.6f}, {2.6f, 2, 2.4f, 1}};
    const float dx = to.x - from.x, dy = to.y - from.y, l = std::hypot(dx, dy);
    if (l < 1 || high < 1)
        return;
    const int many = std::max(1, (int)std::lround(l / (high * 8 / 7)));
    const float each = l / (float)many, u = each / 8, v = high / 7, shift = (run - std::floor(run)) * each;
    const Point x{dx / l, dy / l}, y{x.y, -x.x};
    constexpr int kMost = 60;               /* units to a batch */
    static gfx::Tinted p[4 * 7 * kMost];
    static uint16_t t[6 * 7 * kMost];
    int n = 0, m = 0;
    const auto flush = [&] {
        if (n)
            d.surface(p, n, t, m);
        n = m = 0;
    };
    for (int i = run == 0 ? 0 : -1; i < many; i++) {
        for (const float *k : kPiece) {
            const float a = std::max(0.f, (float)i * each + shift + k[0] * u), b = std::min(l, (float)i * each + shift + (k[0] + k[2]) * u), e = high - k[1] * v, f = high - (k[1] + k[3]) * v;
            if (b <= a)
                continue;
            for (const Point q : {Point{a, e}, Point{b, e}, Point{b, f}, Point{a, f}})
                p[n++] = {from.x + x.x * q.x + y.x * q.y, from.y + x.y * q.x + y.y * q.y, c};
            for (const int w : {0, 1, 2, 0, 2, 3})
                t[m++] = (uint16_t)(n - 4 + w);
        }
        if (n > 4 * 7 * (kMost - 2))
            flush();
    }
    flush();
}

void waves(Drawing &d, Point from, Point to, float high, uint32_t c, float run, float rises)
{
    static const Point kWave[9] = {{0, 1}, {0.10f, 0.62f}, {0.34f, 0.18f}, {0.62f, 0.06f}, {0.88f, 0.26f}, {0.90f, 0.52f}, {0.70f, 0.62f}, {0.60f, 0.46f}, {0.72f, 0.38f}};
    const float dx = to.x - from.x, dy = to.y - from.y, l = std::hypot(dx, dy);
    if (l < 1 || high < 1 || rises <= 0.02f)
        return;
    const int many = std::max(1, (int)std::lround(l / (1.7f * high)));
    const float each = l / (float)many, shift = (run - std::floor(run)) * each;
    const Point x{dx / l, dy / l}, y{x.y, -x.x};
    Point form[33];
    const int n = curve(kWave, 9, 4, form, 33);
    for (int i = run == 0 ? 0 : -1; i < many; i++) {
        Point q[33];
        for (int j = 0; j < n; j++) {
            const float a = std::max(0.f, std::min(l, ((float)i + form[j].x) * each + shift)), b = rises * high * (1 - form[j].y);
            q[j] = {from.x + x.x * a + y.x * b, from.y + x.y * a + y.y * b};
        }
        taper(d, q, n, 0.34f * high * rises, 0.10f * high * rises, c);
    }
    const Point foot[2] = {{from.x + y.x * 0.08f * high, from.y + y.y * 0.08f * high}, {to.x + y.x * 0.08f * high, to.y + y.y * 0.08f * high}};
    thin(d, foot, 2, 0.18f * high, c);
}

void tongues(Drawing &d, Point from, Point to, float high, uint32_t c, uint32_t between)
{
    const float dx = to.x - from.x, dy = to.y - from.y, l = std::hypot(dx, dy);
    if (high < 1)
        return;
    const int many = std::max(1, (int)std::lround(l / (0.42f * high)));
    const float each = l / (float)many;
    const Point x{dx / std::max(1.f, l), dy / std::max(1.f, l)}, y{x.y, -x.x};
    for (int i = 0; i < many; i++) {
        const float a = ((float)i + 0.5f) * each, w = 0.34f * each;
        Point q[9];
        const auto at = [&](float u, float v) { return Point{from.x + x.x * (a + u) + y.x * v, from.y + x.y * (a + u) + y.y * v}; };
        q[0] = at(-w, high), q[1] = at(w, high);
        for (int k = 0; k <= 6; k++)
            q[2 + k] = at(w * std::cos(kPi * (float)k / 6), 0.30f * high * (1 - std::sin(kPi * (float)k / 6)));
        d.shape(q, 9, at(0, 0.6f * high), i % 2 ? between : c, i % 2 ? between : c);
    }
}

} // namespace attic
} // namespace ui
