/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_FRIENDS_V1: friends.h has what this is.
 */
#include "ui/friends.h"
#include "app/i18n.h"

#include "cJSON.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace ui {
namespace friends {
namespace {

struct State {
    bool began = false, changed = false;
    std::vector<Friend> all;
    Page book[Kind::Kinds];
    int64_t next_birth = 0;
    uint32_t seed = 1;
    double wait = 70;                   /* until the next one comes by; the first soon */
    Visit visit;
    int called = -1, news = -1;
    int dull = 0;                       /* so many visits since there was one that was new */
    bool cartridge = false, in = false;
    int tries = 0;                      /* games of his that were worth the name, without it */
} s;

float hash(uint32_t v)
{
    v = (v ^ v >> 15) * 2246822519u;
    v = (v ^ v >> 13) * 3266489917u;
    return (float)((v ^ v >> 16) & 0xffffff) / 16777216.f;
}
float chance()
{
    s.seed ^= s.seed << 13;
    s.seed ^= s.seed >> 17;
    s.seed ^= s.seed << 5;
    return (float)(s.seed >> 8) / 16777216.f;
}
uint32_t new_id()
{
    for (;;) {
        chance();
        if (s.seed && !by(s.seed))
            return s.seed;
    }
}

/* (Names, and so the same in every language.) */
const char *const kNames[] = {"Pixel", "Static", "Ripple", "Echo", "Volt", "Button", "Comet", "Marble", "Pebble", "Nimbus", "Otto", "Wisp", "Tango", "Biscuit", "Plum", "Sonar", "Dial",
                              "Reel", "Velvet", "Noodle", "Moss", "Olive", "Pip", "Blink", "Opal", "Flicker", "Sprocket", "Mango", "Juno", "Bobbin", "Waffle", "Fuse", "Tilda", "Minnow",
                              "Radar", "Pickle", "Luma", "Coral", "Dot", "Zigzag", "Mocha", "Beacon", "Clover", "Fig", "Hopper", "Jolt", "Kelpie", "Lumen", "Domino", "Nova", "Pogo",
                              "Quill", "Rumba", "Sable", "Toffee", "Umbra", "Vesper", "Whistle", "Yoyo", "Ziggy"};

std::string a_name()
{
    const int n = (int)(sizeof kNames / sizeof kNames[0]), from = (int)(chance() * (float)n);
    for (int i = 0; i < n; i++) {
        const char *name = kNames[(from + i) % n];
        if (std::none_of(s.all.begin(), s.all.end(), [&](const Friend &f) { return f.name == name; }))
            return name;
    }
    return kNames[from % n];
}

/* One of those that live here; seldom one of the others. */
int a_kind()
{
    const float c = chance();
    const float d = chance();
    if (c < 0.03f)
        return any_of(Kind::Rare, d);
    if (c < 0.20f)
        return any_of(Kind::Uncommon, d);
    return c < 0.36f ? (int)Kind::Wire : any_of(Kind::Common, d);
}

Friend &add(int kind, int64_t born)
{
    Friend f;
    f.id = new_id();
    f.kind = kind;
    f.name = a_name();
    f.born = born;
    s.all.push_back(f);
    s.changed = true;
    return s.all.back();
}

void the_first(int64_t now)
{
    static const int kinds[kFirst] = {Kind::Wire, Kind::Moon, Kind::Nettle, Kind::Thimble, Kind::Spotted, Kind::Blue, Kind::Upside, Kind::Cannonball, Kind::Wire};
    s.all.clear();
    for (int i = 0; i < kFirst; i++)        /* most are grown; the last two are only just born */
        add(kinds[i], now - (int64_t)(86400 * (i < kFirst - 2 ? 8 + 30 * chance() : 0.4f + 1.5f * chance())));
    s.next_birth = now + (int64_t)(3600 * (20 + 16 * chance()));
}

/* A name as it can be shown: whole letters, and no more than there is room for. */
std::string tidy(const std::string &in)
{
    std::string out;
    int letters = 0;
    for (size_t i = 0; i < in.size() && letters < 14;) {
        const unsigned char c = (unsigned char)in[i];
        const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        const auto follows = [&](size_t k) { return ((unsigned char)in[i + k] & 0xc0) == 0x80; };
        if (!n || i + n > in.size() || (n > 1 && !follows(1)) || (n > 2 && !follows(2)) || (n > 3 && !follows(3))) {
            i++;
            continue;
        }
        if (n > 1 || c >= 0x20)
            if (!(c == ' ' && (out.empty() || out.back() == ' ')))
                out += in.substr(i, n), letters++;
        i += n;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

double number(const cJSON *j, const char *name, double or_)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, name);
    return cJSON_IsNumber(v) && std::isfinite(v->valuedouble) ? v->valuedouble : or_;
}
float part(double v) { return (float)std::max(0.0, std::min(1.0, v)); }
int count(double v) { return (int)std::max(0.0, std::min(1e6, v)); }

} // namespace

/* --- each of them ----------------------------------------------------------------------------------- */

float Friend::trait(int which) const { return hash(id * 5 + (uint32_t)which * 977); }

float Friend::grown(int64_t now) const
{
    const float t = (float)std::max<int64_t>(0, std::min<int64_t>(now - born, 86400 * 30)) / (86400 * 7.f);
    return 0.36f + 0.64f * (1 - std::exp(-3.2f * t)) / (1 - std::exp(-3.2f * 30 / 7.f));
}

float Friend::size(int64_t now) const
{
    const Kind &k = kind_of(kind);
    const float r = trait(5), odd = r < 0.06f ? 0.62f : r > 0.94f ? 1.45f : 1.f;       /* (one is small all its life, another large) */
    return 1.2f * (k.small + (k.large - k.small) * trait(6)) * odd * grown(now);
}

uint32_t Friend::best_friend() const
{
    uint32_t who = 0;
    float most = 0.15f;
    for (const auto &l : likes)
        if (l.second > most && by(l.first))
            most = l.second, who = l.first;
    return who;
}

const std::vector<Friend> &all() { return s.all; }

Friend *by(uint32_t id)
{
    for (Friend &f : s.all)
        if (f.id == id && id)
            return &f;
    return nullptr;
}

void rename(uint32_t id, const std::string &name)
{
    if (Friend *f = by(id)) {
        const std::string t = tidy(name);
        f->name = t.empty() ? a_name() : t;
        s.changed = true;
    }
}

bool let_go(uint32_t id)
{
    if (s.all.size() <= 3)
        return false;
    for (size_t i = 0; i < s.all.size(); i++)
        if (s.all[i].id == id) {
            s.all.erase(s.all.begin() + (long)i);
            for (Friend &f : s.all)
                f.likes.erase(id);
            s.changed = true;
            return true;
        }
    return false;
}

void met(uint32_t a, uint32_t b, float much)
{
    Friend *x = by(a), *y = by(b);
    if (!x || !y || x == y)
        return;
    /* (it need not be the same both ways) */
    float &u = x->likes[b], &v = y->likes[a];
    u = part(u + much * (0.5f + x->social()) * (1 - u));
    v = part(v + much * (0.5f + y->social()) * (1 - v));
}

/* --- what is kept -------------------------------------------------------------------------------------- */

bool began() { return s.began; }
bool changed()
{
    const bool was = s.changed;
    s.changed = false;
    return was;
}

void begin(const std::string &kept, int64_t now, uint32_t seed)
{
    s = State();
    s.began = true;
    s.seed = seed ? seed : 1;
    for (int i = 0; i < 5; i++)
        chance();
    if (cJSON *j = kept.empty() ? nullptr : cJSON_Parse(kept.c_str())) {
        const cJSON *one;
        cJSON_ArrayForEach(one, cJSON_GetObjectItemCaseSensitive(j, "friends"))
        {
            Friend f;
            const cJSON *name = cJSON_GetObjectItemCaseSensitive(one, "name");
            f.id = (uint32_t)std::max(0.0, std::min(4294967295.0, number(one, "id", 0)));
            const cJSON *kind = cJSON_GetObjectItemCaseSensitive(one, "kind");
            f.kind = cJSON_IsString(kind) ? kind_kept_as(kind->valuestring) : -1;
            if (!f.id || by(f.id) || f.kind < 0 || f.kind >= Kind::Kinds || kind_of(f.kind).rarity == Kind::Mythical || (int)s.all.size() >= kMost)
                continue;
            f.name = tidy(cJSON_IsString(name) ? name->valuestring : "");
            if (f.name.empty())
                f.name = a_name();
            f.born = std::min(now, (int64_t)std::max(0.0, std::min(1e11, number(one, "born", (double)now))));
            f.lives = std::max(1, count(number(one, "lives", 1)));
            f.tame = part(number(one, "tame", 0));
            f.games = count(number(one, "games", 0)), f.naps = count(number(one, "naps", 0)), f.meals = count(number(one, "meals", 0));
            f.looks = count(number(one, "looks", 0)), f.wins = count(number(one, "wins", 0)), f.best = count(number(one, "best", 0));
            const cJSON *like;
            cJSON_ArrayForEach(like, cJSON_GetObjectItemCaseSensitive(one, "likes"))
                if (like->string && cJSON_IsNumber(like) && f.likes.size() < 24)
                    f.likes[(uint32_t)std::strtoul(like->string, nullptr, 10)] = part(like->valuedouble);
            s.all.push_back(std::move(f));
        }
        const cJSON *page;
        cJSON_ArrayForEach(page, cJSON_GetObjectItemCaseSensitive(j, "book"))
        {
            const cJSON *of = cJSON_GetObjectItemCaseSensitive(page, "kind");
            const int kind = cJSON_IsString(of) ? kind_kept_as(of->valuestring) : -1;
            if (kind < 0 || kind >= Kind::Kinds)
                continue;
            Page &p = s.book[kind];
            p.times = count(number(page, "times", 0));
            p.first = (int64_t)std::max(0.0, std::min(1e11, number(page, "first", 0))), p.last = (int64_t)std::max(0.0, std::min(1e11, number(page, "last", 0)));
            p.least = (float)std::max(0.0, std::min(20.0, number(page, "least", 0))), p.most = (float)std::max(0.0, std::min(20.0, number(page, "most", 0)));
        }
        s.next_birth = (int64_t)std::max(0.0, std::min(1e11, number(j, "nextBirth", 0)));
        s.cartridge = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "cartridge"));
        s.in = s.cartridge && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "cartridgeIn"));
        s.tries = count(number(j, "tries", 0));
        cJSON_Delete(j);
    }
    if (s.all.size() < 3)
        the_first(now);
    /* (a clock that was wrong when it was written) */
    if (s.next_birth <= 0 || s.next_birth > now + 86400 * 4)
        s.next_birth = now + (int64_t)(3600 * (20 + 24 * chance()));
}

