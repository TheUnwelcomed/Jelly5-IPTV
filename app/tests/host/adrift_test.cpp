/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: the scenes of ui/adrift.h, over screens full of pictures, over empty ones and with
 * a library of nothing; on a console that stutters; left in the middle of anything. What they draw is
 * within the renderer's limits, what they offer is there, a button that is not theirs ends them, and
 * nothing that is pushed is left. And the game: it can be played, and it ends.
 *
 * JELLY5_EVENING_V1 and JELLY5_WAITING_V1: each part of an evening in each of the themes, and one scene
 * going over into the next for a good while; and what is seen while a channel or a film is on its way,
 * which is gone soon after there is a picture.
 *
 * A part of that, or with LONG=1 all of it; with an argument a little, for the sanitizers.
 */
#include "drawn.h"

#include "app/livetv.h"
#include "app/settings.h"
#include "nuvio_input.h"
#include "ui/adrift.h"
#include "ui/adrift_game.h"
#include "ui/adrift_stage.h"
#include "ui/friends.h"
#include "ui/friends_screen.h"
#include "ui/theme.h"
#include "ui/waiting.h"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <unistd.h>

static settings::All s_kept;
static int s_written;
namespace settings {
All get() { return s_kept; }
void set_local(const Local &l) { s_kept.local = l, s_written++; }
} // namespace settings

namespace ui {
std::string what_it_does(const Brood &all, const Brood::One &o)
{
    CHECK(!all.all().empty() && o.size > 0);
    return "Somewhere";
}
bool draw_logo_fit(const std::string &url, const gfx::Rect &r, float)
{
    CHECK(fine(r.x, r.y) && r.w > 0 && r.h > 0);
    return art::get(url, 400, 200) != nullptr;
}
void glass_panel(const gfx::Rect &r, float radius, float, bool, float) { gfx::fill(r, 0, radius); }
float draw_pad_hints(float x, float y, const std::vector<PadHint> &hints, int, float, float)
{
    CHECK(fine(x, y) && !hints.empty());
    return 100;
}
} // namespace ui

/* PS VR2: he sits in Atlantis, or he does not. */
static bool s_hall;
namespace ui {
namespace hall {
bool on() { return s_hall; }
void frame(float dt, bool, bool, float, bool) { CHECK(dt >= 0 && dt <= 0.1f); }
} // namespace hall
} // namespace ui
extern "C" int jelly5_vr_active(void) { return s_hall; }
extern "C" void jelly5_vr_begin_frame(void) {}

using ui::Adrift;

/* a guide with three channels: the first with a picture of what is on, the last one with nothing at all */
namespace livetv {
static GuideRef s_guide = [] {
    auto g = std::make_shared<Guide>();
    for (const char *id : {"one", "two", "three"}) {
        jf::Item c;
        c.id = id, c.name = std::string("Channel ") + id, c.channel_number = *id == 't' ? "" : "4.1";
        g->channels.push_back(c);
    }
    return GuideRef(g);
}();
const jf::Item *Guide::channel(const std::string &id) const
{
    for (const jf::Item &c : channels)
        if (c.id == id)
            return &c;
    return nullptr;
}
const jf::Item *Guide::on_at(const std::string &id, int64_t) const
{
    static const jf::Item film = [] {
        jf::Item p;
        p.id = "film", p.name = "A film";
        return p;
    }();
    return id == "one" ? &film : nullptr;
}
int64_t now() { return 1000; }
GuideRef guide() { return s_guide; }
std::string logo_url(const jf::Item &c, int) { return c.id == "three" ? "" : c.id + "l"; }
std::string picture_url(const jf::Item &p, int) { return p.id + "w"; }
} // namespace livetv

static double s_now = 1000;
namespace art {
double now() { return s_now; }
void tick() {}
bool failed(const std::string &url) { return url.empty() || !s_pictures; }
float fade(const std::string &url, float) { return failed(url) ? 0.f : 1.f; }
} // namespace art
namespace gfx {
void image_uv(const Rect &r, const Texture *t, float u0, float v0, float u1, float v1, float, float radius)
{
    CHECK(t && std::isfinite(u0 + v0 + u1 + v1));
    fill(r, 0, radius);
}
static long s_frames;
void begin_frame() { s_frames++, s_now += 1 / 60.; }
void end_frame() {}
} // namespace gfx

static uint32_t s_seed = 1;
static float any()
{
    s_seed = s_seed * 1103515245u + 12345u;
    return (float)((s_seed >> 8) & 0xffff) / 65536.f;
}
static double s_share = 1;

static bool same(const gfx::Tone &a, const gfx::Tone &b)
{
    return a.plain == b.plain && a.dark == b.dark && a.light == b.light && a.accent == b.accent && a.life == b.life && a.bad == b.bad && a.warm == b.warm && a.good == b.good && a.picture == b.picture && a.wide == b.wide && a.corner == b.corner;
}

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
        ui::theme::all_clear(!a.over_screen(s_now));
        ui::theme::tick(s_now, dt, 22 * 60, 3, 5);
        const gfx::Tone was = gfx::s_to;
        a.draw(s_now, dt);
        for (int i = 0; i < 8; i++)
            CHECK(s_pushed[i] == 0);
        CHECK(a.on() && same(was, gfx::s_to));       /* (a scene has its own colours, and gives the theme's back) */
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

/* An evening of their own: one part of it, or all of it and what comes after. (Thirty frames a second:
 * it is long enough as it is.) */
