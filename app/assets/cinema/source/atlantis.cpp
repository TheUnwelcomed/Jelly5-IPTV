/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_CINEMA_V1: the cinema of Atlantis (theme Premiere). Plato has written down what
 * the place was like (Critias, 113-121): rings of land and of sea about a hill, and on it a temple to
 * Poseidon that was covered with silver, its pinnacles with gold; inside ivory, gold, and orichalcum,
 * that shone like fire and that nobody has seen since; and statues of gold as high as its roof. None
 * of that grows old. When it went down its lights never went out, there is a screen between the
 * columns, and what sits in the velvet now is jellyfish. Over it, in the oldest Greek there is
 * writing of, is whose it was: po-se-da-o. One statue is his; the other is of Zeus, who had the last
 * word.
 *
 * It is a place that was built and lit, once, by this program, a small path tracer. What it writes is
 * the light, in layers: the little there is of the water's own, a flash of lightning far above, what
 * the screen throws out into the ruins, the lamps with the orichalcum, and all that glows down there
 * by itself. The app adds them up, each as strong and in the colour it is just then
 * (ui/world_premiere.cpp).
 *
 * What is painted there is in the manner of the painters of Athens (attic.py): it has to be made first.
 * (The signs have the shapes of Noto Sans Linear B, SIL Open Font License 1.1.)
 *
 *   c++ -O3 -march=native -ffast-math -std=c++17 atlantis.cpp -o atlantis -lpthread
 *   ./atlantis WIDTH HEIGHT SAMPLES OUT PAINTED [X0 Y0 X1 Y1]     writes OUT-*.pfm and OUT.txt; develop.py makes the pictures
 */
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

static constexpr float kPi = 3.14159265f;
struct V { float x = 0, y = 0, z = 0; };
static inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V operator*(V a, float k) { return {a.x * k, a.y * k, a.z * k}; }
static inline V operator*(V a, V b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float len(V a) { return std::sqrt(dot(a, a)); }
static inline V unit(V a) { const float l = len(a); return l > 1e-12f ? a * (1 / l) : V{0, 1, 0}; }
static inline V mix(V a, V b, float t) { return a + (b - a) * t; }
static inline float mix(float a, float b, float t) { return a + (b - a) * t; }
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline float smooth(float a, float b, float v) { const float t = clamp01((v - a) / (b - a)); return t * t * (3 - 2 * t); }

/* --- chance and noise ------------------------------------------------------------------------- */

static inline uint32_t mangle(uint32_t v) { v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; v ^= v >> 16; return v; }
static inline float hash1(uint32_t v) { return (float)(mangle(v) >> 8) / 16777216.f; }
struct Rng {
    uint32_t s;
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.f; }
};
static inline float lattice(int x, int y, int z) { return hash1((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u); }
static float noise(V p)
{
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const int x = (int)fx, y = (int)fy, z = (int)fz;
    float u = p.x - fx, v = p.y - fy, w = p.z - fz;
    u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v), w = w * w * (3 - 2 * w);
    const auto e = [&](int a, int b, int c) { return lattice(x + a, y + b, z + c); };
    return mix(mix(mix(e(0, 0, 0), e(1, 0, 0), u), mix(e(0, 1, 0), e(1, 1, 0), u), v), mix(mix(e(0, 0, 1), e(1, 0, 1), u), mix(e(0, 1, 1), e(1, 1, 1), u), v), w);
}
static float fbm(V p, int octaves = 4)
{
    float a = 0.5f, sum = 0, all = 0;
    for (int i = 0; i < octaves; i++) {
        sum += a * noise(p), all += a;
        a *= 0.5f, p = p * 2.03f + V{11.3f, 5.1f, 7.7f};
    }
    return sum / all;
}

/* --- what there is, in triangles ------------------------------------------------------------------ */

enum Mat : uint8_t { Marble, Silver, Ivory, Frieze, Gold, Shell, Velvet, Cloth, Sand, Mosaic, Clay, City, CoralA, CoralB, CoralC, CoralD, Weed, WeedB, Canvas, Dark, Fire, Bulb, Glow, GlowV, GlowG, GlowP, Lit, LitB };
struct Tri { V a, e1, e2, na, nb, nc; float uv[6]; Mat m; uint8_t near; int8_t paint; };
static std::vector<Tri> s_tri;
static uint8_t s_near = 0;                  /* what is built now is of the row the viewer sits behind */
static bool s_seat = false;                 /* seen from a seat in the middle of it, all round (seat.cpp) */

/* What is painted, and where on it a place is: from its place on the thing, and in the room. */
struct Painted { int w = 0, h = 0; std::vector<uint8_t> rgb; };
enum { Beam, Gable, Floor, Vase, Key, GoldKey, Leaves, Paints };
static Painted s_paint[Paints];
static int s_brush = -1;
static std::function<V(float, float, V)> s_map;
static bool load(const std::string &name, Painted &o)
{
    FILE *f = std::fopen(name.c_str(), "rb");
    int max = 0;
    if (!f || std::fscanf(f, "P6 %d %d %d", &o.w, &o.h, &max) != 3)
        return false;
    std::fgetc(f);
    o.rgb.resize((size_t)o.w * o.h * 3);
    const bool all = std::fread(o.rgb.data(), 1, o.rgb.size(), f) == o.rgb.size();
    std::fclose(f);
    return all;
}

struct Mesh {
    std::vector<V> uv;                      /* (with a brush in hand) */
    std::vector<V> p;
    std::vector<int> t;
    Mat m = Marble;
    int add(V v) { p.push_back(v); return (int)p.size() - 1; }
    void quad(int a, int b, int c, int d) { t.insert(t.end(), {a, b, c, a, c, d}); }
    /* soft: seen as round; else each face by itself */
    void done(bool soft = true, std::function<V(V)> place = nullptr)
    {
        if (place)
            for (V &v : p)
                v = place(v);
        std::vector<V> n(p.size());
        for (size_t i = 0; i + 2 < t.size(); i += 3) {
            const V f = cross(p[t[i + 1]] - p[t[i]], p[t[i + 2]] - p[t[i]]);
            for (int k = 0; k < 3; k++)
                n[t[i + k]] = n[t[i + k]] + f;
        }
        for (size_t i = 0; i + 2 < t.size(); i += 3) {
            const V a = p[t[i]], b = p[t[i + 1]], c = p[t[i + 2]], f = unit(cross(b - a, c - a));
            if (len(cross(b - a, c - a)) < 1e-10f)
                continue;
            Tri k{a, b - a, c - a, soft ? unit(n[t[i]]) : f, soft ? unit(n[t[i + 1]]) : f, soft ? unit(n[t[i + 2]]) : f, {}, m, s_near, (int8_t)(uv.empty() ? -1 : s_brush)};
            for (int e = 0; e < 3 && !uv.empty(); e++)
                k.uv[2 * e] = uv[t[i + e]].x, k.uv[2 * e + 1] = uv[t[i + e]].y;
            s_tri.push_back(k);
        }
    }
};

/* A surface over u, v in 0..1; keep(u, v): false: there is a hole. */
static void sheet(Mat m, int nu, int nv, const std::function<V(float, float)> &at, const std::function<bool(float, float)> &keep = nullptr, bool flip = false)
{
    Mesh o;
    o.m = m;
    for (int j = 0; j <= nv; j++)
        for (int i = 0; i <= nu; i++) {
            const float u = (float)i / nu, v = (float)j / nv;
            o.add(at(u, v));
            if (s_brush >= 0)
                o.uv.push_back(s_map(u, v, o.p.back()));
        }
    for (int j = 0; j < nv; j++)
        for (int i = 0; i < nu; i++) {
            if (keep && !keep(((float)i + 0.5f) / nu, ((float)j + 0.5f) / nv))
                continue;
            const int a = j * (nu + 1) + i, b = a + 1, c = a + nu + 2, d = a + nu + 1;
            if (flip)
                o.quad(a, d, c, b);
            else
                o.quad(a, b, c, d);
        }
    o.done();
}
static V turned(V p, float yaw, float pitch, float roll)
{
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch), cr = std::cos(roll), sr = std::sin(roll);
    p = {p.x * cr - p.y * sr, p.x * sr + p.y * cr, p.z};
    p = {p.x, p.y * cp - p.z * sp, p.y * sp + p.z * cp};
    return {p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy};
}
/* A box as if it had been worn: e 1 an egg .. 0.2 nearly square; rough: so much out of true. */
static void blob(Mat m, V half, float e, int nu, int nv, const std::function<V(V)> &place, float rough = 0, uint32_t seed = 0)
{
    const auto p = [](float v, float k) { return (v < 0 ? -1.f : 1.f) * std::pow(std::fabs(v), k); };
    Mesh o;
    o.m = m;
    for (int j = 0; j <= nv; j++)
        for (int i = 0; i < nu; i++) {
            const float a = 2 * kPi * (float)i / nu, b = kPi * ((float)j / nv - 0.5f), cb = p(std::cos(b), e);
            V q{half.x * cb * p(std::cos(a), e), half.y * p(std::sin(b), e), half.z * cb * p(std::sin(a), e)};
            if (rough > 0)
                q = q * (1 + rough * (fbm(q * (1.6f / std::max(half.x, half.y)) + V{(float)seed * 3.1f, 7, 1}, 3) - 0.5f) * 2);
            o.add(q);
        }
    for (int j = 0; j < nv; j++)
        for (int i = 0; i < nu; i++)
            o.quad(j * nu + i, (j + 1) * nu + i, (j + 1) * nu + (i + 1) % nu, j * nu + (i + 1) % nu);
    o.done(true, place);
}
/* Turned on a lathe: {how far out, how high}. */
static void lathe(Mat m, const std::vector<std::pair<float, float>> &form, int round, const std::function<V(V)> &place, float flutes = 0, int many = 0)
{
    Mesh o;
    o.m = m;
    for (const auto &f : form)
        for (int i = 0; i < round; i++) {
            const float a = 2 * kPi * (float)i / round, r = f.first * (1 - flutes * (0.5f + 0.5f * std::cos(a * (float)many)));
            o.add({r * std::cos(a), f.second, r * std::sin(a)});
        }
    for (int j = 0; j + 1 < (int)form.size(); j++)
        for (int i = 0; i < round; i++)
            o.quad(j * round + i, (j + 1) * round + i, (j + 1) * round + (i + 1) % round, j * round + (i + 1) % round);
    o.done(true, place);
}
/* The same, and painted round it: from u0 on so many times, from v0 at its top to v1. */
static void painted(int brush, const std::vector<std::pair<float, float>> &form, const std::function<V(V)> &place, float times, float v0, float v1, float u0 = 0)
{
    s_brush = brush;
    s_map = [=](float u, float v, V) { return V{u0 + times * u, mix(v1, v0, v), 0}; };
    std::vector<float> at{0};
    for (size_t i = 1; i < form.size(); i++)
        at.push_back(at.back() + std::hypot(form[i].first - form[i - 1].first, form[i].second - form[i - 1].second));
    sheet(Marble, 96, 56, [&](float u, float v) {
        const float l = v * at.back(), a = 2 * kPi * u;
        size_t i = 0;
        while (i + 2 < at.size() && at[i + 1] < l)
            i++;
        const float t = clamp01((l - at[i]) / std::max(1e-6f, at[i + 1] - at[i])), r = mix(form[i].first, form[i + 1].first, t);
        return place({r * std::cos(a), mix(form[i].second, form[i + 1].second, t), r * std::sin(a)});
    });
    s_brush = -1;
}
/* A strip with one of the borders on it, from a to b, so high; `up` is where its top is. */
static void border(int brush, V a, V b, V up, float each)
{
    s_brush = brush;
    const float times = std::max(1.f, std::round(len(b - a) / each * 9)) / 9;
    s_map = [=](float u, float v, V) { return V{u * times, 1 - v, 0}; };
    sheet(Marble, 40, 2, [&](float u, float v) { return mix(a, b, u) + up * v; });
    s_brush = -1;
}

static void tube(Mat m, const std::vector<V> &way, const std::function<float(float)> &thick, int round = 6)
{
    if (way.size() < 2)
        return;
    Mesh o;
    o.m = m;
    V side = unit(cross(way[1] - way[0], V{0.31f, 0.2f, 0.93f}));
    for (size_t j = 0; j < way.size(); j++) {
        const V d = unit(way[std::min(j + 1, way.size() - 1)] - way[j ? j - 1 : 0]);
        side = unit(side - d * dot(side, d));
        const V b = cross(d, side);
        const float r = thick((float)j / (float)(way.size() - 1));
        for (int i = 0; i < round; i++) {
            const float a = 2 * kPi * (float)i / round;
            o.add(way[j] + (side * std::cos(a) + b * std::sin(a)) * r);
        }
    }
    for (size_t j = 0; j + 1 < way.size(); j++)
        for (int i = 0; i < round; i++)
            o.quad((int)j * round + i, (int)j * round + (i + 1) % round, (int)(j + 1) * round + (i + 1) % round, (int)(j + 1) * round + i);
    o.done();
}
static void box(Mat m, V half, const std::function<V(V)> &place)
{
    Mesh o;
    o.m = m;
    for (int f = 0; f < 6; f++) {
        const int ax = f / 2;
        const float s = f % 2 ? 1.f : -1.f;
        const int n = (int)o.p.size();
        for (int k = 0; k < 4; k++) {
            const float a = k == 1 || k == 2 ? 1.f : -1.f, b = k > 1 ? 1.f : -1.f;
            const V q = ax == 0 ? V{s, a * s, b} : ax == 1 ? V{b, s, a * s} : V{a * s, b, s};
            o.add({q.x * half.x, q.y * half.y, q.z * half.z});
        }
        o.quad(n, n + 1, n + 2, n + 3);
    }
    o.done(false, place);
}

/* --- the place ------------------------------------------------------------------------------------------ */

static constexpr float kScreenX = 7.35f, kScreen0 = 2.35f, kScreen1 = 10.62f, kScreenZ = 15.6f;
static constexpr float kFront = 14.2f, kTop = 11.9f;       /* where the columns stand, and how high they are */
static V s_eye{0, 4.35f, -15.2f};
static constexpr float kWide = 34.4f, kUp = 2.7f;          /* half of what it sees, and how high it looks: degrees */
static std::vector<std::pair<std::string, V>> s_mark;      /* places the app has a use for */

static float floor_at(float x, float z)
{
    const float far = std::hypot(x, z - 3.5f), out = smooth(10, 26, far);
    return 0.10f * fbm({x * 0.5f, 3, z * 0.5f}, 3) + 0.035f * std::sin(x * 1.1f + 2.2f * z + 3 * fbm({x * 0.3f, 1, z * 0.3f}, 2)) * smooth(0.45f, 0.65f, fbm({x * 0.12f, 6, z * 0.12f}, 2))
        + 2.4f * out * fbm({x * 0.06f, 5, z * 0.06f}, 3) + 0.60f * smooth(7, 12, std::fabs(x)) * fbm({x * 0.35f, 8, z * 0.35f}, 3) * smooth(-4, 3, z) - 0.06f;
}

/* Growth: from there, that way. */
static void coral(Mat m, V at, V way, float l, float r, int more, Rng &g)
{
    std::vector<V> p{at};
    V d = way;
    for (int i = 0; i < 3; i++) {
        d = unit(d + V{g() - 0.5f, g() - 0.4f, g() - 0.5f} * 0.35f);
        p.push_back(p.back() + d * (l / 3));
    }
    tube(m, p, [&](float t) { return r * (1 - 0.25f * t); }, more > 1 ? 7 : 5);
    if (more <= 0) {
        blob(m, {r * 0.95f, r * 1.3f, r * 0.95f}, 1, 6, 4, [&](V q) { return q + p.back(); });
        return;
    }
    const int many = 2 + (g() < 0.45f);
    for (int i = 0; i < many; i++)
        coral(m, p.back(), unit(d + V{g() - 0.5f, 0.25f * g(), g() - 0.5f} * 1.35f), l * (0.66f + 0.2f * g()), r * 0.74f, more - 1, g);
}
static void fan(Mat m, V at, float size, float yaw, Rng &g)     /* flat, and very fine */
{
    std::function<void(V, float, float, float, int)> branch = [&](V p, float a, float l, float r, int more) {
        const V q = p + turned({std::sin(a) * l, std::cos(a) * l, 0.05f * l * (g() - 0.5f)}, yaw, 0, 0);
        tube(m, {p, q}, [&](float t) { return r * (1 - 0.3f * t); }, 4);
        if (more <= 0)
            return;
        for (int i = 0; i < 2 + (g() < 0.4f); i++)
            branch(q, a + (g() - 0.5f) * 1.5f, l * (0.70f + 0.2f * g()), r * 0.70f, more - 1);
    };
    for (int i = 0; i < 3; i++)
        branch(at, (g() - 0.5f) * 1.2f, size * 0.32f, size * 0.022f, 6);
}
static void sponge(Mat m, V at, float size, Rng &g)
{
    const int n = 3 + (int)(4 * g());
    for (int i = 0; i < n; i++) {
        const float h = size * (0.5f + 0.7f * g()), r = size * (0.10f + 0.06f * g()), yaw = 6.28f * g(), lean = 0.35f * g();
        const V p = at + V{(g() - 0.5f) * 0.45f * size, 0, (g() - 0.5f) * 0.45f * size};
        lathe(m, {{r * 0.7f, -0.1f}, {r * 0.85f, 0.3f * h}, {r, 0.75f * h}, {r * 1.08f, h}, {r * 0.95f, h * 1.02f}, {r * 0.72f, 0.96f * h}, {r * 0.6f, 0.5f * h}}, 12, [&](V q) { return turned(q, yaw, lean, 0) + p; });
    }
}
static void brain(Mat m, V at, float r, uint32_t seed)
{
    blob(m, {r, r * 0.72f, r}, 1, 34, 20, [&](V q) {
        const V n = unit(q);
        const float w = std::fabs(std::sin(9 * fbm(n * 2.2f + V{(float)seed, 0, 0}, 3) * 5));
        return q * (1 + 0.06f * w) + at;
    });
}
/* Weed: a ribbon on a stalk; up: grows from below, else it hangs. */
static void weed(Mat m, V at, float l, bool up, Rng &g)
{
    const int n = 14;
    const float lean = 6.28f * g(), far = 0.18f + 0.28f * g(), own = 40 * g();
    std::vector<V> p;
    for (int i = 0; i <= n; i++) {
        const float t = (float)i / n, w = far * t * t * l;
        p.push_back(at + V{std::cos(lean) * w + 0.10f * l * t * (noise({own, t * 3, 1}) - 0.5f), (up ? 1.f : -1.f) * l * t * (1 - 0.12f * t), std::sin(lean) * w + 0.10f * l * t * (noise({own, t * 3, 5}) - 0.5f)});
    }
    tube(m, p, [&](float t) { return 0.011f * (1.2f - t) + 0.003f; }, 4);
    Mesh o;
    o.m = m;
    const int leaves = (int)(l * 9);
    for (int i = 1; i < leaves; i++) {
        const float t = (float)i / (float)leaves, a = 2.4f * (float)i + own, s = (0.15f + 0.10f * g()) * (1.15f - 0.6f * t);
        const int k = std::min(n - 1, (int)(t * n));
        const V b = mix(p[k], p[k + 1], t * n - (float)k), d = unit(V{std::cos(a), up ? 0.55f : -0.65f, std::sin(a)}), side = unit(cross(d, V{0.1f, 1, 0.2f})) * (0.028f + 0.012f * g());
        const int q = o.add(b);
        o.add(b + d * (0.4f * s) + side), o.add(b + d * s + V{0, -0.02f, 0}), o.add(b + d * (0.4f * s) - side);
        o.quad(q, q + 1, q + 2, q + 3);
    }
    o.done(false);
}


