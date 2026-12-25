/* SPDX-License-Identifier: MPL-2.0 */
/* The pictures. Everything is drawn from the parameters, so the screen always shows what sounds. */
#define FV(p) ((float)val[p])
static float clampf_(float v, float hi) { return v < 0.0f ? 0.0f : v > hi ? hi : v; }
static float EV(int p)                                     /* the knob with the LFO on top, as it sounds */
{
    float v = FV(p), l = ic_stat.lfo;
    int t = (int)val[P_LTGT];
    if (p == P_SHAPE && t == 0) return clampf_(v + l * 45.0f, 90.0f);
    if (p == P_FILTER && t == 1) return clampf_(v + l * 47.0f, 100.0f);
    if (p == P_FM && t == 2) return clampf_(v + l * 50.0f, 100.0f);
    return v;
}

/* ------------------------------------------------------------ the icicle --- */
static struct { int cx, top, len; float half, a_top; int hp; } ice;    /* where it stands now */
static int hash2(int a, int b) { uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u; h = (h ^ h >> 13) * 1274126177u; return (int)(h >> 16 & 0x7FFFu); }

static float ice_half(float t, float half, float full)     /* half the width, t of the way down (0 top .. 1 tip) */
{
    float taper = fm_sqrtf(1.0f - t) * (0.35f + 0.65f * (1.0f - t)), h, w, m;
    m = EV(P_SHAPE) * 0.1f; if (m > 1.0f) m = 1.0f;         /* CLASSIC is a plain cone */
    { float fo = FV(P_FOLD) * 0.03f; if (fo > 1.0f) fo = 1.0f; if (fo > m) m = fo; }
    h = half * taper;
    w = ic_contour(t * full * 4.0f, FV(P_FOLD) * 0.01f);
    if (w > 1.3f) w = 1.3f;
    if (w < -1.3f) w = -1.3f;
    h += w * m * (0.30f * h + 1.3f * (h < 2.0f ? h * 0.5f : 1.0f));
    return h < 0.4f ? 0.4f : h;
}
static int ice_seen(int x, int y)                          /* the high-pass wipes it from the top, in a chequer */
{
    int e;
    if (!ice.hp) return 1;
    e = ice.hp - y;                                        /* rows above the edge */
    return e <= 0 ? 1 : e >= 12 ? 0 : dith(x, y, 16 - e * 4 / 3);
}
static void icicle_draw(int cx, int top, int len, float half, float full, int ghost, float wob)
{
    int y;
    float fm = EV(P_FM) * 0.01f, fold = FV(P_FOLD) * 0.01f, ratio = val[P_RATIO] == 0 ? 0.5f : val[P_RATIO] == 1 ? 1.0f : val[P_RATIO] == 2 ? 2.0f : val[P_RATIO] == 3 ? 3.5f : 7.0f;
    float prev = 0.0f;
    for (y = 0; y < len; y++) {
        float t = (float)y / (float)len, h = ice_half(t, half, full), sx = wob * t * t;
        int hw = (int)(h + 0.5f), x, yy = top + y, x0 = cx + (int)(sx + (sx < 0 ? -0.5f : 0.5f)), up = h > prev;
        float st = fm > 0.02f ? fm_sin_turns(t * full * (3.0f + 4.0f * ratio)) : -2.0f;
        prev = h;
        for (x = -hw; x <= hw; x++) {
            int c;
            if (ghost) {
                int edge = x == -hw || x == hw;
                if (!dith(x0 + x, yy, ghost + (edge ? 3 : -2))) continue;
                c = edge ? (val[P_CMIX] > 66 ? ICE1 : val[P_CMIX] > 33 ? ICE2 : BLUE) : BLUE;
                if (ice_seen(x0 + x, yy)) pset(x0 + x, yy, c);
                continue;
            }
            if (!ice_seen(x0 + x, yy)) continue;
            if (hw == 0) c = ICE1;
            else if (x == -hw) c = ICE1;
            else if (x == hw) c = BLUE;
            else {
                int u = (x + hw) * 8 / (2 * hw);
                c = u < 2 ? WHITE : u < 4 ? ICE1 : u < 6 ? ICE2 : BLUE;
                if (fold > 0.05f && !up && c != WHITE) c = c == ICE1 ? ICE2 : c == ICE2 ? BLUE : DUSK;    /* cracked facets */
                if (st > 1.15f - fm * 1.1f && u >= 2) c = c == BLUE || c == DUSK ? BLUE : CYAN;          /* FM: bands in the ice */
            }
            pset(x0 + x, yy, c);
        }
    }
}
static void sprouts_draw(uint32_t now)
{
    static const float AT[4] = {0.20f, 0.36f, 0.52f, 0.66f};
    int i, n = (int)val[P_SPROUT], sc = (int)val[P_SCATTER], th = 2 + (int)val[P_GSIZE] / 40;
    for (i = 0; i < n; i++) {
        int dir = i & 1 ? 1 : -1, k, L = 15 + (hash2(i, 7) % 9 - 4) * sc / 60;
        float t = AT[i] + (float)(hash2(i, 3) % 100 - 50) * 0.0010f * (float)sc * 0.01f, h = ice_half(t, ice.half, 1.0f);
        float x = (float)ice.cx + (float)dir * (h - 1.0f), y = (float)ice.top + t * (float)ice.len;
        float dy = 0.42f + (float)(hash2(i, 5) % 100 - 50) * 0.006f * (float)sc * 0.01f;
        for (k = 0; k < L; k++) {
            int j, w = (th * (L - k) + L / 2) / L + 1;
            for (j = 0; j < w; j++) if (ice_seen((int)x, (int)y + j)) pset((int)x, (int)y + j, j == 0 ? ICE1 : j == w - 1 && w > 1 ? BLUE : ICE2);
            x += (float)dir * (1.0f - 0.55f * (float)k / (float)L);
            y += dy + 0.9f * (float)k / (float)L;
        }
        if (ic_stat.voices && sc > 5) {                    /* grains flying: sparks around the tips */
            int s, f = (int)(now / 90u);
            for (s = 0; s < 1 + sc / 34; s++) {
                int r = hash2(f + s * 31, i * 17);
                pset((int)x + r % (5 + sc / 8) - (2 + sc / 16), (int)y + (r >> 5) % (5 + sc / 8) - (2 + sc / 16), s & 1 ? CYAN : WHITE);
            }
        }
    }
}

