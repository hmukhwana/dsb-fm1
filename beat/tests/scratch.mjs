// The sixteen scratches: the needle goes where it should (checked against a second model), on the beat, recorded, saved, silent after.
import assert from 'node:assert/strict';
import { boot, recorded, decode, project, hands, WHITE, MODE } from './lib.mjs';
const K = { ALGO: 1, K1: 2, K2: 3, K3: 4, K4: 5 }, listen = (u, n) => { const o = []; u.run(n, null, x => o.push(...x)); return Float32Array.from(o); };
const peak = a => a.reduce((m, v) => Math.max(m, Math.abs(v)), 0), now = u => u.words(2)[7] >> 8 & 255, to = (u, s) => { while (now(u) !== s) u.run(1); };
let s = 5; const rnd = () => (s = Math.imul(s, 1103515245) + 12345 | 0) >> 16; let y = 0, y2 = 0; // soft noise: every place in the take sounds different, so a wrong place cannot match
const noise = () => { y += (rnd() / 2.2 - y) * .12; y2 += (y - y2) * .12; const v = Math.round(y2 * 2); return [v, v]; };
const u = await recorded(null, noise), h = hands(u); while (u.words(60)[1] >> 16 & 255) u.run(1);
const T = decode(u.take(), 264704), start = c => project(u).chop[c].start; h.btn('FX'); h.btn('FX'); h.knob(K.K1, 4);
const bpm = project(u).bpm, unit = Math.floor(82688 / bpm), base = Math.floor(661765 / bpm), home = start(4);
const corr = (a, b) => { let x = 0, p = 0, q = 0; for (let i = 0; i < a.length; i++) x += a[i] * b[i], p += a[i] ** 2, q += b[i] ** 2; return x / Math.sqrt(p * q); };
// expected sound, written from the turntable, not from scratch.c: [[quarter steps, distance, even?], ...], fader open
const model = (len, units, strokes, from) => { const o = new Float32Array(len); let t0 = 0, pos = from; for (const [t, d, even] of strokes) { const n = len * t / units; for (let i = 0; i < n && t0 + i < len; i++) { const e = even ? i / n : (i / n) ** 2 * (3 - 2 * i / n), p = pos + d * unit * e, k = Math.floor(p), v = Math.abs(even ? d * unit / n : d * unit * 6 * (i / n) * (1 - i / n) / n);
  if (k >= 0 && k + 1 < T.length) o[Math.floor(t0 + i)] = (T[k] + (T[k + 1] - T[k]) * (p - k)) * Math.min(1, v * 4); } pos += d * unit; t0 += n; } return o; };
