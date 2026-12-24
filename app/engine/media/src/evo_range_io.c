/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_MANYCONN_V1: one file read over several HTTP connections at once.
 * evo_range_io.h has the why and the rules.
 *
 * The chunks held and on their way are a list in file order, under one lock. A worker
 * takes the next chunk, fetches it over a connection of its own that
 * it keeps for the one after, and says under the lock how much of it has come; the
 * reader copies from the chunk it is at and never waits for more than its next byte.
 * Waits are short sleeps, as in the rest of the engine: a stop gets through within
 * one of them, with nothing to wake.
 *
 * The sockets are used the way jf_ws.cpp found to work on the console: errno says
 * nothing there (the app's libc does not see the kernel's), so a connect's outcome
 * is read with SO_ERROR, and nothing is read before poll() says there is something.
 * TLS runs over memory BIOs, so that a read that needs the rest of a record returns
 * and the thread waits in poll() instead, where a stop reaches it. As with FFmpeg's
 * TLS in this app, the server's certificate is not checked.
 */
#include "evo_range_io.h"
#include "evo_thread.h"

#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/ssl.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define RIO_SLOTS_LEAST 3              /* the chunk being read, one behind, one to fetch */
#define RIO_WINDOW      (1024 * 1024)  /* asked for; the console grants 512 KB */
#define RIO_RAW_BYTES   (64 * 1024)
#define RIO_HEAD_BYTES  (16 * 1024)
#define RIO_ADDRS       8
#define RIO_TICK_MS     50             /* the longest a wait goes without looking for a stop */
#define RIO_CONNECT_S   5.0
#define RIO_HANDSHAKE_S 8.0
#define RIO_QUIET_S     5.0            /* nothing for so long: the connection is lost (FFmpeg's rw_timeout) */
#define RIO_CRAWL_S     3.0            /* ...or next to nothing: under RIO_CRAWL_BYTES in RIO_CRAWL_S */
#define RIO_CRAWL_BYTES (96 * 1024)
#define RIO_GIVE_UP_S   10.0           /* a chunk that does not come: the longest it is tried for */
#define RIO_IDLE_S      20.0           /* a connection with nothing to fetch is closed after so long */
#define RIO_METER_S     2.0

/* What the steps of a fetch come to; receive() returns a byte count (> 0) or one of these. */
enum {
    RIO_OK      = 0,
    RIO_BROKE   = -1,   /* the connection or the server went: try again */
    RIO_QUIET   = -2,   /* nothing came in time: the same */
    RIO_LET_GO  = -3,   /* a stop, or the reader went elsewhere */
    RIO_REFUSED = -4,   /* the server's own answer: no use trying again */
    RIO_BUSY    = -5,   /* the server asks for less at once */
};

enum { SLOT_FREE, SLOT_LOADING, SLOT_READY, SLOT_FAILED };

typedef struct rio_slot {
    uint8_t *data;       /* EVO_RANGE_CHUNK_MAX */
    int64_t  start;
    int      len, got;
    int      state;
    int      cancel;     /* the reader went elsewhere: its worker frees it */
} rio_slot;

typedef struct rio_worker {
    evo_range_io *r;
    int       id;
    pthread_t thread;
    int       fd;             /* -1: no connection */
    SSL      *ssl;            /* over in and out, which it owns; NULL for http */
    BIO      *in, *out;
    int       served;         /* answers this connection has brought whole */
    double    idle_since;
    int       spare_at, spare_n;   /* the start of a body that came with its head, in head[] */
    char      head[RIO_HEAD_BYTES];
    uint8_t   raw[RIO_RAW_BYTES];  /* TLS records on their way into `in` */
} rio_worker;

struct evo_range_io {
    evo_range_target to;
    char    *request;         /* every request's lines but Range and the last */
    int    (*stop)(void *);
    void    *opaque;
    int64_t  size, bitrate;
    SSL_CTX *tls;
    struct sockaddr_storage addr[RIO_ADDRS];
    socklen_t addr_len[RIO_ADDRS];
    int      addr_family[RIO_ADDRS];
    int      addr_n, addr_ok;   /* addr_ok: the one that answered last */

    pthread_mutex_t lock;
    /* under the lock */
    rio_slot slot[EVO_RANGE_SLOTS];
    int      slots;             /* that have memory */
    int      order[EVO_RANGE_SLOTS], n;   /* the chunks in file order; no gaps but where the
                                           * reader overtook them (evo_range_follow) */
    int64_t  at;                /* the reader's place */
    int64_t  tail;              /* where the next chunk begins */
    int      since_jump;        /* chunks begun since the reader last went elsewhere */
    int      want;              /* connections to use */
    double   rate;              /* bytes/s one connection brings */
    int64_t  received;
    int      dead;              /* refused: no new chunks */
    char     why[80];
    /* the reader's own */
    char     why_said[80];
    int      started;           /* workers running */
    double   meter_at, meter_waited;
    int64_t  meter_bytes;

