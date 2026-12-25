/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_EVENING_V1: see smack.h.
 */
#include "ui/smack.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/sign.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>

namespace ui {

using gfx::Inked;
using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

namespace {
float turning(double now, double every) { return (float)(std::fmod(now / every, 1.0) * 2 * (double)kPi); }
int smooth(const Point *k, int n, int each, Point *o, bool closed = false)
{
    int m = 0;
    const auto at = [&](int i) { return closed ? k[((i % n) + n) % n] : k[std::max(0, std::min(n - 1, i))]; };
    for (int i = 0; i + (closed ? 0 : 1) < n; i++) {
        const Point a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        for (int j = 0; j < each; j++) {
            const float t = (float)j / (float)each, t2 = t * t, t3 = t2 * t;
            const auto one = [&](float a, float b, float c, float d) { return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3); };
            o[m++] = {one(a.x, b.x, c.x, d.x), one(a.y, b.y, c.y, d.y)};
        }
    }
    if (!closed)
        o[m++] = k[n - 1];
    return m;
}
} // namespace

float Smack::chance()
{
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return (float)(m_seed >> 8) / 16777216.f;
}

void Smack::begin(const gfx::Rect &room, uint32_t seed)
{
    m_seed = seed | 1;
    m_room = room;
    m_all.assign(kMany, One());
    for (One &o : m_all) {
        const float w = 2 * kPi * chance(), r = 0.62f + 0.3f * chance();     /* from all sides */
        o.at = {room.x + room.w * (0.5f + r * std::cos(w)), room.y + room.h * (0.5f + r * std::sin(w))};
        o.v = {30 * (chance() - 0.5f), 30 * (chance() - 0.5f)};
        o.beat = chance(), o.own = chance(), o.z = chance();
        o.size = 7.5f + 4.5f * o.z;
    }
    m_marks.clear();
    m_what = Loose;
}

/* So many of them along that line, evenly. */
void Smack::line(const Point *p, int n, float each, uint32_t color, int part, bool closed)
{
    float all = 0;
    const int legs = closed ? n : n - 1;
    for (int i = 0; i < legs; i++)
        all += std::hypot(p[(i + 1) % n].x - p[i].x, p[(i + 1) % n].y - p[i].y);
    const int many = std::max(2, (int)std::lround(all / each) + (closed ? 0 : 1));
    const float step = all / (float)(closed ? many : many - 1);
    float left = 0;
    int put = 0;
    for (int i = 0; i < legs && put < many; i++) {
        const Point a = p[i], b = p[(i + 1) % n];
        const float l = std::hypot(b.x - a.x, b.y - a.y);
        while (left <= l + 1e-4f && put < many) {
            const float t = l > 0 ? left / l : 0;
            m_marks.push_back({{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}, color, (float)put / (float)std::max(1, many - 1), part});
            left += step, put++;
        }
        left -= l;
    }
}

