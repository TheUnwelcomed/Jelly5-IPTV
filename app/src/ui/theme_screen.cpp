/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: theme_screen.h has what this is.
 */
#include "ui/theme_screen.h"
#include "app/i18n.h"
#include "app/settings.h"
#include "nuvio_input.h"
#include "ui/friends.h"
#include "ui/sound.h"
#include "platform/ime.h"
#include "ui/world.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace ui {

using gfx::Point;

namespace {

constexpr float kWindowW = 392, kWindowH = 220.5f, kGapX = 26, kTop = 196, kPitch = 304;
constexpr float kRowsX = 1392, kRowsW = 448, kRowsY = 200, kRowsH = 756;
constexpr double kPi = 3.14159265358979;

std::string clock_of(int minute)
{
    char b[8];
    std::snprintf(b, sizeof b, "%02d:%02d", minute / 60 % 24, minute % 60);
    return b;
}

const char *label_of(int row)
{
    switch (row) {
    case ThemeScreen::When: return T("Skifter");
    case ThemeScreen::From: return T("Natten begynner");
    case ThemeScreen::To: return T("Dagen begynner");
    case ThemeScreen::NeonLight: return T("Neonlys");
    case ThemeScreen::SignText: return T("Skiltet");
    case ThemeScreen::Life: return T("Maneter");
    case ThemeScreen::Mood: return T("Humør");
    case ThemeScreen::Friends: return T("Vennene");
    case ThemeScreen::Cartridge: return T("Gullkassetten");
    case ThemeScreen::Music: return T("Musikken deres");
    case ThemeScreen::Sounds: return T("Lyder");
    case ThemeScreen::Blocks: return T("Størrelse på plakatene");
    case ThemeScreen::Dim: return T("Bilder om natten");
    case ThemeScreen::Tube: return T("Gammelt fjernsyn");
    case ThemeScreen::Seasons: return T("Høytider");
    case ThemeScreen::LightBar: return T("Kontrollerens lys");
    case ThemeScreen::Alone: return T("Når ingen er der");
    default: return "";
    }
}

/* A sun, or a moon: whose theme that window is. */
void badge(Point at, bool sun, float a)
{
    gfx::push_plain();
    gfx::fill({at.x - 19, at.y - 19, 38, 38}, alpha(0xff0a0a10u, 0.72f * a), 19);
    if (sun) {
        const uint32_t c = alpha(0xffffc94au, a);
        gfx::fill({at.x - 6.5f, at.y - 6.5f, 13, 13}, c, 6.5f);
        for (int i = 0; i < 8; i++) {
            const float w = (float)(kPi * i / 4), x = std::cos(w), y = std::sin(w);
            const Point p[2] = {{at.x + 9.5f * x, at.y + 9.5f * y}, {at.x + 13.5f * x, at.y + 13.5f * y}};
            gfx::stroke(p, 2, 2.4f, c, c);
        }
    } else {
        gfx::fill({at.x - 10, at.y - 10, 20, 20}, alpha(0xffd5dcffu, a), 10);
        gfx::fill({at.x - 4, at.y - 13, 19, 19}, alpha(0xff0c0c14u, a), 9.5f);
    }
    gfx::pop_plain();
}

template <typename V> V turned_by(V v, int dir, int many) { return (V)(((int)v + dir + many) % many); }

} // namespace

theme::Choice theme_choice()
{
    const settings::Local l = settings::get().local;
    theme::Choice c;
    c.day = l.theme_day, c.night = l.theme_night, c.when = l.theme_when;
    c.from = l.theme_from, c.to = l.theme_to;
    c.neon = l.theme_neon, c.life = l.theme_life, c.mood = l.theme_mood, c.blocks = l.theme_blocks;
    c.dim = l.theme_dim, c.tube = l.theme_tube, c.season = l.theme_season, c.light_bar = l.theme_light_bar;
    c.sign = l.theme_sign;
    c.best = l.arcade_best;
    return c;
}

ThemeScreen::ThemeScreen() : m_choice(theme_choice()), m_minutes(settings::get().local.idle_minutes) { m_window = theme::kind(); }

ThemeScreen::~ThemeScreen()
{
    ime::cancel();
    theme::try_on(-1);
}

