/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_USEARCH_V1: jelly.h has what this is.
 */
#include "ui/jelly.h"
#include "gfx/gfx_vector.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace ui {

using namespace jelly;
using gfx::Point;

namespace {

/* In the button everything is so much smaller than out over it, nearer the viewer. The
 * button's edge is so high over the console's place in it. */
constexpr float kInside = 0.66f, kEdge = 87;
constexpr float kOver = 58;         /* holding the console, the middle of its rim is so far over the foot */
constexpr float kUnit = 78 / kWide; /* its bell is 78 wide out there */
constexpr float kOpen = 1.35f;      /* out in the open it lets its tentacles hang longer */

float scale_at(float y, float from, float to) { return kInside + (1 - kInside) * smoothstep((y - from) / (to - from)); }

float ease_to(float v, float to, float rate, float dt) { return v + (to - v) * (1 - std::exp(-rate * dt)); }
float limit(float v, float a, float b) { return std::max(a, std::min(b, v)); }

/* A beat of its bell: pulled in quickly, let out slowly; and the push of it, while it is
 * pulled in, one over the whole of the beat. */
float squeeze_at(float beat)
{
    return beat < 0.26f ? smoothstep(beat / 0.26f) : 1 - smoothstep((beat - 0.26f) / 0.74f);
}

float push_at(float beat)
{
    if (beat < 0.03f || beat > 0.33f)
        return 0;
    const float s = std::sin(kPi * (beat - 0.03f) / 0.30f);
    return s * s / 0.15f;
}

} // namespace

/* --- itself -------------------------------------------------------------------------------- */

float Jelly::chance()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

float Jelly::its_scale(Vec at) const { return m_room.button ? scale_at(at.y, 60, 135) : 1; }
float Jelly::box_scale(Vec at) const { return m_room.button ? scale_at(at.y, 4, 84) : 1; }

Body Jelly::body(float k) const { return Body(m_at, m_up, kUnit * k, m_spin, squeeze_at(m_beat) * m_depth, m_wobble); }

void Jelly::wake_up(double now)
{
    m_born = true;
    m_seed = ((uint32_t)(int64_t)(now * 1e6) * 2654435761u) ^ (uint32_t)((uintptr_t)this >> 4) ^ 0x5bd1e995u;
    m_seed = m_seed ? m_seed : 1;
    for (int i = 0; i < 8; i++)
        chance();
    m_stirred = m_handled = m_mood_until = now;
    m_ping_at = now + between(20, 60);
    m_way = between(0, 2 * kPi);
    m_side = chance() < 0.5f ? 1.f : -1.f;
    m_spin = between(0, 2 * kPi);
    for (Light &l : m_light)
        l.wait = between(0, 3);
}

/* A key: it starts, less each time while they keep coming, and its bell beats with it. */
void Jelly::stir()
{
    const bool slept = m_asleep > 0.4f;
    const float start = slept ? 1.5f : 1 - 0.85f * m_used;
    m_used = std::min(1.f, m_used + 0.28f);
    m_stirred = m_now;
    m_energy = std::min(1.f, m_energy + 0.10f);
    m_mood = std::max(m_mood, 0.45f);
    m_beat = 0;
    m_haste = between(1.1f, 1.5f);
    m_depth = between(0.8f, 1.0f) + 0.35f * start;
    m_effort = std::max(m_effort, 0.45f + 0.4f * start);
    const float k = its_scale(m_at) * (m_wrap > 0.5f ? 0.3f : 1.f);
    m_speed = m_speed + Vec{between(-1, 1) * 90, between(0.2f, 1) * 70, between(-1, 1) * 60} * (start * k);
    m_flash = std::max(m_flash, 0.5f + 0.5f * start);
    for (Light &l : m_light)
        if (chance() < 0.35f + 0.65f * start)
            l = {0, between(1.3f, 2.2f), between(0, 0.12f), false};
    if (slept) {        /* what was that? */
        m_asleep = 0.35f;
        m_energy = std::max(m_energy, 0.55f);
        if (m_box_is == Stands)
            begin(Peek);
    }
}

/* How lively it is: that wanders, sinks when nothing happens, and it falls asleep. */
void Jelly::mood(double now, float dt)
{
    const double quiet = now - m_stirred;
    if (now >= m_mood_until) {
        m_mood = quiet > 100 && chance() < 0.7f ? between(0.02f, 0.28f) : between(0.2f, 1);
        m_mood_until = now + between(15, 50);
    }
    m_energy = ease_to(m_energy, m_mood, 0.07f, dt);
    const bool sleepy = quiet > 120 && m_energy < 0.32f && m_act == Rest && m_for > 4;
    m_asleep = ease_to(m_asleep, sleepy ? 1.f : 0.f, sleepy ? 0.25f : 2.5f, dt);
    m_used = ease_to(m_used, 0, 0.16f, dt);
    m_flash = ease_to(m_flash, 0, 4, dt);
    /* A light runs down one now and then, sooner when it is lively; holding the console, some
     * run up. */
    for (Light &l : m_light) {
        if (l.wait > 0) {
            l.wait -= dt;
        } else if (l.t < 1) {
            l.t += l.speed * dt;
        } else {
            l.t = 0;
            l.speed = between(0.35f, 0.9f) * (0.7f + 0.6f * m_energy);
            l.wait = between(0.1f, 3.4f) * (1.5f - m_energy) * (1 + 3 * m_asleep) * (m_wrap > 0.5f ? 0.4f : 1.f);
            l.up = m_wrap > 0.5f && chance() < 0.4f;
        }
    }
    /* Now and then it turns about itself for no reason, or looks somewhere. */
    if (m_asleep < 0.3f && chance() < dt * (0.03f + 0.07f * m_energy))
        whirl((chance() < 0.5f ? 1.f : -1.f) * between(1.5f, 5) * (m_bare ? 0.5f : 1.f));      /* (slower with something else hanging from it) */
    if (m_asleep < 0.3f && now > m_glance_until && chance() < dt * 0.14f) {
        m_glance = {between(-1, 1), between(-0.3f, 0.3f), between(-0.6f, 0.8f)};
        m_glance_until = now + between(0.6f, 2);
    }
    if (now > m_glance_until)
        m_glance = m_glance * std::exp(-3 * dt);
}

