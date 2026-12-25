/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_FRIENDS_V1: friends_screen.h has what this is.
 */
#include "ui/friends_screen.h"
#include "app/i18n.h"
#include "nuvio_input.h"
#include "ui/brood.h"
#include "platform/ime.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace ui {

using gfx::Point;
using jelly::clamp01;

namespace {

constexpr gfx::Rect kWindow{kPad, 190, 1060, 636};
constexpr float kListX = 1236, kListW = 588, kListY = 190;
constexpr int kCols = 5;

int64_t the_time() { return (int64_t)std::time(nullptr); }

std::string with(const char *format, const std::string &name)
{
    char b[160];
    std::snprintf(b, sizeof b, format, name.c_str());
    return b;
}

/* The two things about it that stand out most. */
std::string character(const friends::Friend &f)
{
    struct Is {
        float much;
        const char *what;
    } is[4] = {{f.bold() - 0.5f, f.bold() > 0.5f ? T("modig") : T("sjenert")}, {f.lazy() - 0.5f, f.lazy() > 0.5f ? T("lat") : T("livlig")},
               {f.social() - 0.5f, f.social() > 0.5f ? T("sosial") : T("en einstøing")}, {f.nosy() - 0.5f, f.nosy() > 0.5f ? T("nysgjerrig") : T("rolig")}};
    std::sort(is, is + 4, [](const Is &a, const Is &b) { return std::fabs(a.much) > std::fabs(b.much); });
    std::string s = std::string(is[0].what) + T(" og ") + is[1].what;
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = (char)(s[0] - 'a' + 'A');
    return s;
}

const char *trust(float tame) { return tame < 0.12f ? T("Holder litt avstand") : tame < 0.35f ? T("Begynner å kjenne deg") : tame < 0.7f ? T("Stoler på deg") : T("En ordentlig venn"); }

std::string age(const friends::Friend &f)
{
    const int days = f.days(the_time());
    char b[96];
    if (days < 1)
        return T("Født i dag");
    if (days == 1)
        return T("Ett døgn gammel");
    std::snprintf(b, sizeof b, T("%d døgn gammel"), days);
    return b;
}

std::string date_of(int64_t when)
{
    const time_t t = (time_t)when;
    struct tm at{};
    localtime_r(&t, &at);
    char b[32];
    std::snprintf(b, sizeof b, "%02d.%02d.%04d", at.tm_mday, at.tm_mon + 1, at.tm_year + 1900);
    return b;
}

/* One that has not been met: the shape of it, and no more. */
Coat shadow_coat()
{
    Coat c;
    c.top = c.rim = c.inner = c.thread = c.tip = c.arm = 0xff07080cu;
    c.line = 0xff3a3e4cu, c.light = 0xff000000u;
    c.thin = c.thick = 0.96f, c.wire = 0, c.glow = 0;
    return c;
}

} // namespace

std::string what_it_does(const Brood &all, const Brood::One &o)
{
    using One = Brood::One;
    const auto other = [&]() -> std::string {
        if (o.other < 0 || o.other >= (int)all.all().size())
            return "";
        const Brood::One &p = all.all()[(size_t)o.other];
        const friends::Friend *f = friends::by(p.who);
        return f ? f->name : T(kind_of(p.kind).name);
    };
    if (o.asleep > 0.5f)
        return T("Sover");
    switch (o.act) {
    case One::Drift: return T("Lar seg synke med trådene ute");
    case One::Look: return T("Ser på noe");
    case One::Sit: return T("Hviler");
    case One::Nap: return T("Legger seg til å sove");
    case One::Follow: return with(T("Følger etter %s"), other());
    case One::Catch: return with(T("Leker sisten med %s"), other());
    case One::Loop: return T("Slår kollbøtte");
    case One::Flee: return T("Skvatt av noe");
    case One::Hello: return with(T("Hilser på %s"), other());
    case One::Glass: return T("Er ved glasset og ser på deg");
    case One::Peek: return T("Kikker fram bak noe");
    case One::Bask: return T("Koser seg i lyset");
    case One::Eat: return T("Spiser");
    case One::Hide: return T("Gjemmer seg");
    case One::Finger: return T("Kommer til fingeren din");
    case One::Play: return T("Spiller på konsollen");
    case One::Procession: return T("Følger etter den store");
    case One::Together: return T("Er med de andre");
    default: return T("Er ute på tur");
    }
}

