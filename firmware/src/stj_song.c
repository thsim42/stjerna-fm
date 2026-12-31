/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: the player. It takes the place of Felucca's sequencer, arpeggiator and keyboard (seq.c events_block calls
 * stj_block instead) and runs in the audio ISR once per 32-sample block. Part 1 beat, 2 bass, 3 chords, 4 lead + keys.
 * The lead plays its pattern for four bars, then the answer to it for four (pat, pat2), over the same chords.
 *
 * The UI (main loop) only writes the requests in stj_rq, each a single byte; everything else in stj is the ISR's, the
 * UI reads it. A new pattern starts on the next beat, a new mood on the next bar. Stopped: at once.
 *
 * Voices, 8 in all: drums strike first in a step, then bass, chords, lead; voice.c gives a new note the oldest ringing
 * voice, which is normally the tail of an earlier drum. */
#define STJ_NONE 255u
/* the one-time actions: on the next beat; Tape and Stutter on the next bar */
enum { STJ_FILL_B = 1u, STJ_END_B = 4u, STJ_TAPE_B = 8u, STJ_STUT_B = 16u };
#define STJ_BAR_B (STJ_TAPE_B | STJ_STUT_B)
static const uint8_t STJ_LIFT[4] = {0, 4, 8, 10};        /* Lift, presses: quarter tones up (2, 4, 5 semitones) */
#define STJ_LIFT_BARS 4u
#define STJ_VOL_MAX 14u                                  /* a part's volume 0..14, 1.5 dB a step, 0 silent */
#define STJ_VOL_DEF 10u                                  /* .. as the sound was made */
#define STJ_TONE_MAX 12                                  /* a part's sound -12 dark .. 12 bright, 0 as made */

static struct {
    volatile uint8_t pick[4];        /* the choice for a knob, STJ_NONE none */
    volatile uint8_t mood;           /* a mood */
    volatile uint8_t act;            /* actions (STJ_*_B), set by the UI, taken by the ISR (IRQ off in the UI) */
    volatile uint8_t play;           /* 1 start, 2 stop */
    volatile uint8_t home;           /* 1: HOME, all back to the mood as it was made, at once */
    volatile uint8_t lift;           /* presses of Lift that wait for bar 1, 1..3; 0 none (IRQ off in the UI) */
    volatile uint8_t part;           /* the part the keys belong to: the last knob turned, 0 (Beat) none */
    volatile uint8_t free;           /* OCT-: the training wheels are off */
    volatile uint8_t arp[4];         /* which way a part's stairs go (ARP_UP ..) */
    volatile uint8_t speed[4];       /* .. and how fast: 0 1/8 (x1), 1 1/16 (x2), 2 1/32 (x4) */
    volatile uint8_t edit;           /* EDIT: the white keys are the beat's 16 steps: 1 kick, 2 snare, 3 hi-hat; 0 no */
    volatile uint8_t autop;          /* SEQ: the band changes one part every 8 bars, and slips into another song */
    volatile uint8_t next;           /* .. which: a mood, STJ_SAVED the song in stj_in; STJ_NONE it stays */
    volatile uint8_t open;           /* 1: load the song in stj_in at once (stopped) */
    volatile uint8_t swap;           /* 1: go on with the song in stj_in, from the next bar */
    volatile uint8_t hush;           /* 1: not a sound */
    volatile uint8_t wob;            /* GLO held: the wobble */
    volatile uint8_t deaf;           /* 1: the keys do nothing (the UI: while the music is stopped) */
} stj_rq = {.pick = {STJ_NONE, STJ_NONE, STJ_NONE, STJ_NONE}, .mood = STJ_NONE, .part = 3, .next = STJ_NONE};
#define STJ_SAVED 64u
#define STJ_SONG_S 30u               /* autoplay: a song's seconds before the next one may come */

/* a song as it is saved (stj_save.c): everything heard. The name comes last */
#define STJ_ARP_PICK 255u            /* pick: Stairs ARP, whatever its number is by then */
#define STJ_AS_MADE 0xFFFFFFFFu      /* lit: the pattern's own keys; Stairs ARP: the chord's */
#define STJ_LIT_UP 27u               /* .. of Stairs ARP: from this bit on the octaves up to the keys + 4 (0: a song of 0.4) */
typedef struct {
    uint8_t used, mood, pick[4], real[4], vol[4];
    int8_t tone[4];
    uint8_t band, space[4], arp[4], speed[4];
    uint8_t free;                    /* bit 0 OCT-; bits 1..4 the key + 1 when it is not the mood's own (autoplay) */
    uint8_t bpm;
    uint16_t on[3], off[3];          /* the beat: hits put in, taken out (stj_bt) */
    uint32_t lit[4];
    char name[28];
} stj_song_t;
_Static_assert(sizeof(stj_song_t) == 92u, "a saved song's layout");
static stj_song_t stj_in;            /* the song to open: the UI fills it, then stj_rq.open */

static struct {
    uint8_t cur[4], mood;            /* what plays */
    uint8_t home;                    /* .. in which key: the mood's own, or the one autoplay came from (semitones from C) */
    uint8_t step, bar;               /* 0..15; 0..63, a mood's four chords go round in it */
    uint8_t fill, nfill;             /* a fill plays; which */
    uint8_t up, upbars;              /* Lift: quarter tones above the song's key; bars left */
    uint8_t stut, half;              /* Stutter: 1 this bar; 1 the second hit of a step still to come */
    uint8_t tape;                    /* Tape stop: 1 this bar (stj_out) */
    uint8_t wind;                    /* .. and it spins up again: the player waits for the 1 */
    uint8_t end;                     /* 1 waits for the bar, 2 the last chord rings */
    uint8_t crash;                   /* a crash on the next step */
    uint8_t guest;                   /* MIDI IN plays the lead: the pattern rests */
    uint32_t pos;                    /* samples into the step, x1 */
    uint32_t quiet;                  /* samples since its last note was let go */
    uint16_t left[4];                /* a part's note: steps still to hold */
    uint32_t off[4];                 /* .. samples left once it is in its last step, 0 none */
    uint8_t n[4], note[4][3];        /* the parts' sounding notes */
    uint8_t snd[4];                  /* STJ_SND loaded, STJ_NONE none */
    uint8_t len[4], len2;            /* steps of the pattern: 16, 32 or 64; the lead's answer */
    uint8_t put;                     /* bit k: a song was opened, part k's keys come from stj_in */
    uint8_t autoin, autok, auton;    /* autoplay: bars to the next change; the part changed last, 4 the song; counts them */
    uint8_t glide, from, to;         /* .. on the way to another song: the tempo moves from .. to in four bars */
    uint32_t autot;                  /* .. samples of this song */
    uint8_t fresh;                   /* bit k: part k's keys are to be worked out (stj_fresh) */
    int32_t bend;                    /* a bent note's slide, 1/256 semitone */
    uint32_t keys;                   /* fm1_in.notes last seen */
    uint8_t real[4];                 /* the last choice above the line: an arpeggio has its sound */
    uint8_t free;                    /* stj_rq.free last seen */
    uint8_t sub;                     /* bit k: part k's stairs (x4) have a second note in this step still to come */
    uint8_t dice;                    /* the Random arpeggio's last note */
    uint8_t kick;                    /* counts kicks: the UI's star pulses */
} stj;
/* the light-up keys: a part's notes on the keyboard (bit k = key k, F3 up) and what the pattern does with them */
static struct {
    uint32_t lit, own;               /* lit now; the pattern's own */
    uint32_t over;                   /* .. the chord they follow now (its keys) */
    uint32_t base, pin;              /* Stairs ARP: the notes chosen, before they follow the chord; those that stay (OCT-) */
    int8_t up;                       /* octaves from the part up to the keys */
    uint8_t weave[128];              /* per step of the four bars (the lead's answer has its own): 1 + the added key that sounds there, 0 the pattern's own */
} stj_kb[4] __attribute__((section(".pool")));
/* his own beat: per kick, snare, hi-hat the steps of a bar that are put in or taken out, over the beat chosen */
static struct { uint16_t on[3], off[3]; } stj_bt;
static uint32_t stj_qt[NTRK][4];     /* a part's notes that sound a quarter tone higher (bit per MIDI note) */

/* voice.c: the pitch of a note that starts (1/16 semitone) */
static int32_t stj_quarter(const track_t *t, uint32_t note)
{
    return (stj_qt[(uint32_t)(t - trk) % NTRK][(note >> 5) & 3u] >> (note & 31u) & 1u) ? 8 : 0;
}

