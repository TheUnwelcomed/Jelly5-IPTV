/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_WAITING_V1: see waiting.h.
 */
#include "ui/waiting.h"
#include "jelly5_vr.h"
#include "ui/hall.h"
#include "app/i18n.h"
#include "app/livetv.h"
#include "app/spawn.h"
#include "gfx/art.h"
#include "gfx/gfx.h"
#include "gfx/gfx_vector.h"
#include "ui/anim.h"
#include "ui/attic.h"
#include "ui/cinema.h"
#include "ui/friends.h"
#include "ui/jelly_draw.h"
#include "ui/medusa.h"
#include "ui/screen.h"
#include "ui/sign.h"
#include "ui/small_console.h"
#include "ui/sound.h"
#include "ui/station.h"
#include "ui/theme.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace ui {
namespace waiting {

using gfx::Drawing;
using gfx::Inked;
using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

namespace {

constexpr float W = gfx::W, H = gfx::H;

struct State {
    What what;
    bool on = false;
    double since = 0, last = 0, came = -1;
    unsigned turn = 0;
    /* who waits along with him: those that live here */
    struct One {
        Medusa m;
        std::string name;
        uint32_t own = 1;
        bool put = false;
    } who[4];
    int many = 0;
    Station place;
    Sign sign;
    Drawing d, light, still;
    uint32_t still_for = 0;
} s;

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}
float wave(double t, double every, float at = 0) { return std::sin((float)(std::fmod(t / every, 1.0) * 2 * (double)kPi) + at); }

/* Those of his that come along, another choice each time; before he has any: one of the kind that is
 * on the search button. */
void gather()
{
    s.many = 0;
    const std::vector<friends::Friend> &all = friends::all();
    const int64_t now = (int64_t)std::time(nullptr);
    for (int i = 0; i < 4 && i < (int)std::max<size_t>(1, all.size()); i++) {
        State::One &o = s.who[i];
        o = State::One();
        if (all.empty()) {
            o.m.kind = Kind::Wire, o.m.size = 54;
        } else {
            const friends::Friend &f = all[(s.turn * 3 + (unsigned)i * (all.size() > 4 ? 2 : 1)) % all.size()];
            o.m.kind = f.kind, o.m.own = o.own = f.id, o.m.size = std::max(34.f, std::min(96.f, f.size(now))), o.name = f.name;
        }
        s.many = i + 1;
    }
}

/* One of them, on its way to there. */
void swim(int i, Point to, float z, float size, double now, float dt, float pace = 0.9f, Point from = {0, -1})
{
    State::One &o = s.who[i];
    o.m.size = size;
    if (!o.put) {
        o.m.put(from.y >= 0 ? from : to, z, o.own + 3);
        o.put = true;
    }
    o.m.swim(to, z, pace, 1.3f, false, {0, 0}, now, dt);
}
void show(int i, float strength, double now)
{
    const State::One &o = s.who[i];
    if (!o.put || strength <= 0.01f)
        return;
    s.d.clear(), s.light.clear();
    o.m.draw(s.d, s.light, own_coat(o.m.kind, o.own), strength, now);
    s.d.draw();
    gfx::push_light();
    s.light.draw();
    gfx::pop_light();
}

const gfx::Texture *picture() { return s.what.picture.empty() ? nullptr : art::get(s.what.picture, 1920, 1080); }

/* A title goes into the console, as a disc with its picture on it. */
void film_in(Point foot, float size, float t, double now, float a)
{
    if (!s.what.live && a > 0.01f)
        draw_film_in(picture(), foot, size, t, now, a);
}

/* Whose it is, and what is on there. */
void words(float y, float a, uint32_t strong, uint32_t weak, bool shadow)
{
    if (a <= 0.01f)
        return;
    const gfx::TextStyle small{gfx::SemiBold, 30, 1200}, large{gfx::Bold, 44, 1400};
    if (shadow)
        gfx::glow({W / 2, y + 10}, 620, 92, alpha(0xff000000u, 0.45f * a));
    if (!s.what.name.empty())
        gfx::text(W / 2, y, s.what.name, small, alpha(weak, a), 1);
    if (!s.what.program.empty())
        gfx::text(W / 2, y + 56, s.what.program, large, alpha(strong, a), 1);
}

/* All but that part of the screen. */
template <typename Draw> void around(const gfx::Rect &hole, Draw draw)
{
    const float x0 = std::max(0.f, hole.x), y0 = std::max(0.f, hole.y), x1 = std::min(W, hole.x + hole.w), y1 = std::min(H, hole.y + hole.h);
    if (x1 <= x0 || y1 <= y0) {
        draw();
        return;
    }
    for (const gfx::Rect &r : {gfx::Rect{0, 0, W, y0}, gfx::Rect{0, y1, W, H - y1}, gfx::Rect{0, y0, x0, y1 - y0}, gfx::Rect{x1, y0, W - x1, y1 - y0}})
        if (r.w > 0.5f && r.h > 0.5f) {
            gfx::push_scissor(r);
            draw();
            gfx::pop_scissor();
        }
}

/* --- the cinema of Atlantis: the curtain is down ------------------------------------------------------ */

/* The channel's sign on a shield that hangs there: black, with a key all round. */
void shield(Point m, float r, double now, float a)
{
    gfx::shadow({m.x - r, m.y - r, 2 * r, 2 * r}, r, 40, 0.55f * a, 14);
    gfx::fill({m.x - r, m.y - r, 2 * r, 2 * r}, alpha(0xff0d0a0du, a), r);
    Drawing &d = s.d;
    d.clear();
    const uint32_t gold = 0xffffc450u, clay = 0xffe8702cu;
    for (int k = 0; k < 3; k++) {
        static const float at[3] = {0.985f, 0.955f, 0.775f}, wide[3] = {7, 2.4f, 3};
        Inked p[80];
        for (int i = 0; i < 80; i++)
            p[i] = {m.x + r * at[k] * std::cos(2 * kPi * (float)i / 80), m.y + r * at[k] * std::sin(2 * kPi * (float)i / 80), wide[k], k == 0 ? gold : clay};
        d.line(p, 80, true);
    }
    const float turn = (float)std::fmod(now * 0.10, 2.0 * kPi);
    for (int i = 0; i < 32; i++) {
        const float a0 = turn + 2 * kPi * (float)i / 32, a1 = a0 + 2 * kPi / 32;
        attic::key(d, {m.x + 0.80f * r * std::cos(a0), m.y + 0.80f * r * std::sin(a0)}, {m.x + 0.80f * r * std::cos(a1), m.y + 0.80f * r * std::sin(a1)}, 0.135f * r, clay);
    }
    d.draw(0, 0, a);
    if (s.what.logo.empty() || !draw_logo_fit(s.what.logo, {m.x - 0.56f * r, m.y - 0.36f * r, 1.12f * r, 0.72f * r}, a)) {
        d.clear();
        attic::medusa(d, {{m.x, m.y - 0.10f * r}, 0.34f * r}, now, {});
        d.draw(0, 0, a);
    }
}

void atlantis(float t, float left, double now, float dt)
{
    const float shut = smoothstep(clamp01(t / 0.55f)), open = std::max(1 - shut, smoothstep(left)), seen = 1 - clamp01(left * 2.6f);
    if (left <= 0)
        gfx::fill({0, 0, W, H}, 0xff030206u);
    const float aside = draw_velvet(open, now, 0);
    const float burns = 0.90f + 0.08f * drift(now * 2.7, 9210) + 0.04f * drift(now * 6.3, 9211);
    gfx::push_light();
    /* one light on the sign, and those at the edge of the stage */
    gfx::glow({W / 2 + 26 * drift(now * 0.23, 9212), 440 + 14 * drift(now * 0.19, 9213)}, 760, 560, alpha(0xffffa860u, 0.30f * burns * seen * shut));
    gfx::fill_vgradient({0, 700, W, 380}, 0x00ff8a30u, alpha(0xffff8a30u, 0.26f * burns * seen * shut));
    gfx::pop_light();
    if (open < 0.94f)
        for (const bool right : {false, true}) {        /* half on this, half on that */
            gfx::push_scissor(right ? gfx::Rect{W / 2 + aside, 0, W, H} : gfx::Rect{0, 0, W / 2 - aside, H});
            shield({W / 2 + (right ? aside : -aside), 420 + 3 * wave(now, 5.3)}, 226, now, smoothstep(clamp01((t - 0.42f) / 0.35f)));
            gfx::pop_scissor();
        }
    words(772, seen * smoothstep(clamp01((t - 0.45f) / 0.45f)), 0xfffff4dcu, 0xffffd894u, true);
    film_in({W / 2, H - 62}, 2.6f, t, now, seen);
    /* the pearls of the stage, and a light that runs along them */
    s.light.clear();
    const float run = (float)std::fmod(now * 0.7, 1.0);
    for (int i = 0; i < 49; i++) {
        const float on = std::pow(0.5f + 0.5f * std::cos(2 * kPi * (run - (float)std::abs(i - 24) / 6)), 4.f);
        s.light.glow({40.f * (float)i, H - 14}, 13, 13, alpha(0xffffc870u, (0.30f + 0.70f * on) * shut * seen));
        s.light.glow({40.f * (float)i, H - 14}, 4.6f, 4.6f, alpha(0xfffffaecu, shut * seen));
    }
    gfx::push_light();
    s.light.draw();
    gfx::pop_light();
    /* and those who came for it: they look up, and are glad when it begins */
    static const float kAt[4] = {0.17f, 0.33f, 0.69f, 0.85f};
    for (int i = 0; i < s.many; i++) {
        const float glad = left > 0 ? 40 * std::fabs(wave(now, 0.9, (float)i)) : 0;
        swim(i, {W * kAt[i] + 26 * drift(now * 0.2, 9220 + (uint32_t)i), 965 + 16 * drift(now * 0.31, 9230 + (uint32_t)i) - glad}, 0.8f, 78 + 16 * noise((float)i * 3.1f), now, dt);
        show(i, smoothstep(clamp01((t - 0.1f * (float)i) / 0.6f)) * (1 - smoothstep(clamp01(left * 1.5f - 0.4f))), now);
    }
}

/* --- the drowned station, by night and by day: an old set, and somebody who turns its aerial ------------ */

constexpr gfx::Rect kGlass{640, 330, 600, 338};

void set(const Station::Look &l, float signal, double now, bool dead)
{
    const Glowing g = glowing(l.neon);
    const float day = l.reef;
    Drawing &d = s.d;
    d.clear();
    const gfx::Rect box{kGlass.x - 40, kGlass.y - 36, kGlass.w + 170, kGlass.h + 72};
    const uint32_t wood = blend(0xff150a0cu, 0xff6a4630u, day), dark = blend(0xff080405u, 0xff3a2418u, day), edge = blend(g.line, 0xffe8c8a0u, day);
    /* its legs, and the aerial, that somebody holds */
    for (const float x : {box.x + 90, box.x + box.w - 90}) {
        const Inked p[2] = {{x, box.y + box.h - 6, 16, dark}, {x + (x < 960 ? -26.f : 26.f), box.y + box.h + 74, 9, dark}};
        d.line(p, 2);
    }
    const float turn = 0.42f * drift(now * 0.42, 9301);
    const Point foot{box.x + box.w / 2 - 40, box.y + 4};
    for (const float side : {-1.f, 1.f}) {
        const float w = side * (0.52f - 0.10f * side * turn) + turn;
        const Inked p[3] = {{foot.x, foot.y, 7, dark}, {foot.x + 100 * std::sin(w), foot.y - 100 * std::cos(w), 5, edge}, {foot.x + 206 * std::sin(w), foot.y - 206 * std::cos(w), 3, edge}};
        d.line(p, 3);
        d.glow({p[2].x, p[2].y}, 9, 9, edge);
    }
    d.draw();
    gfx::shadow(box, 26, 46, 0.6f, 20);
    gfx::fill_vgradient(box, wood, dark, 26);
    gfx::fill({box.x, box.y, box.w, 2.4f}, alpha(edge, 0.8f), 1);
    d.clear();
    const Point k0{box.x + box.w - 62, box.y + 92}, k1{box.x + box.w - 62, box.y + 182};
    for (const Point &k : {k0, k1}) {
        const float w = (k.y == k0.y ? 2.4f * drift(now * 0.5, 9302) : 0.6f) + 0.4f;
        attic::disc(d, k, 30, dark), attic::disc(d, k, 24, blend(wood, edge, 0.35f));
        const Inked p[2] = {{k.x, k.y, 5, dark}, {k.x + 20 * std::sin(w), k.y - 20 * std::cos(w), 5, dark}};
        d.line(p, 2);
    }
    for (int i = 0; i < 6; i++) {
        const Inked p[2] = {{k0.x - 24, box.y + 246 + 16.f * (float)i, 4, dark}, {k0.x + 24, box.y + 246 + 16.f * (float)i, 4, dark}};
        d.line(p, 2);
    }
    d.draw();
    gfx::fill({kGlass.x - 9, kGlass.y - 9, kGlass.w + 18, kGlass.h + 18}, blend(0xff030203u, 0xff100a08u, day), 22);
    if (dead)
        return;
    /* the glass: the picture where it comes through, and snow where it does not */
    gfx::push_scissor(kGlass);
    gfx::fill(kGlass, blend(0xff10060au, 0xff10181cu, day));
    if (const gfx::Texture *p = picture()) {
        constexpr int many = 26;
        const float roll = (float)std::fmod(now * 0.13, 1.0) * (1 - signal);
        for (int i = 0; i < many; i++) {
            const float v = (float)i / many, tear = (noise(std::floor((float)std::fmod(now * 13, 4096.0)) * 1.3f + (float)i) - 0.5f) * 90 * std::pow(1 - signal, 2.f), at = v + roll - std::floor(v + roll);
            gfx::image_uv({kGlass.x + tear, kGlass.y + kGlass.h * v, kGlass.w, kGlass.h / many + 0.8f}, p, 0, std::min(at, 1 - 1.f / many), 1, std::min(at, 1 - 1.f / many) + 1.f / many, 0.25f + 0.55f * signal);
        }
    }
    static gfx::Tinted q[4 * 480];
    static uint16_t e[6 * 480];
    int n = 0, m = 0;
    const float beat = std::floor((float)std::fmod(now * 22, 8192.0));
    const uint32_t snow = blend(g.pale, 0xffffffffu, 0.4f);
    const auto flush = [&] {
        if (n)
            gfx::surface(q, n, e, m);
        n = m = 0;
    };
    constexpr int nx = 54, ny = 30;
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            const float r = noise(beat * 0.37f + (float)(i * 61 + j * 7)), a = std::pow(r, 2.2f) * (0.92f - 0.80f * signal) * (0.75f + 0.25f * std::sin((float)j * 0.6f - beat * 0.35f));
            if (a < 0.03f)
                continue;
            const float x = kGlass.x + kGlass.w * (float)i / nx, y = kGlass.y + kGlass.h * (float)j / ny, w = kGlass.w / nx + 0.4f, h = kGlass.h / ny + 0.4f;
            const uint32_t c = alpha(snow, a);
            q[n] = {x, y, c}, q[n + 1] = {x + w, y, c}, q[n + 2] = {x + w, y + h, c}, q[n + 3] = {x, y + h, c};
            for (const int k : {0, 1, 2, 0, 2, 3})
                e[m++] = (uint16_t)(n + k);
            n += 4;
            if (n == 4 * 480)
                flush();
        }
    flush();
    if (!s.what.logo.empty()) {
        const float shake = (1 - signal) * 26, on = clamp01(0.20f + 0.95f * signal + 0.25f * (noise(beat * 0.9f) - 0.5f));
        const gfx::Rect r{kGlass.x + kGlass.w / 2 - 150 + shake * (noise(beat) - 0.5f), kGlass.y + kGlass.h / 2 - 78 + 0.4f * shake * (noise(beat + 5) - 0.5f), 300, 156};
        gfx::glow({r.x + r.w / 2, r.y + r.h / 2}, 260, 150, alpha(0xff000000u, 0.55f * on));
        draw_logo_fit(s.what.logo, r, on);
    }
    /* a bar of light goes down it, and it is round at its edges */
    gfx::push_light();
    const float y = kGlass.y + (kGlass.h + 160) * (float)std::fmod(now * 0.31, 1.0) - 80;
    gfx::fill_vgradient({kGlass.x, y - 40, kGlass.w, 40}, 0x00ffffffu, 0x18ffffffu);
    gfx::fill_vgradient({kGlass.x, y, kGlass.w, 40}, 0x18ffffffu, 0x00ffffffu);
    gfx::pop_light();
    gfx::fill_vgradient({kGlass.x, kGlass.y, kGlass.w, 70}, 0x66000000u, 0x00000000u);
    gfx::fill_vgradient({kGlass.x, kGlass.y + kGlass.h - 70, kGlass.w, 70}, 0x00000000u, 0x66000000u);
    gfx::fill_hgradient({kGlass.x, kGlass.y, 60, kGlass.h}, 0x66000000u, 0x00000000u);
    gfx::fill_hgradient({kGlass.x + kGlass.w - 60, kGlass.y, 60, kGlass.h}, 0x00000000u, 0x66000000u);
    gfx::pop_scissor();
}

