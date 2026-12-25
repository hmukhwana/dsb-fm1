#!/usr/bin/env python3
"""Put the stage 1 test onto a clean foma tree (base/): the app, the sample store, timing, results over SysEx."""
import pathlib, shutil, subprocess
R = pathlib.Path(__file__).resolve().parent; B = R / "base"
subprocess.run(["git", "checkout", "-q", "."], cwd=B, check=True)
for f in (B / "src").glob("*"): f.unlink()
for f in (R / "src").glob("*"): shutil.copy(f, B / "src")
shutil.copy(R / "firmware.json", B); shutil.copy(R / "test_api.h", B / "platform")
# The hub's three-digit identities are all taken: firmware.json may name the whole identity ("product").
_p = B / "tools/build.py"; _s = _p.read_text()
_a, _b = 'c["product"] = c["identity"] + m[2][-1]', r'FM-1_\d{3}"'
assert _s.count(_a) == 1 and _s.count(_b) == 1
_p.write_text(_s.replace(_a, 'c["product"] = c.get("product") or c["identity"] + m[2][-1]').replace(_b, r'FM-1_\d{3,15}"'))
def sub(name, *pairs):
    p = B / "platform" / name; s = p.read_text()
    for a, b in pairs:
        assert s.count(a) == 1, (name, s.count(a), a)
        s = s.replace(a, b)
    p.write_text(s)
sub("fm1.c",
  ("Q15 -> 24 bit (-6 dBFS ceiling)", "Q15 -> 24 bit, all of it"), ("      o[i] <<= 7;\n", "      o[i] <<= 8; /* foma sends 6 dB less */\n"),
  ('#include "fm1.h"\n', '#include "fm1.h"\n#include "test_api.h"\n'),
  ("#define FL_RANGE_OK(off, n) (FL_IN(off, n, FL_OTA_LO, FL_OTA_HI) || ", "#define FL_RANGE_OK(off, n) (FL_IN(off, n, FL_DATA_LO, FL_DATA_HI) || FL_IN(off, n, FL_OTA_LO, FL_OTA_HI) || "),
  ("static uint8_t recovery_active;\n", """_Static_assert(STORE_BYTES == FL_DATA_HI - FL_DATA_LO, "the store is the data area");
int store_erase(uint32_t off, uint32_t *took) { return flash_ok && FL_IN(off, 0x1000u, 0u, STORE_BYTES) ? fl_erase4k(FL_DATA_LO + off, took) : -1; }
int store_write(uint32_t off, const uint8_t *ram, uint32_t n) { return flash_ok && FL_IN(off, n, 0u, STORE_BYTES) ? fl_write(FL_DATA_LO + off, ram, n) : -1; }
int store_read(uint32_t off, void *ram, uint32_t n) { return flash_ok && FL_IN(off, n, 0u, STORE_BYTES) ? st_read(FL_DATA_LO + off, ram, n) : -1; }
void test_reboot(void) { bootguard_clear(&bootguard); fm1_reboot(); } /* a planned restart, not a crash to count */

static uint8_t recovery_active;
"""),
  ("static void platform_frame(uint32_t cmd, const uint8_t *b, uint32_t n) {\n", """static void platform_frame(uint32_t cmd, const uint8_t *b, uint32_t n) {
  if (cmd == 0x1Du && n == 258u) { /* put back what the store held before the test: page k, a sector's first page erases it */
    uint32_t k = b[0] | (uint32_t)b[1] << 8, took;
    uint8_t o[32] = {b[0], b[1], 1}, page[256];
    for (uint32_t i = 0; i < 256u; i++) page[i] = b[2u + i];
    if (test_idle() && (k % 16u || !store_erase(k * 256u, &took)) && !store_write(k * 256u, page, 256u)) o[2] = 0;
    ota_send_msg(cmd, o, sizeof o);
    return;
  }
  if (n == 2u && (cmd == 0x1Au || cmd == 0x1Bu || cmd == 0x1Cu)) { /* the test, read only, 32 bytes at k * 32: flash, results, take */
    uint32_t k = b[0] | (uint32_t)b[1] << 8, w[8] = {0}, bytes;
    uint8_t o[32];
    const uint8_t *t = test_take(&bytes);
    if (cmd == 0x1Bu) test_report(k, w);
    for (uint32_t i = 0; i < 32u; i++) o[i] = cmd == 0x1Cu ? (k * 32u + i < bytes ? t[k * 32u + i] : 0u) : (uint8_t)(w[i / 4u] >> (8u * (i & 3u)));
    if (cmd == 0x1Au && (k >= 32768u || st_read(k * 32u, o, sizeof o))) return;
    ota_send_msg(cmd, o, sizeof o);
    return;
  }
"""),
  ("void fm1_alnk0_irq(void) { /* via isr_alnk0 (hal/fm1_isr.S) */\n  uint8_t p;\n", """volatile perf_t perf;
volatile uint8_t perf_reset;
void usb_counts(uint32_t o[3]) { o[0] = uo.underruns, o[1] = uo.overruns, o[2] = uo.starts; }
void fm1_alnk0_irq(void) { /* via isr_alnk0 (hal/fm1_isr.S) */
  static uint32_t began, seen;
  uint32_t t0 = fm1_ticks();
  uint8_t p;
"""),
  ("    fm1_audio_ack_half();\n  }\n  in_audio = 0;\n", """    fm1_audio_ack_half();
    if (perf_reset) {
      perf.blocks = perf.sum_us = perf.max_us = perf.late = 0, perf_reset = 0, seen = 0;
    } else {
      uint32_t us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
      perf.blocks++, perf.sum_us += us, perf.max_us = us > perf.max_us ? us : perf.max_us;
      if (seen && (t0 - began) / FM1_TICKS_PER_US > BLOCK_US * 3u / 2u) perf.late++;
    }
    began = t0, seen = 1;
  }
  in_audio = 0;
"""))
sub("src/usb.c", # the name a computer shows; the update loader keeps its own
  ("static const uint8_t STR2[] = {16, 3, 'F', 0, 'e', 0, 'l', 0, 'u', 0, 'c', 0, 'c', 0, 'a', 0};", "static const uint8_t STR2[] = {18, 3, 'D', 0, 'S', 0, 'B', 0, ' ', 0, 'F', 0, 'M', 0, '-', 0, '1', 0};"),
  # a stream that stopped leaves its last 12 ms in the ring; the next one would start with them
  ("    if (!uo.alt || !usb.config) {\n        uo.go = 0;\n        return 0;", "    if (!uo.alt || !usb.config) {\n        uo.go = 0;\n        uo_r = uo_w;\n        return 0;"))
