/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: the scenes of ui/adrift.h, over screens full of pictures, over empty ones and with
 * a library of nothing; on a console that stutters; left in the middle of anything. What they draw is
 * within the renderer's limits, what they offer is there, a button that is not theirs ends them, and
 * nothing that is pushed is left. And the game: it can be played, and it ends.
 *
 * A part of that, or with LONG=1 all of it; with an argument a little, for the sanitizers.
 */
#include "drawn.h"

#include "app/i18n.h"
#include "app/settings.h"
#include "nuvio_input.h"
#include "ui/adrift.h"
#include "ui/adrift_game.h"
#include "ui/screen.h"
#include "ui/theme.h"

#include <cstdlib>
#include <string>

const char *T(const char *nb) { return nb; }

namespace gfx {
struct Texture {
    int w, h;
};
int texture_width(const Texture *t) { return t ? t->w : 0; }
int texture_height(const Texture *t) { return t ? t->h : 0; }
float text(float x, float y, const std::string &s, const TextStyle &, uint32_t, int)
{
    CHECK(fine(x, y));
    s_draws++;
    return 10 * (float)s.size();
}
} // namespace gfx

static bool s_pictures = true;
namespace art {
const gfx::Texture *get(const std::string &url, int w, int h)
{
    static const gfx::Texture wide{640, 360}, tall{480, 720}, odd{300, 90}, none{0, 0};
    CHECK(w > 0 && h > 0);
    if (!s_pictures || url.empty() || url.back() == 'x')
        return nullptr;
    return url.back() == 'p' ? &tall : url.back() == 'l' ? &odd : url.back() == '0' ? &none : &wide;
}
} // namespace art

static settings::All s_kept;
static int s_written;
namespace settings {
All get() { return s_kept; }
void set_local(const Local &l) { s_kept.local = l, s_written++; }
} // namespace settings

namespace ui {
uint32_t alpha(uint32_t c, float a)   /* as screen.cpp's */
{
    a = std::max(0.f, std::min(1.f, a));
    return ((uint32_t)(((c >> 24) & 0xff) * a + 0.5f) << 24) | (c & 0xffffff);
}
namespace theme {
static int s_own;                     /* a scene has set its own colours, and not given the theme's back yet */
gfx::Tone life_tone() { return s_own++, gfx::Tone(); }
void tones_back() { s_own = 0; }
float dimmed() { return 0.5f; }
} // namespace theme
float draw_pad_hints(float x, float y, const std::vector<PadHint> &hints, int, float, float)
{
    CHECK(fine(x, y) && !hints.empty());
    return 100;
}
} // namespace ui

using ui::Adrift;

static uint32_t s_seed = 1;
static float any()
{
    s_seed = s_seed * 1103515245u + 12345u;
    return (float)((s_seed >> 8) & 0xffff) / 65536.f;
}
static double s_now = 1000;
static double s_share = 1;

static std::vector<art::Shown> screen(int n)
{
    std::vector<art::Shown> out;
    for (int i = 0; i < n; i++) {
        art::Shown s;
        const bool wide = any() < 0.4f;
        s.r = {-200 + 2200 * any(), -200 + 1300 * any(), wide ? 400.f : 240.f, wide ? 225.f : 360.f};
        if (any() < 0.1f)
            s.r = {any() * 100, any() * 100, any() * 2000, any() * 1100};
        s.url = "shown " + std::to_string((int)(any() * 40)) + (any() < 0.1f ? "x" : wide ? "w" : "p");
        s.max_w = 480, s.max_h = 720, s.radius = 14 * any(), s.opacity = any() < 0.1f ? 0 : 1;
        out.push_back(s);
    }
    return out;
}

static std::vector<Adrift::Title> library(int n, int from = 0)
{
    std::vector<Adrift::Title> out;
    const int kinds = 1 + (int)(any() * 2.99f);              /* (films alone; shows too; and stations) */
    for (int i = from; i < from + n; i++) {
        const std::string k = std::to_string(i);
        const char *const poster = any() < 0.1f ? "0" : any() < 0.3f ? "l" : "p";
        out.push_back({k, "Title " + k, "2024", any() < 0.2f ? "" : "card " + k + "w", any() < 0.1f ? "" : "shown " + k + poster, any() < 0.2f ? "" : "backdrop " + k + "w", (Adrift::Title::Kind)(i % kinds)});
    }
    return out;
}

