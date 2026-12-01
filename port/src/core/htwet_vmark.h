/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_vmark.h - w010 (stage 4, e013 HTEW-DM-1 on shadPS4): the per-enemy dry mark spliced into shadPS4's recompiled VS 3deaa573
 * (GXFlver_ColDifSpcBumpEmiIblGlow_Bloody_Gbuf_Skin, the skinned enemy G-buffer VS; 7 cache copies, names / bindings only differ).
 * Pure function of its inputs (no globals written, no Vulkan; output from HeapAlloc, free with htv_free), like htwet_epatch.c.
 * The C form of the study's vs_mark_splice.py (w007_vsbda_proof: spirv-val + 126/126 GPU cases) with the port's data layout:
 *   anchors, each EXACTLY once (else HTV_REFUSED and the module stays the game's):
 *     A1 B    = the module's one OpLoad u32 of <storage buffer>[0][20] (bbhost: cb0 dword 20)
 *     A2 bone = the game's bone reads (B + k) * 3 (+ r) * K -> OpAccessChain <one f32 storage buffer>[0][..]: one K, one buffer
 *     A3 out  = out_attr0.w (the Location 0 Output, component 3): one OpStore of the literal 0.0, in the entry block, no other write
 *   plus: one Vertex entry point, Logical memory model, Int64, no PhysicalStorageBuffer yet, one OpReturn alone in its block.
 *   the mark (the return block, bbhost e015 ht_dm_mark's order): slot = min(control.x, 2), enemy half eb = 256 + 131072 slot + 65536;
 *     view = eb+0 .z (0 = Off: 0.0, the game's value); eb+7680 = count, gen, layout 1, 0 (else 0.0); bone B's translation
 *     p = bone[(B*3 + r) * K + 3] (r 0..2); record i < min(count, 32) at eb+7696+32i: float4 (x, y, z, mark radius), uint4 (mode, ..);
 *     the first record with dot(p - xyz, p - xyz) < r*r (NaN fails) and mode 1..15: out_attr0.w = (mode + 0.5) / 16, else 0.0. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define HTV_MARK_HASH 0x3deaa573u
#define HTV_MARK_ID "HTEW-DM-1 (shadPS4 SPIR-V form, w010)"
#define HTV_DM_AT 7680u     /* enemy half: uint4 count, gen, layout, flags */
#define HTV_DM_REC_AT 7696u /* record i at 7696 + 32 i */
#define HTV_DM_MAX 32u
#define HTV_DM_LAYOUT 1u
#define HTV_VERSION 1u      /* the splice's own version (the C1 key) */

enum { HTV_NOT_MARK = 0, HTV_PATCHED = 1, HTV_REFUSED = -1 };

typedef struct HtVMarkInfo {
    uint64_t hash;
    uint32_t b_id, bone_var, k_mul, out0_var, ret_label;
    uint32_t words_in, words_out, bound_in, bound_out;
    uint32_t b_off, bone_off; /* port_nvidia_fix (appended): the dword offsets of the cb read B and of the bone reads (0 = constant) */
} HtVMarkInfo;

/* code / nwords: the module as the app passed it; addr: the data buffer's device address (nonzero) */
int htv_mark(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t** out, size_t* out_words, HtVMarkInfo* info, char* why, size_t why_n);
/* HTL-DRY (11-26): htv_mark_ex = htv_mark with flags; flags 0 = htv_mark (the same words). HTV_ALLOW_PSB (Lantern mode only): a module
 * that ALREADY has PhysicalStorageBufferAddresses + SPV_KHR_physical_storage_buffer + memory model PhysicalStorageBuffer64 (Lantern's
 * own position record, 29 of its 37 VS 3deaa573) is accepted; its capability / extension / memory model are kept as they are and the
 * mark adds none. Every anchor check and every emitted word of the mark are the same as htv_mark's. */
#define HTV_ALLOW_PSB 1u /* HTL-DRY */
int htv_mark_ex(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t flags, uint32_t** out, size_t* out_words, HtVMarkInfo* info, char* why,
                size_t why_n); /* HTL-DRY */
void htv_free(uint32_t* p);
/* FNV-64 of a marked module of a fixed probe input: the splice's code words (for the pipeline cache file's key) */
uint64_t htv_template_fnv(void);
