/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: Settings left alone (ui/adrift.h). With nobody looking, the jellyfish has
 * switched its console on and plays: a beat of its bell is a press. The game is a real one
 * (ui/adrift_game.h), it loses now and then, and whoever comes by may play it with ✕. The best
 * score is kept, and whose it was.
 *
 * JELLY5_FRIENDS_V1: once in a while something golden goes by in it. For the jellyfish that is only
 * a glimpse; a viewer can have it, if he gets it and carries it far enough (ui/friends.h). Then it
 * comes out of the console itself.
 */
#include "app/i18n.h"
#include "app/settings.h"
#include "gfx/gfx_vector.h"
#include "nuvio_input.h"
#include "ui/adrift_game.h"
#include "ui/adrift_stage.h"
#include "ui/friends.h"
#include "ui/screen.h"
#include "ui/sign.h"
#include "ui/small_console.h"
#include "ui/sound.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace ui {
namespace adrift {

using namespace jelly;

namespace {

/* Square dots, collected: the renderer takes so many points at a time. */
class Dots {
public:
    Dots(gfx::Point from, float step, float opacity) : m_from(from), m_step(step), m_opacity(opacity) {}
    ~Dots() { flush(); }
    void box(float x, float y, float w, float h, uint32_t color, float a = 1)
    {
        const float x0 = std::max(0.f, x), y0 = std::max(0.f, y), x1 = std::min(DriftGame::kWide, x + w), y1 = std::min(DriftGame::kHigh, y + h);
        if (x1 <= x0 || y1 <= y0 || a <= 0)
            return;
        const uint32_t c = alpha(color, a * m_opacity);
        const float l = m_from.x + x0 * m_step, r = m_from.x + x1 * m_step, t = m_from.y + y0 * m_step, b = m_from.y + y1 * m_step;
        const uint16_t k = (uint16_t)m_p.size();
        m_p.insert(m_p.end(), {{l, t, c}, {r, t, c}, {r, b, c}, {l, b, c}});
        for (const int i : {0, 1, 2, 0, 2, 3})
            m_t.push_back((uint16_t)(k + i));
        if (m_p.size() >= 2000)
            flush();
    }
    void flush()
    {
        if (!m_p.empty())
            gfx::surface(m_p.data(), (int)m_p.size(), m_t.data(), (int)m_t.size());
        m_p.clear();
        m_t.clear();
    }

private:
    gfx::Point m_from;
    float m_step, m_opacity;
    std::vector<gfx::Tinted> m_p;
    std::vector<uint16_t> m_t;
};

float noise(uint32_t own, int k)
{
    uint32_t h = own ^ (uint32_t)k * 2654435761u;
    h ^= h >> 15, h *= 0x2c1b3c6du, h ^= h >> 12, h *= 0x297a2d39u, h ^= h >> 15;
    return (float)(h & 0xffff) / 65536.f;
}

class ArcadeScene : public Scene {
public:
    void begin(Stage &s) override
    {
        s.size = 4.5f;
        s.cards.clear();
        comes_up(s);
        m_best = settings::get().local.arcade_best;
        m_best_is_his = settings::get().local.arcade_best_viewer;
        m_side = s.chance() < 0.5f ? -1.f : 1.f;
        m_light.middle.x = -26 * m_side;
    }

