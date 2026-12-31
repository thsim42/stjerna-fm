/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: the music data. Sounds, patterns and moods, all written for this project (no recordings, no tunes taken
 * from anyone). stj_song.c plays it, stj_ui.c shows the names.
 *
 * HARMONY. Pitches are in quarter tones (24 to the octave; 2 = a semitone), so "Weird" can use the notes between the
 * keys. A mood has a home note, a chord for each of its four bars and a ladder: the notes that fit over all its chords.
 * No pattern names a note: they say "the chord's fifth" or "rung 4 of the ladder", so any beat, bass, chord and lead
 * pattern fit together in every mood.
 *
 * PATTERNS are strings, one character per 1/16 step, 16 (a bar), 32 or 64 long. '-' holds, '.' is silence.
 *   beat    four strings (kick, snare, hat, more), all of one length.
 *           x hit, X loud, g quiet; hat: o open; more: c clap, r rim, b bell, h m l toms, C crash
 *   bass    1 3 5 the chord's notes, 8 the octave, 6 7 the boogie's two notes between 5 and 8
 *           on any lane: t u congas, v w claves, R ride
 *   chords  x the chord, j its third, fifth and seventh (x in a mood without sevenths), m the chord damped with the hand, 1 3 5 8 one note of it (a picked chord); power chords only:
 *           6 7 the root with that note above it (a boogie)
 *   lead    1 3 5 6 7 8 as the bass; a .. o the ladder's rungs from the home note up, A .. O the same, bent up into */

enum { SHAPE_POWER, SHAPE_TRIAD };              /* root fifth octave; root third fifth, each near the middle */
enum { AMP_OFF, AMP_CRUNCH, AMP_LOUD, AMP_FUZZ };

/* a sound: an engine with its eight values, envelope, mix, and the amp (stj_amp.c) */
typedef struct {
    uint8_t eng;
    int8_t e[8];
    uint8_t atk, dec, sus, rel;
    int8_t fenv;
    uint8_t mode;                /* V_POLY / V_MONO / V_LEGATO */
    uint8_t glide;
    uint8_t vib;                 /* vibrato: +- vib x 3/16 of a semitone, it fades in. 1 is a finger on a string */
    uint8_t lvl;
    int8_t pan;
    uint8_t cho, dly, rev;
    uint8_t amp, drive;
    uint8_t fm;                  /* FM6: the patch, STJ_FM[fm - 1] */
    uint8_t soft;                /* struck this much softer (velocity): FM6 gets brighter with it */
    uint8_t vc, vr;              /* vibrato in cents and its LFO rate (87 4.9 Hz, 89 5.4, 91 6), instead of vib */
    uint8_t up;                  /* 1: a finger bends a string: up from the note and back, never below it */
} stj_snd_t;

typedef struct { const char *name; uint8_t kit; int8_t tune, tone, decay, snap; uint8_t lvl; const char *lane[4];
    uint8_t rev, dly; } stj_beat_t;                             /* the drums' own reverb and echo; 0: as all (STJ_KITREV, none) */
/* pat2: a lead's answer: it plays pat for four bars, then pat2 for four, and so on (it does not begin with '-')
 * lo: the octave a triad is folded into starts at this MIDI note, 0 = as the guitars (52, single notes 45) */
typedef struct { const char *name; uint8_t snd, gate, shape; const char *pat; uint8_t lo; const char *pat2; } stj_part_t;   /* gate: % of the last step */

enum { SN_ROCKBASS, SN_PUNKBASS, SN_DEEPBASS, SN_DARKBASS, SN_FUZZBASS,
       SN_DOOMBASS, SN_ROUNDBASS, SN_NEONBASS, SN_FUNKBASS, SN_SPACEBASS,
       SN_BIGGTR, SN_CRUNCHGTR, SN_CLEANGTR, SN_ORGAN, SN_PAD, SN_CHOIR, SN_WEIRDGTR,
       SN_DOOMGTR, SN_BOOGIEGTR, SN_NEON, SN_PARTYGTR, SN_NOISEGTR, SN_SURFGTR, SN_SCRATCH, SN_STARS,
       SN_SOLO, SN_LEADCLEAN, SN_SYNTH, SN_SIREN, SN_BUZZ,
       SN_BLUES, SN_NEONLEAD, SN_LALA, SN_SCREAM, SN_SURFLEAD, SN_WAH, SN_UFO,
       SN_FATBASS, SN_SNAPBASS, SN_SQUELCH, SN_WARMKEYS, SN_EPIANO, SN_BRASS, SN_GLASS, SN_PLUCKS, SN_STRINGS, SN_SUNRISE, SN_BELLS,
       SN_DISCOBASS, SN_RUMBLE, SN_SALSABASS, SN_ISLEBASS, SN_VELVETBASS, SN_UPRIGHT, SN_CLOUDBASS, SN_BOOTS, SN_LOUDBASS, SN_PIXELBASS, SN_CELLOS, SN_CRADLE,
       SN_DISCOSTR, SN_STAB, SN_SALSAPNO, SN_ISLEGTR, SN_VELVETKEYS, SN_JAZZPNO, SN_CLOUDHARP, SN_BANJO, SN_LOUDGTR, SN_PIXELKEYS, SN_BIGSTR, SN_SOFTHARP,
       SN_GLITTER, SN_ACID, SN_TRUMPET, SN_MELODICA, SN_SMOOTHGTR, SN_VIBES, SN_CLOUDVOX, SN_STEEL, SN_SHOUT, SN_PIXEL, SN_HORNS, SN_MUSICBOX,
       SN_THROTTLEBASS, SN_THROTTLEGTR, SN_THROTTLESOLO, SN_RAWBASS, SN_RAWGTR, SN_SNEER, SN_PUNCHBASS, SN_THUNDERGTR, SN_SCREAMSOLO, SN_N };

