// Test 3: save, power off, power on: the same take. Then the power goes at EVERY flash operation of a second save
// (half of that operation done): what comes back must be one whole take, the old one or the new one.
// save.mjs PART PARTS: a share of the cuts, to run side by side
import assert from 'node:assert/strict';
import { boot, recorded, beat, MODE } from './lib.mjs';
const [part, parts] = [+(process.argv[2] ?? 0), +(process.argv[3] ?? 1)];
const save = u => { u.cc(3); u.run(4); u.until(MODE.IDLE); return u.words(0)[6]; };
const id = u => u.words(2)[4], same = (a, b) => Buffer.compare(Buffer.from(a), Buffer.from(b)) === 0;
const a = await recorded(); assert.equal(save(a), 1); const flashA = a.store().slice(), takeA = a.take(), chopsA = a.chops();
const a2 = await boot(flashA); assert.equal(a2.words(0)[7], 1); assert.ok(same(a2.take(), takeA)); assert.deepEqual(a2.chops(), chopsA);
const b = await recorded(flashA, f => beat(f + 7777)); const takeB = b.take(); assert.ok(!same(takeA, takeB));
const before = b.x.test_ops(); assert.equal(save(b), 1); const ops = b.x.test_ops() - before, flashB = b.store().slice();
const b2 = await boot(flashB); assert.ok(same(b2.take(), takeB)); assert.equal(id(b2), 2);
if (!part) { // damage in the newest: the older one comes back. Both: nothing does, and it says so. A third save takes the older slot
  const bad = flashB.slice(); bad[(36 + 2) * 4096 + 9] ^= 4; const u = await boot(bad); assert.ok(same(u.take(), takeA)); assert.equal(id(u), 1);
  bad[2 * 4096 + 9] ^= 4; const v = await boot(bad); assert.deepEqual([v.words(0)[2], v.words(0)[7]], [0, 2]);
  assert.equal(save(b2), 1); const w = await boot(b2.store().slice()); assert.equal(id(w), 3); assert.ok(same(w.take(), takeB));
}
const c = await recorded(flashA, f => beat(f + 7777)); // recorded once; each cut starts from its own copy of memory
const image = new Uint8Array(c.x.memory.buffer).slice(); let olds = 0, news = 0;
for (let cut = 1 + part; cut <= ops; cut += parts) {
  new Uint8Array(c.x.memory.buffer).set(image); c.store(cut); c.cc(3); c.run(4); for (let i = 0; i < 400 && c.mode() !== MODE.IDLE; i++) c.run(1);
  const u = await boot(c.store(cut).slice()), t = u.take(); assert.equal(u.words(0)[7], 1, `cut ${cut}: nothing came back`);
  same(t, takeA) ? olds++ : same(t, takeB) ? news++ : assert.fail(`cut ${cut}: a damaged take`);
}
console.log(`PASS save ${part + 1}/${parts}: ${olds + news} power cuts of ${ops}: ${olds} gave the old take, ${news} the new one, 0 damaged`);
