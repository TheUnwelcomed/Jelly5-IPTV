/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Host test of JELLY5_MANYCONN_V2's reader (evo_range_io.c) against rangeio_server.py,
 * a server a round trip away whose connections carry one window each, and which can
 * misbehave: every byte is checked against its place in the file, in order and after
 * seeks, over http and https.
 *
 *   rangeio-test make FILE BYTES      writes the test file
 *   rangeio-test run BYTES HTTP_PORT HTTPS_PORT
 */
#include "evo_range_io.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int failures;

#define CHECK(cond, ...)                              \
    do {                                              \
        if (!(cond)) {                                \
            printf("FAIL (line %d): ", __LINE__);     \
            printf(__VA_ARGS__);                      \
            printf("\n");                             \
            failures++;                               \
        }                                             \
    } while (0)

/* A check of how long something took: on a host that is busy with other things
 * (LOOSE_TIMES set, as scripts/check.sh does) it is only said. */
#define CHECK_TIME(cond, ...)                         \
    do {                                              \
        if (!(cond) && getenv("LOOSE_TIMES")) {       \
            printf("slow here (line %d): ", __LINE__);\
            printf(__VA_ARGS__);                      \
            printf("\n");                             \
        } else {                                      \
            CHECK(cond, __VA_ARGS__);                 \
        }                                             \
    } while (0)

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* The file: each 8 bytes a hash of their place, so that a byte from anywhere else shows. */
static uint64_t word_at(int64_t i)
{
    uint64_t z = (uint64_t)i * 0x9e3779b97f4a7c15ull + 0x1234567;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

static uint8_t byte_at(int64_t at) { return (uint8_t)(word_at(at >> 3) >> ((at & 7) * 8)); }

/* The first byte that is not the file's, or -1. */
static int wrong_at(const uint8_t *p, int64_t at, int n)
{
    for (int i = 0; i < n; i++)
        if (p[i] != byte_at(at + i))
            return i;
    return -1;
}

static int make(const char *path, int64_t bytes)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return 1;
    static uint64_t block[8192];
    for (int64_t at = 0; at < bytes; at += (int64_t)sizeof block) {
        for (int i = 0; i < 8192; i++)
            block[i] = word_at(at / 8 + i);
        const size_t n = bytes - at < (int64_t)sizeof block ? (size_t)(bytes - at) : sizeof block;
        if (fwrite(block, 1, n, f) != n)
            return 1;
    }
    return fclose(f) != 0;
}

/* --- the pure parts --------------------------------------------------------------- */

static void test_urls(void)
{
    evo_range_target t;
    CHECK(evo_range_parse_url("https://media.example.org/jellyfin/Videos/a1/stream?static=true&ApiKey=x", &t) == 0 &&
              t.tls == 1 && !strcmp(t.host, "media.example.org") && !strcmp(t.port, "443") &&
              !strcmp(t.path, "/jellyfin/Videos/a1/stream?static=true&ApiKey=x"), "an https URL");
    CHECK(evo_range_parse_url("http://192.168.1.4:8096/Videos/1/stream?static=true#t=3", &t) == 0 && t.tls == 0 &&
              !strcmp(t.host, "192.168.1.4") && !strcmp(t.port, "8096") && !strcmp(t.path, "/Videos/1/stream?static=true"),
          "http, a port, and no fragment");
    CHECK(evo_range_parse_url("HTTP://a?x=1", &t) == 0 && !strcmp(t.path, "/?x=1") && !strcmp(t.port, "80"), "a query and no path");
    CHECK(evo_range_parse_url("http://a", &t) == 0 && !strcmp(t.path, "/"), "no path at all");
    CHECK(evo_range_parse_url("http://[fd00::1]:8096/x", &t) == 0 && !strcmp(t.host, "fd00::1") && !strcmp(t.port, "8096"), "IPv6 with a port");
    CHECK(evo_range_parse_url("http://[fd00::1]/x", &t) == 0 && !strcmp(t.port, "80"), "IPv6 without");
    const char *bad[] = {NULL, "", "ftp://a/x", "http://", "http:///x", "https://user:pw@a/x", "http://a:80a/x", "http://a:1234567890/x",
                         "http://fd00::1/x", "http://[fd00::1/x", "http://[fd00::1]x/", "http://a/x y", "http://a/x\r\nHost: b", "http://a b/x"};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
        CHECK(evo_range_parse_url(bad[i], &t) != 0, "not taken: %s", bad[i] ? bad[i] : "(null)");
    static char longest[6000];
    memset(longest, 'a', sizeof longest - 1);
    memcpy(longest, "http://a/", 9);
    CHECK(evo_range_parse_url(longest, &t) != 0, "a path longer than there is room for");
}

