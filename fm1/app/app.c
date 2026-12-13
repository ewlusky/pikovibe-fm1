/* PIKOVIBE for the FM-1 - the app: the panel and the screen around the sound engine (pv_engine.c).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * Part of fm1-base's one compilation unit (device/unity.c, host/plat_host.c), after the platform: its drawing (gfx.c),
 * the screen reader (announce.c) and the keys' touch (lib/touch.c) are in scope. The engine (pv_engine.c) and the
 * break bank (pv_bank_data.c) are units of their own.
 *
 * Who does what: the audio interrupt runs the engine (app_render) and nothing else. The 1 kHz timer interrupt reads
 * the keys and sends the slices and the black keys to the engine (app_tick, pv_hand_*: their one writer), so a key
 * never waits for the screen. The main loop reads the buttons and the knobs and hands them to the engine as events
 * (pv_ev_*: it is their one writer), writes the settings (pv_val), keeps the scenes and draws. What each control does
 * is pv_map.h's: the buttons' table (PV_BUTTONS) sends every press through pk_act, the one place an action is done,
 * and the knobs' table (PV_KNOBS) through pk_turn. */
#include "pv_engine.h"
#include "spk_voice.h"                 /* the built-in speaker's voice */

/* ----------------------------------------------------------------- scenes --- */
/* what marks the saved scenes as this version's. Another count of settings, or another meaning for one (3.1: the
 * kit and its section, where 3.0 had the break and the pitch, so 0x..56.. became 0x..57..): the factory scenes again.
 * 3.2 only added numbers at the end (the part locks, P_ODDS) and 3.4 only new panel settings (the DICE and FILL
 * pages), so the scenes of 3.1, 3.2 and 3.3 are kept: pk_load grows them. */
#define PK_MAGIC (0x504B5700u + (uint32_t)P_COUNT)
#define PK_COUNT_31 68                   /* the numbers a scene of 3.1 had; 3.2 and 3.3: PV_COUNT_33, the part locks more */
typedef char pk_old_grows[PV_COUNT_33 == PK_COUNT_31 + 2 && P_NGLOBAL >= PV_NGLOBAL_33
                          && P_COUNT == PV_COUNT_33 + (P_NGLOBAL - PV_NGLOBAL_33) ? 1 : -1];
typedef struct {
    uint32_t magic;
    uint8_t cur, rsv[3];
    int16_t scn[PV_SCENES][P_COUNT];
} pk_store_t;
typedef char pk_store_fits[sizeof(pk_store_t) <= PLAT_STORE_MAX ? 1 : -1];
static pk_store_t pk_s;
static uint8_t pk_dirty;                 /* the settings differ from the scene as saved: SAVE is lit */

/* The factory scenes. Each has its own set of effects on the black keys (the first eight feel pressure: the effects
 * that answer it go there; the last three are switches), and what else it changes from the defaults. */
#define PK_K(a, b, c, d, e, f, g, h, i, j, k) {FX_##a, FX_##b, FX_##c, FX_##d, FX_##e, FX_##f, FX_##g, FX_##h, FX_##i, FX_##j, FX_##k}
static const uint8_t PK_LAYOUT[PV_SCENES][PV_NKEYS] = {
    /*  1 AMEN    */ PK_K(ROLL, BEND, STOP, SCRATCH, STRETCH, SWEEP, CRUSH, COMB, ECHO, VERB, REVERSE),
    /*  2 THINK   */ PK_K(ROLL, BOUNCE, BEND, STOP, TRIPLET, SWEEP, PHASE, COMB, ECHO, VERB, REVERSE),
    /*  3 HERO    */ PK_K(ROLL, TRIPLET, BEND, STOP, OCTAVE, SWEEP, CRUSH, PUMP, ECHO, VERB, KILL),
    /*  4 SCORPIO */ PK_K(ROLL, TRIPLET, BEND, SCRATCH, WAH, VOWEL, FLANGE, FUZZ, ECHO, VERB, KILL),
    /*  5 RJPASIN */ PK_K(ROLL, JAM, CHAOS, STOP, SCRATCH, STRETCH, CRUSH, CHOP, ECHO, VERB, REVERSE),
    /*  6 BUMP    */ PK_K(ROLL, HALF, BEND, STOP, STRETCH, SWEEP, OCTAVE, NOISE, ECHO, VERB, BUILD),
    /*  7 RUSH    */ PK_K(ROLL, ROLL, LIFE, TRIPLET, SCRATCH, CRUSH, RING, CHOP, ECHO, BUILD, REVERSE),
    /*  8 WARP    */ PK_K(ROLL, CHAOS, STRETCH, SCRATCH, FM, VOWEL, CRUSH, RING, ECHO, VERB, REVERSE),
    /*  9 SWUNG   */ PK_K(ROLL, EUCLID, BEND, STOP, WAH, SWEEP, UNISON, PUMP, ECHO, VERB, HALF),
    /* 10 WIDE    */ PK_K(ROLL, HALF, BEND, STOP, WOW, WAH, PHASE, PAN, ECHO, VERB, REVERSE),
    /* 11 DUB     */ PK_K(ROLL, HALF, BEND, STOP, SWEEP, PHASE, FLANGE, COMB, ECHO, VERB, KILL),
    /* 12 MASH    */ PK_K(ROLL, JAM, WALK, SCRATCH, STRETCH, CRUSH, RING, CHOP, ECHO, BUILD, REVERSE),
    /* 13 TAPE    */ PK_K(ROLL, HALF, BEND, STOP, SCRATCH, STRETCH, WOW, FLANGE, ECHO, VERB, REVERSE),
    /* 14 GLITCH  */ PK_K(ROLL, MARKOV, LIFE, SCRATCH, CRUSH, FM, RING, CHOP, ECHO, KILL, REVERSE),
    /* 15 HALF    */ PK_K(ROLL, TRIPLET, BEND, STOP, STRETCH, SWEEP, FUZZ, OCTAVE, ECHO, VERB, REVERSE),
    /* 16 BLANK   */ PK_K(ROLL, BEND, STOP, SCRATCH, STRETCH, SWEEP, CRUSH, COMB, ECHO, VERB, REVERSE),
};
#undef PK_K
static const struct {
    uint8_t scene, id;
    int16_t v;
} PK_FACTORY[] = {
    /* The kits, in the bank's order: 0 AMEN, 1 THINK, 2 HERO, 3 SCORPIO, 4 RJPASIN, 5 BUMP, 6 FATED, 7 KENSHIN,
     * 8 APACHE. P_SECT 0 is groove A. (A scene asking for a kit past the bank plays the last kit; a section the kit
     * lacks, the kit's last.) */
    /* 1 AMEN: the defaults */
    /* 2 THINK: the record as it is, a little worn; the kit has no fill, so every four bars the ghost goes all in */
    {1, P_KIT, 1}, {1, P_TEMPO, 113}, {1, P_GHOST, 30}, {1, P_CUTS, 50}, {1, P_ROLLS, 45}, {1, P_COLORS, 25},
    {1, P_AGE, 25}, {1, P_FEVERY, 2},
    /* 3 HERO: the chip song over a live break, driven; a fill every four bars, then the next part: it plays through */
    {2, P_KIT, 2}, {2, P_TEMPO, 160}, {2, P_GHOST, 30}, {2, P_DRIVE, 35}, {2, P_WARPS, 20}, {2, P_ROLLS, 35},
    {2, P_FEVERY, 2}, {2, P_FTHEN, 1},
    /* 4 SCORPIO: the band, a hand's ghost notes, a fill every four bars */
    {3, P_KIT, 3}, {3, P_TEMPO, 119}, {3, P_GHOST, 20}, {3, P_AGE, 30}, {3, P_DRIVE, 30}, {3, P_HUMAN, 40}, {3, P_FEVERY, 2},
    /* 5 RJPASIN: RJPasin's guitars over a rolling break, the chords moving through A to D; the ghost in glitches */
    {4, P_KIT, 4}, {4, P_TEMPO, 170}, {4, P_GHOST, 45}, {4, P_CUTS, 55}, {4, P_ROLLS, 40}, {4, P_WARPS, 35},
    {4, P_COLORS, 40}, {4, P_FEVERY, 2}, {4, P_FTHEN, 1},
    /* 6 BUMP: late-night jazz on vinyl over a slowed break; a fill every eight bars, and then the next part: a song
     * that goes on by itself */
    {5, P_KIT, 5}, {5, P_TEMPO, 97}, {5, P_GHOST, 20}, {5, P_CUTS, 40}, {5, P_COLORS, 45}, {5, P_AGE, 30},
    {5, P_KEYP(9, 0), 80}, {5, P_FEVERY, 3}, {5, P_FTHEN, 1},
    /* 7 RUSH: the Amen's B, fast rolls, two of them: sixteenths on the first key, sixteenth triplets on the second */
    {6, P_SECT, 1}, {6, P_TEMPO, 174}, {6, P_GHOST, 50}, {6, P_CUTS, 50}, {6, P_ROLLS, 80}, {6, P_COLORS, 45},
    {6, P_KEYP(0, 0), 6}, {6, P_KEYP(1, 0), 7}, {6, P_DRIFT, 60}, {6, P_HUMAN, 30},
    /* 8 WARP: FATED's B, the game tune in warps and colours */
    {7, P_KIT, 6}, {7, P_SECT, 1}, {7, P_TEMPO, 186}, {7, P_GHOST, 65}, {7, P_WARPS, 60}, {7, P_COLORS, 55},
    {7, P_KEYP(6, 0), 75}, {7, P_KEYP(2, 0), 70},
    /* 9 SWUNG: BUMP's C, the trumpet, with swing; the echo in eighths, EUCLID at three over eight */
    {8, P_KIT, 5}, {8, P_SECT, 2}, {8, P_TEMPO, 100}, {8, P_GHOST, 25}, {8, P_SWING, 25}, {8, P_WARPS, 25},
    {8, P_KEYP(8, 0), 2}, {8, P_KEYP(1, 0), 3}, {8, P_HUMAN, 60}, {8, P_FEVERY, 2}, {8, P_FCHANCE, 60},
    /* 10 WIDE: SCORPIO's C (the record's part 4), the whole band, wide and worn */
    {9, P_KIT, 3}, {9, P_SECT, 2}, {9, P_TEMPO, 112}, {9, P_GHOST, 20}, {9, P_AGE, 35},
    {9, P_WIDTH, 70}, {9, P_COLORS, 20},
    /* 11 DUB: KENSHIN's jazz guitar in echoes, over its break */
    {10, P_KIT, 7}, {10, P_TEMPO, 125}, {10, P_GHOST, 35}, {10, P_COLORS, 85}, {10, P_WARPS, 15}, {10, P_FILTER, -10},
    {10, P_KEYP(8, 0), 3}, {10, P_KEYP(8, 1), 75}, {10, P_KEYP(8, 2), -30}, {10, P_KEYP(9, 0), 75},
    /* 12 MASH: HERO's chip song, faster, the ghost nearly all in, its other parts jammed in more often than not;
     * nothing comes back (DRIFT 100), and every second bar may end in a short fill and another part */
    {11, P_KIT, 2}, {11, P_TEMPO, 180}, {11, P_GHOST, 85}, {11, P_CUTS, 90}, {11, P_ROLLS, 70},
    {11, P_WARPS, 50}, {11, P_COLORS, 40}, {11, P_KEYP(1, 0), 60},
    {11, P_DRIFT, 100}, {11, P_FEVERY, 1}, {11, P_FCHANCE, 50}, {11, P_FSIZE, 0}, {11, P_FTHEN, 2},
    /* 13 TAPE: SCORPIO's B, the band in bends, brakes and scratches */
    {12, P_KIT, 3}, {12, P_SECT, 1}, {12, P_TEMPO, 119}, {12, P_GHOST, 55}, {12, P_CUTS, 20}, {12, P_ROLLS, 20},
    {12, P_WARPS, 90}, {12, P_COLORS, 20}, {12, P_AGE, 45}, {12, P_KEYP(3, 0), 55}, {12, P_PHRASE, 3},
    /* 14 GLITCH: the Amen's C in grains, crushed rolls; one pattern of two bars that never moves: a sequence the
     * dice wrote (PATTERN 14, DRIFT 0), the same at every PLAY */
    {13, P_SECT, 2}, {13, P_TEMPO, 160}, {13, P_GHOST, 90}, {13, P_CUTS, 70}, {13, P_ROLLS, 90}, {13, P_COLORS, 80},
    {13, P_KEYP(0, 0), 7}, {13, P_KEYP(0, 1), -20}, {13, P_KEYP(4, 1), 55}, {13, P_TIME, 1},
    {13, P_PATTERN, 14}, {13, P_DRIFT, 0}, {13, P_PHRASE, 0},
    /* 15 HALF: the amen at half speed, an octave down */
    {14, P_TEMPO, 84}, {14, P_GHOST, 30}, {14, P_DRIVE, 45}, {14, P_FILTER, -15}, {14, P_AGE, 30},
    /* 16 BLANK: no ghost, yours to shape */
    {15, P_GHOST, 0},
};

static void pk_factory(void)
{
    uint32_t i, k;
    memset(&pk_s, 0, sizeof pk_s);
    pk_s.magic = PK_MAGIC;
    for (i = 0; i < PV_SCENES; i++) {
        pv_defaults(pk_s.scn[i]);
        for (k = 0; k < PV_NKEYS; k++)
            pv_key_set(pk_s.scn[i], (int)k, PK_LAYOUT[i][k]);        /* (each effect with its own defaults) */
    }
    for (i = 0; i < sizeof PK_FACTORY / sizeof PK_FACTORY[0]; i++)
        pk_s.scn[PK_FACTORY[i].scene][PK_FACTORY[i].id] = PK_FACTORY[i].v;
    for (i = 0; i < PV_SCENES; i++)
        pv_fix(pk_s.scn[i]);
}

static void pk_load(void)                /* the saved scenes, or the factory's when there are none or they are another version's */
{
    int i, from, n = plat_store_load(OBJ_SCENES, &pk_s, sizeof pk_s);
    for (from = PK_COUNT_31; from <= PV_COUNT_33; from += PV_COUNT_33 - PK_COUNT_31)
        if (n == (int)(sizeof pk_s - sizeof(int16_t) * PV_SCENES * (uint32_t)(P_COUNT - from))
            && pk_s.magic == 0x504B5700u + (uint32_t)from) {
            pv_scenes_grow(&pk_s.scn[0][0], PV_SCENES, from);        /* an older version's: the same scenes, and what
                                                                      * it did not have yet as a fresh scene has it */
            pk_s.magic = PK_MAGIC;
            n = (int)sizeof pk_s;
            break;
        }
    if (n != (int)sizeof pk_s || pk_s.magic != PK_MAGIC) {
        pk_factory();
        return;
    }
    if (pk_s.cur >= PV_SCENES)
        pk_s.cur = 0;
    for (i = 0; i < PV_SCENES; i++)
        pv_fix(pk_s.scn[i]);
}

