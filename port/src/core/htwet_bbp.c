/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_bbp.c - see htwet_bbp.h. C only, no exceptions, HeapAlloc only, no globals. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "htwet_bbp.h"

#define O_EntryPoint 15u
#define O_Function 54u
#define O_FunctionEnd 56u
#define O_Phi 245u
#define O_LoopMerge 246u
#define O_SelectionMerge 247u
#define O_Label 248u
#define O_Branch 249u
#define O_BranchConditional 250u
#define O_Switch 251u
#define O_Kill 252u
#define O_Return 253u
#define O_ReturnValue 254u
#define O_Unreachable 255u
#define O_TerminateInvocation 4416u
#define HBP_MAX_WORDS (16u * 1024u * 1024u) /* = SPV_MAX_BYTES / 4 (htwet_spv.h) */
#define HBP_MAX_BOUND 0x3fffffu             /* fix1: SPIR-V's largest id bound (4194303); a split adds one id, so 0x3fffff itself is refused */

#define SAY(...) do { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, __VA_ARGS__); } while (0)
#define REFUSE(...) do { SAY(__VA_ARGS__); return HBP_REFUSED; } while (0)

void hbp_free(uint32_t* p)
{
    if (p) HeapFree(GetProcessHeap(), 0, p);
}

/* the one OpReturn and its block (word offsets into the module) */
typedef struct Ret {
    uint32_t n, bound;
    uint32_t ret_at;  /* OpReturn */
    uint32_t lab_at;  /* the OpLabel of the block that holds it */
    uint32_t lab;     /* that label's id */
    uint32_t pre_at;  /* the instruction directly in front of that OpLabel (0 = none) */
    uint32_t pre2_at; /* the instruction in front of pre_at (0 = none) */
    uint32_t n_body;  /* instructions between the OpLabel and OpReturn */
} Ret;

/* Walks the whole stream once. HBP_REFUSED (why written), HBP_NOTHING (OpReturn alone in its block), HBP_DONE (the block holds
 * more than its label: *r is filled). Reads only [w, w + nwords). */
static int find_ret(const uint32_t* w, size_t nwords, Ret* r, char* why, size_t why_n)
{
    uint32_t n, at, prev = 0, prev2 = 0, n_ep = 0, model = 0xffffffffu, n_fn = 0, n_ret = 0;
    uint32_t open = 0, open_pre = 0, open_pre2 = 0, open_body = 0; /* the block being walked: its OpLabel (0 = outside a block) */
    memset(r, 0, sizeof *r);
    if (!w || nwords < 5) REFUSE("shorter than a SPIR-V header");
    if (nwords > HBP_MAX_WORDS) REFUSE("module too large");
    if (w[0] != 0x07230203u) REFUSE("magic");
    if (w[1] < 0x00010000u || w[1] > 0x00010600u) REFUSE("SPIR-V version 0x%x", w[1]);
    if (w[3] < 2u || w[3] > HBP_MAX_BOUND || w[4] != 0u) REFUSE("bound %u / schema %u", w[3], w[4]);
    n = (uint32_t)nwords;
    r->n = n;
    r->bound = w[3];
    for (at = 5; at < n;) {
        const uint32_t wc = w[at] >> 16, op = w[at] & 0xffffu;
        if (wc == 0 || wc > n - at) REFUSE("broken instruction at word %u", at);
        switch (op) {
        case O_EntryPoint:
            if (wc < 4) REFUSE("broken OpEntryPoint at word %u", at);
            n_ep++;
            model = w[at + 1];
            break;
        case O_Function:
            if (open) REFUSE("OpFunction inside a block at word %u", at);
            n_fn++;
            break;
        case O_FunctionEnd:
            if (open) REFUSE("a block without an end at word %u", at);
            break;
        case O_Label:
            if (wc != 2 || !w[at + 1] || w[at + 1] >= r->bound) REFUSE("broken OpLabel at word %u", at);
            if (open || !n_fn) REFUSE("OpLabel inside a block or outside a function at word %u", at);
            open = at;
            open_pre = prev;
            open_pre2 = prev2;
            open_body = 0;
            break;
        case O_Return:
            if (wc != 1 || !open) REFUSE("broken OpReturn at word %u", at);
            n_ret++;
            r->ret_at = at;
            r->lab_at = open;
            r->lab = w[open + 1];
            r->pre_at = open_pre;
            r->pre2_at = open_pre2;
            r->n_body = open_body;
            open = 0;
            break;
        case O_Branch:
        case O_BranchConditional:
        case O_Switch:
        case O_Kill:
        case O_ReturnValue:
        case O_Unreachable:
        case O_TerminateInvocation:
            if (!open) REFUSE("a block end outside a block at word %u", at);
            open = 0;
            break;
        default:
            if (open) open_body++;
            break;
        }
        prev2 = prev;
        prev = at;
        at += wc;
    }
    if (open) REFUSE("the stream ends inside a block");
    if (n_ep != 1 || model != 0u) REFUSE("entry points %u (model %u), want one Vertex", n_ep, model);
    if (n_fn != 1) REFUSE("%u functions (want 1)", n_fn);
    if (n_ret != 1) REFUSE("%u OpReturn (want 1)", n_ret);
    if (!r->n_body) {
        SAY("nothing to do: OpReturn is alone in its block %%%u", r->lab);
        return HBP_NOTHING;
    }
    return HBP_DONE;
}

