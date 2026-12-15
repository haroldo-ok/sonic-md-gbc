#!/usr/bin/env python3
"""
Zone title cards (object 34) and the end-of-act "SONIC HAS PASSED" card (object 3A) from the original art.

Every piece is drawn from `_maps/Title Cards.asm` with the title-card font (`Nem_TitleCard`) and the HUD art
(`Nem_Hud`, at ArtTile_HUD = ArtTile_Title_Card + 330) at its final on-screen position (`Card_ConData` /
`Card_ItemData`, `Got_ItemData`), on the 320x224 MD screen. Pixels are first sorted into the four colours the
Game Boy window can show with one palette (black, oval blue, yellow / orange, white / grey), then halved like the
rest of the port: a half-scale pixel is yellow if any of its 2x2 source pixels is, else white if any is, else blue
if at least two are, else black (thin serif strokes survive, the anti-aliasing does not turn blue).

Title card: full-screen window, MD (x, y) -> GB (x / 2, y / 2 + 16).
End-of-act card: a 7-row window band at the bottom of the screen (the level stays visible above it). The header
(SONIC HAS / PASSED / oval / ACT n) is halved like the title cards; the tally rows keep the original width and only
lose half their height, because the 8x16 HUD font is unreadable at 4 px wide. Their digits (HUD digits, 8x8) are
whole tiles, so the run-time count only rewrites map cells.

Output: generated/cards_data.h (unique tiles, per-card tile lists and maps, digit glyphs, palettes).
Usage: tools/cards.py [preview_dir]
"""
from __future__ import annotations

import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zart  # noqa: E402
from gfx_converter import decode_4bpp_tile, encode_2bpp_tile  # noqa: E402

GEN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "generated")
PAL = [(0, 0, 0), (112, 112, 232), (255, 238, 0), (255, 255, 255)]
MAX_TILES = 47                     # window font slots 81..127 (80 = blank)

# port act order (GHZ, MZ, SYZ, LZ, SLZ, SBZ) -> Map_Card name frame / Card_ConData entry
ZONE_FRAME = [0, 2, 4, 1, 3, 5]
CON = {  # Card_ConData target x: name, ZONE, ACT, oval
    0: (0x120, 0x13C, 0x154, 0x154), 1: (0x120, 0x134, 0x14C, 0x14C), 2: (0x120, 0x120, 0x138, 0x138),
    3: (0x120, 0x13C, 0x154, 0x154), 4: (0x120, 0x144, 0x15C, 0x15C), 5: (0x120, 0x144, 0x15C, 0x15C),
    0xB: (0x120, 0x124, None, 0x12C)}                                       # FZ: no act number


def _num(tok):
    tok = tok.strip()
    neg = tok.startswith("-")
    tok = tok.lstrip("-")
    v = int(tok[1:], 16) if tok.startswith("$") else int(tok, 10)
    return -v if neg else v


def parse(path):
    text = open(path, encoding="latin-1").read()
    entries = re.findall(r"mappingsTableEntry\.w\s+\.?(\w+)", text)
    labels, cur = {}, None
    for line in text.splitlines():
        line = line.split(";")[0].rstrip()
        m = re.match(r"^\.?(\w+):\s*spriteHeader", line)
        if m:
            cur = m.group(1)
            labels[cur] = []
            continue
        m = re.search(r"spritePiece\s+(.*)$", line)
        if m and cur:
            a = [_num(t) for t in m.group(1).split(",")]
            labels[cur].append(dict(x=a[0], y=a[1], w=a[2], h=a[3], tile=a[4], hf=a[5], vf=a[6], pal=a[7] if len(a) > 7 else 0))
    return [labels.get(e, []) for e in entries]


FR = parse(os.path.join(zart.S1, "_maps", "Title Cards.asm"))
TILES = zart.nem_tiles(zart.NEM["Nem_TitleCard"])
TILES = TILES + [np.zeros((8, 8), np.uint8)] * (330 - len(TILES)) + zart.nem_tiles(zart.NEM["Nem_Hud"])
_HUDNUM = open(os.path.join(zart.S1, "artunc", "HUD Numbers.unc"), "rb").read()
# "E" of SCORE: `Hud_Base` writes `Art_Hud` glyph $16 (tiles $16, $17) right after the HUD art (tile 354)
TILES += [decode_4bpp_tile(_HUDNUM[t * 32:t * 32 + 32]) for t in (0x16, 0x17)]
SONIC = zart.sonic_line()


