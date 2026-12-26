/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1, JELLY5_FRIENDS_V1: brood.h has what this is.
 */
#include "ui/brood.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>
#include <ctime>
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
float limit(float v, float a, float b) { return std::max(a, std::min(b, v)); }
float ease(float v, float to, float rate, float dt) { return v + (to - v) * (1 - std::exp(-rate * dt)); }
Point middle(const gfx::Rect &r) { return {r.x + r.w / 2, r.y + r.h / 2}; }
bool in(const gfx::Rect &r, Point p, float by = 0) { return p.x > r.x - by && p.x < r.x + r.w + by && p.y > r.y - by && p.y < r.y + r.h + by; }
Point speed(const One &o) { return {o.v.x, -o.v.y}; }           /* on the screen */
int64_t the_time() { return (int64_t)std::time(nullptr); }

} // namespace

static float s_current = 0;
void current_is(float much) { s_current = much; }

Point current_at(Point at, double now)
{
    const float x = at.x * 0.0021f, y = at.y * 0.0026f;
    const float hard = 46 * s_current * (0.75f + 0.35f * drift(now * 0.11 + y, 6));
    return {hard + 10 * drift(now * 0.021, 1) + 9 * drift(now * 0.043 + y, 2) + 5 * drift(now * 0.09 + 2 * x, 3), 4 * drift(now * 0.031 + x, 4) + 3 * drift(now * 0.08 + 2 * y, 5)};
}

void Sea::look(const World::See &s)
{
    static const std::vector<gfx::Rect> none;
    cards = s.cards ? *s.cards : none;
    food.clear();
    if (s.food)
        food = *s.food;
    quiet = s.quiet;
    chosen = s.eye, chosen_since = s.eye_since;
    finger = s.finger, finger_on = s.finger_on;
    lured = s.lured;
    const float h = s.hour < 12 ? s.hour + 24 : s.hour;
    late = clamp01((h - 23.5f) / 1.5f) * clamp01((30 - h) / 1.5f);
}

float One::chance()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (float)(seed >> 8) / 16777216.f;
}

void Brood::set(int many, float lively, bool ours)
{
    m_many = std::max(0, std::min(16, many));
    m_lively = clamp01(lively);
    m_ours = ours && friends::began();
}

const One *Brood::find(uint32_t who) const
{
    for (const One &o : m_all)
        if (o.who == who && who)
            return &o;
    return nullptr;
}

const One *Brood::player() const
{
    for (const One &o : m_all)
        if (o.act == One::Play && !o.leaves && size(o.at - o.to) < 0.6f * o.s())
            return &o;
    return nullptr;
}

void Brood::press(uint32_t who, float pleased)
{
    for (One &o : m_all)
        if (o.who == who && who) {
            o.beat = 0.02f, o.depth = 1.0f, o.haste = 1.6f;
            o.flash = std::max(o.flash, pleased);
        }
}

void Brood::enough(uint32_t who, bool disgusted)
{
    for (One &o : m_all)
        if (o.who == who && who && o.act == One::Play) {
            o.until = -1;
            if (disgusted)
                o.tumble({0, 0, o.between(-6, 6)}), o.spinning += o.between(-5, 5), o.flash = 1;
        }
}

/* He looks at it. It says hello, in light; and if it is not shy, or knows him, it comes to see him too. */
void Brood::look_at(uint32_t own, double now)
{
    for (One &o : m_all) {
        if (o.own != own || o.leaves || o.fades || o.act == One::Pass || o.act == One::Together)
            continue;
        o.flash = 1, o.asleep = std::min(o.asleep, 0.4f);
        o.spinning += o.between(-1.6f, 1.6f);
        if (friends::Friend *f = friends::by(o.who))
            o.tame = f->tame = std::min(1.f, o.tame + 0.004f);
        if (o.act != One::Glass && o.size < 150 && o.chance() < 0.25f + 0.45f * o.bold + 0.5f * o.tame) {
            o.act = One::Glass, o.since = now, o.until = now + o.between(7, 13) + 5 * o.tame, o.card.w = 0, o.spot = -1;
            o.to = o.at, o.tired_of_glass = 1;
        } else if (o.act != One::Glass && o.bold + o.tame < 0.5f) {     /* a shy one turns aside a little */
            o.push({(o.chance() < 0.5f ? -1 : 1) * 1.2f * o.s(), 0.5f * o.s(), 0});
        }
    }
}

void Brood::thrill(Point at, float reach)
{
    for (One &o : m_all)
        if (size(o.at - at) < reach && o.asleep < 0.4f) {
            o.flash = 1, o.energy = std::min(1.f, o.energy + 0.3f);
            o.push({0, o.between(0.4f, 1.1f) * o.s(), 0});
            o.spinning += o.between(-3, 3);
        }
}

/* One more: it comes in from the side, or out of the dark. at_once: it has been there all along. */
void Brood::born(One &o, const Sea &sea, double now, bool at_once)
{
    const uint32_t n = m_next++;
    o.seed = ((uint32_t)(int64_t)(now * 1e6) * 2654435761u) ^ (n * 0x9e3779b9u) ^ (uint32_t)((uintptr_t)this >> 4) ^ o.who;
    o.seed = o.seed ? o.seed : 1;
    for (int i = 0; i < 9; i++)
        o.chance();
    const uint32_t own = o.own;
    const gfx::Rect &r = sea.room;
    const friends::Friend *f = friends::by(o.who);
    if (f) {
        o.kind = f->kind;
        o.bold = f->bold(), o.lazy = f->lazy(), o.social = f->social(), o.nosy = 0.15f + 0.85f * f->nosy();
        o.size = f->size(the_time());
        o.tame = f->tame, o.used = 0.6f * f->tame;
    } else {
        o.bold = o.chance(), o.lazy = o.chance(), o.social = o.chance(), o.nosy = o.between(0.15f, 1);
        if (!o.guest) {
            o.kind = m_mixed > 0 && o.chance() < m_mixed ? any_of(Kind::Uncommon, o.chance()) : o.chance() < 0.3f ? (int)Kind::Wire : any_of(Kind::Common, o.chance());
            const Kind &k = kind_of(o.kind);
            o.size = k.small + (k.large - k.small) * std::pow(o.chance(), 1.6f);
        }
    }
    const float deep = o.between(0.08f, 0.7f);
    Point at;
    if (at_once) {
        at = {o.between(r.x + 60, r.x + r.w - 60), o.between(r.y + 80, r.y + r.h - 60)};
        o.seen = 1;
    } else {
        const bool left = o.chance() < 0.5f;
        at = {left ? r.x - 60 - o.size : r.x + r.w + 60 + o.size, o.between(r.y + 0.25f * r.h, r.y + 0.9f * r.h)};
        o.side = left ? 1.f : -1.f;
    }
    o.put(at, deep, f ? f->id : o.guest ? own : o.seed);
    if (!at_once)
        o.v = {o.side * o.size, 0, 0}, o.up = jelly::unit({o.side, 0.5f, 0});
    o.to_z = deep;
    o.energy = o.mood = o.between(0.3f, 0.9f);
    o.mood_until = now + o.between(5, 30);
    o.slept = now - o.between(0, 200);
    o.hunger = o.between(0, 1);
    o.bored.assign(sea.sights.size(), 0);
    for (float &b : o.bored)
        b = o.chance() < 0.5f ? o.between(0, 0.9f) : 0;
    begin(o, One::Roam, sea, now);
}