std::string saved()
{
    cJSON *j = cJSON_CreateObject(), *list = cJSON_AddArrayToObject(j, "friends"), *book = cJSON_AddArrayToObject(j, "book");
    for (const Friend &f : s.all) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", f.id);
        cJSON_AddStringToObject(o, "kind", kind_of(f.kind).key);
        cJSON_AddStringToObject(o, "name", f.name.c_str());
        cJSON_AddNumberToObject(o, "born", (double)f.born);
        cJSON_AddNumberToObject(o, "lives", f.lives);
        cJSON_AddNumberToObject(o, "tame", std::round(f.tame * 1000) / 1000);
        cJSON_AddNumberToObject(o, "games", f.games);
        cJSON_AddNumberToObject(o, "naps", f.naps);
        cJSON_AddNumberToObject(o, "meals", f.meals);
        cJSON_AddNumberToObject(o, "looks", f.looks);
        cJSON_AddNumberToObject(o, "wins", f.wins);
        cJSON_AddNumberToObject(o, "best", f.best);
        cJSON *likes = cJSON_AddObjectToObject(o, "likes");
        for (const auto &l : f.likes)
            if (l.second > 0.01f)
                cJSON_AddNumberToObject(likes, std::to_string(l.first).c_str(), std::round(l.second * 1000) / 1000);
        cJSON_AddItemToArray(list, o);
    }
    for (int i = 0; i < Kind::Kinds; i++) {
        const Page &p = s.book[i];
        if (!p.times)
            continue;
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "kind", kind_of(i).key);
        cJSON_AddNumberToObject(o, "times", p.times);
        cJSON_AddNumberToObject(o, "first", (double)p.first);
        cJSON_AddNumberToObject(o, "last", (double)p.last);
        cJSON_AddNumberToObject(o, "least", std::round(p.least * 100) / 100);
        cJSON_AddNumberToObject(o, "most", std::round(p.most * 100) / 100);
        cJSON_AddItemToArray(book, o);
    }
    cJSON_AddNumberToObject(j, "nextBirth", (double)s.next_birth);
    cJSON_AddBoolToObject(j, "cartridge", s.cartridge);
    cJSON_AddBoolToObject(j, "cartridgeIn", s.in);
    cJSON_AddNumberToObject(j, "tries", s.tries);
    char *text = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    const std::string out = text ? text : "";
    std::free(text);
    return out;
}

