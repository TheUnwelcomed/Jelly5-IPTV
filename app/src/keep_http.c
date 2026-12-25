/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_KEEPALIVE_V1: keep_http.h has the what and why. The sockets and TLS are used as in
 * evo_range_io.c, which reads films this way.
 */
#include "keep_http.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define KEEP_IDLE_S      50.0          /* servers and what is before them let go after 60 s and more */
#define KEEP_IDLE_POST_S 20.0          /* a question that is not to be asked twice: no old connection */
#define KEEP_FIRST_S     5.0           /* a kept connection that says nothing for so long: a new one is tried */
#define KEEP_IDLE_MOST   16
#define KEEP_HEAD        (32 * 1024)
#define KEEP_PIECE       (16 * 1024)
#define KEEP_ADDRS       6
#define KEEP_CONNECT_S   8.0

typedef struct conn {
    struct conn *next;
    int     fd;
    SSL    *ssl;                       /* over in and out, which it owns; NULL for http */
    BIO    *in, *out;
    int     served;                    /* answers it has brought */
    double  idle_since;                /* by the clock that stands still while the console rests... */
    time_t  idle_date;                 /* ...and by the one that does not */
    char    to[320];                   /* "https://host:port" */
    int     at, n;                     /* bytes in buf not read yet */
    /* What is read and written goes through these, never over the stack: a thread may have no more
     * than 64 KB of that (thread_stack.h). Each is one request's at a time, as the connection is. */
    uint8_t buf[KEEP_HEAD];            /* the head of an answer, and what came with it */
    uint8_t raw[KEEP_PIECE];           /* TLS, as it is on the line */
    uint8_t part[KEEP_PIECE];          /* some of the body */
    uint8_t loose[KEEP_PIECE];         /* ...unpacked */
} conn;

typedef struct target {
    int  tls;
    char host[256], port[8], to[320];
    const char *path;                  /* in the URL */
    int  path_len;
} target;

enum { IO_OK = 0, IO_CLOSED = -1, IO_QUIET = -2, IO_BAD = -3 };

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static conn   *s_idle;                 /* the last one used first */
static int     s_idle_n, s_answers, s_made, s_off;
static SSL_CTX *s_tls;

static double now_s(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* --- the address --------------------------------------------------------------------- */

static int take_apart(const char *url, target *t)
{
    memset(t, 0, sizeof *t);
    if (strncasecmp(url, "https://", 8) == 0) {
        t->tls = 1;
        url += 8;
    } else if (strncasecmp(url, "http://", 7) == 0) {
        url += 7;
    } else {
        return -1;
    }
    const size_t auth = strcspn(url, "/?#");
    if (auth == 0 || memchr(url, '@', auth))
        return -1;
    const char *const end = url + auth, *host = url, *host_end, *port = NULL;
    if (*url == '[') {
        const char *close = memchr(url, ']', auth);
        if (!close)
            return -1;
        host = url + 1;
        host_end = close;
        if (close + 1 < end)
            port = close[1] == ':' ? close + 2 : NULL;
        if (close + 1 < end && !port)
            return -1;
    } else {
        const char *colon = memchr(url, ':', auth);
        host_end = colon ? colon : end;
        port = colon ? colon + 1 : NULL;
    }
    const size_t hn = (size_t)(host_end - host), pn = port ? (size_t)(end - port) : 0;
    if (hn == 0 || hn >= sizeof t->host || pn >= sizeof t->port || (port && strspn(port, "0123456789") < pn))
        return -1;
    memcpy(t->host, host, hn);
    if (pn)
        memcpy(t->port, port, pn);
    else
        snprintf(t->port, sizeof t->port, "%s", t->tls ? "443" : "80");
    t->path = end;
    t->path_len = (int)strcspn(end, "#");
    for (int i = 0; i < t->path_len; i++)
        if ((unsigned char)end[i] <= ' ')
            return -1;                 /* (FFmpeg makes something of that) */
    snprintf(t->to, sizeof t->to, "%s://%s:%s", t->tls ? "https" : "http", t->host, t->port);
    return 0;
}

/* --- a connection --------------------------------------------------------------------- */

static void hang_up(conn *c)
{
    if (!c)
        return;
    if (c->ssl)
        SSL_free(c->ssl);              /* and its BIOs */
    if (c->fd >= 0)
        close(c->fd);
    free(c);
}

static int wait_ready(conn *c, short events, double until)
{
    for (;;) {
        const double left = until - now_s();
        if (left <= 0.0)
            return IO_QUIET;
        struct pollfd p = {c->fd, events, 0};
        const int n = poll(&p, 1, left > 1.0 ? 1000 : (int)(left * 1000.0) + 1);
        if (n > 0)
            return IO_OK;              /* or an error on it, which the call after this one finds */
        if (n < 0 && errno != EINTR)
            usleep(2000);
    }
}

static int send_all(conn *c, const void *data, size_t n, double until)
{
    const char *p = data;
    while (n > 0) {
        const ssize_t k = send(c->fd, p, n, MSG_NOSIGNAL);
        if (k > 0) {
            p += k;
            n -= (size_t)k;
        } else if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            if (wait_ready(c, POLLOUT, until) != IO_OK)
                return IO_QUIET;
        } else {
            return IO_CLOSED;
        }
    }
    return IO_OK;
}

