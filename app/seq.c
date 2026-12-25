/* SPDX-License-Identifier: MPL-2.0 */
/* The looper and the LFO. Included by dsp.c: it runs inside the render, so its timing is the sound's.
 * A loop is a list of small events: a note (step, key, length in quarter steps) or a knob (step, parameter, value).
 * Its place is read from the metronome's beat, so the two can never drift apart. */
enum { F_OPEN = 1, F_SKIP = 2 };                     /* still held; already heard while it was played in */
#define SEQ_NOTES 12
static ic_loop_t lp;                                 /* the loop that plays */
static uint8_t ev_f[IC_EV];
static float ev_t[IC_EV];                            /* when a held note began */
static ic_loop_t lp_in;                              /* a loop from the main loop, taken at the next chunk */
static volatile int lp_new;
static volatile uint32_t lp_gen;                     /* goes up at each change (ic_loop_get) */
static struct { int play, rec, qb, qa, next, cursor, fresh, used; float t, abs; } sq;
static struct { int32_t note; float end; } sn[SEQ_NOTES];     /* the loop's notes that sound; note -1: free */
static uint8_t touch[P_N];                           /* knobs being turned into the loop: their old moves go */
static uint8_t user[128];                            /* keys under the player's fingers */
static volatile uint8_t moved[P_N];                  /* knobs the loop turned since the screen last asked */
static volatile uint32_t scale_mask = 0xFFFu;
void (*ic_loop_out)(int32_t note, int on);

