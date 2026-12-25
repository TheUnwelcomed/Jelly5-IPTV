/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: the scenes of ui/adrift.h that are made of the library's pictures: Home, Shows
 * and Music.
 */
#include "app/i18n.h"
#include "gfx/gfx_vector.h"
#include "ui/adrift_stage.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {
namespace adrift {

using namespace jelly;

void comes_up(Stage &s)
{
    s.jelly.put({s.between(-34, 34), -215, -14}, s.t, true);
}

bool comes(Stage &s, Vec there, double after)
{
    if (s.now - s.began < after)
        return false;
    Room way = s.room;
    way.low = -400, way.left = -500, way.right = 500;
    s.jelly.lead(there, 98, 1.2f);
    s.jelly.live(way, s.t, s.dt);
    return size(s.jelly.at() - there) < 16;
}

namespace {

/* How large a picture is afloat, by its shape. */
void sizes(Stage &s, Card &c)
{
    const float ratio = c.pic.r.h > 0 ? c.pic.r.w / c.pic.r.h : 1.78f;
    c.w = ratio > 1.2f ? s.between(42, 49) : ratio > 0.85f ? s.between(32, 36) : s.between(27, 31);
    c.h = c.w / ratio;
}

/* Every picture its own round: the ones from the left go on on the left, every other one behind;
 * those that were not on the screen come up out of the dark. */
void go_round(Stage &s)
{
    std::vector<Card *> all;
    for (Card &c : s.cards)
        all.push_back(&c);
    const auto x_of = [&](const Card *c) { return c->home ? c->pic.r.x + c->pic.r.w / 2 : (float)((c->title * 733) % 1920); };
    std::sort(all.begin(), all.end(), [&](const Card *a, const Card *b) { return x_of(a) < x_of(b); });
    const float lap = s.chance() < 0.5f ? 1.f : -1.f, n = (float)all.size();
    for (size_t i = 0; i < all.size(); i++) {
        Card &c = *all[i];
        const float x = -0.95f + 1.90f * ((float)i + 0.5f) / n, angle = std::acos(x);
        c.own = 100 + 16 * (uint32_t)i + (i % 3 ? 16 : 0);
        c.way = i % 2 ? angle : -angle;
        c.lap = lap * s.between(0.115f, 0.135f);
        c.wide = s.between(138, 176);
        c.deep = s.between(90, 128);
        c.high = s.between(-36, 42);
        sizes(s, c);
        c.speed = Vec();
        if (c.home) {
            c.at = s.from_screen(c.pic.r.x + c.pic.r.w / 2, c.pic.r.y + c.pic.r.h / 2);
            c.lifts = s.now + 0.25 + s.between(0, 1.2f);
            c.rolls = s.between(-0.25f, 0.25f);
        } else {
            c.at = Vec{c.wide * std::cos(c.way) * 1.1f, c.high - 30, c.deep * std::sin(c.way) - 60};
            c.lifts = s.now + 1.6 + s.between(0, 2.5f);
            c.yaw = s.between(-1, 1);
        }
    }
}

/* --- Home ------------------------------------------------------------------------------------- */

/* The pictures go round it. Every half a minute or so it goes for one, takes it down to the
 * console, and that throws the title's own picture up: something to watch. */
class OrbitScene : public Scene {
public:
    void begin(Stage &s) override
    {
        s.more_cards(12, s.cards.empty() || s.cards[0].pic.r.w > s.cards[0].pic.r.h ? 1.78f : 0.67f);
        go_round(s);
        comes_up(s);
        m_next = s.now + 9.5;
    }

