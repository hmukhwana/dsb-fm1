/* SPDX-License-Identifier: GPL-3.0-only */
/* The MIDI clock coming in: how long a tick is, and where in its bar the other machine is. All from the interrupt.
 * What the steps do with it is in engine.c. USB ticks can be seen up to 5 ms late (nothing reads USB while the sound is
 * being made), so neither the length nor the place of a tick is taken at its word: both are leaned towards. */
#include "dsb.h"

#define BEAT_Q4 (44100u * 60u / 24u * 16u) /* over BPM: a tick in 1/16 frames */
#define OVER 48u                           /* ticks its length is taken over: two beats */
volatile uint16_t sync_bpm;
volatile uint8_t sync_run;
uint32_t sync_on, sync_len;
static uint32_t now, last, many, bar; /* frames; the last tick; ticks measured; the next tick's place in the bar, 0..95 */
static uint8_t heard;                 /* last is a tick */

void sync_block(uint32_t frames) {
  now += frames;
  if (sync_on && now - last > 44100u) sync_on = many = heard = 0, sync_bpm = 0, sync_run = 0; /* none for a second */
}
static void on(void) {
  if (!sync_on) sync_len = BEAT_Q4 / pj.bpm, many = heard = 0; /* until two have come */
  sync_on = 1;
}
void sync_event(uint32_t what, uint32_t at) {
  uint32_t d = (now + at - last) << 4, off;
  if (what == CLOCK_STOP) {
    sync_run = 0;
    return;
  }
  on();
  if (what != CLOCK_TICK) {
    sync_run = 1;
    if (what == CLOCK_START) bar = 0;
    last = now + at, heard = 0; /* it has a second to send its first tick; a pause before this is no tick's length */
    return;
  }
  if (heard && (!many || d < sync_len * 3u)) { /* (a pause is not a tick) */
    if (many < OVER) many++;
    sync_len = many == 1u ? d : (uint32_t)((int32_t)sync_len + ((int32_t)d - (int32_t)sync_len) / (int32_t)many);
    if (sync_len < BEAT_Q4 / 400u) sync_len = BEAT_Q4 / 400u;
    off = sync_bpm * sync_len, off = off > BEAT_Q4 ? off - BEAT_Q4 : BEAT_Q4 - off;
    if (off > sync_len * 3u / 4u) sync_bpm = (uint16_t)((BEAT_Q4 + sync_len / 2u) / sync_len); /* it does not flicker between two */
  }
  last = now + at, heard = 1;
  if (sync_run) bar = (bar + 1u) % 96u;
}
uint32_t sync_wait(void) { return sync_run ? (96u - bar) % 96u + 1u : 1u; }
int32_t sync_frames(int32_t due) { return (due > 1200 ? 1200 : due) * (int32_t)sync_len / 1600; }
int32_t sync_aim(int32_t left, int32_t due, uint32_t hard) {
  int32_t to = sync_frames(due), off = to - left, half = (int32_t)(sync_len / 32u);
  if (hard) return to;
  if (off > half || off < -half) { /* another tempo, or it jumped: go there, and learn the length again */
    many = many > 4u ? 4u : many;
    return to;
  }
  return left + off / 4;
}