void Smack::into(What w, const std::string &words, const gfx::Rect &place, double now)
{
    m_marks.clear();
    m_what = w;
    m_since = now;
    m_place = place;
    Point k[64], o[320];
    switch (w) {
    case Words: {
        /* as large as there is room for, and as close as there are many of them */
        struct Letter {
            std::vector<std::vector<Point>> strokes;
            float wide;
        };
        std::vector<Letter> all;
        float wide = 0, long_ = 0;
        for (const char c : words) {
            Letter l;
            l.wide = 1.2f;
            if (c == ':')
                l.strokes = {{{0.6f, 1.9f}, {0.6f, 1.95f}}, {{0.6f, 4.1f}, {0.6f, 4.15f}}};
            else if (c == ' ')
                l.wide = 2;
            else
                l.strokes = Sign::strokes(c, &l.wide);
            for (const auto &s : l.strokes)
                for (size_t i = 0; i + 1 < s.size(); i++)
                    long_ += std::hypot(s[i + 1].x - s[i].x, s[i + 1].y - s[i].y);
            wide += l.wide + 1.5f;
            all.push_back(std::move(l));
        }
        wide = std::max(1.f, wide - 1.5f);
        const float unit = std::min(2.f / 6, 2 * place.w / place.h / wide), each = std::max(0.52f, long_ / (kMany * 0.86f));
        float x = -wide / 2;
        for (const Letter &l : all) {
            for (const auto &s : l.strokes) {
                std::vector<Point> p;
                for (const Point &q : s)
                    p.push_back({(x + q.x) * unit, (q.y - 3) * unit});
                line(p.data(), (int)p.size(), each * unit, 0);
            }
            x += l.wide + 1.5f;
        }
        break;
    }
    case Whale: {
        static const Point kBack[12] = {{1.55f, 0.06f}, {1.45f, -0.14f}, {1.20f, -0.30f}, {0.85f, -0.42f}, {0.40f, -0.46f}, {-0.05f, -0.40f}, {-0.50f, -0.26f}, {-0.90f, -0.10f}, {-1.22f, 0.00f}, {-1.48f, -0.20f}, {-1.66f, -0.40f}, {-1.60f, -0.12f}};
        static const Point kBelly[10] = {{-1.60f, -0.12f}, {-1.70f, 0.18f}, {-1.44f, 0.08f}, {-1.22f, 0.06f}, {-0.80f, 0.18f}, {-0.30f, 0.32f}, {0.25f, 0.42f}, {0.80f, 0.44f}, {1.25f, 0.32f}, {1.55f, 0.06f}};
        static const Point kFin[4] = {{0.62f, 0.32f}, {0.42f, 0.62f}, {0.12f, 0.80f}, {0.26f, 0.42f}};
        line(o, smooth(kBack, 12, 8, o), 0.088f, 0xff4fb8ffu);
        line(o, smooth(kBelly, 10, 8, o), 0.088f, 0xff6ad8ffu);
        line(o, smooth(kFin, 4, 8, o), 0.095f, 0xff2f8ce0u, 1);
        m_marks.push_back({{1.16f, -0.02f}, 0xffffffffu, 0, 0});
        for (int i = 0; i < 15; i++)            /* and what it blows */
            m_marks.push_back({{1.02f + ((float)(i % 5) - 2) * 0.05f, -0.5f}, 0xffd8f6ffu, (float)i / 15, 2});
        break;
    }
    case Heart: {
        for (int i = 0; i < 80; i++) {
            const float t = 2 * kPi * (float)i / 80;
            o[i] = {0.060f * 16 * std::pow(std::sin(t), 3.f), -0.060f * (13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t))};
        }
        line(o, 80, 0.082f, 0xffff4a6eu, 0, true);
        for (Point &p : o)
            p = {p.x * 0.62f, p.y * 0.62f - 0.02f};
        line(o, 80, 0.100f, 0xffffa0b4u, 1, true);
        break;
    }
    case Medusa: {
        for (int i = 0; i <= 24; i++) {
            const float a = kPi * (float)i / 24;
            o[i] = {-0.78f * std::cos(a), -0.10f - 0.80f * std::pow(std::max(0.f, std::sin(a)), 0.8f)};
        }
        line(o, 25, 0.080f, 0);
        for (int i = 0; i <= 24; i++)
            o[i] = {0.78f - 1.56f * (float)i / 24, -0.10f + 0.07f * std::fabs(std::sin(kPi * 5 * (float)i / 24))};
        line(o, 25, 0.090f, 0);
        for (int i = 0; i < 6; i++) {
            const float x = -0.62f + 0.248f * (float)i;
            k[0] = {x, 0.06f}, k[1] = {x * 0.94f, 1.02f + 0.10f * (float)(i % 2)};
            line(k, 2, 0.105f, i % 2 ? 0xffffffffu : 0, 1);
        }
        break;
    }
    case Star: {
        for (int i = 0; i < 10; i++) {
            const float a = kPi * (float)i / 5 - kPi / 2, r = i % 2 ? 0.40f : 0.98f;
            o[i] = {r * std::cos(a), r * std::sin(a)};
        }
        line(o, 10, 0.075f, 0xffffd45au, 0, true);
        for (int i = 0; i < 5; i++) {
            const float a = 2 * kPi * (float)i / 5 - kPi / 2;
            k[0] = {0, 0}, k[1] = {0.70f * std::cos(a), 0.70f * std::sin(a)};
            line(k, 2, 0.115f, 0xfffff2b0u, 1);
        }
        break;
    }
    case Tree: {
        for (int row = 0; row < 3; row++) {
            const float y0 = -0.62f + 0.42f * (float)row, w = 0.34f + 0.20f * (float)row;
            k[0] = {-0.10f - 0.10f * (float)row, y0 - 0.02f}, k[1] = {-w, y0 + 0.44f}, k[2] = {w, y0 + 0.44f}, k[3] = {0.10f + 0.10f * (float)row, y0 - 0.02f};
            line(k, 4, 0.080f, 0xff3cd882u);
        }
        k[0] = {-0.10f, 0.70f}, k[1] = {-0.10f, 0.92f}, k[2] = {0.10f, 0.92f}, k[3] = {0.10f, 0.70f};
        line(k, 4, 0.10f, 0xffc88a50u);
        static const uint32_t kLight[4] = {0xffff5a5au, 0xffffd45au, 0xff5ac8ffu, 0xffff8ad8u};
        for (int i = 0; i < 17; i++) {
            const int row = i < 4 ? 0 : i < 9 ? 1 : 2, in = i - (row == 0 ? 0 : row == 1 ? 4 : 9), many = row == 0 ? 4 : row == 1 ? 5 : 8;
            const float w = 0.24f + 0.19f * (float)row, x = many > 1 ? 2 * (float)in / (float)(many - 1) - 1 : 0;
            m_marks.push_back({{x * w * 0.86f, -0.32f + 0.42f * (float)row + 0.07f * (1 - x * x)}, kLight[i % 4], (float)i / 17, 1});
        }
        for (int i = 0; i < 10; i++) {
            const float a = kPi * (float)i / 5 - kPi / 2, r = i % 2 ? 0.06f : 0.15f;
            m_marks.push_back({{r * std::cos(a), -0.80f + r * std::sin(a)}, 0xffffe680u, 0, 2});
        }
        break;
    }
    case Wave:
        for (int row = 0; row < 5; row++)
            for (int i = 0; i < 26; i++)
                m_marks.push_back({{-1.75f + 3.5f * (float)i / 25, -0.70f + 0.36f * (float)row}, blend(0xff2ad4ffu, 0xff9a6affu, (float)row / 4), (float)i / 25, row});
        break;
    case Galaxy:
        for (int i = 0; i < 124; i++) {
            const float t = (float)i / 124, r = 0.08f + 0.96f * std::sqrt(t), a = 5.2f * std::sqrt(t) + (i % 2 ? kPi : 0.f) + 0.35f * (chance() - 0.5f);
            m_marks.push_back({{r * std::cos(a), r * std::sin(a)}, blend(0xfffff0c8u, i % 2 ? 0xff6a8cffu : 0xffd46affu, clamp01(r)), r, 0});
        }
        break;
    case Ring:
        for (int i = 0; i < 78; i++)
            m_marks.push_back({{0, 0}, blend(0xffffc45au, 0xffff6a5au, 0.5f + 0.5f * std::sin(6.283f * (float)i / 78)), (float)i / 78, 0});
        for (int i = 0; i < 40; i++) {
            const float a = 2 * kPi * (float)i / 40;
            m_marks.push_back({{0.44f * std::cos(a), 0.44f * std::sin(a)}, 0xffffe8b0u, (float)i / 40, 1});
        }
        break;
    case Pumpkin: {
        for (int i = 0; i < 40; i++) {
            const float a = 2 * kPi * (float)i / 40;
            o[i] = {0.92f * std::cos(a) * (1 + 0.05f * std::cos(6 * a)), 0.10f + 0.70f * std::sin(a)};
        }
        line(o, 40, 0.085f, 0xffff8a2au, 0, true);
        for (const float s : {-1.f, 0.f, 1.f}) {
            for (int i = 0; i <= 12; i++) {
                const float a = kPi * (float)i / 12;
                o[i] = {s * 0.46f * std::sin(a), 0.10f - 0.66f * std::cos(a)};
            }
            line(o, 13, 0.11f, 0xffffa850u, 1);
        }
        k[0] = {0, -0.58f}, k[1] = {0.06f, -0.76f}, k[2] = {0.22f, -0.86f};
        line(k, 3, 0.07f, 0xff6ad86au, 2);
        break;
    }
    case Burst:
        for (int i = 0; i < 126; i++) {
            const int shell = i / 42;
            const float a = 2 * kPi * (float)(i % 42) / 42 + 0.07f * (float)shell;
            static const uint32_t kShell[3] = {0xffffe08au, 0xffff6a9au, 0xff7ad0ffu};
            m_marks.push_back({{std::cos(a), std::sin(a)}, kShell[shell], (float)shell / 2, shell});
        }
        break;
    case Note: {
        for (const float x : {-0.52f, 0.46f}) {
            for (int i = 0; i < 16; i++) {
                const float a = 2 * kPi * (float)i / 16, c = 0.24f * std::cos(a), s = 0.17f * std::sin(a);
                o[i] = {x + c * 0.94f + s * 0.34f, 0.64f + s * 0.94f - c * 0.34f - (x > 0 ? 0.12f : 0.f)};
            }
            line(o, 16, 0.080f, 0xffc08affu, 0, true);
            k[0] = {x + 0.22f, 0.56f - (x > 0 ? 0.12f : 0.f)}, k[1] = {x + 0.22f, x > 0 ? -0.86f : -0.70f};
            line(k, 2, 0.085f, 0xffd8b4ffu);
        }
        k[0] = {-0.30f, -0.70f}, k[1] = {0.68f, -0.86f};
        line(k, 2, 0.080f, 0xffd8b4ffu);
        k[0] = {-0.30f, -0.50f}, k[1] = {0.68f, -0.66f};
        line(k, 2, 0.090f, 0xffd8b4ffu);
        break;
    }
    case Anchor: {
        for (int i = 0; i < 16; i++)
            o[i] = {0.16f * std::cos(2 * kPi * (float)i / 16), -0.80f + 0.16f * std::sin(2 * kPi * (float)i / 16)};
        line(o, 16, 0.080f, 0xffb8d8e8u, 0, true);
        k[0] = {0, -0.62f}, k[1] = {0, 0.86f};
        line(k, 2, 0.085f, 0xffb8d8e8u);
        k[0] = {-0.40f, -0.42f}, k[1] = {0.40f, -0.42f};
        line(k, 2, 0.090f, 0xffb8d8e8u);
        static const Point kArm[7] = {{-0.92f, 0.22f}, {-0.76f, 0.60f}, {-0.42f, 0.84f}, {0, 0.92f}, {0.42f, 0.84f}, {0.76f, 0.60f}, {0.92f, 0.22f}};
        line(o, smooth(kArm, 7, 6, o), 0.085f, 0xffb8d8e8u);
        for (const float s : {-1.f, 1.f}) {
            k[0] = {s * 0.74f, 0.34f}, k[1] = {s * 0.94f, 0.18f}, k[2] = {s * 1.06f, 0.42f};
            line(k, 3, 0.10f, 0xffb8d8e8u);
        }
        break;
    }
    default: break;
    }
    if ((int)m_marks.size() > (int)m_all.size())
        m_marks.resize(m_all.size());
    /* Each place takes the one that is nearest to it, and those left over are about. */
    for (One &one : m_all)
        one.mark = -1;
    std::vector<int> order(m_marks.size());
    for (size_t i = 0; i < order.size(); i++)
        order[i] = (int)i;
    for (size_t i = order.size(); i > 1; i--)
        std::swap(order[i - 1], order[(size_t)(chance() * 0.9999f * (float)i)]);
    for (const int i : order) {
        const Point p = now_at(m_marks[(size_t)i], now);
        One *best = nullptr;
        float least = 1e30f;
        for (One &one : m_all)
            if (one.mark < 0) {
                const float d = (one.at.x - p.x) * (one.at.x - p.x) + (one.at.y - p.y) * (one.at.y - p.y);
                if (d < least)
                    least = d, best = &one;
            }
        if (best)
            best->mark = i;
    }
}