    void live(Stage &s) override
    {
        m_for += s.dt / 0.62f;
        switch (m_step) {
        case Comes:
            if (comes(s, {0, 24, 0}, 1.0))
                go(Drifts), s.jelly.let_be();
            break;
        case Drifts:
            if (s.now > m_next && pick(s))
                go(Reaches);
            break;
        case Reaches: {          /* to it, and it comes along */
            Card &c = s.cards[m_card];
            s.jelly.box_to(kProjector, 0.35f);
            c.speed = c.speed * std::exp(-2.2f * s.dt);
            c.speed = c.speed + (Vec{within(c.at.x, -62, 62), 18, 38} - c.at) * (1.3f * s.dt);
            c.at = c.at + c.speed * s.dt;
            settle(c, s.dt);
            c.light = ease(c.light, 1, 2.5f, s.dt);
            const Vec over = c.at + Vec{0, 40, 6};
            s.jelly.lead(over, 125, 1.5f);
            s.jelly.look_at(c.at, s.t + 0.3);
            if (size(s.jelly.at() - over) < 17 || m_for > 7) {
                c.lit = 1;
                s.jelly.flash(0.7f);
                m_lets_go = false;
                go(Carries);
            }
            break;
        }
        case Carries: {          /* down to the console, and into its top */
            Card &c = s.cards[m_card];
            const Vec top = s.jelly.console()(shaped({0, kHigh, 0}));
            m_lets_go = m_lets_go || m_for > 4.5f || size(s.jelly.at() - (top + Vec{0, 50, 0})) < 24;
            s.jelly.lead(top + Vec{0, m_lets_go ? 56.f : 46.f, 0}, 105, 1.4f);
            m_in = clamp01(m_in + (m_lets_go ? 1.5f : 0.f) * s.dt);
            const Vec under = s.jelly.at() - s.jelly.up() * 40 + s.view.eye * 12;
            const Vec there = mix(under, top + Vec{0, 6 - 9 * m_in, 0}, smoothstep(m_in * 1.4f));
            c.speed = c.speed + ((there - c.at) * 26 - c.speed * 8.5f) * s.dt;
            c.at = c.at + c.speed * s.dt;
            settle(c, s.dt);
            as_disc(c, smoothstep(m_for / 1.1f), m_in);
            c.roll -= (2 + 16 * m_in) * s.dt * smoothstep(m_for / 1.1f);
            if (m_in >= 1) {
                s.jelly.flash(1);
                s.jelly.light_box(1);
                go(Shows);
            }
            break;
        }
        case Shows: {            /* the picture; and it watches */
            const bool shut = m_for > kShown;
            m_light.open = clamp01(m_light.open + (shut ? -2.2f : m_for > 0.9f ? 0.95f : 0.f) * s.dt / 0.62f);
            s.jelly.lead(Vec{m_side * (106 + 5 * drift(s.t * 0.2, 950)), 18 + 9 * drift(s.t * 0.17, 951), 30}, 80);
            s.jelly.look_at(m_light.middle, s.t + 0.3);
            if (shut && m_light.open <= 0) {
                Card &c = s.cards[m_card];
                s.jelly.light_box(0);
                s.jelly.flash(0.5f);
                c.led = false;
                c.at = s.jelly.console()(shaped({0, kHigh + 4, 0}));
                c.speed = {-m_side * 26, 88, -30};
                c.yaws = -m_side * 5;
                go(Drifts);
                s.jelly.box_free();
                s.jelly.let_be();
                m_next = s.now + s.between(20, 34);
            }
            break;
        }
        }
        if (m_step == Drifts || m_step == Comes) {     /* it pops back out, and grows */
            Card &c = s.cards.empty() ? m_none : s.cards[m_card];
            m_in = std::max(0.f, m_in - 0.8f * s.dt);
            if (m_w > 0)
                as_disc(c, smoothstep(m_in * 1.6f), m_in);
        }
        s.hush = ease(s.hush, m_step == Shows || (m_step == Carries && m_lets_go) ? 1.f : 0.f, 2.4f, s.dt);
        if (m_step != Comes)
            s.jelly.live(s.room, s.t, s.dt);
        s.drift_cards();
        if (s.watch_beat() && s.beats % 3 == 0 && m_step == Drifts)
            s.rings.push_back({s.jelly.at() - s.jelly.up() * 4, 26});
        s.drift_rings();
        s.place_light(m_light);
    }

    void draw(const Stage &s) override
    {
        s.shafts(1 - 0.6f * s.hush);
        s.motes(false);
        s.draw_cards(false);
        s.draw_rings();
        const Card *held = m_step == Carries ? &s.cards[m_card] : nullptr;
        if (held)
            s.draw_card(*held);
        const Adrift::Title *title = m_title >= 0 ? &s.titles[(size_t)m_title] : nullptr;
        const gfx::Texture *t = title ? art::get(title->backdrop, 1920, 1080) : nullptr;       /* (asked for as it is picked) */
        if (m_light.open > 0) {
            s.draw_light(m_light, t, 1);
            s.draw_light_lines(m_light, 1);
            s.draw_offer(m_light, *title, m_side < 0);     /* (it hangs over the other side) */
            s.draw_beam(m_light, 1);
        }
        gfx::push_opacity(s.here);
        s.jelly.draw_large(s.view);
        gfx::pop_opacity();
        s.draw_cards(true);
        s.motes(true);
    }

