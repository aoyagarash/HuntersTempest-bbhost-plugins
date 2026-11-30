/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shelter layer for enemies, corpses and objects: shader pieces and offsets.
 */
#ifndef HT_EW_SH_H
#define HT_EW_SH_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HT_EW_SH_ID "HTEW-SH-1"
#define HT_EW_SH_PAR_AT 7568u
#define HT_EW_SH_PAR_BYTES 80u
#define HT_EW_SH_O30A_AT 7632u
#define HT_EW_SH_WIN_AT 8720u     /* the ground's window (51264 bytes) 528 bytes higher: 8720..59983 */
#define HT_EW_SH_DELTA 528u       /* 8720 - the ground's 8192 */
#define HT_EW_SH_CHAR_EPS 0.15f

typedef struct HtEwShPar {
    float epsTopWall, epsChar, floorMargin, splitSoft; /* 7568 */
    float band, farFade, rule1f, pad0;                 /* 7584 */
    float mode, seq, pad1, pad2;                       /* 7600 */
    float mapnum, over2, crc16, load;                  /* 7616 */
    uint32_t o30lo, o30hi, o30seq, o30slot;
} HtEwShPar;
typedef char ht_ew_sh_par_size[sizeof(HtEwShPar) == HT_EW_SH_PAR_BYTES ? 1 : -1];
typedef char ht_ew_sh_layout[(HT_EW_SH_PAR_AT >= 7568u && HT_EW_SH_PAR_AT + HT_EW_SH_PAR_BYTES <= 7680u && HT_EW_SH_WIN_AT >= 8720u &&
                              HT_EW_SH_O30A_AT == HT_EW_SH_PAR_AT + 64u && offsetof(HtEwShPar, o30lo) == 64u &&
                              HT_EW_SH_WIN_AT + 51264u <= 65536u && HT_EW_SH_WIN_AT % 16u == 0u && HT_EW_SH_PAR_AT % 16u == 0u &&
                              HT_EW_SH_DELTA == HT_EW_SH_WIN_AT - 8192u)
                                 ? 1
                                 : -1];

typedef char ht_ew_sh_free_tail[(59984u + 80u == 60064u && HT_EW_SH_WIN_AT + 51264u == 59984u) ? 1 : -1];

char* ht_ew_sh_ps(const char* text, char* why, size_t why_n);
/* The text with the 4 pieces taken out (malloc'd), or NULL when it does not hold each of them exactly once (for the tests). */
char* ht_ew_sh_ps_strip(const char* text);
const char* ht_ew_sh_piece(int k);
#ifdef __cplusplus
}
#endif
#endif
