/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: Movies left alone (ui/adrift.h). This is the golden one, TheUnwelcomed's design as
 * the other is, on the night of a premiere: its bell is glass with the name laid round it, and
 * turns; its tentacles are strips of tickets. Those are blank to begin with. The pictures that were
 * on the screen come down onto some of them; and each beat of its bell sends a light down the strips
 * that prints a few more, with a film, a show or a station of the library by turns. The lowest of a
 * strip is torn off and goes into the console, which throws up what it is for; the strip runs on,
 * and a blank one comes out of the bell. Plain tickets drift about; a ring of light turns them to
 * gold, and what is gold wakes and swims away.
 */
#include "app/i18n.h"
#include "gfx/gfx_vector.h"
#include "ui/adrift_stage.h"
#include "ui/screen.h"
#include "ui/sign.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {
namespace adrift {

using namespace jelly;

namespace {

constexpr uint32_t kGold = 0xffe2ab3bu, kLite = 0xfff6d172u, kPale = 0xfffff0b4u, kInk = 0xff2b0d08u;

uint32_t mixed(uint32_t a, uint32_t b, float t) { return gfx::mesh_mix(a, b, clamp01(t)); }

/* Points and triangles on their way to the renderer, which takes so many at a time. */
class Sheet {
public:
    ~Sheet() { flush(); }
    void room(size_t points) { if (m_p.size() + points > 2000) flush(); }
    int add(gfx::Point at, uint32_t c)
    {
        m_p.push_back({at.x, at.y, c});
        return (int)m_p.size() - 1;
    }
    void quad(int a, int b, int c, int d)        /* round it */
    {
        for (const int i : {a, b, c, a, c, d})
            m_t.push_back((uint16_t)i);
    }
    void flush()
    {
        if (!m_t.empty())
            gfx::surface(m_p.data(), (int)m_p.size(), m_t.data(), (int)m_t.size());
        m_p.clear(), m_t.clear();
    }

private:
    std::vector<gfx::Tinted> m_p;
    std::vector<uint16_t> m_t;
};

/* --- the name round its bell ------------------------------------------------------------------------ */

class BellName : public OnBell {
public:
    BellName(const char *upper, const char *lower)
    {
        const char *const text[2] = {upper, lower};
        for (int r = 0; r < 2; r++) {
            float x = 0;
            for (const char *c = text[r]; *c; c++) {
                float wide = 0;
                for (const auto &stroke : Sign::strokes(*c, &wide))
                    lay(m_row[r], stroke, x);
                x += wide + kGap;
            }
            m_row[r].wide = std::max(1.f, x - kGap);
        }
        /* how far down the bell (0..1, as Body has it) a height over its rim is */
        for (int i = 0, k = 0; i <= kSteps; i++) {
            const float high = 1 - (float)i / kSteps;
            while (k < 400 && height((float)k / 400) > high)
                k++;
            m_down[i] = (float)k / 400;
        }
    }

    void draw(const View &view, const Body &body, bool near, float light, double now) const override
    {
        const float front = std::atan2(dot(body.b, view.eye), dot(body.a, view.eye));
        const float across = dot(body.b * std::cos(front) - body.a * std::sin(front), view.right) > 0 ? 1.f : -1.f;
        /* it turns with the bell, but lingers with a name in front */
        float turn = std::remainder(body.spin - front, kPi);
        turn = kPi / 2 * std::pow(std::fabs(turn) * 2 / kPi, 4.6f) * (turn < 0 ? -1.f : 1.f);
        const gfx::Point heart = view(body.at + body.up * (0.45f * kTall * body.unit));
        const float half = kWide / 2 * view.near(body.at) * body.unit, sweep = 1.9f * (float)std::fmod(now / 6.5, 1.0) - 0.95f;
        std::vector<Cut> cuts;
        for (int copy = 0; copy < 2; copy++)
            for (const Row &row : m_row) {
                const float top = &row == m_row ? 0.86f : 0.415f, foot = &row == m_row ? 0.525f : 0.08f, each = 2.36f / row.wide;
                const auto at = [&](float x, float y) {
                    const float angle = front + turn + kPi * (float)copy + across * (x - row.wide / 2) * each;
                    return view(body.bell(down(top + (foot - top) * y / 6), angle - body.spin));
                };
                for (const Place &p : row.places) {
                    const float f = std::cos(turn + kPi * (float)copy + across * (p.x - row.wide / 2) * each);
                    Cut c;
                    c.begins = p.begins;
                    c.seen = near ? smoothstep((f - 0.05f) / 0.17f) : smoothstep((-f - 0.05f) / 0.17f);
                    if (c.seen > 0) {
                        const gfx::Point a = at(p.x + (p.nx + p.ex) * kHalf, p.y + (p.ny + p.ey) * kHalf), b = at(p.x + (p.ex - p.nx) * kHalf, p.y + (p.ey - p.ny) * kHalf);
                        c.mid = {(a.x + b.x) / 2, (a.y + b.y) / 2}, c.side = {(a.x - b.x) / 2, (a.y - b.y) / 2};
                        const float d = ((c.mid.x - heart.x) * 0.8f + (c.mid.y - heart.y) * 0.6f) / half - sweep;
                        c.shine = std::exp(-d * d * 26);
                    }
                    cuts.push_back(c);
                }
            }
        gfx::push_plain();
        if (!near) {
            layer(cuts, 0.86f, [&](const Cut &) { return 0xffb9822au; }, 0.17f);
        } else {        /* a bright edge, a dark line inside it, and the gold */
            layer(cuts, 1, [&](const Cut &c) { return mixed(kLite, kPale, c.shine); }, 1);
            layer(cuts, 0.83f, [&](const Cut &) { return kInk; }, 1);
            layer(cuts, 0.64f, [&](const Cut &c) { return mixed(mixed(0xffc98e2cu, kGold, 0.35f + 0.65f * light), 0xfffffbe4u, 0.9f * c.shine); }, 1);
        }
        gfx::pop_plain();
    }

private:
    static constexpr int kSteps = 40;
    static constexpr float kHalf = 0.70f, kGap = 2.35f;      /* half as thick as a stroke is, on the letters' grid; from one to the next */
    struct Place {                               /* a cut across a stroke: its middle, the way to one side, and out of its end */
        float x, y, nx, ny, ex, ey;
        bool begins;
    };
    struct Row {
        std::vector<Place> places;
        float wide = 1;
    };
    struct Cut {
        gfx::Point mid, side;
        float seen = 0, shine = 0;
        bool begins = false;
    };

    static float height(float v)
    {
        const float u = 1 - v;
        return u * u * u + 3 * u * u * v + 3 * u * v * v * 118 / kTall;
    }
    float down(float high) const
    {
        const float k = clamp01(1 - high) * kSteps;
        const int i = std::min(kSteps - 1, (int)k);
        return m_down[i] + (m_down[i + 1] - m_down[i]) * (k - (float)i);
    }

    static void lay(Row &row, const std::vector<gfx::Point> &p, float x)
    {
        const int n = (int)p.size();
        const auto way = [&](int i) {
            const float dx = p[(size_t)i + 1].x - p[(size_t)i].x, dy = p[(size_t)i + 1].y - p[(size_t)i].y, l = std::max(1e-3f, std::hypot(dx, dy));
            return gfx::Point{dx / l, dy / l};
        };
        for (int i = 0; i < n && n > 1; i++) {
            const gfx::Point in = way(std::max(0, i - 1)), out = way(std::min(n - 2, i));
            gfx::Point m{-(in.y + out.y), in.x + out.x};
            const float l = std::max(1e-3f, std::hypot(m.x, m.y)), wide = 1 / std::max(0.5f, (m.x * -out.y + m.y * out.x) / l);
            Place o{x + p[(size_t)i].x, p[(size_t)i].y, m.x / l * wide, m.y / l * wide, 0, 0, i == 0};
            if (i == 0)
                o.ex = -out.x, o.ey = -out.y;
            if (i == n - 1)
                o.ex = in.x, o.ey = in.y;
            row.places.push_back(o);
            if (i + 1 < n) {                     /* the bell is round: a long stroke goes along with it */
                const float far = std::hypot(p[(size_t)i + 1].x - p[(size_t)i].x, p[(size_t)i + 1].y - p[(size_t)i].y);
                const int parts = (int)std::ceil(far / 1.1f);
                for (int k = 1; k < parts; k++) {
                    const float t = (float)k / (float)parts;
                    row.places.push_back({x + p[(size_t)i].x + (p[(size_t)i + 1].x - p[(size_t)i].x) * t, p[(size_t)i].y + (p[(size_t)i + 1].y - p[(size_t)i].y) * t, -out.y, out.x, 0, 0, false});
                }
            }
        }
    }

