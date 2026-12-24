/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * JELLY5_MANYCONN_V2: one file read over several HTTP connections at once.
 * evo_range_io.h has the why and the rules.
 *
 * What is held of the file is a window: every byte from `keep` to `tail` is here but for
 * the pieces on a list, in file order, that are still to come. Everything about it is
 * under one lock. A worker has a connection of its own, the piece that comes over it now
 * and, once that is nearly here, the one it asked for behind it. It receives into a buffer
 * of its own and hands the bytes over under the lock, where it also learns that a piece
 * has been cut short or is not wanted any more; so nothing is ever written to a place
 * that has become another's. The reader copies from the window without the lock: what is
 * here does not change until it has moved on.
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

/* The window is made of blocks under 1 MB: the console's allocator takes those from
 * flexible memory, which has several hundred MB to spare while a film plays, and
 * anything larger from the direct memory a 4K decoder needs (malloc_shim.c). */
#define RIO_BLOCK        (512 * 1024)
#define RIO_BLOCKS_MOST  ((int)(EVO_RANGE_WINDOW / RIO_BLOCK))
#define RIO_BLOCKS_LEAST 24                /* 12 MB */
#define RIO_BACK         (4 * 1024 * 1024) /* kept behind the reader: a demuxer goes back a little now and then */
#define RIO_PIECES       (EVO_RANGE_CONNS * 5 + 8)

#define RIO_WINDOW       (1024 * 1024)     /* a connection's: asked for; the console grants 512 KB */
#define RIO_RAW_BYTES    (64 * 1024)
#define RIO_BODY_BYTES   (32 * 1024)
#define RIO_HEAD_BYTES   (16 * 1024)
#define RIO_ADDRS        8
#define RIO_TICK_MS      50                /* the longest a wait goes without looking for a stop */
#define RIO_CONNECT_S    5.0
#define RIO_HANDSHAKE_S  8.0
#define RIO_QUIET_S      5.0               /* nothing for so long: the connection is lost (FFmpeg's rw_timeout) */
#define RIO_STUCK_S      2.0               /* ...or for so long in the middle of an answer, while the others bring */
#define RIO_CRAWL_S      3.0               /* ...or next to nothing: under RIO_CRAWL_BYTES in RIO_CRAWL_S, and under a
                                            * quarter of what the others brought each */
#define RIO_CRAWL_BYTES  (96 * 1024)
#define RIO_GIVE_UP_S    10.0              /* a piece that does not come: the longest it is tried for */
#define RIO_IDLE_S       20.0              /* a connection with nothing to fetch is closed after so long */
#define RIO_METER_S      1.0
#define RIO_RATE_S       0.5               /* a connection's speed is taken over so long */
#define RIO_DRAIN        (64 * 1024)       /* so much of an unwanted answer is read and thrown away; more, and the connection goes */
#define RIO_LEAD_S       0.1               /* the next piece is asked for a round trip and this before the last one's end */
#define RIO_LEAD_LEAST   (96 * 1024)
#define RIO_LATE_S       4.0               /* what the reader is at is taken over when it would take so long... */
#define RIO_LATE_HURRY_S 0.7               /* ...or this, while the player has next to nothing */
#define RIO_SPLIT_LEAST  (64 * 1024)
#define RIO_RUN_OUT_S    0.5               /* an unwanted piece that is here in so long is let come: the connection that
                                            * goes on is worth more than one made anew */
#define RIO_NEW_S        1.5               /* a connection is not called slow before it has had so long */
#define RIO_AGAIN_S      60.0              /* a server that asked for less at once is tried with one more after so long */
#define RIO_QUEUE_BROKE  3                 /* the server hung up on so many queued requests, and on more than one in... */
#define RIO_QUEUE_SHARE  8                 /* ...so many: they are asked for one at a time from then on */
#define RIO_QUEUE_QUIET  2                 /* ...and so when so many went unanswered, which costs RIO_QUIET_S each */

/* What the steps of a fetch come to; receive() returns a byte count (> 0) or one of these. */
enum {
    RIO_OK      = 0,
    RIO_BROKE   = -1,   /* the connection or the server went: try again */
    RIO_QUIET   = -2,   /* nothing came in time: the same */
    RIO_LET_GO  = -3,   /* a stop, or the reader went elsewhere */
    RIO_REFUSED = -4,   /* the server's own answer: no use trying again */
    RIO_BUSY    = -5,   /* the server asks for less at once */
};

enum { RUN_OUT = 1, HANG_UP = 2 };

/* A part of the window that is still to come. */
typedef struct rio_piece {
    int64_t at, end;             /* [at, end) is missing; `at` moves on as the bytes come */
    int     by;                  /* the worker that has it, -1 nobody */
    int     gone;                /* off the list; whoever has it lets it RUN_OUT, for nothing, or is to HANG_UP on it */
    double  trouble;             /* since when it has failed to come, 0 not */
    struct rio_piece *next;
} rio_piece;

