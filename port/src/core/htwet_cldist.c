/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_cldist.c - see htwet_cldist.h (r2 F5). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_cldist.h"

#define C_NAME 5u
#define C_EP 15u
#define C_TBOOL 20u
#define C_TINT 21u
#define C_TFLOAT 22u
#define C_TVEC 23u
#define C_TPTR 32u
#define C_CONST 43u
#define C_FUNCTION 54u
#define C_VAR 59u
#define C_LOAD 61u
#define C_AC 65u
#define C_DECORATE 71u
#define C_FOLT 184u
#define C_SELMERGE 247u
#define C_LABEL 248u
#define C_BRANCH 249u
#define C_BRCOND 250u
#define C_DEMOTE 5380u
#define C_MAXB (1u << 22)

#define WCX(at) (w[at] >> 16)
#define OPX(at) (w[at] & 0xffffu)
#define NO(...) do { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, __VA_ARGS__); rc = -1; goto done; } while (0)

static const char kName0[16] = {'c', 'l', 'd', 'i', 's', 't', '_', 'a', 't', 't', 'r', '0', 0, 0, 0, 0};

/* the shared scan: the one name "cldist_attr0", its variable (storage class sc, float4 pointer), its only decoration Location 0,
 * no other variable of that storage class at Location 0. def[] = word offsets of types / constants / variables. */
static int scan_common(const uint32_t* w, uint32_t n, uint32_t sc_want, uint32_t* def, uint32_t bound, uint32_t* var, char* why, size_t why_n)
{
    uint32_t at, ncl = 0, V = 0, nd = 0, locok = 0, loc0[16], nloc0 = 0, i;
    int rc = 0;
    for (at = 5; at < n; at += WCX(at)) {
        const uint32_t wc = WCX(at), op = OPX(at);
        if (!wc || wc > n - at) NO("F5: broken instruction at word %u", at);
        if ((op == C_TBOOL || op == C_TINT || op == C_TFLOAT || op == C_TVEC || op == C_TPTR) && wc >= 2 && w[at + 1] < bound) def[w[at + 1]] = at;
        if ((op == C_CONST || op == C_VAR) && wc >= 3 && w[at + 2] < bound) def[w[at + 2]] = at;
        if (op == C_NAME && wc >= 5 && !memcmp(w + at + 2, "cldist_attr", 11)) {
            ncl++;
            if (wc == 6 && !memcmp(w + at + 2, kName0, 16)) V = w[at + 1];
        }
        if (op == C_DECORATE && wc == 4 && w[at + 2] == 30u && w[at + 3] == 0u && nloc0 < 16) loc0[nloc0++] = w[at + 1];
    }
    if (!ncl) return 0;
    if (ncl != 1 || !V || V >= bound) NO("F5: clip-distance names (%u) are not the emulation's one cldist_attr0", ncl);
    for (at = 5; at < n; at += WCX(at)) {
        const uint32_t wc = WCX(at), op = OPX(at);
        if ((op == C_DECORATE || op == 332u || op == 5632u) && wc >= 3 && w[at + 1] == V) {
            nd++;
            if (op == C_DECORATE && wc == 4 && w[at + 2] == 30u && w[at + 3] == 0u) locok = 1;
        }
        if (op == 72u && wc >= 3 && w[at + 1] == V) nd += 2; /* OpMemberDecorate on it: not the emulation */
    }
    if (nd != 1 || !locok) NO("F5: cldist_attr0 is not decorated with Location 0 alone");
    {
        const uint32_t vd = def[V];
        const uint32_t* pt;
        const uint32_t* vt;
        const uint32_t* ft;
        if (!vd || OPX(vd) != C_VAR || WCX(vd) != 4 || w[vd + 3] != sc_want) NO("F5: cldist_attr0 is not one %s variable", sc_want == 1u ? "Input" : "Output");
        pt = w[vd + 1] < bound && def[w[vd + 1]] ? w + def[w[vd + 1]] : NULL;
        if (!pt || (pt[0] & 0xffffu) != C_TPTR || (pt[0] >> 16) != 4u || pt[2] != sc_want) NO("F5: cldist_attr0's pointer type");
        vt = pt[3] < bound && def[pt[3]] ? w + def[pt[3]] : NULL;
        if (!vt || (vt[0] & 0xffffu) != C_TVEC || (vt[0] >> 16) != 4u || vt[3] != 4u) NO("F5: cldist_attr0 is not a float4");
        ft = vt[2] < bound && def[vt[2]] ? w + def[vt[2]] : NULL;
        if (!ft || (ft[0] & 0xffffu) != C_TFLOAT || ft[2] != 32u) NO("F5: cldist_attr0 is not a float4");
    }
    for (i = 0; i < nloc0; i++) { /* no other variable of that storage class at Location 0: the game's attributes moved by one */
        const uint32_t x = loc0[i], d = x < bound ? def[x] : 0u;
        if (x == V) continue;
        if (d && OPX(d) == C_VAR && WCX(d) >= 4 && w[d + 3] == sc_want) NO("F5: another %s at Location 0 next to cldist_attr0", sc_want == 1u ? "input" : "output");
    }
    *var = V;
    rc = 1;
done:
    return rc;
}