    std::string says(const Stage &s) const override
    {
        char n[8];
        std::snprintf(n, sizeof n, "%02d", (int)s.cards.size());
        return T("hjem på drift") + std::string(" : ") + n + " " + T("i bane");
    }
    int offers() const override { return m_step == Shows && m_light.open >= 0.8f ? m_title : -1; }

private:
    enum Step { Comes, Drifts, Reaches, Carries, Shows } m_step = Comes;
    static constexpr Vec kProjector{0, -84, 30};
    static constexpr float kShown = 13;       /* seconds a title is offered */

    void go(Step step) { m_step = step, m_for = 0; }
    static void settle(Card &c, float dt)
    {
        c.yaw = ease(c.yaw, 2 * kPi * std::round(c.yaw / (2 * kPi)), 3, dt);
        c.pitch = ease(c.pitch, 0, 3, dt), c.roll = ease(c.roll, 0, 3, dt);
        c.yaws = c.pitches = c.rolls = 0;
    }

    /* From the picture it is to a disc of about its size, and that so far into the console. */
    void as_disc(Card &c, float disc, float in) const
    {
        const float side = 30, small = 1 - 0.42f * smoothstep(in);
        c.disc = disc;
        c.w = (m_w + (side - m_w) * disc) * small, c.h = (m_h + (side - m_h) * disc) * small;
        c.faint = 1 - smoothstep((in - 0.80f) / 0.20f);
    }

    /* One that is well in sight, not one of those it had lately. */
    bool pick(Stage &s)
    {
        float best = -1e9f;
        int found = -1;
        for (size_t i = 0; i < s.cards.size(); i++) {
            const Card &c = s.cards[i];
            if (c.title < 0 || c.off < 1 || s.titles[(size_t)c.title].backdrop.empty() || c.title == m_had[0] || c.title == m_had[1] || c.title == m_had[2])
                continue;
            const float good = s.how_near(c.at) - 0.35f * std::fabs(c.at.x) + s.between(0, 70);
            if (good > best)
                best = good, found = (int)i;
        }
        if (found < 0) {
            m_next = s.now + 5;
            return false;
        }
        m_card = (size_t)found;
        Card &c = s.cards[m_card];
        c.led = true;
        m_title = c.title;
        m_had[m_hads++ % 3] = c.title;
        m_w = c.w, m_h = c.h, m_in = 0;
        m_side = s.jelly.at().x > 0 ? 1.f : -1.f;
        return true;
    }

    float m_for = 0;                          /* seconds at this step, the viewer's */
    double m_next = 0;
    size_t m_card = 0;
    int m_title = -1, m_had[3] = {-1, -1, -1}, m_hads = 0;
    float m_w = 0, m_h = 0, m_in = 0, m_side = 1;
    bool m_lets_go = false;
    Stage::Thrown m_light{{0, 27, -8}, 176, 99, 0, {}};
    Card m_none;
};

/* --- Shows ------------------------------------------------------------------------------------ */

/* It swims through with its console. Its rings wake the posters one by one; they follow it, one
 * after the other, near and far; the last one dawdles. */
class BroodScene : public Scene {
public:
    void begin(Stage &s) override
    {
        s.more_cards(kMost, 0.67f, Adrift::Title::Show);
        s.more_cards(5, 0.67f);                /* (a library of films has a brood too) */
        go_round(s);
        s.size = 4.5f;
        comes_up(s);
        for (Vec &v : m_trail)
            v = s.jelly.at();
    }

