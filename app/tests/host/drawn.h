/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A stand-in for the renderer (gfx/gfx.h) in host tests: what is asked of it is looked at, against
 * its limits, and counted; nothing is painted. For one source file of a test.
 */
#pragma once

#include "gfx/gfx.h"
#include "gfx/gfx_tone.h"
#include "gfx/gfx_vector.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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
bool vr_scene() { return false; }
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
void stroke(const Point *p, int n, float width, uint32_t from, uint32_t to, bool closed, bool soft)
{
    CHECK(n >= 2 && n <= kMeshPoints && width > 0);
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y));
    mesh_stroke(s_mesh, p, n, closed, soft ? width / 2 : width, soft ? width / 2 : 0.55f, from, to);
    s_draws++;
}
void line(const Inked *p, int n, bool, bool)
{
    CHECK(n >= 2 && n <= kMeshPoints);
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y) && std::isfinite(p[i].width) && p[i].width >= 0);
    s_draws++;
}
void shape(const Point *p, int n, Point centre, uint32_t top, uint32_t bottom)
{
    CHECK(n >= 3 && n <= kMeshPoints && fine(centre.x, centre.y));
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y));
    mesh_shape(s_mesh, p, n, centre, 0.55f, top, bottom);
    s_draws++;
}
void glow(Point centre, float rx, float ry, uint32_t)
{
    CHECK(rx > 0 && ry > 0 && fine(centre.x, centre.y));
    s_draws++;
}
void surface(const Tinted *p, int n, const uint16_t *t, int ni)
{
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
void Drawing::line(const Inked *p, int n, bool closed, bool soft) { gfx::line(p, n, closed, soft), more(m_v, m_i, m_scale, 4 * n, 18 * n); }
void Drawing::shape(const Point *p, int n, Point c, uint32_t a, uint32_t b) { gfx::shape(p, n, c, a, b), more(m_v, m_i, m_scale, 2 * n + 1, 9 * n); }
void Drawing::below(const Point *p, int n, float foot, uint32_t, uint32_t)
{
    CHECK(n >= 2 && std::isfinite(foot));
    for (int i = 0; i < n; i++)
        CHECK(fine(p[i].x, p[i].y) && (i == 0 || p[i].x >= p[i - 1].x));
    more(m_v, m_i, m_scale, 3 * n, 12 * n);
}
void Drawing::glow(Point c, float rx, float ry, uint32_t col) { gfx::glow(c, rx, ry, col), more(m_v, m_i, m_scale, 33, 160); }
void Drawing::surface(const Tinted *p, int n, const uint16_t *t, int ni) { gfx::surface(p, n, t, ni), more(m_v, m_i, m_scale, n, ni); }
void Drawing::draw(float dx, float dy, float a) const
{
    CHECK(std::isfinite(dx + dy + a) && (empty() || good()));
    s_draws += !empty(), s_points += (long)m_v.size();
}
} // namespace gfx
