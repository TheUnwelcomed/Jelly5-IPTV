/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_TIDES_V1: those too large to live there, who only go by, far out (tides.h). Each swims in its
 * own way: the whale with its tail up and down and a young one at its side, the ray with both wings, the
 * turtle as if it flew, the sunfish with one fin above and one below. The last of them is not in any
 * book of animals.
 */
#include "ui/tides.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>

namespace ui {

using gfx::Drawing;
using gfx::Inked;
using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

namespace {

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}
/* Up and down again, for t from 0 to 1; never below nothing. */
float over(float t) { return std::max(0.f, std::sin(kPi * t)); }
float turning(double now, double every) { return (float)(std::fmod(now / every, 1.0) * 2 * (double)kPi); }

/* Through all of k, softly. */
int smooth(const Point *k, int n, int each, Point *o)
{
    int m = 0;
    for (int i = 0; i + 1 < n; i++) {
        const Point a = k[std::max(0, i - 1)], b = k[i], c = k[i + 1], d = k[std::min(n - 1, i + 2)];
        for (int j = 0; j < each; j++) {
            const float t = (float)j / (float)each, t2 = t * t, t3 = t2 * t;
            const auto at = [&](float a, float b, float c, float d) { return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3); };
            o[m++] = {at(a.x, b.x, c.x, d.x), at(a.y, b.y, c.y, d.y)};
        }
    }
    o[m++] = k[n - 1];
    return m;
}

/* What draws one: filled, dark below and paler above with a thin light along its back, or (line) only
 * the lines of it. */
struct Hand {
    Drawing &d;
    uint32_t dark, pale, line;
    Point at;
    float side, l, tilt = 0;

    /* x: ahead, y: down, in its own lengths. */
    Point operator()(float x, float y) const
    {
        const float c = std::cos(tilt), s = std::sin(tilt);
        return {at.x + side * l * (x * c - y * s), at.y + l * (x * s + y * c)};
    }
    uint32_t rim(float a) const { return line ? alpha(line, a) : alpha(blend(pale, 0xffffffffu, 0.35f), a * (float)(pale >> 24) / 255); }

    void edge(const Point *p, int n, float w0, float w1, uint32_t c, bool soft = false) const
    {
        Inked q[96];
        n = std::min(n, 96);
        for (int i = 0; i < n; i++)
            q[i] = {p[i].x, p[i].y, std::max(0.7f, w0 + (w1 - w0) * (float)i / (float)std::max(1, n - 1)), c};
        d.line(q, n, false, soft);
    }
    /* All between two edges of n places each: `top` along the one, `foot` along the other. */
    void between(const Point *a, const Point *b, int n, uint32_t top, uint32_t foot) const
    {
        if (line)
            return;
        gfx::Tinted p[3 * 64];
        uint16_t t[12 * 64];
        n = std::min(n, 64);
        int m = 0;
        const uint32_t mid = blend(top, foot, 0.62f);
        for (int i = 0; i < n; i++) {
            p[3 * i] = {a[i].x, a[i].y, top}, p[3 * i + 1] = {0.55f * a[i].x + 0.45f * b[i].x, 0.55f * a[i].y + 0.45f * b[i].y, mid}, p[3 * i + 2] = {b[i].x, b[i].y, foot};
            if (i + 1 < n)
                for (int e = 0; e < 2; e++)
                    for (const int k : {3 * i + e, 3 * i + e + 1, 3 * i + e + 3, 3 * i + e + 1, 3 * i + e + 4, 3 * i + e + 3})
                        t[m++] = (uint16_t)k;
        }
        d.surface(p, 3 * n, t, m);
        edge(a, n, 1.6f, 1.6f, top), edge(b, n, 1.6f, 1.6f, foot);         /* (a surface has a hard edge) */
    }
    /* A fin: from a to its tip, and back to b; each side bowed out by so much of its length. */
    void fin(Point a, Point b, Point tip, float front, float back, uint32_t c, uint32_t end) const
    {
        constexpr int n = 13;
        Point p[n], q[n];
        const float dx = tip.x - (a.x + b.x) / 2, dy = tip.y - (a.y + b.y) / 2;
        Point out{dy, -dx};                 /* from b's side of it to a's */
        if (out.x * (a.x - b.x) + out.y * (a.y - b.y) < 0)
            out = {-dy, dx};
        for (int i = 0; i < n; i++) {
            const float t = (float)i / (n - 1), e = std::sin(kPi * std::pow(t, 0.8f));
            p[i] = {a.x + (tip.x - a.x) * t + front * e * out.x, a.y + (tip.y - a.y) * t + front * e * out.y};
            q[i] = {b.x + (tip.x - b.x) * t - back * e * out.x, b.y + (tip.y - b.y) * t - back * e * out.y};
        }
        if (line) {
            edge(p, n, 2.2f, 1.4f, line), edge(q, n, 1.6f, 1.4f, alpha(line, 0.7f));
            return;
        }
        gfx::Tinted s[2 * n];
        uint16_t t[6 * n];
        int m = 0;
        for (int i = 0; i < n; i++) {
            const uint32_t at = blend(c, end, (float)i / (n - 1));
            s[2 * i] = {p[i].x, p[i].y, at}, s[2 * i + 1] = {q[i].x, q[i].y, at};
            if (i + 1 < n)
                for (const int k : {0, 1, 3, 0, 3, 2})
                    t[m++] = (uint16_t)(2 * i + k);
        }
        d.surface(s, 2 * n, t, m);
        edge(p, n, 1.6f, 1.2f, blend(c, end, 0.3f)), edge(q, n, 1.6f, 1.2f, blend(c, end, 0.3f));
    }
    void dot(Point p, float r, uint32_t c) const { d.glow(p, r, r, c); }
    void eye(float x, float y, float r) const
    {
        dot((*this)(x, y), 1.9f * r * l, rim(0.55f));
        dot((*this)(x, y), 1.25f * r * l, line ? 0xff000000u : blend(dark, 0xff000000u, 0.6f) | 0xff000000u);
        dot((*this)(x + 0.3f * r, y - 0.35f * r), 0.45f * r * l, rim(0.9f));
    }
};

/* --- a whale, and maybe its young one -------------------------------------------------------------- */

