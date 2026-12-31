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
 *   chords  x the chord, m the chord damped with the hand, 1 3 5 8 one note of it (a picked chord); power chords only:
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
} stj_snd_t;

typedef struct { const char *name; uint8_t kit; int8_t tune, tone, decay, snap; uint8_t lvl; const char *lane[4]; } stj_beat_t;
/* pat2: a lead's answer: it plays pat for four bars, then pat2 for four, and so on (it does not begin with '-')
 * lo: the octave a triad is folded into starts at this MIDI note, 0 = as the guitars (52, single notes 45) */
typedef struct { const char *name; uint8_t snd, gate, shape; const char *pat; uint8_t lo; const char *pat2; } stj_part_t;   /* gate: % of the last step */

enum { SN_ROCKBASS, SN_PUNKBASS, SN_DEEPBASS, SN_DARKBASS, SN_FUZZBASS,
       SN_DOOMBASS, SN_ROUNDBASS, SN_NEONBASS, SN_FUNKBASS, SN_SPACEBASS,
       SN_BIGGTR, SN_CRUNCHGTR, SN_CLEANGTR, SN_ORGAN, SN_PAD, SN_CHOIR, SN_WEIRDGTR,
       SN_DOOMGTR, SN_BOOGIEGTR, SN_NEON, SN_PARTYGTR, SN_NOISEGTR, SN_SURFGTR, SN_SCRATCH, SN_STARS,
       SN_SOLO, SN_LEADCLEAN, SN_SYNTH, SN_SIREN, SN_BUZZ,
       SN_BLUES, SN_NEONLEAD, SN_LALA, SN_SCREAM, SN_SURFLEAD, SN_WAH, SN_UFO,
       SN_FATBASS, SN_SNAPBASS, SN_SQUELCH, SN_WARMKEYS, SN_EPIANO, SN_BRASS, SN_GLASS, SN_PLUCKS, SN_STRINGS, SN_SUNRISE, SN_BELLS, SN_N };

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
};

/* one-bar drum fills, taken in turn (the FX button) */
static const char *const STJ_FILL[3][4] = {
    {"X...X...X...X.x.", "X.xxX.xxX.......", "................", "........mmmmllll"},
    {"X.......X.x.x.x.", "x.x.X.x.X.X.XXXX", "................", "................"},
    {"X...x...X...x...", "....XX......XX..", "................", "..hh..mm..hh..ll"},
};

/* ------------------------------------------------------------- moods --- */
typedef struct { uint8_t root, third, fifth; } stj_chord_t;   /* quarter tones: root above home; the others above root */
#define MAJ 8, 14
#define MIN 6, 14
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
};
#define STJ_NMOOD NELEM(STJ_MOOD)
/* .. and three more beats for each mood. The Beat menu has a mood's seven first, then all the others */
static const uint8_t STJ_MORE[STJ_NMOOD][3] = {
    {20, 12, 28}, {21, 26, 10}, {22, 29, 17}, {23, 28, 16}, {24, 20, 8}, {25, 6, 18},
    {26, 21, 15}, {27, 3, 17}, {28, 22, 2}, {29, 22, 15}, {30, 27, 13}, {31, 21, 10}};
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
