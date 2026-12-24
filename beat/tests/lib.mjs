import { readFile } from 'node:fs/promises';
export const mod = await WebAssembly.compile(await readFile(process.env.WASM ?? new URL('../base/build/web/firmware.wasm', import.meta.url)));
export const MODE = { IDLE: 0, ARMED: 1, RECORDING: 2, SOAK: 4, SAVING: 5, LOADING: 6 };
export const STORE = 0x49000;
export async function boot(flash, locked) { // a powered-on unit; flash: what its store holds (else erased)
  const { exports: x } = await WebAssembly.instantiate(mod, { env: new Proxy({}, { get: () => () => 0 }) });
  const store = cut => new Uint8Array(x.memory.buffer, x.test_flash(cut ?? -1), STORE);
  flash ? store().set(flash) : store().fill(255);
  const u = {
    x, store,
    words: k => [...new Uint32Array(x.memory.buffer, x.test_words(k), 8)],
    mode: () => u.words(0)[1],
    cc: v => x.web_midi_in(0xBF, 102, v),
    // blocks of 256 frames; input(frame) -> [l, r] or null when nothing plays
    run(blocks, input, each) {
      for (let b = 0; b < blocks; b++) {
        const p = x.test_in(input ? 1 : 0);
        if (input) { const a = new Int32Array(x.memory.buffer, p, 512); for (let i = 0; i < 256; i++) { const [l, r] = input(b * 256 + i); a[2 * i] = l; a[2 * i + 1] = r; } }
        x.web_render(256); each?.(new Float32Array(x.memory.buffer, x.web_out_l(), 256), b);
      }
    },
    until(m, max = 4000) { let n = 0; while (u.mode() !== m) { if (n++ > max) throw Error(`stuck in mode ${u.mode()}`); u.run(1); } },
    take: () => new Uint8Array(x.memory.buffer, x.test_take_at(), 1034 * 132).slice(),
    chops: () => [...u.words(3), ...u.words(4)],
  };
  x.web_boot(); u.run(4); u.until(MODE.IDLE); if (!locked) x.web_midi_in(0xBF, 119, 88), x.web_midi_in(0xBF, 119, 97), u.run(2);
  return u;
}
export function decode(take, n) { // a second ADPCM decoder, written apart from the firmware's
  const T = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767];
  const v = new DataView(take.buffer, take.byteOffset), out = new Int16Array(n); let p = 0, i = 0;
  for (let k = 0; k < n; k++) {
    const b = Math.floor(k / 256) * 132, q = k % 256;
    if (!q) { p = v.getInt16(b, true); i = take[b + 2]; }
    const c = (take[b + 4 + (q >> 1)] >> (q & 1 ? 4 : 0)) & 15, s = T[i];
    let d = s >> 3; if (c & 4) d += s; if (c & 2) d += s >> 1; if (c & 1) d += s >> 2;
    p = Math.max(-32768, Math.min(32767, c & 8 ? p - d : p + d));
    i = Math.max(0, Math.min(88, i + [-1, -1, -1, -1, 2, 4, 6, 8][c & 7])); out[k] = p;
  }
  return out;
}
export const HIT = 33000; // frames between hits of the test beat (0.75 s): 16 of them in 12 s
export function beat(f) { // decaying tones with a sharp start
  const t = f % HIT, n = Math.floor(f / HIT), a = 22000 * Math.exp(-t / 9000), w = 2 * Math.PI * (110 + 60 * n) / 44100;
  const y = Math.round(a * (Math.sin(w * t) * .7 + Math.sin(w * 3.1 * t) * .3)); return [y, y];
}
export async function recorded(flash, input = beat) {
  const u = await boot(flash); u.cc(1); u.run(20, () => [0, 0]);
  if (u.mode() !== MODE.ARMED) throw Error('did not wait for sound');
  u.run(2100, input); if (u.mode() !== MODE.IDLE) throw Error('recording did not end'); return u;
}
export const BTN = { OCT_DOWN: 0, OCT_UP: 1, FX: 2, SEL: 3, ENV: 4, LFO: 5, EDIT: 6, GLO: 7, HOME: 8, SAVE: 9, ARP: 10, SEQ: 11, PLAY: 12, REC: 13 };
export const WHITE = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26], BLACK = [1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25];
export function hands(u) { // the same functions the panel calls
  const cc = (a, b) => { u.x.web_midi_in(0xBF, a, b); u.run(2); };
  return { btn: b => cc(103, BTN[b]), down: k => cc(104, k), up: k => cc(104, 64 + k), tap(k) { this.down(k); this.up(k); },
    knob(e, d) { for (; d; d -= Math.sign(d) * Math.min(7, Math.abs(d))) cc(105, (e << 4) | (8 + Math.sign(d) * Math.min(7, Math.abs(d)))); } };
}
export function project(u) {
  const b = []; for (let k = 5; k < 5 + 48; k++) for (const w of u.words(k)) b.push(w & 255, w >> 8 & 255, w >> 16 & 255, w >>> 24);
  const a = Uint8Array.from(b); let o = 0; const g = n => { const r = a.slice(o, o + n); o += n; return r; };
  const p = { raw: a }; for (const n of 'ver bpm swing bars'.split(' ')) p[n] = g(1)[0];
  p.level = g(4); for (const n of 'mute key chord roll bsound btone bdecay bslide bduck ksound ktone kdecay kattack'.split(' ')) p[n] = g(1)[0];
  p.oct = new Int8Array(g(2)); p.pad = g(8); p.drum = [...Array(8)].map(() => g(64)); p.cut = g(64); p.cutv = g(64); p.bass = g(64); p.blen = g(64);
  p.keys = [...Array(64)].map(() => [...g(4)]); p.klen = g(64); o = (o + 3) & ~3; p.chop = [...Array(16)].map(() => { const c = g(12), v = new DataView(c.buffer); return { start: v.getUint32(0, true), end: v.getUint32(4, true), pitch: v.getInt8(8), level: c[9] }; });
  return p;
}
