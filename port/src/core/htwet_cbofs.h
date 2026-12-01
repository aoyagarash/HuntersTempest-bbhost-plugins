/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_cbofs.h - 2.0.0 NVIDIA / Intel fix F1 / F3 (port_nvidia_fix B4): the biased constant-buffer index shared by the four
 * patchers (floor htwet_patch.c, enemy htwet_epatch.c, VS mark htwet_vmark.c, grass VS ht20_b2.c).
 * On a GPU whose storage-buffer offset alignment is above 4 (NVIDIA 16, Intel 64) both emulators read a cb dword k as
 *   %i = OpIAdd %u32 %ck %dw   with   %dw = SRL(BitFieldUExtract(Load(AccessChain(%push, %cA, %cB)), %c{0,8,16,24}, %c8), %c2)
 * (shadPS4 v0.21.0 spirv_emit_context.cpp:236-273 + emit_spirv_context_get_set.cpp:67-75; Lantern 0.9.43 lift_stage.cpp:140-150 +
 * lift_mem.cpp:207-208); AMD keeps the constant index. Pure functions, no allocation. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* defining instruction (its first word) of id in the caller's module, or NULL */
typedef const uint32_t* (*HtcbDef)(const void* ctx, uint32_t id);

typedef struct HtCbOff {
    uint32_t off;                  /* the SRL result id (the dword offset) */
    uint32_t pc_ptr, pc_var;       /* AccessChain result type (Pointer PushConstant u32) and the push-constant variable */
    uint32_t c_half, c_comp;       /* the two AccessChain index constants */
    uint32_t c_shift, c_8, c_2;    /* BitFieldUExtract offset / count constants, SRL shift constant */
    uint32_t load_wc, load_mo[2];  /* the OpLoad's word count (4..6) and its memory operands */
} HtCbOff;

#define HTCB_OP_IADD 128u
#define HTCB_OP_SRL 194u
#define HTCB_OP_BFE 203u /* OpBitFieldUExtract (the design text said 202 = SExtract; the real Lantern / shadPS4 form is 203) */

/* 1 when id is the dword offset chain above (both emitters; the push member / component values are not fixed) */
int htcb_is_dword_off(HtcbDef d, const void* ctx, uint32_t id, uint32_t t_u32, HtCbOff* o);
/* idx = OpConstant u32 -> *k, *off = 0; idx = OpIAdd(k, off) or OpIAdd(off, k) with htcb_is_dword_off(off) -> *k, *off.
 * Returns 1 when recognised. o may be NULL. */
int htcb_index(HtcbDef d, const void* ctx, uint32_t idx, uint32_t t_u32, int64_t* k, uint32_t* off, HtCbOff* o);
/* 1 when ptr_type is OpTypePointer Uniform (SC 2) whose pointee is OpTypeVector(t_u32, 4): Lantern's uvec4 layout (BB_UBO_DWORDS=0) */
int htcb_v4u_ptr(HtcbDef d, const void* ctx, uint32_t ptr_type, uint32_t t_u32);
/* the number of OpAccessChain with word count 6 and word[3] == cb in a blob of whole instructions */
uint32_t htcb_count_cb_ac(const uint32_t* blob, uint32_t n, uint32_t cb);
