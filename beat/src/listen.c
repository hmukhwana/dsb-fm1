/* SPDX-License-Identifier: GPL-3.0-only */
/* Key and tempo of a take, in integers.
 * Tempo: the rises in env[], compared with themselves later on, summed over half a beat to 8 beats.
 * Key: spectra of 0.74 s, their peaks folded into one octave, compared with the 24 keys. */
#include "listen.h"
#include "dsb.h"

#define FFT_N 2048u   /* complex points: 4096 real ones at 5512.5 Hz, 1.35 Hz a bin */
#define HOP 8192u     /* samples of the take from one window to the next: half a window */
#define LAGS 1380u    /* 8 beats at 60 BPM, in env steps */
#define SHORTEST 44100u /* 2 s: less has neither key nor tempo */
#define FINE 8u       /* parts of a semitone, to follow samples that are not at concert pitch */
#ifndef KEY_FIT /* the thresholds of "sure": the test tool turns them off to see every guess */
#define KEY_FIT 700    /* match with the best key, of 1024 */
#define KEY_SURE 1000  /* that plus twice its lead over the best key with other notes */
#define BPM_SURE 140   /* mean likeness at the beat, of 1024 */
#endif

uint8_t listen_key = 255, listen_bpm;

/* the two halves of the work take turns in the same memory */
static union {
  int16_t z[2u * FFT_N]; /* re, im, re, im ... */
  struct {
    int32_t like[LAGS];
    int8_t rise[ENV_N];
  } t;
} m;
static uint32_t fine[12u * FINE]; /* how much of each pitch, over all windows */
static uint32_t len, at, pos;     /* samples in the take; start of the window; progress within a stage */
static int32_t carry;
static adpcm_t ad;
static enum { DONE, TEMPO_RISE, TEMPO_LIKE, TEMPO_PICK, READ, SHAPE, SORT, FFT, SIZE, PEAKS, KEY_PICK } stage;
#ifdef LISTEN_DEBUG
int32_t dbg[4];
#endif

static uint32_t root(uint32_t x) { /* whole square root */
  uint32_t r = 0, b = 1u << 30;
  for (; b; b >>= 2) {
    if (x >= r + b) x -= r + b, r = (r >> 1) + b;
    else r >>= 1;
  }
  return r;
}

/* ---- tempo */
static uint32_t rise_at(uint32_t i) {
  uint32_t was = env[i - 1u] > env[i - 2u] ? env[i - 1u] : env[i - 2u];
  return env[i] > was ? env[i] - was : 0u;
}

static void tempo_rise(void) { /* rises, smoothed 1-2-1, the loudest at 127 or less, minus their mean */
  uint32_t n = len / 128u, i, top = 0, shift = 0, sum = 0;
  for (i = 3; i < n; i++) top = rise_at(i) > top ? rise_at(i) : top;
  while (top >> shift > 127u) shift++;
  m.t.rise[0] = m.t.rise[1] = m.t.rise[2] = m.t.rise[n - 1u] = 0;
  for (i = 3; i + 1u < n; i++) {
    uint32_t v = ((i > 3u ? rise_at(i - 1u) : 0u) + 2u * rise_at(i) + rise_at(i + 1u)) >> (shift + 2u);
    m.t.rise[i] = (int8_t)v, sum += v;
  }
  sum = (sum + n / 2u) / n;
  for (i = 0; i < n; i++) m.t.rise[i] = (int8_t)(m.t.rise[i] - (int32_t)sum);
}

static void tempo_like(uint32_t lag) {
  int32_t s = 0;
  uint32_t i, n = len / 128u;
  for (i = lag; i < n; i++) s += m.t.rise[i] * m.t.rise[i - lag];
  m.t.like[lag] = s;
}

