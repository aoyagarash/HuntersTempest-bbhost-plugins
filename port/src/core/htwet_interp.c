/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_interp.c - see htwet_interp.h (port_nvidia_fix B6: F4-2 hti_plan with the whitelist, F4-4 hti_emit). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "htwet_interp.h"

#define OP_TypeArray 28u
#define OP_TypePointer 32u
#define OP_Constant 43u
#define OP_Variable 59u
#define OP_Load 61u
#define OP_AccessChain 65u
#define OP_ExtInst 12u
#define OP_CompositeExtract 81u
#define OP_CompositeConstruct 80u
#define OP_FSub 131u
#define OP_FMul 133u
#define OP_Phi 245u /* HT 2.0.1 */
#define GLSL_Fma 50u
#define GLSL_InterpolateAtCentroid 76u
#define GLSL_InterpolateAtSample 77u
#define SC_Input 1u
#define BI_FragCoord 15u
#define BI_SampleId 18u
#define BI_BaryCoordKHR 5286u
#define BI_BaryCoordNoPerspKHR 5287u
#define MAX_TREE 8u

static const uint32_t* dw(const HtiMod* M, uint32_t id) { return (id && id < M->bound && M->def[id]) ? M->w + M->def[id] : NULL; }
static uint32_t OPW(const uint32_t* x) { return x[0] & 0xffffu; }
static uint32_t WCW(const uint32_t* x) { return x[0] >> 16; }

static int64_t cu(const HtiMod* M, uint32_t id)
{
    const uint32_t* c = dw(M, id);
    if (!c || OPW(c) != OP_Constant || WCW(c) != 4u || c[1] != M->t_u32) return -1;
    return (int64_t)c[3];
}

int hti_is_array3_v4(const HtiMod* M, uint32_t ptr_type)
{
    const uint32_t* p = dw(M, ptr_type);
    const uint32_t* a;
    if (!p || OPW(p) != OP_TypePointer || WCW(p) != 4u || p[2] != SC_Input) return 0;
    a = dw(M, p[3]);
    return a && OPW(a) == OP_TypeArray && WCW(a) == 4u && a[2] == M->t_v4 && cu(M, a[3]) == 3;
}

/* L(v,k) = OpLoad f32 (OpAccessChain(P Input f32, var, cv, ck)) */
static int ld_vk(const HtiMod* M, uint32_t id, uint32_t var, uint32_t* v, uint32_t* k, uint32_t* ptype)
{
    const uint32_t* l = dw(M, id);
    const uint32_t *a, *p;
    int64_t cv, ck;
    if (!l || OPW(l) != OP_Load || WCW(l) != 4u || l[1] != M->t_f32) return 0;
    a = dw(M, l[3]);
    if (!a || OPW(a) != OP_AccessChain || WCW(a) != 6u || a[3] != var) return 0;
    p = dw(M, a[1]);
    if (!p || OPW(p) != OP_TypePointer || WCW(p) != 4u || p[2] != SC_Input || p[3] != M->t_f32) return 0;
    cv = cu(M, a[4]);
    ck = cu(M, a[5]);
    if (cv < 0 || cv > 2 || ck < 0 || ck > 3) return 0;
    *v = (uint32_t)cv;
    *k = (uint32_t)ck;
    if (ptype) *ptype = a[1];
    return 1;
}

static int is_fma(const HtiMod* M, const uint32_t* x)
{
    return x && OPW(x) == OP_ExtInst && WCW(x) == 8u && x[1] == M->t_f32 && x[3] == M->glsl && x[4] == GLSL_Fma;
}

static int leaf(const HtiMod* M, uint32_t id)
{
    const uint32_t* x = dw(M, id);
    uint32_t b;
    if (!x) return 0;
    if (OPW(x) == OP_Constant) return 1;
    if (OPW(x) != OP_Variable || WCW(x) < 4u || x[3] != SC_Input) return 0;
    b = M->builtin[id];
    return b == BI_BaryCoordKHR + 1u || b == BI_BaryCoordNoPerspKHR + 1u || b == BI_FragCoord + 1u || b == BI_SampleId + 1u;
}

typedef struct Walk { uint32_t at[HTI_MAX_NODES]; uint32_t n, budget; int bad; uint64_t h; } Walk;

static void mix(uint64_t* h, uint32_t v) { *h ^= v; *h *= 0x100000001b3ull; }

