/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A stand-in for the renderer (gfx/gfx.h) in host tests: what is asked of it is looked at, against
 * its limits, and counted; nothing is painted. For one source file of a test.
 */
#pragma once

#include "gfx/art.h"
#include "gfx/gfx.h"
#include "gfx/gfx_tone.h"
#include "gfx/gfx_vector.h"
#include "app/i18n.h"
#include "ui/screen.h"
#include "ui_assets.h"
#include "ui_canvas.h"
#include "ui_image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int s_failed;
#define CHECK(x) \
    do { \
        if (!(x) && s_failed++ < 20) \
            std::printf("FAIL line %d: %s\n", __LINE__, #x); \
    } while (0)

/* --- the renderer: what is asked of it is looked at --------------------------------------- */

static long s_draws, s_points, s_most;
static int s_pushed[8];
static bool fine(float x, float y) { return std::isfinite(x) && std::isfinite(y) && std::fabs(x) < 9000 && std::fabs(y) < 9000; }

namespace gfx {
static Mesh s_mesh;
static float s_size = 1;
float scale() { return s_size; }
Rect canvas() { return {0, 0, W, H}; }
static float s_margin;                  /* (in the headset the canvas is larger than the page) */
float margin_x() { return s_margin; }
float margin_y() { return s_margin * 9 / 16; }
bool vr_scene() { return false; }
bool vr_world() { return false; }
static void box(const Rect &r, float radius)
{
    CHECK(fine(r.x, r.y) && fine(r.x + r.w, r.y + r.h) && radius >= 0);
    s_draws++;
}
void fill(const Rect &r, uint32_t, float radius) { box(r, radius); }
void fill_vgradient(const Rect &r, uint32_t, uint32_t, float radius) { box(r, radius); }
void fill_hgradient(const Rect &r, uint32_t, uint32_t, float radius) { box(r, radius); }
void image(const Rect &r, const Texture *, float, float radius, bool) { box(r, radius); }
void rim(const Rect &r, float radius, float) { box(r, radius); }
void shadow(const Rect &r, float radius, float, float, float) { box(r, radius); }
/* (and what goes into a Drawing of somebody's is drawn there) */
static Drawing *s_into;
void draw_into(Drawing *d) { s_into = d; }
struct Aside {
    Drawing *const d = s_into;
    Aside() { s_into = nullptr; }
    ~Aside() { s_into = d; }
};
void stroke(const Point *p, int n, float width, uint32_t from, uint32_t to, bool closed, bool soft)
{
    if (s_into) {
        const Aside a;
        return a.d->stroke(p, n, width, from, to, closed, soft);
    }
    CHECK(n >= 2 && n <= kMeshPoints && width > 0);
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y));
    mesh_stroke(s_mesh, p, n, closed, soft ? width / 2 : width, soft ? width / 2 : 0.55f, from, to);
    s_draws++;
}
void line(const Inked *p, int n, bool closed, bool soft)
{
    if (s_into) {
        const Aside a;
        return a.d->line(p, n, closed, soft);
    }
    CHECK(n >= 2 && n <= kMeshPoints);
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y) && std::isfinite(p[i].width) && p[i].width >= 0);
    s_draws++;
}
void shape(const Point *p, int n, Point centre, uint32_t top, uint32_t bottom)
{
    if (s_into) {
        const Aside a;
        return a.d->shape(p, n, centre, top, bottom);
    }
    CHECK(n >= 3 && n <= kMeshPoints && fine(centre.x, centre.y));
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y));
    mesh_shape(s_mesh, p, n, centre, 0.55f, top, bottom);
    s_draws++;
}
void glow(Point centre, float rx, float ry, uint32_t color)
{
    if (s_into) {
        const Aside a;
        return a.d->glow(centre, rx, ry, color);
    }
    CHECK(rx > 0 && ry > 0 && fine(centre.x, centre.y));
    s_draws++;
}
void surface(const Tinted *p, int n, const uint16_t *t, int ni)
{
    if (s_into) {
        const Aside a;
        return a.d->surface(p, n, t, ni);
    }
    CHECK(n > 0 && n <= 2048 && ni > 0 && ni % 3 == 0);
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y));
    for (int i = 0; i < ni; i++)
        CHECK(t[i] < n);
    s_draws++, s_points += n;
}
void picture(const Texture *t, const Placed *p, int n, const uint16_t *tri, int ni)
{
    CHECK(t && n > 0 && n <= 2048 && ni > 0 && ni % 3 == 0);
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y) && std::isfinite(p[i].u + p[i].v));
    for (int i = 0; i < ni; i++)
        CHECK(tri[i] < n);
    s_draws++, s_points += n;
}
void push_opacity(float a) { CHECK(std::isfinite(a)); s_pushed[0]++; }
void pop_opacity() { s_pushed[0]--; }
void push_plain() { s_pushed[1]++; }
void pop_plain() { s_pushed[1]--; }
void push_life() { s_pushed[2]++; }
void pop_life() { s_pushed[2]--; }
void push_bright(float) { s_pushed[3]++; }
void pop_bright() { s_pushed[3]--; }
static std::vector<float> s_sizes;
void push_place(float, float, float k) { s_pushed[4]++, s_sizes.push_back(s_size), s_size *= k; }
void pop_place() { s_pushed[4]--, s_size = s_sizes.back(), s_sizes.pop_back(); }
void push_scissor(const Rect &) { s_pushed[5]++; }
void pop_scissor() { s_pushed[5]--; }
void push_light() { s_pushed[6]++; }
void pop_light() { s_pushed[6]--; }
static Tone s_from, s_to;
static float s_t;
void set_tones(const Tone &a, const Tone &b, float t)
{
    CHECK(t >= 0 && t <= 1);
    s_from = a, s_to = b, s_t = t;
}

