/* SPDX-License-Identifier: GPL-3.0-only */
/* The sound: recording, four parts, the sequencer. All of it in the audio interrupt; loop() only sends events and
 * changes single bytes of the project. */
#include "dsb.h"
#include "kit.h"

project_t pj;
uint8_t take[TAKE_B] POOL;
uint16_t env[ENV_N];
volatile uint32_t samples;
volatile uint8_t mode, muted, playing, rec_on, monitor, now_step;
volatile uint32_t rec_gaps, usb_blocks, soak_short, in_peak, late_events;
volatile uint16_t meter[PARTS];
volatile uint8_t pad_flash[PADS + CHOPS];
volatile uint8_t punch;

static uint32_t rnd(void) { /* the interrupt's own: random32 belongs to loop() */
  static uint32_t s = 2463534242u;
  s ^= s << 13, s ^= s >> 17, s ^= s << 5;
  return s;
}

/* ---- recording: 44.1 kHz stereo -> 22.05 kHz mono -> ADPCM */
static adpcm_t rec;
static uint8_t was_take[17u * BLK_B]; /* the start of the take before this one: all a take under 4096 samples writes over */
static uint16_t was_env[34];
static uint32_t was_n;
void take_back(void) { /* loop(), muted */
  uint32_t i;
  for (i = 0; i < sizeof was_take; i++) take[i] = was_take[i];
  for (i = 0; i < 34u; i++) env[i] = was_env[i];
  samples = was_n;
}
static void record(const int32_t *in, uint32_t frames) {
  static uint8_t begun; /* USB sound is on: its first packet, 49 frames at most, may still be the last sound's */
  static int32_t h[6u + 256u];
  uint32_t i, at = samples;
  int32_t peak = 0;
  for (i = 0; i < 6u; i++) h[i] = h[256u + i];
  for (i = 0; i < frames; i++) {
    int32_t x = in && (begun || i >= 49u) ? (in[2u * i] + in[2u * i + 1u]) / 2 : 0, a = x < 0 ? -x : x;
    h[6u + i] = x;
    peak = a > peak ? a : peak;
  }
  begun = in != 0;
  if (mode == ARMED) {
    if (peak < 600) return;
    for (i = 0; i < sizeof was_take; i++) was_take[i] = take[i]; /* a take too short to keep gives these back */
    for (i = 0; i < 34u; i++) was_env[i] = env[i];
    was_n = at;
    at = 0, rec = (adpcm_t){0, 0}, rec_gaps = 0;
    mode = RECORDING;
  }
  if (!in) rec_gaps++;
  env[at / 128u] = (uint16_t)peak;
  for (i = 0; i < frames; i += 2u, at++) {
    /* ponytail: a 7-tap half-band; a longer one if hats alias audibly */
    int32_t *x = h + i, y = (16 * x[3] + 9 * (x[2] + x[4]) - (x[0] + x[6])) >> 5;
    ad_put(take, at, &rec, y > 32767 ? 32767 : y < -32768 ? -32768 : y);
  }
  samples = at;
  if (at >= TAKE_N) mode = RECORDED;
}

/* 16 chops: the strongest rises in level, at least 46 ms apart; with fewer hits than that, halve the longest piece */
void find_chops(void) {
  static uint16_t rise[ENV_N];
  uint32_t n = samples / 128u, i, j, top = 0, floor, at[CHOPS];
  for (i = 0; i < n; i++) {
    uint32_t was = i > 1u && env[i - 2u] > env[i - 1u] ? env[i - 2u] : i ? env[i - 1u] : 0u;
    rise[i] = (uint16_t)(i >= 8u && env[i] > was ? env[i] - was : 0u);
    top = rise[i] > top ? rise[i] : top;
  }
  floor = top / 6u;
  at[0] = 0;
  for (j = 1; j < CHOPS; j++) {
    uint32_t best = 0, x = 0, k;
    for (i = 0; i < n; i++)
      if (rise[i] > best) best = rise[i], x = i;
    if (best > floor) {
      for (i = x > 7u ? x - 7u : 0u; i < x + 8u && i < n; i++) rise[i] = 0;
      x *= 128u;
    } else {
      uint32_t len = 0;
      for (k = 0; k < j; k++) {
        uint32_t end = k + 1u < j ? at[k + 1u] : samples;
        if (end - at[k] > len) len = end - at[k], x = at[k] + len / 2u;
      }
    }
    for (k = j; k && at[k - 1u] > x; k--) at[k] = at[k - 1u];
    at[k] = x;
  }
  for (j = 0; j < CHOPS; j++) pj.chop[j] = (chop_t){at[j], j + 1u < CHOPS ? at[j + 1u] : samples, 0, 100, {0, 0}};
}

/* ---- drums: one voice a sound */
static struct {
  const int16_t *s;
  uint32_t len, at; /* half samples */
  int32_t gain;
  uint8_t step;
} dr[PADS];
static int32_t duck; /* Q15: the kick just hit */
static void hit(uint32_t p, uint32_t vel) {
  uint32_t k = pj.kit < KITS ? pj.kit : 0u;
  dr[p].s = KIT[k][p].s, dr[p].len = KIT[k][p].n * 2u, dr[p].step = KIT[k][p].step;
  dr[p].at = 0, dr[p].gain = (int32_t)(vel * pj.pad_level[p] * 2u);
  if (p == 2u) dr[3].gain = 0; /* the closed hat stops the open one */
  if (p == 0u) duck = 32767;
  pad_flash[p] = 20;
}
static void drums(int32_t *o, uint32_t n) {
  for (uint32_t p = 0; p < PADS; p++) {
    const int16_t *s = dr[p].s;
    uint32_t len = dr[p].len, at = dr[p].at, st = dr[p].step;
    int32_t g = dr[p].gain;
    if (!g) continue;
    for (uint32_t i = 0; i < n; i++, at += st) {
      if (at >= len - 2u) {
        dr[p].gain = 0;
        break;
      }
      int32_t x = s[at >> 1];
      if (at & 1u) x = (x + s[(at >> 1) + 1u]) / 2;
      o[i] += (x * g) >> 15;
    }
    dr[p].at = at;
  }
}