    template <class Colour> static void layer(const std::vector<Cut> &cuts, float wide, const Colour &colour, float strength)
    {
        Sheet sheet;
        int before = -1;
        for (const Cut &c : cuts) {
            if (c.seen <= 0) {
                before = -1;
                continue;
            }
            /* (one that is seen nearly from its edge is no thinner than a pixel, but fainter) */
            const float real = std::max(0.05f, std::hypot(c.side.x, c.side.y)), half = std::max(real, 1.25f / wide), soft = 0.9f / half;
            const gfx::Point side{c.side.x * half / real, c.side.y * half / real};
            if (c.begins || before < 0) {
                sheet.room(4 * 60);
                before = -1;
            }
            const uint32_t col = alpha(colour(c), strength * c.seen * real / half), none = col & 0xffffffu;
            const auto put = [&](float t, uint32_t k) { return sheet.add({c.mid.x + side.x * t, c.mid.y + side.y * t}, k); };
            const int now = put(-wide - soft / 2, none);
            put(-wide + soft / 2, col), put(wide - soft / 2, col), put(wide + soft / 2, none);
            if (before >= 0)
                for (int k = 0; k < 3; k++)
                    sheet.quad(before + k, before + k + 1, now + k + 1, now + k);
            before = now;
        }
    }

    Row m_row[2];
    float m_down[kSteps + 1];
};

/* --- the night of a premiere ----------------------------------------------------------------------- */

float hash(uint32_t k)
{
    k ^= k >> 15, k *= 0x2c1b3c6du, k ^= k >> 12, k *= 0x297a2d39u, k ^= k >> 15;
    return (float)(k & 0xffff) / 65536.f;
}

/* A palm, all of it black against the sky. */
void palm(gfx::Drawing &d, float x, float y, float high, float lean, uint32_t own, uint32_t c)
{
    gfx::Inked trunk[14];
    const gfx::Point crown{x + lean * high, y - high};
    for (int i = 0; i < 14; i++) {
        const float t = (float)i / 13;
        trunk[i] = {x + lean * high * t * t, y - high * t, high * (0.052f - 0.024f * t) * (1 + (i % 2 ? 0.10f : 0.f)), c};
    }
    d.line(trunk, 14);
    constexpr int kFronds = 11, kLong = 16;
    for (int k = 0; k < kFronds; k++) {
        const float way = -kPi * (1.12f - 1.24f * ((float)k + 0.3f * hash(own + (uint32_t)k)) / (kFronds - 1)), l = high * (0.36f + 0.10f * hash(own + 20 + (uint32_t)k)), falls = 0.62f + 0.25f * hash(own + 40 + (uint32_t)k);
        const auto at = [&](float t) { return gfx::Point{crown.x + l * t * std::cos(way), crown.y + l * t * std::sin(way) + falls * l * t * t}; };
        /* its rib, and the leaves on both sides of it */
        gfx::Inked rib[kLong + 1];
        gfx::Tinted p[4 * (kLong + 1)];
        uint16_t tri[12 * kLong];
        int m = 0;
        for (int i = 0; i <= kLong; i++) {
            const float t = (float)i / kLong;
            const gfx::Point q = at(t), a = at(std::max(0.f, t - 0.03f)), b = at(std::min(1.f, t + 0.03f));
            const float dx = b.x - a.x, dy = b.y - a.y, n = std::max(1e-3f, std::hypot(dx, dy)), ux = dx / n, uy = dy / n;
            const float leaf = l * 0.21f * std::pow(std::sin(kPi * std::min(1.f, 0.12f + 0.86f * t)), 0.7f) * (i % 2 ? 0.30f : 1.f);
            rib[i] = {q.x, q.y, high * 0.014f * (1 - 0.6f * t), c};
            /* they point on along it, and hang */
            p[4 * i] = {q.x, q.y, c}, p[4 * i + 1] = {q.x + leaf * (0.45f * ux - 0.80f * uy), q.y + leaf * (0.45f * uy + 0.80f * ux + 0.25f), c};
            p[4 * i + 2] = {q.x, q.y, c}, p[4 * i + 3] = {q.x + leaf * (0.45f * ux + 0.65f * uy), q.y + leaf * (0.45f * uy - 0.65f * ux + 0.25f), c};
            if (i)
                for (const int s : {0, 2}) {
                    const int o = 4 * (i - 1) + s, e = 4 * i + s;
                    for (const int v : {o, e, o + 1, e, e + 1, o + 1})
                        tri[m++] = (uint16_t)v;
                }
        }
        d.surface(p, 4 * (kLong + 1), tri, m);
        d.line(rib, kLong + 1);
    }
}

class Night {
public:
    /* star: where the searchlights look for somebody; aside: how far the viewer stands from the middle, -1..1. */
    void draw(double now, float dt, gfx::Point star, float aside, float a)
    {
        gfx::push_plain();
        /* the sky, the colour of an old curtain, warm over the hills */
        static const struct {
            float y;
            uint32_t c;
        } kSky[5] = {{0, 0xff100207u}, {380, 0xff1f060eu}, {700, 0xff380c14u}, {930, 0xff571a17u}, {1080, 0xff5e2016u}};
        Sheet sky;
        for (int i = 0; i < 5; i++) {
            const int k = sky.add({0, kSky[i].y}, alpha(kSky[i].c, a));
            sky.add({gfx::W, kSky[i].y}, alpha(kSky[i].c, a));
            if (i)
                sky.quad(k - 2, k - 1, k + 1, k);
        }
        sky.flush();
        gfx::glow({gfx::W / 2, 1050}, 1350, 430, alpha(0xffc65f22u, 0.34f * a));
        /* flash bulbs, far away */
        for (int i = 0; i < 22; i++) {
            const float on = std::pow(std::max(0.f, drift(now * 0.42, 1850 + (uint32_t)i)), 5.f) * a, x = gfx::W * hash(71 + (uint32_t)i), y = 40 + 760 * hash(171 + (uint32_t)i) * hash(271 + (uint32_t)i), r = 6 + 9 * hash(371 + (uint32_t)i);
            if (on < 0.02f)
                continue;
            const gfx::Inked h[3] = {{x - r, y, 0.4f, alpha(kLite, 0)}, {x, y, 1.8f, alpha(kPale, on)}, {x + r, y, 0.4f, alpha(kLite, 0)}}, v[3] = {{x, y - 1.4f * r, 0.4f, alpha(kLite, 0)}, {x, y, 1.8f, alpha(kPale, on)}, {x, y + 1.4f * r, 0.4f, alpha(kLite, 0)}};
            gfx::line(h, 3), gfx::line(v, 3);
        }
        /* the searchlights: they go after her, not quite as fast as she swims, and look about between */
        static const float kFoot[3] = {262, 1676, 1010}, kStrong[3] = {0.42f, 0.42f, 0.15f};
        for (int k = 0; k < 3; k++) {
            const float at = std::atan2(star.x - kFoot[k], 1012 - star.y), about = (k == 0 ? 0.24f : k == 1 ? -0.27f : 0.02f) + 0.24f * drift(now * 0.09, 1884 + (uint32_t)k);
            const float follows = k == 2 ? 0.25f : smoothstep(0.62f + 0.9f * drift(now * 0.05, 1887 + (uint32_t)k));
            const float to = std::max(-0.95f, std::min(0.95f, about + (at - about) * follows + 0.03f * drift(now * 0.35, 1890 + (uint32_t)k)));
            if (!m_lit)
                m_way[k] = about;
            m_speed[k] += ((to - m_way[k]) * 2.6f - m_speed[k] * 2.7f) * std::min(dt, 0.05f);
            m_way[k] += m_speed[k] * std::min(dt, 0.05f);
        }
        m_lit = true;
        gfx::push_light();
        for (int k = 0; k < 3; k++)
            beam({kFoot[k] - 34 * aside, 1012}, m_way[k], kStrong[k] * (0.94f + 0.06f * drift(now * 1.3, 1880 + (uint32_t)k)) * a);
        gfx::pop_light();
        /* hills, and palms on them */
        if (!m_far.good() || m_far.empty()) {
            m_far.clear(), m_near.clear();
            hill(m_far, 945, 44, 0.0031f, 0.4f, 0xff2a0910u);
            static const float kFar[5][3] = {{468, 128, 0.10f}, {742, 104, -0.12f}, {1188, 110, 0.10f}, {1392, 134, -0.08f}, {1010, 88, 0.05f}};
            for (int i = 0; i < 5; i++)
                palm(m_far, kFar[i][0], 975, kFar[i][1], kFar[i][2], 600 + 97 * (uint32_t)i, 0xff24080eu);
            hill(m_near, 1024, 26, 0.0044f, 2.1f, 0xff0b0205u);
            static const float kNear[9][3] = {{70, 232, 0.16f}, {150, 168, -0.14f}, {214, 286, 0.05f}, {330, 190, -0.12f}, {1560, 196, 0.12f}, {1712, 272, -0.07f}, {1786, 176, 0.16f}, {1868, 238, -0.13f}, {1636, 146, -0.05f}};
            for (int i = 0; i < 9; i++)
                palm(m_near, kNear[i][0], 1040, kNear[i][1], kNear[i][2], 900 + 97 * (uint32_t)i, 0xff0b0205u);
        }
        m_far.draw(-20 * aside, 0, a);
        gfx::glow({gfx::W / 2, 1040}, 1200, 150, alpha(0xffc65f22u, 0.16f * a));
        m_near.draw(-46 * aside, 0, a);
        gfx::pop_plain();
    }

private:
    static void beam(gfx::Point foot, float lean, float a)
    {
        constexpr int kLong = 11, kAcross = 8;
        const float dx = std::sin(lean), dy = -std::cos(lean);
        gfx::Tinted p[(kLong + 1) * (kAcross + 1)];
        uint16_t t[6 * kLong * kAcross];
        int m = 0;
        for (int j = 0; j <= kLong; j++) {
            const float v = (float)j / kLong, d = 1420 * v, half = 15 + 0.108f * d;
            for (int i = 0; i <= kAcross; i++) {
                const float u = 2 * (float)i / kAcross - 1, part = std::pow(1 - u * u, 1.25f) * (1 - v) * (1 - 0.35f * v);
                p[j * (kAcross + 1) + i] = {foot.x + dx * d - dy * u * half, foot.y + dy * d + dx * u * half, alpha(mixed(0xffffe9b6u, 0xffe8a35au, 1.2f * v), a * part)};
            }
        }
        for (int j = 0; j < kLong; j++)
            for (int i = 0; i < kAcross; i++) {
                const int o = j * (kAcross + 1) + i, n = o + kAcross + 1;
                for (const int e : {o, o + 1, n, o + 1, n + 1, n})
                    t[m++] = (uint16_t)e;
            }
        gfx::surface(p, (kLong + 1) * (kAcross + 1), t, m);
        gfx::glow(foot, 120, 70, alpha(0xffffe2a0u, 0.9f * a));
    }
    static void hill(gfx::Drawing &d, float y, float high, float often, float from, uint32_t c)
    {
        gfx::Point p[41];
        for (int i = 0; i <= 40; i++) {
            const float x = -140 + 55 * (float)i;
            p[i] = {x, y - high * (0.5f + 0.32f * std::sin(x * often + from) + 0.18f * std::sin(x * often * 2.7f + 3 * from))};
        }
        d.below(p, 41, gfx::H + 30, c, c);
    }
    gfx::Drawing m_far, m_near;
    float m_way[3] = {}, m_speed[3] = {};
    bool m_lit = false;
};

/* --- gold dust ------------------------------------------------------------------------------------- */

/* What comes off a ticket: it tumbles, and sinks. */
class Crumbs {
public:
    void put(Stage &s, Vec at, int n, float wide, float fast, Vec along = {})
    {
        for (; n > 0 && m_all.size() < 240; n--) {
            One o;
            o.at = at + Vec{s.between(-wide, wide), s.between(-wide, wide), s.between(-wide, wide)};
            o.speed = along + Vec{s.between(-fast, fast), s.between(-0.6f * fast, fast), s.between(-fast, fast)};
            o.size = s.between(0.35f, 1.0f), o.turn = s.between(0, 6), o.spin = s.between(-5, 5);
            o.left = o.all = s.between(0.9f, 2.4f);
            m_all.push_back(o);
        }
    }
    void live(float dt)
    {
        for (One &o : m_all) {
            o.left -= dt;
            o.speed = o.speed * std::exp(-1.7f * dt);
            o.speed.y -= 11 * dt;
            o.at = o.at + o.speed * dt;
            o.turn += o.spin * dt;
        }
        m_all.erase(std::remove_if(m_all.begin(), m_all.end(), [](const One &o) { return o.left <= 0; }), m_all.end());
    }
    void draw(const Stage &s) const
    {
        Sheet sheet;
        gfx::push_plain();
        for (const One &o : m_all) {
            const gfx::Point p = s.view(o.at);
            const float r = o.size * s.view.near(o.at), flat = std::cos(1.7f * o.turn), x = std::cos(o.turn), y = std::sin(o.turn);
            const uint32_t c = alpha(mixed(kGold, 0xfffffbe4u, flat * flat), s.here * std::min(1.f, 1.6f * o.left / o.all));
            sheet.room(4);
            const int a = sheet.add({p.x + x * r * flat, p.y + y * r * flat}, c);
            sheet.add({p.x - y * r, p.y + x * r}, c), sheet.add({p.x - x * r * flat, p.y - y * r * flat}, c), sheet.add({p.x + y * r, p.y - x * r}, c);
            sheet.quad(a, a + 1, a + 2, a + 3);
        }
        sheet.flush();
        gfx::pop_plain();
    }

private:
    struct One {
        Vec at, speed;
        float size, turn, spin, left, all;
    };
    std::vector<One> m_all;
};

/* --- the golden one -------------------------------------------------------------------------------- */

class GoldenScene : public Scene {
public:
    const gfx::Tone *tone() const override
    {
        static const gfx::Tone kTone = [] {
            gfx::Tone t;
            t.plain = false;
            t.dark = 0x170409, t.light = 0xfff1d6;
            t.accent = t.life = t.bad = t.good = 0xe2ab3b, t.warm = 0xf6d172;
            return t;
        }();
        return &kTone;
    }
    bool ground(const Stage &s) override
    {
        m_night.draw(s.now, s.dt / 0.62f, s.view(s.jelly.at() + s.jelly.up() * 10), s.view.eye.x * 8, s.here);
        return true;
    }