/* How many operand words of one instruction (w[0 .. wc)) may name <id>. The literal operands of the opcodes listed here are
 * skipped (a constant's value, a decoration's number, a name's text ... may equal the id's number by chance); for every opcode
 * that is NOT listed, every operand word counts, so an operand kind this table does not know can only lead to a refusal. */
static uint32_t id_uses(const uint32_t* w, uint32_t wc, uint32_t op, uint32_t id)
{
    uint32_t a = 1, b = wc, j, c = 0; /* id operands: the words [a, b) (+ the single words counted in the cases) */
#define AT(k) ((k) < wc && w[k] == id)
    switch (op) {
    case 0u:    /* OpNop */
    case 2u:    /* OpSourceContinued: text */
    case 4u:    /* OpSourceExtension: text */
    case 10u:   /* OpExtension: text */
    case 14u:   /* OpMemoryModel: two enums */
    case 17u:   /* OpCapability: enum */
    case 56u:   /* OpFunctionEnd */
    case 252u:  /* OpKill */
    case 253u:  /* OpReturn */
    case 255u:  /* OpUnreachable */
    case 317u:  /* OpNoLine */
    case 330u:  /* OpModuleProcessed: text */
        return 0;
    case 3u:    /* OpSource: language, version, [file id], [text] */
        a = 3; b = 4; break;
    case 5u:    /* OpName: target, text */
    case 6u:    /* OpMemberName: type, member number, text */
    case 7u:    /* OpString: result, text */
    case 8u:    /* OpLine: file, line, column */
    case 11u:   /* OpExtInstImport: result, text */
    case 16u:   /* OpExecutionMode: entry point, mode, numbers */
    case 19u:   /* OpTypeVoid: result */
    case 20u:   /* OpTypeBool: result */
    case 21u:   /* OpTypeInt: result, width, signedness */
    case 22u:   /* OpTypeFloat: result, width */
    case 26u:   /* OpTypeSampler: result */
    case 31u:   /* OpTypeOpaque: result, text */
    case 39u:   /* OpTypeForwardPointer: pointer type, storage class */
    case 71u:   /* OpDecorate: target, decoration, numbers */
    case 72u:   /* OpMemberDecorate: type, member number, decoration, numbers */
    case 247u:  /* OpSelectionMerge: merge block, control */
    case 5632u: /* OpDecorateString: target, decoration, text */
    case 5633u: /* OpMemberDecorateString: type, member number, decoration, text */
        b = 2; break;
    case 23u:   /* OpTypeVector: result, component type, count */
    case 24u:   /* OpTypeMatrix: result, column type, count */
    case 25u:   /* OpTypeImage: result, sampled type, then enums / numbers */
    case 43u:   /* OpConstant: type, result, value */
    case 45u:   /* OpConstantSampler: type, result, three enums */
    case 50u:   /* OpSpecConstant: type, result, value */
    case 62u:   /* OpStore: pointer, object, [memory access] */
    case 63u:   /* OpCopyMemory: target, source, [memory access] */
    case 246u:  /* OpLoopMerge: merge block, continue target, control, numbers */
        b = 3; break;
    case 61u:   /* OpLoad: type, result, pointer, [memory access] */
    case 81u:   /* OpCompositeExtract: type, result, composite, indexes */
    case 250u:  /* OpBranchConditional: condition, true label, false label, [weights] */
        b = 4; break;
    case 79u:   /* OpVectorShuffle: type, result, vector 1, vector 2, components */
    case 82u:   /* OpCompositeInsert: type, result, object, composite, indexes */
        b = 5; break;
    case 12u:   /* OpExtInst: type, result, set, instruction number, operands */
        c += AT(1) + AT(2) + AT(3);
        a = 5; break;
    case 15u:   /* OpEntryPoint: model, entry point, name text, interface ids */
        c += AT(2);
        for (j = 3; j < wc; j++)
            if (!(w[j] & 0xffu) || !(w[j] & 0xff00u) || !(w[j] & 0xff0000u) || !(w[j] & 0xff000000u)) break; /* the name's last word */
        a = j + 1; break;
    case 32u:   /* OpTypePointer: result, storage class, type */
        c += AT(1);
        a = 3; break;
    case 54u:   /* OpFunction: result type, result, control, function type */
    case 59u:   /* OpVariable: result type, result, storage class, [initializer] */
        c += AT(1) + AT(2);
        a = 4; break;
    case 331u:  /* OpExecutionModeId: entry point, mode, ids */
    case 332u:  /* OpDecorateId: target, decoration, ids */
        c += AT(1);
        a = 3; break;
    default: break; /* every operand word may be an id */
    }
#undef AT
    if (b > wc) b = wc;
    for (j = a; j < b; j++) c += w[j] == id;
    return c;
}

