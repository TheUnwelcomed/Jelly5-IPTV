#!/usr/bin/env python3
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Jelly5-IPTV, JELLY5_CINEMA_V1: what is painted on the walls, the floor and the vases of the cinema
# (atlantis.cpp), in the manner of the painters of Athens: a black glaze, and figures that are left
# in the orange of the clay, with thin lines in them; some white, some wine red. Those in it are
# others than on theirs: where Athens had the head of Medusa there is one of the medusas themselves.
#
#   python3 attic.py OUTDIR        writes beam, gable, floor, vase, key, leaves (.ppm)
import math
import sys
from PIL import Image, ImageDraw

K, C, W, R, G = (13, 11, 14), (232, 112, 44), (240, 226, 200), (128, 28, 34), (255, 196, 70)
S = 2                                       # drawn so many times larger


class Sheet:
    def __init__(self, w, h, ground=K):
        self.w, self.h = w, h
        self.im = Image.new('RGB', (w * S, h * S), ground)
        self.d = ImageDraw.Draw(self.im)

    def poly(self, p, c):
        self.d.polygon([(x * S, y * S) for x, y in p], fill=c)

    def line(self, p, w, c):
        self.d.line([(x * S, y * S) for x, y in p], fill=c, width=max(1, round(w * S)), joint='curve')
        for x, y in (p[0], p[-1]):
            self.dot(x, y, w / 2, c)

    def dot(self, x, y, r, c, ry=None):
        ry = r if ry is None else ry
        self.d.ellipse([(x - r) * S, (y - ry) * S, (x + r) * S, (y + ry) * S], fill=c)

    def save(self, name):
        self.im.resize((self.w, self.h), Image.LANCZOS).save(name)


def spiral(x, y, r, turns, start, way=1, n=60, inner=.12):
    out = []
    for i in range(n + 1):
        t = i / n
        a, l = start + way * 2 * math.pi * turns * t, r * (1 - (1 - inner) * t)
        out.append((x + l * math.cos(a), y + l * math.sin(a)))
    return out


def curve(p, n=16):
    """Through all of p, softly."""
    out = []
    for i in range(len(p) - 1):
        a, b, c, d = p[max(0, i - 1)], p[i], p[i + 1], p[min(len(p) - 1, i + 2)]
        for k in range(n):
            t = k / n
            out.append(tuple(.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in (0, 1)))
    return out + [p[-1]]


def taper(sh, p, w0, w1, c):
    """A line that thins out."""
    n = len(p)
    left, right = [], []
    for i, (x, y) in enumerate(p):
        a, b = p[max(0, i - 1)], p[min(n - 1, i + 1)]
        l = math.hypot(b[0] - a[0], b[1] - a[1]) or 1
        nx, ny, w = -(b[1] - a[1]) / l, (b[0] - a[0]) / l, (w0 + (w1 - w0) * i / (n - 1)) / 2
        left.append((x + nx * w, y + ny * w)), right.append((x - nx * w, y - ny * w))
    sh.poly(left + right[::-1], c)
    sh.dot(p[0][0], p[0][1], w0 / 2, c)


# --- the ornaments ----------------------------------------------------------------------------------

def key(sh, x0, y0, w, h, many, c=C):
    """The Greek key: a line that goes in and out again, all the way along."""
    u = w / many / 8
    v = h / 7
    for i in range(many):
        x = x0 + i * 8 * u
        for a, b, p, q in ((0, 6, 8, 1), (.5, 0, 1, 6.5), (.5, 0, 6.5, 1), (6, 0, 1, 4.6), (2.6, 3.6, 4.4, 1), (2.6, 2, 1, 2.6), (2.6, 2, 2.4, 1)):
            sh.poly([(x + a * u, y0 + b * v), (x + (a + p) * u, y0 + b * v), (x + (a + p) * u, y0 + (b + q) * v), (x + a * u, y0 + (b + q) * v)], c)