/* Somebody who does not live here. */
void Brood::come(const Sea &sea, double now)
{
    const friends::Visit v = friends::visit();
    if (v.kind < 0)
        return;
    const Kind &k = kind_of(v.kind);
    m_all.emplace_back();
    One &o = m_all.back();
    o.guest = true;
    o.kind = v.kind, o.size = v.size, o.own = v.seed;
    o.of = v.size / (0.5f * (k.small + k.large));
    born(o, sea, now, false);
    o.bold = 0.4f + 0.6f * o.bold, o.nosy = 0.5f + 0.5f * o.nosy, o.lazy *= 0.6f;
    o.until_home = now + o.between(170, 380);
    if (v.kind == Kind::Sky || v.kind == Kind::Aurora) {        /* it goes by, far off, and is in no hurry */
        o.z = o.to_z = sea.passes_z > -1 ? sea.passes_z : v.kind == Kind::Sky ? 0.06f : 0.14f;
        const bool left = o.at.x < sea.room.x + sea.room.w / 2;
        o.side = left ? 1.f : -1.f;
        o.at = {left ? sea.room.x - 0.9f * o.s() : sea.room.x + sea.room.w + 0.9f * o.s(), sea.room.y + sea.room.h * (sea.passes + o.between(-0.08f, 0.12f))};
        o.put(o.at, o.z, v.seed);
        o.up = jelly::unit({o.side * 0.9f, 0.6f, 0});
        begin(o, One::Pass, sea, now);
        o.side = left ? 1.f : -1.f;         /* (that is the way it is going, until it is through) */
        o.v = {o.side * 0.4f * o.s(), 0, 0};
        o.until_home = now + 900;
    }
}

/* The one it likes best of those about, or who is nearest. */
int Brood::friend_near(const One &o, float within) const
{
    const friends::Friend *f = friends::by(o.who);
    int best = -1;
    float least = within;
    for (size_t i = 0; i < m_all.size(); i++) {
        const One &p = m_all[i];
        if (&p == &o || p.leaves || p.asleep > 0.3f || std::fabs(p.z - o.z) > 0.5f || p.act == One::Pass)
            continue;
        float d = size(p.at - o.at);
        if (d > within)
            continue;
        if (f) {
            const auto l = f->likes.find(p.who);
            d /= 1 + 3 * (l == f->likes.end() ? 0.f : l->second);
        }
        d /= p.guest ? 1.8f : 1;            /* (a stranger is worth a look) */
        if (d < least)
            least = d, best = (int)i;
    }
    return best;
}

void Brood::together(One &a, One &b, float much)
{
    if (a.who && b.who)
        friends::met(a.who, b.who, much);
}