/* voice.c: a sound's own vibrato, 1/256 semitone (P_LD_PIT's steps are too coarse for a small one) */
static uint8_t stj_vc[NTRK];
static int32_t stj_vibrato(const track_t *t, int32_t lfo)
{
    return ((lfo * (int32_t)stj_vc[(uint32_t)(t - trk) % NTRK] >> 8) * 256 / 100) >> 7;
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

/* -------------------------------------------------- Room .. Space --- */
/* One hall and one echo for the whole band. HOME + SELECT (band, 0..10) scales every sound's own amounts below 5; above
 * it the hall grows, the echo rings longer and, from 8, comes on 1/4 instead of 1/8. HOME + ALGORITHM (part) moves one
 * part towards dry or towards all wet within that. 5 and 5: as made. Everything glides, so turning it makes no clicks:
 * the echo is faded out for the moment its time changes. */
#define STJ_KITREV 14
static const struct { uint8_t mul, addr, addd, size, damp, fb, time, mix; } STJ_ROOM[11] = {   /* mul: of the sound's own, /64 */
    {0, 0, 0, 90, 60, 60, 1, 90}, {16, 0, 0, 90, 60, 60, 1, 90}, {29, 0, 0, 90, 60, 60, 1, 90},
    {42, 0, 0, 90, 60, 60, 1, 90}, {52, 0, 0, 90, 60, 60, 1, 90}, {64, 0, 0, 90, 60, 60, 1, 90},
    {72, 2, 3, 98, 56, 64, 1, 92}, {79, 4, 6, 106, 50, 69, 1, 94}, {86, 6, 10, 113, 44, 73, 0, 94},
    {91, 8, 14, 120, 38, 78, 0, 96}, {96, 11, 18, 127, 30, 85, 0, 98}};
static int32_t stj_to(int32_t v, int32_t to, int32_t by) { return v < to ? (v + by > to ? to : v + by) : v - by < to ? to : v - by; }
static void stj_sends(uint32_t k, int now)               /* part k's reverb and echo: a step nearer, or there at once */
{
    static const uint8_t DRY[5] = {0, 16, 29, 42, 52}, WET[6] = {0, 20, 42, 70, 105, 150};   /* /64; /256 of the way to full */
    uint32_t b = stj_space_set.band, v = stj_space_set.part[k];
    const stj_snd_t *d = k ? &STJ_SND[stj.snd[k] < SN_N ? stj.snd[k] : 0u] : 0;
    const stj_beat_t *bt = &STJ_BEAT[stj.cur[0]];
    int32_t rv = d ? d->rev : bt->rev ? bt->rev : STJ_KITREV, dl = d ? d->dly : bt->dly;
    b = b > STJ_SPACE_MAX ? STJ_SPACE_MAX : b;
    v = v > STJ_SPACE_MAX ? STJ_SPACE_MAX : v;
    rv = rv * STJ_ROOM[b].mul / 64 + STJ_ROOM[b].addr / (k == 1u ? 4 : 1);
    dl = dl * STJ_ROOM[b].mul / 64 + (k >= 2u ? STJ_ROOM[b].addd : 0);
    rv = clamp(rv, 0, k == 1u ? 30 : 127);
    dl = clamp(dl, 0, 127);
    if (v < STJ_SPACE_DEF) {
        rv = rv * DRY[v] / 64;
        dl = dl * DRY[v] / 64;
    } else if (v > STJ_SPACE_DEF) {                      /* (the low end stays clearer: bass and beat go half as far) */
        int32_t w = WET[v - STJ_SPACE_DEF] >> (k < 2u);
        rv += (127 - rv) * w / 256;
        dl += (100 - dl > 0 ? 100 - dl : 0) * w / 384;
    }
    trk[k].p[P_REV] = (int16_t)(now ? rv : stj_to(trk[k].p[P_REV], rv, 1));
    trk[k].p[P_DLY] = (int16_t)(now ? dl : stj_to(trk[k].p[P_DLY], dl, 1));
}
static void stj_space(void)                              /* once a block */
{
    static uint8_t slow;
    uint32_t k, b = stj_space_set.band;
    int32_t mix;
    b = b > STJ_SPACE_MAX ? STJ_SPACE_MAX : b;
    for (k = 0; k < 4u; k++)
        stj_sends(k, 0);
    mix = song.g[G_DTIME] == STJ_ROOM[b].time ? STJ_ROOM[b].mix : 0;
    song.g[G_DMIX] = (int16_t)stj_to(song.g[G_DMIX], mix, 4);
    if (!song.g[G_DMIX])
        song.g[G_DTIME] = STJ_ROOM[b].time;
    if (++slow & 7u)                                     /* (a new size: the hall's gains are worked out again) */
        return;
    song.g[G_RSIZE] = (int16_t)stj_to(song.g[G_RSIZE], STJ_ROOM[b].size, 1);
    song.g[G_RDAMP] = (int16_t)stj_to(song.g[G_RDAMP], STJ_ROOM[b].damp, 1);
    song.g[G_DFDBK] = (int16_t)stj_to(song.g[G_DFDBK], STJ_ROOM[b].fb, 1);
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
    t->p[P_LRATE] = d->vc ? d->vr : 78;
    t->p[P_LFADE] = d->vib || d->vc ? 84 : 0;
    t->p[P_LPOL] = d->up;
    t->p[P_LPHASE] = d->up ? 96 : 0;                     /* (from the note itself) */
    stj_vc[k] = d->vc;
    t->p[P_LEVEL] = d->lvl;
    t->p[P_PAN] = d->pan;
    t->p[P_CHOR] = d->cho;
    stj_amp_set[k].type = d->amp;
    stj_amp_set[k].drive = d->drive;
    if (d->fm) {                                         /* (the ISR is the patch's only writer) */
        uint8_t v[FP_SIZE + 1u];
        fm6_unpack(STJ_FM[d->fm - 1u], v);
        fm6_set_patch(k, v);
        t->p[P_E7] = FM6_OWN;
        fm6_slot[k] = FM6_OWN;
    }
    t->eng_req = d->eng;
    stj_sends(k, 1);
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
        trk[0].eng_req = ENGI_DRUM;
        stj_sends(0, 1);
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
static uint32_t stj_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
/* part k's choice above the line; an arpeggio's: the one before it, for its sound */
static const stj_part_t *stj_part(uint32_t k)
{
    uint32_t i = stj.cur[k] < STJ_REAL[k] ? stj.cur[k] : stj.real[k];
    return k == 1u ? &STJ_BASS[i] : k == 2u ? &STJ_CHORD[i] : &STJ_LEAD[i];
}
static int stj_arp(uint32_t k) { return stj.cur[k] >= STJ_REAL[k]; }
static void stj_climb_on(uint32_t k, uint32_t was);
/* choice i on knob k */
static void stj_pick(uint32_t k, uint32_t i)
{
    uint32_t was = stj.cur[k];
    if (i >= STJ_COUNT[k])
        return;
    stj.cur[k] = (uint8_t)i;
    if (!k) {
        if (i || !stj.snd[0])
            stj_kit(i);                                  /* (Off keeps the kit: a fill still sounds) */
        if (i)
            stj.real[0] = (uint8_t)i;
        memset(&stj_bt, 0, sizeof stj_bt);               /* a new beat: as it was made */
        return;
    }
    if (i && i < STJ_REAL[k])
        stj.real[k] = (uint8_t)i;
    if (k != 3u || !stj.guest)
        stj_release(k);
    if (i || k == 3u)
        stj_sound(k, k == 3u && !i ? STJ_MOOD[stj.mood].alt_snd : stj_part(k)->snd);
    stj.len[k] = (uint8_t)(stj_arp(k) ? 16u : stj_len(stj_part(k)->pat));
    if (k == 3u)
        stj.len2 = (uint8_t)(stj_arp(3) ? 16u : stj_len(stj_part(3)->pat2));
    if (stj_arp(k) && was != STJ_REAL[k] && !(stj.fresh >> k & 1u)) {
        stj_climb_on(k, was);                            /* the stairs: from the notes that play now */
        return;
    }
    stj_kb[k].own = stj_kb[k].lit = 0;                   /* a new pattern: its own notes, on the keys in a moment */
    stj.fresh |= (uint8_t)(1u << k);
}
static void stj_mood(uint32_t m)
{
    uint32_t k;
    if (m >= STJ_NMOOD)
        return;
    stj.mood = (uint8_t)m;
    stj.home = STJ_MOOD[m].home;
    song.g[G_BPM] = STJ_MOOD[m].bpm;
    stj.bar = 0;
    for (k = 0; k < 4u; k++)
        stj_pick(k, STJ_MOOD[m].pick[k]);
    stj.sub = stj.fill = stj.end = stj.stut = stj.half = 0;
    stj.up = stj.upbars = 0;
    stj_mix_reset();
}
/* the start: mood m, and in it one of the parts that suit it for each knob, by the bits of r; now and then one of the
 * new sounds, which belong to no mood (bass and chords one start in four, lead one in eight) */
static void stj_surprise(uint32_t m, uint32_t r)
{
    uint32_t k;
    stj_mood(m);
    stj_pick(0, stj_suit(m, r % STJ_SUIT));
    for (k = 1, r /= STJ_SUIT; k < 4u; k++, r >>= 2)
        if (r & 3u)
            stj_pick(k, STJ_MOOD[m].suits[k][(r & 3u) - 1u]);
    for (k = 1; k < 4u; k++, r >>= 5)
        if (!(r & (k == 3u ? 7u : 3u)))
            stj_pick(k, STJ_NEW[k][0] + (r >> 2 & 7u) % STJ_NEW[k][1]);
}

/* -------------------------------------------------------- harmony --- */
static const stj_chord_t *stj_chord_at(uint32_t bar) { return &STJ_MOOD[stj.mood].chord[stj.end == 2u ? 0u : bar & 3u]; }
static const stj_chord_t *stj_chord(void) { return stj_chord_at(stj.bar); }
/* home + dq (quarter tones above home) in the octave that starts at MIDI note lo */
static int32_t stj_fold(int32_t dq, int32_t lo)
{
    int32_t q = stj.home * 2 + dq;
    while (q >= lo * 2 + 24)
        q -= 24;
    while (q < lo * 2)
        q += 24;
    return q;
}
static int32_t stj_tone_of(const stj_chord_t *h, uint32_t c)   /* '1' '3' '5' '6' '7' '8' above the chord's root */
{
    return c == '3' ? h->third : c == '5' ? h->fifth : c == '6' ? 18 : c == '7' ? 20 : c == '8' ? 24 : 0;
}
static int32_t stj_rung(int32_t r, int32_t lo)           /* rung r of the ladder, rung 0 = home at or above lo */
{
    const stj_mood_t *m = &STJ_MOOD[stj.mood];
    return stj_fold(0, lo) + r / m->nrung * 24 + m->rung[r % m->nrung];
}
/* from pitch q the shortest way to pitch class p (quarter tones), -12..11 */
static int32_t stj_way(int32_t q, int32_t p)
{
    int32_t d = (p - q) % 24;
    return d >= 12 ? d - 24 : d < -12 ? d + 24 : d;
}
/* the note of chord h nearest to q, at most max away, else q */
static int32_t stj_lean(int32_t q, const stj_chord_t *h, int32_t max)
{
    int32_t best = q, bd = max + 1, root = stj.home * 2 + h->root, i;
    for (i = 0; i < 3; i++) {
        int32_t d = stj_way(q, root + (i == 1 ? h->third : i == 2 ? h->fifth : 0));
        if ((d < 0 ? -d : d) < bd) {
            bd = d < 0 ? -d : d;
            best = q + d;
        }
    }
    return best;
}
/* the training wheels: the nearest pitch that fits over chord h (the ladder's, or the chord's own) */
static int32_t stj_safe(int32_t q, const stj_chord_t *h)
{
    const stj_mood_t *m = &STJ_MOOD[stj.mood];
    int32_t to = stj_lean(q, h, 12), bd = to < q ? q - to : to - q;
    uint32_t i;
    for (i = 0; i < m->nrung; i++) {
        int32_t d = stj_way(q, stj.home * 2 + m->rung[i]);
        if ((d < 0 ? -d : d) <= bd) {
            bd = d < 0 ? -d : d;
            to = q + d;
        }
    }
    return to;
}

/* ----------------------------------------------------------- a step --- */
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
static void stj_strike(uint32_t l, uint32_t c)            /* lane l's character c (stj_data.c) */
{
    static const uint8_t NOTE[3] = {36, 38, 42};
    uint32_t n = l < 3u ? NOTE[l] : 0u, v = 96;
    static const char MORE[] = "tuvwR";                  /* congas, claves, ride: on any lane */
    static const uint8_t MNOTE[5] = {62, 64, 75, 76, 51}, MVEL[5] = {84, 88, 84, 78, 58};
    if (c == '.')
        return;
    for (v = 0; MORE[v]; v++)
        if ((uint32_t)MORE[v] == c) {
            stj_hit(MNOTE[v], MVEL[v]);
            return;
        }
    v = 96;
    if (c == 'r')
        n = 37;
    else if (l == 2u) {
        n = c == 'o' ? 46u : 42u;
        v = c == 'X' ? 92u : c == 'g' ? 50u : 72u;
    } else if (l == 3u)
        n = c == 'c' ? 39u : c == 'r' ? 37u : c == 'b' ? 56u : c == 'h' ? 48u : c == 'm' ? 45u : c == 'l' ? 41u : 49u;
    else
        v = c == 'X' ? 118u : c == 'g' ? 48u : 98u;
    stj_hit(n, v);
    if (!l)
        stj.kick++;
}
/* a very fast song plays only every other of the beat's own hi-hats */
static int stj_thin(uint32_t l, uint32_t at) { return l == 2u && (at & 1u) && song.g[G_BPM] > 150; }
/* what the beat plays on lane l at step at, with his own changes */
static uint32_t stj_beat_at(uint32_t l, uint32_t at)
{
    const char *p = STJ_BEAT[stj.cur[0]].lane[l];
    uint32_t c = (uint8_t)p[at % stj_len(p)], b = 1u << (at & 15u);
    if (l < 3u && (stj_bt.on[l] & b))
        return c == '.' ? 'x' : c;
    return stj_thin(l, at) || (l < 3u && (stj_bt.off[l] & b)) ? '.' : c;
}
static uint32_t stj_beat_lit(uint32_t l)                 /* EDIT: the steps of a bar with a hit (in either bar of a longer beat) */
{
    const char *p = STJ_BEAT[stj.cur[0]].lane[l];
    uint32_t i, m = 0;
    for (i = 0; p[i]; i++)
        if (p[i] != '.' && !stj_thin(l, i))
            m |= 1u << (i & 15u);
    return (m & ~(uint32_t)stj_bt.off[l]) | stj_bt.on[l];
}
static uint32_t stj_beat_mine(void)                      /* how many steps he changed */
{
    uint32_t l, n = 0, m;
    for (l = 0; l < 3u; l++)
        for (m = (uint32_t)stj_bt.on[l] | (uint32_t)stj_bt.off[l] << 16; m; m &= m - 1u)
            n++;
    return n;
}
static void stj_beat_key(uint32_t l, uint32_t st)        /* a white key: the hit there goes, or comes */
{
    uint16_t b = (uint16_t)(1u << st);
    if (stj_beat_lit(l) & b) {
        stj_bt.on[l] &= (uint16_t)~b;
        if (stj_beat_lit(l) & b)
            stj_bt.off[l] |= b;
        return;
    }
    stj_bt.off[l] &= (uint16_t)~b;
    if (!(stj_beat_lit(l) & b))
        stj_bt.on[l] |= b;
}
static void stj_beat(uint32_t at)
{
    uint32_t l;
    for (l = 0; l < 4u; l++)
        stj_strike(l, stj_beat_at(l, at));
}
/* what part k's pattern does at a step of a bar: a character (stj_data.c); 'x' for an arpeggio's note */
static uint32_t stj_at(uint32_t k, uint32_t bar, uint32_t step)
{
    const char *s;
    if (stj_arp(k))
        return (step & 1u) && !stj_rq.speed[k] ? '-' : 'x';
    s = stj_part(k)->pat;
    step += bar * 16u;
    if (k == 3u && (step & 64u))                         /* the lead: four bars, then its answer */
        return (uint8_t)stj_part(3)->pat2[step & (stj.len2 - 1u)];
    return (uint8_t)s[step & (stj.len[k] - 1u)];
}
#define STJ_NOTE(c) ((c) != '-' && (c) != '.')
static uint32_t stj_steps(uint32_t k, uint32_t bar, uint32_t step)   /* how many steps the note there lasts */
{
    uint32_t n = 1, len = k == 3u ? 64u : stj.len[k];
    while (n < len && stj_at(k, bar, step + n) == '-')
        n++;
    return n;
}
static void stj_hold(uint32_t k, uint32_t n, uint32_t gate)   /* part k's note lasts n steps, the last one gate % */
{
    uint32_t len = stj_step_len(stj.step + n - 1u);
    stj.left[k] = (uint16_t)n;
    stj.off[k] = len * gate / 100u;
    if (stj.off[k] > len - CTL)
        stj.off[k] = len - CTL;
    if (k == 1u && trk[1].p[P_VOICE] == V_LEGATO && stj_at(1, stj.bar, stj.step + n) != '.')
        stj.off[k] = len + 2u * CTL;                     /* it slides: the next note lets it go */
}
/* the pitches of part k as the pattern has them (quarter tones), up to three; c is stj_at's */
static int stj_power(uint32_t k) { return k == 2u && stj_part(2)->shape == SHAPE_POWER; }
static uint32_t stj_plain(uint32_t k, uint32_t bar, uint32_t step, uint32_t c, int32_t *q)
{
    const stj_chord_t *h = stj_chord_at(bar);
    int32_t lo = stj_part(k)->lo;
    if (k == 1u) {
        q[0] = stj_fold(h->root, 28) + stj_tone_of(h, c);
        return 1;
    }
    if (k == 3u) {
        q[0] = c >= 'a' ? stj_rung((int32_t)c - 'a', 57) : c >= 'A' ? stj_rung((int32_t)c - 'A', 57)
             : stj_fold(h->root, 57) + stj_tone_of(h, c);
        if (c >= 'A' && (!(step & 7u) || stj_steps(3, bar, step) >= 4u))
            q[0] = stj_lean(q[0], h, 4);                 /* a long or strong note leans to the chord */
        return 1;
    }
    if (stj_power(2)) {
        q[0] = stj_fold(h->root, 40);
        if (c == 'x' || c == 'm' || c == 'j') {
            q[1] = q[0] + h->fifth;
            q[2] = q[0] + 24;
            return 3;
        }
        if (c == '6' || c == '7') {                      /* the boogie's two */
            q[1] = q[0] + stj_tone_of(h, c);
            return 2;
        }
        q[0] += stj_tone_of(h, c);                       /* one note of a riff */
        return 1;
    }
    if (c == 'j' && h->sev) {                            /* the bass has the root */
        lo = lo ? lo : 52;
        q[0] = stj_fold(h->root + h->third, lo);
        q[1] = stj_fold(h->root + h->fifth, lo);
        q[2] = stj_fold(h->root + h->sev, lo);
        return 3;
    }
    if (c == 'x' || c == 'm' || c == 'j') {              /* each note in the same octave: chords move by small steps */
        lo = lo ? lo : 52;
        q[0] = stj_fold(h->root, lo);
        q[1] = stj_fold(h->root + h->third, lo);
        q[2] = stj_fold(h->root + h->fifth, lo);
        return 3;
    }
    q[0] = stj_fold(h->root, lo ? lo : 45) + stj_tone_of(h, c);
    return 1;
}

/* ---------------------------------------------------- the light-up keys --- */
/* The keys show the notes of the part whose knob was turned last. A press adds a note to its pattern, or takes it out;
 * the rhythm stays. Every onset of the pattern keeps its own note while that is lit, else it goes to the nearest lit
 * one; the notes added take turns on some of the onsets (weave), so each of them is heard within the four bars. In a
 * chord an added note takes the place of the nearest of the upper two. No key lit: the part is silent.
 * Training wheels (OCT+): a key that does not fit lights the nearest one that does, and what sounds is moved to the
 * nearest note that fits the chord of the bar. OCT-: exactly the key pressed. */
#define STJ_KEY0 53                                      /* F3 */
static uint32_t stj_key_of(uint32_t k, int32_t q)        /* the key that shows pitch q of part k */
{
    int32_t n = (q >> 1) + 12 * stj_kb[k].up - STJ_KEY0;
    while (n < 0)
        n += 12;
    while (n > 26)
        n -= 12;
    return (uint32_t)n;
}
static int32_t stj_key_pitch(uint32_t k, uint32_t key, const stj_chord_t *h)
{
    int32_t n = STJ_KEY0 + (int32_t)key - 12 * stj_kb[k].up;   /* (exactly where it lies, also under the part's lowest) */
    while (stj_power(k) && n > 57)                       /* (a power chord's root) */
        n -= 12;
    return stj.free ? n * 2 : stj_safe(n * 2, h);
}
static int stj_rung_key(uint32_t key)                    /* a note of the ladder? */
{
    const stj_mood_t *m = &STJ_MOOD[stj.mood];
    uint32_t i;
    for (i = 0; i < m->nrung; i++)
        if (((stj.home * 2u + m->rung[i]) >> 1) % 12u == (STJ_KEY0 + key) % 12u)
            return 1;
    return 0;
}
static int stj_fits(uint32_t k, uint32_t key) { return (stj_kb[k].own >> key & 1u) || stj_rung_key(key); }
static uint32_t stj_count(uint32_t m)
{
    uint32_t n = 0;
    for (; m; m &= m - 1u)
        n++;
    return n;
}
static uint32_t stj_nth(uint32_t m, uint32_t i)          /* the i-th lit key of m */
{
    uint32_t k = 0;
    for (; k < 27u; k++)
        if ((m >> k & 1u) && !i--)
            break;
    return k;
}
static uint32_t stj_near(uint32_t m, uint32_t key)       /* the key of m nearest to key */
{
    uint32_t d;
    for (d = 0; d < 27u; d++) {
        if (key >= d && (m >> (key - d) & 1u))
            return key - d;
        if (key + d < 27u && (m >> (key + d) & 1u))
            return key + d;
    }
    return key;
}
static uint32_t stj_shown(uint32_t k, int32_t q)         /* the lit key pitch q sounds from: its own, one an octave off, the nearest */
{
    uint32_t key = stj_key_of(k, q), i, m = 0;
    if (stj_kb[k].lit >> key & 1u)
        return key;
    for (i = key % 12u; i < 27u; i += 12u)
        m |= 1u << i;
    m &= stj_kb[k].lit;
    return stj_near(m ? m : stj_kb[k].lit, key);
}
static int stj_chordal(uint32_t k, uint32_t c) { return k == 2u && !stj_power(2) && (c == 'x' || c == 'm' || c == 'j'); }
static void stj_weave4(uint32_t k, uint32_t from)        /* the four bars from step 0, or the lead's answer from 64 */
{
    uint32_t add = stj_kb[k].lit & ~stj_kb[k].own, a = stj_count(add), keep = stj_count(stj_kb[k].lit & stj_kb[k].own);
    uint32_t i, n = 0, t, acc = 0, turn = 0;
    for (i = from; i < from + 64u; i++) {
        uint32_t c = stj_at(k, i >> 4, i & 15u);
        n += STJ_NOTE(c);
    }
    t = n * a / (a + keep);                              /* its share, half at most, but every added note once */
    t = t > n / 2u ? n / 2u : t;
    t = t < a ? a : t;
    t = !keep || t > n ? n : t;
    for (i = from; i < from + 64u; i++) {
        uint32_t c = stj_at(k, i >> 4, i & 15u);
        if (!STJ_NOTE(c))
            continue;
        if (stj_chordal(k, c)) {                         /* (by the half bar) */
            stj_kb[k].weave[i] = (uint8_t)(1u + stj_nth(add, (i >> 3) % a));
            continue;
        }
        acc += t;
        if (acc >= n) {
            acc -= n;
            stj_kb[k].weave[i] = (uint8_t)(1u + stj_nth(add, turn++ % a));
        }
    }
}
static void stj_weave(uint32_t k)
{
    memset(stj_kb[k].weave, 0, sizeof stj_kb[k].weave);
    if (!(stj_kb[k].lit & ~stj_kb[k].own) || stj_arp(k))
        return;
    stj_weave4(k, 0);
    if (k == 3u)                                         /* (his notes play in both) */
        stj_weave4(3, 64);
}
/* STAIRS ARP: it climbs the lit keys. They begin as the notes that were lit before it (from Off: the chord's), keys he
 * presses come and go. Every bar each goes to the nearest note of the chord that is still free; when those are all lit, to
 * one of the ladder. The lights move with them: a lit key always plays. OCT-: a key he adds stays exactly where it is. */
static uint32_t stj_chord_keys(const stj_chord_t *h)   /* the keys with a note of chord h */
{
    int32_t root = stj.home * 2 + h->root;
    uint32_t i, j, m = 0;
    for (i = 0; i < 27u; i++)
        for (j = 0; j < 3u; j++)
            if (((uint32_t)(root + (j == 1u ? h->third : j ? h->fifth : 0)) >> 1) % 12u == (STJ_KEY0 + i) % 12u)
                m |= 1u << i;
    return m;
}
#define STJ_CLIMB 5u                                     /* a note moves so many keys at most */
static uint32_t stj_climb_to(uint32_t key, uint32_t chord, uint32_t taken)   /* where a note at key goes; 27: nowhere */
{
    uint32_t i, to = stj_near(chord & ~taken, key), m = 0;
    if ((chord & ~taken) && to + STJ_CLIMB >= key && to <= key + STJ_CLIMB)
        return to;
    for (i = 0; i < 27u; i++)
        m |= (uint32_t)stj_rung_key(i) << i;
    m &= ~taken;
    to = stj_near(m, key);
    return m && to + STJ_CLIMB >= key && to <= key + STJ_CLIMB ? to : 27u;
}
static uint32_t stj_climb(uint32_t k, uint32_t bar)      /* where the notes of part k's stairs are in this bar */
{
    uint32_t keys = stj_chord_keys(stj_chord_at(bar)), out = stj.free ? stj_kb[k].pin : 0u, m = stj_kb[k].base & ~out, i;
    out |= m & keys;                                     /* (those that fit stay) */
    for (i = 0, m &= ~keys; i < 27u; i++)
        if (m >> i & 1u) {
            uint32_t to = stj_climb_to(i, keys, out);
            out |= to < 27u ? 1u << to : 0u;
        }
    return out;
}
static void stj_climb_bar(uint32_t k)                    /* a new bar: the notes follow the chord, and the lights them */
{
    uint32_t keys = stj_chord_keys(stj_chord());
    if (keys != stj_kb[k].over)                          /* (the same one: they stay where he sees them) */
        stj_kb[k].lit = stj_climb(k, stj.bar);
    stj_kb[k].over = keys;
}
static int32_t stj_climb_pitch(uint32_t k, uint32_t key, const stj_chord_t *h)
{
    int32_t q = (STJ_KEY0 + (int32_t)key - 12 * stj_kb[k].up) * 2;
    return stj.free && (stj_kb[k].pin >> key & 1u) ? q : stj_chord_keys(h) >> key & 1u ? stj_lean(q, h, 12) : stj_safe(q, h);
}
static void stj_climb_up(uint32_t k)                     /* the octave of the stairs that begin with the chord */
{
    int32_t lo = k == 3u ? 57 : stj_part(2)->lo ? stj_part(2)->lo : 45;
    for (stj_kb[k].up = 0; lo + 12 * stj_kb[k].up < STJ_KEY0; stj_kb[k].up++)
        ;
}
static uint32_t stj_climb_chord(uint32_t k)              /* .. its four notes, the lowest first */
{
    uint32_t keys = stj_chord_keys(stj_chord_at(0)), m = 0, n;
    int32_t q = stj_fold(stj_chord_at(0)->root, k == 3u ? 57 : stj_part(2)->lo ? stj_part(2)->lo : 45);
    uint32_t i = stj_key_of(k, q);
    for (n = 0; i < 27u && n < 4u; i++)
        if (keys >> i & 1u) {
            m |= 1u << i;
            n++;
        }
    return m;
}
static void stj_climb_set(uint32_t k, uint32_t base, uint32_t pin)
{
    stj_kb[k].base = base;
    stj_kb[k].pin = pin;
    stj_kb[k].lit = stj_climb(k, stj.bar);
    stj_kb[k].over = stj_chord_keys(stj_chord());
    memset(stj_kb[k].weave, 0, sizeof stj_kb[k].weave);
}
static void stj_climb_on(uint32_t k, uint32_t was)       /* part k's stairs begin; was: its choice before */
{
    uint32_t m = was ? stj_kb[k].lit : 0u;
    if (!m) {
        stj_climb_up(k);
        m = stj_climb_chord(k);
    }
    stj_climb_set(k, m, 0);
    stj_kb[k].own = m;
}
/* a new pattern: the keys show its own notes over the four bars, the lead's over all eight */
static uint32_t stj_own(uint32_t k)
{
    uint32_t i, j, m = 0, seen[4] = {0};                 /* (bit per MIDI note) */
    int32_t q[3], lo = 999;
    stj_kb[k].up = 0;
    for (i = 0; stj.cur[k] && i < (k == 3u ? 128u : 64u); i++) {
        uint32_t c = stj_at(k, i >> 4, i & 15u), n = STJ_NOTE(c) ? stj_plain(k, i >> 4, i & 15u, c, q) : 0u;
        n = stj_power(k) && n ? 1u : n;                  /* (a power chord is one key: its root, the lowest) */
        for (j = 0; j < n; j++) {
            int32_t o = q[j] >> 1;
            seen[(o >> 5) & 3] |= 1u << (o & 31);
            lo = o < lo ? o : lo;
        }
    }
    if (lo == 999)
        return 0;
    while (lo + 12 * stj_kb[k].up < STJ_KEY0)
        stj_kb[k].up++;
    while (lo + 12 * stj_kb[k].up >= STJ_KEY0 + 12)
        stj_kb[k].up--;
    for (i = 0; i < 128u; i++)
        if (seen[i >> 5] >> (i & 31u) & 1u)
            m |= 1u << stj_key_of(k, (int32_t)i * 2);
    return m;
}
static void stj_fresh(uint32_t k)
{
    uint32_t put = stj.put >> k & 1u, v = put ? stj_in.lit[k] : STJ_AS_MADE;   /* an opened song: his keys */
    stj.put &= (uint8_t)~(1u << k);
    if (!k)
        return;
    if (stj_arp(k)) {
        uint32_t c = stj.cur[k], pin, len = stj.len[k];
        if (put && v == STJ_AS_MADE) {
            stj_climb_on(k, 0);
            return;
        }
        stj.cur[k] = stj.real[k];                        /* (what the pattern above the line would light) */
        stj.len[k] = (uint8_t)stj_len(stj_part(k)->pat);
        if (k == 3u)
            stj.len2 = (uint8_t)stj_len(stj_part(3)->pat2);
        stj_kb[k].lit = stj_own(k);
        stj.cur[k] = (uint8_t)c;
        stj.len[k] = (uint8_t)len;
        if (!put) {
            stj_climb_on(k, 1);
            return;
        }
        if (v >> STJ_LIT_UP)
            stj_kb[k].up = (int8_t)clamp((int32_t)(v >> STJ_LIT_UP) - 4, -3, 4);
        else
            stj_climb_up(k);
        v &= 0x7FFFFFFu;
        pin = stj.free ? v & ~stj_chord_keys(stj_chord_at(0)) : 0u;
        stj_climb_set(k, v, pin);
        stj_kb[k].own = v;
        return;
    }
    stj_kb[k].own = stj_kb[k].lit = stj_own(k);
    if (v != STJ_AS_MADE)
        stj_kb[k].lit = v & 0x7FFFFFFu;
    stj_weave(k);
}
static uint32_t stj_keep(uint32_t k)                     /* part k's keys as a saved song has them */
{
    if (stj_arp(k))
        return stj_kb[k].base | (uint32_t)(stj_kb[k].up + 4) << STJ_LIT_UP;
    return stj_kb[k].lit == stj_kb[k].own ? STJ_AS_MADE : stj_kb[k].lit;
}
/* .. and what sounds: the pattern's own pitches q[0..n) through the keys */
static uint32_t stj_touched(uint32_t k, uint32_t bar, uint32_t step, uint32_t c, int32_t *q, uint32_t n)
{
    uint32_t lit = stj_kb[k].lit, w = stj_kb[k].weave[(bar & (k == 3u ? 7u : 3u)) * 16u + (step & 15u)], i, m = 0;
    const stj_chord_t *h = stj_chord_at(bar);
    int32_t p;
    if (lit == stj_kb[k].own)
        return n;
    if (!lit)
        return 0;
    if (!stj_chordal(k, c)) {                            /* one note, or one with its fifth: all of it moves */
        if (!w && (lit >> stj_key_of(k, q[0]) & 1u))
            return n;
        p = stj_key_pitch(k, w ? w - 1u : stj_near(lit, stj_key_of(k, q[0])), h);
        for (i = 1; i < n; i++)
            q[i] += p - q[0];
        q[0] = p;
        return n;
    }
    p = q[0];
    for (i = 0; i < n; i++)
        if (lit >> stj_key_of(k, q[i]) & 1u)
            q[m++] = q[i];
    if (!m || w) {
        int32_t v = stj_key_pitch(k, w ? w - 1u : stj_near(lit, stj_key_of(k, p)), h);
        if (m == 3u) {                                   /* in place of the third or the fifth, the nearer */
            int32_t a = q[1] - v, b = q[2] - v;
            a = a < 0 ? -a : a;
            b = b < 0 ? -b : b;
            m = a <= b ? 1u : 2u;
            q[m] = v;
            return 3;
        }
        for (i = 0; i < m && q[i] != v; i++)
            ;
        if (i == m)
            q[m++] = v;
    }
    return m;
}
/* the stairs: the i-th note of an arpeggio over n notes, 0 the lowest. Wave: up and down again, each end once. Skip:
 * 1 3 2 4 3 5 4 2 for five, two up and one back; its length always fits the beat (4 n - 12) */
static uint32_t stj_stair(uint32_t a, uint32_t i, uint32_t n)
{
    if (n < 2u)
        return 0;
    if (a == ARP_RANDOM)                                 /* (never the same one twice) */
        return stj.dice = (uint8_t)((stj.dice + 1u + (rng() >> 8) % (n - 1u)) % n);
    if (a == ARP_WAVE) {
        i %= 2u * n - 2u;
        return i < n ? i : 2u * n - 2u - i;
    }
    if (a == ARP_SKIP && n > 2u) {
        i &= n == 3u ? 3u : 0xFFFFu;
        if (n == 3u)
            return i == 0u ? 0u : i == 2u ? 1u : 2u;
        i %= 4u * n - 12u;
        if (i < 2u * n - 4u)
            return i / 2u + (i & 1u) * 2u;
        i -= 2u * n - 4u;
        return n - 2u - i / 2u - (i & 1u) * 2u;
    }
    return a == ARP_DOWN ? n - 1u - i % n : i % n;
}
/* .. through the lit keys */
static int32_t stj_arp_note(uint32_t k, uint32_t bar, uint32_t step, uint32_t half)
{
    uint32_t lit = stj_kb[k].lit, speed = stj_rq.speed[k], i = speed > 1u ? step * 2u + half : speed ? step : step >> 1;
    i += bar * (8u << (speed > 1u ? 2u : speed));        /* (it runs on over the bar line) */
    return stj_climb_pitch(k, stj_nth(lit, stj_stair(stj_rq.arp[k], i, stj_count(lit))), stj_chord_at(bar));
}

static void stj_part_step(uint32_t k, uint32_t half)      /* half 1: the stairs' second note in a step (x4) */
{
    const stj_part_t *p = stj_part(k);
    uint32_t c = stj_at(k, stj.bar, stj.step), n, i, old = 0;
    uint32_t vel = ((stj.step & 3u) ? 92u : 108u) - STJ_SND[p->snd].soft;
    int32_t q[3];
    if (!stj.cur[k] || !STJ_NOTE(c) || (k == 3u && stj.guest))
        return;
    if (stj_arp(k)) {
        if (!stj.step && !half)
            stj_climb_bar(k);
        n = stj_kb[k].lit != 0u;
        q[0] = n ? stj_arp_note(k, stj.bar, stj.step, half) : 0;
    } else
        n = stj_touched(k, stj.bar, stj.step, c, q, stj_plain(k, stj.bar, stj.step, c, q));
    if (n && k != 2u && trk[k].p[P_VOICE] == V_LEGATO) { /* the new note first, then the old one goes: a slide */
        old = stj.n[k] ? stj.note[k][0] : 0u;
        stj.n[k] = 0;
    } else
        stj_release(k);
    if (!n)
        return;
    stj_hold(k, stj_steps(k, stj.bar, stj.step), k == 2u && c == 'm' ? 60u : p->gate);
    if (stj_arp(k) && stj_rq.speed[k] > 1u) {            /* half a step long */
        uint32_t len = stj_step_len(stj.step) / 2u;
        stj.off[k] = clamp((int32_t)(len * p->gate / 100u), CTL, (int32_t)len - CTL);
        if (!half)
            stj.sub |= (uint8_t)(1u << k);
    }
    if (k == 2u) {
        if (STJ_SND[p->snd].eng == E_PHYS)               /* the hand on the strings */
            trk[2].p[P_E3] = c == 'm' ? 62 : STJ_SND[p->snd].e[3];
        vel -= c == 'm' ? 14u : 0u;
    } else if (k == 3u) {
        stj.bend = c >= 'A' && c <= 'O' ? -512 : 0;      /* (stj_guest slides it up) */
        midi_bend_q8[3] = stj.bend;
    }
    for (i = 0; i < n; i++)
        stj_add(k, q[i], vel);
    if (old && old != stj.note[k][0])
        trk_note_off(&trk[k], old);
}

/* the whole band on one chord: the tape that spins up again (short) and the last chord (long) */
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
            int32_t q[3];
            uint32_t i, n = stj_plain(2, stj.bar, 0, 'x', q);
            if (STJ_SND[stj_part(2)->snd].eng == E_PHYS)
                trk[2].p[P_E3] = STJ_SND[stj_part(2)->snd].e[3];
            for (i = 0; i < n; i++)
                stj_add(2, q[i], 118u - STJ_SND[stj_part(2)->snd].soft);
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
    stj.sub = stj.fill = stj.end = stj.crash = stj.stut = stj.half = stj.tape = stj.wind = 0;
    stj.up = stj.upbars = 0;
    stj_rq.act = 0;
    stj_rq.lift = 0;
}

/* ------------------------------------------------- Lift and Stutter --- */
/* a new bar: the Lift that waits (on bar 1), or the end of one. Notes that sound on over the bar line move with the band */
static void stj_lift(void)
{
    uint32_t k, i, v = stj_rq.lift, was = stj.up;
    int32_t d;
    if (stj.bar & 3u)                                    /* it waits for bar 1 of the four chords, and goes round with them */
        v = 0;
    else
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
        uint32_t n = stj.n[k];
        if ((k == 3u && stj.guest) || stj_at(k, stj.bar, 0) != '-')
            continue;                                    /* (it ends here, or starts anew) */
        for (i = 0; i < n; i++) {
            uint32_t o = stj.note[k][i];
            int32_t q = (int32_t)o * 2 + ((stj_qt[k][o >> 5] >> (o & 31u)) & 1u);
            trk_note_off(&trk[k], o);
            stj.note[k][i] = (uint8_t)stj_q_on(k, q + d, 96);
        }
    }
}
/* Stutter: the band plays step `at` of this bar again; at 1 only the drums */
static void stj_again(uint32_t at, uint32_t gate)
{
    uint32_t k, s = stj.step;
    stj_beat((uint32_t)stj.bar * 16u + at);
    if (at)
        return;
    stj.step = 0;
    for (k = 1; k < 4u; k++) {
        stj_part_step(k, 0);
        if (stj.n[k]) {
            stj.left[k] = s < 8u ? 2u : 1u;
            stj.off[k] = stj_step_len(s < 8u ? s + 1u : s) * gate / 8u;
        }
    }
    stj.step = (uint8_t)s;
    stj.sub = 0;
}

