/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_patch.c - see htwet_patch.h. The checks are DESIGN_JA.md 6.1 (w003_study); every one must hold, else refused.
 * w005: htp_patch_ex(ib): ib 0 = HTT_VARIANT (WET-12, w004c's output word for word), ib 1 = HTT_VARIANT13 (+ the indoor boxes).
 * w008 (stage 2, S4): ONE floor template, HTGW-WET-16 (bbhost 0.5.8.6), HTT_VARIANT[has_fc0][has_vn][lift]; ib only names the run
 * (the indoor boxes are data: hdr.z 0 = none). lift = the floor table's flag (bb10e440 / 1c3953c6: kWetFnLift). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_patch.h"
#include "htwet_spv.h"
#include "htwet_tmpl.h"
#include "htwet_tmpl_wb.h" /* r3: the wet boxes (HTT_VARIANT_WB; only with g_htp_wb) */
#include "htwet_floor.h"
#include "htwet_cbofs.h"  /* port_nvidia_fix F1 / F3 */
#include "htwet_interp.h" /* port_nvidia_fix F4 */
#include "htwet_prew.h"   /* port_nvidia_fix F2 + F4-4 */
#include "htwet_cldist.h" /* r2 F5 */

int g_htp_skip_out_loc7; /* HTL-1 */
int g_htp_wb; /* r3: 1 = this run's floors get the wet-box template (ht_wet_boxes.txt usable at the start; set once, before any patch) */

#define OPC_SourceContinued 2u
#define OPC_Source 3u
#define OPC_SourceExtension 4u
#define OPC_Name 5u
#define OPC_MemberName 6u
#define OPC_String 7u
#define OPC_Line 8u
#define OPC_Extension 10u
#define OPC_ExtInstImport 11u
#define OPC_MemoryModel 14u
#define OPC_EntryPoint 15u
#define OPC_ExecutionMode 16u
#define OPC_Capability 17u
#define OPC_TypeBool 20u
#define OPC_TypeInt 21u
#define OPC_TypeFloat 22u
#define OPC_TypeVector 23u
#define OPC_TypePointer 32u
#define OPC_Constant 43u
#define OPC_Function 54u
#define OPC_FunctionEnd 56u
#define OPC_Variable 59u
#define OPC_Load 61u
#define OPC_Store 62u
#define OPC_CopyMemory 63u
#define OPC_CopyMemorySized 64u
#define OPC_AccessChain 65u
#define OPC_InBoundsAccessChain 66u
#define OPC_PtrAccessChain 67u
#define OPC_Decorate 71u
#define OPC_MemberDecorate 72u
#define OPC_DecorationGroup 73u
#define OPC_GroupDecorate 74u
#define OPC_GroupMemberDecorate 75u
#define OPC_CopyObject 83u
#define OPC_Bitcast 124u
#define OPC_FMul 133u
#define OPC_Phi 245u
#define OPC_Label 248u
#define OPC_Kill 252u
#define OPC_Return 253u
#define OPC_ReturnValue 254u
#define OPC_Unreachable 255u
#define OPC_NoLine 317u
#define OPC_ModuleProcessed 330u
#define OPC_ExecutionModeId 331u
#define OPC_DecorateId 332u
#define OPC_TerminateInvocation 4416u
#define OPC_DecorateString 5632u
#define OPC_MemberDecorateString 5633u
#define DEC_Location 30u
#define SC_Input 1u
#define SC_Output 3u
#define SC_StorageBuffer 12u
#define SC_Uniform 2u /* port_nvidia_fix F3: Lantern's uniform_constant_buffers (dword layout) */
#define OPC_TypeArray 28u
#define OPC_ExtInst 12u
#define OPC_CompositeExtract 81u
#define OPC_FSub 131u
#define DEC_BuiltIn 11u
#define DEC_Flat 14u
#define DEC_NoContraction 42u
#define DEC_PerVertexKHR 5285u
#define CAP_Int64 11u
#define CAP_PSBA 5347u
#define MAX_BOUND (1u << 20)

static const char kExtPsb[] = "SPV_KHR_physical_storage_buffer";

void htp_free(uint32_t* p)
{
    if (p) HeapFree(GetProcessHeap(), 0, p);
}

int htp_floor_index(uint32_t lo)
{
    int a = 0, b = HTF_COUNT - 1;
    while (a <= b) {
        int m = (a + b) / 2;
        if (HTF_TABLE[m].hash == lo) return m;
        if (HTF_TABLE[m].hash < lo) a = m + 1;
        else b = m - 1;
    }
    return -1;
}

typedef struct Mod {
    const uint32_t* w;
    uint32_t n, bound;
    uint32_t* def;   /* id -> word offset of its defining instruction (0 = none) */
    uint32_t* loc;   /* id -> Location + 1 (0 = none) */
    uint8_t* flg;    /* port_nvidia_fix: id -> HTI_F_* (PerVertexKHR / NoContraction / Flat) */
    uint32_t* bi;    /* port_nvidia_fix: id -> BuiltIn + 1 (0 = none) */
} Mod;

#define OPC(m, at) ((m)->w[at] & 0xffffu)
#define WC(m, at) ((m)->w[at] >> 16)

static uint32_t def_op(const Mod* m, uint32_t id) { return (id && id < m->bound && m->def[id]) ? OPC(m, m->def[id]) : 0u; }
static const uint32_t* def_w(const Mod* m, uint32_t id) { return (id && id < m->bound && m->def[id]) ? m->w + m->def[id] : NULL; }
static const uint32_t* cb_def(const void* ctx, uint32_t id) { return def_w((const Mod*)ctx, id); } /* port_nvidia_fix: HtcbDef */

/* the u32 value of an OpConstant of type u32id, or -1 */
static int64_t const_u32(const Mod* m, uint32_t id, uint32_t u32id)
{
    const uint32_t* d = def_w(m, id);
    if (!d || (d[0] & 0xffffu) != OPC_Constant || (d[0] >> 16) != 4u || d[1] != u32id) return -1;
    return (int64_t)d[3];
}

#define FAIL(...) do { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, __VA_ARGS__); rc = HTP_REFUSED; goto done; } while (0)

/* operand is the OpBitcast f32 of an OpLoad u32 of AccessChain(cb, 0, k) (port_nvidia_fix F1: or of index IAdd(k, off), off = the
 * scene cb's dword offset chain; 0 = the constant index of AMD) */
static int is_cb_word(const Mod* m, uint32_t id, uint32_t cb, uint32_t k, uint32_t u32id, uint32_t f32id, uint32_t off)
{
    const uint32_t* b = def_w(m, id);
    const uint32_t* l;
    const uint32_t* a;
    int64_t kk;
    uint32_t o2;
    if (!b || (b[0] & 0xffffu) != OPC_Bitcast || b[1] != f32id) return 0;
    l = def_w(m, b[3]);
    if (!l || (l[0] & 0xffffu) != OPC_Load || l[1] != u32id) return 0;
    a = def_w(m, l[3]);
    if (!a || (a[0] & 0xffffu) != OPC_AccessChain || (a[0] >> 16) != 6u || a[3] != cb) return 0;
    return const_u32(m, a[4], u32id) == 0 && htcb_index(cb_def, m, a[5], u32id, &kk, &o2, NULL) && kk == (int64_t)k && o2 == off;
}

/* operand is the OpLoad f32 of AccessChain(var, comp) */
static int is_attr_comp(const Mod* m, uint32_t id, uint32_t var, uint32_t comp, uint32_t u32id, uint32_t f32id)
{
    const uint32_t* l = def_w(m, id);
    const uint32_t* a;
    if (!l || (l[0] & 0xffffu) != OPC_Load || l[1] != f32id) return 0;
    a = def_w(m, l[3]);
    if (!a || (a[0] & 0xffffu) != OPC_AccessChain || (a[0] >> 16) != 5u || a[3] != var) return 0;
    return const_u32(m, a[4], u32id) == (int64_t)comp;
}

/* port_nvidia_fix F4-4: 1 when a blob of whole instructions has an OpLoad (wc 4) of var (the anchors may be loaded only in PRE) */
static int blob_loads(const uint32_t* b, uint32_t n, uint32_t var)
{
    uint32_t at = 0;
    while (at < n) {
        const uint32_t wc = b[at] >> 16;
        if (!wc || wc > n - at) return 1;
        if ((b[at] & 0xffffu) == OPC_Load && wc == 4u && b[at + 3] == var) return 1;
        at += wc;
    }
    return 0;
}

int htp_patch(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t** out, size_t* out_words, HtPatchInfo* info, char* why,
              size_t why_n)
{
    return htp_patch_ex(code, nwords, addr, 0, out, out_words, info, why, why_n);
}

int htp_patch_ex(const uint32_t* code, size_t nwords, uint64_t addr, int ib, uint32_t** out, size_t* out_words, HtPatchInfo* info, char* why,
                 size_t why_n)
{
    Mod M;
    Mod* m = &M;
    SpvMarker mk;
    HtPatchInfo inf;
    int rc = HTP_NOT_FLOOR, fi, k;
    uint32_t at, n;
    uint32_t last_cap = 0, last_ext = 0, mm_at = 0, fn_at = 0, n_fn = 0, n_ep = 0, ep_model = 0xffffffffu, decor_at = 0;
    uint32_t entry_label = 0, ret_at = 0, n_ret = 0, n_bad_term = 0, prev_at = 0, n_glsl = 0, glsl = 0, cap_int64 = 0, cap_psb = 0, ext_psb = 0;
    uint32_t t_f32 = 0, t_u32 = 0, t_i32 = 0, t_u64 = 0, t_bool = 0, t_v2 = 0, t_v3 = 0, t_v4 = 0, n_dup = 0;
    uint32_t p_in_v4 = 0, p_out_v4 = 0, p_sb_u32 = 0;
    uint32_t fc[6] = {0, 0, 0, 0, 0, 0}, apos = 0, avn = 0;
    uint32_t fc_cnt[6][4];
    uint32_t cbs[8], cbmask_lo[8], cbmask_hi[8], ncb = 0, cb = 0;
    uint32_t ext[HTT_EXT_COUNT];
    const HtTmpl* T;
    uint32_t* o = NULL;
    size_t ow = 0, cap;
    int in_entry = 0, entry_done = 0, output_read = 0, n_fc_ac = 0;
    uint32_t fc_ac_id[64], fc_ac_var[64], fc_ac_comp[64];
    uint32_t attr_name_id[32], attr_name_ix[32], n_attr_names = 0;
    /* port_nvidia_fix: F1 / F3 (cb offset, Uniform cb), F4 (NV-form anchors), F5 (clip-distance emulation names) */
    uint32_t cb_off = 0, cl_name_id[8], n_cl_names = 0;
    uint32_t cl_var = 0, cl_region = 0; /* r2 F5: shadPS4's NVIDIA clip-distance emulation (htwet_cldist.c) */
    HtCbOff cb_ch;
    int apos_p = 0, avn_p = 0;
    HtiMod HM;
    HtiPlan plan_pos, plan_vn;

    memset(&M, 0, sizeof M);
    memset(&inf, 0, sizeof inf);
    memset(fc_cnt, 0, sizeof fc_cnt);
    memset(ext, 0, sizeof ext);
    memset(&cb_ch, 0, sizeof cb_ch);
    memset(&HM, 0, sizeof HM);
    memset(&plan_pos, 0, sizeof plan_pos);
    memset(&plan_vn, 0, sizeof plan_vn);
    inf.floor_index = -1;
    if (why && why_n) why[0] = 0;
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (!code || nwords < 5 || !out || !out_words || !addr) { rc = HTP_NOT_FLOOR; goto done; }
    if (spv_marker(code, nwords * 4u, &mk) != SPV_MARKER) { rc = HTP_NOT_FLOOR; goto done; }
    inf.hash = mk.hash;
    if ((mk.hash >> 32) != 0) { rc = HTP_NOT_FLOOR; goto done; }
    fi = htp_floor_index((uint32_t)mk.hash);
    if (fi < 0) { rc = HTP_NOT_FLOOR; goto done; }
    inf.floor_index = fi;
    inf.pos_loc = HTF_TABLE[fi].pos;
    inf.vn_loc = HTF_TABLE[fi].vn;
    /* ---- 1. header and instruction stream ---- */
    if (code[0] != 0x07230203u) FAIL("1: magic");
    if (code[1] < 0x00010500u || code[1] > 0x00010600u) FAIL("1: SPIR-V version 0x%x (want 1.5 .. 1.6)", code[1]);
    if (code[3] == 0 || code[3] > MAX_BOUND) FAIL("1: id bound %u", code[3]);
    if (code[4] != 0) FAIL("1: schema %u", code[4]);
    M.w = code;
    M.n = (uint32_t)nwords;
    M.bound = code[3];
    inf.words_in = M.n;
    inf.bound_in = M.bound;
    M.def = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    M.loc = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    M.flg = (uint8_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound);
    M.bi = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    if (!M.def || !M.loc || !M.flg || !M.bi) FAIL("out of memory");
    n = M.n;
    for (at = 5; at < n;) {
        uint32_t wc = WC(m, at), op = OPC(m, at), rid = 0;
        if (wc == 0 || wc > n - at) FAIL("1: broken instruction at word %u", at);
        /* definitions are recorded only for the opcodes the checks look up */
        switch (op) {
        case OPC_TypeBool: case OPC_TypeInt: case OPC_TypeFloat: case OPC_TypeVector: case OPC_TypePointer:
        case OPC_TypeArray: /* port_nvidia_fix F4-1 */
            if (wc >= 2) rid = M.w[at + 1];
            break;
        case OPC_Constant: case OPC_Variable: case OPC_Load: case OPC_AccessChain: case OPC_InBoundsAccessChain: case OPC_Bitcast:
        /* port_nvidia_fix (one merged list for F1 and F4): the offset chain, the interpolation chains and their I / J trees */
        case HTCB_OP_IADD: case HTCB_OP_SRL: case HTCB_OP_BFE: case OPC_ExtInst: case OPC_CompositeExtract: case OPC_FSub: case OPC_FMul:
            if (wc >= 3) rid = M.w[at + 2];
            break;
        default: break;
        }
        if (rid) {
            if (rid >= M.bound) FAIL("1: id %u >= bound %u", rid, M.bound);
            if (M.def[rid]) FAIL("1: id %u defined twice", rid);
            M.def[rid] = at;
        }
        switch (op) {
        case OPC_Capability:
            last_cap = at;
            if (wc == 2 && M.w[at + 1] == CAP_Int64) cap_int64 = 1;
            if (wc == 2 && M.w[at + 1] == CAP_PSBA) cap_psb = 1;
            break;
        case OPC_Extension:
            last_ext = at;
            if (wc >= 2 && (wc - 1) * 4u >= sizeof kExtPsb && !memcmp(M.w + at + 1, kExtPsb, sizeof kExtPsb)) ext_psb = 1;
            break;
        case OPC_ExtInstImport:
            if (wc >= 3 && (wc - 2) * 4u >= 13u && !memcmp(M.w + at + 2, "GLSL.std.450", 13)) { n_glsl++; glsl = M.w[at + 1]; }
            break;
        case OPC_MemoryModel: mm_at = at; break;
        case OPC_Name:
            /* shadPS4 names fragment input i "fs_in_attr<i>" (spirv_emit_context.cpp:470); its Location is the VS export slot
             * (input.param_index), which can differ from i - the table's attrN is i */
            if (wc >= 3 && wc <= 7 && M.w[at + 1] < M.bound && !memcmp(M.w + at + 2, "fs_in_attr", 10)) {
                const char* nm = (const char*)(M.w + at + 2);
                size_t lim = (size_t)(wc - 2) * 4u, q = 10;
                uint32_t v = 0;
                int digits = 0;
                while (q < lim && nm[q] >= '0' && nm[q] <= '9' && digits < 3) { v = v * 10u + (uint32_t)(nm[q] - '0'); q++; digits++; }
                /* port_nvidia_fix F4-1 (a): shadPS4's NV form names the per-vertex input fs_in_attr<i>_p; the same index */
                if (digits && q + 2 < lim && nm[q] == '_' && nm[q + 1] == 'p' && nm[q + 2] == 0) q += 2;
                if (digits && q < lim && nm[q] == 0 && n_attr_names < 32) { attr_name_id[n_attr_names] = M.w[at + 1]; attr_name_ix[n_attr_names] = v; n_attr_names++; }
            }
            /* port_nvidia_fix F5: shadPS4's clip-distance emulation input (NVIDIA) */
            /* fix-r1: wc >= 5 = at least 12 name bytes, so the 11-byte compare stays inside the instruction */
            if (wc >= 5 && wc <= 7 && M.w[at + 1] < M.bound && !memcmp(M.w + at + 2, "cldist_attr", 11) && n_cl_names < 8) cl_name_id[n_cl_names++] = M.w[at + 1];
            break;
        case OPC_EntryPoint: n_ep++; if (wc >= 2) ep_model = M.w[at + 1]; break;
        case OPC_Decorate:
            if (wc == 4 && M.w[at + 2] == DEC_Location && M.w[at + 1] < M.bound) M.loc[M.w[at + 1]] = M.w[at + 3] + 1u;
            if (M.w[at + 1] < M.bound) { /* port_nvidia_fix F4-1 (b) */
                if (wc == 3 && M.w[at + 2] == DEC_PerVertexKHR) M.flg[M.w[at + 1]] |= HTI_F_PERVTX;
                if (wc == 3 && M.w[at + 2] == DEC_NoContraction) M.flg[M.w[at + 1]] |= HTI_F_NOCONTR;
                if (wc == 3 && M.w[at + 2] == DEC_Flat) M.flg[M.w[at + 1]] |= HTI_F_FLAT;
                if (wc == 4 && M.w[at + 2] == DEC_BuiltIn) M.bi[M.w[at + 1]] = M.w[at + 3] + 1u;
            }
            break;
        case OPC_Function: n_fn++; fn_at = at; break;
        case OPC_Label:
            if (fn_at && !entry_label) { entry_label = at; in_entry = 1; }
            else if (in_entry) { in_entry = 0; entry_done = 1; }
            break;
        case OPC_Return:
            n_ret++;
            ret_at = at;
            if (OPC(m, prev_at) != OPC_Label) FAIL("5: the block of OpReturn holds more than its label");
            break;
        case OPC_Kill: case OPC_ReturnValue: case OPC_Unreachable: case OPC_TerminateInvocation: n_bad_term++; break;
        default: break;
        }
        if (!decor_at && at > 5) {
            switch (op) {
            case OPC_Capability: case OPC_Extension: case OPC_ExtInstImport: case OPC_MemoryModel: case OPC_EntryPoint:
            case OPC_ExecutionMode: case OPC_ExecutionModeId: case OPC_String: case OPC_Source: case OPC_SourceContinued:
            case OPC_SourceExtension: case OPC_Name: case OPC_MemberName: case OPC_ModuleProcessed: case OPC_Decorate:
            case OPC_MemberDecorate: case OPC_DecorationGroup: case OPC_GroupDecorate: case OPC_GroupMemberDecorate:
            case OPC_DecorateId: case OPC_DecorateString: case OPC_MemberDecorateString: case OPC_Line: case OPC_NoLine:
                break;
            default:
                decor_at = at;
                break;
            }
        }
        (void)entry_done;
        prev_at = at;
        at += wc;
    }
    if (at != n) FAIL("1: stream does not end at the module end");
    /* ---- 2. one fragment entry point, one function, Logical GLSL450 ---- */
    if (n_ep != 1 || ep_model != 4u) FAIL("2: entry points %u (model %u), want one Fragment", n_ep, ep_model);
    if (n_fn != 1) FAIL("2: %u functions, want 1", n_fn);
    if (!mm_at || WC(m, mm_at) != 3 || M.w[mm_at + 1] != 0u || M.w[mm_at + 2] != 1u) FAIL("2: memory model is not Logical GLSL450");
    if (cap_psb || ext_psb) FAIL("2: the module already uses physical storage buffers");
    if (!last_cap || !decor_at || !entry_label) FAIL("2: no capability / type section / entry block");
    if (n_glsl != 1) FAIL("3: GLSL.std.450 imported %u times", n_glsl);
    if (!cap_int64) FAIL("3: no Int64 capability");
    if (n_cl_names) { /* r2 F5: the emulation shape exactly (its input is not ours; the entry region ends with the fourth discard's merge) */
        char w5[160];
        if (htcl_fs(code, n, entry_label, &cl_var, &cl_region, w5, sizeof w5) <= 0) FAIL("%s", w5[0] ? w5 : "F5: clip-distance emulation input present (NVIDIA)");
    }
    /* ---- 3. types (each exactly once) ---- */
    for (at = 5; at < n; at += WC(m, at)) {
        uint32_t op = OPC(m, at), wc = WC(m, at);
        const uint32_t* w = M.w + at;
#define ONE(var) do { if (var) n_dup++; var = w[1]; } while (0)
        if (op == OPC_TypeFloat && wc == 3 && w[2] == 32u) ONE(t_f32);
        else if (op == OPC_TypeInt && wc == 4 && w[2] == 32u && w[3] == 0u) ONE(t_u32);
        else if (op == OPC_TypeInt && wc == 4 && w[2] == 32u && w[3] == 1u) ONE(t_i32);
        else if (op == OPC_TypeInt && wc == 4 && w[2] == 64u && w[3] == 0u) ONE(t_u64);
        else if (op == OPC_TypeBool && wc == 2) ONE(t_bool);
        else if (op == OPC_Function) break;
#undef ONE
    }
    for (at = 5; at < n && OPC(m, at) != OPC_Function; at += WC(m, at)) {
        const uint32_t* w = M.w + at;
        if (OPC(m, at) == OPC_TypeVector && WC(m, at) == 4 && w[2] == t_f32 && t_f32) {
            if (w[3] == 2u) { if (t_v2) n_dup++; t_v2 = w[1]; }
            if (w[3] == 3u) { if (t_v3) n_dup++; t_v3 = w[1]; }
            if (w[3] == 4u) { if (t_v4) n_dup++; t_v4 = w[1]; }
        }
    }
    if (n_dup || !t_f32 || !t_u32 || !t_i32 || !t_u64 || !t_bool || !t_v2 || !t_v3 || !t_v4) FAIL("3: base types missing or duplicated");
    /* port_nvidia_fix F4: the module view for the interpolation matcher */
    HM.w = M.w; HM.n = M.n; HM.bound = M.bound; HM.fn_at = fn_at; HM.def = M.def; HM.flags = M.flg; HM.builtin = M.bi;
    HM.t_f32 = t_f32; HM.t_u32 = t_u32; HM.t_v3 = t_v3; HM.t_v4 = t_v4; HM.glsl = glsl;
    /* pointer types (pointers may repeat: any matching one is recorded per variable below) */
    /* ---- 4. outputs and inputs by Location ---- */
    for (at = 5; at < n && OPC(m, at) != OPC_Function; at += WC(m, at)) {
        const uint32_t* w = M.w + at;
        if (OPC(m, at) == OPC_Variable && WC(m, at) >= 4) {
            const uint32_t* pt = def_w(m, w[1]);
            uint32_t id = w[2], sc = w[3], lc = M.loc[id];
            int is_v4 = pt && (pt[0] & 0xffffu) == OPC_TypePointer && pt[2] == sc && pt[3] == t_v4;
            if (sc == SC_Output && lc == 8u && g_htp_skip_out_loc7) { /* HTL-1 (Lantern): its extra Location 7 output is left alone */
            } else if (sc == SC_Output && lc) {
                if (lc - 1u > 5u || !is_v4) FAIL("4: output at Location %u is not a float4 0..5", lc - 1u);
                if (fc[lc - 1u]) FAIL("4: two outputs at Location %u", lc - 1u);
                fc[lc - 1u] = id;
                p_out_v4 = w[1];
            } else if (sc == SC_Input) {
                uint32_t j, ix = 0xffffffffu;
                /* port_nvidia_fix F4-1 (c): the NV form is decided by TYPE (Pointer(Input, v4[3]), PerVertexKHR, not Flat), per variable */
                const int nv = !is_v4 && hti_is_array3_v4(&HM, w[1]) && (M.flg[id] & HTI_F_PERVTX) && !(M.flg[id] & HTI_F_FLAT);
                for (j = 0; j < n_attr_names; j++)
                    if (attr_name_id[j] == id) ix = attr_name_ix[j];
                for (j = 0; j < n_cl_names; j++) /* port_nvidia_fix F5 (1); r2: only an input htcl_fs did not recognise */
                    if (cl_name_id[j] == id && id != cl_var) FAIL("F5: clip-distance emulation input present (NVIDIA)");
                if (cl_var && id == cl_var) continue; /* r2 F5: the emulation's cldist_attr0 (Location 0): not one of the game's inputs */
                if (ix == inf.pos_loc) {
                    if (apos) FAIL("6: two inputs named fs_in_attr%u", ix);
                    if (!is_v4 && !nv) FAIL("6: the position input fs_in_attr%u is not a float4", inf.pos_loc);
                    apos = id;
                    apos_p = nv;
                    p_in_v4 = w[1];
                } else if (inf.vn_loc != 255u && ix == inf.vn_loc) {
                    if (is_v4) avn = id; /* else: no vertex normal (vy = 2) */
                    else if (nv) { avn = id; avn_p = 1; } /* port_nvidia_fix F4-1 */
                }
            } else if (sc == SC_Output && !lc) {
                /* built-in outputs (frag depth, sample mask): not touched */
            }
        }
    }
    (void)p_in_v4;
    (void)p_out_v4;
    for (k = 1; k <= 5; k++)
        if (!fc[k]) FAIL("4: no output at Location %d", k);
    if (!apos) FAIL("6: no float4 input named fs_in_attr%u (the table's position input)", inf.pos_loc);
    /* port_nvidia_fix F4-2: the plans of the NV-form anchors (the template loads APOS and, with a vertex normal, AVN; the row check
     * reads pos.w) */
    if (apos_p && !hti_plan(&HM, apos, inf.pos_loc, &plan_pos, why, why_n)) { rc = HTP_REFUSED; goto done; }
    if (avn_p && !hti_plan(&HM, avn, inf.vn_loc, &plan_vn, why, why_n)) { rc = HTP_REFUSED; goto done; }
    inf.apos_p = apos_p;
    inf.avn_p = avn_p;
    inf.has_fc0 = fc[0] != 0;
    inf.has_vn = avn != 0;
    /* uses of the outputs: per component exactly one store, never a load */
    for (at = 5; at < n; at += WC(m, at)) {
        const uint32_t* w = M.w + at;
        uint32_t op = OPC(m, at), wc = WC(m, at), v;
        if ((op == OPC_AccessChain || op == OPC_InBoundsAccessChain) && wc >= 5) {
            for (v = 0; v < 6; v++)
                if (fc[v] && w[3] == fc[v]) break;
            if (v < 6) {
                int64_t c = wc == 5 ? const_u32(m, w[4], t_u32) : -1;
                if (c < 0 || c > 3) FAIL("4: frag_color%u indexed by a non-constant", v);
                if (n_fc_ac >= 64) FAIL("4: too many output access chains");
                fc_ac_id[n_fc_ac] = w[2];
                fc_ac_var[n_fc_ac] = v;
                fc_ac_comp[n_fc_ac] = (uint32_t)c;
                n_fc_ac++;
            }
        } else if (op == OPC_PtrAccessChain || op == OPC_CopyMemory || op == OPC_CopyMemorySized || op == OPC_CopyObject) {
            for (v = 0; v < 6; v++)
                if (fc[v] && wc >= 4 && (w[1] == fc[v] || w[2] == fc[v] || w[3] == fc[v])) output_read = 1;
        }
    }
    for (at = 5; at < n; at += WC(m, at)) {
        const uint32_t* w = M.w + at;
        uint32_t op = OPC(m, at), wc = WC(m, at), v;
        int j;
        if (op == OPC_Load && wc >= 4) {
            for (v = 0; v < 6; v++)
                if (fc[v] && w[3] == fc[v]) output_read = 1;
            for (j = 0; j < n_fc_ac; j++)
                if (w[3] == fc_ac_id[j]) output_read = 1;
        } else if (op == OPC_Store && wc >= 3) {
            for (v = 0; v < 6; v++)
                if (fc[v] && w[1] == fc[v]) { fc_cnt[v][0]++; fc_cnt[v][1]++; fc_cnt[v][2]++; fc_cnt[v][3]++; }
            for (j = 0; j < n_fc_ac; j++)
                if (w[1] == fc_ac_id[j]) fc_cnt[fc_ac_var[j]][fc_ac_comp[j]]++;
        }
    }
    if (output_read) FAIL("4: the shader reads an output");
    for (k = 0; k < 6; k++) {
        int c;
        if (!fc[k]) continue;
        for (c = 0; c < 4; c++)
            if (fc_cnt[k][c] != 1) FAIL("4: frag_color%d.%c stored %u times (want 1)", k, "xyzw"[c], fc_cnt[k][c]);
    }
    /* ---- 5. termination ---- */
    if (n_ret != 1) FAIL("5: %u OpReturn (want 1)", n_ret);
    if (n_bad_term) FAIL("5: OpKill / OpReturnValue / OpUnreachable / OpTerminateInvocation present (%u)", n_bad_term);
    /* ---- 6. scene cb: the storage buffer whose dwords 20..35 (entry block) and 183 / 187 / 191 are read ---- */
    {
        uint32_t entry_end = cl_region ? cl_region + WC(m, cl_region) : entry_label + WC(m, entry_label); /* r2 F5: + the discards */
        /* port_nvidia_fix F1 / F3: per candidate the dword offset of its reads (0 = constant index) and whether two differ */
        uint32_t cboff[8], cbmix[8], cbsc[8];
        HtCbOff cbch[8];
        int uvec4_seen = 0, mixed_full = 0, jsel = -1;
        while (entry_end < n && OPC(m, entry_end) != OPC_Label && OPC(m, entry_end) != OPC_FunctionEnd) entry_end += WC(m, entry_end);
        for (at = 5; at < n; at += WC(m, at)) {
            const uint32_t* w = M.w + at;
            const uint32_t* bv;
            int64_t i0, kk;
            uint32_t j, off = 0;
            HtCbOff ch;
            if (OPC(m, at) != OPC_AccessChain || WC(m, at) != 6u) continue;
            bv = def_w(m, w[3]);
            if (!bv || (bv[0] & 0xffffu) != OPC_Variable || (bv[3] != SC_StorageBuffer && bv[3] != SC_Uniform)) continue;
            i0 = const_u32(m, w[4], t_u32);
            if (i0 != 0) continue;
            if (bv[3] == SC_Uniform && htcb_v4u_ptr(cb_def, m, w[1], t_u32)) { uvec4_seen = 1; continue; }
            memset(&ch, 0, sizeof ch);
            if (!htcb_index(cb_def, m, w[5], t_u32, &kk, &off, &ch)) continue;
            for (j = 0; j < ncb; j++)
                if (cbs[j] == w[3]) break;
            if (j == ncb) {
                if (ncb >= 8) continue;
                cbs[ncb] = w[3];
                cbmask_lo[ncb] = cbmask_hi[ncb] = 0;
                cboff[ncb] = off;
                cbch[ncb] = ch;
                cbmix[ncb] = 0;
                cbsc[ncb] = bv[3];
                ncb++;
            } else if (cboff[j] != off) cbmix[j] = 1;
            if (kk >= 20 && kk <= 35 && at > entry_label && at < entry_end) {
                const uint32_t* pt = def_w(m, w[1]);
                if (pt && (pt[0] & 0xffffu) == OPC_TypePointer && pt[2] == bv[3] && pt[3] == t_u32) {
                    cbmask_lo[j] |= 1u << (uint32_t)(kk - 20);
                    p_sb_u32 = w[1];
                }
            }
            if (kk == 183) cbmask_hi[j] |= 1u;
            if (kk == 187) cbmask_hi[j] |= 2u;
            if (kk == 191) cbmask_hi[j] |= 4u;
        }
        for (k = 0; k < (int)ncb; k++) {
            if (cbmask_lo[k] == 0xffffu && cbmask_hi[k] == 7u) {
                if (cbmix[k]) { mixed_full = 1; continue; } /* port_nvidia_fix F1 (c) */
                if (cb) FAIL("6: two storage buffers look like the scene cb");
                cb = cbs[k];
                jsel = k;
            }
        }
        if (!cb && mixed_full) FAIL("6: the scene cb is read with two different offsets");
        if (!cb && uvec4_seen) FAIL("6: Lantern uvec4 constant buffers (BB_UBO_DWORDS=0) are not supported");
        if (!cb || !p_sb_u32) FAIL("6: no scene cb (dwords 20..35 in the entry block and 183 / 187 / 191)");
        inf.cb_var = cb;
        cb_off = cboff[jsel];
        cb_ch = cbch[jsel];
        inf.cb_off = cb_off;
        inf.cb_sc = cbsc[jsel];
    }
    /* c[23 + 4r] * p.w for r = 0..3: the four rows of the game's own position formula use the table's input */
    {
        int r;
        for (r = 0; r < 4; r++) {
            int found = 0;
            for (at = entry_label; at < n && !found; at += WC(m, at)) {
                const uint32_t* w = M.w + at;
                if (OPC(m, at) != OPC_FMul || WC(m, at) != 5u || w[1] != t_f32) continue;
                /* port_nvidia_fix F1 (d) + F4-3 (one edit): the cb word may be biased; pos.w may be the game's own P2 result */
                if ((is_cb_word(m, w[3], cb, 23u + 4u * (uint32_t)r, t_u32, t_f32, cb_off) &&
                     (is_attr_comp(m, w[4], apos, 3u, t_u32, t_f32) || (apos_p && hti_is_comp(&plan_pos, w[4], 3u)))) ||
                    (is_cb_word(m, w[4], cb, 23u + 4u * (uint32_t)r, t_u32, t_f32, cb_off) &&
                     (is_attr_comp(m, w[3], apos, 3u, t_u32, t_f32) || (apos_p && hti_is_comp(&plan_pos, w[3], 3u)))))
                    found = 1;
            }
            if (!found) FAIL("6: row %d: no c[%d] * attr%u.w (cb %%%u, input %%%u; the position input is not the table's)", r, 23 + 4 * r, inf.pos_loc, cb, apos);
        }
    }
    /* ---- 8. entry block starts with neither OpVariable nor OpPhi ---- */
    {
        uint32_t first = entry_label + WC(m, entry_label);
        if (first >= n || OPC(m, first) == OPC_Variable || OPC(m, first) == OPC_Phi) FAIL("8: the entry block starts with OpVariable / OpPhi");
    }
    /* ---- assemble ---- */
    (void)ib;
    T = g_htp_wb ? &HTT_VARIANT_WB[inf.has_fc0 ? 1 : 0][inf.has_vn ? 1 : 0][HTF_TABLE[inf.floor_index].lift ? 1 : 0] /* r3: + the wet boxes */
                 : &HTT_VARIANT[inf.has_fc0 ? 1 : 0][inf.has_vn ? 1 : 0][HTF_TABLE[inf.floor_index].lift ? 1 : 0]; /* w008: WET-16 */
    if ((uint64_t)M.bound + T->nloc >= MAX_BOUND) FAIL("bound overflow");
    ext[HTT_EXT_F32] = t_f32; ext[HTT_EXT_U32] = t_u32; ext[HTT_EXT_I32] = t_i32; ext[HTT_EXT_U64] = t_u64; ext[HTT_EXT_BOOL] = t_bool;
    ext[HTT_EXT_V2] = t_v2; ext[HTT_EXT_V3] = t_v3; ext[HTT_EXT_V4] = t_v4; ext[HTT_EXT_GLSL] = glsl; ext[HTT_EXT_CB] = cb;
    ext[HTT_EXT_SBU32] = p_sb_u32; ext[HTT_EXT_APOS] = apos; ext[HTT_EXT_AVN] = avn;
    for (k = 0; k < 6; k++) ext[HTT_EXT_FC0 + k] = fc[k];
    cap = (size_t)n + T->nw + 2u + 1u + (sizeof kExtPsb + 3u) / 4u + 8u;
    o = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, cap * 4u);
    if (!o) FAIL("out of memory");
    {
        /* relocate the template once into a scratch copy */
        uint32_t* t = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)T->nw * 4u);
        uint32_t i;
        /* port_nvidia_fix B5: the PRE rewrite (F2 cb offset + F4-4 anchors), only with an offset or an NV-form anchor; else the memcpy */
        const int rew = cb_off != 0 || apos_p || avn_p;
        uint32_t* pre_buf = NULL;
        size_t pre_w = 0;
        uint32_t n_spl = 0, nc_ids[64], n_nc = 0, q;
        if (!t) FAIL("out of memory");
        memcpy(t, T->w, (size_t)T->nw * 4u);
        for (i = 0; i < T->nrel; i++) {
            uint32_t wi = T->rel[i] >> 8, code8 = T->rel[i] & 0xffu;
            if (wi >= T->nw) { HeapFree(GetProcessHeap(), 0, t); FAIL("template reloc out of range"); }
            if (code8 == 0x80u) t[wi] = M.bound + t[wi];
            else if (code8 == 0xFEu) t[wi] = (uint32_t)addr;
            else if (code8 == 0xFFu) t[wi] = (uint32_t)(addr >> 32);
            else if (code8 < HTT_EXT_COUNT) {
                if (!ext[code8]) { HeapFree(GetProcessHeap(), 0, t); FAIL("template needs EXT slot %u the module lacks", code8); }
                t[wi] = ext[code8];
            } else { HeapFree(GetProcessHeap(), 0, t); FAIL("template reloc code 0x%x", code8); }
        }
        if (rew) {
            HtPreAnchor an[2];
            int nan = 0;
            size_t pcap, cap2;
            char w2[160];
            uint32_t* o2;
            if (cb_off && (htcb_count_cb_ac(t + T->decor_at, T->decor_n, cb) || htcb_count_cb_ac(t + T->glob_at, T->glob_n, cb) ||
                           htcb_count_cb_ac(t + T->post_at, T->post_n, cb))) {
                HeapFree(GetProcessHeap(), 0, t);
                FAIL("template reads the scene cb outside PRE");
            }
            if (apos_p) { an[nan].var = apos; an[nan].plan = &plan_pos; nan++; }
            if (avn_p) { an[nan].var = avn; an[nan].plan = &plan_vn; nan++; }
            for (k = 0; k < nan; k++)
                if (blob_loads(t + T->decor_at, T->decor_n, an[k].var) || blob_loads(t + T->glob_at, T->glob_n, an[k].var) ||
                    blob_loads(t + T->post_at, T->post_n, an[k].var)) {
                    HeapFree(GetProcessHeap(), 0, t);
                    FAIL("F4: the template loads an NV-form input outside PRE");
                }
            pcap = htpre_cap(t + T->pre_at, T->pre_n, cb, an, nan);
            pre_buf = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, pcap * 4u);
            if (!pre_buf) { HeapFree(GetProcessHeap(), 0, t); FAIL("out of memory"); }
            if (!htpre_rewrite(&HM, t + T->pre_at, T->pre_n, cb, cb_off ? &cb_ch : NULL, an, nan, M.bound + T->nloc, pre_buf, pcap, &pre_w,
                               &inf.n_extra_ids, &n_spl, nc_ids, &n_nc, 64u, w2, sizeof w2)) {
                HeapFree(GetProcessHeap(), 0, pre_buf);
                HeapFree(GetProcessHeap(), 0, t);
                FAIL("%s", w2);
            }
            if ((uint64_t)M.bound + T->nloc + inf.n_extra_ids >= MAX_BOUND) {
                HeapFree(GetProcessHeap(), 0, pre_buf);
                HeapFree(GetProcessHeap(), 0, t);
                FAIL("bound overflow");
            }
            cap2 = cap + (pre_w > T->pre_n ? pre_w - T->pre_n : 0u) + 3u * n_nc;
            o2 = (uint32_t*)HeapReAlloc(GetProcessHeap(), 0, o, cap2 * 4u);
            if (!o2) { HeapFree(GetProcessHeap(), 0, pre_buf); HeapFree(GetProcessHeap(), 0, t); FAIL("out of memory"); }
            o = o2;
            cap = cap2;
            inf.n_splices = n_spl;
        }
        memcpy(o, code, 5u * 4u);
        o[3] = M.bound + T->nloc + inf.n_extra_ids;
        ow = 5;
        if (!last_ext) last_ext = last_cap;
        for (at = 5; at < n; at += WC(m, at)) {
            uint32_t wc = WC(m, at);
            if (at == decor_at) {
                memcpy(o + ow, t + T->decor_at, (size_t)T->decor_n * 4u);
                ow += T->decor_n;
                for (q = 0; q < n_nc; q++) { o[ow++] = (3u << 16) | OPC_Decorate; o[ow++] = nc_ids[q]; o[ow++] = DEC_NoContraction; }
            }
            if (at == fn_at) { memcpy(o + ow, t + T->glob_at, (size_t)T->glob_n * 4u); ow += T->glob_n; }
            if (at == ret_at) { memcpy(o + ow, t + T->post_at, (size_t)T->post_n * 4u); ow += T->post_n; }
            memcpy(o + ow, code + at, (size_t)wc * 4u);
            if (at == mm_at) o[ow + 1] = 5348u; /* PhysicalStorageBuffer64 */
            ow += wc;
            if (at == last_cap) { o[ow++] = (2u << 16) | OPC_Capability; o[ow++] = CAP_PSBA; }
            if (at == last_ext) {
                uint32_t sw = (uint32_t)((sizeof kExtPsb + 3u) / 4u);
                o[ow] = ((1u + sw) << 16) | OPC_Extension;
                memset(o + ow + 1, 0, sw * 4u);
                memcpy(o + ow + 1, kExtPsb, sizeof kExtPsb);
                ow += 1u + sw;
            }
            if (at == entry_label) {
                if (rew) { memcpy(o + ow, pre_buf, pre_w * 4u); ow += pre_w; }
                else { memcpy(o + ow, t + T->pre_at, (size_t)T->pre_n * 4u); ow += T->pre_n; }
            }
        }
        if (pre_buf) HeapFree(GetProcessHeap(), 0, pre_buf);
        HeapFree(GetProcessHeap(), 0, t);
        if (ow > cap) FAIL("internal: output overflow");
    }
    inf.bound_out = M.bound + T->nloc + inf.n_extra_ids;
    inf.words_out = (uint32_t)ow;
    *out = o;
    *out_words = ow;
    o = NULL;
    rc = HTP_PATCHED;
