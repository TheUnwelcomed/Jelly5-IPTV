/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV: the meshes of gfx::stroke, gfx::line, gfx::shape and gfx::glow: small vector art
 * with soft edges, sharp at any scale (an edge's last pixel fades out in the vertices'
 * colours, so nothing needs a texture or multisampling). Pure geometry, no GPU in it.
 */
#pragma once

#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gfx {

constexpr int kMeshPoints = 96;                /* the most points a line or an outline has */

struct Mesh {
    struct Vertex {
        float x, y;
        uint32_t rgba;                         /* premultiplied */
    };
    Vertex v[4 * kMeshPoints];
    uint16_t i[18 * kMeshPoints];
    int nv = 0, ni = 0;

    int add(float x, float y, uint32_t c)
    {
        v[nv] = {x, y, c};
        return nv++;
    }
    /* Wound as the interface's quads are, whichever way round it is given. */
    void tri(int a, int b, int c)
    {
        const float cross = (v[b].x - v[a].x) * (v[c].y - v[a].y) - (v[b].y - v[a].y) * (v[c].x - v[a].x);
        i[ni++] = (uint16_t)a;
        i[ni++] = (uint16_t)(cross >= 0.f ? b : c);
        i[ni++] = (uint16_t)(cross >= 0.f ? c : b);
    }
};

/* Premultiplied colours, each channel. */
inline uint32_t mesh_mix(uint32_t a, uint32_t b, float t)
{
    t = std::max(0.f, std::min(1.f, t));
    uint32_t out = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        const float x = (float)((a >> sh) & 0xff), y = (float)((b >> sh) & 0xff);
        out |= (uint32_t)(x + (y - x) * t + 0.5f) << sh;
    }
    return out;
}

inline Point mesh_unit(float x, float y)
{
    const float l = std::sqrt(x * x + y * y);
    return l > 1e-5f ? Point{x / l, y / l} : Point{0, 0};
}

/* The normal at point i, long enough that a line keeps its width round a corner. */
template <class P> Point mesh_normal(const P *p, int n, int i, bool closed)
{
    const int before = i > 0 ? i - 1 : closed ? n - 1 : i, after = i + 1 < n ? i + 1 : closed ? 0 : i;
    Point d1 = mesh_unit(p[i].x - p[before].x, p[i].y - p[before].y);
    Point d2 = mesh_unit(p[after].x - p[i].x, p[after].y - p[i].y);
    if (d1.x == 0 && d1.y == 0)
        d1 = d2;
    if (d2.x == 0 && d2.y == 0)
        d2 = d1;
    Point m = mesh_unit(-d1.y - d2.y, d1.x + d2.x);
    if (m.x == 0 && m.y == 0)                  /* it turns right back */
        m = {-d1.y, d1.x};
    const float k = std::max(0.5f, m.x * -d1.y + m.y * d1.x);
    return {m.x / k, m.y / k};
}

/* Point i of a line: `width` wide there, its edges fading over `feather`. */
inline void mesh_across(Mesh &m, Point at, Point normal, float width, float feather, uint32_t color)
{
    const float inner = std::max(0.f, (width - feather) / 2.f), outer = (width + feather) / 2.f;
    /* Thinner than its edges are: as much light as that width has, over theirs. */
    const uint32_t c = width < feather ? mesh_mix(0, color, 2.f * std::max(0.f, width) / (width + feather)) : color;
    m.add(at.x - normal.x * outer, at.y - normal.y * outer, 0);
    m.add(at.x - normal.x * inner, at.y - normal.y * inner, c);
    m.add(at.x + normal.x * inner, at.y + normal.y * inner, c);
    m.add(at.x + normal.x * outer, at.y + normal.y * outer, 0);
}

inline void mesh_along(Mesh &m, int n, bool closed)
{
    for (int i = 0; i < (closed ? n : n - 1); i++) {
        const int a = 4 * i, b = 4 * ((i + 1) % n);
        for (int k = 0; k < 3; k++) {
            m.tri(a + k, a + k + 1, b + k);
            m.tri(b + k, a + k + 1, b + k + 1);
        }
    }
}

/* feather: how wide an edge's fade is. */
inline void mesh_stroke(Mesh &m, const Point *p, int n, bool closed, float width, float feather, uint32_t from, uint32_t to)
{
    m.nv = m.ni = 0;
    n = std::min(n, kMeshPoints);
    if (n < 2 || width <= 0.f)
        return;
    for (int i = 0; i < n; i++)
        mesh_across(m, p[i], mesh_normal(p, n, i, closed), width, feather, mesh_mix(from, to, (float)i / (float)(n - 1)));
    mesh_along(m, n, closed);
}