void station(float t, float left, double now, float dt, bool by_day)
{
    const Station::Look l = by_day ? Station::day() : Station::night(theme::neon_colour(theme::choice().neon));
    const float signal = left > 0 ? 1 : clamp01((1 - std::exp(-t / 2.6f)) * (0.72f + 0.34f * drift(now * 0.9, 9303)) - 0.10f);
    /* once there is a picture the viewer goes into the set, and it is the picture itself that is on it */
    const float in = left * left * (3 - 2 * left), k = std::exp(in * std::log(W / kGlass.w * 1.02f));
    const Point mid{kGlass.x + kGlass.w / 2, kGlass.y + kGlass.h / 2}, to{mid.x + (W / 2 - mid.x) * in, mid.y + (H / 2 - mid.y) * in};
    const gfx::Rect hole = left > 0 ? gfx::Rect{to.x - kGlass.w * k / 2, to.y - kGlass.h * k / 2, kGlass.w * k, kGlass.h * k} : gfx::Rect{0, 0, 0, 0};
    const float turn = 0.42f * drift(now * 0.42, 9301), w = 0.42f + turn;
    const Point tip{mid.x + 25 + 206 * std::sin(w), kGlass.y - 32 - 206 * std::cos(w)};
    if (s.many)
        swim(0, {tip.x + 34, tip.y + 26 + 6 * wave(now, 2.3)}, 0.55f, 70, now, dt);
    if (s.many > 1)
        swim(1, {330 + 60 * drift(now * 0.17, 9304), 640 + 50 * drift(now * 0.21, 9305)}, 0.45f, 62, now, dt);
    if (s.many > 2)
        swim(2, {1560 + 60 * drift(now * 0.15, 9306), 560 + 50 * drift(now * 0.19, 9307)}, 0.3f, 56, now, dt);
    around(hole, [&] {
        gfx::push_place(to.x - mid.x * k, to.y - mid.y * k, k);
        s.place.back(l, 1);
        s.place.front(l, 1);
        s.place.moving(l, now, 1);
        set(l, signal, now, left > 0);
        for (int i = std::min(3, s.many) - 1; i >= 0; i--)
            show(i, smoothstep(clamp01((t + 0.2f) / 0.5f)), now);
        gfx::pop_place();
    });
    if (left > 0) {
        gfx::push_light();
        gfx::fill(hole, alpha(0xffffffffu, 0.35f * (1 - clamp01(left * 3))));
        gfx::pop_light();
    }
    const float a = (1 - clamp01(left * 4)) * smoothstep(clamp01((t - 0.1f) / 0.4f));
    film_in({1420, 812}, 2.4f, t, now, a);
    words(824, a, 0xffffffffu, by_day ? 0xffe8fbffu : glowing(l.neon).pale, true);
    if (s.many && !s.who[0].name.empty() && t > 1.2f) {
        char c[160];
        std::snprintf(c, sizeof c, T("%s leter etter signalet"), s.who[0].name.c_str());
        gfx::text(W / 2, 926, c, {gfx::Medium, 24}, alpha(by_day ? 0xffd8f4f8u : 0xffb8aeb0u, a * smoothstep(clamp01((t - 1.2f) / 0.6f))), 1);
    }
}

