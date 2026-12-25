#!/usr/bin/env python3
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Jelly5-IPTV, JELLY5_STACKS_V1: does every thread of the built app have room for what it does?
#
#   python3 stack-check.py app/build/llvm-pie.elf app/src        (LLVM_OBJDUMP=... for another one)
#
# On the console a thread has 64 KB of stack unless it asks for more; on a computer it has 8 MB, so
# no test there finds one that is too small. On 2026-12-24 one went 69 KB deep, and the app was gone
# before its first screen. This reads the finished program: what each function takes of the stack,
# whom it calls, and so how deep each thread can go. Calls through pointers (FFmpeg's protocols,
# OpenSSL's methods) are not seen, so a thread may use a part of what it has by this count, and the
# rest is for those. Exit 3: a thread goes too deep, or one is started without saying how much it
# is to have. Anything else that is not 0: it could not be measured, which says nothing about the app.
import bisect
import os
import re
import shutil
import subprocess
import sys

KB = 1024
sys.setrecursionlimit(1000000)


def give(why):
    print("stack check: not measured: " + why)
    sys.exit(2)


if len(sys.argv) != 3:
    give("stack-check.py APP.elf SRC")
elf, src = sys.argv[1:]
objdump = os.environ.get("LLVM_OBJDUMP") or shutil.which("llvm-objdump") or shutil.which("objdump")
if not objdump:
    give("no llvm-objdump here")
try:
    own = int(eval(re.search(r"#define JELLY5_THREAD_STACK \(([0-9u* ]+)\)", open(os.path.join(src, "thread_stack.h")).read()).group(1).replace("u", "")))
except (OSError, AttributeError):
    give("thread_stack.h does not say how much a thread gets")

# --- the sources: every thread says how much it is to have
bad = []
small = {"rumble_stop_main", "shot_send"}       # 64 KB on purpose, or enough for what they do
for at, _, files in os.walk(src):
    for name in files:
        if not name.endswith((".c", ".cpp", ".h", ".inc")) or name == "thread_stack.h":
            continue
        text = re.sub(r"//[^\n]*|/\*.*?\*/", "", open(os.path.join(at, name), errors="replace").read(), flags=re.S)
        for m in re.finditer(r"std::thread\s*[({]|std::async|pthread_create\s*\(([^;]*?)\)", text):
            call = " ".join(m.group(0).split())
            if not any(s in call for s in small):
                bad.append("%s: %s ... : use jelly5::spawn, jelly5::run_all or jelly5_thread (thread_stack.h)" % (os.path.relpath(os.path.join(at, name), src), call[:60]))

# --- the program: each function's frame, and whom it calls
head = re.compile(r"^([0-9a-f]{8,16}) <(.*)>:$")
less = re.compile(r"\bsubq?\s+\$0x([0-9a-f]+), %rsp|\bleaq?\s+-0x([0-9a-f]+)\(%rsp\), %rsp")
goes = re.compile(r"\b(call|jmp|j[a-z]+)q?\s+(?:0x)?([0-9a-f]+)\s+<")
names, frame, calls, tails = {}, {}, {}, {}
cur, pushes = None, 0
try:
    run = subprocess.Popen([objdump, "-d", "--no-show-raw-insn", elf], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True, encoding="utf-8", errors="replace")
except OSError as e:
    give(str(e))
for line in run.stdout:
    if line[:1] == "0" or line[:1] in "123456789abcdef":
        m = head.match(line)
        if m:
            cur = int(m.group(1), 16)
            names[cur], frame[cur], calls[cur], tails[cur], pushes = m.group(2), 8, set(), set(), 0
            continue
    if cur is None:
        continue
    if "%rsp" in line:
        m = less.search(line)
        if m:
            frame[cur] = max(frame[cur], 8 + 8 * pushes + int(m.group(1) or m.group(2), 16))
    elif "push" in line and pushes < 7:
        pushes += 1
        frame[cur] = max(frame[cur], 8 + 8 * pushes)
    elif "call" in line or "\tj" in line:
        m = goes.search(line)
        if m:
            (calls if m.group(1) == "call" else tails)[cur].add(int(m.group(2), 16))
if run.wait() != 0 or len(names) < 1000:
    give("%s could not read %s" % (os.path.basename(objdump), elf))
starts = sorted(names)


def owner(a):
    i = bisect.bisect_right(starts, a) - 1
    return starts[i] if i >= 0 else None


known, below = {}, {}


def depth(a, above=frozenset()):
    """How deep it gets from here, and through whom; a loop is gone round once."""
    if a in known:
        return known[a]
    most, over = frame[a], None
    here = above | {a}
    for c in calls[a]:
        c = owner(c)
        if c is not None and c not in here:
            d = frame[a] + depth(c, here)
            if d > most:
                most, over = d, c
    for c in tails[a]:                           # a jump to another function: this one's frame is gone by then
        if c in names and c not in here:
            d = depth(c, here)
            if d > most:
                most, over = d, c
    known[a], below[a] = most, over
    return most


def way(a):
    out, seen = [], set()
    while a is not None and a not in seen:
        seen.add(a)
        out.append((names[a], frame[a]))
        a = below.get(a)
    try:
        plain = subprocess.run([shutil.which("llvm-cxxfilt") or "c++filt"], input="\n".join(n for n, _ in out), stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, universal_newlines=True).stdout.splitlines()
    except OSError:
        plain = []
    plain = plain if len(plain) == len(out) else [n for n, _ in out]
    return " > ".join("%s (%d)" % (re.sub(r"\(anonymous namespace\)::", "", p)[:64], f) for p, (_, f) in zip(plain, out))


# --- the threads: what each has, and how much of that it may use by this count
found, deepest = 0, (0, None)
for a in starts:
    n = names[a]
    job = n.startswith("_ZNSt3__110__function6__func") and n.endswith("EclEv")          # spawn's and run_all's
    if job or re.search(r"\d+(boot|reporter_thread|subtitle_fetch_thread)EPv$", n) or n == "ext_loader":
        has, may = own, own // 2
    elif n in ("bl_writer", "nl_thread", "rumble_stop_main", "shot_send"):
        has, may = 64 * KB, 24 * KB
    elif n == "worker" and any(names.get(owner(c)) == "keep_http" for c in calls[a]):    # the posters'
        has, may = own, own // 2
    else:
        continue
    found += 1
    d = depth(a)
    if has == own and d > deepest[0]:
        deepest = (d, a)
    if d > may:
        bad.append("%d KB of a thread's %d KB, before any call through a pointer (at most %d): %s" % (d // KB, has // KB, may // KB, way(a)[:1200]))
if found < 40 or not any(n == "main" for n in names.values()):
    give("the app's threads were not found in it (%d)" % found)
if bad:
    print("stack check: FAILED")
    for b in bad[:12]:
        print("  " + b)
    if len(bad) > 12:
        print("  ...and %d more" % (len(bad) - 12))
    sys.exit(3)
print("stack check: %d threads and jobs; the deepest takes %d KB of its %d" % (found, (deepest[0] + KB - 1) // KB, own // KB))
