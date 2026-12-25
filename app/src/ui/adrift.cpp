/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: adrift.h has what this is.
 */
#include "ui/adrift.h"
#include "ui/adrift_stage.h"
#include "ui/friends.h"
#include "gfx/gfx_vector.h"
#include "ui/screen.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace ui {

using namespace adrift;
using namespace jelly;

namespace {
constexpr double kIn = 1.9, kOut = 0.42;     /* seconds the screen takes to go, and to come back */
constexpr float kSlow = 0.62f;               /* so much slower goes their time */
constexpr size_t kMost = 15;                 /* pictures afloat */
constexpr double kStays = 255, kTurn = 1.5;  /* seconds one of them stays, and takes to go (and the next to come) */
} // namespace

Adrift::Adrift() = default;
Adrift::~Adrift() = default;

bool Adrift::over_screen(double now) const { return on() && (m_ends > 0 || now - m_began < kIn); }

const Adrift::Title *Adrift::offers() const
{
    const int i = m_scene && m_ends <= 0 ? m_scene->offers() : -1;
    return i >= 0 && i < (int)m_stage->titles.size() ? &m_stage->titles[(size_t)i] : nullptr;
}

void Adrift::add(const std::vector<Title> &titles)
{
    if (on() && m_ends <= 0)
        m_stage->titles.insert(m_stage->titles.end(), titles.begin(), titles.end());
}

void Adrift::plays(const Title &track, double gone, double lasts, bool paused)
{
    if (!on() || m_ends > 0)
        return;
    Stage &s = *m_stage;
    if (track.id.empty() && track.poster.empty()) {      /* none does */
        s.playing = {};
        return;
    }
    s.playing.gone = gone, s.playing.lasts = lasts, s.playing.paused = paused;
    int title = s.playing.card >= 0 ? s.cards[(size_t)s.playing.card].title : -1;
    if (title >= 0 && s.titles[(size_t)title].poster == track.poster) {
        s.titles[(size_t)title].name = track.name;       /* (the next one of the same album) */
        s.titles[(size_t)title].line = track.line;
        return;
    }
    const auto is = [&](const Card &c) { return c.pic.url == track.poster; };
    auto at = track.poster.empty() ? s.cards.end() : std::find_if(s.cards.begin(), s.cards.end(), is);
    if (at == s.cards.end()) {           /* one that is not among them: up out of the dark */
        Card c;
        c.pic.url = track.poster;
        c.pic.max_w = c.pic.max_h = 800;
        c.pic.r = {0, 0, 300, 300};
        c.pic.radius = 14;
        c.w = c.h = 34;
        c.way = s.between(-3, 3), c.lap = 0.12f;
        c.at = {170 * std::cos(c.way), -40, 130 * std::sin(c.way)};
        c.own = 100 + 16 * (uint32_t)s.cards.size();
        c.lifts = s.now;
        s.cards.push_back(std::move(c));
        at = s.cards.end() - 1;
    }
    s.titles.push_back(track);
    at->title = (int)s.titles.size() - 1;
    s.playing.card = (int)(at - s.cards.begin());
}

bool Adrift::input(uint32_t pressed)
{
    return on() && m_ends <= 0 && m_scene->input(*m_stage, pressed);
}

void Adrift::start(Kind kind, const std::vector<art::Shown> &shown, std::vector<Title> titles, double now)
{
    m_stage = std::make_unique<Stage>();
    Stage &s = *m_stage;
    s.now = s.began = m_began = now;
    s.t = now * kSlow;
    m_ends = 0;
    m_elsewhere = false;
    s.seed = ((uint32_t)(int64_t)(now * 1e6) * 2654435761u) ^ (uint32_t)time(nullptr) ^ 0x9e3779b9u;
    s.seed = s.seed ? s.seed : 1;
    for (int i = 0; i < 8; i++)
        s.chance();
    m_kind = kind;
    m_other = kind == Evening ? Orbit : kind;
    m_since = now, m_turns = 0;
    m_changed = m_went = false;
    s.titles = std::move(titles);
    s.look();

    /* What was on the screen: pictures of a middling size, most of each in sight, each once. */
    for (const art::Shown &p : shown) {
        const float x0 = std::max(0.f, p.r.x), y0 = std::max(0.f, p.r.y), x1 = std::min(gfx::W, p.r.x + p.r.w), y1 = std::min(gfx::H, p.r.y + p.r.h);
        if (p.r.w < 90 || p.r.h < 60 || p.r.w > 760 || p.r.h > 760 || p.opacity < 0.5f || x1 <= x0 || y1 <= y0)
            continue;
        if ((x1 - x0) * (y1 - y0) < 0.12f * p.r.w * p.r.h)
            continue;
        const auto same = [&](const Card &c) { return c.pic.url == p.url; };
        if (std::find_if(s.cards.begin(), s.cards.end(), same) != s.cards.end())
            continue;
        Card c;
        c.pic = p;
        c.home = true;
        s.cards.push_back(std::move(c));
    }
    while (s.cards.size() > kMost)
        s.cards.erase(s.cards.begin() + (long)(s.chance() * 0.999f * (float)s.cards.size()));
    for (Card &c : s.cards)
        for (size_t i = 0; i < s.titles.size(); i++)
            if (c.pic.url == s.titles[i].card || c.pic.url == s.titles[i].poster)
                c.title = (int)i;
    m_scene = make_scene(kind);
    m_scene->begin(s);
}

