/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: station.h has what this is.
 */
#include "ui/station.h"
#include "gfx/gfx_vector.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/small_console.h"
#include "ui/world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace ui {
namespace {

using gfx::Drawing;
using gfx::Inked;
using gfx::Point;
using jelly::kPi;

constexpr float kW = gfx::W, kH = gfx::H, kU = 1.08f;
constexpr float kSpare = 60;            /* it goes on so far past the screen's sides */

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}

/* Where a drawing's own points are on the screen. */
struct Place {
    float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;
    Point operator()(float x, float y) const { return {a * x + c * y + e, b * x + d * y + f}; }
    Place moved(float x, float y) const { return {a, b, c, d, a * x + c * y + e, b * x + d * y + f}; }
    Place turned(float w) const
    {
        const float s = std::sin(w), k = std::cos(w);
        return {a * k + c * s, b * k + d * s, c * k - a * s, d * k - b * s, e, f};
    }
    Place scaled(float x, float y) const { return {a * x, b * x, c * y, d * y, e, f}; }
};

/* Lines into a drawing, by such a place. */
struct Pen {
    Drawing &on;
    Place at;
    std::vector<Point> p;

    Pen &move(float x, float y)
    {
        p.assign(1, at(x, y));
        return *this;
    }
    Pen &to(float x, float y)
    {
        p.push_back(at(x, y));
        return *this;
    }
    Pen &curve(float x1, float y1, float x2, float y2, float x3, float y3, int n = 12)
    {
        const Point a = p.back(), b = at(x1, y1), c = at(x2, y2), d = at(x3, y3);
        for (int i = 1; i <= n; i++) {
            const float t = (float)i / (float)n, u = 1 - t, k0 = u * u * u, k1 = 3 * u * u * t, k2 = 3 * u * t * t, k3 = t * t * t;
            p.push_back({a.x * k0 + b.x * k1 + c.x * k2 + d.x * k3, a.y * k0 + b.y * k1 + c.y * k2 + d.y * k3});
        }
        return *this;
    }
    Pen &bend(float x1, float y1, float x2, float y2, int n = 10)       /* with one point in between */
    {
        const Point a = p.back(), b = at(x1, y1), c = at(x2, y2);
        for (int i = 1; i <= n; i++) {
            const float t = (float)i / (float)n, u = 1 - t;
            p.push_back({a.x * u * u + 2 * b.x * u * t + c.x * t * t, a.y * u * u + 2 * b.y * u * t + c.y * t * t});
        }
        return *this;
    }
    Pen &round(float x, float y, float rx, float ry, float from = 0, float to_ = 2 * kPi, int n = 28)
    {
        p.clear();
        for (int i = 0; i <= n; i++) {
            const float w = from + (to_ - from) * (float)i / (float)n;
            p.push_back(at(x + rx * std::cos(w), y + ry * std::sin(w)));
        }
        return *this;
    }
    Pen &box(float x, float y, float w, float h, float r)
    {
        p.clear();
        const float cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
        for (int k = 0; k < 4; k++)
            for (int i = 0; i <= 4; i++) {
                const float a = -kPi / 2 + kPi / 2 * ((float)k + (float)i / 4);
                p.push_back(at(cx[k] + r * std::cos(a), cy[k] + r * std::sin(a)));
            }
        return *this;
    }
    void stroke(float width, uint32_t c, bool closed = false, bool soft = false)
    {
        std::vector<Inked> q;
        for (const Point &o : p)
            q.push_back({o.x, o.y, width, c});
        if (closed && q.size() > 2 && std::hypot(q.front().x - q.back().x, q.front().y - q.back().y) < 0.01f)
            q.pop_back();
        for (size_t i = 0; i + 1 < q.size(); i += gfx::kMeshPoints - 1) {
            const int n = (int)std::min(q.size() - i, (size_t)gfx::kMeshPoints);
            on.line(q.data() + i, n, closed && q.size() <= (size_t)gfx::kMeshPoints, soft);
        }
        p.clear();
    }
    void fill(uint32_t top, uint32_t bottom, bool keep = false)
    {
        Point mid{0, 0};
        for (const Point &o : p)
            mid.x += o.x / (float)p.size(), mid.y += o.y / (float)p.size();
        on.shape(p.data(), (int)p.size(), mid, top, bottom);
        if (!keep)
            p.clear();
    }
    void line(float x0, float y0, float x1, float y1, float width, uint32_t c) { move(x0, y0).to(x1, y1).stroke(width, c); }
};

/* Light about a place, thinning out evenly: finer than gfx::glow, for what is as large as the screen. */
void radiance(Drawing &d, Point c, float rx, float ry, uint32_t color, float k1 = 0.45f)
{
    constexpr int kRound = 56, kRings = 5;
    static const float far[kRings] = {0.18f, 0.38f, 0.6f, 0.8f, 1.f};
    const float much[kRings] = {0.82f, k1, k1 * 0.48f, k1 * 0.15f, 0};
    gfx::Tinted p[kRound * kRings + 1];
    uint16_t t[3 * kRound * (2 * kRings - 1)];
    int m = 0;
    p[0] = {c.x, c.y, color};
    for (int j = 0; j < kRings; j++)
        for (int i = 0; i < kRound; i++) {
            const float w = 2 * kPi * (float)i / kRound;
            p[1 + j * kRound + i] = {c.x + rx * far[j] * std::cos(w), c.y + ry * far[j] * std::sin(w), alpha(color, much[j])};
            const int a = 1 + j * kRound + i, b = 1 + j * kRound + (i + 1) % kRound;
            if (!j) {
                t[m++] = 0, t[m++] = (uint16_t)a, t[m++] = (uint16_t)b;
            } else {
                t[m++] = (uint16_t)(a - kRound), t[m++] = (uint16_t)a, t[m++] = (uint16_t)b;
                t[m++] = (uint16_t)(a - kRound), t[m++] = (uint16_t)b, t[m++] = (uint16_t)(b - kRound);
            }
        }
    d.surface(p, 1 + kRound * kRings, t, m);
}

