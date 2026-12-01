/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_epatch.c - see htwet_epatch.h (w004c: + the magenta variant and the paint bindings for H1). Checks (each must hold, else the module stays the game's):
 *   1 header, stream, ids; 2 one Fragment entry point, one function, Logical GLSL450, no PSB yet, GLSL.std.450 once, Int64;
 *   3 base types once each; 4 outputs float4 at Location 0..5 (+6 only for the glow families, which must have it), each component
 *     stored exactly once, never read; 5 one OpReturn, its block is OpLabel + OpReturn, no kill / unreachable; 6 the scene cb by
 *     shape (dwords 20..35 in the entry block and 183 / 187 / 191; exactly one storage buffer) and c[23 + 4r] * attr.w for the
 *     table's input (the w004a floor rules, htwet_patch.c 384-441); 7 no OpVariable inside the function (the PRE blob puts a new
 *     entry block before the original one);
 *   mode D (the 7 Bloody families): 8 exactly one sample of fs_img<paint>, its vec4 used only by OpCompositeExtract 0 and 1 in
 *     the sample's block; .x used once, by an OpFAdd whose other operand is an OpFMul (the game's gloss add); .y used only by
 *     its own square (one OpFMul); neither extract decorated; every use after insertion D;
 *     the k chain (e005 ht_ew_patch.c 7-17 in shadPS4's form: T = FAdd(FMul(A, g), X), D = FSub(T, g) once, G = FAdd(FMul(K, D),
 *     g) once, K = Bitcast(Load(AccessChain(storage buffer, 0, 24)))) gives insertion E; without it no E (k stays 1: no fill);
 *   mode P (the 4 post families): 8' no sample of any image looks like a paint gloss sample (the same test as 8). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_epatch.h"
#include "ht20_b2.h"
#include "htwet_spv.h"
#include "htwet_etmpl.h"
#include "htwet_cbofs.h"  /* port_nvidia_fix F1 / F3 */
#include "htwet_interp.h" /* port_nvidia_fix F4 */
#include "htwet_prew.h"   /* port_nvidia_fix F2 + F4-4 */
#include "htwet_cldist.h" /* r2 F5 */

HT20_TARGET_STORAGE int g_hte_skip_out_loc7; /* HTL-1 */
#ifdef HTE_GATE_PROBE
#include "htwet_etmpl_probe.h" /* w009 gate only: pass O_D's probe template (never in the DLL build) */
#endif

const HtEFamily HTE_FAM[HTE_FAMILIES] = {
    {0xe21e283au, "ColDifSpcBumpIbl_Bloody_Gbuf", 3, 4, 0, 0, 1, 0},
    {0x70bb42afu, "ColDifSpcBumpIbl_Bloody_Gbuf_[A]", 5, 4, 0, 1, 1, 1},
    {0xaa2a9925u, "ColDifSpcBumpIbl_Bloody_Df_Gbuf", 9, 3, 0, 0, 1, 0},
    {0x2be973acu, "SSSIbl_Bloody_Gbuf", 3, 4, 0, 0, 1, 0},
    {0x1c4c9a9fu, "SSSIbl_Bloody_Gbuf_[A]", 5, 4, 0, 1, 1, 1},
    {0x3d4aa26du, "SSSEmiIblGlow_Bloody_Gbuf", 3, 4, 1, 0, 1, 0},
    {0xc1986f33u, "ColDifSpcBumpEmiIblGlow_Bloody_Gbuf", 3, 4, 1, 0, 1, 0},
    {0xb9bb200eu, "ColDifSpcBumpIbl_Gbuf", -1, 3, 0, 0, 1, -1},
    {0x0f54e5f9u, "ColDifSpcBumpIbl_Gbuf_[A]", -1, 3, 0, 1, 1, -1},
    {0x7dc8d461u, "ColDifSpcBumpMulMaskIbl_Gbuf", -1, 5, 0, 0, 1, -1},
    {0x2306872cu, "ColDifSpcBumpMulMaskIbl_Gbuf_[A]", -1, 5, 0, 1, 0, -1},
    /* w005: bbhost e006 (the blade, glow kept, the k chain's FMul in the reversed order) and e007 (cloth hems, discard kept) */
    {0xed6dfb99u, "ColDifSpcBumpEmiMulIbl_Bloody_Gbuf", 5, 5, 1, 0, 1, 0},
    {0x7090112du, "ColDifSpcBumpIbl_Bloody_Df_Gbuf_[A]", 10, 3, 0, 1, 1, 1},
    /* w009 (stage 3): bbhost e008's 7 more families (e015 ht_ew_table.h rows 36-52: paint image, position input, glow as e015's;
     * in_cache = in this PC's shadPS4 cache (%APPDATA% 11-25 or the w006 copy); 0 = runtime shape gate only) */
    {0xd655c9f1u, "ColDifSpcBumpEmiIblGlow_Bloody_Gbuf_[A]", 5, 4, 1, 1, 0, 1},
    {0xff0d534au, "ColDifSpcBumpTrIbl_Bloody_Gbuf_[A]", 5, 4, 0, 1, 0, 1},
    {0x9abe2f09u, "ColDifSpcBumpMulIbl_Bloody_Gbuf", 5, 5, 0, 0, 1, 0},
    {0x761f73e3u, "ColDifSpcBumpEmiIbl_Bloody_Gbuf", 3, 4, 1, 0, 1, 0},
    {0xaf56bad3u, "ColDifSpcBumpEmiIblGlow_Gbuf_[A]", -1, 3, 1, 1, 0, -1},
    {0x2390c887u, "ColDifSpcBumpEmiIblGlow_Gbuf", -1, 3, 1, 0, 1, -1},
    {0x2c48fce0u, "ColDifSpcBumpMulIbl_Gbuf", -1, 5, 0, 0, 1, -1},
    {0xdbeccd9cu, "GXFlver_Grass_Gbuf_[A]", -1, 2, 0, 1, 1, -1},
};

#define OPC_Nop 0u
#define OPC_Undef 1u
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
#define OPC_CompositeExtract 81u
#define OPC_CopyObject 83u
#define OPC_SampledImage 86u
#define OPC_ImageSampleImplicitLod 87u
#define OPC_ImageSampleExplicitLod 88u
#define OPC_ImageFetch 95u
#define OPC_ImageGather 96u
#define OPC_ImageWrite 99u
#define OPC_Bitcast 124u
#define OPC_FAdd 129u
#define OPC_FSub 131u
#define OPC_FMul 133u
#define OPC_EmitVertex 218u
#define OPC_EndPrimitive 219u
#define OPC_ControlBarrier 224u
#define OPC_MemoryBarrier 225u
#define OPC_AtomicStore 228u
#define OPC_Phi 245u
#define OPC_LoopMerge 246u
#define OPC_SelectionMerge 247u
#define OPC_Label 248u
#define OPC_Branch 249u
#define OPC_BranchConditional 250u
#define OPC_Switch 251u
#define OPC_Kill 252u
#define OPC_Return 253u
#define OPC_ReturnValue 254u
#define OPC_Unreachable 255u
#define OPC_NoLine 317u
#define OPC_ModuleProcessed 330u
#define OPC_ExecutionModeId 331u
#define OPC_DecorateId 332u
#define OPC_TerminateInvocation 4416u
#define OPC_Demote 5380u
#define OPC_DecorateString 5632u
#define OPC_MemberDecorateString 5633u
#define DEC_Location 30u
#define DEC_Binding 33u
#define DEC_DescriptorSet 34u
#define SC_Input 1u
#define SC_Output 3u
#define SC_Function 7u
#define SC_StorageBuffer 12u
#define SC_Uniform 2u /* port_nvidia_fix F3 */
#define DEC_BuiltIn 11u
#define DEC_Flat 14u
#define DEC_NoContraction 42u
#define DEC_PerVertexKHR 5285u
#define CAP_Int64 11u
#define CAP_PSBA 5347u
#define MAX_BOUND (1u << 20)

