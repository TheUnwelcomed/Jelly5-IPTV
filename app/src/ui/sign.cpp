/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_THEMES_V1: sign.h has what this is.
 */
#include "ui/sign.h"
#include "ui/anim.h"
#include "ui/jelly_draw.h"
#include "ui/screen.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ui {

using gfx::Inked;
using gfx::Point;
using jelly::clamp01;
using jelly::kPi;

namespace {

/* Points on a grid, "xy" each, a comma where the hand is lifted. A to Z are the design's own. */
const char *strokes_of(char c)
{
    static const char *const kLetters[26] = {
        "06 01 10 30 41 46,03 43", "00 30 41 42 33 03,33 44 45 36 06 00", "41 30 10 01 05 16 36 45", "00 30 41 45 36 06 00",
        "40 10 01 05 16 46,03 33", "40 10 01 06,03 33", "41 30 10 01 05 16 36 45 43 23", "00 06,40 46,03 43", "00 20,10 16,06 26",
        "40 45 36 16 05", "00 06,03 13 40,13 46", "00 05 16 46", "06 01 10 21 24,21 30 41 46", "06 00 46 40",
        "10 30 41 45 36 16 05 01 10", "06 00 30 41 42 33 03", "10 30 41 45 36 16 05 01 10,24 46", "06 00 30 41 42 33 03,23 46",
        "41 30 10 01 02 13 33 44 45 36 16 05", "00 40,20 26", "00 05 16 36 45 40", "00 03 26 43 40", "00 05 16 25 22,25 36 45 40",
        "00 46,40 06", "00 01 23 41 40,23 26", "00 40 41 05 06 46"};
    static const char *const kDigits[10] = {
        "10 30 41 45 36 16 05 01 10,14 32", "01 10 16,06 26", "01 10 30 41 42 05 06 46", "01 10 30 41 42 33 44 45 36 16 05,23 33",
        "30 04 44,30 36", "40 00 03 33 44 45 36 16 05", "41 30 10 01 05 16 36 45 44 33 03", "00 40 41 23 26",
        "10 30 41 42 33 13 02 01 10,13 04 05 16 36 45 44 33", "43 13 02 01 10 30 41 45 36 16 05"};
    if (c >= 'A' && c <= 'Z')
        return kLetters[c - 'A'];
    if (c >= '0' && c <= '9')
        return kDigits[c - '0'];
    switch (c) {
    case '-': return "03 23";
    case '.': return "05 06";
    case '!': return "00 04,06 06";
    case '?': return "01 10 30 41 42 23 24,26 26";
    case '&': return "46 11 10 20 21 04 05 16 26 44";
    case '+': return "03 43,21 25";
    case '\'': return "00 01";
    default: return "";
    }
}

float noise(float y)
{
    y = std::sin(y * 127.1f) * 43758.5453f;
    return y - std::floor(y);
}

constexpr float kGap = 1.8f, kSpace = 2.6f;

} // namespace