static int head_of(const char *s, evo_range_head *h) { return evo_range_parse_head(s, (int)strlen(s), h); }

static void test_heads(void)
{
    evo_range_head h;
    CHECK(head_of("HTTP/1.1 206 Partial Content\r\nServer: nginx\r\nContent-Length: 1000\r\n"
                  "Content-Range: bytes 2000-2999/90000000000\r\nConnection: keep-alive\r\n\r\n", &h) == 0 &&
              h.status == 206 && h.length == 1000 && h.from == 2000 && h.to == 2999 && h.total == 90000000000ll &&
              !h.close && !h.chunked, "a 206");
    CHECK(head_of("HTTP/1.1 206 Partial Content\r\ncontent-range:bytes 0-9/*\r\nCONNECTION: Close\r\n\r\n", &h) == 0 &&
              h.from == 0 && h.to == 9 && h.total == -1 && h.length == -1 && h.close, "lower case, a total not told, close");
    CHECK(head_of("HTTP/1.0 200 OK\r\n\r\n", &h) == 0 && h.status == 200 && h.close, "HTTP/1.0 closes");
    CHECK(head_of("HTTP/1.0 200 OK\r\nConnection: keep-alive\r\n\r\n", &h) == 0 && !h.close, "...unless it says it does not");
    CHECK(head_of("HTTP/1.1 200\r\nTransfer-Encoding: gzip, chunked\r\n\r\n", &h) == 0 && h.chunked, "chunked, and no reason given");
    CHECK(head_of("HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */500\r\n\r\n", &h) == 0 && h.from == -1 && h.total == 500, "a 416");
    CHECK(head_of("HTTP/1.1 206 X\nContent-Length: 7\n\n", &h) == 0 && h.length == 7, "line feeds alone");
    CHECK(head_of("HTTP/1.1 206 X\r\nContent-Length: 99999999999999999999999\r\n\r\n", &h) == 0 && h.length == -1, "a length no file has");
    const char *bad[] = {"", "HTTP/1.1 206", "HTTP/1.1 206 Partial Content\r\n", "HTTP/1.1 2x6 No\r\n\r\n", "ICY 200 OK\r\n\r\n",
                         "HTTP/1.1 206 X\r\nContent-Length: 7\r\n", "<html>\r\n\r\n                     "};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
        CHECK(head_of(bad[i], &h) != 0, "no whole head: %s", bad[i]);
}

static void test_rules(void)
{
    CHECK(evo_range_first_conns(0) == 2 && evo_range_first_conns(10000000) == 2 && evo_range_first_conns(18000000) == 2, "two at least");
    CHECK(evo_range_first_conns(40000000) == 5 && evo_range_first_conns(50600000) == 6, "more for a file that needs more");
    CHECK(evo_range_first_conns(150000000) == EVO_RANGE_CONNS && evo_range_first_conns(1000000000) == EVO_RANGE_CONNS, "and no more than there may be");
    CHECK(evo_range_piece_bytes(0, 1) == EVO_RANGE_PIECE_FIRST && evo_range_piece_bytes(0, 0) == EVO_RANGE_PIECE_FIRST, "the first: 512 KB");
    CHECK(evo_range_piece_bytes(1e6, 0) == 2000000 && evo_range_piece_bytes(1e6, 1) == 700000, "8 Mbit/s: two seconds of it, less in a hurry");
    CHECK(evo_range_piece_bytes(1e9, 0) == EVO_RANGE_PIECE_MAX, "a fast line: 4 MB");
    CHECK(evo_range_piece_bytes(2e5, 0) == 400000, "a slow one: less");
    CHECK(evo_range_piece_bytes(1000, 0) == EVO_RANGE_PIECE_MIN, "a very slow one: 256 KB");
}