sub("clock.c", # two clocks at once (USB and the jack) were added together: keep to the one that came first, until it has gone a second
  ("static uint8_t ck_on;", "static uint8_t ck_src;\nstatic uint8_t ck_on;"),
  ("      if (!(src & from)) {\n        continue;\n      }\n", "      if (!(src & from) || (ck_on && ck_src && src != ck_src)) {\n        continue;\n      }\n      if (st == 0xF8) {\n        ck_src = (uint8_t)src;\n      }\n"))
sub("web.c",
  ('#include "fm1.h"\n#include "libc.c"\n', '#include "fm1.h"\n#include "test_api.h"\n#include "libc.c"\n'),
  ("const int32_t *audio_in(void) { return 0; } /* (the emulator has no audio from a computer yet) */", """static int32_t test_ain[2u * HALF_FRAMES];
static uint32_t test_ain_on;
const int32_t *audio_in(void) { return test_ain_on ? test_ain : 0; } /* the harness fills it before each block */
EXPORT(test_in) int32_t *test_in(uint32_t on) { return test_ain_on = on, test_ain; }
volatile perf_t perf;
volatile uint8_t perf_reset;
void usb_counts(uint32_t o[3]) { o[0] = o[1] = o[2] = 0; }
/* a NOR flash: erase sets, programming only clears; the power can go in the middle of any operation */
static uint8_t flash[STORE_BYTES];
static int32_t cut_after = -1;
static uint32_t ops;
EXPORT(test_flash) uint8_t *test_flash(int32_t cut) { return cut_after = cut, flash; }
EXPORT(test_ops) uint32_t test_ops(void) { return ops; }
static uint32_t power(uint32_t n) { /* how much of an operation of n bytes happens */
  ops++;
  if (cut_after < 0) return n;
  if (!cut_after) return 0;
  return --cut_after ? n : n / 2u;
}
int store_erase(uint32_t off, uint32_t *took) {
  if ((off & 0xFFFu) || off >= STORE_BYTES) return -1;
  for (uint32_t i = 0, n = power(4096u); i < n; i++) flash[off + i] = 0xFF;
  return *took = 0, 0;
}
int store_write(uint32_t off, const uint8_t *ram, uint32_t n) {
  if (off > STORE_BYTES || n > STORE_BYTES - off) return -1;
  while (n) {
    uint32_t c = 256u - (off & 255u), k;
    c = c > n ? n : c, k = power(c);
    for (uint32_t i = 0; i < k; i++) flash[off + i] &= ram[i];
    off += c, ram += c, n -= c;
  }
  return 0;
}
int store_read(uint32_t off, void *ram, uint32_t n) {
  if (off > STORE_BYTES || n > STORE_BYTES - off) return -1;
  memcpy(ram, flash + off, n);
  return 0;
}
void test_reboot(void) { cut_after = 0; }
EXPORT(test_words) uint32_t *test_words(uint32_t k) {
  static uint32_t w[8];
  return test_report(k, w), w;
}
EXPORT(test_take_at) const uint8_t *test_take_at(void) { uint32_t n; return test_take(&n); }
EXPORT(test_clock) void test_clock(uint32_t st, uint32_t us) { clock_in(st & 255u, st >> 8 ? st >> 8 : MIDI_USB, us); } /* it came at us, also between two blocks */"""),
  ("    audio(blk, HALF_FRAMES);\n", "    audio(blk, HALF_FRAMES);\n    perf.blocks = perf_reset ? 0u : perf.blocks + 1u, perf_reset = 0;\n"))
