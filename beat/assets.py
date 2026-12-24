#!/usr/bin/env python3
"""Writes src/art.h (approved board art, official DSB logo) and src/kit.h (drums). Run after changing either."""
import pathlib, re
import numpy as np
from PIL import Image
R = pathlib.Path(__file__).resolve().parent; H = pathlib.Path.home()
def c565(im): a = np.asarray(im.convert("RGB")).astype(int); return ((a[..., 0] >> 3) << 11 | (a[..., 1] >> 2) << 5 | a[..., 2] >> 3).ravel()
def arr(name, v, t): return f"static const {t} {name}[{len(v)}] = {{" + ",".join(map(str, v)) + "};\n"
board = Image.open(R.parent / "board-art/fm1-board-dsb-red-glass.png").convert("RGB").resize((240, 240), Image.LANCZOS)
logo = Image.open(H / "open-design/.od/projects/d604f1f1-2ad9-46d7-a089-28ec84f8630a/DSB-Official-Branding/Variations-16-Pads/Pad-colors/Matching-height-White-DSB-Red-pads.png").convert("RGBA")
logo = logo.crop(logo.getbbox()); logo = logo.resize((round(logo.width * 16 / logo.height), 16), Image.LANCZOS)
bar = Image.new("RGBA", logo.size, (0x1C, 0x14, 0x18, 255)); bar.alpha_composite(logo)
(R / "src/art.h").write_text("/* Made by assets.py: the approved FM-1 board art and the official DSB 16-pad logo. */\n" + arr("ART_BOARD", c565(board), "uint16_t")
    + f"#define LOGO_W {logo.width}\n#define LOGO_H 16\n" + arr("ART_LOGO", c565(bar), "uint16_t"))
# four recordings of a TR-808 by Michael Fischer (CC0), as already used in DSB for FM-1 0.3; four sounds made here
src = (H / "Projects/mpc-sample/mod-kit-neutral-build/fm1/firmware/src/drum_kit.h").read_text()
def old(n): return np.array([int(x) for x in re.search(r"drum_" + n + r"\[\] = \{(.*?)\}", src, re.S).group(1).replace("\n", " ").split(",") if x.strip()], float)
rng = np.random.default_rng(88); SR = 22050
def band(n, lo, hi):
    f = np.fft.rfft(rng.standard_normal(n)); q = np.fft.rfftfreq(n, 1 / SR); f *= (1 / (1 + (lo / np.maximum(q, 1)) ** 6)) * (1 / (1 + (q / hi) ** 6)); x = np.fft.irfft(f, n); return x / np.abs(x).max()
def fin(x, peak): x = x / np.abs(x).max() * peak; k = 200; x[-k:] *= np.linspace(1, 0, k); return x
def t(s): return np.arange(int(s * SR)) / SR
T = t(.42); metal = sum(np.sign(np.sin(2 * np.pi * f * T)) for f in (2050, 3040, 3690, 5220, 5400, 8000)); f = np.fft.rfft(metal); q = np.fft.rfftfreq(len(T), 1 / SR); f *= 1 / (1 + (6500 / np.maximum(q, 1)) ** 6); opn = (np.fft.irfft(f, len(T)) + 3 * band(len(T), 7000, 10500)) * np.exp(-T / .13)
T = t(.26); e = sum(np.where(T >= d, np.exp(-(T - d) / .006), 0) for d in (0, .011, .022)) + np.where(T >= .031, np.exp(-(T - .031) / .055), 0); clap = band(len(T), 900, 3200) * e
T = t(.05); rim = (np.sin(2 * np.pi * 1700 * T) + .7 * np.sin(2 * np.pi * 480 * T)) * np.exp(-T / .008) + .3 * band(len(T), 2000, 8000) * np.exp(-T / .002)
T = t(.11); shk = band(len(T), 5000, 10000) * np.minimum(T / .018, 1) * np.exp(-np.maximum(T - .018, 0) / .022)
kit = [("KICK", old("kick"), 1), ("SNARE", old("snare"), 2), ("HAT", old("hat"), 2), ("OPEN", fin(opn, 15000), 1), ("CLAP", fin(clap, 24000), 1), ("RIM", fin(rim, 22000), 1), ("BELL", old("cowbell"), 1), ("SHAKER", fin(shk, 13000), 1)]
import sys; sys.path.insert(0, str(R.parent / "kits")); import kits as K
KITS = {"808": kit, **K.KITS}
out = "/* Made by assets.py. 808 KICK SNARE HAT BELL: TR-808 recordings by Michael Fischer, CC0. Every other sound is synthesised for DSB. */\n#define KITS %du\n" % len(KITS)
for j, k in enumerate(KITS.values()):
    assert len(k) == 8
    for i, (n, x, _) in enumerate(k): out += arr(f"KIT_{j}_{i}", np.round(x).clip(-32767, 32767).astype(int), "int16_t")
out += "static const struct { const int16_t *s; uint32_t n; uint8_t step; } KIT[KITS][8] = {" + ",".join("{" + ",".join(f"{{KIT_{j}_{i},{len(x)}u,{st}}}" for i, (n, x, st) in enumerate(k)) + "}" for j, k in enumerate(KITS.values())) + "}; /* step 1: 22 kHz, 2: 44 kHz */\n"
out += "static const char *const KIT_NAME[KITS][8] = {" + ",".join("{" + ",".join(f'"{n}"' for n, *_ in k) + "}" for k in KITS.values()) + "};\n"
out += "static const char *const KIT_TITLE[KITS] = {" + ",".join(f'"{n}"' for n in KITS) + "};\n"
(R / "src/kit.h").write_text(out); print("kits", {n: sum(len(x) for _, x, _ in k) * 2 for n, k in KITS.items()}, "logo", logo.size)