/* --- against the server ------------------------------------------------------------ */

static int64_t file_bytes;
static int http_port, https_port;

/* What the server counted since the last time: requests, connections, the most at once. */
static void server_counts(int *requests, int *connections, int *most)
{
    *requests = *connections = *most = -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)http_port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    char b[1024];
    int n = 0;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 && send(fd, "GET /stats HTTP/1.1\r\nHost: a\r\n\r\n", 32, 0) == 32) {
        ssize_t k;
        while (n < (int)sizeof b - 1 && (k = recv(fd, b + n, sizeof b - 1 - (size_t)n, 0)) > 0) {
            n += (int)k;
            b[n] = 0;
            const char *body = strstr(b, "\r\n\r\n");
            if (body && strchr(body + 4, '\n')) {
                sscanf(body + 4, "%d %d %d", requests, connections, most);
                break;
            }
        }
    }
    close(fd);
}

static int never(void *o) { (void)o; return 0; }
static int after(void *o) { return now_s() > *(double *)o; }

static int64_t window;   /* what the readers may hold, 0 as much as they like */
static int hungry;       /* 1: their player has nothing left */
static int is_hungry(void *o) { (void)o; return hungry; }

static evo_range_io *open_at(int tls, const char *path, int64_t bitrate, int64_t pos, int (*stop)(void *), void *opaque)
{
    char url[256];
    snprintf(url, sizeof url, "%s://127.0.0.1:%d/%s", tls ? "https" : "http", tls ? https_port : http_port, path);
    const evo_range_config c = {url, "X-Test: 1\r\n", "Jelly5 host test", file_bytes, bitrate, window, stop ? stop : never, is_hungry, opaque, 0};
    return evo_range_open(&c, pos);
}

/* Reads from the reader's place `at` on, `want` bytes or to the end, checking each.
 * -> how many came right; *rc the last call's answer. */
static int64_t read_on(evo_range_io *r, int64_t at, int64_t want, int *rc)
{
    static uint8_t b[300000];
    int64_t got = 0;
    unsigned seed = (unsigned)at + 7;
    while (got < want) {
        seed = seed * 1103515245u + 12345u;
        int64_t n = 1 + (seed >> 8) % (sizeof b);
        if (n > want - got)
            n = want - got;
        *rc = evo_range_read(r, b, (int)n);
        if (*rc <= 0)
            break;
        const int bad = wrong_at(b, at + got, *rc);
        if (bad >= 0) {
            CHECK(0, "byte %lld is another's", (long long)(at + got + bad));
            return got;
        }
        got += *rc;
    }
    return got;
}

static double whole_file(int tls, const char *path, int64_t bitrate)
{
    const double began = now_s();
    evo_range_io *r = open_at(tls, path, bitrate, 0, NULL, NULL);
    CHECK(r != NULL, "%s: opens", path);
    if (!r)
        return 0;
    int rc = 1;
    const int64_t got = read_on(r, 0, file_bytes, &rc);
    CHECK(got == file_bytes, "%s%s: %lld of %lld bytes, then %d (%s)", tls ? "https " : "", path, (long long)got,
          (long long)file_bytes, rc, evo_range_why(r));
    uint8_t b;
    CHECK(evo_range_read(r, &b, 1) == EVO_RANGE_END, "%s: the end is the end", path);
    const double took = now_s() - began;
    evo_range_close(r);
    return took;
}

static void test_speed(void)
{
    /* 32 Mbit/s a connection: 20 ms and 80000 bytes a round trip (a server 128 ms away and
     * the console's 512 KB, in a sixth of the time) */
    int q, c, most;
    server_counts(&q, &c, &most);
    const double took = whole_file(0, "ok?rtt=20&win=80000", 80000000);
    server_counts(&q, &c, &most);
    c--;   /* the one that asked for the counts */
    const double mbit = (double)file_bytes * 8 / took / 1e6;
    printf("  %.0f MB over connections of 32 Mbit/s: %.1f s, %.0f Mbit/s, %d requests, %d connections, %d at once\n",
           (double)file_bytes / 1e6, took, mbit, q, c, most);
    CHECK_TIME(mbit > 3.0 * 32, "three times what one connection carries, at least (%.0f Mbit/s)", mbit);
    CHECK(most <= EVO_RANGE_CONNS && c <= EVO_RANGE_CONNS, "no more connections than there may be, each kept (%d, %d at once)", c, most);
    const double tls = whole_file(1, "ok?rtt=20&win=80000", 80000000);
    printf("  the same over https: %.1f s, %.0f Mbit/s\n", tls, (double)file_bytes * 8 / tls / 1e6);
    CHECK_TIME((double)file_bytes * 8 / tls / 1e6 > 3.0 * 32, "https: the same");
    const double fast = whole_file(0, "ok", 400000000);
    printf("  a server next door: %.2f s\n", fast);
}

