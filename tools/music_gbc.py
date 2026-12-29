#!/usr/bin/env python3
"""
Arrange the Sonic 1 songs for the Game Boy's four channels, from the driver / FM model of tools/music_smps.py.

  CH1  the melody. ORDER lists each song's tracks by importance; a track keeps the channel over short rests.
  CH2  the next most important part; parts that strike together (chords) are played as a fast arpeggio.
  CH3  the FM bass, with a 32-step wave made from the harmonics of that song's own bass voice, its level following
       the voice's envelope (100 / 50 / 25 %). Kick, snare and timpani add a 2-4 frame pitch drop on this channel.
  CH4  drums: every DAC drum is a short NR43 sequence; the PSG hi-hats play between them, quietly.

For every note: the pitch (detune and vibrato included) comes from the driver's frequency word, the octave from the
rendered spectrum (an FM voice can sound an octave above its note), the duty cycle from the voice's brightness as heard
through the Mega Drive's output filter, and the volume envelope is fitted to the rendered loudness: attack, sustain and
release are separate hardware envelopes. The old converter used one duty, one decay and one bass wave for all songs.

Stream (player: `music_step` in src/main.c):
  $01..$7F   wait n frames            $00 lo hi  jump to byte offset            $FF  end (jingles)
  $80 lo hi n   play n commands from byte offset (songs repeat themselves a lot); not nested
  $80|mask   channel data for bit 0..3 = CH1..CH4, then the wait:
    CH1/2  c: bit 7 trigger, bit 6 mute (alone), bits 5-4 duty, bits 2-0 period high; period low; NRx2 if trigger
    CH3    c: bit 7 trigger, bit 6 level only (alone), bits 5-4 level (NR32 >> 1), bit 3 wave follows, bits 2-0 period
           high; period low; 16 wave bytes if bit 3
    CH4    NR42 (0 = change the clock only), NR43
Output: generated/music_bNNN.c, and the song table in generated/bank_008_tables.c.
Usage: tools/music_gbc.py [--check]   (--check: compare every note with the original's harmony, write nothing)
"""
from __future__ import annotations

import glob
import math
import os
import re
import sys

import numpy as np

TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS)
import music_smps as M  # noqa: E402
import sfx_smps as S  # noqa: E402

ROOT = os.path.dirname(TOOLS)
GEN = os.path.join(ROOT, "generated")
SR = M.SR
JINGLES = (0x88, 0x8E, 0x8F, 0x93)
BANKS = {b: 13000 for b in (54, 56, 58, 60, 62, 65, 67, 69, 70)}     # bytes the songs may use in each bank
BANKS[10] = 16300                                           # nothing else lives here
MAX_HZ, MIN_HZ = 1580.0, 65.0

# Tracks by importance for CH1 / CH2 (index = position in the song header, 0 = DAC), then the bass track.
ORDER = {
    0x81: ([1, 3, 6, 7, 4, 5], 2), 0x82: ([1, 5, 3, 4, 6, 7], 2), 0x83: ([1, 3, 6, 4, 5, 7], 2),
    0x84: ([1, 5, 3, 4, 6, 7], 2), 0x85: ([1, 4, 5, 6, 3], 2), 0x86: ([1, 3, 6, 5, 4, 7], 2),
    0x87: ([1, 5, 3, 4], 2), 0x88: ([1, 2, 4, 6], 3), 0x89: ([6, 3, 4, 5, 7], 2), 0x8A: ([1, 3, 4, 5], 2),
    0x8B: ([4, 3, 5, 1, 6], 2), 0x8C: ([1, 3, 5, 7, 4, 6], 2), 0x8D: ([1, 3, 4, 5], 2), 0x8E: ([1, 5, 3, 4, 6, 7], 2),
    0x8F: ([1, 3, 2, 5], 4), 0x90: ([1, 3, 4], 2), 0x91: ([1, 3, 4, 5, 6, 7], 2), 0x92: ([1, 4, 5], 2),
    0x93: ([1, 2, 4, 5, 6, 7], 3)}
