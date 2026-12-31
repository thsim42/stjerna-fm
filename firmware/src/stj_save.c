/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM: saved songs. Twenty places; a song is everything heard: the mood, the four parts, the keys and the hits he
 * changed, tempo, volumes and effects (stj_song_t, stj_song.c). Main loop only.
 *
 * All twenty sit in one flash sector, kept twice (storage.c: the older copy is written, so a power cut never loses more
 * than the last save). A flash write stops the sound for a moment: a song saved while the band plays is kept in RAM at once
 * and written when the music stops; the SAVE light blinks until then. */
#define SV_N 20u
#define SV_MAGIC 0x314A5453u                             /* "STJ1" */
static struct {
    uint32_t magic, n;                                   /* .. ; how many places, each sizeof(stj_song_t) */
    stj_song_t s[SV_N];
    uint8_t mark[STJ_SAVED + SV_N];                      /* the list's marks (stj_list.c): each mood, each place; since 0.5 */
} sv_bank __attribute__((section(".pool")));
_Static_assert(sizeof sv_bank <= 0xE00u, "the songs keep clear of the sector's update-record bytes (fm1_flash.h)");
static stj_song_t sv_clean;                              /* the song as it was started, opened or saved */
#define SV_OLD (8u + SV_N * sizeof(stj_song_t))          /* a bank of 0.4: no marks */
enum { SV_PLAIN, SV_STAR, SV_NEVER };                    /* a mark: none, a favourite, never by itself */
static uint8_t sv_wait;                                  /* still to be written: 1 a song, 2 marks (a moment after the last FX) */
static uint32_t sv_mark_t;                               /* .. that press */
static uint32_t sv_stop;                                 /* the music last played */
#define SV_HEARD (sizeof(stj_song_t) - sizeof sv_clean.name)   /* the bytes that make the sound: all before the name */

/* one short word for every choice, in the order of stj_data.c (tests/stj_ui.c counts them) */
static const char *const SV_WORD[4] = {
    "Off Big Heavy Garage Punk Gallop Dance Giant Jungle Robot Claps Crooked Stomp Shuffle Drive Party Cellar Surf Groove Moon "
    "Arena Walk Rocket Machine Quake Slow City Jump Trash Wave Street Orbit "
    "Glitter Factory Salsa Drop Velvet Brushes Pulse Train Loud Coin Huge Ticks Motor Runaway Thunder",
    "Off Bass Punk Heavy Deep Jump Walk Dark Gallop Fuzz Monster Boogie Neon Happy Dirty Surf Funk Space Fat Snap Squelch "
    "Disco Rumble Salsa Island Velvet Upright Cloud Boots Loud Pixel Cellos Cradle Motor Runaway Punch",
    "Off Guitar Riff Chug Punk Garage Clean Hits Organ Sky Choir Bent Monster Boogie Neon Party Noise Surf Funk Stars Warm "
    "Piano Brass Glass Crystal Strings Sunrise "
    "Disco Stab Salsa Island Velvet Jazz Harp Banjo Loud Pixel Movie Lullaby Motor Buzzsaw Thunder",
    "Off Solo Riff Hook Runs Song Hero Siren Talk Snake Bee Burn Blues Neon Sing Scream Twang Wah UFO Bells "
    "Glitter Acid Trumpet Island Velvet Vibes Voice Steel Shout Pixel Horns Chimes Motor Sneer Wild"};

/* .. and for every mood; no word is longer than 7 letters: three of them and a number fit a name */
static const char SV_MOOD[] = "Rock Dark Fast Weird Heavy Blues Night Party Garage Surf Funk Space Mirror House Salsa Hammock Velvet Smoky "
    "Cloud Dusty Kids Score Screen Sleepy Full Brakes Thunder";

