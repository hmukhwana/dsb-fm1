// The restart commands hardware.py sends really stop a save where they say: the old take stays, no save finishes.
import assert from 'node:assert/strict';
import { boot, recorded, beat, MODE } from './lib.mjs';
const a = await recorded(); a.cc(3); a.run(4); a.until(MODE.IDLE); const flash = a.store().slice(), take = Buffer.from(a.take());
for (const cut of [1, 2, 17, 34, 69]) {
  const u = await recorded(flash, f => beat(f + 7777)); const n = u.x.test_ops(); u.cc(31 + cut); u.run(4); for (let i = 0; i < 400 && u.mode() !== MODE.IDLE; i++) u.run(1);
  const held = u.store().slice(); assert.ok(u.x.test_ops() > n, `cut ${cut}: the save never began`); assert.equal(held[36 * 4096], 255, `cut ${cut}: the header was written`);
  const v = await boot(held); assert.ok(take.equals(Buffer.from(v.take())), `cut ${cut}`); assert.equal(v.words(2)[4], 1);
}
const u = await boot(); u.cc(1); u.run(5, () => [0, 0]); u.cc(1); u.run(4); assert.equal(u.mode(), MODE.IDLE); // REC twice: cancelled
console.log('PASS cuts: 5 restart points stop the save, REC cancel');
