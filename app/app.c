/* SPDX-License-Identifier: MPL-2.0 */
/* ICICLE: the pages, the knobs, the pictures, the sculptures. Part of fm1-base's unity build, after the platform. */
#include "fastmath.h"
#include "dsp.h"
#include "draw.c"

/* --------------------------------------------------------------- parameters --- */
enum { PG_HOME, PG_CHO, PG_REV, PG_DLY, PG_SEL, PG_ENV, PG_EDIT, PG_GLO, PG_ARP, PG_LFO, PG_SEQ, PG_N };
static const char *const PG_NAME[PG_N] = {"ICICLE", "CHORUS", "REVERB", "DELAY", "SCALE", "ENVELOPE", "FROST", "GLOBAL", "ARP", "LFO", "LOOP"};
typedef struct { const char *name, *sht; int16_t min, max, def; uint8_t step; } pdef_t;
static const pdef_t PD[P_N] = {
    {"SHAPE", "SHAPE", 0, 90, 0, 1}, {"DJ FILTER", "FILTER", 0, 100, 50, 1}, {"WIDTH FM", "FM", 0, 100, 0, 1}, {"SPROUTS", "SPROUT", 0, 4, 0, 1},
    {"DETUNE", "DETUNE", 0, 30, 0, 1}, {"RATE", "RATE", 0, 100, 53, 1}, {"WIDTH", "WIDTH", 0, 100, 70, 1}, {"MIX", "MIX", 0, 100, 50, 1},
    {"TYPE", "TYPE", 0, 2, 0, 1}, {"DECAY", "DECAY", 0, 100, 55, 1}, {"DIFFUSION", "DIFFUS", 0, 100, 50, 1}, {"DRY/WET", "WET", 0, 100, 0, 1},
    {"TIME", "TIME", 0, 11, 7, 1}, {"FEEDBACK", "FEEDBK", 0, 95, 30, 1}, {"FILTER", "FILTER", 0, 100, 0, 1}, {"DRY/WET", "WET", 0, 100, 0, 1},
    {"SCALE", "SCALE", 0, 9, 0, 1}, {"LIGHTS", "LIGHTS", 0, 1, 0, 1}, {"ROOT", "ROOT", 0, 11, 0, 1}, {"SNAP", "SNAP", 0, 1, 0, 1},
    {"ATTACK", "ATTACK", 0, 100, 19, 1}, {"DECAY", "DECAY", 0, 100, 67, 1}, {"SUSTAIN", "SUSTN", 0, 100, 80, 1}, {"RELEASE", "RELEAS", 0, 100, 56, 1},
    {"WAVEFOLD", "FOLD", 0, 100, 0, 1}, {"FM RATIO", "RATIO", 0, 4, 2, 1}, {"GRAIN SIZE", "GRAIN", 10, 200, 60, 5}, {"SCATTER", "SCATTR", 0, 100, 20, 1},
    {"BRIGHT", "BRIGHT", 10, 100, 80, 5}, {"TEMPO", "TEMPO", 60, 200, 120, 1}, {"METRONOME", "METRO", 0, 1, 0, 1}, {"METRO VOL", "VOLUME", 0, 100, 60, 1},
    {"ARP", "ARP", 0, 1, 0, 1}, {"RATE", "RATE", 0, 11, 7, 1}, {"OCTAVES", "OCTAVE", 1, 4, 1, 1}, {"MODE", "MODE", 0, 4, 0, 1},
    {"RATE", "RATE", 0, IC_LFREE + IC_LSYNC, 48, 1}, {"DEPTH", "DEPTH", 0, 100, 0, 1}, {"TARGET", "TARGET", 0, 3, 0, 1}, {"WAVE", "WAVE", 0, 3, 0, 1},
    {"LENGTH", "LENGTH", 0, 3, 1, 1}, {"SWING", "SWING", 50, 75, 50, 1}, {"GATE", "GATE", 10, 200, 100, 5}, {"MELT", "MELT", 0, 100, 0, 1}};