/* ------------------------------------------------------------------- text --- */
#define PK_TXT 96u
typedef struct {
    char t[PK_TXT];
    uint32_t n;
} pk_txt;
static void pk_t0(pk_txt *x)
{
    x->n = 0;
    x->t[0] = 0;
}
static void pk_ts(pk_txt *x, const char *s)
{
    while (s && *s && x->n < PK_TXT - 1u)
        x->t[x->n++] = *s++;
    x->t[x->n] = 0;
}
static void pk_tn(pk_txt *x, const char *s, uint32_t max)    /* at most max characters of s */
{
    while (s && *s && max-- && x->n < PK_TXT - 1u)
        x->t[x->n++] = *s++;
    x->t[x->n] = 0;
}
static void pk_ti(pk_txt *x, int32_t v)                      /* signed, no padding */
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0 && x->n < PK_TXT - 1u)
        x->t[x->n++] = '-';
    while (n && x->n < PK_TXT - 1u)
        x->t[x->n++] = t[--n];
    x->t[x->n] = 0;
}
static void pk_tsigned(pk_txt *x, int32_t v)                 /* +2, -1, 0 */
{
    if (v > 0)
        pk_ts(x, "+");
    pk_ti(x, v);
}
static uint32_t pk_h(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t pk_hs(uint32_t h, const char *s)
{
    while (*s)
        h = pk_h(h, (uint8_t)*s++);
    return pk_h(h, 0xFFu);
}
#define PK_H0 2166136261u

/* a setting's value as the screen writes it */
static void pk_val_text(pk_txt *o, int id, int v)
{
    static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const pv_pinfo_t *p = pv_info(id);
    pk_t0(o);
    switch (p->kind) {
    case PK_BI:
    case PK_ST:
        pk_tsigned(o, v);
        break;
    case PK_LIST: {                                          /* the v-th of "A|B|C" */
        const char *s = p->list;
        uint32_t n = 0;
        while (v > 0 && *s)
            if (*s++ == '|')
                v--;
        while (s[n] && s[n] != '|')
            n++;
        pk_tn(o, s, n);
        break;
    }
    case PK_NAME:
        pk_tn(o, pv_kit(v)->name, 12);
        break;
    case PK_NOTE:
        pk_ts(o, NOTE[(uint32_t)v % 12u]);
        pk_ti(o, v / 12 - 1);
        break;
    case PK_FX:
        pk_ts(o, pv_fx[clamp(v, 0, FX_COUNT - 1)].name);
        break;
    default:
        if (id == P_PATTERN && !v)
            pk_ts(o, "NEW");                                 /* (every PLAY rolls one) */
        else
            pk_ti(o, v);
        break;
    }
}

/* ------------------------------------------------------------------- state --- */
static struct {
    char msg[2][24];                     /* a short message over the header */
    uint32_t msg_until;
    uint32_t btn;                        /* the buttons held at the last input */
    uint32_t bt_t[NB];                   /* when each button went down */
    uint8_t bt_used[NB], bt_long[NB];    /* something was done with it while held; its long hold has fired */
    uint16_t pads_midi;                  /* the black keys held by MIDI notes */
    uint8_t page;                        /* PG_PLAY .. PG_TAPE, or PG_DICE (the GHOST page's second) */
    uint8_t fill_pg;                     /* ARP is held: the knobs are the FILL page's */
    uint8_t pat;                         /* the pattern the last PLAY rolled, 1 to 99 (0: none yet) */
    uint8_t run;                         /* PLAY, as the app asked for it */
    uint8_t touch;                       /* TOUCH as applied, +1 (0: not yet) */
    uint8_t all;                         /* draw everything again */
    uint8_t tape_was, keep_was, stopped_was;
    uint8_t tap_n;
    uint8_t plain;                       /* PLAIN (FX held): the ghost quiet */
    uint32_t wipe_t;                     /* a scene landed: a light runs over the wave from then (0: none) */
    uint8_t keep_i;                      /* KEEP's length: two, four, eight bars (0..2) */
    int16_t ul_v[3];                     /* FX's press let these locks go (P_LOCKS, P_ODDS 0 and 1): a hold for PLAIN */
    uint8_t ul_dirty;                    /* puts them back, and the scene's mark as it was */
    uint32_t ul_t;                       /* when (0: none) */
    uint8_t ck_off;                      /* SYNC off: a MIDI clock is not followed */
    uint8_t ck_n;                        /* the clock: beats in ck_beat, up to 9 */
    uint32_t ck_last, ck_tick, ck_pos;   /* ... its last tick (ms), its ticks, and ticks since its START (0: none) */
    uint32_t ck_beat[9];                 /* ... when its last beats came (plat_ticks24, as plat_midi_in_t24 stamps them) */
    uint32_t tap_t;                      /* the last tap, and the taps' gaps */
    uint16_t tap_gap[3];
    uint32_t enc_t[NE];                  /* when each knob last moved: two quick steps are a faster turn */
    uint32_t lit_t[4];                   /* a knob's value is lit for a moment after it moved */
    uint16_t scene_gen;
    uint32_t step_was;
    uint8_t st_kind[16];                 /* what happened at each step of the two bars: 1 a ghost cut, 2 a key, 4 an
                                          * effect key the ghost held, 8 one I held, 16 a rule put another slice there,
                                          * 32 a rule let it go by; the top two bits: a rule played it that many times more */
    int16_t mem[FX_COUNT][3];            /* each effect's settings as a key last had them, for when SELECT comes back
                                          * to it (mem_ok: it has been on a key since the start) */
    uint8_t mem_ok[FX_COUNT];
    uint32_t dice;
    const char *hint_was;                /* the hint the foot last showed */
    uint32_t sta_t, poll_t24, gap_max, gap_t, gap_show;
    uint32_t h_head, h_cell[16], h_steps, h_pads, h_tabs, h_knob, h_tape, h_sta, h_stb;
} pk_ui;

/* The keys are the hands' (app_tick, below): read in the 1 kHz timer interrupt, which owns this. The main loop reads
 * it to show it, and writes it only while the interrupt stands down (on = 0). */
static struct {
    volatile uint32_t keys;              /* held at the last tick */
    volatile uint16_t pads;              /* the black keys my fingers hold (not the locked, not the ghost's) */
    volatile int8_t pad;                 /* the black key held last: the knobs are its; -1 none */
    volatile uint8_t on;                 /* the interrupt reads the keys (0: it stands down) */
} pk_k;

static const uint8_t PK_WK[16] = PLAT_WHITE_KEYS, PK_BK[PV_NKEYS] = PLAT_BLACK_KEYS;
static const struct {
    uint8_t btn, tap, held, hold;
    const char *name;
} PK_BTN[] = {
#define X(b, name, tap, held, hold, text) {b, tap, held, hold, name},
    PV_BUTTONS(X)
#undef X
};
static const struct {
    uint8_t enc, job, arg;
} PK_KNOB[] = {
#define X(e, name, job, arg, text) {e, job, arg},
    PV_KNOBS(X)
#undef X
};
#define PK_NBTN (sizeof PK_BTN / sizeof PK_BTN[0])
#define PK_NKNOB (sizeof PK_KNOB / sizeof PK_KNOB[0])

/* ------------------------------------------------------------------ sound --- */
static float pk_l[APP_BLOCK], pk_r[APP_BLOCK];
static float pk_gain;                    /* glides to MASTER: no step at a block's edge */
static uint8_t pk_two;                   /* the second core runs: the room is its job */
static volatile uint8_t pk_quiet;        /* app_panic: silence */
static volatile uint32_t pk_over_n;      /* blocks that took too long */
#ifdef APP_LOG
static volatile uint32_t pk_blk_max, pk_blk_us, pk_blk_n;   /* the render's time since the last readout: the longest
                                                             * block (ticks), the sum (us) and the blocks */
static volatile uint32_t pk_blk_big, pk_blk_late;           /* ... the blocks over 2 ms, and over 90 % of their time */
static uint32_t pk_pf_t[3], pk_pf_c[3];  /* this block (pv_prof): when the heads and the colours ended; its slices
                                          * started, steps and pieces of ADPCM decoded */
static volatile uint16_t pk_w[11];       /* the longest block's parts, us: pv_begin, the heads, the colours, the rest of
                                          * pv_main, the room (or the wait for it), pv_end, the speaker and the output;
                                          * then the second core on, and its slices, steps and pieces */
static void pk_prof(int at)              /* (the engine, in the audio interrupt) */
{
    if (at >= 1 && at <= 2)
        pk_pf_t[at] = plat_ticks24();
    else if (at >= 10 && at <= 12)
        pk_pf_c[at - 10]++;
}
static inline uint16_t pk_us(uint32_t ticks) { return (uint16_t)(ticks / PLAT_TICKS_PER_US > 65535u ? 65535u : ticks / PLAT_TICKS_PER_US); }
#endif
static volatile uint32_t pk_mark_t;      /* when a key was sent to the engine (plat_ticks24) ... */
static volatile uint8_t pk_mark;
static volatile uint32_t pk_wait;        /* ... and how long it waited for its block, in ticks */
static volatile uint8_t pk_spk;          /* the built-in speaker plays: it has one channel (the left), so the sound is folded to
                                          * mono for it; headphones get the stereo */
static float pk_fold;                    /* the fold, glided: 0 stereo .. 0.5 mono */
static spk_voice_t pk_sv;                /* the speaker's voice (spk_voice.h): the jack empty, and no computer recording */
static float pk_sv_buf[APP_BLOCK];
static uint8_t pk_sv_on;                 /* pk_sv runs (else it starts afresh: its state would be stale) */
static float pk_vmix;                    /* the voice's share, glided 0..1 */

static void pk_job(uint32_t n) { pv_verb((int)n); }

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i;
    int on2, sv = 0;
    float gain = pk_quiet ? 0.0f : (float)master_q12 * (8300000.0f / 4096.0f), gm;
#ifdef APP_LOG
    uint32_t t0 = plat_ticks24(), tb, tm, tj, te;
    pk_pf_t[1] = pk_pf_t[2] = 0;
    pk_pf_c[0] = pk_pf_c[1] = pk_pf_c[2] = 0;
#endif
    if (n > APP_BLOCK)
        n = APP_BLOCK;
    if (pk_mark) {                                   /* a key's event is taken by this block */
        pk_wait = plat_ticks24() - pk_mark_t;
        pk_mark = 0;
    }
    pv_begin((int)n);
#ifdef APP_LOG
    tb = plat_ticks24();
#endif
    on2 = pk_two && pv_verb_busy() && plat_cpu2_on() && plat_cpu2_run(pk_job, n);
    pv_main((int)n);
#ifdef APP_LOG
    tm = plat_ticks24();
#endif
    if (!on2 || plat_cpu2_wait() != 0)
        pk_job(n);                                   /* one core, or an empty room: here */
#ifdef APP_LOG
    tj = plat_ticks24();
#endif
    pv_end(pk_l, pk_r, (int)n);
#ifdef APP_LOG
    te = plat_ticks24();
#endif
#ifndef PK_HOST_CLOCK
    sv = pk_spk && !plat_usb_audio_rec();            /* a computer records the USB audio before MASTER and the speaker:
                                                      * it gets the sound as it is */
#endif
    if (sv || pk_vmix > 0.0005f) {
        if (!pk_sv_on) {
            spk_voice_init(&pk_sv);
            pk_sv_on = 1;
        }
        pk_sv.trim_t = pv_speaker_trim();            /* the groove or fill that plays: its trim on the speaker */
        gm = gain > pk_gain ? gain : pk_gain;        /* MASTER as it is or where it glides to, the louder: the voice runs
                                                      * before it, so it limits only what would clip at the output */
        pk_sv.ceiling = gm * 16.0f > 8300000.0f ? SV_CEIL * (8300000.0f / gm) : SV_CEIL * 16.0f;
        for (i = 0; i < n; i++)
            pk_sv_buf[i] = 0.5f * (pk_l[i] + pk_r[i]);
        spk_voice_block(&pk_sv, pk_sv_buf, (int)n);
    } else {
        pk_sv_on = 0;
        pk_vmix = 0.0f;
    }
    for (i = 0; i < n; i++) {
        float l, r, d;
        pk_gain += (gain - pk_gain) * 0.004f;
        pk_fold += ((pk_spk ? 0.5f : 0.0f) - pk_fold) * 0.004f;
        d = (pk_r[i] - pk_l[i]) * pk_fold;            /* mono: each side (l + r) / 2, so a sound panned right is not lost */
        l = pk_l[i] + d;
        r = pk_r[i] - d;
        if (pk_sv_on) {                              /* the voice in or out over a few ms */
            pk_vmix += ((float)sv - pk_vmix) * 0.004f;
            l += (pk_sv_buf[i] - l) * pk_vmix;
            r += (pk_sv_buf[i] - r) * pk_vmix;
        }
        l *= pk_gain;
        r *= pk_gain;
        lr[2 * i] = (int32_t)(l > 8388000.0f ? 8388000.0f : l < -8388000.0f ? -8388000.0f : l);
        lr[2 * i + 1] = (int32_t)(r > 8388000.0f ? 8388000.0f : r < -8388000.0f ? -8388000.0f : r);
    }
#ifdef APP_LOG
    {
        uint32_t tz = plat_ticks24(), t = tz - t0;
        if (t > pk_blk_max) {                        /* the longest yet: where its time went */
            uint32_t h1 = pk_pf_t[1] ? pk_pf_t[1] : tm, h2 = pk_pf_t[2] ? pk_pf_t[2] : tm;
            pk_blk_max = t;
            pk_w[0] = pk_us(tb - t0);
            pk_w[1] = pk_us(h1 - tb);
            pk_w[2] = pk_us(h2 - h1);
            pk_w[3] = pk_us(tm - h2);
            pk_w[4] = pk_us(tj - tm);
            pk_w[5] = pk_us(te - tj);
            pk_w[6] = pk_us(tz - te);
            pk_w[7] = (uint16_t)on2;
            pk_w[8] = (uint16_t)pk_pf_c[0];
            pk_w[9] = (uint16_t)pk_pf_c[1];
            pk_w[10] = (uint16_t)pk_pf_c[2];
        }
        if (t >= 2000u * PLAT_TICKS_PER_US)
            pk_blk_big++;
        if (t >= APP_BLOCK * 900000u / 44118u * PLAT_TICKS_PER_US)   /* (2,611 us) */
            pk_blk_late++;
        if (pk_blk_n >= 100000u) {                   /* (never read for five minutes: the average stays an average) */
            pk_blk_us >>= 1;
            pk_blk_n >>= 1;
        }
        pk_blk_us += t / PLAT_TICKS_PER_US;
        pk_blk_n++;
    }
#endif
}

