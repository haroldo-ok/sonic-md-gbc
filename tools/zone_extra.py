#!/usr/bin/env python3
"""
Extra object art for Labyrinth / Scrap Brain, loaded per act over sprite tiles the act does not use (the boss, giant
ring and prison capsule slots, 68..127 of VRAM bank 1): gargoyle, conveyor wheel and platforms, pole, flapping door,
waterfalls (LZ, SBZ3); rotating junction (SBZ1); running disc spot, Eggman, his button and the trap floor (SBZ2).
Half-scale 8x8 cells in the zone's OBJ palettes, flips shared.  Output: generated/zone_extra_lz.h (src/lz_zone.c, bank 79), generated/zone_extra_conv.h (src/lz_conveyor.c, bank 69), generated/zone_extra_sbz.h (src/sbz_zone.c, bank 78)
Usage: tools/zone_extra.py [preview.png]
"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zart, title_layers as TL  # noqa: E401,E402
from gfx_converter import encode_2bpp_tile, rgb555_to_rgb8  # noqa: E402

GEN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "generated")
C = zart.const
GREEN = [(8, 80, 64), (36, 196, 148), (212, 252, 236)]       # OBJ palette 3 in LZ / SBZ3 (no badnik there uses it)


def palettes(vset, green):
    z = json.load(open(os.path.join(GEN, "zp_pals.json")))[str(vset)]
    p = {1: [(16, 16, 24), (244, 28, 24), (252, 252, 252)], 2: [(80, 80, 0), (248, 248, 0), (248, 248, 248)],
         4: [(16, 24, 56), (36, 148, 248), (248, 252, 252)], 5: [(24, 28, 36), (148, 168, 192), (252, 252, 252)],
         6: [rgb555_to_rgb8(c) for c in z[1:4]], 7: [rgb555_to_rgb8(c) for c in z[5:8]]}
    if green: p[3] = GREEN
    return {k: np.array(v, float) for k, v in p.items()}


class Set:
    def __init__(self, name, plcs, pal, vset, green=False):
        self.name, self.img = name, zart.vram_image(plcs, ())
        self.zp, self.so = zart.pal_lines(pal), zart.sonic_line()
        self.P = palettes(vset, green)
        self.tiles, self.groups, self.index = [], {}, {}

    def half(self, file, idx, base, line, crop=None):
        fr = TL.parse_mappings(os.path.join(zart.S1, "_maps", file + ".asm"))[idx]
        im, al = np.zeros((160, 160, 3)), np.zeros((160, 160))
        for p in reversed(fr):
            k = 0
            ln = (p["pal"] + line) & 3
            cr = np.array(self.so if ln == 0 else self.zp[ln - 1], float)
            for cx in range(p["w"]):
                for cy in range(p["h"]):
                    t = self.img.get(base + p["tile"] + k)
                    k += 1
                    if t is None: continue
                    if p["hf"]: t = t[:, ::-1]
                    if p["vf"]: t = t[::-1]
                    X = 80 + p["x"] + ((p["w"] - 1 - cx) if p["hf"] else cx) * 8
                    Y = 80 + p["y"] + ((p["h"] - 1 - cy) if p["vf"] else cy) * 8
                    m = t > 0
                    im[Y:Y + 8, X:X + 8][m] = cr[t][m]
                    al[Y:Y + 8, X:X + 8][m] = 1
        if crop:
            keep = np.zeros_like(al); keep[80 + crop[1]:80 + crop[3], 80 + crop[0]:80 + crop[2]] = 1
            al *= keep
        s = lambda a: a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2]
        n = s(al)
        return s(im * al[:, :, None]) / np.maximum(n, 1)[:, :, None], n >= 2

    def add(self, name, canvas, pals, second=0):
        """`second`: add another sprite on a cell if it lowers the squared error by more than this"""
        rgb, m = canvas
        ys, xs = np.nonzero(m)
        best = None
        for oy in range(8):
            for ox in range(8):
                cs = {((y - oy) // 8, (x - ox) // 8) for y, x in zip(ys, xs)}
                if best is None or len(cs) < best[0]: best = (len(cs), oy, ox, cs)
        _, oy, ox, cs = best
        top, base = [], []
        for r, c in sorted(cs):
            y, x = r * 8 + oy, c * 8 + ox
            t, mm = rgb[y:y + 8, x:x + 8], m[y:y + 8, x:x + 8]
            d = {p: ((t[:, :, None] - self.P[p][None, None]) ** 2).sum(3) for p in pals}
            e = {p: d[p].min(2) * mm for p in pals}
            j = min(pals, key=lambda p: e[p].sum())
            q = np.where(mm, d[j].argmin(2) + 1, 0).astype(np.uint8)
            if second:
                g = {p: np.maximum(e[j] - e[p], 0) for p in pals}
                k = max(pals, key=lambda p: g[p].sum())
                if g[k].sum() > second:
                    top.append((x - 40, y - 40) + self.tile(np.where(g[k] > 1500, d[k].argmin(2) + 1, 0).astype(np.uint8), k))
            base.append((x - 40, y - 40) + self.tile(q, j))
        self.groups[name] = top + base

    def tile(self, q, pal):
        for f in range(4):
            v = q[:, ::-1] if f & 1 else q
            v = v[::-1] if f & 2 else v
            k = np.ascontiguousarray(v).tobytes()
            if k in self.index: return self.index[k], pal | (0x20 if f & 1 else 0) | (0x40 if f & 2 else 0)
        self.index[q.tobytes()] = len(self.tiles)
        self.tiles.append(encode_2bpp_tile(q))
        return len(self.tiles) - 1, pal


def conveyors():
    """Object 63: every group of platforms runs round a polygon at 1 px a frame along the longer axis. Tables: the
    position on the loop every 2 frames, in GB pixels from the group's corner, and where each platform starts."""
    import re, struct
    src = open(os.path.join(zart.S1, "_incObj", "63 LZ Conveyor.asm")).read()
    out, base, offs, starts, pts_all = [], [], [], [], []
    for g in range(6):
        t = src[src.index(f".group{g}:"):]
        bx, by = (int(re.search(rf"\.base{a}_{g}:?\s*=\s*\$(\w+)", t)[1], 16) for a in "XY")
        n = int(re.search(r"dc\.w\s+(\d+)\*4", t)[1])
        c = re.findall(rf"\.baseX_{g}([+-])\$(\w+),\s*\.baseY_{g}([+-])\$(\w+)", t)[:n]
        assert len(c) == n
        c = [(bx + int(a + x, 16), by + int(b + y, 16)) for a, x, b, y in c]
        path, cum = [], []
        for i in range(n):                                    # segment i ends at corner i
            (x0, y0), (x1, y1) = c[i - 1], c[i]
            m = max(abs(x1 - x0), abs(y1 - y0))
            cum.append(len(path))
            path += [(x0 + (x1 - x0) * k / m, y0 + (y1 - y0) * k / m) for k in range(m)]
        d = open(os.path.join(zart.S1, "objpos", "platforms", ("lz1pf1", "lz1pf2", "lz2pf1", "lz2pf2", "lz3pf1", "lz3pf2")[g] + ".bin"), "rb").read()
        k = struct.unpack(">H", d[:2])[0] + 1
        st = []
        for i in range(k):
            x, y, sub = struct.unpack(">3H", d[2 + i * 6:8 + i * 6])
            seg = cum[sub & 15]
            end = cum[(sub & 15) + 1] if (sub & 15) + 1 < n else len(path)
            st.append(min(range(seg, end), key=lambda q: abs(path[q][0] - x) + abs(path[q][1] - y)))
        mx, my = min(int(p[0]) for p in path) & ~1, min(int(p[1]) for p in path) & ~1
        T = len(path) & ~1
        base += [mx, my, T, k]
        offs.append(sum(len(p) for p in pts_all)); starts += st + [0] * (12 - k)
        pts_all.append([v for q in range(0, T, 2) for v in (int(path[q][0] - mx) >> 1, int(path[q][1] - my) >> 1)])
        assert max(pts_all[-1]) < 256
    arr = lambda n, d, t: out.append(f"static const {t} {n}[] = {{ " + ",".join(map(str, d)) + " };")
    arr("lcon_grp", base, "int16_t")          # x, y, frames round, platforms
    arr("lcon_off", offs, "uint16_t")
    arr("lcon_start", starts, "uint16_t")
    arr("lcon_path", [v for p in pts_all for v in p], "uint8_t")
    print("conveyor loops", base)
    return out


