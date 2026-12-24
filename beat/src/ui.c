/* SPDX-License-Identifier: GPL-3.0-only */
/* The panel and the screens, in Pocket's Transmission look over the FM-1 board art. */
#include "dsb.h"
#include "art.h"
#include "kit.h"
#include "listen.h"

#define BAR RGB(0x1C, 0x14, 0x18)
#define INK RGB(0xFF, 0xF3, 0xE8)
#define DIM RGB(0xE0, 0xC7, 0xC6)
#define SIGNAL RGB(0xFF, 0x8A, 0x75)
#define RED RGB(0xF0, 0x44, 0x3A) /* recording, and the corner ticks */
#define GOLD RGB(0xFF, 0xD1, 0x8D)
#define EDGE RGB(0x8C, 0x5C, 0x64)
#define LIT RGB(0x76, 0x38, 0x31)
#define OFF RGB(0x50, 0x38, 0x40)

enum { S_BEAT, S_SOUND, S_STEPS, S_CHORDS, S_MIX, S_TOOLS, S_FEEL, S_DIRT, S_SONG, S_SCR, S_HSFX };
static uint8_t style; /* the starter NEW BEAT will use */
static uint8_t scr, part, pad, chop, bar, step_vel = 100, note_len = 2;
static uint8_t move = 0xFF, scr_key = 0xFF; /* the last thing played on the sample was this scratch; the key holding it */
static uint8_t fx_part;
static uint8_t view, place; /* the pattern on the panel; the place in the song */
#define pt pat_at(view)
#define nbars (*bars_at(view))
static int8_t degree;             /* the note Steps puts down, for bass and keys */
static uint8_t held_step = 0xFF, held_was, held_turned;
static uint32_t rec_since, tool_since;
#define TOOLS 5u
static uint8_t rec_wait, tool = 0xFF;
volatile uint8_t dirty;
uint8_t reopen; /* asked for by hand: say so if it fails */
static const char *const PART[PARTS] = {"DRUMS", "SAMPLE", "BASS", "KEYS"};
static const char *const BSOUND[B_SOUNDS] = {"808", "ROUND", "FM SUB"};
static const char *const KSOUND[K_SOUNDS] = {"TINE", "BELL", "ORGAN", "PAD"};
static const char *const NOTE[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
static const uint8_t WHITE_KEY[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26}; /* F3..G5 */
static const uint8_t BLACK_KEY[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};

/* ---- the beats it can start from. x: 100, X: 115, o: 70, .: nothing. Bass: step, note, length */
#define STARTERS 4u
static const char *const STARTER[STARTERS] = {"NOD", "DUST", "SLOW", "BOUNCE"};
static const struct {
  uint8_t bpm, swing, kit, key, bsound, ksound, chord, late[3], loose, fx[4], machine[4];
  const char *drum[PADS]; /* two bars each, 0: none */
  uint8_t bass[10][3], keys[4][2]; /* keys: step, degree of the key (a chord) */
} START[STARTERS] = {
    {88, 58, 0, 9, B_808, K_TINE, 3, {0, 0, 0}, 0, {30, 40, 25, 30}, {1, 0, 0, 0}, {"X......X..X............X..X..X...", "....x.......x.......x.......x...", "x.o.x.o.x.o.x.o.x.o.x.o.x.o.x.o.", 0, 0, 0, 0, 0},
     {{0, 33, 4}, {7, 33, 2}, {10, 36, 4}, {16, 29, 4}, {23, 29, 2}, {26, 31, 5}}, {{0}}},
    {92, 60, 1, 2, B_ROUND, K_TINE, 3, {12, 0, 8}, 25, {40, 30, 20, 40}, {1, 1, 0, 0}, {"X.X......xX.....X.X....x..X.....", "....X..o....X.......X..o.o..X...", "x.x.x.x.x.x.x.xox.x.x.x.x.x.x...", "..............................x.", 0, 0, 0, 0},
     {{0, 38, 2}, {2, 38, 3}, {10, 33, 3}, {16, 34, 2}, {18, 34, 3}, {26, 36, 4}}, {{0}}},
    {72, 54, 2, 5, B_SUB, K_TINE, 3, {18, 0, 10}, 20, {25, 55, 40, 25}, {2, 2, 0, 2}, {"X.........x.....X......x..x.....", 0, "x.o.x.o.x.o.x.oox.o.x.o.x.o.x.o.", 0, "....x.......x.......x.......x...", 0, 0, "o.x.o.x.o.x.o.x.o.x.o.x.o.x.o.x."},
     {{0, 29, 8}, {10, 29, 4}, {16, 37, 7}, {23, 36, 2}, {26, 32, 5}}, {{0, 0}, {16, 5}}},
    {98, 64, 0, 7, B_808, K_BELL, 1, {0, 6, 0}, 10, {50, 20, 30, 45}, {3, 0, 0, 0}, {"X..x..x...X..x..X..x..x...X.x...", 0, "x.xx.xx.x.xx.xx.x.xx.xx.x.xx.xxx", "......x...............x.........", "....X.......X.......X.......X...", "..o......o........o......o....o.", 0, 0},
     {{0, 31, 3}, {3, 31, 3}, {10, 34, 3}, {16, 27, 3}, {19, 27, 3}, {26, 29, 4}}, {{0}}}};
static uint32_t notes_at(uint32_t p, int d, uint8_t *n);
void project_new(uint32_t style) {
  uint32_t i, p, k;
  uint8_t *b = (uint8_t *)&pj, n[4];
  if (style >= STARTERS) style = 0;
  for (i = 0; i < sizeof pj; i++) b[i] = 0;
  for (i = 0, b = (uint8_t *)more; i < sizeof more; i++) b[i] = 0;
  for (i = 0; i < PATS - 1u; i++) pj.bars_more[i] = 2;
  play_pat = next_pat = view = place = 0, undo_clear();
  pj.ver = PROJECT_VER, pj.bpm = START[style].bpm, pj.swing = START[style].swing, nbars = 2;
  pj.level[DRUMS] = 80, pj.level[SAMPLE] = 80, pj.level[BASS] = START[style].bsound == B_SUB ? 58 : 75, pj.level[KEYS] = 60;
  pj.key = START[style].key, pj.chord = START[style].chord, pj.roll = 12;
  pj.btone = 40, pj.bdecay = 60, pj.bslide = 20, pj.bduck = 40, pj.bsound = START[style].bsound;
  pj.ktone = 50, pj.kdecay = 60, pj.kattack = 5, pj.ksound = START[style].ksound;
  pj.kit = START[style].kit, pj.loose = START[style].loose, pj.starter = (uint8_t)style;
  pj.sc_reach = 100, pj.sc_speed = 1;
  pj.follow = 1, pj.heard_key = 255;
  for (i = 0; i < 3u; i++) pj.late[i] = START[style].late[i];
  for (i = 0; i < 4u; i++) pj.fx[i] = START[style].fx[i], pj.machine[i] = START[style].machine[i];
  for (p = 0; p < PADS; p++) {
    const char *s = START[style].drum[p];
    pj.pad_level[p] = p == 2u ? 55 : p == 3u ? 50 : 80;
    for (i = 0; s && s[i] && i < 32u; i++) pt->drum[p][i] = s[i] == 'X' ? 115 : s[i] == 'x' ? 100 : s[i] == 'o' ? 60 : 0;
  }
  for (i = 0; i < 10u; i++)
    if (START[style].bass[i][1]) k = START[style].bass[i][0], pt->bass[k] = START[style].bass[i][1], pt->bass_len[k] = START[style].bass[i][2];
  for (i = 0; i < 4u && (!i || START[style].keys[i][0]); i++) {
    if (!START[style].keys[1][0]) break; /* this one leaves the keys to you */
    k = START[style].keys[i][0], p = notes_at(KEYS, START[style].keys[i][1], n), pt->keys_len[k] = 14;
    while (p--) pt->keys[k][p] = n[p];
  }
  if (samples) find_chops();
  dirty = 0, bar = 0;
}

/* ---- notes: in a key the white keys are its scale, so none is wrong */
static int scale_note(int d, int base) { /* the d-th note of the key, from the root at or above base */
  static const uint8_t SC[2][7] = {{0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}};
  int root = pj.key % 12, o = 0;
  if (pj.key > 23u) return base + d;
  while (d < 0) d += 7, o -= 12;
  return base + (root + 144 - base % 12) % 12 + o + d / 7 * 12 + SC[pj.key / 12u][d % 7];
}
static int fit(int n) { return n < 21 ? 21 : n > 108 ? 108 : n; }
static int part_base(uint32_t p) { return (p == BASS ? 28 : 52) + 12 * pj.oct[p == BASS ? 0 : 1]; }
static int mv_from, mv_to, mv_d;
static void move_pat(pat_t *p) { /* the beat's bass and chords go with the key; minor and major swap their thirds */
  int from = mv_from, to = mv_to, d = mv_d;
  uint32_t s, i;
  for (s = 0; s < STEPS; s++)
    for (i = 0; i < 5u; i++) {
      uint8_t *n = i < 4u ? &p->keys[s][i] : &p->bass[s];
      int rel, x = 0;
      if (!*n) continue;
      rel = (*n + 120 - from % 12) % 12;
      if (from < 12 && to > 11) x = rel == 3 || rel == 8 || rel == 10;
      if (from > 11 && to < 12) x = -(rel == 4 || rel == 9 || rel == 11);
      rel = *n + d + x;
      *n = (uint8_t)(rel < 1 ? 1 : rel > 127 ? 127 : rel); /* wide enough that turning back gives the same notes */
    }
}
static void key_to(uint32_t k, int d) {
  if (pj.key < 24u && k < 24u && k != pj.key) mv_from = pj.key, mv_to = (int)k, mv_d = d, each_pat(move_pat);
  pj.key = (uint8_t)k;
}
static uint32_t notes_at(uint32_t p, int d, uint8_t *n) { /* what a key plays */
  static const uint8_t STACK[4][4] = {{0, 0, 0, 0}, {0, 2, 4, 0}, {0, 2, 4, 6}, {0, 2, 6, 8}};
  uint32_t i, c = p == KEYS && pj.key < 24u ? pj.chord : 0u, count = c == 0u ? 1u : c == 1u ? 3u : 4u;
  for (i = 0; i < count; i++) n[i] = (uint8_t)fit(scale_note(d + STACK[c][i], part_base(p)));
  return count;
}
static char *put(char *b, const char *s) {
  while (*s) *b++ = *s++;
  *b = 0;
  return b;
}
static char *put_int(char *b, int32_t v) {
  char t[12];
  format_int(t, v);
  return put(b, t);
}
static void note_name(char *b, int n) { put_int(put(b, NOTE[n % 12]), n / 12 - 1); }
static void chord_name(char *b, const uint8_t *n, uint32_t count) { /* the shape comes from the intervals */
  uint32_t third = 0, fifth = 7, sev = 0, nine = 0, i;
  if (count < 3u) {
    note_name(b, n[0]);
    return;
  }
  for (i = 1; i < count; i++) {
    uint32_t d = (uint32_t)(n[i] - n[0]);
    if (d == 3u || d == 4u) third = d;
    if (d >= 6u && d <= 8u) fifth = d;
    if (d == 10u || d == 11u) sev = d;
    if (d > 12u) nine = d;
  }
  b = put(b, NOTE[n[0] % 12]);
  if (sev == 11u) b = put(b, third == 3u ? "mM" : "maj");
  else if (third == 3u) b = put(b, fifth == 6u && !sev ? "dim" : "m");
  if (sev) b = put(b, nine ? nine == 13u ? "7b9" : "9" : "7");
  if (sev && fifth == 6u) put(b, "b5");
}
static void key_name(char *b) {
  if (pj.key > 23u) put(b, "OFF");
  else put(put(b, NOTE[pj.key % 12u]), pj.key < 12u ? "m" : "");
}

/* ---- drawing: each piece of the screen has a slot that remembers what it shows, and is drawn when that changes */
static uint32_t seen[128];
static uint8_t budget; /* pieces left to draw in this pass, so loop() stays short */
static int stale(uint32_t slot, uint32_t now) {
  now = now * 2u + 1u;
  if (seen[slot] == now || !budget) return 0;
  seen[slot] = now, budget--;
  return 1;
}
static void redraw(void) {
  for (uint32_t i = 0; i < 128u; i++) seen[i] = 0;
}
static uint16_t half(uint16_t c) { return (uint16_t)(c >> 1 & 0x7BEFu); }
static void art(int x, int y, int w, int h, uint32_t dark) { /* the board: 0 as it is behind the panels, 1 under glass */
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) {
      uint16_t c = ART_BOARD[j * 240 + i];
      pixel(i, j, dark ? (uint16_t)(half(half(c)) + RGB(0x10, 0x0C, 0x10)) : (uint16_t)(c - half(half(c))));
    }
}
static void box(int x, int y, int w, int h, int on) {
  if (on) rect(x, y, w, h, LIT);
  else art(x, y, w, h, 1);
  frame(x, y, w, h, on ? SIGNAL : EDGE);
  rect(x, y, 12, 2, RED), rect(x, y, 2, 6, RED);
}
static void mid(int x, int y, const char *s, uint16_t c, int f) { text(x - text_width(s, f) / 2, y, s, c, f); }
static void right(int x, int y, const char *s, uint16_t c) { text(x - text_width(s, FONT_SMALL), y, s, c, FONT_SMALL); }
static uint32_t hash(const char *s) {
  uint32_t h = 5381;
  while (*s) h = h * 33u ^ (uint8_t)*s++;
  return h;
}

