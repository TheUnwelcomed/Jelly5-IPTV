/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of jf/indexers.cpp (JELLY5_USEARCH_V1): what it asks the server's Unwelcomed
 * Search, and what it makes of the answers. The answers are the plugin's own (0.121.0's,
 * taken from its program run on a development machine), and some that are not answers.
 */
#include "indexers.h"
#include "jf_http.h"

#include <cstdio>
#include <string>

static int failures;
static void check(bool ok, const char *what)
{
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        failures++;
    }
}

static std::string s_asked, s_body;   /* the last request */
static int s_timeout;
static jf::HttpResponse s_answer;     /* what the next one gets */

namespace jf {
HttpResponse http_request(const std::string &method, const std::string &url, const std::vector<std::string> &headers,
                          const std::string &body, int timeout_s)
{
    s_asked = method + " " + url;
    s_body = body;
    s_timeout = timeout_s;
    bool token = false;
    for (const std::string &h : headers)
        token = token || (h.rfind("Authorization: ", 0) == 0 && h.find("TOKEN") != std::string::npos);
    check(token, "every question carries the session's token, in a header");
    check(url.find("TOKEN") == std::string::npos, "...and not in its address");
    return s_answer;
}
} // namespace jf

static void answer(int status, const std::string &body)
{
    s_answer = jf::HttpResponse();
    s_answer.status = status;
    s_answer.body = body;
}

