#!/usr/bin/env python3
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Jelly5-IPTV, JELLY5_HALL_V1: what develop.py does for the picture on the TV, for the parts seat.cpp has
# measured: the grain out of the light, brush strokes, a thin line of light round everything, and film.
# Of each part it makes three pictures: how it looks with all the lamps on (times how much of the place is
# filled), what the light of a white screen adds to it when the lamps are down, and how much is filled;
# and how far away it all is.
#
#   python3 develop_seat.py IN OUTDIR [NAME ..]         IN as seat.cpp was given it; writes OUTDIR/NAME.npz
import ctypes
import os
import subprocess
import sys
import tempfile

import numpy as np

import develop as d

HERE = os.path.dirname(os.path.abspath(__file__))
LAYERS = ('day', 'sun', 'screen', 'lamps', 'glows')
# how strong each is, and how much it shines about itself
STRONG = {'day': (1.0, 0), 'lamps': (.92, .45), 'glows': (.60, .60), 'sun': (.12, .05), 'screen': (2.3, .30)}
LOW = .055                              # what is left of all but the screen, when a film is on (ui/hall.cpp)


def smoother():
    out = os.path.join(tempfile.gettempdir(), f'jelly5-smooth-{os.getuid()}.so')
    src = os.path.join(HERE, 'smooth.c')
    if not os.path.exists(out) or os.path.getmtime(out) < os.path.getmtime(src):
        subprocess.check_call(['cc', '-O3', '-march=native', '-ffast-math', '-shared', '-fPIC', src, '-o', out, '-lm', '-lpthread'])
    lib = ctypes.CDLL(out)
    f = ctypes.POINTER(ctypes.c_float)

    def run(light, facing, far, cover, rounds, strict):
        light = np.ascontiguousarray(light, 'f4').copy()
        h, w = far.shape
        p = lambda a: None if a is None else np.ascontiguousarray(a, 'f4').ctypes.data_as(f)
        keep = [None if a is None else np.ascontiguousarray(a, 'f4') for a in (facing, far, cover)]
        lib.smooth(p(light), *[None if a is None else a.ctypes.data_as(f) for a in keep], w, h, rounds, ctypes.c_float(strict), os.cpu_count() or 1)
        return light
    return run


def read(name):
    with open(name, 'rb') as f:
        h, w = np.fromfile(f, '<i4', 2)
        n = int(h) * int(w)
        three = lambda: np.fromfile(f, '<f2', 3 * n).astype('f4').reshape(h, w, 3)
        one = lambda: np.fromfile(f, '<f2', n).astype('f4').reshape(h, w)
        o = {'color': three(), 'facing': three(), 'far': one(), 'canvas': one(), 'cover': one()}
        for l in LAYERS:
            o[l] = three(), three()
    return o


def filled(a, there):
    """Where there is nothing, what is next to it: from near by, and where that is empty too, from further."""
    levels = [(a * there[..., None], there)]
    while min(levels[-1][1].shape) > 1:
        x, w = levels[-1]
        h, l = (x.shape[0] + 1) // 2 * 2, (x.shape[1] + 1) // 2 * 2
        x = np.pad(x, ((0, h - x.shape[0]), (0, l - x.shape[1]), (0, 0)))
        w = np.pad(w, ((0, h - w.shape[0]), (0, l - w.shape[1])))
        s = lambda v: v[::2, ::2] + v[1::2, ::2] + v[::2, 1::2] + v[1::2, 1::2]
        levels.append((s(x), s(w)))
    out = None
    for x, w in reversed(levels):
        own = x / np.maximum(w, 1e-6)[..., None]
        if out is not None:
            up = np.repeat(np.repeat(out, 2, 0), 2, 1)[:x.shape[0], :x.shape[1]]
            k = np.clip(w, 0, 1)[..., None]
            own = own * k + up * (1 - k)
        out = own
    return out


def glow(x, much, each):
    """What is very bright glows a little beyond itself (each: places to a degree)."""
    import cv2
    out = x.copy()
    y = np.minimum(x, 9)
    for size, part in ((.27, .40), (.90, .28), (2.75, .20)):
        s = size * each
        k = max(1, int(s / 2.5))                                      # (wide ones on a small copy of it)
        small = cv2.resize(y, (max(1, y.shape[1] // k), max(1, y.shape[0] // k)), interpolation=cv2.INTER_AREA) if k > 1 else y
        soft = cv2.GaussianBlur(small, (0, 0), max(.3, s / k), borderType=cv2.BORDER_REPLICATE)
        out += much * part * (cv2.resize(soft, (y.shape[1], y.shape[0]), interpolation=cv2.INTER_LINEAR) if k > 1 else soft)
    return out


def develop(o, each, smooth):
    cover = o['cover']
    there = (cover > 0).astype('f4')
    facing = o['facing'] / np.maximum(np.linalg.norm(o['facing'], axis=2, keepdims=True), 1e-6)
    far = o['far']
    color = filled(o['color'], there)
    wide = filled(far[..., None], there)[..., 0]
    edge = d.lines(filled(facing, there), wide, color)[..., None] * min(1., each / 16)
    fade = np.exp(-np.maximum(wide - 6, 0) / 34)[..., None]
    linear = {}
    for name in LAYERS:
        on = smooth(o[name][0], facing, far, cover, 5, 1.1)
        water = smooth(o[name][1], None, far, cover, 6, 1.8)
        linear[name] = filled(on * o['color'] + water * d.WATER[name], there) * STRONG[name][0]
    brush = d.strokes(sum(linear.values()), max(1, round(each / 18)))
    for name in LAYERS:
        x = brush(linear[name])
        own = d.rich(d.box(x, max(1, round(each / 12))), 1.7)         # a line has the colour of what it goes round
        x = x + edge * fade * own * 1.2
        linear[name] = d.rich(glow(x, STRONG[name][1], each), 1.45)
    all_on = sum(v for k, v in linear.items() if k != 'screen') + np.array([.0004, .0016, .0036], 'f4')
    a = np.clip(cover, 0, 1)[..., None]
    base = d.film(all_on)
    lit = np.clip(d.film(all_on * LOW + linear['screen']) - d.film(all_on * LOW), 0, 1)
    dark = np.clip(o['canvas'], 0, 1)[..., None]                      # (nothing falls on the screen itself)
    b = lambda v: (np.clip(v, 0, 1) * 255 + .5).astype('u1')
    return {'base': b(base * (1 - .92 * dark) * a), 'lit': b(lit * (1 - dark) * a), 'alpha': b(a[..., 0]), 'far': np.where(cover > 0, far, 0).astype('f4')}


def main():
    src, out, names = sys.argv[1], sys.argv[2], sys.argv[3:]
    smooth = smoother()
    os.makedirs(out, exist_ok=True)
    for l in open(src + '.txt'):
        p = l.split()
        if p[0] != 'part' or (names and p[1] not in names) or not os.path.exists(f'{src}-{p[1]}.f16'):
            continue
        o = read(f'{src}-{p[1]}.f16')
        h, w = o['far'].shape
        each = w / (float(p[4]) - float(p[3])) if p[2] == '0' else w / 2 / float(p[6])
        np.savez(f'{out}/{p[1]}.npz', each=each, **develop(o, each, smooth))
        print(p[1], w, h, round(each, 2), flush=True)


if __name__ == '__main__':
    main()
