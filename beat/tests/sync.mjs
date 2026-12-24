// SPDX-License-Identifier: GPL-3.0-only
// Following a MIDI clock: two minutes at two tempos by ear of the output, ticks seen late as over USB, start, stop, continue,
// PLAY, a clock that comes, changes tempo and goes away, late feels, recording, the screen.
import assert from 'node:assert/strict';
import { boot, project, hands, WHITE } from './lib.mjs';
const E = { ALGO: 1, K1: 2, K2: 3, K3: 4, K4: 5, PRESETS: 6 }, START = 0xFA, CONT = 0xFB, STOP = 0xFC, FR = 44100 / 1e6;
let seed = 5; const rnd = () => (seed = Math.imul(seed, 1103515245) + 12345 >>> 0) / 2 ** 32;
const word = u => u.words(2)[7], playing = u => word(u) & 1, step = u => word(u) >> 8 & 255;
// the FM-1 reads no USB while it makes the sound, the first 82 % of a block: a tick that comes then is seen at the end of it
const busy = t => { const b = 256 / FR, x = t % b; return x < b * .82 ? t - x + b * .82 : t; };
class Clock { // the other machine. Times in us; ticks[] holds when each really went, in frames of the output
  constructor(u, bpm, { jitter = 0, usb = false } = {}) { Object.assign(this, { u, bpm, jitter, usb, on: true, ticks: [], hits: [], last: -1e9, at: 0 }); this.frame = Math.floor(u.x.web_now() * 44.1 / 256) * 256; this.t = u.x.web_now() * 1000 + 30000; }
  say(st, t = this.t) { this.u.x.test_clock(st, Math.round(this.at = Math.max(this.at, t))); } // never out of order
  run(blocks) { // and hears every hit
    for (let b = 0; b < blocks; b++) {
      const now = this.u.x.web_now() * 1000;
      if (!this.on) this.t = Math.max(this.t, now + 8000);
      for (; this.on && this.t < now + 15000; this.t += 60e6 / 24 / this.bpm) { const t = this.t + (rnd() * 2 - 1) * this.jitter; this.say(0xF8, this.usb ? busy(t) : t); this.ticks.push(this.t * FR); }
      this.u.run(1, null, a => { for (let i = 0; i < 256; i++) if (Math.abs(a[i]) > .004) { const f = this.frame + i; if (f - this.last > 900) this.hits.push(f); this.last = f; } }); this.frame += 256;
    }
  }
  cmd(st) { this.say(st, this.t - 500); this.first = this.ticks.length; this.hits = []; } // just ahead of its next tick
  where(i, swing = 50, first = this.first) { const k = first + (i >> 1) * 12, a = this.ticks[k], b = this.ticks[k + 1]; return i & 1 ? this.at_(k + 12 * swing / 100) : a; }
  at_(k) { const n = Math.floor(k), a = this.ticks[n]; return a + (this.ticks[n + 1] - a) * (k - n); }
  errors(swing, first = this.first) { return this.hits.filter(f => f > this.ticks[first] - 300).map((f, i) => (f - this.where(i, swing, first)) / 44.1).filter(e => !Number.isNaN(e)); } // ms
}
const unit = async (bpm = 100, swing = 50, own = 0) => { // the rim on every 16th of one bar
  const u = await boot(), h = hands(u); h.btn('GLO'); h.btn('GLO'); h.down(WHITE[1]); u.run(200); h.up(WHITE[1]); h.btn('HOME'); h.knob(E.K1, bpm - 88); h.knob(E.K2, swing - 58); h.knob(E.K3, -1);
  h.btn('SEQ'); h.knob(E.ALGO, 5); for (let i = 0; i < 16; i++) h.tap(WHITE[i]); h.btn('HOME'); u.run(400); assert.deepEqual([project(u).bpm, project(u).swing, project(u).bars], [bpm, swing, 1]); return [u, h];
};
const worst = e => Math.max(...e.map(Math.abs)), mean = e => e.reduce((a, b) => a + b, 0) / e.length;
const gold = u => { u.run(30); const p = new Uint8Array(u.x.memory.buffer, u.x.web_fb(), 115200); let n = 0; for (let y = 4; y < 24; y++) for (let x = 170; x < 236; x++) { const i = 2 * (y * 240 + x), v = p[i] << 8 | p[i + 1], w = p[i + 1] << 8 | p[i]; n += v === 0xFE91 || w === 0xFE91; } return n; };
const say = [];
for (const [bpm, swing, usb] of [[88, 58, 0], [120, 50, 0], [88, 50, 1], [120, 66, 1]]) { // two minutes each: no step lost, none far off, no drift
  const [u] = await unit(100, swing), c = new Clock(u, bpm, { jitter: 400, usb }); c.run(200); c.cmd(START); c.run(Math.ceil(124 * 44100 / 256));
  const e = c.errors(swing), n = Math.floor(120 * bpm / 60 * 4), first = e.slice(16, 80), end = e.slice(-64); assert.ok(e.length >= n, `${bpm}: ${e.length} of ${n} steps`);
  assert.equal(c.hits.length - e.length < 3, true); const drift = mean(end) - mean(first), m = mean(e), far = worst(e.slice(4));
  assert.ok(worst(e) < (usb ? 6 : 2.5), `${bpm}: a step ${worst(e)} ms off`); assert.ok(worst(e.map(x => x - m).slice(8)) < (usb ? 3 : 1.5), `${bpm}: uneven by ${worst(e.map(x => x - m).slice(8))} ms`); assert.ok(Math.abs(drift) < .5, `${bpm}: drifts ${drift} ms`);
  assert.equal(project(u).bpm, 100); say.push(`${bpm} BPM${usb ? ' seen late as over USB' : ''}: ${e.length} steps, worst ${worst(e).toFixed(2)} ms (mean ${m.toFixed(2)}, uneven ${worst(e.map(x => x - m).slice(8)).toFixed(2)}), drift ${drift.toFixed(3)} ms`);
}
{ // stop stops where it is, continue goes on from there, start starts from the top, also while playing
  const [u] = await unit(), keys = u.x.web_led_keys(), c = new Clock(u, 110, { jitter: 300 }); c.run(100); assert.equal(playing(u), 0, 'ticks alone start nothing'); assert.ok(keys && u.x.web_led_keys() === keys, 'following lights no key'); c.cmd(START); c.run(3); while (step(u) !== 6) c.run(1);
  const n = c.hits.length; c.say(STOP, c.t - 500); const stop = c.ticks.length; c.run(5); assert.equal(playing(u), 0); const heard = c.hits.length; assert.ok(heard - n <= 1); c.run(300); assert.equal(c.hits.length, heard, 'it plays on after Stop');
  const done = stop - c.first; c.cmd(CONT); const from = c.first; c.run(150); assert.equal(playing(u), 1); const next = Math.ceil(done / 6) * 6 - done; // ticks still to go in the step it stopped in
  const e = c.hits.map((f, i) => (f - c.ticks[from + next + i * 6]) / 44.1); assert.ok(c.hits.length > 4 && worst(e) < 2.5, `continue: ${e.map(x => x.toFixed(1))}`); assert.equal((step(u) - Math.ceil(done / 6) - c.hits.length + 1) % 16, 0, 'continue: another place');
  while (step(u) !== 9) c.run(1); c.run(9); c.cmd(START); c.run(8); assert.ok(step(u) < 2, 'start while playing goes to the top'); c.run(200); assert.ok(worst(c.errors(50)) < 2.5);
  c.say(STOP, c.t - 500); c.run(20); c.on = false; c.run(400); c.on = true; c.cmd(CONT); c.run(40); assert.equal(playing(u), 1, 'a clock that is silent while it is stopped');
}
{ // continue keeps the place in a song
  const u = await boot(), h = hands(u), c = new Clock(u, 180); h.btn('GLO'); h.btn('GLO'); h.down(WHITE[4]); u.run(200); h.up(WHITE[4]); h.knob(E.PRESETS, -1); h.btn('HOME'); h.btn('SEQ'); h.btn('SEQ'); h.knob(E.K1, 1); h.tap(WHITE[1]); h.knob(E.K1, 1); h.knob(E.K1, 1); h.knob(E.K3, 1);
  const at = () => u.words(60)[0] >> 16 & 255; c.cmd(START); c.run(4); while (at() !== 1) c.run(1); c.run(40); const s = step(u); c.say(STOP, c.t - 500); c.run(50); assert.equal(at(), 255); c.cmd(CONT); c.run(3); assert.equal(at(), 1); c.run(20); assert.ok(step(u) > s);
}
{ // PLAY while the other machine plays: from the top on its next bar. While it is stopped: on the next tick. PLAY again stops
  const [u, h] = await unit(), c = new Clock(u, 120, { jitter: 300 }); c.run(100); c.cmd(START); const bar = c.first; c.run(300); h.btn('PLAY'); c.frame += 512; c.run(50); assert.equal(playing(u), 0); c.run(20);
  c.hits = []; c.u.x.web_midi_in(0xBF, 103, 12); c.run(3); assert.equal(playing(u), 1); const k = c.ticks.length; c.run(500); const first = bar + Math.ceil((k - bar - 2) / 96) * 96; assert.ok(worst(c.errors(50, first)) < 2.5, `on the bar: ${c.errors(50, first).slice(0, 4)}`);
  u.x.web_midi_in(0xBF, 103, 12); c.run(5); assert.equal(playing(u), 0); c.say(STOP, c.t - 500); c.run(50); c.hits = []; const t = c.frame; u.x.web_midi_in(0xBF, 103, 12); c.run(40); assert.ok(c.hits[0] - t < 44.1 * 45, `${(c.hits[0] - t) / 44.1} ms after PLAY`);
}
{ // the clock goes away: about a second later it plays on at its own tempo, exactly; it comes back: locked to the ticks again
  const [u] = await unit(100), c = new Clock(u, 120); c.run(100); c.cmd(START); c.run(400); assert.ok(gold(u) > 40, 'no SYNC on the screen'); c.frame += 30 * 256; c.on = false; const gone = c.ticks.at(-1); c.run(800); assert.equal(gold(u), 0, 'SYNC stays'); c.frame += 30 * 256; assert.equal(project(u).bpm, 100);
  const after = c.hits.filter(f => f > gone + 300 && f > gone + 44100 * .5), wait = (after[0] - gone) / 44100; assert.ok(wait > .9 && wait < 1.2, `on by itself after ${wait} s`); for (let i = 1; i < 16; i++) assert.ok(Math.abs(after[i] - after[i - 1] - 6617) <= 2, `own tempo: ${after[i] - after[i - 1]}`);
  c.on = true; c.run(200); c.hits = []; c.run(300); const e = c.hits.map(f => { const d = c.ticks.map(t => (f - t) / 44.1); return d.reduce((a, b) => Math.abs(b) < Math.abs(a) ? b : a); }); assert.ok(worst(e) < 2.5, `back: ${worst(e)}`); assert.ok(c.hits.slice(1).every((f, i) => Math.abs(f - c.hits[i] - 5512.5) < 90));
}
{ // the other machine changes tempo: within two beats it is back on the ticks. Swing turned while it plays leaves the pairs where they are
  const [u, h] = await unit(), c = new Clock(u, 88, { jitter: 300 }); c.run(100); c.cmd(START); c.run(500); const n = c.hits.length; c.bpm = 120; c.run(600); c.bpm = 88; const m = c.hits.length; c.run(600); const e = c.errors(50);
  assert.ok(worst(e.slice(n + 9, m - 1)) < 3 && worst(e.slice(m + 9)) < 3, `after a change ${worst(e.slice(n + 9, m - 1))} ${worst(e.slice(m + 9))}`); say.push(`tempo jumps 88-120-88: worst ${worst(e.slice(n - 1)).toFixed(1)} ms on the way, under 3 ms after two beats`);
  const f0 = c.hits.length; for (let d = 0; d < 13; d++) { u.x.web_midi_in(0xBF, 105, 3 << 4 | 9); c.run(7); } c.run(400); assert.equal(project(u).swing, 63); const s = c.errors(63).slice(f0 + 16); assert.ok(worst(s) < 2.5, `after swing ${worst(s)}`);
  for (let d = 0; d < 5; d++) h.knob(E.K1, 7); assert.equal(project(u).bpm, 100, 'the TEMPO knob does nothing now'); 
}
{ // a late snare stays as late as it is by itself
  const u = await boot(), h = hands(u); h.btn('GLO'); h.btn('GLO'); h.down(WHITE[1]); u.run(200); h.up(WHITE[1]); h.btn('LFO'); h.knob(E.K1, 20); h.btn('SEQ'); h.knob(E.ALGO, 1); for (let i = 0; i < 16; i += 4) h.tap(WHITE[i]); h.btn('HOME'); h.knob(E.K3, -1); h.knob(E.K2, -8); u.run(400);
  const c = new Clock(u, 100, { jitter: 300 }); c.run(100); c.cmd(START); c.run(700); const hits = c.hits.filter((f, i, a) => !i || f - a[i - 1] > 15000), e = hits.map((f, i) => (f - c.ticks[c.first + 24 * i]) / 44.1); assert.ok(hits.length > 5 && e.every(x => Math.abs(x - 20) < 3), `late: ${e.map(x => x.toFixed(1))}`);
}
{ // recording: while it waits for the bar nothing is taken; then a key lands on the step it was played on
  const [u, h] = await unit(), c = new Clock(u, 120); h.btn('ENV'); h.knob(E.ALGO, -5); c.frame = Math.floor(u.x.web_now() * 44.1 / 256) * 256; c.run(100); c.cmd(START); c.run(100); u.x.web_midi_in(0xBF, 103, 12); c.run(20);
  const tap = k => { u.x.web_midi_in(0xBF, 104, k); c.run(2); u.x.web_midi_in(0xBF, 104, 64 + k); c.run(1); }, kicks = () => [...project(u).drum[0].entries()].filter(x => x[1]).map(x => x[0]).join();
  while ((c.ticks.length - c.first) % 96 !== 12) c.run(1); u.x.web_midi_in(0xBF, 103, 13); c.run(5); tap(WHITE[0]); assert.equal(kicks(), '', 'taken while it waits'); c.run(310); while (step(u) !== 4) c.run(1); c.run(2); tap(WHITE[0]); assert.equal(kicks(), '4'); while (step(u) !== 9) c.run(1); c.run(17); tap(WHITE[0]); assert.equal(kicks(), '4,10');
}
console.log('PASS sync:\n  ' + say.join('\n  ') + '\n  start, stop, continue (in a song too), PLAY on the bar, own tempo after a second, swing, late feel, recording, SYNC on the screen');
