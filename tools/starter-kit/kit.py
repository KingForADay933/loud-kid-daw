"""Recipes for the 26 Campus starter kit sounds (Spec 7).

The kit mixes two styles on purpose:
  trap      clean, hard, bright: punchy kicks, tight snares and hats for rolls,
            long and distorted 808s, bell plucks and pads
  boom-bap  dusty and warm: round knocking kicks, fat cracking snares,
            swung hats, rims and shakers, an electric piano. Boom-bap sounds go
            through `grit()` (12-bit, 26 kHz hold, a little record dust),
            which is our own take on the old-sampler sound.
  both      sits in either style

The first variation of each pad loads by default, so the default kit is
itself a mix (see DEFAULTS in render.py's sound list).

Every recipe is a function that returns a numpy array at 48 kHz.
Seeds are fixed, so a rebuild gives the same files bit for bit.
"""

import math

import numpy as np

from dsp import (SR, adsr, attack, bp, crush, dust, exp_decay, fold, gate,
                 hard_clip, hp, lp, lp_sweep, peak, sine_sweep, soft_clip,
                 square, stereo_spread, white)

NOTE_C2 = 65.406   # 808 root
NOTE_C4 = 261.626  # keys root


def n_of(seconds):
    return int(seconds * SR)


def grit(x, seed, bits=12, rate=26040, dust_level=0.02, tone=9000):
    """Boom-bap colour: old-sampler bit depth and rate, a soft top, record dust."""
    y = crush(soft_clip(x, 1.4), bits=bits, rate=rate)
    y = lp(y, tone)
    # the dust rides on the sound's own envelope, so the tail stays clean
    env = lp(np.abs(y), 30)
    env = np.sqrt(np.clip(env / max(env.max(), 1e-9), 0, 1))
    return y + dust(len(y), seed, level=dust_level) * env * np.abs(y).max()


def click(n, seed, f=3500, length_s=0.004):
    c = bp(white(n, seed), f, 0.8) * exp_decay(n, length_s)
    return c


def metal(n, seed, base=330.0):
    """Six detuned square partials: the metallic core of a hi-hat."""
    ratios = [1.0, 1.4471, 1.6170, 1.9265, 2.5028, 2.6637]
    sig = sum(square(base * r, n) for r in ratios) / 6.0
    return sig * 0.6 + white(n, seed) * 0.4


def saw(freq, n, detune_cents=0.0):
    f = freq * 2 ** (detune_cents / 1200)
    t = np.arange(n) / SR
    out = np.zeros(n)
    k = 1
    while k * f < SR * 0.45:
        out += ((-1) ** (k + 1)) * np.sin(2 * np.pi * k * f * t) / k
        k += 1
    return out * 2 / np.pi


# ---------------------------------------------------------------- kicks

def kick_trap_punch():
    n = n_of(0.7)
    body = sine_sweep(230, 50, 0.028, n) * exp_decay(n, 0.55)
    y = body + click(n, 11, 3800) * 0.5
    return soft_clip(hp(y, 25) * 1.2, 2.2)


def kick_boombap_knock():
    n = n_of(0.5)
    body = sine_sweep(150, 60, 0.03, n) * exp_decay(n, 0.32)
    thud = lp(white(n, 12), 220) * exp_decay(n, 0.06) * 3.0
    y = peak(body + thud + click(n, 13, 1800, 0.006) * 0.4, 110, 1.2, 4)
    return grit(y, 14, tone=4500)


def kick_trap_hard():
    n = n_of(0.9)
    body = sine_sweep(320, 46, 0.022, n) * exp_decay(n, 0.8)
    y = body + click(n, 15, 5000, 0.003) * 0.7
    return hard_clip(hp(y, 25), 2.6, 0.85)


def kick_boombap_dusty():
    n = n_of(0.45)
    body = sine_sweep(120, 52, 0.04, n) * exp_decay(n, 0.38)
    y = body + lp(white(n, 16), 400) * exp_decay(n, 0.03) * 1.5
    return grit(y, 17, bits=10, rate=22050, tone=3200, dust_level=0.035)


# --------------------------------------------------------------- snares

