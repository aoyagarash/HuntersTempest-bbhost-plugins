/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_wload.h - w007 (S1): the "world load" signal on shadPS4. bbhost gives its plugins on_world_load; shadPS4 has no such call,
 * so the worker derives it from what game_read sees every 100 ms (the study's rule, 11-26):
 *   - the player's map block changes (a valid block, different from the last valid one), or
 *   - the player instance pointer ([WorldChrMan + 0x60]) changes (both nonzero, different), or
 *   - the player position becomes readable again after at least one step without it.
 * Only the signal; the warp itself is bbhost's rule (ht_gw_warp.c: armed with the last valid position, a jump > 50 m = a warp).
 * Walking through a door gives a block change but no jump (no reset). Pure C, no Windows calls. */
#pragma once
#include <stdint.h>

typedef struct HtWload {
    int have_block_last;   /* a valid block was seen */
    uint32_t block_last;
    uint64_t chr_last;     /* the last nonzero player pointer */
    int pos_last;          /* the position was readable at the last step (-1 none yet) */
    uint32_t n_block, n_chr, n_pos; /* signals by reason (information) */
} HtWload;

enum { HTWL_NONE = 0, HTWL_BLOCK = 1, HTWL_CHR = 2, HTWL_POS = 4 };

void htwl_init(HtWload* w);
/* one step; returns 0 or the HTWL_* reasons of a world load on this step */
int htwl_step(HtWload* w, int have_block, uint32_t block, uint64_t chr, int have_pos);
