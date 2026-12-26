/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_SOUND_V1: see sound.h. Two threads meet here: the one that draws says what happens (a small
 * ring of notes, that it never waits for), and the one that plays takes them out and makes them heard.
 * All below "the instruments" belongs to the one that plays.
 */
#include "ui/sound.h"
#include "nuvio_input.h"
#include "ui/brood.h"
#include "ui/theme.h"
#include "ui/tides.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace ui {
namespace sound {

namespace {

constexpr float kRate = 48000, kPi = 3.14159265f;

/* --- what one thread tells the other ------------------------------------------------------------------- */

struct Post {
    enum What : uint8_t { Note, Fx, Thunder, Whale } what = Note;
    uint8_t which = 0;                  /* an effect, or a jellyfish's kind */
    float x = 0.5f, a = 0, b = 0;       /* where; how loud or how high; how large */
    uint32_t who = 0;
};
constexpr uint32_t kPosts = 128;
Post s_post[kPosts];
std::atomic<uint32_t> s_put{0}, s_took{0};
std::atomic<int> s_theme{0}, s_music{0}, s_effects{0};
std::atomic<bool> s_hushed{false}, s_silent{true}, s_ebb{false};
std::atomic<float> s_asleep{0}, s_storm{0};
std::atomic<uint32_t> s_last_fx{0};     /* (in tenths of a second of `now`, for wanted()) */
std::atomic<uint32_t> s_clock{0};

void post(const Post &p)
{
    const uint32_t at = s_put.load(std::memory_order_relaxed);
    if (at - s_took.load(std::memory_order_acquire) >= kPosts)
        return;                         /* (nobody listens just now) */
    s_post[at % kPosts] = p;
    s_put.store(at + 1, std::memory_order_release);
}

} // namespace

void levels(int music, int effects)
{
    s_music = std::max(0, std::min(3, music));
    s_effects = std::max(0, std::min(3, effects));
}

void hush(bool is) { s_hushed = is; }
void ebb() { s_ebb = true; }
bool hushed() { return s_hushed; }
bool silent() { return s_silent; }

bool wanted()
{
    if (s_hushed)
        return false;
    if (s_music > 0 && s_theme != theme::Glass && s_asleep < 1.99f && !s_ebb)
        return true;
    return s_effects > 0 && s_last_fx != 0 && s_clock - s_last_fx < 80;     /* (kept for a while after the last of them) */
}

void play(Effect e, float x, float pitch, float loud)
{
    if (s_effects <= 0 || s_hushed)
        return;
    Post p;
    p.what = Post::Fx, p.which = (uint8_t)e, p.x = std::max(0.f, std::min(1.f, x)), p.a = std::max(-1.f, std::min(1.f, pitch)), p.b = loud;
    s_last_fx = std::max<uint32_t>(1, s_clock);
    post(p);
}

static struct {
    float x = 0, y = 0, was_x = 0, was_y = 0;
    bool moved = false;
    double arrow = -10, last = -10;
} s_focus;

void focus_at(float x, float y)
{
    s_focus.moved |= std::fabs(x - s_focus.x) + std::fabs(y - s_focus.y) > 3;
    s_focus.x = x, s_focus.y = y;
}

void pressed(uint32_t p, double now)
{
    if (p & (NUVIO_BTN_LEFT | NUVIO_BTN_RIGHT | NUVIO_BTN_UP | NUVIO_BTN_DOWN))
        s_focus.arrow = now;
    if (p & NUVIO_BTN_CROSS)
        play(Choose, s_focus.x / 1920);
    else if (p & NUVIO_BTN_CIRCLE)
        play(Back, s_focus.x / 1920);
    else if (p & (NUVIO_BTN_L1 | NUVIO_BTN_R1))
        play(Page, p & NUVIO_BTN_L1 ? 0.3f : 0.7f);
    else if (p & (NUVIO_BTN_TRIANGLE | NUVIO_BTN_SQUARE | NUVIO_BTN_OPTIONS | NUVIO_BTN_R3 | NUVIO_BTN_L3))
        play(Choose, 0.5f, 0.3f);
}

void drawn(double now)
{
    if (s_focus.moved && now - s_focus.arrow < 0.22 && now - s_focus.last > 0.040) {
        const float often = (float)std::min(1.0, (now - s_focus.last) / 0.24);        /* (one that is held down: softer) */
        s_focus.last = now;
        const float up = (s_focus.was_y - s_focus.y) / 420, along = (s_focus.x - s_focus.was_x) / 1400;
        play(Move, s_focus.x / 1920, 0.7f * up + 0.4f * along, 0.45f + 0.55f * often);
    }
    if (s_focus.moved)
        s_focus.was_x = s_focus.x, s_focus.was_y = s_focus.y;
    s_focus.moved = false;
}

static bool s_around = false;
static float s_ahead = 0;
void around(bool is, float ahead) { s_around = is, s_ahead = ahead; }

void tick(int kind, const Brood *crowd, uint32_t nearest, const Tides &tides, float asleep, double now, float dt)
{
    s_theme = kind;
    s_ebb = false;
    s_asleep = asleep;
    s_storm = tides.storm;
    s_clock = (uint32_t)std::fmod(now * 10, 4e9) + 1;
    static float bolt = 0, wait = 0, whale = 0;
    if (s_music <= 0 || s_hushed || kind == theme::Glass || asleep >= 1.99f) {
        bolt = tides.bolt;
        return;
    }
    if (tides.bolt > bolt + 0.25f) {
        Post p;
        p.what = Post::Thunder, p.a = tides.bolt, p.x = 0.3f + 0.4f * (float)std::fmod(now, 1.0);
        post(p);
    }
    bolt = tides.bolt;
    whale -= dt;
    if (tides.passing.what == Tides::Passing::Whale && tides.passing.go > 0.12f && tides.passing.go < 0.85f && whale <= 0) {
        whale = 7 + 5 * (float)std::fmod(now * 7.3, 1.0);
        Post p;
        p.what = Post::Whale, p.x = 0.5f + 0.5f * tides.passing.side * (2 * tides.passing.go - 1), p.a = 1 - 0.5f * tides.passing.deep, p.who = tides.passing.own;
        post(p);
    }
    if (!crowd)
        return;
    /* Whose bell has just closed: that is the beat of it. Not all of them at once. */
    struct Was {
        uint32_t own = 0;
        float beat = 0;
    };
    static Was was[32];
    static int next = 0;
    wait -= dt;
    for (const Brood::One &o : crowd->all()) {
        Was *w = nullptr;
        for (Was &k : was)
            w = k.own == o.own ? &k : w;
        if (!w) {
            w = &was[next = (next + 1) % 32];
            w->own = o.own, w->beat = o.beat;
        }
        const bool beats = w->beat < 0.10f && o.beat >= 0.10f && o.beat < 0.6f;
        w->beat = o.beat;
        if (!beats || o.asleep > 0.6f || o.seen < 0.3f || (!s_around && (o.at.x < -80 || o.at.x > 2000)))
            continue;
        const bool heard = nearest && o.who == nearest;
        if (!heard && wait > 0)
            continue;
        wait = 0.16f;
        Post p;
        p.what = Post::Note, p.which = (uint8_t)std::max(0, std::min(255, o.kind));
        p.x = s_around ? 0.5f + 0.46f * std::sin((o.at.x / Medusa::kDegree - s_ahead) * 0.01745329f) : std::max(0.f, std::min(1.f, o.at.x / 1920.f));
        const float near = s_around ? 1.2f - Medusa::metres(o.z) / 9 : o.z;
        p.a = (0.30f + 0.55f * std::max(0.f, std::min(1.f, near))) * (0.55f + 0.45f * o.depth) * o.seen;
        p.a = heard ? std::max(0.8f, 1.4f * p.a) : std::min(0.74f, nearest ? 0.6f * p.a : p.a);
        p.b = o.size;
        p.who = o.who ? o.who : o.own;
        post(p);
    }
}

/* --- the instruments ------------------------------------------------------------------------------------- */

namespace {

float s_sine[4097];
/* t: turns. */
inline float sine(float t)
{
    t -= std::floor(t);
    const float x = t * 4096;
    const int i = (int)x;
    return s_sine[i] + (s_sine[i + 1] - s_sine[i]) * (x - (float)i);
}
inline float hertz(float key) { return 440 * std::exp2((key - 69) / 12); }

struct Dice {
    uint32_t s = 0x9e3779b9u;
    float operator()()
    {
        s ^= s << 13, s ^= s >> 17, s ^= s << 5;
        return (float)(s >> 8) / 16777216.f;
    }
    float between(float a, float b) { return a + (b - a) * (*this)(); }
    int below(int n) { return std::min(n - 1, (int)((*this)() * (float)n)); }
};

enum Tone : uint8_t {
    Glass, Mallet, Vibes, Lyre, Pulse, Triangle, Electric, Sonar, Drop, Theremin, Tock, Swell, Noise, Drum, Rumble, Song
};

struct Voice {
    bool on = false, fx = false;
    Tone tone = Glass;
    float key = 60, f = 440, to = 0;    /* to: where its pitch goes, a factor by the end of `glide` */
    float glide = 0;
    float amp = 0, left = 0.7f, right = 0.7f;
    float phase[4] = {}, t = 0, attack = 0.002f, fall = 0.5f, lasts = 1, wide = 0.25f;
    float send = 0.4f, echo = 0;        /* to the room, and to the echo */
    float low = 0, band = 0, cut = 0.2f, cut_to = 0.2f, res = 0.2f;
    int line = 0, n = 0;                /* a string */
    float string[720];
};

struct Style {
    float bpm;                          /* 0: no time is kept */
    int root;                           /* the key's number, as MIDI counts them */
    int scale[7], steps;
    int chord[6][4], chords;            /* over the root */
    int bars;                           /* for each */
    Tone friends, lead, bass;
    float room, wet, echo, pad, water, lead_loud, bass_loud;
    int octave;                         /* the lead's, over the root */
};
const Style kStyles[theme::Kinds] = {
    {},                                 /* without a theme: none */
    /* the drowned station: slow, in a minor key, vibes and an electric piano; and somebody still sends */
    {62, 45, {0, 2, 3, 5, 7, 9, 10}, 7, {{0, 7, 10, 15}, {-4, 3, 7, 12}, {5, 8, 12, 15}, {3, 7, 10, 14}, {-2, 5, 10, 14}, {0, 7, 14, 15}}, 6, 2, Vibes, Electric, Swell, 3.2f, 0.42f, 0.30f, 0.055f, 0.010f, 0.13f, 0.16f, 24},
    /* the reef: light, a kalimba, major */
    {86, 50, {0, 2, 4, 7, 9, 0, 0}, 5, {{0, 7, 9, 16}, {5, 9, 12, 16}, {-3, 4, 7, 12}, {-5, 2, 7, 9}, {5, 7, 12, 14}, {0, 4, 9, 14}}, 6, 2, Mallet, Mallet, Triangle, 2.0f, 0.30f, 0.22f, 0.040f, 0.012f, 0.15f, 0.13f, 24},
    /* Atlantis: a lyre, open fifths, and the scale the Dorians had; a drum far off */
    {68, 52, {0, 1, 3, 5, 7, 8, 10}, 7, {{0, 7, 12, 19}, {-4, 3, 8, 12}, {5, 8, 12, 17}, {-2, 5, 10, 14}, {1, 8, 13, 17}, {0, 5, 12, 15}}, 6, 2, Glass, Lyre, Swell, 3.8f, 0.46f, 0.26f, 0.060f, 0.010f, 0.21f, 0.15f, 12},
    /* the arcade: what those machines could */
    {112, 48, {0, 3, 5, 7, 10, 0, 0}, 5, {{0, 3, 7, 10}, {-4, 0, 3, 7}, {3, 7, 10, 14}, {-2, 2, 5, 10}, {5, 8, 12, 15}, {0, 7, 10, 12}}, 6, 2, Pulse, Pulse, Triangle, 1.1f, 0.18f, 0.34f, 0.018f, 0.004f, 0.075f, 0.15f, 24},
    /* the deep: no time, very low, and something that answers from far away */
    {0, 38, {0, 2, 3, 7, 8, 0, 0}, 5, {{0, 7, 12, 14}, {-4, 3, 8, 15}, {-5, 2, 7, 14}, {3, 10, 12, 19}, {0, 5, 12, 15}, {-2, 5, 10, 17}}, 6, 1, Sonar, Glass, Swell, 6.5f, 0.62f, 0.44f, 0.085f, 0.014f, 0.07f, 0.12f, 36},
};

/* A room, made of eight lines that feed one another. */
struct Room {
    static constexpr int kLines = 8, kMax = 6400;
    float line[kLines][kMax];
    int at = 0;
    float low[kLines] = {};
    float back = 0.7f, damp = 0.35f;
    void set(float seconds)
    {
        back = std::pow(0.001f, 0.052f / std::max(0.3f, seconds));
        damp = seconds > 5 ? 0.42f : 0.30f;
    }
    void clear() { std::memset(line, 0, sizeof line), std::fill(low, low + kLines, 0.f); }
    inline void go(float in, float *l, float *r)
    {
        static const int kLong[kLines] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797};
        float v[kLines], sum = 0;
        for (int i = 0; i < kLines; i++) {
            int from = at - 2 * kLong[i];
            from += from < 0 ? kMax : 0;
            v[i] = low[i] += (line[i][from] - low[i]) * (1 - damp);
            sum += v[i];
        }
        sum *= 2.f / kLines;
        for (int i = 0; i < kLines; i++)
            line[i][at] = in * (i & 1 ? 0.7f : -0.7f) + (v[i] - sum) * back + 1e-18f;
        at = at + 1 == kMax ? 0 : at + 1;
        *l = 0.42f * (v[0] - v[2] + v[4] - v[6]);
        *r = 0.42f * (v[1] - v[3] + v[5] - v[7]);
    }
};
struct Echo {
    static constexpr int kMax = 36000;
    float line[2][kMax];
    int at = 0, long_ = 20000;
    float low[2] = {};
    void clear() { std::memset(line, 0, sizeof line), low[0] = low[1] = 0; }
    inline void go(float in, float *l, float *r)
    {
        int from = at - long_;
        from += from < 0 ? kMax : 0;
        const float a = low[0] += (line[0][from] - low[0]) * 0.45f, b = low[1] += (line[1][from] - low[1]) * 0.45f;
        line[0][at] = in + 0.46f * b + 1e-18f, line[1][at] = 0.46f * a + 1e-18f;      /* from the one side to the other */
        at = at + 1 == kMax ? 0 : at + 1;
        *l = a, *r = b;
    }
};

struct Band {
    static constexpr int kVoices = 44;
    Dice dice;
    Voice voice[kVoices];
    Room room;
    Echo echo;
    int theme = -1, next_theme = 0;
    float part = 0;                     /* how much of the music there is: it goes down before another theme comes */
    float music = 0, effects = 0;
    float whole = 0;                    /* all that is heard, the room's answer too: gone in a moment when it is hushed */

