/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_KEEPALIVE_V1: requests over kept connections (app/src/keep_http.c) against
 * keephttp_server.py, which misbehaves on request.
 */
#include "keep_http.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(ok, ...)                                \
    do {                                              \
        if (!(ok)) {                                  \
            __atomic_fetch_add(&failures, 1, __ATOMIC_RELAXED); \
            printf("FAIL (line %d): ", __LINE__);     \
            printf(__VA_ARGS__);                      \
            printf("\n");                             \
        }                                             \
    } while (0)

static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static const char *base;
static int get_with(const char *method, const char *path, const char *headers, const char *body, int timeout_ms, size_t most, keep_http_answer *a)
{
    char url[512];
    snprintf(url, sizeof url, "%s%s", base, path);
    return keep_http(method, url, headers, body, body ? strlen(body) : 0, timeout_ms, most, a);
}
static int get(const char *path, keep_http_answer *a) { return get_with("GET", path, NULL, NULL, 15000, 16 << 20, a); }

static int made(void)
{
    int answers, m, idle;
    keep_http_counts(&answers, &m, &idle);
    return m;
}
static int idle(void)
{
    int answers, m, i;
    keep_http_counts(&answers, &m, &i);
    return i;
}

static int right(const keep_http_answer *a, size_t n)
{
    if (a->len != n || (n && (!a->body || a->body[n] != 0)))
        return 0;
    for (size_t i = 0; i < n; i++)
        if (a->body[i] != (uint8_t)i)
            return 0;
    return 1;
}

static void expect(const char *path, int status, size_t n)
{
    keep_http_answer a;
    const int rc = get(path, &a);
    CHECK(rc == KEEP_HTTP_DONE && a.status == status && right(&a, n), "%s: %d, status %d, %zu bytes (%s)", path, rc, a.status, a.len, a.why);
    keep_http_free(&a);
}

static void answers(void)
{
    keep_http_answer a;
    keep_http_close_idle();
    const int before = made();
    static const int sizes[] = {0, 1, 255, 5000, 32768, 70001, 3000000};
    char path[64];
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++)
        for (int k = 0; k < 4; k++) {
            static const char *const how[] = {"big", "chunks", "packed", "packedchunks"};
            snprintf(path, sizeof path, "/%s?n=%d", how[k], sizes[i]);
            expect(path, 200, (size_t)sizes[i]);
        }
    CHECK(made() == before + 1 && idle() == 1, "28 answers one after another: one connection (%d, %d idle)", made() - before, idle());

    CHECK(get_with("POST", "/echo?a=b#c", "X-One: 1\r\nContent-Type: application/json\r\n", "{\"x\":1}", 5000, 1 << 20, &a) == KEEP_HTTP_DONE && a.status == 200, "a post");
    const char *b = a.body ? (const char *)a.body : "";
    CHECK(strstr(b, "POST /echo?a=b HTTP/1.1\r\nHost: 127.0.0.1:") == b, "its first lines: %s", b);
    CHECK(strstr(b, "\r\nX-One: 1\r\n") && strstr(b, "\r\nContent-Length: 7\r\n") && strstr(b, "\r\n\r\n{\"x\":1}") && strstr(b, "Accept-Encoding: gzip"), "and the rest: %s", b);
    keep_http_free(&a);
    CHECK(get_with("POST", "/echo", NULL, NULL, 5000, 1 << 20, &a) == KEEP_HTTP_DONE && a.body && strstr((char *)a.body, "Content-Length: 0"), "a post of nothing says so");
    keep_http_free(&a);
    CHECK(get_with("DELETE", "/none", NULL, NULL, 5000, 1 << 20, &a) == KEEP_HTTP_DONE && a.status == 204 && !a.body, "nothing, and that whole");
    keep_http_free(&a);
    CHECK(get("/status?n=404", &a) == KEEP_HTTP_DONE && a.status == 404 && a.len == 7, "a 404 with its body");
    keep_http_free(&a);
    CHECK(get("/status?n=503", &a) == KEEP_HTTP_DONE && a.status == 503, "a 503");
    keep_http_free(&a);
    CHECK(get("/cookies", &a) == KEEP_HTTP_DONE && a.cookies && !strcmp(a.cookies, "a=1; Path=/; HttpOnly\nb=2\n"), "cookies: %s", a.cookies ? a.cookies : "");
    keep_http_free(&a);
    CHECK(get("/hint", &a) == KEEP_HTTP_DONE && a.status == 200 && a.len == 6, "a hint, then the answer");
    keep_http_free(&a);
    CHECK(made() == before + 1, "still that one connection (%d)", made() - before);

    expect("/until?n=100000", 200, 100000);
    CHECK(get("/moved", &a) == KEEP_HTTP_NOT_HERE && !a.body && !a.cookies, "moved: not here");
    CHECK(get("/garbage", &a) == KEEP_HTTP_NOT_HERE, "not HTTP: not here");
    CHECK(get("/half?n=100000", &a) != KEEP_HTTP_DONE && !a.body, "broken off: no answer (%s)", a.why);
    CHECK(get("/badpack?n=100000", &a) != KEEP_HTTP_DONE && !a.body, "a pack that breaks off: no answer (%s)", a.why);
    CHECK(get_with("GET", "/big?n=200000", NULL, NULL, 5000, 150000, &a) == KEEP_HTTP_DONE && a.too_long && !a.body && !a.len, "longer than wanted: says so");
    keep_http_free(&a);
    double t = now_s();
    CHECK(get_with("GET", "/endless", NULL, NULL, 5000, 1 << 20, &a) == KEEP_HTTP_DONE && a.too_long, "no end: stops");
    keep_http_free(&a);
    CHECK(now_s() - t < 3, "...soon (%.1f s)", now_s() - t);
    CHECK(get_with("GET", "/packed?n=3000000", NULL, NULL, 5000, 1000000, &a) == KEEP_HTTP_DONE && a.too_long, "longer than wanted once unpacked");
    keep_http_free(&a);
}

