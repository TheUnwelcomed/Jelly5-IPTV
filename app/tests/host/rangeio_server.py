#!/usr/bin/env python3
"""Jelly5 - Jellyfin for PS5
SPDX-License-Identifier: GPL-3.0-or-later

A file server that is far away, for the host tests of JELLY5_MANYCONN_V2 (rangeio.sh,
fileio.sh): every connection carries one window a round trip, after TCP's slow start,
as the console's do. And it can misbehave, one way per path:

  /ok       nothing wrong
  /close    ends the connection after every answer
  /cut      breaks off in the middle of every third answer
  /stall    every fifth answer stops in the middle and sends nothing more
  /pieces   the answer's head comes in small pieces, after a 100 Continue
  /short    sends at most 300000 bytes of what was asked for
  /busy     answers 503 while more than two answers are under way
  /norange  ignores Range and sends the whole file with a 200
  /other    sends another part of the file than was asked for
  /gone     answers 404 from the fourth request on
  /none     answers 404
  /whole    answers 404 to a request for a part with an end (which FFmpeg never makes)
  /late     answers a request for a part with an end only after 3 s, once per connection
  /mute     never answers one
  /deaf     loses a request that comes before the last answer has ended
  /hasty    ends the connection after an answer when another request came before its end
  /lame     every fourth connection brings a thirtieth of what the others do
  /away     from the sixth request on: breaks everything off and refuses every
            connection, for a while

A path may carry its round trip and window: /ok?rtt=20&win=65536 (ms, bytes); 0 for
either means no such limit. /away also takes from= (which request) and for= (seconds).
Prints its port. GET /stats: how many requests and connections there were since the
last one, and how many answers at once.
"""
import argparse
import os
import socket
import ssl
import struct
import sys
import threading
import time
from urllib.parse import parse_qs, urlsplit


class State:
    def __init__(self):
        self.lock = threading.Lock()
        self.requests = 0
        self.connections = 0
        self.under_way = 0
        self.most = 0
        self.away_until = 0.0
        self.away_done = False


STATE = State()
ARGS = None
SIZE = 0


def away():
    return time.monotonic() < STATE.away_until


def early(raw):
    """Takes in, for nothing, what came over the connection already."""
    raw.setblocking(False)
    try:
        return len(raw.recv(65536)) > 0
    except BlockingIOError:
        return False
    finally:
        raw.setblocking(True)


def paced(send, read, n, rtt, win, pace, stop_at=None):
    """Sends n bytes a window a round trip; pace keeps the connection's congestion window."""
    left = n
    while left > 0:
        if away():
            raise StopIteration
        if pace["last"] and time.monotonic() - pace["last"] > 1.0:   # idle: slow start again
            pace["cwnd"] = 14600
        burst = min(left, pace["cwnd"]) if win else min(left, 1 << 20)
        began = time.monotonic()
        k = burst
        while k > 0:
            data = read(min(k, 1 << 18))
            if not data:
                return
            if stop_at is not None and n - left + (burst - k) + len(data) > stop_at:
                send(data[: max(0, stop_at - (n - left + (burst - k)))])
                raise StopIteration
            if k == left and len(data) == k and pace["how"] in ("deaf", "hasty"):
                pace["early"] = early(pace["raw"])   # the answer's last bytes go out after this
            send(data)
            k -= len(data)
        left -= burst
        pace["last"] = time.monotonic()
        if win:
            pace["cwnd"] = min(win, pace["cwnd"] * 2)
            if left > 0:
                rest = rtt - (time.monotonic() - began)
                if rest > 0:
                    time.sleep(rest)


def reset(sock):
    """Close with a RST rather than a FIN."""
    try:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    except OSError:
        pass


def serve(raw, ctx):
    with STATE.lock:
        STATE.connections += 1
        number = STATE.connections
    f = open(ARGS.file, "rb")
    sock = raw
    pace = {"cwnd": 14600, "last": 0.0, "number": number, "raw": raw, "early": False, "how": ""}
    try:
        raw.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        if ctx:
            time.sleep(ARGS.rtt / 1000.0)
            sock = ctx.wrap_socket(raw, server_side=True)
        buf = b""
        while True:
            while b"\r\n\r\n" not in buf:
                more = sock.recv(65536)
                if not more:
                    return
                buf += more
            head, buf = buf.split(b"\r\n\r\n", 1)
            if not answer(sock, raw, f, head.decode("latin-1"), pace):
                return
            if pace["how"] in ("deaf", "hasty"):
                if pace["early"] and pace["how"] == "hasty":
                    return
                buf = b""
    except (OSError, ssl.SSLError, ValueError):
        pass
    finally:
        f.close()
        try:
            sock.close()
        except OSError:
            pass