#define E_ANALOG 0
#define E_VOICE 5
#define E_TRIO 6
#define E_WHEEL 7
#define E_PHYS 9
#define E_LADDER 3
#define E_FM6 12
#define STR 1                    /* PHYS MODEL: the plucked string */
static const stj_snd_t STJ_SND[SN_N] = {
/*                eng       e1..e8                               A   D    S    R   fe  mode      gl vib lvl pan ch  dl  rv  amp         drive */
[SN_ROCKBASS]  = {E_PHYS,   {STR, 36, 50, 104, 44, 100, 0, 4},   0, 100, 127, 34,  0, V_MONO,    0,  0, 99,  0,  0,  0,  4, AMP_CRUNCH, 34},
[SN_PUNKBASS]  = {E_PHYS,   {STR, 40, 74, 100, 30, 110, 0, 12},  0, 100, 127, 28,  0, V_MONO,    0,  0, 101,  0,  0,  0,  4, AMP_CRUNCH, 62},
[SN_DEEPBASS]  = {E_ANALOG, {3, 0, 0, 0, 60, 0, 30, 0},          2,  70, 110, 34,  6, V_MONO,    0,  0, 78,  0,  0,  0,  4, AMP_OFF, 0},
[SN_DARKBASS]  = {E_PHYS,   {STR, 34, 62, 112, 40, 100, 0, 6},   0, 110, 127, 44,  0, V_MONO,    0,  0, 105,  0, 60,  0, 16, AMP_CRUNCH, 12},
[SN_FUZZBASS]  = {E_ANALOG, {1, 8, 40, 0, 58, 30, 30, 40},       0,  70,  90, 26, 24, V_MONO,    0,  0, 77,  0,  0,  0,  4, AMP_FUZZ, 60},

[SN_DOOMBASS]  = {E_PHYS,   {STR, 36, 40, 116, 40, 100, 0, 4},  0, 110, 127, 40, 0, V_MONO, 0, 0, 88, 0, 0, 0, 8, AMP_FUZZ, 58},
[SN_ROUNDBASS] = {E_PHYS,   {STR, 40, 34, 98, 30, 90, 0, 2},  0, 100, 127, 34, 0, V_MONO, 0, 0, 118, 0, 0, 0, 6, AMP_CRUNCH, 24},
[SN_NEONBASS]  = {E_ANALOG, {0, 9, 64, 0, 54, 44, 24, 30},  0, 44, 84, 22, 30, V_MONO, 0, 0, 104, 0, 16, 0, 4, AMP_OFF, 0},
[SN_FUNKBASS]  = {E_PHYS,   {STR, 40, 92, 106, 20, 127, 0, 24},  0, 90, 127, 26, 0, V_MONO, 0, 0, 122, 0, 0, 0, 4, AMP_CRUNCH, 26},
[SN_SPACEBASS] = {E_ANALOG, {2, 6, 64, 0, 56, 10, 20, 0},  20, 90, 120, 80, 0, V_MONO, 40, 0, 90, 0, 30, 0, 20, AMP_OFF, 0},

[SN_BIGGTR]    = {E_PHYS,   {STR, 38, 70, 118, 44, 110, 0, 6},   0, 110, 127, 40,  0, V_POLY,    0,  0, 84, -26,  8,  0, 22, AMP_LOUD, 84},
[SN_CRUNCHGTR] = {E_PHYS,   {STR, 38, 72, 108, 40, 110, 0, 8},   0, 110, 127, 34,  0, V_POLY,    0,  0, 85, -26,  0,  0, 14, AMP_CRUNCH, 74},
[SN_CLEANGTR]  = {E_PHYS,   {STR, 38, 44, 112, 60, 90, 0, 6},    0, 110, 127, 66,  0, V_POLY,    0,  0, 122, -22, 70, 30, 44, AMP_CRUNCH, 8},
[SN_ORGAN]     = {E_WHEEL,  {7, 0, 0, 0, 0, 60, 80, 2},          2,  64, 127, 40,  0, V_POLY,    0,  0,  81, -16,  0,  0, 26, AMP_CRUNCH, 20},
[SN_PAD]       = {E_ANALOG, {0, 25, 64, 0, 66, 10, 0, 32},      64,  90, 115, 78,  5, V_POLY,    0,  0,  67,   0, 60, 14, 70, AMP_OFF, 0},
[SN_CHOIR]     = {E_VOICE,  {0, 0, 0, 0, 40, 22, 60, 0},        66,  90, 115, 78,  0, V_POLY,    0,  0, 60,   0, 70, 10, 80, AMP_OFF, 0},
[SN_WEIRDGTR]  = {E_PHYS,   {STR, 20, 84, 104, 30, 120, 0, 12}, 0, 110, 127, 30,  0, V_POLY,    0,  0, 92, -26,  0, 10, 16, AMP_CRUNCH, 96},

[SN_DOOMGTR]   = {E_PHYS,   {STR, 36, 56, 124, 50, 110, 0, 4},  0, 120, 127, 54, 0, V_POLY, 0, 0, 82, -20, 12, 0, 26, AMP_LOUD, 112},
[SN_BOOGIEGTR] = {E_PHYS,   {STR, 38, 58, 104, 44, 100, 0, 8},  0, 110, 127, 34, 0, V_POLY, 0, 0, 99, -26, 0, 0, 20, AMP_CRUNCH, 44},
[SN_NEON]      = {E_ANALOG, {4, 14, 70, 0, 70, 20, 0, 40},  2, 66, 96, 50, 18, V_POLY, 0, 0, 86, -18, 60, 26, 44, AMP_OFF, 0},
[SN_PARTYGTR]  = {E_PHYS,   {STR, 38, 80, 104, 36, 110, 0, 10},  0, 110, 127, 34, 0, V_POLY, 0, 0, 102, -26, 30, 0, 22, AMP_CRUNCH, 34},
[SN_NOISEGTR]  = {E_PHYS,   {STR, 26, 92, 112, 24, 127, 0, 24},  0, 110, 127, 30,  0, V_POLY,    0,  0, 84, -26,  0,  0, 12, AMP_FUZZ, 104},
[SN_SURFGTR]   = {E_PHYS,   {STR, 38, 90, 106, 16, 110, 0, 12},  0, 110, 127, 44, 0, V_POLY, 0, 0, 127, -26, 10, 36, 76, AMP_CRUNCH, 14},
[SN_SCRATCH]   = {E_PHYS,   {STR, 38, 100, 92, 12, 120, 0, 30},  0, 90, 127, 16, 0, V_POLY, 0, 0, 127, -26, 24, 0, 16, AMP_CRUNCH, 20},
[SN_STARS]     = {E_PHYS,   {0, 40, 60, 118, 30, 60, 0, 0},      4, 120, 127, 90,  0, V_POLY,    0,  0, 100, -10, 60, 60, 90, AMP_OFF, 0},

[SN_SOLO]      = {E_PHYS,   {STR, 38, 58, 127, 60, 110, 0, 4},   0, 120, 127, 50,  0, V_MONO,    0,  1, 91,  24, 10, 44, 34, AMP_LOUD, 110},
[SN_LEADCLEAN] = {E_PHYS,   {STR, 38, 54, 116, 56, 100, 0, 10},  0, 120, 127, 60,  0, V_MONO,    0,  1, 96,  24, 50, 50, 44, AMP_CRUNCH, 30},
[SN_SYNTH]     = {E_ANALOG, {0, 12, 64, 0, 84, 30, 20, 64},      3,  70, 100, 48, 20, V_MONO,    0,  1,  90,  20, 20, 48, 32, AMP_OFF, 0},
[SN_SIREN]     = {E_ANALOG, {0, 8, 40, 0, 76, 40, 30, 64},      30,  80, 120, 60, 10, V_LEGATO, 62, 14,  78,  20, 20, 50, 50, AMP_LOUD, 40},
[SN_BUZZ]      = {E_PHYS,   {STR, 12, 84, 112, 34, 120, 0, 14},  0, 110, 127, 34,  0, V_MONO,    0,  0, 90,  24,  0, 30, 20, AMP_FUZZ, 90},

[SN_BLUES]     = {E_PHYS,   {STR, 38, 60, 122, 50, 110, 0, 6},  0, 120, 127, 50, 0, V_MONO, 0, 2, 89, 22, 0, 26, 34, AMP_LOUD, 58},
[SN_NEONLEAD]  = {E_ANALOG, {1, 10, 40, 0, 84, 24, 20, 64},  4, 80, 110, 56, 14, V_LEGATO, 40, 2, 88, 18, 40, 56, 44, AMP_OFF, 0},
[SN_LALA]      = {E_VOICE,  {4, 0, 0, 0, 84, 12, 66, 0},  10, 80, 118, 50, 0, V_MONO, 0, 2, 80, 14, 70, 24, 40, AMP_OFF, 0},
[SN_SCREAM]    = {E_PHYS,   {STR, 24, 96, 124, 24, 127, 0, 20},  0, 120, 127, 40, 0, V_MONO, 0, 1, 90, 24, 0, 14, 18, AMP_FUZZ, 120},
[SN_SURFLEAD]  = {E_PHYS,   {STR, 38, 84, 110, 18, 110, 0, 14},  0, 110, 127, 44, 0, V_MONO, 0, 0, 100, 24, 20, 64, 74, AMP_CRUNCH, 14},
[SN_WAH]       = {E_ANALOG, {1, 0, 0, 0, 38, 84, 40, 50},  0, 52, 70, 24, 46, V_MONO, 0, 0, 106, 24, 0, 24, 20, AMP_CRUNCH, 20},
[SN_UFO]       = {E_ANALOG, {3, 4, 30, 2, 90, 0, 10, 64},  50, 90, 120, 80, 0, V_LEGATO, 84, 6, 77, 16, 40, 80, 90, AMP_OFF, 0},
/* the classic synth sounds. LADDER (eng_ladder.c): WAVE DTN SUB DEC CUT RES DRV AMT; FM6: the patch is STJ_FM[fm - 1] */
[SN_FATBASS]   = {E_LADDER, {0, 9, 84, 44, 44, 52, 54, 62},      0,  70, 112, 24,  0, V_MONO,   18,  0, 109,  0,  0,  0,  4, AMP_OFF, 0},
[SN_SNAPBASS]  = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_MONO,    0,  0, 102,  0,  0,  0,  4, AMP_OFF, 0, 3},
[SN_SQUELCH]   = {E_LADDER, {0, 0, 20, 40, 32, 108, 64, 76},     0,  60, 110, 16,  0, V_LEGATO, 34,  0, 114,  0,  0, 22, 10, AMP_OFF, 0},
[SN_WARMKEYS]  = {E_LADDER, {1, 11, 34, 90, 62, 30, 18, 22},    40,  92, 112, 74, 26, V_POLY,    0,  0,  92, -14, 44, 10, 50, AMP_OFF, 0},
[SN_EPIANO]    = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0,  90, 16, 56,  0, 30, AMP_OFF, 0, 1, 14},
[SN_BRASS]     = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0,  88, -6, 30, 14, 40, AMP_OFF, 0, 4},
[SN_GLASS]     = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0,  92,  0, 60, 24, 84, AMP_OFF, 0, 5},
[SN_PLUCKS]    = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0,  96,  0, 30, 50, 50, AMP_OFF, 0, 6},
[SN_STRINGS]   = {E_LADDER, {0, 14, 0, 90, 92, 4, 6, 0},        62,  90, 122, 80,  0, V_POLY,    0,  0,  92,  0, 100, 0, 60, AMP_OFF, 0},
[SN_SUNRISE]   = {E_LADDER, {1, 13, 70, 122, 88, 70, 14, -62},  34,  90, 124, 84,  0, V_POLY,    0,  0,  90,  0, 50, 14, 70, AMP_OFF, 0},
[SN_BELLS]     = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0,  96, 24, 30, 40, 66, AMP_OFF, 0, 2},
/* 0.5: the sounds of the new moods, in their order: bass, chords, lead */
[SN_DISCOBASS] = {E_PHYS,   {STR, 40, 66, 100, 26, 115, 0, 10},  0, 100, 127, 24,  0, V_MONO,    0,  0, 121,  0,  0,  0,  4, AMP_CRUNCH, 22},
[SN_RUMBLE]    = {E_ANALOG, {3, 0, 0, 3, 52, 10, 96, 0},         2,  56,  70, 34, 14, V_MONO,    0,  0, 100,  0,  0,  0, 14, AMP_OFF, 0},
[SN_SALSABASS] = {E_PHYS,   {STR, 42, 38, 104, 36, 104, 0, 4},   0, 100, 127, 30,  0, V_MONO,    0,  0, 125,  0,  0,  0,  6, AMP_CRUNCH, 14},
[SN_ISLEBASS]  = {E_LADDER, {1, 5, 70, 40, 30, 14, 40, 30},      2,  84, 118, 26,  0, V_MONO,    0,  0, 119,  0,  0,  0,  6, AMP_OFF, 0},
[SN_VELVETBASS]= {E_PHYS,   {STR, 40, 46, 108, 30, 100, 0, 4},   0, 100, 127, 30,  0, V_MONO,    0,  0, 121,  0,  0,  0,  6, AMP_CRUNCH, 18},
[SN_UPRIGHT]   = {E_PHYS,   {STR, 44, 28, 100, 48, 112, 0, 10},  0, 100, 127, 40,  0, V_MONO,    0,  0, 113,  0,  0,  0, 14, AMP_CRUNCH, 10},
[SN_CLOUDBASS] = {E_ANALOG, {2, 5, 60, 0, 58, 0, 16, 0},        26,  90, 120, 70,  0, V_MONO,    0,  0, 88,  0, 24,  0, 22, AMP_OFF, 0},
[SN_BOOTS]     = {E_PHYS,   {STR, 42, 50, 94, 34, 108, 0, 8},    0, 100, 127, 24,  0, V_MONO,    0,  0, 122,  0,  0,  0,  8, AMP_CRUNCH, 20},
[SN_LOUDBASS]  = {E_PHYS,   {STR, 40, 96, 106, 18, 124, 0, 20},  0, 100, 127, 24,  0, V_MONO,    0,  0, 96,  0,  0,  0,  4, AMP_CRUNCH, 90},
[SN_PIXELBASS] = {E_ANALOG, {1, 0, 0, 0, 72, 0, 0, 40},          0,  60,  90, 10,  0, V_MONO,    0,  0, 97,  0,  0,  0,  2, AMP_OFF, 0},
[SN_CELLOS]    = {E_LADDER, {0, 13, 60, 60, 52, 6, 20, 36},     10,  84, 112, 50,  0, V_MONO,    0,  0, 112,  0, 40,  0, 40, AMP_OFF, 0},
[SN_CRADLE]    = {E_ANALOG, {3, 4, 50, 0, 60, 0, 10, 0},        12,  84, 100, 70,  0, V_MONO,    0,  0, 88,  0,  0,  0, 30, AMP_OFF, 0},