void whale(const Hand &h, double now, bool young)
{
    const float w = turning(now, young ? 3.4 : 5.4);
    const auto in = [&](float x, float y) {     /* its back half goes up and down */
        const float s = 0.5f - x;
        return h(x, y + (0.012f + 0.034f * s * s) * std::sin(w - 2.6f * s));
    };
    static const Point kUp[11] = {{0.500f, 0.012f}, {0.465f, -0.016f}, {0.40f, -0.038f}, {0.30f, -0.062f}, {0.18f, -0.080f}, {0.05f, -0.086f}, {-0.08f, -0.078f}, {-0.20f, -0.058f}, {-0.32f, -0.036f}, {-0.42f, -0.018f}, {-0.480f, -0.013f}};
    static const Point kLow[11] = {{0.500f, 0.012f}, {0.465f, 0.044f}, {0.40f, 0.070f}, {0.30f, 0.092f}, {0.18f, 0.098f}, {0.05f, 0.086f}, {-0.08f, 0.064f}, {-0.20f, 0.043f}, {-0.32f, 0.026f}, {-0.42f, 0.014f}, {-0.480f, 0.011f}};
    /* the fin on its other side, and that half of its tail */
    const float row = 0.24f * std::sin(w * 1.0f + 0.7f), flap = std::cos(w - 2.7f);
    const auto flipper = [&](float x, float y, float turn, float long_, uint32_t c, uint32_t end) {
        const Point a = in(x + 0.030f, y), b = in(x - 0.030f, y + 0.006f), t = in(x + long_ * std::cos(turn), y + long_ * std::sin(turn));
        h.fin(a, b, t, 0.10f, 0.02f, c, end);
    };
    flipper(0.225f, 0.066f, 2.05f + row, 0.22f, blend(h.dark, h.pale, 0.5f), h.pale);
    const Point root = in(-0.470f, -0.002f), under = in(-0.474f, 0.004f);
    h.fin(root, in(-0.500f, 0.000f), in(-0.585f, -0.062f + 0.050f * flap), 0.14f, -0.06f, h.pale, h.pale);
    Point k[11], up[41], low[41];
    for (int i = 0; i < 11; i++)
        k[i] = in(kUp[i].x, kUp[i].y);
    const int n = smooth(k, 11, 4, up);
    for (int i = 0; i < 11; i++)
        k[i] = in(kLow[i].x, kLow[i].y);
    smooth(k, 11, 4, low);
    h.fin(in(-0.085f, -0.074f), in(-0.150f, -0.066f), in(-0.158f, -0.104f), 0.10f, -0.12f, h.pale, h.pale);
    h.between(up, low, n, h.pale, h.dark);
    h.edge(up, n, 2.2f, 1.2f, h.rim(0.55f));
    if (h.line)
        h.edge(low, n, 2.2f, 1.2f, h.line);
    /* its mouth, and the folds of its throat */
    const Point m[5] = {in(0.498f, 0.014f), in(0.455f, 0.018f), in(0.405f, 0.027f), in(0.370f, 0.040f), in(0.352f, 0.056f)};
    h.edge(m, 5, 2.4f, 1.2f, h.line ? alpha(h.line, 0.8f) : alpha(0xff000000u, 0.30f * (float)(h.dark >> 24) / 255));
    for (int i = 0; i < 7; i++) {
        const float f = 0.16f + 0.13f * (float)i;
        Point g[9];
        for (int j = 0; j < 9; j++) {
            const float t = (float)j / 8, x = 0.445f - 0.05f * f - (0.40f - 0.10f * f) * t, y0 = 0.020f + 0.060f * t, y1 = x > 0.3f ? 0.092f - 1.7f * (x - 0.3f) * (x - 0.3f) - 0.12f * (x - 0.3f) : 0.095f - 0.14f * (0.18f - x) * (0.18f - x);
            g[j] = in(x, y0 + (y1 - y0) * f);
        }
        h.edge(g, 9, 1.3f, 0.7f, h.rim(0.26f));
    }
    h.eye(0.352f, 0.018f, 0.0052f);
    for (int i = 0; i < 9; i++)             /* the knobs on its head */
        h.dot(in(0.475f - 0.020f * (float)i, -0.004f - 0.0050f * (float)i + 0.006f * noise((float)i * 3.1f)), 0.0052f * h.l, h.rim(0.35f));
    h.fin(under, in(-0.504f, 0.004f), in(-0.578f, 0.078f + 0.050f * flap), -0.06f, 0.14f, h.dark, blend(h.dark, h.pale, 0.4f));
    flipper(0.250f, 0.070f, 2.42f + row, 0.285f, h.dark, blend(h.dark, h.pale, 0.55f));
}

/* --- a manta ray ------------------------------------------------------------------------------------- */

void ray(const Hand &h, double now)
{
    const float w = turning(now, 4.6);
    /* s: -1 its far wing's tip .. 1 the near one's; c: 0 its front edge .. 1 its back one */
    const auto place = [&](float s, float c) {
        const float a = std::fabs(s), front = 0.24f - 0.05f * a - 0.24f * std::pow(a, 2.1f), back = -0.20f + 0.20f * std::pow(a, 0.75f) - 0.075f * a * a;
        const float high = 0.235f * std::pow(a, 1.6f) * std::sin(w - 1.5f * a - 0.35f * c) + 0.03f * a;
        return h(front + (back - front) * c, 0.33f * s * (1 - 0.16f * a) - high * (s < 0 ? 0.80f : 1.f));
    };
    constexpr int nx = 36, ny = 10;
    const auto out = [](int i) { return std::sin(kPi / 2 * (2 * (float)i / nx - 1)); };      /* (more of them towards the tips) */
    const auto wing = [&](int from, int to) {
        gfx::Tinted p[(nx + 1) * (ny + 1)];
        uint16_t t[6 * nx * ny];
        int m = 0;
        for (int i = from; i <= to; i++)
            for (int j = 0; j <= ny; j++) {
                const float s = out(i), c = (float)j / ny;
                const Point q = place(s, c);
                const float lit = 0.5f + 0.5f * std::cos(w - 1.5f * std::fabs(s) - 0.35f * c) * (s < 0 ? 0.9f : -0.9f) * std::fabs(s);
                const float patch = 0.42f * smoothstep(clamp01(1.5f - std::fabs(std::fabs(s) - 0.27f) / 0.10f)) * smoothstep(clamp01(1.5f - std::fabs(c - 0.27f - 0.25f * (std::fabs(s) - 0.27f)) / 0.12f));
                p[(i - from) * (ny + 1) + j] = {q.x, q.y, blend(blend(h.dark, h.pale, 0.15f + 0.70f * lit), h.rim(0.8f) | (h.dark & 0xff000000u), patch)};
                if (i < to && j < ny) {
                    const int o = (i - from) * (ny + 1) + j, k = ny + 1;
                    for (const int e : {o, o + 1, o + k, o + 1, o + k + 1, o + k})
                        t[m++] = (uint16_t)e;
                }
            }
        if (!h.line)
            h.d.surface(p, (to - from + 1) * (ny + 1), t, m);
        Point e[nx + 1], b[nx + 1];
        for (int i = from; i <= to; i++)
            e[i - from] = place(out(i), 0), b[i - from] = place(out(i), 1);
        h.edge(e, to - from + 1, 1.8f, 1.8f, h.rim(0.60f)), h.edge(b, to - from + 1, 1.6f, 1.6f, h.line ? h.line : blend(h.dark, h.pale, 0.4f));
    };
    Point tail[14];
    for (int i = 0; i < 14; i++) {
        const float t = (float)i / 13;
        tail[i] = h(-0.20f - 0.50f * t, 0.035f * t * std::sin(0.5f * w - 3 * t) + 0.05f * std::sin(w - 2) * t);
    }
    wing(0, nx / 2);
    h.edge(tail, 14, 0.016f * h.l, 1.0f, h.line ? h.line : h.dark);
    for (const float s : {-1.f, 1.f}) {     /* what it scoops with, rolled up */
        const Point k[4] = {place(0.13f * s, 0.02f), h(0.285f, 0.050f * s - 0.004f), h(0.335f, 0.052f * s + 0.006f), h(0.350f, 0.040f * s + 0.022f)};
        Point q[16];
        const int n = smooth(k, 4, 5, q);
        h.edge(q, n, 0.030f * h.l, 0.012f * h.l, h.line ? h.line : s < 0 ? h.pale : h.dark);
    }
    wing(nx / 2, nx);
    h.eye(0.236f, 0.074f, 0.0058f);
    for (int i = 0; i < 5; i++) {           /* its gills */
        const Point g[2] = {place(0.10f + 0.012f * (float)i, 0.24f + 0.050f * (float)i), place(0.19f - 0.006f * (float)i, 0.22f + 0.050f * (float)i)};
        h.edge(g, 2, 1.6f, 1.f, h.rim(0.28f));
    }
}