/* --- the arcade: out of square dots -------------------------------------------------------------------- */

/* A picture as they were when there was memory for so many dots across. */
void mosaic(const gfx::Texture *t, const gfx::Rect &r, int nx, int ny, float a)
{
    static gfx::Placed p[4 * 500];
    static uint16_t e[6 * 500];
    int n = 0, m = 0;
    const float w = r.w / (float)nx, h = r.h / (float)ny, gap = 0.5f + 0.04f * w;
    const uint32_t c = alpha(0xffffffffu, a);
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            const float u = ((float)i + 0.5f) / (float)nx, v = ((float)j + 0.5f) / (float)ny, x = r.x + w * (float)i, y = r.y + h * (float)j;
            p[n] = {x + gap, y + gap, u, v, c}, p[n + 1] = {x + w - gap, y + gap, u, v, c}, p[n + 2] = {x + w - gap, y + h - gap, u, v, c}, p[n + 3] = {x + gap, y + h - gap, u, v, c};
            for (const int k : {0, 1, 2, 0, 2, 3})
                e[m++] = (uint16_t)(n + k);
            n += 4;
            if (n == 4 * 500)
                gfx::picture(t, p, n, e, m), n = m = 0;
        }
    if (n)
        gfx::picture(t, p, n, e, m);
}
/* One of them, eleven dots wide. */
void sprite(Drawing &d, Point at, float dot, int step, uint32_t line, uint32_t fill, uint32_t core)
{
    static const char *const kBell[6] = {"...#####...", ".##ooooo##.", "#oo+++ooo.#", "#o+oooooo.#", "#ooooooooo#", "###########"};
    static const char *const kRopes[2][5] = {{"#.#.#.#.#.#", "#.#.#.#.#.#", ".#.#.#.#.#.", ".#.#.#.#.#.", "#...#.#...#"}, {"#.#.#.#.#.#", ".#.#.#.#.#.", ".#.#.#.#.#.", "#.#.#.#.#.#", ".#...#...#."}};
    for (int j = 0; j < 11; j++) {
        const char *row = j < 6 ? kBell[j] : kRopes[step & 1][j - 6];
        for (int i = 0; row[i]; i++) {
            if (row[i] == '.' && !(j > 1 && j < 5))
                continue;
            const uint32_t c = row[i] == '#' ? line : row[i] == '+' ? core : fill;
            const float x = at.x + ((float)i - 5) * dot, y = at.y + ((float)j - 5) * dot, r = 0.46f * dot;
            const gfx::Tinted p[4] = {{x - r, y - r, c}, {x + r, y - r, c}, {x + r, y + r, c}, {x - r, y + r, c}};
            static const uint16_t t[6] = {0, 1, 2, 0, 2, 3};
            d.surface(p, 4, t, 6);
        }
    }
}

