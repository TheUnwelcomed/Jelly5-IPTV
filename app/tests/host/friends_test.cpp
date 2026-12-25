/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_FRIENDS_V1: who lives behind the pages (ui/friends.h). What is kept of them comes back as it
 * was, whatever has happened to the file and to the clock; they are never too few or too many; how often
 * the rare ones come is as it is said to be, and what is hard to get is; and the bodies of all kinds
 * there are hold together, large and small, at rest and in flight (ui/medusa.h).
 *
 * With an argument a little of it, for the sanitizers.
 */
#include "drawn.h"

#include "ui/brood.h"
#include "ui/friends.h"
#include "ui/world.h"

#include <cstring>
#include <set>
#include <string>

using namespace ui;
namespace fr = ui::friends;

static uint32_t s_seed = 1;
static uint32_t any_of_all()
{
    s_seed = s_seed * 1664525u + 1013904223u;
    return s_seed >> 8;
}
static float any() { return (float)(any_of_all() & 0xffff) / 65536.f; }

constexpr int64_t kNow = 1766620800, kDay = 86400;

/* All that has to be so, always. */
static void whole(int64_t now)
{
    const auto &all = fr::all();
    CHECK(all.size() >= 3 && all.size() <= (size_t)fr::kMost);
    std::set<uint32_t> ids;
    for (const fr::Friend &f : all) {
        CHECK(f.id && ids.insert(f.id).second && fr::by(f.id) == &f);
        CHECK(f.kind >= 0 && f.kind < Kind::Kinds && !f.name.empty() && f.name.size() <= 14 * 4);
        CHECK(f.tame >= 0 && f.tame <= 1 && f.lives >= 1 && f.born <= now);
        CHECK(f.grown(now) >= 0.35f && f.grown(now) <= 1.001f && f.size(now) > 4 && f.size(now) < 700);
        for (int i = 1; i < 9; i++)
            CHECK(f.trait(i) >= 0 && f.trait(i) <= 1);
        for (const auto &l : f.likes)
            CHECK(l.second >= 0 && l.second <= 1);
        const uint32_t best = f.best_friend();
        CHECK(best == 0 || (best != f.id && fr::by(best)));
    }
    CHECK(fr::met_kinds() >= 0 && fr::met_kinds() <= Kind::Kinds);
    CHECK(!fr::cartridge_in() || fr::has_cartridge());
}

static void kept()
{
    fr::begin("", kNow, 5);
    whole(kNow);
    CHECK(fr::all().size() == (size_t)fr::kFirst);
    std::set<std::string> names;
    for (const fr::Friend &f : fr::all())
        CHECK(names.insert(f.name).second);
    /* something happens to them */
    const uint32_t a = fr::all()[0].id, b = fr::all()[1].id;
    for (int i = 0; i < 40; i++)
        fr::met(a, b, 0.05f);
    fr::met(a, a, 1), fr::met(a, 12345, 1), fr::met(0, b, 1);
    CHECK(fr::by(a)->best_friend() == b && fr::by(b)->best_friend() == a);
    fr::rename(a, "  Bl\xC3\xA5  b\xC3\xA6r \x01\n\xFF\xC3");
    CHECK(fr::by(a)->name == "Bl\xC3\xA5 b\xC3\xA6r");
    fr::rename(a, "abcdefghijklmnopqrst");
    CHECK(fr::by(a)->name == "abcdefghijklmn");
    fr::rename(a, std::string(40, '\xF0'));
    CHECK(!fr::by(a)->name.empty() && fr::by(a)->name[0] >= 'A');
    fr::rename(77, "Nobody");
    fr::by(b)->games = 12, fr::by(b)->best = 34567, fr::by(b)->tame = 0.5f;
    CHECK(fr::seen(Kind::Aurora, kNow - 3 * kDay, 1.4f) && !fr::seen(Kind::Aurora, kNow, 0.5f) && fr::news() == Kind::Aurora && fr::news() == -1);
    CHECK(!fr::seen(-1, kNow) && !fr::seen(Kind::Kinds, kNow));
    CHECK(fr::page(Kind::Aurora).times == 2 && fr::page(Kind::Aurora).least == 0.5f && fr::page(Kind::Aurora).most == 1.4f);
    CHECK(fr::days_here(kNow) == 3 && fr::changed() && !fr::changed());
    fr::put_cartridge(true);
    CHECK(!fr::has_cartridge() && !fr::cartridge_in());
    fr::win_cartridge();
    CHECK(fr::cartridge_in() && fr::gold_after() == -1);
    fr::put_cartridge(false);
    /* and is all there the next time */
    const std::string was = fr::saved();
    fr::begin(was, kNow, 99);
    whole(kNow);
    CHECK(fr::saved() == was && fr::by(b)->best == 34567 && fr::by(a)->best_friend() == b);
    CHECK(fr::has_cartridge() && !fr::cartridge_in() && fr::page(Kind::Aurora).times == 2);
    /* a clock that is wrong, one way or the other, and what was written by one */
    for (const int64_t now : {(int64_t)0, kNow - 4000 * kDay, kNow + 40000 * kDay, kNow}) {
        fr::begin(was, now, 7);
        whole(now);
        for (int i = 0; i < 50; i++)
            fr::tick(1, now + i * 3600, 0, false);
        CHECK(fr::days_here(now) >= 0);
        whole(now + 50 * 3600);
    }
    /* they can be let go, but not all of them */
    fr::begin(was, kNow, 7);
    CHECK(!fr::let_go(1) && fr::let_go(a) && !fr::by(a) && fr::by(b)->best_friend() == 0);
    while (fr::let_go(fr::all().back().id)) {
    }
    CHECK(fr::all().size() == 3);
    whole(kNow);
    fr::Visit v;
    v.kind = Kind::Alien;
    int stay = 0;
    while (fr::stays(v, kNow))
        stay++;
    CHECK(stay == fr::kMost - 3 && !fr::stays(fr::Visit(), kNow));
    whole(kNow);
}