/* --- a turtle: it flies ------------------------------------------------------------------------------ */

void turtle(const Hand &of, double now)
{
    Hand h = of;
    const float w = turning(now, 3.6);
    h.tilt = 0.07f * std::sin(w - 0.9f);
    const auto paddle = [&](float x, float y, float turn, float long_, float wide, uint32_t c, uint32_t end) {
        const Point a = h(x + wide * std::sin(turn), y - wide * std::cos(turn)), b = h(x - wide * std::sin(turn), y + wide * std::cos(turn));
        const float t2 = turn + 0.42f;
        h.fin(a, b, h(x + long_ * (0.55f * std::cos(turn) + 0.45f * std::cos(t2)), y + long_ * (0.55f * std::sin(turn) + 0.45f * std::sin(t2))), 0.20f, -0.05f, c, end);
    };
    paddle(0.170f, -0.020f, 1.15f + 1.05f * std::sin(w + 0.12f), 0.34f, 0.045f, blend(h.dark, h.pale, 0.6f), h.pale);
    paddle(-0.250f, 0.030f, 2.75f + 0.30f * std::sin(w + 1.7f), 0.15f, 0.034f, blend(h.dark, h.pale, 0.6f), h.pale);
    /* neck and head */
    const float nod = 0.012f * std::sin(w - 0.4f);
    const Point nk0[4] = {h(0.20f, -0.060f), h(0.27f, -0.062f + nod), h(0.33f, -0.080f + nod), h(0.385f, -0.070f + nod)}, nk1[4] = {h(0.20f, 0.045f), h(0.27f, 0.020f + nod), h(0.33f, 0.012f + nod), h(0.385f, 0.004f + nod)};
    Point a[41], b[41];
    int n = smooth(nk0, 4, 5, a);
    smooth(nk1, 4, 5, b);
    h.between(a, b, n, h.pale, h.dark);
    Point head[18];
    for (int i = 0; i < 18; i++) {
        const float t = 2 * kPi * (float)i / 18, beak = 0.020f * std::pow(std::max(0.f, std::cos(t - 0.35f)), 5.f);
        head[i] = h(0.385f + (0.056f + beak) * std::cos(t), -0.034f + nod + 0.042f * std::sin(t));
    }
    if (h.line)
        h.edge(head, 18, 1.8f, 1.8f, h.line);
    else
        h.d.shape(head, 18, h(0.385f, -0.034f + nod), h.pale, h.dark);
    h.eye(0.408f, -0.044f + nod, 0.0080f);
    const Point beak[3] = {h(0.452f, -0.022f + nod), h(0.42f, -0.014f + nod), h(0.395f, -0.018f + nod)};
    h.edge(beak, 3, 1.4f, 0.8f, h.rim(0.4f));
    /* the shell */
    Point top[25], low[25];
    for (int i = 0; i < 25; i++) {
        const float t = (float)i / 24, x = 0.255f - 0.565f * t, s = over(std::pow(t, 0.86f));
        top[i] = h(x, -0.012f - 0.018f * std::min(1.f, 5 * (1 - t)) - 0.135f * std::pow(s, 0.75f)), low[i] = h(x, -0.004f + 0.008f * std::min(1.f, 5 * (1 - t)) + 0.075f * std::pow(s, 0.8f));
    }
    h.between(top, low, 25, h.pale, h.dark);
    h.edge(top, 25, 2.2f, 1.6f, h.rim(0.60f));
    if (h.line)
        h.edge(low, 25, 1.8f, 1.8f, h.line);
    Point rim[25];                          /* its plates: a row along the back, a row at the side, and an edge */
    for (int i = 0; i < 25; i++) {
        const float t = (float)i / 24, x = 0.245f - 0.545f * t;
        rim[i] = h(x, 0.010f + 0.018f * std::sin(kPi * t));
    }
    h.edge(rim, 25, 1.8f, 1.4f, h.rim(0.42f));
    for (int i = 0; i < 5; i++) {
        const float x = 0.150f - 0.100f * (float)i, s = std::pow(over(std::pow((0.255f - x) / 0.565f, 0.86f)), 0.75f), y0 = -0.030f - 0.135f * s;
        const Point p[4] = {h(x + 0.012f, y0 + 0.004f), h(x - 0.016f, y0 + 0.040f), h(x + 0.014f, y0 + 0.070f * s + 0.012f), h(x - 0.004f, 0.022f)};
        h.edge(p, 4, 1.7f, 1.2f, h.rim(0.36f));
        if (i < 4) {
            const Point q[3] = {h(x - 0.016f, y0 + 0.040f), h(x - 0.050f, y0 + 0.052f), h(x - 0.086f, y0 + 0.074f * s + 0.004f)};
            h.edge(q, 3, 1.5f, 1.2f, h.rim(0.30f));
        }
    }
    for (int i = 0; i < 10; i++) {
        const float x = 0.200f - 0.050f * (float)i;
        const Point p[2] = {h(x, 0.012f + 0.016f * std::sin(kPi * (0.25f - x) / 0.55f)), h(x - 0.006f, 0.040f + 0.030f * std::sin(kPi * (0.25f - x) / 0.55f))};
        h.edge(p, 2, 1.3f, 0.8f, h.rim(0.26f));
    }
    paddle(-0.265f, 0.034f, 2.55f + 0.34f * std::sin(w + 2.1f), 0.165f, 0.038f, h.dark, blend(h.dark, h.pale, 0.4f));
    paddle(0.155f, 0.030f, 1.30f + 1.10f * std::sin(w), 0.42f, 0.054f, h.dark, blend(h.dark, h.pale, 0.45f));
}

