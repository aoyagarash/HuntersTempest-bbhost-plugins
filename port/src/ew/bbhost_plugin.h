/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash (the BbChr layout follows bbhost's bbhost_plugin.h, Copyright the bbhost authors, GPL-3.0-or-later) | bbhost_plugin.h - w010 SHIM (not bbhost's header): only what the unchanged copy ht_ew_dry.c needs, BbChr, with the layout of bbhost's
 * own (third_party/bbhost/include/bbhost_plugin.h 96-106 in this repository). The port fills it from its own chr_list reader (htwet_chr.c,
 * the walk of bbhost plugins.cpp api_chr_list / fill_chr with fixed-address ReadProcessMemory reads). */
#ifndef HTWET_BBHOST_PLUGIN_SHIM_H
#define HTWET_BBHOST_PLUGIN_SHIM_H
#include <stdint.h>
typedef struct BbChr {
    void* ins;           /* the game's ChrIns */
    uint32_t handle;     /* its ChrHandle (ins + 0x08) */
    int32_t npc_param;   /* the port does not read it: -1 */
    int32_t chr_type;    /* the port does not read it: 0 */
    int32_t team_type;   /* the port does not read it: 0 */
    int32_t hp, max_hp;  /* the port does not read them: 0 */
    float pos[3];        /* [[ins + 0x3b0] + 0x68] + 0x1e0, in its block's frame, y up */
    uint32_t model;      /* the model number from [[ins + 0x3b0] + 0x20] + 0x158 ("c5140" -> 5140) */
    int32_t is_player;   /* 1 for the main player ([WorldChrMan + 0x60]) */
} BbChr;
#endif