/* From a mould: whatever `in` says is inside it (how far outside, that is), in cells so small. */
static void mould(Mat m, V lo, V hi, float cell, const std::function<float(V)> &in, const std::function<V(V)> &place)
{
    const int nx = (int)((hi.x - lo.x) / cell) + 2, ny = (int)((hi.y - lo.y) / cell) + 2, nz = (int)((hi.z - lo.z) / cell) + 2;
    std::vector<float> f((size_t)nx * ny * nz);
    const auto id = [&](int x, int y, int z) { return ((size_t)z * ny + y) * nx + x; };
    std::vector<std::thread> t;
    std::atomic<int> next{0};
    for (int i = 0; i < 2; i++)
        t.emplace_back([&] {
            for (int z; (z = next++) < nz;)
                for (int y = 0; y < ny; y++)
                    for (int x = 0; x < nx; x++)
                        f[id(x, y, z)] = in(lo + V{(float)x, (float)y, (float)z} * cell);
        });
    for (std::thread &e : t)
        e.join();
    Mesh o;
    o.m = m;
    std::vector<int> v((size_t)nx * ny * nz, -1);
    for (int z = 0; z + 1 < nz; z++)
        for (int y = 0; y + 1 < ny; y++)
            for (int x = 0; x + 1 < nx; x++) {
                V sum;
                int n = 0;
                for (int e = 0; e < 12; e++) {
                    const int a = e / 4, b = e % 4, c0[3] = {a == 0 ? 0 : b & 1, a == 1 ? 0 : a == 0 ? b & 1 : b >> 1, a == 2 ? 0 : b >> 1};
                    int c1[3] = {c0[0], c0[1], c0[2]};
                    c1[a] = 1;
                    const float p = f[id(x + c0[0], y + c0[1], z + c0[2])], q = f[id(x + c1[0], y + c1[1], z + c1[2])];
                    if ((p < 0) == (q < 0))
                        continue;
                    const float k = p / (p - q);
                    sum = sum + V{mix((float)c0[0], (float)c1[0], k), mix((float)c0[1], (float)c1[1], k), mix((float)c0[2], (float)c1[2], k)}, n++;
                }
                if (n)
                    v[id(x, y, z)] = o.add(lo + (V{(float)x, (float)y, (float)z} + sum * (1.f / (float)n)) * cell);
            }
    for (int z = 1; z + 1 < nz; z++)
        for (int y = 1; y + 1 < ny; y++)
            for (int x = 1; x + 1 < nx; x++)
                for (int a = 0; a < 3; a++) {
                    const float p = f[id(x, y, z)], q = f[id(x + (a == 0), y + (a == 1), z + (a == 2))];
                    if ((p < 0) == (q < 0))
                        continue;
                    const int u[3] = {a == 1 ? 1 : 0, a == 2 ? 1 : 0, a == 0 ? 1 : 0}, w[3] = {a == 2 ? 1 : 0, a == 0 ? 1 : 0, a == 1 ? 1 : 0};
                    const int k0 = v[id(x, y, z)], k1 = v[id(x - u[0], y - u[1], z - u[2])], k2 = v[id(x - u[0] - w[0], y - u[1] - w[1], z - u[2] - w[2])], k3 = v[id(x - w[0], y - w[1], z - w[2])];
                    if (k0 < 0 || k1 < 0 || k2 < 0 || k3 < 0)
                        continue;
                    if (p < 0)
                        o.quad(k0, k1, k2, k3);
                    else
                        o.quad(k0, k3, k2, k1);
                }
    o.done(true, place);
}
static float both(float a, float b, float k) { const float h = clamp01(0.5f + 0.5f * (b - a) / k); return mix(b, a, h) - k * h * (1 - h); }
static float egg(V p, V c, V r)
{
    const V q = p - c, a{q.x / r.x, q.y / r.y, q.z / r.z}, b{a.x / r.x, a.y / r.y, a.z / r.z};
    const float k0 = len(a), k1 = len(b);
    return k1 < 1e-6f ? -std::min(r.x, std::min(r.y, r.z)) : k0 * (k0 - 1) / k1;
}
static float bone(V p, V a, V b, float ra, float rb)       /* from a to b, so thick at each end */
{
    const V d = b - a, q = p - a;
    const float t = clamp01(dot(q, d) / dot(d, d));
    return len(q - d * t) - mix(ra, rb, t);
}

struct Lamp { V at; float strong; int kind; };      /* 0 a bulb, 1 a paler one, 2.. what glows: aqua, violet, green, pink */
static std::vector<Lamp> s_lamp;
static const auto here = [](V at) { return [at](V q) { return q + at; }; };

static void bulb(V at, float r, float strong, bool counts = true)
{
    blob(Bulb, {r, r, r}, 1, 10, 7, here(at));
    if (counts)
        s_lamp.push_back({at, strong, 1});
}
/* Orichalcum, that shines like fire: a line of it. */
static void fire(const std::vector<V> &p, float r, float strong, int every)
{
    tube(Fire, p, [&](float) { return r; }, 6);
    for (size_t i = (size_t)every / 2; i < p.size(); i += (size_t)every)
        s_lamp.push_back({p[i] + V{0, 0.04f, -0.10f - r}, strong, 0});
}

/* A column, whole or as much of it as is left. */
static void column(V foot, float r, float high, bool whole, uint32_t own)
{
    lathe(Marble, {{r * 1.42f, 0}, {r * 1.42f, 0.16f}}, 4, [&](V q) { return turned(q, kPi / 4, 0, 0) + foot; });
    lathe(Marble, {{r * 1.42f, 0.16f}, {0.02f, 0.16f}}, 4, [&](V q) { return turned(q, kPi / 4, 0, 0) + foot; });
    lathe(Marble, {{r * 1.24f, 0.14f}, {r * 1.30f, 0.22f}, {r * 1.24f, 0.31f}, {r * 1.08f, 0.36f}, {r * 1.10f, 0.42f}, {r * 1.18f, 0.48f}, {r * 1.08f, 0.55f}, {r, 0.60f}}, 48, here(foot));
    const float end = whole ? high - 1.25f : high;
    std::vector<std::pair<float, float>> p;
    for (int i = 0; i <= 26; i++) {
        const float t = (float)i / 26;
        p.push_back({r * (1 - 0.17f * t * t), mix(0.60f, end, t)});
    }
    lathe(whole ? Ivory : Marble, p, 120, [&](V q) {
        if (!whole)                     /* broken off: not straight across */
            q.y -= smooth(end - 1.3f, end, q.y) * (0.9f * fbm({q.x * 1.6f, (float)own, q.z * 1.6f}, 3) + 0.30f * q.x / r);
        return q + foot;
    }, 0.085f, 20);
    const float q = r * 0.83f;
    if (!whole) {
        lathe(Marble, {{q, end - 0.02f}, {q * 0.6f, end + 0.06f}, {0.02f, end}}, 40, [&](V v) { v.y -= 0.9f * fbm({v.x * 1.6f, (float)own, v.z * 1.6f}, 3) + 0.30f * v.x / r; return v + foot; });
        return;
    }
    /* its foot part painted, with rings that shine; and a ribbon of gold that winds up it */
    painted(Vase, {{r * 1.05f, 0.62f}, {r * 1.035f, 1.7f}, {r * 1.02f, 2.9f}}, here(foot), 1, 0.325f, 0.885f, 0.22f + 0.13f * (float)own);
    for (const float y : {0.62f, 2.92f, end - 0.18f}) {
        std::vector<V> ring;
        for (int k = 0; k <= 40; k++)
            ring.push_back(foot + V{1.06f * r * (y > 4 ? 0.86f : 1.f) * std::cos(2 * kPi * (float)k / 40), y, 1.06f * r * (y > 4 ? 0.86f : 1.f) * std::sin(2 * kPi * (float)k / 40)});
        tube(Fire, ring, [](float) { return 0.028f; }, 6);
        s_lamp.push_back({foot + V{0, y, -r - 0.22f}, 0.55f, 0});
    }
    for (const float o : {0.f, kPi}) {
        std::vector<V> wind;
        for (int k = 0; k <= 180; k++) {
            const float t = (float)k / 180, y = mix(2.95f, end - 0.2f, t), a = o + 2 * kPi * 2.2f * t, l = r * (1 - 0.17f * std::pow((y - 0.6f) / (end - 0.6f), 2.f)) + 0.004f;
            wind.push_back(foot + V{l * std::cos(a), y, l * std::sin(a)});
        }
        tube(Gold, wind, [&](float) { return 0.050f * r; }, 6);
    }
    /* its head: a ring of gold, a cushion, and a curl to each side of it, before and behind */
    lathe(Gold, {{q, end}, {q * 1.12f, end + 0.05f}, {q, end + 0.12f}}, 40, here(foot));
    lathe(Gold, {{q * 0.98f, end + 0.12f}, {q * 1.12f, end + 0.32f}, {q * 1.34f, end + 0.50f}, {q * 1.28f, end + 0.60f}, {0.02f, end + 0.62f}}, 72, here(foot), 0.14f, 18);
    blob(Ivory, {q * 1.50f, 0.20f, q * 1.04f}, 0.28f, 30, 12, here(foot + V{0, end + 0.92f, 0}));
    for (const float s : {-1.f, 1.f}) {
        const V eye = foot + V{s * q * 1.50f, end + 0.66f, 0};
        lathe(Ivory, {{0.02f, -q * 1.02f}, {q * 0.56f, -q * 1.02f}, {q * 0.56f, -q * 0.92f}, {q * 0.40f, 0}, {q * 0.56f, q * 0.92f}, {q * 0.56f, q * 1.02f}, {0.02f, q * 1.02f}}, 34, [&](V v) { return V{v.x, v.z, v.y} + eye; });
        for (const float z : {-1.f, 1.f}) {
            std::vector<V> c;
            for (int k = 0; k <= 64; k++) {
                const float t = (float)k / 64, w = kPi / 2 + s * z * -z * 5.2f * kPi * t, l = q * 0.56f * std::pow(1 - t, 0.85f);
                c.push_back(eye + V{l * std::cos(w), l * std::sin(w), z * q * 1.04f});
            }
            tube(Gold, c, [&](float t) { return 0.060f * q * (1.25f - 0.55f * t); }, 6);
            blob(Fire, {q * 0.085f, q * 0.085f, q * 0.06f}, 1, 10, 8, here(eye + V{0, 0, z * q * 1.05f}));
        }
    }
    box(Silver, {q * 1.62f, 0.11f, q * 1.62f}, here(foot + V{0, high - 0.11f, 0}));
}