/* the song as it is now; a choice that waits for the beat counts */
static void sv_take(stj_song_t *r)
{
    uint32_t k, wait;
    memset(r, 0, sizeof *r);
    fm1_irq_off();
    r->used = 1;
    r->mood = stj.mood;
    r->band = stj_space_set.band;
    r->free = (uint8_t)(stj_rq.free | (stj.home != STJ_MOOD[stj.mood].home ? (stj.home + 1u) << 1 : 0u));
    r->bpm = (uint8_t)song.g[G_BPM];
    for (k = 0; k < 4u; k++) {
        uint32_t c = stj_rq.pick[k] < STJ_COUNT[k] ? stj_rq.pick[k] : stj.cur[k];
        wait = c != stj.cur[k];
        r->pick[k] = (uint8_t)(c >= STJ_REAL[k] ? STJ_ARP_PICK : c);
        r->real[k] = (uint8_t)(c && c < STJ_REAL[k] ? c : stj.real[k]);
        r->vol[k] = stj_mix_set[k].vol;
        r->tone[k] = stj_mix_set[k].tone;
        r->space[k] = stj_space_set.part[k];
        r->arp[k] = stj_rq.arp[k];
        r->speed[k] = stj_rq.speed[k];
        r->lit[k] = !k || wait ? STJ_AS_MADE : stj_keep(k);
        if (!k && !wait) {
            memcpy(r->on, stj_bt.on, sizeof r->on);
            memcpy(r->off, stj_bt.off, sizeof r->off);
        }
    }
    fm1_irq_on();
}
static int sv_made(const stj_song_t *r)                  /* the mood just as it was made: nothing of his own in it */
{
    const stj_mood_t *m = &STJ_MOOD[r->mood];
    uint32_t k, x = r->bpm != m->bpm || r->band != STJ_SPACE_DEF;
    for (k = 0; k < 4u; k++)
        x |= r->pick[k] != m->pick[k] || r->vol[k] != STJ_VOL_DEF || r->tone[k] || r->space[k] != STJ_SPACE_DEF || r->lit[k] != STJ_AS_MADE;
    for (k = 0; k < 3u; k++)
        x |= r->on[k] | r->off[k];
    return !x;
}
static int sv_unsaved(void)                              /* would he lose something? */
{
    stj_song_t r;
    sv_take(&r);
    return memcmp(&r, &sv_clean, SV_HEARD) && !sv_made(&r);
}
static void sv_mark(void) { sv_take(&sv_clean); }        /* (the power-on song, before he touches it) */