static int push_out(conn *c, double until)
{
    int n, rc;
    while ((n = BIO_read(c->out, c->raw, sizeof c->raw)) > 0)
        if ((rc = send_all(c, (const char *)c->raw, (size_t)n, until)) != IO_OK)
            return rc;
    return IO_OK;
}

static int pull_in(conn *c, double until)
{
    const int rc = wait_ready(c, POLLIN, until);
    if (rc != IO_OK)
        return rc;
    const ssize_t k = recv(c->fd, c->raw, sizeof c->raw, 0);
    if (k <= 0 || BIO_write(c->in, c->raw, (int)k) != (int)k)
        return IO_CLOSED;
    return IO_OK;
}

/* Some more bytes, at most n; > 0, or what went wrong. */
static int receive(conn *c, void *dst, int n, double until)
{
    if (c->n > 0) {
        const int k = c->n < n ? c->n : n;
        memcpy(dst, c->buf + c->at, (size_t)k);
        c->at += k;
        c->n -= k;
        return k;
    }
    for (;;) {
        int rc;
        if (!c->ssl) {
            if ((rc = wait_ready(c, POLLIN, until)) != IO_OK)
                return rc;
            const ssize_t k = recv(c->fd, dst, (size_t)n, 0);
            return k > 0 ? (int)k : IO_CLOSED;
        }
        ERR_clear_error();
        const int k = SSL_read(c->ssl, dst, n);
        if (k > 0)
            return k;
        const int err = SSL_get_error(c->ssl, k);
        if (push_out(c, until) != IO_OK || err != SSL_ERROR_WANT_READ)
            return IO_CLOSED;
        if ((rc = pull_in(c, until)) != IO_OK)
            return rc;
    }
}

