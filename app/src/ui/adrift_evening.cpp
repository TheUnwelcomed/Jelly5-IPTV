/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_EVENING_V1: an evening of their own. No titles and no channels: the place the theme is, with
 * nothing before it, and those who live there. One of them is followed about for a while. A smack of
 * very small ones comes by and finds together into things. They carry lanterns up and let them go,
 * swim a race for it, come up to see the northern lights, make way for the great one, and sit through
 * a storm. One thing after the other, in no order anybody knows, and none of it twice the same.
 */
#include "ui/adrift_stage.h"
#include "app/i18n.h"
#include "gfx/gfx_vector.h"
#include "ui/anim.h"
#include "ui/brood.h"
#include "ui/friends.h"
#include "ui/friends_screen.h"
#include "ui/screen.h"
#include "ui/smack.h"
#include "ui/sound.h"
#include "ui/theme.h"
#include "ui/tides.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace ui {
namespace adrift {

namespace {

using gfx::Inked;
using gfx::Point;
using jelly::clamp01;
using jelly::drift;
using jelly::kPi;

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}
float wave(double t, double every, float at = 0) { return std::sin((float)(std::fmod(t / every, 1.0) * 2 * (double)kPi) + at); }
std::string clock_now(int *minute, int *month, int *day)
{
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    *minute = tm.tm_min, *month = tm.tm_mon + 1, *day = tm.tm_mday;
    char c[8];
    std::snprintf(c, sizeof c, "%02d:%02d", tm.tm_hour, tm.tm_min);
    return c;
}

/* A lantern: paper over a frame, a light in it, and a tassel. */
void lantern(gfx::Drawing &d, gfx::Drawing &light, Point at, float size, float lean, uint32_t own, double now, float a)
{
    static const uint32_t kPaper[5][2] = {{0xffffe0a0u, 0xffff9038u}, {0xffffd890u, 0xffff7a2eu}, {0xffffd0c8u, 0xffff6a6au}, {0xfffff0c0u, 0xffffb040u}, {0xffd0f4ffu, 0xff58c0f0u}};
    const uint32_t *c = kPaper[own % 5];
    const float cs = std::cos(lean), sn = std::sin(lean), burn = 0.88f + 0.12f * drift(now * 3.1, 22000 + own % 97);
    const auto in = [&](float x, float y) { return Point{at.x + size * (x * cs - y * sn), at.y + size * (x * sn + y * cs)}; };
    Point p[20];
    for (int i = 0; i < 20; i++) {
        const float w = 2 * kPi * (float)i / 20, r = std::pow(std::fabs(std::cos(w)), 0.75f);
        p[i] = in(0.62f * (std::cos(w) < 0 ? -r : r), 0.80f * std::sin(w));
    }
    light.glow(at, 5.2f * size, 5.2f * size, alpha(c[1], 0.34f * burn * a));
    light.glow(at, 1.9f * size, 2.1f * size, alpha(c[0], 0.55f * burn * a));
    d.shape(p, 20, at, alpha(c[0], a), alpha(c[1], a));
    for (const float x : {-0.34f, 0.f, 0.34f}) {
        Inked e[7];
        for (int i = 0; i < 7; i++) {
            const float y = -0.74f + 1.48f * (float)i / 6;
            const Point q = in(x * std::sqrt(std::max(0.f, 1.1f - y * y)), y);
            e[i] = {q.x, q.y, 0.05f * size, alpha(blend(c[1], 0xff7a2408u, 0.55f), 0.7f * a)};
        }
        d.line(e, 7);
    }
    for (const float y : {-0.80f, 0.80f}) {
        const Point u = in(-0.30f, y), v = in(0.30f, y);
        const Inked e[2] = {{u.x, u.y, 0.16f * size, alpha(0xffc8862cu, a)}, {v.x, v.y, 0.16f * size, alpha(0xffc8862cu, a)}};
        d.line(e, 2);
    }
    for (int k = -1; k < 2; k++) {
        const float w = 0.12f * wave(now, 1.7, (float)(own % 7) + (float)k);
        const Point u = in(0.10f * (float)k, 0.86f), v = in(0.16f * (float)k + w, 1.42f);
        const Inked e[2] = {{u.x, u.y, 0.07f * size, alpha(0xffd84a3cu, a)}, {v.x, v.y, 0.03f * size, alpha(0xffd84a3cu, 0.8f * a)}};
        d.line(e, 2);
    }
}

class EveningScene : public Scene {
public:
    void begin(Stage &s) override
    {
        m_world = theme::has_world();
        m_seed = s.seed | 1;
        m_at = {gfx::W / 2, gfx::H / 2};
        turn_to(s, m_world ? Rest : Shapes);
    }
    void end(Stage &) override { leave_off(); }
    bool ended(const Stage &) const override { return m_done; }

