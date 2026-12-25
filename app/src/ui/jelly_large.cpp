/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: jelly_large.h has what this is.
 */
#include "ui/small_console.h"
#include "ui/jelly_large.h"
#include "gfx/gfx_vector.h"
#include "ui/screen.h"

#include <iterator>

namespace ui {
namespace jelly {

using gfx::Inked;
using gfx::Point;

namespace {

/* `over` laid over `under`: straight alpha, both. */
uint32_t over(uint32_t under, uint32_t over)
{
    const float a = (float)(over >> 24) / 255, b = (float)(under >> 24) / 255 * (1 - a), all = a + b;
    if (all <= 0)
        return 0;
    uint32_t c = (uint32_t)(all * 255 + 0.5f) << 24;
    for (int sh = 0; sh < 24; sh += 8)
        c |= (uint32_t)(((float)((over >> sh) & 255) * a + (float)((under >> sh) & 255) * b) / all + 0.5f) << sh;
    return c;
}

/* How much of the beat's light is at v. */
float wave_at(const Shine &s, float v)
{
    const float d = (v - s.wave) / 0.11f;
    return d * d > 9 ? 0.f : std::exp(-d * d) * clamp01(1.6f - s.wave);
}

/* A place on the bell, and which way is out there. */
struct Skin {
    Vec at, out;
};
Skin skin(const Body &body, float v, float angle)
{
    constexpr float e = 0.012f;
    const float a = std::max(0.f, v - e), b = std::min(1.f, v + e);
    const Vec along = body.bell(b, angle) - body.bell(a, angle), way = body.round(angle);
    const Vec round = cross(way, body.up);
    Vec n = cross(along, round);
    if (dot(n, way * 0.7f + body.up * 0.7f) < 0)
        n = n * -1;
    return {body.bell(v, angle), unit(n)};
}

/* The glass: its near side as a dome has it, lit from the upper left, or the inside of its
 * far one. */
void draw_glass(const View &view, const Body &body, const Shine &s, bool near)
{
    constexpr int kRound = 44, kDown = 13, kAll = (kRound + 1) * (kDown + 1);
    static gfx::Tinted p[kAll];
    static float facing[kAll];
    static uint16_t tri[6 * kRound * kDown];
    const Vec key = unit(view.right * -0.62f + view.up * 0.70f + view.eye * 0.50f), half = unit(key + view.eye);
    for (int j = 0; j <= kDown; j++) {
        const float v = 0.015f + 0.985f * (float)j / kDown, w = wave_at(s, v);
        for (int i = 0; i <= kRound; i++) {
            const int k = j * (kRound + 1) + i;
            const Skin q = skin(body, v, 2 * kPi * (float)i / kRound);
            const Point at = view(q.at);
            const float f = dot(q.out, view.eye), edge = 1 - clamp01(near ? f : -f), rim = edge * edge;
            facing[k] = f;
            uint32_t c;
            if (near) {
                const float wide = std::pow(std::max(0.f, dot(q.out, half)), 9.f);
                c = alpha(gfx::mesh_mix(kDeep, kRed, 0.35f + 0.65f * rim), 0.10f + 0.40f * rim * edge + 0.05f * (1 - v));
                c = over(c, alpha(kCore, 0.10f * wide + 0.42f * w));
                c = over(c, alpha(0xffffe4e6u, 0.13f * wide * (1 - 0.5f * v)));
            } else {
                c = over(alpha(kRed, 0.05f + 0.20f * rim), alpha(kCore, 0.26f * w));
            }
            p[k] = {at.x, at.y, c};
        }
    }
    int m = 0;
    const auto add = [&](int a, int b, int c) {
        if ((facing[a] + facing[b] + facing[c] > 0) != near)
            return;
        const float w = (p[b].x - p[a].x) * (p[c].y - p[a].y) - (p[b].y - p[a].y) * (p[c].x - p[a].x);
        tri[m++] = (uint16_t)a, tri[m++] = (uint16_t)(w >= 0 ? b : c), tri[m++] = (uint16_t)(w >= 0 ? c : b);
    };
    for (int j = 0; j < kDown; j++)
        for (int i = 0; i < kRound; i++) {
            const int a = j * (kRound + 1) + i, b = a + kRound + 1;
            add(a, a + 1, b);
            add(a + 1, b + 1, b);
        }
    if (m)
        gfx::surface(p, kAll, tri, m);
}

/* Lines on the glass, each point as strong as it faces the viewer, or as faint as it is seen
 * through the glass. */
struct Wire {
    Inked p[96];
    int n = 0;
    const View &view;
    const Shine &s;
    float width, strong, faint;
    bool near;

