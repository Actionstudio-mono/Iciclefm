/* SPDX-License-Identifier: MPL-2.0 */
/* ICICLE's sound.
 * voices (wavetable + FM -> wavefolder -> ADSR) -> grains -> chorus -> delay -> reverb -> DJ filter -> limiter.
 * Floats only: the FM-1 has a single-precision FPU, and 64-bit integer multiplies are unsafe on it
 * (felucca-bsp docs/CPU.md), so there are none. */
#include "dsp.h"
#include "plat.h"
#include "fastmath.h"

ic_stat_t ic_stat;
#define TMASK (IC_TAB - 1)
#define SHAPES 10
#define INV_SR (1.0f / IC_SR)

static volatile int32_t par[P_N];

/* ------------------------------------------------------------------ helpers --- */
static uint32_t rng = 0x1CE1CE5u;
static float rnd(void)                           /* 0..1 */
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (float)(rng >> 8) * (1.0f / 16777216.0f);
}
static void zero(void *p, uint32_t bytes)
{
    uint32_t *w = (uint32_t *)p, n = bytes / 4u;
    while (n--) *w++ = 0;
}
static inline float softclip(float x)            /* straight at first, rounds off to +-1 */
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - x * x * x * (4.0f / 27.0f);
}
static const float DIV_BEATS[IC_DIVS] = {
    /* 1/32T 1/32 1/16T 1/32. 1/16 1/8T 1/16. 1/8 1/4T 1/8. 1/4 1/4. */
    1.0f / 12, 0.125f, 1.0f / 6, 0.1875f, 0.25f, 1.0f / 3, 0.375f, 0.5f, 2.0f / 3, 0.75f, 1.0f, 1.5f};
float ic_div_beats(int d) { return DIV_BEATS[d < 0 ? 0 : d >= IC_DIVS ? IC_DIVS - 1 : d]; }
float ic_map_time(int32_t v, float lo, float hi) { return lo * fm_powf(hi / lo, (float)v * 0.01f); }

/* -------------------------------------------------------------------- waves --- */
/* Each shape is kept as its harmonics; the cycle knob 1 asks for is a blend of two neighbours, built in the main
 * loop in IC_BANDS copies with fewer and fewer harmonics, so high notes stay clean. */
PLAT_POOL static float spec[SHAPES][2][IC_HARM + 1];
PLAT_POOL static float tab[2][IC_BANDS][IC_TAB + 1];
static float sintab[IC_TAB + 1];
static const uint8_t BAND_H[IC_BANDS] = {160, 80, 40, 20, 10, 5, 2};
static volatile int tab_front;                   /* the table the voices play */
static volatile int tab_want = -1;               /* a new one is ready: the render fades to it */
static int32_t tab_shape = -1;

