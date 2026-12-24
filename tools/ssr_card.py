#!/usr/bin/env python3
"""
Special stage results screen (objects $7E / $7F) from the original art and `Special Stage Results.bin`: teal header over
the yellow oval on white, green tallies, mini Sonic for the continue.

The header is halved like the rest of the port; the tally rows keep the original width and lose half their height, as on
the end-of-act card (tools/cards.py), because the HUD font is unreadable at 4 px wide. MD (x, y) -> GB (x / 2, y / 2 + 16),
tally x - 80. Colours: 0 white, 1 yellow (ovals), 2 lilac (oval edge), 3 text.
Output: generated/ssr_card.h. Usage: tools/ssr_card.py [preview.png]
"""
from __future__ import annotations

import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cards as C  # noqa: E402
import fz_boss as F  # noqa: E402
import zart  # noqa: E402

P = zart.pal_lines("Special Stage Results.bin")
MINI = zart.nem_tiles(zart.NEM["Nem_MiniSonic"])
SSR = 21                                                     # first Map_SSR frame in cards.FR
CLS = np.zeros(16, np.uint8)
for i_, c_ in enumerate(P[0]):
    CLS[i_] = 0 if i_ == 0 else 1 if c_[0] > 180 and c_[1] > 150 and c_[2] < 60 else 2 if c_[0] == 181 and c_[2] == 255 else \
        3 if c_[0] < 60 else 0


def tile(n):
    if n < 0:
        return MINI[n + 47]
    return C.TILES[n] if n < len(C.TILES) else None


def draw(cv, frame, cx, cy, digits=False):
    for p in reversed(frame):
        if not digits and (p["tile"] >= 0x164 or -9 < p["tile"] < 0):
            continue
        k = 0
        for ix in range(p["w"]):
            for iy in range(p["h"]):
                t = tile(p["tile"] + k)
                k += 1
                if t is None:
                    continue
                t = t[:, ::-1] if p["hf"] else t
                t = t[::-1] if p["vf"] else t
                x0 = cx + p["x"] + 8 * (p["w"] - 1 - ix if p["hf"] else ix)
                y0 = cy + p["y"] + 8 * (p["h"] - 1 - iy if p["vf"] else iy)
                for y in range(8):
                    for x in range(8):
                        if t[y, x] and 0 <= y0 + y < cv.shape[0] and 0 <= x0 + x < cv.shape[1]:
                            cv[y0 + y, x0 + x] = CLS[t[y, x]]


def header(frm, x):
    ov, tx = np.zeros((224, 320), np.uint8), np.zeros((224, 320), np.uint8)
    draw(ov, C.FR[SSR + 3], 0x11C - 0x80, 0xC4 - 0x80)
    draw(tx, C.FR[SSR + frm], x - 0x80, 0xC4 - 0x80)
    q = lambda k: k.reshape(112, 2, 160, 2).transpose(0, 2, 1, 3).reshape(112, 160, 4)
    o, t = q(ov), q(tx)
    out = np.zeros((112, 160), np.uint8)
    out[(o > 0).sum(2) >= 2] = 1
    out[((o == 2).sum(2) >= 1) & ((o == 1).sum(2) <= 2)] = 2
    out[(t == 3).sum(2) >= 2] = 3                            # strokes; single pixels only in the upper half (serifs)
    out[((t == 3).sum(2) == 1) & ((t[:, :, 0] == 3) | (t[:, :, 1] == 3))] = 3
    return out[16:48]                                        # GB rows 4..7