void ThemeScreen::activate()
{
    m_focused = true;
    m_drop.hide();
}

void ThemeScreen::keep()
{
    theme::choose(m_choice);
    settings::Local l = settings::get().local;
    l.theme_day = m_choice.day, l.theme_night = m_choice.night, l.theme_when = m_choice.when;
    l.theme_from = m_choice.from, l.theme_to = m_choice.to;
    l.theme_neon = m_choice.neon, l.theme_life = m_choice.life, l.theme_mood = m_choice.mood, l.theme_blocks = m_choice.blocks;
    l.theme_dim = m_choice.dim, l.theme_tube = m_choice.tube, l.theme_season = m_choice.season, l.theme_light_bar = m_choice.light_bar;
    l.theme_sign = m_choice.sign;
    l.idle_minutes = m_minutes;
    settings::set_local(l);
}

std::string ThemeScreen::value(Row r) const
{
    const theme::Choice &c = m_choice;
    const auto on = [](bool v) { return std::string(v ? T("På") : T("Av")); };
    const auto loud = [](int v) { return std::string(v <= 0 ? T("Av") : v == 1 ? T("Lavt") : v == 2 ? T("Middels") : T("Høyt")); };
    switch (r) {
    case When: return c.when == theme::AlwaysDay ? T("Alltid dag") : c.when == theme::AlwaysNight ? T("Alltid natt") : T("Etter klokken");
    case From: return clock_of(c.from);
    case To: return clock_of(c.to);
    case NeonLight: {
        static const char *const names[] = {"Rødt", "Ravgult", "Grønt", "Turkis", "Fiolett", "Rosa", "Fra plakaten"};
        return T(names[std::max(0, std::min((int)theme::Neons - 1, c.neon))]);
    }
    case SignText: return c.sign.empty() ? "JELLY5" : Sign::readable(c.sign);
    case Life: return c.life <= 0 ? T("Bare de to") : c.life == 1 ? T("Noen flere") : T("En hel flokk");
    case Mood: return c.mood <= 0 ? T("Søvnige") : c.mood == 1 ? T("Nysgjerrige") : T("Lekne");
    case Friends: return std::to_string(friends::all().size());
    case Cartridge: return friends::cartridge_in() ? T("I konsollen") : T("Tatt ut");
    case Music: return loud(settings::get().local.menu_music);
    case Sounds: return loud(settings::get().local.menu_sounds);
    case Blocks: return c.blocks <= 0 ? T("Stor") : c.blocks == 1 ? T("Middels") : T("Liten");
    case Dim: return c.dim ? T("Dempet") : T("Som de er");
    case Tube: return on(c.tube);
    case Seasons: return c.season == theme::December ? T("Desember") : c.season == theme::Pumpkins ? T("Gresskar") : c.season == theme::FireworksOn ? T("Fyrverkeri") : c.season == theme::NoSeason ? T("Vanlig hele året") : T("Etter datoen");
    case LightBar: return on(c.light_bar);
    case Alone: {
        char b[48];
        std::snprintf(b, sizeof b, T("etter %d min"), m_minutes);
        return m_minutes > 0 ? b : T("Av");
    }
    default: return "";
    }
}