/* ---- the sample: a new chop stops the last one, with a short fade so neither clicks */
#define CUTS 4u
static const uint32_t SEMI[25] = {16384, 17358, 18390, 19484, 20643, 21870, 23170, 24548, 26008, 27554, 29193, 30929, 32768,
                                  34716, 36781, 38968, 41285, 43740, 46341, 49097, 52016, 55109, 58386, 61858, 65536};
static struct {
  adpcm_t s;
  uint32_t at, end, frac, step;
  int32_t a, b, fade, rel, gain;
  uint8_t on;
} cu[CUTS];
static uint32_t cut_next;
static uint8_t soak;
static void chop_play(uint32_t c, uint32_t vel) {
  chop_t k = pj.chop[c];
  uint32_t v, i;
  if (k.end > samples) k.end = samples;
  if (k.start >= k.end) return;
  for (v = 0; v < CUTS; v++)
    if (cu[v].on && !cu[v].rel) cu[v].rel = 64;
  if (!soak) scratch_stop(0);
  v = cut_next++ % CUTS;
  cu[v].s = (adpcm_t){0, 0};
  for (i = k.start & ~(BLK_N - 1u); i < k.start; i++) ad_get(take, i, &cu[v].s); /* from the block's start: up to 255 */
  cu[v].at = k.start, cu[v].end = k.end, cu[v].frac = 0;
  cu[v].step = SEMI[k.pitch < -12 ? 0 : k.pitch > 12 ? 24 : k.pitch + 12];
  cu[v].a = cu[v].b = cu[v].fade = cu[v].rel = 0;
  cu[v].gain = (int32_t)(vel * k.level * 3u); /* 100, 100: just under 1 */
  cu[v].on = 1;
  pad_flash[PADS + c] = 20;
}
static void cuts(int32_t *o, uint32_t n) {
  static uint32_t wow, flutter;
  int32_t bend; /* tape: a slow drift and a fast shiver, up to 2 % */
  wow += n * 68000u, flutter += n * 640000u;
  bend = (sine(wow) * 3 + sine(flutter)) / 4 * pj.wobble / 10000;
  for (uint32_t v = 0; v < CUTS; v++) {
    uint32_t step = cu[v].step + (uint32_t)((int32_t)(cu[v].step >> 4) * bend / 1024);
    for (uint32_t i = 0; cu[v].on && i < n; i++) {
      cu[v].frac += step;
      while (cu[v].frac >= 65536u) {
        if (cu[v].at >= cu[v].end) {
          cu[v].on = 0;
          break;
        }
        cu[v].frac -= 65536u;
        cu[v].a = cu[v].b;
        cu[v].b = ad_get(take, cu[v].at++, &cu[v].s);
      }
      if (!cu[v].on) break;
      int32_t x = cu[v].a + (((cu[v].b - cu[v].a) * (int32_t)(cu[v].frac >> 2)) >> 14);
      uint32_t left = cu[v].end - cu[v].at;
      if (cu[v].fade < 32) x = (x * ++cu[v].fade) >> 5;
      if (left < 32u) x = (x * (int32_t)left) >> 5;
      if (cu[v].rel) {
        x = (x * cu[v].rel) >> 6;
        if (!--cu[v].rel) cu[v].on = 0;
      }
      o[i] += (x * cu[v].gain) >> 15;
    }
  }
}

/* the dirt on the sample: a 12-bit sampler and worse, then a worn record */
static uint8_t dust_on; /* the record only crackles while it turns */
static void dirt(int32_t *o, uint32_t n) {
  static int32_t kept, lp, low, pop;
  static uint32_t hold;
  uint32_t every = 2u + pj.grit / 20u, sh = 3u + pj.grit / 15u, i;
  int32_t soft = 256 - (int32_t)pj.vinyl * 3 / 2, v = pj.vinyl;
  if (pj.grit)
    for (i = 0; i < n; i++) {
      if (++hold >= every) hold = 0, kept = (int32_t)((uint32_t)((o[i] + (1 << sh >> 1)) >> sh) << sh);
      o[i] = kept;
    }
  if (!v) return;
  for (i = 0; i < n; i++) {
    int32_t x = o[i];
    lp += ((x - lp) * soft) >> 8;
    low += (x * 16 - low) >> 6; /* below about 110 Hz, times 16 */
    x = lp + (((low >> 4) * v) >> 7);
    if (dust_on) {
      uint32_t r = rnd();
      if ((r & 0xFFFFu) < (uint32_t)v / 12u) pop = (int32_t)(r >> 16) * v / 640 - v * 51;
      x += pop + (((int32_t)(r >> 16) - 32768) * v >> 15);
      pop -= pop / 4;
    }
    o[i] = x;
  }
}

