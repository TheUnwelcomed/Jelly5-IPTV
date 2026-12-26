/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_SOUND_V1: the music of each theme with those who play it, and every sound the menus make
 * (ui/sound.h): nothing that is no number, nothing too loud, nothing that only pushes the speakers out;
 * something to hear where there should be, and nothing at all once something else has the speakers.
 *
 * With an argument a little of it, for the sanitizers.
 */
#include "drawn.h"

#include "nuvio_input.h"
#include "ui/brood.h"
#include "ui/friends.h"
#include "ui/sound.h"
#include "ui/theme.h"
#include "ui/tides.h"

#include <atomic>
#include <thread>

using namespace ui;

constexpr int kGrain = 512;
static float s_out[2 * kGrain];

struct Heard {
    double all = 0, side = 0, mean = 0;
    float most = 0;
    long n = 0;
    void more()
    {
        for (int i = 0; i < kGrain; i++) {
            const float l = s_out[2 * i], r = s_out[2 * i + 1];
            CHECK(std::isfinite(l) && std::isfinite(r) && std::fabs(l) <= 1 && std::fabs(r) <= 1);
            all += 0.5 * (l * l + r * r), side += (l - r) * (l - r), mean += l + r;
            most = std::max(most, std::max(std::fabs(l), std::fabs(r)));
            n++;
        }
    }
    double loud() const { return 10 * std::log10(all / std::max(1L, n) + 1e-12); }
};

static double s_now = 100;
static Tides s_tides;

/* So long, as the console would have it: a picture, and what is played until the next. */
static Heard listen(int kind, Brood *b, double seconds, float asleep = 0)
{
    static Sea sea;
    static double owed = 0;
    Heard h;
    for (const double until = s_now + seconds; s_now < until;) {
        s_now += 1 / 60.;
        if (b)
            b->live(sea, s_now, 1 / 60.f);
        sound::tick(kind, b, 0, s_tides, asleep, s_now, 1 / 60.f);
        for (owed += 48000 / 60.; owed >= kGrain; owed -= kGrain)
            sound::render(s_out, kGrain), h.more();
    }
    return h;
}

static void music(double seconds, bool little)
{
    friends::begin("", 1766620800, 3);
    for (int kind = 0; kind < theme::Kinds; kind += little ? 2 : 1) {
        Brood b;
        b.set(12, 0.8f, true);
        sound::levels(2, 0);
        listen(kind, &b, 6);
        const Heard h = listen(kind, &b, seconds);
        std::printf("%-26s %6.1f dB, at most %.2f, %4.1f dB between left and right\n", theme::name_of(kind), h.loud(), h.most, 10 * std::log10(h.side / std::max(1L, h.n) + 1e-12));
        if (kind == theme::Glass) {
            CHECK(h.most < 1e-4f && !sound::wanted());
            continue;
        }
        CHECK(sound::wanted() && h.loud() > -54 && h.loud() < -14 && h.most < 0.8f && h.side > 0);
        CHECK(std::fabs(h.mean / (double)(2 * h.n)) < 0.002);
        /* a storm, and one that sings going by */
        s_tides.storm = 1, s_tides.bolt = 1;
        s_tides.passing.what = Tides::Passing::Whale, s_tides.passing.go = 0.4f, s_tides.passing.side = 1;
        const Heard storm = listen(kind, &b, 6);
        CHECK(storm.most <= 0.98f);
        s_tides = Tides();
        /* louder, softer (by turns: what is played is never the same, and has its quiet places), in the small
         * hours, and when nobody has been there for long */
        Heard high, low;
        for (int i = 0; i < 16; i++) {
            sound::levels(i % 2 ? 1 : 3, 0);
            listen(kind, &b, 0.8);
            const Heard now = listen(kind, &b, 1.2);
            Heard &to = i % 2 ? low : high;
            to.all += now.all, to.n += now.n;
        }
        CHECK(high.loud() > low.loud() + 2);
        listen(kind, &b, 25, 2);
        const Heard none = listen(kind, &b, 2, 2);
        CHECK(none.most < 2e-3f && !sound::wanted());
        sound::levels(2, 0);
        listen(kind, &b, 5);
        CHECK(sound::wanted());
        /* something else plays: at once, and for as long as that lasts */
        sound::hush(true);
        CHECK(!sound::wanted());
        const Heard end = listen(kind, &b, 0.5);
        CHECK(end.all > 0);
        const Heard gone = listen(kind, &b, 2);
        CHECK(gone.most < 1e-3f && sound::silent());
        sound::hush(false);
        CHECK(listen(kind, &b, 6).loud() > -50);
        sound::ebb();                   /* it goes down by itself, and comes back with the next picture */
        CHECK(!sound::wanted());
        Heard ebbs;
        for (int i = 0; i < 48000 * 5 / kGrain; i++) {
            sound::render(s_out, kGrain);
            ebbs.more();
            if (i == 48000 * 4 / kGrain)
                ebbs = Heard();
        }
        CHECK(ebbs.most < 0.05f);
    }
}

