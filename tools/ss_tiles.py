#!/usr/bin/env python3
"""
Special stage block tiles from the original art, with the animation frames of `SS_AnimateBlocks`.

Every block id the layout can hold ($00..$4E, `_inc/Special Stage Mappings & VRAM Pointers.asm`) is drawn from
its own art (`PLC_SpecialStage`), mapping frame and palette line (`Pal_Special`), 24x24 px centred, then shrunk
3:2 to 16x16, i.e. 2x2 tiles in reading order (tile numbers below are the first of the four): of the source pixels
under a target pixel the most common colour wins if at least 4/9 of the area is drawn.

Animated, as `SS_AnimateBlocks` does:
  - walls ($01..$24): 16 rotated frames of `Map_SSWalls` (0..90 degrees), picked by (angle / 4) & 15. The four
    colours share one tile per frame (same shape, palettes 0..3 = `Pal_Special` lines 0..3), so the wall blink
    (a wall shown in the previous colour's line) is a palette swap.
  - rings: 4 frames (front, angle, edge, angle); GOAL, red/white, UP, DOWN and the emeralds: 2 frames;
  - glass: 4 frames that are only flips of frame 0 (done with the CGB tile flip bits).
The other blocks' colours are cut to 3 + the sky and packed into the remaining 3 CGB palettes (or a wall one).

Output: generated/ss_tiles.h, used by src/screens_and_ss.c.
Usage: tools/ss_tiles.py [preview.png]
"""
from __future__ import annotations

import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cards  # noqa: E402  (mapping parser)
import zart  # noqa: E402
from gfx_converter import encode_2bpp_tile  # noqa: E402

GEN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "generated")
SKY = (24, 36, 148)                       # the port's special stage backdrop (palette colour 0 everywhere)
MAPS = {n: cards.parse(os.path.join(zart.S1, "_maps", f)) for n, f in (
    ("walls", "SS Walls.asm"), ("bump", "Bumper.asm"), ("shared", "SS Shared Block.asm"),
    ("up", "SS UP Block.asm"), ("down", "SS DOWN Block.asm"), ("glass", "SS Glass Block.asm"),
    ("ring", "Rings (REV01).asm"), ("chaos", "SS Chaos Emeralds.asm"))}
PAL = zart.pal_lines("Special Stage.bin")     # 4 lines x 16 RGB
# Map_SS_Chaos1..3 are one table in the parser: [Chaos_1, White, Chaos_2, White, Chaos_3, White]
CH1, CHW, CH2, CH3 = 0, 1, 2, 4

# id -> (art file, mapping set, frame, palette line); None = blank. Walls are handled apart.
SPEC = {
    0x25: ("SYZ Bumper.nem", "bump", 0, 0), 0x32: ("SYZ Bumper.nem", "bump", 1, 0),
    0x33: ("SYZ Bumper.nem", "bump", 2, 0),
    0x26: ("Special W.nem", "shared", 0, 0), 0x27: ("Special GOAL.nem", "shared", 0, 0),
    0x28: ("Special 1UP.nem", "shared", 0, 0), 0x29: ("Special UP-DOWN.nem", "up", 0, 0),
    0x2A: ("Special UP-DOWN.nem", "down", 0, 0), 0x2B: ("Special R.nem", "shared", 0, 1),
    0x31: ("Special R.nem", "shared", 0, 0), 0x2C: ("Special Red-White.nem", "glass", 0, 0),
    0x2D: ("Special Glass.nem", "glass", 0, 0), 0x2E: ("Special Glass.nem", "glass", 0, 3),
    0x2F: ("Special Glass.nem", "glass", 0, 1), 0x30: ("Special Glass.nem", "glass", 0, 2),
    0x4B: ("Special Glass.nem", "glass", 0, 0), 0x4C: ("Special Glass.nem", "glass", 0, 3),
    0x4D: ("Special Glass.nem", "glass", 0, 1), 0x4E: ("Special Glass.nem", "glass", 0, 2),
    0x3A: ("Rings.nem", "ring", 0, 1), 0x42: ("Rings.nem", "ring", 4, 1), 0x43: ("Rings.nem", "ring", 5, 1),
    0x44: ("Rings.nem", "ring", 6, 1), 0x45: ("Rings.nem", "ring", 7, 1),
    0x3B: ("Special Emeralds.nem", "chaos", CH3, 0), 0x3C: ("Special Emeralds.nem", "chaos", CH3, 1),
    0x3D: ("Special Emeralds.nem", "chaos", CH3, 2), 0x3E: ("Special Emeralds.nem", "chaos", CH3, 3),
    0x3F: ("Special Emeralds.nem", "chaos", CH1, 0), 0x40: ("Special Emeralds.nem", "chaos", CH2, 0),
    0x41: ("Special Ghost.nem", "shared", 0, 0),
    0x46: ("Special Emerald Twinkle.nem", "glass", 0, 1), 0x47: ("Special Emerald Twinkle.nem", "glass", 1, 1),
    0x48: ("Special Emerald Twinkle.nem", "glass", 2, 1), 0x49: ("Special Emerald Twinkle.nem", "glass", 3, 1),
}
for _z in range(0x34, 0x3A):                       # ZONE 1..6 blocks (unused in the layouts): a blue wall
    SPEC[_z] = ("Special Walls.nem", "walls", 0, 0)