static const char kExtPsb[] = "SPV_KHR_physical_storage_buffer";

void hte_free(uint32_t* p)
{
    if (p) HeapFree(GetProcessHeap(), 0, p);
}

int hte_family(uint64_t hash)
{
    int i;
    if (hash >> 32) return -1;
    for (i = 0; i < HTE_FAMILIES; i++)
        if (HTE_FAM[i].hash == (uint32_t)hash) return i;
    return -1;
}

typedef struct Mod {
    const uint32_t* w;
    uint32_t n, bound;
    uint32_t* def;   /* id -> word offset of its defining instruction (0 = none) */
    uint32_t* loc;   /* id -> Location + 1 (0 = none) */
    uint8_t* deco;   /* id -> 1 if an OpDecorate other than Location / Binding / DescriptorSet targets it */
    uint32_t* bind;  /* w004c: id -> Binding + 1 (0 = none) */
    uint32_t* dset;  /* w004c: id -> DescriptorSet + 1 (0 = none) */
    uint8_t* flg;    /* port_nvidia_fix: id -> HTI_F_* */
    uint32_t* bi;    /* port_nvidia_fix: id -> BuiltIn + 1 */
    uint32_t fn_at, fn_end;
} Mod;

#define OPC(m, at) ((m)->w[at] & 0xffffu)
#define WC(m, at) ((m)->w[at] >> 16)

static const uint32_t* def_w(const Mod* m, uint32_t id) { return (id && id < m->bound && m->def[id]) ? m->w + m->def[id] : NULL; }
static uint32_t def_op(const Mod* m, uint32_t id) { const uint32_t* d = def_w(m, id); return d ? (d[0] & 0xffffu) : 0u; }
static const uint32_t* cb_def(const void* ctx, uint32_t id) { return def_w((const Mod*)ctx, id); } /* port_nvidia_fix: HtcbDef */

static int64_t const_u32(const Mod* m, uint32_t id, uint32_t u32id)
{
    const uint32_t* d = def_w(m, id);
    if (!d || (d[0] & 0xffffu) != OPC_Constant || (d[0] >> 16) != 4u || d[1] != u32id) return -1;
    return (int64_t)d[3];
}

/* port_nvidia_fix F1 (c): + the scene cb's dword offset (0 = the constant index of AMD) */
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

/* port_nvidia_fix F4-4: 1 when a blob of whole instructions has an OpLoad (wc 4) of var */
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

static int is_attr_comp(const Mod* m, uint32_t id, uint32_t var, uint32_t comp, uint32_t u32id, uint32_t f32id)
{
    const uint32_t* l = def_w(m, id);
    const uint32_t* a;
    if (!l || (l[0] & 0xffffu) != OPC_Load || l[1] != f32id) return 0;
    a = def_w(m, l[3]);
    if (!a || (a[0] & 0xffffu) != OPC_AccessChain || (a[0] >> 16) != 5u || a[3] != var) return 0;
    return const_u32(m, a[4], u32id) == (int64_t)comp;
}

/* function-body opcodes without a result id */
static int no_result(uint32_t op)
{
    switch (op) {
    case OPC_Nop: case OPC_Line: case OPC_NoLine: case OPC_Store: case OPC_CopyMemory: case OPC_CopyMemorySized: case OPC_ImageWrite:
    case OPC_EmitVertex: case OPC_EndPrimitive: case OPC_ControlBarrier: case OPC_MemoryBarrier: case OPC_AtomicStore:
    case OPC_LoopMerge: case OPC_SelectionMerge: case OPC_Branch: case OPC_BranchConditional: case OPC_Switch: case OPC_Kill:
    case OPC_Return: case OPC_ReturnValue: case OPC_Unreachable: case OPC_TerminateInvocation: case OPC_Demote: case OPC_FunctionEnd:
    case 256u: case 257u: /* OpLifetimeStart / Stop */
        return 1;
    default:
        return 0;
    }
}

/* uses of id in the function body: every word after the opcode word equal to id, the defining instruction's result word
 * excluded (a literal that happens to equal id over-counts: the caller then refuses - the safe side). first / last = the word
 * offsets of the first / last instruction that uses it; one = that instruction when exactly one instruction uses it */
static uint32_t uses_of(const Mod* m, uint32_t id, uint32_t* first_at, uint32_t* only_at)
{
    uint32_t at, n = 0, insts = 0, last_inst = 0, fa = 0;
    for (at = m->fn_at; at < m->fn_end; at += WC(m, at)) {
        uint32_t wc = WC(m, at), k, here = 0;
        for (k = 1; k < wc; k++)
            if (m->w[at + k] == id && !(m->def[id] == at && ((OPC(m, at) == OPC_Label && k == 1) || k == 2))) here++;
        if (here) {
            n += here;
            insts++;
            last_inst = at;
            if (!fa) fa = at;
        }
    }
    if (first_at) *first_at = fa;
    if (only_at) *only_at = insts == 1 ? last_inst : 0;
    return n;
}

/* the block (label word offset) holding the instruction at word offset `at` */
static uint32_t block_of(const Mod* m, uint32_t at)
{
    uint32_t p, lab = 0;
    for (p = m->fn_at; p < m->fn_end && p <= at; p += WC(m, p))
        if (OPC(m, p) == OPC_Label) lab = p;
    return lab;
}