void Jelly::beat(float dt)
{
    const float every = (3.7f - 2.65f * m_effort) * (1 + 0.9f * m_asleep);
    m_beat += dt * m_haste / every;
    if (m_beat >= 1) {
        m_beat -= std::floor(m_beat);
        m_haste = between(0.78f, 1.28f);
        m_depth = (0.5f + 0.75f * m_effort) * between(0.8f, 1.2f) * (1 - 0.35f * m_asleep);
    }
    const float more = m_twist * (1 - std::exp(-5 * dt));      /* (nothing in water turns at once) */
    m_twist -= more;
    m_whirl = (m_whirl + more) * std::exp(-1.1f * dt);
    m_spin = std::fmod(m_spin + ((0.16f + 0.1f * drift(m_now * 0.2, 71)) * (m_steady != 0 ? 0.f : 1.f) + m_whirl + m_steady) * dt, 2 * kPi);
}

/* Towards there, `pace` at most: what is missing of the speed that takes comes with its beats;
 * between them it glides, and sinks a little. sure: how much of it does not wait for a beat;
 * eager: how much harder than usual it goes for it. */
void Jelly::swim(Vec there, float pace, float sure, float eager, float dt)
{
    const int steps = std::max(1, (int)std::ceil(dt * 120));
    const float h = dt / (float)steps, k = its_scale(m_at);
    for (int i = 0; i < steps; i++) {
        const Vec way = there - m_at;
        const float far = size(way);
        const Vec want = way * std::min(1.7f * eager, pace * k / std::max(far, 1.f));
        m_push = want - m_speed;
        m_effort = ease_to(m_effort, clamp01((size(m_push) - 7) / 85), m_push.y < -30 ? 2 : 5, h);
        const float gain = 2.5f * eager * (sure + (1 - sure) * push_at(m_beat));
        m_speed = m_speed + m_push * (1 - std::exp(-gain * h));
        m_speed.y -= 9 * k * (1 - sure) * h;
        const float lift = m_lift * (1 - std::exp(-8 * h));
        m_speed.y += lift, m_lift -= lift;
        /* it does not like to be past where it lives */
        m_speed.x -= (std::max(0.f, m_at.x - m_room.right) + std::min(0.f, m_at.x - m_room.left)) * 16 * h;
        m_speed.y -= (std::max(0.f, m_at.y - m_room.high) + std::min(0.f, m_at.y - m_room.low)) * 16 * h;
        /* the water is never quite still */
        m_speed = m_speed + Vec{drift(m_now * 0.31, 1), drift(m_now * 0.27, 2) * 0.6f, drift(m_now * 0.29, 3)} * (11 * k * h);
        m_speed = at_most(m_speed, 420);
        m_at = m_at + m_speed * h;
        /* the button has a floor, for the lowest of its bell however it is turned */
        const float low = std::min(-39 * std::sqrt(std::max(0.f, 1 - m_up.y * m_up.y)), 47 * m_up.y) * k;
        const float floor = 1 - low + std::max(0.f, m_at.z * kSin / kCos - 4);
        if (m_room.button && m_at.y < floor) {
            m_at.y = ease_to(m_at.y, floor, 14, h);
            m_speed.y = std::max(m_speed.y, m_speed.y * 0.5f);
        }
        /* its rim follows its top, and shakes like the jelly it is */
        const Vec behind = at_most(m_speed * -0.036f, 6 * k);
        m_wobble_speed = m_wobble_speed + ((behind - m_wobble) * 170 - m_wobble_speed * 6) * h;
        m_wobble = m_wobble + m_wobble_speed * h;
    }
    /* Never far off, whatever happened. */
    m_at = {limit(m_at.x, m_room.left - 60, m_room.right + 90), limit(m_at.y, m_room.low - 50, m_room.high + 50),
            limit(m_at.z, -110, m_room.button ? 110 : 150)};
}

/* Its top goes first: it leans into the way it swims, and only to get down fast turns over. */
void Jelly::turn(float held, float dt)
{
    Vec lean = m_push * 0.55f + m_speed * 0.85f;
    if (lean.y < 0)
        lean.y = std::min(0.f, lean.y + 55);
    lean = lean * ((1 - 0.8f * held) / its_scale(m_at));
    Vec to = Vec{0, 74, 0} + lean + m_glance * 34;
    to = to + Vec{drift(m_now * 0.23, 4), 0, drift(m_now * 0.19, 5)} * 9;
    if (dot(unit(to), m_up) < -0.85f)    /* right over: by its side */
        to = to + Vec{m_side * 90, 0, 0};
    m_up = unit(mix(m_up, unit(to), 1 - std::exp(-(2.1f + 3.2f * m_effort) * dt)));
}

/* The tentacles and arms: ropes, each node with its own way through the water; round the
 * console when it is held. */
