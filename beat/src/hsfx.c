/* SPDX-License-Identifier: GPL-3.0-only */
/* HS FX and the machine modes. Whole numbers only, all of it in the audio interrupt.
 * TUBE: bass and keys. MOD: keys. SPACE: keys. PUMP: everything. A machine: one a part, as if that part came out of an old sampler.
 * At 0, or CLEAN, a sound passes through untouched. */
#include "dsb.h"
#include "thirty.h"
#define PUMP_BACK 120   /* what PUMP gives back */

const char *const MACHINE_NAME[MACHINES] = {"CLEAN", "60", "30K DK", "30K BR"};
volatile uint8_t pump_now; /* how far PUMP holds the beat down, 0..100 */

/* a knob turns in 50 ms, so it doesn't crackle; 100 is 25600. Sounds go through in pieces of up to 16 frames, one setting each */
#define PIECE 16u
static uint32_t piece(uint32_t left) { return left < PIECE ? left : PIECE; }
static int32_t slew(int32_t *t, uint8_t to, uint32_t n) {
  int32_t d = to * 256 - *t, most = (int32_t)n * 12;
  *t += d > most ? most : d < -most ? -most : d;
  return *t;
}

/* ---- TUBE: a curve that rounds the peaks, one side sooner than the other, so even harmonics come first */
static struct {
  int32_t t, low;
} tu[2];
void hs_tube(uint32_t w, int32_t *o, uint32_t n) {
  int32_t low = tu[w].low;
  if (!tu[w].t && !pj.fx[FX_TUBE]) return;
  while (n) {
    uint32_t c = piece(n), i;
    int32_t t = slew(&tu[w].t, pj.fx[FX_TUBE], c), bias = t / 4, drive = 256 + (t >> 5), at0, back = 4096 - (t * 41 >> 10), wet = t > 5120 ? 256 : t / 20;
    at0 = ((bias >> 1) * (bias >> 1) >> 15) * 14660 >> 14;
    at0 = bias - ((bias * at0) >> 15);
    for (i = 0; i < c; i++) {
      int32_t x = o[i], u, r, y;
      x = x > 98303 ? 98303 : x < -98303 ? -98303 : x;
      u = ((x * drive) >> 8) + bias; /* up to 4 times as hard */
      u = u > 40000 ? 40000 : u < -40000 ? -40000 : u;
      r = (((u >> 1) * (u >> 1)) >> 15) * 14660 >> 14; /* u - u^3 / 3: a third of full scale at the end of the curve */
      y = u - ((u * r) >> 15) - at0;
      low += (y * 1024 - low) / 1024; /* what the bias leaves behind, below 7 Hz */
      y = (y - low / 1024) * back / 4096;
      o[i] = x + (((y - x) * wet) >> 8); /* the first fifth of the knob brings it in */
    }
    o += c, n -= c;
  }
  tu[w].low = low;
}

/* ---- MOD: two slow, drifting copies against the dry sound; past half way the volume sways too */
#define MOD_N 1024u
static int32_t mod_buf[MOD_N];
static int32_t mod_t, mod_d[2] = {360 * 256, 520 * 256}; /* how far back the copies are, in 1/256 frame */
static uint32_t mod_w, mod_a, mod_b, mod_c;
static inline int32_t mod_at(uint32_t w, int32_t d) {
  uint32_t k = w - (uint32_t)(d >> 8);
  int32_t a = mod_buf[k % MOD_N], b = mod_buf[(k - 1u) % MOD_N];
  return a + (((b - a) * (d & 255)) >> 8);
}
void hs_mod(int32_t *o, uint32_t n) {
  while (n) {
    uint32_t c = piece(n), w = mod_w, i;
    int32_t t = slew(&mod_t, pj.fx[FX_MOD], c), deep = 40 + (t >> 7), wet = t >> 8, sway, d0 = mod_d[0], d1 = mod_d[1], s0, s1;
    if (!t) {
      for (i = 0; i < c; i++) mod_buf[++w % MOD_N] = o[i];
    } else {
      mod_a += 50000u * c, mod_b += 71000u * c, mod_c += 480000u * c; /* 0.51, 0.73 and 4.9 Hz; up to 5.4 ms */
      s0 = (360 * 256 + ((sine(mod_a) * deep) >> 7) - d0) / (int32_t)c, s1 = (520 * 256 + ((sine(mod_b) * deep) >> 7) - d1) / (int32_t)c;
      sway = t > 12800 ? ((sine(mod_c) + 32767) >> 9) * ((t - 12800) >> 7) >> 2 : 0; /* of 8192 */
      for (i = 0; i < c; i++) {
        int32_t x = o[i], y;
        mod_buf[++w % MOD_N] = x;
        d0 += s0, d1 += s1;
        y = (mod_at(w, d0) + mod_at(w, d1)) / 2;
        x += ((y + (y >> 2) - x) * wet) / 192; /* 100: about half and half */
        o[i] = x - (((x >> 1) * sway) >> 12);
      }
      mod_d[0] = d0, mod_d[1] = d1;
    }
    mod_w = w, o += c, n -= c;
  }
}

