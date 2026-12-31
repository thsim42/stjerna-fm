/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: HELP. While REC is held the screen explains the one he is on: a small FM-1 with the knobs and buttons he needs
 * lit up, and three short lines at most. The main screen has more to tell: its pages turn by themselves. The knobs and
 * buttons work meanwhile, and the help follows. */
typedef struct {
    const char *name;
    uint8_t icon;
    uint32_t lit;                                        /* SH_* */
    const char *line[3][2];                              /* what to touch; what it does */
} su_help_t;
#define SH_B(b) (1u << (b))                              /* a button (panel.c) .. */
#define SH_E(e) (1u << (NB + (e)))                       /* .. a knob */
#define SH_KEYS (1u << (NB + NE))                        /* .. the white keys */
#define SH_BLACK (1u << (NB + NE + 1u))
#define SH_K14 (SH_E(EN_K1) | SH_E(EN_K2) | SH_E(EN_K3) | SH_E(EN_K4))
#define SU_PAGES 6u
#define SU_PAGE 5000u
enum { HP_BAND, HP_BEAT = SU_PAGES, HP_BASS, HP_CHORD, HP_LEAD, HP_MOOD, HP_TEMPO, HP_VOL, HP_ARP, HP_SOUND, HP_ROOM, HP_CLEAR,
       HP_SAVE, HP_REPLACE, HP_OPEN, HP_LOSE, HP_EDIT, HP_AUTO, HP_N };
