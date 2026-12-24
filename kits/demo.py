#!/usr/bin/env python3
"""8-bar groove per kit to WAV (for ears) and one spectrogram PNG per kit (for eyes; PNG needs Pillow)."""
import pathlib, wave
import numpy as np
from kits import KITS, SR

R = pathlib.Path(__file__).resolve().parent
# 16 steps a bar; digits are velocity 1-9. Pattern A = bars 1-7, B = bar 8 (fill).
GROOVES = {
 "DUST": (88, .58, {          # swing: share of each 8th taken by the first 16th
   "KICK":   ("9......7..86....", "9......7..86..6."),
   "SNARE":  ("....9.......9...", "....9.......9.35"),
   "HAT":    ("8.5.8.5.8.5.8.5.", "8.5.8.5.8.5.8..."),
   "OPEN":   ("................", "..............6."),
   "CLAP":   ("............6...", "....6.......6..."),
   "RIM":    (".......3........", ".......3.4......"),
   "TAMB":   ("..4...4...4...4.", "..4...4...4...4."),
   "SHAKER": ("...3.......3...3", "...3.......3....")}),
 "SOUL": (72, .53, {
   "KICK":   ("9.........7.....", "9......6..7....."),
   "SNARE":  ("....8.......8...", "....8.......8..3"),
   "HAT":    ("7.4.7.4.7.4.7.4.", "7.4.7.4.7.447..."),
   "OPEN":   ("..............5.", "..............6."),
   "CLAP":   ("............5...", "....5.......5..."),
   "RIM":    ("..........4.....", ".......4..4....."),
   "CONGA":  (".......5.....4..", ".......5.....456"),
   "SHAKER": ("5353535353535353", "5353535353535353")}),
}

def groove(kit):
    bpm, swing, parts = GROOVES[kit]; step = 60 / bpm / 4
    mix = np.zeros(int((8 * 16 * step + 1) * SR)); snd = {n: a.astype(float) for n, a, _ in KITS[kit]}
    for bar in range(8):
        for name, pats in parts.items():
            for i, c in enumerate(pats[bar == 7]):
                if c == ".": continue
                # swung 16ths: every odd step is pushed late
                at = int((bar * 16 + i + (2 * swing - 1) * (i % 2)) * step * SR)
                a = snd[name] * (int(c) / 9) ** 1.6 * (.7 if name in ("HAT", "OPEN") else 1)
                mix[at:at + len(a)] += a
    return mix * (29500 / np.abs(mix).max())

def spectrogram(kit):
    """Pads left to right, 0-11 kHz bottom to top, 70 dB range."""
    from PIL import Image, ImageDraw
    H, HOP, N = 256, 110, 512
    tiles = []
    for name, a, _ in KITS[kit]:
        x = np.concatenate([np.zeros(N // 2), a / 32768, np.zeros(N)])
        cols = np.array([np.abs(np.fft.rfft(x[i:i + N] * np.hanning(N)))[:H] for i in range(0, len(a), HOP)])
        db = 20 * np.log10(cols / (N / 4) + 1e-9)
        im = Image.fromarray((np.clip((db + 70) / 70, 0, 1).T[::-1] * 255).astype(np.uint8))
        tiles.append((name, im.resize((im.width * 4, H), Image.NEAREST)))
    img = Image.new("L", (sum(t.width + 10 for _, t in tiles) + 34, H + 24), 40); d = ImageDraw.Draw(img); x = 34
    for k in (0, 1, 3, 5, 8, 10): d.text((2, 18 + H - 1 - int(k * 1000 / SR * N) - 5), f"{k}k", fill=200)
    for name, t in tiles:
        d.text((x, 4), name, fill=255); img.paste(t, (x, 18)); x += t.width + 10
    img.save(R / f"spec_{kit}.png")

for kit in KITS:
    with wave.open(str(R / f"demo_{kit}_{GROOVES[kit][0]}bpm.wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(np.round(groove(kit)).astype("<i2").tobytes())
    spectrogram(kit)
