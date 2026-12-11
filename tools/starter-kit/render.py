"""Render the Campus starter kit and three demo loops.

    python render.py OUT_DIR [--no-demos]

Writes OUT_DIR/kit/*.wav (48 kHz, 24-bit, mono except keys), OUT_DIR/kit/README.md
(CC0 notice and sound list) and, unless --no-demos, OUT_DIR/demos/*.wav: a trap
loop, a boom-bap loop and a hybrid loop built only from the kit's own sounds.
Needs Python 3.10+ and numpy.
"""

import argparse
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

from dsp import SR, finish, write_wav  # noqa: E402
from kit import KIT  # noqa: E402

README = """# Campus starter kit

These {count} sounds are Loud Kid Audio's own: every one is synthesised from scratch by the
scripts in `tools/starter-kit` (oscillators, noise, envelopes, filters and our own
saturation), with no third-party samples. They are released under **CC0 1.0** (public
domain dedication): use them in any music, sell and release it, no credit or fee needed.
This is separate from the app's AGPLv3 licence.

The kit mixes trap and boom-bap. The first sound on each pad loads by default.

| Pad | File | Sound | Style |
| --- | --- | --- | --- |
{rows}
"""


def render_kit(out):
    kit_dir = out / "kit"
    kit_dir.mkdir(parents=True, exist_ok=True)
    sounds = {}
    rows = []
    for pad, stem, label, style, fn in KIT:
        x = finish(fn(), peak_db=-1.0)
        sounds[stem] = x
        write_wav(kit_dir / f"{stem}.wav", x)
        rows.append(f"| {pad} | `{stem}.wav` | {label} | {style} |")
        ch = "stereo" if x.ndim > 1 else "mono"
        print(f"  {stem:26s} {len(x) / SR:5.2f} s  {ch}")
    (kit_dir / "README.md").write_text(README.format(count=len(KIT), rows="\n".join(rows)))
    size = sum(p.stat().st_size for p in kit_dir.glob("*.wav"))
    print(f"kit: {len(KIT)} files, {size / 1e6:.1f} MB")
    return sounds


# ------------------------------------------------------------- demo loops

def repitch(x, semitones):
    """Turntable pitch (speed and pitch together), like a chromatic pad."""
    if semitones == 0:
        return x
    ratio = 2 ** (semitones / 12)
    pos = np.arange(0, len(x) - 1, ratio)
    i = pos.astype(int)
    frac = pos - i
    if x.ndim == 1:
        return x[i] * (1 - frac) + x[i + 1] * frac
    return x[i] * (1 - frac)[:, None] + x[i + 1] * frac[:, None]


def to_stereo(x):
    return np.stack([x, x], axis=1) if x.ndim == 1 else x


class Loop:
    def __init__(self, bpm, bars, swing=0.5):
        self.step = 60.0 / bpm / 4  # 16th note
        self.swing = swing
        self.buf = np.zeros((int(bars * 16 * self.step * SR) + SR * 3, 2))
        self.length = int(bars * 16 * self.step * SR)

    def at(self, step):
        t = step * self.step
        if int(step) % 2 == 1 and step == int(step):
            t += (self.swing - 0.5) * 2 * self.step
        return int(t * SR)

    def hit(self, x, step, gain=1.0, semis=0, length_steps=None):
        s = self.at(step)
        y = to_stereo(repitch(x, semis)) * gain
        if length_steps is not None:
            n = int(length_steps * self.step * SR)
            y = y[:n].copy()
            f = min(len(y), int(0.01 * SR))
            y[-f:] *= np.linspace(1, 0, f)[:, None]
        self.buf[s:s + len(y)] += y[: max(0, len(self.buf) - s)]

    def render(self, repeats=2):
        one = self.buf[: self.length].copy()
        tail = self.buf[self.length:]
        out = np.concatenate([one] * repeats + [np.zeros((len(tail), 2))])
        out[self.length * repeats: self.length * repeats + len(tail)] += tail
        out[self.length:self.length + len(tail)] += tail
        return out


def place_mono(loop, x, notes, gain):
    """Mono note line: each note lasts until the next (or its length)."""
    for step, semis, length in notes:
        loop.hit(x, step, gain, semis, length_steps=length)


def demo_trap(S):
    L = Loop(140, 4)
    for b in range(4):
        o = b * 16
        L.hit(S["kick-1-trap-punch"], o + 0, 0.9)
        L.hit(S["kick-1-trap-punch"], o + 7, 0.8)
        if b % 2 == 1:
            L.hit(S["kick-1-trap-punch"], o + 10, 0.75)
        L.hit(S["clap-1-trap-stack"], o + 8, 0.7)
        L.hit(S["snare-2-trap-tight"], o + 8, 0.55)
        for s in range(0, 16, 2):
            L.hit(S["hat-1-trap-tight"], o + s, 0.45 if s % 4 else 0.55)
        # hat rolls
        if b % 2 == 1:
            for r in range(6):
                L.hit(S["hat-1-trap-tight"], o + 12 + r * (2 / 3), 0.3 + r * 0.04)
        else:
            for r in range(4):
                L.hit(S["hat-1-trap-tight"], o + 14 + r * 0.5, 0.35)
        L.hit(S["ohat-2-trap"], o + 6, 0.3)
        L.hit(S["perc-4-trap-bell"], o + 3, 0.2)
    # 808 line in C minor (root C2)
    bass = [(0, 0, 6), (7, 0, 3), (10, 3, 6), (16, -2, 6), (23, -2, 3), (26, 0, 6),
            (32, 0, 6), (39, 0, 3), (42, 3, 4), (46, 7, 2), (48, 5, 7), (55, 3, 3), (58, -2, 6)]
    place_mono(L, S["808-2-long"], bass, 0.75)
    # pluck melody (root C4)
    mel = [(0, 7), (3, 3), (6, 0), (10, 3), (16, 5), (19, 3), (22, -2), (26, 0),
           (32, 7), (35, 3), (38, 0), (42, 10), (48, 8), (51, 7), (54, 3), (58, 2)]
    for st, se in mel:
        L.hit(S["keys-2-trap-pluck"], st, 0.28, se)
    L.hit(S["keys-3-trap-pad"], 0, 0.2, -12)
    L.hit(S["keys-3-trap-pad"], 32, 0.2, -16)
    return L.render()