static const su_help_t SU_HELP[HP_N] = {
    /* the main screen's pages */
    {"Your band", SI_CHORD, SH_K14 | SH_B(B_HOME), {{0, 0}, {"KNOB 1 2 3 4", "Turn: change the band"}, {"HOME + KNOB 1 2 3 4", "Hold and turn: the sound"}}},
    {"Play", SI_STAR, SH_B(B_PLAY) | SH_B(B_HOME), {{"PLAY", "Start. Again: big ending"}, {"PLAY, hold it when stopped", "Open a saved song"}, {"HOME, two times", "Everything as new"}}},
    {"More knobs", SI_TEMPO, SH_E(EN_PRESET) | SH_E(EN_SELECT) | SH_E(EN_ALGO), {{"PRESETS", "Another mood"}, {"SELECT", "Slower or faster"}, {"ALGORITHM", "One part softer or louder"}}},
    {"Quick tricks", SI_MOOD, SH_B(B_FX) | SH_B(B_SCL) | SH_B(B_ENV) | SH_B(B_LFO), {{"FX  and  SCL", "Drum fill  and  stutter"}, {"ENV", "The tape stops"}, {"LFO, 1 to 3 times", "The band goes higher"}}},
    {"More buttons", SI_ROBOT, SH_B(B_GLO) | SH_B(B_EDIT) | SH_B(B_SAVE), {{"GLO", "The band plays by itself"}, {"EDIT", "Change the beat"}, {"SAVE", "Keep your song"}}},
    {"The keys", SI_LEAD, SH_KEYS | SH_BLACK | SH_B(B_OCTDN) | SH_B(B_OCTUP), {{"KEYS, after KNOB 2 3 or 4", "Press: add or remove notes"}, {"OCT+", "Only notes that fit"}, {"OCT-", "All notes, crazy ones too"}}},
    /* the menus */
    {"Beat", SI_BEAT, SH_E(EN_K1) | SH_B(B_EDIT), {{"KNOB 1", "Turn: pick another beat"}, {"THEN WAIT", "It starts by itself"}, {"EDIT", "Change the beat yourself"}}},
    {"Bass", SI_BASS, SH_E(EN_K2) | SH_KEYS | SH_BLACK, {{"KNOB 2", "Turn: pick another one"}, {"KEYS", "Press: add or remove notes"}, {"LIGHTS", "Lit keys are playing"}}},
    {"Chords", SI_CHORD, SH_E(EN_K3) | SH_KEYS | SH_BLACK, {{"KNOB 3", "Turn: pick another one"}, {"KEYS", "Press: add or remove notes"}, {"LIGHTS", "Lit keys are playing"}}},
    {"Lead", SI_LEAD, SH_E(EN_K4) | SH_KEYS | SH_BLACK, {{"KNOB 4", "Turn: pick another one"}, {"KEYS", "Press: add or remove notes"}, {"LIGHTS", "Lit keys are playing"}}},
    {"Mood", SI_STAR, SH_E(EN_PRESET), {{"PRESETS", "Turn: pick another mood"}, {"THEN WAIT", "It starts by itself"}, {"GOOD TO KNOW", "The whole band changes"}}},
    {"Tempo", SI_TEMPO, SH_E(EN_SELECT), {{"SELECT, to the left", "Slower"}, {"SELECT, to the right", "Faster"}, {0, 0}}},
    {"Volume", SI_BASS, SH_E(EN_ALGO) | SH_K14, {{"ALGORITHM", "Turn: softer or louder"}, {"WHICH PART?", "The last one you changed"}, {"THE SMALL DOT", "How it was made"}}},
    {"Stairs ARP", SI_UP, SH_B(B_ARP) | SH_KEYS | SH_BLACK, {{"ARP", "Press: next stairs"}, {"ARP, hold it", "Faster: x1, x2, x4"}, {"KEYS", "Press: pick the steps"}}},
    {"Sound", SI_ROOM, SH_B(B_HOME) | SH_K14 | SH_E(EN_SELECT) | SH_E(EN_ALGO), {{"HOME + KNOB 1 2 3 4", "Left: dark. Right: bright"}, {"HOME + SELECT", "The band: room to space"}, {"HOME + ALGORITHM", "One part: room to space"}}},
    {"Room", SI_ROOM, SH_B(B_HOME) | SH_E(EN_SELECT) | SH_E(EN_ALGO), {{"HOME + SELECT", "The band: room to space"}, {"HOME + ALGORITHM", "One part: room to space"}, {"THE SMALL DOT", "How it was made"}}},
    {"Clear", SI_AGAIN, SH_B(B_HOME), {{"HOME, once more", "Everything as new"}, {"OR JUST WAIT", "Nothing changes"}, {0, 0}}},
    {"Save song", SI_DISK, SH_E(EN_SELECT) | SH_B(B_SAVE), {{"SELECT", "Turn: pick a slot"}, {"SAVE", "Press: keep the song"}, {"CANCEL", "At the end of the list"}}},
    {"Replace?", SI_DISK, SH_B(B_SAVE), {{"SAVE", "The old song is replaced"}, {"OR JUST WAIT", "Nothing changes"}, {0, 0}}},
    {"Open song", SI_DISK, SH_E(EN_SELECT) | SH_B(B_PLAY), {{"SELECT", "Turn: pick a song"}, {"PLAY", "Press: start it"}, {"CANCEL", "At the end of the list"}}},
    {"Not saved!", SI_DISK, SH_B(B_PLAY) | SH_B(B_SAVE), {{"PLAY", "Open. Your song is lost"}, {"SAVE", "Keep your song first"}, {"OR JUST WAIT", "Nothing changes"}}},
    {"Your beat", SI_KICK, SH_B(B_EDIT) | SH_KEYS, {{"LIT KEY", "A hit"}, {"WHITE KEYS", "Press: change the beat"}, {"EDIT", "Next instrument"}}},
    {"Autoplay", SI_ROBOT, SH_B(B_GLO), {{"GLO", "The band plays by itself"}, {"TOUCH ANYTHING", "Now you play"}, {0, 0}}},
};
static uint32_t su_help_of(void)                         /* the help of the screen he is on */
{
    static const uint8_t OF[SUM_NONE + 1] = {
        [SUM_BEAT] = HP_BEAT, [SUM_BASS] = HP_BASS, [SUM_CHORD] = HP_CHORD, [SUM_LEAD] = HP_LEAD, [SUM_MOOD] = HP_MOOD,
        [SUM_TEMPO] = HP_TEMPO, [SUM_VOL] = HP_VOL, [SUM_ARP] = HP_ARP, [SUM_SOUND] = HP_SOUND, [SUM_ROOM] = HP_ROOM,
        [SUM_CLEAR] = HP_CLEAR, [SUM_SAVE] = HP_SAVE, [SUM_REPLACE] = HP_REPLACE, [SUM_OPEN] = HP_OPEN, [SUM_LOSE] = HP_LOSE,
        [SUM_EDIT] = HP_EDIT, [SUM_AUTO] = HP_AUTO};       /* (the others: the main screen's) */
    return stj_rq.autop ? HP_AUTO : OF[su.open];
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
static void su_help(void)
{
    uint32_t h = su_help_of(), i, k;
    if (h == HP_BAND)
        h = (fm1_ms - su.help_t) / SU_PAGE % SU_PAGES;
    if (!su_new(0, h))
        return;
    {
        const su_help_t *d = &SU_HELP[h];
        uint16_t col = h >= HP_BEAT && h <= HP_LEAD ? SU_COL[h - HP_BEAT] : SC_STAR;
        cv_begin(240, 36, SC_BG);
        su_icon(8, 2, d->icon, col, SC_BG);
        cv_text(48, 4, &AF_B, d->name, col);
        su_icon(202, 2, SI_HELP, SC_SOFT, SC_BG);
        cv_blit(0, 0);
        su_fm1(d->lit);
        cv_begin(240, 124, SC_BG);
        for (i = 0; i < 3u; i++) {
            int32_t y = 5 + (int32_t)i * 39;
            if (d->line[i][0]) {
                cv_text(12, y, &AF_S, d->line[i][0], col);
                cv_text(12, y + 14, &AF_M, d->line[i][1], SC_TEXT);
            } else if (h == HP_BAND)                      /* the four knobs, the four parts */
                for (k = 0; k < 4u; k++) {
                    int32_t x = 2 + (int32_t)k * 59;
                    su_icon(x + 13, -1, SU_ICON[k], SU_COL[k], SC_BG);
                    cv_text_in(x, 28, 59, &AF_S, SU_NAME[k], SU_COL[k], SC_BG);
                }
        }
        for (i = 0; h < SU_PAGES && i < SU_PAGES; i++)   /* which page */
            cv_rrect(226, 48 + 12 * (int32_t)i, 7, 7, 3, i == h ? SC_TEXT : SC_LOW, SC_BG);
        cv_blit(0, 116);
    }
}