def main():
    L = Set("lz", ["PLC_LZ", "PLC_LZ2"], "Labyrinth Zone.bin", 1, True)
    cv, wf = C("ArtTile_LZ_Conveyor_Belt"), C("ArtTile_LZ_Splash")
    L.add("garg", L.half("Gargoyle", 0, C("ArtTile_LZ_Gargoyle"), 2), (6, 7))
    L.add("fire", L.half("Gargoyle", 2, C("ArtTile_LZ_Gargoyle"), 0), (1, 2))
    L.add("whl0", L.half("LZ Conveyor", 0, cv, 0), (3,))
    L.add("whl1", L.half("LZ Conveyor", 1, cv, 0), (3,))
    L.add("plat", L.half("LZ Conveyor", 4, cv, 2), (6, 7))
    L.add("pole", L.half("Pole that Breaks", 0, C("ArtTile_LZ_Pole"), 2), (6, 7))
    L.add("polb", L.half("Pole that Breaks", 1, C("ArtTile_LZ_Pole"), 2), (6, 7))
    fd = C("ArtTile_LZ_Flapping_Door")
    for i in range(3): L.add(f"flap{i}", L.half("Flapping Door", i, fd, 2), (6, 7))
    n1 = len(L.tiles)
    for i in (0, 1, 3, 4, 8): L.add(f"wf{i}", L.half("Waterfalls", i, wf, 2), (3,))
    L.add("wf9", L.half("Waterfalls", 9, wf, 2), (3,))            # splash; its second frame is the mirror image
    print("lz", n1, len(L.tiles))
    J = Set("sbz1", ["PLC_SBZ", "PLC_SBZ2"], "SBZ Act 1.bin", 5)
    jn = C("ArtTile_SBZ_Junction")
    J.add("ring", J.half("Rotating Junction", 16, jn, 2), (6, 7, 5))
    for i in range(5): J.add(f"gap{i}", J.half("Rotating Junction", i, jn, 2), (6, 7, 5))
    print("sbz1", len(J.tiles))
    S = Set("sbz2", ["PLC_SBZ", "PLC_SBZ2", "PLC_EggmanSBZ2"], "SBZ Act 2.bin", 6)
    S.add("disc", S.half("Running Disc", 0, C("ArtTile_SBZ_Disc"), 2), (5,))
    for i in range(5): S.add(f"egg{i}", S.half("Eggman - Scrap Brain 2", i, C("ArtTile_Eggman"), 0), (1, 2), 60000)
    for i in range(2): S.add(f"but{i}", S.half("Button", i, C("ArtTile_Eggman_Button"), 0, (-16, -16, 16, 8)), (5, 1))
    S.add("blk", S.half("SBZ Eggman's Crumbling Floor", 0, C("ArtTile_Eggman_Trap_Floor"), 2), (6, 7, 5))
    print("sbz2", len(S.tiles))
    head = "/* Auto-generated by tools/zone_extra.py - do not edit. */"
    lz, sbz, conv = [head], [head], [head] + conveyors()
    for s, base in ((L, 68), (J, 68), (S, 68)):
        out = lz if s is L else sbz
        assert len(s.tiles) <= (48 if s is L else 60), (s.name, len(s.tiles))
        # LZ: badnik slots 4 and 5 (24..39) are free, then the boss slots 68..99
        at = lambda t: base + t if s is not L else 24 + t if t < 16 else 68 + t - 16
        out.append(f"#define ZX_{s.name.upper()}_TILES {len(s.tiles)}")
        out.append(f"static const uint8_t zx_{s.name}_tiles[] = {{ " + ",".join(map(str, b"".join(s.tiles))) + " };")
        for g, cells in s.groups.items():
            out = conv if g in ("whl0", "whl1", "plat") else lz if s is L else sbz
            out.append(f"#define ZX_{g.upper()}_N {len(cells)}")
            out.append(f"static const PropCell zx_{g}[] = {{ " + ", ".join(f"{{ {x}, {y}, {at(t)}, {8 | a} }}" for x, y, t, a in cells) + " };")
    from gfx_converter import rgb8_to_rgb555
    lz.append("static const uint16_t zx_green[4] = { 0, " + ", ".join(str(rgb8_to_rgb555(*c)) for c in GREEN) + " };")
    open(os.path.join(GEN, "zone_extra_lz.h"), "w").write("\n".join(lz) + "\n")
    open(os.path.join(GEN, "zone_extra_conv.h"), "w").write("\n".join(conv) + "\n")
    open(os.path.join(GEN, "zone_extra_sbz.h"), "w").write("\n".join(sbz) + "\n")
    if len(sys.argv) > 1:
        from PIL import Image
        W = Image.new("RGB", (1200, 700), (60, 90, 170)); x = y = 0
        for s in (L, J, S):
            for g, cells in s.groups.items():
                im = np.tile(np.array((60, 90, 170), float), (64, 64, 1))
                for dx, dy, t, a in reversed(cells):
                    b = s.tiles[t]
                    q = np.array([[(b[r * 2] >> (7 - c) & 1) | (b[r * 2 + 1] >> (7 - c) & 1) << 1 for c in range(8)] for r in range(8)])
                    if a & 0x20: q = q[:, ::-1]
                    if a & 0x40: q = q[::-1]
                    box = im[32 + dy:40 + dy, 32 + dx:40 + dx]
                    box[q > 0] = s.P[a & 7][q[q > 0] - 1]
                W.paste(Image.fromarray(im.astype(np.uint8)).resize((128, 128), 0), (x, y)); x += 130
                if x > 1060: x = 0; y += 130
            x = 0; y += 130
        W.save(sys.argv[1])


if __name__ == "__main__":
    main()
