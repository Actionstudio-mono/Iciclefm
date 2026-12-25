/* SPDX-License-Identifier: MPL-2.0 */
/* Pixels. The picture is 120 x 120 fat pixels (2 x 2 on the FM-1's 240 x 240) of 16 colours, drawn whole into RAM;
 * then only the 8 x 8 tiles that changed go to the panel, whose bus needs 77 ms for a full screen. */
#define SCW 120
#define SCH 120
enum { BLK, NAVY, DUSK, BLUE, ICE2, ICE1, WHITE, SLATE, YEL, RED, ORG, GRN, VIO, BRN, CYAN, INK };
static const uint8_t PAL[16][3] = {
    {4, 6, 18}, {18, 30, 72}, {32, 58, 124}, {40, 92, 176}, {92, 168, 232}, {168, 224, 252}, {255, 255, 255},
    {112, 132, 168}, {255, 216, 40}, {240, 64, 72}, {255, 140, 40}, {72, 220, 112}, {168, 96, 240}, {128, 72, 40},
    {48, 224, 240}, {24, 36, 80}};
PLAT_POOL static uint8_t px[SCW * SCH];
static uint32_t tile_h[(SCW / 8) * (SCH / 8)];
static uint16_t pal565[16];
static uint16_t strip[240 * 16];
static uint32_t tiles_sent;                          /* since the start (the bus meter) */