/* --- a sunfish: as good as only a head -------------------------------------------------------------- */

void sunfish(const Hand &h, double now)
{
    const float w = turning(now, 2.9), go = std::sin(w);
    for (const float up : {-1.f, 1.f})      /* both at once, to the same side */
        h.fin(h(0.030f, up * 0.190f), h(-0.150f, up * 0.170f), h(-0.150f - 0.110f * go, up * (0.500f - 0.030f * std::fabs(go))), up < 0 ? 0.05f : -0.02f, up < 0 ? -0.02f : 0.05f, up < 0 ? h.pale : h.dark, up < 0 ? h.pale : blend(h.dark, h.pale, 0.35f));
    Point top[33], low[33];
    for (int i = 0; i < 33; i++) {
        const float t = (float)i / 32, x = 0.330f - 0.560f * t, s = std::pow(over(std::pow(clamp01(t * 0.90f + 0.012f), 0.72f)), 0.62f);
        const float hem = t > 0.86f ? 0.012f * std::sin(30 * t) : 0.f;
        top[i] = h(x + hem - 0.020f * go * t * t, 0.010f - 0.215f * s), low[i] = h(x + hem - 0.020f * go * t * t, 0.010f + 0.225f * s);
    }
    h.between(top, low, 33, h.pale, h.dark);
    h.edge(top, 33, 2.4f, 1.6f, h.rim(0.60f)), h.edge(low, 33, 2.0f, 1.6f, h.rim(0.25f));
    Point back[9];                          /* where the tail would be: a frill */
    for (int i = 0; i < 9; i++) {
        const float t = (float)i / 8;
        back[i] = h(-0.196f - 0.012f * std::sin(kPi * t) - 0.020f * go, -0.108f + 0.236f * t);
    }
    h.edge(back, 9, 1.8f, 1.8f, h.rim(0.40f));
    for (int i = 0; i < 14; i++)            /* pale marks on its back */
        h.dot(h(0.17f - 0.30f * noise((float)i * 1.9f), -0.130f + 0.10f * noise((float)i * 4.3f)), (0.007f + 0.012f * noise((float)i * 2.7f)) * h.l, h.rim(0.28f));
    h.eye(0.222f, -0.022f, 0.0150f);
    const Point m[4] = {h(0.328f, 0.012f), h(0.340f, 0.020f), h(0.326f, 0.030f), h(0.308f, 0.028f)};
    h.edge(m, 4, 2.6f, 1.4f, h.rim(0.55f));
    const float beat = 0.45f * std::sin(turning(now, 0.8));
    h.fin(h(0.105f, 0.020f), h(0.095f, 0.062f), h(0.010f, 0.030f - 0.06f * beat), 0.22f, 0.22f, blend(h.dark, h.pale, 0.55f), h.pale);
}

/* --- a giant squid ------------------------------------------------------------------------------------- */

void squid(const Hand &h, double now)
{
    const float w = turning(now, 4.4), puff = 0.5f + 0.5f * std::sin(w);
    const auto spine = [&](float t) { return Point{0.36f - 0.52f * t, 0.012f * std::sin(w - 3 * t)}; };
    for (int i = 0; i < 10; i++) {          /* its arms, and two that are longer */
        const bool longer = i == 3 || i == 6;
        const float f = (float)i / 9 - 0.5f, reach = longer ? 0.66f : 0.27f + 0.05f * noise((float)i * 2.9f);
        Point p[20];
        for (int j = 0; j < 20; j++) {
            const float t = (float)j / 19;
            p[j] = h(-0.215f - reach * t, 0.085f * f + 0.10f * f * std::sin(kPi * std::min(1.f, 1.2f * t)) * (1.25f - 0.7f * puff) + 0.040f * t * std::sin(0.7f * w - 4.6f * t + 1.3f * (float)i));
        }
        const uint32_t c = h.line ? alpha(h.line, i % 2 ? 0.9f : 0.55f) : i % 2 ? h.dark : blend(h.dark, h.pale, 0.7f);
        h.edge(p, 20, (longer ? 0.012f : 0.020f) * h.l, 0.004f * h.l, c);
        if (longer) {                       /* they end in a paddle */
            const Point e[5] = {p[16], p[17], p[18], p[19], p[19]};
            Inked q[4];
            static const float wide[4] = {0.006f, 0.018f, 0.020f, 0.006f};
            for (int k = 0; k < 4; k++)
                q[k] = {e[k].x, e[k].y, wide[k] * h.l, c};
            h.d.line(q, 4);
        }
    }
    const float wave = 0.022f * std::sin(1.5f * w);
    for (const float up : {-1.f, 1.f})      /* the fins at its other end */
        h.fin(h(0.335f, up * 0.010f), h(0.110f, up * 0.052f), h(0.175f - 0.02f * up * wave * 10, up * (0.165f + wave)), up < 0 ? 0.10f : -0.16f, up < 0 ? -0.16f : 0.10f, up < 0 ? h.pale : h.dark, blend(h.dark, h.pale, 0.5f));
    Point top[29], low[29];
    for (int i = 0; i < 29; i++) {
        const float t = (float)i / 28;
        const Point m = spine(t);
        const float r = (0.066f + 0.012f * puff) * std::pow(over(std::min(0.62f, 0.62f * std::pow(t, 0.62f))), 0.9f) * (1 - 0.16f * smoothstep(clamp01((t - 0.8f) * 5)));
        top[i] = h(m.x, m.y - r), low[i] = h(m.x, m.y + r);
    }
    /* its head, with the largest eye there is */
    const Point hd0[4] = {h(-0.135f, -0.044f), h(-0.170f, -0.054f), h(-0.205f, -0.050f), h(-0.235f, -0.034f)}, hd1[4] = {h(-0.135f, 0.046f), h(-0.170f, 0.056f), h(-0.205f, 0.050f), h(-0.235f, 0.036f)};
    Point a[20], b[20];
    const int n = smooth(hd0, 4, 5, a);
    smooth(hd1, 4, 5, b);
    h.between(a, b, n, h.pale, h.dark);
    if (h.line)
        h.edge(a, n, 1.8f, 1.6f, h.line), h.edge(b, n, 1.8f, 1.6f, h.line);
    h.between(top, low, 29, h.pale, h.dark);
    h.edge(top, 29, 2.2f, 1.8f, h.rim(0.55f));
    if (h.line)
        h.edge(low, 29, 2.0f, 1.8f, h.line);
    h.eye(-0.186f, 0.004f, 0.0190f);
    for (int i = 0; i < 46; i++) {          /* colours run over it */
        const float t = noise((float)i * 1.7f), v = 2 * noise((float)i * 3.9f) - 1, lit = std::max(0.f, std::sin(9 * t - 1.6f * w + 2 * v));
        const Point m = spine(0.06f + 0.88f * t);
        h.dot(h(m.x, m.y + 0.055f * v * std::sin(kPi * (0.12f + 0.55f * t))), (0.004f + 0.005f * lit) * h.l, h.rim(0.10f + 0.42f * lit));
    }
}