void Jelly::trail(const Body &body, const Stand *box, float dt)
{
    if (dt < 1e-4f)
        return;   /* (no time passed: no speed to be had from it) */
    const bool button = box && m_room.button, inside = button && m_at.y < 60;
    const int steps = std::max(1, (int)std::ceil(dt * 110));
    const float h = dt / (float)steps, k = body.unit / kUnit, keep = std::exp(-3.3f * h);
    const float longer = !m_room.button ? kOpen : 0.70f + 0.30f * smoothstep((k - kInside) / (1 - kInside));   /* (in the button it keeps them in) */
    const float jet = push_at(m_beat) * m_depth;
    const Vec carried = box ? (box->at - m_box_was) * (1 / (float)steps) : Vec();
    for (int r = 0; r < kRopes; r++) {
        Vec *p = m_rope[r], *v = m_rope_speed[r];
        const Vec root = body.root(r), way = body.root_way(r), root_was = p[0];
        const float rest = (m_hung[r] > 0 ? m_hung[r] : body.length(r) * longer) / (kNodes - 1);
        const bool grips = box && r < kTentacles && r != 2 && r != 5 && m_hung[r] <= 0;
        Vec goal[kNodes];
        float part[kNodes], grip[kNodes] = {};
        for (int j = 1; j < kNodes; j++)
            part[j] = rest;
        if (grips && m_wrap > 0) {
            /* from its place on the rim in to the console's side, and down about it */
            const Vec from = (root - box->at) * (1 / box->scale);
            const float first = std::atan2(from.z, from.x), rim = std::hypot(from.x, from.z);
            goal[0] = root;
            for (int j = 1; j < kNodes; j++) {
                const float t = (float)j / (kNodes - 1), close = smoothstep(t * 1.9f);
                const float high = from.y + (m_low[r] - from.y) * (t * 0.85f + 0.15f * t * t);
                const float angle = first + m_grip_side * 2.7f * t * std::sqrt(t);
                const Vec out = box->at + Vec{std::cos(angle) * rim, high, std::sin(angle) * rim} * box->scale;
                goal[j] = mix(out, box->side(angle, high, 1.4f), close);
                grip[j] = clamp01(m_wrap * 1.8f - 0.8f * (1 - t));   /* their ends first */
                part[j] = rest + (size(goal[j] - goal[j - 1]) - rest) * grip[j];
            }
        }
        for (int s = 1; s <= steps; s++) {
            Vec x[kNodes];
            x[0] = mix(root_was, root, (float)s / (float)steps);
            for (int j = 1; j < kNodes; j++) {
                const float t = (float)j / (kNodes - 1);
                const uint32_t own = 100 + 16 * (uint32_t)r;
                Vec a{0, -235 * k * (m_hung[r] > 0 ? m_weight[r] : 1.f), 0};
                if (m_spread > 0) {      /* outwards, and carried along */
                    Vec out = p[j] - m_at;
                    out = jelly::unit(out - m_up * dot(out, m_up));
                    a = a * (1 - 0.93f * m_spread) + (out * 330 + cross(m_up, out) * (m_steady > 0 ? -70.f : 70.f)) * (m_spread * k);
                }
                a = a + Vec{drift(m_now * 0.55 + t * 0.9, own), 0.4f * drift(m_now * 0.5 + t * 0.9, own + 1), drift(m_now * 0.6 + t * 0.9, own + 2)} *
                            (190 * k * t * (1 - 0.6f * m_asleep));
                a = a - body.up * (55 * k * jet * (1 - 0.5f * t));
                v[j] = v[j] * keep + a * h;
                x[j] = p[j] + v[j] * h;
                if (grip[j] > 0)
                    x[j] = mix(x[j] + carried * grip[j], goal[j], grip[j] * (1 - std::exp(-15 * h)));
                if (m_reach > 0 && r == m_reaching && box)
                    x[j] = mix(x[j], box->at + Vec{0, 30 * box->scale, 0}, m_reach * t * t * t * (1 - std::exp(-9 * h)));
            }
            for (int pass = 0; pass < 4; pass++) {
                x[1] = mix(x[1], x[0] + way * part[1], 0.3f);
                for (int j = 1; j < kNodes; j++) {
                    const Vec d = x[j] - x[j - 1];
                    const float l = std::max(1e-3f, size(d));
                    const Vec fix = d * ((l - part[j]) / l * (j == 1 ? 1.f : 0.5f));
                    x[j] = x[j] - fix;
                    if (j > 1)
                        x[j - 1] = x[j - 1] + fix;
                }
                for (int j = 2; j < kNodes; j++) {   /* not folded over itself */
                    const Vec d = x[j] - x[j - 2];
                    const float l = std::max(1e-3f, size(d)), least = 0.62f * (part[j] + part[j - 1]);
                    if (l < least)
                        x[j] = x[j] + d * ((least - l) / l * 0.5f);
                }
            }
            for (int j = 1; j < kNodes; j++) {
                if (button) {
                    if (inside) {   /* its floor, and its end */
                        x[j].y = std::max(x[j].y, 1.f);
                        x[j].x = std::min(x[j].x, 80.f);
                    }
                    /* and not below it on the screen, in front of it either */
                    x[j].y = std::max(x[j].y, (x[j].z * kSin - 7) / kCos);
                }
                if (box && grip[j] < 0.5f && m_hung[r] <= 0) {
                    /* out of the console's way: at once in the button; in the open, where that swims
                     * through them, no faster than one can follow */
                    const Vec out = box->clear(x[j]) - x[j];
                    x[j] = x[j] + (button ? out : at_most(out, 230 * h));
                }
                v[j] = at_most((x[j] - p[j]) * (1 / h), 700);
                p[j] = x[j];
            }
            p[0] = x[0];
        }
    }
}

/* --- what it does --------------------------------------------------------------------------- */

Vec Jelly::somewhere()
{
    const Room &r = m_room;
    return {between(r.left + 20, r.right - 20), between(r.low + 15, r.high - 10), between(-40, 50)};
}

void Jelly::ring_at(float x)
{
    m_ripple[m_next_ripple] = {0, {x, 0, 0}};
    m_next_ripple = (m_next_ripple + 1) % (int)std::size(m_ripple);
}

