"""Small DSP toolbox for the Campus starter kit.

Everything here is our own code on top of numpy: oscillators, noise,
envelopes, filters, saturation and "sampler grit". No third-party samples
or sound libraries are used, so every kit sound can be rebuilt from source.
"""

import math
import wave

import numpy as np

SR = 48000


def t_axis(seconds):
    return np.arange(int(seconds * SR)) / SR


def rng(seed):
    return np.random.default_rng(seed)


# ---------------------------------------------------------------- envelopes

def exp_decay(n, seconds_to_minus60db):
    """Exponential decay reaching -60 dB after the given time."""
    k = math.log(1000.0) / max(seconds_to_minus60db, 1e-4)
    return np.exp(-k * np.arange(n) / SR)


def attack(n, seconds):
    a = np.ones(n)
    m = min(n, max(1, int(seconds * SR)))
    a[:m] = np.linspace(0.0, 1.0, m)
    return a


def gate(n, hold_s, release_s):
    """Flat hold then a short linear release to silence."""
    e = np.zeros(n)
    h = min(n, int(hold_s * SR))
    r = min(n - h, int(release_s * SR))
    e[:h] = 1.0
    if r > 0:
        e[h:h + r] = np.linspace(1.0, 0.0, r)
    return e


def adsr(n, a, d, s, r, note_s):
    e = np.zeros(n)
    ai, di, ni, ri = (int(x * SR) for x in (a, d, note_s, r))
    ai = max(ai, 1)
    seg = np.concatenate([
        np.linspace(0, 1, ai),
        np.linspace(1, s, max(di, 1)),
        np.full(max(ni - ai - di, 0), s),
    ])[:ni]
    rel = np.linspace(seg[-1] if len(seg) else s, 0, max(ri, 1))
    full = np.concatenate([seg, rel])[:n]
    e[:len(full)] = full
    return e


# -------------------------------------------------------------- oscillators

def sine_sweep(f_start, f_end, sweep_s, n, curve=1.0):
    """Sine whose pitch falls exponentially from f_start towards f_end."""
    t = np.arange(n) / SR
    f = f_end + (f_start - f_end) * np.exp(-t / max(sweep_s, 1e-4) * curve)
    phase = 2 * np.pi * np.cumsum(f) / SR
    return np.sin(phase)


def glide_sine(freqs_hz, n):
    phase = 2 * np.pi * np.cumsum(freqs_hz[:n]) / SR
    return np.sin(phase)


def square(freq, n, duty=0.5):
    ph = (np.arange(n) * freq / SR) % 1.0
    return np.where(ph < duty, 1.0, -1.0)


def white(n, seed):
    return rng(seed).uniform(-1, 1, n)


# ------------------------------------------------------------------ filters

def biquad(x, b0, b1, b2, a1, a2):
    y = np.zeros_like(x)
    x1 = x2 = y1 = y2 = 0.0
    for i in range(len(x)):
        xi = x[i]
        yi = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, xi, y1, yi
        y[i] = yi
    return y


def _rbj(kind, f, q, gain_db=0.0):
    w = 2 * math.pi * min(f, SR * 0.45) / SR
    cw, sw = math.cos(w), math.sin(w)
    al = sw / (2 * q)
    A = 10 ** (gain_db / 40)
    if kind == "lp":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]
        a = [1 + al, -2 * cw, 1 - al]
    elif kind == "hp":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
        a = [1 + al, -2 * cw, 1 - al]
    elif kind == "bp":
        b = [al, 0.0, -al]
        a = [1 + al, -2 * cw, 1 - al]
    elif kind == "peak":
        b = [1 + al * A, -2 * cw, 1 - al * A]
        a = [1 + al / A, -2 * cw, 1 - al / A]
    else:
        raise ValueError(kind)
    return [b[0] / a[0], b[1] / a[0], b[2] / a[0], a[1] / a[0], a[2] / a[0]]


def lp(x, f, q=0.707):
    return biquad(x, *_rbj("lp", f, q))


def hp(x, f, q=0.707):
    return biquad(x, *_rbj("hp", f, q))