def dogs(sh, x0, y0, w, h, many, c=C):
    """Waves, one after the other."""
    u = w / many
    for i in range(many):
        x = x0 + i * u
        p = [(x, y0 + h), (x + u * .10, y0 + h * .62), (x + u * .34, y0 + h * .18), (x + u * .62, y0 + h * .06), (x + u * .88, y0 + h * .26), (x + u * .90, y0 + h * .52), (x + u * .70, y0 + h * .62), (x + u * .60, y0 + h * .46), (x + u * .72, y0 + h * .38)]
        taper(sh, curve(p, 10), h * .34, h * .10, c)
    sh.poly([(x0, y0 + h * .82), (x0 + w, y0 + h * .82), (x0 + w, y0 + h), (x0, y0 + h)], c)


def tongues(sh, x0, y0, w, h, many):
    u = w / many
    for i in range(many):
        c = C if i % 2 == 0 else R
        x = x0 + (i + .5) * u
        sh.poly([(x - u * .34, y0), (x + u * .34, y0), (x + u * .34, y0 + h * .66), (x - u * .34, y0 + h * .66)], c)
        sh.dot(x, y0 + h * .66, u * .34, c, h * .30)


def palmette(sh, x, y, r, up=1, c=C):
    for i in range(-4, 5):
        a = -math.pi / 2 * up + i * .345
        l = r * (1 - .035 * i * i)
        p = [(x + math.cos(a) * r * .22, y + math.sin(a) * r * .22), (x + math.cos(a + .035 * i) * l * .7, y + math.sin(a + .035 * i) * l * .7), (x + math.cos(a + .06 * i) * l, y + math.sin(a + .06 * i) * l)]
        taper(sh, curve(p, 8), r * .07, r * .17, c)
        sh.dot(p[-1][0], p[-1][1], r * .085, c)
    sh.dot(x, y, r * .17, c), sh.dot(x, y, r * .08, R)


def leaves(sh, x0, y0, w, h, many):
    """Palmettes, one up and one down, and a tendril that goes round them all."""
    u = w / many
    for i in range(many):
        x = x0 + (i + .5) * u
        up = 1 if i % 2 == 0 else -1
        palmette(sh, x, y0 + h * (.80 if up > 0 else .20), h * .62, up)
        for s in (-1, 1):
            sh.line(spiral(x + s * u * .40, y0 + h * (.80 if up > 0 else .20), h * .15, 1.3, math.pi * (.5 if s > 0 else .5), s * up, 30), h * .035, C)
        sh.line(curve([(x - u * .5, y0 + h * .5), (x - u * .40, y0 + h * (.98 if up > 0 else .02)), (x, y0 + h * (1.0 if up > 0 else 0)), (x + u * .40, y0 + h * (.98 if up > 0 else .02)), (x + u * .5, y0 + h * .5)], 10), h * .035, C)


# --- those in it -----------------------------------------------------------------------------------

def medusa(sh, x, y, r, sway=.5, way=1, rich=True):
    """y: the rim of its bell; r: half how wide it is."""
    for i in range(7):                      # what hangs from it
        f = (i / 6 - .5) * 2
        p = [(x + f * r * .86, y + r * .02)]
        for k in range(1, 7):
            p.append((x + f * r * (.86 - .05 * k) + way * r * .20 * math.sin(k * 1.15 + i * .55 + sway) - way * r * .10 * k * sway, y + r * .38 * k * (1 - .10 * abs(f))))
        taper(sh, curve(p, 8), r * .085, r * .02, C if i % 2 == 0 else W)
    for i in (-1, 0, 1):                    # and its arms, in frills
        p = [(x + i * r * .20, y - r * .05)]
        for k in range(1, 9):
            p.append((x + i * r * .22 + way * r * .13 * math.sin(k * 1.7 + i) - way * r * .06 * k * sway, y + r * .21 * k))
        taper(sh, curve(p, 6), r * .22, r * .04, C)
        sh.line(curve(p, 6), r * .025, K)
    top = [(x - r * math.cos(a), y - r * .98 * math.sin(a) ** .85) for a in [math.pi * k / 40 for k in range(41)]]
    lobes = []
    for k in range(9):
        a, b = x + r - 2 * r * k / 9, x + r - 2 * r * (k + 1) / 9
        for j in range(8):
            t = j / 8
            lobes.append((a + (b - a) * t, y + r * .11 * math.sin(math.pi * t)))
    sh.poly(top + lobes, C)
    for k in range(-3, 4):                  # its ribs
        f = k / 3.6
        sh.line([(x + r * f * math.sin(a), y - r * .93 * math.cos(a) ** .9) for a in [math.pi / 2 * .97 * j / 14 for j in range(15)]], r * .022, K)
    for h in (.20, .30):
        sh.line([(x - r * .985 * math.cos(a), y - r * h - r * .10 * math.sin(a)) for a in [math.pi * k / 20 for k in range(1, 20)]], r * .022, K)
    if rich:
        for k in range(-4, 5):
            sh.dot(x + r * .205 * k, y - r * .25 - r * .10 * math.cos(k / 4.6 * 1.5), r * .035, W)
        sh.dot(x, y - r * .96, r * .06, W)


