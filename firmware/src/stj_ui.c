/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: the screens, the knobs, the buttons and their LEDs. Main loop only; it talks to the player (stj_song.c)
 * through stj_rq and reads stj. One picture per place, drawn again only when what it shows changes.
 *
 * The music is stopped: the screen is the list of songs (stj_list.c). PRESETS or SELECT moves through it, PLAY starts the
 * marked one, FX marks a favourite, or one that never starts by itself; PLAY held 2 s: down to the saved songs. SAVE, SEQ and
 * REC work too. Anything else needs the music and says so for a moment: "Press PLAY first", and what it does then.
 *
 * The band plays: KNOB 1..4 (Beat, Bass, Chords, Lead), PRESETS (the songs): the first click opens the menu and changes
 * nothing; the next ones move through it, stopping at both ends; 1.5 s without a turn chooses what is marked (a small ring
 * runs down) and closes it. SELECT: the tempo. ALGORITHM: the volume of the part touched last (its knob).
 * FX Fill, SCL Stutter, ENV Tape stop, LFO Lift, GLO, while it is held, the wobble. PLAY: the big ending. SAVE: keep this one
 * (stj_save.c). SEQ: autoplay, until anything is touched. EDIT: the beat's hits on the white keys, the next instrument with
 * each press, until a knob is turned. REC held: help (stj_help.c).
 * Everywhere: the first press or click shows what is now, the next ones change it.
 * The keys show the notes of the part touched last (Bass, Chords, Lead); a press adds a note or takes it out.
 * OCT+: the training wheels, every note fits; OCT-: off, exactly the key pressed. ARP, while that part's choice is Stairs
 * ARP: the next way up and down the notes; held: x2, x4 and back to x1.
 * LFO's Lift waits for bar 1 of the four chords; only its light says so, one, two or three blinks for as many presses.
 * HOME: "Clear effects?", HOME again clears; held, KNOB 1..4 set the sound of each part, dark to bright, SELECT the room
 * the band plays in and ALGORITHM how much of it the part touched last gets.
 * A minute without a touch: the star, and the version and credits by turns. */
#include "stj_fonts.h"
#include "stj_art.h"
#include "stj_save.c"

#define SU_OPEN 200u                    /* ms after a menu opens in which turns do nothing yet */
#define SU_CHOOSE 1500u                 /* ms without a turn: chosen */
#define SU_LOOK 4000u                   /* ms an untouched menu stays */
#define SU_MSG 1600u
#define SU_HOLD 500u                    /* HOME, ARP held; PLAY: the foot of the list says what comes */
#define SU_SONGS 2000u                  /* PLAY held: the saved songs */
#define SU_LIST 20000u                  /* the list of places left alone */
#define SU_ASK 6000u                    /* a question about a song */
#define SU_STAIRS 3000u                 /* the ARP screen */
#define SU_NEWS 5000u                   /* autoplay: what it is, what is new; then the star */
#define SU_IDLE 60000u                  /* nothing touched: the star */
#define SU_IDLE_TURN 10000u             /* .. and the credits, by turns */
enum { SUM_BEAT, SUM_BASS, SUM_CHORD, SUM_LEAD, SUM_MOOD, SUM_TEMPO, SUM_VOL, SUM_ARP, SUM_SOUND, SUM_ROOM, SUM_CLEAR,
       SUM_SAVE, SUM_REPLACE, SUM_SAVED, SUM_FIRST, SUM_LOSE, SUM_AUTO, SUM_DESK, SUM_EDIT, SUM_STAR, SUM_ABOUT, SUM_NONE };

#define SC_BG RGB(8, 16, 44)            /* night blue */
#define SC_CARD RGB(20, 36, 82)
#define SC_TEXT RGB(255, 255, 255)
#define SC_SOFT RGB(172, 192, 236)
#define SC_LOW RGB(66, 88, 146)
#define SC_STAR RGB(255, 226, 56)
#define SC_GO RGB(74, 224, 130)         /* green, as PLAY's light */
static const uint16_t SU_COL[6] = {RGB(255, 146, 40), RGB(74, 224, 130), RGB(84, 200, 255), RGB(255, 128, 188),
                                   SC_STAR, RGB(255, 255, 255)};
static const uint8_t SU_ICON[6] = {SI_BEAT, SI_BASS, SI_CHORD, SI_LEAD, SI_STAR, SI_TEMPO};
static const char *const SU_NAME[6] = {"Beat", "Bass", "Chords", "Lead", "Song", "Tempo"};