FriendsScreen::FriendsScreen()
{
    m_kinds.resize(Kind::Kinds);
    for (int i = 0; i < Kind::Kinds; i++) {
        m_kinds[(size_t)i].kind = i;
        m_kinds[(size_t)i].put({0, 0}, 0.5f, 40 + (uint32_t)i * 7);
    }
}

FriendsScreen::~FriendsScreen() { ime::cancel(); }

Action FriendsScreen::input(uint32_t p)
{
    Action a;
    const int n = (int)friends::all().size();
    if (p & NUVIO_BTN_CIRCLE) {
        a.kind = Action::Back;
        return a;
    }
    if (p & (NUVIO_BTN_L1 | NUVIO_BTN_R1)) {
        m_book = p & NUVIO_BTN_R1;
        m_goes = 0;
        return a;
    }
    if (m_book) {
        if (p & NUVIO_BTN_RIGHT)
            m_cell = std::min((int)Kind::Kinds - 1, m_cell + 1);
        else if (p & NUVIO_BTN_LEFT)
            m_cell = std::max(0, m_cell - 1);
        else if (p & NUVIO_BTN_DOWN)
            m_cell = std::min((int)Kind::Kinds - 1, m_cell + kCols);
        else if ((p & NUVIO_BTN_UP) && m_cell >= kCols)
            m_cell -= kCols;
        else if ((p & NUVIO_BTN_CROSS) && friends::page(m_cell).times && theme::has_world()) {      /* those he has met he can ask to come again */
            if (kind_of(m_cell).rarity < Kind::Legendary && kind_of(m_cell).rarity > Kind::Common) {
                friends::call(m_cell);
                m_said = T("Den er på vei"), m_said_at = m_now;
            }
        }
        return a;
    }
    if (p & NUVIO_BTN_DOWN)
        m_row = std::min(n - 1, m_row + 1), m_goes = 0;
    else if (p & NUVIO_BTN_UP)
        m_row = std::max(0, m_row - 1), m_goes = 0;
    m_row = std::max(0, std::min(n - 1, m_row));
    if (n <= 0)
        return a;
    const friends::Friend &f = friends::all()[(size_t)m_row];
    if (p & NUVIO_BTN_CROSS) {
        const uint32_t id = f.id;
        ime::request(ime::Kind::Text, T("Hva skal den hete?"), f.name, [id](const std::string &t) { friends::rename(id, t); });
    } else if (p & NUVIO_BTN_SQUARE) {
        if (!m_goes || m_now - m_asked > 5) {
            m_goes = 1, m_asked = m_now;
        } else {
            m_said = with(T("%s svømte ut i det store havet"), f.name), m_said_at = m_now;
            if (!friends::let_go(f.id))
                m_said = T("Noen må bli igjen her");
            m_goes = 0;
            m_row = std::max(0, std::min((int)friends::all().size() - 1, m_row));
        }
    }
    return a;
}