def classify_rgb(c):
    r, g, b = (c[..., i].astype(int) for i in range(3))
    nz = (r + g + b) > 0
    blue = nz & (b > r + 40)
    yel = nz & ~blue & (r > 180) & (b < 120)
    k = np.zeros(c.shape[:2], np.uint8)
    k[nz] = 3
    k[blue] = 1
    k[yel] = 2
    return k


def draw(canvas, frame, cx, cy, skip_dynamic=False):
    """Draw a mapping frame; earlier pieces / objects end up on top, so callers draw back to front."""
    for p in reversed(frame):
        if skip_dynamic and (p["tile"] < 0 or p["tile"] >= 0x164):
            continue                                                           # tally digits: run time
        k = 0
        for ix in range(p["w"]):
            for iy in range(p["h"]):
                t = TILES[p["tile"] + k]
                k += 1
                if p["hf"]:
                    t = t[:, ::-1]
                if p["vf"]:
                    t = t[::-1, :]
                xx = (p["w"] - 1 - ix) if p["hf"] else ix
                yy = (p["h"] - 1 - iy) if p["vf"] else iy
                x0, y0 = cx + p["x"] + xx * 8, cy + p["y"] + yy * 8
                for y in range(8):
                    for x in range(8):
                        v = int(t[y, x])
                        if v and 0 <= y0 + y < canvas.shape[0] and 0 <= x0 + x < canvas.shape[1]:
                            canvas[y0 + y, x0 + x] = SONIC[v]