/* A mast on its foot at (x, y): h high, w wide down there. The place of a share of its height. */
struct Mast {
    float x, y, h, lean;
    Point operator()(float f) const { return {x + h * f * std::sin(lean), y - h * f * std::cos(lean)}; }
};

Mast mast(Drawing &d, float x, float y, float h, float w, float lean, uint32_t c, float line, bool guyed)
{
    Pen pen{d, Place().moved(x, y).turned(lean), {}};
    const float top = guyed ? 0.86f : 0.15f;
    const auto wide = [&](float f) { return w * (1 - f * (1 - top)) / 2; };
    pen.line(-wide(0), 6, -wide(1), -h, line * 1.5f, c);
    pen.line(wide(0), 6, wide(1), -h, line * 1.5f, c);
    for (float f = 0; f < 0.999f;) {
        const float e = std::min(1.f, f + (guyed ? w * 1.1f / h : std::max(0.05f, 0.16f * (1 - f * 0.82f))));
        pen.line(-wide(f), -h * f, wide(e), -h * e, line * 0.8f, c);
        pen.line(wide(f), -h * f, -wide(e), -h * e, line * 0.8f, c);
        pen.line(-wide(e), -h * e, wide(e), -h * e, line * 0.8f, c);
        f = e;
    }
    if (!guyed) {      /* its platforms, with drums on them, and a ladder up the middle */
        for (const float f : {0.46f, 0.7f}) {
            pen.line(-wide(f) * 2.1f, -h * f, wide(f) * 2.1f, -h * f, line * 2, c);
            pen.line(-wide(f) * 2.1f, -h * f - w * 0.1f, wide(f) * 2.1f, -h * f - w * 0.1f, line * 0.6f, c);
        }
        for (const auto &v : {std::array<float, 3>{0.5f, -1, 0.1f}, {0.54f, 1, 0.075f}, {0.74f, 1, 0.065f}, {0.77f, -1, 0.055f}})
            pen.round(v[1] * wide(v[0]) * 2, -h * v[0], v[2] * w * 0.62f, v[2] * w, 0, 2 * kPi, 18), pen.p.pop_back(), pen.fill(c, c);
        pen.line(-w * 0.02f, 0, -w * 0.02f, -h, line * 0.5f, c);
        pen.line(w * 0.02f, 0, w * 0.02f, -h, line * 0.5f, c);
    }
    pen.line(0, -h, 0, -h * 1.12f, line * 1.2f, c);
    for (const auto &v : {std::array<float, 2>{1.05f, 0.1f}, {1.075f, 0.075f}, {1.1f, 0.05f}})
        pen.line(-w * v[1], -h * v[0], w * v[1], -h * v[0], line * 1.2f, c);
    return {x, y, h, lean};
}

/* A bowl on its stand. */
void dish(Drawing &d, float x, float y, float r, float tilt, uint32_t c, float line)
{
    Pen pen{d, Place().moved(x, y), {}};
    pen.move(-r * 0.42f, r * 1.2f).to(0, 0).to(r * 0.42f, r * 1.2f).stroke(line * 2.2f, c);
    pen.line(-r * 0.24f, r * 0.6f, r * 0.24f, r * 0.6f, line * 2.2f, c);
    pen.line(-r * 0.33f, r * 0.92f, r * 0.2f, r * 0.56f, line * 2.2f, c);
    pen.at = pen.at.turned(tilt);
    /* the bowl between its two curves, piece by piece */
    constexpr int n = 14;
    gfx::Tinted q[2 * (n + 1)];
    uint16_t t[6 * n];
    int m = 0;
    for (int i = 0; i <= n; i++) {
        const float s = (float)i / n, u = 1 - s, X = -r * u * u + r * s * s;
        const Point a = pen.at(X, -r * 0.3f * u * u + 2 * r * 0.02f * u * s - r * 0.3f * s * s), b = pen.at(X, -r * 0.3f * u * u + 2 * r * 0.62f * u * s - r * 0.3f * s * s);
        q[2 * i] = {a.x, a.y, c}, q[2 * i + 1] = {b.x, b.y, c};
        if (i) {
            const uint16_t k = (uint16_t)(2 * i);
            for (const int e : {k - 2, k - 0, k - 1, k - 1, k + 0, k + 1})
                t[m++] = (uint16_t)e;
        }
    }
    d.surface(q, 2 * (n + 1), t, m);
    pen.move(-r, -r * 0.3f).bend(0, r * 0.62f, r, -r * 0.3f, 14).stroke(line * 0.8f, c);
    pen.move(-r * 0.62f, -r * 0.12f).to(0, -r * 0.78f).to(r * 0.62f, -r * 0.12f).stroke(line, c);
    pen.line(0, -r * 0.04f, 0, -r * 0.78f, line, c);
    pen.round(0, -r * 0.82f, r * 0.075f, r * 0.075f, 0, 2 * kPi, 12), pen.p.pop_back(), pen.fill(c, c);
}

float hill(float x, float base, float amp, float a, float b)
{
    return base - amp * (0.5f + 0.35f * std::sin(x * a + b) + 0.3f * std::sin(x * a * 2.7f + b * 2) + 0.1f * std::sin(x * a * 7.1f) + 0.05f * std::sin(x * a * 17 + b));
}

void hills(Drawing &d, float base, float amp, uint32_t c, float a, float b)
{
    std::vector<Point> p;
    for (float x = -kSpare; x <= kW + kSpare + 8; x += 8)
        p.push_back({x, hill(x, base, amp, a, b)});
    d.below(p.data(), (int)p.size(), kH + 60, c, c);
}

/* (its nearest line: what stands on the sea bed stands on this) */
constexpr float kFloor[4] = {kH * 0.99f, 34 * kU, 0.011f, 0.4f};