/* ------------------------------------------------------------- names --- */
static uint32_t sv_word(char *b, const char *list, uint32_t i)   /* the i-th word of list into b; its length */
{
    uint32_t n = 0;
    for (; i && *list; list++)
        i -= *list == ' ';
    for (; *list && *list != ' '; list++)
        b[n++] = *list;
    b[n] = 0;
    return n;
}
static char sv_w[3][10];                                 /* a name's words: the mood, the furthest, the next */
static int32_t sv_far[2];                                /* .. how far those two are, 0 none */
static void sv_try(int32_t far, const char *list, uint32_t i)
{
    char x[10];
    sv_word(x, list, i);
    if (far <= sv_far[1] || str_eq(x, sv_w[0]) || str_eq(x, "Off"))
        return;
    if (sv_far[0] && str_eq(x, sv_w[1])) {               /* (no word twice) */
        sv_far[0] = far > sv_far[0] ? far : sv_far[0];
        return;
    }
    if (far <= sv_far[0]) {
        str_cpy(sv_w[2], x, sizeof sv_w[2]);
        sv_far[1] = far;
        return;
    }
    str_cpy(sv_w[2], sv_w[1], sizeof sv_w[2]);
    sv_far[1] = sv_far[0];
    str_cpy(sv_w[1], x, sizeof sv_w[1]);
    sv_far[0] = far;
}
/* the mood, then the two things furthest from how it was made, the furthest first: "Night Bells Echo" */
static void sv_name(stj_song_t *r, uint32_t slot)
{
    static const char *const OWN[4] = {"Beats", "Bass", "Chords", "Melody"}, *const LOUD[4] = {"Drums", "Bass", "Chords", "Lead"};
    const stj_mood_t *m = &STJ_MOOD[r->mood];
    uint32_t k, i, j, n, len = 0;
    sv_far[0] = sv_far[1] = 0;
    sv_word(sv_w[0], SV_MOOD, r->mood);
    for (i = 0; i < 4u; i++) {
        int32_t d;
        k = 3u - i;                                      /* (alike: the lead is heard first) */
        if (r->pick[k] == STJ_ARP_PICK)
            sv_try(64, "Stairs", 0);
        if (r->pick[k] != m->pick[k])
            sv_try(r->pick[k] == STJ_ARP_PICK ? 40 : k == 1u || !k ? 50 : 56, SV_WORD[k], r->pick[k] == STJ_ARP_PICK ? r->real[k] : r->pick[k]);
        if (r->lit[k] != STJ_AS_MADE && r->pick[k] != STJ_ARP_PICK)
            sv_try(58, OWN[k], 0);
        d = (int32_t)r->vol[k] - (int32_t)STJ_VOL_DEF;
        if (d > 0)
            sv_try(d * 9, LOUD[k], 0);
        else
            sv_try(-d * 5, "Soft", 0);
        d = r->tone[k];
        if (d > 0)
            sv_try(d * 6, "Bright", 0);
        else
            sv_try(-d * 6, "Dark", 0);
        d = (int32_t)r->space[k] - (int32_t)STJ_SPACE_DEF;
        if (d > 0)
            sv_try(d * 12, "Echo", 0);
        else
            sv_try(-d * 7, "Dry", 0);
    }
    for (n = 0, k = 0; k < 3u; k++)
        for (j = (uint32_t)r->on[k] | (uint32_t)r->off[k] << 16; j; j &= j - 1u)
            n++;
    if (n)
        sv_try((int32_t)(45u + (n > 10u ? 40u : n * 4u)), OWN[0], 0);
    {
        int32_t d = ((int32_t)r->bpm - (int32_t)m->bpm) * 160 / (int32_t)m->bpm;
        if (d > 0)
            sv_try(d, "Fast", 0);
        else
            sv_try(-d, "Slow", 0);
        d = (int32_t)r->band - (int32_t)STJ_SPACE_DEF;
        if (d > 0)
            sv_try(d * 14, "Echo", 0);
        else
            sv_try(-d * 10, "Room", 0);
    }
    memset(r->name, 0, sizeof r->name);
    for (i = 0; i < 1u + (sv_far[0] != 0) + (sv_far[1] != 0); i++) {
        if (i)
            r->name[len++] = ' ';
        for (j = 0; sv_w[i][j]; j++)
            r->name[len++] = sv_w[i][j];
    }
    for (n = 2; n < SV_N + 2u; n++) {                    /* taken: "Night Bells Echo 2" */
        for (k = 0; k < SV_N; k++)
            if (k != slot && sv_bank.s[k].used && str_eq(sv_bank.s[k].name, r->name))
                break;
        if (k == SV_N)
            return;
        r->name[len] = ' ';
        r->name[len + 1u] = (char)(n < 10u ? '0' + n : '0' + n / 10u);
        r->name[len + 2u] = (char)(n < 10u ? 0 : '0' + n % 10u);
        r->name[len + 3u] = 0;
    }
}