/* -------------------------------------------------------- the rooms behind --- */
static int bg_d;
static void bp(int x, int y, int c) { if (dith(x, y, bg_d)) pset(x, y, c); }
static void brect(int x, int y, int w, int h, int c) { int i, j; for (j = 0; j < h; j++) for (i = 0; i < w; i++) bp(x + i, y + j, c); }
static void room_draw(int floor)
{
    int i, j, x, y;
    int kind = (int)val[P_RTYPE];
    if (!val[P_RWET]) return;
    bg_d = 4 * (1 + ((int)val[P_RWET] - 1) / 25);          /* four steps out of the dark */
    if (kind == 0) {                                       /* a small room */
        brect(0, 5, SCW, floor - 5, NAVY);
        for (y = 9; y < floor - 14; y += 8) for (x = (y / 8 & 1) * 8; x < SCW; x += 16) { brect(x, y, 1, 4, DUSK); }
        brect(8, 26, 26, 30, DUSK); brect(10, 28, 22, 26, BLK); brect(20, 28, 2, 26, DUSK); brect(10, 40, 22, 2, DUSK);     /* window */
        for (j = -4; j <= 4; j++) for (i = -4; i <= 4; i++) if (i * i + j * j < 17) bp(27 + i, 34 + j, YEL);               /* the moon in it */
        for (j = -4; j <= 4; j++) for (i = -4; i <= 4; i++) if (i * i + j * j < 14) bp(25 + i, 33 + j, BLK);
        brect(88, floor - 44, 22, 44, BRN); brect(90, floor - 42, 18, 18, NAVY); brect(90, floor - 21, 18, 18, NAVY); brect(105, floor - 23, 2, 2, YEL);   /* door */
        brect(10, floor - 16, 28, 2, BRN); brect(12, floor - 14, 2, 14, BRN); brect(34, floor - 14, 2, 14, BRN);           /* table and lamp */
        brect(22, floor - 24, 2, 8, SLATE); brect(18, floor - 29, 10, 6, ORG);
    } else if (kind == 1) {                                /* a great hall */
        brect(0, 5, SCW, floor - 5, NAVY);
        for (i = 0; i < 4; i++) {
            static const int CX[4] = {2, 26, 84, 108}, CW[4] = {11, 8, 8, 11};
            brect(CX[i], 24, CW[i], floor - 24, DUSK); brect(CX[i] + 1, 24, 2, floor - 24, BLUE);
            brect(CX[i] - 2, 21, CW[i] + 4, 3, BLUE); brect(CX[i] - 2, floor - 3, CW[i] + 4, 3, BLUE);
        }
        for (i = 0; i < 2; i++) {                          /* arches */
            int c = i ? 99 : 19, r;
            for (x = -9; x <= 9; x++) { r = (int)fm_sqrtf((float)(90 - x * x)); for (y = 0; y < r; y++) bp(c + x, 48 - y, BLK); brect(c + x, 48, 1, floor - 48, x > -7 && x < 8 ? BLK : NAVY); bp(c + x, 48 - r, ICE2); }
        }
        for (j = -13; j <= 13; j++) for (i = -13; i <= 13; i++) {     /* the rose window */
            int d = i * i + j * j;
            if (d < 170) bp(60 + i, 26 + j, d > 140 || i == 0 || j == 0 || i == j || i == -j ? DUSK : d > 60 ? VIO : (i + j) & 4 ? RED : YEL);
        }
        for (y = floor - 12; y < floor; y++) for (x = 0; x < SCW; x++) { int k = (x - 60) * 12 / (y - floor + 20); if (((k + 600) / 12 + (y > floor - 7)) & 1) bp(x, y, DUSK); else bp(x, y, BLK); }
    } else {                                               /* a cave */
        for (x = 0; x < SCW; x++) {
            int a = x < 60 ? x : 119 - x, up, dn;
            up = 8 + 26 * (60 - a) * (60 - a) / 3600 + hash2(x / 5, 1) % 7 + hash2(x / 2, 2) % 3;
            if (x % 17 < 7) up += (3 - (x % 17 > 3 ? x % 17 - 3 : 3 - x % 17)) * (3 + hash2(x / 17, 9) % 5);      /* stalactites */
            dn = 5 + 30 * (60 - a) * (60 - a) / 3600 + hash2(x / 4, 4) % 6;
            for (y = 5; y < floor; y++) {
                if (y < up || y > floor - dn) bp(x, y, y == up - 1 || y == floor - dn + 1 ? BLUE : hash2(x / 3, y / 2) % 7 == 0 ? DUSK : NAVY);
                else if (a < 14 - (y > 30 && y < 80 ? hash2(y / 4, 6) % 6 : 0)) bp(x, y, NAVY);
            }
        }
        for (i = 0; i < 3; i++) {                          /* crystals */
            static const int KX[3] = {20, 95, 104}, KH[3] = {15, 19, 11};
            for (j = 0; j < KH[i]; j++) { int w = j < 4 ? j / 2 : 2; for (x = -w; x <= w; x++) bp(KX[i] + x + (i == 1 ? j / 6 : -j / 7), floor - 8 - KH[i] + j, x < 0 ? CYAN : VIO); }
        }
    }
}
static void glints(uint32_t now)                           /* echoes on the walls: as long as the tail, sharp or blurred */
{
    static const uint8_t GP[6][2] = {{14, 20}, {100, 32}, {40, 70}, {82, 60}, {104, 74}, {22, 48}};
    float dur = ic_map_time(val[P_RDECAY], 0.2f, 8.0f) * 700.0f, age = (float)(now - ui.glint_t);
    int i, s, x, y;
    if (!val[P_RWET] || !ui.glint_t || age >= dur) return;
    s = 4 - (int)(age * 4.0f / dur);                       /* 4 .. 1 */
    for (i = 0; i < 6; i++) {
        int gx = GP[i][0], gy = GP[i][1], b = 1 + (int)val[P_RDIFF] / 30;
        if (age < (float)i * 40.0f) continue;
        if (val[P_RDIFF] < 34) { pset(gx, gy, WHITE); if (s > 1) for (x = 1; x < s; x++) { pset(gx - x, gy, ICE1); pset(gx + x, gy, ICE1); pset(gx, gy - x, ICE1); pset(gx, gy + x, ICE1); } }
        else for (y = -b - 1; y <= b + 1; y++) for (x = -b - 1; x <= b + 1; x++) if (x * x + y * y <= (b + 1) * (b + 1) && dith(gx + x, gy + y, s * 3)) pset(gx + x, gy + y, ICE2);
    }
}