static void test_misbehaving(void)
{
    whole_file(0, "close?rtt=2", 80000000);
    whole_file(1, "close?rtt=2", 80000000);
    whole_file(0, "cut?rtt=2", 80000000);
    whole_file(1, "cut?rtt=2", 80000000);
    whole_file(0, "pieces?rtt=2", 80000000);
    whole_file(0, "short?rtt=2", 80000000);
    whole_file(0, "busy?rtt=2", 80000000);
    whole_file(0, "stall?rtt=2", 80000000);
    double t = whole_file(0, "away?rtt=2&win=400000", 80000000);
    CHECK(t > 2.0, "/away was away (%.1f s)", t);
}

static void test_refusals(void)
{
    const char *path[] = {"norange", "other", "gone?rtt=2"};
    for (int i = 0; i < 3; i++) {
        evo_range_io *r = open_at(0, path[i], 80000000, 0, NULL, NULL);
        CHECK(r != NULL, "%s: opens", path[i]);
        if (!r)
            continue;
        int rc = 1;
        const double began = now_s();
        const int64_t got = read_on(r, 0, file_bytes, &rc);
        CHECK(rc == EVO_RANGE_FAILED && got < file_bytes, "%s: fails, after %lld bytes (%d)", path[i], (long long)got, rc);
        CHECK_TIME(now_s() - began < 3.0, "%s: soon", path[i]);
        CHECK(strstr(evo_range_why(r), i == 0 ? "answered 200" : i == 1 ? "another part" : "answered 404") != NULL, "%s: says why (%s)",
              path[i], evo_range_why(r));
        CHECK(strstr(evo_range_why(r), "127.0.0.1") == NULL, "%s: and not where", path[i]);
        evo_range_close(r);
    }
    evo_range_io *r;
    evo_range_config c = {"http://127.0.0.1:1/x", NULL, NULL, file_bytes, 50000000, 0, never, NULL, NULL, 0};
    CHECK(evo_range_open(&c, file_bytes) == NULL && evo_range_open(&c, -1) == NULL, "no place outside the file");
    c.url = "http://no-such-host.invalid/x";
    CHECK(evo_range_open(&c, 0) == NULL, "a name nobody knows");
    c.url = "ftp://127.0.0.1/x";
    CHECK(evo_range_open(&c, 0) == NULL, "not http");
    /* nobody there: it keeps trying until it is told to stop */
    c.url = "http://127.0.0.1:1/x";
    double until = now_s() + 0.7;
    c.stop = after;
    c.opaque = &until;
    r = evo_range_open(&c, 0);
    CHECK(r != NULL, "nobody there: opens");
    if (r) {
        uint8_t b;
        CHECK(evo_range_read(r, &b, 1) == EVO_RANGE_STOPPED, "a stop ends the wait");
        CHECK_TIME(now_s() - until < 0.1, "...at once (%.2f s)", now_s() - until);
        const double t = now_s();
        evo_range_close(r);
        CHECK_TIME(now_s() - t < 0.3, "and closing takes no time (%.2f s)", now_s() - t);
    }
}