/* Somewhere near where there is nothing before it, so that it can be seen. */
Point Brood::open_water(One &o, const Sea &sea, float far) const
{
    const gfx::Rect &r = sea.room;
    const float S = o.s(), edge = std::min(0.5f * S, 60.f);
    Point p = o.at;
    for (int i = 0; i < 9; i++) {
        const float w = o.between(0, 2 * kPi), l = far * (0.4f + 0.6f * o.chance()) * (1 + 0.12f * (float)i);
        p = {limit(o.at.x + l * std::cos(w), r.x + edge, r.x + r.w - edge), limit(o.at.y + 0.7f * l * std::sin(w), r.y + edge, r.y + r.h - edge)};
        if (sea.quiet.w > 0 && in(sea.quiet, p, 0.5f * S))
            continue;
        if (std::none_of(sea.cards.begin(), sea.cards.end(), [&](const gfx::Rect &c) { return in(c, p, 0.1f * S); }))
            break;
    }
    return p;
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
    o.used = ease(o.used, 0.6f * o.tame, 0.07f, dt);
    o.tired_of_glass = ease(o.tired_of_glass, 0, 0.008f + 0.010f * o.tame, dt);
    o.tired_of_finger = ease(o.tired_of_finger, 0, 0.03f, dt);
    o.hunger = std::min(1.f, o.hunger + dt * 0.012f);
    o.shaken = ease(o.shaken, 0, 1.6f, dt);
    for (size_t i = 0; i < o.bored.size(); i++) {
        const bool at_it = o.act == One::Look && o.spot == (int)i && now - o.since > 2;
        o.bored[i] = at_it ? std::min(1.f, o.bored[i] + dt * (0.16f - 0.08f * o.nosy)) : ease(o.bored[i], 0, 0.006f + 0.008f * o.nosy, dt);
    }
    const bool nap = o.act == One::Nap && now - o.since > 3 && size(speed(o)) < 0.9f * o.s();
    const float was = o.asleep;
    o.asleep = ease(o.asleep, nap ? 1.f : 0.f, nap ? 0.35f : 2.2f, dt);
    friends::Friend *f = friends::by(o.who);
    if (o.asleep > 0.7f) {
        if (was <= 0.7f && f)
            f->naps++;
        o.slept = now;
    }
    if (f) {        /* it gets used to him: most at the glass, some of it only by the time that goes */
        o.tame = std::min(1.f, o.tame + dt * (o.z > 0.95f ? 0.0010f : 0.00002f));
        f->tame = o.tame;
    }
    /* how long its ropes are: out when it lets itself sink, in when it is afraid */
    const float out = o.act == One::Drift ? 1.28f : o.act == One::Flee ? 0.55f : o.act == One::Nap ? 0.80f : o.act == One::Catch ? 0.85f : 1.f;
    o.reach = ease(o.reach, out, out < o.reach ? 2.5f : 0.35f, dt);
    if (o.asleep < 0.3f && o.kind != Kind::Record && o.chance() < dt * 0.04f)
        o.spinning += (o.chance() < 0.5f ? -1 : 1) * o.between(0.6f, 2.4f);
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
    if (a != One::Sit && a != One::Nap && a != One::Hide && a != One::Peek)
        o.card.w = 0;
    friends::Friend *f = friends::by(o.who);
    switch (a) {
    case One::Drift:                    /* it lets itself sink with its ropes out, and a few lazy beats now and then */
        o.to = {limit(o.at.x + o.between(-2.5f, 2.5f) * S, r.x + 40, r.x + r.w - 40), limit(o.at.y + o.between(0.5f, 4) * S, r.y + 60, r.y + r.h - 30)};
        o.pace = o.between(0.12f, 0.45f);
        o.until = now + o.between(6, 15);
        if (o.kind == Kind::Upside) {   /* down to the bottom, and there on its back */
            o.to = {limit(o.at.x + o.between(-7, 7) * S, r.x + 1.2f * S, r.x + r.w - 1.2f * S), sea.floor - 6 - o.high()};
            o.pace = 1;
            o.until = now + o.between(30, 80);
        }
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
        o.until = now + (o.between(8, 20) + 16 * o.lazy) * (o.kind == Kind::Upside ? 2.5f : 1.f);
        break;
    case One::Nap:
        o.until = now + o.between(25, 60) + 60 * sea.late;
        break;
    case One::Follow:
        o.until = now + o.between(8, 24);
        break;
    case One::Catch:
        o.until = now + o.between(9, 20);
        if (f)
            f->games++;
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
    case One::Glass:                    /* where there is room to see it; near what he is on, if it dares */
        o.to = {limit(o.at.x + o.between(-260, 260), r.x + 0.12f * r.w, r.x + 0.88f * r.w), limit(o.at.y + o.between(-160, 90), r.y + 0.2f * r.h, r.y + 0.72f * r.h)};
        if (sea.chosen.w > 0 && o.chance() < 0.35f + 0.5f * o.tame)
            o.to = {limit(sea.chosen.x + (o.side < 0 ? -0.6f * S : sea.chosen.w + 0.6f * S), r.x + S, r.x + r.w - S), sea.chosen.y + sea.chosen.h * o.between(0.15f, 0.6f)};
        o.until = now + o.between(7, 13) + 5 * o.tame;
        o.tired_of_glass = 1;
        if (f)
            f->looks++;
        break;
    case One::Peek:                     /* on whichever side it is */
        if (o.card.w <= 0)
            o.card = sea.chosen;
        o.side = o.at.x < o.card.x + o.card.w / 2 ? -1.f : 1.f;
        o.way = o.between(0.12f, 0.62f);
        o.until = now + o.between(5, 12);
        break;
    case One::Bask:
        o.way = o.between(0, 6);
        o.until = now + o.between(6, 15);
        break;
    case One::Eat:
        o.until = now + o.between(6, 12);
        break;
    case One::Hide:
        o.until = now + o.between(2.5f, 7);
        break;
    case One::Finger:
        o.way = std::atan2(o.at.y - sea.finger.y, o.at.x - sea.finger.x);
        o.until = now + o.between(6, 14) + 10 * o.tame;
        break;
    case One::Play:
        o.until = now + 240;
        o.to = sea.pad;
        break;
    case One::Procession:
        o.until = now + 1e6;
        o.way = o.between(-1, 1);
        break;
    case One::Pass:
    case One::Together:
        o.until = now + 1e6;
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
        int with;                       /* another, a sight or a seat; */
        int card;                       /* or a poster */
    } can[40];
    int n = 0;
    float all = 0;
    const auto may = [&](One::Act a, float w, int with = -1, int card = -1) {
        w *= a == o.act ? 0.25f : a == o.before ? 0.6f : 1.f;
        if (w > 0.001f && n < (int)std::size(can))
            can[n++] = {a, w, with, card}, all += w;
    };
    const float e = o.energy, S = o.s(), awake = (float)(now - o.slept);
    const bool large = o.size > 150, lies = o.kind == Kind::Upside;
    const float likes = lies ? 2.6f : 1.f;  /* to sit somewhere */
    may(One::Drift, lies ? 3.2f : 0.35f + 0.6f * o.lazy * (1 - e));
    may(One::Roam, (0.45f + 1.0f * e) * (lies ? 0.25f : 1.f));
    may(One::Loop, large || lies ? 0.f : 0.35f * e * e * (now - o.startled > 6 ? 1.f : 0.f));
    for (size_t i = 0; i < sea.sights.size() && i < o.bored.size(); i++) {
        const float far = size(sea.sights[i].at - o.at) / 900;
        may(One::Look, (i == 0 && sea.on_show ? 4.f : 1.f) * 1.3f * o.nosy * (1 - o.bored[i]) * (0.4f + 0.6f * e) / (0.6f + far), (int)i);
    }
    if (sea.game && o.who && o.size < 100 && std::none_of(m_all.begin(), m_all.end(), [](const One &p) { return p.act == One::Play; })) {
        const friends::Friend *f = friends::by(o.who);      /* (some of them are at it all the time) */
        may(One::Play, (o.act == One::Look && o.spot == 0 ? 1.6f : 0.30f) * std::pow(f ? f->trait(7) : 0.f, 1.5f) * (0.3f + e) / (0.5f + size(sea.pad - o.at) / 900));
    }
    const auto sits = [&](const One &p) { return p.act == One::Sit || p.act == One::Nap; };
    if (!sea.seats.empty())
        for (int k = 0; k < 3; k++) {
            const size_t i = std::min(sea.seats.size() - 1, (size_t)(o.chance() * (float)sea.seats.size()));
            if (std::any_of(m_all.begin(), m_all.end(), [&](const One &p) { return &p != &o && sits(p) && p.card.w <= 0 && p.spot == (int)i; }))
                continue;
            const float near = 1 / (0.5f + size(sea.seats[i].at - o.at) / 600);
            may(One::Sit, likes * 0.30f * (0.3f + o.lazy) * (1.3f - e) * near, (int)i);
            may(One::Nap, (e < 0.45f ? 0.9f : 0.f) * near * clamp01((awake - 90) / 200) * (0.5f + sea.late + 0.5f * o.lazy), (int)i);
        }
    /* The posters: to sit on, and to hide behind. */
    if (!sea.cards.empty() && !large)
        for (int k = 0; k < 4; k++) {
            const size_t i = std::min(sea.cards.size() - 1, (size_t)(o.chance() * (float)sea.cards.size()));
            const gfx::Rect &c = sea.cards[i];
            if (c.y < sea.room.y + 0.8f * S || c.y > sea.room.y + sea.room.h - 10 || c.w < 1.2f * S || c.x < 0 || c.x + c.w > gfx::W)
                continue;
            /* there has to be room over it, and nobody there */
            const Point top{c.x + c.w / 2, c.y - 0.4f * S};
            const bool free = std::none_of(sea.cards.begin(), sea.cards.end(), [&](const gfx::Rect &d) { return in(d, top); }) && !(sea.quiet.w > 0 && in(sea.quiet, top, 0.4f * S));
            const auto there = [&](const One &p) { return &p != &o && p.card.w > 0 && std::fabs(p.card.x - c.x) + std::fabs(p.card.y - c.y) < 40; };
            const int others = (int)std::count_if(m_all.begin(), m_all.end(), there);
            const float near = 1 / (0.5f + size(top - o.at) / 500);
            if (free && others < (c.w > 5 * S ? 2 : 1)) {
                may(One::Sit, likes * 1.1f * (0.4f + 0.6f * o.lazy) * (1.2f - 0.6f * e) * near, -1, (int)i);
                may(One::Nap, (e < 0.45f ? 0.8f : 0.f) * near * clamp01((awake - 90) / 200) * (0.5f + sea.late), -1, (int)i);
            }
            if (c.h > 1.4f * S) {
                may(One::Hide, 0.45f * (0.5f + 0.5f * e) * (1.2f - 0.5f * o.bold) * near, -1, (int)i);
                may(One::Peek, 0.55f * o.nosy * near, -1, (int)i);
            }
        }
    if (!sea.food.empty()) {            /* the nearest there is, not always */
        size_t best = 0;
        for (size_t i = 1; i < sea.food.size(); i++)
            if (size(sea.food[i] - o.at) * o.between(0.8f, 1.2f) < size(sea.food[best] - o.at))
                best = i;
        o.to = sea.food[best];
        may(One::Eat, 3.2f * o.hunger * (0.5f + 0.5f * e) / (0.5f + size(o.to - o.at) / 700));
    }
    const int friend_ = friend_near(o, 680);
    if (friend_ >= 0) {
        const One &p = m_all[(size_t)friend_];
        const float d = size(p.at - o.at) / std::max(1.f, S), more = p.guest ? 2.2f : 1.f;
        const friends::Friend *f = friends::by(o.who);
        const float young = f && f->grown(the_time()) < 0.6f ? 2.f : 1.f;       /* (the little ones go after the large) */
        may(One::Follow, 0.7f * o.social * (0.3f + 0.7f * e) * more * young, friend_);
        may(One::Catch, large || p.size > 150 ? 0.f : 1.1f * o.social * e * e * (d < 9 ? 1.f : 0.3f), friend_);
        may(One::Hello, 0.9f * o.social * (d < 6 ? 1.f : 0.f) * more, friend_);
    }
    if (o.size < 110)
        may(One::Glass, (0.7f * o.bold * o.nosy + 0.9f * o.tame) * (1 - o.tired_of_glass) * (o.tired_of_glass < 0.35f ? 1.f : 0.f));
    if (sea.chosen.w > 0 && now - sea.chosen_since > 2.0 && !large) {       /* what has he found? */
        const float far = size(middle(sea.chosen) - o.at), curious = 2.2f * o.nosy * (0.35f + 0.65f * std::max(o.bold, o.tame)) * (far < 1000 ? 1.f : 0.3f);
        const int there = (int)std::count_if(m_all.begin(), m_all.end(), [&](const One &p) { return &p != &o && p.card.w > 0 && std::fabs(p.card.x - sea.chosen.x) + std::fabs(p.card.y - sea.chosen.y) < 60; });
        if (there < 3) {
            may(One::Peek, curious * (there ? 0.6f : 1.f), -2);
            may(One::Sit, 0.6f * curious * (there ? 0.6f : 1.f), -2);
        }
    }
    if (sea.lamp_on > 0.3f && size(sea.lamp - o.at) < 700)
        may(One::Bask, 0.9f * o.bold * sea.lamp_on);
    if (sea.finger_on > 0.5f)
        may(One::Finger, 6.f * (0.25f + 0.75f * o.nosy) * (0.3f + 0.7f * std::max(o.bold, o.tame)) * (1 - o.tired_of_finger) / (0.6f + size(sea.finger - o.at) / 800));
    if (sea.lured && o.guest)
        may(One::Bask, 1.2f);
    float at = all * o.chance();
    for (int i = 0; i < n; i++)
        if ((at -= can[i].weight) <= 0) {
            const May &m = can[i];
            const One::Act a = m.act;
            o.card.w = 0;
            if (a == One::Look || a == One::Sit || a == One::Nap)
                o.spot = std::max(-1, m.with);
            else
                o.other = m.with;
            if (m.card >= 0)
                o.card = sea.cards[(size_t)m.card];
            else if (m.with == -2)
                o.card = sea.chosen;
            if (o.card.w > 0)
                o.way = o.between(0.16f, 0.84f);
            begin(o, a, sea, now);
            if (o.act == One::Catch && o.other >= 0) {      /* it takes two: that one runs */
                One &p = m_all[(size_t)o.other];
                if (p.act != One::Flee && p.act != One::Nap && p.act != One::Catch && p.act != One::Procession) {
                    p.other = (int)(&o - m_all.data());
                    begin(p, One::Catch, sea, now);
                    p.chased = true, p.until = o.until;
                    o.chased = false;
                    p.flash = o.flash = 1;
                    together(o, p, 0.03f);
                } else {
                    begin(o, One::Follow, sea, now);
                }
            }
            return;
        }
    begin(o, One::Roam, sea, now);
}

