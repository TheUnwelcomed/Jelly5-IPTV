/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_FRESH_V1: when the library is asked for again (app/fresh.h), and what of the
 * server's messages counts as a change to it (app/remote.cpp, built with a socket that says
 * what the test wants).
 */
#include "app/fresh.h"
#include "app/remote.h"
#include "app/syncplay.h"
#include "jf/jf_ws.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <string>
#include <unistd.h>

static int s_failed;
#define CHECK(x) \
    do { \
        if (!(x)) { \
            std::printf("FAIL line %d: %s\n", __LINE__, #x); \
            s_failed++; \
        } \
    } while (0)

/* --- the socket, and what else remote.cpp needs --------------------------------------------- */

static std::mutex s_lock;
static std::deque<std::string> s_says;   /* "" closes it */
static std::atomic<int> s_opened{0};

namespace jf {
bool WebSocket::open(const std::string &, const std::vector<std::string> &, std::string *)
{
    s_opened++;
    return true;
}
bool WebSocket::send_text(const std::string &) { return true; }
int WebSocket::recv(std::string *out, int)
{
    {
        std::lock_guard<std::mutex> g(s_lock);
        if (!s_says.empty()) {
            *out = s_says.front();
            s_says.pop_front();
            return out->empty() ? -1 : 1;
        }
    }
    usleep(1000);
    return 0;
}
void WebSocket::close() {}
std::string Client::socket_url() const { return ""; }
std::string Client::auth_header() const { return ""; }
bool Client::post_capabilities() { return true; }
} // namespace jf
namespace syncplay {
void on_group_update(const cJSON *) {}
void on_command(const cJSON *) {}
} // namespace syncplay
extern "C" void evo_bt(const char *, ...) {}

static void says(const std::string &m)
{
    {
        std::lock_guard<std::mutex> g(s_lock);
        s_says.push_back(m);
    }
    for (int i = 0; i < 2000; i++) {
        usleep(1000);
        std::lock_guard<std::mutex> g(s_lock);
        if (s_says.empty())
            break;
    }
    usleep(5000);
}

static void messages()
{
    std::atomic<bool> on{true};
    remote::start(reinterpret_cast<jf::Client *>(0x1000), [&on] { return on.load(); });   /* (never looked into here) */
    const auto count = [] { return remote::library_changes(); };
    says("{\"MessageType\":\"KeepAlive\"}");
    CHECK(count() == 0);
    says("{\"MessageType\":\"LibraryChanged\",\"Data\":{\"FoldersAddedTo\":[],\"FoldersRemovedFrom\":[],\"ItemsAdded\":[\"a\",\"b\"],"
         "\"ItemsRemoved\":[],\"ItemsUpdated\":[],\"CollectionFolders\":[\"c\"],\"IsEmpty\":false}}");
    CHECK(count() == 1);
    says("{\"MessageType\":\"LibraryChanged\",\"Data\":{\"ItemsRemoved\":[\"a\"]}}");
    CHECK(count() == 2);
    says("{\"MessageType\":\"LibraryChanged\",\"Data\":{\"ItemsAdded\":[],\"ItemsRemoved\":[],\"ItemsUpdated\":[],\"IsEmpty\":true}}");
    CHECK(count() == 2);
    says("{\"MessageType\":\"LibraryChanged\"}");
    says("{\"MessageType\":\"LibraryChanged\",\"Data\":\"x\"}");
    says("{\"MessageType\":\"LibraryChanged\",\"Data\":{\"ItemsAdded\":7}}");
    CHECK(count() == 2);
    says("{\"MessageType\":\"UserDataChanged\",\"Data\":{\"UserDataList\":[{\"ItemId\":\"a\"}]}}");
    CHECK(count() == 2);
    says("");   /* it closes, and opens again: something may have been missed */
    for (int i = 0; i < 2000 && s_opened < 2; i++)
        usleep(1000);
    usleep(20 * 1000);
    CHECK(s_opened == 2 && count() == 3);
    remote::Command c;
    CHECK(!remote::take(&c));   /* none of it is a command */
    on = false;
    usleep(20 * 1000);
}

/* --- when ----------------------------------------------------------------------------------- */

static void when()
{
    const time_t day = 1800000000;
    fresh::Clock c;
    c.start(100, 5);
    const auto wall = [&](double now) { return day + (time_t)(now - 100); };
    CHECK(!c.ask(101, wall(101), 5, 0, true));                      /* nothing yet: still loading */
    CHECK(!c.ask(200, wall(200), 5, wall(103), true));              /* fresh, and nobody said anything */

    /* The server says so three times in a row: once, a little later. */
    CHECK(!c.ask(210, wall(210), 6, wall(103), true));
    CHECK(!c.ask(211, wall(211), 8, wall(103), true));
    CHECK(c.ask(212.1, wall(212), 8, wall(103), true));
    CHECK(c.take_changed());
    CHECK(!c.take_changed());
    CHECK(!c.ask(213, wall(213), 8, wall(213), true));

    /* Again at once: not before the time between two. */
    CHECK(!c.ask(214, wall(214), 9, wall(213), true));
    CHECK(!c.ask(226, wall(226), 9, wall(213), true));
    CHECK(c.ask(227.2, wall(227), 9, wall(213), true));
    CHECK(c.take_changed());

    /* While nobody looks it waits, and comes at once afterwards. */
    CHECK(!c.ask(300, wall(300), 10, wall(228), false));
    CHECK(!c.ask(9000, wall(9000), 10, wall(228), false));
    CHECK(c.ask(9001, wall(9001), 10, wall(228), true));
    CHECK(c.take_changed());

    /* Nobody says anything: after five minutes on the screen; if it does not come, each minute. */
    CHECK(!c.ask(9200, wall(9200), 10, wall(9001), true));
    CHECK(c.ask(9302, wall(9302), 10, wall(9001), true));
    CHECK(!c.take_changed());
    CHECK(!c.ask(9340, wall(9340), 10, wall(9001), true));
    CHECK(c.ask(9363, wall(9363), 10, wall(9001), true));

    /* The console slept: the wall clock went on, the other did not. */
    CHECK(!c.ask(9500, day + 20000, 10, day + 19990, true));
    CHECK(c.ask(9501, day + 60000, 10, day + 19990, true));
    /* The clock was set back. */
    CHECK(c.ask(9600, day - 500000, 10, day + 60001, true));

    /* A tab opened onto rows more than a minute old: at once; onto newer ones: not. */
    c.start(10000, 10);
    c.tab_opened(10050, wall(10050), wall(10001));
    CHECK(!c.ask(10051, wall(10051), 10, wall(10001), true));
    c.tab_opened(10070, wall(10070), wall(10001));
    CHECK(c.ask(10070, wall(10070), 10, wall(10001), true));
    c.tab_opened(10075, wall(10075), 0);
    CHECK(!c.ask(10095, wall(10095), 10, wall(10071), true));

    /* It did not come: once more a minute later, or sooner when there is a reason to. */
    c.again(10096);
    CHECK(!c.ask(10120, wall(10120), 10, wall(10071), true));
    CHECK(!c.ask(10155, wall(10155), 10, wall(10071), true));
    CHECK(c.ask(10156.5, wall(10156), 10, wall(10071), true));
    c.again(10157);
    c.tab_opened(10180, wall(10180), wall(10071));
    CHECK(c.ask(10180, wall(10180), 10, wall(10071), true));
    CHECK(!c.ask(10230, wall(10230), 10, wall(10181), true));

    /* Another account: what was said to the last one is not its. */
    c.start(11000, 42);
    CHECK(!c.ask(11100, wall(11100), 42, wall(11001), true));
}

int main()
{
    when();
    messages();
    if (!s_failed)
        std::puts("fresh: ok");
    return s_failed ? 1 : 0;
}
