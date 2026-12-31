/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM's screens and controls on the host (firmware/src/stj_ui.c with the real player): a simulated person turns
 * the knobs and presses the buttons; what must happen is checked, and every screen is written as a picture.
 *   stj_ui OUTDIR      (tests/stj_test.sh; the pictures are 240 x 240 PPM) */
#define STJERNA 1
#define main hostsim_main
#include "hostsim.c"
#undef main
#define FM1_NCOL 11u
static uint8_t fm1_led[FM1_NCOL], fm1_led_dim[FM1_NCOL], fm1_led_breath[FM1_NCOL], fm1_led_mid[FM1_NCOL];
#define LED_PLAY_GREEN ((8u << 3) | 1u)
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
static void led_pos_init(void) {}
static void led_put(uint8_t *nl, uint32_t id, int on) { if (on) nl[id >> 3] |= (uint8_t)(1u << (id & 7u)); }   /* (id: 0..40) */
static int fm1_led_anim_on(void) { return 0; }
static void fm1_led_dim_level(uint32_t l) { (void)l; }
static uint32_t h_pressed, h_released;
static int32_t h_enc[7];
static uint32_t fm1_input_edges(uint32_t *r) { uint32_t p = h_pressed; *r = h_released; h_pressed = h_released = 0; return p; }
static int32_t fm1_enc_take(uint32_t e) { int32_t s = h_enc[e]; h_enc[e] = 0; return s; }
static uint16_t scr[240 * 240];
static uint32_t rows;
static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
    rows += h;
    for (j = y; j < y + h && j < 240u; j++)
        for (i = x; i < x + w && i < 240u; i++) scr[j * 240u + i] = (uint16_t)(c << 8 | c >> 8);
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    uint32_t i, j;
    rows += h;
    if (x + w > 240u || y + h > 240u) { printf("FAIL a picture runs off the screen: %u,%u %ux%u\n", x, y, w, h); exit(1); }
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) scr[(y + j) * 240u + x + i] = p[j * w + i];
}
static uint32_t cut;                               /* texts cut off by their strip */
static char cut_s[40];
#define GFX_HOOK_TEXT(x0, y0, x1, y1, s, fl) do { if ((fl) & 3u) { cut++; snprintf(cut_s, 40, "%s", s); } } while (0)
#define GFX_HOOK_BLIT(x, y, r0) ((void)0)
#define GFX_HOOK_BEGIN() ((void)0)
#define GFX_HOOK_PIXELS(n) ((void)0)
#include "../firmware/src/gfx.c"
#include "../firmware/src/panel.c"
static void palette_apply(void) {}
static void settings_save(void) {}
#include "../firmware/src/stjerna.h"
/* the flash: 1 MiB that only erases to ones and programs to zeros, as the real one */
static uint8_t nor[1u << 20], flash_ok = 1;
static uint32_t wrote_playing, nor_bad, nor_fail;
static int st_read(uint32_t off, void *d, uint32_t n) { memcpy(d, nor + off, n); return 0; }
static int nor_ok(uint32_t off, uint32_t n) { int ok = off >= 0xE8000u && off + n <= 0xEA000u; nor_bad += !ok; wrote_playing += song.playing; return ok && !nor_fail; }
static int st_erase(uint32_t off) { if (!nor_ok(off, 4096)) return -1; memset(nor + off, 0xFF, 4096); return 0; }
static int st_prog(uint32_t off, const void *s, uint32_t n) { uint32_t i; if (!nor_ok(off, n)) return -1; for (i = 0; i < n; i++) nor[off + i] &= ((const uint8_t *)s)[i]; return 0; }
#include "../firmware/src/storage.c"
#undef FELUCCA_FLASH
#define FELUCCA_FLASH 1
#include "../firmware/src/stj_ui.c"

static const char *dir;
static int bad;
static void check(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static void shot(const char *n)
{
    char p[300];
    FILE *f;
    uint32_t i;
    snprintf(p, sizeof p, "%s/%s.ppm", dir, n);
    f = fopen(p, "wb");
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = (uint16_t)(scr[i] << 8 | scr[i] >> 8);
        uint8_t o[3] = {(uint8_t)((c >> 11) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31)};
        fwrite(o, 1, 3, f);
    }
    fclose(f);
}
static double acc;
static void ms(uint32_t n)                         /* the FM-1 runs on for n ms */
{
    uint32_t e = fm1_ms + n;
    int32_t o[2 * CTL];
    while (fm1_ms < e) {
        fm1_ms += 5;
        for (acc += 5 * 44.1 / CTL; acc >= 1; acc--) stj_out(o, CTL);
        stj_input();
        if (fm1_ms % 15u < 5u) { stj_leds(); stj_draw(0); }
    }
}
static void turn(uint32_t role, int32_t s)
{
    int32_t d = s < 0 ? -1 : 1;
    for (; s; s -= d) { h_enc[panel.enc[role]] += d; ms(60); }
}
static void hold(uint32_t b, uint32_t t) { uint32_t m = 1u << panel.btn[b]; fm1_in.buttons |= m; h_pressed |= m; ms(t); }
static void let(uint32_t b) { uint32_t m = 1u << panel.btn[b]; fm1_in.buttons &= ~m; h_released |= m; ms(30); }
static void press(uint32_t b) { uint32_t m = 1u << panel.btn[b]; fm1_in.buttons |= m; h_pressed |= m; ms(80); fm1_in.buttons &= ~m; h_released |= m; ms(30); }

/* the LEDs, by eye: 0 dark, 1 always lit, 2 a steady glow, 3 changing; over n ms */
static uint32_t led_n;                             /* .. how often it changed */
static int led(uint32_t id, uint32_t n)
{
    uint32_t e = fm1_ms + n, seen = 0, was = 9;
    for (led_n = 0; fm1_ms < e;) {
        uint32_t v;
        ms(15);
        v = fm1_led[id >> 3] >> (id & 7u) & 1u ? 1u : (fm1_led_mid[id >> 3] | fm1_led_dim[id >> 3]) >> (id & 7u) & 1u ? 2u : 0u;
        led_n += was != 9 && v != was;
        was = v;
        seen |= 1u << v;
    }
    return seen == 1u ? 0 : seen == 2u ? 1 : seen == 4u ? 2 : 3;
}
#define LED(b) panel.btn[b]
static uint32_t lit_keys(void) { uint32_t k, m = 0; for (k = 0; k < 27u; k++) m |= (uint32_t)(fm1_led_mid[(14u + k) >> 3] >> ((14u + k) & 7u) & 1u) << k; return m; }
static int in_nor(void) { return !memcmp(nor + 0xE8100, &sv_bank, sizeof sv_bank) || !memcmp(nor + 0xE9100, &sv_bank, sizeof sv_bank); }
static void key(uint32_t k) { fm1_in.notes = 1u << k; ms(80); fm1_in.notes = 0; ms(30); }

