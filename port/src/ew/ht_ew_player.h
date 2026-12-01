/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_ew_player.h - ht_enemy_wet_debug 0.5.0 (e005, option B): the player's own paint images, read from the game's memory with
 * the host's read only (no hooks, no writes). The path (EnemyWet_Proto_20261122\player_signal_B CPU_SIDE_JA.md, checked by
 * CRITIC_JA.md; eboot 1.09, ELF VAs, Binary Ninja = +0x400000):
 *   ins   the ChrIns chr_list marks is_player = 1
 *   P     = [ins + 0x4d0]                          the parts box (0x1c9cd20 builds its 24 parts)
 *   H[s]  = [P + 0x1a8 + 8 s], s = 0..23           the paint holders (24 read; the table 0x4734ce0 maps parts to slots;
 *                                                   the weapons' +7 / +9 slots have no known range: all 24 are read)
 *   holder: vtable [H] == 0x534c600, S = [H + 0x10]
 *   S     paint set: vtable [S] == 0x5360a80, made = byte [S + 0x50] != 0, width = dword [S + 0x60] > 1;
 *         copies T = [S + 0x08] (colour), [S + 0x10] (gloss)
 *   T     copy image: vtable [T] == 0x53b6a20, V = [T + 0x48]
 *   V     SRV: vtable [V] == 0x535f460, the T# = 32 bytes at V + 0x10
 *   T#    base = ((w1 & 0xff) << 32 | w0) << 8, width = (w2 & 0x3fff) + 1, height = ((w2 >> 14) & 0x3fff) + 1;
 *         kept: base != 0, width > 1, width == the set's width, no duplicate base; at most 32
 * Every read goes through the callback (the host's read: a failure returns nonzero and never faults); a failed read or a
 * check that does not hold drops that step and is counted in the stats. C17, no dependencies. */
#ifndef HT_EW_PLAYER_H
#define HT_EW_PLAYER_H
#include <stddef.h>
#include <stdint.h>

#define HT_EW_PL_SLOTS 24u
#define HT_EW_PL_KEEP 32u
/* the ELF VAs of the four vtables (Binary Ninja = + 0x400000) */
#define HT_EW_VT_HOLDER 0x534c600ull
#define HT_EW_VT_SET 0x5360a80ull
#define HT_EW_VT_COPY 0x53b6a20ull
#define HT_EW_VT_SRV 0x535f460ull
#define HT_EW_BN_BASE 0x400000ull

typedef int (*HtEwReadFn)(uint64_t addr, void* out, size_t n, void* user);

typedef struct HtEwPlCfg {
    uint64_t vt_holder, vt_set, vt_copy, vt_srv; /* runtime addresses (guest_addr of the Binary Ninja addresses) */
} HtEwPlCfg;

typedef struct HtEwPlEntry {
    uint32_t w0, w1;         /* T# words 1-2: what the shader compares */
    uint64_t base;
    uint32_t width, height;
    uint8_t slot, gloss;     /* holder slot 0..23; 0 colour copy, 1 gloss copy */
} HtEwPlEntry;

typedef struct HtEwPlStat {
    int no_parts;            /* [ins + 0x4d0] failed or 0 */
    unsigned holders;        /* non-zero holder pointers */
    unsigned bad_holder;     /* read failed or vtable differs */
    unsigned bad_set;        /* read failed or vtable differs */
    unsigned not_made;       /* +0x50 == 0 */
    unsigned bad_width;      /* set width <= 1 */
    unsigned copies;         /* non-zero copy pointers */
    unsigned bad_copy;       /* read failed or vtable differs */
    unsigned bad_srv;        /* read failed or vtable differs */
    unsigned bad_tsharp;     /* base 0, width <= 1 or != the set's */
    unsigned dup;            /* the same base again */
    unsigned over;           /* past 32 */
    uint64_t parts;          /* P */
} HtEwPlStat;

/* Walks the path from `ins`; returns the number of entries in out[0..HT_EW_PL_KEEP). */
unsigned ht_ew_player_walk(const HtEwPlCfg* cfg, uint64_t ins, HtEwReadFn rd, void* user, HtEwPlEntry* out, HtEwPlStat* st);

/* T# decode (also used by the offline tests) */
uint64_t ht_ew_tsharp_base(const uint32_t t[8]);
uint32_t ht_ew_tsharp_width(const uint32_t t[8]);
uint32_t ht_ew_tsharp_height(const uint32_t t[8]);
#endif
