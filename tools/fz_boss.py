#!/usr/bin/env python3
"""
Final Zone boss art (`85,84,86 Boss - FZ Main, Cylinders, and Plasma Balls.asm`) for the CGB port.

1. The crushing cylinders (`Map_EggCyl`) on the BG layer. A cylinder at half scale is 32 px wide and 96 px tall:
   as OAM sprites two of them alone would use more than the 40 hardware sprites. The head (cap, hazard stripes,
   body with Eggman's opening; 44 px) is precomputed for every vertical shift 0..7 inside a cell: cells k = 0..6
   below the head top (`fzc_cell[s][col][k]`), each in its best FZ BG palette; below the head the rod repeats
   (`fzc_rod[col]`). Ceiling cylinders are the same tiles with the CGB V-flip attribute. Tiles go to the BG
   bank-1 slots the Final Zone arena does not use (the act shares SBZ2's tile set; its chunks use 85 tiles).
   `fzc_rows[cyl][col]` = the arena's empty cell rows in each cylinder column (from the original layout):
   cylinders are only drawn there, so the floor / ceiling terrain stays in front as in the original.
2. Sprites (OBJ bank 1 slots 0..67, 84..127: FZ has no badniks / props / capsule): Eggman on foot (`Map_SEgg`),
   the plasma launcher (`Map_PLaunch`), plasma balls (`Map_Plasma`), the ship's legs (`Map_FZLegs`), the damaged
   ship (`Map_FZDamaged`) and the panel (`Map_EggCyl` frame 11). Half scale, each 8x8 cell in its best OBJ palette.

Output: generated/fz_boss.h. Usage: tools/fz_boss.py [preview.png]
"""
from __future__ import annotations

import glob
import os
import re
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cards  # noqa: E402
import zart  # noqa: E402
from compression import decompress_kosinski  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "generated")
S1 = zart.S1
MDPAL = [zart.pal_lines("Sonic.bin")[0]] + zart.pal_lines("SBZ Act 2.bin")[:3]
BX, BY = 0x2450, 0x510                      # boss_fz_x, boss_fz_y
CYL_POS = [(BX + 0x80, BY + 0x110), (BX + 0x100, BY + 0x110), (BX + 0x40, BY - 0x50), (BX + 0xC0, BY - 0x50)]
HEAD_H = 72                                  # head height at half scale (cap, body, claws: MD -96 .. +48)
KH = 10                                      # cells a head spans at any shift
SPR_SLOTS = list(range(0, 68)) + list(range(84, 128))     # 68..83: the Eggmobile (tools/boss_art.py)


def c555(v):
    return ((v & 31) * 8, ((v >> 5) & 31) * 8, ((v >> 10) & 31) * 8)