/* --- a shoal: very many, and as good as one ----------------------------------------------------------- */

void herring(const Hand &h, double now, uint32_t own)
{
    const float turn = turning(now, 17), fast = turning(now, 1.1);
    for (int i = 0; i < 170; i++) {
        const float a = noise((float)i * 1.7f + (float)(own % 50)), c = noise((float)i * 3.1f), r = 0.10f + 0.90f * std::sqrt(c), g = 2 * kPi * a + turn * (1.f + (r < 0.6f ? 1.f : 0.f));
        const auto place = [&](float g) {
            const float bulge = 1 + 0.16f * std::sin(2 * g + turn) + 0.08f * std::sin(3 * g - 2 * turn);
            return Point{0.52f * r * bulge * std::cos(g), 0.235f * r * bulge * std::sin(g) + 0.045f * std::sin(2.2f * r * std::cos(g) * 3 + turn)};
        };
        const Point p = place(g), q = place(g + 0.05f);
        float dx = q.x - p.x, dy = q.y - p.y;
        const float l = std::max(1e-5f, std::hypot(dx, dy));
        dx /= l, dy /= l;
        /* they turn as one, and flash as they do */
        const float flash = std::pow(0.5f + 0.5f * std::sin(5.5f * p.x + 3 * p.y - 2 * turn), 6.f), s = (0.020f + 0.010f * noise((float)i * 5.3f)), near = 0.45f + 0.55f * noise((float)i * 7.9f);
        const uint32_t c0 = h.line ? alpha(h.line, 0.35f + 0.65f * flash) : blend(blend(h.pale, h.dark, near), h.rim(1), 0.85f * flash);
        const auto on = [&](float x, float y) { return h(p.x + s * (x * dx - y * dy), p.y + s * (x * dy + y * dx)); };
        const float beat = 0.16f * std::sin(fast + (float)i);
        const float w = s * h.l;
        const Point nose = on(0.62f, 0), chest = on(0.22f, 0), back = on(-0.25f, 0.4f * beat), root = on(-0.52f, beat);
        const Inked b[4] = {{nose.x, nose.y, 0.05f * w, c0}, {chest.x, chest.y, 0.30f * w, c0}, {back.x, back.y, 0.20f * w, c0}, {root.x, root.y, 0.05f * w, c0}};
        h.d.line(b, 4);
        const Point t0 = on(-0.80f, beat * 1.5f - 0.17f), t1 = on(-0.80f, beat * 1.5f + 0.17f);
        const Inked t[3] = {{t0.x, t0.y, 0.03f * w, c0}, {root.x, root.y, 0.09f * w, c0}, {t1.x, t1.y, 0.03f * w, c0}};
        h.d.line(t, 3);
    }
}

/* --- a whale shark, with those who follow it ------------------------------------------------------------ */

void shark(const Hand &h, double now)
{
    const float w = turning(now, 4.2);
    /* its tail goes from side to side: it is seen by how it shortens */
    const float sway = std::sin(w - 2.2f);
    const auto in = [&](float x, float y) { const float s = std::max(0.f, 0.25f - x); return h(x + 0.050f * s * s * sway, y + 0.004f * std::sin(w)); };
    static const Point kUp[10] = {{0.500f, 0.000f}, {0.485f, -0.022f}, {0.42f, -0.044f}, {0.30f, -0.064f}, {0.14f, -0.074f}, {-0.02f, -0.068f}, {-0.16f, -0.048f}, {-0.30f, -0.028f}, {-0.40f, -0.017f}, {-0.440f, -0.016f}};
    static const Point kLow[10] = {{0.500f, 0.000f}, {0.488f, 0.026f}, {0.42f, 0.050f}, {0.30f, 0.070f}, {0.14f, 0.076f}, {-0.02f, 0.060f}, {-0.16f, 0.038f}, {-0.30f, 0.021f}, {-0.40f, 0.012f}, {-0.440f, 0.010f}};
    const float turn = 1 - 0.22f * std::fabs(sway);
    h.fin(in(0.215f, 0.056f), in(0.150f, 0.064f), in(0.045f, 0.130f + 0.010f * std::sin(w)), 0.12f, -0.08f, blend(h.dark, h.pale, 0.6f), h.pale);
    h.fin(in(-0.405f, -0.014f), in(-0.448f, -0.004f), in(-0.448f - 0.125f * turn, -0.165f), 0.12f, -0.14f, h.pale, blend(h.dark, h.pale, 0.6f));
    h.fin(in(-0.405f, 0.010f), in(-0.445f, 0.002f), in(-0.445f - 0.055f * turn, 0.092f), -0.10f, 0.12f, h.dark, blend(h.dark, h.pale, 0.4f));
    h.fin(in(-0.005f, -0.064f), in(-0.110f, -0.052f), in(-0.120f, -0.152f), 0.14f, -0.12f, h.pale, h.pale);
    h.fin(in(-0.215f, -0.038f), in(-0.265f, -0.032f), in(-0.272f, -0.070f), 0.12f, -0.12f, h.pale, h.pale);
    h.fin(in(-0.175f, 0.034f), in(-0.225f, 0.028f), in(-0.240f, 0.066f), 0.10f, -0.08f, h.dark, h.dark);
    Point k[10], up[37], low[37];
    for (int i = 0; i < 10; i++)
        k[i] = in(kUp[i].x, kUp[i].y);
    const int n = smooth(k, 10, 4, up);
    for (int i = 0; i < 10; i++)
        k[i] = in(kLow[i].x, kLow[i].y);
    smooth(k, 10, 4, low);
    h.between(up, low, n, h.pale, h.dark);
    h.edge(up, n, 2.2f, 1.4f, h.rim(0.55f));
    if (h.line)
        h.edge(low, n, 2.0f, 1.4f, h.line);
    for (int r = 0; r < 3; r++) {           /* ridges along its side */
        Point p[12];
        for (int i = 0; i < 12; i++) {
            const float t = (float)i / 11;
            p[i] = in(0.36f - 0.72f * t, (-0.040f + 0.022f * (float)r) * (1 - 0.65f * t));
        }
        h.edge(p, 12, 1.5f, 0.8f, h.rim(0.28f));
    }
    for (int i = 0; i < 26; i++)            /* and stars in rows, as on a chessboard */
        for (int j = 0; j < 5; j++) {
            const float x = 0.455f - 0.031f * (float)i, high = 0.066f * std::pow(over(clamp01((0.53f - x) / 1.12f)), 0.7f) * (x < 0 ? 1 + 0.9f * x : 1.f);
            h.dot(in(x + (j & 1 ? 0.014f : 0.f), -high * 0.86f + high * 0.30f * (float)j), (0.0062f - 0.0040f * clamp01(-x * 2)) * h.l * (0.8f + 0.4f * noise((float)(i * 5 + j))), h.rim(0.62f));
        }
    for (int i = 0; i < 5; i++) {
        const Point g[2] = {in(0.285f - 0.017f * (float)i, -0.022f), in(0.279f - 0.017f * (float)i, 0.026f)};
        h.edge(g, 2, 1.8f, 1.2f, h.rim(0.34f));
    }
    const Point m[4] = {in(0.499f, 0.004f), in(0.480f, 0.012f), in(0.452f, 0.014f), in(0.436f, 0.010f)};
    h.edge(m, 4, 2.2f, 1.2f, h.rim(0.45f));
    h.eye(0.430f, 0.000f, 0.0058f);
    h.fin(in(0.250f, 0.060f), in(0.170f, 0.070f), in(0.060f, 0.185f + 0.014f * std::sin(w + 0.4f)), 0.14f, -0.10f, h.dark, blend(h.dark, h.pale, 0.5f));
    for (int i = 0; i < 7; i++) {           /* small ones under it, who think that it is theirs */
        const float x = 0.30f - 0.09f * (float)i + 0.018f * drift(now * 0.5, 4300 + (uint32_t)i), y = 0.120f + 0.030f * noise((float)i * 2.1f) + 0.010f * drift(now * 0.7, 4320 + (uint32_t)i), beat = 0.003f * std::sin(turning(now, 0.4) + (float)i);
        const Point a = in(x + 0.016f, y), b = in(x, y), c = in(x - 0.018f, y + beat), e = in(x - 0.026f, y + 2 * beat);
        const uint32_t col = h.line ? h.line : h.dark;
        const Inked q[4] = {{a.x, a.y, 1, col}, {b.x, b.y, 0.0085f * h.l, col}, {c.x, c.y, 0.002f * h.l, col}, {e.x, e.y, 0.008f * h.l, col}};
        h.d.line(q, 4);
    }
}

