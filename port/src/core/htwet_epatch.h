/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_epatch.h - w004b / w004c SPIR-V patcher for the enemy / object PS (bbhost ht_enemy_wet_debug e005's HTGW-CHR-3 without option B,
 * as SPIR-V: htwet_etmpl.h from tools\gen_enemy.py). Pure function of its inputs, like htwet_patch.c (no globals written, no
 * Vulkan, no exceptions; output from HeapAlloc, free with hte_free). Any check that does not hold -> HTE_REFUSED with the reason
 * (the caller then makes the game's own module). The floor patcher (htwet_patch.c) is NOT changed and runs first. */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { HTE_NOT_ENEMY = 0, HTE_PATCHED = 1, HTE_REFUSED = -1 };
/* w004c: what to make. WET = w004b's look (D or P by the family); MAGENTA = the debug DLL's player variant (D families only): the
 * original code + magenta frag_color2 in View Tint (gen_enemy.py build_m). Every check of the D path runs for MAGENTA too. */
enum { HTE_VAR_WET = 0, HTE_VAR_MAGENTA = 1, HTE_VAR_PROBE = 2 /* w009 gate only (/DHTE_GATE_PROBE) */,
       HTE_VAR_DRY = 3 /* w010: WET + e013's dry pieces (HTEW-DM-1: attr0.w's mark 1 -> no wetness; Tint white): the 9 dry rows only */ };
/* w011 (0.9.4): OR-ed into HTE_VAR_WET / HTE_VAR_DRY = bbhost e016's binary Tint HTEW-TB-1 (INI tint_reason Off, the default): View
 * Tint paints white where bx >= 0.5 (bx = the dryness the Wet view uses: max(HT box dry (1 - sub), indoor box ib, shelter map)),
 * lerp(mrt2.rgb, white, keep) in the player capsule's margin, else e015's cyan. Without the bit: w010's templates word for word
 * (tint_reason On = the per-reason colours). View Off and Wet run the same instructions either way. */
#define HTE_VAR_GRASS_V 0x200 /* paired B2 grass vertex module only */
#define HTE_VAR_TB 0x100
#define HTE_FAMILIES 21 /* w009: e015's 20 PS (e011 base incl. e008's 7) */

typedef struct HtEFamily {
    uint32_t hash;       /* low 32 bits of the OpString marker (high bits 0) */
    const char* name;    /* the MTD (e005 ht_ew_table.h) */
    int paint;           /* mode D: the paint-gloss image index (fs_img<paint>); -1: mode P */
    uint8_t pos;         /* PositionInView: fs_in_attr<pos> */
    uint8_t glow;        /* 1: a seventh output (Location 6, the glow), never written */
    uint8_t alpha;       /* 1: an [A] (alpha-tested) family */
    uint8_t in_cache;    /* 1: in this PC's shadPS4 cache (11-23; w009: %APPDATA% 11-25 or the w006 copy); 0: 2306872c, d655c9f1, ff0d534a,
                          * af56bad3 (runtime shape gate only) */
    int8_t colour;       /* w004c: the paint COLOUR image index (fs_img<colour>, bbhost's order: inferred, logs only); -1: mode P */
} HtEFamily;
extern const HtEFamily HTE_FAM[HTE_FAMILIES];

typedef struct HtEPatchInfo {
    uint64_t hash;
    int fam;             /* index into HTE_FAM, -1 none */
    int mode_d;          /* 1 paint rows, 0 post rows */
    int kfill;           /* mode D: 1 = the k chain was found (insertion E), 0 = no fill (e003's rule: not a refusal) */
    char kwhy[96];       /* mode D without the chain: why */
    uint32_t cb_var, apos, sample_at, xid, yid, kid, gat, kvar; /* kvar: the storage buffer K is read from (tests) */
    uint32_t words_in, words_out, bound_in, bound_out;
    /* w004c (mode D): the descriptor set / binding decorations of fs_img<paint> (the gloss: the H1 judge) and fs_img<colour>
     * (logs only); -1 = not decorated / not found */
    int paint_set, paint_binding, colour_set, colour_binding;
    int variant;         /* HTE_VAR_* that was made */
    uint32_t a0;         /* w010 (DRY): the Location 0 float4 input (fs_in_attr0) the mark is read from, 0 none */
    int tint_tb;         /* w011: 1 = made with HTE_VAR_TB (the binary Tint) */
    /* port_nvidia_fix (2.0.0 NVIDIA / Intel fix; appended): the scene cb's dword offset (0 = constant index, AMD) and storage class,
     * K's offset, the NV-form anchors, and what the PRE rewrite added */
    uint32_t cb_off, cb_sc, koff;
    int apos_p, a0_p;
    uint32_t n_extra_ids, n_splices;
} HtEPatchInfo;

/* the family of a marker hash, or -1 */
int hte_family(uint64_t hash);
/* HTL-1: 1 (Lantern mode) = an Output at Location 7 is left alone (Lantern's extra output); 0 = as before (refused) */
#ifdef HT20_EXPLICIT_RENDER
#define HT20_TARGET_STORAGE __declspec(thread)
#else
#define HT20_TARGET_STORAGE
#endif
extern HT20_TARGET_STORAGE int g_hte_skip_out_loc7;
/* code / nwords: the module as the app passed it. addr: the data buffer's device address (nonzero). */
int hte_patch(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t** out, size_t* out_words, HtEPatchInfo* info, char* why,
              size_t why_n);
/* w004c: the same with a variant (hte_patch = HTE_VAR_WET). MAGENTA refuses a P family. */
int hte_patch_ex(const uint32_t* code, size_t nwords, uint64_t addr, int variant, uint32_t** out, size_t* out_words, HtEPatchInfo* info,
                 char* why, size_t why_n);
void hte_free(uint32_t* p);
/* w006: FNV-64 of the enemy template words */
uint64_t hte_template_fnv(void);
/* w010: the same over the 4 variants (D, P, M, DD): the pipeline cache key while the dry path is on */
uint64_t hte_template_fnv_dry(void);
/* w011: the same over the binary Tint's variants (DT, PT, M; dry: + DDT) - the key while tint_reason is Off */
uint64_t hte_template_fnv_tb(int dry);
/* w010: 1 for the 9 rows paired with the VS 3deaa573 that get e013's PS pieces (e015 ht_ew_dry.c kRows: e21e283a 70bb42af c1986f33
 * 761f73e3 2be973ac 1c4c9a9f 3d4aa26d d655c9f1 ff0d534a) */
int hte_dry_row(uint64_t hash);