void Adrift::stop(double now, bool elsewhere)
{
    if (!on() || m_ends > 0)
        return;
    m_ends = now;
    m_elsewhere = elsewhere || m_changed;       /* (none of the pictures there is from the screen any more) */
    m_stage->leaves = true;
    m_scene->end(*m_stage);
}

/* The one that comes after this one: by turns an evening, and one of the others. */
void Adrift::change(double now)
{
    m_went = m_changed = true;
    m_scene->end(*m_stage);
    Stage &was = *m_stage;
    Kind next = Evening;
    if (m_kind == Evening) {
        const bool music = was.playing.card >= 0;
        const auto has = [&](Title::Kind k) { return std::any_of(was.titles.begin(), was.titles.end(), [&](const Title &t) { return t.kind == k; }); };
        std::vector<Kind> may;
        for (const Kind k : {Orbit, Tickets, Brood, Record, OnAir, Torch, Arcade}) {
            const bool can = k == Record ? music : k == OnAir ? has(Title::Station) : k == Brood ? has(Title::Show) : k == Arcade || !was.titles.empty();
            if (can && k != m_other)
                may.push_back(k);
        }
        next = may.empty() ? Arcade : may[(size_t)(was.chance() * 0.9999f * (float)may.size())];
    }
    auto stage = std::make_unique<Stage>();
    stage->now = stage->began = now;
    stage->t = was.t;
    stage->seed = was.seed;
    stage->titles = std::move(was.titles);
    m_scene.reset();
    m_stage = std::move(stage);
    m_kind = next;
    if (next != Evening)
        m_other = next;
    m_since = now;
    m_stage->look();
    m_scene = make_scene(next);
    m_scene->begin(*m_stage);
}

