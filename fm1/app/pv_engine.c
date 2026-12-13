/* PIKOVIBE for the FM-1 - the sound engine (pv_engine.h says what it is and how it is called).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * How a block is made:
 *   the clock    eighth-note steps; at each one the break moves on a slice, and something decides what sounds: a held
 *                white key, the pattern KEEP holds, the ghost's dice, or the break itself
 *   the heads    three readers that take turns with a short crossfade. A head reads its slice straight from the
 *                bank: the ADPCM is decoded 1024 samples at a time into the head's own eight-piece cache, so any
 *                slice of any break is at hand and a break change costs nothing
 *   the tape     everything that bends time (BEND, STOP, SCRATCH, REVERSE, HALF, the tape's wow) is one signed speed
 *                for every sample of the block, which the heads follow; STRETCH and TIME GRAIN read in grains
 *   the cuts     ROLL, BOUNCE and BUILD repeat the slice that sounds on a clock of their own; TRIPLET and SHUFFLE
 *                choose what the steps play
 *   the colours  drive, the FILTER knob, then the library's filters, dirt, motion and level effects, AGE, COMB, ECHO,
 *                VERB, the tape loop, the limiter
 * The effects are a library (pv_map.h PV_FX) and the eleven black keys are places for them: a key holds an effect, its
 * three settings and a lock. A key is the same for the player and the ghost: "on" and a depth x (the key's pressure,
 * or what the ghost chose), so whatever the ghost does is something the player could have done. An effect sounds
 * once however many keys hold it: the key pressed last gives it its settings. A lock can be a part lock: the effect
 * is on for some of the beats, which ones by dice that can be played again (db_dice.h; "the part locks" below). */
#include "pv_engine.h"
#include "db_dice.h"                     /* dicebox (ewlusky/fingerpaint dicebox/): the dice, shared by the three firmwares */

void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);
#ifndef __wasm__
void (*pv_prof)(int at);
#define PROF(k) do { if (pv_prof) pv_prof(k); } while (0)
#else
#define PROF(k) ((void)0)
#endif

/* ================================================================ maths ========================================= */
typedef union { float f; uint32_t u; } fbits;
static float SR, ISR;
static float SIN[1025];
static inline float fsin(float ph)                         /* ph in turns, any value */
{
    ph -= (float)(int)ph;
    if (ph < 0.0f)
        ph += 1.0f;
    if (ph >= 1.0f)                                  /* (-1e-9 + 1 rounds to 1.0: SIN[i + 1] would be SIN[1025]) */
        ph = 0.0f;
    float x = ph * 1024.0f;
    int i = (int)x;
    return SIN[i] + (SIN[i + 1] - SIN[i]) * (x - (float)i);
}
/* 2^x: the whole part by the exponent, the rest (-0.5 to 0.5) by a series; right to a millionth near 0, where a
 * one-pole's factor lives */
static float f_exp2(float x)
{
    if (x < -100.0f)
        return 0.0f;
    if (x > 100.0f)
        x = 100.0f;
    int i = (int)(x + 100.5f) - 100;
    float f = x - (float)i;
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * (0.00133336f + f * 0.00015404f)))));
    fbits b;
    b.u = (uint32_t)(i + 127) << 23;
    return p * b.f;
}
static inline float f_coef(float s) { return s <= 0.0f ? 1.0f : 1.0f - f_exp2(-1.442695f / (s * SR)); }   /* a one-pole's step for s seconds */
static inline float f_clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float rest(float v) { return v < 1e-15f && v > -1e-15f ? 0.0f : v; }   /* a filter's memory never idles in tiny numbers */
static inline float f_tanh(float x)
{
    if (x > 3.0f)
        return 1.0f;
    if (x < -3.0f)
        return -1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static uint32_t rng = 0x1234abcdu, rng_seed = 0x1234abcdu, seed_rolled = 0x1234abcdu;
static inline uint32_t rnd_u(void)
{
    uint32_t x = rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng = x;
    return x;
}
static inline float rf(void) { return (float)(rnd_u() >> 8) * (1.0f / 16777216.0f); }      /* 0..1 */
static inline int rn(int n) { return n <= 1 ? 0 : (int)((rnd_u() >> 8) % (uint32_t)n); }   /* 0..n-1 */
static uint32_t nz = 0x9e3779b9u;                          /* the hiss has a generator of its own: the ghost's dice stay the ghost's */
static inline float noise(void)
{
    uint32_t x = nz;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    nz = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}
static inline int16_t q16(float x)                         /* -1..1 into 16 bits, never past the ends */
{
    x *= 32767.0f;
    if (x > 32766.0f)
        x = 32766.0f;
    if (x < -32766.0f)
        x = -32766.0f;
    return (int16_t)((int)(x + 32768.5f) - 32768);
}

/* a state-variable filter in its trapezoidal form: low, band and high from one step */
typedef struct { float k, a1, a2, a3; } svfc;
static void svf_set(svfc *c, float fc, float q)
{
    fc = f_clamp(fc, 16.0f, SR * 0.45f);
    float ph = fc * ISR * 0.5f;                            /* tan(pi fc / sr) as sin / cos */
    float g = fsin(ph) / fsin(ph + 0.25f);
    c->k = 1.0f / (q < 0.3f ? 0.3f : q);
    c->a1 = 1.0f / (1.0f + g * (g + c->k));
    c->a2 = g * c->a1;
    c->a3 = g * c->a2;
}
#define SVF_STEP(i1, i2, c, in, v1, v2) do { float v3_ = (in) - (i2); v1 = (c).a1 * (i1) + (c).a2 * v3_; \
    v2 = (i2) + (c).a2 * (i1) + (c).a3 * v3_; (i1) = 2.0f * v1 - (i1); (i2) = 2.0f * v2 - (i2); } while (0)

/* ================================================================ the settings =================================== */
/* The manual's sentences (what a setting does, what pressure adds) are for the README, which tools/check_map.py
 * writes from pv_map.h. Nothing on the FM-1 shows them, so they stay out of its image: about 5 KB of the megabyte.
 * PV_WITH_HELP keeps them, for a host with room to show them. */
#ifdef PV_WITH_HELP
#define PV_MAN(s) s
#else
#define PV_MAN(s) ""
#endif
const pv_pinfo_t pv_pinfo[P_NGLOBAL] = {
#define X(id, page, slot, name, kind, lo, hi, def, list, help) { page, slot, kind, lo, hi, def, name, list, PV_MAN(help) },
    PV_PARAMS(X)
#undef X
};
const char *const pv_page_name[PG_COUNT] = {
#define X(id, name, button) name,
    PV_PAGES(X)
#undef X
};
const pv_fxinfo_t pv_fx[FX_COUNT] = {
#define X(id, name, tag, group, fam, gw, glo, ghi, gsh, x0, floor, what, press, more) { name, tag, group, what, PV_MAN(press), fam, gw, glo, ghi, gsh, x0, floor },
    PV_FX(X)
#undef X
};
const pv_pinfo_t pv_fxp[FX_COUNT][3] = {
#define X(fx, k, name, kind, lo, hi, def, list, help) [fx][k] = { PG_KEY, k, kind, lo, hi, def, name, list, PV_MAN(help) },
    PV_FXP(X)
#undef X
};
static const uint8_t KEY_DEF[PV_NKEYS] = {
#define X(k, fx) [k] = fx,
    PV_KEYS(X)
#undef X
};
static const pv_pinfo_t INFO_FX = { PG_KEY, 4, PK_FX, 0, FX_COUNT - 1, 0, "EFFECT", "", "the effect the key holds" };
static const pv_pinfo_t INFO_LOCKS = { PG_KEY, 3, PK_NUM, 0, (1 << PV_NKEYS) - 1, 0, "LOCK", "", "the keys' locks, a bit a key" };
volatile int16_t pv_val[P_COUNT];
volatile uint8_t pv_press[PV_NKEYS];
volatile pv_ui_t pv_ui;

static const uint8_t *BK;
static const pv_brk_t *BR;
static const pv_kit_t *KT;
static int NB, NK;

int pv_nbreaks(void) { return NB; }
const pv_brk_t *pv_break(int i) { return &BR[i < 0 ? 0 : i >= NB ? NB - 1 : i]; }
int pv_nkits(void) { return NK; }
const pv_kit_t *pv_kit(int i) { return &KT[i < 0 ? 0 : i >= NK ? NK - 1 : i]; }
/* the top of a setting whose range is the bank's: the kits, and the grooves of the kit in v */
static inline int bank_hi(int id, const volatile int16_t *v, int hi)
{
    if (id == P_KIT)
        return NK - 1;
    if (id == P_SECT)
        return pv_kit(v[P_KIT])->nsec - 1;
    return hi;
}
static inline int fx_of(int v) { return v < 0 ? 0 : v >= FX_COUNT ? FX_COUNT - 1 : v; }
static inline int in_range(const pv_pinfo_t *p, int v) { return v < p->lo ? p->lo : v > p->hi ? p->hi : v; }
const pv_pinfo_t *pv_info(int id)
{
    int k, i;
    if (id < P_NGLOBAL)
        return &pv_pinfo[id < 0 ? 0 : id];
    if (id >= P_LOCKS)
        return &INFO_LOCKS;
    k = (id - P_NGLOBAL) >> 2;
    i = (id - P_NGLOBAL) & 3;
    return i ? &pv_fxp[fx_of(pv_val[P_KEY(k)])][i - 1] : &INFO_FX;
}
int pv_clamp(int id, int v)
{
    const pv_pinfo_t *p = pv_info(id);
    int hi = bank_hi(id, pv_val, p->hi);
    return v < p->lo ? p->lo : v > hi ? hi : v;
}
void pv_key_set(int16_t *v, int key, int fx)
{
    fx = fx_of(fx);
    v[P_KEY(key)] = (int16_t)fx;
    for (int i = 0; i < 3; i++)
        v[P_KEYP(key, i)] = pv_fxp[fx][i].def;
}
void pv_defaults(int16_t *v)
{
    int i;
    for (i = 0; i < P_NGLOBAL; i++)
        v[i] = pv_pinfo[i].def;
    for (i = 0; i < PV_NKEYS; i++)
        pv_key_set(v, i, KEY_DEF[i]);
    v[P_LOCKS] = v[P_ODDS] = v[P_ODDS + 1] = 0;
}
int pv_lock_get(const volatile int16_t *v, int key)
{
    if (key < 0 || key >= PV_NKEYS)
        return 0;
    if ((v[P_LOCKS] >> key) & 1)
        return PV_LOCK_ON;
    return ((v[P_ODDS] >> key) & 1) | (((v[P_ODDS + 1] >> key) & 1) << 1);
}
void pv_lock_put(int16_t *v, int key, int level)
{
    int bit;
    if (key < 0 || key >= PV_NKEYS)
        return;
    bit = 1 << key;
    level = level < 0 ? 0 : level > PV_LOCK_ON ? PV_LOCK_ON : level;
    v[P_LOCKS] = (int16_t)(level == PV_LOCK_ON ? v[P_LOCKS] | bit : v[P_LOCKS] & ~bit);
    v[P_ODDS] = (int16_t)(level < PV_LOCK_ON && (level & 1) ? v[P_ODDS] | bit : v[P_ODDS] & ~bit);
    v[P_ODDS + 1] = (int16_t)(level < PV_LOCK_ON && (level & 2) ? v[P_ODDS + 1] | bit : v[P_ODDS + 1] & ~bit);
}
void pv_scenes_grow(int16_t *rows, int n, int from)
{
    int i, j, o;
    if (from < PV_NGLOBAL_33 || from > PV_COUNT_33)
        return;
    for (i = n - 1; i >= 0; i--)                           /* the last row first, each from its end: a number only */
        for (j = P_COUNT - 1; j >= 0; j--) {               /* ever moves up, never onto one still to be read */
            o = j < PV_NGLOBAL_33 ? j : j - (P_NGLOBAL - PV_NGLOBAL_33);   /* where the old scene had it */
            rows[i * P_COUNT + j] = (int16_t)(j >= PV_NGLOBAL_33 && j < P_NGLOBAL ? pv_pinfo[j].def   /* a new setting */
                                              : o < from ? rows[i * from + o] : 0);
        }
}
void pv_fix(int16_t *v)
{
    int i, k;
    for (i = 0; i < P_NGLOBAL; i++) {                      /* P_KIT comes before P_SECT: the kit says how many grooves */
        int hi = bank_hi(i, v, pv_pinfo[i].hi);
        v[i] = (int16_t)(v[i] < pv_pinfo[i].lo ? pv_pinfo[i].lo : v[i] > hi ? hi : v[i]);
    }
    for (k = 0; k < PV_NKEYS; k++) {
        int fx = fx_of(v[P_KEY(k)]);
        v[P_KEY(k)] = (int16_t)fx;
        for (i = 0; i < 3; i++)
            v[P_KEYP(k, i)] = (int16_t)in_range(&pv_fxp[fx][i], v[P_KEYP(k, i)]);
    }
    v[P_LOCKS] = (int16_t)(v[P_LOCKS] & ((1 << PV_NKEYS) - 1));
    for (i = 0; i < 2; i++)                                /* a key locked on has no part lock besides */
        v[P_ODDS + i] = (int16_t)(v[P_ODDS + i] & ((1 << PV_NKEYS) - 1) & ~v[P_LOCKS]);
}
int pv_param_at(int page, int slot)
{
    for (int i = 0; i < P_NGLOBAL; i++)
        if (pv_pinfo[i].page == page && pv_pinfo[i].slot == slot)
            return i;
    return -1;
}
static inline float pct(int id) { return (float)pv_val[id] * 0.01f; }                       /* 0..1 */
static inline float bip(int id) { return (float)pv_val[id] * 0.02f; }                       /* -1..1 */
static inline int ival(int id) { return pv_clamp(id, pv_val[id]); }
/* the effects' settings in force: each effect's three, copied from the key that drives it (keys_update) */
static int16_t fx_p[FX_COUNT][3];
static inline float fpct(int fx, int i) { return (float)fx_p[fx][i] * 0.01f; }
static inline float fbip(int fx, int i) { return (float)fx_p[fx][i] * 0.02f; }
static inline int fint(int fx, int i) { return fx_p[fx][i]; }

