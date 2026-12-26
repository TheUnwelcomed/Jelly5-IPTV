/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: theme.h has what this is.
 */
#include "ui/attic.h"
#include "ui/theme.h"
#include "app/i18n.h"
#include "gfx/gfx_tone.h"
#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/friends.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/sound.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>
#include <ctime>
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
    float block = 1;                        /* how large the posters are, of what they were (block()) */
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

    /* JELLY5_FRIENDS_V1 */
    std::vector<gfx::Rect> cards;           /* the page's posters, as they were drawn last */
    std::vector<Point> food;
    gfx::Point finger, finger_was;
    bool touched = false;                   /* he has a finger there, this frame */
    float finger_on = 0, finger_lay = 0;    /* how much of it is to be seen; how long it has only lain there */
    struct Ripple {
        Point at;
        float t = 1;
    } ripple[4];
    int next_ripple = 0;
    bool clear = false, laid = false;
    /* JELLY5_CINEMA_V1, JELLY5_TIDES_V1 */
    World::Title title;                     /* what he is on, or was last */
    bool titled = false;                    /* he is, this frame */
    double title_since = 0, title_seen = -100;
    std::vector<World::Title> bills;
    Weather weather;
    struct {
        int kind = -1;
        double since = 0;
        Medusa m;
        gfx::Drawing d, light;
    } notice;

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
        t.dark = 0x0d080a, t.light = 0xf8ebd2;
        t.accent = t.life = 0xf0a040;
        t.bad = 0xff5f4a, t.warm = 0xffd27a, t.good = 0xa4cf7a;
        t.picture = 0xfff6e8, t.wide = 0xc4a090;
        t.corner = 6;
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

