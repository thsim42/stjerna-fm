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
 * the part passes untouched. The tone's middle half, -6..6, is this; beyond it stj_far joins in.
 * dark: the part gives way to itself through two low-passes; bright: what is above them comes forward */
static struct { volatile uint8_t vol; volatile int8_t tone; } stj_mix_set[NTRK] = {{10, 0}, {10, 0}, {10, 0}, {10, 0}};   /* (the UI writes) */
static struct { int32_t l1, l2, g, d, a; } stj_mix_st[NTRK] = {{0, 0, 4096, 0, 4096}, {0, 0, 4096, 0, 4096}, {0, 0, 4096, 0, 4096}, {0, 0, 4096, 0, 4096}};
/* Room .. Space (0..10, 5 as made): HOME + SELECT the whole band, HOME + ALGORITHM one part (stj_space in stj_song.c) */
#define STJ_SPACE_MAX 10u
#define STJ_SPACE_DEF 5u
static struct { volatile uint8_t band, part[NTRK]; } stj_space_set = {STJ_SPACE_DEF, {STJ_SPACE_DEF, STJ_SPACE_DEF, STJ_SPACE_DEF, STJ_SPACE_DEF}};
static void stj_mix_reset(void)
{
    uint32_t k;
    stj_space_set.band = STJ_SPACE_DEF;
    for (k = 0; k < NTRK; k++) {
        stj_mix_set[k].vol = 10;
        stj_mix_set[k].tone = 0;
        stj_space_set.part[k] = STJ_SPACE_DEF;
    }
}
/* HOME + KNOB beyond the middle half (tone 7..12 either way): every part goes somewhere of its own.
 * Dark, a resonant low-pass: the beat next door, the bass deep and round, the chords under water, the lead in a tube.
 * Bright, a drive: the beat an old game machine, the bass growls, the chords a small radio, the lead a fuzz that sings
 * an octave up. The level follows the part as it was made (ref), as the ear hears it (the low end counts less). */
