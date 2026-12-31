/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: HELP. While REC is held the screen explains the one he is on: a small FM-1 with the knobs and buttons he needs
 * lit up, and below it at most four big lines, in the letters of the menus. No smaller letters here: a text that does not
 * fit gets fewer words, or a page more. Pages turn by themselves. The knobs and buttons work meanwhile, the help follows. */
typedef struct {
    const char *key, *what;                              /* what to touch, on a coloured label; what it does */
    uint8_t icon;                                        /* a picture + 1, 0 none */
} su_line_t;
typedef struct {
    const char *name;
    uint8_t icon, more;                                  /* more: the next page belongs to this screen too */
    uint32_t lit;                                        /* SH_* */
    su_line_t line[4];
} su_help_t;
#define SH_B(b) (1u << (b))                              /* a button (panel.c) .. */
#define SH_E(e) (1u << (NB + (e)))                       /* .. a knob */
#define SH_KEYS (1u << (NB + NE))                        /* .. the white keys */
#define SH_BLACK (1u << (NB + NE + 1u))
#define SH_K14 (SH_E(EN_K1) | SH_E(EN_K2) | SH_E(EN_K3) | SH_E(EN_K4))
#define SU_PAGE 4000u
#define SU_ROWH 31                                       /* a big line */
enum { HP_BAND, HP_KNOBS, HP_TRICKS, HP_BUTTONS, HP_KEYS, HP_KEYS2, HP_PLAY, HP_HOME, HP_BEAT, HP_BASS, HP_CHORD, HP_LEAD, HP_MOOD, HP_SONGS, HP_MARKS,
       HP_HOLD, HP_TEMPO, HP_VOL, HP_VOL2, HP_ARP, HP_SOUND, HP_ROOM, HP_ROOM2, HP_CLEAR, HP_SAVE, HP_REPLACE, HP_LOSE, HP_EDIT, HP_EDIT2, HP_AUTO, HP_N };