void FriendsScreen::draw(double now, float dt)
{
    m_now = now;
    m_turn.to(m_book ? 1.f : 0.f);
    m_turn.step(dt, 12.f);
    gfx::fill(gfx::canvas(), kBg);
    gfx::fill_vgradient({0, 0, gfx::W, 500}, 0x33302048u, 0x00000000u);
    theme::page(0.8f);
    gfx::vr_world();
    const float x = kPad + gfx::text(kPad, 128, T("Vennene"), {gfx::Bold, 60}, m_book ? kText3 : kText) + 46;
    gfx::text(x, 128, T("Boken"), {gfx::Bold, 60}, m_book ? kText : kText3);
    {
        char b[96];
        if (m_book)
            std::snprintf(b, sizeof b, T("%d av %d funnet"), friends::met_kinds(), (int)Kind::Kinds);
        else
            std::snprintf(b, sizeof b, T("%d bor her"), (int)friends::all().size());
        gfx::text(gfx::W - kPad, 122, b, {gfx::Medium, 28}, kText2, 2);
    }
    const float t = m_turn.value;
    if (t < 0.99f)
        draw_friends(now, dt, 1 - t);
    if (t > 0.01f)
        draw_book(now, dt, t);
    std::vector<PadHint> hints;
    if (m_book) {
        const Kind &k = kind_of(m_cell);
        if (friends::page(m_cell).times && k.rarity > Kind::Common && k.rarity < Kind::Legendary && theme::has_world())
            hints.push_back({PadButton::Cross, T("Rop på den")});
        hints.push_back({PadButton::L1, T("Vennene")});
    } else {
        hints.push_back({PadButton::Cross, T("Gi den et navn")});
        hints.push_back({PadButton::Square, m_goes && now - m_asked < 5 ? T("Trykk igjen for å slippe den ut") : T("Slipp den ut i havet")});
        hints.push_back({PadButton::R1, T("Boken")});
    }
    hints.push_back({PadButton::Circle, T("Tilbake")});
    const float wide = draw_pad_hints(kPad, 1010, hints, 0, 28);
    if (now - m_said_at < 4)
        gfx::text(kPad + wide + 50, 1019, m_said, {gfx::SemiBold, 24}, alpha(kText, clamp01(4 - (float)(now - m_said_at))));
}

/* --- those who live here ----------------------------------------------------------------------------- */

