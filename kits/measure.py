#!/usr/bin/env python3
"""Numbers for every pad, both kits and the existing 808 kit (read only)."""
import pathlib, re, hashlib
import numpy as np
from kits import KITS, render, SR

def load808():
    s = (pathlib.Path.home() / "Projects/dsb-fm/beat/src/kit.h").read_text(); out = {}
    steps = dict(re.findall(r"\{KIT_(\w+),\d+u,(\d)\}", s))
    for n, body in re.findall(r"int16_t KIT_(\w+)\[\d+\] = \{(.*?)\}", s):
        a = np.array(body.split(","), float); st = int(steps[n]); out[n] = (a, SR * st)
    return out

def stats(a, sr):
    a = a.astype(float); N = 1 << 17
    P = np.abs(np.fft.rfft(a, N)) ** 2; f = np.fft.rfftfreq(N, 1 / sr); P /= P.sum()
    band = lambda lo, hi: P[(f >= lo) & (f < hi)].sum() * 100
    h = sr // 500  # 2 ms envelope
    e = np.array([np.abs(a[i:i + h]).max() for i in range(0, len(a), h)]); pk = e.argmax()
    def decay(db):
        above = np.nonzero(e > e[pk] * 10 ** (-db / 20))[0]; return (above[-1] - pk + 1) * 2
    act = a[:int(np.nonzero(np.abs(a) > np.abs(a).max() * .01)[0][-1]) + 1]
    return dict(len=len(a) / sr * 1000, peak=int(np.abs(a).max()), crest=20 * np.log10(np.abs(a).max() / np.sqrt(np.mean(act ** 2))),
                d20=decay(20), d40=decay(40), cent=(f * P).sum(), lo150=band(0, 150), mid=band(150, 400), hi1k=band(1000, 8000),
                lo3k=band(0, 3000), mean=a.mean(), first=int(a[0]), last=int(a[-1]))

def fund(a, sr, t0, t1):
    s = a[int(t0 * sr):int(t1 * sr)].astype(float); s = s * np.hanning(len(s)); N = 1 << 18
    m = np.abs(np.fft.rfft(s, N)); f = np.fft.rfftfreq(N, 1 / sr); m[(f < 30) | (f > 1500)] = 0; return f[m.argmax()]

if __name__ == "__main__":
    sets = {k: {n: (a, SR) for n, a, _ in p} for k, p in KITS.items()}; sets["808"] = load808()
    for k, pads in sets.items():
        print(f"== {k}")
        for n, (a, sr) in pads.items():
            s = stats(a, sr)
            print(f"{n:7}" + " ".join(f"{key}={val:.1f}" if isinstance(val, float) else f"{key}={val}" for key, val in s.items()))
    for k in KITS:
        d = dict((n, a) for n, a, _ in KITS[k])
        print(k, "kick f0 40-200ms %.1f Hz; 5-40ms %.1f; snare body %.1f; rim %.1f; perc %.1f" % (fund(d["KICK"], SR, .04, .2), fund(d["KICK"], SR, .005, .04), fund(d["SNARE"], SR, .01, .1), fund(d["RIM"], SR, 0, .04), fund(list(d.values())[6], SR, .01, .09)))
    print("alias check, difference from 16x render (dB rel. signal):")
    for k in KITS:
        for (n, a, _), (_, b, _) in zip(KITS[k], render(k, 16)):
            a, b = a.astype(float), b.astype(float)
            print(f"  {k} {n}: {10 * np.log10(np.sum((a - b) ** 2) / np.sum(b ** 2) + 1e-20):.1f}", end="")
        print()
    print("sha", hashlib.sha256(b"".join(a.tobytes() for k in KITS for _, a, _ in render(k))).hexdigest()[:16],
          hashlib.sha256(b"".join(a.tobytes() for p in KITS.values() for _, a, _ in p)).hexdigest()[:16])
