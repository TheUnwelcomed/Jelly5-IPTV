/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_HALL_V1: see hall.h.
 */
#include "ui/hall.h"
#include "app/spawn.h"
#include "gfx/art.h"
#include "gfx/gfx.h"
#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/company.h"
#include "ui/hall_seen.h"
#include "ui/jelly_draw.h"
extern "C" {
#include "ui_assets.h"
#include "ui_image.h"
}

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unistd.h>
#include <vector>

namespace ui {
namespace hall {

using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

namespace {

/* --- what pack_seat.py has written --------------------------------------------------------------------- */

constexpr int kTile = 64, kEdge = 2, kAcross = 32;     /* a tile on a page, how much of it is its neighbours', tiles across */
constexpr int kPages = 8;                              /* at most so many of each kind */
constexpr int kNet = 64;                               /* the net of light, so many places each way: 8 metres */

struct Part {
    char name[9] = {};
    int kind = 0, n = 1, group = 0, w = 0, h = 0;
    float a0 = 0, e1 = 0, each = 1;
    uint32_t first = 0, many = 0;
};
struct Tile {
    Place mid;                          /* all of it is within r of there */
    float r = 0;
    uint32_t dot = 0;                   /* its first corner */
    uint16_t base = 0, lit = 0xffff;    /* where its pictures are: tiles, page after page */
    uint8_t tx = 0, ty = 0, bw = 0, bh = 0, n = 1;
};
struct Sites {
    std::vector<Part> parts;
    std::vector<Tile> tiles;
    std::vector<float> x, y, z;         /* the corners of what is on them */
    std::vector<uint8_t> side, deep;    /* where from the screen's light falls on each (8 by 8), and how far off it is (quarters of a metre) */
    std::vector<uint16_t> net;
    std::vector<Place> mark[Marks];
    std::vector<float> strong[Marks];
    int pages = 0, lit = 0;

    bool read(const uint8_t *p, size_t size);
};

bool Sites::read(const uint8_t *p, size_t size)
{
    const uint8_t *const end = p + size;
    const auto take = [&](void *to, size_t n) {
        if ((size_t)(end - p) < n)
            return false;
        std::memcpy(to, p, n);
        p += n;
        return true;
    };
    struct Head {
        char magic[4];
        uint16_t pages, lit, parts, marks;
        uint32_t tiles;
        float corner[12];
    } head;
    static_assert(sizeof(Head) == 64, "as pack_seat.py writes it");
    if (!take(&head, sizeof head) || std::memcmp(head.magic, "J5H1", 4) || !head.pages || head.pages > kPages || head.lit > kPages || head.parts > 32 || head.tiles > 60000)
        return false;
    pages = head.pages, lit = head.lit;
    size_t dots = 0;
    for (int k = 0; k < head.parts; k++) {
        struct {
            char name[8];
            uint8_t kind, n, group, none;
            float a0, e1, each;
            uint32_t first, many;
            uint16_t w, h;
        } f;
        static_assert(sizeof f == 36, "as pack_seat.py writes it");
        if (!take(&f, sizeof f) || f.n < 1 || f.n > 16 || f.first > head.tiles || f.many > head.tiles - f.first || !(f.each > 0))
            return false;
        Part o;
        std::memcpy(o.name, f.name, 8);
        o.kind = f.kind, o.n = f.n, o.group = f.group, o.w = f.w, o.h = f.h, o.a0 = f.a0, o.e1 = f.e1, o.each = f.each, o.first = f.first, o.many = f.many;
        parts.push_back(o);
        dots += (size_t)f.many * (size_t)((f.n + 1) * (f.n + 1));
    }
    for (int k = 0; k < head.marks; k++) {
        struct {
            uint8_t kind, none[3];
            float x, y, z, strong;
        } m;
        if (!take(&m, sizeof m))
            return false;
        if (m.kind < Marks)
            mark[m.kind].push_back({m.x, m.y, m.z}), strong[m.kind].push_back(m.strong);
    }
    tiles.resize(head.tiles);
    for (Tile &t : tiles) {
        struct {
            uint8_t tx, ty, bw, bh;
            uint16_t base, lit;
        } f;
        if (!take(&f, sizeof f) || f.base >= pages * kAcross * kAcross || (f.lit != 0xffff && f.lit >= lit * kAcross * kAcross))
            return false;
        t.tx = f.tx, t.ty = f.ty, t.bw = f.bw, t.bh = f.bh, t.base = f.base, t.lit = f.lit;
    }
    if ((size_t)(end - p) < 2 * dots)
        return false;
    x.reserve(dots), y.reserve(dots), z.reserve(dots), side.reserve(dots), deep.reserve(dots), net.reserve(dots);
    for (const Part &o : parts)
        for (uint32_t k = o.first; k < o.first + o.many; k++) {
            Tile &t = tiles[k];
            t.dot = (uint32_t)x.size(), t.n = (uint8_t)o.n;
            Place lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
            for (int j = 0; j <= o.n; j++)
                for (int i = 0; i <= o.n; i++) {
                    uint16_t v = 0;
                    take(&v, 2);
                    const float far = std::exp2((float)v / 2048.f - 2), px = (float)(t.tx * (kTile - 2 * kEdge)) + (float)(t.bw * i) / (float)o.n, py = (float)(t.ty * (kTile - 2 * kEdge)) + (float)(t.bh * j) / (float)o.n;
                    float az, el;
                    if (o.kind == 0) {
                        az = (o.a0 + px / o.each) * kPi / 180, el = (o.e1 - py / o.each) * kPi / 180;
                    } else {
                        const float a = (px - (float)o.w / 2) / o.each, b = ((float)o.w / 2 - py) / o.each;
                        az = std::atan2(a, b), el = (90 - std::hypot(a, b)) * (o.kind == 1 ? kPi : -kPi) / 180;
                    }
                    const Place q{std::sin(az) * std::cos(el) * far, std::sin(el) * far, -std::cos(az) * std::cos(el) * far};
                    x.push_back(q.x), y.push_back(q.y), z.push_back(q.z);
                    lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)}, hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)};
                    /* the light of the screen: from its left or right, its top or bottom; behind one, from all of it */
                    const float ahead = clamp01((4 - q.z) / 13);
                    const float a = 3.5f + ahead * 3.5f * std::max(-1.f, std::min(1.f, q.x / 9.5f)), b = 3.5f + ahead * 3.5f * std::max(-1.f, std::min(1.f, (q.y - 1.2f) / 7));
                    side.push_back((uint8_t)((int)(b + 0.5f) * 8 + (int)(a + 0.5f)));
                    deep.push_back((uint8_t)std::min(255.f, far * 4));
                    net.push_back((uint16_t)(((int)std::floor(q.x * 8) & (kNet - 1)) | ((int)std::floor((q.z + 0.6f * q.y) * 8) & (kNet - 1)) << 6));
                }
            t.mid = {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2};
            t.r = 0.5f * std::sqrt((hi.x - lo.x) * (hi.x - lo.x) + (hi.y - lo.y) * (hi.y - lo.y) + (hi.z - lo.z) * (hi.z - lo.z)) + 1e-3f;
        }
    return true;
}