    void live(Stage &s) override
    {
        const float dt = s.dt / 0.62f, t = (float)(s.now - m_since);
        m_dt = dt;
        const float out = clamp01((m_lasts - t) / 3.f), in = clamp01(t / 3.f);
        m_much = smoothstep(std::min(in, out));
        const auto to = [&](float &v, float want, float rate) { v += (want - v) * (1 - std::exp(-rate * dt)); };
        float dim = 0, zoom = 1.05f + 0.05f * drift(s.now * 0.04, 22100);
        Point at{gfx::W / 2 + 40 * drift(s.now * 0.05, 22101), gfx::H / 2 + 24 * drift(s.now * 0.045, 22102)};
        Brood *b = theme::crowd();
        switch (m_is) {
        case Follow: {
            const Brood::One *o = b ? b->find(m_who) : nullptr;
            if (!o || o->leaves || s.now > m_other_at)
                o = choose(b, s.now);
            if (o) {
                const float close = std::min(3.3f, std::max(1.5f, 360 / std::max(40.f, o->s()))), fresh = smoothstep(clamp01((float)(s.now - m_chosen) / 3.5f));
                zoom = 1.15f + (close - 1.15f) * fresh;
                at = o->on(0, -0.05f);
            }
            break;
        }
        case Shapes:
            dim = 0.55f;
            shapes(s);
            break;
        case Lanterns:
            dim = 0.44f;
            lanterns(s, b);
            break;
        case Race:
            dim = 0.22f;
            race(s, b);
            break;
        case Aurora: dim = 0.40f; break;
        case Passage: dim = 0.16f; break;
        default: break;
        }
        /* (where it is dark already there is less of it to do) */
        static const float kDark[theme::Kinds] = {1, 0.62f, 1, 0.92f, 0.85f, 0.20f};
        to(m_dim, dim * kDark[std::max(0, std::min((int)theme::Kinds - 1, theme::kind()))] * m_much, 1.2f);
        to(m_zoom, m_is == Follow ? zoom : 1 + (zoom - 1), m_is == Follow ? 0.75f : 0.5f);
        to(m_at.x, at.x, m_is == Follow ? 1.8f : 0.6f), to(m_at.y, at.y, m_is == Follow ? 1.8f : 0.6f);
        const float hx = gfx::W / 2 / m_zoom, hy = gfx::H / 2 / m_zoom;     /* (it does not look past the edges) */
        m_seen = {std::max(hx, std::min(gfx::W - hx, m_at.x)), std::max(hy, std::min(gfx::H - hy, m_at.y))};
        if (t > m_lasts)
            next(s);
    }

    bool ground(const Stage &s) override
    {
        if (!m_world)
            return false;
        theme::closer({0, 0, gfx::W, gfx::H}, m_seen, m_zoom, s.here);
        if (m_dim > 0.01f)
            gfx::fill({0, 0, gfx::W, gfx::H}, alpha(0xff000006u, m_dim * s.here));
        return true;
    }