void arcade(float t, float left, double now)
{
    constexpr uint32_t kPink = 0xffff3df0u, kCyan = 0xff35e8ffu, kYellow = 0xffffe14du;
    constexpr int nx = 32, ny = 18;
    if (left > 0) {                         /* it falls apart into what it was made of */
        static gfx::Tinted p[4 * 500];
        static uint16_t e[6 * 500];
        int n = 0, m = 0;
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) {
                const float far = std::hypot(((float)i + 0.5f) / nx - 0.5f, (((float)j + 0.5f) / ny - 0.5f) * 0.6f), go = clamp01(left * 2.6f - 1.7f * far - 0.35f * noise((float)(i * 19 + j * 7)));
                const float r = 30.6f * (1 - smoothstep(go));
                if (r < 0.6f)
                    continue;
                const float x = 60 * ((float)i + 0.5f), y = 60 * ((float)j + 0.5f);
                const uint32_t c = go > 0 ? blend(kPink, kCyan, noise((float)(i + j * 31))) : blend(0xff0a0320u, 0xff2a0a4cu, (float)j / ny);
                p[n] = {x - r, y - r, c}, p[n + 1] = {x + r, y - r, c}, p[n + 2] = {x + r, y + r, c}, p[n + 3] = {x - r, y + r, c};
                for (const int k : {0, 1, 2, 0, 2, 3})
                    e[m++] = (uint16_t)(n + k);
                n += 4;
                if (n == 4 * 500)
                    gfx::surface(p, n, e, m), n = m = 0;
            }
        if (n)
            gfx::surface(p, n, e, m);
        return;
    }
    gfx::fill_vgradient({0, 0, W, 700}, 0xff04010cu, 0xff3a0c58u);
    gfx::fill_vgradient({0, 700, W, 380}, 0xff1c0638u, 0xff04010cu);
    Drawing &d = s.d;
    d.clear();
    for (int i = -14; i <= 14; i++) {
        const Inked p[2] = {{W / 2 + 40.f * (float)i, 700, 1.4f, alpha(kPink, 0.25f)}, {W / 2 + 260.f * (float)i, H, 2.6f, alpha(kPink, 0.70f)}};
        d.line(p, 2);
    }
    for (int i = 0; i < 9; i++) {
        const float v = ((float)i + (float)std::fmod(now * 0.7, 1.0)) / 9, y = 700 + 380 * v * v;
        const Inked p[2] = {{0, y, 1 + 2 * v, alpha(kPink, 0.15f + 0.6f * v)}, {W, y, 1 + 2 * v, alpha(kPink, 0.15f + 0.6f * v)}};
        d.line(p, 2);
    }
    gfx::push_light();
    d.draw();
    gfx::pop_light();
    /* the picture, with more dots every moment */
    const gfx::Rect r{W / 2 - 432, 150, 864, 486};
    gfx::fill({r.x - 14, r.y - 14, r.w + 28, r.h + 28}, 0xff0a0320u);
    const int step = std::min(5, (int)(t / 0.75f));
    static const int kDots[6][2] = {{8, 5}, {16, 9}, {24, 14}, {36, 20}, {48, 27}, {72, 40}};
    const gfx::Texture *p = picture();
    if (p)
        mosaic(p, r, kDots[step][0], kDots[step][1], s.what.logo.empty() ? 0.95f : 0.42f);
    if (!s.what.logo.empty())
        draw_logo_fit(s.what.logo, {r.x + r.w / 2 - 210, r.y + r.h / 2 - 105, 420, 210}, clamp01(t / 0.3f) * (std::fmod(now, 0.9) < 0.82 ? 1.f : 0.35f));
    d.clear();
    for (const float y : {r.y - 14, r.y + r.h + 8})
        for (int i = 0; i < 75; i++) {
            const float x = r.x - 14 + 12 * (float)i;
            const uint32_t c = ((i + (int)std::fmod(now * 12, 4096.0)) / 3) % 3 ? kCyan : 0xffffffffu;
            const gfx::Tinted q[4] = {{x, y, c}, {x + 8, y, c}, {x + 8, y + 6, c}, {x, y + 6, c}};
            static const uint16_t e[6] = {0, 1, 2, 0, 2, 3};
            d.surface(q, 4, e, 6);
        }
    /* dots, and somebody who eats them */
    const float run = (float)std::fmod(t / 2.4, 1.0), at = r.x - 30 + (r.w + 60) * run, y = 772;
    for (int i = 0; i < 25; i++) {
        const float x = r.x + 12 + 35 * (float)i;
        if (x < at + 14)
            continue;
        const float k = i % 8 == 7 && std::fmod(now, 0.4) < 0.2 ? 9.f : 4.f;
        const gfx::Tinted q[4] = {{x - k, y - k, kYellow}, {x + k, y - k, kYellow}, {x + k, y + k, kYellow}, {x - k, y + k, kYellow}};
        static const uint16_t e[6] = {0, 1, 2, 0, 2, 3};
        d.surface(q, 4, e, 6);
    }
    uint32_t line = kPink, fill = 0xff5b1178u, core = 0xffffb7f8u;
    if (s.many && kind_of(s.who[0].m.kind).rarity >= Kind::Uncommon) {
        const Coat c = own_coat(s.who[0].m.kind, s.who[0].own);
        line = c.line, fill = blend(c.rim, 0xff000000u, 0.35f), core = c.inner;
    }
    sprite(d, {at, y}, 6, (int)(t * 7), line, fill, core);
    d.draw();
    s.sign.says("LOADING");
    if (std::fmod(now, 1.0) < 0.72)
        s.sign.draw(W / 2 - s.sign.width(40) / 2, 838, 40, theme::sign_look(theme::Arcade), now, 100, 0.5f, 1);
    words(950, smoothstep(clamp01(t / 0.3f)), 0xffffffffu, kCyan, true);
    film_in({1560, 900}, 2.4f, t, now, 1);
}