    void live(Stage &s) override
    {
        const float dt = s.dt / 0.62f;
        m_for += dt;
        const Vec place{m_side * (150 + 4 * drift(s.t * 0.2, 1750)), 6 + 7 * drift(s.t * 0.17, 1751), 34};
        if (!m_there) {
            if (comes(s, place, 0.6)) {
                m_there = true, m_for = 0;
                s.jelly.box_to({-m_side * 18, -94, 26}, -0.35f * m_side);
                s.jelly.light_box(1);
            }
        } else {
            s.jelly.lead(place, 80);
            s.jelly.live({false, -186, 186, -40, 60}, s.t, s.dt);
            s.jelly.look_at(m_light.middle + Vec{0, 20, 0}, s.t + 0.3);
        }
        s.watch_beat();
        const bool shut = s.leaves;
        m_light.open = clamp01(m_light.open + (shut ? -2.2f : m_there && m_for > 1.4f ? 0.8f : 0.f) * dt);
        /* never quite in one place: it may hang there for hours */
        m_light.middle = {-26 * m_side + 7 * drift(s.now * 0.021, 1752), 33 + 5 * drift(s.now * 0.017, 1753), -8};
        s.place_light(m_light);
        s.hush = ease(s.hush, m_light.open, 2, dt);
        if (m_light.open < 1)
            return;
        if (m_prize >= 0) {                 /* the game waits: there is something to look at */
            m_prize += dt;
            s.jelly.cartridge = m_prize < kOut ? 1 - smoothstep((m_prize - 0.5f) / (kOut - 0.5f)) : m_prize > kBack ? smoothstep((m_prize - kBack) / 0.8f) : -1.f;
            if (m_prize > kBack + 0.8f && !m_clicked)
                m_clicked = true, s.jelly.flash(1), s.jelly.whirl(m_side * 4);
            if (m_prize > kBack + 2.0f)
                m_prize = -1, m_ready = 1.4f;
            return;
        }
        if (m_ready > 0) {                  /* and goes on where it was */
            m_ready -= dt;
            return;
        }
        /* the game: it begins again by itself, when who had it is gone */
        m_waits = std::max(0.f, m_waits - dt);
        if (m_game.out() && m_waits <= 0) {
            if (m_his && !m_started && m_game.over() > 9)
                m_his = false;
            if (!m_his)
                start(s);
        }
        if (!m_his && m_game.it_would_beat())
            beat(s);
        const bool was = m_game.out();
        const int ate = m_game.ate(), past = m_game.past();
        const DriftGame::Gold gold = m_game.gold();
        m_game.step(dt);
        if (m_game.gold() != gold && m_game.gold() == DriftGame::Carried) {
            s.jelly.flash(0.7f);
            sound::play(sound::Glint);
        }
        if (m_game.gold() != gold && m_game.gold() == DriftGame::Won && m_his) {
            friends::win_cartridge();
            m_prize = 0, m_clicked = false;
            sound::play(sound::Prize);
            s.jelly.flash(1);
            s.jelly.whirl(m_side * 5);
        }
        m_shake = std::max(0.f, m_shake - 2.2f * dt);
        m_tasty = std::max(0.f, m_tasty - 3 * dt);
        if (m_game.ate() != ate) {
            m_tasty = 1;
            sound::play(sound::Eat, 0.5f, std::min(1.f, 0.1f * (float)(m_game.ate() % 10)));
        }
        if (m_game.past() != past && m_game.past() % 10 == 0)
            s.jelly.whirl(m_side * 1.6f);          /* it is rather pleased with itself */
        if (m_game.out() && !was)
            ends(s);
        m_score = std::min((float)m_game.score(), m_score + std::max(60.f, ((float)m_game.score() - m_score) * 6) * dt);
        if (m_game.score() < (int)m_score)
            m_score = (float)m_game.score();
    }

    void draw(const Stage &s) override
    {
        s.shafts(0.5f);
        s.motes(false);
        if (m_light.open > 0) {
            s.draw_light(m_light, nullptr, 1);
            const float a = s.here * smoothstep((m_light.open - 0.6f) / 0.4f);
            if (a > 0)
                field(s, a * (m_prize >= 0 ? 1 - 0.78f * smoothstep((m_prize - 1) / 1.2f) * smoothstep((kBack + 1.6f - m_prize) / 0.8f) : 1.f));
            s.draw_light_lines(m_light, 1);
            s.draw_beam(m_light, 1);
            const float w = m_light.corner[1].x - m_light.corner[0].x;
            const bool blink = m_his || std::fmod(s.now, 1.6) < 1.05;
            if (a > 0 && blink && m_prize < 0) {
                std::vector<PadHint> hints{{PadButton::Cross, !m_his ? T("Spill selv") : m_game.out() ? T("En gang til") : T("Svøm")}};
                if (m_his)
                    hints.push_back({PadButton::Circle, T("Tilbake")});
                draw_pad_hints(m_light.corner[0].x + w / 2 - m_side * 0.24f * w, m_light.corner[2].y + 50, hints, 1, 30, a);
            }
        }
        gfx::push_opacity(s.here);
        s.jelly.draw_large(s.view);
        prize(s);
        gfx::pop_opacity();
        s.motes(true);
    }