/* --- unpacking it ------------------------------------------------------------------------------------------ */

struct Job {
    Sites sites;
    gfx::Texture *base[kPages] = {}, *lit[kPages] = {};
    int rows[kPages] = {}, lit_rows[kPages] = {};
    std::atomic<int> done{0};               /* 1: all of it is there; -1: it could not be had. Its thread is through then */
    std::atomic<bool> gone{false};          /* nobody wants it any more */

    /* On the render thread, once it is done: its pictures go back. */
    void drop()
    {
        for (int k = 0; k < kPages; k++) {
            gfx::texture_release(base[k]), gfx::texture_release(lit[k]);
            base[k] = lit[k] = nullptr;
        }
    }
    void work()
    {
        const ui_asset a = ui_asset_hall(0, 0);
        done = a.data && sites.read(a.data, a.size) && pictures() ? 1 : -1;
    }

private:
    /* To the GPU; where the posters have not made room yet it waits for them. */
    gfx::Texture *up(const ui_image &i) const
    {
        for (int n = 0; n < 90 && !gone; n++) {
            if (gfx::Texture *t = gfx::texture_from_image(&i))
                return t;
            usleep(100000);
        }
        return nullptr;
    }
    bool pictures()
    {
        ui_image mask{};
        for (int k = 0; k < sites.pages; k++) {
            if (gone)
                break;
            if (k % 3 == 0) {               /* (how much is filled: three pages in one picture) */
                ui_image_free(&mask);
                const ui_asset m = ui_asset_hall(3, k / 3);
                if (!m.data || ui_image_decode(m.data, m.size, kTile * kAcross, kTile * kAcross, &mask) != 0)
                    break;
            }
            const ui_asset a = ui_asset_hall(1, k);
            ui_image i{};
            if (!a.data || ui_image_decode(a.data, a.size, kTile * kAcross, kTile * kAcross, &i) != 0 || i.w != kTile * kAcross || mask.w != i.w || i.h > mask.h) {
                ui_image_free(&i);
                break;
            }
            const int s = 8 * (k % 3);
            for (size_t n = 0; n < (size_t)i.w * (size_t)i.h; n++)
                i.px[n] = (i.px[n] & 0xffffffu) | ((mask.px[n] >> s) & 255u) << 24;
            base[k] = up(i), rows[k] = i.h;
            ui_image_free(&i);
            if (!base[k])
                break;
        }
        ui_image_free(&mask);
        for (int k = 0; k < sites.lit && !gone; k++) {
            const ui_asset a = ui_asset_hall(2, k);
            ui_image i{};
            if (a.data && ui_image_decode(a.data, a.size, kTile * kAcross, kTile * kAcross, &i) == 0 && i.w == kTile * kAcross) {
                for (size_t n = 0; n < (size_t)i.w * (size_t)i.h; n++)
                    i.px[n] &= 0xffffffu;   /* (light: it is added to what is there) */
                lit[k] = up(i), lit_rows[k] = i.h;
            }
            ui_image_free(&i);
            if (!lit[k])
                return false;
        }
        return !gone && sites.pages > 0 && base[sites.pages - 1];
    }
};

struct State {
    std::shared_ptr<Job> job;
    std::vector<std::shared_ptr<Job>> going;    /* those that are not wanted any more, until their threads are through */
    double wanted_at = -1e9, failed_at = -1e9, lit_at = 0;
    double now = 0;
    float dt = 0;
    bool shown = false;
    Anim house, page, alone, cut;
    float side[4][3] = {};
    /* what each corner's colour is taken from, this frame */
    uint8_t net[kNet * kNet] = {};
    uint8_t reveal[256] = {};
    uint32_t tint[256] = {};
    uint32_t light[64] = {};
    uint32_t white[8] = {};
    std::vector<int> lamps[Marks];      /* those that are worth a glow, the nearest first */
    float lamp_k = 1;
    struct Mote { Place at; float size, own; };
    std::vector<Mote> motes;
    /* for the log */
    double asked_at = 0, said_at = 0, spent = 0, most = 0;
    long frames = 0, corners = 0;
    char line[176] = "";
    bool told = true;
    __attribute__((format(printf, 2, 3))) void say(const char *how, ...)
    {
        va_list a;
        va_start(a, how);
        std::vsnprintf(line, sizeof line, how, a);
        va_end(a);
        told = false;
    }
};
State &st()
{
    static State s;
    return s;
}