def dolphin(sh, x, y, l, way=1, tilt=0.):
    def at(u, v):
        c, s = math.cos(tilt), math.sin(tilt)
        return (x + way * l * (u * c - v * s), y + l * (u * s + v * c))
    back = curve([(-.56, .08), (-.44, -.02), (-.30, -.13), (-.05, -.19), (.18, -.13), (.36, .00), (.47, .14)], 12)
    belly = curve([(.45, .18), (.30, .10), (.10, .06), (-.12, .06), (-.30, .08), (-.42, .10), (-.56, .10)], 12)
    sh.poly([at(*p) for p in back + belly], C)
    sh.poly([at(*p) for p in curve([(-.06, -.17), (.00, -.30), (.09, -.35), (.08, -.24), (.13, -.14)], 8)], C)
    sh.poly([at(*p) for p in curve([(-.20, .05), (-.16, .18), (-.06, .24), (-.08, .13), (-.08, .05)], 8)], C)
    sh.poly([at(*p) for p in curve([(.44, .15), (.56, .06), (.66, .06), (.56, .17), (.60, .30), (.50, .27), (.43, .17)], 8)], C)
    sh.line([at(*p) for p in curve([(-.54, .09), (-.36, .055), (-.10, .035), (.14, .035), (.36, .11)], 10)], l * .012, K)
    sh.line([at(*p) for p in curve([(-.40, .09), (-.30, .02), (-.24, .07)], 8)], l * .010, K)
    sh.dot(*at(-.37, -.015), l * .022, W), sh.dot(*at(-.37, -.015), l * .010, K)
    for k in range(5):
        sh.dot(*at(-.16 + .10 * k, .105 + .012 * k), l * .011, W)


def octopus(sh, x, y, r):
    for s in (-1, 1):
        for i, (px, py, pr, st, way) in enumerate(((1.02, -.52, .30, 2.6, -1), (1.34, .12, .33, 3.3, -1), (.98, .72, .28, 3.9, -1), (.36, .98, .20, 4.3, -1))):
            end = spiral(x + s * px * r, y + py * r, pr * r, 1.35, st if s > 0 else math.pi - st, way * s, 44)
            start = [(x + s * .18 * r, y + .16 * r), (x + s * (.30 + .12 * i) * r, y + (.05 + .20 * i) * r)]
            p = curve(start + [end[0]], 14) + end[1:]
            taper(sh, p, r * .17, r * .045, C)
            for k in range(6, len(p) - 6, 5):
                sh.dot(p[k][0], p[k][1], r * .022, K)
    head = curve([(-.26, .20), (-.36, -.10), (-.34, -.50), (-.16, -.84), (.16, -.84), (.34, -.50), (.36, -.10), (.26, .20)], 12)
    sh.poly([(x + a * r, y + b * r) for a, b in head], C)
    for s in (-1, 1):
        sh.dot(x + s * .16 * r, y - .06 * r, r * .10, W), sh.dot(x + s * .16 * r, y - .06 * r, r * .055, K)
    for k in range(5):
        sh.line([(x - (.20 - .02 * k) * r, y - (.30 + .11 * k) * r), (x, y - (.35 + .11 * k) * r), (x + (.20 - .02 * k) * r, y - (.30 + .11 * k) * r)], r * .018, K)


