/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Jelly5-IPTV, JELLY5_KEEPALIVE_V1: one HTTP request over a connection that stays open for the
 * next one to the same server.
 *
 * FFmpeg's client makes a connection for each request: a round trip for TCP, one or two for TLS,
 * and one for the request itself. Next to the server nobody notices. From 131 ms away (2026-12-24)
 * that is half a second for each question and each poster, before the first byte of any of them.
 * Here only the first ones pay for that, and an answer in JSON comes packed (gzip).
 *
 * Everything this cannot do, or does not understand, it says so (KEEP_HTTP_NOT_HERE) before
 * anything has come of it, and the caller goes the old way: a redirect, a login in the address, an
 * answer that is not plain HTTP/1. From any thread.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct keep_http_answer {
    int      status;       /* the server's; 0: none came */
    uint8_t *body;         /* malloc'd, with a 0 after its end; NULL when it is empty */
    size_t   len;
    char    *cookies;      /* the Set-Cookie values, each with a line's end; or NULL */
    int      too_long;     /* longer than asked for: there is no body */
    int      timed_out;
    char     why[64];      /* no answer: why, for the log; never the address */
} keep_http_answer;

enum {
    KEEP_HTTP_DONE = 0,        /* answered, whatever the status */
    KEEP_HTTP_NO_ANSWER = 1,
    KEEP_HTTP_NOT_HERE = 2,    /* not something for this: ask another way */
};

/* headers: "Name: value\r\n" each, or NULL. body: sent when body_len > 0; its Content-Type is among the
 * headers. timeout_ms: the longest without a byte. most: the longest body to take. */
int keep_http(const char *method, const char *url, const char *headers, const void *body, size_t body_len,
              int timeout_ms, size_t most, keep_http_answer *out);
void keep_http_free(keep_http_answer *a);

/* Requests answered, and connections made for them, so far; those open and idle now. */
void keep_http_counts(int *answers, int *made, int *idle);
/* Closes what is idle. */
void keep_http_close_idle(void);
/* From now on everything is KEEP_HTTP_NOT_HERE: the caller's old way for all of it. */
void keep_http_off(void);

#ifdef __cplusplus
}
#endif