    void draw(const Stage &s) override
    {
        gfx::push_plain();
        gfx::push_opacity(s.here);
        if (m_is == Aurora)
            aurora(s.now, m_much);
        gfx::push_place(gfx::W / 2 - m_seen.x * m_zoom, gfx::H / 2 - m_seen.y * m_zoom, m_zoom);
        if (m_is == Race || m_hoops > 0.01f)
            draw_race(s);
        if (!m_lights.empty() || m_is == Lanterns)
            draw_lanterns(s);
        gfx::pop_place();
        if (m_is == Shapes)
            m_smack.draw(s.now, m_much, m_world ? theme::sign_look(theme::kind()).core : 0xffff6a78u);
        if (m_is == Follow)
            caption(s);
        if (m_is == Race)
            board(s);
        gfx::pop_opacity();
        gfx::pop_plain();
    }

    std::string says(const Stage &) const override
    {
        switch (m_is) {
        case Shapes: return T("mange små");
        case Lanterns: return T("lyktekveld");
        case Race: return T("kappløp, to runder");
        case Aurora: return T("nordlys");
        case Passage: return T("den store er på vei");
        case Storm: return T("uvær der oppe");
        default: return "";
        }
    }

private:
    enum Is { Rest, Follow, Shapes, Lanterns, Race, Aurora, Passage, Storm, kAll };

    float chance()
    {
        m_seed ^= m_seed << 13;
        m_seed ^= m_seed >> 17;
        m_seed ^= m_seed << 5;
        return (float)(m_seed >> 8) / 16777216.f;
    }

    /* What they were at ends, and they go back to their own lives. */
    void leave_off()
    {
        listens_to = 0;
        if (Brood *b = theme::crowd())
            b->all_to(Brood::Nothing);
    }

    void turn_to(Stage &s, Is is)
    {
        static const float kLasts[kAll] = {13, 54, 92, 112, 95, 84, 80, 85};
        leave_off();
        m_is = is;
        m_since = s.now;
        m_lasts = kLasts[is] * (0.9f + 0.2f * chance());
        Brood *b = theme::crowd();
        switch (is) {
        case Follow: m_who = 0, m_other_at = 0; break;
        case Shapes:
            m_smack.begin({-60, -60, gfx::W + 120, gfx::H + 120}, m_seed);
            m_shape_at = s.now + 2.5, m_shapes = 0;
            break;
        case Lanterns:
            if (b)
                b->all_to(Brood::Lanterns);
            break;
        case Race:
            if (b)
                b->all_to(Brood::Race);
            m_go = s.now + 11, m_won = 0;
            for (float &h : m_hoop)
                h = 0;
            break;
        case Aurora:
            if (b)
                b->all_to(Brood::Sky);
            break;
        case Passage: friends::call(Kind::Sky); break;
        case Storm: theme::weather().turn_to(Weather::Storm); break;
        default: break;
        }
    }

    /* The next one: out of a bag that has each of them once; between two of them the place alone. */
    void next(Stage &s)
    {
        if (evening_only >= 0) {
            turn_to(s, (Is)evening_only);
            return;
        }
        if (m_world && m_is != Rest) {
            turn_to(s, Rest);
            return;
        }
        if (m_bag.empty()) {
            if (m_filled) {
                m_done = true;          /* that was all of it, this time */
                m_since = s.now, m_lasts = 1e6f;
                return;
            }
            m_filled = true;
            if (!m_world) {
                m_bag = {Shapes, Shapes};
            } else {
                m_bag = {Follow, Shapes, Lanterns, Race, Aurora, Storm};
                if (chance() < (friends::cartridge_in() ? 0.8f : 0.3f))
                    m_bag.push_back(Passage);
                for (size_t i = m_bag.size(); i > 1; i--)
                    std::swap(m_bag[i - 1], m_bag[(size_t)(chance() * 0.9999f * (float)i)]);
                m_bag.push_back(Follow);        /* (it begins with one of them) */
            }
        }
        Is is = m_bag.back();
        m_bag.pop_back();
        const Brood *b = theme::brood();
        const size_t many = b ? b->all().size() : 0;
        if ((is == Race && many < 3) || ((is == Follow || is == Lanterns || is == Aurora) && many < 1))
            is = Shapes;
        turn_to(s, is);
    }

