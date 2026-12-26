#!/usr/bin/env python3
# Jelly5 — Jellyfin for PS5
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Jelly5-IPTV, JELLY5_HALL_V1: what develop_seat.py has made of the parts, as the app has it: cut in tiles
# of which only those are kept that have something on them that can be seen from the seat; the tiles side
# by side on pages (base*.jpg, how it looks with the lamps on; lit*.jpg, what a white screen adds; mask*.png,
# how much of each place is filled, three pages to one); and hall.bin: which tile is what, how far away it
# is at the corners of a grid on it, and where the lamps are. ui/hall.cpp reads it.
#
#   python3 pack_seat.py IN DEVELOPED OUTDIR
import struct
import sys

import cv2
import numpy as np

TILE, EDGE = 64, 2                      # a tile, and so much of it on each side is what is next to it
INNER = TILE - 2 * EDGE
PAGE = 32                               # so many tiles on a page, across and down
CELLS = {'far': 2, 'sky': 2, 'back': 4, 'top': 4, 'front': 4, 'hill': 4}      # the grid on a tile; else:
FINE = 8
# in the order they are drawn, with the group they belong to: 0 behind the screen, 1 before it
ORDER = [('far', 0), ('sky', 0), ('back', 0), ('top', 0), ('front', 0), ('hill', 1), ('left', 1), ('right', 1), ('table0', 1), ('table1', 1), ('own', 1)]
ROUND = ('far', 'hill')                 # they go all the way round
OVER = {'front': 2.0, 'top': 2.0, 'sky': 2.0}      # these fade in over the parts next to them, over so many degrees
UNDER = {'back': 2.0, 'far': 2.0}       # and there the light on those that lie under goes out
KINDS = ['lamp0', 'lamp1', 'lamp2', 'lamp3', 'lamp4', 'lamp5', 'torch', 'lantern', 'gate', 'beside0', 'beside1', 'stool0', 'stool1', 'table', 'head', 'bolt', 'tip', 'hill', 'sign0', 'sign1', 'left0', 'left1', 'right0', 'right1']


def direction(p, x, y):
    """Where a place on a part is: to the right, up, ahead."""
    kind, a0, e1, each, w = p
    if kind == 0:
        az, el = np.radians(a0 + x / each), np.radians(e1 - y / each)
    else:
        px, py = (x - w / 2) / each, (w / 2 - y) / each
        az, el = np.arctan2(px, py), np.radians((90 - np.hypot(px, py)) * (1 if kind == 1 else -1))
    return np.stack([np.sin(az) * np.cos(el), np.sin(el), np.cos(az) * np.cos(el)], -1)


def place(p, d):
    """The other way: where on the part a direction is."""
    kind, a0, e1, each, w = p
    az, el = np.degrees(np.arctan2(d[..., 0], d[..., 2])), np.degrees(np.arcsin(np.clip(d[..., 1], -1, 1)))
    if kind == 0:
        return ((az - a0) % 360) * each, (e1 - el) * each
    from_ = (90 - el) if kind == 1 else (90 + el)
    return w / 2 + from_ * each * np.sin(np.radians(az)), w / 2 - from_ * each * np.cos(np.radians(az))


def ramp(p, h, over):
    """1 inside, down to 0 at the edges where another part goes on."""
    kind, a0, e1, each, w = p
    y, x = np.mgrid[0:h, 0:w].astype('f4') + .5
    k = over * each
    if kind:
        return np.clip((w / 2 - np.hypot(x - w / 2, y - w / 2)) / k, 0, 1)
    return np.minimum(np.clip((w - np.abs(2 * x - w)) / 2 / k, 0, 1), np.clip(y / k, 0, 1))


def reach_of(far, there):
    """How far it is, also a little beyond where something is: as far as the nearest that is there."""
    import scipy.ndimage as nd
    empty = ~there
    if not there.any():
        return np.full_like(far, 60)
    _, (j, i) = nd.distance_transform_edt(empty, return_indices=True)
    return far[j, i]