    void live(Stage &s) override
    {
        /* its way: round and round, over the whole of the stage, never quite the same */
        const auto path = [](double u) {
            return Vec{122 * (float)std::sin(u) + 10 * drift(u * 0.6, 970), 20 + 24 * (float)std::sin(1.63 * u + 0.25) + 6 * drift(u * 0.7, 971), 92 * (float)std::sin(2 * u) - 6};
        };
        if (!m_there) {
            m_there = comes(s, path(0), 0.9);
            if (m_there)
                for (int i = 0; i < kTrail; i++)       /* as if it had always been on its way */
                    m_trail[(m_last - i + kTrail) % kTrail] = path(-0.028 * i);
        } else {
            const bool awake = m_little.size() >= std::min((size_t)kMost, s.cards.size()) || s.now - s.began > 16;
            m_moves = ease(m_moves, awake ? 1.f : 0.f, 0.5f, s.dt);
            m_way += 0.165 * s.dt * m_moves;
            Room wide = s.room;
            wide.left = -150, wide.right = 150, wide.low = -40, wide.high = 62;
            s.jelly.lead(path(m_way), 78, 1.2f);
            s.jelly.live(wide, s.t, s.dt);
        }
        /* where it has been */
        if (size(s.jelly.at() - m_trail[m_last]) > 3) {
            m_last = (m_last + 1) % kTrail;
            m_trail[m_last] = s.jelly.at();
        }
        if (s.watch_beat() && s.beats % 2 == 0 && m_there && m_little.size() < s.cards.size())
            s.rings.push_back({s.jelly.at() - s.jelly.up() * 4, 26});
        s.drift_rings();
        s.drift_cards();
        wake(s);
        for (size_t i = 0; i < m_little.size(); i++) {
            Stage::Little &l = m_little[i];
            l.wake = std::min(1.f, l.wake + 0.75f * s.dt);
            /* so far behind it on its way; the last one takes its time, and then has to hurry */
            float back = 60 + 41 * (float)i;
            const bool last = i + 1 == m_little.size() && i > 2;
            if (last)
                back += 46 * smoothstep(0.5f + 1.4f * drift(s.t * 0.13, 975));
            const Vec behind = trail(back);
            l.there = behind + Vec{0, -10 + 9 * drift(s.t * 0.3, l.own + 5), 16 * drift(s.t * 0.23, l.own + 6)};
            l.pace = 88 + 60 * within(size(l.there - s.cards[l.card].at) / 90, 0, 1);
            s.swim_little(l);
        }
        name(s);
    }

    void draw(const Stage &s) override
    {
        s.shafts(1);
        s.motes(false);
        s.draw_rings();
        /* everything by how near it is */
        struct Thing {
            float near;
            int what;                     /* -1 the jellyfish, else a card */
        };
        std::vector<Thing> all{{s.how_near(s.jelly.at()), -1}};
        for (size_t i = 0; i < s.cards.size(); i++)
            all.push_back({s.how_near(s.cards[i].at) * smoothstep(s.cards[i].off), (int)i});
        std::sort(all.begin(), all.end(), [](const Thing &a, const Thing &b) { return a.near < b.near; });
        for (const Thing &t : all) {
            if (t.what < 0) {
                gfx::push_opacity(s.here);
                s.jelly.draw_large(s.view);
                gfx::pop_opacity();
                continue;
            }
            for (const Stage::Little &l : m_little)
                if (l.card == (size_t)t.what && !s.leaves)
                    s.draw_threads(l);
            s.draw_card(s.cards[(size_t)t.what]);
        }
        if (m_named >= 0 && m_name > 0.01f && !s.leaves) {
            const Card &c = s.cards[(size_t)m_named];
            const gfx::Point at = s.view(c.at + s.view.room({0, 0.62f * c.h, 0}));
            gfx::text(at.x, at.y - 26, s.titles[(size_t)c.title].name, {gfx::SemiBold, 26, 420}, alpha(kText, 0.92f * m_name * s.here), 1);
        }
        s.motes(true);
    }

    std::string says(const Stage &) const override
    {
        char c[8];
        std::snprintf(c, sizeof c, "%02d", (int)m_little.size());
        return T("serier på drift") + std::string(" : ") + c + " " + T("på slep");
    }

private:
    static constexpr size_t kMost = 9;
    static constexpr int kTrail = 260;

    /* A place so far back on its way. */
    Vec trail(float back) const
    {
        float gone = 0;
        for (int i = 0; i + 1 < kTrail; i++) {
            const Vec a = m_trail[(m_last - i + 2 * kTrail) % kTrail], b = m_trail[(m_last - i - 1 + 2 * kTrail) % kTrail];
            const float l = size(b - a);
            if (gone + l >= back && l > 0)
                return mix(a, b, (back - gone) / l);
            gone += l;
        }
        return m_trail[(m_last + 1) % kTrail];
    }

    /* The next one that a ring has lit wakes; and the rest go up out of sight. */
    void wake(Stage &s)
    {
        for (size_t i = 0; i < s.cards.size(); i++) {
            Card &c = s.cards[i];
            const bool is = std::any_of(m_little.begin(), m_little.end(), [&](const Stage::Little &l) { return l.card == i; });
            if (is) {
                const float w = 33, h = 29;          /* a bell is not so tall as a poster */
                c.w = ease(c.w, w, 1.6f, s.dt), c.h = ease(c.h, h, 1.6f, s.dt);
                continue;
            }
            const bool late = s.now - s.began > 13 && m_little.size() < kMost;
            if (m_little.size() < kMost && c.off >= 1 && (c.lit > 0.25f || late) && s.now > m_next) {
                Stage::Little l;
                l.card = i;
                l.own = 5000 + 40 * (uint32_t)i;
                l.beat = s.chance();
                c.led = true;
                c.lit = 1;
                m_little.push_back(l);
                m_next = s.now + s.between(0.25f, 0.6f);
            } else if (m_little.size() >= kMost || s.now - s.began > 15) {
                c.high += 40 * s.dt;
                c.faint = std::max(0.f, c.faint - 0.35f * s.dt);
            }
        }
    }

