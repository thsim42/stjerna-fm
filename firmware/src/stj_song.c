/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: the player. It takes the place of Felucca's sequencer, arpeggiator and keyboard (seq.c events_block calls
 * stj_block instead) and runs in the audio ISR once per 32-sample block. Part 1 beat, 2 bass, 3 chords, 4 lead + keys.
 *
 * The UI (main loop) only writes the requests in stj_rq, each a single byte; everything else in stj is the ISR's, the
 * UI reads it. A new pattern starts on the next beat, a new mood on the next bar. Stopped: at once.
 *
 * Voices, 8 in all: drums strike first in a step, then bass, chords, lead; voice.c gives a new note the oldest ringing
 * voice, which is normally the tail of an earlier drum. */
#define STJ_NONE 255u
/* the one-time actions: on the next beat; Tape and Stutter on the next bar */
enum { STJ_FILL_B = 1u, STJ_BREAK_B = 2u, STJ_END_B = 4u, STJ_TAPE_B = 8u, STJ_STUT_B = 16u };
#define STJ_BAR_B (STJ_TAPE_B | STJ_STUT_B)
static const uint8_t STJ_LIFT[4] = {0, 4, 8, 10};        /* Lift, presses: quarter tones up (2, 4, 5 semitones) */
#define STJ_LIFT_BARS 2u
#define STJ_VOL_MAX 14u                                  /* a part's volume 0..14, 1.5 dB a step, 0 silent */
#define STJ_VOL_DEF 10u                                  /* .. as the sound was made */
#define STJ_TONE_MAX 6                                   /* a part's sound -6 dark .. 6 bright, 0 as made */

static struct {
    volatile uint8_t pick[4];        /* the choice for a knob, STJ_NONE none */
    volatile uint8_t mood;           /* a mood */
    volatile uint8_t act;            /* actions (STJ_*_B), set by the UI, taken by the ISR (IRQ off in the UI) */
    volatile uint8_t play;           /* 1 start, 2 stop */
    volatile uint8_t home;           /* 1: HOME, all back to the mood as it was made, at once */
    volatile uint8_t lift;           /* presses of Lift that wait for the bar, 1..3; 0 none (IRQ off in the UI) */
} stj_rq = {{STJ_NONE, STJ_NONE, STJ_NONE, STJ_NONE}, STJ_NONE, 0, 0, 0, 0};

static struct {
    uint8_t cur[4], mood;            /* what plays */
    uint8_t step, bar;               /* 0..15; 0..63, a mood's four chords go round in it */
    uint8_t fill, nfill;             /* a fill plays; which */
    uint8_t brk;                     /* the break: bar lines still to come */
    uint8_t up, upbars;              /* Lift: quarter tones above the song's key; bars left */
    uint8_t stut, half;              /* Stutter: 1 this bar; 1 the second hit of a step still to come */
    uint8_t tape;                    /* Tape stop: 1 this bar (stj_out) */
    uint8_t end;                     /* 1 waits for the bar, 2 the last chord rings */
    uint8_t crash;                   /* a crash on the next step */
    uint8_t guest;                   /* keys (or MIDI) play the lead: the pattern rests */
    uint32_t pos;                    /* samples into the step, x1 */
    uint32_t quiet;                  /* samples since the last key was let go */
    uint16_t left[4];                /* a part's note: steps still to hold */
    uint32_t off[4];                 /* .. samples left once it is in its last step, 0 none */
    uint8_t n[4], note[4][3];        /* the parts' sounding notes */
    uint8_t snd[4];                  /* STJ_SND loaded, STJ_NONE none */
    int32_t bend;                    /* a black key's slide, 1/256 semitone */
    uint32_t keys;                   /* fm1_in.notes last seen */
    uint8_t knote[27];
    uint8_t kick;                    /* counts kicks: the UI's star pulses */
} stj;
static uint32_t stj_qt[NTRK][4];     /* a part's notes that sound a quarter tone higher (bit per MIDI note) */

/* voice.c: the pitch of a note that starts (1/16 semitone) */
static int32_t stj_quarter(const track_t *t, uint32_t note)
{
    return (stj_qt[(uint32_t)(t - trk) % NTRK][(note >> 5) & 3u] >> (note & 31u) & 1u) ? 8 : 0;
}

