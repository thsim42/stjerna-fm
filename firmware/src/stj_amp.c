/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: a guitar amp for a whole part (fx.c mix_part calls it before the part's level, pan and sends). The strings
 * of a chord go through it together, as on an electric guitar: that is what makes a power chord growl.
 * low cut -> the pick's noise softened (~2.4 kHz) -> gain -> soft clip (LOUD: two in a row) -> the speaker: ~80 Hz .. ~4 kHz,
 * with the body (below ~200 Hz) lifted. The clip runs at twice the rate (a value halfway between two samples) to keep the fizz down.
 * 32-bit multiplies only (the developer reference, pitfall 1). */
typedef struct {
    int32_t hp, in, x1, hp2, y1;
    int32_t l1, b1, l2, b2, lo, body;
} stj_amp_t;
static stj_amp_t stj_amp_st[NTRK];
static struct { uint8_t type, drive; } stj_amp_set[NTRK];   /* the part's amp (stj_song.c) */

static int32_t stj_clip(int32_t x) { return softclip(clamp(x, -65000, 65000)); }

static __attribute__((noinline)) void stj_amp(track_t *t, int32_t *b, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i, ty = stj_amp_set[k].type;
    stj_amp_t s = stj_amp_st[k];
    int32_t d = stj_amp_set[k].drive, g, bass = k == 1u, bias, b0;
    if (!ty)
        return;
    d = d > 127 ? 127 : d;
    g = 256 + d * d * (ty == AMP_LOUD ? 5 : 2) / 4;         /* Q8: 1x .. 80x (LOUD), .. 32x */
    bias = ty == AMP_FUZZ ? 9000 : 2200;
    b0 = softclip(bias);
    for (i = 0; i < n; i++) {
        int32_t x = clamp(b[i], -120000, 120000), u, m, y, z, h;
        s.hp += (x * 16 - s.hp) >> (bass ? 8 : 7);          /* low cut: ~27 Hz bass, ~55 Hz guitar */
        s.in += (x - (s.hp >> 4) - s.in) * 3 / 10;          /* ~2.4 kHz */
        u = s.in;
        u = clamp(u, -100000, 100000) >> 3;
        u = clamp(((u * g) >> 5) + bias, -260000, 260000);
        m = (s.x1 + u) >> 1;
        s.x1 = u;
        y = ((stj_clip(m) + stj_clip(u)) >> 1) - b0;
        if (ty == AMP_LOUD) {                               /* the second stage */
            s.hp2 += (y * 16 - s.hp2) >> 7;
            z = (y - (s.hp2 >> 4)) * 3 + 1500;
            m = (s.y1 + z) >> 1;
            s.y1 = z;
            y = (stj_clip(m) + stj_clip(z)) >> 1;
        }
        if (bass)                                           /* a bass keeps its clean bottom under the growl */
            y = (y >> 1) + clamp(s.in, -32000, 32000) / 2;
        /* the speaker: two state-variable low-passes, ~2.5 kHz with a small peak, ~4 kHz without; then a low cut */
        s.l1 += (s.b1 * 1440) >> 12;
        h = y - s.l1 - ((s.b1 * 3900) >> 12);
        s.b1 += (h * 1440) >> 12;
        s.l2 += (s.b2 * 2250) >> 12;
        h = s.l1 - s.l2 - ((s.b2 * 5600) >> 12);
        s.b2 += (h * 2250) >> 12;
        s.lo += (s.l2 * 16 - s.lo) >> (bass ? 9 : 6);
        s.body += (s.l2 * 16 - s.body) >> (bass ? 6 : 5);   /* ~110 Hz bass, ~220 Hz guitar */
        y = s.l2 - (s.lo >> 4) + (s.body >> (bass ? 2 : 3));
        b[i] = y >> 1;
    }
    stj_amp_st[k] = s;
}

/* a part's volume (ALGORITHM) and its sound, dark to bright (HOME held + KNOB1..4), after the amp. At their defaults
 * the part passes untouched.
 * dark: the part gives way to itself through two low-passes; bright: what is above them comes forward */
static struct { volatile uint8_t vol; volatile int8_t tone; } stj_mix_set[NTRK] = {{10, 0}, {10, 0}, {10, 0}, {10, 0}};   /* (the UI writes) */
static struct { int32_t l1, l2, g, d, a; } stj_mix_st[NTRK] = {{0, 0, 4096, 0, 4096}, {0, 0, 4096, 0, 4096}, {0, 0, 4096, 0, 4096}, {0, 0, 4096, 0, 4096}};
static void stj_mix_reset(void)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++) {
        stj_mix_set[k].vol = 10;
        stj_mix_set[k].tone = 0;
    }
}
static __attribute__((noinline)) void stj_mix(track_t *t, int32_t *b, uint32_t n)
{
    static const uint16_t VOL[15] = {0, 865, 1029, 1223, 1453, 1728, 2053, 2441, 2901, 3446, 4096, 4868, 5786, 6876, 8173};   /* Q12, 1.5 dB */
    static const int16_t D[13] = {-4096, -3770, -3280, -2700, -1970, -1070, 0, 1230, 2660, 4300, 6140, 8190, 10240};   /* Q12: the highs */
    static const uint16_t A[2][13] = {                      /* .. the level then, about as loud as before: beat and bass; chords and lead */
        {5200, 5100, 5000, 4900, 4600, 4300, 4096, 3500, 3000, 2560, 2200, 1920, 1700},
        {8000, 7600, 7200, 6800, 5900, 4900, 4096, 3500, 3000, 2560, 2200, 1920, 1700}};
    static const uint16_t C[NTRK] = {520, 200, 400, 480};   /* Q12: ~900 Hz, ~340, ~680, ~820 */
    uint32_t k = (uint32_t)(t - trk) % NTRK, i;
    int32_t v = stj_mix_set[k].vol, o = stj_mix_set[k].tone + 6, c = C[k], g, d, a, l1, l2, tg, ta;
    v = v > 14 ? 14 : v;
    o = o < 0 ? 0 : o > 12 ? 12 : o;
    g = stj_mix_st[k].g;
    d = stj_mix_st[k].d;
    a = stj_mix_st[k].a;
    if (v == 10 && o == 6 && g == 4096 && !d && a == 4096) {
        stj_mix_st[k].l1 = stj_mix_st[k].l2 = 0;
        return;
    }
    tg = VOL[v] - g;                                        /* it gets there in some ms: no clicks */
    g += tg / 8 ? tg / 8 : tg;
    tg = D[o] - d;
    d += tg / 8 ? tg / 8 : tg;
    ta = A[k > 1u][o] - a;
    a += ta / 8 ? ta / 8 : ta;
    stj_mix_st[k].g = g;
    stj_mix_st[k].d = d;
    stj_mix_st[k].a = a;
    g = (g * a) >> 12;
    l1 = stj_mix_st[k].l1;
    l2 = stj_mix_st[k].l2;
    for (i = 0; i < n; i++) {
        int32_t x = clamp(b[i], -100000, 100000), h;
        l1 += ((x * 16 - l1) >> 4) * c >> 8;
        l2 += ((l1 - l2) >> 4) * c >> 8;
        h = x - (l2 >> 4);
        x = clamp(x + (((h >> 3) * d) >> 9), -130000, 130000);
        b[i] = ((x >> 3) * g) >> 9;
    }
    stj_mix_st[k].l1 = l1;
    stj_mix_st[k].l2 = l2;
}