LEAD_VOL, HARM_VOL = 7.8, 4.6                              # loudest notes; sound effects play at up to 15
TRIM = {0x81: 0.84, 0x86: 0.70}                             # songs whose lead would still cover the effects
GAP = 22                                                    # rest (frames) over which the melody keeps CH1
ARP = 2                                                     # frames per arpeggio step and between vibrato steps
SLOW = (0x91,)                                              # credits (2 minutes, no repeats): 4, to fit one bank

DUTY = ((0, .125), (1, .25), (2, .5))


def pulse_reg(hz):
    while hz > MAX_HZ:
        hz /= 2
    while hz < MIN_HZ:
        hz *= 2
    return max(1, min(2047, round(2048 - 131072.0 / hz)))


def wave_reg(hz):
    while hz > 330:
        hz /= 2
    while hz < 55:
        hz *= 2
    return max(1, min(2047, round(2048 - 65536.0 / hz)))


class Timbre:
    """Per voice: octave multiple, brightness, harmonics; from a steady render of the voice"""

    def __init__(self, song):
        self.song, self.c = song, {}

    def get(self, voice, word):
        blk = (word >> 11) & 7
        k = (voice, blk)
        if k not in self.c:
            w = (blk << 11) | 0x360
            s = M.render_fm(self.song.voices, [[int(f == 0), 1, w, voice, 0] for f in range(24)]).astype(float)
            s = s[len(s) // 6:]
            f0 = S.fm_hz(w)
            n = len(s)
            t = np.arange(n) / SR
            win = np.hanning(n)
            half = np.array([abs((s * win * np.exp(-2j * np.pi * f0 * h / 2 * t)).sum()) for h in range(1, 49)])
            fr = f0 * np.arange(1, 49) / 2
            half = half / np.sqrt(1 + (fr / 3400) ** 2) * (fr < 9000)
            e = half ** 2
            mult = 0.5
            for m in (1, 2, 4):                              # largest multiple that holds (nearly) all partials
                if e[2 * m - 1::2 * m].sum() >= 0.9 * e.sum():
                    mult = m
            v = M.pack_voice(self.song.voices[voice])
            car = [v[2 + i] for i in range(4) if (8, 8, 8, 8, 10, 14, 14, 15)[v[0]] >> i & 1]
            if mult == 0.5 and min(car) > 1:                 # only a modulator is at half pitch: colour, not pitch
                mult = 1
            h = half[int(2 * mult) - 1::int(2 * mult)]
            cr = float((h * np.arange(1, len(h) + 1)).sum() / max(1e-9, h.sum()))
            self.c[k] = (mult, cr, h)
        return self.c[k]


def duty_for(ratio, f0):
    n = np.arange(1, max(2, int(9000 / f0)) + 1)

    def cr(d):
        a = np.abs(np.sin(np.pi * n * d)) / n / np.sqrt(1 + (n * f0 / 3400) ** 2)
        return (a * n).sum() / a.sum()
    return min(DUTY, key=lambda d: abs(math.log(cr(d[1]) / ratio)))[0]


def bass_wave(h):
    """32 4-bit samples from harmonic amplitudes; phases chosen for the lowest crest factor (= the loudest wave)"""
    h = np.array(h[:10]) / max(h[:3])
    h = np.pad(h, (0, 10 - len(h)))
    h[0] = max(h[0], 0.8)
    h[1] = max(h[1], 0.35)                                  # small speakers do not reproduce the fundamental
    h[2] = max(h[2], 0.2)
    h[3:] *= 0.65 ** np.arange(1, 8)
    rng = np.random.default_rng(3)
    x = np.arange(32) / 32
    best = None
    for _ in range(4000):
        p = rng.random(10) * 2 * np.pi
        y = sum(h[i] * np.sin(2 * np.pi * (i + 1) * x + p[i]) for i in range(10))
        c = (y.max() - y.min()) / y.std()
        if best is None or c < best[0]:
            best = (c, y)
    y = best[1]
    q = np.clip(np.round((y - y.min()) / (y.max() - y.min()) * 15), 0, 15).astype(int)
    return [int(q[i] << 4 | q[i + 1]) for i in range(0, 32, 2)]


class Note:
    __slots__ = ("on", "off", "end", "hz", "lev", "trk", "duty", "voice")

    def main(self):
        """The pitch the note settles on. Its first frames can be a grace note: the chords of GHZ slide down a
        semitone after one tick, and an arpeggio built on that first pitch is out of key."""
        return sorted(self.hz)[len(self.hz) // 2]

    def pitch(self, f):
        """Pitch for an arpeggio step at frame f: no vibrato and no grace note, but later slides are followed"""
        m, i = self.main(), f - self.on
        if i < 5 or i >= len(self.hz) or abs(12 * math.log2(self.hz[i] / m)) < 0.6:
            return m
        return self.hz[i]


def notes_of(k, frames, sig, tim):
    """Notes of track k: on, off (key off), hz per frame, loudness per frame (until the next note)"""
    n = len(frames)
    ed = M.frame_edges(n)
    rms = np.sqrt(np.add.reduceat(sig.astype(float) ** 2, ed[:-1]) / np.diff(ed))
    out, cur = [], None
    for f in range(n + 1):
        q = frames[f][k] if f < n else None
        on = q is not None and q["keyed"] and q["freq"] is not None and not q["noise"]
        if cur is not None and (not on or q["keyon"]):
            cur.off = f
            out.append(cur)
            cur = None
        if on:
            if cur is None:
                cur = Note()
                cur.on, cur.trk, cur.hz, cur.voice = f, k, [], q["voice"]
            if q["fm"]:
                m, ratio, _ = tim.get(q["voice"], q["freq"])
                cur.hz.append(S.fm_hz(q["freq"]) * m)
                cur.duty = duty_for(ratio, cur.hz[0])
            else:
                cur.hz.append(S.psg_hz(max(1, q["freq"])))
                cur.duty = 2
    for i, a in enumerate(out):
        a.end = min(n, out[i + 1].on if i + 1 < len(out) else n)
        a.lev = rms[a.on:a.end]
    return [a for a in out if len(a.lev) and a.lev.max() > 0.004 and a.hz[0] > 20]


def env_curve(v0, pace, n):
    t = np.arange(n)
    return np.maximum(0, v0 - (t * 64 / 60 / pace).astype(int)) if pace else np.full(n, v0)


def fit(target):
    """(NRx2, error) closest to a loudness curve in 0..15 units"""
    n = len(target)
    best = None
    top = int(round(max(target[:3])))
    for v0 in range(max(1, top - 1), min(15, top + 1) + 1):
        for pace in range(8):
            c = env_curve(v0, pace, n)
            if c[-1] == 0 and target[-1] > 1.5 and n > 6:
                continue
            e = float(((c - target) ** 2).mean()) + 0.3 * abs(v0 - top)
            if best is None or e < best[1]:
                best = ((v0 << 4) | pace, e)
    return best if best else (((max(1, top)) << 4) | 7, 9.0)


def envelopes(note, peak, vol, limit):
    """-> [(frame, NRx2)]: attack / sustain / release triggers, up to frame `limit`"""
    n = min(note.end, limit) - note.on
    if n <= 0:
        return []
    lev = np.array(note.lev[:n], float)
    lev[0] = max(lev[:3])                                   # FM attacks take a frame or two
    tgt = vol * np.minimum(1.25, lev / peak) ** 0.65        # some compression: 16 steps, small speaker
    held = min(n, note.off - note.on)
    segs = []
    body = tgt[:held]
    e, err = fit(body)
    cut = None
    if held >= 14 and err > 1.2:                            # pluck + sustain: one more trigger where the decay ends
        for c in range(4, min(held - 6, 40), 2):
            e1, r1 = fit(body[:c])
            e2, r2 = fit(body[c:])
            r = (r1 * c + r2 * (held - c)) / held + 0.6
            if r < err:
                err, cut = r, (c, e1, e2)
    if cut:
        segs += [(note.on, cut[1]), (note.on + cut[0], cut[2])]
    else:
        segs.append((note.on, e))
    if n - held >= 3:
        r = tgt[held:]
        if r[0] >= 2:
            tail = int((r >= 1).sum())
            v = min(int(round(r[0])), 9)
            segs.append((note.off, (v << 4) | max(1, min(3, int(tail * 64 / 60 / max(1, v))))))
        else:
            segs.append((note.off, 0))
    elif n > held:
        segs.append((note.off, 0))
    segs.append((note.on + n, None))                        # the channel is free again
    return segs


# drum -> CH4 [(frame, NR42, NR43)], CH3 pitch drop [(Hz, level)]
FULL, HALF, QUAR = 1, 2, 3
DRUM = {
    0x81: ([(0, 0xB1, 0x45), (1, 0, 0x57), (3, 0, 0x66)], [(190, FULL), (115, FULL), (70, FULL)]),
    0x82: ([(0, 0x81, 0x43), (1, 0, 0x34), (4, 0, 0x33)], [(240, HALF), (180, HALF)]),
    0x83: ([(0, 0x71, 0x55), (1, 0, 0x65)], [(150, FULL), (125, FULL), (115, HALF), (110, HALF)]),
    0x88: ([(0, 0x71, 0x54), (1, 0, 0x64)], [(210, FULL), (175, FULL), (165, HALF), (160, HALF)]),
    0x89: ([(0, 0x71, 0x55), (1, 0, 0x65)], [(180, FULL), (150, FULL), (142, HALF), (138, HALF)]),
    0x8A: ([(0, 0x71, 0x55), (1, 0, 0x66)], [(150, FULL), (125, FULL), (115, HALF), (110, HALF)]),
    0x8B: ([(0, 0x71, 0x56), (1, 0, 0x67)], [(130, FULL), (105, FULL), (95, HALF), (90, HALF)])}


def arrange(sid, song, tab):
    frames, loop = M.simulate(song, tab)
    n = len(frames)
    sig = M.render(song, frames)
    tim = Timbre(song)
    order, bass = ORDER[sid]
    step = 4 if sid in SLOW else ARP
    trim = TRIM.get(sid, 1.0)
    fmt = [k for k in order if k < len(frames[0])]
    notes = {k: notes_of(k, frames, sig[k], tim) for k in fmt + [bass]}

    def peak_of(k):
        p = [float(a.lev.max()) for a in notes[k]]
        return float(np.percentile(p, 85)) if p else 1.0
    peak = {k: peak_of(k) for k in notes}
    ref = max(peak[k] for k in fmt[:3] if notes[k])
    # which note each track plays at each frame
    at = {k: [None] * n for k in fmt}
    near = {k: np.zeros(n, bool) for k in fmt}
    for k in fmt:
        for a in notes[k]:
            for f in range(a.on, a.off):
                at[k][f] = a
        last = None
        for a in notes[k]:
            near[k][a.on:a.off] = True
            if last is not None and a.on - last <= GAP:
                near[k][last:a.on] = True
            last = a.off
    lead = [next((k for k in fmt if near[k][f]), None) for f in range(n)]
    # a change of lead waits for the new part's next attack
    for f in range(1, n):
        if lead[f] != lead[f - 1] and lead[f] is not None and at[lead[f]][f] is not None and at[lead[f]][f].on != f:
            lead[f] = lead[f - 1] if lead[f - 1] is not None and near[lead[f - 1]][f] else lead[f]

    ev = [dict() for _ in range(n + 1)]                      # frame -> channel -> data

    # ---- CH1
    def put(ch, f, **kw):
        ev[f].setdefault(ch, {}).update(kw)
    last_reg = None
    f = 0
    sounding = False
    while f < n:
        k = lead[f]
        a = at[k][f] if k is not None else None
        if a is None:
            if sounding and k is None:
                put(1, f, mute=True)
                sounding = False
            f += 1
            continue
        lim = f + 1
        while lim < a.end and lead[lim] == k:
            lim += 1
        a2 = a
        if a.on != f:                                       # entered in the middle of a note
            a2 = Note()
            a2.on, a2.off, a2.end, a2.trk, a2.duty, a2.voice = f, a.off, a.end, a.trk, a.duty, a.voice
            a2.hz, a2.lev = a.hz[f - a.on:], a.lev[f - a.on:]
        rel = min(1.0, (peak[k] / ref) ** 0.4)
        for g, e in envelopes(a2, peak[k], trim * LEAD_VOL * max(0.75, rel), lim):
            if e is None:
                continue
            if e == 0:
                put(1, g, mute=True)
                sounding = False
            else:
                put(1, g, env=e, duty=a2.duty, reg=pulse_reg(a2.hz[min(g - f, len(a2.hz) - 1)]))
                sounding = True
        prev = pulse_reg(a2.hz[0])
        for g in range(f + 1, min(lim, a2.off)):
            r = pulse_reg(a2.hz[g - f])
            if abs(r - prev) >= 1 and (g - f) % step == 0:
                put(1, g, reg=r)
                prev = r
        f = lim
    # ---- CH2
    def pc(hz):
        return round(12 * math.log2(hz / 440)) % 12
    f = 0
    sounding = False
    prevset = None
    while f < n:
        act = []
        L = at[lead[f]][f] if lead[f] is not None else None
        for k in fmt:
            a = at[k][f]
            for g in (f + 1, f + 2):                        # parts of one chord may start a frame or two apart
                if a is None and g < n:
                    a = at[k][g]
            if a is None or k == lead[f]:
                continue
            if L is not None and a.on == L.on and a.off <= L.off + 3 and pc(a.main()) == pc(L.main()):
                continue                                    # doubles the melody (detuned unison / octave)
            same = next((i for i, b in enumerate(act) if pc(b.main()) == pc(a.main()) and abs(b.on - a.on) <= 2), None)
            if same is None:
                act.append(a)
            elif a.off > act[same].off + 3:                 # the same note twice: the longer one carries the chord
                act[same] = a
        if not any(a.on <= f for a in act):
            if sounding:
                put(2, f, mute=True)
                sounding = False
            prevset = None
            f += 1
            continue
        top = act[0]
        # (only notes that last as long as the chord: a short one would go on sounding under the next harmony)
        chord = [a for a in act if abs(a.on - top.on) <= 2 and a.off >= top.off - 3][:3]
        lim = min(top.off, n)
        g = f + 1
        while g < lim and lead[g] == lead[f]:
            nl = at[lead[g]][g] if lead[g] is not None else None
            if nl is not None and nl.on == g and pc(nl.main()) == pc(top.main()) and nl.on == top.on:
                break
            # a more important part strikes: it takes the channel
            if any(at[k][g] is not None and at[k][g].on == g and g > f + 2 and k != lead[g] for k in fmt[:fmt.index(top.trk)]):
                break
            g += 1
        lim = g
        a2 = Note()
        o = max(0, f - top.on)
        a2.on, a2.off, a2.trk, a2.voice = f, top.off, top.trk, top.voice
        a2.end = top.end if lim == top.off else lim
        nxt = [at[k][x].on for k in fmt if k != lead[f] for x in range(lim, min(n, a2.end)) if at[k][x] is not None]
        if nxt:
            a2.end = max(lim, min(a2.end, min(max(q, lim) for q in nxt)))
        a2.hz, a2.lev, a2.duty = top.hz[o:], top.lev[o:], top.duty
        vol = trim * HARM_VOL * (1.15 if L is None else 1.0)
        duty = a2.duty if a2.duty != 2 or L is None else 1
        for q, e in envelopes(a2, peak[top.trk], vol, max(lim, a2.end)):
            if e is None:
                continue
            if e == 0:
                put(2, q, mute=True)
                sounding = False
            else:
                put(2, q, env=e, duty=duty, reg=pulse_reg(a2.hz[min(q - f, len(a2.hz) - 1)]))
                sounding = True
        if len(chord) > 1 and lim - f >= 5:
            for q in range(f, lim):
                regs = sorted({pulse_reg(c.pitch(q)) for c in chord})
                if (q - f) % step == 0:
                    put(2, q, reg=regs[((q - f) // step) % len(regs)])
        else:
            prev = pulse_reg(a2.hz[0])
            for q in range(f + 1, min(lim, f + len(a2.hz))):
                r = pulse_reg(a2.hz[q - f])
                if r != prev and (q - f) % step == 0:
                    put(2, q, reg=r)
                    prev = r
        f = lim if a2.end <= lim else lim
    # ---- CH3: per-frame state (reg, level, wave, attack)
    waves = {}
    st = [None] * (n + 1)
    pk = peak[bass]
    for a in notes[bass]:
        w = a.voice
        if w not in waves:
            word = next(r[bass]["freq"] for r in frames if r[bass]["voice"] == w and r[bass]["freq"])
            waves[w] = bass_wave(tim.get(w, word)[2]) if w >= 0 else [0xFF] * 8 + [0] * 8
        for f in range(a.on, a.end):
            r = a.lev[f - a.on] / pk
            if f - a.on < 2:
                r = max(r, max(a.lev[:3]) / pk)
            if f >= a.off and r < 0.3:
                break
            lv = FULL if f - a.on < 5 and r > 0.4 else HALF if r > 0.22 else QUAR if r > 0.09 else 0
            if not lv:
                continue
            st[f] = [wave_reg(a.hz[min(f - a.on, len(a.hz) - 1)]), lv, w, f == a.on]
        # a repeated note without a gap: dip for one frame so that it is heard again
        if a.on and st[a.on] and st[a.on - 1] and st[a.on - 1][0] == st[a.on][0]:
            st[a.on - 1][1] = QUAR
    # drums over it
    noise = [None] * (n + 8)
    busy = -1
    dflt = next(iter(waves), None)
    for f in range(n):
        d = frames[f][0]
        if d["dac"] and d["keyon"]:
            nr, drop = DRUM.get(d["drum"], DRUM[0x83])
            for o, a42, b43 in nr:
                noise[f + o] = (a42, b43)
            busy = f + 5
            ln = 0
            while f + ln < n and ln < len(drop) and not (ln and frames[f + ln][0]["keyon"]):
                hz, lv = drop[ln]
                old = st[f + ln]
                if ln >= 2 and old is not None and d["drum"] != 0x81:
                    break                                   # timpani: long only where the bass rests
                st[f + ln] = [wave_reg(hz), lv, old[2] if old else dflt, False]
                ln += 1
        for k in range(1, len(frames[f])):
            q = frames[f][k]
            if q["noise"] and q["keyon"] and q["keyed"] and q["psg_att"] < 12 and f >= busy and noise[f] is None:
                noise[f] = (((5 if q["psg_att"] < 4 else 4 if q["psg_att"] < 7 else 3) << 4) | 1, 0x21)
    for f in range(n):
        if noise[f]:
            put(4, f, d=noise[f])
    return frames, loop, ev, st, waves, n


def pack(tokens, loop_tok):
    """tokens (bytes objects) -> stream; repeated runs become $80 calls. Returns (bytes, offset of the loop token)."""
    out = bytearray()
    pos = {}                                                 # literal token index -> byte offset
    lit = []                                                 # is token i written out literally?
    first = {}
    loop_off = None
    i, n = 0, len(tokens)
    while i < n:
        if i == loop_tok:
            loop_off = len(out)
        end = n if loop_tok is None or i >= loop_tok else loop_tok
        best = (0, 0, 0)
        for j in first.get(tuple(tokens[i:i + 3]), ()):
            k = b = 0
            while i + k < end and k < 255 and j + k < i and lit[j + k] and tokens[j + k] == tokens[i + k]:
                b += len(tokens[i + k])
                k += 1
            if b > best[0]:
                best = (b, j, k)
        if best[0] >= 8:
            _, j, k = best
            o = pos[j]
            out += bytes((0x80, o & 255, o >> 8, k))
            lit += [False] * k
            i += k
            continue
        pos[i] = len(out)
        lit.append(True)
        out += tokens[i]
        i += 1
        if i >= 3 and all(lit[i - 3:i]):
            first.setdefault(tuple(tokens[i - 3:i]), []).append(i - 3)
    return out, loop_off


def encode(sid, loop, ev, st, waves, n):
    tokens = []
    loop_tok = None
    wait = 0
    playing, cw = None, None                                # CH3 state: [reg, level], wave
    r1 = {1: None, 2: None}
    snd = {1: False, 2: False}
    opened = [False]                                         # the last token is a command still without its wait

    def flush():
        nonlocal wait
        while wait > 0:
            k = min(127, wait)
            if tokens and len(tokens[-1]) > 1 and opened[0]:
                tokens[-1] += bytes((k,))
                opened[0] = False
            else:
                tokens.append(bytes((k,)))
            wait -= k
    for f in range(n):
        if loop is not None and f == loop:
            flush()
            loop_tok = len(tokens)
            cw = None
            playing = None
            r1 = {1: None, 2: None}
        m, body = 0, bytearray()
        for ch in (1, 2):
            e = ev[f].get(ch)
            if not e:
                continue
            if "env" in e:
                m |= ch
                r = e["reg"]
                body += bytes((0x80 | e["duty"] << 4 | r >> 8, r & 255, e["env"]))
                r1[ch], snd[ch] = r, True
            elif e.get("mute"):
                if snd[ch] or f == loop:
                    m |= ch
                    body.append(0x40)
                snd[ch] = False
            elif "reg" in e and snd[ch] and e["reg"] != r1[ch]:
                m |= ch
                r = e["reg"]
                body += bytes((r >> 8, r & 255))
                r1[ch] = r
        s = st[f]
        if s is None:
            if playing is not None or (f in (0, loop)):
                m |= 4
                body.append(0x40)
                playing = None
        else:
            reg, lv, w, _ = s
            if playing is None or w != cw or playing[0] != reg:
                m |= 4
                c = lv << 4 | reg >> 8
                if playing is None or w != cw:
                    c |= 0x80
                if w != cw:
                    c |= 8
                body += bytes((c, reg & 255))
                if w != cw:
                    body += bytes(waves[w])
                    cw = w
            elif playing[1] != lv:
                m |= 4
                body.append(0x40 | lv << 4)
            playing = [reg, lv]
        d = ev[f].get(4)
        if d:
            m |= 8
            body += bytes(d["d"])
        if m:
            flush()
            tokens.append(bytes((0x80 | m,)) + bytes(body))
            opened[0] = True
            wait = 1
        else:
            wait += 1
    flush()
    if sid not in JINGLES and sid != 0x92 and loop_tok is None:
        tokens.append(bytes((0x87, 0x40, 0x40, 0x40, 30)))
        loop_tok = 0
    out, loop_off = pack(tokens, loop_tok)
    if sid in JINGLES:
        out += bytes((0x87, 0x40, 0x40, 0x40, 1, 0xFF))
    elif sid == 0x92:                                        # drowning: silence after it
        out += bytes((0x87, 0x40, 0x40, 0x40, 127))
        k = len(out)
        out += bytes((127, 0, k & 255, k >> 8))
    else:
        out += bytes((0, loop_off & 255, loop_off >> 8))
    return bytes(out)


def check(sid, frames, ev, n):
    """Share of CH1 / CH2 sounding time whose pitch class no original track plays (or has just released: notes
    fade out for up to 14 frames): 0..1"""
    ref = []
    for r in frames:
        c = set()
        for q in r:
            if not q["dac"] and q["keyed"] and q["freq"] and not q["noise"]:
                c.add(round(12 * math.log2((S.fm_hz(q["freq"]) if q["fm"] else S.psg_hz(max(1, q["freq"]))) / 440)) % 12)
        ref.append(c)
    bad = tot = 0
    worst = []
    for ch in (1, 2):
        cur, env, t0 = None, 0, 0
        for f in range(n):
            e = ev[f].get(ch)
            if e and e.get("mute") and "env" not in e:
                cur = None
            elif e and "reg" in e and (cur is not None or "env" in e):
                cur = round(12 * math.log2(131072.0 / (2048 - e["reg"]) / 440)) % 12
                if "env" in e:
                    env, t0 = e["env"], f
            if cur is None or env_curve(env >> 4, env & 7, f - t0 + 1)[-1] == 0:
                continue
            tot += 1
            if not any(cur in ref[g] for g in range(max(0, f - 14), min(n, f + 3))):
                bad += 1
                worst.append(f)
    return bad / max(1, tot), worst


def main():
    if "--check" in sys.argv:
        songs, tab = M.load(os.path.join(ROOT, "vendor", "s1disasm"))
        for sid, so in songs.items():
            frames, loop, ev, st, waves, n = arrange(sid, so, tab)
            b, w = check(sid, frames, ev, n)
            print(f"{sid:02X} off-key {100 * b:.2f} % first at frames {w[:6]}")
        return
    songs, tab = M.load(os.path.join(ROOT, "vendor", "s1disasm"))
    data = {}
    for sid, so in songs.items():
        frames, loop, ev, st, waves, n = arrange(sid, so, tab)
        data[sid] = encode(sid, loop, ev, st, waves, n)
        print(f"{sid:02X}: {n} frames, loop at {loop}, {len(data[sid])} bytes")
        assert len(data[sid]) <= max(BANKS.values()), "song too long for a bank"
    free = dict(BANKS)
    where = {}
    for sid in sorted(data, key=lambda s: -len(data[s])):
        b = min((b for b in BANKS if free[b] >= len(data[sid])), key=lambda b: free[b])
        free[b] -= len(data[sid])
        where[sid] = b
    for p in glob.glob(os.path.join(GEN, "music_b*.c")):
        os.remove(p)
    for b in sorted(set(where.values())):
        t = [f"/* GENERATED by tools/music_gbc.py - songs in bank {b} */", f"#pragma bank {b}", "#include <stdint.h>"]
        for sid in sorted(s for s in where if where[s] == b):
            d = data[sid]
            t.append(f"const uint8_t mus_{sid:02X}[{len(d)}] = {{")
            t += ["    " + ", ".join(f"0x{v:02X}" for v in d[i:i + 24]) + "," for i in range(0, len(d), 24)]
            t.append("};")
        open(os.path.join(GEN, f"music_b{b:03d}.c"), "w").write("\n".join(t) + "\n")
    # drop the old converter's streams and point the song table at the new ones
    for p in glob.glob(os.path.join(GEN, "bank_*.c")):
        s = open(p).read()
        t = re.sub(r"const uint8_t mus_[0-9A-F]{2}\[\d*\]\s*=\s*\{[^}]*\};\n?", "", s)
        t = re.sub(r"\{ \d+, mus_([0-9A-F]{2}) \}", lambda m: "{ %d, mus_%s }" % (where[int(m[1], 16)], m[1]), t)
        if t != s:
            open(p, "w").write(t)
    print("total", sum(map(len, data.values())), "bytes in banks", sorted(set(where.values())))


if __name__ == "__main__":
    main()