int hbp_ret_split(const uint32_t* code, size_t nwords, uint32_t** out, size_t* out_words, char* why, size_t why_n)
{
    Ret r;
    uint32_t* o;
    int rc;
    if (why && why_n) why[0] = 0;
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (!out || !out_words) REFUSE("no output pointer");
    rc = find_ret(code, nwords, &r, why, why_n);
    if (rc != HBP_DONE) return rc;
    if (r.bound >= HBP_MAX_BOUND) REFUSE("bound overflow");
    o = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, ((SIZE_T)r.n + 4u) * 4u);
    if (!o) REFUSE("out of memory");
    memcpy(o, code, (size_t)r.ret_at * 4u);
    o[3] = r.bound + 1u;
    o[r.ret_at] = (2u << 16) | O_Branch; /* ... OpBranch %new ; %new = OpLabel ; OpReturn (htl_normalize's N4) */
    o[r.ret_at + 1] = r.bound;
    o[r.ret_at + 2] = (2u << 16) | O_Label;
    o[r.ret_at + 3] = r.bound;
    memcpy(o + r.ret_at + 4, code + r.ret_at, (size_t)(r.n - r.ret_at) * 4u);
    *out = o;
    *out_words = (size_t)r.n + 4u;
    SAY("return block %%%u (%u instructions) split: OpReturn alone in the new block %%%u; %u -> %u words", r.lab, r.n_body, r.bound, r.n, r.n + 4u);
    return HBP_DONE;
}

