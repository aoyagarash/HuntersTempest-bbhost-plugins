/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_shelter.h - the shelter layer of ht_ground_wet_debug 0.5.8.2 (C side): the .htws v2 and v3 files (WetShelter data; v3 adds
 * open30 per record, v0582 FORMAT_V3_JA.md) and the runtime window the shader HTGW-WET-15 reads (WetShelter_Plugin_Study_20261122
 * STUDY_JA.md 2.3, 3, D1-D12). Pure C17, no host calls, no allocation outside ht_gw_sh_parse (the file buffer is the caller's
 * malloc, kept by the file; 0.5.8.2: one static candidate list for the height-record table, so not reentrant).
 * 0.5.8.2 (11-24, Astra's cathedral stairs case): a D4-merged dry slot made of records with different open30 no longer carries
 * their largest open30 for every height: the open30 block holds a small table of the slot's height records (where each record
 * ends, the open30 above), and the shader takes the open30 of the record that holds the pixel (the layer's rule). The window
 * bytes (8192..59455) are 0.5.8.1's; the sky bits move from one bit a cell to one bit a 16 m tile (the same values).
 * 0.5.8.2 fix (11-24, the v0582 check's stairs overflow): the table has 81 buckets (324 entries): 49 at 64752 and 32 in the free
 * 7680..8191; an entry sits in one of its two buckets (h1, h2: cuckoo), placed by a shortest move path, so the slots go in
 * strictly nearest first until the table is full (0.5.8.2's first build: 49 buckets, home or next only - an 8.4 m cell lost).
 *
 * Shader data (64 KiB, bbhost.hlsli offsets):
 *   4416 float4  epsTopWall 0.15, epsTopFloor -0.30, floorMargin 0.5, splitSoft 0.25      (every frame, with 0..4415)
 *   4432 float4  band 4 m, far fade 8 m, own-cell rule strength (1 smooth, 0 none), 0
 *   4448 float4  mode (0: no layer - the 0.5.5c-2 lines alone), view, window seq, i30 (0.5.8: 1 = Incidence 30 with open30 data)
 *   4464 float4  information: map number (A*100+B), cells over 2 records, CRC low 16 bits, load result
 *   (mode 0 sends all 64 bytes as zeros)
 *   8192 near window header: float4 x0 z0 cs base, uint4 nx nz cells_at valid    (written only when rebuilt)
 *   8224 far window header  (the same)
 *   8256 near cells 64 x 64 x 8 B, 41024 far cells 48 x 48 x 8 B; 59456..65535 the open30 block (0.5.8.2, 6080 B):
 *   59456 near open30: 1 byte a cell (bits 0-3 slot 0, bits 4-7 slot 1; 0..15 = 0..1)          4096 B
 *   63552 far open30: 4 bits a cell (cell i: byte i / 2, low nibble for even i; bits 0-1 slot 0, 2-3 slot 1; 0..3 = 0..1)  1152 B
 *         (a slot listed in the table below holds the open30 of its LOWEST height record; every other slot: as 0.5.8.1)
 *   64704 tile header float4: x0, z0 of the tile grid (in 16 m tiles, the far window's first), 13, entries in the table   16 B
 *   64720 tile sky bits: tile tx + 13 tz (tx, tz 0..12), uint i / 32, bit i % 32 (1 = open sky counts as reached)          32 B
 *   64752 the height-record table, buckets 0..48 of 81 (4 uint32 each, 0xffffffff empty): bits 0-11 cell, 12 stored slot,
 *         13-14 entry 0..1, 15 far, 16-26 where the record below ends (its c, 1/8 m above base, as the cells), 27-30 open30
 *         above it. An entry sits in bucket h1 = ((key x 2654435761) >> 16) % 81 or h2 = (h1 + 1 + ((key x 2246822519) >> 16)
 *         % 80) % 81 (never h1); the shader reads both as uint4 (fixed counts, no break: its cell loop stays unrolled); a slot
 *         is listed only whole.                                                                                         784 B
 *   7680  (0.5.8.2 fix) buckets 49..80 of the table (bucket b at 7680 + 16 (b - 49)), a third call right after the block  512 B
 *   (the open30 block and 7680..8191 are written only while Incidence 30 is On and the block holds a nonzero bit; 4480..4607
 *   never written; the indoor records end at 7679: 4608 + 32 x 96)
 * A cell = 2 records x 32 bits: c (0-10, 1/8 m above base), span (11-17), wf (18-21, /15), k (22-25), wu (26-28, /7),
 * wl (29-31, /7); ascending c, or descending / y = 0x800 when the cell has more records above the two kept (V2_JA 4.2).
 * The open30 slots follow the two uint32 of the cell as stored (slot 0 = the cell's first uint32). */
#ifndef HT_GW_SHELTER_H
#define HT_GW_SHELTER_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_SH_PARAM_OFFSET 4416u
#define HT_GW_SH_WIN_OFFSET 8192u
#define HT_GW_SH_NEAR_HDR 8192u
#define HT_GW_SH_FAR_HDR 8224u
#define HT_GW_SH_NEAR_CELLS 8256u
#define HT_GW_SH_FAR_CELLS 41024u
#define HT_GW_SH_WIN_END 59456u
#define HT_GW_SH_NEAR_N 64
#define HT_GW_SH_FAR_N 48
#define HT_GW_SH_WIN_BYTES (HT_GW_SH_WIN_END - HT_GW_SH_WIN_OFFSET) /* 51264 */
#define HT_GW_SH_MAX_FILES 8                                       /* the map + up to 7 neighbours (index.txt) */
#define HT_GW_SH_MAX_REC 15
/* 0.5.8: the open30 block (FORMAT_V3_JA.md 4); 0.5.8.2: re-planned after the far values (tile sky bits, the height-record table) */
#define HT_GW_SH_O30_OFFSET 59456u
#define HT_GW_SH_O30_NEAR 59456u
#define HT_GW_SH_O30_FAR 63552u
#define HT_GW_SH_O30_TILE 64704u   /* 0.5.8.2: float4 tile header */
#define HT_GW_SH_O30_TSKY 64720u   /* 0.5.8.2: tile sky bits */
#define HT_GW_SH_O30_ENT 64752u    /* 0.5.8.2: the height-record table */
#define HT_GW_SH_O30_END 65536u
#define HT_GW_SH_O30_BYTES (HT_GW_SH_O30_END - HT_GW_SH_O30_OFFSET) /* 6080: the part at 59456 */
#define HT_GW_SH_O30X_OFFSET 7680u /* 0.5.8.2 fix: the table's buckets 49..80 (free bytes: the indoor records end at 7679) */
#define HT_GW_SH_O30X_BYTES 512u
#define HT_GW_SH_TILE_N 13         /* tiles a side (the far window's 192 m, unaligned: at most 13) */
#define HT_GW_SH_ENT_N 324         /* table entries = 81 buckets x 4 (0.5.8.2 fix; 196 at 64752 + 128 at 7680) */
#define HT_GW_SH_ENT_BUCKETS 81    /* the shader's literals 81u / 80u */
#define HT_GW_SH_ENT_BUCKETS_A 49  /* buckets at 64752 (the shader's literal 49u); the rest at 7680 */
#define HT_GW_SH_ENT_TRY 2         /* buckets an entry may sit in: h1, h2 (cuckoo) */
#define HT_GW_SH_ENT_M1 2654435761u /* h1's multiplier */
#define HT_GW_SH_ENT_M2 2246822519u /* h2's multiplier */
#define HT_GW_SH_NEAR30 900.0      /* (30 m)^2: the log's "not listed within 30 m" */
#define HT_GW_SH_ENT_SEGS 2        /* entries a slot at most (3 height records; above the 2nd boundary: the largest open30 left) */
#define HT_GW_SH_ENT_EMPTY 0xffffffffu
#define HT_GW_SH_CAND_MAX 2048     /* mixed slots a window considers (more: they keep the largest open30, as 0.5.8.1) */
#define HT_GW_SH_O30_SKY_OPEN 1u /* v3 files: open sky (no record holds the point) inside the file's grid counts as reached */

typedef struct HtGwShParams {      /* offset 4416, 64 bytes, every frame */
    float epsTopWall, epsTopFloor, floorMargin, splitSoft; /* 4416 */
    float band, farFade, rule1f, pad0;                     /* 4432 */
    float mode, view, seq, pad1;                           /* 4448 */
    float mapnum, over2, crc16, load;                      /* 4464: information */
} HtGwShParams;

typedef struct HtGwShHdr {         /* 32 bytes */
    float x0, z0, cs, base;
    uint32_t nx, nz, cells_at, valid;
} HtGwShHdr;
typedef struct HtGwShWin {         /* written at 8192, 51264 bytes */
    HtGwShHdr nearh, farh;
    uint32_t ncell[HT_GW_SH_NEAR_N * HT_GW_SH_NEAR_N][2];
    uint32_t fcell[HT_GW_SH_FAR_N * HT_GW_SH_FAR_N][2];
} HtGwShWin;
typedef struct HtGwShO30 {        /* 0.5.8.2: written at 59456 (6080 bytes) and, the fix, ent[196..323] at 7680 (512 bytes) */
    uint8_t nb4[HT_GW_SH_NEAR_N * HT_GW_SH_NEAR_N];        /* 4096: near, 4 bits a slot */
    uint8_t fb2[HT_GW_SH_FAR_N * HT_GW_SH_FAR_N / 2];       /* 1152: far, 2 bits a slot */
    float th[4];                                            /* 16: tile x0, z0 (16 m units), 13, entries */
    uint32_t tsky[8];                                       /* 32: tile sky bits (169 used) */
    uint32_t ent[HT_GW_SH_ENT_N];                           /* 784 + 512: the height-record table, bucket b at ent[4 b] */
} HtGwShO30;
typedef char ht_gw_sh_o30_bytes[(sizeof(HtGwShO30) == HT_GW_SH_O30_BYTES + HT_GW_SH_O30X_BYTES && HT_GW_SH_O30_OFFSET == HT_GW_SH_WIN_END &&
                                 HT_GW_SH_O30_FAR == HT_GW_SH_O30_NEAR + 4096u && HT_GW_SH_O30_TILE == HT_GW_SH_O30_FAR + 1152u &&
                                 HT_GW_SH_O30_TSKY == HT_GW_SH_O30_TILE + 16u && HT_GW_SH_O30_ENT == HT_GW_SH_O30_TSKY + 32u &&
                                 HT_GW_SH_O30_END == HT_GW_SH_O30_ENT + 16u * HT_GW_SH_ENT_BUCKETS_A && HT_GW_SH_O30_END <= 65536u &&
                                 HT_GW_SH_TILE_N * HT_GW_SH_TILE_N <= 256 && HT_GW_SH_ENT_N == 4 * HT_GW_SH_ENT_BUCKETS &&
                                 HT_GW_SH_O30X_BYTES == 16u * (HT_GW_SH_ENT_BUCKETS - HT_GW_SH_ENT_BUCKETS_A) &&
                                 HT_GW_SH_O30X_OFFSET + HT_GW_SH_O30X_BYTES == HT_GW_SH_WIN_OFFSET && HT_GW_SH_O30X_OFFSET % 16u == 0u &&
                                 offsetof(HtGwShO30, ent) + 16u * HT_GW_SH_ENT_BUCKETS_A == HT_GW_SH_O30_BYTES &&
                                 HT_GW_SH_O30_ENT % 16u == 0u && HT_GW_SH_NEAR_N * HT_GW_SH_NEAR_N <= 4096 &&
                                 HT_GW_SH_FAR_N * HT_GW_SH_FAR_N <= 4096)
                                    ? 1
                                    : -1];
typedef char ht_gw_sh_params_is_64[sizeof(HtGwShParams) == 64 ? 1 : -1];
typedef char ht_gw_sh_win_bytes[sizeof(HtGwShWin) == HT_GW_SH_WIN_BYTES ? 1 : -1];
typedef char ht_gw_sh_win_is_51264[HT_GW_SH_WIN_BYTES == 51264u ? 1 : -1];
typedef char ht_gw_sh_cells_at[(HT_GW_SH_NEAR_CELLS == HT_GW_SH_WIN_OFFSET + 64u &&
                                HT_GW_SH_FAR_CELLS == HT_GW_SH_NEAR_CELLS + 8u * HT_GW_SH_NEAR_N * HT_GW_SH_NEAR_N &&
                                HT_GW_SH_WIN_END == HT_GW_SH_FAR_CELLS + 8u * HT_GW_SH_FAR_N * HT_GW_SH_FAR_N && HT_GW_SH_WIN_END <= 65536u)
                                   ? 1
                                   : -1];

typedef struct HtGwShFile {
    char map[16];                  /* "m24_01_00_00" */
    uint8_t* buf;                  /* the whole file (owned) */
    size_t size;
    int32_t x0, z0;                /* m, multiples of 16 */
    int ntx, ntz;
    int32_t yb32;                  /* the records' base height in 1/32 m */
    uint32_t nn, nf, nt, flags, crc;
    const uint32_t* tdir;
    const uint8_t* tiles;          /* nt x 280 bytes: n0 u32, nc u8[256], f0 u32, fc u8[16] */
    const uint8_t* nrec;           /* nn x 8 bytes: c u16, f u16, wf u8, kf u8, wu u8, wl u8 */
    const uint8_t* frec;           /* nf x 8 bytes */
    uint16_t* pre;                 /* nt x 274: near cell starts (257) and far cell starts (17) inside each tile */
    uint32_t ver;                  /* 0.5.8: 2 or 3 */
    uint32_t o30flags;             /* HT_GW_SH_O30_SKY_OPEN for v3 (open cells inside its grid count as reached); 0 for v2 */
    const uint8_t* no30;           /* v3: 4 x nn bytes (floor, upper wall, lower wall, 0) of the near records; NULL for v2 (= 0) */
    const uint8_t* fo30;           /* v3: 4 x nf bytes, the far records'; NULL for v2 */
    uint32_t o30_nonzero;          /* records with open30 > 0 (information) */
    char tool[120];                /* the trailer's first line (information) */
} HtGwShFile;

typedef struct HtGwShStats {
    unsigned cells_rec;            /* near cells with a record in the window */
    unsigned over2;                /* near cells with more than 2 records above the base (2 kept) */
    unsigned over2_far;
    unsigned merged;               /* dry pairs merged (near + far) */
    unsigned from_nb;              /* near cells filled from a neighbour's file */
    unsigned o30_cells;            /* 0.5.8: near cells with a nonzero open30 slot in the window */
    unsigned o30_sky;              /* 0.5.8: near cells with the sky bit */
    unsigned o30_any;              /* 0.5.8: 1 when the open30 block holds any nonzero byte (near or far) */
    unsigned seg_slots;            /* 0.5.8.2: kept slots merged from records of different open30 (near + far) */
    unsigned seg_box;              /* 0.5.8.2: ... of them in cells next to an HT box (the only place open30 is read) */
    unsigned seg_in;               /* 0.5.8.2: ... listed in the table (their height records' open30 used) */
    unsigned seg_ent;              /* 0.5.8.2: table entries used */
    unsigned seg_over;             /* 0.5.8.2: box slots not listed (the table full): the largest open30, as 0.5.8.1 */
    unsigned seg_cut;              /* 0.5.8.2: listed slots with more than 3 height records (above the 2nd boundary: the largest) */
    unsigned sky_bad;              /* 0.5.8.2: cells whose tile sky bit differs from 0.5.8.1's cell bit (must be 0) */
    unsigned seg_over30;           /* 0.5.8.2 fix: ... of seg_over with the cell centre within 30 m of the eye (x, z) */
    unsigned seg_moved;            /* 0.5.8.2 fix: entries moved to their other bucket to make room (information) */
} HtGwShStats;

uint32_t ht_gw_crc32(const void* p, size_t n);
/* Checks the file (STUDY 3.1: magic, version 2 or 3, map name, CRC32 of [128, end), sizes, tile and record ranges; v3 also the
 * open30 header fields, FORMAT_V3_JA.md 2) and builds the per-tile cell starts. Takes `buf` (malloc'd) on success; 0 ok, else a code (why: the reason) and buf untouched. */
int ht_gw_sh_parse(HtGwShFile* f, uint8_t* buf, size_t n, const char* want_map, char* why, size_t why_n);
void ht_gw_sh_free(HtGwShFile* f);
/* The window around (ex, ez) with the record pick height ey: files[0] the map, files[1..] its neighbours in index order (a
 * tile empty or outside in one file is looked up in the next). Merges consecutive dry records (D4), keeps the 2 nearest to
 * ey (V2_JA 4.2), packs both levels. Returns 0. */
int ht_gw_sh_build(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, HtGwShWin* out, HtGwShStats* st);
/* 0.5.8: the same window (byte for byte) and, when o30 is not NULL, the open30 block of the same cells (FORMAT_V3_JA.md 4):
 * the kept records' open30 (a D4 merge keeps the larger), quantized to 4 bits (near) / 2 bits (far), round half up; the sky bit
 * of a cell = bit 0 of o30flags of the file that supplies it (the first with records there, else the first whose grid holds it). */
int ht_gw_sh_build3(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, HtGwShWin* out, HtGwShO30* o30,
                    HtGwShStats* st);
/* 0.5.8.2: build3 with the HT boxes (rows of 8 floats as ht_boxes.h; NULL: every mixed slot counts) and the soft box edge (m):
 * the same window bytes; in the open30 block the slots that D4 merged from records of different open30 (near: 4-bit values,
 * far: 2-bit) and that lie next to a box (soft edge x 1.4143 + 3.457 cells from its footprint) go into the table, nearest to
 * (ex, ez) first, near before far; a listed slot's own value = the open30 of its lowest record. build3 = build4(.., NULL, 0, 0).
 * The fix: each entry goes into h1 or h2, other entries moved along the shortest path of moves (a search over the 81 buckets)
 * when both are full; a slot that still does not fit is taken out again whole (the table as before it). A slot is dropped only
 * when no move path reaches a free lane (a nearly full table), and never to make room for a farther one. */
int ht_gw_sh_build4(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, const float (*boxes)[8], int nboxes,
                    float edge, HtGwShWin* out, HtGwShO30* o30, HtGwShStats* st);

#ifdef __cplusplus
}
#endif
#endif
