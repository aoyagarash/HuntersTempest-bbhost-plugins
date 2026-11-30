/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Indoor dry boxes for enemies: pick and index handling.
 */
#ifndef HT_EW_IB_H
#define HT_EW_IB_H
#include <stddef.h>
#include <stdint.h>

#include "ht_gw_ib.h"
#include "ht_ib64.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HT_EW_IB_FLAG 2u              /* the enemy flag of ht_indoor_boxes.txt */
#define HT_EW_IB_AT 4480u             /* header */
#define HT_EW_IB_REC_AT 4496u         /* record 0 */
#define HT_EW_IB_MAX 64u
#define HT_EW_IB_LAYOUT 2u
#ifdef HT_TEST_OLDNAME
#define HT_EW_IB_GROUND "ht_ground_wet_debug" /* the folder name below <data>\plugins */
#else
#define HT_EW_IB_GROUND "hunters_tempest_wet"
#endif
#define HT_EW_IB_MAXNB 7              /* index.txt neighbours read per map (= ground-wet's HT_GW_SH_MAX_FILES - 1) */
#define HT_EW_IB_MAXIDX 32            /* index.txt lines (= ground-wet's SH_MAX_INDEX) */

typedef HtIb64Region HtEwIb;
typedef struct HtEwIb9 {
    uint32_t count, gen, layout, flag;  /* 4480 */
    HtGwIbRec rec[HT_GW_IB_SEND];       /* 4496 + 96 j */
} HtEwIb9;
typedef char ht_ew_ib_rec_at[offsetof(HtEwIb, w) == HT_EW_IB_REC_AT - HT_EW_IB_AT ? 1 : -1];
typedef char ht_ew_ib_size[sizeof(HtEwIb) == 16u + 96u * 32u && sizeof(HtEwIb) == sizeof(HtEwIb9) ? 1 : -1];   /* the same 3088 bytes */
typedef char ht_ew_ib_fits[(HT_EW_IB_AT % 16u == 0u && HT_EW_IB_AT >= 4464u && HT_EW_IB_AT + sizeof(HtEwIb) <= 8192u) ? 1 : -1];
typedef char ht_ew_ib_max_is_64[HT_EW_IB_MAX == HT_IB64_MAX ? 1 : -1];

/* ground-wet's ht_gw_ib_pick with the flag test `(b->flags & flag) != 0` in place of `& 1` (the rest line for line) */
unsigned ht_ew_ib_pick(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range, unsigned flag,
                       HtGwIbRec rec[HT_GW_IB_SEND], int idx[HT_GW_IB_SEND], unsigned* sent);
/* boxes of the set with that flag */
int ht_ew_ib_with_flag(const HtGwIbSet* s, unsigned flag);

typedef struct HtEwIbIdx {
    char map[16];
    char nb[HT_EW_IB_MAXNB][16];
    int nnb;
} HtEwIbIdx;
/* parses the whole text (one line at a time, as fgets with a 512-byte buffer does there) into idx[] (at most HT_EW_IB_MAXIDX);
 * returns the count */
int ht_ew_ib_index_parse(const char* text, size_t n, HtEwIbIdx idx[HT_EW_IB_MAXIDX]);
void ht_ew_ib_mapname(uint32_t block, char out[16]);
/* the maps whose boxes count for `block`: its map and its index neighbours (ground-wet's ib_maps_for); returns how many */
int ht_ew_ib_allowed(uint32_t block, const HtEwIbIdx* idx, int nidx, unsigned char allowed[HT_GW_IB_NMAPS]);
#ifdef __cplusplus
}
#endif
#endif
