/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_USEARCH_V1: indexers.h has what this is.
 */
#include "indexers.h"
#include "json_num.h"

#include "cJSON.h"

#include <algorithm>

namespace indexers {
namespace {

/* The longest the server takes to answer: results() waits ten seconds for something new,
 * and a search has to begin. */
constexpr int kTimeout = 30;

/* A text for one line of the screen: what an indexer calls something can hold anything. */
std::string text_of(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    std::string s = cJSON_IsString(v) && v->valuestring ? v->valuestring : "";
    for (char &c : s)
        if ((unsigned char)c < 0x20 || c == 0x7f)
            c = ' ';
    return s;
}

bool is_true(const cJSON *o, const char *key) { return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, key)); }

template <typename T> T num_of(const cJSON *o, const char *key, T fallback)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? jf::to_int<T>(v->valuedouble, fallback) : fallback;
}

std::vector<Choice> choices_of(const cJSON *o, const char *key)
{
    std::vector<Choice> out;
    const cJSON *c;
    cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(o, key))
        if (cJSON_IsObject(c))
            out.push_back({text_of(c, "id"), text_of(c, "name")});
    return out;
}

/* A question's JSON, freed with it. */
struct Question {
    cJSON *o = cJSON_CreateObject();
    ~Question() { cJSON_Delete(o); }
    Question &text(const char *key, const std::string &value)
    {
        cJSON_AddStringToObject(o, key, value.c_str());
        return *this;
    }
    Question &number(const char *key, int64_t value)
    {
        cJSON_AddNumberToObject(o, key, (double)value);
        return *this;
    }
    std::string json() const
    {
        char *s = cJSON_PrintUnformatted(o);
        const std::string out = s ? s : "{}";
        cJSON_free(s);
        return out;
    }
};

Results ask(jf::Client &c, const char *what, Question &q, const std::string &sort)
{
    q.text("Sort", sort);
    std::string body;
    int status = 0;
    const bool answered = c.post_json(std::string("/UnwelcomedSearch/") + what, q.json(), &body, kTimeout, &status);
    Results r = answered ? results_of(body) : Results();
    r.status = answered ? 200 : status;
    r.sort = sort;   /* (one the server does not know comes back as its first) */
    return r;
}

} // namespace

State state_of(const std::string &body)
{
    State s;
    cJSON *j = cJSON_Parse(body.c_str());
    if (!cJSON_IsObject(j)) {   /* a page, not an answer: something else is at that address */
        s.is = State::None;
    } else if (is_true(j, "ok") && !is_true(j, "may")) {
        s.is = State::NotAllowed;
    } else if (is_true(j, "ok")) {
        s.is = State::Ready;
        s.why = text_of(j, "problem");
        s.kinds = choices_of(j, "kinds");
        s.sorts = choices_of(j, "sorts");
        const cJSON *c;
        cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(j, "categories"))
            if (cJSON_IsString(c) && c->valuestring[0])
                s.categories.push_back(c->valuestring);
    } else {   /* only who may search is told that it is down */
        s.is = State::Down;
        s.why = text_of(j, "why");
    }
    cJSON_Delete(j);
    return s;
}

Results results_of(const std::string &body)
{
    Results r;
    r.status = 200;
    cJSON *j = cJSON_Parse(body.c_str());
    r.why = text_of(j, "why");
    r.ok = is_true(j, "ok");
    if (r.ok) {
        r.sid = text_of(j, "sid");
        r.query = text_of(j, "query");
        r.kind = text_of(j, "kind");
        r.still = text_of(j, "still");
        r.sending = is_true(j, "sending");
        r.v = num_of<int64_t>(j, "v", 0);
        const cJSON *note = cJSON_GetObjectItemCaseSensitive(j, "note");
        r.note = {text_of(note, "kind") == "bad", text_of(note, "text")};
        const cJSON *o;
        cJSON_ArrayForEach(o, cJSON_GetObjectItemCaseSensitive(j, "rows")) {
            Row row;
            row.n = num_of<int>(o, "n", -1);
            row.title = text_of(o, "title");
            row.size = text_of(o, "size");
            row.indexer = text_of(o, "indexer");
            row.age = text_of(o, "age");
            row.seeders = std::max(-1, num_of<int>(o, "seeders", -1));
            row.instant = is_true(o, "instant");
            row.state = text_of(o, "state");
            if (row.n >= 0)
                r.rows.push_back(std::move(row));
        }
        cJSON_ArrayForEach(o, cJSON_GetObjectItemCaseSensitive(j, "said"))
            r.said.push_back({is_true(o, "bad"), text_of(o, "text")});
        r.ok = !r.sid.empty();
    }
    cJSON_Delete(j);
    return r;
}

Lately lately_of(const std::string &body)
{
    Lately l;
    l.status = 200;
    cJSON *j = cJSON_Parse(body.c_str());
    l.why = text_of(j, "why");
    l.ok = is_true(j, "ok");
    l.under = is_true(j, "under");
    l.trouble = text_of(j, "trouble");
    const cJSON *o;
    cJSON_ArrayForEach(o, cJSON_GetObjectItemCaseSensitive(j, "items"))
        if (cJSON_IsObject(o))
            l.items.push_back({text_of(o, "title"), text_of(o, "category"), text_of(o, "ago"), text_of(o, "state"),
                               text_of(o, "role"), text_of(o, "open")});
    cJSON_Delete(j);
    return l;
}

State state(jf::Client &c)
{
    State s;
    if (!c.features().indexer_search) {
        s.is = State::None;
        return s;
    }
    std::string body;
    int status = 0;
    if (c.get_json("/UnwelcomedSearch/State", &body, kTimeout, &status))
        return state_of(body);
    s.is = status == 404 ? State::None : status == 403 ? State::NotAllowed : State::Unknown;
    return s;
}

Results search(jf::Client &c, const std::string &query, const std::string &kind, const std::string &sort)
{
    return ask(c, "Search", Question().text("Query", query).text("Kind", kind), sort);
}

Results results(jf::Client &c, const std::string &sid, const std::string &sort, int64_t seen)
{
    Question q;
    q.text("Sid", sid);
    if (seen >= 0)
        q.number("Seen", seen);
    return ask(c, "Results", q, sort);
}

Results send(jf::Client &c, const std::string &sid, int n, const std::string &category, const std::string &sort)
{
    return ask(c, "Send", Question().text("Sid", sid).number("Row", n).text("Category", category), sort);
}

Lately lately(jf::Client &c)
{
    std::string body;
    int status = 0;
    if (c.get_json("/UnwelcomedSearch/Lately", &body, kTimeout, &status))
        return lately_of(body);
    Lately l;
    l.status = status;
    return l;
}

} // namespace indexers
