#!/usr/bin/env python3
"""DUST and SOUL drum kits, synthesised from oscillators, noise and filters only. No samples.
KITS[name] = [(pad name, int16 mono 22050 Hz, step), ...8]. Everything is rendered at OS x 22050
and band-limited on the way down, so saturation and squares do not fold back."""
import zlib
import numpy as np

SR, OS, SEED = 22050, 4, 1993

class V:
    """One voice being rendered: time axis and band-limited sources at the oversampled rate."""
    def __init__(s, name, dur, os_):
        s.n = round(dur * SR); s.os = os_; s.fs = SR * os_; s.pad = 512
        s.t = np.arange(s.n * os_) / s.fs
        s.rng = np.random.default_rng([SEED, zlib.crc32(name.encode())])

    def filt(s, x, lo=None, hi=None, order=4):
        """Zero-phase Butterworth-shaped magnitude filter."""
        m = len(x) * 2; f = np.fft.rfftfreq(m, 1 / s.fs); g = np.ones_like(f)
        if lo: g *= 1 / np.sqrt(1 + (lo / np.maximum(f, 1e-3)) ** (2 * order))
        if hi: g *= 1 / np.sqrt(1 + (f / hi) ** (2 * order))
        return np.fft.irfft(np.fft.rfft(x, m) * g, m)[:len(x)]

    def noise(s, lo=None, hi=None, order=4):
        # drawn on the 4x grid, FFT-upsampled for higher OS, so renders at any OS are comparable
        n4 = s.n * 4; w = s.rng.standard_normal(n4)
        if s.os != 4: w = np.fft.irfft(np.fft.rfft(w), s.n * s.os) * (s.os / 4)
        x = s.filt(w, lo, min(hi or 1e9, 14000), order)
        return x / np.sqrt(np.mean(x ** 2))  # unit RMS

    def sine(s, f, phase=0.0):
        f = np.broadcast_to(f, s.t.shape)
        return np.sin(2 * np.pi * (np.cumsum(f) - f) / s.fs + phase)  # phase 0 at t=0 at any OS

    def square(s, f):
        """Band-limited square, odd harmonics up to 14 kHz."""
        return sum(np.sin(2 * np.pi * f * k * s.t) / k for k in range(1, int(14000 / f) + 1, 2))

    def env(s, tau, att=0.0005, start=0.0):
        u = s.t - start
        return np.where(u >= 0, np.clip(u / att, 0, 1) * np.exp(-np.maximum(u - att, 0) / tau), 0.0)

    def down(s, x):
        """To 22050 Hz: raised-cosine low-pass 10.0-11.0 kHz, 20 Hz high-pass, decimate."""
        p = s.pad * s.os; x = np.concatenate([np.zeros(p), x, np.zeros(p)])
        f = np.fft.rfftfreq(len(x), 1 / s.fs)
        g = 0.5 + 0.5 * np.cos(np.pi * np.clip((f - 10000) / 1000, 0, 1))
        g *= 1 / np.sqrt(1 + (22 / np.maximum(f, 1e-3)) ** 6)
        y = np.fft.irfft(np.fft.rfft(x) * g, len(x))
        return y[p::s.os][:s.n]

def sat(x, d): return np.tanh(d * x / np.abs(x).max()) / np.tanh(d)

# ---- DUST ----------------------------------------------------------------
def d_kick(v):
    f = 66 + 105 * np.exp(-v.t / .016) + 260 * np.exp(-v.t / .0025)
    x = v.sine(f) * v.env(.062, .0006) + .10 * v.noise(900, 5000) * v.env(.0022, .0003)
    return sat(x, 2.0)

def d_snare(v):
    body = v.sine(196 + 60 * np.exp(-v.t / .008)) * v.env(.055) + .45 * v.sine(331) * v.env(.030)
    wires = v.noise(900, 7500, 3) * (.75 * v.env(.040, .0008) + .25 * v.env(.085, .002))
    room = v.noise(400, 3500, 3) * v.env(.11, .012, .018)
    return sat(body + .55 * wires + .075 * room + .25 * v.noise(2000, 6000) * v.env(.004), 1.8)

METAL = (317.0, 465.0, 563.0, 801.0, 1051.0, 1223.0)
def metal(v, ratio, lo, hi):
    x = sum(v.square(f * ratio) for f in METAL)
    x = v.filt(x, lo, hi, 5); return x / np.sqrt(np.mean(x ** 2))

def d_hat(v):
    x = .7 * metal(v, 2.1, 5200, 9500) + v.noise(5500, 9500)
    return sat(x * v.env(.011, .0004), 2.2)

def d_open(v):
    x = .8 * metal(v, 2.1, 4800, 9500) + v.noise(5000, 9500)
    return sat(x * (.5 * v.env(.030) + .5 * v.env(.085)), 1.8)

def d_clap(v):
    hits = sum(a * v.env(.0045, .0004, d) for d, a in ((0, .8), (.010, .9), (.021, 1.0)))
    x = v.noise(800, 3000, 3) * (hits + .75 * v.env(.045, .001, .031))
    x += .28 * v.noise(2500, 7000) * (hits + .3 * v.env(.03, .001, .031))
    return sat(x, 1.5)

