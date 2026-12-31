/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: the screens of SAVE, the saved songs, EDIT and autoplay (stj_ui.c has the others, and shows them) */

/* a coloured bar on top: a picture, a name and the button or knob it is about */
static void su_bar(uint32_t icon, const char *name, const char *key, uint16_t col)
{
    cv_begin(240, SU_TITLE, col);
    su_icon(8, 6, icon, SC_BG, col);
    cv_text(50, 9, &AF_B, name, SC_BG);
    cv_text_r(230, 14, &AF_M, key, SC_BG, col);
    cv_blit(0, 0);
}
/* s as large as w px allow, in a strip whose middle is y */
static void su_fit(int32_t x, int32_t y, int32_t w, const char *s, uint16_t fg, uint16_t bg)
{
    int big = text_w(&AF_B, s) <= w;
    cv_text_on(x, y - (big ? 14 : 10), big ? &AF_B : &AF_M, s, fg, bg);
}
static void su_fit_mid(int32_t y, const char *s, uint16_t fg, uint16_t bg)
{
    int big = text_w(&AF_B, s) <= 232;
    cv_text_in(0, y - (big ? 14 : 10), 240, big ? &AF_B : &AF_M, s, fg, bg);
}

/* ------------------------------------------------------------- songs --- */
#define SU_SONG 35
static uint32_t su_places(void) { return su.open == SUM_SAVE || su.open == SUM_REPLACE ? SV_N + 1u : sv_used() + 1u; }
static void su_songs(void)
{
    int save = su.open == SUM_SAVE;
    uint32_t n = su_places(), i, top = su.sel < 2u || n <= 5u ? 0u : su.sel + 3u > n ? n - 5u : su.sel - 2u;
    if (su_new(0, su.open)) {
        su_bar(SI_DISK, save ? "Save song" : "Open song", save ? "SAVE" : "PLAY", SC_STAR);
        cv_begin(240, 20, SC_BG);
        cv_text_in(0, 0, 240, &AF_M, save ? "SELECT save slot - press SAVE" : "SELECT a song - press PLAY", SC_TEXT, SC_BG);
        cv_blit(0, SU_TITLE);
    }
    for (i = 0; i < 5u; i++) {
        uint32_t it = top + i, sel = it == su.sel, last = it + 1u == n, at = last ? SV_N : save ? it : sv_nth(it);
        uint16_t bg = sel ? SC_STAR : SC_BG;
        int full = at < SV_N && sv_bank.s[at].used;
        if (!su_new(1u + i, it >= n ? 0xFFFFu : it | sel << 8 | n << 12 | top << 20))
            continue;
        cv_begin(240, SU_SONG, SC_BG);
        if (it < n) {
            char b[8];
            if (sel)
                cv_rrect(4, 1, 226, SU_SONG - 2, 8, bg, SC_BG);
            if (last) {                                  /* the last one: no, nothing */
                cv_line_t(14, 12, 24, 22, sel ? SC_BG : SC_SOFT, 3);
                cv_line_t(24, 12, 14, 22, sel ? SC_BG : SC_SOFT, 3);
                su_fit(36, 17, 188, "Cancel", sel ? SC_BG : SC_SOFT, bg);
            } else {
                su_num(b, at + 1u);
                cv_text_r(30, 8, &AF_M, at < 9u ? b + 1 : b, sel ? SC_BG : SC_SOFT, bg);
                su_fit(36, 17, 188, full ? sv_bank.s[at].name : "Empty", sel ? SC_BG : full ? SC_TEXT : SC_LOW, bg);
            }
        }
        if (n > 5u) {
            int32_t h = 5 * SU_SONG - 8, a = 4 + (int32_t)top * h / (int32_t)n, z = 4 + (int32_t)(top + 5u) * h / (int32_t)n;
            cv_rect(234, 0, 3, SU_SONG, SC_CARD);
            cv_rect(234, a - (int32_t)i * SU_SONG, 3, z - a, SC_STAR);
        }
        cv_blit(0, SU_TITLE + 20u + i * SU_SONG);
    }
}
/* a bar that runs down: when it is empty nothing has happened */
static void su_time(uint32_t place, uint32_t gone, uint32_t all, int up)
{
    int32_t w = gone >= all ? 0 : (int32_t)(200u - gone * 200u / all);
    w = up ? 200 - w : w;
    if (!su_new(place, (uint32_t)w / 2u))
        return;
    cv_begin(200, 14, SC_BG);
    cv_rrect(0, 0, 200, 14, 7, SC_CARD, SC_BG);
    if (w > 13)
        cv_rrect(0, 0, w, 14, 7, SC_STAR, SC_BG);
    cv_blit(20, 204);
}
static void su_ask(void)                                 /* a place that is full; a song that would be lost */
{
    int save = su.open == SUM_REPLACE;
    if (su_new(0, su.open)) {
        lcd_fill(0, 0, 240, 240, SC_BG);
        cv_begin(240, 112, SC_BG);
        su_icon(104, 0, SI_DISK, SC_STAR, SC_BG);
        cv_text_in(0, 38, 240, &AF_B, save ? "Replace" : "Your song", SC_STAR, SC_BG);
        if (save) {
            char b[32];
            su_join(b, sv_bank.s[su.sel].name, "?");
            su_fit_mid(82, b, SC_TEXT, SC_BG);
        } else
            cv_text_in(0, 66, 240, &AF_B, "is not saved!", SC_STAR, SC_BG);
        cv_blit(0, 12);
        cv_begin(240, 70, SC_BG);
        cv_text_in(0, 0, 240, &AF_B, save ? "Press SAVE" : "Press PLAY", SC_TEXT, SC_BG);
        cv_text_in(0, 26, 240, &AF_B, save ? "again: yes" : "again to open", SC_TEXT, SC_BG);
        cv_blit(0, 130);
    }
    su_time(1, fm1_ms - su.t, SU_ASK, 0);
}
static void su_saved(void)
{
    if (!su_new(0, 1u + song.playing))
        return;
    lcd_fill(0, 0, 240, 240, SC_BG);
    cv_begin(240, 116, SC_BG);
    su_icon(104, 0, SI_DISK, SC_STAR, SC_BG);
    cv_text_in(0, 42, 240, &AF_B, "Saved!", SC_STAR, SC_BG);
    su_fit_mid(94, sv_bank.s[su.slot].name, SC_TEXT, SC_BG);
    cv_blit(0, 24);
    cv_begin(240, 48, SC_BG);                            /* (it is written when the music stops: stj_save.c) */
    cv_text_in(0, 0, 240, &AF_M, song.playing ? "Stop the music with PLAY" : "To open it again:", SC_SOFT, SC_BG);
    cv_text_in(0, 22, 240, &AF_M, song.playing ? "before you switch off" : "hold PLAY for 2 seconds", SC_SOFT, SC_BG);
    cv_blit(0, 164);
}
static void su_holding(void)                             /* PLAY held while the music is stopped */
{
    if (su_new(0, SUM_HOLD)) {
        lcd_fill(0, 0, 240, 240, SC_BG);
        cv_begin(240, 120, SC_BG);
        su_icon(104, 0, SI_DISK, SC_STAR, SC_BG);
        cv_text_in(0, 48, 240, &AF_B, "Keep holding", SC_TEXT, SC_BG);
        cv_text_in(0, 76, 240, &AF_B, "to open a song", SC_TEXT, SC_BG);
        cv_blit(0, 50);
    }
    su_time(1, fm1_ms - su.play_t, SU_SONGS, 1);
}