    /* The nearest of them has its name over it for a while. */
    void name(Stage &s)
    {
        int best = -1;
        float near = 34;
        for (const Stage::Little &l : m_little) {
            const Card &c = s.cards[l.card];
            const gfx::Point at = s.view(c.at);
            if (c.title >= 0 && l.wake >= 1 && s.how_near(c.at) > near && at.x > 260 && at.x < gfx::W - 260)
                best = (int)l.card, near = s.how_near(c.at);
        }
        if (best != m_named) {
            m_name = std::max(0.f, m_name - 3 * s.dt);
            if (m_name <= 0)
                m_named = best;
        } else if (best >= 0) {
            m_name = std::min(1.f, m_name + 2 * s.dt);
        }
    }

    bool m_there = false;
    double m_way = 0, m_next = 0;
    float m_moves = 0;
    Vec m_trail[kTrail];
    int m_last = 0;
    std::vector<Stage::Little> m_little;
    int m_named = -1;
    float m_name = 0;
};

/* --- Music ------------------------------------------------------------------------------------ */

/* The viewer rises until it is seen from right above: it is a record, a cover its label, the rings
 * it sent out the grooves; the console beside it has the arm. After a while another cover drops
 * down on it, and the last one goes back to the others. */
class RecordScene : public Scene {
public:
    void begin(Stage &s) override
    {
        s.more_cards(11, 1);
        go_round(s);
        comes_up(s);
        for (float &v : m_level)
            v = 0;
    }

    void live(Stage &s) override
    {
        const Vec place{-14, 6, 0};
        const float age = (float)(s.now - s.began);
        if (!m_there) {
            m_there = comes(s, place, 0.9);
            m_since = s.now;
        } else {
            s.jelly.lead(place, 40, 0.8f);
            s.jelly.live(s.room, s.t, s.dt);
        }
        const float up = m_there ? smoothstep((float)(s.now - m_since) / 5.5f) : 0;
        s.above = 0.35f + 0.90f * up;
        s.size = 4.6f - 0.42f * up;
        m_grooves = m_there ? smoothstep((float)(s.now - m_since - 1.2) / 5) : 0;
        const bool real = s.playing.card >= 0, still = real && s.playing.paused;
        s.jelly.turn_steadily(m_there && !still ? 0.52f : 0);
        s.jelly.spread(up);
        if (m_there)
            s.jelly.box_to(kPlayer, 0.9f);
        (void)age;
        /* how loud it is, low to high: no two bars the same */
        const double beat = s.now * 1.72;
        const float hit = std::exp(-5.5f * (float)(beat - std::floor(beat))), half = std::exp(-7 * (float)(beat * 2 - std::floor(beat * 2)));
        for (int i = 0; i < kBars; i++) {
            const float t = (float)i / kBars, low = std::exp(-t * 5);
            const float to = 0.10f + 0.62f * low * hit + 0.34f * (1 - low) * half * (0.5f + 0.5f * drift(s.now * 1.1, 1300 + (uint32_t)i)) +
                             0.26f * std::max(0.f, drift(s.now * (2.2 + 2.5 * t), 1200 + (uint32_t)i));
            m_level[i] += ((still ? 0.02f : to) - m_level[i]) * (1 - std::exp(-(to > m_level[i] ? 30.f : 7.f) * s.dt / 0.62f));
        }
        if (m_there && !still && hit > 0.9f && s.now > m_hit) {
            m_hit = s.now + 0.3;
            s.jelly.flash(0.32f);
        }
        change(s);
        s.drift_cards();
        /* round the record, not over it */
        for (Card &c : s.cards) {
            c.lit = std::max(0.f, c.lit - 0.5f * s.dt);
            if (!c.led)
                c.wide = 178, c.deep = 146 - 30 * std::fabs(std::cos(c.way)), c.high = 10 + 0.4f * (float)(c.own % 32);
        }
        m_arm = ease(m_arm, m_plays >= 0 && !still ? 1.f : 0.f, 1.2f, s.dt);
        m_track = m_plays < 0 ? 0 : real ? (s.playing.lasts > 0 ? clamp01((float)(s.playing.gone / s.playing.lasts)) : 0) : clamp01(m_track + s.dt / 0.62f / (float)kPlayed);
    }

