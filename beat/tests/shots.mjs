// Draws every screen as the FM-1 would: shots.mjs OUT.png (needs python3 with Pillow)
import { writeFileSync, unlinkSync } from 'node:fs'; import { execFileSync } from 'node:child_process';
import { boot, recorded, beat, hands, WHITE, BLACK } from './lib.mjs';
const out = process.argv[2], all = [];
const u = await boot(); const h = hands(u); const snap = n => { u.run(60); all.push(new Uint8Array(u.x.memory.buffer, u.x.web_fb(), 115200).slice()); };
snap(); h.btn('EDIT'); snap(); u.cc(1); u.run(30, () => [0, 0]); snap(); u.run(900, beat); all.push(new Uint8Array(u.x.memory.buffer, u.x.web_fb(), 115200).slice());
u.run(1300, beat); h.tap(WHITE[4]); snap(); h.btn('PLAY'); u.run(80); h.btn('HOME'); snap(); h.btn('SEQ'); snap(); h.btn('SEL'); snap(); h.btn('ENV'); snap();
h.btn('ARP'); h.down(WHITE[2]); snap(); h.up(WHITE[2]); h.btn('ENV'); snap(); h.btn('GLO'); h.down(BLACK[1]); snap(); h.btn('GLO'); snap(); h.btn('SEL'); h.btn('ENV'); snap(); h.btn('PLAY'); h.btn('SAVE'); u.run(8); u.until(0); u.run(20); all.push(new Uint8Array(u.x.memory.buffer, u.x.web_fb(), 115200).slice()); u.run(500); h.btn('SEQ'); snap();
h.btn('LFO'); snap(); h.knob(1, 1); h.knob(1, 1); snap(); h.btn('FX'); h.knob(2, 30); h.knob(3, 20); h.knob(4, 20); snap(); h.btn('EDIT'); snap();
writeFileSync(out + '.raw', Buffer.concat(all));
execFileSync('python3', ['-c', `import sys,numpy as np
from PIL import Image
a=np.fromfile(sys.argv[1]+'.raw','>u2').reshape(-1,240,240).astype(int);c=4;r=-(-len(a)//c);s=Image.new('RGB',(c*250,r*250))
for i,f in enumerate(a): s.paste(Image.fromarray(np.stack([(f>>11)*255//31,(f>>5&63)*255//63,(f&31)*255//31],-1).astype('uint8')),(i%c*250+5,i//c*250+5))
s.save(sys.argv[1])`, out]); unlinkSync(out + '.raw'); console.log(all.length, 'screens');