def arr(name):
    for f in sorted(glob.glob(os.path.join(GEN, "bank_*.c"))):
        s = open(f).read()
        m = re.search(r"const uint8_t %s\[(\d+)\] = \{(.*?)\};" % name, s, re.S)
        if m:
            return [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{2}", m.group(2))]
    raise SystemExit(name)


def vset6_bg_pals():
    s = open(os.path.join(GEN, "bank_008_tables.c")).read()
    row = [l for l in s.splitlines() if "vset_6_bgtiles0," in l and "{" in l][0]
    v = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{4}", row)][:28]
    return [[c555(x) for x in v[i * 4:i * 4 + 4]] for i in range(7)]


def obj_pals():
    src = open(os.path.join(ROOT, "src", "main.c")).read()
    body = src[src.index("const uint16_t g_default_obj_pals[32]"):]
    body = body[:body.index("};")]
    cols = []
    for m in re.finditer(r"0x0000|RGB8\((\d+),\s*(\d+),\s*(\d+)\)", body):
        cols.append((0, 0, 0) if m.group(0) == "0x0000" else tuple(int(x) for x in m.groups()))
    pals = [cols[i * 4:i * 4 + 4] for i in range(8)]
    z = open(os.path.join(GEN, "zp_pals.h")).read()
    zz = [int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{4}", z.split("g_zp_pal67[9][8] = {")[1])][6 * 8:6 * 8 + 8]
    pals[6] = [c555(x) for x in zz[0:4]]
    pals[7] = [c555(x) for x in zz[4:8]]
    return pals


def render(mfile, art, frame, size=256, pal_add=0):
    tiles = zart.nem_tiles(art)
    fr = cards.parse(os.path.join(S1, "_maps", mfile))[frame]
    img = np.zeros((size, size, 4), np.uint8)
    for p in reversed(fr):
        k = 0
        for ix in range(p["w"]):
            for iy in range(p["h"]):
                ti = p["tile"] + k
                k += 1
                if ti >= len(tiles):
                    continue
                t = tiles[ti]
                if p["hf"]:
                    t = t[:, ::-1]
                if p["vf"]:
                    t = t[::-1, :]
                xx = (p["w"] - 1 - ix) if p["hf"] else ix
                yy = (p["h"] - 1 - iy) if p["vf"] else iy
                x0, y0 = size // 2 + p["x"] + xx * 8, size // 2 + p["y"] + yy * 8
                line = (p["pal"] + pal_add) & 3
                for y in range(8):
                    for x in range(8):
                        v = int(t[y, x])
                        if v and 0 <= y0 + y < size and 0 <= x0 + x < size:
                            img[y0 + y, x0 + x] = (*MDPAL[line][v], 255)
    return img


def half(img):
    h, w = img.shape[0] // 2, img.shape[1] // 2
    out = np.zeros((h, w, 4), np.uint8)
    for y in range(h):
        for x in range(w):
            sq = img[y * 2:y * 2 + 2, x * 2:x * 2 + 2].reshape(4, 4)
            drawn = [tuple(int(v) for v in c[:3]) for c in sq if c[3]]
            if len(drawn) >= 2:
                out[y, x] = (*max(set(drawn), key=drawn.count), 255)
    return out


def d2(a, b):
    return sum((int(x) - int(y)) ** 2 for x, y in zip(a, b))


def quant(t, pal):
    idx = np.zeros((8, 8), np.uint8)
    err = 0
    for y in range(8):
        for x in range(8):
            if t[y, x, 3]:
                d = [d2(t[y, x, :3], c) for c in pal[1:]]
                idx[y, x] = 1 + int(np.argmin(d))
                err += min(d)
    return idx, err


def enc(idx):
    out = []
    for y in range(8):
        lo = hi = 0
        for x in range(8):
            v = int(idx[y][x])
            lo |= (v & 1) << (7 - x)
            hi |= ((v >> 1) & 1) << (7 - x)
        out += [lo, hi]
    return bytes(out)


def best(t, pals, need0):
    """best (palette, indices) for an RGBA tile; need0: transparent pixels must show palette colour 0 = backdrop"""
    opaque = bool(t[:, :, 3].all())
    cands = [i for i, p in enumerate(pals) if opaque or not need0 or p[0] == pals[0][0]]
    res = min(((quant(t, pals[i]), i) for i in cands), key=lambda r: r[0][1])
    return res[1], res[0][0]


def fz_free_bg_slots():
    """bank-1 BG slots (0..79, 128..239) that the FZ arena's chunks do not use"""
    ch = decompress_kosinski(open(os.path.join(S1, "map256", "SBZ (REV01).kos"), "rb").read())
    mp = arr("vset_6_map16")
    lay = arr("act_18_fg")
    w = 40
    used = set()
    for r in range(len(lay) // w):
        for c in range(w):
            if not (0x20 <= c <= 0x28 and 3 <= r <= 7):
                continue
            v = lay[r * w + c]
            for vv in ({v & 0x7F, (v & 0x7F) + 1} if v & 0x80 else {v & 0x7F}):
                if not vv:
                    continue
                for x in struct.unpack(">256H", ch[(vv - 1) * 512:vv * 512]):
                    b = x & 0x3FF
                    if b and 2 * b + 1 < len(mp) and (mp[2 * b + 1] >> 3) & 1:
                        used.add(mp[2 * b])
    return [s for s in list(range(1, 80)) + list(range(128, 240)) if s not in used], used   # 0 = empty


def arena_rows():
    """per cylinder and column: (first, last) empty cell row (MD y / 16) of the arena, from the layout"""
    ch = decompress_kosinski(open(os.path.join(S1, "map256", "SBZ (REV01).kos"), "rb").read())
    lay = arr("act_18_fg")

    def block(wx, wy):
        cx, cy = wx >> 8, wy >> 8
        v = lay[cy * 40 + cx] & 0x7F
        if not v:
            return 0
        return struct.unpack(">256H", ch[(v - 1) * 512:v * 512])[((wy >> 4) & 15) * 16 + ((wx >> 4) & 15)] & 0x3FF

    out = []
    for k, (cx, cy) in enumerate(CYL_POS):
        cols = []
        for c in range(4):
            wx = cx - 32 + c * 16
            mid = (BY + 0x60) >> 4                       # a row inside the arena
            assert block(wx, mid << 4) == 0, f"arena centre not empty at cyl {k} col {c}"
            # the cylinder comes through a hole: on its own side the column stays open (the hole), so it is drawn
            # 24 rows beyond its home; on the other side it stops at the terrain (ceiling / floor)
            if k < 2:                                    # floor cylinder: up to the ceiling, down through the hole
                lo = mid
                while lo > 0 and block(wx, (lo - 1) << 4) == 0:
                    lo -= 1
                hi = ((cy + 96) >> 4) + 1
            else:                                        # ceiling cylinder: down to the floor, up through the hole
                hi = mid
                while block(wx, (hi + 1) << 4) == 0:
                    hi += 1
                lo = ((cy - 96) >> 4) - 1
            cols.append((lo, hi))
        out.append(cols)
    return out


def main():
    bgp = vset6_bg_pals()
    free, used = fz_free_bg_slots()
    rows = arena_rows()
    print("FZ arena bank-1 BG tiles used:", sorted(used), "free:", len(free))
    print("arena rows per cylinder column:", rows)

    # --- the cylinder head + rod (frame 10: full length), half scale; head top = row 0 ---
    full = half(render("FZ Eggman's Cylinders.asm", "Boss - Final Zone.nem", 10))
    top = 128 // 2 - 48                          # MD -96 -> half -48 from the centre (128)
    cyl = full[top:top + 96, 64 - 16:64 + 16]    # 32 x 96
    # rod: rows below the head, must be vertically uniform per column
    rod_rows = cyl[HEAD_H:HEAD_H + 24]
    for c in range(4):
        band = rod_rows[:, c * 8:c * 8 + 8]
        assert all((band[i] == band[0]).all() for i in range(len(band))), f"rod column {c} is not uniform"

    bg_tiles, cell, rod = [], {}, []

    def add_bg(t):
        if not t[:, :, 3].any():
            return (0, 0)
        p, idx = best(t, bgp, True)
        tb = enc(idx)
        if tb not in bg_tiles:
            bg_tiles.append(tb)
        i = bg_tiles.index(tb)
        return (free[i] if i < len(free) else 0, 0x08 | p)

    def image_rows(y0, c):
        t = np.zeros((8, 8, 4), np.uint8)
        for y in range(8):
            src = y0 + y
            if 0 <= src < HEAD_H:
                t[y] = cyl[src, c * 8:c * 8 + 8]
            elif src >= HEAD_H:
                t[y] = rod_rows[0, c * 8:c * 8 + 8]
        return t

    for c in range(4):
        rod.append(add_bg(image_rows(HEAD_H + 8, c)))
    for s in range(0, 8, 2):                     # 2 px steps (4 MD px): 8 shifts would need ~300 tiles
        for c in range(4):
            for k in range(KH):
                cell[(s, c, k)] = add_bg(image_rows(8 * k - s, c))
                if len(bg_tiles) > len(free):
                    raise SystemExit(f"cylinder tiles exceed the {len(free)} free BG slots")
    for s in range(1, 8, 2):
        for c in range(4):
            for k in range(KH):
                cell[(s, c, k)] = cell[(s - 1, c, k)]
    print(f"cylinder: {len(bg_tiles)} BG tiles")

    # --- sprites ---
    op = obj_pals()
    spr_tiles = []
    frames = {}

    def add_frame(name, img, cx=128, cy=128):
        h = half(img)
        ys, xs = np.nonzero(h[:, :, 3])
        if not len(ys):
            frames[name] = []
            return
        hx, hy = cx // 2, cy // 2
        x0, y0 = int(xs.min()), int(ys.min())           # cells start at the frame's own bounding box
        cells = []
        for ty in range(y0, ys.max() + 1, 8):
            for tx in range(x0, xs.max() + 1, 8):
                t = h[ty:ty + 8, tx:tx + 8]
                if t.shape[:2] != (8, 8) or not t[:, :, 3].any():
                    continue
                p, idx = best(t, op, False)
                tb = enc(idx)
                if tb not in spr_tiles:
                    spr_tiles.append(tb)
                i = spr_tiles.index(tb)
                cells.append((tx - hx, ty - hy, SPR_SLOTS[i] if i < len(SPR_SLOTS) else 0, 0x08 | p))
        frames[name] = cells

    segg = "Eggman - Scrap Brain 2.asm"
    for f in (1, 2, 4, 5, 6, 7, 8, 9):
        add_frame(f"egg{f}", render(segg, "Boss - Eggman in SBZ2 & FZ.nem", f))
    add_frame("cockpit", render(segg, "Boss - Eggman in SBZ2 & FZ.nem", 10))
    # the slots allow a subset: launcher red / white / sparks, balls 0 1 (hover rings) 5 (glow) 6 7 (sparks), the
    # legs extended / tucked (the damaged ship is the normal one blinking under explosions)
    for f in (0, 1, 2):
        add_frame(f"launch{f}", render("Plasma Ball Launcher.asm", "Boss - Final Zone.nem", f))
    for f in (0, 1, 5, 6, 7):
        add_frame(f"ball{f}", render("Plasma Balls.asm", "Boss - Final Zone.nem", f, pal_add=1))
    for f in (0, 2):
        add_frame(f"legs{f}", render("FZ Eggmobile Legs.asm", "Boss - Eggman after FZ Fight.nem", f))
    add_frame("panel", render("FZ Eggman's Cylinders.asm", "Boss - Final Zone.nem", 11))
    assert len(spr_tiles) <= len(SPR_SLOTS), f"{len(spr_tiles)} sprite tiles > {len(SPR_SLOTS)}"
    print(f"sprites: {len(spr_tiles)} tiles, cells per frame:", {k: len(v) for k, v in frames.items()})

    # --- header ---
    def u8(name, vals):
        return f"static const uint8_t {name}[{len(vals)}] = {{ " + ", ".join(str(v) for v in vals) + " };"

    bg_slots = free[:len(bg_tiles)]
    egg = arr("vset_7_sprtiles")
    block = spr_tiles[:68] + [bytes(egg[i * 16:i * 16 + 16]) for i in range(68, 84)] + spr_tiles[68:]
    h = ["/* GENERATED by tools/fz_boss.py - Final Zone boss art (cylinders on the BG layer, sprite frames). */",
         "#ifndef FZ_BOSS_H", "#define FZ_BOSS_H",
         f"#define FZC_NTILES {len(bg_tiles)}",
         f"#define FZS_NTILES {len(spr_tiles) + 16}",
         "#ifdef FZ_WANT_TILES                  /* src/fz_boss_art.c: the tile data and where it goes */",
         "static const uint8_t fzc_tiles[%d] = { %s };" % (len(bg_tiles) * 16, ", ".join(f"0x{b:02X}" for t in bg_tiles for b in t)),
         u8("fzc_slots", bg_slots),
         "/* OBJ bank 1 from tile 0: the boss sprites (0..67), the Eggmobile (68..83: tools/boss_art.py, which does not"
         " patch the SBZ2 / FZ set), the boss sprites again (84..) */",
         "static const uint8_t fzs_tiles[%d] = { %s };" % (len(block) * 16, ", ".join(f"0x{b:02X}" for t in block for b in t)),
         "#else                                 /* src/fz_boss.c: cells and tables */",
         f"#define FZC_KH {KH}",
         "/* Map_EggCyl frames 0..10: drawn length below the head top in CGB rows (the original shows more of the"
         " cylinder as it extends, so nothing hangs below the floor / above the ceiling while it is home) */",
         u8("fzc_len", [max(p["y"] + p["h"] * 8 for p in fr) + 96 >> 1
                        for fr in cards.parse(os.path.join(S1, "_maps", "FZ Eggman's Cylinders.asm"))[:11]]),
         "/* the same cells as ready-to-write map rows for src/fz_boss.c `fz_row4`: [ceiling][shift / 2][k] ->"
         " 4 tiles then 4 attrs (V-flip on the ceiling ones, attr 0 where the tile is transparent) */",
         "static const uint8_t fzc_row8[2][4][FZC_KH][8] = {",
         ",\n".join("  { " + ", ".join("{ " + ", ".join(
             "{ " + ", ".join(str(cell[(2 * sh, c, k)][0]) for c in range(4)) + ", " +
             ", ".join("0x%02X" % ((cell[(2 * sh, c, k)][1] ^ (0x40 * ce)) if cell[(2 * sh, c, k)][0] else 0)
                       for c in range(4)) + " }" for k in range(KH)) + " }" for sh in range(4)) + " }"
                     for ce in range(2)),
         "};",
         "static const uint8_t fzc_rod8[2][8] = { " + ", ".join(
             "{ " + ", ".join(str(r[0]) for r in rod) + ", " +
             ", ".join("0x%02X" % ((r[1] ^ (0x40 * ce)) if r[0] else 0) for r in rod) + " }" for ce in range(2)) + " };",
         "/* per cylinder (floor L, floor R, ceiling L, ceiling R) and column: first / last empty arena cell row */",
         "static const uint8_t fzc_rows[4][4][2] = { " + ", ".join(
             "{ " + ", ".join("{ %d, %d }" % (lo, hi) for lo, hi in cols) + " }" for cols in rows) + " };",
         "/* sprite tiles 0..67 then 84..127 of OBJ bank 1 (68..83 keep the Eggmobile) */"]
    names = list(frames)
    for n in names:
        cs = frames[n]
        h.append(f"#define FZS_{n.upper()}_N {len(cs)}")
        h.append(f"static const PropCell fzs_{n}[{max(1, len(cs))}] = {{ " +
                 ", ".join("{ %d, %d, %d, 0x%02X }" % c for c in cs) + (" " if cs else "{ 0, 0, 0, 0 } ") + "};")
    h += ["#endif", "#endif", ""]
    open(os.path.join(GEN, "fz_boss.h"), "w").write("\n".join(h))

    if len(sys.argv) > 1:
        from PIL import Image
        imgs = []
        for s in (0, 3, 6):
            canvas = np.zeros((8 * (KH + 2), 32, 3), np.uint8)
            canvas[:] = bgp[0][0]
            for c in range(4):
                for k in range(KH + 2):
                    slot, attr = cell[(s, c, k)] if k < KH else rod[c]
                    if not slot:
                        continue
                    tb = bg_tiles[free.index(slot)]
                    p = bgp[attr & 7]
                    for y in range(8):
                        for x in range(8):
                            v = ((tb[2 * y] >> (7 - x)) & 1) | (((tb[2 * y + 1] >> (7 - x)) & 1) << 1)
                            if v:
                                canvas[k * 8 + y, c * 8 + x] = p[v]
            imgs.append(canvas)
        for n in names:
            canvas = np.zeros((48, 48, 3), np.uint8)
            canvas[:] = (40, 40, 60)
            for dx, dy, tile, attr in frames[n]:
                tb = spr_tiles[SPR_SLOTS.index(tile)]
                p = op[attr & 7]
                for y in range(8):
                    for x in range(8):
                        v = ((tb[2 * y] >> (7 - x)) & 1) | (((tb[2 * y + 1] >> (7 - x)) & 1) << 1)
                        if v and 0 <= 24 + dy + y < 48 and 0 <= 24 + dx + x < 48:
                            canvas[24 + dy + y, 24 + dx + x] = p[v]
            imgs.append(canvas)
        hmax = max(i.shape[0] for i in imgs)
        row = np.hstack([np.pad(i, ((0, hmax - i.shape[0]), (2, 2), (0, 0)), constant_values=255) for i in imgs])
        Image.fromarray(row).resize((row.shape[1] * 3, row.shape[0] * 3), 0).save(sys.argv[1])


if __name__ == "__main__":
    main()