void Jelly::begin(Act a)
{
    if (a == LetGo || a == Drop) {
        m_box_is = a == LetGo ? Adrift : Falls;
        m_box_level = m_room.button ? kEdge + between(8, 24) : limit(m_box.y + between(-14, 14), m_room.low, m_room.high - 60);
        m_box_speed = m_speed * between(0.3f, 0.9f) + Vec{between(-14, 14), 0, 0};
        m_box_turning = (chance() < 0.5f ? 1 : -1) * between(0.35f, 1.7f);
        m_handled = m_now;
        m_lift = between(18, 50);
        begin(chance() < 0.5f ? Watch : Circle);
        return;
    }
    m_before = m_act;
    m_act = a;
    m_for = m_wait = 0;
    const float e = m_energy;
    m_side = chance() < 0.5f ? 1.f : -1.f;
    const bool in = m_box_is == Stands || m_box_is == Falls;   /* it is about the console, in the button */
    const Room &r = m_room;
    switch (a) {
    case Circle: {
        const Vec d = m_at - m_box;
        if (std::hypot(d.x, d.z) > 5)
            m_way = std::atan2(d.z, d.x);
        m_lap = between(0.55f, 0.90f) + between(0, 0.80f) * e;
        m_wide = in ? between(0.72f, 1.02f) : between(0.92f, 1.15f);
        m_high = in ? between(26, 40) : between(48, 74);
        m_until = between(0.4f, 1.6f) * 2 * kPi / m_lap;
        break;
    }
    case Rest:
        m_left = chance() < 0.55f;   /* on it */
        m_to = {between(33, 44) * m_side, between(17, 23), between(-6, 16)};
        m_until = between(3.5f, 8) + 8 * (1 - e);
        m_left = m_left || !r.button;
        break;
    case Peek:
        m_to = {limit(m_at.x + between(-45, 45), -84, 34), between(70, 80), between(-5, 15)};
        m_until = between(2, 4.5f);
        break;
    case Poke:
        m_left = 1 + (int)(between(0, 1.6f) + e);
        m_until = 14;
        break;
    case Roam:
        m_left = 1 + (int)between(0, 2.2f + 2.5f * e);
        m_to = m_at;
        m_until = 24;
        break;
    case Tumble:
        m_to = {m_at.x, std::min(m_at.y + between(16, 24), r.high - 10), m_at.z};
        m_way = -kPi / 2;
        m_lap = between(3.6f, 5.2f);
        m_until = 2 * kPi * (chance() < 0.25f + 0.3f * e ? 2.f : 1.f) / m_lap;
        break;
    case Dangle:
        m_to = {between(-150, 20), kEdge + between(2, 7), between(-4, 14)};
        m_until = between(3.5f, 8.5f);
        break;
    case Watch:
        m_to = {between(66, 98) * (m_box.x < -70 ? 1.f : m_box.x > 0 ? -1.f : m_side), between(20, 62), between(-22, 30)};
        m_until = between(1.6f, 4.5f);
        break;
    case Take:
        m_grip_side = m_side;
        for (float &low : m_low)
            low = between(4, 34);
        m_until = 12;
        break;
    case Carry:
        m_left = 1 + (int)between(0, 1.4f + 1.6f * e);
        m_to = m_at;
        m_until = 20;
        break;
    default:
        m_until = 9;
        break;
    }
}

/* What next: what can be done from here, some of it more to its liking just now, and rather
 * not what it did last. */
void Jelly::decide()
{
    struct {
        Act act;
        float weight;
    } can[12];
    int n = 0;
    float all = 0;
    const auto may = [&](Act a, float w) {
        w *= a == m_act ? 0.2f : a == m_before ? 0.55f : 1.f;
        if (w <= 0)
            return;
        can[n++] = {a, w};
        all += w;
    };
    const float e = m_energy, without = clamp01((float)(m_now - m_handled) / 45);
    const bool out = m_at.y > kEdge, home = m_room.button;
    switch (m_box_is) {
    case Held:
        may(Carry, m_before == Carry ? 0.1f : 0.5f * e);
        may(LetGo, 0.9f);
        may(Drop, home && m_box.x > -45 ? 0.55f : 0.f);
        may(Bring, home ? 0.45f + 0.5f * (1 - e) : 0.f);
        break;
    case Adrift:
        may(Circle, 1);
        may(Watch, 0.5f);
        may(Poke, 0.35f + 0.7f * e);
        may(Rest, home ? 0.f : 0.5f * (1 - e));
        may(Tumble, 0.35f * e);
        may(Roam, 0.3f * e);
        may(Take, m_box_kept ? 0.f : 0.25f + 1.6f * clamp01((float)(m_now - m_handled) / 25));
        break;
    case Falls:
    case Stands:
        may(Circle, 1);
        may(Rest, 0.2f + 1.5f * (1 - e));
        may(Peek, out ? 0.f : 0.8f);
        may(Poke, 0.3f + 0.4f * e);
        may(Roam, 0.3f + 1.1f * e);
        may(Tumble, out ? 0.7f * e : 0.f);
        may(Dangle, 0.4f);
        may(Take, m_box_is == Stands ? 0.15f + 1.1f * without : 0.f);
        break;
    }
    float at = chance() * all;
    for (int i = 0; i < n; i++)
        if ((at -= can[i].weight) <= 0 || i + 1 == n) {
            begin(can[i].act);
            return;
        }
}

