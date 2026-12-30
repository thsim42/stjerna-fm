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
static void led_put(uint8_t *nl, uint32_t id, int on) { (void)nl; (void)id; (void)on; }
static void led_clear(uint8_t *nl, uint32_t id) { (void)nl; (void)id; }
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

int main(int argc, char **argv)
{
    uint32_t k, i, was;
    dir = argc > 1 ? argv[1] : ".";
    host_tracks_init();
    stj_init(0);
    panel = PANEL_DEFAULT;
    fm1_ms = 1000;
    stj_look();
    stj_splash();
    shot("0-start");
    ms(50);
    shot("1-stopped");
    check("stopped after power-on, Big Rock", !song.playing && stj.mood == 0);
    press(B_FX);
    check("Fill while stopped: a hint, nothing kept", su.msg && !stj_rq.act && !stj.fill);
    ms(2000);
    press(B_PLAY);
    ms(2100);
    check("PLAY starts", song.playing);
    shot("2-playing");
    was = stj.cur[0];
    turn(EN_K1, 1);
    ms(300);
    check("the first click opens Beat and changes nothing", su.open == SUM_BEAT && su.sel == was && stj.cur[0] == was);
    shot("3-menu-just-opened");
    turn(EN_K1, 3);
    check("three clicks: three places on, nothing chosen yet", su.sel == was + 3u && stj.cur[0] == was);
    ms(700);
    shot("4-menu-beat");
    check(".. nor after 0.7 s", stj.cur[0] == was);
    ms(1500);
    check("1.5 s without a turn: chosen, on the beat, menu closed", su.open == SUM_NONE && stj.cur[0] == was + 3u);
    turn(EN_K1, 1);
    ms(4500);
    check("opened and left alone: closed, nothing changed", su.open == SUM_NONE && stj.cur[0] == was + 3u);
    turn(EN_K3, 1);
    ms(250);
    turn(EN_K3, 40);
    check("the list stops at its end", su.sel == STJ_COUNT[2] - 1u);
    ms(300);
    shot("5-menu-chords");
    turn(EN_K3, -40);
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
    check("PRESETS: the Dark mood with its own four", stj.mood == 1 && i);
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
    turn(EN_K1, -3);
    turn(EN_K4, 6);
    ms(100);
    shot("13-sound");
    check("HOME held + KNOB: the sound of a part", su.open == SUM_SOUND && stj_mix_set[0].tone == -3 && stj_mix_set[3].tone == 6);
    let(B_HOME);
    check(".. letting go: closed, no question, nothing cleared", su.open == SUM_NONE && stj_mix_set[0].tone == -3);
    hold(B_HOME, 700);
    check("HOME held alone: the same screen", su.open == SUM_SOUND);
    let(B_HOME);
    check(".. letting go: no question", su.open == SUM_NONE);
    press(B_HOME);
    ms(300);
    shot("14-clear");
    check("HOME pressed: the question, nothing cleared yet", su.open == SUM_CLEAR && stj_mix_set[0].tone == -3);
    ms(2000);
    check(".. 2 s later: closed, nothing cleared", su.open == SUM_NONE && stj_mix_set[0].tone == -3 && stj_mix_set[1].vol == STJ_VOL_DEF - 4u);
    press(B_HOME);
    press(B_FX);
    check(".. another button: no, and it does its own thing", su.open == SUM_NONE && stj_mix_set[0].tone == -3 && (stj_rq.act & STJ_FILL_B || stj.fill));
    press(B_HOME);
    ms(500);
    press(B_HOME);
    ms(100);
    for (k = 0, i = 1; k < 4u; k++) i &= stj.cur[k] == STJ_MOOD[1].pick[k] && stj_mix_set[k].vol == STJ_VOL_DEF && !stj_mix_set[k].tone;
    check("HOME HOME: the mood, its tempo, volumes and sounds as made", su.open == SUM_NONE && i && song.g[G_BPM] == STJ_MOOD[1].bpm && stj.mood == 1 && song.playing);
    ms(2000);
    while (stj.step != 1) ms(5);
    press(B_LFO);
    press(B_LFO);
    press(B_FX);
    ms(400);
    shot("15-lift-and-fill");
    check("LFO twice: Lift more, waits for the bar; FX Fill", stj_rq.lift == 2 && !stj.up && stj.fill);
    ms(2200);
    check(".. up 4 semitones", stj.up == 8 && !stj_rq.lift);
    for (k = 0; k < 4u; k++) press(B_LFO);
    check("LFO four times: taken back", !stj_rq.lift);
    ms(4500);
    check(".. and the Lift ends", !stj.up);
    while (stj.step != 1) ms(5);
    press(B_ENV);
    press(B_ARP);
    check("ENV then ARP: the latest counts", (stj_rq.act & STJ_BAR_B) == STJ_STUT_B);
    ms(2300);
    check("ARP: Stutter", stj.stut);
    ms(2200);
    check(".. ends", !stj.stut);
    while (stj.step != 1) ms(5);
    press(B_ENV);
    ms(2500);
    shot("16-tape");
    check("ENV: Tape stop", stj.tape);
    ms(2200);
    check(".. ends, still playing", !stj.tape && song.playing);
    fm1_in.notes = 0x20;
    ms(300);
    shot("17-you-play");
    check("a key: you are the lead, and ALGORITHM's part", stj.guest && su.part == SUM_LEAD);
    fm1_in.notes = 0;
    ms(6000);
    check(".. and the lead comes back", !stj.guest);
    press(B_OCTUP);
    check("OCT+: the keys higher", song.octave == 1);
    fm1_in.buttons = 1u << panel.btn[B_OCTDN] | 1u << panel.btn[B_OCTUP];
    ms(100);
    h_released = fm1_in.buttons;
    fm1_in.buttons = 0;
    ms(100);
    check("OCT- and OCT+ together (update mode): no octave", song.octave == 1);
    press(B_OCTDN);
    check(".. then OCT- works as before", song.octave == 0);
    for (k = 0; k < 4u; k++) {
        static const uint8_t R[4] = {B_GLO, B_SEQ, B_SAVE, B_REC};
        ms(2000);
        press(R[k]);
        check("an unused button says so", su.msg != 0 && su.open == SUM_NONE);
    }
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
    hold(B_PLAY, 200);
    check("PLAY down: still playing", song.playing);
    let(B_PLAY);
    check("PLAY let go: it stops", !song.playing);
    press(B_ARP);
    press(B_LFO);
    check("ARP, LFO while stopped: a hint, nothing kept", su.msg && !stj_rq.act && !stj_rq.lift);
    hold(B_PLAY, 900);
    let(B_PLAY);
    check("PLAY held from a stop: it just starts", song.playing && !stj.end && !(stj_rq.act & STJ_END_B));
    ms(3000);
    hold(B_PLAY, 700);
    check("PLAY held: the big finish", song.playing && (stj.end || (stj_rq.act & STJ_END_B)));
    let(B_PLAY);
    ms(6000);
    check(".. it stops by itself", !song.playing);
    stj_draw(3);
    shot("20-update");
    ms(50);
    for (i = 0; i < 5u; i++)                       /* every name in every menu */
        for (su.open = (uint8_t)i, su.moved = 1, su.sel = 0; su.sel < su_count(i); su.sel++) { su.t = fm1_ms; stj_draw(0); }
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
