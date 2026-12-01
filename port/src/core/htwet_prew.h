/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_prew.h - 2.0.0 NVIDIA / Intel fix (port_nvidia_fix B5): ONE rewrite of the template's PRE blob for F2 (the cb offset)
 * and F4-4 (the manual-interpolation anchors), used by the floor and the enemy patcher instead of their PRE memcpy, only when the
 * module has a cb offset or an NV-form anchor (AMD keeps the memcpy: byte-identical output). It runs before the module copy loop
 * into a scratch buffer, with ONE id counter (first_id = module bound + template locals), so the NoContraction decorations
 * (written at decor_at, before PRE in the copy order) know their ids. Order:
 *   1. the leading OpLabel (enemy PRE) and every OpVariable after it, as they are;
 *   2. with a cb offset and >= 1 cb read in PRE: the 4-instruction clone of the module's offset chain (AccessChain on the push
 *      variable, Load, BitFieldUExtract, ShiftRightLogical: the same push dword the module reads, so the same value);
 *   3. the rest one instruction at a time: a cb AccessChain (wc 6, word 3 == cb) gets OpIAdd(k, clone) in front of it and that
 *      as its index; an "OpLoad t_v4 %r <anchor>" of an NV-form anchor becomes hti_emit's splice; anything else is copied.
 * The template words, relocations and FNVs are not changed. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "htwet_cbofs.h"
#include "htwet_interp.h"

typedef struct HtPreAnchor {
    uint32_t var;          /* the module's NV-form input that the template loads */
    const HtiPlan* plan;
} HtPreAnchor;

/* 1 = ok (*ow words written to o, *n_ids new ids from first_id, *n_splices anchor loads replaced); 0 = refused (why) */
int htpre_rewrite(const HtiMod* M, const uint32_t* pre, uint32_t pre_n, uint32_t cb, const HtCbOff* c, const HtPreAnchor* an, int nan,
                  uint32_t first_id, uint32_t* o, size_t cap, size_t* ow, uint32_t* n_ids, uint32_t* n_splices, uint32_t* nc,
                  uint32_t* n_nc, uint32_t nc_cap, char* why, size_t why_n);
/* the largest number of words htpre_rewrite can write for this PRE (cap for the caller) */
size_t htpre_cap(const uint32_t* pre, uint32_t pre_n, uint32_t cb, const HtPreAnchor* an, int nan);
