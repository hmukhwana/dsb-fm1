# DSB FM-1

Beat machine firmware for the M-VAVE FM-1: sampling, chops, a step sequencer, effects, and tempo sync with HS-DSB on the Akai MPC Sample. This is the complete source of the **1.0.1 Beta** release.

- Install it from a browser: https://hsdsb.app/fm1/install
- Guide: https://hsdsb.app/fm1/guide

## Build

Needs Docker, Python 3 and git.

```sh
sh setup.sh        # unpacks the base (foma) into beat/base
sh beat/build.sh   # writes beat/base/build/dsb-fm-1.0.1-beta.fwsc and the emulator
```

The build is reproducible. Tag `v1.0.1-beta` gives a package with SHA-256
`24ed4ec5bd707ccb7dbe0702488a0ca87abfc34be54bc15d6eaa5e525588617b`, the same file the installer page serves.

1.0.1 Beta is 1.0 Beta with its own identity, `FM-1_18716`. 1.0 Beta answered as `FM-1_970`, which another firmware already uses. Tag `v1.0-beta` still builds that release (`f407bc90...`).

Tests on the emulator: `node beat/tests/beat.mjs` (and the other `beat/tests/*.mjs`). `beat/tests/hardware.py` drives a real FM-1 over USB.

## What is where

- `beat/src/` the firmware. `beat/patch.py` puts it onto the base and makes a few changes there.
- `foma/` the exact base it is built on, [foma](https://github.com/konsumer/foma) at 885100f, as a git bundle.
- `beat/src/kit.h` and `beat/src/art.h` are made by `beat/assets.py` from files that are not all in this repository (the DSB logo master and four drum recordings). The generated files are here, so the build does not need them.
- `kits/` makes the synthesised drum kits. `board-art/` is the picture behind the start screen and how it was drawn.

## Other firmwares and your saved work

DSB FM-1 cannot read projects or samples saved by other FM-1 firmwares, and saving a beat writes over the area they use. Back up your FM-1 before installing.

## Licence

GPL-3.0-only. See `LICENSE` and `NOTICE.md`. No warranty: installing firmware can leave a device unusable.

"DSB" and the DSB logo are marks of Henry Skillz. The licence covers the code, not the use of those marks. "M-VAVE" and "FM-1" belong to their owners. This project is not made or endorsed by them.
