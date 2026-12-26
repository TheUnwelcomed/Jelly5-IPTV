#!/usr/bin/env python3
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Jelly5-IPTV, JELLY5_CINEMA_V1: from what atlantis.cpp measured to the pictures the app has. The grain of
# too few samples is taken out of the light alone, not out of what it falls on. Then it is painted: in
# brush strokes, with a thin line of light round everything, as those who live there are drawn
# (ui/medusa.cpp), and with blue in its shadows. Last, each layer of light is developed so that the
# layers, added up on the screen, come out as all of it together.
#
#   python3 develop.py IN OUTDIR [preview.png]
import sys
import numpy as np
from PIL import Image, ImageDraw


def pfm(name):
    with open(name, 'rb') as f:
        assert f.readline().strip() == b'PF'
        w, h = map(int, f.readline().split())
        f.readline()
        return np.fromfile(f, '<f4').reshape(h, w, 3)[::-1].copy()


def shift(a, dy, dx):
    h, w = a.shape[:2]
    y = np.clip(np.arange(h) + dy, 0, h - 1)
    x = np.clip(np.arange(w) + dx, 0, w - 1)
    return a[y][:, x]


def smooth(light, facing, far, near, rounds, strict):
    """An a-trous filter: wider each round, and never across an edge of what is there."""
    k = {0: 3 / 8, 1: 1 / 4, -1: 1 / 4, 2: 1 / 16, -2: 1 / 16}
    lum = lambda a: a @ np.array([.25, .5, .25], 'f4')
    for r in range(rounds):
        step = 1 << r
        total, weight = np.zeros_like(light), np.zeros(light.shape[:2], 'f4')
        l0 = lum(light)
        for dy in k:
            for dx in k:
                w = np.full(l0.shape, k[dy] * k[dx], 'f4')
                if dy or dx:
                    if facing is not None:
                        w *= np.clip((facing * shift(facing, dy * step, dx * step)).sum(2), 0, 1) ** 24
                    w *= np.exp(-np.abs(far - shift(far, dy * step, dx * step)) / (0.03 * far * step + 0.02))
                    w *= np.abs(near - shift(near, dy * step, dx * step)) < 0.5
                    a, b = l0, shift(l0, dy * step, dx * step)
                    w *= np.exp(-np.abs(a - b) / (strict / (1 + r) * np.sqrt(np.maximum(a, b) + 1e-4) + 1e-5))
                total += shift(light, dy * step, dx * step) * w[..., None]
                weight += w
        light = total / weight[..., None]
    return light


def film(x):
    """As film takes it: soft at both ends."""
    x = np.maximum(x, 0)
    x = x ** 1.22 * 1.35
    y = x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14)
    return np.clip(y, 0, 1) ** (1 / 2.2)


def shine(x, much):
    """What is very bright glows a little beyond itself."""
    w = x.shape[1]

    def blur(a, size):
        for axis in (0, 1):
            n = a.shape[axis]
            pad = min(n - 1, int(size * 4) + 1)
            wide = np.pad(a, [(pad, pad) if k == axis else (0, 0) for k in range(3)], mode='edge')
            f = np.fft.rfftfreq(wide.shape[axis])
            keep = np.exp(-2 * (np.pi * size * f) ** 2)
            keep = keep.reshape([-1 if k == axis else 1 for k in range(3)])
            wide = np.fft.irfft(np.fft.rfft(wide, axis=axis) * keep, wide.shape[axis], axis=axis)
            a = np.take(wide, range(pad, pad + n), axis=axis).astype('f4')
        return a
    out = x.copy()
    for size, part in ((0.004, .40), (0.013, .28), (0.040, .20)):
        soft = blur(np.minimum(x, 9), size * w)
        out += much * part * soft
    return out


def rich(x, much):
    grey = (x @ np.array([.30, .55, .15], 'f4'))[..., None]
    return np.maximum(grey + (x - grey) * much, 0)


def box(a, r):
    """The mean of all within r, and of that alone."""
    for axis in (0, 1):
        n = a.shape[axis]
        pad = [(r + 1, r) if k == axis else (0, 0) for k in range(a.ndim)]
        c = np.cumsum(np.pad(a, pad, mode='edge'), axis=axis, dtype='f8')
        hi, lo = np.take(c, range(2 * r + 1, 2 * r + 1 + n), axis=axis), np.take(c, range(0, n), axis=axis)
        a = ((hi - lo) / (2 * r + 1)).astype('f4')
    return a


def strokes(guide, r):
    """Where a brush would go: of the eight ways from each place, those where it is calmest."""
    lum = np.sqrt(np.maximum(guide @ np.array([.30, .55, .15], 'f4'), 0))
    mean, square = box(lum, r), box(lum * lum, r)
    var = np.maximum(square - mean * mean, 0)
    ways = [(-r, -r), (-r, r), (r, -r), (r, r), (0, int(1.4 * r)), (0, -int(1.4 * r)), (int(1.4 * r), 0), (-int(1.4 * r), 0)]
    w = [1 / (1e-6 + shift(var, dy, dx)) ** 2.2 for dy, dx in ways]
    total = sum(w)
    return lambda a: sum(shift(box(a, r), dy, dx) * (k / total)[..., None] for (dy, dx), k in zip(ways, w))