    /* time, and where in it */
    double beat = 0;                    /* in sixteenths */
    int64_t step = -1;
    int chord = 0, bar = 0;
    float free_for = 0, chord_for = 0;  /* where no time is kept: until the next note, and the next chord */
    /* what the lead plays: 32 sixteenths, -99 a rest, else a place in the scale */
    int line[32];
    int section = 0, section_bars = 4;
    struct Waiting {
        Post p;
        bool is = false;
    } waiting[6];
    /* the pad: four notes that go over into the next ones */
    float pad_key[4] = {45, 52, 55, 60}, pad_phase[8] = {}, pad_low[2] = {}, pad_t = 0;
    /* water, and what else goes on by itself */
    float noise_low[4] = {}, water_t = 0;
    float dc[2] = {}, was[2] = {};
    /* somebody sends: the station's name, in long and short */
    float send_wait = 40, send_t = 0, send_phase = 0;
    int send_at = -1;
    float quiet = 1;                    /* seconds of silence */
    float tick_t = 0;

    Voice *free()
    {
        Voice *oldest = &voice[0];
        float most = -1;
        for (Voice &v : voice) {
            if (!v.on)
                return &v;
            const float age = v.t / std::max(0.05f, v.lasts);
            if (age > most)
                most = age, oldest = &v;
        }
        return oldest;
    }