/* --- the deep: somebody comes up with a light ----------------------------------------------------------- */

void abyss(float t, float left, double now, float dt)
{
    /* (it swims as hard as it can, until it is there) */
    const Point to{W / 2 + 90 * drift(now * 0.13, 9401) * smoothstep(clamp01(t / 3)), 560 + 16 * wave(now, 4.1)};
    const float far = s.many && s.who[0].put ? std::fabs(s.who[0].m.at.y - to.y) : 500;
    if (s.many)
        swim(0, to, 0.85f, 96, now, dt, 0.9f + 4.2f * clamp01(far / 260), {W / 2 - 60, H + 40});
    const Point lamp = s.many && s.who[0].put ? Point{s.who[0].m.at.x, s.who[0].m.at.y - 30} : to;
    if (left > 0) {                         /* the light grows until it is all of it */
        constexpr int n = 48;
        const float r = 30 + 1500 * left * left, soft = 60 + 260 * left;
        gfx::Tinted p[3 * (n + 1)];
        uint16_t e[12 * n];
        int m = 0;
        for (int i = 0; i <= n; i++) {
            const float w = 2 * kPi * (float)i / n, c = std::cos(w), k = std::sin(w);
            p[3 * i] = {lamp.x + r * c, lamp.y + r * k, 0x00000000u}, p[3 * i + 1] = {lamp.x + (r + soft) * c, lamp.y + (r + soft) * k, 0xff000000u}, p[3 * i + 2] = {lamp.x + 2600 * c, lamp.y + 2600 * k, 0xff000000u};
            if (i < n)
                for (int j = 0; j < 2; j++)
                    for (const int o : {3 * i + j, 3 * i + j + 1, 3 * i + j + 3, 3 * i + j + 1, 3 * i + j + 4, 3 * i + j + 3})
                        e[m++] = (uint16_t)o;
        }
        gfx::surface(p, 3 * (n + 1), e, m);
        s.light.clear();
        s.light.glow(lamp, r + soft, r + soft, alpha(0xff4fd8ffu, 0.24f * (1 - left)));
        gfx::push_light();
        s.light.draw();
        gfx::pop_light();
        show(0, 1 - clamp01(left * 1.8f), now);
        return;
    }
    gfx::fill({0, 0, W, H}, 0xff000000u);
    const float breath = 0.90f + 0.10f * wave(now, 2.7);
    const auto lit = [&](float x, float y, float reach) { const float l = std::hypot(x - lamp.x, (y - lamp.y) * 1.15f) / (reach * breath); return l < 1 ? (1 - l) * (1 - l) * (1 + 2 * l) : 0.f; };
    if (const gfx::Texture *p = picture()) {        /* it is all there: one only does not see it */
        constexpr int nx = 44, ny = 25;
        static gfx::Placed q[(nx + 1) * (ny + 1)];
        static uint16_t e[6 * nx * ny];
        int m = 0;
        for (int j = 0; j <= ny; j++)
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / nx, v = (float)j / ny;
                q[j * (nx + 1) + i] = {W * u, H * v, u, v, blend(0xff000000u, 0xffb8e4ffu, 0.72f * lit(W * u, H * v, 640))};
                if (i < nx && j < ny) {
                    const int o = j * (nx + 1) + i, n = nx + 1;
                    for (const int k : {o, o + 1, o + n, o + 1, o + n + 1, o + n})
                        e[m++] = (uint16_t)k;
                }
            }
        gfx::picture(p, q, (nx + 1) * (ny + 1), e, m);
    }
    s.light.clear();
    for (int i = 0; i < 150; i++) {
        const float z = 0.3f + 0.7f * noise((float)i * 4.7f), x = (float)std::fmod(noise((float)i * 1.3f) * 2000 + now * 6 * z, 2000.0) - 40 + 26 * drift(now * 0.1, 9410 + (uint32_t)i), y = 1140 * noise((float)i * 2.9f) - 30 + 22 * drift(now * 0.09, 9600 + (uint32_t)i);
        const float on = 0.05f + 0.95f * lit(x, y, 520);
        s.light.glow({x, y}, 2 + 3.4f * z, 2 + 3.4f * z, alpha(i % 4 ? 0xff8fe6ffu : 0xff9affd8u, on * (0.5f + 0.5f * drift(now * 0.7, 9800 + (uint32_t)i))));
    }
    s.light.glow(lamp, 380 * breath, 330 * breath, alpha(0xff1c86a8u, 0.26f));
    gfx::push_light();
    s.light.draw();
    gfx::pop_light();
    if (!s.what.logo.empty())
        draw_logo_fit(s.what.logo, {W / 2 - 200, 190, 400, 190}, clamp01(0.06f + 1.35f * lit(W / 2, 300, 720)));
    show(0, 1, now);
    film_in({W / 2, H - 70}, 2.6f, t, now, clamp01(0.30f + 1.2f * lit(W / 2, H - 100, 900)));
    words(862, clamp01(0.10f + 1.5f * lit(W / 2, 800, 780)), 0xffe8fbffu, 0xff8fd8e8u, false);
}

