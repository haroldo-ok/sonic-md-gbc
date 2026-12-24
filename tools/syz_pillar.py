#!/usr/bin/env python3
"""
SYZ moving pillars (object $56 subtype $13, `56 SYZ, SLZ Floating Blocks and LZ Doors.asm`) drawn on the BG layer.

The 64x64 block (32x32 on the CGB) is one 16x16 square repeated 2x2 (`Map_FBlock` .syz2x2: four copies of level
tiles $61..$70), so it is periodic in 16 px both ways. Moving up / down by any pixel only needs, per column type
(left / right half of the square) and per vertical shift s = 0..7 inside a cell, 4 kinds of 8x8 cell:
  k0  the top cell     (s empty rows, then texture rows 0 .. 7-s)
  k1  cells 1 and 3    (texture rows 8-s .. 15-s)
  k2  cell 2           (texture rows 16-s .. 23-s, i.e. 0-s .. 7-s mod 16)
  k4  the bottom cell  (texture rows 32-s .. 31, then empty; only when s > 0)
-> at most 8 x 2 x 4 = 64 tiles, loaded once per SYZ act at BG VRAM bank 1 slots 165.. (SYZ uses 0..164 only).

Colours: the square's 6 colours (the zone-prop sprite cells 40..43, OBJ palettes 6 / 7) reduced to 3 (k-means) in
BG palette 5, colour 0 = the backdrop. Palette 5 was used by 5 small teal terrain blocks (~0.1 % of every SYZ act's
cells); they move to the green palette 2 (their tiles are their own, so the colour indices are remapped in place).

Output: generated/syz_pillar.h. Patches generated/bank_NNN.c (vset_4_map16, vset_4_bgtiles0/1) once.
"""
from __future__ import annotations

import glob
import os
import re

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "generated")
VSET = 4                      # SYZ visual set (GHZ, LZ, MZ, SLZ, SYZ, SBZ order)
SLOT0 = 165                   # first free BG bank-1 slot in SYZ
TEAL_TO_GREEN = {0: 0, 1: 1, 2: 3, 3: 3}   # palette 5 index -> palette 2 index (nearest colours)


def c555(v):
    return np.array(((v & 31) * 8, ((v >> 5) & 31) * 8, ((v >> 10) & 31) * 8), float)


def rgb555(c):
    return (int(c[0]) >> 3) | ((int(c[1]) >> 3) << 5) | ((int(c[2]) >> 3) << 10)


def find_array(name):
    for f in sorted(glob.glob(os.path.join(GEN, "bank_*.c"))):
        s = open(f).read()
        m = re.search(r"(const uint8_t %s\[(\d+)\] = \{)(.*?)(\};)" % name, s, re.S)
        if m:
            return f, s, m
    raise SystemExit(f"{name} not found")