    Voice *sound(Tone tone, float key, float loud, float x, bool fx = false)
    {
        Voice *v = free();
        v->on = true, v->fx = fx;
        v->tone = tone, v->key = key, v->f = hertz(key), v->to = 0, v->glide = 0;
        v->amp = loud, v->t = 0;
        x = std::max(0.f, std::min(1.f, 0.5f + (x - 0.5f) * 0.72f));
        v->left = std::cos(x * kPi / 2), v->right = std::sin(x * kPi / 2);
        for (float &p : v->phase)
            p = 0;
        v->attack = 0.0025f, v->fall = 0.6f, v->lasts = 3, v->wide = 0.25f, v->send = 0.45f, v->echo = 0;
        v->low = v->band = 0, v->cut = v->cut_to = 0.2f, v->res = 0.2f;
        const float high = std::max(0.f, std::min(1.f, (key - 48) / 48));
        switch (tone) {
        case Glass: v->fall = 1.9f - 1.1f * high, v->lasts = 6, v->attack = 0.004f, v->send = 0.7f; break;
        case Mallet: v->fall = 0.60f - 0.30f * high, v->lasts = 2.4f, v->send = 0.32f; break;
        case Vibes: v->fall = 2.1f - 0.9f * high, v->lasts = 6, v->attack = 0.005f, v->send = 0.55f; break;
        case Pulse: v->fall = 0.17f, v->lasts = 0.8f, v->wide = dice() < 0.5f ? 0.25f : 0.125f, v->send = 0.16f, v->echo = 0.5f; break;
        case Triangle: v->fall = 0.55f, v->lasts = 2, v->send = 0.12f; break;
        case Electric: v->fall = 1.5f - 0.6f * high, v->lasts = 5, v->send = 0.45f, v->echo = 0.35f; break;
        case Sonar: v->fall = 1.4f, v->lasts = 5, v->attack = 0.012f, v->send = 0.85f, v->echo = 0.7f; break;
        case Drop: v->fall = 0.075f, v->lasts = 0.4f, v->to = 1.9f, v->glide = 0.09f, v->send = 0.35f; break;
        case Theremin: v->fall = 0.9f, v->lasts = 2.4f, v->attack = 0.12f, v->to = 1.5f, v->glide = 0.7f, v->send = 0.8f, v->echo = 0.4f; break;
        case Tock: v->fall = 0.022f, v->lasts = 0.12f, v->attack = 0.0006f, v->send = 0.25f; break;
        case Swell: v->fall = 2.6f, v->lasts = 7, v->attack = 0.55f, v->send = 0.35f; break;
        case Noise: v->fall = 0.25f, v->lasts = 1.5f, v->attack = 0.02f, v->send = 0.3f; break;
        case Drum: v->fall = 0.34f, v->lasts = 1.4f, v->to = 0.52f, v->glide = 0.10f, v->send = 0.8f; break;
        case Rumble: v->fall = 1.9f, v->lasts = 7, v->attack = 0.05f, v->cut = 0.012f, v->send = 0.6f; break;
        case Song: v->fall = 1.6f, v->lasts = 4.5f, v->attack = 0.35f, v->glide = 2.4f, v->send = 1.0f, v->echo = 0.5f; break;
        case Lyre: {
            v->fall = 2.6f, v->lasts = 5, v->send = 0.5f;
            v->n = std::max(24, std::min(719, (int)std::lround(kRate / v->f - 0.5f)));
            v->f = kRate / ((float)v->n + 0.5f);        /* (as near as a string that long is) */
            v->line = 0;
            float low = 0;
            for (int i = 0; i < v->n; i++) {            /* plucked a fifth of the way along it */
                low += ((dice() * 2 - 1) - low) * 0.36f;
                v->string[i] = low;
            }
            const int at = std::max(1, v->n / 5);
            float all = 0, mean = 0;
            for (int i = v->n - 1; i >= 0; i--) {
                v->string[i] -= i >= at ? 0.85f * v->string[i - at] : 0;
                mean += v->string[i] / (float)v->n;
            }
            for (int i = 0; i < v->n; i++)
                v->string[i] -= mean, all += v->string[i] * v->string[i];
            const float even = 0.46f / std::max(0.02f, std::sqrt(all / (float)v->n));      /* (each is as loud as the last) */
            for (int i = 0; i < v->n; i++)
                v->string[i] *= even;
            break;
        }
        }
        return v;
    }