    std::string says(const Stage &) const override
    {
        char n[16];
        std::snprintf(n, sizeof n, "%06d", std::max(m_best, m_game.score()));
        return (m_his ? T("du spiller") : T("ingen ser på")) + std::string(" : hi ") + n;
    }

    bool busy(const Stage &) const override { return m_his || m_prize >= 0 || m_ready > 0; }
    bool input(Stage &s, uint32_t pressed) override
    {
        if (m_light.open < 1)
            return false;
        if (pressed & (NUVIO_BTN_CIRCLE | NUVIO_BTN_OPTIONS))
            return false;
        if (m_prize >= 0 || m_ready > 0)
            return true;
        if (!(pressed & NUVIO_BTN_CROSS))
            return m_his && !m_game.out();       /* (a thumb that slips does not end his game) */
        if (!m_his || (m_game.out() && m_game.over() > 0.7f)) {
            m_his = true;
            start(s);
            beat(s);
        } else if (!m_game.out()) {
            beat(s);
        }
        return true;
    }

private:
    void start(Stage &s)
    {
        /* (in its own games it can be seen now and then, and never be had) */
        const int gold = m_his ? friends::gold_after() : !friends::has_cartridge() && s.chance() < 0.3f ? 4 + (int)(14 * s.chance()) : -1;
        m_game.start((uint32_t)(s.chance() * 4e9f), gold);
        m_score = 0;
        m_record = false;
        m_since = s.now;
        m_started = m_his;
    }

    void beat(Stage &s)
    {
        m_game.beat();
        if (m_his)                          /* (its own game it plays without a sound: one may be reading) */
            sound::play(sound::Bubble, 0.4f, 1 - 2 * m_game.y() / DriftGame::kHigh);
        s.jelly.beat_on();
        s.jelly.flash(0.16f);
    }

    void ends(Stage &s)
    {
        m_shake = 1;
        m_waits = 3.4f;
        m_started = false;
        m_out_at = s.now;
        if (m_his)
            sound::play(sound::Bump);
        s.jelly.flash(0.8f);
        if (m_his)
            friends::tried(m_game.past());
        if (m_game.score() > m_best) {
            m_best = m_game.score();
            m_best_is_his = m_his;
            m_record = true;
            settings::Local l = settings::get().local;
            l.arcade_best = m_best;
            l.arcade_best_viewer = m_his;
            settings::set_local(l);
            s.jelly.whirl(m_side * 3.4f);
        }
    }

