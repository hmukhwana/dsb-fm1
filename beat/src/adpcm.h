/* SPDX-License-Identifier: GPL-3.0-only */
/* IMA ADPCM, 4 bits a sample, in blocks of 256 samples that each carry the state to start from, so a chop can
 * start anywhere and a bad byte cannot spoil more than one block. Integers only. */
#ifndef ADPCM_H
#define ADPCM_H
#include <stdint.h>

#define BLK_N 256u /* samples in a block */
#define BLK_B 132u /* bytes: 4 of state, 128 of samples */

typedef struct {
  int32_t pred, idx;
} adpcm_t;

static const int16_t AD_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
    7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t AD_IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

static inline int32_t ad_decode(adpcm_t *s, uint32_t n) {
  int32_t st = AD_STEP[s->idx], d = st >> 3;
  if (n & 4u) d += st;
  if (n & 2u) d += st >> 1;
  if (n & 1u) d += st >> 2;
  d = n & 8u ? s->pred - d : s->pred + d;
  s->pred = d > 32767 ? 32767 : d < -32768 ? -32768 : d;
  d = s->idx + AD_IDX[n & 7u];
  s->idx = d < 0 ? 0 : d > 88 ? 88 : d;
  return s->pred;
}

static inline uint32_t ad_encode(adpcm_t *s, int32_t x) {
  int32_t st = AD_STEP[s->idx], d = x - s->pred;
  uint32_t n = 0;
  if (d < 0) n = 8u, d = -d;
  if (d >= st) n |= 4u, d -= st;
  if (d >= st >> 1) n |= 2u, d -= st >> 1;
  if (d >= st >> 2) n |= 1u;
  ad_decode(s, n);
  return n;
}

/* sample number `at` of a take: read its block's state / write it */
static inline void ad_put(uint8_t *take, uint32_t at, adpcm_t *s, int32_t x) {
  uint8_t *b = take + (at / BLK_N) * BLK_B;
  uint32_t k = at % BLK_N, n;
  if (!k) {
    b[0] = (uint8_t)s->pred, b[1] = (uint8_t)(s->pred >> 8), b[2] = (uint8_t)s->idx, b[3] = 0;
  }
  n = ad_encode(s, x);
  b[4u + k / 2u] = k & 1u ? (uint8_t)(b[4u + k / 2u] | n << 4) : (uint8_t)n;
}
static inline int32_t ad_get(const uint8_t *take, uint32_t at, adpcm_t *s) {
  const uint8_t *b = take + (at / BLK_N) * BLK_B;
  uint32_t k = at % BLK_N;
  if (!k) {
    s->pred = (int16_t)(b[0] | b[1] << 8), s->idx = b[2] > 88u ? 88 : b[2];
  }
  return ad_decode(s, k & 1u ? b[4u + k / 2u] >> 4 : b[4u + k / 2u] & 15u);
}
#endif