#ifdef APP_LOG
/* the readout's lines (main loop), each since the last readout: "blk max 812 avg 640 of 2901 n 1723" (microseconds; a
 * block's budget at 44,117.647 Hz), "over 0 cpu 22 two 1", "kit 1 sect 0 run 1 spk 1", "big 0 late 0" (blocks over
 * 2 ms, over 90 %), then the longest block's parts: "w beg 9 hd 512 co 280 mn 4" (pv_begin, the heads, the colours,
 * the rest of pv_main), "w job 30 end 60 out 70 on2 1" (the room or the wait for it, pv_end, the speaker and the
 * output; the second core), "w trig 1 step 1 dec 2" (slices started, steps, pieces of ADPCM decoded in it) */
void app_log(void (*line)(const char *t))
{
    static const char *const W[11] = {"w beg ", " hd ", " co ", " mn ", "w job ", " end ", " out ", " on2 ", "w trig ",
                                      " step ", " dec "};
    pk_txt t;
    uint16_t w[11];
    uint32_t f = plat_lock(), mx = pk_blk_max, us = pk_blk_us, n = pk_blk_n, big = pk_blk_big, late = pk_blk_late, i;
    for (i = 0; i < 11u; i++)
        w[i] = pk_w[i];
    pk_blk_max = 0;
    pk_blk_us = 0;
    pk_blk_n = 0;
    pk_blk_big = 0;
    pk_blk_late = 0;
    plat_unlock(f);
    pk_t0(&t);
    pk_ts(&t, "blk max ");
    pk_ti(&t, (int32_t)(mx / PLAT_TICKS_PER_US));
    pk_ts(&t, " avg ");
    pk_ti(&t, n ? (int32_t)(us / n) : -1);
    pk_ts(&t, " of ");
    pk_ti(&t, (int32_t)(APP_BLOCK * 1000000u / 44118u));
    pk_ts(&t, " n ");
    pk_ti(&t, (int32_t)n);
    line(t.t);
    pk_t0(&t);
    pk_ts(&t, "over ");
    pk_ti(&t, (int32_t)pk_over_n);
    pk_ts(&t, " cpu ");
    pk_ti(&t, (int32_t)plat_cpu_pct());
    pk_ts(&t, " two ");
    pk_ti(&t, pk_two);
    line(t.t);
    pk_t0(&t);
    pk_ts(&t, "kit ");
    pk_ti(&t, pv_val[P_KIT] + 1);
    pk_ts(&t, " sect ");
    pk_ti(&t, pv_val[P_SECT]);
    pk_ts(&t, " run ");
    pk_ti(&t, pv_ui.run);
    pk_ts(&t, " spk ");
    pk_ti(&t, pk_spk);
    line(t.t);
    pk_t0(&t);
    pk_ts(&t, "big ");
    pk_ti(&t, (int32_t)big);
    pk_ts(&t, " late ");
    pk_ti(&t, (int32_t)late);
    line(t.t);
    for (i = 0; i < 11u; i++) {
        if (i == 0u || i == 4u || i == 8u)
            pk_t0(&t);
        pk_ts(&t, W[i]);
        pk_ti(&t, w[i]);
        if (i == 3u || i == 7u || i == 10u)
            line(t.t);
    }
}
#endif

void app_overload(void) { pk_over_n = pk_over_n + 1u; }   /* audio interrupt: a block took over 90 % of its time */

void app_panic(void) { pk_quiet = 1; }

void app_init(void)
{
    int i;
#ifdef APP_LOG
    pv_prof = pk_prof;                               /* where each block's time goes, for the readout */
#endif
    pv_init(pv_bank_data, 44117.647f);               /* (the FM-1's true rate) */
    pk_load();
    for (i = 0; i < P_COUNT; i++)
        pv_val[i] = pk_s.scn[pk_s.cur][i];
    pk_k.pad = -1;
    pk_ui.page = PG_PLAY;                            /* (the page a fresh start shows) */
    pk_quiet = 0;
    if (plat_cpu2_set(1) == 0)
        pk_two = 1;                                  /* else one core does it all */
}

/* --------------------------------------------------------------- messages --- */
void app_say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 23u && a && a[i]; i++)
        pk_ui.msg[0][i] = a[i];
    pk_ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        pk_ui.msg[1][i] = b[i];
    pk_ui.msg[1][i] = 0;
    pk_ui.msg_until = (plat_ms() + 1400u) | 1u;
    if (ann_on()) {                                  /* and to a screen reader */
        pk_txt t;
        pk_t0(&t);
        pk_ts(&t, pk_ui.msg[0]);
        if (pk_ui.msg[1][0]) {
            pk_ts(&t, " ");
            pk_ts(&t, pk_ui.msg[1]);
        }
        ann_say(t.t, 0, ANN_NOW);
    }
}

static void pk_say_num(const char *a, const char *b, int32_t n)   /* "SCENE 5" and a second word */
{
    pk_txt t;
    pk_t0(&t);
    pk_ts(&t, a);
    pk_ts(&t, " ");
    pk_ti(&t, n);
    app_say(t.t, b);
}

static void pk_say_val(int id)                       /* a setting's name and its value */
{
    pk_txt t;
    pk_val_text(&t, id, pv_val[id]);
    app_say(pv_info(id)->name, t.t);
}

static void pk_val_text_add(pk_txt *o, int id)   /* the setting's value, added to what o holds */
{
    pk_txt v;
    pk_val_text(&v, id, pv_val[id]);
    pk_ts(o, v.t);
}

/* a screen reader that has just started listening (or asks) hears where things stand */
static void pk_speak(uint32_t now)
{
    if (ann_on() && ann_where()) {
        pk_txt t;
        pk_t0(&t);
        pk_ts(&t, APP_NAME ". SCENE ");
        pk_ti(&t, pk_s.cur + 1);
        pk_ts(&t, ". KIT ");
        pk_tn(&t, pv_kit(pv_val[P_KIT])->name, 12);
        pk_ts(&t, ". SECTION ");
        pk_val_text_add(&t, P_SECT);
        pk_ts(&t, ". ");
        pk_ts(&t, pv_page_name[pk_ui.page]);
        pk_ts(&t, " PAGE. ");
        pk_ts(&t, pk_ui.run ? "PLAYING" : "STOPPED");
        ann_say(t.t, 0, ANN_NOW);
    }
    ann_tick(now);
}

/* --------------------------------------------------------------- settings --- */
static int pk_key_fx(int key) { return clamp(pv_val[P_KEY(key)], 0, FX_COUNT - 1); }   /* the effect a black key holds */

/* What the four knobs turn. With a black key held (key >= 0) they are that key's: its effect's settings on K1 to K3,
 * where the effect has them, and its lock on K4 (P_LOCKS stands for it here: the lock is three numbers, pk_lock's).
 * Otherwise, while ARP is held, the FILL page; otherwise the page picked. -1: the knob has nothing. */
static int pk_page_for(int key) { return key >= 0 && key < PV_NKEYS ? PG_KEY : pk_ui.fill_pg ? PG_FILL : pk_ui.page; }
static int pk_page(void) { return pk_page_for(pk_k.pad); }
static int pk_slot_id(int key, int slot)
{
    if (key < 0 || key >= PV_NKEYS)
        return pv_param_at(pk_page_for(-1), slot);
    if (slot == 3)
        return P_LOCKS;
    return pv_fxp[pk_key_fx(key)][slot].name ? P_KEYP(key, slot) : -1;
}

static void pk_touch_apply(void)         /* TOUCH: how the keys are read. It is the panel's, the same in every scene */
{
    static const int8_t SENS[4] = {0, 3, 0, -3}, CURVE[4] = {0, -3, 0, 3};
    int t = clamp(pv_val[P_TOUCH], 0, 3), i;
    uint32_t k;
    if ((int)pk_ui.touch == t + 1)
        return;
    for (i = 0; i < PV_SCENES; i++)
        pk_s.scn[i][P_TOUCH] = (int16_t)t;
    if ((pk_ui.touch == 1u) != (t == 0) || !pk_ui.touch) {   /* the keys change hands: every one let go first */
        pk_k.on = 0;                                 /* (the interrupt stands down: an interrupt runs whole, so from
                                                      * this store on its state and its queue are the main loop's) */
        for (k = 0; k < 16u; k++)
            if (pk_k.keys >> PK_WK[k] & 1u)
                pv_hand_key((int)k, 0, 0);
        for (k = 0; k < PV_NKEYS; k++)
            if (pk_k.pads >> k & 1u) {
                pv_hand_pad((int)k, 0);
                pv_press[k] = PV_NOPRESS;
            }
        pk_k.keys = 0;
        pk_k.pads = 0;
        pk_k.pad = -1;
        touch_on(t != 0);
    }
    touch_sens(SENS[t]);
    touch_curve(CURVE[t]);
    pk_ui.touch = (uint8_t)(t + 1);
    pk_k.on = 1;
}

static void pk_set(int id, int v)        /* a setting to v, within its range */
{
    v = pv_clamp(id, v);
    if (v == pv_val[id])
        return;
    pv_val[id] = (int16_t)v;
    pk_dirty = 1;
    if (id == P_TOUCH)
        pk_touch_apply();
    if (id == P_KIT)                                 /* a kit with fewer grooves: its last, not one it does not have */
        pv_val[P_SECT] = (int16_t)pv_clamp(P_SECT, pv_val[P_SECT]);
    if (id == P_GHOST && pk_ui.plain) {              /* GHOST turned: PLAIN is over */
        pk_ui.plain = 0;
        pv_ev_plain(0);
    }
}

/* SELECT with a black key held: the key takes the next effect of the library, or the one before; past the last comes
 * the first. The effect arrives as a key last had it, or as the library has it. The four numbers change together, so
 * the engine never sees an effect with another's settings. */
static void pk_pick(int key, int32_t e)
{
    int16_t v[P_COUNT];
    int was = pk_key_fx(key), fx = (((was + (int)e) % FX_COUNT) + FX_COUNT) % FX_COUNT, i;
    uint32_t f;
    for (i = 0; i < 3; i++)
        pk_ui.mem[was][i] = pv_val[P_KEYP(key, i)];
    pk_ui.mem_ok[was] = 1;
    for (i = 0; i < P_COUNT; i++)
        v[i] = pv_val[i];
    pv_key_set(v, key, fx);
    if (pk_ui.mem_ok[fx])
        for (i = 0; i < 3; i++)
            v[P_KEYP(key, i)] = pk_ui.mem[fx][i];
    pv_fix(v);
    f = plat_lock();
    for (i = 0; i < 4; i++)
        pv_val[P_KEY(key) + i] = v[P_KEY(key) + i];
    plat_unlock(f);
    pk_dirty = 1;
    app_say(pv_fx[fx].group, pv_fx[fx].name);
}

/* The locks. A key's lock is free, a part lock (its effect comes and goes: there for a quarter, half or three
 * quarters of the beats, which ones the engine's dice say) or locked on: pv_lock_get reads it out of three numbers
 * (P_LOCKS, P_ODDS). They are written here and nowhere else, together, so the engine never sees a key between two. */
static uint32_t pk_locked(void) { return (uint32_t)pv_val[P_LOCKS]; }                        /* keys locked on */
static uint32_t pk_parted(void) { return (uint32_t)(pv_val[P_ODDS] | pv_val[P_ODDS + 1]); }  /* keys part locked */
static void pk_locks_put(int on, int odds0, int odds1)
{
    uint32_t f;
    if (on == pv_val[P_LOCKS] && odds0 == pv_val[P_ODDS] && odds1 == pv_val[P_ODDS + 1])
        return;
    f = plat_lock();
    pv_val[P_LOCKS] = (int16_t)on;
    pv_val[P_ODDS] = (int16_t)odds0;
    pv_val[P_ODDS + 1] = (int16_t)odds1;
    plat_unlock(f);
    pk_dirty = 1;
}

/* K4 with a black key held. A quick twist goes all the way: right locks the key's effect on, left lets it go. One
 * click at a time steps through the part locks between: FREE, 25%, 50%, 75%, LOCKED. */
static const char *const PK_LOCK_SAY[] = {"FREE", "LOCK 25%", "LOCK 50%", "LOCK 75%", "LOCKED"};
static const char *const PK_LOCK_VAL[] = {"OFF", "25%", "50%", "75%", "ON"};
typedef char pk_lock_names[sizeof PK_LOCK_SAY / sizeof PK_LOCK_SAY[0] == PV_LOCK_ON + 1
                           && sizeof PK_LOCK_VAL / sizeof PK_LOCK_VAL[0] == PV_LOCK_ON + 1 ? 1 : -1];
static void pk_lock(int key, int32_t e, int fast)
{
    int16_t v[P_COUNT];
    int to = fast ? (e > 0 ? PV_LOCK_ON : 0) : clamp(pv_lock_get(pv_val, key) + (int)e, 0, PV_LOCK_ON);
    v[P_LOCKS] = pv_val[P_LOCKS];
    v[P_ODDS] = pv_val[P_ODDS];
    v[P_ODDS + 1] = pv_val[P_ODDS + 1];
    pv_lock_put(v, key, to);
    pk_locks_put(v[P_LOCKS], v[P_ODDS], v[P_ODDS + 1]);
    app_say(pv_fx[pk_key_fx(key)].name, PK_LOCK_SAY[to]);
}

static void pk_scene(int n)              /* scene n: on the next bar while it plays, at once when stopped */
{
    n = clamp(n, 0, PV_SCENES - 1);
    if (n == pk_s.cur)
        return;
    pk_s.cur = (uint8_t)n;
    pv_ev_scene(pk_s.scn[n], !pk_ui.run);
    pk_say_num("SCENE", pk_ui.run ? "NEXT BAR" : "", n + 1);
}

static void pk_save(void)                /* the settings as they are become the scene (the sound stops a moment) */
{
    int16_t was[P_COUNT];
    int i;
    if (pv_scene_pending()) {                        /* PRESET turned while playing: the number is the next scene's, */
        app_say("SAVE", "AFTER THE BAR");            /* the settings still the last one's; saving now would write */
        return;                                      /* the last scene's settings over the next one */
    }
    for (i = 0; i < P_COUNT; i++) {
        was[i] = pk_s.scn[pk_s.cur][i];
        pk_s.scn[pk_s.cur][i] = pv_val[i];
    }
    if (plat_store_save(OBJ_SCENES, &pk_s, sizeof pk_s) == 0) {
        pk_dirty = 0;
        pk_say_num("SCENE", "SAVED", pk_s.cur + 1);
    } else {
        for (i = 0; i < P_COUNT; i++)                /* (nothing was written: the scene is the one the store has, */
            pk_s.scn[pk_s.cur][i] = was[i];          /* the one RESET goes back to and a later save keeps) */
        app_say("SAVE", "FAILED");
    }
}

