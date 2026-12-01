/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_wload.c - see htwet_wload.h (w007 S1) */
#include <string.h>
#include "htwet_wload.h"

void htwl_init(HtWload* w)
{
    memset(w, 0, sizeof *w);
    w->pos_last = -1;
}

int htwl_step(HtWload* w, int have_block, uint32_t block, uint64_t chr, int have_pos)
{
    int r = 0;
    if (have_block) {
        if (w->have_block_last && block != w->block_last) { r |= HTWL_BLOCK; w->n_block++; }
        w->have_block_last = 1;
        w->block_last = block;
    }
    if (chr) {
        if (w->chr_last && chr != w->chr_last) { r |= HTWL_CHR; w->n_chr++; }
        w->chr_last = chr;
    }
    if (have_pos && w->pos_last == 0) { r |= HTWL_POS; w->n_pos++; }
    w->pos_last = have_pos ? 1 : 0;
    return r;
}