    void draw(const Stage &s) override
    {
        s.shafts(0.6f);
        s.motes(false);
        record(s);
        gfx::push_opacity(s.here);
        const Card *label = m_plays >= 0 ? &s.cards[(size_t)m_plays] : nullptr;
        s.jelly.draw_large(s.view, label && !s.leaves ? art::get(label->pic.url, label->pic.max_w, label->pic.max_h) : nullptr, 0.94f * m_on);
        gfx::pop_opacity();
        bars(s);
        arm(s);
        s.draw_cards(false);
        s.draw_cards(true);
        if (label && label->title >= 0 && m_on > 0) {
            const Adrift::Title &t = s.titles[(size_t)label->title];
            const float a = s.here * smoothstep((m_on - 0.5f) * 2);
            gfx::text(96, gfx::H - 156, t.name, {gfx::Bold, 40, 520}, alpha(kText, 0.95f * a));
            gfx::text(96, gfx::H - 118, t.line, {gfx::Medium, 22, 520}, alpha(kText2, a));
        }
        s.motes(true);
    }

    std::string says(const Stage &s) const override
    {
        char c[16];
        const bool real = s.playing.card >= 0;
        const int left = (int)std::max(0.0, std::min(5999.0, real ? s.playing.lasts - s.playing.gone : kPlayed * (1 - m_track)));
        std::snprintf(c, sizeof c, "%02d:%02d", left / 60, left % 60);
        return T("musikk på drift") + std::string(" : ") + c;
    }
    void end(Stage &s) override
    {
        if (m_plays >= 0)
            s.cards[(size_t)m_plays].faint = 1;
    }

private:
    static constexpr int kBars = 72;
    static constexpr double kPlayed = 22;
    static constexpr float kEdge = 122;
    static constexpr Vec kPlayer{142, -34, -66};

    /* Another one on: it drops from above, a disc, and lies down on its bell. */
    void change(Stage &s)
    {
        if (!m_there || s.leaves || s.now < m_since + 4)
            return;
        const Vec top = s.jelly.at() + s.jelly.up() * 47;
        const int wants = s.playing.card;
        if (wants >= 0) {                    /* what plays is on it, and nothing else */
            if (m_next < 0 && m_plays != wants && s.cards[(size_t)wants].off >= 1)
                m_next = wants;
            if (m_next >= 0 && m_drops <= 0)
                take(s);
        } else if (m_next < 0 && (m_plays < 0 || m_track >= 1)) {
            for (int tries = 0; tries < 40 && m_next < 0; tries++) {
                const int i = std::min((int)s.cards.size() - 1, (int)(s.chance() * (float)s.cards.size()));
                if (i >= 0 && i != m_plays && i != m_was && s.cards[(size_t)i].off >= 1)
                    m_next = i;
            }
            if (m_next < 0)
                return;
            take(s);
        }
        if (m_next < 0)
            return;
        Card &c = s.cards[(size_t)m_next];
        m_drops = std::min(1.f, m_drops + s.dt / 0.62f / 2.3f);
        const float e = smoothstep(m_drops);
        const Vec over = top + Vec{0, 74, 0};
        c.at = mix(mix(m_from, over, e), mix(over, top, e), e);
        c.disc = smoothstep(m_drops * 1.8f);
        c.w = ease(c.w, 62, 3, s.dt), c.h = c.w;
        c.held = e;
        const Vec flat = s.jelly.up();       /* flat on it at last */
        const float spin = s.jelly.spin();
        Vec a = Vec{1, 0, 0} - flat * flat.x;
        a = unit(a);
        const Vec b = cross(a, flat), way = a * std::cos(spin) + b * std::sin(spin), side = a * -std::sin(spin) + b * std::cos(spin);
        const auto seen = [&](Vec v) { return Vec{dot(v, s.view.right), dot(v, s.view.up), dot(v, s.view.eye)}; };
        c.along = seen(way), c.upright = seen(side * -1);
        c.light = ease(c.light, 1, 3, s.dt);
        if (m_plays >= 0) {                  /* the last one gives way */
            m_on = std::max(0.f, m_on - 2.4f * s.dt);
            if (m_on <= 0)
                off(s);
        }
        if (m_drops >= 1 && m_plays < 0) {
            c.faint = 0;
            m_plays = m_was = m_next;
            m_next = -1, m_drops = 0;
            m_on = 1;
            m_track = 0;
            s.jelly.flash(0.9f);
            s.rings.clear();
        }
    }

