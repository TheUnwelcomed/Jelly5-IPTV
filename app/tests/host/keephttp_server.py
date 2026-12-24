#!/usr/bin/env python3
"""Jelly5 - Jellyfin for PS5
SPDX-License-Identifier: GPL-3.0-or-later

A server for keephttp.sh: it keeps its connections, and misbehaves one way per path.

  /echo      the request itself, as it came
  /big?n=    n bytes, each the low byte of its place
  /chunks?n= the same in chunks of odd sizes
  /packed?n= the same, gzip; /packedchunks both; /badpack gzip that breaks off, whole by its length
  /until?n=  no length: the end of the connection is the end
  /status?n= that status, with a body
  /none      204
  /moved     302 to /echo
  /cookies   two of them
  /slow?s=   answers after so many seconds
  /mute      after its first answer on a connection it never says a word again
  /last      answers and hangs up without having said so
  /drop      hangs up instead of answering, when the connection has been used before
  /half      breaks off in the middle
  /hint      a 103 before the answer
  /endless   no end
  /garbage   not HTTP
  /stats     "requests connections" so far, over a connection that is counted too
Prints its port."""
import argparse
import gzip
import socket
import ssl
import threading
import time
from urllib.parse import parse_qs, urlsplit

LOCK = threading.Lock()
REQUESTS = CONNECTIONS = 0


def data(n):
    return bytes(i & 255 for i in range(256)) * (n // 256) + bytes(i & 255 for i in range(n % 256))


def answer(status, body, more=""):
    return (f"HTTP/1.1 {status}\r\nContent-Length: {len(body)}\r\n{more}\r\n").encode() + body


def chunked(body, more=""):
    out, at, k = f"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n{more}\r\n".encode(), 0, 1
    while at < len(body):
        part = body[at:at + k]
        out += f"{len(part):x};x=y\r\n".encode() + part + b"\r\n"
        at += k
        k = k * 7 % 9001 + 1
    return out + b"0\r\nX-After: 1\r\n\r\n"


def serve(raw, tls):
    global REQUESTS, CONNECTIONS
    try:
        s = tls.wrap_socket(raw, server_side=True) if tls else raw
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        with LOCK:
            CONNECTIONS += 1
        buf, number, was = b"", 0, ""
        while True:
            while b"\r\n\r\n" not in buf:
                k = s.recv(65536)
                if not k:
                    return
                buf += k
            head, buf = buf.split(b"\r\n\r\n", 1)
            length = 0
            for line in head.split(b"\r\n"):
                if line.lower().startswith(b"content-length:"):
                    length = int(line.split(b":")[1])
            while len(buf) < length:
                buf += s.recv(65536)
            body, buf = buf[:length], buf[length:]
            number += 1
            with LOCK:
                REQUESTS += 1
            path = head.split(b" ")[1].decode()
            u = urlsplit(path)
            q = {k: v[0] for k, v in parse_qs(u.query).items()}
            n = int(q.get("n", 1000))
            if was == "/mute":
                time.sleep(30)
                return
            was = u.path
            if u.path == "/echo":
                s.sendall(answer("200 OK", head + b"\r\n\r\n" + body))
            elif u.path == "/big":
                s.sendall(answer("200 OK", data(n)))
            elif u.path == "/chunks":
                s.sendall(chunked(data(n)))
            elif u.path == "/packed":
                s.sendall(answer("200 OK", gzip.compress(data(n)), "Content-Encoding: gzip\r\n"))
            elif u.path == "/packedchunks":
                s.sendall(chunked(gzip.compress(data(n)), "content-encoding: GZIP\r\n"))
            elif u.path == "/badpack":
                s.sendall(answer("200 OK", gzip.compress(data(n))[:-20], "Content-Encoding: gzip\r\n"))
            elif u.path == "/until":
                s.sendall(b"HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n" + data(n))
                return
            elif u.path == "/status":
                s.sendall(answer(f"{n} What", b"why not"))
            elif u.path == "/none":
                s.sendall(b"HTTP/1.1 204 No Content\r\n\r\n")
            elif u.path == "/moved":
                s.sendall(answer("302 Found", b"", "Location: /echo\r\n"))
            elif u.path == "/cookies":
                s.sendall(answer("200 OK", b"ok", "Set-Cookie: a=1; Path=/; HttpOnly\r\nset-cookie:  b=2\r\n"))
            elif u.path == "/slow":
                time.sleep(float(q.get("s", 1)))
                s.sendall(answer("200 OK", b"at last"))
            elif u.path == "/last":
                s.sendall(answer("200 OK", b"bye"))
                return
            elif u.path == "/drop":
                if number > 1:
                    return
                s.sendall(answer("200 OK", b"first"))
            elif u.path == "/half":
                s.sendall(answer("200 OK", data(n))[:n // 2])
                return
            elif u.path == "/hint":
                s.sendall(b"HTTP/1.1 103 Early Hints\r\nLink: </x>\r\n\r\n")
                time.sleep(0.05)
                s.sendall(answer("200 OK", b"hinted"))
            elif u.path == "/endless":
                s.sendall(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n")
                while True:
                    s.sendall(b"10000\r\n" + b"x" * 65536 + b"\r\n")
            elif u.path == "/garbage":
                s.sendall(b"SSH-2.0-what are you doing here\r\n\r\n")
                return
            elif u.path == "/stats":
                with LOCK:
                    s.sendall(answer("200 OK", f"{REQUESTS} {CONNECTIONS}".encode()))
            else:
                s.sendall(answer("200 OK", b"{}"))
    except (OSError, ssl.SSLError):
        pass
    finally:
        raw.close()


p = argparse.ArgumentParser()
p.add_argument("--cert")
p.add_argument("--key")
p.add_argument("--bind", default="127.0.0.1")
p.add_argument("--port", type=int, default=0)
a = p.parse_args()
ctx = None
if a.cert:
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(a.cert, a.key)
l = socket.socket()
l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
l.bind((a.bind, a.port))
l.listen(128)
print(l.getsockname()[1], flush=True)
while True:
    c, _ = l.accept()
    threading.Thread(target=serve, args=(c, ctx), daemon=True).start()