/* --- who comes by ------------------------------------------------------------------------------------------ */

float chance_of(int kind, int season, bool lured)
{
    /* so much for all of a rarity together, of a hundred */
    static const float plain[6] = {0, 60, 26, 10, 3.6f, 0.4f}, called[6] = {0, 30, 36, 22, 10, 2};
    const float *much = lured ? called : plain;
    const Kind &k = kind_of(kind);
    if (k.rarity == Kind::Common || (k.season && k.season != season))
        return 0;
    float all = 0, own = 0;
    for (int r = Kind::Uncommon; r <= Kind::Mythical; r++) {
        int n = 0;
        for (const Kind *e = &kind_of(0), *end = e + Kind::Kinds; e != end; e++)
            n += e->rarity == r && !e->season;
        all += much[r];
        if (k.rarity == r && !k.season)
            own = much[r] / (float)std::max(1, n);
    }
    /* what belongs to the season is not so rare in it */
    const float guest = 14;
    if (season && std::any_of(&kind_of(0), &kind_of(0) + Kind::Kinds, [&](const Kind &e) { return e.season == season; })) {
        all += guest;
        if (k.season)
            own = guest;
    }
    return own / all;
}

void tick(float dt, int64_t now, int season, bool lured)
{
    if (!s.began)
        return;
    if (now > s.next_birth && (int)s.all.size() < kMost) {      /* one more, and it is very small */
        add(a_kind(), now);
        s.next_birth = now + (int64_t)(3600 * (20 + 28 * chance()));
    }
    for (Friend &f : s.all)             /* that one goes back to where it began, and lives again */
        if (f.kind == Kind::Immortal && f.days(now) > 60)
            f.born = now, f.lives++, s.changed = true;
    if (s.visit.kind >= 0)
        return;
    s.wait -= dt;
    if (s.called >= 0)
        s.wait = std::min(s.wait, 2.0);
    if (s.wait > 0)
        return;
    int kind = s.called;
    if (kind < 0)
        for (int again = 0; again < (s.dull > 4 ? 2 : 1); again++) {        /* (nothing new for long: a second try) */
            float at = chance();
            for (int i = 0; i < Kind::Kinds; i++) {
                const float p = chance_of(i, season, lured);
                if (p > 0 && (at -= p) <= 0) {
                    if (kind < 0 || (s.book[kind].times && !s.book[i].times))
                        kind = i;
                    break;
                }
            }
        }
    s.called = -1;
    s.wait = (lured ? 90 + 150 * chance() : 150 + 240 * chance());
    if (kind < 0)
        return;
    const Kind &k = kind_of(kind);
    const float c = chance();           /* most are as they should be; some very small, some very large */
    const float of = k.rarity == Kind::Mythical ? 1.f : c < 0.10f ? 0.42f + 0.25f * chance() : c > 0.975f ? 2.1f + 0.8f * chance() : c > 0.88f ? 1.4f + 0.5f * chance() : 0.85f + 0.3f * chance();
    s.visit.kind = kind;
    s.visit.size = (k.small + (k.large - k.small) * chance()) * of;
    chance();
    s.visit.seed = s.seed | 1;
}