static float raw_shape(int s, float x)
{
    switch (s) {
    case 0: return x < 0.25f ? 4.0f * x : x < 0.75f ? 2.0f - 4.0f * x : 4.0f * x - 4.0f;
    case 2: return 1.0f - 2.0f * x;
    case 3: return x < 0.5f ? 1.0f : -1.0f;
    case 4: return x < 0.25f ? 1.0f : -1.0f;
    case 5: return x < 0.10f ? 1.0f : -1.0f;
    default: {                                   /* 7, a vowel: ringing that dies away in each cycle */
        float w = (1.0f - x) * (1.0f - x);
        return w * fm_sin_turns(x * 5.0f) + 0.5f * sintab[(int)(x * IC_TAB) & TMASK];
    }
    }
}
static void build_spectra(void)
{
    int s, k, i;
    uint32_t keep = rng;
    for (s = 0; s < SHAPES; s++) {
        float *a = spec[s][0], *b = spec[s][1], e = 0.0f, g;
        for (k = 0; k <= IC_HARM; k++) a[k] = b[k] = 0.0f;
        if (s == 1) {
            b[1] = 1.0f;
        } else if (s == 6) {                     /* organ */
            b[1] = 1.0f; b[2] = 0.7f; b[3] = 0.45f; b[4] = 0.4f; b[6] = 0.3f; b[8] = 0.3f; b[12] = 0.12f;
        } else if (s == 8) {                     /* bell */
            b[1] = 1.0f; a[3] = 0.55f; b[7] = 0.5f; a[11] = 0.3f; b[17] = 0.22f; a[24] = 0.14f; b[31] = 0.08f;
        } else if (s == 9) {                     /* broken ice: harmonics at random */
            rng = 0x2F6E2B1u;
            for (k = 1; k <= 72; k++) {
                float m = (0.25f + rnd()) * fm_rsqrtf((float)k), p = rnd();
                a[k] = m * sintab[(int)(p * IC_TAB) & TMASK];
                b[k] = m * sintab[((int)(p * IC_TAB) + IC_TAB / 4) & TMASK];
            }
        } else {
            for (i = 0; i < IC_TAB; i++) {
                float v = raw_shape(s, (float)i / IC_TAB) * (2.0f / IC_TAB);
                for (k = 1; k <= IC_HARM; k++) {
                    a[k] += v * sintab[(k * i + IC_TAB / 4) & TMASK];
                    b[k] += v * sintab[(k * i) & TMASK];
                }
            }
        }
        for (k = 1; k <= IC_HARM; k++) e += a[k] * a[k] + b[k] * b[k];
        g = 0.60f * fm_rsqrtf(e * 0.5f + 1e-9f);     /* the same loudness for every shape */
        for (k = 1; k <= IC_HARM; k++) { a[k] *= g; b[k] *= g; }
    }
    rng = keep;
}
static void build_table(int t, int32_t shape10)      /* shape10: 0..90, ten steps a shape */
{
    int s = (int)(shape10 / 10), i, k, b;
    float f = (float)(shape10 % 10) * 0.1f;
    float *w = tab[t][IC_BANDS - 1];
    if (s >= SHAPES - 1) { s = SHAPES - 2; f = 1.0f; }
    for (i = 0; i <= IC_TAB; i++) w[i] = 0.0f;
    k = 1;
    for (b = IC_BANDS - 1; b >= 0; b--) {            /* each band: the one above it, and more harmonics */
        w = tab[t][b];
        if (b < IC_BANDS - 1)
            for (i = 0; i < IC_TAB; i++) w[i] = tab[t][b + 1][i];
        for (; k <= BAND_H[b]; k++) {
            float ca = spec[s][0][k] + (spec[s + 1][0][k] - spec[s][0][k]) * f;
            float cb = spec[s][1][k] + (spec[s + 1][1][k] - spec[s][1][k]) * f;
            if (fm_fabsf(ca) + fm_fabsf(cb) < 1e-5f) continue;
            for (i = 0; i < IC_TAB; i++)
                w[i] += ca * sintab[(k * i + IC_TAB / 4) & TMASK] + cb * sintab[(k * i) & TMASK];
        }
        w[IC_TAB] = w[0];
    }
}
void ic_wave_poll(void)
{
    int32_t s = par[P_SHAPE] + (int32_t)(ic_stat.lfo_shape * 45.0f);
    if (s < 0) s = 0;
    if (s > 90) s = 90;
    if (s == tab_shape || tab_want >= 0) return;     /* nothing new, or the last one is still fading in */
    build_table(tab_front ^ 1, s);
    tab_shape = s;
    tab_want = tab_front ^ 1;
}
float ic_fold(float x, float a)                      /* a 0..1: the wave folds back on itself, up to about 5 times */
{
    float y, m;
    if (a <= 0.0f) return x;
    y = x * (1.0f + 5.0f * a) * 0.25f;               /* a sine folder */
    y -= fm_floorf(y);
    y *= IC_TAB;
    { int i = (int)y; float fr = y - (float)i; y = sintab[i & TMASK] + (sintab[(i & TMASK) + 1] - sintab[i & TMASK]) * fr; }
    m = a * 8.0f; if (m > 1.0f) m = 1.0f;
    return x + (y * 0.85f - x) * m;
}
float ic_contour(float ph, float fold)
{
    const float *w = tab[tab_want >= 0 ? tab_want : tab_front][2];
    ph -= fm_floorf(ph);
    return ic_fold(w[(int)(ph * IC_TAB) & TMASK], fold);
}

/* ------------------------------------------------------------------- voices --- */
enum { E_OFF, E_ATT, E_DEC, E_REL, E_STEAL };
typedef struct {
    int32_t note, next;                              /* next: the note waiting for a stolen voice */
    int32_t stage;
    uint32_t age;
    float env, hz, ph, mph, band, idx;
} voice_t;
static voice_t vo[IC_VOICES];
static uint32_t vo_age;
static volatile int vo_max = IC_VOICES;              /* fewer once the FM-1 ran out of time (ic_shed) */
void ic_shed(void) { if (vo_max > 3) vo_max--; }
static struct { float att, dec, sus, rel; } env;

static float note_hz(int32_t n) { return 440.0f * fm_exp2f((float)(n - 69) * (1.0f / 12.0f)); }
static void v_start(voice_t *v, int32_t note)
{
    v->note = note; v->next = -1; v->age = ++vo_age;
    v->hz = note_hz(note);
    if (v->stage == E_OFF) { v->ph = 0.0f; v->mph = 0.0f; v->env = 0.0f; }
    v->stage = E_ATT;
    v->band = -1.0f;
}
static void v_on(int32_t note)
{
    int i, best = 0;
    uint32_t bs = 0xFFFFFFFFu;
    if (note < 0 || note > 127) return;
    ic_stat.notes++;
    for (i = 0; i < IC_VOICES; i++)
        if (vo[i].stage != E_OFF && vo[i].stage != E_STEAL && vo[i].note == note) { v_start(&vo[i], note); return; }
    for (i = 0; i < vo_max; i++)
        if (vo[i].stage == E_OFF) { v_start(&vo[i], note); return; }
    for (i = 0; i < vo_max; i++) {                   /* the oldest released one, else the oldest */
        uint32_t s = vo[i].age | (vo[i].stage == E_REL ? 0u : 0x80000000u);
        if (vo[i].stage == E_STEAL) s = 0xFFFFFFFEu;
        if (s < bs) { bs = s; best = i; }
    }
    vo[best].stage = E_STEAL;
    vo[best].next = note;
}
static void v_off(int32_t note)
{
    int i;
    for (i = 0; i < IC_VOICES; i++) {
        if (vo[i].stage == E_STEAL && vo[i].next == note) vo[i].next = -1;
        else if (vo[i].note == note && (vo[i].stage == E_ATT || vo[i].stage == E_DEC)) vo[i].stage = E_REL;
    }
}