    /* The key nearest to that one that is in the chord of the moment (or, loosely, in the scale). */
    float tuned(const Style &s, float key, bool chord_only) const
    {
        float best = key, least = 99;
        const auto may = [&](int semitones) {
            const float base = (float)(s.root + semitones), k = base + 12 * std::round((key - base) / 12);
            if (std::fabs(k - key) < least)
                least = std::fabs(k - key), best = k;
        };
        for (int i = 0; i < 4; i++)
            may(s.chord[chord][i]);
        if (!chord_only)
            for (int i = 0; i < s.steps; i++)
                may(s.scale[i]);
        return best;
    }

    void begin(int kind)
    {
        theme = kind;
        const Style &s = kStyles[kind];
        chord = 0, bar = 0, step = -1, beat = 0;
        room.set(s.room);
        echo.long_ = std::max(4000, std::min(Echo::kMax - 1, s.bpm > 0 ? (int)(kRate * 60 / s.bpm * 0.75f) : 31000));
        for (int i = 0; i < 4; i++)
            pad_key[i] = (float)(s.root + s.chord[0][i]);
        section = 1, section_bars = 2;  /* (it begins with the place alone) */
        write(s);
        free_for = 2, chord_for = 16, send_wait = 30 + 30 * dice(), send_at = -1;
    }

    /* A new line for the lead: some rhythm, and a way up and down through the scale. */
    void write(const Style &s)
    {
        static const char *const kRhythm[8] = {"x...x...x..x....", "x..x..x.x.......", "x.....x...x.x...", "x.x.x...x.......", "x...x.x...x...x.", "..x...x...x..x..", "x.x.x.x.x.......", "x.......x..x..x."};
        const char *r = kRhythm[dice.below(8)], *q = kRhythm[dice.below(8)];
        int at = dice.below(5);
        for (int i = 0; i < 32; i++) {
            const char c = i < 16 ? r[i] : i < 24 ? r[i - 16] : q[i - 16];
            line[i] = -99;
            if (c != 'x')
                continue;
            at += dice.below(5) - 2;
            at = std::max(-2, std::min(s.steps + 3, at));
            line[i] = at;
        }
    }

    void sixteenth(const Style &s, float strength)
    {
        const int in_bar = (int)(step % 16);
        if (in_bar == 0) {
            bar++;
            if (bar % s.bars == 0) {
                int to = dice.below(s.chords);
                to = to == chord ? (to + 1) % s.chords : to;
                chord = dice() < 0.28f ? 0 : to;
            }
            if (--section_bars <= 0) {  /* another part of it: with a lead, without, or almost nothing */
                const float d = dice();
                section = section == 0 ? (d < 0.6f ? 1 : 2) : d < 0.62f ? 0 : section == 1 ? 2 : 1;
                section_bars = section == 0 ? 8 + 4 * dice.below(3) : 3 + dice.below(4);
                if (section == 0)
                    write(s);
            } else if (section == 0 && bar % 2 == 0) {      /* the same again, but not quite */
                const int i = dice.below(32);
                if (line[i] > -99)
                    line[i] = std::max(-2, std::min(s.steps + 3, line[i] + (dice() < 0.5f ? 1 : -1)));
            }
        }
        const float human = 0.82f + 0.30f * dice();
        if (section == 0) {
            const int d = line[step % 32];
            if (d > -99 && dice() > 0.06f) {
                const int o = (int)std::floor((float)d / (float)s.steps);
                const float key = (float)(s.root + s.octave + 12 * o + s.scale[d - o * s.steps]);
                sound(s.lead, tuned(s, key, in_bar % 8 == 0), s.lead_loud * human * strength, 0.5f + 0.22f * std::sin((float)step * 0.7f));
                if (s.lead == Lyre && in_bar == 0)      /* a fifth under it, as they held the lyre */
                    sound(Lyre, tuned(s, key - 12, true), 0.6f * s.lead_loud * human * strength, 0.40f);
            }
        }
        if (section != 2 && (in_bar == 0 || (in_bar == 10 && dice() < 0.4f)))
            sound(s.bass, (float)(s.root + s.chord[chord][0]) + (s.root + s.chord[chord][0] > 47 ? -12.f : 0.f), s.bass_loud * human * strength, 0.5f);
        if (theme == theme::Premiere && section != 2 && (in_bar == 0 || in_bar == 6 || in_bar == 12) && dice() < 0.55f)
            sound(Drum, in_bar == 0 ? 38.f : 43.f, (in_bar == 0 ? 0.20f : 0.11f) * human * strength, 0.62f);
        if (theme == theme::Arcade && section == 0 && in_bar % 4 == 2)
            if (Voice *v = sound(Noise, 90, 0.016f * strength, 0.6f))
                v->fall = 0.028f, v->attack = 0.001f, v->cut = v->cut_to = 0.9f, v->send = 0.05f;
        if (in_bar % 2 == 0)                /* and those whose bells have beaten since */
            for (int k = 0, played = 0; k < 6 && played < 2; k++)
                if (waiting[k].is)
                    waiting[k].is = false, played++, note(s, waiting[k].p, strength);
    }

