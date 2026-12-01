/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_shelter.h - w007 (0.9.0-s1, stage S0): the shelter layer on the host side, now bbhost ht_ground_wet_debug 0.5.8.6's own
 * reader and window builder (src\ht\ht_gw_shelter.c, copied unchanged: .htws version 2 AND 3, CRC32 and size checks, the D4
 * merge, the 2 nearest records) with the host part of its ht_gw_sh_host.inc (index.txt, the map + up to 7 neighbours, the window
 * rebuilt after 8 m of the eye, 2 m of the pick height, a map switch or Shelter On - at most 4 times a second - one centre for the
 * near and the far level, written only when its bytes changed).
 * The eye on shadPS4 = the player's feet + 1.6 m (bbhost's third choice: no camera address here), so the pick height is the feet
 * + 1.6 m as in bbhost (D5). w008 (stage 2): the open30 block (59456..65535 + the table's buckets at 7680..8191) is built with every
 * window (ht_gw_sh_build4 with the HT boxes) and sent with it (same seq); i30 = 1 while Incidence 15 is On and the window
 * holds a nonzero open30 bit (bbhost 0.5.8.6). Worker thread only (never the render path); no Vulkan; reads files only. */
#pragma once
#include <stdint.h>
#include <wchar.h>
#include "../ht/ht_gw_shelter.h"

#define HTS_NEAR_N 64
#define HTS_FAR_N 48
#define HTS_VALUES_OFF 4416u   /* slot offset of HtShValues (D1) */
#define HTS_WIN_OFF 8192u      /* slot offset of HtShWindow (D2) */
#define HTS_NEAR_CELLS 8256u
#define HTS_FAR_CELLS 41024u
#define HTS_WIN_END 59456u

typedef struct HtShHdr {       /* 32 bytes: float4 x0 z0 cs base, uint4 nx nz cells_at valid */
    float x0, z0, cs, base;
    uint32_t nx, nz, cells_at, valid;
} HtShHdr;
typedef struct HtShWindow {    /* slot 8192 .. 59455 (= bbhost HtGwShWin byte for byte) */
    HtShHdr near_h;            /* 8192 */
    HtShHdr far_h;             /* 8224 */
    uint32_t near_c[HTS_NEAR_N * HTS_NEAR_N * 2];  /* 8256: per cell 2 records (x, y) */
    uint32_t far_c[HTS_FAR_N * HTS_FAR_N * 2];     /* 41024 */
} HtShWindow;
typedef char hts_win_size[sizeof(HtShWindow) == HTS_WIN_END - HTS_WIN_OFF ? 1 : -1];
typedef char hts_win_is_bbhost[sizeof(HtShWindow) == sizeof(HtGwShWin) && HTS_WIN_OFF == HT_GW_SH_WIN_OFFSET &&
                               HTS_WIN_END == HT_GW_SH_WIN_END && HTS_NEAR_CELLS == HT_GW_SH_NEAR_CELLS && HTS_FAR_CELLS == HT_GW_SH_FAR_CELLS
                                   ? 1
                                   : -1];

typedef struct HtShValues {    /* slot 4416 .. 4479 (D1) */
    float pr[4];   /* 4416: eps top wall 0.15, eps top floor -0.30, floor margin 0.5, split softness 0.25 */
    float pb[4];   /* 4432: near->far band 4, far fade 8, own-cell rule strength (D6: 1 smooth, 0 = v2), 0 */
    float pm[4];   /* 4448: mode (0 = no layer: the w003b output), view (1 = Shelter view), window seq, i30 (w008: Incidence 15 On and open30 on the GPU) */
    uint32_t info[4]; /* 4464 information only: map (area << 8 | sub), cells over 2 records (near), CRC low 16 | result << 16, merged */
} HtShValues;
typedef char hts_values_size[sizeof(HtShValues) == 64 ? 1 : -1];

enum { HTS_NONE = 0, HTS_OK = 1, HTS_NO_INDEX_ENTRY = 2, HTS_NO_FILE = 3, HTS_BAD_FILE = 4, HTS_OFF = 5, HTS_NO_MAP = 6 };

typedef struct HtShStatus {
    int result;               /* HTS_* of the current map */
    char map[16];             /* "m24_01_00_00" or "" */
    char why[96];             /* a failed check */
    int files;                /* files in memory (the map + its neighbours) */
    uint32_t bytes;           /* their size */
    uint32_t seq;             /* window number (0 = none yet) */
    uint32_t builds;          /* rebuilds since start */
    double last_ms, max_ms;   /* rebuild CPU time */
    double load_ms;           /* last file load (all files of the set) */
    float near_x, near_z, far_x, far_z, pick_y, base;
    uint32_t over2, merged;   /* last build: near cells with more than 2 records (after the merge), merged pairs */
    int mode;                 /* what the shader gets */
    /* w007 */
    uint32_t ver;             /* the map's file version (2 or 3), 0 none */
    uint32_t o30_any;         /* the last build's open30 block holds a nonzero byte (w008: sent with the window) */
    uint32_t o30_cells, o30_sky, seg_in, seg_ent, seg_over; /* the last build's open30 numbers (bbhost's log line) */
    uint32_t o30_builds;      /* builds whose open30 block held a nonzero byte */
} HtShStatus;

/* the folder (<dll folder>\htwet_shelter); nothing is read yet */
void hts_init(const wchar_t* dir);
/* w007: the soft box edge (m) the open30 table uses (bbhost g_edge, INI edge; 0.25) */
void hts_set_edge(float edge);
/* one worker step (100 ms): enabled = INI shelter, block = the player's map block, pos = feet, now = seconds.
 * Loads / drops files on map changes, rebuilds the window when needed (bbhost sh_frame: 8 m, 2 m height, at most every 0.25 s
 * except a map change / Shelter On). Returns 1 when the window changed (new seq). */
int hts_step(int enabled, int have_block, uint32_t block, int have_pos, const float pos[3], double now);
const HtShWindow* hts_window(void);
/* w007: the open30 block of the window sent (w008); *any = it holds a nonzero bit */
const HtGwShO30* hts_o30(int* any);
/* the 64 shelter bytes for this step; view = 1 with the Shelter view */
/* w008: incidence = the INI / F1 row Incidence 15 (bbhost key incidence30): pm[3] = i30 */
void hts_values(HtShValues* v, int view, float onecell, int incidence);
void hts_status(HtShStatus* s);
void hts_free(void);
/* the next log message of the shelter code (load results, failed checks); 0 = none */
int hts_take_msg(char* out, int n);

/* w005: the map name of a block ("m24_00_00_00") and its index.txt neighbours (index.txt read once if the layer has not read it;
 * no index / not listed: 0 neighbours). Worker thread only. Returns the neighbour count (<= max). */
int hts_neighbours(uint32_t block, char map[16], char (*nb)[16], int max);

/* TEST ONLY: build the window for explicit centres with the loaded set (no hysteresis); 1 = built */
int hts_test_load(const char* map);  /* load map + neighbours as hts_step would */
int hts_test_build(double near_x, double near_z, double far_x, double far_z, double pick_y, HtShWindow* out);
/* w007 TEST ONLY: bbhost's call for one eye (x, z = both centres, y = pick height), the open30 block too (o30 may be NULL) */
int hts_test_build1(double ex, double ey, double ez, HtShWindow* out, HtGwShO30* o30);