/* Signs of the oldest writing there is of Greek (Linear B), one high: po se da o, di we, ne. */
static const std::vector<std::vector<V>> kSigns[7] = {
    {{{0.47f, 0, 0}, {0.383f, 0, 0}, {0.383f, 0.603f, 0}, {0.087f, 0.603f, 0}, {0.087f, 0.51f, 0}, {0, 0.51f, 0}, {0, 1, 0}, {0.087f, 1, 0}, {0.087f, 0.875f, 0}, {0.557f, 0.875f, 0}, {0.557f, 0.796f, 0}, {0.087f, 0.796f, 0}, {0.087f, 0.681f, 0}, {0.47f, 0.681f, 0}}},
    {{{0.581f, 0.603f, 0}, {0.087f, 0.603f, 0}, {0.087f, 0, 0}, {0, 0, 0}, {0, 1, 0}, {0.087f, 1, 0}, {0.087f, 0.681f, 0}, {0.581f, 0.681f, 0}}, {{0.419f, 0.76f, 0}, {0.331f, 0.76f, 0}, {0.331f, 1, 0}, {0.419f, 1, 0}}, {{0.581f, 0.76f, 0}, {0.494f, 0.76f, 0}, {0.494f, 1, 0}, {0.581f, 1, 0}}, {{0.256f, 0.76f, 0}, {0.169f, 0.76f, 0}, {0.169f, 1, 0}, {0.256f, 1, 0}}},
    {{{0.404f, 0.506f, 0}, {0.087f, 0.506f, 0}, {0.087f, 0, 0}, {0, 0, 0}, {0, 1, 0}, {0.087f, 1, 0}, {0.087f, 0.585f, 0}, {0.404f, 0.585f, 0}}},
    {{{0.186f, 1, 0}, {0.201f, 0.999f, 0}, {0.214f, 0.997f, 0}, {0.227f, 0.993f, 0}, {0.238f, 0.988f, 0}, {0.249f, 0.98f, 0}, {0.258f, 0.972f, 0}, {0.267f, 0.962f, 0}, {0.275f, 0.951f, 0}, {0.283f, 0.94f, 0}, {0.291f, 0.927f, 0}, {0.298f, 0.914f, 0}, {0.305f, 0.9f, 0}, {0.312f, 0.885f, 0}, {0.318f, 0.87f, 0}, {0.325f, 0.855f, 0}, {0.332f, 0.839f, 0}, {0.339f, 0.823f, 0}, {0.346f, 0.807f, 0}, {0.354f, 0.791f, 0}, {0.362f, 0.775f, 0}, {0.37f, 0.759f, 0}, {0.38f, 0.744f, 0}, {0.389f, 0.728f, 0}, {0.4f, 0.714f, 0}, {0.411f, 0.7f, 0}, {0.424f, 0.686f, 0}, {0.438f, 0.674f, 0}, {0.453f, 0.662f, 0}, {0.468f, 0.652f, 0}, {0.486f, 0.642f, 0}, {0.504f, 0.633f, 0}, {0.524f, 0.626f, 0}, {0.546f, 0.621f, 0}, {0.57f, 0.617f, 0}, {0.595f, 0.615f, 0}, {0.621f, 0.614f, 0}, {0.621f, 0, 0}, {0, 0, 0}, {0, 1, 0}}, {{0.374f, 0.85f, 0}, {0.38f, 0.856f, 0}, {0.387f, 0.863f, 0}, {0.395f, 0.869f, 0}, {0.403f, 0.876f, 0}, {0.412f, 0.883f, 0}, {0.421f, 0.889f, 0}, {0.43f, 0.896f, 0}, {0.44f, 0.902f, 0}, {0.449f, 0.908f, 0}, {0.459f, 0.914f, 0}, {0.469f, 0.919f, 0}, {0.479f, 0.924f, 0}, {0.489f, 0.929f, 0}, {0.498f, 0.932f, 0}, {0.508f, 0.935f, 0}, {0.517f, 0.937f, 0}, {0.526f, 0.938f, 0}, {0.535f, 0.939f, 0}, {0.549f, 0.938f, 0}, {0.562f, 0.935f, 0}, {0.575f, 0.931f, 0}, {0.587f, 0.925f, 0}, {0.598f, 0.918f, 0}, {0.609f, 0.909f, 0}, {0.619f, 0.898f, 0}, {0.627f, 0.887f, 0}, {0.633f, 0.875f, 0}, {0.638f, 0.862f, 0}, {0.64f, 0.848f, 0}, {0.641f, 0.834f, 0}, {0.641f, 0.825f, 0}, {0.64f, 0.816f, 0}, {0.637f, 0.807f, 0}, {0.634f, 0.797f, 0}, {0.63f, 0.788f, 0}, {0.626f, 0.778f, 0}, {0.62f, 0.768f, 0}, {0.615f, 0.759f, 0}, {0.608f, 0.75f, 0}, {0.602f, 0.74f, 0}, {0.595f, 0.731f, 0}, {0.588f, 0.723f, 0}, {0.581f, 0.714f, 0}, {0.574f, 0.706f, 0}, {0.567f, 0.698f, 0}, {0.56f, 0.69f, 0}, {0.553f, 0.683f, 0}, {0.546f, 0.676f, 0}, {0.497f, 0.721f, 0}, {0.501f, 0.725f, 0}, {0.506f, 0.729f, 0}, {0.51f, 0.734f, 0}, {0.516f, 0.739f, 0}, {0.521f, 0.744f, 0}, {0.527f, 0.749f, 0}, {0.533f, 0.755f, 0}, {0.538f, 0.761f, 0}, {0.544f, 0.767f, 0}, {0.549f, 0.774f, 0}, {0.554f, 0.78f, 0}, {0.559f, 0.787f, 0}, {0.563f, 0.794f, 0}, {0.566f, 0.801f, 0}, {0.569f, 0.807f, 0}, {0.571f, 0.814f, 0}, {0.572f, 0.821f, 0}, {0.572f, 0.833f, 0}, {0.57f, 0.843f, 0}, {0.564f, 0.852f, 0}, {0.561f, 0.856f, 0}, {0.557f, 0.86f, 0}, {0.552f, 0.863f, 0}, {0.542f, 0.867f, 0}, {0.531f, 0.869f, 0}, {0.518f, 0.867f, 0}, {0.512f, 0.866f, 0}, {0.505f, 0.863f, 0}, {0.498f, 0.86f, 0}, {0.491f, 0.856f, 0}, {0.483f, 0.852f, 0}, {0.476f, 0.847f, 0}, {0.47f, 0.843f, 0}, {0.463f, 0.838f, 0}, {0.456f, 0.832f, 0}, {0.45f, 0.827f, 0}, {0.444f, 0.821f, 0}, {0.438f, 0.816f, 0}, {0.433f, 0.811f, 0}, {0.428f, 0.807f, 0}, {0.424f, 0.803f, 0}, {0.42f, 0.799f, 0}}, {{0.084f, 0.921f, 0}, {0.084f, 0.079f, 0}, {0.534f, 0.079f, 0}, {0.534f, 0.546f, 0}, {0.51f, 0.551f, 0}, {0.488f, 0.557f, 0}, {0.467f, 0.564f, 0}, {0.448f, 0.572f, 0}, {0.429f, 0.581f, 0}, {0.412f, 0.591f, 0}, {0.397f, 0.602f, 0}, {0.382f, 0.614f, 0}, {0.368f, 0.626f, 0}, {0.355f, 0.639f, 0}, {0.343f, 0.652f, 0}, {0.333f, 0.666f, 0}, {0.322f, 0.68f, 0}, {0.313f, 0.695f, 0}, {0.304f, 0.709f, 0}, {0.296f, 0.724f, 0}, {0.288f, 0.738f, 0}, {0.281f, 0.753f, 0}, {0.275f, 0.768f, 0}, {0.268f, 0.782f, 0}, {0.262f, 0.796f, 0}, {0.256f, 0.81f, 0}, {0.251f, 0.823f, 0}, {0.245f, 0.836f, 0}, {0.24f, 0.848f, 0}, {0.234f, 0.859f, 0}, {0.228f, 0.87f, 0}, {0.223f, 0.88f, 0}, {0.217f, 0.889f, 0}, {0.211f, 0.897f, 0}, {0.205f, 0.905f, 0}, {0.198f, 0.911f, 0}, {0.191f, 0.915f, 0}, {0.183f, 0.919f, 0}, {0.175f, 0.921f, 0}, {0.166f, 0.921f, 0}}},
    {{{0.619f, 0.921f, 0}, {0, 0.921f, 0}, {0, 1, 0}, {0.619f, 1, 0}}, {{0.087f, 0.512f, 0}, {0, 0.512f, 0}, {0, 0.85f, 0}, {0.087f, 0.85f, 0}}, {{0.619f, 0.85f, 0}, {0.619f, 0.512f, 0}, {0.531f, 0.512f, 0}, {0.531f, 0.85f, 0}}, {{0.352f, 0.512f, 0}, {0.265f, 0.512f, 0}, {0.265f, 0.85f, 0}, {0.352f, 0.85f, 0}}, {{0.352f, 0, 0}, {0.265f, 0, 0}, {0.265f, 0.444f, 0}, {0.352f, 0.444f, 0}}},
    {{{0, 0.244f, 0}, {0.001f, 0.266f, 0}, {0.003f, 0.287f, 0}, {0.008f, 0.307f, 0}, {0.014f, 0.325f, 0}, {0.022f, 0.343f, 0}, {0.031f, 0.36f, 0}, {0.042f, 0.377f, 0}, {0.054f, 0.392f, 0}, {0.067f, 0.407f, 0}, {0.08f, 0.422f, 0}, {0.095f, 0.435f, 0}, {0.111f, 0.449f, 0}, {0.127f, 0.462f, 0}, {0.144f, 0.474f, 0}, {0.161f, 0.487f, 0}, {0.179f, 0.499f, 0}, {0.197f, 0.51f, 0}, {0.215f, 0.522f, 0}, {0.233f, 0.533f, 0}, {0.251f, 0.545f, 0}, {0.268f, 0.557f, 0}, {0.285f, 0.568f, 0}, {0.302f, 0.58f, 0}, {0.318f, 0.592f, 0}, {0.334f, 0.604f, 0}, {0.349f, 0.617f, 0}, {0.363f, 0.63f, 0}, {0.375f, 0.644f, 0}, {0.387f, 0.658f, 0}, {0.398f, 0.673f, 0}, {0.408f, 0.688f, 0}, {0.415f, 0.704f, 0}, {0.421f, 0.721f, 0}, {0.426f, 0.738f, 0}, {0.428f, 0.756f, 0}, {0.429f, 0.776f, 0}, {0.428f, 0.795f, 0}, {0.425f, 0.813f, 0}, {0.42f, 0.831f, 0}, {0.413f, 0.847f, 0}, {0.403f, 0.863f, 0}, {0.392f, 0.879f, 0}, {0.379f, 0.892f, 0}, {0.363f, 0.903f, 0}, {0.344f, 0.912f, 0}, {0.324f, 0.918f, 0}, {0.301f, 0.922f, 0}, {0.276f, 0.923f, 0}, {0.252f, 0.922f, 0}, {0.23f, 0.918f, 0}, {0.21f, 0.912f, 0}, {0.191f, 0.904f, 0}, {0.173f, 0.893f, 0}, {0.157f, 0.88f, 0}, {0.142f, 0.864f, 0}, {0.128f, 0.846f, 0}, {0.115f, 0.825f, 0}, {0.102f, 0.801f, 0}, {0.09f, 0.774f, 0}, {0.079f, 0.745f, 0}, {0.005f, 0.768f, 0}, {0.011f, 0.787f, 0}, {0.018f, 0.805f, 0}, {0.026f, 0.823f, 0}, {0.035f, 0.841f, 0}, {0.045f, 0.859f, 0}, {0.056f, 0.877f, 0}, {0.068f, 0.894f, 0}, {0.081f, 0.911f, 0}, {0.095f, 0.926f, 0}, {0.111f, 0.94f, 0}, {0.127f, 0.953f, 0}, {0.145f, 0.965f, 0}, {0.163f, 0.976f, 0}, {0.183f, 0.985f, 0}, {0.204f, 0.991f, 0}, {0.226f, 0.996f, 0}, {0.249f, 0.999f, 0}, {0.273f, 1, 0}, {0.3f, 0.999f, 0}, {0.325f, 0.997f, 0}, {0.349f, 0.992f, 0}, {0.37f, 0.986f, 0}, {0.391f, 0.978f, 0}, {0.409f, 0.969f, 0}, {0.426f, 0.958f, 0}, {0.442f, 0.946f, 0}, {0.455f, 0.933f, 0}, {0.468f, 0.919f, 0}, {0.479f, 0.904f, 0}, {0.488f, 0.887f, 0}, {0.496f, 0.87f, 0}, {0.503f, 0.852f, 0}, {0.508f, 0.834f, 0}, {0.512f, 0.815f, 0}, {0.514f, 0.796f, 0}, {0.515f, 0.776f, 0}, {0.514f, 0.753f, 0}, {0.511f, 0.731f, 0}, {0.507f, 0.711f, 0}, {0.501f, 0.691f, 0}, {0.493f, 0.672f, 0}, {0.484f, 0.655f, 0}, {0.473f, 0.638f, 0}, {0.461f, 0.622f, 0}, {0.448f, 0.606f, 0}, {0.434f, 0.591f, 0}, {0.419f, 0.577f, 0}, {0.404f, 0.563f, 0}, {0.387f, 0.55f, 0}, {0.37f, 0.537f, 0}, {0.353f, 0.525f, 0}, {0.336f, 0.512f, 0}, {0.318f, 0.501f, 0}, {0.3f, 0.489f, 0}, {0.282f, 0.478f, 0}, {0.264f, 0.466f, 0}, {0.247f, 0.455f, 0}, {0.23f, 0.443f, 0}, {0.213f, 0.431f, 0}, {0.196f, 0.42f, 0}, {0.181f, 0.408f, 0}, {0.166f, 0.395f, 0}, {0.152f, 0.382f, 0}, {0.139f, 0.369f, 0}, {0.127f, 0.356f, 0}, {0.116f, 0.342f, 0}, {0.107f, 0.328f, 0}, {0.099f, 0.312f, 0}, {0.093f, 0.296f, 0}, {0.089f, 0.28f, 0}, {0.086f, 0.262f, 0}, {0.085f, 0.244f, 0}, {0.087f, 0.216f, 0}, {0.091f, 0.191f, 0}, {0.097f, 0.168f, 0}, {0.106f, 0.148f, 0}, {0.118f, 0.131f, 0}, {0.132f, 0.116f, 0}, {0.148f, 0.104f, 0}, {0.166f, 0.094f, 0}, {0.186f, 0.087f, 0}, {0.208f, 0.081f, 0}, {0.231f, 0.078f, 0}, {0.256f, 0.077f, 0}, {0.276f, 0.078f, 0}, {0.295f, 0.082f, 0}, {0.314f, 0.088f, 0}, {0.332f, 0.097f, 0}, {0.35f, 0.108f, 0}, {0.368f, 0.122f, 0}, {0.385f, 0.139f, 0}, {0.401f, 0.16f, 0}, {0.417f, 0.185f, 0}, {0.432f, 0.215f, 0}, {0.447f, 0.248f, 0}, {0.461f, 0.285f, 0}, {0.537f, 0.256f, 0}, {0.522f, 0.218f, 0}, {0.505f, 0.183f, 0}, {0.487f, 0.151f, 0}, {0.467f, 0.121f, 0}, {0.446f, 0.094f, 0}, {0.423f, 0.07f, 0}, {0.398f, 0.048f, 0}, {0.372f, 0.031f, 0}, {0.344f, 0.017f, 0}, {0.315f, 0.008f, 0}, {0.285f, 0.002f, 0}, {0.252f, 0, 0}, {0.215f, 0.002f, 0}, {0.18f, 0.007f, 0}, {0.148f, 0.015f, 0}, {0.118f, 0.026f, 0}, {0.092f, 0.041f, 0}, {0.068f, 0.059f, 0}, {0.047f, 0.081f, 0}, {0.03f, 0.106f, 0}, {0.017f, 0.135f, 0}, {0.008f, 0.168f, 0}, {0.002f, 0.204f, 0}}},
    {{{0.698f, 0.753f, 0}, {0.697f, 0.733f, 0}, {0.693f, 0.715f, 0}, {0.686f, 0.697f, 0}, {0.676f, 0.681f, 0}, {0.664f, 0.666f, 0}, {0.648f, 0.652f, 0}, {0.631f, 0.64f, 0}, {0.612f, 0.63f, 0}, {0.592f, 0.622f, 0}, {0.571f, 0.616f, 0}, {0.548f, 0.613f, 0}, {0.524f, 0.612f, 0}, {0.51f, 0.612f, 0}, {0.497f, 0.613f, 0}, {0.485f, 0.615f, 0}, {0.473f, 0.617f, 0}, {0.462f, 0.62f, 0}, {0.451f, 0.624f, 0}, {0.441f, 0.628f, 0}, {0.432f, 0.633f, 0}, {0.422f, 0.639f, 0}, {0.414f, 0.646f, 0}, {0.406f, 0.654f, 0}, {0.398f, 0.663f, 0}, {0.395f, 0.655f, 0}, {0.396f, 0.643f, 0}, {0.397f, 0.636f, 0}, {0.397f, 0.628f, 0}, {0.398f, 0.62f, 0}, {0.399f, 0.611f, 0}, {0.399f, 0.599f, 0}, {0.4f, 0.586f, 0}, {0.4f, 0.571f, 0}, {0.4f, 0.554f, 0}, {0.4f, 0.535f, 0}, {0.4f, 0, 0}, {0.314f, 0, 0}, {0.314f, 0.535f, 0}, {0.314f, 0.548f, 0}, {0.314f, 0.559f, 0}, {0.314f, 0.57f, 0}, {0.314f, 0.579f, 0}, {0.314f, 0.587f, 0}, {0.315f, 0.6f, 0}, {0.316f, 0.612f, 0}, {0.316f, 0.622f, 0}, {0.318f, 0.631f, 0}, {0.319f, 0.642f, 0}, {0.32f, 0.655f, 0}, {0.316f, 0.664f, 0}, {0.309f, 0.655f, 0}, {0.302f, 0.647f, 0}, {0.293f, 0.64f, 0}, {0.284f, 0.634f, 0}, {0.274f, 0.629f, 0}, {0.263f, 0.624f, 0}, {0.252f, 0.62f, 0}, {0.24f, 0.617f, 0}, {0.228f, 0.615f, 0}, {0.216f, 0.613f, 0}, {0.203f, 0.612f, 0}, {0.19f, 0.612f, 0}, {0.166f, 0.613f, 0}, {0.144f, 0.616f, 0}, {0.123f, 0.622f, 0}, {0.103f, 0.63f, 0}, {0.085f, 0.64f, 0}, {0.068f, 0.652f, 0}, {0.053f, 0.666f, 0}, {0.041f, 0.681f, 0}, {0.032f, 0.697f, 0}, {0.025f, 0.715f, 0}, {0.021f, 0.733f, 0}, {0.02f, 0.753f, 0}, {0.02f, 0.766f, 0}, {0.021f, 0.778f, 0}, {0.023f, 0.789f, 0}, {0.026f, 0.799f, 0}, {0.029f, 0.809f, 0}, {0.033f, 0.817f, 0}, {0.037f, 0.825f, 0}, {0.041f, 0.832f, 0}, {0.046f, 0.839f, 0}, {0.05f, 0.845f, 0}, {0.054f, 0.851f, 0}, {0.059f, 0.857f, 0}, {0.063f, 0.863f, 0}, {0.066f, 0.869f, 0}, {0.068f, 0.875f, 0}, {0.07f, 0.881f, 0}, {0.071f, 0.887f, 0}, {0.071f, 0.899f, 0}, {0.069f, 0.909f, 0}, {0.063f, 0.917f, 0}, {0.054f, 0.922f, 0}, {0.047f, 0.924f, 0}, {0.038f, 0.926f, 0}, {0.027f, 0.927f, 0}, {0.015f, 0.928f, 0}, {0, 0.928f, 0}, {0.01f, 1, 0}, {0.034f, 0.998f, 0}, {0.055f, 0.995f, 0}, {0.074f, 0.99f, 0}, {0.091f, 0.985f, 0}, {0.106f, 0.978f, 0}, {0.119f, 0.971f, 0}, {0.13f, 0.962f, 0}, {0.139f, 0.952f, 0}, {0.146f, 0.94f, 0}, {0.151f, 0.927f, 0}, {0.154f, 0.912f, 0}, {0.155f, 0.896f, 0}, {0.154f, 0.885f, 0}, {0.153f, 0.874f, 0}, {0.151f, 0.864f, 0}, {0.148f, 0.854f, 0}, {0.145f, 0.846f, 0}, {0.14f, 0.838f, 0}, {0.136f, 0.831f, 0}, {0.131f, 0.824f, 0}, {0.126f, 0.817f, 0}, {0.122f, 0.81f, 0}, {0.117f, 0.804f, 0}, {0.112f, 0.798f, 0}, {0.108f, 0.792f, 0}, {0.105f, 0.785f, 0}, {0.102f, 0.779f, 0}, {0.1f, 0.772f, 0}, {0.099f, 0.764f, 0}, {0.099f, 0.756f, 0}, {0.099f, 0.747f, 0}, {0.101f, 0.738f, 0}, {0.104f, 0.73f, 0}, {0.109f, 0.722f, 0}, {0.114f, 0.715f, 0}, {0.121f, 0.708f, 0}, {0.129f, 0.701f, 0}, {0.138f, 0.696f, 0}, {0.149f, 0.692f, 0}, {0.162f, 0.69f, 0}, {0.176f, 0.688f, 0}, {0.192f, 0.687f, 0}, {0.206f, 0.688f, 0}, {0.22f, 0.688f, 0}, {0.232f, 0.69f, 0}, {0.244f, 0.692f, 0}, {0.255f, 0.695f, 0}, {0.266f, 0.698f, 0}, {0.275f, 0.701f, 0}, {0.285f, 0.705f, 0}, {0.294f, 0.709f, 0}, {0.303f, 0.714f, 0}, {0.311f, 0.718f, 0}, {0.319f, 0.723f, 0}, {0.318f, 0.73f, 0}, {0.318f, 0.738f, 0}, {0.318f, 0.745f, 0}, {0.317f, 0.752f, 0}, {0.316f, 0.759f, 0}, {0.316f, 0.766f, 0}, {0.315f, 0.779f, 0}, {0.314f, 0.793f, 0}, {0.314f, 0.807f, 0}, {0.314f, 0.911f, 0}, {0.248f, 0.911f, 0}, {0.248f, 0.989f, 0}, {0.464f, 0.989f, 0}, {0.464f, 0.911f, 0}, {0.4f, 0.911f, 0}, {0.4f, 0.807f, 0}, {0.4f, 0.793f, 0}, {0.4f, 0.78f, 0}, {0.399f, 0.766f, 0}, {0.398f, 0.753f, 0}, {0.398f, 0.746f, 0}, {0.397f, 0.738f, 0}, {0.396f, 0.731f, 0}, {0.396f, 0.723f, 0}, {0.403f, 0.718f, 0}, {0.411f, 0.714f, 0}, {0.419f, 0.709f, 0}, {0.428f, 0.705f, 0}, {0.437f, 0.701f, 0}, {0.446f, 0.698f, 0}, {0.456f, 0.695f, 0}, {0.467f, 0.692f, 0}, {0.479f, 0.69f, 0}, {0.492f, 0.688f, 0}, {0.506f, 0.688f, 0}, {0.52f, 0.687f, 0}, {0.536f, 0.688f, 0}, {0.551f, 0.69f, 0}, {0.564f, 0.692f, 0}, {0.575f, 0.696f, 0}, {0.584f, 0.701f, 0}, {0.592f, 0.708f, 0}, {0.599f, 0.715f, 0}, {0.604f, 0.722f, 0}, {0.608f, 0.73f, 0}, {0.611f, 0.738f, 0}, {0.613f, 0.747f, 0}, {0.613f, 0.756f, 0}, {0.613f, 0.764f, 0}, {0.612f, 0.772f, 0}, {0.61f, 0.779f, 0}, {0.607f, 0.785f, 0}, {0.604f, 0.792f, 0}, {0.6f, 0.798f, 0}, {0.596f, 0.804f, 0}, {0.591f, 0.81f, 0}, {0.587f, 0.817f, 0}, {0.583f, 0.824f, 0}, {0.578f, 0.831f, 0}, {0.574f, 0.838f, 0}, {0.569f, 0.846f, 0}, {0.566f, 0.854f, 0}, {0.563f, 0.864f, 0}, {0.561f, 0.874f, 0}, {0.56f, 0.885f, 0}, {0.56f, 0.896f, 0}, {0.561f, 0.912f, 0}, {0.564f, 0.927f, 0}, {0.569f, 0.94f, 0}, {0.576f, 0.952f, 0}, {0.586f, 0.962f, 0}, {0.597f, 0.971f, 0}, {0.61f, 0.978f, 0}, {0.626f, 0.985f, 0}, {0.643f, 0.99f, 0}, {0.663f, 0.995f, 0}, {0.685f, 0.998f, 0}, {0.708f, 1, 0}, {0.718f, 0.928f, 0}, {0.704f, 0.928f, 0}, {0.691f, 0.927f, 0}, {0.681f, 0.926f, 0}, {0.672f, 0.924f, 0}, {0.665f, 0.922f, 0}, {0.659f, 0.92f, 0}, {0.652f, 0.913f, 0}, {0.648f, 0.904f, 0}, {0.646f, 0.894f, 0}, {0.648f, 0.881f, 0}, {0.65f, 0.875f, 0}, {0.652f, 0.869f, 0}, {0.655f, 0.863f, 0}, {0.659f, 0.857f, 0}, {0.664f, 0.851f, 0}, {0.668f, 0.845f, 0}, {0.672f, 0.839f, 0}, {0.677f, 0.832f, 0}, {0.681f, 0.825f, 0}, {0.685f, 0.817f, 0}, {0.689f, 0.809f, 0}, {0.693f, 0.799f, 0}, {0.695f, 0.789f, 0}, {0.697f, 0.778f, 0}, {0.698f, 0.766f, 0}}},
};
static float wide_of(int k)
{
    float w = 0;
    for (const auto &c : kSigns[k])
        for (const V &v : c)
            w = std::max(w, v.x);
    return w;
}
static void sign(int k, V at, float h, bool lamps)
{
    const auto in = [&](float x, float y) {
        bool is = false;
        for (const auto &c : kSigns[k])
            for (size_t i = 0, j = c.size() - 1; i < c.size(); j = i++)
                if ((c[i].y > y) != (c[j].y > y) && x < (c[j].x - c[i].x) * (y - c[i].y) / (c[j].y - c[i].y) + c[i].x)
                    is = !is;
        return is;
    };
    const float w = wide_of(k);
    sheet(Fire, (int)(120 * w), 120, [&](float u, float v) { return at + V{u * w * h, v * h, 0}; }, [&](float u, float v) { return in(u * w, v); }, true);
    for (const auto &c : kSigns[k]) {
        std::vector<V> p;
        for (const V &v : c)
            p.push_back(at + v * h + V{0, 0, -0.03f});
        p.push_back(p.front()), p.push_back(p[1]);
        tube(Gold, p, [&](float) { return 0.030f * h; }, 6);
    }
    if (lamps)
        for (int i = 0; i < 5; i++)
            s_lamp.push_back({at + V{w * h / 2, h * (0.1f + 0.2f * (float)i), -0.45f}, 0.42f * h * h, 0});
}
static void word(const std::vector<int> &k, V mid, float h, float gap, bool lamps)
{
    float all = -gap;
    for (const int i : k)
        all += wide_of(i) + gap;
    float x = mid.x - all * h / 2;
    for (const int i : k)
        sign(i, {x, mid.y, mid.z}, h, lamps), x += (wide_of(i) + gap) * h;
}

static void dolphin(V at, float size, float s)
{
    static const float back[7][3] = {{-0.86f, 0.24f, 0.135f}, {-0.62f, 0.52f, 0.215f}, {-0.22f, 0.72f, 0.250f}, {0.20f, 0.70f, 0.205f}, {0.55f, 0.48f, 0.130f}, {0.80f, 0.16f, 0.075f}, {0.93f, -0.12f, 0.042f}};
    const auto leaf = [](V p, V c, V r, float roll, float yaw) { return egg(turned(p - c, yaw, 0, roll), {0, 0, 0}, r); };
    mould(Gold, {-1.35f, -0.42f, -0.42f}, {1.30f, 1.24f, 0.42f}, 1 / 62.f, [&](V p) {
        float d = 1e9f;
        for (int i = 0; i < 6; i++)
            d = both(d, bone(p, {back[i][0], back[i][1], 0}, {back[i + 1][0], back[i + 1][1], 0}, back[i][2], back[i + 1][2]), 0.04f);
        d = both(d, egg(p, {-0.90f, 0.27f, 0}, {0.17f, 0.15f, 0.14f}), 0.05f);
        d = both(d, bone(p, {-0.98f, 0.12f, 0}, {-1.20f, -0.05f, 0}, 0.070f, 0.036f), 0.05f);       /* its beak */
        d = both(d, leaf(p, {0.03f, 1.00f, 0}, {0.075f, 0.20f, 0.028f}, 0.75f, 0), 0.05f);
        for (const float e : {-1.f, 1.f}) {
            d = both(d, leaf(p, {-0.42f, 0.32f, e * 0.23f}, {0.070f, 0.22f, 0.030f}, -0.75f, 0.35f * e), 0.04f);
            d = both(d, leaf(p, {1.03f, -0.24f, e * 0.15f}, {0.085f, 0.040f, 0.19f}, -0.9f, 0.55f * e), 0.05f);
        }
        return d;
    }, [&](V q) { return V{at.x + s * q.x * size, at.y + q.y * size, at.z + q.z * size}; });
}

static void trident(const std::function<V(V)> &put, float l, float r, Mat tips)
{
    const auto line = [&](std::vector<V> p, const std::function<float(float)> &w, Mat m) {
        for (V &v : p)
            v = put(v);
        tube(m, p, w, 10);
    };
    line({{0, 0, 0}, {0, l * 0.4f, 0}, {0, l * 0.8f, 0}}, [&](float) { return r; }, Gold);
    for (const float y : {0.10f, 0.42f, 0.76f})
        line({{0, l * y, 0}, {0, l * y + 1.5f * r, 0}, {0, l * y + 3 * r, 0}}, [&](float t) { return r * (1.25f + 0.35f * std::sin(kPi * t)); }, Gold);
    for (const float s : {-1.f, 0.f, 1.f}) {
        std::vector<V> p;
        for (int k = 0; k <= 14; k++) {
            const float t = (float)k / 14;
            p.push_back({s * l * 0.105f * std::sin(std::min(1.f, 2.4f * t) * kPi / 2), l * (0.76f + (s == 0 ? 0.24f : 0.20f) * t) - (s == 0 ? 0.f : 0.03f * l * std::sin(std::min(1.f, 2.4f * t) * kPi)), 0});
        }
        line(p, [&](float t) { return r * (0.95f - 0.35f * t); }, Gold);
        const V e = p.back();
        for (const float b : {-1.f, 1.f})
            line({e + V{b * 3.0f * r, -1.4f * r, 0}, e + V{b * 1.2f * r, 1.6f * r, 0}, e + V{0, 5.5f * r, 0}}, [&](float t) { return r * (0.35f + 0.55f * std::sin(kPi * (0.15f + 0.6f * t))); }, tips);
        line({e, e + V{0, 2.6f * r, 0}, e + V{0, 6.4f * r, 0}}, [&](float t) { return r * 1.05f * (1.05f - t); }, tips);
        s_lamp.push_back({put(e + V{0, 2 * r, 0}), 2.2f * r / 0.07f, 2});
        s_mark.push_back({"tip", put(e + V{0, 3 * r, 0})});
    }
}