/* ---------------------------------------------------------- notes --- */
static uint32_t stj_q_on(uint32_t k, int32_t q, uint32_t vel)   /* pitch q (quarter tones, 120 = middle C) on part k */
{
    uint32_t n;
    q = clamp(q, 24, 230);
    n = (uint32_t)q >> 1;
    if (q & 1)
        stj_qt[k][n >> 5] |= 1u << (n & 31u);
    else
        stj_qt[k][n >> 5] &= ~(1u << (n & 31u));
    trk_note_on(&trk[k], n, vel);
    return n;
}
static void stj_release(uint32_t k)
{
    uint32_t i;
    for (i = 0; i < stj.n[k]; i++)
        trk_note_off(&trk[k], stj.note[k][i]);
    stj.n[k] = 0;
    stj.left[k] = 0;
    stj.off[k] = 0;
}
static void stj_add(uint32_t k, int32_t q, uint32_t vel)
{
    if (stj.n[k] < 3u)
        stj.note[k][stj.n[k]++] = (uint8_t)stj_q_on(k, q + stj.up, vel);
}
static void stj_quiet_all(void)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++) {
        stj_release(k);
        trk_all_off(&trk[k]);
    }
}

/* --------------------------------------------------------- sounds --- */
static void stj_sound(uint32_t k, uint32_t s)
{
    const stj_snd_t *d = &STJ_SND[s];
    track_t *t = &trk[k];
    uint32_t i;
    if (stj.snd[k] == s)
        return;
    stj_release(k);
    trk_all_off(t);
    stj.snd[k] = (uint8_t)s;
    for (i = 0; i < P_E0; i++)
        t->p[i] = TP[i].def;
    for (i = 0; i < 8u; i++)
        t->p[P_E0 + i] = d->e[i];
    t->p[P_ATK] = d->atk;
    t->p[P_DEC] = d->dec;
    t->p[P_SUS] = d->sus;
    t->p[P_REL] = d->rel;
    t->p[P_ED_FLT] = d->fenv;
    t->p[P_VOICE] = d->mode;
    t->p[P_GLIDE] = d->glide;
    t->p[P_LD_PIT] = d->vib;
    t->p[P_LRATE] = 78;
    t->p[P_LFADE] = d->vib ? 84 : 0;
    t->p[P_LEVEL] = d->lvl;
    t->p[P_PAN] = d->pan;
    t->p[P_CHOR] = d->cho;
    t->p[P_DLY] = d->dly;
    t->p[P_REV] = d->rev;
    stj_amp_set[k].type = d->amp;
    stj_amp_set[k].drive = d->drive;
    t->eng_req = d->eng;
}
static void stj_kit(uint32_t i)
{
    const stj_beat_t *b = &STJ_BEAT[i];
    int16_t *p = trk[0].p;
    uint32_t j;
    if (!stj.snd[0]) {                                   /* (once: the engine and its plain values) */
        stj.snd[0] = 1;
        for (j = 0; j < P_E0; j++)
            p[j] = TP[j].def;
        p[P_REV] = 14;
        trk[0].eng_req = ENGI_DRUM;
    }
    p[P_LEVEL] = b->lvl;
    p[P_E0] = b->kit;
    p[P_E1] = b->tune;
    p[P_E2] = b->tone;
    p[P_E3] = b->decay;
    p[P_E4] = b->snap;
    p[P_E5] = 100;
    p[P_E6] = 0;
    p[P_E7] = 24;
}
static const stj_part_t *stj_part(uint32_t k) { return k == 1u ? &STJ_BASS[stj.cur[1]] : k == 2u ? &STJ_CHORD[stj.cur[2]] : &STJ_LEAD[stj.cur[3]]; }
/* choice i on knob k */
static void stj_pick(uint32_t k, uint32_t i)
{
    if (i >= STJ_COUNT[k])
        return;
    stj.cur[k] = (uint8_t)i;
    if (!k) {
        if (i || !stj.snd[0])
            stj_kit(i);                                  /* (Off keeps the kit: a fill still sounds) */
        return;
    }
    if (k != 3u || !stj.guest)
        stj_release(k);
    if (i || k == 3u)
        stj_sound(k, k == 3u && !i ? STJ_MOOD[stj.mood].alt_snd : stj_part(k)->snd);
}
static void stj_mood(uint32_t m)
{
    uint32_t k;
    if (m >= STJ_NMOOD)
        return;
    stj.mood = (uint8_t)m;
    song.g[G_BPM] = STJ_MOOD[m].bpm;
    for (k = 0; k < 4u; k++)
        stj_pick(k, STJ_MOOD[m].pick[k]);
    stj.bar = 0;
    stj.fill = stj.brk = stj.end = stj.stut = stj.half = 0;
    stj.up = stj.upbars = 0;
    stj_mix_reset();
}
/* the start: a mood, and in it one of the parts that suit it for each knob, by the bits of r */
static void stj_surprise(uint32_t r)
{
    uint32_t k, m = r % STJ_NMOOD;
    stj_mood(m);
    for (k = 0, r /= STJ_NMOOD; k < 4u; k++, r >>= 2)
        if (r & 3u)
            stj_pick(k, STJ_MOOD[m].suits[k][(r & 3u) - 1u]);
}

