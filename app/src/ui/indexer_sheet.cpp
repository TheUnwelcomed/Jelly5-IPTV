/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_USEARCH_V1: indexer_sheet.h has what this is.
 */
#include "ui/indexer_sheet.h"
#include "app/i18n.h"
#include "app/spawn.h"

#include "nuvio_input.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <unistd.h>

namespace ui {
namespace {

constexpr float kX = 160, kY = 60, kW = 1600, kH = 960;
constexpr float kRowH = 90, kRowGap = 6;
constexpr int kRowsShown = 7;
constexpr float kListY = 188, kListH = kRowsShown * (kRowH + kRowGap);   /* within the sheet */
constexpr uint32_t kGood = 0xff30d158u, kBad = 0xffff9f0au, kInstant = 0xff64d2ffu;
constexpr double kKept = 25 * 60;          /* the server keeps a search for 30 minutes */
constexpr double kJustChanged = 0.45;      /* a press so soon after another row came under it can be meant for the one before */

const char *order_name(const std::string &id)
{
    return id == "seeds"      ? T("Flest delere")
           : id == "instant"  ? T("Umiddelbare først")
           : id == "newest"   ? T("Nyeste først")
           : id == "oldest"   ? T("Eldste først")
           : id == "largest"  ? T("Største først")
           : id == "smallest" ? T("Minste først")
           : id == "name"     ? T("Etter navn")
                              : nullptr;
}

/* Newznab's numbers. */
const char *kind_name(const std::string &id)
{
    return id.empty()     ? T("Alt")
           : id == "2000" ? T("Filmer")
           : id == "5000" ? T("Serier")
           : id == "3000" ? T("Musikk")
           : id == "7000" ? T("Bøker")
                          : nullptr;
}

const char *not_yours() { return T("Dette søket er ikke for denne brukeren lenger"); }

const std::string &id_at(const std::vector<indexers::Choice> &list, int i, const std::string &fallback)
{
    return i >= 0 && i < (int)list.size() ? list[i].id : fallback;
}

/* "a  ·  b", the empty ones left out. */
std::string joined(const std::vector<std::string> &parts)
{
    std::string out;
    for (const std::string &p : parts)
        if (!p.empty())
            out += (out.empty() ? "" : "  \xC2\xB7  ") + p;
    return out;
}

std::string quoted(const std::string &title)   /* each language its own quotation marks */
{
    char b[256];
    std::snprintf(b, sizeof b, T("\xC2\xAB%s\xC2\xBB"), title.c_str());
    return b;
}

} // namespace

std::string indexer_kind_name(const indexers::Choice &c)
{
    const char *n = kind_name(c.id);
    return n ? n : c.name;
}

std::string indexer_order_name(const indexers::Choice &c)
{
    const char *n = order_name(c.id);
    return n ? n : c.name;
}

IndexerSheet::~IndexerSheet()
{
    if (m_shared) {
        std::lock_guard<std::mutex> g(m_shared->lock);
        m_shared->gone = true;
    }
}

bool IndexerSheet::take_refused()
{
    if (!m_shared)
        return false;
    std::lock_guard<std::mutex> g(m_shared->lock);
    const bool r = m_shared->refused;
    m_shared->refused = false;
    return r;
}

/* --- the workers ------------------------------------------------------------------- */

/* An answer about search `seq`. True when more of it is to come and nobody asks for it
 * yet: the caller does then (follow). */
bool IndexerSheet::take(const SharedPtr &s, unsigned seq, indexers::Results r)
{
    std::lock_guard<std::mutex> g(s->lock);
    if (s->gone || seq != s->seq)
        return false;
    s->searching = false;
    s->refused = s->refused || r.refused();
    s->results = std::make_shared<const indexers::Results>(std::move(r));
    if (!s->unfinished() || s->followed)
        return false;
    s->followed = true;
    return true;
}

/* What is new of a search, as it comes, until nothing more will. */
void IndexerSheet::follow(const SharedPtr &s, jf::Client *c, unsigned seq)
{
    int missed = 0;
    for (;;) {
        std::string sid, sort;
        int64_t seen;
        {
            std::lock_guard<std::mutex> g(s->lock);
            if (s->gone || seq != s->seq)
                return;
            if (!s->unfinished()) {
                s->followed = false;
                return;
            }
            sid = s->results->sid;
            sort = s->sort;
            seen = s->results->sort == sort ? s->results->v : -1;   /* another order: at once */
        }
        indexers::Results r = indexers::results(*c, sid, sort, seen);
        const bool answered = r.status == 200 || r.refused();
        if (!answered && ++missed <= 4) {
            usleep(1500 * 1000);
            continue;
        }
        std::lock_guard<std::mutex> g(s->lock);
        if (s->gone || seq != s->seq)
            return;
        if (!answered) {   /* what there is stays; nobody says any more that it still looks */
            indexers::Results last = *s->results;
            last.still.clear();
            last.sending = false;
            last.sort = s->sort;
            s->results = std::make_shared<const indexers::Results>(std::move(last));
            s->trouble = T("Serveren svarte ikke");
            s->followed = false;
            return;
        }
        missed = 0;
        s->refused = s->refused || r.refused();
        if (r.ok && sort != s->sort)
            continue;   /* another order was chosen meanwhile: asked for in that one */
        s->results = std::make_shared<const indexers::Results>(std::move(r));
    }
}

void IndexerSheet::search()
{
    const SharedPtr s = m_shared;
    jf::Client *c = &m_client;
    const std::string title = m_title, kind = id_at(m_state.kinds, m_kind, std::string()),
                      sort = id_at(m_state.sorts, m_order, "seeds");
    unsigned seq;
    bool ask_state;
    {
        std::lock_guard<std::mutex> g(s->lock);
        seq = ++s->seq;
        s->searching = true;
        s->followed = false;
        s->sort = sort;
        s->results.reset();
        s->sending.clear();
        s->trouble.clear();
        ask_state = s->state.is != indexers::State::Ready;   /* it was down as the screen opened */
    }
    m_found.reset();
    m_focus = 0;
    m_focus_n = -1;
    m_touched = false;
    m_scroll.snap(0);
    m_searched_at = m_changed_at = m_now;
    const bool started = jelly5::spawn([s, c, title, kind, sort, seq, ask_state] {
        indexers::Results r = indexers::search(*c, title, kind, sort);
        if (r.ok && ask_state) {
            const indexers::State now = indexers::state(*c);
            std::lock_guard<std::mutex> g(s->lock);
            if (now.is == indexers::State::Ready)
                s->state = now;
        }
        if (take(s, seq, std::move(r)))
            follow(s, c, seq);
    });
    if (!started)   /* no thread: as if no answer came, ✕ tries again */
        take(s, seq, indexers::Results());
}

/* The same results in the order chosen now. */
void IndexerSheet::reorder()
{
    const SharedPtr s = m_shared;
    jf::Client *c = &m_client;
    const std::string sort = id_at(m_state.sorts, m_order, "seeds");
    std::string sid;
    unsigned seq;
    {
        std::lock_guard<std::mutex> g(s->lock);
        s->sort = sort;
        if (!s->results || !s->results->ok)
            return;   /* (a search under way is answered in the order it was asked in, then asked in this: unfinished) */
        sid = s->results->sid;
        seq = s->seq;
    }
    m_touched = false;   /* a new order is looked at from its top */
    jelly5::spawn([s, c, sid, sort, seq] {
        indexers::Results r = indexers::results(*c, sid, sort);
        std::lock_guard<std::mutex> g(s->lock);
        if (s->gone || seq != s->seq || sort != s->sort)
            return;   /* a later choice, or another search */
        if (r.ok) {
            s->results = std::make_shared<const indexers::Results>(std::move(r));
            s->trouble.clear();
        } else if (r.status != 200) {
            s->trouble = T("Serveren svarte ikke");
        }
    });
}

void IndexerSheet::send(int n)
{
    const SharedPtr s = m_shared;
    jf::Client *c = &m_client;
    const std::string category =
        m_category > 0 && m_category <= (int)m_state.categories.size() ? m_state.categories[m_category - 1] : "";
    std::string sid, sort;
    unsigned seq;
    {
        std::lock_guard<std::mutex> g(s->lock);
        if (!s->results || !s->results->ok || !s->sending.insert(n).second)
            return;
        s->trouble.clear();
        sid = s->results->sid;
        sort = s->sort;
        seq = s->seq;
    }
    const bool started = jelly5::spawn([s, c, sid, n, category, sort, seq] {
        indexers::Results r = indexers::send(*c, sid, n, category, sort);
        std::string wanted;
        {
            std::lock_guard<std::mutex> g(s->lock);
            s->lately_due = true;
            if (s->gone || seq != s->seq)
                return;   /* another search stands there now: what was sent shows it */
            s->sending.erase(n);
            if (r.status != 200 && !r.refused()) {
                /* It may have got through all the same: not to be pressed again unseen. */
                s->trouble = T("Serveren svarte ikke. Se under Sendt i det siste før du prøver igjen.");
                return;
            }
            wanted = s->sort;
        }
        if (r.ok && r.sort != wanted)   /* another order meanwhile; what became of it stands in the search */
            r = indexers::results(*c, sid, wanted);
        if (take(s, seq, std::move(r)))
            follow(s, c, seq);
    });
    if (!started) {
        std::lock_guard<std::mutex> g(s->lock);
        s->sending.erase(n);
    }
}

void IndexerSheet::ask_lately()
{
    const SharedPtr s = m_shared;
    jf::Client *c = &m_client;
    {
        std::lock_guard<std::mutex> g(s->lock);
        if (s->lately_asked)
            return;
        s->lately_asked = true;
        s->lately_due = false;
    }
    const bool started = jelly5::spawn([s, c] {
        indexers::Lately l = indexers::lately(*c);
        std::vector<std::string> ids;   /* in the library by now: their pages need more than the id */
        {
            std::lock_guard<std::mutex> g(s->lock);
            s->refused = s->refused || l.refused();
            for (const indexers::Sent &i : l.items)
                if (!i.open.empty() && !s->library.count(i.open))
                    ids.push_back(i.open);
            if (l.ok || !s->lately || !s->lately->ok)   /* no answer: what was shown stays */
                s->lately = std::make_shared<const indexers::Lately>(std::move(l));
        }
        for (const std::string &id : ids) {
            jf::Item it;
            const bool there = c->item(id, &it);
            std::lock_guard<std::mutex> g(s->lock);
            if (s->gone)
                return;
            s->library[id] = there ? std::move(it) : jf::Item();
        }
        std::lock_guard<std::mutex> g(s->lock);
        s->lately_asked = false;
    });
    if (!started) {
        std::lock_guard<std::mutex> g(s->lock);
        s->lately_asked = false;
    }
}

/* --- the viewer's side --------------------------------------------------------------- */

void IndexerSheet::open(const indexers::State &state, const std::string &title)
{
    bool kept = false;   /* the same title again: what was found is still there, and at the server too */
    if (m_shared && !title.empty() && title == m_title && m_now - m_searched_at < kKept) {
        std::lock_guard<std::mutex> g(m_shared->lock);
        kept = m_shared->searching || (m_shared->results && m_shared->results->ok);
    }
    if (!m_shared) {
        m_shared = std::make_shared<Shared>();
        m_shared->state = state;
    } else {
        std::lock_guard<std::mutex> g(m_shared->lock);
        m_shared->state = state;
        m_shared->refused = false;
    }
    m_state = state;
    m_order = std::min(m_order, std::max(0, (int)state.sorts.size() - 1));
    m_category = std::min(m_category, (int)state.categories.size());
    m_open = true;
    m_alpha.to(1.f);
    m_focus_sent = 0;
    if (!title.empty() && !kept) {
        m_title = title;
        m_kind = 0;
        search();
    } else {
        m_kind = std::min(m_kind, std::max(0, (int)state.kinds.size() - 1));
    }
    m_changed_at = m_now;
    m_page = title.empty() ? Sent : Found;
    m_scroll.snap(0);
    if (m_page == Sent)
        m_title.clear();
    look_again();
}

/* What was sent is asked for as soon as its page shows, and what was not in the library
 * once more too. */
void IndexerSheet::look_again()
{
    m_lately_at = -1e9;
    std::lock_guard<std::mutex> g(m_shared->lock);
    for (auto it = m_shared->library.begin(); it != m_shared->library.end();)
        it = it->second.id.empty() ? m_shared->library.erase(it) : std::next(it);
}

void IndexerSheet::show_page(Page p)
{
    if (p == m_page || (p == Found && m_title.empty()))
        return;
    m_page = p;
    m_changed_at = m_now;
    m_scroll.snap(0);
    look_again();
}

Action IndexerSheet::input(uint32_t p)
{
    Action a;
    if (p & NUVIO_BTN_CIRCLE) {
        m_open = false;
        m_alpha.to(0.f);
        return a;
    }
    if (p & (NUVIO_BTN_L1 | NUVIO_BTN_LEFT)) {
        show_page(Found);
        return a;
    }
    if (p & (NUVIO_BTN_R1 | NUVIO_BTN_RIGHT)) {
        show_page(Sent);
        return a;
    }
    const int step = (p & NUVIO_BTN_DOWN)  ? 1
                     : (p & NUVIO_BTN_UP)  ? -1
                     : (p & NUVIO_BTN_R2)  ? kRowsShown
                     : (p & NUVIO_BTN_L2)  ? -kRowsShown
                                           : 0;
    if (m_page == Sent) {
        const int n = m_lately ? (int)m_lately->items.size() : 0;
        if (step && n)
            m_focus_sent = std::max(0, std::min(n - 1, m_focus_sent + step));
        else if ((p & NUVIO_BTN_CROSS) && m_focus_sent < n) {
            std::lock_guard<std::mutex> g(m_shared->lock);
            const auto it = m_shared->library.find(m_lately->items[m_focus_sent].open);
            if (it != m_shared->library.end() && !it->second.id.empty()) {
                a.kind = Action::Open;
                a.item = it->second;
            }
        } else if ((p & NUVIO_BTN_CROSS) && m_lately && !m_lately->ok) {
            m_lately_at = -1e9;   /* no answer: asked again */
        }
        return a;
    }
    const int n = m_found && m_found->ok ? (int)m_found->rows.size() : 0;
    if (step) {
        if (n) {
            m_focus = std::max(0, std::min(n - 1, m_focus + step));
            m_focus_n = m_found->rows[m_focus].n;
            m_touched = true;
        }
    } else if (p & NUVIO_BTN_SQUARE) {
        if (m_state.sorts.size() > 1) {
            m_order = (m_order + 1) % (int)m_state.sorts.size();
            reorder();
        }
    } else if (p & NUVIO_BTN_TRIANGLE) {
        if (m_state.kinds.size() > 1) {
            m_kind = (m_kind + 1) % (int)m_state.kinds.size();
            search();
        }
    } else if (p & NUVIO_BTN_OPTIONS) {
        if (!m_state.categories.empty())
            m_category = (m_category + 1) % ((int)m_state.categories.size() + 1);
    } else if ((p & NUVIO_BTN_CROSS) && m_found && m_now - m_changed_at > kJustChanged) {
        if (n && m_focus < n) {
            if (m_found->rows[m_focus].state.empty())
                send(m_found->rows[m_focus].n);
        } else if (!m_found->more()) {
            search();   /* nothing found, or no answer: once more */
        }
    }
    return a;
}

void IndexerSheet::draw(double now, float dt, bool *animating)
{
    m_now = now;
    if (m_alpha.step(dt, 14.f))
        *animating = true;
    const float a = m_alpha.value;
    if (a <= 0.01f || !m_shared)
        return;

    /* What the workers brought. */
    std::shared_ptr<const indexers::Results> found;
    std::set<int> sending;
    std::set<std::string> library;
    std::string trouble;
    bool searching, lately_asked, lately_due;
    {
        std::lock_guard<std::mutex> g(m_shared->lock);
        found = m_shared->results;
        m_lately = m_shared->lately;
        m_state = m_shared->state;
        sending = m_shared->sending;
        trouble = m_shared->trouble;
        searching = m_shared->searching;
        lately_asked = m_shared->lately_asked;
        lately_due = m_shared->lately_due;
        for (const auto &i : m_shared->library)
            if (!i.second.id.empty())
                library.insert(i.first);
    }
    if (found != m_found) {   /* the focus follows its row; not moved yet, it stays at the top */
        const int before = m_found && m_focus < (int)m_found->rows.size() ? m_found->rows[m_focus].n : -1;
        m_found = found;
        const int n = found ? (int)found->rows.size() : 0;
        int at = m_touched ? std::max(0, std::min(m_focus, n - 1)) : 0;
        for (int i = 0; m_touched && i < n; i++)
            if (found->rows[i].n == m_focus_n)
                at = i;
        m_focus = at;
        m_focus_n = n ? found->rows[at].n : -1;
        if (m_focus_n != before)
            m_changed_at = now;
    }
    const int sent_n = m_lately ? (int)m_lately->items.size() : 0;
    m_focus_sent = std::max(0, std::min(m_focus_sent, sent_n - 1));
    if (m_open && m_page == Sent && !lately_asked &&
        (lately_due || now - m_lately_at >= (m_lately && m_lately->under ? 4.0 : 15.0))) {
        ask_lately();   /* looked at again and again: how it gets on */
        m_lately_at = now;
    }
    if (m_open && (searching || m_page == Sent || !sending.empty() || (found && found->more())))
        *animating = true;   /* what is on its way shows as it comes */

    gfx::fill({0, 0, gfx::W, gfx::H}, alpha(0xb3000000u, a));
    const gfx::Rect r{kX, kY + 24 * (1.f - a), kW, kH};
    glass_panel(r, 30, a);
    const float left = r.x + 48, right = r.x + r.w - 48;

    /* The head: what this is, and its two pages. */
    std::vector<std::string> pages;
    if (!m_title.empty())
        pages.push_back(T("Treff"));
    pages.push_back(T("Sendt i det siste"));
    const float tabs_w = pill_bar_width(pages);
    pill_bar(right - tabs_w, r.y + 26, pages, m_page == Sent ? (int)pages.size() - 1 : 0, false, m_page_drop, dt, a, animating, r.x, r.y);
    const float head_w = r.w - 96 - tabs_w - 40;
    const std::string head = m_title.empty() ? T("Søk hos indeksene") : T("Søk hos indeksene etter ") + quoted(m_title);
    gfx::text(left, r.y + 74, head, {gfx::Bold, 34, head_w}, alpha(kText, a));

    /* Two lines under it: how far it is, and what became of the last press. */
    std::string line1, line2, middle;   /* middle: instead of rows */
    uint32_t color2 = kText3;
    bool try_again = false;
    if (m_page == Found) {
        if (searching) {
            const int s = (int)(now - m_searched_at);
            line1 = T("Spør indeksene …");
            if (s >= 5)
                line1 += " " + std::to_string(s) + " s";
        } else if (found && !found->ok) {
            middle = found->refused() ? not_yours() : found->why.empty() ? T("Serveren svarte ikke") : found->why;
            try_again = !found->refused();
        } else if (found) {
            const int n = (int)found->rows.size();
            if (!found->still.empty())
                line1 = joined({n ? TN(n, "%d treff så langt", "%d treff så langt") : std::string(), found->still});
            else if (n)
                line1 = TN(n, "%d treff", "%d treff");
            std::string bad, how;
            for (const indexers::Said &s : found->said)
                (s.bad ? bad : how) += (s.bad ? bad : how).empty() ? s.text : " " + s.text;
            if (!n && found->still.empty()) {
                middle = T("Ingen treff");
                try_again = true;
                if (bad.empty())
                    line1 = how;
            }
            line2 = bad;
            color2 = kBad;
            if (!found->note.text.empty()) {
                line2 = found->note.text;
                color2 = found->note.bad ? kBad : kGood;
            }
        }
        if (!trouble.empty()) {
            line2 = trouble;
            color2 = kBad;
        }
    } else if (!m_lately) {
        middle = T("Henter …");
    } else if (!m_lately->ok) {
        middle = m_lately->refused() ? not_yours() : m_lately->why.empty() ? T("Serveren svarte ikke") : m_lately->why;
        try_again = !m_lately->refused();
    } else {
        if (!sent_n)
            middle = T("Ingenting er sendt ennå");
        line2 = m_lately->trouble;
        color2 = kBad;
    }
    gfx::text(left, r.y + 120, line1, {gfx::Medium, 22, r.w - 96}, alpha(kText2, a));
    gfx::text(left, r.y + 156, line2, {gfx::Medium, 22, r.w - 96}, alpha(color2, a));

    /* The rows. */
    const bool on_found = m_page == Found;
    const int count = on_found ? (found && found->ok ? (int)found->rows.size() : 0) : sent_n;
    const int focus = on_found ? m_focus : m_focus_sent;
    const float list_y = r.y + kListY, pitch = kRowH + kRowGap;
    const float top = focus * pitch;
    m_scroll.to(std::max(0.f, std::min(std::max(m_scroll.target, top - kListH + pitch), top)));
    if (m_scroll.step(dt, 13.f))
        *animating = true;
    /* No rows: the jellyfish, out looking while the indexers are asked, else above the words. */
    const bool asking = on_found && !count && middle.empty();
    const bool jelly = !count && (asking || !middle.empty());
    if (jelly) {
        m_jelly_out.to(asking ? 1.f : 0.f);
        if (m_jelly_in.value < 0.02f)
            m_jelly_out.snap(m_jelly_out.target);
        *animating = true;
    }
    m_jelly_in.to(jelly ? 1.f : 0.f);
    if (m_jelly_in.step(dt, 11.f))
        *animating = true;
    m_jelly_out.step(dt, 5.f);
    if (m_jelly_in.value > 0.01f) {
        const float out = m_jelly_out.value;
        m_jelly.draw_alone({r.x + r.w / 2, list_y + 134 + 121 * out}, 110 + 60 * out, 290, asking, now, dt,
                           a * m_jelly_in.value);
    }
    gfx::push_scissor({r.x, list_y, r.w, kListH});
    if (count) {
        m_drop.to({r.x + 28, list_y + top - m_scroll.value, r.w - 56, kRowH}, on_found ? m_focus_n : 100000 + focus, r.x, r.y - m_scroll.value);
        m_drop.draw(dt, a, animating, 16);
    } else {
        m_drop.hide();
    }
    const int first = std::max(0, (int)(m_scroll.value / pitch));
    for (int i = first; i < count && i <= first + kRowsShown; i++) {
        const float y = list_y + i * pitch - m_scroll.value;
        const bool f = i == focus;
        const float x = r.x + 56, rx = r.x + r.w - 56, mid = y + kRowH / 2;
        std::string title, meta, mark;    /* mark: before the meta line, in a colour of its own */
        std::string at_right;             /* how it stands, on the right */
        const char *press = nullptr;      /* what ✕ does with it */
        uint32_t meta_color = f ? kText2 : kText3, right_color = kText3;
        if (on_found) {
            const indexers::Row &row = found->rows[i];
            title = row.title;
            if (row.instant)
                mark = T("Umiddelbart");
            meta = joined({row.size, row.seeders < 0 ? std::string() : TN(row.seeders, "%d deler", "%d delere"), row.indexer, row.age});
            if (row.state == "sent") {
                at_right = T("Sendt");
                right_color = kGood;
            } else if (row.state == "sending" || sending.count(row.n)) {
                at_right = T("Sender \xE2\x80\xA6");
            } else {
                press = T("Send");
            }
        } else {
            const indexers::Sent &it = m_lately->items[i];
            char ago[96];
            std::snprintf(ago, sizeof ago, T("for %s siden"), it.ago.c_str());
            title = it.title;
            mark = it.state;
            meta = joined({it.ago.empty() ? "" : ago, it.category});
            if (library.count(it.open)) {
                press = T("Åpne");
                at_right = T("I biblioteket");
                right_color = kGood;
            }
        }
        const uint32_t mark_color = on_found ? kInstant
                                    : m_lately->items[i].role == "ok"  ? kGood
                                    : m_lately->items[i].role == "bad" ? kBad
                                                                       : kText2;
        float taken = 0;
        if (f && press) {
            taken = pad_hint_width(PadButton::Cross, press, 28);
            draw_pad_hint(rx - taken, mid, PadButton::Cross, press, 28, a);
        } else if (!at_right.empty()) {
            taken = gfx::text(rx, mid + 8, at_right, {gfx::SemiBold, 22, 260}, alpha(right_color, a), 2);
        }
        const float tw = rx - x - (taken > 0 ? taken + 36 : 0);
        marquee_text(x, y + 39, title, {f ? gfx::Bold : gfx::SemiBold, 25, tw}, alpha(kText, a), f);
        float mx = x;
        if (!mark.empty()) {
            mx += gfx::text(mx, y + 71, mark, {gfx::SemiBold, 20, tw * 0.6f}, alpha(mark_color, a));
            if (!meta.empty())
                mx += gfx::text(mx, y + 71, "  \xC2\xB7  ", {gfx::Medium, 20}, alpha(kText3, a));
        }
        gfx::text(mx, y + 71, meta, {gfx::Medium, 20, std::max(40.f, x + tw - mx)}, alpha(meta_color, a));
    }
    gfx::pop_scissor();
    if (!middle.empty())
        gfx::text(r.x + r.w / 2, list_y + kListH / 2 - 10, middle, {gfx::SemiBold, 28, r.w - 240, 3, 40}, alpha(kText2, a), 1);

    /* What the buttons do. */
    std::vector<PadHint> hints;
    if (try_again && !count)
        hints.push_back({PadButton::Cross, T("Prøv igjen")});
    if (on_found) {
        if (m_order < (int)m_state.sorts.size() && m_state.sorts.size() > 1)
            hints.push_back({PadButton::Square, indexer_order_name(m_state.sorts[m_order])});
        if (m_kind < (int)m_state.kinds.size() && m_state.kinds.size() > 1)
            hints.push_back({PadButton::Triangle, indexer_kind_name(m_state.kinds[m_kind])});
        if (!m_state.categories.empty())
            hints.push_back({PadButton::Options, m_category == 0 || m_category > (int)m_state.categories.size()
                                                     ? std::string(T("Blir i skyen"))
                                                     : T("Også til serveren: ") + m_state.categories[m_category - 1]});
        hints.push_back({PadButton::R1, T("Sendt i det siste")});
    } else if (!m_title.empty()) {
        hints.push_back({PadButton::L1, T("Treff")});
    }
    hints.push_back({PadButton::Circle, T("Lukk")});
    draw_pad_hints(left, r.y + r.h - 44, hints, 0, 26, a);
}

} // namespace ui
