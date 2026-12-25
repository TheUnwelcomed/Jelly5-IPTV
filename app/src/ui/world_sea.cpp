/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: the drowned station and the reef that is the same place by day (ui/station.h),
 * with the small jellyfish that live there (ui/brood.h). The sun goes over it: a morning that is
 * pink at the top of the water, noon, a golden hour, and then the beacons come on.
 */
#include "ui/world.h"
#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/hermit.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"
#include "ui/seasons.h"
#include "ui/set_game.h"
#include "ui/shoal.h"
#include "ui/station.h"

#include <algorithm>
#include <cmath>

namespace ui {
namespace {

using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

/* The water over the reef, from its surface down, and its light, at that part of the day. */
struct Hour {
    float at;
    uint32_t water[4], shaft, glow;
};
const Hour kHours[] = {
    {-0.02f, {0xff24406eu, 0xff16305au, 0xff0c1f3fu, 0xff081428u}, 0xffa8c4ffu, 0xff6f9be0u},        /* the last of the night */
    {0.05f, {0xffc9739cu, 0xff56709fu, 0xff1f5876u, 0xff10374bu}, 0xffffc9a8u, 0xffffb49au},         /* sunrise */
    {0.17f, {0xff62b3c4u, 0xff25809cu, 0xff11566fu, 0xff0a394du}, 0xffffeccau, 0xffe8fff4u},
    {0.35f, {0xff2aa3b8u, 0xff127a94u, 0xff0b526bu, 0xff083a4eu}, 0xffeafff9u, 0xffbff6ffu},         /* noon */
    {0.70f, {0xff33a2b0u, 0xff17758cu, 0xff0d4d64u, 0xff083548u}, 0xfffff6dcu, 0xffd2f7f0u},
    {0.87f, {0xffd98a3cu, 0xff8f6a5eu, 0xff2f5a70u, 0xff14364au}, 0xffffc35cu, 0xffffb44au},         /* the golden hour */
    {0.96f, {0xffb84a6eu, 0xff64458au, 0xff2a3166u, 0xff111b3cu}, 0xffff9468u, 0xffff7f7au},         /* and the last of it */
    {1.02f, {0xff24406eu, 0xff16305au, 0xff0c1f3fu, 0xff081428u}, 0xffa8c4ffu, 0xff6f9be0u},
};

Station::Look by_day(float gone)
{
    Station::Look o = Station::day();
    constexpr int n = (int)(sizeof kHours / sizeof kHours[0]);
    int i = 0;
    while (i < n - 2 && gone > kHours[i + 1].at)
        i++;
    const Hour &a = kHours[i], &b = kHours[i + 1];
    const float t = smoothstep(clamp01((gone - a.at) / (b.at - a.at)));
    for (int k = 0; k < 4; k++)
        o.water[k] = blend(a.water[k], b.water[k], t);
    o.shaft = blend(a.shaft, b.shaft, t);
    o.glow = blend(a.glow, b.glow, t);
    /* what stands there is seen against the water, darker the nearer it is */
    const uint32_t deep = blend(o.water[2], o.water[3], 0.5f);
    o.haze = blend(o.water[2], o.water[1], 0.25f);
    o.far = blend(o.water[2], o.water[1], 0.45f);
    o.hills = blend(deep, 0xff000000u, 0.14f);
    o.near = blend(deep, 0xff000000u, 0.36f);
    o.ground = blend(deep, 0xff000000u, 0.52f);
    return o;
}

class SeaWorld : public World {
public:
    void live(const See &s) override
    {
        /* how many there are, and how they are */
        static const int kMany[3] = {0, 7, friends::kMost}, kSmall[3] = {2, 4, 7};
        static const float kLively[3] = {0.15f, 0.55f, 1.f};
        const int life = std::max(0, std::min(2, s.life)), mood = std::max(0, std::min(2, s.mood));
        m_brood.set(s.window ? kSmall[life] : kMany[life], kLively[mood], !s.window);
        m_sea.look(s);

        if (!m_known) {
            m_known = true;
            m_sea.room = {40, 60, 1840, 930};
            m_sea.sights = {{{Station::kSet.x, 1010}, 60}, {{Station::kConsole.x, 1000}, 40}, {{355, 799}, 70}, {{1478, 640}, 30}};
            m_sea.seats = {{{222, 548}, 20}, {{1700, 632}, 20}, {{440, 960}, 30}, {{1280, 985}, 30}, {{960, 978}, 20}, {{1478, 690}, 20}, {{812, 1000}, 30}};
        }
        const Point eye{s.eye.x + s.eye.w / 2, s.eye.y + s.eye.h / 2};
        const bool there = s.eye.w > 0;
        if (there && m_there && s.dt > 0) {     /* what moves on the page moves the water */
            const Point by{eye.x - m_eye.x, eye.y - m_eye.y};
            const float far = std::hypot(by.x, by.y);
            if (far > 30) {
                const float k = std::min(1.f, 260 / far);
                m_brood.rush(eye, {by.x * k, by.y * k}, 420, 0.5f);
                m_fish.rush(eye, {by.x * k, by.y * k}, 330);
                m_stir = std::min(1.f, m_stir + 0.4f);
            }
        }
        m_there = there;
        m_eye = eye;
        m_stir *= std::exp(-0.8f * s.dt);
        m_sea.lamp = there ? eye : Point{960, 330};
        m_sea.lamp_on = s.night;
        m_station.lamp_to(eye, there);
        m_sea.lure = {Station::kConsole.x + 6, Station::kConsole.y - 190};
        moor(s, eye, there);
        if (s.season == 3) {     /* the more the nearer it is to midnight */
            const float left = std::fabs(std::remainder(s.hour, 24.f)), wild = 1 - smoothstep(clamp01((left - 0.12f) / 0.35f));
            m_fires.live(s.now, s.dt, 1.4f - 1.1f * wild, 6 - 4.8f * wild, s.window);
            Point at;
            if (m_fires.burst(&at))
                m_brood.rush(at, {0, 60}, 320, 0.35f);
        }
        m_sea.game = !s.window;
        m_sea.pad = {Station::kConsole.x + 8, Station::kConsole.y - 84};
        m_sea.on_show = m_play.on() != nullptr;
        m_brood.live(m_sea, s.now, s.dt);
        if (!s.window)
            m_crab.live(Station::floor, 1090, 1880, -900, m_brood, s.now, s.dt);
        m_play.live(m_brood, {Station::kSet.x, Station::kSet.y - 24}, s.now, s.dt);
        m_station.show(m_play.on(), m_play.gold(), s.lured);
        if (s.food)
            for (const int i : m_brood.eaten())
                s.food->erase(s.food->begin() + i);
        m_station.tide(s.tide.current, s.window ? 0.5f : s.tide.grown);
        if (s.night < 1)
            m_fish.live({30, 200, 1860, 760}, s.quiet, m_brood.all(), s.now, s.dt);

        /* The looks: that of the hour, and the night's. */
        const float gone = s.day_gone < 0 || s.day_gone > 1 ? (s.day_gone < 0 ? -0.02f : 1.02f) : std::round(s.day_gone * 90) / 90;
        m_day = by_day(gone);
        m_night = Station::night(s.neon);
    }