/* It has hold of a poster, and that may be going somewhere. false: it is gone, or it let go. */
bool Brood::hold_on(One &o, const Sea &sea, double now, float dt)
{
    const gfx::Rect *best = nullptr;
    float least = 170;
    const auto try_ = [&](const gfx::Rect &c) {
        const float d = std::fabs(c.x + c.w / 2 - o.card.x - o.card.w / 2) + std::fabs(c.y + c.h / 2 - o.card.y - o.card.h / 2) + 0.5f * std::fabs(c.w - o.card.w);
        if (d < least)
            least = d, best = &c;
    };
    for (const gfx::Rect &c : sea.cards)
        try_(c);
    if (sea.chosen.w > 0)
        try_(sea.chosen);
    if (!best)
        return false;
    const Point by{best->x + best->w / 2 - o.card.x - o.card.w / 2, best->y - o.card.y};
    const bool there = o.act == One::Hide || size(o.at - o.to) < 1.4f * o.s();
    o.card = *best;
    const float l = size(by);
    if (l < 0.4f)
        return true;
    if (there)                          /* it goes along */
        o.at = o.at + by;
    o.shaken += l;
    if (o.shaken < 90 + 260 * o.bold + 420 * o.used || !there)
        return true;
    o.push({0.35f * by.x / std::max(0.004f, dt), -0.35f * by.y / std::max(0.004f, dt), 0});
    o.v = jelly::at_most(o.v, 9 * o.s());
    o.tumble({o.between(-3, 3), 0, o.between(-4, 4)});
    o.flash = 1, o.startled = now;
    return false;
}