/* is the vec4 sample result `nid` a paint gloss sample (8)? sets x / y ids and their extract offsets */
static int paint_like(const Mod* m, uint32_t nid, uint32_t* xid, uint32_t* yid, uint32_t* xat, uint32_t* yat, char* why, size_t why_n)
{
    uint32_t at, ex[2] = {0, 0}, exat[2] = {0, 0}, nex = 0, other = 0, fa, one, xu, yu, xuse_at, yuse_at;
    const uint32_t* t;
    for (at = m->fn_at; at < m->fn_end; at += WC(m, at)) {
        uint32_t wc = WC(m, at), k;
        if (OPC(m, at) == OPC_CompositeExtract && wc == 5 && m->w[at + 3] == nid) {
            uint32_t c = m->w[at + 4];
            if (c > 1 || ex[c]) { other++; continue; }
            ex[c] = m->w[at + 2];
            exat[c] = at;
            nex++;
            continue;
        }
        for (k = 1; k < wc; k++)
            if (m->w[at + k] == nid && !(m->def[nid] == at && k == 2)) other++;
    }
    if (nex != 2 || other) { _snprintf_s(why, why_n, _TRUNCATE, "the sample's vec4 has %u extracts .x/.y and %u other uses (want 2, 0)", nex, other); return 0; }
    xu = uses_of(m, ex[0], &fa, &one);
    xuse_at = one;
    t = one ? m->w + one : NULL;
    if (xu != 1 || !t || (t[0] & 0xffffu) != OPC_FAdd || (t[0] >> 16) != 5u ||
        def_op(m, t[3] == ex[0] ? t[4] : t[3]) != OPC_FMul) {
        _snprintf_s(why, why_n, _TRUNCATE, ".x is used %u times, not once by FAdd(FMul(..), x)", xu);
        return 0;
    }
    yu = uses_of(m, ex[1], &fa, &one);
    yuse_at = one;
    t = one ? m->w + one : NULL;
    if (yu != 2 || !t || (t[0] & 0xffffu) != OPC_FMul || (t[0] >> 16) != 5u || t[3] != ex[1] || t[4] != ex[1]) {
        _snprintf_s(why, why_n, _TRUNCATE, ".y is used %u times, not only by its own square", yu);
        return 0;
    }
    *xid = ex[0];
    *yid = ex[1];
    *xat = exat[0];
    *yat = exat[1];
    (void)xuse_at;
    (void)yuse_at;
    return 1;
}

#define FAIL(...) do { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, __VA_ARGS__); rc = HTE_REFUSED; goto done; } while (0)

int hte_patch(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t** out, size_t* out_words, HtEPatchInfo* info, char* why,
              size_t why_n)
{
    return hte_patch_ex(code, nwords, addr, HTE_VAR_WET, out, out_words, info, why, why_n);
}