[SN_DISCOSTR]  = {E_LADDER, {0, 14, 0, 90, 98, 4, 10, 0},       22,  90, 118, 58,  0, V_POLY,    0,  0, 96, -10, 90,  0, 50, AMP_OFF, 0},
[SN_STAB]      = {E_LADDER, {0, 17, 30, 44, 50, 44, 40, 70},     0,  62,  40, 44,  0, V_POLY,    0,  0, 123, -10, 50, 62, 50, AMP_OFF, 0},
[SN_SALSAPNO]  = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0, 106, -18, 0,  0, 24, AMP_OFF, 0, 7},
[SN_ISLEGTR]   = {E_PHYS,   {STR, 38, 80, 102, 30, 124, 0, 18},  0, 100, 127, 18,  0, V_POLY,    0,  0, 127, -24, 14, 26, 40, AMP_CRUNCH, 28},
[SN_VELVETKEYS]= {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0, 96, -14, 84,  0, 44, AMP_OFF, 0, 1, 34},
[SN_JAZZPNO]   = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0, 107, -18, 0,  0, 40, AMP_OFF, 0, 7, 28},
[SN_CLOUDHARP] = {E_PHYS,   {0, 40, 72, 112, 24, 70, 0, 0},      2, 120, 127, 90,  0, V_POLY,    0,  0, 104, -8, 60, 54, 84, AMP_OFF, 0},
[SN_BANJO]     = {E_PHYS,   {STR, 46, 104, 96, 12, 127, 0, 14},  0, 100, 127, 40,  0, V_POLY,    0,  0, 121, -24, 0,  0, 22, AMP_CRUNCH, 24},
[SN_LOUDGTR]   = {E_PHYS,   {STR, 38, 84, 112, 34, 118, 0, 10},  0, 110, 127, 26,  0, V_POLY,    0,  0, 88, -26, 20,  0, 14, AMP_LOUD, 70},
[SN_PIXELKEYS] = {E_ANALOG, {1, 0, 0, 0, 104, 0, 0, 64},         0,  50,  50, 14,  0, V_POLY,    0,  0, 95, -22, 0,  0, 10, AMP_OFF, 0},
[SN_BIGSTR]    = {E_LADDER, {0, 15, 40, 70, 78, 6, 24, 30},     14,  88, 112, 66,  0, V_POLY,    0,  0, 94, -10, 90,  0, 80, AMP_OFF, 0},
[SN_SOFTHARP]  = {E_PHYS,   {STR, 40, 30, 108, 50, 70, 0, 0},    2, 110, 127, 80,  0, V_POLY,    0,  0, 116, -12, 30, 14, 64, AMP_OFF, 0},

[SN_GLITTER]   = {E_LADDER, {1, 10, 0, 56, 72, 26, 24, 40},      4,  76, 110, 44,  0, V_MONO,   14,  0, 116, 20, 40, 34, 40, AMP_OFF, 0, .vc = 24, .vr = 89},
[SN_ACID]      = {E_LADDER, {0, 0, 0, 40, 42, 112, 80, 70},      0,  56,  90, 14,  0, V_LEGATO, 40,  0, 115, 18,  0, 40, 24, AMP_CRUNCH, 30},
[SN_TRUMPET]   = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_MONO,    0,  0, 114, 22,  0, 14, 36, AMP_OFF, 0, 8, .vc = 35, .vr = 89},
[SN_MELODICA]  = {E_ANALOG, {4, 6, 40, 3, 82, 20, 10, 64},      16,  80, 118, 40,  4, V_MONO,    0,  0, 93, 20,  0, 62, 50, AMP_OFF, 0, .vc = 46, .vr = 88},
[SN_SMOOTHGTR] = {E_PHYS,   {STR, 38, 40, 118, 56, 96, 0, 4},    0, 120, 127, 56,  0, V_MONO,    0,  0, 102, 22, 40, 24, 46, AMP_CRUNCH, 34, .vc = 40, .vr = 88, .up = 1},
[SN_VIBES]     = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0, 110, 22, 14, 14, 54, AMP_OFF, 0, 9},
[SN_CLOUDVOX]  = {E_VOICE,  {96, 0, 60, 0, 44, 40, 60, 0},      40,  90, 118, 76,  0, V_LEGATO, 40,  0, 75, 12, 80, 60, 96, AMP_OFF, 0, .vc = 35, .vr = 87},
[SN_STEEL]     = {E_PHYS,   {STR, 38, 62, 122, 24, 100, 0, 4},   4, 120, 127, 60,  0, V_LEGATO, 44,  0, 113, 22, 20, 40, 60, AMP_CRUNCH, 20, .vc = 55, .vr = 89, .up = 1},
[SN_SHOUT]     = {E_VOICE,  {16, 40, 30, 0, 120, 26, 60, 0},     4,  76, 118, 40,  0, V_MONO,    0,  0, 86, 12, 110, 10, 36, AMP_CRUNCH, 40, .vc = 46, .vr = 90},
[SN_PIXEL]     = {E_ANALOG, {4, 0, 0, 0, 112, 0, 0, 64},         0,  70, 100, 12,  0, V_MONO,    0,  0, 93, 20,  0, 36, 14, AMP_OFF, 0, .vc = 45, .vr = 91},
[SN_HORNS]     = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_MONO,    0,  0, 101, 14, 60, 0, 90, AMP_OFF, 0, 10, .vc = 23, .vr = 87},
[SN_MUSICBOX]  = {E_FM6,    {0},                                 0,  64, 127, 60,  0, V_POLY,    0,  0, 121, 18, 10, 34, 74, AMP_OFF, 0, 11},
/* .. of the three hard ones: bass, chords, lead of each */
[SN_THROTTLEBASS] = {E_PHYS, {STR, 40, 74, 108, 28, 127, 0, 20},  0, 100, 127, 22,  0, V_MONO,    0,  0, 100,  0,  0,  0,  4, AMP_CRUNCH, 62},
[SN_THROTTLEGTR]  = {E_PHYS, {STR, 38, 80, 116, 40, 120, 0, 8},   0, 110, 127, 28,  0, V_POLY,    0,  0, 87, -26,  6,  0, 14, AMP_LOUD, 118},
[SN_THROTTLESOLO] = {E_PHYS, {STR, 38, 72, 126, 50, 120, 0, 8},   0, 120, 127, 40,  0, V_MONO,    0,  0, 91,  24,  0, 30, 28, AMP_LOUD, 124, .vc = 40, .vr = 90, .up = 1},
[SN_RAWBASS]      = {E_PHYS, {STR, 40, 104, 100, 12, 127, 0, 26}, 0, 100, 127, 18,  0, V_MONO,    0,  0, 95,  0,  0,  0,  2, AMP_CRUNCH, 112},
[SN_RAWGTR]       = {E_PHYS, {STR, 34, 104, 106, 14, 127, 0, 22}, 0, 110, 127, 18,  0, V_POLY,    0,  0, 92, -26,  0,  0,  6, AMP_FUZZ, 84},
[SN_SNEER]        = {E_PHYS, {STR, 34, 92, 112, 18, 124, 0, 18},  0, 110, 127, 24,  0, V_MONO,    0,  0, 95,  24,  0,  0, 12, AMP_LOUD, 96, .vc = 30, .vr = 91, .up = 1},
[SN_PUNCHBASS]    = {E_PHYS, {STR, 40, 70, 108, 30, 127, 0, 18},  0, 100, 127, 26,  0, V_MONO,    0,  0, 114,  0,  0, 30, 24, AMP_CRUNCH, 50},
[SN_THUNDERGTR]   = {E_PHYS, {STR, 38, 62, 126, 50, 114, 0, 4},   0, 120, 127, 60,  0, V_POLY,    0,  0, 81, -20, 20,  0, 50, AMP_LOUD, 110},
[SN_SCREAMSOLO]   = {E_PHYS, {STR, 32, 86, 127, 40, 124, 0, 10},  0, 124, 127, 64,  0, V_MONO,    0,  0, 88,  20,  0, 52, 64, AMP_LOUD, 127, .vc = 45, .vr = 89, .up = 1},
};