static void addresses(void)
{
    static const char *const not_here[] = {"ftp://x/y", "http://user:pw@127.0.0.1/", "https://", "http://[::1", "http://host:99999999/", "http://127.0.0.1:1:2/x", "file", "http://127.0.0.1/a b"};
    keep_http_answer a;
    for (size_t i = 0; i < sizeof not_here / sizeof not_here[0]; i++)
        CHECK(keep_http("GET", not_here[i], NULL, NULL, 0, 1000, 1000, &a) == KEEP_HTTP_NOT_HERE, "%s is not for this", not_here[i]);
    /* nobody there: over at once, so the old way may try; one that is not to be asked twice says so */
    CHECK(keep_http("GET", "http://127.0.0.1:1/x", NULL, NULL, 0, 3000, 1000, &a) == KEEP_HTTP_NOT_HERE, "nobody there");
    CHECK(keep_http("POST", "http://127.0.0.1:1/x", NULL, "x", 1, 3000, 1000, &a) == KEEP_HTTP_NO_ANSWER && a.why[0] && !strstr(a.why, "127"), "nobody there: %s", a.why);
}

/* A kept connection that is no longer what it was. */
static void stale(void)
{
    keep_http_answer a;
    keep_http_close_idle();
    int m = made();
    CHECK(get("/last", &a) == KEEP_HTTP_DONE && a.len == 3, "its last word");
    keep_http_free(&a);
    usleep(100000);
    expect("/big?n=10", 200, 10);
    CHECK(made() == m + 2, "it had hung up since: seen before anything was asked (%d made)", made() - m);
    /* it hangs up on the request itself */
    m = made();
    for (int post = 0; post < 2; post++) {
        CHECK(get_with(post ? "POST" : "GET", "/drop", NULL, NULL, 3000, 1000, &a) == KEEP_HTTP_DONE && a.len == 5, "%s: hung up on, and asked over a new one (%s)", post ? "POST" : "GET", a.why);
        keep_http_free(&a);
    }
    CHECK(made() == m + 2, "...(%d made)", made() - m);
    /* it says nothing: a question that may be asked twice goes over a new one after 5 s */
    CHECK(get("/mute", &a) == KEEP_HTTP_DONE, "the last it says");
    keep_http_free(&a);
    double t = now_s();
    expect("/big?n=10", 200, 10);
    t = now_s() - t;
    CHECK(t > 4 && t < 7, "a mute one: answered over a new one after %.1f s", t);
    CHECK(get("/mute", &a) == KEEP_HTTP_DONE, "again");
    keep_http_free(&a);
    t = now_s();
    CHECK(get_with("POST", "/echo", NULL, "x", 1500, 1000, &a) == KEEP_HTTP_NO_ANSWER && a.timed_out, "one that may not: no answer (%s)", a.why);
    t = now_s() - t;
    CHECK(t > 1.2 && t < 3, "...after its time (%.1f s)", t);
    CHECK(get_with("GET", "/slow?s=3", NULL, NULL, 1000, 1000, &a) == KEEP_HTTP_NO_ANSWER && a.timed_out, "too slow: no answer (%s)", a.why);
    CHECK(get_with("GET", "/slow?s=1", NULL, NULL, 3000, 1000, &a) == KEEP_HTTP_DONE && a.len == 7, "slow, but in time");
    keep_http_free(&a);
}

