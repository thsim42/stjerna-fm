/* SPDX-License-Identifier: GPL-3.0-only */
/* Stjerna FM's player on the host: renders a little script to a WAV with the firmware's own sources, and checks it.
 *   stj_render OUT.wav "WORD WORD .."
 *     mood=N          the mood (with PLAY running: at the next bar)
 *     beat= bass= chords= lead=N    a knob's choice
 *     play stop home fill end tape stut lift=N (presses, 1..3)
 *     vol=KV tone=KV  part K (0..3) to V: vol=07 is the beat at 7; tone=1-3 the bass at -3
 *     surprise=N      a random start with these bits
 *     keys=MASK       fm1_in.notes (hex), until the next keys=
 *     key=N,N,..      press these keys (0..26) one after the other; part=K: whose they are; free=1 without training wheels
 *     arp=KW speed=KV  part K's stairs go way W (0 up, down, wave, skip, 4 random); V 0 x1, 1 x2, 2 x4
 *     room=V space=KV the band's room 0..10; part K's
 *     auto=1          autoplay; edit=L step=N,N,..   the beat's lane L (1 kick, 2 snare, 3 hi-hat), its steps 0..15 pressed
 *     bpm=N  bars=N   play on for N bars; beats=N; secs=N
 *   stj_render --check [0..6]   (parts of it, to run side by side: 0..3 the patterns in a quarter of the moods, 4 the actions,
 *                          5 the random start, EDIT and autoplay, 6 the keys)
 *                          every pattern in every mood: notes in the harmony, levels, voices, the actions
 * (build: see tests/stj_test.sh) */
#define STJERNA 1
#define main hostsim_main
#include "hostsim.c"
#undef main
static FILE *W;
static uint32_t frames, vmax, clips;
static int32_t pk;
static double sq, psq;                             /* psq, ppk: the mix before the limiter */
static int32_t ppk;
static uint64_t ns;
static void run(uint32_t blocks)
{
    while (blocks--) {
        int32_t o[2 * CTL];
        uint32_t i, b;
        uint64_t t0 = now_ns();
        stj_out(o, CTL);
        ns += now_ns() - t0;
        b = busy_now();
        vmax = b > vmax ? b : vmax;
        for (i = 0; i < CTL; i++) {
            int32_t l = mix_l[i] + wet[i], r = mix_r[i] + wet[i], a = abs(l) > abs(r) ? abs(l) : abs(r);
            ppk = a > ppk ? a : ppk;
            psq += (double)l * l + (double)r * r;
        }
        for (i = 0; i < 2 * CTL; i++) {
            int32_t a = abs(o[i]);
            pk = a > pk ? a : pk;
            clips += a >= 32700;
            sq += (double)o[i] * o[i];
        }
        if (W)
            for (i = 0; i < CTL; i++)
                wav_put(W, o[2 * i], o[2 * i + 1]);
        frames += CTL;
    }
}
static void steps(uint32_t n)                      /* to the start of the n-th next step */
{
    while (n--) {
        uint32_t s = stj.step, guard = 40000;
        do run(1); while (stj.step == s && song.playing && --guard);
        if (!song.playing) { run(n * 4000 / CTL); return; }
    }
}
static void reset_meters(void) { frames = vmax = clips = 0; pk = ppk = 0; sq = psq = 0; ns = 0; }
static double pre_db(void) { return 20 * log10(sqrt(psq / (2.0 * frames + 1)) / 32768 + 1e-9); }
static double rms_db(void) { return 20 * log10(sqrt(sq / (2.0 * frames + 1)) / 32768 + 1e-9); }
static void boot(void)
{
    host_tracks_init();
    memset(&stj, 0, sizeof stj);
    memset(trk[0].v, 0, sizeof trk[0].v); memset(trk[1].v, 0, sizeof trk[1].v);
    memset(trk[2].v, 0, sizeof trk[2].v); memset(trk[3].v, 0, sizeof trk[3].v);
    song.playing = 0;
    lim_env = LIM_T;
    rev_clear();
    song.g[G_RTYPE] = 2;
    stj_init(0);
}
static int word(const char *w)
{
    static const char *const K[4] = {"beat", "bass", "chords", "lead"};
    const char *e = strchr(w, '=');
    long v = e ? strtol(e + 1, 0, strncmp(w, "keys", 4) ? 10 : 16) : 0;
    uint32_t k;
    for (k = 0; k < 4u; k++)
        if (e && !strncmp(w, K[k], strlen(K[k])) && w + strlen(K[k]) == e) { stj_rq.pick[k] = (uint8_t)v; return 1; }
    if (!strncmp(w, "mood=", 5)) stj_rq.mood = (uint8_t)v;
    else if (!strcmp(w, "play")) { stj_rq.play = 1; run(1); }
    else if (!strcmp(w, "stop")) { stj_rq.play = 2; run(1); }
    else if (!strcmp(w, "home")) { stj_rq.home = 1; run(1); }
    else if (!strcmp(w, "fill")) stj_rq.act |= STJ_FILL_B;
    else if (!strcmp(w, "tape")) stj_rq.act |= STJ_TAPE_B;
    else if (!strncmp(w, "wob=", 4)) stj_rq.wob = (uint8_t)v;
    else if (!strncmp(w, "ms=", 3)) run((uint32_t)v * FS / 1000u / CTL);
    else if (!strcmp(w, "stut")) stj_rq.act |= STJ_STUT_B;
    else if (!strncmp(w, "lift=", 5)) stj_rq.lift = (uint8_t)v;
    else if (!strncmp(w, "vol=", 4)) stj_mix_set[(w[4] - '0') & 3].vol = (uint8_t)atoi(w + 5);
    else if (!strncmp(w, "tone=", 5)) stj_mix_set[(w[5] - '0') & 3].tone = (int8_t)atoi(w + 6);
    else if (!strncmp(w, "part=", 5)) stj_rq.part = (uint8_t)v;
    else if (!strncmp(w, "free=", 5)) stj_rq.free = (uint8_t)v;
    else if (!strncmp(w, "arp=", 4)) stj_rq.arp[(w[4] - '0') & 3] = (uint8_t)atoi(w + 5);
    else if (!strncmp(w, "speed=", 6)) stj_rq.speed[(w[6] - '0') & 3] = (uint8_t)atoi(w + 7);
    else if (!strncmp(w, "auto=", 5)) stj_rq.autop = (uint8_t)v;
    else if (!strncmp(w, "edit=", 5)) stj_rq.edit = (uint8_t)v;
    else if (!strncmp(w, "step=", 5)) {
        for (e = w + 4; e && *e; e = strchr(e + 1, ',')) stj_beat_key(stj_rq.edit - 1u, (uint32_t)atoi(e + 1) & 15u);
    } else if (!strncmp(w, "room=", 5)) stj_space_set.band = (uint8_t)v;
    else if (!strncmp(w, "space=", 6)) stj_space_set.part[(w[6] - '0') & 3] = (uint8_t)atoi(w + 7);
    else if (!strncmp(w, "key=", 4)) {
        for (e = w + 3; e && *e; e = strchr(e + 1, ',')) { fm1_in.notes = 1u << (atoi(e + 1) % 27); run(6); fm1_in.notes = 0; run(6); }
    } else if (!strncmp(w, "surprise=", 9)) stj_surprise((uint32_t)v % STJ_NMOOD, (uint32_t)v);
    else if (!strcmp(w, "end")) stj_rq.act |= STJ_END_B;
    else if (!strncmp(w, "keys=", 5)) fm1_in.notes = (uint32_t)v;
    else if (!strncmp(w, "bpm=", 4)) song.g[G_BPM] = (int16_t)v;
    else if (!strncmp(w, "steps=", 6)) steps((uint32_t)v);
    else if (!strncmp(w, "beats=", 6)) steps(4u * (uint32_t)v);
    else if (!strncmp(w, "bars=", 5)) steps(16u * (uint32_t)v);
    else if (!strncmp(w, "secs=", 5)) run((uint32_t)v * FS / CTL);
    else { fprintf(stderr, "stj_render: %s?\n", w); return 0; }
    return 1;
}