/* FX and SAVE held: the factory's sixteen scenes again, as this version has them (an update keeps the scenes that
 * were saved, so this is the way to its new ones). TOUCH is the panel's and stays. */
static void pk_restore(void)
{
    int i, cur = pk_s.cur, touch = pv_val[P_TOUCH];
    pk_factory();
    pk_s.cur = (uint8_t)cur;
    for (i = 0; i < PV_SCENES; i++)
        pk_s.scn[i][P_TOUCH] = (int16_t)touch;
    if (plat_store_save(OBJ_SCENES, &pk_s, sizeof pk_s) != 0) {
        pk_load();                                   /* (nothing was written: the scenes are the store's again, or */
        pk_s.cur = (uint8_t)cur;                     /* the next save would write the factory's over them) */
        for (i = 0; i < PV_SCENES; i++)
            pk_s.scn[i][P_TOUCH] = (int16_t)touch;
        app_say("SAVE", "FAILED");
        return;
    }
    pv_ev_reset(pk_s.scn[cur]);
    app_say("FACTORY", "SCENES");
}

static uint32_t pk_dice(void)            /* new dice for the ghost */
{
#ifdef PLAT_HOST
    pk_ui.dice = pk_ui.dice * 1664525u + 1013904223u;        /* (the simulator: the same every run) */
#else
    pk_ui.dice = (pk_ui.dice ^ plat_ticks24()) * 2654435761u + plat_ms();
#endif
    return pk_ui.dice | 1u;
}

static void pk_tap(uint32_t now)         /* tap tempo: the mean of the last gaps (up to three) */
{
    uint32_t gap = now - pk_ui.tap_t, sum = 0, i;
    pk_ui.tap_t = now;
    if (gap < 180u || gap > 1100u) {     /* the first tap of a run */
        pk_ui.tap_n = 0;
        app_say("TAP", "AGAIN");
        return;
    }
    if (pk_ui.tap_n < 3u)
        pk_ui.tap_n++;
    for (i = pk_ui.tap_n - 1u; i > 0u; i--)
        pk_ui.tap_gap[i] = pk_ui.tap_gap[i - 1u];
    pk_ui.tap_gap[0] = (uint16_t)gap;
    for (i = 0; i < pk_ui.tap_n; i++)
        sum += pk_ui.tap_gap[i];
    pk_set(P_TEMPO, (int)((60000u * pk_ui.tap_n + sum / 2u) / sum));
    pk_say_val(P_TEMPO);
}

/* ---------------------------------------------------------------- actions --- */
/* what a button does (pv_map.h PV_BUTTONS says which button): on 1 a press, a hold beginning or a long hold reached;
 * on 0 a hold ending (only the "while held" actions get that) */
static void pk_act(int a, int on, uint32_t now)
{
    switch (a) {
    case A_PLAY:
        pk_ui.run = (uint8_t)!pk_ui.run;
        if (pk_ui.run) {                             /* new dice, and they have a number: PATTERN can ask for them again */
            pk_ui.pat = (uint8_t)(1u + (pk_dice() >> 8) % 99u);
            pv_seed(pv_pattern_seed(pk_ui.pat));
        }
        pv_ev_play(pk_ui.run);
        app_say(pk_ui.run ? "PLAY" : "STOP", "");
        break;
    case A_TAPE:
        pv_ev_tape();
        break;
    case A_WIPE:
        pv_ev_wipe();
        break;
    case A_TAP:
        pk_tap(now);
        break;
    case A_SYNC:                                     /* follow a MIDI clock, or not */
        pk_ui.ck_off = (uint8_t)!pk_ui.ck_off;
        if (pk_ui.ck_off)
            pv_clock(0.0f);
        pk_ui.ck_n = 0;
        pk_ui.tap_n = 0;                             /* (and the press that began the hold was no tap) */
        pk_ui.tap_t = now - 5000u;
#ifdef PK_HOST_CLOCK
        app_say("SYNC", pk_ui.ck_off ? "OFF: OWN TEMPO" : "ON: THE HOST");
#else
        app_say("SYNC", pk_ui.ck_off ? "OFF" : "ON: MIDI CLOCK");
#endif
        break;
    case A_KEEP:
        pv_ev_keep();
        break;
    case A_KEEPLEN:                                  /* KEEP four bars, eight, two: the bars up to SEQ's press */
        pk_ui.keep_i = (uint8_t)((pk_ui.keep_i + 1u) % 3u);
        pv_ev_keep_bars(pk_ui.keep_i);
        pk_ui.plain = 0;
        pk_say_num("KEEP", "BARS", 2 << pk_ui.keep_i);
        break;
    case A_PLAIN:                                    /* the bare break; the knobs stay where they are */
        if (pk_ui.ul_t && now - pk_ui.ul_t < PV_HOLD_MS + 200u) {   /* (the locks the press let go, back) */
            pk_locks_put(pk_ui.ul_v[0], pk_ui.ul_v[1], pk_ui.ul_v[2]);
            pk_dirty = pk_ui.ul_dirty;
        }
        pk_ui.ul_t = 0;
        pk_ui.plain = (uint8_t)!pk_ui.plain;
        pv_ev_plain(pk_ui.plain);
        app_say("PLAIN", pk_ui.plain ? "THE GHOST IS QUIET" : "THE GHOST IS BACK");
        break;
    case A_FILL:
        pv_ev_fill(on);
        pk_ui.fill_pg = (uint8_t)on;                 /* (and the knobs are the FILL page's while it is held) */
        if (on)
            app_say("FILL", "");
        break;
    case A_UNLOCK:                                   /* every lock lets go, the part locks too */
        pk_ui.ul_v[0] = pv_val[P_LOCKS];             /* (kept, should the press become a hold: PLAIN) */
        pk_ui.ul_v[1] = pv_val[P_ODDS];
        pk_ui.ul_v[2] = pv_val[P_ODDS + 1];
        pk_ui.ul_dirty = pk_dirty;
        pk_ui.ul_t = now | 1u;
        if (pk_locked() | pk_parted()) {
            pk_locks_put(0, 0, 0);
            app_say("LOCKS", "ALL FREE");
        } else {
            app_say("NO KEY", "IS LOCKED");
        }
        break;
    case A_RESET:
        pk_ui.plain = 0;
        pv_ev_reset(pk_s.scn[pk_s.cur]);
        pk_say_num("RESET: SCENE", "", pk_s.cur + 1);
        break;
    case A_SAVE:
        if (pk_ui.btn >> B_FX & 1u)                  /* with FX held too: the factory's scenes */
            pk_restore();
        else
            pk_save();
        break;
    case A_PG_PLAY:
        pk_ui.page = PG_PLAY;
        app_say("PLAY", "PAGE");
        break;
    case A_PG_GHOST:                                 /* and again: the DICE page behind it */
        pk_ui.page = pk_ui.page == PG_GHOST ? PG_DICE : PG_GHOST;
        app_say(pv_page_name[pk_ui.page], "PAGE");
        break;
    case A_PG_FEEL:
        pk_ui.page = PG_FEEL;
        app_say("FEEL", "PAGE");
        break;
    case A_PG_SLICE:
        pk_ui.page = PG_SLICE;
        app_say("SLICE", "PAGE");
        break;
    case A_PG_TAPE:
        pk_ui.page = PG_TAPE;
        app_say("TAPE", "PAGE");
        break;
    case A_SECT_DN:                                  /* round the kit's grooves; both buttons: A */
    case A_SECT_UP: {
        int n = pv_kit(pv_val[P_KIT])->nsec, other = a == A_SECT_DN ? B_OCTUP : B_OCTDN;
        pk_set(P_SECT, (pk_ui.btn >> other & 1u) ? 0 : (pv_val[P_SECT] + (a == A_SECT_DN ? n - 1 : 1)) % n);
        pk_say_val(P_SECT);
        break;
    }
    default:
        break;
    }
}

/* a knob moved e steps. fast: 0 slow, 1 quick, 2 quicker */
static void pk_nudge(int id, int32_t e, int fast)
{
    int kind = pv_info(id)->kind, step = 1;
    if (kind == PK_PCT || kind == PK_BI)
        step = fast == 2 ? 4 : fast == 1 ? 2 : 1;
    else if (kind == PK_BPM)
        step = fast == 2 ? 5 : fast == 1 ? 2 : 1;
    pk_set(id, pv_val[id] + (int)e * step);
}

static void pk_turn(uint32_t ki, int32_t e, uint32_t now)
{
    int enc = PK_KNOB[ki].enc, id, key = pk_k.pad;
    uint32_t dt = now - pk_ui.enc_t[enc];
    int fast = e > 1 || e < -1 || dt < 35u ? 2 : dt < 70u ? 1 : 0;
#ifdef PLAT_HOST
    if (plat_host_exact)
        fast = 0;                                    /* (the script's "spin": exactly that many steps) */
#endif
    pk_ui.enc_t[enc] = now;
    switch (PK_KNOB[ki].job) {
    case KJ_PARAM:
        id = PK_KNOB[ki].arg;
        pk_nudge(id, e, fast);
        pk_say_val(id);
        break;
    case KJ_SCENE:
        pk_scene((int)pk_s.cur + (int)e);
        break;
    case KJ_PICK:                                    /* with a black key held: which effect it holds */
        if (key >= 0) {
            pk_pick(key, e);
            break;
        }
        id = PK_KNOB[ki].arg;
        pk_nudge(id, e, fast);
        pk_say_val(id);
        break;
    default:                                         /* KJ_SLOT: a knob of the page shown, or of the key held */
        id = pk_slot_id(key, PK_KNOB[ki].arg);
        if (id < 0)
            break;
        pk_ui.lit_t[PK_KNOB[ki].arg & 3] = now | 1u;
        if (id == P_LOCKS) {
            pk_lock(key, e, fast);
            break;
        }
        if (id == P_PATTERN && !pv_val[id] && e > 0 && pk_ui.pat) {
            pk_set(id, pk_ui.pat);                   /* from NEW, to the right: the dice that play now are kept */
            pk_say_num("PATTERN", "KEPT", pk_ui.pat);
            break;
        }
        pk_nudge(id, e, fast);
        if (ann_on()) {
            pk_txt s, t;
            pk_t0(&s);
            pk_ts(&s, pv_info(id)->name);
            pk_ts(&s, " ");
            pk_val_text(&t, id, pv_val[id]);
            pk_ts(&s, t.t);
            ann_later(s.t, 0, 300u, now);
        }
        break;
    }
}

/* ------------------------------------------------------------------ input --- */
static void pk_mark_now(void)            /* a key went to the engine: time how long its block takes to come */
{
    if (!pk_mark) {
        pk_mark_t = plat_ticks24();
        pk_mark = 1;
    }
}

/* --------------------------------------------------------------- the hands --- */
/* The keys are read here, in the 1 kHz timer interrupt, and not in the main loop: a slice or an effect is on its way
 * to the engine within a millisecond of the scan seeing it, whatever the main loop is busy with (a strip of the
 * screen going out to the LCD; the USB start the platform tries once a second, 25 ms long, while no cable is in). The
 * key scan runs in this same interrupt just before, so nothing here can meet it half way. Whole numbers only, but
 * for the touch library's own pressure (which the scan's side of that library does in floating point too). */
static void pk_pad_shown(void)           /* the black key whose knobs show: another one still held, or none */
{
    int p, shown = -1;
    for (p = PV_NKEYS - 1; p >= 0; p--)
        if (pk_k.pads >> p & 1u) {
            shown = p;
            break;
        }
    pk_k.pad = (int8_t)shown;
}

void app_tick(void)
{
    uint32_t keys, was, i;
    int live;
    if (!pk_k.on)
        return;
    live = touch_is_on();
    if (live) {
        touch_poll();                                /* the sensed keys' presses, velocities and pressure */
        keys = touch_keys();
    } else {
        keys = plat_keys();
    }
    was = pk_k.keys;
    if (keys == was && !pk_k.pads)
        return;                                      /* (nothing moved and no key to weigh: most ticks) */
    for (i = 0; i < 16u; i++) {                      /* the white keys: the slices */
        uint32_t k = PK_WK[i], bit = 1u << k;
        if ((keys & bit) && !(was & bit)) {
            uint32_t v = live ? touch_vel(k) : 100u;
            pv_hand_key((int)i, 1, (int)(v < 1u ? 1u : v > 127u ? 127u : v));
            pk_mark_now();
        } else if (!(keys & bit) && (was & bit)) {
            pv_hand_key((int)i, 0, 0);
        }
    }
    for (i = 0; i < PV_NKEYS; i++) {                 /* the black keys: the effects */
        uint32_t k = PK_BK[i], bit = 1u << k;
        int sensed = live && i < PV_PRESS_KEYS;
        if ((keys & bit) && !(was & bit)) {
            pv_press[i] = (uint8_t)(sensed ? touch_pressure(k) : PV_NOPRESS);
            pv_hand_pad((int)i, 1);
            pk_mark_now();
            pk_k.pads = (uint16_t)(pk_k.pads | 1u << i);
            pk_k.pad = (int8_t)i;
        } else if (!(keys & bit) && (was & bit)) {
            pv_hand_pad((int)i, 0);
            pv_press[i] = PV_NOPRESS;
            pk_k.pads = (uint16_t)(pk_k.pads & ~(1u << i));
            if (pk_k.pad == (int8_t)i)
                pk_pad_shown();
        } else if ((keys & bit) && sensed) {
            pv_press[i] = touch_pressure(k);         /* how hard it is leant on */
        }
    }
    pk_k.keys = keys;
}

/* A MIDI clock (SYNC, SEL held: on as it starts). 24 ticks a beat: the tempo from its last eight beats, as they
 * landed (fm1.toml midi_stamp), finer than TEMPO's whole numbers; and every 96th tick from its START a bar line the
 * steps are pulled to; START and STOP start and stop. A clock that stops for a second leaves TEMPO where it took it.
 * (The VIBE's host gives its own tempo.) */
