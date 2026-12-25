/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_CINEMA_V1: the films of the house (cinema.h), by the painters of Athens (attic.h): a voyage on
 * which something comes up from below, a way into a labyrinth with a thread to find back by, a cup
 * whose figures have begun to dance, and a vase that turns.
 */
#include "ui/cinema.h"
#include "ui/anim.h"
#include "ui/attic.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ui {

using attic::Paint;
using attic::Pose;
using gfx::Drawing;
using gfx::Inked;
using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

namespace {

const Paint kPaint;
constexpr uint32_t kGlaze = 0xff0b090cu;

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}
float wave(double t, double every, float at = 0) { return std::sin((float)(std::fmod(t / every, 1.0) * 2 * (double)kPi) + at); }
/* 0 before a, 1 between, 0 after b: `soft` seconds to come and to go. */
float while_(float t, float a, float b, float soft) { return smoothstep(clamp01((t - a) / soft)) * smoothstep(clamp01((b - t) / soft)); }

/* The hems that every film has, above and below. */
void hems(Drawing &d)
{
    attic::tongues(d, {0, 58}, {1920, 58}, 44, kPaint.clay, kPaint.wine);
    for (const float y : {8.f, 64.f, 1004.f, 1070.f}) {
        const Inked e[2] = {{-10, y, 5, kPaint.clay}, {1930, y, 5, kPaint.clay}};
        d.line(e, 2);
    }
    attic::key(d, {0, 1062}, {1920, 1062}, 50, kPaint.clay);
}
void black_below(float y) { gfx::fill({-10, y, 1940, 1090 - y}, kGlaze); }

/* --- a voyage: 80 seconds */
void voyage(float t)
{
    static Drawing far, mid, near;
    far.clear(), mid.clear(), near.clear();
    const float rough = while_(t, 26, 57, 7), rise = smoothstep(clamp01((t - 46) / 13)), leave = smoothstep(clamp01((t - 70) / 10));
    for (int i = 0; i < 34; i++) {          /* stars */
        const float x = (float)std::fmod(noise((float)i * 1.3f) * 2000 + 4000 - t * 9, 2000.0) - 40, y = 100 + 470 * noise((float)i * 2.9f);
        attic::disc(far, {x, y}, 3 + 2.6f * noise((float)i * 4.1f) + 1.2f * wave(t, 2.3, (float)i), kPaint.white);
    }
    if (t > 45)                             /* and one like a moon, that calms the sea */
        attic::medusa(far, {{1430 - 5 * (t - 45), 1240 - 860 * rise}, 205}, t, kPaint);
    attic::waves(far, {0, 780}, {1920, 780}, 62, alpha(kPaint.clay, 0.62f), -0.11f * t);
    const float come = smoothstep(clamp01(t / 9)), x = -520 + 1360 * come + 10 * t * come + 1500 * leave * leave;
    const float y = 742 + 14 * wave(t, 3.1) + 30 * rough * wave(t, 2.3), lean = 0.035f * wave(t, 3.7) + 0.085f * rough * wave(t, 2.9);
    /* those who go along with it */
    for (int i = 0; i < 6; i++) {
        const float from = i < 3 ? 9 + 1.1f * (float)i : 60 + 1.1f * (float)(i - 3), u = (t - from) / 2.3f;
        for (int again = 0; again < 3; again++) {
            const float g = u - 2.05f * (float)again;
            if (g <= 0 || g >= 1)
                continue;
            const float px = x + 210 + 170 * (float)(i % 3) + 640 * g - 140 * (float)again, high = 330 + 60 * noise((float)(i + 7 * again)), py = 1000 - 4 * high * g * (1 - g);
            attic::dolphin(mid, {{px, py}, 300 - 26 * (float)(i % 3), 1, std::atan2(-4 * high * (1 - 2 * g), 640.f)}, t + i, kPaint, 0.35f * (1 - std::fabs(2 * g - 1)));
        }
    }
    attic::ship(mid, {{x, y}, 760, 1, lean}, t, kPaint, 1 + 1.2f * rough);
    /* and something from below, that only wants to see */
    static const float kArms[6][3] = {{-560, 480, 1}, {-390, 600, 1}, {-130, 400, 1}, {240, 430, -1}, {470, 590, -1}, {640, 460, -1}};
    if (rough > 0.01f)
        for (int i = 0; i < 6; i++) {
            const float up = smoothstep(clamp01(1.7f * rough - 0.12f * (float)i));
            attic::arm(i % 2 ? mid : far, {x + kArms[i][0], 1010 + (1 - up) * 700}, kArms[i][1], kArms[i][2], 0.35f + 0.5f * (0.5f + 0.5f * wave(t, 4.9, (float)i)), t, kPaint);
        }
    attic::waves(near, {0, 1000}, {1920, 1000}, 120, kPaint.clay, -0.17f * t);
    hems(near);
    far.draw();
    mid.draw();
    black_below(938);
    near.draw();
}