def demo_boombap(S):
    L = Loop(90, 4, swing=0.6)
    for b in range(4):
        o = b * 16
        L.hit(S["kick-2-boombap-knock"], o + 0, 0.95)
        L.hit(S["kick-2-boombap-knock"], o + 7, 0.6)
        L.hit(S["kick-2-boombap-knock"], o + 10, 0.85)
        if b == 3:
            L.hit(S["kick-2-boombap-knock"], o + 15, 0.5)
        L.hit(S["snare-1-boombap-fat"], o + 4, 0.8)
        L.hit(S["snare-1-boombap-fat"], o + 12, 0.85)
        for s in range(0, 16, 2):
            L.hit(S["hat-2-boombap-dusty"], o + s, 0.5 if s % 4 == 0 else 0.35)
        L.hit(S["ohat-1-boombap"], o + 14, 0.3)
        L.hit(S["perc-1-boombap-rim"], o + 11, 0.3)
        L.hit(S["perc-2-boombap-shaker"], o + 6, 0.25)
        L.hit(S["perc-2-boombap-shaker"], o + 9, 0.2)
    # EP chords: Cm9 -> Abmaj7 (root C4)
    chords = [(0, [-12, 3, 7, 10, 14]), (32, [-16, 3, 7, 12, 15])]
    for st, notes in chords:
        for k, se in enumerate(notes):
            L.hit(S["keys-1-boombap-ep"], st + k * 0.15, 0.2, se)
            L.hit(S["keys-1-boombap-ep"], st + 16 + k * 0.15, 0.17, se)
    bass = [(0, 0, 6), (10, 0, 4), (16, 3, 6), (26, -2, 4),
            (32, -4, 6), (42, -4, 4), (48, -2, 6), (58, -5, 4)]
    place_mono(L, S["808-1-short"], bass, 0.55)
    return L.render()


def demo_hybrid(S):
    """Boom-bap drums and keys under trap hats and a long 808: the kit's default mix."""
    L = Loop(95, 4, swing=0.56)
    for b in range(4):
        o = b * 16
        L.hit(S["kick-1-trap-punch"], o + 0, 0.9)
        L.hit(S["kick-1-trap-punch"], o + 10, 0.8)
        L.hit(S["snare-1-boombap-fat"], o + 4, 0.8)
        L.hit(S["snare-1-boombap-fat"], o + 12, 0.8)
        L.hit(S["clap-1-trap-stack"], o + 12, 0.35)
        for s in range(16):
            L.hit(S["hat-1-trap-tight"], o + s, 0.38 if s % 2 else 0.5)
        if b % 2 == 1:
            for r in range(6):
                L.hit(S["hat-1-trap-tight"], o + 14 + r / 3, 0.3)
        L.hit(S["ohat-1-boombap"], o + 6, 0.25)
        L.hit(S["perc-1-boombap-rim"], o + 7, 0.3)
    bass = [(0, 0, 10), (10, 0, 6), (16, -4, 10), (26, -2, 6),
            (32, 0, 10), (42, 3, 6), (48, -5, 8), (56, -2, 8)]
    place_mono(L, S["808-1-short"], bass, 0.7)
    for st, notes in [(0, [-12, 3, 7, 10]), (16, [-16, 0, 3, 7]),
                      (32, [-12, 3, 7, 10]), (48, [-14, 2, 5, 10])]:
        for k, se in enumerate(notes):
            L.hit(S["keys-1-boombap-ep"], st + k * 0.12, 0.18, se)
    return L.render()


def master(x):
    """Gentle soft clip on the loudest peaks, then -1 dBFS."""
    x = x / np.abs(x).max()
    x = np.tanh(x * 1.4)
    return x * (10 ** (-1 / 20) / np.abs(x).max())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", type=Path)
    ap.add_argument("--no-demos", action="store_true")
    a = ap.parse_args()
    S = render_kit(a.out)
    if a.no_demos:
        return
    demos = a.out / "demos"
    demos.mkdir(parents=True, exist_ok=True)
    for name, fn in [("demo-trap-140bpm", demo_trap),
                     ("demo-boombap-90bpm", demo_boombap),
                     ("demo-hybrid-95bpm", demo_hybrid)]:
        x = master(fn(S))
        write_wav(demos / f"{name}.wav", x, bits=16)
        print(f"  {name}: {len(x) / SR:.1f} s")


if __name__ == "__main__":
    main()