/* --------------------------------------------------------------- the stage --- */
static const char *const PENG[12] = {
    "...KKKKK...", "..KKKKKKK..", "..KWWKWWK..", "..KWKWKWK..", "..KWWOWWK..", "..RRRRRRR..",
    ".KKWWWRWKK.", "KKWWWWRWWKK", "KKWWWWWWWKK", "..WWWWWWW..", "...WWWWW...", "..OOO.OOO.."};
static const char *const PENG_SING[12] = {
    "...KKKKK...", "..KKKKKKK..", "..KWWKWWK..", "..KWKWKWK..", "..KWOOOWK..", "..RROOORR..",
    "KKKWWWRWKKK", "K.WWWWRWW.K", "..WWWWWWW..", "..WWWWWWW..", "...WWWWW...", "..OOO.OOO.."};
static void ceiling(int y0)
{
    int x;
    for (x = 0; x < SCW; x++) {
        int d = hash2(x / 3, 11) % 3;
        pset(x, y0, x % 12 == 0 ? BLUE : ICE2); pset(x, y0 + 1, x % 12 == 0 ? BLUE : ICE2); pset(x, y0 + 2, BLUE);
        pset(x, y0 + 3, WHITE);
        if (d) pset(x, y0 + 4, d == 2 ? WHITE : ICE1);
        if (hash2(x / 2, 12) % 5 == 0) pset(x, y0 + 5, ICE1);
    }
}
static void ground(int y0)
{
    int x, y;
    for (x = 0; x < SCW; x++) {
        int d = hash2(x / 7, 21) % 2;
        for (y = y0 - d; y < SCH; y++) pset(x, y, y < y0 + 2 ? WHITE : (x + (y & 4) * 2) % 16 == 0 || y == y0 + 2 ? BLUE : ICE2);
    }
}
static void drops(int floor)
{
    static const uint8_t DC[5] = {WHITE, ICE1, ICE2, BLUE, DUSK};
    int i, k;
    for (i = 0; i < 8; i++) {
        drop_t *d = &ui.d[i];
        if (!d->on) continue;
        if (d->x < 0.0f) { d->x = (float)ice.cx; d->y = (float)(ice.top + ice.len); }
        d->vy += 0.42f; d->y += d->vy;
        if (d->y >= (float)(floor - 1)) {
            d->y = (float)(floor - 1);
            if (d->left > 0) { d->left--; d->vy = -d->vy * 0.62f; d->x += hash2(i, (int)ui.s_ticks) & 1 ? 3.0f : -3.0f; }
            else {
                for (k = -3; k <= 3; k += 2) pset((int)d->x + k, floor - 2 - (k == 1 || k == -1), DC[d->col]);
                d->on = 0;
                continue;
            }
        }
        k = DC[d->col];
        pset((int)d->x, (int)d->y - 2, k); rect((int)d->x - 1, (int)d->y - 1, 3, 2, k);
    }
}
static void stage(uint32_t now, int top, int floor)
{
    float v = EV(P_FILTER), frac = 1.0f, wob = 0.0f, hz, q;
    int side = ic_dj_side(v, &hz, &q), full = floor + 3 - top, peng;
    uint32_t dt = now - ui.wob_t, hop = now - ui.hop_t;
    room_draw(floor);
    glints(now);
    ceiling(top - 5);
    ground(floor);
    if (side < 0) frac = 0.10f + 0.90f * v / 47.0f;
    ice.cx = 60; ice.top = top; ice.len = (int)((float)full * frac);
    ice.half = (8.0f + 0.22f * EV(P_FM)) * 0.6f;            /* 8 .. 30 % of the screen */
    ice.hp = side > 0 ? top + (int)((float)full * (v - 53.0f) / 47.0f * 0.74f) + 4 : 0;
    if (ui.wob_t && dt < 360u) wob = 2.6f * fm_sin_turns((float)dt * 0.0085f) * (1.0f - (float)dt / 360.0f);
    if (val[P_LTGT] == 3) wob += 9.0f * ic_stat.lfo;        /* the LFO on the pitch: it sways */
    if (val[P_DETUNE]) {
        float hzr = ic_map_time(val[P_CRATE], 0.1f, 5.0f);
        int off = 14 + (int)(FV(P_CWIDTH) * 0.20f + ice.half), g = 4 + (int)val[P_DETUNE] * 12 / 30;
        int sw;
        g = (g + 3) / 4 * 4; if (g > 16) g = 16;
        ui.sway += hzr * 0.033f; ui.sway -= fm_floorf(ui.sway);
        sw = ic_stat.voices || ui.page == PG_CHO ? (int)(3.0f * fm_sin_turns(ui.sway) + 3.5f) - 3 : 0;
        icicle_draw(60 - off + sw, top, ice.len, ice.half, frac, g, wob);
        icicle_draw(60 + off + sw, top, ice.len, ice.half, frac, g, wob);
    }
    icicle_draw(60, top, ice.len, ice.half, frac, 0, wob);
    if (val[P_SPROUT]) sprouts_draw(now);
    drops(floor);
    peng = floor - 12 - (ui.hop_t && hop < 240u ? (int)(5.0f * (1.0f - (float)((int)hop - 120) * (float)((int)hop - 120) / 14400.0f)) : 0);
    sprite(9, peng, ic_stat.voices ? PENG_SING : PENG, 12, 0);
}
static void knob_panel(void)
{
    int k, p0 = ui.page * 4;
    char b[20];
    rect(0, 92, SCW, 28, BLK); hline(0, SCW - 1, 92, DUSK);
    for (k = 0; k < 4; k++) {
        int p = p0 + k, x = 1 + k * 30, hot = ui.hot == p && (int32_t)(ui.hot_until - plat_ms()) > 0;
        int w = (int)((val[p] - PD[p].min) * 26 / (PD[p].max - PD[p].min));
        if (k) { int j; for (j = 96; j < 117; j++) pset(k * 30 - 1, j, NAVY); }
        txs(x + 1, 96, PD[p].sht, hot ? YEL : SLATE);
        val_text(p, b, 1);
        txs(x + 1, 104, b, p == P_DTIME && ic_stat.dly_div != val[P_DTIME] ? SLATE : WHITE);     /* grey: too long at this tempo */
        rect(x + 1, 113, 26, 3, NAVY);
        rect(x + 1, 113, w, 3, hot ? YEL : ICE2);
        if (p == P_FILTER) pset(x + 14, 112, WHITE);
    }
}
static void title(uint32_t now)
{
    char b[24];
    int msg = (int32_t)(ui.msg_until - now) > 0, hot = ui.hot >= 0 && (int32_t)(ui.hot_until - now) > 0;
    if (ui.page == PG_HOME && !msg && !hot) return;
    rect(0, 0, SCW, 11, BLK); hline(0, SCW - 1, 10, DUSK);
    if (msg) { txt(3, 2, ui.msg[0], YEL); txt(SCW - 3 - txt_w(ui.msg[1]), 2, ui.msg[1], WHITE); }
    else if (hot) {
        val_text(ui.hot, b, 0);
        if (txt_w(b) + txt_w(PD[ui.hot].name) > 110) txs(3, 3, PD[ui.hot].name, YEL); else txt(3, 2, PD[ui.hot].name, YEL);
        txt(SCW - 3 - txt_w(b), 2, b, WHITE);
    } else {
        txt(3, 2, PG_NAME[ui.page], ICE1);
        if (ui.page >= PG_CHO && ui.page <= PG_DLY) { int i; for (i = 0; i < 3; i++) rect(98 + i * 7, 3, 4, 4, ui.page - PG_CHO == i ? YEL : DUSK); }
    }
}
static void hud(void)                                      /* the arcade's corners, HOME only */
{
    char b[12], n[8];
    int i, l;
    txs(3, 13, "1UP", RED);
    num(n, (int32_t)ui.score); l = 0; while (n[l]) l++;
    b[0] = 0; for (i = l; i < 6; i++) cat(b, "0");
    cat(b, n); txs(3, 20, b, WHITE);
    b[0] = 0; cat(b, "ICE "); num(n, cur_slot + 1); cat(b, n); if (dirty) cat(b, "+");
    txs(SCW - 3 - txs_w(b), 13, b, YEL);
    if (val[P_ARP]) txs(SCW - 14, 20, "ARP", GRN);
    if (ic_stat.q_play || ic_stat.q_rec) {                 /* the looper at work */
        rect(3, 28, 3, 3, ic_stat.q_rec ? RED : GRN); txs(8, 27, ic_stat.q_play == 1 ? "READY" : ic_stat.q_rec ? "REC" : "LOOP", ic_stat.q_rec ? RED : GRN);
    }
    if (ui.oct) { b[0] = 0; cat(b, ui.oct > 0 ? "OCT+" : "OCT"); num(n, ui.oct); cat(b, n); txs(SCW - 3 - txs_w(b), 27, b, SLATE); }
}