def answer(sock, raw, f, head, pace):
    lines = head.split("\r\n")
    path = lines[0].split(" ")[1]
    fields = {}
    for line in lines[1:]:
        k, _, v = line.partition(":")
        fields[k.strip().lower()] = v.strip()
    url = urlsplit(path)
    query = parse_qs(url.query)
    how = url.path.strip("/")
    if how == "stats":
        with STATE.lock:
            body = ("%d %d %d\n" % (STATE.requests, STATE.connections, STATE.most)).encode()
            STATE.requests = STATE.connections = STATE.most = 0
            STATE.away_done = False
        sock.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % len(body) + body)
        return True
    rtt = float(query.get("rtt", [ARGS.rtt])[0]) / 1000.0
    win = int(query.get("win", [ARGS.window])[0])
    pace["how"] = how
    pace["early"] = False
    if how == "lame" and pace["number"] % 4 == 1:
        win = max(1460, win // 30)
        pace["cwnd"] = min(pace["cwnd"], win)
    with STATE.lock:
        STATE.requests += 1
        number = STATE.requests
        STATE.under_way += 1
        under_way = STATE.under_way
        STATE.most = max(STATE.most, under_way)
    try:
        if rtt:
            time.sleep(rtt)
        if how == "away" and number >= int(query.get("from", [6])[0]):
            with STATE.lock:
                if not STATE.away_done:
                    STATE.away_done = True
                    STATE.away_until = time.monotonic() + float(query.get("for", [3])[0])
        return send_file(sock, raw, f, fields, how, number, under_way, rtt, win, pace)
    finally:
        with STATE.lock:
            STATE.under_way -= 1


def send_file(sock, raw, f, fields, how, number, under_way, rtt, win, pace):
    if how == "none" or (how == "gone" and number > 3):
        sock.sendall(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n")
        return True
    if how == "busy" and under_way > 2:
        sock.sendall(b"HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
        return False
    if away():
        reset(raw)
        return False
    first, last = 0, SIZE - 1
    asked = fields.get("range", "")
    if how == "whole" and asked and not asked.endswith("-"):
        sock.sendall(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n")
        return True
    if how == "mute" and asked and not asked.endswith("-"):
        time.sleep(30)
        return False
    if how == "late" and asked and not asked.endswith("-") and not pace.get("met"):
        pace["met"] = True
        time.sleep(3)
    if asked.startswith("bytes=") and how != "norange":
        a, _, b = asked[6:].partition("-")
        first = int(a)
        last = min(int(b), SIZE - 1) if b else SIZE - 1
        if first >= SIZE:
            sock.sendall(b"HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */%d\r\nContent-Length: 0\r\n\r\n" % SIZE)
            return True
        if how == "short":
            last = min(last, first + 299999)
        if how == "other":
            first = max(0, first - 1000)
        head = "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes %d-%d/%d\r\n" % (first, last, SIZE)
    else:
        head = "HTTP/1.1 200 OK\r\n"
    n = last - first + 1
    kind = {".mp4": "video/mp4", ".ts": "video/mp2t"}.get(os.path.splitext(ARGS.file)[1], "video/x-matroska")
    head += "Content-Length: %d\r\nAccept-Ranges: bytes\r\nContent-Type: %s\r\n" % (n, kind)
    head += "Connection: close\r\n\r\n" if how == "close" else "\r\n"
    if how == "pieces":
        for piece in ("HTTP/1.1 100 Continue\r\n\r\n", head[:9], head[9:40], head[40:-3], head[-3:]):
            sock.sendall(piece.encode())
            time.sleep(0.003)
    else:
        sock.sendall(head.encode())
    f.seek(first)
    stop_at = None
    if how == "cut" and number % 3 == 0:
        stop_at = n * (number * 37 % 90 + 5) // 100
    if how == "stall" and number % 5 == 0:
        stop_at = n // 2
    try:
        paced(sock.sendall, f.read, n, rtt, win, pace, stop_at)
    except StopIteration:
        if how == "stall":
            time.sleep(30)
        else:
            reset(raw)
        return False
    return how != "close"


def main():
    global ARGS, SIZE
    p = argparse.ArgumentParser()
    p.add_argument("--file", required=True)
    p.add_argument("--rtt", type=float, default=0, help="ms")
    p.add_argument("--window", type=int, default=0, help="bytes a round trip, 0 no limit")
    p.add_argument("--cert")
    p.add_argument("--key")
    ARGS = p.parse_args()
    SIZE = os.path.getsize(ARGS.file)
    ctx = None
    if ARGS.cert:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(ARGS.cert, ARGS.key)
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", 0))
    s.listen(64)
    print(s.getsockname()[1], flush=True)
    while True:
        c, _ = s.accept()
        if away():
            reset(c)
            c.close()
            continue
        threading.Thread(target=serve, args=(c, ctx), daemon=True).start()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