/* --- into the labyrinth: 66 seconds */
constexpr float kLane = 104;
/* A line that goes in, corner by corner; in: how far off the wall. */
int winding(Point *o, float in)
{
    const float x0 = 250 + in, x1 = 1670 - in, y0 = 116 + in, y1 = 958 - in;
    int n = 0;
    o[n++] = {x0, in > 0 ? y1 + kLane * 1.6f : y1};
    for (int k = 0; k < 4; k++) {
        const float d = kLane * (float)k;
        o[n++] = {x0 + d, y0 + d};
        o[n++] = {x1 - d, y0 + d};
        o[n++] = {x1 - d, y1 - d};
        o[n++] = {x0 + d + kLane, y1 - d};
    }
    return n;
}
void labyrinth(float t)
{
    static Drawing walls, who;
    if (walls.empty() || !walls.good()) {
        walls.clear();
        Point w[20];
        const int n = winding(w, 0);
        for (int i = 0; i + 1 < n; i++) {
            const Inked e[2] = {{w[i].x, w[i].y, 17, kPaint.clay}, {w[i + 1].x, w[i + 1].y, 17, kPaint.clay}};
            walls.line(e, 2);
            attic::disc(walls, w[i + 1], 8.5f, kPaint.clay);
        }
        for (const float x : {120.f, 1800.f}) {
            attic::key(walls, {x + 34, 990}, {x + 34, 82}, 62, kPaint.clay);
            for (const float e : {-44.f, 50.f}) {
                const Inked l[2] = {{x + e, 70, 5, kPaint.clay}, {x + e, 1000, 5, kPaint.clay}};
                walls.line(l, 2);
            }
        }
        hems(walls);
    }
    who.clear();
    Point w[20];
    const int n = winding(w, kLane / 2);
    float all = 0;
    for (int i = 0; i + 1 < n; i++)
        all += std::hypot(w[i + 1].x - w[i].x, w[i + 1].y - w[i].y);
    all -= 330;                             /* (as far as the one in the middle) */
    const float took = 50, go = clamp01((t - 1.5f) / took), far = all * (go + 0.006f * std::sin(go * 90) * (go > 0 && go < 1 ? 1.f : 0.f)), there = smoothstep(clamp01((t - took - 1.5f) / 3));
    /* the thread, all the way back */
    Inked thread[40];
    int m = 0;
    Point at = w[0], way{0, -1};
    float left = far;
    for (int i = 0; i + 1 < n && m < 36; i++) {
        const float l = std::hypot(w[i + 1].x - w[i].x, w[i + 1].y - w[i].y);
        thread[m++] = {w[i].x + 5 * wave(t, 5, (float)i), w[i].y + 5 * wave(t, 4.1, (float)i), 7, 0xffc22a34u};
        way = {(w[i + 1].x - w[i].x) / l, (w[i + 1].y - w[i].y) / l};
        if (left <= l) {
            at = {w[i].x + way.x * left, w[i].y + way.y * left};
            break;
        }
        left -= l;
    }
    thread[m++] = {at.x, at.y, 7, 0xffc22a34u};
    who.line(thread, m);
    if (there > 0)                          /* (a light runs along it, home) */
        for (int i = 0; i < 9; i++) {
            float l = far * (1 - (float)std::fmod(t * 0.22 + (double)i / 9, 1.0));
            for (int k = 0; k + 1 < n; k++) {
                const float e = std::hypot(w[k + 1].x - w[k].x, w[k + 1].y - w[k].y);
                if (l <= e) {
                    attic::disc(who, {w[k].x + (w[k + 1].x - w[k].x) * l / e, w[k].y + (w[k + 1].y - w[k].y) * l / e}, 9 * there, kPaint.white);
                    break;
                }
                l -= e;
            }
        }
    /* who lives in there: asleep, and then not */
    const Point home{960, 540};
    attic::octopus(who, {{home.x + 40, home.y + 6 * wave(t, 3)}, 92}, t, kPaint, 0.10f + 0.90f * there);
    static float s_turn = 0;
    const float to = std::atan2(way.x, -way.y);
    float by = to - s_turn;
    by -= 2 * kPi * std::round(by / (2 * kPi));
    s_turn += by * 0.09f;
    attic::medusa(who, {at, 33 + 5 * there, 1, s_turn * (1 - there) - 0.15f * there * wave(t, 2.2)}, t, kPaint, false);
    for (int i = 0; i < 14 && there > 0; i++) {     /* it was only alone */
        const float a = 2 * kPi * (float)i / 14 + 0.6f * t, r = 60 + 190 * there + 20 * wave(t, 2.7, (float)i);
        attic::fish(who, {{home.x + 1.9f * r * std::cos(a), home.y + 0.62f * r * std::sin(a)}, 54 * there, std::sin(a) > 0 ? -1.f : 1.f, 0}, t, kPaint, i % 3 == 0);
    }
    walls.draw();
    who.draw();
}