def arr_bytes(m):
    return [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{2}", m.group(3))]


def put_array(f, s, m, data):
    body = "\n" + "\n".join("    " + ", ".join(f"0x{b:02X}" for b in data[i:i + 16]) + "," for i in range(0, len(data), 16)) + "\n"
    s = s[:m.start(3)] + body + s[m.end(3):]
    open(f, "w").write(s)


def tile_px(b, n):
    t = b[n * 16:n * 16 + 16]
    return np.array([[((t[2 * y] >> (7 - x)) & 1) | (((t[2 * y + 1] >> (7 - x)) & 1) << 1) for x in range(8)]
                     for y in range(8)])


def enc(px):
    out = []
    for y in range(8):
        lo = hi = 0
        for x in range(8):
            v = int(px[y][x])
            lo |= (v & 1) << (7 - x)
            hi |= ((v >> 1) & 1) << (7 - x)
        out += [lo, hi]
    return bytes(out)


def main():
    # --- the square from the zone-prop sprite cells (tiles 40/42 left in OBJ pal 7, 41/43 right in OBJ pal 6) ---
    _, _, m = find_array(f"vset_{VSET}_sprtiles")
    spr = arr_bytes(m)
    pals = re.search(r"g_zp_pal67\[9\]\[8\] = \{(.*?)\};", open(os.path.join(GEN, "zp_pals.h")).read(), re.S).group(1)
    row = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{4}", pals)][VSET * 8:VSET * 8 + 8]
    op = {6: [c555(v) for v in row[0:4]], 7: [c555(v) for v in row[4:8]]}
    sq = np.zeros((16, 16, 3))
    for tx, ty, tn, p in ((0, 0, 40, 7), (8, 0, 41, 6), (0, 8, 42, 7), (8, 8, 43, 6)):
        t = tile_px(spr, tn)
        assert (t != 0).all(), "the square is expected to be opaque"
        for y in range(8):
            for x in range(8):
                sq[ty + y, tx + x] = op[p][t[y, x]]
    # 3 colours (k-means, seeded dark / mid / light)
    px = sq.reshape(-1, 3)
    lum = px.sum(1)
    cen = [px[lum.argmin()], px[np.argsort(lum)[len(lum) // 2]], px[lum.argmax()]]
    for _ in range(20):
        lab = np.array([np.argmin([((p - c) ** 2).sum() for c in cen]) for p in px])
        cen = [px[lab == k].mean(0) if (lab == k).any() else cen[k] for k in range(3)]
    order = np.argsort([c.sum() for c in cen])
    cen = [cen[k] for k in order]
    idx = np.array([1 + int(np.argmin([((p - c) ** 2).sum() for c in cen])) for p in px]).reshape(16, 16)

    # --- shifted cells ---
    def cell(s, k, col):
        out = np.zeros((8, 8), np.uint8)
        for y in range(8):
            src = 8 * k - s + y
            if 0 <= src < 32:
                out[y] = idx[src % 16, col * 8:col * 8 + 8]
        return enc(out)

    tiles, table = [], []
    kinds = (0, 1, 2, 4)
    for s in range(8):
        for col in range(2):
            for k in kinds:
                tb = cell(s, k, col)
                if not any(tb):
                    table.append(0)
                    continue
                if tb not in tiles:
                    tiles.append(tb)
                table.append(SLOT0 + tiles.index(tb))
    assert SLOT0 + len(tiles) <= 240, "pillar tiles overlap the ring overlay slots"
    _, _, m1 = find_array(f"vset_{VSET}_bgtiles1")
    b1 = arr_bytes(m1)
    used = [k for k in range(SLOT0, SLOT0 + len(tiles)) if any(b1[(k - 128 + 80) * 16:(k - 128 + 81) * 16])]
    assert not used, f"SYZ BG bank-1 slots {used} are not free (run this after bake_decor.py, before nothing else)"
    blob = b"".join(tiles)
    colours = [rgb555(c) for c in cen]
    h = ["/* GENERATED by tools/syz_pillar.py - SYZ moving pillars ($56 / $13) on the BG layer. */",
         "#ifndef SYZ_PILLAR_H", "#define SYZ_PILLAR_H",
         f"#define SYZP_SLOT0 {SLOT0}", f"#define SYZP_NTILES {len(tiles)}",
         f"static const uint8_t syzp_tiles[{len(blob)}] = {{",
         "    " + ", ".join(f"0x{b:02X}" for b in blob), "};",
         "/* [shift 0..7][column 0..1][kind: top, cells 1 / 3, cell 2, bottom] -> bank-1 tile (0 = none) */",
         "static const uint8_t syzp_cell[8][2][4] = {",
         "    " + ", ".join("{ " + ", ".join("{ " + ", ".join(str(table[(s * 2 + c) * 4 + k]) for k in range(4)) + " }"
                                            for c in range(2)) + " }" for s in range(8)), "};",
         "/* BG palette 5 colours 1..3 (colour 0 = the backdrop) */",
         "static const uint16_t syzp_pal[3] = { " + ", ".join(f"0x{c:04X}" for c in colours) + " };",
         "#endif", ""]
    open(os.path.join(GEN, "syz_pillar.h"), "w").write("\n".join(h))
    print(f"syz pillar: {len(tiles)} tiles at bank-1 slots {SLOT0}..{SLOT0 + len(tiles) - 1}, colours "
          f"{[tuple(int(v) for v in c) for c in cen]}")

    # --- palette 5 terrain -> palette 2 (idempotent: only entries still on palette 5) ---
    f, s, m = find_array(f"vset_{VSET}_map16")
    mp = arr_bytes(m)
    moved = []
    for i in range(len(mp) // 2):
        if (mp[2 * i + 1] & 7) == 5:
            moved.append((mp[2 * i], (mp[2 * i + 1] >> 3) & 1))
            mp[2 * i + 1] = (mp[2 * i + 1] & 0xF8) | 2
    if moved:
        put_array(f, s, m, mp)
        for name, bank in ((f"vset_{VSET}_bgtiles0", 0), (f"vset_{VSET}_bgtiles1", 1)):
            f2, s2, m2 = find_array(name)
            b = arr_bytes(m2)
            for tn, tb in moved:
                if tb != bank:
                    continue
                j = tn if bank == 0 or tn < 128 else tn - 128 + 80
                t = tile_px(b, j)
                b[j * 16:j * 16 + 16] = list(enc([[TEAL_TO_GREEN[int(v)] for v in r] for r in t]))
            put_array(f2, s2, m2, b)
        print(f"moved {len(moved)} palette-5 terrain blocks to palette 2")


if __name__ == "__main__":
    main()