    void begin(Stage &s) override
    {
        s.size = 4.35f;
        /* What was on the screen goes to a ticket each, here and there on the strips; all of them are
         * blank yet. */
        for (size_t i = 0; i < s.cards.size(); i++) {
            Card &c = s.cards[i];
            const float ratio = c.pic.r.h > 0 ? c.pic.r.w / c.pic.r.h : 0.67f;
            c.w = ratio > 1.2f ? 45.f : 29.f, c.h = c.w / ratio;
            c.own = 100 + 16 * (uint32_t)i;
            c.led = true;
            c.at = s.from_screen(c.pic.r.x + c.pic.r.w / 2, c.pic.r.y + c.pic.r.h / 2);
            c.lifts = s.now + 0.2 + 0.5 * (double)(c.pic.r.x / gfx::W) + s.between(0, 0.4f);
            for (int tries = 0; tries < 60; tries++) {
                Slot &o = m_slot[(i * 3 + (size_t)tries) % kStrips][1 + std::min(kTickets - 2, (int)(s.chance() * (kTickets - 1)))];
                if (o.card >= 0)
                    continue;
                o.card = (int)i, o.flies = 0.2 + 0.24 * (double)i;
                break;
            }
        }
        for (int k = 0; k < kStrips; k++)
            s.jelly.hang(kRope[k], kLong, 0.40f);
        /* and plain ones that drift about, for the rings to find */
        for (int i = 0; i < kSmall; i++) {
            Small o;
            o.little.card = s.cards.size();
            o.little.own = 5400 + 40 * (uint32_t)i;
            Card c;
            c.gold = 0;
            c.pic.r = {0, 0, 300, 135}, c.pic.radius = 16;
            c.led = true;
            c.own = 1900 + 8 * (uint32_t)i;
            c.lifts = s.now + 1.4 + 0.3 * i;
            s.cards.push_back(c);
            settle(s, o, s.between(-105, 100));
            m_small.push_back(o);
        }
        comes_up(s);
    }