/* ------------------------------------------------------ pages of their own --- */
static void pg_scale(void)
{
    static const int8_t BL[11] = {0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14};     /* the white key left of each black one */
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    const char *r = NOTE_N[val[P_ROOT]], *s = SCALE_N[val[P_SCALE]];
    int i, w = r[1] ? 33 : 15;
    txt_big(60 - w / 2, 16, r, 3, YEL);
    txt(60 - txt_w(s) / 2, 42, s, WHITE);
    for (i = 0; i < 27; i++) {
        int black = i >= 16, k = black ? BK[i - 16] : WK[i], x = black ? 4 + BL[i - 16] * 7 + 4 : 4 + i * 7, y = black ? 56 : 70, n = 53 + k;
        int on = in_scale(n), root = (n - val[P_ROOT] + 120) % 12 == 0, held = ui.keys >> k & 1;
        rect(x, y, 6, 12, held ? WHITE : NAVY); frame(x, y, 6, 12, held ? WHITE : DUSK);
        pset(x, y, BLK); pset(x + 5, y, BLK); pset(x, y + 11, BLK); pset(x + 5, y + 11, BLK);
        if (on) rect(x + 2, y + 3, 2, 6, root ? YEL : val[P_LIGHT] ? ICE1 : BLUE);
    }
    if (val[P_SNAP]) { frame(104, 18, 6, 7, YEL); rect(102, 23, 10, 8, YEL); rect(106, 25, 2, 4, BLK); }
}
static void pg_env(void)
{
    int a = 2 + (int)val[P_ATT] * 28 / 100, d = 2 + (int)val[P_DEC] * 28 / 100, r = 2 + (int)val[P_REL] * 28 / 100, x, py = 86;
    float s = FV(P_SUS) * 0.01f;
    for (x = 0; x < 112; x++) {
        float h; int y, j;
        if (x < a) h = (float)x / (float)a;
        else if (x < a + d) h = s + (1.0f - s) * fm_exp2f(-6.0f * (float)(x - a) / (float)d);
        else if (x < a + d + 20) h = s;
        else if (x < a + d + 20 + r) h = s * fm_exp2f(-6.0f * (float)(x - a - d - 20) / (float)r);
        else h = 0.0f;
        y = 86 - (int)(h * 66.0f);
        for (j = y + 1; j < 87; j++) if (dith(x, j, 16 - (j - y) / 4)) pset(4 + x, j, j - y < 8 ? BLUE : DUSK);
        line(4 + (x ? x - 1 : 0), x ? py : y, 4 + x, y, ICE1);
        if (py < 86 || y < 86) { pset(4 + x, y - 1, WHITE); }
        py = y;
    }
    hline(4, 115, 87, SLATE);
    { static const char *const L[4] = {"A", "D", "S", "R"}; int xs[4]; int i; xs[0] = a / 2; xs[1] = a + d / 2; xs[2] = a + d + 10; xs[3] = a + d + 20 + r / 2;
      for (i = 0; i < 4; i++) txs(3 + xs[i], 14, L[i], ui.hot == P_ATT + i && (int32_t)(ui.hot_until - plat_ms()) > 0 ? YEL : SLATE); }
}
static void pg_global(uint32_t now)
{
    char b[8];
    int i, w, hit = val[P_METRO] && now - ui.beat_t < 110u, beat = (int)(ic_stat.beat & 3u);
    num(b, val[P_BPM]); w = val[P_BPM] > 99 ? 69 : 45;
    txt_big(48 - w / 2, 16, b, 4, WHITE); txs(48 + w / 2 + 6, 39, "BPM", ICE2);
    for (i = 0; i < 4; i++) rect(12 + i * 12, 50, 8, 4, val[P_METRO] && i == beat ? (i ? ICE1 : YEL) : NAVY);
    b[0] = 0; num(b, (int32_t)plat_cpu_pct()); cat(b, "%");   /* the real load of the sound, on the FM-1 */
    txs(SCW - 3 - txs_w(b), 60, b, ui.over ? RED : ICE1); txs(SCW - 14, 52, "CPU", SLATE);
    hline(0, SCW - 1, 90, ICE2); hline(0, SCW - 1, 91, BLUE);
    sprite(50, 78, PENG, 12, 0);                           /* the metronome chips the ice in time */
    for (i = 0; i < 20; i++) { int h = 15 + hash2(i / 3, 40) % 5; rect(74 + i, 90 - h, 1, h, i < 2 ? ICE1 : i < 9 ? ICE2 : BLUE); pset(74 + i, 90 - h, WHITE); }
    if (hit) {
        line(60, 85, 70, 81, BRN); line(68, 77, 73, 85, SLATE); pset(74, 85, WHITE);
        pset(71, 74, WHITE); pset(74, 71, ICE1); pset(69, 72, ICE1); pset(77, 73, WHITE);
    } else { line(60, 85, 64, 74, BRN); line(60, 73, 69, 76, SLATE); }
}
static void pg_arp(uint32_t now)
{
    char b[12] = "";
    int i, n = (int)ic_stat.arp_note, m = (int)val[P_AMODE], c = val[P_ARP] ? YEL : DUSK;
    rect(6, 17, 30, 13, val[P_ARP] ? GRN : NAVY); txt(val[P_ARP] ? 15 : 11, 20, val[P_ARP] ? "ON" : "OFF", val[P_ARP] ? BLK : SLATE);
    /* the order, as an arrow */
    if (m == 0 || m == 2) { for (i = 0; i < 6; i++) hline(16 - i, 16 + i, 38 + i, c); rect(14, 44, 5, m == 2 ? 6 : 14, c); }
    if (m == 1 || m == 2) { for (i = 0; i < 6; i++) hline(16 - i, 16 + i, 61 - i, c); rect(14, m == 2 ? 49 : 42, 5, m == 2 ? 7 : 14, c); }
    if (m == 3) txt_big(9, 40, "?", 3, c);
    if (m == 4) { rect(10, 40, 4, 4, c); rect(18, 46, 4, 4, c); rect(10, 52, 4, 4, c); rect(18, 58, 4, 4, c); }
    txs(6, 68, MODE_N[m], WHITE); txs(6, 78, DIV_N[val[P_ARATE]], ICE1);
    for (i = 0; i < val[P_AOCT]; i++) {                    /* a stair an octave, the note hops along them */
        int x = 44 + i * 18, h = 14 + i * 13;
        rect(x, 90 - h, 18, h, DUSK); rect(x, 90 - h, 18, 2, WHITE); rect(x, 92 - h, 18, 1, ICE2);
        for (int j = 96 - h; j < 90; j += 6) hline(x, x + 17, j, NAVY);
    }
    i = (int)(ic_stat.arp_steps % (uint32_t)val[P_AOCT]);
    if (n >= 0) { cat(b, NOTE_N[n % 12]); num(b + (NOTE_N[n % 12][1] ? 2 : 1), n / 12 - 1); txt(44, 18, b, YEL); }
    sprite(47 + i * 18, 90 - 14 - i * 13 - 12 - (n >= 0 && now - ui.hop_t < 90u ? 3 : 0), n >= 0 ? PENG_SING : PENG, 12, 0);
}