void Jelly::act(bool focused, float dt)
{
    m_for += dt;
    /* The focus on its button: for the console, and off with it, and it stays there. */
    if (focused) {
        if (m_box_is == Held ? m_act != Carry : m_act != Take)
            begin(m_box_is == Held ? Carry : Take);
        m_stirred = m_now;
    } else if (m_for > m_until) {
        if (m_asleep > 0.5f || m_act == Led)
            m_until += 5;
        else
            decide();
    }
    const float e = m_energy;
    const float bk = box_scale(m_box);
    Vec there = m_at;
    float pace = 60, sure = 0.25f, eager = 1;
    bool wrap = m_box_is == Held, reach = false;
    switch (m_act) {
    case Circle: {
        m_way += m_side * m_lap * dt * (1 + 0.25f * drift(m_now * 0.4, 21));
        const float wide = m_wide * (1 + 0.10f * drift(m_now * 0.3, 22)) * bk;
        const bool in = m_room.button && m_box.y < 20;
        there = Vec{m_box.x, m_box.y + (m_high + 5 * drift(m_now * 0.35, 23)) * (in ? 1.f : bk), 0} +
                Vec{80 * wide * std::cos(m_way), 0, (in ? 50 : 62) * wide * std::sin(m_way)};
        if (in)
            there.x = std::min(there.x, 50.f);
        pace = 40 + 95 * m_lap;
        break;
    }
    case Rest:
        there = m_left ? m_box + Vec{0, 31, 0} : Vec{limit(m_box.x + m_to.x, -90, 52), m_to.y, m_to.z};
        there.y += 1.5f * drift(m_now * 0.2, 24);
        pace = m_room.button ? 34 : 48;
        break;
    case Peek:
        there = m_to;
        pace = 70;
        if (size(m_at - there) < 14 && m_now > m_glance_until) {   /* left, right */
            m_glance = {between(0.7f, 1.6f) * (m_glance.x > 0 ? -1.f : 1.f), 0, between(0, 0.8f)};
            m_glance_until = m_now + between(0.5f, 1.4f);
        }
        break;
    case Poke: {
        const Vec from = m_box + Vec{m_side * 47, 40, 14} * bk;
        there = from;
        pace = 75;
        if (m_wait > 0)
            m_wait -= dt;
        else if (size(m_at - from) < 13 * bk + 3)
            reach = true;
        if (m_reach == 0) {      /* the one of them nearest to it */
            float best = 1e9f;
            for (int i = 0; i < kTentacles; i++) {
                const float d = size(m_rope[i][0] - m_box);
                if (i != 2 && i != 5 && d < best)
                    best = d, m_reaching = i;
            }
        }
        if (m_reach > 0.97f) {   /* there! it rocks, and away */
            m_reach = 0.9f;
            m_flash = 1;
            m_light[m_reaching] = {0, 2.4f, 0, false};
            const float hard = between(0.6f, 1.4f);
            if (m_box_is == Adrift) {
                m_box_speed = m_box_speed + Vec{-m_side * 26 * hard, 6, 0};
                m_box_turning += -m_side * hard;
            } else {
                m_box_leaning += m_side * 2.6f * hard;
            }
            m_speed = m_speed + Vec{m_side * 80 * bk, 26 * bk, 0} * hard;
            m_beat = 0;
            m_depth = 1.2f;
            m_wait = between(0.5f, 1.6f);
            if (--m_left <= 0)
                m_for = m_until - m_wait * 0.8f;
        }
        break;
    }
    case Roam:
        if (m_wait > 0) {
            m_wait -= dt;
        } else if (size(m_at - m_to) < 20) {
            if (m_left-- <= 0) {
                m_until = 0;
                break;
            }
            for (int i = 0; i < 6; i++) {   /* not just next to where it is */
                m_to = m_room.button ? Vec{between(-190, 42), between(134, 158), between(-34, 34)} : somewhere();
                if (std::fabs(m_to.x - m_at.x) > 60)
                    break;
            }
            m_pace = between(42, 80) + between(0, 90) * e;
            m_wait = chance() < 0.3f ? between(0.4f, 1.6f) : 0.f;
        }
        there = m_wait > 0 ? m_at + m_speed * 0.4f : m_to;
        pace = m_pace;
        break;
    case Tumble: {
        m_way += m_side * m_lap * dt;
        const float r = 24;
        there = m_to + Vec{r * std::cos(m_way), r * std::sin(m_way), 0};
        pace = 230;
        sure = 0.8f;
        const Vec ahead{-m_side * std::sin(m_way), m_side * std::cos(m_way), 0};
        m_up = unit(mix(m_up, ahead, 1 - std::exp(-9 * dt)));
        break;
    }
    case Dangle:
        there = m_to + Vec{0, 1.5f * drift(m_now * 0.25, 25), 0};
        pace = 62;
        break;
    case Watch:
        there = m_box + m_to;
        if (m_room.button && m_box.y < 20)        /* (it stands in the button: from above) */
            there = {limit(m_box.x + m_to.x * 0.8f, -120, 50), 150, m_to.z};
        there.x = limit(there.x, m_room.left + 15, m_room.right - 1);
        pace = 80;
        if (m_now > m_glance_until - 0.2) {
            m_glance = unit(m_box - m_at) * 0.9f;
            m_glance_until = m_now + 0.4;
        }
        break;
    case Take: {
        const Vec over = m_box + Vec{0, kOver * bk, 0};
        const float off = std::hypot(m_at.x - over.x, m_at.z - over.z);
        there = over + Vec{0, std::min(26.f, off * 0.55f), 0};   /* in over it, then down */
        pace = focused ? 330 : 85;
        sure = focused ? 0.6f : 0.4f;
        eager = focused ? 1.8f : 1;
        wrap = off < (focused ? 18 : 13) && std::fabs(m_at.y - over.y) < (focused ? 24 : 16);
        if (m_wrap > 0.9f && m_box_is != Held) {
            m_box_is = Held;
            m_box_kept = false;
            m_flash = 1;
            m_handled = m_now;
            begin(Carry);
        }
        break;
    }
    case Carry:
        if (focused) {           /* at the button's end, and never quite still */
            there = {-6 + 16 * drift(m_now * 0.33, 26), 149 + 4 * drift(m_now * 0.41, 27), 14 * drift(m_now * 0.29, 28)};
            pace = 150;
            eager = 1.3f;
        } else {
            if (m_wait > 0) {
                m_wait -= dt;
            } else if (size(m_at - m_to) < 18) {
                if (m_left-- <= 0) {
                    m_until = 0;
                    break;
                }
                m_to = m_room.button ? Vec{between(-140, 14), between(147, 157), between(-20, 24)} : somewhere();
                m_pace = between(48, 78) + 45 * e * chance();
                m_wait = chance() < 0.35f ? between(0.3f, 1.4f) : 0.f;
            }
            there = m_to;
            pace = m_pace;
        }
        sure = 0.45f;
        break;
    case Led:
        there = m_to;
        pace = m_pace;
        sure = 0.35f;
        eager = m_eager;
        break;
    case Bring:
        there = {m_box_home, kOver * kInside, 0};
        pace = 75;
        sure = 0.5f;
        if (m_box.y < 1.5f && m_box_is == Held && std::fabs(m_box.x - m_box_home) < 6) {
            m_box_is = Stands;
            m_handled = m_now;
            m_until = m_for + between(0.5f, 1.2f);
        }
        if (m_box_is == Stands)
            there.y += 8;
        break;
    default:
        break;
    }
    m_wrap = clamp01(m_wrap + (wrap ? 1.f / (focused ? 0.42f : 0.9f) : -1 / 0.7f) * dt);
    m_reach = clamp01(m_reach + (reach ? 1 / 0.45f : -1 / 0.35f) * dt);
    const float before = m_at.y;
    swim(there, pace, sure, eager, dt);
    if (m_act != Tumble)
        turn(smoothstep(m_wrap), dt);
    if (m_room.button && (before < kEdge) != (m_at.y < kEdge) && m_act != Dangle)
        ring_at(m_at.x);
}

