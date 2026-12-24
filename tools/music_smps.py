#!/usr/bin/env python3
"""
The Sonic 1 songs ($81..$93) through the SMPS driver model of tools/sfx_smps.py: assembles `sound/music/*.asm`, runs all
tracks frame by frame (tempo, note fill, modulation, detune, PSG envelopes, volume changes), finds the loop, and
renders each FM / PSG track (tools/md_fm.c), so that tools/music_gbc.py knows what every note really sounds like.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile

import numpy as np

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
import sfx_smps as S  # noqa: E402
from md_synth import voice_params  # noqa: E402

SR = S.FM_SAMPLE_RATE
DRUMS = {"dKick": 0x81, "dSnare": 0x82, "dTimpani": 0x83, "dHiTimpani": 0x88, "dMidTimpani": 0x89,
         "dLowTimpani": 0x8A, "dVLowTimpani": 0x8B}


def _num(t):
    t = t.strip()
    if t in DRUMS:
        return DRUMS[t]
    if re.fullmatch(r"smpsPitch(\d\d)(lo|hi)", t):
        n = int(t[9:11]) * 12
        return n if t.endswith("hi") else -n
    return S.num(t)


class Song(S.SfxSource):
    def _assemble(self, text):
        out, hdr = [], []
        self.div, self.tempo_mod = 1, 0
        fmn = iter((0, 1, 2, 4, 5, 6))
        psn = iter((0x80, 0xA0, 0xC0))
        for raw in text.splitlines():
            s = raw.split(";", 1)[0].strip()
            p = s.split(None, 1)
            a = [x.strip() for x in p[1].split(",")] if len(p) > 1 else []
            op = p[0] if p else ""
            sg = lambda v: (v & 0xFF) - 256 if (v & 0xFF) >= 128 else v & 0xFF
            if op == "smpsHeaderTempo":
                self.div, self.tempo_mod = _num(a[0]), _num(a[1])
            elif op == "smpsHeaderDAC":
                hdr.append((0x16, a[0], 0, 0, 0))
            elif op == "smpsHeaderFM":
                hdr.append((next(fmn), a[0], sg(_num(a[1])), _num(a[2]), 0))
            elif op == "smpsHeaderPSG":
                hdr.append((next(psn), a[0], sg(_num(a[1])), _num(a[2]), _num(a[4])))
            elif op == "smpsHeaderChan":
                pass
            elif op == "smpsNop":
                pass                                     # $E2: communication byte only
            elif op == "smpsSetTempoMod":
                out.append(f"dc.b $EA, {a[0]}")
            elif op == "smpsSetTempoDiv":
                out.append(f"dc.b $EB, {a[0]}")
            elif op == "smpsFade":
                out.append("smpsStop")
            elif op == "smpsWeirdD1LRR":
                pass
            else:
                for d, v in DRUMS.items():
                    s = re.sub(rf"\b{d}\b", f"${v:02X}", s)
                out.append(s)
        super()._assemble("\n".join(out))
        self.tracks = hdr


class MTrack(S.Track):
    """Track of a song: adds the DAC track, $EA / $EB, and loop bookkeeping."""

    def __init__(self, song, chan, label, tr, vol, env, div):
        super().__init__(song, chan, label, tr, vol, div)
        self.dac = chan == 0x16
        self.psg_voice = env
        self.jumped = 0

    def _coord(self, b):
        if b == 0xEA:
            self.song_ctx["tempo"] = self.song_ctx["tempo_cnt"] = self._read()
        elif b == 0xEB:
            v = self._read()
            for t in self.song_ctx["tracks"]:
                t.tempo = v
        elif b == 0xE5:
            self.tempo = self._read()
        elif b == 0xF6:
            tgt = (self.src.code[self.ptr] << 8) | self.src.code[self.ptr + 1]
            if tgt < self.ptr:
                self.jumped += 1
            self.ptr = tgt
        else:
            super()._coord(b)

    def step(self, ctx):
        if not self.dac:
            return super().step(ctx)
        self.keyon_event = False
        if not self.active:
            return
        self.timeout = (self.timeout - 1) & 0xFF
        if self.timeout:
            return
        while True:
            b = self._read()
            if b < 0xE0:
                break
            self._coord(b)
            if not self.active:
                return
        if b & 0x80:
            self.freq = b
            if self.src.code[self.ptr] < 0x80:
                self._set_duration(self._read())
        else:
            self._set_duration(b)
        self.timeout = self.saved
        self.keyon_event = self.freq > 0x80


def load(asm_dir):
    drv = open(os.path.join(asm_dir, "s1.sounddriver.asm"), encoding="utf-8", errors="replace").read()
    env, psg, fm, _ = S.parse_driver_tables(drv)
    d = os.path.join(asm_dir, "sound", "music")
    songs = {int(f[3:5], 16): Song(os.path.join(d, f)) for f in sorted(os.listdir(d)) if f.startswith("Mus")}
    return songs, dict(envelopes=env, psg=psg, fm=fm)


def _state(tr, ctx):
    """everything that decides the notes to come (the phase of the tempo counter apart): used to find the loop"""
    return tuple(
        (t.active, t.ptr, t.timeout, t.saved, t.transpose, t.volume if t.active else 0, t.tempo, t.note_fill_master,
         tuple(t.loops), tuple(t.stack)) if t.active else None for t in tr)


def simulate(song, tab, max_frames=60 * 180):
    """-> (frames, loop start frame or None). frames[f][k]: per-track dict as in sfx_smps.simulate"""
    ctx = {"fm": tab["fm"], "psg": tab["psg"], "tempo": song.tempo_mod, "tempo_cnt": song.tempo_mod}
    tr = []
    for chan, label, t, vol, env in song.tracks:
        m = MTrack(song, chan, label, t, vol, env, song.div)
        m.src_env = tab["envelopes"]
        m.song_ctx = ctx
        tr.append(m)
    ctx["tracks"] = tr
    frames, seen, loop = [], {}, None
    for f in range(max_frames):
        j0 = sum(t.jumped for t in tr)
        ctx["tempo_cnt"] = (ctx["tempo_cnt"] - 1) & 0xFF
        if ctx["tempo_cnt"] == 0:
            ctx["tempo_cnt"] = ctx["tempo"]
            for t in tr:
                t.timeout = (t.timeout + 1) & 0xFF
        for t in tr:
            t.step(ctx)
        frames.append([dict(chan=t.chan, fm=t.fm and not t.dac, dac=t.dac, active=t.active,
                            keyed=(t.keyed and t.active and not t.rest), keyon=t.keyon_event, freq=t.out_freq,
                            voice=t.voice_idx if t.voice is not None else -1, volume=t.volume, psg_att=t.psg_att,
                            noise=t.noise is not None, drum=t.freq if t.dac else 0) for t in tr])
        if not any(t.active for t in tr):
            break
        if sum(t.jumped for t in tr) != j0:
            k = _state(tr, ctx)
            if k in seen:
                loop = seen[k] + 1
                break
            seen[k] = f
    return frames, loop


_BIN = None


def fm_binary():
    global _BIN
    if _BIN is None:
        _BIN = os.path.join(tempfile.gettempdir(), "md_fm")
        subprocess.check_call(["gcc", "-O3", "-march=native", "-ffast-math", "-o", _BIN,
                               os.path.join(TOOLS, "md_fm.c"), "-lm"])
    return _BIN


def pack_voice(v):
    p = voice_params(v)
    o = [p["alg"], p["fb"]] + [1 if p["mul"][s] == 0 else p["mul"][s] * 2 for s in (1, 2, 3, 4)]
    for k in ("tl", "ar", "d1r", "d2r", "dl", "rr", "rs"):
        o += [p[k][s] for s in (1, 2, 3, 4)]
    return o


def render_fm(voices, rows):
    """rows: [keyon, keyed, word, voice, volume] per frame"""
    inp = np.array([len(rows), len(voices)], "<i4").tobytes() + np.array([pack_voice(v) for v in voices], "<i4").tobytes()
    inp += np.array(rows, "<i4").tobytes()
    return np.frombuffer(subprocess.run([fm_binary()], input=inp, stdout=subprocess.PIPE, check=True).stdout, "<f4")


def frame_edges(n):
    return np.floor(np.arange(n + 1) * SR / 60 + 1e-9).astype(int)


def render(song, frames):
    """-> list of per-track signals (float, DAC track = None)"""
    n = len(frames)
    ed = frame_edges(n)
    out = []
    for k, t0 in enumerate(frames[0]):
        if t0["dac"]:
            out.append(None)
        elif t0["fm"]:
            rows = [[int(r[k]["keyon"]), int(r[k]["keyed"]), r[k]["freq"] or 0, r[k]["voice"], r[k]["volume"]] for r in frames]
            s = render_fm(song.voices, rows)
            out.append(np.resize(s, ed[-1]) if len(s) >= ed[-1] else np.pad(s, (0, ed[-1] - len(s))))
        else:
            s = np.zeros(ed[-1], np.float32)
            ph = 0.0
            rng = np.random.default_rng(1)
            for f, r in enumerate(frames):
                q = r[k]
                m = ed[f + 1] - ed[f]
                if not q["keyed"] or q["psg_att"] >= 15 or q["freq"] is None:
                    continue
                a = 10 ** (-q["psg_att"] / 10)
                if q["noise"]:
                    s[ed[f]:ed[f + 1]] = a * np.sign(rng.random(m) - .5)
                else:
                    fr = S.psg_hz(max(1, q["freq"]))
                    t = ph + fr / SR * np.arange(m)
                    ph = (ph + fr / SR * m) % 1
                    s[ed[f]:ed[f + 1]] = np.where(t % 1 < .5, a, -a)
            out.append(s * 0.5)
    return out


if __name__ == "__main__":
    A = os.path.join(os.path.dirname(TOOLS), "vendor", "s1disasm")
    songs, tab = load(A)
    for sid, so in songs.items():
        fr, loop = simulate(so, tab)
        sig = render(so, fr)
        ed = frame_edges(len(fr))
        print(f"{sid:02X} {so.name} frames {len(fr)} loop {loop}")
        for k in range(len(fr[0])):
            if sig[k] is None:
                continue
            on = [r[k] for r in fr if r[k]["keyed"]]
            if not on:
                continue
            rms = np.sqrt(np.add.reduceat(sig[k].astype(float) ** 2, ed[:-1]) / np.diff(ed))
            kf = np.array([r[k]["keyed"] for r in fr])
            hz = [S.fm_hz(q["freq"]) if q["fm"] else S.psg_hz(max(1, q["freq"])) for q in on]
            print("   %s%d on %3d%% rms %.3f med %4.0f Hz range %4.0f-%4.0f notes %4d voices %s%s" % (
                "FM" if fr[0][k]["fm"] else "PSG", k, 100 * len(on) / len(fr), rms[kf].mean(), np.median(hz), min(hz), max(hz),
                sum(r[k]["keyon"] for r in fr), sorted({q["voice"] for q in on}), " NOISE" if any(q["noise"] for q in on) else ""))