/* ------------------------------------------------------------- beats --- */
/* KIT values: eng_drum.c DK_* (0 STD, 4 .. 8 the model kits, 9 DEEP, 10 TIGHT) */
/* (saved songs keep a choice by its number, here and for bass, chords, lead and moods: new ones only at the end) */
static const stj_beat_t STJ_BEAT[] = {
    {"Off", 0, 64, 70, 64, 64, 67, {"................", "................", "................", "................"}},
    {"Big beat", 0, 58, 74, 72, 84, 84,
     {"X.......x.x.....", "....X.......X...", "X.x.X.x.X.x.X.x.", "................"}},
    {"Heavy", 0, 54, 76, 80, 90, 87,
     {"X..x..x.x.x.....X..x..x.x..x..x.", "....X.......X.......X.......X..g",
      "o...o...o...o...o...o...o...o...", "................................"}},
    {"Garage", 10, 64, 70, 54, 70, 85,
     {"X.....x.x.x.....", "....X.......X...", "X.x.x.x.X.x.x.x.", "................"}},
    {"Punk", 10, 66, 80, 56, 90, 82,
     {"X...x...X...x...X...x...X.x.x...", "..X...X...X...X...X...X...X...X.",
      "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", "................................"}},
    {"Gallop", 0, 60, 76, 60, 84, 84,
     {"X.xxx.xxX.xxx.xx", "....X.......X...", "x...x...x...x...", "................"}},
    {"Dance rock", 10, 62, 74, 60, 70, 82,
     {"X...X...X...X...", "....X.......X...", "x.o.x.o.x.o.x.o.", "................"}},
    {"Slow giant", 0, 50, 72, 92, 90, 86,
     {"X.....x...x.....X.x...x...x.....", "........X...............X.....g.",
      "X...x...X...x...X...x...X...x.o.", "................................"}},
    {"Jungle", 0, 56, 60, 84, 60, 85,
     {"X.....x.X.......", "................", "....x.......x...", "l..l..m.l..l.mh."}},
    {"Robot", 4, 60, 74, 60, 64, 80,
     {"X...x...X...x.x.", "....X.......X...", "x.xxx.xxx.xxx.xx", "............r..r"}},
    {"Hand claps", 8, 62, 70, 60, 64, 91,
     {"X.....x...x.....", "................", "x...x...x...x...", "....c.......c.c."}},
    {"Crooked", 10, 60, 78, 60, 84, 82,
     {"X..x..X..x..X.x.X..x..X..x..x.x.", "......X.....X.........X.....X..g",
      "x.xx.xx.xx.xx.x.x.xx.xx.xx.xx.x.", "................................"}},
    {"Stomp", 0, 48, 72, 96, 92, 88,
     {"X.....x.X..x....X.....x.X..x..x.", "....X.......X.......X.......X...",
      "o...x...o...x...o...x...o...x...", "..............l...............hl"}},
    {"Shuffle", 0, 62, 72, 66, 76, 84,
     {"X.....x.X.......X.....x.X...x.x.", "....X.....g.X.....g.X.....g.X.g.",
      "X.x.x.x.X.x.x.x.X.x.x.x.X.x.x.o.", "................................"}},
    {"Night drive", 4, 60, 78, 74, 70, 84,
     {"X...X...X...X...", "....X.......X...", "x.x.x.x.x.x.x.x.", "....c.......c..."}},
    {"Party beat", 8, 62, 76, 66, 76, 86,
     {"X...X...X...X...X...X...X...X.x.", "....X.......X.......X.......X.XX",
      "..o...o...o...o...o...o...o...o.", "....c.......c.......c.....c.c.c."}},
    {"Basement", 0, 66, 84, 78, 96, 86,
     {"X..x..x...X.x...X..x..x.X.x...x.", "....X..g....X..X....X..g..X.X...",
      "o.x.o.x.o.x.o.x.o.x.o.x.o.o.o.o.", "..............................r."}},
    {"Surf beat", 10, 64, 78, 62, 76, 85,
     {"X.....x.X.....x.X.....x.X.x...x.", "....X.X.....X.......X.X.....X.gg",
      "X.x.X.x.X.x.X.x.X.x.X.x.X.x.X.x.", "................................"}},
    {"Groove", 10, 60, 72, 52, 80, 84,
     {"X..x......x..x..X..x..x...x.....", "....X..g.g..X..g....X..g.g..X.g.",
      "x.xxx.x.x.xxx.o.x.xxx.x.x.xxx.o.", "................................"}},
    {"Moon walk", 4, 50, 58, 100, 50, 84,
     {"X.........x.....X.....x.........", "................................",
      "....g.......g.......g.......g.g.", "......r.....m.......r...l....b.."}},
    /* 0.4: one more for each mood, in their order */
    {"Arena beat", 0, 56, 76, 76, 88, 85,
     {"X.......X.x.....X.......X.x...x.", "....X.......X.......X.......X...",
      "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.o.", "....c.......c.......c.......c..."}},
    {"Night walk", 4, 56, 64, 72, 62, 83,
     {"X.......x.X.....X.......x.X...x.", "....X.......X.......X.......X..g",
      "..x...x...x...x...x...x...x...x.", "......r.......r.......r.....r..."}},
    {"Rocket", 10, 66, 80, 54, 88, 82,
     {"X.x...x.X.x...x.X.x...x.X.x.x.x.", "....X.......X.......X.......X.XX",
      "X...x...X...x...X...x...X...x...", "................................"}},
    {"Odd machine", 4, 62, 78, 58, 74, 82,
     {"X.....X...X.....X..X......X..x..", "....X......X........X......X..X.",
      "x.x.xx.x.x.xx.x.x.x.xx.x.x.xx.xx", "..b.......b.......b.....b......."}},
    {"Earthquake", 0, 46, 70, 98, 94, 87,
     {"X.x.......x.....X.x.....X.....x.", "........X...............X.......",
      "x...x...x...x...x...x...x...x...", "............l.................ll"}},
    {"Slow shuffle", 10, 58, 70, 66, 72, 84,
     {"X.......X.....x.X.......X.......", "....X.......X.......X.......X.g.",
      "X...X.x.X...X.x.X...X.x.X...X.x.", "......r.......r.......r.......r."}},
    {"City lights", 4, 60, 80, 70, 72, 84,
     {"X...X...X...X...X...X...X...X...", "....X.......X.......X.......X...",
      "..o...o...o...o...o...o...o...o.", "..........c...............c.c..."}},
    {"Big party", 8, 60, 76, 68, 78, 85,
     {"X..x..X...X.x...X..x..X...X.x.x.", "....X.......X.......X.......X.X.",
      "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.o.", "....c..c....c.......c..c....c.c."}},
    {"Trash cans", 0, 68, 86, 60, 96, 84,
     {"X.x.X.x...x.X...X.x.X.x...x.X.x.", "....X..X....X.......X..X....X.X.",
      "X...X...X...X...X...X...X...X...", "l.l...l.l.l...l.l.l...l.l.l.m.h."}},
    {"Big wave", 10, 62, 78, 64, 78, 85,
     {"X...x.X.x...x.X.X...x.X.x...x.X.", "....X..X....X.......X..X....X.XX",
      "X...X...X...X...X...X...X...X...", "................................"}},
    {"Street funk", 10, 58, 74, 54, 82, 84,
     {"X.x....x..X.....X.x....x..X..x..", "....X..g.g..X..g....X..g.g..X...",
      "x.x.x.x.x.x.x.o.x.x.x.x.x.xxx.o.", "................................"}},
    {"Satellite", 4, 52, 60, 100, 52, 84,
     {"X...............X.....x.........", "........................x.......",
      "......g.......g.......g.....g.g.", "....r.....b.........r.......m..."}},
    /* 0.5: the new moods' */
    {"Glitter beat", 10, 60, 78, 60, 74, 92,
     {"X...X...X...X...X...X...X...X...", "....X.......X.......X.......X..x", "x.oxx.oxx.oxx.oxx.oxx.oxx.oxx.ox", "....c.......c.......c.......c.c."}},
    {"Factory beat", 5, 60, 70, 62, 70, 94,
     {"X...X...X...X...X...X...X...X...", "................................", "..o...o...o...o...o...o...o...ox", "....c..r....c.......c..r.r..c..r"}},
    {"Salsa beat", 0, 66, 76, 60, 70, 87,
     {"......x.......x.", "v..v..v...v.v...", "x.xxx.xxx.xxx.xx", "..t...uu..t..tuu"}},
    {"One drop", 0, 56, 66, 74, 66, 104,
     {"....X.......X...", "....r..r....r...", "x.x.x.x.x.x.x.xo", "................"}},
    {"Velvet beat", 10, 58, 66, 62, 68, 93,
     {"X..x..x...x.....X..x..x...x...x.", "....X..g.g..X..g....X..g.g..X.gg", "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.o.", "................................"}},
    {"Brushes", 0, 62, 64, 60, 50, 96,
     {"g...g...g...g...g...g...g...g.x.", "..g...g...g...g...g...g...g..xg.", "....x.......x.......x.......x...", "R...R.R.R...R.R.R...R.R.R...R.R."}},
    {"Soft pulse", 4, 54, 56, 96, 46, 91,
     {"X.........x.....X.....x...x.....", "....................g...........", "..g...g...g...g...g...g...g...g.", "........r...............r.....r."}},
    {"Train beat", 10, 62, 70, 56, 66, 92,
     {"X...X...X...X...X...X...X...X...", "ggxgggxgggxgggxgggxgggxgggxgxgxx", "....x.......x.......x.......x...", "................................"}},
    {"Loud beat", 10, 66, 84, 62, 94, 86,
     {"X.x...X.X.x...X.X.x...X.X.X...X.", "....X.......X.......X.......X.XX", "o...o...o...o...o...o...o...o...", "....c.......c.......c.......c.c."}},
    {"Coin beat", 7, 64, 80, 54, 80, 88,
     {"X...x...X...x.x.X...x...X.x.x...", "....X..x....X.......X..x....X.xx", "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", "..............................bb"}},
    {"Giant drums", 0, 44, 66, 108, 88, 89,
     {"X.....X.....X...X.....X.....X...X.....X.....X...X...X...X.X.X.X.", "........................................................X.X.XXXX", "................................................................", "C..l..l..l..l.l....l..l..l..l.mm...l..l..l..l.l.l.l.m.m.l.l.m.h."}},
    {"Tick tock", 0, 62, 58, 50, 40, 95,
     {"g.......g.......g.......g.....g.", "................................", "....x.......x.......x.......x...", "v.......w.......v.......w......."}},
    /* .. and of the three hard ones */
    {"Throttle beat", 0, 58, 80, 70, 96, 84,
     {"X..X..X.X..X..XXX..X..X.XxXxXxXx", "....X.......X.......X.......X...",
      "o...o...o...o...o...o...o...o...", "................................"}},
    {"Runaway beat", 10, 70, 88, 52, 100, 89,
     {"X.....X.X.......X.....X.X...X...", "....X.......X.......X.......X.X.",
      "X.x.X.x.X.x.X.x.X.x.X.x.X.x.X.x.", "................................"}},
    {"Thunder beat", 0, 50, 74, 92, 100, 92,
     {"X......xX.x.....X......xX.....x.", "....X.......X.......X.......X...",
      "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", "..............................ml"}, 62, 24},
};