void Jelly::move_box(float dt)
{
    m_box_was = m_box;
    const float before = m_box.y;
    const int steps = std::max(1, (int)std::ceil(dt * 120));
    const float h = dt / (float)steps;
    float lean = 0, stiff = 80, loose = 2.6f;     /* standing, it rocks back */
    for (int i = 0; i < steps; i++) {
        switch (m_box_is) {
        case Held: {     /* it hangs from the jellyfish, and swings */
            const Vec there = m_at - Vec{0, kOver * box_scale(m_box), 0};
            m_box_speed = m_box_speed + ((there - m_box) * 110 - (m_box_speed - m_speed) * 19) * h;
            m_box_turning = ease_to(m_box_turning, 0.25f * drift(m_now * 0.2, 31) + 0.8f * m_whirl, 3, h);
            lean = limit(-m_speed.x * 0.0028f, -0.26f, 0.26f) + 0.05f * drift(m_now * 0.5, 32);
            stiff = 26, loose = 2.2f;
            if (m_box_aims)
                lean = m_box_place_lean, stiff = 20, loose = 7;
            break;
        }
        case Adrift:     /* it hangs in the water, turning, and is carried a little */
            if (m_box_kept) {
                m_box_speed = m_box_speed + (at_most(m_box_place - m_box, 60) * 2.6f - m_box_speed * 2.9f) * h;
                const float whole = m_box_place_turn + 2 * kPi * std::round((m_box_turn - m_box_place_turn) / (2 * kPi));
                m_box_turning = ease_to(m_box_turning, limit((whole - m_box_turn) * 1.5f, -1.4f, 1.4f), 3, h);
                lean = m_box_place_lean + 0.03f * drift(m_now * 0.3, 36);
                stiff = 12, loose = 5;
                break;
            }
            m_box_speed = m_box_speed * std::exp(-0.8f * h);
            m_box_speed.y += ((m_box_level + 4 * drift(m_now * 0.3, 33) - m_box.y) * 2.2f - m_box_speed.y * 1.6f) * h;
            m_box_speed.x += (5 * drift(m_now * 0.15, 34) - std::max(0.f, m_box.x - m_room.right + 36) * 1.5f + std::max(0.f, m_room.left + 75 - m_box.x) * 1.5f) * h;
            m_box_speed.z += -m_box.z * 1.2f * h;
            m_box_turning = ease_to(m_box_turning, 0.3f * drift(m_now * 0.1, 35), 0.12f, h);
            lean = 0.24f * drift(m_now * 0.22, 36);
            stiff = 5, loose = 2;
            break;
        case Falls:      /* home, slowly, as things do in water; over the button's end by then */
            m_box_speed = m_box_speed * std::exp(-1.2f * h);
            m_box_speed.y -= 88 * h;
            m_box_speed.x += (limit(m_box.x, -30, 10) - m_box.x) * 5 * h;
            m_box_speed.z += -m_box.z * 5 * h;
            lean = 0.3f * drift(m_now * 0.7, 37);
            stiff = 12, loose = 2;
            if (m_box.y <= 0) {
                m_box.y = 0;
                m_box_leaning += limit(m_box_speed.x * 0.02f, -1, 1) + between(-1.2f, 1.2f);
                m_box_speed.y *= -0.32f;
                if (std::fabs(m_box_speed.y) < 9) {
                    m_box_is = Stands;
                    m_box_home = limit(m_box.x, -30, 10);
                    m_flash = 0.7f;
                }
            }
            break;
        case Stands:
            m_box_speed = m_box_speed + ((Vec{m_box_home, 0, 0} - m_box) * 60 - m_box_speed * 13) * h;
            m_box_turning = ease_to(m_box_turning, limit((2 * kPi * std::round(m_box_turn / (2 * kPi)) - m_box_turn) * 1.6f, -1.2f, 1.2f), 5, h);
            break;
        }
        m_box = m_box + m_box_speed * h;
        if (m_room.button)
            m_box.y = std::max(m_box.y, 0.f);
        m_box_leaning += ((lean - m_box_lean) * stiff - m_box_leaning * loose) * h;
        m_box_lean = limit(m_box_lean + m_box_leaning * h, m_room.button ? -0.5f : -2.8f, m_room.button ? 0.5f : 2.8f);
        m_box_turn += m_box_turning * h;
    }
    if (m_room.button)
        m_box = {limit(m_box.x, -220, 60), limit(m_box.y, 0, 170), limit(m_box.z, -60, 60)};
    if (std::fabs(m_box_turn) > 4 * kPi)
        m_box_turn = std::fmod(m_box_turn, 2 * kPi);
    if (m_room.button && (before < kEdge - 25) != (m_box.y < kEdge - 25))
        ring_at(m_box.x);
    const float on = m_box_is == Held ? 0.85f + 0.15f * drift(m_now * 1.3, 38)
                     : m_box_is == Stands ? 0.08f + 0.08f * drift(m_now * 0.4, 38)
                                          : 0.40f + 0.25f * drift(m_now * 0.9, 38);
    m_on = ease_to(m_on, std::max(clamp01(on), m_box_lit), 3, dt);
}

/* --- drawing it ----------------------------------------------------------------------------- */

void Jelly::draw_it(const View &view, const Body &body, const Stand *box, float line)
{
    const float wound = box ? smoothstep(m_wrap) : 0.f, awake = 1 - 0.55f * m_asleep;
    const float glow = (0.55f + 0.35f * body.squeeze + 0.10f * drift(m_now * 0.7, 41) + 0.4f * m_flash) * awake;
    const float k = body.unit / kUnit;
    gfx::glow(view(body.at + body.up * (20 * k)), 72 * k * view.size, 62 * k * view.size, alpha(kRed, 0.15f * glow));
    Strand s[kRopes];
    for (int i = 0; i < kRopes; i++)
        s[i] = strand_of(view, m_rope[i], i, body.unit, 0.75f * wound, box);
    const auto strands = [&](bool behind) {
        for (int n = 0; n < kRopes; n++) {
            const int i = (n + kTentacles) % kRopes;   /* the arms first */
            draw_strand(s[i], i, behind, line, (i < kTentacles ? 1 : 1 - wound) * (0.45f + 0.55f * awake));
            if (i < kTentacles && m_light[i].wait <= 0 && m_light[i].t < 1)
                draw_light(s[i], behind, m_light[i].up ? 1 - m_light[i].t : m_light[i].t, line * 1.05f);
        }
    };
    if (!box) {
        strands(false);
        draw_bell(body, view, line, glow);
        return;
    }
    /* The console is in front of the bell only where that is behind it, close by. */
    const bool bell_behind = wound < 0.5f && body.at.z < box->at.z - 5;
    strands(true);
    if (bell_behind)
        draw_bell(body, view, line, glow);
    draw_console(view, *box, body.at + body.up * (12 * k), 1.35f * glow * (0.6f + 0.4f * k), clamp01(m_on + m_flash),
                 1.7f * (0.4f + 0.6f * box->scale));
    strands(false);
    if (!bell_behind)
        draw_bell(body, view, line, glow);
}

