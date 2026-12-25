/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: brood.h has what this is.
 */
#include "ui/brood.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace ui {

using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;
using One = Brood::One;

namespace {

Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point operator*(Point a, float k) { return {a.x * k, a.y * k}; }
float size(Point a) { return std::hypot(a.x, a.y); }
Point unit(Point a) { return a * (1 / std::max(1e-4f, size(a))); }
Point mix(Point a, Point b, float t) { return a + (b - a) * t; }
float limit(float v, float a, float b) { return std::max(a, std::min(b, v)); }
float ease(float v, float to, float rate, float dt) { return v + (to - v) * (1 - std::exp(-rate * dt)); }
float turned(float a) { return std::remainder(a, 2 * kPi); }

/* As in ui/jelly.cpp: pulled in quickly, let out slowly, and the push of it. */
float squeeze_at(float beat) { return beat < 0.26f ? smoothstep(beat / 0.26f) : 1 - smoothstep((beat - 0.26f) / 0.74f); }
float push_at(float beat)
{
    if (beat < 0.03f || beat > 0.33f)
        return 0;
    const float s = std::sin(kPi * (beat - 0.03f) / 0.30f);
    return s * s / 0.15f;               /* one over the whole beat */
}

Point top_of(const One &o) { return {std::sin(o.angle), -std::cos(o.angle)}; }

float height_of(const One &o) { return 0.64f * (1 + 0.20f * squeeze_at(o.beat) * o.depth); }
float width_of(const One &o) { return 1 - 0.20f * squeeze_at(o.beat) * o.depth; }

/* Where a rope hangs from: its place round the rim, -1 left .. 1 right, and before or behind. */
struct Root {
    float x, near;
};
Root root_of(const One &o, int k)
{
    const float a = 2 * kPi * (float)k / (float)o.ropes + o.spin;
    return {std::sin(a) * 0.86f, std::cos(a)};
}
Point on_body(const One &o, float x, float y)          /* in bells: to its right, and up from its rim */
{
    const float s = o.s(), c = std::cos(o.angle), n = std::sin(o.angle);
    const float low = 1 - clamp01(y / 0.64f);
    return {o.at.x + s * (x * c + y * n) + o.rim.x * low * low, o.at.y + s * (x * n - y * c) + o.rim.y * low * low};
}
float length_of(const One &o, int k)
{
    static const float part[One::kRopes] = {1.15f, 0.78f, 1.32f, 0.92f, 1.22f, 0.70f, 1.05f};
    return part[(k + o.own) % One::kRopes];
}

} // namespace

float One::chance()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (float)(seed >> 8) / 16777216.f;
}

void Brood::set(int many, float lively)
{
    m_many = std::max(0, std::min(16, many));
    m_lively = clamp01(lively);
}

/* One more: it comes in from the side, or out of the dark. at_once: it has been there all along. */
void Brood::born(One &o, const Sea &sea, double now, bool at_once)
{
    o.own = m_next++;
    o.seed = ((uint32_t)(int64_t)(now * 1e6) * 2654435761u) ^ (o.own * 0x9e3779b9u) ^ (uint32_t)((uintptr_t)this >> 4);
    o.seed = o.seed ? o.seed : 1;
    for (int i = 0; i < 9; i++)
        o.chance();
    o.bold = o.chance(), o.lazy = o.chance(), o.social = o.chance(), o.nosy = o.between(0.15f, 1);
    const float n = o.chance();
    o.size = n < 0.55f ? o.between(24, 40) : n < 0.88f ? o.between(40, 62) : o.between(62, 88);
    o.ropes = o.size < 34 ? 5 : o.size < 56 ? 6 : 7;
    o.z = o.to_z = o.between(0.08f, 0.7f);
    const gfx::Rect &r = sea.room;
    if (at_once) {
        o.at = {o.between(r.x + 60, r.x + r.w - 60), o.between(r.y + 80, r.y + r.h - 60)};
        o.seen = 1;
    } else {
        const bool left = o.chance() < 0.5f;
        o.at = {left ? r.x - 120 : r.x + r.w + 120, o.between(r.y + 0.25f * r.h, r.y + 0.9f * r.h)};
        o.v = {(left ? 1 : -1) * o.size, 0};
        o.angle = left ? 0.9f : -0.9f;
    }
    o.energy = o.mood = o.between(0.3f, 0.9f);
    o.mood_until = now + o.between(5, 30);
    o.slept = now - o.between(0, 200);
    o.hunger = o.between(0, 1);
    o.spin = o.between(0, 6);
    o.beat = o.chance();
    for (One::Light &l : o.light)
        l.wait = o.between(0, 6);
    o.bored.assign(sea.sights.size(), 0);
    for (float &b : o.bored)
        b = o.chance() < 0.5f ? o.between(0, 0.9f) : 0;
    begin(o, One::Roam, sea, now);
}

int Brood::nearest(const One &o, float within, bool awake) const
{
    int best = -1;
    for (size_t i = 0; i < m_all.size(); i++) {
        const One &p = m_all[i];
        if (&p == &o || p.leaves || (awake && p.asleep > 0.3f) || std::fabs(p.z - o.z) > 0.45f)
            continue;
        const float d = size(p.at - o.at);
        if (d < within)
            within = d, best = (int)i;
    }
    return best;
}

