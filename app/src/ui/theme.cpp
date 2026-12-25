/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: theme.h has what this is.
 */
#include "ui/theme.h"
#include "app/i18n.h"
#include "gfx/gfx_tone.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ui {

using gfx::Point;
using jelly::clamp01;
using jelly::kPi;

/* --- colours ----------------------------------------------------------------------------------- */

namespace {

struct Rgb {
    float r, g, b;
};
Rgb rgb_of(uint32_t c) { return {(float)((c >> 16) & 255) / 255, (float)((c >> 8) & 255) / 255, (float)(c & 255) / 255}; }
uint32_t packed(const Rgb &c)
{
    const auto b = [](float v) { return (uint32_t)(clamp01(v) * 255 + 0.5f); };
    return 0xff000000u | b(c.r) << 16 | b(c.g) << 8 | b(c.b);
}
Rgb mixed(const Rgb &a, const Rgb &b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
float light_of(const Rgb &c) { return 0.30f * c.r + 0.59f * c.g + 0.11f * c.b; }

constexpr uint32_t kRed = 0xffff2d3fu;

} // namespace

uint32_t blend(uint32_t a, uint32_t b, float t)
{
    t = clamp01(t);
    uint32_t o = 0;
    for (int s = 0; s < 32; s += 8)
        o |= (uint32_t)((float)((a >> s) & 255) * (1 - t) + (float)((b >> s) & 255) * t + 0.5f) << s;
    return o;
}

/* What is red in it becomes that light; what is grey stays. Green and yellow are far brighter to
 * the eye than red is, so in what is dark there is less of them. */
uint32_t hued(uint32_t c, uint32_t neon)
{
    if ((neon & 0xffffffu) == (kRed & 0xffffffu))
        return c;
    const Rgb in = rgb_of(c), n = rgb_of(neon);
    const float grey = std::min(in.r, std::min(in.g, in.b)), much = in.r - grey, dark = clamp01(1.4f - 1.6f * in.r);
    const float k = 1 + (std::pow(light_of(rgb_of(kRed)) / std::max(0.2f, light_of(n)), 0.75f) - 1) * dark;
    return (c & 0xff000000u) | (packed({grey + much * n.r * k, grey + much * n.g * k, grey + much * n.b * k}) & 0xffffffu);
}

Glowing glowing(uint32_t rgb)
{
    const Rgb n = rgb_of(rgb), white{0.93f, 0.92f, 0.90f};
    if ((rgb & 0xffffffu) == (kRed & 0xffffffu))
        return {};
    return {packed(n), packed({n.r * 0.42f, n.g * 0.42f, n.b * 0.42f}), packed(mixed(n, white, 0.28f)), packed(mixed(n, white, 0.86f))};
}

namespace theme {
namespace {

/* --- what is on -------------------------------------------------------------------------------- */

constexpr float kOnChoice = 1.1f, kByClock = 60;      /* seconds from one theme to another */

struct State {
    Choice choice;
    int trying = -1;
    int from = Glass, to = Glass;
    float t = 1, over = kOnChoice;          /* how far, and how long it takes */
    bool begun = false, asked = false;      /* asked: somebody chose just now */
    std::unique_ptr<World> place[2];        /* what `from` and `to` live in: one and the same for the day and night of one place */
    int family[2] = {-1, -1};
    World::See see;
    float night = 1;                        /* how much of the night the place has */

    gfx::Rect eye{0, 0, 0, 0}, eye_was{0, 0, 0, 0};
    double eye_since = 0;
    bool eyed = false;
    gfx::Rect quiet{0, 0, 0, 0}, hush{0, 0, 0, 0};      /* as the page before this frame said, and as it says now */
    bool pictured = false;                  /* the page's ground is a title's own picture */
    Rgb poster{1, 0.18f, 0.25f};            /* the colour of the picture he is on */
    Rgb neon{1, 0.18f, 0.25f};              /* the light as it is just now */

    Sign sign[Kinds];
    double lit_at[Kinds] = {};              /* since when the lights at the top are on */
    bool lit[Kinds] = {};
    bool server = true;

