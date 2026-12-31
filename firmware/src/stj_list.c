/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: the list of songs: the moods in groups, then his own. It is the whole screen while the music is stopped, and
 * the PRESETS menu while it plays. A song is one number: a mood (stj_data.c), or STJ_SAVED + the place of a saved one.
 * FX marks one while the music is stopped (stj_save.c keeps the marks): a favourite, or one that never starts by itself. */
#define SL_HEAD 128u                                     /* a group's name: not a song */
#define SL_EMPTY 250u                                    /* no saved songs yet: the hint */
#define SL_ALL (sizeof SL_ORDER + SV_N)
#define SL_TOP 34
#define SL_ROW 34
#define SL_NO_RED RGB(240, 52, 60)
static const char *const SL_GROUP[6] = {"Hard hitting", "Moody / Dreamy", "Up-tempo", "Classics", "Weird... just weird", "Saved Songs Say So Much"};
static const uint8_t SL_ORDER[] = {SL_HEAD, 0, 4, 8, 20, 24, 25, SL_HEAD + 1u, 1, 6, 18, 22, 23, 26, SL_HEAD + 2u, 2, 7, 9, 13,
                                   SL_HEAD + 3u, 5, 10, 12, 14, 15, 16, 17, 19, SL_HEAD + 4u, 3, 11, 21, SL_HEAD + 5u};
_Static_assert(sizeof SL_ORDER == STJ_NMOOD + 6u, "every mood is in the list");
static const char *const SL_MARK[3] = {"No mark", "Favourite", "Never starts by itself"};

static uint32_t sl_rows(void) { uint32_t n = sv_used(); return sizeof SL_ORDER + (n ? n : 1u); }
static uint32_t sl_at(uint32_t i)                        /* what row i is */
{
    if (i < sizeof SL_ORDER)
        return SL_ORDER[i];
    i = sv_nth(i - (uint32_t)sizeof SL_ORDER);
    return i < SV_N ? STJ_SAVED + i : SL_EMPTY;
}
static uint32_t sl_find(uint32_t v)                      /* the row of song v */
{
    uint32_t i, n = sl_rows();
    for (i = 0; i < n; i++)
        if (sl_at(i) == v)
            return i;
    return 1;
}
static uint32_t sl_move(uint32_t i, int32_t s)           /* s songs on from row i; it stops at both ends */
{
    int32_t n = (int32_t)sl_rows(), at = (int32_t)i, d = s < 0 ? -1 : 1;
    for (; s; s -= d) {
        int32_t to = at + d;
        while (to >= 0 && to < n && sl_at((uint32_t)to) >= SL_HEAD)
            to += d;
        if (to < 0 || to >= n)
            break;
        at = to;
    }
    return (uint32_t)at;
}
static const char *sl_name(uint32_t v) { return v < STJ_SAVED ? stj_name(4, v) : sv_bank.s[(v - STJ_SAVED) % SV_N].name; }
static uint32_t sl_mood(uint32_t v) { return v < STJ_SAVED ? v : sv_bank.s[(v - STJ_SAVED) % SV_N].mood; }
static int sl_free(uint32_t v, int all)                  /* may it start by itself? all: every song is marked, so none counts */
{
    return (v < STJ_NMOOD || (v >= STJ_SAVED && v < STJ_SAVED + SV_N && sv_bank.s[v - STJ_SAVED].used)) && (all || sv_bank.mark[v] != SV_NEVER);
}
static int sl_none(void)                                 /* every song marked "never" */
{
    uint32_t v;
    for (v = 0; v < STJ_SAVED + SV_N; v++)
        if (sl_free(v, 0))
            return 0;
    return 1;
}
/* a song by chance: for the start (bpm 0: any), or for autoplay to slip into: another one, near this tempo, which the band
 * can play in the key it is in (his own notes stay on their keys: such a song only in its own key). 255: none */
