/* SPDX-License-Identifier: MPL-2.0 */
/* ICICLE: every limit in one place. If the FM-1 runs short of CPU or RAM, change it here only. */
#pragma once
#define IC_VOICES      6            /* fallback: 4 */
#define IC_GRAINS      4            /* one per sprout; fallback: 2 */
#define IC_GRAIN_BUF   16384        /* power of two, int16: 0.37 s; fallback: 8192 */
#define IC_DELAY_MAX   33200        /* int16: 0.752 s; fallback: 23000 (0.52 s) */
#define IC_CHORUS_BUF  2048         /* float, power of two: 46 ms */
#define IC_REV_LINE    4096         /* float, four of them, power of two */
#define IC_REV_AP      512          /* float, four diffusers, power of two */
#define IC_TAB         512          /* one cycle of the wavetable */
#define IC_HARM        160          /* harmonics kept for each shape */
#define IC_BANDS       7            /* band-limited copies of the cycle */
#define IC_CHUNK       32           /* control rate: parameters move every 32 samples */
#define IC_FPS_MS      33           /* screen: at most 30 pictures a second */
#define IC_SLOTS       16           /* sculptures kept by SAVE */
#define IC_EV          156          /* notes and knob moves in a loop */
#define IC_SR          44117.647f   /* the FM-1's real rate: 24 MHz / 544 */