static void *many(void *arg)
{
    unsigned x = (unsigned)(size_t)arg * 7919 + 1;
    char path[64];
    for (int i = 0; i < 60; i++) {
        x = x * 1103515245u + 12345u;
        static const char *const how[] = {"big", "chunks", "packed", "packedchunks"};
        const int n = (int)((x >> 8) % 40000);
        snprintf(path, sizeof path, "/%s?n=%d", how[(x >> 28) & 3], n);
        expect(path, 200, (size_t)n);
        if ((x >> 24 & 15) == 0) {
            keep_http_answer a;
            CHECK(get("/last", &a) == KEEP_HTTP_DONE, "one that hangs up in between");
            keep_http_free(&a);
        }
    }
    return NULL;
}

/* How much of its stack a thread needs for requests, a handshake among them: the stack is painted
 * before and looked at after. A thread that asks for nothing has 64 KB on the console, not the 8 MB
 * it has here, and the first version of this went 69 KB deep (JELLY5_STACKS_V1). */
enum { ROOM = 1 << 20, PAINT = 0xA5, MOST = 24 * 1024 };
static void *a_few(void *arg)
{
    (void)arg;
    keep_http_answer a;
    static const char *const paths[] = {"/big?n=70001", "/chunks?n=70001", "/packed?n=300000", "/packedchunks?n=300000", "/cookies", "/hint", "/status?n=404", "/until?n=70001"};
    for (int k = 0; k < 2; k++)
        for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++) {
            CHECK(get(paths[i], &a) == KEEP_HTTP_DONE, "%s from a thread of its own", paths[i]);
            keep_http_free(&a);
        }
    CHECK(get_with("POST", "/echo", "X-One: 1\r\n", "{\"x\":1}", 5000, 1 << 20, &a) == KEEP_HTTP_DONE, "a post from a thread of its own");
    keep_http_free(&a);
    return NULL;
}
static void *nothing(void *arg) { return arg; }
static size_t takes(void *(*what)(void *))
{
    uint8_t *room = NULL;
    pthread_attr_t with;
    pthread_t t;
    size_t left = 0;
    if (posix_memalign((void **)&room, 65536, ROOM) != 0)
        return 0;
    memset(room, PAINT, ROOM);
    pthread_attr_init(&with);
    pthread_attr_setstack(&with, room, ROOM);
    if (pthread_create(&t, &with, what, NULL) == 0)
        pthread_join(t, NULL);
    pthread_attr_destroy(&with);
    while (left < ROOM && room[left] == PAINT)
        left++;
    free(room);
    return ROOM - left;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--stack")) {
        const size_t none = takes(nothing);      /* (this system's own part of it) */
        for (int i = 2; i < argc; i++) {
            base = argv[i];
            keep_http_close_idle();
            const size_t n = takes(a_few) - none;
            printf("  %.5s requests take %zu bytes of a thread's stack\n", base, n);
            CHECK(n > 0 && n <= MOST, "%zu bytes of stack, and it is to be at most %d", n, MOST);
        }
        keep_http_close_idle();
        printf(failures ? "keephttp: %d failure(s) with the stack\n" : "keephttp: the stack is ok\n", failures);
        return failures != 0;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    addresses();
    for (int i = 1; i < argc; i++) {
        base = argv[i];
        printf("  %.5s\n", base);
        answers();
        stale();
        keep_http_close_idle();
        const int m = made();
        pthread_t th[12];
        const double t = now_s();
        for (size_t k = 0; k < 12; k++)
            pthread_create(&th[k], NULL, many, (void *)k);
        for (int k = 0; k < 12; k++)
            pthread_join(th[k], NULL);
        printf("  12 threads, 60 questions each: %.2f s, %d connections made, %d kept\n", now_s() - t, made() - m, idle());
        CHECK(made() - m < 12 + 90, "...%d connections", made() - m);
        CHECK(idle() <= 16, "...%d kept", idle());
    }
    keep_http_close_idle();
    CHECK(idle() == 0, "none kept");
    if (failures) {
        printf("keephttp: %d failure(s)\n", failures);
        return 1;
    }
    printf("keephttp: ok\n");
    return 0;
}