    /* The field, in square dots. */
    void field(const Stage &s, float a) const
    {
        const float w = m_light.corner[1].x - m_light.corner[0].x, step = 0.964f * w / DriftGame::kWide;
        const float jolt = m_shake > 0 ? std::round(2.2f * m_shake * std::sin((float)std::fmod(s.now, 10.0) * 71)) : 0;
        const gfx::Point from{m_light.corner[0].x + 0.018f * w + jolt * step, m_light.corner[0].y + (m_light.corner[3].y - m_light.corner[0].y - step * DriftGame::kHigh) / 2};
        Dots d(from, step, a);
        const float far = m_game.far(), high = DriftGame::kHigh, wide = DriftGame::kWide;
        /* the water: darker further down; far away weeds, and what drifts */
        for (int i = 0; i < 12; i++)
            d.box(0, high * (float)i / 12, wide, high / 12, gfx::mesh_mix(0xff3a0c15u, 0xff140408u, (float)i / 11), 0.92f);
        for (int i = 0; i < 26; i++) {
            const float x = std::fmod(noise(7, i) * 400 + 4000 - far * 0.35f, 160.f) - 16, tall = 8 + 20 * noise(8, i);
            for (int k = 0; k < (int)tall; k += 2)
                d.box(std::floor(x + 1.4f * std::sin((float)std::fmod(s.now * 0.9, 2.0 * kPi) + 0.3f * (float)k + (float)i)), DriftGame::kFloor - (float)k - 2, 2, 2, 0xff5c1520u, 0.45f);
        }
        for (int i = 0; i < 30; i++) {
            const float x = std::fmod(noise(9, i) * 700 + 7000 - far * (0.5f + 0.4f * noise(10, i)), 134.f) - 3, y = std::fmod(noise(11, i) * 90 + 9000 - (float)std::fmod(s.now * (2 + 3 * noise(12, i)), 4500.0), 72.f);
            d.box(std::floor(x), std::floor(y), 1, 1, kCore, 0.25f + 0.35f * noise(13, i));
        }
        for (const DriftGame::Bite &b : m_game.bites()) {
            const float x = std::floor(b.x), y = std::floor(b.y + 1.2f * std::sin((float)std::fmod(s.now * 4, 2.0 * kPi) + b.x * 0.1f));
            if (b.disc) {
                d.box(x - 2, y - 4, 5, 9, 0xffffd9dcu), d.box(x - 4, y - 2, 9, 5, 0xffffd9dcu), d.box(x - 3, y - 3, 7, 7, 0xffffd9dcu);
                d.box(x - 1, y - 1, 3, 3, 0xff3a0c15u), d.box(x, y, 1, 1, 0xffffffffu);
                const float t = (float)std::fmod(s.now * 5, 2.0 * kPi);
                d.box(x + std::round(3 * std::cos(t)), y + std::round(3 * std::sin(t)), 1, 1, kRed);
            } else {
                d.box(x - 1, y, 3, 1, 0xffffb7bdu), d.box(x, y - 1, 1, 3, 0xffffb7bdu), d.box(x, y, 1, 1, 0xffffffffu);
            }
        }
        for (const DriftGame::Reef &r : m_game.reefs()) {
            coral(d, s, r, true);
            coral(d, s, r, false);
        }
        /* the sand */
        d.box(0, DriftGame::kFloor, wide, high - DriftGame::kFloor, 0xff2a0a11u);
        for (int i = 0; i < 34; i++)
            d.box(std::floor(std::fmod((float)i * 4 + 4000 - std::fmod(far, 4000.f), 136.f) - 4), DriftGame::kFloor, 2, 1, kRed, 0.8f);
        if (m_game.gold() == DriftGame::Drifts)
            golden(d, s, m_game.gold_x(), m_game.gold_y());
        else if (m_game.gold() == DriftGame::Carried && !m_game.out())
            golden(d, s, DriftGame::kAt + 0.8f * std::sin((float)std::fmod(s.now * 5, 2.0 * kPi)), m_game.y() + 8);
        one(d, s);
        d.box(0, 0, wide, 8, 0xff140408u, 0.72f);        /* (the score is read over whatever there is) */
        if (m_game.gold() == DriftGame::Carried)         /* so far there still is to go */
            for (int i = 0; i < DriftGame::kCarry; i++) {
                const bool done = i < DriftGame::kCarry - m_game.gold_left();
                d.box(46 + 4.5f * (float)i, 3, 3, 3, done ? 0xffffd76cu : 0xff7a4a14u, done ? 1.f : 0.8f);
            }
        d.flush();
        letters(s, from, step, a);
    }

