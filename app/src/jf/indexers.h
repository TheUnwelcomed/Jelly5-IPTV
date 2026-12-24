/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_USEARCH_V1: the server's Unwelcomed Search, a Jellyfin plugin of
 * Unwelcomed-IPTV's (jellyfin/Unwelcomed.Search there). A title that is not in the
 * library is looked for at the indexers, and a result is sent on its way there with one
 * press. The server does all of it and decides, at every request, who may; a result is
 * named by its search's random name and a row's number, and its link, hash or a key
 * never comes here.
 *
 * Blocking calls, for a worker thread. A server without the plugin is found out by
 * state() (one request, answered 404), and nothing of this shows then.
 */
#pragma once

#include "jf_client.h"

#include <cstdint>
#include <string>
#include <vector>

namespace indexers {

struct Choice {
    std::string id, name;                     /* the name is the server's, in English */
};

/* What the server says of it to whoever is signed in. */
struct State {
    enum Is {
        Unknown,                              /* not asked yet, or no answer */
        None,                                 /* no such plugin */
        NotAllowed,                           /* there is, but not for this user */
        Down,                                 /* for this user, but it does not answer just now (why) */
        Ready
    } is = Unknown;
    std::string why;                          /* Down; Ready: why it cannot search as it is set up, or empty */
    std::vector<Choice> kinds, sorts;
    std::vector<std::string> categories;      /* what is sent can go to the server's disk as well: an administrator's */
    bool offered() const { return is == Down || is == Ready; }
};

/* An answer about a search or what was sent. ok false: why says it, in the server's words,
 * or is empty when no answer came (status 0, or an error's). */
struct Answer {
    bool ok = false;
    int status = 0;
    std::string why;
    bool refused() const { return status == 401 || status == 403; }   /* not for this user (any more) */
};

struct Row {
    int n = -1;                               /* its number: the same in every order, however the list grows */
    std::string title, size, indexer, age;    /* as the indexer has them, ready to show */
    int seeders = -1;                         /* -1: not said */
    bool instant = false;                     /* there at once, whatever its seeders */
    std::string state;                        /* "", sending, sent */
};

struct Said {
    bool bad = false;
    std::string text;
};

struct Results : Answer {
    std::string sid, query, kind;
    std::string sort;                         /* the order it was asked for in */
    std::vector<Row> rows;
    std::vector<Said> said;                   /* how the indexers answered */
    std::string still;                        /* whom it still asks, a sentence; empty: it is through */
    bool sending = false;                     /* a row of it is being sent */
    Said note;                                /* what became of the last one sent; empty: nothing yet */
    int64_t v = 0;                            /* which state of it this is (results' `seen`) */
    bool more() const { return ok && (sending || !still.empty()); }   /* something is still to come */
};

struct Sent {
    std::string title, category, ago, state;
    std::string role;                         /* ok, bad, dim (on its way) */
    std::string open;                         /* the library's item, once it is there */
};

struct Lately : Answer {
    std::vector<Sent> items;                  /* the last one first */
    bool under = false;                       /* one is on its way still */
    std::string trouble;
};

State state(jf::Client &c);
/* Begins a search; back with the first results, or after three seconds with none. */
Results search(jf::Client &c, const std::string &query, const std::string &kind, const std::string &sort);
/* A search again: at once, or with `seen` (a state's v, not below 0) once there is something
 * newer, after ten seconds at most. */
Results results(jf::Client &c, const std::string &sid, const std::string &sort, int64_t seen = -1);
/* Sends row `n` of it; category: one of State::categories, or empty. */
Results send(jf::Client &c, const std::string &sid, int n, const std::string &category, const std::string &sort);
Lately lately(jf::Client &c);

/* The answers' JSON (what the host test calls). */
State state_of(const std::string &body);
Results results_of(const std::string &body);
Lately lately_of(const std::string &body);

} // namespace indexers
