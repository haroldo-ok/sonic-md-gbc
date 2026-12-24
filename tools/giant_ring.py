#!/usr/bin/env python3
"""
Giant ring (`4B, 7C Giant Ring and Flash.asm`) and chaos emerald art for the CGB port.

1. The ring (`Map_GRing`) and its flash (`Map_Flash`) at true half scale (32x32), as sprites in OBJ palette 2. Tiles
   are shared between frames, flips included. They take OBJ bank-1 slots 68..127 (Eggmobile, boss weapons, old 16x16
   ring, capsule): acts 1 and 2, the only ones with a giant ring, use none of those.
2. The emeralds of the special stage results screen (`Map_SSRC`) at full size, 2x2 BG tiles, one palette each.
3. The emeralds of the ending and TRY AGAIN screens (`Map_ECha`) at half scale, one 8x8 sprite and palette each.

Emerald order everywhere is that of `v_emldlist`: blue, yellow, pink, green, red, grey.
Output: generated/giant_ring.h. Usage: tools/giant_ring.py [preview.png]
"""
from __future__ import annotations

import itertools
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fz_boss as F  # noqa: E402  (render / half / quant / enc)
import zart  # noqa: E402

SLOT0, NSLOTS = 68, 60
RING_PAL = [(0, 0, 0), (80, 80, 0), (248, 248, 0), (248, 248, 248)]        # OBP2 (src/main.c)
BACK = (255, 255, 255)                                                       # the results screen

_nem = zart.nem_tiles