/* A face, as they carved them: a straight nose, blank eyes, a beard in waves. */
static void head(const std::function<V(V)> &put, Mat m = Marble, bool leaves = false)
{
    Mesh o;
    o.m = m;
    constexpr int nu = 260, nv = 200;
    const auto hump = [](float d, float w) { return std::exp(-(d / w) * (d / w)); };
    for (int j = 0; j <= nv; j++)
        for (int i = 0; i < nu; i++) {
            const float a = 2 * kPi * (float)i / nu, e = kPi * ((float)j / nv - 0.5f);
            V p{std::sin(a) * std::cos(e), std::sin(e), std::cos(a) * std::cos(e)};
            const float front = smooth(0.05f, 0.45f, p.z);
            V q{p.x * 0.70f * (1 - 0.16f * smooth(0.0f, -0.9f, p.y)), p.y * 0.98f, p.z * (p.z > 0 ? 0.80f : 0.92f)};
            const float x = q.x, y = q.y, ax = std::fabs(x);
            float out = 0;
            /* the planes of it */
            out += 0.050f * hump(y - 0.42f, 0.24f) * hump(x, 0.36f);
            out += 0.075f * hump(y - 0.235f - 0.07f * hump(ax - 0.24f, 0.13f), 0.050f) * smooth(0.47f, 0.34f, ax);
            out -= 0.165f * hump(ax - 0.215f, 0.130f) * hump(y - 0.120f, 0.085f);
            const float ex = (ax - 0.215f) / 0.108f, almond = 0.050f * std::pow(std::max(0.f, 1 - ex * ex), 0.8f);     /* half how open it is there */
            const float ey = y - 0.112f - 0.012f * ex;
            if (almond > 0.001f) {
                const float in = 1 - std::min(1.f, std::fabs(ey) / almond);
                out += 0.105f * std::pow(in, 0.45f);
                out += 0.034f * hump(ey - almond - 0.010f, 0.012f) + 0.026f * hump(ey + almond + 0.010f, 0.011f);
            }
            out += 0.030f * hump(ey - 0.080f, 0.018f) * smooth(1.25f, 0.6f, std::fabs(ex));
            if (y < 0.27f && y > -0.30f)            /* its nose */
                out += (0.085f + 0.155f * smooth(0.25f, -0.17f, y)) * hump(x, 0.060f + 0.030f * smooth(0.1f, -0.2f, y)) * smooth(-0.265f, -0.205f, y);
            out += 0.075f * hump(ax - 0.080f, 0.045f) * hump(y + 0.190f, 0.050f);
            out += 0.050f * hump(ax - 0.300f, 0.150f) * hump(y + 0.060f, 0.140f);
            out -= 0.022f * hump(ax - 0.17f - 0.25f * (-0.18f - y), 0.030f) * smooth(-0.16f, -0.22f, y) * smooth(-0.44f, -0.36f, y);
            const float lip = -0.395f - 0.020f * hump(ax - 0.05f, 0.05f);
            out += 0.052f * hump(y - lip - 0.034f, 0.026f) * hump(x, 0.140f) + 0.062f * hump(y - lip + 0.040f, 0.030f) * hump(x, 0.105f);
            out -= 0.040f * hump(y - lip, 0.012f) * hump(x, 0.150f);
            /* a beard and hair, in locks that wind; and what is over his lip */
            const float over = hump(y + 0.338f + 0.42f * std::max(0.f, ax - 0.03f) - 0.9f * std::pow(std::max(0.f, ax - 0.16f), 2.f), 0.036f) * smooth(0.012f, 0.05f, ax) * smooth(0.33f, 0.24f, ax);
            out += over * (0.060f + 0.030f * std::fabs(std::sin(70 * (y + 0.42f * ax) + 9 * ax)));
            const float beard = std::max(smooth(-0.46f, -0.56f, y), smooth(0.36f, 0.47f, ax) * smooth(0.02f, -0.12f, y)), hair = std::max(smooth(0.50f, 0.60f, y + 0.25f * ax * ax), std::max(smooth(0.50f, 0.58f, ax) * smooth(-0.15f, 0.05f, y), 1 - front));
            const float lock = std::fabs(std::sin(15.5f * x * (1.25f + 0.35f * y) + 1.7f * std::sin(9.5f * y + 1.5f) + 2.6f * fbm(q * 2.0f + V{4, 1, 2}, 2)));
            const float curl = std::fabs(std::sin(15 * std::atan2(q.x, q.z) + 2.6f * std::sin(9 * y + 1) + 3.5f * fbm(q * 2.1f, 2)));
            out = out * front * (1 - 0.9f * beard) * (1 - hair) + beard * front * (0.085f + 0.105f * std::pow(lock, 0.7f) + 0.17f * smooth(-0.45f, -0.85f, y)) + hair * (0.075f + 0.085f * curl);
            const V n = unit(V{p.x / 0.70f, p.y / 0.98f, p.z / 0.80f});
            q = q + mix(n, V{0, 0, 1}, 0.75f * front * (1 - hair) * (1 - 0.5f * beard)) * out;
            if (y < -0.70f)
                q.y -= 0.16f * beard;
            o.add(q);
        }
    for (int j = 0; j < nv; j++)
        for (int i = 0; i < nu; i++)
            o.quad(j * nu + i, j * nu + (i + 1) % nu, (j + 1) * nu + (i + 1) % nu, (j + 1) * nu + i);
    o.done(true, put);
    std::vector<V> band;                /* and a band of gold round it, with points */
    for (int k = 0; k <= 72; k++) {
        const float a = 2 * kPi * (float)k / 72;
        band.push_back(put({0.735f * std::sin(a), 0.565f + 0.03f * std::cos(a), (std::cos(a) > 0 ? 0.80f : 0.98f) * std::cos(a)}));
    }
    tube(Gold, band, [&](float) { return len(put({leaves ? 0.03f : 0.052f, 0, 0}) - put({0, 0, 0})); }, 10);
    if (leaves) {                       /* of laurel, those on each side towards his brow */
        for (int k = 0; k < 34; k++) {
            const float a = kPi * (-0.92f + 1.84f * (float)k / 33), s = a < 0 ? 1.f : -1.f, up = k % 2 ? 0.7f : -0.35f;
            const V b{0.77f * std::sin(a), 0.565f, (std::cos(a) > 0 ? 0.83f : 1.0f) * std::cos(a)};
            blob(Gold, {0.13f, 0.055f, 0.022f}, 0.9f, 10, 6, [&](V q) { return put(turned(q + V{0.10f, 0, 0}, a + 0.22f * s, 0, up * 0.8f * (s > 0 ? 1.f : -1.f) + (s > 0 ? 0.f : kPi)) + b); });
        }
        return;
    }
    for (int k = 0; k < 11; k++) {
        const float a = kPi * (-0.62f + 1.24f * (float)k / 10), l = 0.20f + 0.10f * (k % 2 ? 0.f : 1.f);
        const V b{0.74f * std::sin(a), 0.585f, (std::cos(a) > 0 ? 0.80f : 0.98f) * std::cos(a)};
        tube(Gold, {put(b), put(b + V{0.05f * std::sin(a), 0.6f * l, 0.05f * std::cos(a)}), put(b + V{0.09f * std::sin(a), l, 0.09f * std::cos(a)})}, [&](float t) { return len(put({0.062f, 0, 0}) - put({0, 0, 0})) * (1.05f - t); }, 7);
    }
}

/* Hair and beard in locks of gold, each by itself, about a head as the one above. */
static void locks(const std::function<V(V)> &put, uint32_t own)
{
    Rng g{mangle(own * 977 + 5) | 1};
    const float one = len(put({1, 0, 0}) - put({0, 0, 0}));
    const auto lock = [&](const std::vector<V> &k, float r0, float r1, float winds, float at) {
        std::vector<V> p;
        for (size_t i = 0; i + 1 < k.size(); i++)
            for (int j = 0; j < 6; j++) {
                const V a = k[i ? i - 1 : 0], b = k[i], c = k[i + 1], d = k[std::min(k.size() - 1, i + 2)];
                const float t = (float)j / 6, t2 = t * t, t3 = t2 * t;
                p.push_back((b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * t2 + (b * 3 - a - c * 3 + d) * t3) * 0.5f);
            }
        p.push_back(k.back());
        for (size_t i = 0; i < p.size(); i++) {
            const float t = (float)i / (float)(p.size() - 1);
            p[i] = put(p[i] + V{std::sin(at + winds * t), 0, std::cos(at + winds * t)} * (0.055f * t));
        }
        tube(Gold, p, [&](float t) { return one * (r0 + (r1 - r0) * t); }, 8);
    };
    for (int row = 0; row < 3; row++)       /* over his brow and his crown: in curls */
        for (int i = 0; i < 13 - 2 * row; i++) {
            const float a = 1.30f * (2 * (float)i / (12 - 2 * row) - 1), y = 0.52f + 0.19f * (float)row, l = std::cos(0.62f * y + 0.10f);
            blob(Gold, {0.105f, 0.115f, 0.10f}, 1, 12, 10, [&](V q) { return put(q + V{0.80f * l * std::sin(a), y + 0.03f * g(), 0.93f * l * std::cos(a)}); }, 0.05f, (uint32_t)i);
        }
    blob(Gold, {0.80f, 0.56f, 0.93f}, 1, 40, 24, [&](V q) { return put(q + V{0, 0.60f, -0.10f}); }, 0.10f, own);
    for (int i = 0; i < 30; i++) {          /* down behind his ears to his shoulders */
        const float a = 0.98f + (2 * kPi - 1.96f) * ((float)i + 0.6f * g()) / 30, s = std::sin(a), c = std::cos(a), wide = 1 + 0.12f * g(), down = 0.85f + 0.35f * g();
        lock({{0.62f * s, 0.80f, 0.74f * c}, {0.88f * s, 0.42f, 0.96f * c}, {0.98f * wide * s, -0.05f, 1.02f * c}, {1.02f * wide * s, -0.50f * down, 1.0f * c}, {1.10f * wide * s, -1.02f * down, 0.92f * c}}, 0.135f, 0.055f, 9 + 4 * g(), 6 * g());
    }
    for (int i = -7; i <= 7; i++) {         /* the beard, and what is over his lip */
        const float x = 0.078f * (float)i, ax = std::fabs(x), end = -1.42f + 0.62f * ax + 0.10f * g();
        lock({{x * 1.10f, -0.36f + 0.42f * ax * ax - (ax < 0.2f ? 0.16f : 0.f), 0.72f - 0.52f * ax}, {x * 1.25f, -0.72f + 0.2f * ax, 0.84f - 0.42f * ax}, {x * 1.15f, -1.05f + 0.35f * ax, 0.86f - 0.35f * ax}, {x * 0.70f, end, 0.80f}}, 0.090f, 0.040f, 7 + 3 * g(), 3 * (float)i);
    }
    for (const float s : {-1.f, 1.f}) {
        lock({{0.02f * s, -0.300f, 0.90f}, {0.16f * s, -0.335f, 0.86f}, {0.30f * s, -0.450f, 0.74f}, {0.38f * s, -0.600f, 0.66f}}, 0.050f, 0.026f, 3, s);
        lock({{0.10f * s, 0.262f, 0.830f}, {0.24f * s, 0.310f, 0.790f}, {0.38f * s, 0.262f, 0.690f}}, 0.036f, 0.022f, 0, 0);
    }
}

/* A seat: a scallop's shell for a back, seen from behind, with a cushion in it. */
static void shell_seat(V at, float yaw, uint32_t own)
{
    const float lean = 0.04f * (hash1(own * 5) - 0.5f);
    const auto put = [&](V q) { return turned(turned(q, 0, lean, 0.6f * lean), yaw, 0, 0) + at; };
    constexpr int ribs = 11;
    const auto edge = [](float a) { return 0.80f * (1 + 0.075f * std::fabs(std::sin(a * ribs))) * (1 - 0.10f * std::pow(std::fabs(std::cos(a)), 3.f)); };
    const auto back = [&](float u, float v, float thick) {
        const float a = kPi * (0.035f + 0.93f * u), rib = std::fabs(std::sin(a * ribs)), l = edge(a) * v;
        return V{-1.02f * l * std::cos(a), 0.30f + 1.06f * l * std::sin(a), -0.34f - 0.30f * std::sin(kPi * std::pow(v, 0.62f) * 0.86f) - thick * (0.055f * rib * std::pow(v, 0.8f) + 0.02f) + 0.10f * v * v};
    };
    sheet(Shell, 150, 40, [&](float u, float v) { return put(back(u, v, 1)); }, nullptr, true);
    sheet(Shell, 60, 20, [&](float u, float v) { return put(back(u, v, -0.4f)); });
    std::vector<V> rim;
    for (int k = 0; k <= 150; k++)
        rim.push_back(put(back((float)k / 150, 1.0f, 0.55f)));
    tube(Gold, rim, [](float) { return 0.020f; }, 6);
    for (const float s : {-1.f, 1.f})               /* the two ears it has at its root */
        blob(Shell, {0.17f, 0.10f, 0.05f}, 0.6f, 14, 10, [&](V q) { return put(turned(q, 0, 0, -0.25f * s) + V{s * 0.20f, 0.33f, -0.40f}); });
    blob(Gold, {0.075f, 0.075f, 0.06f}, 1, 14, 10, [&](V q) { return put(q + V{0, 0.34f, -0.47f}); });
    blob(Velvet, {0.52f, 0.13f, 0.44f}, 0.6f, 26, 14, [&](V q) { return put(q + V{0, 0.36f, 0.02f}); });
    lathe(Marble, {{0.40f, 0}, {0.42f, 0.04f}, {0.28f, 0.10f}, {0.26f, 0.18f}, {0.44f, 0.26f}, {0.46f, 0.30f}}, 30, put, 0.06f, 12);
}

static void vase(V at, float h, float yaw, float pitch)
{
    const auto put = [&](V q) { return turned(q * h, yaw, pitch, 0) + at; };
    painted(Vase, {{0.115f, 0.075f}, {0.155f, 0.16f}, {0.235f, 0.34f}, {0.275f, 0.50f}, {0.255f, 0.63f}, {0.17f, 0.72f}, {0.098f, 0.78f}, {0.088f, 0.90f}, {0.125f, 0.97f}}, put, 1, 0, 1, 0.13f);
    lathe(Dark, {{0.02f, 0}, {0.135f, 0}, {0.135f, 0.03f}, {0.10f, 0.055f}, {0.115f, 0.08f}}, 32, put);
    lathe(Clay, {{0.125f, 0.97f}, {0.145f, 0.985f}, {0.135f, 1.0f}, {0.10f, 0.98f}, {0.08f, 0.9f}}, 32, put);
    for (const float s : {-1.f, 1.f}) {
        std::vector<V> p;
        for (int k = 0; k <= 14; k++) {
            const float a = kPi * (0.52f - 0.90f * (float)k / 14);
            p.push_back(put({s * (0.10f + 0.155f * std::cos(a) * (std::cos(a) > 0 ? 1.f : 0.3f)), 0.79f + 0.155f * std::sin(a), 0}));
        }
        tube(Dark, p, [&](float) { return 0.021f * h; }, 8);
    }
}

/* Small ones that make their own light: on a stalk, in a bunch. */
static void lights(V at, float size, int kind, int many, Rng &g)
{
    for (int i = 0; i < many; i++) {
        const float a = 6.28f * g(), l = size * (0.45f + 0.75f * g()), out = size * 0.55f * g();
        const V e = at + V{std::cos(a) * out, l, std::sin(a) * out}, m = at + V{std::cos(a) * out * 0.35f, l * 0.6f, std::sin(a) * out * 0.35f};
        tube(Weed, {at, m, e}, [&](float t) { return 0.013f * size * (1.6f - t) + 0.002f; }, 5);
        const float r = size * (0.045f + 0.045f * g());
        blob((Mat)(Glow + kind - 2), {r, r * 1.15f, r}, 1, 9, 7, here(e));
        if (i % 3 == 0)
            s_lamp.push_back({e, 0.95f * size * size * (float)std::min(3, many), kind});
    }
}

/* A house of the city, there, so wide and high; k: which kind. Its windows look this way (to -z). */
static void house(V at, float side, float w, float h, float k, int i, Rng &g)
{
    const float x = at.x, y = at.y, z = at.z;
    const auto windows = [&](V at, float w, float h, int cols, int rows, float some) {
        for (int j = 0; j < rows; j++)
            for (int i = 0; i < cols; i++)
                if (g() < some)
                    box(g() < 0.62f ? Lit : LitB, {0.15f * w / (float)cols, 0.24f * h / (float)rows, 0.05f}, here(at + V{w * (((float)i + 0.5f) / (float)cols - 0.5f), h * ((float)j + 0.5f) / (float)rows, 0}));
    };
    const auto dome = [&](V at, float r) {
        std::vector<std::pair<float, float>> p{{r * 1.06f, 0}, {r * 1.06f, 0.10f * r}, {r, 0.12f * r}};
        for (int i = 0; i <= 12; i++)
            p.push_back({r * std::cos(kPi / 2 * (float)i / 12), 0.12f * r + 1.05f * r * std::sin(kPi / 2 * (float)i / 12)});
        p.push_back({0.05f * r, 1.2f * r}), p.push_back({0.02f * r, 1.75f * r});
        lathe(Gold, p, 40, here(at), 0.03f, 16);
        std::vector<V> ring;
        for (int k = 0; k <= 40; k++)
            ring.push_back(at + V{1.09f * r * std::cos(2 * kPi * (float)k / 40), 0.05f * r, 1.09f * r * std::sin(2 * kPi * (float)k / 40)});
        tube(Fire, ring, [&](float) { return 0.014f * r + 0.05f; }, 5);
        s_lamp.push_back({at + V{-0.5f * r, 0.5f * r, -1.9f * r}, 2.2f * r * r, 0});
    };
    if (k < 0.45f) {                /* towers, that step in as they go up */
        float a = w / 2, at = y;
        const int steps = 2 + (int)(3 * g());
        for (int j = 0; j < steps; j++) {
            const float l = h / (float)steps * (1.2f - 0.12f * (float)j);
            box(City, {a, l / 2, a}, here({x, at + l / 2, z}));
            box(City, {a * 1.08f, 0.22f, a * 1.08f}, here({x, at + l, z}));
            windows({x, at + 0.4f, z - a - 0.06f}, 1.7f * a, l - 1.0f, std::max(3, (int)(a * 2.0f)), std::max(3, (int)(l / 1.15f)), 0.34f);
            at += l, a *= 0.76f;
        }
        if (g() < 0.55f)
            dome({x, at, z}, a * 1.15f);
        else
            lathe(City, {{a * 1.2f, 0}, {0.1f, 1.6f * a + 3}}, 4, [&](V q) { return turned(q, kPi / 4, 0, 0) + V{x, at, z}; });
    } else if (k < 0.72f) {         /* a round house with columns, and a dome on it */
        const float r = w * 0.75f, l = 0.42f * h + 2;
        lathe(City, {{r * 1.2f, 0}, {r * 1.2f, 0.8f}, {r * 0.82f, 0.8f}, {r * 0.82f, l}, {r * 1.12f, l}, {r * 1.12f, l + 0.9f}}, 36, here({x, y, z}));
        for (int j = 0; j < 14; j++) {
            const float a = 2 * kPi * (float)j / 14;
            lathe(City, {{0.35f, 0.8f}, {0.30f, l}}, 8, here({x + 1.03f * r * std::cos(a), y, z + 1.03f * r * std::sin(a)}));
        }
        windows({x, y + 1.2f, z - r * 0.84f}, r, l - 1.6f, 7, 2, 0.6f);
        dome({x, y + l + 0.9f, z}, r);
    } else if (k < 0.88f) {         /* arches, one after the other */
        const int many = 4 + (int)(4 * g());
        for (int j = 0; j < many; j++) {
            const float x1 = x + side * 4.6f * (float)j, l = 7 + 3 * noise({(float)i, 0, 0});
            box(City, {0.7f, l / 2, 0.9f}, here({x1, y + l / 2, z}));
            std::vector<V> p;
            for (int m = 0; m <= 10; m++)
                p.push_back({x1 + side * 2.3f - 2.3f * std::cos(kPi * (float)m / 10), y + l + 1.7f * std::sin(kPi * (float)m / 10) - 0.4f, z});
            if (j + 1 < many)
                tube(City, p, [](float) { return 0.55f; }, 5), box(City, {2.4f, 0.35f, 0.9f}, here({x1 + side * 2.3f, y + l + 1.9f, z}));
        }
    } else {                        /* a needle of stone, with a light at its point */
        lathe(City, {{1.1f, 0}, {0.75f, h * 0.9f}, {0.05f, h}}, 4, [&](V q) { return turned(q, kPi / 4, 0, 0) + V{x, y, z}; });
        blob(LitB, {0.35f, 0.5f, 0.35f}, 1, 8, 6, here({x, y + h + 0.5f, z}));
    }
}
static void city(Rng &g)
{
    for (const float s : {-1.f, 1.f}) {         /* the wall of the citadel, that shone red */
        const auto at = [&](float t, float y) { const float x = mix(16.f, 74.f, t); return V{s * x, y + 1.2f * std::sin(t * 7) * 0.f, 58 - 0.20f * x + 0.8f * std::sin(t * 9)}; };
        sheet(City, 120, 6, [&](float u, float v) { return at(u, -2 + 8.6f * v); }, nullptr, s < 0);
        for (const float y : {6.6f, 4.9f}) {
            std::vector<V> p;
            for (int k = 0; k <= 60; k++)
                p.push_back(at((float)k / 60, y) + V{0, 0, -0.35f});
            tube(Fire, p, [&](float) { return y > 6 ? 0.13f : 0.06f; }, 5);
            for (int k = 2; k < 60; k += 5)
                if (y > 6)
                    s_lamp.push_back({p[(size_t)k] + V{0, 0, -1.2f}, 9, 0});
        }
        for (int k = 0; k < 15; k++) {
            const V b = at(((float)k + 0.5f) / 15, 6.6f);
            box(City, {1.1f, 1.0f, 0.9f}, here(b + V{0, 0.6f, 0}));
        }
    }
    for (int i = 0; i < 104; i++) {
        const float z = 50 + 110 * g(), side = i % 2 ? 1.f : -1.f, x = side * z * mix(0.30f, 0.86f, g()), k = g(), h = (6 + 26 * g() * g()) * (0.75f + z / 170), w = 4 + 6 * g();
        const float y = floor_at(x, z) - 1;
        s_lamp.push_back({{x + (g() - 0.5f) * w, y + 2.5f, z - 0.95f * w - 1}, 26 + 40 * g(), g() < 0.4f ? 0 : 2});      /* (somebody left the street lights on) */
        house({x, y, z}, side, w, h, k, i, g);
    }
}

/* A god, all of gold, his cloth of ivory. Zeus has his arm up with the lightning in it; Poseidon, whose
 * city it was, has the trident. They look at one another across the screen. */