/* --- an oarfish: the one they took for a serpent -------------------------------------------------------- */

void oarfish(const Hand &h, double now)
{
    const float w = turning(now, 3.0);
    constexpr int n = 60;
    Point mid[n], up[n], low[n];
    const auto line = [&](float t) { return Point{0.5f - t, 0.055f * std::sin(7.5f * t - w) * smoothstep(clamp01(t * 3)) * (0.7f + 0.5f * t) + 0.030f * std::sin(2.6f * t - 0.4f * w)}; };
    for (int i = 0; i < n; i++) {
        const float t = (float)i / (n - 1);
        const Point m = line(t), e = line(std::min(1.f, t + 0.01f)), s = line(std::max(0.f, t - 0.01f));
        const float dx = e.x - s.x, dy = e.y - s.y, d = std::max(1e-5f, std::hypot(dx, dy)), r = 0.026f * std::pow(clamp01(t * 16 + 0.06f), 0.6f) * (1 - 0.86f * std::pow(t, 1.8f));
        mid[i] = h(m.x, m.y), up[i] = h(m.x - r * dy / d, m.y + r * dx / d), low[i] = h(m.x + r * dy / d, m.y - r * dx / d);
    }
    /* a red fin along all of its back, that ripples, and plumes on its head */
    const uint32_t red = h.line ? h.line : (blend(h.pale, 0xffff4a3cu, 0.62f) & 0x00ffffffu) | (h.pale & 0xff000000u);
    for (int i = 1; i < n - 2; i++) {
        const float t = (float)i / (n - 1), high = 0.022f * (1 - 0.5f * t) * (0.8f + 0.3f * std::sin(26 * t - 3 * w));
        const Point a = up[i], b{a.x - h.side * 0.012f * h.l, a.y - high * h.l};
        const Point e[2] = {a, b};
        h.edge(e, 2, 2.6f, 1.0f, alpha(red, 0.75f * (float)(red >> 24) / 255));
    }
    for (int i = 0; i < 6; i++) {
        Point p[12];
        const float lean = 0.35f + 0.17f * (float)i;
        for (int j = 0; j < 12; j++) {
            const float t = (float)j / 11;
            p[j] = h(0.488f - 0.010f * (float)i - 0.105f * t * lean - 0.03f * t * t, -0.018f - 0.120f * t * (1 - 0.10f * (float)i) + 0.012f * t * std::sin(w - 3 * t + (float)i));
        }
        h.edge(p, 12, 2.4f, 1.0f, red);
        h.dot(p[11], 0.0075f * h.l, red);
    }
    h.between(up, low, n, h.rim(0.85f) | (h.pale & 0xff000000u), h.pale);
    if (h.line)
        h.edge(up, n, 1.8f, 1.4f, h.line), h.edge(low, n, 1.8f, 1.4f, h.line);
    for (int i = 4; i < n - 6; i += 2)
        h.dot({mid[i].x, mid[i].y + 0.004f * h.l * (float)(i % 4 - 1)}, 0.0052f * h.l * (1 - 0.6f * (float)i / n), h.line ? alpha(h.line, 0.6f) : h.dark);
    for (const float s : {0.f, 1.f}) {      /* and the two oars */
        Point p[14];
        for (int j = 0; j < 14; j++) {
            const float t = (float)j / 13;
            p[j] = h(0.452f - 0.20f * t - 0.04f * s, 0.022f + 0.105f * t + 0.020f * t * std::sin(w * 0.8f - 2 * t + 2 * s));
        }
        h.edge(p, 14, 1.6f, 1.2f, red);
        h.dot(p[13], 0.0105f * h.l, red);
    }
    const Point e = line(0.030f);
    h.eye(e.x, e.y - 0.004f, 0.0090f);
}

/* --- one of the horses that drew Poseidon's chariot: before a horse, behind a fish ----------------------- */

