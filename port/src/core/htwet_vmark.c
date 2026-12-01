/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_vmark.c - see htwet_vmark.h. C only, no exceptions, HeapAlloc only. The emitted words follow vs_mark_splice.py (w007 proof)
 * instruction for instruction; the only differences are the data addressing (the control word's slot + the enemy half, e015's
 * offsets 7680 / 7696) and the checks (each anchor exactly once). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_vmark.h"
#include "htwet_spv.h"
#include "htwet_cbofs.h" /* port_nvidia_fix F1 / F3 */
#include "htwet_cldist.h" /* r2 F5 */

#define O_Capability 17u
#define O_Extension 10u
#define O_ExtInstImport 11u
#define O_MemoryModel 14u
#define O_EntryPoint 15u
#define O_TypeBool 20u
#define O_TypeInt 21u
#define O_TypeFloat 22u
#define O_TypeVector 23u
#define O_TypeRuntimeArray 29u
#define O_TypeStruct 30u
#define O_TypePointer 32u
#define O_Constant 43u
#define O_Function 54u
#define O_FunctionEnd 56u
#define O_Variable 59u
#define O_Load 61u
#define O_Store 62u
#define O_AccessChain 65u
#define O_Decorate 71u
#define O_MemberDecorate 72u
#define O_VectorShuffle 79u
#define O_CompositeConstruct 80u
#define O_CompositeExtract 81u
#define O_ConvertUToF 112u
#define O_ConvertUToPtr 120u
#define O_Bitcast 124u
#define O_IAdd 128u
#define O_FAdd 129u
#define O_FSub 131u
#define O_IMul 132u
#define O_FMul 133u
#define O_FDiv 136u
#define O_Dot 148u
#define O_LogicalAnd 167u
#define O_Select 169u
#define O_IEqual 170u
#define O_INotEqual 171u
#define O_ULessThan 176u
#define O_UGreaterThanEqual 174u
#define O_ULessThanEqual 178u
#define O_FOrdEqual 180u
#define O_FOrdLessThan 184u
#define O_ExtInst 12u
#define O_Phi 245u
#define O_LoopMerge 246u
#define O_Label 248u
#define O_Branch 249u
#define O_BranchConditional 250u
#define O_Return 253u
#define SC_Input 1u
#define SC_Output 3u
#define SC_StorageBuffer 12u
#define SC_Uniform 2u /* port_nvidia_fix F3 */
#define O_Name 5u
#define SC_PSB 5349u
#define DEC_Location 30u
#define CAP_Int64 11u
#define CAP_PSBA 5347u
#define MAXB (1u << 20)

static const char kExt[] = "SPV_KHR_physical_storage_buffer";

void htv_free(uint32_t* p)
{
    if (p) HeapFree(GetProcessHeap(), 0, p);
}

uint64_t htv_template_fnv(void)
{
    static const uint32_t k[] = {HTV_VERSION, HTV_MARK_HASH, HTV_DM_AT, HTV_DM_REC_AT, HTV_DM_MAX, HTV_DM_LAYOUT, 256u, 131072u, 65536u, 0x48545631u};
    uint64_t h = 0xcbf29ce484222325ull;
    size_t i;
    for (i = 0; i < sizeof k / sizeof k[0]; i++) { h ^= k[i]; h *= 0x100000001b3ull; }
    return h;
}

typedef struct VM {
    const uint32_t* w;
    uint32_t n, bound, fn_at, fn_end;
    uint32_t* def; /* id -> word offset of the defining instruction (0 none) */
    uint32_t* loc; /* id -> Location + 1 */
} VM;
#define OPC(at) (m->w[at] & 0xffffu)
#define WCN(at) (m->w[at] >> 16)
static const uint32_t* dw(const VM* m, uint32_t id) { return (id && id < m->bound && m->def[id]) ? m->w + m->def[id] : NULL; }
static int64_t cu32(const VM* m, uint32_t id, uint32_t t_u32)
{
    const uint32_t* d = dw(m, id);
    if (!d || (d[0] & 0xffffu) != O_Constant || (d[0] >> 16) != 4u || d[1] != t_u32) return -1;
    return (int64_t)d[3];
}
static int is_sb_var(const VM* m, uint32_t id)
{
    const uint32_t* d = dw(m, id);
    return d && (d[0] & 0xffffu) == O_Variable && (d[0] >> 16) >= 4u && d[3] == SC_StorageBuffer;
}
/* port_nvidia_fix F1 VS (b): A1's cb may also be Lantern's Uniform dword array (A2's bone buffer stays a storage buffer) */
static int is_cb_var(const VM* m, uint32_t id)
{
    const uint32_t* d = dw(m, id);
    return d && (d[0] & 0xffffu) == O_Variable && (d[0] >> 16) >= 4u && (d[3] == SC_StorageBuffer || d[3] == SC_Uniform);
}
static const uint32_t* cb_def(const void* ctx, uint32_t id) { return dw((const VM*)ctx, id); } /* HtcbDef */

