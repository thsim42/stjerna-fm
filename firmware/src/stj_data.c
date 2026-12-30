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
 *   bass    1 3 5 the chord's notes, 8 the octave, a digit after the root is above it
 *   chords  x the chord, m the chord damped with the hand, 1 3 5 8 one note of it (a picked chord)
 *   lead    1 3 5 8 the chord's notes; a .. o the ladder's rungs from the home note up */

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
} stj_snd_t;

typedef struct { const char *name; uint8_t kit; int8_t tune, tone, decay, snap; uint8_t lvl; const char *lane[4]; } stj_beat_t;
typedef struct { const char *name; uint8_t snd, gate, shape; const char *pat; } stj_part_t;   /* gate: % of the last step */

enum { SN_ROCKBASS, SN_PUNKBASS, SN_DEEPBASS, SN_DARKBASS, SN_FUZZBASS,
       SN_BIGGTR, SN_CRUNCHGTR, SN_CLEANGTR, SN_ORGAN, SN_PAD, SN_CHOIR, SN_WEIRDGTR,
       SN_SOLO, SN_LEADCLEAN, SN_SYNTH, SN_SIREN, SN_BUZZ, SN_N };

#define E_ANALOG 0
#define E_VOICE 5
#define E_TRIO 6
#define E_WHEEL 7
#define E_PHYS 9
#define STR 1                    /* PHYS MODEL: the plucked string */
static const stj_snd_t STJ_SND[SN_N] = {
/*                eng       e1..e8                               A   D    S    R   fe  mode      gl vib lvl pan ch  dl  rv  amp         drive */
[SN_ROCKBASS]  = {E_PHYS,   {STR, 36, 50, 104, 44, 100, 0, 4},   0, 100, 127, 34,  0, V_MONO,    0,  0, 99,  0,  0,  0,  4, AMP_CRUNCH, 34},
[SN_PUNKBASS]  = {E_PHYS,   {STR, 40, 74, 100, 30, 110, 0, 12},  0, 100, 127, 28,  0, V_MONO,    0,  0, 101,  0,  0,  0,  4, AMP_CRUNCH, 62},
[SN_DEEPBASS]  = {E_ANALOG, {3, 0, 0, 0, 60, 0, 30, 0},          2,  70, 110, 34,  6, V_MONO,    0,  0, 78,  0,  0,  0,  4, AMP_OFF, 0},
[SN_DARKBASS]  = {E_PHYS,   {STR, 34, 62, 112, 40, 100, 0, 6},   0, 110, 127, 44,  0, V_MONO,    0,  0, 105,  0, 60,  0, 16, AMP_CRUNCH, 12},
[SN_FUZZBASS]  = {E_ANALOG, {1, 8, 40, 0, 58, 30, 30, 40},       0,  70,  90, 26, 24, V_MONO,    0,  0, 77,  0,  0,  0,  4, AMP_FUZZ, 60},

[SN_BIGGTR]    = {E_PHYS,   {STR, 38, 70, 118, 44, 110, 0, 6},   0, 110, 127, 40,  0, V_POLY,    0,  0, 84, -26,  8,  0, 22, AMP_LOUD, 84},
[SN_CRUNCHGTR] = {E_PHYS,   {STR, 38, 72, 108, 40, 110, 0, 8},   0, 110, 127, 34,  0, V_POLY,    0,  0, 85, -26,  0,  0, 14, AMP_CRUNCH, 74},
[SN_CLEANGTR]  = {E_PHYS,   {STR, 38, 44, 112, 60, 90, 0, 6},    0, 110, 127, 66,  0, V_POLY,    0,  0, 122, -22, 70, 30, 44, AMP_CRUNCH, 8},
[SN_ORGAN]     = {E_WHEEL,  {7, 0, 0, 0, 0, 60, 80, 2},          2,  64, 127, 40,  0, V_POLY,    0,  0,  81, -16,  0,  0, 26, AMP_CRUNCH, 20},
[SN_PAD]       = {E_ANALOG, {0, 25, 64, 0, 66, 10, 0, 32},      64,  90, 115, 78,  5, V_POLY,    0,  0,  67,   0, 60, 14, 70, AMP_OFF, 0},
[SN_CHOIR]     = {E_VOICE,  {0, 0, 0, 0, 40, 22, 60, 0},        66,  90, 115, 78,  0, V_POLY,    0,  0, 60,   0, 70, 10, 80, AMP_OFF, 0},
[SN_WEIRDGTR]  = {E_PHYS,   {STR, 20, 84, 104, 30, 120, 0, 12}, 0, 110, 127, 30,  0, V_POLY,    0,  0, 92, -26,  0, 10, 16, AMP_CRUNCH, 96},

[SN_SOLO]      = {E_PHYS,   {STR, 38, 58, 127, 60, 110, 0, 4},   0, 120, 127, 50,  0, V_MONO,    0,  1, 91,  24, 10, 44, 34, AMP_LOUD, 110},
[SN_LEADCLEAN] = {E_PHYS,   {STR, 38, 54, 116, 56, 100, 0, 10},  0, 120, 127, 60,  0, V_MONO,    0,  1, 96,  24, 50, 50, 44, AMP_CRUNCH, 30},
[SN_SYNTH]     = {E_ANALOG, {0, 12, 64, 0, 84, 30, 20, 64},      3,  70, 100, 48, 20, V_MONO,    0,  1,  90,  20, 20, 48, 32, AMP_OFF, 0},
[SN_SIREN]     = {E_ANALOG, {0, 8, 40, 0, 76, 40, 30, 64},      30,  80, 120, 60, 10, V_LEGATO, 62, 14,  78,  20, 20, 50, 50, AMP_LOUD, 40},
[SN_BUZZ]      = {E_PHYS,   {STR, 12, 84, 112, 34, 120, 0, 14},  0, 110, 127, 34,  0, V_MONO,    0,  0, 90,  24,  0, 30, 20, AMP_FUZZ, 90},
};

