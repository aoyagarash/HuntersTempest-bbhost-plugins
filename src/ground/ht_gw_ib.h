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
#define HT_GW_IB_BYTES 3072u
#define HT_GW_IB_PACK_BYTES 3008u
#define HT_GW_IB_TABLE 7616u
#define HT_GW_IB_END 7680u
#define HT_GW_IB_LIMIT 8192u          /* the shelter window starts here */
#define HT_GW_IB_REC_BYTES 32u
#define HT_GW_IB_PLANE_BYTES 16u
#define HT_GW_IB_SEND 64
#define HT_GW_IB_PER_MAP 256
#define HT_GW_IB_TOTAL 1024
#define HT_GW_IB_PLANES 4
#define HT_GW_IB_RANGE 100.0f         /* m from the drawn eye to the box */
#define HT_GW_IB_SOFT 0.25f
#define HT_GW_IB_MAX_FILE (4u << 20)  /* bytes; a bigger file is ignored */
#define HT_GW_IB_NMAPS 14
#define HT_GW_IB_TINY_M3 2.0f
#define HT_GW_IB_DEEP_M 8.0f

typedef struct HtGwIbRec {
    float cx, cy, cz, cos_yaw;     /* +0  (as HtGwBox) */
    float hx, hy, hz, sin_yaw;     /* +16 |hx| |hy| |hz| the half sizes; their sign bits = np bits 0, 1, 2 */
} HtGwIbRec;
typedef char ht_gw_ib_rec_is_32[sizeof(HtGwIbRec) == HT_GW_IB_REC_BYTES ? 1 : -1];
typedef char ht_gw_ib_fits[(HT_GW_IB_OFFSET + HT_GW_IB_BYTES == HT_GW_IB_END && HT_GW_IB_END <= HT_GW_IB_LIMIT &&
                            HT_GW_IB_PACK_BYTES + HT_GW_IB_SEND == HT_GW_IB_BYTES && HT_GW_IB_OFFSET + HT_GW_IB_PACK_BYTES == HT_GW_IB_TABLE &&
                            HT_GW_IB_OFFSET % 16u == 0u && HT_GW_IB_RSV_OFFSET + 128u == HT_GW_IB_OFFSET) ? 1 : -1];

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

typedef struct HtGwIbPick {
    unsigned inrange;              /* candidates: flag 1, an allowed map, within range */
    unsigned sent;                 /* records (n) */
    unsigned planes;               /* planes in the pool (P) */
    unsigned pack;                 /* 32 n + 16 P (<= 3008) */
    unsigned bytes;                /* the call at 4608: 3072 (records, planes, zeros, the table) when n > 0, else 0 */
    unsigned in_view, sent_in_view;/* candidates / records in the view (0 without one) */
    unsigned minor, sent_minor;    /* candidates / records counted minor */
    unsigned not_cap;              /* not sent: after 64 records */
    unsigned not_pool;             /* not sent: their planes did not fit */
    int have_view;
    int idx[HT_GW_IB_SEND];        /* the records' boxes (index in the set), record order; -1 after the last */
    unsigned char tier[HT_GW_IB_SEND]; /* bit 0: not in the view, bit 1: minor */
    int first_left;
    unsigned char first_left_tier;
    unsigned char data[HT_GW_IB_BYTES]; /* the bytes at 4608..7679 */
} HtGwIbPick;

extern const char* const HT_GW_IB_MAPS[HT_GW_IB_NMAPS];
int ht_gw_ib_map_index(const char* map);                 /* -1: not known */
uint32_t ht_gw_ib_crc32(const void* p, size_t n);        /* zlib crc32 */

/* Parses and checks the whole text (n bytes). 0 ok (*out filled, free with ht_gw_ib_free); else nonzero, *out empty,
 * *bad_line the 1-based line (0: the file as a whole) and why the reason. */
int ht_gw_ib_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n);
int ht_gw_wb_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n);
void ht_gw_ib_free(HtGwIbSet* s);

void ht_gw_ib_record(const HtGwIbBox* b, HtGwIbRec* r);
float ht_gw_ib_dist2(const HtGwIbBox* b, const float p[3]);   /* squared distance to the box (planes not counted; 0 inside) */
int ht_gw_ib_vp_ok(const float vp[16]);
int ht_gw_ib_in_view(const HtGwIbBox* b, const float vp[16]);
int ht_gw_ib_is_auto(const HtGwIbBox* b);
int ht_gw_ib_minor(const HtGwIbBox* b, const float at[3]);
unsigned ht_gw_ib_pick(const HtGwIbSet* s, const float at[3], const float* vp, const unsigned char allowed[HT_GW_IB_NMAPS],
                       float range, HtGwIbPick* out);
/* The shader's indoor dryness at p over the n records of `data` (the 3072 bytes at 4608), in float32 in HTGW-WET-16's order. */
float ht_gw_ib_dry(const unsigned char* data, unsigned n, const float p[3]);
float ht_gw_ib_dry_box(const HtGwIbBox* b, const float p[3]); /* one box alone, as the shader */

#ifdef __cplusplus
}
#endif
#endif