static void pal_set(int32_t bright)                  /* 10..100 */
{
    int i;
    for (i = 0; i < 16; i++) {
        uint32_t r = PAL[i][0] * (uint32_t)bright / 100u, g = PAL[i][1] * (uint32_t)bright / 100u, b = PAL[i][2] * (uint32_t)bright / 100u;
        uint32_t c = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
        pal565[i] = (uint16_t)(c >> 8 | c << 8);     /* the panel takes the high byte first */
    }
    for (i = 0; i < (SCW / 8) * (SCH / 8); i++) tile_h[i] = 0;
}
static inline void pset(int x, int y, int c) { if ((unsigned)x < SCW && (unsigned)y < SCH) px[y * SCW + x] = (uint8_t)c; }
static void hline(int x0, int x1, int y, int c) { if ((unsigned)y >= SCH) return; if (x0 < 0) x0 = 0; if (x1 >= SCW) x1 = SCW - 1; for (; x0 <= x1; x0++) px[y * SCW + x0] = (uint8_t)c; }
static void rect(int x, int y, int w, int h, int c) { int j; for (j = 0; j < h; j++) hline(x, x + w - 1, y + j, c); }
static void frame(int x, int y, int w, int h, int c) { hline(x, x + w - 1, y, c); hline(x, x + w - 1, y + h - 1, c); { int j; for (j = 0; j < h; j++) { pset(x, y + j, c); pset(x + w - 1, y + j, c); } } }
static void line(int x0, int y0, int x1, int y1, int c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy, e2;
    for (;;) {
        pset(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static const uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
static inline int dith(int x, int y, int d) { return BAYER[(y & 3) * 4 + (x & 3)] < d; }   /* d 0..16 */

static const uint8_t F57[59][5] = {                  /* the classic 5 x 7, a column a byte, ' ' .. 'Z' */
    {0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,8,0x64,0x62},
    {0x36,0x49,0x56,0x20,0x50},{0,0,7,0,0},{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},{0x2A,0x1C,0x7F,0x1C,0x2A},
    {8,8,0x3E,8,8},{0,0x80,0x70,0x30,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
    {0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4D,0x33},{0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x31},{0x41,0x21,0x11,9,7},{0x36,0x49,0x49,0x49,0x36},{0x46,0x49,0x49,0x29,0x1E},
    {0,0,0x14,0,0},{0,0x40,0x34,0,0},{0,8,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x59,9,6},
    {0x3E,0x41,0x5D,0x59,0x4E},{0x7C,0x12,0x11,0x12,0x7C},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x41,0x3E},
    {0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,9,1},{0x3E,0x41,0x41,0x51,0x73},{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},
    {0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},{0x7F,2,0x1C,2,0x7F},{0x7F,4,8,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,9,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},{3,1,0x7F,1,3},{0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,8,0x14,0x63},{3,4,0x78,4,3},{0x61,0x59,0x49,0x4D,0x43}};
#define G3(a, b, c, d, e) ((a) << 12 | (b) << 9 | (c) << 6 | (d) << 3 | (e))
static const uint16_t F35[59] = {                    /* 3 x 5, a row three bits */
    0, G3(2,2,2,0,2), 0, G3(5,7,5,7,5), 0, G3(5,1,2,4,5), 0, 0, G3(1,2,2,2,1), G3(4,2,2,2,4), 0, G3(0,2,7,2,0), G3(0,0,0,2,4), G3(0,0,7,0,0), G3(0,0,0,0,2), G3(1,1,2,4,4),
    G3(7,5,5,5,7), G3(2,6,2,2,7), G3(6,1,2,4,7), G3(6,1,2,1,6), G3(5,5,7,1,1), G3(7,4,6,1,6), G3(3,4,7,5,7), G3(7,1,1,2,2), G3(7,5,7,5,7), G3(7,5,7,1,6),
    G3(0,2,0,2,0), 0, G3(1,2,4,2,1), G3(0,7,0,7,0), G3(4,2,1,2,4), G3(6,1,2,0,2), 0,
    G3(2,5,7,5,5), G3(6,5,6,5,6), G3(3,4,4,4,3), G3(6,5,5,5,6), G3(7,4,6,4,7), G3(7,4,6,4,4), G3(3,4,5,5,3), G3(5,5,7,5,5), G3(7,2,2,2,7), G3(1,1,1,5,2),
    G3(5,5,6,5,5), G3(4,4,4,4,7), G3(5,7,7,5,5), G3(6,5,5,5,5), G3(2,5,5,5,2), G3(6,5,6,4,4), G3(2,5,5,6,3), G3(6,5,6,5,5), G3(3,4,2,1,6), G3(7,2,2,2,2),
    G3(5,5,5,5,7), G3(5,5,5,5,2), G3(5,5,7,7,5), G3(5,5,2,5,5), G3(5,5,2,2,2), G3(7,1,2,4,7)};
static int txt(int x, int y, const char *s, int c)   /* bold 5 x 7, 7 a letter; -> the x after it */
{
    for (; *s; s++, x += 7) {
        int i, j, g = *s - ' ';
        if (g < 0 || g > 58) continue;
        for (i = 0; i < 5; i++) for (j = 0; j < 7; j++) if (F57[g][i] >> j & 1) { pset(x + i, y + j, c); pset(x + i + 1, y + j, c); }
    }
    return x;
}
static int txt_w(const char *s) { int n = 0; while (s[n]) n++; return n * 7 - 1; }
static int txs(int x, int y, const char *s, int c)   /* 3 x 5, 4 a letter */
{
    for (; *s; s++, x += 4) {
        int i, g = *s - ' ';
        if (g < 0 || g > 58) continue;
        for (i = 0; i < 15; i++) if (F35[g] >> (14 - i) & 1) pset(x + i % 3, y + i / 3, c);
    }
    return x;
}
static int txs_w(const char *s) { int n = 0; while (s[n]) n++; return n * 4 - 1; }
static void txt_big(int x, int y, const char *s, int k, int c)   /* 5 x 7, k times as big */
{
    for (; *s; s++, x += 6 * k) {
        int i, j, g = *s - ' ';
        for (i = 0; i < 5; i++) for (j = 0; j < 7; j++) if (F57[g][i] >> j & 1) rect(x + i * k, y + j * k, k, k, c);
    }
}
static void sprite(int x, int y, const char *const *rows, int n, int flip)   /* a letter a pixel */
{
    int i, j, w = 0;
    while (rows[0][w]) w++;
    for (j = 0; j < n; j++)
        for (i = 0; i < w; i++) {
            char ch = rows[j][flip ? w - 1 - i : i];
            int c = ch == 'K' ? INK : ch == 'W' ? WHITE : ch == 'O' ? ORG : ch == 'R' ? RED : ch == 'Y' ? YEL : ch == 'S' ? SLATE
                  : ch == 'B' ? BRN : ch == 'I' ? ICE1 : ch == 'D' ? DUSK : -1;
            if (c >= 0) pset(x + i, y + j, c);
        }
}

/* The changed tiles to the panel, a row of them at a time; between rows the keys are read, so a full screen never
 * holds a note up by more than ~5 ms. */
static void input(void);
static void present(void)
{
    int tx, ty, x, y;
    for (ty = 0; ty < SCH / 8; ty++) {
        int start = -1, any = 0;
        for (tx = 0; tx <= SCW / 8; tx++) {
            int ch = 0;
            if (tx < SCW / 8) {
                uint32_t h = 2166136261u, *th = &tile_h[ty * (SCW / 8) + tx];
                for (y = 0; y < 8; y++) {
                    const uint8_t *p = &px[(ty * 8 + y) * SCW + tx * 8];
                    for (x = 0; x < 8; x++) h = (h ^ p[x]) * 16777619u;
                }
                if (!h) h = 1;
                ch = h != *th;
                *th = h;
            }
            if (ch && start < 0) start = tx;
            if (!ch && start >= 0) {
                int w = (tx - start) * 8;
                for (y = 0; y < 8; y++) {
                    const uint8_t *p = &px[(ty * 8 + y) * SCW + start * 8];
                    uint16_t *d = &strip[2 * y * 2 * w], *e = d + 2 * w;
                    for (x = 0; x < w; x++) d[2 * x] = d[2 * x + 1] = e[2 * x] = e[2 * x + 1] = pal565[p[x] & 15];
                }
                lcd_blit((uint32_t)start * 16u, (uint32_t)ty * 16u, (uint32_t)w * 2u, 16u, strip);
                tiles_sent += (uint32_t)(tx - start);
                start = -1; any = 1;
            }
        }
        if (any) input();
    }
}
