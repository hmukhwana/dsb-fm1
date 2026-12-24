# python3 tables.py: makes src/thirty.h, the two filters of the 30K machine modes (sampler rate 44100 x 27/40 = 29767.5 Hz)
import numpy as np
IN, OUT, SR, R = 16, 12, 44100, 29767.5
def kais(x, b): return np.where(np.abs(x) < 1, np.i0(b * np.sqrt(np.maximum(0, 1 - x * x))) / np.i0(b), 0)
def q(w, one=16384): # whole numbers that add up to one exactly, so a steady level stays steady
  w = w / w.sum() * one; r = np.round(w).astype(int); r[np.argmax(np.abs(w))] += one - r.sum(); return r
a = [] # [phase p/40][tap]: the input as it stands p/40 of a frame before the newest-but-eight, 13 kHz and down
for p in range(40):
  d = np.arange(IN) - (IN / 2) - p / 40; a.append(q(np.sinc(d * 2 * 13000 / SR) * kais(d / (IN / 2 + 1), 4)))
b = [] # [dark, bright][age of the newest tick in 1/40 tick][tap]
for bright in (0, 1):
  for p in range(40):
    t = np.arange(OUT) + p / 40 - OUT / 2; f = np.arange(25, 22050, 50)
    g = np.where(f < 12500, 1.0, 0) if not bright else np.where(f < 20000, np.sinc(f / R) / np.sinc(f / 44600), 0)
    b.append(q((g[:, None] * np.cos(2 * np.pi * f[:, None] * t / R)).sum(0) * kais(t / (OUT / 2 + 1), 4)))
row = lambda r: '{' + ','.join(map(str, r)) + '}'
open('src/thirty.h', 'w').write('/* Made by tables.py */\n#define IN_TAPS %du\n#define OUT_TAPS %du\nstatic const int16_t T_IN[40][IN_TAPS] = {%s};\nstatic const int16_t T_OUT[80][OUT_TAPS] = {%s};\n' % (IN, OUT, ',\n'.join(map(row, a)), ',\n'.join(map(row, b))))