void FriendsScreen::draw_friends(double now, float dt, float a)
{
    const std::vector<friends::Friend> &all = friends::all();
    if (all.empty())
        return;
    m_row = std::max(0, std::min((int)all.size() - 1, m_row));
    const friends::Friend &f = all[(size_t)m_row];
    const Brood *b = theme::brood();
    const Brood::One *o = b ? b->find(f.id) : nullptr;
    gfx::push_opacity(a);

    /* The window: it goes along with that one. */
    gfx::push_plain();
    gfx::fill(kWindow, 0xff04060au, 4);
    gfx::pop_plain();
    if (o) {
        const Point to = o->on(0, 0.05f);
        const float want = std::max(1.5f, std::min(6.5f, 215 / std::max(20.f, o->s()))), k = 1 - std::exp(-3.2f * dt), far = std::hypot(to.x - m_eye.x, to.y - m_eye.y);
        if (!m_looked)
            m_eye = to, m_zoom = want, m_looked = true;
        m_eye = {m_eye.x + (to.x - m_eye.x) * k, m_eye.y + (to.y - m_eye.y) * k};
        const float out = 1 + std::min(1.4f, far / 500);        /* (a long way to another: it stands back on the way) */
        m_zoom += (want / out - m_zoom) * (1 - std::exp(-2.6f * dt));
        theme::closer(kWindow, m_eye, m_zoom, a);
    } else {                            /* nobody is out in this theme: a picture of it, then */
        m_looked = false;
        if (m_portrait_of != f.id) {
            m_portrait_of = f.id;
            m_portrait = Medusa();
            m_portrait.kind = f.kind, m_portrait.size = 250;
            m_portrait.put({kWindow.x + kWindow.w / 2, kWindow.y + 0.42f * kWindow.h}, 0.5f, f.id);
        }
        const Point home{kWindow.x + kWindow.w / 2, kWindow.y + 0.42f * kWindow.h};
        m_portrait.swim({home.x + 130 * jelly::drift(now * 0.13, 21), home.y + 50 * jelly::drift(now * 0.17, 22)}, 0.5f, 0.5f, 1, false, {0, 0}, now, dt);
        m_d.clear(), m_light.clear();
        m_portrait.draw(m_d, m_light, own_coat(f.kind, f.id), 1, now);
        gfx::push_scissor(kWindow);
        gfx::push_plain();
        gfx::glow(home, 620, 420, 0x30406080u);
        m_d.draw();
        gfx::push_light();
        m_light.draw();
        gfx::pop_light();
        gfx::pop_plain();
        gfx::pop_scissor();
    }
    {
        const Point q[4] = {{kWindow.x, kWindow.y}, {kWindow.x + kWindow.w, kWindow.y}, {kWindow.x + kWindow.w, kWindow.y + kWindow.h}, {kWindow.x, kWindow.y + kWindow.h}};
        gfx::stroke(q, 4, 1.6f, 0x4dffffffu, 0x4dffffffu, true);
    }
    /* what it is doing, in the window's corner */
    const std::string now_ = o ? what_it_does(*b, *o) : T("Velg et tema med liv i, så kommer den fram");
    const gfx::TextStyle st{gfx::SemiBold, 24, kWindow.w - 80};
    gfx::fill({kWindow.x + 18, kWindow.y + kWindow.h - 62, gfx::text_width(now_, st) + 36, 44}, 0xb8000000u, 22);
    gfx::text(kWindow.x + 36, kWindow.y + kWindow.h - 32, now_, st, 0xfff2f2f4u);

    /* and what there is to say about it */
    const Kind &k = kind_of(f.kind);
    const float y = kWindow.y + kWindow.h + 48;
    float x = kPad + gfx::text(kPad, y, f.name, {gfx::Bold, 38}, kText) + 24;
    x += gfx::text(x, y, T(k.name), {gfx::SemiBold, 25}, kText2) + 22;
    gfx::text(x, y, friends::rarity_name(k.rarity), {gfx::SemiBold, 22}, friends::rarity_colour(k.rarity));
    std::string line = age(f) + "   \xC2\xB7   " + character(f) + "   \xC2\xB7   " + trust(f.tame);
    gfx::text(kPad, y + 40, line, {gfx::Medium, 25, 1060}, kText2);
    line.clear();
    if (const friends::Friend *best = friends::by(f.best_friend()))
        line = with(T("Liker %s best"), best->name);
    char n[96];
    if (f.best > 0) {
        std::snprintf(n, sizeof n, T("Rekord på konsollen: %d"), f.best);
        line += (line.empty() ? "" : "   \xC2\xB7   ") + std::string(n);
    }
    if (f.lives > 1) {
        std::snprintf(n, sizeof n, T("Liv nummer %d"), f.lives);
        line += (line.empty() ? "" : "   \xC2\xB7   ") + std::string(n);
    }
    gfx::text(kPad, y + 76, line, {gfx::Medium, 25, 1060}, kText2);

    /* The list. */
    const float high = std::min(66.f, 740.f / (float)friends::kMost);
    bool moving = false;
    glass_panel({kListX - 8, kListY - 8, kListW + 16, high * (float)all.size() + 16}, 24, 1, false);
    m_drop.to({kListX, kListY + high * (float)m_row, kListW, high}, m_row, 0, 0);
    m_drop.draw(dt, 1, &moving, 16);
    for (size_t i = 0; i < all.size(); i++) {
        const friends::Friend &p = all[i];
        const bool focus = (int)i == m_row;
        const float cy = kListY + high * (float)i + high / 2 + 8;
        const Brood::One *q = b ? b->find(p.id) : nullptr;
        gfx::text(kListX + 24, cy, p.name, {focus ? gfx::Bold : gfx::SemiBold, 24, 200}, kText);
        gfx::text(kListX + kListW - 24, cy, q ? what_it_does(*b, *q) : T(kind_of(p.kind).name), {gfx::Medium, 21, kListW - 260}, focus ? kText : kText2, 2);
    }
    gfx::pop_opacity();
}

/* --- the book ------------------------------------------------------------------------------------------- */

