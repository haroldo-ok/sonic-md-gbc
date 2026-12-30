#!/usr/bin/env python3
"""
Ending sequence (`GM_Ending`, objects 87 / 88 / 89 and the animals of object 28) from the original art.

Sonic runs through the ending act with the normal level engine. From the moment he leaps at the camera (and, with all
emeralds, from the white flash on, when the flowers have come out) the still scene is a 160x128 picture made here from
the original chunks at half scale: the huge Sonic is part of the background, so he has no sprite limits. Up to 24
sprites on top add colours the 4 of a background cell cannot hold.

Output: generated/ending_data.h (maps, palettes, sprite lists; bank 62), generated/ending_art.h (tiles; bank 65).
Usage: tools/ending.py [preview.png]
"""
import os, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zart, title_layers as TL, palopt  # noqa: E401,E402
from compression import decompress_enigma, decompress_kosinski  # noqa: E402
from gfx_converter import decode_4bpp_tile, encode_2bpp_tile, load_md_palette_bytes, rgb555_to_rgb8  # noqa: E402

GEN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "generated")
S = zart.S1
TOP = 240                                      # MD y of the picture's top line
SONIC = (160, 434)                             # where he stands
rd = lambda *p: open(os.path.join(S, *p), "rb").read()
wds = lambda b: struct.unpack(">%dH" % (len(b) // 2), b)
maps = lambda n: TL.parse_mappings(os.path.join(S, "_maps", n + ".asm"))

V = {b + i: t for nm, b in ((n, zart._tile_expr(a)) for n, a in zart.plc("PLC_Ending"))
     for i, t in enumerate(zart.nem_tiles(zart.NEM[nm]))}
LV = zart.const("ArtTile_Level")
KOS = decompress_kosinski(rd("artkos", "Flowers at Ending.kos"))
PAL = np.array([rgb555_to_rgb8(c) for c in list(load_md_palette_bytes(rd("palette", "Sonic.bin"))[:16]) +
                list(load_md_palette_bytes(rd("palette", "Ending.bin"))[16:64])], float)
SKY = PAL[32]
M16 = wds(decompress_enigma(rd("map16", "GHZ.eni"), 0))
M256 = wds(decompress_kosinski(rd("map256", "GHZ.kos")))


def flowers(a, b, c, d):
    """`AniArt_Ending`: frames of the four animated flowers"""
    def put(raw, off, dst, n):
        for i in range(n):
            V[dst + i] = decode_4bpp_tile(raw[off + i * 32:off + i * 32 + 32])
    put(rd("artunc", "GHZ Flower Large.unc"), a * 512, LV + 0x35C, 16)
    put(KOS, a * 512, LV + 0x390, 16)
    put(rd("artunc", "GHZ Flower Small.unc"), b * 384, LV + 0x36C, 12)
    put(KOS, 0x400 + c * 512, LV + 0x380, 16)
    put(KOS, 0xA00 + d * 512, LV + 0x340, 16)


def chunk(cid):
    im = np.tile(SKY, (256, 256, 1)).astype(float)
    for q in range(256):
        w = M256[(cid - 1) * 256 + q]
        for k in range(4):
            v = M16[(w & 0x3FF) * 4 + k]
            t = V.get(v & 0x7FF)
            if t is None or not w & 0x3FF: continue
            cx, cy = k % 2, k // 2
            if v & 0x800: t = t[:, ::-1]
            if v & 0x1000: t = t[::-1]
            if w & 0x800: t, cx = t[:, ::-1], cx ^ 1
            if w & 0x1000: t, cy = t[::-1], cy ^ 1
            y, x = q // 16 * 16 + cy * 8, q % 16 * 16 + cx * 8
            im[y:y + 8, x:x + 8] = np.where((t > 0)[:, :, None], PAL[t + 16 * ((v >> 13) & 3)], im[y:y + 8, x:x + 8])
    return im


def sprite(im, frame, base, x, y, alpha=None):
    for p in reversed(frame):
        k = 0
        for cx in range(p["w"]):
            for cy in range(p["h"]):
                t = V[base + p["tile"] + k]
                k += 1
                if p["hf"]: t = t[:, ::-1]
                if p["vf"]: t = t[::-1]
                X = x + p["x"] + ((p["w"] - 1 - cx) if p["hf"] else cx) * 8
                Y = y + p["y"] + ((p["h"] - 1 - cy) if p["vf"] else cy) * 8
                for j, i in zip(*np.nonzero(t)):
                    if 0 <= Y + j < im.shape[0] and 0 <= X + i < im.shape[1]:
                        im[Y + j, X + i] = PAL[p["pal"] * 16 + t[j, i]]
                        if alpha is not None: alpha[Y + j, X + i] = 1


def half(im):
    return (im[0::2, 0::2] + im[1::2, 0::2] + im[0::2, 1::2] + im[1::2, 1::2]) / 4


def half_sprite(frame, base, size=192):
    """halved sprite: RGB + mask, origin in the middle"""
    im, al = np.zeros((size, size, 3)), np.zeros((size, size))
    sprite(im, frame, base, size // 2, size // 2, al)
    n = al[0::2, 0::2] + al[1::2, 0::2] + al[0::2, 1::2] + al[1::2, 1::2]
    rgb = half(im * al[:, :, None]) * 4 / np.maximum(n, 1)[:, :, None]
    return rgb, n >= 2


SMALL = {"T": "777 010 010 010 010", "H": "101 101 111 101 101", "E": "111 100 110 100 111", "D": "110 101 101 101 110",
         "G": "111 100 101 101 111", "O": "111 101 101 101 111", " ": "000 000 000 000 000"}


def logo():
    """48 x 16: "SONIC" halved, "THE HEDGEHOG" (3 px high when halved) reset in a 3 x 5 font"""
    rgb, m = half_sprite(maps("Ending Sequence STH")[0], zart.const("ArtTile_Ending_STH"))
    y0, x0 = 48 - 8, 48 - 24
    rgb, m = rgb[y0:y0 + 16, x0:x0 + 48].copy(), m[y0:y0 + 16, x0:x0 + 48].copy()
    rows = np.nonzero(m.any(1))[0]
    gap = [r for r in range(rows[0], rows[-1]) if not m[r].any() or m[r].sum() < 3]
    cut = 11
    big, bm = rgb[rows[0]:rows[0] + cut].copy(), m[rows[0]:rows[0] + cut].copy()
    rgb[:], m[:] = 0, False
    rgb[:cut], m[:cut] = big, bm
    if gap: m[max(0, gap[0] - rows[0]):cut + 0] &= m[max(0, gap[0] - rows[0]):cut + 0] & False
    x = 0
    for c in "THE HEDGEHOG":
        for r, bits in enumerate(SMALL[c].replace("7", "1").split()):
            for i, b in enumerate(bits):
                if b == "1": rgb[11 + r, x + i], m[11 + r, x + i] = (238, 238, 238), True
        x += 4
    return rgb, m


def scene(good, leap=False, with_logo=False):
    row = np.concatenate([chunk(c) for c in ((0x2E, 0x2F) if good else (0x28, 0x29))], 1)
    im = np.concatenate([np.tile(SKY, (256, 512, 1)), row], 0)[TOP:TOP + 256, :320].copy()
    if leap: sprite(im, maps("Ending Sequence Sonic")[7], zart.const("ArtTile_Ending_Sonic"), SONIC[0], SONIC[1] - TOP)
    im = half(im)
    if with_logo:
        rgb, m = logo()
        box = im[52:68, 8:56]
        box[m] = rgb[m]
    return im


def cells(im):
    return np.array([im[y:y + 8, x:x + 8].reshape(64, 3) for y in range(0, 128, 8) for x in range(0, 160, 8)])


def picture(good):
    """-> maps (tile, palette per cell), palettes, tiles, overlay sprites"""
    ims = []
    fl = ((0, 0, 0, 0), (1, 2, 2, 2)) if good else ((0, 0, 0, 0),)
    for lp, lg in (((0, 0),) if good else ()) + ((1, 1),):
        for f in fl:
            flowers(*f)
            ims.append(cells(scene(good, lp, lg)))
    flowers(0, 0, 0, 0)
    clean, sonic = cells(scene(good)), cells(scene(good, True, True))
    is_sonic = np.abs(cells(scene(good, True)) - clean).sum((1, 2)) > 50
    is_logo = (np.abs(sonic - clean).sum((1, 2)) > 50) & ~is_sonic
    allc = np.concatenate(ims)
    wt = np.concatenate([np.where(is_logo & (i >= (2 if good else 0)), 8.0, np.where(is_sonic & (i >= (2 if good else 0)), 4.0, 1.0)) for i in range(len(ims))])
    _, ix, cnt = np.unique(allc.reshape(len(allc), -1), axis=0, return_index=True, return_counts=True)
    pals = palopt.optimise(allc[ix], np.minimum(cnt, 4) * wt[ix], 7, tries=30, seed=3)
    # colour 0 of palette 0 must be the sky: the engine shows it where the map is empty
    pick = palopt.errs(allc, pals).argmin(1)
    tiles, out, rend = {bytes(16): 0}, [], []
    for c, j in zip(allc, pick):
        q = ((c[:, None] - pals[j][None]) ** 2).sum(2).argmin(1).astype(np.uint8)
        out.append((tiles.setdefault(encode_2bpp_tile(q.reshape(8, 8)), len(tiles)), int(j)))
        rend.append(pals[j][q])
    rend = np.array(rend).reshape(len(ims), 320, 64, 3)
    k = 2 if good else 0                       # the first leap picture
    ov = overlay(sonic, rend[k], is_sonic, 5, 24)
    return dict(maps=[out[i * 320:i * 320 + 320] for i in range(len(ims))], pals=pals, tiles=list(tiles), rend=rend, ov=ov, k=k)


def overlay(want, have, mask, npal, budget):
    """sprites that replace the worst pixels of background cells: palettes (3 colours) and (cell, palette, pixels)"""
    base = ((want - have) ** 2).sum(2)
    act = [c for c in np.nonzero(mask)[0] if base[c].sum() > 60000]
    best = None
    for seed in range(12):
        rng = np.random.default_rng(seed)
        P = []
        for _ in range(npal):
            c = rng.choice(act, p=base[act].sum(1) / base[act].sum())
            P.append(palopt.km(want[c], base[c] + 1, 3, rng))
        P = np.array(P)
        for it in range(15):
            d = ((want[act][:, None, :, None] - P[None, :, None]) ** 2).sum(4)          # cell, pal, px, colour
            gain = np.maximum(base[act][:, None] - d.min(3), 0)
            a = gain.sum(2).argmax(1)
            if it == 14: break
            for j in range(npal):
                px, w = [], []
                for n, c in enumerate(act):
                    if a[n] == j:
                        g = gain[n, j] > 0
                        px.append(want[c][g]); w.append(np.ones(g.sum()))
                if px and sum(map(len, px)) >= 3: P[j] = palopt.km(np.concatenate(px), np.concatenate(w), 3, rng, P[j], 3)
        P = palopt.rnd5(P)
        d = ((want[act][:, None, :, None] - P[None, :, None]) ** 2).sum(4)
        gain = np.maximum(base[act][:, None] - d.min(3), 0)
        order, rows, chosen, tot = np.argsort(-gain.sum(2).max(1)), {}, [], 0
        for n in order:
            r = act[n] // 20
            if len(chosen) >= budget or rows.get(r, 0) >= 9: continue
            j = int(gain[n].sum(1).argmax())
            q = np.where(gain[n, j] > 0, d[n, j].argmin(1) + 1, 0).astype(np.uint8)
            chosen.append((int(act[n]), j, q)); rows[r] = rows.get(r, 0) + 1; tot += gain[n, j].sum()
        if best is None or tot > best[0]: best = (tot, P, chosen)
    return best[1], best[2]


def sprite_set(frames, npal, layer2, tries=30):
    """halved sprites -> palettes, tiles, lists of (dx, dy, tile, palette) per frame, sprites in front first"""
    cut = []
    for rgb, m in frames:
        ys, xs = np.nonzero(m)
        c0 = 48
        bestn = None
        for oy in range(8):
            for ox in range(8):
                cs = {((y - oy) // 8, (x - ox) // 8) for y, x in zip(ys, xs)}
                if bestn is None or len(cs) < bestn[0]: bestn = (len(cs), oy, ox, cs)
        _, oy, ox, cs = bestn
        for r, c in sorted(cs):
            y, x = r * 8 + oy, c * 8 + ox
            cut.append((len(cut), id(m), x - c0, y - c0, rgb[y:y + 8, x:x + 8].reshape(64, 3), m[y:y + 8, x:x + 8].reshape(64)))
    best = None
    for seed in range(tries):
        rng = np.random.default_rng(seed)
        P = []
        while len(P) < npal:
            e = np.array([min([((c[4][c[5]][:, None] - p[None]) ** 2).sum(2).min(1).sum() for p in P] or [1]) for c in cut]) + 1e-3
            c = cut[rng.choice(len(cut), p=e / e.sum())]
            px = c[4][c[5]]
            P.append(palopt.km(px, np.ones(len(px)), 3, rng) if len(px) >= 3 else np.tile(px[:1], (3, 1)))
        for _ in range(12):
            a = [int(np.argmin([((c[4][c[5]][:, None] - p[None]) ** 2).sum(2).min(1).sum() for p in P])) for c in cut]
            for j in range(npal):
                px = [c[4][c[5]] for c, k in zip(cut, a) if k == j]
                if px:
                    px = np.concatenate(px)
                    P[j] = palopt.km(px, np.ones(len(px)), 3, rng, P[j], 3)
        P = palopt.rnd5(np.array(P))
        e = sum(min(((c[4][c[5]][:, None] - p[None]) ** 2).sum(2).min(1).sum() for p in P) for c in cut)
        if best is None or e < best[0]: best = (e, P)
    P, tiles, lists = best[1], {}, {}

    def add(q):
        return tiles.setdefault(encode_2bpp_tile(q.reshape(8, 8)), len(tiles))
    for _, fid, dx, dy, rgb, m in cut:
        d = ((rgb[None, :, None] - P[:, None]) ** 2).sum(3)                               # pal, px, colour
        e = d.min(2) * m
        j = int(e.sum(1).argmin())
        q = np.where(m, d[j].argmin(1) + 1, 0).astype(np.uint8)
        gain = np.maximum(e[j][None] - e, 0) * m
        j2 = int(gain.sum(1).argmax())
        out = lists.setdefault(fid, [])
        if layer2 and gain[j2].sum() > layer2:
            out.insert(0, (dx, dy, add(np.where(gain[j2] > 0, d[j2].argmin(1) + 1, 0).astype(np.uint8)), j2))
        out.append((dx, dy, add(q), j))
    return P, list(tiles), [lists[id(m)] for _, m in frames]


def rgb555(c):
    r, g, b = (int(round(v * 31 / 255)) for v in c)
    return r | g << 5 | b << 10


def main():
    data, art = ["/* Auto-generated by tools/ending.py - do not edit. */"], ["/* Auto-generated by tools/ending.py - do not edit. */"]
    arr = lambda out, n, d, t="uint8_t": out.append(f"static const {t} {n}[] = {{ " + ",".join(map(str, d)) + " };")
    pics = []
    for g, nm in ((0, "bad"), (1, "good")):
        p = picture(g)
        pics.append(p)
        print(nm, "tiles", len(p["tiles"]), "maps", len(p["maps"]), "overlay", len(p["ov"][1]))
        assert len(p["tiles"]) <= 256
        data.append(f"#define END_{nm.upper()}_TILES {len(p['tiles'])}")
        arr(data, f"end_{nm}_map", [v for m in p["maps"] for v in [t for t, _ in m] + [k for _, k in m]])
        arr(data, f"end_{nm}_pal", [rgb555(c) for q in p["pals"] for c in q], "uint16_t")
        arr(data, f"end_{nm}_ov", [v for c, j, _ in p["ov"][1] for v in (c % 20 * 8, c // 20 * 8, j)] + [255])
        arr(data, f"end_{nm}_ovpal", [v for q in p["ov"][0] for v in [0] + [rgb555(c) for c in q]], "uint16_t")
        art.append(f"#define END_{nm.upper()}_TILES {len(p['tiles'])}\n#define END_{nm.upper()}_OVS {len(p['ov'][1])}")
        arr(art, f"end_{nm}_tiles", b"".join(p["tiles"]))
        arr(art, f"end_{nm}_ovtiles", b"".join(encode_2bpp_tile(q.reshape(8, 8)) for _, _, q in p["ov"][1]))

    def sprites(nm, frames, npal, layer2, tile0, pal0, bank=8):
        P, tiles, lists = sprite_set(frames, npal, layer2)
        print(nm, "tiles", len(tiles), "sprites", [len(l) for l in lists])
        arr(data, f"end_{nm}_pal", [v for q in P for v in [0] + [rgb555(c) for c in q]], "uint16_t")
        off, flat = [], []
        for l in lists:
            off.append(len(flat))
            for dx, dy, t, j in l: flat += [dx & 255, dy & 255, tile0 + t, bank | (pal0 + j)]
            flat += [128]
        assert len(flat) < 256 or nm == "pose", len(flat)
        arr(data, f"end_{nm}_off", off, "uint16_t")
        arr(data, f"end_{nm}_spr", flat)
        art.append(f"#define END_{nm.upper()}_TILES {len(tiles)}\n#define END_{nm.upper()}_T0 {tile0}")
        arr(art, f"end_{nm}_tiles", b"".join(tiles))
        return P, tiles, lists, tile0 + len(tiles)
    es, ec, an = maps("Ending Sequence Sonic"), maps("Ending Sequence Emeralds"), [maps(f"Animals {i}") for i in (1, 2, 3)]
    A = lambda n, m: [half_sprite(an[m - 1][f], zart.const("ArtTile_Ending_" + n)) for f in (0, 1)]
    beasts = A("Flicky", 2) + A("Rabbit", 1) + A("Penguin", 1) + A("Seal", 2) + A("Pig", 3) + A("Chicken", 2) + A("Squirrel", 3)
    # OBJ tiles in VRAM bank 1, palettes: animals 5-7; poses 2, 3; emeralds 0, 1, 4; logo 1; leap overlay 0-4
    a = sprites("animal", beasts, 3, 0, 0, 5)
    pose = sprites("pose", [half_sprite(es[f], zart.const("ArtTile_Ending_Sonic")) for f in (0, 1, 2, 3, 5, 6)], 2, 9000, a[3], 2)
    ems = [half_sprite(ec[f], zart.const("ArtTile_Ending_Emeralds")) for f in range(1, 7)]
    # stronger blue: with 9 colours for 6 emeralds the blue one would come out as grey as the grey one
    ems[0] = (np.clip(ems[0][0] * (0.45, 0.6, 1.0), 0, 255), ems[0][1])
    e = sprites("em", ems, 3, 0, pose[3], 0)
    data[-1] = data[-1].replace(",10,", ",12,").replace(",10 ", ",12 ")    # palette 2 -> 4 (attributes only: 8 | 2)
    lg, lm = logo()
    big = np.zeros((96, 96, 3)), np.zeros((96, 96), bool)
    big[0][40:56, 24:72], big[1][40:56, 24:72] = lg, lm
    l = sprites("logo", [big], 1, 0, 64, 1, 0)                      # VRAM bank 0
    assert e[3] + 24 <= 128
    data.append(f"#define END_OV_T0 {e[3]}")
    art.append(f"#define END_OV_T0 {e[3]}")
    open(os.path.join(GEN, "ending_data.h"), "w").write("\n".join(data) + "\n")
    open(os.path.join(GEN, "ending_art.h"), "w").write("\n".join(art) + "\n")
    if len(sys.argv) > 1:
        from PIL import Image
        W = Image.new("RGB", (1280, 768))
        for i, p in enumerate(pics):
            for col, n in enumerate([p["k"], 0]):
                im = np.concatenate([np.concatenate(list(p["rend"][n][r * 20:r * 20 + 20].reshape(20, 8, 8, 3)), 1) for r in range(16)], 0)
                for c, j, q in p["ov"][1]:
                    y, x = c // 20 * 8, c % 20 * 8
                    qq = q.reshape(8, 8)
                    im[y:y + 8, x:x + 8][qq > 0] = p["ov"][0][j][qq[qq > 0] - 1]
                W.paste(Image.fromarray(im.astype(np.uint8)).resize((640, 512) if 0 else (480, 384), 0), (col * 480, i * 384))
        x = 965
        def show(P, tiles, lists, y):
            from_t = {}
            for n, ls in enumerate(lists):
                cv = np.tile(SKY, (56, 40, 1))
                for dx, dy, t, j in reversed(ls):
                    b = tiles[t]
                    for yy in range(8):
                        for xx in range(8):
                            v = (b[yy * 2] >> (7 - xx) & 1) | (b[yy * 2 + 1] >> (7 - xx) & 1) << 1
                            if v and 0 <= 40 + dy + yy < 56 and 0 <= 20 + dx + xx < 40: cv[40 + dy + yy, 20 + dx + xx] = P[j][v - 1]
                W.paste(Image.fromarray(cv.astype(np.uint8)).resize((80, 112), 0), (960 + n % 4 * 80, y + n // 4 * 112))
        show(*a[:3], 0); show(*pose[:3], 448); show(*e[:3], 680 - 8)
        W.save(sys.argv[1])


if __name__ == "__main__":
    main()