int main(int argc, char **argv)
{
    uint32_t k, i, was;
    dir = argc > 1 ? argv[1] : ".";
    host_tracks_init();
    memset(nor, 0xFF, sizeof nor);
    stj_init(0);
    panel = PANEL_DEFAULT;
    fm1_ms = 100000;
    sv_boot();
    stj_look();
    stj_splash();
    shot("0-start");
    su.touch = fm1_ms;
    ms(50);
    shot("1-stopped");
    check("the screen is the list of songs", su.shown == 99 && su.song == 0 && su.now == 0);
    check("stopped after power-on, Big Rock", !song.playing && stj.mood == 0);
    check("stopped: HOME and PLAY lit, what needs the music dark", led(LED(B_HOME), 1200) == 1 && led(LED(B_PLAY), 1200) == 1 &&
          !led(LED(B_SCL), 600) && !led(LED(B_ENV), 600) && !led(LED(B_LFO), 600) && !led(LED(B_ARP), 600) && !led(LED(B_GLO), 100) && !led(LED(B_EDIT), 100));
    check(".. SAVE, SEQ, REC and FX glow", led(LED(B_SEQ), 100) == 2 && led(LED(B_SAVE), 100) == 2 && led(LED(B_FX), 100) == 2 && led(LED(B_REC), 100) == 2);
    check(".. no light on the keys: nothing plays", !led(LED(B_OCTUP), 200) && !led(LED(B_OCTDN), 200) && !lit_keys());
    {   /* what needs the music says so, and changes nothing */
        static const uint8_t B[8] = {B_EDIT, B_HOME, B_SCL, B_ENV, B_LFO, B_GLO, B_ARP, B_OCTUP}, F[8] = {FP_EDIT, FP_HOME, FP_SCL, FP_ENV, FP_LFO, FP_GLO, FP_ARP, FP_OCTUP};
        static const uint8_t E[5] = {EN_K1, EN_K2, EN_K3, EN_K4, EN_ALGO}, G[5] = {FP_K1, FP_K2, FP_K3, FP_K4, FP_ALGO};
        stj_song_t a, b;
        char n[40];
        sv_take(&a);
        for (i = 0, k = 1; i < 8u; i++) { press(B[i]); k &= su.open == SUM_FIRST && su.first == F[i]; snprintf(n, sizeof n, "42-first-%u", F[i]); shot(n); }
        for (i = 0; i < 5u; i++) { turn(E[i], 1); k &= su.open == SUM_FIRST && su.first == G[i]; snprintf(n, sizeof n, "42-first-%u", G[i]); shot(n); }
        press(B_OCTDN); k &= su.first == FP_OCTDN; shot("42-first-14");
        key(5); k &= su.first == FP_KEYS && su.open == SUM_FIRST; shot("42-first-4");
        check("a knob, a key, an effect while stopped: PLAY first, each its own words", k);
        sv_take(&b);
        check(".. and nothing changes", !memcmp(&a, &b, sizeof a) && !stj_rq.act && !stj_rq.lift && !stj_rq.edit && !stj_rq.wob && !song.playing);
        ms(3600);
        check(".. the list comes back", su.open == SUM_NONE);
        press(B_SCL); turn(EN_PRESET, 1);
        check(".. or at once with PRESETS", su.open == SUM_NONE && su.song == 4);
        turn(EN_PRESET, -5);
        check("the list stops at its top", su.song == 0);
        turn(EN_SELECT, 6);
        check("SELECT moves it too, past a group's name", su.song == 1);
        ms(100);
        shot("1b-list");
        turn(EN_PRESET, 60);
        ms(100);
        shot("1c-list-end");
        check(".. and at the last song", su.song == 21 && !song.playing && stj.mood == 0);
        press(B_FX); ms(50); shot("1d-star");
        check("FX: a favourite", sv_bank.mark[21] == SV_STAR && su.msg);
        check(".. not in the flash at once", !memcmp(nor + 0xE8100, "\xff\xff\xff\xff", 4) && !memcmp(nor + 0xE9100, "\xff\xff\xff\xff", 4));
        press(B_FX); ms(50); shot("1e-never");
        check(".. again: never by itself", sv_bank.mark[21] == SV_NEVER);
        ms(3000);
        check(".. written a moment later, no words about it", !sv_wait && !su.msg && !memcmp(nor + 0xE8100, &sv_bank, sizeof sv_bank));
        shot("1f-never-marked");
        press(B_FX);
        check(".. and no mark", !sv_bank.mark[21]);
        turn(EN_PRESET, -60);
        sv_bank.mark[4] = SV_STAR; sv_bank.mark[8] = SV_NEVER; ms(2000); shot("guide-list");
        turn(EN_PRESET, 1); ms(100); shot("1g-marks");
        sv_bank.mark[4] = sv_bank.mark[8] = 0; turn(EN_PRESET, -5);
    }
    /* what starts by itself */
    for (i = 0; i < 400u; i++) for (k = 0, was = 0; k < 1u; k++) {
        uint32_t v; for (v = 0; v < STJ_NMOOD; v++) sv_bank.mark[v] = v % 3u ? SV_NEVER : v % 2u;
        v = sl_any(i * 2654435761u >> 4, 0, 255); if (v % 3u || v >= STJ_NMOOD) bad++, printf("FAIL a song that never starts by itself did: %u\n", v);
        v = sl_any(i * 2654435761u >> 4, 120, 0); if (v != 255u && (!v || v % 3u || abs((int)STJ_MOOD[v].bpm - 120) > 21)) bad++, printf("FAIL autoplay would go to %u\n", v);
        for (v = 0; v < STJ_NMOOD; v++) sv_bank.mark[v] = SV_NEVER;
        if (sl_any(i, 0, 255) >= STJ_NMOOD) bad++, printf("FAIL all marked never: nothing to start\n");
    }
    memset(sv_bank.mark, 0, sizeof sv_bank.mark);
    {   uint32_t seen = 0, v; for (i = 0; i < 2000u; i++) { stj_begin(i * 2654435761u ^ i << 7); seen |= 1u << su.now; if (stj.mood != su.now || song.playing) bad++, printf("FAIL the start\n"); }
        check("the start: every song can come", seen == (1u << STJ_NMOOD) - 1u); (void)v; }
    stj_mood(0); su.now = su.song = 0; sv_mark(); sv_wait = 0; ms(100);
    press(B_PLAY);
    ms(2100);
    check("PLAY starts", song.playing);
    check("playing: PLAY green, HOME lit, ARP dark", led(LED_PLAY_GREEN, 1200) == 1 && led(LED(B_HOME), 1200) == 1 && !led(LED(B_ARP), 1200));
    i = led(LED(B_FX), 4 * 60000u / (uint32_t)song.g[G_BPM]);
    check(".. FX pulses on the beat", i == 3 && led_n >= 7 && led_n <= 9);
    check(".. SCL, ENV, LFO too", led(LED(B_SCL), 1200) == 3 && led(LED(B_ENV), 1200) == 3 && led(LED(B_LFO), 1200) == 3);
    shot("2-playing");
    was = stj.cur[0];
    turn(EN_K1, 1);
    ms(300);
    check("the first click opens Beat and changes nothing", su.open == SUM_BEAT && su.sel == 1 && su_beat(1) == was && stj.cur[0] == was);
    shot("3-menu-just-opened");
    check("GLO glows, dark hints are over", led(LED(B_GLO), 100) == 2 && led(LED(B_EDIT), 100) == 2);
    check(".. Beat has no keys: OCT+, OCT- and the keys dark", !led(LED(B_OCTUP), 60) && !led(LED(B_OCTDN), 60) && !lit_keys());
    turn(EN_K1, 3);
    check("three clicks: three places on, nothing chosen yet", su.sel == 4u && stj.cur[0] == was);
    ms(700);
    shot("4-menu-beat");
    check(".. nor after 0.7 s", stj.cur[0] == was);
    ms(1500);
    check("1.5 s without a turn: chosen, on the beat, menu closed", su.open == SUM_NONE && stj.cur[0] == su_beat(4));
    turn(EN_K1, 1);
    ms(4500);
    check("opened and left alone: closed, nothing changed", su.open == SUM_NONE && stj.cur[0] == su_beat(4));
    turn(EN_K3, 1);
    ms(250);
    turn(EN_K3, 60);
    check("the list stops at its end", su.sel == STJ_COUNT[2] - 1u);
    ms(300);
    shot("5-menu-chords");
    turn(EN_K3, -60);
    check(".. and at Off, its start", su.sel == 0u);
    ms(300);
    shot("6-menu-chords-off");
    turn(EN_K4, 1);
    check("another knob: the first choice counts, its own menu opens", su.open == SUM_LEAD);
    ms(250);
    turn(EN_K4, 1);
    ms(200);
    shot("7-menu-lead");
    check(".. Chords are off", stj.cur[2] == 0);
    ms(2000);
    turn(EN_K2, 1);
    ms(250);
    turn(EN_K2, 2);
    ms(200);
    shot("8-menu-bass");
    ms(2000);
    shot("9-chords-off");
    turn(EN_PRESET, 1);
    ms(250);
    turn(EN_PRESET, 1);
    ms(300);
    shot("10-menu-mood");
    ms(4000);
    for (k = 0, i = 1; k < 4u; k++) i &= stj.cur[k] == STJ_MOOD[1].pick[k];
    check("PRESETS: the next song in the list", stj.mood == 4 && su.now == 4);
    turn(EN_PRESET, 1); ms(250); turn(EN_PRESET, 5); ms(300); shot("10b-list-playing"); ms(4000);
    for (k = 0, i = 1; k < 4u; k++) i &= stj.cur[k] == STJ_MOOD[1].pick[k];
    check(".. Dark, with its own four", stj.mood == 1 && i);
    hold(B_GLO, 200);
    check("GLO held: the wobble", stj_rq.wob && led(LED(B_GLO), 60) == 1 && su.open == SUM_NONE);
    let(B_GLO);
    check(".. let go: over", !stj_rq.wob);
    hold(B_GLO, 100); hold(B_HOME, 50);
    check(".. HOME takes over", !stj_rq.wob);
    let(B_GLO); let(B_HOME); ms(2500);
    turn(EN_SELECT, 1);
    ms(250);
    was = (uint32_t)song.g[G_BPM];
    turn(EN_SELECT, 5);
    check("SELECT: five clicks faster", song.g[G_BPM] == (int32_t)was + 10);
    ms(100);
    shot("11-tempo");
    ms(2000);
    turn(EN_K2, 1);
    ms(250);
    turn(EN_K2, -3);
    ms(2000);
    turn(EN_ALGO, 1);
    ms(250);
    check("ALGORITHM: the first click shows Bass, the last knob turned", su.open == SUM_VOL && su.part == SUM_BASS && stj_mix_set[1].vol == STJ_VOL_DEF);
    turn(EN_ALGO, -4);
    ms(100);
    shot("12-volume");
    check(".. four clicks: four steps softer, only Bass", stj_mix_set[1].vol == STJ_VOL_DEF - 4u && stj_mix_set[0].vol == STJ_VOL_DEF);
    ms(2000);
    check(".. and it closes", su.open == SUM_NONE);
    hold(B_HOME, 100);
    turn(EN_K1, -9);
    turn(EN_K4, 6);
    ms(100);
    shot("13-sound");
    check("HOME held + KNOB: the sound of a part", su.open == SUM_SOUND && stj_mix_set[0].tone == -9 && stj_mix_set[3].tone == 6);
    let(B_HOME);
    check(".. letting go: closed, no question, nothing cleared", su.open == SUM_NONE && stj_mix_set[0].tone == -9);
    hold(B_HOME, 100);
    was = (uint32_t)song.g[G_BPM];
    turn(EN_SELECT, 3);
    ms(100);
    shot("13b-room-band");
    check("HOME held + SELECT: the band's room, not the tempo", su.open == SUM_ROOM && stj_space_set.band == 8 && song.g[G_BPM] == (int32_t)was);
    turn(EN_ALGO, -4);
    ms(100);
    shot("13c-room-lead");
    check(".. + ALGORITHM: the part touched last", su.open == SUM_ROOM && su.room == SUM_LEAD && stj_space_set.part[3] == 1 && stj_mix_set[3].vol == STJ_VOL_DEF);
    let(B_HOME);
    check(".. letting go: closed, no question", su.open == SUM_NONE);
    hold(B_HOME, 700);
    check("HOME held alone: the same screen", su.open == SUM_SOUND);
    let(B_HOME);
    check(".. letting go: no question", su.open == SUM_NONE);
    press(B_HOME);
    ms(300);
    shot("14-clear");
    check("HOME pressed: the question, nothing cleared yet", su.open == SUM_CLEAR && stj_mix_set[0].tone == -9);
    ms(2000);
    check(".. 2 s later: closed, nothing cleared", su.open == SUM_NONE && stj_mix_set[0].tone == -9 && stj_mix_set[1].vol == STJ_VOL_DEF - 4u);
    press(B_HOME);
    press(B_FX);
    check(".. another button: no, and it does its own thing", su.open == SUM_NONE && stj_mix_set[0].tone == -9 && (stj_rq.act & STJ_FILL_B || stj.fill));
    press(B_HOME);
    ms(500);
    press(B_HOME);
    ms(100);
    for (k = 0, i = 1; k < 4u; k++) i &= stj.cur[k] == STJ_MOOD[1].pick[k] && stj_mix_set[k].vol == STJ_VOL_DEF && !stj_mix_set[k].tone && stj_space_set.part[k] == STJ_SPACE_DEF && stj_space_set.band == STJ_SPACE_DEF;
    check("HOME HOME: the mood, its tempo, volumes and sounds as made", su.open == SUM_NONE && i && song.g[G_BPM] == STJ_MOOD[1].bpm && stj.mood == 1 && song.playing);
    ms(2000);
    while (stj.step != 1) ms(5);
    while ((stj.bar & 3u) != 1u || stj.step != 1) ms(5);
    su.msg = 0;
    press(B_LFO);
    press(B_LFO);
    check("LFO: nothing on the display while it waits", !su.msg && su.open == SUM_NONE);
    press(B_FX);
    ms(400);
    shot("15-lift-and-fill");
    check("LFO twice: waits for bar 1; FX Fill at once", stj_rq.lift == 2 && !stj.up && stj.fill);
    i = led(LED(B_LFO), 1040 * 3);                 /* (two blinks and a pause: 1040 ms) */
    check(".. its light: two blinks, a pause", i == 3 && led_n >= 11 && led_n <= 13);
    {
        uint32_t t = 0;
        while (stj_rq.lift && t++ < 2000) ms(5);
        check(".. it starts on bar 1", stj.up == 8 && !(stj.bar & 3u) && stj.step < 2);
    }
    check(".. up 4 semitones", stj.up == 8 && !stj_rq.lift);
    for (k = 0; k < 4u; k++) press(B_LFO);
    check("LFO four times: taken back", !stj_rq.lift);
    check(".. LFO blinks fast", led(LED(B_LFO), 1000) == 3 && led_n > 10);
    ms(8600);
    check(".. and after four bars the Lift ends", !stj.up);
    while (stj.step != 1) ms(5);
    press(B_ENV);
    press(B_SCL);
    check("ENV then SCL: the latest counts", (stj_rq.act & STJ_BAR_B) == STJ_STUT_B);
    check(".. SCL blinks fast while it waits", led(LED(B_SCL), 600) == 3 && led_n > 6);
    ms(1700);
    check("SCL: Stutter", stj.stut);
    ms(2200);
    check(".. ends", !stj.stut);
    while (stj.step != 1) ms(5);
    press(B_ENV);
    ms(2500);
    shot("16-tape");
    check("ENV: Tape stop", stj.tape);
    ms(2200);
    check(".. ends, still playing", !stj.tape && song.playing);
    turn(EN_K4, 1);
    ms(4500);
    {   /* the keys */
        uint32_t own = stj_kb[3].lit, a, b;
        for (a = 0; !(own >> a & 1u); a++) ;
        for (b = 0; (own >> b & 1u) || !stj_fits(3, b); b++) ;
        key(a);
        check("a lit key: out of the pattern, its light goes", stj_kb[3].lit == (own & ~(1u << a)) && lit_keys() == stj_kb[3].lit);
        key(b);
        check("a dark key that fits: in", stj_kb[3].lit == ((own & ~(1u << a)) | 1u << b) && lit_keys() == stj_kb[3].lit);
        shot("17-your-notes");
        for (b = 0; stj_fits(3, b); b++) ;
        key(b);
        check("training wheels: a key that does not fit lights a neighbour that does", !(stj_kb[3].lit >> b & 1u));
        press(B_OCTDN);
        shot("17b-wheels-off");
        check("OCT-: the wheels off, its light on", stj_rq.free && led(LED(B_OCTDN), 100) == 1 && !led(LED(B_OCTUP), 100));
        key(b);
        check(".. exactly the key pressed", stj_kb[3].lit >> b & 1u);
        press(B_OCTUP);
        check("OCT+: the wheels on, the crazy note moves", !stj_rq.free && !(stj_kb[3].lit >> b & 1u) && led(LED(B_OCTUP), 100) == 1);
    }
    fm1_in.buttons = 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP];
    ms(100);
    h_released = fm1_in.buttons;
    fm1_in.buttons = 0;
    ms(100);
    check("OCT- and OCT+ together (update mode): nothing else", !stj_rq.free);
    /* the stairs */
    ms(2000);
    press(B_ARP);
    check("ARP without the stairs: a hint", su.msg && su.open == SUM_NONE && !stj_rq.arp[3]);
    was = stj.snd[3];
    turn(EN_K4, 1);
    ms(250);
    turn(EN_K4, 40);
    ms(200);
    shot("17c-menu-stairs");
    ms(2300);
    check("the last choice: Stairs ARP, the sound stays", stj_arp(3) && stj.snd[3] == was);
    ms(1700);
    shot("17d-stairs");
    {   uint32_t b = stj_kb[3].lit, o = lit_keys(), c, t, on = 0;
        check(".. its keys: the notes that played before", b && o == b && stj_count(stj_kb[3].base) >= 2);
        for (t = 0; t < 1200; t++) { ms(5); if (stj.n[3] && stj.step > 1) { c = stj_key_of(3, (int32_t)stj.note[3][0] * 2 - stj.up); on += !(stj_kb[3].lit >> c & 1u); } }
        check(".. a note that sounds has its light", !on);
    }
    check(".. ARP pulses", led(LED(B_ARP), 1500) == 3 && led_n < 10);
    press(B_ARP);
    shot("17e-arp");
    check("ARP: the screen shows the way it goes, nothing changes", su.open == SUM_ARP && stj_rq.arp[3] == ARP_UP);
    press(B_ARP);
    check(".. again: the next way", su.open == SUM_ARP && stj_rq.arp[3] == ARP_DOWN);
    press(B_ARP);
    press(B_ARP);
    ms(50);
    shot("17f-arp-skip");
    check(".. Skip", stj_rq.arp[3] == ARP_SKIP && !stj_rq.speed[3]);
    hold(B_ARP, 700);
    shot("17g-arp-x2");
    check("ARP held: x2, the same way", stj_rq.arp[3] == ARP_SKIP && stj_rq.speed[3] == 1 && !stj_rq.speed[2]);
    let(B_ARP);
    check(".. letting go changes nothing", stj_rq.arp[3] == ARP_SKIP && stj_rq.speed[3] == 1);
    hold(B_ARP, 700);
    shot("17i-arp-x4");
    let(B_ARP);
    check(".. held again: x4", stj_rq.arp[3] == ARP_SKIP && stj_rq.speed[3] == 2);
    ms(3200);
    shot("17h-stairs-x2");
    check(".. and the screen closes", su.open == SUM_NONE);
    hold(B_ARP, 900);
    let(B_ARP);
    check("ARP held with the screen closed: it only shows the speed", su.open == SUM_ARP && stj_rq.speed[3] == 2 && stj_rq.arp[3] == ARP_SKIP);
    hold(B_ARP, 700);
    let(B_ARP);
    check(".. and again: back to x1", !stj_rq.speed[3]);
    press(B_ARP);
    press(B_ARP);
    check(".. Random, and round again", stj_rq.arp[3] == ARP_UP);
    {   uint32_t b = stj_kb[3].lit, a, c;
        while (stj.step != 2) ms(5);
        b = stj_kb[3].lit; for (a = 0; !(b >> a & 1u); a++) ; key(a); c = stj_kb[3].lit;
        check("a lit key: out, the others stay", c == (b & ~(1u << a)));
        while (stj.step != 2) ms(5);
        b = stj_kb[3].lit; key(a); c = stj_kb[3].lit;
        check(".. a dark one: one more note", (c & b) == b && stj_count(c) == stj_count(b) + 1u);
    }
    turn(EN_K1, 1);
    ms(4500);
    key(4);
    check("Beat's turn: a key says which knob", su.msg != 0);
    ms(2000);
    ms(57000);
    check("a minute without a touch: not yet", su.open == SUM_NONE);
    ms(4000);
    shot("18-star");
    check(".. the star", su.open == SUM_STAR && song.playing);
    ms(10000);
    shot("19-credits");
    check(".. the version and credits", su.open == SUM_ABOUT);
    ms(10000);
    check(".. the star again", su.open == SUM_STAR);
    press(B_FX);
    check(".. a touch: back, and the button works", su.open == SUM_NONE && (stj_rq.act & STJ_FILL_B || stj.fill));
    press(B_PLAY);
    check("PLAY while the band plays: the big ending", song.playing && (stj.end || (stj_rq.act & STJ_END_B)));
    ms(6000);
    check(".. it stops by itself", !song.playing);
    press(B_SCL);
    press(B_LFO);
    check("SCL, LFO while stopped: a hint, nothing kept", su.open == SUM_FIRST && !stj_rq.act && !stj_rq.lift);
    hold(B_PLAY, 300);
    check("PLAY down while stopped: not yet", !song.playing && su.open == SUM_NONE);
    let(B_PLAY);
    ms(50);
    check(".. let go: it starts", song.playing);
    press(B_PLAY);
    check(".. pressed again at once: no ending", !stj.end && !(stj_rq.act & STJ_END_B));
    ms(3000);
    hold(B_PLAY, 2500);
    check("PLAY held while the band plays: the big ending, no list", su.open == SUM_NONE && (stj.end || !song.playing));
    let(B_PLAY);
    ms(6000);
    check(".. it stops", !song.playing);

    /* EDIT */
    press(B_PLAY); ms(1500);
    press(B_HOME); press(B_HOME); ms(200);
    was = stj_beat_lit(0);
    press(B_EDIT);
    ms(100);
    shot("21-edit-kick");
    check("EDIT: the kick, nothing changed", su.open == SUM_EDIT && su.edit == 1 && stj_beat_lit(0) == was && !stj_beat_mine());
    {
        uint32_t w = 0, st = 0;
        for (k = 0; k < 27u; k++) if (0x5AD5AD5u >> k & 1u) { w |= (was >> st & 1u) << k; st++; }
        check(".. the white keys show it", lit_keys() == w && !led(LED(B_OCTUP), 60) && led(LED(B_EDIT), 60) == 1);
    }
    key(1);
    check(".. a black key does nothing", stj_beat_lit(0) == was);
    key(2);
    check(".. a white key: a hit more", stj_beat_lit(0) == (was | 2u));
    key(0);
    check(".. or one less", stj_beat_lit(0) == ((was | 2u) & ~1u));
    press(B_EDIT);
    key(4);
    ms(50);
    shot("22-edit-snare");
    check("EDIT again: the snare", su.edit == 2 && (stj_beat_lit(1) >> 2 & 1u) && stj_beat_lit(0) == ((was | 2u) & ~1u));
    press(B_EDIT);
    ms(50);
    shot("23-edit-hihat");
    press(B_EDIT);
    check(".. the hi-hat, and round again", su.edit == 1);
    press(B_FX);
    check(".. FX works, EDIT stays", su.open == SUM_EDIT && (stj.fill || stj_rq.act));
    turn(EN_K2, 1);
    check("another knob: on to the bass, the beat stays", su.open == SUM_BASS && !su.edit && !stj_rq.edit && stj_beat_mine() == 3 && lit_keys() == stj_kb[1].lit);
    ms(4500);
    shot("24-your-hits");
    press(B_EDIT);
    check("EDIT later: the kick first", su.edit == 1);
    turn(EN_K1, 1); ms(250); turn(EN_K1, 2); ms(2500);
    check("a new beat: as it was made", !stj_beat_mine() && stj.cur[0] == su_beat(3));
    turn(EN_K1, 1); ms(250); turn(EN_K1, -9); ms(2500);
    press(B_EDIT); key(0); key(14);
    check("a beat from nothing", !stj.cur[0] && stj_beat_lit(0) == 0x101u);
    ms(1000);
    turn(EN_K4, 1); ms(4500);
    shot("25-your-beat");
    turn(EN_ALGO, 1); ms(4500);

    /* SAVE */
    press(B_PLAY); ms(7000);
    check("stopped", !song.playing);
    hold(B_PLAY, 2500); let(B_PLAY);
    shot("25b-no-songs");
    check("PLAY held 2 s, no songs yet: to the end of the list, nothing starts", su.open == SUM_NONE && su.song == 21 && !song.playing);
    ms(2000);
    turn(EN_PRESET, -60); while (su.song != su.now) turn(EN_PRESET, 1);
    press(B_SAVE);
    shot("26-save");
    check("SAVE: the list, the first empty place", su.open == SUM_SAVE && su.sel == 0 && !sv_used());
    turn(EN_SELECT, -1);
    shot("27-save-cancel");
    check(".. SELECT the other way: Cancel", su.sel == SV_N);
    press(B_SAVE);
    check(".. SAVE there: nothing saved", su.open == SUM_NONE && !sv_used());
    press(B_SAVE); press(B_SAVE);
    ms(50);
    shot("28-saved");
    check("SAVE twice: saved, and it is the song now", su.now == STJ_SAVED && su.open == SUM_SAVED && sv_used() == 1 && sv_bank.s[0].used);
    printf("     (its name: %s)\n", sv_bank.s[0].name);
    check(".. and written", !sv_wait && in_nor());
    check(".. nothing unsaved", !sv_unsaved());
    ms(4000);
    shot("28b-saved-in-list");
    {
        stj_song_t one = sv_bank.s[0], now;
        press(B_PLAY); ms(1000);
        turn(EN_PRESET, 1); ms(250); turn(EN_PRESET, 5); ms(5000);
        check("another mood as it was made: nothing to lose", !sv_unsaved());
        turn(EN_K4, 1); ms(250); turn(EN_K4, 40); ms(2500);
        press(B_ARP); press(B_ARP); hold(B_ARP, 700); let(B_ARP); key(3); key(9);
        check("the stairs with his own keys: unsaved", sv_unsaved() && stj_rq.speed[3] == 1);
        ms(3300);
        press(B_SAVE); press(B_SAVE);
        shot("29-saved-playing");
        check("SAVE while the band plays: kept, not written yet", sv_used() == 2 && sv_wait && song.playing);
        check(".. SAVE blinks", led(LED(B_SAVE), 800) == 3);
        press(B_PLAY); ms(9000);
        check(".. written after it stops, never while it plays", !sv_wait && !wrote_playing && in_nor());
        sv_take(&now);
        check(".. it is the song", !memcmp(&now, &sv_bank.s[1], SV_HEARD) && now.pick[3] == STJ_ARP_PICK);
        printf("     (its name: %s)\n", sv_bank.s[1].name);
        press(B_SAVE); turn(EN_SELECT, -2); press(B_SAVE);
        shot("30-replace");
        check("a full place: the question", su.open == SUM_REPLACE && su.sel == 0);
        ms(6500);
        check(".. left alone: nothing replaced", su.open == SUM_NONE && !memcmp(&one, &sv_bank.s[0], sizeof one));

        /* open */
        stj_mix_set[1].tone = 12;
        ms(200);
        hold(B_PLAY, 1200);
        shot("31-holding");
        check("PLAY held while stopped: it says what comes", su.open == SUM_NONE && su.msg && !song.playing);
        ms(1200);
        shot("32-open");
        check(".. 2 s: the saved songs", su.song == STJ_SAVED);
        let(B_PLAY);
        check(".. letting go starts nothing", !song.playing);
        press(B_FX);
        check(".. FX marks one of them", sv_bank.mark[STJ_SAVED] == SV_STAR);
        press(B_PLAY);
        shot("33-not-saved");
        check("PLAY: his song is not saved, the question", su.open == SUM_LOSE && !song.playing && stj_mix_set[1].tone == 12);
        ms(6500);
        check(".. left alone: he keeps it", su.open == SUM_NONE && stj_mix_set[1].tone == 12);
        turn(EN_PRESET, 1); press(B_PLAY); ms(300);
        check("the song that was playing goes on as he left it, no question", song.playing && stj_mix_set[1].tone == 12 && su.now == STJ_SAVED + 1u);
        ms(1000); press(B_PLAY); ms(9000);
        turn(EN_PRESET, -1); press(B_PLAY); press(B_PLAY);
        ms(300);
        shot("34-opened");
        sv_take(&now);
        check("PLAY again: the first song, and it plays", song.playing && su.open == SUM_NONE && !memcmp(&now, &one, SV_HEARD) && stj_beat_lit(0) == 0x101u);
        ms(3000);
        press(B_PLAY); ms(9000);
        turn(EN_PRESET, 1); press(B_PLAY); ms(300);
        while (stj.bar & 3u) ms(5);
        sv_take(&now);
        check("the second song: the stairs, the speed, the keys", song.playing && !memcmp(&now, &sv_bank.s[1], SV_HEARD) && stj_arp(3) && stj_rq.speed[3] == 1 && stj_kb[3].base == (sv_bank.s[1].lit[3] & 0x7FFFFFFu));
        turn(EN_PRESET, 1); ms(250); turn(EN_PRESET, -1); ms(300); shot("34b-saved-while-playing"); ms(1300);
        check("another saved song while the band plays: it waits for the bar", stj_rq.swap || su.now == STJ_SAVED);
        ms(5000); while (stj.bar & 3u) ms(5);
        sv_take(&now);
        check(".. and is there, the band plays on", song.playing && !stj_rq.swap && !memcmp(&now, &one, SV_HEARD));
        ms(1000); press(B_PLAY); ms(9000);
        check(".. stopped", !song.playing && su.song == STJ_SAVED);
        sv_wait = 1; ms(2500);                      /* (both copies the same now) */
        sv_wait = 1; ms(2500);

        /* the power goes, and comes */
        sv_boot();
        check("switched off and on: both are there", sv_used() == 2 && !memcmp(&one, &sv_bank.s[0], sizeof one));
        check(".. and the marks", sv_bank.mark[STJ_SAVED] == SV_STAR && !sv_bank.mark[STJ_SAVED + 1u]);
        nor[0xE9100 + 40] ^= 0x55;
        sv_boot();
        check("the newest copy damaged: the one before it", sv_used() == 2 && !memcmp(&one, &sv_bank.s[0], sizeof one));
        {   /* the songs of 0.4: the same bank without the marks */
            uint8_t old[1848]; stj_song_t two = sv_bank.s[1];
            check("a bank of 0.4 is 1848 bytes", SV_OLD == sizeof old);
            memcpy(old, &sv_bank, sizeof old); st_save(OBJ_SONGS, old, sizeof old); sv_boot();
            check("the songs of 0.4 are there, nothing marked", sv_used() == 2 && !memcmp(&two, &sv_bank.s[1], sizeof two) && !sv_bank.mark[STJ_SAVED]);
        }
        sv_bank.mark[STJ_SAVED + 3u] = SV_NEVER;
        for (i = 0; i < SV_N; i++) { stj_surprise(i % STJ_NMOOD, i * 2654435761u); ms(20); stj_mix_set[i % 4u].tone = (int8_t)(i % 25u) - 12; stj_space_set.band = (uint8_t)(i % 11u); sv_save(i); printf("%s%s", i ? ", " : "     (names: ", sv_bank.s[i].name); }
        printf(")\n");
        check("a new song in a place: the old one's mark is gone", !sv_bank.mark[STJ_SAVED + 3u]);
        ms(3000);
        for (i = 0, k = 1; i < SV_N * SV_N; i++) k &= i / SV_N == i % SV_N || strcmp(sv_bank.s[i / SV_N].name, sv_bank.s[i % SV_N].name);
        check("twenty songs, twenty names", sv_used() == SV_N && k);
        {   /* the start with saved songs; a song in another key than its mood's (autoplay) keeps it */
            uint32_t mine = 0, bad0 = bad, home; stj_song_t now0;
            for (i = 0; i < 60u; i++) {
                stj_begin(i * 2654435761u ^ i << 9); ms(60);
                if (su.now >= STJ_SAVED) { mine++; sv_take(&now0); if (memcmp(&now0, &sv_bank.s[su.now - STJ_SAVED], SV_HEARD) || song.playing) bad++; }
                if (sv_unsaved()) bad++;
            }
            check("the start: a saved song too, as it was saved, nothing to lose", mine > 5u && mine < 55u && bad == bad0);
            stj_mood(7); home = (STJ_MOOD[7].home + 5u) % 12u; stj.home = (uint8_t)home; ms(20); sv_save(4); stj_mood(3); ms(20);
            sv_open(4); ms(60); sv_take(&now0);
            check("a song in another key comes back in it", stj.home == home && !memcmp(&now0, &sv_bank.s[4], SV_HEARD));
            stj_rq.play = 2; ms(50); su.now = su.song = STJ_SAVED + 4u; ms(3000);
        }
        press(B_SAVE);
        check("all places full: the first one", su.open == SUM_SAVE && su.sel == 0);
        for (i = 0; i <= SV_N; i++) turn(EN_SELECT, 1);
        check(".. the list goes round", su.sel == 0);
        turn(EN_SELECT, 7);
        ms(50);
        shot("35-save-full");
        press(B_HOME);
        check("HOME: out of the list, no question", su.open == SUM_NONE);
        for (i = 0; i < SV_N; i++) { su.song = (uint8_t)(STJ_SAVED + i); ms(20); if (i % 5u == 4u) { char n[40]; snprintf(n, sizeof n, "35b-list-saved-%u", i); shot(n); } }
        {   uint32_t w, x; char a[10]; for (k = 0; k < 5u; k++) for (i = 0; sv_word(a, k < 4u ? SV_WORD[k] : SV_MOOD, i); i++) ; 
            for (w = i = 0, x = 1; i <= sizeof SV_MOOD - 1u; i++) { if (SV_MOOD[i] == ' ' || !SV_MOOD[i]) { w++; x &= i - k <= 7u || w == 1; k = i + 1u; } }
            for (k = 0; k < 4u; k++) { const char *p, *q; for (p = q = SV_WORD[k]; ; p++) if (*p == ' ' || !*p) { x &= p - q <= 7; q = p + 1; if (!*p) break; } }
            check("a short word for every mood, none too long", w == STJ_NMOOD && x); }
        nor_fail = 1; sv_wait = 1; ms(100); nor_fail = 0;
        check("the flash fails: it says so, the songs stay", su.msg && sv_used() == SV_N);
        check("nothing else in the flash is touched", !nor_bad && !wrote_playing);
        for (k = 0; k < 4u; k++) { uint32_t n = 1; const char *p; for (p = SV_WORD[k]; *p; p++) n += *p == ' '; if (n != STJ_REAL[k]) { printf("     knob %u: %u words, %u choices\n", k, n, STJ_REAL[k]); bad++; } }
    }

    /* autoplay */
    ms(3000);
    turn(EN_PRESET, -60); press(B_PLAY); if (su.open == SUM_LOSE) press(B_PLAY); ms(1000); press(B_PLAY); ms(12000);
    check("Big Rock again, stopped", !song.playing && su.now == 0 && su.song == 0);
    sv_bank.mark[0] = SV_NEVER;
    press(B_SEQ);
    ms(100);
    shot("36-autoplay");
    check("SEQ while stopped: it plays, by itself", song.playing && stj_rq.autop && su.open == SUM_AUTO);
    check(".. a song marked never: the next one instead", su.now == 4 && stj.mood == 4);
    ms(6000);
    check(".. the star after 5 s", su.open == SUM_STAR && stj_rq.autop);
    ms(5000);
    check(".. the version and credits", su.open == SUM_ABOUT);
    for (i = 0; i < 4000 && su.open != SUM_AUTO; i++) ms(5);
    ms(50);
    shot("37-autoplay-news");
    check(".. something new, and what it is", su.open == SUM_AUTO && stj.auton);
    hold(B_REC, 700);
    shot("40-help-autoplay");
    let(B_REC);
    check("REC held: autoplay goes on", stj_rq.autop && !su.help);
    press(B_SEQ);
    check("SEQ again: off, the band plays on", !stj_rq.autop && song.playing && su.open == SUM_NONE);
    press(B_SEQ); ms(1000); turn(EN_K2, 1);
    check("a knob: off, and its menu", !stj_rq.autop && su.open == SUM_BASS);
    ms(4500);
    press(B_SEQ); ms(7000); press(B_FX);
    check("FX: off, and a Fill", !stj_rq.autop && su.open == SUM_NONE && (stj.fill || stj_rq.act));
    press(B_SEQ); ms(7000); key(5);
    check("a key: off", !stj_rq.autop);

    {   /* half a minute on: another song, in the same key, the tempo on its way before */
        uint32_t key0, t, from, now0, slow = 0; int32_t last;
        turn(EN_PRESET, 1); ms(250); turn(EN_PRESET, 60); turn(EN_PRESET, -60); turn(EN_PRESET, 14); ms(5000);
        press(B_SEQ); ms(500);
        key0 = stj.home; now0 = su.now; from = (uint32_t)song.g[G_BPM]; last = (int32_t)from;
        for (t = 0; t < 14000 && su.now == now0; t++) { ms(5); slow += abs(song.g[G_BPM] - last) > 2 && su.now == now0; last = song.g[G_BPM]; }
        printf("     (autoplay: %u -> %u after %.0f s, %u -> %d BPM)\n", now0, su.now, t * .005, from, song.g[G_BPM]);
        check("autoplay slips into another song", su.now != now0 && t * 5 >= 30000 && song.playing && stj_rq.autop && su.song == su.now);
        check(".. in the key that played, the tempo eased", stj.home == key0 && !slow && song.g[G_BPM] == (su.now < STJ_SAVED ? STJ_MOOD[su.now].bpm : sv_bank.s[su.now - STJ_SAVED].bpm));
        ms(50); shot("37b-autoplay-new-song");
        ms(300); check(".. nothing of his is lost by it", !sv_unsaved());
        press(B_SEQ);
    }

    /* help */
    hold(B_REC, 700);
    shot("38-help-main-1");
    check("REC held: help", su.help && led(LED(B_REC), 60) == 1);
    for (i = 2; i <= 8u; i++) { char n[40]; ms(4000); snprintf(n, sizeof n, "38-help-main-%u", i); shot(n); }
    let(B_REC);
    check(".. let go: back", !su.help && su.open == SUM_NONE);
    press(B_REC);
    check("REC tapped: hold it", su.msg != 0);
    turn(EN_K2, 1); ms(300); turn(EN_K2, 2);
    was = su.sel;
    hold(B_REC, 6000);
    check("help in a menu: it waits", su.open == SUM_BASS && su.sel == was);
    let(B_REC);
    ms(500);
    check(".. and is still there after", su.open == SUM_BASS);
    ms(1500);
    check(".. until its time is up", su.open == SUM_NONE);
    for (i = 0; i < SUM_NONE; i++) {               /* .. of every screen */
        char n[40];
        if (i == SUM_SAVED || i == SUM_FIRST || i == SUM_DESK || i == SUM_STAR || i == SUM_ABOUT || i == SUM_AUTO) continue;
        su.open = (uint8_t)i; su.help = 1; su.force = 1; stj_draw(0);
        snprintf(n, sizeof n, "39-help-%02u", i); shot(n);
        check("help for it", su_help_of() != HP_BAND);
    }
    su.open = SUM_NONE; song.playing = 0; su.help = 1;
    for (i = 0; i < 3u; i++) { char n[40]; su.help_t = fm1_ms - i * SU_PAGE; stj_draw(0); snprintf(n, sizeof n, "39b-help-list-%u", i); shot(n); }
    song.playing = 1;
    su.help = 0;
    for (i = 0; i < HP_N; i++) for (k = 0; k < 4u && SU_HELP[i].line[k].what; k++) {
        const su_line_t *l = &SU_HELP[i].line[k];
        if (text_w(&AF_B, l->what) > 228 || (l->key && text_w(&AF_B, l->key) > 222)) { bad++; printf("FAIL help too wide: %s\n", l->what); }
    }

    /* the desk */
    ms(1000);
    sv_take(&stj_in);
    press(B_PLAY); press(B_PLAY); press(B_PLAY);
    ms(100);
    shot("41-desk");
    check("three taps: quiet", su.open == SUM_DESK && !song.playing);
    { stj_song_t now; int32_t o[2 * CTL], top = 0; for (i = 0; i < 400; i++) { stj_out(o, CTL); for (k = 0; k < 2 * CTL; k++) top = abs(o[k]) > top ? abs(o[k]) : top; }
      for (i = k = 0; i < FM1_NCOL; i++) k |= fm1_led[i] | fm1_led_dim[i] | fm1_led_mid[i];
      check(".. not a sound, not a light", !top && !k);
      ms(70000);
      check(".. it stays", su.open == SUM_DESK);
      press(B_FX); sv_take(&now);
      check(".. any button: back, the song as it was", su.open == SUM_NONE && !stj_rq.hush && !memcmp(&now, &stj_in, SV_HEARD)); }
    press(B_PLAY); ms(100); check(".. and it plays", song.playing);
    ms(2000);
    stj_draw(3);
    shot("20-update");
    ms(50);
    su.help = 0;
    for (i = 0; i < 5u; i++)                       /* every name in every menu */
        for (su.open = (uint8_t)i, su.moved = 1, su.sel = 0; su.sel < (i < 4u ? STJ_COUNT[i] : sl_rows()); su.sel++) { su.t = fm1_ms; stj_draw(0); }
    for (i = 0; i < STJ_NMOOD; i++) { su.open = SUM_NONE; stj_rq.mood = (uint8_t)i; stj_draw(0); if (i == 24 || i == 12) shot(i == 24 ? "43-long-name" : "43-long-name-2"); }
    stj_rq.mood = STJ_NONE;
    if (cut) printf("     (cut: %s)\n", cut_s);
    check("no text is cut on any screen", !cut);
    su.open = SUM_NONE;
    stj_draw(0);
    rows = 0;
    for (i = 0; i < 20u; i++) stj_draw(0);
    check("nothing changes: nothing is drawn", rows == 0);
    printf(bad ? "%d FAILED\n" : "screens and controls: all ok\n", bad);
    return bad != 0;
}
