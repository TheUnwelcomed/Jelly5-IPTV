/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_USEARCH_V1: jelly_draw.h has what this is.
 */
#include "ui/jelly_draw.h"
#include "gfx/gfx_vector.h"
#include "ui/screen.h"

#include <iterator>
#include <type_traits>

namespace ui {
namespace jelly {

using gfx::Point;

float drift(double t, uint32_t which)
{
    const auto value = [which](int64_t i) {
        uint32_t h = (uint32_t)i * 2654435761u ^ which * 3266489917u;
        h = (h ^ h >> 15) * 2246822519u;
        h = (h ^ h >> 13) * 3266489917u;
        return (float)((h ^ h >> 16) & 0xffffff) / 8388607.5f - 1;
    };
    const double f = std::floor(t);
    const float a = value((int64_t)f), b = value((int64_t)f + 1);
    return a + (b - a) * smoothstep((float)(t - f));
}

/* --- the jellyfish ------------------------------------------------------------------------ */

Body::Body(Vec at_, Vec up_, float unit_, float spin_, float squeeze_, Vec wobble_)
    : at(at_), up(up_), unit(unit_), spin(spin_), squeeze(squeeze_), wobble(wobble_)
{
    /* a, across: to the right as far as it can be */
    a = Vec{1, 0, 0} - up * up.x;
    a = size(a) > 0.05f ? jelly::unit(a) : Vec{0, 0, 1};
    b = cross(a, up);
}

Vec Body::bell(float v, float angle, float drop) const
{
    const float u = 1 - v, r = 3 * u * u * v * 72 + 3 * u * v * v * 152 + v * v * v * 152;
    const float h = u * u * u * kTall + 3 * u * u * v * kTall + 3 * u * v * v * 118;
    const float in = 1 - 0.19f * squeeze * v * std::sqrt(v);
    return at + (round(angle) * (r * in) + up * (h * (1 + 0.09f * squeeze) - drop)) * unit + wobble * (v * v);
}

/* The tentacles as they are in the drawing: from the rim down, and across at the
 * bends. */
struct Trace {
    int n;
    float bend[3][2];       /* how far down, and how far aside from there on */
    float end;
    bool faint;
};
static const Trace kTraces[kTentacles] = {
    {2, {{46, -15}, {108, 0}}, 180, false},
    {3, {{70, 17}, {134, 0}, {230, 13}}, 278, false},
    {2, {{28, -11}, {96, 0}}, 166, true},
    {2, {{84, -15}, {150, 0}}, 248, false},
    {3, {{60, 17}, {128, 0}, {212, 13}}, 306, false},
    {2, {{36, 11}, {114, 0}}, 190, true},
    {2, {{78, -17}, {142, 0}}, 236, false},
    {2, {{52, 15}, {116, 0}}, 174, false},
};

Vec Body::root(int rope) const
{
    if (rope < kTentacles)
        return bell(1, 2 * kPi * ((float)rope + 0.5f) / kTentacles, 8);
    return at + (round(kPi * (float)(rope - kTentacles)) * 14 + up * 12) * unit;
}

/* Which way it goes from there. */
Vec Body::root_way(int rope) const
{
    if (rope < kTentacles)
        return jelly::unit(round(2 * kPi * ((float)rope + 0.5f) / kTentacles) * (0.35f - 0.3f * squeeze) - up);
    return up * -1;
}

float Body::length(int rope) const { return (rope < kTentacles ? kTraces[rope].end : 215) * unit; }

Vec on_rope(const Vec *p, float k)
{
    const int i = std::max(0, std::min(kNodes - 2, (int)k));
    const float t = clamp01(k - (float)i), t2 = t * t, t3 = t2 * t;
    const Vec a = i > 0 ? p[i - 1] : p[0] * 2 - p[1], d = i + 2 < kNodes ? p[i + 2] : p[kNodes - 1] * 2 - p[kNodes - 2];
    return (p[i] * 2 + (p[i + 1] - a) * t + (a * 2 - p[i] * 5 + p[i + 1] * 4 - d) * t2 + (p[i] * 3 - a - p[i + 1] * 3 + d) * t3) * 0.5f;
}

Strand strand_of(const View &view, const Vec *rope, int which, float unit, float straight, const Stand *console, float fine)
{
    Strand s;
    bool hidden[std::size(s.p)];
    const auto put = [&](Vec p) {
        if (s.n == (int)std::size(s.p))
            return;
        s.p[s.n] = view(p);
        hidden[s.n++] = console && console->hides(p, view.eye);
    };
    if (which >= kTentacles) {
        for (int i = 0; i < 24; i++)
            put(on_rope(rope, (float)(i * (kNodes - 1)) / 23));
    } else {
        /* Down in short pieces, and square across at each bend: across as the viewer sees it. */
        const Trace &t = kTraces[which];
        const auto at = [&](float d, float aside) {
            const float k = d / t.end * (kNodes - 1);
            const Vec p = on_rope(rope, k), along = on_rope(rope, k + 0.3f) - on_rope(rope, k - 0.3f);
            put(p + jelly::unit(cross(along, view.eye)) * (aside * unit * (1 - straight)));
        };
        float d = 0, aside = 0;
        for (int j = 0; j <= t.n; j++) {
            const float to = j < t.n ? t.bend[j][0] : t.end;
            const int steps = std::max(1, (int)std::ceil((to - d) / fine));
            for (int i = j ? 1 : 0; i <= steps; i++)
                at(d + (to - d) * (float)i / (float)steps, aside);
            d = to;
            if (j < t.n) {
                aside = t.bend[j][1];
                at(d, aside);
                if (j == 1)
                    s.joint = s.n - 2;
            }
        }
    }
    for (int i = 0; i < s.n; i++)
        s.behind[i] = hidden[i] || (i + 1 < s.n && hidden[i + 1]);
    return s;
}

void draw_spot(Point p, float r, uint32_t color) { gfx::fill({p.x - r, p.y - r, 2 * r, 2 * r}, color, r); }

static void draw_pieces(const Strand &s, bool behind, float width, uint32_t from, uint32_t to)
{
    for (int i = 0; i + 1 < s.n;) {
        int j = i;
        while (j + 1 < s.n && s.behind[j] == behind)
            j++;
        if (j > i) {
            const float n = (float)(s.n - 1);
            gfx::stroke(s.p + i, j - i + 1, width, gfx::mesh_mix(from, to, (float)i / n), gfx::mesh_mix(from, to, (float)j / n));
        }
        i = std::max(j, i + 1);
    }
}

void draw_strand(const Strand &s, int which, bool behind, float line, float strength)
{
    if (which >= kTentacles) {
        draw_pieces(s, behind, line * 0.75f, alpha(kBone, 0.6f * strength), alpha(kBone, 0.22f * strength));
        return;
    }
    const bool faint = kTraces[which].faint;
    const uint32_t c = alpha(kRed, (faint ? 0.5f : 0.95f) * strength);
    draw_pieces(s, behind, line * (faint ? 0.6f : 0.85f), c, c);
    if (s.joint >= 0 && s.behind[s.joint] == behind)
        draw_spot(s.p[s.joint], line * 0.95f, c);
    if (s.behind[s.n - 1] == behind)
        draw_spot(s.p[s.n - 1], line * (faint ? 1.0f : 1.35f), c);
}

void draw_light(const Strand &s, bool behind, float t, float r)
{
    const float a = std::min(1.f, std::min(t, 1 - t) / 0.12f);
    if (a <= 0 || s.n < 2)
        return;
    float whole = 0;
    for (int i = 1; i < s.n; i++)
        whole += std::hypot(s.p[i].x - s.p[i - 1].x, s.p[i].y - s.p[i - 1].y);
    float left = whole * t;
    for (int i = 1; i < s.n; i++) {
        const float dx = s.p[i].x - s.p[i - 1].x, dy = s.p[i].y - s.p[i - 1].y, l = std::hypot(dx, dy);
        if ((left > l && i + 1 < s.n) || l <= 0) {
            left -= l;
            continue;
        }
        if (s.behind[i - 1] != behind)
            return;
        const float k = std::min(1.f, left / l);
        const Point at{s.p[i - 1].x + dx * k, s.p[i - 1].y + dy * k};
        gfx::glow(at, r * 4, r * 4, alpha(kCore, 0.7f * a));
        draw_spot(at, r, alpha(0xffffffffu, 0.95f * a));
        return;
    }
}

/* Its far side fainter than the near one. */
void draw_bell(const Body &body, const View &view, float line, float glow)
{
    constexpr int kRound = 60, kRibs = 10;
    const float lobe = 2 * kPi / kRibs;
    /* The dome's outline: what goes round all of it, seen from here. */
    Point all[10 * 36];
    int n = 0;
    for (int j = 1; j <= 10; j++)
        for (int i = 0; i < 36; i++)
            all[n++] = view(body.bell((float)j / 10, 2 * kPi * (float)i / 36));
    Point edge[96];
    const int ne = gfx::hull(all, n, edge, 96);
    const Point middle = view(body.at + body.up * (0.40f * kTall * body.unit));
    gfx::shape(edge, ne, middle, 0xb024070du, 0x640a0406u);   /* what is behind it is seen through it, dimmed */
    gfx::shape(edge, ne, middle, alpha(kRed, 0.40f), alpha(kDeep, 0.12f));
    const float r = kWide / 2 * body.unit * view.size;
    gfx::glow(middle, r * 0.78f, r * 0.62f, alpha(kCore, 0.62f * glow));

    Point p[kRound + 1];
    const auto ribs = [&](bool near) {
        for (int i = 0; i < kRibs; i++) {
            const float angle = lobe * (float)i, facing = dot(body.round(angle), view.eye);
            if ((facing > 0) != near)
                continue;
            for (int j = 0; j <= 10; j++)
                p[j] = view(body.bell(0.02f + 0.98f * (float)j / 10, angle));
            const uint32_t c = alpha(kRed, near ? 0.45f + 0.35f * facing : 0.20f);
            gfx::stroke(p, 11, line * (near ? 0.6f : 0.45f), c, c);
        }
        for (const float v : {0.42f, 0.62f, 0.80f}) {
            int m = 0;
            for (int j = 0; j <= 32; j++) {
                /* half the way round, on the near side or the far one */
                const float to_eye = std::atan2(dot(body.b, view.eye), dot(body.a, view.eye)) - body.spin;
                p[m++] = view(body.bell(v, to_eye + (near ? 0 : kPi) + kPi * ((float)j / 32 - 0.5f)));
            }
            const uint32_t c = alpha(kRed, near ? 0.55f : 0.20f);
            gfx::stroke(p, m, line * (near ? 0.55f : 0.45f), c, c);
        }
    };
    ribs(false);
    ribs(true);
    gfx::stroke(edge, ne, line * 0.9f, alpha(kRed, 0.9f), alpha(kRed, 0.9f), true);
    /* The rim, hanging in a lobe between each two ribs. */
    for (int i = 0; i < kRound; i++) {
        const float angle = 2 * kPi * (float)i / kRound;
        p[i] = view(body.bell(1, angle, 16 * std::fabs(std::sin(angle / lobe * kPi))));
    }
    gfx::stroke(p, kRound, line, kRed, kRed, true);
    draw_spot(view(body.bell(0, 0)), line * 1.05f, kBone);
}

/* --- the console -------------------------------------------------------------------------- */

constexpr float kCorner = 6;
constexpr float kTurned = 0.62f, kTwist = 0.50f, kSlant = 0.34f;   /* how it stands; radians, radians, a slope */

static float twist_at(float y) { return kTurned + kTwist * (y / kHigh - 0.5f); }

Vec shaped(Vec p)
{
    const float up = p.y / kHigh, slim = 1 - 0.07f * up, w = twist_at(p.y), c = std::cos(w), s = std::sin(w);
    const float x = p.x * slim, z = p.z * slim;
    return {x * c + z * s, p.y - up * up * kSlant * p.z, z * c - x * s};
}

Stand::Stand(Vec at_, float scale_, float turn_, float lean_)
    : at(at_), scale(scale_), turn(turn_), lean(lean_), ct(std::cos(turn_)), st(std::sin(turn_)), cl(std::cos(lean_)),
      sl(std::sin(lean_))
{
}

Vec Stand::turned(Vec v) const
{
    const float x = v.x * ct + v.z * st, z = v.z * ct - v.x * st;
    return {x * cl - v.y * sl, x * sl + v.y * cl, z};
}

Vec Stand::back(Vec d) const
{
    const float x = d.x * cl + d.y * sl, y = d.y * cl - d.x * sl;
    return {x * ct - d.z * st, y, d.z * ct + x * st};
}

/* A place in the block it was before it was shaped (but for its slant): below 1 in it, on its
 * way round. */
static float in_block(Vec q, float *x, float *z)
{
    const float w = twist_at(q.y), c = std::cos(w), s = std::sin(w);
    *x = q.x * c - q.z * s, *z = q.x * s + q.z * c;
    const float a = *x / kHalfW, b = *z / kHalfD;
    return a * a * a * a + b * b * b * b;
}

bool Stand::hides(Vec p, Vec to) const
{
    const Vec from = back(p - at) * (1 / scale), eye = back(to);
    if (size(from) > 90)
        return false;
    for (float t = 1.5f; t < 60; t += 2.5f) {
        const Vec q = from + eye * t;
        if (q.y < 0)
            continue;
        if (q.y > kHigh + kSlant * kHalfD)
            break;
        float x, z;
        if (in_block(q, &x, &z) < 0.95f && q.y < kHigh - kSlant * z)
            return true;
    }
    return false;
}

Vec Stand::clear(Vec p) const
{
    Vec q = back(p - at) * (1 / scale);
    float x, z;
    if (q.y < 0 || q.y > kHigh + kSlant * kHalfD)
        return p;
    const float in = in_block(q, &x, &z), top = kHigh - kSlant * z;
    if (in >= 1 || q.y > top)
        return p;
    if (top - q.y < 5) {                            /* up on its top */
        q.y = top;
    } else {                                        /* out through its side */
        const float k = 1 / std::sqrt(std::sqrt(std::max(in, 1e-4f))), w = twist_at(q.y), c = std::cos(w), s = std::sin(w);
        x *= k, z *= k;
        q = {x * c + z * s, q.y, z * c - x * s};
    }
    return (*this)(q);
}

Vec Stand::side(float angle, float low, float gap) const
{
    const float y = std::min(low, kHigh), w = angle + turn + twist_at(y);
    const float x = std::cos(w) / kHalfW, z = std::sin(w) / kHalfD, x2 = x * x, z2 = z * z;
    const float r = 1 / std::sqrt(std::sqrt(x2 * x2 + z2 * z2)) + gap;
    const Vec c{std::cos(angle) * r, low, std::sin(angle) * r};      /* (its turn is in w) */
    return at + Vec{c.x * cl - c.y * sl, c.x * sl + c.y * cl, c.z} * scale;
}

/* The body itself, as a mesh. */
struct Shell {
    static constexpr int kRound = 48, kRings = 15;
    Vec p[kRound * kRings + 1], n[kRound * kRings + 1];
    uint16_t tri[6 * kRound * kRings];
    int count = 0, ni = 0;
};

/* Point k round the block's edge, `in` within it: ten on each corner, two along each side. */
static Vec footprint(int k, float in)
{
    const auto corner = [&](int c, float t) {
        const float x = c == 0 || c == 3 ? 1.f : -1.f, z = c < 2 ? 1.f : -1.f, w = kPi / 2 * ((float)c + t);
        const float r = std::max(0.4f, kCorner - in);
        return Vec{x * (kHalfW - in - r) + std::cos(w) * r, 0, z * (kHalfD - in - r) + std::sin(w) * r};
    };
    const int c = k / 12, step = k % 12;
    return step < 10 ? corner(c, (float)step / 9) : mix(corner(c, 1), corner((c + 1) & 3, 0), (float)(step - 9) / 3);
}

static Shell make_shell()
{
    static const float ring[Shell::kRings][2] = {   /* how far in, how high */
        {2, 1.2f}, {0.5f, 1.8f}, {0, 3.2f}, {0, 8}, {0, 13}, {0, 18}, {0, 23}, {0, 28}, {0, 33}, {0, 38}, {0, 42},
        {0.35f, 43.8f}, {1.1f, 45.1f}, {2.2f, 45.8f}, {4.6f, kHigh}};
    Shell s;
    for (const float *r : ring)
        for (int k = 0; k < Shell::kRound; k++) {
            Vec p = footprint(k, r[0]);
            p.y = r[1];
            s.p[s.count++] = shaped(p);
        }
    s.p[s.count++] = shaped({0, kHigh, 0});
    /* Outwards is where each triangle's middle lies from the body's own. */
    const auto add = [&](int a, int b, int c) {
        const Vec n = cross(s.p[b] - s.p[a], s.p[c] - s.p[a]);
        const Vec m = (s.p[a] + s.p[b] + s.p[c]) * (1.f / 3), out = dot(n, m - Vec{0, kHigh / 2, 0}) < 0 ? n * -1 : n;
        s.tri[s.ni++] = (uint16_t)a, s.tri[s.ni++] = (uint16_t)b, s.tri[s.ni++] = (uint16_t)c;
        for (const int i : {a, b, c})
            s.n[i] = s.n[i] + out;
    };
    for (int j = 0; j + 1 < Shell::kRings; j++)
        for (int k = 0; k < Shell::kRound; k++) {
            const int a = j * Shell::kRound + k, b = j * Shell::kRound + (k + 1) % Shell::kRound;
            add(a, b, a + Shell::kRound);
            add(b, b + Shell::kRound, a + Shell::kRound);
        }
    for (int k = 0; k < Shell::kRound; k++)
        add((Shell::kRings - 1) * Shell::kRound + k, (Shell::kRings - 1) * Shell::kRound + (k + 1) % Shell::kRound, s.count - 1);
    for (int i = 0; i < s.count; i++)
        s.n[i] = unit(s.n[i]);
    return s;
}

/* Along some of the mesh's points, the pieces that face the viewer or those that do not. */
static void draw_wire(const Point *p, const float *facing, int n, bool near, float width, uint32_t color)
{
    for (int i = 0; i + 1 < n;) {
        int j = i;
        while (j + 1 < n && (facing[j] + facing[j + 1] > 0) == near)
            j++;
        if (j > i)
            gfx::stroke(p + i, j - i + 1, width, color, color);
        i = std::max(j, i + 1);
    }
}

/* It as it stands, seen from there: what both halves of the drawing need. */
struct Console {
    static constexpr int kRound = Shell::kRound, kAll = kRound * Shell::kRings + 1;
    const View &view;
    const Stand &stand;
    float on, line;
    const Shell &shell;
    Point q[kAll], edge[96], middle;
    float facing[kAll];
    int ne;

