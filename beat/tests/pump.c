/* cc -Isrc -Ibase/platform -I. -o OUT tests/pump.c && OUT: PUMP let go to 0 under a mix louder than a beat gets in the emulator's tests must not step */
#include <math.h>
#include <stdio.h>
#ifndef HSFX
#define HSFX "../src/hsfx.c"
#endif
#include HSFX
project_t pj;
int32_t sine(uint32_t p) { return (int32_t)(32767 * sin(p * 6.283185307179586 / 4294967296.0)); }
int main(void) {
  static int32_t b[256];
  int bad = 0;
  for (int peak = 20000; peak <= 80000; peak *= 2)
    for (int phase = 0; phase < 40; phase++) {
      double last = 0, d, worst = 0, still = peak * 6.2832 * 55 / 44100;
      long k = phase * 20;
      pj.fx[FX_PUMP] = 100, hs_quiet();
      for (int n = 0; n < 200; n++) {
        if (n == 100) pj.fx[FX_PUMP] = 0;
        for (int i = 0; i < 256; i++, k++) b[i] = (int32_t)(peak * sin(6.283185307179586 * 55 * k / 44100));
        hs_pump(b, 256);
        for (int i = 0; i < 256; i++) d = fabs(b[i] - last), last = b[i], worst = n > 98 && d > worst ? d : worst;
      }
      if (worst > still * 1.5 + 60) { if (!bad++) printf("peak %d: a step of %.0f, the tone's own %.0f\n", peak, worst, still); }
    }
  puts(bad ? "FAIL pump: it clicks when it lets go" : "PASS pump: lets go to 0 without a step");
  return bad != 0;
}