/* -------------------------------------------------------------- EDIT --- */
static const char *const SU_DRUM[3] = {"Kick", "Snare", "Hi-hat"};
#define SU_CELL(i) (42 + (int32_t)(i) * 12 + (int32_t)((i) >> 2) * 2)
static void su_edit(void)                                /* the whole beat, the instrument he changes bright */
{
    uint32_t l, i, e = (su.edit ? su.edit : 1u) - 1u;
    if (su_new(0, e)) {
        lcd_fill(0, SU_TITLE, 240, 48 - SU_TITLE, SC_BG);
        su_bar(SI_KICK + e, SU_DRUM[e], "EDIT", SU_COL[0]);
    }
    for (l = 0; l < 3u; l++) {
        uint32_t m = stj_beat_lit(l);
        uint16_t bg = l == e ? SC_CARD : SC_BG;
        if (!su_new(1u + l, m | (uint32_t)(l == e) << 16))
            continue;
        cv_begin(240, 44, SC_BG);
        if (l == e)
            cv_rrect(2, 1, 238, 42, 7, bg, SC_BG);
        su_icon(5, 6, SI_KICK + l, l == e ? SU_COL[0] : SC_LOW, bg);
        for (i = 0; i < 16u; i++) {
            int hit = (int)(m >> i & 1u);
            if (hit)
                cv_rrect(SU_CELL(i), 8, 10, 28, 3, l == e ? SU_COL[0] : SC_LOW, bg);
            else
                cv_rrect(SU_CELL(i), l == e ? 8 : 18, 10, l == e ? 28 : 8, 3, l == e ? SC_BG : SC_CARD, bg);
        }
        cv_blit(0, 48 + l * 44u);
    }
    i = song.playing && !stj.wind ? stj.step : 16u;
    if (su_new(4, i)) {                                  /* where the band is */
        cv_begin(240, 12, SC_BG);
        if (i < 16u)
            cv_rrect(SU_CELL(i), 2, 10, 7, 3, SC_TEXT, SC_BG);
        cv_blit(0, 180);
    }
    if (su.msg && fm1_ms - su.msg_t > SU_MSG)
        su.msg = 0;
    if (su_new(5, su.msg ? (uint32_t)(uintptr_t)su.msg : 0u)) {
        cv_begin(240, 46, SC_BG);
        if (su.msg)
            cv_text_in(0, 12, 240, &AF_M, su.msg, SC_STAR, SC_BG);
        else {
            cv_text_in(0, 0, 240, &AF_M, "White keys: change the beat", SC_TEXT, SC_BG);
            cv_text_in(0, 22, 240, &AF_M, "EDIT: next instrument", SC_SOFT, SC_BG);
        }
        cv_blit(0, 192);
    }
}