#ifndef PK_HOST_CLOCK
static void pk_clock(uint32_t st, uint32_t now, uint32_t t24)
{
    uint32_t n, i;
    if (pk_ui.ck_off)
        return;
    if (st == 0xFAu || st == 0xFBu) {                /* START, CONTINUE */
        if (!pk_ui.run)
            pk_act(A_PLAY, 1, now);
        pk_ui.ck_pos = 1;
        return;
    }
    if (st == 0xFCu) {                               /* STOP */
        if (pk_ui.run)
            pk_act(A_PLAY, 1, now);
        pk_ui.ck_pos = 0;
        return;
    }
    if (st != 0xF8u)
        return;
    if (now - pk_ui.ck_last > 500u) {                /* a clock again after a gap: its tempo from the start */
        pk_ui.ck_n = 0;
        pk_ui.ck_tick = 0;
    }
    pk_ui.ck_last = now;
    if (pk_ui.ck_pos && pk_ui.run) {                 /* the tick's number from START: every 96th a bar line */
        n = pk_ui.ck_pos++ - 1u;
        if (n && n % 96u == 0u)
            pv_ev_bar();
    }
    if (pk_ui.ck_tick++ % 24u)
        return;
    n = pk_ui.ck_n;
    if (n >= 2u) {                                   /* a jump in tempo: the beats before it are forgotten */
        float last = (float)(t24 - pk_ui.ck_beat[n - 1u]), mean = (float)(pk_ui.ck_beat[n - 1u] - pk_ui.ck_beat[0]) / (float)(n - 1u);
        if (last > mean * 1.06f || last * 1.06f < mean) {
            pk_ui.ck_beat[0] = pk_ui.ck_beat[n - 1u];
            n = 1u;
        }
    }
    if (n == 9u) {
        for (i = 0; i < 8u; i++)
            pk_ui.ck_beat[i] = pk_ui.ck_beat[i + 1u];
        n = 8u;
    }
    pk_ui.ck_beat[n++] = t24;
    pk_ui.ck_n = (uint8_t)n;
    if (n >= 3u) {
        float bpm = 60.0f * 1e6f * (float)PLAT_TICKS_PER_US * (float)(n - 1u) / (float)(t24 - pk_ui.ck_beat[0]);
        pv_clock(bpm);
        if ((int)(bpm + 0.5f) != pv_val[P_TEMPO])
            pk_set(P_TEMPO, (int)(bpm + 0.5f));
    }
}
#endif

/* MIDI notes play it too: 36..51 (C1 up) the sixteen slices, 60..70 (C4 up) the eleven black keys */
static void pk_midi(void)
{
    static uint16_t sl_midi;                         /* the slices a MIDI note holds down */
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        int down;
#ifndef PK_HOST_CLOCK
        if (st == 0xF0u) {                           /* the clock and its START and STOP */
#ifdef PLAT_HOST
            pk_clock((pkt >> 8) & 0xFFu, plat_ms(), plat_ms() * 1000u * PLAT_TICKS_PER_US);   /* (the host's ticks24
                                                      * are the computer's time; its ms are the script's) */
#else
            pk_clock((pkt >> 8) & 0xFFu, plat_ms(), plat_midi_in_t24());
#endif
            continue;
        }
#endif
        if (st == 0xB0u && (d1 == 120u || d1 == 123u)) {   /* ALL SOUND OFF / ALL NOTES OFF (a DAW's stop, a cable
                                                      * pulled by a host that says so): what MIDI holds is let go */
            uint32_t p;
            for (p = 0; p < 16u; p++)
                if (sl_midi >> p & 1u)
                    pv_ev_key((int)p, 0, 0);
            sl_midi = 0;
            for (p = 0; p < PV_NKEYS; p++)
                if ((pk_ui.pads_midi >> p & 1u) && !(pk_k.pads >> p & 1u))
                    pv_ev_pad((int)p, 0);
            pk_ui.pads_midi = 0;
            continue;
        }
        if (st == 0x90u && d2)
            down = 1;
        else if (st == 0x80u || st == 0x90u)
            down = 0;
        else
            continue;
        if (d1 >= 36u && d1 < 52u) {
            pv_ev_key((int)d1 - 36, down, (int)d2);
            if (down)
                sl_midi |= (uint16_t)(1u << (d1 - 36u));
            else
                sl_midi &= (uint16_t)~(1u << (d1 - 36u));
        } else if (d1 >= 60u && d1 < 60u + PV_NKEYS) {
            uint32_t p = d1 - 60u;
            if (pk_k.pads >> p & 1u) {                /* (a finger holds it: the finger's. A note let go meanwhile is
                                                      * let go all the same, or the key would show held for good) */
                if (!down)
                    pk_ui.pads_midi &= (uint16_t)~(1u << p);
                continue;
            }
            pv_press[p] = PV_NOPRESS;
            pv_ev_pad((int)p, down);
            if (down)
                pk_ui.pads_midi |= (uint16_t)(1u << p);
            else
                pk_ui.pads_midi &= (uint16_t)~(1u << p);
        }
    }
#ifndef PK_HOST_CLOCK
    if (pk_ui.ck_n && plat_ms() - pk_ui.ck_last > 1000u) {   /* the clock stopped: TEMPO rules, where the clock left it */
        pk_ui.ck_n = 0;
        pv_clock(0.0f);
    }
#endif
}

static void pk_buttons(uint32_t btn, uint32_t now)
{
    uint32_t i, was = pk_ui.btn;
    pk_ui.btn = btn;                                 /* (an action may ask what else is down) */
    for (i = 0; i < PK_NBTN; i++) {
        uint32_t b = PK_BTN[i].btn, bit = 1u << b;
        int down = (btn & bit) != 0u, before = (was & bit) != 0u;
        if (down && !before) {
            pk_ui.bt_t[b] = now;
            pk_ui.bt_used[b] = pk_ui.bt_long[b] = 0;
            if (PK_BTN[i].held != A_NONE)
                pk_act(PK_BTN[i].held, 1, now);
            else if (PK_BTN[i].tap != A_NONE)
                pk_act(PK_BTN[i].tap, 1, now);
        } else if (!down && before) {
            if (PK_BTN[i].held != A_NONE) {
                pk_act(PK_BTN[i].held, 0, now);
                if (PK_BTN[i].tap != A_NONE && !pk_ui.bt_used[b] && now - pk_ui.bt_t[b] < PV_HOLD_MS)
                    pk_act(PK_BTN[i].tap, 1, now);   /* tapped alone */
            } else if (PK_BTN[i].tap == A_NONE && !pk_ui.bt_long[b]) {
                app_say(PK_BTN[i].name, "HOLD IT");  /* its one job is a long hold: let go too soon */
            }
        } else if (down && PK_BTN[i].hold != A_NONE && !pk_ui.bt_long[b] && now - pk_ui.bt_t[b] >= PV_HOLD_MS) {
            pk_ui.bt_long[b] = 1;
            pk_act(PK_BTN[i].hold, 1, now);
        }
    }
}

/* the lights. Buttons: lit what is on, the rest glowing. White keys: the slice that sounds lit, where the break is
 * underneath at the middle level, the loop's other slices glowing. Black keys: an effect that is on lit (a locked one
 * at the middle level), the others glowing. A part-locked key is told from both: at the middle level on its beats and
 * dark between them, so it blinks its pattern. */
static void pk_leds(uint32_t now)
{
    uint32_t b = 0, kb = 0, km = 0, kd = 0, i, blink = (now >> 7) & 1u, all = (1u << NB) - 1u;
    uint32_t on = pv_ui.pads_on, la = pk_locked(), pa = pk_parted(), gh = pv_ui.pads_ghost, mine = (uint32_t)pk_k.pads | pk_ui.pads_midi;
    int tape = pv_ui.tape, run = pv_ui.run, beat = run && pv_ui.beat, sect = pv_val[P_SECT];
    int start = clamp(pv_val[P_START], 1, 16) - 1, len = clamp(pv_val[P_LENGTH], 1, 16);
    int sl = pv_ui.slice, bs = pv_ui.base_slice;
    if (beat)
        b |= LED_PLAY_GREEN | 1u << B_SEL;           /* the tempo, on PLAY and on the tap button */
    if (tape == PV_TAPE_PLAY || ((tape == PV_TAPE_WAIT || tape == PV_TAPE_ADD) && blink))
        b |= 1u << B_REC;
    if (pv_ui.keep)
        b |= 1u << B_SEQ;
    if (pv_ui.fill)
        b |= 1u << B_ARP;
    if (la | pa)                                     /* a key is locked, all the way or part of it: FX frees them all */
        b |= 1u << B_FX;
    if (pk_page() == pk_ui.page && (pk_ui.page != PG_DICE || (now >> 8 & 1u)))   /* the page's own button (the table
                                                      * says which); the DICE page is the GHOST button's, blinking */
        for (i = 0; i < PK_NBTN; i++)
            if (PK_BTN[i].tap == A_PG_PLAY + ((pk_ui.page == PG_DICE ? (int)PG_GHOST : (int)pk_ui.page) - PG_PLAY))
                b |= 1u << PK_BTN[i].btn;
    if (pk_dirty)
        b |= 1u << B_SAVE;
    if (sect & 1)                                    /* the groove: A neither, B OCT+, C OCT-, D both */
        b |= 1u << B_OCTUP;
    if (sect & 2)
        b |= 1u << B_OCTDN;
    for (i = 0; i < 16u; i++)
        if (((i + 16u - (uint32_t)start) & 15u) < (uint32_t)len)
            kd |= 1u << PK_WK[i];
    if (sl >= 0 && sl < 16)
        kb |= 1u << PK_WK[sl];
    if (run && bs >= 0 && bs < 16 && bs != sl)
        km |= 1u << PK_WK[bs];
    for (i = 0; i < PV_NKEYS; i++) {
        uint32_t bit = 1u << PK_BK[i];
        if (!(on >> i & 1u))
            kd |= (pa >> i & 1u) ? 0u : bit;
        else if (((la | pa) >> i & 1u) && !((mine | gh) >> i & 1u))
            km |= bit;
        else
            kb |= bit;
    }
    plat_lights(b, kb, (run ? LED_PLAY_GREEN : 1u << B_PLAY) | (all & ~b & ~(1u << B_PLAY)), kd, 1);
    plat_lights_mid(0, km);
}

/* what happened at each step of the two bars, for the row under the wave */
static void pk_track(void)
{
    uint32_t n = pv_ui.steps, st = pv_ui.step & 15u, k;
    if (!pv_ui.run) {
        if (!pk_ui.stopped_was) {
            pk_ui.stopped_was = 1;
            memset(pk_ui.st_kind, 0, sizeof pk_ui.st_kind);
        }
        return;
    }
    if (pk_ui.stopped_was || n != pk_ui.step_was) {
        pk_ui.stopped_was = 0;
        pk_ui.step_was = n;
        pk_ui.st_kind[st] = 0;
    }
    k = pk_ui.st_kind[st];
    if (pv_ui.ghost_slice >= 0)
        k |= 1u;
    if (pv_ui.key_slice >= 0)
        k |= 2u;
    if (pv_ui.pads_ghost)
        k |= 4u;
    if (pk_k.pads | pk_ui.pads_midi)
        k |= 8u;
    if (pv_ui.dice == PV_DICE_CUT)                   /* a rule (JAM, WALK, MARKOV, EUCLID, CHAOS) put another slice there */
        k |= 16u;
    else if (pv_ui.dice == PV_DICE_REST)             /* ... or let the step go by (EUCLID) */
        k |= 32u;
    if (pv_ui.rat >= 2)                              /* ... or played it two, three or four times (LIFE) */
        k = (k & 0x3Fu) | (uint32_t)(pv_ui.rat > 4 ? 3 : pv_ui.rat - 1) << 6;
    pk_ui.st_kind[st] = (uint8_t)k;
}

static void pk_input(uint32_t now)
{
    uint32_t t24 = plat_ticks24(), gap = t24 - pk_ui.poll_t24, i;
    int32_t e;
    pk_ui.poll_t24 = t24;
    if (gap > pk_ui.gap_max)
        pk_ui.gap_max = gap;                         /* the longest the buttons and knobs went unread (the keys do
                                                      * not wait here: app_tick) */
    pk_buttons(plat_buttons(), now);
    pk_midi();
    for (i = 0; i < PK_NKNOB; i++)
        if ((e = plat_enc(PK_KNOB[i].enc)) != 0)
            pk_turn(i, e, now);
    pk_track();
    pk_leds(now);
}

void app_input_only(void) { pk_input(plat_ms()); }

/* what the engine did that the player should hear about: a scene landed, the tape, KEEP */
static void pk_watch(uint32_t now)
{
    uint16_t g = pv_ui.scene_gen;
    int tape = pv_ui.tape, keep = pv_ui.keep;
    if (g != pk_ui.scene_gen) {                      /* the engine loaded a scene: the settings are the scene's */
        pk_ui.scene_gen = g;
        pk_dirty = 0;
        pk_ui.wipe_t = now | 1u;                     /* (and a light runs over the wave) */
    }
    pk_touch_apply();
    if (tape != pk_ui.tape_was) {
        if (tape == PV_TAPE_WAIT)
            app_say("TAPE", "ARMED");
        else if (tape == PV_TAPE_ADD)
            app_say("TAPE", "ADDING A LAYER");
        else if (tape == PV_TAPE_PLAY)
            app_say("TAPE", pk_ui.tape_was == PV_TAPE_ADD ? "LAYER DONE" : "LOOP ON");
        else
            app_say("TAPE", pk_ui.tape_was == PV_TAPE_WAIT ? "OFF" : "WIPED");
        pk_ui.tape_was = (uint8_t)tape;
    }
    if (keep != pk_ui.keep_was) {
        if (keep)
            pk_say_num("KEEP", "BARS", pv_ui.keep_bars ? pv_ui.keep_bars : 2);
        else
            app_say("KEEP", "OFF");
        pk_ui.keep_was = (uint8_t)keep;
    }
    if (now - pk_ui.gap_t >= 1000u) {                /* the longest gap of the second gone, for the status line */
        pk_ui.gap_t = now;
        pk_ui.gap_show = pk_ui.gap_max;
        pk_ui.gap_max = 0;
    }
}

/* ------------------------------------------------------------------- draw --- */
/* The screen, top to bottom, in strips no bigger than the canvas (app.h APP_CANVAS_PX); a strip is drawn again only
 * when what it shows has changed, and the panel is read between strips (pk_input) so a redraw never holds a key up.
 *   0   header: the name or a message, the tempo, the beat
 *   28  the break's wave in sixteen slices: the white line is where the sound is read from this instant (pv_ui.head),
 *       the grey one where the break is underneath; the slice that sounds is lit, white when a key plays it, pink
 *       when the ghost cut to it
 *   92  the two bars' sixteen steps: now, and what happened at each (pink the ghost, white you)
 *   106 the eleven black keys, each with the effect it holds: white held by you, pink by the ghost, amber locked;
 *       a bar for the pressure
 *   134 the pages, or the held key's effect and what it does
 *   150 the four knobs of the page, or of the held key: its effect's settings, and its lock
 *   182 the tape loop
 *   204 the kit, its grooves (the one that plays lit), the scene
 *   222 a hint, and the load */
#define PK_PINK RGB(255, 96, 150)
#define PK_PINK_DIM RGB(120, 44, 72)
#define PK_AMBER RGB(255, 184, 70)
#define PK_RED RGB(255, 80, 70)
#define PK_GREEN RGB(110, 230, 140)
#define PK_GREEN_DIM RGB(30, 84, 46)
#define PK_WAVE RGB(34, 104, 140)