void cable(Drawing &d, Point p, Point q, float sag, uint32_t c, float line)
{
    Pen pen{d, {}, {}};
    pen.move(p.x, p.y).bend((p.x + q.x) / 2, std::max(p.y, q.y) + sag, q.x, q.y, 22).stroke(line, c);
}

/* Coral, a branch at a time. */
void coral(Drawing &d, float x, float y, float h, float way, float wide, int more, uint32_t c, uint32_t tip, uint32_t seed)
{
    const float x1 = x + h * std::sin(way), y1 = y - h * std::cos(way);
    Inked p[2] = {{x, y, wide, c}, {x1, y1, wide * 0.78f, more ? c : tip}};
    d.line(p, 2);
    if (!more) {
        Pen pen{d, {}, {}};
        pen.round(x1, y1, wide * 0.62f, wide * 0.62f, 0, 2 * kPi, 10), pen.p.pop_back(), pen.fill(tip, tip);
        return;
    }
    const float n = noise((float)seed * 1.37f), k = 0.62f + 0.22f * noise((float)seed * 2.11f);
    coral(d, x1, y1, h * k, way + 0.28f + 0.42f * n, wide * 0.78f, more - 1, c, tip, seed * 3 + 1);
    coral(d, x1, y1, h * (k + 0.05f), way - 0.24f - 0.40f * (1 - n), wide * 0.78f, more - 1, c, tip, seed * 5 + 2);
}

} // namespace

/* --- its looks ------------------------------------------------------------------------------- */

Station::Look Station::night(uint32_t neon)
{
    Look o{{0xff07070au, 0xff08060au, 0xff14050au, 0xff0c0307u}, 0xffff2d3fu, 0xffff2d3fu, 0xffff5a64u, 0x0dff2d3fu,
           0xff1f060du, 0xff2f0a13u, 0xff12040au, 0xff08050au, 0xff050305u, 0xffff2d3fu, 0xffff5060u, 0, neon};
    for (uint32_t &c : o.water)
        c = hued(c, neon);
    for (uint32_t Look::*c : {&Look::glow, &Look::floor_glow, &Look::shaft, &Look::grid, &Look::haze, &Look::far, &Look::hills, &Look::near, &Look::ground, &Look::line, &Look::beacon})
        o.*c = hued(o.*c, neon);
    return o;
}

Station::Look Station::day()
{
    return {{0xff1f8fa6u, 0xff0f6d86u, 0xff0a4a62u, 0xff083447u}, 0xffbff6ffu, 0xff7ff0e0u, 0xffe9fff8u, 0x0affffffu,
            0xff0e5a70u, 0xff0f6278u, 0xff0a4257u, 0xff06303fu, 0xff052632u, 0xffe8fbffu, 0x00ffffffu, 1, 0xffff2d3fu};
}

Station::Look Station::between(const Look &a, const Look &b, float t)
{
    Look o = a;
    for (int i = 0; i < 4; i++)
        o.water[i] = blend(a.water[i], b.water[i], t);
    for (uint32_t Look::*c : {&Look::glow, &Look::floor_glow, &Look::shaft, &Look::grid, &Look::haze, &Look::far, &Look::hills, &Look::near, &Look::ground, &Look::line, &Look::beacon})
        o.*c = blend(a.*c, b.*c, t);
    o.reef = a.reef + (b.reef - a.reef) * t;
    o.neon = t < 0.5f ? a.neon : b.neon;
    return o;
}

Station::Look Station::darker(const Look &a, float k)
{
    Look o = a;
    const auto down = [k](uint32_t c) { return (c & 0xff000000u) | (blend(0xff000000u, c, k) & 0xffffffu); };
    for (uint32_t &c : o.water)
        c = down(c);
    for (uint32_t Look::*c : {&Look::haze, &Look::far, &Look::hills, &Look::near, &Look::ground})
        o.*c = down(a.*c);
    o.glow = alpha(a.glow, k), o.floor_glow = alpha(a.floor_glow, k), o.shaft = alpha(a.shaft, k);
    return o;
}

/* --- what stands still ------------------------------------------------------------------------ */

Station::Skin &Station::skin(const Look &l)
{
    uint32_t sum = 17;
    for (const uint32_t c : {l.water[0], l.water[1], l.water[3], l.glow, l.floor_glow, l.shaft, l.grid, l.haze, l.far, l.hills, l.near, l.ground, (uint32_t)(l.reef * 255)})
        sum = sum * 31 + c;
    Skin *k = nullptr;
    for (Skin &o : m_skin)
        if (o.of == sum && o.back.good() && o.front.good())
            k = &o;
    if (!k) {
        k = m_skin[0].used <= m_skin[1].used ? &m_skin[0] : &m_skin[1];
        k->of = sum;
        build(*k, l);
    }
    k->used = ++m_uses;
    return *k;
}

