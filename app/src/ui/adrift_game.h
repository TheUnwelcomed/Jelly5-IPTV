/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_ADRIFT_V1: the game the jellyfish plays when nobody is looking, and whoever comes by may
 * (ui/adrift_arcade.cpp draws it). One of its own kind goes with the current: a beat lifts it,
 * between them it sinks. There is coral from below and from above with a way through, light to eat
 * on the way, and now and then a disc. Its measures are its pixels.
 *
 * JELLY5_FRIENDS_V1: and in some games, late, and never where it is safe, something of gold goes by.
 * Whoever has it has to carry it on past some more corals, and it is heavy.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ui {
namespace adrift {

class DriftGame {
public:
    static constexpr float kWide = 128, kHigh = 72, kFloor = 67;   /* the field; and where the sand is */
    static constexpr float kAt = 30;                   /* where across it the jellyfish is */
    static constexpr float kReef = 11, kEvery = 45;    /* how wide a coral is, and how far it is to the next */
    static constexpr float kSink = 80, kLift = 33, kFastest = 36;

    struct Reef {
        float x, gap, open;     /* its middle; the way through: its middle, and how high it is */
        uint32_t own;
        bool past;
    };
    struct Bite {
        float x, y;
        bool disc, eaten;
    };

    /* What there is of the gold. */
    enum Gold { NoGold, Drifts, Carried, Won, Lost };
    static constexpr int kCarry = 8;                   /* so many corals on */

    /* gold: it comes after so many corals; below 0: not in this game. */
    void start(uint32_t seed, int gold = -1)
    {
        m_gold_after = gold, m_gold = NoGold, m_gold_left = 0;
        m_seed = seed | 1;
        m_reefs.clear();
        m_bites.clear();
        m_y = 30, m_speed = 0, m_since = 1, m_far = 0, m_over = 0, m_dreams = 0, m_score = 0, m_past = 0, m_ate = 0;
        m_out = false;
        more(kWide + 26);
    }

    void beat()
    {
        if (!m_out)
            m_speed = -kLift, m_since = 0;
    }

    void step(float dt)
    {
        dt = std::max(0.f, std::min(dt, 0.1f));
        if (m_out) {
            m_over += dt;
            return;
        }
        const int n = std::max(1, (int)std::ceil(dt * 120));
        for (int i = 0; i < n && !m_out; i++)
            small_step(dt / (float)n);
    }

    /* As the jellyfish plays: well, but not always with its mind on it. */
    bool it_would_beat()
    {
        if (m_out || m_since < 0.15f || m_dreams > 0)
            return false;
        float want = 0.5f * kHigh, way = 1e9f;
        for (const Reef &r : m_reefs)
            if (r.x + kReef / 2 + 4 > kAt) {
                want = r.gap + 3.4f, way = r.x - kAt;
                break;
            }
        /* the way through first, where it is high up or far down; else what lies about */
        const float there = std::max(0.f, way - 9) / pace(), up = m_y - want, needs = up > 0 ? up / 22 : -up / 27;
        if (way > 25 && needs < there - 0.25f)
            for (const Bite &b : m_bites)
                if (!b.eaten && b.x > kAt + 1 && b.x < kAt + way - 9) {
                    want = b.y + 2.5f;
                    break;
                }
        return m_y + m_speed * 0.09f > want;
    }

    float y() const { return m_y; }
    float speed() const { return m_speed; }
    float since() const { return m_since; }            /* seconds since its last beat */
    float far() const { return m_far; }                /* how far it has come */
    bool out() const { return m_out; }                 /* it is over, */
    float over() const { return m_over; }              /* so long ago */
    int score() const { return m_score; }
    int past() const { return m_past; }                /* corals */
    int ate() const { return m_ate; }                  /* counts what it eats: a small flash for each */
    Gold gold() const { return m_gold; }
    float gold_x() const { return m_gold_x; }
    float gold_y() const { return m_gold_y; }
    int gold_left() const { return m_gold_left; }      /* carried: corals still to go */
    const std::vector<Reef> &reefs() const { return m_reefs; }
    const std::vector<Bite> &bites() const { return m_bites; }

private:
    float pace() const { return 25 + 15 * (1 - std::exp(-(float)m_past / 26)); }       /* pixels a second */
    float chance()
    {
        m_seed ^= m_seed << 13;
        m_seed ^= m_seed >> 17;
        m_seed ^= m_seed << 5;
        return (float)(m_seed >> 8) / 16777216.f;
    }
    float between(float a, float b) { return a + (b - a) * chance(); }

    void more(float x)
    {
        const float grown = 1 - std::exp(-(float)m_past / 28), open = 27.5f - 8 * grown;
        const float last = m_reefs.empty() ? 33.f : m_reefs.back().gap, from = m_reefs.empty() ? kAt + 20 : m_reefs.back().x + 11;
        const float gap = std::max(open / 2 + 9.5f, std::min(kFloor - open / 2 - 4, last + (21 - 6 * grown) * between(-1, 1)));
        /* what there is to eat lies on the way from one to the other */
        const int bites = m_reefs.empty() ? 4 : 2;
        for (int i = 0; i < bites; i++) {
            const float t = ((float)i + 0.8f) / ((float)bites + 0.6f);
            m_bites.push_back({from + (x - 11 - from) * t, last + (gap - last) * t, false, false});
        }
        if (!m_reefs.empty() && chance() < 0.17f)
            m_bites.push_back({x + kEvery / 2, gap < 34 ? gap + between(15, 20) : gap - between(15, 20), true, false});
        m_reefs.push_back({x, gap, open, m_seed, false});
        /* half way between two corals, and off the way from the one to the other: as far as it can be had */
        if (m_gold_after >= 0 && m_gold == NoGold && m_past >= m_gold_after) {
            const float mid = (last + gap) / 2, off = between(10, 13.5f), side = mid < 27 ? 1.f : mid > 50 ? -1.f : gap > last ? -1.f : 1.f;
            m_gold = Drifts;
            m_gold_x = x - kEvery / 2;
            m_gold_y = std::max(14.f, std::min(kFloor - 6, mid + side * off));
        }
    }

    void small_step(float dt)
    {
        const float pace = this->pace();
        m_since += dt;
        m_dreams = std::max(0.f, m_dreams - dt);
        m_speed = std::min(kFastest, m_speed + kSink * (m_gold == Carried ? 1.22f : 1.f) * dt);       /* (it is heavy) */
        m_y += m_speed * dt;
        if (m_y < 11)            /* (over that is the score) */
            m_y = 11, m_speed = std::max(m_speed, 0.f);
        m_far += pace * dt;
        for (Reef &r : m_reefs) {
            r.x -= pace * dt;
            if (!r.past && r.x + kReef / 2 < kAt - 4) {
                r.past = true;
                m_past++;
                m_score += 50;
                if (m_gold == Carried && --m_gold_left <= 0)
                    m_gold = Won, m_score += 1000;
                if (chance() < std::min(0.10f, 0.012f + 0.0012f * (float)m_past))
                    m_dreams = between(0.45f, 0.85f);
            }
            if (std::fabs(r.x - kAt) < kReef / 2 + 2.6f && std::fabs(m_y - r.gap) > r.open / 2 - 2.6f)
                m_out = true;
        }
        for (Bite &b : m_bites) {
            b.x -= pace * dt;
            const float reach = b.disc ? 7.f : 5.5f;
            if (!b.eaten && std::fabs(b.x - kAt) < reach && std::fabs(b.y - m_y) < reach) {
                b.eaten = true;
                m_ate++;
                m_score += b.disc ? 100 : 10;
            }
        }
        if (m_gold == Drifts) {
            m_gold_x -= (pace + 5) * dt;
            m_gold_y += (5 * std::sin(m_far * 0.11f)) * dt;
            if (std::fabs(m_gold_x - kAt) < 6.2f && std::fabs(m_gold_y - m_y) < 5.6f)
                m_gold = Carried, m_gold_left = kCarry;
            else if (m_gold_x < -8)
                m_gold = Lost;
        }
        if (m_y > kFloor - 3)
            m_out = true;
        if (m_out && m_gold == Carried)
            m_gold = Lost;
        m_reefs.erase(std::remove_if(m_reefs.begin(), m_reefs.end(), [](const Reef &r) { return r.x < -kReef; }), m_reefs.end());
        m_bites.erase(std::remove_if(m_bites.begin(), m_bites.end(), [](const Bite &b) { return b.x < -6 || b.eaten; }), m_bites.end());
        if (m_reefs.empty() || m_reefs.back().x < kWide + 34 - kEvery)
            more((m_reefs.empty() ? kWide + 34 - kEvery : m_reefs.back().x) + kEvery);
    }

    uint32_t m_seed = 1;
    std::vector<Reef> m_reefs;
    std::vector<Bite> m_bites;
    float m_y = 30, m_speed = 0, m_since = 1, m_far = 0, m_over = 0, m_dreams = 0;
    int m_score = 0, m_past = 0, m_ate = 0;
    bool m_out = true;
    Gold m_gold = NoGold;
    int m_gold_after = -1, m_gold_left = 0;
    float m_gold_x = 0, m_gold_y = 0;
};

} // namespace adrift
} // namespace ui
