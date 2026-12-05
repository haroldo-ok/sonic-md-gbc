#!/usr/bin/env python3
"""
Bake the three SLZ3 boss-arena see-saws (object 0x5E, subtype $FF) into the level background, once per tilt.

Why: drawn as sprites they cost 3 x 12 OAM entries and stack 12 sprites on the same scanlines (the Game Boy shows
10 per line, 40 in all). With the 15-cell Eggman ship, Sonic and the spike balls on top, the boss and its bombs were
dropped on most frames ("flickering so much you can't see them") and the third see-saw lost whole rows.

For each see-saw and each tilt (0 = `Map_Seesaw` frame 0, 1 = frame 1 (flat), 2 = frame 0 mirrored; the same
crops `zone_props.py` uses for the sprite version) the frame is placed at its object position, composited over the
half-scale terrain it covers, quantised to the best zone BG palette and de-duplicated into the zone's free BG tile
slots, exactly like `bake_decor.py`. At run time `decor_apply_b()` (src/decor_apply.c) overlays the cells of each
see-saw's current tilt while rows / columns stream, and the see-saw object (src/zp_syz_slz.c) re-streams the four
rows when its tilt changes.

Run after `bake_decor.py`. Re-running is safe: the slots listed in the previous generated/see_bake.h are cleared
first.

Output: generated/see_bake.h (cell tables, included by src/decor_apply.c), vset_3_bgtiles0/1 patched.
"""
from __future__ import annotations

import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_decor as B  # noqa: E402
import ghz_props as G  # noqa: E402
import zart  # noqa: E402
import zone_props as ZP  # noqa: E402
from compression import decompress_kosinski  # noqa: E402
from gfx_converter import BG_VRAM_SLOTS, encode_2bpp_tile  # noqa: E402

VSET, ACT, FG, OBJ = 3, 14, "slz3.bin", "slz3.bin"
W, H = 8, 4                     # union box of every see-saw's cells, in 8x8 half-scale cells (= MD 16x16 blocks)
OUT = os.path.join(B.GEN, "see_bake.h")