void Station::build(Skin &k, const Look &l)
{
    k.back.clear();
    k.front.clear();
    m_beacons.clear();
    m_strung.clear();

    /* far off, in the haze: light, the grid, hills, masts */
    Drawing &b = k.back;
    radiance(b, {kW * 0.5f, kH * 0.36f}, 1150, 860, alpha(l.glow, 0.085f));
    radiance(b, {kW * 0.5f, kH * 1.04f}, 1500, 640, alpha(l.floor_glow, 0.26f), 0.40f);
    const uint32_t g = l.grid;
    for (float x = 30.5f; x < kW; x += 60) {
        const Inked p[2] = {{x, 0, 1, g}, {x, kH, 1, g}};
        b.line(p, 2);
    }
    for (float y = 30.5f; y < kH; y += 60) {
        const Inked p[2] = {{0, y, 1, g}, {kW, y, 1, g}};
        b.line(p, 2);
    }
    for (int i = 0; i < 7; i++) {      /* what light comes down from above */
        const float x = kW * (0.03f + 0.155f * (float)i), w = kW * (0.03f + 0.035f * noise((float)i * 2.7f)), foot = kH * (0.72f + 0.2f * l.reef);
        gfx::Tinted p[10];
        static const uint16_t t[24] = {0, 1, 5, 1, 6, 5, 1, 2, 6, 2, 7, 6, 2, 3, 7, 3, 8, 7, 3, 4, 8, 4, 9, 8};
        for (int k = 0; k < 5; k++) {
            const float u = (float)(k - 2) / 2, part = 1 - u * u;
            p[k] = {x + w / 2 + u * w * 0.8f, -30, alpha(l.shaft, (0.045f + 0.09f * l.reef) * part)};
            p[k + 5] = {x + w / 2 + u * w * 2.0f - kW * 0.05f, foot, alpha(l.shaft, 0)};
        }
        b.surface(p, 10, t, 24);
    }
    hills(b, kH * 0.9f, 34 * kU, l.haze, 0.006f, 1);
    int i = 0;
    for (const auto &v : {std::array<float, 3>{0.06f, 230, 0.02f}, {0.24f, 300, -0.03f}, {0.72f, 330, 0.02f}, {0.93f, 240, -0.04f}})
        mast(b, kW * v[0], kH * 0.885f, v[1] * kU, 40 * kU, v[2], l.far, 1.1f * kU, i++ % 2);
    dish(b, kW * 0.4f, kH * 0.845f, 34 * kU, -0.5f, l.far, 1.4f * kU);
    dish(b, kW * 0.6f, kH * 0.85f, 26 * kU, 0.4f, l.far, 1.2f * kU);
    {
        const uint32_t h = l.haze;
        const gfx::Tinted p[8] = {{-kSpare, kH * 0.62f, alpha(h, 0)}, {kW + kSpare, kH * 0.62f, alpha(h, 0)}, {-kSpare, kH * 0.92f, alpha(h, 0.5f)}, {kW + kSpare, kH * 0.92f, alpha(h, 0.5f)}};
        static const uint16_t t[6] = {0, 1, 2, 1, 3, 2};
        b.surface(p, 4, t, 6);
    }

    /* and nearer */
    Drawing &f = k.front;
    hills(f, kH * 0.955f, 40 * kU, l.hills, 0.009f, 2.4f);
    const Mast p = mast(f, kW * 0.115f, kH * 0.965f, 430 * kU, 92 * kU, -0.055f, l.near, 2.2f * kU, false);
    const Mast q = mast(f, kW * 0.885f, kH * 0.965f, 370 * kU, 80 * kU, 0.1f, l.near, 2.1f * kU, false);
    const Mast m = mast(f, kW * 0.77f, kH * 0.965f, 300 * kU, 26 * kU, 0.015f, l.near, 1.6f * kU, true);
    cable(f, p(0.7f), m(0.98f), 120 * kU, l.near, 1.4f * kU);
    cable(f, m(0.98f), q(0.7f), 40 * kU, l.near, 1.4f * kU);
    const auto strung = [&](Point u, Point v, float sag, int many) {
        for (int e = 1; e < many; e++) {
            const float t = (float)e / (float)many, w = 1 - t;
            m_strung.push_back({u.x * w * w + (u.x + v.x) * w * t + v.x * t * t, u.y * w * w + 2 * (std::max(u.y, v.y) + sag) * w * t + v.y * t * t + 5});
        }
    };
    strung(p(0.7f), m(0.98f), 120 * kU, 34);
    strung(m(0.98f), q(0.7f), 40 * kU, 9);
    for (const Mast *v : {&p, &q})      /* and round and round the masts, up to their tops */
        for (int e = 0; e < 26; e++) {
            const float t = 0.16f + 0.84f * (float)e / 26, wide = (v == &p ? 92 : 80) * kU * (1 - t * 0.85f) / 2;
            m_strung.push_back({(*v)(t).x + wide * std::sin((float)e * 1.05f), (*v)(t).y});
        }
    m_beacons = {p(1.12f), p(0.6f), q(1.12f), q(0.6f), m(1.12f), m(0.5f)};
    dish(f, kW * 0.255f, kH * 0.925f, 66 * kU, -0.62f, l.near, 2.6f * kU);
    dish(f, kW * 0.665f, kH * 0.94f, 46 * kU, 0.5f, l.near, 2.2f * kU);
    if (l.reef > 0) {                  /* what has grown on them */
        static const uint32_t kind[5][2] = {{0xffff7f6eu, 0xffffd0c0u}, {0xffffb84du, 0xffffeab0u}, {0xffe85d9au, 0xffffc4dfu}, {0xff8a6de0u, 0xffd9ccffu}, {0xff47c9a2u, 0xffc9ffe9u}};
        int n = 0;
        const auto grow = [&](Point at, float h, float way, int more) {
            const auto &c = kind[(size_t)(noise((float)n * 3.3f) * 4.99f)];
            coral(f, at.x, at.y, h, way, h * 0.17f, more, alpha(blend(c[0], l.near, 0.18f), l.reef), alpha(c[1], l.reef), (uint32_t)(7 + n * 13));
            n++;
        };
        for (const Mast *v : {&p, &q})
            for (const float s : {0.05f, 0.16f, 0.27f, 0.46f, 0.47f, 0.70f})
                grow({(*v)(s).x + 40 * (noise(s * 91 + v->x) - 0.5f) * (1 - s), (*v)(s).y}, (20 + 16 * noise(s * 57 + v->x)) * kU, 1.4f * (noise(s * 33 + v->x) - 0.5f), 3);
        for (int k = 0; k < 15; k++) {
            const float x = kW * (0.015f + 0.069f * (float)k) + 40 * (noise((float)k * 7.7f) - 0.5f);
            if (std::fabs(x - 880) > 130)
                grow({x, hill(x, kH * 0.99f, 34 * kU, 0.011f, 0.4f) + 8}, (24 + 30 * noise((float)k * 5.1f)) * kU, 0.5f * (noise((float)k * 9.1f) - 0.5f), 4);
        }
    }
    hills(f, kFloor[0], kFloor[1], l.ground, kFloor[2], kFloor[3]);
}