static void test_seeks(int tls)
{
    evo_range_io *r = open_at(tls, "ok?rtt=5&win=200000", 80000000, 3000000, NULL, NULL);
    CHECK(r != NULL, "seeks: opens");
    if (!r)
        return;
    int rc = 1;
    int64_t at = 3000000;
    unsigned seed = 42;
    CHECK(read_on(r, at, 2000000, &rc) == 2000000, "from the middle on");
    at += 2000000;
    for (int i = 0; i < 60; i++) {
        seed = seed * 1103515245u + 12345u;
        const unsigned x = seed >> 8;
        int64_t to;
        switch (x % 6) {
        case 0: to = at - (x >> 4) % 400000; break;            /* back a little */
        case 1: to = at + (x >> 4) % 3000000; break;           /* on a little */
        case 2: to = at - (x >> 4) % 6000000; break;           /* back a chunk or more */
        case 3: to = file_bytes - 1 - (x >> 4) % 500000; break;   /* near the end, as a Matroska's index */
        case 4: to = at + (x >> 4) % 20000000; break;          /* far on */
        default: to = ((int64_t)x * 7919) % file_bytes; break; /* anywhere */
        }
        if (to < 0) to = 0;
        if (to > file_bytes) to = file_bytes;
        evo_range_seek(r, to);
        at = to;
        seed = seed * 1103515245u + 12345u;
        int64_t n = 1 + (seed >> 8) % 1500000;
        if (n > file_bytes - at)
            n = file_bytes - at;
        const int64_t got = read_on(r, at, n, &rc);
        CHECK(got == n, "seek %d to %lld: %lld of %lld (%d, %s)", i, (long long)to, (long long)got, (long long)n, rc, evo_range_why(r));
        if (got != n)
            break;
        at += got;
    }
    evo_range_seek(r, file_bytes);
    uint8_t b;
    CHECK(evo_range_read(r, &b, 1) == EVO_RANGE_END, "a seek to the end");
    evo_range_seek(r, file_bytes - 1);
    CHECK(evo_range_read(r, &b, 1) == 1 && b == byte_at(file_bytes - 1), "and back to its last byte");
    evo_range_close(r);
}

/* A place that is held costs nothing to go back to. */
static void test_window(void)
{
    int q, c, most, rc = 1;
    evo_range_io *r = open_at(0, "ok?rtt=20&win=80000", 80000000, 0, NULL, NULL);
    if (!r)
        return;
    CHECK(read_on(r, 0, 5000000, &rc) == 5000000, "window: reads");
    usleep(300 * 1000);   /* what is on its way arrives */
    server_counts(&q, &c, &most);
    evo_range_seek(r, 4900000);
    const double t = now_s();
    CHECK(read_on(r, 4900000, 100000, &rc) == 100000, "a step back is read");
    CHECK_TIME(now_s() - t < 0.05, "...at once (%.3f s)", now_s() - t);
    server_counts(&q, &c, &most);
    CHECK(c == 1, "...and makes no connection (%d with this one)", c);
    int busy, conns;
    int64_t received;
    evo_range_stats(r, &busy, &conns, &received);
    CHECK(conns >= 2 && conns <= EVO_RANGE_CONNS && received >= 5000000, "the panel's numbers (%d connections, %lld bytes)", conns, (long long)received);
    evo_range_close(r);
}

/* The reader reads elsewhere meanwhile, faster than they do: they keep ahead of it, and
 * going back into what they left out works too. */
static void test_follow(void)
{
    int rc = 1, held = 0;
    evo_range_io *r = open_at(0, "ok?rtt=30&win=60000", 80000000, 1000000, NULL, NULL);
    if (!r)
        return;
    int64_t pos = 0;
    double began = now_s(), t;
    CHECK(evo_range_follow(r, 0) == 0, "follow: before their place: nothing there");
    while ((t = now_s() - began) < 6.0) {   /* 6 MB/s: three times what a connection brings */
        pos = (int64_t)(t * 6e6);
        held = evo_range_follow(r, pos);
        if (held < 0 || (t > 1.5 && held >= 262144))
            break;
        usleep(3000);
    }
    CHECK(held >= 262144, "follow: they get ahead of a reader at 6 MB/s (%d bytes at %lld after %.1f s)", held, (long long)pos, t);
    evo_range_seek(r, pos);
    CHECK(read_on(r, pos, 6000000, &rc) == 6000000, "follow: and it goes on with theirs");
    evo_range_seek(r, 1200000);   /* back to the start, over what they left out */
    CHECK(read_on(r, 1200000, 12000000, &rc) == 12000000, "follow: back, and through the gap");
    evo_range_close(r);
}

/* A file that needs less than one connection brings more than enough of is read over two,
 * and one the reader waits for gets more. */
