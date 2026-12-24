/* SPDX-License-Identifier: GPL-3.0-only */
/* Sixteen scratches on one chop. A move is strokes of the record, each with the fader open or shut in sixteen slices.
 * It starts when the key goes down and is stretched a little so that it ends on the beat's grid; held, it goes again. */
#include "dsb.h"

#define OPEN 0xFFFFu
#define SHUT 0u
typedef struct {
  uint8_t t;     /* how long, in quarters of a step */
  int8_t d;      /* how far; as much as t is the sample's own speed */
  uint16_t open; /* the fader, first slice in bit 0 */
} stroke_t;
#define STROKES 8u
static const struct {
  uint8_t steps, flat; /* flat: strokes that turn evenly, a bit each. The rest ease in and out like a hand */
  stroke_t s[STROKES];
} MOVE[MOVES] = {
    {4, 0, {{8, 12, OPEN}, {8, -12, OPEN}}},                                             /* baby */
    {4, 0, {{8, 12, OPEN}, {8, -12, SHUT}}},                                             /* forward */
    {4, 0, {{8, 12, SHUT}, {8, -12, OPEN}}},                                             /* back */
    {4, 0, {{8, 12, OPEN}, {4, -6, OPEN}, {4, -6, OPEN}}},                               /* tear */
    {4, 0, {{8, 12, 0x03FF}, {8, -12, 0xFFC0}}},                                         /* chirp */
    {4, 0, {{8, 10, 0x3333}, {8, -10, 0x3333}}},                                         /* transformer */
    {4, 0, {{8, 12, 0xFE7F}, {8, -12, 0xFE7F}}},                                         /* flare, one click */
    {4, 0, {{8, 12, 0xF3CF}, {8, -12, 0xF3CF}}},                                         /* two clicks */
    {4, 0, {{8, 12, 0x5555}, {8, -12, SHUT}}},                                           /* crab */
    {8, 0, {{16, 14, OPEN}, {16, -14, OPEN}}},                                           /* drag */
    {2, 0, {{3, 6, OPEN}, {5, -6, SHUT}}},                                               /* stab */
    {2, 0, {{1, 2, OPEN}, {1, -2, OPEN}, {1, 2, OPEN}, {1, -2, OPEN}, {1, 2, OPEN}, {1, -2, OPEN}, {1, 2, OPEN}, {1, -2, OPEN}}}, /* scribble */
    {2, 0, {{4, 7, 0x3F3F}, {4, -7, 0x3F3F}}},                                           /* twiddle */
    {8, 0, {{24, -60, OPEN}, {8, 60, SHUT}}},                                            /* backspin */
    {8, 4, {{2, 6, OPEN}, {2, -6, OPEN}, {28, 28, OPEN}}},                               /* two pulls, then let it go */
    {8, 0, {{4, 8, OPEN}, {4, -8, OPEN}, {8, 12, 0x03FF}, {8, -12, 0xFFC0}, {8, 12, 0x5555}}}}; /* baby, chirp, crab */
const char *const MOVE_NAME[MOVES] = {"BABY", "FWD", "BACK", "TEAR", "CHIRP", "TRANS", "FLARE", "2CLICK", "CRAB", "DRAG", "STAB", "SCRIB", "TWID", "SPIN", "DROP", "COMBO"};

static struct {
  uint8_t on, held, move, i, again; /* i: the stroke */
  uint32_t t, len, from, dur, k;    /* frames into the move, its length; the stroke's start, length and 2^32 / length */
  int32_t home, pos, total, unit;   /* samples: where the chop starts, the stroke starts, how far it goes, a unit of d */
  int32_t last, tail;               /* what sounded; what is left of a move cut off, so it does not click */
  int32_t p, step, want, g, gain;   /* the needle in 1/4096 sample and its step a frame; the fader */
} sc;

/* the take in both directions: whole blocks, the last even and the last odd one */
static int16_t blk[2][BLK_N];
static uint32_t tag[2] = {~0u, ~0u};
static int32_t sample_at(uint32_t i) {
  uint32_t b = i / BLK_N, w = b & 1u, k;
  if (tag[w] != b) {
    adpcm_t s = {0, 0};
    for (k = 0; k < BLK_N; k++) blk[w][k] = (int16_t)ad_get(take, b * BLK_N + k, &s);
    tag[w] = b;
  }
  return blk[w][i % BLK_N];
}

