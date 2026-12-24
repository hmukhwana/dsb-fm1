/* SPDX-License-Identifier: GPL-3.0-only */
/* Save and load. Two slots in flash; a save goes to the older one, its header (with the beat) erased first and written
 * last, so at every moment one whole beat is there. Proven by cutting the power at every step (tests/save.mjs). */
#include "dsb.h"
#define SECTOR 4096u
#define SLOT (36u * SECTOR) /* a header sector, 34 of samples, one of patterns B to D */
#define MAGIC 0x32425344u   /* "DSB2" */
_Static_assert(TAKE_B <= SLOT - 2u * SECTOR, "a full take fits a slot");
_Static_assert(sizeof more <= SECTOR, "patterns B to D fit the last sector");
_Static_assert(2u * SLOT <= STORE_BYTES, "two slots fit the store");

typedef struct {
  uint32_t magic, seq, samples, crc;
  project_t p;
  uint32_t mcrc, hcrc; /* of patterns B to D (0: saved by 0.2, none), of this header */
} head_t;
_Static_assert(sizeof(head_t) <= SECTOR, "the header fits its sector");
static head_t hd;
static uint32_t st_step, st_slot = 1, st_seq, st_crc, st_t0, st_cut, erase_max, save_ms, load_ms;
uint8_t save_result, load_result;

static uint32_t crc32(uint32_t c, const uint8_t *p, uint32_t n) {
  while (n--) {
    c ^= *p++;
    for (uint32_t k = 0; k < 8u; k++) c = c & 1u ? (c >> 1) ^ 0xEDB88320u : c >> 1;
  }
  return c;
}
static uint32_t take_bytes(uint32_t n) { return (n + BLK_N - 1u) / BLK_N * BLK_B; }
static uint32_t part(uint32_t bytes, uint32_t i) { return bytes - i * SECTOR < SECTOR ? bytes - i * SECTOR : SECTOR; }
static int head_read(uint32_t slot, head_t *h) {
  if (store_read(slot * SLOT, h, sizeof *h)) return 0;
  if (h->magic == MAGIC && h->p.ver == 1u) { /* a beat saved by 0.2: the same up to its chops, then its checksum */
    uint8_t *b = (uint8_t *)h;
    uint32_t n = __builtin_offsetof(head_t, p) + __builtin_offsetof(project_t, kit), i;
    if (crc32(~0u, b, n) != ((uint32_t)b[n] | (uint32_t)b[n + 1u] << 8 | (uint32_t)b[n + 2u] << 16 | (uint32_t)b[n + 3u] << 24)) return 0;
    for (i = n; i < sizeof *h; i++) b[i] = 0;
    h->p.ver = PROJECT_VER, h->p.follow = 1, h->p.heard_key = 255;
    for (i = 0; i < PATS - 1u; i++) h->p.bars_more[i] = 2;
    h->p.sc_reach = 100, h->p.sc_speed = 1;
    h->hcrc = crc32(~0u, b, sizeof *h - 4u);
  } else if (h->magic == MAGIC && h->p.ver == 2u) { /* 0.3: the two checksums came right after the scratch */
    uint32_t n = __builtin_offsetof(head_t, p) + __builtin_offsetof(project_t, fx), sum[2], i;
    uint8_t *b = (uint8_t *)h, *s = (uint8_t *)sum;
    n = (n + 3u) & ~3u; /* the struct was padded to whole words */
    for (i = 0; i < 8u; i++) s[i] = b[n + i];
    if (crc32(~0u, b, n + 4u) != sum[1]) return 0;
    for (i = __builtin_offsetof(head_t, p) + __builtin_offsetof(project_t, fx); i < sizeof *h; i++) b[i] = 0;
    h->p.ver = PROJECT_VER, h->mcrc = sum[0];
    h->hcrc = crc32(~0u, b, sizeof *h - 4u);
  }
  for (uint32_t i = 0; i < PATS - 1u; i++)
    if (h->p.bars_more[i] - 1u > 3u) return 0;
  for (uint32_t i = 0; i < PLACES; i++)
    if (h->p.song[i] > 32u) return 0;
  for (uint32_t i = 0; i < PARTS; i++)
    if (h->p.fx[i] > 100u || h->p.machine[i] >= MACHINES) return 0;
  if (h->p.sc_chop >= CHOPS || h->p.sc_reach > 200u || h->p.sc_speed > 2u) return 0;
  return h->magic == MAGIC && h->samples <= TAKE_N && h->p.ver == PROJECT_VER &&
         h->hcrc == crc32(~0u, (const uint8_t *)h, sizeof *h - 4u) && h->p.bars >= 1u && h->p.bars <= 4u && h->p.bpm >= 50u;
}
static int more_ok(uint32_t slot, uint32_t crc) { /* patterns B to D from flash */
  uint8_t *b = (uint8_t *)more;
  for (uint32_t i = 0; i < sizeof more; i++) b[i] = 0;
  return !crc || (!store_read(slot * SLOT + SLOT - SECTOR, more, sizeof more) && crc32(~0u, b, sizeof more) == crc);
}
void save_start(uint32_t cut) {
  if (mode != IDLE) return;
  silence();
  st_step = 0, st_t0 = millis(), st_cut = cut, save_result = R_NONE, erase_max = 0;
  mode = SAVING;
}
int save_poll(void) { /* one sector a pass, so USB and the watchdog keep running between them. 1: not begun, draw */
  static uint8_t back[SECTOR];
  uint32_t bytes = take_bytes(samples), secs = (bytes + SECTOR - 1u) / SECTOR, s = st_step, took = 0;
  uint32_t base = (st_slot ^ 1u) * SLOT;
  int rc = 0;
  if (millis() - st_t0 < 40u) return 1; /* let the muted blocks out first */
  if (st_cut && s == st_cut) test_reboot();
  if (s == 0u) {
    rc = store_erase(base, &took);
    st_crc = hd.crc = ~0u;
  } else if (s <= secs) {
    rc = store_erase(base + s * SECTOR, &took);
    if (!rc) rc = store_write(base + s * SECTOR, take + (s - 1u) * SECTOR, part(bytes, s - 1u));
  } else if (s <= 2u * secs) { /* what flash holds now, not what we meant to write */
    uint32_t i = s - secs - 1u, n = part(bytes, i);
    rc = store_read(base + (i + 1u) * SECTOR, back, n);
    st_crc = crc32(st_crc, back, n);
    hd.crc = crc32(hd.crc, take + i * SECTOR, n);
  } else if (s == 2u * secs + 1u) {
    uint32_t at = base + SLOT - SECTOR;
    hd.mcrc = crc32(~0u, (const uint8_t *)more, sizeof more);
    rc = store_erase(at, &took);
    if (!rc) rc = store_write(at, (const uint8_t *)more, sizeof more);
    if (!rc) rc = store_read(at, back, sizeof more);
    if (!rc && crc32(~0u, back, sizeof more) != hd.mcrc) rc = -1;
  } else {
    hd.magic = MAGIC, hd.seq = st_seq + 1u, hd.samples = samples, hd.p = pj;
    hd.hcrc = crc32(~0u, (const uint8_t *)&hd, sizeof hd - 4u);
    rc = st_crc != hd.crc ? -1 : store_write(base, (const uint8_t *)&hd, sizeof hd);
    if (!rc && !(head_read(st_slot ^ 1u, (head_t *)(void *)back) && ((head_t *)(void *)back)->seq == hd.seq)) rc = -1;
    if (!rc) st_slot ^= 1u, st_seq = hd.seq, save_result = R_OK, dirty = 0;
  }
  erase_max = took > erase_max ? took : erase_max;
  st_step++;
  if (rc) save_result = R_FAIL;
  if (save_result) save_ms = millis() - st_t0, muted = 0, mode = IDLE;
  return 0;
}

