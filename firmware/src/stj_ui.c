/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: the screens, the knobs, the buttons and their LEDs. Main loop only; it talks to the player (stj_song.c)
 * through stj_rq and reads stj. One picture per place, drawn again only when what it shows changes.
 *
 * KNOB 1..4 (Beat, Bass, Chords, Lead), PRESETS (Mood): the first click opens the menu and changes nothing; the next
 * ones move through it, stopping at both ends; 1.5 s without a turn chooses what is marked (a small ring runs down) and
 * closes it. SELECT: the tempo. ALGORITHM: the volume of the part touched last (its knob, or the keys: Lead).
 * FX Fill, SCL Break, ENV Tape stop, LFO Lift, ARP Stutter. PLAY: start, stop; held: the big finish.
 * HOME: "Clear effects?", HOME again clears; held, KNOB 1..4 set the sound of each part, dark to bright.
 * OCT- OCT+: the keys lower, higher. A minute without a touch: the star, and the version and credits by turns. */
#include "stj_fonts.h"
#include "stj_art.h"

#define SU_OPEN 200u                    /* ms after a menu opens in which turns do nothing yet */
#define SU_CHOOSE 1500u                 /* ms without a turn: chosen */
#define SU_LOOK 4000u                   /* ms an untouched menu stays */
#define SU_MSG 1600u
#define SU_HOLD 500u                    /* PLAY, HOME held */
#define SU_IDLE 60000u                  /* nothing touched: the star */
#define SU_IDLE_TURN 10000u             /* .. and the credits, by turns */
enum { SUM_BEAT, SUM_BASS, SUM_CHORD, SUM_LEAD, SUM_MOOD, SUM_TEMPO, SUM_VOL, SUM_SOUND, SUM_CLEAR, SUM_STAR, SUM_ABOUT, SUM_NONE };

#define SC_BG RGB(8, 16, 44)            /* night blue */
#define SC_CARD RGB(20, 36, 82)
#define SC_TEXT RGB(255, 255, 255)
#define SC_SOFT RGB(172, 192, 236)
#define SC_LOW RGB(66, 88, 146)
#define SC_STAR RGB(255, 226, 56)
static const uint16_t SU_COL[6] = {RGB(255, 146, 40), RGB(74, 224, 130), RGB(84, 200, 255), RGB(255, 128, 188),
                                   SC_STAR, RGB(255, 255, 255)};
static const uint8_t SU_ICON[6] = {SI_BEAT, SI_BASS, SI_CHORD, SI_LEAD, SI_STAR, SI_TEMPO};
static const char *const SU_NAME[6] = {"Beat", "Bass", "Chords", "Lead", "Mood", "Tempo"};

static struct {
    uint8_t open, sel, moved;           /* the menu open (SUM_*), what is marked, turned since it opened */
    uint8_t force, shown;               /* draw all again; the screen drawn (SUM_*) */
    uint8_t oct_used;                   /* OCT- and OCT+ down together: no octave */
    uint8_t part;                       /* the part touched last: ALGORITHM is its volume */
    uint8_t play_dn, home_dn;           /* PLAY, HOME: 1 down, 2 down and done with (letting go does nothing) */
    uint32_t play_t, home_t;            /* .. since */
    uint32_t touch;                     /* the last touch of anything */
    uint32_t t0, t;                     /* opened; the last turn */
    const char *msg;
    uint32_t msg_t;
    uint32_t sig[8];                    /* what each place shows */
} su = {.open = SUM_NONE, .part = SUM_LEAD, .force = 1, .shown = 255};

/* the look: Felucca's own screens (UPDATE, the panel set-up) in Stjerna's colours too */
static void stj_look(void)
{
    ux.mono = ux.light = 0;
    ux.style = ST_FLAT;
    ux.bg = ux.ink = SC_BG;
    ux.surf = ux.raise = ux.sel = SC_CARD;
    ux.text = SC_TEXT;
    ux.theme = ux.accent = SC_STAR;
    ux.mid = ux.key = SC_SOFT;
    ux.dim = ux.line = SC_LOW;
    ux.gen++;
}

/* ---------------------------------------------------- the start screen --- */
/* The star of S S P on blue (tools/gen_stj_art.py): the blue is worked out here, a round light behind the star, its
 * steps broken up by a fixed 4 x 4 pattern so no rings show. ~0.1 s */