    /* --- one of them --------------------------------------------------------------------------------- */

    const Brood::One *choose(const Brood *b, double now)
    {
        if (!b || b->all().empty())
            return nullptr;
        const Brood::One *best = nullptr;
        float most = -1;
        for (const Brood::One &o : b->all()) {      /* rather somebody who is up to something, and has a name */
            if (o.leaves || o.fades || o.at.x < 60 || o.at.x > gfx::W - 60 || o.at.y < 40 || o.at.y > gfx::H - 40)
                continue;
            const bool busy = o.act == Brood::One::Catch || o.act == Brood::One::Play || o.act == Brood::One::Follow || o.act == Brood::One::Loop || o.act == Brood::One::Hello;
            const float w = (o.who == m_who ? 0.05f : 1.f) * (busy ? 1.6f : o.asleep > 0.5f ? 0.45f : 1.f) * (o.guest ? 1.5f : 1.f) * (0.4f + chance());
            if (w > most)
                most = w, best = &o;
        }
        if (best) {
            m_who = best->who;
            listens_to = best->who;
            m_chosen = now;
            m_other_at = now + 24 + 8 * chance();
        }
        return best;
    }

    void caption(const Stage &s) const
    {
        const Brood *b = theme::brood();
        const Brood::One *o = b ? b->find(m_who) : nullptr;
        if (!o)
            return;
        const friends::Friend *f = friends::by(o->who);
        const float a = m_much * smoothstep(clamp01((float)(s.now - m_chosen - 1.6) / 0.9f)) * smoothstep(clamp01((float)(m_other_at - s.now) / 0.8f));
        const std::string name = f ? f->name : T(kind_of(o->kind).name), doing = what_it_does(*b, *o);
        const float x = 96, y = gfx::H - 150;
        gfx::glow({x + 220, y}, 460, 120, alpha(0xff000000u, 0.42f * a));
        gfx::text(x, y, name, {gfx::Bold, 46}, alpha(0xffffffffu, a));
        gfx::text(x, y + 38, doing, {gfx::Medium, 25}, alpha(0xffe4e8ecu, 0.85f * a));
    }

    /* --- the very small ones -------------------------------------------------------------------------- */

    void shapes(const Stage &s)
    {
        int minute = 0, month = 0, day = 0;
        const std::string clock = clock_now(&minute, &month, &day);
        const gfx::Rect place{300, 225, 1320, 560};
        if (m_smack.is() == Smack::Words && m_says_time && minute != m_minute)
            m_minute = minute, m_smack.into(Smack::Words, clock, place, s.now);     /* (it is another by now) */
        if (s.now > m_shape_at) {
            const bool ends = s.now - m_since > m_lasts - 5;
            m_shape_at = s.now + 10.5;
            m_says_time = false;
            if (ends) {
                m_smack.into(Smack::Loose, "", place, s.now);
            } else if (m_shapes % 4 == 0) {
                m_says_time = true, m_minute = minute;
                m_smack.into(Smack::Words, clock, place, s.now);
            } else if (m_shapes % 4 == 2 && !friends::all().empty() && chance() < 0.6f) {
                const friends::Friend &f = friends::all()[(size_t)(chance() * 0.9999f * (float)friends::all().size())];
                const std::string name = Sign::readable(f.name).substr(0, 8);
                m_smack.into(name.empty() ? Smack::Heart : Smack::Words, name, place, s.now);
            } else {
                static const Smack::What kAny[9] = {Smack::Whale, Smack::Heart, Smack::Medusa, Smack::Star, Smack::Wave, Smack::Galaxy, Smack::Ring, Smack::Note, Smack::Anchor};
                Smack::What w = kAny[(size_t)(chance() * 8.999f)];
                if (w == m_last)
                    w = w == Smack::Whale ? Smack::Galaxy : Smack::Whale;
                if (month == 12 && chance() < 0.45f)
                    w = Smack::Tree;
                else if (month == 10 && chance() < 0.45f)
                    w = Smack::Pumpkin;
                if ((month == 12 && day == 31) || (month == 1 && day == 1))
                    w = Smack::Burst;
                m_last = w;
                m_smack.into(w, "", place, s.now);
            }
            m_shapes++;
            if (!ends)
                sound::play(sound::Gather);
        }
        m_smack.live(s.now, m_dt);
    }

