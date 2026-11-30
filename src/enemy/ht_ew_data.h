/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shader data layout of the enemy plugin.
 */
#ifndef HT_EW_DATA_H
#define HT_EW_DATA_H
#include <stddef.h>
#include <stdint.h>

#define HT_EW_LAYOUT 2u
#define HT_EW_MAX_BOXES 128u     /* = ground-wet's HT_GW_MAX_BOXES */
#define HT_EW_FLAG_PLAYER 1u     /* the player capsule (4128 / 4144) is valid: an exclusion */
#define HT_EW_VIEW_OFF 0u
#define HT_EW_VIEW_TINT 1u
#define HT_EW_VIEW_WET 2u
#define HT_EW_BOX_AT 32u
#define HT_EW_PLAYER_AT 4128u
#define HT_EW_POST_AT 4160u
#define HT_EW_INFO_AT 4176u
#define HT_EW_DATA_BYTES 4192u

typedef struct HtEwHdr {
    uint32_t count, flags, view, layout;   /* 0 */
    float W, PR, PG, dark;                 /* 16 */
} HtEwHdr;
typedef struct HtEwBox {
    float cx, cy, cz, cos_yaw;
    float hx, hy, hz, sin_yaw;             /* hx < 0: the subtractive box */
} HtEwBox;
typedef struct HtEwTail {
    float player[4];                       /* 4128: feet x, y, z, inner radius */
    float player_h, margin_r, margin_h, edge; /* 4144 */
    float gloss, f0, kb, tint;             /* 4160 */
    float timing, strength, slot, rain;    /* 4176: information */
} HtEwTail;
typedef struct HtEwData {
    HtEwHdr h;
    HtEwBox box[HT_EW_MAX_BOXES];
    HtEwTail t;
} HtEwData;

/* the layout the shader reads */
typedef char ht_ew_hdr_size[sizeof(HtEwHdr) == 32 ? 1 : -1];
typedef char ht_ew_box_size[sizeof(HtEwBox) == 32 ? 1 : -1];
typedef char ht_ew_box_at[offsetof(HtEwData, box) == HT_EW_BOX_AT ? 1 : -1];
typedef char ht_ew_player_at[offsetof(HtEwData, t) == HT_EW_PLAYER_AT ? 1 : -1];
typedef char ht_ew_post_at[offsetof(HtEwData, t) + offsetof(HtEwTail, gloss) == HT_EW_POST_AT ? 1 : -1];
typedef char ht_ew_info_at[offsetof(HtEwData, t) + offsetof(HtEwTail, timing) == HT_EW_INFO_AT ? 1 : -1];
typedef char ht_ew_data_size[sizeof(HtEwData) == HT_EW_DATA_BYTES ? 1 : -1];
typedef char ht_ew_data_small[HT_EW_DATA_BYTES <= 8192u ? 1 : -1];

#define HT_EW_PL_AT 4192u
#define HT_EW_PL_LIST_AT 4208u
#define HT_EW_PL_MAX 32u
#define HT_EW_PL_LAYOUT 1u
#define HT_EW_PL_BYTES 272u
typedef struct HtEwPl {
    uint32_t count, gen, active, layout;   /* 4192 */
    uint32_t t[HT_EW_PL_MAX][2];           /* 4208: T# words 1-2 */
} HtEwPl;
typedef char ht_ew_pl_size[sizeof(HtEwPl) == HT_EW_PL_BYTES ? 1 : -1];
typedef char ht_ew_pl_after[HT_EW_PL_AT >= HT_EW_DATA_BYTES && (HT_EW_PL_AT % 16u) == 0u ? 1 : -1];
typedef char ht_ew_pl_list_at[HT_EW_PL_LIST_AT == HT_EW_PL_AT + 16u ? 1 : -1];
typedef char ht_ew_pl_fits[HT_EW_PL_AT + HT_EW_PL_BYTES <= 8192u ? 1 : -1];
#endif