static void stj_splash(void)
{
    static const uint8_t INK[4][3] = {{255, 232, 56}, {255, 190, 32}, {255, 140, 18}, {185, 210, 255}};
    static const uint8_t IN[3] = {31, 98, 216}, OUT[3] = {10, 36, 102}, BAY[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const uint8_t *d = STJ_STAR;
    uint32_t y, x, run = 0, a = 0, ink = 0, k;
    int32_t r = 0;                                       /* the distance from (120, 108), 1/8 px */
    for (y = 0; y < 240u; y++) {
        uint16_t *row;
        if (!(y % 40u))
            cv_begin(240, 40, 0);
        row = cv_px + (y % 40u) * 240u;
        for (x = 0; x < 240u; x++) {
            int32_t dx = (int32_t)x - 120, dy = (int32_t)y - 108, v = (dx * dx + dy * dy) * 64, t, c[3], b;
            while (r * r > v)
                r--;
            while ((r + 1) * (r + 1) <= v)
                r++;
            while (!run) {
                uint32_t s = *d++;
                if (s >= 0xC0u)
                    ink = s & 3u;
                else {
                    run = (s < 0x80u ? s & 63u : (s >> 4) & 3u) + 1u;
                    a = s < 0x40u ? 0u : s < 0x80u ? 15u : s & 15u;
                }
            }
            run--;
            t = r * 256 / (165 * 8);
            t = t > 256 ? 256 : t;
            b = a == 15u ? 0 : BAY[(y & 3u) * 4u + (x & 3u)];
            for (k = 0; k < 3u; k++) {
                c[k] = IN[k] * 16 + (OUT[k] - IN[k]) * t / 16;
                c[k] += (INK[ink][k] * 16 - c[k]) * (int32_t)a / 15;
            }
            c[0] = (c[0] + b * 8) >> 7;
            c[1] = (c[1] + b * 4) >> 6;
            c[2] = (c[2] + b * 8) >> 7;
            row[x] = swap16((uint32_t)((c[0] > 31 ? 31 : c[0]) << 11 | (c[1] > 63 ? 63 : c[1]) << 5 | (c[2] > 31 ? 31 : c[2])));
        }
        if (y % 40u == 39u)
            cv_blit(0, y - 39u);
    }
    lcd_sync();
}

/* --------------------------------------------------------------- pieces --- */
static void su_icon(int32_t x, int32_t y, uint32_t i, uint16_t fg, uint16_t bg)
{
    cv_alpha(x, y, 32, 32, STJ_ICON + i * 512u, ramp(fg, bg));
}
/* the four knobs in a row, number k filled: which one to turn. k > 3: none */
static void su_knobs(int32_t x, int32_t y, uint32_t k, uint16_t on, uint16_t off, uint16_t bg)
{
    uint32_t i;
    for (i = 0; i < 4u; i++, x += 13) {
        if (i == k) {
            cv_rrect(x - 1, y - 1, 12, 12, 6, on, bg);
            cv_rect(x + 4, y, 2, 5, bg);
        } else
            cv_rrect(x + 1, y + 1, 8, 8, 4, off, bg);
    }
}
/* a ring of radius 9 around (x + 10, y + 10), left / 256 of it still full */
static void su_ring(int32_t x, int32_t y, int32_t left, uint16_t on, uint16_t bg)
{
    int32_t i, j;
    uint16_t off = ux_mix(bg, on, 25);
    for (j = 0; j < 20; j++)
        for (i = 0; i < 20; i++) {
            int32_t dx = i * 2 - 19, dy = j * 2 - 19, q = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy), n = 0, a, u, v;
            for (v = -1; v <= 1; v++)                    /* nine samples a pixel, 1/6 px units */
                for (u = -1; u <= 1; u++) {
                    int32_t ex = dx * 3 + u * 2, ey = dy * 3 + v * 2, e = ex * ex + ey * ey;
                    n += e <= 56 * 56 && e >= 33 * 33;
                }
            if (!n)
                continue;
            a = dx >= 0 ? (dy < 0 ? 64 * dx / q : 64 + 64 * dy / q) : dy >= 0 ? 128 - 64 * dx / q : 192 - 64 * dy / q;
            cv_pset(x + i, y + j, ux_mix(bg, a >= 256 - left ? on : off, n * 100 / 9));   /* it empties clockwise */
        }
}
static void su_num(char *b, uint32_t v)
{
    uint32_t n = 0;
    if (v >= 100u)
        b[n++] = (char)('0' + v / 100u);
    b[n++] = (char)('0' + v / 10u % 10u);
    b[n++] = (char)('0' + v % 10u);
    b[n] = 0;
}
static void su_say(const char *m)
{
    su.msg = m;
    su.msg_t = fm1_ms;
}
static int su_new(uint32_t place, uint32_t sig)          /* 1: the place must be drawn */
{
    if (su.sig[place] == sig + 1u)
        return 0;
    su.sig[place] = sig + 1u;
    return 1;
}
static uint32_t su_mood(void) { return stj_rq.mood < STJ_NMOOD ? stj_rq.mood : stj.mood; }
static uint32_t su_cur(uint32_t k)                       /* knob k's choice: the waiting one counts */
{
    uint32_t v = stj_rq.pick[k];
    return v < STJ_COUNT[k] ? v : stj.cur[k];
}