/* --- its mind ------------------------------------------------------------------------------- */

void Brood::mood(One &o, const Sea &sea, double now, float dt)
{
    if (now > o.mood_until) {
        const float top = 0.35f + 0.65f * m_lively - 0.35f * sea.late - 0.2f * o.lazy;
        o.mood = o.chance() < 0.25f + 0.35f * sea.late ? o.between(0, 0.3f) : o.between(0.2f, std::max(0.3f, top));
        o.mood_until = now + o.between(12, 55);
    }
    o.energy = ease(o.energy, o.mood, 0.08f, dt);
    o.used = ease(o.used, 0, 0.07f, dt);
    o.flash = ease(o.flash, 0, 2.6f, dt);
    o.tired_of_glass = ease(o.tired_of_glass, 0, 0.008f, dt);
    o.hunger = std::min(1.f, o.hunger + dt * 0.03f);
    for (size_t i = 0; i < o.bored.size(); i++) {
        const bool at_it = o.act == One::Look && o.spot == (int)i && now - o.since > 2;
        o.bored[i] = at_it ? std::min(1.f, o.bored[i] + dt * (0.16f - 0.08f * o.nosy)) : ease(o.bored[i], 0, 0.006f + 0.008f * o.nosy, dt);
    }
    const bool nap = o.act == One::Nap && now - o.since > 3 && std::fabs(o.v.x) + std::fabs(o.v.y) < 0.8f * o.s();
    o.asleep = ease(o.asleep, nap ? 1.f : 0.f, nap ? 0.35f : 2.2f, dt);
    if (o.asleep > 0.7f)
        o.slept = now;
    for (One::Light &l : o.light) {
        if (l.wait > 0) {
            l.wait -= dt * (0.4f + 1.2f * o.energy) * (1 - 0.8f * o.asleep);
        } else if (l.t < 1) {
            l.t += l.speed * dt;
        } else {
            l = {0, o.between(0.4f, 1.1f), o.between(0.5f, 7)};
        }
    }
    if (o.asleep < 0.3f && o.chance() < dt * 0.05f)
        o.spinning += (o.chance() < 0.5f ? -1 : 1) * o.between(1, 4);
}

void Brood::begin(One &o, One::Act a, const Sea &sea, double now)
{
    o.before = o.act;
    o.act = a;
    o.since = now;
    o.wait = 0;
    o.told = 0;
    o.side = o.chance() < 0.5f ? -1.f : 1.f;
    const float e = o.energy, S = o.s();
    const gfx::Rect &r = sea.room;
    if (a != One::Look && a != One::Sit && a != One::Nap)
        o.spot = -1;
    switch (a) {
    case One::Drift:                    /* it lets itself sink, and a few lazy beats now and then */
        o.to = {limit(o.at.x + o.between(-2.5f, 2.5f) * S, r.x + 40, r.x + r.w - 40), limit(o.at.y + o.between(-0.5f, 3) * S, r.y + 60, r.y + r.h - 30)};
        o.pace = o.between(0.25f, 0.55f);
        o.until = now + o.between(5, 13);
        break;
    case One::Roam:
        o.legs = 1 + (int)o.between(0, 2.f + 2.5f * e);
        o.to = o.at;
        o.until = now + 45;
        break;
    case One::Look:
        o.way = std::atan2(o.at.y - sea.sights[(size_t)o.spot].at.y, o.at.x - sea.sights[(size_t)o.spot].at.x);
        o.until = now + o.between(6, 14) + 10 * o.nosy;
        break;
    case One::Sit:
        o.until = now + o.between(7, 18) + 14 * o.lazy;
        break;
    case One::Nap:
        o.until = now + o.between(25, 60) + 60 * sea.late;
        break;
    case One::Follow:
        o.until = now + o.between(8, 24);
        break;
    case One::Catch:
        o.until = now + o.between(9, 20);
        break;
    case One::Loop:
        o.way = 0;
        o.until = now + 6;
        break;
    case One::Flee:
        o.until = now + o.between(1.2f, 2.6f);
        break;
    case One::Hello:
        o.until = now + o.between(4, 8);
        break;
    case One::Glass:
        o.to = {limit(o.at.x + o.between(-260, 260), r.x + 0.12f * r.w, r.x + 0.88f * r.w), limit(o.at.y + o.between(-160, 90), r.y + 0.2f * r.h, r.y + 0.72f * r.h)};
        o.until = now + o.between(7, 13);
        o.tired_of_glass = 1;
        break;
    case One::Peek:                     /* on whichever side it is */
        o.side = o.at.x < sea.chosen.x + sea.chosen.w / 2 ? -1.f : 1.f;
        o.way = o.between(0.18f, 0.55f);
        o.until = now + o.between(5, 12);
        break;
    case One::Bask:
        o.way = o.between(0, 6);
        o.until = now + o.between(6, 15);
        break;
    case One::Eat:
        o.until = now + o.between(6, 12);
        break;
    }
}

/* What next: what can be done from here, some of it more to its liking, some of it more to its
 * mood, and rather not what it did last. */