void ThemeScreen::change(Row r, int dir)
{
    theme::Choice &c = m_choice;
    switch (r) {
    case When: c.when = turned_by(c.when, dir, 3); break;
    case From: c.from = turned_by(c.from / 30, dir, 48) * 30; break;
    case To: c.to = turned_by(c.to / 30, dir, 48) * 30; break;
    case NeonLight: c.neon = turned_by(c.neon, dir, theme::Neons); break;
    case SignText:
        ime::request(ime::Kind::Text, T("Hva skiltet skal si"), c.sign, [this](const std::string &t) {
            m_choice.sign = Sign::readable(t) == "JELLY5" ? std::string() : Sign::readable(t);
            keep();
        });
        return;
    case Life: c.life = turned_by(c.life, dir, 3); break;
    case Mood: c.mood = turned_by(c.mood, dir, 3); break;
    case Cartridge: friends::put_cartridge(!friends::cartridge_in()); return;
    case Music:
    case Sounds: {
        settings::Local l = settings::get().local;
        int &v = r == Music ? l.menu_music : l.menu_sounds;
        v = turned_by(v, dir, 4);
        settings::set_local(l);
        sound::levels(l.menu_music, l.menu_sounds);
        return;
    }
    case Blocks: c.blocks = turned_by(c.blocks, dir, 3); break;
    case Dim: c.dim = !c.dim; break;
    case Tube: c.tube = !c.tube; break;
    case Seasons: {                     /* the date's, none, and then each of them */
        static const int kOrder[] = {theme::ByDate, theme::NoSeason, theme::December, theme::FireworksOn, theme::Pumpkins};
        int at = 0;
        for (int i = 0; i < 5; i++)
            at = kOrder[i] == c.season ? i : at;
        c.season = kOrder[turned_by(at, dir, 5)];
        break;
    }
    case LightBar: c.light_bar = !c.light_bar; break;
    case Alone: {
        static const int kChoices[] = {0, 2, 5, 10, 20, 30};
        int at = 2;
        for (int i = 0; i < 6; i++)
            at = kChoices[i] == m_minutes ? i : at;
        m_minutes = kChoices[turned_by(at, dir, 6)];
        break;
    }
    default: return;
    }
    keep();
}

std::vector<ThemeScreen::Row> ThemeScreen::rows()
{
    std::vector<Row> out;
    for (int i = 0; i < Rows; i++)
        if (i != Cartridge || friends::has_cartridge())       /* (nobody is told of it before he has it) */
            out.push_back((Row)i);
    return out;
}

ThemeScreen::Row ThemeScreen::row() const
{
    const std::vector<Row> list = rows();
    return list[(size_t)std::max(0, std::min((int)list.size() - 1, m_row))];
}

gfx::Rect ThemeScreen::window_at(int i) const { return {kPad + (kWindowW + kGapX) * (float)(i % 3), kTop + kPitch * (float)(i / 3), kWindowW, kWindowH}; }

Action ThemeScreen::input(uint32_t p)
{
    Action a;
    if (m_ask >= 0) {
        if (p & NUVIO_BTN_DOWN)
            m_ask = std::min(2, m_ask + 1);
        else if (p & NUVIO_BTN_UP)
            m_ask = std::max(0, m_ask - 1);
        else if (p & NUVIO_BTN_CIRCLE)
            m_ask = -1;
        else if (p & NUVIO_BTN_CROSS) {
            if (m_ask != 1)
                m_choice.day = m_window;
            if (m_ask != 0)
                m_choice.night = m_window;
            /* what was just chosen is to be seen: not the one, always, when it was the other */
            if ((m_ask == 0 && m_choice.when == theme::AlwaysNight) || (m_ask == 1 && m_choice.when == theme::AlwaysDay))
                m_choice.when = theme::ByClock;
            m_ask = -1;
            keep();
        }
        return a;
    }
    if (m_rows) {
        if (p & NUVIO_BTN_DOWN)
            m_row = std::min((int)rows().size() - 1, m_row + 1);
        else if (p & NUVIO_BTN_UP)
            m_row = std::max(0, m_row - 1);
        else if (p & (NUVIO_BTN_LEFT | NUVIO_BTN_RIGHT)) {
            if (row() != SignText && row() != Friends)
                change(row(), p & NUVIO_BTN_RIGHT ? 1 : -1);
        } else if ((p & NUVIO_BTN_CROSS) && row() == Alone)
            theme::leave_alone();           /* what that looks like, now */
        else if ((p & NUVIO_BTN_CROSS) && row() == Friends) {
            a.kind = Action::Open;
            a.item.type = "Friends";
        } else if (p & NUVIO_BTN_CROSS)
            change(row(), 1);
        else if (p & (NUVIO_BTN_CIRCLE | NUVIO_BTN_L1))
            m_rows = false;
        return a;
    }
    const int col = m_window % 3, row = m_window / 3;
    if (p & NUVIO_BTN_RIGHT) {
        if (col < 2)
            m_window++;
        else
            m_rows = true, m_row = row ? std::max(m_row, 0) : m_row;
    } else if (p & NUVIO_BTN_LEFT) {
        if (col > 0)
            m_window--;
    } else if (p & NUVIO_BTN_DOWN) {
        if (row < 1)
            m_window += 3;
    } else if (p & NUVIO_BTN_UP) {
        if (row > 0)
            m_window -= 3;
    } else if (p & NUVIO_BTN_R1)
        m_rows = true;
    else if (p & NUVIO_BTN_CROSS)
        m_ask = m_night ? 1 : 0;            /* (what it is now is what he sees it as) */
    else if (p & NUVIO_BTN_CIRCLE)
        a.kind = Action::Back;
    return a;
}