static const char *const LTGT_N[4] = {"SHAPE", "FILTER", "WIDTH", "PITCH"}, *const LWAVE_N[4] = {"SINE", "TRI", "SQUARE", "RANDOM"};
static const char *const LSYNC_N[IC_LSYNC] = {"4 BAR", "2 BAR", "1 BAR", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T"};
static const char *const SHAPE_N[10] = {"CLASSIC", "MELTED", "TOOTHY", "STEPS", "WAISTS", "NEEDLES", "BEADS", "BELLY", "CRYSTAL", "SHARD"};
static const char *const DIV_N[IC_DIVS] = {"1/32T", "1/32", "1/16T", "1/32.", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/4."};
static const char *const REV_N[3] = {"ROOM", "HALL", "CAVE"}, *const RAT_N[5] = {"0.5", "1", "2", "3.5", "7"};
static const char *const MODE_N[5] = {"UP", "DOWN", "UP-DN", "RANDOM", "PLAYED"};
static const char *const NOTE_N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const SCALE_N[10] = {"MAJOR", "MINOR", "HARMONIC MIN", "MELODIC MIN", "MAJOR PENTA", "MINOR PENTA", "BLUES", "DORIAN", "PHRYGIAN", "MIXOLYDIAN"};
static const char *const SCALE_S[10] = {"MAJOR", "MINOR", "HARMIN", "MELMIN", "MAJPEN", "MINPEN", "BLUES", "DORIAN", "PHRYG", "MIXOLY"};
#define SC(a,b,c,d,e,f,g,h,i,j,k,l) (a|b<<1|c<<2|d<<3|e<<4|f<<5|g<<6|h<<7|i<<8|j<<9|k<<10|l<<11)
static const uint16_t SCALE[10] = {
    SC(1,0,1,0,1,1,0,1,0,1,0,1), SC(1,0,1,1,0,1,0,1,1,0,1,0), SC(1,0,1,1,0,1,0,1,1,0,0,1), SC(1,0,1,1,0,1,0,1,0,1,0,1),
    SC(1,0,1,0,1,0,0,1,0,1,0,0), SC(1,0,0,1,0,1,0,1,0,0,1,0), SC(1,0,0,1,0,1,1,1,0,0,1,0), SC(1,0,1,1,0,1,0,1,0,1,1,0),
    SC(1,1,0,1,0,1,0,1,1,0,1,0), SC(1,0,1,0,1,1,0,1,0,1,1,0)};

/* --------------------------------------------------------------- sculptures --- */
#define NP 44
typedef char np_is_right[P_N == NP ? 1 : -1];
typedef struct { uint8_t used, v[P_N]; } sculpt_t;       /* 45 bytes; every value fits a byte */
typedef struct { uint32_t magic; uint8_t slot, bright, metro, mvol; int8_t oct; uint8_t rsv[3]; sculpt_t s[IC_SLOTS]; } store_t;
#define STORE_MAGIC 0x49434533u                           /* "ICE3" */
#define STORE_MAGIC2 0x49434532u                          /* "ICE2": the first version, 36 parameters and no loops */
#define NP2 36
#define LOOPS_HALF (IC_SLOTS / 2)
typedef struct { uint32_t magic; ic_loop_t l[LOOPS_HALF]; uint8_t pad[3]; } loops_t;     /* the sculptures' loops, in two objects */
typedef char loops_fit[sizeof(loops_t) <= PLAT_STORE_MAX ? 1 : -1];
#define LOOPS_MAGIC 0x49434C31u                           /* "ICL1" */
PLAT_POOL static store_t st;
PLAT_POOL static loops_t sl[2];
static ic_loop_t tmp_loop;
static int32_t base[P_N];                                 /* the player's own setting of a knob the loop is turning */
static uint8_t taken[P_N];
static int32_t val[P_N];
static int cur_slot;
static uint8_t dirty;

typedef struct { const char *name; uint8_t set[20][2]; } fact_t;   /* what differs from the defaults; {0,0} at the end is SHAPE 0 */
static const fact_t FACT[IC_SLOTS] = {
    {"FIRST ICE", {{0, 0}}},
    {"GLASS BELL", {{P_SHAPE, 80}, {P_FM, 34}, {P_RATIO, 3}, {P_SUS, 0}, {P_DEC, 84}, {P_REL, 76}, {P_RTYPE, 1}, {P_RWET, 30}, {P_RDECAY, 74}, {P_QLEN, 2}, {P_QMELT, 15}}},
    {"PAC BASS", {{P_SHAPE, 30}, {P_FILTER, 26}, {P_SUS, 45}, {P_DEC, 56}, {P_REL, 40}, {P_FOLD, 12}, {P_SCALE, 1}, {P_QSWING, 56}, {P_QGATE, 80}}},
    {"CAVE CHOIR", {{P_SHAPE, 66}, {P_ATT, 70}, {P_REL, 80}, {P_DETUNE, 16}, {P_RTYPE, 2}, {P_RWET, 48}, {P_RDECAY, 88}, {P_FILTER, 41}, {P_RDIFF, 85}}},
    {"SNOW CLOUD", {{P_SHAPE, 10}, {P_SPROUT, 4}, {P_SCATTER, 62}, {P_GSIZE, 110}, {P_ATT, 55}, {P_SUS, 62}, {P_REL, 78}, {P_RTYPE, 1}, {P_RWET, 40}, {P_RDECAY, 80}, {P_FM, 18}}},
    {"1983", {{P_SHAPE, 40}, {P_ARP, 1}, {P_ARATE, 4}, {P_AOCT, 2}, {P_SUS, 70}, {P_DEC, 60}, {P_REL, 40}, {P_DWET, 24}, {P_DTIME, 9}, {P_BPM, 132}, {P_QLEN, 3}, {P_SCALE, 1}, {P_ROOT, 9}}},
    {"CRACKED", {{P_SHAPE, 14}, {P_FOLD, 64}, {P_FILTER, 38}, {P_SUS, 60}, {P_DEC, 66}, {P_DETUNE, 9}, {P_REL, 50}, {P_LDEPTH, 38}, {P_LRATE, 79}, {P_SCALE, 5}, {P_ROOT, 4}, {P_QSWING, 58}}},
    {"DRIP DRIP", {{P_SHAPE, 80}, {P_SUS, 0}, {P_DEC, 66}, {P_REL, 60}, {P_DWET, 46}, {P_DFB, 72}, {P_DTIME, 9}, {P_DFILT, 40}, {P_RTYPE, 2}, {P_RWET, 26}, {P_RDECAY, 70}, {P_QLEN, 2}, {P_QMELT, 30}}},
    {"WIDE SAW", {{P_SHAPE, 20}, {P_DETUNE, 22}, {P_CMIX, 85}, {P_CWIDTH, 100}, {P_FILTER, 40}, {P_REL, 58}, {P_RWET, 18}, {P_RTYPE, 1}, {P_LDEPTH, 12}, {P_LRATE, 72}, {P_LTGT, 3}}},
    {"ICE ORGAN", {{P_SHAPE, 60}, {P_SUS, 100}, {P_REL, 34}, {P_DETUNE, 8}, {P_CRATE, 88}, {P_RTYPE, 1}, {P_RWET, 22}}},
    {"SPLINTERS", {{P_SHAPE, 90}, {P_SPROUT, 3}, {P_GSIZE, 25}, {P_SCATTER, 85}, {P_SUS, 45}, {P_DEC, 66}, {P_REL, 60}, {P_DWET, 25}, {P_DFB, 55}, {P_DTIME, 6}}},
    {"THIN AIR", {{P_SHAPE, 34}, {P_FILTER, 80}, {P_ATT, 60}, {P_REL, 74}, {P_DETUNE, 14}, {P_RTYPE, 2}, {P_RWET, 45}, {P_RDECAY, 78}, {P_LDEPTH, 30}, {P_LRATE, 40}, {P_LTGT, 1}, {P_LWAVE, 1}}},
    {"METAL SKY", {{P_SHAPE, 10}, {P_FM, 74}, {P_RATIO, 3}, {P_ATT, 40}, {P_SUS, 40}, {P_REL, 78}, {P_RTYPE, 1}, {P_RWET, 42}, {P_RDECAY, 82}, {P_FILTER, 40}}},
    {"PIXEL HOP", {{P_SHAPE, 46}, {P_ARP, 1}, {P_ARATE, 5}, {P_AOCT, 3}, {P_AMODE, 2}, {P_SUS, 55}, {P_DEC, 60}, {P_REL, 46}, {P_DETUNE, 6}, {P_DWET, 30}, {P_DTIME, 5}, {P_DFB, 50}, {P_BPM, 140}, {P_QLEN, 2}}},
    {"SUB ZERO", {{P_SHAPE, 6}, {P_FILTER, 24}, {P_FOLD, 22}, {P_SUS, 90}, {P_REL, 46}, {P_FM, 12}, {P_RATIO, 0}, {P_LDEPTH, 34}, {P_LRATE, 82}, {P_LTGT, 1}, {P_QLEN, 2}, {P_SCALE, 1}, {P_ROOT, 9}}},
    {"AURORA", {{P_SHAPE, 72}, {P_ATT, 74}, {P_REL, 88}, {P_DETUNE, 20}, {P_SPROUT, 2}, {P_GSIZE, 160}, {P_SCATTER, 35}, {P_FM, 26}, {P_RATIO, 1}, {P_RTYPE, 2}, {P_RWET, 50}, {P_RDECAY, 92}, {P_RDIFF, 90}, {P_FILTER, 42}, {P_LDEPTH, 30}, {P_LRATE, 77}, {P_QLEN, 3}, {P_QGATE, 105}}}};

/* the riffs that come with them: {step, note, quarter steps}, PLAY starts them */
typedef struct { uint8_t slot, n; uint8_t e[18][3]; } riff_t;
static const riff_t RIFF[8] = {
    {1, 9, {{0, 72, 6}, {3, 76, 6}, {6, 79, 6}, {10, 83, 8}, {14, 81, 8}, {18, 76, 6}, {22, 74, 6}, {26, 79, 8}, {30, 71, 6}}},
    {2, 9, {{0, 36, 7}, {3, 36, 3}, {4, 48, 3}, {6, 43, 4}, {8, 39, 7}, {10, 41, 3}, {11, 43, 4}, {13, 46, 3}, {14, 48, 6}}},
    {5, 12, {{0, 57, 63}, {0, 60, 63}, {0, 64, 63}, {16, 53, 63}, {16, 57, 63}, {16, 60, 63}, {32, 55, 63}, {32, 60, 63}, {32, 64, 63}, {48, 55, 63}, {48, 59, 63}, {48, 62, 63}}},
    {6, 8, {{0, 40, 6}, {2, 40, 3}, {3, 52, 3}, {6, 43, 6}, {8, 40, 6}, {10, 47, 4}, {12, 45, 6}, {14, 43, 5}}},
    {7, 8, {{0, 76, 3}, {5, 71, 3}, {11, 79, 3}, {13, 72, 2}, {16, 74, 3}, {22, 83, 3}, {27, 71, 3}, {29, 67, 2}}},
    {13, 6, {{0, 60, 63}, {0, 64, 63}, {0, 67, 63}, {16, 57, 63}, {16, 60, 63}, {16, 65, 63}}},
    {14, 6, {{0, 33, 28}, {8, 33, 16}, {14, 36, 8}, {16, 29, 32}, {24, 31, 24}, {30, 32, 7}}},
    {15, 8, {{0, 50, 120}, {0, 57, 120}, {0, 64, 120}, {0, 65, 120}, {32, 46, 120}, {32, 53, 120}, {32, 62, 120}, {32, 69, 120}}}};

static int is_global(int p) { return p == P_BRIGHT || p == P_METRO || p == P_MVOL; }   /* the player's, not a sound's */
static void put(int p, int32_t v)
{
    v = clamp(v, PD[p].min, PD[p].max);
    if (p == P_BRIGHT && v != val[p]) pal_set(v);
    val[p] = v;
    ic_set(p, v);
    if (p == P_SCALE || p == P_ROOT) {                    /* the scale from C up, for the loop's MELT */
        uint32_t m = SCALE[val[P_SCALE]], r0 = (uint32_t)val[P_ROOT];
        ic_scale((m << r0 | m >> (12u - r0)) & 0xFFFu);
    }
}
static int can_record(int p) { return !is_global(p) && p != P_BPM && (p < P_SCALE || p > P_SNAP) && p < P_QLEN; }
static void hand_back(void)                               /* the loop let go of the knobs: as the player left them */
{
    int p; int32_t v;
    for (p = 0; p < P_N; p++) { (void)ic_moved(p, &v); if (taken[p]) { taken[p] = 0; put(p, base[p]); } }
}
static void follow(void)                                  /* the knobs the loop turns: the screen shows them turning */
{
    static int was;
    int p, on = ic_stat.q_play != 0; int32_t v;
    if (on) {
        for (p = 0; p < P_N; p++) if (ic_moved(p, &v)) { if (!taken[p]) { taken[p] = 1; base[p] = val[p]; } val[p] = v; }
    } else if (was) hand_back();
    was = on;
}
static ic_loop_t *slot_loop(int s) { return &sl[s / LOOPS_HALF].l[s % LOOPS_HALF]; }
static void slot_load(int s)
{
    int p, i, keep;
    for (p = 0; p < P_N; p++) { int32_t v; (void)ic_moved(p, &v); taken[p] = 0; }
    tmp_loop.n = 0;
    if (st.s[s].used) tmp_loop = *slot_loop(s);
    else for (i = 0; i < 8; i++) if (RIFF[i].slot == s) {
        for (p = 0; p < RIFF[i].n; p++) { tmp_loop.e[p].at = RIFF[i].e[p][0]; tmp_loop.e[p].a = RIFF[i].e[p][1]; tmp_loop.e[p].b = RIFF[i].e[p][2]; }
        tmp_loop.n = RIFF[i].n;
    }
    keep = ic_stat.q_play && !tmp_loop.n;                 /* a sound without a loop, tried on the loop that plays */
#define STAYS(p) (is_global(p) || (keep && ((p) == P_BPM || (p) >= P_QLEN)))
    if (st.s[s].used) {
        for (p = 0; p < P_N; p++) if (!STAYS(p)) put(p, st.s[s].v[p]);
    } else {
        for (p = 0; p < P_N; p++) if (!STAYS(p)) put(p, PD[p].def);
        for (p = 0; p < 20 && (p == 0 || FACT[s].set[p][0] || FACT[s].set[p][1]); p++) if (!STAYS(FACT[s].set[p][0])) put(FACT[s].set[p][0], FACT[s].set[p][1]);
    }
    if (!keep) ic_loop_put(&tmp_loop);
    cur_slot = s;
    dirty = (uint8_t)keep;
}
static int slot_save(int s)
{
    int p;
    ic_loop_get(slot_loop(s));
    for (p = 0; p < P_N; p++) st.s[s].v[p] = (uint8_t)(taken[p] ? base[p] : val[p]);
    st.s[s].used = 1;
    st.slot = (uint8_t)s; st.bright = (uint8_t)val[P_BRIGHT]; st.metro = (uint8_t)val[P_METRO]; st.mvol = (uint8_t)val[P_MVOL];
    cur_slot = s;
    p = s / LOOPS_HALF;
    if (plat_store_save(p ? OBJ_LOOPS2 : OBJ_LOOPS1, &sl[p], sizeof sl[p])) return -1;
    if (plat_store_save(OBJ_SCULPT, &st, sizeof st)) return -1;
    dirty = 0;
    return 0;
}

/* ---------------------------------------------------------------- the state --- */
typedef struct { float x, y, vy; int8_t left; uint8_t col, on; } drop_t;
static struct {
    int page, saving, save_slot;
    int hot; uint32_t hot_until;                          /* the knob turned last: its name and value on the top line */
    char msg[2][20]; uint32_t msg_until;
    uint32_t keys, btn, t_draw, t_enc[4], load_at;
    int load_slot, oct;
    uint32_t rec_at, eat_t, s_hits, s_full; int rec_held;
    int8_t knote[NKEYS];
    uint32_t score, s_notes, s_ticks, s_arp, s_beat, wob_t, hop_t, beat_t, glint_t;
    float sway;
    drop_t d[8];
    uint8_t ready, over;
} ui;

static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void num(char *b, int32_t v)
{
    char t[12]; int n = 0; uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    if (v < 0) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0;
}
static void dec1(char *b, float x)                        /* 1.5 */
{
    int32_t t = (int32_t)(x * 10.0f + 0.5f); char o[12];
    num(b, t / 10); cat(b, "."); num(o, t % 10); cat(b, o);
}
static void secs(char *b, float s) { if (s < 0.9995f) { num(b, (int32_t)(s * 1000.0f + 0.5f)); cat(b, "MS"); } else { dec1(b, s); cat(b, "S"); } }
static void hz_text(char *b, float f) { if (f < 1000.0f) { num(b, (int32_t)f); cat(b, "HZ"); } else { dec1(b, f * 0.001f); cat(b, "K"); } }
static void val_text(int p, char *b, int small)
{
    int32_t v = val[p];
    float f = 0.0f, q;
    b[0] = 0;
    switch (p) {
    case P_SHAPE: cat(b, SHAPE_N[(v + 5) / 10]); break;
    case P_FILTER: { int s = ic_dj_side((float)v, &f, &q); if (!s) cat(b, "OFF"); else { cat(b, small ? "" : s < 0 ? "LO " : "HI "); hz_text(b + (small ? 0 : 3), f); } break; }
    case P_CRATE: dec1(b, ic_map_time(v, 0.1f, 5.0f)); cat(b, "HZ"); break;
    case P_RTYPE: cat(b, REV_N[v]); break;
    case P_RDECAY: secs(b, ic_map_time(v, 0.2f, 8.0f)); break;
    case P_DTIME: cat(b, DIV_N[v]); break;
    case P_ARATE: cat(b, DIV_N[v]); break;
    case P_SCALE: cat(b, small ? SCALE_S[v] : SCALE_N[v]); break;
    case P_LIGHT: case P_SNAP: case P_METRO: case P_ARP: cat(b, v ? "ON" : "OFF"); break;
    case P_ROOT: cat(b, NOTE_N[v]); break;
    case P_ATT: case P_DEC: secs(b, ic_map_time(v, 0.001f, 5.0f)); break;
    case P_REL: secs(b, ic_map_time(v, 0.005f, 8.0f)); break;
    case P_RATIO: cat(b, RAT_N[v]); break;
    case P_AMODE: cat(b, MODE_N[v]); break;
    case P_GSIZE: num(b, v); cat(b, "MS"); break;
    case P_LRATE: if (v > IC_LFREE) cat(b, LSYNC_N[v - IC_LFREE - 1]); else { f = ic_map_time(v * 100 / IC_LFREE, 0.05f, 15.0f); if (f < 1.0f) { num(b, (int32_t)(1.0f / f + 0.5f)); cat(b, small ? "SEC" : " SEC"); } else { dec1(b, f); cat(b, "HZ"); } } break;
    case P_LDEPTH: case P_QMELT: if (v) num(b, v); else cat(b, "OFF"); break;
    case P_LTGT: cat(b, LTGT_N[v]); break;
    case P_LWAVE: cat(b, LWAVE_N[v]); break;
    case P_QLEN: num(b, 8 << v); if (!small) cat(b, " STEPS"); break;
    case P_QSWING: if (v == 50) cat(b, small ? "STRGHT" : "STRAIGHT"); else { num(b, v); cat(b, "%"); } break;
    case P_QGATE: num(b, v); cat(b, "%"); break;
    case P_DETUNE: num(b, v); if (!small) cat(b, " CENT"); break;
    default: num(b, v); break;
    }
}
void app_say(const char *a, const char *b)
{
    int i;
    for (i = 0; i < 19 && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 19 && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
}
void app_overload(void) { static uint32_t t; uint32_t n = plat_ms(); if (n - t > 250u) { t = n; ic_shed(); ui.over = 1; } }

/* -------------------------------------------------------------------- input --- */
static int in_scale(int32_t note) { return SCALE[val[P_SCALE]] >> ((note + 120 - val[P_ROOT]) % 12) & 1; }
static int32_t snap(int32_t n)
{
    int d;
    if (!val[P_SNAP]) return n;
    for (d = 0; d < 6; d++) { if (in_scale(n - d)) return n - d; if (in_scale(n + d)) return n + d; }
    return n;
}
static void midi_note(int32_t n, int on) { plat_midi_send((on ? 0x09u | 0x90u << 8 | 100u << 24 : 0x08u | 0x80u << 8) | (uint32_t)n << 16, TO_USB | TO_BLE); }
static void drip(int col)
{
    int i;
    for (i = 0; i < 8; i++) if (!ui.d[i].on) {
        ui.d[i].on = 1; ui.d[i].x = -1.0f; ui.d[i].y = 0.0f; ui.d[i].vy = 0.0f; ui.d[i].col = (uint8_t)col;
        ui.d[i].left = (int8_t)(val[P_DWET] ? val[P_DFB] / 24 : 0);
        return;
    }
}
static void go(int pg) { ui.page = pg; ui.saving = 0; ui.hot = -1; ui.msg_until = 0; }

static void input(void)
{
    uint32_t keys = plat_keys(), btn = plat_buttons(), now = plat_ms(), k, lb = 0, lm = 0;
    static const int8_t BPAGE[NB] = {PG_CHO, PG_SEL, PG_ENV, PG_LFO, PG_EDIT, PG_GLO, PG_HOME, -2, PG_ARP, PG_SEQ, -1, -1, -1, -1};
    int32_t e;
    int stepping;
    follow();
    stepping = ic_stat.q_rec && !ic_stat.q_play;          /* step by step: SELECT moves along the loop */
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            int32_t n = snap(53 + (int32_t)k + 12 * ui.oct);
            ui.knote[k] = (int8_t)n;
            ic_note(n, 1); midi_note(n, 1);
            if (ic_stat.q_rec) dirty = 1;
            if (ui.score < 999990u) ui.score += 10u;
        } else if (!(keys & bit) && (ui.keys & bit)) {
            uint32_t j; int32_t n = ui.knote[k];
            for (j = 0; j < NKEYS; j++) if (j != k && (keys >> j & 1u) && (ui.keys >> j & 1u) && ui.knote[j] == n) break;
            if (j == NKEYS) { ic_note(n, 0); midi_note(n, 0); }     /* (snapped: two keys may share a note) */
        }
    }
    ui.keys = keys;
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit)) continue;
        if (k == B_FX) go(ui.page >= PG_CHO && ui.page < PG_DLY ? ui.page + 1 : PG_CHO);
        else if (k == B_SAVE) {
            if (!ui.saving) { ui.saving = 1; ui.save_slot = cur_slot; ui.msg_until = 0; }
            else {
                ui.saving = 0;
                app_say(slot_save(ui.save_slot) ? "SAVE FAILED" : "SAVED", "");
            }
        } else if (k == B_OCTDN || k == B_OCTUP) {
            int o = clamp(ui.oct + (k == B_OCTUP ? 1 : -1), -2, 2);
            char t[8] = "";
            ui.oct = o;
            if (o > 0) cat(t, "+");
            num(t + (o > 0), o);
            app_say("OCTAVE", t);
        } else if (k == B_PLAY) ic_seq(IC_Q_PLAY, 0);
        else if (k == B_REC) {
            if (!ic_stat.q_play && !ic_stat.q_rec) { go(PG_SEQ); app_say("KEYS OR PLAY", ""); }
            ic_seq(IC_Q_REC, 0);
            ui.rec_at = now; ui.rec_held = 1;
        } else if (BPAGE[k] >= 0) go(BPAGE[k]);
    }
    if (!(btn >> B_REC & 1u)) ui.rec_held = 0;
    else if (ui.rec_held && now - ui.rec_at > 900u) { ui.rec_held = 0; ic_seq(IC_Q_CLEAR, 0); dirty = 1; app_say("LOOP MELTED", ""); }
    ui.btn = btn;
    for (k = 0; k < 4; k++) {
        int p = ui.page * 4 + (int)k;
        if ((e = plat_enc(EN_K1 + (int)k)) == 0) continue;
        {   /* a quick turn covers more ground */
            uint32_t dt = now - ui.t_enc[k];
            int span = PD[p].max - PD[p].min;
            ui.t_enc[k] = now;
            if (span > 40) e *= dt < 25u ? 4 : dt < 50u ? 2 : 1;
        }
        {
            int32_t was = val[p];
            put(p, was + e * PD[p].step);
            if (val[p] != was) {
                if (!is_global(p)) dirty = 1;
                if (ic_stat.q_play == 2 && ic_stat.q_rec && can_record(p)) {
                    if (!taken[p]) { taken[p] = 1; base[p] = was; }
                    ic_rec_knob(p, val[p]);
                } else if (taken[p]) base[p] = val[p];
            }
        }
        ui.hot = p; ui.hot_until = now + 1000u; ui.msg_until = 0;
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (stepping && !ui.saving) ic_seq(IC_Q_MOVE, clamp(e, -60, 60));
        else if (ui.saving) ui.save_slot = (ui.save_slot + (int)e % IC_SLOTS + IC_SLOTS) % IC_SLOTS;
        else {
            if (!ui.load_at) ui.load_slot = cur_slot;
            ui.load_slot = (ui.load_slot + (int)e % IC_SLOTS + IC_SLOTS) % IC_SLOTS;
            ui.load_at = now + 250u; if (!ui.load_at) ui.load_at = 1;
            { char t[20] = ""; num(t, ui.load_slot + 1); cat(t, " "); cat(t, st.s[ui.load_slot].used ? "MY ICE" : FACT[ui.load_slot].name); app_say(t, ""); }
        }
    }
    if (plat_enc(EN_ALGO) != 0 && stepping) { ic_seq(IC_Q_WIPE, 0); dirty = 1; app_say("STEP WIPED", ""); }
    (void)plat_enc(EN_PRESET);
    if (ui.load_at && (int32_t)(now - ui.load_at) >= 0) { ui.load_at = 0; slot_load(ui.load_slot); }
    /* the lights: the page, ARP while it runs, SAVE while something is unsaved; the scale on the keys */
    for (k = 0; k < NB; k++) if (BPAGE[k] == ui.page || (k == B_FX && ui.page >= PG_CHO && ui.page <= PG_DLY)) lb |= 1u << k;
    if (val[P_ARP]) lb |= 1u << B_ARP;
    if (ic_stat.q_play) lb |= 1u << B_PLAY;
    if (ic_stat.q_rec && (ic_stat.q_play == 2 || now / 250u % 2u)) lb |= 1u << B_REC;
    if (dirty || ui.saving) lb |= 1u << B_SAVE;
    if (val[P_LIGHT]) {
        for (k = 0; k < NKEYS; k++) {
            int32_t n = 53 + (int32_t)k;
            if (in_scale(n)) { if ((n - val[P_ROOT]) % 12 == 0) keys |= 1u << k; else lm |= 1u << k; }
        }
    }
    plat_lights(lb | btn, keys, 0x3FFFu, 0, 1);
    plat_lights_mid(0, lm);
}
void app_input_only(void) { input(); }