    void live(Stage &s) override
    {
        const float dt = s.dt / 0.62f;
        m_for += dt;
        swim(s, dt);
        const bool beats = s.watch_beat();
        if (beats && m_there && s.beats % 2 == 0)
            s.rings.push_back({s.jelly.at() - s.jelly.up() * 4, 30});
        if (beats)
            beat(s);
        for (float &w : m_wave)
            w += 105 * s.dt;
        for (Small &o : m_small)
            live_small(s, o);
        s.drift_rings();
        const float spin = s.jelly.spin(), turned = s.dt > 0 ? std::remainder(spin - m_spin, 2 * kPi) / s.dt : 0;
        m_spin = spin;
        m_turns = ease(m_turns, turned, 2.2f, s.dt);
        for (int k = 0; k < kStrips; k++) {
            m_feed[k] = std::max(0.f, m_feed[k] - 0.7f * dt);
            lay(s, k);
            for (int f = 0; f < kTickets; f++) {
                Slot &o = m_slot[k][f];
                o.lit = std::max(0.f, o.lit - 1.1f * dt);
                if (o.prints) {              /* the light of a beat is there: it is printed, from its top down */
                    if (o.in <= 0 && m_wave[o.wave] >= middle(k, f) - kEach / 2)
                        m_dust.put(s, on(m_strip[k], middle(k, f)), 3, 4, 14);
                    if (o.in > 0 || m_wave[o.wave] >= middle(k, f) - kEach / 2)
                        o.in = std::min(1.f, o.in + dt / 0.75f);
                    o.prints = o.in < 1;
                } else {
                    fly(s, k, f, dt);
                }
            }
        }
        for (Card &c : s.cards)
            c.lit = std::max(0.f, c.lit - 0.9f * s.dt);
        show(s);
        m_dust.live(s.dt);
    }

    void draw(const Stage &s) override
    {
        s.motes(false);
        const gfx::Point heart = s.view(s.jelly.at() + s.jelly.up() * 18);
        gfx::glow(heart, 560, 520, alpha(kRed, 0.20f * s.here));
        gfx::glow(heart, 300, 280, alpha(kCore, 0.20f * s.here));
        s.draw_rings();
        for (const Small &o : m_small)
            if (s.how_near(s.cards[o.little.card].at) <= s.how_near(s.jelly.at()))
                draw_small(s, o);
        loose(s, false);
        strips(s, false);
        if (m_title >= 0 && m_light.open > 0)
            thrown(s, s.titles[(size_t)m_title]);
        else if (m_title >= 0 && !s.titles[(size_t)m_title].backdrop.empty())
            art::get(s.titles[(size_t)m_title].backdrop, 1920, 1080);        /* (it is on its way from the server by then) */
        gfx::push_opacity(s.here);
        s.jelly.draw_large(s.view, nullptr, 0, &m_name);
        gfx::pop_opacity();
        strips(s, true);
        loose(s, true);
        for (const Small &o : m_small)
            if (s.how_near(s.cards[o.little.card].at) > s.how_near(s.jelly.at()))
                draw_small(s, o);
        if (m_torn >= 0)
            draw_torn(s);
        m_dust.draw(s);
        s.motes(true);
    }

    std::string says(const Stage &) const override
    {
        int n = 0;
        for (const auto &strip : m_slot)
            for (const Slot &o : strip)
                n += o.in > 0;
        char c[8], all[8];
        std::snprintf(c, sizeof c, "%02d", n), std::snprintf(all, sizeof all, "%d", kStrips * kTickets);
        return T("billetter trykt") + std::string(" : ") + c + T(" av ") + all;
    }
    int offers() const override { return m_step == Shows && m_light.open >= 0.8f ? m_title : -1; }
    void end(Stage &s) override
    {
        for (const auto &strip : m_slot)
            for (const Slot &o : strip)
                if (o.card >= 0 && s.cards[(size_t)o.card].home)
                    s.cards[(size_t)o.card].faint = 1;
        m_ends = true;
    }

private:
    static constexpr int kStrips = 5, kTickets = 9, kSmall = 7, kWaves = 4;
    static constexpr int kRope[kStrips] = {0, 2, 3, 5, 7};       /* the tentacles they hang instead of */
    static constexpr float kFirst = 4, kEach = 15.6f, kLong = 4 + 9 * 15.6f, kWideStrip = 11.4f, kPicture = 12.3f;
    static constexpr float kPart = 0.72f;        /* so much of a ticket's width is its picture */
    static constexpr int kDown = 48;             /* cuts along a strip's rope */
    static constexpr double kShown = 10;
    static constexpr Vec kProjector{72, -84, 24};
    enum Step { Waits, Comes, Tears, Goes, Shows, Closes } m_step = Waits;
    struct Slot {
        int card = -1;
        double flies = -1;         /* when its picture sets off from the screen, after the jellyfish is there; below 0: it does not */
        float way = 0;             /* 0 there .. 1 here */
        float in = 0;              /* so much of it is printed */
        bool prints = false;       /* it will be, by that beat's light */
        int wave = 0;
        float lit = 0;
        Vec from;
        float w = 0, h = 0, round = 0;         /* round: how far round her it still was, at the last picture */
    };
    struct Strip {
        Vec at[kDown + 1], side[kDown + 1], face[kDown + 1];
    };
    struct Small {
        Stage::Little little;
        bool awake = false, struck = false;      /* struck: a ring has reached it, and it turns to gold */
        float gilt = 0;
        Vec to;
    };

    static float smoother(float t) { t = clamp01(t); return t * t * t * (t * (6 * t - 15) + 10); }
    static float slow(float f) { return f * f * (3 - 2 * f); }

    /* Its way: long bows over the whole of the stage, its strips after it; and to one side, out of
     * the light, while there is a picture. */
    void swim(Stage &s, float dt)
    {
        const auto path = [](double u) {
            return Vec{106 * (float)std::sin(u) + 8 * drift(u * 0.6, 1860), 40 + 21 * (float)std::sin(1.5 * u + 0.9) + 5 * drift(u * 0.7, 1861), 46 * (float)std::sin(2 * u + 0.6) - 8};
        };
        if (!m_there) {
            if (comes(s, path(m_way), 0.5)) {
                m_there = true;
                m_since = s.now;
                s.jelly.box_to(kProjector, -0.35f);
            }
            return;
        }
        const bool aside = m_step != Waits;
        m_goes = ease(m_goes, aside ? 0.f : 1.f, 0.9f, dt);
        m_way += 0.21 * dt * m_goes;
        const Vec place{-90 + 7 * drift(s.t * 0.13, 952), 50 + 5 * drift(s.t * 0.11, 953), 6};
        s.jelly.lead(aside ? place : path(m_way), aside ? 66 : 74, 1.15f);
        Room wide = s.room;
        wide.left = -150, wide.right = 150, wide.low = -30, wide.high = 78;
        s.jelly.live(wide, s.t, s.dt);
    }

    /* A beat of its bell: a light sets off down the strips, and prints a few of the blank ones. */
    void beat(Stage &s)
    {
        m_beats = (m_beats + 1) % kWaves;
        m_wave[m_beats] = 0;
        if (!m_there || s.leaves)
            return;
        /* now and then it turns about itself with one, and its strips fly out */
        if (s.now > m_whirls && m_step != Tears && m_step != Goes) {
            if (m_whirls > 0)
                s.jelly.whirl((s.chance() < 0.5f ? 1.f : -1.f) * s.between(1.6f, 2.6f));
            m_whirls = s.now + s.between(12, 20);
        }
        int blank[kStrips * kTickets], n = 0;
        for (int k = 0; k < kStrips; k++)
            for (int f = 0; f < kTickets; f++)
                if (m_slot[k][f].card < 0 && m_feed[k] <= 0)
                    blank[n++] = k * kTickets + f;
        for (int left = 4 + (int)(s.chance() * 3); left > 0 && n > 0; left--) {
            /* (the lower ones a little sooner: those are the next to be torn off) */
            int i = std::min(n - 1, (int)(s.chance() * (float)n));
            const int other = std::min(n - 1, (int)(s.chance() * (float)n));
            i = blank[other] % kTickets > blank[i] % kTickets ? other : i;
            Slot &o = m_slot[blank[i] / kTickets][blank[i] % kTickets];
            blank[i] = blank[--n];
            o = Slot();
            o.card = fresh(s);
            o.prints = o.card >= 0;
            o.wave = m_beats;
        }
    }