static const char *say;
static uint32_t say_t;
void ui_say(const char *s) { say = s, say_t = millis(); }

enum { H_HEAD = 100, H_KNOB = 104, H_BACK = 110, H_SAY = 111 }; /* slots; a screen's own are 0..99 */

static uint32_t steps_all(void) { return nbars * 16u; }
static int recording(void) { return mode == ARMED || mode == RECORDING; }
static void ms_text(char *b, uint32_t n) { /* samples as seconds, 2 decimals */
  uint32_t cs = n / 221u;
  char *e = put_int(b, (int32_t)(cs / 100u));
  *e++ = '.', *e++ = (char)('0' + cs / 10u % 10u), *e++ = (char)('0' + cs % 10u), *e++ = 's', *e = 0;
}

static char *letter(char *b, uint32_t p) {
  *b++ = (char)('A' + p), *b = 0;
  return b;
}

static const char *const FX_NAME[4] = {"TUBE", "MOD", "SPACE", "PUMP"};
/* the four knobs of each screen */
typedef struct {
  const char *name;
  char v[12];
} cell_t;
static void knobs(cell_t *c) {
  uint32_t i;
  for (i = 0; i < 4u; i++) c[i].name = "", c[i].v[0] = 0;
#define K(i, n, x) c[i].name = n, put_int(c[i].v, (int32_t)(x))
  switch (scr) {
    case S_BEAT:
      K(0, "TEMPO", tempo()), K(1, "SWING", pj.swing), K(2, "BARS", nbars);
      c[3].name = "KEY", key_name(c[3].v);
      break;
    case S_SOUND:
      if (part == DRUMS) {
        c[0].name = "PAD", put(c[0].v, KIT_NAME[pj.kit][pad]), c[2].name = "KIT", put(c[2].v, KIT_TITLE[pj.kit]);
        K(1, "LEVEL", pj.pad_level[pad]), K(3, "DRUMS", pj.level[DRUMS]);
      } else if (part == SAMPLE) {
        K(0, "LEVEL", pj.chop[chop].level);
        c[1].name = "START", ms_text(c[1].v, pj.chop[chop].start), c[2].name = "END", ms_text(c[2].v, pj.chop[chop].end);
        K(3, "PITCH", pj.chop[chop].pitch);
      } else if (part == BASS) {
        K(0, "TONE", pj.btone), K(1, "DECAY", pj.bdecay), K(2, "SLIDE", pj.bslide), K(3, "DUCK", pj.bduck);
      } else {
        K(0, "TONE", pj.ktone), K(1, "DECAY", pj.kdecay), K(2, "ATTACK", pj.kattack), K(3, "LEVEL", pj.level[KEYS]);
      }
      break;
    case S_STEPS: {
      uint8_t n[4];
      c[0].name = "SOUND";
      if (part == DRUMS) put(c[0].v, KIT_NAME[pj.kit][pad]);
      else if (part == SAMPLE && move < MOVES) put(c[0].v, MOVE_NAME[move]);
      else if (part == SAMPLE) put_int(put(c[0].v, "CH "), chop + 1);
      else chord_name(c[0].v, n, notes_at(part, degree, n));
      if (part < BASS) K(1, "LEVEL", step_vel);
      else K(1, "LENGTH", note_len);
      K(2, "SWING", pj.swing), K(3, "BAR", bar + 1u);
      break;
    }
    case S_CHORDS: {
      static const char *const C[4] = {"NOTE", "TRIAD", "7TH", "9TH"};
      c[0].name = "CHORD", put(c[0].v, C[pj.chord]);
      K(1, "ROLL", pj.roll);
      c[2].name = "KEY", key_name(c[2].v);
      K(3, "TONE", pj.ktone);
      break;
    }
    case S_MIX:
      for (i = 0; i < PARTS; i++) K(i, PART[i], pj.level[i]);
      break;
    case S_FEEL:
      K(0, "SNARE", pj.late[0]), K(1, "HATS", pj.late[1]), K(2, "BASS", pj.late[2]), K(3, "LOOSE", pj.loose);
      break;
    case S_DIRT:
      K(0, "GRIT", pj.grit), K(1, "WOBBLE", pj.wobble), K(2, "VINYL", pj.vinyl), K(3, "ECHO", pj.echo);
      break;
    case S_HSFX:
      for (i = 0; i < 4u; i++) K(i, FX_NAME[i], pj.fx[i]);
      break;
    case S_TOOLS:
      c[0].name = "HEAR IN", put(c[0].v, monitor ? "ON" : "OFF"), c[1].name = "START", put(c[1].v, STARTER[style]);
      K(2, "UNDO", undo_left(1));
      break;
    case S_SCR:
      K(0, "CHOP", pj.sc_chop + 1), K(1, "REACH", pj.sc_reach), K(3, "LEVEL", pj.chop[pj.sc_chop].level);
      c[2].name = "SPEED", put(c[2].v, pj.sc_speed == 0u ? "HALF" : pj.sc_speed == 1u ? "BEAT" : "DOUBLE");
      break;
    case S_SONG: {
      uint32_t e = pj.song[place];
      c[0].name = "PATTERN", c[1].name = "TIMES", c[2].name = "SONG", c[3].name = "AT END";
      if (e) letter(c[0].v, (e - 1u) % 4u), put_int(c[1].v, (int32_t)((e - 1u) / 4u) + 1);
      else put(c[0].v, "-"), put(c[1].v, "-");
      put(c[2].v, pj.song_on ? "ON" : "OFF"), put(c[3].v, pj.song_stop ? "STOP" : "LOOP");
      break;
    }
  }
#undef K
}