# 2-frame blocks (`v_ani2_frame`): id -> its second frame
ALT2 = {0x27: ("Special GOAL.nem", "shared", 1, 0), 0x2C: ("Special Red-White.nem", "glass", 1, 0),
        0x29: ("Special UP-DOWN.nem", "up", 1, 0), 0x2A: ("Special UP-DOWN.nem", "down", 1, 0)}
for _e in range(0x3B, 0x41):
    ALT2[_e] = ("Special Emeralds.nem", "chaos", CHW, SPEC[_e][3])
RING_FRAMES = [("Rings.nem", "ring", f, 1) for f in range(4)]

_TILES = {}


def render(spec, index=False):
    """24x24 block around the centre: RGBA, or the MD colour index (0 = not drawn) if index."""
    art, mset, frame, line = spec
    if art not in _TILES:
        _TILES[art] = zart.nem_tiles(art)
    tiles = _TILES[art]
    f = MAPS[mset][frame]
    img = np.zeros((64, 64), np.uint8)
    for p in reversed(f):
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
                x0, y0 = 32 + p["x"] + xx * 8, 32 + p["y"] + yy * 8
                for y in range(8):
                    for x in range(8):
                        v = int(t[y, x])
                        if v and 0 <= y0 + y < 64 and 0 <= x0 + x < 64:
                            img[y0 + y, x0 + x] = v
    img = img[20:44, 20:44]
    if index:
        return img
    out = np.zeros((24, 24, 4), np.uint8)
    for y in range(24):
        for x in range(24):
            if img[y, x]:
                out[y, x] = (*PAL[line][img[y, x]], 255)
    return out


def shrink_index(img):
    img = img.repeat(2, 0).repeat(2, 1)
    out = np.zeros((16, 16), np.uint8)
    for y in range(16):
        for x in range(16):
            sq = [int(v) for v in img[y * 3:y * 3 + 3, x * 3:x * 3 + 3].reshape(9) if v]
            if len(sq) >= 4:
                out[y, x] = max(sorted(set(sq)), key=sq.count)
    return out


def shrink(img):
    img = img.repeat(2, 0).repeat(2, 1)
    out = np.zeros((16, 16, 4), np.uint8)
    for y in range(16):
        for x in range(16):
            sq = img[y * 3:y * 3 + 3, x * 3:x * 3 + 3].reshape(9, 4)
            drawn = [tuple(c[:3]) for c in sq if c[3]]
            if len(drawn) >= 4:
                vals, counts = np.unique(np.array(drawn), axis=0, return_counts=True)
                out[y, x] = (*vals[counts.argmax()], 255)
    return out


def quad(idx):
    return b"".join(encode_2bpp_tile(idx[y:y + 8, x:x + 8]) for y in (0, 8) for x in (0, 8))


def d2(a, b):
    return sum((int(x) - int(y)) ** 2 for x, y in zip(a, b))