def ship(sh, x, y, l, way=1):
    at = lambda u, v: (x + way * l * u, y + l * v)
    hull = curve([(-.62, -.05), (-.52, .10), (-.30, .16), (.20, .16), (.46, .08), (.56, -.10), (.55, -.30), (.46, -.36)], 10) + curve([(.48, -.28), (.47, -.10), (.36, .02), (.0, .04), (-.40, .02), (-.52, -.06), (-.62, -.05)], 10)
    sh.poly([at(*p) for p in hull], C)
    sh.line([at(-.50, .085), at(-.28, .115), at(.20, .115), at(.42, .05)], l * .012, K)
    sh.dot(*at(-.50, .03), l * .035, W), sh.dot(*at(-.50, .03), l * .018, K)
    for k in range(11):
        u = -.36 + .068 * k
        sh.line([at(u, .13), at(u + .07, .31)], l * .013, C)
        sh.dot(*at(u + .075, .32), l * .016, C, l * .010)
        if k % 2 == 0:
            sh.dot(*at(u + .02, .005), l * .024, W if k % 4 else R)
    sh.line([at(-.03, .02), at(-.03, -.66)], l * .020, C)
    sh.line([at(-.34, -.60), at(.28, -.60)], l * .020, C)
    sail = curve([(-.31, -.585), (-.35, -.36), (-.29, -.12), (.0, -.09), (.24, -.12), (.31, -.36), (.25, -.585)], 10)
    sh.poly([at(*p) for p in sail], W)
    for u in (-.33, -.18, -.03, .12, .27):
        sh.line([at(-.03, -.64), at(u, -.60)], l * .006, C)
    px, py = at(-.02, -.32)
    r = l * .12
    top = [(px - r * math.cos(a), py - r * math.sin(a)) for a in [math.pi * k / 20 for k in range(21)]]
    sh.poly(top, K)
    for i in range(5):
        f = (i / 4 - .5) * 1.7
        sh.line(curve([(px + f * r, py), (px + f * r * .8 + r * .12, py + r * .5), (px + f * r * .8 - r * .10, py + r * 1.0), (px + f * r * .7 + r * .08, py + r * 1.45)], 6), r * .10, K)
    sh.line([at(.40, -.02), at(.62, .26)], l * .022, C)


def fish(sh, x, y, l, way=1, c=C):
    at = lambda u, v: (x + way * l * u, y + l * v)
    sh.poly([at(*p) for p in curve([(-.5, 0), (-.2, -.17), (.15, -.11), (.32, 0), (.15, .11), (-.2, .17), (-.5, 0)], 8)], c)
    sh.poly([at(.26, 0), at(.5, -.18), at(.44, 0), at(.5, .18)], c)
    sh.dot(*at(-.33, -.03), l * .035, K)
    sh.line([at(-.22, -.13), at(-.18, 0), at(-.22, .13)], l * .02, K)


# --- the sheets --------------------------------------------------------------------------------------

def beam(out):
    """24 metres by 1.62: the middle is left for his name."""
    w, h = 6000, 405
    sh = Sheet(w, h)
    g = lambda y0, y1, c: sh.poly([(0, y0), (w, y0), (w, y1), (0, y1)], c)
    leaves(sh, 0, 8, w, 66, 90)
    g(82, 88, C)
    g(312, 318, C)
    key(sh, 0, 326, w, 56, 64)
    g(389, 394, C)
    mid, metre = 3350, w / 24.0
    a, b = mid - 6.1 * metre, mid + 6.1 * metre
    for x0, x1, order in ((60, a - 40, (ship, medusa, octopus, dolphin, medusa)), (b + 40, w - 60, (medusa, octopus, ship))):
        step = (x1 - x0) / len(order)
        for i, who in enumerate(order):
            x, way = x0 + step * (i + .5), 1 if x0 < mid else -1
            if who is medusa:
                medusa(sh, x, 172, 72, .5, way)
            elif who is octopus:
                octopus(sh, x, 200, 92)
            elif who is ship:
                ship(sh, x, 240, 205, -way)
            else:
                dolphin(sh, x, 196, 250, -way, .12)
            if i + 1 < len(order):
                fish(sh, x + step * .5, 150 + 70 * (i % 2), 44, way, W if i % 2 else C)
    dogs(sh, 0, 288, a, 26, 60), dogs(sh, b, 288, w - b, 26, 40)
    sh.poly([(a, 88), (b, 88), (b, 312), (a, 312)], K)
    for x in (a, b):
        sh.poly([(x - 5, 88), (x + 5, 88), (x + 5, 312), (x - 5, 312)], C)
    sh.save(out + '/beam.ppm')