    void coral(Dots &d, const Stage &s, const DriftGame::Reef &r, bool above) const
    {
        const float edge = above ? r.gap - r.open / 2 : r.gap + r.open / 2, end = above ? 0 : DriftGame::kFloor, way = above ? -1.f : 1.f;
        const int n = (int)std::ceil(std::fabs(end - edge) / 2);
        const float half = DriftGame::kReef / 2;
        for (int i = 0; i < n; i++) {
            const float y = above ? edge - 2 * (float)(i + 1) : edge + 2 * (float)i, v = noise(r.own + (above ? 77 : 0), i);
            const float in = i == 0 ? 1.5f : i < 3 ? 0.5f : 0, l = r.x - half + in + std::floor(2 * v), w = 2 * half - 2 * in - std::floor(2 * noise(r.own + 31, i)) - std::floor(2 * v) + 1;
            const uint32_t c = gfx::mesh_mix(0xffd2202fu, 0xff4d0b14u, std::min(1.f, 0.10f + 0.035f * (float)i + 0.25f * v));
            d.box(std::floor(l), y, std::ceil(w), 2, c);
            d.box(std::floor(l), y, 1, 2, 0xffff6b76u, 0.75f);
            if (noise(r.own + 5, i) < 0.32f)
                d.box(std::floor(l) + 2 + std::floor(5 * v), y, 2, 1, 0xffff8089u, 0.7f);
        }
        for (int k = 0; k < 4; k++)       /* feelers, at the way through */
            for (int j = 0; j < 3; j++)
                d.box(std::floor(r.x - half + 1.5f + 2.6f * (float)k + (float)j * 0.5f * std::sin((float)std::fmod(s.now * 3, 2.0 * kPi) + (float)k)), above ? edge + (float)j - 0.5f : edge - (float)j - 1, 1, 1, j == 2 ? 0xffffffffu : 0xffffb7bdu);
        (void)way;
    }

    /* The gold: a small cartridge that glimmers. */
    void golden(Dots &d, const Stage &s, float x, float y) const
    {
        static const char *const kIs[8] = {".#####.", "#ooooo#", "#o***o#", "#o*o*o#", "#o***o#", "#ooooo#", "#ooooo#", "##.#.##"};
        const float left = std::floor(x - 3), top = std::floor(y - 4), go = (float)std::fmod(s.now * 1.6, 2.4) * 8 - 3;
        for (int i = 0; i < 6; i++) {
            const float t = (float)std::fmod(s.now * 0.9 + i / 6.0, 1.0), w = 2 * kPi * noise(61, i + 6 * (int)(s.now * 0.9 + i / 6.0));
            d.box(std::floor(x + std::cos(w) * (5 + 5 * t)), std::floor(y + std::sin(w) * (5 + 5 * t)), 1, 1, 0xffffe9a8u, 0.9f * (1 - t));
        }
        for (int j = 0; j < 8; j++)
            for (int i = 0; i < 7; i++)
                if (kIs[j][i] != '.') {
                    const uint32_t c = kIs[j][i] == '#' ? 0xffffd76cu : kIs[j][i] == '*' ? 0xfffff6d8u : 0xffdf921cu;
                    const float shine = std::max(0.f, 1 - std::fabs((float)(i + j) - go) / 1.6f);
                    d.box(left + (float)i, top + (float)j, 1, 1, gfx::mesh_mix(c, 0xffffffffu, 0.85f * shine));
                }
    }

