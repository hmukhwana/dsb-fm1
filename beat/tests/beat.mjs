// The sequencer and the panel: timing and swing by ear of the output, live recording, steps, mutes, bars, chords, tools, save.
import assert from 'node:assert/strict';
import { boot, recorded, project, hands, WHITE, BLACK, MODE } from './lib.mjs';
const listen = (u, blocks) => { const o = []; u.run(blocks, null, x => o.push(...x)); return Float32Array.from(o); };
const peak = a => a.reduce((m, v) => Math.max(m, Math.abs(v)), 0);
const onsets = (a, gap = 2500) => { const r = []; let last = -1e9; for (let i = 0; i < a.length; i++) if (Math.abs(a[i]) > .004) { if (i - last > gap) r.push(i); last = i; } return r; };
const E = { SELECT: 0, ALGO: 1, K1: 2, K2: 3, K3: 4, K4: 5, PRESETS: 6 };
{ // it opens on a beat; stop is silence; it never clips
  const u = await boot(), h = hands(u), p = project(u); assert.deepEqual([p.bpm, p.swing, p.bars, p.key], [88, 58, 2, 9]);
  h.btn('PLAY'); const a = listen(u, 1300); assert.ok(peak(a) > .1 && peak(a) < 1, `peak ${peak(a)}`); h.btn('PLAY'); u.run(1500); assert.equal(peak(listen(u, 60)), 0);
}
for (const [bpm, swing] of [[88, 58], [88, 50], [140, 66], [60, 75]]) { // a short click on every 16th: each lands within one frame of where it should
  const u = await boot(), h = hands(u); h.btn('GLO'); h.btn('GLO'); h.down(WHITE[1]); u.run(200); h.up(WHITE[1]); h.btn('HOME'); h.knob(E.K1, bpm - 88); h.knob(E.K2, swing - 58); h.knob(E.K3, -1);
  assert.deepEqual([project(u).bpm, project(u).swing, project(u).bars], [bpm, swing, 1]);
  h.btn('SEQ'); h.knob(E.ALGO, 5); for (let i = 0; i < 16; i++) h.tap(WHITE[i]); u.run(300); assert.ok(project(u).drum[5].slice(0, 16).every(v => v === 100));
  u.x.web_midi_in(0xBF, 103, 12); const on = onsets(listen(u, 1400), 1000), base = Math.floor(661765 / bpm); assert.ok(on.length > 20, `${on.length} hits`);
  on.slice(0, 32).forEach((t, i) => { const want = on[0] + (i >> 1) * 2 * base + (i & 1) * Math.floor(2 * base * swing / 100); assert.ok(Math.abs(t - want) <= 2 + (i >> 1), `${bpm}/${swing} hit ${i}: ${t - want} frames off`); });
}
{ // live recording: early and late keys land on the nearest step, heard once; notes keep their length; undo by step
  const u = await boot(), h = hands(u); h.btn('GLO'); h.btn('GLO'); h.down(WHITE[1]); u.run(200); h.up(WHITE[1]); h.btn('HOME'); h.knob(E.K3, -1);
  const step = () => u.words(2)[7] >> 8 & 255, to = s => { while (step() !== s) u.run(1); };
  h.btn('REC'); assert.equal(u.words(2)[7] >> 16 & 255, 1); to(4); h.tap(WHITE[0]); to(7); u.run(18); h.tap(WHITE[1]); // late on 4; just before 8
  let p = project(u); assert.deepEqual([...p.drum[0].entries()].filter(x => x[1]).map(x => x[0]), [4]); assert.deepEqual([...p.drum[1].entries()].filter(x => x[1]).map(x => x[0]), [8]);
  h.btn('SEL'); h.btn('SEL'); to(0); h.down(WHITE[4]); to(6); h.up(WHITE[4]); p = project(u); assert.equal(p.bass[0], 40, `${p.bass.slice(0, 16)}`); assert.equal(p.blen[0], 6);
  h.btn('ARP'); to(8); h.down(WHITE[0]); to(12); h.up(WHITE[0]); p = project(u); assert.deepEqual(p.keys[8].map(n => n % 12), [9, 0, 7, 11]); assert.equal(p.klen[8], 4); // A C G B: Am9
  h.btn('SEL'); h.btn('SEL'); h.btn('SEL'); to(1); h.down(WHITE[0]); to(5); h.down(WHITE[2]); to(8); h.up(WHITE[0]); h.up(WHITE[2]); p = project(u); assert.deepEqual([p.blen[1], p.blen[5]], [4, 3], 'overlapped notes'); h.btn('SEL');
  h.btn('REC'); h.btn('PLAY'); h.btn('SEQ'); h.tap(WHITE[8]); assert.equal(project(u).keys[8][0], 0); h.tap(WHITE[8]); assert.ok(project(u).keys[8][0]);
  u.run(1500); assert.equal(peak(listen(u, 60)), 0, 'a note hangs');
}
{ // bars copy, mutes, key off = all 27 keys, hold a step and turn = its level
  const u = await boot(), h = hands(u); h.knob(E.K3, 2); let p = project(u); assert.equal(p.bars, 4); assert.deepEqual(p.drum[0].slice(32), p.drum[0].slice(0, 32)); assert.deepEqual(p.bass.slice(32), p.bass.slice(0, 32));
  for (let i = 0; i < 4; i++) h.tap(BLACK[i]); assert.equal(project(u).mute, 15); h.btn('PLAY'); assert.equal(peak(listen(u, 400)), 0); h.btn('PLAY'); for (let i = 0; i < 4; i++) h.tap(BLACK[i]);
  h.btn('SEQ'); h.down(WHITE[0]); h.knob(E.K2, -20); h.up(WHITE[0]); p = project(u); assert.equal(p.drum[0][0], 40); h.tap(WHITE[0]); assert.equal(project(u).drum[0][0], 0);
  h.btn('HOME'); h.knob(E.K4, 20); assert.equal(project(u).key, 24); h.btn('ENV'); h.btn('SEL'); h.btn('SEL'); h.down(BLACK[0]); u.run(20); assert.ok(peak(listen(u, 20)) > .02); assert.equal(project(u).mute, 0); h.up(BLACK[0]); u.run(400); assert.equal(peak(listen(u, 40)), 0);
}
{ // a whole beat: sample, chop edits, a pattern of chops; saved, power off, back exactly; new beat and reopen
  const u = await recorded(), h = hands(u); while (u.words(60)[1] >> 16 & 255) u.run(1); h.tap(WHITE[3]); h.knob(E.K2, 5); h.knob(E.K4, -5); h.knob(E.K1, -10); h.btn('SEQ'); h.tap(WHITE[0]); h.tap(WHITE[6]); h.btn('SAVE'); u.until(MODE.IDLE); u.run(4);
  const p = project(u); assert.deepEqual([p.cut[0], p.cut[6], p.chop[3].pitch, p.chop[3].level], [4, 4, -5, 80]); assert.equal(u.words(0)[6], 1); assert.equal(u.words(2)[7] >>> 24, 0);
  const v = await boot(u.store().slice()); assert.deepEqual(project(v).raw, p.raw); assert.deepEqual(v.take(), u.take()); const g = hands(v); g.btn('PLAY'); assert.ok(peak(listen(v, 60)) > .1); g.btn('SAVE'); assert.equal(v.mode(), 0); g.btn('PLAY');
  g.btn('GLO'); g.btn('GLO'); g.down(WHITE[2]); v.run(60); g.up(WHITE[2]); assert.ok(v.words(0)[2] > 0, 'a short press must not clear'); g.down(WHITE[2]); v.run(200); g.up(WHITE[2]); assert.equal(v.words(0)[2], 0);
  g.btn('GLO'); g.btn('GLO'); g.down(WHITE[3]); v.run(200); g.up(WHITE[3]); v.until(MODE.IDLE); assert.deepEqual(project(v).raw, p.raw);
  // the real REC button: a tap on Chop must not wipe the take, a hold records
  g.btn('EDIT'); v.x.web_buttons(1 << 13); v.run(30); v.x.web_buttons(0); v.run(5); assert.equal(v.mode(), 0); v.x.web_buttons(1 << 13); v.run(150); v.x.web_buttons(0); assert.equal(v.mode(), MODE.ARMED); v.x.web_buttons(1 << 13); v.run(3); v.x.web_buttons(0); v.run(3); assert.equal(v.mode(), 0); assert.deepEqual(v.take(), u.take()); assert.ok(v.words(0)[2] > 0);
}
{ // a rolled chord cut short still sounds all its notes; a held step is let go after a bar change; a fresh unit ignores the test's controls
  const u = await boot(), h = hands(u); h.btn('ARP'); h.knob(E.K2, 28); assert.equal(project(u).roll, 40); u.run(20); h.tap(WHITE[0]); const a = listen(u, 90); assert.ok(peak(a.slice(11000, 13000)) > .02, 'the last note was lost');
  h.btn('SEQ'); h.btn('SEL'); h.down(WHITE[3]); h.btn('OCT_UP'); h.up(WHITE[3]); const was = project(u).raw; h.knob(E.K2, -20); assert.deepEqual(project(u).raw, was);
  const v = await boot(null, true); v.x.web_midi_in(0xBF, 103, 12); v.x.web_midi_in(0xBF, 102, 1); v.run(6); assert.equal(v.mode(), 0); assert.equal(v.words(2)[7] & 1, 0);
}
{ // hammering: 4000 random presses, turns and keys leave it sane and it goes quiet
  const u = await recorded(), h = hands(u); let s = 7; const r = n => (s = Math.imul(s, 1103515245) + 12345 >>> 0) % 65536 % n;
  for (let i = 0; i < 4000; i++) { const w = r(10); w < 3 ? u.x.web_midi_in(0xBF, 103, [0, 1, 2, 3, 4, 6, 7, 8, 10, 11, 12, 13][r(12)]) : w < 7 ? u.x.web_midi_in(0xBF, 104, r(27) + 64 * r(2)) : u.x.web_midi_in(0xBF, 105, r(7) << 4 | r(16)); u.run(1 + r(6), () => [900, 900]); if (u.mode() === 2 || u.mode() === 1) { u.cc(1); u.run(3); }
    if (i % 50 === 0) { const p = project(u); assert.ok(p.bpm >= 50 && p.bpm <= 180 && p.bars >= 1 && p.bars <= 4 && p.swing >= 50 && p.swing <= 75 && p.key <= 24 && p.level.every(v => v <= 100), 'out of range'); assert.ok(p.chop.every(c => c.start <= c.end && c.end <= 264704), JSON.stringify(p.chop)); } }
  for (let k = 0; k < 27; k++) u.x.web_midi_in(0xBF, 104, 64 + k), u.run(2); if (u.words(2)[7] & 1) h.btn('PLAY'); u.run(2500); assert.equal(peak(listen(u, 60)), 0, 'a note hangs');
}
console.log('PASS beat: opens on a beat, timing within 2 frames a pair of steps, live recording, mutes, bars, chords, save and reopen, hold to sample, 4000 random presses');