    /* One of them plays: its own note, as near to it as the chord allows. */
    void note(const Style &s, const Post &p, float strength)
    {
        const float size = std::max(14.f, std::min(400.f, p.b)), own = (float)(p.who * 2654435761u >> 24) / 255.f;
        const float key = tuned(s, 84 - 13 * std::log2(size / 20) + 7 * (own - 0.5f) + (theme == theme::Abyss ? -5.f : 0.f), own < 0.75f);
        Tone tone = s.friends;
        float loud = 0.105f * p.a * strength;
        switch (p.which) {              /* some have a voice of their own */
        case Kind::Comb: case Kind::Crystal: case Kind::Aurora:
            for (int i = 0; i < 3; i++)
                sound(Glass, tuned(s, key + 5 + 5 * (float)i, false) + 12, 0.45f * loud, p.x + 0.05f * (float)i);
            return;
        case Kind::Alien: tone = Theremin, loud *= 0.8f; break;
        case Kind::Clock: case Kind::Alarm:
            sound(Tock, 88, 1.6f * loud, p.x);
            break;
        case Kind::Record: case Kind::Tape: tone = Electric; break;
        case Kind::Mane: case Kind::Sky: case Kind::Chain:
            sound(Swell, tuned(s, 40, true), 1.7f * loud, p.x);
            return;
        case Kind::Ticket: case Kind::Spark: tone = Glass; break;
        case Kind::Static: case Kind::TestCard: case Kind::Glitch:
            if (Voice *v = sound(Noise, 80, 0.30f * loud, p.x))
                v->fall = 0.05f, v->cut = v->cut_to = 0.5f;
            break;
        case Kind::Phantom: case Kind::Ghost: tone = Song, loud *= 0.7f; break;
        default: break;
        }
        sound(tone, key, loud * (tone == Pulse ? 0.42f : tone == Sonar ? 0.8f : 1.f), p.x);
    }

    void effect(const Post &p)
    {
        const float x = p.x, up = 12 * p.a;
        const Style *s = theme > theme::Glass ? &kStyles[theme] : nullptr;
        const auto key = [&](float k) { return s ? tuned(*s, k, false) : k; };
        const bool dots = theme == theme::Arcade;
        switch ((Effect)p.which) {
        case Move:
            if (dots) {
                if (Voice *v = sound(Pulse, key(76 + 0.5f * up), 0.030f, x, true))
                    v->fall = 0.030f, v->echo = 0.1f;
            } else if (theme == theme::Premiere) {
                if (Voice *v = sound(Lyre, key(76 + 0.5f * up), 0.085f, x, true))
                    v->fall = 0.22f, v->lasts = 0.8f;
            } else if (Voice *v = sound(Drop, 74 + 0.5f * up + 2 * dice(), 0.070f, x, true)) {
                v->fall = 0.040f, v->to = 1.35f, v->glide = 0.05f, v->send = 0.22f;
            }
            break;
        case Choose:
            for (int i = 0; i < 2; i++)
                if (Voice *v = sound(dots ? Pulse : theme == theme::Premiere ? Lyre : Glass, key(72 + 7 * (float)i), dots ? 0.045f : 0.085f, x + 0.04f * (float)i, true))
                    v->t = -0.055f * (float)i, v->fall = dots ? 0.07f : 0.42f;
            break;
        case Back:
            for (int i = 0; i < 2; i++)
                if (Voice *v = sound(dots ? Pulse : theme == theme::Premiere ? Lyre : Glass, key(74 - 7 * (float)i), dots ? 0.038f : 0.065f, x, true))
                    v->t = -0.050f * (float)i, v->fall = dots ? 0.06f : 0.26f;
            break;
        case Page:
            if (Voice *v = sound(Noise, 60, 0.075f, x, true))
                v->attack = 0.05f, v->fall = 0.10f, v->cut = 0.03f, v->cut_to = 0.22f, v->res = 0.5f, v->lasts = 0.5f;
            sound(Drop, 66, 0.050f, x, true);
            break;
        case Refuse:
            if (Voice *v = sound(Triangle, 43, 0.12f, x, true))
                v->fall = 0.07f, v->to = 0.8f, v->glide = 0.08f;
            break;
        case Bubble:
            for (int i = 0; i < 4; i++)
                if (Voice *v = sound(Drop, 68 + 9 * dice() + 2 * (float)i, 0.075f * (0.6f + 0.5f * dice()), x + 0.10f * (dice() - 0.5f), true))
                    v->t = -0.055f * (float)i - 0.02f * dice(), v->to = 1.5f + 0.7f * dice();
            break;
        case Eat:
            if (Voice *v = sound(Pulse, 76 + 0.6f * up, 0.050f, x, true))
                v->fall = 0.05f, v->to = 1.5f, v->glide = 0.05f, v->echo = 0.15f;
            break;
        case Bump:
            if (Voice *v = sound(Pulse, 48, 0.085f, x, true))
                v->fall = 0.22f, v->to = 0.35f, v->glide = 0.35f, v->lasts = 0.8f;
            if (Voice *v = sound(Noise, 50, 0.080f, x, true))
                v->fall = 0.12f, v->cut = 0.25f, v->cut_to = 0.05f;
            break;
        case Glint:
            for (int i = 0; i < 5; i++)
                if (Voice *v = sound(Glass, 84 + (float)((i * 5) % 12) + 12 * (float)(i / 3), 0.045f, x + 0.03f * (float)i, true))
                    v->t = -0.045f * (float)i;
            break;
        case Count:
            if (Voice *v = sound(Triangle, 62, 0.15f, x, true))
                v->fall = 0.13f, v->send = 0.4f;
            break;
        case Go:
            if (Voice *v = sound(Triangle, 74, 0.17f, x, true))
                v->fall = 0.36f, v->send = 0.5f;
            break;
        case Won: {
            static const int kTune[7] = {0, 4, 7, 12, 7, 12, 16};
            static const float kAt[7] = {0, 0.13f, 0.26f, 0.39f, 0.62f, 0.75f, 0.90f};
            for (int i = 0; i < 7; i++)
                if (Voice *v = sound(dots ? Pulse : Mallet, 67 + (float)kTune[i], dots ? 0.055f : 0.17f, 0.35f + 0.05f * (float)i, true))
                    v->t = -kAt[i], v->send = 0.5f;
            break;
        }
        case Prize: {
            static const int kTune[12] = {0, 3, 7, 10, 12, 15, 19, 22, 24, 27, 31, 36};
            for (int i = 0; i < 12; i++)
                if (Voice *v = sound(i % 3 == 2 ? Glass : Electric, 60 + (float)kTune[i], 0.10f, 0.2f + 0.05f * (float)i, true))
                    v->t = -0.085f * (float)i, v->send = 0.8f, v->echo = 0.4f;
            if (Voice *v = sound(Swell, 36, 0.24f, 0.5f, true))
                v->attack = 0.9f;
            break;
        }
        case Lantern: sound(Glass, key(79 + 0.4f * up), 0.060f, x, true); break;
        case Gather:
            for (int i = 0; i < 9; i++)
                if (Voice *v = sound(dots ? Pulse : Glass, key(72 + 3 * (float)i), dots ? 0.016f : 0.022f, 0.15f + 0.08f * (float)i, true))
                    v->t = -0.075f * (float)i - 0.03f * dice();
            break;
        case Curtain:
            if (Voice *v = sound(Noise, 60, 0.16f, 0.5f, true))
                v->attack = 0.30f, v->fall = 0.34f, v->lasts = 1.6f, v->cut = 0.05f, v->cut_to = 0.13f, v->res = 0.25f;
            sound(Drum, 33, 0.16f, 0.5f, true);
            break;
        case Static:
            if (Voice *v = sound(Noise, 60, 0.055f, x, true))
                v->attack = 0.01f, v->fall = 0.9f, v->lasts = 1.6f, v->cut = 0.55f, v->cut_to = 0.30f + 0.3f * dice(), v->res = 0.35f;
            if (Voice *v = sound(Theremin, 86 + 10 * dice(), 0.012f, x, true))
                v->attack = 0.02f, v->to = 0.5f + dice(), v->glide = 0.5f, v->fall = 0.3f;
            break;
        case Light:
            if (Voice *v = sound(Song, 57, 0.085f, x, true))
                v->to = 1.33f, v->glide = 1.6f;
            break;
        default: break;
        }
    }