/* Black glaze, lined in the orange of the clay; what is large has a key above and below. */
void premiere_panel(const gfx::Rect &r, float a, float lift)
{
    const float least = std::min(r.w, r.h), bite = std::min(13.f, 0.20f * least);
    const Outline o = ticket(r, bite);
    if (lift > 0) {
        gfx::shape(o.p, o.n, middle(r), alpha(0xfff59a4cu, 0.62f * a * lift), alpha(0xffc4551cu, 0.62f * a * lift));
        gfx::stroke(o.p, o.n, 2.2f, alpha(0xffffd9a0u, a * lift), alpha(0xffffd9a0u, a * lift), true);
        return;
    }
    gfx::shape(o.p, o.n, middle(r), alpha(0xff1c1113u, 0.93f * a), alpha(0xff0c0809u, 0.95f * a));
    gfx::stroke(o.p, o.n, 1.8f, alpha(0xffe8702cu, 0.85f * a), alpha(0xffe8702cu, 0.85f * a), true);
    if (least > 150 && r.w > 200) {
        static gfx::Drawing d;
        d.clear();
        const uint32_t c = alpha(0xffe8702cu, 0.62f * a);
        const float in = bite + 6;
        attic::key(d, {r.x + in, r.y + 18}, {r.x + r.w - in, r.y + 18}, 11, c);
        attic::key(d, {r.x + in, r.y + r.h - 7}, {r.x + r.w - in, r.y + r.h - 7}, 11, c);
        d.draw(0, 0, 1);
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

/* A Greek key, all the way round, that goes along by itself; and a light that goes ahead of it. */
void key_round(const gfx::Rect &r, float out, float high, float a, double now)
{
    static gfx::Drawing d, light;
    d.clear();
    light.clear();
    const gfx::Rect o{r.x - out, r.y - out, r.w + 2 * out, r.h + 2 * out};
    const Point c[4] = {{o.x, o.y}, {o.x + o.w, o.y}, {o.x + o.w, o.y + o.h}, {o.x, o.y + o.h}};
    const float run = (float)std::fmod(now * 0.55, 1.0);
    for (int i = 0; i < 4; i++) {
        attic::key(d, c[i], c[(i + 1) % 4], high, alpha(0xffffc450u, a), run);
        /* at each corner a small square, with an eye in it */
        const Point m{c[i].x + (i == 0 || i == 3 ? -high / 2 : high / 2), c[i].y + (i < 2 ? -high / 2 : high / 2)};
        const Point q[4] = {{m.x - high / 2, m.y - high / 2}, {m.x + high / 2, m.y - high / 2}, {m.x + high / 2, m.y + high / 2}, {m.x - high / 2, m.y + high / 2}};
        d.shape(q, 4, m, alpha(0xffffc450u, a), alpha(0xffe89a30u, a));
        attic::disc(d, m, 0.24f * high, alpha(0xff140c0eu, a));
    }
    const float per = 2 * (o.w + o.h);
    for (int i = 0; i < 14; i++) {
        const float at = std::fmod(((float)std::fmod(now * 0.21, 1.0) - 0.007f * (float)i + 1) * per, per), f = 1 - (float)i / 14;
        const Point p = at < o.w ? Point{o.x + at, o.y - high / 2} : at < o.w + o.h ? Point{o.x + o.w + high / 2, o.y + at - o.w} : at < 2 * o.w + o.h ? Point{o.x + 2 * o.w + o.h - at, o.y + o.h + high / 2} : Point{o.x - high / 2, o.y + per - at};
        light.glow(p, 24 * f + 4, 24 * f + 4, alpha(0xffffc864u, 0.42f * f * f * a));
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
        /* a poster stands in its frame; a wide one, close under its row's name, has it on its own edge */
        const bool wide = r.w > r.h;
        if (before && !wide) {
            gfx::fill({r.x - 20, r.y - 20, r.w + 40, r.h + 40}, alpha(0xff100a0cu, a), 4);
            const Outline o = ticket({r.x - 20, r.y - 20, r.w + 40, r.h + 40}, 0.5f);
            gfx::stroke(o.p, o.n, 1.8f, alpha(0xffe8702cu, a), alpha(0xffe8702cu, a), true);
        } else if (!before) {
            if (wide) {
                const float in = 15, x = r.x - 3, y = r.y - 3, w = r.w + 6, h = r.h + 6;
                const uint32_t dark = alpha(0xff100a0cu, a);
                gfx::fill({x, y, w, in}, dark), gfx::fill({x, y + h - in, w, in}, dark);
                gfx::fill({x, y + in, in, h - 2 * in}, dark), gfx::fill({x + w - in, y + in, in, h - 2 * in}, dark);
                const Outline o = ticket({x, y, w, h}, 0.5f);
                gfx::stroke(o.p, o.n, 1.6f, alpha(0xffe8702cu, a), alpha(0xffe8702cu, a), true);
            }
            key_round(r, wide ? -11.f : 4.f, wide ? 11.f : 12.f, a, now);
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
    const float radius = kind == Station || kind == Arcade ? 3 : kind == Premiere ? 5 : 16;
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
    const float room = kind == Glass ? 1 : s.block, w = 250 * room, h = 375 * room, gap = 294 - w;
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
    case Premiere: return T("Atlantis");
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
    case Premiere: return T("Kinoen i Atlantis: marmor, gull og rød fløyel på havets bunn");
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
    t.dark = kind() == Premiere ? 0x0d080a : 0x000000, t.light = 0xf2efec;
    t.accent = t.life = t.bad = of.life;
    return t;
}
void tones_back() { gfx::set_tones(tone_of(s.from), tone_of(s.to), share()); }
/* JELLY5_ROOM_V1 */
Block block(float w, float h, float gap, float spread, float least)
{
    const float k = gfx::vr_scene() ? 1 : std::max(least, 1 - (1 - s.block) * (1 - part_of(Glass)));
    return {w * k, h * k, gap + spread * w * (1 - k), h * (1 - k)};
}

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

/* --- what lives there ---------------------------------------------------------------------------------------- */

void cards(std::vector<gfx::Rect> &list) { s.cards.swap(list); }
void all_clear(bool is) { s.clear = is; }

void finger(gfx::Point at, bool on)
{
    if (on && !s.touched && s.finger_on < 0.02f)
        s.finger_was = at, s.finger_lay = 9;       /* (it has to move before it counts: a thumb may rest there) */
    s.touched = on;
    if (on)
        s.finger = at;
}

void feed(gfx::Point at)
{
    if (!has_world())
        return;
    s.ripple[s.next_ripple = (s.next_ripple + 1) % 4] = {at, 0};
    sound::play(sound::Bubble, at.x / gfx::W, 1 - 2 * at.y / gfx::H);
    for (int i = 0; i < 7 && s.food.size() < 28; i++) {
        const double n = s.see.now * 60 + i * 7.3;
        s.food.push_back({at.x + 46 * jelly::drift(n, 61), at.y + 34 * jelly::drift(n, 62)});
    }
}

const Brood *brood()
{
    const auto &p = s.place[1] ? s.place[1] : s.place[0];
    return p ? p->brood() : nullptr;
}

Brood *crowd() { return const_cast<Brood *>(brood()); }        /* (it is the place's own, and that is ours) */

static bool s_elsewhere = false;        /* JELLY5_HALL_V1 */

/* What the places are told of it, once a frame. */
static void lives(World::See &see, double now, float dt)
{
    static const std::vector<gfx::Rect> none;
    see.cards = s.clear ? &none : &s.cards;
    see.food = &s.food;
    see.lured = friends::cartridge_in();
    /* The finger: it is there while it moves, and for a while after. */
    const float went = s.touched ? std::hypot(s.finger.x - s.finger_was.x, s.finger.y - s.finger_was.y) : 0;
    if (went > 14) {
        if (s.finger_lay > 0.3f)
            s.ripple[s.next_ripple = (s.next_ripple + 1) % 4] = {s.finger, 0};
        s.finger_was = s.finger, s.finger_lay = 0;
    } else {
        s.finger_lay += dt;
    }
    s.finger_on = ease(s.finger_on, s.touched && s.finger_lay < 5 ? 1.f : 0.f, s.touched ? 7 : 2.5f, dt);
    see.finger = s.finger, see.finger_on = s.finger_on;
    for (State::Ripple &r : s.ripple)
        r.t = std::min(1.f, r.t + dt / 1.1f);
    /* what he has dropped in sinks, as the water goes */
    for (size_t i = s.food.size(); i-- > 0;) {
        Point &p = s.food[i];
        const Point by = current_at(p, now);
        p.x += by.x * dt, p.y += (15 + by.y + 5 * jelly::drift(now * 0.4, 7100 + (uint32_t)i)) * dt;
        if (p.y > gfx::H + 20)
            s.food.erase(s.food.begin() + (long)i);
    }
    if (!has_world())
        s.food.clear();
    else if (s.choice.life > 0 && !s_elsewhere)
        friends::tick(dt, (int64_t)std::time(nullptr), see.season, see.lured);
    if (s.notice.kind < 0 && has_world() && !s_elsewhere) {
        s.notice.kind = friends::news();
        s.notice.since = now;
        if (s.notice.kind >= 0) {
            s.notice.m = Medusa();
            s.notice.m.kind = s.notice.kind, s.notice.m.size = 62;
            s.notice.m.put({0, 0}, 0.5f, 5);
        }
    }
}

/* Light under his finger, and rings on the water; what he has dropped in; the names of those that
 * have come up to look at him; and somebody new for the book. */
static void draw_lives(float a)
{
    const double now = s.see.now;
    static gfx::Drawing d;
    d.clear();
    const uint32_t c = sign_look(kind()).core;
    if (s.finger_on > 0.02f) {
        const float breath = 1 + 0.08f * (float)std::sin(now * 3.1);
        d.glow(s.finger, 150 * breath, 150 * breath, alpha(c, 0.20f * s.finger_on * a));
        d.glow(s.finger, 34, 34, alpha(0xffffffffu, 0.42f * s.finger_on * a));
    }
    for (const State::Ripple &r : s.ripple) {
        if (r.t >= 1)
            continue;
        gfx::Inked p[40];
        for (int i = 0; i < 40; i++)
            p[i] = {r.at.x + (14 + 130 * r.t) * std::cos(2 * kPi * (float)i / 40), r.at.y + (14 + 130 * r.t) * std::sin(2 * kPi * (float)i / 40), 2.4f, alpha(c, 0.55f * (1 - r.t) * (1 - r.t) * a)};
        d.line(p, 40, true);
    }
    for (size_t i = 0; i < s.food.size(); i++) {
        const float r = 5 + 1.6f * jelly::drift(now * 2, 7200 + (uint32_t)i);
        d.glow(s.food[i], 2.6f * r, 2.6f * r, alpha(0xffffc96au, 0.40f * a));
        d.glow(s.food[i], r, r, alpha(0xfffff4d8u, 0.95f * a));
    }
    if (!d.empty()) {
        gfx::push_light();
        d.draw();
        gfx::pop_light();
    }
    if (const Brood *b = brood())
        for (const Brood::One &o : b->all()) {
            const friends::Friend *f = friends::by(o.who);
            const float near = clamp01((o.z - 1.02f) / 0.14f);
            if (!f || near <= 0.02f)
                continue;
            gfx::text(o.at.x, o.at.y + 0.62f * o.s() + 26, f->name, {gfx::SemiBold, 21}, alpha(0xffffffffu, 0.72f * near * o.seen * a), 1);
        }
    auto &n = s.notice;
    if (n.kind < 0)
        return;
    const float t = (float)(now - n.since);
    if (t > 8.5f) {
        n.kind = -1;
        return;
    }
    const float in = smoothstep(clamp01(t / 0.5f)) * smoothstep(clamp01((8.5f - t) / 0.6f));
    const ui::Kind &k = kind_of(n.kind);
    const gfx::TextStyle big{gfx::Bold, 30}, small{gfx::SemiBold, 20};
    const std::string what = std::string(T("Ny i boken")) + "  \xC2\xB7  " + friends::rarity_name(k.rarity);
    const float wide = 190 + std::max(gfx::text_width(T(k.name), big), gfx::text_width(what, small));
    const gfx::Rect r{64 - 40 * (1 - in), 912, wide, 116};
    const uint32_t light = friends::rarity_colour(k.rarity);
    gfx::push_opacity(in);
    gfx::fill(r, 0xe60a0a10u, 22);
    gfx::rim(r, 22, 0.8f);
    gfx::glow({r.x + 76, r.y + 58}, 120, 92, alpha(light, 0.42f));
    const Point heart{r.x + 78, r.y + 46};
    n.m.swim({heart.x + 5 * jelly::drift(now * 0.5, 31), heart.y + 5 * jelly::drift(now * 0.4, 32)}, 0.45f, 1.2f, 1, false, {0, 0}, now, s.see.dt);
    if (t < 0.1f)
        n.m.put(heart, 0.5f, 5);
    n.d.clear(), n.light.clear();
    n.m.draw(n.d, n.light, own_coat(n.kind, 5), 1, now);
    gfx::push_scissor(r);
    n.d.draw();
    gfx::push_light();
    n.light.draw();
    gfx::pop_light();
    gfx::pop_scissor();
    gfx::text(r.x + 154, r.y + 45, what, small, light);
    gfx::text(r.x + 154, r.y + 82, T(k.name), big, 0xfff4f4f6u);
    gfx::pop_opacity();
}

/* --- once a frame ------------------------------------------------------------------------------------------ */

bool tick(double now, float dt, int minute, int month, int day)
{
    dt = std::max(0.f, std::min(0.1f, dt));
    const Choice &c = s.choice;
    {
        static const float kBlocks[3] = {1, 0.84f, 0.70f};
        const float size = kBlocks[std::max(0, std::min(2, c.blocks))];
        s.block = s.begun ? ease(s.block, size, 7, dt) : size;
    }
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
    s.laid = false;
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
    if (s.titled) {
        s.title_seen = now;
        if (now - s.title_since > 1 && !s.title.poster.empty() && (s.bills.empty() || !(s.bills.front() == s.title))) {
            for (size_t i = s.bills.size(); i-- > 0;)
                if (s.bills[i] == s.title)
                    s.bills.erase(s.bills.begin() + (long)i);
            s.bills.insert(s.bills.begin(), s.title);
            if (s.bills.size() > 6)
                s.bills.pop_back();
        }
    }
    see.title = now - s.title_seen < 30 ? &s.title : nullptr;
    see.title_since = s.title_since, see.title_seen = s.title_seen;
    see.bills = &s.bills;
    s.titled = false;
    s.weather.live(now, has_world() ? dt : 0, friends::days_here((int64_t)std::time(nullptr)));
    see.tide = s.weather.is();
    current_is(see.tide.current);
    see.season = c.season == NoSeason ? 0 : c.season != ByDate ? c.season : month == 12 && day >= 31 ? 3 : month == 1 && day == 1 ? 3 : month == 12 ? 1 : month == 10 && day >= 20 ? 2 : 0;
    const float n = part_of(Station) + part_of(Reef);
    s.night = n > 0 ? part_of(Station) / n : 1;
    see.night = s.night;
    lives(see, now, dt);
    for (const auto &p : s.place)
        if (p && !s_elsewhere)
            p->live(see);
    if (s_elsewhere)
        gfx::set_tones(tone_of(Premiere), tone_of(Premiere), 1);
    else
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
    if (s.laid)
        return;
    s.see.calm = calm;
    s.pictured = s.see.pictured = false;
    both([&](World &w, float much) {
        w.back(s.see, much);
        w.near(s.see, much);
    });
}

void ground_first()
{
    page(0);
    s.laid = true;
}

void quiet(const gfx::Rect &r) { s.hush = r; }

void veil(const gfx::Rect &r, float much, float soft)
{
    const float part = gfx::vr_scene() ? s_elsewhere ? 1.f : 0.f : 1 - part_of(Glass);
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
    if (s.laid)
        return;
    s.pictured = s.see.pictured = true;
    both([&](World &w, float much) { w.near(s.see, much * strength); });
}

void eye_on(const gfx::Rect &r)
{
    const Point was = middle(s.eye_was), is = middle(r);
    if (std::hypot(was.x - is.x, was.y - is.y) > 24)
        sound::focus_at(is.x, is.y);        /* JELLY5_SOUND_V1 */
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

bool wants_title() { return s_elsewhere || (!gfx::vr_scene() && part_of(Premiere) > 0); }
void elsewhere(bool is) { s_elsewhere = is; }
const World::See &seen() { return s.see; }

void eye_title(const World::Title &t)
{
    s.titled = true;
    if (t == s.title && s.see.now - s.title_seen < 5) {
        s.title.words = t.words;
        return;
    }
    s.title = t;
    s.title_since = s.see.now;
}

bool on_big_screen(const World::Title &t)
{
    if (!s_elsewhere || !gfx::vr_scene())
        return false;
    if (!t.picture().empty())
        eye_title(t);
    gfx::vr_world();
    return true;
}

const Tides &tides() { return s.weather.is(); }
Weather &weather() { return s.weather; }

void over_all()
{
    both([&](World &w, float much) { w.glass(s.see, much); });
    if (has_world() && !gfx::vr_scene()) {
        gfx::push_plain();
        draw_lives(1);
        gfx::pop_plain();
    }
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

float under_chosen(float lift) { return gfx::vr_scene() ? 0 : 10 * lift * part_of(Premiere); }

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

void closer(const gfx::Rect &r, gfx::Point at, float zoom, float a)
{
    if (!has_world() || a <= 0.01f)
        return;
    gfx::push_scissor(r);
    gfx::push_place(r.x + r.w / 2 - at.x * zoom, r.y + r.h / 2 - at.y * zoom, zoom);
    gfx::push_opacity(a);
    Medusa::s_closer = zoom;
    const float calm = s.see.calm;
    s.see.calm = 0, s.see.own = 0.85f;
    both([&](World &w, float much) { w.back(s.see, much), w.near(s.see, much), w.glass(s.see, much); });
    s.see.calm = calm, s.see.own = 0;
    Medusa::s_closer = 1;
    gfx::pop_opacity();
    gfx::pop_place();
    gfx::pop_scissor();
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
    w.see.cards = nullptr, w.see.food = nullptr, w.see.finger_on = 0, w.see.lured = false;
    w.see.title = nullptr, w.see.bills = nullptr;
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
    w.see.eye = {kPad + 294 * on - 12, 500, 275 * s.block, 412 * s.block};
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