static void stj_give(void);
/* the waiting choices: patterns on a beat, a mood or a saved song on a bar */
static void stj_take(int bar)
{
    uint32_t k, v;
    if (bar && (v = stj_rq.mood) != STJ_NONE) {
        stj_rq.mood = STJ_NONE;
        stj_mood(v);
        stj.crash = song.playing;
    }
    if (bar && stj_rq.swap) {
        stj_rq.swap = 0;
        stj_give();
        stj.crash = song.playing;
    }
    if (stj_rq.mood != STJ_NONE || stj_rq.swap)
        return;                                          /* (a mood brings its own four: they wait behind it) */
    for (k = 0; k < 4u; k++)
        if ((v = stj_rq.pick[k]) != STJ_NONE) {
            stj_rq.pick[k] = STJ_NONE;
            if (v < STJ_REAL[k] && v != (stj_arp(k) ? stj.real[k] : stj.cur[k]))
                stj_mix_set[k].tone = 0;                 /* a new instrument starts with its own clean sound */
            stj_pick(k, v);
        }
}

/* Autoplay (SEQ): on bar 1 of the four chords, the first time within five bars, then every eight, one part gets another
 * choice that suits the mood, or now and then one of the sounds that belong to no mood. After half a minute it slips into
 * another song (stj_rq.next: the UI knows which he likes): over the four chords the tempo moves to the new one's, then the
 * new song starts, in the key that plays now. Any touch ends it (stj_ui.c) */