float Station::floor(float x) { return hill(x, kFloor[0], kFloor[1], kFloor[2], kFloor[3]); }

void Station::back(const Look &l, float strength, float dx)
{
    const Skin &k = skin(l);
    /* (one surface, not three boxes: seen through, their seams would show) */
    const float s[4] = {0, 0.5f, 0.82f, 1};
    gfx::Tinted p[8];
    static const uint16_t t[18] = {0, 1, 2, 1, 3, 2, 2, 3, 4, 3, 5, 4, 4, 5, 6, 5, 7, 6};
    for (int i = 0; i < 4; i++) {
        p[2 * i] = {-kSpare, kH * s[i], alpha(l.water[i], strength)};
        p[2 * i + 1] = {kW + kSpare, kH * s[i], alpha(l.water[i], strength)};
    }
    gfx::surface(p, 8, t, 18);
    k.back.draw(dx, 0, strength);
}

/* The sea bed grows: strands that lean with the current. */
void Station::kelp(const Look &l, double now, float strength, float dx)
{
    static const float at[5][5] = {{0.02f, 150, 5, 3}, {0.355f, 90, 5, 17}, {0.555f, 74, 5, 11}, {0.60f, 60, 4, 23}, {0.97f, 170, 5, 41}};
    m_near.clear();
    const uint32_t c = blend(l.ground, 0xff1c7a5cu, 0.75f * l.reef);
    for (const auto &k : at)
        for (int i = 0; i < (int)k[2]; i++) {
            const float n = k[3] * 1.7f + (float)i * 4.3f, high = k[1] * kU * (0.5f + 0.5f * noise(n)), x = kW * k[0] + ((float)i - k[2] / 2) * 7 * kU, late = noise(n + 1) * 6, wide = (2 + noise(n + 2) * 2) * kU;
            Inked p[9];
            for (int j = 0; j < 9; j++)
                p[j] = {x + ((float)std::sin(now * (0.62 + 0.5 * std::fabs(m_current)) + late + j * 0.42) + 1.5f * m_current * (float)j / 8) * (float)j * 1.75f * kU, kH + 4 - high * (float)j / 8, wide * (1 - 0.06f * (float)j), c};
            m_near.line(p, 9);
        }
    /* JELLY5_TIDES_V1: coral comes to the station too, in the end; a little more for each day that goes */
    constexpr int kMost = 16;
    static const uint32_t kLive[5][2] = {{0xffc83a7au, 0xffff9ac4u}, {0xffd8702au, 0xffffc890u}, {0xff2a9c8cu, 0xff9affe4u}, {0xffc8a030u, 0xffffeca0u}, {0xff7a4ac0u, 0xffd4b0ffu}};
    for (int i = 0; i < kMost; i++) {
        const float in = jelly::clamp01(m_grown * (kMost + 5) / 4 - (float)i / 4);       /* (one after the other) */
        const float n = (float)i * 7.7f + 3, x = kW * (0.03f + 0.94f * noise(n));
        if (in <= 0.02f || std::fabs(x - 0.5f * (kSet.x + kConsole.x)) < 150)
            continue;
        const uint32_t *g = kLive[i % 5];
        const float seen = 0.30f + 0.70f * l.reef;              /* (at night they are only just there) */
        draw_coral(m_near, x, kH + 6, (34 + 40 * noise(n + 1)) * in, 0.5f * (noise(n + 2) - 0.5f), 6 + 5 * noise(n + 3), 3, blend(blend(l.ground, l.line, 0.12f), g[0], seen), blend(blend(l.ground, l.line, 0.45f), g[1], seen), (uint32_t)(91 + i * 13));
    }
    m_near.draw(dx, 0, strength);
}

/* An old television on the sea bed, still on, and a console still plugged into it: static mostly,
 * and now and then somebody's game. */
