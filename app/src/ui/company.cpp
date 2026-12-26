/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_HALL_V1: see company.h.
 */
#include "ui/company.h"
#include "ui/brood.h"
#include "ui/friends.h"
#include "ui/jelly.h"
#include "ui/jelly_draw.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <vector>

namespace ui {
namespace company {

using hall::Heap;
using hall::Place;
using hall::Sees;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;
using jelly::Vec;

namespace {

constexpr float kEach = Medusa::kDegree;                /* pixels to a degree */
constexpr float kPixel = kPi / 180 / kEach;             /* and how much of its distance one of them is */
constexpr float kApart = 0.064f;                        /* from one eye to the other, more or less */

/* While that is there, they are all round (ui/medusa.h). */
struct Round {
    Round() { Medusa::s_round = true; }
    ~Round() { Medusa::s_round = false, Medusa::s_eye = {}; }
};

float size(Place p) { return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z); }
/* Where that is in the room, and the other way. */
Place there(gfx::Point at, float metres)
{
    const float az = at.x / kEach * kPi / 180, el = -at.y / kEach * kPi / 180;
    return {metres * std::sin(az) * std::cos(el), metres * std::sin(el), -metres * std::cos(az) * std::cos(el)};
}
Sea::Spot spot(Place p, float wide)
{
    const float d = std::max(0.1f, size(p));
    return {{std::atan2(p.x, -p.z) * 180 / kPi * kEach, -std::asin(p.y / d) * 180 / kPi * kEach}, wide, Medusa::as_near(d)};
}

/* How high the ground is there (the hill, the bridge, the floor, the steps before the screen, the rows). */
float ground(float x, float z)
{
    const float r = std::hypot(x, z), ahead = -z;
    if (std::hypot(x, z - hall::kHillZ) < hall::kHill + 0.1f)
        return hall::kDeck;
    if (std::fabs(x) < 1.4f && z > 0)
        return hall::kDeck + 0.45f * clamp01((z - 5.5f) / 11);
    if (ahead > 7.1f && std::fabs(x) < 15)
        return hall::kFloor + 0.38f * std::min(4.f, std::floor((ahead - 7.1f) / 0.62f) + 1);
    if (r > 9.3f && (ahead < 0 || std::fabs(x) > 1.28f * ahead))
        return hall::kFloor + std::min(4.2f, 0.52f * (1 + (r - 9.4f) / 1.18f));
    return hall::kFloor;
}

struct State {
    std::unique_ptr<Brood> brood, others;       /* the friends; and who else has come to see what is on */
    Sea sea;
    Around a;
    double met = -1;                    /* since when they are here with him */
    struct Whom {
        const Brood::One *o;
        Place at;
        float far;
        bool below, before;
    };
    std::vector<Whom> all;              /* the farthest first */
    std::vector<uint8_t> drawn;         /* for this eye */
    int eye = -1;
    /* what each looks like from here; the last is for whoever is so near that each eye has its own */
    struct Look {
        bool is = false;
        Vec up;
        gfx::Drawing own, light;
    };
    std::vector<Look> looks_like;
    /* The first of them all with its console (ui/jelly.h), beside him. */
    Jelly first;
    bool first_there = false, first_drawn = false;
    double first_met = -100, first_seen = 0;
    gfx::Drawing first_own;
    /* whom he looks at */
    uint32_t gaze = 0;
    double gaze_since = 0, gaze_told = -100;
    Place looks{0, 0, -1};
    /* the far ones */
    struct Far {
        float a, r, y, size, beat, quick, lean;
        uint32_t line, glass;
    };
    std::vector<Far> swarm;
    /* what he has given them: where, and how long it has been there */
    struct Crumb {
        gfx::Point at;
        float age, own;
    };
    std::vector<Crumb> food;
};
constexpr float kFoodZ = 0.66f;         /* (as far off as one can throw something under water) */
/* Where the first of them lives: to his right, within reach; and how large one of its measures is (its bell
 * has 78). It has its own ways there: to the right as he sees it, up, and towards him. */
constexpr Place kHome{1.13f, -0.46f, -0.86f};
constexpr float kHomeFar = 1.49f, kUnit = 0.0031f;
struct Ways {
    Place r, b;
};
const Ways &home_ways()
{
    static const Ways w = [] {
        const float flat = std::hypot(kHome.x, kHome.z);
        return Ways{{-kHome.z / flat, 0, kHome.x / flat}, {-kHome.x / flat, 0, -kHome.z / flat}};
    }();
    return w;
}
/* A place of the room's in those. */
Vec at_home(Place p)
{
    const Ways &w = home_ways();
    const Place d{p.x - kHome.x, p.y - kHome.y, p.z - kHome.z};
    return {(d.x * w.r.x + d.z * w.r.z) / kUnit, d.y / kUnit, (d.x * w.b.x + d.z * w.b.z) / kUnit};
}
State &st()
{
    static State s;
    return s;
}

/* What the water does not let through: the ground, the seats with somebody else's back in them, the front of
 * the temple, and he himself. */
void keep(Medusa &o, bool held, float dt)
{
    if (held)
        return;
    float d = Medusa::metres(o.z);
    Place p = there(o.at, d);
    const float w = o.s() * kPixel * d;                 /* how wide it is */
    /* not through what stands before the screen */
    const float ahead = -p.z, most = 9.7f;
    if (ahead > most && std::fabs(p.x) < 15 && p.y < 9) {
        o.z = std::min(1.2f, o.z + 0.5f * dt), o.v.z = std::max(o.v.z, 0.f);
        d = Medusa::metres(o.z), p = there(o.at, d);
    }
    /* nor behind the columns */
    if (d > 18.2f && p.y < 9)
        o.z += 0.4f * dt, o.v.z = std::max(o.v.z, 0.f);
    const float low = ground(p.x, p.z) + 0.30f * w + 0.12f - p.y;
    if (low > 0) {
        o.at.y -= std::min(low, 0.6f * dt + 0.35f * low) / (d * kPixel);
        o.v.y = std::max(o.v.y, 0.2f * o.s());
    }
    for (const float s : {-1.f, 1.f}) {                 /* round the seats beside him */
        const Place q{p.x - s * 1.95f, p.y + 0.55f, p.z - 0.25f};
        const float l = size(q), least = 0.62f + 0.35f * w;
        if (l < least && l > 1e-3f)
            o.push({0.6f * q.x / l / (d * kPixel) * dt * 8, (0.3f + 0.7f * std::max(0.f, q.y / l)) / (d * kPixel) * dt * 6, 0});
    }
    if (d < 0.62f)
        o.z -= 0.6f * dt, o.v.z = std::min(o.v.z, 0.f);
    /* and not between him and what he reads, unless there is something to eat */
    const State &now = st();
    if (now.a.page && now.food.empty() && d < 3.6f && std::fabs(o.at.x) < 37 * kEach && o.at.y > -18 * kEach && o.at.y < 26 * kEach)
        o.z -= 0.35f * dt, o.v.z = std::min(o.v.z, 0.f);
    /* nor right before his face while a film is on, where the least of them is as large as the screen */
    if (now.a.film && d < 2.6f && std::fabs(o.at.x) < 44 * kEach && o.at.y > -36 * kEach && o.at.y < 26 * kEach)
        o.z -= 0.35f * dt, o.v.z = std::min(o.v.z, 0.f);
}

/* Where one can sit there, and what there is to see. */
void furnish(Sea &sea)
{
    using namespace hall;
    sea.seats.clear(), sea.sights.clear();
    const auto seat = [&](Place p, float wide) { sea.seats.push_back(spot(p, wide)); };
    for (const Mark k : {BesideL, BesideR})
        for (int i = 0; i < marks(k); i++) {
            const Place p = mark(k, i);
            for (int twice = 0; twice < 3; twice++)     /* (the best there are: they are thought of first) */
                seat({p.x, p.y + 0.12f, p.z}, 0.5f);
        }
    for (const Mark k : {StoolL, StoolR})
        for (int i = 0; i < marks(k); i++) {
            const Place p = mark(k, i);
            seat({p.x, p.y + 0.09f, p.z}, 0.22f);
        }
    for (int i = 0; i < marks(Head); i++)
        seat(mark(Head, i), 1);
    uint32_t n = 0;
    for (int row = 0; row < 4; row++)
        for (int k = -6; k <= 6; k++) {
            const float a = 0.31f * ((float)k + 0.4f * std::sin((float)(++n) * 2.7f)), r = 9.4f + 1.18f * (float)row + 0.4f;
            if (std::fabs(a) < 0.14f || std::fabs(a) > 2.05f)
                continue;
            seat({r * std::sin(a), kFloor + 0.52f * (float)(row + 1) + 0.28f, r * std::cos(a)}, 0.8f);
        }
    sea.sights.push_back({{0, -92}, 430, 0.18f});       /* what is on */
    const auto sight = [&](Mark k, float wide, float near) {
        for (int i = 0; i < std::min(2, marks(k)); i++) {
            Sea::Spot s = spot(mark(k, i), wide);
            s.z = std::max(s.z, near);
            sea.sights.push_back(s);
        }
    };
    sight(Gate, 120, 0.05f), sight(Tip, 60, 0.05f), sight(Bolt, 60, 0.05f), sight(Lantern, 60, 0.0f), sight(Table, 40, 0.9f), sight(Head, 70, 0.2f), sight(Sign0, 60, 0.05f);
    sea.sights.push_back({spot({-1.0f, -0.55f, 0.30f}, 40).at, 40, 0.92f});       /* a bowl of pearls */
}

/* --- the far ones ---------------------------------------------------------------------------------------- */

void hatch(State &s)
{
    uint32_t r = 88172645u;
    const auto g = [&] { r ^= r << 13, r ^= r >> 17, r ^= r << 5; return (float)(r >> 8) / 16777216.f; };
    static const uint32_t line[5] = {0xffff9ab8u, 0xff8fe4ffu, 0xffd2b4ffu, 0xffffd79au, 0xffa8ffe0u}, glass[5] = {0xffb03a66u, 0xff2a80b8u, 0xff6a48b8u, 0xffb87a30u, 0xff2f9a86u};
    for (int k = 0; k < 9; k++) {       /* in nine schools, each of one kind */
        const float a0 = 2 * kPi * ((float)k + 0.6f * g()) / 9, r0 = 30 + 34 * g(), y0 = 7 + 24 * g(), wide = 0.16f + 0.20f * g();
        const int kind = (int)(4.99f * g()), many = 12 + (int)(16 * g());
        for (int i = 0; i < many; i++) {
            const float u = g() + g() - 1, v = g() + g() - 1;
            s.swarm.push_back({a0 + wide * u, r0 + 9 * (g() - 0.5f), y0 + 6.5f * v, 0.9f + 1.5f * g() * g(), g(), 0.75f + 0.5f * g(), g() - 0.5f, line[kind], glass[kind]});
        }
    }
    std::sort(s.swarm.begin(), s.swarm.end(), [](const State::Far &a, const State::Far &b) { return a.r > b.r; });
}

uint32_t inked(uint32_t c, float a)     /* premultiplied, r in the low byte */
{
    a = clamp01(a);
    const auto one = [&](int s) { return (uint32_t)((float)((c >> s) & 255u) * a + 0.5f); };
    return one(16) | one(8) << 8 | one(0) << 16 | (uint32_t)(255 * a + 0.5f) << 24;
}

/* One of them: a cap that opens and closes, a light in it, and four long threads. */
void far_one(const State &s, const Sees &e, Heap &h, const State::Far &f)
{
    const double now = s.a.now;
    const float t = (float)std::fmod(now * 0.42 * (double)f.quick + (double)f.beat, 1.0), pull = std::pow(std::sin(kPi * std::pow(t, 0.55f)), 2.f);
    const float a = f.a + (float)std::fmod(now * 0.0017, 2.0 * kPi) + 0.02f * drift(now * 0.05, (uint32_t)(f.r * 100)), y = f.y + 0.8f * std::sin((float)std::fmod(now * 0.08 + (double)f.beat * 6, 2.0 * kPi)) + 0.25f * f.size * pull;
    const Place c{f.r * std::sin(a), y, -f.r * std::cos(a)}, o = e.own(c);
    if (o.z < 1 || e.misses(o, 3 * f.size))
        return;
    /* on a card that stands upright before him, leaning a little */
    const float d = size(c), k = f.size / o.z, lean = 0.35f * f.lean + 0.10f * drift(now * 0.2, (uint32_t)(f.beat * 1000)), cs = std::cos(lean), sn = std::sin(lean);
    const Place up = e.own({c.x, c.y + 1, c.z});
    const float ux = (up.x - o.x), uy = (up.y - o.y), x0 = e.x(o), y0 = e.y(o);
    const auto at = [&](float x, float v, uint32_t c2) {        /* x across it, v up, of its width */
        const float rx = (x * cs - v * sn) * k, ry = (x * sn + v * cs) * k;
        h.dot(x0 + (rx * uy + ry * ux) * e.ax, y0 + (ry * uy - rx * ux) * e.ay, c2);
    };
    const float clear = clamp01(1.25f - d / 80) * (0.50f + 0.25f * s.a.house) * (0.6f + 0.4f * clamp01((float)(now - s.met) / 6));
    const float wide = 0.5f * (1 - 0.22f * pull), high = 0.36f + 0.12f * pull;
    const uint16_t first = (uint16_t)h.v.size();
    if (h.v.size() > 64000)
        return;
    const uint32_t in = inked(f.glass, 0.34f * clear), top = inked(f.line, 0.62f * clear), edge = inked(f.line, 0.80f * clear);
    at(0, 0.10f, in);
    constexpr int n = 9;
    for (int i = 0; i <= n; i++) {      /* over the top, from one side to the other: the glass, its edge, and nothing */
        const float w = kPi * (float)i / n, x = -std::cos(w), v = std::pow(std::max(0.f, std::sin(w)), 0.8f);
        at(0.94f * wide * x, 0.92f * high * v, i == 0 || i == n ? edge : top);
        at(1.04f * wide * x, 1.05f * high * v, 0);
    }
    for (int i = 0; i < n; i++) {
        const uint16_t p = (uint16_t)(first + 1 + 2 * i), q = (uint16_t)(p + 2);
        const uint16_t ix[9] = {first, p, q, p, (uint16_t)(p + 1), q, q, (uint16_t)(p + 1), (uint16_t)(q + 1)};
        h.i.insert(h.i.end(), ix, ix + 9);
    }
    for (int j = 0; j < 4; j++) {       /* threads, that come after */
        const float x = wide * (-0.72f + 0.48f * (float)j), l = 1.1f + 0.5f * std::sin((float)j * 2 + f.beat * 9);
        const uint16_t b = (uint16_t)h.v.size();
        for (int i = 0; i <= 5; i++) {
            const float q = (float)i / 5, w = 0.030f * (1.1f - q), by = 0.10f * q * std::sin((float)std::fmod(now * 1.1 * (double)f.quick - 3.2 * q + j + 6 * (double)f.beat, 2.0 * kPi)) + x * (1 - 0.3f * q);
            const uint32_t col = inked(f.line, 0.55f * clear * (1 - q));
            at(by - w, -l * q * (1 - 0.18f * pull), 0), at(by, -l * q * (1 - 0.18f * pull), col), at(by + w, -l * q * (1 - 0.18f * pull), 0);
        }
        for (int i = 0; i < 5; i++)
            for (int m = 0; m < 2; m++) {
                const uint16_t p = (uint16_t)(b + 3 * i + m), q = (uint16_t)(p + 3);
                const uint16_t ix[6] = {p, (uint16_t)(p + 1), q, (uint16_t)(p + 1), (uint16_t)(q + 1), q};
                h.i.insert(h.i.end(), ix, ix + 6);
            }
    }
    h.glow(e, {c.x, c.y + 0.15f * f.size, c.z}, 1.15f * f.size, hall::as_light(f.line, 0.26f * clear * (0.7f + 0.6f * pull)));
}

/* --- one of the friends, for an eye ------------------------------------------------------------------------- */

void draw_one(State &s, const Sees &e, Heap &h, size_t which)
{
    const State::Whom &w = s.all[which];
    const Brood::One &o = *w.o;
    const Place &p = w.at;
    const float m = w.far * kPixel;     /* a pixel of it, in metres */
    if (e.misses(e.own(p), 3.2f * o.s() * m))
        return;
    /* its own ways: to the right as he sees it, up, and level towards him */
    const float flat = std::max(1e-3f, std::hypot(p.x, p.z));
    const Place r{-p.z / flat, 0, p.x / flat}, b{-p.x / flat, 0, -p.z / flat};
    /* From where it is looked at: farther off than this, the two eyes see no two things (a pixel of the
     * headset's between them), and one look does for both. */
    const bool same = w.far > 4.2f;
    State::Look &k = s.looks_like[same ? which : s.all.size()];
    if (!same || !k.is) {
        const auto own = [&](Place q) { return Vec{(q.x * r.x + q.z * r.z) / m, q.y / m, (q.x * b.x + q.z * b.z) / m}; };
        const float mid = same ? e.e.which ? -kApart / 2 : kApart / 2 : 0;
        Medusa::Eye &eye = Medusa::s_eye;
        eye.on = true;
        eye.from = own({e.e.at[0] + mid * e.e.row[0][0] - p.x, e.e.at[1] + mid * e.e.row[0][1] - p.y, e.e.at[2] + mid * e.e.row[0][2] - p.z});
        eye.to = jelly::unit(own({-p.x, -p.y, -p.z}));
        eye.right = {1, 0, 0};
        eye.up = jelly::cross(eye.to, eye.right);
        const float fine = e.e.each / kEach;            /* the eye's pixels to one of these */
        k.own.clear(fine), k.light.clear(fine);
        Medusa::s_closer = std::min(1.5f, fine);
        static const Brood::Ink ink;
        Coat c = Brood::coat_of(o, &ink, 1, 1);
        const float dark = 1 - s.a.house;               /* a film: they have its light on them */
        if (dark > 0.02f) {
            const uint32_t film = hall::thrown(clamp01(0.5f + p.x / 14));
            const float on = 0.34f * dark * clamp01((4 - p.z) / 9);
            c.top = blend(c.top, film, on), c.rim = blend(c.rim, film, 1.2f * on), c.line = blend(c.line, film, 0.5f * on);
            c.glow *= 1 - 0.45f * dark;
        }
        const float a = o.seen * clamp01(1.12f - 0.040f * w.far) * (1 - 0.30f * o.asleep) * (1 - 0.36f * dark) * (o.size > 190 ? 0.86f : 1.f);
        o.draw(k.own, k.light, c, a, s.a.now);
        k.up = eye.up, k.is = true;
    }
    /* and from that picture into the room, and to where the eye sees it */
    const Place mid = e.own(p), x1 = e.own({p.x + r.x * m, p.y, p.z + r.z * m}), up{b.x * k.up.z * m, k.up.y * m, b.z * k.up.z * m}, y1 = e.own({p.x + up.x, p.y + up.y, p.z + up.z});
    const Place ax{x1.x - mid.x, x1.y - mid.y, x1.z - mid.z}, ay{y1.x - mid.x, y1.y - mid.y, y1.z - mid.z};
    for (const gfx::Drawing *g : {&k.own, &k.light}) {
        const auto &v = g->dots();
        const auto &ix = g->corners();
        if (ix.empty() || v.size() > 65000)
            continue;
        if (h.v.size() + v.size() > 65000)
            h.put(nullptr);
        const size_t first = h.v.size(), from = h.i.size();
        const uint32_t mask = g == &k.light ? 0x00ffffffu : 0xffffffffu;
        h.v.resize(first + v.size()), h.i.resize(from + ix.size());
        evo_agc_vr_dot_t *to = h.v.data() + first;
        for (const gfx::Drawing::Vertex &q : v) {
            const float x = q.x - o.at.x, y = o.at.y - q.y;
            Place t{mid.x + ax.x * x + ay.x * y, mid.y + ax.y * x + ay.y * y, mid.z + ax.z * x + ay.z * y};
            t.z = std::max(std::max(0.05f, t.z), 0.1f * (std::fabs(t.x) + std::fabs(t.y)));     /* (beside the eye: far out of its picture, on that side) */
            *to++ = {e.x(t), e.y(t), q.rgba & mask, 0.5f, 0.5f};
        }
        uint16_t *ti = h.i.data() + from;
        for (const uint16_t c : ix)
            *ti++ = (uint16_t)(first + c);
    }
}

/* The first of them lives as it does over the search's button (ui/jelly.h), but in open water. It looks at
 * what is on; and when he looks at it, it knows. */
void live_first(State &s)
{
    const Around &a = s.a;
    const jelly::Room room{false, -170, 160, -95, 150};
    if (!s.first_there)
        s.first_there = true, s.first.put({-20, 30, 0}, a.now, true);
    const Vec at = s.first.at();
    const Ways &w = home_ways();
    const Place is{kHome.x + (w.r.x * at.x + w.b.x * at.z) * kUnit, kHome.y + at.y * kUnit, kHome.z + (w.r.z * at.x + w.b.z * at.z) * kUnit};
    const float d = std::max(0.1f, size(is)), sees = (is.x * s.looks.x + is.y * s.looks.y + is.z * s.looks.z) / d;
    s.first_seen = sees > 0.985f ? s.first_seen + (double)a.dt : 0;
    if (s.first_seen > 1.2 && a.now - s.first_met > 9) {
        s.first_met = a.now, s.first_seen = 0;
        s.first.flash(0.8f), s.first.beat_on();
        s.first.look_at(at_home({0, 0, 0}), a.now + 4);
    } else if (a.film && a.now - s.first_met > 14) {
        s.first_met = a.now - 5, s.first.look_at(at_home({0, 1.5f, -hall::kScreenFar}), a.now + 6);
    }
    s.first.cartridge = friends::cartridge_in() ? 1.f : -1.f;
    s.first.live(room, a.now, a.dt);
}

/* The two of them, for an eye: it has its own look at them, for they are near. */
void draw_first(State &s, const Sees &e, Heap &h)
{
    const Place o = e.own(kHome);
    if (!s.first_there || e.misses(o, 1.1f))
        return;
    const Vec from = at_home({e.e.at[0], e.e.at[1], e.e.at[2]});
    jelly::View v;
    v.eye = jelly::unit(from);
    v.right = jelly::unit(jelly::cross({0, 1, 0}, v.eye));
    v.up = jelly::cross(v.eye, v.right);
    v.size = std::max(1.f, e.e.each * 57.29578f * kUnit / kHomeFar);     /* the eye's pixels to a measure of its */
    s.first_own.clear(1);
    gfx::draw_into(&s.first_own);
    s.first.draw_large(v);
    gfx::draw_into(nullptr);
    const auto &dots = s.first_own.dots();
    const auto &ix = s.first_own.corners();
    if (ix.empty() || dots.size() > 65000)
        return;
    if (h.v.size() + dots.size() > 65000)
        h.put(nullptr);
    /* that picture hangs where they are, straight before the eye */
    const Ways &w = home_ways();
    const float k = kUnit / v.size, dim = 1 - 0.38f * (1 - s.a.house);
    const auto way = [&](Vec q) { const Place p = e.own({kHome.x + w.r.x * q.x + w.b.x * q.z, kHome.y + q.y, kHome.z + w.r.z * q.x + w.b.z * q.z}); return Place{p.x - o.x, p.y - o.y, p.z - o.z}; };
    const Place ax = way(v.right), ay = way(v.up);
    const uint32_t m = (uint32_t)(256 * dim);
    const size_t first = h.v.size(), was = h.i.size();
    h.v.resize(first + dots.size()), h.i.resize(was + ix.size());
    evo_agc_vr_dot_t *to = h.v.data() + first;
    for (const gfx::Drawing::Vertex &q : dots) {
        const float x = q.x * k, y = -q.y * k;
        Place t{o.x + ax.x * x + ay.x * y, o.y + ax.y * x + ay.y * y, o.z + ax.z * x + ay.z * y};
        t.z = std::max(std::max(0.05f, t.z), 0.1f * (std::fabs(t.x) + std::fabs(t.y)));
        const uint32_t c = ((q.rgba & 0x00ff00ffu) * m >> 8 & 0x00ff00ffu) | ((q.rgba >> 8 & 0x000000ffu) * m >> 8) << 8 | (q.rgba & 0xff000000u);
        *to++ = {e.x(t), e.y(t), c, 0.5f, 0.5f};
    }
    uint16_t *ti = h.i.data() + was;
    for (const uint16_t c : ix)
        *ti++ = (uint16_t)(first + c);
}

} // namespace

const Brood *brood() { return st().brood.get(); }
const Brood *others() { return st().others.get(); }

float looks_to() { return std::atan2(st().looks.x, -st().looks.z) * 180 / kPi; }

void feed()
{
    State &s = st();
    const float az = std::atan2(s.looks.x, -s.looks.z) * 180 / kPi * kEach, el = -std::asin(std::max(-1.f, std::min(1.f, s.looks.y))) * 180 / kPi * kEach;
    for (int i = 0; i < 6 && s.food.size() < 40; i++) {
        const float a = 2.4f * (float)i + (float)std::fmod(s.a.now, 6.0), l = 34 + 26 * (float)(i % 3);
        s.food.push_back({{az + l * std::cos(a), std::max(-420.f, std::min(140.f, el - 90)) + 0.6f * l * std::sin(a)}, -0.08f * (float)i, (float)std::fmod(s.a.now * 7.7 + i * 1.7, 100.0)});
    }
}

void enter(double now)
{
    State &s = st();
    s.met = now;
    s.first = Jelly(), s.first_there = false;
    s.brood = std::make_unique<Brood>(), s.others = std::make_unique<Brood>();
    furnish(s.sea);
    if (s.swarm.empty())
        hatch(s);
}

void leave()
{
    State &s = st();
    s.all.clear();
    s.brood.reset(), s.others.reset();
}

void looked(float x, float y, float z)
{
    const float l = std::max(1e-3f, std::sqrt(x * x + y * y + z * z));
    st().looks = {x / l, y / l, z / l};
}

void live(const Around &a)
{
    State &s = st();
    s.a = a;
    s.eye = -1;
    if (!s.brood || !s.others)
        return;
    live_first(s);
    const Round round;
    Sea &sea = s.sea;
    sea.room = {-2360, -740, 4720, 1270};
    sea.floor = 450, sea.floor_z = 0.06f;
    sea.passes = 0.10f, sea.passes_z = -0.13f;
    sea.keep = keep;
    /* a film: nobody before it; else there is only the page, and they go behind that */
    sea.quiet = a.film ? gfx::Rect{-466, -380, 932, 640} : gfx::Rect{0, 0, 0, 0};       /* (and well under it: that is where the subtitles are) */
    sea.on_show = a.film;
    sea.lamp = {1500 * drift(a.now * 0.017, 41), -240 + 90 * drift(a.now * 0.03, 42)}, sea.lamp_on = 0.5f + 0.5f * drift(a.now * 0.02, 43);
    const float az = std::atan2(s.looks.x, -s.looks.z) * 180 / kPi * kEach, el = -std::asin(std::max(-1.f, std::min(1.f, s.looks.y))) * 180 / kPi * kEach;
    sea.view = {az - 560, el - 520, 1120, 1040};
    const time_t now = std::time(nullptr);
    struct tm at{};
    localtime_r(&now, &at);
    const float h = (float)at.tm_hour + (float)at.tm_min / 60, late = h < 12 ? h + 24 : h;
    sea.late = clamp01((late - 23.5f) / 1.5f) * clamp01((30 - late) / 1.5f);
    const int season = at.tm_mon == 11 ? (at.tm_mday == 31 ? 3 : 1) : at.tm_mon == 0 && at.tm_mday == 1 ? 3 : at.tm_mon == 9 ? 2 : 0;
    sea.lured = friends::cartridge_in(), sea.lure = spot(kHome, 0.4f).at;
    friends::tick(a.dt, (int64_t)now, season, sea.lured);
    /* what he has given them sinks, as the water goes, until somebody has it */
    sea.food.clear(), sea.food_z = kFoodZ;
    for (size_t i = s.food.size(); i-- > 0;) {
        State::Crumb &c = s.food[i];
        c.age += a.dt;
        const gfx::Point by = current_at(c.at, a.now);
        c.at.x += by.x * a.dt, c.at.y += (13 + by.y + 5 * drift(a.now * 0.4, 7100 + (uint32_t)i)) * a.dt;
        if (c.at.y > 330)
            s.food.erase(s.food.begin() + (long)i);
    }
    for (const State::Crumb &c : s.food)
        sea.food.push_back(c.at);
    s.brood->set(16, 0.75f - 0.25f * sea.late - (a.film ? 0.15f : 0.f), true);
    s.brood->live(sea, a.now, a.dt);
    const auto had = [&](const Brood &b) {
        for (const int i : b.eaten())               /* (the highest first) */
            if (i < (int)s.food.size())
                s.food.erase(s.food.begin() + i), sea.food.erase(sea.food.begin() + i);
    };
    had(*s.brood);
    s.others->set(13, 0.62f - 0.25f * sea.late - (a.film ? 0.15f : 0.f)), s.others->mixed(0.30f);
    s.others->live(sea, a.now, a.dt);
    had(*s.others);

    /* where each is, the farthest first */
    s.all.clear();
    for (const Brood *b : {s.brood.get(), s.others.get()})
        for (const Brood::One &o : b->all()) {
            const float d = Medusa::metres(o.z);
            const Place p = there(o.at, d);
            const bool below = p.y < hall::kDeck - 0.05f && std::hypot(p.x, p.z - hall::kHillZ) > hall::kHill;
            const bool before = a.page && d < 3.2f && std::fabs(o.at.x) < 46 * kEach && std::fabs(o.at.y) < 30 * kEach;
            s.all.push_back({&o, p, d, below, before});
        }
    std::sort(s.all.begin(), s.all.end(), [](const State::Whom &x, const State::Whom &y) { return x.far > y.far; });
    s.looks_like.resize(s.all.size() + 1);
    for (State::Look &k : s.looks_like)
        k.is = false;

    /* whom does he look at? */
    uint32_t who = 0;
    float best = 0.990f;
    for (const State::Whom &w : s.all) {
        const float d = std::max(0.1f, w.far), c = (w.at.x * s.looks.x + w.at.y * s.looks.y + w.at.z * s.looks.z) / d;
        if (c > best)
            best = c, who = w.o->own;
    }
    if (who != s.gaze)
        s.gaze = who, s.gaze_since = a.now;
    if (who && a.now - s.gaze_since > 1.6 && a.now - s.gaze_told > 6 && !a.film)
        s.gaze_told = a.now, s.brood->look_at(who, a.now), s.others->look_at(who, a.now);
}

void draw(const Sees &e, Which which, float beyond, const uint32_t white[8])
{
    State &s = st();
    static Heap heap;
    heap.clear();
    heap.with(white);
    if (which == Swarm) {
        for (const State::Far &f : s.swarm)
            far_one(s, e, heap, f);
        heap.put(white);
        return;
    }
    if (!s.brood)
        return;
    const Round round;
    if (s.eye != e.e.which || which == Below)
        s.eye = e.e.which, s.drawn.assign(s.all.size(), 0), s.first_drawn = false;
    if (which == Around_ && beyond > 2 && !s.food.empty())      /* (it is as far off as that) */
        for (const State::Crumb &c : s.food)
            if (c.age > 0) {
                const Place p = there(c.at, Medusa::metres(kFoodZ));
                const float in = clamp01(c.age * 3), k = in * (0.8f + 0.2f * std::sin(3 * c.age + c.own));
                heap.glow(e, p, 0.075f, hall::as_light(0xffffb050u, 0.55f * k)), heap.glow(e, p, 0.020f, hall::as_light(0xfffff0c8u, 1.1f * k));
            }
    for (size_t i = 0; i < s.all.size() && i < s.drawn.size(); i++) {
        const State::Whom &w = s.all[i];
        if (s.drawn[i] || (which == Below ? !w.below : which == Before ? !w.before : w.before || w.far < beyond))
            continue;
        if (which == Around_ && !s.first_drawn && w.far < kHomeFar)
            s.first_drawn = true, draw_first(s, e, heap);
        s.drawn[i] = 1;
        draw_one(s, e, heap, i);
    }
    if (which == Around_ && !s.first_drawn && beyond < kHomeFar)
        s.first_drawn = true, draw_first(s, e, heap);
    heap.put(white);
}

} // namespace company
} // namespace ui