static void stj_auto(void)
{
    uint32_t k, i, v = 0, r;
    if (!(stj.bar & 3u) && stj_rq.next != STJ_NONE) {
        if (stj.glide) {
            k = stj.home;
            if (stj_rq.next < STJ_NMOOD)
                stj_mood(stj_rq.next);
            else
                stj_give();
            stj.home = (uint8_t)k;
            stj_rq.next = STJ_NONE;
            stj.glide = 0;
            stj.autot = 0;
            stj.autoin = 8;
            stj.autok = 4;
            stj.auton++;
            return;
        }
        if (stj.autot >= STJ_SONG_S * FS) {
            stj.from = (uint8_t)song.g[G_BPM];
            stj.to = stj_rq.next < STJ_NMOOD ? STJ_MOOD[stj_rq.next].bpm : stj_in.bpm;
            stj.glide = 1;
        }
    }
    if (stj.glide)
        return;
    if (!stj.autoin)                                     /* it was just switched on */
        stj.autoin = (uint8_t)(5u - (stj.bar & 3u));
    if (--stj.autoin)
        return;
    stj.autoin = 8;
    r = rng() >> 4;
    k = stj.autok > 3u ? r & 3u : (stj.autok + 1u + r % 3u) & 3u;   /* never the same part twice */
    if (k == 3u && stj.guest)
        k = (stj.autok + 1u) % 3u;
    for (i = 0; i < 8u && (!v || v == stj.cur[k]); i++) {
        const stj_mood_t *m = &STJ_MOOD[stj.mood];
        r = rng() >> 4;
        v = !k ? stj_suit(stj.mood, r % STJ_SUIT) : !(r & 3u) ? STJ_NEW[k][0] + (r >> 2) % STJ_NEW[k][1]
          : (r >> 2 & 3u) ? m->suits[k][(r >> 2 & 3u) - 1u] : m->pick[k];
    }
    stj_rq.pick[k] = (uint8_t)v;                         /* (stj_take has it in a moment) */
    stj.autok = (uint8_t)k;
    stj.auton++;
}