static int is_term(uint32_t op) { return op == C_LABEL || op == C_BRANCH || op == C_BRCOND || op == 251u || op == 252u || op == 253u || op == 254u || op == 255u || op == 4416u; }

int htcl_fs(const uint32_t* w, uint32_t n, uint32_t entry_label_at, uint32_t* var, uint32_t* region_label_at, char* why, size_t why_n)
{
    uint32_t* def = NULL;
    uint32_t bound, at, V = 0, nac = 0, ac[4], k, fn = 0;
    int rc;
    if (why && why_n) why[0] = 0;
    *var = 0;
    *region_label_at = 0;
    if (!w || n < 6 || w[3] < 2u || w[3] > C_MAXB) return 0;
    bound = w[3];
    def = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)bound * 4u);
    if (!def) { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, "F5: out of memory"); return -1; }
    rc = scan_common(w, n, 1u, def, bound, &V, why, why_n);
    if (rc <= 0) goto done;
    rc = -1;
    /* every use of the input: the four AccessChains of the discards, in order, else not the emulation */
    for (at = 5; at < n; at += WCX(at)) {
        const uint32_t wc = WCX(at), op = OPX(at);
        uint32_t j;
        if (op == C_FUNCTION) fn = at;
        if (op == C_NAME || op == C_DECORATE || op == C_EP || at == def[V]) continue;
        for (j = 1; j < wc; j++) {
            if (w[at + j] != V) continue;
            if (op == C_AC && wc == 5 && j == 3 && fn && nac < 4) ac[nac++] = at;
            else NO("F5: cldist_attr0 is used otherwise (op %u)", op);
        }
    }
    if (nac != 4) NO("F5: %u reads of cldist_attr0 (want the emulation's 4)", nac);
    if (!entry_label_at || entry_label_at >= ac[0] || OPX(entry_label_at) != C_LABEL) NO("F5: the discards are not after the entry label");
    for (at = entry_label_at + WCX(entry_label_at); at < ac[0]; at += WCX(at))
        if (is_term(OPX(at))) NO("F5: the first discard is not in the entry block");
    for (k = 0; k < 4; k++) {
        uint32_t p = ac[k], a, l, c, m, kl, pf, ck, z, f32;
        const uint32_t* d;
        /* %a = OpAccessChain %pf %cldist %ck */
        pf = w[p + 1]; a = w[p + 2]; ck = w[p + 4];
        d = pf < bound && def[pf] ? w + def[pf] : NULL;
        if (!d || (d[0] & 0xffffu) != C_TPTR || d[2] != 1u) NO("F5: discard %u: not an Input pointer", k);
        {
            const uint32_t* ft = d[3] < bound && def[d[3]] ? w + def[d[3]] : NULL;
            if (!ft || (ft[0] & 0xffffu) != C_TFLOAT || ft[2] != 32u) NO("F5: discard %u: not a float read", k);
            f32 = d[3];
        }
        d = ck < bound && def[ck] ? w + def[ck] : NULL;
        if (!d || (d[0] & 0xffffu) != C_CONST || (d[0] >> 16) != 4u || d[3] != k) NO("F5: discard %u: component is not the constant %u", k, k);
        {
            const uint32_t* it = d[1] < bound && def[d[1]] ? w + def[d[1]] : NULL;
            if (!it || (it[0] & 0xffffu) != C_TINT || it[2] != 32u) NO("F5: discard %u: component type", k);
        }
        p += 5;
        /* %l = OpLoad %f32 %a */
        if (p + 4 > n || OPX(p) != C_LOAD || WCX(p) != 4 || w[p + 1] != f32 || w[p + 3] != a) NO("F5: discard %u: no load", k);
        l = w[p + 2];
        p += 4;
        /* %c = OpFOrdLessThan %bool %l %zero */
        if (p + 5 > n || OPX(p) != C_FOLT || WCX(p) != 5 || w[p + 3] != l) NO("F5: discard %u: no FOrdLessThan", k);
        z = w[p + 4];
        d = z < bound && def[z] ? w + def[z] : NULL;
        if (!d || (d[0] & 0xffffu) != C_CONST || (d[0] >> 16) != 4u || d[3] != 0u) NO("F5: discard %u: not compared with 0.0", k);
        c = w[p + 2];
        p += 5;
        /* OpSelectionMerge %m None ; OpBranchConditional %c %kill %m */
        if (p + 3 > n || OPX(p) != C_SELMERGE || WCX(p) != 3 || w[p + 2] != 0u) NO("F5: discard %u: no selection merge", k);
        m = w[p + 1];
        p += 3;
        if (p + 4 > n || OPX(p) != C_BRCOND || WCX(p) != 4 || w[p + 1] != c || w[p + 3] != m) NO("F5: discard %u: no conditional branch", k);
        kl = w[p + 2];
        p += 4;
        /* %kill = OpLabel ; OpDemoteToHelperInvocation ; OpBranch %m ; %m = OpLabel */
        if (p + 2 > n || OPX(p) != C_LABEL || WCX(p) != 2 || w[p + 1] != kl) NO("F5: discard %u: no kill block", k);
        p += 2;
        if (p + 1 > n || OPX(p) != C_DEMOTE || WCX(p) != 1) NO("F5: discard %u: no DemoteToHelperInvocation", k);
        p += 1;
        if (p + 2 > n || OPX(p) != C_BRANCH || WCX(p) != 2 || w[p + 1] != m) NO("F5: discard %u: the kill block does not end in the merge", k);
        p += 2;
        if (p + 2 > n || OPX(p) != C_LABEL || WCX(p) != 2 || w[p + 1] != m) NO("F5: discard %u: the merge block does not follow", k);
        if (k < 3 && p + 2 != ac[k + 1]) NO("F5: discard %u: the next discard does not start its merge block", k);
        if (k == 3) *region_label_at = p;
    }
    *var = V;
    rc = 1;
done:
    HeapFree(GetProcessHeap(), 0, def);
    return rc;
}

int htcl_vs(const uint32_t* w, uint32_t n, uint32_t* var, char* why, size_t why_n)
{
    uint32_t* def;
    uint32_t bound, V = 0;
    int rc;
    if (why && why_n) why[0] = 0;
    *var = 0;
    if (!w || n < 6 || w[3] < 2u || w[3] > C_MAXB) return 0;
    bound = w[3];
    def = (uint32_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (SIZE_T)bound * 4u);
    if (!def) { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, "F5: out of memory"); return -1; }
    rc = scan_common(w, n, 3u, def, bound, &V, why, why_n);
    if (rc > 0) *var = V;
    HeapFree(GetProcessHeap(), 0, def);
    return rc;
}