/* ---------------------------------------------------------- the effect's picture --- */
/* While an effect sounds, a little picture of it moves in time with the music: CUT stacks the slice's copies and lights
 * the one that plays, TAPE turns two reels with the sound's own playhead (STOP winds them down, REVERSE and SCRATCH turn
 * them back), FILTER moves its curve, DIRT bends a wave, MOTION lays waves over each other, LEVEL pumps, pans, chops
 * or hisses, SPACE throws copies or rooms, and a RULE lights its cells. A box of 36 x 22 at (x0, y0), each pixel s x s;
 * b: the beat, 0..255; k: the beats counted; hd: the playhead, 0..65535 of the two bars; f: the frame. fx -1: the fill,
 * two sticks on a drum. The FM-1 shows it in the header, the VIBE on each key whose effect sounds. */
typedef void (*pk_rect_fn)(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c);
static int ic_sin(int p)                             /* p 0..255 round the circle: -16..16 (a parabola's sine) */
{
    int q = p & 127, v = q * (128 - q) >> 8;
    return p & 128 ? -v : v;
}
static uint32_t ic_hash(uint32_t a)
{
    a *= 2654435761u;
    return a ^ a >> 15;
}
static void pk_icon(pk_rect_fn rect, int32_t x0, int32_t y0, int32_t s, int fx, int b, uint32_t k, uint32_t hd, uint32_t f)
{
#define IC(x, y, w, h, c) rect(x0 + (int32_t)(x) * s, y0 + (int32_t)(y) * s, (int32_t)(w) * s, (int32_t)(h) * s, c)
    static const int8_t SP[8][2] = {{4, 0}, {3, -3}, {0, -4}, {-3, -3}, {-4, 0}, {-3, 3}, {0, 4}, {3, 3}};
    int i, j, n, v, p;
    if (fx < 0) {                                    /* the fill: two sticks on a drum, in turn */
        IC(8, 15, 20, 6, C_GRAY);
        IC(8, 14, 20, 1, C_WHITE);
        for (i = 0; i < 7; i++) {
            IC(2 + i, (b < 128 ? 7 : 2) + i, 2, 1, b < 128 ? C_WHITE : C_GRAY);
            IC(32 - i, (b < 128 ? 2 : 7) + i, 2, 1, b < 128 ? C_GRAY : C_WHITE);
        }
    } else if (fx <= FX_HALF) {                      /* CUT: the copies of the slice, the one that plays lit */
        static const uint8_t N[6] = {4, 5, 8, 3, 4, 2};   /* ROLL BOUNCE BUILD TRIPLET SHUFFLE HALF */
        n = fx == FX_BUILD ? 2 + (int)(k & 3u) * 2 : N[fx];
        p = b * n >> 8;
        if (fx == FX_SHUFFLE)
            p = (int)(ic_hash(k * 8u + (uint32_t)p) % (uint32_t)n);
        for (i = 0; i < n; i++) {
            int w = 36 / n, h = fx == FX_BOUNCE ? 20 - i * 3 : fx == FX_HALF ? 12 : 18;
            IC(i * w, 21 - h, w - 1, h, i == p ? C_WHITE : C_DIM);
        }
    } else if (fx <= FX_REVERSE) {                   /* TAPE: two reels, turned by the playhead itself */
        p = (int)(hd >> 9) & 7;
        for (j = 0; j < 2; j++) {
            int cx = 8 + j * 19, cy = 9;
            IC(cx - 4, cy - 6, 9, 1, PK_AMBER);
            IC(cx - 4, cy + 6, 9, 1, PK_AMBER);
            IC(cx - 6, cy - 4, 1, 9, PK_AMBER);
            IC(cx + 6, cy - 4, 1, 9, PK_AMBER);
            IC(cx - 1, cy - 1, 3, 3, C_WHITE);
            IC(cx + SP[p][0] - (SP[p][0] > 0), cy + SP[p][1] - (SP[p][1] > 0), 2, 2, C_WHITE);
            IC(cx - SP[p][0] - (SP[p][0] < 0), cy - SP[p][1] - (SP[p][1] < 0), 2, 2, C_WHITE);
        }
        IC(4, 20, 28, 1, C_GRAY);
    } else if (fx <= FX_RADIO) {                     /* FILTER: its curve, the peak moving */
        int c = fx == FX_SWEEP ? b * 36 >> 8 : fx == FX_WAH ? 18 + ic_sin(b) : fx == FX_RADIO ? 17 + (int)(ic_hash(f) % 3u) : 18;
        for (i = 0; i < 36; i++) {
            int d = i > c ? i - c : c - i, h;
            if (fx == FX_VOWEL) {                    /* two peaks, the formants, gliding apart and back */
                int d2 = i - 24 + ic_sin(b) / 3;
                d = i - 10 - ic_sin(b) / 3;
                d = d < 0 ? -d : d;
                d2 = d2 < 0 ? -d2 : d2;
                d = d < d2 ? d : d2;
            }
            if (fx == FX_KILL)                       /* a band gone: the curve falls away under the beat */
                h = d < 6 + (ic_sin(b) >> 2) ? -8 : 4;
            else
                h = d < (fx == FX_RADIO ? 4 : 8) ? ((fx == FX_RADIO ? 4 : 8) - d) * (fx == FX_RADIO ? 3 : 2) : 0;
            IC(i, 15 - h, 1, 2, C_HI);
        }
    } else if (fx <= FX_COMB) {                      /* DIRT: a wave, bent */
        for (i = 0; i < 36; i++) {
            v = ic_sin((fx == FX_CRUSH ? i & ~3 : i) * 14 + b) >> 1;
            if (fx == FX_CRUSH)
                v = v / 3 * 3;
            else if (fx == FX_FUZZ)
                v = v > 3 ? 7 : v < -3 ? -7 : v * 2;
            else if (fx == FX_RING)
                v = v * ic_sin(i * 5 + b / 2) / 12;
            else if ((i + (b >> 4)) % 6 == 0)        /* COMB: a ring at every tooth */
                v += 6;
            IC(i, 10 - v, 1, 2, PK_RED);
        }
    } else if (fx <= FX_OCTAVE) {                    /* MOTION: waves over each other */
        n = fx == FX_UNISON ? 3 : fx == FX_WOW || fx == FX_FM ? 1 : 2;
        for (j = 0; j < n; j++)
            for (i = 0; i < 36; i++) {
                int fr = fx == FX_OCTAVE ? 12 << j : fx == FX_FM ? 10 + (ic_sin(i * 9 + b) >> 1) : 12 + j * 2;
                p = i * fr + (fx == FX_WOW ? ic_sin(b) * 3 : b * (j + 1) * (fx == FX_FLANGE || fx == FX_PHASE ? 2 : 1));
                IC(i, 10 - (ic_sin(p) >> 1), 1, 1, j ? PK_GREEN_DIM : PK_GREEN);
            }
    } else if (fx == FX_CHOP) {                      /* LEVEL: CHOP's pieces, open and shut */
        for (i = 0; i < 6; i++)
            IC(i * 6, 4, 5, 14, ((i + (b * 6 >> 8)) & 1) ? PK_PINK : C_LINE);
    } else if (fx == FX_PUMP) {                      /* the speaker, pushed on the beat */
        v = 6 + (b * 14 >> 8) / 2 * 2;
        IC(18 - v / 2, 11 - v / 2, v, v, PK_PINK);
        IC(18 - v / 2 + 2, 11 - v / 2 + 2, v - 4, v - 4, C_BLACK);
        IC(16, 9, 4, 4, PK_PINK);
    } else if (fx == FX_PAN) {                       /* a dot from side to side */
        IC(0, 4, 1, 14, C_GRAY);
        IC(35, 4, 1, 14, C_GRAY);
        IC(15 + ic_sin(b), 7, 6, 8, PK_PINK);
    } else if (fx == FX_NOISE) {                     /* hiss */
        for (i = 0; i < 30; i++) {
            uint32_t r = ic_hash(f * 64u + (uint32_t)i);
            IC(r % 36u, (r >> 8) % 22u, 1, 1, (r >> 16) & 1u ? PK_PINK : C_GRAY);
        }
    } else if (fx == FX_ECHO) {                      /* SPACE: ECHO's copies, fainter and further */
        const uint16_t EC[4] = {C_WHITE, C_HI, PK_WAVE, C_LINE};   /* (not static: the palette is the platform's) */
        for (i = 3; i >= 0; i--)
            IC(1 + i * 8 + (b >> 5), 5 + i, 6, 12 - 2 * i, EC[i]);
    } else if (fx == FX_VERB) {                      /* the room's walls, moving out */
        for (i = 0; i < 3; i++) {
            v = ((b >> 4) + i * 5) % 15 + 2;
            IC(18 - v, 11 - v * 2 / 3, 2 * v, 1, v > 10 ? C_LINE : C_HI);
            IC(18 - v, 11 + v * 2 / 3, 2 * v, 1, v > 10 ? C_LINE : C_HI);
            IC(18 - v, 11 - v * 2 / 3, 1, v * 4 / 3, v > 10 ? C_LINE : C_HI);
            IC(18 + v - 1, 11 - v * 2 / 3, 1, v * 4 / 3, v > 10 ? C_LINE : C_HI);
        }
    } else {                                         /* RULE: sixteen cells, the step that plays lit */
        uint32_t at = (k * 2u + (uint32_t)(b >> 7)) & 15u;
        for (i = 0; i < 16; i++) {
            int lit = fx == FX_EUCLID ? (i * 5 + (int)(k >> 2)) % 16 < 5 :
                      fx == FX_WALK ? i == (int)((k + ic_hash(k >> 1) % 3u) & 15u) :
                      (int)(ic_hash((uint32_t)fx * 977u + (fx == FX_CHAOS ? f >> 2 : k >> (fx == FX_LIFE ? 2 : 1)) * 16u + (uint32_t)i) & 1u);
            IC((i & 7) * 4 + 2, 2 + (i >> 3) * 10, 3, 8, (uint32_t)i == at ? C_WHITE : lit ? PK_AMBER : C_LINE);
        }
    }
#undef IC
}

/* the effect the header shows: the key under my finger, else a locked one, else the ghost's; -1 the fill; -2 none */
static int pk_head_fx(void)
{
    uint32_t on = pv_ui.pads_on, gh = pv_ui.pads_ghost;
    int p, k = pk_k.pad;
    if (k >= 0 && (on >> k & 1u))
        return pk_key_fx(k);
    for (p = 0; p < PV_NKEYS; p++)
        if ((on & ~gh) >> p & 1u)
            return pk_key_fx(p);
    for (p = 0; p < PV_NKEYS; p++)
        if (on >> p & 1u)
            return pk_key_fx(p);
    return pv_ui.fill ? -1 : -2;
}
static uint32_t pk_beat8(uint32_t now)               /* the beat, 0..255 in its top byte's place: from where the kit is */
{
    return pv_ui.run ? (uint32_t)pv_ui.base * 8u : now * 131u;   /* (stopped: two beats a second) */
}

static void pk_draw_head(uint32_t now, int all)
{
    int msg = pk_ui.msg_until && (int32_t)(now - pk_ui.msg_until) < 0, beat = pv_ui.run && pv_ui.beat, fx = -2;
    uint32_t h = PK_H0, bt = pk_beat8(now), f = now / 40u;
    pk_txt t;
    if (!msg) {
        pk_ui.msg_until = 0;
        fx = pk_head_fx();
    }
    h = pk_h(h, (uint32_t)msg);
    h = pk_h(h, (uint32_t)(fx + 2));
    if (fx > -2)                                     /* a picture that moves: a frame at a time */
        h = pk_h(pk_h(pk_h(h, f), bt >> 11 & 31u), (uint32_t)pv_ui.head >> 9);
    h = pk_h(h, pv_ui.plain);
    if (msg)
        h = pk_hs(pk_hs(h, pk_ui.msg[0]), pk_ui.msg[1]);
    h = pk_h(h, (uint32_t)pv_val[P_TEMPO]);
    h = pk_h(h, (uint32_t)(pv_ui.run + 2 * beat));
    if (!all && h == pk_ui.h_head)
        return;
    pk_ui.h_head = h;
    cv_begin(240, 28, C_BLACK);
    if (msg) {
        int32_t x = cv_text(6, 5, &FONT_B, pk_ui.msg[0], C_WHITE);
        cv_text(x + 7, 5, &FONT_B, pk_ui.msg[1], C_HI);
    } else {
        if (fx > -2) {
            pk_icon(cv_rect, 4, 3, 1, fx, (int)(bt >> 8 & 255u), bt >> 16, pv_ui.head, f);
            cv_text(46, 5, &FONT_B, fx < 0 ? "FILL" : pv_fx[fx].name, fx < 0 ? PK_PINK : C_WHITE);
        } else {
            cv_text(6, 5, &FONT_B, pv_ui.plain ? "PLAIN" : APP_NAME, pv_ui.plain ? C_GRAY : C_WHITE);
        }
        pk_t0(&t);
        pk_ti(&t, pv_val[P_TEMPO]);
        pk_ts(&t, " BPM");
        cv_text(222 - text_w(&FONT_B, t.t), 5, &FONT_B, t.t, C_HI);
    }
    cv_rect(228, 9, 8, 8, beat ? PK_GREEN : pv_ui.run ? PK_GREEN_DIM : C_LINE);   /* the beat */
    cv_rect(0, 27, 240, 1, C_LINE);
    cv_blit(0, 0);
}

static void pk_draw_wave(uint32_t now, int all)
{
    const pv_brk_t *b = pv_break(pv_ui.brk);
    int wx = pk_ui.wipe_t ? (int)((now - pk_ui.wipe_t) * 2u / 3u) : -1;   /* the light, 240 pixels in 360 ms */
    int sl = pv_ui.slice, head = sl >= 0 ? (int)((uint32_t)pv_ui.head * 240u >> 16) : -1;
    int base = pv_ui.run ? (int)((uint32_t)pv_ui.base * 240u >> 16) : -1;
    int start = clamp(pv_val[P_START], 1, 16) - 1, len = clamp(pv_val[P_LENGTH], 1, 16);
    int key = pv_ui.key_slice, gh = pv_ui.ghost_slice, s, x;
    for (s = 0; s < 16; s++) {
        int x0 = s * 15, hx = head >= x0 && head < x0 + 15 ? head - x0 : -1, bx = base >= x0 && base < x0 + 15 ? base - x0 : -1;
        int in = ((s + 16 - start) & 15) < len, kind = s != sl ? 0 : key == s ? 3 : gh == s ? 2 : 1;
        uint32_t h = pk_h(PK_H0, pv_ui.brk);
        uint16_t col = !in ? C_LINE : kind == 3 ? C_WHITE : kind == 2 ? PK_PINK : kind == 1 ? C_HI : PK_WAVE;
        int lt = wx >= x0 && wx < x0 + 30;           /* under the light that a new scene sends over */
        if (lt)
            col = wx < x0 + 15 ? C_WHITE : PK_AMBER;
        if (bx == hx)
            bx = -1;
        h = pk_h(h, (uint32_t)(lt + (wx < x0 + 15)));
        h = pk_h(h, (uint32_t)(hx + 1));
        h = pk_h(h, (uint32_t)(bx + 1));
        h = pk_h(h, (uint32_t)(kind + 4 * in));
        if (!all && h == pk_ui.h_cell[s])
            continue;
        pk_ui.h_cell[s] = h;
        cv_begin(15, 64, C_BLACK);
        for (x = 0; x < 15; x++) {
            int c = (x0 + x) >> 1, hh;
            if (b->beats == 4)                       /* one bar: it is there twice */
                c = c * 2 % PV_ENV_N;
            hh = 1 + ((int)b->env[c < PV_ENV_N ? c : PV_ENV_N - 1] * 28 >> 8);
            cv_rect(x, 32 - hh, 1, 2 * hh, col);
        }
        cv_rect(0, 0, 1, 4, C_DIM);                  /* the slice's edge */
        cv_rect(0, 60, 1, 4, C_DIM);
        if (bx >= 0)
            cv_rect(bx, 0, 1, 64, C_GRAY);           /* where the break is underneath */
        if (hx >= 0) {                               /* where the sound is read from */
            cv_rect(hx - 1, 0, 4, 64, C_BLACK);
            cv_rect(hx, 0, 2, 64, C_WHITE);
        }
        cv_blit((uint32_t)x0, 28);
    }
}

