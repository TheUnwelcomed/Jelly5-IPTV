/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: the themes with nobody looking, with a viewer who goes from poster to poster and
 * from one theme to another before the last has come, and on a console that stutters. What they draw
 * is within the renderer's limits, everybody stays about, the day turns into the night once and in
 * a minute, and nothing that is pushed is left.
 *
 * A fifth of that, or with LONG=1 all of it; with an argument a little, for the sanitizers.
 */
#include "drawn.h"

#include "app/i18n.h"
#include "ui/brood.h"
#include "ui/screen.h"
#include "ui/shoal.h"
#include "ui/sign.h"
#include "ui/theme.h"
#include "ui/world.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>

const char *T(const char *nb) { return nb; }

namespace ui {
uint32_t alpha(uint32_t c, float a)   /* as screen.cpp's */
{
    a = std::max(0.f, std::min(1.f, a));
    return ((uint32_t)(((c >> 24) & 0xff) * a + 0.5f) << 24) | (c & 0xffffff);
}
const gfx::Texture *launch_backdrop() { return nullptr; }
float draw_wordmark(float, float, float size, float) { return 3 * size; }
} // namespace ui

/* --- the viewer ------------------------------------------------------------------------------- */

using namespace ui;

static uint32_t s_seed = 1;
static float any()
{
    s_seed = s_seed * 1103515245u + 12345u;
    return (float)((s_seed >> 8) & 0xffff) / 65536.f;
}
static double s_now = 1000;
static double s_share = 1;

struct Viewer {
    gfx::Rect on{120, 300, 240, 360};
    double next = 0;
    bool away = false;
    void look()
    {
        if (s_now > next) {
            next = s_now + (any() < 0.8f ? 0.15 + 0.5 * any() : 5 + 40 * any());
            away = any() < 0.1f;
            on = {120 + 288 * std::floor(6 * any()), 300 + 460 * std::floor(2 * any()), 240, 360};
        }
        if (!away)
            theme::eye_on(on);
    }
};

static void frame(Viewer &v, float dt, int minute, bool draw, bool picture, int month = 3, int day = 5)
{
    s_now += dt;
    theme::tick(s_now, dt, minute, month, day);
    v.look();
    if (picture)
        theme::quiet({110, 380, 800, 320});
    if (draw) {
        if (picture)
            theme::over_picture();
        else
            theme::page(any());
        theme::chosen(v.on, 14, any(), 1, true);
        theme::chosen(v.on, 14, any(), 1, false);
        for (const gfx::Rect &r : {gfx::Rect{430, 29, 1060, 74}, gfx::Rect{437, 36, 140, 60}, gfx::Rect{1740, 30, 66, 66}, gfx::Rect{360, 400, 1200, 700}}) {
            const float glass = theme::panel(r, 37, 1, true, any() < 0.5f ? 0.f : any());
            CHECK(glass >= 0 && glass <= 1.0001f);
        }
        float rest = -1;
        const float wide = theme::brand(120, 78, 34, 1, &rest);
        CHECK(rest >= 0 && rest <= 1 && wide >= 0 && wide < 400);
        theme::over_all();
        for (int i = 0; i < 8; i++)
            CHECK(s_pushed[i] == 0);
    }
}

static void hours()
{
    CHECK(theme::is_night(23 * 60, 20 * 60, 7 * 60) && theme::is_night(0, 20 * 60, 7 * 60) && theme::is_night(6 * 60 + 59, 20 * 60, 7 * 60));
    CHECK(!theme::is_night(7 * 60, 20 * 60, 7 * 60) && !theme::is_night(12 * 60, 20 * 60, 7 * 60) && theme::is_night(20 * 60, 20 * 60, 7 * 60));
    CHECK(theme::is_night(3 * 60, 60, 5 * 60) && !theme::is_night(30, 60, 5 * 60) && !theme::is_night(5 * 60, 60, 5 * 60));
}