def halve(k):
    h, w = k.shape
    q = k.reshape(h // 2, 2, w // 2, 2).transpose(0, 2, 1, 3).reshape(h // 2, w // 2, 4)
    out = np.zeros((h // 2, w // 2), np.uint8)
    out[(q == 1).sum(axis=2) >= 2] = 1
    out[(q == 3).sum(axis=2) >= 1] = 3
    out[(q == 2).sum(axis=2) >= 1] = 2
    return out


def title_card(act):
    if act >= 18:
        zf = 0xB if act == 18 else 0
        an = None if act == 18 else 0
    else:
        zf, an = ZONE_FRAME[act // 3], act % 3
    nx, zx, ax, ox = CON[zf]
    md = np.zeros((224, 320, 3), np.uint8)
    items = [(zf, nx, 0xD0), (6, zx, 0xE4)]
    if an is not None and ax is not None:
        items.append((7 + an, ax, 0xEA))
    items.append((10, ox, 0xE0))
    for frm, x, y in reversed(items):
        draw(md, FR[frm], x - 0x80, y - 0x80)
    gb = np.zeros((144, 160), np.uint8)
    gb[16:128] = halve(classify_rgb(md))
    return gb


GOT_ROWS = [  # (band tile row, first cell column, digit count): score, time bonus, ring bonus
    (4, 13, 7), (5, 15, 5), (6, 15, 5)]


def _squash(k, phase=0):
    """Halve the height only (8x16 HUD font -> 8x8): the font draws (almost) every row twice, so one row of
    each pair is the 8x8 letter. Or-ing the pairs instead smeared B into D and G into O. The few glyphs whose
    single rows matter are picked by hand: digits 5 and 9 read right from the odd rows, all else from the even
    rows."""
    return k[phase::2].copy()


def got_card(an):
    """Header ("SONIC HAS PASSED", oval, ACT n) at half scale in band rows 0..3; the three tally rows keep the
    original width (MD x 80..239 -> 0..159, the HUD font cannot be halved horizontally and stay readable) and
    half the height, in band rows 4..6. Pieces of the tally rows are snapped to the 8 px grid (<= 3 px)."""
    md = np.zeros((224, 320, 3), np.uint8)
    for frm, x, y in reversed([(0, 0x124, 0xBC), (1, 0x120, 0xD0), (6 + an, 0x14C, 0xD6 + 4), (5, 0x14C, 0xCC + 4)]):
        f = FR[12 + frm]        # (oval + ACT 4 px lower: its cells line up with the tile grid, 2 tiles fewer)
        if frm == 6 + an:       # the 4 px high "ACT" inside the oval is dropped (2 tiles); its number stays
            f = [p for p in f if p["tile"] != 83]
        if frm in (0, 1):   # "SONIC HAS" / "PASSED": each letter onto whole tiles once halved, order kept
            # gaps between letters rounded up to 16 MD px (8 once halved); the 8 px wide I is centred in its cell
            snapped, ax, px0 = [], None, None
            for p in sorted(f, key=lambda q: q["x"]):
                sx = x - 0x80 + p["x"]
                ax = (sx + 8) // 16 * 16 if ax is None else ax + (sx - px0 + 15) // 16 * 16
                px0 = sx
                snapped.append(dict(p, x=ax + (4 if p["w"] == 1 else 0) - (x - 0x80)))
            f = snapped
        draw(md, f, x - 0x80, y - 0x80)
    band = np.zeros((56, 160), np.uint8)
    band[6:32] = halve(classify_rgb(md))[24:50]                              # MD y 48..99 -> band y 6..31
    tal = np.zeros((48, 320, 3), np.uint8)
    for i, frm in enumerate((2, 3, 4)):
        # BONU / S snapped to the 8 px grid; the small oval sits right after SCORE / BONUS instead of behind
        # their last letter, so E and S stay plain letters shared with the other words
        f = [dict(p, x=(-0x28 if frm == 2 else 0) if p["tile"] == 0x6E
                  else (p["x"] + 4) // 8 * 8 if p["tile"] in (0x66, 0x14A) else p["x"]) for p in FR[12 + frm]]
        draw(tal, f, 0x120 - 0x80, 8 + 16 * i, skip_dynamic=True)
    sq = _squash(classify_rgb(tal)[:, 80:240])
    # the tally words mix glyphs from the HUD art and the title-card art (two slightly different O, N, E, R, I):
    # one shape per letter, the first one met, saves the tiles the 47-tile window budget does not have
    canon = {}
    for r, word in enumerate(("SCORE", "TIME BONUS", "RING BONUS")):
        for i, ch in enumerate(word):
            if ch == " ":
                continue
            cell = sq[r * 8:r * 8 + 8, i * 8:i * 8 + 8]
            if ch in canon:
                cell[:] = canon[ch]
            else:
                canon[ch] = cell.copy()
    band[32:56] = sq
    return band


def digit_glyphs():
    raw = open(os.path.join(zart.S1, "artunc", "HUD Numbers.unc"), "rb").read()
    out = []
    for d in range(10):
        md = np.zeros((16, 8, 3), np.uint8)
        for half_i in range(2):
            t = decode_4bpp_tile(raw[(d * 2 + half_i) * 32:(d * 2 + half_i) * 32 + 32])
            for y in range(8):
                for x in range(8):
                    if t[y, x]:
                        md[half_i * 8 + y, x] = SONIC[int(t[y, x])]
        out.append(_squash(classify_rgb(md), 1 if d in (5, 9) else 0))        # 8x8
    return out


def main():
    uniq = [bytes(16)]
    index = {bytes(16): 0}

    def tile_id(tb):
        if tb not in index:
            index[tb] = len(uniq)
            uniq.append(tb)
        return index[tb]

    def cut(img, preset=(), budget=MAX_TILES):
        dyn = ()
        rows, cols = img.shape[0] // 8, 20
        px = {(r, c): img[r * 8:r * 8 + 8, c * 8:c * 8 + 8].copy() for r in range(rows) for c in range(cols)}
        # over budget: fold the two most alike tiles into one (a few pixels of difference) until it fits
        while True:
            distinct = {}
            for k, t in px.items():
                if k not in dyn and t.any():
                    distinct.setdefault(t.tobytes(), t)
            if len(distinct) <= budget:
                break
            ts = [t for t in distinct.values() if (t == 1).any() and not (t >= 2).any()]   # oval edge only
            assert len(ts) >= 2, f"over budget ({len(distinct)} > {budget}) and no plain oval tiles left to fold"
            best = min(((int((a != b).sum()), i, j) for i, a in enumerate(ts) for j, b in enumerate(ts) if i < j))
            _, i, j = best
            a, b = ts[i], ts[j]
            for k in px:
                if np.array_equal(px[k], b):
                    px[k] = a.copy()
        cells = [[encode_2bpp_tile(px[(r, c)]) for c in range(cols)] for r in range(rows)]
        nz = [(r, c) for r in range(rows) for c in range(cols) if cells[r][c] != bytes(16) or (r, c) in dyn]
        r0, r1 = min(r for r, _ in nz), max(r for r, _ in nz) + 1
        c0, c1 = min(c for _, c in nz), max(c for _, c in nz) + 1
        if preset:                                       # the band always spans the full width
            c0, c1, r0 = 0, 20, 0
        local, tmap = [tile_id(t) for t in preset], []
        for r in range(r0, r1):
            for c in range(c0, c1):
                if (r, c) in dyn:
                    tmap.append(0xFE)
                    continue
                g = tile_id(cells[r][c])
                if g == 0:
                    tmap.append(0)
                    continue
                if g not in local:
                    local.append(g)
                tmap.append(local.index(g) + 1)
        return (c0, r0, c1 - c0, r1 - r0), local, tmap

    cards = [cut(title_card(a)) for a in range(20)]
    glyphs = digit_glyphs()
    dig = [encode_2bpp_tile(g) for g in glyphs]
    gots = [cut(got_card(an), dig, MAX_TILES - len(dig)) for an in range(3)]
    for rect, local, _ in cards + gots:
        assert len(local) <= MAX_TILES, (rect, len(local))

    def rgb555(c):
        return (c[0] >> 3) | ((c[1] >> 3) << 5) | ((c[2] >> 3) << 10)

    h = ["/* GENERATED by tools/cards.py - original title cards (obj 34) and end-of-act card (obj 3A). */",
         "#ifndef CARDS_DATA_H", "#define CARDS_DATA_H", f"#define CARD_NUNIQ {len(uniq)}",
         "static const uint8_t card_tiles[CARD_NUNIQ][16] = {"]
    h += ["    { " + ", ".join(f"0x{b:02X}" for b in t) + " }," for t in uniq]
    h.append("};")
    h.append("/* x, y, w, h (window cells), number of tiles; then tile list (card_tiles ids), then w*h map bytes:")
    h.append("   0 = blank, n = the n-th listed tile, $FE = dynamic tally tile */")

    def emit(name, lst):
        h.append(f"static const uint8_t {name}[{len(lst)}][] = {{")

    blobs = []
    for i, ((x, y, w, hh), local, tmap) in enumerate(cards + gots):
        blob = [x, y, w, hh, len(local)] + local + tmap
        assert all(v < 256 for v in blob)
        blobs.append(blob)
        h.append(f"static const uint8_t card_{i}[{len(blob)}] = {{ " + ", ".join(str(v) for v in blob) + " };")
    h.append("static const uint8_t *const card_list[23] = { " + ", ".join(f"card_{i}" for i in range(23)) + " };")
    h.append(f"#define CARD_GOT0 20")
    h.append("/* end-of-act card: digits are its first 10 tiles (digit d = window tile 81 + d); tally rows:")
    h.append("   { band row, first cell column, digits } (score, time bonus, ring bonus) */")
    h.append("static const uint8_t card_rows[3][3] = { " + ", ".join(f"{{ {r}, {c}, {n} }}" for r, c, n in GOT_ROWS) + " };")
    h.append("static const uint16_t card_pal[4] = { " + ", ".join(f"0x{rgb555(c):04X}" for c in PAL) + " };")
    h += ["#endif", ""]
    open(os.path.join(GEN, "cards_data.h"), "w").write("\n".join(h))
    total = len(uniq) * 16 + sum(len(b) for b in blobs)
    print(f"cards: {len(uniq)} unique tiles, {total} bytes; max tiles/card "
          f"{max(len(c[1]) for c in cards)} title, {max(len(g[1]) for g in gots)} end-of-act")
    if len(sys.argv) > 1:
        from PIL import Image
        P = np.array(PAL, np.uint8)
        for a in (0, 7, 14, 18):
            Image.fromarray(P[title_card(a)]).resize((480, 432), 0).save(os.path.join(sys.argv[1], f"tc{a}.png"))
        b = got_card(0)
        for r, c0, n in GOT_ROWS:
            for i, d in enumerate((1, 2, 3, 4, 5, 6, 7)[:n]):
                b[r * 8:r * 8 + 8, (c0 + i) * 8:(c0 + i) * 8 + 8] = glyphs[d]
        Image.fromarray(P[b]).resize((480, 168), 0).save(os.path.join(sys.argv[1], "got.png"))


if __name__ == "__main__":
    main()