constexpr double kKeep = 45;            /* seconds it is kept for, when nobody wants it any more */
constexpr size_t kRoom = 150u << 20;    /* so much of the pictures' memory is its own */

/* A smooth, endless pattern, 0..1: how water gathers light. */
uint8_t woven(int x, int z)
{
    static const struct Cloth {
        uint8_t v[kNet * kNet];
        Cloth()
        {
            for (int j = 0; j < kNet; j++)
                for (int i = 0; i < kNet; i++) {
                    const float u = 2 * kPi * (float)i / kNet, w = 2 * kPi * (float)j / kNet;
                    const float a = std::sin(3 * u + 1.6f * std::sin(2 * w + 0.4f)), b = std::sin(3 * w - 1.4f * std::sin(2 * u - 0.7f) + 1.9f);
                    const float c = 1 - std::min(1.f, 0.9f * std::fabs(a + b));
                    v[j * kNet + i] = (uint8_t)(255 * c * c);
                }
        }
    } cloth;
    return cloth.v[(z & (kNet - 1)) * kNet + (x & (kNet - 1))];
}

} // namespace

/* --- once a frame --------------------------------------------------------------------------------------------- */

const char *news()
{
    State &s = st();
    if (s.told)
        return nullptr;
    s.told = true;
    return s.line;
}
bool on() { return st().shown; }
float house() { return st().house.value; }
int marks(Mark kind) { return st().job && st().job->done == 1 ? (int)st().job->sites.mark[kind].size() : 0; }
Place mark(Mark kind, int i) { return i >= 0 && i < marks(kind) ? st().job->sites.mark[kind][(size_t)i] : Place{}; }

uint32_t thrown(float u)
{
    const State &s = st();
    const auto one = [&](int q) { return (uint32_t)(255 * clamp01(0.5f * (s.side[2][q] + (s.side[3][q] - s.side[2][q]) * u) + 0.25f * (s.side[0][q] + s.side[1][q]))); };
    return 0xff000000u | one(0) << 16 | one(1) << 8 | one(2);
}

/* Which of the lamps are worth a glow of their own: those that are seen as more than a point. */
static void choose_lamps(State &s)
{
    const Sites &o = s.job->sites;
    for (int k = Lamp0; k <= Lamp5; k++) {
        s.lamps[k].clear();
        std::vector<std::pair<float, int>> all;
        for (size_t i = 0; i < o.mark[k].size(); i++) {
            const Place &p = o.mark[k][i];
            all.push_back({-o.strong[k][i] / (p.x * p.x + p.y * p.y + p.z * p.z), (int)i});
        }
        std::sort(all.begin(), all.end());
        for (size_t i = 0; i < std::min(all.size(), (size_t)(k == Lamp0 ? 90 : 34)); i++)
            s.lamps[k].push_back(all[i].second);
    }
}