void Jelly::draw_in_button(const gfx::Rect &button, bool focused, Point look, double now, float dt, float opacity)
{
    dt = std::min(dt, 0.05f);
    m_now = now;
    m_room = Room();
    const bool first = !m_born;
    if (first) {
        wake_up(now);
        m_box_turn = 0;
        begin(chance() < 0.7f ? Circle : Rest);
        m_at = {limit(between(-60, 40), -60, 40), 34, between(-20, 20)};
        m_look = look;
    }
    const View view{{button.x + button.w - 88, button.y + button.h - 11}, 1};
    /* The viewer goes somewhere: sometimes it looks up. */
    if (std::hypot(look.x - m_look.x, look.y - m_look.y) > 8) {
        const Point me = view(m_at);
        const float dx = look.x - me.x, dy = me.y - look.y, l = std::max(1.f, std::hypot(dx, dy));
        if (m_asleep < 0.4f && chance() < 0.4f) {
            m_glance = {1.3f * dx / l, 0.5f * dy / l, 0.3f};
            m_glance_until = now + between(0.5f, 1.5f);
        } else if (m_asleep > 0.4f && chance() < 0.3f) {
            m_asleep = 0.38f;     /* half awake */
            m_energy = std::max(m_energy, 0.4f);
        }
        m_look = look;
        m_stirred = now;
    }
    mood(now, dt);
    beat(dt);
    act(focused, dt);
    move_box(dt);
    const float k = its_scale(m_at);
    const Body it = body(k);
    const Stand box(m_box, box_scale(m_box), m_box_turn, m_box_lean);
    if (first)
        for (int r = 0; r < kRopes; r++)
            for (int j = 0; j < kNodes; j++)
                m_rope[r][j] = it.root(r) + it.root_way(r) * (it.length(r) * 0.7f * (float)j / (kNodes - 1));
    trail(it, &box, dt);

    for (Ring *rings : {m_ripple, m_ping})
        for (int i = 0; i < 3; i++)
            rings[i].t = std::min(1.f, rings[i].t + dt / (rings == m_ripple ? 1.2f : 1.7f));
    if (now > m_ping_at) {        /* now and then it calls out */
        m_ping_at = now + between(25, 80);
        if (m_asleep < 0.3f)
            m_ping[0] = {0, m_at + m_up * (18 * k)}, m_ping[1] = {-0.22f, m_at + m_up * (18 * k)};
    }
    if (opacity <= 0)
        return;

    gfx::push_opacity(opacity);
    /* The water in the button is lit by whoever is in it. */
    const float in = 1 - smoothstep((m_at.y - 40) / 80);
    gfx::glow({view.at.x + 0.5f * m_at.x * in, button.y + button.h / 2}, 92, button.h / 2,
              alpha(kRed, (0.09f + 0.15f * in) * (1 - 0.5f * m_asleep) + 0.08f * m_flash));
    const auto ellipse = [](Point at, float r, float flat, float width, uint32_t c) {
        Point p[56];
        for (int i = 0; i < (int)std::size(p); i++) {
            const float a = 2 * kPi * (float)i / (float)std::size(p);
            p[i] = {at.x + r * std::cos(a), at.y + flat * r * std::sin(a)};
        }
        gfx::stroke(p, (int)std::size(p), width, c, c, true);
    };
    for (const Ring &r : m_ripple)
        for (int i = 0; i < 2; i++) {
            const float t = r.t - 0.18f * (float)i;
            if (t > 0 && r.t < 1)
                ellipse({view.at.x + r.at.x, button.y}, 14 + 60 * t, 0.16f, 1.4f, alpha(kCore, 0.8f * (1 - t) * (1 - t)));
        }
    for (const Ring &r : m_ping)
        if (r.t > 0 && r.t < 1)
            ellipse(view(r.at), 16 + 56 * r.t, 1, 1.4f, alpha(kRed, 0.7f * (1 - r.t)));
    draw_it(view, it, &box, 1.7f * (0.4f + 0.6f * k));
    gfx::pop_opacity();
}

/* --- out in the open -------------------------------------------------------------------------- */

void Jelly::draw_small(const View &from, float line)
{
    View view = from;
    const Body it = body(1);
    const Stand box(m_box, 1, m_box_turn, m_box_lean);
    if (jelly::size(m_at - m_box) < 150) {     /* the two of them, */
        view.mid = (m_at + m_box) * 0.5f;
        draw_it(view, it, &box, line);
        return;
    }
    view.mid = m_box;                          /* or each for itself */
    draw_console(view, box, m_at, 0.1f, clamp01(m_on + m_flash), line);
    view.mid = m_at;
    draw_it(view, it, nullptr, line);
}

void Jelly::put(Vec at, double now, bool with_console)
{
    if (!m_born)
        wake_up(now);
    m_now = now;
    m_room.button = false;
    m_at = m_to = at;
    m_speed = m_push = m_wobble = m_wobble_speed = Vec();
    m_up = {0, 1, 0};
    m_box = m_box_was = at - Vec{0, kOver, 0};
    m_box_speed = Vec();
    m_box_is = with_console ? Held : Adrift;
    m_box_level = m_box.y;
    m_wrap = with_console ? 1.f : 0.f;
    const Body it = body(1);
    for (int r = 0; r < kRopes; r++)
        for (int j = 0; j < kNodes; j++)
            m_rope[r][j] = it.root(r) + it.root_way(r) * ((m_hung[r] > 0 ? m_hung[r] : it.length(r) * kOpen) * (float)j / (kNodes - 1)), m_rope_speed[r][j] = Vec();
}