done:
    if (o) HeapFree(GetProcessHeap(), 0, o);
    if (M.def) HeapFree(GetProcessHeap(), 0, M.def);
    if (M.loc) HeapFree(GetProcessHeap(), 0, M.loc);
    if (M.flg) HeapFree(GetProcessHeap(), 0, M.flg);
    if (M.bi) HeapFree(GetProcessHeap(), 0, M.bi);
    if (info) *info = inf;
    return rc;
}

/* w006: FNV-64 of the floor template words, for the pipeline cache file's header.
 * w008 (C1): the WET-16 words of all 8 variants after a stage salt ("w008 WET-16 s2", and ib in it), so no pipeline cached by
 * w006 / w007 (WET-12 / WET-13 words, 64 KiB slots) is ever reused; the header check refuses the old file ("templates changed"). */
uint64_t htp_template_fnv(int ib)
{
    static const char kSalt[] = "htwet w008 0.9.1-s2 HTGW-WET-16 slots 128 KiB";
    uint64_t h = 0xcbf29ce484222325ull;
    int a, b, c;
    uint32_t i;
    for (i = 0; kSalt[i]; i++) { h ^= (unsigned char)kSalt[i]; h *= 0x100000001b3ull; }
    h ^= (uint64_t)(ib ? 0x13u : 0x12u);
    h *= 0x100000001b3ull;
    for (a = 0; a < 2; a++)
        for (b = 0; b < 2; b++)
            for (c = 0; c < 2; c++) {
                const HtTmpl* t = &HTT_VARIANT[a][b][c];
                for (i = 0; i < t->nw; i++) { h ^= t->w[i]; h *= 0x100000001b3ull; }
                for (i = 0; i < t->nrel; i++) { h ^= t->rel[i]; h *= 0x100000001b3ull; }
            }
    if (g_htp_wb) { /* r3: the wet-box run keys its own pipelines (no file: the key above, r2h2's exactly) */
        static const char kWb[] = "r3 HTGW-WET-16 + fix5 wet boxes";
        for (i = 0; kWb[i]; i++) { h ^= (unsigned char)kWb[i]; h *= 0x100000001b3ull; }
        for (a = 0; a < 2; a++)
            for (b = 0; b < 2; b++)
                for (c = 0; c < 2; c++) {
                    const HtTmpl* t = &HTT_VARIANT_WB[a][b][c];
                    for (i = 0; i < t->nw; i++) { h ^= t->w[i]; h *= 0x100000001b3ull; }
                    for (i = 0; i < t->nrel; i++) { h ^= t->rel[i]; h *= 0x100000001b3ull; }
                }
    }
    return h;
}
