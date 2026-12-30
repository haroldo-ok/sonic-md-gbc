#!/usr/bin/env python3
"""
SEGA screen (`GM_Sega`, `PalCycle_Sega`) from the original art, maps, palettes and voice sample.

Picture: the Mega Drive draws the logo as a white cut-out plane over a plane of vertical colour stripes and animates
CRAM only: a light band of 6 colours runs through the 45 stripe colours, one colour a frame, then 4 palette steps
(5 frames each) fade the solid blue logo in. Here every CRAM state of the sweep is rendered, halved and cut into the
4 colours the band uses; a frame only stores the tile columns the band touches. The still logo has 4 shades (white,
two edge blues, logo blue) and is faded in with 4 palettes.

Voice: `sega.wav` as 4-bit samples at 16384 Hz, two to a byte, for the wave channel (`hw_sega_pcm_tim_isr`).

Output: generated/sega_screen.h (src/sega_screen.c, bank 76), generated/sega_voice.c (bank 77).
Usage: tools/sega_screen.py [preview.png]
"""
import os, struct, sys, wave
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zart  # noqa: E402
from compression import decompress_enigma  # noqa: E402
from gfx_converter import encode_2bpp_tile  # noqa: E402

GEN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "generated")
LX, LY, COLS, ROWS = 32, 41, 12, 4            # halved logo box: 96 x 32 px from (LX, LY) of the 160 x 112 picture


def words(path):
    return [w[0] for w in struct.iter_unpack(">H", open(os.path.join(zart.S1, "palette", path), "rb").read())]