    Wire(const View &v, const Shine &shine, bool near_, float w, float strong_, float faint_)
        : view(v), s(shine), width(w), strong(strong_), faint(faint_), near(near_)
    {
    }
    void put(const Skin &q, float v, float end = 1)
    {
        const Point at = view(q.at);
        const float f = dot(q.out, view.eye), w = wave_at(s, v);
        const float side = near ? clamp01(f * 7 + 0.5f) : clamp01(0.5f - f * 7);    /* over the edge it goes to the other */
        const float a = side * end * (near ? strong * (0.55f + 0.45f * clamp01(f * 1.6f)) + 0.8f * w : faint + 0.35f * w);
        if (n < 96)
            p[n++] = {at.x, at.y, width * (near ? 1 + 0.5f * w : 0.8f), alpha(gfx::mesh_mix(kRed, 0xffffc0c6u, w), a)};
    }
    void draw(bool closed = false)
    {
        bool any = false;
        for (int i = 0; i < n; i++)
            any = any || (p[i].color >> 24) > 2;
        if (any)
            gfx::line(p, n, closed);
        n = 0;
    }
};

/* What it mirrors: a long bright window up on its left, and a small one below that. */
void draw_gleam(const View &view, const Body &body, float px)
{
    const Vec key = unit(view.right * -0.74f + view.up * 0.46f + view.eye * 0.48f);
    const float round = std::atan2(dot(body.b, key), dot(body.a, key)) - body.spin;
    const auto streak = [&](float v0, float v1, float turn, float width, float strength) {
        Inked p[16], soft[16];
        bool seen = true;
        for (int i = 0; i < 16; i++) {
            const float t = (float)i / 15, v = v0 + (v1 - v0) * t, end = std::sin(kPi * t);
            const Skin q = skin(body, v, round + turn);
            const Point at = view(q.at + (body.at + body.up * (60 * body.unit) - q.at) * 0.055f);
            seen = seen && dot(q.out, view.eye) > 0.05f;
            p[i] = {at.x, at.y, width * px * (0.25f + 0.75f * end), alpha(0xfffff2f3u, strength * end)};
            soft[i] = {at.x, at.y, width * px * 3.4f, alpha(0xffffd0d4u, 0.30f * strength * end)};
        }
        if (!seen)
            return;
        gfx::line(soft, 16, false, true);
        gfx::line(p, 16);
    };
    streak(0.20f, 0.52f, 0, 9.f, 0.40f);
    streak(0.58f, 0.66f, -0.02f, 7.f, 0.26f);
}

constexpr int kLobes = 10;           /* of its rim, as many as the small one has ribs */

/* Its rim, hanging in a lobe between each two ribs; v and in: a second line within the first. */
Skin rim_at(const Body &body, float angle, float deep, float in)
{
    const float lobe = std::fabs(std::sin(angle * kLobes / 2));
    Skin q = skin(body, 1, angle);
    q.at = body.bell(1 - in, angle, deep * lobe);
    return q;
}

void draw_ribs(const View &view, const Body &body, const Shine &s, bool near)
{
    const float px = view.near(body.at) * body.unit;           /* of the drawing's own measure */
    Wire main(view, s, near, std::max(1.2f, 1.45f * px), 0.72f, 0.20f), fine(view, s, near, std::max(0.8f, 0.85f * px), 0.34f, 0.10f);
    for (int i = 0; i < 2 * kLobes; i++) {
        const float angle = kPi * (float)i / kLobes;
        Wire &w = i % 2 ? fine : main;
        const float from = i % 2 ? 0.40f : 0.02f;                /* those between begin half way down */
        for (int j = 0; j <= 20; j++) {
            const float t = (float)j / 20, v = from + (1 - from) * t;
            w.put(skin(body, v, angle), v, i % 2 ? clamp01(t * 3) : 1);
        }
        w.draw();
    }
    for (const float v : {0.24f, 0.42f, 0.62f, 0.80f, 0.91f}) {
        const bool strong = v > 0.4f && v < 0.85f;
        Wire &w = strong ? main : fine;
        w.width *= 0.8f;
        for (int j = 0; j < 72; j++)
            w.put(skin(body, v, 2 * kPi * (float)j / 72), v);
        w.draw(true);
        w.width /= 0.8f;
    }
    /* the rim: a line of light, and a fine one within it */
    Wire rim(view, s, near, std::max(1.5f, 2.2f * px), 1.0f, 0.34f);
    Inked soft[90];
    for (int j = 0; j < 90; j++) {
        rim.put(rim_at(body, 2 * kPi * (float)j / 90, 16, 0), 1);
        soft[j] = rim.p[j];
        soft[j].width = 13 * px;
        soft[j].color = alpha(soft[j].color, 0.28f);
    }
    gfx::line(soft, 90, true, true);
    rim.draw(true);
    for (int j = 0; j < 90; j++)
        fine.put(rim_at(body, 2 * kPi * (float)j / 90, 9, 0.05f), 1);
    fine.draw(true);
    for (int i = 0; i < kLobes; i++) {                          /* where a rib ends, a bead */
        const Skin q = rim_at(body, 2 * kPi * (float)i / kLobes, 16, 0);
        const float f = dot(q.out, view.eye);
        if ((f > 0) == near)
            draw_spot(view(q.at), (near ? 2.6f : 1.8f) * px, alpha(kBone, near ? 0.9f : 0.3f));
    }
}

/* The four rings a moon jelly has: each a horseshoe, open to the middle. */
void draw_rings(const View &view, const Body &body, const Shine &s)
{
    const float px = view.near(body.at) * body.unit, in = 1 - 0.14f * body.squeeze, w = wave_at(s, 0.35f);
    const float above = smoothstep((dot(body.up, view.eye) - 0.42f) / 0.35f);     /* from the side they would look like eyes */
    if (above <= 0)
        return;
    for (int k = 0; k < 4; k++) {
        const float turn = kPi / 2 * ((float)k + 0.5f);
        const Vec out = body.round(turn), side = body.round(turn + kPi / 2);
        const Vec mid = body.at + (out * (56 * in) + body.up * (96 + 10 * body.squeeze)) * body.unit;
        for (const float r : {31.f, 22.f}) {
            Inked p[26], soft[26];
            for (int i = 0; i < 26; i++) {
                const float t = (float)i / 25, a = (t - 0.5f) * 4.5f, end = clamp01(std::min(t, 1 - t) * 6);
                const Vec q = mid + (out * std::cos(a) + side * std::sin(a)) * (r * in * body.unit) - body.up * (8 * std::cos(a) * body.unit);
                const Point at = view(q);
                p[i] = {at.x, at.y, (r > 30 ? 1.7f : 1.1f) * px, alpha(gfx::mesh_mix(0xffff9aa4u, kBone, 0.3f + 0.7f * w), (r > 30 ? 0.62f : 0.36f) * (0.5f + 0.5f * end) * (0.6f + 0.6f * s.glow) * above)};
                soft[i] = {at.x, at.y, 17 * px, alpha(kCore, 0.20f * end * s.glow * above)};
            }
            if (r > 30)
                gfx::line(soft, 26, false, true);
            gfx::line(p, 26);
        }
    }
}

/* What goes round all of the bell, seen from here. */
int outline(const View &view, const Body &body, Point *edge, int most)
{
    static Point all[14 * 72];
    int n = 0;
    for (int j = 1; j <= 14; j++)
        for (int i = 0; i < 72; i++)
            all[n++] = view(body.bell((float)j / 14, 2 * kPi * (float)i / 72));
    return gfx::hull(all, n, edge, most);
}

/* A square picture on its dome, as the label on a record: it turns with it. */
void draw_label(const View &view, const Body &body, const gfx::Texture *t, float strength)
{
    constexpr int kRound = 48, kDown = 9;
    gfx::Placed p[(kRound + 1) * (kDown + 1)];
    static uint16_t tri[6 * kRound * kDown];
    int m = 0;
    for (int j = 0; j <= kDown; j++) {
        const float v = 0.001f + 0.80f * (float)j / kDown;
        for (int i = 0; i <= kRound; i++) {
            const float a = 2 * kPi * (float)i / kRound;
            const Vec q = body.bell(v, a);
            const float r = size(q - body.at - body.up * dot(q - body.at, body.up)) / (kWide / 2 * body.unit) / 0.97f;
            const Point at = view(q);
            const float shade = 0.80f + 0.20f * clamp01(dot(skin(body, v, a).out, view.eye));
            const int g = (int)(255 * shade);
            p[j * (kRound + 1) + i] = {at.x, at.y, 0.5f + 0.5f * r * std::cos(a), 0.5f + 0.5f * r * std::sin(a),
                                       alpha(0xff000000u | (uint32_t)(g * 0x010101), strength * (j == kDown ? 0.f : 1.f))};
        }
    }
    const auto add = [&](int a, int b, int c) {
        const float w = (p[b].x - p[a].x) * (p[c].y - p[a].y) - (p[b].y - p[a].y) * (p[c].x - p[a].x);
        tri[m++] = (uint16_t)a, tri[m++] = (uint16_t)(w >= 0 ? b : c), tri[m++] = (uint16_t)(w >= 0 ? c : b);
    };
    for (int j = 0; j < kDown; j++)
        for (int i = 0; i < kRound; i++) {
            const int a = j * (kRound + 1) + i, b = a + kRound + 1;
            add(a, a + 1, b);
            add(a + 1, b + 1, b);
        }
    gfx::picture(t, p, (kRound + 1) * (kDown + 1), tri, m);
}

} // namespace

void draw_large_bell(const View &view, const Body &body, const Shine &s)
{
    Point edge[96];
    const int ne = outline(view, body, edge, 96);
    const Point middle = view(body.at + body.up * (0.42f * kTall * body.unit));
    const float px = view.near(body.at) * body.unit, r = kWide / 2 * px, light = s.glow * s.awake;
    gfx::shape(edge, ne, middle, 0xc21c0509u, 0x700a0406u);     /* what is behind it is seen through it, dimmed */
    draw_glass(view, body, s, false);
    draw_ribs(view, body, s, false);
    if (s.name)
        s.name->draw(view, body, false, light, s.now);
    gfx::glow(middle, r * 0.95f, r * 0.74f, alpha(kRed, 0.34f * light));
    gfx::glow(middle, r * 0.52f, r * 0.42f, alpha(kCore, 0.46f * light));
    if (s.label && s.label_in > 0)
        draw_label(view, body, s.label, s.label_in);
    else
        draw_rings(view, body, s);
    draw_glass(view, body, s, true);
    draw_ribs(view, body, s, true);
    if (s.name)
        s.name->draw(view, body, true, light, s.now);
    Inked line[96], soft[96];
    for (int i = 0; i < ne; i++) {
        line[i] = {edge[i].x, edge[i].y, std::max(1.5f, 1.9f * px), alpha(kRed, 0.92f)};
        soft[i] = {edge[i].x, edge[i].y, 15 * px, alpha(kRed, 0.20f + 0.10f * light)};
    }
    gfx::line(soft, ne, true, true);
    gfx::line(line, ne, true);
    draw_gleam(view, body, px);
    const Point top = view(body.bell(0, 0));
    gfx::glow(top, 11 * px, 11 * px, alpha(kBone, 0.35f));
    draw_spot(top, 2.6f * px, kBone);
}

namespace {

/* A tentacle seen from close by: its line, thinner to its end, the pads at its joint and its
 * end, and the light that runs down it with its tail. */
void draw_tentacle(const Strand &s, int which, bool behind, float px, float strength, const Shine &shine)
{
    const bool faint = which == 2 || which == 5;
    const float w = (faint ? 1.3f : 2.0f) * px, a = (faint ? 0.48f : 0.92f) * strength;
    float far[96], whole = 0;
    for (int i = 0; i < s.n; i++)
        far[i] = whole += i ? std::hypot(s.p[i].x - s.p[i - 1].x, s.p[i].y - s.p[i - 1].y) : 0;
    const float light = shine.light[which], lit = light * whole, tail = 34 * px;
    const bool runs = light > 0 && light < 1;
    for (int i = 0; i + 1 < s.n;) {
        int j = i;
        while (j + 1 < s.n && s.behind[j] == behind)
            j++;
        if (j > i) {
            Inked p[96];
            for (int k = i; k <= j; k++) {
                const float t = far[k] / whole, d = lit - far[k], glow = runs && d > 0 && d < tail ? 1 - d / tail : 0;
                p[k - i] = {s.p[k].x, s.p[k].y, w * (1 - 0.35f * t) * (1 + 0.6f * glow), alpha(gfx::mesh_mix(kRed, 0xffffe0e2u, glow), a + (1 - a) * glow)};
            }
            gfx::line(p, j - i + 1);
            if (!faint) {
                for (int k = 0; k <= j - i; k++)
                    p[k].width = 9 * px, p[k].color = alpha(kRed, 0.15f * strength);
                gfx::line(p, j - i + 1, false, true);
            }
        }
        i = std::max(j, i + 1);
    }
    const auto ring = [&](Point at, float r, float width, uint32_t c) {
        Inked p[20];
        for (int i = 0; i < 20; i++)
            p[i] = {at.x + r * std::cos(kPi * (float)i / 10), at.y + r * std::sin(kPi * (float)i / 10), width, c};
        gfx::line(p, 20, true);
    };
    if (s.joint >= 0 && s.behind[s.joint] == behind)
        draw_spot(s.p[s.joint], 2.6f * px, alpha(kRed, a));
    const Point end = s.p[s.n - 1];
    if (s.behind[s.n - 1] == behind) {
        const float beat = 0.5f + 0.5f * std::sin((float)std::fmod(shine.now * (1.7 + 0.13 * which), 2 * M_PI));
        gfx::glow(end, 15 * px, 15 * px, alpha(kRed, 0.34f * strength));
        draw_spot(end, (faint ? 2.4f : 3.4f) * px, alpha(kRed, a));
        if (!faint)
            ring(end, (6.4f + 1.6f * beat) * px, 0.9f * px, alpha(kRed, (0.55f - 0.3f * beat) * strength));
    }
    if (runs)
        draw_light(s, behind, light, 2.5f * px);
}

/* An arm: four strands, woven round each other. */
void draw_lace(const View &view, const Vec *rope, int arm, const Body &body, const Stand *box, bool behind, float px, float strength, double now)
{
    for (int k = 0; k < 4; k++) {
        Strand s;
        for (int i = 0; i < 44; i++) {
            const float t = (float)i / 43, w = (2.5f + 13 * std::pow(std::max(0.f, std::sin(kPi * (t * 0.94f + 0.06f))), 0.8f)) * (1 - 0.3f * t) * body.unit;
            const float node = t * (kNodes - 1);
            const Vec p = on_rope(rope, node), along = on_rope(rope, node + 0.3f) - on_rope(rope, node - 0.3f);
            const Vec side = unit(cross(along, view.eye));
            const float a = t * 15 - (float)std::fmod(now * 0.9, 2 * M_PI) + kPi / 2 * (float)k + (float)arm;
            const Vec at = p + (side * std::sin(a) + view.eye * (0.6f * std::cos(a))) * w;
            s.p[s.n] = view(at);
            s.behind[s.n++] = box && box->hides(p, view.eye);
        }
        for (int i = 0; i + 1 < s.n;) {
            int j = i;
            while (j + 1 < s.n && s.behind[j] == behind)
                j++;
            if (j > i) {
                Inked p[96];
                for (int q = i; q <= j; q++) {
                    const float t = (float)q / 43;
                    p[q - i] = {s.p[q].x, s.p[q].y, 1.05f * px, alpha(kBone, 0.50f * strength * (1 - 0.75f * t) * clamp01(t * 8 + 0.3f))};
                }
                gfx::line(p, j - i + 1);
            }
            i = std::max(j, i + 1);
        }
    }
}

/* The fine threads between the tentacles, each going with the two beside it. */
void draw_threads(const View &view, const Vec (*rope)[kNodes], const Body &body, float px, float strength, const Shine &s, bool near)
{
    constexpr int kThreads = 24;
    for (int k = 0; k < kThreads; k++) {
        const float turn = ((float)k + 0.5f) / kThreads, at = turn * kTentacles - 0.5f, angle = 2 * kPi * turn;
        const float facing = dot(body.round(angle), view.eye);
        if ((facing > 0) != near)
            continue;
        const int a = ((int)std::floor(at) + kTentacles) % kTentacles, b = (a + 1) % kTentacles;
        const float f = at - std::floor(at), reach = 0.42f + 0.55f * (float)((k * 7) % 11) / 10;
        const Vec root = body.bell(1, angle, 12 * std::fabs(std::sin(angle * kLobes / 2))), off = root - mix(rope[a][0], rope[b][0], f);
        Inked p[26];
        const float run = (float)std::fmod(s.now * (0.16 + 0.02 * (k % 4)) + 0.37 * k, 1.0);
        for (int i = 0; i < 26; i++) {
            const float t = (float)i / 25, node = t * reach * (kNodes - 1), d = run - t;
            const Vec q = mix(on_rope(rope[a], node), on_rope(rope[b], node), f) + off * ((1 - t) * (1 - t)) +
                          Vec{drift(s.now * 0.4 - t * 1.6, 300 + 2 * (uint32_t)k), 0, drift(s.now * 0.4 - t * 1.6, 301 + 2 * (uint32_t)k)} * (34 * t * body.unit);
            const Point c = view(q);
            const float glow = d > 0 && d < 0.16f ? 1 - d / 0.16f : 0.f;
            p[i] = {c.x, c.y, (0.95f - 0.35f * t) * px, alpha(gfx::mesh_mix(kRed, kBone, glow), strength * (near ? 0.52f : 0.30f) * (1 - 0.6f * t) + 0.55f * glow * strength)};
        }
        gfx::line(p, 26);
        draw_spot({p[25].x, p[25].y}, 1.3f * px, alpha(kRed, 0.7f * strength * (near ? 1.f : 0.6f)));
    }
}

} // namespace

namespace {

/* What is in the console, seen through its glass: a wheel that turns, the board with its
 * traces, a light running along them when it is on, and the fins below. */
struct Works {
    float on, fan, line;
    double now;
};

void draw_works(const View &view, const Stand &stand, const void *with)
{
    const Works &w = *(const Works *)with;
    const auto on_it = [&](float x, float y, float z) { return view(stand(shaped({x, y, z}))); };
    const float strong = 0.30f + 0.45f * w.on;
    const auto wire = [&](const float (*at)[2], int n, float x, float width, uint32_t c) {      /* up, and to the narrow side with the light */
        Point p[8];
        for (int i = 0; i < n; i++)
            p[i] = on_it(x, at[i][0], at[i][1]);
        gfx::stroke(p, n, width, c, c);
    };
    /* the board, against its other wide side */
    static const float trace[5][5][2] = {{{8, -13}, {17, -13}, {20, -10}, {36, -10}, {39, -7}}, {{8, -9}, {14, -9}, {18, -5}, {30, -5}, {30, -5}},
                                         {{8, 13}, {24, 13}, {28, 9}, {41, 9}, {41, 9}}, {{8, 9}, {19, 9}, {22, 6}, {33, 6}, {36, 3}}, {{8, 2}, {12, 2}, {15, -1}, {40, -1}, {42, 1}}};
    for (int k = 0; k < 5; k++) {
        wire(trace[k], 5, 4.5f, w.line * 0.42f, alpha(kRed, 0.75f * strong));
        draw_spot(on_it(4.5f, trace[k][4][0], trace[k][4][1]), w.line * 0.75f, alpha(kRed, strong));
        const float t = (float)std::fmod(w.now * (0.5 + 0.11 * k) + 0.31 * k, 1.0) * 4;
        const int i = std::min(3, (int)t);
        const float f = t - (float)i, y = trace[k][i][0] + (trace[k][i + 1][0] - trace[k][i][0]) * f, z = trace[k][i][1] + (trace[k][i + 1][1] - trace[k][i][1]) * f;
        const Point at = on_it(4.5f, y, z);
        gfx::glow(at, w.line * 4, w.line * 4, alpha(kCore, 0.7f * w.on));
        draw_spot(at, w.line * 0.8f, alpha(0xffffffffu, 0.9f * w.on));
    }
    for (int i = 0; i < 7; i++) {
        const float z = -12.5f + 2.1f * (float)i, fin[2][2] = {{3.5f, z}, {7, z}};
        wire(fin, 2, 1, w.line * 0.5f, alpha(kBone, 0.55f * strong));
    }
    /* the wheel, in the middle of it */
    constexpr float y = 27, z = 0.5f, r = 10.5f;
    const auto on_wheel = [&](float angle, float far) { return on_it(-1.5f, y + far * std::sin(angle), z + far * std::cos(angle)); };
    Point p[40];
    for (const float far : {r + 1.2f, 3.1f}) {
        for (int i = 0; i < 40; i++)
            p[i] = on_wheel(2 * kPi * (float)i / 40, far);
        gfx::stroke(p, 40, w.line * 0.55f, alpha(kBone, 0.8f * strong), alpha(kBone, 0.8f * strong), true);
    }
    for (int k = 0; k < 9; k++) {
        for (int i = 0; i < 8; i++) {
            const float t = (float)i / 7;
            p[i] = on_wheel(w.fan + 2 * kPi * (float)k / 9 + 0.75f * t * t, 3.1f + (r - 3.1f) * t);
        }
        gfx::stroke(p, 8, w.line * 0.6f, alpha(kCore, strong), alpha(kRed, strong));
    }
    gfx::glow(on_it(-1.5f, y, z), 11 * stand.scale * view.size, 13 * stand.scale * view.size, alpha(kCore, 0.12f + 0.42f * w.on));
}

} // namespace

void draw_large_console(const View &view, const Stand &stand, Vec lamp, float strength, const Shine &s)
{
    const float line = std::max(1.6f, 0.50f * view.near(stand.at) * stand.scale);
    const Works works{s.on, s.fan, line, s.now};
    draw_console(view, stand, lamp, strength, s.on, line, draw_works, &works);
    if (s.gold >= 0) {                  /* JELLY5_FRIENDS_V1 */
        gfx::push_plain();
        draw_cartridge(view, stand, s.now, line, 1, s.gold);
        gfx::pop_plain();
    }
}

void draw_large(const View &view, const Body &body, const Vec (*rope)[kNodes], const Stand *box, const Shine &s)
{
    const float px = view.near(body.at) * body.unit, wound = smoothstep(s.wound), awake = 0.45f + 0.55f * s.awake;
    const Point heart = view(body.at + body.up * (0.35f * kTall * body.unit));
    gfx::glow(heart, 360 * px, 330 * px, alpha(kRed, 0.13f * s.glow * s.awake));
    Strand strand[kTentacles];
    float facing[kTentacles];
    for (int i = 0; i < kTentacles; i++) {
        strand[i] = strand_of(view, rope[i], i, body.unit, 0.75f * wound, box, 4.5f);
        facing[i] = dot(body.round(2 * kPi * ((float)i + 0.5f) / kTentacles), view.eye);
    }
    const auto strands = [&](bool behind) {
        for (const bool near : {false, true}) {
            if (!behind && wound < 1)
                draw_threads(view, rope, body, px, awake * (1 - wound), s, near);
            if (near && wound < 1)
                for (int k = 0; k < kArms; k++)
                    draw_lace(view, rope[kTentacles + k], k, body, box, behind, px, awake * (1 - 0.8f * wound), s.now);
            for (int i = 0; i < kTentacles; i++)
                if ((facing[i] > 0) == near && !(s.bare >> i & 1))
                    draw_tentacle(strand[i], i, behind, px, awake * (near ? 1.f : 0.72f), s);
        }
    };
    if (!box) {
        strands(false);
        draw_large_bell(view, body, s);
        return;
    }
    const bool bell_behind = wound < 0.5f && dot(body.at - box->at, view.eye) < 5;
    strands(true);
    if (bell_behind) {
        strands(false);
        draw_large_bell(view, body, s);
    }
    draw_large_console(view, *box, body.at + body.up * (0.15f * kTall * body.unit), 1.35f * s.glow * s.awake, s);
    if (!bell_behind) {
        strands(false);
        draw_large_bell(view, body, s);
    }
}

} // namespace jelly
} // namespace ui
