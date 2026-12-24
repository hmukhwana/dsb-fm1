/* SPDX-License-Identifier: GPL-3.0-only */
/* What the stage 1 test adds to foma's fm1.h: the sample store, timing of the audio interrupt, and reading results
 * back. Implemented for the FM-1 (fm1.c) and for the emulator (web.c) by platform.patch. */
#ifndef TEST_API_H
#define TEST_API_H
#include <stdint.h>
/* the sample store: 292 KiB of flash. loop() only, with the sound muted (each call stops interrupts) */
#define STORE_BYTES 0x49000u
int store_erase(uint32_t off, uint32_t *took_us); /* one 4 KiB sector */
int store_write(uint32_t off, const uint8_t *ram, uint32_t n);
int store_read(uint32_t off, void *ram, uint32_t n);
/* the audio interrupt: the whole of it (USB resample, app, volume), interrupts that nest in it included */
#define BLOCK_US 5803u /* 256 frames at 44117.6 Hz */
typedef struct {
  uint32_t blocks, sum_us, max_us, late; /* late: a block began over 1.5 blocks after the one before (sound was lost) */
} perf_t;
extern volatile perf_t perf;
extern volatile uint8_t perf_reset; /* 1: start again (the interrupt clears it) */
void usb_counts(uint32_t o[3]);     /* underruns, overruns, starts since power-on */
void test_reboot(void);             /* cut the power, as near as software can */
/* supplied by the app, read by the Mac over SysEx */
void test_report(uint32_t k, uint32_t w[8]);
int test_idle(void); /* nothing recording, saving or sounding: it also mutes, until power-off */
const uint8_t *test_take(uint32_t *bytes);
#endif
