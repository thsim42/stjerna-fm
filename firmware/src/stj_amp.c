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
static uint8_t stj_loud;                                    /* the Louder button: more drive and level */

static int32_t stj_clip(int32_t x) { return softclip(clamp(x, -65000, 65000)); }

static __attribute__((noinline)) void stj_amp(track_t *t, int32_t *b, uint32_t n)
{
    uint32_t k = (uint32_t)(t - trk) % NTRK, i, ty = stj_amp_set[k].type;
    stj_amp_t s = stj_amp_st[k];
    int32_t d = stj_amp_set[k].drive + (stj_loud ? 14 : 0), g, bass = k == 1u, bias, b0;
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