static uint32_t ld_slot, ld_try;
void load_start(void) {
  if (mode != IDLE) return;
  silence();
  st_step = ld_try = 0, st_t0 = millis(), load_result = R_NONE;
  mode = LOADING;
}
static void peaks(uint32_t i, uint32_t n) { /* the picture of the take, from its sound: blocks i to i + n */
  adpcm_t s;
  for (; n-- && i < TAKE_BLKS; i++)
    for (uint32_t h = 0; h < 2u; h++) {
      int32_t top = 0;
      for (uint32_t k = 0; k < 128u; k++) {
        int32_t x = ad_get(take, i * BLK_N + h * 128u + k, &s);
        top = x > top ? x : -x > top ? -x : top;
      }
      env[i * 2u + h] = (uint16_t)top;
    }
}
void load_poll(void) { /* the newest good beat; if its samples are damaged, the other slot's; if none, a new one */
  static uint8_t ok[2];
  static uint32_t seq[2];
  if (millis() - st_t0 < 20u) return;
  if (!st_step) {
    if (!ld_try) {
      for (uint32_t i = 0; i < 2u; i++) ok[i] = (uint8_t)head_read(i, &hd), seq[i] = hd.seq;
      ld_slot = ok[1] && (!ok[0] || seq[1] > seq[0]);
    }
    if (ld_try == 2u || !ok[ld_slot] || !head_read(ld_slot, &hd)) {
      load_result = R_FAIL;
      if (ld_try) listening = 0, samples = 0, project_new(0); /* the buffers were written over */
    } else {
      samples = 0, st_crc = ~0u;
    }
    ld_try++;
  } else {
    uint32_t bytes = take_bytes(hd.samples), i = st_step - 1u, secs = (bytes + SECTOR - 1u) / SECTOR;
    if (i < secs) {
      uint32_t n = part(bytes, i);
      int bad = store_read(ld_slot * SLOT + (i + 1u) * SECTOR, take + i * SECTOR, n);
      st_crc = crc32(st_crc, take + i * SECTOR, n);
      if (bad) st_crc = ~hd.crc;
    }
    if (i + 1u >= secs && i < secs + 1u && (st_crc != hd.crc || !more_ok(ld_slot, hd.mcrc))) {
      ld_slot ^= 1u, st_step = 0;
      return;
    }
    if (i >= secs) {
      uint32_t b = (i - secs) * 64u;
      if (b < hd.samples / BLK_N) {
        peaks(b, 64u);
      } else {
        pj = hd.p, samples = hd.samples, st_slot = ld_slot, st_seq = hd.seq, load_result = R_OK, dirty = 0;
        play_pat = next_pat = 0, undo_clear();
      }
    }
  }
  st_step++;
  if (load_result) load_ms = millis() - st_t0, muted = 0, mode = IDLE;
}
uint32_t store_word(uint32_t k) { return k == 0u ? erase_max : k == 1u ? save_ms : k == 2u ? load_ms : k == 3u ? st_slot : k == 4u ? st_seq : hd.crc; }