typedef struct rio_worker {
    evo_range_io *r;
    int       id;
    pthread_t thread;
    /* the connection, its own */
    int       fd;                /* -1: none */
    SSL      *ssl;               /* over in and out, which it owns; NULL for http */
    BIO      *in, *out;
    int       served;            /* answers this connection has brought whole */
    int       midway;            /* in the middle of an answer's body */
    int64_t   total;             /* bytes brought, over all its connections */
    double    idle_since;
    double    asked_at, ended_at;       /* its last request; the end of its last answer */
    int       spare_at, spare_n; /* the start of a body that came with its head, in head[] */
    int64_t   cur_from, cur_to;  /* what was asked for of cur, up to cur_to; 0: not yet */
    int64_t   next_from, next_to;
    char      head[RIO_HEAD_BYTES];
    uint8_t   raw[RIO_RAW_BYTES];   /* TLS records on their way into `in` */
    uint8_t   body[RIO_BODY_BYTES];
    /* under the lock */
    rio_piece *cur, *next;       /* what comes now; what was asked for behind it */
    double    rate;              /* bytes/s it brings, 0 not known */
    double    rate_at;           /* ...and the look at it that is under way */
    int64_t   rate_bytes;
    double    last;              /* when it last brought something, or was asked to */
    double    bringing;          /* seconds it was bringing bytes (evo_range_numbers) */
    int       drop;              /* atomic: a piece of its is gone, it is to hang up */
} rio_worker;

struct evo_range_io {
    evo_range_target to;
    char    *request;         /* every request's lines but Range and the last */
    int    (*stop)(void *);
    int    (*hungry)(void *);
    void    *opaque;
    int64_t  size, bitrate;
    SSL_CTX *tls;
    struct sockaddr_storage addr[RIO_ADDRS];
    socklen_t addr_len[RIO_ADDRS];
    int      addr_family[RIO_ADDRS];
    int      addr_n, addr_ok;   /* addr_ok: the one that answered last */
    uint8_t *block[RIO_BLOCKS_MOST];
    int      blocks;

    pthread_mutex_t lock;
    /* under the lock */
    int64_t  keep, at, tail;    /* the window's first byte; the reader's place; nothing is asked for from here on */
    rio_piece *missing;         /* what is still to come of it, in file order */
    rio_piece *unused;
    rio_piece piece[RIO_PIECES];
    int      since_jump;        /* pieces begun since the reader last went elsewhere */
    int      hurry;             /* the player has next to nothing left */
    int64_t  limit;             /* bytes ahead of the reader's place, 0 none (evo_range_limit) */
    int      want, cap;         /* connections to use; and the most, less once the server said so */
    double   cap_at;            /* when it last did, or was given one more */
    double   rtt;               /* the shortest connect, s; 0 not known */
    int64_t  received;
    double   received_at;
    int      no_queue, queue_ok, queue_broke, queue_quiet;   /* does the server take a request before the last answer's end */
    int      dead;              /* refused: no new pieces */
    double   waiting_since;     /* the reader's, 0 it is not */
    char     why[80];
    double   told_at;           /* evo_range_numbers' last look */
    int64_t  told_bytes;
    double   waited, answers_s;
    int      answers, taken_over, lost;
    /* the reader's own */
    char     why_said[80];
    int      started;           /* workers running */
    double   meter_at, meter_waited;
    int64_t  meter_bytes;
    double   hungry_at;         /* when the player was asked last */
    int      is_hungry;

    int      quit;              /* atomic */
    rio_worker *worker[EVO_RANGE_CONNS];   /* one allocation each: under 1 MB, as the blocks */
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
    const double one = 28e6;   /* 512 KB a round trip of 128 ms, less what is lost on the way */
    const int n = (int)(3.0 * (double)bitrate / one + 0.999);
    return n < 2 ? 2 : n > EVO_RANGE_CONNS ? EVO_RANGE_CONNS : n;
}

int evo_range_piece_bytes(double rate, int hurry)
{
    const double n = rate > 0.0 ? rate * (hurry ? EVO_RANGE_HURRY_S : EVO_RANGE_PIECE_S) : (double)EVO_RANGE_PIECE_FIRST;
    if (n < EVO_RANGE_PIECE_MIN)
        return EVO_RANGE_PIECE_MIN;
    return n > EVO_RANGE_PIECE_MAX ? EVO_RANGE_PIECE_MAX : (int)n;
}

/* --- the window (under the lock) -------------------------------------------------- */

static rio_piece *new_piece(evo_range_io *r, int64_t at, int64_t end, int by)
{
    rio_piece *p = r->unused;
    if (!p)
        return NULL;
    r->unused = p->next;
    memset(p, 0, sizeof *p);
    p->at = at;
    p->end = end;
    p->by = by;
    return p;
}

static void free_piece(evo_range_io *r, rio_piece *p)
{
    p->next = r->unused;
    r->unused = p;
}

static void link_piece(evo_range_io *r, rio_piece *p)
{
    rio_piece **at = &r->missing;
    while (*at && (*at)->at < p->at)
        at = &(*at)->next;
    p->next = *at;
    *at = p;
}

static void unlink_piece(evo_range_io *r, const rio_piece *p)
{
    rio_piece **at = &r->missing;
    while (*at && *at != p)
        at = &(*at)->next;
    if (*at)
        *at = p->next;
}

/* Off the list and wanted by nobody. A worker that has it lets it come when that does not
 * take long - a server that is slow to begin would only be asked to begin again - and hangs
 * up on it otherwise, or when its connection was too slow with it. */