    void back(const See &s, float strength) override
    {
        const float n = s.night, k = 1 - 0.36f * s.calm;
        const Station::Look day = Station::darker(m_day, k);
        if (n < 1) {
            m_station.back(day, strength);
        }
        if (n > 0)
            m_station.back(m_night, strength * (n < 1 ? n : 1.f));
        weather(s, strength);
        snow(s, strength);
        if (s.season == 3)
            m_fires.draw(strength * (0.35f + 0.65f * n) * (1 - 0.30f * s.calm));
        m_brood.draw(ink(s), Brood::Far, strength, natural(s));
        if (n < 1)
            m_station.front(day, strength);
        if (n > 0)
            m_station.front(m_night, strength * (n < 1 ? n : 1.f));
    }

    void near(const See &s, float strength) override
    {
        const Station::Look all = s.night <= 0 ? m_day : s.night >= 1 ? m_night : Station::between(m_day, m_night, s.night);
        m_station.moving(all, s.now, strength);
        if (s.night < 1)
            m_fish.draw(all.water[2], strength * (1 - s.night));
        if (s.season == 1 || s.season == 3)
            m_station.lights(s.now, strength * (0.45f + 0.55f * s.night));
        if (s.season == 3 && s.pictured)
            m_fires.draw(0.6f * strength * (0.35f + 0.65f * s.night));
        if (s.season == 2)
            draw_pumpkins(s.now, strength * (0.55f + 0.45f * s.night));
        m_station.boat(all, s.now, s.dt, strength);
        if (!s.window)                  /* somebody lives in what was left of a night at the cinema */
            m_crab.draw(Station::floor, Hermit::Box, 1.25f, s.now, strength * (1 - 0.55f * s.night));
        m_brood.draw(ink(s), Brood::Near, strength, natural(s));
    }

