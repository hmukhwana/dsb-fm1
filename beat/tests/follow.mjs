// A take with a known key and tempo: heard, followed in every pattern, turned off and back exactly. Noise changes nothing.
import assert from 'node:assert/strict';
import { boot, recorded, project, hands, WHITE, MODE } from './lib.mjs';
export const heardAll = u => { let n = 0; while (u.words(60)[1] >> 16 & 255) { u.run(1); if (++n > 5000) throw Error('listens for ever'); } return n; };
const BPM = 75, BEAT = 44100 * 60 / BPM, CH = [[48, 60, 63, 67], [41, 60, 65, 68], [43, 59, 62, 67], [48, 60, 63, 67]]; // Cm Fm G Cm
const song = f => { const b = Math.floor(f / BEAT), t = f % BEAT, c = CH[(b >> 2) % 4]; let y = 0; for (const n of c) { const w = 2 * Math.PI * 440 * 2 ** ((n - 69) / 12) / 44100; y += Math.sin(w * f) + .4 * Math.sin(2 * w * f); }
  y = y * 1500 * Math.exp(-t / 40000) + 9000 * Math.exp(-t / 1500) * Math.sin(2 * Math.PI * 60 * t / 44100); y = Math.round(y); return [y, y]; };
const u = await boot(), h = hands(u); h.btn('GLO'); h.btn('GLO'); h.down(WHITE[4]); u.run(200); h.up(WHITE[4]); // A copied to B
h.btn('GLO'); h.btn('GLO'); const a = project(u); assert.equal(a.key, 9);
const more = v => { const b = []; for (let k = 64; k < 98; k++) b.push(...v.words(k)); return b.join(); }, mb = more(u);
u.cc(1); u.run(20, () => [0, 0]); u.run(2100, song); assert.equal(u.mode(), 0); const n = heardAll(u);
const p = project(u); console.log('listened', n, 'blocks; key', p.key, 'bpm', p.bpm);
assert.deepEqual([p.key, p.bpm], [0, BPM]); a.bass.forEach((v, i) => assert.equal(p.bass[i], v ? v + 3 : 0)); assert.notEqual(more(u), mb);
h.btn('EDIT'); let q = project(u); assert.deepEqual([q.key, q.bpm], [9, 88]); assert.deepEqual(q.bass, a.bass); assert.deepEqual(q.keys, a.keys); assert.equal(more(u), mb);
h.btn('EDIT'); q = project(u); assert.deepEqual([q.key, q.bpm], [0, BPM]); assert.deepEqual(q.bass, p.bass);
{ // saved, opened: nothing listens again, nothing moves
  h.btn('SAVE'); u.until(MODE.IDLE); u.run(4); const v = await boot(u.store().slice()); u.run(50); assert.equal(heardAll(v), 0); assert.deepEqual(project(v).raw, project(u).raw);
}
{ // SAVE and PLAY while it listens: save says wait, playing goes on, nothing breaks
  const v = await boot(), g = hands(v); v.cc(1); v.run(20, () => [0, 0]); v.run(1950, song); v.cc(1); v.run(4); assert.ok(v.words(60)[1] >> 16 & 255); g.btn('SAVE'); assert.equal(v.mode(), 0); g.btn('PLAY'); heardAll(v); assert.equal(v.words(2)[7] & 1, 1); assert.equal(project(v).key, 0); g.btn('PLAY'); g.btn('SAVE'); assert.equal(v.mode(), MODE.SAVING);
}
{ // noise has no key and no tempo: the beat stays as it was
  let s = 1; const v = await boot(); v.cc(1); v.run(20, () => [0, 0]); v.run(2100, () => { s = Math.imul(s, 1103515245) + 12345 | 0; const y = s >> 18; return [y, y]; }); heardAll(v); const p = project(v); assert.deepEqual([p.key, p.bpm], [9, 88]); assert.deepEqual(p.bass, a.bass);
}
console.log('PASS follow: key and tempo of a known take, every pattern moves, one press back exactly, save, noise changes nothing');
