/* SPDX-License-Identifier: GPL-3.0-only */
/* DSB FM: what the sound (engine.c), the store (store.c) and the panel (ui.c) share. */
#ifndef DSB_H
#define DSB_H
#include "adpcm.h"
#include "fm1.h"
#include "test_api.h"

#define TAKE_BLKS 1034u /* 12.0 s at 22.05 kHz */
#define TAKE_N (TAKE_BLKS * BLK_N)
#define TAKE_B (TAKE_BLKS * BLK_B)
#define ENV_N (TAKE_N / 128u)
#define CHOPS 16u
#define STEPS 64u /* 4 bars */
#define PADS 8u

enum { DRUMS, SAMPLE, BASS, KEYS, PARTS };
enum { IDLE, ARMED, RECORDING, RECORDED, SOAK, SAVING, LOADING }; /* mode: IDLE is also playing a beat */
enum { R_NONE, R_OK, R_FAIL, R_NO_USB };
enum { B_808, B_ROUND, B_SUB, B_SOUNDS };
enum { K_TINE, K_BELL, K_ORGAN, K_PAD, K_SOUNDS };

typedef struct {
  uint32_t start, end;
  int8_t pitch; /* semitones, -12..12 */
  uint8_t level, spare[2];
} chop_t;

#define PATS 4u   /* patterns A to D */
#define PLACES 16u /* in a song */
#define MOVES 16u  /* scratches */
typedef struct { /* the steps of one pattern */
  uint8_t drum[PADS][STEPS]; /* velocity, 0: no hit */
  uint8_t cut[STEPS], cut_vel[STEPS]; /* chop + 1; 17 and up: a scratch */
  uint8_t bass[STEPS], bass_len[STEPS]; /* note; length in steps */
  uint8_t keys[STEPS][4], keys_len[STEPS];
} pat_t;

#define PROJECT_VER 3u /* 1: 0.2, without what follows the chops. 2: 0.3, without fx and machine. store.c still opens both */
typedef struct { /* all of a beat but the sound of the take: saved as it is */
  uint8_t ver, bpm, swing, bars; /* swing 50..75; bars of pattern A */
  uint8_t level[PARTS], mute;    /* 0..100; bit a part */
  uint8_t key;         /* 0..11 C..B minor, 12..23 major, 24 off: every key is its own note */
  uint8_t chord, roll; /* 0 one note, 1 triad, 2 7th, 3 9th; roll in 2 ms */
  uint8_t bsound, btone, bdecay, bslide, bduck;
  uint8_t ksound, ktone, kdecay, kattack;
  int8_t oct[2]; /* bass, keys */
  uint8_t pad_level[PADS];
  pat_t a; /* pattern A. B to D: more[], saved in a sector of their own */
  chop_t chop[CHOPS];
  uint8_t kit;
  uint8_t late[3], loose;            /* snare, hats, bass: ms behind the beat; loose: how much each hit wanders */
  uint8_t grit, wobble, vinyl, echo; /* the dirt, 0..100 */
  uint8_t follow, heard_key, heard_bpm; /* the sample's own key (255: not sure) and tempo (0: not sure) */
  uint8_t was_key, was_bpm;             /* before the beat followed it */
  int8_t moved;                         /* semitones its notes moved */
  uint8_t starter;
  uint8_t bars_more[PATS - 1u];
  uint8_t song[PLACES]; /* 0: the song ends here. 1 + pattern + 4 x (times - 1) */
  uint8_t song_on, song_stop;
  uint8_t sc_chop, sc_reach, sc_speed; /* the chop under the needle; 25..200 %; 0 half, 1, 2 double */
  uint8_t fx[4];             /* 0..100 */
  uint8_t machine[PARTS];
} project_t;
_Static_assert(sizeof(project_t) % 4u == 0u && __builtin_offsetof(project_t, kit) % 4u == 0u, "an old beat is the start of a new one");