static void god(V at, float h, bool zeus)
{
    const float face = kPi + (zeus ? 0.30f : -0.30f);
    const auto put = [&](V q) { return turned(q, face, 0, 0) * h + at; };
    const float m = zeus ? -1.f : 1.f;                  /* (the one is made as the other, seen in a mirror) */
    const V shoulder{-0.122f * m, 0.800f, 0}, elbow = zeus ? V{-0.262f * m, 0.838f, -0.030f} : V{-0.216f * m, 0.692f, 0.050f}, wrist = zeus ? V{-0.236f * m, 0.985f, 0.045f} : V{-0.262f * m, 0.800f, 0.135f}, hand = wrist + unit(wrist - elbow) * 0.032f;
    const V sh2{0.122f * m, 0.795f, 0}, el2{0.196f * m, 0.655f, -0.028f}, wr2 = zeus ? V{0.262f * m, 0.548f, 0.075f} : V{0.112f * m, 0.560f, 0.045f};
    const auto flesh = [&](V p) {
        float d = egg(p, {0, 0.733f, -0.002f}, {0.106f, 0.098f, 0.070f});
        d = both(d, egg(p, {0, 0.622f, 0.002f}, {0.078f, 0.090f, 0.054f}), 0.030f);
        d = both(d, egg(p, {0, 0.540f, 0}, {0.090f, 0.062f, 0.064f}), 0.030f);
        d = both(d, egg(p, {0, 0.812f, -0.012f}, {0.098f, 0.030f, 0.044f}), 0.030f);
        for (const float s : {-1.f, 1.f}) {
            d = both(d, egg(p, {s * 0.050f, 0.762f, 0.046f}, {0.052f, 0.040f, 0.030f}), 0.014f);
            d = both(d, egg(p, {s * 0.088f, 0.700f, -0.010f}, {0.030f, 0.070f, 0.044f}), 0.022f);
            for (int i = 0; i < 3; i++)
                d = both(d, egg(p, {s * 0.0225f, 0.688f - 0.036f * (float)i, 0.047f - 0.002f * (float)i}, {0.021f, 0.0165f, 0.014f}), 0.009f);
            d = both(d, bone(p, {s * 0.046f, 0.500f, 0}, {s * 0.052f + 0.010f * m, 0.285f, 0.018f}, 0.058f, 0.036f), 0.02f);
            d = both(d, bone(p, {s * 0.052f + 0.010f * m, 0.285f, 0.016f}, {s * 0.056f, 0.050f, -0.004f}, 0.038f, 0.020f), 0.012f);
            d = both(d, egg(p, {s * 0.058f, 0.018f, 0.030f}, {0.026f, 0.017f, 0.058f}), 0.012f);
        }
        d = both(d, bone(p, {0, 0.820f, -0.008f}, {0, 0.880f, 0.002f}, 0.040f, 0.036f), 0.022f);
        const auto arm = [&](V a, V b, V c, V e) {
            float k = both(egg(p, a, {0.046f, 0.044f, 0.044f}), bone(p, a, b, 0.036f, 0.027f), 0.018f);
            k = both(k, egg(p, mix(a, b, 0.45f) + V{0, 0, 0.010f}, {0.030f, 0.034f, 0.030f}), 0.016f);
            k = both(k, bone(p, b, mix(b, c, 0.4f), 0.029f, 0.030f), 0.010f);
            k = both(k, bone(p, mix(b, c, 0.4f), c, 0.029f, 0.017f), 0.010f);
            return both(k, egg(p, e, {0.024f, 0.026f, 0.024f}), 0.012f);
        };
        d = both(d, arm(shoulder, elbow, wrist, hand), 0.020f);
        return both(d, arm(sh2, el2, wr2, wr2 + unit(wr2 - el2) * 0.022f), 0.020f);
    };
    /* as Phidias of Athens made him, who made him best: of ivory, and all that he wears of gold */
    mould(Ivory, {-0.36f, -0.01f, -0.16f}, {0.36f, 1.06f, 0.22f}, 1 / 230.f, flesh, put);
    /* a cloth, slung from his hip down, and over one shoulder */
    const auto cloth = [&](V p) {
        const float t = clamp01((0.555f - p.y) / 0.53f), a = std::atan2(p.x, p.z);
        const float rx = mix(0.100f, 0.140f, t), rz = mix(0.074f, 0.112f, t);
        const float fold = 0.0105f * std::sin(a * 13 + 5 * std::sin(3.2f * p.y + a) + 2.5f * p.y * 6) * smooth(0.02f, 0.35f, t) + 0.005f * std::sin(a * 29 + 9 * p.y);
        float d = (std::sqrt(p.x * p.x / (rx * rx) + p.z * p.z / (rz * rz)) - 1) * std::min(rx, rz) + fold;
        const float hem = 0.075f + 0.028f * std::sin(a * 2 + 0.6f * m) + 0.012f * std::sin(a * 13 + 5 * std::sin(3.2f * p.y + a));
        d = std::max(d, std::max(p.y - 0.556f - 0.022f * m * p.x / 0.1f, hem - p.y));
        d = both(d, egg(p, {0.052f + 0.010f * m, 0.290f, 0.060f}, {0.040f, 0.090f, 0.050f}) + fold * 0.6f, 0.05f);
        d = std::max(d, hem - p.y);
        /* its edge, rolled */
        const float tilt = 0.548f + 0.030f * m * p.x / 0.1f, ring = std::hypot((std::sqrt(p.x * p.x / (0.098f * 0.098f) + p.z * p.z / (0.072f * 0.072f)) - 1) * 0.080f, p.y - tilt) - 0.020f + 0.0045f * std::sin(a * 9 + 90 * p.y);
        d = both(d, ring, 0.012f);
        /* up over his back and the shoulder that is at rest, and down before him */
        static const float way[6][3] = {{-0.085f, 0.555f, -0.045f}, {-0.02f, 0.68f, -0.085f}, {0.070f, 0.79f, -0.060f}, {0.095f, 0.842f, 0.005f}, {0.088f, 0.77f, 0.082f}, {0.092f, 0.60f, 0.080f}};
        for (int i = 0; i < 5; i++) {
            const V u{way[i][0] * m, way[i][1], way[i][2]}, w{way[i + 1][0] * m, way[i + 1][1], way[i + 1][2]};
            d = both(d, bone(p, u, w, 0.021f, 0.021f + 0.006f * (float)(i == 4)) + 0.0055f * std::sin(95 * (p.x * m + 0.3f * p.y) + 30 * p.y), 0.012f);
        }
        return d * 0.8f;
    };
    mould(Gold, {-0.20f, 0.0f, -0.18f}, {0.20f, 0.90f, 0.20f}, 1 / 230.f, cloth, put);
    const auto skull = [&](V q) { return put(turned(q, zeus ? 0.12f : -0.12f, -0.06f, 0) * 0.0720f + V{0, 0.930f, 0.010f}); };
    head(skull, Ivory, zeus);
    locks(skull, zeus ? 1 : 2);
    /* what he stands on: silver, with gold round it, and his name */
    lathe(Silver, {{0.235f, -0.235f}, {0.235f, -0.205f}, {0.200f, -0.195f}, {0.190f, -0.185f}, {0.190f, -0.045f}, {0.205f, -0.035f}, {0.230f, -0.022f}, {0.230f, 0.0f}, {0.02f, 0.0f}}, 64, put, 0.02f, 32);
    painted(Key, {{0.194f, -0.180f}, {0.194f, -0.152f}}, put, 3, 0, 1), painted(Key, {{0.194f, -0.074f}, {0.194f, -0.046f}}, put, 3, 0, 1);
    lathe(Dark, {{0.193f, -0.156f}, {0.193f, -0.070f}}, 64, put);
    for (const float y : {-0.195f, -0.040f})
        lathe(Gold, {{0.200f, y - 0.008f}, {0.215f, y}, {0.200f, y + 0.008f}}, 64, put);
    word(zeus ? std::vector<int>{4, 5} : std::vector<int>{0, 1, 2, 3}, put({0, -0.142f, 0}) + V{0, 0, -0.205f * h}, 0.058f * h, 0.42f, false);
    for (const float a : {-0.75f, 0.15f, 0.85f})        /* fires burn at his feet */
        s_lamp.push_back({put({0.50f * std::sin(a), 0.02f, 0.50f * std::cos(a)}), 150, 0});
    s_lamp.push_back({put({-0.34f * m, 0.95f, 0.62f}), 110, 0}), s_lamp.push_back({put({0.24f * m, 0.80f, 0.66f}), 330, 1});
    if (zeus) {                         /* what he has in his hand: it goes out both ways from it */
        const V dir = unit(V{0.72f * m, 0.30f, 0.45f}), side = unit(cross(dir, V{0, 1, 0})), over = cross(side, dir);
        for (const float e : {-1.f, 1.f}) {
            blob(Gold, {0.016f, 0.034f, 0.016f}, 1, 12, 8, [&](V q) { return put(hand + side * q.x + over * q.z + dir * (e * (q.y + 0.026f))); });
            for (int j = 0; j < 5; j++) {
                const float a = 2 * kPi * (float)j / 5 + 0.3f, w = j ? 0.030f : 0;
                std::vector<V> p;
                for (int k = 0; k <= 7; k++) {
                    const float t = (float)k / 7, z = (k % 2 ? 0.013f : -0.013f) * (k && k < 7 ? 1.f : 0.f) * (1.2f - 0.5f * t), o = w * std::sin(kPi * std::min(1.f, 0.25f + 0.75f * t)) * (1.1f - 0.55f * t);
                    p.push_back(put(hand + dir * (e * (0.050f + (j ? 0.125f : 0.185f) * t)) + side * (std::cos(a) * o + z) + over * (std::sin(a) * o + z * 0.7f)));
                }
                tube(Glow, p, [&](float t) { return h * 0.0062f * (1.15f - t); }, 6);
            }
            s_lamp.push_back({put(hand + dir * (e * 0.13f)), 34, 2});
            s_mark.push_back({"bolt", put(hand + dir * (e * 0.23f))});
        }
    } else {
        trident([&](V q) { return put(V{q.x * 0.95f, q.y, q.z} * (1 / h) + V{hand.x, -0.002f, hand.z}); }, 1.21f * h, 0.0098f * h, Glow);
        for (Lamp *l = &s_lamp.back(); l > &s_lamp.back() - 3; l--)
            l->strong = 9;
    }
}

/* One piece of a row of seats: which row, on which side, from which angle on. */
static void bench(int row, float s, float a0, uint32_t n, Rng &g)
{
    const float r0 = 9.4f + 1.18f * (float)row, y = 0.52f * (float)(row + 1), a1 = a0 + 0.100f;
    const float drop = 0.05f * hash1(n * 11), tip = 0.05f * (hash1(n * 13) - 0.5f);
    const auto at = [&](float a, float r, float h) { return V{s * r * std::sin(a), h, 3.4f - r * std::cos(a)}; };
    Mesh o;
    o.m = Marble;
    constexpr int na = 9;
    static const float form[7][2] = {{0.03f, -0.60f}, {0.0f, -0.10f}, {-0.05f, -0.08f}, {-0.05f, -0.015f}, {-0.02f, 0}, {0.72f, 0.0f}, {1.18f, -0.02f}};
    for (int i = 0; i <= na; i++)
        for (int j = 0; j < 7; j++) {
            const float a = mix(a0, a1, (float)i / na), worn = 0.045f * fbm({a * 30 + (float)n, form[j][0] * 3, 4}, 3) * (j > 1 ? 1.f : 0.3f);
            o.add(at(a, r0 + form[j][0] + worn, y - drop + form[j][1] - worn + tip * ((float)i / na - 0.5f)));
        }
    for (int i = 0; i < na; i++)
        for (int j = 0; j < 6; j++)
            s > 0 ? o.quad(i * 7 + j, (i + 1) * 7 + j, (i + 1) * 7 + j + 1, i * 7 + j + 1) : o.quad(i * 7 + j, i * 7 + j + 1, (i + 1) * 7 + j + 1, (i + 1) * 7 + j);
    for (const int i : {0, na})
        o.quad(i * 7, i * 7 + 1, i * 7 + 5, i * 7 + 6), o.quad(i * 7 + 1, i * 7 + 2, i * 7 + 3, i * 7 + 4);
    o.done(false);
    const V top = at((a0 + a1) / 2, r0 + 0.4f, y - drop);
    const float c = hash1(n * 17);
    if (c >= 0.25f) {                       /* a cushion */
        sheet(Velvet, 22, 12, [&](float u, float v) {
            const float e = 1 - std::pow(std::fabs(2 * u - 1), 9.f), w = kPi * v, z = 0.40f - 0.33f * std::cos(w);
            return at(mix(a0 + 0.004f, a1 - 0.004f, u), r0 + z, y - drop + 0.015f + 0.135f * std::pow(std::sin(w), 0.45f) * (0.55f + 0.45f * e) - 0.012f * noise({u * 9 + (float)n, v * 5, 3}));
        }, nullptr, s < 0);
        std::vector<V> cord;
        for (int i = 0; i <= 10; i++)
            cord.push_back(at(mix(a0 + 0.006f, a1 - 0.006f, (float)i / 10), r0 + 0.075f, y - drop + 0.075f));
        tube(Gold, cord, [](float) { return 0.016f; }, 6);
    }
    if (s_seat) {                           /* (from near by: a border on it, and an edge of gold) */
        s_brush = row % 2 ? Leaves : Key;
        s_map = [&](float u, float v, V) { return V{mix(a0, a1, u) * r0 / 2.6f, 1 - v, 0}; };
        sheet(Marble, 10, 2, [&](float u, float v) { return at(mix(a0, a1, u), r0 - 0.062f, y - drop - 0.45f + 0.325f * v + tip * (u - 0.5f)); });
        s_brush = -1;
        for (const float down : {0.045f, 0.47f}) {
            std::vector<V> p;
            for (int i = 0; i <= 8; i++)
                p.push_back(at(mix(a0, a1, (float)i / 8), r0 - 0.060f, y - drop - down + tip * ((float)i / 8 - 0.5f)));
            tube(Gold, p, [](float) { return 0.024f; }, 6);
        }
    }
    if (c < 0.05f)
        coral((Mat)(CoralA + (int)(3.99f * g())), top, unit({g() - 0.5f, 1.4f, g() - 0.5f}), 0.20f + 0.14f * g(), 0.034f, 4, g);
    else if (c < 0.09f)
        fan((Mat)(CoralA + (int)(3.99f * g())), top, 0.55f + 0.5f * g(), 0.9f * (g() - 0.5f), g);
    else if (c < 0.22f)
        lights(top, 0.30f + 0.25f * g(), 2 + (int)(3.99f * g()), 6, g);
    else if (c < 0.25f)
        sponge((Mat)(CoralA + (int)(3.99f * g())), top, 0.40f + 0.3f * g(), g);
}
/* A line of light on the edge of a row, from that angle on. */
static void row_light(int row, float s, float from)
{
    const float r0 = 9.4f + 1.18f * (float)row - 0.055f, y = 0.52f * (float)(row + 1) - 0.09f;
    std::vector<V> p;
    for (int i = 0; i <= 8; i++) {
        const float a = from + 0.175f * (0.9f * (float)i / 8);
        p.push_back({s * r0 * std::sin(a), y, 3.4f - r0 * std::cos(a)});
    }
    fire(p, 0.016f, 0.20f, 5);
}