/* ---- screens */
static int step_on_at(uint32_t p, uint32_t s) {
  uint32_t i, v = 0;
  if (p == DRUMS)
    for (i = 0; i < PADS; i++) v |= pt->drum[i][s];
  return p == DRUMS ? (int)v : p == SAMPLE ? pt->cut[s] : p == BASS ? pt->bass[s] : pt->keys[s][0];
}
static void draw_beat(void) {
  uint32_t p, s;
  char b[24];
  char *e = letter(b, view);
  if (song_at < PLACES) put_int(put(letter(put(b, "SONG "), view), " "), song_at + 1);
  else if (playing && next_pat != view) letter(put(e, " NEXT "), next_pat);
  else put_int(put(put_int(put(e, "  BAR "), bar + 1), "/"), nbars);
  if (stale(90, hash(b) ^ samples << 9)) {
    box(8, 38, 108, 36, 0), box(124, 38, 108, 36, 0);
    mid(62, 48, b, GOLD, FONT_SMALL);
    if (samples) ms_text(put(b, "TAKE "), samples);
    else put(b, "NO SAMPLE");
    mid(178, 48, b, samples ? GOLD : DIM, FONT_SMALL);
  }
  for (p = 0; p < PARTS; p++) {
    int y = 80 + (int)p * 29, m = pj.mute >> p & 1;
    if (stale(p, (uint32_t)(m * 2 + (p == part)))) {
      box(8, y, 224, 26, p == part);
      text(14, y + 5, PART[p], m ? EDGE : INK, FONT_SMALL);
      for (s = 0; s < 16u; s++) seen[8u + p * 16u + s] = 0;
      budget = budget < 40u ? 40 : budget;
    }
    for (s = 0; s < 16u; s++) {
      uint32_t at = bar * 16u + s, here = playing && now_step == at, on = step_on_at(p, at) != 0;
      if (stale(8u + p * 16u + s, on + here * 2u)) rect(70 + (int)s * 10 - (s < 8u ? 1 : 0), y + 8, 8, 10, here ? INK : on ? (m ? EDGE : SIGNAL) : OFF);
    }
  }
}
static void draw_chop(void) {
  uint32_t x, i, heard, same;
  char b[24], *e;
  uint32_t h = samples ^ (recording() ? 0x80000000u : 0u) ^ (uint32_t)chop << 24;
  for (i = 0; i < CHOPS; i++) h = h * 31u + pj.chop[i].start * 3u + pj.chop[i].end;
  if (recording()) {
    uint32_t sec = samples / 2206u, lit = mode == ARMED ? 0u : samples / (TAKE_N / 216u);
    if (stale(0, 0x7000u + mode)) {
      box(8, 36, 224, 84, 0);
      if (mode == ARMED) {
        mid(120, 52, "PLAY IT NOW", RED, FONT_BIG);
        mid(120, 92, "WAITING FOR USB SOUND", DIM, FONT_SMALL);
      }
      seen[1] = 0, i = 0;
    }
    if (mode == RECORDING) {
      static uint32_t to;
      if (stale(1, sec)) {
        if (lit < to) to = 0;
        for (; to < lit && to < 216u; to++) {
          uint32_t v = 0, k = to * ENV_N / 216u;
          for (i = k; i < k + 9u; i++) v = env[i] > v ? env[i] : v;
          rect(12 + (int)to, 78 - (int)(v / 900u) - 1, 1, (int)(v / 900u) * 2 + 2, RED);
        }
        box(8, 126, 224, 30, 1);
        ms_text(b, samples), text(16, 133, b, INK, FONT_SMALL), right(224, 133, "REC AGAIN: STOP", DIM);
      }
    } else if (stale(1, 0x8000u)) {
      box(8, 126, 224, 30, 1), text(16, 133, "UP TO 12 SECONDS", INK, FONT_SMALL);
    }
    return;
  }
  if (stale(0, h)) {
    box(8, 36, 224, 84, 0);
    if (!samples) {
      mid(120, 50, "NO SAMPLE", INK, FONT_BIG), mid(120, 92, "HOLD REC, PLAY A RECORD", SIGNAL, FONT_SMALL);
    } else {
      uint32_t n = samples;
      for (x = 0; x < 216u; x++) {
        uint32_t at = x * (n / 216u), v = 0, k = at / 128u, e = (at + n / 216u) / 128u + 1u;
        int on = at + n / 216u > pj.chop[chop].start && at < pj.chop[chop].end;
        for (i = k; i < e && i < ENV_N; i++) v = env[i] > v ? env[i] : v;
        v /= 900u;
        rect(12 + (int)x, 78 - (int)v - 1, 1, (int)v * 2 + 2, on ? SIGNAL : EDGE);
      }
      for (i = 0; i < CHOPS; i++)
        if (pj.chop[i].start < n) rect(12 + (int)(pj.chop[i].start / (n / 216u)), 40, 1, 76, i == chop ? INK : GOLD);
    }
    art(116, 126, 8, 30, 0); /* the recording bar reached across */
    box(8, 126, 108, 30, 1);
    put(put_int(put(b, "CHOP "), chop + 1), "/16"), text(16, 133, b, INK, FONT_SMALL);
  }
  same = pj.follow && (pj.heard_key > 23u || pj.key == pj.heard_key) && (!pj.heard_bpm || pj.bpm == pj.heard_bpm);
  heard = pj.heard_key | (uint32_t)pj.heard_bpm << 8 | same << 16 | (uint32_t)(listening != 0) << 17 | (samples ? 1u : 0u) << 18;
  if (stale(3, heard)) { /* what it heard in the sample. Lit: the beat follows it */
    uint32_t any = pj.heard_key < 24u || pj.heard_bpm;
    box(124, 126, 108, 30, any && same && !listening);
    e = b, *e = 0;
    if (pj.heard_key < 24u) e = put(put(put(e, NOTE[pj.heard_key % 12u]), pj.heard_key < 12u ? "m" : ""), pj.heard_bpm ? "  " : "");
    if (pj.heard_bpm) put(put_int(e, pj.heard_bpm), " BPM");
    mid(178, 133, listening ? "LISTENING" : !samples ? "-" : any ? b : "KEY UNSURE", any && !listening ? GOLD : DIM, FONT_SMALL);
  }
  uint32_t lvl = in_peak / 1024u; /* so you can see the phone or computer arrive before you record */
  in_peak = 0;
  if (stale(2, lvl > 16u ? 16u : lvl)) {
    art(8, 162, 224, 28, 0);
    text(14, 168, "USB IN", lvl ? INK : DIM, FONT_SMALL);
    for (i = 0; i < 16u; i++) rect(72 + (int)i * 10, 170, 8, 12, i < lvl ? SIGNAL : OFF);
  }
}
static void draw_kit(void) {
  for (uint32_t i = 0; i < PADS; i++) {
    int x = 8 + (int)(i % 4u) * 57, y = 40 + (int)(i / 4u) * 74;
    uint32_t hot = pad_flash[i] != 0;
    if (stale(i, (i == pad) + hot * 2u + pj.pad_level[i] * 4u + pj.kit * 1024u)) {
      box(x, y, 53, 68, i == pad || hot);
      mid(x + 26, y + 14, KIT_NAME[pj.kit][i], hot ? GOLD : INK, FONT_SMALL);
      rect(x + 6, y + 48, 41, 6, OFF), rect(x + 6, y + 48, (int)pj.pad_level[i] * 41 / 100, 6, SIGNAL);
    }
  }
}
static void draw_wave(uint32_t which) { /* bass or keys: a picture of the tone, and the choice of sound */
  uint32_t i, n = which == BASS ? B_SOUNDS : K_SOUNDS, cur = which == BASS ? pj.bsound : pj.ksound;
  uint32_t tone = which == BASS ? pj.btone : pj.ktone, decay = which == BASS ? pj.bdecay : pj.kdecay;
  int w = n == 3u ? 72 : 53;
  if (stale(0, cur + tone * 8u + decay * 1024u)) {
    int32_t amp = 32767, y0 = 84;
    uint32_t ph = 0, fall = which == KEYS && cur >= K_ORGAN ? 0u : (110u - decay) * 12u;
    box(8, 36, 224, 96, 0);
    for (int x = 0; x < 216; x++) {
      int32_t s = sine(ph + (uint32_t)(sine(which == KEYS && cur == K_BELL ? ph * 3u : ph) * (int32_t)tone / 100) * 40000u);
      if (which == BASS && cur == B_808) s = s * (int32_t)(50u + tone) / 50, s = s > 24000 ? 24000 : s < -24000 ? -24000 : s;
      int32_t y = 84 - (((s >> 5) * (amp >> 5)) >> 15) * 5 / 4;
      line(12 + (x ? x - 1 : 0), y0, 12 + x, y, SIGNAL);
      y0 = y, ph += 0xFFFFFFFFu / 36u, amp -= (int32_t)((uint32_t)amp * fall >> 16);
    }
  }
  for (i = 0; i < n; i++)
    if (stale(1u + i, i == cur)) box(8 + (int)i * (w + 4), 142, w, 40, i == cur), mid(8 + (int)i * (w + 4) + w / 2, 154, which == BASS ? BSOUND[i] : KSOUND[i], INK, FONT_SMALL);
}
static void draw_steps(void) {
  uint32_t i, s;
  char b[28], *e;
  uint8_t n[4];
  e = put(put(b, PART[part]), "  ");
  if (part == DRUMS) put(e, KIT_NAME[pj.kit][pad]);
  else if (part == SAMPLE && move < MOVES) put(e, MOVE_NAME[move]);
  else if (part == SAMPLE) put_int(put(e, "CHOP "), chop + 1);
  else chord_name(e, n, notes_at(part, degree, n));
  if (stale(20, hash(b))) box(8, 36, 224, 28, 1), text(16, 42, b, INK, FONT_SMALL);
  for (i = 0; i < 4u; i++) /* where the bar is in the beat */
    if (stale(21u + i, (i < nbars) + (i == bar) * 2u + 64u * (seen[20] & 1u))) rect(176 + (int)i * 13, 46, 10, 8, i == bar ? INK : i < nbars ? SIGNAL : OFF);
  for (i = 0; i < 16u; i++) {
    int x = 8 + (int)(i % 8u) * 28 + (i % 8u > 3u ? 2 : 0), y = 70 + (int)(i / 8u) * 62;
    s = bar * 16u + i;
    uint32_t v = part == DRUMS ? pt->drum[pad][s] : part == SAMPLE ? pt->cut[s] : part == BASS ? pt->bass[s] : pt->keys[s][0];
    uint32_t h = part == DRUMS ? v : part == SAMPLE ? pt->cut_vel[s] : 100u, here = playing && now_step == s;
    if (!stale(i, v + here * 256u + h * 512u + (uint32_t)part * 131072u)) continue;
    box(x, y, 26, 56, v != 0);
    b[0] = 0;
    if (part == SAMPLE && v > CHOPS) put_int(put(b, "S"), (int32_t)(v - CHOPS));
    else if (part == SAMPLE && v) put_int(b, (int32_t)v);
    else if (part >= BASS && v) put(b, NOTE[v % 12u]);
    else put_int(b, (int32_t)i + 1);
    mid(x + 13, y + 10, b, v ? INK : i % 4u ? EDGE : DIM, FONT_SMALL);
    if (v) rect(x + 5, y + 46 - (int)h * 14 / 127, 16, (int)h * 14 / 127, SIGNAL);
    if (here) rect(x + 3, y + 49, 20, 4, INK);
  }
}
static uint8_t last_notes[4], last_count;
static void draw_chords(void) {
  char b[24] = {0}, *e = b;
  uint32_t i;
  chord_name(b, last_notes, last_count);
  if (!last_count) put(b, "PLAY A KEY");
  if (stale(0, hash(b) ^ last_count)) {
    box(8, 38, 224, 60, 1), mid(120, 52, b, INK, last_count && text_width(b, FONT_BIG) < 210 && !b[8] ? FONT_BIG : FONT_SMALL);
    *(e = b) = 0;
    for (i = 0; i < last_count; i++) e = put(put(e, NOTE[last_notes[i] % 12u]), " ");
    box(8, 104, 224, 30, 0), mid(120, 111, b, GOLD, FONT_SMALL);
  }
  for (i = 0; i < K_SOUNDS; i++)
    if (stale(1u + i, i == pj.ksound)) box(8 + (int)i * 57, 142, 53, 40, i == pj.ksound), mid(34 + (int)i * 57, 154, KSOUND[i], INK, FONT_SMALL);
}
static void draw_mix(void) {
  for (uint32_t i = 0; i < PARTS; i++) {
    int x = 8 + (int)i * 57;
    uint32_t m = pj.mute >> i & 1u, lit = pj.level[i] * 14u / 100u, live = meter[i] / 1400u, k;
    if (stale(i, (i == part) + m * 2u)) box(x, 36, 53, 152, i == part), mid(x + 26, 168, m ? "MUTE" : PART[i], m ? DIM : INK, FONT_SMALL), seen[4u + i] = 0, budget++;
    if (stale(4u + i, lit + (live > 14u ? 14u : live) * 16u + m * 256u))
      for (k = 0; k < 14u; k++) {
        rect(x + 12, 154 - (int)k * 8, 14, 5, k < lit ? (m ? EDGE : SIGNAL) : OFF);
        rect(x + 30, 154 - (int)k * 8, 9, 5, k < live ? (k > 11u ? RED : GOLD) : OFF);
      }
  }
}
static const char *const TOOL[TOOLS] = {"CLEAR THIS PART", "CLEAR ALL STEPS", "NEW BEAT", "REOPEN SAVED BEAT", "COPY TO NEXT PATTERN"};
static void draw_tools(void) {
  char b[4] = "1";
  if (stale(9, 1)) art(8, 34, 224, 18, 0), text(12, 34, "HOLD A WHITE KEY TO:", GOLD, FONT_SMALL);
  for (uint32_t i = 0; i < TOOLS; i++) {
    uint32_t done = tool == i ? (millis() - tool_since) / 50u : 0u; /* 20: a second */
    int y = 53 + (int)i * 28;
    char name[16];
    put(put(name, "CLEAR "), PART[part]);
    if (!stale(i, (done > 20u ? 20u : done) + (i ? 0u : part * 32u))) continue;
    box(8, y, 224, 26, 0);
    if (done) rect(10, y + 22, (int)(done > 20u ? 20u : done) * 11, 3, SIGNAL);
    b[0] = (char)('1' + i), text(16, y + 5, b, SIGNAL, FONT_SMALL), text(36, y + 5, i ? TOOL[i] : name, INK, FONT_SMALL);
  }
}

