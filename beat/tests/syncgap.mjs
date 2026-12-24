// SPDX-License-Identifier: GPL-3.0-only
// Test: a clock that pauses after Stop and starts again (found in review). From sync.mjs: two minutes at two tempos by ear of the output, ticks seen late as over USB, start, stop, continue,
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

const all=[];
for (const [gap,lead] of [[0,.5],[100,.5],[400,.5],[900,.5],[975,40]]) {
  const [u]=await unit(100), c=new Clock(u,120); c.run(100); c.cmd(START); c.run(700);
  c.say(STOP, c.t-500); if(gap){c.on=false; const end=u.x.web_now()*1000+gap*1000; while(u.x.web_now()*1000<end) c.run(1); c.on=true; c.t=u.x.web_now()*1000+lead*1000+1000;}
  else c.run(20);
  c.say(START, c.t-lead*1000); c.first=c.ticks.length; c.hits=[];
  const bpms=[]; for(let i=0;i<25;i++){c.run(8); const w=u.x.web_now(); bpms.push(w|0);}
  c.run(300);
  const e=c.errors(50).slice(0,14); assert.ok(e.length===14&&worst(e)<2.5,`clock silent ${gap} ms after Stop: steps off by ${e.map(x=>x.toFixed(1))}`); all.push(worst(e));
}
{ // a second clock on the jack while it follows the one on USB: the first one is kept
  const [u]=await unit(100), c=new Clock(u,120); c.run(100); c.cmd(START);
  for(let i=0;i<900;i++){ if(i%3===0) u.x.test_clock(0xF8|2<<8, Math.round(u.x.web_now()*1000)); c.run(1); }
  const e=c.errors(50).slice(8); assert.ok(e.length>20&&worst(e)<2.5,`two clocks: steps off by up to ${worst(e).toFixed(1)} ms`); all.push(worst(e));
}
console.log(`PASS syncgap: Stop, a pause of 0 to 975 ms, Start, and a second clock on the jack: steps within ${Math.max(...all).toFixed(1)} ms`);