void tick(const Now &n)
{
    State &s = st();
    s.now = n.now, s.dt = std::min(0.1f, std::max(0.f, n.dt));
    if (n.wanted)
        s.wanted_at = n.now;
    if (n.wanted && !s.job && n.now - s.failed_at > 20) {
        s.asked_at = art::now();
        art::hold(kRoom);                   /* (the posters make room for it) */
        s.job = std::make_shared<Job>();
        const std::shared_ptr<Job> job = s.job;
        if (!jelly5::spawn([job] { job->work(); }))
            job->done = -1;
    }
    const auto goes = [&] {
        s.job->gone = true;
        s.going.push_back(std::move(s.job));
        s.job.reset();
        company::leave();
        art::hold(0);
    };
    if (s.job && s.job->done < 0)           /* the dim room, then; and again in a while */
        goes(), s.failed_at = n.now, s.say("hall: it cannot be had; the dim room, then");
    if (s.job && !n.wanted && n.now - s.wanted_at > kKeep)
        goes(), s.say("hall: given back");
    for (size_t i = s.going.size(); i-- > 0;)
        if (s.going[i]->done != 0)
            s.going[i]->drop(), s.going.erase(s.going.begin() + (long)i);
    const bool there = s.job && s.job->done == 1 && n.wanted;
    if (there && !s.shown) {                /* one comes in in the dark, and then the lamps are lit */
        s.lit_at = n.now + 0.4;
        s.house.snap(n.film ? 0.f : 1.f);
        choose_lamps(s);
        company::enter(n.now);
        const Sites &o = s.job->sites;
        s.say("hall: there, %.1f s after it was asked for: %d and %d pages, %zu tiles, %zu corners", art::now() - s.asked_at, o.pages, o.lit, o.tiles.size(), o.x.size());
        s.said_at = n.now, s.spent = s.most = 0, s.frames = 0, s.corners = s_corners_put;
    }
    if (there != s.shown) {
        s.shown = there;
        const evo_agc_vr_hall_t h{draw, kScreenFar, std::atan(kScreenX / kScreenFar), (kScreen0 + kScreen1) / 2};
        evo_agc_vr_set_hall(there ? &h : nullptr);
    }
    if (!there)
        return;
    if (n.now - s.said_at > 30 && s.frames > 0) {
        s.say("hall: %.1f ms a frame for both eyes, %.1f at most; %ld corners; %zu friends%s", 1000 * s.spent / (double)s.frames, 1000 * s.most, (s_corners_put - s.corners) / s.frames,
              company::brood() ? company::brood()->all().size() : (size_t)0, n.film ? "; a film" : "");
        s.said_at = n.now, s.spent = s.most = 0, s.frames = 0, s.corners = s_corners_put;
    }
    s.house.to(n.film ? n.rests ? 0.45f : 0.f : n.page ? 0.6f + 0.4f * n.lamps : n.lamps);
    s.house.step(s.dt, n.film ? 0.9f : 1.6f);
    s.page.to(n.page ? 1.f : 0.f);
    s.page.step(s.dt, 3);
    s.alone.to(n.asleep);
    s.alone.step(s.dt, 0.7f);
    s.cut.to(n.film ? clamp01(evo_agc_vr_film_cut()) : 0.f);
    s.cut.step(s.dt, 1.1f);
    if (n.film) {
        evo_agc_vr_film_light(s.side);
    } else {                                /* (the menus: what is on the screen says so itself) */
        const float ease = 1 - std::exp(-5 * s.dt);
        for (int q = 0; q < 3; q++) {
            const auto of = [&](uint32_t c) { return 0.82f * (float)((c >> (16 - 8 * q)) & 255u) / 255; };
            const float to[4] = {of(n.screen[1]), of(n.screen[1]), of(n.screen[0]), of(n.screen[2])};
            for (int k = 0; k < 4; k++)
                s.side[k][q] += (to[k] - s.side[k][q]) * ease;
        }
    }
    gfx::texture_sharp(nullptr, s.white);

    /* how bright each place is: the lamps, all of them, and the water that moves over it */
    const float lamps = 0.27f + 0.73f * smoothstep(s.house.value), back = 1 - 0.42f * s.page.value * (1 - 0.8f * s.alone.value);
    const float all = 255 * lamps * back, amp = 0.13f + 0.05f * s.alone.value;
    const int x0 = (int)std::floor(n.now * 2.3), z0 = (int)std::floor(n.now * 1.6), x1 = (int)std::floor(-n.now * 1.7), z1 = (int)std::floor(n.now * 2.1);
    const float fx0 = (float)(n.now * 2.3 - x0), fx1 = (float)(-n.now * 1.7 - x1);
    for (int j = 0; j < kNet; j++)
        for (int i = 0; i < kNet; i++) {
            const float a = (float)woven(i + x0, j + z0) * (1 - fx0) + (float)woven(i + x0 + 1, j + z0) * fx0, b = (float)woven(i + x1, j + z1 + 17) * (1 - fx1) + (float)woven(i + x1 + 1, j + z1 + 17) * fx1;
            s.net[j * kNet + i] = (uint8_t)std::min(255.f, all * (1 - amp + amp * (a + b) / 300));
        }
    /* and how far out from here they have been lit */
    const float out = (float)(n.now - s.lit_at) * 11;
    for (int d = 0; d < 256; d++)
        s.reveal[d] = (uint8_t)(255 * smoothstep((out - 0.25f * (float)d) / 9 + 0.5f));
    /* a little of the film's own colour in the dark; and dusk, when the place is alone */
    const float warm = 0.5f + 0.5f * drift(n.now * 0.05, 91);
    for (int v = 0; v < 256; v++) {
        const float r = (float)v * (0.97f + 0.05f * warm), g = (float)v * (0.99f - 0.01f * warm), b = (float)v * (1.00f - 0.04f * warm);
        s.tint[v] = 0xff000000u | (uint32_t)std::min(255.f, r) | (uint32_t)std::min(255.f, g) << 8 | (uint32_t)std::min(255.f, b) << 16;
    }
    const float film = 0.62f + 0.38f * (1 - s.house.value);
    for (int j = 0; j < 8; j++)
        for (int i = 0; i < 8; i++) {
            const float u = (float)i / 7, v = (float)j / 7;
            uint32_t c = 0;
            for (int q = 0; q < 3; q++) {
                const float across = s.side[2][q] + (s.side[3][q] - s.side[2][q]) * u, up = s.side[1][q] + (s.side[0][q] - s.side[1][q]) * v;
                const float mean = 0.25f * (s.side[0][q] + s.side[1][q] + s.side[2][q] + s.side[3][q]);
                c |= (uint32_t)(255 * clamp01(film * (0.42f * across + 0.30f * up + 0.34f * mean))) << (8 * q);
            }
            s.light[j * 8 + i] = c;
        }
    if (s.motes.empty()) {                  /* what floats in the water: the nearer one looks, the more there is */
        uint32_t r = 2463534242u;
        const auto g = [&] { r ^= r << 13, r ^= r >> 17, r ^= r << 5; return (float)(r >> 8) / 16777216.f; };
        for (int i = 0; i < 420; i++)
            s.motes.push_back({{10 * g() - 5, 6 * g() - 2.6f, 10 * g() - 5}, 0.0022f + 0.0045f * g() * g(), 40 * g()});
    }
    company::Around a;
    a.now = n.now, a.dt = s.dt, a.film = n.film, a.page = n.page, a.house = s.house.value, a.asleep = n.asleep;
    company::live(a);
}

/* --- for one eye ---------------------------------------------------------------------------------------------- */

