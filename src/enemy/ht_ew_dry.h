/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Per-enemy drying: target file, records and shader pieces.
 */
#ifndef HT_EW_DRY_H
#define HT_EW_DRY_H
#include <stddef.h>
#include <stdint.h>

#include "bbhost_plugin.h"
#ifdef __cplusplus
extern "C" {
#endif
#define HT_EW_DM_ID "HTEW-DM-1"
#define HT_EW_DM_AT 7680u
#define HT_EW_DM_REC_AT 7696u
#define HT_EW_DM_MAX 32u
#define HT_EW_DM_LAYOUT 1u
#define HT_EW_DM_BYTES (16u + 32u * HT_EW_DM_MAX) /* 1040: 7680..8719 */
#define HT_EW_DM_MODE_DRY 1u
#define HT_EW_DM_VS "GXFlver_ColDifSpcBumpEmiIblGlow_Bloody_Gbuf_Skin@[cl].vpo@3deaa573.vs"
#define HT_EW_DM_VS_LIFT "ffe1b6790370f49f"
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
    uint32_t key_mask;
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

char* ht_ew_dm_vs(const char* src, size_t n, char* why, size_t why_n);
char* ht_ew_dm_ps(const char* text, char* why, size_t why_n);
/* The text with the 4 PS pieces taken out (malloc'd), or NULL when it does not hold each of them exactly once (for the tests). */
char* ht_ew_dm_ps_strip(const char* text);
int ht_ew_dm_ps_row(const char* ps8);
const char* ht_ew_dm_piece(int k);
#ifdef __cplusplus
}
#endif
#endif