    void take(float strength)
    {
        uint32_t at = s_took.load(std::memory_order_relaxed);
        const uint32_t end = s_put.load(std::memory_order_acquire);
        for (; at != end; at++) {
            const Post p = s_post[at % kPosts];
            switch (p.what) {
            case Post::Note:
                if (theme > theme::Glass && strength > 0.01f) {
                    /* they do not all play all the time: now more of them, now fewer, and one at a time
                     * while somebody else has the tune; whoever is listened to always does */
                    const float many = theme == theme::Arcade ? 0.16f : theme == theme::Abyss ? 0.40f : 0.36f, now_ = 0.62f + 0.38f * sine(pad_t * 0.013f) * sine(pad_t * 0.0041f + 0.3f);
                    if (dice() > many * now_ * (section == 0 ? 0.55f : section == 1 ? 1.15f : 0.70f) && p.a < 0.75f)
                        break;
                    if (kStyles[theme].bpm <= 0) {
                        note(kStyles[theme], p, strength);
                    } else {
                        for (Waiting &w : waiting)
                            if (!w.is) {
                                w.is = true, w.p = p;
                                break;
                            }
                    }
                }
                break;
            case Post::Fx: {
                bool had[kVoices];
                for (int i = 0; i < kVoices; i++)
                    had[i] = voice[i].on;
                effect(p);
                for (int i = 0; i < kVoices; i++)
                    if (voice[i].on && !had[i])
                        voice[i].amp *= p.b;
                break;
            }
            case Post::Thunder:
                if (strength > 0.01f) {
                    Voice *v = sound(Rumble, 30, 0.75f * p.a * strength, p.x);
                    v->t = -0.5f - 1.1f * dice(), v->fall = 1.2f + 1.4f * p.a, v->cut = 0.030f, v->cut_to = 0.006f;
                    if (p.a > 0.8f) {
                        Voice *n = sound(Noise, 60, 0.10f * strength, p.x);
                        n->t = v->t, n->attack = 0.004f, n->fall = 0.16f, n->cut = 0.20f, n->cut_to = 0.02f, n->send = 0.9f;
                    }
                }
                break;
            case Post::Whale:
                if (strength > 0.01f)
                    for (int i = 0; i < 2 + (int)(p.who % 2); i++) {
                        Voice *v = sound(Song, 50 + 7 * dice() + 5 * (float)(i % 2), 0.115f * p.a * strength, p.x);
                        v->t = -1.7f * (float)i, v->to = i % 2 ? 0.62f + 0.2f * dice() : 1.5f + 0.4f * dice(), v->glide = 1.8f + 1.2f * dice();
                    }
                break;
            }
        }
        s_took.store(at, std::memory_order_release);
    }