void Brood::act(One &o, const Sea &sea, double now, float dt)
{
    const gfx::Rect &r = sea.room;
    const float S = o.s(), e = o.energy, brisk = limit(std::sqrt(52 / std::max(12.f, o.real())), 0.42f, 1.7f);     /* (the small ones make more of an effort) */
    const Point water = current_at(o.at, now);
    if (o.fades) {
        o.seen = ease(o.seen, 0, 3, dt);
        o.swim(o.at + Point{0, -2 * S}, 0, 1.2f * brisk, 1, false, water, now, dt);
        return;
    }
    if (o.leaves) {
        const bool left = o.at.x < r.x + r.w / 2;
        o.swim({left ? r.x - 260 - 2 * S : r.x + r.w + 260 + 2 * S, o.at.y - 60}, o.z, 2.2f * brisk, 1, false, water, now, dt);
        return;
    }
    if (m_great >= 0 && &o != &m_all[(size_t)m_great] && o.act != One::Procession && o.act != One::Flee && o.asleep < 0.5f) {
        /* everybody stops what they are at, one after the other, as they see it */
        const One &g = m_all[(size_t)m_great];
        if (o.chance() < dt * (0.10f + 0.5f * o.nosy) * (in(r, g.at, 0.2f * g.s()) ? 1.f : 0.05f))
            begin(o, One::Procession, sea, now), o.flash = 1;
    }
    if (m_event != Nothing && o.act != One::Together && o.act != One::Flee && o.act != One::Procession && o.act != One::Pass && o.kind != Kind::Upside && o.chance() < dt * (0.5f + 0.6f * o.nosy))
        begin(o, One::Together, sea, now), o.flash = 1, o.run = 0, o.told = 0, o.asleep = std::min(o.asleep, 0.5f);
    if (o.card.w > 0 && !hold_on(o, sea, now, dt)) {
        o.card.w = 0;
        o.to = open_water(o, sea, 5 * S);
        begin(o, o.shaken > 60 ? One::Flee : One::Roam, sea, now);
    }
    if (now > o.until)
        decide(o, sea, now);
    if (o.act == One::Follow || o.act == One::Catch || o.act == One::Hello)
        if (o.other < 0 || o.other >= (int)m_all.size() || m_all[(size_t)o.other].leaves || &m_all[(size_t)o.other] == &o)
            begin(o, One::Roam, sea, now);
    Point goal = o.to;
    float pace = o.pace, hurry = 1;
    o.lies = false;
    bool held = false;
    const auto into = [&](Point p, float by = 0) { return Point{limit(p.x, r.x + by, r.x + r.w - by), limit(p.y, r.y + by, r.y + r.h - by)}; };
    switch (o.act) {
    case One::Drift:
        if (o.kind == Kind::Upside) {
            o.lies = size(o.to - o.at) < 1.6f * S;
            goal.y = sea.floor - 6 - o.high();
            pace = o.lies ? 0.5f : 1.0f;
            o.to_z = sea.floor_z;
            break;
        }
        if (o.chance() < dt * 0.1f)
            o.to_z = limit(o.z + o.between(-0.2f, 0.2f), 0.05f, 0.75f);
        break;
    case One::Roam:
        if (o.wait > 0) {
            o.wait -= dt;
            goal = o.at + speed(o) * 0.5f;
            pace = 0.5f;
        } else if (size(o.at - o.to) < 1.2f * S) {
            if (o.legs-- <= 0) {
                o.until = now;
                break;
            }
            o.to = open_water(o, sea, o.between(3, 11) * std::min(S, 90.f) + 90);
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
        o.to_z = t.z > -1 ? t.z : 0.42f;
        break;
    }
    case One::Sit:
    case One::Nap: {
        /* on a place of the scene, or on the edge of a poster: its bell over it, its ropes behind */
        const float under = o.kind == Kind::Upside ? o.high() : 0.f;         /* (it lies on its back) */
        const Sea::Spot none, &spot = o.card.w > 0 || sea.seats.empty() ? none : sea.seats[(size_t)std::min(std::max(0, o.spot), (int)sea.seats.size() - 1)];
        const Point place = o.card.w > 0 ? Point{o.card.x + o.card.w * o.way, o.card.y - 0.02f * S} : spot.at;
        const Point seat{place.x, place.y - under};
        const float d = size(seat - o.at);
        held = d < 0.55f * S;
        o.lies = under > 0 && d < 1.2f * S;
        o.to = seat;
        goal = {seat.x, seat.y - (d > 1.5f * S ? 1.1f : 0.f) * S};      /* from above, then down on it */
        pace = d > 3 * S ? 1.5f : 0.8f;
        o.to_z = spot.z > -1 ? spot.z : 0.55f;
        if (o.act == One::Nap && held)      /* it sleeps closer to somebody it likes */
            for (One &p : m_all)
                if (&p != &o && p.act == One::Nap && size(p.at - o.at) < 2.2f * (S + p.s()))
                    together(o, p, 0.0008f * dt);
        break;
    }
    case One::Follow: {                 /* a little behind it, on one side */
        One &p = m_all[(size_t)o.other];
        const Point back = size(speed(p)) > 6 ? unit(speed(p)) * -1.f : Point{o.side, 0.2f};
        goal = into(p.at + back * (1.4f * (S + p.s())) + Point{-back.y, back.x} * (0.6f * S * drift(now * 0.4, 300 + o.own)));
        pace = 1.5f + 0.8f * e;
        o.to_z = p.z;
        together(o, p, 0.0012f * dt);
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
        hurry = 1.4f;
        if (o.chased) {                 /* away, but not out of the way, and with a hook now and then */
            const Point away = unit(o.at - p.at);
            if (o.chance() < dt * 0.8f)
                o.side = -o.side;
            const Point mid = into(o.at, 180) - o.at;
            goal = into(o.at + (away + Point{-away.y, away.x} * (0.8f * o.side)) * (4 * S) + mid * 2.f, 30);
            pace = 2.1f + 1.0f * e;
        } else {
            goal = p.at + speed(p) * 0.25f;
            pace = 2.4f + 1.0f * e;
            if (size(p.at - o.at) < 0.7f * (S + p.s()) && now - o.since > 1) {      /* got it: now the other way round */
                std::swap(o.chased, p.chased);
                o.since = p.since = now;
                o.flash = p.flash = 1;
                const Point hit = unit(p.at - o.at);
                o.push({-1.0f * S * hit.x, 1.0f * S * hit.y, 0}), p.push({1.2f * p.s() * hit.x, -1.2f * p.s() * hit.y, 0});
                p.tumble({p.between(-3, 3), 0, p.between(-5, 5)});
                p.spinning += p.between(-4, 4);
                together(o, p, 0.03f);
            }
        }
        o.to_z = p.z;
        break;
    }
    case One::Loop:                     /* head over heels: it only steers, and beats as it can */
        o.way += o.side * dt * (2.6f + 1.4f * e);
        goal = o.at + Point{std::sin(o.way), -std::cos(o.way)} * (4 * S);
        pace = 2.6f, hurry = 1.6f;
        if (std::fabs(o.way) > 2 * kPi)
            o.until = now;
        break;
    case One::Flee:
        pace = 3.6f, hurry = 2;
        goal = into(o.to, 10);
        break;
    case One::Hello: {                  /* side by side, and a light each in turn */
        One &p = m_all[(size_t)o.other];
        const Point off = unit(o.at - p.at);
        goal = into(p.at + Point{off.x, off.y * 0.4f} * (0.95f * (S + p.s())));
        pace = 1.2f;
        o.to_z = p.z;
        if (size(goal - o.at) < 1.2f * S && (float)(now - o.since) > 0.8f + 0.7f * (float)o.told && o.told < 6) {
            One &l = o.told % 2 ? p : o;
            l.flash = 1;
            l.spinning += 0.8f * (float)(l.told % 2 ? 1 : -1);
            o.told++;
            together(o, p, 0.012f);
        }
        break;
    }
    case One::Glass:                    /* up to the glass: who is there? */
        o.to_z = now - o.since < o.until - o.since - 2.5 ? 1.25f : 0.5f;
        goal = o.to;
        pace = 1.2f;
        break;
    case One::Peek: {                   /* out from behind it, and back a little, and out again */
        const gfx::Rect &c = o.card;
        const float shy = 0.10f + 0.30f * std::max(o.bold, o.tame), edge = o.side < 0 ? c.x : c.x + c.w, by = shy + 0.24f * drift(now * 0.35, 700 + o.own);
        goal = o.to = into({edge + o.side * S * by, c.y + c.h * o.way});
        pace = 1.2f;
        o.to_z = 0.55f;
        break;
    }
    case One::Hide:                     /* behind it, and nobody knows */
        goal = o.to = middle(o.card);
        pace = 1.7f;
        o.to_z = 0.45f;
        if (now > o.until - 0.1 && size(goal - o.at) < 0.5f * o.card.w) {
            const gfx::Rect c = o.card;
            begin(o, One::Peek, sea, now);
            o.card = c;
            o.side = o.chance() < 0.5f ? -1.f : 1.f;
        }
        break;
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
        o.to_z = sea.food_z;
        if (size(goal - o.at) < 0.55f * S + 8 && std::find(m_eaten.begin(), m_eaten.end(), (int)best) == m_eaten.end()) {
            m_eaten.push_back((int)best);
            o.hunger = std::max(0.f, o.hunger - 0.55f), o.flash = 1;
            if (friends::Friend *f = friends::by(o.who))
                f->meals++, o.tame = std::min(1.f, o.tame + 0.006f);
            o.until = now + (o.hunger > 0.3f ? 0.0 : 0.6);
        }
        break;
    }
    case One::Bask: {                   /* round and round in the light */
        const Point light = sea.lured && o.guest ? sea.lure : sea.lamp;
        o.way += o.side * dt * (0.5f + 0.7f * e);
        goal = into(light + Point{std::cos(o.way) * 2.2f, std::sin(o.way) * 1.1f - 0.6f} * S);
        pace = 1.4f;
        if (sea.lamp_on < 0.2f && !(sea.lured && o.guest))
            o.until = std::min(o.until, now + 1.0);
        break;
    }
    case One::Finger: {                 /* how near it comes is a matter of trust */
        if (sea.finger_on < 0.3f) {
            o.until = std::min(o.until, now + 1.2);
            goal = o.at;
            pace = 0.3f;
            break;
        }
        const float trust = clamp01(0.75f * o.tame + 0.45f * o.bold), far = S * (0.9f + 3.2f * (1 - trust)) + 26;
        o.way += o.side * dt * (0.5f + 0.9f * e);
        goal = into(sea.finger + Point{std::cos(o.way), 0.8f * std::sin(o.way)} * far);
        pace = 1.8f + 1.0f * e;
        o.to_z = 0.6f + 0.55f * trust;
        o.tired_of_finger = std::min(1.f, o.tired_of_finger + 0.05f * dt);
        if (size(sea.finger - o.at) < 3 * S)
            o.tame = std::min(1.f, o.tame + 0.0016f * dt);
        break;
    }
    case One::Play: {                   /* down on the console, and it does not look up */
        const float d = size(sea.pad - o.at);
        if (!sea.game) {
            o.until = now;
            break;
        }
        held = d < 0.6f * S;
        o.to = sea.pad;
        goal = {sea.pad.x, sea.pad.y - (d > 1.5f * S ? 1.0f : 0.f) * S};
        pace = 1.8f;
        o.to_z = 0.6f;
        break;
    }
    case One::Procession: {             /* in its wake, each in a place of its own */
        if (m_great < 0) {
            o.until = now + o.between(0, 2);
            goal = o.at, pace = 0.3f;
            break;
        }
        const One &g = m_all[(size_t)m_great];
        const Point on = size(speed(g)) > 4 ? unit(speed(g)) : Point{1, 0};
        const float place = 0.55f + 0.75f * o.between(0.999f, 1.001f) * clamp01(0.5f + 0.5f * drift((double)(o.own % 97), 77)), aside = o.way * 0.42f;
        goal = into(g.at - on * (place * g.s()) + Point{-on.y, on.x} * (aside * g.s()) + Point{0, 0.16f * g.s() * drift(now * 0.2, 640 + o.own)});
        pace = 2.6f;
        o.to_z = 0.30f + 0.3f * clamp01(0.5f + 0.5f * drift((double)(o.own % 89), 78));
        break;
    }
    case One::Together:
        o.to_z = 0.5f;
        if (!with_all(o, sea, now, dt, &goal, &pace, &hurry)) {
            o.carries = false;
            o.until = now;
            goal = o.at, pace = 0.4f;
        }
        break;
    case One::Pass: {                   /* all the way across, and it looks neither right nor left */
        goal = {o.at.x + o.side * 3 * S, r.y + r.h * (sea.passes + 0.10f * drift(now * 0.03, 410 + o.own))};
        pace = o.kind == Kind::Sky ? 0.42f : 0.5f;
        o.to_z = sea.passes_z > -1 ? sea.passes_z : o.kind == Kind::Sky ? 0.06f : 0.14f;
        const bool gone = o.side > 0 ? o.at.x > r.x + r.w + 0.75f * S : o.at.x < r.x - 0.75f * S;
        if (gone && now - o.since > 20)
            o.leaves = true;
        break;
    }
    }
    /* Off what there is to read: round it, not through. */
    const gfx::Rect &q = sea.quiet;
    if (q.w > 0 && o.act != One::Flee && o.act != One::Pass && o.z < 1.0f && !held) {
        const float by = 0.8f * std::min(S, 90.f);
        const auto out_of = [&](Point p) {
            const float l = p.x - (q.x - by), r2 = q.x + q.w + by - p.x, u = p.y - (q.y - by), d2 = q.y + q.h + by - p.y, least = std::min(std::min(l, r2), std::min(u, d2));
            const bool left = q.x - by > r.x + S, right = q.x + q.w + by < r.x + r.w - S;
            if (least == r2 && right)
                return Point{q.x + q.w + by + 20, p.y};
            if (least == l && left)
                return Point{q.x - by - 20, p.y};
            return least == u || (least != d2 && u < d2) ? Point{p.x, q.y - by - 20} : Point{p.x, q.y + q.h + by + 20};
        };
        if (in(q, o.at, by))
            goal = out_of(o.at), pace = std::max(pace, 1.6f);
        else if (in(q, goal, by))
            goal = out_of(goal);
    }
    o.swim(goal, o.to_z, pace * (o.act == One::Pass ? 1.f : brisk), hurry, held, held ? Point{0, 0} : water, now, dt);
    if (o.act == One::Pass) {           /* what is that large keeps its way between two beats, and nothing drags it down */
        const float way = o.side * (r.w + 2 * S) / (o.kind == Kind::Sky ? 72.f : 55.f) * (1.0f + 0.8f * o.depth * std::exp(-3.f * o.beat)), k = 1 - std::exp(-5.f * dt);
        o.v.x += (way - o.v.x) * k;
        o.v.y += (0.25f * (o.at.y - goal.y) - o.v.y) * k;
    }
    if (sea.keep)
        sea.keep(o, held, dt);
}