def d_rim(v):
    x = v.sine(455) * v.env(.011) + .9 * v.sine(1180) * v.env(.006) + .4 * v.sine(1730) * v.env(.004)
    return sat(x + .35 * v.noise(1500, 6000) * v.env(.0016, .0003), 2.0)

def d_tamb(v):
    jingles = sum(v.sine(f, p) for f, p in ((4310, 0), (5270, 1), (6180, 2), (7050, 3), (8420, 4), (9100, 5))) / 2
    e = v.env(.012, .0008) + .7 * v.env(.026, .004, .016)
    return sat((jingles + .8 * v.noise(5000, 9500)) * e, 1.6)

def d_shaker(v):
    e = np.interp(v.t, [0, .008, .022, .040, .055, .095], [0, .7, 1, .35, .15, 0])
    return v.noise(4200, 9000, 4) * e

# ---- SOUL ----------------------------------------------------------------
def s_kick(v):
    f = 49 + 48 * np.exp(-v.t / .028)
    x = v.sine(f) * v.env(.100, .003)
    return sat(x, 1.0)

def s_snare(v):
    snap = v.noise(1500, 3600, 4) * (v.env(.006, .0004) + .55 * v.env(.007, .0004, .009))
    body = v.sine(207 + 25 * np.exp(-v.t / .012)) * v.env(.040, .0015)
    air = v.noise(1800, 8000, 2) * v.env(.055, .004, .006)
    return sat(.65 * snap + .80 * body + .24 * air, 1.1)

def s_hat(v):
    return v.noise(7000, 10000, 6) * v.env(.0085, .0012)

def s_open(v):
    x = v.noise(6500, 10000, 5) + .18 * metal(v, 2.9, 6500, 10000)
    return x * v.env(.075, .004)

def s_clap(v):
    hits = sum(a * v.env(.007, .001, d) for d, a in ((0, .55), (.012, .7), (.025, .85), (.037, 1.0)))
    return v.noise(700, 3800, 3) * (.8 * hits + .7 * v.env(.055, .006, .040))

def s_rim(v):
    x = v.sine(395) * v.env(.012, .0008) + .5 * v.sine(815) * v.env(.008, .0008) + .25 * v.sine(1620) * v.env(.004)
    return x + .10 * v.noise(1200, 4000, 2) * v.env(.0025, .0004)

def s_conga(v):
    f = 228 + 40 * np.exp(-v.t / .012)
    x = v.sine(f) * v.env(.050, .0012) + .22 * v.sine(f * 1.59) * v.env(.022) + .10 * v.sine(f * 2.3) * v.env(.012)
    return x + .12 * v.noise(600, 2500, 2) * v.env(.004)

def s_shaker(v):
    e = np.interp(v.t, [0, .014, .036, .054, .076, .100], [0, .45, 1, .55, .2, 0])
    return v.noise(5000, 8500, 3) * e

# (pad name, function, seconds, peak). 12-bit quantise for DUST only.
SPEC = {
    "DUST": [("KICK", d_kick, .220, 29000), ("SNARE", d_snare, .210, 27000), ("HAT", d_hat, .050, 20000),
             ("OPEN", d_open, .180, 15000), ("CLAP", d_clap, .175, 24000), ("RIM", d_rim, .045, 22000),
             ("TAMB", d_tamb, .100, 20000), ("SHAKER", d_shaker, .095, 13000)],
    "SOUL": [("KICK", s_kick, .305, 29000), ("SNARE", s_snare, .170, 27000), ("HAT", s_hat, .050, 20000),
             ("OPEN", s_open, .180, 15000), ("CLAP", s_clap, .180, 24000), ("RIM", s_rim, .055, 22000),
             ("CONGA", s_conga, .130, 20000), ("SHAKER", s_shaker, .100, 13000)],
}

def finish(x, peak, bits12):
    x = x.copy()
    x[:8] *= np.linspace(0, 1, 8)
    r = max(200, len(x) // 5)            # soft release so a cut tail does not click
    x[-r:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, r))
    x[-200:] *= np.linspace(1, 0, 200)
    w = np.hanning(len(x))
    x -= w * x.sum() / w.sum()           # no DC, ends stay at zero
    x *= peak / np.abs(x).max()
    if bits12: x = np.round(x / 16) * 16
    return np.clip(np.round(x), -32767, 32767).astype(np.int16)

def render(kit, os_=OS):
    out = []
    for name, fn, dur, peak in SPEC[kit]:
        v = V(kit + name, dur, os_)
        out.append((name, finish(v.down(fn(v)), peak, kit == "DUST"), 1))
    return out

KITS = {k: render(k) for k in SPEC}

if __name__ == "__main__":
    for k, pads in KITS.items(): print(k, sum(a.nbytes for _, a, _ in pads), "bytes")
    print("total", sum(a.nbytes for p in KITS.values() for _, a, _ in p))