void ic_scale(uint32_t mask) { scale_mask = mask ? mask : 0xFFFu; }
static int seq_len(void) { return 8 << par[P_QLEN]; }
static float seq_time(int k)                         /* the step's place, swing and all */
{
    return (float)k + ((k & 1) ? (float)(par[P_QSWING] - 50) * 0.02f : 0.0f);
}
static int seq_has(int32_t note) { int i; for (i = 0; i < SEQ_NOTES; i++) if (sn[i].note == note) return 1; return 0; }
static void seq_free(int i)
{
    int32_t n = sn[i].note;
    if (n < 0) return;
    sn[i].note = -1;
    if (!user[n]) key_up(n);
    if (ic_loop_out) ic_loop_out(n, 0);
}
static void seq_quiet(void) { int i; for (i = 0; i < SEQ_NOTES; i++) seq_free(i); }
static void seq_sound(int32_t note, float steps)
{
    int i, b = 0;
    for (i = 0; i < SEQ_NOTES; i++) if (sn[i].note == note) break;
    if (i == SEQ_NOTES) {
        for (i = 0; i < SEQ_NOTES; i++) if (sn[i].note < 0) break;
        if (i == SEQ_NOTES) { for (i = 1; i < SEQ_NOTES; i++) if (sn[i].end < sn[b].end) b = i; i = b; seq_free(i); }
    }
    sn[i].note = note; sn[i].end = sq.abs + steps;
    key_down(note, 1);
    if (ic_loop_out) ic_loop_out(note, 1);
}
static int32_t seq_melt(int32_t n)                   /* now and then another note of the scale */
{
    int dir, k, m = n;
    if (rnd() * 100.0f >= (float)par[P_QMELT]) return n;
    if (rnd() < 0.15f) return n < 84 ? n + 12 : n - 12;
    dir = rnd() < 0.5f ? -1 : 1;
    k = 1 + (int)(rnd() * 2.99f);
    while (k) { m += dir; if (m < 24 || m > 108) return n; if (scale_mask >> (m % 12) & 1u) k--; }
    return m;
}
static void ev_del(int i) { lp.n--; lp.e[i] = lp.e[lp.n]; ev_f[i] = ev_f[lp.n]; ev_t[i] = ev_t[lp.n]; }
static int ev_put(int at, int a, int b)              /* -> its index; the same thing on the same step is replaced */
{
    int i;
    for (i = 0; i < lp.n; i++) if (lp.e[i].at == at && lp.e[i].a == a) break;
    if (i == IC_EV) { ic_stat.q_full++; return -1; }
    if (i == lp.n) lp.n++;
    lp.e[i].at = (uint8_t)at; lp.e[i].a = (uint8_t)a; lp.e[i].b = (uint8_t)b;
    ev_f[i] = 0; lp_gen++;
    return i;
}
static void seq_close(int32_t note)                  /* a held note's length; -1: all of them */
{
    int i, lim = seq_len() * 4 - 1;
    for (i = 0; i < lp.n; i++) if ((ev_f[i] & F_OPEN) && (note < 0 || lp.e[i].a == note)) {
        int q = (int)((sq.abs - ev_t[i]) * 4.0f + 0.5f);
        if (q > lim) q = lim;
        lp.e[i].b = (uint8_t)(q < 1 ? 1 : q > 255 ? 255 : q);
        ev_f[i] &= (uint8_t)~F_OPEN; lp_gen++;
    }
}
static void seq_wipe_step(int k) { int i; for (i = lp.n - 1; i >= 0; i--) if ((lp.e[i].at & 63) == k) ev_del(i); lp_gen++; }
static void seq_rec_note(int32_t note, int on)
{
    int i, k, len = seq_len();
    if (!sq.rec) return;
    if (!sq.play) {                                  /* step by step: keys held together share a step */
        if (on) {
            if (!sq.fresh) { for (i = lp.n - 1; i >= 0; i--) if (lp.e[i].at == sq.cursor) ev_del(i); sq.fresh = 1; }
            ev_put(sq.cursor, (int)note, 4); sq.used = 1;
        } else if (sq.fresh) {
            for (i = 0; i < 128; i++) if (user[i]) return;
            sq.fresh = 0; sq.cursor = (sq.cursor + 1) % len;
        }
        return;
    }
    if (!on) { seq_close(note); return; }
    if (sq.t < -0.6f) return;                        /* the count-in */
    {
        int f = sq.t < 0.0f ? 0 : (int)sq.t, best = f, late;
        float d = 99.0f;
        for (k = f - 1; k <= f + 1; k++) if (k >= 0) {
            float x = fm_fabsf(sq.t - (k >= len ? (float)len : seq_time(k)));
            if (x < d) { d = x; best = k; }
        }
        late = best >= sq.next;                      /* it will come round in a moment: heard already */
        i = ev_put(best % len, (int)note, 4);
        if (i >= 0) { ev_f[i] = (uint8_t)(F_OPEN | (late ? F_SKIP : 0)); ev_t[i] = sq.abs; }
    }
}
static void seq_rec_knob(int p, int v)
{
    int k = sq.next ? sq.next - 1 : 0;
    if (!sq.play || !sq.rec || sq.t < 0.0f || p >= P_N) return;
    touch[p] = 3;
    ev_put(0x80 | k, p, v);
}
static void seq_fire(int k)
{
    int i;
    for (i = 0; i < P_N; i++) if (touch[i]) touch[i]--;
    for (i = lp.n - 1; i >= 0; i--) {
        ic_ev_t e = lp.e[i];
        if ((e.at & 63) != k) continue;
        if (e.at & 0x80) {
            if (e.a >= P_N) continue;
            if (touch[e.a]) { ev_del(i); lp_gen++; continue; }
            par[e.a] = e.b; moved[e.a] = 1;
        } else {
            int f = ev_f[i];
            ev_f[i] &= (uint8_t)~F_SKIP;
            if (f) continue;
            seq_sound(seq_melt(e.a), fm_maxf(0.1f, (float)e.b * 0.25f * (float)par[P_QGATE] * 0.01f));
            ic_stat.q_hits++;
        }
    }
}
static void seq_stop(void)
{
    int i;
    seq_close(-1); seq_quiet();
    for (i = 0; i < IC_EV; i++) ev_f[i] = 0;
    for (i = 0; i < P_N; i++) touch[i] = 0;
    sq.play = sq.rec = 0; sq.fresh = 0;
}
static void seq_start(void)
{
    if (sq.rec && sq.used) sq.rec = 0;               /* steps were just put in: now listen */
    sq.play = 1; sq.next = 0; sq.fresh = 0;
    sq.qb = sq.rec ? -5 : -1; sq.qa = -1;            /* recording: a bar of clicks first */
    sq.t = (float)(sq.qb + 1) * 4.0f; sq.abs = 0.0f;
    beat_ph = 1.0f; ic_stat.beat |= 3u;              /* the next chunk is a bar's first beat */
    arp.ph = 0.0f;
}
static void seq_cmd(int c, int v)
{
    int i;
    switch (c) {
    case IC_Q_PLAY: if (sq.play) seq_stop(); else seq_start(); break;
    case IC_Q_REC:
        if (sq.play && sq.t < 0.0f) { seq_stop(); break; }
        sq.rec ^= 1; sq.fresh = 0; sq.used = 0;
        if (sq.rec) { if (!sq.play) sq.cursor = 0; } else seq_close(-1);
        break;
    case IC_Q_MOVE: i = seq_len(); sq.cursor = ((sq.cursor + v) % i + i) % i; sq.fresh = 0; break;
    case IC_Q_WIPE: seq_wipe_step(sq.cursor); break;
    case IC_Q_CLEAR: lp.n = 0; lp_gen++; seq_quiet(); sq.rec = 0; sq.cursor = 0; break;
    default: break;
    }
}
static void seq_run(int ticked)                      /* once a chunk, after the beat moved */
{
    int i, len = seq_len();
    if (lp_new) {
        seq_quiet(); lp = lp_in; lp_new = 0; lp_gen++;
        if (lp.n > IC_EV) lp.n = 0;
        for (i = 0; i < IC_EV; i++) ev_f[i] = 0;
    }
    if (sq.cursor >= len) sq.cursor = 0;
    if (sq.play) {
        if (ticked) { sq.qb++; sq.qa++; }
        sq.t = ((float)sq.qb + beat_ph) * 4.0f; sq.abs = ((float)sq.qa + beat_ph) * 4.0f;
        while (sq.next < len && sq.t >= seq_time(sq.next)) seq_fire(sq.next++);
        if (sq.t >= (float)len) {
            while (sq.t >= (float)len) { sq.qb -= len / 4; sq.t -= (float)len; }
            sq.next = 0;
            while (sq.next < len && sq.t >= seq_time(sq.next)) seq_fire(sq.next++);
        }
        for (i = 0; i < SEQ_NOTES; i++) if (sn[i].note >= 0 && sq.abs >= sn[i].end) seq_free(i);
    }
    ic_stat.q_play = !sq.play ? 0 : sq.t < 0.0f ? 1 : 2;
    ic_stat.q_rec = sq.rec;
    ic_stat.q_step = !sq.play ? sq.cursor : sq.t < 0.0f ? (int32_t)(-sq.t * 0.25f) + 1 : sq.next ? sq.next - 1 : 0;
}

