/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_ib.h - 0.5.7: the indoor dry boxes of ht_ground_wet_debug (the wet look only; HT's rain-stop boxes stay as they are).
 * Pure C17, no host calls. The file <plugin_dir>\shelter\ht_indoor_boxes.txt (UTF-8 text, LF or CRLF):
 *   line 1:     HTIB 1
 *   box lines:  box <id> <map> <cx> <cy> <cz> <hx> <hy> <hz> <yaw_deg> <flags> <np> [<nx> <ny> <nz> <d>] x np ; <memo>
 *               map "m24_00_00_00" (one of HT_GW_IB_MAPS); flags 1 ground, 2 enemy (0..3); np 0..4 cut planes
 *   last line:  end <count> crc32 <8 hex digits | ->
 *   Also allowed between line 1 and the end line: empty lines and lines starting with '#'. After the end line: empty lines only.
 *   A UTF-8 BOM before line 1 is skipped. The memo after ';' is not read.
 *   crc32 (zlib's) of the text from line 1 to the line before "end", every line ended by one LF (CR removed, BOM not counted).
 * The box test is HT's (ht_boxes.h): d = p - c; u = cos d.x - sin d.z; v = sin d.x + cos d.z (yaw about +Y, the MSB rotation Y in
 * degrees); inside = |u| <= hx, |d.y| <= hy, |v| <= hz. A pixel at world p is dry in a box when it is inside the box AND
 * dot(n, p) - d >= 0 for every plane; soft 0.25 m on every face and plane, outward (1 inside, 0 at 0.25 m outside):
 *   box_soft    = saturate(1 - max(|u| - hx, |v| - hz, |d.y| - hy) * 4)
 *   planes_soft = min over the planes of saturate(1 + (dot(n, p) - d) * 4)           (no plane: 1)
 *   ib          = max over the sent boxes of box_soft * planes_soft
 * 0.5.8.5 (HTGW-WET-16): up to 64 boxes in the same 3072 bytes 4608..7679 (0.5.7..0.5.8.4: 32 records of 96 bytes there):
 *   records  4608 + 32 j, j < n <= 64 (HtGwIbRec): float4 centre, cos(yaw) | float4 half sizes, sin(yaw); the sign bits of the
 *            three half sizes hold the record's plane count np (hx bit 0, hy bit 1, hz bit 2); the size is the absolute value;
 *   planes   4608 + 32 n + 16 k (n xyz, d), k < P: the records' planes in record order; 32 n + 16 P <= 3008;
 *   table    7616 + j (one byte a record): record j's first plane k (read by the shader only inside the box, so a pixel away
 *            from every box runs 0.5.8.4's work per record); the host writes the 3072 bytes 4608..7679 in one call;
 *            7680..8191 (the height-record table) is never written;
 *   n        the count nib in the header pad (16 + 8, the shader's hdr.z), as before.
 * The pick (0.5.8.5): every flag-1 box of an allowed map within `range` of the eye (distance to the box surface) is a
 * candidate; the order is the tier, then the distance, then the file order. Tier 0: in the drawn view (the box grown by the
 * soft 0.25 m against the view's left / right / top / bottom planes and w > 0) and not minor; 1 not in the view, not minor;
 * 2 minor in the view; 3 minor not in the view (minor boxes last). Without a view (no view_proj): tier 0 / 2. Minor = an auto
 * box (id "k" + a digit: the v3d tool's indoor clusters) that is tiny (8 hx hy hz < 2 m^3) or deep below the eye (its top +
 * 0.25 m under the eye's y - 8 m). Taken in that order while n < 64 and 32 (n + 1) + 16 (P + np) <= 3008; a box that does
 * not fit the plane pool is left out whole (not_pool) and the next ones are still tried; after 64, not_cap.
 * 4480..4607 are never written (reserved for the shadPS4 port's enemy values). */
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
#define HT_GW_IB_BYTES 3072u          /* 0.5.8.5: records + planes + the first-plane table, 4608..7679 (one call) */
#define HT_GW_IB_PACK_BYTES 3008u     /* 0.5.8.5: records + planes fit in 4608..7615 */
#define HT_GW_IB_TABLE 7616u          /* 0.5.8.5: 64 bytes, record j's first plane at 7616 + j */
#define HT_GW_IB_END 7680u            /* 0.5.8.5: 7680..8191 is the height-record table (0.5.8.2), never written here */
#define HT_GW_IB_LIMIT 8192u          /* the shelter window starts here */
#define HT_GW_IB_REC_BYTES 32u        /* 0.5.8.5: one record (0.5.7..0.5.8.4: 96) */
#define HT_GW_IB_PLANE_BYTES 16u      /* 0.5.8.5: one plane in the pool */
#define HT_GW_IB_SEND 64              /* 0.5.8.5: records per frame (0.5.7..0.5.8.4: 32) */
#define HT_GW_IB_PER_MAP 256
#define HT_GW_IB_TOTAL 1024
#define HT_GW_IB_PLANES 4
#define HT_GW_IB_RANGE 100.0f         /* m from the drawn eye to the box */
#define HT_GW_IB_SOFT 0.25f           /* m; the shader's literal 4.0f = 1 / 0.25 */
#define HT_GW_IB_MAX_FILE (4u << 20)  /* bytes; a bigger file is ignored */
#define HT_GW_IB_NMAPS 14
#define HT_GW_IB_TINY_M3 2.0f         /* 0.5.8.5: an auto box under 2 m^3 is minor */
#define HT_GW_IB_DEEP_M 8.0f          /* 0.5.8.5: an auto box whose top (+ 0.25 m) is more than 8 m under the eye is minor */

typedef struct HtGwIbRec {         /* 0.5.8.5: 32 bytes at 4608 + 32 i */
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
    int crc_given;                 /* 1: the file's crc matched; 0: "-" (no check) */
    int ground;                    /* boxes with flag 1 */
} HtGwIbSet;

/* 0.5.8.5: one frame's pick and its bytes */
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
    int have_view;                 /* the view was used */
    int idx[HT_GW_IB_SEND];        /* the records' boxes (index in the set), record order; -1 after the last */
    unsigned char tier[HT_GW_IB_SEND]; /* bit 0: not in the view, bit 1: minor */
    int first_left;                /* the first candidate in priority order that was not sent (-1: none) */
    unsigned char first_left_tier;
    unsigned char data[HT_GW_IB_BYTES]; /* the bytes at 4608..7679 */
} HtGwIbPick;

extern const char* const HT_GW_IB_MAPS[HT_GW_IB_NMAPS]; /* "m21_01_00_00" ... the 14 maps of the shelter layer */
int ht_gw_ib_map_index(const char* map);                 /* -1: not known */
uint32_t ht_gw_ib_crc32(const void* p, size_t n);        /* zlib crc32 */

/* Parses and checks the whole text (n bytes). 0 ok (*out filled, free with ht_gw_ib_free); else nonzero, *out empty,
 * *bad_line the 1-based line (0: the file as a whole) and why the reason. */
int ht_gw_ib_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n);
/* fix5: the wet file (ht_gw_wb.h): the same line grammar, line 1 "HTWB 1", flags 0, 1, 2, 3, 8 or 10, no per-map cap */
int ht_gw_wb_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n);
void ht_gw_ib_free(HtGwIbSet* s);

void ht_gw_ib_record(const HtGwIbBox* b, HtGwIbRec* r);       /* 0.5.8.5: the 32-byte record (np in the sign bits) */
float ht_gw_ib_dist2(const HtGwIbBox* b, const float p[3]);   /* squared distance to the box (planes not counted; 0 inside) */
int ht_gw_ib_vp_ok(const float vp[16]);                       /* 0.5.8.5: a usable world-to-clip matrix (finite, a w row) */
int ht_gw_ib_in_view(const HtGwIbBox* b, const float vp[16]); /* 0.5.8.5: the box grown by 0.25 m may touch the view */
int ht_gw_ib_is_auto(const HtGwIbBox* b);                     /* 0.5.8.5: id "k" + a digit */
int ht_gw_ib_minor(const HtGwIbBox* b, const float at[3]);    /* 0.5.8.5: auto and (tiny or deep under the eye) */
/* 0.5.8.5: the pick (the order above) into *out (data: the bytes for 4608). vp NULL or not ht_gw_ib_vp_ok: no view.
 * Returns out->inrange. */
unsigned ht_gw_ib_pick(const HtGwIbSet* s, const float at[3], const float* vp, const unsigned char allowed[HT_GW_IB_NMAPS],
                       float range, HtGwIbPick* out);
/* The shader's indoor dryness at p over the n records of `data` (the 3072 bytes at 4608), in float32 in HTGW-WET-16's order. */
float ht_gw_ib_dry(const unsigned char* data, unsigned n, const float p[3]);
float ht_gw_ib_dry_box(const HtGwIbBox* b, const float p[3]); /* one box alone, as the shader */

#ifdef __cplusplus
}
#endif
#endif