struct Texture {
    int w, h;
};
static long s_textures;                 /* those there are */
int texture_width(const Texture *t) { return t ? t->w : 0; }
int texture_height(const Texture *t) { return t ? t->h : 0; }
Texture *texture_from_image(const ui_image *i)
{
    CHECK(i && i->px && i->w > 0 && i->h > 0);
    s_textures++;
    return new Texture{i->w, i->h};
}
void texture_release(Texture *t)
{
    s_textures -= t != nullptr;
    delete t;
}
float text_width(const std::string &s, const TextStyle &st) { return 0.55f * st.size * (float)s.size(); }
float text(float x, float y, const std::string &s, const TextStyle &st, uint32_t, int)
{
    CHECK(fine(x, y) && st.size > 0);
    s_draws++;
    return text_width(s, st);
}

/* What Drawing keeps is made of the same meshes (gfx_agc.cpp): counted here, not kept. */
void Drawing::clear() { m_v.clear(), m_i.clear(), m_scale = 0; }
bool Drawing::good() const { return m_scale == scale(); }
void Drawing::take() {}
static void more(std::vector<Drawing::Vertex> &v, std::vector<uint16_t> &t, float &scale_, int points, int corners)
{
    scale_ = scale();
    v.resize(v.size() + (size_t)points);
    t.resize(t.size() + (size_t)corners);
    CHECK(v.size() <= 65535);
    s_most = std::max(s_most, (long)v.size());
}
void Drawing::stroke(const Point *p, int n, float w, uint32_t a, uint32_t b, bool closed, bool soft) { gfx::stroke(p, n, w, a, b, closed, soft), more(m_v, m_i, m_scale, 4 * n, 18 * n); }
void Drawing::line(const Inked *p, int n, bool closed, bool soft) { gfx::line(p, n, closed, soft), more(m_v, m_i, m_scale, 4 * n, 18 * n); }
void Drawing::shape(const Point *p, int n, Point c, uint32_t a, uint32_t b) { gfx::shape(p, n, c, a, b), more(m_v, m_i, m_scale, 2 * n + 1, 9 * n); }
void Drawing::below(const Point *p, int n, float foot, uint32_t, uint32_t)
{
    CHECK(n >= 2 && std::isfinite(foot));
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y) && (i == 0 || p[i].x >= p[i - 1].x));
    more(m_v, m_i, m_scale, 3 * n, 12 * n);
}
void Drawing::glow(Point c, float rx, float ry, uint32_t col) { gfx::glow(c, rx, ry, col), more(m_v, m_i, m_scale, 33, 144); }
void Drawing::surface(const Tinted *p, int n, const uint16_t *t, int ni) { gfx::surface(p, n, t, ni), more(m_v, m_i, m_scale, n, ni); }
void Drawing::draw(float dx, float dy, float a) const
{
    CHECK(std::isfinite(dx + dy + a) && (empty() || good()));
    s_draws += !empty(), s_points += (long)m_v.size();
}
} // namespace gfx

/* --- what the screens have in common (ui/screen.cpp), as far as it is asked for here ----------------- */

const char *T(const char *nb) { return nb; }

namespace ui {
uint32_t alpha(uint32_t c, float a)
{
    CHECK(std::isfinite(a));
    a = std::max(0.f, std::min(1.f, a));
    return ((uint32_t)(((c >> 24) & 0xff) * a + 0.5f) << 24) | (c & 0xffffff);
}
const gfx::Texture *launch_backdrop() { return nullptr; }
float draw_wordmark(float, float, float size, float) { return 3 * size; }
} // namespace ui

/* --- pictures: they are there, or not; the last letter of their address says of what shape ----------- */

static bool s_pictures = true;
namespace art {
const gfx::Texture *get(const std::string &url, int w, int h)
{
    static const gfx::Texture wide{640, 360}, tall{480, 720}, odd{300, 90}, none{0, 0};
    CHECK(w > 0 && h > 0);
    if (!s_pictures || url.empty() || url.back() == 'x')
        return nullptr;
    return url.back() == 'p' ? &tall : url.back() == 'l' ? &odd : url.back() == '0' ? &none : &wide;
}
} // namespace art

/* The cinema's own (ui/cinema.h): one of them after the other, and the front row's shape at the end. */
extern "C" {
ui_asset ui_asset_cinema(int which)
{
    static const uint8_t k[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    CHECK(which >= 0 && which <= 5);
    return {&k[which], 1};
}
static int (*s_decode)(const uint8_t *data, size_t size, int max_w, int max_h, ui_image *out);     /* a test's own, if it has one */
int ui_image_decode(const uint8_t *data, size_t size, int max_w, int max_h, ui_image *out)
{
    if (s_decode && size > 1)
        return s_decode(data, size, max_w, max_h, out);
    CHECK(data && size == 1 && max_w > 0 && max_h > 0 && out);
    if (!s_pictures)
        return -1;
    *out = ui_image();
    out->w = 96, out->h = 54;
    out->px = (uint32_t *)std::malloc(96 * 54 * 4);
    for (int i = 0; i < 96 * 54; i++)
        out->px[i] = 0xff000000u | (i / 96 > 44 ? 0xc8c8c8u : 0u) | (uint32_t)*data;
    return 0;
}
void ui_image_free(ui_image *i)
{
    std::free(i->px);
    *i = ui_image();
}
}