static struct {
    int32_t lo, bd, hp, lp;          /* the filters */
    int32_t held;                    /* the beat's held sample */
    int32_t f;                       /* the low-pass now */
    int32_t w;                       /* how much of it is heard, Q12 */
    int32_t ra, rb, a, b, g;         /* the levels: low ends, averages of ref and of this; the gain, Q12 (0: not yet) */
    uint32_t ph;                     /* the water moves */
    uint8_t e, dark, cnt;            /* 1..6 how far; which way; samples until the next held one */
} stj_far_st[NTRK] __attribute__((section(".pool")));
_Static_assert(CTL == 32, "stj_far: wq >> 5");
static __attribute__((noinline)) void stj_far(uint32_t k, int32_t far, const int32_t *ref, int32_t *b, uint32_t n)
{
    static const uint16_t F[NTRK][7] = {                    /* dark: the low-pass, Q12 of 2 pi f / FS */
        {900, 600, 430, 320, 240, 190, 155}, {500, 350, 260, 200, 155, 125, 105},
        {900, 620, 440, 330, 250, 200, 165}, {900, 660, 500, 400, 330, 280, 240}};
    static const uint16_t Q[NTRK] = {3700, 4300, 1700, 1250};   /* .. its damping */
    static const uint16_t G[NTRK][7] = {                    /* bright: the drive, Q8 */
        {256, 330, 450, 640, 900, 1250, 1700}, {256, 420, 700, 1100, 1700, 2600, 3800},
        {256, 380, 560, 820, 1200, 1700, 2400}, {256, 420, 700, 1150, 1800, 2700, 4000}};
    static const uint16_t H[7] = {60, 90, 120, 150, 180, 215, 250};     /* the radio's low cut */
    int32_t e = far < 0 ? -far : far, i, w, dw, t = 0, dark, sa = 0, sb = 0, f, q = Q[k], lo, bd, hp, lp, g, lpc, ra, rb, gl, wq;
    if (far && (stj_far_st[k].w < 64 || (far < 0) == stj_far_st[k].dark)) {
        stj_far_st[k].dark = far < 0;                       /* (from one end to the other: out first, then in) */
        stj_far_st[k].e = (uint8_t)e;
        t = e >= 3 ? 4096 : e * 1365;
    }
    e = stj_far_st[k].e;
    dark = stj_far_st[k].dark;
    w = stj_far_st[k].w;
    dw = (t - w) / 8;
    dw = dw ? dw : t - w;
    if (!stj_far_st[k].g)
        stj_far_st[k].g = 4096;
    f = F[k][e];
    if (k == 2u && dark) {
        int32_t tri;
        stj_far_st[k].ph += 1u + (uint32_t)e / 3u;
        tri = (int32_t)(stj_far_st[k].ph & 1023u);
        tri = tri < 512 ? tri : 1023 - tri;
        f = f * (700 + tri * 3 / 2) >> 10;
    }
    stj_far_st[k].f += (f - stj_far_st[k].f) / 8;
    f = stj_far_st[k].f;
    g = G[k][e];
    lpc = k == 2u ? 2500 : 2300;
    lo = stj_far_st[k].lo;
    bd = stj_far_st[k].bd;
    hp = stj_far_st[k].hp;
    lp = stj_far_st[k].lp;
    ra = stj_far_st[k].ra;
    rb = stj_far_st[k].rb;
    gl = stj_far_st[k].g;
    wq = w * CTL;                                           /* (n is CTL) */
    for (i = 0; i < (int32_t)n; i++) {
        int32_t x = clamp(b[i], -60000, 60000), y, z;
        if (dark) {
            lo += (f * (bd >> 2)) >> 10;
            y = x - lo - ((q * (bd >> 3)) >> 9);
            bd += (f * (clamp(y, -200000, 200000) >> 2)) >> 10;
            lo = clamp(lo, -200000, 200000);
            bd = clamp(bd, -200000, 200000);
            y = lo;
            if (k == 1u)                                    /* (overtones: a small speaker lets it be heard) */
                y = softclip(clamp(y * (2 + e), -65000, 65000)) / 2;
            if (k == 3u)
                y = lo / 2 + bd;                            /* hollow */
        } else {
            if (k == 0u) {                                  /* fewer samples, fewer steps */
                if (!stj_far_st[k].cnt--) {
                    stj_far_st[k].cnt = (uint8_t)(e * 3 / 2);
                    stj_far_st[k].held = x;
                }
                y = softclip(clamp(((stj_far_st[k].held >> 3) * g) >> 5, -65000, 65000));
                y = (y >> (4 + e)) * (1 << (4 + e));
            } else {
                hp += ((x * 8 - hp) >> 3) * (k == 2u ? H[e] : k == 1u ? 12 : 40) >> 9;
                z = x - (hp >> 3);
                if (k == 3u) {                              /* the octave: the wave folded up, its middle back at zero */
                    int32_t r = z < 0 ? -z : z;
                    bd += (r * 8 - bd) >> 8;
                    z = z * (8 - e) / 8 + (r - (bd >> 3)) * e / 4;
                }
                z = clamp(z, -120000, 120000);
                y = softclip(clamp(((z >> 4) * g) >> 4, -65000, 65000));
                if (k == 1u)
                    y = y / 2 + (hp >> 3);
            }
            lp += ((y * 8 - lp) >> 3) * lpc >> 9;           /* the fizz down */
            y = lp >> 3;
        }
        ra += (ref[i] * 8 - ra) >> 5;
        z = ref[i] - (ra >> 4);
        sa += (z < 0 ? -z : z) >> 4;
        rb += (y * 8 - rb) >> 5;
        z = y - (rb >> 4);
        sb += (z < 0 ? -z : z) >> 4;
        wq += dw;
        y = (clamp(y, -130000, 130000) >> 3) * gl >> 9;
        b[i] += ((y - b[i]) >> 3) * (wq >> 5) >> 9;
    }
    stj_far_st[k].w = w + dw;
    stj_far_st[k].ra = ra;
    stj_far_st[k].rb = rb;
    stj_far_st[k].lo = lo;
    stj_far_st[k].bd = bd;
    stj_far_st[k].hp = hp;
    stj_far_st[k].lp = lp;
    stj_far_st[k].a += (sa * 16 - stj_far_st[k].a) >> 8;    /* ~0.2 s */
    stj_far_st[k].b += (sb * 16 - stj_far_st[k].b) >> 8;
    if (stj_far_st[k].a > 400) {
        t = clamp((stj_far_st[k].a >> 2) * 64 / ((stj_far_st[k].b >> 8) + 1), 512, 14000);
        stj_far_st[k].g += (t - stj_far_st[k].g) / 32;
    }
}
static __attribute__((noinline)) void stj_tone(track_t *t, int32_t *b, uint32_t n)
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
static void stj_mix(track_t *t, int32_t *b, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i;
    int32_t o = stj_mix_set[k].tone, ref[CTL], g;
    o = o < -6 ? o + 6 : o > 6 ? o - 6 : 0;
    if (!o && stj_far_st[k].w < 64) {                       /* the middle half */
        stj_far_st[k].w = 0;
        stj_tone(t, b, n);
        return;
    }
    memcpy(ref, b, n * 4u);
    stj_tone(t, b, n);
    g = stj_mix_st[k].g;                                    /* (the volume counts, the tone does not) */
    for (i = 0; i < n; i++)
        ref[i] = (clamp(ref[i], -130000, 130000) >> 3) * g >> 9;
    stj_far(k, o, ref, b, n);
}
