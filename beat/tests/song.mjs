// Patterns A to D, the song, undo and redo, and their save.
import assert from 'node:assert/strict';
import { boot, recorded, project, hands, WHITE, MODE } from './lib.mjs';
const K = { ALGO: 1, K1: 2, K2: 3, K3: 4, K4: 5, PRESETS: 6 };
const st = u => { const w = u.words(60); return { pat: w[0] & 255, next: w[0] >> 8 & 255, at: w[0] >> 16 & 255, undo: w[1] & 255, redo: w[1] >> 8 & 255 }; };
const steps = (u, i) => { // the bytes of a pattern
  if (!i) return Buffer.from(project(u).raw.slice(31, 31 + 1088));
  const b = []; for (let k = 64; k < 64 + 102; k++) for (const w of u.words(k)) b.push(w & 255, w >> 8 & 255, w >> 16 & 255, w >>> 24);
  return Buffer.from(b.slice((i - 1) * 1088, i * 1088));
};
const now = u => u.words(2)[7] >> 8 & 255, playing = u => u.words(2)[7] & 1;
const tool = (u, h, k) => { h.btn('GLO'); h.btn('GLO'); h.down(WHITE[k]); u.run(200); h.up(WHITE[k]); h.btn('HOME'); };
const fresh = async () => { const u = await boot(), h = hands(u); return [u, h]; };
{ // the offsets this file reads are right: pattern A's kick is its first 64 bytes
  const [u] = await fresh(); assert.deepEqual([...steps(u, 0).subarray(0, 64)], [...project(u).drum[0]]); assert.ok(steps(u, 1).every(v => !v));
}
{ // copy to B, change B only; while playing the change waits for the end of the pattern and loses no time
  const [u, h] = await fresh(), a = steps(u, 0); tool(u, h, 4); assert.equal(st(u).pat, 1); assert.ok(steps(u, 1).equals(a));
  h.btn('SEQ'); h.tap(WHITE[1]); assert.ok(!steps(u, 1).equals(a)); assert.ok(steps(u, 0).equals(a)); h.btn('HOME'); h.knob(K.K3, -1); // B: 1 bar, A: 2
  h.knob(K.PRESETS, -1); assert.equal(st(u).pat, 0); h.btn('PLAY'); while (now(u) !== 5) u.run(1); h.knob(K.PRESETS, 1); assert.deepEqual([st(u).pat, st(u).next], [0, 1]);
  const seen = []; let last = -1, n = 0; while (seen.length < 60) { u.run(1); if (++n > 20000) throw Error('stuck'); if (now(u) !== last) seen.push([st(u).pat, last = now(u)]); }
  const i = seen.findIndex(x => x[0] === 1); assert.deepEqual(seen[i - 1], [0, 31]); assert.deepEqual(seen.slice(i, i + 17).map(x => x[1]), [...Array(16).keys(), 0]); assert.ok(seen.slice(i).every(x => x[0] === 1));
}
{ // a song: A x2, B x1, C x1 with C empty, then stop; then looping
  const [u, h] = await fresh(); tool(u, h, 4); h.knob(K.PRESETS, -1); h.btn('SEQ'); h.btn('SEQ');
  h.knob(K.K1, 1); h.knob(K.K2, 1); h.tap(WHITE[1]); h.knob(K.K1, 1); h.knob(K.K1, 1); h.tap(WHITE[9]); h.knob(K.K1, 1); h.knob(K.K1, 1); h.knob(K.K1, 1); h.knob(K.K3, 1); h.knob(K.K4, 1);
  const order = () => { const o = []; let last = 99; for (let i = 0; i < 9000 && playing(u); i++) { u.run(1); const s = now(u); if (playing(u) && s < last) o.push('ABCD'[st(u).pat]); last = s; } return o.join(''); };
  h.btn('PLAY'); u.run(1); assert.equal(order(), 'AABC'); assert.equal(playing(u), 0);
  h.knob(K.K4, -1); h.btn('PLAY'); assert.equal(order().slice(0, 9), 'AABCAABCA'); h.btn('PLAY');
  // the middle of a song cannot be emptied, the end can
  h.tap(WHITE[0]); h.knob(K.K1, -4); h.btn('PLAY'); assert.equal(order().slice(0, 4), 'AABC'); h.btn('PLAY'); h.tap(WHITE[2]); for (let i = 0; i < 5; i++) h.knob(K.K1, -1); h.btn('PLAY'); assert.equal(order().slice(0, 6), 'AABAAB'); h.btn('PLAY');
}
{ // undo and redo: each edit comes back exactly, in any pattern, bars too; a new edit ends redo
  const [u, h] = await fresh(), all = () => [0, 1, 2, 3].map(i => steps(u, i).toString('hex')).join() + project(u).bars, was = [all()];
  const step = () => { const s = all(); assert.notEqual(s, was.at(-1), `edit ${was.length} changed nothing`); was.push(s); };
  h.btn('SEQ'); h.tap(WHITE[1]); step(); h.tap(WHITE[0]); step(); h.down(WHITE[10]); h.knob(K.K2, -5); h.up(WHITE[10]); step(); h.btn('HOME'); h.knob(K.K3, 1); step(); tool(u, h, 4); step(); h.btn('SEQ'); h.tap(WHITE[3]); step(); tool(u, h, 1); step();
  assert.equal(st(u).undo, 7); h.btn('GLO'); h.btn('GLO');
  for (let i = was.length - 1; i-- > 0;) { h.knob(K.K3, -1); assert.equal(all(), was[i], `undo to ${i}`); } h.knob(K.K3, -1); assert.equal(all(), was[0]);
  for (let i = 1; i < was.length; i++) { h.knob(K.K3, 1); assert.equal(all(), was[i], `redo to ${i}`); } assert.equal(st(u).redo, 0);
  h.knob(K.K3, -1); h.knob(K.K3, -1); h.btn('SEQ'); h.tap(WHITE[5]); assert.equal(st(u).redo, 0);
  // more edits than it keeps: the last eight come back
  const s = []; for (let i = 0; i < 12; i++) { s.push(all()); h.tap(WHITE[i]); } h.btn('GLO'); h.btn('GLO'); for (let i = 0; i < 12; i++) h.knob(K.K3, -1); assert.equal(all(), s[4]);
  // the real buttons: hold HOME, press OCT-
  h.btn('SEQ'); const before = all(); h.tap(WHITE[7]); assert.notEqual(all(), before); u.x.web_buttons(1 << 8); u.run(4); u.x.web_buttons(1 << 8 | 1); u.run(4); u.x.web_buttons(0); u.run(4); assert.equal(all(), before);
}
{ // a take is undone one time round at a time, with a hit played just before the turn in the right one
  const [u, h] = await fresh(); tool(u, h, 1); h.knob(K.K3, -1); const to = s => { while (now(u) !== s) u.run(1); }, kick = () => [...project(u).drum[0].entries()].filter(x => x[1]).map(x => x[0]).join();
  const n = st(u).undo; h.btn('REC'); to(4); h.tap(WHITE[0]); to(8); h.tap(WHITE[0]); to(15); u.run(18); h.tap(WHITE[0]); to(6); h.tap(WHITE[0]); assert.equal(kick(), '0,4,6,8'); h.btn('REC'); h.btn('PLAY'); assert.equal(st(u).undo, n + 2);
  h.btn('GLO'); h.btn('GLO'); h.knob(K.K3, -1); assert.equal(kick(), '4,8'); h.knob(K.K3, -1); assert.equal(kick(), ''); h.knob(K.K3, 1); h.knob(K.K3, 1); assert.equal(kick(), '0,4,6,8');
}
{ // the key moves every pattern and what undo holds: there and back is the same
  const [u, h] = await fresh(); tool(u, h, 4); const a = steps(u, 0), b = steps(u, 1); h.knob(K.K4, 2); assert.ok(!steps(u, 0).equals(a) && !steps(u, 1).equals(b)); assert.ok(steps(u, 0).equals(steps(u, 1)));
  const moved = steps(u, 1); tool(u, h, 1); h.btn('GLO'); h.btn('GLO'); h.btn('GLO'); h.btn('HOME'); h.knob(K.K4, 1); h.btn('GLO'); h.btn('GLO'); h.knob(K.K3, -1); h.btn('HOME'); h.knob(K.K4, -1); assert.ok(steps(u, 1).equals(moved)); h.knob(K.K4, -2); assert.ok(steps(u, 1).equals(b));
}
{ // saved and opened: all four patterns and the song. Damage in B to D brings the older beat back
  const [u, h] = await fresh(); h.btn('SAVE'); u.until(MODE.IDLE); u.run(4); tool(u, h, 4); tool(u, h, 4); h.btn('SEQ'); h.btn('SEQ'); h.knob(K.K1, 1); h.knob(K.K3, 1); h.btn('SAVE'); u.until(MODE.IDLE); u.run(4); assert.equal(u.words(0)[6], 1);
  const f = u.store().slice(), v = await boot(f); for (let i = 0; i < 4; i++) assert.ok(steps(v, i).equals(steps(u, i)), `pattern ${i}`); assert.deepEqual(project(v).raw, project(u).raw); assert.equal(st(v).pat, 0);
  const slot = u.words(2)[3], bad = f.slice(); bad[(slot * 36 + 35) * 4096 + 5] ^= 1; const w = await boot(bad); assert.equal(w.words(0)[7], 1); assert.equal(w.words(2)[3], slot ^ 1); assert.ok(steps(w, 1).every(x => !x));
}
{ // recording across a change: the early downbeat belongs to the pattern coming in, is heard once, and each pattern undoes by itself
  const [u, h] = await fresh(); tool(u, h, 1); h.knob(K.K3, -1); const to = s => { while (now(u) !== s) u.run(1); }, kicks = i => [...steps(u, i).subarray(0, 64).entries()].filter(x => x[1]).map(x => x[0]).join(), n = st(u).undo;
  h.btn('REC'); to(4); h.tap(WHITE[0]); h.knob(K.PRESETS, 1); to(15); u.run(18); h.tap(WHITE[0]); to(6); assert.equal(st(u).pat, 1); h.tap(WHITE[0]); assert.deepEqual([kicks(0), kicks(1)], ['4', '0,6']); assert.equal(st(u).undo, n + 2);
  // a bass note tapped just ahead of the turn is one step long, in the pattern coming in
  h.btn('SEL'); h.btn('SEL'); h.knob(K.PRESETS, 1); to(31); u.run(18); h.tap(WHITE[4]); to(3); const c = steps(u, 2); assert.ok(c[640]); assert.equal(c[704], 1); assert.ok(!steps(u, 1)[640]);
  // undo while it records, then play on: the new note is kept, and redo of the old one is over
  h.btn('GLO'); h.btn('GLO'); h.knob(K.K3, -1); assert.ok(!steps(u, 2)[640]); h.btn('ENV'); to(8); h.tap(WHITE[2]); assert.equal(st(u).redo, 0); assert.ok(steps(u, 2)[640 + 8]);
  h.btn('PLAY'); assert.deepEqual([st(u).at, st(u).next], [255, st(u).pat]);
}
{ // stopped with a change still waiting: what the panel shows is what plays
  const [u, h] = await fresh(); h.btn('PLAY'); u.run(40); h.knob(K.PRESETS, 2); assert.notEqual(st(u).next, 0); h.btn('PLAY'); assert.equal(st(u).next, 0); h.btn('PLAY'); u.run(40); assert.equal(st(u).pat, 0);
}
{ // both saves damaged, reopened: a clean new beat, not half of one
  const u = await recorded(), h = hands(u); h.btn('GLO'); while (u.words(60)[1] >> 16 & 255) u.run(1); h.btn('SAVE'); u.until(MODE.IDLE); u.run(4); h.btn('SAVE'); u.until(MODE.IDLE); u.run(4); tool(u, h, 4); const f = u.store(); for (const s of [0, 1]) f[(s * 36 + 35) * 4096 + 5] ^= 1;
  h.btn('HOME'); tool(u, h, 3); u.until(MODE.IDLE); u.run(4); const c = await boot(); assert.ok(steps(u, 0).equals(steps(c, 0))); assert.ok(steps(u, 1).every(x => !x)); assert.equal(u.words(0)[2], 0);
}
console.log('PASS song: four patterns, a change waits for the end, song order, stop and loop, undo and redo exact, takes undone a round at a time, key moves all, saved');