static void pk_draw_steps(int all)
{
    int cur = pv_ui.run ? (int)(pv_ui.step & 15u) : -1, lock = pv_ui.keep, i;
    uint32_t h = pk_h(PK_H0, (uint32_t)(cur + 1));
    h = pk_h(h, (uint32_t)lock);
    for (i = 0; i < 16; i++)
        h = pk_h(h, pk_ui.st_kind[i]);
    if (!all && h == pk_ui.h_steps)
        return;
    pk_ui.h_steps = h;
    cv_begin(240, 14, C_BLACK);
    for (i = 0; i < 16; i++) {
        int k = pk_ui.st_kind[i], on = i == cur, x = i * 15, y = on ? 1 : 3, hh = on ? 9 : 5, r = k >> 6, j;
        uint16_t col = (k & 2) ? (on ? C_WHITE : C_GRAY) : (k & 1) ? (on ? PK_PINK : PK_PINK_DIM)
                     : on ? (lock ? PK_GREEN : C_HI) : lock ? PK_GREEN_DIM : C_LINE;
        if (k & 32)                                  /* a rule let the step go by: a line where the box would be */
            cv_rect(x + 1, 5, 13, 1, col);
        else
            cv_rect(x + 1, y, 13, hh, col);
        for (j = 1; j <= r; j++)                     /* a rule played it r + 1 times: the box in as many pieces */
            cv_rect(x + 1 + 13 * j / (r + 1), y, 1, hh, C_BLACK);
        if (k & 16)                                  /* a rule put another slice there: a pip */
            cv_rect(x + 6, 4, 3, 3, PK_AMBER);
        if (k & 12)                                  /* an effect key was held at that step: by you, or by the ghost */
            cv_rect(x + 1, 11, 13, 2, (k & 8) ? C_WHITE : PK_PINK);
    }
    cv_blit(0, 92);
}

static void pk_draw_pads(int all)
{
    uint32_t on = pv_ui.pads_on, gh = pv_ui.pads_ghost, la = pk_locked(), pa = pk_parted(), mine = (uint32_t)pk_k.pads | pk_ui.pads_midi;
    uint32_t h = pk_h(pk_h(pk_h(pk_h(pk_h(PK_H0, on), gh), la), mine), pa);
    int p;
    for (p = 0; p < PV_NKEYS; p++)
        h = pk_h(h, (uint32_t)pk_key_fx(p));
    for (p = 0; p < PV_PRESS_KEYS; p++)
        h = pk_h(h, (mine >> p & 1u) && pv_press[p] != PV_NOPRESS ? (uint32_t)pv_press[p] >> 3 : 31u);
    if (!all && h == pk_ui.h_pads)
        return;
    pk_ui.h_pads = h;
    cv_begin(240, 28, C_BLACK);
    for (p = 0; p < PV_NKEYS; p++) {
        const char *tag = pv_fx[pk_key_fx(p)].tag;
        int x = 5 + p * 21, m = (int)(mine >> p & 1u), g = (int)(gh >> p & 1u), l = (int)(la >> p & 1u);
        int part = (int)(pa >> p & 1u);                  /* a part lock: filled on its beats, an amber frame between */
        int lit;
        uint16_t fill = m ? C_WHITE : g ? PK_PINK : PK_AMBER;
        if (part && (on >> p & 1u))
            l = 1;
        lit = m || g || l;
        if (lit) {
            cv_rect(x, 2, 19, 24, fill);
        } else {
            cv_rect(x, 2, 19, 24, part ? PK_AMBER : C_LINE);
            cv_rect(x + 1, 3, 17, 22, C_BLACK);
        }
        cv_text(x + (19 - text_w(&FONT_T, tag)) / 2, 5, &FONT_T, tag, lit ? C_BLACK : part ? PK_AMBER : C_GRAY);
        if (m && p < PV_PRESS_KEYS && pv_press[p] != PV_NOPRESS)     /* how hard it is leant on */
            cv_rect(x + 2, 19, 1 + ((int)pv_press[p] * 14 >> 7), 4, C_BLACK);
        if ((l || part) && (m || g))
            cv_rect(x, 24, 19, 2, PK_AMBER);         /* locked under the finger or the ghost */
    }
    cv_blit(0, 106);
}

static void pk_draw_tabs(int all)
{
    int key = pk_k.pad, pg = pk_page_for(key), fx = pg == PG_KEY ? pk_key_fx(key) : -1, i;
    uint32_t h = pk_h(pk_h(PK_H0, (uint32_t)pg), (uint32_t)(fx + 1));
    if (!all && h == pk_ui.h_tabs)
        return;
    pk_ui.h_tabs = h;
    cv_begin(240, 16, C_BLACK);
    cv_rect(0, 0, 240, 1, C_LINE);
    if (fx >= 0 || pg == PG_FILL) {                  /* a black key is held: its effect and what it does; ARP: the same */
        int32_t x = cv_text(6, 2, &FONT_XS, fx >= 0 ? pv_fx[fx].name : pv_page_name[pg], C_WHITE);
        cv_text(x + 8, 2, &FONT_XS, fx >= 0 ? pv_fx[fx].what : "THAT COMES BY ITSELF", C_GRAY);
    } else {
        for (i = PG_PLAY; i <= PG_TAPE; i++) {       /* (the GHOST button has two pages: its tab names the one shown,
                                                      * and two pips say which of the two it is) */
            int at = i == pg || (i == PG_GHOST && pg == PG_DICE), x = (i - PG_PLAY) * 48;
            const char *nm = pv_page_name[at ? pg : i];
            if (at)
                cv_rect(x + 1, 2, 46, 14, C_HI);
            cv_text(x + ((i == PG_GHOST ? 42 : 48) - text_w(&FONT_XS, nm)) / 2, 2, &FONT_XS, nm, at ? C_BLACK : C_GRAY);
            if (i == PG_GHOST) {
                cv_rect(x + 42, 5, 3, 3, pg == PG_DICE ? C_GRAY : at ? C_BLACK : C_GRAY);
                cv_rect(x + 42, 10, 3, 3, pg == PG_DICE ? C_BLACK : C_GRAY);
            }
        }
    }
    cv_blit(0, 134);
}

/* the four knobs: what each one turns (the page's settings; with a black key held, its effect's and its lock), its
 * value (lit while it is turned) and a bar for where it is. A part lock shows its eight beats in place of the bar:
 * the ones the effect is there for, and which beat it is. */
static void pk_draw_knobs(uint32_t now, int all)
{
    int key = pk_k.pad, pg = pk_page_for(key), lock = pg == PG_KEY ? pv_lock_get(pv_val, key) : 0, i, id[4];
    int beat = 0, beats = pg == PG_KEY ? pv_lock_beats(key, &beat) : 0;
    uint32_t h = pk_h(pk_h(PK_H0, (uint32_t)pg), pg == PG_KEY ? (uint32_t)(key * 64 + pk_key_fx(key)) : pk_ui.pat), lit[4];
    if (lock > 0 && lock < PV_LOCK_ON)
        h = pk_h(h, (uint32_t)(beats << 4 | beat));
    for (i = 0; i < 4; i++) {
        id[i] = pk_slot_id(pg == PG_KEY ? key : -1, i);
        lit[i] = pk_ui.lit_t[i] && now - pk_ui.lit_t[i] < 700u;
        h = pk_h(h, id[i] < 0 ? 0xFFFFu : id[i] == P_LOCKS ? (uint32_t)lock : (uint32_t)(uint16_t)pv_val[id[i]]);
        h = pk_h(h, lit[i]);
    }
    if (!all && h == pk_ui.h_knob)
        return;
    pk_ui.h_knob = h;
    cv_begin(240, 32, C_BLACK);
    for (i = 0; i < 4; i++) {
        const pv_pinfo_t *p;
        int v, x = 6 + i * 60, w;
        pk_txt t;
        if (id[i] < 0)
            continue;
        if (id[i] == P_LOCKS) {                      /* the held key's lock: OFF, a part lock, ON */
            cv_text(x, 2, &FONT_XS, "LOCK", C_GRAY);
            cv_text(x, 13, &FONT_B, PK_LOCK_VAL[lock], lock ? PK_AMBER : lit[i] ? C_WHITE : C_HI);
            if (lock > 0 && lock < PV_LOCK_ON) {     /* its beats: amber where the effect is there, tall the one it is at */
                int b;
                for (b = 0; b < PV_LOCK_BEATS; b++) {
                    int in = beats >> b & 1, at = b == beat;
                    cv_rect(x + b * 50 / PV_LOCK_BEATS, at ? 27 : 29, 50 / PV_LOCK_BEATS - 1, at ? 5 : 3,
                            in ? PK_AMBER : at ? C_GRAY : C_LINE);
                }
                continue;
            }
            cv_rect(x, 30, 50, 1, C_LINE);
            if (lock)
                cv_rect(x, 29, 50, 3, PK_AMBER);
            continue;
        }
        p = pv_info(id[i]);
        v = pv_val[id[i]];
        pk_val_text(&t, id[i], v);
        cv_text(x, 2, &FONT_XS, p->name, C_GRAY);
        w = cv_text(x, 13, &FONT_B, t.t, lit[i] ? C_WHITE : C_HI);
        if (id[i] == P_PATTERN && !v && pk_ui.pat) { /* NEW: and the number of the one that plays */
            pk_t0(&t);
            pk_ti(&t, pk_ui.pat);
            cv_text(w + 3, 17, &FONT_XS, t.t, C_GRAY);
        }
        cv_rect(x, 30, 50, 1, C_LINE);
        if (p->kind == PK_BI || p->kind == PK_ST) {  /* from the middle */
            w = v * 25 / (p->hi > 0 ? p->hi : 1);
            cv_rect(w < 0 ? x + 25 + w : x + 25, 29, w < 0 ? -w : w, 3, C_AMB);
            cv_rect(x + 25, 28, 1, 4, C_GRAY);
        } else if (p->hi > p->lo) {
            w = (v - p->lo) * 50 / (p->hi - p->lo);
            cv_rect(x, 29, w, 3, C_AMB);
        }
    }
    cv_blit(0, 150);
}

static void pk_draw_tape(int all)
{
    static const char *const BARS[3] = {"1 BAR", "2 BARS", "4 BARS"};
    int st = pv_ui.tape, pos = st >= PV_TAPE_PLAY ? (int)((uint32_t)pv_ui.tape_pos * 100u >> 16) : 0;
    int bars = clamp(pv_val[P_BARS], 0, 2), spd = clamp(pv_val[P_TSPEED], 0, 3);
    uint32_t h = pk_h(pk_h(pk_h(pk_h(PK_H0, (uint32_t)st), (uint32_t)pos), (uint32_t)bars), (uint32_t)spd);
    pk_txt t;
    if (!all && h == pk_ui.h_tape)
        return;
    pk_ui.h_tape = h;
    cv_begin(240, 22, C_BLACK);
    cv_rect(0, 0, 240, 1, C_LINE);
    cv_text(6, 5, &FONT_XS, "TAPE", st == PV_TAPE_EMPTY ? C_DIM : C_WHITE);
    pk_t0(&t);
    if (st == PV_TAPE_EMPTY) {
        pk_ts(&t, "REC GRABS ");
        pk_ts(&t, BARS[bars]);
    } else if (st == PV_TAPE_WAIT) {
        pk_ts(&t, "ARMED: ");
        pk_ts(&t, BARS[bars]);
    } else if (st == PV_TAPE_ADD) {
        pk_ts(&t, "ADDING A LAYER");
    } else {
        pk_txt s;
        pk_ts(&t, "LOOP");
        if (spd != 1) {
            pk_val_text(&s, P_TSPEED, spd);
            pk_ts(&t, " ");
            pk_ts(&t, s.t);
        }
    }
    cv_text(38, 5, &FONT_XS, t.t, st == PV_TAPE_EMPTY ? C_DIM : st == PV_TAPE_PLAY ? C_HI : PK_RED);
    cv_rect(134, 8, 100, 6, C_LINE);
    if (st >= PV_TAPE_PLAY) {                        /* where the loop is */
        cv_rect(134, 8, pos, 6, st == PV_TAPE_ADD ? PK_RED : C_AMB);
        cv_rect(133 + pos, 5, 2, 12, C_WHITE);
    }
    cv_blit(0, 182);
}

/* the two lines at the foot: the kit, its grooves (the one that plays lit; FILL while a fill does) and the scene; then
 * a hint for what is on, and the load */