static void scene(int kind, double seconds, bool stutters, int pictures, int titles, bool plays)
{
    Adrift a;
    std::vector<Adrift::Title> all = library(titles);
    a.start((Adrift::Kind)kind, screen(pictures), all, s_now);
    CHECK(a.on() && a.over_screen(s_now));
    const double until = s_now + seconds;
    double key = s_now + 5, more = any() < 0.5f ? s_now + seconds * any() : 1e9;
    while (s_now < until) {
        if (s_now > more) {                      /* some that were not loaded when it began */
            const std::vector<Adrift::Title> late = library(1 + (int)(24 * any()), (int)all.size());
            all.insert(all.end(), late.begin(), late.end());
            a.add(late);
            more = 1e9;
        }
        const float dt = !stutters ? 1 / 60.f : any() < 0.02f ? 0.05f + any() * 0.6f : any() < 0.02f ? (any() < 0.5f ? 0.f : 1e-6f) : any() < 0.5f ? 1 / 60.f : 1 / 120.f;
        s_now += dt;
        if (kind == Adrift::Record && seconds > 20) {        /* music, some of the time: a new track every 9 s */
            const double gone = std::fmod(s_now, 9.0);
            const int track = (int)std::fmod(s_now / 9, 7.0);
            const std::string k = std::to_string(track);
            if (std::fmod(s_now, 50.0) < 34)
                a.plays({"t" + k, "Track " + k, "Somebody", "", track == 3 ? "" : "shown " + k + "p", ""}, gone, track == 5 ? 0 : 9, std::fmod(s_now, 13.0) < 3);
            else
                a.plays({}, 0, 0, false);
        }
        a.draw(s_now, dt);
        for (int i = 0; i < 8; i++)
            CHECK(s_pushed[i] == 0);
        CHECK(a.on() && ui::theme::s_own == 0);
        if (const Adrift::Title *t = a.offers()) {
            const int i = std::atoi(t->id.c_str());
            CHECK(i >= 0 && i < (int)all.size() && t->name == all[(size_t)i].name);
        }
        if (plays && s_now > key) {
            key = s_now + 0.12 + (any() < 0.02f ? 12 : 0.5) * any();
            const bool own = a.input(any() < 0.9f ? NUVIO_BTN_CROSS : NUVIO_BTN_UP);
            CHECK(!own || kind == Adrift::Arcade);
        }
    }
    CHECK(!a.input(NUVIO_BTN_CIRCLE));           /* (this one always leads back) */
    const bool elsewhere = any() < 0.3f;
    a.stop(s_now, elsewhere);
    a.stop(s_now);
    CHECK(a.on() && a.over_screen(s_now) && !a.offers() && !a.input(NUVIO_BTN_CROSS));
    for (int f = 0; f < 40; f++) {
        s_now += 1 / 60.;
        a.draw(s_now, 1 / 60.f);
    }
    CHECK(!a.on());
    a.draw(s_now, 1 / 60.f);
    for (int i = 0; i < 8; i++)
        CHECK(s_pushed[i] == 0);
}

static void game()
{
    using Game = ui::adrift::DriftGame;
    std::vector<float> lasted;
    const int n = std::max(20, (int)(300 * s_share));
    for (int i = 0; i < n; i++) {
        Game g;
        CHECK(g.out());
        g.start((uint32_t)i * 2654435761u);
        CHECK(!g.out() && g.score() == 0);
        float t = 0;
        int score = 0;
        while (!g.out() && t < 900) {
            if (g.it_would_beat())
                g.beat();
            const float dt = i % 5 ? 1 / 60.f : 0.1f * any();
            g.step(dt);
            t += dt;
            CHECK(g.score() >= score && std::isfinite(g.y() + g.speed() + g.far()));
            CHECK(g.y() >= 0 && g.y() <= Game::kHigh && g.reefs().size() < 8 && g.bites().size() < 24);
            for (const Game::Reef &r : g.reefs())
                CHECK(r.gap - r.open / 2 > 8 && r.gap + r.open / 2 < Game::kFloor && r.open > 18);
            score = g.score();
        }
        CHECK(g.out());
        const int was = g.score();
        g.beat(), g.step(1);
        CHECK(g.out() && g.score() == was && g.over() > 0);
        if (i % 5)
            lasted.push_back(t);
    }
    std::sort(lasted.begin(), lasted.end());
    const float half = lasted[lasted.size() / 2];
    CHECK(half > 15 && half < 200 && lasted.back() < 900);
    /* one who does nothing is not long about */
    Game g;
    g.start(7);
    for (int f = 0; f < 60 * 4; f++)
        g.step(1 / 60.f);
    CHECK(g.out() && g.past() == 0);
    std::printf("the game: half of %zu last more than %.0f s, the longest %.0f\n", lasted.size(), half, lasted.back());
}

int main(int argc, char **)
{
    static const char *const kNames[Adrift::kKinds] = {"Home", "Movies", "Shows", "Music", "Live TV", "Search", "Settings"};
    s_share = argc > 1 ? 0.08 : std::getenv("LONG") ? 1 : 0.5;
    game();
    for (int kind = 0; kind < Adrift::kKinds; kind++) {
        s_draws = s_points = 0;
        const double from = s_now;
        const int rounds = s_share < 0.1 ? 2 : s_share < 1 ? 4 : 8;
        for (int i = 0; i < rounds; i++) {
            static const int kPictures[6] = {14, 0, 3, 40, 1, 14}, kTitles[6] = {40, 0, 60, 1, 5, 0};
            s_pictures = i % 6 != 2;
            scene(kind, i % 4 == 3 ? 0.3 + 6 * any() : (s_share < 0.1 ? 9 : s_share < 1 ? 26 : 34) * (1 + 0.6f * any()), i % 3 == 1, kPictures[i % 6], kTitles[(i + i / 6) % 6], i % 2);
        }
        std::printf("%-9s %5.1f min: %.0f draws and %.0f points a second\n", kNames[kind], (s_now - from) / 60, (double)s_draws / (s_now - from), (double)s_points / (s_now - from));
    }
    CHECK(s_share < 1 || (s_written > 0 && s_kept.local.arcade_best > 0));
    if (s_failed) {
        std::printf("adrift: %d failure(s)\n", s_failed);
        return 1;
    }
    std::printf("adrift: ok\n");
    return 0;
}
