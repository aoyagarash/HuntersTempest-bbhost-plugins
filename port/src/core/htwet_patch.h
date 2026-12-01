/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_patch.h - w003 SPIR-V patcher: adds the HT wet look (HTGW-WET-9 as SPIR-V, htwet_tmpl.h) to a shadPS4 floor PS.
 * Pure function of its inputs: no globals written, no Vulkan, no exceptions. Allocates the output with HeapAlloc
 * (GetProcessHeap); free it with htp_free. Any input that does not match the expected shape exactly -> HTP_REFUSED with a
 * reason, and the caller creates the original module. */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { HTP_NOT_FLOOR = 0, HTP_PATCHED = 1, HTP_REFUSED = -1 };

typedef struct HtPatchInfo {
    uint64_t hash;     /* OpString value (0 when none) */
    int floor_index;   /* index into HTF_TABLE, -1 when not a floor hash */
    int has_fc0;       /* frag_color0 (G-buffer normal) present */
    int has_vn;        /* the table's vertex-normal input present */
    uint32_t pos_loc, vn_loc, cb_var, bound_in, bound_out; /* pos_loc / vn_loc: the input index i of "fs_in_attr<i>" */
    uint32_t words_in, words_out;
    /* port_nvidia_fix (2.0.0 NVIDIA / Intel fix; appended): the scene cb's dword offset (0 = constant index, AMD) and storage class
     * (12 StorageBuffer, 2 Uniform), the NV-form (manual interpolation) anchors, and what the PRE rewrite added */
    uint32_t cb_off, cb_sc;
    int apos_p, avn_p;
    uint32_t n_extra_ids, n_splices;
} HtPatchInfo;

/* code / nwords: the module as the app passed it. addr: the data buffer's device address (nonzero).
 * Returns HTP_PATCHED (*out, *out_words set), HTP_NOT_FLOOR (no marker, high bits set, not in the table) or HTP_REFUSED. */
int htp_patch(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t** out, size_t* out_words, HtPatchInfo* info, char* why,
              size_t why_n);
/* w005: ib = 1 uses the HTGW-WET-13 template (the indoor dry boxes: bbhost 0.5.7); ib = 0 = htp_patch (w004c's output word for word) */
int htp_patch_ex(const uint32_t* code, size_t nwords, uint64_t addr, int ib, uint32_t** out, size_t* out_words, HtPatchInfo* info,
                 char* why, size_t why_n);
void htp_free(uint32_t* p);
/* w006: FNV-64 of the floor template words (ib 0 = WET-12, 1 = WET-13) */
uint64_t htp_template_fnv(int ib);
/* index into HTF_TABLE of the low 32 bits, or -1 */
int htp_floor_index(uint32_t lo);
/* HTL-1: 1 (Lantern mode) = an Output at Location 7 is left alone (Lantern's extra output); 0 = as before (refused) */
extern int g_htp_skip_out_loc7;
/* r3: 1 = the floors get HTT_VARIANT_WB (htwet_tmpl_wb.h, the fix5 wet boxes); set once at the start (ht_wet_boxes.txt usable), before
 * any patch and before htp_template_fnv; 0 = r2h2's output word for word */
extern int g_htp_wb;