void Adrift::draw(double now, float dt)
{
    if (!on())
        return;
    if (m_ends > 0 && now - m_ends > kOut) {
        m_scene.reset();
        m_stage.reset();
        return;
    }
    if (m_ends <= 0) {
        if (m_turns <= 0 && !m_scene->busy(*m_stage) && (m_scene->ended(*m_stage) || (m_kind != Evening && now - m_since > kStays)))
            m_turns = now, m_went = false;
        if (m_turns > 0 && !m_went && now - m_turns > kTurn)
            change(now);
        if (m_turns > 0 && now - m_turns > 2 * kTurn)
            m_turns = 0;
    }
    Stage &s = *m_stage;
    s.now = now;
    s.dt = std::min(dt, 0.05f) * kSlow;
    s.t += s.dt;
    const float in = smoothstep((float)((now - m_began - 0.15) / (kIn - 0.15)));
    s.here = m_ends > 0 ? in * (1 - smoothstep((float)((now - m_ends) / kOut))) : in;
    if (m_turns > 0)
        s.here *= smoothstep((float)(std::fabs(now - m_turns - kTurn) / kTurn));
    for (Card &c : s.cards) {
        if (m_ends > 0 && c.home && !m_elsewhere)
            c.off = std::max(0.f, c.off - dt / (float)kOut);
        else if (now > c.lifts)
            c.off = std::min(1.f, c.off + dt / (c.home ? 2.2f : 3.5f));
    }
    s.look();
    s.jelly.cartridge = friends::cartridge_in() ? 1.f : -1.f;       /* JELLY5_FRIENDS_V1 */
    m_scene->live(s);

    /* The scene has its own colours, or those of the theme's jellyfish. */
    const gfx::Tone own = m_scene->tone() ? *m_scene->tone() : theme::life_tone();
    gfx::set_tones(own, own, 1);
    /* Where a picture has left the screen, there is a hole in it. */
    if (s.here < 1 && !(m_ends > 0 && m_elsewhere))
        for (const Card &c : s.cards)
            if (c.home && c.off > 0)
                gfx::fill(c.pic.r, 0xff0b0b10u, c.pic.radius);
    if (!m_scene->ground(s))
        s.ground(1, 1);
    m_scene->draw(s);

    /* The clock, and what is seen, small and never quite in one place. */
    const float wander = 16 * jelly::drift(now * 0.011, 900), a = s.here * smoothstep((float)((now - m_began - 3) / 2));
    const time_t t = time(nullptr);
    struct tm tm;
    localtime_r(&t, &tm);
    char clock[8];
    std::snprintf(clock, sizeof clock, "%02d:%02d", tm.tm_hour, tm.tm_min);
    gfx::text(gfx::W - 96 + wander, gfx::H - 66 + wander * 0.5f, clock, {gfx::SemiBold, 46}, alpha(kText, 0.62f * a), 2);
    const std::string says = m_scene->says(s);
    if (!says.empty()) {                /* (a little dark under it: it can be coral, or a shell) */
        const float x = 96 + wander, y = gfx::H - 66 + wander * 0.5f, w = 12.f * (float)says.size();
        gfx::glow({x + w / 2, y - 7}, 0.62f * w + 70, 44, alpha(0xff000000u, 0.50f * a));
        gfx::text(x, y, "// " + says, {gfx::Medium, 21}, alpha(gfx::mesh_mix(kRed, 0xffffffffu, 0.24f), 0.85f * a));
    }
    /* After half an hour with nobody there, less light; and at night less of it from the start. */
    const float late = s.here * std::max(0.20f * theme::dimmed(), 0.45f * smoothstep((float)((now - m_began - 1800) / 300)));
    if (late > 0)
        gfx::fill({0, 0, gfx::W, gfx::H}, alpha(0xff000000u, late));
    theme::tones_back();
}

/* --- the stage ----------------------------------------------------------------------------------- */

namespace adrift {

float Stage::chance()
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (float)(seed >> 8) / 16777216.f;
}

Vec Stage::from_screen(float x, float y, float near) const
{
    const float k = view.size * kFar / (kFar - near);
    return view.room({(x - view.at.x) / k, (view.at.y - y) / k, near});
}

/* The viewer is never quite still either. */
void Stage::look()
{
    view = View::from(middle, size, above + 0.045f * drift(now * 0.047, 901), round + 0.10f * drift(now * 0.039, 902));
}

/* The dark, a glow about the jellyfish, and far behind it a grid, sinking:
 * so that everything seems to rise. */
void Stage::ground(float grid, float light) const
{
    gfx::fill({0, 0, gfx::W, gfx::H}, alpha(kBg, here));
    if (here <= 0)
        return;
    const gfx::Point it = view(jelly.at());
    const gfx::Point mid{0.5f * (it.x + gfx::W / 2), 0.5f * (it.y + gfx::H / 2) - 30};
    gfx::glow(mid, 1250, 900, alpha(kDeep, 0.34f * light * here));
    gfx::glow(mid, 620, 480, alpha(kRed, 0.10f * light * here));
    constexpr float kFarOff = -300, kStep = 46, kWide = 360, kTall = 215;
    const auto wire = [&](Vec a, Vec b) {
        gfx::Inked p[13];
        for (int i = 0; i < 13; i++) {
            const Vec q = jelly::mix(a, b, (float)i / 12);
            const float fade = clamp01(1.12f - (q.x * q.x / (kWide * kWide) + q.y * q.y / (kTall * kTall)));
            const gfx::Point at = view(view.room({q.x, q.y, kFarOff}));
            p[i] = {at.x, at.y, 1.2f, alpha(kRed, 0.125f * fade * grid * here)};
        }
        gfx::line(p, 13);
    };
    const float sink = (float)std::fmod(t * 4.2, kStep);
    for (float x = -kWide + 24; x < kWide; x += kStep)
        wire({x, -kTall, 0}, {x, kTall, 0});
    for (float y = -kTall - sink + kStep; y < kTall; y += kStep)
        wire({-kWide, y, 0}, {kWide, y, 0});
}