static uint32_t sl_any(uint32_t r, uint32_t bpm, uint32_t now)
{
    uint32_t v, k, n = 0, pass, all = (uint32_t)sl_none();
    for (pass = 0; pass < 2u; pass++) {
        uint32_t at = pass && n ? r % n : 0u, i = 0;
        for (v = 0; v < STJ_SAVED + SV_N; v++) {
            if (!sl_free(v, (int)all) || v == now)
                continue;
            if (bpm) {
                const stj_song_t *s = v < STJ_SAVED ? 0 : &sv_bank.s[v - STJ_SAVED];
                int32_t b = s ? s->bpm : STJ_MOOD[v].bpm, d = b - (int32_t)bpm, ok = (d < 0 ? -d : d) * 100 <= (int32_t)bpm * 17;
                if (s && (s->free >> 1 ? (s->free >> 1) - 1u : STJ_MOOD[s->mood].home) != stj.home)
                    for (k = 1; k < 4u; k++)
                        ok &= s->lit[k] == STJ_AS_MADE;
                if (!ok)
                    continue;
            }
            if (pass && i++ == at)
                return v;
            n += !pass;
        }
    }
    return 255;
}

static void sl_sign(int32_t x, int32_t y, uint32_t m, uint16_t fg, uint16_t bg)   /* a mark: a star, a no-entrance sign */
{
    if (m == SV_STAR)
        su_icon(x, y, SI_STAR, fg, bg);
    if (m == SV_NEVER) {
        cv_rrect(x + 4, y + 4, 24, 24, 12, SL_NO_RED, bg);
        cv_rect(x + 9, y + 14, 14, 5, SC_TEXT);
    }
}
static void sl_foot(uint32_t m)                          /* stopped: what PLAY and FX do, and the mark now */
{
    int32_t y = SL_TOP + 5 * SL_ROW, i, x;
    if (su.msg && fm1_ms - su.msg_t > SU_MSG)
        su.msg = 0;
    if (!su_new(7, su.msg ? (uint32_t)(uintptr_t)su.msg : m))
        return;
    cv_begin(240, 240 - y, SC_BG);
    cv_rect(0, 0, 240, 1, SC_LOW);
    if (su.msg) {
        uint32_t s = su.msg == SL_MARK[SV_STAR] ? SV_STAR : su.msg == SL_MARK[SV_NEVER] ? SV_NEVER : 0u;
        x = 120 - (text_w(&AF_M, su.msg) + (s ? 36 : 0)) / 2;
        sl_sign(x, 2, s, SC_STAR, SC_BG);
        cv_text(x + (s ? 36 : 0), 9, &AF_M, su.msg, SC_TEXT);
    } else {
        for (i = 0; i < 9; i++)
            cv_rect(10 + i * 2, 10 + i, 2, 18 - 2 * i, SC_GO);
        cv_text(34, 5, &AF_B, "PLAY", SC_TEXT);
        cv_text(118, 5, &AF_B, "FX", SC_TEXT);
        for (i = 0; i < 3; i++) {
            int on = (uint32_t)i == (m + 2u) % 3u;       /* star, never, none */
            uint16_t bg = on ? SC_LOW : SC_BG;
            x = 150 + i * 29;
            if (on)
                cv_rrect(x, 3, 28, 30, 6, bg, SC_BG);
            if (i < 2)
                sl_sign(x - 2, 2, (uint32_t)i + 1u, SC_STAR, bg);
            else
                cv_rrect(x + 9, 16, 10, 3, 1, SC_SOFT, bg);
        }
    }
    cv_blit(0, (uint32_t)y);
}
/* row sel marked. Stopped: five rows and the foot; while the band plays (the menu): six, and the ring that runs down */
static void sl_draw(uint32_t sel, int menu)
{
    uint32_t n = sl_rows(), vis = menu ? 6u : 5u, i, top = sel < 2u ? 0u : sel - 2u;
    int32_t left = menu ? su_left() : -1;
    top = top + vis > n ? n - vis : top;
    if (su_new(0, 1)) {
        cv_begin(240, SL_TOP, SC_STAR);
        cv_text(12, 3, &AF_B, "Songs", SC_BG);
        cv_text_r(230, 8, &AF_M, "PRESETS", SC_BG, SC_STAR);
        cv_blit(0, 0);
    }
    for (i = 0; i < vis; i++) {
        uint32_t r = top + i, v = sl_at(r), on = r == sel, m = v < SL_HEAD ? sv_bank.mark[v] : 0u, y = SL_TOP + i * SL_ROW;
        uint16_t bg = on ? SC_STAR : SC_BG, dim = ux_mix(SC_BG, SC_SOFT, 62);
        int32_t h = (int32_t)vis * SL_ROW - 8, a = 4 + (int32_t)top * h / (int32_t)n, z = 4 + (int32_t)(top + vis) * h / (int32_t)n;
        if (!su_new(1u + i, v | on << 8 | m << 9 | top << 12 | (on && left >= 0 ? (uint32_t)(left + 8) / 8u + 1u : 0u) << 20))
            continue;
        if (on && left >= 0 && su.sig[7] == (y | v << 8 | top << 16 | 1u << 24)) {   /* only the ring moved */
            cv_begin(20, 20, bg);
            su_ring(0, 0, left, SC_BG, bg);
            cv_blit(200, y + 7u);
            continue;
        }
        cv_begin(240, SL_ROW, SC_BG);
        if (v == SL_EMPTY)
            cv_text(12, 8, &AF_M, "None yet. Press SAVE", SC_SOFT);
        else if (v >= SL_HEAD) {
            cv_rect(0, 3, 230, SL_ROW - 6, SC_LOW);
            cv_text_on(12, 7, &AF_M, SL_GROUP[v - SL_HEAD], SC_TEXT, SC_LOW);
        } else {
            const char *s = sl_name(v);
            uint16_t fg = on ? SC_BG : m == SV_NEVER ? dim : m == SV_STAR ? SC_STAR : SC_TEXT;
            int32_t w = m || (on && left >= 0) ? 146 : 174;
            int big = text_w(&AF_B, s) <= w, mid = big || text_w(&AF_M, s) <= w;
            if (on)
                cv_rrect(4, 0, 224, SL_ROW, 8, bg, SC_BG);
            su_icon(12, 1, SI_MOOD + sl_mood(v), on ? SC_BG : m == SV_NEVER ? dim : SC_STAR, bg);
            cv_text_on(52, big ? 3 : mid ? 7 : 10, big ? &AF_B : mid ? &AF_M : &AF_S, s, fg, bg);
            if (on && left >= 0)
                su_ring(200, 7, left, SC_BG, bg);
            else
                sl_sign(194, 1, m, on ? SC_BG : SC_STAR, bg);
        }
        if (on && menu)
            su.sig[7] = left >= 0 ? (y | v << 8 | top << 16 | 1u << 24) : 0u;
        cv_rect(234, 0, 3, SL_ROW, SC_CARD);             /* where in the list */
        cv_rect(234, a - (int32_t)i * SL_ROW, 3, z - a, SC_STAR);
        cv_blit(0, y);
    }
    if (!menu)
        sl_foot(sv_bank.mark[sl_at(sel) % SL_HEAD]);
}