static void test_widens(void)
{
    int q, c, most;
    server_counts(&q, &c, &most);
    evo_range_io *r = open_at(0, "ok?rtt=40&win=60000", 30000000, 0, NULL, NULL);   /* 12 Mbit/s a connection */
    if (!r)
        return;
    int rc = 1, conns0, conns1;
    evo_range_stats(r, NULL, &conns0, NULL);
    const double began = now_s();
    int64_t at = 0;
    while (now_s() - began < 6.5 && at < file_bytes)
        at += read_on(r, at, 200000, &rc);
    evo_range_stats(r, NULL, &conns1, NULL);
    CHECK(conns0 == 4, "four to begin with (%d)", conns0);
    CHECK_TIME(conns1 > conns0, "connections of 12 Mbit/s for a file of 30: %d, then %d", conns0, conns1);
    evo_range_close(r);
}

/* One connection in four brings next to nothing: what it holds up is taken from it. */
static void test_lame(void)
{
    int q, c, most, rc = 1;
    server_counts(&q, &c, &most);
    hungry = 1;
    evo_range_io *r = open_at(0, "lame?rtt=20&win=80000", 80000000, 0, NULL, NULL);
    if (!r)
        return;
    double began = now_s(), longest = 0;
    int64_t at = 0;
    while (at < file_bytes) {   /* (the longest the reader stands still at one place) */
        const double t = now_s();
        const int64_t n = read_on(r, at, 100000, &rc);
        if (now_s() - t > longest)
            longest = now_s() - t;
        at += n;
        if (n <= 0)
            break;
    }
    const double took = now_s() - began;
    evo_range_counts k;
    evo_range_numbers(r, &k);
    CHECK(at == file_bytes, "lame: %lld of %lld bytes (%d, %s)", (long long)at, (long long)file_bytes, rc, evo_range_why(r));
    printf("  one connection in four lame: %.1f s, %.0f Mbit/s, still for %.1f s at most, %d pieces taken over\n", took,
           (double)file_bytes * 8 / took / 1e6, longest, k.taken_over);
    CHECK(k.taken_over > 0, "lame: something is taken over");
    CHECK_TIME(took < 6.0 && longest < 4.0, "lame: the others make up for it (%.1f s, %.1f s still)", took, longest);
    CHECK(k.conns >= 6 && k.conns <= EVO_RANGE_CONNS && k.window == EVO_RANGE_WINDOW && k.rtt_ms >= 0 && k.mbps > 10 && k.waited > 0,
          "the log's numbers (%d, %lld, %d, %.0f, %.2f)", k.conns, (long long)k.window, k.rtt_ms, k.mbps, k.waited);
    evo_range_close(r);
    hungry = 0;
}

/* Servers that do not take a request before the last answer's end: found out, and asked one at a time. */
static void test_unqueued(void)
{
    double t = whole_file(0, "hasty?rtt=10&win=80000", 80000000);
    printf("  a server that hangs up on a queued request: %.1f s\n", t);
    CHECK_TIME(t < 8.0, "hasty: %.1f s", t);
    t = whole_file(0, "deaf?rtt=10&win=80000", 80000000);
    printf("  a server that loses it: %.1f s\n", t);
    CHECK_TIME(t < 14.0, "deaf: found out after one wait of 5 s (%.1f s)", t);
}

/* A small window and a reader that takes its time: never more than there is room for, and
 * every byte in its place, round and round the window. */
static void test_small_window(void)
{
    window = 13 << 20;
    evo_range_io *r = open_at(0, "ok", 80000000, 0, NULL, NULL);
    window = 0;
    CHECK(r != NULL, "a small window: opens");
    if (!r)
        return;
    int rc = 1;
    int64_t at = 0, most = 0;
    unsigned seed = 5;
    while (at < file_bytes) {
        seed = seed * 1103515245u + 12345u;
        const int64_t n = read_on(r, at, 1 + (seed >> 8) % 3000000, &rc);
        if (n <= 0)
            break;
        at += n;
        if ((seed >> 5) % 3 == 0)
            usleep((seed >> 9) % 60000);
        evo_range_counts k;
        evo_range_numbers(r, &k);
        CHECK(k.window == 13 << 20 && k.ahead <= k.window, "%lld bytes ahead in a window of %lld", (long long)k.ahead, (long long)k.window);
        most = k.ahead > most ? k.ahead : most;
        if ((seed >> 7) % 5 == 0 && at > 3000000) {   /* back a little, as a demuxer goes */
            at -= (seed >> 11) % 3000000;
            evo_range_seek(r, at);
        }
    }
    CHECK(at == file_bytes, "a small window: %lld of %lld bytes (%d, %s)", (long long)at, (long long)file_bytes, rc, evo_range_why(r));
    CHECK(most > 4 << 20, "a small window: it is made use of (%lld)", (long long)most);
    evo_range_close(r);
}