/* echo: three sixteenths behind, darker each time. 22 kHz */
#define ECHO_N 20000u
static int16_t echo_buf[ECHO_N] POOL;
static void echo(int32_t *mix, const int32_t *in, uint32_t n) {
  static uint32_t w, odd;
  static int32_t half_in, lp, now, before;
  uint32_t d = 3u * 661765u / tempo() / 2u, i;
  if (d >= ECHO_N) d = ECHO_N - 1u;
  for (i = 0; i < n; i++, odd ^= 1u) {
    if (!odd) {
      half_in = in[i];
    } else {
      int32_t y = echo_buf[w >= d ? w - d : w + ECHO_N - d], x;
      lp += (y - lp) * 5 / 8;
      x = ((half_in + in[i]) / 2 * pj.echo) / 160 + lp * 7 / 16;
      if (x > -4 && x < 4) x = 0; /* so it ends */
      echo_buf[w] = (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
      w = w + 1u < ECHO_N ? w + 1u : 0u;
      before = now, now = y;
    }
    mix[i] += odd ? now : (before + now) / 2;
  }
}

/* punch-in effects on the whole beat, while a key is held: repeat a sixteenth, close a filter, stop the tape */
#define RING 16384u
#define STOP_LEN 28672u /* 0.65 s to a standstill: it falls 14,336 frames behind, inside the ring */
static int16_t ring[RING] POOL;
static int32_t punches(int32_t x) {
  static uint32_t w, at, len, frac, t, back, wet;
  static uint8_t was;
  static int32_t lo, bd, cut = 3600 << 8;
  uint32_t p = punch, now = p & P_STOP ? P_STOP : p & P_REPEAT;
  if (now != was) {
    len = 661765u / tempo(), t = 0, frac = 0, back = 0;
    while (len > RING) len /= 2u; /* a clock slower than 41 */
    at = now == P_REPEAT ? w - len : w;
    was = (uint8_t)now;
  }
  if (now != P_REPEAT) ring[w++ % RING] = (int16_t)x;
  if (now == P_REPEAT) {
    uint32_t edge = t < len - t ? t : len - t;
    x = ring[(at + t) % RING];
    if (edge < 64u) x = x * (int32_t)edge / 64;
    if (++t >= len) t = 0;
  } else if (now == P_STOP) {
    uint32_t rate = t < STOP_LEN ? 65536u - t * 16u / 7u : 0u;
    int32_t a = ring[at % RING], b = ring[(at + 1u) % RING];
    if (at + 1u >= w) b = a;
    x = a + (((b - a) * (int32_t)(frac >> 2)) >> 14);
    x = (x * (int32_t)(rate > 8192u ? 8192u : rate)) >> 13;
    frac += rate, at += frac >> 16, frac &= 0xFFFFu;
    if (t < STOP_LEN) t++;
  } else if (back < 128u) {
    x = x * (int32_t)++back / 128;
  }
  if (p & P_FILTER) {
    cut -= (cut - (190 << 8)) >> 12;
    if (wet < 128u) wet++;
  } else if (wet) {
    cut += ((3600 << 8) - cut + 4095) >> 10;
    if (cut > 3400 << 8) wet--;
  }
  if (wet) {
    int32_t f = cut >> 8;
    lo += (f * bd) >> 12;
    bd += (f * (x - lo - (bd * 5 >> 3))) >> 12;
    x += (lo - x) * (int32_t)wet / 128;
  } else {
    lo = x, bd = 0;
  }
  return x;
}

/* ---- FM: a sine bending a sine. amp and idx are Q20 levels that fall every 16 frames; g follows amp without steps */
typedef struct {
  uint32_t ph, mph, inc, minc;
  int32_t amp, g, idx, peak, wait;
  uint32_t fall, ifall, rise;
  uint8_t note, on, held, sound, tick;
} fm_t;
static uint32_t rate(uint32_t decay) { return 4u + (100u - decay) * (100u - decay) / 60u; } /* it falls to a third in 6 s at 100, 1.5 s at 50, 0.14 s at 0 */
#define FULL (1 << 20)

#define KVOX 8u
static fm_t kv[KVOX];
static uint32_t tink[KVOX];
static void key_on(uint32_t note, uint32_t wait, uint32_t held) {
  uint32_t v, best = 0, score = ~0u;
  for (v = 0; v < KVOX; v++) { /* a free voice, else a released one, else the quietest */
    uint32_t s = kv[v].on ? (uint32_t)kv[v].g + (kv[v].held ? 0x40000000u : 0u) : 0u;
    if (kv[v].on && kv[v].note == note) s = 1u;
    if (s < score) score = s, best = v;
  }
  fm_t *k = &kv[best];
  uint32_t tone = pj.ktone;
  k->sound = pj.ksound, k->note = (uint8_t)note, k->held = (uint8_t)(1u + held), k->on = 1, k->wait = (int32_t)wait;
  k->inc = note_inc((int)note), k->ph = k->mph = 0;
  k->minc = k->sound == K_BELL ? k->inc / 2u * 7u : k->sound == K_ORGAN ? k->inc * 2u : k->inc;
  k->peak = k->sound == K_PAD ? FULL / 2 : k->sound == K_ORGAN ? FULL / 3 : FULL / 2;
  k->idx = (int32_t)(tone * (k->sound == K_BELL ? 4200u : k->sound == K_PAD ? 5200u : 6000u));
  k->ifall = k->sound == K_BELL ? 26u : k->sound == K_PAD ? 3u : 60u;
  k->fall = k->sound == K_ORGAN || k->sound == K_PAD ? 0u : rate(pj.kdecay);
  k->rise = 4096u / (1u + pj.kattack * (k->sound == K_PAD ? 20u : 5u)); /* up to 0.2 s to the top, a pad 0.75 s */
  if (!k->rise) k->rise = 1;
  k->amp = 0, k->tick = 0; /* g is kept: a stolen voice slides, it doesn't click */
  tink[best] = k->sound == K_TINE ? 9000u + tone * 60u : 0u;
}
static void keys_off(uint32_t note, uint32_t held) { /* note 0: every one the sequencer holds */
  for (uint32_t v = 0; v < KVOX; v++)
    if (kv[v].held == 1u + held && (!note || kv[v].note == note)) kv[v].held = 0;
}
static void fm_env(fm_t *k, uint32_t off_rate) { /* every 16 frames */
  if (!k->held && !k->rise) { /* a quick tap, or the end of a rolled chord, still gets its attack */
    k->amp -= (int32_t)(((uint32_t)k->amp >> 4) * off_rate >> 12) + 64;
    if (k->amp < 0) k->amp = 0;
    if (!k->amp && k->g < 256) k->on = 0, k->g = 0;
  } else if (k->rise) {
    k->amp += (int32_t)(((uint32_t)k->peak >> 8) * k->rise >> 4);
    if (k->amp >= k->peak) k->amp = k->peak, k->rise = 0;
  } else {
    k->amp -= (int32_t)(((uint32_t)k->amp >> 4) * k->fall >> 12);
  }
  k->idx -= (int32_t)(((uint32_t)k->idx >> 4) * k->ifall >> 12);
}
static void keys_play(int32_t *o, uint32_t n) {
  for (uint32_t v = 0; v < KVOX; v++) {
    fm_t *k = &kv[v];
    if (!k->on) continue;
    for (uint32_t i = 0; i < n; i++) {
      if (k->wait > 0) { /* rolled chords: later notes start later */
        k->wait--;
        continue;
      }
      if (!(k->tick++ & 15u)) {
        fm_env(k, k->sound == K_PAD ? 40u : k->sound == K_BELL ? 60u : 400u);
        tink[v] -= tink[v] >> 5;
        if (!k->on) break;
      }
      k->g += (k->amp - k->g) >> 5;
      int32_t x;
      k->mph += k->minc;
      if (k->sound == K_ORGAN) {
        x = (sine(k->ph) * 3 + sine(k->mph) * 2 + ((sine(k->mph + k->ph) * (int32_t)pj.ktone) >> 6)) >> 2;
      } else {
        int32_t m = (sine(k->mph) * (k->idx >> 5)) >> 15;
        x = sine(k->ph + ((uint32_t)m << 15));
        if (k->sound == K_TINE) x += (sine(k->ph * 14u) * (int32_t)tink[v]) >> 17;
        if (k->sound == K_PAD) x = (x + sine(k->ph + (k->ph >> 8) + ((uint32_t)m << 14))) >> 1;
      }
      k->ph += k->inc;
      o[i] += (x * (k->g >> 5)) >> 16;
    }
  }
}

static fm_t bs;
static uint32_t bs_to, bs_drop; /* the pitch it glides to; the 808's knock */
static void bass_on(uint32_t note, uint32_t held) {
  uint32_t glide = bs.on && bs.held && pj.bslide;
  bs_to = note_inc((int)note);
  bs.note = (uint8_t)note, bs.held = (uint8_t)(1u + held), bs.sound = pj.bsound;
  if (glide) return;
  bs.inc = bs_to, bs.on = 1, bs.tick = 0;
  if (bs.g < 4096) bs.ph = bs.mph = 0;
  bs.amp = 0, bs.peak = FULL, bs.rise = 2048;
  bs.idx = (int32_t)(pj.btone * (bs.sound == B_ROUND ? 7000u : 3000u));
  bs.ifall = bs.sound == B_ROUND ? 45u : 0u;
  bs.fall = bs.sound == B_SUB ? 0u : rate(pj.bdecay);
  bs_drop = bs.sound == B_808 ? 65536u : 0u;
}
static void bass_play(int32_t *o, uint32_t n) {
  int32_t drive = 32768 + (int32_t)pj.btone * 700;
  if (!bs.on) {
    duck -= duck >> 3;
    return;
  }
  for (uint32_t i = 0; i < n; i++) {
    if (!(bs.tick++ & 15u)) {
      fm_env(&bs, bs.sound == B_808 ? 150u : 500u);
      bs_drop -= bs_drop >> 5;
      int32_t d = (int32_t)(bs_to - bs.inc);
      bs.inc += (uint32_t)(d / (int32_t)(1u + pj.bslide)); /* 100: about 40 ms */
      if (d > -(int32_t)pj.bslide && d < (int32_t)pj.bslide) bs.inc = bs_to;
      if (!bs.on) break;
    }
    bs.g += (bs.amp - bs.g) >> 5;
    int32_t x;
    if (bs.sound == B_808) {
      x = sine(bs.ph) >> 1;
      x = (x * (drive >> 6)) >> 9; /* past full scale it rounds off: the grit of a pushed 808 */
      if (x > 12000) x = 12000 + (x - 12000) / 3;
      if (x < -12000) x = -12000 + (x + 12000) / 3;
      x = x * 3 / 2;
    } else {
      bs.mph += bs.sound == B_SUB ? bs.inc * 2u : bs.inc;
      x = sine(bs.ph + ((uint32_t)((sine(bs.mph) * (bs.idx >> 5)) >> 15) << 15));
    }
    bs.ph += bs.inc + (bs.inc >> 8) * (bs_drop >> 7);
    x = (x * (bs.g >> 5)) >> 15;
    o[i] += x - ((((x * (duck >> 5)) >> 10) * (int32_t)pj.bduck) >> 7) * 5 / 4;
    duck -= (duck + 2047) >> 11; /* about 50 ms */
  }
}

/* ---- the sequencer */
static int32_t left;        /* frames to the next step */
static uint32_t step_len;   /* of this step */
static uint8_t bass_gate, keys_gate;
static uint8_t skip[PARTS], skip_pad; /* just recorded ahead of the beat: already heard */
static uint8_t kr_step = 0xFF, kr_age, bn_step = 0xFF, bn_note, kn_step[4], kn_note[4];
static uint32_t cur, soak_n;
volatile uint8_t play_pat, next_pat, song_at = 0xFF;
static uint8_t song_rep, fresh; /* fresh: play was just pressed */
static uint32_t pass;           /* times round, for undo */
static int32_t due, rest;       /* following a clock: ticks x 100 from the last one to the next step; a pair of steps' second part */
static uint8_t locked, paused;  /* the steps are counted in ticks; the clock's Stop, not PLAY, stopped it */
static uint8_t was_at, was_rep, was_pat; /* the place in the song it stopped at */
pat_t more[PATS - 1u];

/* ---- undo: what a pattern was before each of the last changes. Undo swaps it with what is there, so redo is the same swap */
#define UNDO 8u
static struct {
  pat_t p;
  uint8_t pat, bars;
} un[UNDO];
static uint32_t un_base, un_at, un_n, un_pass = ~0u, un_pat;
static volatile uint8_t un_busy; /* loop() is in here: the interrupt keeps out */
static uint32_t un_slot(uint32_t i) { return (un_base + i) % UNDO; }
static void keep_now(uint32_t pat) {
  uint32_t k;
  if (un_at == UNDO) un_base = un_slot(1), un_at--;
  k = un_slot(un_at);
  un[k].p = *pat_at(pat), un[k].pat = (uint8_t)pat, un[k].bars = *bars_at(pat);
  un_n = ++un_at;
}
#define LOCK un_busy = 1; __asm__ volatile("" ::: "memory")
#define UNLOCK __asm__ volatile("" ::: "memory"); un_busy = 0
void keep(uint32_t pat) {
  LOCK;
  keep_now(pat);
  UNLOCK;
}
int undo(int back) {
  uint32_t i, k;
  uint8_t *a, *b, x;
  LOCK;
  if (back ? !un_at : un_at == un_n) {
    UNLOCK;
    return -1;
  }
  if (back) un_at--;
  k = un_slot(un_at);
  a = (uint8_t *)&un[k].p, b = (uint8_t *)pat_at(un[k].pat);
  for (i = 0; i < sizeof(pat_t); i++) x = a[i], a[i] = b[i], b[i] = x;
  b = bars_at(un[k].pat), x = *b, *b = un[k].bars, un[k].bars = x;
  if (!back) un_at++;
  un_pass = ~0u; /* what is played next is a new change */
  UNLOCK;
  return un[k].pat;
}
uint32_t undo_left(int back) { return back ? un_at : un_n - un_at; }
void undo_clear(void) { un_at = un_n = 0; }
void each_pat(void (*f)(pat_t *p)) {
  uint32_t i;
  LOCK;
  for (i = 0; i < PATS; i++) f(pat_at(i));
  for (i = 0; i < un_n; i++) f(&un[un_slot(i)].p);
  UNLOCK;
}
static void rec_mark(uint32_t pat, uint32_t s, uint32_t ahead) { /* a take can be undone one time round at a time */
  uint32_t n = pass + (ahead && !s);
  if ((n == un_pass && pat == un_pat) || un_busy) return;
  keep_now(pat), un_pass = n, un_pat = pat;
}

/* hits that fall behind the beat wait here: eight drums, the chop, the bass */
enum { L_CHOP = PADS, L_BASS, LATE };
static struct {
  int32_t wait;
  uint8_t on, what, vel;
} soon[LATE];
static grid_t grid(void) { return (grid_t){playing && !soak, (uint32_t)left, step_len}; }
static void scratch_now(uint32_t move, uint32_t vel, uint32_t held) {
  grid_t g = grid();
  if (held) soon[L_CHOP].on = 0; /* a late chop must not end it */
  for (uint32_t v = 0; v < CUTS; v++)
    if (!soak && cu[v].on && !cu[v].rel) cu[v].rel = 64;
  scratch(move, vel, held, &g);
}
static void fire(uint32_t i) {
  soon[i].on = 0;
  if (i < PADS) hit(i, soon[i].vel);
  else if (i == L_CHOP && soon[i].what >= CHOPS) scratch_now(soon[i].what - CHOPS, soon[i].vel, 0);
  else if (i == L_CHOP) chop_play(soon[i].what, soon[i].vel);
  else bass_on(soon[i].what, 0);
}
static int32_t wander(void) { return (int32_t)((rnd() >> 16) * pj.loose * 6u >> 16); } /* up to 14 ms */
static void later(uint32_t i, uint32_t what, uint32_t vel, uint32_t ms) {
  soon[i].what = (uint8_t)what, soon[i].vel = (uint8_t)(vel - ((vel * pj.loose >> 8) * (rnd() >> 24) >> 8));
  soon[i].wait = (int32_t)(ms * 44u) + (pj.loose ? wander() : 0), soon[i].on = 1;
  if (soon[i].wait > (int32_t)step_len - 64) soon[i].wait = (int32_t)step_len - 64; /* never past the next step */
  if (!soon[i].wait) fire(i);
}
static uint32_t steps(void) { return *bars_at(play_pat) * 16u; }
static uint8_t length_from(uint32_t from);
static void halt(void) {
  uint32_t i;
  playing = 0, rec_on = 0, bass_gate = keys_gate = 0;
  song_at = 0xFF, next_pat = play_pat;
  keys_off(0, 0);
  if (bs.held == 1u) bs.held = 0;
  for (i = 0; i < LATE; i++) soon[i].on = 0;
  scratch_stop(0);
  for (i = 0; i < CUTS; i++)
    if (cu[i].on && !cu[i].rel) cu[i].rel = 64;
}
static uint32_t song_go(uint32_t first) { /* the next pattern of the song + 1, 0: it is over */
  uint32_t at = song_at;
  if (first || at >= PLACES) at = 0, song_rep = 0;
  else if (pj.song[at] && ++song_rep <= (pj.song[at] - 1u) / 4u) {}
  else if (song_rep = 0, ++at >= PLACES || !pj.song[at]) {
    if (pj.song_stop) return 0;
    at = 0;
  }
  song_at = (uint8_t)at;
  return 1u + (pj.song[at] - 1u) % 4u;
}
static uint32_t coming(void) { /* the pattern after this one, where a hit just ahead of the turn belongs */
  uint32_t to = next_pat;
  uint8_t at = song_at, rep = song_rep;
  if (fresh) return play_pat;
  if (pj.song_on && pj.song[0]) {
    to = song_go(0), to = to ? to - 1u : play_pat;
    song_at = at, song_rep = rep;
  }
  return to;
}
static uint32_t go_round(uint32_t first) { /* 0: the song is over */
  uint32_t to = next_pat, i;
  if (pj.song_on && pj.song[0]) {
    to = song_go(first);
    if (!to) return 0;
    next_pat = (uint8_t)--to; /* leaving the song stays here */
  } else {
    song_at = 0xFF;
  }
  if (to != play_pat && !first) { /* notes held over the change end in the pattern they began in. Skip: already of the new one */
    pat_t *pl = pat_at(play_pat);
    if (rec_on && bn_step != 0xFFu && !skip[BASS]) pl->bass_len[bn_step] = length_from(bn_step);
    if (!skip[BASS]) bn_step = 0xFF;
    for (i = 0; i < 4u; i++)
      if (!skip[KEYS] || kn_step[i]) {
        if (rec_on && kn_note[i]) pl->keys_len[kn_step[i]] = length_from(kn_step[i]);
        kn_note[i] = 0;
      }
    if (!skip[KEYS]) kr_step = 0xFF;
  }
  play_pat = (uint8_t)to;
  return 1;
}
static void step_on(void) {
  uint32_t s = (cur + 1u) % steps(), base = locked ? sync_len * 3u / 8u : 661765u / pj.bpm, odd = s & 1u, p, i;
  pat_t *pl;
  if (!s) {
    if (!fresh && !soak && !go_round(0)) {
      halt(), left = 1 << 20;
      return;
    }
    fresh = 0, pass++;
  }
  pl = pat_at(play_pat);
  cur = s, now_step = (uint8_t)s;
  step_len = odd ? 2u * base - 2u * base * pj.swing / 100u : 2u * base * pj.swing / 100u;
  left = (int32_t)step_len;
  if (!odd) rest = 1200 - 12 * pj.swing;
  if (locked) due += odd ? rest : 1200 - rest; /* a pair is always 12 ticks: nothing adds up to a drift */
  if (bass_gate && !--bass_gate && bs.held == 1u && !(pj.bslide && pl->bass[s] && !(pj.mute & 4u))) bs.held = 0;
  if (keys_gate && !--keys_gate) keys_off(0, 0);
  if (rec_on && !(s & 3u)) hit(5, s & 15u ? 40u : 75u); /* the click: the rim */
  if (kr_age) kr_age--;
  if (soak) { /* the worst this engine can be asked for, every step */
    for (p = 0; p < PADS; p++) hit(p, 60);
    chop_play(soak_n % CHOPS, 60);
    pj.chop[(soak_n + 1u) % CHOPS].pitch = 12;
    bass_on(33u + soak_n % 5u, 0), bass_gate = 1;
    for (i = 0; i < 4u; i++) key_on(57u + i * 4u + soak_n % 3u, 0, 0);
    if (soak_n % 16u == 0u) scratch_now(soak_n & 16u ? 13u : 11u, 60, 1);
    soak_n++;
    punch = P_FILTER | (soak_n & 8u ? P_REPEAT : 0u);
    return;
  }
  if (!(pj.mute & 1u))
    for (p = 0; p < PADS; p++)
      if (pl->drum[p][s] && !(skip_pad >> p & 1u)) later(p, 0, pl->drum[p][s], p == 1u || p == 4u || p == 5u ? pj.late[0] : p == 0u || p == 6u ? 0u : pj.late[1]);
  skip_pad = 0;
  if (!(pj.mute & 2u) && pl->cut[s] && !skip[SAMPLE] && !scratch_held()) later(L_CHOP, pl->cut[s] - 1u, pl->cut_vel[s], 0);
  if (!(pj.mute & 4u) && pl->bass[s] && !skip[BASS]) { /* a bass note that reaches the next one slides into it */
    later(L_BASS, pl->bass[s] < 24u ? pl->bass[s] + 12u : pl->bass[s], /* a change of key can take it too low to hear */
          100, pj.late[2]);
    bass_gate = pl->bass_len[s];
  }
  if (!(pj.mute & 8u) && pl->keys[s][0] && !skip[KEYS]) {
    uint32_t late = pj.loose ? (uint32_t)wander() : 0u;
    keys_off(0, 0);
    for (i = 0; i < 4u; i++)
      if (pl->keys[s][i]) key_on(pl->keys[s][i], i * pj.roll * 88u + late, 0);
    keys_gate = pl->keys_len[s];
  }
  skip[SAMPLE] = skip[BASS] = skip[KEYS] = 0;
}
static uint32_t near_step(uint32_t *ahead) { /* where a hit played now belongs */
  *ahead = (uint32_t)left < step_len / 2u;
  return *ahead ? (cur + 1u) % steps() : cur;
}
static uint8_t length_from(uint32_t from) {
  uint32_t n = steps(), d = (cur + n - from) % n + ((uint32_t)left < step_len / 2u);
  return (uint8_t)(d ? d > 32u ? 32u : d : 1u);
}

static uint32_t taking(void) { return playing && rec_on && !soak && !(fresh && due > 300); } /* not while it waits for the bar */
static void begin(void) { /* from the top: now, or when a clock runs, on its next bar */
  uint32_t i;
  go_round(1);
  cur = steps() - 1u, left = 0, step_len = 1, fresh = 1;
  bass_gate = keys_gate = 0, skip_pad = 0;
  skip[SAMPLE] = skip[BASS] = skip[KEYS] = 0, kr_step = bn_step = 0xFF;
  for (i = 0; i < 4u; i++) kn_note[i] = 0;
  due = 0, paused = 0, locked = sync_on != 0u;
  if (locked) due = 100 * (int32_t)sync_wait(), left = sync_frames(due), step_len = sync_len * 3u / 8u;
  playing = 1;
}
/* a step may come a little before its tick is seen, not more; the first one never does */
static uint32_t waits(void) { return locked && due > (fresh ? 0 : 150); }
static const clock_event_t *ck;
static uint32_t ck_n;
static void follow(uint32_t at) { /* the clock's events, up to where the next step falls; left counts from at */
  for (; ck_n && (!playing || waits() || left > (int32_t)(ck->at - at)); ck++, ck_n--) {
    int32_t off = (int32_t)(ck->at - at);
    uint8_t r = rec_on;
    sync_event(ck->what, ck->at);
    switch (ck->what) {
      case CLOCK_TICK:
        if (!playing) break;
        if (locked) {
          due -= 100;
        } else { /* it was running by itself: its pairs of steps go to the nearest tick */
          int32_t o = cur & 1u ? 0 : rest;
          due = ((left - off) * 100 / (int32_t)(sync_len / 16u) + o + 50) / 100 * 100 - o, locked = 1;
        }
        left = off + sync_aim(left - off, due, fresh);
        break;
      case CLOCK_START:
        if (playing) halt(), rec_on = r;
        begin();
        break;
      case CLOCK_CONTINUE:
        if (playing) break;
        if (!paused) {
          begin();
          break;
        }
        if (play_pat == was_pat) song_at = was_at, song_rep = was_rep;
        paused = 0, locked = due > 0, playing = 1;
        break;
      default: /* stop */
        if (!playing) break;
        was_at = song_at, was_rep = song_rep, was_pat = play_pat;
        halt(), paused = 1;
        break;
    }
  }
}

static volatile struct {
  uint8_t type, a, b;
} ev[32];
static volatile uint32_t ev_w, ev_r;
void send(uint8_t type, uint8_t a, uint8_t b) {
  if (ev_w - ev_r >= 32u) {
    late_events++;
    return;
  }
  ev[ev_w & 31u].type = type, ev[ev_w & 31u].a = a, ev[ev_w & 31u].b = b;
  __asm__ volatile("" ::: "memory");
  ev_w++;
}
static void events(void) {
  uint32_t move;
  if (!rec_on) un_pass = ~0u;
  if (scratch_again(&move) && taking()) { /* held: each time round is a hit of its own */
    uint32_t ahead, s = near_step(&ahead), pat = ahead && !s ? coming() : play_pat;
    rec_mark(pat, s, ahead);
    pat_at(pat)->cut[s] = (uint8_t)(17u + move), pat_at(pat)->cut_vel[s] = 100, skip[SAMPLE] = (uint8_t)ahead, dirty = 1;
  }
  while (ev_r != ev_w) {
    uint32_t t = ev[ev_r & 31u].type, a = ev[ev_r & 31u].a, b = ev[ev_r & 31u].b, ahead, s, i;
    uint32_t rolling = taking();
    pat_t *was = pat_at(play_pat), *pl = was; /* notes begun before; the one played now */
    ev_r++;
    s = playing ? near_step(&ahead) : 0u;
    if (rolling && (t == E_DRUM || t == E_CHOP || t == E_SCR || t == E_BASS || t == E_KEY)) {
      uint32_t pat = ahead && !s ? coming() : play_pat;
      pl = pat_at(pat), rec_mark(pat, s, ahead);
    }
    switch (t) {
      case E_DRUM:
        hit(a, b);
        if (rolling) pl->drum[a][s] = (uint8_t)b, skip_pad |= (uint8_t)(ahead << a);
        break;
      case E_CHOP:
        chop_play(a, b);
        if (rolling) pl->cut[s] = (uint8_t)(a + 1u), pl->cut_vel[s] = (uint8_t)b, skip[SAMPLE] = (uint8_t)ahead;
        break;
      case E_SCR:
        scratch_now(a, b, 1);
        if (rolling && samples) pl->cut[s] = (uint8_t)(17u + a), pl->cut_vel[s] = (uint8_t)b, skip[SAMPLE] = (uint8_t)ahead;
        break;
      case E_SCR_OFF: scratch_off(a); break;
      case E_BASS:
        bass_on(a, 1);
        if (rolling && bn_step != 0xFFu && bn_step != s) was->bass_len[bn_step] = length_from(bn_step); /* played over: it ends here */
        if (rolling) pl->bass_len[s] = 1, pl->bass[s] = (uint8_t)a, skip[BASS] = (uint8_t)ahead, bn_step = (uint8_t)s, bn_note = (uint8_t)a;
        break;
      case E_BASS_OFF:
        if (bs.note == a && bs.held == 2u) bs.held = 0;
        if (rolling && bn_step != 0xFFu && bn_note == a) { /* let go before its step came: one step long */
          if (!skip[BASS]) was->bass_len[bn_step] = length_from(bn_step);
          bn_step = 0xFF;
        }
        break;
      case E_KEY: /* b: its place in the chord */
        key_on(a, b * pj.roll * 88u, 1);
        if (!rolling) break;
        if (kr_step != s || !kr_age) { /* a new chord on this step replaces what was there */
          for (i = 0; i < 4u; i++) {
            if (kn_note[i] && kn_step[i] != s) was->keys_len[kn_step[i]] = length_from(kn_step[i]);
            pl->keys[s][i] = 0, kn_note[i] = 0;
          }
          kr_step = (uint8_t)s, pl->keys_len[s] = 1;
        }
        kr_age = 2;
        for (i = 0; i < 4u && pl->keys[s][i]; i++) {}
        if (i < 4u) pl->keys[s][i] = (uint8_t)a, kn_note[i] = (uint8_t)a, kn_step[i] = (uint8_t)s;
        skip[KEYS] = (uint8_t)ahead;
        break;
      case E_KEY_OFF:
        keys_off(a, 1);
        for (i = 0; i < 4u; i++)
          if (rolling && a && kn_note[i] == a) {
            if (!skip[KEYS] || kn_step[i] != s) was->keys_len[kn_step[i]] = length_from(kn_step[i]);
            kn_note[i] = 0;
          }
        break;
      case E_PLAY:
        begin();
        break;
      case E_STOP:
        halt(), paused = 0;
        break;
      default: break;
    }
  }
}

static int32_t echo_in[256];
static int32_t room_in[256];
static void part_out(uint32_t p, int32_t *bus, int32_t *mix, uint32_t n) {
  int32_t g = pj.level[p] * 340, top = 0; /* 100: 1.04 */
  for (uint32_t i = 0; i < n; i++) {
    int32_t x = bus[i] > 98303 ? 98303 : bus[i] < -98303 ? -98303 : bus[i], a;
    x = ((x >> 1) * g) >> 14, a = x < 0 ? -x : x;
    top = a > top ? a : top;
    mix[i] += x;
    if (p == SAMPLE || p == KEYS) echo_in[i] += x;
    if (p == KEYS) room_in[i] = x;
    bus[i] = 0;
  }
  if (top > meter[p]) meter[p] = (uint16_t)(top > 32767 ? 32767 : top);
}
static void render(int32_t *mix, uint32_t n) {
  static int32_t bus[256];
  grid_t g = grid(); /* left is already that of the end of these frames */
  drums(bus, n), hs_machine(DRUMS, bus, n), part_out(DRUMS, bus, mix, n);
  for (uint32_t i = 0; i < n; i++) echo_in[i] = 0;
  cuts(bus, n), scratch_play(bus, n, &g), hs_machine(SAMPLE, bus, n), dirt(bus, n), part_out(SAMPLE, bus, mix, n);
  bass_play(bus, n), hs_machine(BASS, bus, n), hs_tube(0, bus, n), part_out(BASS, bus, mix, n);
  keys_play(bus, n), hs_machine(KEYS, bus, n), hs_tube(1, bus, n), hs_mod(bus, n), part_out(KEYS, bus, mix, n);
  echo(mix, echo_in, n), hs_space(mix, room_in, n), hs_pump(mix, n);
}

void audio(int32_t *out, uint32_t frames) {
  static int32_t mix[256];
  const int32_t *in = audio_in();
  uint32_t i, at = 0;
  int32_t top = 0;
  if (in) {
    usb_blocks++;
    for (i = 0; i < 2u * frames; i++) top = in[i] > top ? in[i] : -in[i] > top ? -in[i] : top;
  }
  if (top > (int32_t)in_peak) in_peak = (uint32_t)top;
  ck_n = (uint32_t)clock_events(&ck), sync_block(frames);
  if (!sync_on) { /* the clock went away: on at its own tempo */
    locked = 0;
    if (playing) due = 0;
  }
  if (muted || soak || mode != IDLE)
    for (; ck_n; ck++, ck_n--) sync_event(ck->what, ck->at);
  if (muted) return;
  if (in && monitor && mode != SOAK)
    for (i = 0; i < 2u * frames; i++) out[i] += in[i] * 3 / 4;
  if (mode == ARMED || mode == RECORDING) {
    record(in, frames);
    return;
  }
  for (i = 0; i < PADS + CHOPS; i++)
    if (pad_flash[i]) pad_flash[i]--;
  for (i = 0; i < PARTS; i++) meter[i] = (uint16_t)(meter[i] - (meter[i] >> 4));
  events();
  for (i = 0; i < frames; i++) mix[i] = 0;
  dust_on = playing || scratch_on();
  for (i = 0; i < CUTS; i++) dust_on |= cu[i].on;
  while (at < frames) {
    uint32_t n = frames - at;
    for (follow(at); playing && left <= 0 && !waits(); follow(at)) step_on();
    if (playing) {
      if (!waits() && (uint32_t)left < n) n = (uint32_t)left;
      for (i = 0; i < LATE; i++) {
        if (soon[i].on && soon[i].wait <= 0) fire(i);
        if (soon[i].on && (uint32_t)soon[i].wait < n) n = (uint32_t)soon[i].wait;
      }
      for (i = 0; i < LATE; i++) soon[i].wait -= (int32_t)n;
      left = left > (int32_t)n ? left - (int32_t)n : 0;
    }
    render(mix + at, n);
    at += n;
  }
  if (soak) {
    uint32_t on = bs.on;
    for (i = 0; i < KVOX; i++) on += kv[i].on;
    if (on < KVOX + 1u && soak_n > 4u) soak_short++;
  }
  for (i = 0; i < frames; i++) { /* the top quarter of the range bends: loud beats get dense, not broken */
    int32_t x = mix[i], a = x < 0 ? -x : x;
    if (a > 24000) a = 24000 + (a - 24000) * 8 / (8 + (a - 24000) / 1024), a = a > 32000 ? 32000 : a, x = x < 0 ? -a : a;
    if (a < 3) x = 0; /* what rounding leaves behind */
    x = punches(x);
    out[2u * i] += x, out[2u * i + 1u] += x;
  }
}

void silence(void) { /* loop(): everything stops, and stays muted */
  uint32_t i;
  muted = 1;
  __asm__ volatile("" ::: "memory");
  playing = rec_on = soak = 0;
  song_at = 0xFF, next_pat = play_pat, paused = locked = 0, due = 0;
  for (i = 0; i < PADS; i++) dr[i].gain = 0;
  for (i = 0; i < CUTS; i++) cu[i].on = 0;
  scratch_stop(1);
  for (i = 0; i < KVOX; i++) kv[i] = (fm_t){0};
  bs = (fm_t){0};
  for (i = 0; i < LATE; i++) soon[i].on = 0;
  for (i = 0; i < ECHO_N; i++) echo_buf[i] = 0;
  hs_quiet();
  punch = 0;
  bass_gate = keys_gate = 0;
  ev_r = ev_w;
}
void soak_begin(void) { /* the caller keeps and gives back pj */
  pj.sc_reach = 200, pj.sc_speed = 2; /* the fastest scratch there is */
  for (uint32_t i = 0; i < 4u; i++) pj.fx[i] = 100, pj.machine[i] = MACHINES - 1u;
  pj.grit = 50, pj.wobble = pj.vinyl = pj.echo = 100;
  soak = fresh = 1, soak_n = 0, cur = steps() - 1u, left = 0, step_len = 1, playing = 1; }