/* The file with anything at all done to it: whatever comes of it makes sense. */
static void broken(int times)
{
    fr::begin("", kNow, 5);
    fr::met(fr::all()[0].id, fr::all()[1].id, 0.5f);
    fr::seen(Kind::Sky, kNow, 1), fr::seen(Kind::Moon, kNow, 1), fr::win_cartridge();
    const std::string good = fr::saved();
    static const char *const kBits[] = {"null", "-1", "1e999", "\"\"", "{}", "[]", "true", "99999999999999999999", "\\u0000", "\"kind\"", "\xFF\xFE", "4294967296", "-0.0", "\"sky\"", "NaN", "["};
    for (int i = 0; i < times; i++) {
        std::string bad = good;
        const int hits = 1 + (int)(5 * any());
        for (int k = 0; k < hits && !bad.empty(); k++) {
            const size_t at = any_of_all() % bad.size(), n = 1 + any_of_all() % 12;
            const float how = any();
            if (how < 0.3f)
                bad[at] = (char)any_of_all();
            else if (how < 0.55f)
                bad.erase(at, n);
            else if (how < 0.7f)
                bad.resize(at);
            else
                bad.replace(at, std::min(n, bad.size() - at), kBits[any_of_all() % (sizeof kBits / sizeof kBits[0])]);
        }
        fr::begin(bad, kNow, (uint32_t)i);
        whole(kNow);
        const std::string once = fr::saved();
        fr::begin(once, kNow, 3);
        CHECK(fr::saved() == once);
    }
}

/* So often do they come, and so many are born. */
static void odds(int visits)
{
    for (int season = 0; season < 5; season++)
        for (const bool lured : {false, true}) {
            float all = 0;
            for (int k = 0; k < Kind::Kinds; k++) {
                const float p = fr::chance_of(k, season, lured);
                CHECK(p >= 0 && p < 1 && (kind_of(k).rarity != Kind::Common || p == 0));
                all += p;
            }
            CHECK(std::fabs(all - 1) < 1e-4f);
        }
    int by_rarity[2][6] = {};
    std::set<int> kinds;
    float least = 9999, most = 0;
    for (const bool lured : {false, true}) {
        fr::begin("", kNow, 11);
        for (int n = 0; n < visits;) {
            fr::tick(30, kNow, 0, lured);
            const fr::Visit v = fr::visit();
            if (v.kind < 0)
                continue;
            n++;
            by_rarity[lured][kind_of(v.kind).rarity]++;
            kinds.insert(v.kind);
            least = std::min(least, v.size), most = std::max(most, v.size);
            CHECK(v.size > 6 && v.size < 900 && v.seed);
            if (any() < 0.5f)
                fr::seen(v.kind, kNow, 1);
        }
        std::printf("of %d that came by%s:", visits, lured ? ", with the gold in the console" : "");
        for (int r = 1; r < 6; r++)
            std::printf(" %s %.2f %%", fr::rarity_name(r), 100.0 * by_rarity[lured][r] / visits);
        std::printf("\n");
        for (int r = lured ? 2 : 1; r < 5; r++)
            CHECK(by_rarity[lured][r] > by_rarity[lured][r + 1]);
    }
    CHECK(by_rarity[0][0] == 0 && by_rarity[1][5] > 2 * by_rarity[0][5]);
    CHECK(visits < 20000 || (by_rarity[0][5] > 0.002 * visits && by_rarity[0][5] < 0.008 * visits));
    CHECK(visits < 20000 || kinds.size() >= 35);
    std::printf("%zu kinds of them, from %.0f to %.0f points wide\n", kinds.size(), least, most);
    /* one that is called comes, soon */
    fr::call(Kind::Sky);
    float waited = 0;
    fr::Visit v;
    while ((v = fr::visit()).kind < 0 && waited < 60)
        fr::tick(0.1f, kNow, 0, false), waited += 0.1f;
    CHECK(v.kind == Kind::Sky && waited < 4);
    /* two weeks: it fills up, and no more than that; and only one kind of them begins again when it is old */
    fr::begin("", kNow, 21);
    for (int h = 0; h < 24 * 100; h++) {
        fr::tick(1, kNow + h * 3600, 0, false);
        whole(kNow + h * 3600);
        CHECK(h != 24 * 14 || fr::all().size() == (size_t)fr::kMost);
    }
    for (const fr::Friend &f : fr::all())
        CHECK(f.kind == Kind::Immortal || (f.lives == 1 && f.days(kNow + 100 * kDay) > 60));
    /* the gold: not in the first games, and nobody can tell; but whoever goes on gets there */
    int games = 0, longest = 0;
    const int viewers = 400;
    for (int i = 0; i < viewers; i++) {
        fr::begin("", kNow, 1000 + (uint32_t)i);
        int n = 0;
        for (;; n++) {
            const int after = fr::gold_after();
            CHECK(after == -1 || (after >= 12 && after <= 46));
            const int gets = (int)(70 * any() * any());         /* how far he comes in it */
            if (after >= 0 && gets >= after + 9)
                break;
            fr::tried(gets);
            CHECK(n < 2000);
        }
        games += n, longest = std::max(longest, n);
    }
    std::printf("the gold: %.0f games on average, %d at most\n", (double)games / viewers, longest);
    CHECK(games / viewers > 5);
}