def main():
    Z = ZP.Zone("SLZ", [3], "Star Light Zone.bin", ["PLC_SLZ", "PLC_SLZ2"])
    c = zart.const
    _, t0 = B._find_array(f"vset_{VSET}_bgtiles0")
    _, t1 = B._find_array(f"vset_{VSET}_bgtiles1")
    slots = [t0[i * 16:(i + 1) * 16] for i in range(256)] + [t1[i * 16:(i + 1) * 16] for i in range(208)]
    if os.path.exists(OUT):                                   # free the slots of a previous run
        m = re.search(r"SEE_SLOTS: ([0-9 ]*)", open(OUT).read())
        for s in (m.group(1).split() if m else []):
            slots[int(s)] = bytes(16)
    _, m16 = B._find_array(f"vset_{VSET}_map16")
    pals = np.array(B._vset_pals(VSET), np.float32)
    free = [i for i in range(1, 448) if slots[i] == bytes(16)]
    chunks = decompress_kosinski(open(os.path.join(B.S1, "map256", "SLZ.kos"), "rb").read())
    n_m16 = len(m16) // 2
    fg = open(os.path.join(B.S1, "levels", FG), "rb").read()
    fw, fh = fg[0] + 1, fg[1] + 1
    grid = fg[2:2 + fw * fh]

    def block_word(bx, by):
        cx, cy = bx >> 4, by >> 4
        if bx < 0 or by < 0 or cx >= fw or cy >= fh:
            return 0
        cid = grid[cy * fw + cx] & 0x7F
        if cid == 0:
            return 0
        off = (cid - 1) * 512 + (((by & 15) << 4) | (bx & 15)) * 2
        return (chunks[off] << 8) | chunks[off + 1]

    def cell_pixels(word):
        bi = word & 0x3FF
        if bi == 0 or bi >= n_m16:
            return np.tile(pals[0][0], (8, 8, 1)), False, np.ones((8, 8), bool)
        tb, at = m16[bi * 2], m16[bi * 2 + 1]
        idx = B._decode_2bpp(slots[B.SLOT_OF[(1 if at & 0x08 else 0, tb)]])
        if bool(at & 0x20) ^ bool(word & 0x0800):
            idx = idx[:, ::-1]
        if bool(at & 0x40) ^ bool(word & 0x1000):
            idx = idx[::-1, :]
        return pals[at & 7][idx], bool(at & 0x80), idx == 0

    f0 = Z.crop(Z.frame("Map_Seesaw", 0, 4, c("ArtTile_SLZ_Seesaw"), 0), -46, -44, 50, 12)
    f1 = Z.crop(Z.frame("Map_Seesaw", 1, 4, c("ArtTile_SLZ_Seesaw"), 0), -48, -26, 48, -2)
    r0, x0, y0 = f0
    variants = [f0, f1, (r0[:, ::-1], -(x0 + r0.shape[1]), y0)]

    sees = [(x, y) for (x, y, oid, sub) in B._objs(OBJ) if oid == 0x5E and sub == 0xFF]
    assert len(sees) == 3, sees
    by0 = min(oy + v[2] for ox, oy in sees for v in variants) >> 4
    new_tiles = {}

    def quantise(base):
        best = None
        for p in range(7):
            d2 = ((base[:, :, None, :] - pals[p][None, None, :, :]) ** 2).sum(axis=3)
            if p == B.CYCLE_SLOT.get(VSET):
                d2[:, :, 3] += 1e9
            q = d2.argmin(axis=2)
            err = float(d2.min(axis=2).sum())
            if best is None or err < best[0]:
                best = (err, p, q.astype(np.uint8))
        _, p, q = best
        tb = encode_2bpp_tile(q)
        if tb not in new_tiles:
            assert len(new_tiles) < len(free), "out of free BG tiles"
            new_tiles[tb] = free[len(new_tiles)]
        vb, tbyte = BG_VRAM_SLOTS[new_tiles[tb]]
        return tbyte, p | (0x08 if vb else 0)

    def composite(key, layers):
        base, prio, transp = cell_pixels(block_word(*key))
        base = base.copy()
        for d, m in layers:
            draw = m & (transp if prio else True)
            base[draw] = d[draw]
        return quantise(base)

    # half-scale art of every see-saw / tilt, per covered cell
    art, origins, owners = [], [], {}
    for i, (ox, oy) in enumerate(sees):
        origins.append(min(ox + v[1] for v in variants) >> 4)
        per_v = []
        for v, (rgba, vx0, vy0) in enumerate(variants):
            wx0, wy0 = ox + vx0, oy + vy0
            cbx, cby = wx0 >> 4, wy0 >> 4
            cbx1, cby1 = (wx0 + rgba.shape[1] + 15) >> 4, (wy0 + rgba.shape[0] + 15) >> 4
            canvas = np.zeros(((cby1 - cby) * 16, (cbx1 - cbx) * 16, 4), np.float32)
            py, px = wy0 - cby * 16, wx0 - cbx * 16
            canvas[py:py + rgba.shape[0], px:px + rgba.shape[1]] = rgba
            half = G._half(canvas)
            cells = {}
            for cy in range(cby1 - cby):
                for cx in range(cbx1 - cbx):
                    d = half[cy * 8:cy * 8 + 8, cx * 8:cx * 8 + 8]
                    m = d[:, :, 3] > 0
                    if m.any():
                        key = (cbx + cx, cby + cy)
                        cells[key] = (d[:, :, :3], m)
                        owners.setdefault(key, set()).add(i)
            per_v.append(cells)
        art.append(per_v)

    tabs = []
    for i in range(3):
        vt = []
        for v in range(3):
            grid_out = [[(0, 0xFF)] * W for _ in range(H)]
            for key, layer in art[i][v].items():
                gx, gy = key[0] - origins[i], key[1] - by0
                assert 0 <= gx < W and 0 <= gy < H, (i, v, key)
                if len(owners[key]) == 1:
                    grid_out[gy][gx] = composite(key, [layer])
            vt.append(grid_out)
        tabs.append(vt)
    pairs = []                    # cells two see-saws both reach: one tile per (tilt a, tilt b)
    for key in sorted(k for k, o in owners.items() if len(o) > 1):
        a, b = sorted(owners[key])
        assert len(owners[key]) == 2
        combo = []
        for ta in range(3):
            for tb_ in range(3):
                layers = [art[a][ta][key]] if key in art[a][ta] else []
                layers += [art[b][tb_][key]] if key in art[b][tb_] else []
                combo.append(composite(key, layers))
        pairs.append((key, a, b, combo))

    for tb, slot in new_tiles.items():
        slots[slot] = tb
    B._write_array(f"vset_{VSET}_bgtiles0", b"".join(slots[:256]))
    B._write_array(f"vset_{VSET}_bgtiles1", b"".join(slots[256:464]))

    h = ["/* GENERATED by tools/bake_seesaw.py - SLZ3 arena see-saws baked into the BG, one cell set per tilt.",
         f"   SEE_SLOTS: {' '.join(str(s) for s in sorted(new_tiles.values()))} */",
         "#ifndef SEE_BAKE_H", "#define SEE_BAKE_H",
         f"#define SEE_ACT {ACT}", "#define SEE_N 3", f"#define SEE_W {W}", f"#define SEE_H {H}",
         f"#define SEE_BY0 {by0}",
         "static const int16_t see_x[SEE_N] = { " + ", ".join(str(x) for x, _ in sees) + " };",
         "static const int16_t see_bx0[SEE_N] = { " + ", ".join(str(b) for b in origins) + " };",
         "/* [see-saw][tilt][row][col] = { tile, attr }; attr $FF = leave the terrain cell */",
         "static const uint8_t see_cells[SEE_N][3][SEE_H][SEE_W][2] = {"]
    for vt in tabs:
        h.append("    {")
        for g in vt:
            h.append("        {")
            for row in g:
                h.append("            { " + ", ".join(f"{{ {t}, 0x{a:02X} }}" for t, a in row) + " },")
            h.append("        },")
        h.append("    },")
    h.append("};")
    h.append(f"#define SEE_NPAIR {len(pairs)}")
    h.append("/* cells two see-saws overlap: { bx, by, a, b, 9 x { tile, attr } indexed by tilt_a * 3 + tilt_b } */")
    h.append("typedef struct { int16_t bx; int16_t by; uint8_t a; uint8_t b; uint8_t ta[9][2]; } SeePair;")
    h.append("static const SeePair see_pairs[SEE_NPAIR] = {")
    for (bx, by), a, b, combo in pairs:
        h.append(f"    {{ {bx}, {by}, {a}, {b}, {{ " + ", ".join(f"{{ {t}, 0x{at:02X} }}" for t, at in combo) + " } },")
    h += ["};", "#endif", ""]
    open(OUT, "w").write("\n".join(h))
    print(f"see-saws at {sees}: {len(pairs)} shared cells, {len(new_tiles)} new BG tiles ({len(free)} free), rows {by0}..{by0 + H - 1}")


if __name__ == "__main__":
    main()