void sea_horse(const Hand &h, double now)
{
    const float w = turning(now, 1.7), slow = turning(now, 5.1), bob = 0.016f * std::sin(w);
    const auto in = [&](float x, float y) { return h(x, y + bob * (x > -0.1f ? 1.f : 0.4f)); };
    const uint32_t gold = h.line ? h.line : (blend(h.pale, 0xffffb848u, 0.58f) & 0x00ffffffu) | (h.pale & 0xff000000u), deep = h.line ? h.line : (blend(h.dark, 0xff6a3a10u, 0.42f) & 0x00ffffffu) | (h.dark & 0xff000000u);
    Hand g = h;
    g.pale = gold, g.dark = deep;
    /* a limb: shoulder, knee, fetlock, hoof; it reaches out, and is bent as it comes back */
    const auto leg = [&](float x, float y, float at, uint32_t c) {
        const float a = 0.62f + 0.55f * std::sin(at), fold = 0.45f + 0.95f * clamp01(0.5f + 0.75f * std::cos(at)), b = a - fold, e = b - 0.55f * fold;
        const Point s{x, y}, kn{s.x + 0.150f * std::sin(a), s.y + 0.135f * std::cos(a)}, f{kn.x + 0.120f * std::sin(b), kn.y + 0.115f * std::cos(b)}, t{f.x + 0.042f * std::sin(e + 0.5f), f.y + 0.040f * std::cos(e + 0.5f)};
        const Point k[4] = {in(s.x, s.y), in(kn.x, kn.y), in(f.x, f.y), in(t.x, t.y)};
        static const float wide[4] = {0.096f, 0.040f, 0.022f, 0.030f};
        Point o[22];
        const int n = smooth(k, 4, 7, o);
        Inked q[22];
        for (int i = 0; i < n; i++) {
            const float at = 3 * (float)i / (float)(n - 1);
            const int m = std::min(2, (int)at);
            q[i] = {o[i].x, o[i].y, h.l * (wide[m] + (wide[m + 1] - wide[m]) * smoothstep(at - (float)m)), c};
        }
        if (h.line)
            for (Inked &p : q)
                p.width = 2, p.color = h.line;
        h.d.line(q, n);
        if (!h.line)
            h.dot(k[0], 0.060f * h.l, c), h.dot(k[1], 0.024f * h.l, c);
        const Point hoof[4] = {in(t.x - 0.020f, t.y - 0.008f), in(t.x + 0.018f, t.y - 0.012f), in(t.x + 0.030f, t.y + 0.022f), in(t.x - 0.022f, t.y + 0.024f)};
        if (!h.line)
            h.d.shape(hoof, 4, in(t.x, t.y + 0.006f), blend(c, 0xff000000u, 0.45f) | 0xff000000u, blend(c, 0xff000000u, 0.45f) | 0xff000000u);
        for (int i = 0; i < 4; i++) {       /* with a fin at the heel */
            const Point e[3] = {k[2], in(f.x - 0.034f, f.y - 0.010f + 0.012f * (float)i), in(f.x - 0.074f + 0.008f * (float)i, f.y - 0.034f + 0.024f * (float)i)};
            h.edge(e, 3, 3.0f, 1.f, h.line ? alpha(h.line, 0.6f) : gold);
        }
    };
    leg(0.135f, 0.010f, w + 2.4f, blend(deep, gold, 0.55f));
    /* what is a fish of it */
    constexpr int n = 45;
    static const Point kSpine[9] = {{0.170f, 0.000f}, {0.060f, -0.004f}, {-0.060f, 0.014f}, {-0.170f, 0.052f}, {-0.285f, 0.082f}, {-0.400f, 0.056f}, {-0.478f, -0.016f}, {-0.518f, -0.090f}, {-0.575f, -0.140f}};
    static const float kWide[9] = {0.080f, 0.096f, 0.088f, 0.072f, 0.054f, 0.040f, 0.029f, 0.021f, 0.014f};
    Point k[9], s[n], a[n], b[n];
    for (int i = 0; i < 9; i++) {
        const float t = (float)i / 8;
        k[i] = {kSpine[i].x, kSpine[i].y + 0.030f * t * t * std::sin(slow - 3 * t)};
    }
    const int m = smooth(k, 9, 5, s);
    for (int i = 0; i < m; i++) {
        const Point p = s[std::max(0, i - 1)], q = s[std::min(m - 1, i + 1)];
        const float dx = q.x - p.x, dy = q.y - p.y, d = std::max(1e-5f, std::hypot(dx, dy)), at = 8 * (float)i / (float)(m - 1);
        const int e = std::min(7, (int)at);
        const float r = kWide[e] + (kWide[e + 1] - kWide[e]) * (at - (float)e);
        a[i] = in(s[i].x - r * dy / d, s[i].y + r * dx / d), b[i] = in(s[i].x + r * dy / d, s[i].y - r * dx / d);
    }
    for (int i = 8; i < m - 3; i += 2) {    /* a comb down its back */
        const float t = (float)i / (float)m;
        const Point q{a[i].x + (a[i].x - b[i].x) * (0.32f + 0.10f * std::sin(w - 9 * t)) - h.side * 0.018f * h.l * (1 - t), a[i].y + (a[i].y - b[i].y) * 0.34f};
        const Point e[2] = {a[i], q};
        h.edge(e, 2, 0.018f * h.l * (1 - 0.6f * t), 1.0f, h.line ? alpha(h.line, 0.6f) : gold);
    }
    {
        const Point end = s[m - 1], before = s[m - 5];
        const float to = std::atan2(end.y - before.y, end.x - before.x) + 0.25f * std::sin(slow);
        for (const float o : {-1.f, 1.f})
            g.fin(in(end.x, end.y), in(end.x + 0.012f, end.y + 0.012f * o), in(end.x + 0.145f * std::cos(to + 0.72f * o), end.y + 0.145f * std::sin(to + 0.72f * o)), 0.16f * o, -0.12f * o, gold, blend(gold, deep, 0.4f));
    }
    g.between(a, b, m, gold, deep);
    if (h.line)
        h.edge(a, m, 1.8f, 1.4f, h.line), h.edge(b, m, 1.8f, 1.4f, h.line);
    for (int i = 9; i < m - 2; i += 2)      /* its scales */
        for (int j = 0; j < 3; j++) {
            const float v = 0.22f + 0.28f * (float)j;
            const Point c{a[i].x + (b[i].x - a[i].x) * v, a[i].y + (b[i].y - a[i].y) * v};
            const float r = 0.011f * h.l * (1.15f - (float)i / (float)m);
            const Point q[3] = {{c.x, c.y - r}, {c.x + h.side * r, c.y}, {c.x, c.y + r}};
            h.edge(q, 3, 1.4f, 1.4f, g.rim(0.42f));
        }
    /* neck and head */
    const float nod = 0.020f * std::sin(w - 0.6f);
    const Point n0[5] = {{0.075f, -0.075f}, {0.150f, -0.150f}, {0.205f, -0.235f}, {0.250f, -0.300f + nod}, {0.285f, -0.318f + nod}}, n1[5] = {{0.215f, 0.070f}, {0.262f, -0.020f}, {0.285f, -0.115f}, {0.302f, -0.190f + nod}, {0.318f, -0.222f + nod}};
    Point q0[5], q1[5], na[24], nb[24];
    for (int i = 0; i < 5; i++)
        q0[i] = in(n0[i].x, n0[i].y), q1[i] = in(n1[i].x, n1[i].y);
    const int nn = smooth(q0, 5, 5, na);
    smooth(q1, 5, 5, nb);
    for (int i = 1; i < nn; i += 1) {       /* the mane: it is weed, or fins, or both */
        Point p[9];
        const float t = (float)i / (float)nn;
        for (int j = 0; j < 9; j++) {
            const float u = (float)j / 8;
            p[j] = {na[i].x - h.side * h.l * (0.135f * u * (0.75f + 0.4f * t)), na[i].y - h.l * (0.040f * std::sin(kPi * u) - 0.050f * u * u + 0.020f * u * std::sin(w - 3 * u + 7 * t))};
        }
        h.edge(p, 9, 0.013f * h.l, 1.0f, h.line ? alpha(h.line, 0.55f) : blend(gold, deep, 0.35f * (float)(i % 3)));
    }
    g.between(na, nb, nn, gold, deep);
    if (h.line)
        h.edge(na, nn, 1.8f, 1.6f, h.line), h.edge(nb, nn, 1.8f, 1.6f, h.line);
    const Point h0[6] = {{0.262f, -0.300f + nod}, {0.300f, -0.330f + nod}, {0.345f, -0.312f + nod}, {0.395f, -0.268f + nod}, {0.432f, -0.232f + nod}, {0.446f, -0.206f + nod}}, h1[6] = {{0.300f, -0.215f + nod}, {0.325f, -0.208f + nod}, {0.352f, -0.222f + nod}, {0.385f, -0.208f + nod}, {0.412f, -0.186f + nod}, {0.436f, -0.186f + nod}};
    Point r0[6], r1[6], ha[32], hb[32];
    for (int i = 0; i < 6; i++)
        r0[i] = in(h0[i].x, h0[i].y), r1[i] = in(h1[i].x, h1[i].y);
    const int hn = smooth(r0, 6, 5, ha);
    smooth(r1, 6, 5, hb);
    for (const float e : {0.f, 1.f})        /* ears */
        g.fin(in(0.282f - 0.016f * e, -0.315f + nod), in(0.304f - 0.016f * e, -0.326f + nod), in(0.284f - 0.030f * e, -0.385f + nod), 0.10f, 0.10f, e > 0 ? gold : blend(gold, deep, 0.4f), gold);
    g.between(ha, hb, hn, gold, deep);
    if (h.line)
        h.edge(ha, hn, 1.8f, 1.6f, h.line), h.edge(hb, hn, 1.8f, 1.6f, h.line);
    h.edge(ha, hn, 2.0f, 1.4f, g.rim(0.55f)), h.edge(na, nn, 2.0f, 1.4f, g.rim(0.45f));
    g.eye(0.335f, -0.284f + nod, 0.0085f);
    h.dot(in(0.432f, -0.210f + nod), 0.0058f * h.l, blend(h.dark, 0xff000000u, 0.5f));
    const Point bit[4] = {in(0.428f, -0.190f + nod), in(0.395f, -0.232f + nod), in(0.345f, -0.258f + nod), in(0.292f, -0.262f + nod)};
    h.edge(bit, 4, 2.2f, 2.2f, g.rim(0.70f));
    leg(0.165f, 0.015f, w, h.line ? h.line : blend(deep, gold, 0.15f));
    /* a wing at its shoulder, as a fin is */
    for (int i = 0; i < 7; i++) {
        const float t = (float)i / 6, a1 = 2.55f + 0.95f * t + 0.16f * std::sin(w - 1.2f * t), l1 = 0.215f - 0.075f * t;
        g.fin(in(0.115f + 0.010f * t, -0.012f + 0.012f * t), in(0.105f + 0.010f * t, 0.004f + 0.012f * t), in(0.110f + l1 * std::cos(a1), -0.008f - l1 * std::sin(a1) * 0.80f), 0.05f, 0.05f, blend(gold, deep, 0.10f + 0.10f * (float)(i % 2)), blend(gold, h.rim(1) | (gold & 0xff000000u), 0.3f));
    }
}

} // namespace