/* Light from above. */
void Stage::shafts(float strength) const
{
    static const uint16_t tri[24] = {0, 1, 5, 1, 6, 5, 1, 2, 6, 2, 7, 6, 2, 3, 7, 3, 8, 7, 3, 4, 8, 4, 9, 8};
    for (int i = 0; i < 3; i++) {
        const float lean = 0.13f * (float)(1 - i) + 0.09f * (float)std::sin(now * 2 * kPi / (31 + 7 * i) + i * 2);
        const float x = gfx::W * (0.5f + 0.34f * (float)(i - 1)), a = strength * here * (0.5f + 0.5f * drift(now * 0.07, 910 + (uint32_t)i));
        gfx::Tinted p[10];
        for (int k = 0; k < 5; k++) {
            const float u = (float)(k - 2) / 2, part = 1 - u * u;
            p[k] = {x + u * 90, -30, alpha(kCore, 0.075f * a * part)};
            p[k + 5] = {x + u * 330 - lean * 1000, 1050, alpha(kRed, 0)};
        }
        gfx::surface(p, 10, tri, 24);
    }
}

/* What floats in any water: specks of light; and near the viewer a few large ones, out of focus. */
void Stage::motes(bool near) const
{
    if (near) {
        for (int i = 0; i < 6; i++) {
            const uint32_t own = 1000 + 3 * (uint32_t)i;
            const float x = gfx::W * (0.5f + 0.62f * drift(now * 0.021 + i * 7.3, own)), y = gfx::H * (0.5f + 0.66f * drift(now * 0.017 + i * 3.1, own + 1));
            const float r = 60 + 22 * (float)i, a = here * (0.030f + 0.025f * drift(now * 0.13, own + 2));
            gfx::glow({x, y}, r, r, alpha(kCore, std::max(0.f, a) * 1.6f));
            gfx::glow({x, y}, r * 0.6f, r * 0.6f, alpha(kCore, std::max(0.f, a)));
        }
        return;
    }
    constexpr int kMotes = 110;
    static gfx::Tinted p[4 * kMotes];
    static uint16_t tri[6 * kMotes];
    for (int i = 0; i < kMotes; i++) {
        const auto part = [&](uint32_t k) { return 0.5f + 0.5f * drift(i * 17.0 + 0.5 * k, 2000 + k); };     /* (fixed: of its number alone) */
        const float depth = -260 + 400 * part(1), k = view.size * kFar / (kFar - depth);
        const float turn = (float)std::fmod(part(2) * 3 + t * (0.006 + 0.012 * part(3)), 1.0);
        const float x = (part(4) * 2.4f - 1.2f) * gfx::W / k * 0.72f + 6 * drift(t * 0.12, 2100 + (uint32_t)i), y = (turn * 2.2f - 1.1f) * gfx::H / k * 0.55f;
        const gfx::Point at = view(view.room({x, y, depth}));
        const float r = (0.8f + 1.7f * part(5)) * k / 4.6f, a = here * (0.22f + 0.5f * part(6)) * (0.55f + 0.45f * drift(t * 0.5 + i, 2300 + (uint32_t)i));
        const uint32_t c = alpha(gfx::mesh_mix(kRed, kBone, part(7) * 0.8f), std::max(0.f, a));
        p[4 * i] = {at.x, at.y - r, c}, p[4 * i + 1] = {at.x + r, at.y, c}, p[4 * i + 2] = {at.x, at.y + r, c}, p[4 * i + 3] = {at.x - r, at.y, c};
        const uint16_t b = (uint16_t)(4 * i);
        const uint16_t q[6] = {b, (uint16_t)(b + 1), (uint16_t)(b + 2), b, (uint16_t)(b + 2), (uint16_t)(b + 3)};
        std::copy(q, q + 6, tri + 6 * i);
    }
    gfx::surface(p, 4 * kMotes, tri, 6 * kMotes);
}

/* --- the pictures -------------------------------------------------------------------------------- */

/* The water pushes them about, she pushes them, they keep out of each other's way, and all the
 * time each of them would like to be where its round takes it. */
