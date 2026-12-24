// Test 1: recorded sound comes back as it was, the chops land on the hits, short takes and gaps are handled.
import assert from 'node:assert/strict';
import { boot, recorded, decode, beat, HIT, MODE } from './lib.mjs';
const u = await recorded(), [, , n, gaps] = u.words(0);
assert.equal(n, 1034 * 256); assert.equal(gaps, 0);
const y = decode(u.take(), n);
let best = { snr: -99 };
for (let lag = -4; lag <= 4; lag++) { let s = 0, e = 0; for (let i = 100; i < n - 100; i++) { const r = beat(Math.max(0, 2 * i + lag))[0]; s += r * r; e += (r - y[i]) ** 2; } const snr = 10 * Math.log10(s / e); if (snr > best.snr) best = { snr, lag }; }
assert.ok(best.snr > 25, `snr ${best.snr}`);
const c = u.chops(), off = c.map(x => Math.min(...Array.from({ length: 17 }, (_, i) => Math.abs(x - i * HIT / 2))));
assert.ok(c.every((x, i) => !i || x > c[i - 1])); assert.ok(Math.max(...off) <= 256, `chops off by ${off}`);
// key 1..16 plays its chop: sound starts, and ends by itself
u.x.web_keys(1 << 7); let loud = 0; u.run(40, null, o => { for (const v of o) loud = Math.max(loud, Math.abs(v)); }); u.x.web_keys(0); assert.ok(loud > .02);
u.run(400); let rest = 0; u.run(50, null, o => { for (const v of o) rest = Math.max(rest, Math.abs(v)); }); assert.equal(rest, 0);
// a take stopped by hand, steady tone: 16 ordered pieces; and a gap in the input is counted
const s = await boot(); s.cc(1); s.run(5, () => [9000, 9000]); s.run(3); s.run(300, f => { const v = Math.round(9000 * Math.sin(f / 20)); return [v, v]; }); s.cc(1); s.run(4); assert.equal(s.mode(), MODE.IDLE);
const w = s.words(0); assert.ok(w[2] > 30000 && w[2] < 45000, `${w[2]}`); assert.equal(w[3], 3); const d = s.chops(); assert.ok(d.every((x, i) => (!i || x > d[i - 1]) && x < w[2]), `${d}`);
// a scrap of the last sound in a stream's first packet does not start a take; a short hit right behind it does, whole
const g = await boot(); g.cc(1); g.run(5); g.run(40, f => f < 49 ? [9000, 9000] : [0, 0]); assert.equal(g.mode(), MODE.ARMED, 'old sound started a take');
g.run(5); g.run(400, f => f >= 60 && f < 260 ? [9000, 9000] : [0, 0]); assert.equal(g.mode(), MODE.RECORDING, 'a hit at the start was missed'); g.cc(1); g.run(4);
const first = decode(g.take(), 256), from = first.findIndex(v => Math.abs(v) > 5); assert.ok(from >= 29 && from <= 32, `the hit starts at ${from}`);
console.log(`PASS record: 12.0 s, SNR ${best.snr.toFixed(1)} dB, chops within ${(Math.max(...off) / 22.05).toFixed(1)} ms of the hits, gaps counted`);