/* --- what they do together ------------------------------------------------------------------------------ */

void Brood::all_to(Event e)
{
    m_event = e;
    m_go = 0, m_winner = 0;
    m_let_go.clear();
    for (One &o : m_all)
        o.run = 0, o.carries = false, o.told = 0;
}

std::vector<Brood::Light> Brood::let_go()
{
    std::vector<Light> out;
    out.swap(m_let_go);
    return out;
}

/* An eight that lies, through all of the place. */
Point Brood::course(float u)
{
    const float a = 2 * kPi * (u - std::floor(u));
    return {960 + 770 * std::sin(a), 500 + 290 * std::sin(2 * a)};
}

std::vector<const Brood::One *> Brood::places() const
{
    std::vector<const One *> out;
    for (const One &o : m_all)
        if (o.act == One::Together && !o.leaves)
            out.push_back(&o);
    std::sort(out.begin(), out.end(), [](const One *a, const One *b) { return a->run > b->run; });
    return out;
}

bool Brood::with_all(One &o, const Sea &sea, double now, float dt, Point *goal, float *pace, float *hurry)
{
    const gfx::Rect &r = sea.room;
    const float S = o.s(), brisk = limit(std::sqrt(52 / std::max(12.f, o.real())), 0.42f, 1.7f);
    const auto fast = [&](float pixels) { return pixels / std::max(8.f, S * brisk); };      /* (as a pace) */
    const int i = (int)(&o - m_all.data());
    switch (m_event) {
    case Lanterns:
        if (o.told == 0) {              /* down for one */
            const Point at{sea.lure.x + 90 * drift((double)(o.own % 71), 81), sea.lure.y + 40};
            *goal = at, *pace = fast(270);
            if (size(at - o.at) < 0.8f * S + 60) {
                o.told = 1, o.carries = true, o.flash = 1;
                o.to = {r.x + r.w * (0.06f + 0.88f * o.chance()), r.y + r.h * (0.10f + 0.34f * o.chance())};
            }
        } else if (o.told == 1) {       /* and slowly up with it */
            *goal = {o.to.x + 46 * drift(now * 0.23, 660 + o.own), o.to.y};
            *pace = fast(150);
            if (size(o.to - o.at) < 0.7f * S + 70) {
                o.told = 2, o.wait = o.between(2.5f, 6), o.carries = false;
                m_let_go.push_back({o.on(0, -0.62f), o.own});
                if (m_let_go.size() > 40)
                    m_let_go.erase(m_let_go.begin());
            }
        } else {                        /* it looks after it for a while */
            o.wait -= dt;
            *goal = {o.at.x, o.at.y - 0.2f * S}, *pace = 0.35f;
            if (o.wait <= 0)
                o.told = 0;
        }
        return true;
    case Race: {
        const float lane = 74 * drift((double)(o.own % 53), 82);
        const auto on = [&](float u) {
            const Point a = course(u), b = course(u + 0.004f);
            const float l = std::max(1.f, size(b - a));
            return a + Point{-(b.y - a.y) / l, (b.x - a.x) / l} * lane;
        };
        if (m_go <= 0 || now < m_go) {  /* side by side, before the line */
            *goal = on(-0.012f - 0.013f * (float)(i % 5)), *pace = fast(300);
            o.run = 0;
            return true;
        }
        if (o.run >= kRounds) {         /* through: out of the way of the others, and glad */
            if (!m_winner) {
                m_winner = o.who ? o.who : 1;
                if (friends::Friend *f = friends::by(o.who))
                    f->wins++;
                thrill(o.at, 1200);
            }
            const float w = (float)std::fmod(now * (m_winner == o.who ? 1.9 : 0.6) + (double)i, 2.0 * kPi);
            *goal = {960 + (m_winner == o.who ? 130.f : 460.f) * std::cos(w), 330 + (m_winner == o.who ? 70.f : 170.f) * std::sin(w)};
            *pace = fast(m_winner == o.who ? 330 : 190), *hurry = 1.5f;
            return true;
        }
        for (int k = 0; k < 14 && size(on(o.run + 0.030f) - o.at) < 130 + 0.8f * S; k++)
            o.run += 0.0022f;
        /* each at a speed of its own, that comes and goes; and those behind do not give up */
        float first = 0;
        for (const One &p : m_all)
            first = p.act == One::Together ? std::max(first, p.run) : first;
        const float own = 0.90f + 0.10f * drift((double)(o.own % 61), 83) + 0.10f * o.energy - 0.06f * o.lazy, luck = 1 + 0.20f * drift(now * 0.21, 670 + o.own) + 0.08f * drift(now * 0.9, 690 + o.own);
        *goal = on(o.run + 0.034f);
        *pace = fast(430 * own * luck * (1 + 0.45f * std::min(0.35f, first - o.run))), *hurry = 2.0f;
        return true;
    }
    case Sky: {                         /* a place each, side by side, and faces up */
        const int n = std::max(1, (int)m_all.size());
        const float x = r.x + r.w * ((float)(i % n) + 0.5f) / (float)n, y = r.y + r.h * (0.56f + 0.14f * drift((double)(o.own % 67), 84));
        *goal = {x + 30 * drift(now * 0.11, 710 + o.own), y + 18 * drift(now * 0.17, 730 + o.own)};
        *pace = size(*goal - o.at) > 2 * S ? fast(170) : 0.45f;
        return true;
    }
    default: return false;
    }
}