/* --- without a theme ---------------------------------------------------------------------------------- */

void glass(float t, float left, double now, float dt)
{
    const float a = 1 - smoothstep(clamp01(left * 2.4f));
    gfx::push_opacity(a);
    gfx::fill({0, 0, W, H}, 0xff080b10u);
    if (const gfx::Texture *p = picture())
        gfx::image({0, 0, W, H}, p, s.what.live ? 0.34f * art::fade(s.what.picture) : 0.92f, 0, true);
    gfx::fill_vgradient({0, 0, W, 378}, 0x4d000000u, 0x80000000u);
    gfx::fill_vgradient({0, 378, W, 378}, 0x80000000u, 0xa6000000u);
    gfx::fill_vgradient({0, 756, W, 324}, 0xa6000000u, 0xd9000000u);
    if (s.what.live) {
        const float in = smoothstep(clamp01(t / 0.45f)), k = 0.94f + 0.06f * in;
        const gfx::Rect r{W / 2 - 250 * k, 390 - 150 * k, 500 * k, 300 * k};
        gfx::push_opacity(in);
        glass_panel(r, 36, 1.f, true);
        if (s.what.logo.empty() || !draw_logo_fit(s.what.logo, {r.x + 70, r.y + 56, r.w - 140, r.h - 112}, 1))
            gfx::text(W / 2, 402, s.what.name, {gfx::Bold, 40, r.w - 60}, kText, 1);
        /* a drop of light runs round it */
        s.light.clear();
        const float per = 2 * (r.w + r.h), round = (float)std::fmod(now * 0.42, 1.0);
        for (int i = 0; i < 26; i++) {
            float at = (round - 0.0085f * (float)i) * per;
            at = std::fmod(at + 2 * per, per);
            const Point p = at < r.w ? Point{r.x + at, r.y} : at < r.w + r.h ? Point{r.x + r.w, r.y + at - r.w} : at < 2 * r.w + r.h ? Point{r.x + 2 * r.w + r.h - at, r.y + r.h} : Point{r.x, r.y + per - at};
            const float f = 1 - (float)i / 26, size = 3 + 9 * f;
            const Point in{std::max(r.x + 10, std::min(r.x + r.w - 10, p.x)), std::max(r.y + 10, std::min(r.y + r.h - 10, p.y))};      /* (it cuts the corners) */
            s.light.glow({0.7f * p.x + 0.3f * in.x, 0.7f * p.y + 0.3f * in.y}, size, size, alpha(0xffffffffu, 0.55f * f * f));
        }
        gfx::push_light();
        s.light.draw();
        gfx::pop_light();
        gfx::pop_opacity();
        words(646, in, kText, kText2, false);
    }
    film_in({W / 2, H - 96}, 3.9f, t, now, 1);
    /* and the two from the search button, who are at it already */
    if (s.what.live && s.many) {
        const float in = smoothstep(clamp01((t - 0.5f) / 0.8f));
        const jelly::View view = jelly::View::from({W / 2 + 44, H - 96}, 1.7f, 0.12f, 0);
        gfx::push_opacity(in);
        gfx::push_life();
        jelly::draw_console(view, jelly::Stand({0, 0, 0}, 1, -0.42f, 0.10f), {-60, 80, 40}, 0.5f, 0.35f + 0.55f * (0.5f + 0.5f * wave(now, 2.9)), 1.6f);
        gfx::pop_life();
        gfx::pop_opacity();
        swim(0, {W / 2 - 60 + 26 * drift(now * 0.27, 9450), H - 176 + 20 * drift(now * 0.31, 9451)}, 0.6f, 58, now, dt);
        gfx::push_plain();
        show(0, in * a, now);
        gfx::pop_plain();
    }
    gfx::pop_opacity();
}