static void lfo_scope(void)                                 /* the wave and where it is, in the corner of its page */
{
    int x, w = (int)val[P_LWAVE], on = val[P_LDEPTH] != 0, py = 0;
    float d = on ? 0.25f + 0.0075f * FV(P_LDEPTH) : 0.25f, ph = ic_stat.lfo_ph;
    rect(82, 20, 35, 23, BLK); frame(82, 20, 35, 23, DUSK);
    for (x = 0; x < 31; x++) {
        float p = (float)x / 31.0f, y = w == 0 ? fm_sin_turns(p < 0.5f ? p : p - 1.0f) : w == 1 ? (p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f)
            : w == 2 ? (p < 0.5f ? 1.0f : -1.0f) : (float)(hash2(x / 6, 77) % 200 - 100) * 0.01f;
        int yy = 31 - (int)(y * d * 9.0f);
        line(84 + (x ? x - 1 : 0), x ? py : yy, 84 + x, yy, on ? ICE2 : DUSK);
        py = yy;
    }
    if (on) {
        float dp = FV(P_LDEPTH) * 0.01f, y = clampf_(ic_stat.lfo / dp + 1.0f, 2.0f) - 1.0f;
        rect(83 + (int)(ph * 31.0f), 30 - (int)(y * d * 9.0f), 3, 3, YEL);
    }
}
static int drop_y(int note) { int y = 66 - (note - 29) * 5 / 8; return y < 20 ? 20 : y > 72 ? 72 : y; }     /* higher notes hang higher */
static void pg_seq(uint32_t now)                           /* the loop as drops on their threads; the penguin eats them as they sound */
{
    const ic_loop_t *l = ic_loop_now();
    int len = 8 << val[P_QLEN], play = (int)ic_stat.q_play, rec = (int)ic_stat.q_rec, step = (int)ic_stat.q_step;
    int at = play == 1 ? 0 : step, pg = at / 16, i, n = l->n > IC_EV ? IC_EV : l->n, notes = 0, hit = 0, hy = 76, x;
    ceiling(11); ground(88);
    for (i = 0; i < 16; i++) if (pg * 16 + i < len) rect(5 + i * 7, 86, (i & 3) ? 3 : 5, 1, (i & 3) ? DUSK : ICE2);
    if (rec && !play && now / 200u % 2u) { x = 4 + (at & 15) * 7; for (i = 18; i < 86; i += 2) { pset(x - 1, i, YEL); pset(x + 5, i, YEL); } }
    for (i = 0; i < n; i++) {
        ic_ev_t e = l->e[i];
        int s = e.at & 63, eaten, y, w;
        if (e.at & 0x80) { if (s / 16 == pg && s < len) rect(6 + (s & 15) * 7, 84, 3, 1, VIO); continue; }     /* a knob's move */
        if (s >= len) continue;
        notes++;
        if (s / 16 != pg) continue;
        x = 6 + (s & 15) * 7; y = drop_y(e.a); eaten = play == 2 && s <= at;
        if (s == at && play == 2) { hit = 1; if (y < hy) hy = y; }
        if (eaten) { pset(x + 1, y + 1, DUSK); continue; }
        for (w = 17; w < y; w += 3) pset(x + 1, w, DUSK);
        w = rec ? RED : ICE1;
        pset(x + 1, y - 1, w); rect(x, y, 3, 2, w); pset(x + 1, y + 2, rec ? RED : ICE2); pset(x, y, WHITE);
    }
    for (i = 0; i < len / 16 && len > 16; i++) rect(SCW - 3 - (len / 16 - i) * 6, 18, 4, 3, i == pg ? YEL : DUSK);      /* which bar */
    x = 1 + (at & 15) * 7;
    if (x > SCW - 12) x = SCW - 12;
    if (play == 1) {
        char b[4]; num(b, step); txt_big(50, 34, b, 5, RED);
        sprite(1, 76, PENG, 12, 0);
    } else if (play == 2) {                                /* a leap to each drop */
        uint32_t dt = now - ui.eat_t;
        int y = 76;
        if (hit && dt < 200u) y = hy - 4 + (int)((76 - hy) * (int)dt / 220);
        sprite(x, y > 76 ? 76 : y < 16 ? 16 : y, hit ? PENG_SING : PENG, 12, 0);
    } else sprite(x, 76, PENG, 12, 0);
    if (!notes && play != 1) {
        if (rec) { txs(60 - txs_w("PLAY KEYS: STEP BY STEP") / 2, 36, "PLAY KEYS: STEP BY STEP", WHITE); txs(60 - txs_w("PLAY: LIVE   SELECT: MOVE") / 2, 46, "PLAY: LIVE   SELECT: MOVE", SLATE); }
        else txs(60 - txs_w("PRESS REC") / 2, 40, "PRESS REC", ICE1);
    }
}