static const struct {
  const char *name;
  uint8_t swing, late[3], loose;
} FEEL[4] = {{"TIGHT", 50, {0, 0, 0}, 0}, {"NOD", 58, {6, 0, 4}, 12}, {"LATE", 60, {26, 4, 14}, 25}, {"DRUNK", 66, {34, 12, 24}, 70}};
static uint32_t feel_now(void) {
  uint32_t i;
  for (i = 0; i < 4u; i++)
    if (pj.swing == FEEL[i].swing && pj.loose == FEEL[i].loose && pj.late[0] == FEEL[i].late[0] && pj.late[1] == FEEL[i].late[1] && pj.late[2] == FEEL[i].late[2]) break;
  return i;
}
static void draw_feel(void) { /* where each part lands against the beat */
  static const char *const LANE[4] = {"KICK", "SNARE", "HATS", "BASS"};
  uint32_t i, k, cur = feel_now();
  if (stale(0, pj.late[0] + pj.late[1] * 64u + pj.late[2] * 4096u + (uint32_t)pj.loose * 262144u + (uint32_t)pj.swing * 33554432u)) {
    box(8, 36, 224, 100, 0);
    for (i = 0; i < 4u; i++) {
      int y = 43 + (int)i * 23, ms = i ? pj.late[i - 1u] : 0, off = pj.swing - 50;
      text(14, y, LANE[i], INK, FONT_SMALL);
      for (k = 0; k < 4u; k++) {
        int x = 66 + (int)k * 42, at = x + ms / 2 + (k & 1u ? off / 2 : 0);
        rect(x, y - 2, 1, 20, EDGE);
        if (pj.loose) rect(at, y + 7, 5 + pj.loose / 8, 2, GOLD);
        rect(at, y + 2, 5, 12, SIGNAL);
      }
    }
  }
  for (i = 0; i < 4u; i++)
    if (stale(1u + i, i == cur)) box(8 + (int)i * 57, 146, 53, 40, i == cur), mid(34 + (int)i * 57, 158, FEEL[i].name, INK, FONT_SMALL);
}
static void draw_dirt(void) {
  static const char *const MOVE[3] = {"REPEAT", "FILTER", "TAPE STOP"};
  uint32_t i;
  if (stale(0, pj.grit + pj.wobble * 128u + pj.vinyl * 16384u + (uint32_t)pj.echo * 2097152u)) {
    uint32_t ph = 0, hold = 1u + pj.grit / 8u, seed = 9;
    int32_t y0 = 82, y, s = 0;
    box(8, 36, 224, 92, 0);
    for (int x = 0; x < 216; x++) {
      if ((uint32_t)x % hold == 0u) s = sine(ph) * 9 / 10;
      seed = seed * 1103515245u + 12345u;
      y = 82 - ((s * (100 - pj.echo * (x / 54) / 8) / 100) >> 10) - (int32_t)((seed >> 16) % (1u + pj.vinyl / 9u));
      line(12 + (x ? x - 1 : 0), y0, 12 + x, y, SIGNAL);
      y0 = y, ph += 0xFFFFFFFFu / 54u + (uint32_t)(sine((uint32_t)x * 30000000u) * pj.wobble) * 8u;
    }
  }
  for (i = 0; i < 3u; i++) { /* the last three black keys */
    uint32_t on = punch >> i & 1u;
    int w = i == 2u ? 82 : 67, x = 8 + (int)i * 71;
    if (stale(1u + i, on)) box(x, 142, w, 44, (int)on), mid(x + w / 2, 147, MOVE[i], INK, FONT_SMALL), mid(x + w / 2, 165, i == 0u ? "HOLD C#" : i == 1u ? "HOLD D#" : "HOLD F#", on ? INK : GOLD, FONT_SMALL);
  }
}