/* ================================================================ the bank and the heads ========================= */
static const int16_t STEPT[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767 };
static const int8_t IDXT[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
static uint32_t n_decodes;

/* piece c of a break (PV_CK samples from its mark), decoded into out */
static void dec_chunk(const pv_brk_t *b, uint32_t c, int16_t *out)
{
    const pv_ck_t *ck = (const pv_ck_t *)(const void *)(BK + b->ck_off) + c;
    const uint8_t *d = BK + b->adpcm_off + (c << (PV_CK_SHIFT - 1));
    int pred = ck->pred, idx = ck->index;
    uint32_t n = b->len - (c << PV_CK_SHIFT), i;
    if (n > PV_CK)
        n = PV_CK;
    for (i = 0; i < n; i++) {
        int code = (i & 1u) ? d[i >> 1] >> 4 : d[i >> 1] & 15;
        int step = STEPT[idx], diff = step >> 3;
        if (code & 4)
            diff += step;
        if (code & 2)
            diff += step >> 1;
        if (code & 1)
            diff += step >> 2;
        pred += (code & 8) ? -diff : diff;
        if (pred > 32767)
            pred = 32767;
        if (pred < -32768)
            pred = -32768;
        idx += IDXT[code & 7];
        if (idx < 0)
            idx = 0;
        if (idx > 88)
            idx = 88;
        out[i] = (int16_t)pred;
    }
    for (; i < PV_CK; i++)
        out[i] = 0;
    n_decodes++;
    PROF(12);
}

#define NHEAD 3
#define NCH 8                            /* pieces a head keeps: 8192 samples around where it reads */
#define XF 96                            /* a crossfade, in samples (2.2 ms) */
#define SPLIT 0.248f                     /* a head's two bands: one pole at 2 kHz (1 - e^(-2 pi 2000 / 44118)) */
/* a place in a break: the sample, and how far on towards the next. Kept apart, because one float cannot hold both:
 * 60,000 samples in, it would only move in steps of a 256th, and the tape's speed would be wrong by up to 13 cents */
typedef struct {
    int32_t i;
    float f;
} place_t;
static inline place_t pl_at(float p, int32_t len)
{
    place_t q;
    int32_t i = (int32_t)p;
    if ((float)i > p)
        i--;
    q.f = p - (float)i;
    i %= len;
    q.i = i < 0 ? i + len : i;
    return q;
}
static inline void pl_move(place_t *q, float d, int32_t len)   /* |d| is less than the break */
{
    float f = q->f + d;
    int32_t k = (int32_t)f;
    if ((float)k > f)
        k--;
    q->f = f - (float)k;
    k += q->i;
    q->i = k >= len ? k - len : k < 0 ? k + len : k;
}
static inline float pl_f(place_t q) { return (float)q.i + q.f; }
/* where a head sits between the speakers, in two bands: its top (over 2 kHz: hats, rides, a snare's crack, a kick's
 * click) and its body (the kick, the bass, the band); -1 left .. 1 right. The sides are s - d and s + d, so the two
 * always add up to the mono head: a speaker that plays L + R hears the same as before, whatever WIDTH says */
typedef struct {
    float top, body;
} pan_t;
typedef struct {
    const pv_brk_t *b;
    int32_t bi, len;
    uint8_t on, grain, slice;
    place_t pos;                         /* where it reads */
    float unit;                          /* source samples a step: a sixteenth of the break, or a little more to catch up */
    float rs, as;                        /* the read's speed and the place's advance, source samples a sample */
    float bend, amp;
    pan_t pan, pant;                     /* where it sits, and where it is going (a slice that carries on into the next) */
    float bz;                            /* its body: one pole at 2 kHz (SPLIT) */
    float tg;                            /* its top: the slice's level (0: none), */
    float tz, te, tn1, tn2, tq[3][2];    /* the envelope's band and follower, the noise's two poles and its ceiling, */
    uint32_t tseed;                      /* and the noise itself: the same for a slice every time it plays */
    float g, gt, gstep;                  /* its fade */
    float lpz, lpc;                      /* a roll's sweep: one pole */
    int32_t life;                        /* samples left, < 0: until the next slice */
    float gph;                           /* grains: the window's phase */
    place_t gp[2];                       /* and each grain's place */
    int32_t tag[NCH];                    /* the pieces it keeps (break << 16 | piece, -1: none), */
    uint32_t use[NCH];                   /* when each was last turned to, */
    uint32_t mru;                        /* and the one read last */
    int16_t buf[NCH][PV_CK];
} head_t;
static head_t HD[NHEAD];
static int cur;                          /* the head that sounds */
static uint32_t hd_clock;                /* counts the turns from one kept piece to another (hd_piece) */

/* A head keeps the last eight pieces it read, any eight: a piece is looked for in all of them, and a new one is
 * decoded over the one turned to longest ago. A head needs four at most at once (two grains, each reading four points
 * that can lie across a piece's end), so the ones it reads are never thrown out. Until 4.2.1 a piece had one place,
 * its number's last three bits, and a break of 8n + 1 pieces put its last and its first in the same place: a head
 * reading across the loop's end needs both for every sample, and decoded each again each time. HERO's sections are
 * 33 pieces long and read at about a quarter of the output's rate, so a head spends some twelve samples there: up to 33
 * decodes in one block at the loop's end, which took 4.8 ms of the block's 2.9 on the FM-1. The samples read are the
 * same as before, so the sound is too */
static const int16_t *hd_miss(head_t *h, uint32_t c, int32_t tag)
{
    uint32_t k, old = 0, age = 0;
    for (k = 0; k < NCH; k++) {
        if (h->tag[k] == tag)
            goto found;
        if (hd_clock - h->use[k] >= age) {
            age = hd_clock - h->use[k];
            old = k;
        }
    }
    k = old;
    dec_chunk(h->b, c, h->buf[k]);
    h->tag[k] = tag;
found:
    h->mru = k;
    h->use[k] = ++hd_clock;
    return h->buf[k];
}
static inline const int16_t *hd_piece(head_t *h, uint32_t c)
{
    int32_t tag = (h->bi << 16) | (int32_t)c;
    if (h->tag[h->mru] == tag)
        return h->buf[h->mru];
    return hd_miss(h, c, tag);
}
static inline float hd_s(head_t *h, int32_t i)             /* sample i, 0 <= i < len */
{
    return (float)hd_piece(h, (uint32_t)i >> PV_CK_SHIFT)[(uint32_t)i & (PV_CK - 1u)];
}
static inline float hd_read(head_t *h, place_t p)          /* between the samples: four points (Hermite) */
{
    int32_t len = h->len, i = p.i;
    uint32_t o = (uint32_t)i & (PV_CK - 1u);
    float f = p.f, ym, y0, y1, y2;
    if (o >= 1u && o <= PV_CK - 3u && i + 2 < len) {       /* the four in one piece (nearly always): found once */
        const int16_t *q = hd_piece(h, (uint32_t)i >> PV_CK_SHIFT) + o;
        ym = (float)q[-1];
        y0 = (float)q[0];
        y1 = (float)q[1];
        y2 = (float)q[2];
    } else {
        int32_t im = i - 1, i1 = i + 1, i2 = i + 2;
        if (im < 0)
            im += len;
        if (i1 >= len)
            i1 -= len;
        if (i2 >= len)
            i2 -= len;
        ym = hd_s(h, im);
        y0 = hd_s(h, i);
        y1 = hd_s(h, i1);
        y2 = hd_s(h, i2);
    }
    float c1 = 0.5f * (y1 - ym), c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
    return ((c3 * f + c2) * f + c1) * f + y0;
}
static inline float wrapf(float p, float len)
{
    while (p >= len)
        p -= len;
    while (p < 0.0f)
        p += len;
    return p;
}

/* ================================================================ what is in force =============================== */
/* the clock */
static uint8_t run;
static float sps, inv_sps;               /* samples an eighth note, and 1 over it */
static int32_t step_len, step_pos;       /* this step's length (swing), and where we are in it */
static int32_t beat_off;                 /* samples of this beat that went before this step */
static float step_acc;                   /* the part of a sample the steps owe */
static int32_t base_step;                /* the break's step, 0..LENGTH-1 */
static uint32_t gstep;                   /* steps since PLAY (the phrase) */
static int cur_brk;                      /* the section that plays: KIT, SECTION and the fill take effect at a step */
float pv_speaker_trim(void) { return f_exp2((float)BR[cur_brk].spk_db10 * (0.1f / 6.0206f)); }
static int cur_kit, cur_sect;
static float tempo;

/* settings as the engine uses them (apply) */
static float snap, gate_frac, swing, width, age;
/* the top over a section's cut, rebuilt as it plays: noise over the cut, as loud as the bank says for the slice, on the
 * envelope of the octave under the cut, its ceiling as high as the file the section was made from went */
static float TOPF[3][3][5];              /* [PV_TOP_*][section]: b0 b1 b2 a1 a2 (Butterworth: 6th order at 9 kHz, 4th at 6.5) */
static float top_att, top_rel;           /* the follower: 0.3 ms up, 12 ms down */
static int time_grain, loop_start, loop_len;
static float ghost_amt, w_cuts, w_rolls, w_warps, w_cols;
static float drive_g, drive_mk, drive_fold;
static svfc djc;
static int dj_mode;                      /* 0 off, 1 low-pass, 2 high-pass */
static float age_lp;

/* the white keys */
static uint8_t held[PV_NSL];
static int nheld, cyc;
static float held_amp[PV_NSL];
static int8_t carry_slice = -1;

/* the pads */
/* the keys: which effect each holds, who holds it down (a finger, its lock, the ghost) and how deep */
static uint8_t key_fx[PV_NKEYS], key_held[PV_NKEYS], key_lock[PV_NKEYS], key_gh[PV_NKEYS], key_on[PV_NKEYS];
static float key_ghx[PV_NKEYS];
static uint32_t key_seq[PV_NKEYS], key_n;    /* the order they were pressed in */
/* the effects: on while any key that holds it is; the depth in force, and smoothed */
static uint8_t fx_on[FX_COUNT];
static float fx_x[FX_COUNT], fx_xs[FX_COUNT];
static uint8_t kept;
static const float *in_bus;              /* an input for the next pv_main (the VIBE's THRU), and its gain */
static float in_g;
static uint8_t plain;                    /* PLAIN: the ghost quiet, whatever GHOST says */
static volatile float clk_bpm;           /* a MIDI clock's tempo, fine; 0: none, TEMPO rules */
static uint32_t keep_t;                  /* the step KEEP took its two bars at */
/* FILL: the button is down; a press no step has seen yet; the kit's fill plays (to the bar line); which of its fills;
 * the kit has none, so the ghost goes all in instead */
static uint8_t fill_on, fill_req, fill_run, fill_i, ghost_full;
static uint8_t af_run;                   /* a fill that came by itself (the FILL page) is on its way to the bar line */

/* time: one signed speed a sample for every head */
static float TM[PV_MAXBLOCK], GE[PV_MAXBLOCK];
static float divem = 1.0f, dive_tgt = 1.0f, dive_c;
static float stopm = 1.0f, brake_rate, spin_rate;
static float sgn = 1.0f;                 /* the direction, eased through 0 */
static float scr_ph, scr_inc, scr_fac, scr_edge, scr_g = 1.0f;
static float strm = 1.0f;                /* STRETCH: how much of its usual pace the place keeps */
static float grain_inc, grain_spray;
static float wow_ph1, wow_ph2;
static float gate_e = 1.0f;
static uint8_t hold_heads;               /* STOP, SCRATCH or STRETCH: no slice is started at the steps */
static uint8_t rev_was;                  /* REVERSE was on in the block before */
static uint8_t rev_now;                  /* REVERSE is on and the piece that plays now goes backwards (ODDS) */
static float stop_bk;                    /* STOP's REWIND: how fast the record is spun back */
static uint8_t stop_up, stop_then;       /* STOP's AGAIN: on its way back up to speed; what THEN says */
static int blk_n = PV_MAXBLOCK;          /* the block's length */

/* the roll */
static uint8_t roll_on;                  /* one of the repeaters is: ROLL, BOUNCE or BUILD */
static int roll_brk, roll_k, roll_slice;
static float roll_start;
static int rp_mode = FX_ROLL;            /* which one */
static float rp_clock, rp_next, rp_run;  /* in steps: since the bar's grid, the next repeat, since it began */
static float bld_u;                      /* BUILD: how far up it is, 0..1 */
static uint8_t trp_on, trp_j = 3, trp_n = 3;   /* TRIPLET; which of the cycle's hits is next (trp_n: none) */
static int8_t trp_s[4], trp_brk;         /* the cycle's slices */
static float trp_sp = 1.0f;              /* samples from one of its hits to the next */
static int32_t trp_base;                 /* samples of the cycle that went before this step */
static uint8_t half_on, half_gr;         /* HALF; with PITCH GRAIN */
static float halfm = 1.0f, hk = 1.0f;    /* HALF's speed now; and what of it the grains' advance takes (GRAIN) */
static uint32_t lfo_step;                /* steps, running or not: what the effects that move in time count by */

/* the ghost */
static uint8_t g_left[PV_NKEYS], g_total[PV_NKEYS];
static float g_x0[PV_NKEYS], g_x1[PV_NKEYS];
static uint8_t g_rest[4];                /* steps of rest: cuts, rolls, warps, colours */
static int8_t g_cut_slice = -1, g_cut_brk = -1;
static uint8_t g_cut_left, g_side;
static uint8_t g_act;                    /* the kept pattern's step: what a rule made of it (pstep_t.act) */
static float g_amp = 1.0f;               /* ... and how loud */

/* KEEP: what happened at each step */
typedef struct {
    int8_t slice, brk;
    uint16_t pads;
    uint8_t x[PV_NKEYS];
    uint8_t act;                         /* what a rule made of it: PA_REST, how its slice started, how many times */
} pstep_t;
#define PA_REST 0x80u                    /* nothing started */
#define PA_AMP 0x08u                     /* its level was its key's depth */
#define PA_WHO(a) ((int)(((a) >> 4) & 3u) - 1)   /* how the slice started (trig_slice_at's who), -1: the ghost's own way */
#define PA_RAT(a) ((a) & 7u)             /* the step played this many times, 0: once */
#define KEEP_MAX 64u                     /* KEEP's longest: eight bars */
#define HIST_N 128u                      /* the steps remembered: KEEP's longest, and room for the hold that asks for it */
static pstep_t hist[HIST_N], pat[KEEP_MAX], rec, prec;
static uint32_t keep_n = 16u;            /* KEEP: how many steps it takes, 16, 32 or 64 (two, four or eight bars) */
static uint32_t keep_at;                 /* the step SEQ was last pressed at */
#define KM (keep_n - 1u)
static uint8_t prec_any;

/* a scene on its way */
static const int16_t *volatile scene_ptr;
static volatile uint8_t scene_due;

/* what sounds, for the screen */
static int8_t ui_slice = -1;
static float cur_start;

/* ================================================================ slices and heads =============================== */
/* a slice is an eighth note: a sixteenth of a groove of two bars, an eighth of a fill or of a groove of one bar,
 * whose slices 8 to 15 are its slices 0 to 7 again (the bank lists their hits one length further on) */
static inline float sl_unit(const pv_brk_t *b) { return (float)b->len * (b->beats == 4 ? 0.125f : 0.0625f); }
/* where a slice starts when it is played: on the even grid, or (SNAP) on its drum hit */
static inline float sl_start(const pv_brk_t *b, int s)
{
    float g = (float)s * sl_unit(b);
    return g + snap * ((float)b->hit[s] - g);
}
/* where a slice sits between the speakers, by its kind: a kick's body in the middle and its top (the hats over it) a
 * little to one side; a snare's crack off to one side, beat 2 and beat 4 on opposite sides; hats and rests wide and
 * alternating, eighth by eighth; the ghost's cuts and a roll's repeats swing from side to side, body and all */
static pan_t pan_of(float top, float body)
{
    pan_t p;
    p.top = top * width;
    p.body = body * width;
    return p;
}
static pan_t sl_pan(const pv_brk_t *b, int s, int who)
{
    float d;
    if (who == 2) {
        d = (g_side ^= 1) ? 1.0f : -1.0f;
        return pan_of(d, 0.4f * d);
    }
    if (who == 3) {
        d = (roll_k & 1) ? 0.8f : -0.8f;
        return pan_of(d, 0.35f * d);
    }
    if (b->kind[s] == PV_KIND_KICK)
        return pan_of((s & 1) ? 0.5f : -0.5f, 0.0f);
    if (b->kind[s] == PV_KIND_SNARE) {
        d = (s & 4) ? 1.0f : -1.0f;
        return pan_of(0.5f * d, 0.15f * d);
    }
    d = (s & 1) ? 1.0f : -1.0f;
    return pan_of(0.9f * d, 0.25f * d);
}
static float top_gain(const pv_brk_t *b, int s)
{
    unsigned bit = 3u * (unsigned)(s & (PV_NSL - 1)), i = bit >> 3;
    unsigned w = b->top[i] | (i + 1u < sizeof b->top ? (unsigned)b->top[i + 1u] << 8 : 0u), n = (w >> (bit & 7u)) & 7u;
    if (!((b->flags >> PV_TOP_SHIFT) & 3u) || !n)
        return 0.0f;
    return f_exp2((-2.0f + 2.5f * (float)((int)((unsigned)b->flags >> PV_TOP_BASE) + (int)n - 2)) * (3.321928f / 20.0f));
}
/* a head starts a slice: its top's level, and its noise, which is the slice's own (the same every time it plays, as a
 * recorded top would be; a one-bar section's second eight are its first eight again) */
static void top_slice(head_t *h, int bi, int s)
{
    h->tg = top_gain(&BR[bi], s);
    if (BR[bi].beats < 8)
        s &= 7;
    h->tseed = 0x9E3779B9u * (uint32_t)(bi * PV_NSL + s + 1) ^ 0x2545F491u;
}
static void top_init(void)
{
    static const float Q10[3] = { 1.9319f, 0.7071f, 0.5176f }, Q16[2] = { 1.3066f, 0.5412f };
    for (int m = 0; m < 3; m++)
        for (int k = 0; k < 3; k++) {
            float fc = m == (int)PV_TOP_FULL ? 6500.0f : 9000.0f, *f = TOPF[m][k];
            float q = m == (int)PV_TOP_FULL ? (k < 2 ? Q16[k] : 0.0f) : Q10[k];
            if (m == (int)PV_TOP_NONE || q == 0.0f || fc > 0.45f * SR) {   /* (a section that passes as it is) */
                f[0] = 1.0f;
                f[1] = f[2] = f[3] = f[4] = 0.0f;
                continue;
            }
            float sn = fsin(fc * ISR), cs = fsin(fc * ISR + 0.25f), al = sn / (2.0f * q), a0 = 1.0f + al;
            f[0] = f[2] = 0.5f * (1.0f - cs) / a0;
            f[1] = (1.0f - cs) / a0;
            f[3] = -2.0f * cs / a0;
            f[4] = (1.0f - al) / a0;
        }
    top_att = f_coef(0.0003f);
    top_rel = f_coef(0.012f);
}
static void head_speeds(head_t *h)
{
    float tape = h->unit * inv_sps * h->bend;
    if (!h->grain) {
        h->rs = tape;
        h->as = tape;
    } else if (time_grain) {
        h->rs = (float)h->b->rate * ISR * h->bend;
        h->as = h->unit * inv_sps * strm * hk;
    } else {
        h->rs = tape;
        h->as = tape * strm * hk;
    }
}
static void trig(int bi, int slice, float start, float amp, pan_t pan, float bend, float lpc, int xf)
{
    head_t *h;
    PROF(10);
    for (int i = 0; i < NHEAD; i++)
        if (HD[i].on) {
            HD[i].gt = 0.0f;
            HD[i].gstep = -1.0f / (float)xf;
        }
    cur = (cur + 1) % NHEAD;
    h = &HD[cur];
    h->b = &BR[bi];
    h->bi = bi;
    h->len = (int32_t)h->b->len;
    h->unit = sl_unit(h->b);
    cur_start = start;
    if (rev_now)
        start += h->unit - 2.0f;                           /* backwards: from the slice's end */
    h->pos = pl_at(start, h->len);
    h->on = 1;
    h->slice = (uint8_t)slice;
    h->amp = amp;
    h->pan = h->pant = pan;
    h->bz = 0.0f;
    top_slice(h, bi, slice);
    h->tz = 1e30f;                                         /* (the envelope's band starts from the first sample) */
    h->te = h->tn1 = h->tn2 = 0.0f;
    memset(h->tq, 0, sizeof h->tq);
    h->bend = bend;
    h->lpc = lpc;
    h->lpz = 0.0f;
    h->g = 0.0f;
    h->gt = 1.0f;
    h->gstep = 1.0f / (float)xf;
    h->grain = (uint8_t)(time_grain || fx_on[FX_STRETCH] || half_gr);
    h->gph = 0.0f;
    h->gp[0] = h->gp[1] = h->pos;
    h->life = !run ? (int32_t)sps : swing > 0.001f && !hold_heads && !half_on ? (int32_t)(sps * 1.02f) : -1;
    head_speeds(h);
    ui_slice = (int8_t)slice;
}
static inline int base_slice(void)
{
    int s;
    if (fill_run)                                          /* a fill keeps to the bar, whatever START and LENGTH say */
        return (int)(gstep & (PV_NSL - 1u));
    s = loop_start + (base_step < 0 ? 0 : base_step);
    return s & (PV_NSL - 1);
}
static float hm_lp = 1.0f;               /* HUMAN: the tone of the played hit about to start (1 = as recorded) */
/* A slice at this step. Played (a key, the ghost, a roll: who 1 to 3) it starts on its hit. The break itself (who 0)
 * is not cut at all: it is the recording as it was played, the drummer's own timing and swing included, so a head
 * that is already on the break's own time just carries on. Coming back from somewhere else it lands where the
 * break would have been; if this slice's hit came a little early in the recording it starts on the hit, so that no
 * attack is ever chopped. Within 3 % of a step of the break's time it runs that much faster or slower for the
 * step, and is exactly on it by the next. */
static void trig_slice_at(int bi, int s, float frac, float amp, int who)
{
    const pv_brk_t *b = &BR[bi];
    float u = sl_unit(b), st, lag = 0.0f;
    head_t *h = &HD[cur];
    if (who != 0) {
        trig(bi, s, sl_start(b, s) + frac * u, amp, sl_pan(b, s, who), 1.0f, hm_lp, XF);
        hm_lp = 1.0f;
        return;
    }
    st = ((float)s + frac) * u;
    if (h->on && h->gt > 0.0f && h->bi == bi && !h->grain && !time_grain && !rev_now && h->bend == 1.0f &&
        h->amp == amp && sgn > 0.99f && !half_on) {
        float d = pl_f(h->pos) - wrapf(st, (float)b->len), half = (float)b->len * 0.5f, reach = u * 0.03f;
        if (d > half)
            d -= (float)b->len;
        if (d < -half)
            d += (float)b->len;
        if (d < reach && d > -reach) {                     /* near enough to be back on the break's time within the step */
            h->slice = (uint8_t)s;
            h->unit = u - d;
            h->pant = sl_pan(b, s, 0);
            top_slice(h, bi, s);
            h->life = !run ? (int32_t)sps : swing > 0.001f && !hold_heads ? (int32_t)(sps * 1.02f) : -1;
            head_speeds(h);
            cur_start = sl_start(b, s);
            ui_slice = (int8_t)s;
            return;
        }
    }
    if (frac <= 0.0f) {
        float hs = sl_start(b, s);
        if (hs < st && st - hs < (float)b->rate * 0.045f) {
            lag = st - hs;
            st = hs;
        }
    }
    trig(bi, s, st, amp, sl_pan(b, s, 0), 1.0f, 1.0f, XF);
    if (lag > 0.0f) {
        h = &HD[cur];
        h->unit = u + lag > u * 1.03f ? u * 1.03f : u + lag;
        head_speeds(h);
    }
}
/* back to where the break is underneath (a key or a pad let go) */
static void resync(void)
{
    int s, bi;
    if (!run)
        return;
    s = g_cut_slice >= 0 ? g_cut_slice : base_slice();
    bi = g_cut_slice >= 0 && g_cut_brk >= 0 ? g_cut_brk : cur_brk;
    trig_slice_at(bi, s, step_len > 0 ? (float)step_pos / (float)step_len : 0.0f, 1.0f, g_cut_slice >= 0 ? 2 : 0);
}

/* ================================================================ the repeaters ================================== */
/* ROLL, BOUNCE and BUILD repeat the slice that sounds, one of them at a time. Their clock counts in steps and starts
 * with the two bars, so a repeat longer than a step, or three across a beat, keeps to the bar. */
static const float ROLL_STEPS[17] = { 4.0f, 3.0f, 2.0f, 1.5f, 1.0f, 0.666667f, 0.5f, 0.333333f, 0.25f, 0.166667f, 0.125f,
                                      0.083333f, 0.0625f, 0.0625f, 0.0625f, 0.0625f, 0.0625f };
static const float BOUNCE_OVER[3] = { 4.0f, 8.0f, 16.0f };
/* the repeat about to sound: the steps until the next, its level and its pitch in semitones */
static float rp_interval(float *amp, float *st)
{
    float iv, k = (float)roll_k, lo = 48.0f * inv_sps;
    *amp = 1.0f;
    *st = 0.0f;
    if (rp_mode == FX_BOUNCE) {                            /* quick in the middle of OVER, slow at its ends */
        float u = rp_clock / BOUNCE_OVER[fint(FX_BOUNCE, 0)], h;
        u -= (float)(int)u;
        h = u < 0.5f ? u * 2.0f : 2.0f - u * 2.0f;
        iv = f_exp2(-h * (float)(1 + fint(FX_BOUNCE, 1)));
        *amp = 1.0f - 0.3f * h;
        *st = fbip(FX_BOUNCE, 2) * 12.0f * h;
    } else if (rp_mode == FX_BUILD) {                      /* quarters, eighths, sixteenths, thirty-seconds */
        static const float OVER[4] = { 8.0f, 16.0f, 32.0f, 64.0f };
        float u = rp_run / OVER[fint(FX_BUILD, 0)];
        int stage;
        if (u > 1.0f)
            u = 1.0f;
        bld_u = u;
        stage = (int)(u * 4.0f);
        iv = stage >= 3 ? 0.25f : stage == 2 ? 0.5f : stage == 1 ? 1.0f : 2.0f;
        *amp = 0.8f + 0.2f * u;
        *st = fpct(FX_BUILD, 2) * 12.0f * u;
    } else {
        int idx = fint(FX_ROLL, 0) + (int)(fx_x[FX_ROLL] * 4.99f);
        float bend = fbip(FX_ROLL, 1), ramp = fbip(FX_ROLL, 2);
        iv = ROLL_STEPS[idx > 16 ? 16 : idx];
        *st = f_clamp(bend * 2.0f * k, -24.0f, 24.0f);     /* up to two semitones a repeat */
        if (ramp != 0.0f) {                                /* RAMP: over the steps since the first repeat, two bars at most */
            float u = (float)k * iv / (16.0f * (ramp < 0.0f ? -ramp : ramp));
            *amp = ramp < 0.0f ? f_exp2(-5.0f * u) : f_clamp(0.06f + 0.94f * u, 0.06f, 1.0f);
        } else {
            *amp = 1.0f;
        }
    }
    return iv < lo ? lo : iv;
}
static void rp_tick(void)
{
    float amp, st, iv = rp_interval(&amp, &st);
    int xf = (int)(iv * sps * 0.25f);
    trig(roll_brk, roll_slice, roll_start, amp < 0.03f ? 0.03f : amp, sl_pan(&BR[roll_brk], roll_slice, 3),
         f_exp2(st * (1.0f / 12.0f)), 1.0f, xf > XF ? XF : xf < 16 ? 16 : xf);
    roll_k++;
    if (rp_mode == FX_BOUNCE) {                            /* as the gaps come; a new round starts on its line */
        float over = BOUNCE_OVER[fint(FX_BOUNCE, 0)], edge = ((float)(int)(rp_clock / over + 0.0005f) + 1.0f) * over;
        rp_next = rp_clock + iv;
        if (rp_next > edge - 0.3f * iv)                    /* no stub before the line */
            rp_next = edge;
    } else {                                               /* on the grid of its interval */
        rp_next = ((float)(int)(rp_clock / iv + 0.0005f) + 1.0f) * iv;
    }
}
/* a repeater begins: it takes the slice that sounds */
static void rp_begin(int mode)
{
    head_t *h = &HD[cur];
    rp_mode = mode;
    roll_k = 0;
    rp_run = 0.0f;
    bld_u = 0.0f;
    rp_clock = (float)(gstep & 15u) + (step_len > 0 ? (float)step_pos / (float)step_len : 0.0f);
    if (h->on && h->gt > 0.0f) {
        roll_brk = h->bi;
        roll_slice = h->slice;
        roll_start = sl_start(&BR[roll_brk], roll_slice);
    } else {
        roll_brk = cur_brk;
        roll_slice = base_slice();
        roll_start = sl_start(&BR[cur_brk], roll_slice);
    }
    rp_tick();
}

/* TRIPLET: three of the beat's four sixteenths, a third of the beat apart (GRID 1/8T); the same twice as fast
 * (1/16T); or three of two beats' eighths, across the two (1/4T). The first of every three is as loud as recorded, the
 * other two ACCENT softer. */
static inline uint32_t trp_cycle(void) { return fint(FX_TRIPLET, 1) % 3 == 2 ? 3u : 1u; }   /* steps a cycle, less 1 */
static void trp_tick(void)
{
    static const uint8_t PICK[4][3] = { { 0, 1, 2 }, { 0, 1, 3 }, { 0, 2, 3 }, { 1, 2, 3 } };
    int q = PICK[fint(FX_TRIPLET, 0) & 3][trp_j % 3];
    float amp = trp_j % 3 ? 1.0f - 0.8f * fpct(FX_TRIPLET, 2) : 1.0f;
    if (fint(FX_TRIPLET, 1) % 3 == 2)
        trig_slice_at(trp_brk, trp_s[q], 0.0f, amp, 2);
    else
        trig_slice_at(trp_brk, trp_s[q >> 1], (q & 1) ? 0.5f : 0.0f, amp, 2);
    HD[cur].life = (int32_t)(trp_sp * 0.75f);              /* most of the way to the next, then the gap */
    trp_j++;
}
/* SHUFFLE: the slice that stands in for slice s at this step. DICE and the step decide, so a shuffle is a pattern: it
 * comes round the same every two bars, and the same number is the same shuffle tomorrow */
static int shuffle_of(int s)
{
    const pv_brk_t *b = &BR[cur_brk];
    int g = 1 << (fint(FX_SHUFFLE, 0) % 3), reach = fint(FX_SHUFFLE, 1), mask = reach == 0 ? 3 : reach == 1 ? 7 : 15, t;
    uint32_t at, h;
    if (mask < 2 * g - 1)
        mask = 2 * g - 1;                                  /* (two pieces of SIZE to trade, at least) */
    at = ((gstep & 15u) - (uint32_t)(s & (g - 1))) & 15u;  /* the step its piece began at: one roll a piece */
    h = (uint32_t)fint(FX_SHUFFLE, 2) * 2654435761u + at * 40503u + 12345u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    if ((float)(h & 255u) >= fx_x[FX_SHUFFLE] * 256.0f)
        return s;
    t = ((s & ~mask) | (int)((h >> 8) & (uint32_t)mask)) & ~(g - 1);
    if (t == (s & ~(g - 1)))
        t = ((s & ~mask) | ((s + g + (int)((h >> 12) & 1u) * g) & mask)) & ~(g - 1);
    t |= s & (g - 1);                                      /* the same place in the other piece */
    if (b->kind[t] == PV_KIND_REST && b->kind[s] != PV_KIND_REST)   /* never a hole where a hit was */
        return s;
    return t;
}

/* ================================================================ the rules ====================================== */
/* JAM, WALK, MARKOV, EUCLID, LIFE and CHAOS each choose what a step plays by a rule of their own. One of them is in
 * force at a time: the one whose key counts most (a finger's before a lock's before the ghost's; of two fingers, the
 * later). What they roll comes from the dice (db_dice.h) and the step alone, so each is a pattern that comes round,
 * not noise: the same dice give the same pattern, and a setting turned back gives back what was there.
 *
 * KEEP and the rules. What a rule played while a finger or the ghost had its key is in the record of the step, and a
 * kept pattern plays it again from there: no new roll. A rule that is locked stays on over a kept pattern as any
 * locked effect does, and still answers its knobs; its time is then the two bars KEEP took, and at their first step
 * everything it remembers is put back as it was there, so its two bars go round too. */
static inline int is_rule(int fx) { return fx >= FX_JAM && fx <= FX_CHAOS; }
/* what the rules remember from step to step */
typedef struct {
    float ch_x;                          /* CHAOS: the map's value, 0: not begun */
    uint32_t lf_seed, lf_g;              /* LIFE: the dice its colony grew from; the generation's number */
    uint16_t lf_cells;                   /* ... the colony, a bit a step of the two bars; 0: none yet */
    int8_t fx;                           /* the rule in force at the step before, -1 none */
    int8_t wk_o;                         /* WALK: how far from its place the groove is, in slices */
    int8_t mk_last;                      /* MARKOV: the slice it played last */
    int8_t ch_off, ch_k;                 /* CHAOS: the place it picked in its span, and the steps since */
    uint8_t wk_ph, eu_ph;                /* WALK, EUCLID: the four-bar phrase they are in */
    uint8_t eu_k;                        /* EUCLID: which of the groove's kicks and snares is next */
    uint8_t lf_n;                        /* LIFE: how many cells it began with */
} rstate_t;
static rstate_t RS, rs_hist[HIST_N], rs_keep;   /* now; as each of the last steps began; as KEEP's bars began */
static uint8_t rl_lock;                  /* the rule in force is a lock's alone: KEEP has nothing to keep of it, it stays on */
static float rl_x;                       /* ... and how deep its key is held */
static int8_t mk_brk = -1;               /* MARKOV: the section it has learnt */
static uint8_t mk_t[4][4];               /* ... and how often drum b follows drum a there */
static uint8_t rat_n, rat_k;             /* a ratchet: the step's slice rat_n times in the step; the next is the rat_k-th */
static int8_t rat_s, rat_bi;
static uint8_t ui_dice;                  /* what a rule did at this step, for the screen */
static int lock_now(int k);

/* The dice's memory. What plays by chance (the ghost, the rules, the part locks) is a pattern: PHRASE long, in parts
 * of two bars (a groove's length), and each part is the same every time it comes round, because its dice are asked by
 * the pattern's seed, the part's place and how often that part has been rolled again. DRIFT says how often that is:
 * when the phrase has come round twice (so a change is heard twice before the next), each part moves on with that
 * chance; at 100 every part does, every time. Nothing moves under KEEP, and the two bars it took may lie across a
 * part's edge: what was before that edge is asked as it was then (dvp, lkvp). PLAY and RESET start from the top. */
static uint8_t dv[8], dvp[8];            /* how often each part of the phrase has been rolled again; before the last edge */
static uint8_t lkv[PV_NKEYS], lkvp[PV_NKEYS];   /* ... and each key's part lock */
static uint32_t dp_at;                   /* the step of the last edge */
static void rules_clear(void)                              /* PLAY and RESET: every rule from its beginning */
{
    memset(&RS, 0, sizeof RS);
    memset(dv, 0, sizeof dv);
    memset(dvp, 0, sizeof dvp);
    memset(lkv, 0, sizeof lkv);
    memset(lkvp, 0, sizeof lkvp);
    dp_at = 0;
    RS.fx = -1;
    RS.ch_off = -1;
    RS.wk_ph = RS.eu_ph = 0xFF;
    for (uint32_t i = 0; i < HIST_N; i++)
        rs_hist[i] = RS;
    rs_keep = RS;
    rat_n = rat_k = 0;
}
static inline uint32_t ph_shift(void) { return 4u + (uint32_t)ival(P_PHRASE); }   /* a phrase: two to this power, in steps */
static inline uint32_t dice_var_at(uint32_t step)
{
    return (kept && step < dp_at ? dvp : dv)[((step & ((1u << ph_shift()) - 1u)) >> 4) & 7u];
}
/* a rule's own dice, for the part of the phrase it is in */
static inline uint32_t rule_step(void);
static inline uint32_t rule_lane(uint32_t tag) { return dice_lane(rng_seed + 0x9e3779b1u * dice_var_at(rule_step()), tag); }
static inline uint32_t rule_p(float p)                     /* a chance 0..1 as the dice take it: 0 never, 65536 always */
{
    return p <= 0.0f ? 0u : p >= 1.0f ? 65536u : (uint32_t)(p * 65536.0f);
}
/* the step the rules go by: the clock's, or under KEEP the step of the kept two bars that this one repeats */
static inline uint32_t rule_step(void) { return kept ? keep_t - ((keep_t - gstep) & KM) : gstep; }
/* HUMAN: a hit of the ghost's or of a rule's as a hand would play it at this step, softer and duller by dice that come
 * round with the phrase; mostly nearly as it was, now and then a ghost note, and less so on the beat */
static float human(float amp)
{
    float h = pct(P_HUMAN), r;
    uint32_t st = rule_step() & ((1u << ph_shift()) - 1u);
    if (h <= 0.0f)
        return amp;
    r = (float)dice_u16(rule_lane(0x48554d4eu), 0u, st) * (1.0f / 65536.0f);
    r *= (st & 1u) ? r : 0.5f * r;
    hm_lp = 1.0f - 0.7f * h * r;
    return amp * (1.0f - 0.75f * h * r);
}
/* The rule in force at this step, -1 none. A lock is asked as it is at this step (keys_update hears of a part lock's
 * beat a block later). A kept pattern holds its keys in the ghost's name: that is no new roll. */
static int rule_pick(void)
{
    uint32_t best = 0;
    int k, key = -1, gh = !(kept && !ghost_full);
    for (k = 0; k < PV_NKEYS; k++)
        if (is_rule(key_fx[k])) {
            uint32_t r = key_held[k] ? 0x80000000u | (key_seq[k] & 0x0FFFFFFFu) : lock_now(k) ? 0x40000000u | (key_seq[k] & 0x0FFFFFFFu) :
                         gh && key_gh[k] ? 0x20000000u : 0u;
            if (r > best) {
                best = r;
                key = k;
            }
        }
    rl_lock = (uint8_t)((best >> 30) == 1u);
    if (key < 0)
        return -1;
    {                                                      /* the key's depth, as keys_update has it */
        const pv_fxinfo_t *f = &pv_fx[key_fx[key]];
        uint8_t pr = pv_press[key];
        float x = (float)f->x0 * 0.01f;
        if ((best >> 31) && pr != PV_NOPRESS && key < PV_PRESS_KEYS) {
            x = (float)(pr > 127 ? 127 : pr) * (1.0f / 127.0f);
            if (f->floor)
                x = 0.25f + 0.75f * x;
        } else if ((best >> 29) == 1u) {
            x = key_ghx[key];
        }
        if (key_gh[key] && key_ghx[key] > x)
            x = key_ghx[key];
        rl_x = x;
    }
    return key_fx[key];
}
static inline float euclid_amp(float x) { return 0.55f + 0.45f * x; }   /* EUCLID: a hit as loud as its key is pressed */
/* LIFE: the cells alive to begin with, n of the sixteen, the ones the dice rank first: more START adds to them */
static uint16_t life_start(int n)
{
    uint32_t lane = dice_lane(rng_seed, 0x4C494645u);
    uint16_t c = 0;
    for (uint32_t i = 0; i < PV_NSL; i++)
        if (dice_rank(lane, 0u, i, PV_NSL) < (uint32_t)n)
            c |= (uint16_t)(1u << i);
    return c;
}
static uint16_t life_next(uint16_t c)                      /* a generation on, the two bars a ring */
{
    static const uint8_t RULE[6] = { 30, 54, 90, 110, 150, 184 };
    uint32_t rule = RULE[fint(FX_LIFE, 0) % 6], n = 0;
    for (int i = 0; i < PV_NSL; i++) {
        uint32_t l = (c >> ((i + 15) & 15)) & 1u, m = (c >> i) & 1u, r = (c >> ((i + 1) & 15)) & 1u;
        n |= ((rule >> (l << 2 | m << 1 | r)) & 1u) << i;
    }
    return (uint16_t)n;
}
/* What the rule plays at this step: the slice; in *bi the section; in *who how it starts (0: as the recording runs,
 * 1: on its hit, 2: on its hit and swung to a side); in *amp how loud. The slice the groove is at and the section in
 * force: the rule changes nothing here. -1: nothing starts, and what sounds runs on. */
static int rule_slice(int fx, int s, int *bi, int *who, float *amp)
{
    const pv_brk_t *b = &BR[cur_brk];
    uint32_t now = rule_step(), sh = ph_shift(), ph = now & ((1u << sh) - 1u), phr = (now >> sh) & 0x7Fu, lane;   /* the phrase */
    int t = s, i, begins = fx != RS.fx;
    float x = rl_x;
    RS.fx = (int8_t)fx;
    switch (fx) {
    case FX_JAM: {                                         /* the same place in another of the kit's grooves */
        const pv_kit_t *k = &KT[cur_kit];
        int size = 1 << (fint(FX_JAM, 2) & 3), reach = fint(FX_JAM, 1), n = k->nsec + (reach == 2 ? k->nfill : 0), pick;
        uint32_t w = ph / (uint32_t)size;                  /* the dice are asked once a window of SIZE */
        lane = rule_lane(0x4A414D20u);
        if (!fill_run && n > 1 && dice_hit(lane, (uint32_t)size, w, rule_p(fpct(FX_JAM, 0) * x))) {
            if (reach == 0) {
                pick = (cur_sect + 1) % k->nsec;
            } else {
                pick = (int)dice_pick(lane, (uint32_t)size + 16u, w, (uint32_t)(n - 1));
                if (pick >= cur_sect)
                    pick++;
            }
            *bi = pick < k->nsec ? k->sec[pick] : k->fill[pick - k->nsec];
        }
        *who = 0;
        break;
    }
    case FX_WALK: {                                        /* the groove from a little earlier or later, a step at a time */
        static const int8_t ST[3] = { 1, 2, 4 }, RG[3] = { 2, 4, 8 };
        int step = ST[fint(FX_WALK, 0) % 3], range = RG[fint(FX_WALK, 1) % 3];
        uint32_t w = ph / (uint32_t)step;
        lane = rule_lane(0x57414C4Bu);
        if (range < step)
            range = step;
        if (RS.wk_ph != phr) {
            RS.wk_ph = (uint8_t)phr;
            RS.wk_o = 0;                                   /* every phrase from its own place again */
        }
        if (ph != 0u && ph % (uint32_t)step == 0u && dice_hit(lane, (uint32_t)step, w, rule_p(0.3f + 0.7f * x))) {
            int dir = dice_roll(lane, (uint32_t)step + 8u, w) & 1u ? step : -step;
            if (RS.wk_o && dice_hit(lane, (uint32_t)step + 16u, w, rule_p(fpct(FX_WALK, 2))))
                dir = RS.wk_o > 0 ? -step : step;          /* its own place draws it */
            if (RS.wk_o + dir > range || RS.wk_o + dir < -range)
                dir = 0;                                   /* at the end of its range it waits (PULL is what turns it) */
            RS.wk_o = (int8_t)(RS.wk_o + dir);
        }
        t = (s + RS.wk_o) & 15;
        *who = 0;
        break;
    }
    case FX_MARKOV: {                                      /* what follows the drum it played last, as this groove has it */
        uint32_t lp = 4u << (fint(FX_MARKOV, 1) & 3), q = now & (lp - 1u);
        int from, want = b->kind[s], tot = 0, r, d;
        lane = rule_lane(0x4D524B56u);
        if (mk_brk != cur_brk) {                           /* the groove's habits: which drum follows which */
            memset(mk_t, 0, sizeof mk_t);
            for (i = 0; i < PV_NSL; i++)
                mk_t[b->kind[i] & 3][b->kind[(i + 1) & 15] & 3]++;
            mk_brk = (int8_t)cur_brk;
        }
        if (begins || q == 0u)
            RS.mk_last = (int8_t)((s + 15) & 15);          /* the line starts where the groove is */
        from = b->kind[RS.mk_last & 15] & 3;
        if (dice_hit(lane, lp, q, rule_p(fpct(FX_MARKOV, 0) * x))) {
            for (i = 0; i < 4; i++)
                tot += mk_t[from][i];
            r = (int)dice_pick(lane, lp + 1u, q, (uint32_t)(tot > 0 ? tot : 1));
            for (i = 0; i < 4 && tot; i++)
                if ((r -= mk_t[from][i]) < 0) {
                    want = i;
                    break;
                }
        }
        if (want == PV_KIND_REST && b->kind[s] != PV_KIND_REST)   /* never a hole where a hit was */
            want = b->kind[s];
        for (d = 0; d <= 8; d++) {                         /* that drum, from the nearest place it is played */
            if (b->kind[(s + d) & 15] == want) {
                t = (s + d) & 15;
                break;
            }
            if (b->kind[(s + 16 - d) & 15] == want) {
                t = (s + 16 - d) & 15;
                break;
            }
        }
        RS.mk_last = (int8_t)t;
        if (fint(FX_MARKOV, 2) && KT[cur_kit].nsec > 1) {   /* SOURCE KIT: that drum from another of the kit's grooves */
            const pv_kit_t *k = &KT[cur_kit];
            int pick = (int)dice_pick(lane, lp + 2u, q, (uint32_t)(k->nsec - 1)), ob;
            if (pick >= cur_sect)
                pick++;
            ob = k->sec[pick];
            for (d = 0; d <= 8; d++) {
                if (BR[ob].kind[(s + d) & 15] == want) {
                    t = (s + d) & 15;
                    *bi = ob;
                    break;
                }
                if (BR[ob].kind[(s + 16 - d) & 15] == want) {
                    t = (s + 16 - d) & 15;
                    *bi = ob;
                    break;
                }
            }
        }
        *who = 1;
        break;
    }
    case FX_EUCLID: {                                      /* HITS as evenly as they go over STEPS */
        int steps = fint(FX_EUCLID, 1), hits = fint(FX_EUCLID, 0), n = 0, r;
        uint32_t p;
        if (steps < 2)
            steps = 2;
        if (hits > steps)
            hits = steps;
        if (RS.eu_ph != phr) {
            RS.eu_ph = (uint8_t)phr;
            RS.eu_k = 0;                                   /* every phrase from the groove's first drum again */
        }
        p = (now + (uint32_t)steps - (uint32_t)(fint(FX_EUCLID, 2) % steps)) % (uint32_t)steps;
        if ((p * (uint32_t)hits) % (uint32_t)steps >= (uint32_t)hits)
            return -1;
        for (i = 0; i < PV_NSL; i++)
            n += b->kind[i] == PV_KIND_KICK || b->kind[i] == PV_KIND_SNARE;
        if (!n)
            break;
        r = RS.eu_k++ % n;                                 /* the groove's kicks and snares, in their order */
        for (i = 0; i < PV_NSL; i++)
            if ((b->kind[i] == PV_KIND_KICK || b->kind[i] == PV_KIND_SNARE) && r-- == 0) {
                t = i;
                break;
            }
        *who = 1;
        *amp = euclid_amp(x);
        break;
    }
    case FX_LIFE: {                                        /* a live cell plays its step two, three or four times */
        uint32_t g = now / (16u >> (fint(FX_LIFE, 2) & 3));
        int n = 1 + (int)(fpct(FX_LIFE, 1) * 15.0f + 0.5f);
        if (!RS.lf_cells || RS.lf_seed != rng_seed || RS.lf_n != n) {   /* a colony from the dice, START of the sixteen */
            RS.lf_cells = life_start(n);
            RS.lf_seed = rng_seed;
            RS.lf_n = (uint8_t)n;
            RS.lf_g = g;                                   /* (and it is heard before it moves on) */
        }
        if (RS.lf_g != g) {                                /* a generation every RATE */
            uint16_t c = life_next(RS.lf_cells);
            RS.lf_cells = c == 0u || c == 0xFFFFu || c == RS.lf_cells ? life_start(n) : c;   /* died out, or stands still: again */
            RS.lf_g = g;
        }
        if (((RS.lf_cells >> (now & 15u)) & 1u) && b->kind[s] != PV_KIND_REST)
            rat_n = (uint8_t)(2 + (x > 0.5f) + (x > 0.85f));
        *who = 0;
        break;
    }
    case FX_CHAOS: {                                       /* x becomes r x (1 - x): one place, two, four, anywhere */
        int span = 2 << (fint(FX_CHAOS, 1) & 3), size = 1 << (fint(FX_CHAOS, 2) & 1);
        if (begins || RS.ch_off < 0 || (now & (uint32_t)(size - 1)) == 0u) {
            float r = 2.8f + 1.2f * fpct(FX_CHAOS, 0) * x;  /* a light touch: a tight loop; leant on: all of CHAOS */
            if (!(RS.ch_x > 0.002f && RS.ch_x < 0.998f))   /* not begun, or run aground: a place to start from */
                RS.ch_x = 0.3f + (float)(dice_u16(rule_lane(0x43484153u), 0u, now) & 255u) * 0.001f;
            RS.ch_x = r * RS.ch_x * (1.0f - RS.ch_x);
            RS.ch_off = (int8_t)(RS.ch_x * (float)span);
            if (RS.ch_off >= span)
                RS.ch_off = (int8_t)(span - 1);
            RS.ch_k = 0;
        } else {
            RS.ch_k++;
        }
        t = ((s & ~(span - 1)) + ((RS.ch_off + RS.ch_k) & (span - 1))) & 15;
        if (b->kind[t] == PV_KIND_REST && b->kind[s] != PV_KIND_REST)   /* never a hole where a hit was */
            t = (t + 1) & 15;
        *who = 2;
        break;
    }
    default:
        break;
    }
    return t;
}
/* a ratchet's next hit: the step's slice from its start again */
static void rat_tick(void)
{
    const pv_brk_t *b = &BR[rat_bi];
    int xf = step_len / (rat_n * 4);
    float d = (rat_k & 1) ? 1.0f : -1.0f;
    trig(rat_bi, rat_s, sl_start(b, rat_s), 0.88f, pan_of(0.7f * d, 0.3f * d), 1.0f, 1.0f,
         xf > XF ? XF : xf < 16 ? 16 : xf);
    rat_k++;
}

/* ================================================================ the ghost ====================================== */
static void g_press(int key, int steps, float x0, float x1)
{
    key_gh[key] = 1;
    g_left[key] = g_total[key] = (uint8_t)steps;
    g_x0[key] = x0;
    g_x1[key] = x1;
    key_ghx[key] = x0;
}
/* The ghost reaches for a key of one family (ROLLS, WARPS or COLORS on its page), whatever effects the keys hold
 * now: the effects' weights choose among them, and each effect says how it likes to be held. Steps held, 0: none. */
static int g_busy(int fam)
{
    for (int k = 0; k < PV_NKEYS; k++)
        if (g_left[k] && pv_fx[key_fx[k]].fam == fam)
            return 1;
    return 0;
}
static int g_throw(int fam, int to_end, int snare)
{
    const pv_fxinfo_t *f;
    int k, tot = 0, r, len, key = -1;
    float a, b;
    for (k = 0; k < PV_NKEYS; k++)
        if (pv_fx[key_fx[k]].fam == fam)
            tot += pv_fx[key_fx[k]].gw;
    if (!tot)
        return 0;
    r = rn(tot);
    for (k = 0; k < PV_NKEYS && key < 0; k++)
        if (pv_fx[key_fx[k]].fam == fam && (r -= pv_fx[key_fx[k]].gw) < 0)
            key = k;
    if (key < 0)
        return 0;
    f = &pv_fx[key_fx[key]];
    len = f->glo + rn(f->ghi - f->glo + 1);
    if (len > to_end)                                      /* a press ends with its two bars: the next have dice of their own */
        len = to_end;
    if (len < 1)
        len = 1;
    switch (f->gsh) {
    case GH_ROLL:
        a = rf() * 0.5f;
        b = rn(100) < 40 ? f_clamp(a + 0.5f, 0.0f, 1.0f) : a;
        break;
    case GH_RISE:
        a = rn(2) ? 0.0f : 1.0f;
        b = 1.0f - a;
        break;
    case GH_END:                                           /* only into the bar's end: letting go lands on the one */
        if (to_end != 2 && to_end != 4)
            return 0;
        len = to_end;
        a = b = len == 2 ? 0.7f : 0.3f;
        break;
    case GH_HIT:
        len = 1;
        if (!snare && !rn(2))
            return 1;                                      /* (it thought about it) */
        a = b = 1.0f;
        break;
    case GH_FULL:
        a = b = 1.0f;
        break;
    default:
        a = 0.4f + 0.6f * rf();
        b = 0.4f + 0.6f * rf();
        break;
    }
    g_press(key, len, a, b);
    return len;
}
/* how ready the phrase is for something to happen: little on the downbeats, most at the end of its every second two
 * bars (a phrase of two bars has no second: each time round is to be the same) */
static float phrase_w(uint32_t g)
{
    uint32_t p = g & 15u, second = (g >> 4) & 1u & (ph_shift() - 4u ? 1u : 0u);
    if (p == 0u)
        return 0.12f;
    if (p == 8u)
        return 0.3f;
    if (p >= 12u)
        return second ? 1.5f : 1.0f;
    if (p >= 8u)
        return second ? 0.75f : 0.6f;
    return 0.5f;
}
static int in_kit(int bi)
{
    const pv_kit_t *k = &KT[cur_kit];
    int i;
    for (i = 0; i < k->nsec; i++)
        if (k->sec[i] == bi)
            return 1;
    for (i = 0; i < k->nfill; i++)
        if (k->fill[i] == bi)
            return 1;
    return 0;
}
static void ghost_cut(float g)
{
    const pv_brk_t *b = &BR[cur_brk];
    int s = base_slice(), t = s, r = rn(100), i;
    if (r < 40) {                                          /* the same place in another beat */
        static const int8_t D[4] = { 4, -4, 8, 2 };
        t = (s + D[rn(4)]) & 15;
    } else if (r < 70) {                                   /* another slice of the same kind */
        int k = b->kind[s], n = 0, pick;
        for (i = 0; i < PV_NSL; i++)
            n += b->kind[i] == k && i != s;
        if (n) {
            pick = rn(n);
            for (i = 0; i < PV_NSL; i++)
                if (b->kind[i] == k && i != s && pick-- == 0)
                    t = i;
        }
    } else if (r < 88) {                                   /* the slice before, again */
        t = (s + 15) & 15;
    } else {
        t = rn(PV_NSL);
    }
    if (b->kind[t] == PV_KIND_REST && b->kind[s] != PV_KIND_REST)   /* never a hole where a hit was */
        t = (t + 1) & 15;
    g_cut_slice = (int8_t)t;
    g_cut_brk = -1;
    if (g > 0.7f && rn(100) < 15) {                        /* a tunnel: the same place in another of the kit's sections */
        const pv_kit_t *k = &KT[cur_kit];
        int n = k->nsec + k->nfill, pick = rn(n > 0 ? n : 1);
        int bi = pick < k->nsec ? k->sec[pick] : k->fill[pick - k->nsec];
        if (bi != cur_brk) {
            g_cut_brk = (int8_t)bi;
            g_cut_slice = (int8_t)s;
        }
    }
    g_cut_left = rn(4) == 0 ? 2 : 1;
}
/* Two bars begin: which parts of the phrase move on (DRIFT), and the ghost's dice for this one. Nothing of the ghost's
 * is carried in from the two bars before, so these two are the same every time they come round. */
static void dice_part(void)
{
    uint32_t sh = ph_shift(), part = (gstep >> 4) & ((1u << (sh - 4u)) - 1u), pass = gstep >> sh, cyc = gstep >> 4;
    uint32_t d = (uint32_t)ival(P_DRIFT), p = d * 65536u / 100u, lane = dice_lane(rng_seed, 0x44524654u), k;
    memcpy(dvp, dv, sizeof dvp);
    memcpy(lkvp, lkv, sizeof lkvp);
    dp_at = gstep;
    if (part == 0u && pass && (d >= 100u || !(pass & 1u)))
        for (k = 0; k < 8u; k++)
            dv[k] = (uint8_t)(dv[k] + dice_hit(lane, k, pass, p));
    if (cyc && (d >= 100u || cyc % PV_LOCK_HOLD == 0u))
        for (k = 0; k < PV_NKEYS; k++)
            lkv[k] = (uint8_t)(lkv[k] + dice_hit(lane, 16u + k, cyc, p));
    rng = dice_roll(lane, dv[part & 7u], 64u + part) | 1u;
    memset(key_gh, 0, sizeof key_gh);
    memset(g_left, 0, sizeof g_left);
    memset(g_rest, 0, sizeof g_rest);
    g_cut_slice = g_cut_brk = -1;
    g_cut_left = 0;
}
static void ghost_step(void)
{
    float g = ghost_full ? 1.0f : ghost_amt, w = phrase_w(gstep), rest_k;
    int p, i, len, to_end = 16 - (int)(gstep & 15u);
    if (!(gstep & 15u) && !kept)
        dice_part();
    /* what is running moves on */
    for (p = 0; p < PV_NKEYS; p++)
        if (g_left[p]) {
            if (--g_left[p] == 0)
                key_gh[p] = 0;
            else
                key_ghx[p] = g_x0[p] + (g_x1[p] - g_x0[p]) * (1.0f - (float)g_left[p] / (float)g_total[p]);
        }
    if (g_cut_left && --g_cut_left == 0) {
        g_cut_slice = -1;
        g_cut_brk = -1;
    }
    for (i = 0; i < 4; i++)
        if (g_rest[i])
            g_rest[i]--;
    if (kept && !ghost_full) {                           /* the pattern plays, nothing is thrown */
        const pstep_t *q = &pat[gstep & KM];
        for (p = 0; p < PV_NKEYS; p++) {
            key_gh[p] = (uint8_t)((q->pads >> p) & 1u);
            key_ghx[p] = (float)q->x[p] * (1.0f / 255.0f);
            g_left[p] = 0;
        }
        g_cut_slice = q->slice;
        g_cut_brk = (int8_t)(in_kit(q->brk) ? q->brk : -1);   /* a tunnel kept from another kit is this kit's own slice */
        g_cut_left = q->slice >= 0 ? 1 : 0;
        g_act = q->act;
        g_amp = 1.0f;
        if (g_act & PA_AMP)                                /* EUCLID's hit: as loud as its key was pressed */
            for (p = 0; p < PV_NKEYS; p++)
                if (key_gh[p] && key_fx[p] == FX_EUCLID)
                    g_amp = euclid_amp(key_ghx[p]);
        return;
    }
    if (g <= 0.001f)
        return;
    g = g * (0.4f + 0.6f * g);                             /* the knob's first half is gentle */
    rest_k = 1.3f - g;
    /* cuts */
    if (!g_cut_left && !g_rest[0] && rf() < g * w_cuts * (0.25f + 0.75f * w) * 0.9f) {
        ghost_cut(g);
        g_rest[0] = (uint8_t)(g_cut_left + (int)(rest_k * (float)rn(3)));
    }
    /* the keys that repeat and rearrange: one at a time */
    if (!g_busy(FAM_ROLL) && !g_rest[1] && rf() < g * w_rolls * w * 0.55f &&
        (len = g_throw(FAM_ROLL, to_end, 0)) != 0)
        g_rest[1] = (uint8_t)(len + 1 + (int)(rest_k * (float)rn(4)));
    /* the keys that move the tape: one at a time */
    if (!g_busy(FAM_WARP) && !g_rest[2] && rf() < g * w_warps * w * 0.42f &&
        (len = g_throw(FAM_WARP, to_end, 0)) != 0)
        g_rest[2] = (uint8_t)(len + 2 + (int)(rest_k * (float)rn(6)));
    /* the keys that colour the sound: one at a time */
    if (!g_busy(FAM_COLOR) && !g_rest[3] && rf() < g * w_cols * (0.4f + 0.6f * w) * 0.36f &&
        (len = g_throw(FAM_COLOR, to_end, BR[cur_brk].kind[base_slice()] == PV_KIND_SNARE)) != 0)
        g_rest[3] = (uint8_t)(len + 1 + (int)(rest_k * (float)rn(6)));
}

/* ================================================================ the clock ====================================== */
static void rec_clear(pstep_t *r)
{
    memset(r, 0, sizeof *r);
    r->slice = -1;
    r->brk = -1;
}
static void keep_take(uint32_t end)                        /* the keep_n steps up to step end become the pattern */
{
    uint32_t ph, t;
    keep_t = end;
    rs_keep = rs_hist[(end + 1u - keep_n) & (HIST_N - 1u)];   /* what the rules remembered when these bars began */
    for (ph = 0; ph < keep_n; ph++) {
        t = end - ((end - ph) & KM);                       /* the last step with this place in the bars */
        if (t == gstep && run)
            rec_clear(&pat[ph]);                           /* this step: what it has so far, below */
        else                                               /* (stopped, this step never ended: the one before it) */
            pat[ph] = hist[(t == gstep ? t - keep_n : t) & (HIST_N - 1u)];
    }
    if (run && end == gstep) {                             /* and this step, so far */
        pstep_t *q = &pat[gstep & KM];
        q->pads |= rec.pads;
        if (rec.slice >= 0 || rec.act) {
            q->slice = rec.slice;
            q->brk = rec.brk;
            q->act = rec.act;
        }
    }
}
static void step_begin_len(void)
{
    float want = sps * ((gstep & 1u) ? 1.0f - swing : 1.0f + swing) + step_acc;
    step_len = (int32_t)want;
    step_acc = want - (float)step_len;
    if (step_len < 64)
        step_len = 64;
}
/* Which of the kit's sections this step plays. A fill starts at the step after FILL is pressed and runs to the bar
 * line; with FILL still down there it goes on, with the kit's other fill if it has two. A new SECTION waits for the
 * fill to end, so FILL and then OCT+ is a fill into the next groove. A kit with no fill has the ghost go all in.
 * The FILL page has the fill come by itself: in the last bar of EVERY so many, for the last SIZE of it, when the
 * pattern's dice allow it (CHANCE); and THEN the groove stays, or SECTION moves on as if OCT+ had been pressed. */
static void section_step(void)
{
    const pv_kit_t *k;
    int want, ev = ival(P_FEVERY);
    cur_kit = ival(P_KIT);
    k = &KT[cur_kit];
    if (af_run && (!run || (gstep & 7u) == 0u)) {          /* a fill that came by itself has reached the bar line */
        int then = ival(P_FTHEN), sc = ival(P_SECT);
        af_run = 0;
        if (run && then && k->nsec > 1) {
            if (then == 1) {
                sc = (sc + 1) % k->nsec;
            } else {
                int o = (int)dice_pick(dice_lane(rng_seed, 0x46494c4cu), 1u, gstep >> 3, (uint32_t)(k->nsec - 1));
                sc = o >= sc ? o + 1 : o;
            }
            pv_val[P_SECT] = (int16_t)sc;
        }
    }
    if (run && ev && !fill_on && !fill_run) {
        uint32_t bar = gstep >> 3;
        if (((bar + 1u) & ((1u << ev) - 1u)) == 0u && (gstep & 7u) == 8u - (2u << ival(P_FSIZE)) &&
            dice_hit(dice_lane(rng_seed, 0x46494c4cu), 0u, bar, (uint32_t)ival(P_FCHANCE) * 65536u / 100u))
            fill_req = af_run = 1;
    }
    if (fill_run && (!run || !k->nfill || (gstep & 7u) == 0u)) {
        if (run && k->nfill && fill_on)
            fill_i++;
        else
            fill_run = 0;
    }
    if (!fill_run && run && k->nfill && (fill_on || fill_req)) {
        fill_run = 1;
        fill_i = 0;
    }
    /* (fill_req too: a press of FILL between two steps holds the next one, as a kit with a fill plays its fill. Until
     * 3.5 a kit with no fill read FILL at the step alone, so a tap let go before the next eighth note was lost) */
    ghost_full = (uint8_t)((fill_on || fill_req || af_run) && !k->nfill);
    fill_req = 0;
    want = ival(P_SECT);
    if (!fill_run)
        cur_sect = want;
    if (cur_sect >= k->nsec)
        cur_sect = k->nsec - 1;
    cur_brk = fill_run ? k->fill[fill_i % k->nfill] : k->sec[cur_sect];
}
/* REVERSE: does the piece that this step is in play backwards? LENGTH's pieces, ODDS of them, as the dice say: the
 * same pieces each time round */
static int rev_odds(void)
{
    uint32_t w = 1u << (fint(FX_REVERSE, 0) & 3), s = run ? gstep : lfo_step;
    if (fint(FX_REVERSE, 2) >= 100)
        return 1;
    return dice_hit(dice_lane(rng_seed, 0x52455620u), w, (s / w) & 15u, rule_p(fpct(FX_REVERSE, 2)));
}
static void step_tick(void)
{
    PROF(11);
    rat_n = rat_k = 0;                                     /* a ratchet is its step's */
    ui_dice = 0;
    /* the step that ends goes into the record */
    if (run) {
        hist[gstep & (HIST_N - 1u)] = rec;
        if (kept && prec.slice >= 0) {                     /* a slice played over a kept pattern joins it; an effect */
            pstep_t *q = &pat[gstep & KM];                 /* pressed over it is heard and not kept */
            q->slice = prec.slice;
            q->brk = -1;
            q->act = 0;
        }
        gstep++;
        base_step = (base_step + 1) % loop_len;
        if (kept && ((keep_t - gstep) & KM) == KM)         /* KEEP's bars from their first step again: the rules too */
            RS = rs_keep;
        rs_hist[gstep & (HIST_N - 1u)] = RS;
    }
    lfo_step++;
    rec_clear(&rec);
    rec_clear(&prec);
    prec_any = 0;
    beat_off = run && (gstep & 1u) ? step_len : 0;
    trp_base = run && (gstep & trp_cycle()) ? trp_base + step_len : 0;
    step_pos = 0;
    step_begin_len();
    rev_now = (uint8_t)(fx_on[FX_REVERSE] && rev_odds());
    if ((gstep & trp_cycle()) == 0u)
        trp_j = trp_n;                                     /* a new cycle: TRIPLET starts it below, or nothing does */
    if (scene_due && (!run || (gstep & 7u) == 0u)) {       /* a scene on its way lands on the bar */
        const int16_t *v = scene_ptr;
        if (v)
            for (int i = 0; i < P_COUNT; i++)
                pv_val[i] = v[i];
        scene_due = 0;
        pv_ui.scene_gen++;
    }
    section_step();
    g_act = 0;
    if (run)
        ghost_step();
    if (carry_slice >= 0) {                                /* a key pressed just before the step belongs to it */
        rec.slice = prec.slice = carry_slice;
        prec_any = 1;
        carry_slice = -1;
    }
    if (g_cut_slice >= 0 && rec.slice < 0) {
        rec.slice = g_cut_slice;
        rec.brk = g_cut_brk;
    }
    if (rec.slice == g_cut_slice)
        rec.act = g_act;
    if (hold_heads && HD[cur].on && HD[cur].gt > 0.0f)     /* a tape that is held is left alone; with none, there is one to hold */
        return;
    if (roll_on)                                           /* a repeater keeps its own time */
        return;
    if (nheld) {                                           /* held keys take turns */
        int s;
        cyc = (cyc + 1) % nheld;
        s = held[cyc];
        trig_slice_at(cur_brk, s, 0.0f, held_amp[cyc], 1);
        rec.slice = prec.slice = (int8_t)s;
        rec.brk = -1;
        prec_any = 1;
        return;
    }
    if (!run)
        return;
    if (trp_on) {                                          /* TRIPLET: a cycle begins with its first; the rest come by the clock */
        if ((gstep & trp_cycle()) == 0u) {
            int g = fint(FX_TRIPLET, 1) % 3;
            trp_s[0] = (int8_t)(g_cut_slice >= 0 ? g_cut_slice : base_slice());
            for (int i = 1; i < 4; i++)
                trp_s[i] = (int8_t)(g_cut_slice >= 0 ? (g_cut_slice + i) & 15 : (loop_start + (base_step + i) % loop_len) & 15);
            trp_brk = (int8_t)(g_cut_slice >= 0 && g_cut_brk >= 0 ? g_cut_brk : cur_brk);
            trp_n = (uint8_t)(g == 1 ? 6 : 3);
            trp_sp = sps * (g == 0 ? 0.666667f : g == 1 ? 0.333333f : 1.333333f);
            trp_j = 0;
            trp_tick();
        }
        return;
    }
    if (half_on && HD[cur].on && HD[cur].gt > 0.0f) {      /* HALF: the tape is caught up at a window's start only */
        static const uint8_t W[3] = { 2, 4, 8 };
        if (gstep % W[fint(FX_HALF, 0) % 3] != 0u)
            return;
    }
    {
        int s = base_slice(), bi = cur_brk, who = 2, t = s, rule = rule_pick(), mine;
        float amp = 1.0f;
        if (rev_now && (fint(FX_REVERSE, 0) & 3)) {        /* REVERSE LENGTH: the piece's slices in the mirror's order */
            int w = 1 << (fint(FX_REVERSE, 0) & 3);
            t = s = (s & ~(w - 1)) | ((w - 1) - (s & (w - 1)));
        }
        if (rule >= 0) {                                   /* a rule decides, when it has something to say */
            t = rule_slice(rule, s, &bi, &who, &amp);
        } else {
            if (g_act & PA_REST)                           /* a kept pattern: what the rule made of the step then */
                t = -1;
            else
                rat_n = (uint8_t)PA_RAT(g_act);
        }
        mine = rule >= 0 && !rl_lock;                      /* a finger's or the ghost's: KEEP keeps what it plays */
        if (rule < 0)
            RS.fx = -1;
        if (t < 0) {                                       /* (nothing starts: what sounds runs on) */
            if (HD[cur].on)
                HD[cur].life = -1;
            ui_dice = PV_DICE_REST;
            if (mine) {
                rec.slice = -1;
                rec.brk = -1;
                rec.act = PA_REST;
            }
            return;
        }
        if (rule >= 0 && (t != s || bi != cur_brk || amp != 1.0f)) {
            trig_slice_at(bi, t, 0.0f, who ? human(amp) : amp, who);
            if (mine) {
                rec.slice = (int8_t)t;
                rec.brk = (int8_t)(bi != cur_brk ? bi : -1);
                rec.act = (uint8_t)((who + 1) << 4 | (amp != 1.0f ? PA_AMP : 0u));
            }
            ui_dice = PV_DICE_CUT;
            if (rule == FX_EUCLID)
                HD[cur].life = -1;                         /* (it sounds until the next hit) */
        } else if (g_cut_slice >= 0) {
            bi = g_cut_brk >= 0 ? g_cut_brk : cur_brk;
            t = g_cut_slice;
            who = PA_WHO(g_act) >= 0 ? PA_WHO(g_act) : 2;
            amp = PA_WHO(g_act) >= 0 ? g_amp : 1.0f;
            trig_slice_at(bi, t, 0.0f, who ? human(amp) : amp, who);
            if (PA_WHO(g_act) >= 0) {
                ui_dice = PV_DICE_CUT;
                HD[cur].life = -1;                         /* (a rule's: it sounds until the next thing starts) */
            }
        } else {
            t = fx_on[FX_SHUFFLE] ? shuffle_of(s) : s;
            if (t != s) {                                  /* SHUFFLE: another slice stands in, and KEEP keeps it */
                trig_slice_at(cur_brk, t, 0.0f, 1.0f, 2);
                rec.slice = (int8_t)t;
                rec.brk = -1;
            } else {
                trig_slice_at(cur_brk, s, 0.0f, 1.0f, 0);
            }
        }
        if (rat_n) {                                       /* LIFE: this step's slice again, by the clock */
            rat_s = (int8_t)t;
            rat_bi = (int8_t)bi;
            rat_k = 1;
            if (mine)
                rec.act = (uint8_t)((rec.act & ~7u) | rat_n);
        }
    }
}

/* ================================================================ the colours' memory ============================ */
/* drive, the two filters, crush, age */
static float dj1[2], dj2[2];
static svfc pfc;
static float pf1[2], pf2[2];
static int pf_mode;
static float pf_w;                        /* SWEEP BAND and NOTCH: how much of it, from the lightest touch on */
static float cr_ph, cr_hold[2], cr_inc, cr_q, cr_env, cr_dp;
static int cr_stick;
static float sw_ramp;                     /* SWEEP with a TIME: how far it has got by itself, 0..1 */
static float age1[2], hiss_env;
/* the comb */
#define CB_N 1280
static float cb_buf[2][CB_N];
static int cb_w;
static float cb_len[2], cb_fb, cb_in, cb_lp[2], cb_quiet;
/* the echo: a tape at a quarter of the sample rate, two taps (left, then right) */
#define EC_N 16384
static int16_t ec_buf[EC_N];
static int ec_w, ec_cnt;
static float ec_acc, ec_send, ec_t, ec_tgt, ec_r, ec_lp, ec_hp, ec_tone, ec_wob, ec_wph;
static float ec_a0, ec_a1, ec_b0, ec_b1;
static int ec_quiet = EC_N * 8;
/* the room: four delay lines that feed each other, at half the sample rate (pv_verb's own) */
#define VB_N 2048
#define VB_AP 512
static float vb_line[4][VB_N], vb_ap[2][VB_AP];
static int vb_w, vb_apw;
static int vb_len[4];
static float vb_fb[4], vb_damp, vb_lpz[4], vb_o0l, vb_o0r, vb_gate = 1.0f, vb_es;
static float vb_send[2][PV_MAXBLOCK], vb_wl[PV_MAXBLOCK], vb_wr[PV_MAXBLOCK];
static int vb_cur;
static int vb_glen, vb_hold, vb_refr;
static float vb_in_gain;
static int vb_quiet = 1 << 20;
/* the tape loop: 8 bits, mu-law, at the sample rate over tp_div */
#define TP_N 120000
static uint8_t tp_buf[TP_N];
static int16_t MU[256];
static int tp_state, tp_div = 2, tp_w, tp_fill, tp_len, tp_org, tp_cnt, tp_last = -1, tp_left;
static place_t tp_pos;
static float tp_acc, tp_lp, tp_level, tp_fade, tp_spd, tp_spd_was, tp_dub_acc, tp_dip = 1.0f;
static int tp_dub_n;
/* the loop is tied to the beat: its place at the start of beat tp_beat0 was tp_pos0, and it moves tp_per tape
 * samples a beat, so it can never drift from the break however long it runs or wherever the tempo goes */
static int32_t tp_beat0, tp_beats;
static float tp_pos0, tp_per, tp_inc;
/* the limiter */
static float lim_env;
/* the block */
static float BL[PV_MAXBLOCK], BRt[PV_MAXBLOCK];

static inline uint8_t mu_enc(int s)
{
    int sign = 0, exp = 7, mask = 0x4000;
    if (s < 0) {
        s = -s;
        sign = 0x80;
    }
    if (s > 32635)
        s = 32635;
    s += 0x84;
    while (!(s & mask) && exp > 0) {
        exp--;
        mask >>= 1;
    }
    return (uint8_t)~(sign | (exp << 4) | ((s >> (exp + 3)) & 0x0F));
}

static void fx_clear(void)                                 /* every tail and every filter's memory */
{
    memset(cb_buf, 0, sizeof cb_buf);
    memset(ec_buf, 0, sizeof ec_buf);
    memset(vb_line, 0, sizeof vb_line);
    memset(vb_ap, 0, sizeof vb_ap);
    memset(vb_send, 0, sizeof vb_send);
    memset(vb_wl, 0, sizeof vb_wl);
    memset(vb_wr, 0, sizeof vb_wr);
    dj1[0] = dj1[1] = dj2[0] = dj2[1] = pf1[0] = pf1[1] = pf2[0] = pf2[1] = 0.0f;
    cr_ph = cr_hold[0] = cr_hold[1] = cr_env = age1[0] = age1[1] = hiss_env = 0.0f;
    cr_stick = 0;
    cb_lp[0] = cb_lp[1] = cb_in = 0.0f;
    cb_w = 0;
    cb_quiet = 0.0f;
    ec_w = ec_cnt = 0;
    ec_acc = ec_send = ec_lp = ec_hp = ec_a0 = ec_a1 = ec_b0 = ec_b1 = ec_wph = 0.0f;
    ec_t = ec_tgt;
    ec_quiet = EC_N * 8;
    vb_w = vb_apw = 0;
    vb_lpz[0] = vb_lpz[1] = vb_lpz[2] = vb_lpz[3] = vb_o0l = vb_o0r = vb_es = 0.0f;
    vb_gate = 1.0f;
    vb_hold = vb_refr = 0;
    vb_quiet = 1 << 20;
    vb_in_gain = 0.0f;
    lim_env = 0.0f;
}

/* ================================================================ settings into numbers ========================== */
/* What moves in time reads the song: song0 is where the block begins, in steps, and dsong one sample's worth. */
static float song0, dsong;
static inline float ph_of(float steps) { float p = song0 / steps; return p - (float)(int)p; }
static const float EC_FRAC[5] = { 0.5f, 0.666667f, 1.0f, 1.5f, 2.0f };
static const float SCR_FRAC[8] = { 2.0f, 1.0f, 0.666667f, 0.5f, 0.333333f, 0.25f, 0.166667f, 0.125f };
static void apply(int n)
{
    float v, a, t;
    int i;
    tempo = clk_bpm > 0.0f ? clk_bpm : (float)ival(P_TEMPO);
    sps = SR * 30.0f / tempo;
    inv_sps = 1.0f / sps;
    ghost_amt = plain ? 0.0f : pct(P_GHOST);
    w_cuts = pct(P_CUTS);
    w_rolls = pct(P_ROLLS);
    w_warps = pct(P_WARPS);
    w_cols = pct(P_COLORS);
    gate_frac = pct(P_GATE);
    swing = pct(P_SWING) * 0.33f;
    age = pct(P_AGE);
    width = pct(P_WIDTH);
    loop_start = ival(P_START) - 1;
    loop_len = ival(P_LENGTH);
    snap = pct(P_SNAP);
    time_grain = ival(P_TIME);
    /* DRIVE: more level into a soft clip, the loudness kept; past 60 the wave folds over */
    a = pct(P_DRIVE);
    drive_g = f_exp2(a * 3.4f);
    drive_mk = f_exp2(-a * 2.05f) * 1.12f;
    drive_fold = a > 0.6f ? (a - 0.6f) * 2.5f : 0.0f;
    /* FILTER: one knob, low-pass to the left, high-pass to the right */
    v = bip(P_FILTER);
    if (v < -0.03f) {
        dj_mode = 1;
        svf_set(&djc, 18000.0f * f_exp2(v * 7.5f), 0.9f - 0.6f * v);
    } else if (v > 0.03f) {
        dj_mode = 2;
        svf_set(&djc, 20.0f * f_exp2(v * 8.2f), 0.9f + 0.6f * v);
    } else {
        dj_mode = 0;
    }
    age_lp = age > 0.005f ? f_coef(1.0f / (6.2832f * 19000.0f * f_exp2(-age * 2.1f))) : 1.0f;

    /* the effects' depths, eased (15 ms) */
    a = f_coef(0.015f / (float)n);
    for (i = 0; i < FX_COUNT; i++) {
        fx_xs[i] += ((fx_on[i] ? fx_x[i] : 0.0f) - fx_xs[i]) * a;
        if (!fx_on[i] && fx_xs[i] < 1e-4f)
            fx_xs[i] = 0.0f;
    }
    /* BEND: down or up, further under pressure; with a CYCLE, from the pitch to DEPTH again every bar, half, ... */
    {
        static const float CYC[5] = { 0.0f, 8.0f, 4.0f, 2.0f, 1.0f };
        float c = CYC[fint(FX_BEND, 2) % 5], u = c > 0.0f ? ph_of(c) : 1.0f;
        dive_tgt = fx_on[FX_BEND] ? f_exp2((float)fint(FX_BEND, 0) * (0.35f + 0.65f * fx_x[FX_BEND]) * u * (1.0f / 12.0f)) : 1.0f;
    }
    dive_c = f_coef(0.004f + fpct(FX_BEND, 1) * fpct(FX_BEND, 1) * 0.6f);
    /* STOP: the brake's time, shorter under pressure; the spin-up's */
    t = (0.04f + fpct(FX_STOP, 0) * fpct(FX_STOP, 0) * 1.4f) * (1.0f - 0.8f * fx_x[FX_STOP]);
    brake_rate = 1.0f / (t * SR);
    spin_rate = 1.0f / ((0.015f + fpct(FX_STOP, 1) * fpct(FX_STOP, 1) * 0.8f) * SR);
    stop_then = (uint8_t)(fint(FX_STOP, 2) % 3);
    /* SCRATCH: a push and a pull in RATE's time, REACH of a slice each way */
    i = fint(FX_SCRATCH, 0) + (int)(fx_x[FX_SCRATCH] * 2.99f);
    t = SCR_FRAC[i > 7 ? 7 : i];
    scr_inc = inv_sps / t;
    scr_fac = 1.5f * (0.15f + 0.85f * fpct(FX_SCRATCH, 1)) / t;
    scr_edge = fpct(FX_SCRATCH, 2) * 0.45f;
    /* STRETCH: the place moves on slower, down to not at all */
    if (fx_on[FX_STRETCH]) {
        float x = fx_xs[FX_STRETCH];
        strm = x > 0.96f ? 0.0f : 1.0f / (1.0f + (0.1f + fpct(FX_STRETCH, 0)) * 14.0f * (0.3f + 0.7f * x));
    } else {
        strm = 1.0f;
    }
    t = 0.018f + fpct(FX_STRETCH, 1) * 0.11f;              /* a grain: 18 to 128 ms */
    if ((time_grain || half_gr) && !fx_on[FX_STRETCH])
        t = time_grain ? 0.045f : 0.06f;
    grain_inc = 1.0f / (t * SR);
    grain_spray = fpct(FX_STRETCH, 2) * 1800.0f;
    /* SWEEP: from open to TARGET as the depth grows; with TIME, the depth grows by itself */
    {
        static const float T[6] = { 0.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f };
        float steps = T[fint(FX_SWEEP, 2) % 6];
        if (!fx_on[FX_SWEEP])
            sw_ramp = fx_xs[FX_SWEEP] < 0.002f ? 0.0f : sw_ramp;
        else if (steps > 0.0f && sw_ramp < 1.0f)
            sw_ramp += (float)n * inv_sps / steps;
        if (sw_ramp > 1.0f)
            sw_ramp = 1.0f;
        a = fx_xs[FX_SWEEP] * (steps > 0.0f ? sw_ramp : 1.0f);
    }
    if (a < 0.002f) {
        pf_mode = 0;
    } else {                                               /* TYPE: low-pass down, high-pass up, a band or a notch up */
        float q = 0.7f + fpct(FX_SWEEP, 1) * fpct(FX_SWEEP, 1) * 9.0f;
        pf_mode = 1 + (fint(FX_SWEEP, 0) & 3);
        pf_w = a > 0.25f ? 1.0f : a * 4.0f;
        if (pf_mode == 1)
            svf_set(&pfc, 18000.0f * f_exp2(-5.9f * a), q);
        else if (pf_mode == 2)
            svf_set(&pfc, 20.0f * f_exp2(6.2f * a), q);
        else
            svf_set(&pfc, 180.0f * f_exp2(5.0f * a), pf_mode == 3 ? 0.6f + q : 0.4f + q * 0.5f);
    }
    /* CRUSH */
    a = fx_xs[FX_CRUSH];
    cr_inc = 1.0f / (1.0f + a * (0.3f + 0.7f * a) * fpct(FX_CRUSH, 0) * 38.0f);
    cr_q = a > 0.002f ? f_exp2(11.0f - a * fpct(FX_CRUSH, 1) * 11.0f) : 0.0f;   /* steps a unit of its level: 2048 to 1 */
    cr_dp = a * fpct(FX_CRUSH, 2) * 14.0f * ISR / cr_inc;  /* DROPS: a break a held sample's chance; 14 a second at most */
    /* COMB */
    t = SR / (8.1757989f * f_exp2((float)fint(FX_COMB, 0) * (1.0f / 12.0f)));
    cb_len[0] = f_clamp(t, 8.0f, (float)CB_N - 4.0f);
    cb_len[1] = f_clamp(t * f_exp2(-fpct(FX_COMB, 2) * (0.35f / 12.0f)), 8.0f, (float)CB_N - 4.0f);
    cb_fb = 0.6f + 0.385f * fpct(FX_COMB, 1) * (0.5f + 0.5f * (fx_on[FX_COMB] ? fx_x[FX_COMB] : 1.0f));
    /* ECHO: the time between repeats, in quarter-rate samples; halved until both taps fit the tape. The tape it runs
     * on is as old as AGE says: that is its flutter */
    t = sps * EC_FRAC[fint(FX_ECHO, 0) % 5] * 0.25f;
    while (t * 2.0f > (float)EC_N - 80.0f)
        t *= 0.5f;
    ec_tgt = t;
    ec_r = fpct(FX_ECHO, 1) * (1.5f - 0.5f * fpct(FX_ECHO, 1)) * 0.9f;   /* REPEATS: one slap to nearly for ever */
    ec_tone = fbip(FX_ECHO, 2);
    ec_wob = f_clamp(0.1f + age, 0.0f, 1.0f) * 9.0f;
    /* VERB */
    a = 0.55f + 0.42f * fpct(FX_VERB, 0);
    {
        static const int16_t L[4] = { 1123, 1373, 1637, 1949 };
        float rt = 0.35f + fpct(FX_VERB, 0) * fpct(FX_VERB, 0) * 3.2f;
        for (i = 0; i < 4; i++) {
            vb_len[i] = (int)((float)L[i] * a);
            vb_fb[i] = f_exp2(-9.966f * (float)vb_len[i] / (rt * SR * 0.5f));
        }
    }
    vb_damp = 0.08f + 0.9f * (1.0f - fpct(FX_VERB, 1)) * (1.0f - fpct(FX_VERB, 1));
    {
        static const float GL[4] = { 0.0f, 1.0f, 0.5f, 0.25f };
        vb_glen = (int)(sps * GL[fint(FX_VERB, 2) & 3] * 0.5f);   /* GATED: in the room's pairs of samples */
    }
    /* the tape loop */
    tp_level = pct(P_TLEVEL) * pct(P_TLEVEL) * 1.5f;
    tp_fade = pct(P_TFADE);
    {
        static const float S[4] = { 0.5f, 1.0f, 2.0f, -1.0f };
        tp_spd = S[ival(P_TSPEED)];
    }
}

/* ================================================================ the part locks ================================= */
/* A key locked part of the way (K4 between its ends) has its effect on for two, four or six of the eight beats of a
 * two-bar phrase. The dice (db_dice.h) rank the phrase's beats for the key, each key its own way, and the lock says
 * how many from the top are on: more lock adds beats to the ones already there, less takes the same ones away. A
 * ranking is held for PV_LOCK_HOLD phrases at least, so what the dice did is heard again before it changes, and then
 * for as long as DRIFT leaves it (dice_part). They are the pattern's dice: PLAY rolls them, unless PATTERN names them,
 * and RESET starts the same ones from the top. KEEP holds
 * the two bars it took, the part locks' beats among them. Stopped, the beats are counted on the clock that never
 * stops, so a part lock still comes and goes under a slice played by hand. */
static uint32_t lock_step(void)                            /* the step whose beat the part locks go by */
{
    uint32_t s = run ? gstep : lfo_step;
    if (s == 0xFFFFFFFFu)                                  /* PLAY, before its first step: that step */
        s = 0;
    if (run && kept)                                       /* the step of the kept two bars that this one repeats */
        s = keep_t - ((keep_t - s) & KM);
    return s;
}
static uint32_t lock_pattern(uint32_t seed, int k, int level, uint32_t var)   /* bit b: on for beat b of the phrase */
{
    uint32_t lane = dice_lane(seed, 0x4C4F434Bu + (uint32_t)k), m = 0, b;
    uint32_t n = dice_count(PV_LOCK_BEATS, (uint32_t)level * (65536u / PV_LOCK_ON));
    for (b = 0; b < PV_LOCK_BEATS; b++)
        m |= (uint32_t)(dice_rank(lane, var, b, PV_LOCK_BEATS) < n) << b;
    return m;
}
static uint32_t lk_var[PV_NKEYS], lk_seed[PV_NKEYS];       /* what key k's pattern was worked out from, and the pattern: */
static uint8_t lk_lv[PV_NKEYS], lk_mask[PV_NKEYS];         /* the dice are asked once a ranking, not once a block */
static int lock_now(int k)                                 /* is key k's lock holding its effect on, this block? */
{
    int level = pv_lock_get(pv_val, k);
    uint32_t beat, var;
    if (level <= 0 || level >= PV_LOCK_ON)
        return level > 0;
    beat = lock_step() >> 1;
    var = (run && kept && lock_step() < dp_at ? lkvp : lkv)[k];
    if (lk_lv[k] != level || lk_var[k] != var || lk_seed[k] != rng_seed) {
        lk_lv[k] = (uint8_t)level;
        lk_var[k] = var;
        lk_seed[k] = rng_seed;
        lk_mask[k] = (uint8_t)lock_pattern(rng_seed, k, level, var);
    }
    return (lk_mask[k] >> (beat % PV_LOCK_BEATS)) & 1;
}
int pv_lock_beats(int key, int *beat)
{
    int level = pv_lock_get(pv_val, key);
    uint32_t b = lock_step() >> 1;
    if (beat)
        *beat = (int)(b % PV_LOCK_BEATS);
    if (level <= 0 || level >= PV_LOCK_ON)
        return 0;
    return (int)lock_pattern(rng_seed, key, level, lkv[key]);
}

/* ================================================================ the keys ======================================== */
/* Who holds each key down and how deep, then each effect from the keys that hold it: on when any is, as deep as the
 * deepest, with the settings of the key that counts most (a finger's before a lock's before the ghost's; of two
 * fingers, the later). A key that only holds an effect still gives it its settings: tails ring on as the key says. */
static void to_grains(void)                                /* the slice that sounds goes on as grains, from where it is */
{
    head_t *h = &HD[cur];
    if (h->on && !h->grain) {
        h->grain = 1;
        h->gph = 0.0f;
        h->gp[0] = h->gp[1] = h->pos;
    }
}
static void keys_update(void)
{
    uint16_t on = 0, gh = 0;
    int k, e, mode = -1, time_was = hold_heads, was_roll = roll_on, was_mode = rp_mode, was_trp = trp_on, was_half = half_on;
    int was_gr = half_gr;
    uint8_t was[FX_COUNT];
    uint32_t best[FX_COUNT];
    int8_t drv[FX_COUNT];
    for (e = 0; e < FX_COUNT; e++) {
        was[e] = fx_on[e];
        fx_on[e] = 0;
        fx_x[e] = 0.0f;
        best[e] = 0;
        drv[e] = -1;
    }
    for (k = 0; k < PV_NKEYS; k++) {
        int fx = fx_of(pv_val[P_KEY(k)]);
        const pv_fxinfo_t *f = &pv_fx[fx];
        float x, x0 = (float)f->x0 * 0.01f;
        uint32_t rank;
        if (fx != key_fx[k]) {                             /* another effect on the key: the ghost lets go of it */
            key_fx[k] = (uint8_t)fx;
            key_gh[k] = 0;
            g_left[k] = 0;
        }
        key_lock[k] = (uint8_t)lock_now(k);
        if (key_held[k]) {
            uint8_t pr = pv_press[k];
            if (pr == PV_NOPRESS || k >= PV_PRESS_KEYS) {
                x = x0;
            } else {
                x = (float)(pr > 127 ? 127 : pr) * (1.0f / 127.0f);
                if (f->floor)
                    x = 0.25f + 0.75f * x;                 /* held at all is already something */
            }
            key_on[k] = 1;
            rank = 0x80000000u | (key_seq[k] & 0x0FFFFFFFu);
        } else if (key_lock[k]) {
            x = x0;
            key_on[k] = 1;
            rank = 0x40000000u | (key_seq[k] & 0x0FFFFFFFu);
        } else if (key_gh[k]) {
            x = key_ghx[k];
            key_on[k] = 1;
            rank = 0x20000000u;
        } else {
            x = 0.0f;
            key_on[k] = 0;
            rank = 1u;
        }
        if (key_gh[k] && key_ghx[k] > x)
            x = key_ghx[k];
        if (key_on[k]) {
            on |= (uint16_t)(1u << k);
            fx_on[fx] = 1;
            if (x > fx_x[fx])
                fx_x[fx] = x;
            if (key_held[k] || key_gh[k]) {                /* what a lock keeps: the momentary presses */
                uint8_t q = (uint8_t)(x * 255.0f);
                rec.pads |= (uint16_t)(1u << k);
                if (q > rec.x[k])
                    rec.x[k] = q;
                if (key_held[k]) {
                    prec.pads |= (uint16_t)(1u << k);
                    if (q > prec.x[k])
                        prec.x[k] = q;
                    prec_any = 1;
                }
            }
        }
        if (key_gh[k])
            gh |= (uint16_t)(1u << k);
        if (rank > best[fx]) {
            best[fx] = rank;
            drv[fx] = (int8_t)k;
        }
    }
    for (e = 0; e < FX_COUNT; e++)
        if (drv[e] >= 0)
            for (k = 0; k < 3; k++)
                fx_p[e][k] = (int16_t)in_range(&pv_fxp[e][k], pv_val[P_KEYP(drv[e], k)]);
    /* edges */
    if (fx_on[FX_STRETCH] && !was[FX_STRETCH]) {
        to_grains();
        HD[cur].life = -1;
    }
    if (fx_on[FX_SCRATCH] && !was[FX_SCRATCH]) {
        scr_ph = 0.0f;
        HD[cur].life = -1;
    }
    if ((fx_on[FX_STOP] && !was[FX_STOP]) || (fx_on[FX_HALF] && !was[FX_HALF]))
        HD[cur].life = -1;
    hold_heads = (uint8_t)(fx_on[FX_STOP] || fx_on[FX_SCRATCH] || fx_on[FX_STRETCH]);
    half_on = (uint8_t)(fx_on[FX_HALF] && !hold_heads);
    half_gr = (uint8_t)(half_on && fint(FX_HALF, 2));      /* PITCH GRAIN: the slice that sounds goes on as grains */
    if (half_gr && !was_gr)
        to_grains();
    /* the repeaters: the one whose key counts most */
    if (fx_on[FX_ROLL])
        mode = FX_ROLL;
    if (fx_on[FX_BOUNCE] && (mode < 0 || best[FX_BOUNCE] > best[mode]))
        mode = FX_BOUNCE;
    if (fx_on[FX_BUILD] && (mode < 0 || best[FX_BUILD] > best[mode]))
        mode = FX_BUILD;
    roll_on = (uint8_t)(mode >= 0 && !hold_heads);
    if (roll_on && (!was_roll || mode != was_mode))
        rp_begin(mode);
    if (!roll_on)
        bld_u = 0.0f;
    trp_on = (uint8_t)(fx_on[FX_TRIPLET] && !hold_heads && !roll_on);
    if (trp_on && !was_trp)
        trp_j = trp_n;                                     /* from the next cycle on */
    /* something that held the tape let go: back to the break (REVERSE too: its edge is in pv_begin) */
    if ((time_was && !hold_heads) || (was_roll && !roll_on && !hold_heads) || (was_trp && !trp_on && !hold_heads && !roll_on) ||
        (was_half && !half_on && !hold_heads && !roll_on)) {
        if (roll_on)
            rp_tick();
        else if (nheld)
            trig_slice_at(cur_brk, held[cyc < nheld ? cyc : 0], 0.0f, held_amp[cyc < nheld ? cyc : 0], 1);
        else
            resync();
    }
    pv_ui.pads_on = on;
    pv_ui.pads_ghost = gh;
}

/* ================================================================ events ========================================= */
enum { EV_PLAY, EV_KEY, EV_PAD, EV_KEEP, EV_FILL, EV_TAPE, EV_WIPE, EV_RESET, EV_KEEPN, EV_PLAIN, EV_BAR };
#define EVQ 64u
/* Two writers, a queue each, so neither waits for the other and there is no lock: [0] the main loop's, [1] the hands'
 * (pv_hand_*: the keys, read in a timer interrupt). The one reader, events() at the start of a block, takes both. */
static volatile uint32_t evq[2][EVQ];
static volatile uint32_t ev_w[2], ev_r[2];
static void ev_put(int q, uint32_t type, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t w = ev_w[q], nx = (w + 1u) & (EVQ - 1u);
    if (nx == ev_r[q])
        return;                                            /* full: the newest is dropped */
    evq[q][w] = type << 24 | (a & 255u) << 16 | (b & 255u) << 8 | (c & 255u);
    ev_w[q] = nx;
}
void pv_ev_play(int on) { ev_put(0, EV_PLAY, (uint32_t)on, 0, 0); }
void pv_ev_key(int slice, int down, int vel) { ev_put(0, EV_KEY, (uint32_t)slice, (uint32_t)down, (uint32_t)vel); }
void pv_ev_pad(int key, int down) { ev_put(0, EV_PAD, (uint32_t)key, (uint32_t)down, 0); }
void pv_ev_keep(void) { ev_put(0, EV_KEEP, 0, 0, 0); }
void pv_ev_fill(int on) { ev_put(0, EV_FILL, (uint32_t)on, 0, 0); }
void pv_ev_tape(void) { ev_put(0, EV_TAPE, 0, 0, 0); }
void pv_ev_wipe(void) { ev_put(0, EV_WIPE, 0, 0, 0); }
void pv_ev_keep_bars(int i) { ev_put(0, EV_KEEPN, (uint32_t)i, 0, 0); }
void pv_ev_plain(int on) { ev_put(0, EV_PLAIN, (uint32_t)on, 0, 0); }
void pv_ev_bar(void) { ev_put(0, EV_BAR, 0, 0, 0); }
void pv_input(const float *in, float gain) { in_bus = in; in_g = gain; }
void pv_clock(float bpm) { clk_bpm = bpm >= 30.0f && bpm <= 330.0f ? bpm : 0.0f; }
void pv_hand_key(int slice, int down, int vel) { ev_put(1, EV_KEY, (uint32_t)slice, (uint32_t)down, (uint32_t)vel); }
void pv_hand_pad(int key, int down) { ev_put(1, EV_PAD, (uint32_t)key, (uint32_t)down, 0); }
void pv_ev_scene(const int16_t *v, int now)
{
    scene_ptr = v;
    if (now) {
        for (int i = 0; i < P_COUNT; i++)
            pv_val[i] = v[i];
        scene_due = 0;
        pv_ui.scene_gen++;
    } else {
        scene_due = 1;
    }
}
int pv_scene_pending(void) { return scene_due != 0; }
void pv_ev_reset(const int16_t *v)
{
    scene_ptr = v;
    ev_put(0, EV_RESET, 0, 0, 0);
}
void pv_seed(uint32_t s) { seed_rolled = rng = rng_seed = s ? s : 1u; }
uint32_t pv_pattern_seed(int n) { return dice_lane(0x50415454u, (uint32_t)n); }

static void lib_clear(void);
static void ghost_clear(void)
{
    memset(key_gh, 0, sizeof key_gh);
    memset(g_left, 0, sizeof g_left);
    memset(g_rest, 0, sizeof g_rest);
    g_cut_slice = g_cut_brk = -1;
    g_cut_left = 0;
    g_side = 0;
}
static void tape_wipe(void)
{
    tp_state = PV_TAPE_EMPTY;
    tp_fill = 0;
    tp_cnt = 0;
    tp_acc = 0.0f;
}
static void do_reset(void)
{
    const int16_t *v = scene_ptr;
    int i;
    if (v)
        for (i = 0; i < P_COUNT; i++)
            pv_val[i] = v[i];
    scene_due = 0;
    pv_ui.scene_gen++;
    memset(fx_on, 0, sizeof fx_on);                        /* a key still held comes on again, as a new press */
    memset(key_on, 0, sizeof key_on);
    kept = 0;
    plain = 0;
    fill_on = fill_req = fill_run = fill_i = ghost_full = af_run = 0;
    ghost_clear();
    rng = rng_seed;
    nz = 0x9e3779b9u;
    for (i = 0; i < FX_COUNT; i++)
        fx_xs[i] = fx_x[i] = 0.0f;
    for (i = 0; i < PV_NKEYS; i++) {                       /* the keys and their settings as the scene has them */
        int fx = fx_of(pv_val[P_KEY(i)]);
        key_fx[i] = (uint8_t)fx;
        key_ghx[i] = 0.0f;
        for (int k = 0; k < 3; k++)
            fx_p[fx][k] = (int16_t)in_range(&pv_fxp[fx][k], pv_val[P_KEYP(i, k)]);
    }
    hold_heads = roll_on = rev_was = rev_now = trp_on = half_on = half_gr = stop_up = 0;
    rules_clear();
    trp_j = trp_n = 3;
    halfm = hk = 1.0f;
    stop_bk = 0.0f;
    bld_u = 0.0f;
    sw_ramp = 0.0f;
    divem = dive_tgt = 1.0f;
    stopm = 1.0f;
    sgn = 1.0f;
    strm = 1.0f;
    scr_g = 1.0f;
    scr_ph = 0.0f;
    gate_e = 1.0f;
    wow_ph1 = wow_ph2 = 0.0f;
    for (i = 0; i < NHEAD; i++)
        HD[i].on = 0;
    cur = 0;                                               /* the heads take turns from the first again: they are summed in order */
    ui_slice = -1;
    apply(blk_n);                                          /* the scene's numbers, before the tails are cleared to them */
    fx_clear();
    lib_clear();
    for (i = 0; i < (int)HIST_N; i++)
        rec_clear(&hist[i]);
    for (i = 0; i < (int)KEEP_MAX; i++)
        rec_clear(&pat[i]);
    rec_clear(&rec);
    rec_clear(&prec);
    prec_any = 0;
    carry_slice = -1;
    step_acc = 0.0f;
    step_pos = step_len = 0;
    beat_off = 0;
    if (run) {                                             /* the break starts its bar again, and the tape loop with it */
        base_step = -1;
        gstep = lfo_step = 0xFFFFFFFFu;
        tp_beat0 = 0;
        tp_pos0 = 0.0f;
    }
}
static void tape_tap(void)
{
    if (tp_state == PV_TAPE_EMPTY)
        tp_state = PV_TAPE_WAIT;                           /* taken as soon as the bars are all there */
    else if (tp_state == PV_TAPE_WAIT)
        tp_state = PV_TAPE_EMPTY;
    else if (tp_state == PV_TAPE_PLAY) {
        tp_state = PV_TAPE_ADD;
        tp_left = tp_len;
        tp_last = -1;
        tp_dub_acc = 0.0f;
        tp_dub_n = 0;
    } else {
        tp_state = PV_TAPE_PLAY;
    }
}
static void events(void)
{
    int q = 1;                                             /* (the hands' first) */
    for (;;) {
        uint32_t e, type, a, b, c;
        int i;
        if (ev_r[q] == ev_w[q]) {
            if (q == 0)
                break;
            q = 0;
            continue;
        }
        e = evq[q][ev_r[q]];
        type = e >> 24;
        a = (e >> 16) & 255u;
        b = (e >> 8) & 255u;
        c = e & 255u;
        ev_r[q] = (ev_r[q] + 1u) & (EVQ - 1u);
        switch (type) {
        case EV_PLAY:
            if (a && !run) {
                run = 1;
                base_step = -1;
                gstep = lfo_step = 0xFFFFFFFFu;             /* the first tick makes them 0 */
                step_pos = step_len = 0;
                step_acc = 0.0f;
                beat_off = 0;
                ghost_clear();
                rules_clear();
                rng = rng_seed;
                tp_beat0 = 0;                              /* the loop starts again with the break */
                tp_pos0 = 0.0f;
            } else if (!a && run) {
                run = 0;
                ghost_clear();
                for (i = 0; i < NHEAD; i++)
                    if (HD[i].on) {
                        HD[i].gt = 0.0f;
                        HD[i].gstep = -1.0f / 256.0f;
                    }
            }
            break;
        case EV_KEY:
            if (a >= PV_NSL)
                break;
            for (i = 0; i < nheld; i++)                    /* out of the list, wherever it was */
                if (held[i] == a) {
                    for (; i + 1 < nheld; i++) {
                        held[i] = held[i + 1];
                        held_amp[i] = held_amp[i + 1];
                    }
                    nheld--;
                    break;
                }
            if (b) {
                float amp = 0.45f + 0.75f * (float)(c > 127u ? 127u : c) * (1.0f / 127.0f);
                if (nheld < PV_NSL) {
                    held[nheld] = (uint8_t)a;
                    held_amp[nheld] = amp;
                    cyc = nheld++;
                }
                if (roll_on) {                             /* a key under a repeater: it takes that slice */
                    roll_brk = cur_brk;
                    roll_slice = (int)a;
                    roll_start = sl_start(&BR[cur_brk], (int)a);
                    roll_k = 0;
                    rp_tick();
                } else {
                    if (hold_heads)
                        HD[cur].life = -1;
                    trig_slice_at(cur_brk, (int)a, 0.0f, amp, 1);
                    if (hold_heads)
                        HD[cur].life = -1;
                }
                if (run && step_len > 0 && step_pos * 10 > step_len * 7)
                    carry_slice = (int8_t)a;               /* late in the step: it is the next one's */
                else {
                    rec.slice = prec.slice = (int8_t)a;
                    rec.brk = -1;
                    prec_any = 1;
                }
            } else if (!nheld && !roll_on && !hold_heads) {
                resync();
            }
            break;
        case EV_PAD:
            if (a < PV_NKEYS) {
                key_held[a] = (uint8_t)b;
                if (b)
                    key_seq[a] = ++key_n;
            }
            break;
        case EV_KEEP:
            keep_at = gstep;
            if (!kept)
                keep_take(gstep);
            kept ^= 1u;
            if (!kept)
                ghost_clear();
            break;
        case EV_KEEPN:                                     /* KEEP so many bars: those up to SEQ's press, and on */
            keep_n = a >= 2u ? 64u : a == 1u ? 32u : 16u;
            keep_take(run && gstep - keep_at < 8u ? keep_at : gstep);
            kept = 1;
            plain = 0;
            break;
        case EV_PLAIN:                                     /* the bare break: the ghost quiet, KEEP let go */
            plain = (uint8_t)(a != 0u);
            if (plain) {
                kept = 0;
                ghost_clear();
            }
            break;
        case EV_BAR:                                       /* a MIDI clock's bar line: the steps are pulled towards it */
            if (run && step_len > 0) {
                float at = (float)(gstep & 7u) + (float)step_pos / (float)step_len, off = at < 4.0f ? at : at - 8.0f;
                if (off > -3.0f && off < 3.0f)             /* ahead: the next step a little longer; behind, shorter */
                    step_acc += f_clamp(off * 0.3f, -0.08f, 0.08f) * sps;
            }
            break;
        case EV_FILL:
            fill_on = (uint8_t)a;
            if (a)
                fill_req = 1;                              /* a tap between two steps still gets its fill */
            break;
        case EV_TAPE:
            tape_tap();
            break;
        case EV_WIPE:
            tape_wipe();
            break;
        case EV_RESET:
            do_reset();
            break;
        default:
            break;
        }
    }
}

/* ================================================================ the block: heads =============================== */
static void heads(float *l, float *r, int i0, int m)
{
    for (int k = 0; k < NHEAD; k++) {
        head_t *h = &HD[k];
        float rs, as, g, gt, gs, amp, bz;
        float tg, tz, te, tn1, tn2, ac, ae, q00, q01, q10, q11, q20, q21;
        const float(*tf)[5];
        uint32_t seed;
        pan_t p, pt;
        int32_t len;
        place_t pos;
        int i;
        if (!h->on)
            continue;
        len = h->len;
        rs = h->rs;
        as = h->as;
        g = h->g;
        gt = h->gt;
        gs = h->gstep;
        amp = h->amp * (1.0f / 32768.0f);
        p = h->pan;
        pt = h->pant;
        bz = h->bz;
        pos = h->pos;
        /* the cut where it is heard now: 0.46 of the section's rate, moved by the speed it is read at */
        tg = rs > 0.001f && 0.46f * rs * SR < 15000.0f ? h->tg : 0.0f;
        ac = tg > 0.0f ? 1.0f - f_exp2(-4.1700f * rs) : 0.0f;   /* one pole at the cut (1 - e^(-2 pi 0.46 rs)) ... */
        ae = tg > 0.0f ? 1.0f - f_exp2(-2.0850f * rs) : 0.0f;   /* ... and at half of it */
        tf = (const float(*)[5])TOPF[(h->b->flags >> PV_TOP_SHIFT) & 3u];
        tz = h->tz;
        te = h->te;
        tn1 = h->tn1;
        tn2 = h->tn2;
        q00 = h->tq[0][0];
        q01 = h->tq[0][1];
        q10 = h->tq[1][0];
        q11 = h->tq[1][1];
        q20 = h->tq[2][0];
        q21 = h->tq[2][1];
        seed = h->tseed;
        for (i = i0; i < i0 + m; i++) {
            float s, tm = TM[i];
            if (!h->grain) {
                s = hd_read(h, pos);
            } else {                                       /* two grains half a window apart: their windows add to 1 */
                float ph = h->gph, ph1 = ph + 0.5f, w0, w1, d = rs * tm;
                if (ph1 >= 1.0f)
                    ph1 -= 1.0f;
                w0 = fsin(ph * 0.5f);
                w1 = fsin(ph1 * 0.5f);
                s = w0 * w0 * hd_read(h, h->gp[0]) + w1 * w1 * hd_read(h, h->gp[1]);
                pl_move(&h->gp[0], d, len);
                pl_move(&h->gp[1], d, len);
                ph += grain_inc;
                if (ph >= 1.0f) {                          /* a grain ends where its window is 0: it starts again at the place */
                    ph -= 1.0f;
                    h->gp[0] = pos;
                    if (grain_spray > 0.0f)
                        pl_move(&h->gp[0], noise() * grain_spray, len);
                } else if (ph >= 0.5f && ph - grain_inc < 0.5f) {
                    h->gp[1] = pos;
                    if (grain_spray > 0.0f)
                        pl_move(&h->gp[1], noise() * grain_spray, len);
                }
                h->gph = ph;
            }
            pl_move(&pos, as * tm, len);
            if (tg > 0.0f) {                               /* the top over the cut */
                float v, nz, y;
                if (tz > 1e29f)
                    tz = s;
                tz += ae * (s - tz);
                v = s - tz;
                v = v < 0.0f ? -v : v;
                te += (v > te ? top_att : top_rel) * (v - te);
                seed = seed * 1664525u + 1013904223u;
                nz = (float)(int32_t)seed * 8.0659e-10f;   /* -1.73..1.73: one of power */
                tn1 += ac * (nz - tn1);
                nz -= tn1;
                tn2 += ac * (nz - tn2);
                nz -= tn2;
                y = tf[0][0] * nz + q00;
                q00 = tf[0][1] * nz - tf[0][3] * y + q01;
                q01 = tf[0][2] * nz - tf[0][4] * y;
                nz = y;
                y = tf[1][0] * nz + q10;
                q10 = tf[1][1] * nz - tf[1][3] * y + q11;
                q11 = tf[1][2] * nz - tf[1][4] * y;
                nz = y;
                y = tf[2][0] * nz + q20;
                q20 = tf[2][1] * nz - tf[2][3] * y + q21;
                q21 = tf[2][2] * nz - tf[2][4] * y;
                s += tg * te * y;
            }
            if (h->lpc < 1.0f) {
                h->lpz += h->lpc * (s - h->lpz);
                s = h->lpz;
            }
            if (g != gt) {
                g += gs;
                if (g >= 1.0f)
                    g = 1.0f;
                if (g <= 0.0f) {
                    g = 0.0f;
                    if (gt <= 0.0f) {
                        h->on = 0;
                        break;
                    }
                }
            }
            s *= g * amp * GE[i];
            p.top += (pt.top - p.top) * 0.006f;            /* a slice that carried on: its pan glides over (4 ms) */
            p.body += (pt.body - p.body) * 0.006f;
            bz += SPLIT * (s - bz);
            {
                float d = p.body * bz + p.top * (s - bz);
                l[i] += s - d;
                r[i] += s + d;
            }
            if (h->life > 0 && --h->life == 0) {
                gt = 0.0f;
                gs = -1.0f / 128.0f;
            }
        }
        h->pos = pos;
        h->pan.top = p.top - pt.top < 0.001f && pt.top - p.top < 0.001f ? pt.top : p.top;
        h->pan.body = p.body - pt.body < 0.001f && pt.body - p.body < 0.001f ? pt.body : p.body;
        h->bz = bz;
        h->tz = tz < 1e29f ? rest(tz) : tz;
        h->te = rest(te);
        h->tn1 = rest(tn1);
        h->tn2 = rest(tn2);
        h->tq[0][0] = rest(q00);
        h->tq[0][1] = rest(q01);
        h->tq[1][0] = rest(q10);
        h->tq[1][1] = rest(q11);
        h->tq[2][0] = rest(q20);
        h->tq[2][1] = rest(q21);
        h->tseed = seed;
        h->g = g;
        h->gt = gt;
        h->gstep = gs;
    }
}

/* the time and the level of every sample of a stretch of the block */
static void time_fill(int i0, int m)
{
    static const float HALF_SP[4] = { 0.5f, 0.666667f, 0.75f, 0.25f };
    float wow = 1.0f, gl = (float)step_len * gate_frac, ga = f_coef(0.0004f), gr = f_coef(0.004f);
    int stop = fx_on[FX_STOP], scr = fx_on[FX_SCRATCH], rev = rev_now;
    float half_t = half_on ? HALF_SP[fint(FX_HALF, 1) & 3] : 1.0f;
    float sw = rev_now ? fpct(FX_REVERSE, 1) : 0.0f, sw_w = (float)(1 << (fint(FX_REVERSE, 0) & 3)), sw_at = 0.0f;
    if (sw > 0.0f)                                         /* SWELL: how far into its piece this step is */
        sw_at = (float)((run ? gstep : lfo_step) % (uint32_t)sw_w);
    int gate_on = gate_frac < 0.995f && run && !hold_heads;
    if (age > 0.005f) {
        wow_ph1 += 0.55f * ISR * (float)m;
        wow_ph2 += 6.1f * ISR * (float)m;
        wow_ph1 -= (float)(int)wow_ph1;
        wow_ph2 -= (float)(int)wow_ph2;
        wow = 1.0f + age * (0.0045f * fsin(wow_ph1) + 0.0016f * fsin(wow_ph2));
    }
    for (int i = i0; i < i0 + m; i++) {
        float st, tgt, lvl = 1.0f;
        float dv_was = divem;
        divem += (dive_tgt - divem) * dive_c;
        if (divem == dv_was)                               /* (a slow GLIDE stalls in floats up to 3 cents short of */
            divem = dive_tgt;                              /* where it goes, and the tape would stay off: it is there) */
        if (stop) {
            if (stop_up) {                                 /* THEN AGAIN: back up to speed, and the brake again */
                stopm += spin_rate;
                if (stopm >= 1.0f) {
                    stopm = 1.0f;
                    stop_up = 0;
                }
                st = stopm;
            } else if (stopm <= 0.0f && stop_then == 1) {  /* THEN REWIND: spun back, faster and faster */
                stop_bk += brake_rate * 0.7f;
                if (stop_bk > 1.6f)
                    stop_bk = 1.6f;
                st = -stop_bk * stop_bk;
            } else {
                stopm -= brake_rate;
                if (stopm < 0.0f) {
                    stopm = 0.0f;
                    stop_up = (uint8_t)(stop_then == 2);
                }
                st = stopm * stopm;
            }
        } else {
            stopm += spin_rate;
            if (stopm > 1.0f)
                stopm = 1.0f;
            st = stopm;
            stop_bk = 0.0f;
            stop_up = 0;
        }
        if (st < 0.125f && st > -0.125f)
            lvl = (st < 0.0f ? -st : st) * 8.0f;           /* a tape nearly still is nearly silent */
        if (sw > 0.0f && step_len > 0) {                   /* SWELL: the backwards piece fades in */
            float u = (sw_at + (float)(step_pos + (i - i0)) / (float)step_len) / sw_w;
            if (u > 1.0f)
                u = 1.0f;
            lvl *= 1.0f - sw + sw * u * u;
        }
        if (scr) {
            float ph = scr_ph, half;
            tgt = ph < 0.5f ? scr_fac : -scr_fac;
            half = ph < 0.5f ? ph * 2.0f : ph * 2.0f - 1.0f;
            scr_g += ((half < scr_edge ? 0.0f : 1.0f) - scr_g) * 0.03f;
            lvl *= scr_g;
            ph += scr_inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            scr_ph = ph;
        } else {
            tgt = rev ? -1.0f : 1.0f;
            scr_g = 1.0f;
        }
        sgn += (tgt - sgn) * 0.02f;
        halfm += (half_t - halfm) * 0.02f;
        TM[i] = sgn * divem * st * wow * (half_gr ? 1.0f : halfm);
        if (gate_on) {
            float open = (float)(step_pos + (i - i0)) < gl ? 1.0f : 0.0f;
            gate_e += (open - gate_e) * (open > gate_e ? ga : gr);
        } else {
            gate_e += (1.0f - gate_e) * ga;
        }
        GE[i] = gate_e * lvl;
    }
    hk = half_gr ? halfm : 1.0f;                           /* (GRAIN: the place moves on at HALF's speed, the pitch stays) */
}

/* ================================================================ the block ====================================== */
void pv_begin(int n)
{
    int pn = ival(P_PATTERN);
    rng_seed = pn ? pv_pattern_seed(pn) : seed_rolled;     /* the dice: the pattern the scene names, or what PLAY rolled */
    blk_n = n < 1 ? 1 : n > PV_MAXBLOCK ? PV_MAXBLOCK : n;
    vb_cur ^= 1;
    events();
    apply(blk_n);
    {                                                      /* REVERSE let go: back to the break */
        uint8_t was = rev_was;
        keys_update();
        rev_was = fx_on[FX_REVERSE];
        rev_now = (uint8_t)(rev_was && rev_odds());
        if (was && !rev_was && !hold_heads && !roll_on && !nheld)
            resync();
    }
    for (int k = 0; k < NHEAD; k++)
        if (HD[k].on)
            head_speeds(&HD[k]);
}

/* ================================================================ the library's colours ========================== */
/* Each runs only while its effect is on (or its fade is not over) and clears its memory otherwise. What moves in time
 * reads the song: song0 is where the block begins, in steps, and dsong one sample's worth. */
static inline float wet_of(float a) { return a > 0.25f ? 1.0f : a * 4.0f; }   /* all of it from the lightest touch on */

/* KILL: the lows, the mids, everything or the highs, out and back in FADE's time; FLICK: out for the first half of
 * every quarter, eighth or sixteenth and back for the second */
static float kl_a, kl1[2], kl2[2];
static void c_kill(float *l, float *r, int n)
{
    static const float FL[4] = { 0.0f, 2.0f, 1.0f, 0.5f };
    float tgt = fx_on[FX_KILL] ? 1.0f : 0.0f, fl = FL[fint(FX_KILL, 2) & 3], c, a = kl_a, *ch[2];
    int band = fint(FX_KILL, 0) & 3, i, k;
    svfc f;
    if (tgt > 0.0f && fl > 0.0f && ph_of(fl) >= 0.5f)
        tgt = 0.0f;
    if (tgt == 0.0f && kl_a < 0.001f) {
        kl_a = kl1[0] = kl1[1] = kl2[0] = kl2[1] = 0.0f;
        return;
    }
    c = f_coef(0.002f + fpct(FX_KILL, 1) * fpct(FX_KILL, 1) * 0.8f);
    if (band == 2) {
        for (i = 0; i < n; i++) {
            a += (tgt - a) * c;
            l[i] *= 1.0f - a;
            r[i] *= 1.0f - a;
        }
        kl_a = a;
        return;
    }
    ch[0] = l;
    ch[1] = r;
    svf_set(&f, band == 0 ? 320.0f : band == 1 ? 900.0f : 480.0f, band == 1 ? 0.45f : 0.71f);
    for (k = 0; k < 2; k++) {
        float *x = ch[k], i1 = kl1[k], i2 = kl2[k], v1, v2;
        a = kl_a;
        for (i = 0; i < n; i++) {
            a += (tgt - a) * c;
            SVF_STEP(i1, i2, f, x[i], v1, v2);
            x[i] += a * ((band == 0 ? x[i] - f.k * v1 - v2 : band == 1 ? x[i] - f.k * v1 : v2) - x[i]);
        }
        kl1[k] = rest(i1);
        kl2[k] = rest(i2);
    }
    kl_a = a;
}

/* RADIO: one narrow band, driven */
static float rd1[2], rd2[2], rd_g = 1.0f, rd_tgt = 1.0f;   /* ... and the station's level as it drops in and out */
static int rd_left;                      /* ... samples until the station may drop again */
static void c_radio(float *l, float *r, int n)
{
    float a = fx_xs[FX_RADIO], g, mk, w, *ch[2];
    int i, k;
    svfc f;
    if (a < 0.002f) {
        rd1[0] = rd1[1] = rd2[0] = rd2[1] = 0.0f;
        rd_g = rd_tgt = 1.0f;
        rd_left = 0;
        return;
    }
    svf_set(&f, 300.0f * f_exp2(fpct(FX_RADIO, 0) * 3.6f), 0.7f + fpct(FX_RADIO, 1) * (2.0f + 6.0f * a));
    g = 1.0f + fpct(FX_RADIO, 2) * fpct(FX_RADIO, 2) * 35.0f;
    mk = 3.5f / (1.0f + fpct(FX_RADIO, 2) * 6.0f);
    w = wet_of(a);
    {                                                      /* past the middle of GRIT the station drops in and out */
        float lose = (fpct(FX_RADIO, 2) - 0.5f) * 0.8f;
        if (rd_left <= 0) {
            rd_left = 600 + (int)(noise() * 0.5f * 2200.0f + 1100.0f);
            rd_tgt = lose > 0.0f && noise() * 0.5f + 0.5f < lose ? 0.08f : 1.0f;
        }
        rd_left -= n;
    }
    ch[0] = l;
    ch[1] = r;
    for (k = 0; k < 2; k++) {
        float *x = ch[k], i1 = rd1[k], i2 = rd2[k], v1, v2, rg = rd_g;
        for (i = 0; i < n; i++) {
            SVF_STEP(i1, i2, f, x[i], v1, v2);
            rg += (rd_tgt - rg) * 0.004f;
            x[i] += w * (f_tanh(v1 * f.k * g) * mk * rg - x[i]);
        }
        if (k)
            rd_g = rg;
        rd1[k] = rest(i1);
        rd2[k] = rest(i2);
    }
}

/* FUZZ: a hard clip on the lows, the highs or all of it; OCTAVE folds it over (a rectifier) */
static float fz_lp[2], fz_dc[2];
static void c_fuzz(float *l, float *r, int n)
{
    float a = fx_xs[FX_FUZZ], g, mk, band, oct, wl, wh, w, lc, *ch[2];
    int i, k;
    if (a < 0.002f) {
        fz_lp[0] = fz_lp[1] = fz_dc[0] = fz_dc[1] = 0.0f;
        return;
    }
    g = f_exp2(1.0f + fpct(FX_FUZZ, 0) * 5.0f * (0.4f + 0.6f * a));
    mk = g < 3.3333f ? 1.0f / g : 0.3f;                    /* about as loud as it went in, however hard */
    band = fbip(FX_FUZZ, 1);
    oct = fpct(FX_FUZZ, 2);
    wl = band > 0.0f ? 1.0f - band : 1.0f;
    wh = band < 0.0f ? 1.0f + band : 1.0f;
    w = wet_of(a);
    lc = f_coef(0.0004f);
    ch[0] = l;
    ch[1] = r;
    for (k = 0; k < 2; k++) {
        float *x = ch[k], lp = fz_lp[k], dc = fz_dc[k];
        for (i = 0; i < n; i++) {
            float d, u, y;
            lp += lc * (x[i] - lp);
            d = lp * wl + (x[i] - lp) * wh;
            u = d * g;
            y = u > 1.0f ? 1.0f : u < -0.8f ? -0.8f : u;
            if (oct > 0.0f)
                y += oct * ((y < 0.0f ? -y : y) * 2.4f - y);
            dc += 0.002f * (y - dc);                       /* lopsided, so it leans: straightened again */
            y -= dc;
            x[i] += w * (y * mk + (x[i] - d) - x[i]);
        }
        fz_lp[k] = rest(lp);
        fz_dc[k] = rest(dc);
    }
}

/* RING: times a sine, a square, a saw or held noise at NOTE; MELODY moves NOTE around a minor pentatonic in time */
static float rg_ph, rg_sh;
static void c_ring(float *l, float *r, int n)
{
    static const int8_t PENTA[8] = { 0, 3, 5, 7, 10, 12, -2, -5 };
    static const float MEL[5] = { 0.0f, 8.0f, 4.0f, 2.0f, 1.0f };
    float a = fx_xs[FX_RING], m = a, mk, inc, ph = rg_ph, note = (float)fint(FX_RING, 0), steps = MEL[fint(FX_RING, 2) % 5];
    int i, wave = fint(FX_RING, 1) & 3;
    if (a < 0.002f)
        return;
    if (steps > 0.0f)
        note += (float)PENTA[dice_pick(dice_lane(rng_seed, 0x52494E47u), (uint32_t)(song0 / steps), 0, 8)];
    mk = wave == 1 ? 1.0f : wave == 0 ? 1.0f + 1.3f * m - 0.9f * m * m : 1.0f + 0.9f * m - 0.3f * m * m;   /* level given back */
    inc = 8.1757989f * f_exp2(note * (1.0f / 12.0f)) * ISR;
    for (i = 0; i < n; i++) {
        float w = wave == 0 ? fsin(ph) : wave == 1 ? (ph < 0.5f ? 1.0f : -1.0f) : wave == 2 ? 2.0f * ph - 1.0f : rg_sh;
        float g = (1.0f - m + m * w) * mk;
        ph += inc;
        if (ph >= 1.0f) {
            ph -= 1.0f;
            rg_sh = noise();
        }
        l[i] *= g;
        r[i] *= g;
    }
    rg_ph = ph;
}

/* WAH: a resonant low-pass that swings with the song, climbs, jumps to a place the dice pick, or opens with the drums */
static float wh1[2], wh2[2], wh_env;
static void c_wah(float *l, float *r, int n)
{
    static const float STEPS[7] = { 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.666667f, 0.5f };
    float a = fx_xs[FX_WAH], w, mv, steps = STEPS[fint(FX_WAH, 0) % 7], *ch[2];
    int i, k, shape = fint(FX_WAH, 1) & 3;
    svfc f;
    if (a < 0.002f) {
        wh1[0] = wh1[1] = wh2[0] = wh2[1] = wh_env = 0.0f;
        return;
    }
    if (shape == 0) {
        mv = fsin(ph_of(steps));
    } else if (shape == 1) {
        mv = 2.0f * ph_of(steps) - 1.0f;
    } else if (shape == 2) {
        mv = (float)dice_u16(dice_lane(rng_seed, 0x57414820u), (uint32_t)(song0 / steps), 0) * (2.0f / 65535.0f) - 1.0f;
    } else {                                               /* DRUMS: an envelope filter, open on the hit, closing after */
        float pk = 0.0f;
        for (i = 0; i < n; i += 4) {
            float u = l[i] < 0.0f ? -l[i] : l[i];
            if (u > pk)
                pk = u;
        }
        wh_env = pk > wh_env ? pk : wh_env * f_exp2(-(float)n * ISR * 18.0f);
        mv = f_clamp(wh_env * 5.0f, 0.0f, 1.0f) * 2.0f - 1.0f;
    }
    svf_set(&f, 700.0f * f_exp2(a * 2.2f * mv), 1.5f + fpct(FX_WAH, 2) * fpct(FX_WAH, 2) * 9.0f);
    w = wet_of(a);
    ch[0] = l;
    ch[1] = r;
    for (k = 0; k < 2; k++) {
        float *x = ch[k], i1 = wh1[k], i2 = wh2[k], v1, v2;
        for (i = 0; i < n; i++) {
            SVF_STEP(i1, i2, f, x[i], v1, v2);
            x[i] += w * (v2 - x[i]);
        }
        wh1[k] = rest(i1);
        wh2[k] = rest(i2);
    }
}

/* VOWEL: a mouth's two formants, A E I O U and between; TALK moves it in time */
static float vw1[2][2], vw2[2][2];
static void c_vowel(float *l, float *r, int n)
{
    static const float F1[5] = { 730.0f, 530.0f, 270.0f, 570.0f, 300.0f }, F2[5] = { 1090.0f, 1840.0f, 2290.0f, 840.0f, 870.0f };
    static const float STEPS[6] = { 0.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f };
    float a = fx_xs[FX_VOWEL], pos, fr, q, w, mk, steps, *ch[2];
    int i, k, v0;
    svfc fa, fb;
    if (a < 0.002f) {
        memset(vw1, 0, sizeof vw1);
        memset(vw2, 0, sizeof vw2);
        return;
    }
    pos = fpct(FX_VOWEL, 0) * 4.0f;
    steps = STEPS[fint(FX_VOWEL, 1) % 6];
    if (steps > 0.0f) {
        float ph = ph_of(steps);
        pos += ph < 0.5f ? ph * 4.0f : 4.0f - ph * 4.0f;    /* two vowels on and back */
    }
    if (pos > 4.0f)
        pos = 8.0f - pos;
    v0 = (int)pos;
    if (v0 > 3)
        v0 = 3;
    fr = pos - (float)v0;
    q = 3.0f + fpct(FX_VOWEL, 2) * 12.0f;
    mk = 3.6f + fpct(FX_VOWEL, 2) * 5.4f;                  /* the sharper, the less gets through: given back */
    svf_set(&fa, F1[v0] + (F1[v0 + 1] - F1[v0]) * fr, q);
    svf_set(&fb, F2[v0] + (F2[v0 + 1] - F2[v0]) * fr, q);
    w = wet_of(a);
    ch[0] = l;
    ch[1] = r;
    for (k = 0; k < 2; k++) {
        float *x = ch[k], a1 = vw1[k][0], a2 = vw2[k][0], b1 = vw1[k][1], b2 = vw2[k][1], v1, v2, u1, u2;
        for (i = 0; i < n; i++) {
            SVF_STEP(a1, a2, fa, x[i], v1, v2);
            SVF_STEP(b1, b2, fb, x[i], u1, u2);
            x[i] += w * ((v1 * fa.k + 0.6f * u1 * fb.k) * mk - x[i]);
        }
        vw1[k][0] = rest(a1);
        vw2[k][0] = rest(a2);
        vw1[k][1] = rest(b1);
        vw2[k][1] = rest(b2);
        (void)v2;
        (void)u2;
    }
}

/* BUILD's other half: the lows drain away as it climbs */
static float bh1[2], bh2[2], bld_s;
static void c_build(float *l, float *r, int n)
{
    float tgt = roll_on && rp_mode == FX_BUILD ? bld_u * fpct(FX_BUILD, 1) : 0.0f, *ch[2];
    int i, k;
    svfc f;
    bld_s += (tgt - bld_s) * (tgt > bld_s ? 0.2f : 0.6f);
    if (bld_s < 0.003f) {
        bld_s = bh1[0] = bh1[1] = bh2[0] = bh2[1] = 0.0f;
        return;
    }
    svf_set(&f, 30.0f * f_exp2(bld_s * 6.5f), 1.1f);
    ch[0] = l;
    ch[1] = r;
    for (k = 0; k < 2; k++) {
        float *x = ch[k], i1 = bh1[k], i2 = bh2[k], v1, v2;
        for (i = 0; i < n; i++) {
            SVF_STEP(i1, i2, f, x[i], v1, v2);
            x[i] = x[i] - f.k * v1 - v2;
        }
        bh1[k] = rest(i1);
        bh2[k] = rest(i2);
    }
}

/* PHASE: STAGES all-passes a side, swept with the song, fed back */
static float pz[2][8], pz_fb[2];
static void c_phase(float *l, float *r, int n)
{
    static const float STEPS[6] = { 64.0f, 32.0f, 16.0f, 8.0f, 4.0f, 2.0f };
    float a = fx_xs[FX_PHASE], w, fb, ph, *ch[2];
    int i, k, s, ns = 2 + 2 * (fint(FX_PHASE, 1) & 3);
    if (a < 0.002f) {
        memset(pz, 0, sizeof pz);
        pz_fb[0] = pz_fb[1] = 0.0f;
        return;
    }
    ph = ph_of(STEPS[fint(FX_PHASE, 0) % 6]);
    fb = fpct(FX_PHASE, 2) * 0.75f;
    w = wet_of(a);
    ch[0] = l;
    ch[1] = r;
    for (k = 0; k < 2; k++) {
        float *x = ch[k], *z = pz[k], t = 3.14159f * 220.0f * f_exp2((0.5f + 0.5f * fsin(ph + 0.25f * (float)k)) * a * 3.6f) * ISR;
        float g = (1.0f - t) / (1.0f + t), y = pz_fb[k];
        for (i = 0; i < n; i++) {
            float in = x[i] + y * fb, o;
            for (s = 0; s < ns; s++) {
                o = z[s] - g * in;
                z[s] = in + g * o;
                in = o;
            }
            y = in;
            x[i] = (x[i] + w * y) * (1.0f - 0.25f * w);
        }
        for (s = 0; s < ns; s++)
            z[s] = rest(z[s]);
        pz_fb[k] = rest(y);
    }
}

/* a delay line read between its samples, d behind where it is written */
static inline float dl_read(const float *b, int size, int w, float d)
{
    float rp = (float)w - d;
    int i0, i1;
    if (rp < 0.0f)
        rp += (float)size;
    i0 = (int)rp;
    if (i0 >= size) {                                /* (-1e-6 + size rounds to size: one past the line) */
        i0 -= size;
        rp -= (float)size;
    }
    i1 = i0 + 1 >= size ? 0 : i0 + 1;
    return b[i0] + (b[i1] - b[i0]) * (rp - (float)i0);
}

/* FLANGE: a short delay swept with the song, fed back; MANUAL lengthens it, from a jet to a metal chorus */
#define FL_N 512
static float fl_buf[2][FL_N], fl_d[2];
static int fl_w;
static uint8_t fl_live;
static void c_flange(float *l, float *r, int n)
{
    static const float STEPS[6] = { 64.0f, 32.0f, 16.0f, 8.0f, 4.0f, 2.0f };
    float a = fx_xs[FX_FLANGE], w, fb, ph, *ch[2];
    int i, k, wp = fl_w;
    if (a < 0.002f) {
        fl_live = 0;
        return;
    }
    ph = ph_of(STEPS[fint(FX_FLANGE, 0) % 6]);
    fb = fbip(FX_FLANGE, 2) * 0.9f;
    w = wet_of(a);
    if (!fl_live) {
        memset(fl_buf, 0, sizeof fl_buf);
        fl_d[0] = fl_d[1] = 0.0f;
        fl_live = 1;
    }
    ch[0] = l;
    ch[1] = r;
    for (k = 0; k < 2; k++) {
        float *x = ch[k], *b = fl_buf[k];
        float man = fpct(FX_FLANGE, 1);
        float tgt = (0.0002f + man * 0.003f + (0.5f - 0.5f * fsin(ph + 0.25f + 0.12f * (float)k)) * a * (0.004f + man * 0.004f)) * SR;
        float d, dd;
        if (tgt > (float)(FL_N - 6))
            tgt = (float)(FL_N - 6);
        d = fl_d[k] > 0.0f ? fl_d[k] : tgt;
        dd = (tgt - d) / (float)n;
        wp = fl_w;
        for (i = 0; i < n; i++) {
            float y = dl_read(b, FL_N, wp, d);
            b[wp] = x[i] + y * fb;
            x[i] = (x[i] + w * y) * (1.0f - 0.2f * w);
            d += dd;
            if (++wp >= FL_N)
                wp = 0;
        }
        fl_d[k] = d;
    }
    fl_w = wp;
}

/* WOW and FM: the pitch wobbles, because a delay's length does: slowly and in time (WOW), or at a note's speed (FM).
 * WOW's SPREAD moves the right side against the left; FM's WAVE is the wobble's shape and ZAP drops its note in time */
#define WW_N 2048
#define FM_N 1024
static float ww_buf[2][WW_N], fm_buf[2][FM_N];
static int ww_w, fm_w;
static float ww_ph, ww_mix, ww_from, ww_to, fm_ph, fm_mix;
static uint8_t ww_live, fm_live;
static void c_wobble(float *l, float *r, int n)
{
    static const float STEPS[7] = { 8.0f, 4.0f, 2.0f, 1.0f, 0.666667f, 0.5f, 0.25f };
    static const float ZAP[4] = { 0.0f, 2.0f, 1.0f, 0.5f };
    float a = fx_xs[FX_WOW];
    int i;
    if (a < 0.002f && ww_mix < 0.002f) {
        ww_live = 0;
        ww_mix = 0.0f;
    } else {
        /* (the depth follows the key down to nothing as it is let go: at full depth again while the mix fades out,
         * the delay would jump and wobble hard for 25 ms after every release) */
        float steps = STEPS[fint(FX_WOW, 0) % 7], amp = a * 0.5f * 0.01273f * steps * sps, sp = fpct(FX_WOW, 1);
        float dph = dsong / steps, ph = ph_of(steps), tg = a > 0.002f ? 1.0f : 0.0f, mix = ww_mix;
        int shape = fint(FX_WOW, 2), wp = ww_w;
        if (amp > (float)(WW_N / 2 - 8))
            amp = (float)(WW_N / 2 - 8);
        if (!ww_live) {
            memset(ww_buf, 0, sizeof ww_buf);
            ww_live = 1;
            ww_from = ww_to = 1.0f;
        }
        for (i = 0; i < n; i++) {
            float m;
            if (shape == 0) {
                m = 1.0f + fsin(ph);
            } else if (shape == 1) {
                m = ph < 0.5f ? ph * 4.0f : 4.0f - ph * 4.0f;
            } else {
                m = ww_from + (ww_to - ww_from) * ph;
            }
            ww_buf[0][wp] = l[i];
            ww_buf[1][wp] = r[i];
            mix += (tg - mix) * 0.004f;
            l[i] += mix * (dl_read(ww_buf[0], WW_N, wp, 3.0f + amp * m) - l[i]);
            r[i] += mix * (dl_read(ww_buf[1], WW_N, wp, 3.0f + amp * (m + sp * (2.0f - 2.0f * m))) - r[i]);
            if (++wp >= WW_N)
                wp = 0;
            ph += dph;
            if (ph >= 1.0f) {
                ph -= 1.0f;
                ww_from = ww_to;                           /* DRUNK: somewhere else by the end of the next one */
                ww_to = 1.0f + noise();
            }
        }
        ww_w = wp;
        ww_mix = mix;
        ww_ph = ph;
    }
    a = fx_xs[FX_FM];
    if (a < 0.002f && fm_mix < 0.002f) {
        fm_live = 0;
        fm_mix = 0.0f;
    } else {
        float note = (float)fint(FX_FM, 0), zs = ZAP[fint(FX_FM, 2) & 3], f, amp, inc, ph = fm_ph, tg, mix = fm_mix;
        int wp = fm_w, wave = fint(FX_FM, 1) % 3;
        if (zs > 0.0f)
            note += 48.0f * (1.0f - ph_of(zs));            /* ZAP: four octaves above, down to NOTE */
        f = 8.1757989f * f_exp2(note * (1.0f / 12.0f));
        amp = a * 0.5f * 0.2387f * SR / f;                 /* (as WOW's, to nothing) */
        inc = f * ISR;
        tg = a > 0.002f ? 1.0f : 0.0f;
        if (amp > (float)(FM_N / 2 - 8))
            amp = (float)(FM_N / 2 - 8);
        if (!fm_live) {
            memset(fm_buf, 0, sizeof fm_buf);
            fm_live = 1;
        }
        for (i = 0; i < n; i++) {
            float wv = wave == 0 ? fsin(ph) : wave == 1 ? (ph < 0.5f ? 1.0f : -1.0f) : 2.0f * ph - 1.0f, d = 3.0f + amp * (1.0f + wv);
            fm_buf[0][wp] = l[i];
            fm_buf[1][wp] = r[i];
            mix += (tg - mix) * 0.004f;
            l[i] += mix * (dl_read(fm_buf[0], FM_N, wp, d) - l[i]);
            r[i] += mix * (dl_read(fm_buf[1], FM_N, wp, d) - r[i]);
            if (++wp >= FM_N)
                wp = 0;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
        }
        fm_w = wp;
        fm_mix = mix;
        fm_ph = ph;
    }
}

/* UNISON: VOICES copies, each a little late and drifting in pitch, DETUNE apart; SPREAD: from
 * the middle out to the sides */
#define UN_N 2048
#define UN_V 3
static float un_buf[2][UN_N], un_ph[2][UN_V];
static int un_w;
static uint8_t un_live;
static void c_unison(float *l, float *r, int n)
{
    static const float BASE[UN_V] = { 0.014f, 0.024f, 0.009f }, RT[UN_V] = { 1.13f, 1.71f, 0.83f };
    float a = fx_xs[FX_UNISON], m, det = fpct(FX_UNISON, 0) * 0.006f * SR, sp = fpct(FX_UNISON, 2), gs, go;
    int i, k, v, nv = 1 + fint(FX_UNISON, 1) % 3, wp = un_w;
    if (a < 0.002f) {
        un_live = 0;
        return;
    }
    if (!un_live) {
        memset(un_buf, 0, sizeof un_buf);
        un_live = 1;
    }
    m = a * 0.75f * (nv == 1 ? 1.0f : nv == 2 ? 0.7f : 0.58f);
    gs = 0.5f + 0.5f * sp;                                 /* a copy of one side: this much on its own side, */
    go = 0.5f - 0.75f * sp;                                /* this much on the other (past the middle: turned over) */
    for (i = 0; i < n; i++) {
        float cl = 0.0f, cr = 0.0f;
        un_buf[0][wp] = l[i];
        un_buf[1][wp] = r[i];
        for (k = 0; k < 2; k++)
            for (v = 0; v < nv; v++) {
                float ph = un_ph[k][v], t = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph, y;
                y = dl_read(un_buf[k], UN_N, wp, (BASE[v] + (k ? 0.006f : 0.0f)) * SR + det * t);
                if (k) {
                    cr += y * gs;
                    cl += y * go;
                } else {
                    cl += y * gs;
                    cr += y * go;
                }
                ph += RT[v] * (k ? 1.13f : 1.0f) * ISR;
                if (ph >= 1.0f)
                    ph -= 1.0f;
                un_ph[k][v] = ph;
            }
        l[i] = l[i] * (1.0f - 0.25f * a) + m * cl;
        r[i] = r[i] * (1.0f - 0.25f * a) + m * cr;
        if (++wp >= UN_N)
            wp = 0;
    }
    un_w = wp;
}

/* OCTAVE: a second voice at an interval, by two readers that slide along a delay and take turns; SECOND: a third
 * voice the same way at another; CLIMB feeds the second voice back in, so it climbs (or falls) again and again */
#define OC_N 4096
#define OC_W 1800.0f
static float oc_buf[OC_N], oc_ph, oc_ph2, oc_y;
static int oc_w;
static uint8_t oc_live;
static inline float oc_read(int wp, float ph, int up)
{
    float p1 = ph + 0.5f, w0, w1;
    if (p1 >= 1.0f)
        p1 -= 1.0f;
    w0 = fsin(ph * 0.5f);
    w1 = fsin(p1 * 0.5f);
    return w0 * w0 * dl_read(oc_buf, OC_N, wp, 2.0f + OC_W * (up ? 1.0f - ph : ph)) +
           w1 * w1 * dl_read(oc_buf, OC_N, wp, 2.0f + OC_W * (up ? 1.0f - p1 : p1));
}
static void c_octave(float *l, float *r, int n)
{
    static const int8_t SHIFT[6] = { -12, -7, -5, 5, 7, 12 }, SEC[7] = { 0, 7, 5, -5, -7, 12, -12 };
    float a = fx_xs[FX_OCTAVE], m, dry, wet, ratio, inc, inc2 = 0.0f, ph = oc_ph, ph2 = oc_ph2, fb = fpct(FX_OCTAVE, 2) * 0.62f, y1 = oc_y;
    int i, wp = oc_w, up, up2 = 0, sec = SEC[fint(FX_OCTAVE, 1) % 7];
    if (a < 0.002f) {
        oc_live = 0;
        return;
    }
    if (!oc_live) {
        memset(oc_buf, 0, sizeof oc_buf);
        oc_live = 1;
        y1 = 0.0f;
    }
    m = a * 0.6f;
    dry = m < 0.5f ? 1.0f : 2.0f - 2.0f * m;
    wet = m < 0.5f ? 2.0f * m : 1.0f;
    ratio = f_exp2((float)SHIFT[fint(FX_OCTAVE, 0) % 6] * (1.0f / 12.0f));
    up = ratio > 1.0f;
    inc = (up ? ratio - 1.0f : 1.0f - ratio) / OC_W;
    if (sec) {
        ratio = f_exp2((float)sec * (1.0f / 12.0f));
        up2 = ratio > 1.0f;
        inc2 = (up2 ? ratio - 1.0f : 1.0f - ratio) / OC_W;
    }
    for (i = 0; i < n; i++) {
        float y;
        oc_buf[wp] = (l[i] + r[i]) * 0.5f + fb * y1;
        y = y1 = oc_read(wp, ph, up);
        if (sec) {
            y += 0.8f * oc_read(wp, ph2, up2);
            ph2 += inc2;
            if (ph2 >= 1.0f)
                ph2 -= 1.0f;
        }
        l[i] = l[i] * dry + y * wet;
        r[i] = r[i] * dry + y * wet;
        if (++wp >= OC_N)
            wp = 0;
        ph += inc;
        if (ph >= 1.0f)
            ph -= 1.0f;
    }
    oc_w = wp;
    oc_ph = ph;
    oc_ph2 = ph2;
    oc_y = rest(y1);
}

/* NOISE: hiss, vinyl crackle, bursts on the backbeat or a riser, coloured; RIDE: steady, or only where the drums are */
static float ns_env, ns1[2], ns2[2], ns_t, ns_ck[2];
static void c_noise(float *l, float *r, int n)
{
    float a = fx_xs[FX_NOISE], lvl, ride, col, e = ns_env, i1 = ns1[0], i2 = ns2[0], j1 = ns1[1], j2 = ns2[1], v1, v2;
    int i, type = fint(FX_NOISE, 0) & 3;
    svfc f;
    if (a < 0.002f) {
        ns_env = ns_t = ns1[0] = ns1[1] = ns2[0] = ns2[1] = ns_ck[0] = ns_ck[1] = 0.0f;
        return;
    }
    lvl = a * 0.3f;
    ride = fpct(FX_NOISE, 2);
    col = fbip(FX_NOISE, 1);
    if (type == 3) {                                       /* RISER: a band that climbs for two bars from the press, louder */
        float u = ns_t > 1.0f ? 1.0f : ns_t;
        ns_t += (float)n * dsong * (1.0f / 16.0f);
        svf_set(&f, 220.0f * f_exp2(u * 5.6f + col * 1.5f), 2.2f);
        lvl *= 0.2f + 0.8f * u;
    } else {
        svf_set(&f, col < 0.0f ? 9000.0f * f_exp2(col * 4.5f) : 300.0f * f_exp2(col * 4.5f), 0.8f);
    }
    for (i = 0; i < n; i++) {
        float in = (l[i] + r[i]) * 0.5f, g, na, nb;
        if (in < 0.0f)
            in = -in;
        e += (in - e) * (in > e ? 0.2f : 0.002f);
        g = e < 0.04f ? 0.0f : e > 0.2f ? 1.0f : (e - 0.04f) * 6.25f;
        g = lvl * (1.0f - ride + ride * 2.2f * g);         /* RIDE: only where the drums hit, and louder there */
        na = noise();
        nb = noise();
        if (type == 1) {                                   /* CRACKLE: dust, and pops now and then */
            if (na > 0.9975f)
                ns_ck[0] = nb * 3.0f;
            if (nb > 0.9975f)
                ns_ck[1] = na * 3.0f;
            na = 0.12f * noise() + ns_ck[0];
            nb = 0.12f * noise() + ns_ck[1];
            ns_ck[0] *= 0.55f;
            ns_ck[1] *= 0.55f;
        } else if (type == 2) {                            /* BURSTS: on beats two and four, a snare's rattle */
            float bp = song0 + (float)i * dsong, b = bp - 8.0f * (float)(int)(bp * 0.125f);
            float t = b >= 6.0f ? b - 6.0f : b >= 2.0f ? b - 2.0f : 9.0f, env = t < 1.2f ? 1.0f - t * 0.8333f : 0.0f;
            g = lvl * 2.4f * env * env * env;
        }
        SVF_STEP(i1, i2, f, na, v1, v2);
        na = type == 3 ? v1 * f.k * 1.6f : col < 0.0f ? v2 : na - f.k * v1 - v2;
        SVF_STEP(j1, j2, f, nb, v1, v2);
        nb = type == 3 ? v1 * f.k * 1.6f : col < 0.0f ? v2 : nb - f.k * v1 - v2;
        l[i] += na * g;
        r[i] += nb * g;
    }
    ns_env = e;
    ns1[0] = rest(i1);
    ns2[0] = rest(i2);
    ns1[1] = rest(j1);
    ns2[1] = rest(j2);
}

/* CHOP, PUMP and PAN: the level, in time with the song. CHOP's RHYTHM: which pieces open; PUMP: on the beat, or under
 * the kicks that play (found in the lows); PAN: smooth, hard, a side for each hit, or a place the dice pick */
static float gt_g = 1.0f, pm_g = 1.0f, pn_p, pm_lp, pm_ef, pm_es, pm_t = 9.0f, pn_ef, pn_es, pn_side = 1.0f, pn_lp[2];
static int pn_rf;
static inline int onset(float e, float *ef, float *es, float rel, float slow)   /* a hit: the level jumps over its mean */
{
    *ef = e > *ef ? e : *ef * rel;
    *es += (e - *es) * slow;
    return *ef > 2.0f * *es + 0.01f;
}
static void c_level(float *l, float *r, int n)
{
    float a = fx_xs[FX_CHOP];
    int i;
    if (a < 0.002f && gt_g > 0.998f) {
        gt_g = 1.0f;
    } else {
        static const float STEPS[6] = { 2.0f, 1.0f, 0.666667f, 0.5f, 0.333333f, 0.25f };
        float steps = STEPS[fint(FX_CHOP, 0) % 6], ph = ph_of(steps), dph = dsong / steps;
        float c = f_coef(0.0004f + fpct(FX_CHOP, 2) * 0.22f * steps * sps * ISR), g = gt_g, low = 1.0f - a;
        int rh = fint(FX_CHOP, 1) & 3;
        uint32_t u = (uint32_t)(song0 / steps), mask = rh == 0 ? 0xFFu : rh == 1 ? 0x49u : rh == 2 ? 0xAAu :
                                                       (dice_roll(dice_lane(rng_seed, 0x43484F50u), 0, 0) & 0xFFu) | 0x11u;
        for (i = 0; i < n; i++) {
            g += ((ph < 0.5f && ((mask >> (u & 7u)) & 1u) ? 1.0f : low) - g) * c;
            l[i] *= g;
            r[i] *= g;
            ph += dph;
            if (ph >= 1.0f) {
                ph -= 1.0f;
                u++;
            }
        }
        gt_g = g;
    }
    a = fx_xs[FX_PUMP];
    if (a < 0.002f && pm_g > 0.998f) {
        pm_g = 1.0f;
        pm_t = 9.0f;
    } else {
        static const float STEPS[4] = { 4.0f, 2.0f, 1.0f, 0.5f };
        float steps = STEPS[fint(FX_PUMP, 0) & 3], ph = ph_of(steps), dph = dsong / steps;
        static const float DIPW[4] = { 0.45f, 0.45f, 0.7f, 0.95f };  /* the quick ones dip for more of their step, and come
                                                                       * back in a line, not a curve: a stutter */
        float depth = a * 0.92f, g = pm_g, t, dw = DIPW[fint(FX_PUMP, 0) & 3];
        int kick = fint(FX_PUMP, 1) & 1, curve = fint(FX_PUMP, 2) & 3;
        for (i = 0; i < n; i++) {
            if (kick) {                                    /* the lows (about 140 Hz): a kick starts it from the top */
                float lo;
                pm_lp += 0.02f * ((l[i] + r[i]) * 0.5f - pm_lp);
                lo = pm_lp < 0.0f ? -pm_lp : pm_lp;
                if (onset(lo, &pm_ef, &pm_es, 0.999f, 0.0005f) && pm_t > 0.5f)
                    pm_t = 0.0f;
                pm_t += dsong;
                t = pm_t * 0.5f;                           /* (a beat from the kick; two with no kick: up again) */
            } else {
                t = ph;
            }
            if (curve == 0) {                              /* DIP: down and back up in under half the time */
                t = t < dw ? 1.0f - t / dw : 0.0f;
                if (dw < 0.5f)
                    t *= t;
            }
            else if (curve == 1)                           /* BREATH: down, and slowly all the way back */
                t = t < 1.0f ? 1.0f - t : 0.0f;
            else if (curve == 2)                           /* HOLD: down, and up just before the next */
                t = t < 0.7f ? 1.0f : t < 0.9f ? (0.9f - t) * 5.0f : 0.0f;
            else                                           /* BACK: up on the beat, and sinking into the next */
                t = t < 1.0f ? t * t : t < 2.0f ? 1.0f : 0.0f;
            g += (1.0f - depth * t - g) * 0.03f;
            l[i] *= g;
            r[i] *= g;
            ph += dph;
            if (ph >= 1.0f)
                ph -= 1.0f;
        }
        pm_g = g;
    }
    a = fx_xs[FX_PAN];
    if (a < 0.002f && pn_p < 0.002f && pn_p > -0.002f) {
        pn_p = 0.0f;
        pn_lp[0] = pn_lp[1] = 0.0f;
    } else {
        static const float STEPS[5] = { 8.0f, 4.0f, 2.0f, 1.0f, 0.5f };
        float steps = STEPS[fint(FX_PAN, 0) % 5], ph = ph_of(steps), dph = dsong / steps, d = a, p = pn_p, sh = fpct(FX_PAN, 1) * 0.87f;
        int shape = fint(FX_PAN, 2) & 3;
        uint32_t lane = dice_lane(rng_seed, 0x50414E20u);
        for (i = 0; i < n; i++) {
            float t, c;
            if (a < 0.002f) {
                t = 0.0f;
            } else if (shape == 0) {
                t = fsin(ph);
            } else if (shape == 1) {
                t = ph < 0.5f ? 1.0f : -1.0f;
            } else if (shape == 2) {                       /* HITS: the other side for each */
                float e = (l[i] + r[i]) * 0.5f;
                if (onset(e < 0.0f ? -e : e, &pn_ef, &pn_es, 0.9992f, 0.001f) && pn_rf <= 0) {
                    pn_side = -pn_side;
                    pn_rf = (int)(sps * 0.4f);
                }
                if (pn_rf > 0)
                    pn_rf--;
                t = pn_side;
            } else {                                       /* DICE: a new place every half of RATE */
                t = (float)dice_u16(lane, (uint32_t)((song0 + (float)i * dsong) * 2.0f / steps) & 255u, 0) * (2.0f / 65535.0f) - 1.0f;
            }
            p += (t * d - p) * 0.01f;
            c = 1.0f - sh * (p < 0.0f ? -p : p);           /* SHADE: the side it leaves, darker and less quiet */
            if (p > 0.0f) {
                pn_lp[0] += c * (l[i] - pn_lp[0]);
                l[i] = pn_lp[0] * (1.0f - p * (1.0f - sh));
                pn_lp[1] = r[i];
            } else {
                pn_lp[1] += c * (r[i] - pn_lp[1]);
                r[i] = pn_lp[1] * (1.0f + p * (1.0f - sh));
                pn_lp[0] = l[i];
            }
            ph += dph;
            if (ph >= 1.0f)
                ph -= 1.0f;
        }
        pn_p = p;
        pn_lp[0] = rest(pn_lp[0]);
        pn_lp[1] = rest(pn_lp[1]);
    }
}

static void lib_clear(void)                                /* the library's colours: every memory, every line */
{
    kl_a = bld_s = rg_ph = rg_sh = ww_mix = fm_mix = ww_ph = fm_ph = oc_ph = oc_ph2 = oc_y = ns_env = ns_t = pn_p = 0.0f;
    wh_env = pm_lp = pm_ef = pm_es = pn_ef = pn_es = 0.0f;
    pm_t = 9.0f;
    pn_side = 1.0f;
    pn_rf = 0;
    gt_g = pm_g = 1.0f;
    memset(pn_lp, 0, sizeof pn_lp);
    memset(ns_ck, 0, sizeof ns_ck);
    ww_from = ww_to = 1.0f;
    memset(kl1, 0, sizeof kl1);
    memset(kl2, 0, sizeof kl2);
    memset(rd1, 0, sizeof rd1);
    memset(rd2, 0, sizeof rd2);
    memset(fz_lp, 0, sizeof fz_lp);
    memset(fz_dc, 0, sizeof fz_dc);
    memset(wh1, 0, sizeof wh1);
    memset(wh2, 0, sizeof wh2);
    memset(vw1, 0, sizeof vw1);
    memset(vw2, 0, sizeof vw2);
    memset(bh1, 0, sizeof bh1);
    memset(bh2, 0, sizeof bh2);
    memset(pz, 0, sizeof pz);
    memset(pz_fb, 0, sizeof pz_fb);
    memset(fl_d, 0, sizeof fl_d);
    memset(un_ph, 0, sizeof un_ph);
    memset(ns1, 0, sizeof ns1);
    memset(ns2, 0, sizeof ns2);
    fl_live = ww_live = fm_live = un_live = oc_live = 0;   /* (the lines are cleared when they are next used) */
    fl_w = ww_w = fm_w = un_w = oc_w = 0;
}

static void colours(float *l, float *r, int n)
{
    int i, c;
    float *ch[2];
    ch[0] = l;
    ch[1] = r;
    /* DRIVE */
    if (drive_g > 1.02f) {
        for (c = 0; c < 2; c++) {
            float *x = ch[c];
            for (i = 0; i < n; i++) {
                float u = x[i] * drive_g, y = f_tanh(u);
                if (drive_fold > 0.0f)
                    y += drive_fold * (fsin(u * 0.2f * (1.0f + drive_fold)) - y);
                x[i] = y * drive_mk;
            }
        }
    }
    /* the FILTER knob */
    if (dj_mode) {
        for (c = 0; c < 2; c++) {
            float *x = ch[c], i1 = dj1[c], i2 = dj2[c], v1, v2;
            for (i = 0; i < n; i++) {
                SVF_STEP(i1, i2, djc, x[i], v1, v2);
                x[i] = dj_mode == 1 ? v2 : x[i] - djc.k * v1 - v2;
            }
            dj1[c] = rest(i1);
            dj2[c] = rest(i2);
        }
    } else {
        dj1[0] = dj1[1] = dj2[0] = dj2[1] = 0.0f;
    }
    c_kill(l, r, n);
    c_radio(l, r, n);
    c_fuzz(l, r, n);
    /* CRUSH: the sample held, then rounded to fewer steps of its own level (so quiet parts crush too); DROPS: now and
     * then the line sticks on a sample, or goes silent, for 7 to 70 ms */
    if (cr_q > 0.0f) {
        float ph = cr_ph, h0 = cr_hold[0], h1 = cr_hold[1], q = cr_q, iq = 1.0f / cr_q, e = cr_env;
        for (i = 0; i < n; i++) {
            float m = l[i] < 0.0f ? -l[i] : l[i], mr = r[i] < 0.0f ? -r[i] : r[i];
            if (mr > m)
                m = mr;
            e = m > e ? m : e * 0.9997f;
            ph += cr_inc;
            if (cr_stick > 0) {
                cr_stick--;
            } else if (ph >= 1.0f) {
                float u = e > 0.01f ? e : 0.01f, iu = 1.0f / u;
                h0 = (float)(int)(l[i] * iu * q + (l[i] < 0.0f ? -0.5f : 0.5f)) * iq * u;
                h1 = (float)(int)(r[i] * iu * q + (r[i] < 0.0f ? -0.5f : 0.5f)) * iq * u;
                if (cr_dp > 0.0f && noise() * 0.5f + 0.5f < cr_dp) {
                    cr_stick = 300 + (int)((noise() + 1.0f) * 1400.0f);
                    if (noise() > 0.3f)
                        h0 = h1 = 0.0f;
                }
            }
            if (ph >= 1.0f)
                ph -= 1.0f;
            l[i] = h0;
            r[i] = h1;
        }
        cr_ph = ph;
        cr_hold[0] = h0;
        cr_hold[1] = h1;
        cr_env = rest(e);
    } else {
        cr_stick = 0;
    }
    c_ring(l, r, n);
    /* SWEEP */
    if (pf_mode) {
        for (c = 0; c < 2; c++) {
            float *x = ch[c], i1 = pf1[c], i2 = pf2[c], v1, v2;
            for (i = 0; i < n; i++) {
                SVF_STEP(i1, i2, pfc, x[i], v1, v2);
                x[i] = pf_mode == 1 ? v2 : pf_mode == 2 ? x[i] - pfc.k * v1 - v2 :
                       pf_mode == 3 ? x[i] + pf_w * (pfc.k * v1 * 1.4f - x[i]) : x[i] - pf_w * pfc.k * v1;
            }
            pf1[c] = rest(i1);
            pf2[c] = rest(i2);
        }
    } else {
        pf1[0] = pf1[1] = pf2[0] = pf2[1] = 0.0f;
    }
    c_wah(l, r, n);
    c_vowel(l, r, n);
    c_build(l, r, n);
    c_phase(l, r, n);
    c_flange(l, r, n);
    c_wobble(l, r, n);
    c_unison(l, r, n);
    c_octave(l, r, n);
    c_noise(l, r, n);
    c_level(l, r, n);
    /* AGE: duller, and a little hiss */
    if (age > 0.005f) {
        float hs, pk = 0.0f;
        for (i = 0; i < n; i += 8)
            if (l[i] > pk)
                pk = l[i];
            else if (-l[i] > pk)
                pk = -l[i];
        hiss_env += ((pk > 0.01f ? 1.0f : 0.0f) - hiss_env) * (pk > 0.01f ? 0.5f : 0.03f);   /* no tape running, no hiss */
        if (hiss_env < 1e-6f)
            hiss_env = 0.0f;                               /* and none left over in numbers too small to hear */
        hs = age * age * 0.0035f * hiss_env;
        for (c = 0; c < 2; c++) {
            float *x = ch[c], z = age1[c];
            for (i = 0; i < n; i++) {
                z += age_lp * (x[i] - z);
                x[i] = z + hs * noise();
            }
            age1[c] = rest(z);
        }
    }
    /* COMB: what goes in while its key is on rings on after it */
    {
        float in_t = fx_xs[FX_COMB] > 0.002f ? 1.0f : 0.0f, pk = 0.0f;
        if (in_t > 0.0f || cb_quiet > 1e-5f) {
            for (i = 0; i < n; i++) {
                cb_in += (in_t - cb_in) * 0.002f;
                for (c = 0; c < 2; c++) {
                    float rp = (float)cb_w - cb_len[c], f, d, x = ch[c][i];
                    int a, b;
                    if (rp < 0.0f)
                        rp += (float)CB_N;
                    a = (int)rp;
                    if (a >= CB_N) {                 /* (as dl_read: a rounding up to the end is the start) */
                        a -= CB_N;
                        rp -= (float)CB_N;
                    }
                    f = rp - (float)a;
                    b = a + 1 >= CB_N ? 0 : a + 1;
                    d = cb_buf[c][a] + (cb_buf[c][b] - cb_buf[c][a]) * f;
                    cb_lp[c] += 0.55f * (d - cb_lp[c]);
                    cb_buf[c][cb_w] = x * cb_in * 0.5f + cb_lp[c] * cb_fb;
                    ch[c][i] = x * (1.0f - 0.35f * cb_in) + d * 0.9f;
                    if (d > pk)
                        pk = d;
                    else if (-d > pk)
                        pk = -d;
                }
                if (++cb_w >= CB_N)
                    cb_w = 0;
            }
            cb_quiet = pk > cb_quiet ? pk : cb_quiet * 0.9f + pk * 0.1f;
        }
    }
    /* ECHO and the VERB's send */
    {
        float es = fx_on[FX_ECHO] ? 1.0f : 0.0f, vs = fx_on[FX_VERB] ? 1.0f : 0.0f;
        float lpc = ec_tone < 0.0f ? 0.93f * f_exp2(ec_tone * 3.5f) + 0.02f : 0.95f;   /* TONE: every repeat, the first too */
        float hpc = ec_tone > 0.0f ? 0.004f + ec_tone * 0.3f : 0.004f;
        float *send = vb_send[vb_cur];
        int busy = es > 0.0f || ec_send > 0.0005f || ec_quiet < EC_N * 6;
        for (i = 0; i < n; i++) {
            float m = (l[i] + r[i]) * 0.5f;
            vb_in_gain += (vs - vb_in_gain) * 0.003f;
            send[i] = m * vb_in_gain;
            if (!busy)
                continue;
            ec_send += (es - ec_send) * 0.003f;
            ec_acc += m * ec_send;
            if (++ec_cnt >= 4) {                           /* a quarter-rate step of the tape */
                float x = ec_acc * 0.25f, ta, tb, fb, rp, f, wob;
                int a, b;
                ec_cnt = 0;
                ec_acc = 0.0f;
                ec_t += (ec_tgt - ec_t) * 0.0015f;         /* a change of time bends the pitch, as tape does */
                ec_wph += 0.9f * 4.0f * ISR;
                if (ec_wph >= 1.0f)
                    ec_wph -= 1.0f;
                wob = ec_wob * fsin(ec_wph);
                rp = (float)ec_w - ec_t - wob;
                while (rp < 0.0f)
                    rp += (float)EC_N;
                a = (int)rp;
                f = rp - (float)a;
                a &= EC_N - 1;                       /* (as dl_read: a rounding up to the end is the start) */
                b = (a + 1) & (EC_N - 1);
                ta = ((float)ec_buf[a] + ((float)ec_buf[b] - (float)ec_buf[a]) * f) * (1.0f / 32767.0f);
                rp = (float)ec_w - 2.0f * ec_t - wob;
                while (rp < 0.0f)
                    rp += (float)EC_N;
                a = (int)rp;
                f = rp - (float)a;
                a &= EC_N - 1;                       /* (as dl_read: a rounding up to the end is the start) */
                b = (a + 1) & (EC_N - 1);
                tb = ((float)ec_buf[a] + ((float)ec_buf[b] - (float)ec_buf[a]) * f) * (1.0f / 32767.0f);
                fb = x + tb * ec_r * ec_r;
                ec_lp += lpc * (fb - ec_lp);
                ec_hp += hpc * (ec_lp - ec_hp);
                ec_buf[ec_w] = q16(f_tanh(ec_lp - ec_hp));
                ec_w = (ec_w + 1) & (EC_N - 1);
                ec_a0 = ec_a1;
                ec_a1 = ta * ec_r;
                ec_b0 = ec_b1;
                ec_b1 = tb * ec_r * ec_r;
                if (x > 0.0004f || x < -0.0004f || ta > 0.0004f || ta < -0.0004f || tb > 0.0004f || tb < -0.0004f)
                    ec_quiet = 0;
                else if (ec_quiet < EC_N * 8)
                    ec_quiet++;
            }
            {                                              /* back up to the full rate: a straight line between steps */
                float t = (float)(ec_cnt + 1) * 0.25f;
                float ea = ec_a0 + (ec_a1 - ec_a0) * t, eb = ec_b0 + (ec_b1 - ec_b0) * t;
                l[i] += ea * 1.25f + eb * 0.3f;
                r[i] += eb * 1.25f + ea * 0.3f;
            }
        }
    }
}

void pv_main(int n)
{
    int i = 0;
    if (n > PV_MAXBLOCK)
        n = PV_MAXBLOCK;
    memset(BL, 0, (size_t)n * sizeof(float));
    memset(BRt, 0, (size_t)n * sizeof(float));
    song0 = (float)(lfo_step & 255u) + (step_len > 0 ? (float)step_pos / (float)step_len : 0.0f);
    dsong = inv_sps;
    while (i < n) {
        int m = n - i, left, trp = 0;
        float trp_at = 0.0f;
        if (step_pos >= step_len)
            step_tick();
        if (roll_on && rp_clock >= rp_next)
            rp_tick();
        if (trp_on && trp_j < trp_n && run && !nheld) {    /* TRIPLET's other hits, by the clock */
            trp = 1;
            trp_at = (float)trp_j * trp_sp;
            if ((float)(trp_base + step_pos) >= trp_at) {
                trp_tick();
                trp = trp_j < trp_n;
                trp_at = (float)trp_j * trp_sp;
            }
        }
        if (rat_k && rat_k < rat_n && run && !nheld) {     /* a ratchet's second, third and fourth */
            if (step_pos * (int32_t)rat_n >= step_len * (int32_t)rat_k)
                rat_tick();
            if (rat_k < rat_n) {
                left = (step_len * (int32_t)rat_k + (int32_t)rat_n - 1) / (int32_t)rat_n - step_pos;
                if (left < m)
                    m = left;
            }
        }
        left = step_len - step_pos;
        if (left < m)
            m = left;
        if (roll_on) {
            left = (int)((rp_next - rp_clock) * (float)step_len) + 1;
            if (left < m)
                m = left;
        }
        if (trp) {
            left = (int)(trp_at - (float)(trp_base + step_pos)) + 1;
            if (left < m)
                m = left;
        }
        if (m < 1)
            m = 1;
        time_fill(i, m);
        heads(BL, BRt, i, m);
        step_pos += m;
        i += m;
        if (roll_on && step_len > 0) {
            float d = (float)m / (float)step_len;
            rp_clock += d;
            rp_run += d;
            if (rp_clock >= 48.0f) {
                rp_clock -= 48.0f;
                rp_next -= 48.0f;
            }
        }
    }
    if (in_bus) {                                          /* an input, through the colours, the echo, the room, the tape */
        for (i = 0; i < n; i++) {
            BL[i] += in_bus[i] * in_g;
            BRt[i] += in_bus[i] * in_g;
        }
        in_bus = 0;
    }
    PROF(1);
    colours(BL, BRt, n);
    PROF(2);
    /* what the screen shows */
    {
        head_t *h = &HD[cur];
        pv_ui.run = run;
        pv_ui.keep = kept;
        pv_ui.plain = plain;
        pv_ui.keep_step = (uint8_t)(kept ? (gstep - keep_t + keep_n - 1u) & KM : 0u);
        pv_ui.keep_bars = (uint8_t)(keep_n >> 3);
        pv_ui.fill = (uint8_t)(fill_on || fill_req || fill_run || af_run);
        pv_ui.kit = (uint8_t)cur_kit;
        pv_ui.sect = (uint8_t)cur_sect;
        pv_ui.step = (uint8_t)(gstep & 15u);
        pv_ui.beat = (uint8_t)(run && ((gstep & 1u) == 0u));
        pv_ui.steps = run ? gstep : 0u;
        pv_ui.base_slice = (int8_t)(run ? base_slice() : -1);
        pv_ui.ghost_slice = g_cut_slice;
        pv_ui.dice = ui_dice;
        pv_ui.rat = rat_n;
        pv_ui.key_slice = (int8_t)(nheld ? held[cyc < nheld ? cyc : 0] : -1);
        if (h->on && h->gt > 0.0f) {
            pv_ui.brk = (uint8_t)h->bi;
            pv_ui.slice = ui_slice;
            {
                float u = pl_f(h->pos) / (float)h->len;
                if (h->b->beats == 4) {                    /* one bar, shown twice: the half the slice that sounds is in */
                    int half = (h->slice >> 3) & 1, in = h->slice & 7;
                    if ((in >= 6 && u < 0.25f) || (in <= 1 && u > 0.75f))
                        half ^= 1;                         /* the head is over the bar line before the step says so */
                    u = (u + (float)half) * 0.5f;
                }
                pv_ui.head = (uint16_t)(u * 65535.0f);
            }
            pv_ui.head_fine = ((uint32_t)h->pos.i << 8) | (uint32_t)(h->pos.f * 256.0f);
        } else {
            pv_ui.brk = (uint8_t)cur_brk;
            pv_ui.slice = -1;
        }
        if (run && step_len > 0)                           /* of the two bars, whatever the section's length */
            pv_ui.base = (uint16_t)(((float)base_slice() + (float)step_pos / (float)step_len) * (65535.0f / PV_NSL));
        pv_ui.decodes = n_decodes;
    }
}

/* the room has something in it (or had, in the last eight seconds): worth a core of its own */
int pv_verb_busy(void) { return vb_quiet <= (int)(SR * 8.0f); }

/* the room. Its input is the send of the block before; nothing here is touched by pv_main */
void pv_verb(int n)
{
    const float *in = vb_send[vb_cur ^ 1];
    int i;
    float pk = 0.0f;
    if (n > PV_MAXBLOCK)
        n = PV_MAXBLOCK;
    for (i = 0; i < n; i++)
        if (in[i] > pk)
            pk = in[i];
        else if (-in[i] > pk)
            pk = -in[i];
    if (pk > 0.0002f)
        vb_quiet = 0;
    else if (vb_quiet < (1 << 20))
        vb_quiet += n;
    if (vb_quiet > (int)(SR * 8.0f)) {                     /* nothing in it: nothing to do */
        memset(vb_wl, 0, (size_t)n * sizeof(float));
        memset(vb_wr, 0, (size_t)n * sizeof(float));
        return;
    }
    for (i = 0; i + 1 < n; i += 2) {
        float x = (in[i] + in[i + 1]) * 0.5f, a, y[4], s, ol, orr, e;
        int k, rp;
        /* GATED: the room open for an eighth, a sixteenth or a thirty-second from each hit (the level leaping over
         * its mean), and shut hard after */
        e = x < 0.0f ? -x : x;
        vb_es += (e - vb_es) * 0.002f;
        if (vb_glen) {
            if (vb_refr > 0)
                vb_refr--;
            else if (e > 2.5f * vb_es && e > 0.015f) {
                vb_hold = vb_glen;
                vb_refr = vb_glen / 2 + 64;
            }
            if (vb_hold > 0) {
                vb_hold--;
                vb_gate += (1.0f - vb_gate) * 0.3f;
            } else {
                vb_gate *= 0.95f;
            }
        } else {
            vb_gate += (1.0f - vb_gate) * 0.05f;
        }
        /* two all-passes smear the hit */
        for (k = 0; k < 2; k++) {
            static const int APL[2] = { 157, 419 };
            rp = vb_apw - APL[k];
            if (rp < 0)
                rp += VB_AP;
            a = vb_ap[k][rp];
            s = x + a * 0.6f;
            vb_ap[k][vb_apw] = s;
            x = a - s * 0.6f;
        }
        if (++vb_apw >= VB_AP)
            vb_apw = 0;
        /* four lines; each takes the others' sum less its own (a Householder mix) */
        s = 0.0f;
        for (k = 0; k < 4; k++) {
            rp = vb_w - vb_len[k];
            if (rp < 0)
                rp += VB_N;
            vb_lpz[k] += vb_damp * (vb_line[k][rp] - vb_lpz[k]);
            y[k] = vb_lpz[k];
            s += y[k];
        }
        s *= 0.5f;
        for (k = 0; k < 4; k++)
            vb_line[k][vb_w] = x + (y[k] - s) * vb_fb[k];
        if (++vb_w >= VB_N)
            vb_w = 0;
        a = vb_gate * (vb_glen ? 1.35f : 0.7f);            /* (gated, the room is a big one) */
        ol = (y[0] - y[2] + 0.5f * y[1]) * a;
        orr = (y[1] - y[3] + 0.5f * y[2]) * a;
        vb_wl[i] = (vb_o0l + ol) * 0.5f;
        vb_wl[i + 1] = ol;
        vb_wr[i] = (vb_o0r + orr) * 0.5f;
        vb_wr[i + 1] = orr;
        vb_o0l = ol;
        vb_o0r = orr;
    }
}

/* the tape's speed from here to the next beat: there it is exactly where the beat says. Called every block. */
static void tape_aim(void)
{
    float nominal = tp_spd * tp_per / (2.0f * sps), left, want, err, len = (float)tp_len, lim;
    int32_t nb;
    tp_inc = nominal;
    if (tp_state < PV_TAPE_PLAY || !run)
        return;                                            /* stopped, the loop runs on by itself */
    left = (float)(step_len - step_pos) + ((gstep & 1u) ? 0.0f : sps * (1.0f - swing));   /* to the next beat */
    if (left < 1.0f)
        left = 1.0f;
    nb = ((int32_t)(gstep >> 1) + 1 - tp_beat0) % (tp_beats * 2);
    if (nb < 0)
        nb += tp_beats * 2;
    want = tp_pos0 + (float)nb * tp_spd * tp_per;
    want -= len * (float)(int32_t)(want / len);
    if (want < 0.0f)
        want += len;
    err = want - pl_f(tp_pos) - nominal * left;            /* how far off it would land */
    err -= len * (float)(int32_t)(err / len);
    if (err > len * 0.5f)
        err -= len;
    if (err < -len * 0.5f)
        err += len;
    if (err > tp_per * 0.25f || err < -tp_per * 0.25f) {   /* far off (PLAY, a new SPEED): it goes there, through a dip */
        tp_pos = pl_at(want - nominal * left, tp_len);
        tp_dip = 0.0f;
        return;
    }
    lim = (nominal < 0.0f ? -nominal : nominal) * 0.03f;   /* else it leans that way, 3 % at most */
    err /= left;
    tp_inc = nominal + (err > lim ? lim : err < -lim ? -lim : err);
}
/* the loop's place is given, here and now: the beat's count starts from it */
static void tape_anchor(void)
{
    float into = run ? (float)(beat_off + step_pos) / (2.0f * sps) : 0.0f;
    tp_beat0 = run ? (int32_t)(gstep >> 1) : 0;
    tp_pos0 = pl_f(tp_pos) - into * tp_spd * tp_per;
    tp_spd_was = tp_spd;
}

/* the tape loop: one sample of it; live is what it hears */
static inline float tape_step(float live)
{
    float out, a, b;
    int ia, ib, ja, jb;
    if (tp_state == PV_TAPE_EMPTY || tp_state == PV_TAPE_WAIT) {
        tp_acc += live;
        if (++tp_cnt >= tp_div) {
            tp_buf[tp_w] = mu_enc((int)(f_clamp(tp_acc / (float)tp_div, -1.0f, 1.0f) * 32000.0f));
            if (++tp_w >= TP_N)
                tp_w = 0;
            if (tp_fill < TP_N)
                tp_fill++;
            tp_cnt = 0;
            tp_acc = 0.0f;
            if (tp_state == PV_TAPE_WAIT && tp_fill >= tp_len && tp_len > 64) {   /* the bars are there: it is a loop */
                static const uint8_t BARS[3] = { 1, 2, 4 };
                tp_org = tp_w - tp_len;
                if (tp_org < 0)
                    tp_org += TP_N;
                tp_pos.i = 0;
                tp_pos.f = 0.0f;
                tp_beats = BARS[ival(P_BARS)] * 4;
                tp_per = (float)tp_len / (float)tp_beats;
                tp_state = PV_TAPE_PLAY;
                tp_lp = 0.0f;
                tp_dip = 1.0f;
                tape_anchor();
                tape_aim();
            }
        }
        return 0.0f;
    }
    ia = tp_pos.i;
    ib = ia + 1 >= tp_len ? 0 : ia + 1;
    ja = tp_org + ia;
    if (ja >= TP_N)
        ja -= TP_N;
    jb = tp_org + ib;
    if (jb >= TP_N)
        jb -= TP_N;
    a = (float)MU[tp_buf[ja]];
    b = (float)MU[tp_buf[jb]];
    out = (a + (b - a) * tp_pos.f) * (1.0f / 32000.0f);
    if (tp_state == PV_TAPE_ADD) {                         /* a layer: what sounds joins what is there */
        if (ia != tp_last) {
            if (tp_last >= 0 && tp_dub_n) {
                float v = tp_dub_acc / (float)tp_dub_n;
                int j = tp_last, dir = tp_inc < 0.0f ? -1 : 1, guard = 0;
                while (j != ia && guard++ < 4) {           /* every sample the tape passed, also at DOUBLE */
                    int q = tp_org + j;
                    float old;
                    if (q >= TP_N)
                        q -= TP_N;
                    old = (float)MU[tp_buf[q]] * (1.0f / 32000.0f);
                    tp_buf[q] = mu_enc((int)(f_clamp(old * (1.0f - tp_fade) + v, -1.0f, 1.0f) * 32000.0f));
                    j += dir;
                    if (j >= tp_len)
                        j = 0;
                    else if (j < 0)
                        j = tp_len - 1;
                    if (--tp_left <= 0) {                  /* once round: the layer is on */
                        tp_state = PV_TAPE_PLAY;
                        break;
                    }
                }
            }
            tp_last = ia;
            tp_dub_acc = 0.0f;
            tp_dub_n = 0;
        }
        tp_dub_acc += live;
        tp_dub_n++;
    }
    pl_move(&tp_pos, tp_inc, tp_len);
    tp_dip += (1.0f - tp_dip) * 0.01f;
    tp_lp += (out - tp_lp) * (tp_div <= 2 ? 0.75f : tp_div <= 4 ? 0.5f : 0.3f);
    return tp_lp * tp_level * tp_dip;
}

void pv_end(float *l, float *r, int n)
{
    int i;
    float pk = 0.0f, rel = f_coef(0.09f);
    if (n > PV_MAXBLOCK)
        n = PV_MAXBLOCK;
    /* the tape's rate: the slowest that still holds BARS in its memory; a change of it starts the run-in again */
    {
        static const uint8_t D[8] = { 2, 3, 4, 6, 8, 12, 16, 24 };
        static const uint8_t BARS[3] = { 1, 2, 4 };
        float need = (float)BARS[ival(P_BARS)] * 8.0f * sps;
        int d = 24, k;
        for (k = 0; k < 8; k++)
            if (need / (float)D[k] <= (float)(TP_N - 2)) {
                d = D[k];
                break;
            }
        if (tp_state == PV_TAPE_EMPTY || tp_state == PV_TAPE_WAIT) {
            int want = (int)(need / (float)d + 0.5f);
            if (d != tp_div || want != tp_len) {
                tp_div = d;
                tp_len = want;
                tp_fill = 0;
                tp_cnt = 0;
                tp_acc = 0.0f;
            }
        }
    }
    if (tp_state >= PV_TAPE_PLAY) {
        if (tp_spd != tp_spd_was)                          /* a new SPEED: from where the loop is now */
            tape_anchor();
        tape_aim();
    }
    for (i = 0; i < n; i++) {
        float a = BL[i] + vb_wl[i], b = BRt[i] + vb_wr[i], t, e, g;
        t = tape_step((a + b) * 0.5f);
        a += t;
        b += t;
        /* the limiter: both sides together, fast down, slow back; then a soft ceiling */
        e = a < 0.0f ? -a : a;
        if (b > e)
            e = b;
        else if (-b > e)
            e = -b;
        if (e > lim_env)
            lim_env += (e - lim_env) * 0.25f;
        else
            lim_env = rest(lim_env + (e - lim_env) * rel);
        g = lim_env > 0.7f ? 0.7f / lim_env : 1.0f;
        a = f_tanh(a * g * 1.25f) * 0.97f;
        b = f_tanh(b * g * 1.25f) * 0.97f;
        l[i] = a;
        r[i] = b;
        e = a < 0.0f ? -a : a;
        if (e > pk)
            pk = e;
    }
    pv_ui.peak = (uint16_t)(pk * 1000.0f);
    pv_ui.tape = (uint8_t)tp_state;
    pv_ui.tape_div = (uint8_t)tp_div;
    pv_ui.tape_pos = (uint16_t)(tp_len > 0 && tp_state >= PV_TAPE_PLAY ? pl_f(tp_pos) * 65535.0f / (float)tp_len : 0.0f);
}

/* ================================================================ the start ====================================== */
void pv_init(const uint8_t *bank, float sr)
{
    const pv_bank_hdr_t *hd = (const pv_bank_hdr_t *)(const void *)bank;
    int i;
    SR = sr;
    ISR = 1.0f / sr;
    for (i = 0; i <= 1024; i++) {                          /* a sine by its series, a quarter at a time */
        int qd = (i >> 8) & 3, rr = i & 255;
        float x = (float)((qd & 1) ? 256 - rr : rr) * (1.5707963f / 256.0f), x2 = x * x;
        float y = x * (1.0f - x2 * (1.0f / 6.0f - x2 * (1.0f / 120.0f - x2 * (1.0f / 5040.0f - x2 * (1.0f / 362880.0f - x2 * (1.0f / 39916800.0f))))));
        SIN[i] = (qd & 2) ? -y : y;
    }
    top_init();
    for (i = 0; i < 256; i++) {                            /* mu-law back to 16 bits */
        int u = ~i & 255, s = (((u & 0x0F) << 3) + 0x84) << ((u >> 4) & 7);
        s -= 0x84;
        MU[i] = (int16_t)((u & 0x80) ? -s : s);
    }
    BK = bank;
    NB = hd->nbreaks;
    NK = hd->nkits;
    BR = (const pv_brk_t *)(const void *)(bank + sizeof(pv_bank_hdr_t));
    KT = (const pv_kit_t *)(const void *)(BR + NB);
    {
        int16_t v[P_COUNT];
        pv_defaults(v);
        pv_fix(v);
        for (i = 0; i < P_COUNT; i++)
            pv_val[i] = v[i];
    }
    for (i = 0; i < FX_COUNT; i++)
        for (int k = 0; k < 3; k++)
            fx_p[i][k] = pv_fxp[i][k].def;
    for (i = 0; i < PV_NKEYS; i++)
        pv_press[i] = PV_NOPRESS;
    key_n = 0;
    memset(key_seq, 0, sizeof key_seq);
    lfo_step = 0;
    for (i = 0; i < NHEAD; i++) {
        memset(&HD[i], 0, sizeof HD[i]);
        for (int k = 0; k < NCH; k++)
            HD[i].tag[k] = -1;
        HD[i].b = &BR[0];
        HD[i].len = (int32_t)BR[0].len;
    }
    run = 0;                                               /* (everything, not only what a power-on left at zero:
                                                            * the simulator starts the engine again in one process) */
    nheld = cyc = 0;
    carry_slice = -1;
    ev_w[0] = ev_r[0] = ev_w[1] = ev_r[1] = 0;
    cur_kit = cur_sect = 0;
    cur_brk = KT[0].sec[0];
    scene_ptr = 0;
    memset(key_held, 0, sizeof key_held);
    do_reset();
    tape_wipe();
    memset((void *)&pv_ui, 0, sizeof pv_ui);
    pv_ui.slice = pv_ui.base_slice = pv_ui.ghost_slice = pv_ui.key_slice = -1;
    step_pos = 0;
    step_len = (int32_t)sps;
}