void Brood::decide(One &o, const Sea &sea, double now)
{
    struct May {
        One::Act act;
        float weight;
        int with;
    } can[24];
    int n = 0;
    float all = 0;
    const auto may = [&](One::Act a, float w, int with = -1) {
        w *= a == o.act ? 0.25f : a == o.before ? 0.6f : 1.f;
        if (w > 0.001f && n < (int)std::size(can))
            can[n++] = {a, w, with}, all += w;
    };
    const float e = o.energy, S = o.s();
    may(One::Drift, 0.35f + 0.6f * o.lazy * (1 - e));
    may(One::Roam, 0.45f + 1.0f * e);
    may(One::Loop, 0.35f * e * e * (now - o.startled > 6 ? 1.f : 0.f));
    for (size_t i = 0; i < sea.sights.size() && i < o.bored.size(); i++) {
        const float far = size(sea.sights[i].at - o.at) / 900;
        may(One::Look, 1.3f * o.nosy * (1 - o.bored[i]) * (0.4f + 0.6f * e) / (0.6f + far), (int)i);
    }
    const auto taken = [&](size_t seat) {
        return std::any_of(m_all.begin(), m_all.end(), [&](const One &p) { return &p != &o && (p.act == One::Sit || p.act == One::Nap) && p.spot == (int)seat; });
    };
    const float awake = (float)(now - o.slept);
    if (!sea.seats.empty())
        for (int k = 0; k < 3; k++) {
            const size_t i = std::min(sea.seats.size() - 1, (size_t)(o.chance() * (float)sea.seats.size()));
            if (taken(i))
                continue;
            const float near = 1 / (0.5f + size(sea.seats[i].at - o.at) / 600);
            may(One::Sit, 0.30f * (0.3f + o.lazy) * (1.3f - e) * near, (int)i);
            may(One::Nap, (e < 0.45f ? 0.9f : 0.f) * near * clamp01((awake - 90) / 200) * (0.5f + sea.late + 0.5f * o.lazy), (int)i);
        }
    if (!sea.food.empty()) {            /* the nearest there is, not always */
        size_t best = 0;
        for (size_t i = 1; i < sea.food.size(); i++)
            if (size(sea.food[i] - o.at) * o.between(0.8f, 1.2f) < size(sea.food[best] - o.at))
                best = i;
        o.to = sea.food[best];
        may(One::Eat, 3.2f * o.hunger * (0.5f + 0.5f * e) / (0.5f + size(o.to - o.at) / 700));
    }
    const int friend_ = nearest(o, 620, true);
    if (friend_ >= 0) {
        const float d = size(m_all[(size_t)friend_].at - o.at) / std::max(1.f, S);
        may(One::Follow, 0.7f * o.social * (0.3f + 0.7f * e), friend_);
        may(One::Catch, 1.1f * o.social * e * e * (d < 9 ? 1.f : 0.3f), friend_);
        may(One::Hello, 0.9f * o.social * (d < 6 ? 1.f : 0.f), friend_);
    }
    may(One::Glass, 0.9f * o.bold * o.nosy * (1 - o.tired_of_glass) * (o.tired_of_glass < 0.35f ? 1.f : 0.f));
    if (sea.chosen.w > 0 && now - sea.chosen_since > 2.5 && size(Point{sea.chosen.x + sea.chosen.w / 2, sea.chosen.y + sea.chosen.h / 2} - o.at) < 850)
        may(One::Peek, 1.5f * o.nosy * (0.35f + 0.65f * o.bold));
    if (sea.lamp_on > 0.3f && size(sea.lamp - o.at) < 700)
        may(One::Bask, 0.9f * o.bold * sea.lamp_on);
    float at = all * o.chance();
    for (int i = 0; i < n; i++)
        if ((at -= can[i].weight) <= 0) {
            if (can[i].act == One::Look || can[i].act == One::Sit || can[i].act == One::Nap)
                o.spot = can[i].with;
            else
                o.other = can[i].with;
            begin(o, can[i].act, sea, now);
            if (o.act == One::Catch && o.other >= 0) {      /* it takes two: that one runs */
                One &p = m_all[(size_t)o.other];
                if (p.act != One::Flee && p.act != One::Nap && p.act != One::Catch) {
                    p.other = (int)(&o - m_all.data());
                    begin(p, One::Catch, sea, now);
                    p.chased = true, p.until = o.until;
                    o.chased = false;
                    p.flash = o.flash = 1;
                } else {
                    begin(o, One::Follow, sea, now);
                }
            }
            return;
        }
    begin(o, One::Roam, sea, now);
}