/* --- a cup, seen into: 74 seconds */
void cup(float t)
{
    static Drawing d;
    d.clear();
    const Point m{960, 540};
    const auto ring = [&](float r, float w, uint32_t c) {
        Inked p[80];
        for (int i = 0; i < 80; i++)
            p[i] = {m.x + r * std::cos(2 * kPi * (float)i / 80), m.y + r * std::sin(2 * kPi * (float)i / 80), w, c};
        d.line(p, 80, true);
    };
    const auto round = [&](float r, float turn) { return Point{m.x + r * std::cos(turn), m.y + r * std::sin(turn)}; };
    /* its two handles, and its rim */
    for (const float s : {-1.f, 1.f}) {
        Inked p[24];
        for (int i = 0; i < 24; i++) {
            const float a = -0.62f * kPi + 1.24f * kPi * (float)i / 23;
            p[i] = {m.x + s * (560 + 170 * std::cos(a) + 60 * std::cos(a) * std::cos(a)), m.y + 205 * std::sin(a), 44, kPaint.clay};
        }
        d.line(p, 24);
        for (Inked &q : p)
            q.width = 30, q.color = kGlaze;
        d.line(p, 24);
    }
    ring(520, 9, kPaint.clay), ring(452, 5, kPaint.clay), ring(216, 6, kPaint.clay);
    /* what is round it draws itself, and then it turns */
    const float drawn = clamp01(t / 7);
    const double turn = 0.045 * std::max(0.f, t - 6);
    for (int i = 0; i < 31; i++) {
        if ((float)i / 31 > drawn)
            break;
        const float a = (float)std::fmod(turn, 2.0 * kPi) + 2 * kPi * (float)i / 31 - kPi / 2, b = a + 2 * kPi / 31;
        attic::key(d, round(461, a), round(461, b), 48, kPaint.clay);
    }
    for (int i = 0; i < 36; i++) {
        const float a = -(float)std::fmod(turn * 1.7, 2.0 * kPi) + 2 * kPi * (float)i / 36, on = clamp01((t - 5 - 0.10f * (float)i) * 2);
        if (on > 0)
            attic::waves(d, round(222, a), round(222, a + 2 * kPi / 36), 34, kPaint.clay, 0, on);
    }
    /* those who have begun to dance */
    for (int i = 0; i < 9; i++) {
        const float on = smoothstep(clamp01((t - 9 - 1.4f * (float)i) / 1.6f));
        if (on <= 0)
            continue;
        const float a = (float)std::fmod(turn * 1.25, 2.0 * kPi) + 2 * kPi * (float)i / 9 + 0.05f * wave(t, 4.4, (float)i), up = 14 * wave(t, 1.9, 2.1f * (float)i);
        const Point at = round(352 + up, a);
        const float over = a + kPi / 2;     /* (their heads are to the rim) */
        switch (i % 3) {
        case 0: attic::medusa(d, {round(372 + up, a), 50 * on, 1, over + 0.2f * wave(t, 3.1, (float)i)}, t + 0.6 * i, kPaint, false); break;
        case 1: attic::dolphin(d, {at, 172 * on, 1, over}, t + i, kPaint, 0.40f); break;
        default: attic::fish(d, {round(382 + up, a - 0.09f), 66 * on, 1, over}, t, kPaint), attic::fish(d, {round(322 - up, a + 0.09f), 76 * on, 1, over}, t + 1, kPaint, true); break;
        }
    }
    /* and the one in the middle, for whom it is */
    const float in = smoothstep(clamp01((t - 3) / 4));
    if (in > 0)
        attic::medusa(d, {{m.x, m.y - 52 * in + 8 * wave(t, 3.8)}, 88 * in, 1, 0.08f * wave(t, 6.3)}, t, kPaint);
    for (int i = 0; i < 24 && t > 24; i++) {        /* at last it is all full of sparks */
        const float a = 2.39996f * (float)i + 0.12f * t, r = 240 + 200 * noise((float)i * 3.3f), on = clamp01((t - 24 - 0.5f * (float)i) / 1.5f);
        attic::disc(d, round(r, a), on * (3.5f + 2.5f * wave(t, 1.4, 1.9f * (float)i)), kPaint.white);
    }
    d.draw();
}

