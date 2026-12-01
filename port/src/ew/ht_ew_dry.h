/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_ew_dry.h - e013 (ht_enemy_wet_debug 0.9.3): per-enemy drying HTEW-DM-1, the production form of e012p's probe (which passed
 * in game on 11-26: the VS 3deaa573 override was TAKEN and every draw of the church Amygdala carried one mark).
 *   File  <data>\plugins\ht_enemy_wet_debug\dry_enemies.txt (plain text; the installer creates it): one target per line
 *           map model x y z select_radius mark_radius mode      e.g.  m28_00 c5140 211.602 -0.733 150.436 15 15 dry
 *         ';' starts a comment, blank lines are skipped. map "mAA_BB" (any sub-ids) or "mAA_BB_CC_DD"; model "c" + 4 digits;
 *         x y z = the MSB origin; radii in (0, 100] m; mode "dry". Missing / empty / any bad line = no targets (e011's output).
 *   Plugin every frame: for the targets of the current map block, the chr_list rows of that model within select_radius of the
 *         origin (the player never) -> up to 32 records at shader data 7680 (only when they change; nothing at all is written
 *         while there never was a record, so with no target every shader_data call is e011's).
 *   VS 3deaa573 (the skinned enemy G-buffer VS; plain + its one lift): bone B's translation (cb2 rows B*3 + r, column 3, the row
 *         index times the cb2 stride / 4, as the game's own reads; B = cb0 dword 20) within a record's mark radius of its
 *         position: param0.w + (mode + 0.5) / 16 in View Tint and Wet (Off: the game's value bit for bit). The paired PS only
 *         truncate param0.w into the record index (e012p pairing\pairing.txt), so the game's maths never see the fraction.
 *   PS (the 9 table rows paired with 3deaa573): a draw whose attr0.w carries mode 1 (dry) gets no wetness at all - Wet: View
 *         Off's output for that draw; Tint: mrt2.rgb white. Every other draw: e011's lines (boxes, B, indoor boxes).
 * C17, no dependencies but bbhost_plugin.h (BbChr). */
#ifndef HT_EW_DRY_H
#define HT_EW_DRY_H
#include <stddef.h>
#include <stdint.h>

#include "bbhost_plugin.h"
#ifdef __cplusplus
extern "C" {
#endif
#define HT_EW_DM_ID "HTEW-DM-1"
#define HT_EW_DM_AT 7680u      /* uint4 count (0..32), generation, layout 1, 0 (e011 uses 0..7567) */
#define HT_EW_DM_REC_AT 7696u  /* record i at 7696 + 32 i: float4 x, y, z, mark radius; uint4 mode, model, handle, 0 */
#define HT_EW_DM_MAX 32u
#define HT_EW_DM_LAYOUT 1u
#define HT_EW_DM_BYTES (16u + 32u * HT_EW_DM_MAX) /* 1040: 7680..8719 */
#define HT_EW_DM_MODE_DRY 1u
#define HT_EW_DM_VS "GXFlver_ColDifSpcBumpEmiIblGlow_Bloody_Gbuf_Skin@[cl].vpo@3deaa573.vs"
#define HT_EW_DM_VS_LIFT "ffe1b6790370f49f" /* the dump's lift (play-test logs: every lift of it 7341 words) */
#define HT_EW_DM_FILE "dry_enemies.txt"
#define HT_EW_DM_FILE_MAX 65536u
#define HT_EW_DM_TARGETS 64
#define HT_EW_DM_RMAX 100.0f

typedef struct HtEwDmRec {
    float x, y, z, r;                  /* the enemy's chr_list position, the mark radius */
    uint32_t mode, model, handle, pad; /* mode 1 dry */
} HtEwDmRec;
typedef struct HtEwDm {
    uint32_t count, gen, layout, flags; /* 7680 */
    HtEwDmRec rec[HT_EW_DM_MAX];        /* 7696 */
} HtEwDm;
typedef char ht_ew_dm_rec_size[sizeof(HtEwDmRec) == 32 ? 1 : -1];
typedef char ht_ew_dm_size[sizeof(HtEwDm) == HT_EW_DM_BYTES ? 1 : -1];
typedef char ht_ew_dm_fits[HT_EW_DM_AT >= 7568u && HT_EW_DM_AT + HT_EW_DM_BYTES <= 65536u && (HT_EW_DM_AT % 16u) == 0u ? 1 : -1];

typedef struct HtEwDmTarget {
    uint32_t key;      /* (area << 24) | (block << 16) | sub-ids; */
    uint32_t key_mask; /* 0xffff0000 for "mAA_BB", 0xffffffff for "mAA_BB_CC_DD" */
    char map[16];      /* as written */
    uint32_t model;    /* 5140 for c5140 */
    float o[3];        /* the MSB origin */
    float sel_r, mark_r;
    uint32_t mode;     /* HT_EW_DM_MODE_DRY */
    int line;
} HtEwDmTarget;
typedef struct HtEwDmSet {
    int n;
    HtEwDmTarget t[HT_EW_DM_TARGETS];
} HtEwDmSet;

/* Parse the file's text (NUL not needed; n bytes). 0 = ok (out->n targets, 0 for a file of comments / blank lines only);
 * 1 = a bad line: out->n = 0, *bad_line = its number (1-based), why = the reason. */
int ht_ew_dm_parse(const char* buf, size_t n, HtEwDmSet* out, int* bad_line, char* why, size_t why_n);
/* 1 when a target of the set is in `block` */
int ht_ew_dm_in_block(const HtEwDmSet* s, uint32_t block);
/* This frame's records into out->rec (count in out->count; gen / layout / flags untouched): the chr rows (chr_list order, never
 * the player) of a target of `block` - its model, within its select radius of its origin - each row once, with the mark radius
 * and mode of the first target line it matches. Returns the count; *over = rows that matched past 32. */
unsigned ht_ew_dm_pick(const HtEwDmSet* s, uint32_t block, const BbChr* chr, size_t n, HtEwDm* out, unsigned* over);

/* The VS text with the mark: the block before "void lifted_main() {" and one line after "    param0 = v<P>;" - or NULL with
 * the first failed check in why (then the VS keeps the game's own). The checks of e012p's ht_ew_probe_vs, unchanged. free() it. */
char* ht_ew_dm_vs(const char* src, size_t n, char* why, size_t why_n);
/* A dry row's patched text (ht_ew_patch's output, either body) with the 3 PS pieces, each anchor exactly once and attr0 the
 * location-0 input copied once; NULL with why otherwise (then the row keeps e011's text). free() it. */
char* ht_ew_dm_ps(const char* text, char* why, size_t why_n);
/* The text with the 3 PS pieces taken out (malloc'd), or NULL when it does not hold each of them exactly once (for the tests). */
char* ht_ew_dm_ps_strip(const char* text);
/* 1 for the PS short names that get the PS pieces (the table rows paired with 3deaa573) */
int ht_ew_dm_ps_row(const char* ps8);
/* the pieces for the tests: 0 VS block, 1 VS line format, 2 PS P1 anchor, 3 P1, 4 PS P2 anchor (P2 goes after its first 2 lines),
 * 5 P2, 6 PS P3 anchor, 7 P3; NULL past */
const char* ht_ew_dm_piece(int k);
#ifdef __cplusplus
}
#endif
#endif