    /* Where a strip hangs: down its rope, its face away from the jellyfish's middle; further down it
     * is behind what the bell does, and turns this way and that. */
    void lay(const Stage &s, int k)
    {
        Strip &f = m_strip[k];
        const Vec *rope = s.jelly.rope(kRope[k]);
        const Vec up = s.jelly.up();
        const float root = 2 * kPi * ((float)kRope[k] + 0.5f) / kTentacles + m_spin;
        Vec a = Vec{1, 0, 0} - up * up.x;
        a = size(a) > 0.05f ? unit(a) : Vec{0, 0, 1};
        const Vec b = cross(a, up);
        for (int i = 0; i <= kDown; i++) {
            const float t = (float)i / kDown, node = t * (kNodes - 1);
            f.at[i] = on_rope(rope, node);
            const Vec down = unit(on_rope(rope, std::min((float)(kNodes - 1), node + 0.4f)) - on_rope(rope, std::max(0.f, node - 0.4f)));
            const float angle = root - 0.6f * m_turns * t + (0.12f + 1.45f * t) * drift(s.t * 0.21 - t * 1.15, 960 + (uint32_t)k);
            const Vec out = a * std::cos(angle) + b * std::sin(angle);
            f.side[i] = unit(cross(out, down));
            f.face[i] = cross(down, f.side[i]);
        }
    }

    float middle(int k, int f) const { return kFirst + kEach * ((float)f + 0.5f - slow(m_feed[k])); }
    Vec on(const Strip &f, float down, Vec *side = nullptr, Vec *face = nullptr) const
    {
        const float at = within(down / kLong, 0, 1) * kDown;
        const int i = std::min(kDown - 1, (int)at);
        if (side)
            *side = f.side[i];
        if (face)
            *face = f.face[i];
        return mix(f.at[i], f.at[i + 1], at - (float)i);
    }
    static Vec seen(const Stage &s, Vec v) { return {dot(v, s.view.right), dot(v, s.view.up), dot(v, s.view.eye)}; }

    /* A picture that was on the screen: once round her, closer and closer, down onto its ticket. */
    void fly(Stage &s, int k, int f, float dt)
    {
        Slot &o = m_slot[k][f];
        if (o.card < 0 || o.flies < 0 || s.leaves || o.in >= 1)
            return;
        Card &c = s.cards[(size_t)o.card];
        if (c.off < 0.9f)
            return;
        Vec side, face;
        const Vec place = on(m_strip[k], middle(k, f), &side, &face), axis = s.jelly.at();
        if (!m_there || s.now < m_since + o.flies) {     /* it waits, and sways where it was */
            c.at = c.at + Vec{drift(s.t * 0.3, c.own), drift(s.t * 0.27, c.own + 1), 0.6f} * (5 * s.dt);
            c.yaw = ease(c.yaw, 0.30f * drift(s.t * 0.25, c.own + 2), 1.5f, s.dt), c.roll = ease(c.roll, 0.12f * drift(s.t * 0.22, c.own + 3), 1.5f, s.dt);
            return;
        }
        const Vec a = o.from - axis, b = place - axis;
        const float ra = std::max(46.f, std::hypot(a.x, a.z)), rb = std::hypot(b.x, b.z), wa = std::atan2(a.z, a.x), left = std::atan2(b.z, b.x) - wa;
        if (o.way <= 0) {
            o.from = c.at, o.w = c.w, o.h = c.h;
            o.round = std::remainder(left, 2 * kPi);
            o.round += std::fabs(o.round) < 1.2f ? (o.round < 0 ? 2 * kPi : -2 * kPi) : 0.f;        /* (the long way round, where the short one is none) */
        }
        o.round += std::remainder(left - o.round, 2 * kPi);
        o.way = std::min(1.f, o.way + dt / (2.4f + 0.36f * std::fabs(o.round)));
        const float e = smoother(o.way), swing = std::sin(kPi * e);
        const float w = wa + o.round * e, r = ra + (rb - ra) * std::pow(e, 0.85f) + 8 * swing;
        const Vec was = c.at, bow = axis + Vec{r * std::cos(w), a.y + (b.y - a.y) * e + 16 * swing, r * std::sin(w)};
        c.at = mix(o.from, bow, smoothstep(o.way / 0.34f));      /* (it may hang nearer to her than that bow begins) */
        const Vec goes = dt > 0 ? (c.at - was) * (1 / dt) : Vec();
        const float held = smoothstep((e - 0.55f) / 0.45f), small = smoothstep(1.08f * e);
        c.held = held;
        c.along = seen(s, side), c.upright = seen(s, cross(face, side));
        c.yaw = ease(c.yaw, within(0.010f * dot(goes, s.view.right), -0.9f, 0.9f), 5, dt), c.roll = ease(c.roll, within(-0.004f * dot(goes, s.view.right), -0.5f, 0.5f), 5, dt), c.pitch = ease(c.pitch, within(0.004f * goes.y, -0.5f, 0.5f), 5, dt);
        c.w = o.w + (kPart * kWideStrip - o.w) * small, c.h = o.h + (kPicture - o.h) * small;
        c.light = ease(c.light, 1, 3, s.dt);
        if (s.chance() < 14 * dt)
            m_dust.put(s, c.at, 1, 0.3f * c.w, 3, goes * 0.12f);
        if (o.way >= 1) {
            o.in = 1, o.lit = 1;
            c.faint = 0;
            s.jelly.tug(kRope[k], middle(k, f) / kLong, goes * 0.55f + Vec{0, -26, 0});
            m_dust.put(s, place, 9, 4, 20);
        }
    }

    /* The lowest ticket of a strip, torn off, into the console, and up. */
    void show(Stage &s)
    {
        s.place_light(m_light);
        const float dt = s.dt / 0.62f;
        const bool shut = m_step != Shows || s.leaves;
        m_light.open = clamp01(m_light.open + (shut ? -2.4f : m_for > 0.35f ? 0.95f : 0.f) * dt);
        s.jelly.light_box(m_step == Shows || m_light.open > 0 ? 1.f : 0.f);
        s.hush = ease(s.hush, m_step == Shows ? 1.f : 0.f, 2, dt);
        switch (m_step) {
        case Waits:
            if (m_there && m_for > m_wait && s.jelly.at().x < 0 && pick(s) >= 0)
                go(Comes);
            break;
        case Comes:                              /* she is on her way to where there is room beside her */
            if ((m_for > 1.2f && s.jelly.at().x < -58) || m_for > 6) {
                m_from = pick(s);
                m_title = m_from >= 0 ? s.cards[(size_t)m_slot[m_from][kTickets - 1].card].title : -1;
                go(m_from >= 0 ? Tears : Waits);
            }
            break;
        case Tears: {
            Slot &o = m_slot[m_from][kTickets - 1];
            o.lit = std::max(o.lit, 0.55f + 0.45f * std::sin(30 * m_for));
            if (m_for < 0.8f)
                break;
            m_torn = o.card;
            Card &c = s.cards[(size_t)m_torn];
            Vec side, face;
            c.at = m_began = on(m_strip[m_from], middle(m_from, kTickets - 1), &side, &face);
            m_side = seen(s, side), m_upright = seen(s, cross(face, side));
            c.held = 1;
            c.faint = 1, c.light = 1, c.lit = 0.6f;
            c.home = false;                      /* (its place on the screen is no longer its own) */
            c.off = 1;
            /* the strip lets go, and springs back; */
            m_fling = Vec{s.between(-10, 14), -16, 46};
            s.jelly.tug(kRope[m_from], 0.9f, Vec{s.between(-50, 50), 120, -30});
            m_dust.put(s, c.at + s.jelly.up() * (kEach / 2), 16, 5, 26);
            s.jelly.flash(0.7f);
            /* and it runs on: another one comes out of the bell, blank */
            for (int f = kTickets - 1; f > 0; f--)
                m_slot[m_from][f] = m_slot[m_from][f - 1];
            m_slot[m_from][0] = Slot();
            m_feed[m_from] = 1;
            go(Goes);
            break;
        }
        case Goes: {                             /* it flutters off, turns over once, and slips into the slot */
            Card &c = s.cards[(size_t)m_torn];
            const Stand box = s.jelly.console();
            const Vec top = box(shaped({0, kHigh, 0})), slot = unit(box(shaped({0, kHigh, kHalfD})) - box(shaped({0, kHigh, -kHalfD})));
            const float e = smoother(m_for / 2.3f), in = clamp01((m_for - 2.3f) / 0.55f), falls = in * in * (2 - in);
            const float large = 1 + 1.75f * std::sin(kPi * std::pow(e, 0.8f)) + 0.5f * e;       /* (on the way one sees what it is for) */
            c.w = kPart * kWideStrip * large, c.h = kPicture * large;
            const Vec over = top + Vec{0, 2.5f + 0.62f * c.h, 0};
            const Vec p1 = m_began + m_fling * 1.3f, p2 = over + Vec{-34, 58, 40};
            const float u = 1 - e;
            const Vec was = c.at;
            c.at = m_began * (u * u * u) + p1 * (3 * u * u * e) + p2 * (3 * u * e * e) + over * (e * e * e) + Vec{0, 2.2f * std::sin(5.5f * m_for) * u, 0} - Vec{0, 1.28f * c.h * falls, 0};
            /* over once, on its own axis; at the end the way the slot is */
            const Vec flat = seen(s, slot.x < 0 ? slot * -1 : slot);
            const float over_ = 2 * kPi * smoothstep(1.15f * e);
            const Vec across = unit(ease(m_side, flat, 5 * e, 1));
            c.upright = unit(ease(m_upright, Vec{0.22f * std::sin(4.4f * m_for) * u, 1, 0}, 6 * e, 1));
            c.along = unit(across * std::cos(over_) + cross(c.upright, across) * std::sin(over_));
            c.faint = 1 - smoothstep((falls - 0.15f) / 0.75f);
            if (s.chance() < 26 * dt && in <= 0)
                m_dust.put(s, c.at, 1, 0.3f * c.w, 4, (c.at - was) * (0.12f / std::max(1e-3f, dt)));
            if (in >= 1) {
                c.faint = 0;
                m_free.push_back(m_torn);
                m_torn = -1;
                m_dust.put(s, top, 14, 5, 24, {0, 26, 0});
                s.jelly.flash(1);
                go(Shows);
            }
            break;
        }
        case Shows:
            if (m_for > kShown)
                go(Closes);
            break;
        case Closes:
            if (m_light.open <= 0) {
                m_title = -1;
                m_wait = s.between(11, 17);
                go(Waits);
            }
            break;
        }
    }