static void tempo_pick(void) {
  static const uint8_t HALVES[7] = {1, 2, 4, 6, 8, 12, 16}; /* half beats */
  /* 60, 70 ... 180 BPM: how usual a tempo is, of 256. It settles half or double time */
  static const uint16_t USUAL[14] = {151, 201, 237, 254, 255, 244, 226, 204, 180, 157, 135, 116, 99, 99};
  int32_t unit = m.t.like[0] >> 10, best = 0, best_mean = 0;
  uint32_t n = len / 128u, b, j, bpm = 0;
  if (unit < 1) return;
  for (j = 0; j < LAGS && j < n; j++) /* of 1024, and fair to the long lags, that have less to add up */
    m.t.like[j] = m.t.like[j] / unit * (int32_t)n / (int32_t)(n - j);
  for (b = 120; b <= 360u; b++) { /* half BPMs */
    int32_t sum = 0, count = 0, mean, w;
    uint32_t tens = b / 20u - 6u;
    for (j = 0; j < 7u; j++) {
      uint32_t lag = HALVES[j] * 2646000u / b, i = lag >> 8, f = lag & 255u; /* in 1/256 of an env step */
      if (i + 1u >= LAGS || i >= n * 3u / 4u) break;
      sum += (m.t.like[i] * (int32_t)(256u - f) + m.t.like[i + 1u] * (int32_t)f) >> 8, count++;
    }
    if (count < 4) continue; /* not even 3 beats long */
    mean = sum / count;
    w = USUAL[tens] + (USUAL[tens + 1u] - USUAL[tens]) * (int32_t)(b % 20u) / 20;
    if (mean * w > best) best = mean * w, best_mean = mean, bpm = (b + 1u) / 2u;
  }
#ifdef LISTEN_DEBUG
  dbg[0] = best_mean;
#endif
  if (best_mean >= BPM_SURE) listen_bpm = (uint8_t)bpm;
}

/* ---- key */
static void key_read(uint32_t from, uint32_t to) { /* 4:1 down, each output a triangle over 7 samples */
  for (; from < to; from += 4u) {
    int32_t x, up = carry, i;
    carry = 0;
    for (i = 0; i < 4; i++) {
      x = ad_get(take, at + from + (uint32_t)i, &ad);
      up += x * (3 - i), carry += x * (i + 1);
    }
    m.z[from / 4u] = (int16_t)(up / 16);
  }
}

static int key_shape(void) { /* fade the window in and out, make it loud; 0: silence */
  uint32_t i;
  int32_t top = 0, gain = 0;
  for (i = 0; i < 2u * FFT_N; i++) {
    int32_t fade = (32767 - sine((i << 20) + 0x40000000u)) >> 1, x = (m.z[i] * fade) >> 14;
    m.z[i] = (int16_t)x, x = x < 0 ? -x : x, top = x > top ? x : top;
  }
  if (top < 100) return 0;
  while (top << (gain + 1) < 13000) gain++;
  for (i = 0; i < 2u * FFT_N; i++) m.z[i] = (int16_t)(m.z[i] * (1 << gain));
  return 1;
}

static void key_sort(void) { /* the order the FFT wants: bits of the index mirrored */
  uint32_t i, j = 0, bit;
  for (i = 0; i < FFT_N; i++) {
    if (i < j) {
      int16_t a = m.z[2u * i], b = m.z[2u * i + 1u];
      m.z[2u * i] = m.z[2u * j], m.z[2u * i + 1u] = m.z[2u * j + 1u];
      m.z[2u * j] = a, m.z[2u * j + 1u] = b;
    }
    for (bit = FFT_N >> 1; j & bit; bit >>= 1) j ^= bit;
    j |= bit;
  }
}

static void key_fft(uint32_t half) { /* one pass; halves the numbers first when they could overflow */
  uint32_t i, k, down = 0;
  for (i = 0; i < 2u * FFT_N && !down; i++) down = m.z[i] > 13500 || m.z[i] < -13500;
  for (k = 0; k < half; k++) {
    uint32_t ph = k * (0x80000000u / half);
    int32_t c = sine(ph + 0x40000000u), s = -sine(ph);
    for (i = k; i < FFT_N; i += 2u * half) {
      int16_t *a = m.z + 2u * i, *b = a + 2u * half;
      int32_t ar = a[0] >> down, ai = a[1] >> down, br = b[0] >> down, bi = b[1] >> down;
      int32_t r = (br * c - bi * s + 16384) >> 15, q = (br * s + bi * c + 16384) >> 15;
      a[0] = (int16_t)(ar + r), a[1] = (int16_t)(ai + q), b[0] = (int16_t)(ar - r), b[1] = (int16_t)(ai - q);
    }
  }
}