#include "scene.c"

/* ----------------------------------------------------------------- contract --- */
static void store_open(void)
{
    int n = plat_store_load(OBJ_SCULPT, &st, sizeof st), s, p;
    uint8_t *b = (uint8_t *)&st;
    if (n == (int)(sizeof st - sizeof st.s) + IC_SLOTS * (1 + NP2) && st.magic == STORE_MAGIC2 && st.slot < IC_SLOTS) {
        const uint8_t *old = (const uint8_t *)st.s;       /* the first version's sculptures: spread out, last to first */
        for (s = IC_SLOTS - 1; s >= 0; s--) {
            for (p = P_N - 1; p >= NP2; p--) st.s[s].v[p] = (uint8_t)PD[p].def;
            for (p = NP2 - 1; p >= 0; p--) st.s[s].v[p] = old[s * (1 + NP2) + 1 + p];
            st.s[s].used = old[s * (1 + NP2)];
        }
        st.magic = STORE_MAGIC;
    } else if (n != (int)sizeof st || st.magic != STORE_MAGIC || st.slot >= IC_SLOTS) {
        for (p = 0; p < (int)sizeof st; p++) b[p] = 0;
        st.magic = STORE_MAGIC; st.bright = 80; st.mvol = 60;
    }
    for (s = 0; s < 2; s++) {
        if (plat_store_load(s ? OBJ_LOOPS2 : OBJ_LOOPS1, &sl[s], sizeof sl[s]) == (int)sizeof sl[s] && sl[s].magic == LOOPS_MAGIC) continue;
        sl[s].magic = LOOPS_MAGIC;
        for (p = 0; p < LOOPS_HALF; p++) sl[s].l[p].n = 0;
    }
}
void app_init(void)
{
    int p;
    for (p = 0; p < P_N; p++) { val[p] = PD[p].def; ic_set(p, val[p]); }
    ic_loop_out = midi_note;
    store_open();
    pal_set(80);
    put(P_BRIGHT, st.bright); put(P_METRO, st.metro); put(P_MVOL, st.mvol);
    slot_load(st.slot);
    pal_set(val[P_BRIGHT]);
    ic_init();
}
static void midi_in(void)                                 /* audio interrupt */
{
    uint32_t pkt; int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t s = pkt >> 8 & 0xF0u, d1 = pkt >> 16 & 0x7Fu, d2 = pkt >> 24 & 0x7Fu;
        if (s == 0x90u && d2) ic_note_isr((int32_t)d1, 1);
        else if (s == 0x80u || s == 0x90u) ic_note_isr((int32_t)d1, 0);
        else if (s == 0xB0u && (d1 == 120u || d1 == 123u)) ic_all_off();
    }
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    midi_in();
    ic_render(lr, n, (float)master_q12 * (1.0f / 4096.0f));
}
void app_panic(void) { ic_silence(); }
void app_redraw(void) { int i; for (i = 0; i < (SCW / 8) * (SCH / 8); i++) tile_h[i] = 0; }
void app_ui_init(void)
{
    ui.page = PG_HOME; ui.hot = -1; ui.ready = 1;
    app_redraw();
    draw_scene(plat_ms()); present();
}
void app_frame(void)
{
    uint32_t now = plat_ms();
    input();
    ic_wave_poll();
    if (now - ui.t_draw < IC_FPS_MS) return;
    ui.t_draw = now;
    draw_scene(now);
    present();
}
int app_expect(const char *what, int *got)
{
    int i = 0;
    if (what[0] == 'p' && what[1] >= '0' && what[1] <= '9') { for (what++; *what; what++) i = i * 10 + *what - '0'; if (i < P_N) { *got = (int)val[i]; return 1; } return 0; }
    if (what[0] == 'v') { *got = (int)ic_stat.voices; return 1; }
    if (what[0] == 'd') { *got = dirty; return 1; }
    if (what[0] == 'q') {                                 /* the looper: qplay, qrec, qstep, qn (events), qhits */
        *got = what[1] == 'p' ? (int)ic_stat.q_play : what[1] == 'r' ? (int)ic_stat.q_rec : what[1] == 's' ? (int)ic_stat.q_step
             : what[1] == 'n' ? ic_loop_now()->n : (int)ic_stat.q_hits;
        return 1;
    }
    if (what[0] == 's' && what[1] == 'l') { *got = cur_slot; return 1; }
    if (what[0] == 't') { *got = (int)tiles_sent; return 1; }
    if (what[0] == 'p') { *got = ui.page; return 1; }
    return 0;
}
#undef SCW
#undef SCH
#undef FV
#undef SC
#undef EV
#undef STAYS
#undef G3
