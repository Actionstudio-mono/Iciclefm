/* SPDX-License-Identifier: MPL-2.0 */
/* ICICLE's sound: no hardware here, the same code runs in the emulator and on the FM-1. */
#pragma once
#include <stdint.h>
#include "config.h"

/* parameters, four a page, in the order of the knobs */
enum {
    P_SHAPE, P_FILTER, P_FM, P_SPROUT,          /* HOME */
    P_DETUNE, P_CRATE, P_CWIDTH, P_CMIX,        /* FX 1 chorus */
    P_RTYPE, P_RDECAY, P_RDIFF, P_RWET,         /* FX 2 reverb */
    P_DTIME, P_DFB, P_DFILT, P_DWET,            /* FX 3 delay */
    P_SCALE, P_LIGHT, P_ROOT, P_SNAP,           /* SEL */
    P_ATT, P_DEC, P_SUS, P_REL,                 /* ENV */
    P_FOLD, P_RATIO, P_GSIZE, P_SCATTER,        /* EDIT */
    P_BRIGHT, P_BPM, P_METRO, P_MVOL,           /* GLO */
    P_ARP, P_ARATE, P_AOCT, P_AMODE,            /* ARP */
    P_LRATE, P_LDEPTH, P_LTGT, P_LWAVE,         /* LFO */
    P_QLEN, P_QSWING, P_QGATE, P_QMELT,         /* SEQ */
    P_N
};
#define IC_LFREE 75                              /* LFO rate: 0..75 free, then IC_LSYNC lengths in step with the beat */
#define IC_LSYNC 10
#define IC_DIVS 12                               /* note lengths of the delay and the arpeggiator */

typedef struct {                                 /* what the sound tells the screen */
    volatile uint32_t beat;                      /* quarter notes since the start */
    volatile uint32_t arp_steps;
    volatile uint32_t dly_ticks;                 /* one each delay time */
    volatile uint32_t notes;                     /* notes started */
    volatile int32_t arp_note;                   /* -1: none */
    volatile int32_t dly_div;                    /* the length in use (shorter than asked when it doesn't fit) */
    volatile int32_t voices;                     /* sounding now */
    volatile float level;                        /* peak of the last block, 0..1 */
    volatile int32_t q_play;                     /* the looper: 0 stopped, 1 counting in, 2 playing */
    volatile int32_t q_rec;
    volatile int32_t q_step;                     /* the step playing, the cursor when stopped, the beats left of the count-in */
    volatile uint32_t q_hits, q_full;            /* notes the loop played; events that found no room */
    volatile float lfo, lfo_ph, lfo_shape;       /* -1..1 with the depth in it; its phase */
} ic_stat_t;
extern ic_stat_t ic_stat;

/* a loop: at = the step, plus 0x80 for a knob; a = note or parameter; b = length in quarter steps or value */
typedef struct { uint8_t at, a, b; } ic_ev_t;
typedef struct { uint8_t n; ic_ev_t e[IC_EV]; } ic_loop_t;
enum { IC_Q_PLAY, IC_Q_REC, IC_Q_MOVE, IC_Q_WIPE, IC_Q_CLEAR };   /* start/stop, record, cursor by v, empty the step, empty all */

void ic_init(void);
void ic_seq(int cmd, int v);                     /* main loop */
void ic_rec_knob(int p, int32_t v);              /* main loop: a knob turned while recording */
int ic_moved(int p, int32_t *v);                 /* main loop: did the loop turn this knob? */
void ic_loop_get(ic_loop_t *d);
void ic_loop_put(const ic_loop_t *s);
const ic_loop_t *ic_loop_now(void);              /* for the screen */
void ic_scale(uint32_t mask);                    /* the notes of the scale, bit 0 = C (MELT stays in it) */
extern void (*ic_loop_out)(int32_t note, int on);     /* the loop's notes, for MIDI out; from inside the render */
void ic_set(int p, int32_t v);                   /* any time, main loop */
void ic_note(int32_t note, int on);              /* main loop */
void ic_note_isr(int32_t note, int on);          /* from inside the render (MIDI in) */
void ic_silence(void);                           /* everything off, tails too */
void ic_shed(void);                              /* the render was late: one voice fewer from now on, down to 3 */
void ic_all_off(void);                           /* keys and arpeggio let go */
void ic_wave_poll(void);                         /* main loop: builds the wave after knob 1 moved */
void ic_render(int32_t *lr, uint32_t n, float gain);
float ic_contour(float phase, float fold);       /* the wave as the screen draws it, about -1..1 */
float ic_fold(float x, float amount);
float ic_div_beats(int div);
float ic_map_time(int32_t v, float lo, float hi);   /* 0..100 -> lo..hi, even steps to the ear */
int ic_dj_side(float pos, float *hz, float *q);  /* 0..100: -1 cuts highs, +1 cuts lows, 0 off */