/* -------------------------------------------------------- harmony --- */
static const stj_chord_t *stj_chord(void) { return &STJ_MOOD[stj.mood].chord[stj.end == 2u ? 0u : stj.bar & 3u]; }
/* home + dq (quarter tones above home) in the octave that starts at MIDI note lo */
static int32_t stj_fold(int32_t dq, int32_t lo)
{
    int32_t q = STJ_MOOD[stj.mood].home * 2 + dq;
    while (q >= lo * 2 + 24)
        q -= 24;
    while (q < lo * 2)
        q += 24;
    return q;
}
static int32_t stj_tone(uint32_t c)                      /* '1' '3' '5' '6' '7' '8' above the chord's root */
{
    const stj_chord_t *h = stj_chord();
    return c == '3' ? h->third : c == '5' ? h->fifth : c == '6' ? 18 : c == '7' ? 20 : c == '8' ? 24 : 0;
}
static int32_t stj_rung(int32_t r, int32_t lo)           /* rung r of the ladder, rung 0 = home at or above lo */
{
    const stj_mood_t *m = &STJ_MOOD[stj.mood];
    return stj_fold(0, lo) + r / m->nrung * 24 + m->rung[r % m->nrung];
}
/* a long or strong lead note leans to the nearest note of the chord (at most a whole tone away) */
static int32_t stj_lean(int32_t q)
{
    const stj_chord_t *h = stj_chord();
    int32_t best = q, bd = 5, root = STJ_MOOD[stj.mood].home * 2 + h->root, i;
    for (i = 0; i < 3; i++) {
        int32_t d = (root + (i == 1 ? h->third : i == 2 ? h->fifth : 0) - q) % 24;
        d = d > 12 ? d - 24 : d < -12 ? d + 24 : d;
        if ((d < 0 ? -d : d) < bd) {
            bd = d < 0 ? -d : d;
            best = q + d;
        }
    }
    return best;
}

/* ----------------------------------------------------------- a step --- */
static uint32_t stj_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
/* step st (0..15) in samples; a mood's swing makes some steps longer, others shorter, a beat stays a beat */
static uint32_t stj_step_len(uint32_t st)
{
    int32_t n = (int32_t)(FS * 15u / (uint32_t)clamp(song.g[G_BPM], 40, 240)), w = STJ_MOOD[stj.mood].swing;
    n += (w > 0 ? (st & 2u ? -w : w) : (st & 1u ? w : -w)) * n / 100;
    return (uint32_t)n;
}