/* It is over some time: nothing goes on for good, and then the speakers may have another. */
static void ends(int kind)
{
    double waited = 0;
    while ((!sound::silent() || sound::wanted()) && waited < 25)
        listen(kind, nullptr, 0.5), waited += 0.5;
    CHECK(waited < 25);
}

static void effects(bool little)
{
    for (int kind = little ? 1 : 0; kind < theme::Kinds; kind += little ? 3 : 1) {
        sound::levels(0, 2);
        ends(kind);
        for (int e = 0; e < sound::Effects; e++) {
            const float x = (float)((e + kind) % 3) / 2;
            sound::play((sound::Effect)e, x, 2 * x - 1);
            CHECK(sound::wanted());
            const Heard h = listen(kind, nullptr, 2);
            CHECK(h.most > 0.004f && h.most < 0.7f);
            ends(kind);
        }
        /* everything at once */
        for (int i = 0; i < 400; i++)
            sound::play((sound::Effect)(i % sound::Effects), (float)(i % 7) / 6, 5, 9);
        CHECK(listen(kind, nullptr, 3).most <= 0.98f);
        ends(kind);
        sound::levels(0, 0);
        sound::play(sound::Won);
        CHECK(!sound::wanted() && listen(kind, nullptr, 1).most < 1e-4f);
    }
    /* the focus is heard where it goes, if he sent it there */
    sound::levels(0, 2);
    const auto goes = [](float x, float y) {
        sound::focus_at(x, y);
        sound::drawn(s_now);
        const Heard h = listen(theme::Glass, nullptr, 0.4);
        return h.most > 0.004f;
    };
    CHECK(!goes(300, 300));
    sound::pressed(NUVIO_BTN_RIGHT, s_now);
    CHECK(goes(600, 300) && !goes(600, 300));
    CHECK(!goes(900, 300));                                 /* (nobody pressed anything) */
}

/* The one that plays and the one that draws are two: neither waits for the other. */
static void both(int frames)
{
    std::atomic<bool> done{false};
    sound::levels(3, 3);
    std::thread plays([&] {
        Heard h;
        while (!done)
            sound::render(s_out, kGrain), h.more();
        CHECK(h.n > 0);
    });
    Brood b;
    b.set(14, 1, true);
    Sea sea;
    for (int f = 0; f < frames; f++) {
        s_now += 1 / 60.;
        b.live(sea, s_now, 1 / 60.f);
        sound::tick(f / 700 % theme::Kinds, &b, 0, s_tides, 0, s_now, 1 / 60.f);
        sound::play((sound::Effect)(f % sound::Effects), 0.5f, 0);
        if (f % 900 == 0)
            sound::hush(f % 1800 == 0);
    }
    done = true;
    plays.join();
    sound::hush(false);
}

int main(int argc, char **)
{
    const bool little = argc > 1;
    music(little ? 6 : 40, little);
    effects(little);
    both(little ? 1500 : 6000);
    if (s_failed) {
        std::printf("sound: %d failure(s)\n", s_failed);
        return 1;
    }
    std::printf("sound: ok\n");
    return 0;
}