    /* A voice's next sample. */
    float next(Voice &v)
    {
        constexpr float dt = 1 / kRate;
        v.t += dt;
        if (v.t < 0)
            return 0;
        if (v.t > v.lasts) {
            v.on = false;
            return 0;
        }
        const float in = v.t < v.attack ? v.t / v.attack : 1, out = std::min(1.f, (v.lasts - v.t) * 60);
        const float env = in * in * (3 - 2 * in) * out * std::exp(-std::max(0.f, v.t - v.attack) / v.fall);
        if (env < 2e-5f && v.t > v.attack) {
            v.on = false;
            return 0;
        }
        float f = v.f;
        if (v.glide > 0 && v.to > 0) {
            const float g = std::min(1.f, v.t / v.glide);
            f *= 1 + (v.to - 1) * g * g * (3 - 2 * g);
        }
        const auto turn = [&](int i, float k) { v.phase[i] += k * f * dt; v.phase[i] -= std::floor(v.phase[i]); return v.phase[i]; };
        float o = 0;
        switch (v.tone) {
        case Glass: {
            const float hi = std::exp(-v.t * 5.5f);
            o = 0.72f * sine(turn(0, 1)) + 0.24f * hi * sine(turn(1, 2.756f)) + 0.10f * hi * hi * sine(turn(2, 5.404f)) + 0.16f * sine(turn(3, 1.0035f));
            break;
        }
        case Mallet: o = 0.80f * sine(turn(0, 1)) + 0.30f * std::exp(-v.t * 22) * sine(turn(1, 3.93f)) + 0.14f * std::exp(-v.t * 48) * sine(turn(2, 9.2f)); break;
        case Vibes: o = (0.80f * sine(turn(0, 1)) + 0.20f * std::exp(-v.t * 9) * sine(turn(1, 4.0f)) + 0.06f * std::exp(-v.t * 26) * sine(turn(2, 10.1f))) * (0.80f + 0.20f * sine(v.t * 4.6f)); break;
        case Electric: {
            const float m = sine(turn(1, 1)) * 0.22f * std::exp(-v.t * 3.2f) + sine(turn(2, 14)) * 0.045f * std::exp(-v.t * 16);
            o = 0.85f * sine(turn(0, 1) + m) * (0.88f + 0.12f * sine(v.t * 5.1f));
            break;
        }
        case Sonar: o = 0.85f * sine(turn(0, 1)) + 0.10f * sine(turn(1, 2)); break;
        case Drop: o = sine(turn(0, 1)); break;
        case Theremin: o = 0.9f * sine(turn(0, 1 + 0.012f * sine(v.t * 5.7f))) + 0.12f * sine(turn(1, 2)); break;
        case Song: o = 0.80f * sine(turn(0, 1 + 0.010f * sine(v.t * 3.1f))) + 0.22f * sine(turn(1, 2.002f)) + 0.09f * sine(turn(2, 3.01f)); break;
        case Swell: o = 0.70f * sine(turn(0, 1)) + 0.22f * sine(turn(1, 2.003f)) + 0.10f * sine(turn(2, 3.002f)) + 0.18f * sine(turn(3, 0.9985f)); break;
        case Drum: o = sine(turn(0, 1)) + 0.35f * std::exp(-v.t * 34) * sine(turn(1, 1.59f)); break;
        case Triangle: {
            const float p = turn(0, 1);
            o = 1.15f * (4 * std::fabs(p - 0.5f) - 1);
            break;
        }
        case Pulse: {                   /* its edges are rounded off, or it would whistle */
            const float p = turn(0, 1), step = std::max(1e-5f, f * dt);
            const auto edge = [&](float t) {
                t -= std::floor(t);
                if (t < step) {
                    t /= step;
                    return 2 * t - t * t - 1;
                }
                if (t > 1 - step) {
                    t = (t - 1) / step;
                    return t * t + 2 * t + 1;
                }
                return 0.f;
            };
            o = (p < v.wide ? 1.f : -1.f) + edge(p) - edge(p - v.wide) - (2 * v.wide - 1);
            break;
        }
        case Tock: o = sine(turn(0, 1)) + 0.6f * (dice() * 2 - 1); break;
        case Noise:
        case Rumble: {
            const float g = std::min(1.f, v.t / std::max(0.05f, v.attack + v.fall)), cut = v.cut + (v.cut_to - v.cut) * g;
            const float n = dice() * 2 - 1;
            v.low += cut * v.band;
            v.band += cut * (n - v.low - (1 - 0.8f * v.res) * v.band);
            o = v.tone == Rumble ? 5.0f * v.low : v.band;
            break;
        }
        case Lyre: {
            const int a = v.line, b = a + 1 == v.n ? 0 : a + 1;
            o = 0.9f * v.string[a];
            v.string[a] = 0.4985f * (v.string[a] + v.string[b]);
            v.line = b;
            break;
        }
        }
        return o * env * v.amp;
    }