/* ---- SPACE: a small dark room at 22 kHz. Two smearing stages, then four echoes that feed each other */
#define ROOM_AP 370u
#define ROOM_N 3271u
static int16_t ap_buf[ROOM_AP], room[ROOM_N];
static const uint16_t AP_LEN[2] = {149, 221}, LINE_LEN[4] = {601, 743, 887, 1040};
static uint32_t ap_at[2], line_at[4], room_odd;
static int32_t room_t, room_half, room_low, room_lp[4], room_now, room_was;
static inline int32_t clip16(int32_t x) { return x > 32767 ? 32767 : x < -32768 ? -32768 : x; }
void hs_space(int32_t *mix, const int32_t *in, uint32_t n) {
  while (n) {
    uint32_t c = piece(n), i, k;
    int32_t send = slew(&room_t, pj.fx[FX_SPACE], c) * 41 >> 8; /* 100: 4100 of 4096 */
    for (i = 0; i < c; i++) {
      if (room_odd ^= 1u) {
        room_half = in[i];
        mix[i] += (room_was + room_now) / 2;
        continue;
      }
      int32_t x = clip16((room_half + in[i]) / 4), s = 0, y[4];
      int16_t *b = ap_buf;
      room_low += (x * 64 - room_low) / 16; /* no bass in it: below about 220 Hz */
      x = clip16(x - room_low / 64) * send / 4096;
      for (k = 0; k < 2u; b += AP_LEN[k], k++) {
        uint32_t at = ap_at[k];
        int32_t d = b[at], v = clip16(x + d * 5 / 8);
        b[at] = (int16_t)v, x = d - v * 5 / 8;
        ap_at[k] = at + 1u < AP_LEN[k] ? at + 1u : 0u;
      }
      for (k = 0, b = room; k < 4u; b += LINE_LEN[k], k++) {
        room_lp[k] += (b[line_at[k]] * 4 - room_lp[k]) * 5 / 16; /* each pass is darker: about 1.3 kHz */
        y[k] = room_lp[k] / 4, s += y[k];
      }
      s /= 2;
      for (k = 0, b = room; k < 4u; b += LINE_LEN[k], k++) {
        uint32_t at = line_at[k];
        b[at] = (int16_t)clip16((k & 1u ? -x : x) + (y[k] - s) * 25 / 32);
        line_at[k] = at + 1u < LINE_LEN[k] ? at + 1u : 0u;
      }
      room_was = room_now, room_now = (y[0] - y[1] + y[2] - y[3]) * 2;
      mix[i] += room_was;
    }
    mix += c, in += c, n -= c;
  }
}

/* ---- PUMP: one hand on the whole beat. Past a level it lets a quarter through; the harder it holds, the more it gives back */
static int32_t pump_t, pump_env, pump_gain = 4096;
static uint32_t root(uint32_t x) {
  uint32_t r = 0;
  for (uint32_t b = 1u << 15; b; b >>= 1)
    if ((r + b) * (r + b) <= x) r += b;
  return r;
}
void hs_pump(int32_t *o, uint32_t n) {
  int32_t env = pump_env, gain = pump_gain;
  if (!pump_t && !pj.fx[FX_PUMP]) {
    pump_gain = 4096, pump_env = 0, pump_now = 0;
    return;
  }
  while (n) {
    uint32_t c = piece(n), i, g = 32768;
    int32_t t = slew(&pump_t, pj.fx[FX_PUMP], c), from = 30000 - t * 11 / 16, e = env >> 8, aim;
    if (e > from) { /* (from / env) to the power of 3/4 */
      uint32_t h = root(((uint32_t)from << 15) / (uint32_t)e << 15);
      g = h * root(h << 15) >> 15;
    }
    pump_now = (uint8_t)((32768u - g) * 100u >> 15);
    aim = (int32_t)(g >> 3) * (256 + (t * PUMP_BACK >> 14)) >> 8;
    if (t < 5120) aim = 4096 + (aim - 4096) * t / 5120; /* the first fifth brings it in, so 0 lets go softly */
    for (i = 0; i < c; i++) {
      int32_t x = o[i], a;
      x = x > 160000 ? 160000 : x < -160000 ? -160000 : x, a = x < 0 ? -x : x;
      env += a * 256 > env ? (a * 256 - env) / 64 : (a * 256 - env) / 4096; /* on in 1.5 ms, off in 90 */
      gain += (aim - gain) / 16;
      o[i] = a < 3 ? 0 : x * gain / 4096; /* what rounding leaves behind is not to be turned up */
    }
    o += c, n -= c;
  }
  pump_env = env, pump_gain = gain;
}

/* ---- the machines. 60: 40 kHz with no smoothing between samples, 12-bit words behind a filter that hits its ceiling treble first
 * (the shape of DSB's own 60). 30K: taken down to 29.77 kHz and back. That alone
 * was within 1 dB either way, so DK also rolls off, gently, from about 4 kHz, and BR lifts all above about 3 kHz by up to 5 dB */