/* --- a vase that turns, before a wall of clay: 60 seconds */
float vase_at(float y)
{
    static const float kForm[15][2] = {{86, 128}, {112, 122}, {128, 92}, {172, 78}, {238, 84}, {276, 132}, {330, 236}, {420, 318}, {520, 338}, {620, 312}, {740, 228}, {860, 132}, {920, 92}, {940, 150}, {984, 158}};
    int i = 0;
    while (i < 13 && kForm[i + 1][0] < y)
        i++;
    return kForm[i][1] + (kForm[i + 1][1] - kForm[i][1]) * smoothstep(clamp01((y - kForm[i][0]) / (kForm[i + 1][0] - kForm[i][0])));
}
void vase(float t)
{
    static Drawing d, over;
    d.clear(), over.clear();
    gfx::fill_vgradient({-10, -10, 1940, 1110}, 0xffb84a16u, 0xffee7d34u);
    const float cx = 960;
    Paint dark = kPaint;                    /* on the wall they are black, as they were at first */
    dark.clay = kGlaze, dark.ink = 0xffd8642au;
    attic::key(d, {0, 1062}, {1920, 1062}, 50, kGlaze), attic::tongues(d, {0, 58}, {1920, 58}, 44, kGlaze, kPaint.wine);
    for (const float s : {-1.f, 1.f}) {
        attic::medusa(d, {{cx + s * 690, 420 + 26 * wave(t, 7, s)}, 128, s, 0.10f * wave(t, 5.3, s)}, t + s, dark);
        attic::fish(d, {{cx + s * 500 + 60 * wave(t, 9, s), 820}, 92, wave(t, 9, s + kPi / 2) > 0 ? 1.f : -1.f}, t, dark, s > 0);
        attic::fish(d, {{cx + s * 830 + 50 * wave(t, 11, s), 900}, 70, wave(t, 11, s + kPi / 2) > 0 ? 1.f : -1.f}, t, dark, s < 0);
        Inked h[20];                        /* its handles */
        for (int i = 0; i < 20; i++) {
            const float a = kPi * (0.60f - 1.05f * (float)i / 19);
            h[i] = {cx + s * (140 + 128 * std::cos(a) * (std::cos(a) > 0 ? 1.f : 0.5f)), 236 - 118 * std::sin(a), 25, kGlaze};
        }
        d.line(h, 20);
    }
    d.draw();
    d.clear();
    {
        constexpr int ny = 46;
        gfx::Tinted p[2 * (ny + 1)];
        uint16_t q[6 * ny];
        int m = 0;
        for (int j = 0; j <= ny; j++) {
            const float y = 86 + 898 * (float)j / ny, r = vase_at(y);
            p[2 * j] = {cx - r, y, kGlaze}, p[2 * j + 1] = {cx + r, y, kGlaze};
            if (j < ny)
                for (const int e : {0, 1, 3, 0, 3, 2})
                    q[m++] = (uint16_t)(2 * j + e);
        }
        gfx::surface(p, 2 * (ny + 1), q, m);
        for (const float s : {-1.f, 1.f}) {
            Inked e[ny + 1];
            for (int j = 0; j <= ny; j++)
                e[j] = {p[2 * j + (s > 0)].x, p[2 * j].y, 3, kGlaze};
            d.line(e, ny + 1);
        }
    }
    const double turn = t * 0.30;
    /* a border goes round it: so many pieces, each as wide as it is seen from there */
    const auto band = [&](float y, float high, int many, double by, const auto &piece) {
        const float r = vase_at(y - high / 2) * 0.985f;
        for (int i = 0; i < many; i++) {
            const float a = (float)std::fmod(by + 2 * (double)kPi * i / many, 2.0 * kPi), b = a + 2 * kPi / (float)many;
            if (std::cos(a) < 0.02f || std::cos(b) < 0.02f)
                continue;
            piece(Point{cx + r * std::sin(a), y}, Point{cx + r * std::sin(b), y});
        }
        for (const float e : {y + 5, y - high - 5}) {
            const float w = vase_at(e) * 0.985f;
            const Inked l[2] = {{cx - w, e, 3.4f, kPaint.clay}, {cx + w, e, 3.4f, kPaint.clay}};
            d.line(l, 2);
        }
    };
    const float w = 40;
    band(232, 46, 18, turn, [&](Point a, Point b) { const float x = (a.x + b.x) / 2, k = 0.36f * (b.x - a.x); const Point q[4] = {{x - k, a.y - 46}, {x + k, a.y - 46}, {x + 0.7f * k, a.y - 8}, {x - 0.7f * k, a.y - 8}}; d.shape(q, 4, {x, a.y - 26}, kPaint.clay, kPaint.clay); });
    band(362, w, 34, turn, [&](Point a, Point b) { attic::waves(d, a, b, w, kPaint.clay); });
    band(676, 38, 40, turn, [&](Point a, Point b) { if (b.x - a.x > 4) attic::key(d, a, b, 38, kPaint.clay); });
    band(900, 130, 22, turn, [&](Point a, Point b) { const float x = (a.x + b.x) / 2, k = 0.40f * (b.x - a.x) * 0.55f; const Point q[3] = {{cx + (x - cx) * 0.62f - k, a.y}, {x, a.y - 130}, {cx + (x - cx) * 0.62f + k, a.y}}; d.shape(q, 3, {cx + (x - cx) * 0.75f, a.y - 40}, kPaint.clay, kPaint.clay); });
    /* and those who live on it */
    constexpr int kWho = 9;
    for (int i = 0; i < kWho; i++) {
        const float a = (float)std::fmod(turn + 2 * (double)kPi * i / kWho + 0.10 * drift(t * 0.13, 9750 + (uint32_t)i), 2.0 * kPi), c = std::cos(a);
        if (c < 0.10f)
            continue;
        const float y = 520 + 14 * wave(t, 3.3, 1.7f * (float)i), x = cx + 318 * std::sin(a);
        const Paint p = faded(kPaint, clamp01((c - 0.10f) * 6));
        switch (i % 5) {
        case 0: attic::medusa(d, {{x, y - 40}, 66, 1, 0, c}, t + i, p); break;
        case 1: attic::dolphin(d, {{x, y}, 210, 1, 0.25f * wave(t, 2.4, (float)i), c}, t + i, p, 0.3f); break;
        case 2: attic::ship(d, {{x, y + 40}, 212, 1, 0.05f * wave(t, 3.1), c}, t, p); break;
        case 3: attic::octopus(d, {{x, y}, 78, 1, 0, c}, t, p); break;
        default: attic::fish(d, {{x, y - 60}, 80, 1, 0, c}, t, p), attic::fish(d, {{x + 14 * c, y + 40}, 66, 1, 0, c}, t + 1, p, true); break;
        }
    }
    d.draw();
    /* light on the glaze */
    for (int j = 0; j < 40; j++) {
        const float y = 96 + 880 * (float)j / 39, r = vase_at(y);
        const Inked e[2] = {{cx - 0.62f * r, y - 12, 0.20f * r, 0x1cffe8d0u}, {cx - 0.62f * vase_at(y + 12), y + 12, 0.20f * r, 0x1cffe8d0u}};
        over.line(e, 2, false, true);
    }
    gfx::push_light();
    over.draw();
    gfx::pop_light();
}

} // namespace