int main()
{
    jf::Client c("http://srv/jellyfin", "dev", "PS5");
    c.set_session("TOKEN", "u1", "alice");

    /* whether there is one */
    answer(200, R"({"may": true, "program": "Unwelcomed IPTV 0.121.0", "problem": "", "taker": "the Golden Ticket", "kinds": [{"id": "", "name": "Everything"}, {"id": "2000", "name": "Movies"}], "sorts": [{"id": "seeds", "name": "Most seeders"}, {"id": "instant", "name": "Instant first"}], "categories": ["movies", "tv"], "ok": true})");
    indexers::State s = indexers::state(c);
    check(s_asked == "GET http://srv/jellyfin/UnwelcomedSearch/State", "state: where it asks");
    check(s.is == indexers::State::Ready && s.offered() && s.kinds.size() == 2 && s.kinds[1].id == "2000" &&
              s.kinds[1].name == "Movies" && s.sorts.size() == 2 && s.sorts[1].id == "instant" && s.categories.size() == 2, "state: ready");
    answer(200, R"({"ok":true,"may":false})");
    check(indexers::state(c).is == indexers::State::NotAllowed, "state: not for this user");
    answer(200, R"({"ok":false,"why":"The admin site does not answer. On the server: service start website"})");
    s = indexers::state(c);
    check(s.is == indexers::State::Down && s.offered() && s.why.find("does not answer") != std::string::npos, "state: down, and why");
    answer(404, "");
    check(indexers::state(c).is == indexers::State::None, "state: no such plugin");
    answer(0, "");
    s = indexers::state(c);
    check(s.is == indexers::State::Unknown && !s.offered(), "state: no answer");
    for (const char *page : {"<!DOCTYPE html><html>", "", "[]", "\"x\"", "{}", "{\"ok\":", "null"}) {
        answer(200, page);
        check(!indexers::state(c).offered() || std::string(page) == "{}", "state: something else at that address");
    }
    jf::Client emby("http://srv", "dev", "PS5");
    emby.set_kind(jf::Kind::Emby);
    emby.set_session("TOKEN", "u1", "alice");
    s_asked.clear();
    check(indexers::state(emby).is == indexers::State::None && s_asked.empty(), "state: Emby is not asked");

    /* a search, as it comes in */
    answer(200, R"({"sid": "hQ0vYw", "query": "big buck", "kind": "", "sort": "seeds", "rows": [{"n": 0, "title": "Big Buck Bunny (2008) 1080p\tx264", "size": "1 kB", "seeders": 5, "indexer": "indexer 1", "instant": false, "age": "3 days", "state": ""}, {"n": 2, "title": "\u00d8ne <b>bold</b>", "size": "", "seeders": null, "indexer": "", "instant": true, "age": "", "state": "sending"}], "said": [{"bad": false, "text": "Prowlarr's indexers, each asked by itself: 1 of 2 answered, the slowest in 0.0 s."}, {"bad": true, "text": "No answer"}], "v": 3, "still": "Still asking indexer 2.", "note": null, "sending": false, "ok": true})");
    indexers::Results r = indexers::search(c, "big \"buck\"", "2000", "seeds");
    check(s_asked == "POST http://srv/jellyfin/UnwelcomedSearch/Search" &&
              s_body == R"({"Query":"big \"buck\"","Kind":"2000","Sort":"seeds"})", "search: the question");
    check(s_timeout >= 25, "search: waits as long as the server may take");
    check(r.ok && r.status == 200 && r.more() && r.sid == "hQ0vYw" && r.v == 3 && r.still == "Still asking indexer 2." && r.sort == "seeds", "search: the answer");
    check(r.rows.size() == 2 && r.rows[0].title == "Big Buck Bunny (2008) 1080p x264" && r.rows[0].seeders == 5 && r.rows[0].size == "1 kB" &&
              r.rows[0].age == "3 days" && !r.rows[0].instant, "search: a row, its title on one line");
    check(r.rows[1].n == 2 && r.rows[1].seeders == -1 && r.rows[1].instant && r.rows[1].state == "sending" && r.rows[1].title == "\xC3\x98ne <b>bold</b>", "search: a row that says little");
    check(r.said.size() == 2 && !r.said[0].bad && r.said[1].bad && r.note.text.empty(), "search: what the indexers said");
    indexers::results(c, "hQ0vYw", "name", 3);
    check(s_asked == "POST http://srv/jellyfin/UnwelcomedSearch/Results" && s_body == R"({"Sid":"hQ0vYw","Seen":3,"Sort":"name"})", "results: once there is something newer");
    r = indexers::results(c, "hQ0vYw", "name");
    check(s_body == R"({"Sid":"hQ0vYw","Sort":"name"})" && r.sort == "name", "results: at once, in another order");

    /* sending */
    answer(200, R"({"sid": "hQ0vYw", "query": "big buck", "kind": "", "sort": "seeds", "rows": [], "said": [], "v": 9, "still": "", "note": {"kind": "ok", "text": "Accepted by Premiumize: Big Buck Bunny"}, "sending": true, "ok": true})");
    r = indexers::send(c, "hQ0vYw", 7, "movies", "seeds");
    check(s_asked == "POST http://srv/jellyfin/UnwelcomedSearch/Send" && s_body == R"({"Sid":"hQ0vYw","Row":7,"Category":"movies","Sort":"seeds"})", "send: the question");
    check(r.ok && r.more() && r.sending && !r.note.bad && r.note.text == "Accepted by Premiumize: Big Buck Bunny", "send: what became of it");
    answer(200, R"({"ok": false, "why": "That search is gone (results are kept for 30 minutes): search again."})");
    r = indexers::results(c, "x", "seeds");
    check(!r.ok && r.status == 200 && !r.more() && !r.refused() && r.why.rfind("That search is gone", 0) == 0, "results: gone, in the server's words");
    answer(403, "This is not for you");
    r = indexers::search(c, "x", "", "seeds");
    check(!r.ok && r.refused() && r.why.empty(), "search: refused");
    answer(0, "");
    r = indexers::send(c, "x", 0, "", "");
    check(!r.ok && r.status == 0 && !r.refused(), "send: no answer");
    for (const char *odd : {"", "<html>", "{\"ok\":true}", "{\"ok\":true,\"sid\":5,\"rows\":{}}", "{\"ok\":true,\"sid\":\"a\",\"rows\":[1,\"x\",{\"n\":1e99},{\"n\":-4},null],\"v\":1e999,\"note\":[],\"said\":7}"}) {
        answer(200, odd);
        r = indexers::results(c, "x", "seeds");
        check(!r.more(), "results: an answer that is none");
        for (const indexers::Row &row : r.rows)
            check(row.n >= 0, "results: no row without a number");
    }

    /* what was sent */
    answer(200, R"({"items": [{"title": "Big Buck Bunny (2008) 2160p", "category": "", "ago": "0 s", "state": "accepted by Premiumize", "role": "ok", "open": ""}, {"title": "A film", "category": "movies", "ago": "3 min", "state": "in Jellyfin", "role": "ok", "open": "0123abcd"}, {"title": "B", "category": "", "ago": "1 h", "state": "s", "role": "dim", "open": null}], "under": true, "trouble": "", "ok": true})");
    const indexers::Lately l = indexers::lately(c);
    check(s_asked == "GET http://srv/jellyfin/UnwelcomedSearch/Lately", "lately: where it asks");
    check(l.ok && l.under && l.items.size() == 3 && l.items[1].open == "0123abcd" && l.items[2].open.empty() && l.items[0].state == "accepted by Premiumize", "lately: the list");
    answer(403, "");
    check(indexers::lately(c).refused(), "lately: refused");
    if (failures)
        return 1;
    std::printf("indexers: ok\n");
    return 0;
}
