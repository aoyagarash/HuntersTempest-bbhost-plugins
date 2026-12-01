/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_cldist.h - r2 F5: shadPS4 v0.21.0's NVIDIA clip-distance emulation, recognised exactly (spirv_emit_context.cpp:447-490,
 * 594-657; inject_clip_distance_attributes.cpp; emit_spirv_special.cpp EmitDiscardCond). With it:
 *   FS: an Input "cldist_attr0" (float4) at Location 0, every fs_in_attr<i> at its export slot + 1, and at the top of the entry
 *       block four discards: for k = 0..3  %a = AccessChain(Input f32, cldist, k); %l = Load; %c = FOrdLessThan(%l, 0.0);
 *       SelectionMerge %m None; BranchConditional %c %kill %m; %kill: DemoteToHelperInvocation; Branch %m; %m: ...
 *       (the rest of the game's entry block continues in the fourth %m)
 *   VS: an Output "cldist_attr0" (float4) at Location 0, every out_attr<i> at Location i + 1.
 * The patchers treat the emulation input / output as not theirs and read the game's own attributes by name / export slot; the
 * fourth merge block ends the "entry region" (where the entry block's checks look). Anything else named cldist_attr*: refused.
 * Read only, bounded, HeapAlloc. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* 0 = no cldist name; 1 = recognised: *var, *region_label_at = word offset of the fourth merge block's OpLabel;
 * -1 = refused (why = "F5: ...") */
int htcl_fs(const uint32_t* w, uint32_t n, uint32_t entry_label_at, uint32_t* var, uint32_t* region_label_at, char* why, size_t why_n);
/* 0 = no cldist name; 1 = recognised (*var); -1 = refused (why) */
int htcl_vs(const uint32_t* w, uint32_t n, uint32_t* var, char* why, size_t why_n);
