/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_CINEMA_V1: see cinema.h.
 */
#include "ui/cinema.h"
#include "app/spawn.h"
#include "gfx/art.h"
#include "ui/anim.h"
#include "ui/attic.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
extern "C" {
#include "ui_assets.h"
#include "ui_image.h"
}

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

namespace ui {

using gfx::Point;
using gfx::Tinted;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

/* --- the picture -------------------------------------------------------------------------------- */

struct Cinema::Job {
    ui_image piece[kPieces] = {};
    float from = 1080;                      /* the front row's highest line, of 1080 */
    std::atomic<int> done{0};               /* so many of them are ready, in their order; -1: it failed */
    std::atomic<bool> gone{false};          /* nobody wants it any more */
    ~Job()
    {
        for (ui_image &i : piece)
            ui_image_free(&i);
    }

    void work()
    {
        ui_image near{};
        const ui_asset mask = ui_asset_cinema(Layers);
        if (!mask.data || ui_image_decode(mask.data, mask.size, 1920, 1080, &near) != 0 || near.w < 8 || near.h < 8) {
            ui_image_free(&near);
            done = -1;
            return;
        }
        /* the front row begins where the first of it is */
        const int w = near.w, h = near.h;
        const auto of = [&](int x, int y) { return near.px[(size_t)y * (size_t)w + (size_t)x] & 255u; };
        int y0 = h - 2;
        for (int y = 0; y < h - 2 && y0 == h - 2; y++)
            for (int x = 0; x < w; x++)
                if (of(x, y) > 40) {
                    y0 = std::max(0, y - 1);
                    break;
                }
        from = 1080.f * (float)y0 / (float)h;
        bool good = true;
        for (int l = 0; l < Layers && good && !gone; l++) {
            const ui_asset a = ui_asset_cinema(l);
            ui_image &all = piece[l], &row = piece[Layers + l];
            good = a.data && ui_image_decode(a.data, a.size, 1920, 1080, &all) == 0 && all.w == w && all.h == h && room(row, w, h - y0);
            for (int y = y0; good && y < h; y++)
                for (int x = 0; x < w; x++) {
                    const uint32_t c = all.px[(size_t)y * (size_t)w + (size_t)x], m = of(x, y);
                    const auto part = [&](int s) { return (((c >> s) & 255u) * m / 255u) << s; };
                    row.px[(size_t)(y - y0) * (size_t)w + (size_t)x] = 0xff000000u | part(0) | part(8) | part(16);
                }
        }
        ui_image &behind = piece[2 * Layers];
        good = good && !gone && room(behind, w, h - y0);
        for (int y = y0; good && y < h; y++)
            for (int x = 0; x < w; x++)
                behind.px[(size_t)(y - y0) * (size_t)w + (size_t)x] = of(x, y) << 24;
        ui_image_free(&near);
        done = good ? kPieces : -1;
    }

private:
    static bool room(ui_image &o, int w, int h)
    {
        o.px = (uint32_t *)std::malloc((size_t)w * (size_t)h * 4);
        o.w = o.px ? w : 0, o.h = o.px ? h : 0;
        return o.px != nullptr;
    }
};

std::shared_ptr<Cinema> Cinema::the()
{
    static std::weak_ptr<Cinema> one;
    std::shared_ptr<Cinema> c = one.lock();
    if (!c) {
        c = std::make_shared<Cinema>();
        one = c;
        const std::shared_ptr<Job> job = c->m_job = std::make_shared<Job>();
        if (!jelly5::spawn([job] { job->work(); }))
            job->done = -1;
    }
    return c;
}

Cinema::~Cinema()
{
    if (m_job)
        m_job->gone = true;
    for (gfx::Texture *t : m_whole)
        gfx::texture_release(t);
    for (gfx::Texture *t : m_row)
        gfx::texture_release(t);
}

void Cinema::tick()
{
    if (!m_job || m_job->done != kPieces || m_up >= kPieces)
        return;
    ui_image &i = m_job->piece[m_up];
    gfx::Texture *&t = m_up < Layers ? m_whole[m_up] : m_row[m_up - Layers];
    t = gfx::texture_from_image(&i);
    ui_image_free(&i);
    if (!t) {                               /* (no room for it: the place does without) */
        m_job->done = -1;
        return;
    }
    if (++m_up == kPieces) {
        m_top = m_job->from;
        m_job.reset();
    }
}

/* --- colours of a picture ------------------------------------------------------------------------ */

bool colours_across(const std::string &h, int n, uint32_t *out)
{
    static const char kLetters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz#$%*+,-.:;=?@[]^_{|}~";
    const auto digits = [&](size_t from, size_t many) {
        int v = 0;
        for (size_t i = from; i < from + many; i++) {
            const char *p = i < h.size() && h[i] ? std::strchr(kLetters, h[i]) : nullptr;
            if (!p)
                return -1;
            v = v * 83 + (int)(p - kLetters);
        }
        return v;
    };
    if (h.size() < 6)
        return false;
    const int size = digits(0, 1), most = digits(1, 1), first = digits(2, 4);
    if (size < 0 || size > 80 || most < 0 || first < 0)
        return false;
    const int nx = size % 9 + 1, ny = size / 9 + 1;
    if ((int)h.size() != 4 + 2 * nx * ny)
        return false;
    const auto linear = [](int v) { return std::pow((float)(v & 255) / 255.f, 2.2f); };
    const auto part = [&](int v) { const float k = ((float)v - 9) / 9; return std::copysign(k * k, k) * ((float)most + 1) / 166.f; };
    /* (over the whole height of it, only its first row of waves is left) */
    float wave[9][3] = {{linear(first >> 16), linear(first >> 8), linear(first)}};
    for (int i = 1; i < nx; i++) {
        const int v = digits((size_t)(4 + 2 * i), 2);
        if (v < 0)
            return false;
        wave[i][0] = part(std::min(18, v / 361)), wave[i][1] = part((v / 19) % 19), wave[i][2] = part(v % 19);
    }
    for (int k = 0; k < n; k++) {
        const float at = ((float)k + 0.5f) / (float)n;
        uint32_t c = 0xff000000u;
        for (int e = 0; e < 3; e++) {
            float v = 0;
            for (int i = 0; i < nx; i++)
                v += wave[i][e] * std::cos(kPi * at * (float)i);
            c |= (uint32_t)(255 * std::pow(clamp01(v), 1 / 2.2f) + 0.5f) << (16 - 8 * e);
        }
        out[k] = c;
    }
    return true;
}

/* As a light: never too dark, and with more colour in it than it had as a picture. */
static uint32_t as_light(uint32_t c)
{
    float v[3] = {(float)((c >> 16) & 255) / 255, (float)((c >> 8) & 255) / 255, (float)(c & 255) / 255};
    const float grey = 0.30f * v[0] + 0.59f * v[1] + 0.11f * v[2];
    float hi = 0.001f;
    for (float &k : v)
        k = std::max(0.f, grey + (k - grey) * 1.6f), hi = std::max(hi, k);
    const float want = 0.42f + 0.58f * std::min(1.f, hi * 1.15f);
    uint32_t o = 0xff000000u;
    for (int i = 0; i < 3; i++)
        o |= (uint32_t)(255 * clamp01(v[i] * want / hi) + 0.5f) << (16 - 8 * i);
    return hi < 0.03f ? 0xff6a6660u : o;
}
static uint32_t times(uint32_t c, float k)
{
    k = std::max(0.f, k);
    const auto part = [&](int s) { return (uint32_t)std::min(255.f, (float)((c >> s) & 255) * k + 0.5f) << s; };
    return 0xff000000u | part(16) | part(8) | part(0);
}

/* --- the programme --------------------------------------------------------------------------------- */

void Programme::live(const World::See &s)
{
    /* The title he is on, once he has been on it for a moment. */
    const bool some = s.title && (!s.title->wide.empty() || !s.title->poster.empty()) && s.now - s.title_since > 0.35;
    Show &now = m_show[m_now];
    if (some && !(now.wanted && now.title == *s.title)) {
        m_now ^= 1;
        Show &next = m_show[m_now];
        next.title = *s.title;
        next.on = 0, next.since = s.now, next.wanted = true;
        const std::string &hash = !next.title.wide_hash.empty() ? next.title.wide_hash : next.title.poster_hash;
        if (!colours_across(hash, 3, next.light))
            next.light[0] = next.light[1] = next.light[2] = 0xff9a8c7au;
        for (uint32_t &c : next.light)
            c = as_light(c);
    }
    for (Show &w : m_show) {
        const bool is = &w == &m_show[m_now];
        if (!some && is && w.wanted && s.now - s.title_seen > 5)
            w.wanted = false;                       /* he has left: the house goes on with its own */
        const bool ready = is && w.wanted && (w.on > 0 || art::get(w.title.picture(), 960, 540));
        w.on = ready ? std::min(1.f, w.on + s.dt / 0.55f) : is && w.wanted ? w.on : std::max(0.f, w.on - s.dt / 0.8f);
    }

    /* The house's own. */
    if (m_since <= 0 || s.now - m_last > 20) {      /* it begins; or it was somewhere else for long */
        const time_t t = time(nullptr);
        struct tm at{};
        localtime_r(&t, &at);
        m_film = (at.tm_hour + 24 * at.tm_yday + kFilms - 1) % kFilms;
        m_phase = Closed, m_since = s.now - (s.window ? 100 : 6);
        m_ran = 0;
    }
    m_last = s.now;
    const double t = s.now - m_since;
    const auto go = [&](Phase p) { m_phase = p, m_since = s.now; };
    switch (m_phase) {
    case Closed:
        if (t > 11 + 9 * (m_ran % 3))
            m_film = (m_film + 1) % kFilms, m_ran++, go(Opens);
        break;
    case Opens:
        if (t > 3.4)
            go(Leader);
        break;
    case Leader:
        if (t > 5)
            go(Film);
        break;
    case Film:
        if (t > film_length(m_film))
            go(End);
        break;
    case End:
        if (t > 4.5)
            go(Closes);
        break;
    case Closes:
        if (t > 3.4)
            go(Closed);
        break;
    }
    const float drawn = m_phase == Closed ? 0 : m_phase == Opens ? smoothstep(clamp01((float)(s.now - m_since) / 3.2f)) : m_phase == Closes ? 1 - smoothstep(clamp01((float)(s.now - m_since) / 3.2f)) : 1;
    m_open = drawn;
    const bool dark = m_phase == Leader || m_phase == Film || m_phase == End;
    const float titled = this->titled();
    m_house += (std::max(0.f, (dark ? 0.f : 1.f) - titled) - m_house) * (1 - std::exp(-0.9f * s.dt));

    /* What it throws. */
    const double at = s.now - m_since;
    const uint32_t own = m_phase == Film ? film_light(m_film, at) : m_phase == Leader ? times(0xffe8a060u, 0.38f + 0.10f * (1 - (float)std::fmod(at, 1.0))) : m_phase == End ? 0xff5a4a38u : 0xff30100cu;
    const float flicker = 1 + 0.035f * drift(s.now * 7.3, 9900) + 0.045f * drift(s.now * 1.9, 9901);
    for (int i = 0; i < 3; i++) {
        uint32_t c = blend(0xff3a0c10u, own, m_open);
        for (int k = 1; k >= 0; k--)
            if (const Show &w = m_show[k ? m_now ^ 1 : m_now]; w.on > 0)
                c = blend(c, w.light[i], smoothstep(w.on));
        m_light[i] = times(c, flicker);
    }
}

uint32_t Programme::light(float u) const
{
    u = 2 * clamp01(u);
    return u < 1 ? blend(m_light[0], m_light[1], smoothstep(u)) : blend(m_light[1], m_light[2], smoothstep(u - 1));
}

float draw_velvet(float open, double now, float emblem)
{
    float aside = 975;
    if (open >= 0.995f)
        return aside;
    constexpr int nx = 60, ny = 10;
    static Tinted p[(nx + 1) * (ny + 1)];
    static uint16_t t[6 * nx * ny];
    static gfx::Drawing d;
    const float left = 0.11f;               /* so much of it stays to be seen when it is open */
    for (const bool right : {false, true}) {
        const float wide = 975 * (1 - (1 - left) * open) * (1 - smoothstep(clamp01((open - 0.90f) / 0.10f)));
        aside = 975 - wide;
        if (wide < 2)
            continue;
        const auto at = [&](float u, float v) {
            const float hem = 1 + 0.030f * v * v * drift(now * 0.23 + v, 9960 + right) - 0.10f * open * std::sin(kPi * v) * (1 - open) * 4 * u;
            const float x = wide * u * (u > 0.99f ? hem : 1 + (hem - 1) * u);
            return Point{right ? 1920 - x : x, 1080 * v};
        };
        int m = 0;
        for (int j = 0; j <= ny; j++)
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / nx, v = (float)j / ny;
                const float air = 0.35f * v * drift(now * 0.19 - 2 * u + v, 9970 + right);
                const float f = 0.5f + 0.5f * std::cos(2 * kPi * (10.5f * u + air + 0.20f * std::sin(9 * u)));
                uint32_t c = blend(0xff1e0208u, 0xffc2142eu, clamp01(0.08f + 0.92f * f * f * (1 - 0.35f * v)));
                c = blend(c, 0xffff7a5cu, 0.16f * std::pow(f, 8.f));
                const Point q = at(u, v);
                p[j * (nx + 1) + i] = {q.x, q.y, c};
                if (i < nx && j < ny) {
                    const int o = j * (nx + 1) + i, w = nx + 1;
                    for (const int e : {o, o + 1, o + w, o + 1, o + w + 1, o + w})
                        t[m++] = (uint16_t)e;
                }
            }
        gfx::surface(p, (nx + 1) * (ny + 1), t, m);
        d.clear();
        /* its hem: a key of gold, and a fringe */
        for (int k = 0; k < 2; k++) {
            const Point a = at(0, 0.90f + 0.075f * (float)k), b = at(1, 0.90f + 0.075f * (float)k);
            const gfx::Inked e[2] = {{a.x, a.y, 7, 0xffe0a03cu}, {b.x, b.y, 7, 0xffe0a03cu}};
            d.line(e, 2);
        }
        const Point a = at(right ? 1 : 0, 0.963f), b = at(right ? 0 : 1, 0.963f);
        attic::key(d, a, b, 50, 0xffffc450u);
        gfx::Inked e[11];
        for (int j = 0; j <= ny; j++) {
            const Point q = at(1, (float)j / ny);
            e[j] = {q.x, q.y, 14, 0xffe0a03cu};
        }
        d.line(e, 11);
        d.draw();
        /* one of them, in gold, half on this and half on that */
        const attic::Paint gold{0xffffc450u, 0xff7a0f1cu, 0xfffff0c0u, 0xffb87a20u};
        d.clear();
        attic::medusa(d, {{960 + (right ? 1.f : -1.f) * (975 - wide), 470}, 215}, now * 0.55, gold);
        gfx::push_scissor(right ? gfx::Rect{1920 - wide, 0, wide, 1080} : gfx::Rect{0, 0, wide, 1080});
        d.draw(0, 0, emblem * (1 - clamp01(1.6f * open)));
        gfx::pop_scissor();
    }
    return aside;
}