static void stj_hit(uint32_t note, uint32_t vel)
{
    trk_note_on(&trk[0], note, vel);
    trk_note_off(&trk[0], note);                         /* (a hit rings on; released, it may give its voice away) */
}
static void stj_drums(const char *const *lane, uint32_t at, int ghost)
{
    static const uint8_t NOTE[3] = {36, 38, 42};
    uint32_t l;
    for (l = 0; l < 4u; l++) {
        uint32_t c = (uint8_t)lane[l][at], n = l < 3u ? NOTE[l] : 0u, v = 96;
        if (c == '.')
            continue;
        if (l == 2u) {
            if (ghost && (at & 1u))
                continue;
            n = c == 'o' ? 46u : 42u;
            v = c == 'X' ? 92u : 72u;
        } else if (l == 3u)
            n = c == 'c' ? 39u : c == 'r' ? 37u : c == 'b' ? 56u : c == 'h' ? 48u : c == 'm' ? 45u : c == 'l' ? 41u : 49u;
        else
            v = c == 'X' ? 118u : c == 'g' ? 48u : 98u;
        stj_hit(n, v);
        if (!l)
            stj.kick++;
    }
}
/* how long the note at place at of a pattern lasts */
static void stj_hold(uint32_t k, const char *s, uint32_t len, uint32_t at, uint32_t gate)
{
    uint32_t n = 1;
    while (n < len && s[(at + n) % len] == '-')
        n++;
    stj.left[k] = (uint16_t)n;
    len = stj_step_len(stj.step + n - 1u);
    stj.off[k] = len * gate / 100u;
    if (stj.off[k] > len - CTL)
        stj.off[k] = len - CTL;
}
static void stj_strum(uint32_t c, uint32_t shape, uint32_t vel)
{
    const stj_chord_t *h = stj_chord();
    if (shape == SHAPE_POWER) {
        int32_t r = stj_fold(h->root, 40);
        if (c != 'x' && c != 'm') {                      /* one note of a riff, or the boogie's two */
            if (c == '6' || c == '7')
                stj_add(2, r, vel);
            stj_add(2, r + stj_tone(c), vel);
            return;
        }
        stj_add(2, r, vel);
        stj_add(2, r + h->fifth, vel);
        stj_add(2, r + 24, vel);
    } else if (c == 'x' || c == 'm') {                   /* each note in the same octave: chords move by small steps */
        stj_add(2, stj_fold(h->root, 52), vel);
        stj_add(2, stj_fold(h->root + h->third, 52), vel);
        stj_add(2, stj_fold(h->root + h->fifth, 52), vel);
    } else {
        stj_add(2, stj_fold(h->root, 45) + stj_tone(c), vel);
    }
}
static void stj_part_step(uint32_t k)
{
    const stj_part_t *p = stj_part(k);
    uint32_t len = stj_len(p->pat), at = ((uint32_t)stj.bar * 16u + stj.step) % len, c = (uint8_t)p->pat[at];
    uint32_t vel = (stj.step & 3u) ? 92u : 108u;
    if (!stj.cur[k] || c == '-' || c == '.' || (k == 3u && stj.guest))
        return;
    if (k != 3u || trk[3].p[P_VOICE] != V_LEGATO)
        stj_release(k);
    if (k == 1u) {
        stj_add(1, stj_fold(stj_chord()->root, 28) + stj_tone(c), vel);
    } else if (k == 2u) {
        const stj_snd_t *d = &STJ_SND[p->snd];
        if (d->eng == E_PHYS)                            /* the hand on the strings */
            trk[2].p[P_E3] = c == 'm' ? 62 : d->e[3];
        stj_strum(c, p->shape, c == 'm' ? vel - 14u : vel);
    } else {
        int32_t q;
        stj_hold(3, p->pat, len, at, p->gate);
        stj.bend = c >= 'A' && c <= 'O' ? -512 : 0;      /* (stj_keys slides it up) */
        midi_bend_q8[3] = stj.bend;
        c |= stj.bend ? 32u : 0u;
        if (c >= 'a')
            q = stj_rung((int32_t)c - 'a', 57);
        else
            q = stj_fold(stj_chord()->root, 57) + stj_tone(c);
        if (c >= 'a' && (stj.left[3] >= 4u || !(stj.step & 7u)))
            q = stj_lean(q);
        if (trk[3].p[P_VOICE] == V_LEGATO) {             /* the new note first, then the old one goes: a slide */
            uint32_t on = stj.n[3] ? stj.note[3][0] : 0u, n = stj_q_on(3, q + stj.up, vel);
            if (on && on != n)
                trk_note_off(&trk[3], on);
            stj.note[3][0] = (uint8_t)n;
            stj.n[3] = 1;
        } else
            stj_add(3, q, vel);
        return;
    }
    stj_hold(k, p->pat, len, at, k == 2u && c == 'm' ? 60u : p->gate);
}

