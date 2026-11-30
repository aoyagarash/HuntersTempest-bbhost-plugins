/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Wet boxes: file format, records and shader lines.
 */
#ifndef HT_GW_WB_H
#define HT_GW_WB_H
#include "ht_gw_ib.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_WB_FILE "ht_wet_boxes.txt"
#define HT_GW_WB_SEND 32              /* records per frame */
#define HT_GW_WB_RANGE 100.0f         /* m from the drawn eye to the box */
#define HT_GW_WB_HDR_OFFSET 4316u     /* HtGwSheen.s[2]: nw + 64 x (W - 4608) / 16 */
#define HT_GW_WB_FLAG_FLOOR 1u
#define HT_GW_WB_FLAG_ENEMY 2u        /* reserved */
#define HT_GW_WB_FLAG_WALLS 8u        /* walls only */

typedef struct HtGwWbPick {
    unsigned inrange;              /* candidates: flag 1 or 8, an allowed map, within range */
    unsigned sent;                 /* records (nw) */
    unsigned planes;               /* planes (Pw) */
    unsigned start;                /* the pool offset of the block (= pack_dry), bytes after 4608 */
    unsigned bytes;                /* 32 nw + 16 Pw */
    unsigned walls_only;           /* records with flag 8 */
    unsigned not_cap;              /* not sent: after 32 */
    unsigned not_pool;             /* not sent: no room left in the pool */
    int idx[HT_GW_WB_SEND];        /* the records' boxes (index in the set), -1 after the last */
    int first_left;                /* the nearest candidate not sent (-1: none) */
    float hdr;                     /* the float for 4316 (0 when nw is 0) */
    unsigned char data[HT_GW_IB_PACK_BYTES]; /* the block's bytes (bytes of them), for pool offset `start` */
} HtGwWbPick;

/* the 32-byte record of a wet box (np in the hx / hy / hz sign bits, cos >= 0 with the flag-8 bit in its sign) */
void ht_gw_wb_record(const HtGwIbBox* b, HtGwIbRec* r);
unsigned ht_gw_wb_pick(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range, unsigned pool_used,
                       HtGwWbPick* out);
void ht_gw_wb_eval(const unsigned char* pool, float hdr, const float p[3], float* wbw, float* wbf);
float ht_gw_wb_down(float up);

char* ht_gw_wb_text(const char* text, char* why, size_t why_n);

#ifdef __cplusplus
}
#endif
#endif