static void pk_draw_status(uint32_t now, int all)
{
    uint32_t h, cpu = plat_cpu_pct(), over = pk_over_n, gap10;
    int kit = pv_val[P_KIT], sect = pv_val[P_SECT], nsec = pv_kit(kit)->nsec, fill = pv_ui.fill, key, i;
    const char *hint;
    pk_txt a, c;
    pk_t0(&a);
    pk_ti(&a, kit + 1);
    pk_ts(&a, " ");
    pk_tn(&a, pv_kit(kit)->name, 12);
    pk_t0(&c);
    pk_ts(&c, "SCENE ");
    pk_ti(&c, pk_s.cur + 1);
    if (pk_dirty)
        pk_ts(&c, "*");
    h = pk_h(pk_hs(pk_hs(PK_H0, a.t), c.t), (uint32_t)(sect | nsec << 2 | fill << 5));
    if (all || h != pk_ui.h_sta) {
        static const char *const L[PV_KIT_NSEC] = {"A", "B", "C", "D"};
        pk_ui.h_sta = h;
        cv_begin(240, 18, C_BLACK);
        cv_rect(0, 0, 240, 1, C_LINE);
        cv_text(6, 4, &FONT_XS, a.t, C_HI);
        for (i = 0; i < nsec && i < PV_KIT_NSEC; i++)
            cv_text(96 + 13 * i, 4, &FONT_XS, L[i], i == sect && !fill ? C_WHITE : C_DIM);
        if (fill)
            cv_text(96 + 13 * i + 2, 4, &FONT_XS, "FILL", PK_PINK);
        cv_text(234 - text_w(&FONT_XS, c.t), 4, &FONT_XS, c.t, pk_dirty ? C_WHITE : C_GRAY);
        cv_blit(0, 204);
    }
    /* the second line: the hint at once when it changes, the figures five times a second (they would flicker) */
    key = pk_k.pad;
    hint = key >= 0 ? ((pk_locked() >> key & 1u) ? "K4 LEFT FREES IT" : (pk_parted() >> key & 1u) ? "PART LOCK. PLAY: NEW DICE"
                       : "K4 LOCKS IT. SELECT: ANOTHER")
         : pv_ui.fill ? "FILL" : pv_ui.keep ? "KEEP: SEQ FREES IT"
         : (pk_locked() | pk_parted()) ? "LOCKED: FX FREES THEM" : !pv_ui.run ? "PLAY STARTS THE KIT"
         : pk_ui.page == PG_GHOST ? "LFO AGAIN: THE DICE PAGE"
         : pk_ui.page == PG_DICE ? (pv_val[P_PATTERN] ? "K1 LEFT: NEW DICE EVERY PLAY" : "K1 RIGHT KEEPS THESE DICE")
         : pk_dirty ? "HOLD SAVE: SAVE IT" : "HOLD HOME: RESET";
    if (!all && hint == pk_ui.hint_was && now - pk_ui.sta_t < 200u)
        return;
    pk_ui.hint_was = hint;
    pk_ui.sta_t = now;
    /* the figures only when they are news: blocks late (OVER), the panel unread (LAG), the cores nearly full (CPU);
     * otherwise the line is the hint's (a key's way to the sound stays a host readout, "key_us") */
    gap10 = (pk_ui.gap_show / PLAT_TICKS_PER_US + 50u) / 100u;
    pk_t0(&c);
    if (over) {
        pk_ts(&c, "OVER ");
        pk_ti(&c, (int32_t)over);
    }
    if (gap10 >= 400u) {                             /* the buttons and knobs went unread for 40 ms or more (a strip
                                                      * of the screen, and the platform's USB start once a second
                                                      * while no cable is in, stay under it; the keys never wait) */
        pk_ts(&c, c.n ? "  LAG " : "LAG ");
        pk_ti(&c, (int32_t)(gap10 / 10u));
    }
    if (cpu > 85u) {
        pk_ts(&c, c.n ? "  CPU " : "CPU ");
        pk_ti(&c, (int32_t)cpu);
    }
    h = pk_hs(pk_hs(PK_H0, hint), c.t);
    if (all || h != pk_ui.h_stb) {
        pk_ui.h_stb = h;
        cv_begin(240, 18, C_BLACK);
        int32_t rx = 234 - text_w(&FONT_T, c.t);
        if (12 + text_w(&FONT_XS, hint) <= rx)       /* (the hint gives way when the figures need the room) */
            cv_text(6, 3, &FONT_XS, hint, key >= 0 ? C_HI : pv_ui.fill ? PK_PINK : pv_ui.keep ? PK_GREEN
                    : (pk_locked() | pk_parted()) ? PK_AMBER : C_DIM);
        cv_text(rx, 5, &FONT_T, c.t, cpu > 85u || over ? PK_RED : C_DIM);
        cv_blit(0, 222);
    }
}

static void pk_draw(uint32_t now)
{
    int all = pk_ui.all;
    pk_ui.all = 0;
    if (all)
        lcd_fill(0, 0, 240, 240, C_BLACK);
    if (pk_ui.wipe_t && now - pk_ui.wipe_t > 420u)
        pk_ui.wipe_t = 0;
    pk_draw_wave(now, all);                          /* (first: the playhead is what must not lag) */
    pk_draw_steps(all);
    pk_input(plat_ms());
    pk_draw_pads(all);
    pk_draw_head(now, all);
    pk_input(plat_ms());
    pk_draw_tabs(all);
    pk_draw_knobs(now, all);
    pk_input(plat_ms());
    pk_draw_tape(all);
    pk_draw_status(now, all);
}

void app_ui_init(void)
{
    pk_quiet = 0;                                    /* (after an update that committed nothing, fm1-base calls this:
                                                      * app_panic's silence must not outlast it) */
    pk_ui.touch = 0;                                 /* the keys' readings on as TOUCH says */
    pk_touch_apply();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    pk_ui.all = 1;
}

void app_frame(void)
{
    uint32_t now = plat_ms();
#ifndef PK_HOST_CLOCK
    pk_spk = (uint8_t)(plat_headphones() == 0);      /* the speaker plays the left channel only (measured 12-10): mono for it;
                                                      * headphones, or a jack not read yet: stereo */
#endif
    pk_input(now);
    pk_watch(now);
    pk_speak(now);
    pk_draw(now);
}

/* ------------------------------------------------------- the host's checks --- */
#ifdef PLAT_HOST
void app_host_reboot(void)               /* the script's "reboot": what the panel and the screen kept in RAM is forgotten */
{
    memset(&pk_ui, 0, sizeof pk_ui);
    pk_k.on = 0;
    pk_k.keys = 0;
    pk_k.pads = 0;
    pk_k.pad = -1;
    pk_dirty = 0;
    pk_gain = 0.0f;
    pk_over_n = 0;
    pk_mark = 0;
    pk_wait = 0;
}

/* The script's own commands "as31" and "as33": the store written over with the scenes as PIKOVIBE FM-1 3.1, or 3.2
 * and 3.3, kept them (that version's count of numbers a scene, in its order, and its mark). A "reboot" after it is this
 * version starting on an FM-1 that ran the older one: the scenes must be there all the same (pk_load grows them). */
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    static struct {
        uint32_t magic;
        uint8_t cur, rsv[3];
        int16_t scn[PV_SCENES * PV_COUNT_33];
    } old;
    int i, j, from = !strcmp(cmd, "as31") ? PK_COUNT_31 : !strcmp(cmd, "as33") ? PV_COUNT_33 : 0;
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    if (!from)
        return 0;
    memset(&old, 0, sizeof old);
    old.magic = 0x504B5700u + (uint32_t)from;
    old.cur = pk_s.cur;
    for (i = 0; i < PV_SCENES; i++)
        for (j = 0; j < from; j++)                   /* (the keys and the locks came right after its 23 panel settings) */
            old.scn[i * from + j] = pk_s.scn[i][j < PV_NGLOBAL_33 ? j : j + (P_NGLOBAL - PV_NGLOBAL_33)];
    if (plat_store_save(OBJ_SCENES, &old, sizeof old - sizeof(int16_t) * PV_SCENES * (uint32_t)(PV_COUNT_33 - from)) != 0)
        printf("%s: the store did not take it\n", cmd);
    return 1;
}

/* a setting by its name in a script: pv_map.h's P_ name without the P_ (GHOST, TLEVEL), keyN for the effect on black
 * key N (1 to 11, as its number in the library), keyN.M for that key's setting M (1 to 3), locks for the keys locked
 * on (one bit a key), odds for the keys part locked. A key's lock as K4 shows it is lockN (app_expect: 0 free, 1 to 3
 * the part locks, 4 locked on). */
static int pk_name_id(const char *s)
{
    static const char *const PNAME[P_NGLOBAL] = {
#define X(id, page, slot, name, kind, lo, hi, def, list, help) #id,
        PV_PARAMS(X)
#undef X
    };
    int i;
    for (i = 0; i < P_NGLOBAL; i++)
        if (!strcmp(PNAME[i] + 2, s))
            return i;
    if (!strcmp(s, "locks"))
        return P_LOCKS;
    if (!strcmp(s, "odds"))
        return P_ODDS;
    if (s[0] == 'k' && s[1] == 'e' && s[2] == 'y' && s[3] >= '1' && s[3] <= '9') {
        int k = s[3] - '0';
        s += 4;
        if (*s >= '0' && *s <= '9')
            k = k * 10 + (*s++ - '0');
        if (k > PV_NKEYS)
            return -1;
        if (!*s)
            return P_KEY(k - 1);
        if (s[0] == '.' && s[1] >= '1' && s[1] <= '3' && !s[2])
            return P_KEYP(k - 1, s[1] - '1');
    }
    return -1;
}

/* expect NAME VALUE: the app's state by name, or a setting as v.NAME (v.GHOST, v.key3, v.key3.1, v.locks, v.lock3),
 * or as it is in the scene as saved, s.NAME */
int app_expect(const char *what, int *got)
{
    int i;
    if ((what[0] == 'v' || what[0] == 's') && what[1] == '.') {
        if (what[2] == 'l' && what[3] == 'o' && what[4] == 'c' && what[5] == 'k' && what[6] >= '1' && what[6] <= '9') {
            i = what[6] - '0';                       /* lockN: key N's lock, 0..PV_LOCK_ON */
            if (what[7] >= '0' && what[7] <= '9')
                i = i * 10 + (what[7] - '0');
            if (i > PV_NKEYS)
                return 0;
            *got = what[0] == 'v' ? pv_lock_get(pv_val, i - 1) : pv_lock_get(pk_s.scn[pk_s.cur], i - 1);
            return 1;
        }
        i = pk_name_id(what + 2);
        if (i < 0)
            return 0;
        *got = what[0] == 'v' ? pv_val[i] : pk_s.scn[pk_s.cur][i];
        return 1;
    }
    if (!strcmp(what, "run"))
        *got = pv_ui.run;
    else if (!strcmp(what, "plain"))                 /* PLAIN, as the app and as the engine have it (10 + 1) */
        *got = pk_ui.plain * 10 + pv_ui.plain;
    else if (!strcmp(what, "keep_bars"))             /* KEEP's length in bars */
        *got = 2 << pk_ui.keep_i;
    else if (!strcmp(what, "keep_step"))             /* the step of the kept bars that plays */
        *got = pv_ui.keep_step;
    else if (!strcmp(what, "sync"))                  /* 1: a MIDI clock is followed */
        *got = !pk_ui.ck_off;
    else if (!strcmp(what, "page"))
        *got = pk_page();
    else if (!strcmp(what, "pattern"))               /* the number of the dice that play: PATTERN's, or the last PLAY's */
        *got = pv_val[P_PATTERN] ? pv_val[P_PATTERN] : pk_ui.pat;
    else if (!strcmp(what, "scene"))
        *got = pk_s.cur + 1;
    else if (!strcmp(what, "dirty"))
        *got = pk_dirty;
    else if (!strcmp(what, "brk"))
        *got = pv_ui.brk;
    else if (!strcmp(what, "kit"))
        *got = pv_ui.kit;
    else if (!strcmp(what, "sect"))
        *got = pv_ui.sect;
    else if (!strcmp(what, "step"))
        *got = pv_ui.step;
    else if (!strcmp(what, "steps"))
        *got = (int)pv_ui.steps;
    else if (!strcmp(what, "slice"))
        *got = pv_ui.slice;
    else if (!strcmp(what, "base_slice"))
        *got = pv_ui.base_slice;
    else if (!strcmp(what, "key_slice"))
        *got = pv_ui.key_slice;
    else if (!strcmp(what, "ghost_slice"))
        *got = pv_ui.ghost_slice;
    else if (!strcmp(what, "head"))                  /* where the sound is read from, in thousandths of the break */
        *got = (int)((uint32_t)pv_ui.head * 1000u >> 16);
    else if (!strcmp(what, "base"))
        *got = (int)((uint32_t)pv_ui.base * 1000u >> 16);
    else if (!strcmp(what, "apart")) {               /* how far the playhead is from where the break is underneath,
                                                      * in thousandths of the break, the short way round: 0..500 */
        int d = (int)((uint32_t)pv_ui.head * 1000u >> 16) - (int)((uint32_t)pv_ui.base * 1000u >> 16);
        d = d < 0 ? -d : d;
        *got = d > 500 ? 1000 - d : d;
    } else if (!strcmp(what, "ghost_marks") || !strcmp(what, "my_marks")) {   /* steps of the last two bars at which
                                                      * the ghost (or KEEP) cut or held a key; at which I did */
        int n = 0, m = what[0] == 'g' ? 5 : 10;
        for (i = 0; i < 16; i++)
            n += (pk_ui.st_kind[i] & m) != 0;
        *got = n;
    } else if (!strcmp(what, "rule_marks")) {        /* ... at which a rule changed what the groove would have played */
        int n = 0;
        for (i = 0; i < 16; i++)
            n += (pk_ui.st_kind[i] & 0xF0) != 0;
        *got = n;
    }
    else if (what[0] == 'b' && what[1] == 'e' && what[2] == 'a' && what[3] == 't' && what[4] == 's' && what[5] >= '1'
             && what[5] <= '9') {                    /* beatsN: of the eight beats, how many key N's part lock is on for */
        int m, k = what[5] - '0';
        if (what[6] >= '0' && what[6] <= '9')
            k = k * 10 + (what[6] - '0');
        if (k > PV_NKEYS)
            return 0;
        m = pv_lock_beats(k - 1, 0);
        for (*got = 0; m; m &= m - 1)
            ++*got;
    }
    else if (!strcmp(what, "pads_on"))
        *got = pv_ui.pads_on;
    else if (!strcmp(what, "pads_ghost"))
        *got = pv_ui.pads_ghost;
    else if (!strcmp(what, "keep"))
        *got = pv_ui.keep;
    else if (!strcmp(what, "fill"))
        *got = pv_ui.fill;
    else if (!strcmp(what, "tape"))
        *got = pv_ui.tape;
    else if (!strcmp(what, "tape_pos"))
        *got = (int)((uint32_t)pv_ui.tape_pos * 1000u >> 16);
    else if (!strcmp(what, "peak"))
        *got = pv_ui.peak;
    else if (!strcmp(what, "press0"))                /* the first black key's pressure as the engine has it (255: not read) */
        *got = pv_press[0];
    else if (!strcmp(what, "press1"))
        *got = pv_press[1];
    else if (!strcmp(what, "touch"))
        *got = touch_is_on();
    else if (!strcmp(what, "two"))
        *got = pk_two;
    else if (!strcmp(what, "over"))
        *got = (int)pk_over_n;
    else if (!strcmp(what, "key_us"))                /* the last key's wait for its block, microseconds */
        *got = (int)(pk_wait / PLAT_TICKS_PER_US);
    else if (!strcmp(what, "cuts"))                  /* canvases asked taller than the canvas is (gfx.c): none */
        *got = (int)cv_cuts;
    else
        return 0;
    return 1;
}
#endif