/* the whole band on one chord: the hit that starts a break (short) and the last chord (long) */
static void stj_tutti(uint32_t steps)
{
    uint32_t k;
    const stj_chord_t *h = stj_chord();
    stj_hit(36, 124);
    stj_hit(38, 120);
    stj_hit(49, 118);
    stj.kick++;
    for (k = 1; k < 4u; k++) {
        if (k == 3u && stj.guest)
            continue;
        stj_release(k);
        if (!stj.cur[k])
            continue;
        if (k == 1u)
            stj_add(1, stj_fold(h->root, 28), 120);
        else if (k == 2u) {
            if (STJ_SND[stj_part(2)->snd].eng == E_PHYS)
                trk[2].p[P_E3] = STJ_SND[stj_part(2)->snd].e[3];
            stj_strum('x', stj_part(2)->shape, 118);
        } else
            stj_add(3, stj_fold(h->root, 69), 112);
        stj.left[k] = (uint16_t)steps;
        stj.off[k] = stj_step_len(stj.step + steps - 1u) * 3u / 4u;
    }
}

static void stj_stop(void)
{
    uint32_t k;
    for (k = 0; k < NTRK; k++)
        if (k != 3u || !stj.guest)
            stj_release(k);
    song.playing = 0;
    stj.fill = stj.brk = stj.end = stj.crash = stj.stut = stj.half = stj.tape = 0;
    stj.up = stj.upbars = 0;
    stj_rq.act = 0;
    stj_rq.lift = 0;
}

/* ------------------------------------------------- Lift and Stutter --- */
/* a new bar: the Lift that waits, or the end of one. Notes that sound on over the bar line move with the band */
static void stj_lift(void)
{
    uint32_t k, i, v = stj_rq.lift, was = stj.up;
    int32_t d;
    stj_rq.lift = 0;
    if (stj.end)                                         /* (the last chord stays where the song is) */
        return;
    if (v) {
        stj.up = STJ_LIFT[v & 3u];
        stj.upbars = STJ_LIFT_BARS;
    } else if (stj.upbars && !--stj.upbars)
        stj.up = 0;
    d = (int32_t)stj.up - (int32_t)was;
    if (!d)
        return;
    for (k = 1; k < 4u; k++) {
        const char *s = stj_part(k)->pat;
        uint32_t n = stj.n[k];
        if ((k == 3u && stj.guest) || s[(uint32_t)stj.bar * 16u % stj_len(s)] != '-')
            continue;                                    /* (it ends here, or starts anew) */
        for (i = 0; i < n; i++) {
            uint32_t o = stj.note[k][i];
            int32_t q = (int32_t)o * 2 + ((stj_qt[k][o >> 5] >> (o & 31u)) & 1u);
            trk_note_off(&trk[k], o);
            stj.note[k][i] = (uint8_t)stj_q_on(k, q + d, 96);
        }
    }
    for (i = 0; i < 27u; i++)                            /* the keys held: too (notes from MIDI IN stay what they are) */
        if (stj.knote[i]) {
            uint32_t o = stj.knote[i];
            int32_t q = (int32_t)o * 2 + ((stj_qt[3][o >> 5] >> (o & 31u)) & 1u);
            trk_note_off(&trk[3], o);
            stj.knote[i] = (uint8_t)stj_q_on(3, q + d, 110);
        }
}
/* Stutter: the band plays step `at` of this bar again; at 1 only the drums */
static void stj_again(uint32_t at, uint32_t gate)
{
    uint32_t k, s = stj.step;
    const stj_beat_t *b = &STJ_BEAT[stj.cur[0]];
    if (stj.cur[0])
        stj_drums(b->lane, ((uint32_t)stj.bar * 16u + at) % stj_len(b->lane[0]), 0);
    if (at)
        return;
    stj.step = 0;
    for (k = 1; k < 4u; k++) {
        stj_part_step(k);
        if (stj.n[k]) {
            stj.left[k] = s < 8u ? 2u : 1u;
            stj.off[k] = stj_step_len(s < 8u ? s + 1u : s) * gate / 8u;
        }
    }
    stj.step = (uint8_t)s;
}

/* the waiting choices: patterns on a beat, a mood on a bar */
static void stj_take(int bar)
{
    uint32_t k, v;
    if (bar && (v = stj_rq.mood) != STJ_NONE) {
        stj_rq.mood = STJ_NONE;
        stj_mood(v);
        stj.crash = song.playing;
    }
    if (stj_rq.mood != STJ_NONE)
        return;                                          /* (a mood brings its own four: they wait behind it) */
    for (k = 0; k < 4u; k++)
        if ((v = stj_rq.pick[k]) != STJ_NONE) {
            stj_rq.pick[k] = STJ_NONE;
            stj_pick(k, v);
        }
}

