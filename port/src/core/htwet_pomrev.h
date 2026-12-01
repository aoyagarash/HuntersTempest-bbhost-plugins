/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_pomrev.h - r2 POM stage 2 (C2, user decision 11-30): Lantern's parallax edit of the two POM floors (053bbf3b / 08ccd4c7),
 * recognised by SHAPE only and reverted to the module Lantern started from. Clean room: a C port of
 * port_nvidia_fix\pom_design\synth\tools\revert_check.py (no Lantern code). What it recognises (all of it, else OTHER):
 *   marks  : an f32 OpConstant 0.0671105608 / 0.00583714992 / 52.9829189 (none = PLAIN: FragCoord alone is no mark)
 *   jitter : the single OpLoad of a BuiltIn FragCoord input -> CompositeExtract 0 / 1 -> FMul by the two IGN constants -> FAdd
 *            -> Fract -> FMul 52.98 -> Fract -> FMul = off (every link single use)
 *   off    : FSub(1.0, off) -> Bitcast -> one OpPhi operand (back to the module's f32-typed 0x3F800000 constant);
 *            FMul(off, d) -> FSub(uv, .) -> one OpPhi operand (back to uv)
 *   steps  : OpConvertFToS(FMul(x, 1.5)) with a single-use 1.5 constant above the additions (back to x)
 *   cavity : FClamp(p, 0, 1) -> FMul(., k) -> FSub(1, .) = factor -> FMul(obj, factor) -> OpStore (back to obj, at most 6 stores),
 *            the depth phis feeding p above the additions are additions too
 *   closure: every non-constant id at or above the lowest addition is a recognised addition; after the strip no use of a removed
 *            id remains and no id at or above the lowest addition is defined (then the bound goes back to it)
 * Bounded (words <= 4 Mi, bound <= 4 Mi), HeapAlloc only, every index checked. */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { HTPR_PLAIN = 0, HTPR_LANTERN = 1, HTPR_OTHER = 2 };

typedef struct HtPomRev {
    int phis, steps, cavity, additions;
    uint32_t n0;              /* the lowest addition id (= the bound of the reverted copy) */
    uint32_t words_in, words_out;
    char why[120];            /* OTHER: the first shape that did not fit */
} HtPomRev;

/* HTPR_LANTERN: *out = the reverted copy (HeapAlloc, free with htpr_free); PLAIN / OTHER: *out = NULL */
int htpr_revert(const uint32_t* w, size_t n, uint32_t** out, size_t* out_words, HtPomRev* info);
void htpr_free(uint32_t* p);