    struct Window {
        std::unique_ptr<World> place;
        World::See see;
        double seen = 0;
        float near = 0;                     /* somebody looks at this one */
        Sign sign;
        double since = 0;
    } window[Kinds];
} s;

int family_of(int kind) { return kind == Station || kind == Reef ? 1 : kind == Glass ? -1 : kind; }

std::unique_ptr<World> place_of(int kind)
{
    switch (kind) {
    case Station:
    case Reef: return make_sea();
    case Premiere: return make_premiere();
    case Arcade: return make_arcade();
    case Abyss: return make_abyss();
    default: return nullptr;
    }
}

float ease(float v, float to, float rate, float dt) { return v + (to - v) * (1 - std::exp(-rate * dt)); }
float share() { return smoothstep(s.t); }                   /* of `to` */
float part_of(int kind) { return (s.to == kind ? share() : 0) + (s.from == kind ? 1 - share() : 0); }
int prevails() { return s.t >= 0.5f ? s.to : s.from; }

uint32_t neon_now() { return packed(s.neon); }

/* The theme that is on, or the two of a change, each with its part. */
template <typename Do> void each_on(Do does)
{
    if (s.t >= 1 || s.from == s.to) {
        does(s.to, 1.f);
        return;
    }
    does(s.from, 1 - share());
    does(s.to, share());
}

gfx::Tone tone_of(int kind)
{
    gfx::Tone t;
    if (kind == Glass)
        return t;
    t.plain = false;
    const auto rgb = [](const Rgb &c) { return packed(c) & 0xffffffu; };
    const auto grey = [](float v) { return Rgb{v, v, v}; };
    const Rgb n = s.neon;
    switch (kind) {
    case Station:
        t.dark = 0x000000;
        t.light = rgb(mixed(grey(0.80f), n, 0.12f));
        t.accent = t.life = rgb(n);
        t.bad = n.r > 0.9f && n.g < 0.4f ? rgb(n) : 0xff4a3cu;
        t.warm = 0xe09a3a, t.good = 0x6fa878;
        t.picture = s.choice.dim ? rgb(mixed(grey(0.76f), n, 0.13f)) : 0xffffff;
        t.wide = s.choice.dim ? rgb(mixed(grey(0.44f), n, 0.16f)) : rgb(mixed(grey(0.72f), n, 0.10f));
        t.corner = 3;
        break;
    case Reef:
        t.dark = 0x04222d, t.light = 0xf6ffff;
        t.accent = 0xff8a74, t.life = 0xff2d3f;
        t.warm = 0xffc857, t.good = 0x3ddc97;
        t.wide = 0xe4f3f5;
        break;
    case Premiere:
        t.dark = 0x120308, t.light = 0xf8ebd2;
        t.accent = t.life = 0xe6ae45;
        t.bad = 0xff5f4a, t.warm = 0xffd27a, t.good = 0xa4cf7a;
        t.picture = 0xfff6e8, t.wide = 0xc4a090;
        t.corner = 12;
        break;
    case Arcade:
        t.dark = 0x080414, t.light = 0xe9f4ff;
        t.accent = t.life = 0xff3df0;
        t.bad = 0xff3a5c, t.warm = 0xffe14d, t.good = 0x39ff9e;
        t.wide = 0xa88ee0;
        t.corner = 3;
        break;
    case Abyss:
        t.dark = 0x000000, t.light = 0xd6eef2;
        t.accent = 0x2be0c8, t.life = 0x39c6ff;
        t.bad = 0xff5a5a, t.warm = 0xffcf6e, t.good = 0x4be3a0;
        t.picture = s.choice.dim ? 0xd0d8dc : 0xffffff, t.wide = s.choice.dim ? 0x4c565c : 0x9aa4aa;
        break;
    default: break;
    }
    return t;
}

/* An outline that shape() and stroke() take. */
struct Outline {
    Point p[64];
    int n = 0;
    void add(float x, float y)
    {
        if (n < 64)
            p[n++] = {x, y};
    }
    void grown(float) {}
};
/* A ticket: its corners are bitten off, in quarter circles. */
Outline ticket(const gfx::Rect &r, float bite)
{
    Outline o;
    const float cx[4] = {r.x, r.x + r.w, r.x + r.w, r.x}, cy[4] = {r.y, r.y, r.y + r.h, r.y + r.h};
    for (int k = 0; k < 4; k++)
        for (int i = 0; i <= 5; i++) {
            const float a = kPi / 2 * (1 - (float)k - (float)i / 5) + (float)k * kPi;   /* (seen from the corner) */
            o.add(cx[k] + bite * std::cos(a), cy[k] + bite * std::sin(a));
        }
    return o;
}
/* Corners in steps, as if it were made of square dots. */
Outline stepped(const gfx::Rect &r, float dot, int steps)
{
    Outline o;
    const float x0 = r.x, y0 = r.y, x1 = r.x + r.w, y1 = r.y + r.h;
    const float sx[4] = {x0, x1, x1, x0}, sy[4] = {y0, y0, y1, y1}, wx[4] = {1, -1, -1, 1}, wy[4] = {1, 1, -1, -1};
    for (int k = 0; k < 4; k++)
        for (int i = 0; i <= steps; i++) {
            const int a = k % 2 ? steps - i : i, b = steps - a;          /* going round: in along one side, out along the next */
            const float ax = sx[k] + wx[k] * dot * (float)a, by = sy[k] + wy[k] * dot * (float)b;
            if (i > 0) {
                const int a0 = k % 2 ? steps - i + 1 : i - 1, b0 = steps - a0;
                o.add(k % 2 ? ax : sx[k] + wx[k] * dot * (float)a0, k % 2 ? sy[k] + wy[k] * dot * (float)b0 : by);
            }
            o.add(ax, by);
        }
    return o;
}

Point middle(const gfx::Rect &r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

/* --- what the panels are made of ------------------------------------------------------------------ */

/* As the panels of that design are: dark and flat, lit up its left side and round two of
 * its corners. lift: what has the focus. */
void station_panel(const gfx::Rect &r, float a, float lift)
{
    const Glowing g = glowing(neon_now());
    constexpr float line = 2;
    if (lift > 0) {
        gfx::fill(r, alpha(g.line, 0.24f * a * lift), 3);
        gfx::fill({r.x, r.y, r.w, line}, alpha(g.line, 0.95f * a * lift));
        gfx::fill({r.x, r.y + r.h - line, r.w, line}, alpha(g.line, 0.95f * a * lift));
        gfx::fill({r.x, r.y + line, line, r.h - 2 * line}, alpha(g.line, 0.95f * a * lift));
        gfx::fill({r.x + r.w - line, r.y + line, line, r.h - 2 * line}, alpha(g.line, 0.95f * a * lift));
        return;
    }
    gfx::fill(r, alpha(hued(0xff0b0a0du, g.line), 0.93f * a), 3);
    gfx::fill_vgradient(r, alpha(g.line, 0.08f * a), alpha(g.line, 0), 3);
    const uint32_t thin = alpha(g.line, 0.30f * a);
    gfx::fill({r.x, r.y, r.w, 1.5f}, thin);
    gfx::fill({r.x, r.y + r.h - 1.5f, r.w, 1.5f}, thin);
    gfx::fill({r.x + r.w - 1.5f, r.y, 1.5f, r.h}, thin);
    gfx::fill({r.x, r.y, 3, r.h}, alpha(g.line, 0.9f * a));
    const float arm = std::min(18.f, 0.25f * std::min(r.w, r.h));
    for (const float y : {r.y - 1, r.y + r.h - line + 1})
        gfx::fill({r.x + r.w - arm + 1, y, arm, line}, alpha(g.line, a));
    gfx::fill({r.x + r.w - line + 1, r.y - 1, line, arm}, alpha(g.line, a));
    gfx::fill({r.x + r.w - line + 1, r.y + r.h - arm + 1, line, arm}, alpha(g.line, a));
}

void premiere_panel(const gfx::Rect &r, float a, float lift)
{
    const float least = std::min(r.w, r.h), bite = std::min(15.f, 0.22f * least);
    const Outline o = ticket(r, bite);
    if (lift > 0) {
        gfx::shape(o.p, o.n, middle(r), alpha(0xfff2c464u, 0.42f * a * lift), alpha(0xffb9781fu, 0.42f * a * lift));
        gfx::stroke(o.p, o.n, 2.4f, alpha(0xffffe2a0u, a * lift), alpha(0xffffe2a0u, a * lift), true);
        return;
    }
    gfx::shape(o.p, o.n, middle(r), alpha(0xff3d0f1bu, 0.93f * a), alpha(0xff1c060du, 0.95f * a));
    gfx::stroke(o.p, o.n, 1.8f, alpha(0xffd9a23cu, 0.8f * a), alpha(0xffd9a23cu, 0.8f * a), true);
    if (least > 110) {      /* a second line, a little way in */
        const Outline in = ticket({r.x + 8, r.y + 8, r.w - 16, r.h - 16}, bite);
        gfx::stroke(in.p, in.n, 1.2f, alpha(0xffd9a23cu, 0.32f * a), alpha(0xffd9a23cu, 0.32f * a), true);
    }
}

void outline_lit(const Outline &o, float top, float height, float width, uint32_t above, uint32_t below, float a)
{
    gfx::Inked q[64];
    for (int i = 0; i < o.n; i++)
        q[i] = {o.p[i].x, o.p[i].y, width, alpha(blend(above, below, (o.p[i].y - top) / std::max(1.f, height)), a)};
    gfx::line(q, o.n, true);
}

void arcade_panel(const gfx::Rect &r, float a, float lift)
{
    const float least = std::min(r.w, r.h), dot = least < 50 ? 4 : 6;
    const Outline o = stepped(r, dot, least < 50 ? 1 : 2);
    if (lift > 0) {
        gfx::shape(o.p, o.n, middle(r), alpha(0xffff3df0u, 0.50f * a * lift), alpha(0xff7a24ffu, 0.50f * a * lift));
        outline_lit(o, r.y, r.h, 3, 0xffffffffu, 0xff6df6ffu, a * lift);
        return;
    }
    gfx::shape(o.p, o.n, middle(r), alpha(0xff150a33u, 0.90f * a), alpha(0xff0a0519u, 0.93f * a));
    outline_lit(o, r.y, r.h, 2.2f, 0xff35e8ffu, 0xffff3df0u, 0.85f * a);
}

void abyss_panel(const gfx::Rect &r, float radius, float a, float lift)
{
    const float rad = std::min(radius, std::min(r.w, r.h) / 2);
    if (lift > 0) {
        gfx::fill(r, alpha(0xff2be0c8u, 0.20f * a * lift), rad);
        gfx::fill_vgradient(r, alpha(0xffbffff2u, 0.20f * a * lift), alpha(0xff2be0c8u, 0), rad);
        gfx::rim(r, rad, 0.8f * a * lift);
        return;
    }
    gfx::fill(r, alpha(0xff010507u, 0.88f * a), rad);
    gfx::fill_vgradient(r, alpha(0xff2be0c8u, 0.07f * a), alpha(0xff2be0c8u, 0), rad);
    gfx::rim(r, rad, 0.30f * a);
}

bool draw_panel(int kind, const gfx::Rect &r, float radius, float a, float lift)
{
    /* a disc is still one */
    const bool round = std::max(r.w, r.h) < 1.25f * std::min(r.w, r.h) && radius > 0.4f * r.h;
    if (kind == Glass || kind == Reef || (round && kind != Abyss))
        return false;
    gfx::push_plain();
    if (kind == Station)
        station_panel(r, a, lift);
    else if (kind == Premiere)
        premiere_panel(r, a, lift);
    else if (kind == Arcade)
        arcade_panel(r, a, lift);
    else
        abyss_panel(r, radius, a, lift);
    gfx::pop_plain();
    return true;
}

/* --- round what is chosen --------------------------------------------------------------------------- */

void brackets(const gfx::Rect &r, float out, float arm, float width, uint32_t c)
{
    const gfx::Rect o{r.x - out, r.y - out, r.w + 2 * out, r.h + 2 * out};
    for (const float x : {o.x, o.x + o.w - arm})
        for (const float y : {o.y, o.y + o.h - width})
            gfx::fill({x, y, arm, width}, c);
    for (const float x : {o.x, o.x + o.w - width})
        for (const float y : {o.y, o.y + o.h - arm})
            gfx::fill({x, y, width, arm}, c);
}

/* A cinema's frame: light bulbs round it, and a light that runs along them. */
void bulbs(const gfx::Rect &r, float out, float each, float a, double now)
{
    static gfx::Drawing d, light;
    d.clear();
    light.clear();
    const gfx::Rect o{r.x - out, r.y - out, r.w + 2 * out, r.h + 2 * out};
    const int nx = std::max(2, (int)std::lround(o.w / each)), ny = std::max(2, (int)std::lround(o.h / each)), n = 2 * (nx + ny);
    const float k = std::max(0.6f, each / 26);
    for (int i = 0; i < n; i++) {
        const float x = i < nx ? (float)i / (float)nx : i < nx + ny ? 1 : i < 2 * nx + ny ? 1 - (float)(i - nx - ny) / (float)nx : 0;
        const float y = i < nx ? 0 : i < nx + ny ? (float)(i - nx) / (float)ny : i < 2 * nx + ny ? 1 : 1 - (float)(i - 2 * nx - ny) / (float)ny;
        const Point q{o.x + o.w * x, o.y + o.h * y};
        const float run = 0.5f + 0.5f * std::cos(2 * kPi * ((float)std::fmod(now * 0.8, 1.0) - (float)i / 4)), on = 0.45f + 0.55f * run * run;
        Point ring[8];
        for (int e = 0; e < 8; e++)
            ring[e] = {q.x + 4.6f * k * std::cos(kPi * (float)e / 4), q.y + 4.6f * k * std::sin(kPi * (float)e / 4)};
        d.shape(ring, 8, q, alpha(blend(0xff8a5a18u, 0xfffff3d0u, on), a), alpha(blend(0xff5c3a10u, 0xffffc458u, on), a));
        light.glow(q, 19 * k, 19 * k, alpha(0xffffb347u, 0.50f * on * a));
    }
    d.draw();
    gfx::push_light();
    light.draw();
    gfx::pop_light();
}

void draw_chosen(int kind, const gfx::Rect &r, float radius, float lift, float a, bool before, double now)
{
    a *= lift;
    if (a <= 0.01f || kind == Glass)
        return;
    gfx::push_plain();
    const Point m = middle(r);
    if (kind == Station) {
        const Glowing g = glowing(neon_now());
        if (before) {
            gfx::push_light();
            gfx::glow(m, 1.05f * r.w, 0.82f * r.h, alpha(blend(g.line, g.pale, 0.35f), 0.30f * a));
            gfx::pop_light();
        } else {
            brackets(r, 9 - 3 * lift, 26, 3, alpha(g.line, a));
        }
    } else if (kind == Reef) {
        if (before) {
            gfx::push_light();
            gfx::glow(m, 1.1f * r.w, 0.85f * r.h, alpha(0xffbdf5ffu, 0.26f * a));
            gfx::pop_light();
        } else {
            gfx::rim(r, radius, 0.9f * a);
        }
    } else if (kind == Premiere) {
        if (before) {
            gfx::fill({r.x - 17, r.y - 17, r.w + 34, r.h + 34}, alpha(0xff2a0a12u, a), 10);
            const Outline o = ticket({r.x - 17, r.y - 17, r.w + 34, r.h + 34}, 0.5f);
            gfx::stroke(o.p, o.n, 1.8f, alpha(0xffd9a23cu, a), alpha(0xffd9a23cu, a), true);
        } else {
            bulbs(r, 9, 26, a, now);
        }
    } else if (kind == Arcade) {
        if (!before) {
            const float go = 0.5f + 0.5f * (float)std::sin(now * 5);
            outline_lit(stepped({r.x - 6, r.y - 6, r.w + 12, r.h + 12}, 6, 2), r.y, r.h, 3, 0xff35e8ffu, 0xffff3df0u, 0.9f * a);
            brackets(r, 12 + 5 * go, 30, 6, alpha(0xffffe14du, a));
        } else {
            gfx::push_light();
            gfx::glow(m, 1.05f * r.w, 0.80f * r.h, alpha(0xffb03dffu, 0.34f * a));
            gfx::pop_light();
        }
    } else if (kind == Abyss) {
        if (before) {
            gfx::push_light();
            gfx::glow(m, 1.15f * r.w, 0.88f * r.h, alpha(0xff17b9d6u, 0.34f * a));
            gfx::pop_light();
        } else {
            gfx::rim(r, radius, a);
        }
    }
    gfx::pop_plain();
}

/* Six films nobody has made, for the small pages: a sky, and one thing in it. */
void mini_poster(int kind, int which, const gfx::Rect &r, float bright)
{
    static const uint32_t kSky[6][2] = {{0xff241a52u, 0xffd8637au}, {0xff0b3b5eu, 0xff39a7c0u}, {0xff3a1130u, 0xfff08a3cu}, {0xff10142eu, 0xff4357a8u}, {0xff0e2b22u, 0xff5fae7au}, {0xff3b0d12u, 0xffd2453au}};
    static const uint32_t kThing[6] = {0xffffd28au, 0xffe9fbffu, 0xffffe9a8u, 0xffd9e2ffu, 0xffe2f5c2u, 0xffffc9a0u};
    const gfx::Tone t = tone_of(kind);
    const auto seen = [&](uint32_t c) {     /* as a picture is in that theme */
        const Rgb a = rgb_of(c), p = mixed(rgb_of(t.plain ? 0xffffffu : t.picture), {1, 1, 1}, bright);
        return packed({a.r * p.r, a.g * p.g, a.b * p.b});
    };
    const float radius = kind == Station || kind == Arcade ? 3 : kind == Premiere ? 10 : 16;
    const Point m{r.x + r.w / 2, r.y + r.h * 0.42f};
    gfx::fill_vgradient(r, seen(kSky[which][0]), seen(kSky[which][1]), radius);
    const uint32_t c = seen(kThing[which]), dark = seen(blend(kSky[which][0], 0xff000000u, 0.45f));
    const auto disc = [&](Point at, float k, uint32_t col) { gfx::fill({at.x - k, at.y - k, 2 * k, 2 * k}, col, k); };
    Point q[8];
    switch (which) {
    case 0: disc(m, 0.21f * r.w, c); break;
    case 1:
        for (int i = 0; i < 3; i++)
            gfx::fill({m.x - 0.30f * r.w + 0.09f * r.w * (float)i, m.y - 0.16f * r.h + 0.12f * r.h * (float)i, 0.60f * r.w - 0.18f * r.w * (float)i, 6}, alpha(c, 0.9f - 0.2f * (float)i), 3);
        break;
    case 2:
        q[0] = {m.x, m.y - 0.20f * r.h}, q[1] = {m.x + 0.30f * r.w, m.y + 0.13f * r.h}, q[2] = {m.x - 0.30f * r.w, m.y + 0.13f * r.h};
        gfx::shape(q, 3, m, c, alpha(c, 0.75f));
        break;
    case 3:
        disc(m, 0.22f * r.w, c);
        disc({m.x + 0.11f * r.w, m.y - 0.03f * r.h}, 0.20f * r.w, seen(blend(kSky[which][0], kSky[which][1], 0.40f)));
        break;
    case 4:
        for (int i = 0; i < 4; i++)
            gfx::fill({m.x - 0.31f * r.w + 0.18f * r.w * (float)i, m.y - 0.25f * r.h + 0.05f * r.h * (float)((i * 3) % 4), 0.08f * r.w, 0.70f * r.h}, alpha(dark, 0.9f), 4);
        break;
    default:
        for (int i = 0; i < 8; i++)
            q[i] = {m.x + (i % 2 ? 0.12f : 0.30f) * r.w * std::cos(kPi * (float)i / 4), m.y + (i % 2 ? 0.12f : 0.30f) * r.w * std::sin(kPi * (float)i / 4)};
        gfx::shape(q, 8, m, c, c);
        break;
    }
    gfx::fill_vgradient({r.x, r.y + r.h * 0.70f, r.w, r.h * 0.30f}, alpha(dark, 0), alpha(dark, 0.85f), radius);
    gfx::fill({r.x + 0.14f * r.w, r.y + 0.86f * r.h, 0.50f * r.w, 9}, alpha(c, 0.9f), 4);
}

/* A theme's page, small: its name in lights, the bar, a row of posters with one chosen. */
void mini_page(int kind, float chosen_x, float a, double now, double since, Sign &sign)
{
    gfx::push_opacity(a);
    const auto pane = [&](const gfx::Rect &r, float radius, float lift) {
        if (!draw_panel(kind, r, radius, 1, lift)) {
            gfx::fill(r, lift > 0 ? 0x4cffffffu : 0x70101820u, radius);
            gfx::rim(r, radius, 0.8f);
        }
    };
    if (kind == Glass)
        draw_wordmark(kPad, 118, 72, 1);
    else {
        gfx::push_plain();
        sign.says(s.choice.sign.empty() ? "JELLY5" : s.choice.sign);
        const float h = std::min(54.f, 420.f / std::max(1.f, sign.width(1)));
        sign.draw(kPad, 121 - h, h, sign_look(kind), now, since, (float)std::fmod(now * 0.4, 1.0), 1);
        gfx::pop_plain();
    }
    pane({600, 48, 980, 92}, 46, 0);
    pane({612, 56, 190, 76}, 38, 1);
    gfx::push_plain();
    for (int i = 0; i < 5; i++)     /* (words too small to read) */
        gfx::fill({i ? 846 + 146.f * (float)(i - 1) : 664.f, 89, i ? 84.f + 22 * (float)((i * 5) % 3) : 86.f, 10}, alpha(0xffffffffu, i ? 0.42f : 0.92f), 5);
    gfx::pop_plain();
    const float w = 250, h = 375, gap = 44;
    const int on = (int)std::lround(chosen_x);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 6; i++) {
            const float lift = smoothstep(1.25f - 1.25f * std::fabs((float)i - chosen_x));
            if ((i == on) != (pass == 1))
                continue;
            const float k = 1 + 0.10f * lift;
            const gfx::Rect r{kPad + (w + gap) * (float)i - w * (k - 1) / 2, 520 - h * (k - 1) / 2, w * k, h * k};
            draw_chosen(kind, r, 18, lift, 1, true, now);
            gfx::push_plain();
            mini_poster(kind, i, r, lift);
            gfx::pop_plain();
            draw_chosen(kind, r, 18, lift, 1, false, now);
        }
    gfx::pop_opacity();
}

} // namespace

/* --- the choice ---------------------------------------------------------------------------------------- */

const char *name_of(int kind)
{
    switch (kind) {
    case Glass: return T("Glass");
    case Station: return T("Den druknede stasjonen");
    case Reef: return T("Solrevet");
    case Premiere: return T("Premiere");
    case Arcade: return T("Arkade");
    case Abyss: return T("Dypet");
    default: return "";
    }
}

const char *words_of(int kind)
{
    switch (kind) {
    case Glass: return T("Jelly5 som det alltid har vært");
    case Station: return T("Neon, kringkastingsmaster og en båt med lykt på havets bunn");
    case Reef: return T("Det samme stedet i sollys, grodd over av koraller");
    case Premiere: return T("Fløyel, gull og lyspærer rundt filmen du har valgt");
    case Arcade: return T("Neonhorisont, firkantede maneter og en rekord å slå");
    case Abyss: return T("Helt svart, og bare det som lyser");
    default: return "";
    }
}

void choose(const Choice &c)
{
    s.choice = c;
    s.asked = true;
    for (Sign &g : s.sign)
        g.says(c.sign.empty() ? "JELLY5" : c.sign);
}
const Choice &choice() { return s.choice; }

void try_on(int kind)
{
    kind = kind >= 0 && kind < Kinds ? kind : -1;
    if (kind == s.trying)
        return;
    s.trying = kind;
    s.asked = true;
}

int kind() { return prevails(); }
bool has_world() { return s.place[0] || s.place[1]; }
double now() { return s.see.now; }
void server_is(bool there) { s.server = there; }

gfx::Tone life_tone()
{
    const gfx::Tone of = tone_of(kind());
    gfx::Tone t;
    if (of.plain || (of.life & 0xffffffu) == 0xff2d3fu)
        return t;                       /* red, as it was drawn */
    t.plain = false;
    t.dark = kind() == Premiere ? 0x120308 : 0x000000, t.light = 0xf2efec;
    t.accent = t.life = t.bad = of.life;
    return t;
}
void tones_back() { gfx::set_tones(tone_of(s.from), tone_of(s.to), share()); }
float dimmed() { return s.choice.dim ? std::min(1.f, part_of(Station) + part_of(Abyss)) : 0; }

static bool s_alone = false;
void leave_alone() { s_alone = true; }
bool take_alone()
{
    const bool was = s_alone;
    s_alone = false;
    return was;
}

uint32_t neon_colour(int neon)
{
    static const uint32_t kColour[] = {kRed, 0xffff9f2eu, 0xff43f58eu, 0xff35e2ffu, 0xffa06bffu, 0xffff52bcu};
    if (neon == FromPoster)
        return packed(s.poster);
    return kColour[neon >= 0 && neon < FromPoster ? neon : Red];
}

Sign::Look sign_look(int kind)
{
    Sign::Look l;
    l.ill = !s.server;
    switch (kind) {
    case Reef: {        /* it is day: the tubes are there, pale, and nobody has switched them on */
        const Glowing g = glowing(neon_now());
        l.color = g.line, l.core = g.pale, l.off = 0xffeafcf9u;
        l.lit = 0;
        l.ill = false;
        break;
    }
    case Premiere: l = {Sign::Bulbs, 0xffffb347u, 0xfffff3d0u, 0xff4a2410u, 1, !s.server}; break;
    case Arcade: l = {Sign::Pixels, 0xffff3df0u, 0xff6df6ffu, 0xff201040u, 1, !s.server}; break;
    case Abyss: l = {Sign::Motes, 0xff2be0c8u, 0xffeafff8u, 0xff000000u, 1, !s.server}; break;
    default: {
        const Glowing g = glowing(neon_now());
        l.color = g.line, l.core = blend(g.pale, 0xffffffffu, 0.5f), l.off = hued(0xff3a1018u, g.line);
        break;
    }
    }
    return l;
}

uint32_t light_bar()
{
    if (!s.choice.light_bar)
        return 0;
    const auto dim = [](uint32_t c, float k) {
        const Rgb v = rgb_of(c);
        return packed({v.r * k, v.g * k, v.b * k}) & 0xffffffu;
    };
    switch (prevails()) {
    case Station: return dim(neon_now(), 0.22f);
    case Reef: return dim(blend(0xff19b8c8u, 0xffff9a4au, clamp01(std::fabs(s.see.day_gone - 0.45f) * 2.4f - 0.3f)), 0.6f);
    case Premiere: return dim(0xffffa62eu, 0.45f);
    case Arcade: return dim(blend(0xffff2be8u, 0xff22dcffu, 0.5f + 0.5f * (float)std::sin(s.see.now * 0.7)), 0.6f);
    case Abyss: return dim(0xff0f7f9cu, 0.25f + 0.10f * (float)std::sin(s.see.now * 0.9));
    default: return 0;
    }
}

/* --- once a frame ------------------------------------------------------------------------------------------ */

bool tick(double now, float dt, int minute, int month, int day)
{
    dt = std::max(0.f, std::min(0.1f, dt));
    const Choice &c = s.choice;
    const bool night = is_night(minute, c.from, c.to);
    int want = c.when == AlwaysDay ? c.day : c.when == AlwaysNight ? c.night : night ? c.night : c.day;
    want = s.trying >= 0 ? s.trying : want;
    want = want >= 0 && want < Kinds ? want : (int)Glass;
    if (!s.begun) {
        s.begun = true;
        s.from = s.to = want;
        s.t = 1;
    } else if (want != s.to) {
        if (s.t < 1 && want == s.from) {        /* back again: from where it is */
            std::swap(s.from, s.to);
            std::swap(s.place[0], s.place[1]);
            std::swap(s.family[0], s.family[1]);
            s.t = 1 - s.t;
        } else {
            if (s.t >= 0.5f) {
                s.from = s.to;
                if (family_of(s.from) != s.family[0])
                    s.place[0] = std::move(s.place[1]);
                s.family[0] = s.family[1];
            }
            s.to = want;
            s.t = 0;
            s.place[1] = nullptr;
            s.family[1] = -1;
        }
        s.over = s.asked ? kOnChoice : kByClock;
    }
    s.asked = false;
    bool moving = false;
    if (s.t < 1) {
        s.t = std::min(1.f, s.t + dt / s.over);
        moving = true;
    }
    /* A place for each; one for both where they are the day and the night of the same. */
    const int f0 = s.t < 1 ? family_of(s.from) : -1, f1 = family_of(s.to);
    if (s.family[1] != f1) {
        if (f1 >= 0 && f1 == s.family[0]) {
            s.place[1] = std::move(s.place[0]);
            s.family[0] = -1;
        } else {
            s.place[1] = place_of(s.to);
        }
        s.family[1] = f1;
    }
    if (f0 == f1 || f0 < 0) {
        s.place[0] = nullptr;
        s.family[0] = -1;
    } else if (s.family[0] != f0) {
        s.place[0] = place_of(s.from);
        s.family[0] = f0;
    }

    /* The light: it goes over from one colour to another. */
    const Rgb to = rgb_of(neon_colour(c.neon));
    const float k = 1 - std::exp(-2.2f * dt);
    const Rgb was = s.neon;
    s.neon = mixed(s.neon, to, k);
    if (std::fabs(s.neon.r - to.r) + std::fabs(s.neon.g - to.g) + std::fabs(s.neon.b - to.b) < 0.004f)
        s.neon = to;
    moving |= was.r != s.neon.r || was.g != s.neon.g || was.b != s.neon.b;

    for (int i = 0; i < Kinds; i++) {
        const bool on = part_of(i) > 0;
        if (on && !s.lit[i])
            s.lit_at[i] = now;
        s.lit[i] = on;
    }

    /* Where he looks. */
    if (!s.eyed)
        s.eye = {0, 0, 0, 0};
    const Point a = middle(s.eye), b = middle(s.eye_was);
    if (s.eye.w != s.eye_was.w && (s.eye.w <= 0 || s.eye_was.w <= 0))
        s.eye_since = now;
    else if (std::hypot(a.x - b.x, a.y - b.y) > 24)
        s.eye_since = now;
    s.eye_was = s.eye;
    s.eyed = false;
    s.quiet = s.hush;
    s.hush = {0, 0, 0, 0};

    World::See &see = s.see;
    see.now = now;
    see.dt = dt;
    see.eye = s.eye;
    see.eye_since = s.eye_since;
    see.quiet = s.quiet;
    if (s.pictured) {       /* a title's page or the home screen: the right half is the picture's */
        see.open[0] = {1010, 250, 760, 330};
        see.opens = 1;
    } else {                /* posters all over: the sides, and beside the page's name */
        see.open[0] = {58, 330, 4, 560}, see.open[1] = {1858, 330, 4, 560}, see.open[2] = {800, 196, 620, 10};
        see.opens = 3;
    }
    see.life = c.life;
    see.mood = c.mood;
    see.neon = neon_now();
    see.hour = (float)minute / 60;
    const int length = (c.from - c.to + 24 * 60) % (24 * 60), gone = (minute - c.to + 24 * 60) % (24 * 60);
    see.day_gone = length > 0 ? (float)gone / (float)length : 0.5f;
    if (s.trying == Reef && see.day_gone > 1)
        see.day_gone = 0.45f;               /* (tried on in the night: as it is by day) */
    see.best = c.best;
    see.season = !c.seasons ? 0 : month == 12 && day >= 31 ? 3 : month == 1 && day == 1 ? 3 : month == 12 ? 1 : month == 10 && day >= 20 ? 2 : 0;
    const float n = part_of(Station) + part_of(Reef);
    s.night = n > 0 ? part_of(Station) / n : 1;
    see.night = s.night;
    for (const auto &p : s.place)
        if (p)
            p->live(see);
    gfx::set_tones(tone_of(s.from), tone_of(s.to), share());
    return moving || has_world();
}

/* --- the pages say ------------------------------------------------------------------------------------------ */

/* What of `from` and of `to` there is to see. */
template <typename Draw> static void both(Draw draw)
{
    if (gfx::vr_scene() || !has_world())
        return;
    gfx::push_plain();
    if (s.place[0])
        draw(*s.place[0], s.to == Glass || !s.place[1] ? 1 - share() : 1.f);
    if (s.place[1])
        draw(*s.place[1], s.place[0] || (s.from == Glass && s.t < 1) ? share() : 1.f);
    gfx::pop_plain();
}

void page(float calm)
{
    s.see.calm = calm;
    s.pictured = s.see.pictured = false;
    both([&](World &w, float much) {
        w.back(s.see, much);
        w.near(s.see, much);
    });
}

void quiet(const gfx::Rect &r) { s.hush = r; }

void veil(const gfx::Rect &r, float much, float soft)
{
    const float part = gfx::vr_scene() ? 0.f : 1 - part_of(Glass);
    if (part * much <= 0.01f)
        return;
    const float x[6] = {r.x - soft, r.x - soft / 2, r.x, r.x + r.w, r.x + r.w + soft / 2, r.x + r.w + soft}, y[6] = {r.y - soft, r.y - soft / 2, r.y, r.y + r.h, r.y + r.h + soft / 2, r.y + r.h + soft};
    static const float in[6] = {0, 0.5f, 1, 1, 0.5f, 0};
    gfx::Tinted p[36];
    uint16_t t[150];
    int n = 0;
    for (int j = 0; j < 6; j++)
        for (int i = 0; i < 6; i++)
            p[6 * j + i] = {x[i], y[j], alpha(kBg, part * much * in[i] * in[j])};
    for (int j = 0; j < 5; j++)
        for (int i = 0; i < 5; i++)
            for (const int k : {0, 1, 7, 0, 7, 6})
                t[n++] = (uint16_t)(6 * j + i + k);
    gfx::surface(p, 36, t, n);
}

void over_picture(float strength)
{
    s.pictured = s.see.pictured = true;
    both([&](World &w, float much) { w.near(s.see, much * strength); });
}

void eye_on(const gfx::Rect &r)
{
    s.eye = r;
    s.eyed = true;
}

void eye_colour(uint32_t rgb)
{
    /* as a light: as strong a colour as there is in it */
    Rgb c = rgb_of(rgb);
    const float hi = std::max(c.r, std::max(c.g, c.b)), lo = std::min(c.r, std::min(c.g, c.b));
    if (hi - lo < 0.04f)
        return;
    const auto up = [&](float v) { return 0.20f + 0.80f * (v - lo) / (hi - lo); };
    s.poster = {up(c.r), up(c.g), up(c.b)};
}

void over_all()
{
    both([&](World &w, float much) { w.glass(s.see, much); });
    if (!s.choice.tube || prevails() == Glass)
        return;
    /* An old television: its lines, and its corners in the dark. */
    static gfx::Drawing d;
    if (d.empty() || !d.good()) {
        d.clear();
        for (float y = 0; y < gfx::H; y += 3) {
            const gfx::Tinted p[4] = {{0, y, 0x24000000u}, {gfx::W, y, 0x24000000u}, {gfx::W, y + 1.4f, 0x24000000u}, {0, y + 1.4f, 0x24000000u}};
            static const uint16_t t[6] = {0, 1, 2, 0, 2, 3};
            d.surface(p, 4, t, 6);
        }
        constexpr int n = 24;
        gfx::Tinted p[4 * (n + 1)];
        uint16_t t[18 * n];
        int m = 0;
        for (int i = 0; i <= n; i++) {
            const float w = 2 * kPi * (float)i / n, cx = std::cos(w), cy = std::sin(w);
            const float sq = 1 / std::max(std::fabs(cx), std::fabs(cy));
            const float ring[4] = {0.80f, 0.98f, 1.12f, sq};
            for (int j = 0; j < 4; j++) {
                const float f = j < 3 ? std::min(ring[j], sq) : sq;
                p[4 * i + j] = {gfx::W / 2 * (1 + f * cx), gfx::H / 2 * (1 + f * cy), alpha(0xff000000u, j == 0 ? 0 : j == 1 ? 0.12f : j == 2 ? 0.34f : 0.62f)};
            }
            if (i < n)
                for (int j = 0; j < 3; j++)
                    for (const int e : {4 * i + j, 4 * i + j + 1, 4 * i + j + 4, 4 * i + j + 1, 4 * i + j + 5, 4 * i + j + 4})
                        t[m++] = (uint16_t)e;
        }
        d.surface(p, 4 * (n + 1), t, m);
    }
    gfx::push_plain();
    const float flick = 0.92f + 0.08f * jelly::drift(s.see.now * 3, 8100);
    d.draw(0, 0, flick);
    /* a soft band of light goes down it, as they do on a camera */
    const float y = (float)std::fmod(s.see.now * 90, gfx::H + 500.0) - 250;
    gfx::push_light();
    gfx::fill_vgradient({0, y, gfx::W, 120}, 0x00ffffffu, 0x0affffffu);
    gfx::fill_vgradient({0, y + 120, gfx::W, 120}, 0x0affffffu, 0x00ffffffu);
    gfx::pop_light();
    gfx::pop_plain();
}

/* --- the shared pieces --------------------------------------------------------------------------------------- */

float panel(const gfx::Rect &r, float radius, float a, bool shadow, float lift)
{
    if (gfx::vr_scene() || (s.from == Glass && s.to == Glass))
        return 1;
    (void)shadow;
    float glass = 0;
    each_on([&](int i, float part) { glass += draw_panel(i, r, radius, a * part, lift) ? 0 : part; });
    return glass;
}

void chosen(const gfx::Rect &r, float radius, float lift, float a, bool before)
{
    if (gfx::vr_scene())
        return;
    each_on([&](int i, float part) { draw_chosen(i, r, radius, lift, a * part, before, s.see.now); });
}

float brand(float x, float baseline, float size, float a, float *rest)
{
    *rest = gfx::vr_scene() ? 1.f : part_of(Glass);
    if (*rest >= 1)
        return 0;
    gfx::push_plain();
    const float high = 0.75f * size;
    float wide = 0;
    each_on([&](int i, float part) {
        if (i == Glass)
            return;
        Sign &g = s.sign[i];
        if (g.text().empty())
            g.says(s.choice.sign.empty() ? "JELLY5" : s.choice.sign);
        const float h = std::min(high, 11.6f * size / std::max(1.f, g.width(1)));       /* (as wide as there is room for in the bar) */
        g.draw(x, baseline - high / 2 - h / 2, h, sign_look(i), s.see.now, s.see.now - s.lit_at[i], (float)std::fmod(s.see.now * 0.4, 1.0), a * part);
        wide = std::max(wide, g.width(h));
    });
    gfx::pop_plain();
    return wide;
}

float brand_wide(float size)
{
    float wide = 0;
    each_on([&](int i, float) {
        if (i == Glass)
            return;
        Sign &g = s.sign[i];
        if (g.text().empty())
            g.says(s.choice.sign.empty() ? "JELLY5" : s.choice.sign);
        wide = g.width(std::min(0.75f * size, 11.6f * size / std::max(1.f, g.width(1))));
    });
    return wide;
}

void drop(const gfx::Rect &r, float moving, float a)
{
    const float part = gfx::vr_scene() ? 0.f : part_of(Station);
    if (part * a <= 0.01f || r.w < 1.5f * r.h)
        return;
    const uint32_t c = packed(s.neon), core = blend(c, 0xffffffffu, 0.72f);
    const float high = std::min(44.f, 0.44f * r.h) * (1 + 0.35f * moving), x = r.x + std::min(12.f, 0.18f * r.h), y = r.y + r.h / 2;
    const float light = part * a * (0.80f + 0.12f * (float)std::sin(std::fmod(s.see.now * 1.7, 2 * (double)kPi)) + 0.2f * moving);
    gfx::push_plain();
    gfx::glow({x, y}, 30, high * 0.95f, alpha(c, 0.55f * light));
    gfx::fill({x - 1.6f, y - high / 2, 3.2f, high}, alpha(core, light), 1.6f);
    gfx::pop_plain();
}

void standby(gfx::Point at, float a)
{
    const float part = gfx::vr_scene() ? 0.f : 1 - part_of(Glass);
    if (part * a <= 0.01f)
        return;
    const double t = s.see.now;
    /* it breathes as something asleep does; without a server it does not sleep */
    const float breath = s.server ? 0.5f - 0.5f * (float)std::cos(std::fmod(t, 5.2) / 5.2 * 2 * (double)kPi) : std::fmod(t, 1.4) < 0.75 ? 1.f : 0.25f;
    const uint32_t c = s.server ? sign_look(kind()).color : 0xffffb13du;
    const float light = part * a * (0.35f + 0.65f * breath);
    gfx::push_plain();
    gfx::glow(at, 17, 17, alpha(c, 0.62f * light));
    gfx::fill({at.x - 3.4f, at.y - 3.4f, 6.8f, 6.8f}, alpha(blend(c, 0xffffffffu, 0.45f), light), 3.4f);
    gfx::pop_plain();
}

/* --- for the settings ------------------------------------------------------------------------------------------- */

void window(int kind, const gfx::Rect &r, float radius, bool looked_at, float a)
{
    if (kind < 0 || kind >= Kinds || a <= 0.01f)
        return;
    State::Window &w = s.window[kind];
    const double now = s.see.now;
    if (!w.place && kind != Glass)
        w.place = place_of(kind);
    if (now - w.seen > 1 || w.since <= 0)
        w.since = now;
    w.seen = now;
    w.see = s.see;
    w.see.window = true;
    w.see.quiet = {0, 0, 0, 0};
    w.see.open[0] = {200, 230, 1500, 160};
    w.see.opens = 1;
    w.see.calm = 0;
    w.see.night = kind == Station ? 1.f : 0.f;
    if (kind == Reef && (w.see.day_gone < 0 || w.see.day_gone > 1))
        w.see.day_gone = 0.45f;             /* (looked at in the night: as it is by day) */
    w.near = ease(w.near, looked_at ? 1.f : 0.f, 6, s.see.dt);
    /* somebody in there goes along the posters */
    const double at = (now - w.since) / 2.6 + kind;
    const float go = smoothstep(clamp01((float)(at - std::floor(at)) * 3.2f));
    const auto stop = [](int64_t n) { const int k = (int)(n % 8); return (float)(k < 5 ? k : 8 - k); };
    const float on = stop((int64_t)at) + (stop((int64_t)at + 1) - stop((int64_t)at)) * go;
    const float k = r.w / gfx::W;
    w.see.eye = {kPad + 294 * on - 12, 500, 275, 412};
    w.see.eye_since = now - 3;
    if (w.place)
        w.place->live(w.see);
    gfx::push_scissor(r);
    gfx::push_place(r.x, r.y, k);
    gfx::push_opacity(a);
    gfx::set_tones(tone_of(kind), tone_of(kind), 1);
    gfx::push_plain();
    if (w.place) {
        w.place->back(w.see, 1);
        w.place->near(w.see, 1);
    } else if (const gfx::Texture *t = launch_backdrop()) {
        gfx::image({0, 0, gfx::W, gfx::H}, t, 1, 0, true);
    } else {
        gfx::fill({0, 0, gfx::W, gfx::H}, kBg);
    }
    gfx::pop_plain();
    mini_page(kind, on, 1, now, now - w.since, w.sign);
    gfx::set_tones(tone_of(s.from), tone_of(s.to), share());
    gfx::pop_opacity();
    gfx::pop_place();
    gfx::pop_scissor();
    (void)radius;
}

} // namespace theme
} // namespace ui