/* one whitelisted node (or a leaf) of an I / J tree; post-order into W (deduplicated), canonical hash into *h */
static void walk(const HtiMod* M, uint32_t id, Walk* W, uint64_t* h, uint32_t depth)
{
    const uint32_t* x;
    uint32_t op, wc, i;
    if (W->bad) return;
    if (leaf(M, id)) { mix(h, 0x4c454146u); mix(h, id); return; }
    x = dw(M, id);
    if (!x || depth > MAX_TREE || W->budget == 0) { W->bad = 1; return; }
    W->budget--;
    op = OPW(x);
    wc = WCW(x);
    mix(h, op);
    mix(h, x[1]);
    if (op == OP_CompositeExtract && wc == 5u && x[1] == M->t_f32) {
        walk(M, x[3], W, h, depth + 1);
        mix(h, x[4]);
    } else if (op == OP_Load && wc == 4u) {
        const uint32_t* p = dw(M, x[3]);
        if (p && OPW(p) == OP_AccessChain) walk(M, x[3], W, h, depth + 1);
        else if (leaf(M, x[3]) && p && OPW(p) == OP_Variable) { mix(h, x[3]); }
        else { W->bad = 1; return; }
    } else if (op == OP_AccessChain && wc >= 5u) {
        const uint32_t* v = dw(M, x[3]);
        if (!v || OPW(v) != OP_Variable || !leaf(M, x[3])) { W->bad = 1; return; }
        mix(h, x[3]);
        for (i = 4; i < wc; i++) {
            if (cu(M, x[i]) < 0) { W->bad = 1; return; }
            mix(h, x[i]);
        }
    } else if (op == OP_ExtInst && x[3] == M->glsl && x[4] == GLSL_InterpolateAtCentroid && wc == 6u && x[1] == M->t_v3) {
        const uint32_t* v = dw(M, x[5]);
        if (!v || OPW(v) != OP_Variable || !leaf(M, x[5])) { W->bad = 1; return; }
        mix(h, 76u);
        mix(h, x[5]);
    } else if (op == OP_ExtInst && x[3] == M->glsl && x[4] == GLSL_InterpolateAtSample && wc == 7u && x[1] == M->t_v3) {
        const uint32_t* v = dw(M, x[5]);
        if (!v || OPW(v) != OP_Variable || !leaf(M, x[5])) { W->bad = 1; return; }
        mix(h, 77u);
        mix(h, x[5]);
        walk(M, x[6], W, h, depth + 1);
    } else if (op == OP_FMul && wc == 5u && x[1] == M->t_f32) {
        walk(M, x[3], W, h, depth + 1);
        walk(M, x[4], W, h, depth + 1);
    } else {
        W->bad = 1;
        return;
    }
    if (W->bad) return;
    for (i = 0; i < W->n; i++)
        if (W->at[i] == M->def[id]) return;
    if (W->n >= HTI_MAX_NODES) { W->bad = 1; return; }
    W->at[W->n++] = M->def[id];
}

/* HT 2.0.1 (NVIDIA POM floors 053bbf3b / 08ccd4c7): Lantern 0.9.43's lifter on NVIDIA (effect_pom_cavity off, the lift form)
 * carries the barycentric weights through the merge block of the parallax branch:
 *   %I = OpPhi %f32 %x %b1 %x %b2   (every incoming value the same id %x = CompositeExtract(Load BaryCoordKHR), 1 / 2)
 * so the phi IS %x. Only an id the caller's table does not define is looked up (the floor patcher records no OpPhi; the enemy
 * patcher records every id and is left as before), one level, f32 only. Anything else (different incoming values, another type,
 * no OpPhi) returns id unchanged and is refused as before. */
static uint32_t same_phi(const HtiMod* M, uint32_t id)
{
    uint32_t at, wc, i;
    if (!id || id >= M->bound || M->def[id]) return id;
    for (at = M->fn_at; at < M->n; at += wc) {
        const uint32_t* x = M->w + at;
        wc = WCW(x);
        if (!wc || wc > M->n - at) break;
        if (OPW(x) != OP_Phi || wc < 3u || x[2] != id) continue;
        if (wc < 5u || ((wc - 3u) & 1u) || x[1] != M->t_f32 || x[3] == id) return id;
        for (i = 5; i < wc; i += 2)
            if (x[i] != x[3]) return id;
        return x[3];
    }
    return id;
}

#define FAILP(...) do { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, __VA_ARGS__); return 0; } while (0)