    /* The strip whose lowest ticket there is something to show of, and that shows it best; -1: none. */
    int pick(Stage &s)
    {
        float best = -1e9f;
        int found = -1;
        for (int k = 0; k < kStrips; k++) {
            const Slot &o = m_slot[k][kTickets - 1];
            const int title = o.card >= 0 && o.in >= 1 && m_feed[k] <= 0 ? s.cards[(size_t)o.card].title : -1;
            if (title < 0 || (s.titles[(size_t)title].backdrop.empty() && s.titles[(size_t)title].kind != Adrift::Title::Station))
                continue;
            Vec face;
            on(m_strip[k], middle(k, kTickets - 1), nullptr, &face);
            const float good = 60 * dot(face, s.view.eye) + s.between(0, 30) - (k == m_from ? 40.f : 0.f);
            if (good > best)
                best = good, found = k;
        }
        return found;
    }

    /* What a ticket is printed with: a film, a show, a station by turns, as far as there are any; one that
     * is on none of the others if there is one. -1: there is nothing. */
    int fresh(Stage &s)
    {
        const int n = (int)s.titles.size(), turn = (int)(m_printed % 3);
        int title = -1;
        const int from = n > 0 ? std::min(n - 1, (int)(s.chance() * (float)n)) : 0;
        for (int round = 0; round < 3 && title < 0; round++)         /* 1: any kind will do, 2: and any of them */
            for (int i = 0; i < n && title < 0; i++) {
                const int k = (from + i) % n;
                bool there = k == m_title || s.titles[(size_t)k].poster.empty() || (round == 0 && (int)s.titles[(size_t)k].kind != turn) ||
                             (n > 6 && std::find(std::begin(m_lately), std::end(m_lately), k) != std::end(m_lately));
                for (const auto &strip : m_slot)
                    for (const Slot &o : strip)
                        there |= round < 2 && o.card >= 0 && s.cards[(size_t)o.card].title == k;
                if (!there)
                    title = k;
            }
        if (title < 0)
            return -1;
        m_lately[m_printed++ % 5] = title;       /* (not the same one twice in a row) */
        size_t at = s.cards.size();
        if (!m_free.empty())
            at = (size_t)m_free.back(), m_free.pop_back();
        else
            s.cards.emplace_back();
        Card &c = s.cards[at];
        c = Card();
        c.title = title;
        c.pic.url = s.titles[(size_t)title].poster;
        const bool logo = s.titles[(size_t)title].kind == Adrift::Title::Station;
        c.pic.max_w = logo ? 320 : 480, c.pic.max_h = logo ? 320 : 720;
        c.pic.r = {0, 0, 240, 360}, c.pic.radius = 14;
        c.led = true;
        c.off = 1, c.faint = 0;
        return (int)at;
    }

    void go(Step step) { m_step = step, m_for = 0; }

    /* The console's light, and in it what the ticket is for. */
    void thrown(const Stage &s, const Adrift::Title &title) const
    {
        const bool station = title.kind == Adrift::Title::Station;
        const gfx::Texture *t = title.backdrop.empty() ? nullptr : art::get(title.backdrop, 1920, 1080), *logo = station && !title.poster.empty() ? art::get(title.poster, 320, 320) : nullptr;
        s.draw_light(m_light, t, 1);
        const float in = smoothstep((m_light.open - 0.6f) / 0.4f) * s.here;
        if (logo && in > 0) {                    /* in its corner; or large, with no picture of what airs */
            const gfx::Point *c = m_light.corner;
            const float w = c[1].x - c[0].x, h = c[3].y - c[0].y, ia = (float)std::max(1, gfx::texture_width(logo)) / (float)std::max(1, gfx::texture_height(logo));
            const float bw = std::min(t ? 0.24f * w : 0.5f * w, (t ? 0.17f * h : 0.34f * h) * ia), bh = bw / ia;
            const gfx::Rect r = t ? gfx::Rect{c[0].x + 0.045f * w, c[0].y + 0.07f * h, bw, bh} : gfx::Rect{c[0].x + (w - bw) / 2, c[0].y + 0.40f * h - bh / 2, bw, bh};
            if (t)
                gfx::glow({r.x + bw / 2, r.y + bh / 2}, 0.8f * bw + 30, 0.8f * bh + 40, alpha(0xff000000u, 0.6f * in));
            gfx::image(r, logo, in, 0, false);
        }
        s.draw_light_lines(m_light, 1);
        s.draw_offer(m_light, title, true);
        s.draw_beam(m_light, 1);
    }

    /* --- the strips, drawn */

    void strips(const Stage &s, bool near)
    {
        int order[kStrips];
        for (int k = 0; k < kStrips; k++)
            order[k] = k;
        const auto depth = [&](int k) { return s.how_near(m_strip[k].at[kDown / 3]); };
        std::sort(order, order + kStrips, [&](int a, int b) { return depth(a) < depth(b); });
        gfx::push_plain();
        for (const int k : order)
            if ((depth(k) > s.how_near(s.jelly.at())) == near)
                draw_strip(s, k);
        gfx::pop_plain();
    }

    /* How much of a beat's light is there. */
    float wave_at(float down) const
    {
        float much = 0;
        for (const float w : m_wave) {
            const float d = (down - w) / (down < w ? 13.f : 4.5f);
            much += std::exp(-d * d) * within(1.25f - w / kLong, 0, 1);
        }
        return std::min(1.f, much);
    }

