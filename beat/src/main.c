/* SPDX-License-Identifier: GPL-3.0-only */
/* DSB FM: a sampling beat machine for the M-VAVE FM-1. First playable version. */
#include "dsb.h"
#include "listen.h"
#define SOAK_MS 600000u

/* ---- the load test, as in stage 1: everything sounding, every step, for ten minutes */
static uint32_t soak_t0, soak_ms, usb0[3], usb1[3];
static perf_t soak_perf;
static uint8_t soak_result;
uint8_t listening;
static project_t kept; /* the beat, while the test plays its own */
static void soak_poll(void) {
  soak_ms = millis() - soak_t0;
  usb_counts(usb1);
  if (!perf_reset) soak_perf = *(const perf_t *)&perf;
}
void soak_toggle(void) {
  if (mode == IDLE) {
    silence();
    if (!samples) {
      muted = 0, ui_say("NEEDS A SAMPLE");
      return;
    }
    kept = pj;
    soak_short = usb_blocks = 0;
    usb_counts(usb0);
    perf_reset = 1, soak_result = R_NONE;
    soak_t0 = millis();
    soak_begin();
    mode = SOAK;
    muted = 0;
  } else if (mode == SOAK) {
    soak_poll();
    silence();
    pj = kept;
    mode = IDLE;
    muted = 0;
    if (soak_ms < SOAK_MS || soak_perf.blocks < 103000u || usb1[2] != usb0[2] || soak_perf.late || soak_short || usb1[0] != usb0[0] || usb1[1] != usb0[1] || soak_perf.max_us >= BLOCK_US)
      soak_result = R_FAIL;
    else
      soak_result = usb_blocks + 200u < soak_perf.blocks ? R_NO_USB : R_OK;
  }
}

/* ---- what the Mac reads: five rows as in stage 1, then the beat itself, 32 bytes a row */
void test_report(uint32_t k, uint32_t w[8]) {
  uint32_t i;
  for (i = 0; i < 8u; i++) w[i] = 0;
  if (k == 0u) {
    uint32_t r[8] = {0x32425344u, mode, samples, rec_gaps, soak_ms, soak_result, save_result, load_result};
    for (i = 0; i < 8u; i++) w[i] = r[i];
  } else if (k == 1u) {
    uint32_t r[8] = {soak_perf.blocks, soak_perf.sum_us, soak_perf.max_us, soak_perf.late, usb1[0] - usb0[0], usb1[1] - usb0[1], usb_blocks, soak_short};
    for (i = 0; i < 8u; i++) w[i] = r[i];
  } else if (k == 2u) {
    for (i = 0; i < 6u; i++) w[i] = store_word(i);
    w[6] = perf.max_us, w[7] = playing | (uint32_t)now_step << 8 | (uint32_t)rec_on << 16 | (uint32_t)dirty << 24;
  } else if (k < 5u) {
    for (i = 0; i < 8u; i++) w[i] = pj.chop[(k - 3u) * 8u + i].start;
  } else if (k == 60u) {
    w[0] = play_pat | (uint32_t)next_pat << 8 | (uint32_t)song_at << 16, w[1] = undo_left(1) | undo_left(0) << 8 | (uint32_t)listening << 16, w[2] = master_knob();
  } else if (k >= 64u) { /* patterns B to D */
    const uint8_t *b = (const uint8_t *)more;
    for (i = 0; i < 32u; i++)
      if ((k - 64u) * 32u + i < sizeof more) w[i / 4u] |= (uint32_t)b[(k - 64u) * 32u + i] << (8u * (i & 3u));
  } else {
    const uint8_t *b = (const uint8_t *)&pj;
    for (i = 0; i < 32u; i++)
      if ((k - 5u) * 32u + i < sizeof pj) w[i / 4u] |= (uint32_t)b[(k - 5u) * 32u + i] << (8u * (i & 3u));
  }
}
const uint8_t *test_take(uint32_t *bytes) { return *bytes = TAKE_B, take; }
int test_idle(void) {
  if (mode != IDLE) return 0;
  silence();
  return 1;
}

void setup(void) {
  project_new(0);
  ui_init();
  clock_follow(MIDI_ANY);
  load_start(); /* the beat from before power-off */
}
void loop(void) {
  static uint8_t hands; /* 2: the tests may press the panel, until power-off */
  uint8_t st, d1, d2;
  ui_sync();
  while (midi_read(&st, &d1, &d2)) {
    if (st == 0xBFu && hands < 2u) { /* unlocked by CC 119 = 88 then 97, so no controller does it by accident */
      hands = d1 != 119u ? 0u : d2 == 88u ? 1u : hands == 1u && d2 == 97u ? 2u : 0u;
    } else if (st == 0xBFu) { /* channel 16: the Mac's hands */
      if (d1 == 102u) {
        if (d2 == 1u) rec_start();
        if (d2 == 2u) soak_toggle();
        if (d2 == 3u) save_start(0);
        if (d2 == 4u) load_start();
        if (d2 >= 32u) save_start(d2 - 31u); /* restart in the middle of a save, before step 1..96 */
      }
      if (d1 == 103u && d2 < BTN_COUNT) ui_button(d2);
      if (d1 == 104u) ui_key(d2 & 31u, d2 < 64u);
      if (d1 == 105u) ui_knob(d2 >> 4, (int32_t)(d2 & 15u) - 8);
    } else if ((st & 0xF0u) == 0x90u) {
      ui_note(d1, d2);
    } else if ((st & 0xF0u) == 0x80u) {
      ui_note(d1, 0);
    }
  }
  ui_input();
  if (mode == RECORDED) {
    if (samples < 4096u) {
      take_back(), ui_say(samples ? "TOO SHORT: OLD ONE KEPT" : "TOO SHORT");
      if (samples) { /* nothing changed */
        muted = 0, mode = IDLE;
        return;
      }
    }
    listening = 0;
    if (samples) find_chops(), listen_start(), listening = 1;
    if (pj.follow) follow_set(0), pj.follow = 1; /* the old sample's key goes with it */
    pj.heard_key = 255, pj.heard_bpm = 0, pj.was_bpm = 0;
    dirty = 1;
    muted = 0;
    mode = IDLE;
  } else if (mode == SOAK) {
    soak_poll();
    if (soak_ms >= SOAK_MS) soak_toggle();
  } else if (mode == SAVING) {
    if (save_poll()) ui_say("SAVING");
    else if (mode == SAVING) return; /* no drawing between sectors */
    else ui_say(save_result == R_OK ? "SAVED" : "NOT SAVED: TRY AGAIN");
  } else if (mode == IDLE && listening) {
    if (!listen_poll()) {
      pj.heard_key = listen_key < 24u ? listen_key : 255, pj.heard_bpm = listen_bpm >= 50u && listen_bpm <= 180u ? listen_bpm : 0;
      if (listening == 1u) dirty = 1;
      if (listening == 1u && pj.follow) follow_set(1);
      else if (pj.heard_key < 24u || pj.heard_bpm) pj.follow = 0;
      listening = 0;
    }
  } else if (mode == LOADING) {
    load_poll();
    if (mode == LOADING) return;
    if (load_result == R_OK) { /* a beat from before it could listen: show what it hears, change nothing */
      listening = samples && pj.heard_key > 23u && !pj.heard_bpm ? 2 : 0;
      if (listening) listen_start();
    }
    if (reopen) ui_say(load_result == R_OK ? "OPENED" : "NO GOOD SAVED BEAT");
    reopen = 0;
  }
  ui_draw();
}