void Jelly::lead(Vec there, float pace, float eager)
{
    if (m_act != Led) {
        begin(Led);
        m_until = 1e6f;
    }
    m_to = there;
    m_pace = pace;
    m_eager = eager;
}

void Jelly::let_be()
{
    if (m_act == Led)
        decide();
}

void Jelly::hand_over(Vec speed)
{
    if (m_box_is != Held)
        return;
    begin(LetGo);
    m_box_speed = speed;
}

void Jelly::box_to(Vec foot, float turn, float lean)
{
    if (m_box_is == Held)
        hand_over(m_box_speed);
    m_box_kept = true;
    m_box_place = foot;
    m_box_place_turn = turn;
    m_box_place_lean = lean;
}

void Jelly::look_at(Vec there, double until)
{
    m_glance = jelly::unit(there - m_at) * 1.1f;
    m_glance_until = until;
}

void Jelly::tug(int rope, float where, Vec much)
{
    for (int j = 1; j < kNodes; j++) {
        const float d = ((float)j / (kNodes - 1) - where) * 4;
        m_rope_speed[rope][j] = m_rope_speed[rope][j] + much * std::exp(-d * d);
    }
}

void Jelly::live(const Room &room, double now, float dt)
{
    dt = std::min(dt, 0.05f);
    m_room = room;
    m_room.button = false;
    m_now = now;
    mood(now, dt);
    const float before = m_beat;
    beat(dt);
    if (before < 0.42f && m_beat >= 0.42f)       /* the beat's light is at its rim: on down some of them */
        for (Light &l : m_light)
            if ((l.wait > 0 || l.t >= 1) && chance() < 0.55f)
                l = {0, between(0.35f, 0.75f), 0, false};
    act(false, dt);
    move_box(dt);
    m_fan = std::fmod(m_fan + (0.6f + 13 * clamp01(m_on + m_flash)) * dt, 2 * kPi);
    const Stand box = console();
    trail(body(1), &box, dt);
}

void Jelly::draw_large(const View &view, const gfx::Texture *label, float label_in, const jelly::OnBell *name) const
{
    Shine s;
    s.now = m_now;
    s.awake = 1 - 0.55f * m_asleep;
    const Body it = body(1);
    s.glow = 0.55f + 0.35f * it.squeeze + 0.10f * drift(m_now * 0.7, 41) + 0.4f * m_flash;
    s.wave = (m_beat - 0.08f) / 0.36f;
    s.wound = m_wrap;
    s.on = clamp01(m_on + m_flash);
    s.fan = m_fan;
    s.bare = m_bare;
    s.gold = cartridge;
    s.label = label;
    s.label_in = label_in;
    s.name = name;
    for (int i = 0; i < kTentacles; i++)
        s.light[i] = m_light[i].wait > 0 ? 0 : m_light[i].up ? 1 - m_light[i].t : m_light[i].t;
    const Stand box = console();
    jelly::draw_large(view, it, m_rope, &box, s);
}

void Jelly::draw_alone(Point middle, float size_, float reach, bool asking, double now, float dt, float opacity)
{
    dt = std::min(dt, 0.05f);
    m_now = now;
    const float s = size_ / 78;
    /* In its own measures it swims well over the button's edge, where it is at its full size;
     * the middle of its bell is what is to be in the middle here. */
    const Vec mid{0, 150, 0};
    const bool first = !m_born;
    if (first) {
        wake_up(now);
        m_at = m_to = mid;
        m_until = 0;
        m_ping_at = now + 0.3;
    }
    if (asking)
        m_stirred = now, m_energy = std::max(m_energy, 0.7f);
    mood(now, dt);
    beat(dt);
    m_for += dt;
    if (m_for > m_until || jelly::size(m_at - m_to) < 9) {   /* here, there; without anything to look for, not far */
        const float far = asking ? 1.f : 0.2f;
        m_to = mid + Vec{between(-95, 95) * far, between(-26, 30) * far, between(-40, 40) * far};
        m_pace = asking ? between(55, 130) : between(18, 34);
        m_for = 0;
        m_until = asking ? between(1.2f, 3) : between(3, 6);
    }
    swim(m_to, m_pace, 0.25f, 1, dt);
    turn(0, dt);
    const Body it = body(1);
    if (first)
        for (int r = 0; r < kRopes; r++)
            for (int j = 0; j < kNodes; j++)
                m_rope[r][j] = it.root(r) + it.root_way(r) * (it.length(r) * (float)j / (kNodes - 1));
    trail(it, nullptr, dt);
    if (asking && now > m_ping_at) {
        m_ping[m_next_ping] = {0, m_at + m_up * 18};
        m_next_ping = (m_next_ping + 1) % (int)std::size(m_ping);
        m_ping_at = now + between(1.3f, 2.1f);
    } else if (!asking) {
        m_ping_at = now + 0.4;
    }
    for (Ring &r : m_ping)
        r.t = std::min(1.f, r.t + dt / 4.6f);
    if (opacity <= 0)
        return;

    const View view{{middle.x, middle.y + (mid.y + 18) * kCos * s}, s};
    gfx::push_opacity(opacity);
    for (const Ring &g : m_ping) {
        if (g.t >= 1)
            continue;
        const float r = reach * (0.10f + 0.90f * g.t), k = std::min(1.f, g.t / 0.10f) * (1 - g.t);
        const Point at = view(g.at);
        Point ring[90];
        for (int j = 0; j < (int)std::size(ring); j++) {
            const float w = 2 * kPi * (float)j / (float)std::size(ring);
            ring[j] = {at.x + r * std::cos(w), at.y + r * std::sin(w)};
        }
        gfx::stroke(ring, (int)std::size(ring), 30, alpha(kRed, 0.22f * k), alpha(kRed, 0.22f * k), true, true);
        gfx::stroke(ring, (int)std::size(ring), 1.8f, alpha(kRed, 0.75f * k), alpha(kRed, 0.75f * k), true);
    }
    draw_it(view, it, nullptr, std::max(1.7f, 0.0145f * size_));
    gfx::pop_opacity();
}

} // namespace ui