/* -------------------------------------------------------------- bass --- */
static const stj_part_t STJ_BASS[] = {
    {"Off", SN_ROCKBASS, 80, 0, "................"},
    {"Rock bass", SN_ROCKBASS, 85, 0, "1-1-1-1-1-1-1-1-1-1-1-1-1-1-5-5-"},
    {"Punk bass", SN_PUNKBASS, 80, 0, "1-1-1-1-1-1-1-1-5-5-5-5-1-1-1-1-"},
    {"Heavy bass", SN_ROCKBASS, 90, 0, "1--1--1-1-1-----1--1--1-1--1--5-"},
    {"Long notes", SN_DEEPBASS, 90, 0, "1---------------"},
    {"Jump bass", SN_PUNKBASS, 60, 0, "1.8.1.8.1.8.1.8.1.8.1.8.1.8.5.8."},
    {"Walk bass", SN_ROCKBASS, 85, 0, "1---3---5---3---1---3---5---8---"},
    {"Dark bass", SN_DARKBASS, 95, 0, "1-----5-8-----5-1-----5-3-----1-"},
    {"Gallop bass", SN_PUNKBASS, 70, 0, "1-111-111-111-11"},
    {"Fuzz bass", SN_FUZZBASS, 80, 0, "1-.1-.1-.1.51-8-1-.1-.1-.1.58-5-"},
    {"Monster bass", SN_DOOMBASS, 95, 0, "1-----1-1-3-----1-----1-5---3---"},
    {"Boogie bass", SN_ROUNDBASS, 88, 0, "1-1-3-3-5-5-6-5-1-1-3-3-5-6-7-5-"},
    {"Neon bass", SN_NEONBASS, 70, 0, "1.111.181.111.81"},
    {"Happy bass", SN_ROCKBASS, 85, 0, "1-1-8-1-5-5-8-5-1-1-8-1-5-5-6-7-"},
    {"Dirty bass", SN_FUZZBASS, 92, 0, "1-1-1-1-1-1-3-5-1-1-1-1-8-7-5-3-"},
    {"Surf bass", SN_ROUNDBASS, 75, 0, "1-1-5-5-8-8-5-5-1-1-5-5-8-5-3-1-"},
    {"Funk bass", SN_FUNKBASS, 66, 0, "1..1..8.1..7.81.1..1..8.5..7.7.."},
    {"Space bass", SN_SPACEBASS, 100, 0, "1---------------1-------5-------"},
    {"Fat bass", SN_FATBASS, 100, 0, "1--.1.1-8-.1..5.1--.1.1-8-.15-7-"},
    {"Snap bass", SN_SNAPBASS, 100, 0, "1.11.8.17.5.1.8.1.11.8.17.5.3.5."},
    {"Squelch bass", SN_SQUELCH, 100, 0, "1.181.1-8-1.7.8.1.181.5-8.1-3-5-"},
    {"Disco bass", SN_DISCOBASS, 66, 0, "1-8.1-811.8.1-8.1-8.1-811.8.3-5."},
    {"Rumble bass", SN_RUMBLE, 80, 0, "..11..11..11..11..11..11..11.181"},
    {"Salsa bass", SN_SALSABASS, 88, 0, "1--5--8----5--8-"},
    {"Island bass", SN_ISLEBASS, 84, 0, "1---1-3-5---....1---5-3-1-----.."},
    {"Velvet bass", SN_VELVETBASS, 82, 0, "1-----1...5-8-5-1-----1...3-5-.."},
    {"Upright bass", SN_UPRIGHT, 92, 0, "1---3---5---8-5-1---8---5---3---1---3---5---3-1-1---5---3---5-3-"},
    {"Cloud bass", SN_CLOUDBASS, 96, 0, "1-----------5---1-------8---5---"},
    {"Boots bass", SN_BOOTS, 80, 0, "1--.5--.1--.5--.1--.5--.1-3-5-3-"},
    {"Loud bass", SN_LOUDBASS, 80, 0, "1-1-1-1-1-1-1-1-1-1-1-1-1-3-5-3-"},
    {"Pixel bass", SN_PIXELBASS, 70, 0, "1.118.1.1.118.5.1.118.1.5.558.5."},
    {"Cellos", SN_CELLOS, 70, 0, "1-.11-.11-.11-5-1-.11-.11-.15-3-"},
    {"Cradle bass", SN_CRADLE, 96, 0, "1-------5-------"},
    {"Throttle bass", SN_THROTTLEBASS, 80, 0, "1---1-..1---1---1---1-..1---5-3-"},
    {"Runaway bass", SN_RAWBASS, 78, 0, "1---1---1---1---1---1---8---5-3-"},
    {"Punch bass", SN_PUNCHBASS, 55, 0, "1-..1...5-..1...1-..1.....3.5-.."},
};