/* step stj.step of bar stj.bar starts */
static void stj_step(void)
{
    uint32_t k, a;
    stj.sub = 0;
    if (stj.glide)                                       /* (autoplay, on the way to another song) */
        song.g[G_BPM] = (int16_t)(stj.from + ((int32_t)stj.to - stj.from) * (int32_t)((stj.bar & 3u) * 16u + stj.step) / 64);
    if (!stj.step) {                                     /* a bar line */
        if (stj.end == 2u) {
            stj_stop();
            return;
        }
        if (stj.fill || stj.stut)
            stj.crash = 1;                               /* back in with a crash */
        stj.fill = stj.stut = stj.half = 0;
        if (stj.end == 1u)
            stj.end = 2;
        if (!(stj.bar & 7u))
            stj.crash = 1;
    }
    if (!(stj.step & 3u) && !stj.tape) {                 /* a beat (while the tape stops everything waits for the bar) */
        if (!stj_rq.autop) {
            stj.autoin = stj.glide = 0;
            stj.autot = 0;
        } else if (!stj.step && !stj.end)
            stj_auto();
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
        if (a & (STJ_END_B | STJ_FILL_B))
            stj.stut = stj.half = 0;                     /* (the latest button counts) */
        if (!stj.step && (a & STJ_BAR_B)) {
            if (a & STJ_TAPE_B)
                stj.tape = 1;
            else
                stj.stut = 1;
            a = 0;
        }
        if (a & STJ_END_B) {
            stj.end = stj.step ? 1u : 2u;                /* a fill up to the bar line, then the last chord */
            if (stj.step) {
                stj.fill = 1;
                stj.nfill = (uint8_t)((stj.nfill + 1u) % NELEM(STJ_FILL));
            }
        } else if (a & STJ_FILL_B) {
            stj.fill = 1;
            stj.nfill = (uint8_t)((stj.nfill + 1u) % NELEM(STJ_FILL));
        }
        if (stj.end == 2u && !stj.step)
            stj_tutti(16);
    }
    if (stj.end == 2u)
        return;
    if (stj.stut) {                                      /* 0 1 0 1 0 1 0 1, then 0 0 0 0, then twice as fast */
        stj.crash = 0;
        stj.half = stj.step >= 12u;
        stj_again(stj.step < 8u ? stj.step & 1u : 0u, stj.half ? 3u : 6u);
        return;
    }
    if (stj.fill)
        for (k = 0; k < 4u; k++)
            stj_strike(k, (uint8_t)STJ_FILL[stj.nfill][k][stj.step]);
    else {
        if (stj.crash && (stj.cur[0] || stj_beat_mine()))
            stj_hit(49, 100);
        stj_beat((uint32_t)stj.bar * 16u + stj.step);
    }
    stj.crash = 0;
    for (k = 1; k < 4u; k++)
        stj_part_step(k, 0);
}

