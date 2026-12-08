/* PIKOVIBE for the FM-1 - the bank's layout (fm1/tools/prep_bank.py writes it, fm1/bank/bank.bin).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * A kit is one set of drums at one tempo: up to four grooves (A to D) and up to two fills. Each of those is a section:
 * a loop of two bars cut into 16 eighth-note slices, or of one bar (a fill, or a groove kept once and played twice)
 * cut into 8, mono IMA ADPCM (one nibble a sample, the low nibble first), with the decoder's state kept every PV_CK
 * samples so that any slice is decoded straight from the flash.
 * The file: the header, every section's pv_brk_t, every kit's pv_kit_t, then the marks and the sound. */
#pragma once
#include <stdint.h>

#define PV_CK_SHIFT 10
#define PV_CK (1u << PV_CK_SHIFT)
#define PV_NSL 16
#define PV_ENV_N 120

typedef struct {
    char     magic[4];                   /* "PVB2" */
    uint16_t nbreaks;                    /* sections, every kit's in a row */
    uint16_t ck_shift;                   /* PV_CK_SHIFT */
    uint32_t size;
    uint16_t nkits;
    uint16_t reserved;
} pv_bank_hdr_t;

typedef struct {
    char     name[12];
    uint32_t adpcm_off;                  /* from the bank's start */
    uint32_t len;                        /* samples */
    uint32_t ck_off;                     /* pv_ck_t[nck] */
    uint16_t rate;                       /* Hz */
    uint16_t bpm10;                      /* the tempo it was played at, in tenths */
    uint16_t nck;
    uint8_t  beats;                      /* 8: two bars. 4: one bar, and slices 8..15 are slices 0..7 again */
    uint8_t  flags;                      /* PV_BRK_FILL */
    uint32_t hit[PV_NSL];                /* each slice's start, on its drum hit (one bar: 8..15 are len further on) */
    uint8_t  kind[PV_NSL];               /* 0 rest, 1 kick, 2 snare, 3 hat */
    uint8_t  weight[PV_NSL];             /* how loud the slice is, 0..255 */
    uint8_t  env[PV_ENV_N];              /* the outline for the screen */
    uint8_t  pad[8];
} pv_brk_t;

#define PV_BRK_FILL 1u
#define PV_KIT_NSEC 4
#define PV_KIT_NFILL 2

typedef struct {
    char     name[12];
    uint8_t  nsec, nfill;
    uint8_t  sec[PV_KIT_NSEC];           /* its grooves' places among the sections, A first */
    uint8_t  fill[PV_KIT_NFILL];
    uint16_t bpm10;                      /* the tempo it was played at, in tenths */
    uint16_t reserved;
} pv_kit_t;

typedef struct {
    int16_t pred;
    uint8_t index;
    uint8_t zero;
} pv_ck_t;

enum { PV_KIND_REST, PV_KIND_KICK, PV_KIND_SNARE, PV_KIND_HAT };

/* the bank the firmware carries (pv_bank_data.c, made from bank.bin by fm1/build.sh) */
extern const uint8_t pv_bank_data[];
extern const uint32_t pv_bank_size;