    void glass(const See &s, float strength) override { m_brood.draw(ink(s), Brood::AtGlass, strength * 0.9f, natural(s)); }

    /* By day all their colours; at night the neon's, and a little of theirs. */
    static float natural(const See &s) { return std::max(std::max(0.28f, s.own), 1 - s.night); }
    const Brood *brood() const override { return &m_brood; }

private:
    static Brood::Ink ink(const See &s)
    {
        const Glowing g = glowing(s.neon);
        Brood::Ink night{g.line, g.deep, g.core, g.pale, 1}, day{0xffff4a55u, 0xffa8202eu, 0xffff9a8cu, 0xfffff4ecu, 0.7f};
        if (s.night >= 1)
            return night;
        return {blend(day.line, night.line, s.night), blend(day.deep, night.deep, s.night), blend(day.core, night.core, s.night), blend(day.pale, night.pale, s.night), day.glow + (night.glow - day.glow) * s.night};
    }

    /* The boat lies where there is open water, some way off what it lights up; and it stays there
     * as long as that will do. */
    void moor(const See &s, Point eye, bool there)
    {
        if (!there || s.opens <= 0) {
            m_moored = false;
            m_station.moor({0, 0}, false);
            return;
        }
        const auto cost = [&](Point p) { return std::fabs(std::hypot(p.x - eye.x, p.y - eye.y) - 420) + (p.y < eye.y ? 90.f : 0.f); };
        const auto nearest = [&](const gfx::Rect &o) {      /* in there, the best of a few */
            Point best{o.x + o.w / 2, o.y + o.h / 2};
            for (int i = 0; i <= 6; i++)
                for (int j = 0; j <= 6; j++) {
                    const Point p{o.x + o.w * (float)i / 6, o.y + o.h * (float)j / 6};
                    if (cost(p) < cost(best))
                        best = p;
                }
            return best;
        };
        bool still = false;
        for (int i = 0; i < s.opens; i++) {
            const gfx::Rect &o = s.open[i];
            still |= m_moored && m_mooring.x >= o.x - 1 && m_mooring.x <= o.x + o.w + 1 && m_mooring.y >= o.y - 1 && m_mooring.y <= o.y + o.h + 1;
        }
        Point best = nearest(s.open[0]);
        for (int i = 1; i < s.opens; i++)
            if (cost(nearest(s.open[i])) < cost(best))
                best = nearest(s.open[i]);
        if (!still || cost(best) + 260 < cost(m_mooring))
            m_mooring = best;
        m_moored = true;
        m_station.moor(m_mooring, true);
    }

