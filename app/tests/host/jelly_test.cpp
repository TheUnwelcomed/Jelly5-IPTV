/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_USEARCH_V1: the jellyfish's life (ui/jelly.h) with nobody looking, with a viewer who
 * types and moves about, and on a console that stutters: it stays where it may be, everything
 * it draws is a number and within the renderer's limits (gfx_vector.h's meshes are made of
 * it), it does all it can do, and never the same twice. Every fourth frame is drawn.
 *
 * With an argument: a tenth of that, for the sanitizers.
 */
#define private public
#include "ui/jelly.h"
#undef private
#include "gfx/gfx_vector.h"
#include "ui/screen.h"
#include "ui/small_console.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

static int s_failed;
#define CHECK(x) \
    do { \
        if (!(x) && s_failed++ < 20) \
            std::printf("FAIL line %d: %s\n", __LINE__, #x); \
    } while (0)

/* --- the renderer: what is asked of it is looked at --------------------------------------- */

static float s_x0 = 1e9f, s_x1 = -1e9f, s_y0 = 1e9f, s_y1 = -1e9f;
static int s_opacity, s_plain, s_draws;
static bool s_over;   /* over the results, the keys, or under the button, this frame */

static void seen(float x, float y)
{
    CHECK(std::isfinite(x) && std::isfinite(y));
    s_x0 = std::min(s_x0, x), s_x1 = std::max(s_x1, x);
    s_y0 = std::min(s_y0, y), s_y1 = std::max(s_y1, y);
    s_over = s_over || x > 752 || y < 738 || y > 988;
}

static void made(const gfx::Mesh &m)
{
    CHECK(m.nv > 0 && m.nv <= (int)std::size(m.v) && m.ni > 0 && m.ni <= (int)std::size(m.i) && m.ni % 3 == 0);
    for (int i = 0; i < m.ni; i++)
        CHECK(m.i[i] < m.nv);
    for (int i = 0; i < m.nv; i++)
        CHECK(std::isfinite(m.v[i].x) && std::isfinite(m.v[i].y));
    s_draws++;
}

namespace gfx {
static Mesh s_mesh;
void fill(const Rect &r, uint32_t, float radius)
{
    seen(r.x, r.y);
    seen(r.x + r.w, r.y + r.h);
    CHECK(r.w > 0 && r.h > 0 && radius >= 0);
    s_draws++;
}
void stroke(const Point *p, int n, float width, uint32_t from, uint32_t to, bool closed, bool soft)
{
    CHECK(n >= 2 && n <= kMeshPoints && width > 0);
    for (int i = 0; i < n; i++)
        seen(p[i].x, p[i].y);
    mesh_stroke(s_mesh, p, n, closed, soft ? width / 2 : width, soft ? width / 2 : 0.55f, from, to);
    made(s_mesh);
}
void line(const Inked *p, int n, bool closed, bool soft)
{
    CHECK(n >= 2 && n <= kMeshPoints);
    for (int i = 0; i < n; i++) {
        seen(p[i].x, p[i].y);
        CHECK(std::isfinite(p[i].width) && p[i].width >= 0);
    }
    mesh_line(s_mesh, p, n, closed, soft, 0.55f);
    made(s_mesh);
}
void shape(const Point *p, int n, Point centre, uint32_t top, uint32_t bottom)
{
    CHECK(n >= 3 && n <= kMeshPoints);
    mesh_shape(s_mesh, p, n, centre, 0.55f, top, bottom);
    made(s_mesh);
}
void glow(Point centre, float rx, float ry, uint32_t color)
{
    CHECK(rx > 0 && ry > 0);
    mesh_glow(s_mesh, centre, rx, ry, color);
    made(s_mesh);
}
void surface(const Tinted *p, int n, const uint16_t *triangles, int ni)
{
    CHECK(n > 0 && n <= 2048 && ni > 0 && ni % 3 == 0);
    for (int i = 0; i < n; i++)
        seen(p[i].x, p[i].y);
    for (int i = 0; i < ni; i++)
        CHECK(triangles[i] < n);
    s_draws++;
}
void picture(const Texture *, const Placed *, int, const uint16_t *, int) {}
void push_opacity(float) { s_opacity++; }
void pop_opacity() { s_opacity--; }
void push_plain() { s_plain++; }
void pop_plain() { s_plain--; }
} // namespace gfx
namespace ui {
uint32_t alpha(uint32_t c, float a)   /* as screen.cpp's */
{
    a = std::max(0.f, std::min(1.f, a));
    return ((uint32_t)(((c >> 24) & 0xff) * a + 0.5f) << 24) | (c & 0xffffff);
}
void draw_cartridge(const jelly::View &, const jelly::Stand &, double, float, float, float, bool) {}      /* (not in a small one) */
} // namespace ui

/* --- the viewer ----------------------------------------------------------------------------- */

static uint32_t s_seed = 1;
static float any()
{
    s_seed = s_seed * 1103515245u + 12345u;
    return (float)((s_seed >> 8) & 0xffff) / 65536.f;
}

using ui::Jelly;
static const gfx::Rect kButton{120, 894, 564, 92};

struct Life {
    std::map<int, int> did;
    std::string story;
    double asleep = 0, held = 0, slowest = 0;
    int most = 0, drawn = 0, over = 0;
};

static double s_share = 1;   /* of the time asked for */

static Life live(Jelly &j, double from, double seconds, bool viewer, bool stutters)
{
    seconds *= s_share;
    Life l;
    double t = from, key = from + 3, move = from, focus_until = from;
    bool focused = false;
    gfx::Point look{300, 500};
    int last = -1, frame = 0;
    while (t < from + seconds) {
        const float dt = !stutters      ? 1 / 60.f
                         : any() < 0.02f ? 0.05f + any() * 0.6f
                         : any() < 0.02f ? (any() < 0.5f ? 0.f : 1e-6f)
                         : any() < 0.5f  ? 1 / 60.f
                                         : 1 / 120.f;
        t += dt;
        if (viewer) {
            if (t > focus_until) {
                focused = any() < 0.25f;
                focus_until = t + 1 + any() * (focused ? 8 : 40);
            }
            if (t > key) {
                j.stir();
                key = t + (any() < 0.85f ? 0.2 : 4 + any() * 300);
            }
            if (t > move) {
                look = {any() * 1920, any() * 1080};
                move = t + 0.3 + any() * 60;
            }
        }
        s_draws = 0;
        j.draw_in_button(kButton, focused, look, t, dt, ++frame % 4 ? 0.f : 1.f);
        l.most = std::max(l.most, s_draws);
        l.drawn += s_draws > 0;
        l.over += s_over;
        s_over = false;
        CHECK(s_opacity == 0 && s_plain == 0);
        CHECK(std::isfinite(j.m_at.x + j.m_at.y + j.m_at.z) && std::isfinite(j.m_box.x + j.m_box.y + j.m_box.z));
        CHECK(std::isfinite(j.m_box_turn) && std::fabs(j.m_box_lean) <= 0.5f);
        CHECK(std::fabs(ui::jelly::size(j.m_up) - 1) < 0.01f);
        CHECK(j.m_box.y >= 0);
        if (j.m_act != last) {
            last = j.m_act;
            l.did[last]++;
            l.story += (char)('a' + last);
        }
        l.asleep += j.m_asleep > 0.5f ? dt : 0;
        l.held += j.m_box_is == Jelly::Held ? dt : 0;
        if (focused)
            l.slowest = std::max(l.slowest, j.m_act == Jelly::Take ? (double)j.m_for : 0);
    }
    return l;
}

int main(int argc, char **)
{
    const bool whole = argc < 2;
    s_share = whole ? 1 : 0.1;
    /* By itself: it sleeps a good deal, wakes up now and then, and does not go far. */
    Jelly alone;
    const Life a = live(alone, 12.5, 1800, false, false);
    CHECK(!whole || (a.asleep > 60 && a.asleep < 1700 && a.story.size() > 15));
    std::printf("by itself, %.0f min: %zu things in a row, asleep %.0f %%, x %.0f..%.0f, y %.0f..%.0f\n", 30 * s_share,
                a.story.size(), a.asleep / 18 / s_share, s_x0, s_x1, s_y0, s_y1);

    /* With a viewer: everything it can do, and with the focus on its button it has the console soon. */
    s_x0 = s_y0 = 1e9f, s_x1 = s_y1 = -1e9f;
    Jelly seen_a;
    const Life b = live(seen_a, 7.25, 1800, true, false);
    for (const int act : {Jelly::Circle, Jelly::Rest, Jelly::Peek, Jelly::Poke, Jelly::Roam, Jelly::Tumble, Jelly::Dangle,
                          Jelly::Watch, Jelly::Take, Jelly::Carry, Jelly::Bring})
        CHECK(!whole || (b.did.count(act) && b.did.at(act) >= 2));
    CHECK(b.held > 0 && b.slowest < 6);
    std::printf("with a viewer, %.0f min: %zu things, console held %.0f %%, at most %.1f s to it, x %.0f..%.0f, "
                "y %.0f..%.0f, a little over what is beside it %.1f %% of the time, at most %d draws\n",
                30 * s_share, b.story.size(), b.held / 18 / s_share, b.slowest, s_x0, s_x1, s_y0, s_y1,
                100.0 * b.over / b.drawn, b.most);
    /* What is beside the button and over it is left alone, but for a tentacle now and then
     * and the rings it calls out with: the results from 750, the keys down to 746. */
    CHECK(s_x0 > 200 && s_x1 < 800 && s_y0 > 690 && s_y1 < 1040);
    CHECK(b.over < b.drawn / 20);
    CHECK(b.most < 160);

    /* On a console that stutters. */
    Jelly rough;
    live(rough, 3.125, 900, true, true);

    /* Two of them, and the same place in time: not the same life. */
    Jelly c, d;
    const Life lc = live(c, 100, 600, false, false), ld = live(d, 100.001, 600, false, false);
    CHECK(lc.story != ld.story);

    /* In the sheet. */
    s_x0 = s_y0 = 1e9f, s_x1 = s_y1 = -1e9f;
    Jelly e;
    double t = 50;
    for (int i = 0; i < (int)(60 * 600 * s_share); i++) {
        t += 1 / 60.;
        const int asks = (i / 1500) % 2;
        e.draw_alone({960, 500}, 110 + 60 * (float)asks, 290, asks, t, 1 / 60.f, i % 4 ? 0.f : 1.f);
    }
    CHECK(s_opacity == 0 && s_plain == 0);
    std::printf("in the sheet: x %.0f..%.0f, y %.0f..%.0f\n", s_x0, s_x1, s_y0, s_y1);
    CHECK(s_x0 > 170 && s_x1 < 1750 && s_y0 > 60 && s_y1 < 1010);
    if (!s_failed)
        std::puts("jelly: ok");
    return s_failed ? 1 : 0;
}
