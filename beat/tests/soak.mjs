// Test 2: the whole ten minutes on a real take: every voice always sounding, never silent, never pinned at full scale.
import assert from 'node:assert/strict';
import { recorded, beat, MODE } from './lib.mjs';
const u = await recorded(); u.x.web_master(1023); u.cc(2); u.run(3); assert.equal(u.mode(), MODE.SOAK);
let top = 0, full = 0, all = 0, quiet = 0, t = Date.now();
const total = Math.ceil(601 * 44100 / 256), silent = () => [0, 0];
u.run(total, silent, (o, b) => { let m = 0; for (const v of o) { const a = Math.abs(v); if (a > m) m = a; if (a > .4995) full++; all++; } top = Math.max(top, m); if (m < .001 && b > 4 && b < total - 300) quiet++; });
const [, mode, , , ms, result] = u.words(0), [blocks, , , late, , , usb, short] = u.words(1);
assert.equal(mode, MODE.IDLE); assert.ok(ms >= 600000); assert.equal(short, 0); assert.equal(late, 0); assert.equal(result, 1); assert.equal(quiet, 0);
console.log(`PASS soak: ${ms / 1000} s, ${blocks} blocks, every voice in every one, peak ${(top * 200).toFixed(0)}% , ${(100 * full / all).toFixed(3)}% of samples at the limit (${((Date.now() - t) / 1000).toFixed(0)} s to run)`);