void draw_passing(Drawing &d, const Tides::Passing &p, const gfx::Rect &room, uint32_t dark, uint32_t pale, double now, uint32_t line)
{
    using P = Tides::Passing;
    if (p.what <= P::Nobody || p.what >= P::Whats)
        return;
    dark |= 0xff000000u, pale |= 0xff000000u;      /* (one part of it lies over another) */
    static const float large[P::Whats] = {0, 640, 430, 360, 360, 660, 560, 620, 640, 460};
    const float l = large[p.what] * (0.82f + 0.4f * noise((float)(p.own % 4096) * 0.37f));
    const float far = room.w / 2 + 0.75f * l, x = room.x + room.w / 2 + p.side * far * (2 * p.go - 1), y = room.y + room.h * (0.16f + 0.62f * p.deep) - 0.05f * room.h * std::sin(kPi * p.go) + 14 * drift(now * 0.2, 4200);
    const Hand h{d, dark, pale, line, {x, y}, p.side, l, 0.05f * drift(now * 0.13, 4201)};
    switch (p.what) {
    case P::Whale:
        if (noise((float)(p.own % 777) * 0.91f) < 0.45f) {     /* with a young one, a little behind and below */
            const float go = 0.10f * l * drift(now * 0.11, 4203);
            const Hand y0{d, blend(dark, pale, 0.12f), pale, line, {x - p.side * (0.16f * l) + go, y + 0.24f * l + 10 * drift(now * 0.3, 4204)}, p.side, 0.44f * l, 0.06f * drift(now * 0.17, 4205)};
            whale(y0, now, true);
        }
        whale(h, now, false);
        break;
    case P::Ray: ray(h, now); break;
    case P::Turtle: turtle(h, now); break;
    case P::Sunfish: sunfish(h, now); break;
    case P::Squid: squid(h, now); break;
    case P::Herring: herring(h, now, p.own); break;
    case P::Shark: shark(h, now); break;
    case P::Oarfish: oarfish(h, now); break;
    case P::SeaHorse: sea_horse(h, now); break;
    default: break;
    }
}

} // namespace ui