namespace {

std::vector<float> s_x, s_y;                /* the corners in sight, where the eye sees them */
std::vector<uint8_t> s_ok;
struct Seen {
    const Tile *t;
    uint32_t at;                            /* its first corner there */
    bool whole;                             /* all of it is before the eye */
};
std::vector<Seen> s_seen;

/* Which tiles of a part the eye has before it, and where. */
void look(const State &s, const Sees &e, const Part &p)
{
    const Sites &o = s.job->sites;
    s_seen.clear();
    size_t n = 0;
    for (uint32_t k = p.first; k < p.first + p.many; k++) {
        const Tile &t = o.tiles[k];
        const Place m = e.own(t.mid);
        if (e.misses(m, t.r))
            continue;
        s_seen.push_back({&t, (uint32_t)n, m.z - t.r > 0.12f * (std::sqrt(m.x * m.x + m.y * m.y + m.z * m.z) + t.r)});
        n += (size_t)((t.n + 1) * (t.n + 1));
    }
    s_x.resize(n), s_y.resize(n), s_ok.resize(n);
    const float(&r)[3][3] = e.e.row;
    for (const Seen &v : s_seen) {
        const int m = (v.t->n + 1) * (v.t->n + 1);
        const float *X = &o.x[v.t->dot], *Y = &o.y[v.t->dot], *Z = &o.z[v.t->dot];
        float *px = &s_x[v.at], *py = &s_y[v.at];
        uint8_t *ok = &s_ok[v.at];
        const float ax = e.e.at[0], ay = e.e.at[1], az = e.e.at[2], kx = e.ax, ky = e.ay, bx = e.bx, by = e.by;
        for (int i = 0; i < m; i++) {
            const float x = X[i] - ax, y = Y[i] - ay, z = Z[i] - az;
            const float ex = r[0][0] * x + r[0][1] * y + r[0][2] * z, ey = r[1][0] * x + r[1][1] * y + r[1][2] * z, d = -(r[2][0] * x + r[2][1] * y + r[2][2] * z);
            const float inv = 1 / (d > 1e-3f ? d : 1e-3f);
            px[i] = ex * inv * kx + bx, py[i] = ey * inv * ky + by;
            ok[i] = v.whole || d * d > 0.0144f * (ex * ex + ey * ey + d * d);
        }
        if (!v.whole)
            for (int i = 0; i < m; i++) {
                const float x = X[i] - ax, y = Y[i] - ay, z = Z[i] - az;
                if (-(r[2][0] * x + r[2][1] * y + r[2][2] * z) <= 0.02f)
                    ok[i] = 0;
            }
    }
}

/* Those tiles, with the one picture on them or the other. */
void paint(const State &s, bool lit)
{
    const Sites &o = s.job->sites;
    size_t from = 0;
    while (from < s_seen.size()) {
        /* as many as are on the same page, and as sixteen bits count */
        int page = -1;
        uint32_t dots = 0, corners = 0;
        size_t to = from;
        for (; to < s_seen.size(); to++) {
            const Tile &t = *s_seen[to].t;
            const uint16_t at = lit ? t.lit : t.base;
            if (at == 0xffff)
                continue;
            const int own = at / (kAcross * kAcross);
            const uint32_t m = (uint32_t)((t.n + 1) * (t.n + 1));
            if ((page >= 0 && own != page) || dots + m > 65000)
                break;
            page = own, dots += m, corners += (uint32_t)(6 * t.n * t.n);
        }
        evo_agc_vr_dot_t *v = nullptr;
        uint16_t *ix = nullptr;
        uint32_t td[8];
        const gfx::Texture *tex = page < 0 ? nullptr : lit ? s.job->lit[page] : s.job->base[page];
        if (!dots || !tex || !gfx::texture_sharp(tex, td) || evo_agc_vr_hall_room(dots, corners, &v, &ix) != 0) {
            from = std::max(to, from + 1);
            continue;
        }
        const float across = 1 / (float)(kTile * kAcross), down = 1 / (float)(lit ? s.job->lit_rows[page] : s.job->rows[page]);
        uint32_t nv = 0, ni = 0;
        for (size_t k = from; k < to; k++) {
            const Seen &q = s_seen[k];
            const Tile &t = *q.t;
            const uint16_t at = lit ? t.lit : t.base;
            if (at == 0xffff)
                continue;
            const int n = t.n, w = n + 1, cell = at % (kAcross * kAcross);
            const float u0 = (float)(cell % kAcross * kTile + kEdge) * across, v0 = (float)(cell / kAcross * kTile + kEdge) * down;
            const float du = (float)t.bw / (float)n * across, dv = (float)t.bh / (float)n * down;
            const float *px = &s_x[q.at], *py = &s_y[q.at];
            const uint8_t *side = &o.side[t.dot], *deep = &o.deep[t.dot];
            const uint16_t *net = &o.net[t.dot];
            evo_agc_vr_dot_t *d = v + nv;
            for (int j = 0, i = 0; j < w; j++)
                for (int h = 0; h < w; h++, i++) {
                    d[i].x = px[i], d[i].y = py[i], d[i].u = u0 + du * (float)h, d[i].v = v0 + dv * (float)j;
                    d[i].rgba = lit ? s.light[side[i]] : s.tint[(uint32_t)s.net[net[i]] * s.reveal[deep[i]] >> 8];
                }
            const uint8_t *ok = &s_ok[q.at];
            for (int j = 0; j < n; j++)
                for (int h = 0; h < n; h++) {
                    const int a = j * w + h, b = a + 1, c = a + w, e = c + 1;
                    if (!q.whole && !(ok[a] && ok[b] && ok[c] && ok[e]))
                        continue;
                    const uint16_t one[6] = {(uint16_t)(nv + (uint32_t)a), (uint16_t)(nv + (uint32_t)b), (uint16_t)(nv + (uint32_t)c), (uint16_t)(nv + (uint32_t)b), (uint16_t)(nv + (uint32_t)e), (uint16_t)(nv + (uint32_t)c)};
                    std::memcpy(ix + ni, one, sizeof one);
                    ni += 6;
                }
            nv += (uint32_t)(w * w);
        }
        if (ni)
            evo_agc_vr_hall_put(nv, ni, td, 1), s_corners_put += nv;
        from = to;
    }
}

void part(const State &s, const Sees &e, const Part &p)
{
    look(s, e, p);
    paint(s, false);
    paint(s, true);
}

/* The screen, with nothing on it. */
void canvas(const State &s, const Sees &e)
{
    constexpr int nx = 12, ny = 7;
    evo_agc_vr_dot_t *v = nullptr;
    uint16_t *ix = nullptr;
    evo_agc_vr_dot_t d[(nx + 1) * (ny + 1)];
    bool ok[(nx + 1) * (ny + 1)], any = false;
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            const int k = j * (nx + 1) + i;
            const Place o = e.own({kScreenX * 1.012f * (2 * (float)i / nx - 1), (kScreen0 + kScreen1) / 2 + 1.02f * (kScreen1 - kScreen0) * (0.5f - (float)j / ny), -kScreenFar - 0.01f});
            ok[k] = o.z > 0.12f * std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z);
            any = any || ok[k];
            d[k] = {ok[k] ? e.x(o) : 0, ok[k] ? e.y(o) : 0, 0xff040303u, 0.5f, 0.5f};
        }
    if (!any || evo_agc_vr_hall_room((nx + 1) * (ny + 1), 6 * nx * ny, &v, &ix) != 0)
        return;
    std::copy(d, d + (nx + 1) * (ny + 1), v);
    uint32_t n = 0;
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            const int a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, f = c + 1;
            if (ok[a] && ok[b] && ok[c] && ok[f])
                for (const int k : {a, b, c, b, f, c})
                    ix[n++] = (uint16_t)k;
        }
    if (n)
        evo_agc_vr_hall_put((nx + 1) * (ny + 1), n, s.white, 0);
}