static const su_help_t SU_HELP[HP_N] = {
    /* the main screen, while the band plays */
    [HP_BAND] = {"Turn a knob", SI_CHORD, 1, SH_K14, {{"KNOB 1", "Beat", SI_BEAT + 1}, {"KNOB 2", "Bass", SI_BASS + 1}, {"KNOB 3", "Chords", SI_CHORD + 1}, {"KNOB 4", "Lead", SI_LEAD + 1}}},
    [HP_KNOBS] = {"More knobs", SI_TEMPO, 1, SH_E(EN_PRESET) | SH_E(EN_SELECT) | SH_E(EN_ALGO), {{"PRESETS", "Song"}, {"SELECT", "Speed"}, {"ALGORITHM", "Volume"}}},
    [HP_TRICKS] = {"Quick tricks", SI_MOOD, 1, SH_B(B_FX) | SH_B(B_SCL) | SH_B(B_ENV) | SH_B(B_LFO), {{"FX", "Drum fill"}, {"SCL", "Stutter"}, {"ENV", "Tape stop"}, {"LFO", "Go higher"}}},
    [HP_BUTTONS] = {"More tricks", SI_ROBOT, 1, SH_B(B_GLO) | SH_B(B_SEQ) | SH_B(B_EDIT) | SH_B(B_SAVE), {{"GLO", "Hold: wobble"}, {"SEQ", "Autoplay"}, {"EDIT", "Your own beat"}, {"SAVE", "Keep the song"}}},
    [HP_KEYS] = {"The keys", SI_LEAD, 1, SH_E(EN_K2) | SH_E(EN_K3) | SH_E(EN_K4) | SH_KEYS | SH_BLACK, {{"KNOB 2 3 4", "Pick the part"}, {"KEYS", "Add or remove notes"}}},
    [HP_KEYS2] = {"The keys", SI_LEAD, 1, SH_KEYS | SH_BLACK | SH_B(B_OCTDN) | SH_B(B_OCTUP), {{"OCT+", "Notes that fit"}, {"OCT-", "All notes"}}},
    [HP_PLAY] = {"Stop or reset", SI_AGAIN, 1, SH_B(B_PLAY) | SH_B(B_HOME), {{"PLAY", "The big ending"}, {"HOME, two times", "Everything as new"}}},
    [HP_HOME] = {"Hold HOME", SI_ROOM, 0, SH_B(B_HOME) | SH_K14 | SH_E(EN_SELECT), {{"HOME + KNOB 1-4", "Dark or bright"}, {"HOME + SELECT", "Small room or space"}}},
    /* the menus */
    [HP_BEAT] = {"Beat", SI_BEAT, 0, SH_E(EN_K1) | SH_B(B_EDIT), {{"KNOB 1", "Pick a beat"}, {"WAIT", "It starts"}, {"EDIT", "Change it"}}},
    [HP_BASS] = {"Bass", SI_BASS, 0, SH_E(EN_K2) | SH_KEYS | SH_BLACK, {{"KNOB 2", "Pick a bass"}, {"WAIT", "It starts"}, {"KEYS", "Add notes"}, {"LIT KEY", "It plays"}}},
    [HP_CHORD] = {"Chords", SI_CHORD, 0, SH_E(EN_K3) | SH_KEYS | SH_BLACK, {{"KNOB 3", "Pick one"}, {"WAIT", "It starts"}, {"KEYS", "Add notes"}, {"LIT KEY", "It plays"}}},
    [HP_LEAD] = {"Lead", SI_LEAD, 0, SH_E(EN_K4) | SH_KEYS | SH_BLACK, {{"KNOB 4", "Pick a lead"}, {"WAIT", "It starts"}, {"KEYS", "Add notes"}, {"LIT KEY", "It plays"}}},
    [HP_MOOD] = {"Songs", SI_STAR, 0, SH_E(EN_PRESET), {{"PRESETS", "Pick a song"}, {"WAIT", "It starts"}}},     /* the list while the band plays */
    [HP_SONGS] = {"Songs", SI_STAR, 1, SH_E(EN_PRESET) | SH_B(B_PLAY), {{"PRESETS", "Pick one"}, {"PLAY", "Start it"}}},   /* .. stopped */
    [HP_MARKS] = {"Like it?", SI_STAR, 1, SH_B(B_FX), {{"FX", "Mark the song"}, {0, "Favourite", SI_STAR + 1}, {0, "Never by itself", SI_NO + 1}}},
    [HP_HOLD] = {"Saved songs", SI_DISK, 0, SH_B(B_PLAY), {{"PLAY, hold it", "Go to your songs"}}},
    [HP_TEMPO] = {"Tempo", SI_TEMPO, 0, SH_E(EN_SELECT), {{"SELECT, to the left", "Slower"}, {"SELECT, to the right", "Faster"}}},
    [HP_VOL] = {"Volume", SI_BASS, 1, SH_E(EN_ALGO) | SH_K14, {{"KNOB 1 2 3 4", "Pick the part"}, {"ALGORITHM", "Softer or louder"}}},
    [HP_VOL2] = {"Volume", SI_BASS, 0, SH_E(EN_ALGO), {{"SMALL DOT", "The normal volume"}}},
    [HP_ARP] = {"Stairs ARP", SI_UP, 0, SH_B(B_ARP) | SH_KEYS | SH_BLACK, {{"ARP", "Next stairs"}, {"HOLD ARP", "Faster"}, {"KEYS", "Pick notes"}}},
    [HP_SOUND] = {"Sound", SI_ROOM, 1, SH_B(B_HOME) | SH_K14, {{"HOME + KNOB 1-4", "Dark or bright"}}},
    [HP_ROOM] = {"Room", SI_ROOM, 1, SH_B(B_HOME) | SH_E(EN_SELECT) | SH_E(EN_ALGO), {{"HOME + SELECT", "The whole band"}, {"HOME + ALGORITHM", "Only one part"}}},
    [HP_ROOM2] = {"Room", SI_ROOM, 0, SH_B(B_HOME) | SH_E(EN_SELECT) | SH_E(EN_ALGO), {{"LEFT", "Small room"}, {"RIGHT", "Big space"}, {"DOT", "The normal"}}},
    [HP_CLEAR] = {"Clear", SI_AGAIN, 0, SH_B(B_HOME), {{"HOME, once more", "Everything as new"}, {"WAIT", "Nothing changes"}}},
    [HP_SAVE] = {"Save song", SI_DISK, 0, SH_E(EN_SELECT) | SH_B(B_SAVE), {{"SELECT", "Pick a place"}, {"SAVE", "Keep it"}, {"CANCEL", "At the end"}}},
    [HP_REPLACE] = {"Replace?", SI_DISK, 0, SH_B(B_SAVE), {{"SAVE", "Yes, replace"}, {"WAIT", "No, keep it"}}},
    [HP_LOSE] = {"Not saved!", SI_DISK, 0, SH_B(B_PLAY) | SH_B(B_SAVE), {{"PLAY", "Open anyway"}, {"SAVE", "Keep it first"}, {"WAIT", "Go back"}}},
    [HP_EDIT] = {"Your beat", SI_KICK, 1, SH_B(B_EDIT) | SH_KEYS, {{"KEYS", "Hits on or off"}, {"EDIT", "Next instrument"}}},
    [HP_EDIT2] = {"Your beat", SI_KICK, 0, SH_KEYS, {{"LIT KEY", "A hit"}, {"DARK KEY", "No hit"}}},
    [HP_AUTO] = {"Autoplay", SI_ROBOT, 0, SH_B(B_SEQ), {{"SEQ", "Plays by itself"}, {"TOUCH ANYTHING", "Now you play"}}},
};
static uint32_t su_help_of(void)                         /* the help of the screen he is on (its first page) */
{
    static const uint8_t OF[SUM_NONE + 1] = {
        [SUM_BEAT] = HP_BEAT, [SUM_BASS] = HP_BASS, [SUM_CHORD] = HP_CHORD, [SUM_LEAD] = HP_LEAD, [SUM_MOOD] = HP_MOOD,
        [SUM_TEMPO] = HP_TEMPO, [SUM_VOL] = HP_VOL, [SUM_ARP] = HP_ARP, [SUM_SOUND] = HP_SOUND, [SUM_ROOM] = HP_ROOM,
        [SUM_CLEAR] = HP_CLEAR, [SUM_SAVE] = HP_SAVE, [SUM_REPLACE] = HP_REPLACE, [SUM_LOSE] = HP_LOSE,
        [SUM_EDIT] = HP_EDIT, [SUM_AUTO] = HP_AUTO};       /* (the others: the main screen's) */
    if (stj_rq.autop)
        return HP_AUTO;
    return su_stopped() && (su.open == SUM_NONE || su.open == SUM_FIRST || su.open >= SUM_STAR) ? HP_SONGS : OF[su.open];
}