    /* What he won: up out of the slot, before him, and back into it. */
    void prize(const Stage &s) const
    {
        if (m_prize < 0)
            return;
        const jelly::Stand box = s.jelly.console();
        const float up = smoothstep((m_prize - kOut) / 1.5f) * (1 - smoothstep((m_prize - kBack + 1.5f) / 1.5f));
        const float shown = smoothstep((m_prize - kOut - 0.9f) / 0.7f) * (1 - smoothstep((m_prize - kBack + 1.9f) / 0.6f));
        constexpr float slot = 64;      /* (so high over a console's foot is its middle, when it is out) */
        const Vec from = box(Vec{0, slot, 0}), to = s.from_screen(gfx::W / 2, 372, 70);
        gfx::push_plain();
        if (m_prize >= kOut && m_prize <= kBack) {
            const float scale = 1 + 2.1f * up, turn = box.turn + (float)std::sin(0.9 * (m_prize - kOut)) * 0.9f * up + 0.25f * up;
            const Vec at = from + (to - from) * up + Vec{0, 26 * (float)std::sin(kPi * up) + 2.5f * up * (float)std::sin(s.now * 1.7), 0};
            const jelly::Stand stand(at - Vec{0, slot * scale, 0}, scale, turn, 0);
            const gfx::Point m = s.view(at);
            gfx::push_light();
            gfx::glow(m, 330 * up + 60, 300 * up + 60, alpha(0xffffa82eu, 0.55f));
            for (int i = 0; i < 18; i++) {      /* rays, slowly round */
                const float w = 2 * kPi * (float)i / 18 + (float)std::fmod(s.now * 0.22, 2.0 * kPi), l = (300 + 130 * drift(s.now * 0.8 + i, 77)) * up, wide = 0.055f;
                const gfx::Point p[3] = {m, {m.x + l * std::cos(w - wide), m.y + l * std::sin(w - wide)}, {m.x + l * std::cos(w + wide), m.y + l * std::sin(w + wide)}};
                gfx::shape(p, 3, m, alpha(0xffffd36au, 0.34f * up), alpha(0xffffb02eu, 0));
            }
            for (int i = 0; i < 46; i++) {      /* and what comes off it */
                const double n = s.now * (0.35 + 0.25 * noise(91, i)) + noise(92, i);
                const float t = (float)std::fmod(n, 1.0), w = 2 * kPi * noise(93, i + 64 * ((int)n & 1023)), v = (120 + 420 * noise(94, i)) * up;
                gfx::glow({m.x + std::cos(w) * v * t, m.y + std::sin(w) * v * t * 0.8f + 170 * t * t * up}, 7, 7, alpha(i % 3 ? 0xffffd36au : 0xfffff6d8u, 0.95f * (1 - t) * up));
            }
            gfx::pop_light();
            draw_cartridge(s.view, stand, s.now, 2.2f + 1.6f * up, 1, 0, true);
        }
        if (shown > 0) {
            gfx::text(gfx::W / 2, 672, T("Gullkassetten"), {gfx::Bold, 66}, alpha(0xffffdc86u, shown), 1);
            gfx::text(gfx::W / 2, 724, T("Den blir liggende i konsollen. De sjeldne kjenner den på lang vei."), {gfx::Medium, 29}, alpha(kText, 0.9f * shown), 1);
        }
        gfx::pop_plain();
    }

    /* The one that swims: open as it sinks, drawn together at each beat. */
    void one(Dots &d, const Stage &s) const
    {
        static const char *const kOpen[5] = {"..#####..", ".#oo*oo#.", "#oo*o*oo#", "#ooooooo#", "#.#.#.#.#"}, *const kShut[5] = {"...###...", "..#o*o#..", ".#o*o*o#.", ".#ooooo#.", "..#.#.#.."};
        const float x = DriftGame::kAt, y = m_game.y();
        if (m_game.out()) {
            const float t = m_game.over();
            for (int i = 0; i < 26 && t < 1.6f; i++) {
                const float w = 2 * kPi * noise(41, i), v = 14 + 34 * noise(42, i);
                d.box(std::floor(x + std::cos(w) * v * t), std::floor(y + std::sin(w) * v * t + 14 * t * t), i % 3 ? 1.f : 2.f, i % 3 ? 1.f : 2.f, i % 2 ? 0xffffb7bdu : kRed, 1 - t / 1.6f);
            }
            return;
        }
        const bool shut = m_game.since() < 0.20f;
        const float left = std::floor(x - 4), top = std::floor(y - 4);
        for (int j = 0; j < 5; j++)
            for (int i = 0; i < 9; i++) {
                const char c = (shut ? kShut : kOpen)[j][i];
                if (c != '.')
                    d.box(left + (float)i, top + (float)j, 1, 1, c == '#' ? 0xffffd0d4u : c == '*' ? 0xffffffffu : gfx::mesh_mix(kRed, 0xffffffffu, 0.5f * m_tasty));
            }
        const float t = (float)std::fmod(s.now * 7, 2.0 * kPi), trail = within(m_game.speed() * -0.02f, -0.6f, 0.6f);
        for (int k = 0; k < 4; k++)
            for (int j = 0; j < 5; j++)
                d.box(std::floor(left + 1 + 2.1f * (float)k + 0.25f * (float)j * std::sin(t - 0.8f * (float)j + (float)k) - trail * (float)j * 0.5f), top + 5 + (float)j * (shut ? 1.f : 0.8f), 1, 1, j == 4 ? 0xffffe6e8u : 0xffff6b76u, 1 - 0.12f * (float)j);
    }