void Stage::drift_cards()
{
    const Vec it = jelly.at(), up = jelly.up();
    const float beat = jelly.beats(), jet = beat > 0.04f && beat < 0.34f ? std::sin(kPi * (beat - 0.04f) / 0.30f) * jelly.depth() : 0.f;
    for (Card &c : cards) {
        c.lit = std::max(0.f, c.lit - dt * 1.1f);
        if (c.led || c.off <= 0)
            continue;
        /* on round it, and not into the one before */
        float room = 0;
        for (const Card &o : cards)
            if (&o != &c && o.off > 0) {
                const float d = std::remainder(c.way - o.way, 2 * kPi);
                room += (d > 0 ? 1.f : -1.f) * std::exp(-std::fabs(d) * 2.8f);
            }
        c.way += (c.lap + 0.10f * within(room, -2, 2)) * dt;
        const Vec mid = it * 0.35f;
        const float back = 1 + 0.16f * hush;
        const Vec there = mid + Vec{c.wide * back * std::cos(c.way), c.high + 5 * drift(t * 0.21, c.own), c.deep * std::sin(c.way) * (1 - 0.55f * hush) - 105 * hush};
        const float eager = smoothstep(c.off) * 1.15f;
        Vec push = (there - c.at) * eager - c.speed * 1.35f;
        push = push + Vec{drift(t * 0.33, c.own + 1), drift(t * 0.29, c.own + 2), drift(t * 0.31, c.own + 3)} * 9;
        /* out of the way of her, from the top of her bell to the ends of her tentacles; and the
         * water of her beat */
        const float along = within(jelly::dot(c.at - it, up), -78, 44);
        const Vec from = c.at - (it + up * along);
        const float far = jelly::size(from), keep = (along > -12 ? 56 : 40) + 0.42f * c.w;
        if (far < keep)
            push = push + jelly::unit(from) * ((keep - far) * 7);
        if (along < 8 && far < 120)
            push = push + (jelly::unit(from) * 0.8f - up * 0.6f) * (150 * jet * (1 - far / 120));
        const Vec box = c.at - (jelly.console().at + Vec{0, 23, 0});
        const float off = jelly::size(box), room_ = 34 + 0.4f * c.w;
        if (off < room_)
            push = push + jelly::unit(box) * ((room_ - off) * 7);
        for (const Card &o : cards) {
            if (&o == &c || o.off <= 0)
                continue;
            const Vec d = c.at - o.at;
            const float l = jelly::size(d), least = 0.46f * (c.w + o.w) + (o.led ? 24 : 6);
            if (l < least && l > 0.01f)
                push = push + d * ((least - l) / l * 3.5f);
        }
        c.speed = jelly::at_most(c.speed + push * dt, 120);
        c.at = c.at + c.speed * dt;
        /* it faces the viewer, more or less, and swings with the way it goes */
        const float sway = 0.42f * drift(t * 0.17, c.own + 4) - within(jelly::dot(c.speed, view.right) * 0.012f, -0.5f, 0.5f);
        const float full = 2 * kPi * std::round(c.yaw / (2 * kPi));
        c.yaws += ((full + sway - c.yaw) * 2.4f - c.yaws * 1.3f) * dt;
        c.pitches += ((0.20f * drift(t * 0.19, c.own + 5) - c.pitch) * 3 - c.pitches * 1.6f) * dt;
        c.rolls += ((0.13f * drift(t * 0.15, c.own + 6) - within(jelly::dot(c.speed, view.right) * 0.003f, -0.2f, 0.2f) - c.roll) * 3 - c.rolls * 1.6f) * dt;
        c.yaw += c.yaws * dt;
        c.pitch += c.pitches * dt;
        c.roll += c.rolls * dt;
        const float near = how_near(c.at);
        c.light = ease(c.light, (0.26f + 0.74f * smoothstep((near + 105) / 175)) * (1 - 0.72f * hush), 2, dt);
    }
}

namespace {

/* A pane's own points: rows from its top to its foot, rounded corners and all. */
struct Pane {
    static constexpr int kAcross = 10, kCorner = 6, kRows = 2 * kCorner + 3, kAll = (kAcross + 1) * kRows;
    float x[kAll], y[kAll];      /* -1..1 of its half width; 0..1 from its top */
};

/* dome: 0 a card with rounded corners .. 1 its upper ones so round that it is a bell. */
Pane pane(float w, float h, float radius, float dome)
{
    Pane p;
    const float r = std::min(radius, std::min(w, h) / 2), rx = r + (0.48f * w - r) * dome, ry = r + (0.60f * h - r) * dome;
    float ys[Pane::kRows];
    for (int j = 0; j < Pane::kCorner; j++) {
        const float down = 1 - std::cos(kPi / 2 * (float)j / Pane::kCorner);
        ys[j] = ry * down, ys[Pane::kRows - 1 - j] = h - r * down;
    }
    for (int j = 0; j < 3; j++)
        ys[Pane::kCorner + j] = ry + (h - r - ry) * (float)j / 2;
    for (int j = 0; j < Pane::kRows; j++) {
        const bool upper = ys[j] < ry;
        const float in = upper ? (ry - ys[j]) / ry : std::max(0.f, r - (h - ys[j])) / std::max(r, 1e-3f);
        const float cut = (upper ? rx : r) * (1 - std::sqrt(std::max(0.f, 1 - in * in)));
        for (int i = 0; i <= Pane::kAcross; i++) {
            const int k = j * (Pane::kAcross + 1) + i;
            p.x[k] = (2 * (float)i / Pane::kAcross - 1) * (1 - 2 * cut / w);
            p.y[k] = ys[j] / h;
        }
    }
    return p;
}

} // namespace