static void signs()
{
    CHECK(Sign::readable("Jelly5") == "JELLY5");
    CHECK(Sign::readable("  S\xC3\xB8k  n\xC3\xA5! ") == "SOK NA!");
    CHECK(Sign::readable("\xE2\x82\xAC\xF0\x9F\x90\x99") == "" && Sign::readable("") == "");
    CHECK(Sign::readable("abcdefghijklmnopqrstuvwxyz").size() == (size_t)Sign::kMost);
    CHECK(Sign::readable("\xC3") == "" && Sign::readable("A\xE2\x80") == "A");
    CHECK(Sign::readable("Dan\xE2\x80\x99s TV") == "DAN'S TV");
    Sign s;
    for (const char *t : {"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "0123456789", "-.!?&+' A", ".", ""}) {
        s.says(t);
        CHECK(s.width(48) >= 0 && (s.letters() > 0) == (*t != 0));
        for (const Sign::Style st : {Sign::Tubes, Sign::Bulbs, Sign::Pixels, Sign::Motes})
            for (const double since : {-1.0, 0.0, 0.4, 2.0, 1e6})
                for (const bool ill : {false, true}) {
                    Sign::Look l;
                    l.style = st, l.ill = ill;
                    s.draw(10, 10, 30 + 40 * any(), l, s_now + since, since, any(), 1);
                }
        CHECK(std::isfinite(s.seat(99, 0, 0, 30).x) && std::isfinite(s.seat(-3, 0, 0, 30).x));
    }
}

/* One theme for a good while: they live, and nobody gets lost. */
static void live(int kind, double minutes, bool stutters)
{
    theme::Choice c;
    c.day = c.night = kind;
    c.life = 2, c.mood = 2;
    c.neon = kind == theme::Station ? theme::FromPoster : theme::Red;
    theme::choose(c);
    Viewer v;
    s_draws = s_points = s_most = 0;
    long drawn = 0;
    const long n = (long)(minutes * 3600 * s_share);
    for (long f = 0; f < n; f++) {
        const float dt = !stutters ? 1 / 60.f : any() < 0.02f ? 0.05f + any() * 0.6f : any() < 0.02f ? (any() < 0.5f ? 0.f : 1e-6f) : any() < 0.5f ? 1 / 60.f : 1 / 120.f;
        if (f % 700 == 0)
            theme::eye_colour(0xff000000u | (uint32_t)(any() * 0xffffff));
        const bool draw = f % 8 == 0;
        drawn += draw;
        frame(v, dt, (int)(f / 60) % 1440, draw, (f / 5000) % 3 == 2, f % 9000 < 3000 ? 12 : 10, 24);
    }
    CHECK(theme::kind() == kind);
    CHECK(theme::has_world() == (kind != theme::Glass));
    std::printf("%-26s %5.1f min%s: %ld draws and %ld points a picture, the largest drawing %ld\n", theme::name_of(kind), minutes * s_share, stutters ? ", stuttering" : "", s_draws / std::max(1L, drawn),
                s_points / std::max(1L, drawn), s_most);
}

/* The evening: once, and in about a minute; the place stays the same place. */
static void evening()
{
    theme::Choice c;
    c.day = theme::Reef, c.night = theme::Station;
    theme::choose(c);
    Viewer v;
    for (int f = 0; f < 600; f++)
        frame(v, 1 / 60.f, 19 * 60 + 58, f % 8 == 0, false);
    CHECK(theme::kind() == theme::Reef && gfx::s_t == 1);
    int turned = 0, was = theme::kind();
    double began = -1, ended = -1;
    for (int f = 0; f < 60 * 240; f++) {
        frame(v, 1 / 60.f, 19 * 60 + 58 + f / 3600, f % 8 == 0, false);
        if (gfx::s_t < 1 && began < 0)
            began = s_now;
        if (gfx::s_t < 1)
            ended = s_now;
        turned += theme::kind() != was;
        was = theme::kind();
    }
    CHECK(turned == 1 && theme::kind() == theme::Station);
    CHECK(ended - began > 50 && ended - began < 70);
    /* and what somebody chooses is there at once */
    c.when = theme::AlwaysNight, c.night = theme::Arcade;
    theme::choose(c);
    for (int f = 0; f < 90; f++)
        frame(v, 1 / 60.f, 12 * 60, true, false);
    CHECK(theme::kind() == theme::Arcade && gfx::s_t == 1);
}

/* Somebody who goes through them all, quicker than they come. */
static void cannot_decide()
{
    theme::Choice c;
    c.when = theme::AlwaysDay, c.day = theme::Glass;
    theme::choose(c);
    Viewer v;
    double next = s_now;
    const long n = (long)(20 * 3600 * s_share);
    for (long f = 0; f < n; f++) {
        if (s_now > next) {
            next = s_now + 0.05 + 1.6 * any();
            theme::try_on((int)(any() * 7) - 1);
            if (any() < 0.1f) {
                c.neon = (int)(any() * theme::Neons), c.life = (int)(any() * 3), c.mood = (int)(any() * 3), c.tube = any() < 0.5f, c.dim = any() < 0.5f, c.sign = any() < 0.5f ? "" : "MOVIE NIGHT!";
                theme::choose(c);
            }
        }
        theme::server_is(any() < 0.9f);
        frame(v, 1 / 60.f, (int)(any() * 1440), f % 4 == 0, any() < 0.3f, 12, 31);
        if (f % 4 == 0)
            for (int i = 0; i < theme::Kinds; i++)
                theme::window(i, {120.f + 420 * (float)(i % 3), 200.f + 300 * (float)(i / 3), 392, 220}, 6, any() < 0.2f, 1);
        for (int i = 0; i < 8; i++)
            CHECK(s_pushed[i] == 0);
        CHECK((theme::light_bar() >> 24) == 0);
    }
    theme::try_on(-1);
    c.neon = theme::Red;
    theme::choose(c);
    for (int f = 0; f < 600; f++)
        frame(v, 1 / 60.f, 600, f % 8 == 0, false);
    CHECK(theme::kind() == theme::Glass && !theme::has_world() && theme::light_bar() == 0);
}

/* The small ones for hours, by themselves: all of them are about, each does all there is to do, and no
 * two hours are the same. */
static void brood()
{
    Brood b;
    Sea sea;
    sea.sights = {{{800, 900}, 60}, {{1500, 400}, 40}};
    sea.seats = {{{300, 700}, 30}, {{900, 960}, 30}, {{1600, 800}, 30}};
    b.set(10, 0.8f);
    std::map<int, long> did;
    std::set<std::string> stories;
    std::string story;
    int last = -1;
    double lost = 0;
    const long n = (long)(120 * 3600 * s_share);
    for (long f = 0; f < n; f++) {
        s_now += 1 / 60.;
        if (f % 240 == 0) {
            sea.food.clear();
            for (int i = 0; i < 4; i++)
                sea.food.push_back({200 + 1500 * any(), 150 + 700 * any()});
        }
        if (f % 900 == 0)
            b.rush({1920 * any(), 1080 * any()}, {300 * (any() - 0.5f), 200 * (any() - 0.5f)}, 420, 0.6f);
        sea.quiet = (f / 7200) % 2 ? gfx::Rect{110, 380, 800, 320} : gfx::Rect{0, 0, 0, 0};
        b.live(sea, s_now, 1 / 60.f);
        for (const Brood::One &o : b.all()) {
            CHECK(fine(o.at.x, o.at.y) && std::isfinite(o.angle + o.beat + o.z));
            lost += o.at.x < -260 || o.at.x > 2180 || o.at.y < -200 || o.at.y > 1280;
            for (const auto &r : o.rope)
                for (int k = 0; k < Brood::One::kKnots; k++)
                    CHECK(std::isfinite(r[k].x) && std::isfinite(r[k].y));
        }
        if (!b.all().empty()) {
            did[b.all()[0].act]++;
            if (b.all()[0].act != last)
                last = b.all()[0].act, story += (char)('a' + last);
        }
        if (f % 36000 == 35999) {
            CHECK(stories.insert(story).second);
            story.clear();
        }
    }
    CHECK(b.many() == 10);
    CHECK(lost < 0.001 * (double)n * 10);
    CHECK(s_share < 1 || did.size() >= 11);
    std::printf("the small ones, %.0f min: %zu things done, %.4f %% of the time out of sight\n", 120 * s_share, did.size(), 100 * lost / (double)n / 10);
}

int main(int argc, char **)
{
    s_share = argc > 1 ? 0.03 : std::getenv("LONG") ? 1 : 0.2;
    hours();
    signs();
    brood();
    for (int kind = 0; kind < theme::Kinds; kind++) {
        live(kind, 12, false);
        live(kind, 6, true);
    }
    evening();
    cannot_decide();
    if (s_failed) {
        std::printf("theme: %d failure(s)\n", s_failed);
        return 1;
    }
    std::printf("theme: ok\n");
    return 0;
}