    /* --- lanterns -------------------------------------------------------------------------------------- */

    struct Light {
        Point at;
        float v = 0, born = 0, size = 20;
        uint32_t own = 1;
        bool far = false;
    };

    void lanterns(const Stage &s, Brood *b)
    {
        if (b)
            for (const Brood::Light &l : b->let_go()) {
                sound::play(sound::Lantern, l.at.x / gfx::W, 1 - 2 * l.at.y / gfx::H);
                Light n;
                n.at = l.at, n.own = l.own * 7 + (uint32_t)m_lights.size() * 13 + 3, n.size = 19 + 6 * noise((float)(n.own % 911));
                m_lights.push_back(n);
            }
        /* and others, somebody else's, a long way off */
        if (s.now > m_far_at && m_much > 0.3f) {
            m_far_at = s.now + 0.5 + 0.9 * chance();
            Light n;
            n.far = true;
            n.size = 5 + 6 * chance() * chance(), n.own = (uint32_t)(chance() * 9000) + 1;
            n.at = {gfx::W * (0.02f + 0.96f * chance()), gfx::H * (0.55f + 0.5f * chance())};
            m_lights.insert(m_lights.begin(), n);
        }
        if (m_lights.size() > 110)
            m_lights.erase(m_lights.begin());
    }

    void draw_lanterns(const Stage &s)
    {
        m_d.clear(), m_l.clear();
        for (size_t i = m_lights.size(); i-- > 0;) {
            Light &l = m_lights[i];
            l.born += m_dt;
            l.v += (-(l.far ? 1.1f * l.size : 20 + 10 * noise((float)(l.own % 503))) - l.v) * (1 - std::exp(-0.5f * m_dt));      /* up, slowly */
            l.at.y += l.v * m_dt, l.at.x += (9 * drift(s.now * 0.17, 22200 + l.own % 89) + 14 * s.here * theme::tides().current) * m_dt;
            const float a = (l.far ? 0.62f : 1.f) * smoothstep(clamp01(l.born / (l.far ? 3.f : 0.6f))) * smoothstep(clamp01((l.at.y + 60) / 150)) * (m_is == Lanterns ? 1.f : m_much);
            if (l.at.y < -60 || (m_is != Lanterns && m_is != Rest)) {
                m_lights.erase(m_lights.begin() + (long)i);
                continue;
            }
            lantern(m_d, m_l, l.at, l.size, 0.12f * wave(s.now, 3.9, (float)(l.own % 13)), l.own, s.now, m_is == Lanterns ? a : a * clamp01(1 - (float)(s.now - m_since) / 5));
        }
        if (const Brood *b = theme::brood())
            for (const Brood::One &o : b->all())
                if (o.carries) {
                    const Point at = o.on(0, -0.62f), root = o.on(0, -0.05f);
                    const Inked e[2] = {{root.x, root.y, 1.6f, 0x80ffe0b0u}, {at.x, at.y - 14, 1.2f, 0x80ffe0b0u}};
                    m_d.line(e, 2);
                    lantern(m_d, m_l, at, 17 + 0.07f * o.s(), 0.4f * o.leaning(), o.own * 7 + 3, s.now, m_much);
                }
        gfx::push_light();
        m_l.draw();
        gfx::pop_light();
        m_d.draw();
    }