/* Each kind, small, large and at the glass: resting, chased about, asleep; and drawn. */
static void bodies(double seconds)
{
    gfx::Drawing d, light;
    for (int kind = 0; kind < Kind::Kinds; kind++) {
        const Kind &k = kind_of(kind);
        CHECK(kind_kept_as(k.key) == kind && *k.name && *k.words && k.small > 0 && k.large >= k.small && k.ribs >= 0);
        for (int round = 0; round < 4; round++) {
            Medusa m;
            m.kind = kind;
            m.size = round == 0 ? k.small * 0.42f : round == 1 ? k.large * 2.9f : k.large;
            m.lies = kind == Kind::Upside;
            m.put({960, 540}, round == 3 ? 1.2f : 0.4f, 1 + any_of_all());
            CHECK(m.ropes() >= 0 && m.ropes() <= Medusa::kRopes);
            gfx::Point to{960, 540};
            double now = 5000 + 77 * kind, next = 0;
            const Coat coat = round % 2 ? own_coat(kind, m.own) : lit_coat(0xffff2d3fu, 0xff7a0010u, 0xffff5564u, 0xffe8e6e3u, 1);
            const double until = now + seconds;
            for (long f = 0; now < until; f++) {
                const float dt = any() < 0.02f ? 0.1f : any() < 0.02f ? 0.f : 1 / 60.f;
                now += dt;
                if (now > next)
                    next = now + 3 * any(), to = {1920 * any(), 1080 * any()};
                if (any() < 0.01f)
                    m.push({900 * (any() - 0.5f), 900 * (any() - 0.5f), 200 * (any() - 0.5f)}), m.tumble({9 * (any() - 0.5f), 9 * (any() - 0.5f), 9 * (any() - 0.5f)});
                m.asleep = round == 2 ? 1.f : 0.f;
                m.reach = 0.5f + any();
                m.swim(to, any(), 4 * any(), 1 + 2 * any(), any() < 0.1f, current_at(m.at, now), now, dt);
                CHECK(fine(m.at.x, m.at.y) && std::isfinite(m.z + m.leaning() + m.closed() + m.beam() + m.high()));
                CHECK(m.at.x > -900 && m.at.x < 2820 && m.at.y > -900 && m.at.y < 1980);
                if (f % 11 == 0) {
                    d.clear(), light.clear();
                    m.draw(d, light, coat, any(), now);
                    m.draw_shadow(d, coat, any());
                    d.draw(), light.draw();
                }
            }
        }
    }
    std::printf("%d kinds, the largest drawing %ld points\n", (int)Kind::Kinds, s_most);
}

int main(int argc, char **)
{
    const bool little = argc > 1;
    kept();
    broken(little ? 1500 : 20000);
    odds(little ? 3000 : 60000);
    bodies(little ? 2 : 12);
    if (s_failed) {
        std::printf("friends: %d failure(s)\n", s_failed);
        return 1;
    }
    std::printf("friends: ok\n");
    return 0;
}