/* ---- the sound */
extern project_t pj;
extern pat_t more[PATS - 1u];
static inline pat_t *pat_at(uint32_t i) { return i ? &more[i - 1u] : &pj.a; }
static inline uint8_t *bars_at(uint32_t i) { return i ? &pj.bars_more[i - 1u] : &pj.bars; }
extern volatile uint8_t play_pat, next_pat; /* sounding, and from the next time round */
extern volatile uint8_t song_at;            /* its place in the song, 255: not in one */
void keep(uint32_t pat);                    /* before a change to a pattern: undo comes back here */
int undo(int back);                         /* 1 undo, 0 redo: the pattern it changed, -1 none left */
uint32_t undo_left(int back);
void undo_clear(void);
void each_pat(void (*f)(pat_t *p)); /* the undo steps too */
extern uint8_t take[TAKE_B];
extern uint16_t env[ENV_N];
extern volatile uint32_t samples;
extern volatile uint8_t mode, muted, playing, rec_on, monitor;
extern volatile uint8_t now_step; /* the step sounding, 0..63 */
extern volatile uint32_t rec_gaps, usb_blocks, soak_short, in_peak, late_events;
extern volatile uint16_t meter[PARTS];
enum { P_REPEAT = 1, P_FILTER = 2, P_STOP = 4 };
extern volatile uint8_t punch; /* the effects held down now */
extern volatile uint8_t pad_flash[PADS + CHOPS]; /* blocks left to light */
enum { E_DRUM, E_CHOP, E_BASS, E_BASS_OFF, E_KEY, E_KEY_OFF, E_PLAY, E_STOP, E_SCR, E_SCR_OFF };
void send(uint8_t type, uint8_t a, uint8_t b); /* loop() -> audio() */
void silence(void);                            /* mutes too: set muted = 0 after */
void find_chops(void);
void take_back(void); /* the take from before one too short to keep */
void soak_begin(void);

/* ---- scratches (scratch.c), all from the interrupt */
typedef struct {
  uint32_t on, left, step; /* playing; frames to the next step; length of this one */
} grid_t;
extern const char *const MOVE_NAME[MOVES];
void scratch(uint32_t move, uint32_t vel, uint32_t held, const grid_t *at);
void scratch_off(uint32_t move);
void scratch_stop(uint32_t now);
uint32_t scratch_on(void);
uint32_t scratch_held(void);
uint32_t scratch_again(uint32_t *move);
void scratch_play(int32_t *o, uint32_t n, const grid_t *at);

/* ---- HS FX and the machines (hsfx.c), all from the interrupt */
enum { FX_TUBE, FX_MOD, FX_SPACE, FX_PUMP };
#define MACHINES 4u
extern const char *const MACHINE_NAME[MACHINES];
extern volatile uint8_t pump_now;
void hs_machine(uint32_t part, int32_t *o, uint32_t n);
void hs_tube(uint32_t w, int32_t *o, uint32_t n); /* 0 bass, 1 keys */
void hs_mod(int32_t *o, uint32_t n);
void hs_space(int32_t *mix, const int32_t *in, uint32_t n);
void hs_pump(int32_t *o, uint32_t n);
void hs_quiet(void);

/* ---- the MIDI clock coming in (sync.c), all from the interrupt */
extern volatile uint16_t sync_bpm; /* the tempo it follows, 0: its own */
extern volatile uint8_t sync_run;  /* the other machine plays: its bar is known */
extern uint32_t sync_on, sync_len; /* ticks are coming; a tick, 1/16 frames */
void sync_block(uint32_t frames);
void sync_event(uint32_t what, uint32_t at);
uint32_t sync_wait(void);                                     /* ticks to the one its bar starts on, or just the next */
int32_t sync_frames(int32_t due);                             /* due: ticks x 100 */
int32_t sync_aim(int32_t left, int32_t due, uint32_t hard); /* frames to the next step, corrected at a tick */
static inline uint32_t tempo(void) { return sync_bpm ? sync_bpm : pj.bpm; }

/* ---- the store */
extern uint8_t save_result, load_result;
void save_start(uint32_t cut);
int save_poll(void);
void load_start(void);
void load_poll(void);
uint32_t store_word(uint32_t k); /* for test_report */

/* ---- the panel (ui.c). The Mac's tests press the same functions */
void project_new(uint32_t style);
void follow_set(uint32_t on); /* take the sample's key and tempo, or go back */
void ui_init(void);
void ui_sync(void); /* first in a pass: the pattern the panel shows */
void ui_input(void);
void ui_draw(void);
void ui_button(uint32_t b);
void ui_key(uint32_t k, uint32_t down);
void ui_knob(uint32_t e, int32_t d);
void ui_note(uint32_t note, uint32_t vel); /* a MIDI keyboard */
void ui_say(const char *s);
void rec_start(void);
void soak_toggle(void);
extern uint8_t reopen, listening; /* listening: 1 to a new take, 2 to an opened one */
extern volatile uint8_t dirty; /* changed since it was saved */
#endif