/* ------------------------------------------------------------ chords --- */
static const stj_part_t STJ_CHORD[] = {
    {"Off", SN_BIGGTR, 80, SHAPE_POWER, "................"},
    {"Big guitar", SN_BIGGTR, 90, SHAPE_POWER, "x-----------x---x---------x-x---"},
    {"Riff guitar", SN_BIGGTR, 80, SHAPE_POWER, "x-mmx-mmx--x--x-x-mmx-mmx-x-m.x-"},
    {"Chug guitar", SN_BIGGTR, 70, SHAPE_POWER, "m.m.m.m.x---m.m.m.m.m.m.x---x---"},
    {"Punk guitar", SN_CRUNCHGTR, 90, SHAPE_POWER, "x-x-x-x-x-x-x-x-"},
    {"Garage guitar", SN_CRUNCHGTR, 70, SHAPE_TRIAD, "x.x-xx.xx.x-xx.x"},
    {"Clean guitar", SN_CLEANGTR, 100, SHAPE_TRIAD, "1-5-8-3-5-8-3-5-"},
    {"Short hits", SN_BIGGTR, 60, SHAPE_POWER, "x.....x.....x..."},
    {"Organ", SN_ORGAN, 96, SHAPE_TRIAD, "x---------------"},
    {"Dark sky", SN_PAD, 100, SHAPE_TRIAD, "x---------------"},
    {"Choir", SN_CHOIR, 100, SHAPE_TRIAD, "x---------------"},
    {"Bent guitar", SN_WEIRDGTR, 70, SHAPE_TRIAD, "x.mx.mx.mx.mx-x-"},
    {"Monster guitar", SN_DOOMGTR, 95, SHAPE_POWER, "x-----x-x-3-----x-----x-5---3-1-"},
    {"Boogie guitar", SN_BOOGIEGTR, 72, SHAPE_POWER, "x-x-6-6-x-x-6-6-x-x-6-6-7-7-6-6-"},
    {"Neon keys", SN_NEON, 70, SHAPE_TRIAD, "x--x--x---x--x--x--x--x---x-x---"},
    {"Party guitar", SN_PARTYGTR, 80, SHAPE_TRIAD, "x---x-x-.xx-x-x-x---x-x-.xx-x.xx"},
    {"Noisy guitar", SN_NOISEGTR, 92, SHAPE_POWER, "x-x-m.x-x-x-m.x-x-x-m.x-x-x-x-x-"},
    {"Surf guitar", SN_SURFGTR, 60, SHAPE_TRIAD, "..x...xx..x...x...x...xx..x.x.x."},
    {"Funk guitar", SN_SCRATCH, 50, SHAPE_TRIAD, "m.mxm.m.xmmxm.mmm.mxm.m.xm.xm.xm"},
    {"Stars", SN_STARS, 100, SHAPE_TRIAD, "1-----5-----8---3-----8-----5---"},
    {"Warm synth", SN_WARMKEYS, 100, SHAPE_TRIAD, "x---------------"},
    {"Electric piano", SN_EPIANO, 100, SHAPE_TRIAD, "x-----x---.x----x---..x-..x-x---", 57},
    {"Neon brass", SN_BRASS, 100, SHAPE_TRIAD, "x--.x-.x-----...x--.x-.x--x-----", 55},
    {"Glass pad", SN_GLASS, 100, SHAPE_TRIAD, "x---------------", 57},
    {"Crystal plucks", SN_PLUCKS, 100, SHAPE_TRIAD, "1.5.8.3.5.8.3.5.8.5.3.8.5.3.5.8.", 57},
    {"String machine", SN_STRINGS, 100, SHAPE_TRIAD, "x---------------", 64},
    {"Slow sunrise", SN_SUNRISE, 100, SHAPE_TRIAD, "x-------------------------------"},
    {"Disco strings", SN_DISCOSTR, 80, SHAPE_TRIAD, "j-----..j-.j-...j-----..j-j-j-j-", 62},
    {"Night stab", SN_STAB, 60, SHAPE_TRIAD, "..x..x....x.......x..x....x..x..", 55},
    {"Salsa piano", SN_SALSAPNO, 80, SHAPE_TRIAD, "x.35.x.5.x.3.x.5", 62},
    {"Island guitar", SN_ISLEGTR, 50, SHAPE_TRIAD, "..x...x...x...x...x...x...x...xm", 55},
    {"Velvet keys", SN_VELVETKEYS, 96, SHAPE_TRIAD, "j-----.j..j-----j-----.j..j-j---", 54},
    {"Jazz piano", SN_JAZZPNO, 80, SHAPE_TRIAD, "j--...j-......j-....j-....j---..", 56},
    {"Cloud harp", SN_CLOUDHARP, 100, SHAPE_TRIAD, "1---3---5---8---5---3---8---5---", 57},
    {"Banjo", SN_BANJO, 90, SHAPE_TRIAD, "1-583518351-8353", 55},
    {"Loud guitar", SN_LOUDGTR, 84, SHAPE_POWER, "x-x-x-x-x-x-x.x-x-x-x-x-m.m.x-x-"},
    {"Pixel chords", SN_PIXELKEYS, 60, SHAPE_TRIAD, "1358135813581358", 69},
    {"Big strings", SN_BIGSTR, 84, SHAPE_TRIAD, "x-.xx-.xx-.xx-x-", 57},
    {"Soft harp", SN_SOFTHARP, 100, SHAPE_TRIAD, "1---5---8---5---3---5---8---5---", 52},
    {"Throttle riff", SN_THROTTLEGTR, 84, SHAPE_POWER, "x-mmmmx-mmmmx-x-x-mmmmx-mmx-x-x-"},
    {"Buzzsaw guitar", SN_RAWGTR, 80, SHAPE_POWER, "x-x-x.x-x-x-x.xxx-x-x.x-x-m.x-x-"},
    {"Thunder guitar", SN_THUNDERGTR, 96, SHAPE_POWER, "x---------------x-------....x-x-"},
};

/* -------------------------------------------------------------- lead --- */
static const stj_part_t STJ_LEAD[] = {
    {"Off", SN_SOLO, 80, 0, "................", 0, "................"},
    {"Guitar solo", SN_SOLO, 92, 0, "f---e-d-c-d---..d-c-a---........f-f-g-h---g-f---h---i-h-g-f-----", 0,
     "f---e-d-c-d---..f-g-h-----......k---i-h-i-h-g-f-d---f---a-------"},
    {"Rock riff", SN_SOLO, 70, 0, "1-1.5-8-.8-5-1..1-1.5-8-..8-5-8.", 0,
     "1-1.5-8-.8-5-1..1-1.8-5-..5-8-5.1-1.5-8-.8-5-8..8-5-3-1-5-3-1---"},
    {"High hook", SN_LEADCLEAN, 80, 0, "h-.h-.f-h-.h-.i-h-.h-.f-d-----..", 0,
     "h-.h-.f-h-.h-.i-k-.k-.i-h-----..h-.h-.f-h-.h-.i-f-.f-.d-f-------"},
    {"Fast notes", SN_LEADCLEAN, 60, 0, "1358531513585853", 0,
     "1358531513585853853185318531585313585315135858531313535358588---"},
    {"Dark song", SN_LEADCLEAN, 100, 0, "a-------e---d---c-------b-------a-------c---d---d-----------....", 0,
     "a-------e---f---g-------e-------d-------c---b---a-----------...."},
    {"Synth hero", SN_SYNTH, 80, 0, "1---5---8--5--8-1---5---8-------", 0,
     "1---5---8--5--8-3---5---8-------8---5---3--5--3-1-------5---8---"},
    {"Siren", SN_SIREN, 100, 0, "f-------h-------g-------d-------", 0,
     "f-------h-------k-------i-------h-------f-------d-------f-------"},
    {"Small talk", SN_LEADCLEAN, 60, 0, "f.f.....h.f.....................d.d.....f.d.....................", 0,
     "f.f.....h.f.....................h.h.....i.k.........h.f........."},
    {"Snake", SN_BUZZ, 80, 0, "a-b-c-b-a-.a-.b-c-d-e-d-c-.b-.a.", 0,
     "a-b-c-b-a-.a-.b-c-d-e-f-g-.f-.e-d-e-d-c-b-.b-.c-d-c-b-c-a-----.."},
    {"Bee", SN_BUZZ, 60, 0, "aba.aba.cbc.dcb.aba.aba.dcd.edc.", 0,
     "aba.aba.cbc.dcb.efe.efe.gfe.fed.aba.aba.cbc.dcb.fed.edc.dcb.a..."},
    {"Slow burn", SN_SOLO, 96, 0, "F-----------d-c-A-------....c-d-F-------h---f---D---c---a-------", 0,
     "F-----------d-c-A-------....f-h-K-------i---h---F---d---f-------"},
    {"Blues guitar", SN_BLUES, 88, 0, "....c-d-F---e-d-c---a-------..a-....c-d-F---h-f-i---h-f-e-d-c-a-", 0,
     "....c-d-F---e-d-c---a-------..a-....f-h-K---i-h-f-h-f-d-c---a---"},
    {"Neon lead", SN_NEONLEAD, 100, 0, "f-----e---d-----c-----d---e-----h-----g---f-----e-----d---c-----", 0,
     "f-----e---d-----c-----d---e-----f-----g---h-----k-----i---h-----"},
    {"Sing along", SN_LALA, 84, 0, "f-f-g-h---g-f---d---f-----------f-f-g-h---i-h---g---f-----------", 0,
     "f-f-g-h---g-f---h---i-----------k-k-i-h---g-h---f---d---f-------"},
    {"Scream", SN_SCREAM, 84, 0, "F-F-F-..d-F-d-c-A-..a-c-D-------F-F-F-..h-F-d-c-K-------h-f-d-..", 0,
     "F-F-F-..d-F-d-c-A-..a-c-F-------H-H-H-..i-H-f-d-F-d-c-..A-------"},
    {"Surf twang", SN_SURFLEAD, 80, 0, "eeeeffffeeeeeeeeddddeeeeddddddddccccddddccccccccbbbbccccbbbbdddd", 0,
     "eeeeffffeeeeeeeegggghhhhggggggggffffeeeeddddccccbbbbccccddddeeee"},
    {"Wah wah", SN_WAH, 60, 0, "1..1.7.8..5.7...1..1.7.8..8.7.5.", 0,
     "1..1.7.8..5.7...1..1.8.7..5.3.1.1..1.7.8..5.7...8.8.7.5.7.5.3.1."},
    {"UFO", SN_UFO, 100, 0, "h-----------------------i-------d---------------g-------h-------", 0,
     "h---------------k-------i-------g---------------f-------d-------"},
    {"Bells", SN_BELLS, 100, 0, "h-----i-----k---j-----h---------f-----h-----i---h---------------", 0,
     "h-----i-----k---m-----k---------i-----h-----g---f---------------"},
    {"Glitter hook", SN_GLITTER, 84, 0, "f-.f-.g-f---e-d-g-.g-.h-g-----..h-.h-.i-h---g-f-d-e-f---e-----..", 0,
     "f-.f-.g-f---e-d-g-.g-.h-i-----..k---j-i-h---i-h-g-f-e---d-------"},
    {"Acid line", SN_ACID, 70, 0, "a.a-f.a.a-c.b.a.a.a-f.a.d-c.b-a.a.a-f.a.a-c.b.a.d.d-e.d.f-e.d.c.", 0,
     "a.a-f.h.f-e.c.a.a.a-f.h.i-h.f.e.a.a-f.h.f-e.c.a.d.d-g.f.e-d.c.b."},
    {"Hot trumpet", SN_TRUMPET, 84, 0, "e--h--j---h-j---k--j-h-f-----...g--i--l---k-i---k-j-h-f-d-----..", 0,
     "l--l--j---l-j---m--l--k-h-----..i--k--l---n-l---k-l-k-j-h-------"},
    {"Island breeze", SN_MELODICA, 86, 0, "..d-f---e-d-......e-g---f-e-......g-j---i-g-f-e-d-----------....", 0,
     "..h-i---h-f-......g-j---g-e-......e-f-g-f---e-d-f-----------...."},
    {"Velvet guitar", SN_SMOOTHGTR, 94, 0, "h---g-f-d-----..g---d-f-g-----..g-h-g-f-e---f---E-----d-e-------", 0,
     "h---g-f-i-----..i---h-g-d-----..e-f-g-h-G---f-e-f-----------...."},
    {"Vibraphone", SN_VIBES, 96, 0, "..c-d-f-e---d-c-a---..c-d-c-a---b-d-..e-h---g-e-f---d-b-d-----..", 0,
     "i---g-i-j-----....i-g-e-g---e-c-d-e-g-h-..g-e-d-b-d-f-h-f-----.."},
    {"Cloud voice", SN_CLOUDVOX, 100, 0, "h-----------i---f---------------e-------f---g---g-----------....", 0,
     "h-----------k---j-------i-------h---g---f-------g-----------...."},
    {"Steel guitar", SN_STEEL, 94, 0, "d-f-..H---f-e-d-E---d-e-f-----..g-h-..G---f-e-g-F-------d-e-f---", 0,
     "h-i-..H---g-f-d-E-f-e---d-e-f---G---f-g-h---g---f-----------...."},
    {"Shout along", SN_SHOUT, 80, 0, "f-f-f-f-h---f---g-----f-d-----..g-g-g-g-i---g---f-----e-f-----..", 0,
     "h-h-h-h-i---h---g---f---g---j---i---i---h---g---f-----------...."},
    {"Pixel hero", SN_PIXEL, 74, 0, "k.k-i.k-l---k-i-h.h-g.h-k---h---j.j-h.j-k---j-h-i-.g-.i-l-----..", 0,
     "n.n-l.n-l-k-i-k-m---l-k-h---k---j.k-l.m-n---m-l-l-..l.l-l-----.."},
    {"Hero horns", SN_HORNS, 96, 0, "a-----d---------b-----e-----d---c-----e---------d---b---c-------", 0,
     "f-----d-----f---g-----------f-e-e-----f-----h---h---------------"},
    {"Music box", SN_MUSICBOX, 100, 0, "i---h---i---k---i-------h-------j---k---j---f---g-----------....", 0,
     "i---h---i---k---l---m---i-------j---j---k---j---l---i---g-------"},
    {"Throttle solo", SN_THROTTLESOLO, 84, 0, "f-f.f-g-h-g-f-e-H---g-h-e-------f-f.f-g-h-i-h-g-G---f-d-g-f-e-d-", 0,
     "k.ihgfghi.hgfedce---H---h-g-e---fghifghighikhikiK-------i-h-g---"},
    {"Sneer", SN_SNEER, 78, 0, "f-f-i-f-h-f-g-f-f-f-i-f-j-i-h-g-g-g-f-f-g-g-h-g-i-i-h-g-e-------", 0,
     "k-k-i-k-i-h-g-h-i-------h-g-f---f-g-h-g-f-g-h-g-i-i-i-i-e---d---"},
    {"Scream solo", SN_SCREAMSOLO, 97, 0, "f-------..g-h-g-G-------f-------H---g-h-f-------I-----h-g-f-e---", 0,
     "k-------i---h-i-G-------i-h-g-f-h---K-------i-h-I-----------...."},
};

