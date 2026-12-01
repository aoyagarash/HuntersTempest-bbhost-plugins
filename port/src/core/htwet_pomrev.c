/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_pomrev.c - see htwet_pomrev.h (r2 POM stage 2). Same decisions as revert_check.py, step for step; where the python
 * reference would crash or loop (a short instruction, a phi cycle) this refuses or stops instead. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "htwet_pomrev.h"

#define P_NAME 5u
#define P_EXTINST 12u
#define P_EP 15u
#define P_CONST 43u
#define P_FUNCTION 54u
#define P_VAR 59u
#define P_LOAD 61u
#define P_STORE 62u
#define P_DECORATE 71u
#define P_CEXT 81u
#define P_FTOS 110u
#define P_BITCAST 124u
#define P_FADD 129u
#define P_FSUB 131u
#define P_FMUL 133u
#define P_PHI 245u
#define P_LABEL 248u
#define G_FRACT 10u
#define G_FCLAMP 43u
#define MAXW (4u << 20)
#define NONE 0xffffffffu
#define MAX_REV 64u

static int has_tr(uint32_t op)
{
    switch (op) {
    case 12u: case 43u: case 59u: case 61u: case 65u: case 81u: case 110u: case 124u: case 129u: case 131u: case 133u: case 245u: return 1;
    default: return 0;
    }
}

typedef struct Rv { uint32_t k, j, v; } Rv;
typedef struct Ctx {
    const uint32_t* w;
    uint32_t n, bound, ni;
    uint32_t *pos, *def, *uoff, *ulist, *cval;
    uint8_t *isc, *nw, *isfc, *xp;
    uint32_t nmin, nnew;
    Rv rev[MAX_REV];
    uint32_t nrev;
    int bad; /* an addition id outside the bound, or too many reverts */
} Ctx;

static uint32_t OP(const Ctx* c, uint32_t k) { return c->w[c->pos[k]] & 0xffffu; }
static uint32_t WCK(const Ctx* c, uint32_t k) { return c->w[c->pos[k]] >> 16; }
static uint32_t WD(const Ctx* c, uint32_t k, uint32_t j) { return j < WCK(c, k) ? c->w[c->pos[k] + j] : NONE; } /* NONE never an id */
static uint32_t nuses(const Ctx* c, uint32_t id) { return id < c->bound ? c->uoff[id + 1] - c->uoff[id] : 0u; }
static uint32_t single(const Ctx* c, uint32_t id) { return nuses(c, id) == 1u ? c->ulist[c->uoff[id]] : NONE; }
static uint32_t D(const Ctx* c, uint32_t id) { return (id < c->bound && c->def[id]) ? c->def[id] - 1u : NONE; }
static int isconst(const Ctx* c, uint32_t id) { return id < c->bound && c->isc[id]; }
static int is_new(const Ctx* c, uint32_t id) { return id < c->bound && c->nw[id]; }
static void add_new(Ctx* c, uint32_t id)
{
    if (id >= c->bound) { c->bad = 1; return; }
    if (c->nw[id]) return;
    c->nw[id] = 1;
    c->nnew++;
    if (c->nmin == NONE || id < c->nmin) c->nmin = id;
}
static void rev_set(Ctx* c, uint32_t k, uint32_t j, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < c->nrev; i++)
        if (c->rev[i].k == k && c->rev[i].j == j) { c->rev[i].v = v; return; }
    if (c->nrev >= MAX_REV) { c->bad = 1; return; }
    c->rev[c->nrev].k = k;
    c->rev[c->nrev].j = j;
    c->rev[c->nrev].v = v;
    c->nrev++;
}
static int rev_has_value(const Ctx* c, uint32_t v)
{
    uint32_t i;
    for (i = 0; i < c->nrev; i++)
        if (c->rev[i].v == v) return 1;
    return 0;
}
static int approx(uint32_t u, double v)
{
    float f;
    memcpy(&f, &u, 4);
    return fabs((double)f - v) <= 1e-6 * (fabs(v) > 1.0 ? fabs(v) : 1.0);
}
/* the python reference's "uses": every operand word of every instruction but OpConstant / OpName / OpDecorate / OpEntryPoint,
 * from word 3 for the type+result opcodes above, word 5 for OpExtInst, else word 1 (literals over-count: the safe side) */