    int      quit;              /* atomic */
    rio_worker worker[EVO_RANGE_CONNS];
};

static double now_s(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* --- the pure parts ------------------------------------------------------------ */

int evo_range_parse_url(const char *url, evo_range_target *out)
{
    memset(out, 0, sizeof *out);
    if (!url)
        return -1;
    if (strncasecmp(url, "https://", 8) == 0) {
        out->tls = 1;
        url += 8;
    } else if (strncasecmp(url, "http://", 7) == 0) {
        url += 7;
    } else {
        return -1;
    }
    const size_t auth = strcspn(url, "/?#");
    const char *const end = url + auth;
    if (auth == 0 || memchr(url, '@', auth))   /* a login: FFmpeg knows how to send one */
        return -1;
    const char *host = url, *host_end, *port = NULL;
    if (*url == '[') {   /* [IPv6] */
        host = url + 1;
        host_end = memchr(host, ']', (size_t)(end - host));
        if (!host_end || (host_end + 1 < end && host_end[1] != ':'))
            return -1;
        if (host_end + 1 < end)
            port = host_end + 2;
    } else {
        host_end = memchr(host, ':', auth);
        if (host_end)
            port = host_end + 1;
        else
            host_end = end;
        if (port && memchr(port, ':', (size_t)(end - port)))
            return -1;
    }
    const size_t host_n = (size_t)(host_end - host), port_n = port ? (size_t)(end - port) : 0;
    if (host_n == 0 || host_n >= sizeof out->host || port_n >= sizeof out->port)
        return -1;
    memcpy(out->host, host, host_n);
    if (port_n) {
        for (size_t i = 0; i < port_n; i++)
            if (port[i] < '0' || port[i] > '9')
                return -1;
        memcpy(out->port, port, port_n);
    } else {
        snprintf(out->port, sizeof out->port, "%s", out->tls ? "443" : "80");
    }
    /* The path with its query, as it stands in the URL; a #fragment is not sent. */
    const size_t path_n = strcspn(end, "#"), slash = *end != '/';
    if (path_n + slash >= sizeof out->path)
        return -1;
    if (slash)
        out->path[0] = '/';
    memcpy(out->path + slash, end, path_n);
    for (const char *p = out->path; *p; p++)   /* nothing that would end the request line */
        if ((unsigned char)*p <= ' ' || *p == 0x7f)
            return -1;
    for (const char *p = out->host; *p; p++)
        if ((unsigned char)*p <= ' ' || *p == 0x7f)
            return -1;
    return 0;
}

/* The digits at `p`; NULL when there are none, or more than a file's size has. */
static const char *read_num(const char *p, const char *end, int64_t *v)
{
    int64_t n = 0;
    int digits = 0;
    for (; p < end && *p >= '0' && *p <= '9'; p++) {
        if (++digits > 18)
            return NULL;
        n = n * 10 + (*p - '0');
    }
    if (!digits)
        return NULL;
    *v = n;
    return p;
}

static int name_is(const char *line, const char *colon, const char *name)
{
    const size_t n = strlen(name);
    return (size_t)(colon - line) == n && strncasecmp(line, name, n) == 0;
}

static int has_word(const char *p, const char *end, const char *word)
{
    const size_t n = strlen(word);
    for (; p + n <= end; p++)
        if (strncasecmp(p, word, n) == 0)
            return 1;
    return 0;
}

int evo_range_parse_head(const char *head, int n, evo_range_head *out)
{
    memset(out, 0, sizeof *out);
    out->length = out->from = out->to = out->total = -1;
    int64_t status = 0;
    if (n < 13 || strncmp(head, "HTTP/1.", 7) != 0 || head[8] != ' ' ||
        read_num(head + 9, head + 12, &status) != head + 12)
        return -1;
    out->status = (int)status;
    out->close = head[7] == '0';   /* HTTP/1.0 ends with the answer unless it says otherwise */
    const char *const end = head + n;
    const char *line = memchr(head, '\n', (size_t)n);
    while (line && ++line < end) {
        const char *const eol = memchr(line, '\n', (size_t)(end - line));
        if (!eol)
            break;
        const char *stop = eol;
        if (stop > line && stop[-1] == '\r')
            stop--;
        if (stop == line)
            return 0;   /* the empty line: the whole head */
        const char *const colon = memchr(line, ':', (size_t)(stop - line));
        if (colon) {
            const char *v = colon + 1;
            while (v < stop && (*v == ' ' || *v == '\t'))
                v++;
            if (name_is(line, colon, "Content-Length")) {
                read_num(v, stop, &out->length);
            } else if (name_is(line, colon, "Content-Range")) {
                if (stop - v > 6 && strncasecmp(v, "bytes ", 6) == 0) {   /* bytes 0-99/1000, or a "*" for either */
                    const char *p = read_num(v + 6, stop, &out->from);
                    if (p && p < stop && *p == '-')
                        p = read_num(p + 1, stop, &out->to);
                    p = memchr(v, '/', (size_t)(stop - v));
                    if (p)
                        read_num(p + 1, stop, &out->total);
                }
            } else if (name_is(line, colon, "Transfer-Encoding")) {
                out->chunked = has_word(v, stop, "chunked");
            } else if (name_is(line, colon, "Connection")) {
                if (has_word(v, stop, "close"))
                    out->close = 1;
                else if (has_word(v, stop, "keep-alive"))
                    out->close = 0;
            }
        }
        line = eol;
    }
    return -1;
}

int evo_range_first_conns(int64_t bitrate)
{
    const double one = 28e6;   /* 512 KB a round trip of 128 ms, less a wait between chunks */
    const int n = (int)(2.5 * (double)bitrate / one + 0.999);
    return n < 2 ? 2 : n > EVO_RANGE_CONNS ? EVO_RANGE_CONNS : n;
}

int evo_range_chunk_bytes(double rate, int just_here)
{
    double n = rate > 0.0 ? rate * EVO_RANGE_CHUNK_S : (double)EVO_RANGE_CHUNK_FIRST;
    if (just_here && n > EVO_RANGE_CHUNK_FIRST)
        n = EVO_RANGE_CHUNK_FIRST;
    if (n < EVO_RANGE_CHUNK_MIN)
        return EVO_RANGE_CHUNK_MIN;
    return n > EVO_RANGE_CHUNK_MAX ? EVO_RANGE_CHUNK_MAX : (int)n;
}

/* --- a connection -------------------------------------------------------------- */

/* A worker is to drop what it does: everything stops, or its chunk is not wanted. */
static int let_go(const rio_worker *w, const rio_slot *s)
{
    return __atomic_load_n(&w->r->quit, __ATOMIC_ACQUIRE) || __atomic_load_n(&s->cancel, __ATOMIC_ACQUIRE);
}

static void hang_up(rio_worker *w)
{
    if (w->ssl)
        SSL_free(w->ssl);   /* and its BIOs */
    w->ssl = NULL;
    w->in = w->out = NULL;
    if (w->fd >= 0)
        close(w->fd);
    w->fd = -1;
    w->served = 0;
    w->spare_n = 0;
}

static int wait_ready(rio_worker *w, const rio_slot *s, short events, double until)
{
    for (;;) {
        if (let_go(w, s))
            return RIO_LET_GO;
        const double left = until - now_s();
        if (left <= 0.0)
            return RIO_QUIET;
        struct pollfd p = {w->fd, events, 0};
        const int n = poll(&p, 1, left * 1000.0 > RIO_TICK_MS ? RIO_TICK_MS : (int)(left * 1000.0) + 1);
        if (n > 0)
            return RIO_OK;   /* or an error on it, which the call after this one finds */
        if (n < 0)
            usleep(2000);
    }
}

static int send_all(rio_worker *w, const void *data, int n)
{
    const char *p = data;
    while (n > 0) {
        const ssize_t k = send(w->fd, p, (size_t)n, MSG_NOSIGNAL);
        if (k <= 0)
            return RIO_BROKE;
        p += k;
        n -= (int)k;
    }
    return RIO_OK;
}

/* What TLS has to say goes out. */
static int push_out(rio_worker *w)
{
    char b[4096];
    int n;
    while ((n = BIO_read(w->out, b, sizeof b)) > 0)
        if (send_all(w, b, n) != RIO_OK)
            return RIO_BROKE;
    return RIO_OK;
}

/* ...and what the server sent comes in, once there is some. */
static int pull_in(rio_worker *w, const rio_slot *s, double until)
{
    const int rc = wait_ready(w, s, POLLIN, until);
    if (rc != RIO_OK)
        return rc;
    const ssize_t k = recv(w->fd, w->raw, sizeof w->raw, 0);
    if (k <= 0 || BIO_write(w->in, w->raw, (int)k) != (int)k)
        return RIO_BROKE;
    return RIO_OK;
}

/* Some bytes of the answer, as many as are there and `n` at most. */
static int receive(rio_worker *w, const rio_slot *s, void *dst, int n, double until)
{
    if (w->spare_n > 0) {
        const int k = w->spare_n < n ? w->spare_n : n;
        memcpy(dst, w->head + w->spare_at, (size_t)k);
        w->spare_at += k;
        w->spare_n -= k;
        return k;
    }
    for (;;) {
        int rc;
        if (!w->ssl) {
            if ((rc = wait_ready(w, s, POLLIN, until)) != RIO_OK)
                return rc;
            const ssize_t k = recv(w->fd, dst, (size_t)n, 0);
            return k > 0 ? (int)k : RIO_BROKE;
        }
        if (let_go(w, s))   /* (records already here never pass by wait_ready) */
            return RIO_LET_GO;
        ERR_clear_error();
        const int k = SSL_read(w->ssl, dst, n);
        if (k > 0)
            return k;
        const int err = SSL_get_error(w->ssl, k);
        if (push_out(w) != RIO_OK || err != SSL_ERROR_WANT_READ)
            return RIO_BROKE;
        if ((rc = pull_in(w, s, until)) != RIO_OK)
            return rc;
    }
}

static int is_number(const char *host)
{
    return strchr(host, ':') || strspn(host, "0123456789.") == strlen(host);
}

static int dial_one(rio_worker *w, const rio_slot *s, int a)
{
    evo_range_io *r = w->r;
    w->fd = socket(r->addr_family[a], SOCK_STREAM, 0);
    if (w->fd < 0)
        return RIO_BROKE;
    /* Before the connect, which is when the window's scale is settled (JELLY5_RCVBUF_V1). */
    const int window = RIO_WINDOW, one = 1;
    setsockopt(w->fd, SOL_SOCKET, SO_RCVBUF, &window, sizeof window);
    setsockopt(w->fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    const int flags = fcntl(w->fd, F_GETFL, 0);
    const int nonblock = flags >= 0 && fcntl(w->fd, F_SETFL, flags | O_NONBLOCK) == 0;
    if (connect(w->fd, (const struct sockaddr *)&r->addr[a], r->addr_len[a]) != 0) {
        if (!nonblock)
            return RIO_BROKE;
        const int rc = wait_ready(w, s, POLLOUT, now_s() + RIO_CONNECT_S);
        if (rc != RIO_OK)
            return rc;
        int err = 0;
        socklen_t n = sizeof err;
        if (getsockopt(w->fd, SOL_SOCKET, SO_ERROR, &err, &n) != 0 || err != 0)
            return RIO_BROKE;
    }
    if (nonblock && fcntl(w->fd, F_SETFL, flags) < 0)
        return RIO_BROKE;
    const struct timeval tv = {5, 0};   /* (poll() comes first; this is for a poll() that was wrong) */
    setsockopt(w->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(w->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (!r->tls)
        return RIO_OK;

    w->ssl = SSL_new(r->tls);
    BIO *in = BIO_new(BIO_s_mem()), *out = BIO_new(BIO_s_mem());
    if (!w->ssl || !in || !out) {
        BIO_free(in);
        BIO_free(out);
        return RIO_BROKE;
    }
    SSL_set_bio(w->ssl, in, out);
    w->in = in;
    w->out = out;
    SSL_set_connect_state(w->ssl);
    if (!is_number(r->to.host))
        SSL_set_tlsext_host_name(w->ssl, r->to.host);
    const double until = now_s() + RIO_HANDSHAKE_S;
    for (;;) {
        ERR_clear_error();
        const int n = SSL_do_handshake(w->ssl);
        const int err = n == 1 ? SSL_ERROR_NONE : SSL_get_error(w->ssl, n);
        if (push_out(w) != RIO_OK)
            return RIO_BROKE;
        if (n == 1)
            return RIO_OK;
        if (err != SSL_ERROR_WANT_READ)
            return RIO_BROKE;
        const int rc = pull_in(w, s, until);
        if (rc != RIO_OK)
            return rc;
    }
}

static int dial(rio_worker *w, const rio_slot *s)
{
    evo_range_io *r = w->r;
    const int first = __atomic_load_n(&r->addr_ok, __ATOMIC_RELAXED);
    int rc = RIO_BROKE;
    for (int i = 0; i < r->addr_n; i++) {
        const int a = (first + i) % r->addr_n;
        rc = dial_one(w, s, a);
        if (rc == RIO_OK) {
            __atomic_store_n(&r->addr_ok, a, __ATOMIC_RELAXED);
            return rc;
        }
        hang_up(w);
        if (rc == RIO_LET_GO)
            break;
    }
    return rc;
}

/* --- a chunk ------------------------------------------------------------------- */

static void say_why(evo_range_io *r, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    pthread_mutex_lock(&r->lock);
    if (!r->why[0])
        vsnprintf(r->why, sizeof r->why, fmt, ap);
    pthread_mutex_unlock(&r->lock);
    va_end(ap);
}

static int ask(rio_worker *w, int64_t from, int64_t last)
{
    evo_range_io *r = w->r;
    char range[80];
    snprintf(range, sizeof range, "Range: bytes=%lld-%lld\r\n\r\n", (long long)from, (long long)last);
    const int a = (int)strlen(r->request), b = (int)strlen(range);
    if (!w->ssl) {
        char *all = malloc((size_t)(a + b));   /* one piece: the server's first look at it is the whole */
        if (!all)
            return RIO_BROKE;
        memcpy(all, r->request, (size_t)a);
        memcpy(all + a, range, (size_t)b);
        const int rc = send_all(w, all, a + b);
        free(all);
        return rc;
    }
    ERR_clear_error();
    if (SSL_write(w->ssl, r->request, a) != a || SSL_write(w->ssl, range, b) != b)
        return RIO_BROKE;
    return push_out(w);
}

static int read_answer(rio_worker *w, const rio_slot *s, evo_range_head *h)
{
    int n = 0;
    if (w->spare_n > 0)   /* bytes nobody asked for: not a connection to go on with */
        return RIO_BROKE;
    const double until = now_s() + RIO_QUIET_S;
    for (;;) {
        for (int i = 3; i < n; i++) {
            if (memcmp(w->head + i - 3, "\r\n\r\n", 4) != 0)
                continue;
            if (evo_range_parse_head(w->head, i + 1, h) != 0)
                return RIO_BROKE;
            if (h->status < 200) {   /* a 1xx comes before the answer */
                memmove(w->head, w->head + i + 1, (size_t)(n - i - 1));
                n -= i + 1;
                i = 2;
                continue;
            }
            w->spare_at = i + 1;
            w->spare_n = n - i - 1;
            return RIO_OK;
        }
        if (n >= (int)sizeof w->head)
            return RIO_BROKE;
        const int k = receive(w, s, w->head + n, (int)sizeof w->head - n, until);
        if (k < 0)
            return k;
        n += k;
    }
}

/* One request for what is missing of the chunk. RIO_OK: the answer came whole. */
static int fetch_some(rio_worker *w, rio_slot *s, int *got)
{
    evo_range_io *r = w->r;
    const int64_t from = s->start + *got, last = s->start + s->len - 1;
    evo_range_head h;
    int rc;
    if (w->fd < 0 && (rc = dial(w, s)) != RIO_OK)
        return rc;
    if ((rc = ask(w, from, last)) != RIO_OK || (rc = read_answer(w, s, &h)) != RIO_OK)
        return rc;
    if (h.status == 429 || h.status == 503)
        return RIO_BUSY;
    if (h.status >= 500)   /* a front end whose server is away */
        return RIO_BROKE;
    if (h.status != 206) {
        say_why(r, "the server answered %d", h.status);
        return RIO_REFUSED;
    }
    if (h.chunked || h.from != from || h.to < from || h.to > last || (h.total >= 0 && h.total != r->size) ||
        (h.length >= 0 && h.length != h.to - h.from + 1)) {
        say_why(r, "the server sent another part than the one asked for");
        return RIO_REFUSED;
    }
    int left = (int)(h.to - h.from + 1), lately = 0;
    double mark = now_s();
    while (left > 0) {
        const int n = receive(w, s, s->data + *got, left, now_s() + RIO_QUIET_S);
        if (n < 0)
            return n;
        pthread_mutex_lock(&r->lock);
        s->got += n;
        r->received += n;
        pthread_mutex_unlock(&r->lock);
        *got += n;
        left -= n;
        lately += n;
        const double t = now_s();
        if (t - mark >= RIO_CRAWL_S) {
            if (lately < RIO_CRAWL_BYTES && left > RIO_CRAWL_BYTES)
                return RIO_BROKE;   /* a connection this slow is better made anew */
            mark = t;
            lately = 0;
        }
    }
    w->served++;
    w->idle_since = now_s();
    if (h.close)
        hang_up(w);
    return RIO_OK;
}

static void end_chunk(evo_range_io *r, rio_slot *s, int state)
{
    pthread_mutex_lock(&r->lock);
    if (s->cancel)   /* the reader went elsewhere meanwhile: not on the list any more */
        state = SLOT_FREE;
    s->cancel = 0;
    s->state = state;
    pthread_mutex_unlock(&r->lock);
}

static void fetch_chunk(rio_worker *w, rio_slot *s)
{
    evo_range_io *r = w->r;
    const double began = now_s();
    double trouble_since = 0.0;
    int got = 0, pause_ms = 0;
    while (got < s->len) {
        const int kept = w->fd >= 0 && w->served > 0, before = got;
        const int rc = fetch_some(w, s, &got);
        if (rc == RIO_OK)
            continue;   /* the whole of it, or the part the server chose to send */
        hang_up(w);
        if (rc == RIO_LET_GO) {
            end_chunk(r, s, SLOT_FREE);
            return;
        }
        if (rc == RIO_REFUSED) {
            pthread_mutex_lock(&r->lock);
            r->dead = 1;
            pthread_mutex_unlock(&r->lock);
            end_chunk(r, s, SLOT_FAILED);
            return;
        }
        if (got > before) {   /* it had been coming: a new trouble */
            trouble_since = 0.0;
            pause_ms = 0;
        } else if (kept && rc == RIO_BROKE) {   /* the server had closed the connection since: no trouble at all */
            continue;
        }
        const double t = now_s();
        if (trouble_since <= 0.0)
            trouble_since = t;
        if (t - trouble_since > RIO_GIVE_UP_S) {
            say_why(r, "no answer from the server for %.0f s", t - trouble_since);
            end_chunk(r, s, SLOT_FAILED);
            return;
        }
        if (rc == RIO_BUSY) {
            pthread_mutex_lock(&r->lock);
            if (r->want > 1)
                r->want--;
            pthread_mutex_unlock(&r->lock);
            pause_ms = 1000;
        }
        for (int waited = 0; waited < pause_ms && !let_go(w, s); waited += 20)
            usleep(20 * 1000);
        pause_ms = pause_ms ? (pause_ms < 500 ? pause_ms * 2 : 1000) : 250;
    }
    const double took = now_s() - began;
    pthread_mutex_lock(&r->lock);
    if (took > 0.0) {
        const double rate = (double)s->len / took;
        r->rate = r->rate > 0.0 ? r->rate * 0.6 + rate * 0.4 : rate;
    }
    pthread_mutex_unlock(&r->lock);
    end_chunk(r, s, SLOT_READY);
}

/* --- the list (under the lock) --------------------------------------------------- */

static int behind(const evo_range_io *r, int i)
{
    const rio_slot *s = &r->slot[r->order[i]];
    return s->start + s->len <= r->at;
}

/* The next chunk of the file in a slot of its own, on the list and being fetched; NULL
 * when every slot is taken, or the file is. */
static rio_slot *begin_chunk(evo_range_io *r)
{
    if (r->tail < r->at)
        r->tail = r->at;
    if (r->dead || r->tail >= r->size)
        return NULL;
    int k = -1;
    for (int i = 0; i < r->slots && k < 0; i++)
        if (r->slot[i].state == SLOT_FREE)
            k = i;
    /* The oldest, once the reader is past the one after it too: a demuxer goes back a
     * little now and then, and that must not cost a new connection. */
    if (k < 0 && r->n > 1 && behind(r, 1) && r->slot[r->order[0]].state != SLOT_LOADING) {
        k = r->order[0];
        memmove(r->order, r->order + 1, sizeof r->order[0] * (size_t)--r->n);
    }
    if (k < 0)
        return NULL;
    rio_slot *s = &r->slot[k];
    const int len = evo_range_chunk_bytes(r->rate, r->since_jump < r->want);
    s->start = r->tail;
    s->len = r->size - r->tail < len ? (int)(r->size - r->tail) : len;
    s->got = 0;
    s->cancel = 0;
    s->state = SLOT_LOADING;
    r->order[r->n++] = k;
    r->tail += s->len;
    r->since_jump++;
    return s;
}

static rio_slot *slot_at(evo_range_io *r, int64_t at)
{
    for (int i = 0; i < r->n; i++) {
        rio_slot *s = &r->slot[r->order[i]];
        if (at >= s->start && at < s->start + s->len)
            return s;
    }
    return NULL;
}

/* Nothing of what is held or on its way is where the reader goes now. */
static void start_over(evo_range_io *r, int64_t pos)
{
    for (int i = 0; i < r->n; i++) {
        rio_slot *s = &r->slot[r->order[i]];
        if (s->state == SLOT_LOADING)
            __atomic_store_n(&s->cancel, 1, __ATOMIC_RELEASE);
        else
            s->state = SLOT_FREE;
    }
    r->n = 0;
    r->tail = pos;
    r->since_jump = 0;
}

static void *worker_main(void *arg)
{
    rio_worker *w = arg;
    evo_range_io *r = w->r;
    while (!__atomic_load_n(&r->quit, __ATOMIC_ACQUIRE)) {
        rio_slot *s = NULL;
        pthread_mutex_lock(&r->lock);
        if (w->id < r->want)
            s = begin_chunk(r);
        pthread_mutex_unlock(&r->lock);
        if (s) {
            fetch_chunk(w, s);
            continue;
        }
        if (w->fd >= 0 && now_s() - w->idle_since > RIO_IDLE_S)
            hang_up(w);
        usleep(10 * 1000);
    }
    hang_up(w);
    if (r->tls)
        OPENSSL_thread_stop();
    return NULL;
}

static void start_workers(evo_range_io *r)
{
    pthread_mutex_lock(&r->lock);
    const int want = r->want;
    pthread_mutex_unlock(&r->lock);
    while (r->started < want) {
        rio_worker *w = &r->worker[r->started];
        if (evo_thread_create(&w->thread, worker_main, w) != 0)
            break;   /* as many as there are */
        r->started++;
    }
}

/* --- the reader's side ----------------------------------------------------------- */

static int look_up(evo_range_io *r)
{
    struct addrinfo hints, *all = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_INET;   /* all the console's resolver knows */
    if (getaddrinfo(r->to.host, r->to.port, &hints, &all) != 0 || !all) {
        all = NULL;
        hints.ai_family = AF_UNSPEC;
        if (getaddrinfo(r->to.host, r->to.port, &hints, &all) != 0)
            return 0;
    }
    for (const struct addrinfo *a = all; a && r->addr_n < RIO_ADDRS; a = a->ai_next) {
        if (!a->ai_addr || a->ai_addrlen > sizeof r->addr[0])
            continue;
        memcpy(&r->addr[r->addr_n], a->ai_addr, a->ai_addrlen);
        r->addr_len[r->addr_n] = (socklen_t)a->ai_addrlen;
        r->addr_family[r->addr_n] = a->ai_family;
        r->addr_n++;
    }
    freeaddrinfo(all);
    return r->addr_n;
}

static char *request_lines(const evo_range_target *to, const char *user_agent, const char *headers)
{
    const int plain_port = strcmp(to->port, to->tls ? "443" : "80") == 0;
    const int v6 = strchr(to->host, ':') != NULL;
    const char *ua = user_agent && user_agent[0] ? user_agent : "Jelly5";
    const char *more = headers ? headers : "";
    const size_t cap = strlen(to->path) + strlen(to->host) + strlen(ua) + strlen(more) + 128;
    char *s = malloc(cap);
    if (!s)
        return NULL;
    snprintf(s, cap,
             "GET %s HTTP/1.1\r\n"
             "Host: %s%s%s%s%s\r\n"
             "User-Agent: %s\r\n"
             "Accept: */*\r\n"
             "Connection: keep-alive\r\n"
             "%s",
             to->path, v6 ? "[" : "", to->host, v6 ? "]" : "", plain_port ? "" : ":", plain_port ? "" : to->port,
             ua, more);
    return s;
}

evo_range_io *evo_range_open(const evo_range_config *cfg, int64_t pos)
{
    if (!cfg || cfg->size <= 0 || pos < 0 || pos >= cfg->size)
        return NULL;
    evo_range_io *r = calloc(1, sizeof *r);
    if (!r)
        return NULL;
    pthread_mutex_init(&r->lock, NULL);
    r->stop = cfg->stop;
    r->opaque = cfg->opaque;
    r->size = cfg->size;
    r->bitrate = cfg->bitrate;
    r->at = r->tail = pos;
    for (int i = 0; i < EVO_RANGE_CONNS; i++) {
        r->worker[i].r = r;
        r->worker[i].id = i;
        r->worker[i].fd = -1;
    }
    if (evo_range_parse_url(cfg->url, &r->to) != 0 ||
        !(r->request = request_lines(&r->to, cfg->user_agent, cfg->headers)) || look_up(r) == 0)
        goto fail;
    if (r->to.tls && !(r->tls = SSL_CTX_new(TLS_client_method())))
        goto fail;
    while (r->slots < EVO_RANGE_SLOTS && (r->slot[r->slots].data = malloc(EVO_RANGE_CHUNK_MAX)))
        r->slots++;
    if (r->slots < RIO_SLOTS_LEAST)
        goto fail;
    r->want = evo_range_first_conns(cfg->bitrate);
    if (r->want > r->slots - 2)
        r->want = r->slots - 2;
    start_workers(r);
    if (r->started == 0)
        goto fail;
    return r;
fail:
    evo_range_close(r);
    return NULL;
}

/* Every two seconds: the reader waited most of the time and still got less than twice
 * what the file plays at, so one connection more. */
static void meter(evo_range_io *r, int n, double waited)
{
    const double t = now_s();
    if (r->meter_at <= 0.0)
        r->meter_at = t - waited;
    r->meter_bytes += n;
    r->meter_waited += waited;
    const double took = t - r->meter_at;
    if (took < RIO_METER_S)
        return;
    if (r->meter_waited > took / 2 && (double)r->meter_bytes * 8.0 / took < 2.0 * (double)r->bitrate) {
        pthread_mutex_lock(&r->lock);
        if (!r->dead && r->want == r->started && r->want < EVO_RANGE_CONNS && r->want < r->slots - 2)
            r->want++;
        pthread_mutex_unlock(&r->lock);
        start_workers(r);
    }
    r->meter_at = t;
    r->meter_bytes = 0;
    r->meter_waited = 0.0;
}

int evo_range_read(evo_range_io *r, uint8_t *buf, int size)
{
    double waiting_since = 0.0;
    if (size <= 0)
        return EVO_RANGE_FAILED;
    for (;;) {
        pthread_mutex_lock(&r->lock);
        if (r->at >= r->size) {
            pthread_mutex_unlock(&r->lock);
            return EVO_RANGE_END;
        }
        const rio_slot *s = slot_at(r, r->at);
        if (!s && r->at < r->tail)
            start_over(r, r->at);   /* a gap: the reader went back, and on into it */
        if (s) {
            const int held = s->got - (int)(r->at - s->start);
            if (held > 0) {
                /* Copied without the lock: what has come does not change, and the slot is
                 * not taken from under the reader's own place. */
                const int n = held < size ? held : size;
                const uint8_t *from = s->data + (r->at - s->start);
                pthread_mutex_unlock(&r->lock);
                memcpy(buf, from, (size_t)n);
                pthread_mutex_lock(&r->lock);
                r->at += n;
                pthread_mutex_unlock(&r->lock);
                meter(r, n, waiting_since > 0.0 ? now_s() - waiting_since : 0.0);
                return n;
            }
        }
        const int lost = s ? s->state == SLOT_FAILED : r->dead;
        pthread_mutex_unlock(&r->lock);
        if (lost)
            return EVO_RANGE_FAILED;
        if (r->stop && r->stop(r->opaque))
            return EVO_RANGE_STOPPED;
        if (waiting_since <= 0.0)
            waiting_since = now_s();
        usleep(2000);
    }
}

void evo_range_seek(evo_range_io *r, int64_t pos)
{
    pthread_mutex_lock(&r->lock);
    if (pos != r->tail && !slot_at(r, pos))
        start_over(r, pos);
    r->at = pos;
    pthread_mutex_unlock(&r->lock);
    r->meter_at = 0.0;   /* the wait for the first bytes there is not a slow line */
    r->meter_bytes = 0;
    r->meter_waited = 0.0;
}

int evo_range_follow(evo_range_io *r, int64_t pos)
{
    pthread_mutex_lock(&r->lock);
    if (pos > r->at)
        r->at = pos;   /* what is behind it makes room, and nothing more is begun there */
    const rio_slot *s = slot_at(r, pos);
    const int64_t held = s ? s->start + s->got - pos : 0;
    const int lost = held <= 0 && (s ? s->state == SLOT_FAILED : r->dead);
    pthread_mutex_unlock(&r->lock);
    return lost ? -1 : held > 0 ? (int)held : 0;
}

void evo_range_close(evo_range_io *r)
{
    if (!r)
        return;
    __atomic_store_n(&r->quit, 1, __ATOMIC_RELEASE);
    for (int i = 0; i < r->started; i++)
        pthread_join(r->worker[i].thread, NULL);
    if (r->tls)
        SSL_CTX_free(r->tls);
    for (int i = 0; i < r->slots; i++)
        free(r->slot[i].data);
    free(r->request);
    pthread_mutex_destroy(&r->lock);
    free(r);
}

void evo_range_stats(evo_range_io *r, int *busy, int *conns, int64_t *received)
{
    pthread_mutex_lock(&r->lock);
    int n = 0;
    for (int i = 0; i < r->n; i++)
        n += r->slot[r->order[i]].state == SLOT_LOADING;
    if (busy)
        *busy = n;
    if (conns)
        *conns = r->want < r->started ? r->want : r->started;
    if (received)
        *received = r->received;
    pthread_mutex_unlock(&r->lock);
}

const char *evo_range_why(evo_range_io *r)
{
    pthread_mutex_lock(&r->lock);
    memcpy(r->why_said, r->why, sizeof r->why_said);
    pthread_mutex_unlock(&r->lock);
    return r->why_said[0] ? r->why_said : "the bytes did not come";
}

int evo_range_refused(evo_range_io *r)
{
    pthread_mutex_lock(&r->lock);
    const int dead = r->dead;
    pthread_mutex_unlock(&r->lock);
    return dead;
}
