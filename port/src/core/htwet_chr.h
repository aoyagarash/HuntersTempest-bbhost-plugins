/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash (parts based on bbhost plugins.cpp, Copyright the bbhost authors, GPL-3.0-or-later) | htwet_chr.h - w010 (stage 4): the world's characters as bbhost's chr_list (plugins.cpp api_chr_list / fill_chr, 485-541), read with
 * fixed-address reads only (htwet_game.c game_read_mem = ReadProcessMemory(GetCurrentProcess()), which fails instead of faulting):
 *   main  = [WorldChrMan + 0x60] (is_player 1, first);  the 0x3e handle sets [WorldChrMan + 0x850 + 8 i]: cap = u32 [set] (<= 4096),
 *           entries = [set + 0x08], ChrIns k = [entries + 0x38 k] (0 skipped, each ChrIns once);
 *   a row = vtable [ins] != 0, handle u32 [ins + 0x08], modules = [ins + 0x3b0]: data = [modules + 0x20] -> the model name (a small-string
 *           wide string at data + 0x158, length [data + 0x168] 1..16, capacity [data + 0x170]: <= 7 inline, else a pointer at + 0x158),
 *           "c" + digits -> model; phys = [modules + 0x68] -> pos = 3 floats at phys + 0x1e0.
 * Worker thread only. Never writes, never scans: a list of reads that follows the pointers. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../ew/bbhost_plugin.h"

#define HTCHR_MAX 1024 /* bbhost e015 EW_CHR_MAX */
typedef int (*HtChrReadFn)(uint64_t addr, void* out, size_t n); /* 1 = read */

/* 0 = read (count rows into out, the main player first), 1 = no main player (title, loading). reads = the read calls made. */
int htchr_list(uint64_t wcm, HtChrReadFn rd, BbChr* out, size_t max, size_t* count, uint32_t* reads);
