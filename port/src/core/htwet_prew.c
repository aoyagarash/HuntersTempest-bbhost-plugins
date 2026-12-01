/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_prew.c - see htwet_prew.h (port_nvidia_fix B5). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "htwet_prew.h"

#define OP_Variable 59u
#define OP_Load 61u
#define OP_AccessChain 65u
#define OP_Label 248u

size_t htpre_cap(const uint32_t* pre, uint32_t pre_n, uint32_t cb, const HtPreAnchor* an, int nan)
{
    /* fix-r1: the offset clone is AC 6 + Load up to 6 (memory operands) + BFE 6 + SRL 5 = 23 words (was 21) */
    size_t c = (size_t)pre_n + 23u + 5u * htcb_count_cb_ac(pre, pre_n, cb);
    uint32_t at = 0;
    int i;
    while (at < pre_n) {
        const uint32_t wc = pre[at] >> 16;
        if (!wc || wc > pre_n - at) break;
        if ((pre[at] & 0xffffu) == OP_Load && wc == 4u)
            for (i = 0; i < nan; i++)
                if (an[i].plan && pre[at + 3] == an[i].var) c += an[i].plan->nwords;
        at += wc;
    }
    return c;
}

#define FAILR(...) do { if (why && why_n) _snprintf_s(why, why_n, _TRUNCATE, __VA_ARGS__); return 0; } while (0)

int htpre_rewrite(const HtiMod* M, const uint32_t* pre, uint32_t pre_n, uint32_t cb, const HtCbOff* c, const HtPreAnchor* an, int nan,
                  uint32_t first_id, uint32_t* o, size_t cap, size_t* ow, uint32_t* n_ids, uint32_t* n_splices, uint32_t* nc,
                  uint32_t* n_nc, uint32_t nc_cap, char* why, size_t why_n)
{
    uint32_t at = 0, next = first_id, clone = 0;
    int i;
    *ow = 0;
    *n_ids = 0;
    *n_splices = 0;
    if (why && why_n) why[0] = 0;
#define ROOM(k) do { if (*ow + (size_t)(k) > cap) FAILR("PRE rewrite: output overflow"); } while (0)
    /* 1. leading OpLabel + the OpVariables */
    if (at < pre_n && (pre[at] & 0xffffu) == OP_Label && (pre[at] >> 16) == 2u) {
        ROOM(2);
        memcpy(o + *ow, pre + at, 8u);
        *ow += 2;
        at += 2;
    }
    while (at < pre_n && (pre[at] & 0xffffu) == OP_Variable) {
        const uint32_t wc = pre[at] >> 16;
        if (!wc || wc > pre_n - at) FAILR("PRE rewrite: broken template instruction");
        ROOM(wc);
        memcpy(o + *ow, pre + at, (size_t)wc * 4u);
        *ow += wc;
        at += wc;
    }
    /* 2. the offset clone */
    if (c && c->off && htcb_count_cb_ac(pre + at, pre_n - at, cb) > 0) {
        const uint32_t F = next;
        uint32_t j;
        ROOM(6u + c->load_wc + 6u + 5u);
        o[(*ow)++] = (6u << 16) | OP_AccessChain; o[(*ow)++] = c->pc_ptr; o[(*ow)++] = F; o[(*ow)++] = c->pc_var;
        o[(*ow)++] = c->c_half; o[(*ow)++] = c->c_comp;
        o[(*ow)++] = (c->load_wc << 16) | OP_Load; o[(*ow)++] = M->t_u32; o[(*ow)++] = F + 1u; o[(*ow)++] = F;
        for (j = 4; j < c->load_wc; j++) o[(*ow)++] = c->load_mo[j - 4];
        o[(*ow)++] = (6u << 16) | HTCB_OP_BFE; o[(*ow)++] = M->t_u32; o[(*ow)++] = F + 2u; o[(*ow)++] = F + 1u;
        o[(*ow)++] = c->c_shift; o[(*ow)++] = c->c_8;
        o[(*ow)++] = (5u << 16) | HTCB_OP_SRL; o[(*ow)++] = M->t_u32; o[(*ow)++] = F + 3u; o[(*ow)++] = F + 2u; o[(*ow)++] = c->c_2;
        clone = F + 3u;
        next = F + 4u;
    }
    /* 3. the rest */
    while (at < pre_n) {
        const uint32_t wc = pre[at] >> 16, op = pre[at] & 0xffffu;
        const HtiPlan* pl = NULL;
        if (!wc || wc > pre_n - at) FAILR("PRE rewrite: broken template instruction");
        if (clone && op == OP_AccessChain && wc == 6u && pre[at + 3] == cb) {
            const uint32_t N = next++;
            ROOM(5u + 6u);
            o[(*ow)++] = (5u << 16) | HTCB_OP_IADD; o[(*ow)++] = M->t_u32; o[(*ow)++] = N; o[(*ow)++] = pre[at + 5]; o[(*ow)++] = clone;
            memcpy(o + *ow, pre + at, 24u);
            o[*ow + 5] = N;
            *ow += 6;
            at += wc;
            continue;
        }
        if (op == OP_Load && wc == 4u && pre[at + 1] == M->t_v4)
            for (i = 0; i < nan; i++)
                if (an[i].plan && pre[at + 3] == an[i].var) pl = an[i].plan;
        if (pl) {
            if (!hti_emit(M, pl, pre[at + 2], &next, o, cap, ow, nc, n_nc, nc_cap)) FAILR("PRE rewrite: interpolation splice overflow");
            (*n_splices)++;
            at += wc;
            continue;
        }
        ROOM(wc);
        memcpy(o + *ow, pre + at, (size_t)wc * 4u);
        *ow += wc;
        at += wc;
    }
#undef ROOM
    *n_ids = next - first_id;
    return 1;
}