static struct {
    uint8_t open, sel, moved;           /* the menu open (SUM_*), what is marked, turned since it opened */
    uint8_t force, shown;               /* draw all again; the screen drawn (SUM_*) */
    uint8_t oct_used;                   /* OCT- and OCT+ down together: update mode, nothing else */
    uint8_t part;                       /* the part touched last (stj_rq.part too): ALGORITHM is its volume */
    uint8_t room;                       /* the Room screen: a part, 4 the whole band */
    uint8_t play_dn, home_dn, arp_dn;           /* PLAY, HOME, ARP: 1 down, 2 down and done with (letting go does nothing) */
    uint32_t lift_t;                    /* LFO pressed: its blinks count from here */
    uint32_t play_t, home_t, arp_t;            /* .. since */
    uint32_t touch;                     /* the last touch of anything */
    uint32_t t0, t;                     /* opened; the last turn */
    const char *msg;
    uint32_t msg_t;
    uint32_t sig[8];                    /* what each place shows */
    uint8_t edit;                       /* EDIT: 1 kick, 2 snare, 3 hi-hat (stj_rq.edit too) */
    uint8_t slot;                       /* the place saved in */
    uint8_t now, song;                  /* the song that plays or played last (stj_list.c); the one marked while stopped */
    uint8_t next;                       /* .. autoplay slips into */
    uint8_t then;                       /* "is not saved!", PLAY: autoplay too */
    uint8_t first;                      /* what needs the music (FP_*, stj_first.c) */
    uint8_t was;                        /* the music played last round */
    uint8_t glo_dn;                     /* GLO: the wobble, while it is down */
    uint8_t own, due;                   /* autoplay began with changes of his own; what it changed counts as saved, soon */
    uint8_t auton;                      /* stj.auton seen */
    uint8_t taps;                       /* PLAY, quickly one after the other */
    uint8_t help, page;                 /* REC held; the page of the main screen's help */
    uint32_t help_t, last;              /* .. since; the time of the last round */
    uint32_t tap_t, start_t;            /* the last tap; the band started */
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
static uint32_t su_mood(void) { return stj_rq.mood < STJ_NMOOD ? stj_rq.mood : stj_rq.swap ? stj_in.mood : stj.mood; }
static uint32_t su_cur(uint32_t k)                       /* knob k's choice: the waiting one counts */
{
    uint32_t v = stj_rq.pick[k];
    return v < STJ_COUNT[k] ? v : stj.cur[k];
}

static int su_stopped(void) { return !song.playing && !stj_rq.play; }
static uint32_t su_base(void) { return su.edit && !su_stopped() ? SUM_EDIT : SUM_NONE; }        /* the screen under all others */
static int su_stairs(uint32_t k) { return su_cur(k) >= STJ_REAL[k]; }          /* part k's choice is Stairs ARP */
static int su_keys(void) { return su.part && su.part < 4u && su_cur(su.part); }   /* the keys belong to a part that plays */
static void su_join(char *b, const char *a, const char *c)
{
    while (*a)
        *b++ = *a++;
    while (*c)
        *b++ = *c++;
    *b = 0;
}

/* ------------------------------------------------------ the main screen --- */
#define SU_HEAD 46
#define SU_ROW 41
static void su_home(void)
{
    uint32_t k, on, m = su_mood(), wait = stj_rq.mood < STJ_NMOOD || stj_rq.swap, beat = song.playing ? stj.step / 4u + 1u : 0u;
    char b[8];
    if (su_new(0, m | wait << 6 | (uint32_t)song.g[G_BPM] << 8)) {
        cv_begin(240, SU_HEAD, SC_BG);
        su_icon(8, 5, SI_MOOD + m, SC_STAR, SC_BG);
        k = text_w(&AF_B, stj_name(4, m)) > 108;
        cv_text(48, k ? 7 : 3, k ? &AF_M : &AF_B, stj_name(4, m), wait ? SC_SOFT : SC_STAR);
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
        uint32_t c = su_cur(k), guest = k == 3u && stj.guest, st = su_stairs(k), way = stj_rq.arp[k] % ARP_N;
        uint32_t x2 = st ? stj_rq.speed[k] % 3u : 0u, mine = c == stj.cur[k] && (k ? c && stj_kb[k].lit != stj_kb[k].own : stj_beat_mine() != 0u);
        uint32_t keys = k == su.part && su_keys();
        uint16_t col = SU_COL[k];
        char t[40], u[40];
        on = c != 0u || guest || mine;
        if (!su_new(2u + k, c | guest << 8 | mine << 9 | keys << 10 | (st ? way + 1u : 0u) << 12 | x2 << 16 | (uint32_t)stj.real[k] << 20))
            continue;
        cv_begin(240, SU_ROW, SC_BG);
        if (keys)                                        /* the keys are this part's */
            cv_rrect(2, 0, 236, SU_ROW - 1, 9, col, SC_BG);
        cv_rrect(4, 2, 232, SU_ROW - 5, 7, SC_CARD, keys ? col : SC_BG);
        su_icon(10, 4, SU_ICON[k], on ? col : SC_LOW, SC_CARD);
        su_join(t, SU_NAME[k], st ? ": " : mine ? k ? " + your notes" : " + your hits" : "");
        su_join(u, t, st ? stj_name(k, stj.real[k]) : "");
        cv_text_on(52, 3, &AF_S, u, on ? col : SC_SOFT, SC_CARD);
        su_join(t, st ? "Stairs " : guest ? "You!" : !c && mine ? "Your beat" : stj_name(k, c), st ? STJ_ARP[way] : "");
        cv_text_on(52, 13, &AF_B, t, on ? SC_TEXT : SC_SOFT, SC_CARD);
        if (x2)
            cv_text_r(230, 11, &AF_B, x2 > 1u ? "x4" : "x2", SC_STAR, SC_CARD);
        else
            su_knobs(180, 17, k, col, SC_LOW, SC_CARD);
        cv_blit(0, SU_HEAD + k * SU_ROW);
    }
    if (su.msg && fm1_ms - su.msg_t > SU_MSG)
        su.msg = 0;
    on = stj_rq.act;
    on = ((on & STJ_FILL_B) || (stj.fill && !stj.end) ? 1u : 0u) | ((on & STJ_STUT_B) || stj.stut ? 2u : 0u) |
         ((on & STJ_TAPE_B) || stj.tape ? 4u : 0u) | (stj.up ? 8u : 0u) |
         (su.part < 4u && su_stairs(su.part) ? 32u : 0u);
    if (su_new(6, su.msg ? 0x80000000u | ((uint32_t)(uintptr_t)su.msg & 0xFFFFFFFu) : (uint32_t)song.playing << 8 | on)) {
        static const char *const ACT[5][2] = {{"FX", "Fill"}, {"SCL", "Stutter"}, {"ENV", "Tape"}, {"LFO", "Lift"}, {"ARP", "Stairs"}};
        cv_begin(240, 240 - SU_HEAD - 4 * SU_ROW, SC_BG);
        if (su.msg)
            cv_text_in(0, 5, 240, &AF_M, su.msg, SC_STAR, SC_BG);
        else
            for (k = 0; k < (on & 32u ? 5u : 4u); k++) {
                static const uint8_t XX[2][6] = {{0, 54, 126, 186, 240, 240}, {0, 40, 104, 150, 190, 240}};
                const uint8_t *X = XX[on >> 5 & 1u];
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
        cv_text_r(230, 14, &AF_M, "SELECT", SC_BG, SU_COL[m]);
    cv_blit(0, 0);
}
/* the Beat menu: Off, the seven that suit the mood (its picture beside them), then all the others */
static uint32_t su_beat(uint32_t at)                     /* the beat at place at */
{
    uint32_t i, b, m = su_mood();
    if (!at || at > STJ_SUIT)
        for (b = 1, at = at ? at - STJ_SUIT : 0u; at && b < STJ_REAL[0]; b++) {
            for (i = 0; i < STJ_SUIT && stj_suit(m, i) != b; i++)
                ;
            if (i == STJ_SUIT && !--at)
                return b;
        }
    return at ? stj_suit(m, at - 1u) : 0u;
}
static uint32_t su_at(uint32_t m, uint32_t c)            /* where choice c is in menu m */
{
    uint32_t i;
    for (i = 0; !m && i < STJ_REAL[0]; i++)
        if (su_beat(i) == c)
            return i;
    return c;
}
static uint32_t su_choice(uint32_t m, uint32_t at) { return m ? at : su_beat(at); }
static int32_t su_left(void)                             /* the ring, 0..256: untouched, no ring */
{
    uint32_t e = fm1_ms - su.t;
    return !su.moved ? -1 : e >= SU_CHOOSE ? 0 : (int32_t)(256u - e * 256u / SU_CHOOSE);
}
static void su_menu(void)                                /* the menus of KNOB 1 .. 4 */
{
    uint32_t m = su.open & 3u, n = STJ_COUNT[m], now = su_at(m, su_cur(m)), i, top;
    int32_t left = su_left();
    top = su.sel < 2u || n <= 5u ? 0u : su.sel - 2u + 5u > n ? n - 5u : su.sel - 2u;
    if (su_new(0, m))
        su_title(m);
    for (i = 0; i < 5u; i++) {
        uint32_t it = top + i, sel = it == su.sel, y = SU_TITLE + i * SU_ITEM, st = it == STJ_REAL[m] && it < n;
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
            if (st)                                      /* below the line: Stairs ARP */
                cv_rect(12, 0, 210, 2, SC_SOFT);
            if (st)                                      /* (the stairs have a picture of their own) */
                su_icon(32, 3, SI_UP + stj_rq.arp[m] % ARP_N, sel ? SC_BG : SU_COL[m], bg);
            cv_text_on(st ? 74 : 34, 6, &AF_B, stj_name(m, su_choice(m, it)), sel ? SC_BG : SC_TEXT, bg);
            if (!m && it && it <= STJ_SUIT && !(sel && left >= 0))
                su_icon(190, 3, SI_MOOD + su_mood(), sel ? SC_BG : SC_STAR, bg);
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
/* ARP: the five ways up and down the notes, the one that plays filled; held: x1, x2, x4 */
static void su_arp(void)
{
    uint32_t p = su.part & 3u, way = stj_rq.arp[p] % ARP_N, x2 = stj_rq.speed[p] % 3u, i;
    uint16_t col = SU_COL[p];
    if (su_new(0, p)) {
        cv_begin(240, SU_TITLE, col);
        su_icon(8, 6, SU_ICON[p], SC_BG, col);
        cv_text(50, 9, &AF_B, "Stairs ARP", SC_BG);
        cv_text_r(230, 14, &AF_M, "ARP", SC_BG, col);
        cv_blit(0, 0);
        lcd_fill(0, SU_TITLE, 240, 240 - SU_TITLE, SC_BG);
    }
    if (su_new(1, way | p << 4)) {
        cv_begin(240, 92, SC_BG);
        for (i = 0; i < ARP_N; i++) {
            int32_t x = 3 + (int32_t)i * 47;
            cv_rrect(x, 0, 46, 48, 8, i == way ? col : SC_CARD, SC_BG);
            su_icon(x + 7, 8, SI_UP + i, i == way ? SC_BG : SC_SOFT, i == way ? col : SC_CARD);
        }
        cv_text_in(0, 58, 240, &AF_B, STJ_ARP[way], SC_TEXT, SC_BG);
        cv_blit(0, 60);
    }
    if (su_new(2, x2)) {
        cv_begin(240, 80, SC_BG);
        cv_text_in(0, 0, 240, &AF_L, x2 > 1u ? "x4" : x2 ? "x2" : "x1", x2 ? SC_STAR : SC_LOW, SC_BG);
        cv_text_in(0, 54, 240, &AF_M, x2 > 1u ? "Hold ARP: back to x1" : "Hold ARP: faster", SC_SOFT, SC_BG);
        cv_blit(0, 158);
    }
}
/* HOME held + SELECT, ALGORITHM: from a small dry room to outer space, 0..10; the dot is how it was made */
static void su_space(void)
{
    uint32_t p = su.room, v = p < 4u ? stj_space_set.part[p] : stj_space_set.band, i;
    uint16_t col = p < 4u ? SU_COL[p] : SC_STAR;
    if (su_new(0, p)) {
        cv_begin(240, SU_TITLE, col);
        su_icon(8, 6, p < 4u ? SU_ICON[p] : SI_ROOM, SC_BG, col);
        cv_text(50, 9, &AF_B, p < 4u ? SU_NAME[p] : "Whole band", SC_BG);
        cv_text_r(230, 14, &AF_M, p < 4u ? "ALGORITHM" : "SELECT", SC_BG, col);
        cv_blit(0, 0);
        lcd_fill(0, SU_TITLE, 240, 240 - SU_TITLE, SC_BG);
    }
    if (su_new(1, p << 8 | v)) {
        int32_t x = 20 + (int32_t)v * 200 / (int32_t)STJ_SPACE_MAX;
        cv_begin(240, 130, SC_BG);
        su_icon(12, 0, SI_ROOM, v < STJ_SPACE_DEF ? col : SC_SOFT, SC_BG);
        su_icon(196, 0, SI_STARS, v > STJ_SPACE_DEF ? col : SC_SOFT, SC_BG);
        for (i = 0; i <= STJ_SPACE_MAX; i++)             /* the circles grow, as the room does */
            cv_rrect(20 + (int32_t)i * 20 - (3 + (int32_t)i / 2), 62 - (3 + (int32_t)i / 2), 6 + (int32_t)(i / 2u) * 2, 6 + (int32_t)(i / 2u) * 2,
                     3 + (int32_t)i / 2, i <= v ? col : SC_LOW, SC_BG);
        cv_rrect(x - 11, 51, 22, 22, 11, SC_TEXT, SC_BG);
        cv_rrect(117, 82, 7, 7, 3, SC_SOFT, SC_BG);
        cv_text(12, 96, &AF_B, "Room", v < STJ_SPACE_DEF ? SC_TEXT : SC_SOFT);
        cv_text_r(228, 96, &AF_B, "Space", v > STJ_SPACE_DEF ? SC_TEXT : SC_SOFT, SC_BG);
        cv_blit(0, 74);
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
        cv_text_in(0, -2, 240, &AF_S, "Turn KNOB 1 2 3 4", SC_TEXT, SC_BG);
        cv_text_in(0, 10, 240, &AF_S, "SELECT, ALGORITHM: Room", SC_SOFT, SC_BG);
        cv_blit(0, 214);
    }
    for (k = 0; k < 4u; k++) {
        int32_t t = stj_mix_set[k].tone, x = 140 + t * 13 / 2;
        if (!su_new(1u + k, (uint32_t)(t + 16)))
            continue;
        cv_begin(240, SU_ROW, SC_BG);
        cv_rrect(4, 1, 232, SU_ROW - 3, 8, SC_CARD, SC_BG);
        su_icon(10, 4, SU_ICON[k], SU_COL[k], SC_CARD);
        cv_rrect(54, 16, 172, 7, 3, ux_mix(SC_CARD, SU_COL[k], 60), SC_CARD);   /* the wild ends .. */
        cv_rect(101, 16, 79, 7, SC_LOW);                 /* .. and the friendly middle */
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
#include "stj_list.c"
#include "stj_screens.c"
#include "stj_help.c"
#include "stj_first.c"
static void stj_draw(uint32_t uboot)
{
    uint32_t list = su.open == SUM_NONE && su_stopped();
    uint32_t s = uboot ? 200u : su.help ? 100u + su_help_of() : list ? 99u : su.open;
    if (su.force || s != su.shown) {
        uint32_t i;
        for (i = 0; i < 8u; i++)
            su.sig[i] = 0;
        su.force = 0;
        su.shown = (uint8_t)s;
    }
    if (uboot)
        su_update(uboot);
    else if (su.help)
        su_help();
    else if (su.open == SUM_EDIT)
        su_edit();
    else if (su.open == SUM_SAVE)
        su_songs();
    else if (su.open == SUM_REPLACE || su.open == SUM_LOSE)
        su_ask();
    else if (su.open == SUM_SAVED)
        su_saved();
    else if (su.open == SUM_FIRST)
        su_first(su.first);
    else if (list || su.open == SUM_MOOD)
        sl_draw(list ? sl_find(su.song) : su.sel, !list);
    else if (su.open == SUM_AUTO)
        su_auto();
    else if (su.open == SUM_DESK)
        su_desk();
    else if (su.open == SUM_NONE)
        su_home();
    else if (su.open == SUM_TEMPO)
        su_tempo();
    else if (su.open == SUM_VOL)
        su_volume();
    else if (su.open == SUM_ARP)
        su_arp();
    else if (su.open == SUM_SOUND)
        su_sound();
    else if (su.open == SUM_ROOM)
        su_space();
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
    if (su.moved && m < 4u && su_choice(m, su.sel) != su_cur(m)) {
        stj_rq.pick[m] = (uint8_t)su_choice(m, su.sel);
        if (su.sel >= STJ_REAL[m])
            su_say("ARP changes the stairs");
    }
    if (su.moved && m == SUM_MOOD)
        sl_swap(sl_at(su.sel));
    su.open = (uint8_t)su_base();
}
/* a menu of the kind that closes itself, and waits for a choice */
#define SU_LISTS(m) ((m) <= SUM_MOOD)
#define SU_MENUS(m) ((m) <= SUM_ARP)
#define SU_SONGLIST(m) ((m) == SUM_SAVE || (m) == SUM_REPLACE || (m) == SUM_LOSE)
static void su_turn(uint32_t m, int32_t s)
{
    if (m == SUM_TEMPO && SU_SONGLIST(su.open) && !su.home_dn) {   /* SELECT in a list of songs, which goes round */
        int32_t n = (int32_t)SU_PLACES;
        if (su.open == SUM_SAVE)
            su.sel = (uint8_t)(((int32_t)su.sel + s % n + n) % n);
        else                                             /* (a question: back to its list) */
            su.open = su.open == SUM_REPLACE ? SUM_SAVE : (uint8_t)su_base();
        su.t = fm1_ms;
        return;
    }
    su.edit = stj_rq.edit = 0;                           /* any knob: on to something else, the beat stays */
    if (su.open == SUM_EDIT)
        su.open = SUM_NONE;
    if (m < 4u)
        stj_rq.part = su.part = (uint8_t)m;
    if (su.home_dn && m < 4u) {                          /* HOME held: this part's sound, at once */
        stj_mix_set[m].tone = (int8_t)clamp(stj_mix_set[m].tone + s, -STJ_TONE_MAX, STJ_TONE_MAX);
        su.home_dn = 2;
        su.open = SUM_SOUND;
        return;
    }
    if (su.home_dn && (m == SUM_TEMPO || m == SUM_VOL)) {   /* .. and the room, of the band or of the part touched last */
        volatile uint8_t *v;
        su.room = m == SUM_TEMPO ? 4u : su.part & 3u;
        v = su.room < 4u ? &stj_space_set.part[su.room] : &stj_space_set.band;
        *v = (uint8_t)clamp((int32_t)*v + s, 0, STJ_SPACE_MAX);
        su.home_dn = 2;
        su.open = SUM_ROOM;
        return;
    }
    if (su.home_dn)
        su.home_dn = 2;                                  /* (HOME with another knob: no question when it is let go) */
    if (su.open != m) {                                  /* the first click: opens, changes nothing */
        if (SU_LISTS(su.open))
            su_choose();                                 /* (another knob: the first one's choice counts) */
        su.open = (uint8_t)m;
        su.sel = (uint8_t)(m < 4u ? su_at(m, su_cur(m)) : m == SUM_MOOD ? sl_find(su.now) : 0u);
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
    else if (m == SUM_MOOD)
        su.sel = (uint8_t)sl_move(su.sel, s);
    else
        su.sel = (uint8_t)clamp((int32_t)su.sel + s, 0, (int32_t)STJ_COUNT[m] - 1);
}
static void su_act(uint32_t a)
{
    if (!song.playing)
        return;
    fm1_irq_off();
    if (a & STJ_BAR_B)                                   /* Tape or Stutter: the latest */
        stj_rq.act &= (uint8_t)~STJ_BAR_B;
    stj_rq.act |= (uint8_t)a;
    fm1_irq_on();
}
static void su_lift(void)                                /* presses before bar 1 are counted; the fourth takes it back */
{
    if (!song.playing)
        return;
    fm1_irq_off();
    stj_rq.lift = (stj_rq.lift + 1u) & 3u;
    fm1_irq_on();
    su.lift_t = fm1_ms;
}
/* the Lift that waits, on the LFO light: a blink a press, a pause, and again */
static uint32_t su_lift_led(void)
{
    uint32_t n = stj_rq.lift, t = (fm1_ms - su.lift_t) % (n * 240u + 560u);
    return t < n * 240u && t % 240u < 120u;
}
static int su_playable(void)                             /* are there keys to press? */
{
    if (!su_keys())
        su_say(su.part ? "This part is off" : "Turn KNOB 2, 3 or 4");
    return su_keys();
}
static void su_wheels(uint32_t off)
{
    if (!su_playable())
        return;
    stj_rq.free = (uint8_t)off;
    su_say(off ? "Training wheels off!" : "Training wheels on");
}
static void su_arp_open(void)
{
    su.open = SUM_ARP;
    su.t = fm1_ms;
}
static void su_edit_press(void)                          /* the first press shows the kick, the next ones move on */
{
    if (su.open == SUM_EDIT || !su.edit)
        su.edit = (uint8_t)(su.edit % 3u + 1u);
    stj_rq.edit = su.edit;
    stj_rq.part = su.part = SUM_BEAT;
    su.open = SUM_EDIT;
}
static void su_auto_start(void)
{
    su.edit = stj_rq.edit = 0;
    stj_rq.autop = 1;
    su.auton = stj.auton;
    su.own = (uint8_t)sv_unsaved();
    su.t0 = su.t = fm1_ms;
    su.moved = 0;                                        /* (nothing new yet) */
    su.open = SUM_AUTO;
}
static void su_save_press(void)
{
    if (su.open == SUM_SAVE && su.sel == SV_N) {         /* Cancel */
        su.open = (uint8_t)su_base();
        return;
    }
    if (su.open == SUM_SAVE && sv_bank.s[su.sel].used) {
        su.open = SUM_REPLACE;
        su.t = fm1_ms;
        return;
    }
    if (su.open == SUM_SAVE || su.open == SUM_REPLACE) {
        su.slot = su.sel;
        sv_save(su.slot);
        su.now = su.song = (uint8_t)(STJ_SAVED + su.slot);   /* (this is that song now) */
        su.open = SUM_SAVED;
        su.t = fm1_ms;
        return;
    }
    su.open = SUM_SAVE;
    su.sel = (uint8_t)sv_first();
    su.t = fm1_ms;
}
/* PLAY or SEQ while the music is stopped: the marked song starts. Another one than before, and changes that are not saved:
 * the question first */
static void su_go(uint32_t then)
{
    su.then = (uint8_t)then;
    if (su.open != SUM_LOSE && su.song != su.now && sv_unsaved()) {
        su.open = SUM_LOSE;
        su.t = fm1_ms;
        return;
    }
    sl_play(su.song);
    if (su.then)
        su_auto_start();
}
static void su_auto_press(void)
{
    if (!su_stopped()) {
        su_auto_start();
        return;
    }
    if (!sl_none()) {                                    /* (a song that never starts by itself: the next one that may) */
        uint32_t i = sl_find(su.song), n = sl_rows(), v;
        while ((v = sl_at(i)) >= SL_HEAD || !sl_free(v, 0))
            i = (i + 1u) % n;
        su.song = (uint8_t)v;
    }
    su_go(1);
}
/* ------------------------------------------- while the music is stopped --- */
static void su_need(uint32_t f)                          /* touched, but it needs the music: "Press PLAY first" */
{
    su.first = (uint8_t)f;
    su.open = SUM_FIRST;
    su.t = fm1_ms;
}
static void su_still_turn(uint32_t m, int32_t s)
{
    if (m == SUM_TEMPO && SU_SONGLIST(su.open)) {
        su_turn(m, s);
        return;
    }
    if (m != SUM_TEMPO && m != SUM_MOOD) {
        su_need(m < 4u ? FP_K1 + m : FP_ALGO);
        return;
    }
    su.song = (uint8_t)sl_at(sl_move(sl_find(su.song), s));
    su.msg = 0;
    su.open = SUM_NONE;
}
static int su_still_press(uint32_t b)                    /* 1: done with */
{
    static const struct { uint8_t b, f; } F[6] = {{B_EDIT, FP_EDIT}, {B_SCL, FP_SCL}, {B_ENV, FP_ENV}, {B_LFO, FP_LFO}, {B_GLO, FP_GLO}, {B_ARP, FP_ARP}};
    uint32_t i;
    for (i = 0; i < 6u; i++)
        if (F[i].b == b) {
            su_need(F[i].f);
            return 1;
        }
    if (b != B_FX)
        return 0;
    su.open = SUM_NONE;
    su_say(SL_MARK[sv_sign(su.song)]);
    return 1;
}
static void su_play_press(void)
{
    su.play_dn = 2;
    if (su.open == SUM_LOSE) {
        su_go(su.then);
        return;
    }
    if (SU_SONGLIST(su.open) || su.open == SUM_FIRST)
        su.open = (uint8_t)su_base();
    su.taps = (uint8_t)(su.taps && fm1_ms - su.tap_t < 450u ? su.taps + 1u : song.playing ? 1u : 0u);
    su.tap_t = fm1_ms;
    if (su.taps == 3u) {
        su.taps = 0;
        stj_rq.hush = 1;
        stj_rq.play = 2;
        su.open = SUM_DESK;
        return;
    }
    if (!su_stopped()) {
        if (fm1_ms - su.start_t < 700u)                  /* (pressed twice to start it) */
            su.taps = 0;
        else if (!stj.end) {
            su_act(STJ_END_B);
            su_say("The big ending!");
        }
        return;
    }
    if (su.taps)
        return;
    su.play_dn = 1;                                      /* let go: it starts; held: the saved songs */
    su.play_t = fm1_ms;
}
static void stj_input(void)
{
    static const uint8_t ROLE[7] = {EN_K1, EN_K2, EN_K3, EN_K4, EN_PRESET, EN_SELECT, EN_ALGO};   /* SUM_BEAT .. SUM_VOL */
    static uint32_t keys;
    uint32_t rel, p = fm1_input_edges(&rel), b, oct = 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP];
    uint32_t now = fm1_in.notes & 0x7FFFFFFu, rec, auton;
    int32_t turn[7], any = 0;
    for (b = 0; b < 7u; b++)
        any |= turn[b] = panel_enc(ROLE[b]);
    rec = 1u << panel.btn[B_REC];
    if (su.open == SUM_DESK) {                           /* any button: back to the music */
        keys = now;
        su.touch = su.last = fm1_ms;
        su.home_dn = su.arp_dn = su.play_dn = 0;
        if (p) {
            su.open = (uint8_t)su_base();
            stj_rq.hush = 0;
        }
        return;
    }
    stj_rq.deaf = su_stopped();
    if (su.was != !su_stopped()) {                       /* the music began, or it is over */
        su.was = !su_stopped();
        if (su.open <= SUM_CLEAR || su.open == SUM_EDIT || su.open == SUM_FIRST)
            su.open = SUM_NONE;
        if (!su.was) {
            su.edit = stj_rq.edit = 0;
            su.song = su.now;
        }
    }
    auton = stj_rq.autop;
    if (auton && (any || (p & ~rec) || (now & ~keys))) { /* autoplay: anything touched ends it, and does what it does */
        stj_rq.autop = 0;
        stj_rq.next = STJ_NONE;
        su.open = SUM_NONE;
        su_say("Now you play!");
    }
    if ((now & ~keys) && su_stopped())
        su_need(FP_KEYS);
    else if ((now & ~keys) && !su.edit)
        su_playable();
    keys = now;
    if (any || p || rel || now || fm1_in.buttons) {      /* a touch: the star goes, and what was touched works */
        su.touch = fm1_ms;
        if ((su.open == SUM_STAR || su.open == SUM_ABOUT) && !stj_rq.autop)
            su.open = (uint8_t)su_base();
    }
    if (p & rec) {
        su.help = 1;
        su.help_t = fm1_ms;
    }
    if (su.help) {                                       /* while he reads, nothing closes */
        uint32_t d = fm1_ms - su.last;
        su.t += d;
        su.t0 += d;
        su.msg_t += d;
        if (!(fm1_in.buttons & rec) || (rel & rec)) {
            su.help = 0;
            if (fm1_ms - su.help_t < SU_HOLD)
                su_say("Hold REC for help");
        }
    }
    su.last = fm1_ms;
    for (b = 0; b < NB; b++) {
        uint32_t bit = 1u << panel.btn[b];
        if ((p & bit) && b == B_HOME) {                  /* (before the knobs: they ask whether it is held) */
            su.home_dn = su.open == SUM_CLEAR || SU_SONGLIST(su.open) ? 2u : 1u;
            su.home_t = fm1_ms;
            if (su_stopped() && !SU_SONGLIST(su.open)) {
                su.home_dn = 2;
                su_need(FP_HOME);
                continue;
            }
            if (SU_SONGLIST(su.open))                    /* (a list of songs: just away from it) */
                su.open = (uint8_t)su_base();
            else if (su.home_dn == 2u) {                      /* HOME again: clear */
                su.open = SUM_NONE;
                su.edit = stj_rq.edit = 0;
                stj_rq.home = 1;
                su_say("All clear");
            }
        }
    }
    for (b = 0; b < 7u; b++)
        if (turn[b]) {
            if (su_stopped())
                su_still_turn(b, turn[b]);
            else
                su_turn(b, turn[b]);
        }
    if ((fm1_in.buttons & oct) == oct)
        su.oct_used = 1;                                 /* (both: update mode, main.c) */
    for (b = 0; b < NB; b++) {
        uint32_t bit = 1u << panel.btn[b];
        if ((rel & bit) && (b == B_OCTDN || b == B_OCTUP) && !su.oct_used) {
            if (su_stopped())
                su_need(b == B_OCTDN ? FP_OCTDN : FP_OCTUP);
            else
                su_wheels(b == B_OCTDN);
        }
        if (!(p & bit) || b == B_OCTDN || b == B_OCTUP || b == B_HOME || b == B_REC)
            continue;
        if (su.open == SUM_CLEAR || su.open == SUM_SAVED ||   /* any other button: no, and it does what it does */
            (SU_SONGLIST(su.open) && b != B_SAVE && b != B_PLAY))
            su.open = (uint8_t)su_base();
        if (su_stopped() && su_still_press(b))
            continue;
        if (su.open == SUM_FIRST)
            su.open = SUM_NONE;
        if (SU_LISTS(su.open) && (b == B_SAVE || b == B_EDIT || b == B_SEQ))
            su_choose();
        switch (b) {
        case B_PLAY:
            su_play_press();
            break;
        case B_SAVE: su_save_press(); break;
        case B_EDIT: su_edit_press(); break;
        case B_SEQ:
            if (!auton)                                  /* (it was on: that touch ended it) */
                su_auto_press();
            break;
        case B_GLO:
            su.glo_dn = 1;
            su_say("Wobble!");
            break;
        case B_FX: su_act(STJ_FILL_B); break;
        case B_SCL: su_act(STJ_STUT_B); break;
        case B_ENV: su_act(STJ_TAPE_B); break;
        case B_ARP:
            if (!su_stairs(su.part & 3u)) {
                su_say("Pick Stairs ARP first");
                break;
            }
            if (SU_LISTS(su.open))
                su_choose();
            su.arp_dn = su.open == SUM_ARP ? 1u : 2u;    /* (closed: it only shows how it is now) */
            su.arp_t = fm1_ms;
            su_arp_open();
            break;
        case B_LFO: su_lift(); break;
        default: break;
        }
    }
    if (!(fm1_in.buttons & 1u << panel.btn[B_GLO]) || su_stopped() || SU_SONGLIST(su.open) || su.home_dn)
        su.glo_dn = 0;                                   /* (let go, or something else has begun) */
    stj_rq.wob = su.glo_dn;
    if (su.play_dn == 1u && fm1_ms - su.play_t >= SU_HOLD)
        su_say("Keep holding: your songs");
    if (su.play_dn == 1u && fm1_ms - su.play_t >= SU_SONGS) {   /* down to the saved songs, or to the hint there */
        uint32_t i = sv_nth(0);
        su.play_dn = 2;
        su.song = i < SV_N ? (uint8_t)(STJ_SAVED + i) : (uint8_t)sl_at((uint32_t)sizeof SL_ORDER - 2u);
        su.msg = 0;
    }
    if (rel & 1u << panel.btn[B_PLAY]) {
        if (su.play_dn == 1u) {
            su.msg = 0;
            su_go(0);
        }
        su.play_dn = 0;
    }
    if (su.arp_dn) {                                     /* ARP: let go, the next way; held, x2, x4 and back */
        uint32_t p = su.part & 3u;
        int go = (rel & 1u << panel.btn[B_ARP]) != 0;
        su.t = fm1_ms;
        if (su.arp_dn == 1u && su_stairs(p) && (go || fm1_ms - su.arp_t >= SU_HOLD)) {
            if (go)
                stj_rq.arp[p] = (uint8_t)((stj_rq.arp[p] + 1u) % ARP_N);
            else
                stj_rq.speed[p] = (uint8_t)((stj_rq.speed[p] + 1u) % 3u);
            su.arp_dn = 2;
            su_arp_open();
        }
        if (go)
            su.arp_dn = 0;
    }
    if (su.home_dn == 1u && fm1_ms - su.home_t >= SU_HOLD) {
        if (SU_LISTS(su.open))
            su_choose();
        su.home_dn = 2;
        su.open = SUM_SOUND;
    }
    if (rel & 1u << panel.btn[B_HOME]) {
        if (su.home_dn == 1u) {                          /* a press: the question */
            if (SU_LISTS(su.open))
                su_choose();
            su.open = SUM_CLEAR;
            su.t0 = fm1_ms;
        } else if (su.open == SUM_SOUND || su.open == SUM_ROOM)
            su.open = (uint8_t)su_base();                          /* (letting go of a held HOME never clears) */
        su.home_dn = 0;
    }
    if (!(fm1_in.buttons & oct))
        su.oct_used = 0;
    if ((su.open == SUM_CLEAR && fm1_ms - su.t0 >= SU_CLEAR) || (su.open == SUM_SAVED && fm1_ms - su.t >= 3500u) ||
        (su.open == SUM_SAVE && fm1_ms - su.t >= SU_LIST) || (su.open == SUM_FIRST && fm1_ms - su.t >= SU_FIRST_MS) ||
        ((su.open == SUM_REPLACE || su.open == SUM_LOSE) && fm1_ms - su.t >= SU_ASK))
        su.open = (uint8_t)su_base();
    if (SU_MENUS(su.open) && fm1_ms - su.t >= (su.open == SUM_ARP ? SU_STAIRS : su.moved ? SU_CHOOSE : SU_LOOK))
        su_choose();
    switch (sv_poll()) {
    case 1: su_say("Your song is stored"); break;
    case -1: su_say("Could not store the song"); break;
    default: break;
    }
    if (su.auton != stj.auton) {                         /* autoplay changed something */
        su.auton = stj.auton;
        su.moved = stj_rq.autop ? 1u : su.moved;
        su.t = stj_rq.autop ? fm1_ms : su.t;
        if (stj.autok > 3u) {
            su.now = su.song = su.next;
            su.own = 0;
        }
        su.due = !su.own;
    }
    if (su.due && !stj.fresh && !stj.put) {              /* (its changes are not his: no question about them) */
        su.due = 0;
        sv_mark();
    }
    if (stj_rq.autop) {
        if (!song.playing && !stj_rq.play)               /* (stopped, or the last song just ended: it goes on) */
            stj_rq.play = 1;
        if (stj_rq.next == STJ_NONE && !stj.put && stj.autot >= (STJ_SONG_S - 8u) * FS) {   /* where to after this song */
            su.next = (uint8_t)sl_any(fm1_ms * 2654435761u >> 12, (uint32_t)song.g[G_BPM], su.now);
            if (su.next >= STJ_SAVED && su.next < 255u) {
                fm1_irq_off();
                stj_in = sv_bank.s[su.next - STJ_SAVED];
                fm1_irq_on();
            }
            if (su.next < 255u)
                stj_rq.next = su.next < STJ_SAVED ? su.next : STJ_SAVED;
        }
        su.open = fm1_ms - su.t < SU_NEWS ? SUM_AUTO : (fm1_ms - su.t - SU_NEWS) / SU_NEWS & 1u ? SUM_ABOUT : SUM_STAR;
        return;
    }
    if (stj.guest)
        su.touch = fm1_ms;                               /* (a keyboard on MIDI IN) */
    if (su.open >= SUM_EDIT && fm1_ms - su.touch >= SU_IDLE)
        su.open = (fm1_ms - su.touch - SU_IDLE) / SU_IDLE_TURN & 1u ? SUM_ABOUT : SUM_STAR;
}

/* ------------------------------------------------------------------ LEDs --- */
/* HOME and PLAY are always lit, PLAY green while the band plays. An effect button that does something now pulses on the
 * beat, and blinks fast from the press until its effect is over; one that does nothing is dark. The keys: the notes of the
 * part touched last, brighter while they sound; OCT+ or OCT- shows whether the training wheels are on. In EDIT the white keys
 * are the bar: lit a hit, bright where the band is. SAVE blinks while a song waits to be stored (stj_save.c). */
static void stj_leds(void)
{
    static const uint8_t FX[4] = {B_FX, B_SCL, B_ENV, B_LFO};
    uint8_t on[FM1_NCOL] = {0}, dim[FM1_NCOL] = {0}, mid[FM1_NCOL] = {0};
    uint32_t k, i, a = stj_rq.act, fast = fm1_ms >> 6 & 1u, beat = song.playing && !stj.wind && (stj.step & 3u) < 2u;
    uint32_t busy = ((a & STJ_FILL_B) || (stj.fill && !stj.end) ? 1u : 0u) | ((a & STJ_STUT_B) || stj.stut ? 2u : 0u) |
                    ((a & STJ_TAPE_B) || stj.tape ? 4u : 0u) | (stj_rq.lift || stj.up ? 8u : 0u);
    static uint8_t ready;
    if (fm1_led_anim_on())
        return;
    if (!ready) {
        led_pos_init();
        ready = 1;
        fm1_led_dim_level(0);
    }
    if (su.open == SUM_DESK) {                           /* all dark */
        for (k = 0; k < FM1_NCOL; k++)
            fm1_led[k] = fm1_led_dim[k] = fm1_led_mid[k] = fm1_led_breath[k] = 0;
        return;
    }
    for (k = 0; k < (song.playing ? 5u : 4u); k++) {     /* a glow: these do something now */
        static const uint8_t PLAYS[5] = {B_SAVE, B_SEQ, B_REC, B_EDIT, B_GLO}, STILL[4] = {B_SAVE, B_SEQ, B_REC, B_FX};
        const uint8_t *B = song.playing ? PLAYS : STILL;
        led_put(dim, panel.btn[B[k]], 1);
        led_put(mid, panel.btn[B[k]], 1);
    }
    led_put(on, panel.btn[B_SAVE], su.open == SUM_SAVE || su.open == SUM_REPLACE || ((sv_wait & 1u) && fast));
    led_put(on, panel.btn[B_EDIT], su.edit != 0u);
    led_put(on, panel.btn[B_SEQ], stj_rq.autop && beat);
    led_put(on, panel.btn[B_GLO], stj_rq.wob);
    led_put(on, panel.btn[B_FX], !song.playing && su.open == SUM_NONE && sv_bank.mark[su.song] != SV_PLAIN);
    led_put(on, panel.btn[B_REC], su.help);
    for (k = 0; song.playing && k < 4u; k++)
        led_put(on, panel.btn[FX[k]], k == 3u && stj_rq.lift ? su_lift_led() : busy >> k & 1u ? fast : beat && !stj.end);
    if (song.playing && su_stairs(su.part & 3u))
        led_put(on, panel.btn[B_ARP], su.open == SUM_ARP ? fast : beat);
    led_put(on, panel.btn[B_HOME], 1);
    if (song.playing)
        on[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    else
        led_put(on, panel.btn[B_PLAY], 1);
    if (su.edit) {                                       /* the white keys: the hits, and where the band is */
        uint32_t hits = stj_beat_lit(su.edit - 1u), st = 0;
        for (k = 0; k < 27u; k++) {
            if (!(0x5AD5AD5u >> k & 1u))
                continue;
            led_put(dim, 14u + k, hits >> st & 1u);
            led_put(mid, 14u + k, hits >> st & 1u);
            led_put(on, 14u + k, song.playing && !stj.wind && st == stj.step);
            st++;
        }
    } else if (song.playing && su_keys()) {              /* (a lit key is one that plays) */
        uint32_t p = su.part, lit = stj_kb[p].lit, n = stj.n[p] < 3u ? stj.n[p] : 3u;
        led_put(on, panel.btn[stj_rq.free ? B_OCTDN : B_OCTUP], 1);
        for (k = 0; k < 27u; k++) {
            led_put(dim, 14u + k, lit >> k & 1u);
            led_put(mid, 14u + k, lit >> k & 1u);
        }
        for (i = 0; lit && i < n; i++)
            led_put(on, 14u + stj_shown(p, (int32_t)stj.note[p][i] * 2 - stj.up), 1);
    }
    for (k = 0; k < FM1_NCOL; k++) {
        fm1_led_dim[k] = dim[k];
        fm1_led_breath[k] = 0;
        fm1_led_mid[k] = mid[k];
        fm1_led[k] = on[k];
    }
}