/* step stj.step of bar stj.bar starts */
static void stj_step(void)
{
    uint32_t k, a, at;
    int cut = 0;
    if (!stj.step) {                                     /* a bar line */
        if (stj.end == 2u) {
            stj_stop();
            return;
        }
        if (stj.fill || stj.brk == 1u || stj.stut)
            stj.crash = 1;                               /* back in with a crash */
        stj.fill = stj.stut = stj.half = 0;
        if (stj.brk)
            stj.brk--;
        if (stj.end == 1u)
            stj.end = 2;
        if (!(stj.bar & 7u))
            stj.crash = 1;
    }
    if (!(stj.step & 3u) && !stj.tape) {                 /* a beat (while the tape stops everything waits for the bar) */
        if (stj.end != 2u)
            stj_take(!stj.step);
        if (!stj.step)
            stj_lift();
        a = stj_rq.act;
        if (stj.end || (a & STJ_END_B))
            a &= STJ_END_B;
        stj_rq.act = stj.step ? a & STJ_BAR_B : 0u;
        if (stj.end)
            a = 0;
        if (a & (STJ_END_B | STJ_BREAK_B | STJ_FILL_B))
            stj.stut = stj.half = 0;                     /* (the latest button counts) */
        if (!stj.step && (a & STJ_BAR_B)) {
            stj.brk = 0;
            if (a & STJ_TAPE_B)
                stj.tape = 1;
            else
                stj.stut = 1;
            a = 0;
        }
        if (a & STJ_END_B) {
            stj.end = stj.step ? 1u : 2u;                /* a fill up to the bar line, then the last chord */
            stj.brk = 0;
            if (stj.step) {
                stj.fill = 1;
                stj.nfill = (uint8_t)((stj.nfill + 1u) % NELEM(STJ_FILL));
            }
        } else if (a & STJ_BREAK_B) {
            stj.brk = stj.step >= 12u ? 2u : 1u;         /* to the bar line, at least two beats */
            stj.fill = 0;
            stj_tutti(1);
            cut = 1;
        } else if (a & STJ_FILL_B) {
            stj.fill = 1;
            stj.brk = 0;
            stj.nfill = (uint8_t)((stj.nfill + 1u) % NELEM(STJ_FILL));
        }
        if (stj.end == 2u && !stj.step)
            stj_tutti(16);
    }
    if (cut || stj.brk || stj.end == 2u)
        return;
    if (stj.stut) {                                      /* 0 1 0 1 0 1 0 1, then 0 0 0 0, then twice as fast */
        stj.crash = 0;
        stj.half = stj.step >= 12u;
        stj_again(stj.step < 8u ? stj.step & 1u : 0u, stj.half ? 3u : 6u);
        return;
    }
    at = ((uint32_t)stj.bar * 16u + stj.step) % stj_len(STJ_BEAT[stj.cur[0]].lane[0]);
    if (stj.fill)
        stj_drums(STJ_FILL[stj.nfill], stj.step, 0);
    else if (stj.cur[0]) {
        if (stj.crash)
            stj_hit(49, 100);
        stj_drums(STJ_BEAT[stj.cur[0]].lane, at, song.g[G_BPM] > 150);
    }
    stj.crash = 0;
    for (k = 1; k < 4u; k++)
        stj_part_step(k);
}

/* ----------------------------------------------------------- the keys --- */
/* White keys climb the mood's ladder from the home note: none is wrong. A black key plays the same note as the white
 * key to its left and slides up into it, as a guitarist bends a string. */
