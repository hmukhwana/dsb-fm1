// Test: on every screen the lit keys are the ones the screen talks about, and no others.
import assert from 'node:assert/strict';
import { boot, recorded, hands, project, WHITE as W, BLACK as B } from './lib.mjs';
const lit = u => { const l = u.x.web_led_keys(); return [...Array(27).keys()].filter(k => l >>> k & 1); }, sort = a => [...a].sort((x, y) => x - y);
const is = (u, want, what) => { u.run(60); assert.deepEqual(lit(u), sort(want), what); };
const go = (h, ...b) => { h.btn('HOME'); b.forEach(x => h.btn(x)); };
const MUTES = B.slice(0, 4), BAR = B[4], HOLD = B.slice(8);
const u = await boot(), h = hands(u);
go(h); is(u, [...MUTES, BAR], 'BEAT: parts that are on, the bar'); h.tap(B[1]); is(u, [B[0], B[2], B[3], BAR], 'BEAT: SAMPLE muted'); h.tap(B[1]);
go(h, 'GLO'); is(u, MUTES, 'MIX: parts that are on');
go(h, 'GLO', 'GLO'); is(u, W.slice(0, 5), 'TOOLS: the five to hold');
go(h, 'ENV'); is(u, [W[0]], 'KIT: the chosen pad'); h.knob(1, 3); is(u, [W[3]], 'KIT: another pad'); h.knob(1, -3);
go(h, 'SEQ'); const p = project(u); is(u, [BAR, ...W.filter((_, i) => p.drum[0][i])], 'STEPS: the steps that are on, the bar');
go(h, 'FX'); is(u, HOLD, 'DIRT: C#, D#, F#, the top three black keys'); assert.deepEqual(HOLD.map(k => (53 + k) % 12), [1, 3, 6]);
go(h, 'FX', 'FX'); is(u, [], 'SCRATCH: no sample, nothing to press'); go(h, 'FX', 'FX', 'FX'); is(u, [], 'HS FX: knobs only'); go(h, 'LFO'); is(u, [], 'FEEL: knobs only');
go(h, 'SEQ', 'SEQ'); is(u, [W[0]], 'SONG: the chosen place'); h.knob(2, 1); h.down(W[5]); h.up(W[5]); is(u, [W[0], W[1]], 'SONG: one place filled, the next chosen');
go(h, 'ARP'); is(u, [], 'CHORDS: nothing held'); h.down(W[4]); is(u, [W[4]], 'CHORDS: the key held'); h.up(W[4]);
go(h, 'LFO'); h.down(HOLD[1]); is(u, [HOLD[1]], 'an effect held on another screen'); h.up(HOLD[1]);
// no key: all 27 keys are notes, and light as notes; the mutes are not there to be pressed
const n = await boot(), g = hands(n); g.btn('HOME'); g.knob(5, 40); g.btn('ARP'); g.btn('HOME'); is(n, [], 'no key: nothing held'); g.down(B[0]); is(n, [B[0]], 'no key: a black key is a note'); g.up(B[0]); assert.equal(project(n).mute, 0);
g.btn('SEQ'); g.btn('SEQ'); g.tap(B[2]); assert.equal(project(n).mute, 4, 'SONG: black keys mute, in any key');
// with a sample: the chosen chop, the chosen move
const r = await recorded(), q = hands(r); go(q, 'EDIT'); q.knob(1, 2); is(r, [W[2]], 'CHOP: the chosen one'); go(q, 'FX', 'FX'); q.tap(W[6]); r.run(400); is(r, [W[6]], 'SCRATCH: the chosen move');
// while it records the keys do nothing
r.cc(1); r.run(5); assert.deepEqual(lit(r), [], 'recording: no key does anything'); r.cc(1);
console.log('PASS lights: 12 screens, no-key mode, recording: only keys the screen uses are lit');