/* ------------------------------------------------------------- beats --- */
/* KIT values: eng_drum.c DK_* (0 STD, 4 .. 8 the model kits, 9 DEEP, 10 TIGHT) */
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
};

/* -------------------------------------------------------------- lead --- */
static const stj_part_t STJ_LEAD[] = {
    {"Off", SN_SOLO, 80, 0, "................"},
    {"Guitar solo", SN_SOLO, 92, 0, "f---e-d-c-d---..d-c-a---........f-f-g-h---g-f---h---i-h-g-f-----"},
    {"Rock riff", SN_SOLO, 70, 0, "1-1.5-8-.8-5-1..1-1.5-8-..8-5-8."},
    {"High hook", SN_LEADCLEAN, 80, 0, "h-.h-.f-h-.h-.i-h-.h-.f-d-----.."},
    {"Fast notes", SN_LEADCLEAN, 60, 0, "1358531513585853"},
    {"Dark song", SN_LEADCLEAN, 100, 0, "a-------e---d---c-------b-------a-------c---d---d-----------...."},
    {"Synth hero", SN_SYNTH, 80, 0, "1---5---8--5--8-1---5---8-------"},
    {"Siren", SN_SIREN, 100, 0, "f-------h-------g-------d-------"},
    {"Small talk", SN_LEADCLEAN, 60, 0, "f.f.....h.f.....................d.d.....f.d....................."},
    {"Snake", SN_BUZZ, 80, 0, "a-b-c-b-a-.a-.b-c-d-e-d-c-.b-.a."},
    {"Bee", SN_BUZZ, 60, 0, "aba.aba.cbc.dcb.aba.aba.dcd.edc."},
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
} stj_mood_t;
static const stj_mood_t STJ_MOOD[] = {
    {"Big Rock", 124, 9, {{0, MAJ}, {6, MAJ}, {20, MAJ}, {10, MAJ}}, 5, {0, 6, 10, 14, 20}, {1, 1, 2, 1}, SN_SOLO},
    {"Dark", 112, 2, {{0, MIN}, {0, MIN}, {16, MAJ}, {20, MAJ}}, 5, {0, 6, 10, 14, 20}, {8, 7, 6, 5}, SN_LEADCLEAN},
    {"Fast", 172, 7, {{0, MAJ}, {18, MIN}, {10, MAJ}, {14, MAJ}}, 5, {0, 4, 8, 14, 18}, {3, 2, 4, 3}, SN_LEADCLEAN},
    {"Weird", 138, 4, {{0, NEU}, {3, NEU}, {0, NEU}, {10, NEU}}, 7, {0, 3, 7, 10, 14, 17, 21}, {11, 9, 11, 9}, SN_BUZZ},
};
#define STJ_NMOOD NELEM(STJ_MOOD)
static const uint8_t STJ_COUNT[4] = {NELEM(STJ_BEAT), NELEM(STJ_BASS), NELEM(STJ_CHORD), NELEM(STJ_LEAD)};
static const char *stj_name(uint32_t k, uint32_t i)   /* knob k's choice i; k 4: the moods */
{
    return k == 0u ? STJ_BEAT[i].name : k == 1u ? STJ_BASS[i].name : k == 2u ? STJ_CHORD[i].name
         : k == 3u ? STJ_LEAD[i].name : STJ_MOOD[i].name;
}