/* Where that place of it is just now: what they are moves, too. */
Point Smack::now_at(const Mark &m, double now) const
{
    const float h = m_place.h / 2, age = (float)(now - m_since);
    Point p = m.at;
    switch (m_what) {
    case Whale: {
        const float w = turning(now, 4.6), back = std::max(0.f, 1.0f - p.x);
        if (m.part == 2) {
            const float t = (float)std::fmod(age / 2.6 + (double)m.along, 1.0), side = (p.x - 1.02f) * 9;
            p = {1.02f + side * 0.75f * t, -0.40f - 0.95f * t + 0.9f * t * t};
        } else {
            p.y += 0.055f * back * back * std::sin(w - 1.3f * back);
            if (m.part == 1)
                p.y += 0.05f * std::sin(w + 1), p.x += 0.03f * std::sin(w + 1);
        }
        p.x += 0.10f * std::sin(turning(now, 13));
        break;
    }
    case Heart: {
        const float t = (float)std::fmod(age, 1.25), beat = std::exp(-10 * t) * std::sin(18 * t) * 0.6f + (t > 0.28f ? 0.6f * std::exp(-10 * (t - 0.28f)) * std::sin(18 * (t - 0.28f)) : 0.f);
        p.x *= 1 + 0.22f * beat, p.y *= 1 + 0.22f * beat;
        break;
    }
    case Medusa: {
        const float t = (float)std::fmod(age / 3.2, 1.0), shut = t < 0.3f ? smoothstep(t / 0.3f) : smoothstep(1 - (t - 0.3f) / 0.7f);
        if (m.part == 1)
            p.x += 0.13f * m.along * std::sin(turning(now, 3.2) - 3.4f * m.along + 2 * p.x);
        p.x *= 1 - 0.16f * shut, p.y = p.y * (1 + 0.05f * shut) - 0.05f * shut;
        break;
    }
    case Star:
    case Galaxy: {
        const float a = m_what == Galaxy ? turning(now, 34) : 0.16f * std::sin(turning(now, 9));
        p = {p.x * std::cos(a) - p.y * std::sin(a), (p.x * std::sin(a) + p.y * std::cos(a)) * (m_what == Galaxy ? 0.62f : 1.f)};
        if (m_what == Galaxy)
            p.x *= 1.45f;
        break;
    }
    case Tree:
        p.x += 0.02f * (0.9f - p.y) * std::sin(turning(now, 6.5));
        break;
    case Wave:
        p.y += 0.20f * std::sin(5.5f * m.along - turning(now, 4.2) + 0.7f * (float)m.part) + 0.07f * std::sin(11 * m.along + turning(now, 7.1));
        break;
    case Ring: {
        const float tilt = 0.42f + 0.16f * std::sin(turning(now, 15));
        if (m.part == 0) {
            const float a = 2 * kPi * m.along + turning(now, 11), lean = -0.38f;
            const Point q{1.12f * std::cos(a), 1.12f * std::sin(a) * tilt * 0.55f};
            p = {q.x * std::cos(lean) - q.y * std::sin(lean), q.x * std::sin(lean) + q.y * std::cos(lean)};
        }
        break;
    }
    case Burst: {
        const float t = clamp01((float)std::fmod(age, 5.2) / 5.2f - 0.10f * m.along), r = 1.15f * (1 - std::exp(-5 * t)) * (1 - 0.28f * m.along);
        p = {p.x * r * 1.25f, p.y * r + 0.55f * t * t};
        break;
    }
    case Note:
        p.y += 0.05f * std::sin(turning(now, 1.6) + (p.x > 0 ? 0.8f : 0.f)), p.x += 0.02f * std::sin(turning(now, 3.2));
        break;
    case Anchor: {
        const float a = 0.10f * std::sin(turning(now, 7));
        p = {p.x * std::cos(a) - (p.y + 0.8f) * std::sin(a), p.x * std::sin(a) + (p.y + 0.8f) * std::cos(a) - 0.8f};
        break;
    }
    default: break;
    }
    return {m_place.x + m_place.w / 2 + p.x * h, m_place.y + m_place.h / 2 + p.y * h};
}

