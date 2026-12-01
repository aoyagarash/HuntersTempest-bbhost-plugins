/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_wb.h - fix5 (2.0.0 + wet boxes, 11-30): the WET boxes of the ground plugin (WETBOX_PROPOSAL_JA.md 6). Pure C17, no host calls.
 * The file <plugin_dir>\shelter\ht_wet_boxes.txt: the dry boxes' grammar (ht_gw_ib.h) with line 1 "HTWB 1"; flags 1 floors and walls,
 * 8 walls only (no up-facing face: no indoor puddles), 2 reserved (enemy: read, no effect), 0 none; 3 = 1 + 2, 10 = 8 + 2; any other
 * value, any bad line, a bad count or crc: the whole file unused (the line number logged). At most 1024 boxes (no per-map cap).
 *
 * Shader data (no new area: the 64 KiB are taken, ht_gw_patch.h / ht_gw_shelter.h / ht_gw_ib.h). The wet block lives in the part of
 * the indoor pool 4608..7615 that THIS FRAME's dry pick leaves free (the dry pick runs first, exactly as fix4, and its bytes are not
 * touched; the wet boxes never push a dry box out):
 *   start W = 4608 + pack_dry (pack_dry = the dry pick's 32 n + 16 P; 0 when no dry box is sent), a multiple of 16;
 *   record i at W + 32 i (i < nw <= 32): float4 centre, +-|cos yaw| | float4 +-|hx|, +-|hy|, +-|hz|, sin yaw - the yaw turned by
 *            180 deg when cos < 0 (the same box), the sign bit of cos = flag 8 (walls only); np in the sign bits of hx, hy, hz as the
 *            dry records (bit 0, 1, 2);
 *   planes   W + 32 nw + 16 k: the records' planes in record order (n xyz, d; wet where dot(n, p) - d >= 0, 0 at 0.25 m outside);
 *   the pick takes boxes while pack_dry + 32 (nw + 1) + 16 (Pw + np) <= 3008 (a box whose planes do not fit is left out whole, the
 *   next ones are still tried); the whole 3072-byte indoor call (4608..7679, the dry table at 7616 unchanged) carries both.
 *   header   4316 (HtGwSheen.s[2], spare and 0 since 0.5.1, the sheen float4's .w that no text reads): the float
 *            nw + 64 x (W - 4608) / 16; 0 = no wet box (and every frame without the wet-box code).
 * The pick: boxes with flag 1 or 8 of the allowed maps (the dry boxes' set: the current map and its index.txt neighbours) within
 * 100 m of the drawn eye (distance to the box surface, planes not counted), nearest first (ties: file order), at most 32.
 * The shader (the texts carry it only when the file was usable at the start): wb = max over the records of box_soft x planes_soft
 * (box_soft = saturate(1 - max(|u| - hx, |v| - hz, |dy| - hy) x 4)), wbw over every record, wbf over the flag-1 records only; both
 * x smoothstep(-0.50, -0.42, up) (never down-facing faces past the Down faces 30 deg angle). Last, after the HT boxes, the indoor
 * dry boxes, the shelter layer and Surface1: floors m = mup' (1 - D (1 - wbf)), walls ww = ... mwl' (1 - D (1 - wbw)) ..., D = the
 * dryness so far (dry (1 - sub)), mup' / mwl' = the masks with Surface1's cut undone by wbf / wbw. */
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
/* The pick into *out for a pool whose first `pool_used` bytes (of 3008) the dry pick holds. Returns out->inrange. */
unsigned ht_gw_wb_pick(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range, unsigned pool_used,
                       HtGwWbPick* out);
/* The shader's two values at p over the 3072 pool bytes (4608..7679) for the header float hdr, in float32 in the text's order:
 * wbw (every record), wbf (flag-1 records only), before the down-face factor. */
void ht_gw_wb_eval(const unsigned char* pool, float hdr, const float p[3], float* wbw, float* wbf);
/* The text's down-face factor smoothstep(-0.50, -0.42, up). */
float ht_gw_wb_down(float up);

/* The texts: inserts the wet-box lines into a text that holds HT's wet function (the floor / wall one of ht_gw_wet.c or its lift
 * twin, or the leaf one). Returns a malloc'd new text, or NULL when an anchor is missing or not unique (why: which). */
char* ht_gw_wb_text(const char* text, char* why, size_t why_n);

#ifdef __cplusplus
}
#endif
#endif