/* ------------------------------------------------------ the main screen --- */
#define SU_HEAD 46
#define SU_ROW 41
static void su_home(void)
{
    uint32_t k, on, m = su_mood(), wait = stj_rq.mood < STJ_NMOOD, beat = song.playing ? stj.step / 4u + 1u : 0u;
    char b[8];
    if (su_new(0, m | wait << 4 | (uint32_t)song.g[G_BPM] << 8)) {
        cv_begin(240, SU_HEAD, SC_BG);
        su_icon(8, 5, SI_MOOD + m, SC_STAR, SC_BG);
        cv_text(48, 3, &AF_B, stj_name(4, m), wait ? SC_SOFT : SC_STAR);
        su_num(b, (uint32_t)song.g[G_BPM]);
        cv_text_r(200, 8, &AF_B, b, SC_TEXT, SC_BG);
        su_icon(204, 5, SI_TEMPO, SC_SOFT, SC_BG);
        cv_blit(0, 0);
        su.sig[1] = 0;
    }
    if (su_new(1, beat)) {                               /* the four beats of a bar */
        cv_begin(72, 8, SC_BG);
        for (k = 0; k < 4u; k++)
            cv_rrect((int32_t)k * 17, 0, 12, 7, 3, beat == k + 1u ? SC_STAR : SC_CARD, SC_BG);
        cv_blit(50, 33);
    }
    for (k = 0; k < 4u; k++) {
        uint32_t c = su_cur(k), guest = k == 3u && stj.guest;
        uint16_t col = SU_COL[k];
        on = c != 0u || guest;
        if (!su_new(2u + k, c | guest << 8))
            continue;
        cv_begin(240, SU_ROW, SC_BG);
        cv_rrect(4, 1, 232, SU_ROW - 3, 8, SC_CARD, SC_BG);
        su_icon(10, 4, SU_ICON[k], on ? col : SC_LOW, SC_CARD);
        cv_text_on(52, 3, &AF_S, SU_NAME[k], on ? col : SC_SOFT, SC_CARD);
        cv_text_on(52, 13, &AF_B, guest ? "You!" : stj_name(k, c), on ? SC_TEXT : SC_SOFT, SC_CARD);
        su_knobs(180, 15, k, col, SC_LOW, SC_CARD);
        cv_blit(0, SU_HEAD + k * SU_ROW);
    }
    if (su.msg && fm1_ms - su.msg_t > SU_MSG)
        su.msg = 0;
    on = stj_rq.act;
    on = ((on & STJ_FILL_B) || (stj.fill && !stj.end) ? 1u : 0u) | ((on & STJ_BREAK_B) || stj.brk ? 2u : 0u) |
         ((on & STJ_TAPE_B) || stj.tape ? 4u : 0u) | (stj_rq.lift || stj.up ? 8u : 0u) |
         ((on & STJ_STUT_B) || stj.stut ? 16u : 0u);
    if (su_new(6, su.msg ? 0x80000000u | ((uint32_t)(uintptr_t)su.msg & 0xFFFFFFFu) : (uint32_t)song.playing << 8 | on)) {
        static const char *const ACT[5][2] = {{"FX", "Fill"}, {"SCL", "Break"}, {"ENV", "Tape"}, {"LFO", "Lift"}, {"ARP", "Stutter"}};
        cv_begin(240, 240 - SU_HEAD - 4 * SU_ROW, SC_BG);
        if (su.msg)
            cv_text_in(0, 5, 240, &AF_M, su.msg, SC_STAR, SC_BG);
        else if (!song.playing) {
            int32_t x = 120 - (text_w(&AF_B, "Press PLAY") + 22) / 2, i;
            for (i = 0; i < 8; i++)                      /* the PLAY triangle */
                cv_rect(x + i * 2, 7 + i, 2, 17 - 2 * i, SC_STAR);
            cv_text(x + 24, 1, &AF_B, "Press PLAY", SC_TEXT);
        } else
            for (k = 0; k < 5u; k++) {
                static const uint8_t X[6] = {0, 40, 88, 134, 178, 240};
                int hit = (int)((on >> k) & 1u);
                uint16_t bg = hit ? SC_STAR : SC_BG;
                int32_t w = X[k + 1u] - X[k];
                if (hit)
                    cv_rrect(X[k] + 1, 0, w - 2, 30, 6, bg, SC_BG);
                cv_text_in(X[k], -1, w, &AF_S, ACT[k][0], hit ? SC_BG : SC_SOFT, bg);
                cv_text_in(X[k], 10, w, &AF_M, ACT[k][1], hit ? SC_BG : SC_TEXT, bg);
            }
        cv_blit(0, SU_HEAD + 4 * SU_ROW);
    }
}