    Console(const View &v, const Stand &s, float on_, float line_);
    Point on_it(float x, float y, float z) const { return view(stand(shaped({x, y, z}))); }
    float faces(Vec way, bool near) const;
    void wires(bool near) const;
    void details(bool near) const;
    void ring() const;
    void glass(Vec lamp, float strength) const;
};

static const Shell &the_shell()
{
    static const Shell shell = make_shell();
    return shell;
}

Console::Console(const View &v, const Stand &s, float on_, float line_) : view(v), stand(s), on(on_), line(line_), shell(the_shell())
{
    for (int i = 0; i < shell.count; i++) {
        q[i] = view(stand(shell.p[i]));
        facing[i] = dot(stand.turned(shell.n[i]), view.eye);
    }
    ne = gfx::hull(q, shell.count, edge, 96);
    middle = view(stand({0, kHigh * 0.5f, 0}));
}

/* How much of what lies on that side of it is seen: on the near side of the glass, or through it. */
float Console::faces(Vec v, bool near) const
{
    const float w = twist_at(kHigh / 2), c = std::cos(w), s = std::sin(w);
    const float f = dot(stand.turned({v.x * c + v.z * s, 0, v.z * c - v.x * s}), view.eye);
    return near ? clamp01(f * 5) : 0.3f * clamp01(-f * 5);
}

void Console::wires(bool near) const
{
    Point p[kRound + 1];
    float f[kRound + 1];
    for (const int ring : {4, 6, 8}) {
        for (int k = 0; k <= kRound; k++)
            p[k] = q[ring * kRound + k % kRound], f[k] = facing[ring * kRound + k % kRound];
        draw_wire(p, f, kRound + 1, near, line * (near ? 0.5f : 0.4f), alpha(kRed, (near ? 0.40f : 0.14f) + 0.15f * on));
    }
    for (const int k : {4, 16, 28, 40}) {   /* up its corners */
        for (int r = 2; r < 13; r++)
            p[r - 2] = q[r * kRound + k], f[r - 2] = facing[r * kRound + k];
        draw_wire(p, f, 11, near, line * (near ? 0.75f : 0.4f), alpha(kBone, near ? 0.75f : 0.12f));
    }
}

/* On one wide side the slot, pale as the jellyfish's arms are, and a few slits to breathe
 * through; up a narrow one, and over the top, the light. What faces away is seen through
 * the glass, fainter. */
void Console::details(bool near) const
{
    const auto cut = [&](float z, float y0, float y1, float w, uint32_t c) {
        Point p[9];
        for (int i = 0; i < 9; i++)
            p[i] = on_it(-kHalfW - 0.05f, y0 + (y1 - y0) * (float)i / 8, z);
        gfx::stroke(p, 9, w, c, c);
    };
    const float wide = faces({-1, 0, 0}, near), narrow = faces({0, 0, 1}, near);
    if (wide > 0) {
        cut(4.5f, 12, 36, line * 0.8f, alpha(kBone, 0.9f * wide));
        for (int i = 0; i < 4; i++)
            cut(-4.6f - 2.2f * (float)i, 6, 11.5f, line * 0.4f, alpha(kRed, 0.8f * wide));
    }
    const uint32_t halo = alpha(kCore, 0.12f + 0.63f * on), c = gfx::mesh_mix(alpha(kCore, 0.75f), 0xffffd9dcu, on);
    const float wider = 14 * stand.scale * view.size;
    Point p[19];
    const auto shine = [&](int n, float strength) {   /* the light about it, thinning out to both its ends */
        gfx::Inked q[19];
        for (int i = 0; i < n; i++) {
            const float t = (float)i / (float)(n - 1);
            q[i] = {p[i].x, p[i].y, wider, alpha(halo, strength * std::min(1.f, 5 * std::min(t, 1 - t)))};
        }
        gfx::line(q, n, false, true);
    };
    for (int i = 0; i < 18; i++)
        p[i] = on_it(0, 5 + (kHigh - 6.5f) * (float)i / 17, kHalfD + 0.05f);
    if (narrow > 0) {
        shine(18, narrow);
        gfx::stroke(p, 18, line * 0.8f, alpha(c, narrow), alpha(c, narrow));
        draw_spot(p[0], line * 0.95f, alpha(c, narrow));
    }
    if (near) {
        for (int i = 0; i < 12; i++)
            p[i] = on_it(0, kHigh + 0.1f, (kHalfD - 0.8f) * (1 - 1.8f * (float)i / 11));
        shine(12, 1);
        gfx::stroke(p, 12, line * 0.8f, c, c);
        draw_spot(p[11], line * 0.95f, c);
    }
}

/* The ring it stands on. */
void Console::ring() const
{
    Point foot[40];
    for (int i = 0; i < (int)std::size(foot); i++) {
        const float w = 2 * kPi * (float)i / (float)std::size(foot);
        foot[i] = on_it(12.5f * std::cos(w), 0.4f, 20.5f * std::sin(w));
    }
    gfx::shape(foot, (int)std::size(foot), view(stand({0, 0.4f, 0})), alpha(kRed, 0.10f), alpha(kRed, 0.22f));
    gfx::stroke(foot, (int)std::size(foot), line * 0.6f, alpha(kRed, 0.7f), alpha(kRed, 0.7f), true);
}

/* Its near side: lit by the jellyfish as it goes by, and from within; the edges catch more of it. */
void Console::glass(Vec lamp, float strength) const
{
    gfx::Tinted v[kAll];
    for (int i = 0; i < shell.count; i++) {
        const Vec to = lamp - stand(shell.p[i]), n = stand.turned(shell.n[i]);
        const float near = strength / (1 + dot(to, to) / (1700 * stand.scale * stand.scale));
        const float lit = near * std::max(0.f, 0.3f + 0.7f * dot(n, unit(to)));
        const float rim = std::pow(1 - clamp01(std::fabs(facing[i])), 2.f), up = clamp01(shell.p[i].y / kHigh);
        v[i] = {q[i].x, q[i].y, alpha(gfx::mesh_mix(kRed, kCore, lit), 0.05f + 0.16f * up + 0.16f * rim + 0.62f * lit + 0.10f * on)};
    }
    static uint16_t tri[std::extent<decltype(Shell::tri)>::value];
    int m = 0;
    for (int i = 0; i + 2 < shell.ni; i += 3) {
        const int a = shell.tri[i], b = shell.tri[i + 1], c = shell.tri[i + 2];
        if (facing[a] + facing[b] + facing[c] <= -0.05f)
            continue;   /* it faces away */
        const float w = (q[b].x - q[a].x) * (q[c].y - q[a].y) - (q[b].y - q[a].y) * (q[c].x - q[a].x);
        tri[m++] = (uint16_t)a, tri[m++] = (uint16_t)(w >= 0 ? b : c), tri[m++] = (uint16_t)(w >= 0 ? c : b);
    }
    gfx::surface(v, shell.count, tri, m);
}

/* The body: as the bell is, dark and red and seen through. inside: what is in it. */
void draw_console(const View &view, const Stand &stand, Vec lamp, float strength, float on, float line, void (*inside)(const View &, const Stand &, const void *), const void *with)
{
    const Console it(view, stand, on, line);
    it.ring();
    gfx::shape(it.edge, it.ne, it.middle, 0xc824070du, 0xb0100507u);
    it.wires(false);
    it.details(false);
    if (inside)
        inside(view, stand, with);
    it.glass(lamp, strength);
    const float k = view.size * stand.scale;
    gfx::glow(it.middle, 15 * k, 25 * k, alpha(kCore, 0.16f + 0.34f * on));
    it.wires(true);
    gfx::stroke(it.q + 12 * Shell::kRound, Shell::kRound, line * 0.75f, alpha(kBone, 0.75f), alpha(kBone, 0.75f), true);   /* the edge of its top */
    gfx::stroke(it.edge, it.ne, line * 0.9f, alpha(kBone, 0.92f), alpha(kBone, 0.92f), true);
    it.details(true);
}

} // namespace jelly
} // namespace ui
