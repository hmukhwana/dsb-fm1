// WASM=runs/v02/firmware.wasm node tests/old.mjs OUT.bin: a beat made and saved by 0.2, for feel.mjs to open
import { writeFileSync } from 'node:fs'; import { recorded, hands, project, WHITE } from './lib.mjs';
const u = await recorded(), h = hands(u); h.tap(WHITE[3]); h.knob(5, -5); h.btn('SEQ'); h.tap(WHITE[0]); h.tap(WHITE[6]); h.btn('HOME'); h.knob(2, 7); h.btn('SAVE'); u.until(0); u.run(4);
writeFileSync(process.argv[2], Buffer.concat([u.store(), project(u).raw, u.take()])); console.log('saved', u.words(0)[6]);
