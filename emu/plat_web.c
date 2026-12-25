/* SPDX-License-Identifier: MPL-2.0 */
/* The FM-1 as the browser plays it: the part of fm1-base's plat.h that ICICLE uses, with the real screen's bus time.
 * The app itself (app/) is compiled unchanged. */
#ifndef PLAT_HOST
#define PLAT_HOST
#endif
#include <stdint.h>
#include "app.h"
#define EXPORT __attribute__((visibility("default")))
#define RGB(r, g, b) 0
typedef __SIZE_TYPE__ sz;
void *memcpy(void *d, const void *s, sz n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, sz n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }

static uint32_t now_ms, btns, keysdn, led_btn, led_key, led_mid, tiles_bus, saves;
static int32_t enc[NE];
static uint32_t master = 2900;
static uint16_t fb[240 * 240];
/* the store in one block, kept by the browser: each object's length, then its room */
#define OBJ_ROOM 3840
static struct { int32_t len[OBJ_NOBJ]; uint8_t d[OBJ_NOBJ][OBJ_ROOM]; } flash;
static uint32_t midi_q[64], mq_w, mq_r;
static int32_t audio[512];

uint32_t plat_ms(void) { return now_ms; }
uint32_t plat_buttons(void) { return btns; }
uint32_t plat_keys(void) { return keysdn; }
int32_t plat_enc(int r) { int32_t v = enc[r]; enc[r] = 0; return v; }
void plat_lights(uint32_t b, uint32_t k, uint32_t db, uint32_t dk, int glow) { (void)db; (void)dk; (void)glow; led_btn = b; led_key = k; }
void plat_lights_mid(uint32_t b, uint32_t k) { (void)b; led_mid = k; }
int plat_midi_in(uint32_t *p, int *port) { if (mq_r == mq_w) return 0; *p = midi_q[mq_r++ & 63u]; if (port) *port = PORT_USB; return 1; }
void plat_midi_send(uint32_t p, uint32_t to) { (void)p; (void)to; }
int plat_store_load(uint32_t o, void *d, uint32_t max) { if (o >= OBJ_NOBJ || flash.len[o] <= 0) return -1; if ((uint32_t)flash.len[o] < max) max = (uint32_t)flash.len[o]; memcpy(d, flash.d[o], max); return (int)max; }
int plat_store_save(uint32_t o, const void *s, uint32_t n) { if (o >= OBJ_NOBJ || n > OBJ_ROOM) return -1; memcpy(flash.d[o], s, n); flash.len[o] = (int32_t)n; saves++; return 0; }
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    uint32_t i, j;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) fb[(y + j) * 240u + x + i] = p[j * w + i];
    tiles_bus += w * h / 256u;
}
int32_t e_cycles(void);
uint32_t plat_cpu_pct(void) { return (uint32_t)e_cycles() * 100u / 5440u; }
#include "../app/app.c"

EXPORT uint8_t *e_flash(void) { return (uint8_t *)&flash; }
EXPORT int32_t e_flash_len(void) { return (int32_t)sizeof flash; }
EXPORT void e_flash_set(int32_t n)                       /* n bytes were put there; the first version kept the sculptures alone */
{
    int i;
    if (n == (int32_t)sizeof flash) return;
    if (n > 0 && n <= OBJ_ROOM) {
        for (i = n - 1; i >= 0; i--) flash.d[0][i] = ((uint8_t *)&flash)[i];
        flash.len[0] = n;
    } else flash.len[0] = 0;
    for (i = 1; i < OBJ_NOBJ; i++) flash.len[i] = 0;
}
EXPORT uint32_t e_saves(void) { return saves; }
EXPORT uint16_t *e_fb(void) { return fb; }
EXPORT int32_t *e_audio(void) { return audio; }
EXPORT void e_boot(void) { app_init(); app_ui_init(); }
EXPORT void e_render(void) { app_render(audio, APP_BLOCK, (master * master) >> 12); }
EXPORT uint32_t e_frame(uint32_t ms, int draw) { now_ms = ms; tiles_bus = 0; if (draw) app_frame(); else app_input_only(); return tiles_bus; }   /* -> tiles sent: the bus's time */
EXPORT void e_btn(int i, int on) { if (on) btns |= 1u << i; else btns &= ~(1u << i); }
EXPORT void e_key(int i, int on) { if (on) keysdn |= 1u << i; else keysdn &= ~(1u << i); }
EXPORT void e_enc(int i, int32_t d) { enc[i] += d; }
EXPORT void e_master(uint32_t v) { master = v > 4096u ? 4096u : v; }
EXPORT void e_midi(uint32_t p) { if (mq_w - mq_r < 64u) midi_q[mq_w++ & 63u] = p; }
EXPORT uint32_t e_led(int i) { return i == 0 ? led_btn : i == 1 ? led_key : led_mid; }
EXPORT int32_t e_page(void) { return ui.page; }
EXPORT int32_t e_val(int p) { return val[p]; }
EXPORT int32_t e_voices(void) { return ic_stat.voices; }
EXPORT int32_t e_cycles(void)                             /* the spec's budget table for what runs now, a sample */
{
    return 40 + 200 * ic_stat.voices + 45 * val[P_SPROUT] + (val[P_DETUNE] ? 150 : 0) + (val[P_DWET] ? 80 : 0) + (val[P_RWET] ? 350 : 0)
           + (val[P_FILTER] < 47 || val[P_FILTER] > 53 ? 70 : 0);
}
