// SPDX-License-Identifier: GPL-3.0-only
// Test: Start from a clock that was silent until then (how an MPC Sample starts: Start and the first tick together).
import assert from 'node:assert/strict';
import { boot, project, hands, WHITE } from './lib.mjs';
const E = { ALGO: 1, K1: 2, K2: 3, K3: 4 }, word = u => u.words(2)[7];
for (const lead of [0, 500, 20000]) { // us from Start to its first tick
  const u = await boot(), h = hands(u); h.btn('SEQ'); h.knob(E.ALGO, 5); for (let i = 0; i < 16; i++) h.tap(WHITE[i]); h.btn('HOME'); u.run(400);
  let t = u.x.web_now() * 1000 + 30000; u.x.test_clock(0xFA, Math.round(t)); t += lead;
  const seen = new Set();
  for (let b = 0; b < 700; b++) { const now = u.x.web_now() * 1000; for (; t < now + 15000; t += 60e6 / 24 / 120) u.x.test_clock(0xF8, Math.round(t)); u.run(1); if (word(u) & 1) seen.add(word(u) >> 8 & 255); }
  assert.ok(word(u) & 1 && seen.size >= 8, `Start ${lead} us before the first tick: playing ${word(u) & 1}, steps seen ${[...seen]}`);
}
console.log('PASS synccold: Start from silence, first tick 0, 0.5 and 20 ms after: it plays');