def snare_boombap_fat():
    n = n_of(0.6)
    tone = sine_sweep(210, 175, 0.02, n) * exp_decay(n, 0.14)
    nz = lp(hp(white(n, 21), 400), 6500) * exp_decay(n, 0.32)
    room = lp(white(n, 22), 3000) * exp_decay(n, 0.55) * 0.18
    y = tone * 0.8 + nz * 0.9 + room
    return grit(peak(y, 900, 1.0, 3), 23, tone=7000)


def snare_trap_tight():
    n = n_of(0.35)
    tone = sine_sweep(260, 225, 0.01, n) * exp_decay(n, 0.08)
    nz = bp(white(n, 24), 5200, 0.6) * exp_decay(n, 0.18)
    y = lp(hp(tone * 0.7 + nz * 1.4, 180), 13000)
    return soft_clip(y, 2.0)


def snare_boombap_crack():
    n = n_of(0.45)
    tone = sine_sweep(185, 160, 0.015, n) * exp_decay(n, 0.1)
    nz = bp(white(n, 25), 1900, 0.7) * exp_decay(n, 0.22)
    y = soft_clip(tone + nz * 1.6, 3.0)
    return grit(y, 26, bits=12, rate=22050, tone=6000)


def snare_trap_rim():
    n = n_of(0.3)
    tone = (np.sin(2 * np.pi * 340 * np.arange(n) / SR) * exp_decay(n, 0.05)
            + np.sin(2 * np.pi * 820 * np.arange(n) / SR) * exp_decay(n, 0.03) * 0.5)
    nz = hp(white(n, 27), 3000) * exp_decay(n, 0.12)
    return lp(soft_clip(tone * 0.8 + nz * 1.2, 1.8), 11000)


# ---------------------------------------------------------------- claps

def _bursts(n, seed, offsets_ms, tail_s):
    env = np.zeros(n)
    for i, off in enumerate(offsets_ms):
        s = int(off * SR / 1000)
        seg = exp_decay(n - s, 0.012 if i < len(offsets_ms) - 1 else tail_s)
        env[s:] += seg[: n - s] * (1.0 if i < len(offsets_ms) - 1 else 0.9)
    return white(n, seed) * env


def clap_trap_stack():
    n = n_of(0.5)
    y = bp(_bursts(n, 31, [0, 9, 18, 27], 0.22), 1450, 0.9)
    return soft_clip(hp(y, 500) * 2.0, 1.6)


def clap_boombap_dusty():
    n = n_of(0.5)
    y = bp(_bursts(n, 32, [0, 13, 26], 0.2), 1100, 0.8)
    return grit(y * 2.0, 33, tone=5000, dust_level=0.03)


def snap_trap():
    n = n_of(0.2)
    nz = bp(white(n, 34), 2600, 1.4) * exp_decay(n, 0.07)
    tone = np.sin(2 * np.pi * 1850 * np.arange(n) / SR) * exp_decay(n, 0.02) * 0.4
    return hp(nz * 2 + tone, 700)


# ------------------------------------------------------------- hi-hats

def hat_trap_tight():
    n = n_of(0.12)
    y = lp(hp(metal(n, 41, 345), 7000, 0.9), 15000) * exp_decay(n, 0.045)
    return y


def hat_boombap_dusty():
    n = n_of(0.2)
    y = hp(metal(n, 42, 300), 5200) * exp_decay(n, 0.1)
    return grit(y, 43, tone=10500, dust_level=0.015)


def hat_soft_pedal():
    n = n_of(0.15)
    y = bp(metal(n, 44, 320), 8500, 0.7) * attack(n, 0.004) * exp_decay(n, 0.07)
    return y


def ohat_trap():
    n = n_of(0.7)
    y = lp(hp(metal(n, 45, 345), 6500, 0.9), 14000) * exp_decay(n, 0.55)
    return y


def ohat_boombap():
    n = n_of(0.6)
    y = hp(metal(n, 46, 300), 5000) * exp_decay(n, 0.42)
    return grit(y, 47, tone=9000, dust_level=0.015)


# ---------------------------------------------------------------- percs