def tallies():
    cv = np.zeros((48, 320), np.uint8)
    for i, frm in enumerate((1, 2, 6)):
        ov = [p for p in C.FR[SSR + frm] if p["tile"] == 110]
        tx = [dict(p, x=(p["x"] + 4) // 8 * 8 if p["tile"] in (0x66, 0x14A) else p["x"])
              for p in C.FR[SSR + frm] if p["tile"] != 110]
        draw(cv, ov, 0xA0, 8 + 16 * i)
        draw(cv, tx, 0xA0, 8 + 16 * i)
    return cv[::2][:, 80:240]


def mini():
    """mini Sonic, 2 frames of 2x3 cells at full size -> tiles, (tile, palette) per cell"""
    out, cell, ims = [], [], []
    for f in (4, 5):
        p = C.FR[SSR + f][-1]
        im = np.zeros((24, 16, 4), np.uint8)
        for c in range(2):
            for r in range(3):
                t = MINI[p["tile"] + 47 + c * 3 + r]
                for y in range(8):
                    for x in range(8):
                        if t[y, x]:
                            im[r * 8 + y, c * 8 + x] = (*P[1][int(t[y, x])], 255)
        ims += [im[r * 8:r * 8 + 8, c * 8:c * 8 + 8] for r in range(3) for c in range(2)]
    # the screen has no other sprites: every cell may use the best 3 of its own colours, 8 palettes in all
    import giant_ring as G
    own = [G.pal3(i) for i in ims]
    pals = sorted(set(map(tuple, own)))
    err = lambda i, p: F.quant(ims[i], [(0, 0, 0)] + list(p))[1]
    while len(pals) > 8:
        pals.remove(min(pals, key=lambda d: sum(min(err(i, p) for p in pals if p != d) for i in range(12))))
    for i in range(12):
        b = min(range(len(pals)), key=lambda k: err(i, pals[k]))
        out.append(F.enc(F.quant(ims[i], [(0, 0, 0)] + list(pals[b]))[0]))
        cell.append(b)
    pals += [pals[0]] * (8 - len(pals))
    return out, cell, [[(0, 0, 0)] + list(p) for p in pals]


def main():
    from gfx_converter import encode_2bpp_tile
    dg = []
    raw = open(os.path.join(zart.S1, "artunc", "HUD Numbers.unc"), "rb").read()
    for d in range(10):
        t = np.concatenate([C.decode_4bpp_tile(raw[(d * 2 + i) * 32:(d * 2 + i) * 32 + 32]) for i in (0, 1)])
        dg.append(CLS[np.asarray(t, int)][(1 if d in (5, 9) else 0)::2])
    tiles, idx = [bytes(16)], {bytes(16): 0}

    def tid(t):
        b = encode_2bpp_tile(t.astype(np.uint8))
        if b not in idx:
            idx[b] = len(tiles)
            tiles.append(b)
        return idx[b]
    for t in dg:
        tiles.append(encode_2bpp_tile(t.astype(np.uint8)))   # tiles 1..10
    imgs = [header(7, 0x120), header(0, 0x120), header(8, 0x118)]
    cut = lambda im: [[tid(im[r * 8:r * 8 + 8, c * 8:c * 8 + 8]) for c in range(20)] for r in range(im.shape[0] // 8)]
    heads = [cut(i) for i in imgs]
    tal = cut(tallies())
    mt, mc, mp = mini()
    assert len(tiles) <= 128, len(tiles)
    c15 = lambda c: (c[0] >> 3) | ((c[1] >> 3) << 5) | ((c[2] >> 3) << 10)
    W, Y, L = (255, 255, 255), (255, 255, 0), (181, 181, 255)
    fmt = lambda t: ", ".join(f"0x{b:02X}" for x in t for b in x)
    out = ["/* GENERATED by tools/ssr_card.py - special stage results screen (obj 7E) */", "#ifndef SSR_CARD_H", "#define SSR_CARD_H",
           f"#define SSR_NTILES {len(tiles)}      /* 0 = blank, 1..10 = digits */",
           f"static const uint8_t ssr_tiles[SSR_NTILES * 16] = {{ {fmt(tiles)} }};",
           "/* SPECIAL STAGE, CHAOS EMERALDS, SONIC GOT THEM ALL: 4 rows of 20 */",
           "static const uint8_t ssr_head[3][4][20] = { " + ", ".join("{ " + ", ".join("{ " + ", ".join(map(str, r)) + " }" for r in h) + " }" for h in heads) + " };",
           "/* SCORE, RING BONUS, CONTINUE */",
           "static const uint8_t ssr_tally[3][20] = { " + ", ".join("{ " + ", ".join(map(str, r)) + " }" for r in tal) + " };",
           "/* header palette (7), tally palette (0) */",
           "static const uint16_t ssr_pal[2][4] = { " + ", ".join("{ " + ", ".join(f"0x{c15(c):04X}" for c in p) + " }" for p in ((W, Y, L, (0, 181, 148)), (W, Y, L, (0, 200, 66)))) + " };",
           "/* mini Sonic: 2 frames of 2x3 cells, and their OBJ palettes */",
           f"static const uint8_t ssr_mini[{len(mt) * 16}] = {{ {fmt(mt)} }};",
           "static const uint8_t ssr_mini_pal[12] = { " + ", ".join(map(str, mc)) + " };",
           "static const uint16_t ssr_mini_pals[8][4] = { " + ", ".join("{ " + ", ".join(f"0x{c15(c):04X}" for c in p) + " }" for p in mp) + " };",
           "#endif", ""]
    open(os.path.join(C.GEN, "ssr_card.h"), "w").write("\n".join(out))
    print(len(tiles), "tiles")
    if len(sys.argv) > 1:
        from PIL import Image
        pal = [np.array([W, Y, L, t], np.uint8) for t in ((0, 181, 148), (0, 200, 66))]
        Image.fromarray(np.concatenate([pal[0][i] for i in imgs] + [
            pal[1][tallies()], pal[1][np.pad(np.concatenate(dg, 1), ((0, 0), (0, 80)))]])).resize((960, 768), 0).save(sys.argv[1])


if __name__ == "__main__":
    main()