void FriendsScreen::draw_book(double now, float dt, float a)
{
    /* The grid, that goes up and down; and beside it the one he is on, as large as it can be. */
    constexpr float x0 = kPad, y0 = 178, w = 222, h = 198, shown = 4;
    constexpr gfx::Rect side{x0 + kCols * w + 26, y0, gfx::W - kPad - (x0 + kCols * w + 26), 4 * h - 16};
    const int rows = ((int)Kind::Kinds + kCols - 1) / kCols, row = m_cell / kCols;
    m_scroll.to(std::max(0.f, std::min((float)rows - shown, (float)row - 1.5f)));
    m_scroll.step(dt, 11);
    gfx::push_opacity(a);
    m_d.clear(), m_light.clear();
    gfx::push_plain();
    gfx::push_scissor({x0 - 14, y0 - 6, kCols * w + 10, shown * h + 4});
    const auto cell = [&](int i) { return gfx::Rect{x0 + w * (float)(i % kCols), y0 + h * ((float)(i / kCols) - m_scroll.value), w - 18, h - 16}; };
    const auto in_sight = [&](const gfx::Rect &r) { return r.y + r.h > y0 - 6 && r.y < y0 + shown * h; };
    for (int i = 0; i < Kind::Kinds; i++) {
        const gfx::Rect r = cell(i);
        if (!in_sight(r))
            continue;
        const bool focus = i == m_cell, met = friends::page(i).times > 0;
        const Kind &k = kind_of(i);
        const uint32_t light = friends::rarity_colour(k.rarity);
        gfx::fill(r, focus ? 0xe01c1e2au : 0xcc0c0e14u, 18);
        if (met)
            gfx::glow({r.x + r.w / 2, r.y + 74}, 0.55f * r.w, 84, alpha(light, focus ? 0.36f : 0.18f));
        gfx::rim(r, 18, focus ? 1.f : 0.32f);
        /* it swims there, in place */
        Medusa &m = m_kinds[(size_t)i];
        m.size = i == Kind::Thimble || i == Kind::Immortal ? 40.f : i == Kind::Sky || i == Kind::Aurora ? 82.f : i == Kind::Chain ? 24.f : k.large > 100 ? 66.f : k.thread > 2.2f || k.arm > 2.2f ? 50.f : 58.f;
        m.lies = i == Kind::Upside;
        const Point home{r.x + r.w / 2, r.y + (i == Kind::Upside ? 88.f : 62.f) + 5 * jelly::drift(now * 0.3, 500 + (uint32_t)i)};
        if (std::hypot(m.at.x - home.x, m.at.y - home.y) > 70)
            m.put(home, 0.5f, m.own);
        m.flash = std::max(m.flash, focus && met ? 0.12f : 0.f);
        m.swim(home, 0.5f, 1.1f, 1, false, {0, 0}, now, dt);
        if (met)
            m.draw(m_d, m_light, own_coat(i, m.own), 1, now);
        else
            m.draw_shadow(m_d, shadow_coat(), 0.95f);
    }
    m_d.draw();
    gfx::push_light();
    m_light.draw();
    gfx::pop_light();
    for (int i = 0; i < Kind::Kinds; i++) {     /* and its name, over what hangs from it */
        const gfx::Rect r = cell(i);
        if (!in_sight(r))
            continue;
        const bool focus = i == m_cell, met = friends::page(i).times > 0;
        const Kind &k = kind_of(i);
        gfx::fill_vgradient({r.x + 2, r.y + r.h - 62, r.w - 4, 44}, 0x000c0e14u, 0xc80c0e14u);
        gfx::fill({r.x + 2, r.y + r.h - 18, r.w - 4, 12}, 0xc80c0e14u);
        gfx::fill({r.x + 18, r.y + r.h - 6, r.w - 36, 3}, alpha(friends::rarity_colour(k.rarity), met ? 0.95f : 0.35f), 1.5f);
        gfx::text(r.x + r.w / 2, r.y + r.h - 19, met ? T(k.name) : "?", {focus ? gfx::Bold : gfx::SemiBold, 20, r.w - 16}, met ? kText : kText3, 1);
    }
    gfx::pop_scissor();
    if (rows > shown) {                 /* how far down he is */
        const float all = 4 * h - 16, bar = all * shown / (float)rows, x = x0 + kCols * w - 2;
        gfx::fill({x, y0, 4, all}, 0x30ffffffu, 2);
        gfx::fill({x, y0 + (all - bar) * m_scroll.value / ((float)rows - shown), 4, bar}, 0xb0ffffffu, 2);
    }

    /* What is known of it. */
    const Kind &k = kind_of(m_cell);
    const friends::Page &p = friends::page(m_cell);
    const uint32_t light = friends::rarity_colour(k.rarity);
    const float mid = side.x + side.w / 2;
    gfx::fill(side, 0xdc0c0e14u, 26);
    gfx::rim(side, 26, 0.5f);
    gfx::push_scissor({side.x + 2, side.y + 2, side.w - 4, side.h - 4});
    if (p.times)
        gfx::glow({mid, side.y + 230}, 330, 300, alpha(light, 0.26f));
    m_d.clear(), m_light.clear();
    if (m_large_of != m_cell || m_large.kind != m_cell) {
        m_large = Medusa();
        m_large.kind = m_cell;
        m_large_of = m_cell;
        m_large.put({mid, side.y + 220}, 0.5f, 40 + (uint32_t)m_cell * 7);
    }
    m_large.size = m_cell == Kind::Sky || m_cell == Kind::Aurora ? 330.f : m_cell == Kind::Chain ? 74.f : m_cell == Kind::Immortal || m_cell == Kind::Thimble ? 140.f : k.thread > 2.2f || k.arm > 2.2f ? 170.f : 205.f;
    m_large.lies = m_cell == Kind::Upside;
    m_large.swim({mid + 46 * jelly::drift(now * 0.21, 700), side.y + (m_cell == Kind::Upside ? 300.f : 205.f) + 26 * jelly::drift(now * 0.27, 701)}, 0.5f, 0.6f, 1, false, {0, 0}, now, dt);
    if (p.times)
        m_large.draw(m_d, m_light, own_coat(m_cell, m_large.own), 1, now);
    else
        m_large.draw_shadow(m_d, shadow_coat(), 0.95f);
    m_d.draw();
    gfx::push_light();
    m_light.draw();
    gfx::pop_light();
    gfx::pop_scissor();
    gfx::fill_vgradient({side.x + 2, side.y + side.h - 330, side.w - 4, 130}, 0x000c0e14u, 0xf00c0e14u);
    gfx::fill({side.x + 2, side.y + side.h - 200, side.w - 4, 176}, 0xf00c0e14u);
    gfx::fill({side.x + 2, side.y + side.h - 40, side.w - 4, 38}, 0xf00c0e14u, 24);
    float y = side.y + side.h - 214;
    gfx::text(side.x + 34, y, p.times ? T(k.name) : T("Ikke møtt ennå"), {gfx::Bold, 38, side.w - 68}, kText);
    gfx::text(side.x + 34, y += 38, friends::rarity_name(k.rarity), {gfx::SemiBold, 25}, light);
    const char *const season[4] = {"", T("Den kommer bare i desember."), T("Den kommer bare sent i oktober."), T("Den kommer bare når det er fyrverkeri.")};
    gfx::TextStyle words{gfx::Medium, 25, side.w - 68};
    words.max_lines = 3, words.line_h = 33;
    gfx::text(side.x + 34, y += 44, p.times ? T(k.words) : k.season ? season[k.season] : k.rarity >= Kind::Legendary ? T("Nesten ingen har sett den.") : T("Den kommer forbi av seg selv, en gang."), words, kText2);
    if (p.times && k.rarity != Kind::Common) {
        char b[128];
        std::snprintf(b, sizeof b, p.times == 1 ? T("Sett %d gang, første gang %s") : T("Sett %d ganger, første gang %s"), p.times, date_of(p.first).c_str());
        gfx::text(side.x + 34, side.y + side.h - 28, b, {gfx::Medium, 21, side.w - 68}, kText3);
    }
    gfx::pop_plain();
    gfx::pop_opacity();
}

} // namespace ui