    /* --- the race ------------------------------------------------------------------------------------- */

    static constexpr int kHoops = 12;

    void race(const Stage &s, Brood *b)
    {
        m_hoops = m_much;
        if (!b)
            return;
        if (m_go > 0 && s.now >= m_go) {
            b->go(s.now);
            sound::play(sound::Go);
            m_go = 0;
            m_started = s.now;
        }
        const int left = m_go > 0 ? (int)std::ceil((m_go - s.now) / 1.5) : 0;      /* red, amber */
        if (left != m_left && (left == 1 || left == 2))
            sound::play(sound::Count);
        m_left = left;
        for (const Brood::One *o : b->places())
            for (int i = 0; i < kHoops; i++) {
                const Point h = Brood::course((float)i / kHoops);
                if (std::hypot(o->at.x - h.x, o->at.y - h.y) < 84)
                    m_hoop[i] = 1;
            }
        for (float &h : m_hoop)
            h *= std::exp(-1.5f * m_dt);
        if (!m_won && b->winner()) {
            m_won = b->winner(), m_won_at = s.now;
            sound::play(sound::Won);
            m_lasts = (float)(s.now - m_since) + 14;
        }
    }

    void draw_race(const Stage &s)
    {
        m_d.clear(), m_l.clear();
        const uint32_t c = blend(theme::sign_look(theme::kind()).color, 0xffffffffu, 0.25f);
        for (int i = 0; i < kHoops; i++) {
            const float u = (float)i / kHoops;
            const Point m = Brood::course(u), n = Brood::course(u + 0.01f);
            const float w = std::atan2(n.y - m.y, n.x - m.x), on = m_hoop[i], a = m_much * (0.40f + 0.60f * on);
            const float cs = std::cos(w), sn = std::sin(w), rx = 26 + 6 * on, ry = 92 + 10 * on + 3 * wave(s.now, 2.7, (float)i);
            const uint32_t ink = i == 0 ? blend(0xffffe08au, 0xffffffffu, on) : blend(c, 0xffffffffu, 0.5f * on);
            Inked p[40];
            for (int j = 0; j < 40; j++) {
                const float g = 2 * kPi * (float)j / 40, x = rx * std::cos(g), y = ry * std::sin(g);
                const bool dark = i == 0 && (j / 2) % 2;
                p[j] = {m.x + x * cs - y * sn, m.y + x * sn + y * cs, i == 0 ? 7.f : 3.4f, alpha(dark ? 0xff20242cu : ink, a)};
            }
            m_d.line(p, 40, true);
            m_l.glow(m, 120, 120, alpha(ink, (0.06f + 0.36f * on) * m_much));
        }
        /* three lights, and then it goes */
        const float left = m_go > 0 ? (float)(m_go - s.now) : 0, gone = m_go > 0 ? 0.f : (float)(s.now - m_started);
        if (m_go > 0 ? left < 4.2f : gone < 2.5f) {
            const Point at{960, 214};
            for (int i = 0; i < 3; i++) {
                static const uint32_t kLight[3] = {0xffff4a3cu, 0xffffc23cu, 0xff4ae884u};
                const bool on = m_go > 0 ? (i == 0 ? left < 3 : i == 1 ? left < 1.5f && left >= 0 : false) : i == 2;
                const Point q{at.x + 74 * ((float)i - 1), at.y};
                const float a = m_much * (m_go > 0 ? 1.f : clamp01((2.5f - gone) / 0.8f));
                Point p[18];
                for (int j = 0; j < 18; j++)
                    p[j] = {q.x + 25 * std::cos(2 * kPi * (float)j / 18), q.y + 25 * std::sin(2 * kPi * (float)j / 18)};
                m_d.shape(p, 18, q, alpha(on ? kLight[i] : 0xff20242cu, a), alpha(on ? kLight[i] : 0xff14161cu, a));
                if (on)
                    m_l.glow(q, 120, 120, alpha(kLight[i], 0.6f * a));
            }
        }
        /* the winner has earned it */
        const Brood *b = theme::brood();
        if (const Brood::One *o = m_won && b ? b->find(m_won) : nullptr) {
            const float t = (float)(s.now - m_won_at);
            for (int i = 0; i < 46; i++) {
                const float g = (float)std::fmod(t * 0.55 + (double)noise((float)i * 1.7f), 1.0), w = 2 * kPi * noise((float)i * 2.9f), r = (30 + 200 * noise((float)i * 5.1f)) * std::sqrt(g);
                m_l.glow({o->at.x + r * std::cos(w), o->at.y - 20 + r * std::sin(w) + 90 * g * g}, 9 * (1 - 0.5f * g), 9 * (1 - 0.5f * g), alpha(i % 3 ? 0xffffd45au : 0xffffffffu, (1 - g) * m_much));
            }
            m_l.glow(o->at, 200, 200, alpha(0xffffc84au, 0.30f * m_much));
        }
        m_d.draw();
        gfx::push_light();
        m_l.draw();
        gfx::pop_light();
        m_hoops = m_much;
    }