/* smoothed controls */
static struct {
    float fm, fold, sprout, det, crate, cwid, cmix, rwet, rdiff, dfb, dfilt, dwet, dj, gain;
} sm;
static float RATIO[5] = {0.5f, 1.0f, 2.0f, 3.5f, 7.0f};
static float xfade;                                  /* 0..1 to tab_want */

static float lfo_mul = 1.0f;                         /* the LFO on the pitch */
static void voice_run(voice_t *v, float *out, uint32_t n)
{
    const uint32_t have2 = tab_want >= 0;
    const float *t0, *t1, *u0, *u1;
    float inc, minc, idx, x, bf, e = v->env, ph = v->ph, mph = v->mph, ratio = RATIO[par[P_RATIO]];
    float want, didx, fold = sm.fold, lim, xf = xfade, dxf = 0.0f;
    float hz;
    uint32_t i;
    int b;
    hz = v->hz * lfo_mul;
    inc = hz * INV_SR;
    minc = inc * ratio;
    /* FM: louder means icier, so a note's shine dies away with it; held below what the sample rate can carry */
    idx = 8.0f * sm.fm * sm.fm * (0.4f + 0.6f * e);
    lim = (18000.0f / hz - 1.0f) / ratio - 1.0f;
    idx = fm_clampf(idx, 0.0f, lim > 0.0f ? lim : 0.0f);
    lim = 2500.0f / hz;                           /* the folder has no oversampling: gentler up high */
    if (fold > lim) fold = lim;
    want = 16000.0f / (hz * (1.0f + 0.7f * ratio * idx) * (1.0f + 2.0f * fold));
    x = fm_clampf(fm_log2f((float)IC_HARM / want) + 0.6f, 0.0f, (float)(IC_BANDS - 1) - 0.001f);
    if (v->band < 0.0f) { v->band = x; v->idx = idx; }
    else v->band += fm_clampf(x - v->band, -0.1f, 0.1f);
    b = (int)v->band;
    bf = v->band - (float)b;
   
    didx = (idx - v->idx) / (float)n * (1.0f / FM_TWO_PI);
    idx = v->idx * (1.0f / FM_TWO_PI);
    v->idx = idx * FM_TWO_PI + didx * (float)n * FM_TWO_PI;
    t0 = tab[tab_front][b]; t1 = tab[tab_front][b + 1];
    u0 = tab[tab_front ^ 1][b]; u1 = tab[tab_front ^ 1][b + 1];
    if (have2) dxf = 1.0f / 512.0f;
    for (i = 0; i < n; i++) {
        float p, s, fr, m;
        int k;
        switch (v->stage) {
        case E_ATT: e += env.att; if (e >= 1.0f) { e = 1.0f; v->stage = E_DEC; } break;
        case E_DEC: e += (env.sus - e) * env.dec; break;
        case E_REL: e -= e * env.rel; if (e < 0.0004f) { e = 0.0f; v->stage = E_OFF; } break;
        case E_STEAL:
            e -= 1.0f / 160.0f;
            if (e <= 0.0f) {
                int32_t nx = v->next;
                v->stage = E_OFF; e = 0.0f;
                v->env = 0.0f;
                if (nx >= 0) { v_start(v, nx); hz = v->hz * lfo_mul; inc = hz * INV_SR; minc = inc * ratio; ph = mph = 0.0f; }
            }
            break;
        default: break;
        }
        if (v->stage == E_OFF) break;
        p = mph * IC_TAB; k = (int)p; fr = p - (float)k;
        m = sintab[k] + (sintab[k + 1] - sintab[k]) * fr;
        p = ph + m * idx + 4.0f;                     /* the modulator pushes the phase */
        p -= (float)(int)p;
        p *= IC_TAB; k = (int)p; fr = p - (float)k; k &= TMASK;
        {
            float a = t0[k] + (t0[k + 1] - t0[k]) * fr, c = t1[k] + (t1[k + 1] - t1[k]) * fr;
            s = a + (c - a) * bf;
            if (have2) {
                a = u0[k] + (u0[k + 1] - u0[k]) * fr; c = u1[k] + (u1[k + 1] - u1[k]) * fr;
                s += (a + (c - a) * bf - s) * xf;
                xf += dxf; if (xf > 1.0f) xf = 1.0f;
            }
        }
        if (fold > 0.0005f) s = ic_fold(s, fold);
        out[i] += s * e;
        idx += didx;
        ph += inc; if (ph >= 1.0f) ph -= 1.0f;
        mph += minc; if (mph >= 1.0f) mph -= (float)(int)mph;
    }
    v->env = e; v->ph = ph; v->mph = mph;
}

/* ------------------------------------------------------ keys, arpeggiator --- */
#define HELD_MAX 16
static int32_t held[HELD_MAX];                       /* in the order they were pressed */
static int held_n;
static struct { float ph; int32_t note; int idx, on; float gate; } arp;
static struct { volatile int32_t q[64]; volatile uint32_t w, r; } evq;