/* p's colours are premultiplied here; soft: light rather than a line. */
inline void mesh_line(Mesh &m, const Inked *p, int n, bool closed, bool soft, float feather)
{
    m.nv = m.ni = 0;
    n = std::min(n, kMeshPoints);
    if (n < 2)
        return;
    for (int i = 0; i < n; i++)
        mesh_across(m, {p[i].x, p[i].y}, mesh_normal(p, n, i, closed), soft ? p[i].width / 2 : p[i].width, soft ? p[i].width / 2 : feather, p[i].color);
    mesh_along(m, n, closed);
}

inline void mesh_shape(Mesh &m, const Point *p, int n, Point centre, float feather, uint32_t top, uint32_t bottom)
{
    m.nv = m.ni = 0;
    n = std::min(n, kMeshPoints);
    if (n < 3)
        return;
    float y0 = p[0].y, y1 = p[0].y;
    for (int i = 1; i < n; i++) {
        y0 = std::min(y0, p[i].y);
        y1 = std::max(y1, p[i].y);
    }
    const auto at = [&](float y) { return mesh_mix(top, bottom, y1 > y0 ? (y - y0) / (y1 - y0) : 0.f); };
    const int c = m.add(centre.x, centre.y, at(centre.y));
    for (int i = 0; i < n; i++) {
        Point q = mesh_normal(p, n, i, true);
        if (q.x * (p[i].x - centre.x) + q.y * (p[i].y - centre.y) < 0)
            q = {-q.x, -q.y};                  /* outwards */
        const float f = feather / 2.f;
        m.add(p[i].x - q.x * f, p[i].y - q.y * f, at(p[i].y));
        m.add(p[i].x + q.x * f, p[i].y + q.y * f, 0);
    }
    for (int i = 0; i < n; i++) {
        const int a = 1 + 2 * i, b = 1 + 2 * ((i + 1) % n);
        m.tri(c, a, b);
        m.tri(a, a + 1, b);
        m.tri(b, a + 1, b + 1);
    }
}

/* What goes round all of n points (at most 1024 of them looked at), each corner in turn; at
 * most `most` of them. */
inline int hull(const Point *all, int n, Point *out, int most)
{
    /* Those between the eight that are farthest out each way are none of it: most of them. */
    static const float way[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
    Point p[1024], far[8];
    n = std::min(n, 1024);
    if (n < 3 || most < 3)
        return 0;
    for (int k = 0; k < 8; k++) {
        float best = -1e30f;
        for (int i = 0; i < n; i++) {
            const float d = all[i].x * way[k][0] + all[i].y * way[k][1];
            if (d > best)
                best = d, far[k] = all[i];
        }
    }
    int left = 0;
    for (int i = 0; i < n; i++) {
        bool in = true;
        for (int k = 0; in && k < 8; k++) {
            const Point &a = far[k], &b = far[(k + 1) & 7];
            in = (b.x - a.x) * (all[i].y - a.y) - (b.y - a.y) * (all[i].x - a.x) > 0 || (a.x == b.x && a.y == b.y);
        }
        if (!in)
            p[left++] = all[i];
    }
    n = left;
    int at = 0, m = 0;
    for (int i = 1; i < n; i++)
        if (p[i].x < p[at].x || (p[i].x == p[at].x && p[i].y < p[at].y))
            at = i;
    const int first = at;
    do {   /* on to the one that has no other to its side */
        out[m++] = p[at];
        int next = at == 0 ? 1 : 0;
        for (int i = 0; i < n; i++) {
            const float ax = p[next].x - p[at].x, ay = p[next].y - p[at].y, bx = p[i].x - p[at].x, by = p[i].y - p[at].y;
            const float side = ax * by - ay * bx;
            if (side < 0 || (side == 0 && bx * bx + by * by > ax * ax + ay * ay))
                next = i;
        }
        at = next;
    } while (at != first && m < most);
    return m;
}

inline void mesh_glow(Mesh &m, Point c, float rx, float ry, uint32_t color)
{
    m.nv = m.ni = 0;
    constexpr int kRound = 32;
    const uint32_t half = mesh_mix(0, color, 0.34f);   /* falls off as light does, not as a cone */
    const int mid = m.add(c.x, c.y, color);
    for (int i = 0; i < kRound; i++) {
        const float a = 6.2831853f * (float)i / kRound, x = std::cos(a), y = std::sin(a);
        m.add(c.x + x * rx * 0.45f, c.y + y * ry * 0.45f, half);
        m.add(c.x + x * rx, c.y + y * ry, 0);
    }
    for (int i = 0; i < kRound; i++) {
        const int a = 1 + 2 * i, b = 1 + 2 * ((i + 1) % kRound);
        m.tri(mid, a, b);
        m.tri(a, a + 1, b);
        m.tri(b, a + 1, b + 1);
    }
}

} // namespace gfx
