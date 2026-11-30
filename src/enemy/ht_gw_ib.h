/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Indoor dry boxes: file format, records and the shader block layout.
 */
#ifndef HT_GW_IB_H
#define HT_GW_IB_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_IB_FILE "ht_indoor_boxes.txt"
#define HT_GW_IB_RSV_OFFSET 4480u     /* 4480..4607: reserved (shadPS4 port), untouched */
#define HT_GW_IB_OFFSET 4608u         /* the first record */
#define HT_GW_IB_LIMIT 8192u
#define HT_GW_IB_REC_BYTES 96u
#define HT_GW_IB_SEND 32              /* records per frame */
#define HT_GW_IB_PER_MAP 256
#define HT_GW_IB_TOTAL 1024
#define HT_GW_IB_PLANES 4
#define HT_GW_IB_RANGE 100.0f         /* m from the drawn eye to the box */
#define HT_GW_IB_SOFT 0.25f
#define HT_GW_IB_MAX_FILE (4u << 20)  /* bytes; a bigger file is ignored */
#define HT_GW_IB_NMAPS 14

typedef struct HtGwIbRec {
    float cx, cy, cz, cos_yaw;     /* +0  (as HtGwBox) */
    float hx, hy, hz, sin_yaw;     /* +16 */
    float pl[HT_GW_IB_PLANES][4];  /* +32 nx ny nz d; unused (0, 0, 0, -1) */
} HtGwIbRec;
typedef char ht_gw_ib_rec_is_96[sizeof(HtGwIbRec) == HT_GW_IB_REC_BYTES ? 1 : -1];
typedef char ht_gw_ib_fits[(HT_GW_IB_OFFSET + HT_GW_IB_SEND * HT_GW_IB_REC_BYTES <= HT_GW_IB_LIMIT && HT_GW_IB_OFFSET % 16u == 0u &&
                            HT_GW_IB_RSV_OFFSET + 128u == HT_GW_IB_OFFSET) ? 1 : -1];

typedef struct HtGwIbBox {
    char id[32];
    int map;                       /* index in HT_GW_IB_MAPS */
    float c[3], h[3];
    float yaw;                     /* degrees, as written */
    float cos_yaw, sin_yaw;        /* (float)cos / sin of yaw (computed in double) */
    unsigned flags;                /* 1 ground, 2 enemy */
    int np;
    float pl[HT_GW_IB_PLANES][4];
    int line;                      /* 1-based line in the file */
} HtGwIbBox;

typedef struct HtGwIbSet {
    HtGwIbBox* box;                /* malloc'd, n rows (NULL when n is 0) */
    int n;
    int per_map[HT_GW_IB_NMAPS];
    uint32_t crc;                  /* the computed crc32 */
    int crc_given;
    int ground;                    /* boxes with flag 1 */
} HtGwIbSet;

extern const char* const HT_GW_IB_MAPS[HT_GW_IB_NMAPS];
int ht_gw_ib_map_index(const char* map);                 /* -1: not known */
uint32_t ht_gw_ib_crc32(const void* p, size_t n);        /* zlib crc32 */

/* Parses and checks the whole text (n bytes). 0 ok (*out filled, free with ht_gw_ib_free); else nonzero, *out empty,
 * *bad_line the 1-based line (0: the file as a whole) and why the reason. */
int ht_gw_ib_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n);
void ht_gw_ib_free(HtGwIbSet* s);

void ht_gw_ib_record(const HtGwIbBox* b, HtGwIbRec* r);
float ht_gw_ib_dist2(const HtGwIbBox* b, const float p[3]);
unsigned ht_gw_ib_pick(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range,
                       HtGwIbRec rec[HT_GW_IB_SEND], int idx[HT_GW_IB_SEND], unsigned* sent);
/* The shader's indoor dryness at p over n records, in float32 in the shader's order (CPU reference of HTGW-WET-13's block). */
float ht_gw_ib_dry(const HtGwIbRec* rec, unsigned n, const float p[3]);

#ifdef __cplusplus
}
#endif
#endif