static void draw_scratch(void) { /* sixteen moves, a white key each */
  for (uint32_t i = 0; i < MOVES; i++) {
    int x = 8 + (int)(i % 4u) * 57, y = 36 + (int)(i / 4u) * 39;
    if (stale(i, (i == move) + (samples ? 2u : 0u))) box(x, y, 53, 35, i == move), mid(x + 26, y + 9, MOVE_NAME[i], samples ? INK : DIM, FONT_SMALL);
  }
}
static void draw_hsfx(void) { /* the four effects over their knobs, and the machine each part comes out of */
  static const char *const ON[4][2] = {{"BASS", "+KEYS"}, {"KEYS", ""}, {"KEYS", ""}, {"ALL", ""}};
  uint32_t i;
  for (i = 0; i < 4u; i++) {
    int x = 8 + (int)i * 57;
    uint32_t live = i == FX_PUMP ? pump_now * 41u / 100u : 0u;
    if (stale(i, pj.fx[i] != 0u)) box(x, 36, 53, 62, 0), mid(x + 26, ON[i][1][0] ? 41 : 49, ON[i][0], pj.fx[i] ? INK : DIM, FONT_SMALL), mid(x + 26, 57, ON[i][1], pj.fx[i] ? INK : DIM, FONT_SMALL), seen[4u + i] = 0, budget++;
    if (stale(4u + i, pj.fx[i] + live * 128u)) {
      rect(x + 6, 80, 41, 6, OFF), rect(x + 6, 80, pj.fx[i] * 41 / 100, 6, SIGNAL);
      if (i == FX_PUMP) rect(x + 6, 89, 41, 3, OFF), rect(x + 6, 89, (int)live, 3, GOLD); /* how hard it holds now */
    }
  }
  if (stale(12, 1)) art(8, 104, 224, 18, 0), text(12, 104, "MACHINE", GOLD, FONT_SMALL), right(230, 104, "ALGORITHM KNOB", DIM);
  for (i = 0; i < PARTS; i++) {
    int x = 8 + (int)i * 57;
    if (stale(8u + i, pj.machine[i] + (i == part) * 8u)) box(x, 124, 53, 62, i == part), mid(x + 26, 132, PART[i], i == part ? INK : DIM, FONT_SMALL), mid(x + 26, 158, MACHINE_NAME[pj.machine[i] % MACHINES], pj.machine[i] ? GOLD : INK, FONT_SMALL);
  }
}
static void draw_song(void) { /* sixteen places, a white key each */
  for (uint32_t i = 0; i < PLACES; i++) {
    uint32_t e = pj.song[i], here = song_at == i;
    int x = 8 + (int)(i % 4u) * 57, y = 36 + (int)(i / 4u) * 39;
    char b[8] = "-";
    if (!stale(i, e + (i == place) * 64u + here * 128u + (uint32_t)pj.song_on * 256u)) continue;
    box(x, y, 53, 35, i == place);
    if (e) put_int(put(letter(b, (e - 1u) % 4u), " x"), (int32_t)((e - 1u) / 4u) + 1);
    mid(x + 26, y + 9, b, here ? GOLD : e && pj.song_on ? INK : DIM, FONT_SMALL);
    if (here) rect(x + 6, y + 28, 41, 3, SIGNAL);
  }
}

static const char *title(void) {
  static const char *const T[] = {"BEAT", "", "STEPS", "CHORDS", "MIX", "TOOLS", "FEEL", "DIRT", "SONG", "SCRATCH", "HS FX"};
  return scr == S_SOUND ? part == DRUMS ? "KIT" : part == SAMPLE ? "CHOP" : PART[part] : T[scr];
}
void ui_draw(void) {
  static uint8_t was_scr = 0xFF, was_part;
  static uint32_t t;
  cell_t c[4];
  char b[16];
  const char *w = recording() || (rec_on && playing) ? "REC" : mode == SOAK ? "TEST" : mode == LOADING ? "OPEN" : playing ? "PLAY" : "STOP";
  uint32_t i, sync = sync_bpm && mode == IDLE; /* the clock's tempo, SYNC, and a sign for play or stop between them */
  if (millis() - t < 15u) return;
  t = millis();
  if (scr != was_scr || (part != was_part && (scr == S_SOUND || scr == S_STEPS))) redraw(), was_scr = scr;
  was_part = part;
  if (say && millis() - say_t > 1400u) say = 0, redraw();
  if (bar >= nbars) bar = 0; /* another beat was opened */
  budget = 6;
  if (stale(H_BACK, 1)) art(0, 30, 240, 210, 0), budget = 6;
  put(put(put_int(b, sync ? sync_bpm : pj.bpm), " "), sync ? "SYNC" : w);
  if (stale(H_HEAD, hash(title()) ^ hash(b) * 3u ^ hash(w) * 5u ^ dirty)) {
    rect(0, 0, 240, 28, BAR), rect(0, 28, 240, 2, RED);
    for (i = 0; i < LOGO_W * LOGO_H; i++) pixel(6 + (int)(i % LOGO_W), 6 + (int)(i / LOGO_W), ART_LOGO[i]);
    text(88, 6, title(), INK, FONT_SMALL);
    if (dirty) rect(156, 12, 5, 5, GOLD); /* not saved yet */
    right(234, 6, b, w[0] == 'R' ? RED : sync ? GOLD : SIGNAL);
    for (i = 0; sync && i < 6u; i++) rect(195 + (int)i, playing ? 9 + (int)i : 11, 1, playing ? 12 - 2 * (int)i : 6, w[0] == 'R' ? RED : INK);
  }
  knobs(c);
  for (i = 0; i < 4u; i++)
    if (stale(H_KNOB + i, hash(c[i].name) * 7u ^ hash(c[i].v))) {
      int x = 4 + (int)i * 59;
      box(x, 198, 55, 38, 0);
      mid(x + 27, 200, c[i].name, DIM, FONT_SMALL), mid(x + 27, 217, c[i].v, INK, FONT_SMALL);
    }
  if (say) {
    if (stale(H_SAY, hash(say))) box(12, 92, 216, 48, 1), mid(120, 108, say, INK, FONT_SMALL);
    return;
  }
  switch (scr) {
    case S_BEAT: draw_beat(); break;
    case S_SOUND: part == DRUMS ? draw_kit() : part == SAMPLE ? draw_chop() : draw_wave(part); break;
    case S_STEPS: draw_steps(); break;
    case S_CHORDS: draw_chords(); break;
    case S_MIX: draw_mix(); break;
    case S_FEEL: draw_feel(); break;
    case S_DIRT: draw_dirt(); break;
    case S_SONG: draw_song(); break;
    case S_SCR: draw_scratch(); break;
    case S_HSFX: draw_hsfx(); break;
    default: draw_tools(); break;
  }
}

/* ---- recording a take, the test */
void rec_start(void) { /* and stop */
  if (recording()) {
    muted = 1; /* from here the interrupt no longer records, so mode stays put */
    mode = mode == ARMED ? IDLE : RECORDED;
    if (mode == IDLE) muted = 0;
  } else if (mode == IDLE) {
    silence();
    part = SAMPLE, scr = S_SOUND;
    mode = ARMED;
    muted = 0;
  }
}