static void evening(int kind, int which, double seconds, bool stutters)
{
    ui::theme::Choice c;
    c.when = ui::theme::AlwaysNight, c.night = kind, c.life = 2;
    ui::theme::choose(c);
    for (int f = 0; f < 240; f++)
        s_now += 1 / 60., ui::theme::tick(s_now, 1 / 60.f, 22 * 60, 3, 5);
    ui::adrift::evening_only = which;
    Adrift a;
    a.start(Adrift::Evening, screen(9), library(which < 0 ? 30 : 0), s_now);
    const double until = s_now + seconds;
    long f = 0;
    while (s_now < until) {
        const float dt = !stutters ? 1 / 30.f : any() < 0.05f ? 0.05f + any() * 0.6f : any() < 0.02f ? 0.f : 1 / 30.f;
        s_now += dt;
        ui::theme::all_clear(!a.over_screen(s_now));
        ui::theme::tick(s_now, dt, 22 * 60, 3, 5);
        if (any() < 0.002f)
            ui::theme::feed({1920 * any(), 1080 * any()});
        const gfx::Tone was = gfx::s_to;
        a.draw(s_now, dt);
        for (int i = 0; i < 8; i++)
            CHECK(s_pushed[i] == 0);
        CHECK(a.on() && same(was, gfx::s_to));
        CHECK(ui::adrift::listens_to == 0 || which < 0 || which == 1);
        f++;
    }
    a.stop(s_now, any() < 0.5f);
    for (int k = 0; k < 40; k++) {
        s_now += 1 / 60.;
        ui::theme::tick(s_now, 1 / 60.f, 22 * 60, 3, 5);
        a.draw(s_now, 1 / 60.f);
    }
    CHECK(!a.on() && ui::adrift::listens_to == 0);
    ui::adrift::evening_only = -1;
}

/* A channel, and a film, and another one before that has come; with a picture soon, late, or never. */
static void waits(int kind)
{
    namespace waiting = ui::waiting;
    ui::theme::Choice c;
    c.when = ui::theme::AlwaysNight, c.night = kind, c.life = 1;
    ui::theme::choose(c);
    const auto tick = [] { s_now += 1 / 60., ui::theme::tick(s_now, 1 / 60.f, 22 * 60, 3, 5); };
    for (int f = 0; f < 240; f++)
        tick();
    CHECK(!waiting::on());
    waiting::draw(false);
    for (const char *id : {"one", "two", "three", "gone", "a film", "one"})
        for (const double came : {0.0, 0.4, 7.0}) {
            waiting::What w = waiting::channel(id, "Somewhere");
            if (std::strchr(id, ' '))
                w = {id, "", "", "backdrop w", "", came > 1 ? "" : "logo l", false};
            else
                CHECK(w.live && w.id == id && !w.name.empty());
            waiting::begin(w);
            const double from = s_now;
            double gone = 0;
            while (waiting::on() && s_now - from < 20) {
                s_now += any() < 0.03f ? 0.4 * any() : 1 / 60.;
                const bool come = s_now - from >= came;
                if (!come && any() < 0.02f)
                    waiting::begin(w);          /* (the same one again: it goes on) */
                gone = come && gone <= 0 ? s_now : gone;
                waiting::draw(come);
                for (int i = 0; i < 8; i++)
                    CHECK(s_pushed[i] == 0);
            }
            CHECK(!waiting::on() && gone > 0 && s_now - gone < 3.2);       /* it does not stay before the picture */
        }
    for (int f = 0; f < 400; f++) {
        s_now += 1 / 60.;
        waiting::draw_pause(s_now, 1 / 60.f, any());
    }
    /* what takes a moment is done meanwhile, and frames go on */
    int done = 0;
    waiting::meanwhile([&] { done++; });
    CHECK(done == 1);
    waiting::begin(waiting::channel("one", ""));
    const long frames = gfx::s_frames;
    waiting::meanwhile([&] { usleep(60 * 1000), done++; });
    CHECK(done == 2 && gfx::s_frames > frames + 1 && waiting::on());
    waiting::end();
    CHECK(!waiting::on());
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
    static const char *const kNames[Adrift::kKinds] = {"Home", "Movies", "Shows", "Music", "Live TV", "Search", "Settings", "Evening"};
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
    s_pictures = true;
    ui::friends::begin("", 1700000000, 7);
    static const char *const kParts[8] = {"rest", "follow", "shapes", "lanterns", "race", "aurora", "passage", "storm"};
    for (int which = -1; which < 8; which++) {
        s_draws = s_points = 0;
        const double from = s_now;
        for (int kind = 0; kind < ui::theme::Kinds; kind++)
            if (s_share > 0.1 || (kind + which + 1) % 3 == 1)
                evening(kind, which, (which < 0 ? 640 : 60) * (s_share < 0.1 ? 0.06 : s_share < 1 ? 0.25 : 2), kind % 2);
        std::printf("%-9s %5.1f min: %.0f draws and %.0f points a second\n", which < 0 ? "all of it" : kParts[which], (s_now - from) / 60, (double)s_draws / (s_now - from), (double)s_points / (s_now - from));
    }
    for (int kind = 0; kind < ui::theme::Kinds; kind++)
        for (const bool there : {true, false})
            s_pictures = there, waits(kind);
    s_hall = true;                      /* and in the headset: on the big screen, and where the film is to be */
    for (const float margin : {320.f, 0.f})
        gfx::s_margin = margin, waits(ui::theme::Reef);
    s_hall = false, gfx::s_margin = 0;
    std::printf("waiting: %ld frames of its own\n", gfx::s_frames);
    if (s_failed) {
        std::printf("adrift: %d failure(s)\n", s_failed);
        return 1;
    }
    std::printf("adrift: ok\n");
    return 0;
}