void Programme::draw(const World::See &s) const
{
    const Point *c = kCorner;
    const float x0 = std::min(c[0].x, c[3].x), x1 = std::max(c[1].x, c[2].x), y0 = c[0].y, y1 = c[2].y;
    gfx::push_scissor({x0, y0, x1 - x0, y1 - y0});
    if (titled() < 0.995f) {
        gfx::push_place(x0, y0, (x1 - x0) / 1920.f);
        gfx::fill({0, 0, 1920, 1090}, 0xff0b090cu);
        const double t = s.now - m_since;
        if (m_phase == Leader)
            draw_leader((float)t);
        else if (m_phase == Film)
            draw_film(m_film, t);
        else if (m_phase == End || m_phase == Closes)
            draw_the_end((float)t + (m_phase == Closes ? 4.5f : 0.f));
        draw_velvet(m_open, s.now, 1);
        gfx::pop_place();
    }
    /* the title he is on, as large as the screen is, and slowly nearer */
    for (int k = 1; k >= 0; k--) {
        const Show &w = m_show[k ? m_now ^ 1 : m_now];
        const gfx::Texture *t = w.on > 0 ? art::get(w.title.picture(), 960, 540) : nullptr;
        if (!t)
            continue;
        const float age = (float)(s.now - w.since), near = 1 / (1.03f + 0.10f * (1 - std::exp(-age / 14)));
        const float a = smoothstep(w.on), aspect = w.title.wide.empty() ? 2 / 3.f : 16 / 9.f, screen = 16 / 9.f;
        /* (a poster is wider than it is high there: the upper part of it) */
        const float wide = near * std::min(1.f, screen / aspect), high = near * std::min(1.f, aspect / screen);
        const float mu = 0.5f + 0.35f * (1 - wide) * std::sin(age * 0.11f), mv = aspect < 1 ? 0.30f + 0.10f * std::sin(age * 0.09f) : 0.5f - 0.35f * (1 - high) * std::sin(age * 0.09f);
        constexpr int nx = 12, ny = 7;
        gfx::Placed p[(nx + 1) * (ny + 1)];
        uint16_t tri[6 * nx * ny];
        int m = 0;
        for (int j = 0; j <= ny; j++)
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / nx, v = (float)j / ny;
                const Point l{c[0].x + (c[3].x - c[0].x) * v, c[0].y + (c[3].y - c[0].y) * v}, r{c[1].x + (c[2].x - c[1].x) * v, c[1].y + (c[2].y - c[1].y) * v};
                const float edge = std::min(1.f, 9 * std::min(std::min(u, 1 - u) * 1.8f, std::min(v, 1 - v)) + 0.55f);
                p[j * (nx + 1) + i] = {l.x + (r.x - l.x) * u, l.y + (r.y - l.y) * u, mu + (u - 0.5f) * wide, std::max(0.f, std::min(1.f, mv + (v - 0.5f) * high)), alpha(times(0xfffff6eau, 0.94f * edge), a)};
                if (i < nx && j < ny) {
                    const int o = j * (nx + 1) + i, n = nx + 1;
                    for (const int e : {o, o + 1, o + n, o + 1, o + n + 1, o + n})
                        tri[m++] = (uint16_t)e;
                }
            }
        gfx::picture(t, p, (nx + 1) * (ny + 1), tri, m);
    }
    gfx::pop_scissor();
}

} // namespace ui