void ThemeScreen::draw(double now, float dt)
{
    m_now = now;
    bool moving = false;
    {
        const time_t t = std::time(nullptr);
        struct tm at{};
        localtime_r(&t, &at);
        m_night = theme::is_night(at.tm_hour * 60 + at.tm_min, m_choice.from, m_choice.to);
    }
    /* What the app looks like meanwhile: the window he is on; at the night's settings, the night. */
    const std::vector<Row> list = rows();
    const Row at_row = row();
    const float row_h = kRowsH / (float)list.size();
    const bool nightly = m_rows && (at_row == NeonLight || at_row == Dim || at_row == SignText || at_row == Life || at_row == Mood || at_row == Seasons || at_row == Cartridge);
    theme::try_on(!m_rows ? m_window : nightly ? m_choice.night : -1);

    gfx::fill(gfx::canvas(), kBg);
    gfx::fill_vgradient({0, 0, gfx::W, 500}, 0x33302048u, 0x00000000u);
    theme::page(0.55f);
    gfx::vr_world();
    gfx::text(kPad, 128, T("Tema"), {gfx::Bold, 60}, kText);
    {
        const std::string day = theme::name_of(m_choice.day), night = theme::name_of(m_choice.night);
        std::string line = m_choice.when == theme::AlwaysDay || m_choice.day == m_choice.night ? day : m_choice.when == theme::AlwaysNight ? night
                         : day + "  " + clock_of(m_choice.to) + "    " + night + "  " + clock_of(m_choice.from);
        gfx::text(kPad + gfx::text_width(T("Tema"), {gfx::Bold, 60}) + 34, 128, line, {gfx::Medium, 26, 900}, kText2);
    }

    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < theme::Kinds; i++) {
            const bool focus = m_focused && !m_rows && i == m_window;
            if (focus != (pass == 1))
                continue;
            const float lift = m_lifts.step(std::to_string(i), focus, dt, &moving), k = 1 + 0.07f * lift;
            const gfx::Rect b = window_at(i), r{b.x - b.w * (k - 1) / 2, b.y - b.h * (k - 1) / 2, b.w * k, b.h * k};
            if (lift > 0.01f)
                gfx::shadow(r, 6, 34, 0.45f * lift, 12 * lift);
            theme::window(i, r, 6, focus, 1);
            gfx::push_plain();
            const uint32_t line = lift > 0.01f ? blend(0x40ffffffu, 0xf2ffffffu, lift) : 0x33ffffffu;
            const Point o[4] = {{r.x, r.y}, {r.x + r.w, r.y}, {r.x + r.w, r.y + r.h}, {r.x, r.y + r.h}};
            gfx::stroke(o, 4, 1.6f + 1.8f * lift, line, line, true);
            gfx::pop_plain();
            float bx = r.x + r.w - 28;
            if (i == m_choice.night)
                badge({bx, r.y + 28}, false, 1), bx -= 46;
            if (i == m_choice.day)
                badge({bx, r.y + 28}, true, 1);
            gfx::text(b.x, b.y + b.h + 44 + 7 * lift, theme::name_of(i), {focus ? gfx::Bold : gfx::SemiBold, 25, b.w}, focus ? kText : kText2);
        }
    theme::quiet({kPad - 10, kTop + 2 * kPitch - 16, 1240, 100});
    {   /* the name in this theme's lights, where the wordmark is on other pages */
        float rest = 1;
        const float w = theme::brand(-4000, 0, 60, 1, &rest);       /* (how wide it is) */
        if (rest < 1)
            theme::brand(kRowsX + kRowsW - w, 132, 60, 1, &rest);
    }
    if (!m_rows)
        gfx::text(kPad, kTop + 2 * kPitch + 24, theme::words_of(m_window), {gfx::Medium, 27, 1230}, kText);
    std::vector<PadHint> hints;
    if (!m_rows || at_row == Alone || at_row == Friends)
        hints.push_back({PadButton::Cross, !m_rows ? T("Velg") : at_row == Friends ? T("Møt dem") : T("Vis nå")});
    if (theme::has_world())
        hints.push_back({PadButton::R3, T("Bare se på dem")});
    hints.push_back({PadButton::Circle, m_rows ? T("Til vinduene") : T("Tilbake")});
    const float hy = kTop + 2 * kPitch + 62, told = draw_pad_hints(kPad, hy, hints, 0, 28);
    if (!m_rows)
        gfx::text(kPad + told + 28, hy + 8, "\xE2\x86\x92  " + std::string(T("flere valg")), {gfx::Medium, 22}, kText2);

    /* The rows. */
    glass_panel({kRowsX - 8, kRowsY - 8, kRowsW + 16, kRowsH + 16}, 24, 1, false);
    if (m_focused && m_rows)
        m_drop.to({kRowsX, kRowsY + row_h * (float)m_row, kRowsW, row_h}, m_row, 0, 0);
    else
        m_drop.hide();
    m_drop.draw(dt, 1, &moving, 16);
    for (size_t n = 0; n < list.size(); n++) {
        const Row i = list[n];
        const bool focus = m_rows && (int)n == m_row;
        const float cy = kRowsY + row_h * (float)n + row_h / 2 + 8;
        const float lw = gfx::text(kRowsX + 24, cy, label_of(i), {focus ? gfx::Bold : gfx::SemiBold, 23}, i == Cartridge ? 0xffffd36au : kText);
        const float arrows = focus && i != SignText && i != Friends ? 22 : 0, vx = kRowsX + kRowsW - 24 - arrows;
        const std::string v = value(i);
        const gfx::TextStyle st{gfx::Medium, 22, std::max(90.f, vx - (kRowsX + 24 + lw + 40))};
        const float vw = gfx::text_width(v, st);
        gfx::text(vx, cy, v, st, focus ? kText : kText2, 2);
        if (i == NeonLight) {       /* and the colour itself */
            const uint32_t c = theme::neon_colour(m_choice.neon);
            const Point at{vx - vw - 24 - (focus ? 16 : 0), cy - 8};
            gfx::push_plain();
            gfx::push_light();
            gfx::glow(at, 24, 24, alpha(c, 0.5f));
            gfx::pop_light();
            gfx::fill({at.x - 7, at.y - 7, 14, 14}, c, 7);
            gfx::pop_plain();
        }
        if (arrows > 0) {
            gfx::text(kRowsX + kRowsW - 22, cy, "\xE2\x80\xBA", {gfx::Bold, 28}, kText, 2);
            gfx::text(vx - vw - 10, cy, "\xE2\x80\xB9", {gfx::Bold, 28}, kText, 2);
        }
    }

    /* The question. */
    m_asking.to(m_ask >= 0 ? 1.f : 0.f);
    moving |= m_asking.step(dt, 16.f);
    const float a = m_asking.value;
    if (a > 0.01f) {
        const gfx::Rect b = window_at(m_window);
        const float w = 300, h = 60 * 3 + 16, x = b.x + b.w / 2 - w / 2, y = b.y + b.h / 2 - h / 2 + 10 * (1 - a);
        gfx::fill(gfx::canvas(), alpha(0xff000000u, 0.35f * a));
        glass_panel({x, y, w, h}, 20, a, true);
        if (m_ask >= 0)
            m_ask_drop.to({x + 8, y + 8 + 60 * (float)m_ask, w - 16, 60}, m_ask, 0, 0);
        m_ask_drop.draw(dt, a, &moving, 16);
        const char *const what[3] = {T("Om dagen"), T("Om natten"), T("Hele tiden")};
        for (int i = 0; i < 3; i++) {
            const float cy = y + 8 + 60 * (float)i + 38;
            gfx::text(x + 34, cy, what[i], {i == m_ask ? gfx::Bold : gfx::SemiBold, 24}, alpha(kText, a));
            if (i != 1)
                badge({x + w - (i == 2 ? 84 : 42), cy - 8}, true, a);
            if (i != 0)
                badge({x + w - 42, cy - 8}, false, a);
        }
    } else {
        m_ask_drop.hide();
    }
}

} // namespace ui