static void stj_guest_on(void)
{
    if (!stj.guest)
        stj_release(3);
    stj.guest = 1;
    stj.quiet = 0;
}
static void stj_keys(uint32_t n)
{
    uint32_t cur = fm1_in.notes & 0x7FFFFFFu, ch = cur ^ stj.keys, k, w = 0, midi = 0;
    if (kb_boot_hold) {                                  /* (under the start screen: silent) */
        stj.keys = cur;
        memset(stj.knote, 0, sizeof stj.knote);
        return;
    }
    for (k = 0; ch && k < 27u; k++) {
        int black = key_black(k);
        if ((ch >> k) & 1u) {
            if ((cur >> k) & 1u) {
                stj_guest_on();
                if (black)
                    midi_bend_q8[3] = stj.bend = -512;
                else
                    stj.bend = 0;
                stj.knote[k] = (uint8_t)stj_q_on(3, stj_rung((int32_t)(black ? w - 1u : w), 45) + 24 * song.octave + stj.up, 110);
            } else if (stj.knote[k]) {
                trk_note_off(&trk[3], stj.knote[k]);
                stj.knote[k] = 0;
            }
        }
        w += !black;
    }
    stj.keys = cur;
    for (k = 0; k < NVOICE; k++)
        midi |= trk[3].v[k].gate;
    if (stj.guest) {                                     /* two seconds after the last key the pattern may come back */
        stj.quiet = cur || midi ? 0u : stj.quiet + n;
        if (stj.quiet > 2u * FS && (!song.playing || !stj.step)) {
            stj.guest = 0;
            stj.bend = 0;
        }
    }
    if (stj.bend) {                                      /* the slide: ~0.15 s */
        stj.bend += 3;
        if (stj.bend > 0)
            stj.bend = 0;
    }
    midi_bend_target[3] = stj.bend;
}
/* MIDI IN (a keyboard or a wind instrument): every channel plays the lead sound, the real notes */
static void stj_midi(void)
{
    while (mi_r != mi_w) {
        uint32_t pkt = midi_in_q[mi_r % MQ], st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        mi_r++;
        if (st == 0x90u && d2) {
            stj_guest_on();
            stj.bend = 0;
            stj_q_on(3, (int32_t)d1 * 2, d2);
        } else if (st == 0x80u || st == 0x90u)
            trk_note_off(&trk[3], d1);
        else if (st == 0xB0u && d1 >= 120u) {
            trk_all_off(&trk[3]);
        }
    }
    if (midi_in_overflow) {
        mi_r = mi_w;
        trk_all_off(&trk[3]);
        midi_in_overflow = 0;
    }
}

/* ------------------------------------------------------------ a block --- */
static void stj_init(uint32_t m)                         /* before the audio starts */
{
    memset(stj.snd, 0xFF, sizeof stj.snd);
    stj.snd[0] = 0;
    song.sel = 3;
    song.octave = 0;
    stj_mood(m);
}
static void stj_block(uint32_t n)
{
    uint32_t i, k, len;
    if (panic_req) {                                     /* (an update starts) */
        panic_req = 0;
        stj_stop();
        stj_quiet_all();
    }
    if (stj_rq.home) {
        stj_rq.home = 0;
        for (k = 0; k < 4u; k++)
            stj_rq.pick[k] = STJ_NONE;
        stj_rq.mood = STJ_NONE;
        stj_rq.act = 0;
        stj_rq.lift = 0;
        stj.up = stj.upbars = stj.tape = 0;
        stj_quiet_all();
        memset(stj.snd, 0xFF, sizeof stj.snd);           /* (every sound set afresh, whatever became of it) */
        stj.snd[0] = 0;
        stj.guest = 0;
        song.octave = 0;
        stj_mood(stj.mood);
    }
    for (i = 0; i < NTRK; i++)
        engine_block(&trk[i]);
    if (stj_rq.play) {
        if (stj_rq.play == 1u && !song.playing) {
            stj_take(1);
            stj.step = stj.bar = 0;
            stj.pos = 0;
            stj.crash = 1;
            song.playing = 1;
            stj_step();
        } else if (stj_rq.play == 2u && song.playing)
            stj_stop();
        stj_rq.play = 0;
    }
    if (!song.playing) {
        stj_take(1);
        stj_rq.act = stj_rq.lift = 0;
    }
    stj_keys(n);
    stj_midi();
    len = stj_step_len(stj.step);
    for (k = 1; k < 4u; k++)                             /* notes that end inside this block */
        if (stj.n[k] && stj.left[k] <= 1u) {
            if (stj.off[k] <= n)
                stj_release(k);
            else
                stj.off[k] -= n;
        }
    if (!song.playing)
        return;
    song.tick++;
    stj.pos += n;
    if (stj.half && stj.pos >= len / 2u) {
        stj.half = 0;
        stj_again(0, 3);
    }
    if (stj.pos < len)
        return;
    stj.pos -= len;
    if (stj.pos >= len)                                  /* (the tempo jumped up) */
        stj.pos = 0;
    for (k = 1; k < 4u; k++)
        if (stj.left[k])
            stj.left[k]--;
    stj.step = (uint8_t)((stj.step + 1u) & 15u);
    if (!stj.step)
        stj.bar = (uint8_t)((stj.bar + 1u) & 63u);
    stj_step();
}

