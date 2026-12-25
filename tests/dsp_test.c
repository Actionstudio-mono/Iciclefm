/* SPDX-License-Identifier: MPL-2.0 */
/* ICICLE's sound on the computer: measured against the spec, then shaken with random knobs.
 * cc -O1 -g -fsanitize=address,undefined -DPLAT_HOST -I../app -I$FM1BASE/include dsp_test.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "../app/dsp.c"
static int fails;
#define CHECK(c, ...) do { int ok_ = (c); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); puts(""); fails += !ok_; } while (0)
static const int DEF[P_N] = {0,50,0,0, 0,53,70,50, 0,55,50,0, 7,30,0,0, 0,0,0,0, 19,67,80,56, 0,2,60,20, 80,120,0,60, 0,7,1,0, 48,0,0,0, 1,50,100,0};
static const int LO[P_N] = {[P_GSIZE]=10,[P_BRIGHT]=10,[P_BPM]=60,[P_AOCT]=1,[P_QSWING]=50,[P_QGATE]=10};
static const int HI[P_N] = {90,100,100,4, 30,100,100,100, 2,100,100,100, 11,95,100,100, 9,1,11,1, 100,100,100,100, 100,4,200,100, 100,200,1,100, 1,11,4,4, 85,100,3,3, 3,75,200,100};
static int32_t blk[512];
static float *buf; static int bn;
static void defs(void) { int p; for (p = 0; p < P_N; p++) ic_set(p, DEF[p]); }
static void run(float sec) { int i, n = (int)(sec * IC_SR / 256); while (n--) { ic_wave_poll(); ic_render(blk, 256, 1.0f); for (i = 0; i < 256; i++) buf[bn++] = (blk[2*i] + blk[2*i+1]) / 2.0f / 8200000.0f; } }
static float rms(float a, float b) { double s = 0; int i, i0 = (int)(a * IC_SR), i1 = (int)(b * IC_SR); for (i = i0; i < i1 && i < bn; i++) s += buf[i] * buf[i]; return (float)sqrt(s / (i1 - i0)); }
static float tone(float f, float a, float b) { double c = 0, s = 0; int i, i0 = (int)(a * IC_SR), i1 = (int)(b * IC_SR); for (i = i0; i < i1; i++) { double w = 6.283185307 * f * i / IC_SR; c += buf[i] * cos(w); s += buf[i] * sin(w); } return (float)(2 * sqrt(c * c + s * s) / (i1 - i0)); }
static void fresh(void) { defs(); ic_silence(); bn = 0; run(0.6f); bn = 0; }
int main(void)
{
    int i, k; float ref, a, b;
    buf = malloc(sizeof(float) * 44118 * 700);
    defs(); ic_init();
    /* the DJ filter: a sine as the probe */
    for (k = 0; k < 7; k++) {
        static const int V[7] = {50, 47, 0, 24, 100, 76, 53}; float hz = 0, q = 0, f; int side = ic_dj_side((float)V[k], &hz, &q), oct;
        for (oct = -1; oct <= 1; oct++) {
            float want, w; int note;
            if (!side) { hz = 440; q = .7f; }
            note = (int)lroundf(69 + 12 * log2f(hz / 440)) + oct * 12;
            if (note < 24 || note > 118) continue;
            fresh(); ic_set(P_SHAPE, 10); ic_set(P_SUS, 100); run(0.5f); bn = 0; ic_note(note, 1); run(1.0f); f = note_hz(note); ref = tone(f, .5f, .9f);
            ic_set(P_FILTER, V[k]); run(0.8f); a = tone(f, 1.4f, 1.8f); ic_note(note, 0);
            w = tanf(3.14159265f * f / IC_SR) / tanf(3.14159265f * fminf(hz, 19000) / IC_SR);
            want = side ? (side < 0 ? 1 : w * w) / sqrtf((1 - w * w) * (1 - w * w) + w * w / q / q) : 1;
            b = 20 * log10f(a / ref) - 20 * log10f(want);
            CHECK(fabsf(b) < 1.3f, "filter %3d at %6.0f Hz: %6.1f dB, the formula says %6.1f", V[k], f, 20 * log10f(a / ref), 20 * log10f(want));
        }
    }
    /* delay: 1/8 at 120 = 250 ms; a tempo it doesn't fit takes a shorter note */
    fresh(); ic_set(P_DWET, 50); ic_set(P_SUS, 0); ic_set(P_DEC, 40); ic_set(P_DFB, 50); run(0.3f); bn = 0; ic_note(69, 1); run(1.2f); ic_note(69, 0);
    a = rms(.0f, .03f); b = rms(.25f, .28f); CHECK(b > .3f * a && rms(.18f, .24f) < .1f * a, "delay: echo at 250 ms, %.2f of the note", b / a);
    a = rms(.5f, .53f) / b; CHECK(a > .35f && a < .6f, "delay: feedback 50%% -> each %.2f of the last", a);
    ic_set(P_DTIME, 11); ic_set(P_BPM, 60); run(.1f); CHECK(ic_stat.dly_div == 9, "delay: 1/4. at 60 BPM falls to 1/8. = 750 ms (%d)", (int)ic_stat.dly_div);
    /* reverb: the tail falls 60 dB in the time asked */
    for (k = 0; k < 3; k++) { fresh(); ic_set(P_RTYPE, k); ic_set(P_RWET, 100); ic_set(P_SUS, 0); ic_set(P_DEC, 30); ic_set(P_RDECAY, 62); run(1.0f); bn = 0; ic_note(57, 1); run(0.1f); ic_note(57, 0); run(2.0f);
        a = 20 * log10f(rms(.3f, .5f) / rms(1.0f, 1.2f)) / .7f; b = 60 / a; CHECK(b > 1.0f && b < 2.4f, "reverb %d: RT60 %.2f s (knob says %.2f)", k, b, ic_map_time(62, .2f, 8)); }
    /* envelope, stealing, arp */
    fresh(); ic_set(P_ATT, 80); run(.1f); bn = 0; ic_note(60, 1); run(2.0f); CHECK(rms(.1f, .2f) < .4f * rms(.95f, 1.1f), "attack %.2f s rises", ic_map_time(80, .001f, 5)); ic_note(60, 0);
    fresh(); for (i = 0; i < 12; i++) { ic_note(48 + i * 3, 1); run(.03f); } CHECK(ic_stat.voices == IC_VOICES, "12 keys: %d voices", (int)ic_stat.voices); for (i = 0; i < 12; i++) ic_note(48 + i * 3, 0); run(1.0f); CHECK(ic_stat.voices == 0, "all let go: %d voices", (int)ic_stat.voices);
    for (k = 0; k < 5; k++) { char s[80] = ""; uint32_t st; fresh(); ic_set(P_ARP, 1); ic_set(P_ARATE, 4); ic_set(P_AOCT, 2); ic_set(P_AMODE, k); run(.05f); arp.idx = 0; ic_note(64, 1); ic_note(60, 1); st = ic_stat.arp_steps;
        for (i = 0; i < 400 && ic_stat.arp_steps < st + 8; i++) { uint32_t o = ic_stat.arp_steps; run(.0059f); if (ic_stat.arp_steps != o) sprintf(s + strlen(s), "%d ", (int)ic_stat.arp_note); }
        ic_note(64, 0); ic_note(60, 0); run(1.0f); CHECK(ic_stat.voices == 0 && strlen(s) > 20, "arp mode %d: %s", k, s); }
    /* the looper */
    { static float at[400]; static int nt[400]; int na = 0, j; ic_loop_t l, g; uint32_t h; float t0, err = 0; uint32_t h0;
#define TRACE(sec) do { int q_, n_ = (int)((sec) * IC_SR / 32); for (q_ = 0; q_ < n_; q_++) { h = ic_stat.q_hits; ic_wave_poll(); ic_render(blk, 32, 1.0f); smp += 32; if (ic_stat.q_hits != h && na < 400) { at[na] = (float)(smp / (double)IC_SR); nt[na++] = (int)ic_stat.q_step; } } } while (0)
        long smp = 0;
        l.n = 16; for (i = 0; i < 16; i++) { l.e[i].at = i; l.e[i].a = 48 + i; l.e[i].b = 2; }
        fresh(); ic_set(P_REL, 5); ic_loop_put(&l); ic_seq(IC_Q_PLAY, 0); TRACE(60.0f); t0 = at[0];
        for (i = 0; i < na; i++) err = fmaxf(err, fabsf(at[i] - t0 - i * 0.125f));
        CHECK(na >= 399 && err < .003f, "loop: %d steps, 1/16 at 120, never off by more than %.1f ms", na, err * 1000);
        ic_seq(IC_Q_PLAY, 0); TRACE(1.0f); CHECK(!ic_stat.voices && !ic_stat.q_play && !held_n, "loop: stops, nothing hangs");
        ic_set(P_QSWING, 66); na = 0; ic_seq(IC_Q_PLAY, 0); TRACE(4.0f); err = (at[1] - at[0]) / (at[2] - at[0]);
        CHECK(fabsf(err - .66f) < .01f && fabsf(at[16] - at[0] - 2) < .003f, "loop: swing 66%% -> %.3f, the bar keeps its length", err);
        ic_seq(IC_Q_PLAY, 0); TRACE(.5f);
        /* step by step: a chord, one key, the cursor */
        fresh(); ic_seq(IC_Q_CLEAR, 0); ic_seq(IC_Q_REC, 0); TRACE(.05f); ic_note(60, 1); ic_note(64, 1); TRACE(.1f); ic_note(60, 0); ic_note(64, 0); TRACE(.05f); ic_note(67, 1); TRACE(.05f); ic_note(67, 0); ic_seq(IC_Q_MOVE, 3); TRACE(.05f); ic_note(72, 1); TRACE(.05f); ic_note(72, 0); TRACE(.05f); ic_loop_get(&g);
        CHECK(g.n == 4 && g.e[0].at == 0 && g.e[1].at == 0 && g.e[2].at == 1 && g.e[3].at == 5 && ic_stat.q_step == 6, "steps: chord on 0, one on 1, one on 5 (%d notes, cursor %d)", g.n, (int)ic_stat.q_step);
        ic_seq(IC_Q_PLAY, 0); TRACE(.05f); CHECK(ic_stat.q_play == 2 && !ic_stat.q_rec, "steps: PLAY listens at once"); ic_seq(IC_Q_PLAY, 0); TRACE(.1f);
        /* live: a bar of clicks, late and early keys land on their steps, heard once */
        fresh(); ic_seq(IC_Q_CLEAR, 0); ic_seq(IC_Q_REC, 0); TRACE(.05f); ic_seq(IC_Q_PLAY, 0); na = 0; TRACE(1.1f); CHECK(ic_stat.q_play == 1 && ic_stat.q_step == 2, "live: counting in, %d left", (int)ic_stat.q_step);
        TRACE(.93f); h0 = ic_stat.notes; ic_note(50, 1); TRACE(.2f); ic_note(50, 0); TRACE(.24f); ic_note(55, 1); TRACE(.12f); ic_note(55, 0); ic_set(P_FILTER, 20); ic_rec_knob(P_FILTER, 20); TRACE(.1f);
        ic_loop_get(&g); CHECK(g.n == 3 && g.e[0].at == 0 && g.e[1].at == 4 && ic_stat.notes == h0 + 2u, "live: keys at 0.03 and 0.47 s -> steps %d and %d, heard once each (%d events, %d sounded)", g.e[0].at, g.e[1].at, g.n, (int)(ic_stat.notes - h0));
        CHECK(g.e[0].b >= 6 && g.e[0].b <= 7 && g.e[1].b >= 3 && g.e[1].b <= 4, "live: lengths %d and %d quarter steps", g.e[0].b, g.e[1].b);
        ic_seq(IC_Q_REC, 0); ic_set(P_FILTER, 50); TRACE(2.2f); { int32_t v = 0; int m = ic_moved(P_FILTER, &v); CHECK(m && v == 20 && par[P_FILTER] == 20, "live: the loop turns the knob back to %d", (int)v); }
        ic_note(50, 1); TRACE(4.0f); CHECK(seq_has(50) || ic_stat.voices, "a key held through the loop's own copy of it keeps sounding"); ic_note(50, 0); ic_seq(IC_Q_PLAY, 0); TRACE(1.0f); CHECK(!ic_stat.voices, "all quiet after it");
        /* melt */
        { int moved_n = 0, out = 0; ic_scale(0xAB5); ic_set(P_QMELT, 100); for (i = 0; i < 4000; i++) { int m = seq_melt(60); if (m != 60) moved_n++; if (!(0xAB5 >> (m % 12) & 1)) out++; } CHECK(moved_n == 4000 && !out, "melt: every note moved, none left C major"); ic_set(P_QMELT, 0); CHECK(seq_melt(61) == 61, "melt off: as recorded"); }
        /* full */
        ic_seq(IC_Q_CLEAR, 0); TRACE(.01f); sq.rec = 1; sq.play = 1; for (i = 0; i < 64; i++) for (j = 0; j < 4; j++) ev_put(i, 40 + j, 4); CHECK(lp.n == IC_EV && ic_stat.q_full == 256 - IC_EV, "full at %d", lp.n); sq.rec = sq.play = 0; lp.n = 0; }
    /* the LFO */
    { float lo = 1e9f, hi = 0; int c = 0, up = 0; fresh(); ic_set(P_LDEPTH, 100); ic_set(P_LTGT, 3); ic_set(P_LRATE, 80); run(.5f);      /* 1/4: 2 Hz at 120 */
        for (i = 0; i < (int)(4 * IC_SR / 32); i++) { ic_render(blk, 32, 1.0f); if (lfo_mul < lo) lo = lfo_mul; if (lfo_mul > hi) hi = lfo_mul; if (ic_stat.lfo > .1f && !up) { up = 1; c++; } if (ic_stat.lfo < -.1f) up = 0; }
        CHECK(fabsf(lo - .5f) < .02f && fabsf(hi - 2) < .06f && c >= 8 && c <= 9, "LFO pitch: an octave each way (%.2f..%.2f), %d swings in 4 s at 1/4", lo, hi, c);
        ic_set(P_LTGT, 1); run(.3f); lo = 1e9f; hi = 0; for (i = 0; i < 2000; i++) { ic_render(blk, 32, 1.0f); lo = fminf(lo, sm.dj); hi = fmaxf(hi, sm.dj); } CHECK(lo < 12 && hi > 88 && lfo_mul == 1.0f, "LFO filter: the knob swings %.0f..%.0f, the pitch is still", lo, hi);
        ic_set(P_LTGT, 0); ic_set(P_SHAPE, 45); lo = 99; hi = 0; for (i = 0; i < 4000; i++) { ic_wave_poll(); ic_render(blk, 32, 1.0f); lo = fminf(lo, tab_shape); hi = fmaxf(hi, tab_shape); } CHECK(lo < 8 && hi > 82, "LFO shape: %.0f..%.0f", lo, hi);
        ic_set(P_LDEPTH, 0); run(.5f); CHECK(ic_stat.lfo == 0 && lfo_mul == 1.0f, "LFO off is off"); }
    /* shaken: every knob anywhere, any keys, ten minutes */
    srand(7); defs(); { float pk = 0; int bad = 0, held_k[128] = {0}, maxv = 0;
    for (i = 0; i < 44118 / 256 * 600; i++) { int j;
        if (rand() % 6 == 0) { int p = rand() % P_N; ic_set(p, LO[p] + rand() % (HI[p] - LO[p] + 1)); }
        if (rand() % 12 == 0) { int n = 29 + rand() % 75; held_k[n] ^= 1; ic_note(n, held_k[n]); }
        if (rand() % 9000 == 0) ic_all_off();
        if (rand() % 300 == 0) { static const int C[8] = {IC_Q_PLAY, IC_Q_REC, IC_Q_REC, IC_Q_MOVE, IC_Q_WIPE, IC_Q_PLAY, IC_Q_REC, IC_Q_CLEAR}; ic_seq(C[rand() % (rand() % 4 ? 7 : 8)], rand() % 120 - 60); }
        if (rand() % 20 == 0) { int p = rand() % P_QLEN; if (p != P_BPM) ic_rec_knob(p, LO[p] + rand() % (HI[p] - LO[p] + 1)); }
        ic_wave_poll(); ic_render(blk, 256, 1.0f);
        if (ic_stat.voices > maxv) maxv = ic_stat.voices;
        for (j = 0; j < 512; j++) { float x = blk[j] / 8388607.0f; if (!(x >= -1.0f && x <= 1.0f)) bad++; if (fabsf(x) > pk) pk = fabsf(x); } }
    CHECK(!bad && pk > .3f, "10 minutes of random knobs: peak %.2f, %d samples out of range", pk, bad);
    printf("     (%u loop notes played, %d events in it)\n", (unsigned)ic_stat.q_hits, lp.n);
    if (sq.play) ic_seq(IC_Q_PLAY, 0);
    for (i = 0; i < 128; i++) if (held_k[i]) ic_note(i, 0);
    ic_set(P_ARP, 0); ic_set(P_REL, 20); run(1.0f); CHECK(ic_stat.voices == 0, "nothing left hanging: %d voices", (int)ic_stat.voices); }
    CHECK(sizeof gbuf + sizeof cbuf + sizeof dbuf + sizeof rbuf + sizeof abuf + sizeof spec + sizeof tab < 240 * 1024, "sound memory %u KB", (unsigned)((sizeof gbuf + sizeof cbuf + sizeof dbuf + sizeof rbuf + sizeof abuf + sizeof spec + sizeof tab) / 1024));
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