/* one-bar drum fills, taken in turn (the FX button) */
static const char *const STJ_FILL[3][4] = {
    {"X...X...X...X.x.", "X.xxX.xxX.......", "................", "........mmmmllll"},
    {"X.......X.x.x.x.", "x.x.X.x.X.X.XXXX", "................", "................"},
    {"X...x...X...x...", "....XX......XX..", "................", "..hh..mm..hh..ll"},
};

/* ------------------------------------------------------------- moods --- */
typedef struct { uint8_t root, third, fifth, sev; } stj_chord_t;   /* quarter tones: root above home; the others above root */
#define MAJ 8, 14
#define MIN 6, 14
#define MAJ7 8, 14, 22            /* with a seventh: only the pattern character 'j' plays it */
#define MIN7 6, 14, 20
#define DOM7 8, 14, 20
#define NEU 7, 14                /* neither major nor minor: a third between the keys */
typedef struct {
    const char *name;
    uint8_t bpm;
    uint8_t home;                /* pitch class of the home note, semitones from C */
    stj_chord_t chord[4];
    uint8_t nrung, rung[7];      /* the ladder, quarter tones above home */
    uint8_t pick[4];             /* beat, bass, chords, lead */
    uint8_t alt_snd;             /* the keys' sound while the lead is Off */
    uint8_t suits[4][3];         /* .. and three more for each knob that suit it: a start picks one of the four */
    int8_t swing;                /* % of a step moved from the 2nd half of a beat to the 1st; < 0: from every other step */
} stj_mood_t;
static const stj_mood_t STJ_MOOD[] = {
    {"Big Rock", 124, 9, {{0, MAJ}, {6, MAJ}, {20, MAJ}, {10, MAJ}}, 5, {0, 6, 10, 14, 20}, {1, 1, 2, 1}, SN_SOLO,
     {{2, 3, 6}, {2, 13, 3}, {1, 4, 13}, {2, 11, 12}}, 0},
    {"Dark", 112, 2, {{0, MIN}, {0, MIN}, {16, MAJ}, {20, MAJ}}, 5, {0, 6, 10, 14, 20}, {8, 7, 6, 5}, SN_LEADCLEAN,
     {{19, 9, 7}, {4, 17, 10}, {9, 10, 19}, {8, 18, 11}}, 0},
    {"Fast", 172, 7, {{0, MAJ}, {18, MIN}, {10, MAJ}, {14, MAJ}}, 5, {0, 4, 8, 14, 18}, {3, 2, 4, 3}, SN_LEADCLEAN,
     {{4, 5, 16}, {8, 5, 14}, {5, 16, 15}, {2, 14, 15}}, 0},
    {"Weird", 138, 4, {{0, NEU}, {3, NEU}, {0, NEU}, {10, NEU}}, 7, {0, 3, 7, 10, 14, 17, 21}, {11, 9, 11, 9}, SN_BUZZ,
     {{8, 9, 5}, {14, 16, 7}, {16, 18, 5}, {10, 7, 17}}, 0},
    {"Heavy", 78, 4, {{0, MIN}, {0, MIN}, {6, MAJ}, {2, MAJ}}, 5, {0, 6, 10, 14, 20}, {12, 10, 12, 11}, SN_SOLO,
     {{7, 2, 1}, {3, 7, 14}, {2, 3, 1}, {1, 15, 5}}, 0},
    {"Blues", 104, 7, {{0, MAJ}, {10, MAJ}, {0, MAJ}, {14, MAJ}}, 5, {0, 6, 10, 14, 20}, {13, 11, 13, 12}, SN_BLUES,
     {{1, 3, 10}, {6, 1, 15}, {8, 1, 6}, {1, 11, 8}}, 32},
    {"Night", 112, 6, {{0, MIN}, {16, MAJ}, {6, MAJ}, {20, MAJ}}, 5, {0, 6, 10, 14, 20}, {14, 12, 14, 13}, SN_NEONLEAD,
     {{6, 9, 10}, {1, 8, 4}, {9, 8, 1}, {6, 3, 5}}, 0},
    {"Party", 136, 2, {{0, MAJ}, {14, MAJ}, {18, MIN}, {10, MAJ}}, 5, {0, 4, 8, 14, 18}, {15, 13, 15, 14}, SN_LALA,
     {{6, 10, 1}, {1, 5, 6}, {8, 4, 13}, {3, 6, 2}}, 0},
    {"Garage", 156, 9, {{0, MAJ}, {0, MAJ}, {10, MAJ}, {6, MAJ}}, 5, {0, 6, 10, 14, 20}, {16, 14, 16, 15}, SN_SCREAM,
     {{3, 4, 1}, {1, 2, 9}, {5, 4, 1}, {2, 1, 10}}, 0},
    {"Surf", 164, 4, {{0, MIN}, {20, MAJ}, {16, MAJ}, {14, MAJ}}, 7, {0, 4, 6, 10, 14, 16, 20}, {17, 15, 17, 16}, SN_SURFLEAD,
     {{3, 5, 6}, {6, 1, 2}, {6, 5, 4}, {3, 4, 1}}, 0},
    {"Funk", 106, 9, {{0, MIN}, {0, MIN}, {10, MAJ}, {0, MIN}}, 5, {0, 6, 10, 14, 20}, {18, 16, 18, 17}, SN_WAH,
     {{10, 6, 9}, {13, 6, 9}, {8, 14, 5}, {8, 2, 12}}, -14},
    {"Space", 80, 5, {{0, MAJ}, {4, MAJ}, {0, MAJ}, {18, MIN}}, 7, {0, 4, 8, 12, 14, 18, 22}, {19, 17, 19, 18}, SN_UFO,
     {{8, 9, 7}, {4, 7, 12}, {9, 10, 6}, {13, 5, 7}}, 0},
    /* 0.5 */
    {"Mirrorball", 118, 0, {{0, MIN7}, {16, MAJ7}, {20, MAJ}, {14, MIN7}}, 5, {0, 6, 10, 14, 20}, {32, 21, 27, 20}, SN_GLITTER,
     {{6, 15, 14}, {5, 16, 18}, {18, 14, 25}, {13, 6, 14}}, 0},
    {"Warehouse", 132, 5, {{0, MIN}, {0, MIN}, {0, MIN}, {14, MIN}}, 5, {0, 6, 10, 14, 20}, {33, 22, 28, 21}, SN_ACID,
     {{14, 9, 26}, {12, 20, 9}, {14, 7, 20}, {6, 9, 17}}, 0},
    {"Hot Salsa", 100, 9, {{0, MIN}, {10, MIN}, {14, MAJ}, {10, MIN}}, 7, {0, 4, 6, 10, 14, 16, 22}, {34, 23, 29, 22}, SN_TRUMPET,
     {{8, 10, 18}, {15, 6, 5}, {21, 24, 5}, {19, 16, 3}}, 0},
    {"Hammock", 75, 0, {{0, MAJ}, {4, MIN}, {10, MAJ}, {0, MAJ}}, 5, {0, 4, 8, 14, 18}, {35, 24, 30, 23}, SN_MELODICA,
     {{19, 13, 25}, {4, 18, 6}, {8, 21, 6}, {14, 19, 5}}, 16},
    {"Velvet", 84, 3, {{0, MAJ7}, {8, MIN7}, {4, MIN7}, {10, MAJ7}}, 5, {0, 4, 8, 14, 18}, {36, 25, 31, 24}, SN_SMOOTHGTR,
     {{18, 10, 30}, {16, 18, 4}, {21, 8, 20}, {17, 14, 13}}, -14},
    {"Smoky Bar", 124, 5, {{0, MAJ7}, {18, MIN7}, {4, MIN7}, {14, DOM7}}, 6, {0, 4, 8, 14, 18, 22}, {37, 26, 32, 25}, SN_VIBES,
     {{13, 25, 21}, {6, 11, 4}, {21, 6, 8}, {19, 5, 12}}, 32},
    {"Cloud Nine", 84, 2, {{0, MAJ7}, {18, MIN7}, {10, MAJ7}, {4, MIN7}}, 5, {0, 4, 8, 14, 18}, {38, 27, 33, 26}, SN_CLOUDVOX,
     {{19, 31, 21}, {17, 4, 18}, {23, 26, 19}, {19, 18, 13}}, 0},
    {"Dusty Road", 108, 7, {{0, MAJ}, {10, MAJ}, {14, MAJ}, {0, MAJ}}, 5, {0, 4, 8, 14, 18}, {39, 28, 34, 27}, SN_STEEL,
     {{13, 1, 25}, {6, 1, 13}, {6, 5, 15}, {3, 12, 14}}, 0},
    {"Loud Kids", 184, 2, {{0, MAJ}, {10, MAJ}, {14, MAJ}, {10, MAJ}}, 5, {0, 4, 8, 14, 18}, {40, 29, 35, 28}, SN_SHOUT,
     {{4, 3, 16}, {2, 14, 5}, {4, 16, 5}, {15, 3, 14}}, 0},
    {"High Score", 150, 9, {{0, MIN}, {10, MIN}, {20, MAJ}, {6, MAJ}}, 5, {0, 6, 10, 14, 20}, {41, 30, 36, 29}, SN_PIXEL,
     {{9, 15, 14}, {12, 5, 19}, {14, 24, 22}, {13, 4, 6}}, 0},
    {"Big Screen", 76, 2, {{0, MIN}, {6, MAJ}, {20, MAJ}, {10, MAJ}}, 5, {0, 6, 10, 14, 20}, {42, 31, 37, 30}, SN_HORNS,
     {{7, 12, 8}, {10, 4, 17}, {25, 10, 22}, {18, 5, 14}}, 0},
    {"Sleepyhead", 72, 0, {{0, MAJ}, {8, MIN}, {10, MAJ}, {14, MAJ}}, 5, {0, 4, 8, 14, 18}, {43, 32, 38, 31}, SN_MUSICBOX,
     {{19, 31, 21}, {4, 17, 6}, {24, 6, 19}, {19, 14, 5}}, 0},
    {"Full Throttle", 148, 4, {{0, MIN}, {20, MAJ}, {0, MIN}, {16, MAJ}}, 5, {0, 6, 10, 14, 20}, {44, 33, 39, 32}, SN_THROTTLESOLO,
     {{5, 2, 16}, {8, 14, 3}, {2, 3, 16}, {1, 15, 2}}, 0},
    {"No Brakes", 196, 9, {{0, MIN}, {0, MIN}, {16, MAJ}, {14, MIN}}, 5, {0, 6, 10, 14, 20}, {45, 34, 40, 33}, SN_SNEER,
     {{4, 3, 40}, {2, 29, 14}, {4, 35, 16}, {15, 2, 10}}, 0},
    {"Cold Thunder", 68, 1, {{0, MIN}, {16, MAJ}, {10, MIN}, {14, MIN}}, 5, {0, 6, 10, 14, 20}, {46, 35, 41, 34}, SN_SCREAMSOLO,
     {{7, 12, 2}, {10, 7, 3}, {12, 10, 1}, {11, 12, 1}}, 0},
};
#define STJ_NMOOD NELEM(STJ_MOOD)
/* .. and three more beats for each mood. The Beat menu has a mood's seven first, then all the others */
static const uint8_t STJ_MORE[STJ_NMOOD][3] = {
    {20, 12, 28}, {21, 26, 10}, {22, 29, 17}, {23, 28, 16}, {24, 20, 8}, {25, 6, 18},
    {26, 21, 15}, {27, 3, 17}, {28, 22, 2}, {29, 22, 15}, {30, 27, 13}, {31, 21, 10},
    {26, 10, 27}, {6, 16, 23}, {30, 16, 27}, {21, 10, 31}, {25, 13, 21}, {18, 10, 31}, {14, 26, 10}, {17, 3, 18}, {22, 28, 5}, {26, 23, 6}, {24, 20, 2}, {10, 14, 25},
    {24, 20, 28}, {22, 28, 5}, {24, 42, 20}};