    void take(Stage &s)
    {
        m_drops = 1e-4f;
        m_from = s.cards[(size_t)m_next].at;
        s.cards[(size_t)m_next].led = true;
    }

    void off(Stage &s)
    {
        Card &c = s.cards[(size_t)m_plays];
        c.led = false;
        c.faint = 1;
        c.disc = 0, c.held = 0;
        c.at = s.jelly.at() + s.jelly.up() * 52;
        c.speed = {s.between(-40, 40), 60, s.between(-40, 40)};
        c.w = c.h = 34;
        m_plays = -1;
    }

    /* On the record: so far out, that way round. */
    Vec on_it(const Stage &s, float r, float a) const { return Vec{s.jelly.at().x + r * std::cos(a), 1.5f, s.jelly.at().z + r * std::sin(a)}; }

    void record(const Stage &s) const
    {
        const float g = m_grooves, a = s.here;
        if (g <= 0)
            return;
        constexpr int kRound = 90;
        gfx::Point edge[kRound];
        const float r = kEdge * (0.35f + 0.65f * g);
        for (int i = 0; i < kRound; i++)
            edge[i] = s.view(on_it(s, r, 2 * kPi * (float)i / kRound));
        const gfx::Point mid = s.view(on_it(s, 0, 0));
        gfx::shape(edge, kRound, mid, alpha(0xff14060au, 0.86f * g * a), alpha(0xff0c0306u, 0.92f * g * a));
        /* the light lies on it in two sheaves that stay where they are, trembling a little */
        for (int k = 0; k < 2; k++) {
            constexpr int kFan = 12;
            gfx::Tinted p[2 * (kFan + 1)];
            uint16_t tri[6 * kFan];
            int m = 0;
            const float way = -0.75f + kPi * (float)k + 0.05f * drift(s.now * 0.6, 980 + (uint32_t)k);
            for (int i = 0; i <= kFan; i++) {
                const float u = 2 * (float)i / kFan - 1, w = way + 0.36f * u, c = (1 - u * u) * (1 - u * u);
                const gfx::Point in = s.view(on_it(s, 40, w)), out = s.view(on_it(s, r, w));
                p[2 * i] = {in.x, in.y, alpha(0xffffa0a8u, 0.05f * c * g * a)}, p[2 * i + 1] = {out.x, out.y, alpha(0xffffb4bau, 0.20f * c * g * a)};
                if (i) {
                    const auto add = [&](int x, int y, int z) {
                        const float t = (p[y].x - p[x].x) * (p[z].y - p[x].y) - (p[y].y - p[x].y) * (p[z].x - p[x].x);
                        tri[m++] = (uint16_t)x, tri[m++] = (uint16_t)(t >= 0 ? y : z), tri[m++] = (uint16_t)(t >= 0 ? z : y);
                    };
                    add(2 * i - 2, 2 * i - 1, 2 * i);
                    add(2 * i - 1, 2 * i + 1, 2 * i);
                }
            }
            gfx::surface(p, 2 * (kFan + 1), tri, m);
        }
        const auto groove = [&](float at, float width, uint32_t c, float strength) {
            gfx::Inked p[kRound];
            for (int i = 0; i < kRound; i++) {
                const float w = 2 * kPi * (float)i / kRound;
                const gfx::Point q = s.view(on_it(s, at, w));
                const float shine = std::pow(std::fabs(std::cos(w + 0.75f)), 14.f);
                p[i] = {q.x, q.y, width, alpha(gfx::mesh_mix(c, 0xffffc8cdu, shine * 0.8f), strength * (0.55f + 0.75f * shine) * a)};
            }
            gfx::line(p, kRound, true);
        };
        for (int i = 0; i < 19; i++) {
            const float at = 50 + 3.75f * (float)i, in = clamp01(g * 21 - (float)i);
            const bool gap = i == 5 || i == 10 || i == 14;       /* between the tracks */
            if (in > 0)
                groove(at * (0.8f + 0.2f * in), gap ? 1.5f : 0.9f, kRed, (gap ? 0.55f : 0.22f) * in);
        }
        groove(r, 2.2f, kRed, 0.9f * g);
    }

