/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Reads the player's paint image addresses from game memory (read only).
 */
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
    uint8_t slot, gloss;
} HtEwPlEntry;

typedef struct HtEwPlStat {
    int no_parts;            /* [ins + 0x4d0] failed or 0 */
    unsigned holders;        /* non-zero holder pointers */
    unsigned bad_holder;     /* read failed or vtable differs */
    unsigned bad_set;        /* read failed or vtable differs */
    unsigned not_made;       /* +0x50 == 0 */
    unsigned bad_width;      /* set width <= 1 */
    unsigned copies;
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