void Station::set(const Look &l, double now, float strength, float dx)
{
    constexpr float W = 46, H = 34, kS = 1.3f, kLean = -0.1f;
    const float turn = (float)std::floor(now / 7), at = (float)(now / 7) - turn, tune = noise(turn * 1.7f);
    const bool played = m_game && !m_game->out(), clear = played || (tune > 0.35f && at > 0.2f && at < 0.8f && !m_game);
    const float snowy = (float)((int64_t)(now * 14) % 100000);
    const Place place = Place().moved(kSet.x + dx, kSet.y).turned(kLean).scaled(kS, kS);
    static Drawing d;
    d.clear();
    Pen pen{d, place, {}};
    const uint32_t dark = l.ground, edge = alpha(l.line, 0.42f);
    pen.line(-4, -H, -20, -H - 26, 2.6f, dark);
    pen.line(4, -H, 15, -H - 29, 2.6f, dark);
    for (const auto &v : {std::array<float, 2>{-20, -H - 26}, {15, -H - 29}})
        pen.round(v[0], v[1], 2, 2, 0, 2 * kPi, 10), pen.p.pop_back(), pen.fill(dark, dark);
    pen.box(-W / 2 - 8, -H - 4, W + 24, H + 8, 6).fill(dark, dark, true);
    pen.stroke(1.3f, edge, true);
    const float grey = 0.8f + 0.5f * noise(snowy);
    const uint32_t face = clear ? hued(0xff1a060au, l.neon) : 0xff000000u | (uint32_t)(74 * grey) << 16 | (uint32_t)(46 * grey) << 8 | (uint32_t)(50 * grey);
    pen.box(-W / 2 - 2, -H + 1, W, H - 2, 6).fill(face, face);
    for (const float y : {-H + 8, -H + 16})
        pen.round(W / 2 + 9, y, 2.2f, 2.2f, 0, 2 * kPi, 10), pen.p.pop_back(), pen.fill(alpha(l.line, 0.8f), alpha(l.line, 0.8f));
    d.draw(0, 0, strength);

    static gfx::Tinted p[4 * 100];
    static uint16_t t[6 * 100];
    int n = 0;
    const auto dot = [&](float x, float y, float w, float h, uint32_t c) {
        if (n >= 100)
            return;
        const Point q[4] = {place(x, y), place(x + w, y), place(x + w, y + h), place(x, y + h)};
        const uint16_t b = (uint16_t)(4 * n), e[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
        for (int k = 0; k < 4; k++)
            p[4 * n + k] = {q[k].x, q[k].y, alpha(c, strength)};
        std::copy(e, e + 6, t + 6 * n++);
    };
    const float x0 = -W / 2 - 1, y0 = -H + 2;
    if (played) {      /* somebody does play: what is there is what they do (ui/set_game.h) */
        const float k = (W - 4) / adrift::DriftGame::kWide, y1 = y0 + 1;
        const auto box = [&](float x, float y, float w, float h, uint32_t c) {
            const float l = std::max(0.f, x), r = std::min(adrift::DriftGame::kWide, x + w);
            if (r > l)
                dot(x0 + l * k, y1 + y * (H - 6) / adrift::DriftGame::kHigh, (r - l) * k, h * (H - 6) / adrift::DriftGame::kHigh, c);
        };
        for (const adrift::DriftGame::Reef &r : m_game->reefs()) {
            box(r.x - 5.5f, 0, 11, r.gap - r.open / 2, hued(0xffa02334u, l.neon));
            box(r.x - 5.5f, r.gap + r.open / 2, 11, adrift::DriftGame::kHigh - r.gap - r.open / 2, hued(0xffa02334u, l.neon));
        }
        for (const adrift::DriftGame::Bite &b : m_game->bites())
            box(b.x - 2, b.y - 2, 4, 4, hued(0xffffb7bdu, l.neon));
        const bool shut = m_game->since() < 0.2f;
        box(adrift::DriftGame::kAt - (shut ? 4.f : 6.f), m_game->y() - 5, shut ? 8 : 12, 7, 0xffffe6e8u);
        for (int i = 0; i < 3; i++)
            box(adrift::DriftGame::kAt - 5 + 4 * (float)i, m_game->y() + 2, 2, shut ? 7 : 5, hued(0xffff6a76u, l.neon));
        if (m_gold >= 0)
            box(adrift::DriftGame::kWide * (1 - m_gold), 20 + 8 * std::sin(9 * m_gold), 9, 11, 0xffffd24au);
    } else if (clear) {       /* a little one that somebody steers between two walls, in big square dots */
        const float s = 1.9f, y = y0 + 12 + 6 * (float)std::sin(now * 2.6), beat = (float)std::fmod(now * 2.1, 1.0);
        static const char *kBell[4] = {".###.", "#####", "#####", "#.#.#"};
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 5; i++)
                if (kBell[j][i] == '#')
                    dot(x0 + 9 + s * (float)i, y + s * (float)j, s, s, hued(0xffff6a76u, l.neon));
        for (int i = 0; i < 3; i++)
            dot(x0 + 9 + s * (float)(2 * i), y + s * 4 + (beat < 0.5f ? 0.f : s * 0.5f), s, s, hued(0xffb0303cu, l.neon));
        for (int k = 0; k < 3; k++) {
            const float x = x0 + W - 4 - (float)std::fmod(now * 13 + k * 17, (double)W), gap = y0 + 5 + 15 * noise((float)(int64_t)((now * 13 + k * 17) / W) + (float)k * 3);
            if (x > x0)
                dot(x, y0, 3, gap - y0 - 1, hued(0xff8a1f2cu, l.neon)), dot(x, gap + 13, 3, y0 + H - 4 - gap - 13, hued(0xff8a1f2cu, l.neon));
        }
        for (int i = 0; i < 5; i++)
            dot(x0 + W - 14 + 2.4f * (float)i, y0 + 1.5f, 1.8f, 1.8f, (int)(now * 1.3) >> i & 1 ? hued(0xffffd9dcu, l.neon) : hued(0xff5a1a24u, l.neon));
    }
    for (int i = 0; i < (clear ? 9 : 84); i++) {
        const float a = noise(snowy * 3.1f + (float)i * 7.7f), b = noise(snowy * 1.3f + (float)i * 3.9f), c = noise((float)i + snowy);
        dot(x0 + a * (W - 6), y0 + b * (H - 6), 1 + 4 * noise((float)i * 2.3f + snowy), 1.2f, alpha(hued(0xffffd8d2u, l.neon), (clear ? 0.10f : 0.12f) + (clear ? 0.2f : 0.6f) * c));
    }
    gfx::surface(p, 4 * n, t, 6 * n);
    const Point mid = place(0, -H / 2);
    const float shine = (clear ? 0.12f : 0.14f + 0.07f * noise(snowy)) * strength;
    gfx::push_light();
    gfx::glow(mid, 150, 130, alpha(hued(0xffffc8c4u, l.neon), shine));
    if (played && m_gold >= 0)
        gfx::glow(mid, 190, 160, alpha(0xffffc040u, 0.55f * std::sin(kPi * m_gold) * strength));
    gfx::glow({mid.x, kH - 18}, 210, 40, alpha(hued(0xffffa8a4u, l.neon), shine * 0.8f));
    gfx::pop_light();

    /* the console: its lead goes to the set, its light goes up and down as if it slept */
    d.clear();
    Pen lead{d, {}, {}};
    const Point a = place(W / 2 + 14, -8);
    lead.move(a.x, a.y).curve(a.x + 34, kH + 6, kConsole.x + dx - 60, kH + 2, kConsole.x + dx - 16, kConsole.y - 6, 18).stroke(2.4f, blend(dark, l.line, 0.22f));
    d.draw(0, 0, strength);
    const float breath = 0.5f + 0.5f * (float)std::sin(now * 0.9);
    gfx::push_opacity(strength);
    const jelly::View view = jelly::View::from({kConsole.x + dx, kConsole.y}, 1.75f, 0.18f, 0);
    gfx::pop_plain();                   /* (it is of the same light as all here) */
    gfx::push_life();
    jelly::draw_console(view, jelly::Stand({0, 0, 0}, 1, -0.5f, 0.13f), {-60, 40, 60}, 0.3f, clear ? 0.75f : 0.06f + 0.5f * breath * breath, 1.5f);
    gfx::pop_life();
    gfx::push_plain();
    if (m_cartridge)
        draw_cartridge(view, jelly::Stand({0, 0, 0}, 1, -0.5f, 0.13f), now, 1.5f, 1);
    gfx::pop_opacity();
}

