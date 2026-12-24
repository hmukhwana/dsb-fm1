# Notice

DSB FM-1 firmware. Copyright (C) 2026 Henry Skillz. Licence: GPL-3.0-only (`LICENSE`).
Whoever gets a firmware built from this gets its source too: this repository is that source.

## Built on

- **foma** (https://github.com/konsumer/foma, commit 885100f, GPL-3.0-only), in `foma/`. Its own `LICENSING.md`, unpacked to `beat/base/LICENSING.md`, lists every part and author: Felucca (Leo Kuroshita, Hügelton Instruments), SLOOP (isod89), Dinghy (zvenson), X0X and fm1-base (Charles Vestal), Optimist's BLE stack (Henri David), felucca-bsp (MPL-2.0 parts used under GPL-3.0).
- `beat/patch.py` changes files of that base at build time. The changes are GPL-3.0-only.

## Third-party material inside the firmware package

| What | Licence | Where |
| --- | --- | --- |
| Terminus font (ter-u16n) | SIL OFL 1.1 | `LICENSES/Terminus-OFL-1.1.txt` |
| `uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin` from JieLi's AC79NN SDK V1.2.1 | Apache-2.0 | `LICENSES/Apache-2.0.txt`, https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK |
| Radio tables and calibration (`ble_rf_tables_v15.h`, `fm1_rf_cal.h`) | Apache-2.0 | as above; headers say where they come from |
| TR-808 kick, snare, hat and bell recordings by Michael Fischer | CC0 | in `beat/src/kit.h` |

Every other drum sound is synthesised by `beat/assets.py` and `kits/kits.py`.

## Board picture

`board-art/fm1-board-dsb-red-glass.png` (and its copy in `beat/src/art.h`) is a drawing of the FM-1's main board, made for this project and rendered with an image generator. No photo is included. Positions were measured from teardown photos, credited here with thanks:

- FM-1 dev wiki (https://fm1-dev.github.io/wiki/Teardown.html), CC BY-SA 4.0
- sgmk, FM-1 Parametric Vintage Case (https://github.com/sgmk/FM-1-Parametric-Vintage-Case-for-Lasercutting), CC BY-SA 4.0
- aroum, fm1-custom-fw (https://github.com/aroum/fm1-custom-fw)

`board-art/SOURCES.md` says what was seen in which photo. The picture may be reused under CC BY-SA 4.0.

## Names

"DSB" and the DSB logo are marks of Henry Skillz and are not licensed by the GPL. "M-VAVE" and "FM-1" belong to their owners; "Felucca" and "Hügelton Instruments" to Hügelton Instruments. This project is not made or endorsed by them.