/* ---------------------------------------------------------------- checks --- */
static int bad;
static void ok(int c, const char *fmt, uint32_t a, uint32_t b, uint32_t m)
{
    if (!c) { bad++; printf("FAIL "); printf(fmt, a, b, m); printf("\n"); }
}
static int in_harmony(int32_t q, uint32_t k)
{
    const stj_mood_t *m = &STJ_MOOD[stj.mood];
    const stj_chord_t *h = stj_chord();
    int32_t d = ((q - stj.up - stj.home * 2) % 24 + 24) % 24, c = ((d - h->root) % 24 + 24) % 24;
    uint32_t i;
    if (c == 0 || c == h->third || c == h->fifth || (h->sev && c == h->sev)) return 1;
    for (i = 0; k == 3u && i < m->nrung; i++) if (m->rung[i] == d) return 1;
    return 0;
}
static void tap(uint32_t k) { fm1_in.notes = 1u << k; run(6); fm1_in.notes = 0; run(6); }
/* four bars of part k: the keys its notes sit on, and how many notes */
static uint32_t half;                              /* 4: the lead's answer */
static uint32_t four(uint32_t k, uint32_t *n, int *wrong)
{
    uint32_t m = 0, s, j;
    *n = 0;
    do steps(1); while (stj.step || (stj.bar & 7u) != half);
    for (s = 0; s < 64; s++) {
        for (j = 0; j < (stj_power(k) ? stj.n[k] != 0 : stj.n[k]); j++) {   /* (a power chord is one key) */
            uint32_t c = stj_at(k, stj.bar, stj.step);
            m |= 1u << (stj_kb[k].lit ? stj_shown : stj_key_of)(k, (int32_t)stj.note[k][j] * 2 - stj.up);
            ++*n;
            if (wrong && c != '-' && c != '6' && c != '7' && !in_harmony((int32_t)stj.note[k][j] * 2 + (stj_quarter(&trk[k], stj.note[k][j]) != 0), 3)) ++*wrong;
        }
        steps(1);
    }
    return m;
}
static void keys(int of)                           /* the light-up keys, the training wheels, the stairs; of the moods with m % 4 == of, -1 all */
{
#define MOODS (m = 0; m < STJ_NMOOD; m++) if (of < 0 || m % 4u == (uint32_t)of)
    uint32_t m, k, i, key, n0, n1, all = 0, heard = 0;
    for MOODS for (k = 1; k < 4; k++) for (i = 1; i < STJ_REAL[k]; i++) {
        uint32_t own, was, now, add = 0, j;
        int wrong = 0;
        boot(); stj_rq.mood = (uint8_t)m; run(1);
        for (j = 1; j < 4; j++) stj_rq.pick[j] = j == k ? (uint8_t)i : 0;
        stj_rq.part = (uint8_t)k; run(8);
        own = stj_kb[k].lit;
        ok(own && own == stj_kb[k].own, "no keys lit: knob %u choice %u mood %u", k, i, m);
        for (j = 0; j < 27; j++) if (own >> j & 1u) { tap(j); }
        ok(!stj_kb[k].lit, "keys do not go out: knob %u choice %u mood %u", k, i, m);
        for (j = 0; j < 27; j++) if (own >> j & 1u) { tap(j); }
        ok(stj_kb[k].lit == own, "keys do not come back: knob %u choice %u mood %u", k, i, m);
        if ((m + i) % 6u) continue;                /* (the listening part: a sixth of them) */
        half = k == 3u && ((m + i) / 6u & 1u) ? 4 : 0;
        stj_rq.play = 1; run(1);
        was = four(k, &n0, 0);
        ok(was && !(was & ~own), "a note sounds that is not lit: knob %u choice %u mood %u", k, i, m);
        for (j = 5; j < 27 && stj_count(add) < 2u; j++) { uint32_t b = stj_kb[k].lit; tap(j); if (stj_kb[k].lit & ~b) add |= stj_kb[k].lit & ~b; }
        now = four(k, &n1, &wrong);
        ok(n1 + n0 / 8u >= n0, "the rhythm changed: knob %u choice %u mood %u", k, i, m);
        ok(!wrong, "a wrong note with training wheels: knob %u choice %u mood %u", k, i, m);
        if (getenv("LEVELS") && (add & ~now)) printf("lost: knob %u choice %u mood %u own %x add %x now %x n %u\n", k, i, m, own, add, now, n1);
        for (j = 0; j < 27; j++) if (add >> j & 1u) { all++; heard += ((now | now >> 12 | now >> 24 | now << 12 | now << 24) >> j & 1u) != 0; }   /* (a key under a part's lowest note sounds an octave up) */
        for (j = 0; j < 27; j++) if (stj_kb[k].lit >> j & 1u) tap(j);
        four(k, &n1, 0);
        ok(!n1, "no key lit, still a note: knob %u choice %u mood %u", k, i, m);
    }
    printf("keys: %u of %u added notes heard within four bars\n", heard, all);
    ok(heard * 100u >= all * (of < 0 ? 97u : 95u), "added notes are lost: %u of %u%.0u", heard, all, 0);
    /* the wheels: an unfit key lights a fit neighbour; off: the very key; on again: it moves */
    for MOODS for (key = 0; key < 27; key++) {
        uint32_t b;
        boot(); stj_rq.mood = (uint8_t)m; stj_rq.part = 3; run(8);
        b = stj_kb[3].lit; tap(key);
        for (i = 0; i < 27; i++) if (stj_kb[3].lit >> i & 1u) ok(stj_fits(3, i), "key %u mood %u lights %u", key, m, i);
        ok(stj_kb[3].lit != b, "key %u mood %u does nothing%.0u", key, m, 0);
        stj_mood(m); stj_rq.free = 1; run(8);
        b = stj_kb[3].lit; tap(key);
        ok((stj_kb[3].lit ^ b) == 1u << key, "free: key %u mood %u%.0u", key, m, 0);
        for (i = 0; i < 27; i++) if (stj_kb[3].lit >> i & 1u) ok((stj_key_pitch(3, i, stj_chord()) / 2 - 53 - (int32_t)i) % 12 == 0, "free: key %u mood %u sounds %u", i, m, (uint32_t)stj_key_pitch(3, i, stj_chord()));
        ok(!stj.n[3], "stopped: key %u sounds%.0u%.0u", key, 0, 0);
        stj_rq.free = 0; run(8);
        for (i = 0; i < 27; i++) if (stj_kb[3].lit >> i & 1u) ok(stj_fits(3, i), "wheels on: key %u mood %u leaves %u", key, m, i);
    }
    /* every key sounds where it lies, under the part's lowest note too, and all basses can be heard down there */
    for MOODS for (k = 1; k < 4; k++) for (i = 1; i < STJ_REAL[k]; i++) {
        boot(); stj_rq.mood = (uint8_t)m; run(1); stj_rq.pick[k] = (uint8_t)i; stj_rq.part = (uint8_t)k; run(8);
        stj.free = 1;
        for (key = 0; key < 27; key++) {
            int32_t q = stj_key_pitch(k, key, stj_chord()), at = 2 * (53 + (int32_t)key - 12 * stj_kb[k].up);
            ok(q == at || (stj_power(k) && at > 114 && (at - q) % 24 == 0), "key %u of knob %u is moved (choice %u)", key, k, i);
        }
        if (k > 1 || m) continue;
        for (key = 17; key < 40; key += 11) {
            double hi;
            stj_quiet_all(); run(FS / CTL); reset_meters(); stj_add(1, (int32_t)key * 2, 108); stj.left[1] = 2; run(FS / 2 / CTL); hi = rms_db();
            if (getenv("LEVELS")) printf("  %-14s note %u rms %.1f\n", stj_name(1, i), key, hi);
            ok(hi > -36, "bass %u is silent at note %u%.0u", i, key, 0);
            stj_release(1);
        }
    }
    /* the stairs: 4, 8 .. 32 notes in a bar, never two at once */
    for MOODS for (k = 2; k < 4; k++) for (i = 0; i < 3; i++) {
        uint32_t c = 0, was = 0, two = 0, bar;
        boot(); stj_rq.mood = (uint8_t)m; stj_rq.pick[k] = STJ_REAL[k]; stj_rq.speed[k] = (uint8_t)i; stj_rq.play = 1; steps(16);
        for (bar = stj.bar; stj.bar == bar;) { uint32_t on = stj.n[k] ? 1u + stj.note[k][0] : 0; c += on && on != was; two += stj.n[k] > 1; was = on; run(1); }
        ok(c >= (8u << i) - 1u && c <= (8u << i) + 1u && !two, "stairs: %u notes in a bar at speed %u, mood %u", c, i, m);
    }
    /* .. their orders */
    for (i = 0; i < 1; i++) {
        static const uint8_t W[4][8] = {{0, 1, 2, 3, 4, 0, 1, 2}, {4, 3, 2, 1, 0, 4, 3, 2}, {0, 1, 2, 3, 4, 3, 2, 1}, {0, 2, 1, 3, 2, 4, 3, 1}};
        for (m = 0; m < 4; m++) for (k = 0; k < 8; k++) ok(stj_stair(m, k, 5) == W[m][k], "stairs %u at %u: %u", m, k, stj_stair(m, k, 5));
        for (m = 0; m < ARP_N; m++) for (n0 = 1; n0 < 28; n0++) {
            uint32_t seen = 0, last = 99;
            for (k = 0; k < 2000; k++) { uint32_t x = stj_stair(m, k, n0); seen |= x < n0 ? 1u << x : 1u << 31; ok(x != last || n0 == 1, "stairs %u over %u notes: twice %u", m, n0, x); last = x; }
            ok(seen == (1u << n0) - 1u, "stairs %u over %u notes: %x", m, n0, seen);
        }
    }
    for MOODS for (k = 2; k < 4; k++) for (i = 0; i < 3; i++) {
        int wrong = 0;
        boot(); stj_rq.mood = (uint8_t)m; stj_rq.part = (uint8_t)k; run(8);
        key = stj.snd[k]; stj_rq.pick[k] = STJ_REAL[k]; stj_rq.speed[k] = (uint8_t)i; stj_rq.arp[k] = m % ARP_N; stj_rq.play = 1; run(8);
        ok(stj.snd[k] == key, "the stairs change the sound: knob %u mood %u%.0u", k, m, 0);
        four(k, &n0, &wrong); ok(n0 >= 60 && !wrong, "stairs: knob %u mood %u: %u notes", k, m, n0);
        {   /* the notes that played before are the stairs; a key adds one, a lit one goes, the others stay */
            uint32_t was = stj_kb[k].lit, x, bar, moved = 0, lost = 0;
            ok(stj_count(was) >= 2, "stairs: knob %u mood %u begin with %x", k, m, was);
            for (x = 0; !(was >> x & 1u); x++) ;
            tap(x); ok(stj_kb[k].lit == (was & ~(1u << x)), "stairs: key %u does not go out, knob %u mood %u", x, k, m);
            was = stj_kb[k].lit; tap(x); ok((stj_kb[k].lit & was) == was && stj_count(stj_kb[k].lit) == stj_count(was) + 1u, "stairs: key %u does not come, knob %u mood %u", x, k, m);
            for (bar = 0; bar < 4; bar++) {            /* with the wheels on every light fits the chord or the ladder */
                do steps(1); while (stj.step != 1);
                for (x = 0; x < 27; x++) if (stj_kb[k].lit >> x & 1u) moved += !stj_rung_key(x) && !(stj_chord_keys(stj_chord()) >> x & 1u);
                lost += stj_count(stj_kb[k].lit) + 2u < stj_count(was);
            }
            ok(!moved && !lost, "stairs: knob %u mood %u: a light that does not fit (%u)", k, m, moved);
            stj_rq.free = 1; run(4);                   /* OCT-: the very key, and it stays there */
            for (x = 0; stj_kb[k].lit >> x & 1u; x++) ;
            tap(x);
            for (bar = 0; bar < 4; bar++) { do steps(1); while (stj.step != 1); ok(stj_kb[k].lit >> x & 1u, "stairs, wheels off: key %u of knob %u moves, mood %u", x, k, m); }
            stj_rq.free = 0; run(4);
        }
        key = four(k, &n0, &wrong); ok(!wrong && stj_count(key) >= 2, "stairs on keys: knob %u mood %u: %x", k, m, key);
    }
}
static int check(int part)                        /* -1 all */
{
    uint32_t m, k, i, j, s;
    double lo = 0, hi = -99;
    for (k = 0; k < 4; k++) for (i = 0; i < STJ_COUNT[k]; i++) {      /* the data's shape */
        for (j = 0; i < STJ_REAL[k] && j < (!k ? 4u : k == 3u ? 2u : 1u); j++) {
            const char *p = !k ? STJ_BEAT[i].lane[j] : j ? STJ_LEAD[i].pat2 : (k == 1 ? STJ_BASS : k == 2 ? STJ_CHORD : STJ_LEAD)[i].pat;
            ok(k != 3 || (p && *p != '-'), "lead %u: its answer %u%.0u", i, j, 0);
            uint32_t n = stj_len(p);
            ok(n == 16 || n == 32 || n == 64, "pattern %u/%u: %u steps", k, i, n);
            ok(k || n == stj_len(STJ_BEAT[i].lane[0]), "beat lanes %u/%u uneven %u", k, i, n);
        }
        ok(stj_len(stj_name(k, i)) <= 14u, "name %u/%u long %u", k, i, 0);
    }
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) ok(stj_len(STJ_FILL[i][j]) == 16, "fill %u/%u%u", i, j, 0);
    for (m = 0; m < STJ_NMOOD; m++)
        for (k = 1; k < 4 && (part < 0 || (uint32_t)part == m % 4u); k++)
            for (i = 1; i < STJ_COUNT[k]; i++) {       /* each part alone: its notes, its level */
                uint32_t notes = 0;
                boot(); stj_rq.mood = (uint8_t)m; run(1);
                for (j = 0; j < 4; j++) stj_rq.pick[j] = j == k ? (uint8_t)i : 0;
                run(8); reset_meters(); stj_rq.play = 1; run(1);
                for (s = 0; s < (k == 3u ? 128u : 64u); s++) {
                    for (j = 0; j < stj.n[k]; j++) {
                        uint32_t n = stj.note[k][j];
                        if (stj.left[k] && i < STJ_REAL[k] && !in_harmony((int32_t)n * 2 + (stj_quarter(&trk[k], n) != 0), k)) {
                            /* (a note held over the bar line belongs to the chord it began on) */
                            uint32_t c = stj_at(k, stj.bar, stj.step);
                            ok(c == '-' || c == '6' || c == '7', "wrong note: knob %u choice %u mood %u", k, i, m);
                        }
                        notes++;
                    }
                    steps(1);
                }
                ok(notes > 0, "silent: knob %u choice %u mood %u", k, i, m);
                ok(!clips, "clips: knob %u choice %u mood %u", k, i, m);
                if (getenv("LEVELS") && m == 0) printf("  %-14s rms %6.1f dB peak %6.1f\n", stj_name(k, i), pre_db(), 20 * log10(ppk / 32768.0));
                lo = rms_db() < lo ? rms_db() : lo; hi = rms_db() > hi ? rms_db() : hi;
            }
    if (part != 4) printf("parts alone: %.1f .. %.1f dB\n", lo, hi);
    if (part >= 0 && part < 4) return bad != 0;
    if (part == 5) goto five;
    if (part >= 6) { keys(part - 6); return bad != 0; }
    if (getenv("LEVELS")) for (i = 1; i < STJ_COUNT[0]; i++) {
        boot(); for (j = 0; j < 4; j++) stj_rq.pick[j] = j ? 0 : (uint8_t)i;
        run(8); reset_meters(); stj_rq.play = 1; steps(64);
        printf("  %-14s rms %6.1f dB peak %6.1f\n", stj_name(0, i), pre_db(), 20 * log10(ppk / 32768.0));
    }
    srand(1);
    {   /* 300 bars of anything at any time */
        uint32_t worst = 0;
        boot(); reset_meters(); stj_rq.play = 1; run(1);
        for (s = 0; s < 4800; s++) {
            uint32_t r = (uint32_t)rand();
            if (!song.playing) stj_rq.play = 1;
            if (r % 11u == 0) stj_rq.pick[(r >> 8) & 3u] = (uint8_t)((r >> 12) % STJ_COUNT[(r >> 8) & 3u]);
            if (r % 97u == 0) stj_rq.mood = (uint8_t)((r >> 12) % STJ_NMOOD);
            if (r % 41u == 0) stj_rq.act |= (uint8_t)(1u << ((r >> 12) % 5u));   /* (one bit has no action) */
            if (r % 37u == 0) stj_rq.lift = (uint8_t)((r >> 12) & 3u);
            if (r % 23u == 0) stj_mix_set[(r >> 8) & 3u].tone = (int8_t)((int32_t)((r >> 12) % 25u) - 12);
            if (r % 29u == 0) stj_mix_set[(r >> 8) & 3u].vol = (uint8_t)((r >> 12) % 15u);
            if (r % 31u == 0) *(r & 256u ? &stj_space_set.band : &stj_space_set.part[(r >> 9) & 3u]) = (uint8_t)((r >> 12) % 11u);
            if (r % 43u == 0) stj_rq.part = (uint8_t)((r >> 12) & 3u);
            if (r % 47u == 0) stj_rq.free ^= 1u;
            if (r % 53u == 0) { stj_rq.arp[(r >> 9) & 3u] = (uint8_t)((r >> 12) % ARP_N); stj_rq.speed[(r >> 9) & 3u] = (uint8_t)((r >> 20) % 3u); }
            if (r % 59u == 0) { uint32_t p2 = 2u + (r >> 9 & 1u); stj_rq.pick[p2] = STJ_REAL[p2]; }
            if (r % 7u == 0) fm1_in.notes = r % 3u ? 0 : (r >> 4) & 0x7FFFFFFu & ((uint32_t)rand() & (uint32_t)rand());
            if (r % 61u == 0) stj_rq.edit = (uint8_t)((r >> 12) & 3u);
            if (r % 211u == 0) stj_rq.autop ^= 1u;
            if (r % 301u == 0) stj_rq.home = 1;
            steps(1);
            if (vmax > NVOICE && getenv("LEVELS")) { printf("%u voices: step %u, wind %u tape %u end %u guest %u\n", vmax, s, stj.wind, stj.tape, stj.end, stj.guest); }
            worst = vmax > worst ? vmax : worst; vmax = 0;
        }
        ok(worst <= NVOICE, "%u voices (%u %u)", worst, 0, 0);
        printf("anything goes: %u voices at most, peak %.1f dB, %.0f ns a sample here\n", worst, 20 * log10(pk / 32768.0), (double)ns / frames);
        fm1_in.notes = 0;
        stj_rq.edit = stj_rq.autop = 0;
        stj_rq.act = 0; stj_rq.home = 1; run(1); stj_rq.play = 2; run(FS * 16 / CTL);   /* (a crash rings for ~10 s) */
        ok(!busy_now(), "%u voices hang after STOP%.0u%.0u", busy_now(), 0, 0);
        reset_meters(); run(FS / CTL);
        ok(rms_db() < -80, "not silent after STOP: %u%.0u%.0u", (uint32_t)-rms_db(), 0, 0);
    }
    /* the actions */
    boot(); stj_rq.play = 1; steps(5);
    stj_rq.pick[1] = 4; steps(2); ok(stj.cur[1] != 4, "a choice before the beat %u%u%u", 0, 0, 0);
    steps(1); ok(stj.cur[1] == 4, "a choice not on the beat %u%u%u", 0, 0, 0);
    stj_rq.mood = 2; steps(7); ok(stj.mood == 0, "a mood before the bar %u%u%u", 0, 0, 0);
    steps(1); ok(stj.mood == 2 && !stj.step && !stj.bar, "a mood not on the bar %u%u%u", 0, 0, 0);
    steps(16);
    {   /* Lift: at the bar line, four bars, from the song's own key; Stutter one bar; Tape stop one bar of real time */
        uint32_t t0, bar;
        ok(!stj.step, "not on a bar %u%u%u", 0, 0, 0);
        do steps(1); while (stj.step || (stj.bar & 3u) != 1u);     /* bar 2 of the four chords */
        steps(4); stj_rq.lift = 2; steps(43); ok(!stj.up && stj_rq.lift == 2, "lift before bar 1 %u%u%u", 0, 0, 0);
        steps(1); ok(stj.up == 8 && !stj_rq.lift && !(stj.bar & 3u), "lift: %u in bar %u%.0u", stj.up, stj.bar & 3u, 0);
        steps(40); stj_rq.lift = 1; steps(23); ok(stj.up == 8, "a press during a lift cuts it short %u%u%u", 0, 0, 0);
        steps(1); ok(stj.up == 4 && !(stj.bar & 3u), "a new lift on bar 1: %u in bar %u%.0u", stj.up, stj.bar & 3u, 0);
        steps(63); ok(stj.up == 4, "the new lift ends early %u%u%u", 0, 0, 0);
        steps(1); ok(!stj.up && !(stj.bar & 3u), "lift never ends %u%u%u", 0, 0, 0);
        stj_rq.act = STJ_STUT_B; steps(15); ok(!stj.stut, "stutter before the bar %u%u%u", 0, 0, 0);
        steps(1); ok(stj.stut, "no stutter %u%u%u", 0, 0, 0);
        steps(15); ok(stj.stut, "stutter ends early %u%u%u", 0, 0, 0);
        steps(1); ok(!stj.stut, "stutter never ends %u%u%u", 0, 0, 0);
        stj_rq.act = STJ_TAPE_B; steps(16); ok(stj.tape, "no tape stop %u%u%u", 0, 0, 0);
        t0 = frames; bar = stj.bar;
        while (stj.bar == bar && frames - t0 < 20u * FS) run(1);
        t0 = frames - t0;
        ok(!stj.tape && !stj.step && stj.bar == bar + 1u, "tape: ends at bar %u step %u%.0u", stj.bar, stj.step, 0);
        ok(t0 + 40u > FS * 240u / (uint32_t)song.g[G_BPM] && t0 < 40u + FS * 240u / (uint32_t)song.g[G_BPM], "tape: %u samples, a bar is %u%.0u", t0, FS * 240u / (uint32_t)song.g[G_BPM], 0);
        stj_rq.act = STJ_TAPE_B; steps(26); stj_rq.play = 2; run(2); ok(!song.playing && !stj_tp.on && !stj.tape, "STOP in a tape stop %u%u%u", 0, 0, 0);
        stj_rq.play = 1; steps(16);
        ok(song.playing, "no start after it %u%u%u", 0, 0, 0);
    }
    for (m = 0; m < STJ_NMOOD; m++) {                  /* the tape spins up: heard, eight voices, the chord on time */
        uint32_t loud = 0;
        boot(); stj_rq.mood = (uint8_t)m; stj_rq.play = 1; steps(14); stj_rq.act = STJ_TAPE_B; steps(2); vmax = 0;
        while (stj.tape) { run(1); loud += stj.wind && stj_tp.g > 20000; }
        ok(vmax <= NVOICE, "tape, mood %u: %u voices%.0u", m, vmax, 0);
        ok(loud > FS / 5u / CTL, "tape, mood %u: no spin-up (%u)%.0u", m, loud, 0);
    }
    if (part == 4) goto rest;