static uint32_t size(int32_t re, int32_t im) { return root((uint32_t)(re * re) + (uint32_t)(im * im)); }

static void key_size(uint32_t k, uint32_t end) { /* bins k and FFT_N - k of the real signal; the size replaces re */
  for (; k < end; k++) {
    int16_t *a = m.z + 2u * k, *b = m.z + 2u * (FFT_N - k);
    int32_t c = sine((k << 20) + 0x40000000u), s = -sine(k << 20);
    int32_t er = (a[0] + b[0]) >> 1, ei = (a[1] - b[1]) >> 1, dr = (a[1] + b[1]) >> 1, di = (b[0] - a[0]) >> 1;
    int32_t r = (dr * c - di * s) >> 15, q = (dr * s + di * c) >> 15;
    a[0] = (int16_t)size((er + r) >> 1, (ei + q) >> 1), b[0] = (int16_t)size((er - r) >> 1, (ei - q) >> 1);
  }
}

static int32_t semitone(uint32_t bin) { /* 256ths of a bin -> 256ths of a semitone, MIDI numbers */
  int32_t oct = 7, frac = 0, i;
  while (bin > 65535u) bin >>= 1, oct++;
  while (bin < 32768u) bin <<= 1, oct--;
  for (i = 0; i < 10; i++) { /* log2, a bit at a time; 1.0 = 32768 */
    bin = bin * bin >> 15, frac *= 2;
    if (bin > 65535u) bin >>= 1, frac++;
  }
  return (oct * 1024 + frac) * 3 - 7996; /* bin 1 is MIDI note -31.235 */
}

static void key_peaks(void) {
  uint32_t now[12u * FINE], k, top = 0, sum = 0, shift = 0;
  for (k = 0; k < 12u * FINE; k++) now[k] = 0;
  for (k = 30; k < 1500u; k++) top = (uint32_t)m.z[2u * k] > top ? (uint32_t)m.z[2u * k] : top;
  for (k = 30; k < 1500u; k++) {
    int32_t l = m.z[2u * k - 2u], c = m.z[2u * k], r = m.z[2u * k + 2u], p;
    if (c <= l || c < r || (uint32_t)c * 32u < top) continue;
    p = semitone((uint32_t)((int32_t)(k * 256u) + (r - l) * 128 / (2 * c - l - r)));
    if (p < 30 * 256 || p > 96 * 256) continue;
    now[((uint32_t)p + 16u) / (256u / FINE) % (12u * FINE)] += root((uint32_t)c << 8); /* root: loud notes do not drown the rest */
  }
  /* every window counts the same */
  for (top = 0, k = 0; k < 12u * FINE; k++) top = now[k] > top ? now[k] : top;
  while (top >> shift > 6000u) shift++;
  for (k = 0; k < 12u * FINE; k++) now[k] >>= shift, sum += now[k] * now[k];
  sum = root(sum);
  if (sum)
    for (k = 0; k < 12u * FINE; k++) fine[k] += (now[k] << 12) / sum;
}