def bp(x, f, q=1.0):
    return biquad(x, *_rbj("bp", f, q))


def peak(x, f, q, gain_db):
    return biquad(x, *_rbj("peak", f, q, gain_db))


def lp_sweep(x, f_start, f_end, sweep_s, q=0.707, block=64):
    """Low-pass whose cutoff glides exponentially (block-wise coefficients)."""
    y = np.zeros_like(x)
    x1 = x2 = y1 = y2 = 0.0
    for start in range(0, len(x), block):
        t = start / SR
        f = f_end + (f_start - f_end) * math.exp(-t / sweep_s)
        b0, b1, b2, a1, a2 = _rbj("lp", f, q)
        for i in range(start, min(start + block, len(x))):
            xi = x[i]
            yi = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
            x2, x1, y2, y1 = x1, xi, y1, yi
            y[i] = yi
    return y


# ------------------------------------------------------- colour and grit

def soft_clip(x, drive=1.0):
    return np.tanh(x * drive) / math.tanh(drive)


def hard_clip(x, drive=1.0, ceiling=0.9):
    return np.clip(x * drive, -ceiling, ceiling) / ceiling


def fold(x, drive=1.0):
    return np.sin(x * drive * math.pi / 2)


def crush(x, bits=12, rate=26040):
    """Old-sampler grit: hold samples to a lower rate and quantise to fewer bits."""
    step = SR / rate
    idx = (np.floor(np.arange(len(x)) / step) * step).astype(int)
    y = x[np.clip(idx, 0, len(x) - 1)]
    q = 2 ** (bits - 1)
    return np.round(y * q) / q


def dust(n, seed, density=6.0, level=0.03):
    """Sparse clicks plus faint hiss, like a worn record under a hit."""
    r = rng(seed)
    out = r.normal(0, level * 0.08, n)
    hits = r.random(n) < density / SR
    out[hits] += r.choice([-1, 1], hits.sum()) * r.uniform(0.3, 1.0, hits.sum()) * level
    return lp(out, 7000)


def stereo_spread(x, seed, delay_ms=11.0, amount=0.35):
    """Simple stereo width for the keys: a filtered short delay on one side."""
    d = int(delay_ms * SR / 1000)
    delayed = np.concatenate([np.zeros(d), x])[:len(x)]
    side = hp(delayed, 300) * amount
    return np.stack([x + side, x - side], axis=1)


# ------------------------------------------------------------------ output

def finish(x, peak_db=-1.0, fade_ms=4.0, trim_db=-70.0):
    """Remove DC, trim silent tail, fade the end, normalise to a peak."""
    x = np.asarray(x, dtype=np.float64)
    mono = x if x.ndim == 1 else np.abs(x).max(axis=1)
    x = x - (x.mean(axis=0) if x.ndim > 1 else x.mean())
    thresh = 10 ** (trim_db / 20) * np.abs(mono).max()
    loud = np.nonzero(np.abs(mono) > thresh)[0]
    end = (loud[-1] + 1) if len(loud) else len(x)
    x = x[:end]
    f = min(len(x), int(fade_ms * SR / 1000))
    ramp = np.linspace(1, 0, f)
    if x.ndim == 1:
        x[-f:] *= ramp
    else:
        x[-f:] *= ramp[:, None]
    pk = np.abs(x).max()
    return x * (10 ** (peak_db / 20) / pk) if pk > 0 else x


def write_wav(path, x, bits=24):
    x = np.clip(np.asarray(x), -1.0, 1.0)
    ch = 1 if x.ndim == 1 else x.shape[1]
    if bits == 24:
        ints = np.round(x * (2 ** 23 - 1)).astype("<i4").reshape(-1)
        raw = np.frombuffer(ints.tobytes(), dtype=np.uint8).reshape(-1, 4)[:, :3].tobytes()
        width = 3
    else:
        raw = np.round(x * 32767).astype("<i2").tobytes()
        width = 2
    with wave.open(str(path), "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(width)
        w.setframerate(SR)
        w.writeframes(raw)