/* --- all of them --------------------------------------------------------------------------------- */

float film_length(int which)
{
    static const float kLength[kFilms] = {80, 66, 74, 60};
    return kLength[((which % kFilms) + kFilms) % kFilms];
}

void draw_film(int which, double at)
{
    const float t = (float)std::max(0.0, at);
    switch (((which % kFilms) + kFilms) % kFilms) {
    case 0: voyage(t); break;
    case 1: labyrinth(t); break;
    case 2: cup(t); break;
    default: vase(t); break;
    }
    const float dark = 1 - while_(t, 0, film_length(which), 1.2f);
    if (dark > 0.005f)
        gfx::fill({-10, -10, 1940, 1110}, alpha(kGlaze, dark));
    /* it is an old film: a scratch now and then, and its light is not quite steady */
    const float n = noise(std::floor(t * 9) * 0.7f);
    if (n > 0.90f)
        gfx::fill({1920 * noise(std::floor(t * 9)), 0, 2.5f, 1080}, 0x30fff0d0u);
}

uint32_t film_light(int which, double at)
{
    const float t = (float)std::max(0.0, at), dark = while_(t, 0, film_length(which), 1.2f);
    float k = 0.5f;
    uint32_t c = 0xffe88a4au;
    switch (((which % kFilms) + kFilms) % kFilms) {
    case 0: k = 0.46f + 0.10f * while_(t, 26, 57, 7) * wave(t, 2.3) + 0.24f * smoothstep(clamp01((t - 46) / 13)), c = blend(0xffd88a5au, 0xffffa860u, smoothstep(clamp01((t - 46) / 13))); break;
    case 1: k = 0.52f + 0.22f * smoothstep(clamp01((t - 51) / 3)); break;
    case 2: k = 0.40f + 0.24f * clamp01(t / 30); break;
    default: k = 0.96f + 0.04f * wave(t, 5), c = 0xffff8a40u; break;
    }
    uint32_t o = 0xff000000u;
    for (const int s : {0, 8, 16})
        o |= (uint32_t)((float)((c >> s) & 255) * clamp01(k) * dark) << s;
    return o;
}