/* ---- keys */
static uint8_t down_n[KEY_COUNT][4], down_part[KEY_COUNT], down_count[KEY_COUNT];
static uint32_t steps_at(uint32_t i) { return bar * 16u + i; }
static void note_off(uint32_t p, uint32_t n) { /* unless another key still holds it */
  for (uint32_t k = 0; k < KEY_COUNT; k++)
    for (uint32_t i = 0; i < down_count[k]; i++)
      if (down_part[k] == p && down_n[k][i] == n) return;
  send(p == BASS ? E_BASS_OFF : E_KEY_OFF, (uint8_t)n, 0);
}
static void play_white(uint32_t k, uint32_t w, int d) {
  uint32_t i;
  if (part == DRUMS) {
    pad = (uint8_t)(w % PADS);
    send(E_DRUM, pad, w < PADS ? 105 : 55); /* the upper eight are the soft hits */
  } else if (part == SAMPLE) {
    chop = (uint8_t)w, move = 0xFF;
    if (samples) send(E_CHOP, chop, 100);
    else ui_say("NO SAMPLE YET");
  } else {
    degree = (int8_t)d;
    down_part[k] = part, down_count[k] = (uint8_t)notes_at(part, d, down_n[k]);
    for (i = 0; i < down_count[k]; i++) {
      send(part == BASS ? E_BASS : E_KEY, down_n[k][i], (uint8_t)i);
      last_notes[i] = down_n[k][i];
    }
    last_count = down_count[k];
  }
  if (rec_on) dirty = 1;
}
/* ---- patterns, undo */
void ui_sync(void) {
  if (view != play_pat) view = play_pat, held_step = 0xFF;
  if (bar >= nbars) bar = 0;
}
static void pick(uint32_t p) { /* playing: it comes in when this one ends */
  if (playing && song_at < PLACES) {
    ui_say("THE SONG IS PLAYING");
    return;
  }
  next_pat = (uint8_t)p;
  if (!playing) play_pat = (uint8_t)p, ui_sync();
}
static void go_back(int back) {
  static char b[24];
  int p = undo(back);
  if (p < 0) {
    ui_say(back ? "NOTHING TO UNDO" : "NOTHING TO REDO");
    return;
  }
  dirty = 1, held_step = 0xFF;
  if (!playing) pick((uint32_t)p);
  ui_sync();
  letter(put(b, back ? "UNDONE IN " : "REDONE IN "), (uint32_t)p);
  ui_say(b);
}
static void step_key(uint32_t i, uint32_t down) { /* a step: press an empty one to add, a lit one to take away; hold and turn LEVEL to change */
  uint32_t s = steps_at(i), k, count, was;
  uint8_t n[4];
  was = part == DRUMS ? pt->drum[pad][s] : part == SAMPLE ? pt->cut[s] : part == BASS ? pt->bass[s] : pt->keys[s][0];
  if (down) {
    held_step = (uint8_t)s, held_was = was != 0, held_turned = 0;
    if (was) return;
    keep(view);
    if (part == DRUMS) {
      pt->drum[pad][s] = step_vel;
      if (!playing) send(E_DRUM, pad, step_vel);
    } else if (part == SAMPLE) {
      pt->cut_vel[s] = step_vel, pt->cut[s] = (uint8_t)(move < MOVES ? 17u + move : chop + 1u);
      if (!playing && samples && move < MOVES) send(E_SCR, move, step_vel), send(E_SCR_OFF, move, 0);
      else if (!playing && samples) send(E_CHOP, chop, step_vel);
    } else {
      count = notes_at(part, degree, n);
      if (part == BASS) {
        pt->bass_len[s] = note_len, pt->bass[s] = n[0];
      } else {
        pt->keys_len[s] = note_len;
        for (k = count; k-- > 0;) pt->keys[s][k] = n[k];
      }
    }
    dirty = 1;
  } else if ((held_step & 15u) == i && held_step != 0xFFu) {
    if (held_was && !held_turned && held_step == s) {
      keep(view);
      if (part == DRUMS) pt->drum[pad][s] = 0;
      else if (part == SAMPLE) pt->cut[s] = 0;
      else if (part == BASS) pt->bass[s] = 0;
      else
        for (k = 0; k < 4u; k++) pt->keys[s][k] = 0;
      dirty = 1;
    }
    held_step = 0xFF;
  }
}
static void go_bar(uint32_t b) {
  if (b >= nbars) ui_say("TURN BARS UP FIRST");
  else bar = (uint8_t)b;
}
static int all_play(void) { return pj.key > 23u && part >= BASS && scr != S_STEPS && scr != S_SONG && scr != S_TOOLS; } /* no key: all 27 are notes */
void ui_key(uint32_t k, uint32_t down) {
  static char b[16];
  uint32_t w, i;
  if (k >= KEY_COUNT || (down && mode != IDLE)) return;
  for (w = 0; w < 16u && WHITE_KEY[w] != k; w++) {}
  if (!down) {
    uint32_t n = down_count[k];
    if (k == scr_key) scr_key = 0xFF, send(E_SCR_OFF, move, 0);
    down_count[k] = 0;
    for (i = 0; i < n; i++) note_off(down_part[k], down_n[k][i]);
    if (w < 16u && scr == S_STEPS) step_key(w, 0);
    if (w == tool) tool = 0xFF;
    for (i = 0; i < 3u; i++)
      if (BLACK_KEY[8u + i] == k) punch = (uint8_t)(punch & ~(1u << i));
    return;
  }
  if (scr == S_SONG && w < 16u) { /* up to the first empty place */
    for (place = 0; place < w && pj.song[place]; place++) {}
    return;
  }
  if (scr == S_SCR && w < 16u) {
    if (!samples) {
      ui_say("NO SAMPLE YET");
      return;
    }
    move = (uint8_t)w, scr_key = (uint8_t)k, send(E_SCR, move, 100);
    if (rec_on) dirty = 1;
    return;
  }
  if (scr == S_TOOLS) {
    if (w < TOOLS) tool = (uint8_t)w, tool_since = millis();
    return;
  }
  if (all_play() && !(scr == S_DIRT && k >= BLACK_KEY[8] && w == 16u)) {
    play_white(k, 0, (int)k + (part == BASS ? 0 : 1));
    return;
  }
  if (w < 16u) {
    if (scr == S_STEPS) step_key(w, 1);
    else play_white(k, w, (int)w);
    return;
  }
  for (i = 0; i < 11u && BLACK_KEY[i] != k; i++) {}
  if (i < 4u) {
    pj.mute ^= (uint8_t)(1u << i), dirty = 1;
    if (scr != S_BEAT && scr != S_MIX) put(put(b, PART[i]), pj.mute >> i & 1u ? " MUTED" : " ON"), ui_say(b); /* this screen doesn't show it */
  } else if (i < 8u) {
    go_bar(i - 4u);
    if (scr != S_BEAT && scr != S_STEPS && bar == i - 4u) put_int(put(b, "BAR "), bar + 1), ui_say(b);
  }
  else if (i < 11u) punch = (uint8_t)(punch | 1u << (i - 8u)); /* held: repeat, filter, tape stop */
}
void ui_note(uint32_t n, uint32_t vel) { /* MIDI: the chosen part, drums and chops from note 36 */
  static uint8_t on[2];
  if (vel && mode != IDLE) return;
  if (part == DRUMS && vel && n >= 36u && n < 36u + PADS) send(E_DRUM, (uint8_t)(n - 36u), (uint8_t)vel);
  if (part == SAMPLE && vel && n >= 36u && n < 36u + CHOPS && samples) send(E_CHOP, (uint8_t)(n - 36u), (uint8_t)vel);
  if (part >= BASS && vel) send(part == BASS ? E_BASS : E_KEY, (uint8_t)fit((int)n), 0), on[part == KEYS] = 1;
  if (!vel) {
    if (on[0]) send(E_BASS_OFF, (uint8_t)fit((int)n), 0);
    if (on[1]) send(E_KEY_OFF, (uint8_t)fit((int)n), 0);
  }
  if (vel && rec_on) dirty = 1;
}