/* ------------------------------------------------------------- the menus --- */
#define SU_TITLE 45
#define SU_ITEM 39
static void su_title(uint32_t m)
{
    cv_begin(240, SU_TITLE, SU_COL[m]);
    su_icon(8, 6, SU_ICON[m], SC_BG, SU_COL[m]);
    cv_text(50, 9, &AF_B, SU_NAME[m], SC_BG);
    if (m < 4u)
        su_knobs(180, 17, m, SC_BG, ux_mix(SU_COL[m], SC_BG, 35), SU_COL[m]);
    else
        cv_text_r(230, 14, &AF_M, m == SUM_MOOD ? "PRESETS" : "SELECT", SC_BG, SU_COL[m]);
    cv_blit(0, 0);
}
static uint32_t su_count(uint32_t m) { return m < 4u ? STJ_COUNT[m] : STJ_NMOOD; }
static int32_t su_left(void)                             /* the ring, 0..256: untouched, no ring */
{
    uint32_t e = fm1_ms - su.t;
    return !su.moved ? -1 : e >= SU_CHOOSE ? 0 : (int32_t)(256u - e * 256u / SU_CHOOSE);
}
static void su_menu(void)
{
    uint32_t m = su.open, n = su_count(m), now = m < 4u ? su_cur(m) : su_mood(), i, top;
    int32_t left = su_left();
    top = su.sel < 2u || n <= 5u ? 0u : su.sel - 2u + 5u > n ? n - 5u : su.sel - 2u;
    if (su_new(0, m))
        su_title(m);
    for (i = 0; i < 5u; i++) {
        uint32_t it = top + i, sel = it == su.sel, y = SU_TITLE + i * SU_ITEM;
        uint16_t bg = sel ? SU_COL[m] : SC_BG;
        if (it >= n)
            it = 255;
        if (!su_new(1u + i, it | sel << 8 | (it == now) << 9 | top << 12 | (sel && left >= 0 ? (uint32_t)(left + 8) / 8u + 1u : 0u) << 20))
            continue;
        if (sel && left >= 0 && su.sig[7] == (y | it << 8 | top << 16)) {   /* only the ring moved */
            cv_begin(20, 20, bg);
            su_ring(0, 0, left, SC_BG, bg);
            cv_blit(200, y + 9u);
            continue;
        }
        cv_begin(240, SU_ITEM, SC_BG);
        if (it != 255u) {
            if (sel)
                cv_rrect(4, 2, 222, SU_ITEM - 4, 8, bg, SC_BG);
            if (it == now)                               /* what plays now */
                cv_rrect(13, 14, 10, 10, 5, sel ? SC_BG : SU_COL[m], bg);
            if (m == SUM_MOOD)                           /* a mood has a picture of its own */
                su_icon(32, 3, SI_MOOD + it, sel ? SC_BG : SC_STAR, bg);
            cv_text_on(m == SUM_MOOD ? 74 : 34, 6, &AF_B, stj_name(m, it), sel ? SC_BG : SC_TEXT, bg);
            if (sel && left >= 0)
                su_ring(200, 9, left, SC_BG, bg);
        }
        if (sel)
            su.sig[7] = left >= 0 ? (y | it << 8 | top << 16) : 0u;
        if (n > 5u) {                                    /* where in the list */
            int32_t h = 5 * SU_ITEM - 8, a = 4 + (int32_t)top * h / (int32_t)n, z = 4 + (int32_t)(top + 5u) * h / (int32_t)n;
            cv_rect(233, 0, 3, SU_ITEM, SC_CARD);
            cv_rect(233, a - (int32_t)i * SU_ITEM, 3, z - a, SU_COL[m]);
        }
        cv_blit(0, y);
    }
}
#define SU_BPM_LO 60
#define SU_BPM_HI 200
static void su_tempo(void)
{
    uint32_t v = (uint32_t)song.g[G_BPM];
    char b[8];
    if (su_new(0, SUM_TEMPO)) {
        su_title(SUM_TEMPO);
        lcd_fill(0, SU_TITLE, 240, 240 - SU_TITLE, SC_BG);
    }
    if (su_new(1, v)) {
        int32_t w = ((int32_t)v - SU_BPM_LO) * 200 / (SU_BPM_HI - SU_BPM_LO);
        cv_begin(240, 110, SC_BG);
        su_num(b, v);
        cv_text_in(0, 6, 240, &AF_L, b, SC_TEXT, SC_BG);
        cv_rrect(20, 56, 200, 14, 7, SC_CARD, SC_BG);
        cv_rrect(20, 56, w < 14 ? 14 : w, 14, 7, SC_STAR, SC_BG);
        cv_text(20, 80, &AF_M, "Slow", SC_SOFT);
        cv_text_r(220, 80, &AF_M, "Fast", SC_SOFT, SC_BG);
        cv_blit(0, 80);
    }
}
static void su_volume(void)
{
    uint32_t p = su.part & 3u, v = stj_mix_set[p].vol, i;
    if (su_new(0, p)) {
        cv_begin(240, SU_TITLE, SU_COL[p]);
        su_icon(8, 6, SU_ICON[p], SC_BG, SU_COL[p]);
        cv_text(50, 9, &AF_B, SU_NAME[p], SC_BG);
        cv_text_r(230, 14, &AF_M, "ALGORITHM", SC_BG, SU_COL[p]);
        cv_blit(0, 0);
        lcd_fill(0, SU_TITLE, 240, 240 - SU_TITLE, SC_BG);
    }
    if (su_new(1, p << 8 | v)) {
        cv_begin(240, 124, SC_BG);
        cv_text_in(0, 0, 240, &AF_B, v ? "Volume" : "Silent", SC_TEXT, SC_BG);
        for (i = 1; i <= STJ_VOL_MAX; i++) {             /* steps that grow; the one it was made with has a dot */
            int32_t h = 12 + (int32_t)i * 4, x = 8 + (int32_t)(i - 1u) * 16;
            cv_rrect(x, 106 - h, 13, h, 3, i <= v ? SU_COL[p] : SC_CARD, SC_BG);
            if (i == STJ_VOL_DEF)
                cv_rrect(x + 3, 113, 7, 7, 3, SC_SOFT, SC_BG);
        }
        cv_blit(0, 70);
    }
}
static void su_sound(void)                               /* HOME held: four knobs, dark to bright */
{
    uint32_t k;
    if (su_new(0, SUM_SOUND)) {
        lcd_fill(0, 44, 240, 12, SC_BG);
        cv_begin(240, 44, SC_BG);
        cv_text_in(0, 0, 240, &AF_B, "Sound", SC_STAR, SC_BG);
        cv_text(52, 27, &AF_S, "Dark", SC_SOFT);
        cv_text_r(228, 27, &AF_S, "Bright", SC_SOFT, SC_BG);
        cv_blit(0, 6);
        cv_begin(240, 26, SC_BG);
        cv_text_in(0, 2, 240, &AF_M, "Turn KNOB 1 2 3 4", SC_TEXT, SC_BG);
        cv_blit(0, 214);
    }
    for (k = 0; k < 4u; k++) {
        int32_t t = stj_mix_set[k].tone, x = 140 + t * 13;
        if (!su_new(1u + k, (uint32_t)(t + 8)))
            continue;
        cv_begin(240, SU_ROW, SC_BG);
        cv_rrect(4, 1, 232, SU_ROW - 3, 8, SC_CARD, SC_BG);
        su_icon(10, 4, SU_ICON[k], SU_COL[k], SC_CARD);
        cv_rrect(54, 16, 172, 7, 3, SC_LOW, SC_CARD);
        cv_rect(139, 11, 3, 17, SC_LOW);                 /* as it was made */
        cv_rrect(x - 9, 10, 19, 19, 9, SU_COL[k], SC_CARD);
        cv_blit(0, 50 + k * SU_ROW);
    }
}
static void su_about(void)
{
    static const char *const T[7] = {"Built on Felucca 1.8.4 by", "Leo Kuroshita, Hugelton Instruments", "",
                                     "Free software, GPL-3.0.", "No warranty.", "Source and credits:", "github.com/thsim42/stjerna-fm"};
    uint32_t i;
    if (!su_new(0, SUM_ABOUT))
        return;
    lcd_fill(0, 170, 240, 70, SC_BG);
    cv_begin(240, 62, SC_BG);
    su_icon(12, 14, SI_STAR, SC_STAR, SC_BG);
    cv_text(54, 5, &AF_B, "Stjerna FM", SC_TEXT);
    cv_text(54, 32, &AF_M, "Version " STJERNA_VERSION, SC_STAR);
    cv_blit(0, 0);
    cv_begin(240, 120, SC_BG);
    for (i = 0; i < 7u; i++)
        cv_text(14, (int32_t)i * 16, &AF_S, T[i], SC_SOFT);
    cv_blit(0, 62);
    cv_begin(240, 24, SC_BG);
    cv_text(14, 2, &AF_M, "Touch anything to play", SC_TEXT);
    cv_blit(0, 206);
}
/* HOME pressed once: the question. The bar runs down; nothing happens when it is empty */
#define SU_CLEAR 2000u
static void su_clear(void)
{
    uint32_t e = fm1_ms - su.t0;
    int32_t w = e >= SU_CLEAR ? 0 : (int32_t)(200u - e * 200u / SU_CLEAR);
    if (su_new(0, SUM_CLEAR)) {
        lcd_fill(0, 0, 240, 240, SC_BG);
        cv_begin(240, 80, SC_BG);
        su_icon(104, 0, SI_AGAIN, SC_STAR, SC_BG);
        cv_text_in(0, 44, 240, &AF_B, "Clear effects?", SC_STAR, SC_BG);
        cv_blit(0, 24);
        cv_begin(240, 80, SC_BG);
        cv_text_in(0, 0, 240, &AF_B, "Press HOME", SC_TEXT, SC_BG);
        cv_text_in(0, 28, 240, &AF_B, "again to clear", SC_TEXT, SC_BG);
        cv_blit(0, 112);
    }
    if (su_new(1, (uint32_t)w / 2u)) {
        cv_begin(200, 14, SC_BG);
        cv_rrect(0, 0, 200, 14, 7, SC_CARD, SC_BG);
        if (w > 13)
            cv_rrect(0, 0, w, 14, 7, SC_STAR, SC_BG);
        cv_blit(20, 196);
    }
}
static void su_update(uint32_t left)                     /* OCT- and OCT+ held: update mode in a moment (main.c) */
{
    char b[2] = {(char)('0' + left % 10u), 0};
    if (!su_new(0, 100u + left))
        return;
    lcd_fill(0, 0, 240, 240, SC_BG);
    cv_begin(240, 110, SC_BG);
    cv_text_in(0, 0, 240, &AF_B, "Update mode in", SC_TEXT, SC_BG);
    cv_text_in(0, 36, 240, &AF_L, b, SC_STAR, SC_BG);
    cv_text_in(0, 84, 240, &AF_M, "Let go to cancel", SC_SOFT, SC_BG);
    cv_blit(0, 66);
}
static void stj_draw(uint32_t uboot)
{
    uint32_t s = uboot ? 200u : su.open;
    if (su.force || s != su.shown) {
        uint32_t i;
        for (i = 0; i < 8u; i++)
            su.sig[i] = 0;
        su.force = 0;
        su.shown = (uint8_t)s;
    }
    if (uboot)
        su_update(uboot);
    else if (su.open == SUM_NONE)
        su_home();
    else if (su.open == SUM_TEMPO)
        su_tempo();
    else if (su.open == SUM_VOL)
        su_volume();
    else if (su.open == SUM_SOUND)
        su_sound();
    else if (su.open == SUM_CLEAR)
        su_clear();
    else if (su.open == SUM_STAR) {
        if (su_new(0, SUM_STAR))
            stj_splash();
    } else if (su.open == SUM_ABOUT)
        su_about();
    else
        su_menu();
}