void Station::front(const Look &l, float strength, float dx) { skin(l).front.draw(dx, 0, strength); }

void Station::moving(const Look &l, double now, float strength, float dx)
{
    if (l.beacon >> 24)
        for (size_t i = 0; i < m_beacons.size(); i++) {
            const bool top = i % 2 == 0;
            const float on = std::pow(std::max(0.f, (float)std::sin(now * 2.1 + 1.9 * (double)i)), 3.f), r = (9 + 13 * on) * kU * (top ? 1.25f : 0.85f);
            const Point p{m_beacons[i].x + dx, m_beacons[i].y};
            gfx::push_light();
            gfx::glow(p, r * 1.5f, r * 1.5f, alpha(l.beacon, (0.25f + 0.75f * on) * strength));
            gfx::pop_light();
            jelly::draw_spot(p, 1.6f + 1.8f * on, alpha(0xfffff0eeu, (0.4f + 0.6f * on) * strength * (float)(l.beacon >> 24) / 255));
        }
    set(l, now, strength, dx);
    kelp(l, now, strength, dx * 1.3f);
}

void Station::lights(double now, float strength, float dx) const
{
    static const uint32_t kColour[5] = {0xffff3b4au, 0xffffb03au, 0xff45e07eu, 0xff4fb8ffu, 0xfffff1d6u};
    static Drawing bulbs, light;
    bulbs.clear();
    light.clear();
    for (size_t i = 0; i < m_strung.size(); i++) {
        const uint32_t c = kColour[i % 5];
        const float on = 0.45f + 0.55f * smoothstep(0.5f + 0.9f * jelly::drift(now * 0.9, 7000 + (uint32_t)i));
        const Point p{m_strung[i].x + dx, m_strung[i].y};
        Point ring[7];
        for (int e = 0; e < 7; e++)
            ring[e] = {p.x + 2.6f * std::cos(2 * kPi * (float)e / 7), p.y + 3.2f * std::sin(2 * kPi * (float)e / 7)};
        bulbs.shape(ring, 7, p, blend(blend(c, 0xff000000u, 0.45f), 0xffffffffu, 0.45f * on), blend(blend(c, 0xff000000u, 0.55f), c, on));
        light.glow(p, 21, 21, alpha(c, 0.55f * on));
    }
    bulbs.draw(0, 0, strength);
    gfx::push_light();
    light.draw(0, 0, strength);
    gfx::pop_light();
}

/* --- the boat --------------------------------------------------------------------------------- */

static float turned(float a) { return std::remainder(a, 2 * kPi); }

float Station::lit(Point p) const
{
    if (m_on <= 0)
        return 0;
    const float off = std::fabs(turned(std::atan2(p.y - m_lamp.y, p.x - m_lamp.x) - m_angle));
    return m_on * smoothstep(1.35f - off / 0.13f);
}