    void draw_strip(const Stage &s, int k)
    {
        const Strip &f = m_strip[k];
        const float a = s.here, shift = kEach * slow(m_feed[k]), far = s.how_near(f.at[kDown / 3]) > s.how_near(s.jelly.at()) ? 1.f : 0.72f;
        if (a <= 0)
            return;
        const auto at = [&](float down, float x) {
            Vec side;
            const Vec p = on(f, down, &side);
            return s.view(p + side * (x * kWideStrip / 2));
        };
        const auto facing = [&](float down) {
            const float i = within(down / kLong, 0, 1) * kDown;
            return dot(f.face[(int)i], s.view.eye);
        };
        /* gold: where the light strikes it as it turns, and where a beat's is */
        const auto gold = [&](float down) {
            const float n = facing(down), sheen = std::exp(-24 * (std::fabs(n) - 0.80f) * (std::fabs(n) - 0.80f)) * (0.6f + 0.4f * drift(s.now * 0.5 + down * 0.05, 1870 + (uint32_t)k));
            const uint32_t c = mixed(n > 0 ? mixed(0xffa8741fu, kGold, 0.25f + 0.85f * n) : mixed(0xff8a5a1cu, 0xffdda53au, -0.95f * n), kPale, 0.55f * std::max(0.f, sheen));
            return mixed(mixed(0xff2b0d08u, c, far), 0xfffffbe4u, 0.62f * wave_at(down));
        };
        /* the band, with a bite out of both its sides at every joint */
        constexpr float kBite = 1.35f;
        static const float kCuts[5] = {0, 0.45f, 0.80f, 0.97f, 1};      /* (of a bite) */
        Sheet band;
        gfx::Inked edge[2][16 * (kTickets + 2)];
        int n = 0, last = -1;
        bool under = true;           /* (what of it is not out of the bell yet) */
        const auto cut = [&](float down, float bite) {
            if (down < 0 || down > kLong + 0.01f || n >= (int)std::size(edge[0]))
                return;
            if (under)
                under = false, down = 0, bite = 0;
            const float x = 1 - 2 * bite / kWideStrip, in = within(0.25f + down / 3, 0, 1);
            const uint32_t c = alpha(gold(down), a * in);
            const gfx::Point l = at(down, -x), r = at(down, x);
            band.room(4);
            const int one = band.add(l, c), other = band.add(r, c);
            if (last >= 0)
                band.quad(last, last + 1, other, one);
            last = one;
            const uint32_t e = alpha(mixed(gold(down), kPale, 0.55f), a * in);
            edge[0][n] = {l.x, l.y, 1.1f, e}, edge[1][n] = {r.x, r.y, 1.1f, e};
            n++;
        };
        for (int t = -1; t < kTickets; t++) {
            const float top = kFirst + kEach * (float)(t + 1) - shift;
            for (int i = 0; i < 5; i++)          /* out of the bite over it, */
                cut(top + kBite * kCuts[i], kBite * std::sqrt(std::max(0.f, 1 - kCuts[i] * kCuts[i])));
            for (const float down : {0.30f, 0.50f, 0.70f})
                cut(top + kEach * down, 0);
            for (int i = 4; i > 0; i--)          /* and into the one under it */
                cut(top + kEach - kBite * kCuts[i], kBite * std::sqrt(std::max(0.f, 1 - kCuts[i] * kCuts[i])));
        }
        band.flush();
        /* what is on each */
        for (int t = 0; t < kTickets; t++)
            ticket(s, k, t, at, facing, a, far);
        for (const auto &e : edge)
            for (int i = 0; i + 1 < n; i += gfx::kMeshPoints - 1)
                gfx::line(e + i, std::min(gfx::kMeshPoints, n - i));
        /* and where they are torn off: a row of small holes */
        Sheet holes;
        for (int t = 1; t < kTickets; t++) {
            const float down = kFirst + kEach * (float)t - shift, r = 0.27f;
            if (down < 3)
                continue;
            for (int i = 0; i < 6; i++) {
                const float x = -0.60f + 0.24f * (float)i, w = 2 * r / kWideStrip;
                holes.room(4);
                const uint32_t c = alpha(kInk, 0.85f * a);
                const int o = holes.add(at(down - r, x - w), c);
                holes.add(at(down - r, x + w), c), holes.add(at(down + r, x + w), c), holes.add(at(down + r, x - w), c);
                holes.quad(o, o + 1, o + 2, o + 3);
            }
        }
    }

    /* The seal of a blank one, and of the back of any; and what is printed on it. */
    template <class At, class Facing> void ticket(const Stage &s, int k, int t, const At &at, const Facing &facing, float a, float far) const
    {
        const Slot &o = m_slot[k][t];
        const float mid = middle(k, t), top = mid - kPicture / 2, foot = mid + kPicture / 2, n = facing(mid);
        if (foot < 3)
            return;
        const float out = within(foot / 12, 0, 1);           /* of the bell */
        const bool front = n > 0;
        const Card *c = o.card >= 0 ? &s.cards[(size_t)o.card] : nullptr;
        const bool printed = front && c && o.in > 0 && !m_ends, station = printed && c->title >= 0 && s.titles[(size_t)c->title].kind == Adrift::Title::Station;
        const float half = kPart, wide = kPart * kWideStrip;
        if (o.in < 1 || !front) {
            const uint32_t ink = alpha(0xff6e4414u, 0.80f * a * out * within(2.2f * std::fabs(n), 0, 1));
            gfx::Inked line[16];
            const auto ring = [&](float r, float leaves) {
                for (int i = 0; i < 16; i++) {
                    const float w = 2 * kPi * (float)i / 16, q = r * (1 + leaves * std::cos(4 * w));
                    const gfx::Point p = at(std::max(0.f, mid + q * std::sin(w)), 2 * q * std::cos(w) / kWideStrip);
                    line[i] = {p.x, p.y, 1.1f, ink};
                }
                gfx::line(line, 16, true);
            };
            ring(2.7f, 0), ring(1.3f, 0.22f);
            const gfx::Point q[4] = {at(std::max(0.f, top), -half), at(std::max(0.f, top), half), at(foot, half), at(foot, -half)};
            for (int i = 0; i < 4; i++)
                line[i] = {q[i].x, q[i].y, 1.0f, ink};
            gfx::line(line, 4, true);
        }
        if (printed) {
            constexpr int kX = 1, kY = 5;
            const gfx::Texture *tex = art::get(c->pic.url, c->pic.max_w, c->pic.max_h);
            const float ia = tex ? (float)std::max(1, gfx::texture_width(tex)) / (float)std::max(1, gfx::texture_height(tex)) : 0.67f, ra = wide / kPicture;
            const float ku = ia > ra ? ra / ia : 1, kv = ia > ra ? 1 : ia / ra;
            /* the front of the print, on its way down: bright; and over it is what is printed */
            const float edge = 1.30f * o.in - 0.15f;
            gfx::Placed q[(kX + 1) * (kY + 1)];
            gfx::Tinted g[(kX + 1) * (kY + 1)], lit[(kX + 1) * (kY + 1)];
            uint16_t tri[6 * kX * kY];
            int m = 0;
            bool shines = o.lit > 0.01f || o.in < 1;
            const float light = clamp01((0.44f + 0.62f * n) * far + 0.4f * o.lit);
            for (int j = 0; j <= kY; j++)
                for (int i = 0; i <= kX; i++) {
                    const float u = (float)i / kX, v = (float)j / kY, down = std::max(0.f, top + (foot - top) * v);
                    const gfx::Point p = at(down, half * (2 * u - 1));
                    const float there = o.in >= 1 ? 1.f : smoothstep((edge - v) / 0.13f), on_ = a * out * there, d = (v - edge) / 0.16f;
                    const int e = j * (kX + 1) + i, w = (int)(255 * light + 0.5f);
                    q[e] = {p.x, p.y, 0.5f + (u - 0.5f) * ku, 0.5f + (v - 0.5f) * kv, alpha(0xff000000u | (uint32_t)(w * 0x010101), on_)};
                    g[e] = {p.x, p.y, alpha(station ? mixed(0xff15060au, 0xff3a0f17u, light * (1 - 0.6f * v)) : mixed(0xff3a0f17u, 0xff5b1c2bu, light), on_)};
                    lit[e] = {p.x, p.y, alpha(0xfffff6d8u, a * out * std::max(0.55f * o.lit, o.in < 1 ? 0.9f * std::exp(-d * d) : 0.f))};
                }
            for (int j = 0; j < kY; j++)
                for (int i = 0; i < kX; i++) {
                    const int e = j * (kX + 1) + i;
                    for (const int v : {e, e + 1, e + kX + 1, e + 1, e + kX + 2, e + kX + 1})
                        tri[m++] = (uint16_t)v;
                }
            gfx::surface(g, (kX + 1) * (kY + 1), tri, m);
            if (tex && !station) {
                gfx::picture(tex, q, (kX + 1) * (kY + 1), tri, m);
            } else if (tex) {                    /* a logo: whole, across it, or up along it where it is very wide */
                const float bw = std::min(0.92f * wide, 0.80f * kPicture * ia), bh = bw / ia, there = smoothstep((edge - 0.5f) / 0.2f);
                const gfx::Point p[4] = {at(std::max(0.f, mid - bh / 2), -bw / kWideStrip), at(std::max(0.f, mid - bh / 2), bw / kWideStrip), at(mid + bh / 2, bw / kWideStrip), at(mid + bh / 2, -bw / kWideStrip)};
                const uint32_t w = alpha(0xffffffffu, a * out * there);
                const gfx::Placed logo[4] = {{p[0].x, p[0].y, 0, 0, w}, {p[1].x, p[1].y, 1, 0, w}, {p[2].x, p[2].y, 1, 1, w}, {p[3].x, p[3].y, 0, 1, w}};
                static const uint16_t kTwo[6] = {0, 1, 2, 0, 2, 3};
                gfx::picture(tex, logo, 4, kTwo, 6);
            }
            if (shines)
                gfx::surface(lit, (kX + 1) * (kY + 1), tri, m);
            if (o.in >= 1) {
                gfx::Inked frame[2 * (kX + kY)];
                int e = 0;
                const auto put = [&](int i, int j) { const gfx::Placed &w = q[j * (kX + 1) + i]; frame[e++] = {w.x, w.y, 1.0f, alpha(kInk, 0.9f * a * out)}; };
                for (int i = 0; i < kX; i++)
                    put(i, 0);
                for (int j = 0; j < kY; j++)
                    put(kX, j);
                for (int i = kX; i > 0; i--)
                    put(i, kY);
                for (int j = kY; j > 0; j--)
                    put(0, j);
                gfx::line(frame, e, true);
            }
        }
        if (o.lit > 0.02f)
            gfx::glow(at(std::max(0.f, mid), 0), 90 * o.lit, 90 * o.lit, alpha(kLite, 0.5f * o.lit * a));
    }