void Brood::rush(Point at, Point way, float reach, float much)
{
    for (One &o : m_all) {
        if (o.act == One::Pass || o.size > 190)
            continue;
        const float d = size(o.at - at), part = much * smoothstep(1.2f - d / std::max(1.f, reach)) * (0.4f + 0.6f * o.z);
        if (part <= 0.02f)
            continue;
        const bool holds = o.card.w > 0;
        o.push({way.x * part * (holds ? 0.3f : 1.f), -way.y * part * (holds ? 0.3f : 1.f), 0});       /* the water goes along */
        o.tumble({o.between(-1, 1) * 1.6f * part, 0, o.between(-1, 1) * 2.2f * part});
        if (part * (1.3f - o.bold) * (1 - 0.9f * std::max(o.used, 0.8f * o.tame)) > 0.35f * o.chance() + 0.08f && o.act != One::Flee) {
            const Point away = unit(o.at - at + Point{o.between(-40, 40), o.between(-60, 10)});
            const Sea none;
            begin(o, One::Flee, none, o.since);
            o.until = -1;                                   /* (live() sets when) */
            o.to = o.at + away * (o.between(4, 8) * std::min(90.f, o.s()));
            o.beat = 0, o.depth = 1.3f, o.effort = 1;
            o.asleep = 0;
            o.flash = 1;
        }
        o.used = std::min(1.f, o.used + 0.25f * part);
    }
}