/* ------------------------------------------------------- the twenty places --- */
static int sv_good(stj_song_t *r)                        /* every value where it belongs (another version, a worn flash) */
{
    uint32_t k;
    if (r->used != 1u || r->mood >= STJ_NMOOD)
        return 0;
    for (k = 0; k < 4u; k++) {
        if (r->pick[k] >= STJ_REAL[k] && !(k >= 2u && r->pick[k] == STJ_ARP_PICK))
            r->pick[k] = STJ_MOOD[r->mood].pick[k];
        if (r->real[k] >= STJ_REAL[k])
            r->real[k] = STJ_MOOD[r->mood].pick[k];
        r->vol[k] = r->vol[k] > STJ_VOL_MAX ? STJ_VOL_DEF : r->vol[k];
        r->tone[k] = (int8_t)clamp(r->tone[k], -STJ_TONE_MAX, STJ_TONE_MAX);
        r->space[k] = r->space[k] > STJ_SPACE_MAX ? STJ_SPACE_DEF : r->space[k];
        r->arp[k] = (uint8_t)(r->arp[k] % ARP_N);
        r->speed[k] = (uint8_t)(r->speed[k] % 3u);
    }
    r->band = r->band > STJ_SPACE_MAX ? STJ_SPACE_DEF : r->band;
    r->free = r->free >> 1 > 12u ? r->free & 1u : r->free;
    r->bpm = (uint8_t)clamp(r->bpm, 60, 200);
    r->name[sizeof r->name - 1u] = 0;
    return 1;
}
static void sv_boot(void)
{
    uint32_t i;
    int n = -1;
    memset(&sv_bank, 0, sizeof sv_bank);
#if FELUCCA_FLASH
    if (flash_ok)
        n = st_load(OBJ_SONGS, &sv_bank, sizeof sv_bank);
#endif
    if ((n != (int)sizeof sv_bank && n != (int)SV_OLD) || sv_bank.magic != SV_MAGIC || sv_bank.n != SV_N)
        memset(&sv_bank, 0, sizeof sv_bank);
    sv_bank.magic = SV_MAGIC;
    sv_bank.n = SV_N;
    for (i = 0; i < SV_N; i++)
        if (!sv_good(&sv_bank.s[i]))
            memset(&sv_bank.s[i], 0, sizeof sv_bank.s[i]);
    for (i = 0; i < sizeof sv_bank.mark; i++)
        if (sv_bank.mark[i] > SV_NEVER || (i >= STJ_SAVED && !sv_bank.s[i - STJ_SAVED].used))
            sv_bank.mark[i] = SV_PLAIN;
    sv_mark();
}
static uint32_t sv_used(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < SV_N; i++)
        n += sv_bank.s[i].used;
    return n;
}
static uint32_t sv_first(void)                           /* the first empty place; none: the first */
{
    uint32_t i;
    for (i = 0; i < SV_N && sv_bank.s[i].used; i++)
        ;
    return i % SV_N;
}
static uint32_t sv_nth(uint32_t n)                       /* the place of the n-th saved song; SV_N none */
{
    uint32_t i;
    for (i = 0; i < SV_N; i++)
        if (sv_bank.s[i].used && !n--)
            break;
    return i;
}
static void sv_save(uint32_t slot)
{
    stj_song_t r;
    sv_take(&r);
    sv_name(&r, slot);
    sv_bank.s[slot] = r;
    sv_bank.mark[STJ_SAVED + slot] = SV_PLAIN;           /* (another song's mark) */
    sv_clean = r;
    sv_wait |= 1;
}
static void sv_load(uint32_t slot)                       /* ready for the player */
{
    fm1_irq_off();
    stj_in = sv_bank.s[slot % SV_N];
    fm1_irq_on();
    sv_clean = stj_in;
}
static void sv_open(uint32_t slot)                       /* stopped: the song is there, and starts */
{
    sv_load(slot);
    stj_rq.open = 1;
    stj_rq.play = 1;
}
static uint32_t sv_sign(uint32_t v)                      /* FX in the list: song v's next mark */
{
    sv_bank.mark[v] = (uint8_t)((sv_bank.mark[v] + 1u) % 3u);
    sv_wait |= 2;
    sv_mark_t = fm1_ms;
    return sv_bank.mark[v];
}
/* once a round: what waits is written when the music has stopped and the last notes are gone (2 s at most).
 * 1 a song is written, -1 that failed (the songs stay in RAM), 0 nothing to say */
static int sv_poll(void)
{
    uint32_t k, i, busy = 0;
    int song_too = sv_wait & 1;
    if (song.playing || stj_rq.play || stj_rq.open) {
        sv_stop = fm1_ms;
        return 0;
    }
    if (!sv_wait || (sv_wait == 2u && fm1_ms - sv_mark_t < 2500u))   /* (not at every press of FX) */
        return 0;
    for (k = 0; k < NTRK; k++)
        for (i = 0; i < NVOICE; i++)
            busy |= trk[k].v[i].active;
    if (busy && fm1_ms - sv_stop < 2000u)
        return 0;
    sv_wait = 0;
#if FELUCCA_FLASH
    if (flash_ok) {
        lcd_sync();
        if (!st_save(OBJ_SONGS, &sv_bank, sizeof sv_bank))
            return song_too;
    }
#endif
    return -1;
}