const play = (m, blocks) => { u.x.web_midi_in(0xBF, 104, WHITE[m]); u.x.web_midi_in(0xBF, 104, 64 + WHITE[m]); return listen(u, blocks); };
for (const [m, name, units, st, from] of [[0, 'baby', 16, [[8, 12], [8, -12]], home], [3, 'tear', 16, [[8, 12], [4, -6], [4, -6]], home], [9, 'drag', 32, [[16, 14], [16, -14]], home], [13, 'backspin', 24, [[24, -60]], Math.max(home, 60 * unit)], [14, 'drop', 32, [[2, 6], [2, -6], [28, 28, 1]], home]]) {
  const len = units / 4 * base, want = model(len, units, st, from), got = play(m, Math.ceil(len / 256) + 4); let best = 0; for (let lag = 0; lag < 600; lag++) best = Math.max(best, corr(want, got.subarray(lag, lag + len)));
  console.log(name.padEnd(9), 'matches the model', best.toFixed(3)); assert.ok(best > .9, name); u.run(400); assert.equal(peak(listen(u, 20)), 0, `${name} hangs`);
}
{ // all sixteen sound, none clips, each is different; forward is silent on the way back, the crab has its gaps
  const all = []; for (let m = 0; m < 16; m++) { const a = play(m, 330); assert.ok(peak(a) > .02 && peak(a) < 1, `move ${m}: ${peak(a)}`); all.push(a); u.run(400); }
  for (let i = 0; i < 16; i++) for (let j = 0; j < i; j++) assert.ok(corr(all[i], all[j]) < .995, `${i} and ${j} are the same`);
  const half = 2 * base; assert.ok(peak(all[1].subarray(half + 1200, 2 * half - 600)) < .002, 'forward sounds on the way back'); assert.ok(peak(all[1].subarray(1000, half)) > .02); assert.ok(peak(all[2].subarray(300, half - 600)) < .002, 'back sounds on the way out');
  // jumps: no sample step larger than the take's own at the fastest stroke, so the fader does not click
  let own = 0; for (let i = 8; i < T.length; i++) own = Math.max(own, Math.abs(T[i] - T[i - 2]));
  for (const [i, a] of all.entries()) { let j = 0; for (let k = 1; k < a.length; k++) j = Math.max(j, Math.abs(a[k] - a[k - 1])); assert.ok(j < own / 32768 * 2, `move ${i} clicks: ${j} against ${own / 32768}`); }
}
{ // held while recording: it goes round on the grid whatever the moment it was pressed; the steps hold it; it plays back; undo; Steps shows and enters it
  h.btn('GLO'); h.btn('GLO'); h.down(WHITE[1]); u.run(200); h.up(WHITE[1]); h.btn('EDIT'); h.btn('FX'); h.btn('FX'); h.btn('REC'); to(u, 3); u.run(9); u.x.web_midi_in(0xBF, 104, WHITE[0]); to(u, 17); u.x.web_midi_in(0xBF, 104, 64 + WHITE[0]); to(u, 24); h.btn('REC');
  const at = () => [...project(u).cut.entries()].filter(x => x[1]); console.log('steps', at().join(' ')); assert.deepEqual(at(), [[3, 17], [7, 17], [11, 17], [15, 17]]);
  to(u, 2); const a = listen(u, 60); assert.ok(peak(a) > .01, 'not played back'); h.btn('PLAY'); u.run(400); assert.equal(peak(listen(u, 20)), 0);
  h.btn('SEQ'); h.tap(WHITE[0]); assert.equal(project(u).cut[0], 17); h.knob(K.ALGO, 1); h.tap(WHITE[1]); assert.ok(project(u).cut[1] <= 16 && project(u).cut[1]);
}
{ // the grid: from any press, the second time round begins on a step, within 2 frames... heard as the gap where the needle stands still
  for (const wait of [1, 7, 13, 22]) { h.btn('GLO'); h.btn('GLO'); h.down(WHITE[1]); u.run(200); h.up(WHITE[1]); h.btn('EDIT'); h.btn('FX'); h.btn('FX'); h.btn('REC'); to(u, 5); u.run(wait); u.x.web_midi_in(0xBF, 104, WHITE[10]); u.run(200); u.x.web_midi_in(0xBF, 104, 64 + WHITE[10]); u.run(60);
    const c = [...project(u).cut.entries()].filter(x => x[1]).map(x => x[0]); h.btn('REC'); h.btn('PLAY'); assert.ok(c.length > 2 && c.every(x => x % 2 === c[0] % 2), `${wait}: ${c}`); u.run(300); }
}
{ // speed, reach and chop are saved; no sample: it says so and stays silent; an old beat opens with them set
  h.knob(K.K2, 4); h.knob(K.K3, 1); h.btn('SAVE'); u.until(MODE.IDLE); u.run(4); const v = await boot(u.store().slice()); assert.deepEqual(project(v).raw, project(u).raw);
  const w = await boot(), g = hands(w); g.btn('FX'); g.btn('FX'); w.x.web_midi_in(0xBF, 104, WHITE[0]); assert.equal(peak(listen(w, 100)), 0);
}
{ // cut off by another move, and round and round at full speed: no click; held with loose feel it keeps going; repeats light SAVE
  const v = await recorded(null, noise), g = hands(v); while (v.words(60)[1] >> 16 & 255) v.run(1); g.btn('FX'); g.btn('FX'); g.knob(K.K1, 4); const TT = decode(v.take(), 264704); let own = 0; for (let i = 8; i < TT.length; i++) own = Math.max(own, Math.abs(TT[i] - TT[i - 2])); own /= 32768;
  const jump = a => { let j = 0; for (let k = 1; k < a.length; k++) j = Math.max(j, Math.abs(a[k] - a[k - 1])); return j; };
  for (let k = 0; k < 24; k++) { v.x.web_midi_in(0xBF, 104, WHITE[k % 2 ? 0 : 14]); assert.ok(jump(listen(v, 9 + k)) < own * 2, `cut ${k}`); } v.x.web_midi_in(0xBF, 104, WHITE[14]); assert.ok(jump(listen(v, 1200)) < own * 2, 'drop loops'); v.x.web_midi_in(0xBF, 104, 64 + WHITE[14]); v.run(500);
  g.btn('LFO'); g.knob(K.K4, 100); g.btn('SEQ'); g.btn('EDIT'); g.btn('SEQ'); for (let i = 0; i < 16; i += 2) g.tap(WHITE[i]); g.btn('SAVE'); v.until(MODE.IDLE); v.run(4); g.btn('FX'); g.btn('FX'); g.btn('PLAY');
  for (let k = 0; k < 12; k++) { v.run(37 + k); v.x.web_midi_in(0xBF, 104, WHITE[11]); v.run(260); const a = listen(v, 20); assert.ok(peak(a) > .004, `held ${k} went quiet`); if (k === 11) { assert.equal(v.words(2)[7] >>> 24, 0); g.btn('REC'); v.run(200); assert.equal(v.words(2)[7] >>> 24, 1); } v.x.web_midi_in(0xBF, 104, 64 + WHITE[11]); }
}
console.log('PASS scratch: 5 moves match a second model of the turntable, 16 sound and differ, no clicks, on the grid, recorded, played back, saved');