/* ---- buttons */
static void let_go(void) { /* the part changed under held keys: end their notes */
  for (uint32_t k = 0; k < KEY_COUNT; k++) {
    uint32_t n = down_count[k];
    down_count[k] = 0;
    for (uint32_t i = 0; i < n; i++) note_off(down_part[k], down_n[k][i]);
  }
  if (scr_key != 0xFF) scr_key = 0xFF, send(E_SCR_OFF, 0xFF, 0);
  held_step = tool = 0xFF;
}
static void choose(uint32_t p) {
  if (p == part) return;
  let_go(), part = (uint8_t)p, last_count = 0;
}
void ui_button(uint32_t b) {
  if (recording()) { /* only REC (stop) while a take is coming in */
    if (b == BTN_REC) rec_start();
    return;
  }
  if (mode == SOAK) {
    if (b == BTN_PLAY) soak_toggle();
    return;
  }
  if (mode != IDLE) return;
  held_step = tool = 0xFF;
  switch (b) {
    case BTN_HOME: scr = S_BEAT; break;
    case BTN_SEL:
      choose((part + 1u) % PARTS);
      if ((scr == S_CHORDS && part != KEYS) || scr == S_SCR) scr = S_SOUND;
      break;
    case BTN_EDIT:
      if (scr == S_SOUND && part == SAMPLE && samples && !listening) { /* again: follow the sample, or not */
        if (pj.heard_key > 23u && !pj.heard_bpm) ui_say("KEY AND TEMPO UNSURE");
        else follow_set(!pj.follow), ui_say(pj.follow ? "FOLLOWING THE SAMPLE" : "BACK TO YOUR KEY");
      }
      choose(SAMPLE), scr = S_SOUND;
      break;
    case BTN_ENV: scr = S_SOUND; break;
    case BTN_SEQ: let_go(), scr = scr == S_STEPS ? S_SONG : S_STEPS; break;
    case BTN_ARP: choose(KEYS), scr = S_CHORDS; break;
    case BTN_GLO: scr = scr == S_MIX ? S_TOOLS : S_MIX; break;
    case BTN_OCT_DOWN:
    case BTN_OCT_UP: {
      int d = b == BTN_OCT_UP ? 1 : -1;
      if (button_held(BTN_HOME)) { /* hold HOME: undo, redo */
        go_back(d < 0);
        break;
      }
      if (scr == S_STEPS || part < BASS) {
        bar = (uint8_t)((bar + (uint32_t)(d + nbars)) % nbars);
      } else {
        int8_t *o = &pj.oct[part == KEYS];
        if (*o + d >= -2 && *o + d <= 2) *o = (int8_t)(*o + d), dirty = 1;
        ui_say(*o == -2 ? "OCTAVE -2" : *o == -1 ? "OCTAVE -1" : *o == 0 ? "OCTAVE 0" : *o == 1 ? "OCTAVE +1" : "OCTAVE +2");
      }
      break;
    }
    case BTN_PLAY:
      if (!playing && sync_run) ui_say("ON THE NEXT BAR");
      send(playing ? E_STOP : E_PLAY, 0, 0);
      break;
    case BTN_REC:
      if (rec_on) {
        rec_on = 0;
      } else if (scr == S_SOUND && part == SAMPLE) {
        ui_say(playing ? "HOLD REC: STOP+SAMPLE" : "HOLD REC TO SAMPLE");
      } else {
        rec_on = 1;
        if (!playing) ui_button(BTN_PLAY);
      }
      break;
    case BTN_SAVE:
      if (playing) ui_say("STOP FIRST, THEN SAVE");
      else if (listening == 1u) ui_say("STILL LISTENING");
      else save_start(0);
      break;
    case BTN_LFO: scr = S_FEEL; break;
    case BTN_FX:
      if (scr == S_DIRT) fx_part = part, choose(SAMPLE), scr = S_SCR;
      else if (scr == S_SCR) choose(fx_part), scr = S_HSFX; /* back to the part it came with */
      else scr = S_DIRT;
      break;
    default: break;
  }
}

/* ---- knobs */
static uint8_t turn(uint8_t v, int32_t d, int lo, int hi) {
  int x = v + (int)d;
  dirty = 1;
  return (uint8_t)(x < lo ? lo : x > hi ? hi : x);
}
static void set_key(int32_t d) {
  uint32_t k = turn(pj.key, d, 0, 24);
  let_go(), key_to(k, (int)(k % 12u) - pj.key % 12), last_count = 0;
}
void follow_set(uint32_t on) {
  dirty = 1, let_go();
  if (on) {
    pj.was_key = pj.key, pj.was_bpm = pj.bpm, pj.moved = 0;
    if (pj.heard_key < 24u) {
      if (pj.key < 24u) pj.moved = (int8_t)((pj.heard_key % 12 - pj.key % 12 + 17) % 12 - 5); /* the nearer way */
      key_to(pj.heard_key, pj.moved);
    }
    if (pj.heard_bpm) pj.bpm = pj.heard_bpm;
  } else if (pj.was_bpm) {
    if (pj.heard_key < 24u) key_to(pj.was_key, pj.key == pj.heard_key ? -pj.moved : pj.was_key % 12 - pj.key % 12);
    if (pj.heard_bpm && pj.bpm == pj.heard_bpm) pj.bpm = pj.was_bpm; /* a tempo set by hand since then stays */
  }
  pj.follow = (uint8_t)(on != 0u), last_count = 0;
}
static void set_sound(int32_t d) { /* ALGORITHM */
  if (scr == S_BEAT || scr == S_MIX || scr == S_TOOLS || scr == S_DIRT || scr == S_SONG) return; /* nothing there shows it */
  if (scr == S_FEEL) {
    uint32_t f = feel_now(), i;
    f = f > 3u ? (d > 0 ? 0u : 3u) : (f + (d > 0 ? 1u : 3u)) % 4u;
    pj.swing = FEEL[f].swing, pj.loose = FEEL[f].loose, dirty = 1;
    for (i = 0; i < 3u; i++) pj.late[i] = FEEL[f].late[i];
  } else if (scr == S_HSFX) pj.machine[part] = turn(pj.machine[part], d > 0 ? 1 : -1, 0, MACHINES - 1);
  else if (part == DRUMS) pad = (uint8_t)((pad + (uint32_t)(d + 64)) % PADS);
  else if (scr == S_SCR) pj.sc_chop = turn(pj.sc_chop, d, 0, CHOPS - 1);
  else if (part == SAMPLE) chop = (uint8_t)((chop + (uint32_t)(d + 64)) % CHOPS), move = 0xFF;
  else if (scr == S_STEPS) degree = (int8_t)(degree + d < -7 ? -7 : degree + d > 21 ? 21 : degree + d);
  else if (part == BASS) pj.bsound = turn(pj.bsound, d, 0, B_SOUNDS - 1);
  else pj.ksound = turn(pj.ksound, d, 0, K_SOUNDS - 1);
}
static void chop_edge(uint32_t e, int32_t d) {
  chop_t c = pj.chop[chop];
  int32_t by = d * (d > 2 || d < -2 ? 1024 : 128), v = (int32_t)(e ? c.end : c.start) + by;
  if (!samples) return;
  if (e) c.end = (uint32_t)(v < (int32_t)c.start + 128 ? (int32_t)c.start + 128 : v > (int32_t)samples ? (int32_t)samples : v);
  else c.start = (uint32_t)(v < 0 ? 0 : v > (int32_t)c.end - 128 ? (int32_t)c.end - 128 : v);
  if (c.end > samples || c.start + 128u > c.end) return;
  pj.chop[chop].start = c.start, pj.chop[chop].end = c.end, dirty = 1;
}
static void step_level(int32_t d) {
  uint32_t s = held_step;
  if (part < BASS) step_vel = turn(step_vel, d * 3, 1, 127);
  else note_len = turn(note_len, d, 1, 32);
  if (s == 0xFFu) return;
  if (held_was && !held_turned) keep(view); /* one it just added is already kept */
  held_turned = 1;
  if (part == DRUMS) pt->drum[pad][s] = step_vel;
  if (part == SAMPLE) pt->cut_vel[s] = step_vel;
  if (part == BASS) pt->bass_len[s] = note_len;
  if (part == KEYS) pt->keys_len[s] = note_len;
}
static void set_bars(int32_t d) {
  uint32_t was = nbars, now = turn(nbars, d, 1, 4), s, p, i;
  if (now == was) return;
  keep(view);
  for (s = was * 16u; s < now * 16u; s++) { /* a new bar starts as a copy, unless it holds something */
    uint32_t bar0 = s & ~15u, any = 0, from = s - was * 16u;
    if (s == bar0) {
      for (i = 0; i < 16u; i++)
        for (p = 0; p < PARTS; p++) any |= (uint32_t)step_on_at(p, bar0 + i);
      if (any) {
        s += 15u;
        continue;
      }
    }
    for (p = 0; p < PADS; p++) pt->drum[p][s] = pt->drum[p][from];
    pt->cut[s] = pt->cut[from], pt->cut_vel[s] = pt->cut_vel[from], pt->bass[s] = pt->bass[from], pt->bass_len[s] = pt->bass_len[from];
    for (p = 0; p < 4u; p++) pt->keys[s][p] = pt->keys[from][p];
    pt->keys_len[s] = pt->keys_len[from];
  }
  nbars = (uint8_t)now;
  if (bar >= now) bar = (uint8_t)(now - 1u);
}
void ui_knob(uint32_t e, int32_t d) {
  uint32_t k = e - ENC_KNOB1;
  chop_t *c = &pj.chop[chop];
  if (mode != IDLE || !d) return;
  if (d > 32) d = 32;
  if (d < -32) d = -32;
  if (e == ENC_SELECT) {
    choose((part + (uint32_t)(d > 0 ? 1 : PARTS - 1)) % PARTS);
    if ((scr == S_CHORDS && part != KEYS) || scr == S_SCR) scr = S_SOUND;
    return;
  }
  if (e == ENC_ALGORITHM) {
    set_sound(d);
    return;
  }
  if (e == ENC_PRESETS) {
    pick((next_pat + (d > 0 ? 1u : PATS - 1u)) % PATS);
    return;
  }
  if (k > 3u) return;
  switch (scr) {
    case S_BEAT:
      if (k == 0u && sync_bpm) ui_say("THE CLOCK SETS THE TEMPO");
      else if (k == 0u) pj.bpm = turn(pj.bpm, d, 50, 180);
      if (k == 1u) pj.swing = turn(pj.swing, d, 50, 75);
      if (k == 2u) set_bars(d);
      if (k == 3u) set_key(d);
      break;
    case S_SOUND:
      if (part == DRUMS) {
        if (k == 0u) set_sound(d);
        if (k == 1u) pj.pad_level[pad] = turn(pj.pad_level[pad], d * 2, 0, 100);
        if (k == 2u) pj.kit = turn(pj.kit, d > 0 ? 1 : -1, 0, KITS - 1);
        if (k == 3u) pj.level[DRUMS] = turn(pj.level[DRUMS], d * 2, 0, 100);
      } else if (part == SAMPLE) {
        if (k == 0u) c->level = turn(c->level, d * 2, 0, 100);
        if (k == 1u || k == 2u) chop_edge(k - 1u, d);
        if (k == 3u) c->pitch = (int8_t)(turn((uint8_t)(c->pitch + 12), d, 0, 24) - 12);
      } else if (part == BASS) {
        uint8_t *v[4] = {&pj.btone, &pj.bdecay, &pj.bslide, &pj.bduck};
        *v[k] = turn(*v[k], d * 2, 0, 100);
      } else {
        uint8_t *v[4] = {&pj.ktone, &pj.kdecay, &pj.kattack, &pj.level[KEYS]};
        *v[k] = turn(*v[k], d * 2, 0, 100);
      }
      break;
    case S_STEPS:
      if (k == 0u) set_sound(d);
      if (k == 1u) step_level(d);
      if (k == 2u) pj.swing = turn(pj.swing, d, 50, 75);
      if (k == 3u) bar = (uint8_t)((bar + (d > 0 ? 1u : nbars - 1u)) % nbars);
      break;
    case S_CHORDS:
      if (k == 0u) let_go(), pj.chord = turn(pj.chord, d, 0, 3);
      if (k == 1u) pj.roll = turn(pj.roll, d, 0, 40);
      if (k == 2u) set_key(d);
      if (k == 3u) pj.ktone = turn(pj.ktone, d * 2, 0, 100);
      break;
    case S_MIX: pj.level[k] = turn(pj.level[k], d * 2, 0, 100); break;
    case S_FEEL:
      if (k == 3u) pj.loose = turn(pj.loose, d * 2, 0, 100);
      else pj.late[k] = turn(pj.late[k], d, 0, 50);
      break;
    case S_DIRT: {
      uint8_t *v[4] = {&pj.grit, &pj.wobble, &pj.vinyl, &pj.echo};
      *v[k] = turn(*v[k], d * 2, 0, 100);
      break;
    }
    case S_HSFX: pj.fx[k] = turn(pj.fx[k], d * 2, 0, 100); break;
    case S_SCR:
      if (k == 0u) set_sound(d);
      if (k == 1u) pj.sc_reach = turn(pj.sc_reach, d * 5, 25, 200);
      if (k == 2u) pj.sc_speed = turn(pj.sc_speed, d > 0 ? 1 : -1, 0, 2);
      if (k == 3u) pj.chop[pj.sc_chop].level = turn(pj.chop[pj.sc_chop].level, d * 2, 0, 100);
      break;
    case S_SONG: {
      uint8_t *e = &pj.song[place];
      uint32_t last = place + 1u == PLACES || !e[1];
      int p = *e ? (*e - 1) % 4 : -1, times = *e ? (*e - 1) / 4 : 0;
      dirty = 1;
      if (k == 0u) p = p + (d > 0 ? 1 : -1), p = p > 3 ? 3 : p < 0 && !last ? 0 : p; /* only the last place can be emptied */
      if (k == 1u) times += d > 0 ? 1 : -1, times = times < 0 ? 0 : times > 7 ? 7 : times;
      if (k < 2u) *e = (uint8_t)(p < 0 ? 0 : 1 + p + 4 * times);
      if (k == 2u) pj.song_on = d > 0;
      if (k == 3u) pj.song_stop = d > 0;
      break;
    }
    default:
      if (k == 2u) go_back(d < 0);
      if (k == 0u) monitor = d > 0;
      if (k == 1u) style = (uint8_t)((style + (d > 0 ? 1u : STARTERS - 1u)) % STARTERS);
      break;
  }
}