/* Closed at any moment, with everything under way. */
static void test_closes(void)
{
    double longest = 0;
    for (int i = 0; i < 25; i++) {
        evo_range_io *r = open_at(i & 1, i % 3 ? "ok?rtt=30&win=100000" : "stall?rtt=2", 80000000, (int64_t)i * 700000, NULL, NULL);
        if (!r) {
            CHECK(0, "closes: opens");
            continue;
        }
        usleep((useconds_t)(i * 9000));
        const double t = now_s();
        evo_range_close(r);
        if (now_s() - t > longest)
            longest = now_s() - t;
    }
    CHECK_TIME(longest < 0.3, "the longest close took %.2f s", longest);
}

/* A reader that only looks about (evo_range_limit): little is fetched ahead of it, a jump is
 * answered by a connection that is there already, and lifted, the whole window fills. */
static void test_limit(void)
{
    const int64_t limit = 300000, some = limit + 2 * EVO_RANGE_PIECE_PEEK;
    evo_range_io *r = open_at(1, "ok?rtt=30", 200000000, 0, NULL, NULL);
    if (!r)
        return;
    evo_range_limit(r, limit);
    usleep(600 * 1000);
    int conns;
    int64_t had = 0;
    evo_range_stats(r, NULL, &conns, &had);
    /* (a connection may have begun on a whole piece before the limit was set) */
    const int64_t before = had;
    evo_range_seek(r, file_bytes / 2);
    int rc = 1;
    double t = now_s();
    CHECK(read_on(r, file_bytes / 2, 1000, &rc) == 1000, "limited: reads after a jump");
    const double jump = now_s() - t;
    CHECK_TIME(jump < 0.075, "...a round trip later, not four (%.0f ms)", jump * 1000);
    usleep(500 * 1000);
    evo_range_stats(r, NULL, NULL, &had);
    CHECK(had - before <= some, "limited: %lld bytes came for a reader that took 1000", (long long)(had - before));
    int64_t at = file_bytes / 2 + 1000;
    at += read_on(r, at, 3000000, &rc);
    CHECK(at == file_bytes / 2 + 3001000, "limited: reads on in order");
    evo_range_limit(r, 0);
    usleep(1500 * 1000);
    evo_range_counts k;
    read_on(r, at, 1, &rc);
    evo_range_numbers(r, &k);
    CHECK(k.ahead > 4 * limit, "the limit gone: %lld bytes ahead", (long long)k.ahead);
    evo_range_close(r);
    /* and the whole file under a limit all the way */
    r = open_at(0, "ok?rtt=2", 200000000, 0, NULL, NULL);
    if (!r)
        return;
    evo_range_limit(r, 200000);
    CHECK(read_on(r, 0, file_bytes, &rc) == file_bytes, "limited: the whole file");
    evo_range_close(r);
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "make"))
        return make(argv[2], atoll(argv[3]));
    if (argc != 5 || strcmp(argv[1], "run"))
        return 2;
    setvbuf(stdout, NULL, _IOLBF, 0);
    file_bytes = atoll(argv[2]);
    http_port = atoi(argv[3]);
    https_port = atoi(argv[4]);
    test_urls();
    test_heads();
    test_rules();
    test_speed();
    test_seeks(0);
    test_seeks(1);
    test_window();
    test_follow();
    test_widens();
    test_lame();
    test_unqueued();
    test_small_window();
    test_misbehaving();
    test_refusals();
    test_closes();
    test_limit();
    if (failures) {
        printf("rangeio: %d failure(s)\n", failures);
        return 1;
    }
    printf("rangeio: ok\n");
    return 0;
}