float goes_in(int kind)
{
    switch (kind) {
    case theme::Station:
    case theme::Reef: return 0.95f;
    case theme::Premiere: return 1.25f;
    case theme::Arcade: return 0.75f;
    case theme::Abyss: return 0.90f;
    default: return 0.45f;
    }
}

} // namespace

/* ---------------------------------------------------------------------------------------------------------- */

What channel(const std::string &id, const std::string &fallback_name)
{
    What w;
    const livetv::GuideRef g = livetv::guide();
    const jf::Item *ch = g->channel(id);
    const jf::Item *p = g->on_at(id, livetv::now());
    if (!p && ch)
        p = ch->now_on();
    w.id = id;
    w.live = true;
    w.name = ch ? (ch->channel_number.empty() ? "" : ch->channel_number + "  ") + ch->name : fallback_name;
    if (ch)
        w.logo = livetv::logo_url(*ch, 400);
    if (p)
        w.program = p->name, w.picture = livetv::picture_url(*p, 1920);
    return w;
}

void begin(const What &w)
{
    const double now = art::now();
    const bool same = s.on && s.came < 0 && s.what.id == w.id && now - s.last < 30;
    s.what = w;
    if (same)
        return;
    s.on = true;
    s.since = s.last = now;
    s.came = -1;
    s.turn++;
    gather();
    /* JELLY5_SOUND_V1: it is heard to begin, and the music goes, before the player has the speakers */
    sound::ebb();
    switch (hall::on() ? (int)theme::Premiere : theme::kind()) {
    case theme::Station:
    case theme::Reef: sound::play(sound::Static, 0.42f); break;
    case theme::Premiere: sound::play(sound::Curtain); break;
    case theme::Arcade: sound::play(sound::Gather); break;
    case theme::Abyss: sound::play(sound::Light, 0.4f); break;
    default: break;
    }
}

