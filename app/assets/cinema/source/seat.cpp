/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_HALL_V1: the cinema of Atlantis from the best seat in it, for PS VR2. It is the
 * place atlantis.cpp has built, and what that picture has no need of, because it is behind whoever looks:
 * the hill in the middle of the rings, where Poseidon had his house and one has one's seat now; the
 * bridge that led to it over the rings of sea (Critias, 115 c); the gate, with the rows going round to it
 * on both sides; the columns over them, and what still stands of a dome of gold; and the city, all about.
 *
 * It writes what can be seen from there in every direction, in parts that lie before one another (the
 * city, the hall, the hill, the seats beside, one's own), each with how far away everything on it is: so
 * each eye, and a head that moves, can be shown its own view of it (ui/hall.cpp).
 *
 *   c++ -O3 -march=native -ffast-math -std=c++17 seat.cpp -o seat -lpthread
 *   ./seat view AZIMUTH HEIGHT WIDE W H SAMPLES OUT PAINTED      a look, as a picture would have it (degrees)
 *   ./seat parts SIZE SAMPLES OUT PAINTED [NAME ..]              the parts (kParts), all or those; SIZE 1: as big as they are used
 *
 * and then develop_seat.py and pack_seat.py make of the parts what the app has (assets/cinema/hall). What is
 * there has SIZE 1 and 36 samples for the front, 40 for the seats and tables beside, 32 for the hill and
 * one's own seat, 28 for what is behind and above, 20 for the city and the water: two hours and a half on
 * two processors.
 */
#define JELLY5_SEAT
#include "atlantis.cpp"
#include <immintrin.h>

/* Where each thing belongs, for what lies before what. */
enum : uint8_t { Far = 1, Mid = 2, Hill = 4, Beside = 8, Table = 16, Own = 32, Any = 255 };
static constexpr float kMidZ = 3.4f, kDeck = 3.75f, kHillZ = 1.05f, kHill = 3.3f, kGateY = 4.2f;
static const V kSit{0, kDeck, 3.42f}, kFrom{0, kDeck + 1.25f, 3.4f};

static V round_at(float a, float r, float y) { return {r * std::sin(a), y, kMidZ - r * std::cos(a)}; }     /* (a: from right behind, as the rows are) */
/* What has been built since then, and its lamps, turned about the middle of it all. */
static void turn_since(size_t tri, size_t lamp, float yaw)
{
    const V mid{0, 0, kMidZ};
    for (size_t i = tri; i < s_tri.size(); i++) {
        Tri &t = s_tri[i];
        t.a = turned(t.a - mid, yaw, 0, 0) + mid;
        for (V *v : {&t.e1, &t.e2, &t.na, &t.nb, &t.nc})
            *v = turned(*v, yaw, 0, 0);
    }
    for (size_t i = lamp; i < s_lamp.size(); i++)
        s_lamp[i].at = turned(s_lamp[i].at - mid, yaw, 0, 0) + mid;
}

/* A seat: half of a scallop, that goes about whoever sits in it. */
static void throne(V at, float yaw, bool own)
{
    const auto put = [&](V q) { return turned(q, yaw, 0, 0) + at; };
    constexpr int ribs = 13;
    const auto edge = [](float a) { return 0.86f * (1 + 0.050f * std::fabs(std::sin(a * ribs))) * (1 - 0.14f * std::pow(std::fabs(std::cos(a)), 3.f)); };
    const auto bowl = [&](float a, float v) {
        const float l = edge(a) * v, up = 0.24f + 1.12f * l * std::sin(a), w = -l * std::cos(a) / 0.60f, flare = 0.07f * std::pow(v, 5.f);
        const float r = 0.60f + flare;
        return V{r * std::sin(w), up, -0.50f + 0.60f - r * std::cos(w) - 0.17f * std::pow(std::max(0.f, up - 0.24f), 1.3f)};
    };
    const auto skin_of = [&](float u, float v, float out) {
        const float a = kPi * (0.02f + 0.96f * u), e = 1e-3f;
        const V p = bowl(a, v), n = unit(cross(bowl(a + e, std::max(0.05f, v)) - bowl(a - e, std::max(0.05f, v)), bowl(a, v + e) - bowl(a, v - e)));
        return p + n * (out + 0.030f * (std::fabs(std::sin(a * ribs)) - 0.5f) * std::pow(v, 0.8f));
    };
    sheet(Shell, 260, 60, [&](float u, float v) { return put(skin_of(u, v, 0.f)); }, nullptr, true);
    sheet(Shell, 200, 40, [&](float u, float v) { return put(skin_of(u, v, 0.034f)); });
    std::vector<V> rim;
    for (int k = 0; k <= 240; k++)
        rim.push_back(put(skin_of((float)k / 240, 1.0f, 0.017f)));
    tube(Gold, rim, [](float) { return 0.024f; }, 8);
    for (int k = 0; k <= ribs; k++) {               /* a pearl on the end of each rib */
        const float u = clamp01((((float)k + 0.5f) / ribs - 0.02f) / 0.96f);
        if (k < ribs)
            blob(Shell, {0.030f, 0.030f, 0.030f}, 1, 14, 10, here(put(skin_of(u, 1.035f, 0.017f))));
    }
    /* the velvet: to sit on, to lean against, and for one's arms */
    blob(Velvet, {0.53f, 0.135f, 0.46f}, 0.62f, 44, 22, [&](V q) { return put(V{q.x, q.y - 0.05f * std::exp(-(q.x * q.x + q.z * q.z) / 0.06f) * (q.y > 0 ? 1.f : 0.f), q.z} + V{0, 0.36f, 0.02f}); });
    std::vector<V> cord;
    for (int k = 0; k <= 80; k++) {
        const float a = 2 * kPi * (float)k / 80, c = std::cos(a), s = std::sin(a);
        cord.push_back(put({0.535f * (c < 0 ? -1.f : 1.f) * std::pow(std::fabs(c), 0.62f), 0.36f, 0.02f + 0.465f * (s < 0 ? -1.f : 1.f) * std::pow(std::fabs(s), 0.62f)}));
    }
    tube(Gold, cord, [](float) { return 0.013f; }, 6);
    sheet(Velvet, 104, 52, [&](float u, float v) {
        const float puff = 0.075f * std::pow(std::max(0.f, std::sin(kPi * u) * std::sin(kPi * v)), 0.45f), button = 0.030f * std::pow(std::fabs(std::cos(3.5f * kPi * u) * std::cos(3 * kPi * v)), 6.f);
        const V p = skin_of(0.5f + 0.34f * (u - 0.5f), 0.26f + 0.60f * v, 0.034f), n = unit(V{-p.x, 0.12f, 0.05f - p.z});     /* (on its inner side) */
        return put(p + n * std::max(0.010f, puff - 0.020f - button));
    });
    for (const float s : {-1.f, 1.f}) {
        std::vector<V> arm;
        for (int k = 0; k <= 16; k++)
            arm.push_back(put(skin_of(s < 0 ? 0.015f + 0.135f * (float)k / 16 : 0.985f - 0.135f * (float)k / 16, 1.0f, 0.017f) + V{0, 0.020f, 0}));
        tube(Velvet, arm, [](float t) { return 0.052f * std::pow(std::max(0.f, std::sin(kPi * (0.04f + 0.92f * t))), 0.35f); }, 12);
    }
    lathe(Marble, {{0.42f, 0}, {0.44f, 0.04f}, {0.30f, 0.09f}, {0.28f, 0.15f}, {0.45f, 0.23f}, {0.47f, 0.27f}}, 40, put, 0.06f, 12);
    lathe(Gold, {{0.44f, 0.030f}, {0.46f, 0.045f}, {0.44f, 0.060f}}, 40, put);
    if (!own)
        s_mark.push_back({at.x < 0 ? "beside0" : "beside1", put({0, 0.52f, 0.05f})});
}

/* What they gave to whoever had put on the best plays: a bowl on three feet, of gold. */
static void tripod(V at, bool pearls, Rng &g)
{
    for (int i = 0; i < 3; i++) {
        const float a = 2 * kPi * (float)i / 3 + 0.5f;
        std::vector<V> p;
        for (int k = 0; k <= 12; k++) {
            const float t = (float)k / 12, l = 0.215f - 0.075f * std::sin(kPi * std::pow(t, 0.8f)) + 0.02f * (1 - t);
            p.push_back(at + V{l * std::cos(a), 0.60f * t, l * std::sin(a)});
        }
        tube(Gold, p, [](float t) { return 0.014f + 0.010f * std::exp(-t * 14) + 0.004f * t; }, 8);
        const V top = p.back() + V{0.012f * std::cos(a), pearls ? 0.095f : 0.066f, 0.012f * std::sin(a)};     /* (it stands on the rim) */
        std::vector<V> ring;
        for (int k = 0; k <= 18; k++) {
            const float w = 2 * kPi * (float)k / 18;
            ring.push_back(top + V{-0.042f * std::cos(w) * std::sin(a), 0.042f * std::sin(w), 0.042f * std::cos(w) * std::cos(a)});
        }
        tube(Gold, ring, [](float) { return 0.007f; }, 6);
    }
    std::vector<V> brace;
    for (int k = 0; k <= 40; k++)
        brace.push_back(at + V{0.150f * std::cos(2 * kPi * (float)k / 40), 0.27f, 0.150f * std::sin(2 * kPi * (float)k / 40)});
    tube(Gold, brace, [](float) { return 0.008f; }, 6);
    if (pearls) {
        lathe(Gold, {{0.02f, 0.545f}, {0.12f, 0.555f}, {0.19f, 0.600f}, {0.222f, 0.655f}, {0.236f, 0.665f}, {0.228f, 0.675f}, {0.205f, 0.655f}, {0.17f, 0.615f}, {0.02f, 0.60f}}, 48, here(at));
        for (int i = 0; i < 150; i++) {
            const float a = 6.28f * g(), l = 0.185f * std::sqrt(g()), r = 0.015f + 0.011f * g();
            blob(i % 9 == 4 ? Gold : Shell, {r, r, r}, 1, 10, 8, here(at + V{l * std::cos(a), 0.640f + 0.085f * (1 - l * l / 0.036f) * g(), l * std::sin(a)}));
        }
    } else {
        lathe(Gold, {{0.02f, 0.585f}, {0.215f, 0.590f}, {0.240f, 0.600f}, {0.246f, 0.622f}, {0.236f, 0.626f}, {0.226f, 0.612f}, {0.02f, 0.610f}}, 48, here(at));
        painted(Key, {{0.222f, 0.6135f}, {0.170f, 0.6135f}}, here(at), 1, 0, 1);
        lathe(Marble, {{0.168f, 0.6130f}, {0.02f, 0.6130f}}, 32, here(at));
        s_mark.push_back({"table", at + V{0, 0.613f, 0}});
    }
}

/* A post of gold with a shell of light on it. */
static void torch(V at, float high, float strong)
{
    lathe(Gold, {{0.085f, 0}, {0.090f, 0.02f}, {0.040f, 0.06f}, {0.026f, 0.12f}, {0.022f, 0.5f * high}, {0.034f, 0.52f * high}, {0.022f, 0.54f * high}, {0.020f, high - 0.10f}, {0.040f, high - 0.05f}, {0.090f, high}, {0.110f, high + 0.045f}, {0.098f, high + 0.050f}, {0.075f, high + 0.012f}, {0.01f, high}}, 20, here(at));
    blob(Fire, {0.070f, 0.075f, 0.070f}, 1, 14, 10, here(at + V{0, high + 0.062f, 0}));
    s_lamp.push_back({at + V{0, high + 0.17f, 0}, strong, 0});
    s_mark.push_back({"torch", at + V{0, high + 0.07f, 0}});
}

static void hill(Rng &g)
{
    const V mid{0, kDeck, kHillZ};
    s_near = Hill;
    /* its top, painted as the floor below it is, in small; a rim of gold, and fire that runs round under it */
    s_brush = Floor;
    s_map = [](float, float, V p) { return V{0.5f + p.x / (2 * kHill - 0.36f), 0.5f - (p.z - kHillZ) / (2 * kHill - 0.36f), 0}; };
    sheet(Mosaic, 260, 60, [&](float u, float v) { const float a = 2 * kPi * u, l = (kHill - 0.16f) * std::sqrt(v); return mid + V{l * std::cos(a), 0, l * std::sin(a)}; });
    s_brush = -1;
    lathe(Gold, {{kHill - 0.17f, -0.01f}, {kHill - 0.165f, 0.022f}, {kHill - 0.12f, 0.030f}, {kHill - 0.05f, 0.030f}, {kHill, 0.012f}, {kHill + 0.02f, -0.03f}, {kHill + 0.01f, -0.075f}, {kHill - 0.03f, -0.10f}}, 220, here(mid));
    {
        std::vector<V> p;
        for (int k = 0; k <= 200; k++)
            p.push_back(mid + V{(kHill + 0.012f) * std::cos(2 * kPi * (float)k / 200), -0.135f, (kHill + 0.012f) * std::sin(2 * kPi * (float)k / 200)});
        fire(p, 0.028f, 0.42f, 8);
    }
    s_near = Mid;
    /* and its sides, with those who live there on them */
    painted(Key, {{kHill - 0.04f, -0.17f}, {kHill - 0.04f, -0.47f}}, here(mid), 9, 1, 0);
    painted(Vase, {{kHill - 0.05f, -3.05f}, {kHill - 0.05f, -0.50f}}, here(mid), 4, 0.325f, 0.885f);
    for (int i = 0; i < 4; i++)
        lathe(Marble, {{kHill + 0.36f * (float)(4 - i), 0.16f * (float)i - kDeck}, {kHill + 0.36f * (float)(4 - i), 0.16f * (float)(i + 1) - kDeck}, {kHill + 0.36f * (float)(3 - i) - 0.06f, 0.16f * (float)(i + 1) - kDeck}}, 160, here(mid));
    s_near = Hill;
    /* the way in, and the velvet on it, up to one's feet */
    const float z0 = kHillZ - kHill + 0.05f, z1 = kMidZ - 18.9f;
    const auto way = [&](float z) { return mix(kDeck, kGateY, smooth(0.05f, 1, (z0 - z) / (z0 - z1))); };
    sheet(Marble, 16, 240, [&](float u, float v) { const float z = mix(z0, z1, v), x = 1.32f * (2 * u - 1); return V{x, way(z) - 0.004f * fbm({x * 2, z * 2, 1}, 2), z}; });
    sheet(Velvet, 26, 320, [&](float u, float v) {
        const float z = mix(kMidZ - 0.42f, z1 - 1.0f, v), x = 0.74f * (2 * u - 1), y = z > z0 ? kDeck : way(std::max(z, z1));
        return V{x, y + 0.020f + 0.006f * fbm({x * 4, z * 1.5f, 2}, 3), z};
    });
    s_brush = GoldKey;
    s_map = [](float u, float v, V) { return V{v * 7.5f, u, 0}; };
    for (const float e : {-1.f, 1.f})
        sheet(Marble, 4, 320, [&](float u, float v) { const float z = mix(kMidZ - 0.42f, z1 - 1.0f, v); return V{e * (0.735f - 0.115f * u), (z > z0 ? kDeck : way(std::max(z, z1))) + 0.029f, z}; }, nullptr, e > 0);
    s_brush = -1;
    for (const float s : {-1.f, 1.f}) {
        std::vector<V> p, q;
        for (int k = 0; k <= 160; k++) {
            const float z = mix(z0 - 0.02f, z1, (float)k / 160);
            p.push_back({s * 1.33f, way(z) - 0.010f, z}), q.push_back({s * 1.345f, way(z) - 0.115f, z});
        }
        tube(Gold, p, [](float) { return 0.050f; }, 8);
        fire(q, 0.022f, 0.30f, 8);
        sheet(Silver, 160, 3, [&](float u, float v) { const float z = mix(z0, z1, u); return V{s * 1.32f, way(z) - 0.62f * v, z}; }, nullptr, s < 0);
        for (int k = 0; k < 7; k++) {
            const float z = mix(z0 - 0.55f, z1 + 0.8f, (float)k / 6);
            torch({s * 1.20f, way(z), z}, 0.92f, 1.9f);
            if (k == 6)
                break;
            const float zn = mix(z0 - 0.55f, z1 + 0.8f, (float)(k + 1) / 6);
            std::vector<V> chain;               /* a string of pearls, from one to the next */
            for (int i = 0; i <= 30; i++) {
                const float t = (float)i / 30, zz = mix(z, zn, t);
                chain.push_back({s * 1.20f, way(zz) + 0.70f - 0.26f * std::sin(kPi * t), zz});
                if (i % 2 == 1)
                    blob(Shell, {0.024f, 0.024f, 0.024f}, 1, 8, 6, here(chain.back()));
            }
            tube(Gold, chain, [](float) { return 0.007f; }, 5);
        }
        s_near = Mid;
        for (int k = 0; k < 5; k++) {           /* what it stands on: arches */
            const float z = mix(z0 - 1.4f, z1 + 1.8f, (float)k / 4), foot = floor_at(s * 1.0f, z);
            box(Marble, {0.30f, (way(z) - 0.5f - foot) / 2, 0.34f}, here({s * 0.95f, (way(z) - 0.5f + foot) / 2, z}));
        }
        s_near = Hill;
    }
    /* two great vases where it reaches the hill, with what grows in them */
    for (const float s : {-1.f, 1.f}) {
        const V b{s * 2.02f, kDeck, kHillZ - 2.30f};
        vase(b, 0.92f, s > 0 ? 0.4f : 2.1f, 0);
        lights(b + V{0, 0.86f, 0}, 0.52f, s > 0 ? 5 : 3, 16, g), lights(b + V{0, 0.86f, 0}, 0.40f, s > 0 ? 2 : 4, 10, g);
    }
    for (int i = 0; i < 26; i++) {              /* and on the rim of it */
        const float a = 2 * kPi * ((float)i + 0.7f * g()) / 26;
        if (std::sin(a) < -0.86f || (std::sin(a) > 0.90f && std::fabs(std::cos(a)) < 0.30f))
            continue;                           /* (not on the way, and not before one's feet) */
        const V at = mid + V{(kHill - 0.02f) * std::cos(a), 0.02f, (kHill - 0.02f) * std::sin(a)};
        if (g() < 0.62f)
            lights(at, 0.20f + 0.14f * g(), 2 + (int)(3.99f * g()), 6 + (int)(4 * g()), g);
        else
            coral((Mat)(CoralA + (int)(3.99f * g())), at, unit({0.5f * std::cos(a), 1, 0.5f * std::sin(a)}), 0.085f + 0.04f * g(), 0.017f, 4, g);
    }
    for (const float s : {-1.f, 1.f}) {         /* for the little ones: before the seats */
        const V b{s * 0.92f, kDeck, kMidZ + 0.36f};
        blob(Velvet, {0.235f, 0.075f, 0.235f}, 0.7f, 26, 14, here(b + V{0, 0.135f, 0}));
        lathe(Gold, {{0.20f, 0}, {0.21f, 0.02f}, {0.15f, 0.045f}, {0.20f, 0.075f}, {0.225f, 0.085f}}, 28, here(b), 0.05f, 14);
        std::vector<V> c;
        for (int k = 0; k <= 32; k++)
            c.push_back(b + V{0.236f * std::cos(2 * kPi * (float)k / 32), 0.135f, 0.236f * std::sin(2 * kPi * (float)k / 32)});
        tube(Gold, c, [](float) { return 0.009f; }, 6);
        s_mark.push_back({s < 0 ? "stool0" : "stool1", b + V{0, 0.21f, 0}});
    }
    for (const float s : {-1.f, 1.f}) {
        s_near = Beside;
        throne({s * 1.95f, kDeck, kMidZ - 0.12f}, -0.16f * s, false);
        s_near = Table;
        tripod({s * 1.00f, kDeck, kMidZ - 0.30f}, s < 0, g);
    }
    s_near = Own;
    throne(kSit, 0, true);
    s_near = Mid;
}

/* A statue: one of the medusas, of gold, with fire in her. */
static void golden(V at, float size, float yaw)
{
    lathe(Silver, {{0.62f, 0}, {0.62f, 0.10f}, {0.50f, 0.16f}, {0.46f, 0.24f}, {0.46f, 0.98f}, {0.52f, 1.05f}, {0.60f, 1.12f}, {0.60f, 1.20f}, {0.02f, 1.20f}}, 36, here(at), 0.03f, 16);
    painted(Leaves, {{0.475f, 0.32f}, {0.475f, 0.90f}}, here(at), 0.75f, 0, 1);
    const V c = at + V{0, 1.20f + 1.02f * size, 0};
    const auto put = [&](V q) { return turned(q * size, yaw, 0.10f, 0.06f) + c; };
    lathe(Gold, {{0.50f, 0.02f}, {0.60f, -0.02f}, {0.63f, 0.03f}, {0.60f, 0.12f}, {0.56f, 0.26f}, {0.46f, 0.42f}, {0.31f, 0.54f}, {0.14f, 0.60f}, {0.01f, 0.615f}}, 66, put, 0.07f, 16);
    std::vector<V> r;
    for (int k = 0; k <= 40; k++)
        r.push_back(put({0.62f * std::cos(2 * kPi * (float)k / 40), 0.0f, 0.62f * std::sin(2 * kPi * (float)k / 40)}));
    tube(Fire, r, [&](float) { return 0.022f * size; }, 6);
    for (int i = 0; i < 13; i++) {
        const float a = 2 * kPi * (float)i / 13, l = 0.86f + 0.16f * std::sin((float)i * 2.3f);
        std::vector<V> p;
        for (int k = 0; k <= 16; k++) {
            const float t = (float)k / 16, o = 0.50f * (1 - 0.35f * t) + 0.055f * std::sin(6.0f * t + (float)i);
            p.push_back(put({o * std::cos(a + 0.35f * t), -0.02f - l * t, o * std::sin(a + 0.35f * t)}));
        }
        tube(i % 3 == 1 ? Fire : Gold, p, [&](float t) { return size * (i % 3 == 1 ? 0.013f : 0.034f * (1.1f - 0.75f * t)); }, 7);
    }
    s_lamp.push_back({c + V{0, -0.25f * size, 0}, 0.9f, 0});
}
/* A lamp on a long chain: a ring of small flames, a shell with a greater one, and pearls. */
static void hanging(V from, float y)
{
    const V c{from.x, y, from.z};
    std::vector<V> chain;
    for (int k = 0; k <= 60; k++)
        chain.push_back(mix(from, c + V{0, 1.1f, 0}, (float)k / 60));
    tube(Gold, chain, [](float t) { return 0.020f + 0.012f * std::fabs(std::sin(90 * t)); }, 6);
    std::vector<V> ring;
    for (int k = 0; k <= 48; k++)
        ring.push_back(c + V{0.62f * std::cos(2 * kPi * (float)k / 48), 0, 0.62f * std::sin(2 * kPi * (float)k / 48)});
    tube(Gold, ring, [](float) { return 0.055f; }, 8);
    for (int i = 0; i < 6; i++) {
        const float a = 2 * kPi * (float)i / 6;
        const V p = c + V{0.62f * std::cos(a), 0, 0.62f * std::sin(a)};
        tube(Gold, {p, mix(p, c + V{0, 1.1f, 0}, 0.5f) + V{0, -0.06f, 0}, c + V{0, 1.1f, 0}}, [](float) { return 0.014f; }, 5);
        lathe(Gold, {{0.02f, 0.02f}, {0.085f, 0.04f}, {0.11f, 0.11f}, {0.09f, 0.09f}, {0.02f, 0.07f}}, 14, here(p));
        blob(Fire, {0.055f, 0.085f, 0.055f}, 1, 10, 8, here(p + V{0, 0.15f, 0}));
        for (int k = 1; k < 5; k++)
            blob(Shell, {0.035f, 0.035f, 0.035f}, 1, 8, 6, here(p + V{0, -0.055f - 0.085f * (float)k, 0}));
    }
    lathe(Shell, {{0.03f, -0.42f}, {0.17f, -0.36f}, {0.32f, -0.20f}, {0.40f, 0.02f}, {0.38f, 0.0f}, {0.30f, -0.18f}, {0.03f, -0.34f}}, 40, here(c), 0.10f, 12);
    blob(Fire, {0.17f, 0.20f, 0.17f}, 1, 14, 10, here(c + V{0, 0.02f, 0}));
    lathe(Gold, {{0.02f, -0.62f}, {0.07f, -0.56f}, {0.03f, -0.48f}, {0.06f, -0.42f}}, 14, here(c));
    s_lamp.push_back({c + V{0, -0.75f, 0}, 7.5f, 0}), s_lamp.push_back({c + V{0, 0.55f, 0}, 6.5f, 1});
    s_mark.push_back({"lantern", c + V{0, 0.02f, 0}});
}

/* On top of the rows, all the way round behind: columns, and what still lies on them. */
static constexpr float kStoa = 20.6f, kStoaHigh = 8.4f;
static bool stands(float a) { return !(a > 0.98f && a < 1.36f) && !(a > -1.62f && a < -1.46f); }      /* (there it fell) */
static void band(int brush, Mat m, float r, float y0, float y1, float a0, float a1, float each, bool inward)
{
    s_brush = brush;
    const float times = std::round(std::fabs(a1 - a0) * r / each * 9) / 9;
    s_map = [=](float u, float v, V) { return V{u * times, 1 - v, 0}; };
    sheet(m, 260, 3, [&](float u, float v) { return round_at(mix(a0, a1, u), r, mix(y0, y1, v)); }, nullptr, inward);
    s_brush = -1;
}
static void stoa(Rng &g)
{
    s_near = Mid;
    /* the floor they stand on, and a line of light along its edge */
    sheet(Marble, 420, 10, [&](float u, float v) { const float a = mix(-1.98f, 1.98f, u), r = mix(18.75f, 23.5f, v); return round_at(a, r, kGateY - 0.05f * fbm({a * 20, r, 3}, 3)); }, nullptr, true);
    sheet(Marble, 420, 3, [&](float u, float v) { return round_at(mix(-1.98f, 1.98f, u), 18.75f, mix(kGateY - 0.9f, kGateY, v)); }, nullptr, true);
    for (int k = 0; k < 22; k++) {
        const float a = -1.96f + 0.18f * (float)k;
        if (std::fabs(a + 0.09f) < 0.14f || hash1((uint32_t)k * 77 + 5) < 0.12f)
            continue;
        std::vector<V> p;
        for (int i = 0; i <= 10; i++)
            p.push_back(round_at(a + 0.165f * (float)i / 10, 18.70f, kGateY - 0.12f));
        fire(p, 0.026f, 0.55f, 5);
    }
    static constexpr float step = 0.205f;
    for (int i = -9; i <= 9; i++) {
        if (std::abs(i) < 1)
            continue;
        const float a = step * (float)i;
        const V foot = round_at(a, kStoa, kGateY - 0.02f);
        const size_t t0 = s_tri.size(), l0 = s_lamp.size();
        const V flat{0, foot.y, kMidZ - kStoa};
        column(flat, 0.60f, stands(a) ? kStoaHigh : 1.6f + 3.6f * hash1((uint32_t)(i + 40) * 31), stands(a), (uint32_t)(i + 40));
        turn_since(t0, l0, -a);
        if (stands(a) && i % 2) {               /* a lamp to each second one, up at what they carry */
            s_lamp.push_back({round_at(a, kStoa - 2.0f, kGateY + kStoaHigh - 0.6f), 4.6f, 1});
            s_lamp.push_back({round_at(a, kStoa - 1.6f, kGateY + 0.5f), 2.2f, 0});
        }
    }
    for (int i = -9; i < 9; i++) {              /* and statues between them: gold, as he wrote (116 e) */
        const float a = step * ((float)i + 0.5f);
        if (i == -1 || i == 0 || !stands(a - 0.1f) || !stands(a + 0.1f))
            continue;
        golden(round_at(a, 19.75f, kGateY - 0.02f), 1.15f, a);
    }
    /* what they carry: a band of the key, one of leaves, and gold over it */
    const float y = kGateY + kStoaHigh - 0.02f;
    float from = 9;
    for (int k = 0; k <= 380; k++) {
        const float a = -1.90f + 0.01f * (float)k;
        const bool on = k < 380 && stands(a) && std::fabs(a) > 0.145f;
        if (on && from > 8)
            from = a;
        if (on || from > 8)
            continue;
        const float to = a - 0.01f;
        band(GoldKey, Silver, kStoa - 0.72f, y, y + 0.34f, from, to, 2.88f, true);
        band(Leaves, Silver, kStoa - 0.68f, y + 0.34f, y + 1.02f, from, to, 5.44f, true);
        for (const float o : {0.f, 1.f})        /* (its back, and its under side) */
            sheet(Silver, 200, 2, [&](float u, float v) { const float w = mix(from, to, u); return o > 0 ? round_at(w, kStoa + 0.72f, mix(y, y + 1.3f, v)) : round_at(w, mix(kStoa - 0.72f, kStoa + 0.72f, v), y); }, nullptr, o > 0);
        std::vector<V> low, high, light;
        for (int j = 0; j <= 120; j++) {
            const float w = mix(from, to, (float)j / 120);
            low.push_back(round_at(w, kStoa - 0.74f, y + 0.345f)), high.push_back(round_at(w, kStoa - 0.86f, y + 1.13f)), light.push_back(round_at(w, kStoa - 0.80f, y + 1.00f));
        }
        tube(Gold, low, [](float) { return 0.045f; }, 6), tube(Gold, high, [](float) { return 0.150f; }, 8);
        fire(light, 0.024f, 0.40f, 6);
        for (float w = from + 0.02f; w < to; w += 0.041f)       /* leaves of gold on top of it all */
            for (int j = -1; j <= 1; j++)
                blob(Gold, {0.055f, 0.19f - 0.05f * std::fabs((float)j), 0.03f}, 1, 7, 5, [&](V q) { return round_at(w + (0.10f * std::sin(0.5f * (float)j) + q.x) / kStoa, kStoa - 0.80f - q.z, y + 1.28f + 0.13f * std::cos(0.5f * (float)j) + q.y); });
        for (const float w : {from, to})
            sheet(Marble, 8, 8, [&](float u, float v) { return round_at(w + 0.006f * fbm({u * 6, v * 6, w}, 3), mix(kStoa - 0.7f, kStoa + 0.7f, u), mix(y, y + 1.25f, v)); });
        from = 9;
    }
    /* what has come down of it */
    for (int i = 0; i < 26; i++) {
        const float a = i < 17 ? mix(0.95f, 1.40f, g()) : mix(-1.65f, -1.42f, g()), r = mix(15.5f, 21.5f, g()), q0 = 0.10f + 0.34f * g() * g(), x = 6.28f * g(), b = 0.9f * g(), c = 0.9f * g();
        const V at = round_at(a, r, std::min(kGateY, 0.52f * std::floor((r - 9.4f) / 1.18f + 1)) + 0.4f * q0);
        blob(i % 6 == 3 ? Gold : Marble, {q0 * (0.8f + 0.8f * g()), q0 * (0.5f + 0.4f * g()), q0 * (0.8f + 0.5f * g())}, 0.30f, 14, 9, [&](V q) { return turned(q, x, b, c) + at; }, 0.16f, (uint32_t)i + 90);
    }
    /* what hangs down from it, and what grows at its foot */
    for (int i = 0; i < 40; i++) {
        const float a = mix(-1.85f, 1.85f, g());
        if (stands(a) && std::fabs(a) > 0.2f && g() < 0.6f)
            weed(g() < 0.6f ? Weed : WeedB, round_at(a, kStoa - 0.90f, y + 1.1f), 0.7f + 2.2f * g() * g(), false, g);
        const float w = mix(-1.95f, 1.95f, g());
        if (std::fabs(w) < 0.10f)
            continue;
        if (g() < 0.65f)
            lights(round_at(w, 19.2f + 0.5f * g(), kGateY), 0.5f + 0.5f * g(), 2 + (int)(3.99f * g()), 9, g);
        else
            coral((Mat)(CoralA + (int)(3.99f * g())), round_at(w, 19.3f, kGateY), {0, 1, 0}, 0.24f, 0.04f, 4, g);
    }
}

/* The gate one comes in by. */
static void gate(Rng &g)
{
    s_near = Mid;
    const float z = kMidZ - 19.6f, high = 6.4f;
    for (const float s : {-1.f, 1.f}) {
        const V foot{s * 2.35f, kGateY, z};
        box(Silver, {0.62f, 0.20f, 0.62f}, here(foot + V{0, 0.20f, 0}));
        box(Ivory, {0.50f, high / 2, 0.50f}, here(foot + V{0, high / 2 + 0.3f, 0}));
        border(Vase, foot + V{-0.44f * s, 0.9f, 0.53f}, foot + V{0.44f * s, 0.9f, 0.53f}, {0, 0.001f, 0}, 3);
        s_brush = Vase;
        s_map = [=](float u, float v, V) { return V{0.07f + 0.17f * u + (s > 0 ? 0.42f : 0.f), 1 - (0.12f + 0.55f * v), 0}; };
        for (int i = 0; i < 3; i++)
            sheet(Marble, 12, 20, [&](float u, float v) { return foot + V{mix(-0.42f, 0.42f, u), 0.75f + 1.95f * (float)i + 1.75f * v, 0.515f}; });
        s_brush = -1;
        for (const float y : {0.62f, 2.60f, 4.55f, 6.55f})
            box(Gold, {0.55f, 0.045f, 0.55f}, here(foot + V{0, y, 0}));
        torch(foot + V{-s * 0.95f, 0, 1.1f}, 1.7f, 6.5f);
    }
    box(Silver, {3.25f, 0.42f, 0.62f}, here({0, kGateY + high + 0.76f, z}));
    border(GoldKey, {-3.2f, kGateY + high + 0.40f, z + 0.635f}, {3.2f, kGateY + high + 0.40f, z + 0.635f}, {0, 0.70f, 0}, 5.6f);
    box(Gold, {3.42f, 0.07f, 0.76f}, here({0, kGateY + high + 1.24f, z}));
    const V root{0, kGateY + high + 1.36f, z};          /* over it a great shell, with a light in it */
    const auto fan_ = [&](float u, float v, float out) {
        const float a = kPi * (0.03f + 0.94f * u), rib = std::fabs(std::sin(a * 12)), l = 2.75f * v * (1 + 0.05f * rib * v);
        return root + V{-l * std::cos(a), l * std::sin(a) * 0.92f, -0.30f + 0.75f * v * v - 0.10f * rib * std::pow(v, 0.8f) - out};
    };
    sheet(Shell, 260, 40, [&](float u, float v) { return fan_(u, v, 0); });
    sheet(Shell, 160, 20, [&](float u, float v) { return fan_(u, v, 0.07f); }, nullptr, true);
    std::vector<V> rim;
    for (int k = 0; k <= 260; k++)
        rim.push_back(fan_((float)k / 260, 1.0f, 0.03f));
    tube(Gold, rim, [](float) { return 0.075f; }, 8);
    blob(Fire, {0.34f, 0.34f, 0.34f}, 1, 20, 14, here(root + V{0, 0.28f, 0.42f}));
    s_lamp.push_back({root + V{0, 0.7f, 1.1f}, 13, 0}), s_lamp.push_back({root + V{0, 1.4f, 1.7f}, 12, 1});
    s_mark.push_back({"gate", root + V{0, 0.28f, 0.42f}});
    for (const float s : {-1.f, 1.f})
        dolphin(root + V{s * 3.0f, 0.20f, 0.1f}, 0.60f, -s);
    /* and what one sees through it: a street, that goes down to the city */
    for (int i = 0; i < 9; i++)
        for (const float s : {-1.f, 1.f})
            torch({s * (2.3f + 0.12f * (float)i), kGateY - 0.40f * (float)i - 0.3f, z - 3.0f - 3.2f * (float)i}, 1.8f, 2.6f);
    sheet(Marble, 12, 80, [&](float u, float v) { return V{(2.6f + 1.2f * v) * (2 * u - 1), kGateY - 3.7f * v, z - 0.2f - 30 * v}; });
    (void)g;
}

/* What still stands of the dome. */
static void dome(Rng &g)
{
    s_near = Mid;
    const float y0 = kGateY + kStoaHigh + 1.25f, high = 12.6f, ring = 5.6f;
    const auto at = [&](float a, float r) { return round_at(a, r, y0 + high * std::sqrt(std::max(0.f, 1 - r * r / ((kStoa + 0.05f) * (kStoa + 0.05f))))); };
    for (int i = -9; i <= 9; i += 2) {
        const float a = 0.205f * (float)i;
        if (!stands(a))
            continue;
        const float end = i == 9 || i == -9 ? 13.0f : i == 5 ? 9.4f : ring;       /* (some have broken off) */
        std::vector<V> p, l, r;
        for (int k = 0; k <= 60; k++) {
            const float t = (float)k / 60, w = mix(0.0f, 1.0f, t), rad = std::sqrt(mix((kStoa) * (kStoa), end * end, w));
            p.push_back(at(a, rad)), l.push_back(at(a, rad) + V{0, -0.24f, 0}), r.push_back(at(a, rad) + V{0, 0.2f, 0});
        }
        tube(Gold, p, [](float t) { return 0.21f - 0.07f * t; }, 10);
        fire(l, 0.040f, 0.9f, 6);
        for (int k = 4; k < 60; k += 4)         /* leaves, along it */
            for (const float s : {-1.f, 1.f})
                blob(Gold, {0.05f, 0.20f, 0.05f}, 1, 7, 5, [&](V q) { return turned(q + V{0, 0.14f, 0}, 0, 0, 0.9f * s) + r[(size_t)k]; });
    }
    for (const float rad : {19.3f, 17.4f, 14.7f, 11.6f, 8.4f}) {    /* hoops from one to the next, where there are two */
        float from = 9;
        for (int k = 0; k <= 370; k++) {
            const float a = -1.845f + 0.01f * (float)k;
            const bool on = k < 370 && stands(a) && (rad > 13 || std::fabs(a) < 1.45f);
            if (on && from > 8)
                from = a;
            if (on || from > 8)
                continue;
            std::vector<V> p;
            for (int j = 0; j <= 80; j++)
                p.push_back(at(mix(from, a - 0.01f, (float)j / 80), rad));
            tube(Gold, p, [&](float) { return rad > 17 && rad < 18 ? 0.095f : 0.055f; }, 8);
            for (float w = 0.205f * std::ceil((from + 0.02f) / 0.205f); w < a - 0.02f; w += 0.205f / 3) {       /* and stars, all over it */
                const V b = at(w, rad);
                const bool big = std::fabs(w / 0.205f - std::round(w / 0.205f)) < 0.1f;
                if (big)
                    blob(Shell, {0.17f, 0.17f, 0.17f}, 1, 14, 10, here(b + V{0, -0.05f, 0}));
                else
                    blob(hash1((uint32_t)(rad * 100 + w * 1000 + 9000)) < 0.5f ? Glow : GlowP, {0.060f, 0.060f, 0.060f}, 1, 8, 6, here(b + V{0, -0.05f, 0}));
            }
            from = 9;
        }
    }
    for (const int i : {-7, -4, -2, 1, 3, 7}) { /* lamps on chains from the lower hoop */
        const V from = at(0.205f * ((float)i + 0.5f), 17.4f);
        hanging(from, 8.7f + 0.55f * (float)(std::abs(i) / 2 % 3));
    }
    std::vector<V> eye, glow;                   /* and round the eye of it, a ring with pearls hung from it */
    for (int k = 0; k <= 200; k++) {
        const float a = mix(-1.95f, 1.95f, (float)k / 200);
        eye.push_back(at(a, ring)), glow.push_back(at(a, ring - 0.20f) + V{0, -0.10f, 0});
    }
    tube(Gold, eye, [](float) { return 0.26f; }, 12);
    fire(glow, 0.050f, 1.1f, 7);
    for (int i = 0; i < 24; i++) {
        const float a = mix(-1.9f, 1.9f, ((float)i + 0.5f) / 24), l = 0.9f + 1.5f * std::pow(std::fabs(std::sin((float)i * 1.7f)), 2.f);
        const V top = at(a, ring) + V{0, -0.2f, 0};
        tube(Gold, {top, top + V{0, -l / 2, 0}, top + V{0, -l, 0}}, [](float) { return 0.012f; }, 5);
        for (int k = 1; k < (int)(l / 0.14f); k++)
            blob(Shell, {0.050f, 0.050f, 0.050f}, 1, 8, 6, here(top + V{0, -0.14f * (float)k, 0}));
        blob(Glow, {0.11f, 0.15f, 0.11f}, 1, 12, 8, here(top + V{0, -l - 0.10f, 0}));
        if (i % 2)
            s_lamp.push_back({top + V{0, -l - 0.1f, 0}, 1.0f, 2});
        if (g() < 0.5f)
            weed(g() < 0.6f ? Weed : WeedB, top, 1.0f + 2.5f * g(), false, g);
    }
}

/* The sea bed and the city, all about. */
static void about(Rng &g)
{
    s_near = Far;
    sheet(Sand, 720, 300, [&](float u, float v) {
        const float a = 2 * kPi * u, r = 5.5f + 165 * std::pow(v, 2.2f), x = r * std::sin(a), z = kMidZ - r * std::cos(a);
        return V{x, floor_at(x, z), z};
    }, nullptr, true);
    sheet(Sand, 90, 4, [&](float u, float v) { return round_at(2 * kPi * u, mix(165, 900, v), -1.2f); }, nullptr, true);
    /* the wall of the citadel goes round behind too, and shines red */
    const auto at = [&](float t, float y) { const float a = mix(-2.05f, 2.05f, t), r = 55 + 1.2f * std::sin(t * 31); return round_at(a, r, y); };
    for (const float s : {-1.f, 1.f}) {
        const auto w = [&](float t, float y) { return at(0.5f + s * (0.022f + 0.478f * t), y); };
        sheet(City, 260, 6, [&](float u, float v) { return w(u, -2 + 8.6f * v); }, nullptr, s > 0);
        for (const float y : {6.6f, 4.9f}) {
            std::vector<V> p;
            for (int k = 0; k <= 160; k++)
                p.push_back(w((float)k / 160, y) * 1.f);
            for (V &v : p)                      /* (a little this side of it) */
                v = mix(v, V{0, v.y, kMidZ}, 0.007f);
            tube(Fire, p, [&](float) { return y > 6 ? 0.13f : 0.06f; }, 5);
            for (int k = 2; k < 160; k += 8)
                if (y > 6)
                    s_lamp.push_back({mix(p[(size_t)k], V{0, p[(size_t)k].y, kMidZ}, 0.02f), 9, 0});
        }
        for (int k = 0; k < 40; k++) {
            const size_t t0 = s_tri.size(), l0 = s_lamp.size();
            const V b = w(((float)k + 0.5f) / 40, 6.6f);
            box(City, {1.1f, 1.0f, 0.9f}, here({0, 7.2f, kMidZ + std::hypot(b.x, b.z - kMidZ)}));
            turn_since(t0, l0, std::atan2(b.x, b.z - kMidZ));
        }
    }
    for (int i = 0; i < 230; i++) {
        const float a = mix(0.80f, 2 * kPi - 0.80f, g()), r = 60 + 100 * std::pow(g(), 1.3f), k = g(), h = (6 + 30 * g() * g()) * (0.75f + r / 170), w = 4 + 6 * g();
        const float x = r * std::sin(a), z = kMidZ + r * std::cos(a), y = floor_at(x, z) - 1;
        if (std::fabs(std::fabs(a) - kPi) < 0.035f)
            continue;                           /* (the street) */
        const size_t t0 = s_tri.size(), l0 = s_lamp.size();
        s_lamp.push_back({{(g() - 0.5f) * w, y + 2.5f, kMidZ + r - 0.95f * w - 1}, 26 + 40 * g(), g() < 0.4f ? 0 : 2});
        house({0, y, kMidZ + r}, i % 2 ? 1.f : -1.f, w, h, k, i + 300, g);
        turn_since(t0, l0, a);
    }
    s_near = Mid;
    for (int i = 0; i < 60; i++) {              /* tall weed outside the columns, with lights in it */
        const float a = mix(-1.9f, 1.9f, g()), r = 25 + 9 * g(), l = 5 + 10 * g();
        const V at_ = round_at(a, r, 0);
        const float y = floor_at(at_.x, at_.z);
        if (std::fabs(a) < 0.12f)
            continue;
        weed(g() < 0.7f ? Weed : WeedB, {at_.x, y, at_.z}, l, true, g);
        for (int k = 2; k < 9; k++)
            if (g() < 0.35f)
                blob(i % 3 ? GlowG : Glow, {0.06f, 0.07f, 0.06f}, 1, 8, 6, here({at_.x + 0.5f * (g() - 0.5f), y + l * 0.1f * (float)k, at_.z}));
    }
}

static void all_of_it()
{
    Rng g{77031};
    /* what atlantis.cpp has built: by where it is */
    for (Tri &t : s_tri) {
        const V m = t.a + (t.e1 + t.e2) * (1 / 3.f);
        t.near = std::hypot(m.x, m.z - kMidZ) > 34 ? Far : Mid;
    }
    s_near = Mid;
    for (int row = 0; row < 8; row++) {         /* the rows, where the first picture was taken from */
        for (int k = 0; k < 11; k++) {
            const float a = -0.594f + 0.108f * (float)k + 0.004f;
            const uint32_t n = (uint32_t)(row * 50 + k + 2000);
            if (hash1(n * 7) < 0.03f || (row > 5 && std::fabs(a + 0.05f) < 0.12f))
                continue;
            bench(row, 1, a, n, g);
        }
        for (int k = 0; k < 7; k++)
            if (row % 2 == 0 && hash1((uint32_t)(row * 31 + k * 3 + 900)) > 0.22f)
                row_light(row, 1, -0.61f + 0.175f * (float)k);
    }
    hill(g);
    stoa(g);
    gate(g);
    dome(g);
    about(g);
}

/* --- what is seen from it ----------------------------------------------------------------------------- */

static V toward(float az, float el) { const float a = az * kPi / 180, e = el * kPi / 180; return {std::sin(a) * std::cos(e), std::sin(e), std::cos(a) * std::cos(e)}; }

static void look(Film &f, std::vector<float> &cover, int x, int y, int samples, uint8_t what, const std::function<V(float, float)> &dir)
{
    Rng g{mangle((uint32_t)(y * f.w + x) * 2654435761u + 77 + what) | 1};
    const int k = y * f.w + x;
    int n = 0;
    for (int s = 0; s < samples; s++) {
        const V d = dir((float)x + g(), (float)y + g());
        Hit h;
        const bool met = cast_if(kFrom, d, h, false, [&](const Tri &t, float) { return (t.near & what) != 0; });
        if (!met && !(what & Far))
            continue;
        follow(f, k, kFrom, d, h, met, g);
        n++;
    }
    f.mean(k, n);
    cover[(size_t)k] = (float)n / (float)samples;
}

/* The parts: which things, and on what a place on the picture is a direction: 0 east by north, as a map
 * of the world has it (degrees from a0 on, and down from e1); 1 round what is right above, 2 round what is
 * right below, as a map of a pole: out to so many degrees (e1). */
struct Part { const char *name; uint8_t what; int kind; float a0, a1, e0, e1, each; };       /* each: so many places on it to a degree */
static const Part kParts[] = {
    {"far", Far, 0, -180, 180, -44, 58, 10},
    {"sky", Far, 1, 0, 0, 0, 36, 8},
    {"back", Mid, 0, 80, 280, -54, 54, 11.5f},
    {"top", Mid, 1, 0, 0, 0, 38, 11},
    {"front", Mid, 0, -82, 82, -54, 54, 18},
    {"hill", Hill, 0, -180, 180, -68, 5, 12},
    {"left", Beside, 0, -130, -58, -54, 6, 15},
    {"right", Beside, 0, 58, 130, -54, 6, 15},
    {"table0", Table, 0, -128, -84, -58, -20, 15},
    {"table1", Table, 0, 84, 128, -58, -20, 15},
    {"own", Own, 2, 0, 0, 0, 97, 9.5f},
};

/* All that was measured, in halves of a float: h, w, then for each place its colour, which way it looks,
 * how far it is, how much of the screen is seen on it and how much of the place it fills, and the light on
 * it and in the water before it, layer by layer. */
static void dump(const Film &f, const std::string &name)
{
    FILE *o = std::fopen(name.c_str(), "wb");
    const int32_t size[2] = {f.h, f.w};
    std::fwrite(size, 4, 2, o);
    std::vector<uint16_t> row;
    const auto out = [&](const std::function<float(size_t)> &at, size_t many) {
        row.resize(many);
        for (size_t i = 0; i < many; i++)
            row[i] = _cvtss_sh(std::min(at(i), 65000.f), 0);
        std::fwrite(row.data(), 2, many, o);
    };
    const size_t n = f.far.size();
    const auto three = [&](const std::vector<V> &v) { out([&](size_t i) { return i % 3 == 0 ? v[i / 3].x : i % 3 == 1 ? v[i / 3].y : v[i / 3].z; }, 3 * n); };
    three(f.color), three(f.facing);
    out([&](size_t i) { return f.far[i]; }, n), out([&](size_t i) { return f.canvas[i]; }, n), out([&](size_t i) { return f.near[i]; }, n);
    for (int i = 0; i < Layers; i++)
        three(f.on[i]), three(f.in[i]);
    std::fclose(o);
}

int main(int argc, char **argv)
{
    const std::string how = argc > 1 ? argv[1] : "";
    if ((how != "view" || argc < 10) && (how != "parts" || argc < 6))
        return 1;
    const bool view = how == "view";
    s_seat = true, s_near = Mid;
    s_eye = kFrom;
    if (!made(argv[view ? 9 : 5]))
        return 1;
    all_of_it();
    sorted();
    Film f;
    std::vector<float> cover;
    const std::string out = argv[view ? 8 : 4];
    const int samples = std::atoi(argv[view ? 7 : 3]);
    const auto all = [&](uint8_t what, const std::function<V(float, float)> &dir) {
        cover.assign(f.far.size(), 0);
        rows_of(f.h, [&](int y) {
            for (int x = 0; x < f.w; x++)
                look(f, cover, x, y, samples, what, dir);
        });
        f.near = cover;
    };
    if (view) {
        const float az = (float)std::atof(argv[2]), el = (float)std::atof(argv[3]), half = std::tan((float)std::atof(argv[4]) * kPi / 360);
        f.size(std::atoi(argv[5]), std::atoi(argv[6]));
        const V ahead = toward(az, el), right = toward(az + 90, 0), up = cross(ahead, right);
        all(Any, [&](float x, float y) { return unit(ahead + right * ((2 * x / (float)f.w - 1) * half) + up * ((1 - 2 * y / (float)f.h) * half * (float)f.h / (float)f.w)); });
        write(f, out);
    }
    for (const Part &p : kParts) {
        if (view || (argc > 6 && std::none_of(argv + 6, argv + argc, [&](const char *n) { return !std::strcmp(n, p.name); })))
            continue;
        const float each = p.each * (float)std::atof(argv[2]);
        std::fprintf(stderr, "%s\n", p.name);
        if (p.kind == 0) {
            f.size((int)std::lround((p.a1 - p.a0) * each), (int)std::lround((p.e1 - p.e0) * each));
            all(p.what, [&](float x, float y) { return toward(p.a0 + x / each, p.e1 - y / each); });
        } else {
            const float half = (float)std::lround(p.e1 * each), up = p.kind == 1 ? 1.f : -1.f;
            f.size(2 * (int)half, 2 * (int)half);
            all(p.what, [&](float x, float y) {     /* (before one is up on it) */
                const float px = (x - half) / each, py = (half - y) / each, from = std::hypot(px, py);
                return toward(std::atan2(px, py) * 180 / kPi, up * (90 - from));
            });
        }
        dump(f, out + "-" + p.name + ".f16");
    }
    /* and where things are, from the eye: metres, x right, y up, z behind (as ui/hall.cpp has it) */
    FILE *o = std::fopen((out + ".txt").c_str(), "w");
    const auto say = [&](const char *name, V p, float strong) { p = p - kFrom; std::fprintf(o, "%s %.3f %.3f %.3f %.2f\n", name, p.x, p.y, -p.z, strong); };
    for (const V c : {V{-kScreenX, kScreen1, kScreenZ}, V{kScreenX, kScreen1, kScreenZ}, V{kScreenX, kScreen0, kScreenZ}, V{-kScreenX, kScreen0, kScreenZ}})
        say("corner", c, 0);
    for (const Part &p : kParts)
        std::fprintf(o, "part %s %d %g %g %g %g %g\n", p.name, p.kind, p.a0, p.a1, p.e0, p.e1, p.each);
    for (const Lamp &l : s_lamp)
        if (sees(l.at + unit(s_eye - l.at) * 0.3f, unit(s_eye - l.at), len(s_eye - l.at) - 0.9f))
            say(("lamp" + std::to_string(l.kind)).c_str(), l.at, l.strong);
    for (const auto &m : s_mark)
        say(m.first.c_str(), m.second, 0);
    std::fclose(o);
}