/* main loop */
const ic_loop_t *ic_loop_now(void) { return &lp; }
void ic_loop_get(ic_loop_t *d)
{
    uint32_t g; int tries = 8;
    if (lp_new) { *d = lp_in; return; }
    do { g = lp_gen; __asm__ volatile("" ::: "memory"); *d = lp; __asm__ volatile("" ::: "memory"); } while (g != lp_gen && --tries);
}
void ic_loop_put(const ic_loop_t *s)
{
    lp_new = 0; __asm__ volatile("" ::: "memory");
    lp_in = *s; __asm__ volatile("" ::: "memory");
    lp_new = 1;
}
int ic_moved(int p, int32_t *v) { if (!moved[p]) return 0; moved[p] = 0; *v = par[p]; return 1; }

/* ---------------------------------------------------------------------- LFO --- */
static struct { float ph, rnd, depth, shape, dj, fm, semi, mul; int idx; } lf = {.mul = 1.0f};
static const float LFO_BEATS[IC_LSYNC] = {16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 2.0f / 3, 0.5f, 1.0f / 3, 0.25f, 1.0f / 6};
static void lfo_run(uint32_t n)
{
    int32_t r = par[P_LRATE], t = par[P_LTGT], w = par[P_LWAVE];
    float x, semi;
    if (r <= IC_LFREE) {
        lf.ph += ic_map_time(r * 100 / IC_LFREE, 0.05f, 15.0f) * INV_SR * (float)n;
        if (lf.ph >= 1.0f) { lf.ph -= (float)(int)lf.ph; lf.rnd = rnd() * 2.0f - 1.0f; }
    } else {                                         /* in step with the beat */
        float p = ((float)(ic_stat.beat & 15u) + beat_ph) / LFO_BEATS[r - IC_LFREE - 1];
        int i = (int)p;
        lf.ph = p - (float)i;
        if (i != lf.idx) { lf.idx = i; lf.rnd = rnd() * 2.0f - 1.0f; }
    }
    if (w == 0) x = sintab[(int)(lf.ph * IC_TAB) & TMASK];
    else if (w == 1) x = lf.ph < 0.25f ? 4.0f * lf.ph : lf.ph < 0.75f ? 2.0f - 4.0f * lf.ph : 4.0f * lf.ph - 4.0f;
    else if (w == 2) x = lf.ph < 0.5f ? 1.0f : -1.0f;
    else x = lf.rnd;
    GLIDE(lf.depth, PC(P_LDEPTH));
    if (lf.depth < 0.001f && !par[P_LDEPTH]) lf.depth = 0.0f;
    semi = x * 12.0f * lf.depth * lf.depth;
    if (w >= 2) semi = fm_floorf(semi + 0.5f);       /* jumps land on notes */
    x *= lf.depth;
#define SOFT(v, to) ((v) += ((to) - (v)) * 0.25f)    /* ~3 ms: jumps don't click */
    SOFT(lf.shape, t == 0 ? x : 0.0f); SOFT(lf.dj, t == 1 ? x : 0.0f);
    SOFT(lf.fm, t == 2 ? x : 0.0f); SOFT(lf.semi, t == 3 ? semi : 0.0f);
    lf.mul = fm_fabsf(lf.semi) < 0.0005f ? 1.0f : fm_exp2f(lf.semi * (1.0f / 12.0f));
    lfo_mul = lf.mul;
    ic_stat.lfo = x; ic_stat.lfo_shape = lf.shape;
    ic_stat.lfo_ph = lf.ph;
}