    void letters(const Stage &s, gfx::Point from, float step, float a) const
    {
        const float w = step * DriftGame::kWide, h = step * DriftGame::kHigh;
        Sign::Look look;
        look.style = Sign::Pixels;
        look.color = 0xffff5561u, look.core = 0xffffe6e8u;
        const auto put = [&](Sign &sign, const std::string &text, float x, float y, float high, int side, float strength) {
            if (sign.text() != text)
                sign.says(text);
            const float wide = sign.width(high);
            sign.draw(side == 0 ? x : side == 1 ? x - wide / 2 : x - wide, y, high, look, s.now, 99, 0.5f, strength * a);
        };
        char n[24];
        std::snprintf(n, sizeof n, "%06d", (int)m_score % 1000000);
        put(m_sign[0], n, from.x + 22, from.y + 20, 27, 0, 1);
        std::snprintf(n, sizeof n, "HI %06d", std::max(m_best, m_game.score()) % 1000000);
        put(m_sign[1], n, from.x + w - 22, from.y + 20, 27, 2, 0.9f);
        const float since = (float)(s.now - m_since), over = m_game.out() ? (float)(s.now - m_out_at) : -1;
        if (!m_game.out() && m_prize < 0 && (since < 1.5f || m_ready > 0) && std::fmod(since, 0.5f) < 0.36f)
            put(m_sign[2], T("KLAR!"), from.x + w * 0.56f, from.y + h * 0.42f, 46, 1, 1);
        if (over > 0.35f) {
            put(m_sign[2], "GAME OVER", from.x + w / 2, from.y + h * 0.36f, 54, 1, smoothstep((over - 0.35f) / 0.3f));
            if (m_record && std::fmod(over, 0.7f) < 0.5f)
                put(m_sign[3], T("NY REKORD!"), from.x + w / 2, from.y + h * 0.56f, 32, 1, 1);
            else if (!m_record && m_best > 0 && over > 1.1f)
                gfx::text(from.x + w / 2, from.y + h * 0.62f, m_best_is_his ? T("Rekorden er din") : T("Rekorden er manetens"), {gfx::SemiBold, 24}, alpha(kText, 0.85f * a), 1);
        }
    }

    DriftGame m_game;
    Stage::Thrown m_light{{0, 33, -8}, 232, 130.5f, 0, {}};
    mutable Sign m_sign[4];
    static constexpr float kOut = 1.9f, kBack = 9.4f;   /* what he won is out of the slot; and in it again */
    float m_prize = -1, m_ready = 0;    /* seconds since he won it, below 0: not now; and until the game goes on */
    bool m_clicked = false;
    float m_for = 0, m_side = 1, m_waits = 0, m_shake = 0, m_tasty = 0, m_score = 0;
    double m_since = 0, m_out_at = 0;
    int m_best = 0;
    bool m_there = false, m_his = false, m_started = false, m_record = false, m_best_is_his = false;
};

} // namespace

std::unique_ptr<Scene> make_arcade() { return std::make_unique<ArcadeScene>(); }

} // namespace adrift
} // namespace ui