/* Their numbers were strokes: five, four, three, two, one. */
void draw_leader(float t)
{
    static Drawing d;
    d.clear();
    const Point m{960, 540};
    const int left = std::max(1, 5 - (int)std::floor(t));
    const float go = t - std::floor(t);
    Point q[40];                            /* the hand that goes round, and what it has passed */
    int n = 0;
    q[n++] = m;
    for (int i = 0; i <= 30 && (float)i / 30 <= go + 0.03f; i++) {
        const float a = 2 * kPi * std::min(go, (float)i / 30) - kPi / 2;
        q[n++] = {m.x + 1200 * std::cos(a), m.y + 1200 * std::sin(a)};
    }
    for (int i = 1; i + 1 < n; i++) {
        const Point e[3] = {m, q[i], q[i + 1]};
        d.shape(e, 3, {(e[0].x + e[1].x + e[2].x) / 3, (e[0].y + e[1].y + e[2].y) / 3}, 0xff2a1510u, 0xff2a1510u);
    }
    for (const float r : {300.f, 372.f}) {
        Inked p[72];
        for (int i = 0; i < 72; i++)
            p[i] = {m.x + r * std::cos(2 * kPi * (float)i / 72), m.y + r * std::sin(2 * kPi * (float)i / 72), 6, kPaint.clay};
        d.line(p, 72, true);
    }
    for (int i = 0; i < 24; i++) {
        const float a = 2 * kPi * (float)i / 24 - 0.3f * t, b = a + 2 * kPi / 24;
        attic::key(d, {m.x + 310 * std::cos(a), m.y + 310 * std::sin(a)}, {m.x + 310 * std::cos(b), m.y + 310 * std::sin(b)}, 52, kPaint.clay);
    }
    for (int i = 0; i < left; i++) {
        const float x = m.x + 78 * ((float)i - (float)(left - 1) / 2), pop = 1 + 0.16f * std::exp(-9 * go);
        const Inked e[3] = {{x + 4, m.y - 150 * pop, 22, kPaint.white}, {x - 3, m.y, 30, kPaint.white}, {x + 3, m.y + 150 * pop, 20, kPaint.white}};
        d.line(e, 3);
    }
    d.draw();
}

void draw_the_end(float t)
{
    static Drawing d;
    d.clear();
    const float a = smoothstep(clamp01(t / 0.8f));
    const Paint p = faded(kPaint, a);
    hems(d);
    attic::medusa(d, {{960, 330 + 10 * wave(t, 3.8)}, 130}, t, p);
    for (const float s : {-1.f, 1.f})
        attic::dolphin(d, {{960 + s * 520, 620 + 12 * wave(t, 3, s)}, 420, -s, 0}, t, p, 0.35f);
    d.draw();
    gfx::text(960, 830, "\xCE\xA4\xCE\x95\xCE\x9B\xCE\x9F\xCE\xA3", {gfx::Bold, 130}, alpha(kPaint.white, a), 1);
}

} // namespace ui