def gable(out):
    """27.8 metres by 2.62, of which only what is under the roof is seen."""
    w, h = 5560, 524
    sh = Sheet(w, h)
    m = w / 2
    key(sh, 0, h - 52, w, 40, 70)
    sh.poly([(0, h - 64), (w, h - 64), (w, h - 58), (0, h - 58)], C)
    for s in (-1, 1):
        octopus(sh, m + s * 900, h - 190, 118)
        dolphin(sh, m + s * 1320, h - 150, 330, s, .20 * s * s)
        medusa(sh, m + s * 1690, h - 190, 66, .5, s)
        fish(sh, m + s * 1930, h - 120, 100, s), fish(sh, m + s * 2080, h - 100, 70, s, W), fish(sh, m + s * 2200, h - 92, 50, s)
        fish(sh, m + s * 1130, h - 250, 70, s, W)
        for k in range(26):
            sh.dot(m + s * (520 + 73 * k * .9), h - 84 - 10 * (k % 2), 5, W)
    dogs(sh, 0, h - 92, w, 26, 150)
    sh.save(out + '/gable.ppm')


def floor(out):
    """13.2 metres across: as the inside of a cup. The city's rings, and those who go about in them."""
    n = 2640
    sh = Sheet(n, n)
    m, metre = n / 2, n / 13.2

    def ring(r0, r1, c):
        for r, k in ((r1, c), (r0, K)):
            sh.dot(m, m, r * metre, k)

    def wrap(draw, r0, r1, many):
        """Something drawn straight, laid round: `draw` gets a sheet as long as the ring."""
        l, h = int(2 * math.pi * (r0 + r1) / 2 * metre), int((r1 - r0) * metre)
        t = Sheet(l, h)
        draw(t, l, h)
        src, dst = t.im.load(), sh.im.load()
        c = m * S
        lo, hi = r0 * metre * S, r1 * metre * S
        for y in range(int(c - hi), int(c + hi) + 1):
            for x in range(int(c - hi), int(c + hi) + 1):
                d = math.hypot(x - c, y - c)
                if lo <= d < hi:
                    a = (math.atan2(y - c, x - c) / (2 * math.pi)) % 1.
                    dst[x, y] = src[min(l * S - 1, int(a * l * S)), max(0, min(h * S - 1, int((hi - d) / (hi - lo) * h * S)))]
    ring(6.55, 6.60, C)
    wrap(lambda t, l, h: key(t, 0, h * .06, l, h * .88, 46), 6.02, 6.55, 46)
    ring(5.94, 6.00, C)

    def sea(t, l, h):
        dogs(t, 0, h * .74, l, h * .26, 40)
        order = (ship, medusa, dolphin, octopus, medusa, ship, dolphin, medusa, octopus, dolphin, medusa)
        u = l / len(order)
        for i, who in enumerate(order):
            x = u * (i + .5)
            if who is ship:
                ship(t, x, h * .52, h * .80, 1)
            elif who is medusa:
                medusa(t, x, h * .32, h * .20)
            elif who is octopus:
                octopus(t, x, h * .42, h * .30)
            else:
                dolphin(t, x, h * .44, h * .84, -1, .1)
            fish(t, x + u * .5, h * (.30 if i % 2 else .52), h * .15, -1, W if i % 3 else C)
    wrap(sea, 4.62, 5.94, 11)
    ring(4.56, 4.62, C)

    def houses(t, l, h):
        t.poly([(0, 0), (l, 0), (l, h), (0, h)], C)
        many = 34
        u = l / many
        for i in range(many):
            x = u * (i + .5)
            if i % 3 == 0:                  # a temple
                t.poly([(x - u * .42, h * .40), (x, h * .12), (x + u * .42, h * .40)], K)
                for k in range(5):
                    t.poly([(x + u * (-.36 + .17 * k), h * .46), (x + u * (-.29 + .17 * k), h * .46), (x + u * (-.29 + .17 * k), h * .88), (x + u * (-.36 + .17 * k), h * .88)], K)
                t.poly([(x - u * .44, h * .88), (x + u * .44, h * .88), (x + u * .44, h * .95), (x - u * .44, h * .95)], K)
            elif i % 3 == 1:
                palmette(t, x, h * .84, h * .58, 1, K)
            else:
                t.poly([(x - u * .26, h * .34), (x + u * .26, h * .34), (x + u * .26, h * .95), (x - u * .26, h * .95)], K)
                for k in range(2):
                    for j in range(3):
                        t.poly([(x + u * (-.17 + .20 * k), h * (.42 + .17 * j)), (x + u * (-.04 + .20 * k), h * (.42 + .17 * j)), (x + u * (-.04 + .20 * k), h * (.52 + .17 * j)), (x + u * (-.17 + .20 * k), h * (.52 + .17 * j))], W)
    wrap(houses, 3.92, 4.56, 34)
    ring(3.86, 3.92, C)
    ring(3.80, 3.84, C)

    def lake(t, l, h):
        dogs(t, 0, h * .70, l, h * .30, 28)
        for i in range(12):
            x = l * (i + .5) / 12
            if i % 3 == 0:
                medusa(t, x, h * .34, h * .22)
            elif i % 3 == 1:
                dolphin(t, x, h * .42, h * .92, -1, .08)
            else:
                fish(t, x - h * .25, h * .32, h * .30, -1), fish(t, x + h * .22, h * .50, h * .24, -1, W)
    wrap(lake, 2.92, 3.80, 12)
    ring(2.86, 2.92, C)
    wrap(lambda t, l, h: key(t, 0, h * .08, l, h * .84, 26), 2.42, 2.86, 26)
    ring(2.36, 2.42, C)
    medusa(sh, m, m - .30 * metre, 1.12 * metre, .25, 1)
    for a, d, l, c in ((.55, 1.80, .36, C), (2.7, 1.72, .34, W), (3.6, 1.86, .30, C), (5.6, 1.80, .32, W)):
        fish(sh, m + d * metre * math.cos(a), m + d * metre * math.sin(a), l * metre, 1 if a > 3 else -1, c)
    for k in range(9):
        a = -1.2 + .30 * k
        sh.dot(m + 1.9 * metre * math.cos(a - math.pi / 2 + .0), m + 1.9 * metre * math.sin(a - math.pi / 2), .035 * metre, W)
    sh.save(out + '/floor.ppm')