five:;
    uint32_t fresh[4] = {0};
    for (m = 0; m < 6000u; m++) {                      /* the random start: every part one that suits, or a new sound */
        stj_surprise(m % STJ_NMOOD, m * 2654435761u >> 3);
        for (k = 0; k < 4; k++) {
            const stj_mood_t *d = &STJ_MOOD[stj.mood];
            uint32_t c = stj.cur[k];
            int nw = c - STJ_NEW[k][0] < STJ_NEW[k][1];
            fresh[k] += nw && c != d->suits[k][0] && c != d->suits[k][1] && c != d->suits[k][2];   /* (some of them suit a mood) */
            ok(c && (nw || (!k && (c == STJ_MORE[stj.mood][0] || c == STJ_MORE[stj.mood][1] || c == STJ_MORE[stj.mood][2])) || c == d->pick[k] || c == d->suits[k][0] || c == d->suits[k][1] || c == d->suits[k][2]), "start %u knob %u choice %u", m, k, c);
        }
    }
    ok(!fresh[0] && fresh[1] > 1200 && fresh[1] < 1800 && fresh[2] > 1200 && fresh[2] < 1800, "new sounds in the start: %u %u %u", fresh[0], fresh[1], fresh[2]);
    ok(fresh[3] > 550 && fresh[3] < 950, "new leads in the start: %u%.0u%.0u", fresh[3], 0, 0);
    for (m = 0; m < STJ_NMOOD; m++) for (k = 0; k < 4; k++) for (i = 0; i < 3; i++) {
        const stj_mood_t *d = &STJ_MOOD[m];
        ok(d->suits[k][i] && d->suits[k][i] < STJ_COUNT[k] && d->suits[k][i] != d->pick[k], "suits: mood %u knob %u: %u", m, k, d->suits[k][i]);
    }
    for (m = 0; m < STJ_NMOOD; m++) for (i = 0; i < STJ_SUIT; i++) {   /* seven different beats for each */
        ok(stj_suit(m, i) && stj_suit(m, i) < STJ_REAL[0], "beats: mood %u %u: %u", m, i, stj_suit(m, i));
        for (j = 0; j < i; j++) ok(stj_suit(m, i) != stj_suit(m, j), "beats: mood %u %u twice (%u)", m, stj_suit(m, i), i);
    }
    /* EDIT: twice the same key is no change; what is lit is what is hit */
    for (i = 0; i < STJ_REAL[0]; i++) for (m = 0; m < 2; m++) {
        uint32_t l, was[3];
        boot(); song.g[G_BPM] = m ? 172 : 120; stj_pick(0, i);
        for (l = 0; l < 3; l++) for (was[l] = stj_beat_lit(l), s = 0; s < 16; s++) {
            stj_beat_key(l, s); ok((stj_beat_lit(l) ^ was[l]) == 1u << s, "edit: beat %u lane %u step %u", i, l, s);
            k = stj_beat_at(l, s) != '.' || stj_beat_at(l, s + 16u) != '.';
            ok(k == (stj_beat_lit(l) >> s & 1u), "edit: beat %u lane %u step %u is not as lit", i, l, s);
            stj_beat_key(l, s); ok(stj_beat_lit(l) == was[l] && !stj_beat_mine() , "edit: beat %u lane %u step %u does not go back", i, l, s);
        }
        stj_beat_key(0, 3); stj_pick(0, i); ok(!stj_beat_mine(), "a new beat keeps the changes %u%.0u%.0u", i, 0, 0);
    }
    {   /* autoplay: one part on every eighth bar, in the mood, for 50 changes */
        uint32_t was[4], n = 0, since = 0, news = 0, last = 9;
        boot(); stj_rq.mood = 6; stj_rq.play = 1; run(1); stj_rq.autop = 1;
        for (k = 0; k < 4; k++) was[k] = stj.cur[k];
        for (i = 0; i < 410; i++) {
            uint32_t ch = 0, which = 0;
            do steps(1); while (stj.step);
            since++;
            for (k = 0; k < 4; k++) if (stj.cur[k] != was[k]) { ch++; which = k; was[k] = stj.cur[k]; }
            if (!ch) { ok(since < 9, "autoplay: nothing for %u bars%.0u%.0u", since, 0, 0); continue; }
            ok(ch == 1 && !(stj.bar & 3u) && (!n || since == 8) && which == stj.autok && which != last, "autoplay: %u changes in bar %u after %u", ch, stj.bar, since);
            ok(stj.mood == 6 && stj.cur[which] && stj.cur[which] < STJ_REAL[which], "autoplay: knob %u choice %u%.0u", which, stj.cur[which], 0);
            news += which && stj.cur[which] - STJ_NEW[which][0] < STJ_NEW[which][1]; last = which; n++; since = 0;
        }
        ok(n > 45 && news > 2, "autoplay: %u changes, %u new sounds%.0u", n, news, 0);
        stj_rq.autop = 0; steps(16 * 20); for (k = 0; k < 4; k++) ok(stj.cur[k] == was[k], "autoplay goes on %u%.0u%.0u", k, 0, 0);
    }
    {   /* .. it slips into another song: the tempo on its way over four bars, then the song, in the key that plays */
        uint32_t n, key;
        boot(); stj_rq.mood = 9; stj_rq.play = 1; run(1); stj_rq.autop = 1; key = stj.home;
        for (n = 0; n < STJ_NMOOD; n++) {
            uint32_t bpm = (uint32_t)song.g[G_BPM], last = bpm, t = 0, wrong = 0, notes = 0, far = 0;
            stj_rq.next = (uint8_t)n; stj.autot = STJ_SONG_S * FS;
            while (stj_rq.next != STJ_NONE && t++ < 16 * 12) { steps(1); far += stj_rq.next != STJ_NONE && abs((int)song.g[G_BPM] - (int)last) > 1 + abs((int)STJ_MOOD[n].bpm - (int)bpm) / 32; last = (uint32_t)song.g[G_BPM]; }
            ok(stj.mood == n && song.g[G_BPM] == STJ_MOOD[n].bpm && !(stj.bar & 3u) && !stj.step && t >= 64 && t <= 129, "the next song %u after %u steps, mood %u", n, t, stj.mood);
            ok(!far && stj.home == key, "the next song %u: tempo jumps %u, key %u", n, far, stj.home);
            for (s = 0; s < 64; s++) {
                for (k = 1; k < 4; k++) for (j = 0; j < stj.n[k]; j++) { uint32_t c = stj_at(k, stj.bar, stj.step); notes++;
                    wrong += stj.left[k] && !in_harmony((int32_t)stj.note[k][j] * 2 + (stj_quarter(&trk[k], stj.note[k][j]) != 0), k) && c != '-' && c != '6' && c != '7'; }
                steps(1);
            }
            ok(notes > 20 && !wrong, "the next song %u in another key: %u notes, %u wrong", n, notes, wrong);
        }
        stj_rq.home = 1; run(1); ok(stj.home == STJ_MOOD[stj.mood].home, "HOME: the song's own key %u%u%u", 0, 0, 0);
    }
    {   /* a new instrument starts with its own sound; the others, its volume and its room stay */
        boot(); for (k = 0; k < 4; k++) { stj_mix_set[k].tone = 9; stj_mix_set[k].vol = 7; stj_space_set.part[k] = 8; }
        stj_rq.pick[2] = 5; run(1);
        for (k = 0; k < 4; k++) ok(stj_mix_set[k].tone == (k == 2 ? 0 : 9) && stj_mix_set[k].vol == 7 && stj_space_set.part[k] == 8, "new instrument: knob %u tone %u%.0u", k, (uint32_t)stj_mix_set[k].tone, 0);
        stj_rq.pick[3] = STJ_REAL[3]; run(1); ok(stj_mix_set[3].tone == 9, "the stairs change the sound %u%u%u", 0, 0, 0);
    }
    if (part == 5) return bad != 0;