int hti_plan(const HtiMod* M, uint32_t var, uint32_t ix, HtiPlan* p, char* why, size_t why_n)
{
    uint32_t at, k, refk = 4, ref_at = 0, refI = 0, refJ = 0, ref_s1 = 0, ref_f1 = 0, ref_pt = 0, nch = 0;
    uint64_t hI = 0, hJ = 0;
    int bad_tree = 0, two = 0;
    memset(p, 0, sizeof *p);
    p->var = var;
    p->ix = ix;
    if (why && why_n) why[0] = 0;
    for (at = M->fn_at; at < M->n; at += WCW(M->w + at)) {
        const uint32_t* f2 = M->w + at;
        const uint32_t *s2, *f1, *s1;
        uint32_t v, kk, v2, k2, v3, k3, v4, k4, v5, k5, pt = 0;
        if (!WCW(f2)) break;
        if (!is_fma(M, f2)) continue;
        s2 = dw(M, f2[5]);
        f1 = dw(M, f2[7]);
        if (!s2 || OPW(s2) != OP_FSub || WCW(s2) != 5u || s2[1] != M->t_f32 || !is_fma(M, f1)) continue;
        if (!ld_vk(M, s2[3], var, &v, &kk, &pt) || v != 2u) continue;
        if (!ld_vk(M, s2[4], var, &v2, &k2, NULL) || v2 != 0u || k2 != kk) continue;
        s1 = dw(M, f1[5]);
        if (!s1 || OPW(s1) != OP_FSub || WCW(s1) != 5u || s1[1] != M->t_f32) continue;
        if (!ld_vk(M, s1[3], var, &v3, &k3, NULL) || v3 != 1u || k3 != kk) continue;
        if (!ld_vk(M, s1[4], var, &v4, &k4, NULL) || v4 != 0u || k4 != kk) continue;
        if (!ld_vk(M, f1[7], var, &v5, &k5, NULL) || v5 != 0u || k5 != kk) continue;
        if (p->np2[kk] < 4u) p->p2[kk][p->np2[kk]++] = f2[2];
        nch++;
        if (kk == 3u || (refk != 3u && kk < refk)) {
            refk = kk;
            ref_at = at;
            refI = same_phi(M, f1[6]); /* HT 2.0.1 */
            refJ = same_phi(M, f2[6]);
            ref_s1 = s1[2];
            ref_f1 = f1[2];
            ref_pt = pt;
        }
    }
    if (!nch) FAILP("F4: fs_in_attr%u_p: no interpolation chain", ix);
    {   /* the reference trees */
        Walk W;
        memset(&W, 0, sizeof W);
        W.budget = MAX_TREE;
        hI = 0xcbf29ce484222325ull;
        walk(M, refI, &W, &hI, 0);
        if (W.bad) FAILP("F4: barycentric source of fs_in_attr%u not recognised", ix);
        W.budget = MAX_TREE;
        hJ = 0xcbf29ce484222325ull;
        walk(M, refJ, &W, &hJ, 0);
        if (W.bad) FAILP("F4: barycentric source of fs_in_attr%u not recognised", ix);
        if (leaf(M, refI) || leaf(M, refJ)) FAILP("F4: barycentric source of fs_in_attr%u not recognised", ix);
        memcpy(p->node_at, W.at, sizeof W.at);
        p->nnodes = W.n;
    }
    /* every chain of the var: the same I and J trees */
    for (k = 0; k < 4; k++) {
        uint32_t q;
        for (q = 0; q < p->np2[k]; q++) {
            const uint32_t* f2 = dw(M, p->p2[k][q]);
            const uint32_t* f1 = dw(M, f2[7]);
            Walk W;
            uint64_t h1 = 0xcbf29ce484222325ull, h2 = 0xcbf29ce484222325ull;
            memset(&W, 0, sizeof W);
            W.budget = MAX_TREE;
            walk(M, same_phi(M, f1[6]), &W, &h1, 0); /* HT 2.0.1 */
            W.budget = MAX_TREE;
            walk(M, same_phi(M, f2[6]), &W, &h2, 0);
            if (W.bad) bad_tree = 1;
            else if (h1 != hI || h2 != hJ) two = 1;
        }
    }
    if (bad_tree) FAILP("F4: barycentric source of fs_in_attr%u not recognised", ix);
    if (two) FAILP("F4: two barycentric sources (fs_in_attr%u)", ix);
    for (at = 5; at < M->fn_at && at < M->n; at += WCW(M->w + at)) {
        const uint32_t* c = M->w + at;
        if (!WCW(c)) break;
        if (OPW(c) == OP_Constant && WCW(c) == 4u && c[1] == M->t_u32 && c[3] < 4u && !p->c[c[3]]) p->c[c[3]] = c[2];
    }
    for (k = 0; k < 4; k++)
        if (!p->c[k]) FAILP("F4: u32 constant %u missing", k);
    p->p_in_f32 = ref_pt;
    p->I = refI;
    p->J = refJ;
    p->nocontr = (M->flags[ref_s1] & HTI_F_NOCONTR) || (M->flags[ref_f1] & HTI_F_NOCONTR);
    p->nids = p->nnodes + 40u;
    p->nwords = 4u * 56u + 7u;
    for (k = 0; k < p->nnodes; k++) p->nwords += WCW(M->w + p->node_at[k]);
    p->ndecor = p->nocontr ? 16u : 0u;
    (void)ref_at;
    return 1;
}