static void stroke(uint32_t i, int32_t pos) {
  const stroke_t *s = MOVE[sc.move].s;
  uint32_t all = MOVE[sc.move].steps * 4u, before = 0, n;
  for (n = 0; n < i; n++) before += s[n].t;
  sc.i = (uint8_t)i, sc.pos = pos, sc.total = s[i].d * sc.unit;
  sc.from = sc.len * before / all;
  sc.dur = sc.len * (before + s[i].t) / all - sc.from;
  sc.k = 0xFFFFFFFFu / sc.dur;
}
static void begin(const grid_t *at) {
  uint32_t base = 661765u / tempo(); /* frames in a step */
  sc.len = (MOVE[sc.move].steps * 2u >> pj.sc_speed) * base;
  if (at->on) sc.len += at->left < at->step / 2u ? at->left : at->left - at->step; /* pressed early: longer. Late: shorter */
  sc.t = 0, sc.g = 0, sc.tail = sc.last;
  stroke(0, sc.home);
  sc.p = sc.home << 12, sc.step = 0;
}
void scratch(uint32_t move, uint32_t vel, uint32_t held, const grid_t *at) {
  const chop_t *c = &pj.chop[pj.sc_chop % CHOPS];
  if (samples < 2u * BLK_N) return;
  tag[0] = tag[1] = ~0u; /* there may be another take */
  sc.move = (uint8_t)(move % MOVES), sc.held = (uint8_t)held, sc.again = 0;
  sc.home = (int32_t)(c->start < samples ? c->start : 0u);
  sc.unit = (int32_t)(82688u / tempo() * pj.sc_reach / 100u);
  sc.gain = (int32_t)(vel * c->level * 3u);
  if (MOVE[sc.move].s[0].d < 0) { /* pulled back from the start of the take: from as far in as it goes */
    int32_t far = -MOVE[sc.move].s[0].d * sc.unit, last = (int32_t)samples - 2;
    if (sc.home < far) sc.home = far < last ? far : last;
  }
  begin(at);
  sc.on = 1;
}
void scratch_off(uint32_t move) { /* the key is up: the move ends, no more after it */
  if (move >= MOVES || sc.move == move) sc.held = 0;
}
void scratch_stop(uint32_t now) { /* 1: in silence. 0: the fader shuts first */
  sc.held = 0;
  if (sc.on) sc.on = now ? 0 : 2;
  if (now) sc.last = 0;
}
uint32_t scratch_on(void) { return sc.on == 1u; }
uint32_t scratch_held(void) { return sc.on == 1u && sc.held; }
uint32_t scratch_again(uint32_t *move) { /* it went round once more since last asked */
  uint32_t a = sc.again;
  sc.again = 0, *move = sc.move;
  return a;
}
static void aim(void) { /* where the needle is 32 frames on, and the fader */
  uint32_t x, e, h, t = sc.t + 32u - sc.from;
  int32_t to, a, end = (int32_t)(samples - 2u) << 12;
  if (t > sc.dur) t = sc.dur;
  x = t * sc.k;
  e = x; /* of 2^32, like x */
  if (!(MOVE[sc.move].flat >> sc.i & 1u)) { /* 3xx - 2xxx, in halves: too coarse and the pitch shivers */
    h = x >> 16, e = h * h;
    e = 3u * e - 2u * ((e >> 16) * h + ((e & 0xFFFFu) * h >> 16)) + ((h * (65536u - h) >> 16) * 6u / 4u * (x & 0xFFFFu) >> 14);
  }
  a = sc.total < 0 ? -sc.total : sc.total;
  a = (a * (int32_t)(e >> 24) << 4) + (a * (int32_t)(e >> 16 & 255u) >> 4) + (a * (int32_t)(e >> 8 & 255u) >> 12); /* a x e, in 1/4096 */
  to = (sc.pos << 12) + (sc.total < 0 ? -a : a);
  sc.step = (to - sc.p) / 32;
  a = sc.step < 0 ? -sc.step : sc.step;
  a = a > 1024 ? 1024 : a; /* a record that hardly turns is hardly heard */
  sc.want = sc.p < 0 || sc.p > end || to < 0 || to > end || !(MOVE[sc.move].s[sc.i].open >> ((sc.t - sc.from) * 16u / sc.dur & 15u) & 1u) ? 0 : a << 5;
}
void scratch_play(int32_t *o, uint32_t n, const grid_t *at) { /* at: the grid at the end of these n frames */
  static uint32_t due; /* frames to the next aim */
  uint32_t i;
  if (!sc.on) return;
  for (i = 0; i < n; i++) {
    if (sc.t >= sc.from + sc.dur && sc.on == 1u) {
      uint32_t next = sc.i + 1u;
      if (next < STROKES && MOVE[sc.move].s[next].t) {
        stroke(next, sc.pos + sc.total);
      } else if (sc.held) {
        grid_t g = *at;
        g.left += n - i;
        sc.again = 1, begin(&g);
      } else {
        sc.on = 2;
      }
      due = 0;
    }
    if (!sc.t) due = 0;
    if (!due) {
      if (sc.on == 1u) aim();
      else sc.want = 0;
      due = 32;
    }
    due--, sc.t++;
    sc.g += (sc.want - sc.g) / 24;
    if (sc.on == 2u && sc.g < 32) {
      sc.on = 0, sc.last = 0;
      return;
    }
    sc.last = sc.tail = sc.tail * 15 / 16;
    if ((sc.g > 31 || sc.want) && sc.p >= 0 && sc.p <= (int32_t)(samples - 2u) << 12) { /* shut: do not decode what nobody hears */
      uint32_t k = (uint32_t)sc.p >> 12;
      int32_t a = sample_at(k), x = a + (((sample_at(k + 1u) - a) * (sc.p & 4095)) >> 12);
      sc.last += ((x * (sc.g >> 1)) >> 14) * sc.gain >> 15;
    }
    o[i] += sc.last;
    sc.p += sc.step;
  }
}