void Station::boat(const Look &l, double now, float dt, float strength)
{
    if (!m_born) {
        m_born = true;
        m_boat = m_moored ? Point{m_mooring.x, m_mooring.y} : Point{-120, 760};
    }
    /* it keeps its place in the current, a little nearer to what it is to look at */
    const Point home = m_moored ? m_mooring : Point{m_aimed ? 330 + 0.12f * m_there.x : 355.f, m_aimed ? 700 + 0.18f * m_there.y : 799.f};
    const float bx = home.x + 16 * (float)std::sin(now * 0.19), by = home.y + 6 * (float)std::sin(now * 0.53);
    /* (it has a motor, not wings: so fast, and no faster) */
    const Point off{bx - m_boat.x, by - m_boat.y};
    const float far = std::hypot(off.x, off.y), step = std::min(far * (1 - std::exp(-0.8f * dt)), 210 * dt);
    if (far > 0.01f)
        m_boat.x += off.x / far * step, m_boat.y += off.y / far * step;
    /* left to itself it goes over what there is to see */
    static const Point kSees[6] = {{960, 330}, {1540, 210}, {1190, 640}, {816, 1010}, {960, 90}, {1730, 590}};
    const double go = now * 0.11;
    const int n = (int)((int64_t)go % 6);
    const float f = smoothstep((float)(go - std::floor(go)) * 2.4f);
    const Point there = m_aimed ? m_there : Point{kSees[n].x + (kSees[(n + 1) % 6].x - kSees[n].x) * f, kSees[n].y + (kSees[(n + 1) % 6].y - kSees[n].y) * f};
    constexpr float kSize = 1.3f;
    const float want = std::atan2(there.y - m_boat.y - 21 * kSize, there.x - m_boat.x);
    for (int i = 0; i < 4; i++) {
        const float h = dt / 4;
        m_turning += (turned(want - m_angle) * 62 - m_turning * 13) * h;
        m_angle = turned(m_angle + m_turning * h);
    }
    const float to = std::fabs(m_angle) > kPi / 2 + 0.12f ? -1.f : std::fabs(m_angle) < kPi / 2 - 0.12f ? 1.f : m_face < 0 ? -1.f : 1.f;
    m_face += (to - m_face) * (1 - std::exp(-5 * dt));
    m_on += (1 - m_on) * (1 - std::exp(-1.5f * dt));
    m_still = std::fabs(m_turning) < 0.02f && std::fabs(turned(want - m_angle)) < 0.01f;
    m_lamp = {m_boat.x + 6 * kSize * m_face, m_boat.y + 21 * kSize};

    /* the beam: worked out ray by ray, strongest at the lamp and in its middle */
    constexpr int kFar = 16, kAcross = 12;
    gfx::Tinted p[(kFar + 1) * (kAcross + 1)];
    static uint16_t t[6 * kFar * kAcross];
    int m = 0;
    const float reach = 1700, night = 1 - 0.75f * l.reef;
    for (int j = 0; j <= kFar; j++) {
        const float r = std::pow((float)j / kFar, 1.6f);
        for (int i = 0; i <= kAcross; i++) {
            const float a = 1.7f * (2 * (float)i / kAcross - 1), w = m_angle + a * 0.105f, much = std::exp(-std::fabs(a * a * a) * 1.4f) * (0.60f * std::exp(-r * 7) + 0.27f * std::pow(std::max(0.f, 1 - r), 1.5f));
            const float s = 9 * kSize + reach * r;
            const uint32_t c = hued(0xff000000u | 255u << 16 | (uint32_t)(176 + 50 * std::exp(-r * 5)) << 8 | (uint32_t)(172 + 44 * std::exp(-r * 5)), l.neon);
            p[j * (kAcross + 1) + i] = {m_lamp.x + s * std::cos(w), m_lamp.y + s * std::sin(w), alpha(c, much * m_on * night * strength)};
            if (j < kFar && i < kAcross) {
                const int o = j * (kAcross + 1) + i;
                for (const int e : {o, o + kAcross + 1, o + 1, o + 1, o + kAcross + 1, o + kAcross + 2})
                    t[m++] = (uint16_t)e;
            }
        }
    }
    gfx::push_light();
    gfx::surface(p, (kFar + 1) * (kAcross + 1), t, m);
    gfx::pop_light();

    static Drawing d;
    d.clear();
    const float face = std::fabs(m_face) < 0.15f ? 0.15f * (m_face < 0 ? -1.f : 1.f) : m_face;
    const float a = face < 0 ? kPi - m_angle : m_angle;
    Pen pen{d, Place().moved(m_boat.x, m_boat.y).scaled(kSize, kSize).scaled(face, 1).turned(0.05f * (float)std::sin(now * 0.7)), {}};
    const uint32_t line = alpha(l.line, 0.85f), body = blend(l.near, 0xff000000u, 0.1f);
    const float w = 1.7f;
    pen.line(-34, 21, 12, 21, w, line);                /* its skids */
    pen.line(-26, 21, -24, 13, w, line);
    pen.line(4, 21, 2, 13, w, line);
    pen.move(-40, 0).to(-52, -9).to(-52, 9).fill(body, body, true), pen.stroke(w, line, true);       /* its tail */
    pen.round(-55, 0, 1.6f + 1.2f * std::fabs((float)std::sin(now * 9)), 9, 0, 2 * kPi, 18), pen.stroke(1.2f, alpha(l.line, 0.5f), true);
    pen.move(-22, -15).to(-20, -24).to(-6, -24).to(-3, -15).fill(body, body, true), pen.stroke(w, line, true);
    pen.move(-16, -24).to(-16, -33).to(-10, -33).stroke(w, line);
    pen.move(-41, 0).curve(-39, -17, -12, -17, 6, -15);
    for (int i = 0; i <= 14; i++) {
        const float q = -1.75f + 3.5f * (float)i / 14;
        pen.to(9 + 15.5f * std::cos(q), 15.5f * std::sin(q));
    }
    pen.curve(-12, 17, -39, 17, -41, 0);
    pen.fill(body, body, true), pen.stroke(w, line, true);
    pen.round(10, 0, 13, 13, 0, 2 * kPi, 26), pen.p.pop_back(), pen.fill(hued(0x99ffb0a4u, l.neon), hued(0x55ff7a70u, l.neon), true), pen.stroke(1.3f, line, true);
    pen.round(8, 1, 3.4f, 3.4f, 0, 2 * kPi, 12), pen.p.pop_back(), pen.fill(0xe0140408u, 0xe0140408u);      /* somebody is in it */
    pen.round(7, 10, 6.4f, 6, kPi, 2 * kPi, 12), pen.fill(0xe0140408u, 0xe0140408u);
    for (const float x : {-16.f, -27.f})
        pen.round(x, 0, 3.3f, 3.3f, 0, 2 * kPi, 14), pen.p.pop_back(), pen.fill(hued(0x8cffaaa0u, l.neon), hued(0x8cffaaa0u, l.neon), true), pen.stroke(1.1f, line, true);
    pen.at = pen.at.moved(6, 21).turned(std::max(-1.5f, std::min(1.5f, turned(a))));
    pen.move(-6, -3.4f).to(7, -5).to(7, 5).to(-6, 3.4f).fill(0xff12080cu, 0xff12080cu, true), pen.stroke(w, alpha(l.line, 0.95f), true);
    d.draw(0, 0, strength);
    gfx::push_light();
    gfx::glow({m_boat.x + 10 * kSize * face, m_boat.y}, 34, 34, alpha(hued(0xffffb8acu, l.neon), 0.35f * strength));
    gfx::pop_light();
}

void draw_coral(gfx::Drawing &d, float x, float y, float h, float way, float wide, int more, uint32_t color, uint32_t tip, uint32_t seed)
{
    coral(d, x, y, h, way, wide, more, color, tip, seed);
}

} // namespace ui