rest:
    boot(); stj_rq.play = 1; steps(16);
    stj_rq.act = STJ_END_B; steps(4); ok(stj.end == 1 && stj.fill, "end %u%u%u", 0, 0, 0);
    steps(40); ok(!song.playing, "end does not stop %u%u%u", 0, 0, 0);
    if (part < 0) keys(-1);
    /* MIDI IN: the pattern rests, comes back */
    boot(); stj_rq.play = 1; steps(20); midi_in_q[mi_w % MQ] = 0x9u | 0x90u << 8 | 60u << 16 | 100u << 24; mi_w++; run(4);
    ok(stj.guest && trk[3].v[0].gate, "guest %u%u%u", 0, 0, 0);
    midi_in_q[mi_w % MQ] = 0x8u | 0x80u << 8 | 60u << 16; mi_w++; run(4);
    steps(64); ok(!stj.guest, "the lead never comes back %u%u%u", 0, 0, 0);
    printf(bad ? "stj_render: %d FAILED\n" : "stj_render: all ok\n", bad);
    return bad != 0;
}
int main(int c, char **v)
{
    char *w;
    if (c > 1 && !strcmp(v[1], "--check"))
        return check(c > 2 ? atoi(v[2]) : -1);
    if (c < 3 || !(W = fopen(v[1], "wb+")))
        return 2;
    wav_hdr(W, 0);
    boot();
    for (w = strtok(v[2], " \n"); w; w = strtok(0, " \n"))
        if (!word(w))
            return 2;
    rewind(W);
    wav_hdr(W, frames);
    fclose(W);
    printf("(before the limiter: rms %.1f, peak %.1f) ", pre_db(), 20 * log10(ppk / 32768.0));
    printf("%s: %.1f s, rms %.1f dB, peak %.1f dB, %u voices, %u clipped, %.0f ns a sample\n", v[1], frames / (double)FS, rms_db(),
           20 * log10(pk / 32768.0 + 1e-9), vmax, clips, (double)ns / frames);
    return 0;
}
