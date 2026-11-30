/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Up to 64 indoor boxes per camera: view test, order and packing.
 */
#ifndef HT_IB64_H
#define HT_IB64_H
#include <stddef.h>
#include <stdint.h>

#include "ht_gw_ib.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HT_IB64_MAX 64u               /* boxes per frame */
#define HT_IB64_BYTES 3072u
#define HT_IB64_BASE_BYTES 32u
#define HT_IB64_PLANES_BYTES 64u      /* 4 slots of 16 bytes, per box with planes */
#define HT_IB64_WORDS (HT_IB64_BYTES / 4u)
#define HT_IB64_LAYOUT 2u
#define HT_IB64_NPH_SHIFT 16u         /* header .w = flag | (nph << 16) */
#define HT_IB64_VIEW_MARGIN 0.25f
#define HT_IB64_WIDEN 0.0f
#define HT_IB64_TINY_M3 2.0f
#define HT_IB64_UNDER_M 8.0f

typedef struct HtIb64Region {         /* the region as the shader reads it: 16 + 3072 bytes */
    uint32_t count, gen, layout, flag;  /* flag: the flag | (nph << 16) */
    float w[HT_IB64_WORDS];           /* box j: w[8 j .. 8 j + 7]; box j < nph's 4 plane slots from w[8 n + 16 j] */
} HtIb64Region;
typedef char ht_ib64_region_size[sizeof(HtIb64Region) == 16u + HT_IB64_BYTES ? 1 : -1];
typedef char ht_ib64_holds_old[(32u * (HT_IB64_BASE_BYTES + HT_IB64_PLANES_BYTES) == HT_IB64_BYTES &&
                                HT_IB64_MAX * HT_IB64_BASE_BYTES + 64u * 16u == HT_IB64_BYTES) ? 1 : -1];

typedef struct HtIb64View {
    int valid;
    float pl[5][4];                   /* left, right, top, bottom, front: n x y z (unit), d; inside where dot(n, p) + d >= 0 */
} HtIb64View;

typedef struct HtIb64Pick {
    unsigned inrange;                 /* candidates (flag, allowed map, within range) */
    unsigned in_view;                 /* of them in the frustum (all of them when no camera matrix) */
    unsigned low;                     /* of them low (tiny / under the eye auto boxes) */
    unsigned sent, planes, bytes;     /* written: boxes, boxes with planes (nph), 32 sent + 64 nph */
    unsigned not_sent;                /* inrange - sent */
    unsigned over_max;                /* of them left out by the 64 boxes */
    unsigned over_pool;               /* of them left out by the byte budget (the plane slots) */
    unsigned low_sent, view_sent;     /* sent: low ones, in-view ones */
    int view_used;                    /* 1: the frustum ordered them */
    int order[HT_IB64_MAX];           /* the sent boxes in priority order (file indices; -1 after the last) */
    int idx[HT_IB64_MAX];             /* the sent boxes in record order (file indices; -1 after the last) */
    int first_out;                    /* the first box left out (file index; -1: none) */
} HtIb64Pick;

/* the five planes from a world-to-clip matrix (column-major); valid 0 when it is degenerate (all 0, no w row) */
void ht_ib64_view_from_vp(const float vp[16], float widen, HtIb64View* v);
/* 1: the box grown by `margin` m is not fully outside any plane (an invalid view: 1) */
int ht_ib64_in_view(const HtIb64View* v, const HtGwIbBox* b, float margin);
int ht_ib64_is_auto(const HtGwIbBox* b);
/* bit 0 tiny, bit 1 under the eye; 0 for a box that is not an auto box */
unsigned ht_ib64_low(const HtGwIbBox* b, const float eye[3]);

unsigned ht_ib64_pick(const HtGwIbSet* s, const float eye[3], const HtIb64View* view, const unsigned char allowed[HT_GW_IB_NMAPS],
                      float range, unsigned flag, unsigned max_boxes, HtIb64Region* out, HtIb64Pick* info);
unsigned ht_ib64_nph(const HtIb64Region* r);  /* the boxes with planes (min(flag >> 16, count)) */
/* the bytes the region uses (16 + 32 n + 64 nph) */
uint32_t ht_ib64_region_bytes(const HtIb64Region* r);
int ht_ib64_to_rec(const HtIb64Region* r, unsigned j, HtGwIbRec* rec);
float ht_ib64_dry(const HtIb64Region* r, const float p[3]);

#ifdef __cplusplus
}
#endif
#endif