    /* The one that is torn off: gold, and what is printed on it; from behind, its seal. */
    void draw_torn(const Stage &s) const
    {
        const Card &c = s.cards[(size_t)m_torn];
        Card gold = c;
        gold.gold = 1;
        gold.w *= 1 / kPart, gold.h *= kEach / kPicture;
        const Vec face = cross(c.along, c.upright);          /* (as the viewer has it) */
        gold.at = gold.at - s.view.room(face) * 0.4f;
        const bool front = face.z > 0, station = c.title >= 0 && s.titles[(size_t)c.title].kind == Adrift::Title::Station;
        s.draw_card(gold);
        if (!front)
            return;
        if (!station) {
            s.draw_card(c);
            return;
        }
        Card dark = c, logo = c;                 /* a station's logo, whole, on a dark ground */
        dark.pic.url.clear();
        s.draw_card(dark);
        const gfx::Texture *t = art::get(c.pic.url, c.pic.max_w, c.pic.max_h);
        if (t && gfx::texture_width(t) > 0 && gfx::texture_height(t) > 0) {
            const float ia = (float)gfx::texture_width(t) / (float)gfx::texture_height(t);
            logo.w = std::min(0.92f * c.w, 0.8f * c.h * ia), logo.h = logo.w / ia;
            logo.pic.radius = 0;
            logo.at = logo.at + s.view.room(face) * 0.3f;
            const Vec x = s.view.room(c.along) * (logo.w / 2), y = s.view.room(c.upright) * (logo.h / 2);
            const gfx::Point p[4] = {s.view(logo.at - x + y), s.view(logo.at + x + y), s.view(logo.at + x - y), s.view(logo.at - x - y)};
            const uint32_t w = alpha(0xffffffffu, s.here * c.faint);
            const gfx::Placed q[4] = {{p[0].x, p[0].y, 0, 0, w}, {p[1].x, p[1].y, 1, 0, w}, {p[2].x, p[2].y, 1, 1, w}, {p[3].x, p[3].y, 0, 1, w}};
            static const uint16_t kTwo[6] = {0, 1, 2, 0, 2, 3};
            gfx::picture(t, q, 4, kTwo, 6);
        }
    }

    /* The pictures that are on no ticket yet. */
    void loose(const Stage &s, bool before) const
    {
        std::vector<std::pair<float, const Card *>> order;
        for (size_t i = 0; i < s.cards.size(); i++) {
            const Card &c = s.cards[i];
            const float d = s.how_near(c.at) * smoothstep(c.off);
            if (c.gold < 0 && (int)i != m_torn && c.faint > 0 && (d > s.how_near(s.jelly.at())) == before)
                order.emplace_back(d, &c);
        }
        std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        for (const auto &o : order)
            s.draw_card(*o.second);
    }

    /* --- the small ones */

    void settle(Stage &s, Small &o, float y)
    {
        Card &c = s.cards[o.little.card];
        c.gold = 0, c.bend = c.squeeze = c.held = 0, c.lit = 0;
        c.w = s.between(20, 25), c.h = 0.45f * c.w;
        c.at = {s.between(-190, 190), y, s.between(-60, 24)};
        c.speed = Vec();
        c.yaw = s.between(-0.7f, 0.7f), c.roll = s.between(-0.35f, 0.35f);
        c.light = 0.5f;
        const size_t card = o.little.card;
        const uint32_t own = o.little.own;
        o = Small();
        o.little.card = card, o.little.own = own;
        o.little.beat = s.chance();
    }

    void live_small(Stage &s, Small &o)
    {
        Card &c = s.cards[o.little.card];
        if (c.off <= 0)
            return;
        for (const Stage::Ring &r : s.rings) {   /* a ring of light, and what it reaches turns to gold */
            const float l = std::hypot(c.at.x - r.at.x, c.at.z - r.at.z);
            if (l >= r.far && l < r.far + 78 * s.dt && !o.struck && std::fabs(c.at.y - r.at.y) < 120)
                o.struck = true, c.lit = 0.6f;
        }
        if (o.struck) {
            if (o.gilt < 1 && s.chance() < 9 * s.dt)
                m_dust.put(s, c.at + Vec{(1.9f * o.gilt - 0.9f) * c.w / 2, 0, 0}, 1, 2, 9);
            o.gilt = std::min(1.f, o.gilt + 0.62f * s.dt);
        }
        c.gold = o.gilt;
        if (!o.awake) {
            c.speed = c.speed + (Vec{7 * drift(s.t * 0.11, c.own), 7 + 4 * drift(s.t * 0.13, c.own + 1), 4 * drift(s.t * 0.1, c.own + 2)} - c.speed) * (1.4f * s.dt);
            c.at = c.at + c.speed * s.dt;
            c.yaw = ease(c.yaw, 0.75f * drift(s.t * 0.14, c.own + 3), 0.8f, s.dt), c.roll = ease(c.roll, 0.4f * drift(s.t * 0.11, c.own + 4), 0.8f, s.dt), c.pitch = 0.25f * drift(s.t * 0.12, c.own + 5);
            c.light = ease(c.light, 0.42f + 0.5f * o.gilt, 2, s.dt);
            if (o.gilt >= 1) {
                o.awake = true;
                o.to = {(c.at.x > 0 ? 1.f : -1.f) * s.between(150, 330), s.between(120, 210), s.between(-60, 30)};
                c.lit = 0.7f;
            }
        } else {
            o.little.wake = std::min(1.f, o.little.wake + 0.8f * s.dt);
            o.little.there = o.to;
            o.little.pace = 46;
            s.swim_little(o.little);
        }
        if (c.at.y > 128 || std::fabs(c.at.x) > 238) /* out of sight: a plain one comes up from below */
            settle(s, o, -128);
    }

    static void draw_small(const Stage &s, const Small &o)
    {
        if (o.awake)
            s.draw_threads(o.little);
        s.draw_card(s.cards[o.little.card]);
    }

    BellName m_name{"GOLDEN", "TICKET"};
    Night m_night;
    Crumbs m_dust;
    bool m_there = false, m_ends = false;
    double m_since = 0, m_whirls = 0, m_way = 3.5;
    float m_goes = 1, m_spin = 0, m_turns = 0, m_for = 0, m_wait = 13;
    float m_wave[kWaves] = {1e3f, 1e3f, 1e3f, 1e3f};       /* the lights of its last beats: how far down the strips they are */
    int m_beats = 0;
    Slot m_slot[kStrips][kTickets];
    Strip m_strip[kStrips];
    float m_feed[kStrips] = {};
    std::vector<Small> m_small;
    std::vector<int> m_free;                     /* pictures that are used up */
    int m_title = -1, m_from = -1, m_torn = -1, m_lately[5] = {-1, -1, -1, -1, -1};
    unsigned m_printed = 0;
    Vec m_began, m_fling, m_side, m_upright;
    Stage::Thrown m_light{{66, 30, -10}, 172, 97, 0, {}};
};

} // namespace

std::unique_ptr<Scene> make_golden() { return std::make_unique<GoldenScene>(); }

} // namespace adrift
} // namespace ui