void Smack::live(double now, float dt)
{
    dt = std::min(dt, 0.05f);
    const Point mid{m_room.x + m_room.w / 2, m_room.y + m_room.h / 2};
    for (size_t i = 0; i < m_all.size(); i++) {
        One &o = m_all[i];
        const uint32_t own = 21000 + 2 * (uint32_t)i;
        Point to, fast{0, 0};
        const bool has = o.mark >= 0 && o.mark < (int)m_marks.size();
        if (has) {
            const Mark &m = m_marks[(size_t)o.mark];
            to = now_at(m, now);
            const Point next = now_at(m, now + 0.05);
            fast = {(next.x - to.x) / 0.05f, (next.y - to.y) / 0.05f};
            if (std::hypot(fast.x, fast.y) > 900)      /* (it has begun anew) */
                fast = {0, 0};
            o.to = m.color;
        } else {                            /* about, some way off */
            const float w = 2 * kPi * o.own + (float)std::fmod(now * 0.05, 2.0 * kPi), r = 0.40f + 0.16f * o.z;
            to = {mid.x + m_room.w * (r * std::cos(w) + 0.05f * drift(now * 0.11, own)), mid.y + m_room.h * (r * std::sin(w) + 0.05f * drift(now * 0.13, own + 1))};
            o.to = 0;
        }
        const float dx = to.x - o.at.x, dy = to.y - o.at.y, far = std::max(0.01f, std::hypot(dx, dy));
        /* it beats its way there: hard while it is far, and holds its place with small ones */
        const float haste = clamp01(far / 190), pace = 0.55f + 1.5f * haste;
        o.beat = (float)std::fmod(o.beat + dt * pace * (0.85f + 0.3f * o.own), 1.0);
        const float push = o.beat < 0.32f ? std::sin(kPi * o.beat / 0.32f) : 0;
        const float want = std::min(760.f, 5.2f * far) * (0.42f + 1.9f * push);
        const Point v{fast.x + dx / far * want, fast.y + dy / far * want};
        const float k = 1 - std::exp(-(2.6f + 3.2f * push) * dt);
        o.v.x += (v.x - o.v.x) * k, o.v.y += (v.y - o.v.y) * k;
        o.at.x += (o.v.x + 5 * drift(now * 0.6, own)) * dt, o.at.y += (o.v.y + 5 * drift(now * 0.5, own + 1)) * dt;
        /* its top goes first; at rest it stands */
        const float s = std::hypot(o.v.x, o.v.y), lean = clamp01((s - 20) / 160);
        const Point top{0.12f * drift(now * 0.4, own + 1) + lean * o.v.x / std::max(1.f, s), -(1 - lean) + lean * o.v.y / std::max(1.f, s)};
        o.up.x += (top.x - o.up.x) * (1 - std::exp(-5 * dt)), o.up.y += (top.y - o.up.y) * (1 - std::exp(-5 * dt));
        const float l = std::max(0.05f, std::hypot(o.up.x, o.up.y));
        o.up = {o.up.x / l, o.up.y / l};
    }
}