/* --------------------------------------------------------- Tape stop --- */
/* The whole band as if on a tape that somebody stops with a finger: for one bar the mix is read slower and slower, so
 * it sinks in pitch and speed and stands still after 9/10 of the bar. The player's own clock slows down with it, so the
 * bar is counted here in real time; at its end the band is back on the next bar line, with a crash. mix_block always
 * makes whole blocks (the envelopes count them): a block waits in tb and is read at the tape's speed, never faster than
 * it is made, so this costs no more than plain playing. */
static struct {
    uint32_t t, len;                 /* samples into the bar, the bar */
    uint32_t r, ph;                  /* the next sample in tb; the place between s0 and s1, 1/65536 */
    int32_t s0[2], s1[2], g;         /* .. ; the level, Q15 */
    int32_t tb[2 * CTL];
    uint8_t on;
} stj_tp;
static void stj_out(int32_t *out, uint32_t n)            /* audio.c calls this instead of mix_block; n is CTL */
{
    uint32_t i, k;
    int32_t u, sp, g, dg;
    if (stj_tp.on && (!stj.tape || stj_rq.play || stj_rq.home || panic_req)) {
        stj_tp.on = 0;                                   /* STOP, HOME: at once */
        stj.tape = 0;
    }
    if (stj_tp.on && stj_tp.t >= stj_tp.len) {           /* the bar is over: the player to the end of it */
        stj_tp.on = 0;
        stj.tape = 0;
        for (k = 1; k < 4u; k++)
            if (k != 3u || !stj.guest)
                stj_release(k);
        stj.step = 15;
        stj.pos = stj_step_len(15) - n;
        stj.crash = 1;
    }
    if (!stj_tp.on) {
        mix_block(out, n);
        if (stj.tape) {                                  /* it starts after this block */
            for (stj_tp.len = 0, i = 0; i < 16u; i++)
                stj_tp.len += stj_step_len(i);
            stj_tp.t = n;
            stj_tp.r = CTL;
            stj_tp.ph = 0;
            stj_tp.g = 32767;
            for (k = 0; k < 2u; k++)
                stj_tp.s0[k] = stj_tp.s1[k] = out[2u * n - 2u + k];
            stj_tp.on = 1;
        }
        return;
    }
    k = stj_tp.len / 100u;
    u = stj_tp.t < 90u * k ? 32768 - (int32_t)(stj_tp.t * 128u / (90u * k / 256u + 1u)) : 0;   /* 1 .. 0, Q15 */
    u = u < 0 ? 0 : u;
    sp = (u * 4 + ((u * (u >> 3)) >> 12)) * 2 / 5;       /* the speed, Q16: about u to the 1.15 */
    g = clamp(u * 7 + (u >> 1), 0, 32767);               /* the last 12 % of the bar fade out */
    dg = (g - stj_tp.g) / (int32_t)n;
    for (i = 0; i < n; i++) {
        stj_tp.ph += (uint32_t)sp;
        while (stj_tp.ph >= 65536u) {
            stj_tp.ph -= 65536u;
            if (stj_tp.r >= CTL) {
                mix_block(stj_tp.tb, CTL);
                stj_tp.r = 0;
            }
            for (k = 0; k < 2u; k++) {
                stj_tp.s0[k] = stj_tp.s1[k];
                stj_tp.s1[k] = stj_tp.tb[2u * stj_tp.r + k];
            }
            stj_tp.r++;
        }
        stj_tp.g += dg;
        for (k = 0; k < 2u; k++) {
            int32_t x = stj_tp.s0[k] + (((stj_tp.s1[k] - stj_tp.s0[k]) * (int32_t)(stj_tp.ph >> 2)) >> 14);
            out[2u * i + k] = (x * stj_tp.g) >> 15;
        }
    }
    stj_tp.t += n;
}