/* ---------------------------------------------------------- autoplay --- */
static void su_auto(void)
{
    static const char *const NEW[4] = {"New beat", "New bass", "New chords", "New lead"};
    uint32_t k = stj.autok & 3u, news = su.moved;
    uint16_t col = news ? SU_COL[k] : SC_STAR;
    if (!su_new(0, news ? 1u + k + (uint32_t)su_cur(k) * 8u : 0u))
        return;
    lcd_fill(0, SU_TITLE, 240, 240 - SU_TITLE, SC_BG);
    su_bar(SI_ROBOT, "Autoplay", "GLO", SC_STAR);
    cv_begin(240, 100, SC_BG);
    su_icon(104, 0, news ? SU_ICON[k] : SI_ROBOT, col, SC_BG);
    cv_text_in(0, 40, 240, &AF_B, news ? NEW[k] : "The band plays", col, SC_BG);
    su_fit_mid(84, news ? stj_name(k, su_cur(k)) : "by itself", SC_TEXT, SC_BG);
    cv_blit(0, 70);
    cv_begin(240, 24, SC_BG);
    cv_text_in(0, 2, 240, &AF_M, "Touch anything: you play", SC_SOFT, SC_BG);
    cv_blit(0, 204);
}

/* ---------------------------------------------------------- the desk --- */
static void su_desk(void)
{
    static const char *const T[5][4] = {{"", "Q1", "Q2", "Total"}, {"Samoht", "3.14", "42", "45.14"}, {"Gits", "69", "420", "489"},
                                        {"2026", "666", "1337", "2003"}, {"", "", "", ""}};
    static const uint8_t X[6] = {0, 22, 88, 134, 180, 240};
    uint32_t r, c;
    char b[2] = {0, 0};
    const uint16_t W = RGB(255, 255, 255), G = RGB(232, 234, 237), L = RGB(196, 200, 205), I = RGB(48, 52, 58), H = RGB(30, 104, 66);
    if (!su_new(0, SUM_DESK))
        return;
    cv_begin(240, 28, H);
    cv_text(8, 4, &AF_M, "Quarterly report", W);
    cv_blit(0, 0);
    cv_begin(240, 22, W);
    cv_text(8, 3, &AF_S, "fx", RGB(120, 124, 130));
    cv_text(30, 3, &AF_S, "=SUM(B2:C2)", I);
    cv_rect(0, 21, 240, 1, L);
    cv_blit(0, 28);
    for (r = 0; r < 7u; r++) {
        uint32_t y = r ? 18u + (r - 1u) * 26u : 0u, h = r ? 26u : 18u;
        cv_begin(240, h, W);
        for (c = 0; c < 5u; c++) {
            int head = !r || !c;
            uint16_t bg = head ? G : W;
            cv_rect(X[c], 0, X[c + 1u] - X[c], (int32_t)h, bg);
            if (!r && c) {                               /* A B C D, 1 2 3 .. */
                b[0] = (char)('A' + c - 1u);
                cv_text_in(X[c], 2, X[c + 1u] - X[c], &AF_S, b, I, bg);
            } else if (r && !c) {
                b[0] = (char)('0' + r);
                cv_text_in(0, 6, 22, &AF_S, b, I, bg);
            } else if (r && r < 5u) {
                if (c == 1u)
                    cv_text_on(X[c] + 5, 4, &AF_M, T[r - 1u][0], I, bg);
                else
                    cv_text_r(X[c + 1u] - 5, 4, &AF_M, T[r - 1u][c - 1u], I, bg);
            }
            cv_rect(X[c + 1u] - 1, 0, 1, (int32_t)h, L);
        }
        cv_rect(0, (int32_t)h - 1, 240, 1, L);
        if (r == 2u) {                                   /* the cell he is so busy with */
            cv_rect(X[4], 0, 60, 2, H);
            cv_rect(X[4], 24, 60, 2, H);
            cv_rect(X[4], 0, 2, 26, H);
            cv_rect(238, 0, 2, 26, H);
        }
        cv_blit(0, 50u + y);
    }
    cv_begin(240, 16, G);
    cv_rect(8, 0, 58, 14, W);
    cv_text_in(8, 0, 58, &AF_S, "Sheet1", H, W);
    cv_blit(0, 224);
}
