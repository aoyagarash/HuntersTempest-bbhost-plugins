/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_cbofs.c - see htwet_cbofs.h (port_nvidia_fix B4, F1-common). */
#include "htwet_cbofs.h"

#define OP_Constant 43u
#define OP_TypePointer 32u
#define OP_TypeVector 23u
#define OP_Variable 59u
#define OP_Load 61u
#define OP_AccessChain 65u
#define SC_PushConstant 9u
#define SC_Uniform 2u

static int64_t cu(HtcbDef d, const void* ctx, uint32_t id, uint32_t t_u32)
{
    const uint32_t* c = d(ctx, id);
    if (!c || (c[0] & 0xffffu) != OP_Constant || (c[0] >> 16) != 4u || c[1] != t_u32) return -1;
    return (int64_t)c[3];
}

int htcb_is_dword_off(HtcbDef d, const void* ctx, uint32_t id, uint32_t t_u32, HtCbOff* o)
{
    const uint32_t *s, *b, *l, *a, *v, *p;
    int64_t sh;
    uint32_t lwc, i;
    if (!d || !t_u32) return 0;
    s = d(ctx, id);
    if (!s || (s[0] & 0xffffu) != HTCB_OP_SRL || (s[0] >> 16) != 5u || s[1] != t_u32 || cu(d, ctx, s[4], t_u32) != 2) return 0;
    b = d(ctx, s[3]);
    if (!b || (b[0] & 0xffffu) != HTCB_OP_BFE || (b[0] >> 16) != 6u || b[1] != t_u32) return 0;
    sh = cu(d, ctx, b[4], t_u32);
    if (sh != 0 && sh != 8 && sh != 16 && sh != 24) return 0;
    if (cu(d, ctx, b[5], t_u32) != 8) return 0;
    l = d(ctx, b[3]);
    if (!l || (l[0] & 0xffffu) != OP_Load) return 0;
    lwc = l[0] >> 16;
    if (lwc < 4u || lwc > 6u || l[1] != t_u32) return 0;
    a = d(ctx, l[3]);
    if (!a || (a[0] & 0xffffu) != OP_AccessChain || (a[0] >> 16) != 6u) return 0;
    v = d(ctx, a[3]);
    if (!v || (v[0] & 0xffffu) != OP_Variable || (v[0] >> 16) < 4u || v[3] != SC_PushConstant) return 0;
    p = d(ctx, a[1]);
    if (!p || (p[0] & 0xffffu) != OP_TypePointer || (p[0] >> 16) != 4u || p[2] != SC_PushConstant || p[3] != t_u32) return 0;
    if (cu(d, ctx, a[4], t_u32) < 0 || cu(d, ctx, a[5], t_u32) < 0) return 0;
    if (o) {
        o->off = id;
        o->pc_ptr = a[1];
        o->pc_var = a[3];
        o->c_half = a[4];
        o->c_comp = a[5];
        o->c_shift = b[4];
        o->c_8 = b[5];
        o->c_2 = s[4];
        o->load_wc = lwc;
        o->load_mo[0] = o->load_mo[1] = 0;
        for (i = 4; i < lwc; i++) o->load_mo[i - 4] = l[i];
    }
    return 1;
}

int htcb_index(HtcbDef d, const void* ctx, uint32_t idx, uint32_t t_u32, int64_t* k, uint32_t* off, HtCbOff* o)
{
    const uint32_t* a;
    int64_t c;
    int t;
    if (!d || !t_u32) return 0;
    c = cu(d, ctx, idx, t_u32);
    if (c >= 0) {
        *k = c;
        *off = 0;
        return 1;
    }
    a = d(ctx, idx);
    if (!a || (a[0] & 0xffffu) != HTCB_OP_IADD || (a[0] >> 16) != 5u || a[1] != t_u32) return 0;
    for (t = 0; t < 2; t++) {
        const uint32_t x = a[3 + t], y = a[4 - t];
        c = cu(d, ctx, x, t_u32);
        if (c >= 0 && htcb_is_dword_off(d, ctx, y, t_u32, o)) {
            *k = c;
            *off = y;
            return 1;
        }
    }
    return 0;
}

int htcb_v4u_ptr(HtcbDef d, const void* ctx, uint32_t ptr_type, uint32_t t_u32)
{
    const uint32_t* p = d ? d(ctx, ptr_type) : 0;
    const uint32_t* e;
    if (!p || (p[0] & 0xffffu) != OP_TypePointer || (p[0] >> 16) != 4u || p[2] != SC_Uniform) return 0;
    e = d(ctx, p[3]);
    return e && (e[0] & 0xffffu) == OP_TypeVector && (e[0] >> 16) == 4u && e[2] == t_u32 && e[3] == 4u;
}

uint32_t htcb_count_cb_ac(const uint32_t* blob, uint32_t n, uint32_t cb)
{
    uint32_t at = 0, c = 0;
    while (at < n) {
        const uint32_t wc = blob[at] >> 16;
        if (!wc || wc > n - at) break;
        if ((blob[at] & 0xffffu) == OP_AccessChain && wc == 6u && blob[at + 3] == cb) c++;
        at += wc;
    }
    return c;
}