static void let_piece_go(evo_range_io *r, rio_piece *p, int too_slow)
{
    unlink_piece(r, p);
    if (p->by < 0) {
        free_piece(r, p);
        return;
    }
    rio_worker *w = r->worker[p->by];
    const double left = (double)(p->end - p->at);
    p->gone = too_slow || (left > EVO_RANGE_PIECE_FIRST && left > w->rate * RIO_RUN_OUT_S) ? HANG_UP : RUN_OUT;
    if (w->cur == p && p->gone == HANG_UP)   /* (one that waits behind another is found once that one is here) */
        __atomic_store_n(&w->drop, 1, __ATOMIC_RELEASE);
}

static void put_bytes(evo_range_io *r, int64_t at, const uint8_t *from, int n)
{
    while (n > 0) {
        const int in = (int)(at % RIO_BLOCK), k = RIO_BLOCK - in < n ? RIO_BLOCK - in : n;
        memcpy(r->block[(at / RIO_BLOCK) % r->blocks] + in, from, (size_t)k);
        at += k;
        from += k;
        n -= k;
    }
}

/* How many bytes from `pos` on are here. */
static int64_t held_from(const evo_range_io *r, int64_t pos)
{
    if (pos < r->keep || pos >= r->tail)
        return 0;
    for (const rio_piece *p = r->missing; p; p = p->next) {
        if (pos < p->at)
            return p->at - pos;
        if (pos < p->end)
            return 0;
    }
    return r->tail - pos;
}

/* The piece `pos` is in, when it is still to come. */
static const rio_piece *piece_at(const evo_range_io *r, int64_t pos)
{
    const rio_piece *p = r->missing;
    while (p && p->end <= pos)
        p = p->next;
    return p && p->at <= pos ? p : NULL;
}

/* Nothing of what is held or on its way is where the reader goes now. */
static void start_over(evo_range_io *r, int64_t pos)
{
    while (r->missing)
        let_piece_go(r, r->missing, 0);
    r->keep = r->at = r->tail = pos;
    r->since_jump = 0;
}

/* The reader is at `pos`, somewhere in the window; what it leaves far behind makes room. */
static void move_to(evo_range_io *r, int64_t pos)
{
    r->at = pos;
    int64_t keep = pos - RIO_BACK;
    if (keep <= r->keep)
        return;
    while (r->missing && r->missing->end <= keep)
        let_piece_go(r, r->missing, 0);
    /* (one that begins before it is still being written to) */
    r->keep = r->missing && r->missing->at < keep ? r->missing->at : keep;
}

/* --- who fetches what (under the lock) ---------------------------------------------- */

/* What the connection brings at the moment, bytes/s: its speed, or less when it has slowed
 * down since; 0 not known. */
static double rate_now(const rio_worker *w, double t)
{
    const double since = t - w->rate_at;
    if (since < RIO_RATE_S / 2)
        return w->rate;
    const double lately = (double)w->rate_bytes / since;
    return w->rate <= 0.0 || lately < w->rate ? lately : w->rate;
}

/* What the reader comes to first is on its way over a connection that is slow with it. The
 * part of it that `w` would have here sooner becomes w's. */
static rio_piece *relieve(evo_range_io *r, rio_worker *w, double t, int hurry)
{
    rio_piece *p = r->missing;
    while (p && p->end <= r->at)
        p = p->next;
    if (!p || p->by < 0 || p->by == w->id || w->rate <= 0.0)
        return NULL;
    rio_worker *const v = r->worker[p->by];
    if (v->rate <= 0.0 && t - v->rate_at < RIO_NEW_S)
        return NULL;
    /* (one as slow as w itself would only be cut short, and have to connect again) */
    const double left = (double)(p->end - p->at), slow = rate_now(v, t) + 1.0;
    if (slow > w->rate / 2.0)
        return NULL;
    const double first = v->cur && v->cur != p ? (double)(v->cur->end - v->cur->at) : 0.0;   /* what comes over it before p */
    const double takes = (first + left) / slow;
    if (left < 2 * RIO_SPLIT_LEAST || takes < (hurry ? RIO_LATE_HURRY_S : RIO_LATE_S))
        return NULL;
    /* w's own piece comes to its end first, and a request takes a round trip */
    double until = r->rtt > 0.0 ? r->rtt : 0.15;
    if (w->cur && (double)(w->cur->end - w->cur->at) / w->rate > until)
        until = (double)(w->cur->end - w->cur->at) / w->rate;
    double stays = first > 0.0 ? 0.0 : (until + left / w->rate) / (1.0 / slow + 1.0 / w->rate);   /* both done at once */
    if (stays < RIO_SPLIT_LEAST)
        stays = 0.0;
    if (left - stays < RIO_SPLIT_LEAST || until + (left - stays) / w->rate > takes * 0.7)
        return NULL;
    rio_piece *q = new_piece(r, p->at + (int64_t)stays, p->end, w->id);
    if (!q)
        return NULL;
    if (stays > 0.0)
        p->end = q->at;
    else
        let_piece_go(r, p, 1);
    link_piece(r, q);
    r->taken_over++;
    return q;
}