static void arp_stop(void)
{
    if (arp.note >= 0) v_off(arp.note);
    arp.note = -1; ic_stat.arp_note = -1;
}
static void key_down(int32_t note, int loop)             /* loop: from the looper, on its own grid */
{
    int i;
    for (i = 0; i < held_n; i++) if (held[i] == note) { if (!par[P_ARP]) v_on(note); return; }
    if (held_n < HELD_MAX) held[held_n++] = note;
    if (par[P_ARP]) {
        if (held_n == 1) { arp.idx = 0; if (loop || (!par[P_METRO] && !ic_stat.q_play)) arp.ph = 1.0f; }   /* the first key plays at once */
    } else v_on(note);
}
static void key_up(int32_t note)
{
    int i, j;
    for (i = j = 0; i < held_n; i++) if (held[i] != note) held[j++] = held[i];
    held_n = j;
    if (!par[P_ARP]) v_off(note);
    else if (!held_n) arp_stop();
}
static float beat_ph;
#define GLIDE(x, target) ((x) += ((target) - (x)) * 0.06f)   /* ~12 ms */
#define PC(p) ((float)par[p] * 0.01f)
#include "seq.c"
void ic_note_isr(int32_t note, int on)
{
    if (note < 0 || note > 127) return;
    user[note] = (uint8_t)(on != 0);
    if (on) key_down(note, 0);
    else if (!seq_has(note)) key_up(note);
    seq_rec_note(note, on);
}
static void push(int32_t e)
{
    uint32_t w = evq.w;
    if (w - evq.r >= 64u) return;
    evq.q[w & 63u] = e;
    evq.w = w + 1u;
}
void ic_note(int32_t note, int on) { push((note & 0x7F) | (on ? 0x100 : 0)); }
void ic_seq(int c, int v) { push(0x10000 | c << 8 | (v & 0xFF)); }
void ic_rec_knob(int p, int32_t v) { push(0x20000 | p << 8 | (v & 0xFF)); }
static int32_t arp_pick(void)
{
    int32_t s[HELD_MAX], t;
    int i, j, len, k, n = held_n, oct = (int)par[P_AOCT], mode = (int)par[P_AMODE];
    if (!n) return -1;
    for (i = 0; i < n; i++) s[i] = held[i];
    if (mode != 4)
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && s[j - 1] > s[j]; j--) { t = s[j]; s[j] = s[j - 1]; s[j - 1] = t; }
    len = n * oct;
    k = arp.idx++;
    if (mode == 1) k = len - 1 - k % len;
    else if (mode == 2) { int c = len > 1 ? 2 * len - 2 : 1; k %= c; if (k >= len) k = c - k; }
    else if (mode == 3) k = (int)(rnd() * (float)len) % len;
    else k %= len;
    t = s[k % n] + 12 * (k / n);
    while (t > 120) t -= 12;
    return t;
}

/* -------------------------------------------------------------- the effects --- */
PLAT_POOL static int16_t gbuf[IC_GRAIN_BUF];
PLAT_POOL static float cbuf[IC_CHORUS_BUF];
PLAT_POOL static int16_t dbuf[IC_DELAY_MAX];
PLAT_POOL static float rbuf[4][IC_REV_LINE];
PLAT_POOL static float abuf[4][IC_REV_AP];
static uint32_t gw, cw, dw, rw;
static struct { float pos, rate, ph, dph, pl, pr; } gr[IC_GRAINS];
static const float SPROUT_RATE[4] = {2.0f, 1.498307f, 0.5f, 2.996614f};      /* octave, fifth, octave down, twelfth */
static const float SPROUT_POS[4] = {0.10f, 0.30f, 0.55f, 0.80f};             /* lower on the icicle: further back */
static struct { float ph; } cho;
static struct { float cur, old, fade, hp, lp, ph; uint32_t age; int on; } dly;
static struct { float lp[4], lfo, fade; int type, on; float g[4], damp; } rev;
static const uint16_t REV_LEN[3][4] = {{887, 1021, 1153, 1301}, {1877, 2203, 2477, 2801}, {2539, 3001, 3467, 3989}};
static const uint16_t AP_LEN[4] = {113, 199, 317, 467};
static struct { float ic1[2], ic2[2], g, k, wet; int side; } dj;
static struct { float x1, y1; } dc;
static float clk_env, clk_ph, clk_inc;

static void grain_new(int i)
{
    float size = (float)par[P_GSIZE] * 0.001f, sc = (float)par[P_SCATTER] * 0.01f, r = SPROUT_RATE[i & 3], pan, room, lag;
    const float len = (float)IC_GRAIN_BUF * INV_SR - 0.012f;
    size *= 1.0f + (rnd() - 0.5f) * 0.8f * sc;
    r *= fm_exp2f((rnd() - 0.5f) * sc * (1.0f / 12.0f));                 /* up to half a semitone either way */
    if (sc > 0.55f && rnd() < (sc - 0.55f)) r *= rnd() < 0.5f ? 2.0f : 0.5f;   /* a wild one now and then */
    room = r > 1.0f ? (r - 1.0f) * size : (1.0f - r) * size;             /* never past the write point, never lapped */
    if (room > len * 0.9f) { size *= len * 0.9f / room; room = len * 0.9f; }
    lag = 0.004f + (r > 1.0f ? room : 0.0f) + (len - room) * SPROUT_POS[i & 3] * (0.25f + 0.75f * sc * rnd() + 0.1f);
    if (lag > len - (r < 1.0f ? room : 0.0f)) lag = len - (r < 1.0f ? room : 0.0f);
    gr[i].pos = (float)gw - lag * IC_SR;
    if (gr[i].pos < 0.0f) gr[i].pos += IC_GRAIN_BUF;
    gr[i].rate = r;
    gr[i].dph = INV_SR / size;
    pan = ((i & 1) ? 0.5f : -0.5f) * (0.5f + 0.5f * sc) + (rnd() - 0.5f) * sc * 0.5f;
    gr[i].pl = 0.5f - pan * 0.9f; gr[i].pr = 0.5f + pan * 0.9f;
}

