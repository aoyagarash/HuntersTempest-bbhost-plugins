/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_interp.h - 2.0.0 NVIDIA fix F4 (port_nvidia_fix B6): the manual-interpolation form of a fragment input.
 * shadPS4 v0.21.0 on NVIDIA with VK_KHR_fragment_shader_barycentric (vk_pipeline_cache.cpp:322-323) and Lantern 0.9.43 on NVIDIA
 * (shim_lifter_lift_stage.cpp:1403-1419) declare an interpolated input as
 *   %var = OpVariable Pointer(Input, OpTypeArray(v4, 3)) Input   decorated PerVertexKHR (shadPS4 names it fs_in_attr<i>_p)
 * and compute GCN's V_INTERP_P1 / P2 by hand:
 *   F1 = Fma(FSub(L(1,k), L(0,k)), I, L(0,k));  F2 = Fma(FSub(L(2,k), L(0,k)), J, F1),  L(v,k) = Load f32 (AccessChain(var, v, k))
 * with I / J from the BaryCoordKHR built-in (CompositeExtract 1 / 2 of its load, or InterpolateAt*; HT 2.0.1: or an OpPhi the
 * caller's table does not define whose incoming values are all that one id, as Lantern's NV lift of the POM floors). F2 is the value the game
 * uses where the AMD form loads AccessChain(var, k).
 * hti_plan reads the module's own chains (whitelisted shapes only, else a refusal with the reason) and hti_emit rebuilds the
 * template's "OpLoad v4 %r <var>" as the same per-component formula + OpCompositeConstruct %r. Pure functions, no allocation. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define HTI_F_PERVTX 1u  /* OpDecorate PerVertexKHR (5285) */
#define HTI_F_NOCONTR 2u /* OpDecorate NoContraction (42) */
#define HTI_F_FLAT 4u    /* OpDecorate Flat (14) */
#define HTI_MAX_NODES 16u

/* read-only view of the caller's module (both patchers build it from their Mod) */
typedef struct HtiMod {
    const uint32_t* w;
    uint32_t n, bound, fn_at;  /* fn_at: word offset of OpFunction (constants are looked up before it) */
    const uint32_t* def;       /* id -> word offset of the defining instruction, 0 = none */
    const uint8_t* flags;      /* id -> HTI_F_* */
    const uint32_t* builtin;   /* id -> BuiltIn + 1, 0 = none */
    uint32_t t_f32, t_u32, t_v3, t_v4, glsl;
} HtiMod;

typedef struct HtiPlan {
    uint32_t var, ix;            /* the input variable and its fs_in_attr index (for the reasons) */
    uint32_t p_in_f32;           /* OpTypePointer Input f32 of the module's own per-vertex loads */
    uint32_t c[4];               /* the module's OpConstant u32 0..3 */
    uint32_t p2[4][4], np2[4];   /* the game's F2 results per component (np2[k] of them) */
    int nocontr;                 /* the module's FSub / Fma carry NoContraction */
    uint32_t I, J;               /* the module's barycentric sources of the reference chain */
    uint32_t node_at[HTI_MAX_NODES], nnodes; /* the I / J trees, post order (word offsets), cloned per splice */
    uint32_t nids, nwords, ndecor;           /* per splice: new ids, words, NoContraction ids */
} HtiPlan;

/* 1 when ptr_type is Pointer(Input, OpTypeArray(t_v4, OpConstant t_u32 3)) (the variable's PerVertexKHR / Flat flags are the
 * caller's test) */
int hti_is_array3_v4(const HtiMod* M, uint32_t ptr_type);
/* 1 = plan made; 0 = refused with why ("F4: ...") */
int hti_plan(const HtiMod* M, uint32_t var, uint32_t ix, HtiPlan* p, char* why, size_t why_n);
/* 1 when id is one of the game's F2 results of component k */
int hti_is_comp(const HtiPlan* p, uint32_t id, uint32_t k);
/* one splice for the template's "OpLoad t_v4 %r <var>": appends p->nwords words at o + *ow (cap = total words of o), takes p->nids
 * ids from *next_id, appends the NoContraction ids to nc (*n_nc, nc_cap). 1 = ok, 0 = no room. */
int hti_emit(const HtiMod* M, const HtiPlan* p, uint32_t r, uint32_t* next_id, uint32_t* o, size_t cap, size_t* ow, uint32_t* nc,
             uint32_t* n_nc, uint32_t nc_cap);