/* the output builder */
typedef struct OB { uint32_t* w; size_t n, cap; int bad; } OB;
static void put(OB* o, uint32_t v)
{
    if (o->n >= o->cap) { o->bad = 1; return; }
    o->w[o->n++] = v;
}
static void ins(OB* o, uint32_t op, int nops, const uint32_t* ops)
{
    int i;
    put(o, ((uint32_t)(1 + nops) << 16) | op);
    for (i = 0; i < nops; i++) put(o, ops[i]);
}
#define I(o, op, ...) do { const uint32_t a_[] = {__VA_ARGS__}; ins((o), (op), (int)(sizeof a_ / 4), a_); } while (0)

typedef struct Em {
    uint32_t nid;
    OB consts, glob, decor, body;
    uint32_t cu_v[48], cu_id[48];
    int ncu;
    uint32_t t_u32, t_f32, t_bool, t_v4, t_v3, glsl, pv4;
} Em;
static uint32_t nw(Em* e) { return e->nid++; }
static uint32_t cu(Em* e, uint32_t v)
{
    int i;
    for (i = 0; i < e->ncu; i++)
        if (e->cu_v[i] == v) return e->cu_id[i];
    {
        const uint32_t id = nw(e);
        I(&e->consts, O_Constant, e->t_u32, id, v);
        if (e->ncu < 48) { e->cu_v[e->ncu] = v; e->cu_id[e->ncu] = id; e->ncu++; }
        return id;
    }
}
static uint32_t cf(Em* e, float f)
{
    uint32_t b, id = nw(e);
    memcpy(&b, &f, 4);
    I(&e->consts, O_Constant, e->t_f32, id, b);
    return id;
}
static uint32_t op2(Em* e, uint32_t op, uint32_t t, uint32_t a, uint32_t b)
{
    const uint32_t r = nw(e);
    I(&e->body, op, t, r, a, b);
    return r;
}
static uint32_t op1(Em* e, uint32_t op, uint32_t t, uint32_t a)
{
    const uint32_t r = nw(e);
    I(&e->body, op, t, r, a);
    return r;
}
static uint32_t ldv4(Em* e, uint32_t base, uint32_t idx)
{
    const uint32_t a = nw(e), r = nw(e);
    I(&e->body, O_AccessChain, e->pv4, a, base, cu(e, 0), idx);
    I(&e->body, O_Load, e->t_v4, r, a, 2u, 16u); /* Aligned 16 */
    return r;
}
static uint32_t exf(Em* e, uint32_t v, uint32_t k)
{
    const uint32_t r = nw(e);
    I(&e->body, O_CompositeExtract, e->t_f32, r, v, k);
    return r;
}

#define FAIL(...) do { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, __VA_ARGS__); rc = HTV_REFUSED; goto done; } while (0)