static void build()
{
    Rng g{90210};
    /* the sea bed */
    if (!s_seat)
        sheet(Sand, 560, 460, [&](float u, float v) {
        const float z = -13 + 150 * std::pow(v, 1.9f), w = 24 + 1.05f * std::max(0.f, z + 13), x = w * (2 * u - 1);
        return V{x, floor_at(x, z), z};
    }, nullptr, true);
    if (!s_seat)
        sheet(Sand, 6, 4, [&](float u, float v) { return V{mix(-420, 420, u), -1.2f, mix(100, 420, v)}; }, nullptr, true);
    /* where they danced: a floor of small stones, where the sand has let go of it */
    s_brush = Floor;
    s_map = [](float, float, V p) { return V{0.5f + p.x / 13.2f, 0.5f - (p.z - 3.4f) / 13.2f, 0}; };
    sheet(Mosaic, 220, 80, [&](float u, float v) { const float a = 2 * kPi * u, l = 6.6f * std::sqrt(v); return V{l * std::cos(a), 0.056f - 0.05f * smooth(0.63f, 0.74f, fbm({l * std::cos(a) * 0.42f, 12, l * std::sin(a) * 0.42f}, 4)) * smooth(2.4f, 3.6f, l), 3.4f + l * std::sin(a)}; });
    s_brush = -1;
    {
        std::vector<V> p;
        for (int k = 0; k <= 200; k++) {
            const float a = 2 * kPi * (float)k / 200;
            p.push_back({6.68f * std::cos(a), 0.070f, 3.4f + 6.68f * std::sin(a)});
        }
        fire(p, 0.032f, 0.30f, 8);
    }
    for (const float l : {3.36f, 5.28f})                          /* and the light of the water */
        for (int k = 0; k < 16; k++) {
            const float a = 2 * kPi * ((float)k + 0.5f) / 16;
            s_lamp.push_back({{l * std::cos(a), 0.20f, 3.4f + l * std::sin(a)}, 0.10f * l, 2});
        }
    s_mark.push_back({"hill", {0, 0.06f, 3.4f}});
    /* the rows, on both sides round it */
    for (const float s : {-1.f, 1.f})
        for (int row = 0; row < 8; row++) {
            for (int k = 0; k < 15; k++) {          /* in blocks, no two of them the same */
                const uint32_t n = (uint32_t)(row * 50 + k + (s > 0 ? 1000 : 0));
                const float gone = hash1(n * 7);
                if ((k == 5 || k == 10) || (s > 0 && k > 10 && gone < 0.28f + 0.10f * (float)(k - 10)) || gone < 0.03f)
                    continue;
                bench(row, s, 0.62f + 0.108f * (float)k + 0.004f, n, g);
            }
            for (int k = 0; k < 9; k++)             /* a line of light on its edge, as far as it still goes */
                if (row % 2 == 0 && hash1((uint32_t)(row * 31 + k * 3 + (s > 0 ? 500 : 0))) > 0.22f)
                    row_light(row, s, 0.66f + 0.175f * (float)k);
        }
    /* the steps up to it, each with a line of light along its edge */
    for (int i = 0; i < 4; i++) {
        const float x = 15.2f - 0.55f * (float)i, z0 = 10.6f + 0.62f * (float)i, y = 0.38f * (float)(i + 1);
        sheet(Marble, 300, 10, [&](float u, float v) {
            const float px = x * (2 * u - 1), worn = 0.06f * smooth(0.45f, 0.70f, fbm({px * 1.3f, (float)i * 5, 1}, 4)) + 0.05f * std::exp(-px * px / 9);
            return v < 0.45f ? V{px, y - 0.38f + 0.38f * v / 0.45f - (v > 0.40f ? worn : 0.f), z0 + (v > 0.40f ? worn : 0.f)} : V{px, y - worn * (1 - (v - 0.45f) / 0.55f), z0 + worn + (v - 0.45f) / 0.55f * (i == 3 ? 9.f : 0.75f)};
        }, nullptr, true);
        for (const float s : {-1.f, 1.f})
            box(Marble, {0.05f, 0.19f, 4.2f}, here({s * x, y - 0.19f, z0 + 4.2f}));
        std::vector<V> p;
        for (int k = 0; k <= 60; k++)
            p.push_back({x * (2 * (float)k / 60 - 1) * 0.995f, y - 0.10f, z0 - 0.012f});
        fire(p, 0.015f, 0.26f, 5);
        for (const float s : {-1.f, 1.f})
            border(Key, {s > 0 ? 2.25f : -x + 0.1f, y - 0.345f, z0 - 0.030f}, {s > 0 ? x - 0.1f : -2.25f, y - 0.345f, z0 - 0.030f}, {0, 0.215f, 0}, 1.72f);
    }
    {
        /* down from the screen, over the steps and out on the floor */
        std::vector<std::pair<float, float>> way{{16.4f, 1.545f}, {12.60f, 1.545f}};
        for (int i = 3; i >= 0; i--) {
            const float z0 = 10.6f + 0.62f * (float)i, y = 0.38f * (float)(i + 1);
            way.push_back({z0 + 0.06f, y + 0.024f}), way.push_back({z0 - 0.024f, y - 0.03f}), way.push_back({z0 - 0.030f, y - 0.33f}), way.push_back({z0 - 0.07f, y - 0.38f + 0.026f});
        }
        way.push_back({10.0f, 0.10f}), way.push_back({9.55f, 0.085f});
        const auto at = [&](float u, float v) {
            const float t = v * (float)(way.size() - 1);
            const int k = std::min((int)way.size() - 2, (int)t);
            const float z = mix(way[(size_t)k].first, way[(size_t)k + 1].first, t - (float)k), y = mix(way[(size_t)k].second, way[(size_t)k + 1].second, t - (float)k);
            return V{1.95f * u, y + (z < 10.5f ? std::max(0.f, floor_at(1.95f * u, z)) : 0.f), z};
        };
        sheet(Velvet, 30, 220, [&](float u, float v) { return at(2 * u - 1, v); });
        s_brush = GoldKey;
        s_map = [](float u, float v, V) { return V{v * 3.6f, u, 0}; };
        for (const float e : {-1.f, 1.f})
            sheet(Marble, 4, 260, [&](float u, float v) { return at(e * (0.99f - 0.155f * u), v) + V{0, 0.008f, -0.006f}; }, nullptr, e < 0);
        s_brush = -1;
    }
    const float base = 1.52f;
    for (const float s : {-1.f, 1.f}) {
        column({s * 9.75f, base, kFront}, 0.76f, kTop - base, true, 3);
        column({s * 12.35f, base, kFront}, 0.76f, kTop - base, true, 8);
        column({s * 9.75f, base, kFront + 5.2f}, 0.76f, kTop - base, true, 5);
        column({s * 12.35f, base, kFront + 5.2f}, 0.76f, s > 0 ? 7.2f : kTop - base, s < 0, 6);
    }
    column({-17.4f, -0.3f, 19.5f}, 0.85f, 6.6f, false, 21), column({-20.6f, -0.3f, 25.0f}, 0.85f, 10.5f, true, 22), column({18.3f, -0.3f, 21.5f}, 0.85f, 3.8f, false, 23), column({21.8f, -0.2f, 27.0f}, 0.85f, 8.6f, false, 24);
    /* what lies on the columns; on the right a piece of it is down on the sand */
    const auto end_at = [](float y) { return 10.6f + 0.7f * std::sin(y * 5.1f) + 0.35f * std::sin(y * 13.f); };
    const auto beam = [](float v) {       /* how far it stands out, up it */
        const float y = v * 1.62f;
        return y < 0.20f ? 0.f : y < 0.40f ? 0.05f : y < 0.46f ? 0.13f : y < 1.18f ? 0.04f : y < 1.26f ? 0.16f : 0.16f + 0.42f * smooth(1.26f, 1.58f, y);
    };
    s_map = [](float, float, V p) { return V{(p.x + 13.35f) / 24.f, 1 - (p.y - kTop) / 1.62f, 0}; };
    for (const float face : {0.f, 1.f}) {
        s_brush = face > 0 ? -1 : (int)Beam;
        sheet(Silver, 560, 60, [&](float u, float v) {
            const float y = kTop + 1.62f * v, x = mix(-13.35f, end_at(y), u);
            return V{x, y, face > 0 ? kFront + 1.05f + beam(v) : kFront - 1.05f - beam(v)};
        }, nullptr, face == 0);
        s_brush = -1;
    }
    sheet(Marble, 60, 30, [&](float u, float v) { const float y = kTop + 1.62f * v; return V{end_at(y) - 0.12f * fbm({u * 9, v * 9, 3}, 3), y, mix(kFront - 1.05f - beam(v), kFront + 1.05f + beam(v), u)}; });
    sheet(Marble, 4, 4, [&](float u, float v) { const float y = kTop + 1.62f * v; return V{-13.35f - beam(v), y, mix(kFront - 1.05f - beam(v), kFront + 1.05f + beam(v), u)}; }, nullptr, true);
    sheet(Marble, 80, 6, [&](float u, float v) { return V{mix(-13.35f, 10.4f, u), kTop + 0.01f, mix(kFront - 1.05f, kFront + 1.05f, v)}; });
    /* the gable over it, with a reel of film in it as others would have a shield */
    const float foot = kTop + 1.62f, high = 2.62f, wide = 13.9f;
    const auto roof = [&](float x) { return foot + high * (1 - std::fabs(x) / wide); };
    s_brush = Gable;
    s_map = [&](float, float, V p) { return V{(p.x + wide) / (2 * wide), 1 - (p.y - foot) / high, 0}; };
    sheet(Marble, 260, 40, [&](float u, float v) { const float x = mix(-wide + 0.6f, 7.4f, u); return V{x, mix(foot, roof(x) - 0.1f, v), kFront - 0.55f}; }, [&](float u, float v) { const float x = mix(-wide + 0.6f, 7.4f, u); return x < 6.3f + 0.8f * std::sin(v * 7) + 0.5f * std::sin(v * 17); }, true);
    s_brush = -1;
    for (const float s : {-1.f, 1.f}) {
        const float l = std::hypot(wide, high) * (s > 0 ? 0.52f : 1.0f), a = std::atan2(high, wide);
        blob(Silver, {l / 2, 0.24f, 0.75f}, 0.12f, 60, 10, [&](V q) { return turned(q, 0, 0, -s * a) + V{s * l / 2 * std::cos(a), foot + high - l / 2 * std::sin(a) + 0.10f, kFront - 0.55f}; }, 0.01f, 3);
        blob(Gold, {l / 2, 0.055f, 0.80f}, 0.12f, 40, 8, [&](V q) { return turned(q, 0, 0, -s * a) + V{s * l / 2 * std::cos(a), foot + high - l / 2 * std::sin(a) - 0.10f, kFront - 0.60f}; });
        std::vector<V> p;
        for (int k = 0; k <= 60; k++) {
            const float t = (float)k / 60, x = s * l * std::cos(a) * t;
            p.push_back({x, foot + high - l * std::sin(a) * t - 0.21f, kFront - 1.42f});
        }
        fire(p, 0.020f, 0.16f, 7);
        for (int k = 2; k < 26; k++) {              /* leaves of gold, all along the roof */
            const float t = (float)k / 26;
            const V b{s * l * std::cos(a) * t, foot + high - l * std::sin(a) * t + 0.36f, kFront - 0.95f};
            for (int j = -2; j <= 2; j++)
                blob(Gold, {0.045f, 0.17f - 0.03f * std::fabs((float)j), 0.03f}, 1, 8, 6, [&](V q) { return turned(q + V{0, 0.13f, 0}, 0, 0, -0.48f * (float)j) + b; });
        }
    }
    {
        /* where Athens had the head of Medusa: one of the medusas, of gold */
        const V c{0, foot + 1.02f, kFront - 0.95f};
        lathe(Gold, {{0.80f, -0.04f}, {0.83f, 0.03f}, {0.80f, 0.13f}, {0.76f, 0.28f}, {0.64f, 0.50f}, {0.44f, 0.69f}, {0.20f, 0.79f}, {0.02f, 0.82f}}, 88, [&](V q) { return V{q.x, q.y, q.z * 0.62f} + c; }, 0.075f, 22);
        for (const float y : {0.02f, 0.27f}) {
            std::vector<V> e;
            for (int k = 0; k <= 40; k++) {
                const float a = kPi * (float)k / 40, l = y < 0.1f ? 0.85f : 0.785f;
                e.push_back(c + V{l * std::cos(a), y, -0.63f * l * std::sin(a)});
            }
            fire(e, 0.022f, 0.10f, 20);
        }
        for (int i = 0; i < 9; i++) {
            const float f = ((float)i / 8 - 0.5f) * 2, l = 0.98f - 0.22f * std::fabs(f);
            std::vector<V> e;
            for (int k = 0; k <= 18; k++) {
                const float t = (float)k / 18;
                e.push_back(c + V{0.70f * f * (1 - 0.25f * t) + 0.085f * std::sin(6.5f * t + 0.9f * (float)i) * (0.3f + t), -0.02f - l * t, -0.42f * std::sqrt(std::max(0.f, 1 - f * f)) * (1 - 0.6f * t) - 0.05f});
            }
            tube(i % 2 ? Fire : Gold, e, [&](float t) { return i % 2 ? 0.020f : 0.048f * (1.15f - 0.8f * t); }, 7);
        }
        for (const float s : {-1.f, 1.f})
            dolphin({s * 2.45f, foot + 0.60f, kFront - 0.85f}, 0.78f, s);
        lathe(Gold, {{0.30f, 0}, {0.16f, 0.16f}, {0.10f, 0.30f}, {0.20f, 0.42f}}, 18, here({0, foot + high + 0.12f, kFront - 0.55f}));
        blob(Fire, {0.24f, 0.24f, 0.24f}, 1, 18, 12, here({0, foot + high + 0.74f, kFront - 0.55f}));
        s_lamp.push_back({{0, foot + high + 0.74f, kFront - 0.95f}, 1.6f, 0});
    }
    /* lights below that shine up at what is painted there */
    for (int i = 0; i < 10; i++)
        s_lamp.push_back({{mix(-12.6f, 9.6f, (float)i / 9), kTop - 0.35f, kFront - 3.1f}, 5.2f, 1});
    for (int i = 0; i < 8; i++)
        s_lamp.push_back({{mix(-9.0f, 6.0f, (float)i / 7), foot + 0.05f, kFront - 2.3f}, 2.6f, 0});
    /* over it all, whose it was */
    word({0, 1, 2, 3}, {0, kTop + 0.37f, kFront - 1.26f}, 0.94f, 0.80f, true);
    s_mark.push_back({"sign0", {-2.6f, kTop + 1.22f, kFront - 1.24f}}), s_mark.push_back({"sign1", {2.6f, kTop + 0.46f, kFront - 1.24f}});
    for (const float s : {-1.f, 1.f})
        for (int i = 0; i < 3; i++) {
            std::vector<V> p;
            for (int k = 0; k <= 26; k++) {     /* a wave on each side of it */
                const float t = (float)k / 26, w = 4.4f * kPi * t, l = 0.25f * (1.05f - t);
                p.push_back({s * (3.45f + 0.70f * (float)i - l * std::cos(w)), kTop + 0.84f + l * std::sin(w), kFront - 1.20f});
            }
            fire(p, 0.024f, 0.06f, 13);
        }
    /* the screen, in a frame of gold with pearls all round it */
    sheet(Canvas, 4, 4, [&](float u, float v) { return V{mix(-kScreenX, kScreenX, u), mix(kScreen0, kScreen1, v), kScreenZ}; }, nullptr, true);
    sheet(Dark, 4, 4, [&](float u, float v) { return V{mix(-kScreenX, kScreenX, u), mix(kScreen0, kScreen1, v), kScreenZ + 0.12f}; });
    {
        const float mx = (kScreen0 + kScreen1) / 2, hx = kScreenX + 0.34f, hy = (kScreen1 - kScreen0) / 2 + 0.34f;
        for (const float s : {-1.f, 1.f}) {
            blob(Gold, {hx + 0.30f, 0.30f, 0.22f}, 0.14f, 30, 10, here({0, mx + s * hy, kScreenZ - 0.05f}));
            blob(Gold, {0.30f, hy + 0.30f, 0.22f}, 0.14f, 14, 30, here({s * hx, mx, kScreenZ - 0.05f}));
        }
        {                                           /* a Greek key, all round */
            const float a = hx + 0.30f, b = hy + 0.30f, w = 0.36f, z = kScreenZ - 0.20f;
            border(GoldKey, {-a - w, mx + b, z}, {a + w, mx + b, z}, {0, w, 0}, 2.88f), border(GoldKey, {-a - w, mx - b - w, z}, {a + w, mx - b - w, z}, {0, w, 0}, 2.88f);
            border(GoldKey, {-a, mx - b, z}, {-a, mx + b, z}, {-w, 0, 0}, 2.88f), border(GoldKey, {a, mx + b, z}, {a, mx - b, z}, {w, 0, 0}, 2.88f);
        }
        for (const float s : {-1.f, 1.f})           /* a shell at each corner */
            for (const float t : {-1.f, 1.f})
                sheet(Shell, 60, 16, [&](float u, float v) {
                    const float a = kPi * (0.04f + 0.92f * u), rib = std::fabs(std::sin(a * 7)), l = 0.62f * v * (1 + 0.07f * rib * v), q = std::atan2(t, s) - kPi / 2;
                    const float x = -l * std::cos(a), y = l * std::sin(a) - 0.22f;
                    return V{s * hx + x * std::cos(q) - y * std::sin(q), mx + t * hy + x * std::sin(q) + y * std::cos(q), kScreenZ - 0.34f - 0.20f * std::sin(kPi * std::pow(v, 0.7f)) - 0.05f * rib * v};
                }, nullptr, true);
        const int nx = 27, ny = 15;
        for (const float s : {-1.f, 1.f}) {
            for (int i = 0; i <= nx; i++)
                bulb({hx * (2 * (float)i / nx - 1), mx + s * hy, kScreenZ - 0.30f}, 0.075f, 1.3f, i % 3 == 1);
            for (int i = 1; i < ny; i++)
                bulb({s * hx, mx + hy * (2 * (float)i / ny - 1), kScreenZ - 0.30f}, 0.075f, 1.3f, i % 3 == 1);
        }
        for (const float s : {-1.f, 1.f})           /* what it stands on */
            blob(Marble, {0.80f, 0.09f, 0.7f}, 0.2f, 14, 10, here({s * 6.6f, base + 0.07f, kScreenZ + 0.1f}));
    }
    /* velvet on both sides of it, gathered in a cord of gold, and more of it over it */
    for (const float s : {-1.f, 1.f}) {
        const auto drape = [&](float u, float v) {      /* u from the column in, v down */
            const float in = v < 0.66f ? 1.18f + 1.05f * std::pow(1 - v / 0.66f, 1.8f) : 1.18f + 0.42f * std::pow((v - 0.66f) / 0.34f, 0.7f);
            const float f = 2 * kPi * u * 6.5f + 1.2f * noise({u * 3, v * 2, 4.f + s});
            return V{s * (9.55f - in * u - 0.06f * std::sin(9 * v + 3 * u) * v), mix(kTop + 0.1f, base + 0.02f, v), kFront - 0.55f - 0.15f * std::sin(f) * (0.65f + 0.5f * v) - 0.16f * std::exp(-std::pow((v - 0.66f) / 0.05f, 2.f))};
        };
        sheet(Velvet, 170, 130, drape, nullptr, s > 0);
        std::vector<V> hem, side, cord;
        for (int k = 0; k <= 60; k++)
            hem.push_back(drape((float)k / 60, 0.985f) + V{0, 0, -0.02f}), side.push_back(drape(1.0f, (float)k / 60) + V{0, 0, -0.03f}), cord.push_back(drape((float)k / 60 * 1.03f, 0.66f) + V{0, 0, -0.09f});
        tube(Gold, hem, [](float) { return 0.050f; }, 6), tube(Gold, side, [](float) { return 0.045f; }, 6);
        tube(Gold, cord, [](float t) { return 0.075f + 0.012f * std::sin(90 * t); }, 8);
        const V knot = drape(1.03f, 0.66f) + V{0, -0.05f, -0.12f};
        blob(Gold, {0.13f, 0.13f, 0.13f}, 1, 12, 10, here(knot));
        lathe(Gold, {{0.05f, 0}, {0.13f, -0.10f}, {0.10f, -0.24f}, {0.16f, -0.95f}, {0.02f, -0.97f}}, 26, here(knot), 0.30f, 13);
    }
    {
        constexpr float half = 8.95f;
        const auto swag = [&](float u, float v) {
            const float x = mix(-half, half, u), b = std::fabs(std::sin(u * kPi * 5)), low = 0.42f + 0.80f * std::pow(b, 0.75f);
            return V{x, kTop + 0.06f - low * v, kFront - 0.72f - 0.10f * std::sin(v * 15 + 2.6f * b) * (0.5f + 0.5f * v) - 0.14f * b * std::sin(kPi * std::min(1.f, 0.35f + v))};
        };
        sheet(Velvet, 420, 44, swag);
        std::vector<V> p;
        for (int k = 0; k <= 300; k++)
            p.push_back(swag((float)k / 300, 1.0f) + V{0, 0, -0.03f});
        tube(Gold, p, [](float) { return 0.045f; }, 6);
        for (size_t k = 0; k < p.size(); k += 1)
            tube(Gold, {p[k], p[k] + V{0, -0.15f, 0}}, [](float t) { return 0.017f * (1.2f - 0.5f * t); }, 4);
        for (int k = 0; k <= 5; k++) {
            const V b = swag((float)k / 5, 0.6f) + V{0, 0.05f, -0.12f};
            lathe(Gold, {{0.05f, 0}, {0.12f, -0.10f}, {0.09f, -0.20f}, {0.14f, -0.72f}, {0.02f, -0.74f}}, 22, here(b), 0.30f, 11);
            blob(Gold, {0.12f, 0.12f, 0.12f}, 1, 12, 10, here(b));
        }
    }
    /* dolphins of gold by the stairs */
    for (const float s : {-1.f, 1.f}) {
        const V foot_{s * 4.15f, 0.02f, 9.35f};
        lathe(Silver, {{0.62f, 0}, {0.62f, 0.12f}, {0.50f, 0.18f}, {0.46f, 0.28f}, {0.46f, 0.92f}, {0.52f, 1.0f}, {0.58f, 1.06f}, {0.58f, 1.14f}, {0.02f, 1.14f}}, 40, here(foot_), 0.03f, 16);
        painted(Leaves, {{0.475f, 0.36f}, {0.475f, 0.86f}}, here(foot_), 0.8f, 0, 1);
        dolphin(foot_ + V{s * -0.05f, 1.62f, 0}, 0.82f, -s);
        for (int k = 0; k < 5; k++)             /* on a wave */
            blob(Gold, {0.20f, 0.16f + 0.05f * (float)(k % 2), 0.22f}, 1, 12, 8, here(foot_ + V{-0.34f + 0.17f * (float)k, 1.22f, 0}));
    }
    /* what is on: a frame on each side, with lamps over it */
    for (const float s : {-1.f, 1.f}) {
        const V at{s * 13.45f, base, 11.7f};
        blob(Gold, {0.96f, 0.09f, 0.10f}, 0.2f, 12, 8, here(at + V{0, 0.55f, 0})), blob(Gold, {0.96f, 0.09f, 0.10f}, 0.2f, 12, 8, here(at + V{0, 3.25f, 0}));
        for (const float t : {-1.f, 1.f}) {
            blob(Gold, {0.09f, 1.45f, 0.10f}, 0.2f, 10, 14, here(at + V{t * 0.92f, 1.90f, 0}));
            tube(Gold, {at + V{t * 0.75f, 0.55f, 0}, at + V{t * 0.80f, 0.25f, 0.05f}, at + V{t * 0.95f, 0, 0.15f}}, [](float) { return 0.045f; }, 8);
        }
        sheet(Dark, 2, 2, [&](float u, float v) { return at + V{mix(-0.88f, 0.88f, u), mix(0.60f, 3.20f, v), 0.03f}; }, nullptr, true);
        s_mark.push_back({s < 0 ? "left0" : "right0", at + V{-0.86f, 3.18f, -0.02f}}), s_mark.push_back({s < 0 ? "left1" : "right1", at + V{0.86f, 0.62f, -0.02f}});
        for (int i = 0; i < 6; i++)
            bulb(at + V{-0.80f + 0.32f * (float)i, 3.48f, -0.10f}, 0.062f, 0.9f, i % 2 == 0);
        blob(Gold, {0.98f, 0.05f, 0.16f}, 0.3f, 14, 8, here(at + V{0, 3.38f, -0.04f}));
    }
    /* the one the place was built to please, or his head */
    {
        const V at = s_seat ? V{7.4f, 1.02f, 8.0f} : V{6.35f, 1.02f, 3.0f};
        const auto put = [&](V q) { return turned(turned(q, 0, -0.40f, 0), kPi + (s_seat ? 0.95f : 0.66f), 0, 0.28f) * 1.86f + at; };
        head(put);
        s_lamp.push_back({put({0.9f, -0.1f, 2.2f}), 1.5f, 1}), s_lamp.push_back({put({-1.3f, 0.5f, 1.5f}), 1.0f, 2});     /* (so that he can be seen) */
        for (int i = 0; i < 5; i++) {
            const float a = 6.28f * g();
            const V b = at + V{1.6f * std::cos(a), 0, 1.6f * std::sin(a)};
            lights({b.x, floor_at(b.x, b.z) - 0.02f, b.z}, 0.45f, 2 + i % 4, 7, g);
        }
        const V top = put({-0.35f, 0.86f, -0.2f});
        coral(CoralA, top, {0.1f, 1, 0}, 0.30f, 0.045f, 4, g);
        s_mark.push_back({"head", put({0, 1.0f, 0})});
    }
    /* what he held; and a column that lies where it fell */
    const float tz = s_seat ? 7.6f : 2.6f, tx = s_seat ? -6.9f : -5.9f;
    trident([&](V q) { return turned(q, 0.5f, 0.10f, 0.30f) + V{tx, floor_at(tx, tz) - 0.7f, tz}; }, 5.6f, 0.070f, Glow);
    {
        const V at{-8.0f, 0.60f, 6.4f};
        for (int i = 0; i < 3; i++) {
            static const float where[3][4] = {{0, 0, 2.6f, 1.05f}, {2.35f, 1.55f, 1.5f, 0.80f}, {4.0f, 2.35f, 0.9f, 1.35f}};
            const float *w = where[i];
            lathe(Marble, {{0.02f, 0}, {0.74f, 0.01f}, {0.78f, 0.06f}, {0.77f, w[2] - 0.10f}, {0.70f, w[2] - 0.02f}, {0.02f, w[2] + 0.05f}}, 100, [&](V q) {
                q = q * (1 + 0.05f * (fbm(q * 2.2f + V{(float)i * 9, 3, 1}, 3) - 0.5f));
                return turned(q, w[3], kPi / 2 + 0.05f * (float)i, 0) + V{at.x + w[0], floor_at(at.x + w[0], at.z + w[1]) + 0.60f, at.z + w[1]};
            }, 0.085f, 20);
        }
        coral(CoralB, {at.x + 0.9f, 1.35f, at.z + 0.7f}, {0, 1, 0}, 0.34f, 0.05f, 5, g);
        fan(CoralC, {at.x + 1.7f, 1.2f, at.z + 1.0f}, 1.1f, 0.3f, g);
    }
    /* the piece of the beam that came down, with its waves still on it */
    blob(Frieze, {1.9f, 0.78f, 0.95f}, 0.10f, 60, 30, [&](V q) { return turned(q, 0.55f, 0.25f, -0.35f) + V{12.0f, 1.05f, 9.2f}; }, 0.03f, 4);
    for (int i = 0; i < 40; i++) {
        const bool there = i < 22;
        const float x = there ? mix(9.8f, 14.8f, g()) : (g() < 0.5f ? -1.f : 1.f) * mix(6.5f, 14, g()), z = there ? mix(7.6f, 11.0f, g()) : mix(5.f, 10.f, g()), q0 = 0.06f + 0.34f * g() * g(), a = 6.28f * g(), b = 0.9f * g(), c = 0.9f * g();
        blob(i % 7 == 3 ? Gold : Marble, {q0 * (0.8f + 0.8f * g()), q0 * (0.5f + 0.4f * g()), q0 * (0.8f + 0.5f * g())}, 0.30f, 14, 9, [&](V q) { return turned(q, a, b, c) + V{x, floor_at(x, z) + 0.35f * q0, z}; }, 0.16f, (uint32_t)i);
    }
    vase({-6.6f, floor_at(-6.6f, 9.6f), 9.6f}, 2.15f, 1.9f, 0), vase({6.7f, floor_at(6.7f, 9.6f), 9.6f}, 2.15f, 0.35f, 0), vase({7.9f, floor_at(7.9f, 8.9f) + 0.25f, 8.9f}, 1.15f, 2.4f, 1.45f), vase({-3.0f, floor_at(-3.0f, 9.75f), 9.75f}, 0.85f, 0.5f, 0);
    if (!s_seat) {
        for (const float x : {-5.5f, 0.f, 5.5f})     /* (a little light from behind the viewer) */
            s_lamp.push_back({{x, 6.6f, -13.6f}, 13.f, 1});
        for (int i = 0; i < 6; i++)                 /* (and colours that play in the shells) */
            s_lamp.push_back({{1.86f * ((float)i - 2.5f), 1.35f, -8.6f}, 0.75f, 2 + (i * 3 + 1) % 4});
        /* the best seats: in front, and nearest to the viewer */
        s_near = 1;
        for (int i = -3; i <= 3; i++) {
            const float a = 0.170f * (float)i, z = -6.5f + 0.16f * (float)(i * i);
            const V at{1.86f * (float)i, 1.02f, z};
            shell_seat(at, -a, (uint32_t)(i + 9));
            s_mark.push_back({"seat", at + V{0, 1.18f, -0.42f}});
        }
        s_near = 0;
        sheet(Marble, 200, 14, [&](float u, float v) { const float x = 9.0f * (2 * u - 1), z = -6.5f + 0.054f * x * x; return v < 0.5f ? V{x, mix(-0.2f, 1.04f - 0.03f * fbm({x, 4, 4}, 3), v * 2), z + 0.75f} : V{x, 1.04f - 0.03f * fbm({x, 4, 4}, 3), z + 0.75f - (v - 0.5f) * 5}; });
    }
    /* what grows there */
    for (int i = 0; i < 260; i++) {
        const float x = mix(-15, 15, g()), z = mix(-3.5f, 12, g()), l = std::hypot(x, z - 3.4f), k = g();
        if (l < 7.1f || (l > 9.2f && z < 9.5f && std::fabs(x) > 5) || (std::fabs(x) < 5 && z > 8) || (std::fabs(std::fabs(x) - 13.4f) < 1.8f && z > 8))
            continue;
        const V at{x, floor_at(x, z) - 0.03f, z};
        const Mat m = (Mat)(CoralA + (int)(3.99f * g()));
        if (k < 0.52f)
            lights(at, 0.34f + 0.50f * g(), 2 + (int)(3.99f * g()), 6 + (int)(7 * g()), g);
        else if (k < 0.60f)
            weed(g() < 0.6f ? Weed : WeedB, at, 0.8f + 1.5f * g() * g(), true, g);
        else if (k < 0.75f)
            coral(m, at, {0, 1, 0}, 0.20f + 0.2f * g(), 0.04f, 4, g);
        else if (k < 0.88f)
            fan(m, at, 0.6f + 0.7f * g(), 0.8f * (g() - 0.5f), g);
        else
            brain(m, at, 0.2f + 0.3f * g(), (uint32_t)i);
    }
    for (int i = 0; i < 44; i++) {              /* tall weed, at both sides, with lights in it */
        const float s = i % 2 ? 1.f : -1.f, z = mix(2, 26, g()), x = s * (std::max(17.5f, (z + 15) * 0.52f) + 7 * g());
        const float l = 4 + 9 * g(), y = floor_at(x, z);
        weed(g() < 0.7f ? Weed : WeedB, {x, y, z}, l, true, g);
        for (int k = 2; k < 9; k++)
            if (g() < 0.35f) {
                const V b{x + 0.5f * (g() - 0.5f), y + l * 0.1f * (float)k, z - 0.15f};
                blob(i % 3 ? GlowG : Glow, {0.05f, 0.06f, 0.05f}, 1, 8, 6, here(b));
            }
    }
    for (int i = 0; i < 34; i++) {              /* and on the temple itself */
        const float k = g();
        if (k < 0.45f) {
            const float x = mix(-13.0f, 9.8f, g());
            weed(g() < 0.6f ? Weed : WeedB, {x, foot + 0.02f, kFront - 1.62f}, 0.5f + 1.3f * g() * g(), false, g);
        } else {
            const float x = (g() < 0.5f ? -1.f : 1.f) * mix(8.7f, 11.9f, g());
            const V at{x, base, mix(12.7f, 13.3f, g())};
            if (g() < 0.5f)
                lights(at, 0.45f + 0.3f * g(), 2 + (int)(3.99f * g()), 8, g);
            else
                coral((Mat)(CoralA + (int)(3.99f * g())), at, {0, 1, 0}, 0.24f, 0.04f, 4, g);
        }
    }
    city(g);
    const V stands = s_seat ? V{23.4f, 4.3f, 16.2f} : V{27.6f, 4.3f, 33.5f};
    god(stands, 16.8f, true);
    god({-stands.x, stands.y, stands.z}, 16.8f, false);
}