static uint32_t use_start(uint32_t op) { return op == P_EXTINST ? 5u : has_tr(op) ? 3u : 1u; }
static int skip_uses(uint32_t op) { return op == P_CONST || op == P_NAME || op == P_DECORATE || op == P_EP; }

/* fmul_by: the single use of i is FMul(i, c) / FMul(c, i) with an OpConstant c ~ cv: its result (and *cid = c) */
static uint32_t fmul_by(const Ctx* c, uint32_t i, double cv, uint32_t* cid)
{
    const uint32_t u = single(c, i);
    uint32_t a, b, o;
    if (u == NONE || OP(c, u) != P_FMUL || WCK(c, u) != 5u) return NONE;
    a = WD(c, u, 3);
    b = WD(c, u, 4);
    o = a == i ? b : a;
    if (!isconst(c, o) || !approx(c->cval[o], cv)) return NONE;
    *cid = o;
    return WD(c, u, 2);
}
/* no-result opcodes inside a function (htwet_epatch.c no_result) */
static int no_result(uint32_t op)
{
    switch (op) {
    case 0u: case 8u: case 317u: case 62u: case 63u: case 64u: case 99u: case 218u: case 219u: case 224u: case 225u: case 228u:
    case 246u: case 247u: case 249u: case 250u: case 251u: case 252u: case 253u: case 254u: case 255u: case 4416u: case 5380u: case 56u:
    case 256u: case 257u:
        return 1;
    default:
        return 0;
    }
}

#define OTHER(...) do { if (info) _snprintf_s(info->why, sizeof info->why, _TRUNCATE, __VA_ARGS__); cls = HTPR_OTHER; goto done; } while (0)