/* The next piece for `w`, on the list as its own; NULL when there is none for it. */
static rio_piece *take(evo_range_io *r, rio_worker *w, double t)
{
    if (r->dead || w->id >= r->want)
        return NULL;
    const int hurry = r->since_jump < r->want || r->hurry;
    double rate = w->rate;
    if (rate <= 0.0) {   /* a new connection: as the others do */
        int n = 0;
        for (int i = 0; i < r->want; i++)
            if (r->worker[i]->rate > 0.0) {
                rate += r->worker[i]->rate;
                n++;
            }
        rate = n ? rate / n : 0.0;
    }
    int64_t len = evo_range_piece_bytes(rate, hurry);
    rio_piece *p = r->missing;
    while (p && p->by >= 0)
        p = p->next;
    if (p) {   /* one that another could not finish */
        if (p->end - p->at > len + EVO_RANGE_PIECE_MIN) {
            rio_piece *rest = new_piece(r, p->at + len, p->end, -1);
            if (rest) {
                rest->trouble = p->trouble;
                p->end = rest->at;
                link_piece(r, rest);
            }
        }
        p->by = w->id;
        return p;
    }
    if ((p = relieve(r, w, t, hurry)))
        return p;
    const int64_t room = r->keep + (int64_t)r->blocks * RIO_BLOCK - r->tail, rest = r->size - r->tail;
    if (rest <= 0 || (room < rest && room < EVO_RANGE_PIECE_MIN))
        return NULL;
    if (r->limit > 0) {
        if (r->tail - r->at >= r->limit)
            return NULL;
        len = EVO_RANGE_PIECE_PEEK;
    }
    if (len > room)
        len = room;
    if (rest < len + (r->limit > 0 ? 0 : EVO_RANGE_PIECE_MIN) && rest <= room)   /* (no crumb at the file's end) */
        len = rest;
    if (!(p = new_piece(r, r->tail, r->tail + len, w->id)))
        return NULL;
    link_piece(r, p);
    r->tail += len;
    r->since_jump++;
    return p;
}

/* A connection's work is over, done or not: what is left of it is anyone's. */
static void give_back(evo_range_io *r, rio_worker *w)
{
    rio_piece *const both[2] = {w->cur, w->next};
    for (int i = 0; i < 2; i++) {
        if (both[i] && both[i]->gone)
            free_piece(r, both[i]);
        else if (both[i])
            both[i]->by = -1;
    }
    w->cur = w->next = NULL;
    w->cur_to = w->next_to = 0;
    __atomic_store_n(&w->drop, 0, __ATOMIC_RELEASE);
}

/* `n` bytes have come over it. */
static void has_brought(evo_range_io *r, rio_worker *w, int n, double t)
{
    r->received += n;
    r->received_at = t;
    w->total += n;
    w->rate_bytes += n;
    if (t - w->last < RIO_RATE_S)
        w->bringing += t - w->last;
    w->last = t;
    if (t - w->rate_at >= RIO_RATE_S) {
        const double rate = (double)w->rate_bytes / (t - w->rate_at);
        w->rate = w->rate > 0.0 ? w->rate * 0.5 + rate * 0.5 : rate;
        w->rate_at = t;
        w->rate_bytes = 0;
    }
}

/* --- a connection -------------------------------------------------------------- */

/* A worker is to drop what it does: everything stops, or its piece is not wanted. */
static int let_go(const rio_worker *w)
{
    return __atomic_load_n(&w->r->quit, __ATOMIC_ACQUIRE) || __atomic_load_n(&w->drop, __ATOMIC_ACQUIRE);
}

/* It has stopped in the middle of an answer while the others bring: TCP is trying ever more
 * rarely to get a packet through, and a connection made anew is there sooner. */
static int stuck(rio_worker *w)
{
    evo_range_io *r = w->r;
    if (!w->midway)
        return 0;
    const double t = now_s();
    pthread_mutex_lock(&r->lock);
    const int is = t - w->last > RIO_STUCK_S && t - r->received_at < RIO_STUCK_S / 4;
    pthread_mutex_unlock(&r->lock);
    return is;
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
    w->midway = 0;
    w->spare_n = 0;
    w->cur_to = w->next_to = 0;   /* what was asked for over it will not come */
}

static int wait_ready(rio_worker *w, short events, double until)
{
    for (;;) {
        if (let_go(w))
            return RIO_LET_GO;
        const double left = until - now_s();
        if (left <= 0.0)
            return RIO_QUIET;
        struct pollfd p = {w->fd, events, 0};
        const int n = poll(&p, 1, left * 1000.0 > RIO_TICK_MS ? RIO_TICK_MS : (int)(left * 1000.0) + 1);
        if (n > 0)
            return RIO_OK;   /* or an error on it, which the call after this one finds */
        if (stuck(w))
            return RIO_QUIET;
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
static int pull_in(rio_worker *w, double until)
{
    const int rc = wait_ready(w, POLLIN, until);
    if (rc != RIO_OK)
        return rc;
    const ssize_t k = recv(w->fd, w->raw, sizeof w->raw, 0);
    if (k <= 0 || BIO_write(w->in, w->raw, (int)k) != (int)k)
        return RIO_BROKE;
    return RIO_OK;
}

/* Some bytes of the answer, as many as are there and `n` at most. */
static int receive(rio_worker *w, void *dst, int n, double until)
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
            if ((rc = wait_ready(w, POLLIN, until)) != RIO_OK)
                return rc;
            const ssize_t k = recv(w->fd, dst, (size_t)n, 0);
            return k > 0 ? (int)k : RIO_BROKE;
        }
        if (let_go(w))   /* (records already here never pass by wait_ready) */
            return RIO_LET_GO;
        ERR_clear_error();
        const int k = SSL_read(w->ssl, dst, n);
        if (k > 0)
            return k;
        const int err = SSL_get_error(w->ssl, k);
        if (push_out(w) != RIO_OK || err != SSL_ERROR_WANT_READ)
            return RIO_BROKE;
        if ((rc = pull_in(w, until)) != RIO_OK)
            return rc;
    }
}