def vase(out):
    """Round it, and from its mouth down."""
    w, h = 1800, 1200
    sh = Sheet(w, h)
    sh.poly([(0, 0), (w, 0), (w, 46), (0, 46)], C)
    leaves(sh, 0, 66, w, 190, 14)
    tongues(sh, 0, 290, w, 84, 60)
    key(sh, 0, 396, w, 64, 24)
    for i in range(2):
        x = w * (.25 + .5 * i)
        (medusa(sh, x, 620, 150, .5) if i == 0 else octopus(sh, x, 700, 190))
        dolphin(sh, x + w * .25, 700, 330, -1, .15)
        fish(sh, x + w * .145, 560, 74, 1, W), fish(sh, x - w * .14, 830, 60, -1)
    key(sh, 0, 912, w, 64, 24)
    dogs(sh, 0, 996, w, 54, 30)
    for i in range(30):                     # rays, up from its foot
        x = w * (i + .5) / 30
        sh.poly([(x - 20, h), (x, 1072), (x + 20, h)], C)
    sh.save(out + '/vase.ppm')


def strips(out):
    sh = Sheet(1600, 200)
    key(sh, 0, 24, 1600, 152, 9)
    sh.poly([(0, 0), (1600, 0), (1600, 10), (0, 10)], C), sh.poly([(0, 190), (1600, 190), (1600, 200), (0, 200)], C)
    sh.save(out + '/key.ppm')
    sh = Sheet(1600, 200)
    key(sh, 0, 24, 1600, 152, 9, G)
    sh.poly([(0, 0), (1600, 0), (1600, 12), (0, 12)], G), sh.poly([(0, 188), (1600, 188), (1600, 200), (0, 200)], G)
    sh.save(out + '/goldkey.ppm')
    sh = Sheet(1600, 200)
    leaves(sh, 0, 14, 1600, 172, 10)
    sh.poly([(0, 0), (1600, 0), (1600, 8), (0, 8)], C), sh.poly([(0, 192), (1600, 192), (1600, 200), (0, 200)], C)
    sh.save(out + '/leaves.ppm')


if __name__ == '__main__':
    for make in (strips, beam, gable, vase, floor):
        make(sys.argv[1])
