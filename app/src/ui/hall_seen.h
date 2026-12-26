/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_HALL_V1: what one eye sees of things that are somewhere in the room, for all that
 * is drawn there (ui/hall.cpp, ui/company.cpp): where a place is on its picture, how large a metre is
 * there, and lights, which always look at whoever looks at them.
 */
#pragma once

#include "ui/hall.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ui {
namespace hall {

struct Sees {
    const evo_agc_vr_eye_t &e;
    float ax, ay, bx, by;
    explicit Sees(const evo_agc_vr_eye_t &eye) : e(eye)
    {
        ax = 2 / (e.tan[0] + e.tan[1]), ay = 2 / (e.tan[2] + e.tan[3]);
        bx = e.tan[0] * ax - 1, by = e.tan[3] * ay - 1;
    }
    /* A place in the eye's own measure: to its right, up, and how far before it. */
    Place own(const Place &p) const
    {
        const float x = p.x - e.at[0], y = p.y - e.at[1], z = p.z - e.at[2];
        return {e.row[0][0] * x + e.row[0][1] * y + e.row[0][2] * z, e.row[1][0] * x + e.row[1][1] * y + e.row[1][2] * z,
                -(e.row[2][0] * x + e.row[2][1] * y + e.row[2][2] * z)};
    }
    /* And where that is on its picture. (Only for what is before it: z over nought.) */
    float x(const Place &o) const { return o.x / o.z * ax + bx; }
    float y(const Place &o) const { return o.y / o.z * ay + by; }
    /* Nothing within r of there is in sight. */
    bool misses(const Place &o, float r) const
    {
        const float *t = e.tan;
        return o.z < -r || o.x - t[1] * o.z > r * std::sqrt(1 + t[1] * t[1]) || -o.x - t[0] * o.z > r * std::sqrt(1 + t[0] * t[0]) ||
               o.y - t[2] * o.z > r * std::sqrt(1 + t[2] * t[2]) || -o.y - t[3] * o.z > r * std::sqrt(1 + t[3] * t[3]);
    }
};

/* So many corners have been drawn (for the log). */
inline long s_corners_put = 0;

/* What is drawn without a picture on it: gathered, and drawn as one. */
struct Heap {
    std::vector<evo_agc_vr_dot_t> v;
    std::vector<uint16_t> i;

    void dot(float x, float y, uint32_t rgba) { v.push_back({x, y, rgba, 0.5f, 0.5f}); }
    /* Light: the colour (premultiplied, nothing in its alpha) in the middle, nothing at r metres; as round
     * as its size on the picture asks for. */
    void glow(const Sees &s, const Place &at, float r, uint32_t rgba)
    {
        static const struct Ring {
            float x[3][16], y[3][16];
            Ring()
            {
                for (int k = 0; k < 3; k++)
                    for (int i = 0; i < 16; i++)
                        x[k][i] = std::cos(6.2831853f * (float)i / (float)(4 + 4 * k + (k == 2 ? 4 : 0))), y[k][i] = std::sin(6.2831853f * (float)i / (float)(4 + 4 * k + (k == 2 ? 4 : 0)));
            }
        } ring;
        const Place o = s.own(at);
        if (o.z < 0.12f || s.misses(o, r) || v.size() > 64900 || !(rgba & 0xffffffu))
            return;
        const float seen = r / o.z * 57.3f * s.e.each;
        const int k = seen < 3.5f ? 0 : seen < 26 ? 1 : 2, n = k == 0 ? 4 : k == 1 ? 8 : 16;
        const float x = s.x(o), y = s.y(o), rx = r / o.z * s.ax, ry = r / o.z * s.ay;
        const uint16_t c = (uint16_t)v.size();
        dot(x, y, rgba);
        const auto third = [](uint32_t v) { return ((v & 0x00ff00ffu) * 87u >> 8 & 0x00ff00ffu) | ((v >> 8 & 0x00ff00ffu) * 87u & 0xff00ff00u); };
        const uint32_t half = third(rgba);
        if (k == 0) {                   /* (so small that it is one) */
            for (int j = 0; j < 4; j++)
                dot(x + rx * ring.x[0][j], y + ry * ring.y[0][j], 0);
            for (int j = 0; j < 4; j++)
                i.push_back(c), i.push_back((uint16_t)(c + 1 + j)), i.push_back((uint16_t)(c + 1 + (j + 1) % 4));
            return;
        }
        for (int j = 0; j < n; j++) {
            dot(x + 0.45f * rx * ring.x[k][j], y + 0.45f * ry * ring.y[k][j], half);
            dot(x + rx * ring.x[k][j], y + ry * ring.y[k][j], 0);
        }
        for (int j = 0; j < n; j++) {
            const uint16_t a = (uint16_t)(c + 1 + 2 * j), b = (uint16_t)(c + 1 + 2 * ((j + 1) % n));
            const uint16_t t[9] = {c, a, b, a, (uint16_t)(a + 1), b, b, (uint16_t)(a + 1), (uint16_t)(b + 1)};
            i.insert(i.end(), t, t + 9);
        }
    }
    void clear() { v.clear(), i.clear(); }
    /* What it is drawn through, when it is full before its time. */
    void with(const uint32_t white[8]) { std::copy(white, white + 8, m_white); }
    void put(const uint32_t *white)
    {
        white = white ? white : m_white;
        evo_agc_vr_dot_t *to = nullptr;
        uint16_t *ti = nullptr;
        if (!i.empty() && evo_agc_vr_hall_room((uint32_t)v.size(), (uint32_t)i.size(), &to, &ti) == 0) {
            std::copy(v.begin(), v.end(), to);
            std::copy(i.begin(), i.end(), ti);
            evo_agc_vr_hall_put((uint32_t)v.size(), (uint32_t)i.size(), white, 0);
            s_corners_put += (long)v.size();
        }
        clear();
    }

private:
    uint32_t m_white[8] = {};
};

/* 0xffrrggbb times k, as light: premultiplied, r in the low byte, and nothing in the alpha. */
inline uint32_t as_light(uint32_t c, float k)
{
    const auto one = [&](int s) { return (uint32_t)std::min(255.f, (float)((c >> s) & 255u) * std::max(0.f, k) + 0.5f); };
    return one(16) | one(8) << 8 | one(0) << 16;
}

} // namespace hall
} // namespace ui
