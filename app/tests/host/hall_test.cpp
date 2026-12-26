/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_HALL_V1: the cinema of Atlantis as PS VR2 has it (ui/hall.h), and who is there (ui/company.h). A
 * headset stands in for the engine's: whatever is drawn for an eye is looked at, that it can be drawn, that
 * it is not too much, and that it is where it should be for that eye. The file of what is where is damaged
 * in every way; the lights go down and up; it is given back when nobody wants it. And those who live there
 * are watched for half an hour of theirs: they do not go through the floor, the temple or the viewer, and
 * when a film is on they stay out of its way.
 *
 * With an argument a little of it, for the sanitizers.
 */
#include "drawn.h"

#include "../../src/ui/hall.cpp"
#include "../../src/ui/company.cpp"
#include "ui/brood.h"
#include "ui/friends.h"
#include "ui/hall_seen.h"

#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>

using namespace ui;
using hall::Place;

/* --- the files, as they are in the app ------------------------------------------------------------------- */

static std::vector<uint8_t> &file(const std::string &name)
{
    static std::map<std::string, std::vector<uint8_t>> all;
    auto &v = all[name];
    if (v.empty()) {
        std::ifstream f("app/assets/cinema/hall/" + name, std::ios::binary);
        v.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    return v;
}
static bool s_files = true;
extern "C" ui_asset ui_asset_hall(int kind, int which)
{
    static const char *const name[4] = {"hall.bin", "base", "lit", "mask"};
    CHECK(kind >= 0 && kind < 4 && which >= 0);
    const std::string of = kind == 0 ? name[0] : name[kind] + std::to_string(which) + (kind == 3 ? ".png" : ".jpg");
    const std::vector<uint8_t> &v = file(of);
    return {v.empty() || !s_files ? nullptr : v.data(), v.size()};
}
/* As large as it says it is; nothing on it. */
static int blank(const uint8_t *d, size_t n, int max_w, int max_h, ui_image *o)
{
    int w = 0, h = 0;
    if (n > 24 && !std::memcmp(d + 1, "PNG", 3)) {
        w = d[18] << 8 | d[19], h = d[22] << 8 | d[23];
    } else {
        for (size_t i = 2; i + 9 < n && d[i] == 0xff; i += 2 + (size_t)(d[i + 2] << 8 | d[i + 3]))
            if (d[i + 1] >= 0xc0 && d[i + 1] <= 0xc2) {
                h = d[i + 5] << 8 | d[i + 6], w = d[i + 7] << 8 | d[i + 8];
                break;
            }
    }
    CHECK(w > 0 && h > 0 && w <= max_w && h <= max_h);
    *o = ui_image();
    o->w = w, o->h = h, o->px = (uint32_t *)std::calloc((size_t)w * (size_t)h, 4);
    return 0;
}

/* --- the engine's side ------------------------------------------------------------------------------------- */

namespace gfx {
bool texture_sharp(const Texture *, uint32_t t[8]) { std::fill(t, t + 8, 7u); return true; }
}
static size_t s_held;
namespace art {
void hold(size_t bytes) { s_held = bytes; }
double now() { return 0.001 * (double)std::clock() / (CLOCKS_PER_SEC / 1000); }
}
static evo_agc_vr_hall_t s_hall;
static bool s_there;
static float s_light[4][3];
static std::vector<evo_agc_vr_dot_t> s_v;
static std::vector<uint16_t> s_i;
struct Drawn {
    long dots = 0, corners = 0, draws = 0;
    size_t bytes = 0;
    double filled = 0;
} s_eye;
extern "C" {
void evo_agc_vr_set_hall(const evo_agc_vr_hall_t *h) { s_there = h != nullptr, s_hall = h ? *h : evo_agc_vr_hall_t{}; }
void evo_agc_vr_film_light(float side[4][3]) { std::memcpy(side, s_light, sizeof s_light); }
static float s_cut;
float evo_agc_vr_film_cut(void) { return s_cut; }
int evo_agc_vr_hall_room(uint32_t dots, uint32_t corners, evo_agc_vr_dot_t **v, uint16_t **i)
{
    CHECK(dots > 0 && dots <= 65535 && corners >= 3);
    s_v.assign(dots, evo_agc_vr_dot_t{NAN, NAN, 0, NAN, NAN}), s_i.assign(corners, 65535);
    *v = s_v.data(), *i = s_i.data();
    return 0;
}
void evo_agc_vr_hall_put(uint32_t dots, uint32_t corners, const uint32_t t[8], int)
{
    CHECK(dots <= s_v.size() && corners <= s_i.size() && corners % 3 == 0 && t[0] == 7);
    for (uint32_t k = 0; k < corners; k++) {
        CHECK(s_i[k] < dots);
        if (s_i[k] >= dots)
            return;
        const evo_agc_vr_dot_t &d = s_v[s_i[k]];
        CHECK(std::isfinite(d.x) && std::isfinite(d.y) && std::fabs(d.x) < 40 && std::fabs(d.y) < 40 && d.u >= 0 && d.u <= 1 && d.v >= 0 && d.v <= 1);
    }
    s_eye.dots += dots, s_eye.corners += corners, s_eye.draws++;
    s_eye.bytes += dots * sizeof(evo_agc_vr_dot_t) + corners * 2 + 64;
}
}

static evo_agc_vr_eye_t eye_at(float yaw, float pitch, Place at, int which, float half = 55)
{
    evo_agc_vr_eye_t e{};
    const float y = yaw * 0.01745329f, p = pitch * 0.01745329f, sy = std::sin(y), cy = std::cos(y), sp = std::sin(p), cp = std::cos(p);
    const float right[3] = {cy, 0, sy}, up[3] = {-sy * sp, cp, cy * sp}, back[3] = {-sy * cp, -sp, cy * cp};
    for (int c = 0; c < 3; c++)
        e.row[0][c] = right[c], e.row[1][c] = up[c], e.row[2][c] = back[c];
    const float by = which ? 0.032f : -0.032f;
    e.which = which, e.at[0] = at.x + right[0] * by, e.at[1] = at.y + right[1] * by, e.at[2] = at.z + right[2] * by;
    for (float &t : e.tan)
        t = std::tan(half * 0.01745329f);
    e.each = 32;
    return e;
}
static Drawn look(float yaw, float pitch, Place at, int which)
{
    s_eye = Drawn();
    const evo_agc_vr_eye_t e = eye_at(yaw, pitch, at, which);
    for (const int when : {EVO_AGC_VR_FAR, EVO_AGC_VR_NEAR, EVO_AGC_VR_OVER})
        s_hall.draw(&e, when);
    return s_eye;
}

/* --- the file ------------------------------------------------------------------------------------------------ */

static void sites(bool little)
{
    const std::vector<uint8_t> good = file("hall.bin");
    CHECK(good.size() > 10000);
    if (good.size() < 100)
        return;
    {
        hall::Sites s;
        CHECK(s.read(good.data(), good.size()));
        CHECK(s.tiles.size() > 200 && s.parts.size() == 11 && s.pages > 0 && s.x.size() == s.net.size() && s.x.size() == s.deep.size());
        /* what the app has a use for is there, and is where it was built */
        for (const hall::Mark k : {hall::BesideL, hall::BesideR, hall::StoolL, hall::StoolR, hall::Table, hall::Gate, hall::Head})
            CHECK(s.mark[k].size() == 1);
        CHECK(s.mark[hall::BesideL][0].x < -1.5f && s.mark[hall::BesideR][0].x > 1.5f && s.mark[hall::Gate][0].z > 15 && s.mark[hall::Lantern].size() >= 4);
        for (size_t i = 0; i < s.x.size(); i++)
            CHECK(std::isfinite(s.x[i] + s.y[i] + s.z[i]) && s.side[i] < 64 && s.net[i] < 4096);
        for (const hall::Tile &t : s.tiles)
            for (int k = 0; k < (t.n + 1) * (t.n + 1); k++)
                CHECK(std::hypot(std::hypot(s.x[t.dot + (size_t)k] - t.mid.x, s.y[t.dot + (size_t)k] - t.mid.y), s.z[t.dot + (size_t)k] - t.mid.z) <= t.r + 1e-2f);
    }
    /* cut off anywhere */
    for (size_t n = 0; n < good.size(); n += 1 + good.size() / (little ? 60 : 900)) {
        hall::Sites s;
        CHECK(!s.read(good.data(), n));
    }
    /* and with something else in it: it is read or it is not, but nothing happens */
    uint32_t r = 77;
    const auto dice = [&] { r ^= r << 13, r ^= r >> 17, r ^= r << 5; return r; };
    for (int i = 0; i < (little ? 40 : 400); i++) {
        std::vector<uint8_t> bad = good;
        for (int k = 0; k < 1 + i % 5; k++)
            bad[dice() % (i % 2 ? 700 : bad.size())] = (uint8_t)dice();
        hall::Sites s;
        if (s.read(bad.data(), bad.size()))
            for (const hall::Tile &t : s.tiles)
                CHECK(t.dot + (size_t)((t.n + 1) * (t.n + 1)) <= s.x.size() && t.base < s.pages * 1024);
    }
}

/* --- the place ------------------------------------------------------------------------------------------------- */

static double s_now = 5000;
static void run(double seconds, bool wanted, bool film, bool page = false, float asleep = 0)
{
    for (const double end = s_now + seconds; s_now < end; s_now += 1 / 60.0) {
        hall::Now n;
        n.now = s_now, n.dt = 1 / 60.f, n.wanted = wanted, n.film = film, n.page = page, n.asleep = asleep;
        hall::tick(n);
    }
}
static bool comes()
{
    for (int i = 0; i < 4000 && !hall::on(); i++) {
        run(0.02, true, false);
        usleep(1000);
    }
    return hall::on();
}

static void place(bool little)
{
    CHECK(!hall::on() && hall::marks(hall::Torch) == 0);
    CHECK(comes() && s_there && s_held > 0);
    const char *told = hall::news();
    CHECK(told && std::strstr(told, "hall: there") && !hall::news());
    if (!hall::on())
        return;
    CHECK(hall::marks(hall::Torch) > 5 && std::fabs(s_hall.far - 12.2f) < 0.01f && std::fabs(std::tan(s_hall.half) * s_hall.far - 7.35f) < 0.01f);
    /* one comes in in the dark, and it is lit */
    run(0.05, true, false);
    CHECK(hall::st().reveal[80] == 0);
    run(8, true, false);
    CHECK(hall::st().reveal[80] == 255 && hall::house() > 0.98f);
    /* every way he may look, from wherever his head can be */
    long most = 0;
    size_t bytes = 0;
    for (float yaw = -180; yaw < 180; yaw += little ? 90.f : 24.f)
        for (const float pitch : {-80.f, -30.f, 5.f, 45.f, 85.f})
            for (const Place at : {Place{0, 0, 0}, Place{0.35f, -0.2f, -0.3f}, Place{-0.4f, 0.3f, 0.3f}}) {
                size_t both = 0;
                for (const int which : {0, 1}) {
                    const Drawn d = look(yaw, pitch, at, which);
                    CHECK(d.draws > 4 && d.draws < 160 && d.corners > 3000);
                    most = std::max(most, d.dots), both += d.bytes;
                }
                bytes = std::max(bytes, both);
            }
    std::printf("an eye sees at most %ld corners, a frame has at most %.1f MB of them\n", most, (double)bytes / 1048576);
    CHECK(most < 220000 && bytes < (16u << 20));
    /* a corner that is there is seen where it is, and by each eye from where that is */
    const hall::Sites &s = hall::st().job->sites;
    const evo_agc_vr_eye_t l = eye_at(20, -10, {0.1f, 0, 0}, 0), r = eye_at(20, -10, {0.1f, 0, 0}, 1);
    const hall::Sees el(l), er(r);
    for (size_t i = 0; i < s.x.size(); i += 97) {
        const Place p{s.x[i], s.y[i], s.z[i]}, a = el.own(p), b = er.own(p);
        if (a.z < 0.4f)
            continue;
        CHECK(std::fabs(a.z - b.z) < 1e-3f);
        CHECK(std::fabs((el.x(a) - er.x(b)) - 0.064f / a.z * el.ax) < 2e-3f && std::fabs(el.y(a) - er.y(b)) < 1e-3f);
    }
    /* a film: the house goes dark, and its colours are on everything, each side its own */
    const float bright = (float)hall::st().net[100];
    for (int k = 0; k < 4; k++)
        s_light[k][0] = k == 2 ? 0.9f : 0.1f, s_light[k][1] = 0.1f, s_light[k][2] = k == 3 ? 0.9f : 0.1f;
    run(8, true, true);
    CHECK(hall::house() < 0.02f && (float)hall::st().net[100] < 0.45f * bright);
    const uint32_t left = hall::st().light[3 * 8], right = hall::st().light[3 * 8 + 7];
    CHECK((left & 255u) > 2 * (left >> 16 & 255u) && (right >> 16 & 255u) > 2 * (right & 255u) && !(left >> 24) && !(right >> 24));
    CHECK((hall::thrown(0) >> 16 & 255u) > (hall::thrown(1) >> 16 & 255u));
    /* one that is wider than the screen: velvet over and under it, and not for the menus */
    s_cut = 0.26f;
    run(8, true, true);
    const float cut = hall::st().cut.value;
    const long with = look(0, 5, {0, 0, 0}, 0).dots;
    hall::st().cut.snap(0);
    CHECK(cut > 0.25f && with == look(0, 5, {0, 0, 0}, 0).dots + 2 * 5 * 151);
    hall::st().cut.snap(cut);
    look(170, 5, {0, 0, 0}, 0);
    {   /* it stands still: a little light; and dark again */
        for (const bool rests : {true, false}) {
            for (int i = 0; i < 480; i++, s_now += 1 / 60.0) {
                hall::Now n;
                n.now = s_now, n.dt = 1 / 60.f, n.wanted = n.film = true, n.rests = rests;
                hall::tick(n);
            }
            CHECK(rests ? hall::house() > 0.35f && hall::house() < 0.55f : hall::house() < 0.02f);
        }
    }
    run(8, true, false);
    CHECK(hall::st().cut.value < 0.01f && hall::house() > 0.95f);
    s_cut = 0;
    /* the headset comes off: at once it is not shown; and after a while it is given back, all of it */
    run(0.05, false, false);
    CHECK(!hall::on() && !s_there && gfx::s_textures > 0);
    CHECK(comes());
    run(60, false, false);
    CHECK(!hall::on() && gfx::s_textures == 0 && s_held == 0 && hall::marks(hall::Torch) == 0);
    /* a build without its files: the dim room, and nothing is asked of it all the time */
    s_files = false;
    run(1, true, false);
    usleep(50000);
    run(3, true, false);
    CHECK(!hall::on() && !hall::st().job && std::strstr(hall::news(), "cannot be had"));
    s_files = true;
}

/* --- who is there ------------------------------------------------------------------------------------------------- */

static Place where(const Brood::One &o)
{
    const float d = Medusa::metres(o.z), az = o.at.x / Medusa::kDegree * 0.01745329f, el = -o.at.y / Medusa::kDegree * 0.01745329f;
    return {d * std::sin(az) * std::cos(el), d * std::sin(el), -d * std::cos(az) * std::cos(el)};
}

static void company_(bool little)
{
    friends::begin("", 1766620800, 5);
    CHECK(comes());
    if (!hall::on())
        return;
    run(20, true, false);
    CHECK(company::brood() && company::brood()->all().size() >= (size_t)friends::kFirst && company::others()->all().size() >= 10);
    std::set<int> did;
    long beside = 0, all = 0, sunk = 0, through = 0, before = 0, film_frames = 0;
    float nearest = 100, farthest = 0, first_far = 0, first_near = 100;
    const double minutes = little ? 1 : 30;
    for (int m = 0; m < (int)(minutes * 60 * 10); m++) {
        const bool film = m > (int)(minutes * 60 * 5);
        if (m == 700)
            company::feed();
        run(0.1, true, film);
        for (const Brood *b : {company::brood(), company::others()})
            for (const Brood::One &o : b->all()) {
                const Place p = where(o);
                const float d = Medusa::metres(o.z);
                CHECK(std::isfinite(p.x + p.y + p.z) && std::isfinite(o.s()) && o.s() > 0);
                did.insert(o.act), all++;
                if (o.leaves || o.act == Brood::One::Pass)
                    continue;
                nearest = std::min(nearest, d), farthest = std::max(farthest, d);
                beside += (o.act == Brood::One::Sit || o.act == Brood::One::Nap) && d < 2.6f && p.y < -0.3f;
                if (o.act != Brood::One::Sit && o.act != Brood::One::Nap)
                    sunk += p.y < company::ground(p.x, p.z) - 0.25f;
                through += -p.z > 11.5f && std::fabs(p.x) < 14 && p.y < 8;
                if (film && m > (int)(minutes * 60 * 5) + 400)
                    before += std::fabs(o.at.x) < 30 * Medusa::kDegree && o.at.y > -23 * Medusa::kDegree && o.at.y < 15 * Medusa::kDegree, film_frames++;
            }
        {   /* the first of them stays beside him, with its console */
            const auto &w = company::st();
            const company::Ways &by = company::home_ways();
            for (const jelly::Vec q : {w.first.at(), w.first.console().at}) {
                const Place p{company::kHome.x + (by.r.x * q.x + by.b.x * q.z) * company::kUnit, company::kHome.y + q.y * company::kUnit, company::kHome.z + (by.r.z * q.x + by.b.z * q.z) * company::kUnit};
                const float d = std::hypot(std::hypot(p.x, p.y), p.z), off = jelly::size(q) * company::kUnit;
                CHECK(std::isfinite(d));
                first_near = std::min(first_near, d), first_far = std::max(first_far, off);
            }
        }
        if (m % 50 == 0) {
            look((float)(m % 360), 0, {0, 0, 0}, 0);
            look((float)(m % 360), 0, {0, 0, 0}, 1);
        }
    }
    std::printf("they came as near as %.2f m and went as far as %.1f; %.2f %% in the ground, %.2f %% in the temple, %.2f %% before the film; beside him %.1f %%\n",
                (double)nearest, (double)farthest, 100.0 * (double)sunk / (double)all, 100.0 * (double)through / (double)all, 100.0 * (double)before / (double)std::max(1L, film_frames), 100.0 * (double)beside / (double)all);
    std::printf("the first of them went %.2f m from its place at most, and came as near as %.2f m\n", (double)first_far, (double)first_near);
    CHECK(nearest > 0.45f && farthest < 22 && first_far < 1 && first_near > 0.55f);
    CHECK(sunk < all / 100 && through < all / 100);
    /* a page is up: they leave the water between him and that; and come when there is something to eat */
    const auto between = [] {
        int n = 0;
        for (const Brood *b : {company::brood(), company::others()})
            for (const Brood::One &o : b->all())
                n += Medusa::metres(o.z) < 3.1f && std::fabs(o.at.x) < 33 * Medusa::kDegree && o.at.y > -15 * Medusa::kDegree && o.at.y < 22 * Medusa::kDegree;
        return n;
    };
    run(little ? 12 : 40, true, false, true);
    int stood = 0;
    for (int i = 0; i < (little ? 100 : 1200); i++)
        run(0.1, true, false, true), stood += between();
    std::printf("between him and a page: %.2f of them\n", stood / (little ? 100.0 : 1200.0));
    CHECK(stood < (little ? 60 : 600));
    if (little)
        return;
    int most = 0;
    company::looked(0, -0.1f, -1);
    company::feed();
    for (int i = 0; i < 300; i++)
        run(0.1, true, false, true), most = std::max(most, between());
    std::printf("and when there is something to eat: up to %d\n", most);
    CHECK(most >= 2);
    CHECK(before < film_frames / 60);
    CHECK(beside > 0 && did.count(Brood::One::Glass) && did.count(Brood::One::Look) && did.count(Brood::One::Sit) && did.count(Brood::One::Follow));
    /* he looks at one of them for a while */
    run(30, true, false);
    int turned_ = 0;
    for (int i = 0; i < 20; i++) {
        const Brood::One &o = company::brood()->all()[(size_t)i % company::brood()->all().size()];
        const uint32_t own = o.own;
        bool flashed = false;
        for (int k = 0; k < 240; k++) {
            for (const Brood::One &q : company::brood()->all())
                if (q.own == own) {
                    const Place p = where(q);
                    company::looked(p.x, p.y, p.z);
                    flashed = flashed || q.flash > 0.9f;
                }
            run(1 / 60.0, true, false);
        }
        turned_ += flashed;
    }
    CHECK(turned_ >= 10);
}

/* A friend is drawn on a picture that stands before an eye: what is on that is seen just where the thing
 * itself is, whatever that is and wherever the eye. */
static void seen_so()
{
    Medusa::s_round = true;
    Medusa m;
    m.kind = Kind::Moon, m.size = 60;
    m.put({300, -120}, 0.6f, 3);
    Medusa::Eye &e = Medusa::s_eye;
    e.on = true;
    for (int i = 0; i < 200; i++) {
        const auto f = [&](int k) { return std::sin((float)(i * 7 + k) * 1.7f); };
        e.to = jelly::unit({0, 0.5f * f(1), 1});
        e.right = {1, 0, 0}, e.up = jelly::cross(e.to, e.right);
        e.from = e.to * 900 + jelly::Vec{40 * f(2), 40 * f(3), 40 * f(4)};
        const int rope = i % std::max(1, m.ropes()), k = i % Medusa::kKnots;
        const gfx::Point q = m.knot(rope, k);
        /* the place on the picture, in space, lies on the way from the eye to the knot: the same from an
         * eye right behind it */
        const jelly::Vec on = e.right * (q.x - m.at.x) + e.up * (m.at.y - q.y), way = jelly::unit(on - e.from);
        const jelly::Vec from = e.from;
        e.from = e.from + way * 200;
        const gfx::Point r = m.knot(rope, k);
        CHECK(std::hypot(r.x - q.x, r.y - q.y) < 0.6f);
        e.from = from;
    }
    e = {};
    Medusa::s_round = false;
}

int main(int argc, char **)
{
    const bool little = argc > 1;
    s_decode = blank;
    sites(little);
    seen_so();
    place(little);
    company_(little);
    CHECK(!Medusa::s_round && !Medusa::s_eye.on);       /* (on the TV they are as they were) */
    run(60, false, false);
    CHECK(!hall::on() && gfx::s_textures == 0 && !company::brood());
    for (const int p : s_pushed)
        CHECK(p == 0);
    std::printf("%s\n", s_failed ? "FAILED" : "hall: ok");
    return s_failed ? 1 : 0;
}