Visit visit()
{
    const Visit v = s.visit;
    s.visit = Visit();
    return v;
}

void call(int kind) { s.called = kind >= 0 && kind < Kind::Kinds ? kind : -1; }

bool stays(const Visit &who, int64_t now)
{
    if ((int)s.all.size() >= kMost || who.kind < 0)
        return false;
    add(who.kind, now - 86400 * 12);
    return true;
}

/* --- the book ------------------------------------------------------------------------------------------------ */

const Page &page(int kind) { return s.book[kind >= 0 && kind < Kind::Kinds ? kind : 0]; }

bool seen(int kind, int64_t now, float of)
{
    if (kind < 0 || kind >= Kind::Kinds)
        return false;
    Page &p = s.book[kind];
    const bool first = !p.times++;
    p.last = now;
    p.least = first ? of : std::min(p.least, of), p.most = std::max(p.most, of);
    if (first) {
        p.first = now;
        if (kind_of(kind).rarity != Kind::Common)
            s.news = kind;
    }
    s.dull = first ? 0 : s.dull + 1;
    s.changed = true;
    return first;
}

int met_kinds()
{
    return (int)std::count_if(s.book, s.book + Kind::Kinds, [](const Page &p) { return p.times > 0; });
}

int days_here(int64_t now)
{
    int64_t first = now;
    for (const Page &p : s.book)
        if (p.times > 0 && p.first > 0)
            first = std::min(first, p.first);
    return (int)std::min<int64_t>(36500, (now - first) / 86400);
}

