/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_THEMES_V1: a theme's colours. The screens go on asking for the colours they
 * always had; each is turned here on its way to the GPU, into what the theme has for it. So no
 * screen knows of themes, and a new screen has them all. Pure arithmetic, no GPU in it.
 */
#pragma once

#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gfx {

/* 0xRRGGBB each. */
struct Tone {
    bool plain = true;                  /* everything as it is: the rest is not looked at */
    uint32_t dark = 0x000000, light = 0xffffff;     /* what black and white become; greys lie between them */
    uint32_t accent = 0x3a7bff;         /* what the day's own blue and violet become, */
    uint32_t life = 0xff2d3f;           /* the red of a jellyfish, */
    uint32_t bad = 0xff453a, warm = 0xffcf40, good = 0x30d158;      /* any other red; yellow; green */
    uint32_t picture = 0xffffff, wide = 0xffffff;   /* what a picture is seen through; one that fills the screen */
    float corner = -1;                  /* how round corners are at most; below 0: as they are */
};

namespace tone {

struct Rgb {
    float c[3];
    static Rgb of(uint32_t v) { return {{(float)((v >> 16) & 255) / 255, (float)((v >> 8) & 255) / 255, (float)(v & 255) / 255}}; }
    uint32_t packed() const
    {
        uint32_t o = 0;
        for (const float v : c)
            o = o << 8 | (uint32_t)(std::max(0.f, std::min(1.f, v)) * 255 + 0.5f);
        return o;
    }
};
inline Rgb mix(const Rgb &a, const Rgb &b, float t)
{
    Rgb o;
    for (int i = 0; i < 3; i++)
        o.c[i] = a.c[i] + (b.c[i] - a.c[i]) * t;
    return o;
}

/* The colour in that theme. life: it is something of a jellyfish that is drawn. */
inline Rgb turned(const Rgb &in, const Tone &t, bool life)
{
    if (t.plain)
        return in;
    const float r = in.c[0], g = in.c[1], b = in.c[2];
    const float hi = std::max(r, std::max(g, b)), lo = std::min(r, std::min(g, b)), chroma = hi - lo;
    const float v = 0.30f * r + 0.59f * g + 0.11f * b;
    const Rgb dark = Rgb::of(t.dark), light = Rgb::of(t.light);
    const Rgb grey = mix(dark, light, v * (1.2f - 0.2f * v));
    if (chroma <= 0.10f)
        return grey;
    float hue = hi == r ? (g - b) / chroma : hi == g ? 2 + (b - r) / chroma : 4 + (r - g) / chroma;     /* 0 red, 1 yellow, 2 green, 4 blue */
    hue = hue < 0 ? hue + 6 : hue;
    const uint32_t c = hue < 0.35f || hue > 5.5f ? life ? t.life : t.bad : hue < 1.4f ? t.warm : hue < 2.8f ? t.good : t.accent;
    const float pale = std::max(0.f, lo / hi - 0.2f) * 0.94f;
    Rgb full = mix(Rgb::of(c), light, pale);
    for (int i = 0; i < 3; i++)
        full.c[i] = full.c[i] * hi + dark.c[i] * (1 - hi);
    return mix(grey, full, std::min(1.f, (chroma - 0.10f) / 0.25f));
}

} // namespace tone

/* What is drawn, `t` of the way from one theme to another. Pure black stays what it is: that is
 * where nothing is, beside a film. */
inline uint32_t toned(uint32_t argb, const Tone &a, const Tone &b, float t, bool life)
{
    if ((a.plain && b.plain) || !(argb >> 24) || !(argb & 0xffffffu))
        return argb;
    const tone::Rgb in = tone::Rgb::of(argb);
    tone::Rgb out = t < 1 ? tone::turned(in, a, life) : tone::turned(in, b, life);
    if (t > 0 && t < 1)
        out = tone::mix(out, tone::turned(in, b, life), t);
    return (argb & 0xff000000u) | out.packed();
}

/* What a picture is seen through there. */
inline uint32_t toned_picture(const Rect &r, const Tone &a, const Tone &b, float t)
{
    const bool wide = r.w >= 0.9f * W && r.h >= 0.8f * H;
    const uint32_t from = a.plain ? 0xffffffu : wide ? a.wide : a.picture, to = b.plain ? 0xffffffu : wide ? b.wide : b.picture;
    return 0xff000000u | tone::mix(tone::Rgb::of(from), tone::Rgb::of(to), t).packed();
}

/* ...and so much nearer to how it is. */
inline uint32_t brighter(uint32_t tint, float much)
{
    return much <= 0 ? tint : 0xff000000u | tone::mix(tone::Rgb::of(tint), tone::Rgb::of(0xffffff), std::min(1.f, much)).packed();
}

/* Corners; what is round stays round. */
inline float toned_radius(const Rect &r, float radius, const Tone &a, const Tone &b, float t)
{
    const float side = std::min(r.w, r.h);
    if (radius <= 3 || (radius >= side / 2 - 1 && std::max(r.w, r.h) < 1.25f * side))
        return radius;
    const auto in = [&](const Tone &o) { return o.plain || o.corner < 0 ? radius : std::min(radius, std::max(3.f, o.corner)); };
    return in(a) + (in(b) - in(a)) * t;
}

} // namespace gfx
