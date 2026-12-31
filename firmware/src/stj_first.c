/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: something was touched that needs music, and the music is stopped. For a moment: "Press PLAY first", PLAY lit
 * on the small FM-1, and what the touched thing does then. Nothing changes. Included after stj_help.c. */
typedef struct { const char *key; uint8_t icon, part; const char *what[2]; } su_first_t;   /* part: its colour, 4 yellow */
#define SU_FIRST_MS 3500u                                /* .. it stays; the list's own controls and PLAY end it at once */
enum { FP_K1, FP_K2, FP_K3, FP_K4, FP_KEYS, FP_EDIT, FP_HOME, FP_SCL, FP_ENV, FP_LFO, FP_GLO, FP_ARP, FP_ALGO, FP_OCTUP, FP_OCTDN, FP_N };
static const su_first_t SU_FIRST[FP_N] = {
    [FP_K1] = {"KNOB 1", SI_BEAT, 0, {"to pick", "another beat"}},
    [FP_K2] = {"KNOB 2", SI_BASS, 1, {"to pick", "another bass"}},
    [FP_K3] = {"KNOB 3", SI_CHORD, 2, {"to pick", "other chords"}},
    [FP_K4] = {"KNOB 4", SI_LEAD, 3, {"to pick", "another lead"}},
    [FP_KEYS] = {"the keys", SI_LEAD, 4, {"to add or", "remove notes"}},
    [FP_EDIT] = {"EDIT", SI_KICK, 4, {"to make", "your own beat"}},
    [FP_HOME] = {"HOME", SI_ROOM, 4, {"to change the sound", "or clear effects"}},
    [FP_SCL] = {"SCL", SI_AGAIN, 4, {"to make the band", "stutter"}},
    [FP_ENV] = {"ENV", SI_TAPE, 4, {"to stop the band", "like an old tape"}},
    [FP_LFO] = {"LFO", SI_HIGHER, 4, {"to make the band", "go higher"}},
    [FP_GLO] = {"GLO", SI_WOBBLE, 4, {"to make the song", "wobble"}},
    [FP_ARP] = {"ARP", SI_UP, 4, {"to change", "the stairs"}},
    [FP_ALGO] = {"ALGORITHM", SI_BASS, 4, {"to make one part", "softer or louder"}},
    [FP_OCTUP] = {"OCT+", SI_LEAD, 4, {"to play only", "notes that fit"}},
    [FP_OCTDN] = {"OCT-", SI_LEAD, 4, {"to play", "all the notes"}},
};
static void su_first(uint32_t f)
{
    const su_first_t *d = &SU_FIRST[f];
    uint16_t col = SU_COL[d->part];
    int32_t i, x;
    if (!su_new(0, f))
        return;
    cv_begin(240, 36, SC_BG);
    for (i = 0; i < 10; i++)                             /* the PLAY triangle, green as its light */
        cv_rect(14 + i * 2, 8 + i, 2, 20 - 2 * i, RGB(74, 224, 130));
    cv_text(48, 4, &AF_B, "Press PLAY first", SC_STAR);
    cv_blit(0, 0);
    su_fm1(0);
    cv_begin(15, 10, SC_CARD);                           /* PLAY on it, green too */
    cv_rrect(0, 0, 15, 10, 3, RGB(74, 224, 130), SC_CARD);
    cv_blit(194, 76);
    cv_begin(240, 124, SC_BG);
    cv_text(12, 12, &AF_B, "Then", SC_TEXT);
    x = 12 + text_w(&AF_B, "Then") + 10;
    cv_rrect(x, 12, text_w(&AF_B, d->key) + 14, 28, 7, col, SC_BG);
    cv_text_on(x + 7, 12, &AF_B, d->key, SC_BG, col);
    su_icon(202, 82, d->icon, col, SC_BG);
    for (i = 0; i < 2; i++)
        cv_text(12, 50 + i * 31, &AF_B, d->what[i], SC_TEXT);
    cv_blit(0, 116);
}