/* --- what a ray meets -------------------------------------------------------------------------------- */

struct Node { V lo, hi; int first, many; };     /* many 0: its children are first and first + 1 */
static std::vector<Node> s_node;
static void bounds(int a, int b, V &lo, V &hi)
{
    lo = {1e9f, 1e9f, 1e9f}, hi = lo * -1;
    for (int i = a; i < b; i++)
        for (const V v : {s_tri[i].a, s_tri[i].a + s_tri[i].e1, s_tri[i].a + s_tri[i].e2})
            lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)}, hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
}
static void split(int node, int a, int b)
{
    V lo, hi;
    bounds(a, b, lo, hi);
    s_node[node] = {lo, hi, a, b - a};
    if (b - a <= 3)
        return;
    const auto mid = [](const Tri &t) { return t.a + (t.e1 + t.e2) * (1 / 3.f); };
    V cl{1e9f, 1e9f, 1e9f}, ch = cl * -1;
    for (int i = a; i < b; i++) {
        const V m = mid(s_tri[i]);
        cl = {std::min(cl.x, m.x), std::min(cl.y, m.y), std::min(cl.z, m.z)}, ch = {std::max(ch.x, m.x), std::max(ch.y, m.y), std::max(ch.z, m.z)};
    }
    constexpr int bins = 16;
    float best = 1e30f, at = 0;
    int axis = -1;
    const auto part = [](V v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; };
    for (int k = 0; k < 3; k++) {
        const float l = part(cl, k), w = part(ch, k) - l;
        if (w < 1e-6f)
            continue;
        struct Bin { V lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f}; int n = 0; } bin[bins];
        for (int i = a; i < b; i++) {
            Bin &o = bin[std::min(bins - 1, (int)((part(mid(s_tri[i]), k) - l) / w * bins))];
            o.n++;
            for (const V v : {s_tri[i].a, s_tri[i].a + s_tri[i].e1, s_tri[i].a + s_tri[i].e2})
                o.lo = {std::min(o.lo.x, v.x), std::min(o.lo.y, v.y), std::min(o.lo.z, v.z)}, o.hi = {std::max(o.hi.x, v.x), std::max(o.hi.y, v.y), std::max(o.hi.z, v.z)};
        }
        const auto area = [](V lo, V hi) { const V d = hi - lo; return d.x < 0 ? 0.f : d.x * d.y + d.y * d.z + d.z * d.x; };
        float left[bins];
        V l0{1e9f, 1e9f, 1e9f}, h0 = l0 * -1;
        int n = 0;
        for (int i = 0; i < bins; i++) {
            l0 = {std::min(l0.x, bin[i].lo.x), std::min(l0.y, bin[i].lo.y), std::min(l0.z, bin[i].lo.z)}, h0 = {std::max(h0.x, bin[i].hi.x), std::max(h0.y, bin[i].hi.y), std::max(h0.z, bin[i].hi.z)};
            n += bin[i].n;
            left[i] = area(l0, h0) * (float)n;
        }
        l0 = {1e9f, 1e9f, 1e9f}, h0 = l0 * -1, n = 0;
        for (int i = bins - 1; i > 0; i--) {
            l0 = {std::min(l0.x, bin[i].lo.x), std::min(l0.y, bin[i].lo.y), std::min(l0.z, bin[i].lo.z)}, h0 = {std::max(h0.x, bin[i].hi.x), std::max(h0.y, bin[i].hi.y), std::max(h0.z, bin[i].hi.z)};
            n += bin[i].n;
            const float cost = left[i - 1] + area(l0, h0) * (float)n;
            if (cost < best)
                best = cost, axis = k, at = l + w * (float)i / bins;
        }
    }
    if (axis < 0)
        return;
    const int m = (int)(std::partition(s_tri.begin() + a, s_tri.begin() + b, [&](const Tri &t) { return part(mid(t), axis) < at; }) - s_tri.begin());
    if (m == a || m == b)
        return;
    const int child = (int)s_node.size();
    s_node.resize(child + 2);
    s_node[node].first = child, s_node[node].many = 0;
    split(child, a, m);
    split(child + 1, m, b);
}
struct Hit { float t = 1e9f, u = 0, v = 0; int tri = -1; };
/* keep(t, w): whether that one, so far away, is there at all for this ray. */
template <class Keep> static bool cast_if(V o, V d, Hit &h, bool any, const Keep &keep)
{
    const V k{1 / (std::fabs(d.x) < 1e-9f ? 1e-9f : d.x), 1 / (std::fabs(d.y) < 1e-9f ? 1e-9f : d.y), 1 / (std::fabs(d.z) < 1e-9f ? 1e-9f : d.z)};
    int stack[64], n = 0;
    stack[n++] = 0;
    const auto enter = [&](const Node &b) {
        const float x0 = (b.lo.x - o.x) * k.x, x1 = (b.hi.x - o.x) * k.x, y0 = (b.lo.y - o.y) * k.y, y1 = (b.hi.y - o.y) * k.y, z0 = (b.lo.z - o.z) * k.z, z1 = (b.hi.z - o.z) * k.z;
        const float in = std::max(std::max(std::min(x0, x1), std::min(y0, y1)), std::max(std::min(z0, z1), 0.f)), out = std::min(std::min(std::max(x0, x1), std::max(y0, y1)), std::min(std::max(z0, z1), h.t));
        return in <= out ? in : 1e30f;
    };
    while (n) {
        const Node &b = s_node[stack[--n]];
        if (b.many) {
            for (int i = b.first; i < b.first + b.many; i++) {
                const Tri &t = s_tri[i];
                const V p = cross(d, t.e2);
                const float det = dot(t.e1, p);
                if (std::fabs(det) < 1e-12f)
                    continue;
                const float inv = 1 / det;
                const V s = o - t.a;
                const float u = dot(s, p) * inv;
                if (u < 0 || u > 1)
                    continue;
                const V q = cross(s, t.e1);
                const float v = dot(d, q) * inv;
                if (v < 0 || u + v > 1)
                    continue;
                const float w = dot(t.e2, q) * inv;
                if (w > 1e-4f && w < h.t && keep(t, w)) {
                    h = {w, u, v, i};
                    if (any)
                        return true;
                }
            }
            continue;
        }
        const float a = enter(s_node[b.first]), c = enter(s_node[b.first + 1]);
        if (a < c) {
            if (c < 1e29f)
                stack[n++] = b.first + 1;
            stack[n++] = b.first;
        } else {
            if (a < 1e29f)
                stack[n++] = b.first;
            if (c < 1e29f)
                stack[n++] = b.first + 1;
        }
    }
    return h.tri >= 0;
}
static bool cast(V o, V d, Hit &h, bool any) { return cast_if(o, d, h, any, [](const Tri &, float) { return true; }); }
static bool sees(V a, V d, float far)
{
    Hit h;
    h.t = far;
    return !cast(a, d, h, true);
}

/* --- what it is made of, and how long it has lain there --------------------------------------------- */

struct Skin { V color; float shine = 0; };
/* Marble that has lain there: veins in it, and a crack here and there from the day it sank. */
static V veined(V p)
{
    const float a = std::fabs(fbm(p * 0.9f + V{fbm(p * 2.1f, 3), 0, 0} * 1.6f, 4) - 0.5f), b = std::fabs(fbm(p * 2.6f + V{7, 1, 2}, 4) - 0.5f);
    const float crack = std::fabs(fbm(p * 0.75f + V{31, 5, 3} + V{1, 1, 1} * (0.35f * fbm(p * 4.f, 3)), 4) - 0.5f);
    if (crack < 0.0024f && fbm(p * 0.35f + V{2, 9, 4}, 2) > 0.50f)
        return {0.13f, 0.15f, 0.17f};
    return mix(V{0.84f, 0.85f, 0.82f}, V{0.45f, 0.54f, 0.60f}, 0.75f * smooth(0.030f, 0.0f, a) + 0.35f * smooth(0.025f, 0.f, b));
}

static Skin on_paint(const Tri &t, float a, float b)
{
    const Painted &p = s_paint[t.paint];
    float u = t.uv[0] * (1 - a - b) + t.uv[2] * a + t.uv[4] * b, v = t.uv[1] * (1 - a - b) + t.uv[3] * a + t.uv[5] * b;
    u -= std::floor(u), v = clamp01(v);
    const float x = u * (float)p.w - 0.5f, y = v * (float)p.h - 0.5f;
    const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    V c;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            const uint8_t *q = &p.rgb[3 * ((size_t)std::min(p.h - 1, std::max(0, y0 + j)) * p.w + (size_t)((x0 + i + p.w) % p.w))];
            const float w = (i ? x - (float)x0 : 1 - x + (float)x0) * (j ? y - (float)y0 : 1 - y + (float)y0);
            c = c + V{std::pow(q[0] / 255.f, 2.2f), std::pow(q[1] / 255.f, 2.2f), std::pow(q[2] / 255.f, 2.2f)} * w;
        }
    /* the glaze is black and smooth; the clay is not; and gold is gold */
    const float bright = std::max(c.x, std::max(c.y, c.z)), gold = c.x > 0.8f && c.y > 0.45f && c.z < 0.16f ? 1.f : 0.f;
    return {c, gold > 0 ? 0.7f : mix(0.42f, 0.10f, smooth(0.02f, 0.4f, bright))};
}
static Skin skin(Mat m, V p, V n, bool fine)
{
    const float a = fbm(p * 0.55f + V{3, 1, 8}, 4), b = fbm(p * 3.3f, fine ? 4 : 2), c = fine ? fbm(p * 13.f, 3) : 0.5f;
    const V gold{0.95f, 0.64f, 0.23f}, lapis{0.040f, 0.105f, 0.44f};
    V col{0.5f, 0.5f, 0.5f};
    float shine = 0, silt = 0.85f, algae = 0.7f;
    switch (m) {
    case Marble: col = veined(p), shine = 0.08f; break;
    case Shell: {                       /* mother of pearl: rose, gold, sea green and violet, by the way it turns */
        const float w = 2.2f * n.x + 1.6f * n.y + 0.9f * p.y + 0.7f * b;
        const V rose{1.0f, 0.62f, 0.66f}, sand{1.0f, 0.86f, 0.62f}, sea{0.52f, 0.95f, 0.90f}, plum{0.72f, 0.58f, 1.0f};
        const float t = 4 * (w * 0.32f + 8 - std::floor(w * 0.32f + 8)), q = t - std::floor(t), e = q * q * (3 - 2 * q);
        col = t < 1 ? mix(rose, sand, e) : t < 2 ? mix(sand, sea, e) : t < 3 ? mix(sea, plum, e) : mix(plum, rose, e);
        shine = 0.46f, silt = 0.04f, algae = 0;
        break;
    }
    case Velvet: col = mix(V{0.86f, 0.045f, 0.075f}, V{0.66f, 0.030f, 0.055f}, b), silt = 0.05f, algae = 0; break;
    case Frieze: {                      /* waves of gold on blue, all along the beam */
        const float y = p.y - 11.9f;
        col = V{0.86f, 0.89f, 0.93f}, shine = 0.60f, algae = 0, silt = 0.2f;
        if (y > 1.62f && n.z < -0.5f) {     /* (the gable: blue, with stars) */
            const float gx = p.x / 0.42f, gy = y / 0.42f, d = std::hypot(gx - std::floor(gx) - 0.5f, gy - std::floor(gy) - 0.5f);
            col = d < 0.09f ? gold : lapis * (0.8f + 0.4f * b), shine = d < 0.09f ? 0.6f : 0.12f;
            break;
        }
        if (y > 0.20f && y < 1.26f && std::fabs(p.x) < 5.9f && n.z < -0.5f) {      /* (where his name is, only the blue) */
            col = lapis * (0.45f + 0.2f * b), shine = 0.10f;
            if (y < 0.25f || y > 1.21f || std::fabs(p.x) > 5.82f)
                col = gold, shine = 0.6f;
        } else if (y > 0.46f && y < 1.18f && n.z < -0.5f) {
            const float t = std::fmod(p.x / 0.95f + 100, 1.f), v = (y - 0.46f) / 0.72f, w = 0.26f + 0.36f * std::fabs(std::sin(kPi * t)), curl = std::hypot(t - 0.60f, (v - 0.50f) * 0.62f);
            const bool on = std::fabs(v - w) < 0.075f || (curl > 0.11f && curl < 0.155f && t > 0.48f) || v < 0.08f || v > 0.92f;
            col = on ? gold : lapis * (0.8f + 0.4f * b), shine = on ? 0.5f : 0.1f, silt = 0.4f;
        } else if ((y > 0.38f && y < 0.47f) || (y > 1.17f && y < 1.28f)) {
            col = gold, shine = 0.5f, silt = 0.5f;
        }
        break;
    }
    /* (what they made does not grow old) */
    case Gold: col = V{1.0f, 0.70f, 0.27f}, shine = 0.72f, algae = 0, silt = 0.12f; break;
    case Silver: col = V{0.86f, 0.89f, 0.93f}, shine = 0.62f, algae = 0, silt = 0.25f; break;
    case Ivory: col = mix(V{0.96f, 0.91f, 0.80f}, V{0.90f, 0.82f, 0.68f}, b), shine = 0.16f, algae = 0, silt = 0.2f; break;
    case Cloth: col = V{0.95f, 0.91f, 0.83f}, shine = 0.10f, algae = 0, silt = 0.15f; break;
    case Fire: col = V{0.90f, 0.36f, 0.16f}, silt = 0, algae = 0; break;
    case Mosaic: {                      /* the city as it lay: a hill, and about it sea and land by turns, and a way in to it */
        const float x = p.x, z = p.z - 3.4f, l = std::hypot(x, z), w = std::atan2(z, x);
        const float gu = l / 0.075f, gv = w * l / 0.075f, u = std::fabs(gu - std::floor(gu) - 0.5f), v = std::fabs(gv - std::floor(gv) - 0.5f), k = hash1((uint32_t)((int)gu * 7919 + (int)std::floor(gv) * 104729 + 7));
        const V sea{0.03f, 0.46f, 0.52f}, foam{0.62f, 0.86f, 0.84f}, land{0.92f, 0.85f, 0.70f};
        const bool canal = std::fabs(x) < 0.30f && z < 0 && l > 1.7f;
        const bool wet = canal || (l > 1.70f && l < 2.45f) || (l > 3.20f && l < 4.05f) || l > 4.90f;
        if (wet) {
            const float row = l / 0.19f, y = row + 0.32f * std::sin(w * std::floor(6 + 4 * l) + 1.7f * std::floor(row));
            col = mix(lapis, sea, 0.5f + 0.5f * std::sin(y * kPi));
            if (std::fabs(y - std::floor(y) - 0.5f) < 0.13f)
                col = foam;
        } else if (l <= 1.70f) {
            const float star = 0.62f + 0.75f * std::pow(std::fabs(std::cos(4 * w)), 3.f);
            col = l < star ? gold : l > 1.45f ? V{0.80f, 0.20f, 0.12f} : land;
        } else {                        /* houses, in rows */
            const float row = std::floor((l - 1.7f) / 0.24f), cell = std::floor(w * (10 + 5 * row));
            const float h1 = hash1((uint32_t)(cell * 31 + row * 911 + 5000));
            col = h1 < 0.22f ? V{0.72f, 0.24f, 0.14f} : h1 < 0.36f ? gold : h1 < 0.48f ? lapis : land;
        }
        col = u > 0.42f || v > 0.42f ? col * 0.35f : col * (0.76f + 0.48f * k);
        shine = 0.16f, silt = 0.18f, algae = 0;
        break;
    }
    case Sand: col = mix(V{0.62f, 0.58f, 0.48f}, V{0.46f, 0.43f, 0.36f}, b) * (0.86f + 0.28f * c), silt = 0, algae = 0.25f; break;
    case Clay: {
        col = mix(V{0.55f, 0.24f, 0.12f}, V{0.42f, 0.18f, 0.10f}, b);
        break;
    }
    case City: col = V{0.90f, 0.86f, 0.78f} * (0.8f + 0.4f * b), silt = 0, algae = 0; break;
    case CoralA: col = mix(V{0.90f, 0.22f, 0.36f}, V{0.98f, 0.52f, 0.58f}, c), silt = 0.15f, algae = 0; break;
    case CoralB: col = mix(V{0.98f, 0.42f, 0.10f}, V{1.00f, 0.68f, 0.30f}, c), silt = 0.15f, algae = 0; break;
    case CoralC: col = mix(V{0.46f, 0.24f, 0.82f}, V{0.70f, 0.50f, 0.95f}, c), silt = 0.15f, algae = 0; break;
    case CoralD: col = mix(V{0.95f, 0.78f, 0.36f}, V{1.00f, 0.92f, 0.66f}, c), silt = 0.15f, algae = 0; break;
    case Weed: col = mix(V{0.05f, 0.22f, 0.12f}, V{0.12f, 0.36f, 0.18f}, b), silt = 0, algae = 0; break;
    case WeedB: col = mix(V{0.22f, 0.15f, 0.05f}, V{0.36f, 0.27f, 0.09f}, b), silt = 0, algae = 0; break;
    case Canvas: col = V{0.62f, 0.62f, 0.60f}, silt = 0, algae = 0; break;
    case Dark: col = {0.010f, 0.014f, 0.024f}, silt = 0, algae = 0; break;
    default: col = {0.6f, 0.6f, 0.6f}, silt = 0, algae = 0; break;
    }
    /* a green coat here and there; sand on whatever looks up */
    const float g = algae * smooth(0.50f, 0.70f, a + 0.30f * (b - 0.5f));
    col = mix(col, V{0.07f, 0.20f, 0.15f} * (0.7f + 0.8f * c), 0.75f * g), shine *= 1 - 0.9f * g;
    const float s = silt * smooth(0.35f, 0.88f, n.y + 0.50f * (b - 0.5f) + 0.20f * (c - 0.5f));
    col = mix(col, V{0.56f, 0.52f, 0.43f} * (0.85f + 0.3f * c), 0.60f * s), shine *= 1 - s;
    return {col, shine};
}

