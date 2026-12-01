/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_dry.h - w010 (stage 4): bbhost e013's per-enemy drying (HTEW-DM-1) on shadPS4, the host side.
 *   File   <DLL folder>\dry_enemies.txt (next to htwet_shelter; the same format and file name as bbhost's, parsed by the unchanged
 *          copy src\ew\ht_ew_dry.c ht_ew_dm_parse): missing / empty / any bad line = no targets = w009 (0.9.2-s3) exactly.
 *          Read at the start (it decides, for the whole run, whether the dry path is built: the PS dry variant for the 9 rows paired
 *          with the VS 3deaa573 and the marked VS in their background copies) and again at every world load when its write time or
 *          size changed (bbhost e013's rule: ib_read's).
 *   Step   (10 Hz, the worker): the targets of the current map block -> the chr_list rows (htwet_chr.c) of that model within the
 *          select radius of the origin, never the player (ht_ew_dm_pick, unchanged) -> up to 32 records for the enemy half +7680
 *          (uint4 count, gen, layout 1, 0; record i at +7696 + 32 i: float4 x y z mark radius, uint4 mode model handle 0).
 *          Nothing is written while there never was a record (the data stays w009's bytes); once there was one, every publish
 *          writes the 1040 bytes (the 3 slots rotate), the generation goes up when they change. */
#pragma once
#include <stdint.h>
#include "../ew/ht_ew_dry.h"

#define HTD_FILE_NAME "dry_enemies.txt"
enum { HTD_NOT_READ = 0, HTD_LOADED = 1, HTD_NO_FOLDER = -1, HTD_NO_FILE = -2, HTD_IGNORED = -3, HTD_UNREADABLE = -4, HTD_NO_TARGET = -5 };

typedef struct HtDryStatus {
    int state;          /* HTD_* */
    int targets;        /* loaded targets */
    int start_targets;  /* targets at the start (0: the dry path was not built this run) */
    int bad_line;
    char why[120];
    unsigned here;      /* targets of the current block */
    unsigned count;     /* records of the last step */
    unsigned over;      /* rows past 32 */
    unsigned writes;    /* record changes (gen) */
    uint32_t gen;
    int ever;           /* 1 once a record was written */
    int chr_fail;       /* 1: the last chr_list read had no main player */
    unsigned chr_rows;  /* rows of the last chr_list */
    uint32_t chr_reads; /* read calls of the last chr_list */
} HtDryStatus;

/* the start: dll_dir = the DLL's folder; reads the file once. Returns the number of targets (0 = the dry path stays off this run) */
int htd_init(const wchar_t* dll_dir);
/* a world load: the file again when it changed */
void htd_reload(const char* why);
/* one 100 ms step. built = the dry path exists this run (htd_init > 0 and the enemy patch is on); wcm = WorldChrMan (0 none);
 * rd = the fixed-address reader. Returns 1 when out (HT_EW_DM_BYTES = 1040 bytes) must go to the enemy half +7680 in this publish,
 * 0 = leave 7680.. untouched (never a record). */
int htd_step(int built, int have_block, uint32_t block, uint64_t wcm, int (*rd)(uint64_t, void*, size_t), HtEwDm* out);
void htd_status(HtDryStatus* s);
/* the next log message (file reads, record changes); 0 = none */
int htd_take_msg(char* out, int n);
/* test only: the parse of a text (the same ht_ew_dm_parse) into the state, as a file read would do */
int htd_test_text(const char* buf, size_t n);