def main():
    src, dev, out = sys.argv[1:4]
    info, marks, corner = {}, [], []
    for l in open(src + '.txt'):
        t = l.split()
        if t[0] == 'part':
            info[t[1]] = [int(t[2])] + [float(v) for v in t[3:]]
        elif t[0] == 'corner':
            corner.append([float(v) for v in t[1:4]])
        elif t[0] in KINDS:
            marks.append((KINDS.index(t[0]), *[float(v) for v in t[1:5]]))
    parts = []
    for name, group in ORDER:
        z = np.load(f'{dev}/{name}.npz')
        kind, a0, _, _, e1, _ = info[name]
        h, w = z['far'].shape
        parts.append(dict(name=name, group=group, p=(kind, a0, e1, float(z['each']), w), h=h, w=w, **{k: z[k] for k in ('base', 'lit', 'alpha', 'far')}))
    by = {p['name']: p for p in parts}
    # where the hall hides what is behind it, from wherever a head can be (half a metre of room, and a bit)
    each = 2
    y, x = np.mgrid[0:180 * each, 0:360 * each].astype('f4') + .5
    world = direction((0, -180, 90, each, 360 * each), x, y)
    solid = np.zeros(x.shape, bool)
    for n in ('back', 'top', 'front'):
        p = by[n]
        u, v = place(p['p'], world)
        u, v = np.round(u).astype(int), np.round(v).astype(int)
        there = (u >= 0) & (v >= 0) & (u < p['w']) & (v < p['h'])
        a = np.zeros(x.shape, bool)
        small = cv2.erode(p['alpha'], np.ones((3, 3), 'u1'))
        a[there] = small[v[there], u[there]] > 250
        solid |= a
    k = int(round(4.5 * each))
    wide = np.concatenate([solid[:, -4 * k:], solid, solid[:, :4 * k]], 1).astype('u1')
    hidden = cv2.erode(wide, cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * k + 1, 2 * k + 1)), borderValue=1)[:, 4 * k:-4 * k] > 0

    tiles = []
    for p in parts:
        name, prj, h, w = p['name'], p['p'], p['h'], p['w']
        base, lit, alpha = p['base'], p['lit'], p['alpha']
        if name in OVER:                # (over what is there: it comes in; and its light)
            r = ramp(prj, h, OVER[name])[..., None]
            base, lit, alpha = (base * r + .5).astype('u1'), (lit * r + .5).astype('u1'), (alpha * r[..., 0] + .5).astype('u1')
        if name in UNDER:               # (and theirs goes, where another comes in over it)
            y, x = np.mgrid[0:h, 0:w].astype('f4') + .5
            d = direction(prj, x, y)
            over = np.zeros((h, w), 'f4')
            for n in OVER:
                q = by[n]
                if q['group'] != p['group'] or (n == 'sky') != (name == 'far'):
                    continue
                u, v = place(q['p'], d)
                r = ramp(q['p'], q['h'], OVER[n])
                there = (u >= 0) & (v >= 0) & (u < q['w']) & (v < q['h'])
                over[there] = np.maximum(over[there], r[v[there].astype(int), u[there].astype(int)])
            lit = (lit * (1 - over[..., None]) + .5).astype('u1')
        n = CELLS.get(name, FINE)
        there = alpha > 100
        deep = reach_of(p['far'], there)
        deep = cv2.GaussianBlur(deep, (0, 0), .8) if name in ('far', 'sky') else deep
        pad = lambda a: np.pad(a, ((EDGE, TILE), (0, 0)) + ((0, 0),) * (a.ndim - 2))
        side = lambda a: np.concatenate([a[:, -EDGE:], a, a[:, :TILE]], 1) if name in ROUND else np.pad(a, ((0, 0), (EDGE, TILE)) + ((0, 0),) * (a.ndim - 2))
        base, lit, alpha = side(pad(base)), side(pad(lit)), side(pad(alpha))
        first = len(tiles)
        for ty in range((h + INNER - 1) // INNER):
            for tx in range((w + INNER - 1) // INNER):
                y0, x0 = ty * INNER, tx * INNER
                cut = lambda a: a[y0:y0 + TILE, x0:x0 + TILE]
                a, b = cut(alpha), cut(base)
                if a.max() < 3 and b.max() < 4:
                    continue
                if name in ('far', 'sky'):      # behind the hall, wherever one looks from?
                    gx, gy = np.meshgrid(np.linspace(x0, min(w, x0 + INNER), 7), np.linspace(y0, min(h, y0 + INNER), 7))
                    u, v = place((0, -180, 90, each, 0), direction(prj, gx, gy))
                    if hidden[np.clip(v.astype(int), 0, hidden.shape[0] - 1), u.astype(int) % hidden.shape[1]].all():
                        continue
                if name == 'front':             # behind the film?
                    gx, gy = np.meshgrid([x0 - EDGE, min(w, x0 + INNER) + EDGE], [y0 - EDGE, y0 + INNER + EDGE])
                    d = direction(prj, gx, gy)
                    at = d / d[..., 2:] * -corner[0][2]
                    if (np.abs(at[..., 0]) < corner[1][0] - .15).all() and (at[..., 1] < corner[0][1] - .15).all() and (at[..., 1] > corner[2][1] + .15).all():
                        continue
                l = cut(lit)
                gx, gy = np.linspace(x0, min(w, x0 + INNER), n + 1), np.linspace(y0, min(h, y0 + INNER), n + 1)
                ix, iy = np.clip(gx.round().astype(int), 0, w - 1), np.clip(gy.round().astype(int), 0, h - 1)
                if name in ROUND and x0 + INNER >= w:
                    ix[-1] = 0                  # (its last column is its first)
                far = np.empty((n + 1, n + 1), 'f4')
                for j, v in enumerate(iy):      # the middle one of those round it
                    for i, u in enumerate(ix):
                        far[j, i] = np.median(deep[max(0, v - 1):v + 2, max(0, u - 1):u + 2])
                tiles.append(dict(tx=tx, ty=ty, base=b, alpha=a, lit=l if l.max() > 7 else None, far=far, box=(min(w, x0 + INNER) - x0, min(h, y0 + INNER) - y0)))
        p['first'], p['many'] = first, len(tiles) - first
        p['n'] = n
        print(name, p['many'], 'of', ((h + INNER - 1) // INNER) * ((w + INNER - 1) // INNER), flush=True)

    def pages(which):
        some = [t for t in tiles if t[which] is not None]
        many = (len(some) + PAGE * PAGE - 1) // (PAGE * PAGE)
        img = np.zeros((many, PAGE * TILE, PAGE * TILE, 3), 'u1')
        mask = np.zeros((many, PAGE * TILE, PAGE * TILE), 'u1')
        for i, t in enumerate(some):
            g, y, x = i // (PAGE * PAGE), i // PAGE % PAGE * TILE, i % PAGE * TILE
            img[g, y:y + TILE, x:x + TILE] = t[which]
            mask[g, y:y + TILE, x:x + TILE] = t['alpha']
            t['at_' + which] = i
        rows = [min(PAGE, (len(some) - g * PAGE * PAGE + PAGE - 1) // PAGE) for g in range(many)]
        return img, mask, rows

    base, mask, rows_b = pages('base')
    lit, _, rows_l = pages('lit')
    for g, r in enumerate(rows_b):
        cv2.imwrite(f'{out}/base{g}.jpg', base[g, :r * TILE, :, ::-1], [cv2.IMWRITE_JPEG_QUALITY, 90, cv2.IMWRITE_JPEG_SAMPLING_FACTOR, 0x111111, cv2.IMWRITE_JPEG_OPTIMIZE, 1])
    for g, r in enumerate(rows_l):
        cv2.imwrite(f'{out}/lit{g}.jpg', lit[g, :r * TILE, :, ::-1], [cv2.IMWRITE_JPEG_QUALITY, 88, cv2.IMWRITE_JPEG_SAMPLING_FACTOR, 0x111111, cv2.IMWRITE_JPEG_OPTIMIZE, 1])
    for g in range(0, len(rows_b), 3):          # (red, green and blue: a page each)
        three = np.zeros((PAGE * TILE, PAGE * TILE, 3), 'u1')
        for k, m in enumerate(mask[g:g + 3]):
            three[..., 2 - k] = m
        cv2.imwrite(f'{out}/mask{g // 3}.png', three[:max(rows_b[g:g + 3]) * TILE], [cv2.IMWRITE_PNG_COMPRESSION, 9])
    with open(f'{out}/hall.bin', 'wb') as f:
        f.write(struct.pack('<4sHHHHI', b'J5H1', len(rows_b), len(rows_l), len(parts), len(marks), len(tiles)))
        f.write(struct.pack('<12f', *[v for c in corner for v in c]))
        for p in parts:
            kind, a0, e1, each, w = p['p']
            f.write(struct.pack('<8sBBBBfffIIHH', p['name'].encode(), kind, p['n'], p['group'], 0, a0, e1, each, p['first'], p['many'], w, p['h']))
        for m in marks:
            f.write(struct.pack('<Bxxxffff', *m))
        for t in tiles:
            f.write(struct.pack('<BBBBHH', t['tx'], t['ty'], t['box'][0], t['box'][1], t['at_base'], t.get('at_lit', 0xffff)))
        for t in tiles:                         # (each step a two thousandth more: from a quarter of a metre on)
            f.write(np.clip(np.round((np.log2(np.maximum(t['far'], .25)) + 2) * 2048), 0, 65535).astype('<u2').tobytes())
    print('pages', rows_b, rows_l, 'tiles', len(tiles), 'marks', len(marks))


main()
