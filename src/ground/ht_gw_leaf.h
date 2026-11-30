/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Leaf shader patch: the wet look for the grass and flower family.
 */
#ifndef HT_GW_LEAF_H
#define HT_GW_LEAF_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HT_GW_LEAF_ID "HTGW-LEAF-2"
#define HT_GW_FAMILY_LEAF 9
#define HT_GW_FLAG_LEAF_GRID 0x1000u  /* View Grid: with ON | GRID, the leaves draw a 1 m world checker + 10 m lines */
#define HT_GW_FLAG_LEAF_OFF 0x2000u

typedef struct HtGwLeafEntry {
    const char* name;
    const char* attr;
    const char* cb;     /* the cb taken as the scene cb (INFERRED) */
    const char* header; /* the dumped text's first line */
    unsigned char lift; /* 0 plain / 1 ~lift row */
    const char* lift16;
} HtGwLeafEntry;

#define HT_GW_LEAF_ENTRIES 7
static const HtGwLeafEntry HT_GW_LEAF_TABLE[HT_GW_LEAF_ENTRIES] = {
    {"GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps", "attr2", "cb1", "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)", 0, "4a5773139634aad2"},
    {"GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps~4a5773139634aad2", "attr2", "cb1", "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)", 1,
     "4a5773139634aad2"},
    {"GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps~ae39fefbf70c6657", "attr2", "cb1", "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)", 1,
     "ae39fefbf70c6657"},
    {"GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps~75b8aa8b48ebf699", "attr2", "cb1", "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)", 1,
     "75b8aa8b48ebf699"},
    {"GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps~e9a83f01e6cd44a8", "attr2", "cb1", "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)", 1,
     "e9a83f01e6cd44a8"}, /* [earlydepthstencil] */
    {"GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps~d4c4afb507a37d5f", "attr2", "cb1", "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)", 1,
     "d4c4afb507a37d5f"},
    {"GXFlver_Grass_Gbuf_[A].ppo@dbeccd9c.ps~116fa285f8079fa3", "attr2", "cb1", "// GXFlver_Grass_Gbuf_[A].ppo (dbeccd9c)", 1,
     "116fa285f8079fa3"},
};

/* The leaf override text: NULL with the first failed check in `why` (then the plugin keeps the game's shader). malloc'd. */
char* ht_gw_patch_leaf(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why, size_t why_n);

/* The inserted leaf function's text (for the tests). */
const char* ht_gw_leaf_fn_text(void);
#ifdef __cplusplus
}
#endif
#endif
