/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: what the scenes of ui/adrift.h have in them besides the jellyfish: rings on
 * the water, pictures thrown up in light, ...
 */
#include "ui/adrift_stage.h"
#include "app/i18n.h"
#include "gfx/gfx_vector.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>

namespace ui {
namespace adrift {

using namespace jelly;

/* --- rings --------------------------------------------------------------------------------------- */

bool Stage::watch_beat()
{
    const float b = jelly.beats();
    const bool now_ = beat_was < 0.30f && b >= 0.30f && b < 0.7f;
    beat_was = b;
    beats += now_;
    return now_;
}

void Stage::drift_rings()
{
    constexpr float kFast = 78, kReach = 290;
    for (Ring &r : rings) {
        const float before = r.far;
        r.far += kFast * dt;
        for (Card &c : cards) {
            const Vec d = c.at - r.at;
            const float l = std::hypot(d.x, d.z);
            if (l < before || l >= r.far || c.off <= 0.5f || c.led)
                continue;
            const float much = 1 - r.far / kReach;
            c.lit = std::max(c.lit, 0.85f * much);
            c.speed = c.speed + Vec{d.x / std::max(l, 1.f) * 16, 11, d.z / std::max(l, 1.f) * 16} * much;
            c.yaws += (c.own & 16 ? 1.f : -1.f) * 1.5f * much;
        }
    }
    rings.erase(std::remove_if(rings.begin(), rings.end(), [](const Ring &r) { return r.far > kReach; }), rings.end());
}

void Stage::draw_rings() const
{
    constexpr int kRound = 90;
    for (const Ring &r : rings) {
        const float t = r.far / 290, a = here * std::min(1.f, r.far / 40) * (1 - t) * (1 - t);
        gfx::Inked p[kRound], soft[kRound];
        for (int i = 0; i < kRound; i++) {
            const float w = 2 * kPi * (float)i / kRound;
            const Vec v = r.at + Vec{std::cos(w), 0, std::sin(w)} * r.far;
            const gfx::Point at = view(v);
            const float near = 0.55f + 0.45f * within(how_near(v) / 150, -1, 1);
            p[i] = {at.x, at.y, 1.3f + 1.2f * near, alpha(kCore, 0.85f * a * near)};
            soft[i] = {at.x, at.y, 40 + 60 * t, alpha(kRed, 0.20f * a * near)};
        }
        gfx::line(soft, kRound, true, true);
        gfx::line(p, kRound, true);
    }
}

/* --- the pictures' own way in --------------------------------------------------------------------- */

void Stage::more_cards(size_t least, float ratio, int kind)
{
    std::vector<int> can;
    for (size_t i = 0; i < titles.size(); i++) {
        const std::string &url = ratio > 1 ? titles[i].card : titles[i].poster;
        const bool there = url.empty() || (kind >= 0 && titles[i].kind != kind) || std::any_of(cards.begin(), cards.end(), [&](const Card &c) { return c.title == (int)i; });
        if (!there)
            can.push_back((int)i);
    }
    while (cards.size() < least && !can.empty()) {
        const size_t k = std::min(can.size() - 1, (size_t)(chance() * (float)can.size()));
        const Adrift::Title &title = titles[(size_t)can[k]];
        Card c;
        c.title = can[k];
        c.pic.url = ratio > 1 ? title.card : title.poster;
        c.pic.max_w = ratio > 1 ? 640 : 480;
        c.pic.max_h = ratio > 1 ? 360 : 720;
        c.pic.r = ratio > 1 ? gfx::Rect{0, 0, 400, 225} : gfx::Rect{0, 0, 240, 360};
        c.pic.radius = 14;
        c.pic.opacity = 1;
        can.erase(can.begin() + (long)k);
        cards.push_back(std::move(c));
    }
}

/* --- light ---------------------------------------------------------------------------------------- */

/* From nothing to a line of light, and from the line to a picture. */
void Stage::place_light(Thrown &p) const
{
    const float wide = smoothstep(p.open / 0.4f), high = smoothstep((p.open - 0.35f) / 0.65f);
    const float w = p.w * wide / 2, h = std::max(0.35f, p.h * high / 2);
    const float x[4] = {-w, w, w, -w}, y[4] = {h, h, -h, -h};
    for (int i = 0; i < 4; i++)
        p.corner[i] = view(p.middle + view.room({x[i], y[i], 0}));
}

/* The light flutters a little, more as it comes on. */
static float flutter(double now, float open)
{
    const float rough = 1 - 0.75f * smoothstep(open);
    return 1 - rough * (0.35f + 0.35f * drift(now * 19, 940)) - 0.04f * (0.5f + 0.5f * drift(now * 9, 941));
}

void Stage::draw_beam(const Thrown &p, float strength) const
{
    if (p.open <= 0 || strength <= 0)
        return;
    const float a = strength * here * flutter(now, p.open);
    const Stand box = jelly.console();
    const gfx::Point near = view(box(shaped({0, kHigh, kHalfD - 1}))), far = view(box(shaped({0, kHigh, -kHalfD + 3})));
    const gfx::Point l = near.x < far.x ? near : far, r = near.x < far.x ? far : near;
    static const uint16_t tri[36] = {0, 1, 7, 1, 8, 7, 1, 2, 8, 2, 9, 8, 2, 3, 9, 3, 10, 9, 3, 4, 10, 4, 11, 10, 4, 5, 11, 5, 12, 11, 5, 6, 12, 6, 13, 12};
    gfx::Tinted q[14];
    for (int i = 0; i < 7; i++) {
        const float u = (float)i / 6, part = 0.55f + 0.45f * drift(now * 0.9 + i * 3.7, 942);
        q[i] = {p.corner[3].x + (p.corner[2].x - p.corner[3].x) * u, p.corner[3].y + (p.corner[2].y - p.corner[3].y) * u, alpha(kCore, 0.055f * a)};
        q[7 + i] = {l.x + (r.x - l.x) * u, l.y + (r.y - l.y) * u, alpha(0xffffd2d6u, 0.40f * a * part)};
    }
    gfx::surface(q, 14, tri, 36);
    for (int i = 0; i < 7; i++) {
        const float u = 0.5f + 0.5f * drift(now * 0.16 + i * 5.1, 943);
        gfx::Inked ray[2] = {{l.x + (r.x - l.x) * u, l.y + (r.y - l.y) * u, 3, alpha(0xffffd2d6u, 0.42f * a)},
                             {p.corner[3].x + (p.corner[2].x - p.corner[3].x) * u, p.corner[3].y + (p.corner[2].y - p.corner[3].y) * u, 26, alpha(kCore, 0.02f * a)}};
        gfx::line(ray, 2, false, true);
    }
    const gfx::Point mid{(l.x + r.x) / 2, (l.y + r.y) / 2};
    gfx::glow(mid, 150, 80, alpha(0xffffc4c9u, 0.55f * a));
}

void Stage::draw_light(const Thrown &p, const gfx::Texture *t, float strength) const
{
    if (p.open <= 0 || strength <= 0)
        return;
    constexpr int kAcross = 16, kDown = 10, kAll = (kAcross + 1) * (kDown + 1);
    const float a = strength * here * flutter(now, p.open), high = smoothstep((p.open - 0.35f) / 0.65f), flash = 1 - smoothstep((p.open - 0.3f) / 0.7f);
    const gfx::Point *c = p.corner;
    const gfx::Point mid{(c[0].x + c[2].x) / 2, (c[0].y + c[2].y) / 2};
    const float w = c[1].x - c[0].x, h = c[3].y - c[0].y;
    gfx::glow(mid, std::max(1.f, w * 0.78f), h * 0.5f + 210, alpha(kRed, 0.26f * a));
    gfx::Placed q[kAll];
    gfx::Tinted dark[kAll], over[kAll];
    static uint16_t tri[6 * kAcross * kDown];
    static bool made = false;
    if (!made) {
        made = true;
        int m = 0;
        for (int j = 0; j < kDown; j++)
            for (int i = 0; i < kAcross; i++) {
                const int o = j * (kAcross + 1) + i, n = o + kAcross + 1;
                for (const int k : {o, o + 1, n, o + 1, n + 1, n})
                    tri[m++] = (uint16_t)k;
            }
    }
    /* the rows and columns at its edges are where it thins out */
    const auto spread = [](int i, int n) { return i == 0 ? 0.f : i == n ? 1.f : 0.018f + 0.964f * (float)(i - 1) / (float)(n - 2); };
    for (int j = 0; j <= kDown; j++)
        for (int i = 0; i <= kAcross; i++) {
            const int k = j * (kAcross + 1) + i;
            const float u = spread(i, kAcross), v = spread(j, kDown), edge = i == 0 || i == kAcross || j == 0 || j == kDown ? 0.f : 1.f;
            const float shake = 1.6f * drift(now * 2.1 + v * 5, 944) * (0.3f + flash * 5);
            const float bulge = 1 + 0.018f * (1 - (2 * u - 1) * (2 * u - 1));
            const float x = c[0].x + w * u + shake, y = mid.y + (c[0].y + h * v - mid.y) * bulge;
            const float part = a * (0.30f + 0.70f * edge) * (0.93f + 0.07f * drift(now * 1.7 + v * 3, 945));
            q[k] = {x, y, u, v, alpha(0xfff2f2f2u, edge > 0 ? part : 0)};
            dark[k] = {x, y, alpha(0xff0a0305u, 0.92f * (edge > 0 ? a : 0))};
            over[k] = {x, y, alpha(0xffffe0e3u, (edge > 0 ? 1.f : 0.f) * a * flash)};
        }
    gfx::surface(dark, kAll, tri, 6 * kAcross * kDown);
    if (t && high > 0) {
        const float ia = (float)std::max(1, gfx::texture_width(t)) / (float)std::max(1, gfx::texture_height(t)), ra = p.w / p.h;
        const float ku = ia > ra ? ra / ia : 1, kv = ia > ra ? 1 : ia / ra;
        for (gfx::Placed &o : q)
            o.u = 0.5f + (o.u - 0.5f) * ku, o.v = 0.5f + (o.v - 0.5f) * kv;
        gfx::picture(t, q, kAll, tri, 6 * kAcross * kDown);
    }
    if (flash > 0)
        gfx::surface(over, kAll, tri, 6 * kAcross * kDown);
}

/* It is made of lines, one after the other lit anew; and thin corners hold it. */
void Stage::draw_light_lines(const Thrown &p, float strength) const
{
    const float high = smoothstep((p.open - 0.35f) / 0.65f), a = strength * here * high;
    if (a <= 0)
        return;
    const gfx::Point *c = p.corner;
    const float w = c[1].x - c[0].x, h = c[3].y - c[0].y, step = 6;
    const int n = std::min(180, (int)(h / step));
    static gfx::Tinted q[4 * 180];
    static uint16_t tri[6 * 180];
    const float sweep = (float)std::fmod(now * 0.17, 1.35) * h;
    for (int i = 0; i < n; i++) {
        const float y = c[0].y + step * ((float)i + 0.5f), d = (y - c[0].y - sweep) / 60, lit = d < 0 && d > -1 ? 1 + d : 0;
        const uint32_t k = lit > 0 ? alpha(0xffffdadeu, 0.10f * lit * a) : alpha(0xff000000u, 0.20f * a);
        const float x0 = c[0].x + 0.018f * w, x1 = c[1].x - 0.018f * w;
        q[4 * i] = {x0, y, k}, q[4 * i + 1] = {x1, y, k}, q[4 * i + 2] = {x1, y + 1.6f, k}, q[4 * i + 3] = {x0, y + 1.6f, k};
        const uint16_t b = (uint16_t)(4 * i), one[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
        std::copy(one, one + 6, tri + 6 * i);
    }
    if (n > 0)
        gfx::surface(q, 4 * n, tri, 6 * n);
    const float out = 13, arm = 34 * high;
    for (int i = 0; i < 4; i++) {
        const float sx = i == 0 || i == 3 ? -1.f : 1.f, sy = i < 2 ? -1.f : 1.f;
        const gfx::Point at{c[i].x + sx * out, c[i].y + sy * out}, l[3] = {{at.x - sx * arm, at.y}, at, {at.x, at.y - sy * arm}};
        gfx::stroke(l, 3, 2, alpha(kBone, 0.7f * a), alpha(kBone, 0.7f * a));
    }
}

void Stage::draw_offer(const Thrown &p, const Adrift::Title &title, bool right) const
{
    const float a = here * smoothstep((p.open - 0.75f) / 0.25f);
    if (a <= 0)
        return;
    const gfx::Point *c = p.corner;
    const int side = right ? 2 : 0;
    const float y = c[3].y, w = c[2].x - c[3].x, x = right ? c[2].x - 44 : c[3].x + 44;
    gfx::fill_vgradient({c[3].x + 0.02f * w, y - 200, 0.96f * w, 200 - 0.018f * (y - c[0].y)}, 0x00000000u, alpha(0xe6070305u, a));
    const bool station = title.kind == Adrift::Title::Station;
    gfx::text(x, y - 104, station ? T("På TV nå") : T("Noe for i kveld?"), {gfx::SemiBold, 20}, alpha(kCore, a), side);
    gfx::text(x, y - 58, title.name, {gfx::Bold, 44, w - 300}, alpha(kText, a), side);
    gfx::text(x, y - 27, title.line, {gfx::Medium, 20, w - 300}, alpha(kText2, a), side);
    draw_pad_hints(x, y + 48, {{PadButton::Cross, station ? T("Se nå") : T("Åpne")}}, side, 30, a);
}

/* --- small ones ----------------------------------------------------------------------------------- */

/* A place on its bell (x across, -1..1; y down, 0..1), from its middle, as the viewer has it. */
static Vec on_bell(const Card &c, Vec ax, Vec ay, float x, float y)
{
    const Vec az = jelly::cross(ax, ay);
    const float bend = c.bend * (0.55f + 0.75f * c.squeeze), b = bend * x, drop = bend > 0.01f ? c.w / 2 * (1 - std::cos(b)) / bend : 0;
    return ax * (bend > 0.01f ? c.w / 2 * std::sin(b) / bend : c.w / 2 * x) + ay * (c.h * (0.5f - y) - 0.8f * drop) - az * (0.5f * drop);
}

void Stage::swim_little(Little &l)
{
    Card &c = cards[l.card];
    const float every = 1.75f - 0.75f * l.effort;
    l.beat += dt * l.haste / every;
    if (l.beat >= 1) {
        l.beat -= std::floor(l.beat);
        l.haste = between(0.82f, 1.22f);
        l.depth = between(0.75f, 1.1f);
    }
    const float push = l.beat > 0.03f && l.beat < 0.36f ? std::sin(kPi * (l.beat - 0.03f) / 0.33f) : 0;
    c.squeeze = (l.beat < 0.27f ? smoothstep(l.beat / 0.27f) : 1 - smoothstep((l.beat - 0.27f) / 0.73f)) * l.depth;
    /* it goes there by its beats, and glides between them */
    const Vec way = l.there - c.at;
    const Vec want = way * std::min(1.6f, l.pace / std::max(1.f, jelly::size(way)));
    const Vec lack = want - c.speed;
    l.effort = ease(l.effort, within((jelly::size(lack) - 6) / 60, 0, 1), 3, dt);
    c.speed = c.speed + lack * (l.wake * (1 - std::exp(-(0.45f + 5.2f * push * push) * dt)));
    c.speed = c.speed + Vec{drift(t * 0.4, l.own), drift(t * 0.37, l.own + 1), drift(t * 0.43, l.own + 2)} * (12 * dt);
    c.speed.y -= 3.5f * l.wake * dt;
    for (const Card &o : cards) {                 /* and not into another */
        if (&o == &c || o.off <= 0.3f || o.faint <= 0)
            continue;
        const Vec d = c.at - o.at;
        const float far = jelly::size(d), least = 0.52f * (c.w + o.w) + 5;
        if (far < least && far > 0.01f)
            c.speed = c.speed + d * ((least - far) / far * 5 * dt);
    }
    c.speed = jelly::at_most(c.speed, 170);
    c.at = c.at + c.speed * dt;
    /* its top goes first */
    Vec lean = c.speed * 0.9f + lack * 0.25f;
    lean.y = std::max(lean.y, -20.f);
    l.up = jelly::unit(jelly::mix(l.up, jelly::unit(Vec{0, 46, 0} + lean), 1 - std::exp(-2.6f * dt)));
    c.bend = smoothstep(l.wake);
    c.upright = jelly::unit({jelly::dot(l.up, view.right), jelly::dot(l.up, view.up), 0.35f * jelly::dot(l.up, view.eye)});
    c.along = jelly::unit(jelly::cross(c.upright, Vec{0.25f * drift(t * 0.2, l.own + 3), 0, 1}));
    c.held = ease(c.held, 1, 2.5f, dt);
    c.yaw = ease(c.yaw, 2 * kPi * std::round(c.yaw / (2 * kPi)), 2, dt);
    c.lit = std::max(0.f, c.lit - 0.9f * dt);
    c.light = ease(c.light, 0.34f + 0.66f * smoothstep((how_near(c.at) + 110) / 170), 3, dt);

    /* the threads, from its lower edge */
    static const float part[Little::kThreads] = {0.62f, 0.90f, 0.72f, 1.05f, 0.68f, 0.94f, 0.58f};
    const float side = std::max(c.w, c.h);
    for (int k = 0; k < Little::kThreads; k++) {
        const Vec root = c.at + view.room(on_bell(c, c.along, c.upright, ((float)k - 3) / 3.25f, 0.97f));
        const float link = side * part[k] * 1.15f * l.wake / (Little::kKnots - 1) + 0.01f;
        Vec *p = l.thread[k], *v = l.drag[k];
        if (!l.hung)
            for (int j = 0; j < Little::kKnots; j++)
                p[j] = root, v[j] = Vec();
        p[0] = root;
        for (int j = 1; j < Little::kKnots; j++) {
            const float s = (float)j / (Little::kKnots - 1);
            const uint32_t own = l.own + 10 + 2 * (uint32_t)k;
            v[j] = v[j] * std::exp(-3.6f * dt) + (Vec{drift(t * 0.7 + s, own), 0, drift(t * 0.7 + s, own + 1)} * (90 * s) - l.up * (150 + 60 * push)) * dt;
            const Vec was = p[j];
            p[j] = p[j] + v[j] * dt;
            const Vec d = p[j] - p[j - 1];
            const float far = std::max(1e-3f, jelly::size(d));
            p[j] = p[j - 1] + d * (link / far);
            if (dt > 0)
                v[j] = jelly::at_most((p[j] - was) * (1 / dt), 400);
        }
    }
    l.hung = true;
}

void Stage::draw_threads(const Little &l) const
{
    const Card &c = cards[l.card];
    const float a = here * smoothstep(l.wake) * c.faint * (0.45f + 0.55f * c.light);
    if (a <= 0.01f || !l.hung)
        return;
    const float px = view.near(c.at) / 4.6f;
    for (int k = 0; k < Little::kThreads; k++) {
        gfx::Inked p[4 * (Little::kKnots - 1) + 1];
        int n = 0;
        const Vec *q = l.thread[k];
        for (int j = 0; j + 1 < Little::kKnots; j++) {       /* on a smooth curve through its knots */
            const Vec b = j > 0 ? q[j - 1] : q[0] * 2 - q[1], e = j + 2 < Little::kKnots ? q[j + 2] : q[j + 1] * 2 - q[j];
            for (int i = 0; i < 4 + (j + 2 == Little::kKnots); i++) {
                const float s = (float)i / 4, s2 = s * s, s3 = s2 * s;
                const gfx::Point at = view((q[j] * 2 + (q[j + 1] - b) * s + (b * 2 - q[j] * 5 + q[j + 1] * 4 - e) * s2 + (q[j] * 3 - b - q[j + 1] * 3 + e) * s3) * 0.5f);
                p[n++] = {at.x, at.y, 1.7f * px, 0};
            }
        }
        for (int i = 0; i < n; i++) {
            const float t_ = (float)i / (float)(n - 1);
            p[i].width *= 1 - 0.35f * t_;
            p[i].color = alpha(gfx::mesh_mix(kRed, kCore, 1 - t_), a * (0.95f - 0.35f * t_));
        }
        gfx::line(p, n);
        const gfx::Point end{p[n - 1].x, p[n - 1].y};
        draw_spot(end, 2.6f * px, alpha(k % 3 ? kRed : 0xffffd9dcu, a));
    }
}

} // namespace adrift
} // namespace ui