static int is_number(const char *host)
{
    return strchr(host, ':') || strspn(host, "0123456789.") == strlen(host);
}

static int dial_one(rio_worker *w, int a)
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
    const double began = now_s();
    if (connect(w->fd, (const struct sockaddr *)&r->addr[a], r->addr_len[a]) != 0) {
        if (!nonblock)
            return RIO_BROKE;
        const int rc = wait_ready(w, POLLOUT, now_s() + RIO_CONNECT_S);
        if (rc != RIO_OK)
            return rc;
        int err = 0;
        socklen_t n = sizeof err;
        if (getsockopt(w->fd, SOL_SOCKET, SO_ERROR, &err, &n) != 0 || err != 0)
            return RIO_BROKE;
    }
    const double took = now_s() - began;
    pthread_mutex_lock(&r->lock);
    if (r->rtt <= 0.0 || took < r->rtt)
        r->rtt = took;
    pthread_mutex_unlock(&r->lock);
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
        const int rc = pull_in(w, until);
        if (rc != RIO_OK)
            return rc;
    }
}

static int dial(rio_worker *w)
{
    evo_range_io *r = w->r;
    const int first = __atomic_load_n(&r->addr_ok, __ATOMIC_RELAXED);
    int rc = RIO_BROKE;
    for (int i = 0; i < r->addr_n; i++) {
        const int a = (first + i) % r->addr_n;
        rc = dial_one(w, a);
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

/* --- a piece ------------------------------------------------------------------- */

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

/* Asks for what is missing of `p`; *from and *to are what was asked for. */
static int ask(rio_worker *w, const rio_piece *p, int64_t *from, int64_t *to)
{
    evo_range_io *r = w->r;
    pthread_mutex_lock(&r->lock);
    const int64_t a = p->at, b = p->end;
    pthread_mutex_unlock(&r->lock);
    char range[80];
    snprintf(range, sizeof range, "Range: bytes=%lld-%lld\r\n\r\n", (long long)a, (long long)b - 1);
    const int m = (int)strlen(r->request), n = (int)strlen(range);
    int rc;
    if (!w->ssl) {
        char *all = malloc((size_t)(m + n));   /* one piece: the server's first look at it is the whole */
        if (!all)
            return RIO_BROKE;
        memcpy(all, r->request, (size_t)m);
        memcpy(all + m, range, (size_t)n);
        rc = send_all(w, all, m + n);
        free(all);
    } else {
        ERR_clear_error();
        if (SSL_write(w->ssl, r->request, m) != m || SSL_write(w->ssl, range, n) != n)
            return RIO_BROKE;
        rc = push_out(w);
    }
    if (rc != RIO_OK)
        return rc;
    *from = a;
    *to = b;
    return RIO_OK;
}

static int read_answer(rio_worker *w, evo_range_head *h, double *first)
{
    int n = 0;
    *first = 0.0;
    if (w->spare_n > 0) {   /* the end of the last read had the start of this answer in it */
        memmove(w->head, w->head + w->spare_at, (size_t)w->spare_n);
        n = w->spare_n;
        w->spare_n = 0;
        *first = now_s();
    }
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
        const int k = receive(w, w->head + n, (int)sizeof w->head - n, until);
        if (k < 0)
            return k;
        if (*first <= 0.0)
            *first = now_s();
        n += k;
    }
}

/* The rest of an answer nobody wants, when it is short; else the connection goes. */
static void drain(rio_worker *w, int64_t left)
{
    while (left > 0 && left <= RIO_DRAIN) {
        const int n = receive(w, w->body, left < RIO_BODY_BYTES ? (int)left : RIO_BODY_BYTES, now_s() + RIO_STUCK_S);
        if (n < 0)
            break;
        left -= n;
    }
    if (left > 0)
        hang_up(w);
}

/* w->cur is here, or as much of it as the server sent when the next one is already on its
 * way: that one is it now. */
static void go_on_to_next(rio_worker *w)
{
    evo_range_io *r = w->r;
    pthread_mutex_lock(&r->lock);
    rio_piece *p = w->cur;
    if (p->gone) {
        free_piece(r, p);
    } else if (p->at >= p->end) {
        unlink_piece(r, p);
        free_piece(r, p);
    } else {
        p->by = -1;
    }
    __atomic_store_n(&w->drop, 0, __ATOMIC_RELEASE);   /* (that was about the one that has gone) */
    w->cur = w->next;
    w->next = NULL;
    w->cur_from = w->next_from;
    w->cur_to = w->next_to;
    w->next_to = 0;
    const int taken = w->cur && w->cur->gone == HANG_UP;
    if (taken) {
        free_piece(r, w->cur);
        w->cur = NULL;
    }
    pthread_mutex_unlock(&r->lock);
    if (taken)
        hang_up(w);
}

/* One answer for w->cur, and before its end the request for what comes after it. */
static int fetch(rio_worker *w)
{
    evo_range_io *r = w->r;
    evo_range_head h;
    double first;
    int rc;
    if (w->fd < 0 && (rc = dial(w)) != RIO_OK)
        return rc;
    const int queued = w->cur_to > 0;   /* asked for while the one before it came */
    if (!queued) {
        if (w->spare_n > 0)   /* bytes nobody asked for: not a connection to go on with */
            return RIO_BROKE;
        if ((rc = ask(w, w->cur, &w->cur_from, &w->cur_to)) != RIO_OK)
            return rc;
        w->asked_at = now_s();
        w->ended_at = 0.0;
    }
    if ((rc = read_answer(w, &h, &first)) != RIO_OK) {
        if (queued && rc != RIO_LET_GO) {   /* does the server not take them so? */
            pthread_mutex_lock(&r->lock);
            if (rc == RIO_QUIET)
                r->no_queue |= ++r->queue_quiet >= RIO_QUEUE_QUIET;
            else
                r->no_queue |= ++r->queue_broke >= RIO_QUEUE_BROKE && r->queue_ok < r->queue_broke * RIO_QUEUE_SHARE;
            pthread_mutex_unlock(&r->lock);
        }
        return rc;
    }
    if (h.status == 429 || h.status == 503)
        return RIO_BUSY;
    if (h.status >= 500)   /* a front end whose server is away */
        return RIO_BROKE;
    if (h.status != 206) {
        say_why(r, "the server answered %d", h.status);
        return RIO_REFUSED;
    }
    if (h.chunked || h.from != w->cur_from || h.to < h.from || h.to >= w->cur_to || (h.total >= 0 && h.total != r->size) ||
        (h.length >= 0 && h.length != h.to - h.from + 1)) {
        if (queued) {   /* (asked one at a time, it may know which is which) */
            pthread_mutex_lock(&r->lock);
            r->no_queue = 1;
            pthread_mutex_unlock(&r->lock);
            return RIO_BROKE;
        }
        say_why(r, "the server sent another part than the one asked for");
        return RIO_REFUSED;
    }
    pthread_mutex_lock(&r->lock);
    /* What the server took over it: from when it had both the request and the last answer behind it. */
    const double had = w->asked_at + r->rtt > w->ended_at ? w->asked_at + r->rtt : w->ended_at;
    r->answers++;
    r->answers_s += first > had ? first - had : 0.0;
    r->queue_ok += queued;
    pthread_mutex_unlock(&r->lock);

    int64_t left = h.to - h.from + 1, all_at_mark = 0;
    double mark = 0.0;
    int lately = 0, whole = 0;
    w->midway = 1;
    while (left > 0 && !whole) {
        const int n = receive(w, w->body, left < RIO_BODY_BYTES ? (int)left : RIO_BODY_BYTES, now_s() + RIO_QUIET_S);
        if (n < 0)
            return n;
        left -= n;
        lately += n;
        const double t = now_s();
        rio_piece *ask_for = NULL;
        pthread_mutex_lock(&r->lock);
        rio_piece *const p = w->cur;
        const int64_t room = p->end - p->at;
        const int k = n < room ? n : (int)room;
        if (!p->gone && k > 0) {
            put_bytes(r, p->at, w->body, k);
            p->trouble = 0.0;
        }
        p->at += k;
        has_brought(r, w, n, t);
        whole = p->at >= p->end;
        const int64_t rest = p->end - p->at, all = r->received;
        const int each = r->want;
        if (!whole && rest <= left && !w->next && !h.close && !r->no_queue) {
            int64_t lead = (int64_t)(w->rate * (r->rtt + RIO_LEAD_S));
            lead = lead < RIO_LEAD_LEAST ? RIO_LEAD_LEAST : lead;
            if (rest <= lead)
                ask_for = w->next = take(r, w, t);
        }
        pthread_mutex_unlock(&r->lock);
        if (ask_for) {
            if ((rc = ask(w, ask_for, &w->next_from, &w->next_to)) != RIO_OK)
                return rc;
            w->asked_at = t;
        }
        if (mark <= 0.0 || t - mark >= RIO_CRAWL_S) {
            if (mark > 0.0 && lately < RIO_CRAWL_BYTES && rest > RIO_CRAWL_BYTES && lately < (all - all_at_mark) / each / 4)
                return RIO_BROKE;   /* a connection this slow is better made anew */
            mark = t;
            all_at_mark = all;
            lately = 0;
        }
    }
    w->midway = 0;
    w->served++;
    w->ended_at = w->idle_since = now_s();
    if (left > 0)   /* another took the end of it over */
        drain(w, left);
    if (h.close)
        hang_up(w);
    if (whole || w->next_to > 0)
        go_on_to_next(w);
    else
        w->cur_to = 0;   /* the server chose to send a part: the rest is asked for anew */
    return RIO_OK;
}

static void *worker_main(void *arg)
{
    rio_worker *w = arg;
    evo_range_io *r = w->r;
    int pause_ms = 0;
    while (!__atomic_load_n(&r->quit, __ATOMIC_ACQUIRE)) {
        const double t = now_s();
        pthread_mutex_lock(&r->lock);
        if (!w->cur && (w->cur = take(r, w, t))) {
            w->cur_to = 0;
            w->rate_at = w->last = t;
            w->rate_bytes = 0;
        }
        const int has = w->cur != NULL;
        pthread_mutex_unlock(&r->lock);
        if (!has) {
            if (w->fd >= 0 && t - w->idle_since > RIO_IDLE_S)
                hang_up(w);
            usleep(10 * 1000);
            continue;
        }
        const int kept = w->fd >= 0 && w->served > 0;
        const int64_t before = w->total;
        const int rc = fetch(w);
        if (rc == RIO_OK) {
            pause_ms = 0;
            continue;
        }
        hang_up(w);
        const int came = w->total > before;                /* it had been coming: a new trouble */
        const int stale = kept && !came && rc == RIO_BROKE;   /* the server had closed the connection since: none at all */
        pthread_mutex_lock(&r->lock);
        if (rc == RIO_REFUSED)
            r->dead = 1;
        if (rc == RIO_BUSY) {
            if (r->want > 1)
                r->want--;
            r->cap = r->want;
            r->cap_at = now_s();
        }
        if (rc != RIO_LET_GO) {
            r->lost++;
            if (w->cur && !came && !stale && w->cur->trouble <= 0.0)
                w->cur->trouble = t;
        }
        give_back(r, w);
        pthread_mutex_unlock(&r->lock);
        if (came || stale || rc == RIO_LET_GO)
            pause_ms = 0;
        else if (rc == RIO_BUSY)
            pause_ms = 1000;
        for (int waited = 0; waited < pause_ms && !__atomic_load_n(&r->quit, __ATOMIC_ACQUIRE); waited += 20)
            usleep(20 * 1000);
        if (!came && !stale && rc != RIO_LET_GO)
            pause_ms = pause_ms ? (pause_ms < 500 ? pause_ms * 2 : 1000) : 250;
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
        rio_worker *w = r->worker[r->started];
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
    r->hungry = cfg->hungry;
    r->opaque = cfg->opaque;
    r->size = cfg->size;
    r->bitrate = cfg->bitrate;
    r->keep = r->at = r->tail = pos;
    for (int i = RIO_PIECES - 1; i >= 0; i--)
        free_piece(r, &r->piece[i]);
    for (int i = 0; i < EVO_RANGE_CONNS; i++) {
        if (!(r->worker[i] = calloc(1, sizeof *r->worker[i])))
            goto fail;
        r->worker[i]->r = r;
        r->worker[i]->id = i;
        r->worker[i]->fd = -1;
    }
    if (evo_range_parse_url(cfg->url, &r->to) != 0 ||
        !(r->request = request_lines(&r->to, cfg->user_agent, cfg->headers)) || look_up(r) == 0)
        goto fail;
    if (r->to.tls && !(r->tls = SSL_CTX_new(TLS_client_method())))
        goto fail;
    int blocks = cfg->window > 0 && cfg->window < EVO_RANGE_WINDOW ? (int)(cfg->window / RIO_BLOCK) : RIO_BLOCKS_MOST;
    if (blocks < RIO_BLOCKS_LEAST)
        blocks = RIO_BLOCKS_LEAST;
    while (r->blocks < blocks && (r->block[r->blocks] = malloc(RIO_BLOCK)))
        r->blocks++;
    if (r->blocks < RIO_BLOCKS_LEAST)
        goto fail;
    r->cap = EVO_RANGE_CONNS;
    r->want = evo_range_first_conns(cfg->bitrate);
    if (cfg->conns > r->want)
        r->want = cfg->conns < EVO_RANGE_CONNS ? cfg->conns : EVO_RANGE_CONNS;
    r->told_at = now_s();
    start_workers(r);
    if (r->started == 0)
        goto fail;
    return r;
fail:
    evo_range_close(r);
    return NULL;
}

/* Every second: the reader waited a good part of it and all of them together bring less
 * than twice what the file plays at, so two connections more. */
static void meter(evo_range_io *r, double waited)
{
    const double t = now_s();
    r->meter_waited += waited;
    if (r->meter_at > 0.0 && t - r->meter_at < RIO_METER_S)
        return;
    pthread_mutex_lock(&r->lock);
    const int64_t received = r->received;
    if (r->cap < EVO_RANGE_CONNS && t - r->cap_at > RIO_AGAIN_S) {
        r->cap++;
        r->cap_at = t;
    }
    if (r->meter_at > 0.0 && r->meter_waited > (t - r->meter_at) * 0.3 && !r->dead && r->want < r->cap &&
        (double)(received - r->meter_bytes) * 8.0 / (t - r->meter_at) < 2.0 * (double)r->bitrate)
        r->want = r->want + 2 < r->cap ? r->want + 2 : r->cap;
    pthread_mutex_unlock(&r->lock);
    start_workers(r);
    r->meter_at = t;
    r->meter_bytes = received;
    r->meter_waited = 0.0;
}

/* The bytes at the reader's place will not come (under the lock). */
static int is_lost(evo_range_io *r, int64_t pos, double *tried)
{
    const rio_piece *p = piece_at(r, pos);
    *tried = p && p->trouble > 0.0 ? now_s() - p->trouble : 0.0;
    return *tried > RIO_GIVE_UP_S || (r->dead && (!p || p->by < 0));
}

int evo_range_read(evo_range_io *r, uint8_t *buf, int size)
{
    if (size <= 0)
        return EVO_RANGE_FAILED;
    for (;;) {
        const double t = now_s();
        if (r->hungry && t - r->hungry_at > 0.1) {
            r->is_hungry = r->hungry(r->opaque) != 0;
            r->hungry_at = t;
        }
        pthread_mutex_lock(&r->lock);
        r->hurry = r->is_hungry;
        if (r->at >= r->size) {
            pthread_mutex_unlock(&r->lock);
            return EVO_RANGE_END;
        }
        const int64_t held = held_from(r, r->at);
        if (held > 0) {
            /* Copied without the lock: what is here does not change, and the window does not
             * move on from under the reader's own place. */
            const int in = (int)(r->at % RIO_BLOCK);
            int n = held < size ? (int)held : size;
            n = n < RIO_BLOCK - in ? n : RIO_BLOCK - in;
            const uint8_t *from = r->block[(r->at / RIO_BLOCK) % r->blocks] + in;
            pthread_mutex_unlock(&r->lock);
            memcpy(buf, from, (size_t)n);
            pthread_mutex_lock(&r->lock);
            const double waited = r->waiting_since > 0.0 ? now_s() - r->waiting_since : 0.0;
            r->waiting_since = 0.0;
            r->waited += waited;
            move_to(r, r->at + n);
            pthread_mutex_unlock(&r->lock);
            meter(r, waited);
            return n;
        }
        double tried;
        const int lost = is_lost(r, r->at, &tried);
        if (r->waiting_since <= 0.0)
            r->waiting_since = t;
        pthread_mutex_unlock(&r->lock);
        if (lost) {
            say_why(r, "no answer from the server for %.0f s", tried);
            return EVO_RANGE_FAILED;
        }
        if (r->stop && r->stop(r->opaque))
            return EVO_RANGE_STOPPED;
        usleep(2000);
    }
}

void evo_range_seek(evo_range_io *r, int64_t pos)
{
    pthread_mutex_lock(&r->lock);
    if (pos < r->keep || pos > r->tail)
        start_over(r, pos);
    else
        move_to(r, pos);
    r->waiting_since = 0.0;
    pthread_mutex_unlock(&r->lock);
    r->meter_at = 0.0;   /* the wait for the first bytes there is not a slow line */
    r->meter_waited = 0.0;
}

void evo_range_limit(evo_range_io *r, int64_t bytes)
{
    pthread_mutex_lock(&r->lock);
    r->limit = bytes;
    r->since_jump = 0;   /* (the first pieces of what is read on from here are short ones too) */
    pthread_mutex_unlock(&r->lock);
}

int evo_range_follow(evo_range_io *r, int64_t pos)
{
    double tried = 0.0;
    pthread_mutex_lock(&r->lock);
    if (pos > r->tail)
        start_over(r, pos);
    else if (pos > r->at)
        move_to(r, pos);   /* what is behind it makes room, and nothing more is begun there */
    const int64_t held = held_from(r, pos);
    const int lost = held <= 0 && pos >= r->keep && is_lost(r, pos, &tried);
    pthread_mutex_unlock(&r->lock);
    if (lost)
        say_why(r, "no answer from the server for %.0f s", tried);
    return lost ? -1 : (int)held;
}

void evo_range_close(evo_range_io *r)
{
    if (!r)
        return;
    __atomic_store_n(&r->quit, 1, __ATOMIC_RELEASE);
    for (int i = 0; i < r->started; i++)
        pthread_join(r->worker[i]->thread, NULL);
    if (r->tls)
        SSL_CTX_free(r->tls);
    for (int i = 0; i < EVO_RANGE_CONNS; i++)
        free(r->worker[i]);
    for (int i = 0; i < r->blocks; i++)
        free(r->block[i]);
    free(r->request);
    pthread_mutex_destroy(&r->lock);
    free(r);
}

void evo_range_stats(evo_range_io *r, int *busy, int *conns, int64_t *received)
{
    pthread_mutex_lock(&r->lock);
    int n = 0;
    for (int i = 0; i < r->started; i++)
        n += r->worker[i]->cur != NULL;
    if (busy)
        *busy = n;
    if (conns)
        *conns = r->want < r->started ? r->want : r->started;
    if (received)
        *received = r->received;
    pthread_mutex_unlock(&r->lock);
}

void evo_range_numbers(evo_range_io *r, evo_range_counts *out)
{
    memset(out, 0, sizeof *out);
    const double t = now_s();
    pthread_mutex_lock(&r->lock);
    const double took = t - r->told_at > 0.001 ? t - r->told_at : 0.001;
    double waited = r->waited;
    if (r->waiting_since > 0.0) {   /* what it has waited so far counts here, and not again */
        waited += t - r->waiting_since;
        r->waiting_since = t;
    }
    out->conns = r->want < r->started ? r->want : r->started;
    for (int i = 0; i < r->started; i++) {
        out->bringing += r->worker[i]->bringing / took;
        r->worker[i]->bringing = 0.0;
    }
    out->mbps = (double)(r->received - r->told_bytes) * 8.0 / took / 1e6;
    out->waited = waited < took ? waited / took : 1.0;
    out->ahead = held_from(r, r->at);
    out->window = (int64_t)r->blocks * RIO_BLOCK;
    out->rtt_ms = (int)(r->rtt * 1000.0 + 0.5);
    out->answer_ms = r->answers ? (int)(r->answers_s / r->answers * 1000.0 + 0.5) : -1;
    out->taken_over = r->taken_over;
    out->lost = r->lost;
    r->told_at = t;
    r->told_bytes = r->received;
    r->waited = r->answers_s = 0.0;
    r->answers = r->taken_over = r->lost = 0;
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