void Brood::act(One &o, const Sea &sea, double now, float dt)
{
    const gfx::Rect &r = sea.room;
    const float S = o.s(), e = o.energy;
    if (o.leaves) {
        const bool left = o.at.x < r.x + r.w / 2;
        swim(o, {left ? r.x - 260 : r.x + r.w + 260, o.at.y - 60}, 2.2f, dt, now);
        return;
    }
    if (now > o.until)
        decide(o, sea, now);
    if (o.act == One::Follow || o.act == One::Catch || o.act == One::Hello)
        if (o.other < 0 || o.other >= (int)m_all.size() || m_all[(size_t)o.other].leaves || &m_all[(size_t)o.other] == &o)
            begin(o, One::Roam, sea, now);
    Point goal = o.to;
    float pace = o.pace;
    const auto into = [&](Point p, float in = 0) { return Point{limit(p.x, r.x + in, r.x + r.w - in), limit(p.y, r.y + in, r.y + r.h - in)}; };
    switch (o.act) {
    case One::Drift:
        pace = o.pace;
        if (o.chance() < dt * 0.1f)
            o.to_z = limit(o.z + o.between(-0.2f, 0.2f), 0.05f, 0.75f);
        break;
    case One::Roam:
        if (o.wait > 0) {
            o.wait -= dt;
            goal = o.at + o.v * 0.5f;
            pace = 0.5f;
        } else if (size(o.at - o.to) < 1.2f * S) {
            if (o.legs-- <= 0) {
                o.until = now;
                break;
            }
            const float far = o.between(3, 11) * S + 60, w = o.between(0, 2 * kPi);
            o.to = into({o.at.x + far * std::cos(w), o.at.y + 0.7f * far * std::sin(w)}, 40);
            o.to_z = limit(o.z + o.between(-0.3f, 0.3f), 0.05f, 0.8f);
            o.pace = o.between(0.7f, 1.3f) + o.between(0, 1.5f) * e;
            o.wait = o.chance() < 0.35f ? o.between(0.5f, 2.2f) : 0;
        }
        break;
    case One::Look: {                   /* some way off, going slowly round it, nearer the more curious it is */
        const Sea::Spot &t = sea.sights[(size_t)std::min(o.spot, (int)sea.sights.size() - 1)];
        o.way += o.side * dt * (0.10f + 0.20f * e) + 0.25f * dt * drift(now * 0.23, 900 + o.own);
        const float far = t.wide + S * (1.9f - 0.8f * o.nosy * clamp01((float)(now - o.since) / 8));
        const float w = std::remainder(o.way, 2 * kPi);
        goal = into({t.at.x + far * std::cos(w), t.at.y - std::fabs(far * std::sin(w)) * 0.9f - 0.2f * S}, 30);
        pace = 1.1f;
        o.to_z = 0.42f;
        break;
    }
    case One::Sit:
    case One::Nap: {
        const Sea::Spot &t = sea.seats[(size_t)std::min(o.spot, (int)sea.seats.size() - 1)];
        const float d = size(t.at - o.at);
        goal = {t.at.x, t.at.y - (d > 1.5f * S ? 1.1f : 0.06f) * S};    /* from above, then down on it */
        pace = d > 3 * S ? 1.3f : 0.7f;
        o.to_z = 0.5f;
        break;
    }
    case One::Follow: {                 /* a little behind it, on one side */
        const One &p = m_all[(size_t)o.other];
        const Point back = size(p.v) > 6 ? unit(p.v) * -1.f : Point{o.side, 0.2f};
        goal = into(p.at + back * (1.4f * (S + p.s())) + Point{-back.y, back.x} * (0.6f * S * drift(now * 0.4, 300 + o.own)));
        pace = 1.5f + 0.8f * e;
        o.to_z = p.z;
        if (size(goal - o.at) > 1100)
            o.until = now;
        break;
    }
    case One::Catch: {
        One &p = m_all[(size_t)o.other];
        if (p.act != One::Catch) {
            o.until = now;
            break;
        }
        if (o.chased) {                 /* away, but not out of the way, and with a hook now and then */
            const Point away = unit(o.at - p.at);
            if (o.chance() < dt * 0.8f)
                o.side = -o.side;
            const Point mid = into(o.at, 180) - o.at;
            goal = into(o.at + (away + Point{-away.y, away.x} * (0.8f * o.side)) * (4 * S) + mid * 2.f, 30);
            pace = 2.1f + 1.0f * e;
        } else {
            goal = p.at + p.v * 0.25f;
            pace = 2.4f + 1.0f * e;
            if (size(p.at - o.at) < 0.8f * (S + p.s()) && now - o.since > 1) {      /* got it: now the other way round */
                std::swap(o.chased, p.chased);
                o.since = p.since = now;
                o.flash = p.flash = 1;
                o.v = o.v - unit(p.at - o.at) * (1.2f * S), p.v = p.v + unit(p.at - o.at) * (1.4f * p.s());
                p.spinning += p.between(-7, 7);
            }
        }
        o.to_z = p.z;
        break;
    }
    case One::Loop:                     /* head over heels: it only steers, and beats as it can */
        o.way += o.side * dt * (2.6f + 1.4f * e);
        goal = o.at + Point{std::sin(o.way), -std::cos(o.way)} * (4 * S);
        pace = 2.6f;
        if (std::fabs(o.way) > 2 * kPi)
            o.until = now;
        break;
    case One::Flee:
        pace = 3.6f;
        goal = into(o.to, 10);
        break;
    case One::Hello: {                  /* side by side, and a light each in turn */
        One &p = m_all[(size_t)o.other];
        const Point off = unit(o.at - p.at);
        goal = into(p.at + Point{off.x, off.y * 0.4f} * (1.05f * (S + p.s())));
        pace = 1.2f;
        o.to_z = p.z;
        if (size(goal - o.at) < 1.2f * S && (float)(now - o.since) > 0.8f + 0.7f * (float)o.told && o.told < 6) {
            (o.told % 2 ? p : o).flash = 1;
            One &l = o.told % 2 ? p : o;
            l.light[0] = {0, 1.6f, l.between(1, 5)};
            o.told++;
        }
        break;
    }
    case One::Glass:                    /* up to the glass: who is there? */
        o.to_z = now - o.since < o.until - o.since - 2.5 ? 1.25f : 0.5f;
        goal = o.to;
        pace = 1.1f;
        break;
    case One::Peek: {
        const gfx::Rect &c = sea.chosen;
        if (c.w <= 0 || sea.chosen_since > o.since + 0.2) {     /* it is gone, or another */
            o.until = std::min(o.until, now + 0.6);
            goal = o.at;
            break;
        }
        const float edge = o.side < 0 ? c.x : c.x + c.w, in = 0.15f + 0.22f * drift(now * 0.35, 700 + o.own);
        goal = into({edge + o.side * S * in, c.y + c.h * o.way});
        pace = 1.2f;
        o.to_z = 0.55f;
        break;
    }
    case One::Eat: {                    /* as long as it is there, and nobody else had it */
        size_t best = sea.food.size();
        for (size_t i = 0; i < sea.food.size(); i++)
            if (size(sea.food[i] - o.to) < 40)
                best = i;
        if (best == sea.food.size()) {
            o.until = now;
            break;
        }
        goal = o.to = sea.food[best];
        pace = 1.9f + 0.9f * e;
        o.to_z = 0.5f;
        break;
    }
    case One::Bask:                     /* round and round in the light */
        o.way += o.side * dt * (0.5f + 0.7f * e);
        goal = into(sea.lamp + Point{std::cos(o.way) * 2.2f, std::sin(o.way) * 1.1f} * S);
        pace = 1.4f;
        if (sea.lamp_on < 0.2f)
            o.until = std::min(o.until, now + 1.0);
        break;
    }
    /* Off what there is to read: round it, not through. */
    const gfx::Rect &q = sea.quiet;
    if (q.w > 0 && o.act != One::Flee) {
        const float in = 0.8f * S;
        const auto inside = [&](Point p) { return p.x > q.x - in && p.x < q.x + q.w + in && p.y > q.y - in && p.y < q.y + q.h + in; };
        const auto out_of = [&](Point p) {
            const float l = p.x - (q.x - in), r2 = q.x + q.w + in - p.x, u = p.y - (q.y - in), d2 = q.y + q.h + in - p.y, least = std::min(std::min(l, r2), std::min(u, d2));
            const bool left = q.x - in > r.x + S, right = q.x + q.w + in < r.x + r.w - S;
            if (least == r2 && right)
                return Point{q.x + q.w + in + 20, p.y};
            if (least == l && left)
                return Point{q.x - in - 20, p.y};
            return least == u || (least != d2 && u < d2) ? Point{p.x, q.y - in - 20} : Point{p.x, q.y + q.h + in + 20};
        };
        if (inside(o.at))
            goal = out_of(o.at), pace = std::max(pace, 1.6f);
        else if (inside(goal))
            goal = out_of(goal);
    }
    swim(o, goal, pace, dt, now);
}