/* ------------------------------------------------------ knobs and buttons --- */
static void su_choose(void)                              /* the open menu closes; what is marked is chosen */
{
    uint32_t m = su.open;
    if (su.moved && m < 4u && su.sel != su_cur(m))
        stj_rq.pick[m] = su.sel;
    if (su.moved && m == SUM_MOOD) {
        uint32_t k;
        for (k = 0; k < 4u; k++)                         /* (a mood brings its own four) */
            stj_rq.pick[k] = STJ_NONE;
        stj_rq.mood = su.sel;
    }
    su.open = SUM_NONE;
}
/* a menu of the kind that closes itself, and waits for a choice */
#define SU_LISTS(m) ((m) <= SUM_MOOD)
#define SU_MENUS(m) ((m) <= SUM_VOL)
static void su_turn(uint32_t m, int32_t s)
{
    if (m < 4u)
        su.part = (uint8_t)m;
    if (su.home_dn && m < 4u) {                          /* HOME held: this part's sound, at once */
        stj_mix_set[m].tone = (int8_t)clamp(stj_mix_set[m].tone + s, -STJ_TONE_MAX, STJ_TONE_MAX);
        su.home_dn = 2;
        su.open = SUM_SOUND;
        return;
    }
    if (su.home_dn)
        su.home_dn = 2;                                  /* (HOME with another knob: no question when it is let go) */
    if (su.open != m) {                                  /* the first click: opens, changes nothing */
        if (SU_LISTS(su.open))
            su_choose();                                 /* (another knob: the first one's choice counts) */
        su.open = (uint8_t)m;
        su.sel = (uint8_t)(m < 4u ? su_cur(m) : m == SUM_MOOD ? su_mood() : 0u);
        su.moved = 0;
        su.t0 = su.t = fm1_ms;
        return;
    }
    if (fm1_ms - su.t0 < SU_OPEN)
        return;
    su.t = fm1_ms;
    su.moved = 1;
    if (m == SUM_TEMPO)
        song.g[G_BPM] = (int16_t)clamp(song.g[G_BPM] + s * 2, SU_BPM_LO, SU_BPM_HI);
    else if (m == SUM_VOL)
        stj_mix_set[su.part & 3u].vol = (uint8_t)clamp((int32_t)stj_mix_set[su.part & 3u].vol + s, 0, (int32_t)STJ_VOL_MAX);
    else
        su.sel = (uint8_t)clamp((int32_t)su.sel + s, 0, (int32_t)su_count(m) - 1);
}
static int su_ready(void)
{
    if (!song.playing)
        su_say("Press PLAY first");
    return song.playing;
}
static void su_act(uint32_t a)
{
    if (!su_ready())
        return;
    fm1_irq_off();
    if (a & STJ_BAR_B)                                   /* Tape or Stutter: the latest */
        stj_rq.act &= (uint8_t)~STJ_BAR_B;
    stj_rq.act |= (uint8_t)a;
    fm1_irq_on();
}
static void su_lift(void)                                /* presses before the bar are counted; the fourth takes it back */
{
    static const char *const T[4] = {"No Lift", "Lift a little", "Lift more", "Lift the most"};
    uint32_t v;
    if (!su_ready())
        return;
    fm1_irq_off();
    v = stj_rq.lift = (stj_rq.lift + 1u) & 3u;
    fm1_irq_on();
    su_say(T[v]);
}
static void su_octave(int32_t d)
{
    static const char *const T[5] = {"Keys: very low", "Keys: low", "Keys: normal", "Keys: high", "Keys: very high"};
    song.octave = (int8_t)clamp(song.octave + d, -1, 2);
    su_say(T[song.octave + 2]);
}
static void stj_input(void)
{
    static const uint8_t ROLE[7] = {EN_K1, EN_K2, EN_K3, EN_K4, EN_PRESET, EN_SELECT, EN_ALGO};   /* SUM_BEAT .. SUM_VOL */
    static uint32_t keys;
    uint32_t rel, p = fm1_input_edges(&rel), b, oct = 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP];
    uint32_t now = fm1_in.notes & 0x7FFFFFFu;
    int32_t turn[7], any = 0;
    for (b = 0; b < 7u; b++)
        any |= turn[b] = panel_enc(ROLE[b]);
    if (now & ~keys)
        su.part = SUM_LEAD;
    keys = now;
    if (any || p || rel || now || fm1_in.buttons) {      /* a touch: the star goes, and what was touched works */
        su.touch = fm1_ms;
        if (su.open == SUM_STAR || su.open == SUM_ABOUT)
            su.open = SUM_NONE;
    }
    for (b = 0; b < NB; b++) {
        uint32_t bit = 1u << panel.btn[b];
        if ((p & bit) && b == B_HOME) {                  /* (before the knobs: they ask whether it is held) */
            su.home_dn = su.open == SUM_CLEAR ? 2u : 1u;
            su.home_t = fm1_ms;
            if (su.home_dn == 2u) {                      /* HOME again: clear */
                su.open = SUM_NONE;
                stj_rq.home = 1;
                su_say("All clear");
            }
        }
    }
    for (b = 0; b < 7u; b++)
        if (turn[b])
            su_turn(b, turn[b]);
    if ((fm1_in.buttons & oct) == oct)
        su.oct_used = 1;                                 /* (both: update mode, main.c) */
    for (b = 0; b < NB; b++) {
        uint32_t bit = 1u << panel.btn[b];
        if ((rel & bit) && (b == B_OCTDN || b == B_OCTUP) && !su.oct_used)
            su_octave(b == B_OCTUP ? 1 : -1);
        if (!(p & bit) || b == B_OCTDN || b == B_OCTUP || b == B_HOME)
            continue;
        if (su.open == SUM_CLEAR)                        /* any other button: no, and it does what it does */
            su.open = SUM_NONE;
        switch (b) {
        case B_PLAY:
            su.play_dn = 1;
            su.play_t = fm1_ms;
            if (!song.playing) {
                stj_rq.play = 1;
                su.play_dn = 2;
            }
            break;
        case B_FX: su_act(STJ_FILL_B); break;
        case B_SCL: su_act(STJ_BREAK_B); break;
        case B_ENV: su_act(STJ_TAPE_B); break;
        case B_ARP: su_act(STJ_STUT_B); break;
        case B_LFO: su_lift(); break;
        default: su_say("This button is resting"); break;
        }
    }
    if (su.play_dn == 1u && fm1_ms - su.play_t >= SU_HOLD) {   /* held: the big finish */
        su.play_dn = 2;
        if (song.playing) {
            su_act(STJ_END_B);
            su_say("The big finish!");
        }
    }
    if (rel & 1u << panel.btn[B_PLAY]) {
        if (su.play_dn == 1u && song.playing)
            stj_rq.play = 2;
        su.play_dn = 0;
    }
    if (su.home_dn == 1u && fm1_ms - su.home_t >= SU_HOLD) {
        if (SU_LISTS(su.open))
            su_choose();
        su.home_dn = 2;
        su.open = SUM_SOUND;
    }
    if (rel & 1u << panel.btn[B_HOME]) {
        if (su.home_dn == 1u) {                          /* a press: the question */
            su.open = SUM_CLEAR;
            su.t0 = fm1_ms;
        } else if (su.open == SUM_SOUND)
            su.open = SUM_NONE;                          /* (letting go of a held HOME never clears) */
        su.home_dn = 0;
    }
    if (!(fm1_in.buttons & oct))
        su.oct_used = 0;
    if (su.open == SUM_CLEAR && fm1_ms - su.t0 >= SU_CLEAR)
        su.open = SUM_NONE;
    if (SU_MENUS(su.open) && fm1_ms - su.t >= (su.moved ? SU_CHOOSE : SU_LOOK))
        su_choose();
    if (stj.guest)
        su.touch = fm1_ms;                               /* (a keyboard on MIDI IN) */
    if (su.open >= SUM_STAR && fm1_ms - su.touch >= SU_IDLE)
        su.open = (fm1_ms - su.touch - SU_IDLE) / SU_IDLE_TURN & 1u ? SUM_ABOUT : SUM_STAR;
}

