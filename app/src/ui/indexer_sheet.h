/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_USEARCH_V1: the server's Unwelcomed Search (jf/indexers.h), a sheet
 * over the Search screen. What the indexers have of a title comes in as each answers, the
 * most seeders first (□ another order, △ another kind); ✕ sends one, and the row says how
 * that went. A second page, what was sent lately, shows how it gets on and opens what is in
 * the library by now.
 *
 * Rows come in while the viewer looks: the focus stays on its row wherever that goes, and a
 * press in the moment after another row came under it is not taken. Until there are rows, the
 * jellyfish (ui/jelly.h) has their place.
 */
#pragma once

#include "jf/indexers.h"
#include "ui/anim.h"
#include "ui/jelly.h"
#include "ui/screen.h"

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>

namespace ui {

class IndexerSheet {
public:
    explicit IndexerSheet(jf::Client &client) : m_client(client) {}
    ~IndexerSheet();

    /* With a title: looks for it. Without: what was sent lately. */
    void open(const indexers::State &state, const std::string &title);
    bool active() const { return m_open; }
    float visibility() const { return m_alpha.value; }
    /* While active: handles every press. */
    Action input(uint32_t pressed);
    /* Over the whole screen, dimming it. */
    void draw(double now, float dt, bool *animating);
    /* The server refused, once (then false again): it is not for this user any more. */
    bool take_refused();

private:
    enum Page { Found, Sent };
    /* What the workers bring; they hold it, so a sheet that is gone does not matter to them. */
    struct Shared {
        std::mutex lock;
        bool gone = false;                    /* the screen is: whoever still asks stops */
        bool refused = false;
        indexers::State state;                /* what can be chosen */
        /* the search */
        unsigned seq = 0;                     /* which one: an answer to an earlier one is dropped */
        bool searching = false;               /* its first answer is on its way */
        bool followed = false;                /* a worker asks for what is new of it */
        std::string sort;                     /* the order wanted */
        std::shared_ptr<const indexers::Results> results;
        std::set<int> sending;                /* rows whose Send has no answer yet */
        std::string trouble;                  /* a press that got no answer, in words */
        /* what was sent */
        std::shared_ptr<const indexers::Lately> lately;
        bool lately_asked = false, lately_due = false;
        std::map<std::string, jf::Item> library;   /* what of it is in the library, by id (without an id
                                                    * of its own: asked for, and not there) */
        /* More of the search is to come, or it stands here in another order than the one wanted. */
        bool unfinished() const { return results && results->ok && (results->more() || results->sort != sort); }
    };
    using SharedPtr = std::shared_ptr<Shared>;

    static bool take(const SharedPtr &s, unsigned seq, indexers::Results r);
    static void follow(const SharedPtr &s, jf::Client *c, unsigned seq);
    void search();
    void reorder();
    void send(int n);
    void ask_lately();
    void show_page(Page p);
    void look_again();

    jf::Client &m_client;
    SharedPtr m_shared;
    bool m_open = false;
    std::string m_title;
    Page m_page = Found;
    int m_kind = 0, m_order = 0;              /* in State::kinds and sorts */
    int m_category = 0;                       /* 0: stays in the cloud, else State::categories' */
    /* As last drawn: what a press is about. */
    std::shared_ptr<const indexers::Results> m_found;
    std::shared_ptr<const indexers::Lately> m_lately;
    indexers::State m_state;
    int m_focus = 0, m_focus_n = -1;          /* the row, and its number */
    bool m_touched = false;                   /* the viewer moved: the focus follows its row from then on */
    int m_focus_sent = 0;
    double m_now = 0, m_searched_at = -1e9, m_changed_at = 0;
    double m_lately_at = -1e9;                /* when what was sent was last asked for */
    Anim m_alpha, m_scroll;
    Drop m_drop, m_page_drop;
    Jelly m_jelly;
    Anim m_jelly_in;                          /* 1 while it has the rows' place */
    Anim m_jelly_out;                         /* 1 out looking, in the middle .. 0 above what is said there */
};

/* The names of what can be searched for and ordered by, in the viewer's language (the
 * server's own where it is not one known here). */
std::string indexer_kind_name(const indexers::Choice &c);
std::string indexer_order_name(const indexers::Choice &c);

} // namespace ui