void Brood::rush(Point at, Point way, float reach, float much)
{
    for (One &o : m_all) {
        const float d = size(o.at - at), part = much * smoothstep(1.2f - d / std::max(1.f, reach)) * (0.4f + 0.6f * o.z);
        if (part <= 0.02f)
            continue;
        o.v = o.v + way * part;                             /* the water goes along */
        o.turning += o.between(-1, 1) * 2.2f * part;
        if (part * (1.3f - o.bold) * (1 - 0.9f * o.used) > 0.35f * o.chance() + 0.08f && o.act != One::Flee) {
            const Point away = unit(o.at - at + Point{o.between(-40, 40), o.between(-60, 10)});
            const Sea none;
            const double now = o.since;
            begin(o, One::Flee, none, now);
            o.until = -1;                                   /* (live() sets when) */
            o.to = o.at + away * (o.between(4, 8) * o.s());
            o.beat = 0, o.depth = 1.3f, o.effort = 1;
            o.asleep = 0;
            o.flash = 1;
        }
        o.used = std::min(1.f, o.used + 0.25f * part);
    }
}

/* --- its body --------------------------------------------------------------------------------- */

/* Towards there. All it can do is turn, and beat: harder and quicker the more there is to do. */
void Brood::swim(One &o, Point there, float pace, float dt, double now)
{
    const float S = o.s();
    const Point far = there - o.at;
    const float d = size(far) / S;
    /* the speed it would like, in bells a second, and what is missing of it */
    const Point want = unit(far) * (std::min(pace, 0.9f * d) * S);
    const Point miss = want - o.v;
    Point lean = miss * (1 / S) + Point{0, -0.55f - 0.25f * o.asleep};
    lean.x += 0.10f * drift(now * 0.31, 50 + o.own);
    const float to = std::atan2(lean.x, -lean.y), effort = clamp01(size(miss) / S / 2.2f + (miss.y < -0.1f * S ? 0.22f : 0.f)) * (1 - 0.85f * o.asleep);
    o.effort = ease(o.effort, effort, effort > o.effort ? 5 : 1.6f, dt);
    const float quick = std::sqrt(46 / std::max(16.f, S));  /* the small ones beat quicker */
    const float every = (3.4f - 2.6f * o.effort) * (1 + 1.3f * o.asleep) / quick;
    o.beat += dt * o.haste / std::max(0.36f, every);
    if (o.beat >= 1) {
        o.beat -= std::floor(o.beat);
        o.haste = o.between(0.78f, 1.28f);
        o.depth = (0.42f + 0.85f * o.effort) * o.between(0.8f, 1.2f) * (1 - 0.4f * o.asleep);
    }
    const int steps = std::max(1, (int)std::ceil(dt * 90));
    const float h = dt / (float)steps, beats = o.haste / std::max(0.36f, every);
    for (int i = 0; i < steps; i++) {
        const float push = push_at(o.beat) * beats * o.depth;       /* over a beat: its depth */
        const float stiff = 3.5f + 9 * o.effort + 5 * push;
        o.turning += (turned(to - o.angle) * stiff - o.turning * 3.4f) * h;
        o.angle = turned(o.angle + o.turning * h);
        const Point up = top_of(o);
        o.v = o.v + up * (1.75f * S * push * h);
        o.v.y += 0.30f * S * h * (1 - 0.8f * o.asleep);             /* it sinks */
        /* the water holds it more across than along */
        const float along = o.v.x * up.x + o.v.y * up.y;
        const Point side = o.v - up * along;
        o.v = up * (along * std::exp(-0.95f * h)) + side * std::exp(-2.1f * h);
        o.v = o.v + Point{drift(now * 0.21, 10 + o.own), 0.6f * drift(now * 0.19, 30 + o.own)} * (0.10f * S * h);
        o.at = o.at + o.v * h;
        const Point behind = o.v * (-0.030f) - up * (0.02f * S * push);
        o.rim_v = o.rim_v + ((behind - o.rim) * 150 - o.rim_v * 5.5f) * h;
        o.rim = o.rim + o.rim_v * h;
    }
    const float most = 0.16f * S, r = size(o.rim);
    if (r > most)
        o.rim = o.rim * (most / r);
    /* sitting: it settles on its place, quite still */
    if ((o.act == One::Sit || o.act == One::Nap) && d < 0.8f) {
        const float hold = 1 - std::exp(-2.6f * dt);
        o.at = mix(o.at, there, hold);
        o.v = o.v * (1 - hold);
    }
    o.vz += ((o.to_z - o.z) * 1.1f - o.vz * 1.9f) * dt;
    o.z = limit(o.z + o.vz * dt, 0, 1.4f);
    o.spinning = ease(o.spinning, 0.25f * drift(now * 0.13, 70 + o.own), 1.1f, dt);
    o.spin = std::fmod(o.spin + (0.12f + o.spinning) * dt, 2 * kPi);
}