    static std::string name_of(const Brood::One &o)
    {
        const friends::Friend *f = friends::by(o.who);
        return f ? f->name : T(kind_of(o.kind).name);
    }

    void board(const Stage &s) const
    {
        const Brood *b = theme::brood();
        if (!b)
            return;
        if (m_won) {
            const Brood::One *o = b->find(m_won);
            const friends::Friend *f = friends::by(m_won);
            const float t = (float)(s.now - m_won_at), a = m_much * smoothstep(clamp01(t / 0.6f));
            char c[200];
            std::snprintf(c, sizeof c, T("%s vant!"), f ? f->name.c_str() : o ? T(kind_of(o->kind).name) : "");
            gfx::glow({gfx::W / 2, 872}, 620, 130, alpha(0xff000000u, 0.5f * a));
            gfx::text(gfx::W / 2, 884, c, {gfx::Bold, 66}, alpha(0xffffe08au, a), 1);
            if (f && f->wins > 1) {
                std::snprintf(c, sizeof c, T("Det er %d seire nå"), f->wins);
                gfx::text(gfx::W / 2, 930, c, {gfx::Medium, 26}, alpha(0xffffffffu, 0.8f * a), 1);
            }
            return;
        }
        const std::vector<const Brood::One *> all = b->places();
        const float a = m_much * (m_go > 0 ? 0.f : smoothstep(clamp01((float)(s.now - m_started - 2) / 1.f)));
        for (int i = 0; i < 3 && i < (int)all.size(); i++) {
            const float y = gfx::H - 190 + 40 * (float)i;
            char n[8];
            std::snprintf(n, sizeof n, "%d", i + 1);
            gfx::text(96, y, n, {gfx::Bold, 30}, alpha(i == 0 ? 0xffffd45au : 0xffc8ccd2u, a));
            gfx::text(134, y, name_of(*all[(size_t)i]), {gfx::SemiBold, 30, 420}, alpha(0xffffffffu, a * (1 - 0.18f * (float)i)));
        }
    }

    /* --- northern lights: curtains of it, seen from down there -------------------------------------------- */