def logo_index():
    """CRAM index of every pixel of the 320 x 224 screen (0-63)."""
    tiles = zart.nem_tiles("Sega Logo (REV01).nem")
    eni = next(os.path.join(r, f) for r, _, fs in os.walk(zart.S1) for f in fs if f == "Sega Logo (REV01).eni")
    raw = decompress_enigma(open(eni, "rb").read(), 0)
    w = struct.unpack(">%dH" % (len(raw) // 2), raw)

    def plane(ws, cols, rows, ox, oy):
        im = np.zeros((224, 320), int)
        for r in range(rows):
            for c in range(cols):
                v = ws[r * cols + c]
                t = tiles[v & 0x7FF]
                if v & 0x800: t = t[:, ::-1]
                if v & 0x1000: t = t[::-1]
                im[(oy + r) * 8:(oy + r) * 8 + 8, (ox + c) * 8:(ox + c) * 8 + 8] = np.where(t > 0, t + 16 * ((v >> 13) & 3), 0)
        return im
    bg = plane(w, 24, 8, 8, 10)               # copyTilemap ... vram_bg+$510,24,8
    fg = plane(w[24 * 8:], 40, 28, 0, 0)
    return np.where(fg > 0, fg, bg)


def sweep_palettes():
    """Every CRAM state of the first half of `PalCycle_Sega`."""
    s1 = words("Sega1.bin")
    pal, num, out = [0xEEE] * 64, -10, []
    while True:
        d0, src = num, list(s1)
        while d0 < 0:
            src, d0 = src[1:], d0 + 2
        for c in src:
            if not d0 & 0x1E: d0 += 2
            if d0 < 0x60: pal[16 + d0 // 2] = c
            d0 += 2
        num += 2
        if not num & 0x1E: num += 2
        out.append(list(pal))
        if num >= 0x64: return out


def fade_palettes():
    s2, out = words("Sega2.bin"), []
    for k in range(4):
        pal = [0xEEE] * 64
        pal[2:7] = s2[k * 6:k * 6 + 5]
        pal[16:] = [s2[k * 6 + 5]] * 48
        out.append(pal)
    return out


def rgb(w):
    return [((w >> s) & 14) * 255 / 14 for s in (0, 4, 8)]


def half(idx, pal):
    im = np.array([rgb(w) for w in pal])[idx]
    return (im[0::2, 0::2] + im[1::2, 0::2] + im[0::2, 1::2] + im[1::2, 1::2]) / 4


def quant(img, pal):
    p = np.array(pal, float)
    return ((img[:, :, None] - p[None, None]) ** 2).sum(3).argmin(2).astype(np.uint8)


def cut(q):
    """Tiles of the logo box, column by column."""
    b = q[LY:LY + ROWS * 8, LX:LX + COLS * 8]
    return [encode_2bpp_tile(b[r * 8:r * 8 + 8, c * 8:c * 8 + 8]) for c in range(COLS) for r in range(ROWS)]


def rgb555(c):
    r, g, b = (int(round(v * 31 / 255)) for v in c)
    return r | g << 5 | b << 10


def voice():
    w = wave.open(os.path.join(zart.S1, "sound", "dac", "pcm", "sega.wav"))
    x = np.frombuffer(w.readframes(w.getnframes()), np.uint8).astype(float) - 128
    n = int(len(x) * 16384 / w.getframerate())
    y = np.interp(np.arange(n) * w.getframerate() / 16384, np.arange(len(x)), x)
    y -= np.convolve(y, np.ones(801) / 801, "same")
    y *= 7.9 / np.percentile(np.abs(y), 99.95)
    out, err = [], 0.0
    for v in y:
        t = v + 7.5 + 0.5 * err               # mild noise shaping
        q = int(min(15, max(0, round(t))))
        err = max(-1.0, min(1.0, t - q))
        out.append(q)
    out += [8] * (-len(out) % 64 + 64)
    return bytes(out[i] << 4 | out[i + 1] for i in range(0, len(out), 2))


def main():
    idx = logo_index()
    band = [rgb(w) for w in (0xEEE, 0xEEA, 0xEE4, 0xEC0)]
    fades = fade_palettes()
    final = half(idx, fades[3])
    blue = np.array(rgb(fades[3][16]))
    shade = [np.array(rgb(0xEEE)), np.array([182., 219, 255]), np.array([72., 118, 255]), blue]
    logo = quant(final, shade)
    fp = []                                   # colour of each shade at each fade step: mean over its pixels
    for p in fades[:3]:
        im = half(idx, p)
        fp.append([rgb(0xEEE)] + [im[logo == k].mean(0) for k in (1, 2, 3)])
    fp.append(shade)

    frames, prev, shots = [], cut(np.zeros((112, 160), np.uint8)), []
    for p in sweep_palettes():
        q = quant(half(idx, p), band)
        shots.append(np.array(band, np.uint8)[q])
        t = cut(q)
        ch = [i // ROWS for i in range(COLS * ROWS) if t[i] != prev[i]]
        first, end = (min(ch), max(ch) + 1) if ch else (0, 0)
        frames.append((first, end - first, b"".join(t[first * ROWS:end * ROWS])))
        prev = t
    assert all(t == bytes(16) for t in prev)
    out = ["/* Auto-generated by tools/sega_screen.py - do not edit. */",
           f"#define SEGA_FRAMES {len(frames)}", f"#define SEGA_COLS {COLS}", f"#define SEGA_ROWS {ROWS}"]

    def arr(name, data, typ="uint8_t", dim=""):
        out.append(f"static const {typ} {name}[]{dim} = {{ " + ",".join(str(v) for v in data) + " };")
    arr("sega_first", [f[0] for f in frames])
    arr("sega_n", [f[1] for f in frames])
    offs = np.cumsum([0] + [len(f[2]) for f in frames])[:-1]
    arr("sega_offs", offs, "uint16_t")
    arr("sega_sweep", b"".join(f[2] for f in frames))
    arr("sega_logo", b"".join(cut(logo)))
    arr("sega_band_pal", [rgb555(c) for c in band], "uint16_t")
    arr("sega_fade_pal", [rgb555(c) for p in fp for c in p], "uint16_t")
    open(os.path.join(GEN, "sega_screen.h"), "w").write("\n".join(out) + "\n")
    v = voice()
    open(os.path.join(GEN, "sega_voice.c"), "w").write(
        "/* Auto-generated by tools/sega_screen.py - do not edit. */\n#pragma bank 77\n#include <stdint.h>\n"
        f"const uint8_t sega_voice[{len(v)}] = {{ " + ",".join(map(str, v)) + " };\n")
    open(os.path.join(GEN, "sega_voice.h"), "w").write(
        f"#define SEGA_VOICE_BANK 77\n#define SEGA_VOICE_LEN {len(v)}U\nextern const uint8_t sega_voice[];\n")
    print("sweep frames", len(frames), "bytes", sum(len(f[2]) for f in frames), "voice", len(v))
    if len(sys.argv) > 1:
        from PIL import Image
        fin = [np.array(p, np.float64).round().clip(0, 255).astype(np.uint8)[logo] for p in fp]
        pick = [shots[i] for i in (4, 14, 24, 34, 44)] + fin
        sh = Image.new("RGB", (3 * 320, 3 * 224))
        for i, im in enumerate(pick):
            sh.paste(Image.fromarray(im).resize((320, 224), 0), (i % 3 * 320, i // 3 * 224))
        sh.save(sys.argv[1])


if __name__ == "__main__":
    main()