def rim_boombap():
    n = n_of(0.12)
    t = np.arange(n) / SR
    tone = (np.sin(2 * np.pi * 1650 * t) + 0.7 * np.sin(2 * np.pi * 520 * t)) * exp_decay(n, 0.035)
    y = tone + bp(white(n, 51), 3000, 1.0) * exp_decay(n, 0.01) * 1.5
    return grit(hp(y, 300), 52, tone=8000)


def shaker_boombap():
    n = n_of(0.2)
    env = adsr(n, 0.018, 0.04, 0.3, 0.06, 0.06)
    y = hp(white(n, 53), 4500) * env
    return grit(y, 54, tone=11000, dust_level=0.01)


def tom_trap():
    n = n_of(0.6)
    y = sine_sweep(200, 118, 0.06, n) * exp_decay(n, 0.45)
    y = y + bp(white(n, 55), 900, 1.0) * exp_decay(n, 0.02) * 0.4
    return soft_clip(y, 1.6)


def perc_trap_bell():
    n = n_of(0.4)
    t = np.arange(n) / SR
    mod = np.sin(2 * np.pi * 1210 * 1.41 * t) * 2.2 * exp_decay(n, 0.12)
    y = np.sin(2 * np.pi * 1210 * t + mod) * exp_decay(n, 0.28)
    return hp(y, 400)


# ------------------------------------------------------------------ 808s
# All three are tuned to C2 (65.41 Hz) so a chromatic pad plays them in key.

def _808_core(n, f, decay_s, punch=1.8):
    t = np.arange(n) / SR
    pitch = f * (1 + (punch - 1) * np.exp(-t / 0.018))  # brief pitch drop = punch
    return np.sin(2 * np.pi * np.cumsum(pitch) / SR) * exp_decay(n, decay_s)


def bass808_short():
    n = n_of(0.75)
    y = _808_core(n, NOTE_C2, 2.0) * gate(n, 0.5, 0.2)
    y = y + click(n, 61, 2500, 0.003) * 0.25
    return soft_clip(y, 2.6)


def bass808_long():
    n = n_of(2.8)
    y = _808_core(n, NOTE_C2, 2.6)
    y = y + click(n, 62, 2500, 0.003) * 0.25
    # a touch of even harmonic so the 808 still reads on small speakers
    return soft_clip(y + 0.25 * y * y, 3.0)


def bass808_distorted():
    n = n_of(2.0)
    y = _808_core(n, NOTE_C2, 2.2, punch=2.2)
    y = fold(soft_clip(y * 1.2, 5.0) * 0.9, 1.25)
    return lp(y, 3200)


# ------------------------------------------------------------------ keys
# Tuned to C4 (261.63 Hz), stereo.

def keys_ep():
    """Electric piano (two-operator FM with a tine), a little worn: boom-bap."""
    n = n_of(2.6)
    f = NOTE_C4
    t = np.arange(n) / SR
    idx = 1.8 * exp_decay(n, 0.9) + 0.25
    body = np.sin(2 * np.pi * f * t + idx * np.sin(2 * np.pi * f * t))
    tine = np.sin(2 * np.pi * f * 14.0 * t) * exp_decay(n, 0.08) * 0.12
    trem = 1 + 0.12 * np.sin(2 * np.pi * 4.8 * t)
    y = (body + tine) * exp_decay(n, 2.4) * attack(n, 0.002) * trem
    y = crush(soft_clip(lp(y, 5200), 1.3), bits=14, rate=32000)
    y = y + dust(n, 71, density=3.0, level=0.012)
    return stereo_spread(y, 72, 13.0, 0.3)


def keys_pluck():
    """Bell pluck for trap melodies."""
    n = n_of(1.4)
    f = NOTE_C4
    y = saw(f, n, -6) + saw(f, n, 6) + 0.5 * np.sin(2 * np.pi * 2 * f * np.arange(n) / SR)
    y = lp_sweep(y, 7000, 500, 0.12, q=1.1) * exp_decay(n, 1.0) * attack(n, 0.002)
    return stereo_spread(soft_clip(y * 0.5, 1.2), 73, 9.0, 0.4)