/* ---------------------------------------------------- choosing a song --- */
static void sl_play(uint32_t v)                          /* stopped: song v starts; the one that was playing goes on as it was */
{
    if (v != su.now) {
        if (v < STJ_SAVED) {
            uint32_t k;
            for (k = 0; k < 4u; k++)
                stj_rq.pick[k] = STJ_NONE;
            stj_rq.mood = (uint8_t)v;
            stj_rq.play = 1;
        } else {
            sv_open(v - STJ_SAVED);
            su_say(sl_name(v));
        }
        stj_rq.part = su.part = SUM_LEAD;
        su.now = (uint8_t)v;
    } else
        stj_rq.play = 1;
    su.song = su.now;
    su.edit = stj_rq.edit = 0;
    su.open = SUM_NONE;
    su.start_t = fm1_ms;
}
static void sl_swap(uint32_t v)                          /* while the band plays: song v from the next bar */
{
    uint32_t k;
    if (v == su.now)
        return;
    for (k = 0; k < 4u; k++)                             /* (a song brings its own four) */
        stj_rq.pick[k] = STJ_NONE;
    stj_rq.swap = 0;
    stj_rq.mood = STJ_NONE;
    if (v < STJ_SAVED)
        stj_rq.mood = (uint8_t)v;
    else {
        sv_load(v - STJ_SAVED);
        stj_rq.swap = 1;
        su_say(sl_name(v));
    }
    su.now = su.song = (uint8_t)v;
}
/* power on: a song by chance, but never one that is marked so; r: the dice. Before the audio starts */
static void stj_begin(uint32_t r)
{
    uint32_t v;
    sv_boot();
    v = sl_any(r >> 4, 0, 255);
    if (v < STJ_SAVED)
        stj_surprise(v, (r >> 16 ^ r * 7u) >> 1);
    else {
        sv_load(v - STJ_SAVED);
        stj_give();
    }
    su.now = su.song = (uint8_t)v;
    if (v < STJ_SAVED)
        sv_mark();
}