int hti_is_comp(const HtiPlan* p, uint32_t id, uint32_t k)
{
    uint32_t q;
    if (!p || !p->var || k > 3u || !id) return 0;
    for (q = 0; q < p->np2[k]; q++)
        if (p->p2[k][q] == id) return 1;
    return 0;
}

int hti_emit(const HtiMod* M, const HtiPlan* p, uint32_t r, uint32_t* next_id, uint32_t* o, size_t cap, size_t* ow, uint32_t* nc,
             uint32_t* n_nc, uint32_t nc_cap)
{
    uint32_t map_old[HTI_MAX_NODES], map_new[HTI_MAX_NODES], i, j, k, I2 = 0, J2 = 0, res[4];
    size_t w0 = *ow;
    if (w0 + p->nwords > cap || *n_nc + p->ndecor > nc_cap) return 0;
#define PUT(v) (o[(*ow)++] = (v))
    for (i = 0; i < p->nnodes; i++) { /* clone the I / J trees (only id operands are remapped, never literals) */
        const uint32_t* x = M->w + p->node_at[i];
        const uint32_t wc = WCW(x), op = OPW(x);
        const uint32_t nid = (*next_id)++;
        map_old[i] = x[2];
        map_new[i] = nid;
        PUT(x[0]);
        PUT(x[1]);
        PUT(nid);
        for (j = 3; j < wc; j++) {
            uint32_t v = x[j], q;
            const int is_id = (op == OP_CompositeExtract && j == 3) || (op == OP_Load && j == 3) || (op == OP_AccessChain) ||
                              (op == OP_ExtInst && j >= 5) || op == OP_FMul;
            if (is_id)
                for (q = 0; q < i; q++)
                    if (map_old[q] == v) { v = map_new[q]; break; }
            PUT(v);
        }
    }
    for (i = 0; i < p->nnodes; i++) {
        if (map_old[i] == p->I) I2 = map_new[i];
        if (map_old[i] == p->J) J2 = map_new[i];
    }
    if (!I2 || !J2) { *ow = w0; return 0; }
    for (k = 0; k < 4; k++) {
        const uint32_t a0 = (*next_id)++, l0 = (*next_id)++, a1 = (*next_id)++, l1 = (*next_id)++, s1 = (*next_id)++, f1 = (*next_id)++;
        const uint32_t a2 = (*next_id)++, l2 = (*next_id)++, s2 = (*next_id)++, rk = (*next_id)++;
        PUT((6u << 16) | OP_AccessChain); PUT(p->p_in_f32); PUT(a0); PUT(p->var); PUT(p->c[0]); PUT(p->c[k]);
        PUT((4u << 16) | OP_Load); PUT(M->t_f32); PUT(l0); PUT(a0);
        PUT((6u << 16) | OP_AccessChain); PUT(p->p_in_f32); PUT(a1); PUT(p->var); PUT(p->c[1]); PUT(p->c[k]);
        PUT((4u << 16) | OP_Load); PUT(M->t_f32); PUT(l1); PUT(a1);
        PUT((5u << 16) | OP_FSub); PUT(M->t_f32); PUT(s1); PUT(l1); PUT(l0);
        PUT((8u << 16) | OP_ExtInst); PUT(M->t_f32); PUT(f1); PUT(M->glsl); PUT(GLSL_Fma); PUT(s1); PUT(I2); PUT(l0);
        PUT((6u << 16) | OP_AccessChain); PUT(p->p_in_f32); PUT(a2); PUT(p->var); PUT(p->c[2]); PUT(p->c[k]);
        PUT((4u << 16) | OP_Load); PUT(M->t_f32); PUT(l2); PUT(a2);
        PUT((5u << 16) | OP_FSub); PUT(M->t_f32); PUT(s2); PUT(l2); PUT(l0);
        PUT((8u << 16) | OP_ExtInst); PUT(M->t_f32); PUT(rk); PUT(M->glsl); PUT(GLSL_Fma); PUT(s2); PUT(J2); PUT(f1);
        res[k] = rk;
        if (p->nocontr) { nc[(*n_nc)++] = s1; nc[(*n_nc)++] = f1; nc[(*n_nc)++] = s2; nc[(*n_nc)++] = rk; }
    }
    PUT((7u << 16) | OP_CompositeConstruct); PUT(M->t_v4); PUT(r); PUT(res[0]); PUT(res[1]); PUT(res[2]); PUT(res[3]);
#undef PUT
    return *ow - w0 == p->nwords;
}