static int patch_variant(uint32_t b2_eye, uint32_t b2_world, const uint32_t* code, size_t nwords, uint64_t addr, int variant, uint32_t** out, size_t* out_words, HtEPatchInfo* info,
                 char* why, size_t why_n)
{
    const int tb = (variant & HTE_VAR_TB) != 0; /* w011: e016 HTEW-TB-1 (the binary Tint) on WET / DRY */
    Mod M;
    Mod* m = &M;
    SpvMarker mk;
    HtEPatchInfo inf;
    const HtEFamily* F;
    int rc = HTE_NOT_ENEMY, k;
    uint32_t at, n;
    uint32_t last_cap = 0, last_ext = 0, mm_at = 0, fn_at = 0, n_fn = 0, n_ep = 0, ep_model = 0xffffffffu, decor_at = 0;
    uint32_t entry_label = 0, ret_at = 0, n_ret = 0, n_bad_term = 0, prev_at = 0, n_glsl = 0, glsl = 0, cap_int64 = 0, cap_psb = 0, ext_psb = 0;
    uint32_t t_f32 = 0, t_u32 = 0, t_i32 = 0, t_u64 = 0, t_bool = 0, t_v2 = 0, t_v3 = 0, t_v4 = 0, n_dup = 0;
    uint32_t p_sb_u32 = 0, n_fvar = 0, n_a0_bad = 0;
    uint32_t fc[7] = {0, 0, 0, 0, 0, 0, 0}, apos = 0;
    uint32_t fc_cnt[7][4];
    uint32_t cbs[8], cbmask_lo[8], cbmask_hi[8], ncb = 0, cb = 0;
    uint32_t ext[HTE_EXT_COUNT];
    uint32_t img_var = 0, n_img_names = 0, sample_at = 0, n_samples = 0, xid = 0, yid = 0, xat = 0, yat = 0, d_site = 0;
    uint32_t col_var = 0, n_col_names = 0; /* w004c */
    int mag = variant == HTE_VAR_MAGENTA, dins;
    uint32_t kid = 0, g_at = 0;
    const HtETmpl* T;
    uint32_t* o = NULL;
    size_t ow = 0, cap;
    int output_read = 0, n_fc_ac = 0;
    uint32_t fc_ac_id[64], fc_ac_var[64], fc_ac_comp[64];
    uint32_t attr_name_id[32], attr_name_ix[32], n_attr_names = 0;
    char imgname[16], colname[16];
    /* port_nvidia_fix: F1 / F3 (cb offset, Uniform cb), F4 (NV-form anchors), F5 (clip-distance emulation names) */
    uint32_t cb_off = 0, cl_name_id[8], n_cl_names = 0;
    uint32_t cl_var = 0, cl_region = 0; /* r2 F5: shadPS4's NVIDIA clip-distance emulation (htwet_cldist.c) */
    HtCbOff cb_ch;
    int apos_p = 0, a0_p = 0;
    HtiMod HM;
    HtiPlan plan_pos, plan_a0;

    variant &= ~HTE_VAR_TB;
    mag = variant == HTE_VAR_MAGENTA;
    memset(&M, 0, sizeof M);
    memset(&inf, 0, sizeof inf);
    memset(fc_cnt, 0, sizeof fc_cnt);
    memset(ext, 0, sizeof ext);
    memset(&cb_ch, 0, sizeof cb_ch);
    memset(&HM, 0, sizeof HM);
    memset(&plan_pos, 0, sizeof plan_pos);
    memset(&plan_a0, 0, sizeof plan_a0);
    inf.fam = -1;
    inf.paint_set = inf.paint_binding = inf.colour_set = inf.colour_binding = -1;
    inf.variant = variant;
    inf.tint_tb = tb;
    if (why && why_n) why[0] = 0;
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (!code || nwords < 5 || !out || !out_words || !addr) { rc = HTE_NOT_ENEMY; goto done; }
    if (spv_marker(code, nwords * 4u, &mk) != SPV_MARKER) { rc = HTE_NOT_ENEMY; goto done; }
    inf.hash = mk.hash;
    inf.fam = hte_family(mk.hash);
    if (inf.fam < 0) { rc = HTE_NOT_ENEMY; goto done; }
    F = &HTE_FAM[inf.fam];
    if (!b2_eye && F->hash == 0xdbeccd9cu) { rc = HTE_NOT_ENEMY; goto done; }
    if (b2_eye && (F->hash != 0xdbeccd9cu || variant != HTE_VAR_WET)) FAIL("GrassV requires the grass FS and wet variant");
    inf.mode_d = F->paint >= 0;
    _snprintf_s(imgname, sizeof imgname, _TRUNCATE, "fs_img%d", F->paint);
    _snprintf_s(colname, sizeof colname, _TRUNCATE, "fs_img%d", F->colour);
#ifdef HTE_GATE_PROBE
    if (variant != HTE_VAR_WET && variant != HTE_VAR_MAGENTA && variant != HTE_VAR_PROBE && variant != HTE_VAR_DRY) FAIL("variant %d", variant);
    if (variant == HTE_VAR_PROBE && F->paint < 0) FAIL("the probe variant is for the paint (D) families only");
#else
    if (variant != HTE_VAR_WET && variant != HTE_VAR_MAGENTA && variant != HTE_VAR_DRY) FAIL("variant %d", variant);
#endif
    if (variant == HTE_VAR_DRY && (F->paint < 0 || !hte_dry_row(mk.hash))) FAIL("the dry variant is for the 9 dry rows only (D families)");
    if (mag && F->paint < 0) FAIL("the magenta variant is for the paint (D) families only");
    if (tb && variant != HTE_VAR_WET && variant != HTE_VAR_DRY) FAIL("the binary Tint (HTE_VAR_TB) is for WET / DRY only");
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
    M.deco = (uint8_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound);
    M.bind = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    M.dset = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    M.flg = (uint8_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound);
    M.bi = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    if (!M.def || !M.loc || !M.deco || !M.bind || !M.dset || !M.flg || !M.bi) FAIL("out of memory");
    n = M.n;
    for (at = 5; at < n;) {
        uint32_t wc = WC(m, at), op = OPC(m, at), rid = 0;
        if (wc == 0 || wc > n - at) FAIL("1: broken instruction at word %u", at);
        if (fn_at && op != OPC_FunctionEnd) {
            if (op == OPC_Label) rid = wc >= 2 ? M.w[at + 1] : 0;
            else if (!no_result(op) && wc >= 3) rid = M.w[at + 2];
        } else if (!fn_at) {
            if (op >= 19u && op <= 39u) rid = wc >= 2 ? M.w[at + 1] : 0;                           /* types */
            else if ((op >= 43u && op <= 52u) || op == OPC_Variable || op == OPC_Undef) rid = wc >= 3 ? M.w[at + 2] : 0;
            else if (op == OPC_ExtInstImport || op == OPC_String || op == OPC_DecorationGroup) rid = wc >= 2 ? M.w[at + 1] : 0;
            else if (op == OPC_Function) rid = wc >= 3 ? M.w[at + 2] : 0;
        }
        if (op == OPC_Function && !fn_at) rid = wc >= 3 ? M.w[at + 2] : 0;
        if (rid) {
            if (rid >= M.bound) FAIL("1: id %u >= bound %u (opcode %u)", rid, M.bound, op);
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
            if (wc >= 3 && wc <= 7 && M.w[at + 1] < M.bound && !memcmp(M.w + at + 2, "fs_in_attr", 10)) {
                const char* nm = (const char*)(M.w + at + 2);
                size_t lim = (size_t)(wc - 2) * 4u, q = 10;
                uint32_t v = 0;
                int digits = 0;
                while (q < lim && nm[q] >= '0' && nm[q] <= '9' && digits < 3) { v = v * 10u + (uint32_t)(nm[q] - '0'); q++; digits++; }
                /* port_nvidia_fix F4-1 (a): shadPS4's NV-form name fs_in_attr<i>_p, the same index */
                if (digits && q + 2 < lim && nm[q] == '_' && nm[q + 1] == 'p' && nm[q + 2] == 0) q += 2;
                if (digits && q < lim && nm[q] == 0 && n_attr_names < 32) { attr_name_id[n_attr_names] = M.w[at + 1]; attr_name_ix[n_attr_names] = v; n_attr_names++; }
            }
            /* port_nvidia_fix F5: shadPS4's clip-distance emulation input (NVIDIA) */
            /* fix-r1: wc >= 5 = at least 12 name bytes, so the 11-byte compare stays inside the instruction */
            if (wc >= 5 && wc <= 7 && M.w[at + 1] < M.bound && !memcmp(M.w + at + 2, "cldist_attr", 11) && n_cl_names < 8) cl_name_id[n_cl_names++] = M.w[at + 1];
            if (F->paint >= 0 && wc >= 3 && M.w[at + 1] < M.bound) {
                size_t L = strlen(imgname), lim = (size_t)(wc - 2) * 4u;
                if (lim > L && !memcmp(M.w + at + 2, imgname, L) && ((const char*)(M.w + at + 2))[L] == 0) { img_var = M.w[at + 1]; n_img_names++; }
            }
            if (F->colour >= 0 && wc >= 3 && M.w[at + 1] < M.bound) { /* w004c: the colour image (logs only) */
                size_t L = strlen(colname), lim = (size_t)(wc - 2) * 4u;
                if (lim > L && !memcmp(M.w + at + 2, colname, L) && ((const char*)(M.w + at + 2))[L] == 0) { col_var = M.w[at + 1]; n_col_names++; }
            }
            break;
        case OPC_EntryPoint: n_ep++; if (wc >= 2) ep_model = M.w[at + 1]; break;
        case OPC_Decorate:
            if (wc >= 3 && M.w[at + 1] < M.bound) {
                if (wc == 4 && M.w[at + 2] == DEC_Location) M.loc[M.w[at + 1]] = M.w[at + 3] + 1u;
                else if (M.w[at + 2] != DEC_Binding && M.w[at + 2] != DEC_DescriptorSet) M.deco[M.w[at + 1]] = 1;
                if (wc == 4 && M.w[at + 2] == DEC_Binding) M.bind[M.w[at + 1]] = M.w[at + 3] + 1u;       /* w004c */
                if (wc == 4 && M.w[at + 2] == DEC_DescriptorSet) M.dset[M.w[at + 1]] = M.w[at + 3] + 1u;
                /* port_nvidia_fix F4-1 (b) */
                if (wc == 3 && M.w[at + 2] == DEC_PerVertexKHR) M.flg[M.w[at + 1]] |= HTI_F_PERVTX;
                if (wc == 3 && M.w[at + 2] == DEC_NoContraction) M.flg[M.w[at + 1]] |= HTI_F_NOCONTR;
                if (wc == 3 && M.w[at + 2] == DEC_Flat) M.flg[M.w[at + 1]] |= HTI_F_FLAT;
                if (wc == 4 && M.w[at + 2] == DEC_BuiltIn) M.bi[M.w[at + 1]] = M.w[at + 3] + 1u;
            }
            break;
        case OPC_Function: n_fn++; fn_at = at; break;
        case OPC_FunctionEnd: if (fn_at && !M.fn_end) M.fn_end = at; break;
        case OPC_Label:
            if (fn_at && !entry_label) entry_label = at;
            break;
        case OPC_Variable:
            if (fn_at && wc >= 4 && M.w[at + 3] == SC_Function) n_fvar++;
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
        prev_at = at;
        at += wc;
    }
    if (at != n) FAIL("1: stream does not end at the module end");
    M.fn_at = fn_at;
    if (!M.fn_end) FAIL("2: no OpFunctionEnd");
    /* ---- 2. one fragment entry point, one function, Logical GLSL450 ---- */
    if (n_ep != 1 || ep_model != 4u) FAIL("2: entry points %u (model %u), want one Fragment", n_ep, ep_model);
    if (n_fn != 1) FAIL("2: %u functions, want 1", n_fn);
    if (!mm_at || WC(m, mm_at) != 3 || M.w[mm_at + 1] != 0u || M.w[mm_at + 2] != 1u) FAIL("2: memory model is not Logical GLSL450");
    if (cap_psb || ext_psb) FAIL("2: the module already uses physical storage buffers");
    if (!last_cap || !decor_at || !entry_label) FAIL("2: no capability / type section / entry block");
    if (n_glsl != 1) FAIL("3: GLSL.std.450 imported %u times", n_glsl);
    if (!cap_int64) FAIL("3: no Int64 capability");
    if (n_cl_names) { /* r2 F5: the emulation shape exactly (its input is not ours; the game's attributes sit one Location up) */
        char w5[160];
        if (htcl_fs(code, n, entry_label, &cl_var, &cl_region, w5, sizeof w5) <= 0) FAIL("%s", w5[0] ? w5 : "F5: clip-distance emulation input present (NVIDIA)");
    }
    /* ---- 3. types (each exactly once) ---- */
    for (at = 5; at < fn_at; at += WC(m, at)) {
        uint32_t op = OPC(m, at), wc = WC(m, at);
        const uint32_t* w = M.w + at;
#define ONE(var) do { if (var) n_dup++; var = w[1]; } while (0)
        if (op == OPC_TypeFloat && wc == 3 && w[2] == 32u) ONE(t_f32);
        else if (op == OPC_TypeInt && wc == 4 && w[2] == 32u && w[3] == 0u) ONE(t_u32);
        else if (op == OPC_TypeInt && wc == 4 && w[2] == 32u && w[3] == 1u) ONE(t_i32);
        else if (op == OPC_TypeInt && wc == 4 && w[2] == 64u && w[3] == 0u) ONE(t_u64);
        else if (op == OPC_TypeBool && wc == 2) ONE(t_bool);
#undef ONE
    }
    for (at = 5; at < fn_at; at += WC(m, at)) {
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
    /* ---- 4. outputs and inputs ---- */
    for (at = 5; at < fn_at; at += WC(m, at)) {
        const uint32_t* w = M.w + at;
        if (OPC(m, at) == OPC_Variable && WC(m, at) >= 4) {
            const uint32_t* pt = def_w(m, w[1]);
            uint32_t id = w[2], sc = w[3], lc = M.loc[id];
            int is_v4 = pt && (pt[0] & 0xffffu) == OPC_TypePointer && pt[2] == sc && pt[3] == t_v4;
            if (sc == SC_Output && lc == 8u && g_hte_skip_out_loc7) { /* HTL-1 (Lantern): its extra Location 7 output is left alone */
            } else if (sc == SC_Output && lc) {
                uint32_t maxloc = F->glow ? 6u : 5u;
                if (lc - 1u > maxloc || !is_v4) FAIL("4: output at Location %u is not a float4 0..%u", lc - 1u, maxloc);
                if (fc[lc - 1u]) FAIL("4: two outputs at Location %u", lc - 1u);
                fc[lc - 1u] = id;
            } else if (sc == SC_Input) {
                uint32_t j, ix = 0xffffffffu;
                /* port_nvidia_fix F4-1 (c): the NV form is decided by TYPE, per variable */
                const int nv = !is_v4 && hti_is_array3_v4(&HM, w[1]) && (M.flg[id] & HTI_F_PERVTX) && !(M.flg[id] & HTI_F_FLAT);
                for (j = 0; j < n_attr_names; j++)
                    if (attr_name_id[j] == id) ix = attr_name_ix[j];
                for (j = 0; j < n_cl_names; j++) /* port_nvidia_fix F5 (1); r2: only an input htcl_fs did not recognise */
                    if (cl_name_id[j] == id && id != cl_var) FAIL("F5: clip-distance emulation input present (NVIDIA)");
                if (cl_var && id == cl_var) continue; /* r2 F5: the emulation's cldist_attr0 (Location 0): not one of the game's inputs */
                if (lc == (cl_var ? 2u : 1u)) { /* r2 F5: export slot 0 = Location 1 under the emulation */ /* w010: the Location 0 input (the dry mark's attr0); port_nvidia_fix F5 (2): named fs_in_attr*; F4-1: or NV form */
                    if (inf.a0 || !(is_v4 || nv) || ix == 0xffffffffu) n_a0_bad++;
                    else { inf.a0 = id; a0_p = nv; }
                }
                if (ix == F->pos) {
                    if (apos) FAIL("6: two inputs named fs_in_attr%u", ix);
                    if (!is_v4 && !nv) FAIL("6: the position input fs_in_attr%u is not a float4", (unsigned)F->pos);
                    apos = id;
                    apos_p = nv;
                }
            }
        }
    }
    for (k = 1; k <= 5; k++)
        if (!fc[k]) FAIL("4: no output at Location %d", k);
    if (F->glow && !fc[6]) FAIL("4: a glow family without the seventh output");
    if (!apos) FAIL("6: no float4 input named fs_in_attr%u (the table's position input)", (unsigned)F->pos);
    if (variant == HTE_VAR_DRY && (n_a0_bad || !inf.a0)) FAIL("dry: the Location 0 input is not one float4 (%u bad)", n_a0_bad);
    if (variant == HTE_VAR_DRY && inf.a0 == apos) FAIL("dry: the Location 0 input is the position input");
    /* port_nvidia_fix F4-2: plans only for what is needed (APOS: the templates + the row check, not grass; A0: the DD / DDT templates) */
    if (apos_p && F->hash != 0xdbeccd9cu && !hti_plan(&HM, apos, F->pos, &plan_pos, why, why_n)) { rc = HTE_REFUSED; goto done; }
    if (a0_p && variant == HTE_VAR_DRY && !hti_plan(&HM, inf.a0, 0u, &plan_a0, why, why_n)) { rc = HTE_REFUSED; goto done; }
    if (variant != HTE_VAR_DRY) a0_p = 0;
    inf.apos_p = apos_p;
    inf.a0_p = a0_p;
    for (at = 5; at < n; at += WC(m, at)) {
        const uint32_t* w = M.w + at;
        uint32_t op = OPC(m, at), wc = WC(m, at), v;
        if ((op == OPC_AccessChain || op == OPC_InBoundsAccessChain) && wc >= 5) {
            for (v = 0; v < 7; v++)
                if (fc[v] && w[3] == fc[v]) break;
            if (v < 7) {
                int64_t c = wc == 5 ? const_u32(m, w[4], t_u32) : -1;
                if (c < 0 || c > 3) FAIL("4: frag_color%u indexed by a non-constant", v);
                if (n_fc_ac >= 64) FAIL("4: too many output access chains");
                fc_ac_id[n_fc_ac] = w[2];
                fc_ac_var[n_fc_ac] = v;
                fc_ac_comp[n_fc_ac] = (uint32_t)c;
                n_fc_ac++;
            }
        } else if (op == OPC_PtrAccessChain || op == OPC_CopyMemory || op == OPC_CopyMemorySized || op == OPC_CopyObject) {
            for (v = 0; v < 7; v++)
                if (fc[v] && wc >= 4 && (w[1] == fc[v] || w[2] == fc[v] || w[3] == fc[v])) output_read = 1;
        }
    }
    for (at = 5; at < n; at += WC(m, at)) {
        const uint32_t* w = M.w + at;
        uint32_t op = OPC(m, at), wc = WC(m, at), v;
        int j;
        if (op == OPC_Load && wc >= 4) {
            for (v = 0; v < 7; v++)
                if (fc[v] && w[3] == fc[v]) output_read = 1;
            for (j = 0; j < n_fc_ac; j++)
                if (w[3] == fc_ac_id[j]) output_read = 1;
        } else if (op == OPC_Store && wc >= 3) {
            for (v = 0; v < 7; v++)
                if (fc[v] && w[1] == fc[v]) { fc_cnt[v][0]++; fc_cnt[v][1]++; fc_cnt[v][2]++; fc_cnt[v][3]++; }
            for (j = 0; j < n_fc_ac; j++)
                if (w[1] == fc_ac_id[j]) fc_cnt[fc_ac_var[j]][fc_ac_comp[j]]++;
        }
    }
    if (output_read) FAIL("4: the shader reads an output");
    for (k = 0; k < 7; k++) {
        int c;
        if (!fc[k]) continue;
        for (c = 0; c < 4; c++)
            if (fc_cnt[k][c] != 1) FAIL("4: frag_color%d.%c stored %u times (want 1)", k, "xyzw"[c], fc_cnt[k][c]);
    }
    /* ---- 5. termination ---- */
    if (n_ret != 1) FAIL("5: %u OpReturn (want 1)", n_ret);
    if (n_bad_term) FAIL("5: OpKill / OpReturnValue / OpUnreachable / OpTerminateInvocation present (%u)", n_bad_term);
    /* Grass obtains its camera from the frame block, so it has no scene-cb requirements. */
    if (F->hash != 0xdbeccd9cu) {
        uint32_t entry_end = cl_region ? cl_region + WC(m, cl_region) : entry_label + WC(m, entry_label); /* r2 F5: + the discards */
        /* port_nvidia_fix F1 / F3: as the floor (htwet_patch.c step 6) */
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
                if (cbmix[k]) { mixed_full = 1; continue; }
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
    if (F->hash != 0xdbeccd9cu) {
        int r;
        for (r = 0; r < 4; r++) {
            int found = 0;
            for (at = entry_label; at < n && !found; at += WC(m, at)) {
                const uint32_t* w = M.w + at;
                if (OPC(m, at) != OPC_FMul || WC(m, at) != 5u || w[1] != t_f32) continue;
                /* port_nvidia_fix F1 (c) + F4-3 (one edit) */
                if ((is_cb_word(m, w[3], cb, 23u + 4u * (uint32_t)r, t_u32, t_f32, cb_off) &&
                     (is_attr_comp(m, w[4], apos, 3u, t_u32, t_f32) || (apos_p && hti_is_comp(&plan_pos, w[4], 3u)))) ||
                    (is_cb_word(m, w[4], cb, 23u + 4u * (uint32_t)r, t_u32, t_f32, cb_off) &&
                     (is_attr_comp(m, w[3], apos, 3u, t_u32, t_f32) || (apos_p && hti_is_comp(&plan_pos, w[3], 3u)))))
                    found = 1;
            }
            if (!found) FAIL("6: row %d: no c[%d] * attr%u.w (the position input is not the table's)", r, 23 + 4 * r, (unsigned)F->pos);
        }
    }
    inf.apos = apos;
    /* ---- 7. no function variable (the new entry block goes before the original one) ---- */
    if (n_fvar) FAIL("7: %u OpVariable inside the function", n_fvar);
    /* ---- 8. paint sample (mode D) / no paint-like sample (mode P) ---- */
    for (at = fn_at; at < M.fn_end; at += WC(m, at)) {
        uint32_t op = OPC(m, at), wc = WC(m, at);
        const uint32_t* si;
        const uint32_t* li;
        uint32_t src;
        if (op < OPC_ImageSampleImplicitLod || op > OPC_ImageGather || wc < 5) continue;
        src = M.w[at + 3];
        si = def_w(m, src);
        if (si && (si[0] & 0xffffu) == OPC_SampledImage) src = si[3];
        li = def_w(m, src);
        if (F->paint >= 0) {
            if (li && (li[0] & 0xffffu) == OPC_Load && li[3] == img_var && img_var) {
                n_samples++;
                sample_at = at;
            }
        } else if (M.w[at + 1] == t_v4) {
            uint32_t x_, y_, xa, ya;
            char w2[96];
            if (paint_like(m, M.w[at + 2], &x_, &y_, &xa, &ya, w2, sizeof w2)) FAIL("8: a post family has a paint-like sample at word %u", at);
        }
    }
    if (F->paint >= 0) {
        char pw[128];
        uint32_t sblk, fa, one;
        if (n_img_names != 1 || !img_var) FAIL("8: %u variables named %s (want 1)", n_img_names, imgname);
        if (n_samples != 1) FAIL("8: %s sampled %u times (want 1)", imgname, n_samples);
        if ((OPC(m, sample_at) != OPC_ImageSampleImplicitLod && OPC(m, sample_at) != OPC_ImageSampleExplicitLod) || M.w[sample_at + 1] != t_v4)
            FAIL("8: the %s sample is not a float4 OpImageSample*Lod", imgname);
        if (!paint_like(m, M.w[sample_at + 2], &xid, &yid, &xat, &yat, pw, sizeof pw)) FAIL("8: %s: %s", imgname, pw);
        sblk = block_of(m, sample_at);
        if (block_of(m, xat) != sblk || block_of(m, yat) != sblk || xat < sample_at || yat < sample_at)
            FAIL("8: the .x / .y extracts are not in the sample's block after it");
        d_site = xat > yat ? xat : yat;
        if (M.deco[xid] || M.deco[yid]) FAIL("8: an extract of the paint sample is decorated");
        (void)uses_of(m, xid, &fa, &one);
        if (fa <= d_site) FAIL("8: .x is used before insertion D");
        (void)uses_of(m, yid, &fa, &one);
        if (fa <= d_site) FAIL("8: .y is used before insertion D");
        inf.sample_at = sample_at;
        inf.xid = xid;
        inf.yid = yid;
        /* the k chain (insertion E) */
        {
            uint32_t tat = 0, tid = 0, mulid, gs0, gs1, dat = 0, did = 0, nd = 0, g = 0, kmat = 0, kmid = 0, nkm = 0, gat_ = 0, ng = 0;
            const uint32_t* t;
            (void)uses_of(m, xid, &fa, &one);
            t = M.w + one;
            tid = t[2];
            tat = one;
            mulid = t[3] == xid ? t[4] : t[3];
            gs0 = def_w(m, mulid)[3];
            gs1 = def_w(m, mulid)[4];
            for (at = fn_at; at < M.fn_end; at += WC(m, at)) {
                const uint32_t* w = M.w + at;
                if (OPC(m, at) == OPC_FSub && WC(m, at) == 5u && w[3] == tid && (w[4] == gs0 || w[4] == gs1)) { nd++; dat = at; did = w[2]; g = w[4]; }
            }
            if (nd != 1) _snprintf_s(inf.kwhy, sizeof inf.kwhy, _TRUNCATE, "D = T - g occurs %u times", nd);
            else {
                for (at = fn_at; at < M.fn_end; at += WC(m, at)) {
                    const uint32_t* w = M.w + at;
                    if (OPC(m, at) == OPC_FMul && WC(m, at) == 5u && (w[3] == did || w[4] == did)) { nkm++; kmat = at; kmid = w[2]; kid = w[3] == did ? w[4] : w[3]; }
                }
                if (nkm != 1) _snprintf_s(inf.kwhy, sizeof inf.kwhy, _TRUNCATE, "K * D occurs %u times", nkm);
                else {
                    for (at = fn_at; at < M.fn_end; at += WC(m, at)) {
                        const uint32_t* w = M.w + at;
                        if (OPC(m, at) == OPC_FAdd && WC(m, at) == 5u && ((w[3] == kmid && w[4] == g) || (w[4] == kmid && w[3] == g))) { ng++; gat_ = at; }
                    }
                    if (ng != 1) _snprintf_s(inf.kwhy, sizeof inf.kwhy, _TRUNCATE, "G = K D + g occurs %u times", ng);
                    else {
                        const uint32_t* kb = def_w(m, kid);
                        const uint32_t* kl = kb && (kb[0] & 0xffffu) == OPC_Bitcast && kb[1] == t_f32 ? def_w(m, kb[3]) : NULL;
                        const uint32_t* ka = kl && (kl[0] & 0xffffu) == OPC_Load && kl[1] == t_u32 ? def_w(m, kl[3]) : NULL;
                        const uint32_t* kv = ka && (ka[0] & 0xffffu) == OPC_AccessChain && (ka[0] >> 16) == 6u ? def_w(m, ka[3]) : NULL;
                        int64_t kk24 = -1;
                        uint32_t ko = 0;
                        /* port_nvidia_fix F1 (d): K's buffer may be Uniform (Lantern) and its index IAdd(24, off) */
                        if (!kv || (kv[0] & 0xffffu) != OPC_Variable || (kv[3] != SC_StorageBuffer && kv[3] != SC_Uniform) ||
                            const_u32(m, ka[4], t_u32) != 0 || !htcb_index(cb_def, m, ka[5], t_u32, &kk24, &ko, NULL) || kk24 != 24)
                            _snprintf_s(inf.kwhy, sizeof inf.kwhy, _TRUNCATE, "K is not a storage buffer's dword 24");
                        else if (gat_ <= d_site)
                            _snprintf_s(inf.kwhy, sizeof inf.kwhy, _TRUNCATE, "the gloss line is before insertion D");
                        else {
                            inf.kfill = 1;
                            inf.kvar = ka[3];
                            inf.koff = ko;
                            g_at = gat_;
                        }
                    }
                }
            }
            (void)tat;
            (void)dat;
            (void)kmat;
            if (!inf.kfill) kid = 0;
        }
        inf.kid = kid;
        inf.gat = g_at;
        /* w004c: the bindings (H1: the push descriptor write of the gloss binding is the one the player check reads) */
        if (M.bind[img_var] && M.dset[img_var]) { inf.paint_binding = (int)(M.bind[img_var] - 1u); inf.paint_set = (int)(M.dset[img_var] - 1u); }
        if (n_col_names == 1 && col_var && M.bind[col_var] && M.dset[col_var]) {
            inf.colour_binding = (int)(M.bind[col_var] - 1u);
            inf.colour_set = (int)(M.dset[col_var] - 1u);
        }
    }
    /* ---- assemble ---- */
    {   /* w011: [4] DT / [5] PT / [6] DDT = the binary Tint of [0] D / [1] P / [3] DD (M never) */
        int vi = mag ? 2 : variant == HTE_VAR_DRY ? 3 : F->paint >= 0 ? 0 : 1;
        if (tb && !mag) vi = vi == 3 ? 6 : vi == 0 ? 4 : 5;
        if (F->hash == 0xdbeccd9cu) vi = tb ? 8 : 7;
        T = &HTE_VARIANT[vi];
    }
#ifdef HTE_GATE_PROBE
    if (variant == HTE_VAR_PROBE) T = &HTE_PROBE;
#endif
    dins = F->paint >= 0 && !mag; /* the D / E insertions and the extract renames (not for the magenta variant) */
    if ((uint64_t)M.bound + T->nloc >= MAX_BOUND) FAIL("bound overflow");
    ext[HTE_EXT_F32] = t_f32; ext[HTE_EXT_U32] = t_u32; ext[HTE_EXT_I32] = t_i32; ext[HTE_EXT_U64] = t_u64; ext[HTE_EXT_BOOL] = t_bool;
    ext[HTE_EXT_V2] = t_v2; ext[HTE_EXT_V3] = t_v3; ext[HTE_EXT_V4] = t_v4; ext[HTE_EXT_GLSL] = glsl; ext[HTE_EXT_CB] = cb;
    ext[HTE_EXT_B2_EYE] = b2_eye; ext[HTE_EXT_B2_WORLD] = b2_world;
    ext[HTE_EXT_SBU32] = p_sb_u32; ext[HTE_EXT_APOS] = apos;
    ext[HTE_EXT_A0] = variant == HTE_VAR_DRY ? inf.a0 : 0u; /* w010: only the DD template refers to it */
    ext[HTE_EXT_FC1] = fc[1]; ext[HTE_EXT_FC2] = fc[2]; ext[HTE_EXT_FC3] = fc[3]; ext[HTE_EXT_FC5] = fc[5];
    ext[HTE_EXT_ENTRY] = M.w[entry_label + 1];
    /* P variant: px / py / kval are unused (no D / E blob); D without the chain: kval unused (no E blob) - a valid id keeps the
     * one relocation loop simple */
    ext[HTE_EXT_PX] = xid ? xid : t_f32;
    ext[HTE_EXT_PY] = yid ? yid : t_f32;
    ext[HTE_EXT_KVAL] = kid ? kid : t_f32;
    cap = (size_t)n + T->nw + 2u + 1u + (sizeof kExtPsb + 3u) / 4u + 8u;
    o = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, cap * 4u);
    if (!o) FAIL("out of memory");
    {
        uint32_t* t = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)T->nw * 4u);
        uint32_t i;
        /* port_nvidia_fix B5: the PRE rewrite (F2 cb offset + F4-4 anchors), only with an offset or an NV-form anchor; else the memcpy */
        const int rew = cb_off != 0 || apos_p || a0_p;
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
            else if (code8 < HTE_EXT_COUNT) {
                if (!ext[code8]) { HeapFree(GetProcessHeap(), 0, t); FAIL("template needs EXT slot %u the module lacks", code8); }
                t[wi] = ext[code8];
            } else { HeapFree(GetProcessHeap(), 0, t); FAIL("template reloc code 0x%x", code8); }
        }
        if (apos_p && !plan_pos.var) { /* grass: no plan (its templates never load APOS) - make sure */
            if (blob_loads(t + T->decor_at, T->decor_n, apos) || blob_loads(t + T->glob_at, T->glob_n, apos) ||
                blob_loads(t + T->pre_at, T->pre_n, apos) || blob_loads(t + T->post_at, T->post_n, apos)) {
                HeapFree(GetProcessHeap(), 0, t);
                FAIL("F4: the template loads an NV-form input without a plan");
            }
        }
        if (rew) {
            HtPreAnchor an[2];
            int nan = 0, kq;
            size_t pcap, cap2;
            char w2[160];
            uint32_t* o2;
            if (cb_off && (htcb_count_cb_ac(t + T->decor_at, T->decor_n, cb) || htcb_count_cb_ac(t + T->glob_at, T->glob_n, cb) ||
                           htcb_count_cb_ac(t + T->post_at, T->post_n, cb) || (dins && htcb_count_cb_ac(t + T->d_at, T->d_n, cb)) ||
                           (dins && inf.kfill && htcb_count_cb_ac(t + T->e_at, T->e_n, cb)))) {
                HeapFree(GetProcessHeap(), 0, t);
                FAIL("template reads the scene cb outside PRE");
            }
            if (plan_pos.var) { an[nan].var = apos; an[nan].plan = &plan_pos; nan++; }
            if (plan_a0.var) { an[nan].var = inf.a0; an[nan].plan = &plan_a0; nan++; }
            for (kq = 0; kq < nan; kq++)
                if (blob_loads(t + T->decor_at, T->decor_n, an[kq].var) || blob_loads(t + T->glob_at, T->glob_n, an[kq].var) ||
                    blob_loads(t + T->post_at, T->post_n, an[kq].var) || (dins && blob_loads(t + T->d_at, T->d_n, an[kq].var)) ||
                    (dins && inf.kfill && blob_loads(t + T->e_at, T->e_n, an[kq].var))) {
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
                for (q = 0; q < n_nc; q++) { o[ow++] = (3u << 16) | OPC_Decorate; o[ow++] = nc_ids[q]; o[ow++] = 42u; }
            }
            if (at == fn_at) { memcpy(o + ow, t + T->glob_at, (size_t)T->glob_n * 4u); ow += T->glob_n; }
            if (at == entry_label) {
                if (rew) { memcpy(o + ow, pre_buf, pre_w * 4u); ow += pre_w; }
                else { memcpy(o + ow, t + T->pre_at, (size_t)T->pre_n * 4u); ow += T->pre_n; }
            }
            if (at == ret_at) { memcpy(o + ow, t + T->post_at, (size_t)T->post_n * 4u); ow += T->post_n; }
            memcpy(o + ow, code + at, (size_t)wc * 4u);
            if (at == mm_at) o[ow + 1] = 5348u; /* PhysicalStorageBuffer64 */
            if (dins && at == xat) o[ow + 2] = M.bound + T->x0;  /* the extracts get new ids; D defines the old ones */
            if (dins && at == yat) o[ow + 2] = M.bound + T->y0;
            ow += wc;
            if (at == last_cap) { o[ow++] = (2u << 16) | 17u; o[ow++] = CAP_PSBA; }
            if (at == last_ext) {
                uint32_t sw = (uint32_t)((sizeof kExtPsb + 3u) / 4u);
                o[ow] = ((1u + sw) << 16) | OPC_Extension;
                memset(o + ow + 1, 0, sw * 4u);
                memcpy(o + ow + 1, kExtPsb, sizeof kExtPsb);
                ow += 1u + sw;
            }
            if (dins && at == d_site) { memcpy(o + ow, t + T->d_at, (size_t)T->d_n * 4u); ow += T->d_n; }
            if (dins && inf.kfill && at == g_at) { memcpy(o + ow, t + T->e_at, (size_t)T->e_n * 4u); ow += T->e_n; }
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
    rc = HTE_PATCHED;
done:
    if (o) HeapFree(GetProcessHeap(), 0, o);
    if (M.def) HeapFree(GetProcessHeap(), 0, M.def);
    if (M.loc) HeapFree(GetProcessHeap(), 0, M.loc);
    if (M.deco) HeapFree(GetProcessHeap(), 0, M.deco);
    if (M.bind) HeapFree(GetProcessHeap(), 0, M.bind);
    if (M.dset) HeapFree(GetProcessHeap(), 0, M.dset);
    if (M.flg) HeapFree(GetProcessHeap(), 0, M.flg);
    if (M.bi) HeapFree(GetProcessHeap(), 0, M.bi);
    if (info) *info = inf;
    return rc;
}

int hte_patch_ex(const uint32_t* code, size_t nwords, uint64_t addr, int variant, uint32_t** out, size_t* out_words, HtEPatchInfo* info,
                 char* why, size_t why_n)
{
    if (!(variant & HTE_VAR_GRASS_V))
        return patch_variant(0,0,code,nwords,addr,variant,out,out_words,info,why,why_n);
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (info) memset(info,0,sizeof *info);
    uint32_t *decl = NULL, eye = 0, world = 0;
    size_t count = 0;
    if (!ht20_b2_inputs(code,nwords,&decl,&count,&eye,&world,why,why_n)) return HTE_REFUSED;
    int rc = patch_variant(eye,world,decl,count,addr,variant & ~HTE_VAR_GRASS_V,out,out_words,info,why,why_n);
    if (info) info->words_in = (uint32_t)nwords;
    hte_free(decl);
    return rc;
}

/* w006: FNV-64 of the enemy template words (D, P, M), for the pipeline cache file's header (w011: a list of variants) */
static uint64_t tmpl_fnv_of(const int* va, int nv)
{
    uint64_t h = ht20_b2_template_fnv(0xcbf29ce484222325ull);
    int a;
    uint32_t i;
    for (a = 0; a < nv; a++) {
        const HtETmpl* t = &HTE_VARIANT[va[a]];
        for (i = 0; i < t->nw; i++) { h ^= t->w[i]; h *= 0x100000001b3ull; }
        for (i = 0; i < t->nrel; i++) { h ^= t->rel[i]; h *= 0x100000001b3ull; }
    }
    return h;
}
static uint64_t tmpl_fnv(int nv)
{
    static const int kV[5] = {0, 1, 2, 7, 3};
    return tmpl_fnv_of(kV, nv + 1);
}
uint64_t hte_template_fnv(void) { return tmpl_fnv(3); }
uint64_t hte_template_fnv_dry(void) { return tmpl_fnv(4); }
/* w011: the binary Tint's set (DT, PT, M [, DDT]) - the key while tint_reason is Off (the default) */
uint64_t hte_template_fnv_tb(int dry)
{
    static const int kV[5] = {4, 5, 2, 8, 6};
    return tmpl_fnv_of(kV, dry ? 5 : 4);
}

/* w010: e015 ht_ew_dry.c kRows (the table rows paired with 3deaa573 in bbhost's F12 records / play-test logs) */
int hte_dry_row(uint64_t hash)
{
    static const uint32_t kRows[9] = {0xe21e283au, 0x70bb42afu, 0xc1986f33u, 0x761f73e3u, 0x2be973acu, 0x1c4c9a9fu, 0x3d4aa26du, 0xd655c9f1u, 0xff0d534au};
    int i;
    if (hash >> 32) return 0;
    for (i = 0; i < 9; i++)
        if (kRows[i] == (uint32_t)hash) return 1;
    return 0;
}