void Smack::draw(double now, float strength, uint32_t light)
{
    if (strength <= 0.01f)
        return;
    m_bodies.clear(), m_light.clear();
    const float ease = 1 - std::exp(-2.2f / 60);
    for (size_t i = 0; i < m_all.size(); i++) {
        One &o = m_all[i];
        const uint32_t want = o.to ? o.to : light;
        o.color = blend(o.color, want, ease);
        const bool has = o.mark >= 0;
        const float shut = o.beat < 0.32f ? std::sin(kPi / 2 * o.beat / 0.32f) : 0.5f + 0.5f * std::cos(kPi * (o.beat - 0.32f) / 0.68f);
        const float r = o.size * (1 - 0.24f * shut), h = o.size * (0.95f + 0.22f * shut), a = strength * (has ? 1.f : 0.45f);
        const Point up = o.up, side{-up.y, up.x};
        const auto in = [&](float x, float y) { return Point{o.at.x + side.x * x + up.x * y, o.at.y + side.y * x + up.y * y}; };
        const uint32_t pale = blend(o.color, 0xffffffffu, 0.55f), deep = blend(o.color, 0xff000000u, 0.45f);
        const float w = turning(now, 2.1) + 6 * o.own;
        for (int k = -1; k < 2; k++) {      /* what hangs from it */
            Inked p[4];
            for (int j = 0; j < 4; j++) {
                const Point q = in((float)k * r * (0.66f - 0.08f * (float)j) + 0.24f * o.size * (float)j / 3 * std::sin(w - 1.1f * (float)j + (float)k), -0.72f * o.size * (float)j);
                p[j] = {q.x - o.v.x * 0.012f * (float)j, q.y - o.v.y * 0.012f * (float)j, std::max(0.8f, 0.17f * o.size * (1 - 0.22f * (float)j)), alpha(k ? o.color : pale, a * (0.8f - 0.2f * (float)j))};
            }
            m_bodies.line(p, 4);
        }
        Point q[12];
        Inked e[10];
        int n = 0;
        for (int j = 0; j <= 9; j++) {
            const float t = kPi * (float)j / 9;
            q[n] = in(-r * std::cos(t), h * std::pow(std::max(0.f, std::sin(t)), 0.85f));
            e[n] = {q[n].x, q[n].y, std::max(0.9f, 0.15f * o.size), alpha(pale, 0.95f * a)}, n++;
        }
        q[n++] = in(0.35f * r, -0.10f * h), q[n++] = in(-0.35f * r, -0.10f * h);
        m_bodies.shape(q, n, in(0, 0.35f * h), alpha(blend(o.color, 0xffffffffu, 0.15f), 0.72f * a), alpha(deep, 0.62f * a));
        m_bodies.line(e, 10);
        const float glow = (has ? 0.42f : 0.20f) + 0.25f * shut;
        m_light.glow(in(0, 0.35f * h), 3.1f * o.size, 3.1f * o.size, alpha(o.color, glow * a));
    }
    gfx::push_light();
    m_light.draw();
    gfx::pop_light();
    m_bodies.draw();
}

} // namespace ui