int hbp_ret_merge(const uint32_t* code, size_t nwords, uint32_t** out, size_t* out_words, char* why, size_t why_n)
{
    Ret r;
    uint32_t* o;
    uint32_t at, n_use = 0, use_at = 0;
    int rc;
    if (why && why_n) why[0] = 0;
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (!out || !out_words) REFUSE("no output pointer");
    rc = find_ret(code, nwords, &r, why, why_n);
    if (rc != HBP_DONE) return rc;
    /* the block is entered by "OpBranch %L" standing directly in front of "%L = OpLabel" */
    if (!r.pre_at || (code[r.pre_at] & 0xffffu) != O_Branch || (code[r.pre_at] >> 16) != 2u || code[r.pre_at + 1] != r.lab)
        REFUSE("the return block %%%u is not entered by an OpBranch directly in front of its label", r.lab);
    if (r.pre2_at && ((code[r.pre2_at] & 0xffffu) == O_LoopMerge || (code[r.pre2_at] & 0xffffu) == O_SelectionMerge))
        REFUSE("a merge instruction stands in front of the OpBranch to the return block %%%u", r.lab);
    for (at = r.lab_at + 2u; at < r.ret_at; at += code[at] >> 16)
        if ((code[at] & 0xffffu) == O_Phi) REFUSE("OpPhi in the return block %%%u", r.lab);
    /* %L is used by no other instruction (branch, switch, phi, merge, name, decoration, anything) */
    for (at = 5; at < r.n; at += code[at] >> 16) {
        uint32_t u;
        if (at == r.pre_at || at == r.lab_at) continue;
        u = id_uses(code + at, code[at] >> 16, code[at] & 0xffffu, r.lab);
        if (u && !n_use) use_at = at;
        n_use += u;
    }
    if (n_use) REFUSE("the return block's label %%%u has %u other use(s) (first: opcode %u at word %u)", r.lab, n_use, code[use_at] & 0xffffu, use_at);
    o = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)r.n * 4u);
    if (!o) REFUSE("out of memory");
    memcpy(o, code, (size_t)r.pre_at * 4u);                                             /* ... up to the OpBranch */
    memcpy(o + r.pre_at, code + r.lab_at + 2u, (size_t)(r.n - r.lab_at - 2u) * 4u);     /* drops OpBranch (2 words) + OpLabel (2 words) */
    *out = o;
    *out_words = (size_t)r.n - 4u;
    SAY("return block %%%u (%u instructions) merged into the block in front of it; %u -> %u words", r.lab, r.n_body, r.n, r.n - 4u);
    return HBP_DONE;
}

/* ---- BBPort: bbport's OBJECT-MOTION forms (1.9.8.6, object motion ON). Used only from htl_bbport() branches. ---- */
#define O_MemoryModel 14u
#define O_TypeFloat 22u
#define O_TypeVector 23u
#define O_TypePointer 32u
#define O_Variable 59u
#define O_Store 62u
#define O_Decorate 71u
#define HBP_MOTION_OPS 35u
/* the 35 opcodes of the engine's pixel motion code, in order (emit_spirv_special.cpp: screen-space motion from the two varyings,
 * ending in the OpStore to the Location 7 output). Equal in all 29 real samples of 2026-12-01 (captured from BBPort 1.9.8.6). */
static const uint16_t kMotionOps[HBP_MOTION_OPS] = {61, 61, 65, 61, 65, 61, 81, 81, 136, 81, 81, 136, 131, 133, 81, 81, 136, 81,
                                                    81, 136, 131, 133, 81, 186, 81, 186, 167, 81, 169, 61, 81, 169, 169, 80, 62};

/* header checks shared by the three functions: 0 = not a module this file reads (why written) */
static int hdr_ok(const uint32_t* w, size_t nwords, char* why, size_t why_n)
{
    if (!w || nwords < 5) { SAY("shorter than a SPIR-V header"); return 0; }
    if (nwords > HBP_MAX_WORDS) { SAY("module too large"); return 0; }
    if (w[0] != 0x07230203u) { SAY("magic"); return 0; }
    if (w[1] < 0x00010000u || w[1] > 0x00010600u) { SAY("SPIR-V version 0x%x", w[1]); return 0; }
    if (w[3] < 2u || w[3] > HBP_MAX_BOUND || w[4] != 0u) { SAY("bound %u / schema %u", w[3], w[4]); return 0; }
    return 1;
}

/* the declarations (everything in front of the first OpFunction) of a module with a good header.
 * Returns -1 broken stream (why written), else the number of Output variables decorated Location 7; *model = the execution model of
 * the one entry point (0xffffffff: none or several), *addr = OpMemoryModel's addressing model, *var7 / *ptr7 = the last such
 * variable and its pointer type, *fn_at = the first OpFunction (n when there is none). */