/* the FM-1 from above, 240 x 80: what is lit is what to touch */
static uint16_t su_lit(uint32_t h, uint32_t bit) { return h & bit ? SC_STAR : SC_LOW; }
static void su_fm1(uint32_t h)
{
    static const uint8_t KNOB[4][3] = {{34, 13, EN_SELECT}, {14, 33, EN_PRESET}, {34, 33, EN_ALGO}, {14, 13, NE}};
    static const uint8_t BTN[12] = {B_FX, B_SCL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC};
    uint32_t i, k;
    cv_begin(240, 80, SC_BG);
    cv_rrect(8, 0, 224, 80, 8, SC_CARD, SC_BG);
    for (i = 0; i < 4u; i++) {
        uint32_t on = KNOB[i][2] < NE && (h & SH_E(KNOB[i][2]));
        cv_rrect(8 + KNOB[i][0] - 7, KNOB[i][1] - 7, 14, 14, 7, on ? SC_STAR : SC_LOW, SC_CARD);
        cv_rect(8 + KNOB[i][0] - 1, KNOB[i][1] - 7, 2, 5, SC_CARD);
    }
    cv_rrect(14, 44, 18, 7, 3, su_lit(h, SH_B(B_OCTDN)), SC_CARD);
    cv_rrect(35, 44, 18, 7, 3, su_lit(h, SH_B(B_OCTUP)), SC_CARD);
    cv_rrect(64, 5, 48, 46, 4, SC_BG, SC_CARD);          /* the screen, with a star */
    for (i = 0; i < 4u; i++) {                           /* KNOB 1 .. 4 in their parts' colours */
        cv_rrect(126 + (int32_t)i * 27, 5, 16, 16, 8, h & SH_E(EN_K1 + i) ? SU_COL[i] : SC_LOW, SC_CARD);
        cv_rect(133 + (int32_t)i * 27, 5, 2, 6, SC_CARD);
    }
    for (i = 0; i < 12u; i++)
        cv_rrect(122 + (int32_t)(i % 6u) * 18, i < 6u ? 27 : 40, 15, 10, 3, su_lit(h, SH_B(BTN[i])), SC_CARD);
    for (i = k = 0; i < 27u; i++) {                      /* the keys */
        if (0x5AD5AD5u >> i & 1u) {
            cv_rrect(13 + (int32_t)k * 13 + (int32_t)k / 2, 66, 11, 12, 4, su_lit(h, SH_KEYS), SC_CARD);
            k++;
        } else
            cv_rrect(6 + (int32_t)k * 13 + (int32_t)k / 2, 54, 11, 10, 4, su_lit(h, SH_BLACK), SC_CARD);
    }
    cv_blit(0, 36);
}
static uint16_t su_help_col(uint32_t h, uint32_t i)      /* a part's own help, and the four knobs, in the parts' colours */
{
    return h >= HP_BEAT && h <= HP_LEAD ? SU_COL[h - HP_BEAT] : h == HP_BAND ? SU_COL[i] : SC_STAR;
}
static void su_help_page(uint32_t h, uint32_t page, uint32_t pages)
{
    const su_help_t *d = &SU_HELP[h];
    uint16_t col = h == HP_BAND ? SC_STAR : su_help_col(h, 0);
    int32_t w = 0, t = 0, y, n = 0, rows, side;
    uint32_t i;
    cv_begin(240, 36, SC_BG);
    su_icon(8, 2, d->icon, col, SC_BG);
    cv_text(48, 4, &AF_B, d->name, col);
    su_icon(202, 2, SI_HELP, SC_SOFT, SC_BG);
    cv_blit(0, 0);
    su_fm1(d->lit);
    for (i = 0; i < 4u && d->line[i].what; i++, n++) {   /* the widest label, the widest text */
        int32_t a = d->line[i].key ? text_w(&AF_B, d->line[i].key) + 10 : 0, b = text_w(&AF_B, d->line[i].what);
        w = a > w ? a : w;
        t = b > t ? b : t;
    }
    side = w + 14 + t <= (pages > 1u ? 230 : 238);                             /* all fit beside their labels; or else below them */
    rows = side ? n : 2 * n;
    y = (124 - rows * SU_ROWH) / 2 + 1;
    cv_begin(240, 124, SC_BG);
    for (i = 0; i < (uint32_t)n; i++) {
        const su_line_t *l = &d->line[i];
        uint16_t c = su_help_col(h, i);
        if (l->key) {
            cv_rrect(6, y + 1, side ? w : text_w(&AF_B, l->key) + 10, 28, 7, c, SC_BG);
            cv_text_on(11, y + 1, &AF_B, l->key, SC_BG, c);
        }
        y += side ? 0 : SU_ROWH - 2;
        cv_text(side ? w + 14 : 11, y + 1, &AF_B, l->what, SC_TEXT);
        if (l->icon) {
            int32_t x = l->key ? 190 : w - 28;
            su_icon(x, y - 1, l->icon - 1u, c, SC_BG);
            if (l->icon == SI_NO + 1) {                  /* the no-entrance sign: red, a white bar */
                cv_rrect(x + 4, y + 3, 24, 24, 12, RGB(240, 52, 60), SC_BG);
                cv_rect(x + 9, y + 13, 14, 5, SC_TEXT);
            }
        }
        y += side ? SU_ROWH : SU_ROWH + 2;
    }
    for (i = 0; pages > 1u && i < pages; i++)            /* which page */
        cv_rrect(232, 62 - 6 * (int32_t)pages + 12 * (int32_t)i, 7, 7, 3, i == page ? SC_TEXT : SC_LOW, SC_BG);
    cv_blit(0, 116);
}
static void su_help(void)
{
    uint32_t h = su_help_of(), n = 1, p;
    while (SU_HELP[h + n - 1u].more)
        n++;
    p = (fm1_ms - su.help_t) / SU_PAGE % n;
    if (su_new(0, h + p))
        su_help_page(h + p, p, n);
}