static void clear_part(uint32_t p) {
  uint32_t s, i;
  for (s = 0; s < STEPS; s++) {
    if (p == DRUMS)
      for (i = 0; i < PADS; i++) pt->drum[i][s] = 0;
    if (p == SAMPLE) pt->cut[s] = 0;
    if (p == BASS) pt->bass[s] = 0;
    if (p == KEYS)
      for (i = 0; i < 4u; i++) pt->keys[s][i] = 0;
  }
  dirty = 1;
}
static void tools_poll(void) {
  uint32_t t = tool;
  if (t == 0xFFu || millis() - tool_since < 1000u || mode != IDLE) return;
  tool = 0xFF;
  if (t < 2u) keep(view);
  if (t == 0u) clear_part(part), ui_say("PART CLEARED");
  if (t == 1u) {
    for (uint32_t p = 0; p < PARTS; p++) clear_part(p);
    ui_say("STEPS CLEARED");
  }
  if (t == 4u) {
    uint32_t to = (view + 1u) % PATS;
    static char b[] = "COPIED TO A";
    keep(to), *pat_at(to) = *pt, *bars_at(to) = nbars, b[10] = (char)('A' + to);
    dirty = 1, pick(to), ui_say(b);
  } else if (t >= 2u) {
    silence(), scr = S_BEAT;
    if (t == 2u) listening = 0, samples = 0, project_new(style), dirty = 1, muted = 0, ui_say("NEW BEAT");
    else muted = 0, reopen = 1, load_start();
  }
}

static uint32_t key_lights(void) { /* a key is lit only for what the screen shows: what is chosen, on, or to be pressed */
  uint32_t i, on, lit = 0, all = (uint32_t)all_play();
  if (mode != IDLE) return 0; /* the keys do nothing */
  for (i = 0; i < 16u; i++) {
    uint32_t s = steps_at(i);
    if (scr == S_TOOLS) on = i < TOOLS;
    else if (scr == S_SCR) on = samples && i == move;
    else if (scr == S_SONG) on = (pj.song[i] || i == place) ^ (song_at == i);
    else if (scr == S_STEPS) on = (playing && now_step == s) ^ (part == DRUMS ? pt->drum[pad][s] != 0 : step_on_at(part, s) != 0);
    else if (part == DRUMS) on = i < PADS && (scr == S_SOUND && i == pad) ^ (pad_flash[i % PADS] != 0);
    else if (part == SAMPLE) on = samples && (scr == S_SOUND && i == chop) ^ (pad_flash[PADS + i] != 0);
    else on = down_count[WHITE_KEY[i]] != 0;
    lit |= (uint32_t)(on != 0u) << WHITE_KEY[i];
  }
  for (i = 0; i < 11u; i++) {
    uint32_t k = BLACK_KEY[i];
    if (i >= 8u && (scr == S_DIRT || punch >> (i - 8u) & 1u)) on = 1; /* hold these */
    else if (all) on = down_count[k];
    else if (i < 4u) on = (scr == S_BEAT || scr == S_MIX) && !(pj.mute >> i & 1u);
    else on = i < 8u && (scr == S_BEAT || scr == S_STEPS) && i - 4u == bar;
    lit |= (uint32_t)(on != 0u) << k;
  }
  return lit;
}
static void leds(void) {
  uint32_t i, lit = key_lights();
  for (i = 0; i < KEY_COUNT; i++) led_key((int)i, (int)(lit >> i & 1u));
  led_button(BTN_REC, recording() || rec_on);
  led_button(BTN_PLAY, playing);
  led_button(BTN_SAVE, mode == SAVING || dirty);
  led_button(BTN_HOME, scr == S_BEAT), led_button(BTN_EDIT, scr == S_SOUND && part == SAMPLE);
  led_button(BTN_ENV, scr == S_SOUND && part != SAMPLE), led_button(BTN_SEQ, scr == S_STEPS || scr == S_SONG);
  led_button(BTN_LFO, scr == S_FEEL), led_button(BTN_FX, scr == S_DIRT || scr == S_SCR || scr == S_HSFX);
  led_button(BTN_ARP, scr == S_CHORDS), led_button(BTN_GLO, scr == S_MIX || scr == S_TOOLS);
}
void ui_input(void) {
  uint32_t i;
  for (i = 0; i < BTN_COUNT; i++)
    if (button_pressed((int)i)) {
      if (i == BTN_REC) rec_since = millis(), rec_wait = !recording() && scr == S_SOUND && part == SAMPLE;
      ui_button(i);
    }
  if (rec_wait && !button_held(BTN_REC)) rec_wait = 0;
  if (rec_wait && millis() - rec_since > 600u) rec_wait = 0, say = 0, redraw(), rec_start();
  for (i = 0; i < KEY_COUNT; i++) {
    if (key_pressed((int)i)) ui_key(i, 1);
    if (key_released((int)i)) ui_key(i, 0);
  }
  for (i = 0; i < ENC_COUNT; i++) ui_knob(i, encoder((int)i));
  tools_poll();
  leds();
}
void ui_init(void) { led_backlight(1), redraw(); }
