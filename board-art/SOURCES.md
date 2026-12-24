# FM-1 board art: what is real

The drawing shows the FRONT of the FM-1 main board, silkscreened `DX7 MB V07`, in the area behind the screen. It is a real board, drawn from teardown photos. The rear edge (USB-C) is at the top, as the player sees it. 1440 drawing units = about 40 mm.

## How the area was found
Photo D shows the board through a screen opening with the LCD lifted out. Eight features matched between photos D and A give the visible square: left of the shield outline to the second jack, and the USB-C pins down to the top row of pins on U2/U3. Estimated accuracy is about 1 to 2 mm at the edges. That opening is in a DIY laser-cut faceplate; the factory opening has not been measured.
Positions inside the square were read from photo A (nearly straight-on). Photo C was warped onto it for the parts A hides.

## Photos (viewed for reference, not copied into these files)
- A. First unit, main reference: https://fm1-dev.github.io/wiki/img/teardown/board-detail.jpg
- B. Second unit, shows what the red wire covers in A: https://fm1-dev.github.io/wiki/img/teardown/unit2-detail-a.jpg
- C. Macro, screen cable removed: https://github.com/aroum/fm1-custom-fw/blob/main/photos/photo_01.png (whole front: photo_03.png)
- D. Board through the screen opening: https://github.com/sgmk/FM-1-Parametric-Vintage-Case-for-Lasercutting/blob/HEAD/photos/careful_screen-removal.jpg
- E. Same repo, front with keypads: `photos/fm-1_pcb_with-silicone.jpg`
- Part identities: https://fm1-dev.github.io/wiki/Teardown.html and https://github.com/aroum/fm1-custom-fw/blob/main/REVERSE_ENGINEERING.md

## Parts
"Saw" = seen in the photos. "Identity" = where the part's name comes from. x, y = centre in mm from the top-left of the drawing.

| Ref | Marking drawn | What it is | x, y, size (mm) | Evidence |
|---|---|---|---|---|
| Main chip | JL logo, C188612-11B8 | JieLi AC791N family SoC, 48 contacts, 12 a side | 10.7, 17.6; 6 x 6 | Saw chip, logo, marking and contacts (A, B, C). Digits partly unclear in A. Number varies by unit: C156211..., C188760-11B8. AC7911B and QFN-48 are community identifications, not printed |
| PC1 | OCIC P2362 2619 | Optocoupler, MIDI in | 20.1, 10.9; 4.2 x 4.2 | Saw (A, B, C). Wiki reads the last line as 2819; we read 2619 in C. Date code varies |
| Crystal | 24.000 MHZ | 24 MHz crystal | 19.8, 21.3; 2.3 x 3 | Saw (A, B, C) |
| L2 | 100, upside down | 10 uH inductor | 8.3, 11.1; 3.7 x 3.8 | Saw (A, C) |
| L1 | 4R7 | 4.7 uH inductor, cut by the left edge | 0.7, 34.1 | Saw (A, C) |
| U9 | 344C / LYF1 | 10-pin audio DAC; CS4344 is a community identification | 31.7, 19.6; 2.9 x 2.9 | Saw (A, wiki close-up) |
| U5 | none | 16-contact chip, probably headphone amplifier | 34.9, 12.4; 3 x 3 | Saw part. Function assumed. No readable marking, so left blank |
| U4 | SL5316D / 6252KD, upside down | 10-pin speaker amplifier | 34.8, 32.3; 5 x 3.9 | Saw (A, E) |
| U2, U3 | left blank | 74HC595 shift registers, 16 pins; only the top pins and top of body are in view | 12.7 and 23.1, bottom edge | Saw (C). Marking on U2 only partly legible, so left off |
| J12 | none | 10-way screen connector, latch open | 21, 31.2; 9.5 x 4.8 | Saw (C). Screen cable left out because it belongs to the screen |
| USB-C, two 3.5 mm jacks | none | Rear connectors, cut by the top edge | top | Saw (A, C) |
| Q4, Q2 (A19T) | as shown | 3-pin transistors | 13.2, 6.5 / 9.2, 33.5 | Saw (A, C) |
| U11 | left blank | 5-pin regulator, cut by the corner | bottom left | Saw (C). Function assumed; marking unreadable |
| D54, D57 | none | Glass diode; black diode | 16.6, 5.4 / 30.4, bottom | Saw (A, C) |
| R73, R78 | 680, 01B | Resistors | 12.5, 33.7 / 5.6, 39 | Saw (C) |
| Small resistors, capacitors, ferrites | none | Drawn one for one | throughout | Saw (A, B, C). Black body = resistor, tan or grey = capacitor, by appearance |
| Shield outline, 5 slots | none | Footprint for a metal can that is not fitted | around main chip | Saw (A, B, C) |
| P1, red wire | 天线 ("antenna") | 2.4 GHz antenna wire | from 14.4, 27.8 up | Saw (A). It lies differently in every unit |

## Assumed or simplified
- Fine traces: main bundles follow the photos, but individual routes are simplified. Not a wiring reference.
- Via positions were read by eye; a few may be missing or slightly off.
- Partly hidden items under the red wire (C26, C27, C48 and labels R90, C55) were completed from photo B.
- Label placement at the cut edges, and the letter shapes, are redrawn.
- There is no separate flash chip on the board; the wiki and repo say it is inside the main chip. None is drawn.
- All boards seen are V07. Newer units (logo under the screen, 0xB36014 flash) have not been seen opened.
- Colours: `true` is matched by eye to the photos; `dsb` is the Pocket palette, not real board colours.

## Licence note
The wiki's photos and text are CC BY-SA 4.0. No photo is included here, but the drawing was measured from them, so check credit and share-alike terms before a public release. The licences of photos C, D and E were not checked. The JL mark is JieLi's own logo, drawn because it is on the real chip.
