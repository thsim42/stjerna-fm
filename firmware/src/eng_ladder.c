/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: LADDER, a classic three-oscillator synth voice with a four-pole (24 dB) low-pass.
 * Written for Stjerna FM from the textbook zero-delay ladder; no code or sounds from another synth.
 * E1 WAVE 0 saw+saw+sub saw, 1 saw+moving pulse+sub square  E2 DTN cents  E3 SUB level  E4 DEC filter decay
 * E5 CUT  E6 RES  E7 DRV  E8 AMT filter envelope */
static void ladder_on(track_t *t, voice_t *v)
{
    (void)t;
    if (!v->s[5]) { v->s[5] = 0x2345671 + (int32_t)v->age * 7919; v->ph[1] = 0x5A000000u; v->ph[2] = 0x20000000u; }
    v->s[4] = 32767;
    v->s[6] = (int32_t)(noise32(&v->s[5]) >> 8) % 7 - 3;            /* this note's own small mistuning, cents */
}
static void ladder_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t i, w = (uint32_t)p[P_E0], c, g, G, G2, G3, G4, H, D;
    int32_t dt = p[P_E1], cut, k, sub = p[P_E2] * 200, drv = 4096 + p[P_E6] * 96, tau = 20 + p[P_E3] * p[P_E3] / 8;
    uint32_t i0 = cents_inc(m->pitch16, v->s[6], m->fine), i1 = cents_inc(m->pitch16, v->s[6] + dt, m->fine), i2 = cents_inc(m->pitch16 - 192, v->s[6] - dt / 2, m->fine);
    uint32_t p0 = v->ph[0], p1 = v->ph[1], p2 = v->ph[2], lf, pw;
    int32_t s1 = v->s[0], s2 = v->s[1], s3 = v->s[2], s4 = v->s[3];
    cut = clamp((p[P_E4] << 8) + m->cutoff + ((v->s[4] * p[P_E7]) >> 7) + ((v->pitch16 - 960) * 5), 0, (126 << 8));
    v->s[4] -= v->s[4] * 73 / (100 * tau);
    v->s[7] = (int32_t)((uint32_t)v->s[7] + 1600000u + (v->age & 7u) * 150000u);
    lf = (uint32_t)v->s[7]; lf = lf & 0x80000000u ? ~lf : lf;
    pw = 0x48000000u + (lf >> 2);
    c = (uint32_t)cut >> 8;
    g = SVF_G[c] * 4u + (uint32_t)(((SVF_G[c + 1u] - SVF_G[c]) * (cut & 255)) >> 6);   /* tan, Q14 */
    G = (g << 14) / (16384u + g) << 2;                    /* Q16 */
    G = G > 65535u ? 65535u : G;
    H = 65535u - G;
    G2 = (G * G) >> 16; G3 = (G2 * G) >> 16; G4 = (G3 * G) >> 16;
    k = p[P_E5] * 128;                                    /* 0 .. ~4, Q12 */
    D = (uint32_t)((1u << 28) / (4096u + ((uint32_t)k * (G4 >> 4) >> 12)));            /* 1 / (1 + k G^4), Q16 */
    D = D > 65535u ? 65535u : D;
    for (i = 0; i < n; i++) {
        int32_t a = osc_saw(p0, i0), b = w ? osc_pulse(p1, i1, pw) : osc_saw(p1, i1);
        int32_t s = w ? osc_pulse(p2, i2, 0x80000000u) : osc_saw(p2, i2), x, fb, u, y, d;
        p0 += i0; p1 += i1; p2 += i2;
        x = ((a + b) >> 2) + (mulq15(s, sub) >> 1);
        x = ((x >> 1) * drv) >> 11;
        x = x + (x * (k >> 6) >> 8);                      /* the bottom that the resonance takes, given back */
        fb = mulq16(mulq16(s1, G3) + mulq16(s2, G2) + mulq16(s3, G) + s4, H);              /* states: << 4 */
        u = mulq16(((x << 4) - ((fb >> 6) * k >> 6)), D) >> 4;
        u = softclip(clamp(u, -65000, 65000)) << 4;
        d = mulq16(u - s1, G); y = s1 + d; s1 = y + d;
        d = mulq16(y - s2, G); y = s2 + d; s2 = y + d;
        d = mulq16(y - s3, G); y = s3 + d; s3 = y + d;
        d = mulq16(y - s4, G); y = s4 + d; s4 = y + d;
        out[i] += voice_amp(clamp(y >> 4, -40000, 40000), m, i);
    }
    v->ph[0] = p0; v->ph[1] = p1; v->ph[2] = p2;
    v->s[0] = s1; v->s[1] = s2; v->s[2] = s3; v->s[3] = s4;
}
static const engine_t ENG_LADDER = {
    .name = "LADDER", .page_title = {"OSC", "FLT"},
    .edit = {{"WAVE", F_INT, 0, 1, 0, 0, 0}, {"DTN", F_INT, 0, 127, 8, 0, 0}, {"SUB", F_PCT, 0, 127, 64, 0, 0}, {"DEC", F_INT, 0, 127, 50, 0, 0},
             {"CUT", F_CUTOFF, 0, 127, 60, 0, 0}, {"RES", F_PCT, 0, 127, 30, 0, 0}, {"DRV", F_PCT, 0, 127, 20, 0, 0}, {"AMT", F_PCT, 0, 127, 40, 0, 0}},
    .presets = ANALOG_PRESETS, .npresets = 1, .note_on = ladder_on, .render = ladder_render, .knob = {P_E4, P_E5, P_ATK, P_REL},
};