int news()
{
    const int was = s.news;
    s.news = -1;
    return was;
}

const char *rarity_name(int rarity)
{
    switch (rarity) {
    case Kind::Common: return T("Vanlig");
    case Kind::Uncommon: return T("Uvanlig");
    case Kind::Rare: return T("Sjelden");
    case Kind::Epic: return T("Episk");
    case Kind::Legendary: return T("Legendarisk");
    default: return T("Mytisk");
    }
}

uint32_t rarity_colour(int rarity)
{
    static const uint32_t colour[6] = {0xffb8c0ccu, 0xff5fd88au, 0xff4aa6ffu, 0xffb673ffu, 0xffffb52eu, 0xffff6ad5u};
    return colour[std::max(0, std::min(5, rarity))];
}

/* --- the item --------------------------------------------------------------------------------------------------- */

bool has_cartridge() { return s.cartridge; }
void win_cartridge()
{
    if (!s.cartridge)
        s.cartridge = s.in = s.changed = true;
}
int gold_after()
{
    if (s.cartridge)
        return -1;
    const float likely = std::min(0.78f, 0.10f + 0.035f * (float)s.tries);
    const float a = chance(), b = chance();
    return a < likely ? 18 + (int)(28 * b) - std::min(6, s.tries / 6) : -1;
}
void tried(int corals)
{
    if (!s.cartridge && corals >= 10)
        s.tries++, s.changed = true;
}
bool cartridge_in() { return s.cartridge && s.in; }
void put_cartridge(bool in)
{
    if (s.cartridge && s.in != in)
        s.in = in, s.changed = true;
}

} // namespace friends
} // namespace ui