void Brood::live(const Sea &sea, double now, float dt)
{
    m_eaten.clear();
    m_now = now;
    /* Something to eat, all of a sudden: who is hungry does not first finish what it was at; and the two or
     * three that are nearest are on their way already. */
    if (!sea.food.empty() && !m_fed) {
        const auto may = [](const One &o, float least) { return o.hunger > least && o.act != One::Nap && o.act != One::Pass && o.act != One::Eat && !o.leaves; };
        for (One &o : m_all)
            if (may(o, 0.25f) && o.chance() < 0.75f)
                o.until = std::min(o.until, now + o.between(0.2f, 1.8f));
        for (size_t k = 0; k < std::min((size_t)3, sea.food.size()); k++) {
            One *next = nullptr;
            for (One &o : m_all)
                if (may(o, 0.12f) && (!next || size(sea.food[k] - o.at) < size(sea.food[k] - next->at)))
                    next = &o;
            if (next && size(sea.food[k] - next->at) < 1500)
                next->to = sea.food[k], begin(*next, One::Eat, sea, now);
        }
    }
    m_fed = !sea.food.empty();
    /* who is to be here: the friends themselves, or so many */
    static std::vector<uint32_t> cast;
    cast.clear();
    if (m_ours)
        for (const friends::Friend &f : friends::all())
            if ((int)cast.size() < m_many)
                cast.push_back(f.id);
    if (!m_started) {
        m_started = true;
        m_born_at = now;
        for (int i = 0; i < (m_ours ? (int)cast.size() : m_many); i++) {
            m_all.emplace_back();
            m_all.back().who = m_ours ? cast[(size_t)i] : 0;
            born(m_all.back(), sea, now, true);
        }
    }
    if (m_ours) {
        for (One &o : m_all)
            if (!o.guest && std::find(cast.begin(), cast.end(), o.who) == cast.end())
                o.leaves = true;
        if (now > m_born_at && m_all.size() < 24)
            for (const uint32_t who : cast)
                if (std::none_of(m_all.begin(), m_all.end(), [&](const One &o) { return o.who == who && !o.leaves; })) {
                    m_all.emplace_back();
                    m_all.back().who = who;
                    born(m_all.back(), sea, now, false);
                    m_born_at = now + m_all.back().between(0.3f, 1.6f);
                    break;
                }
        if (m_many > 0 && m_all.size() < 24)
            come(sea, now);
    } else {                            /* more, or fewer: one at a time */
        const int stay = (int)std::count_if(m_all.begin(), m_all.end(), [](const One &o) { return !o.leaves; });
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
    }
    for (size_t i = m_all.size(); i-- > 0;) {
        const One &o = m_all[i];
        const float by = 120 + 0.9f * o.s();
        if ((o.fades && o.seen < 0.02f) || (o.leaves && (o.at.x < sea.room.x - by || o.at.x > sea.room.x + sea.room.w + by))) {
            m_all.erase(m_all.begin() + (long)i);
            for (One &p : m_all)
                p.other = p.other == (int)i ? -1 : p.other > (int)i ? p.other - 1 : p.other;
        }
    }
    m_great = -1;
    for (size_t i = 0; i < m_all.size(); i++)
        if (kind_of(m_all[i].kind).rarity == Kind::Mythical && !m_all[i].leaves)
            m_great = (int)i;
    if (dt < 1e-5f)
        return;
    for (One &o : m_all) {
        o.bored.resize(sea.sights.size(), 0);
        if (o.act == One::Flee && o.until < 0)
            o.since = o.startled = now, o.until = now + o.between(1.0f, 2.4f);
        const bool nowhere = o.card.w <= 0 && (o.spot < 0 || sea.seats.empty());
        if ((o.act == One::Look && (o.spot < 0 || sea.sights.empty())) || ((o.act == One::Sit || o.act == One::Nap) && nowhere) || ((o.act == One::Hide || o.act == One::Peek) && o.card.w <= 0))
            begin(o, One::Roam, sea, now);
        if (!o.fades)
            o.seen = ease(o.seen, 1, 0.8f, dt);
        mood(o, sea, now, dt);
        act(o, sea, now, dt);
        if (!o.guest)
            continue;
        /* It is only a visit: once he has had time to see it, it is in the book. */
        const Point heart = o.on(0, 0.3f);
        const bool covered = o.z < 0.95f && std::any_of(sea.cards.begin(), sea.cards.end(), [&](const gfx::Rect &c) { return in(c, heart, -0.2f * std::min(100.f, o.s())); });
        if (in(sea.view, heart) && !covered && o.seen > 0.5f)
            o.met += dt;
        if (o.met > 2.5f && !o.noted) {
            o.noted = true;
            friends::seen(o.kind, the_time(), o.of);
        }
        if (o.kind == Kind::Ghost && o.noted && o.met > 6 && now - sea.chosen_since < 0.4 && sea.chosen.w > 0 && size(middle(sea.chosen) - o.at) < 420)
            o.fades = true;             /* somebody looked */
        if (now > o.until_home && !o.leaves && o.act != One::Pass) {
            static const float likely[6] = {0, 0.10f, 0.05f, 0.02f, 0.005f, 0};     /* it liked it here? */
            friends::Visit v;
            v.kind = o.kind;
            if (o.noted && o.chance() < likely[kind_of(o.kind).rarity] && friends::stays(v, the_time())) {
                o.guest = false;
                o.who = friends::all().back().id;
                friends::Friend *f = friends::by(o.who);
                o.bold = f->bold(), o.lazy = f->lazy(), o.social = f->social();
            } else {
                o.leaves = true;
            }
        }
    }
    /* What the strange one shines at comes up to it, if it is small enough; and is let go again. */
    for (const One &a : m_all) {
        if (a.beam() < 0.35f)
            continue;
        for (One &o : m_all) {
            const float down = (o.at.y - a.at.y) / a.s();
            if (&o == &a || o.size > 0.8f * a.size || o.act == One::Pass || o.card.w > 0 || down < 0.1f || down > 2.3f || std::fabs(o.at.x - a.at.x) > a.s() * (0.24f + 0.17f * down))
                continue;
            if (now - o.startled > 4)
                o.flash = 1, o.startled = now;
            const float missing = down - 0.75f;     /* it hangs there, and turns round and round */
            o.push({(a.at.x - o.at.x) * 6 * dt - 2 * o.v.x * dt, (std::max(-0.6f, std::min(1.f, missing)) * 5.5f * a.s() - 3.5f * o.v.y) * dt, 0});
            o.tumble({0.6f * dt, 0, 2.6f * dt});
        }
    }
    /* they do not swim through one another */
    for (size_t i = 0; i < m_all.size(); i++)
        for (size_t j = i + 1; j < m_all.size(); j++) {
            One &a = m_all[i], &b = m_all[j];
            if (std::fabs(a.z - b.z) > 0.35f || a.size > 150 || b.size > 150)
                continue;
            const Point d = b.at - a.at;
            const float l = std::max(1.f, size(d)), least = 0.55f * (a.s() + b.s());
            if (l < least) {
                const Point off = d * ((least - l) / l * 3.6f * dt);
                a.push({-off.x, off.y, 0}), b.push({off.x, -off.y, 0});
            }
        }
    std::sort(m_eaten.begin(), m_eaten.end(), [](int a, int b) { return a > b; });
}

/* --- how it looks -------------------------------------------------------------------------------- */

Coat Brood::coat_of(const One &o, const Ink *inks, int n, float natural)
{
    const Kind &k = kind_of(o.kind);
    const Ink &ink = inks[o.own % (uint32_t)std::max(1, n)];
    const float own = k.rarity >= Kind::Rare || k.season ? 1.f : k.rarity == Kind::Uncommon ? std::max(0.4f, natural) : natural;
    return own >= 1 ? own_coat(o.kind, o.own) : between(lit_coat(ink.line, ink.deep, ink.core, ink.pale, ink.glow), own_coat(o.kind, o.own), own);
}

void Brood::draw(const Ink *inks, int n, Which which, float strength, float dx, float natural) const
{
    gfx::Drawing &d = m_drawing[which], &l = m_light[which];
    d.clear();
    l.clear();
    static std::vector<const One *> order;
    order.clear();
    for (const One &o : m_all) {
        const float glass = clamp01((o.z - 0.95f) / 0.12f);      /* (it goes over from before the page to behind it) */
        if (which == AtGlass ? glass > 0 : glass < 1 && (o.z > 0.5f) == (which == Near))
            order.push_back(&o);
    }
    std::sort(order.begin(), order.end(), [](const One *a, const One *b) { return a->z < b->z; });
    const double now = m_now;
    for (const One *o : order) {
        const float glass = clamp01((o->z - 0.95f) / 0.12f), near = clamp01(o->z);
        const Coat coat = coat_of(*o, inks, n, natural);
        /* what is far off is dim: the water is between */
        const float a = o->seen * (which == AtGlass ? glass : 1 - glass) * (o->size > 190 ? 0.80f : 0.34f + 0.62f * near) * (1 - 0.35f * o->asleep);
        o->draw(d, l, coat, a, now);
    }
    if (!d.empty())
        d.draw(dx, 0, strength);
    if (!l.empty()) {
        gfx::push_light();
        l.draw(dx, 0, strength);
        gfx::pop_light();
    }
}

} // namespace ui