    void aurora(double now, float a) const
    {
        if (a <= 0.01f)
            return;
        gfx::push_light();
        for (int k = 0; k < 4; k++) {
            constexpr int nx = 62, ny = 6;
            static gfx::Tinted p[(nx + 1) * (ny + 1)];
            static uint16_t t[6 * nx * ny];
            static const uint32_t kFoot[4] = {0xff3cffa0u, 0xff4affc8u, 0xff8aff7au, 0xff40e8ffu}, kTop[4] = {0xff7a4affu, 0xffc04ad8u, 0xff3a7affu, 0xffff5aa0u};
            const float deep = (float)k * 1.9f, breath = 0.62f + 0.38f * drift(now * 0.09, 22300 + (uint32_t)k);
            int m = 0;
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / nx, x = -80 + 2080 * u;
                const float foot = 300 + 62 * (float)k - 40 + 74 * std::sin(3.1f * u + 0.19f * (float)std::fmod(now, 1000.0) + deep) + 52 * drift(now * 0.10 + 2.3 * u, 22310 + (uint32_t)k), high = 250 + 90 * drift(now * 0.13 + 1.7 * u, 22320 + (uint32_t)k);
                /* it hangs in folds, and rays run along it */
                const float ray = 0.40f + 0.60f * std::pow(0.5f + 0.5f * std::sin(46 * u + 5 * std::sin(3.3f * u + deep) + 0.9f * (float)std::fmod(now * (k % 2 ? 1 : -1), 1000.0) + 3 * drift(now * 0.21 + 3 * u, 22330 + (uint32_t)k)), 2.f);
                const float some = clamp01(0.62f + 0.8f * drift(now * 0.07 + 1.1 * u, 22340 + (uint32_t)k)) * std::sin(kPi * clamp01(u * 0.96f + 0.02f));
                for (int j = 0; j <= ny; j++) {
                    const float v = (float)j / ny;          /* 0 its foot .. 1 its top */
                    const float on = v < 0.12f ? smoothstep(v / 0.12f) : std::pow(1 - (v - 0.12f) / 0.88f, 1.5f);
                    p[i * (ny + 1) + j] = {x + 60 * v, foot - high * (0.7f + 0.5f * ray) * v, alpha(blend(kFoot[k], kTop[k], smoothstep(clamp01(1.25f * v - 0.1f))), 0.74f * on * ray * some * breath * a)};
                    if (i < nx && j < ny) {
                        const int o = i * (ny + 1) + j, n = ny + 1;
                        for (const int e : {o, o + 1, o + n, o + 1, o + n + 1, o + n})
                            t[m++] = (uint16_t)e;
                    }
                }
            }
            gfx::surface(p, (nx + 1) * (ny + 1), t, m);
        }
        /* and all of the water has some of it */
        gfx::fill_vgradient({0, 0, gfx::W, 820}, alpha(0xff2ad890u, (0.10f + 0.04f * drift(now * 0.2, 22350)) * a), 0x002ad890u);
        gfx::pop_light();
    }

    bool m_world = false, m_done = false, m_filled = false;
    uint32_t m_seed = 1;
    Is m_is = Rest;
    std::vector<Is> m_bag;
    double m_since = 0;
    float m_lasts = 10, m_much = 0, m_dim = 0, m_zoom = 1, m_dt = 0;
    Point m_at, m_seen{gfx::W / 2, gfx::H / 2};
    /* one of them */
    uint32_t m_who = 0;
    double m_chosen = 0, m_other_at = 0;
    /* the small ones */
    Smack m_smack;
    double m_shape_at = 0;
    int m_shapes = 0, m_minute = -1;
    bool m_says_time = false;
    Smack::What m_last = Smack::Loose;
    /* the lights, and the race */
    std::vector<Light> m_lights;
    double m_far_at = 0;
    float m_hoop[kHoops] = {}, m_hoops = 0;
    double m_go = 0, m_started = 0, m_won_at = 0;
    int m_left = 0;
    uint32_t m_won = 0;
    gfx::Drawing m_d, m_l;
};

} // namespace

int evening_only = -1;
uint32_t listens_to = 0;
std::unique_ptr<Scene> make_evening() { return std::make_unique<EveningScene>(); }

} // namespace adrift
} // namespace ui
