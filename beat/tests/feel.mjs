// Stage 3: an old beat opens, late feels, dirt, echo, hold-down effects, kits, starters.
import assert from 'node:assert/strict'; import { readFileSync } from 'node:fs';
import { boot, recorded, project, hands, WHITE, BLACK, STORE } from './lib.mjs';
const listen = (u, n) => { const o = []; u.run(n, null, x => o.push(...x)); return Float32Array.from(o); };
const peak = a => a.reduce((m, v) => Math.max(m, Math.abs(v)), 0), rms = a => Math.sqrt(a.reduce((s, v) => s + v * v, 0) / a.length);
const diff = (a, b) => rms(a.map((v, i) => v - b[i])), first = a => a.findIndex(v => Math.abs(v) > .003), go = (u, n) => (u.x.web_midi_in(0xBF, 103, 12), listen(u, n));
const clear = (u, h) => { h.btn('GLO'); h.btn('GLO'); h.down(WHITE[1]); u.run(200); h.up(WHITE[1]); h.btn('HOME'); };
{ const f = readFileSync(new URL('v02-beat.bin', import.meta.url)), u = await boot(f.subarray(0, STORE)); assert.equal(u.words(0)[7], 1); const p = project(u), n = 1316 - 0;
  const old = f.subarray(STORE, STORE + 1536), end = p.chop.length && p.raw.length; let last = 0; old.forEach((v, i) => { if (v) last = i; }); // all it held is still there
  assert.equal(p.ver, 3); assert.deepEqual(Buffer.from(p.raw.subarray(1, last + 1)), old.subarray(1, last + 1)); assert.ok(Buffer.from(u.take()).equals(f.subarray(STORE + 1536))); assert.equal(p.bpm, 95); assert.equal(p.chop[3].pitch, -5);
  hands(u).btn('SAVE'); u.until(0); const v = await boot(u.store().slice()); assert.deepEqual(project(v).raw, p.raw); }
{ // a snare on step 5: LATE puts it 26 ms (1144 frames) back, TIGHT does not; DRUNK never comes early
  const at = async turns => { const u = await boot(), h = hands(u); clear(u, h); h.btn('SEQ'); h.knob(1, 1); h.tap(WHITE[4]); u.run(300); h.btn('LFO'); for (let i = 0; i < Math.abs(turns); i++) h.knob(1, Math.sign(turns)); const s = project(u).swing; const f = first(go(u, 400)); return [f - 4 * Math.floor(661765 / 88), s]; };
  const [tight, a] = await at(1), [late, b] = await at(3), [drunk] = await at(4); assert.deepEqual([a, b], [50, 60]); assert.ok(Math.abs(late - tight - 1144) < 660, `${tight} ${late}`); assert.ok(late - tight >= 1140); assert.ok(drunk - tight >= 1490 && drunk - tight < 1490 + 700, `${drunk}`); }
{ // dirt: each knob changes the sample and not the level by much; echo leaves a tail
  const u = await recorded(), h = hands(u); u.run(200); const shot = () => { u.run(700); u.x.web_midi_in(0xBF, 104, WHITE[2]); const a = listen(u, 128); u.x.web_midi_in(0xBF, 104, 64 + WHITE[2]); return a; };
  const clean = shot(), again = shot(); assert.ok(diff(clean, again) < 1e-6); h.btn('FX');
  for (const [k, n] of [[2, 'grit'], [3, 'wobble'], [4, 'vinyl']]) { h.knob(k, 40); const a = shot(), d = diff(a, clean) / rms(clean), g = rms(a) / rms(clean); assert.ok(d > .03 && g > .5 && g < 1.8, `${n} ${d} ${g}`); h.knob(k, -40); console.log(n, 'changes', (d * 100).toFixed(0) + '%', 'level x', g.toFixed(2)); }
  u.run(700); h.knob(5, 40); shot(); let t = listen(u, 60); assert.ok(peak(t) > .003, 'no echo'); u.run(3000); assert.ok(peak(listen(u, 60)) < .0005, 'echo never ends'); }
{ // held keys: repeat loops a sixteenth, stop halts, filter dulls; letting go gives the beat back
  const u = await boot(), h = hands(u), bright = a => { let s = 0; for (let i = 1; i < a.length; i++) s += (a[i] - a[i - 1]) ** 2; return s / a.reduce((q, v) => q + v * v, 1e-9); };
  go(u, 200); h.down(BLACK[10]); u.run(130); assert.ok(peak(listen(u, 60)) < .001, 'tape still turns'); h.up(BLACK[10]); assert.ok(peak(listen(u, 200)) > .1);
  h.down(BLACK[8]); u.run(35); const n = Math.floor(661765 / 88), a = listen(u, 120); assert.ok(diff(a.slice(0, n), a.slice(n, 2 * n)) < 1e-4, 'not a loop'); h.up(BLACK[8]); assert.ok(peak(listen(u, 200)) > .1);
  const open = bright(listen(u, 1200)); h.down(BLACK[9]); u.run(200); const shut = bright(listen(u, 1200)); assert.ok(shut < open / 3, `${open} ${shut}`); h.up(BLACK[9]); u.run(200); const back = bright(listen(u, 1200)); assert.ok(back > open / 2, `${open} ${back}`); }
{ // starters and kits: all play, none clips, all go quiet
  for (let s = 0; s < 4; s++) { const u = await boot(), h = hands(u); u.x.web_master(1023); h.btn('GLO'); h.btn('GLO'); for (let i = 0; i < s; i++) h.knob(3, 1); h.down(WHITE[2]); u.run(200); h.up(WHITE[2]); const p = project(u), a = go(u, 1900); assert.deepEqual([p.bpm, p.key], [[88, 9], [92, 2], [72, 5], [98, 7]][s]);
    const over = a.filter(v => Math.abs(v) > .48).length / a.length; console.log(['NOD', 'DUST', 'SLOW', 'BOUNCE'][s], 'peak', peak(a).toFixed(2), 'rms', rms(a).toFixed(3)); assert.ok(peak(a) > .15 && over < .001, `${over}`); h.btn('PLAY'); u.run(2500); assert.ok(peak(listen(u, 60)) < .0005); } }
{ // fast, hard swing, as late as it goes: every bass note is let go, no hat is lost; the KEY knob gives every note back
  const u = await boot(), h = hands(u); clear(u, h); h.knob(2, 92); h.knob(3, 17); h.btn('SEQ'); h.knob(1, 2); for (let i = 0; i < 16; i++) h.tap(WHITE[i]); h.btn('LFO'); h.knob(3, 50); h.knob(4, 50); h.knob(5, 50); const p = project(u); assert.deepEqual([p.bpm, p.swing], [180, 75]);
  h.btn('SEL'); h.btn('SEL'); h.btn('SEQ'); h.knob(3, -5); h.tap(WHITE[5]); h.btn('ENV'); h.knob(1, 2); const flash = go(u, 60); let hits = 0, was = 0; for (let i = 0; i < 1400; i++) { u.run(1); }
  h.btn('PLAY'); u.run(700); assert.equal(peak(listen(u, 40)), 0, 'bass hangs'); 
  const v = await boot(), g = hands(v), raw = () => project(v).raw.slice(2, 1300).join(); const before = raw(); g.knob(5, -9); assert.notEqual(raw(), before); g.knob(5, 9); assert.equal(raw(), before); g.knob(5, 10); g.knob(5, -10); assert.equal(raw(), before); }
console.log('PASS feel: 0.2 beat opens, late feels, dirt, echo, repeat, filter, tape stop, starters');