/* ----------------------------------------------------------- the keys --- */
/* the training wheels go on again: a lit note that does not fit moves to the nearest dark key that does */
static uint32_t stj_fitting(uint32_t k, uint32_t key, uint32_t lit)
{
    uint32_t i, m = 0;
    for (i = 0; i < 27u; i++)
        m |= (uint32_t)(stj_fits(k, i) && !(lit >> i & 1u)) << i;
    return m ? stj_near(m, key) : 255u;
}
static void stj_climb_key(uint32_t k, uint32_t key)      /* the stairs: a lit key goes, a dark one comes */
{
    uint32_t lit = stj_kb[k].lit, pin = stj.free ? stj_kb[k].pin : 0u, to;
    if (lit >> key & 1u)
        pin &= ~(1u << key);
    else if (stj.free)
        pin |= 1u << key;
    else if ((to = stj_climb_to(key, stj_chord_keys(stj_chord()), lit)) < 27u)
        key = to;
    else
        return;
    stj_kb[k].base = stj_kb[k].lit = lit ^ 1u << key;    /* (from here on the notes are as he sees them now) */
    stj_kb[k].pin = pin;
}
static void stj_tidy(uint32_t k)
{
    uint32_t i, to, lit = stj_kb[k].lit;
    if (stj_arp(k)) {
        stj_climb_set(k, lit, 0);
        return;
    }
    for (i = 0; i < 27u; i++)
        if ((stj_kb[k].lit >> i & 1u) && !stj_fits(k, i)) {
            lit &= ~(1u << i);
            to = stj_fitting(k, i, lit);
            lit |= to < 27u ? 1u << to : 0u;
        }
    stj_kb[k].lit = lit;
    stj_weave(k);
}
static void stj_keys(void)
{
    uint32_t cur = fm1_in.notes & 0x7FFFFFFu, dn = cur & ~stj.keys, k = stj_rq.part & 3u, i, to;
    for (i = 1; i < 4u; i++)                             /* one part a block: new patterns, the wheels on again */
        if (stj.fresh >> i & 1u) {
            stj.fresh &= (uint8_t)~(1u << i);
            stj_fresh(i);
            return;                                      /* (a key pressed now waits for the next block) */
        }
    if (stj.free && !stj_rq.free) {
        stj.free = 0;
        for (i = 1; i < 4u; i++)
            stj_tidy(i);
    }
    stj.free = stj_rq.free;
    stj.keys = cur;
    if (stj_rq.deaf)
        return;
    if (stj_rq.edit && !kb_boot_hold) {                  /* EDIT: the white keys are the bar's 16 steps */
        for (i = to = 0; i < 27u; i++) {
            if (!(0x5AD5AD5u >> i & 1u))
                continue;
            if (dn >> i & 1u)
                stj_beat_key(stj_rq.edit - 1u, to);
            to++;
        }
        return;
    }
    if (kb_boot_hold || !k || !stj.cur[k] || !dn)        /* (under the start screen, Beat, a part that is off: nothing) */
        return;
    for (i = 0; i < 27u; i++) {
        if (!(dn >> i & 1u))
            continue;
        if (stj_arp(k)) {
            stj_climb_key(k, i);
            continue;
        }
        to = stj.free || stj_fits(k, i) || (stj_kb[k].lit >> i & 1u) ? i : stj_fitting(k, i, stj_kb[k].lit);
        if (to <= 26u)
            stj_kb[k].lit ^= 1u << to;
    }
    if (!stj_arp(k))
        stj_weave(k);
    if (!stj_kb[k].lit && !(k == 3u && stj.guest))
        stj_release(k);                                  /* all out: silent at once */
}
static void stj_guest_on(void)
{
    if (!stj.guest)
        stj_release(3);
    stj.guest = 1;
    stj.quiet = 0;
}
static void stj_guest(uint32_t n)
{
    uint32_t k, midi = 0;
    if (stj.guest) {                                     /* two seconds after the last note the pattern may come back */
        for (k = 0; k < NVOICE; k++)
            midi |= trk[3].v[k].gate;
        stj.quiet = midi ? 0u : stj.quiet + n;
        if (stj.quiet > 2u * FS && (!song.playing || !stj.step)) {
            stj.guest = 0;
            stj.bend = 0;
        }
    }
    if (stj.bend) {                                      /* a pattern's bent note slides up: ~0.15 s */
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
/* everything back: nothing waits, nothing sounds, every sound set afresh */
static void stj_wipe(void)
{
    uint32_t k;
    for (k = 0; k < 4u; k++)
        stj_rq.pick[k] = STJ_NONE;
    stj_rq.mood = STJ_NONE;
    stj_rq.act = 0;
    stj_rq.lift = 0;
    stj.up = stj.upbars = stj.tape = stj.wind = 0;
    stj_quiet_all();
    memset(stj.snd, 0xFF, sizeof stj.snd);               /* (whatever became of it) */
    stj.snd[0] = 0;
    stj.guest = 0;
    stj_rq.free = stj.free = 0;                          /* (the training wheels too) */
    stj_rq.swap = 0;
    for (k = 0; k < 4u; k++)
        stj_rq.arp[k] = stj_rq.speed[k] = 0;
}
static void stj_give(void)                               /* the song in stj_in (stj_save.c has checked its values) */
{
    const stj_song_t *r = &stj_in;
    uint32_t k;
    stj_mood(r->mood);
    for (k = 0; k < 4u; k++) {
        if (r->real[k])
            stj_pick(k, r->real[k]);                     /* (the sound of the stairs, the kit of a beat that is Off) */
        stj_pick(k, r->pick[k] == STJ_ARP_PICK ? STJ_REAL[k] : r->pick[k]);
        stj_mix_set[k].vol = r->vol[k];
        stj_mix_set[k].tone = r->tone[k];
        stj_space_set.part[k] = r->space[k];
        stj_rq.arp[k] = r->arp[k];
        stj_rq.speed[k] = r->speed[k];
    }
    stj_space_set.band = r->band;
    stj_rq.free = stj.free = r->free & 1u;
    if (r->free >> 1)
        stj.home = (uint8_t)((r->free >> 1) - 1u);
    song.g[G_BPM] = r->bpm;
    memcpy(stj_bt.on, r->on, sizeof stj_bt.on);
    memcpy(stj_bt.off, r->off, sizeof stj_bt.off);
    stj.put = 14;                                        /* the keys: in the next blocks (stj_fresh) */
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
        stj_wipe();
        stj_mood(stj.mood);
    }
    if (stj_rq.open) {
        stj_rq.open = 0;
        stj_stop();
        stj_wipe();
        stj_give();
    }
    for (i = 0; i < NTRK; i++)
        engine_block(&trk[i]);
    if (stj_rq.play && !stj.put) {                       /* (an opened song: when its keys are there) */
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
    stj_space();
    stj_keys();
    stj_guest(n);
    stj_midi();
    len = stj_step_len(stj.step);
    for (k = 1; k < 4u; k++)                             /* notes that end inside this block */
        if (stj.n[k] && stj.left[k] <= 1u) {
            if (stj.off[k] <= n)
                stj_release(k);
            else
                stj.off[k] -= n;
        }
    if (!song.playing || stj.wind)
        return;
    song.tick++;
    stj.pos += n;
    stj.autot += stj_rq.autop ? n : 0u;
    if (stj.half && stj.pos >= len / 2u) {
        stj.half = 0;
        stj_again(0, 3);
    }
    if (stj.sub && stj.pos >= len / 2u && stj.pos < len) {
        uint32_t m = stj.sub;
        stj.sub = 0;
        for (k = 2; k < 4u; k++)
            if ((m >> k & 1u) && stj_arp(k) && stj_rq.speed[k] > 1u)
                stj_part_step(k, 1);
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
 * it sinks in pitch and speed and stands still; then, in the bar's last six 1/16, somebody lets go: the band's chord
 * spins up from nothing to full speed. The player's own clock slows down with it, so the bar is counted here in real
 * time; at its end the band is back on the next bar line, with a crash. mix_block always
 * makes whole blocks (the envelopes count them): a block waits in tb and is read at the tape's speed, never faster than
 * it is made, so this costs no more than plain playing. */
#define STJ_WIND 6u                                      /* the spin-up, 1/16 */
static struct {
    uint32_t t, len, stop;           /* samples into the bar, the bar, where the spin-up starts */
    uint32_t r, ph;                  /* the next sample in tb; the place between s0 and s1, 1/65536 */
    int32_t s0[2], s1[2], g;         /* .. ; the level, Q15 */
    int32_t tb[2 * CTL];
    uint8_t on, up;                  /* .. ; 1 it spins up, or did in the last block */
} stj_tp;
static void stj_tape(int32_t *out, uint32_t n)           /* mix_block, or the tape; n is CTL */
{
    uint32_t i, k;
    int32_t u, sp, g, dg;
    if (stj_tp.on && (!stj.tape || stj_rq.play || stj_rq.home || panic_req)) {
        stj_tp.on = stj_tp.up = 0;                       /* STOP, HOME: at once */
        stj.tape = stj.wind = 0;
    }
    if (stj_tp.on && stj_tp.t >= stj_tp.len) {           /* the bar is over: the player to the end of it */
        stj_tp.on = 0;
        stj.tape = stj.wind = 0;
        for (k = 1; k < 4u; k++)
            if (k != 3u || !stj.guest)
                stj_release(k);
        stj.step = 15;
        stj.pos = stj_step_len(15) - n;
        stj.crash = 1;
    }
    if (!stj_tp.on) {
        mix_block(out, n);
        if (stj_tp.up) {                                 /* from the tape to the band without a click */
            stj_tp.up = 0;
            for (k = 0; k < 2u; k++) {
                int32_t j = (stj_tp.s1[k] - out[k]) / (int32_t)n;
                for (i = 0; i < n; i++)
                    out[2u * i + k] += j * (int32_t)(n - i);
            }
        }
        if (stj.tape) {                                  /* it starts after this block */
            for (stj_tp.len = 0, i = 0; i < 16u; i++)
                stj_tp.len += stj_step_len(i);
            stj_tp.stop = stj_tp.len - STJ_WIND * stj_step_len(14);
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
    if (!stj_tp.up && stj_tp.t >= stj_tp.stop) {         /* let go: the band's chord spins up */
        stj_tp.up = 1;
        stj.wind = 1;                                    /* (the player waits for the 1) */
        for (k = 0; k < NTRK; k++)                       /* nothing sounds now: every voice is free for it */
            if (k != 3u || !stj.guest)
                for (i = 0; i < NVOICE; i++)
                    trk[k].v[i].active = trk[k].v[i].gate = trk[k].v[i].stage = 0;
        stj.step = 15;
        stj.pos = 0;
        stj_tutti(1);
        for (k = 1; k < 4u; k++)                         /* it lasts as long as the spin-up */
            stj.off[k] *= STJ_WIND / 2u;
        stj_tp.r = CTL;
    }
    if (stj_tp.up) {
        u = (int32_t)((stj_tp.t - stj_tp.stop) * 256u / ((stj_tp.len - stj_tp.stop) / 128u + 1u));   /* 0 .. 1, Q15 */
        u = u > 32767 ? 32767 : u;
        sp = u * 2;
        g = clamp(u * 3, 0, 32767);
    } else {
        k = stj_tp.stop / 100u;
        u = stj_tp.t < 90u * k ? 32768 - (int32_t)(stj_tp.t * 128u / (90u * k / 256u + 1u)) : 0;   /* 1 .. 0, Q15 */
        u = u < 0 ? 0 : u;
        sp = (u * 4 + ((u * (u >> 3)) >> 12)) * 2 / 5;   /* the speed, Q16: about u to the 1.15 */
        g = clamp(u * 7 + (u >> 1), 0, 32767);           /* the last 12 % fade out */
    }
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
/* ------------------------------------------------------------- Wobble --- */
/* The song under a hand that rocks the record a little, quickly, for as long as the button is held: it plays on at its
 * full sound, and the needle falls a few ms behind what is played now and catches up again, over and over. The way is short,
 * so the pitch moves by about 2 semitones only and the tune and the drums stay what they are (a longer way at 0.4 to 1.6 x
 * bent every note by more than half an octave: a scratch, not the song). The recording (sl_buf, here 44.1 kHz stereo, all
 * the highs) runs all the time. Let go, it is where the song is, on the beat. */
#define STJ_WOB_BACK 200u                                /* how far behind, samples */
#define STJ_WOB_MS 62u                                   /* one way */
static struct {
    uint32_t w, t, len, i, rnd;      /* the next frame; samples into the stroke, its length, strokes so far */
    int32_t p, a, d, mix;            /* the place behind the newest, Q15 frames (<= 0); start, way, frames; the level, Q15 */
} stj_wb;
static void stj_wobble(int32_t *out, uint32_t n)
{
    int16_t *b = &sl_buf[0][0];
    uint32_t i, k, w0 = stj_wb.w, r;
    int32_t p1, st, dm, u, uu, pos;
    if (!stj_rq.wob && !stj_wb.mix) {
        stj_wb.p = 0;
        stj_wb.i = stj_wb.t = stj_wb.len = 0;
    }
    for (i = 0; i < n; i++, stj_wb.w = (stj_wb.w + 1u) & 8191u)
        for (k = 0; k < 2u; k++)
            b[2u * stj_wb.w + k] = (int16_t)clamp(out[2u * i + k], -32768, 32767);
    if (!stj_rq.wob && !stj_wb.mix)
        return;
    if (stj_wb.t >= stj_wb.len) {
        stj_wb.rnd = stj_wb.rnd * 1664525u + 1013904223u;
        r = stj_wb.rnd >> 24;
        stj_wb.a = stj_wb.p >> 15;                       /* back, then to the song again; no two quite alike (8 %) */
        stj_wb.d = (stj_wb.i++ & 1u ? 0 : -(int32_t)(STJ_WOB_BACK * (30u + (r & 3u)) / 32u)) - stj_wb.a;
        stj_wb.len = STJ_WOB_MS * (42u + (r >> 6));
        stj_wb.t = 0;
    }
    stj_wb.t += n;
    u = (int32_t)((stj_wb.t < stj_wb.len ? stj_wb.t : stj_wb.len) * 32768u / stj_wb.len);
    uu = (u * u) >> 15;
    p1 = stj_wb.a * 32768 + stj_wb.d * ((uu * (98304 - 2 * u)) >> 15);
    st = ((int32_t)n * 32768 + p1 - stj_wb.p) / (int32_t)n;
    dm = stj_rq.wob ? 256 : -128;
    pos = stj_wb.p;
    for (i = 0; i < n; i++) {
        uint32_t f = w0 - 1u + (uint32_t)(pos >> 15);
        const int16_t *x = b + 2u * (f & 8191u), *y = b + 2u * ((f + 1u) & 8191u);
        int32_t q = (pos & 32767) >> 1;
        pos += st;
        stj_wb.mix = clamp(stj_wb.mix + dm, 0, 32767);
        for (k = 0; k < 2u; k++) {
            int32_t z = x[k] + (((y[k] - x[k]) * q) >> 14), o = clamp(out[2u * i + k], -32768, 32767);
            out[2u * i + k] = ((z * (stj_wb.mix >> 1)) >> 14) + ((o * ((32767 - stj_wb.mix) >> 1)) >> 14);
        }
    }
    stj_wb.p = p1;
}
static void stj_out(int32_t *out, uint32_t n)            /* audio.c calls this instead of mix_block */
{
    static int32_t g = 32767;                            /* stj_rq.hush: silent within 6 ms, the echoes too */
    uint32_t i;
    stj_tape(out, n);
    stj_wobble(out, n);
    if (g == 32767 && !stj_rq.hush)
        return;
    for (i = 0; i < n; i++) {
        g = stj_rq.hush ? (g > 128 ? g - 128 : 0) : (g < 32639 ? g + 128 : 32767);
        out[2u * i] = (clamp(out[2u * i], -32768, 32767) * g) >> 15;
        out[2u * i + 1u] = (clamp(out[2u * i + 1u], -32768, 32767) * g) >> 15;
    }
}