int ic_dj_side(float v, float *hz, float *q)
{
    float t;
    if (v < 47.0f) {
        t = v * (1.0f / 47.0f);
        *hz = 120.0f * fm_exp2f(t * 7.2288f);                             /* 120 Hz .. 18 kHz */
        *q = 0.7f + 1.3f * (1.0f - t) * (1.0f - t);
        return -1;
    }
    if (v > 53.0f) {
        t = (v - 53.0f) * (1.0f / 47.0f);
        *hz = 20.0f * fm_exp2f(t * 8.2288f);                              /* 20 Hz .. 6 kHz */
        *q = 0.7f + 1.3f * t * t;
        return 1;
    }
    return 0;
}

void ic_set(int p, int32_t v) { if (p >= 0 && p < P_N) par[p] = v; }

void ic_silence(void)
{
    int i;
    held_n = 0; evq.r = evq.w; arp.note = -1; ic_stat.arp_note = -1;
    for (i = 0; i < SEQ_NOTES; i++) sn[i].note = -1;
    for (i = 0; i < 128; i++) user[i] = 0;
    seq_stop(); ic_stat.q_play = ic_stat.q_rec = 0;
    for (i = 0; i < IC_VOICES; i++) { vo[i].stage = E_OFF; vo[i].env = 0.0f; vo[i].note = vo[i].next = -1; }
    zero(gbuf, sizeof gbuf); zero(cbuf, sizeof cbuf); zero(dbuf, sizeof dbuf);
    zero(rbuf, sizeof rbuf); zero(abuf, sizeof abuf);
    clk_env = 0.0f;
}
void ic_all_off(void)
{
    int i;
    held_n = 0; arp_stop();
    for (i = 0; i < SEQ_NOTES; i++) sn[i].note = -1;
    for (i = 0; i < 128; i++) user[i] = 0;
    for (i = 0; i < IC_VOICES; i++) if (vo[i].stage != E_OFF) { vo[i].stage = E_REL; vo[i].next = -1; }
}
void ic_init(void)
{
    int i;
    for (i = 0; i < IC_TAB; i++) sintab[i] = fm_sinf((float)i * (FM_TWO_PI / IC_TAB));
    sintab[IC_TAB] = sintab[0];
    build_spectra();
    ic_silence();
    tab_front = 0; tab_want = -1; tab_shape = par[P_SHAPE];
    build_table(0, tab_shape);
    sm.dj = (float)par[P_FILTER];
    dly.cur = dly.old = 8000.0f; dly.fade = 1.0f;
    rev.type = -1;
}