/* What hangs from it: ropes in the water. */
void Brood::trail(One &o, float dt, double now)
{
    const float S = o.s();
    const int steps = std::max(1, (int)std::ceil(dt * 80));
    const float h = dt / (float)steps, keep = std::exp(-3.0f * h), jet = push_at(o.beat) * o.depth;
    const Point up = top_of(o);
    for (int k = 0; k < o.ropes; k++) {
        const Root at = root_of(o, k);
        const float wide = 0.5f * width_of(o), link = length_of(o, k) * S / (One::kKnots - 1);
        const Point root = on_body(o, at.x * wide, 0.02f), was = o.rope[k][0];
        Point *p = o.rope[k], *v = o.rope_v[k];
        if (!o.hung) {
            for (int j = 0; j < One::kKnots; j++)
                p[j] = root - up * (link * (float)j), v[j] = {0, 0};
            continue;
        }
        for (int i = 1; i <= steps; i++) {
            Point x[One::kKnots];
            x[0] = mix(was, root, (float)i / (float)steps);
            for (int j = 1; j < One::kKnots; j++) {
                const float t = (float)j / (One::kKnots - 1);
                Point a{0, 2.1f * S};
                a = a + Point{drift(now * 0.5 + t * 0.8, 200 + 8 * o.own + (uint32_t)k), 0.4f * drift(now * 0.45 + t * 0.8, 500 + 8 * o.own + (uint32_t)k)} * (2.2f * S * t * (1 - 0.7f * o.asleep));
                a = a - up * (0.8f * S * jet * (1 - 0.5f * t));
                v[j] = v[j] * keep + a * h;
                x[j] = p[j] + v[j] * h;
            }
            for (int pass = 0; pass < 3; pass++) {
                x[1] = mix(x[1], x[0] - up * link, 0.25f);
                for (int j = 1; j < One::kKnots; j++) {
                    const Point d = x[j] - x[j - 1];
                    const float l = std::max(1e-3f, size(d));
                    const Point fix = d * ((l - link) / l * (j == 1 ? 1.f : 0.5f));
                    x[j] = x[j] - fix;
                    if (j > 1)
                        x[j - 1] = x[j - 1] + fix;
                }
            }
            for (int j = 1; j < One::kKnots; j++) {
                v[j] = (x[j] - p[j]) * (1 / h);
                const float l = size(v[j]);
                if (l > 14 * S)
                    v[j] = v[j] * (14 * S / l);
                p[j] = x[j];
            }
            p[0] = x[0];
        }
    }
    o.hung = true;
}