def keys_pad():
    """Wide detuned pad for trap atmospheres."""
    n = n_of(3.5)
    f = NOTE_C4
    y = saw(f, n, -12) + saw(f, n, 0) + saw(f, n, 11) + 0.6 * saw(f / 2, n, 4)
    y = lp(y, 2200, 0.8) * adsr(n, 0.35, 0.6, 0.75, 1.0, 2.4)
    l = y + 0.4 * saw(f, n, 17) * adsr(n, 0.35, 0.6, 0.75, 1.0, 2.4)
    r = y + 0.4 * saw(f, n, -17) * adsr(n, 0.35, 0.6, 0.75, 1.0, 2.4)
    return np.stack([lp(l, 2200), lp(r, 2200)], axis=1) * 0.3


# ---------------------------------------------------------- the kit list
# (pad, file stem, label, style, recipe). Order within a pad = variation
# order; the first one loads by default. Style is trap, boom-bap or both.

KIT = [
    ("A1 Kick",       "kick-1-trap-punch",      "Trap punch",          "trap",     kick_trap_punch),
    ("A1 Kick",       "kick-2-boombap-knock",   "Boom-bap knock",      "boom-bap", kick_boombap_knock),
    ("A1 Kick",       "kick-3-trap-hard",       "Trap hard (clipped)", "trap",     kick_trap_hard),
    ("A1 Kick",       "kick-4-boombap-dusty",   "Boom-bap dusty",      "boom-bap", kick_boombap_dusty),
    ("A2 Snare",      "snare-1-boombap-fat",    "Boom-bap fat",        "boom-bap", snare_boombap_fat),
    ("A2 Snare",      "snare-2-trap-tight",     "Trap tight",          "trap",     snare_trap_tight),
    ("A2 Snare",      "snare-3-boombap-crack",  "Boom-bap crack",      "boom-bap", snare_boombap_crack),
    ("A2 Snare",      "snare-4-trap-rim",       "Trap rim snare",      "trap",     snare_trap_rim),
    ("A3 Clap",       "clap-1-trap-stack",      "Trap stacked clap",   "trap",     clap_trap_stack),
    ("A3 Clap",       "clap-2-boombap-dusty",   "Boom-bap dusty clap", "boom-bap", clap_boombap_dusty),
    ("A3 Clap",       "clap-3-trap-snap",       "Trap finger snap",    "trap",     snap_trap),
    ("A4 Closed hat", "hat-1-trap-tight",       "Trap tight (rolls)",  "trap",     hat_trap_tight),
    ("A4 Closed hat", "hat-2-boombap-dusty",    "Boom-bap dusty",      "boom-bap", hat_boombap_dusty),
    ("A4 Closed hat", "hat-3-soft-pedal",       "Soft pedal",          "both",     hat_soft_pedal),
    ("A5 Open hat",   "ohat-1-boombap",         "Boom-bap open",       "boom-bap", ohat_boombap),
    ("A5 Open hat",   "ohat-2-trap",            "Trap open",           "trap",     ohat_trap),
    ("A6 Perc",       "perc-1-boombap-rim",     "Boom-bap rim",        "boom-bap", rim_boombap),
    ("A6 Perc",       "perc-2-boombap-shaker",  "Boom-bap shaker",     "boom-bap", shaker_boombap),
    ("A6 Perc",       "perc-3-trap-tom",        "Trap tom",            "trap",     tom_trap),
    ("A6 Perc",       "perc-4-trap-bell",       "Trap bell blip",      "trap",     perc_trap_bell),
    ("A7 808",        "808-1-short",            "Short 808 (C2)",      "both",     bass808_short),
    ("A7 808",        "808-2-long",             "Long 808 (C2)",       "trap",     bass808_long),
    ("A7 808",        "808-3-distorted",        "Distorted 808 (C2)",  "trap",     bass808_distorted),
    ("A8 Keys",       "keys-1-boombap-ep",      "Electric piano (C4)", "boom-bap", keys_ep),
    ("A8 Keys",       "keys-2-trap-pluck",      "Bell pluck (C4)",     "trap",     keys_pluck),
    ("A8 Keys",       "keys-3-trap-pad",        "Wide pad (C4)",       "trap",     keys_pad),
]

assert len(KIT) == 26