/* once every IC_CHUNK samples */
static void control(uint32_t n)
{
    static int32_t last[4] = {-1, -1, -1, -1};
    int i, ticked = 0;
    float bpm = (float)par[P_BPM], beats = bpm * (1.0f / 60.0f) * INV_SR * (float)n, t, want;
    lfo_run(n);
    GLIDE(sm.fm, fm_clampf(PC(P_FM) + lf.fm * 0.5f, 0.0f, 1.0f)); GLIDE(sm.fold, PC(P_FOLD)); if (sm.fold < 0.0004f) sm.fold = 0.0f;
    GLIDE(sm.sprout, (float)par[P_SPROUT]);
    GLIDE(sm.det, (float)par[P_DETUNE]);
    GLIDE(sm.cwid, PC(P_CWIDTH)); GLIDE(sm.cmix, PC(P_CMIX));
    GLIDE(sm.rwet, PC(P_RWET)); GLIDE(sm.rdiff, PC(P_RDIFF));
    GLIDE(sm.dfb, PC(P_DFB)); GLIDE(sm.dfilt, PC(P_DFILT)); GLIDE(sm.dwet, PC(P_DWET));
    GLIDE(sm.dj, fm_clampf((float)par[P_FILTER] + lf.dj * 47.0f, 0.0f, 100.0f));
    if (par[P_ATT] != last[0]) { last[0] = par[P_ATT]; env.att = INV_SR / ic_map_time(last[0], 0.001f, 5.0f); }
    if (par[P_DEC] != last[1]) { last[1] = par[P_DEC]; env.dec = 4.6f * INV_SR / ic_map_time(last[1], 0.001f, 5.0f); }
    if (par[P_REL] != last[2]) { last[2] = par[P_REL]; env.rel = 4.6f * INV_SR / ic_map_time(last[2], 0.005f, 8.0f); }
    if (par[P_CRATE] != last[3]) { last[3] = par[P_CRATE]; sm.crate = ic_map_time(last[3], 0.1f, 5.0f); }
    if (env.dec > 0.5f) env.dec = 0.5f;
    env.sus = PC(P_SUS);
    /* the beat and the metronome's click */
    beat_ph += beats;
    if (beat_ph >= 1.0f) {
        beat_ph -= 1.0f;
        ic_stat.beat++; ticked = 1;
        if (par[P_METRO] || (sq.play && sq.rec)) {      /* recording: the click helps, metronome or not */
            clk_env = 1.0f; clk_ph = 0.0f;
            clk_inc = ((ic_stat.beat & 3u) == 0u ? 1760.0f : 1174.7f) * INV_SR;
        }
    }
    seq_run(ticked);
    /* the arpeggiator */
    if (par[P_ARP] != arp.on) {                      /* switched while keys are down: they change hands */
        arp.on = (int)par[P_ARP];
        arp_stop();
        if (arp.on) { for (i = 0; i < held_n; i++) v_off(held[i]); arp.idx = 0; arp.ph = 1.0f; }
        else for (i = 0; i < held_n; i++) v_on(held[i]);
    }
    if (arp.on) {
        float step = DIV_BEATS[par[P_ARATE]];
        arp.ph += beats / step;
        if (arp.note >= 0 && arp.ph >= 0.6f && arp.ph < 1.0f) { v_off(arp.note); arp.note = -1; }
        if (arp.ph >= 1.0f) {
            arp.ph -= (float)(int)arp.ph;
            if (held_n) {
                if (arp.note >= 0) v_off(arp.note);
                arp.note = arp_pick();
                v_on(arp.note);
                ic_stat.arp_note = arp.note;
                ic_stat.arp_steps++;
            }
        }
    }
    /* the delay's length: a shorter note when the one asked for doesn't fit */
    i = (int)par[P_DTIME];
    while (i > 0 && DIV_BEATS[i] * 60.0f / bpm * IC_SR > (float)(IC_DELAY_MAX - 4)) i--;
    ic_stat.dly_div = i;
    want = DIV_BEATS[i] * 60.0f / bpm * IC_SR;
    if (dly.fade >= 1.0f && fm_fabsf(want - dly.cur) > 0.5f) { dly.old = dly.cur; dly.cur = want; dly.fade = 0.0f; }
    dly.ph += beats / DIV_BEATS[i];
    if (dly.ph >= 1.0f) { dly.ph -= (float)(int)dly.ph; ic_stat.dly_ticks++; }
    /* reverb: a change of place fades out, clears, fades in */
    t = (float)n * INV_SR * 25.0f;
    if (rev.type != par[P_RTYPE]) {
        rev.fade -= t;
        if (rev.fade <= 0.0f || !rev.on) { rev.type = (int)par[P_RTYPE]; rev.fade = 0.0f; zero(rbuf, sizeof rbuf); zero(abuf, sizeof abuf); }
    } else if (rev.fade < 1.0f) { rev.fade += t; if (rev.fade > 1.0f) rev.fade = 1.0f; }
    {
        static int32_t d0 = -1; static int t0 = -1;
        if (d0 != par[P_RDECAY] || t0 != rev.type) {
            float rt;
            d0 = par[P_RDECAY]; t0 = rev.type;
            rt = ic_map_time(d0, 0.2f, 8.0f);
            for (i = 0; i < 4; i++) rev.g[i] = fm_exp2f(-9.9658f * (float)REV_LEN[rev.type][i] * INV_SR / rt);
            rev.damp = rev.type == 0 ? 0.62f : rev.type == 1 ? 0.52f : 0.34f;      /* the cave is the darkest */
        }
    }
    /* the DJ filter: clean in the middle, blended in over the first steps either way */
    {
        float hz = 1000.0f, q = 0.7f, w;
        int side = ic_dj_side(sm.dj, &hz, &q);
        if (side) {
            if (hz > 19000.0f) hz = 19000.0f;
            dj.g = fm_tanf(FM_PI * hz * INV_SR);
            dj.k = 1.0f / q;
            dj.side = side;
        }
        w = side < 0 ? (47.0f - sm.dj) * 0.4f : side > 0 ? (sm.dj - 53.0f) * 0.4f : 0.0f;
        dj.wet = w > 1.0f ? 1.0f : w;
    }
}