    /* JELLY5_TIDES_V1: a storm up there, seen from down here; and those who go by, far out. */
    void weather(const See &s, float strength)
    {
        const Station::Look all = s.night <= 0 ? m_day : s.night >= 1 ? m_night : Station::between(m_day, m_night, s.night);
        const float k = 1 - 0.36f * s.calm;
        if (s.tide.passing.what != Tides::Passing::Nobody && !s.window) {
            const Glowing g = glowing(s.neon);
            const uint32_t dark = blend(blend(all.far, all.hills, 0.35f), blend(0xff000000u, g.deep, 0.16f), s.night), pale = blend(blend(all.water[1], 0xffffffffu, 0.04f), blend(0xff000000u, g.line, 0.30f), s.night);
            m_large.clear();
            draw_passing(m_large, s.tide.passing, {0, 90, gfx::W, 640}, blend(0xff000000u, dark, k), blend(0xff000000u, pale, k), s.now);
            m_large.draw(0, 0, strength);
        }
        if (s.tide.storm > 0.01f)
            gfx::fill_vgradient({0, 0, gfx::W, gfx::H}, alpha(0xff020814u, 0.42f * s.tide.storm * strength), alpha(0xff020814u, 0.16f * s.tide.storm * strength));
        if (s.tide.bolt > 0.01f) {
            const uint32_t c = blend(0xffdff0ffu, glowing(s.neon).pale, 0.6f * s.night);
            gfx::push_light();
            gfx::fill_vgradient({0, 0, gfx::W, 760}, alpha(c, 0.50f * s.tide.bolt * strength * k), alpha(c, 0));
            const float x = 300 + 1320 * (0.5f + 0.5f * drift(s.now * 0.31, 9191));
            gfx::glow({x, -40}, 900, 520, alpha(c, 0.55f * s.tide.bolt * strength * k));
            gfx::pop_light();
        }
    }

    /* What always drifts down in the sea; in December it is taken for snow. */
    void snow(const See &s, float strength)
    {
        const bool winter = s.season == 1;
        const float bloom = s.tide.bloom;       /* (some nights it is alive, and shines) */
        const int many = s.window ? 50 : (winter ? 150 : 80) + (int)(90 * bloom);
        m_snow.clear();
        const uint32_t c = blend(blend(0xffeafffbu, glowing(s.neon).pale, s.night), 0xff5affe8u, 0.75f * bloom);
        for (int i = 0; i < many; i++) {
            const uint32_t own = 9000 + (uint32_t)i * 3;
            const float a = std::fabs(std::sin((float)i * 127.1f) * 43758.5453f), b = std::fabs(std::sin((float)i * 311.7f) * 24634.6345f), z = 0.35f + 0.65f * (a - std::floor(a) + (b - std::floor(b))) / 2;
            const float down = (winter ? 26.f : 13.f) * z, y = (float)std::fmod((double)(b - std::floor(b)) * 1200 + s.now * down, 1200.0) - 60;
            const float x = (a - std::floor(a)) * 2000 - 40 + 46 * drift(s.now * 0.13, own) * z + 60 * m_stir * drift(s.now * 1.1, own + 1) + 90 * s.tide.current * z * drift(s.now * 0.05, 9001);
            float lit = 0;                      /* where somebody goes through it */
            if (bloom > 0.02f)
                for (const Brood::One &o : m_brood.all()) {
                    const float l = std::hypot(o.at.x - x, o.at.y - y) / (60 + 2.0f * o.s());
                    lit = std::max(lit, l < 1 ? (1 - l) * (1 - l) * o.seen : 0.f);
                }
            const float r = (winter ? 3.4f : 2.3f) * z * (1 + 1.6f * lit * bloom), on = clamp01((winter ? 0.62f : 0.34f) * z * (0.7f + 0.3f * drift(s.now * 0.7, own + 2)) + bloom * (0.16f + 0.9f * lit));
            m_snow.glow({x, y}, 2.2f * r, 2.2f * r, alpha(c, on));
        }
        m_snow.draw(0, 0, strength);
    }

    Station m_station;
    SetGame m_play;
    Brood m_brood;
    Hermit m_crab;
    Shoals m_fish;
    Sea m_sea;
    Station::Look m_day{}, m_night{};
    gfx::Drawing m_snow, m_large;
    Fireworks m_fires;
    bool m_known = false, m_there = false;
    Point m_eye, m_mooring;
    bool m_moored = false;
    float m_stir = 0;
};

} // namespace

std::unique_ptr<World> make_sea() { return std::make_unique<SeaWorld>(); }

} // namespace ui