int htv_mark(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t** out, size_t* out_words, HtVMarkInfo* info, char* why, size_t why_n)
{
    return htv_mark_ex(code, nwords, addr, 0u, out, out_words, info, why, why_n); /* HTL-DRY */
}
int htv_mark_ex(const uint32_t* code, size_t nwords, uint64_t addr, uint32_t flags, uint32_t** out, size_t* out_words, HtVMarkInfo* info, char* why,
                size_t why_n) /* HTL-DRY */
{
    uint32_t ext_psb = 0, psb_form = 0; /* HTL-DRY: the module already has the PSB capability + extension + memory model */
    VM M;
    VM* m = &M;
    SpvMarker mk;
    HtVMarkInfo inf;
    Em E;
    int rc = HTV_NOT_MARK;
    uint32_t at, n;
    uint32_t n_ep = 0, ep_model = 0xffffffffu, mm_at = 0, last_cap = 0, last_ext = 0, first_type = 0, n_fn = 0, cap_i64 = 0, cap_psb = 0;
    uint32_t t_u32 = 0, t_f32 = 0, t_u64 = 0, t_bool = 0, t_v4 = 0, t_v3 = 0, p_out_f32 = 0, glsl = 0, n_glsl = 0, ndup = 0;
    uint32_t B = 0, nB = 0, K = 0, bone = 0, bone_ptr = 0, nK = 0, o0 = 0, no0 = 0, n_wst = 0, wst_at = 0, ret_at = 0, n_ret = 0, ret_label = 0;
    uint32_t entry_label = 0, entry_end = 0, prev = 0, bad_o0 = 0;
    uint32_t offB = 0, nOffB = 0, cl_id[8], n_cl = 0, uv4 = 0; /* port_nvidia_fix F1 VS / F5 (3) */
    uint32_t cl_var = 0, oa0 = 0; /* r2 F5: the emulation's cldist_attr0 output; the id named out_attr0 */
    uint32_t* o = NULL;
    size_t ow = 0, cap;
    memset(&M, 0, sizeof M);
    memset(&inf, 0, sizeof inf);
    memset(&E, 0, sizeof E);
    if (why && why_n) why[0] = 0;
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (!code || nwords < 5 || !out || !out_words || !addr) goto done;
    if (spv_marker(code, nwords * 4u, &mk) != SPV_MARKER || mk.hash != (uint64_t)HTV_MARK_HASH) goto done;
    inf.hash = mk.hash;
    if (code[0] != 0x07230203u) FAIL("magic");
    if (code[1] < 0x00010300u || code[1] > 0x00010600u) FAIL("SPIR-V version 0x%x", code[1]);
    if (code[3] == 0 || code[3] > MAXB || code[4] != 0) FAIL("bound %u / schema %u", code[3], code[4]);
    M.w = code;
    M.n = (uint32_t)nwords;
    M.bound = code[3];
    inf.words_in = M.n;
    inf.bound_in = M.bound;
    M.def = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    M.loc = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)M.bound * 4u);
    if (!M.def || !M.loc) FAIL("out of memory");
    n = M.n;
    /* ---- the instruction stream: definitions (by the result position of each opcode class), the sections ---- */
    for (at = 5; at < n;) {
        const uint32_t wc = WCN(at), op = OPC(at);
        uint32_t rid = 0;
        if (wc == 0 || wc > n - at) FAIL("broken instruction at word %u", at);
        if ((op >= 19u && op <= 39u) || op == O_ExtInstImport || op == O_Label) rid = wc >= 2 ? M.w[at + 1] : 0;
        else if (op == O_Constant || (op >= 41u && op <= 52u) || op == O_Variable || op == O_Function || op == O_Load || op == O_AccessChain ||
                 op == O_IAdd || op == O_IMul || op == O_CompositeExtract || op == O_Bitcast || op == O_ExtInst || op == O_Phi || op == 1u ||
                 op == HTCB_OP_SRL || op == HTCB_OP_BFE) /* port_nvidia_fix F1 VS (a) */
            rid = wc >= 3 ? M.w[at + 2] : 0;
        if (rid) {
            if (rid >= M.bound) FAIL("id %u >= bound", rid);
            if (M.def[rid]) FAIL("id %u defined twice", rid);
            M.def[rid] = at;
        }
        switch (op) {
        case O_Capability:
            last_cap = at;
            if (wc == 2 && M.w[at + 1] == CAP_Int64) cap_i64 = 1;
            if (wc == 2 && M.w[at + 1] == CAP_PSBA) cap_psb = 1;
            break;
        case O_Extension:
            last_ext = at;
            if (wc >= 2 && (wc - 1) * 4u >= sizeof kExt && !memcmp(M.w + at + 1, kExt, sizeof kExt)) ext_psb = 1; /* HTL-DRY */
            break;
        case O_ExtInstImport:
            if (wc >= 3 && (wc - 2) * 4u >= 13u && !memcmp(M.w + at + 2, "GLSL.std.450", 13)) { n_glsl++; glsl = M.w[at + 1]; }
            break;
        case O_MemoryModel: mm_at = at; break;
        case O_EntryPoint: n_ep++; if (wc >= 2) ep_model = M.w[at + 1]; break;
        case O_Name: /* port_nvidia_fix F5 (3): shadPS4's clip-distance emulation output (NVIDIA) */
            /* fix-r1: wc >= 5 = at least 12 name bytes, so the 11-byte compare stays inside the instruction */
            if (wc >= 5 && wc <= 7 && M.w[at + 1] < M.bound && !memcmp(M.w + at + 2, "cldist_attr", 11) && n_cl < 8) cl_id[n_cl++] = M.w[at + 1];
            if (wc == 5 && !memcmp(M.w + at + 2, "out_attr0", 10)) oa0 = M.w[at + 1]; /* r2 F5 */
            break;
        case O_Decorate:
            if (wc == 4 && M.w[at + 2] == DEC_Location && M.w[at + 1] < M.bound) M.loc[M.w[at + 1]] = M.w[at + 3] + 1u;
            break;
        case O_Function: n_fn++; if (!M.fn_at) M.fn_at = at; break;
        case O_FunctionEnd: if (!M.fn_end) M.fn_end = at; break;
        case O_Label:
            if (M.fn_at && !entry_label) entry_label = at;
            else if (entry_label && !entry_end) entry_end = at;
            break;
        case O_Return:
            n_ret++;
            ret_at = at;
            if (OPC(prev) != O_Label) FAIL("the block of OpReturn holds more than its label");
            ret_label = M.w[prev + 1];
            break;
        default: break;
        }
        if (!first_type && op >= 19u && op <= 39u) first_type = at;
        prev = at;
        at += wc;
    }
    if (at != n) FAIL("the stream does not end at the module end");
    if (n_ep != 1 || ep_model != 0u) FAIL("entry points %u (model %u), want one Vertex", n_ep, ep_model);
    if (n_fn != 1 || !M.fn_end || !entry_label) FAIL("%u functions (want 1)", n_fn);
    psb_form = (flags & HTV_ALLOW_PSB) && cap_psb && ext_psb && mm_at && WCN(mm_at) == 3 && M.w[mm_at + 1] == 5348u && M.w[mm_at + 2] == 1u; /* HTL-DRY */
    if (!psb_form && (!mm_at || WCN(mm_at) != 3 || M.w[mm_at + 1] != 0u || M.w[mm_at + 2] != 1u)) FAIL("memory model is not Logical GLSL450"); /* HTL-DRY */
    if (cap_psb && !psb_form) FAIL("the module already uses physical storage buffers"); /* HTL-DRY */
    if (!cap_i64) FAIL("no Int64 capability");
    if (n_glsl != 1) FAIL("GLSL.std.450 imported %u times", n_glsl);
    if (n_ret != 1) FAIL("%u OpReturn (want 1)", n_ret);
    if (!first_type || !last_cap) FAIL("no type section");
    if (!entry_end) entry_end = M.fn_end;
    /* ---- types, each exactly once ---- */
    for (at = 5; at < M.fn_at; at += WCN(at)) {
        const uint32_t* w = M.w + at;
        const uint32_t op = OPC(at), wc = WCN(at);
#define ONE(v) do { if (v) ndup++; v = w[1]; } while (0)
        if (op == O_TypeInt && wc == 4 && w[2] == 32u && w[3] == 0u) ONE(t_u32);
        else if (op == O_TypeInt && wc == 4 && w[2] == 64u && w[3] == 0u) ONE(t_u64);
        else if (op == O_TypeFloat && wc == 3 && w[2] == 32u) ONE(t_f32);
        else if (op == O_TypeBool && wc == 2) ONE(t_bool);
#undef ONE
    }
    for (at = 5; at < M.fn_at; at += WCN(at)) {
        const uint32_t* w = M.w + at;
        if (OPC(at) == O_TypeVector && WCN(at) == 4 && w[2] == t_f32 && t_f32) {
            if (w[3] == 4u) { if (t_v4) ndup++; t_v4 = w[1]; }
            if (w[3] == 3u) { if (t_v3) ndup++; t_v3 = w[1]; }
        }
        if (OPC(at) == O_TypePointer && WCN(at) == 4 && w[2] == SC_Output && w[3] == t_f32 && t_f32) { if (p_out_f32) ndup++; p_out_f32 = w[1]; }
    }
    if (ndup || !t_u32 || !t_f32 || !t_u64 || !t_bool || !t_v4 || !t_v3 || !p_out_f32) FAIL("base types missing or duplicated (%u)", ndup);
    /* ---- A1: B = the one OpLoad u32 of <storage buffer>[0][20] (port_nvidia_fix F1 VS (c): or Uniform, index IAdd(20, off)) ---- */
    for (at = M.fn_at; at < M.fn_end; at += WCN(at)) {
        const uint32_t* w = M.w + at;
        if (OPC(at) == O_Load && WCN(at) >= 4 && w[1] == t_u32) {
            const uint32_t* a = dw(m, w[3]);
            int64_t k20 = -1;
            uint32_t o20 = 0;
            if (a && (a[0] & 0xffffu) == O_AccessChain && (a[0] >> 16) == 6u && is_cb_var(m, a[3]) && cu32(m, a[4], t_u32) == 0 &&
                htcb_index(cb_def, m, a[5], t_u32, &k20, &o20, NULL) && k20 == 20) {
                nB++;
                B = w[2];
                inf.b_off = o20;
            }
        }
    }
    if (nB == 0) { /* port_nvidia_fix F3: Lantern's uvec4 layout is refused with its own text */
        for (at = M.fn_at; at < M.fn_end; at += WCN(at))
            if (OPC(at) == O_AccessChain && WCN(at) == 6u && is_cb_var(m, M.w[at + 3]) && htcb_v4u_ptr(cb_def, m, M.w[at + 1], t_u32)) uv4 = 1;
        if (uv4) FAIL("A1: Lantern uvec4 constant buffers (BB_UBO_DWORDS=0) are not supported");
    }
    if (nB != 1) FAIL("A1: cb dword 20 loaded %u times (want 1)", nB);
    /* ---- A2: (B + k) * 3 (+ r) * K -> OpAccessChain <storage buffer>[0][that]: one K, one buffer ---- */
    {
        uint32_t a1, a2, a3, a4;
        for (a1 = M.fn_at; a1 < M.fn_end; a1 += WCN(a1)) { /* a = B + idx */
            const uint32_t* wa = M.w + a1;
            if (OPC(a1) != O_IAdd || WCN(a1) != 5 || (wa[3] != B && wa[4] != B)) continue;
            for (a2 = M.fn_at; a2 < M.fn_end; a2 += WCN(a2)) { /* m3 = a * 3 */
                const uint32_t* w3 = M.w + a2;
                uint32_t rr[64], nr = 0, q;
                if (OPC(a2) != O_IMul || WCN(a2) != 5) continue;
                if (!((w3[3] == wa[2] && cu32(m, w3[4], t_u32) == 3) || (w3[4] == wa[2] && cu32(m, w3[3], t_u32) == 3))) continue;
                rr[nr++] = w3[2];
                for (a3 = M.fn_at; a3 < M.fn_end && nr < 64; a3 += WCN(a3)) { /* r = m3 + .. */
                    const uint32_t* w4 = M.w + a3;
                    if (OPC(a3) == O_IAdd && WCN(a3) == 5 && (w4[3] == w3[2] || w4[4] == w3[2])) rr[nr++] = w4[2];
                }
                for (q = 0; q < nr; q++)
                    for (a3 = M.fn_at; a3 < M.fn_end; a3 += WCN(a3)) { /* mk = r * K */
                        const uint32_t* w5 = M.w + a3;
                        uint32_t other;
                        int64_t kk;
                        if (OPC(a3) != O_IMul || WCN(a3) != 5 || (w5[3] != rr[q] && w5[4] != rr[q])) continue;
                        other = w5[3] == rr[q] ? w5[4] : w5[3];
                        for (a4 = M.fn_at; a4 < M.fn_end; a4 += WCN(a4)) { /* OpAccessChain <sb> .. mk */
                            const uint32_t* w6 = M.w + a4;
                            uint32_t j, used = 0, boff = 0, biased5 = 0;
                            if (OPC(a4) != O_AccessChain || !is_sb_var(m, w6[3])) continue;
                            for (j = 4; j < WCN(a4); j++) {
                                const uint32_t* ia = dw(m, w6[j]);
                                if (w6[j] == w5[2]) used = 1;
                                else if (ia && (ia[0] & 0xffffu) == O_IAdd && (ia[0] >> 16) == 5u && ia[1] == t_u32 && /* port_nvidia_fix F1 VS (d) */
                                         ((ia[3] == w5[2] && htcb_is_dword_off(cb_def, m, ia[4], t_u32, NULL)) ||
                                          (ia[4] == w5[2] && htcb_is_dword_off(cb_def, m, ia[3], t_u32, NULL)))) {
                                    used = 1;
                                    if (j == 5) { biased5 = 1; boff = ia[3] == w5[2] ? ia[4] : ia[3]; }
                                }
                            }
                            if (!used) continue;
                            kk = cu32(m, other, t_u32);
                            if (kk < 0) FAIL("A2: the bone row multiplier is not a constant");
                            if (WCN(a4) != 6 || cu32(m, w6[4], t_u32) != 0 || !(w6[5] == w5[2] || biased5)) FAIL("A2: the bone read is not <buffer>[0][index]");
                            if (!nOffB) offB = boff;
                            else if (offB != boff) FAIL("A2: bone reads use two different offsets");
                            nOffB++;
                            {
                                const uint32_t* pt = dw(m, w6[1]);
                                if (!pt || (pt[0] & 0xffffu) != O_TypePointer || pt[2] != SC_StorageBuffer || pt[3] != t_f32) FAIL("A2: the bone read is not a float");
                            }
                            if (!nK) { K = (uint32_t)kk; bone = w6[3]; bone_ptr = w6[1]; }
                            else if (K != (uint32_t)kk || bone != w6[3] || bone_ptr != w6[1]) FAIL("A2: bone multipliers / buffers not unique (%u / %lld)", K, kk);
                            nK++;
                        }
                    }
            }
        }
    }
    if (!nK) FAIL("A2: no (B + k) * 3 * K bone read");
    if (K == 0 || K > 64) FAIL("A2: bone multiplier %u", K);
    if (offB && !(M.def[offB] > entry_label && M.def[offB] < entry_end)) FAIL("A2: the bone offset is not defined in the entry block");
    inf.bone_off = offB;
    /* ---- A3: out_attr0.w = the literal 0.0, stored once (in the entry block), no other write of out_attr0 ---- */
    if (n_cl) { /* r2 F5: the emulation's output exactly; then out_attr0 sits at Location 1 */
        char w5[160];
        if (htcl_vs(code, n, &cl_var, w5, sizeof w5) <= 0) FAIL("%s", w5[0] ? w5 : "F5: clip-distance emulation output present (NVIDIA)");
    }
    for (at = 5; at < M.fn_at; at += WCN(at)) {
        const uint32_t* w = M.w + at;
        uint32_t q;
        if (OPC(at) == O_Variable && WCN(at) >= 4 && w[3] == SC_Output)
            for (q = 0; q < n_cl; q++)
                if (cl_id[q] == w[2] && w[2] != cl_var) FAIL("F5: clip-distance emulation output present (NVIDIA)");
        if (OPC(at) == O_Variable && WCN(at) >= 4 && w[3] == SC_Output && w[2] != cl_var && M.loc[w[2]] == (cl_var ? 2u : 1u)) { no0++; o0 = w[2]; }
    }
    if (no0 != 1) FAIL("A3: %u Location 0 outputs", no0);
    if (cl_var && o0 != oa0) FAIL("F5: the output at Location 1 is not out_attr0");
    {
        const uint32_t* vt = dw(m, o0);
        const uint32_t* pt = vt ? dw(m, vt[1]) : NULL;
        if (!pt || (pt[0] & 0xffffu) != O_TypePointer || pt[3] != t_v4) FAIL("A3: out_attr0 is not a float4");
    }
    for (at = M.fn_at; at < M.fn_end; at += WCN(at)) {
        const uint32_t* w = M.w + at;
        const uint32_t op = OPC(at), wc = WCN(at);
        uint32_t j;
        if (op == O_AccessChain && wc >= 5 && w[3] == o0) {
            const int64_t c = wc == 5 ? cu32(m, w[4], t_u32) : -1;
            uint32_t b2;
            if (c < 0) { bad_o0++; continue; }
            for (b2 = M.fn_at; b2 < M.fn_end; b2 += WCN(b2)) {
                const uint32_t* s = M.w + b2;
                if (OPC(b2) == O_Store && WCN(b2) >= 3 && s[1] == w[2] && c == 3) {
                    const uint32_t* cv = dw(m, s[2]);
                    n_wst++;
                    wst_at = b2;
                    if (!cv || (cv[0] & 0xffffu) != O_Constant || (cv[0] >> 16) != 4u || cv[1] != t_f32 || cv[3] != 0u) bad_o0 += 100;
                }
            }
        } else if (op == O_Store && wc >= 3 && w[1] == o0) bad_o0++;
        else if (op != O_AccessChain && op != O_Store && op != O_Label)
            for (j = 1; j < wc; j++)
                if (w[j] == o0 && op != O_Decorate) bad_o0++; /* any other use of the variable (copies, pointers) */
    }
    if (bad_o0 || n_wst != 1) FAIL("A3: out_attr0.w stored %u times (want 1, the literal 0.0; other writes %u)", n_wst, bad_o0);
    if (!(wst_at > entry_label && wst_at < entry_end)) FAIL("A3: the out_attr0.w store is not in the entry block");
    inf.b_id = B;
    inf.bone_var = bone;
    inf.k_mul = K;
    inf.out0_var = o0;
    inf.ret_label = ret_label;
    /* ---- emit (vs_mark_splice.py's order) ---- */
    E.nid = M.bound;
    E.t_u32 = t_u32; E.t_f32 = t_f32; E.t_bool = t_bool; E.t_v4 = t_v4; E.t_v3 = t_v3; E.glsl = glsl;
    {
        uint32_t cbuf[256], gbuf[64], dbuf[64], bbuf[1024]; /* on the stack (5.6 KB): the hook may run on several threads at once */
        uint32_t rta, st, pst, pv4, ad, f0, fhalf, f16, base, ctrl, slot, eb, hdr, on, dm, cnt, lay1, nn, p, Lh, Lb, Lc, Lm, iph, wph, inx, wnx;
        uint32_t lt, ri, t, mrec, txyz, d, dd, rw, hit, mode, mok, first, take, cand, acw, k;
        E.consts.w = cbuf; E.consts.cap = 256;
        E.glob.w = gbuf; E.glob.cap = 64;
        E.decor.w = dbuf; E.decor.cap = 64;
        E.body.w = bbuf; E.body.cap = 1024;
        rta = nw(&E); st = nw(&E); pst = nw(&E); pv4 = nw(&E); ad = nw(&E);
        E.pv4 = pv4;
        I(&E.decor, O_Decorate, rta, 6u, 16u);          /* ArrayStride 16 */
        I(&E.decor, O_Decorate, st, 2u);                 /* Block */
        I(&E.decor, O_MemberDecorate, st, 0u, 35u, 0u);  /* Offset 0 */
        I(&E.decor, O_MemberDecorate, st, 0u, 24u);      /* NonWritable */
        I(&E.glob, O_TypeRuntimeArray, rta, t_v4);
        I(&E.glob, O_TypeStruct, st, rta);
        I(&E.glob, O_TypePointer, pst, SC_PSB, st);
        I(&E.glob, O_TypePointer, pv4, SC_PSB, t_v4);
        I(&E.glob, O_Constant, t_u64, ad, (uint32_t)addr, (uint32_t)(addr >> 32));
        f0 = cf(&E, 0.0f); fhalf = cf(&E, 0.5f); f16 = cf(&E, 16.0f);
        /* entry part (in the original return block, after its OpLabel) */
        base = op1(&E, O_ConvertUToPtr, pst, ad);
        ctrl = ldv4(&E, base, cu(&E, 0));
        /* the slot (control word x, at most 2) and the enemy half: vec4 index 16 + 8192 slot + 4096 */
        slot = nw(&E);
        I(&E.body, O_ExtInst, t_u32, slot, glsl, 38u, op1(&E, O_Bitcast, t_u32, exf(&E, ctrl, 0)), cu(&E, 2)); /* UMin */
        eb = op2(&E, O_IAdd, t_u32, op2(&E, O_IMul, t_u32, slot, cu(&E, 8192)), cu(&E, 16 + 4096));
        hdr = ldv4(&E, base, eb);
        on = op2(&E, O_INotEqual, t_bool, op1(&E, O_Bitcast, t_u32, exf(&E, hdr, 2)), cu(&E, 0));      /* view != 0 */
        dm = ldv4(&E, base, op2(&E, O_IAdd, t_u32, eb, cu(&E, HTV_DM_AT / 16u)));
        cnt = nw(&E);
        I(&E.body, O_ExtInst, t_u32, cnt, glsl, 38u, op1(&E, O_Bitcast, t_u32, exf(&E, dm, 0)), cu(&E, HTV_DM_MAX)); /* UMin */
        lay1 = op2(&E, O_IEqual, t_bool, op1(&E, O_Bitcast, t_u32, exf(&E, dm, 2)), cu(&E, HTV_DM_LAYOUT));
        nn = nw(&E);
        I(&E.body, O_Select, t_u32, nn, op2(&E, O_LogicalAnd, t_bool, on, lay1), cnt, cu(&E, 0));
        {   /* bone B's translation: bone[(B*3 + r) * K + 3] */
            uint32_t bw[3], r;
            for (r = 0; r < 3; r++) {
                const uint32_t r3 = op2(&E, O_IAdd, t_u32, op2(&E, O_IMul, t_u32, B, cu(&E, 3)), cu(&E, r));
                uint32_t ix = op2(&E, O_IAdd, t_u32, op2(&E, O_IMul, t_u32, r3, cu(&E, K)), cu(&E, 3));
                uint32_t a;
                if (offB) ix = op2(&E, O_IAdd, t_u32, ix, offB); /* port_nvidia_fix F1 VS (e): the bone buffer's own offset */
                a = nw(&E);
                I(&E.body, O_AccessChain, bone_ptr, a, bone, cu(&E, 0), ix);
                bw[r] = op1(&E, O_Load, t_f32, a);
            }
            p = nw(&E);
            I(&E.body, O_CompositeConstruct, t_v3, p, bw[0], bw[1], bw[2]);
        }
        Lh = nw(&E); Lb = nw(&E); Lc = nw(&E); Lm = nw(&E);
        I(&E.body, O_Branch, Lh);
        iph = nw(&E); wph = nw(&E); inx = nw(&E); wnx = nw(&E);
        I(&E.body, O_Label, Lh);
        I(&E.body, O_Phi, t_u32, iph, cu(&E, 0), ret_label, inx, Lc);
        I(&E.body, O_Phi, t_f32, wph, f0, ret_label, wnx, Lc);
        lt = op2(&E, O_ULessThan, t_bool, iph, nn);
        I(&E.body, O_LoopMerge, Lm, Lc, 0u);
        I(&E.body, O_BranchConditional, lt, Lb, Lm);
        I(&E.body, O_Label, Lb);
        ri = op2(&E, O_IAdd, t_u32, op2(&E, O_IAdd, t_u32, eb, cu(&E, HTV_DM_REC_AT / 16u)), op2(&E, O_IMul, t_u32, iph, cu(&E, 2)));
        t = ldv4(&E, base, ri);
        mrec = ldv4(&E, base, op2(&E, O_IAdd, t_u32, ri, cu(&E, 1)));
        txyz = nw(&E);
        I(&E.body, O_VectorShuffle, t_v3, txyz, t, t, 0u, 1u, 2u);
        d = op2(&E, O_FSub, t_v3, p, txyz);
        dd = op2(&E, O_Dot, t_f32, d, d);
        rw = exf(&E, t, 3);
        hit = op2(&E, O_FOrdLessThan, t_bool, dd, op2(&E, O_FMul, t_f32, rw, rw));                 /* NaN fails */
        mode = op1(&E, O_Bitcast, t_u32, exf(&E, mrec, 0));
        mok = op2(&E, O_LogicalAnd, t_bool, op2(&E, O_UGreaterThanEqual, t_bool, mode, cu(&E, 1)), op2(&E, O_ULessThanEqual, t_bool, mode, cu(&E, 15)));
        first = op2(&E, O_FOrdEqual, t_bool, wph, f0);
        take = op2(&E, O_LogicalAnd, t_bool, op2(&E, O_LogicalAnd, t_bool, hit, mok), first);
        cand = op2(&E, O_FDiv, t_f32, op2(&E, O_FAdd, t_f32, op1(&E, O_ConvertUToF, t_f32, mode), fhalf), f16);
        I(&E.body, O_Select, t_f32, wnx, take, cand, wph);
        I(&E.body, O_Branch, Lc);
        I(&E.body, O_Label, Lc);
        I(&E.body, O_IAdd, t_u32, inx, iph, cu(&E, 1));
        I(&E.body, O_Branch, Lh);
        I(&E.body, O_Label, Lm);
        acw = nw(&E);
        I(&E.body, O_AccessChain, p_out_f32, acw, o0, cu(&E, 3));
        I(&E.body, O_Store, acw, wph);
        (void)k;
        if (E.consts.bad || E.glob.bad || E.decor.bad || E.body.bad || E.ncu >= 48) FAIL("internal: emit buffers");
        if ((uint64_t)E.nid >= MAXB) FAIL("bound overflow");
        /* ---- assemble ---- */
        cap = (size_t)n + E.consts.n + E.glob.n + E.decor.n + E.body.n + 2u + 1u + (sizeof kExt + 3u) / 4u + 8u;
        o = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, cap * 4u);
        if (!o) FAIL("out of memory");
        memcpy(o, code, 5u * 4u);
        ow = 5;
        if (!last_ext) last_ext = last_cap;
        for (at = 5; at < n; at += WCN(at)) {
            const uint32_t wc = WCN(at);
            if (at == first_type) { memcpy(o + ow, E.decor.w, E.decor.n * 4u); ow += E.decor.n; }
            if (at == M.fn_at) {
                memcpy(o + ow, E.consts.w, E.consts.n * 4u); ow += E.consts.n;
                memcpy(o + ow, E.glob.w, E.glob.n * 4u); ow += E.glob.n;
            }
            if (at == ret_at) { memcpy(o + ow, E.body.w, E.body.n * 4u); ow += E.body.n; }
            memcpy(o + ow, code + at, (size_t)wc * 4u);
            if (at == mm_at) o[ow + 1] = 5348u; /* PhysicalStorageBuffer64 */
            ow += wc;
            if (psb_form) continue; /* HTL-DRY: the capability and the extension are already there */
            if (at == last_cap) { o[ow++] = (2u << 16) | O_Capability; o[ow++] = CAP_PSBA; }
            if (at == last_ext) {
                const uint32_t sw = (uint32_t)((sizeof kExt + 3u) / 4u);
                o[ow] = ((1u + sw) << 16) | O_Extension;
                memset(o + ow + 1, 0, sw * 4u);
                memcpy(o + ow + 1, kExt, sizeof kExt);
                ow += 1u + sw;
            }
        }
        if (ow > cap) FAIL("internal: output overflow");
        o[3] = E.nid;
    }
    inf.words_out = (uint32_t)ow;
    inf.bound_out = E.nid;
    *out = o;
    *out_words = ow;
    o = NULL;
    rc = HTV_PATCHED;
    if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, "B %%%u, bone buffer %%%u (x%u), out_attr0 %%%u, return block %%%u; %u -> %u words", B, bone, K, o0,
                                  ret_label, inf.words_in, inf.words_out);
done:
    if (o) HeapFree(GetProcessHeap(), 0, o);
    if (M.def) HeapFree(GetProcessHeap(), 0, M.def);
    if (M.loc) HeapFree(GetProcessHeap(), 0, M.loc);
    if (info) *info = inf;
    return rc;
}