void Brood::live(const Sea &sea, double now, float dt)
{
    if (!m_started) {
        m_started = true;
        m_born_at = now;
        for (int i = 0; i < m_many; i++) {
            m_all.emplace_back();
            born(m_all.back(), sea, now, true);
        }
    }
    /* more, or fewer: one at a time */
    int stay = 0;
    for (const One &o : m_all)
        stay += !o.leaves;
    if (stay < m_many && now > m_born_at && m_all.size() < 24) {
        m_all.emplace_back();
        born(m_all.back(), sea, now, false);
        m_born_at = now + m_all.back().between(0.3f, 1.6f);
    } else if (stay > m_many) {
        for (One &o : m_all)
            if (!o.leaves) {
                o.leaves = true;
                break;
            }
    }
    for (size_t i = m_all.size(); i-- > 0;)
        if (m_all[i].leaves && (m_all[i].at.x < sea.room.x - 200 || m_all[i].at.x > sea.room.x + sea.room.w + 200)) {
            m_all.erase(m_all.begin() + (long)i);
            for (One &o : m_all)
                o.other = o.other == (int)i ? -1 : o.other > (int)i ? o.other - 1 : o.other;
        }
    if (dt < 1e-5f)
        return;
    for (One &o : m_all) {
        o.bored.resize(sea.sights.size(), 0);
        if (o.act == One::Flee && o.until < 0)
            o.since = o.startled = now, o.until = now + o.between(1.0f, 2.4f);
        if ((o.act == One::Look && (o.spot < 0 || sea.sights.empty())) || ((o.act == One::Sit || o.act == One::Nap) && (o.spot < 0 || sea.seats.empty())))
            begin(o, One::Roam, sea, now);
        o.seen = ease(o.seen, 1, 0.8f, dt);
        mood(o, sea, now, dt);
        act(o, sea, now, dt);
        trail(o, dt, now);
    }
    /* they do not swim through one another */
    for (size_t i = 0; i < m_all.size(); i++)
        for (size_t j = i + 1; j < m_all.size(); j++) {
            One &a = m_all[i], &b = m_all[j];
            if (std::fabs(a.z - b.z) > 0.35f)
                continue;
            const Point d = b.at - a.at;
            const float l = std::max(1.f, size(d)), least = 0.55f * (a.s() + b.s());
            if (l < least) {
                const Point off = d * ((least - l) / l * 1.8f * dt);
                a.v = a.v - off * 2.f, b.v = b.v + off * 2.f;
            }
        }
}

/* --- how it looks -------------------------------------------------------------------------------- */