void Stage::draw_card(const Card &c, float opacity) const
{
    const float e = smoothstep(c.off), a = opacity * (c.home ? 1 + (c.faint * here - 1) * e : c.faint * here * e);
    if (a <= 0.004f)
        return;
    const float w0 = c.pic.r.w / view.size, h0 = c.pic.r.h / view.size;
    const float w = c.home ? w0 + (c.w - w0) * e : c.w, h = c.home ? h0 + (c.h - h0) * e : c.h;
    const Vec home = from_screen(c.pic.r.x + c.pic.r.w / 2, c.pic.r.y + c.pic.r.h / 2), at = c.home ? jelly::mix(home, c.at, e) : c.at;
    const float k = c.home ? e : 1, light = 1 + (c.light - 1) * k, bend = c.bend * k * (0.55f + 0.75f * c.squeeze);
    const float yaw = std::remainder(c.yaw, 2 * kPi) * k, cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(c.pitch * k), sp = std::sin(c.pitch * k), cr = std::cos(c.roll * k), sr = std::sin(c.roll * k);
    /* its own right, up and front, as the viewer has them */
    const auto turned = [&](Vec v) {
        const float x = v.x * cr - v.y * sr, y0 = v.x * sr + v.y * cr, y = y0 * cp - v.z * sp, z = y0 * sp + v.z * cp;
        return Vec{x * cy + z * sy, y, z * cy - x * sy};
    };
    Vec ax = turned({1, 0, 0}), ay = turned({0, 1, 0}), az = turned({0, 0, 1});
    if (c.held > 0 && k > 0) {      /* the way of what it is in */
        const float part = smoothstep(c.held) * k;
        ax = jelly::unit(jelly::mix(ax, c.along, part));
        ay = jelly::mix(ay, c.upright, part);
        ay = jelly::unit(ay - ax * jelly::dot(ax, ay));
        az = jelly::cross(ax, ay);
    }
    const float square = c.pic.r.w > 0 ? c.pic.radius / c.pic.r.w * w : 0.06f * w, radius = square + (std::min(w, h) / 2 - square) * c.disc * k;
    const float dome = smoothstep(c.bend) * k;
    const Pane p = pane(w, h, radius, dome);
    const gfx::Texture *t = c.gold >= 0 || c.pic.url.empty() ? nullptr : art::get(c.pic.url, c.pic.max_w, c.pic.max_h);
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
    if (t && gfx::texture_width(t) > 0 && gfx::texture_height(t) > 0) {      /* as gfx::image crops it */
        const float ia = (float)gfx::texture_width(t) / (float)gfx::texture_height(t), ra = w / h;
        if (ia > ra)
            u0 = (1 - ra / ia) / 2, u1 = 1 - u0;
        else
            v0 = (1 - ia / ra) / 2 * (1 - 0.9f * dome), v1 = v0 + ia / ra;       /* on a bell the upper part of it */
    }
    const bool front = az.z > 0;
    /* a place on it: x across, -1..1, y from its top, 0..1 */
    const auto on_it = [&](float x, float y) {
        const float b = bend * x, drop = bend > 0.01f ? w / 2 * (1 - std::cos(b)) / bend : 0;
        const Vec own{bend > 0.01f ? w / 2 * std::sin(b) / bend : w / 2 * x, h * (0.5f - y) - 0.8f * drop, -0.5f * drop};
        return view(at + view.room(ax * own.x + ay * own.y + az * own.z));
    };
    gfx::Placed q[Pane::kAll];
    gfx::Tinted gloss[Pane::kAll];
    const auto shade = [&](float l) { return alpha(0xff000000u | (uint32_t)((int)(255 * clamp01(l + 0.25f * c.lit) + 0.5f) * 0x010101), a); };
    const uint32_t seen = shade(light);
    for (int i = 0; i < Pane::kAll; i++) {
        const float x = p.x[i], b = bend * x, drop = bend > 0.01f ? w / 2 * (1 - std::cos(b)) / bend : 0;
        const float lobe = dome > 0 && p.y[i] > 0.9f ? 0.07f * h * dome * std::fabs(std::sin(2.5f * kPi * (x + 1))) : 0;
        const Vec own{bend > 0.01f ? w / 2 * std::sin(b) / bend : w / 2 * x, h * (0.5f - p.y[i]) - 0.8f * drop - lobe, -0.5f * drop};
        const gfx::Point on = view(at + view.room(ax * own.x + ay * own.y + az * own.z));
        const float torch_ = torch.strength > 0 ? torch_at(on) : 0;
        q[i] = {on.x, on.y, u0 + (u1 - u0) * (x + 1) / 2, v0 + (v1 - v0) * p.y[i], torch_ > 0 ? shade(light + torch_ * k) : seen};
        /* what it mirrors goes over it as it turns */
        const float s = 0.55f * x + (p.y[i] - 0.5f) * h / w + 2.3f * yaw - 1.2f * c.pitch * k + 0.35f, band = std::exp(-s * s * 9);
        gloss[i] = {on.x, on.y, front ? alpha(0xffffffffu, a * k * (0.03f * std::min(1.f, 6 * light) + 0.17f * band * std::min(1.f, light + torch_)) + 0.30f * c.lit * a) : alpha(kRed, a * (0.10f + 0.12f * band))};
    }
    uint16_t tri[6 * Pane::kAcross * (Pane::kRows - 1)];
    int m = 0;
    for (int j = 0; j + 1 < Pane::kRows; j++)
        for (int i = 0; i < Pane::kAcross; i++) {
            const int o = j * (Pane::kAcross + 1) + i, n = o + Pane::kAcross + 1;
            const auto add = [&](int x, int y, int z) {
                const float way = (q[y].x - q[x].x) * (q[z].y - q[x].y) - (q[y].y - q[x].y) * (q[z].x - q[x].x);
                tri[m++] = (uint16_t)x, tri[m++] = (uint16_t)(way >= 0 ? y : z), tri[m++] = (uint16_t)(way >= 0 ? z : y);
            };
            add(o, o + 1, n);
            add(o + 1, n + 1, n);
        }
    if (c.gold >= 0) {          /* a ticket: gold leaf is laid over plain card, from its left */
        gfx::Tinted leaf[Pane::kAll];
        const auto gilt = [&](float x) { return smoothstep((c.gold * 2.9f - 1.45f - x) / 0.32f); };
        const float bright = 0.42f + 0.58f * clamp01(light);
        gfx::push_plain();
        for (int i = 0; i < Pane::kAll; i++) {
            const float g = gilt(p.x[i]), sheen = std::exp(-4 * (p.x[i] * 0.6f + p.y[i] - 0.6f + 1.8f * yaw) * (p.x[i] * 0.6f + p.y[i] - 0.6f + 1.8f * yaw));
            uint32_t col = gfx::mesh_mix(0xff4d1826u, gfx::mesh_mix(0xffb9822au, 0xfffbdf8eu, 0.30f + 0.45f * sheen), g);
            col = gfx::mesh_mix(0xff14040au, col, front ? bright : 0.5f * bright);
            leaf[i] = {q[i].x, q[i].y, alpha(gfx::mesh_mix(col, 0xfffffbe8u, 0.6f * c.lit), a)};
        }
        gfx::surface(leaf, Pane::kAll, tri, m);
        if (front) {            /* what is printed on it: a line round it, where it is torn off, a seal */
            const float g = c.gold, thin = std::max(1.f, 0.24f * view.near(at));
            const uint32_t ink = alpha(gfx::mesh_mix(0xffa06a4cu, 0xff43170fu, g), 0.85f * a);
            gfx::Inked line[12];
            const auto across = [&](float x0, float y0, float x1, float y1) {
                for (int i = 0; i < 12; i++) {
                    const gfx::Point e = on_it(x0 + (x1 - x0) * (float)i / 11, y0 + (y1 - y0) * (float)i / 11);
                    line[i] = {e.x, e.y, thin, ink};
                }
                gfx::line(line, 12);
            };
            across(-0.90f, 0.14f, 0.90f, 0.14f), across(-0.90f, 0.86f, 0.90f, 0.86f), across(-0.90f, 0.14f, -0.90f, 0.86f), across(0.90f, 0.14f, 0.90f, 0.86f);
            for (int i = 0; i < 7; i++) {
                const gfx::Point e = on_it(-0.36f, 0.08f + 0.14f * (float)i);
                gfx::fill({e.x - 1.1f * thin, e.y - 1.1f * thin, 2.2f * thin, 2.2f * thin}, ink, 1.1f * thin);
            }
            gfx::Inked seal[20];
            for (int k = 0; k < 2; k++) {
                for (int i = 0; i < 20; i++) {
                    const float r = (k ? 0.13f : 0.25f) * (1 + (k ? 0.18f * std::cos(4 * 2 * kPi * (float)i / 20) : 0)), v = 2 * kPi * (float)i / 20;
                    const gfx::Point e = on_it(-0.63f + 2 * r * h / w * std::cos(v), 0.5f + r * std::sin(v));
                    seal[i] = {e.x, e.y, thin, ink};
                }
                gfx::line(seal, 20, true);
            }
            for (int k = 0; k < 2; k++) {       /* two lines of print, as far as one can read it from here */
                for (int i = 0; i < 12; i++) {
                    const gfx::Point e = on_it(-0.20f + 0.98f * (float)i / 11, k ? 0.64f : 0.38f);
                    line[i] = {e.x, e.y, 0.15f * h * view.near(at), alpha(ink, 0.92f)};
                }
                gfx::line(line, 12);
            }
        }
        gfx::pop_plain();
    } else if (front && t) {
        gfx::picture(t, q, Pane::kAll, tri, m);
    } else {                    /* its back, or nothing on it yet: dark glass */
        gfx::Tinted dark[Pane::kAll];
        for (int i = 0; i < Pane::kAll; i++)
            dark[i] = {q[i].x, q[i].y, alpha(0xff12060au, 0.94f * a)};
        gfx::surface(dark, Pane::kAll, tri, m);
    }
    if (k > 0)
        gfx::surface(gloss, Pane::kAll, tri, m);
    /* and its edge */
    gfx::Inked edge[2 * (Pane::kAcross + Pane::kRows)];
    int n = 0;
    const uint32_t c0 = alpha(gfx::mesh_mix(kRed, kBone, front ? 0.55f : 0.1f), a * k * (0.25f + 0.45f * light + 0.5f * c.lit));
    const auto put = [&](int i) {
        const gfx::Point on{q[i].x, q[i].y};
        const uint32_t dark = torch.strength > 0 ? alpha(gfx::mesh_mix(kRed, kBone, front ? 0.55f : 0.1f), a * k * (0.13f + 0.75f * torch_at(on) + 0.5f * c.lit)) : c0;
        edge[n++] = {on.x, on.y, 1.7f, dark};
    };
    for (int i = 0; i <= Pane::kAcross; i++)
        put(i);
    for (int j = 1; j < Pane::kRows; j++)
        put(j * (Pane::kAcross + 1) + Pane::kAcross);
    for (int i = Pane::kAcross - 1; i >= 0; i--)
        put((Pane::kRows - 1) * (Pane::kAcross + 1) + i);
    for (int j = Pane::kRows - 2; j > 0; j--)
        put(j * (Pane::kAcross + 1));
    if (k > 0.01f) {
        if (c.lit > 0.02f) {
            gfx::Inked soft[2 * (Pane::kAcross + Pane::kRows)];
            for (int i = 0; i < n; i++)
                soft[i] = {edge[i].x, edge[i].y, 26, alpha(kCore, 0.5f * c.lit * a)};
            gfx::line(soft, n, true, true);
        }
        gfx::line(edge, n, true);
    }
}

float Stage::torch_at(gfx::Point p) const
{
    const float x = p.x - torch.from.x, y = p.y - torch.from.y, along = x * torch.way.x + y * torch.way.y;
    if (along <= 0 || along >= torch.far)
        return 0;
    const float wide = 26 + torch.open * along, off = std::fabs(y * torch.way.x - x * torch.way.y) / wide;
    return torch.strength * here * (1 - smoothstep((off - 0.62f) / 0.48f)) * (1 - smoothstep((along / torch.far - 0.55f) / 0.45f)) * smoothstep(along / 60);
}

void Stage::draw_cards(bool before) const
{
    std::vector<std::pair<float, const Card *>> order;
    const float it = how_near(jelly.at());
    for (const Card &c : cards) {
        const float d = how_near(c.at);
        if (((c.off < 1 && c.home ? d * smoothstep(c.off) + 4 : d) > it) == before)
            order.emplace_back(d, &c);
    }
    std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &o : order)
        draw_card(*o.second);
}

} // namespace adrift
} // namespace ui
