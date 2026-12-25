/* SPDX-License-Identifier: MPL-2.0 */
/* ICICLE for the M-VAVE FM-1: the app's half of the contract with fm1-base (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "ICICLE"
#define APP_TAGLINE "GROW YOUR SOUND"
#define APP_SPLASH_RGB RGB(150, 220, 255)
#define APP_BLOCK 256u                   /* frames per audio half: 5.8 ms (what the USB layer expects) */
#define APP_CANVAS_PX (240u * 48u)       /* fm1-base's own screens; ICICLE draws its own */

/* flash: the sculptures and settings, the panel calibration (the platform's) */
enum { OBJ_SCULPT, OBJ_PANEL, OBJ_LOOPS1, OBJ_LOOPS2, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xD8000u, 0xDA000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_REDRAW
void app_redraw(void);
#define APP_OVERLOAD                     /* the render ran out of time: the emulator and GLO can show it */
void app_overload(void);

#define APP_HOST_EXPECT                  /* the simulator's checks: p0..p43, qplay.., page, slot, dirty, voices, tiles */
int app_expect(const char *what, int *got);