static void draw_scene(uint32_t now)
{
    uint32_t i, n;
    int col = (int)val[P_DFILT] / 21;
    /* what happened in the sound since the last picture */
    n = ic_stat.notes;
    if (n != ui.s_notes) {
        ui.s_notes = n; ui.wob_t = ui.hop_t = ui.glint_t = now ? now : 1u;
        if (!val[P_DWET]) drip(0);
    }
    n = ic_stat.dly_ticks;
    if (n != ui.s_ticks) {
        ui.s_ticks = n;
        if (val[P_DWET] && (ic_stat.level > 0.004f || ui.page == PG_DLY) && (int)(n * 37u % 100u) < 25 + (int)val[P_DWET]) drip(col > 4 ? 4 : col);
    }
    n = ic_stat.q_hits;
    if (n != ui.s_hits) { if (ui.score < 999990u) ui.score += 10u * (n - ui.s_hits); ui.s_hits = n; ui.eat_t = now; }
    n = ic_stat.q_full;
    if (n != ui.s_full) { ui.s_full = n; app_say("LOOP FULL", ""); }
    n = ic_stat.beat;
    if (n != ui.s_beat) { ui.s_beat = n; ui.beat_t = now; }
    for (i = 0; i < SCW * SCH; i++) px[i] = BLK;
    switch (ui.page) {
    case PG_SEL: pg_scale(); break;
    case PG_ENV: pg_env(); break;
    case PG_GLO: pg_global(now); break;
    case PG_ARP: pg_arp(now); break;
    case PG_SEQ: pg_seq(now); break;
    case PG_LFO: stage(now, 15, 88); lfo_scope(); break;
    case PG_HOME: stage(now, 5, 115); hud(); break;
    default: stage(now, 15, 88); break;
    }
    if (ui.page != PG_HOME) knob_panel();
    title(now);
    if (ui.saving) {
        char b[20] = "";
        const char *nm = st.s[ui.save_slot].used ? "MY ICE" : "FREE";
        rect(8, 34, 104, 46, NAVY); frame(8, 34, 104, 46, ICE1); frame(10, 36, 100, 42, BLUE);
        txt(60 - txt_w("SAVE TO") / 2, 41, "SAVE TO", ICE1);
        num(b, ui.save_slot + 1); cat(b, " "); cat(b, nm); txt(60 - txt_w(b) / 2, 53, b, YEL);
        txs(60 - txs_w("SAVE: OK  HOME: NO") / 2, 68, "SAVE: OK  HOME: NO", SLATE);
    }
}
