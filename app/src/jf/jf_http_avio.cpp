/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * jf::http_request on FFmpeg's HTTP protocol (avio). FFmpeg reports 4xx/5xx
 * as open errors, which are mapped back to status codes here.
 *
 * JELLY5_KEEPALIVE_V1: over a kept connection first (keep_http.h); it answers
 * as this does. What that cannot do goes the old way.
 */
#include "jf_http.h"
#include "keep_http.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>

extern "C" {
#include <libavformat/avio.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
#include <libavutil/opt.h>
}

namespace jf {
namespace {

int status_of_error(int rc)
{
    switch (rc) {
    case AVERROR_HTTP_BAD_REQUEST:  return 400;
    case AVERROR_HTTP_UNAUTHORIZED: return 401;
    case AVERROR_HTTP_FORBIDDEN:    return 403;
    case AVERROR_HTTP_NOT_FOUND:    return 404;
    case AVERROR_HTTP_OTHER_4XX:    return 499;
    case AVERROR_HTTP_SERVER_ERROR: return 500;
    default:                        return 0;
    }
}

/* FFmpeg's binary post_data option takes hex when set through a dictionary. */
std::string hex_of(const std::string &s)
{
    static const char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() * 2);
    for (unsigned char c : s) {
        out += digits[c >> 4];
        out += digits[c & 15];
    }
    return out;
}

std::string words_of(int rc)
{
    char err[128];
    av_strerror(rc, err, sizeof err);
    return err;
}

/* At most 16 MB: a wrong address that serves something huge (or endless)
 * must not take the console's memory (an allocation failure aborts). */
constexpr size_t kMaxBody = 16u << 20;

/* false: it is for FFmpeg. */
bool over_kept_connection(const std::string &method, const std::string &url, const std::string &head,
                          const std::string &body, int timeout_s, HttpResponse *res)
{
    keep_http_answer a;
    const int rc = keep_http(method.c_str(), url.c_str(), head.empty() ? nullptr : head.c_str(), body.data(), body.size(),
                             timeout_s * 1000, kMaxBody, &a);
    if (rc == KEEP_HTTP_NOT_HERE) {
        keep_http_free(&a);
        return false;
    }
    if (rc == KEEP_HTTP_NO_ANSWER) {
        res->error = a.timed_out ? words_of(AVERROR(ETIMEDOUT)) : a.why;
    } else if (a.status >= 200 && a.status < 300) {
        res->status = 200;   /* as below: no 2xx detail */
        for (const char *c = a.cookies; c && *c;) {
            const char *const end = std::strchr(c, '\n');
            res->cookies.push_back(std::string(c, end ? (size_t)(end - c) : std::strlen(c)));
            c = end ? end + 1 : nullptr;
        }
        if (a.too_long) {    /* cut short: not an answer to read as one */
            res->status = 0;
            res->error = "response larger than 16 MB";
        } else if (a.len) {
            res->body.assign((const char *)a.body, a.len);
        }
    } else {
        const int e = a.status == 400   ? AVERROR_HTTP_BAD_REQUEST
                      : a.status == 401 ? AVERROR_HTTP_UNAUTHORIZED
                      : a.status == 403 ? AVERROR_HTTP_FORBIDDEN
                      : a.status == 404 ? AVERROR_HTTP_NOT_FOUND
                      : a.status >= 500 ? AVERROR_HTTP_SERVER_ERROR
                                        : AVERROR_HTTP_OTHER_4XX;
        res->status = status_of_error(e);
        res->error = words_of(e);
    }
    keep_http_free(&a);
    return true;
}

} // namespace

HttpResponse http_request(const std::string &method, const std::string &url,
                          const std::vector<std::string> &headers, const std::string &body,
                          int timeout_s)
{
    HttpResponse res;
    std::string head;
    for (const auto &h : headers)
        head += h + "\r\n";
    if (!body.empty())
        head += "Content-Type: application/json\r\n";
    if (over_kept_connection(method, url, head, body, timeout_s, &res))
        return res;
    AVDictionary *opts = nullptr;
    av_dict_set_int(&opts, "timeout", (int64_t)timeout_s * 1000000, 0);
    av_dict_set_int(&opts, "rw_timeout", (int64_t)timeout_s * 1000000, 0);
    av_dict_set(&opts, "method", method.c_str(), 0);
    av_dict_set(&opts, "reconnect", "0", 0);
    if (!body.empty())
        av_dict_set(&opts, "post_data", hex_of(body).c_str(), 0);
    if (!head.empty())
        av_dict_set(&opts, "headers", head.c_str(), 0);

    AVIOContext *io = nullptr;
    const int rc = avio_open2(&io, url.c_str(), AVIO_FLAG_READ, nullptr, &opts);
    av_dict_free(&opts);
    if (rc < 0) {
        res.status = status_of_error(rc);
        res.error = words_of(rc);
        return res;
    }
    /* The cookies the server set: FFmpeg's http protocol keeps them, one
     * Set-Cookie value per line, in its "cookies" option (as hls.c reads them). */
    uint8_t *cookies = nullptr;
    if (av_opt_get(io, "cookies", AV_OPT_SEARCH_CHILDREN, &cookies) >= 0 && cookies) {
        const std::string all = (const char *)cookies;
        av_free(cookies);
        for (size_t from = 0; from < all.size();) {
            size_t to = all.find('\n', from);
            if (to == std::string::npos)
                to = all.size();
            if (to > from)
                res.cookies.push_back(all.substr(from, to - from));
            from = to + 1;
        }
    }
    /* (not on the stack: thread_stack.h) */
    const std::unique_ptr<unsigned char[]> buf(new unsigned char[8192]);
    int n;
    while (res.body.size() < kMaxBody && (n = avio_read(io, buf.get(), 8192)) > 0)
        res.body.append((const char *)buf.get(), (size_t)n);
    avio_closep(&io);
    if (res.body.size() >= kMaxBody) {   /* cut short: not an answer to read as one */
        res.body.clear();
        res.status = 0;
        res.error = "response larger than 16 MB";
        return res;
    }
    res.status = 200;   /* avio exposes no 2xx detail; 204 arrives as an empty 200 */
    return res;
}

} // namespace jf