def _tiles(name):
    if not name.endswith(".unc"):
        return _nem(name)
    d = open(os.path.join(F.S1, "artunc", name), "rb").read()
    n = np.frombuffer(d[:len(d) // 32 * 32], np.uint8)
    return list(np.stack([n >> 4, n & 15], 1).reshape(-1, 8, 8))


zart.nem_tiles = _tiles


def half1(img):
    """`half` keeping single sparkle pixels (the flash)"""
    out = F.half(img)
    for y in range(out.shape[0]):
        for x in range(out.shape[1]):
            if not out[y, x, 3]:
                sq = img[y * 2:y * 2 + 2, x * 2:x * 2 + 2].reshape(4, 4)
                for c in sq:
                    if c[3] and sum(int(v) for v in c[:3]) > 400:
                        out[y, x] = c
            if out[y, x, 3] and out[y, x, 2] < 64 and out[y, x, 0] >= 128:      # olive: nearer to yellow in spirit
                out[y, x, :3] = RING_PAL[2]
    return out


def cells(img, pool, tol=0):
    """8x8 cells of a 32x32 image -> [(dx, dy, tile, flip attr)], tiles shared through flips (tol: pixels allowed to
    differ, for the flash)"""
    out = []
    for cy in range(4):
        for cx in range(4):
            t = img[cy * 8:cy * 8 + 8, cx * 8:cx * 8 + 8]
            if not t[:, :, 3].any():
                continue
            idx, _ = F.quant(t, RING_PAL)
            hit = min(((int((v != q).sum()), i, at) for i, q in enumerate(pool) for at, v in (
                (0, idx), (0x20, idx[:, ::-1]), (0x40, idx[::-1]), (0x60, idx[::-1, ::-1]))), default=(99, 0, 0))
            if hit[0] <= tol:
                out.append((cx * 8 - 16, cy * 8 - 16, hit[1], hit[2]))
            else:
                pool.append(idx)
                out.append((cx * 8 - 16, cy * 8 - 16, len(pool) - 1, 0))
    return out


def pal3(img, white=True):
    """best 3 of the image's own colours, dark to light (white=False: white is the background's colour, leave it out)"""
    px = [tuple(int(v) for v in c[:3]) for c in img.reshape(-1, 4) if c[3] and (white or c[:3].min() < 250)]
    cols = sorted(set(px))
    best = min(itertools.combinations(cols, min(3, len(cols))),
               key=lambda s: sum(min(F.d2(p, c) for c in s) for p in px))
    p = sorted(best, key=sum)
    return p + [p[-1]] * (3 - len(p))


def c15(c):
    return (c[0] >> 3) | ((c[1] >> 3) << 5) | ((c[2] >> 3) << 10)


def main():
    F.MDPAL = [zart.pal_lines("Sonic.bin")[0]] + zart.pal_lines("Green Hill Zone.bin")[:3]
    pool: list[np.ndarray] = []
    ring = [cells(F.half(F.render("Giant Ring.asm", "Giant Ring.unc", f, 64, 1)), pool) for f in range(4)]
    flash = [cells(half1(F.render("Ring Flash.asm", "Giant Ring Flash.nem", f, 64, 1)), pool, 2) for f in range(8)]
    assert len(pool) <= NSLOTS, len(pool)

    F.MDPAL = zart.pal_lines("Special Stage Results.bin")
    res_t, res_p = [], []
    for f in range(6):
        im = F.render("SS Result Chaos Emeralds.asm", "Special Result Emeralds.nem", f, 16)
        p = pal3(im, False)
        a = np.pad(im[:, :, 3] > 0, 1)
        edge = ~(a[:-2, 1:-1] & a[2:, 1:-1] & a[1:-1, :-2] & a[1:-1, 2:])
        wh = (im[:, :, :3].min(2) >= 250) & (im[:, :, 3] > 0)
        im[wh & edge] = (*p[-1], 255)                       # white facets keep an outline on the white screen
        im[wh & ~edge] = 0
        res_p.append([BACK] + p)
        for cx, cy in ((0, 0), (1, 0), (0, 1), (1, 1)):
            res_t.append(F.enc(F.quant(im[cy * 8:cy * 8 + 8, cx * 8:cx * 8 + 8], [BACK] + p)[0]))
    F.MDPAL = zart.pal_lines("Ending.bin")
    end_t, end_p = [], []
    for f in range(1, 7):
        im = F.half(F.render("Ending Sequence Emeralds.asm", "Ending - Emeralds.nem", f, 16))
        p = pal3(im)
        end_p.append([(0, 0, 0)] + p)
        end_t.append(F.enc(F.quant(im, [(0, 0, 0)] + p)[0]))

    def tl(name, tiles):
        return "static const uint8_t %s[%d] = { %s };" % (
            name, len(tiles) * 16, ", ".join(f"0x{b:02X}" for t in tiles for b in t))

    def pl(name, pals):
        return "static const uint16_t %s[6][4] = { %s };" % (
            name, ", ".join("{ " + ", ".join(f"0x{c15(c):04X}" for c in p) + " }" for p in pals))

    out = ["/* GENERATED by tools/giant_ring.py - giant ring, its flash, and the chaos emeralds */",
           "#ifndef GIANT_RING_H", "#define GIANT_RING_H",
           f"#define GRING_SLOT0 {SLOT0}", f"#define GRING_NTILES {len(pool)}",
           tl("gring_tiles", [F.enc(t) for t in pool])]
    for nm, fr in (("gring", ring), ("gflash", flash)):
        flat = [c for f in fr for c in f]
        out.append("static const PropCell %s_cells[%d] = { %s };" % (nm, len(flat), ", ".join(
            "{ %d, %d, %d, 0x%02X }" % (x, y, t + SLOT0, a | 0x08 | 2) for x, y, t, a in flat)))
        ofs = [0]
        for f in fr:
            ofs.append(ofs[-1] + len(f))
        out.append("static const uint8_t %s_ofs[%d] = { %s };" % (nm, len(ofs), ", ".join(map(str, ofs))))
    out += ["/* results screen: 4 tiles each (top left, top right, bottom left, bottom right) */",
            tl("em_res_tiles", res_t), pl("em_res_pal", res_p),
            "/* ending / TRY AGAIN: 1 tile each */", tl("em_end_tiles", end_t), pl("em_end_pal", end_p),
            "#endif", ""]
    open(os.path.join(F.GEN, "giant_ring.h"), "w").write("\n".join(out))
    print(f"giant ring + flash: {len(pool)} tiles, cells/frame {[len(f) for f in ring]} {[len(f) for f in flash]}")


if __name__ == "__main__":
    main()