static int connect_to(conn *c, const struct addrinfo *a, double until)
{
    c->fd = socket(a->ai_family, SOCK_STREAM, 0);
    if (c->fd < 0)
        return IO_CLOSED;
    const int one = 1, flags = fcntl(c->fd, F_GETFL, 0);
    setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    const int nonblock = flags >= 0 && fcntl(c->fd, F_SETFL, flags | O_NONBLOCK) == 0;
    if (connect(c->fd, a->ai_addr, a->ai_addrlen) != 0) {
        if (!nonblock)
            return IO_CLOSED;
        const int rc = wait_ready(c, POLLOUT, until);
        int err = 0;
        socklen_t n = sizeof err;
        if (rc != IO_OK)
            return rc;
        if (getsockopt(c->fd, SOL_SOCKET, SO_ERROR, &err, &n) != 0 || err != 0)
            return IO_CLOSED;
    }
    if (nonblock && fcntl(c->fd, F_SETFL, flags) < 0)
        return IO_CLOSED;
    const struct timeval tv = {20, 0};     /* (poll() comes first; this is for one that was wrong) */
    setsockopt(c->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(c->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    return IO_OK;
}

static SSL_CTX *tls(void)
{
    pthread_mutex_lock(&s_lock);
    if (!s_tls)
        s_tls = SSL_CTX_new(TLS_client_method());      /* (certificates are not looked at, as before) */
    SSL_CTX *t = s_tls;
    pthread_mutex_unlock(&s_lock);
    return t;
}

static int shake_hands(conn *c, const target *t, double until)
{
    SSL_CTX *ctx = tls();
    c->ssl = ctx ? SSL_new(ctx) : NULL;
    BIO *in = BIO_new(BIO_s_mem()), *out = BIO_new(BIO_s_mem());
    if (!c->ssl || !in || !out) {
        BIO_free(in);
        BIO_free(out);
        return IO_BAD;
    }
    SSL_set_bio(c->ssl, in, out);
    c->in = in;
    c->out = out;
    SSL_set_connect_state(c->ssl);
    if (!strchr(t->host, ':') && strspn(t->host, "0123456789.") < strlen(t->host))
        SSL_set_tlsext_host_name(c->ssl, t->host);
    for (;;) {
        int rc;
        ERR_clear_error();
        const int n = SSL_do_handshake(c->ssl), err = n == 1 ? SSL_ERROR_NONE : SSL_get_error(c->ssl, n);
        if ((rc = push_out(c, until)) != IO_OK)
            return rc;
        if (n == 1)
            return IO_OK;
        if (err != SSL_ERROR_WANT_READ)
            return IO_BAD;
        if ((rc = pull_in(c, until)) != IO_OK)
            return rc;
    }
}

static conn *dial(const target *t, double timeout_s, int *rc, const char **why)
{
    struct addrinfo hints, *all = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_INET;         /* all the console's resolver knows */
    *rc = IO_CLOSED;
    *why = "the server's name is not known";
    if (getaddrinfo(t->host, t->port, &hints, &all) != 0 || !all) {
        all = NULL;
        hints.ai_family = AF_UNSPEC;
        if (getaddrinfo(t->host, t->port, &hints, &all) != 0)
            return NULL;
    }
    conn *c = NULL;
    int tries = 0;
    for (const struct addrinfo *a = all; a && tries < KEEP_ADDRS; a = a->ai_next, tries++) {
        if (!(c = calloc(1, sizeof *c)))
            break;
        snprintf(c->to, sizeof c->to, "%s", t->to);
        *why = "no connection to the server";
        *rc = connect_to(c, a, now_s() + (timeout_s < KEEP_CONNECT_S ? timeout_s : KEEP_CONNECT_S));
        if (*rc == IO_OK && t->tls) {
            *why = "no TLS with the server";
            *rc = shake_hands(c, t, now_s() + timeout_s);
        }
        if (*rc == IO_OK)
            break;
        hang_up(c);
        c = NULL;
    }
    freeaddrinfo(all);
    if (c)
        __atomic_fetch_add(&s_made, 1, __ATOMIC_RELAXED);
    return c;
}

/* --- those that wait for more ---------------------------------------------------------- */

/* Has the server hung up on it, or said something nobody asked for? */
static int gone(conn *c)
{
    struct pollfd p = {c->fd, POLLIN, 0};
    if (c->n > 0 || poll(&p, 1, 0) < 0)
        return 1;
    if (!p.revents)
        return 0;
    if (!c->ssl)
        return 1;
    /* TLS may have a word of its own between two answers (a session ticket). */
    uint8_t b;
    if (pull_in(c, now_s() + 0.01) != IO_OK)
        return 1;
    ERR_clear_error();
    const int k = SSL_read(c->ssl, &b, 1);
    return k > 0 || SSL_get_error(c->ssl, k) != SSL_ERROR_WANT_READ;
}

static double idle_for(const conn *c)
{
    const double a = now_s() - c->idle_since, b = (double)(time(NULL) - c->idle_date);
    return a > b ? a : b;
}

static conn *take_idle(const target *t, double most_s)
{
    for (;;) {
        conn *c = NULL, *old = NULL;
        pthread_mutex_lock(&s_lock);
        for (conn **at = &s_idle; *at;) {
            conn *const i = *at;
            const double idle = idle_for(i);
            if (idle > KEEP_IDLE_S || idle < -2.0) {
                *at = i->next;
                i->next = old;
                old = i;
                s_idle_n--;
            } else if (!c && idle <= most_s && strcmp(i->to, t->to) == 0) {
                *at = i->next;
                c = i;
                s_idle_n--;
            } else {
                at = &i->next;
            }
        }
        pthread_mutex_unlock(&s_lock);
        while (old) {
            conn *const next = old->next;
            hang_up(old);
            old = next;
        }
        if (!c || !gone(c))
            return c;
        hang_up(c);
    }
}

static void put_idle(conn *c)
{
    conn *over = NULL;
    c->idle_since = now_s();
    c->idle_date = time(NULL);
    pthread_mutex_lock(&s_lock);
    c->next = s_idle;
    s_idle = c;
    if (++s_idle_n > KEEP_IDLE_MOST) {  /* the one that has waited longest goes */
        conn **at = &s_idle;
        while ((*at)->next)
            at = &(*at)->next;
        over = *at;
        *at = NULL;
        s_idle_n--;
    }
    pthread_mutex_unlock(&s_lock);
    hang_up(over);
}

void keep_http_close_idle(void)
{
    pthread_mutex_lock(&s_lock);
    conn *c = s_idle;
    s_idle = NULL;
    s_idle_n = 0;
    pthread_mutex_unlock(&s_lock);
    while (c) {
        conn *const next = c->next;
        hang_up(c);
        c = next;
    }
}

void keep_http_off(void) { __atomic_store_n(&s_off, 1, __ATOMIC_RELAXED); }

void keep_http_counts(int *answers, int *made, int *idle)
{
    *answers = __atomic_load_n(&s_answers, __ATOMIC_RELAXED);
    *made = __atomic_load_n(&s_made, __ATOMIC_RELAXED);
    pthread_mutex_lock(&s_lock);
    *idle = s_idle_n;
    pthread_mutex_unlock(&s_lock);
}

/* --- the answer ------------------------------------------------------------------------ */

typedef struct head {
    int     status;
    int64_t length;                    /* -1 not said */
    int     chunked, gzip, strange, close;
} head;

static int starts(const char *line, const char *end, const char *name, const char **value)
{
    const size_t n = strlen(name);
    if ((size_t)(end - line) <= n || strncasecmp(line, name, n) != 0 || line[n] != ':')
        return 0;
    line += n + 1;
    while (line < end && (*line == ' ' || *line == '\t'))
        line++;
    *value = line;
    return 1;
}

static int has(const char *v, const char *end, const char *word)
{
    const size_t n = strlen(word);
    for (; v + n <= end; v++)
        if (strncasecmp(v, word, n) == 0)
            return 1;
    return 0;
}

static int read_head(const char *p, int n, head *h, keep_http_answer *out)
{
    memset(h, 0, sizeof *h);
    h->length = -1;
    if (n < 12 || strncmp(p, "HTTP/1.", 7) != 0 || p[8] != ' ')
        return -1;
    h->close = p[7] == '0';
    h->status = atoi(p + 9);
    const char *const stop = p + n;
    const char *line = memchr(p, '\n', (size_t)n);
    while (line && ++line < stop) {
        const char *next = memchr(line, '\n', (size_t)(stop - line)), *end = next ? next : stop, *v;
        if (end > line && end[-1] == '\r')
            end--;
        if (starts(line, end, "Content-Length", &v)) {
            char *after;
            const long long l = strtoll(v, &after, 10);
            if (after == v || l < 0)
                return -1;
            h->length = l;
        } else if (starts(line, end, "Transfer-Encoding", &v)) {
            h->chunked = has(v, end, "chunked");
            h->strange |= !h->chunked && !has(v, end, "identity");
        } else if (starts(line, end, "Content-Encoding", &v)) {
            h->gzip = has(v, end, "gzip");
            h->strange |= !h->gzip && !has(v, end, "identity");
        } else if (starts(line, end, "Connection", &v)) {
            h->close = has(v, end, "close") ? 1 : has(v, end, "keep-alive") ? 0 : h->close;
        } else if (starts(line, end, "Set-Cookie", &v) && end > v) {
            const size_t had = out->cookies ? strlen(out->cookies) : 0, k = (size_t)(end - v);
            char *all = realloc(out->cookies, had + k + 2);
            if (!all)
                return -1;
            memcpy(all + had, v, k);
            memcpy(all + had + k, "\n", 2);
            out->cookies = all;
        }
        line = next;
    }
    return 0;
}

/* The body as it comes, unpacked. */
typedef struct sink {
    keep_http_answer *out;
    size_t   cap, most;
    int      gzip, begun, ended;
    z_stream z;
} sink;

static int store(sink *s, const uint8_t *p, size_t n)
{
    keep_http_answer *a = s->out;
    if (a->too_long || n == 0)
        return IO_OK;
    if (a->len + n > s->most) {
        a->too_long = 1;
        return IO_OK;
    }
    if (a->len + n + 1 > s->cap) {
        size_t cap = s->cap ? s->cap * 2 : 32 * 1024;
        while (cap < a->len + n + 1)
            cap *= 2;
        uint8_t *b = realloc(a->body, cap);
        if (!b)
            return IO_BAD;
        a->body = b;
        s->cap = cap;
    }
    memcpy(a->body + a->len, p, n);
    a->len += n;
    a->body[a->len] = 0;
    return IO_OK;
}

static int pour(sink *s, uint8_t *p, int n, uint8_t *loose)
{
    if (!s->gzip)
        return store(s, p, (size_t)n);
    if (s->ended || s->out->too_long)
        return IO_OK;
    if (!s->begun) {
        if (inflateInit2(&s->z, 16 + MAX_WBITS) != Z_OK)
            return IO_BAD;
        s->begun = 1;
    }
    s->z.next_in = p;
    s->z.avail_in = (unsigned)n;
    while (s->z.avail_in > 0 && !s->ended && !s->out->too_long) {
        s->z.next_out = loose;
        s->z.avail_out = KEEP_PIECE;
        const int rc = inflate(&s->z, Z_NO_FLUSH);
        if (rc != Z_OK && rc != Z_STREAM_END && rc != Z_BUF_ERROR)
            return IO_BAD;
        if (store(s, loose, KEEP_PIECE - s->z.avail_out) != IO_OK)
            return IO_BAD;
        s->ended = rc == Z_STREAM_END;
        if (rc == Z_BUF_ERROR && s->z.avail_out == KEEP_PIECE)
            break;
    }
    return IO_OK;
}

static int read_line(conn *c, char *line, int cap, double timeout_s)
{
    for (int n = 0; n < cap - 1;) {
        const int k = receive(c, line + n, 1, now_s() + timeout_s);
        if (k < 0)
            return k;
        if (line[n] == '\n') {
            line[n > 0 && line[n - 1] == '\r' ? n - 1 : n] = 0;
            return IO_OK;
        }
        n++;
    }
    return IO_BAD;
}

static int read_part(conn *c, sink *s, int64_t n, double timeout_s)
{
    while (n != 0) {                   /* below 0: until the server hangs up */
        const int k = receive(c, c->part, n > 0 && n < KEEP_PIECE ? (int)n : KEEP_PIECE, now_s() + timeout_s);
        if (k < 0)
            return n < 0 && k == IO_CLOSED ? IO_OK : k;
        const int rc = pour(s, c->part, k, c->loose);
        if (rc != IO_OK)
            return rc;
        if (s->out->too_long)          /* (it may have no end) */
            return IO_OK;
        if (n > 0)
            n -= k;
    }
    return IO_OK;
}

static int read_body(conn *c, const head *h, sink *s, double timeout_s)
{
    if (!h->chunked)
        return read_part(c, s, h->length, timeout_s);
    for (;;) {
        char line[256];
        int rc = read_line(c, line, sizeof line, timeout_s);
        if (rc != IO_OK)
            return rc;
        char *after;
        const long long n = strtoll(line, &after, 16);
        if (after == line || n < 0)
            return IO_BAD;
        if (n == 0) {                  /* the last one, and what may follow it */
            while ((rc = read_line(c, line, sizeof line, timeout_s)) == IO_OK && line[0])
                ;
            return rc;
        }
        if ((rc = read_part(c, s, n, timeout_s)) != IO_OK || s->out->too_long ||
            (rc = read_line(c, line, sizeof line, timeout_s)) != IO_OK)
            return rc;
        if (line[0])
            return IO_BAD;
    }
}

/* --- a request ------------------------------------------------------------------------- */

static int ask(conn *c, const char *request, size_t n, double timeout_s)
{
    const double until = now_s() + timeout_s;
    if (!c->ssl)
        return send_all(c, request, n, until);
    ERR_clear_error();
    for (size_t at = 0; at < n;) {
        const size_t k = n - at < 16384 ? n - at : 16384;
        if (SSL_write(c->ssl, request + at, (int)k) != (int)k)
            return IO_CLOSED;
        at += k;
    }
    return push_out(c, until);
}

/* (The console's C library has no memmem.) */
static uint8_t *end_of_head(uint8_t *p, int n)
{
    for (int i = 0; i + 4 <= n; i++)
        if (p[i] == '\r' && memcmp(p + i, "\r\n\r\n", 4) == 0)
            return p + i;
    return NULL;
}

/* The head of the answer; what came after it stays in c->buf. */
static int read_answer_head(conn *c, double first_s, double timeout_s, head *h, keep_http_answer *out, int *any)
{
    int n = 0;
    *any = 0;
    for (;;) {
        const int k = receive(c, c->buf + n, (int)sizeof c->buf - n, now_s() + (*any ? timeout_s : first_s));
        if (k < 0)
            return k;
        *any = 1;
        n += k;
        for (;;) {
            uint8_t *const e = end_of_head(c->buf, n);
            if (!e)
                break;
            const int used = (int)(e - c->buf) + 4;
            if (read_head((const char *)c->buf, used, h, out) != 0)
                return IO_BAD;
            if (h->status >= 200) {
                c->at = used;
                c->n = n - used;
                return IO_OK;
            }
            memmove(c->buf, c->buf + used, (size_t)(n -= used));       /* a 1xx comes before the answer */
        }
        if (n >= (int)sizeof c->buf)
            return IO_BAD;
    }
}

static char *write_request(const char *method, const target *t, const char *headers, const void *body, size_t body_len, size_t *n)
{
    const int plain = strcmp(t->port, t->tls ? "443" : "80") == 0, v6 = strchr(t->host, ':') != NULL;
    const char *more = headers ? headers : "";
    const size_t cap = strlen(method) + (size_t)t->path_len + strlen(t->host) + strlen(more) + body_len + 256;
    char *s = malloc(cap);
    if (!s)
        return NULL;
    int k = snprintf(s, cap, "%s %s%.*s HTTP/1.1\r\nHost: %s%s%s%s%s\r\n%sAccept: */*\r\nAccept-Encoding: gzip\r\nConnection: keep-alive\r\n%s",
                     method, t->path_len > 0 && t->path[0] == '/' ? "" : "/", t->path_len, t->path, v6 ? "[" : "", t->host, v6 ? "]" : "",
                     plain ? "" : ":", plain ? "" : t->port, strcasestr(more, "User-Agent:") ? "" : "User-Agent: Jelly5 (PlayStation 5)\r\n", more);
    if (body_len > 0 || strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0)
        k += snprintf(s + k, cap - (size_t)k, "Content-Length: %zu\r\n", body_len);
    k += snprintf(s + k, cap - (size_t)k, "\r\n");
    if (body_len > 0)
        memcpy(s + k, body, body_len);
    *n = (size_t)k + body_len;
    return s;
}

static void forget(keep_http_answer *a)
{
    free(a->body);
    free(a->cookies);
    memset(a, 0, sizeof *a);
}

int keep_http(const char *method, const char *url, const char *headers, const void *body, size_t body_len,
              int timeout_ms, size_t most, keep_http_answer *out)
{
    memset(out, 0, sizeof *out);
    target t;
    if (__atomic_load_n(&s_off, __ATOMIC_RELAXED) || !url || take_apart(url, &t) != 0)
        return KEEP_HTTP_NOT_HERE;
    size_t n;
    char *request = write_request(method, &t, headers, body, body_len, &n);
    if (!request)
        return KEEP_HTTP_NOT_HERE;
    const double timeout_s = timeout_ms / 1000.0, began = now_s();
    const int again = strcmp(method, "GET") == 0 || strcmp(method, "HEAD") == 0;     /* it may be asked twice */
    int rc = IO_CLOSED, fresh = 0, result = KEEP_HTTP_NO_ANSWER;
    const char *why = "";
    while (!fresh) {
        conn *c = take_idle(&t, again ? KEEP_IDLE_S : KEEP_IDLE_POST_S);
        if (!c) {
            fresh = 1;
            if (!(c = dial(&t, timeout_s, &rc, &why)))
                break;
        }
        head h;
        int any = 0;
        why = "the server took no request";
        rc = ask(c, request, n, timeout_s);
        const int asked = rc == IO_OK;
        if (asked) {
            why = "no answer from the server";
            rc = read_answer_head(c, !fresh && again && timeout_s > KEEP_FIRST_S ? KEEP_FIRST_S : timeout_s, timeout_s, &h, out, &any);
        }
        if (rc != IO_OK) {
            hang_up(c);
            forget(out);
            if (rc == IO_BAD) {        /* it speaks something else */
                result = KEEP_HTTP_NOT_HERE;
                break;
            }
            /* A kept connection may have been let go of just now: a new one then. A question that is
             * not to be asked twice only when the server hung up without a word. */
            if (!fresh && !any && (again || rc == IO_CLOSED))
                continue;
            break;
        }
        if ((h.status >= 300 && h.status < 400 && h.status != 304) || h.strange) {
            hang_up(c);
            forget(out);
            result = KEEP_HTTP_NOT_HERE;
            break;
        }
        sink s = {out, 0, most, h.gzip, 0, 0, {0}};
        const int none = h.status == 204 || h.status == 304 || strcmp(method, "HEAD") == 0;
        rc = none ? IO_OK : read_body(c, &h, &s, timeout_s);
        if (s.begun)
            inflateEnd(&s.z);
        if (rc == IO_OK && h.gzip && !none && out->len + (size_t)out->too_long > 0 && !s.ended && !out->too_long)
            rc = IO_BAD;               /* it ends in the middle */
        const int whole = none || h.chunked || h.length >= 0;
        if (rc != IO_OK) {
            hang_up(c);
            forget(out);
            why = "the answer broke off";
            break;
        }
        c->served++;
        if (whole && !h.close && c->n == 0 && !out->too_long)
            put_idle(c);
        else
            hang_up(c);
        if (out->too_long) {
            free(out->body);
            out->body = NULL;
            out->len = 0;
        }
        out->status = h.status;
        __atomic_fetch_add(&s_answers, 1, __ATOMIC_RELAXED);
        result = KEEP_HTTP_DONE;
        break;
    }
    free(request);
    if (result == KEEP_HTTP_NO_ANSWER) {
        out->timed_out = rc == IO_QUIET;
        snprintf(out->why, sizeof out->why, "%s", why);
        /* It was over at once, so asking another way costs nothing: what is not understood here is
         * no reason for a server not to be there. */
        if (rc == IO_BAD || (!out->timed_out && now_s() - began < 1.0 && again))
            result = KEEP_HTTP_NOT_HERE;
    }
    return result;
}

void keep_http_free(keep_http_answer *a) { forget(a); }