    void render(float *out, int frames)
    {
        constexpr float dt = 1 / kRate;
        const bool still = s_hushed, ebb = s_ebb;
        const int want = s_theme;
        static const float kLoud[4] = {0, 0.36f, 0.64f, 1.0f};
        const float late = s_asleep, to_music = still || ebb || want == theme::Glass ? 0 : kLoud[s_music] * (1 - 0.25f * std::min(1.f, late)) * std::max(0.f, 1 - std::max(0.f, late - 1)), to_fx = still ? 0 : kLoud[s_effects];
        if (theme < 0 || (theme != want && part < 0.02f))
            begin(std::max(0, std::min((int)theme::Kinds - 1, want)));
        take(part);
        if (still && whole > 0 && whole < 1e-3f) {      /* (it is not to go on with the end of that when it is back) */
            whole = 0;
            room.clear(), echo.clear();
            for (Voice &v : voice)
                v.on = false;
        }
        const Style &s = kStyles[theme];
        const float storm = s_storm;
        float most = 0;
        for (int i = 0; i < frames; i++) {
            part += ((theme == want && theme != theme::Glass ? 1.f : 0.f) - part) * dt / (theme == want ? 1.6f : 0.35f);
            music += (to_music - music) * dt / (still ? 0.045f : ebb ? 0.7f : late > 1 ? 3.f : 0.5f);
            effects += (to_fx - effects) * dt / (still ? 0.045f : 0.05f);
            whole += still ? -whole * dt / 0.010f : (1 - whole) * dt / 0.02f;
            if (theme != theme::Glass && part > 0.02f) {
                if (s.bpm > 0) {
                    beat += s.bpm * 4 / 60 * dt;
                    if ((int64_t)beat != step)
                        step = (int64_t)beat, sixteenth(s, part);
                } else {                /* a note when it likes; another chord when it likes */
                    if ((chord_for -= dt) < 0) {
                        chord_for = 17 + 14 * dice();
                        chord = (chord + 1 + dice.below(s.chords - 1)) % s.chords;
                        sound(s.bass, (float)(s.root + s.chord[chord][0]), s.bass_loud * part, 0.5f);
                    }
                    if ((free_for -= dt) < 0) {
                        free_for = 2.5f + 7 * dice();
                        const float key = tuned(s, (float)(s.root + s.octave) + 12 * dice(), true), x = 0.2f + 0.6f * dice();
                        for (int k = 0; k < 1 + dice.below(3); k++)
                            sound(s.lead, key + (k ? (k == 1 ? 7.f : 12.f) : 0.f), s.lead_loud * part * (1 - 0.25f * (float)k), x)->t = -0.42f * (float)k;
                    }
                }
            }
            float dry[2] = {}, wet = 0, back = 0, fx[2] = {}, fx_wet = 0;
            for (Voice &v : voice)
                if (v.on) {
                    const float o = next(v);
                    if (v.fx) {
                        fx[0] += o * v.left, fx[1] += o * v.right, fx_wet += o * v.send;
                    } else {
                        dry[0] += o * v.left, dry[1] += o * v.right, wet += o * v.send, back += o * v.echo;
                    }
                }
            /* the pad: it never stops, and goes over into the next chord like water */
            if (theme != theme::Glass) {
                pad_t += dt;
                float l = 0, r = 0;
                for (int k = 0; k < 4; k++) {
                    const float to = (float)(s.root + s.chord[chord][k]);
                    pad_key[k] += (to - pad_key[k]) * dt / 0.9f;
                    if ((i & 15) == 0)
                        pad_f[k] = hertz(pad_key[k]) * dt;
                    const float sway = 0.62f + 0.38f * sine(pad_t * (0.031f + 0.011f * (float)k) + 0.27f * (float)k);
                    for (int e = 0; e < 2; e++) {
                        float &p = pad_phase[2 * k + e];
                        p += pad_f[k] * (e ? 1.0031f : 0.9972f);
                        p -= std::floor(p);
                        const float o = (0.70f * sine(p) + 0.20f * sine(2 * p) + 0.11f * sine(3 * p) + 0.05f * sine(4 * p)) * sway;
                        (e ? r : l) += o;
                    }
                }
                const float open_ = 0.05f + 0.045f * (1 + sine(pad_t * 0.017f));
                pad_low[0] += (l - pad_low[0]) * open_, pad_low[1] += (r - pad_low[1]) * open_;
                const float a = s.pad * part;
                dry[0] += a * pad_low[0], dry[1] += a * pad_low[1], wet += 0.5f * a * (pad_low[0] + pad_low[1]);
                /* and the water itself: wide, low, and it comes and goes */
                water_t += dt;
                const float n0 = dice() * 2 - 1, n1 = dice() * 2 - 1, swell = 0.55f + 0.45f * sine(water_t * 0.071f) + 0.8f * storm;
                noise_low[0] += (n0 - noise_low[0]) * 0.020f, noise_low[1] += (n1 - noise_low[1]) * 0.020f;
                noise_low[2] += (noise_low[0] - noise_low[2]) * 0.0016f, noise_low[3] += (noise_low[1] - noise_low[3]) * 0.0016f;
                const float w = s.water * 7 * swell * part;
                dry[0] += w * (noise_low[0] - noise_low[2]), dry[1] += w * (noise_low[1] - noise_low[3]);
                if (theme == theme::Station)
                    back += sends(dt) * part;
            }
            float el, er, rl, rr;
            echo.go(back, &el, &er);
            room.go((wet + 0.35f * (el + er) * s.echo) * s.wet * music + fx_wet * 0.28f * effects, &rl, &rr);
            float o[2] = {(dry[0] + s.echo * el) * music + fx[0] * effects + rl, (dry[1] + s.echo * er) * music + fx[1] * effects + rr};
            for (int k = 0; k < 2; k++) {
                dc[k] += (o[k] - dc[k]) * 0.0006f;          /* (nothing that only pushes the speakers out) */
                float v = 1.35f * (o[k] - dc[k]);
                v = v / (1 + std::fabs(v) * std::fabs(v) * 0.35f);      /* soft at the top */
                v = whole * std::max(-0.98f, std::min(0.98f, v));
                out[2 * i + k] = v;
                most = std::max(most, std::fabs(v));
            }
        }
        quiet = most > 6e-5f ? 0 : quiet + (float)frames * dt;
        s_silent = quiet > 0.12f;
        for (Voice &v : voice)          /* (a string that has all but stopped costs as much as one that sounds) */
            if (v.on && v.t > 0.5f && v.tone == Lyre && v.amp * std::exp(-v.t / v.fall) < 2e-4f)
                v.on = false;
    }

    /* Out there somebody still sends, very faint: long and short, and then nothing again for a long while. */
    float sends(float dt)
    {
        static const char kSays[] = ".--- . .-.. .-.. -.-- .....";
        if (send_at < 0) {
            if ((send_wait -= dt) < 0)
                send_at = 0, send_t = 0;
            return 0;
        }
        const char c = kSays[send_at];
        constexpr float kUnit = 0.085f;
        const float on = c == '-' ? 3 * kUnit : c == '.' ? kUnit : 0, all = c == ' ' ? 2 * kUnit : on + kUnit;
        send_t += dt;
        send_phase += 692 * dt;
        send_phase -= std::floor(send_phase);
        const float edge = std::min(1.f, std::min(send_t, std::max(0.f, on - send_t)) * 260);
        if (send_t >= all) {
            send_t = 0;
            if (!kSays[++send_at])
                send_at = -1, send_wait = 70 + 110 * dice();
        }
        return on > 0 ? 0.016f * edge * sine(send_phase) : 0;
    }

    float pad_f[4] = {};
};

Band *band()
{
    static Band *one = nullptr;
    if (!one) {
        for (int i = 0; i <= 4096; i++)
            s_sine[i] = (float)std::sin(2 * 3.14159265358979 * i / 4096);
        one = new Band();
    }
    return one;
}

} // namespace

void render(float *out, int frames)
{
    if (Band *b = band())
        b->render(out, frames);
    else
        std::memset(out, 0, sizeof(float) * 2 * (size_t)frames);
}

} // namespace sound
} // namespace ui