static void key_pick(void) {
  /* what each step of the scale weighs in a key: mean 0, length 1024 */
  static const int16_t FIT[2][12] = {{421, -356, 129, 324, -356, 188, -356, 362, 32, -317, 188, -259}, {449, -341, 153, -341, 351, 153, -301, 351, -341, 153, -301, 15}};
  static const uint8_t NEAR[FINE] = {8, 7, 6, 4, 0, 4, 6, 7}; /* by distance from the note */
  int32_t note[12], best = -1024, next = -1024, mean = 0, size2 = 0, fit[24], top = -1;
  uint32_t i, j, off = 0, key = 0, rel;
  for (j = 0; j < FINE; j++) { /* how far from concert pitch? where the pitches bunch up */
    int32_t s = 0;
    for (i = 0; i < 12u * FINE; i++) s += (int32_t)(fine[i] >> 4) * (sine((i - j) * (0xffffffffu / FINE + 1u) + 0x40000000u) >> 8);
    if (s > top) top = s, off = j;
  }
  for (i = 0; i < 12u; i++) {
    note[i] = 0;
    for (j = 0; j < FINE; j++) {
      /* off 0..4 is sharp, 5..7 is the flat side of the next note */
      uint32_t x = i * FINE + off + j + (off > FINE / 2u ? 11u * FINE : 0u) - (j > FINE / 2u ? FINE : 0u) + 12u * FINE;
      note[i] += (int32_t)(fine[x % (12u * FINE)] * NEAR[j] >> 6);
    }
    mean += note[i];
  }
  for (i = 0; i < 12u; i++) note[i] = note[i] * 12 - mean;
  for (i = 0; i < 12u; i++) while (note[i] > 8000 || note[i] < -8000)
      for (j = 0; j < 12u; j++) note[j] /= 2;
  for (i = 0; i < 12u; i++) size2 += note[i] * note[i];
  size2 = (int32_t)root((uint32_t)size2);
  if (size2 < 12) return;
  for (i = 0; i < 24u; i++) {
    fit[i] = 0;
    for (j = 0; j < 12u; j++) fit[i] += note[(i + j) % 12u] * FIT[i / 12u][j];
    fit[i] /= size2;
    if (fit[i] > best) best = fit[i], key = i;
  }
  rel = key < 12u ? (key + 3u) % 12u + 12u : (key + 9u) % 12u; /* the same notes: no rival */
  for (i = 0; i < 24u; i++)
    if (i != key && i != rel && fit[i] > next) next = fit[i];
#ifdef LISTEN_DEBUG
  dbg[1] = best, dbg[2] = best - next, dbg[3] = (int32_t)off;
#endif
  if (best >= KEY_FIT && best + 2 * (best - next) >= KEY_SURE) listen_key = (uint8_t)key;
}

/* ---- the slices */
void listen_start(void) {
  uint32_t i;
  listen_key = 255, listen_bpm = 0;
  len = samples > TAKE_N ? TAKE_N : samples;
  at = pos = 0;
  for (i = 0; i < 12u * FINE; i++) fine[i] = 0;
  stage = len < SHORTEST ? DONE : TEMPO_RISE;
}

int listen_poll(void) {
  uint32_t i;
  switch (stage) {
    case TEMPO_RISE: tempo_rise(), stage = TEMPO_LIKE; break;
    case TEMPO_LIKE:
      for (i = 0; i < 6u && pos < LAGS && pos < len / 128u; i++) tempo_like(pos++);
      if (pos >= LAGS || pos >= len / 128u) stage = TEMPO_PICK;
      break;
    case TEMPO_PICK: tempo_pick(), pos = 0, stage = READ; break;
    case READ:
      if (at + 8u * FFT_N > len) {
        stage = KEY_PICK;
        break;
      }
      if (!pos) carry = 0;
      key_read(pos, pos + 2048u), pos += 2048u;
      if (pos == 8u * FFT_N) stage = SHAPE;
      break;
    case SHAPE:
      stage = SORT;
      if (!key_shape()) at += HOP, pos = 0, stage = READ;
      break;
    case SORT: key_sort(), pos = 1u, stage = FFT; break;
    case FFT:
      key_fft(pos), pos *= 2u;
      if (pos == FFT_N) pos = 1u, stage = SIZE;
      break;
    case SIZE:
      key_size(pos, pos + 256u), pos += 256u;
      if (pos > FFT_N / 2u) stage = PEAKS;
      break;
    case PEAKS: key_peaks(), at += HOP, pos = 0, stage = READ; break;
    case KEY_PICK: key_pick(), stage = DONE; break;
    case DONE: break;
  }
  return stage != DONE;
}