/* A film that is wider than the screen: velvet comes down and up to it, with a hem of gold, as in the great
 * houses; and it is lit by the film. It hangs in folds that are never quite still. */
void velvet(const State &s, const Sees &e, Heap &heap)
{
    const float high = 0.5f * s.cut.value * (kScreen1 - kScreen0);
    if (high < 0.03f)
        return;
    constexpr int nx = 150, ny = 5;
    const float lamps = (0.27f + 0.73f * smoothstep(s.house.value)) * (1 - 0.42f * s.page.value * (1 - 0.8f * s.alone.value));
    for (const bool over : {true, false}) {
        const float edge = over ? kScreen1 : kScreen0, way = over ? -1.f : 1.f, foot = high + 0.03f;
        /* from the frame to its hem, and that: so far from the edge, and so much light on it */
        const float at[ny] = {-0.09f, 0.45f * foot, foot - 0.135f, foot - 0.130f, foot};
        const float light[ny] = {0.45f, 0.95f, 1.10f, 1.30f, 1.05f};
        const size_t first = heap.v.size();
        bool seen[ny * (nx + 1)];
        for (int j = 0; j < ny; j++)
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / nx, x = kScreenX * 1.012f * (2 * u - 1);
                const float fold = 2 * kPi * x / 0.43f + 1.1f * std::sin(1.7f * x + (over ? 0.f : 2.f)) + 0.45f * drift(s.now * 0.23 + 0.35 * x, over ? 901 : 902);
                const float deep = std::cos(fold), y = edge + way * (at[j] + (at[j] > 0.2f ? 0.022f * deep : 0));
                const Place o = e.own({x, y, -kScreenFar + 0.02f * (1 + deep)});
                const int k = j * (nx + 1) + i;
                seen[k] = o.z > 0.12f * std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z);
                const uint32_t film = thrown(u);
                const float shade = light[j] * (0.60f + 0.40f * deep), own = lamps * shade, by = 0.42f * (0.35f + 0.65f * (float)j / (ny - 1)) * (0.7f + 0.3f * deep);
                const bool gold = j >= 3;
                const auto one = [&](float c, int sh) { return (uint32_t)std::min(255.f, 255 * c * own + c * by * (float)((film >> sh) & 255u)); };
                heap.dot(seen[k] ? e.x(o) : 0, seen[k] ? e.y(o) : 0, 0xff000000u | one(gold ? 0.92f : 0.56f, 16) | one(gold ? 0.64f : 0.045f, 8) << 8 | one(gold ? 0.24f : 0.075f, 0) << 16);
            }
        for (int j = 0; j + 1 < ny; j++)
            for (int i = 0; i < nx; i++) {
                const int a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1;
                if (seen[a] && seen[b] && seen[c] && seen[d])
                    for (const int q : {a, b, c, b, d, c})
                        heap.i.push_back((uint16_t)(first + (size_t)q));
            }
    }
}

constexpr uint32_t kGlow[6] = {0xffff6a24u, 0xffffc890u, 0xff28b4ffu, 0xff8c46ffu, 0xff28ff96u, 0xffff4696u};