typedef struct {
  uint8_t is, w, w2;
  int32_t fade, v, d, kept;
  int32_t in[2u * IN_TAPS], tick[2u * OUT_TAPS]; /* newest first from w and w2, each kept twice, so a run never wraps */
  uint32_t ph;
} machine_t;
static machine_t mc[PARTS];
static void machine_clear(machine_t *m) {
  uint32_t k;
  m->v = m->d = m->kept = 0, m->ph = 0, m->w = m->w2 = 0;
  for (k = 0; k < 2u * IN_TAPS; k++) m->in[k] = 0;
  for (k = 0; k < 2u * OUT_TAPS; k++) m->tick[k] = 0;
}
static void sixty(machine_t *m, int32_t *o, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    m->ph += 400u;
    if (m->ph >= 441u) {
      int32_t x = clip16(o[i] * 3 / 2), v, q, d; /* driven, as people did */
      m->ph -= 441u;
      v = x * 19339 / 1024 - m->v * 1124 / 16384; /* in 1/8 */
      q = v - m->v * 1265 / 2048;
      q = (q + (q < 0 ? -64 : 64)) / 128 * 128;
      q = q > 262016 ? 262016 : q < -262144 ? -262144 : q;
      m->v = v;
      d = q + m->d * 1265 / 2048;
      x = (d + m->d * 1124 / 16384) * 867 / 16384;
      m->d = d;
      m->kept = clip16(x) * 21845 / 32768;
    }
    o[i] = m->kept;
  }
}
static void thirty(machine_t *m, int32_t *o, uint32_t n) {
  const int16_t(*out)[OUT_TAPS] = T_OUT + (m->is == 3u ? 40u : 0u);
  uint32_t ph = m->ph, w = m->w, w2 = m->w2, i, k;
  int32_t v = m->v, dark = m->is == 2u; /* in 1/16 */
  for (i = 0; i < n; i++) {
    int32_t x = o[i], y = 2048;
    const int32_t *h;
    const int16_t *c;
    w = (w ? w : IN_TAPS) - 1u;
    m->in[w] = m->in[w + IN_TAPS] = (x > 98303 ? 98303 : x < -98303 ? -98303 : x) >> 2;
    ph += 27u;
    if (ph >= 40u) { /* the sampler takes one; ph / 27 of a frame ago */
      ph -= 40u, c = T_IN[ph * 40u / 27u], h = m->in + w;
      for (k = 0; k < IN_TAPS; k += 4u) y += h[k] * c[k] + h[k + 1u] * c[k + 1u] + h[k + 2u] * c[k + 2u] + h[k + 3u] * c[k + 3u];
      w2 = (w2 ? w2 : OUT_TAPS) - 1u, m->tick[w2] = m->tick[w2 + OUT_TAPS] = y >> 14;
    }
    c = out[ph], h = m->tick + w2, y = 2048;
    for (k = 0; k < OUT_TAPS; k += 4u) y += h[k] * c[k] + h[k + 1u] * c[k + 1u] + h[k + 2u] * c[k + 2u] + h[k + 3u] * c[k + 3u];
    y >>= 8;
    if (dark) v += (y - v) * 9 / 16, y = v;
    else v += (y - v) * 5 / 16, y += y - v;
    o[i] = y / 16;
  }
  m->v = v, m->ph = ph, m->w = (uint8_t)w, m->w2 = (uint8_t)w2;
}
static void through(machine_t *m, int32_t *o, uint32_t n) {
  if (m->is == 1u) sixty(m, o, n);
  else if (m->is) thirty(m, o, n);
}
void hs_machine(uint32_t p, int32_t *o, uint32_t n) {
  machine_t *m = &mc[p];
  uint8_t to = pj.machine[p] < MACHINES ? pj.machine[p] : 0u;
  while (n && (m->is != to || m->fade < 64)) { /* another machine: out and in again in 3 ms */
    if (m->is == to) m->fade++;
    else if (--m->fade <= 0) m->is = to, m->fade = 0, machine_clear(m);
    through(m, o, 1);
    *o = *o * m->fade / 64;
    o++, n--;
  }
  through(m, o, n);
}

void hs_quiet(void) { /* loop(), muted: nothing left ringing */
  uint32_t i;
  for (i = 0; i < 2u; i++) tu[i].low = 0;
  for (i = 0; i < MOD_N; i++) mod_buf[i] = 0;
  for (i = 0; i < ROOM_AP; i++) ap_buf[i] = 0;
  for (i = 0; i < ROOM_N; i++) room[i] = 0;
  for (i = 0; i < 4u; i++) room_lp[i] = 0;
  room_half = room_low = room_now = room_was = pump_env = 0, pump_gain = 4096;
  for (i = 0; i < PARTS; i++) machine_clear(&mc[i]), mc[i].fade = 64, mc[i].is = pj.machine[i] < MACHINES ? pj.machine[i] : 0u;
}
