// Test: what the guide found. A take too short keeps the one before; ALGORITHM turns nothing a screen does not show; REC ends pattern recording on the chop screen.
import assert from 'node:assert/strict';
import { boot, recorded, hands, MODE, WHITE as W } from './lib.mjs';
const lit = u => { u.run(60); const l = u.x.web_led_keys(); return [...Array(27).keys()].filter(k => l >>> k & 1); };
const u = await recorded(), was = u.take(), chops = u.chops();
u.cc(1); u.run(5, () => [0, 0]); u.run(12, () => [9000, 9000]); assert.equal(u.mode(), MODE.RECORDING); u.cc(1); u.run(6);
assert.equal(u.mode(), MODE.IDLE); assert.equal(u.words(0)[2], 1034 * 256, 'the old take is whole'); assert.deepEqual(u.take(), was); assert.deepEqual(u.chops(), chops);
const e = await boot(); e.cc(1); e.run(5, () => [0, 0]); e.run(12, () => [9000, 9000]); e.cc(1); e.run(6); assert.equal(e.words(0)[2], 0, 'no take before: none after');
const b = await boot(), h = hands(b);
for (const way of [['HOME'], ['GLO'], ['GLO', 'GLO'], ['FX'], ['SEQ', 'SEQ']]) { h.btn('HOME'); h.btn('ENV'); h.btn('HOME'); way.forEach(x => h.btn(x)); h.knob(1, 3); h.btn('HOME'); h.btn('ENV'); assert.deepEqual(lit(b), [W[0]], `ALGORITHM turned the pad on ${way}`); }
h.knob(1, 3); assert.deepEqual(lit(b), [W[3]], 'ALGORITHM still picks the pad on KIT'); 
const rec = () => b.words(2)[7] >>> 16 & 255;
h.btn('HOME'); h.btn('REC'); b.run(20); assert.equal(rec(), 1); h.btn('EDIT'); h.btn('REC'); b.run(20); assert.equal(rec(), 0, 'REC on the chop screen ends pattern recording');
console.log('PASS fixes: short take keeps the old one, ALGORITHM only where shown, REC ends recording on CHOP');