static int decl_scan(const uint32_t* w, uint32_t n, uint32_t* model, uint32_t* addr, uint32_t* var7, uint32_t* ptr7, uint32_t* fn_at, char* why, size_t why_n)
{
    uint32_t at, l7[8], nl7 = 0, n_ep = 0, j;
    int n7 = 0;
    *model = 0xffffffffu;
    *addr = 0xffffffffu;
    *var7 = *ptr7 = 0;
    *fn_at = n;
    for (at = 5; at < n;) {
        const uint32_t wc = w[at] >> 16, op = w[at] & 0xffffu;
        if (wc == 0 || wc > n - at) { SAY("broken instruction at word %u", at); return -1; }
        if (op == O_Function) { *fn_at = at; break; }
        if (op == O_MemoryModel && wc == 3) *addr = w[at + 1];
        if (op == O_EntryPoint && wc >= 4) { n_ep++; *model = w[at + 1]; }
        if (op == O_Decorate && wc == 4 && w[at + 2] == 30u && w[at + 3] == 7u) { /* Location 7 */
            if (nl7 == 8) { SAY("more than 8 ids decorated Location 7"); return -1; }
            l7[nl7++] = w[at + 1];
        }
        if (op == O_Variable && wc >= 4 && w[at + 3] == 3u) /* storage class Output */
            for (j = 0; j < nl7; j++)
                if (l7[j] == w[at + 2]) { n7++; *var7 = w[at + 2]; *ptr7 = w[at + 1]; break; }
        at += wc;
    }
    if (n_ep != 1) *model = 0xffffffffu;
    return n7;
}

int hbp_vs_psb(const uint32_t* code, size_t nwords)
{
    uint32_t model, addr, v, p, fn;
    if (!hdr_ok(code, nwords, NULL, 0)) return 0;
    if (decl_scan(code, (uint32_t)nwords, &model, &addr, &v, &p, &fn, NULL, 0) < 0) return 0;
    return model == 0u && addr == 5348u; /* one Vertex entry point, PhysicalStorageBuffer64 */
}

int hbp_ps_loc7(const uint32_t* code, size_t nwords)
{
    uint32_t model, addr, v, p, fn;
    if (!hdr_ok(code, nwords, NULL, 0)) return 0;
    return decl_scan(code, (uint32_t)nwords, &model, &addr, &v, &p, &fn, NULL, 0) > 0 && model == 4u; /* one Fragment entry point */
}

/* the type instruction (opcodes 19..39: the result id is operand 1) that defines <id> in front of word <end>; 0 = none */
static uint32_t type_def(const uint32_t* w, uint32_t end, uint32_t id)
{
    uint32_t at;
    for (at = 5; at < end; at += w[at] >> 16) {
        const uint32_t op = w[at] & 0xffffu;
        if (op >= 19u && op <= 39u && (w[at] >> 16) >= 2u && w[at + 1] == id) return at;
    }
    return 0;
}