/* ------------------------------------------------------------------ LEDs --- */
/* lit: running (an action, PLAY), keys held; a soft glow: can be pressed; dark: does nothing. PLAY breathes while
 * stopped */
static void stj_leds(void)
{
    static const uint8_t USED[9] = {B_FX, B_SCL, B_ENV, B_LFO, B_ARP, B_HOME, B_PLAY, B_OCTDN, B_OCTUP};
    uint8_t on[FM1_NCOL] = {0}, dim[FM1_NCOL] = {0}, br[FM1_NCOL] = {0};
    uint32_t k, a = stj_rq.act;
    static uint8_t ready;
    if (fm1_led_anim_on())
        return;
    if (!ready) {
        led_pos_init();
        ready = 1;
        fm1_led_dim_level(0);
    }
    for (k = 0; k < sizeof USED; k++)
        led_put(dim, panel.btn[USED[k]], 1);
    led_put(on, panel.btn[B_FX], (a & STJ_FILL_B) || (stj.fill && !stj.end));
    led_put(on, panel.btn[B_SCL], (a & STJ_BREAK_B) || stj.brk);
    led_put(on, panel.btn[B_ENV], (a & STJ_TAPE_B) || stj.tape);
    led_put(on, panel.btn[B_LFO], stj_rq.lift || stj.up);
    led_put(on, panel.btn[B_ARP], (a & STJ_STUT_B) || stj.stut);
    led_put(on, panel.btn[B_HOME], su.home_dn || su.open == SUM_CLEAR);
    led_put(on, panel.btn[B_OCTDN], song.octave < 0);
    led_put(on, panel.btn[B_OCTUP], song.octave > 0);
    for (k = 0; k < 27u; k++) {
        led_put(dim, 14u + k, !key_black(k));
        led_put(on, 14u + k, (int)((fm1_in.notes >> k) & 1u));
    }
    if (song.playing) {
        led_clear(dim, panel.btn[B_PLAY]);
        on[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    } else {
        led_clear(dim, panel.btn[B_PLAY]);
        led_put(br, panel.btn[B_PLAY], 1);
    }
    for (k = 0; k < FM1_NCOL; k++) {
        fm1_led_dim[k] = dim[k];
        fm1_led_breath[k] = br[k];
        fm1_led_mid[k] = 0;
        fm1_led[k] = on[k];
    }
}
