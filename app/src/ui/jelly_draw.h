/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_USEARCH_V1: how the jellyfish of ui/jelly.h and its console are drawn:
 * wires round dark red glass, in space, seen from a little above. What they do is there; here
 * is what they look like wherever they are.
 */
#pragma once

#include "gfx/gfx.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ui {
namespace jelly {

/* The colours of the design. */
constexpr uint32_t kRed = 0xffff2d3fu, kDeep = 0xff7a0010u, kCore = 0xffff5564u, kBone = 0xffe8e6e3u;
constexpr float kPi = 3.14159265f;

inline float clamp01(float v) { return std::max(0.f, std::min(1.f, v)); }

/* -1..1, going on by itself, smooth, and never the same twice: about one change for each 1
 * of t. which: another one. */
float drift(double t, uint32_t which);

/* --- space: to the right, up, towards the viewer ------------------------------------------ */

struct Vec {
    float x = 0, y = 0, z = 0;
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float size(Vec a) { return std::sqrt(dot(a, a)); }
inline Vec unit(Vec a) { return a * (1 / std::max(1e-6f, size(a))); }
inline Vec mix(Vec a, Vec b, float t) { return a + (b - a) * t; }
inline Vec at_most(Vec a, float l) { return a * std::min(1.f, l / std::max(1e-6f, size(a))); }

constexpr float kSin = 0.342f, kCos = 0.940f, kFar = 520;   /* 20 degrees; near enough that what is in front is larger */
constexpr Vec kEye{0, kSin, kCos};

/* From where it is seen: from the front and a little above, unless `from` says otherwise. */
struct View {
    gfx::Point at;      /* where (0, 0, 0) is on the screen */
    float size = 1;     /* pixels to a unit there */
    Vec right{1, 0, 0}, up{0, kCos, -kSin}, eye = kEye;     /* the viewer's own directions; eye: towards the viewer */
    Vec mid{0, 0, 0};   /* what he is straight before: what is far to the side of that is seen askew */

    /* above: how high up the viewer is, round: how far to the right (radians). */
    static View from(gfx::Point at, float size, float above, float round)
    {
        const float sa = std::sin(above), ca = std::cos(above), sr = std::sin(round), cr = std::cos(round);
        return {at, size, {cr, 0, -sr}, {-sr * sa, ca, -cr * sa}, {sr * ca, sa, cr * ca}};
    }
    float near(Vec p) const { return size * kFar / std::max(60.f, kFar - dot(p - mid, eye)); }   /* pixels to a unit there */
    gfx::Point operator()(Vec p) const
    {
        const float k = near(p);
        return {at.x + dot(mid, right) * size + dot(p - mid, right) * k, at.y - dot(mid, up) * size - dot(p - mid, up) * k};
    }
    /* So far to the right, up and towards the viewer. */
    Vec room(Vec v) const { return right * v.x + up * v.y + eye * v.z; }
};

/* --- the jellyfish ------------------------------------------------------------------------ */

/* Its measures are the drawing's: 304 wide, the bell 184 high. */
constexpr float kWide = 304, kTall = 184;
constexpr int kTentacles = 8, kArms = 2, kRopes = kTentacles + kArms, kNodes = 11;

struct Body {
    Vec at;                      /* the middle of its rim */
    Vec up, a, b;                /* its own directions */
    float unit = 1;              /* how large one of the drawing's is */
    float spin = 0;
    float squeeze = 0;           /* 0 let out .. 1 pulled in */
    Vec wobble;                  /* how far its rim is behind its top */

    Body(Vec at_, Vec up_, float unit_, float spin_, float squeeze_, Vec wobble_);
    Vec round(float angle) const { return a * std::cos(angle + spin) + b * std::sin(angle + spin); }
    /* On the bell, v from its top (0) to its rim (1); drop: that far below it. */
    Vec bell(float v, float angle, float drop = 0) const;
    Vec root(int rope) const;    /* where that tentacle or arm hangs from */
    Vec root_way(int rope) const;
    float length(int rope) const;
};

/* --- the console -------------------------------------------------------------------------- */

/* One of no make, drawn as the jellyfish is, the edges in the pale of its arms, so the two are
 * told apart where they meet. A slim body that stands on end and turns a little about itself
 * on its way up, cut off aslant; a line of light runs up its narrow side and over the top.
 * Half its width, half its depth, its height: */
constexpr float kHalfW = 8, kHalfD = 17, kHigh = 46;

/* From a straight block of that size to that body. */
Vec shaped(Vec block);

/* How it stands, or hangs: where its foot is, how large, turned about itself, leaning to its
 * side. */
struct Stand {
    Vec at;
    float scale, turn, lean;

    Stand(Vec at_, float scale_, float turn_, float lean_);
    Vec turned(Vec v) const;
    Vec back(Vec d) const;                          /* the other way */
    Vec operator()(Vec v) const { return at + turned(v) * scale; }
    bool hides(Vec p, Vec eye) const;               /* it is between there and the viewer */
    Vec clear(Vec p) const;                         /* the same, or if that is in it, the nearest outside */
    /* On its side, `low` up from its foot, that way out from its middle (radians, in the room). */
    Vec side(float angle, float low, float gap) const;

private:
    float ct, st, cl, sl;
};

/* --- drawing ------------------------------------------------------------------------------- */

/* A tentacle, or an arm, on the screen. */
struct Strand {
    gfx::Point p[96];
    bool behind[96];             /* the piece from this point to the next goes behind the console */
    int n = 0, joint = -1;
};
/* A place on a rope, k nodes down, on a smooth curve through them. */
Vec on_rope(const Vec *rope, float k);
/* rope: its kNodes places, the first at the bell; straight: 0 with its bends .. 1 without; fine:
 * in pieces how long (in the drawing's own measure). */
Strand strand_of(const View &view, const Vec *rope, int which, float unit, float straight, const Stand *console, float fine = 15);

/* The pieces that go behind the console, or the others. */
void draw_strand(const Strand &s, int which, bool behind, float line, float strength);
/* A point of light on it, t of the way down. */
void draw_light(const Strand &s, bool behind, float t, float r);
void draw_bell(const Body &body, const View &view, float line, float glow);
/* lamp: where the jellyfish's light is, and how strong; on: the console's own; inside: draws
 * what is in it, given `with`. */
void draw_console(const View &view, const Stand &stand, Vec lamp, float strength, float on, float line,
                  void (*inside)(const View &, const Stand &, const void *) = nullptr, const void *with = nullptr);
void draw_spot(gfx::Point p, float r, uint32_t color);

} // namespace jelly
} // namespace ui