/* The lamps: each has a light about it that is never quite the same, and stays when the house goes dark. */
void lamps(const State &s, const Sees &e, Heap &heap, bool near)
{
    const Sites &o = s.job->sites;
    const float house = 0.34f + 0.66f * smoothstep(s.house.value), back = 1 - 0.35f * s.page.value * (1 - 0.8f * s.alone.value);
    const auto lit = [&](const Place &p) { return (float)s.reveal[(int)std::min(255.f, 4 * std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z))] / 255.f; };
    for (int k = Lamp0; k <= Lamp5; k++)
        for (const int i : s.lamps[k]) {
            const Place &p = o.mark[k][(size_t)i];
            const float d = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            if ((d < 3.4f) != near)
                continue;
            const uint32_t own = (uint32_t)(k * 1000 + i);
            const float strong = o.strong[k][(size_t)i], breath = k <= Lamp1 ? 0.80f + 0.20f * drift(s.now * 5.2, own) + 0.12f * drift(s.now * 1.1, own + 7) : 0.72f + 0.40f * drift(s.now * 0.35, own);
            const float r = std::min(2.2f, 0.16f + 0.26f * std::sqrt(strong));
            heap.glow(e, p, r, as_light(kGlow[k], (0.13f + 0.15f * (1 - s.house.value)) * breath * lit(p) * back * (k <= Lamp1 ? house : 0.55f + 0.45f * house)));
        }
    for (const Mark kind : {Torch, Lantern, Gate})
        for (size_t i = 0; i < o.mark[kind].size(); i++) {
            const Place &p = o.mark[kind][i];
            const float d = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            if ((d < 3.4f) != near)
                continue;
            const uint32_t own = (uint32_t)(9000 + 100 * kind) + (uint32_t)i;
            const float flame = 0.86f + 0.22f * drift(s.now * 7.1, own) + 0.12f * drift(s.now * 2.3, own + 50), k = flame * lit(p) * back;
            const float r = kind == Gate ? 1.5f : kind == Lantern ? 1.05f : 0.34f;
            heap.glow(e, p, r, as_light(0xffff8a38u, 0.42f * k * house));
            heap.glow(e, {p.x + 0.02f * drift(s.now * 3, own + 3), p.y + 0.12f * r * flame, p.z}, 0.30f * r, as_light(0xffffe0a0u, 0.85f * k * (0.4f + 0.6f * house)));
        }
}

/* Light that comes down through the water, in shafts that go slowly over the place. */
void shafts(const State &s, const Sees &e, Heap &heap)
{
    for (int i = 0; i < 7; i++) {
        const uint32_t own = 300 + 11 * (uint32_t)i;
        const float a = 2 * kPi * ((float)i + 0.5f) / 7 + 0.35f * drift(s.now * 0.021, own), far = 9 + 6 * (0.5f + 0.5f * drift(s.now * 0.013, own + 1));
        const float strong = clamp01(0.45f + 0.75f * drift(s.now * 0.09, own + 2)) * (0.30f + 0.70f * smoothstep(s.house.value)) * (float)s.reveal[200] / 255.f * (1 - 0.35f * s.page.value);
        if (strong < 0.02f)
            continue;
        const Place top{far * 0.35f * std::sin(a), 27, -far * 0.35f * std::cos(a)}, foot{far * std::sin(a + 0.12f), -4.4f, -far * std::cos(a + 0.12f)};
        /* across it, as the eye sees it */
        const Place d{foot.x - top.x, foot.y - top.y, foot.z - top.z}, m{(top.x + foot.x) / 2 - e.e.at[0], (top.y + foot.y) / 2 - e.e.at[1], (top.z + foot.z) / 2 - e.e.at[2]};
        Place c{d.y * m.z - d.z * m.y, d.z * m.x - d.x * m.z, d.x * m.y - d.y * m.x};
        const float l = std::max(1e-3f, std::sqrt(c.x * c.x + c.y * c.y + c.z * c.z));
        c = {c.x / l, c.y / l, c.z / l};
        constexpr int nx = 6, ny = 10;
        Place at[(nx + 1) * (ny + 1)];
        bool seen[(nx + 1) * (ny + 1)];
        const uint16_t first = (uint16_t)heap.v.size();
        for (int j = 0; j <= ny; j++)
            for (int k = 0; k <= nx; k++) {
                const float t = (float)j / ny, x = 2 * (float)k / nx - 1, w = (0.9f + 1.5f * t) * (1 + 0.2f * drift(s.now * 0.11 + 0.3 * j, own + 5));
                const Place p{top.x + d.x * t + c.x * w * x, top.y + d.y * t + c.y * w * x, top.z + d.z * t + c.z * w * x};
                const int n = j * (nx + 1) + k;
                at[n] = e.own(p);
                seen[n] = at[n].z > 0.12f * std::sqrt(at[n].x * at[n].x + at[n].y * at[n].y + at[n].z * at[n].z);
                const float edge = (1 - x * x) * (1 - x * x) * (0.75f + 0.25f * std::sin(7 * x + 2 * (float)i)), down = std::pow(1 - t, 0.8f) * smoothstep(8 * t);
                heap.dot(seen[n] ? e.x(at[n]) : 0, seen[n] ? e.y(at[n]) : 0, as_light(0xff5cc4f0u, 0.115f * strong * edge * down));
            }
        for (int j = 0; j < ny; j++)
            for (int k = 0; k < nx; k++) {
                const int a0 = j * (nx + 1) + k, b0 = a0 + 1, c0 = a0 + nx + 1, d0 = c0 + 1;
                if (!(seen[a0] && seen[b0] && seen[c0] && seen[d0]))
                    continue;
                for (const int q : {a0, b0, c0, b0, d0, c0})
                    heap.i.push_back((uint16_t)(first + q));
            }
    }
}