    /* How loud it is, round the label. */
    void bars(const Stage &s) const
    {
        const float in = m_grooves * m_on;
        if (in <= 0)
            return;
        gfx::Tinted p[4 * kBars];
        uint16_t tri[6 * kBars];
        int m = 0;
        for (int i = 0; i < kBars; i++) {
            const int k = i < kBars / 2 ? i * 2 : (kBars - 1 - i) * 2 + 1;       /* the same to both sides */
            const float a = 2 * kPi * ((float)i + 0.5f) / kBars + s.jelly.spin(), v = m_level[std::min(kBars - 1, k)], w = 0.62f * kPi / kBars;
            const float r0 = 44, r1 = r0 + 3 + 32 * v;
            const uint32_t c0 = alpha(kRed, 0.55f * in * s.here), c1 = alpha(gfx::mesh_mix(kRed, 0xffffd4d8u, v), (0.55f + 0.45f * v) * in * s.here);
            const gfx::Point q[4] = {s.view(on_it(s, r0, a - w)), s.view(on_it(s, r0, a + w)), s.view(on_it(s, r1, a + w * 0.8f)), s.view(on_it(s, r1, a - w * 0.8f))};
            for (int e = 0; e < 4; e++)
                p[4 * i + e] = {q[e].x, q[e].y, e < 2 ? c0 : c1};
            const auto add = [&](int x, int y, int z) {
                const float t = (p[y].x - p[x].x) * (p[z].y - p[x].y) - (p[y].y - p[x].y) * (p[z].x - p[x].x);
                tri[m++] = (uint16_t)x, tri[m++] = (uint16_t)(t >= 0 ? y : z), tri[m++] = (uint16_t)(t >= 0 ? z : y);
            };
            add(4 * i, 4 * i + 1, 4 * i + 2);
            add(4 * i, 4 * i + 2, 4 * i + 3);
        }
        gfx::surface(p, 4 * kBars, tri, m);
    }

    /* The arm: from the console to the groove it is in. */
    void arm(const Stage &s) const
    {
        const float in = m_grooves * s.here;
        if (in <= 0)
            return;
        const Vec foot = s.jelly.console()(shaped({0, kHigh, 0})) + Vec{0, 5, 0};
        const float r = kEdge + 10 - (kEdge + 10 - 114) * m_arm - (114 - 58) * m_track * m_arm;
        const Vec needle = on_it(s, r, 0.30f + 0.34f * (1 - m_arm)) + Vec{0, 2.5f + 14 * (1 - m_arm), 0};
        const Vec bend = mix(foot, needle, 0.74f) + Vec{9, 9, 3};
        gfx::Inked p[24], soft[24];
        for (int i = 0; i < 24; i++) {
            const float t = (float)i / 23;
            const gfx::Point at = s.view(mix(mix(foot, bend, t), mix(bend, needle, t), t) + Vec{0, 6 * std::sin(kPi * t), 0});
            p[i] = {at.x, at.y, 5 - 2 * t, alpha(kBone, 0.92f * in)};
            soft[i] = {at.x, at.y, 24, alpha(kRed, 0.22f * in)};
        }
        gfx::line(soft, 24, false, true);
        gfx::line(p, 24);
        const gfx::Point a = s.view(foot), n = s.view(needle);
        draw_spot(a, 13, alpha(0xff1c070cu, in));
        gfx::Inked ring[28];
        for (int i = 0; i < 28; i++)
            ring[i] = {a.x + 13 * std::cos(2 * kPi * (float)i / 28), a.y + 13 * std::sin(2 * kPi * (float)i / 28), 2, alpha(kBone, 0.9f * in)};
        gfx::line(ring, 28, true);
        const float glow = 0.55f + 0.45f * m_level[2];
        gfx::glow(n, 46 * glow, 46 * glow, alpha(kCore, 0.8f * in * m_arm));
        draw_spot(n, 5, alpha(0xffffe8eau, in));
    }

    bool m_there = false;
    double m_since = 0, m_hit = 0;
    float m_grooves = 0, m_level[kBars] = {}, m_arm = 0, m_track = 0;
    int m_plays = -1, m_next = -1, m_was = -1;
    float m_drops = 0, m_on = 0;
    Vec m_from;
};

} // namespace

std::unique_ptr<Scene> make_scene(Adrift::Kind kind)
{
    switch (kind) {
    case Adrift::Tickets:
        return make_golden();
    case Adrift::Brood:
        return std::make_unique<BroodScene>();
    case Adrift::Record:
        return std::make_unique<RecordScene>();
    case Adrift::OnAir:
        return make_on_air();
    case Adrift::Torch:
        return make_torch();
    case Adrift::Arcade:
        return make_arcade();
    case Adrift::Evening:
        return make_evening();
    default:
        return std::make_unique<OrbitScene>();
    }
}

} // namespace adrift
} // namespace ui