def main():
    # --- walls: one shape per rotation frame, 4 palettes (lines 0..3) on the same 3 MD colour indices ---
    # colours 1 / 2 (black, near-sky blue) are the outline: left to the sky. 3 = dark side, 5 = face, 6 = white
    # highlight: the light and dark edges are what shows the rotation at 8 px.
    def wall_index(f):
        img = render(("Special Walls.nem", "walls", f, 0), index=True).copy()
        img[(img == 1) | (img == 2)] = 0
        return shrink_index(img)
    wall_idx = [wall_index(f) for f in range(16)]
    keep = [3, 5, 6]
    wall_pals = [[SKY] + [PAL[k][v] for v in keep] for k in range(4)]

    def wall_tile(w):
        idx = np.zeros((16, 16), np.uint8)
        for y in range(16):
            for x in range(16):
                v = int(w[y, x])
                if v:
                    idx[y, x] = 1 + min(range(3), key=lambda j: d2(PAL[0][v], PAL[0][keep[j]]))
        return quad(idx)

    # --- everything else: 3-colour sets packed into 3 palettes (or a wall palette when it fits) ---
    imgs = {}                                         # key -> 16x16 RGBA
    for i, sp in SPEC.items():
        imgs[("id", i)] = shrink(render(sp))
    for i, sp in ALT2.items():
        imgs[("alt", i)] = shrink(render(sp))
    for f, sp in enumerate(RING_FRAMES):
        imgs[("ring", f)] = shrink(render(sp))

    def top3(t):
        px = [tuple(int(v) for v in c[:3]) for c in t.reshape(-1, 4) if c[3]]
        return sorted(set(px), key=lambda c: -px.count(c))[:3]

    def fit_err(cols, pal):
        return sum(min(d2(c, p) for p in pal[1:]) for c in cols)

    sets = []
    for t in imgs.values():
        cols = top3(t)
        if not cols or any(fit_err(cols, wp) < 600 * len(cols) for wp in wall_pals):
            continue
        sets.append(tuple(sorted(cols)))
    pals = []
    for st in sorted(set(sets), key=lambda s: -len(s)):
        if any(set(st) <= set(p) for p in pals):
            continue
        for p in pals:
            if len(set(p) | set(st)) <= 3:
                p[:] = sorted(set(p) | set(st))
                break
        else:
            pals.append(list(st))
    while len(pals) > 3:                                         # merge the two closest palettes
        best = None
        for a in range(len(pals)):
            for b in range(a + 1, len(pals)):
                d = sum(min(d2(c, e) for e in pals[b]) for c in pals[a])
                if best is None or d < best[0]:
                    best = (d, a, b)
        _, a, b = best
        merged = sorted(set(pals[a]) | set(pals[b]), key=lambda c: sum(c))
        while len(merged) > 3:                                   # drop the colour closest to another
            dd = [(min(d2(merged[i], merged[j]) for j in range(len(merged)) if j != i), i)
                  for i in range(len(merged))]
            merged.pop(min(dd)[1])
        pals[a] = merged
        pals.pop(b)
    pals = [p + [p[-1]] * (3 - len(p)) for p in pals]
    pals += [[(255, 255, 255)] * 3] * (3 - len(pals))
    # seeds: the three colour families of the non-wall blocks (red / white, ring yellow, grey / white)
    pals = [[(110, 0, 0), (230, 30, 30), (255, 255, 255)], [(120, 70, 0), (255, 230, 0), (255, 255, 200)],
            [(60, 60, 110), (170, 170, 190), (255, 255, 255)]]
    # refine: each block to its best palette (walls' ones fixed), each free palette = 3-means of its blocks' pixels
    pix = {key: [tuple(int(v) for v in c[:3]) for c in t.reshape(-1, 4) if c[3]] for key, t in imgs.items()}
    for _ in range(12):
        groups = [[] for _ in range(3)]
        for key, px in pix.items():
            if not px:
                continue
            errs = [sum(min(d2(c, q) for q in p) for c in px) for p in [w[1:] for w in wall_pals] + pals]
            b = int(np.argmin(errs))
            if b >= 4:
                w = 64.0 / len(px)                    # every block counts the same, small rings too
                groups[b - 4] += [(c, w) for c in px]
        for g, grp in enumerate(groups):
            if not grp:
                continue
            cen = [np.array(c, float) for c in pals[g]]
            for _ in range(8):
                acc = [[np.zeros(3), 0.0] for _ in range(3)]
                for c, w in grp:
                    j = min(range(3), key=lambda j: d2(c, cen[j]))
                    acc[j][0] += np.array(c) * w
                    acc[j][1] += w
                cen = [acc[j][0] / acc[j][1] if acc[j][1] else cen[j] for j in range(3)]
            pals[g] = [tuple(int(round(v)) for v in c) for c in cen]
    full = wall_pals + [[SKY] + sorted(p, key=lambda c: sum(c)) for p in pals]

    tiles = [bytes(64)]

    def add(tb):
        if tb not in tiles:
            tiles.append(tb)
        return slot(tiles.index(tb))[0]

    def slot(j):
        """block -> (first tile, 8 if it is in VRAM bank 0): the HUD font has tiles 80..127 of bank 1"""
        return (j * 4, 0) if j < 20 else (j * 4 + 48, 0) if j < 52 else ((j - 52) * 4, 8)

    def key_of(best):
        t = add(quad(best[2]))
        return t, best[1] | slot(tiles.index(quad(best[2])))[1]

    wall_tiles = [add(wall_tile(w)) for w in wall_idx]
    enc = {}

    def encode(key, only=None):
        t = imgs[key]
        best = None
        for pi, p in enumerate(full):
            if only is not None and pi != only:
                continue
            idx = np.zeros((16, 16), np.uint8)
            err = 0
            for y in range(16):
                for x in range(16):
                    if t[y, x, 3]:
                        d = [d2(t[y, x, :3], c) for c in p[1:]]
                        idx[y, x] = 1 + int(np.argmin(d))
                        err += min(d)
            if best is None or err < best[0]:
                best = (err, pi, idx)
        enc[key] = key_of(best)

    for key in imgs:
        if key[0] == "id":
            encode(key)
    for key in imgs:                                  # the ring's frames keep its palette and bank
        if key[0] == "ring":
            encode(key, enc[("id", 0x3A)][1])
            assert enc[key][1] == enc[("id", 0x3A)][1]
    for key in imgs:
        if key[0] == "alt":
            encode(key)                               # its own palette (GOAL flashes red)

    tile_of, pal_of = [0] * 0x4F, [0] * 0x4F
    for i in range(1, 0x25):
        tile_of[i], pal_of[i] = wall_tiles[0], (i - 1) // 9          # blue, yellow, pink, green
    for i in SPEC:
        tile_of[i], pal_of[i] = enc[("id", i)]
    alt_ids = sorted(ALT2)
    ring_tiles = [enc[("ring", f)][0] for f in range(4)]

    def rgb555(c):
        return (c[0] >> 3) | ((c[1] >> 3) << 5) | ((c[2] >> 3) << 10)

    blob = b"".join(tiles)
    assert len(tiles) <= 64, len(tiles)
    a = lambda name, vals: f"static const uint8_t {name}[{len(vals)}] = {{ " + ", ".join(str(v) for v in vals) + " };"
    h = ["/* GENERATED by tools/ss_tiles.py - special stage blocks ($00..$4E) from the original art, 24 px -> 16 px,",
         "   with the `SS_AnimateBlocks` frames. */",
         "#ifndef SS_TILES_H", "#define SS_TILES_H", f"#define SS_NTILES {len(tiles) * 4}",
         f"#define SS_NALT2 {len(alt_ids)}",
         f"static const uint8_t ss_tiles[{len(blob)}] = {{", "    " + ", ".join(f"0x{b:02X}" for b in blob), "};",
         "/* block id -> BG tile (first of 4), palette + 8 if the block is in VRAM bank 0, not 1; 0..3 = the wall colours, Pal_Special lines 0..3) */",
         a("ss_tile_of", tile_of), a("ss_pal_of", pal_of),
         "/* walls: tile per rotation frame (angle / 4) & 15; rings: 4 frames; 2-frame blocks: id, frame 1 tile + pal */",
         a("ss_wall_tiles", wall_tiles), a("ss_ring_tiles", ring_tiles),
         a("ss_alt_ids", alt_ids), a("ss_alt_tiles", [enc[("alt", i)][0] for i in alt_ids]),
         a("ss_alt_pals", [enc[("alt", i)][1] for i in alt_ids]),
         "static const uint16_t ss_pals[28] = { " + ", ".join(f"0x{rgb555(c):04X}" for p in full for c in p) + " };",
         "#endif", ""]
    open(os.path.join(GEN, "ss_tiles.h"), "w").write("\n".join(h))
    print(f"special stage: {len(tiles)} tiles, wall colours {keep}, other palettes {pals}")

    if len(sys.argv) > 1:
        from PIL import Image

        def tile_rgb(ti, pi):
            t, o = tiles[ti // 4 if pi < 8 and ti < 80 else (ti - 48) // 4 if pi < 8 else ti // 4 + 52], np.zeros((16, 16, 3), np.uint8)
            for y in range(16):
                for x in range(16):
                    j = (y >> 3) * 32 + (x >> 3) * 16 + (y & 7) * 2
                    v = ((t[j] >> (7 - (x & 7))) & 1) | (((t[j + 1] >> (7 - (x & 7))) & 1) << 1)
                    o[y, x] = full[pi & 7][v]
            return o
        cells = [(render(("Special Walls.nem", "walls", f, 0)), tile_rgb(wall_tiles[f], 0)) for f in range(16)]
        cells += [(render(SPEC[i]), tile_rgb(tile_of[i], pal_of[i])) for i in sorted(SPEC)]
        cells += [(render(ALT2[i]), tile_rgb(*enc[("alt", i)])) for i in alt_ids]
        cells += [(render(RING_FRAMES[f]), tile_rgb(ring_tiles[f], pal_of[0x3A])) for f in range(4)]
        sheet = np.zeros((2 * 26, len(cells) * 26, 3), np.uint8)
        for k, (big, small) in enumerate(cells):
            sheet[0:24, k * 26:k * 26 + 24] = np.where(big[:, :, 3:] > 0, big[:, :, :3], SKY)
            sheet[26:42, k * 26:k * 26 + 16] = small
        Image.fromarray(sheet).resize((sheet.shape[1] * 2, sheet.shape[0] * 2), 0).save(sys.argv[1])


if __name__ == "__main__":
    main()
