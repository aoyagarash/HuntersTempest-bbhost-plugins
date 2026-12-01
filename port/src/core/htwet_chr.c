/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash (parts based on bbhost plugins.cpp, Copyright the bbhost authors, GPL-3.0-or-later) | htwet_chr.c - see htwet_chr.h (bbhost plugins.cpp 456-541 in C, its order and checks). */
#include <string.h>
#include "htwet_chr.h"

typedef struct Rd { HtChrReadFn f; uint32_t n; } Rd;
static int rd(Rd* r, uint64_t a, void* out, size_t n)
{
    if (!a) return 0;
    r->n++;
    return r->f(a, out, n);
}
static uint64_t rp(Rd* r, uint64_t a)
{
    uint64_t v = 0;
    return rd(r, a, &v, 8) ? v : 0;
}

/* bbhost fill_chr: 0 = no row (vtable 0 / unreadable) */
static int fill(Rd* r, uint64_t ins, BbChr* c)
{
    uint64_t vt = 0, modules, data, phys;
    if (!rd(r, ins, &vt, 8) || !vt) return 0;
    memset(c, 0, sizeof *c);
    c->ins = (void*)(uintptr_t)ins;
    (void)rd(r, ins + 0x08, &c->handle, 4);
    c->npc_param = -1;
    modules = rp(r, ins + 0x3b0);
    data = modules ? rp(r, modules + 0x20) : 0;
    phys = modules ? rp(r, modules + 0x68) : 0;
    if (data) {
        uint16_t inl[8], w[16];
        uint64_t len = 0, cap = 0;
        memset(inl, 0, sizeof inl);
        memset(w, 0, sizeof w);
        if (rd(r, data + 0x158, inl, sizeof inl) && rd(r, data + 0x168, &len, 8) && rd(r, data + 0x170, &cap, 8) && len && len <= 16) {
            int ok = 1;
            uint64_t i;
            if (cap <= 7) memcpy(w, inl, sizeof inl);
            else ok = rd(r, rp(r, data + 0x158), w, (size_t)len * 2u);
            if (ok && w[0] == 'c')
                for (i = 1; i < len && w[i] >= '0' && w[i] <= '9'; ++i) c->model = c->model * 10u + (uint32_t)(w[i] - '0');
        }
    }
    if (phys) (void)rd(r, phys + 0x1e0, c->pos, sizeof c->pos);
    return 1;
}

int htchr_list(uint64_t wcm, HtChrReadFn f, BbChr* out, size_t max, size_t* count, uint32_t* reads)
{
    static uint64_t seen[4096]; /* worker thread only */
    size_t nseen = 0, n = 0, i;
    uint64_t main_ins;
    Rd r;
    r.f = f;
    r.n = 0;
    if (count) *count = 0;
    main_ins = wcm ? rp(&r, wcm + 0x60) : 0;
    if (!main_ins) { if (reads) *reads = r.n; return 1; }
    seen[nseen++] = main_ins;
    if (n < max && fill(&r, main_ins, &out[n])) { out[n].is_player = 1; n++; }
    for (i = 0; i < 0x3e && n < max; ++i) {
        const uint64_t set = rp(&r, wcm + 0x850 + i * 8u);
        uint32_t cap = 0, k;
        const uint64_t entries = set ? rp(&r, set + 0x08) : 0;
        if (!entries || !rd(&r, set, &cap, 4) || cap > 4096) continue;
        for (k = 0; k < cap && n < max;) {
            unsigned char chunk[64 * 0x38];
            const uint32_t take = cap - k < 64u ? cap - k : 64u;
            uint32_t j;
            if (!rd(&r, entries + (uint64_t)k * 0x38u, chunk, (size_t)take * 0x38u)) { /* a chunk that cannot be read as one: entry by entry */
                for (j = 0; j < take; j++) memset(chunk + (size_t)j * 0x38u, 0, 8);
                for (j = 0; j < take; j++) (void)rd(&r, entries + (uint64_t)(k + j) * 0x38u, chunk + (size_t)j * 0x38u, 8);
            }
            for (j = 0; j < take && n < max; j++) {
                uint64_t ins;
                size_t s;
                int dup = 0;
                memcpy(&ins, chunk + (size_t)j * 0x38u, 8);
                if (!ins) continue;
                for (s = 0; s < nseen && !dup; s++) dup = seen[s] == ins;
                if (dup) continue;
                if (nseen < sizeof seen / sizeof seen[0]) seen[nseen++] = ins;
                if (fill(&r, ins, &out[n])) { out[n].is_player = 0; n++; }
            }
            k += take;
        }
    }
    if (count) *count = n;
    if (reads) *reads = r.n;
    return 0;
}