static void chunk(int32_t *lr, uint32_t n, float gain)
{
    static float mono[IC_CHUNK], L[IC_CHUNK], R[IC_CHUNK];
    uint32_t i;
    int k, nv = 0;
    float g0 = sm.gain, dg = (gain - g0) / (float)n * 0.2f;
    control(n);
    for (i = 0; i < n; i++) mono[i] = 0.0f;
    for (k = 0; k < IC_VOICES; k++) if (vo[k].stage != E_OFF) { voice_run(&vo[k], mono, n); nv++; }
    ic_stat.voices = nv;
    if (tab_want >= 0) {
        xfade += (float)n / 512.0f;
        if (xfade >= 1.0f) { tab_front = tab_want; tab_want = -1; xfade = 0.0f; }
    }
    /* the folded and pulse waves lean to one side: centre them, and set the level */
    for (i = 0; i < n; i++) {
        float x = mono[i] * 0.30f, y = x - dc.x1 + 0.9985f * dc.y1;
        dc.x1 = x; dc.y1 = fm_flush(y);
        mono[i] = L[i] = R[i] = y;
    }
    /* sprouts: grains cut from the last third of a second of the sum */
    for (i = 0; i < n; i++) {
        float x = fm_clampf(mono[i], -1.0f, 1.0f);
        gbuf[(gw + i) & (IC_GRAIN_BUF - 1)] = (int16_t)(x * 32000.0f);
    }
    for (k = 0; k < IC_GRAINS; k++) {
        float a = fm_clampf(sm.sprout - (float)k, 0.0f, 1.0f) * (0.80f / 32000.0f) / (0.75f + 0.25f * fm_maxf(sm.sprout, 1.0f));
        if (sm.sprout < (float)k + 0.02f) { gr[k].dph = 0.0f; continue; }
        if (gr[k].dph <= 0.0f) { grain_new(k); gr[k].ph = 0.25f * (float)k; }
        for (i = 0; i < n; i++) {
            int p = (int)gr[k].pos;
            float fr = gr[k].pos - (float)p, w = gr[k].ph < 0.5f ? gr[k].ph * 2.0f : 2.0f - 2.0f * gr[k].ph, s;
            float s0 = (float)gbuf[p & (IC_GRAIN_BUF - 1)], s1 = (float)gbuf[(p + 1) & (IC_GRAIN_BUF - 1)];
            w = w * w * (3.0f - 2.0f * w);                              /* fades in and out: no clicks */
            s = (s0 + (s1 - s0) * fr) * w * a;
            L[i] += s * gr[k].pl; R[i] += s * gr[k].pr;
            gr[k].pos += gr[k].rate; if (gr[k].pos >= (float)IC_GRAIN_BUF) gr[k].pos -= (float)IC_GRAIN_BUF;
            gr[k].ph += gr[k].dph;
            if (gr[k].ph >= 1.0f) { gw += i; grain_new(k); gw -= i; gr[k].ph = 0.0f; }
        }
    }
    gw = (gw + n) & (IC_GRAIN_BUF - 1);
    /* chorus: two copies whose delay swings, one sharp while the other is flat */
    if (sm.det > 0.05f || par[P_DETUNE]) {
        float slope = sm.det * 0.00057779f, depth = slope / (FM_TWO_PI * sm.crate) * IC_SR, m = sm.cmix;
        float onoff = fm_minf(1.0f, sm.det * 0.5f), s0, s1, d;
        if (depth > 860.0f) depth = 860.0f;
        m *= onoff * 1.2f;
        s0 = fm_sin_turns(cho.ph - 0.5f);
        cho.ph += sm.crate * INV_SR * (float)n; if (cho.ph >= 1.0f) cho.ph -= 1.0f;
        s1 = fm_sin_turns(cho.ph - 0.5f);
        d = (s1 - s0) / (float)n;
        for (i = 0; i < n; i++) {
            float in = 0.5f * (L[i] + R[i]), dl = 420.0f + depth * (1.0f + s0), dr = 530.0f + depth * (1.0f - s0), a, b, f;
            int q;
            cbuf[cw & (IC_CHORUS_BUF - 1)] = in;
            q = (int)dl; f = dl - (float)q;
            a = cbuf[(cw - (uint32_t)q) & (IC_CHORUS_BUF - 1)]; a += (cbuf[(cw - (uint32_t)q - 1u) & (IC_CHORUS_BUF - 1)] - a) * f;
            q = (int)dr; f = dr - (float)q;
            b = cbuf[(cw - (uint32_t)q) & (IC_CHORUS_BUF - 1)]; b += (cbuf[(cw - (uint32_t)q - 1u) & (IC_CHORUS_BUF - 1)] - b) * f;
            L[i] += m * (a * (0.5f + 0.5f * sm.cwid) + b * (0.5f - 0.5f * sm.cwid));
            R[i] += m * (b * (0.5f + 0.5f * sm.cwid) + a * (0.5f - 0.5f * sm.cwid));
            s0 += d; cw++;
        }
    }
    /* delay */
    if (sm.dwet > 0.001f || par[P_DWET]) {
        float dry = fm_minf(1.0f, 2.0f - 2.0f * sm.dwet), wet = fm_minf(1.0f, 2.0f * sm.dwet);
        float hz = 20.0f * fm_exp2f(sm.dfilt * 5.3219f), ch = 1.0f - fm_expf(-FM_TWO_PI * hz * INV_SR), cl;
        hz = 20000.0f * fm_exp2f(-sm.dfilt * 3.3219f); cl = 1.0f - fm_expf(-FM_TWO_PI * hz * INV_SR);
        if (!dly.on) { dly.on = 1; dly.age = 0; dly.hp = dly.lp = 0.0f; }
        for (i = 0; i < n; i++) {
            float s = 0.0f, o, t = dly.cur;
            int p, z;
            for (z = 0; z < 2; z++) {
                float g = z ? 1.0f - dly.fade : dly.fade, f, a, b;
                if (z) { if (dly.fade >= 1.0f) break; t = dly.old; }
                if ((float)dly.age <= t + 1.0f) continue;               /* nothing that old was heard yet */
                p = (int)t; f = t - (float)p;
                p = (int)dw - p; if (p < 0) p += IC_DELAY_MAX;
                a = (float)dbuf[p]; p = p ? p - 1 : IC_DELAY_MAX - 1; b = (float)dbuf[p];
                s += (a + (b - a) * f) * g * (1.0f / 24000.0f);
            }
            if (dly.fade < 1.0f) { dly.fade += 1.0f / 1024.0f; if (dly.fade > 1.0f) dly.fade = 1.0f; }
            dly.lp += (s - dly.lp) * cl; dly.hp += (dly.lp - dly.hp) * ch;
            dly.lp = fm_flush(dly.lp); dly.hp = fm_flush(dly.hp);
            s = dly.lp - dly.hp;
            o = softclip(0.5f * (L[i] + R[i]) + s * sm.dfb);
            dbuf[dw] = (int16_t)(o * 24000.0f);
            if (++dw >= IC_DELAY_MAX) dw = 0;
            if (dly.age < 0x7FFFFFFFu) dly.age++;
            L[i] = L[i] * dry + s * wet; R[i] = R[i] * dry + s * wet;
        }
    } else dly.on = 0;
    /* reverb: four diffusers into four crossed delay lines */
    if (sm.rwet > 0.001f || par[P_RWET]) {
        float dry = fm_minf(1.0f, 2.0f - 2.0f * sm.rwet), wet = fm_minf(1.0f, 2.0f * sm.rwet) * rev.fade * 0.75f;
        float ag = 0.72f * sm.rdiff, mod;
        const uint16_t *len = REV_LEN[rev.type];
        if (!rev.on) { rev.on = 1; zero(rbuf, sizeof rbuf); zero(abuf, sizeof abuf); for (k = 0; k < 4; k++) rev.lp[k] = 0.0f; }
        rev.lfo += 0.6f * INV_SR * (float)n; if (rev.lfo >= 1.0f) rev.lfo -= 1.0f;
        mod = 6.0f + 5.0f * fm_sin_turns(rev.lfo - 0.5f);
        for (i = 0; i < n; i++) {
            float x = 0.5f * (L[i] + R[i]), y[4], sum;
            static float mods; int q; float f;
            mods += (mod - mods) * 0.01f;
            for (k = 0; k < 4; k++) {
                float d = abuf[k][(rw - AP_LEN[k]) & (IC_REV_AP - 1)], v = x - ag * d;
                abuf[k][rw & (IC_REV_AP - 1)] = v;
                x = d + ag * v;
            }
            q = (int)mods; f = mods - (float)q;
            for (k = 0; k < 4; k++) {
                float a;
                if (k & 1) {                                             /* two lines drift a little: no metal */
                    float b = rbuf[k][(rw - len[k] + (uint32_t)q + 1u) & (IC_REV_LINE - 1)];
                    a = rbuf[k][(rw - len[k] + (uint32_t)q) & (IC_REV_LINE - 1)]; a += (b - a) * f;
                } else a = rbuf[k][(rw - len[k]) & (IC_REV_LINE - 1)];
                rev.lp[k] += (a - rev.lp[k]) * rev.damp;
                rev.lp[k] = fm_flush(rev.lp[k]);
                y[k] = rev.lp[k] * rev.g[k];
            }
            sum = 0.5f * (y[0] + y[1] + y[2] + y[3]);
            for (k = 0; k < 4; k++) rbuf[k][rw & (IC_REV_LINE - 1)] = y[k] - sum + ((k & 1) ? -x : x) * 0.5f;
            rw++;
            L[i] = L[i] * dry + (y[0] + y[1] - 0.4f * y[3]) * wet;
            R[i] = R[i] * dry + (y[2] - y[3] + 0.4f * y[0]) * wet;
        }
    } else rev.on = 0;
    /* the DJ filter (state variable, trapezoidal), both sides */
    if (dj.wet > 0.0f) {
        float a1 = 1.0f / (1.0f + dj.g * (dj.g + dj.k)), a2 = dj.g * a1, a3 = dj.g * a2;
        for (k = 0; k < 2; k++) {
            float *b = k ? R : L, z1 = dj.ic1[k], z2 = dj.ic2[k];
            for (i = 0; i < n; i++) {
                float v0 = b[i], v3 = v0 - z2, v1 = a1 * z1 + a2 * v3, v2 = z2 + a2 * z1 + a3 * v3, y;
                z1 = 2.0f * v1 - z1; z2 = 2.0f * v2 - z2;
                y = dj.side < 0 ? v2 : v0 - dj.k * v1 - v2;
                b[i] = v0 + (y - v0) * dj.wet;
            }
            dj.ic1[k] = fm_flush(z1); dj.ic2[k] = fm_flush(z2);
        }
    } else { dj.ic1[0] = dj.ic1[1] = dj.ic2[0] = dj.ic2[1] = 0.0f; }
    /* the limiter, the click past everything, MASTER */
    {
        float pk = 0.0f, cv = PC(P_MVOL) * 0.5f;
        for (i = 0; i < n; i++) {
            float l = softclip(L[i] * 1.15f), r = softclip(R[i] * 1.15f), a = fm_fabsf(l);
            if (a > pk) pk = a;
            if (clk_env > 0.001f) {
                float c = (clk_ph < 0.5f ? 4.0f * clk_ph - 1.0f : 3.0f - 4.0f * clk_ph) * clk_env * cv;
                clk_ph += clk_inc; if (clk_ph >= 1.0f) clk_ph -= 1.0f;
                clk_env *= 0.9975f;
                l = fm_clampf(l + c, -1.0f, 1.0f); r = fm_clampf(r + c, -1.0f, 1.0f);
            }
            lr[2 * i] = (int32_t)(l * g0 * 8200000.0f);
            lr[2 * i + 1] = (int32_t)(r * g0 * 8200000.0f);
            g0 += dg;
        }
        sm.gain = g0;
        ic_stat.level = pk > ic_stat.level ? pk : ic_stat.level * 0.995f;
    }
}

void ic_render(int32_t *lr, uint32_t n, float gain)
{
    while (evq.r != evq.w) {
        int32_t e = evq.q[evq.r & 63u];
        evq.r++;
        if (e >> 16 == 0) ic_note_isr(e & 0xFF, e >> 8);
        else if (e >> 16 == 1) seq_cmd(e >> 8 & 0xFF, (int8_t)(e & 0xFF));
        else seq_rec_knob(e >> 8 & 0xFF, e & 0xFF);
    }
    while (n) {
        uint32_t c = n < IC_CHUNK ? n : IC_CHUNK;
        chunk(lr, c, gain);
        lr += 2 * c; n -= c;
    }
}