static void draw_one(gfx::Drawing &d, const One &o, const Brood::Ink &ink, float strength)
{
    using gfx::Inked;
    const float S = o.s(), wide = 0.5f * width_of(o), high = height_of(o);
    /* what is far off is thin and dim: the water is between */
    const float near = clamp01(o.z), a = o.seen * strength * (0.30f + 0.62f * near) * (1 - 0.45f * o.asleep);
    const float w = std::max(0.9f, S * 0.030f), lit = clamp01(o.flash) * (1 - 0.5f * o.asleep);
    const bool fine = S > 30;
    if (a < 0.02f)
        return;
    const float q = squeeze_at(o.beat) * o.depth, glow = (0.55f + 0.35f * q + 0.9f * lit) * ink.glow * (1 - 0.6f * o.asleep);
    const Point mid = on_body(o, 0, 0.42f * high);
    d.glow(mid, 1.35f * S, 1.25f * S, alpha(ink.line, 0.16f * a * glow));

    /* the ropes behind it, its back, the light in it, its front, the ropes before it */
    const auto ropes = [&](bool before) {
        for (int k = 0; k < o.ropes; k++) {
            const Root at = root_of(o, k);
            if ((at.near > 0) != before)
                continue;
            const bool arm = o.ropes > 5 && k % 3 == 1;
            const uint32_t c = arm ? alpha(ink.pale, 0.55f * a) : alpha(ink.line, (before ? 0.95f : 0.45f) * a);
            Inked p[3 * (One::kKnots - 1) + 1];
            int n = 0;
            const Point *r = o.rope[k];
            const float jog = arm ? 0 : 0.05f * S * (k % 2 ? 1 : -1);       /* the bends of a circuit's lines */
            for (int j = 0; j + 1 < One::kKnots; j++) {
                const Point u = unit(r[j + 1] - r[j]), side{-u.y, u.x};
                const auto off = [&](float t) { return t < 0.30f ? 0.f : t < 0.62f ? jog : t < 0.84f ? -0.6f * jog : 0.3f * jog; };
                const float t0 = (float)j / (One::kKnots - 1), t1 = (float)(j + 1) / (One::kKnots - 1);
                if (!j)
                    p[n++] = {r[0].x, r[0].y, w, c};
                if (off(t0) != off(t1)) {
                    const Point m = mix(r[j], r[j + 1], 0.45f);
                    p[n++] = {m.x + side.x * off(t0), m.y + side.y * off(t0), w, c};
                    const Point m2 = m + u * (0.03f * S);
                    p[n++] = {m2.x + side.x * off(t1), m2.y + side.y * off(t1), w, c};
                }
                const Point e = r[j + 1] + side * off(t1);
                p[n++] = {e.x, e.y, w * (1 - 0.35f * t1), alpha(c, 1 - 0.35f * t1)};
            }
            d.line(p, n);
            if (!arm) {
                const Point e{p[n - 1].x, p[n - 1].y};
                Point ring[7];
                const float dot = 1.25f * w;
                for (int i = 0; i < 7; i++)
                    ring[i] = {e.x + dot * std::cos(2 * kPi * (float)i / 7), e.y + dot * std::sin(2 * kPi * (float)i / 7)};
                d.shape(ring, 7, e, alpha(ink.line, a), alpha(ink.line, a));
            }
            const One::Light &l = o.light[k % 3];
            if (l.t < 1 && !arm && k < 3) {
                const float f = l.t * (One::kKnots - 1);
                const int j = std::min(One::kKnots - 2, (int)f);
                const Point at_ = mix(r[j], r[j + 1], f - (float)j);
                d.glow(at_, 3.4f * w + 2, 3.4f * w + 2, alpha(ink.pale, 0.95f * a));
            }
        }
    };
    ropes(false);

    constexpr int kArc = 13, kRim = 21;
    Point out[kArc + kRim];
    int n = 0;
    for (int i = 0; i < kArc; i++) {                 /* over its top, from the left */
        const float t = -kPi / 2 + kPi * (float)i / (kArc - 1), c = std::cos(t);
        out[n++] = on_body(o, wide * std::sin(t) * (1 + 0.05f * (1 - c)), high * std::pow(std::max(0.f, c), 0.78f));
    }
    const int lobes = o.ropes + 1;
    const float bow = 0.055f + 0.05f * near;         /* it is seen from a little above */
    for (int i = 1; i < kRim - 1; i++) {             /* and back along its rim */
        const float t = 1 - 2 * (float)i / (kRim - 1), lobe = std::fabs(std::sin((t + 1) * 0.5f * kPi * (float)lobes));
        out[n++] = on_body(o, wide * t * 1.05f, -bow * std::sqrt(std::max(0.f, 1 - t * t)) - 0.055f * lobe);
    }
    d.shape(out, n, on_body(o, 0, 0.3f * high), alpha(ink.deep, 0.62f * a), alpha(ink.deep, 0.40f * a));
    d.glow(on_body(o, 0, 0.40f * high), 0.36f * S, 0.34f * S, alpha(ink.core, (0.42f + 0.5f * lit + 0.18f * q) * a * (1 - 0.5f * o.asleep)));
    const int ribs = fine ? 5 : 3;
    for (int i = 0; i < ribs; i++) {
        const float x = std::sin(o.spin * 0.5f + kPi * (float)i / (float)ribs);     /* (the back's show through as the front's go by) */
        Inked p[8];
        for (int j = 0; j < 8; j++) {
            const float t = kPi / 2 * (float)j / 7;
            const Point e = on_body(o, wide * x * std::sin(t) * 1.02f, high * std::pow(std::max(0.f, std::cos(t)), 0.78f) - (j == 7 ? 0.05f : 0.f));
            p[j] = {e.x, e.y, 0.55f * w, alpha(ink.line, (0.16f + 0.30f * (float)j / 7) * a)};
        }
        d.line(p, 8);
    }
    Inked edge[kArc + kRim];
    for (int i = 0; i < n; i++)
        edge[i] = {out[i].x, out[i].y, i < kArc ? w * 1.15f : w * 0.9f, alpha(lit > 0.02f ? ink.core : ink.line, (i < kArc ? 1.f : 0.85f) * a)};
    d.line(edge, n, true);
    {   /* the wet of it */
        Inked g[6];
        for (int i = 0; i < 6; i++) {
            const float t = -1.02f + 0.55f * (float)i / 5;
            const Point e = on_body(o, 0.80f * wide * std::sin(t), 0.84f * high * std::pow(std::cos(t), 0.78f));
            g[i] = {e.x, e.y, w * 1.1f * std::sin(kPi * (0.12f + 0.76f * (float)i / 5)), alpha(ink.pale, 0.34f * a)};
        }
        d.line(g, 6);
    }
    if (fine)
        for (int i = 0; i < lobes; i += 2) {         /* pads along its rim */
            const float t = -1 + 2 * (float)i / (float)lobes;
            const Point e = on_body(o, wide * t * 1.04f, -bow * std::sqrt(std::max(0.f, 1 - t * t)));
            d.glow(e, 1.8f * w, 1.8f * w, alpha(ink.pale, 0.8f * a));
        }
    ropes(true);
    const Point tip = on_body(o, 0, high);
    d.glow(tip, 2.4f * w, 2.4f * w, alpha(ink.pale, (0.55f + 0.45f * lit) * a));
}

void Brood::draw(const Ink *inks, int n, Which which, float strength, float dx) const
{
    gfx::Drawing &d = m_drawing[which];
    d.clear();
    static std::vector<const One *> order;
    order.clear();
    for (const One &o : m_all) {
        const float glass = clamp01((o.z - 0.95f) / 0.12f);      /* (it goes over from before the page to behind it) */
        if (which == AtGlass ? glass > 0 : glass < 1 && (o.z > 0.5f) == (which == Near))
            order.push_back(&o);
    }
    std::sort(order.begin(), order.end(), [](const One *a, const One *b) { return a->z < b->z; });
    for (const One *o : order) {
        const float glass = clamp01((o->z - 0.95f) / 0.12f);
        draw_one(d, *o, inks[o->own % (uint32_t)std::max(1, n)], which == AtGlass ? glass : 1 - glass);
    }
    if (!d.empty())
        d.draw(dx, 0, strength);
}

} // namespace ui