/* --- the light ------------------------------------------------------------------------------------------ */

/* Layers: the water's own, a flash from above, the screen, the bulbs, and what glows by itself. */
enum { Day, Sun, Screen, Lamps, Glows, Layers };
static const V kAbsorb{0.0105f, 0.0072f, 0.0055f};
static constexpr float kScatter = 0.0045f;
/* (the glow before the screen is seen better than it would be) */
static constexpr float kShafts = 5.0f, kGlow = 5.0f;
static inline V through(float far) { return {std::exp(-far * (kAbsorb.x + kScatter)), std::exp(-far * (kAbsorb.y + kScatter)), std::exp(-far * (kAbsorb.z + kScatter))}; }
static const V kSun = unit({0.46f, 1, 0.05f});     /* towards where the lightning is */
static const V kSunLight{4.0f, 5.6f, 7.4f};
static const V kLampLight[6] = {{1.0f, 0.42f, 0.15f}, {1.0f, 0.80f, 0.58f}, {0.08f, 0.70f, 1.0f}, {0.52f, 0.20f, 1.0f}, {0.10f, 1.0f, 0.55f}, {1.0f, 0.22f, 0.58f}};
/* What the water is, from every side: a little more of it from above. */
static V water(float up) { return V{0.0035f, 0.0200f, 0.0420f} * (0.35f + 0.95f * clamp01(0.5f + 0.5f * up)); }

/* How the waves far above gather it: a net of light, 1 on the whole. */
static float gathered(float x, float z)
{
    const auto one = [](float x, float z, float k) {
        const float a = std::sin(x * 1.3f * k + 1.7f * std::sin(z * 0.9f * k + 0.4f) + 0.5f), b = std::sin(z * 1.4f * k - 1.5f * std::sin(x * 0.8f * k - 0.7f) + 1.9f);
        const float v = 1 - std::min(1.f, 0.95f * std::fabs(a + b));
        return v * v * v;
    };
    return 0.34f + 1.9f * one(x, z, 0.85f) + 1.3f * one(x * 0.9f + z * 0.4f + 3, z * 0.9f - x * 0.4f, 1.9f);
}
static float phase(float c) { constexpr float g = 0.35f; return (1 - g * g) / (4 * kPi * std::pow(1 + g * g - 2 * g * c, 1.5f)); }

struct Light { V l[Layers]; };
/* What reaches p directly; n null: it is only water there, seen along `see`. */
static void direct(V p, const V *n, V see, Rng &g, Light &o, bool lamps, float shine = 0)
{
    const V at = n ? p + *n * 2e-3f : p, mirror = n ? see - *n * (2 * dot(see, *n)) : see;
    const auto sent = [&](V d, float c) {      /* of the light from there, back towards the eye */
        const float s = std::max(0.f, dot(mirror, d)), s2 = s * s, s4 = s2 * s2, s8 = s4 * s4;
        return (1 - 0.55f * shine) * c / kPi + shine * c * (s8 * 1.15f + s8 * s8 * s8 * s8 * 2.6f);
    };
    {
        const V d = unit(kSun + V{g() - 0.5f, g() - 0.5f, g() - 0.5f} * 0.020f);
        const float c = n ? dot(*n, d) : 1;
        if (c > 0 && sees(at, d, 1e8f)) {
            const float up = (40 - p.y) / d.y;
            o.l[Sun] = o.l[Sun] + kSunLight * (gathered(p.x + d.x * up, p.z + d.z * up) * (n ? sent(d, c) : phase(-dot(see, d))));
        }
    }
    if (n) {                            /* the water's own light, where nothing is in the way of it */
        const float a = 2 * kPi * g(), r2 = g(), r1 = std::sqrt(r2);
        const V b = unit(std::fabs(n->x) > 0.9f ? cross(*n, V{0, 1, 0}) : cross(*n, V{1, 0, 0})), e = cross(*n, b);
        const V d = b * (r1 * std::cos(a)) + e * (r1 * std::sin(a)) + *n * std::sqrt(1 - r2);
        if (sees(at, d, 14))
            o.l[Day] = o.l[Day] + water(d.y);
    }
    {
        const V q{kScreenX * (2 * g() - 1), mix(kScreen0, kScreen1, g()), kScreenZ - 0.12f}, to = q - p;
        const float l = len(to);
        const V d = to * (1 / l);
        const float c = n ? dot(*n, d) : 1, cs = d.z;
        if (c > 0 && cs > 0.01f && sees(at, d, l - 0.02f)) {
            const float area = 2 * kScreenX * (kScreen1 - kScreen0);
            o.l[Screen] = o.l[Screen] + through(l) * (std::min(3.f, area * cs / (l * l)) * (n ? sent(d, c) : phase(-dot(see, d))));
        }
    }
    if (lamps && !s_lamp.empty()) {
        float all = 0;
        static thread_local std::vector<float> w;
        w.resize(s_lamp.size());
        for (size_t i = 0; i < s_lamp.size(); i++) {
            const V to = s_lamp[i].at - p;
            all += w[i] = s_lamp[i].strong / (dot(to, to) + 0.15f);
        }
        float a = g() * all;
        size_t i = 0;
        while (i + 1 < w.size() && (a -= w[i]) > 0)
            i++;
        const V to = s_lamp[i].at + V{g() - 0.5f, g() - 0.5f, g() - 0.5f} * 0.10f - p;
        const float l = len(to);
        const V d = to * (1 / std::max(1e-3f, l));
        const float c = n ? dot(*n, d) : 1;
        if (c > 0 && sees(at, d, l - 0.16f))
            o.l[s_lamp[i].kind >= 2 ? Glows : Lamps] = o.l[s_lamp[i].kind >= 2 ? Glows : Lamps] + kLampLight[s_lamp[i].kind] * through(l) * (0.36f * s_lamp[i].strong / (l * l + 0.10f) * all / std::max(1e-9f, w[i]) * (n ? sent(d, c) : phase(-dot(see, d))));
    }
}

/* The surface, far above, from below: bright right over one, where the sky comes in, and moving. */
static V overhead(V o, V d)
{
    if (d.y < 0.05f)
        return {};
    const float t = (44 - o.y) / d.y, open = smooth(0.42f, 0.90f, d.y);
    const V p = o + d * t, k = through(0.75f * t);
    const float net = gathered(0.55f * p.x, 0.55f * p.z), soft = fbm({p.x * 0.05f, 3, p.z * 0.05f}, 4);
    return V{0.10f, 0.40f, 0.62f} * k * (open * (0.30f + 0.70f * net) * (0.4f + 1.2f * soft) + 0.05f * smooth(0.05f, 0.45f, d.y));
}

struct Film {
    int w, h;
    std::vector<V> on[Layers], in[Layers];      /* on what is there (without its colour); in the water before it */
    std::vector<V> color, facing;               /* its colour, seen through that water; and which way it looks */
    std::vector<float> far, canvas, near;
    void size(int wide, int high)
    {
        const size_t n = (size_t)(w = wide) * (size_t)(h = high);
        for (int i = 0; i < Layers; i++)
            on[i].assign(n, V{}), in[i].assign(n, V{});
        color.assign(n, V{}), facing.assign(n, V{}), far.assign(n, 0), canvas.assign(n, 0), near.assign(n, 0);
    }
    void mean(int k, int many)                  /* of so many samples */
    {
        const float one = 1 / (float)std::max(1, many);
        for (int i = 0; i < Layers; i++)
            on[i][k] = on[i][k] * one, in[i][k] = in[i][k] * one;
        color[k] = color[k] * one, facing[k] = facing[k] * one, far[k] *= one, canvas[k] *= one, near[k] *= one;
    }
};

/* What one ray from the eye brings back, that has met h (or nothing). */
static void follow(Film &f, int k, V o, V d, Hit h, bool met, Rng &g)
{
    const float far = met ? h.t : 260;
    {   /* the water on the way there */
        const float reach = std::min(far, 60.f), t = reach * g();
        Light l{};
        const V p = o + d * t;
        direct(p, nullptr, d, g, l, false);
        const V k2 = through(t) * (kScatter * reach);
        for (int i = 0; i < Layers; i++)
            f.in[i][k] = f.in[i][k] + l.l[i] * k2 * (i == Sun ? kShafts : i == Screen ? kGlow : 1.f);
        /* and the water itself: what is far off is lost in it */
        const float lost = 1 - std::exp(-far * 0.012f);
        f.in[Day][k] = f.in[Day][k] + water(0.6f * d.y + 0.2f) * lost;
    }
    if (!met) {
        f.far[k] += far;
        f.facing[k] = f.facing[k] + V{0, 1, 0};
        if (s_seat)
            f.in[Day][k] = f.in[Day][k] + overhead(o, d);
        return;
    }
    V keep{1, 1, 1};
    for (int bounce = 0; bounce < 4; bounce++) {
        const Tri &t = s_tri[h.tri];
        const V p = o + d * h.t;
        V flat = unit(cross(t.e1, t.e2)), n = unit(t.na * (1 - h.u - h.v) + t.nb * h.u + t.nc * h.v);
        if (dot(flat, d) > 0)
            flat = flat * -1;
        if (dot(n, flat) < 0)
            n = n * -1;
        if (bounce == 0 && t.m != Canvas && t.m != City && t.m != Silver && t.m != Ivory && t.m != Cloth && t.m != Shell && t.m < Fire) {      /* its grain */
            const float s1 = t.m == Sand ? 5.f : 12.f, much = t.m == Sand ? 0.55f : t.m == Marble ? 0.22f : t.m == Velvet ? 0.10f : 0.035f, e = 0.25f / s1;
            const auto at = [&](V q) { return fbm(q * s1, 4); };
            const float v0 = at(p);
            const V grad{(at(p + V{e, 0, 0}) - v0) / 0.25f, (at(p + V{0, e, 0}) - v0) / 0.25f, (at(p + V{0, 0, e}) - v0) / 0.25f};
            n = unit(n - (grad - n * dot(grad, n)) * much);
            if (dot(n, d) > -0.02f)
                n = unit(n - d * (dot(n, d) + 0.05f));
        }
        Skin c = t.paint >= 0 ? on_paint(t, h.u, h.v) : skin(t.m, p, n, bounce == 0);
        if (s_seat && t.m == Velvet && bounce == 0) {     /* near by it is seen what velvet does: dark from before, light along its folds */
            const float e = 1 - std::fabs(dot(n, d));
            c.color = c.color * ((0.30f + 0.95f * e * e) * (0.80f + 0.40f * fbm(p * 5.f, 3))) + V{0.30f, 0.050f, 0.075f} * (0.55f * std::pow(e, 5.f));
        }
        if (bounce == 0) {
            const V w = through(h.t);
            f.color[k] = f.color[k] + c.color * w;
            f.facing[k] = f.facing[k] + n;
            f.far[k] += h.t;
            f.near[k] += t.near;
            if (t.m == Canvas) {        /* how much of the picture gets through what is on it */
                const float a = fbm({p.x * 0.8f, p.y * 0.8f, 2}, 5), run = fbm({p.x * 2.2f, p.y * 0.16f, 8}, 4), low = smooth(1.6f, 0.0f, p.y - kScreen0);
                f.canvas[k] += clamp01(1 - 0.55f * smooth(0.52f, 0.72f, a) - 0.40f * smooth(0.55f, 0.78f, run) - 0.40f * low * fbm({p.x * 1.6f, p.y * 1.6f, 4}, 4));
            }
            const float rim = std::pow(1 - std::fabs(dot(n, d)), 2.f);
            if (t.m == Bulb)
                f.in[Lamps][k] = f.in[Lamps][k] + kLampLight[1] * w * 9;
            else if (t.m == Fire)       /* (it shimmers, as if there were flames in it) */
                f.in[Lamps][k] = f.in[Lamps][k] + V{1.0f, 0.36f, 0.11f} * w * (2.2f + 4.6f * std::pow(fbm(V{p.x * 1.7f, p.y * 1.1f, p.z * 1.7f}, 3), 2.f) + 1.2f * rim);
            else if (t.m == Lit || t.m == LitB)
                f.in[t.m == Lit ? Lamps : Glows][k] = f.in[t.m == Lit ? Lamps : Glows][k] + kLampLight[t.m == Lit ? 0 : 2] * w * 9.f;
            else if (t.m >= Glow && t.m <= GlowP)
                f.in[Glows][k] = f.in[Glows][k] + kLampLight[2 + t.m - Glow] * w * (1.1f + 1.6f * rim);
        } else {
            keep = keep * c.color * through(h.t);
        }
        Light l{};
        direct(p + flat * 1e-3f, &n, d, g, l, true, c.shine);
        for (int i = 0; i < Layers; i++) {
            V add = l.l[i] * keep;
            if (bounce) {               /* no single one is let to be a spark */
                const float m = std::max(add.x, std::max(add.y, add.z));
                if (m > 2.5f)
                    add = add * (2.5f / m);
            }
            f.on[i][k] = f.on[i][k] + add;
        }
        if (bounce == 3)
            break;
        /* on, anywhere above it; off gold, mostly the way a mirror would */
        V way;
        if (g() < c.shine) {
            const V r = d - n * (2 * dot(d, n));
            way = unit(r + V{g() - 0.5f, g() - 0.5f, g() - 0.5f} * 0.42f);
        } else {
            const float a = 2 * kPi * g(), r2 = g(), r = std::sqrt(r2);
            const V b = unit(std::fabs(n.x) > 0.9f ? cross(n, V{0, 1, 0}) : cross(n, V{1, 0, 0})), e = cross(n, b);
            way = b * (r * std::cos(a)) + e * (r * std::sin(a)) + n * std::sqrt(1 - r2);
        }
        if (dot(way, flat) <= 0.01f)
            break;
        o = p + flat * 2e-3f, d = way;
        h = Hit();
        if (!cast(o, d, h, false))
            break;
    }
}

#ifndef JELLY5_SEAT
static int s_only[4] = {0, 0, 1 << 20, 1 << 20};
static void shoot(Film &f, int x, int y, int samples)
{
    if (x < s_only[0] || y < s_only[1] || x >= s_only[2] || y >= s_only[3])
        return;
    Rng g{mangle((uint32_t)(y * f.w + x) * 2654435761u + 77) | 1};
    const int k = y * f.w + x;
    const float half = std::tan(kWide * kPi / 180), aspect = (float)f.h / (float)f.w;
    const V look = unit(V{0, s_eye.y + 30 * std::tan(kUp * kPi / 180), s_eye.z + 30} - s_eye), right = unit(cross(V{0, 1, 0}, look)), up = cross(look, right);
    for (int s = 0; s < samples; s++) {
        const float px = ((float)x + g()) / (float)f.w * 2 - 1, py = 1 - ((float)y + g()) / (float)f.h * 2;
        const V d = unit(look + right * (px * half) + up * (py * half * aspect));
        Hit h;
        const bool met = cast(s_eye, d, h, false);
        follow(f, k, s_eye, d, h, met, g);
    }
    f.mean(k, samples);
}
#endif

static void pfm(const std::string &name, int w, int h, const std::vector<V> &p)
{
    FILE *f = std::fopen(name.c_str(), "wb");
    std::fprintf(f, "PF\n%d %d\n-1.0\n", w, h);
    for (int y = h - 1; y >= 0; y--)
        std::fwrite(&p[(size_t)y * w], sizeof(V), (size_t)w, f);
    std::fclose(f);
}

/* What is painted there, and then all of it. */
static bool made(const char *painted)
{
    static const char *const paint[Paints] = {"beam", "gable", "floor", "vase", "key", "goldkey", "leaves"};
    for (int i = 0; i < Paints; i++)
        if (!load(std::string(painted) + "/" + paint[i] + ".ppm", s_paint[i])) {
            std::fprintf(stderr, "no %s.ppm there: attic.py makes it\n", paint[i]);
            return false;
        }
    build();
    return true;
}
static void sorted()
{
    s_node.reserve(s_tri.size() * 2 + 2);
    s_node.resize(1);
    split(0, 0, (int)s_tri.size());
    std::fprintf(stderr, "%zu triangles, %zu nodes, %zu lamps\n", s_tri.size(), s_node.size(), s_lamp.size());
}
static void rows_of(int h, const std::function<void(int)> &row)
{
    std::atomic<int> next{0};
    std::vector<std::thread> t;
    for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); i++)
        t.emplace_back([&] {
            for (int y; (y = next++) < h;) {
                row(y);
                if (y % 60 == 0)
                    std::fprintf(stderr, "row %d of %d\n", y, h);
            }
        });
    for (std::thread &e : t)
        e.join();
}
static const char *const kLayerName[Layers] = {"day", "sun", "screen", "lamps", "glows"};
static void write(const Film &f, const std::string &out)
{
    for (int i = 0; i < Layers; i++)
        pfm(out + "-" + kLayerName[i] + "-on.pfm", f.w, f.h, f.on[i]), pfm(out + "-" + kLayerName[i] + "-in.pfm", f.w, f.h, f.in[i]);
    pfm(out + "-color.pfm", f.w, f.h, f.color);
    pfm(out + "-facing.pfm", f.w, f.h, f.facing);
    std::vector<V> rest(f.far.size());
    for (size_t i = 0; i < rest.size(); i++)
        rest[i] = {f.far[i], f.canvas[i], f.near[i]};
    pfm(out + "-rest.pfm", f.w, f.h, rest);
}

#ifndef JELLY5_SEAT
int main(int argc, char **argv)
{
    if (argc < 6)
        return 1;
    if (argc > 9)                       /* (only that part of it) */
        for (int i = 0; i < 4; i++)
            s_only[i] = std::atoi(argv[6 + i]);
    Film f;
    const int samples = std::atoi(argv[3]);
    const std::string out = argv[4];
    if (!made(argv[5]))
        return 1;
    sorted();
    f.size(std::atoi(argv[1]), std::atoi(argv[2]));
    rows_of(f.h, [&](int y) {
        for (int x = 0; x < f.w; x++)
            shoot(f, x, y, samples);
    });
    write(f, out);
    /* where things are on the picture, of 1920 by 1080: the screen's corners, the lamps */
    FILE *o = std::fopen((out + ".txt").c_str(), "w");
    const float half = std::tan(kWide * kPi / 180), aspect = 9.f / 16;
    const V look = unit(V{0, s_eye.y + 30 * std::tan(kUp * kPi / 180), s_eye.z + 30} - s_eye), right = unit(cross(V{0, 1, 0}, look)), up = cross(look, right);
    const auto at = [&](V p) {
        const V d = p - s_eye;
        const float z = dot(d, look);
        return V{960 * (1 + dot(d, right) / (z * half)), 540 * (1 - dot(d, up) / (z * half * aspect)), z};
    };
    for (const V c : {V{-kScreenX, kScreen1, kScreenZ}, V{kScreenX, kScreen1, kScreenZ}, V{kScreenX, kScreen0, kScreenZ}, V{-kScreenX, kScreen0, kScreenZ}})
        std::fprintf(o, "screen %.1f %.1f\n", at(c).x, at(c).y);
    for (const Lamp &l : s_lamp)
        if (at(l.at).z > 0 && sees(l.at + unit(s_eye - l.at) * 0.3f, unit(s_eye - l.at), len(s_eye - l.at) - 0.4f))
            std::fprintf(o, "lamp %d %.1f %.1f %.2f %.2f\n", l.kind, at(l.at).x, at(l.at).y, at(l.at).z, l.strong);
    for (const auto &m : s_mark)
        std::fprintf(o, "%s %.1f %.1f %.2f\n", m.first.c_str(), at(m.second).x, at(m.second).y, at(m.second).z);
    std::fclose(o);
}
#endif
