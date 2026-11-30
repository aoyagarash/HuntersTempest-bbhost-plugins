/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shelter layer: .htws file format and the runtime window the shader reads.
 */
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
#define HT_GW_SH_O30_OFFSET 59456u
#define HT_GW_SH_O30_NEAR 59456u
#define HT_GW_SH_O30_FAR 63552u
#define HT_GW_SH_O30_TILE 64704u
#define HT_GW_SH_O30_TSKY 64720u
#define HT_GW_SH_O30_ENT 64752u
#define HT_GW_SH_O30_END 65536u
#define HT_GW_SH_O30_BYTES (HT_GW_SH_O30_END - HT_GW_SH_O30_OFFSET) /* 6080: the part at 59456 */
#define HT_GW_SH_O30X_OFFSET 7680u
#define HT_GW_SH_O30X_BYTES 512u
#define HT_GW_SH_TILE_N 13         /* tiles a side (the far window's 192 m, unaligned: at most 13) */
#define HT_GW_SH_ENT_N 324
#define HT_GW_SH_ENT_BUCKETS 81    /* the shader's literals 81u / 80u */
#define HT_GW_SH_ENT_BUCKETS_A 49  /* buckets at 64752 (the shader's literal 49u); the rest at 7680 */
#define HT_GW_SH_ENT_TRY 2         /* buckets an entry may sit in: h1, h2 (cuckoo) */
#define HT_GW_SH_ENT_M1 2654435761u /* h1's multiplier */
#define HT_GW_SH_ENT_M2 2246822519u /* h2's multiplier */
#define HT_GW_SH_NEAR30 900.0
#define HT_GW_SH_ENT_SEGS 2        /* entries a slot at most (3 height records; above the 2nd boundary: the largest open30 left) */
#define HT_GW_SH_ENT_EMPTY 0xffffffffu
#define HT_GW_SH_CAND_MAX 2048
#define HT_GW_SH_O30_SKY_OPEN 1u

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
typedef struct HtGwShO30 {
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
    char map[16];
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
    uint32_t ver;
    uint32_t o30flags;
    const uint8_t* no30;
    const uint8_t* fo30;
    uint32_t o30_nonzero;          /* records with open30 > 0 (information) */
    char tool[120];                /* the trailer's first line (information) */
} HtGwShFile;

typedef struct HtGwShStats {
    unsigned cells_rec;            /* near cells with a record in the window */
    unsigned over2;                /* near cells with more than 2 records above the base (2 kept) */
    unsigned over2_far;
    unsigned merged;               /* dry pairs merged (near + far) */
    unsigned from_nb;              /* near cells filled from a neighbour's file */
    unsigned o30_cells;
    unsigned o30_sky;
    unsigned o30_any;
    unsigned seg_slots;
    unsigned seg_box;
    unsigned seg_in;
    unsigned seg_ent;
    unsigned seg_over;
    unsigned seg_cut;
    unsigned sky_bad;
    unsigned seg_over30;
    unsigned seg_moved;
} HtGwShStats;

uint32_t ht_gw_crc32(const void* p, size_t n);
int ht_gw_sh_parse(HtGwShFile* f, uint8_t* buf, size_t n, const char* want_map, char* why, size_t why_n);
void ht_gw_sh_free(HtGwShFile* f);
int ht_gw_sh_build(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, HtGwShWin* out, HtGwShStats* st);
int ht_gw_sh_build3(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, HtGwShWin* out, HtGwShO30* o30,
                    HtGwShStats* st);
int ht_gw_sh_build4(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, const float (*boxes)[8], int nboxes,
                    float edge, HtGwShWin* out, HtGwShO30* o30, HtGwShStats* st);

#ifdef __cplusplus
}
#endif
#endif