int htpr_revert(const uint32_t* w, size_t n, uint32_t** out, size_t* out_words, HtPomRev* info)
{
    HANDLE hp = GetProcessHeap();
    Ctx C;
    Ctx* c = &C;
    int cls = HTPR_OTHER;
    uint32_t at, k, i, nfc = 0, fc[8], nign = 0, ncl = 0, *cl = NULL, *o = NULL, *cnt = NULL;
    uint32_t F = 0, L = 0, kL = 0, ncand = 0, ex0 = NONE, ex1 = NONE, nex = 0, exk[8], exr[8];
    uint32_t cA = 0, cB = 0, cC = 0, mx, my, ua, s, f1, f1r, m3, f2, f2r, m4, off, n0, on = 0, mxid = 0;
    int phis = 0, steps = 0, cav = 0, in_fn = 0;
    memset(&C, 0, sizeof C);
    C.nmin = NONE;
    if (out) *out = NULL;
    if (out_words) *out_words = 0;
    if (info) { memset(info, 0, sizeof *info); info->words_in = (uint32_t)n; }
    if (!w || n < 6 || n > MAXW || w[0] != 0x07230203u || w[3] < 2u || w[3] > MAXW) OTHER("not a module");
    C.w = w;
    C.n = (uint32_t)n;
    C.bound = w[3];
    /* ---- the instruction list ---- */
    for (at = 5; at < C.n;) {
        const uint32_t wc = w[at] >> 16;
        if (!wc || wc > C.n - at) OTHER("broken instruction at word %u", at);
        C.ni++;
        at += wc;
    }
    C.pos = (uint32_t*)HeapAlloc(hp, 0, (SIZE_T)(C.ni + 1u) * 4u);
    C.def = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (SIZE_T)C.bound * 4u);
    C.uoff = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (SIZE_T)(C.bound + 1u) * 4u);
    C.cval = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (SIZE_T)C.bound * 4u);
    C.isc = (uint8_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, C.bound);
    C.nw = (uint8_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, C.bound);
    C.isfc = (uint8_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, C.bound);
    C.xp = (uint8_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, C.bound);
    cnt = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (SIZE_T)(C.bound + 1u) * 4u);
    cl = (uint32_t*)HeapAlloc(hp, 0, (SIZE_T)(C.ni + 1u) * 4u);
    if (!C.pos || !C.def || !C.uoff || !C.cval || !C.isc || !C.nw || !C.isfc || !C.xp || !cnt || !cl) OTHER("out of memory");
    for (at = 5, k = 0; at < C.n; at += w[at] >> 16) C.pos[k++] = at;
    /* ---- defs, constants, use counts ---- */
    for (k = 0; k < C.ni; k++) {
        const uint32_t op = OP(c, k), wc = WCK(c, k);
        uint32_t j;
        if (has_tr(op) && wc >= 3u) {
            const uint32_t r = WD(c, k, 2);
            if (r >= C.bound) OTHER("id %u >= bound", r);
            if (C.def[r]) OTHER("id %u defined twice", r);
            C.def[r] = k + 1u;
        }
        if (op == P_CONST && wc == 4u && WD(c, k, 2) < C.bound) { C.isc[WD(c, k, 2)] = 1; C.cval[WD(c, k, 2)] = WD(c, k, 3); }
        if (skip_uses(op)) continue;
        for (j = use_start(op); j < wc; j++) {
            const uint32_t x = WD(c, k, j);
            if (x < C.bound) cnt[x]++;
        }
    }
    for (i = 0; i < C.bound; i++) C.uoff[i + 1] = C.uoff[i] + cnt[i];
    C.ulist = (uint32_t*)HeapAlloc(hp, 0, (SIZE_T)(C.uoff[C.bound] + 1u) * 4u);
    if (!C.ulist) OTHER("out of memory");
    memset(cnt, 0, (SIZE_T)(C.bound + 1u) * 4u);
    for (k = 0; k < C.ni; k++) {
        const uint32_t op = OP(c, k), wc = WCK(c, k);
        uint32_t j;
        if (skip_uses(op)) continue;
        for (j = use_start(op); j < wc; j++) {
            const uint32_t x = WD(c, k, j);
            if (x < C.bound) C.ulist[C.uoff[x] + cnt[x]++] = k;
        }
    }
    /* ---- marks ---- */
    for (k = 0; k < C.ni; k++) {
        const uint32_t op = OP(c, k), wc = WCK(c, k);
        if (op == P_DECORATE && wc >= 4u && WD(c, k, 2) == 11u && WD(c, k, 3) == 15u) {
            if (nfc >= 8) OTHER("FragCoord decorations > 8");
            fc[nfc++] = WD(c, k, 1);
            if (WD(c, k, 1) < C.bound) C.isfc[WD(c, k, 1)] = 1;
        }
        if (op == P_CONST && wc == 4u && (approx(WD(c, k, 3), 0.0671105608) || approx(WD(c, k, 3), 0.00583714992) || approx(WD(c, k, 3), 52.9829189))) nign++;
        if (op == P_EXTINST && wc == 8u && WD(c, k, 4) == G_FCLAMP && isconst(c, WD(c, k, 6)) && C.cval[WD(c, k, 6)] == 0u &&
            isconst(c, WD(c, k, 7)) && C.cval[WD(c, k, 7)] == 0x3f800000u)
            cl[ncl++] = WD(c, k, 2);
    }
    if (!nign) { cls = HTPR_PLAIN; goto done; } /* FragCoord alone is no mark (perm 1 has its own); FClamp(., 0, 1) alone neither */
    /* ---- jitter chain ---- */
    for (i = 0; i < nfc; i++) {
        const uint32_t f = fc[i];
        uint32_t q;
        if (f >= C.bound) continue;
        for (q = C.uoff[f]; q < C.uoff[f + 1]; q++) {
            const uint32_t u = C.ulist[q];
            if (OP(c, u) == P_LOAD && WD(c, u, 3) == f) { ncand++; F = f; L = WD(c, u, 2); kL = u; }
        }
    }
    (void)kL;
    if (ncand != 1) OTHER("FragCoord loads %u", ncand);
    add_new(c, F);
    add_new(c, L);
    if (L >= C.bound) OTHER("FragCoord load id");
    for (i = C.uoff[L]; i < C.uoff[L + 1]; i++) {
        const uint32_t u = C.ulist[i];
        uint32_t q, comp, found = 0;
        if (OP(c, u) != P_CEXT || WCK(c, u) != 5u) OTHER("FragCoord load used by op %u", OP(c, u));
        comp = WD(c, u, 4);
        for (q = 0; q < nex; q++)
            if (exk[q] == comp) { exr[q] = WD(c, u, 2); found = 1; }
        if (!found) {
            if (nex >= 8) OTHER("extracts");
            exk[nex] = comp;
            exr[nex] = WD(c, u, 2);
            nex++;
        }
    }
    for (i = 0; i < nex; i++) {
        if (exk[i] == 0u) ex0 = exr[i];
        else if (exk[i] == 1u) ex1 = exr[i];
    }
    if (nex != 2 || ex0 == NONE || ex1 == NONE) OTHER("extracts (%u)", nex);
    mx = fmul_by(c, ex0, 0.0671105608, &cA);
    my = fmul_by(c, ex1, 0.00583714992, &cB);
    if (mx == NONE || my == NONE) OTHER("IGN x / y multipliers");
    ua = single(c, mx);
    if (ua == NONE || OP(c, ua) != P_FADD || WCK(c, ua) != 5u ||
        !((WD(c, ua, 3) == mx && WD(c, ua, 4) == my) || (WD(c, ua, 3) == my && WD(c, ua, 4) == mx)))
        OTHER("IGN add");
    s = WD(c, ua, 2);
    f1 = single(c, s);
    if (f1 == NONE || OP(c, f1) != P_EXTINST || WD(c, f1, 4) != G_FRACT) OTHER("fract 1");
    f1r = WD(c, f1, 2);
    m3 = fmul_by(c, f1r, 52.9829189, &cC);
    if (m3 == NONE) OTHER("IGN scale");
    f2 = single(c, m3);
    if (f2 == NONE || OP(c, f2) != P_EXTINST || WD(c, f2, 4) != G_FRACT) OTHER("fract 2");
    f2r = WD(c, f2, 2);
    m4 = single(c, f2r);
    if (m4 == NONE || OP(c, m4) != P_FMUL) OTHER("offset mul");
    off = WD(c, m4, 2);
    add_new(c, ex0); add_new(c, ex1); add_new(c, mx); add_new(c, cA); add_new(c, my); add_new(c, cB); add_new(c, s); add_new(c, f1r);
    add_new(c, m3); add_new(c, cC); add_new(c, f2r); add_new(c, off);
    if (off >= C.bound) OTHER("offset id");
    /* ---- uses of off ---- */
    for (i = C.uoff[off]; i < C.uoff[off + 1]; i++) {
        const uint32_t u = C.ulist[i], op = OP(c, u);
        if (op == P_FSUB && WD(c, u, 4) == off && isconst(c, WD(c, u, 3)) && C.cval[WD(c, u, 3)] == 0x3f800000u) {
            const uint32_t bc = single(c, WD(c, u, 2));
            uint32_t ph, rtype, same = NONE, kp, j, q;
            if (bc == NONE || OP(c, bc) != P_BITCAST) OTHER("layer bitcast");
            ph = single(c, WD(c, bc, 2));
            if (ph == NONE || OP(c, ph) != P_PHI) OTHER("layer phi");
            rtype = WD(c, bc, 1);
            for (q = 0; q < C.ni && same == NONE; q++)
                if (OP(c, q) == P_CONST && WCK(c, q) == 4u && WD(c, q, 1) == rtype && WD(c, q, 3) == 0x3f800000u) same = WD(c, q, 2);
            if (same == NONE) OTHER("no constant with the bits of 1.0 for the layer phi");
            kp = D(c, WD(c, ph, 2));
            if (kp == NONE) OTHER("layer phi def");
            for (j = 3; j < WCK(c, kp); j += 2)
                if (WD(c, kp, j) == WD(c, bc, 2)) { rev_set(c, kp, j, same); phis++; }
            add_new(c, WD(c, u, 2));
            add_new(c, WD(c, bc, 2));
            if (WD(c, u, 3) != same) add_new(c, WD(c, u, 3));
        } else if (op == P_FMUL && (WD(c, u, 3) == off || WD(c, u, 4) == off)) {
            const uint32_t sub = single(c, WD(c, u, 2));
            uint32_t ph, kp, j;
            if (sub == NONE || OP(c, sub) != P_FSUB || WD(c, sub, 4) != WD(c, u, 2)) OTHER("uv sub");
            ph = single(c, WD(c, sub, 2));
            if (ph == NONE || OP(c, ph) != P_PHI) OTHER("uv phi");
            kp = D(c, WD(c, ph, 2));
            if (kp == NONE) OTHER("uv phi def");
            for (j = 3; j < WCK(c, kp); j += 2)
                if (WD(c, kp, j) == WD(c, sub, 2)) { rev_set(c, kp, j, WD(c, sub, 3)); phis++; }
            add_new(c, WD(c, u, 2));
            add_new(c, WD(c, sub, 2));
        } else {
            OTHER("offset used by op %u", op);
        }
    }
    /* ---- step count ---- */
    for (k = 0; k < C.ni; k++) {
        uint32_t x, d, a, b;
        if (OP(c, k) != P_FTOS) continue;
        x = WD(c, k, 3);
        d = D(c, x);
        if (d == NONE || OP(c, d) != P_FMUL || rev_has_value(c, x)) continue;
        a = WD(c, d, 3);
        b = WD(c, d, 4);
        if (isconst(c, b) && approx(C.cval[b], 1.5) && nuses(c, b) == 1u && x > C.nmin && nuses(c, x) == 1u) {
            rev_set(c, k, 3, a);
            add_new(c, x);
            add_new(c, b);
            steps++;
        }
    }
    /* ---- cavity ---- */
    for (i = 0; i < ncl; i++) {
        const uint32_t cid = cl[i];
        uint32_t mk, kk, fs, fac, q, stack[256], sp = 0;
        if (cid < C.nmin) continue;
        mk = single(c, cid);
        if (mk == NONE || OP(c, mk) != P_FMUL) continue;
        kk = WD(c, mk, 3) == cid ? WD(c, mk, 4) : WD(c, mk, 3);
        fs = single(c, WD(c, mk, 2));
        if (fs == NONE || OP(c, fs) != P_FSUB || WD(c, fs, 4) != WD(c, mk, 2)) continue;
        fac = WD(c, fs, 2);
        if (fac >= C.bound) OTHER("cavity factor id");
        for (q = C.uoff[fac]; q < C.uoff[fac + 1]; q++) {
            const uint32_t u = C.ulist[q];
            uint32_t obj, st;
            if (OP(c, u) != P_FMUL) OTHER("cavity factor used by op %u", OP(c, u));
            obj = WD(c, u, 3) == fac ? WD(c, u, 4) : WD(c, u, 3);
            st = single(c, WD(c, u, 2));
            if (st == NONE || OP(c, st) != P_STORE || WD(c, st, 2) != WD(c, u, 2)) OTHER("cavity store");
            rev_set(c, st, 2, obj);
            add_new(c, WD(c, u, 2));
            cav++;
        }
        add_new(c, cid);
        add_new(c, WD(c, mk, 2));
        add_new(c, fac);
        add_new(c, kk);
        /* the depth phis feeding the clamp (each phi expanded once: the reference would never end on a phi cycle) */
        {
            const uint32_t dc = D(c, cid);
            if (dc == NONE) OTHER("clamp def");
            stack[sp++] = WD(c, dc, 5);
        }
        while (sp) {
            const uint32_t x = stack[--sp], d = D(c, x);
            uint32_t j;
            if (d == NONE || OP(c, d) != P_PHI || x < C.nmin) continue;
            add_new(c, x);
            if (C.xp[x]) continue;
            C.xp[x] = 1;
            for (j = 3; j < WCK(c, d); j += 2) {
                if (sp >= 256) OTHER("depth phi walk too deep");
                stack[sp++] = WD(c, d, j);
            }
        }
    }
    if (cav > 6) OTHER("cavity stores %d > 6", cav);
    if (C.bad) OTHER("an addition outside the bound / too many reverts");
    /* ---- closure: every id at or above the lowest addition is a recognised addition (constants join it) ---- */
    n0 = C.nmin;
    for (i = n0; i < C.bound; i++) {
        uint32_t d;
        if (!C.def[i] || C.nw[i]) continue;
        d = C.def[i] - 1u;
        if (OP(c, d) != P_CONST) OTHER("unrecognised id %u above the additions (from %u)", i, n0);
    }
    for (i = n0; i < C.bound; i++)
        if (C.def[i] && !C.nw[i]) add_new(c, i); /* constants PatchPom added (the strip checks they were used by additions only) */
    /* ---- revert + strip ---- */
    o = (uint32_t*)HeapAlloc(hp, 0, (SIZE_T)C.n * 4u);
    if (!o) OTHER("out of memory");
    memcpy(o, w, 20u);
    on = 5;
    for (k = 0; k < C.ni; k++) {
        const uint32_t op = OP(c, k), wc = WCK(c, k), base = on;
        uint32_t j, r;
        memcpy(o + on, w + C.pos[k], (size_t)wc * 4u);
        for (r = 0; r < C.nrev; r++)
            if (C.rev[r].k == k && C.rev[r].j < wc) o[base + C.rev[r].j] = C.rev[r].v;
        if (has_tr(op) && wc >= 3u && is_new(c, o[base + 2])) continue;
        if ((op == P_DECORATE || op == P_NAME) && wc >= 2u && is_new(c, o[base + 1])) continue;
        if (op == P_EP) {
            uint32_t q = base + 1;
            for (j = 1; j < wc; j++) {
                const uint32_t x = w[C.pos[k] + j];
                if (!(is_new(c, x) && x < C.bound && C.isfc[x])) o[q++] = x;
            }
            o[base] = ((q - base) << 16) | P_EP;
            on = q;
            continue;
        }
        on += wc;
    }
    /* no remaining use of a removed id; no id at or above n0 still defined */
    for (at = 5; at < on; at += o[at] >> 16) {
        const uint32_t op = o[at] & 0xffffu, wc = o[at] >> 16;
        uint32_t j, rid = NONE;
        if (!wc || at + wc > on) OTHER("internal: strip stream");
        if (op == P_FUNCTION) in_fn = 1;
        if (!skip_uses(op))
            for (j = use_start(op); j < wc; j++)
                if (is_new(c, o[at + j])) OTHER("a removed id %u is still used (op %u)", o[at + j], op);
        if (in_fn) {
            if (op == P_LABEL && wc >= 2u) rid = o[at + 1];
            else if (!no_result(op) && wc >= 3u) rid = o[at + 2];
        } else {
            if (op >= 19u && op <= 39u && wc >= 2u) rid = o[at + 1];
            else if (((op >= 43u && op <= 52u) || op == P_VAR || op == 1u || op == P_FUNCTION) && wc >= 3u) rid = o[at + 2];
            else if ((op == 11u || op == 7u || op == 73u) && wc >= 2u) rid = o[at + 1];
        }
        if (rid != NONE && rid >= n0 && rid < C.bound) OTHER("id %u at or above the additions (from %u) is still defined (op %u)", rid, n0, op);
        if (rid != NONE && rid > mxid && rid < C.bound) mxid = rid;
    }
    /* r3 D (r2 verifier, mutation w104 / w96): the post-check - every OpEntryPoint interface id of the reverted copy is a global
     * OpVariable (not Function storage); else OTHER = untouched (an input whose interface list names a non-variable is never patched) */
    for (at = 5; at < on; at += o[at] >> 16) {
        const uint32_t op = o[at] & 0xffffu, wc = o[at] >> 16;
        uint32_t j;
        if (op != 15u || wc < 4u) continue;
        for (j = 3u; j < wc; j++) { /* the name: up to the word that holds its terminating 0 byte */
            const uint32_t x = o[at + j];
            if (!(x & 0xffu) || !(x & 0xff00u) || !(x & 0xff0000u) || !(x & 0xff000000u)) { j++; break; }
        }
        for (; j < wc; j++) {
            const uint32_t id = o[at + j];
            const uint32_t dk = id < C.bound ? C.def[id] : 0u;
            if (!dk || OP(c, dk - 1u) != P_VAR || WCK(c, dk - 1u) < 4u || WD(c, dk - 1u, 3) == 7u)
                OTHER("OpEntryPoint interface id %u is not a global variable", id);
        }
    }
    o[3] = n0;
    if (out && out_words) {
        *out = o;
        *out_words = on;
        o = NULL;
    }
    if (info) {
        info->phis = phis;
        info->steps = steps;
        info->cavity = cav;
        info->additions = (int)C.nnew;
        info->n0 = n0;
        info->words_out = on;
    }
    cls = HTPR_LANTERN;
done:
    if (o) HeapFree(hp, 0, o);
    if (C.pos) HeapFree(hp, 0, C.pos);
    if (C.def) HeapFree(hp, 0, C.def);
    if (C.uoff) HeapFree(hp, 0, C.uoff);
    if (C.ulist) HeapFree(hp, 0, C.ulist);
    if (C.cval) HeapFree(hp, 0, C.cval);
    if (C.isc) HeapFree(hp, 0, C.isc);
    if (C.nw) HeapFree(hp, 0, C.nw);
    if (C.isfc) HeapFree(hp, 0, C.isfc);
    if (C.xp) HeapFree(hp, 0, C.xp);
    if (cnt) HeapFree(hp, 0, cnt);
    if (cl) HeapFree(hp, 0, cl);
    return cls;
}

void htpr_free(uint32_t* p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