#define STJ_SUIT 7u
static uint32_t stj_suit(uint32_t m, uint32_t i)      /* the i-th beat that suits mood m, 0..6: its own, the new one, the rest */
{
    return i == 0u ? STJ_MOOD[m].pick[0] : i == 1u ? STJ_MORE[m][0] : i < 5u ? STJ_MOOD[m].suits[0][i - 2u] : STJ_MORE[m][i - 4u];
}
/* below the line in the Chords and Lead menus: one more choice, the arpeggio. It keeps the sound that was there; which
 * way it goes and how fast is the ARP button's (stj_rq.arp, .speed) */
enum { ARP_UP, ARP_DOWN, ARP_WAVE, ARP_SKIP, ARP_RANDOM, ARP_N };
static const char *const STJ_ARP[ARP_N] = {"Up", "Down", "Wave", "Skip", "Random"};
static const uint8_t STJ_REAL[4] = {NELEM(STJ_BEAT), NELEM(STJ_BASS), NELEM(STJ_CHORD), NELEM(STJ_LEAD)};   /* above it */
static const uint8_t STJ_COUNT[4] = {NELEM(STJ_BEAT), NELEM(STJ_BASS), NELEM(STJ_CHORD) + 1u, NELEM(STJ_LEAD) + 1u};
/* 0.3's new sounds belong to no mood: any start may bring one (first, how many) */
static const uint8_t STJ_NEW[4][2] = {{0, 0}, {18, 3}, {20, 7}, {19, 1}};
static const char *stj_name(uint32_t k, uint32_t i)   /* knob k's choice i; k 4: the moods */
{
    if (k < 4u && i >= STJ_REAL[k])
        return "Stairs ARP";
    return k == 0u ? STJ_BEAT[i].name : k == 1u ? STJ_BASS[i].name : k == 2u ? STJ_CHORD[i].name
         : k == 3u ? STJ_LEAD[i].name : STJ_MOOD[i].name;
}