std::string Sign::readable(const std::string &text)
{
    /* the letters of Latin-1's and Latin Extended-A's accents, by the second byte */
    static const char kC3[] = "AAAAAAACEEEEIIIIDNOOOOO OUUUUY SAAAAAAACEEEEIIIIDNOOOOO OUUUUY Y";
    std::string out;
    for (size_t i = 0; i < text.size() && out.size() < (size_t)kMost; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c == 0xC3 && i + 1 < text.size() && ((unsigned char)text[i + 1] & 0xC0) == 0x80)
            c = (unsigned char)kC3[(unsigned char)text[++i] & 63];
        else if (c == 0xE2 && i + 2 < text.size() && (unsigned char)text[i + 1] == 0x80 && (unsigned char)text[i + 2] == 0x99)
            c = '\'', i += 2;           /* a typographic apostrophe */
        if (c >= 'a' && c <= 'z')
            c = (unsigned char)(c - 'a' + 'A');
        if (c == ' ' ? !out.empty() && out.back() != ' ' : c < 0x80 && *strokes_of((char)c))
            out += (char)c;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

std::vector<std::vector<Point>> Sign::strokes(char c, float *wide)
{
    std::vector<std::vector<Point>> out(1);
    *wide = 0;
    for (const char *p = strokes_of(c); *p;) {
        if (*p == ',') {
            out.emplace_back();
            p++;
        } else if (*p == ' ') {
            p++;
        } else {
            out.back().push_back({(float)(p[0] - '0'), (float)(p[1] - '0')});
            *wide = std::max(*wide, out.back().back().x);
            p += 2;
        }
    }
    return out;
}

void Sign::says(const std::string &text)
{
    const std::string t = readable(text);
    if (t == m_text)
        return;
    m_text = t;
    m_letters.clear();
    m_unit = 0;
    m_dots = 0;
    float x = 0;
    for (const char c : t) {
        if (c == ' ') {
            x += kSpace;
            continue;
        }
        m_letters.emplace_back();
        Letter &l = m_letters.back();
        l.x = x;
        l.strokes = strokes(c, &l.wide);
        for (auto &s : l.strokes)
            if (s.size() == 2 && s[0].x == s[1].x && s[0].y == s[1].y)
                s[0].y -= 0.02f;         /* a dot */
        x += l.wide + kGap;
    }
    m_wide = std::max(0.f, x - kGap);
}

float Sign::width(float height) const { return m_wide * height / 6; }

Point Sign::seat(int letter, float x, float top, float height) const
{
    if (m_letters.empty())
        return {x, top};
    const Letter &l = m_letters[(size_t)std::max(0, std::min(letter, (int)m_letters.size() - 1))];
    return {x + (l.x + l.wide / 2) * height / 6, top};
}

/* --- neon --------------------------------------------------------------------------------------- */

void Sign::make_tubes(float unit, const Look &look)
{
    const uint32_t key = look.color * 31 + look.core * 7 + look.off;
    if (unit == m_unit && key == m_for && !m_letters.empty() && m_letters[0].dark.good())
        return;
    m_unit = unit;
    m_for = key;
    const float line = std::max(1.4f, unit * 0.46f);
    for (Letter &l : m_letters) {
        l.dark.clear();
        l.glow.clear();
        l.core.clear();
        const auto stroke = [&](gfx::Drawing &d, float width, uint32_t c) {
            for (const auto &s : l.strokes) {
                Inked p[64];
                int n = 0;
                for (size_t i = 0; i < s.size() && n < 60; i++) {
                    const Point q{(l.x + s[i].x) * unit, s[i].y * unit};
                    if (i > 0 && i + 1 < s.size()) {     /* a bent tube has no corners */
                        const Point a{(l.x + s[i - 1].x) * unit, s[i - 1].y * unit}, b{(l.x + s[i + 1].x) * unit, s[i + 1].y * unit};
                        const float la = std::hypot(a.x - q.x, a.y - q.y), lb = std::hypot(b.x - q.x, b.y - q.y), r = std::min(0.42f * unit, 0.45f * std::min(la, lb));
                        const Point from{q.x + (a.x - q.x) * r / la, q.y + (a.y - q.y) * r / la}, to{q.x + (b.x - q.x) * r / lb, q.y + (b.y - q.y) * r / lb};
                        for (int k = 0; k < 4; k++) {
                            const float t = (float)k / 3, u = 1 - t;
                            p[n++] = {from.x * u * u + 2 * q.x * u * t + to.x * t * t, from.y * u * u + 2 * q.y * u * t + to.y * t * t, width, c};
                        }
                    } else {
                        p[n++] = {q.x, q.y, width, c};
                    }
                }
                if (n > 1)
                    d.line(p, n);
                for (const Point &e : {s.front(), s.back()}) {      /* its ends are round */
                    Point ring[9];
                    const Point m{(l.x + e.x) * unit, e.y * unit};
                    for (int k = 0; k < 9; k++)
                        ring[k] = {m.x + width / 2 * std::cos(2 * kPi * (float)k / 9), m.y + width / 2 * std::sin(2 * kPi * (float)k / 9)};
                    d.shape(ring, 9, m, c, c);
                }
            }
        };
        stroke(l.dark, line * 1.7f, alpha(0xff000000u, 0.55f));
        stroke(l.dark, line * 1.05f, look.off);
        stroke(l.core, line * 1.25f, look.color);
        stroke(l.core, line * 0.72f, look.core);
        /* the light about it: by how far each place is from the nearest tube */
        constexpr float kCell = 0.42f, kOut = 3.4f;
        const int nx = (int)std::ceil((l.wide + 2 * kOut) / kCell), ny = (int)std::ceil((6 + 2 * kOut) / kCell);
        std::vector<gfx::Tinted> v;
        std::vector<uint16_t> t;
        for (int y = 0; y <= ny; y++)
            for (int x = 0; x <= nx; x++) {
                const Point q{(float)x * kCell - kOut, (float)y * kCell - kOut};
                float d = 99;
                for (const auto &s : l.strokes)
                    for (size_t i = 0; i + 1 < s.size(); i++) {
                        const Point a = s[i], b{s[i + 1].x - a.x, s[i + 1].y - a.y};
                        const float k = clamp01(((q.x - a.x) * b.x + (q.y - a.y) * b.y) / std::max(1e-4f, b.x * b.x + b.y * b.y));
                        d = std::min(d, std::hypot(q.x - a.x - b.x * k, q.y - a.y - b.y * k));
                    }
                const float edge = smoothstep((kOut - d) / 1.2f);
                v.push_back({(l.x + q.x) * unit, q.y * unit, alpha(look.color, (0.50f * std::exp(-d * d / 0.42f) + 0.34f * std::exp(-d / 0.85f)) * edge)});
                if (x < nx && y < ny) {
                    const uint16_t o = (uint16_t)(y * (nx + 1) + x), w = (uint16_t)(nx + 1);
                    for (const int e : {0, 1, (int)w, 1, (int)w + 1, (int)w})
                        t.push_back((uint16_t)(o + e));
                }
            }
        l.glow.surface(v.data(), (int)v.size(), t.data(), (int)t.size());
    }
}

/* How much of a letter's light is on: it comes on from the middle outwards, trying, then breathes with
 * the jellyfish; now and then one tube is not quite well; and all go when the server is away. */
float Sign::power(int i, const Look &look, double now, double since, float breath) const
{
    const float mid = 0.5f * (float)(m_letters.size() - 1), late = 0.25f + std::fabs((float)i - mid) * 0.085f + noise((float)i * 5.1f) * 0.3f;
    const float on = (float)since - late;
    float a = on < 0 ? 0 : on < 0.62f ? (noise(std::floor(on * 24) + (float)i * 9) > 0.55f - on * 0.5f ? 0.95f : 0.06f) : 1;
    const double round = now / 11, at = (round - std::floor(round)) * 11;
    if ((int)(noise((float)std::fmod(std::floor(round), 9973.0) * 3.3f) * (float)m_letters.size()) == i && at > 6 && at < 6.9)
        a *= noise((float)std::fmod(std::floor(now * 19), 9973.0) + (float)i) > 0.5f ? 1.f : 0.25f;
    if (look.ill)
        a *= noise((float)std::fmod(std::floor(now * 26), 9973.0) + (float)i * 3) > 0.93f ? 0.7f : 0.03f;
    const float w = std::max(0.f, std::sin((breath - 0.46f - std::fabs((float)i - mid) * 0.018f) * 2 * kPi));
    return a * (0.86f + 0.14f * w * w) * look.lit;
}

void Sign::draw(float x, float top, float height, const Look &look, double now, double since, float breath, float opacity)
{
    const float unit = height / 6;
    if (m_letters.empty() || opacity <= 0.01f)
        return;
    if (look.style == Tubes) {
        make_tubes(unit, look);
        for (const Letter &l : m_letters)
            l.dark.draw(x, top, opacity);
        gfx::push_light();
        for (size_t i = 0; i < m_letters.size(); i++)
            m_letters[i].glow.draw(x, top, opacity * power((int)i, look, now, since, breath));
        gfx::pop_light();
        for (size_t i = 0; i < m_letters.size(); i++)
            m_letters[i].core.draw(x, top, opacity * power((int)i, look, now, since, breath));
        return;
    }
    /* the others are made of dots, evenly along the strokes */
    if (!m_dots || m_dots_for != look.style) {
        m_dots = 0;
        m_dots_for = look.style;
        const float each = look.style == Bulbs ? 1.0f : look.style == Pixels ? 1.0f : 0.42f;
        for (Letter &l : m_letters) {
            l.dots.clear();
            l.first = m_dots;
            for (const auto &s : l.strokes)
                for (size_t i = 0; i + 1 < s.size(); i++) {
                    const float len = look.style == Pixels ? std::max(std::fabs(s[i + 1].x - s[i].x), std::fabs(s[i + 1].y - s[i].y)) : std::hypot(s[i + 1].x - s[i].x, s[i + 1].y - s[i].y);
                    const int n = std::max(1, (int)std::lround(len / each));
                    for (int k = 0; k <= n; k++) {
                        Point q{l.x + s[i].x + (s[i + 1].x - s[i].x) * (float)k / (float)n, s[i].y + (s[i + 1].y - s[i].y) * (float)k / (float)n};
                        if (look.style == Pixels)
                            q = {l.x + std::round(q.x - l.x), std::round(q.y)};
                        const bool had = std::any_of(l.dots.begin(), l.dots.end(), [&](const Point &o) { return std::hypot(o.x - q.x, o.y - q.y) < 0.6f * each; });
                        if (!had)
                            l.dots.push_back(q);
                    }
                }
            m_dots += (int)l.dots.size();
        }
    }
    gfx::Drawing &d = m_live, &light = m_live_light;
    d.clear();
    light.clear();
    const float ill = look.ill ? noise((float)std::fmod(std::floor(now * 20), 9973.0)) > 0.9f ? 0.5f : 0.05f : 1.f;
    for (const Letter &l : m_letters)
        for (size_t k = 0; k < l.dots.size(); k++) {
            const int i = l.first + (int)k;
            const Point q{x + l.dots[k].x * unit, top + l.dots[k].y * unit};
            if (look.style == Bulbs) {
                /* on, one after another; then every third brighter in its turn, running along */
                const float on = clamp01(((float)since - 0.2f - 1.1f * (float)i / (float)m_dots) * 8) * look.lit * ill;
                const float run = 0.5f + 0.5f * std::cos(2 * kPi * ((float)std::fmod(now * 0.9, 1.0) - (float)i / 3));
                const float a = on * (0.55f + 0.45f * run * run), r = 0.36f * unit;
                Point ring[8];
                for (int e = 0; e < 8; e++)
                    ring[e] = {q.x + r * std::cos(kPi * (float)e / 4), q.y + r * std::sin(kPi * (float)e / 4)};
                d.shape(ring, 8, q, look.off, look.off);
                if (a > 0.02f) {
                    d.shape(ring, 8, q, alpha(look.core, a), alpha(look.color, a));
                    light.glow(q, 1.9f * unit, 1.9f * unit, alpha(look.color, 0.42f * a));
                }
            } else if (look.style == Pixels) {
                const float on = (float)since > 0.15f + 0.02f * (float)((i * 7) % m_dots) ? 1.f : 0.f;
                const float a = on * look.lit * ill, r = 0.41f * unit, scan = 0.90f + 0.10f * std::sin((float)now * 7 + l.dots[k].y * 1.3f);
                const gfx::Tinted p[4] = {{q.x - r, q.y - r, alpha(look.core, a * scan)}, {q.x + r, q.y - r, alpha(look.core, a * scan)}, {q.x + r, q.y + r, alpha(look.color, a * scan)}, {q.x - r, q.y + r, alpha(look.color, a * scan)}};
                static const uint16_t t[6] = {0, 1, 2, 0, 2, 3};
                d.surface(p, 4, t, 6);
                light.glow(q, 1.5f * unit, 1.5f * unit, alpha(look.color, 0.22f * a));
            } else {
                /* from all over the dark, each at its own pace; and never quite still */
                const float own = noise((float)i * 1.7f), come = smoothstep(clamp01(((float)since - 1.2f * own) / 2.6f)) * (look.ill ? 0.35f : 1.f);
                const float w = 2 * kPi * noise((float)i * 3.1f), far = (1 - come) * (6 + 14 * noise((float)i * 5.3f)) * unit;
                const Point p{q.x + far * std::cos(w) + 0.11f * unit * jelly::drift(now * 0.5, 4000 + (uint32_t)i), q.y + far * std::sin(w) + 0.11f * unit * jelly::drift(now * 0.45, 5000 + (uint32_t)i)};
                const float tw = 0.62f + 0.38f * jelly::drift(now * 1.3, 6000 + (uint32_t)i), a = clamp01((0.25f + 0.75f * come) * (0.55f + 0.55f * tw)) * (0.35f + 0.65f * look.lit);
                light.glow(p, 0.75f * unit, 0.75f * unit, alpha(look.color, 0.55f * a));
                light.glow(p, 0.27f * unit, 0.27f * unit, alpha(look.core, a));
            }
        }
    d.draw(0, 0, opacity);
    gfx::push_light();
    light.draw(0, 0, opacity);
    gfx::pop_light();
}

} // namespace ui