/* What floats in the water: it catches the light of whatever is on. */
void motes(const State &s, const Sees &e, Heap &heap)
{
    const float up = (float)std::fmod(s.now * 0.021, 6.0), by = (float)std::fmod(s.now * 0.034, 10.0);
    uint32_t c[8];
    for (int k = 0; k < 8; k++) {
        const uint32_t film = thrown((float)k / 7);
        const auto one = [&](int sh) { return (uint32_t)std::min(255.f, 0.9f * (float)((film >> sh) & 255u) + (60.f + 60.f * s.house.value) * (sh == 0 ? 1.f : sh == 8 ? 0.86f : 0.6f)); };
        c[k] = 0xff000000u | one(16) << 16 | one(8) << 8 | one(0);
    }
    for (const State::Mote &m : s.motes) {
        const auto wrap = [](float v, float from, float l) { return from + v - from - l * std::floor((v - from) / l); };
        const float t = (float)std::fmod(s.now * 0.3 + (double)m.own, 1000.0);
        const Place p{wrap(m.at.x + by + 0.10f * std::sin(t + m.own), -5, 10), wrap(m.at.y + up + 0.06f * std::sin(0.7f * t), -2.6f, 6), wrap(m.at.z + 0.10f * std::cos(0.8f * t + m.own), -5, 10)};
        const float d = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
        if (d < 0.45f)
            continue;
        const float edge = clamp01((5 - std::max(std::fabs(p.x), std::fabs(p.z))) / 1.2f) * clamp01((d - 0.45f) / 0.5f), twinkle = 0.55f + 0.45f * std::sin(1.9f * t + 5 * m.own);
        heap.glow(e, p, m.size * (1.1f + 0.35f * d), as_light(c[(int)(7 * clamp01(0.5f + p.x / 10))], 0.55f * edge * twinkle));
    }
}

/* The water is darker behind a page, low down, where there is no screen behind what is to be read. */
void ink(const State &s, const Sees &e, Heap &heap)
{
    const float strong = 0.58f * smoothstep(s.page.value) * (1 - s.alone.value);
    if (strong < 0.01f)
        return;
    constexpr int nx = 16, ny = 9;
    bool seen[(nx + 1) * (ny + 1)];
    const uint16_t first = (uint16_t)heap.v.size();
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) {
            const float x = -46 + 92 * (float)i / nx, y = 0 - 32 * (float)j / ny;     /* degrees; the page is from -33 to 33, down to -22 */
            const float wave = 1.6f * drift(s.now * 0.13 + 0.31 * i, 811) + 1.2f * drift(s.now * 0.17 + 0.43 * j, 812);
            const float in = smoothstep((46 - std::fabs(x) + wave) / 17) * smoothstep((-y - 1 + wave) / 7) * smoothstep((31.5f + y + wave) / 9);
            const float a = x * kPi / 180, b = y * kPi / 180, d = 3.4f;
            const Place o = e.own({d * std::cos(b) * std::sin(a), d * std::sin(b), -d * std::cos(b) * std::cos(a)});
            const int k = j * (nx + 1) + i;
            seen[k] = o.z > 0.3f;
            const bool edge = i == 0 || j == 0 || i == nx || j == ny;
            heap.dot(seen[k] ? e.x(o) : 0, seen[k] ? e.y(o) : 0, (uint32_t)(255 * (edge ? 0 : strong * in)) << 24);
        }
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            const int a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1;
            if (seen[a] && seen[b] && seen[c] && seen[d])
                for (const int q : {a, b, c, b, d, c})
                    heap.i.push_back((uint16_t)(first + q));
        }
}

} // namespace

static void draw_now(State &s, const evo_agc_vr_eye_t *eye, int when)
{
    const Sees e(*eye);
    static Heap heap;
    heap.clear();
    const std::vector<Part> &parts = s.job->sites.parts;
    if (when == EVO_AGC_VR_FAR) {
        if (!eye->which)
            company::looked(-eye->row[2][0], -eye->row[2][1], -eye->row[2][2]);
        for (const Part &p : parts) {
            if (p.group)
                continue;
            if (!std::strcmp(p.name, "back"))       /* (before what is far off, behind all that stands) */
                company::draw(e, company::Swarm, 0, s.white);
            part(s, e, p);
        }
        canvas(s, e);
        velvet(s, e, heap);
        heap.put(s.white);
        lamps(s, e, heap, false);
        shafts(s, e, heap);
        heap.put(s.white);
        return;
    }
    if (when == EVO_AGC_VR_NEAR) {
        for (const Part &p : parts) {
            if (!p.group)
                continue;
            const float far = !std::strcmp(p.name, "hill") ? 1e9f : !std::strncmp(p.name, "table", 5) ? 1.15f : !std::strcmp(p.name, "own") ? 0.95f : 2.45f;
            company::draw(e, far > 1e8f ? company::Below : company::Around_, far, s.white);
            part(s, e, p);
        }
        lamps(s, e, heap, true);
        motes(s, e, heap);
        heap.put(s.white);
        company::draw(e, company::Around_, 0, s.white);
        ink(s, e, heap);
        heap.put(s.white);
        return;
    }
    company::draw(e, company::Before, 0, s.white);
}

void draw(const evo_agc_vr_eye_t *eye, int when)
{
    State &s = st();
    if (!s.shown || !s.job)
        return;
    static double frame = 0;
    const double from = art::now();
    if (!eye->which && when == EVO_AGC_VR_FAR)
        s.most = std::max(s.most, frame), frame = 0, s.frames++;
    draw_now(s, eye, when);
    const double took = art::now() - from;
    frame += took, s.spent += took;
}

} // namespace hall
} // namespace ui