def lines(facing, far, color):
    """The edges of things: where it is suddenly farther, turns another way, or has another colour."""
    grey = np.sqrt(np.maximum(color.mean(2), 0))
    out = np.zeros(far.shape, 'f4')
    for dy, dx in ((0, 1), (1, 0), (1, 1), (1, -1)):
        a, b = shift(far, dy, dx), shift(far, -dy, -dx)
        jump = np.abs(a + b - 2 * far) / (0.012 * far + 0.02)
        turn = 1 - np.clip((shift(facing, dy, dx) * shift(facing, -dy, -dx)).sum(2), 0, 1)
        paint = np.abs(shift(grey, dy, dx) - shift(grey, -dy, -dx))
        out = np.maximum(out, np.clip(jump - .8, 0, 1) * .9 + np.clip(turn * 1.6 - .35, 0, 1) * .7 + np.clip(paint * 2.6 - .30, 0, 1) * .55)
    out = np.clip(out, 0, 1)
    return out / (1 + 7 * box(out, max(2, round(far.shape[1] / 240))) ** 1.3)      # (where all is edges, none is)


# how strong each is developed: the water's own light, the bulbs, what glows by itself, the screen, and
# a flash from above; and how much each shines
STRONG = {'day': (.80, 0), 'lamps': (.92, .60), 'glows': (.50, .85), 'screen': (2.0, .35), 'sun': (.20, .10)}
# how much of the light that is scattered in the water is left
WATER = {'day': .8, 'sun': .7, 'screen': .7, 'lamps': .75, 'glows': .7}


def main():
    src, out = sys.argv[1], sys.argv[2]
    color, facing, rest = pfm(src + '-color.pfm'), pfm(src + '-facing.pfm'), pfm(src + '-rest.pfm')
    facing /= np.maximum(np.linalg.norm(facing, axis=2, keepdims=True), 1e-6)
    far, near = rest[..., 0], rest[..., 2]
    # the screen: all within its four corners
    h, w = far.shape
    corners = [tuple(float(v) for v in l.split()[1:3]) for l in open(src + '.txt') if l.startswith('screen')]
    k = 4
    mask = Image.new('L', (w * k, h * k))
    ImageDraw.Draw(mask).polygon([(x * w / 1920 * k, y * h / 1080 * k) for x, y in corners], fill=255)
    canvas = np.asarray(mask.resize((w, h), Image.LANCZOS)).astype('f4') / 255
    linear = {}
    for name, (strong, glows) in STRONG.items():
        on = smooth(pfm(f'{src}-{name}-on.pfm'), facing, far, near, 4, 0.9)
        water = smooth(pfm(f'{src}-{name}-in.pfm'), None, far, near, 5, 1.6)
        linear[name] = (on * color + water * WATER[name]) * strong
    w = color.shape[1]
    brush, edge = strokes(sum(linear.values()), max(1, round(w / 900))), lines(facing, far, color)[..., None]
    fade = np.exp(-np.maximum(far - 6, 0) / 34)[..., None]          # (what is far off has fainter lines)
    v, u = np.mgrid[0:color.shape[0], 0:w].astype('f4')
    corner = np.hypot((u / w - .5) * 1.15, (v / color.shape[0] - .52) * 1.0)[..., None]
    dark = 1 - .62 * np.clip((corner - .30) / .42, 0, 1) ** 1.5      # and its corners are dark
    for name, (strong, glows) in STRONG.items():
        x = brush(linear[name])
        own = rich(box(x, max(1, round(w / 640))), 1.7)              # a line has the colour of what it goes round
        x = x + edge * fade * own * 1.5
        linear[name] = rich(shine(x * dark, glows), 1.45)
    # each as what it adds to those before it
    sofar = np.zeros_like(color)
    was = film(sofar)
    depths = np.array([.0004, .0016, .0036], 'f4') * dark          # (not quite black)
    linear['day'] = linear['day'] + depths
    for name in STRONG:
        sofar = sofar + linear[name]
        now = film(sofar)
        part = np.clip(now - was, 0, 1)
        # the film is as black as it is: next to nothing falls on the screen itself
        part *= 1 - np.clip(canvas, 0, 1)[..., None] * (1 if name == 'screen' else .90)
        Image.fromarray((part * 255 + .5).astype('u1')).save(f'{out}/{name}.png')
        was = now
    Image.fromarray((np.clip(near, 0, 1) * 255 + .5).astype('u1')).save(f'{out}/near.png')
    # and as the app has them
    for name, file in [(n, n) for n in STRONG] + [('near', 'row')]:
        Image.open(f'{out}/{name}.png').convert('RGB').save(f'{out}/{file}.jpg', quality=90, subsampling=0, optimize=True)
    if len(sys.argv) > 3:
        Image.fromarray((was * 255 + .5).astype('u1')).save(sys.argv[3])


if __name__ == '__main__':
    main()