/* JELLY5_HALL_V1: PS VR2: he sits in the cinema of Atlantis: it is that one's curtain, whatever the theme. */
static int kind_now() { return hall::on() ? (int)theme::Premiere : theme::kind(); }

void draw(bool come)
{
    if (!s.on)
        return;
    /* and while the menus' room is still there it hangs before the big screen: drawn all over the page's
     * ground, which is what that shows (the film's own room has the screen's picture under it already) */
    const bool screen = hall::on() && gfx::margin_x() > 0;
    struct On {
        const bool is;
        ~On()
        {
            if (is)
                gfx::pop_place(), gfx::vr_world();
        }
    } on_screen{screen};
    if (screen)
        gfx::push_place(-gfx::margin_x(), -gfx::margin_y(), (gfx::W + 2 * gfx::margin_x()) / gfx::W);
    const double now = art::now();
    const float dt = (float)std::max(0.0, std::min(0.1, now - s.last)), t = (float)(now - s.since);
    s.last = now;
    if (come && s.came < 0)
        s.came = now;
    const int kind = kind_now();
    const float left = s.came < 0 ? 0 : clamp01((float)(now - s.came) / goes_in(kind));
    if (left >= 1) {
        s.on = false;
        return;
    }
    if (kind == theme::Glass) {
        glass(t, left, now, dt);
        return;
    }
    gfx::push_plain();
    switch (kind) {
    case theme::Station: station(t, left, now, dt, false); break;
    case theme::Reef: station(t, left, now, dt, true); break;
    case theme::Premiere: atlantis(t, left, now, dt); break;
    case theme::Arcade: arcade(t, left, now); break;
    default: abyss(t, left, now, dt); break;
    }
    gfx::pop_plain();
}

void draw_pause(double now, float dt, float a)
{
    static Medusa m;
    static double was = 0;
    static Drawing d, light;
    const Point mid{W / 2, H / 2};
    const float w = (float)std::fmod(now * 2.5, 2.0 * kPi), r = 46;
    if (now - was > 0.5)
        m = Medusa(), m.size = 34, m.put({mid.x + r * std::cos(w), mid.y + r * std::sin(w)}, 0.5f, 5);
    was = now;
    m.swim({mid.x + r * std::cos(w + 0.9f), mid.y + r * std::sin(w + 0.9f)}, 0.5f, 5.5f, 5, false, {0, 0}, now, dt);
    d.clear(), light.clear();
    const Coat coat = theme::kind() == theme::Glass ? lit_coat(0xffffffffu, 0xff20242cu, 0xfff0f4ffu, 0xffffffffu, 0.8f) : own_coat(m.kind, 5);
    for (int i = 0; i < 10; i++) {          /* what it leaves in the water */
        const float at = w - 0.55f - 0.42f * (float)i, k = 1 - (float)i / 10;
        light.glow({mid.x + r * std::cos(at), mid.y + r * std::sin(at)}, 5 + 5 * k, 5 + 5 * k, alpha(coat.light, 0.75f * k * k));
    }
    m.draw(d, light, coat, 1, now);
    gfx::push_opacity(a);
    gfx::glow(mid, 150, 150, 0x70000000u);
    gfx::push_plain();
    d.draw();
    gfx::push_light();
    light.draw();
    gfx::pop_light();
    gfx::pop_plain();
    gfx::pop_opacity();
}

bool on() { return s.on; }
void end() { s.on = false; }

void meanwhile(const std::function<void()> &job)
{
    if (!s.on) {
        job();
        return;
    }
    struct Done {
        std::atomic<bool> is{false};
    };
    const auto done = std::make_shared<Done>();
    if (!jelly5::spawn([&job, done] {       /* (job is the caller's, who is here until it is done) */
            job();
            done->is = true;
        })) {
        job();
        return;
    }
    double last = art::now();
    while (!done->is) {
        const double now = art::now();
        hall::frame((float)std::min(0.1, now - last), false, false, 0);
        last = now;
        if (jelly5_vr_active())
            jelly5_vr_begin_frame();    /* (in the headset its slots pace them) */
        gfx::begin_frame();
        art::tick();
        draw(false);
        gfx::end_frame();
    }
}

} // namespace waiting
} // namespace ui