int hbp_ps_motion(const uint32_t* w, size_t nwords, uint32_t** out, size_t* out_words, char* why, size_t why_n)
{
    uint32_t n, at, model, addr, var7, ptr7, fn_at, bound, k;
    uint32_t n_fn = 0, n_ret = 0, n_bad = 0, n_use7 = 0, n_store7 = 0;
    uint32_t open = 0, open_body = 0, ret_at = 0, lab_at = 0, n_body = 0, last_at = 0, prev = 0;
    uint32_t* o;
    int n7;
    if (why && why_n) why[0] = 0;
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (!out || !out_words) REFUSE("no output pointer");
    if (!hdr_ok(w, nwords, why, why_n)) return HBP_REFUSED;
    n = (uint32_t)nwords;
    bound = w[3];
    n7 = decl_scan(w, n, &model, &addr, &var7, &ptr7, &fn_at, why, why_n);
    if (n7 < 0) return HBP_REFUSED;
    if (model != 4u) { SAY("nothing to do: not a module with one Fragment entry point"); return HBP_NOTHING; }
    if (n7 == 0) { SAY("nothing to do: no Output at Location 7 (the plain form)"); return HBP_NOTHING; }
    /* from here on: a pixel shader with an Output at Location 7. Only the engine's motion form is prepared; everything else is refused */
    if (n7 != 1) REFUSE("%d Outputs at Location 7 (the motion form has one)", n7);
    if (addr != 0u) REFUSE("addressing model %u (the pixel motion form is Logical)", addr);
    {   /* its type: pointer (Output) to a vector of 4 32-bit floats */
        const uint32_t pa = type_def(w, fn_at, ptr7);
        const uint32_t va = pa && (w[pa] & 0xffffu) == O_TypePointer && (w[pa] >> 16) == 4u && w[pa + 2] == 3u ? type_def(w, fn_at, w[pa + 3]) : 0;
        const uint32_t fa = va && (w[va] & 0xffffu) == O_TypeVector && (w[va] >> 16) == 4u && w[va + 3] == 4u ? type_def(w, fn_at, w[va + 2]) : 0;
        if (!fa || (w[fa] & 0xffffu) != O_TypeFloat || (w[fa] >> 16) != 3u || w[fa + 2] != 32u)
            REFUSE("the Output at Location 7 (%%%u) is not a float4 (the motion vector is)", var7);
    }
    for (at = fn_at; at < n;) {
        const uint32_t wc = w[at] >> 16, op = w[at] & 0xffffu;
        if (wc == 0 || wc > n - at) REFUSE("broken instruction at word %u", at);
        switch (op) {
        case O_Function:
            if (open) REFUSE("OpFunction inside a block at word %u", at);
            n_fn++;
            break;
        case O_FunctionEnd:
            if (open) REFUSE("a block without an end at word %u", at);
            break;
        case O_Label:
            if (wc != 2 || !w[at + 1] || w[at + 1] >= bound) REFUSE("broken OpLabel at word %u", at);
            if (open || !n_fn) REFUSE("OpLabel inside a block or outside a function at word %u", at);
            open = at;
            open_body = 0;
            break;
        case O_Return:
            if (wc != 1 || !open) REFUSE("broken OpReturn at word %u", at);
            n_ret++;
            ret_at = at;
            lab_at = open;
            n_body = open_body;
            last_at = prev;
            open = 0;
            break;
        case O_Kill:
        case O_ReturnValue:
        case O_Unreachable:
        case O_TerminateInvocation:
            n_bad++; /* fall through */
        case O_Branch:
        case O_BranchConditional:
        case O_Switch:
            if (!open) REFUSE("a block end outside a block at word %u", at);
            open = 0;
            break;
        default:
            if (open) open_body++;
            break;
        }
        if (op == O_Store && wc >= 3 && w[at + 1] == var7) n_store7++;
        n_use7 += id_uses(w + at, wc, op, var7);
        prev = at;
        at += wc;
    }
    if (open) REFUSE("the stream ends inside a block");
    if (n_fn != 1) REFUSE("%u functions (want 1)", n_fn);
    if (n_ret != 1) REFUSE("%u OpReturn (the motion form has 1)", n_ret);
    if (n_bad) REFUSE("OpKill / OpReturnValue / OpUnreachable / OpTerminateInvocation present (%u)", n_bad);
    if (!n_body) REFUSE("an Output at Location 7 but OpReturn is alone in its block (not the motion form)");
    if (n_body != HBP_MOTION_OPS) REFUSE("the return block holds %u instructions (the motion code has %u)", n_body, HBP_MOTION_OPS);
    for (at = lab_at + 2u, k = 0; at < ret_at; at += w[at] >> 16, k++)
        if ((w[at] & 0xffffu) != kMotionOps[k]) REFUSE("the return block is not the motion code: instruction %u is opcode %u (want %u)", k, w[at] & 0xffffu, kMotionOps[k]);
    if ((w[last_at] & 0xffffu) != O_Store || (w[last_at] >> 16) != 3u || w[last_at + 1] != var7)
        REFUSE("the last instruction in front of OpReturn is not the plain OpStore to the Location 7 output %%%u", var7);
    if (n_store7 != 1 || n_use7 != 1) REFUSE("the Location 7 output %%%u is used %u time(s) in the function (%u OpStore; want the one OpStore)", var7, n_use7, n_store7);
    if (bound >= HBP_MAX_BOUND) REFUSE("bound overflow");
    o = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, ((SIZE_T)n + 4u) * 4u);
    if (!o) REFUSE("out of memory");
    memcpy(o, w, (size_t)ret_at * 4u);
    o[3] = bound + 1u;
    o[ret_at] = (2u << 16) | O_Branch; /* ... the 35 instructions ; OpBranch %new ; %new = OpLabel ; OpReturn */
    o[ret_at + 1] = bound;
    o[ret_at + 2] = (2u << 16) | O_Label;
    o[ret_at + 3] = bound;
    memcpy(o + ret_at + 4, w + ret_at, (size_t)(n - ret_at) * 4u);
    *out = o;
    *out_words = (size_t)n + 4u;
    SAY("motion form: Location 7 output %%%u, its %u instructions stay in block %%%u, OpReturn alone in the new block %%%u; %u -> %u words",
        var7, HBP_MOTION_OPS, w[lab_at + 1], bound, n, n + 4u);
    return HBP_DONE;
}
