/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Indoor dry boxes for enemies: pick and index handling.
 */
#include "ht_ew_ib.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct EwIbCand { float d2; int idx; } EwIbCand;
static int ew_ib_cand_cmp(const void* a, const void* b) {
    const EwIbCand* x = (const EwIbCand*)a;
    const EwIbCand* y = (const EwIbCand*)b;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}

unsigned ht_ew_ib_pick(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range, unsigned flag,
                       HtGwIbRec rec[HT_GW_IB_SEND], int idx[HT_GW_IB_SEND], unsigned* sent) {
    static EwIbCand cand[HT_GW_IB_TOTAL];
    const float r2 = range * range;
    unsigned n = 0, take, k;
    int i;
    for (i = 0; s && i < s->n; ++i) {
        const HtGwIbBox* b = &s->box[i];
        float d2;
        if (!(b->flags & flag) || !allowed[b->map]) continue;
        d2 = ht_gw_ib_dist2(b, at);
        if (d2 <= r2) {
            cand[n].d2 = d2;
            cand[n].idx = i;
            ++n;
        }
    }
    qsort(cand, n, sizeof cand[0], ew_ib_cand_cmp);
    take = n < (unsigned)HT_GW_IB_SEND ? n : (unsigned)HT_GW_IB_SEND;
    for (k = 0; k < take; ++k) {
        ht_gw_ib_record(&s->box[cand[k].idx], &rec[k]);
        if (idx) idx[k] = cand[k].idx;
    }
    for (; k < (unsigned)HT_GW_IB_SEND; ++k) {
        memset(&rec[k], 0, sizeof rec[k]);
        if (idx) idx[k] = -1;
    }
    *sent = take;
    return n;
}

int ht_ew_ib_with_flag(const HtGwIbSet* s, unsigned flag) {
    int i, c = 0;
    for (i = 0; s && i < s->n; ++i)
        if (s->box[i].flags & flag) ++c;
    return c;
}

/* one fgets-sized piece (at most 511 bytes, with its '\n') of sh_read_index */
static void index_line(char* line, HtEwIbIdx* idx, int* nidx) {
    HtEwIbIdx* x = &idx[*nidx];
    char* tok;
    char* ctx = NULL;
    char file[48];
    int col = 0;
    memset(x, 0, sizeof *x);
    file[0] = 0;
    for (tok = strtok_s(line, " \t\r\n", &ctx); tok; tok = strtok_s(NULL, " \t\r\n", &ctx), ++col) {
        if (col == 0) snprintf(x->map, sizeof x->map, "%s", tok);
        else if (col == 1) snprintf(file, sizeof file, "%s", tok);
        else if (!strncmp(tok, "neighbours=", 11)) {
            char* nctx = NULL;
            char* n;
            for (n = strtok_s(tok + 11, ",", &nctx); n && x->nnb < HT_EW_IB_MAXNB; n = strtok_s(NULL, ",", &nctx))
                if (strcmp(n, "-") != 0) snprintf(x->nb[x->nnb++], 16, "%s", n);
        }
    }
    if (x->map[0] == 'm' && file[0] && !strchr(file, '\\') && !strchr(file, '/') && !strstr(file, "..")) ++*nidx;
}

int ht_ew_ib_index_parse(const char* text, size_t n, HtEwIbIdx idx[HT_EW_IB_MAXIDX]) {
    size_t at = 0;
    int nidx = 0;
    while (at < n && nidx < HT_EW_IB_MAXIDX) {
        char line[512];
        size_t k = 0;
        while (at < n && k < sizeof line - 1) { /* as fgets: up to 511 bytes, the '\n' included */
            const char c = text[at++];
            line[k++] = c;
            if (c == '\n') break;
        }
        line[k] = 0; /* a NUL inside ends the piece early, as in fgets' buffer */
        index_line(line, idx, &nidx);
    }
    return nidx;
}

void ht_ew_ib_mapname(uint32_t block, char out[16]) {
    snprintf(out, 16, "m%02u_%02u_00_00", (unsigned)((block >> 24) & 0xffu), (unsigned)((block >> 16) & 0xffu));
}

int ht_ew_ib_allowed(uint32_t block, const HtEwIbIdx* idx, int nidx, unsigned char allowed[HT_GW_IB_NMAPS]) {
    char m[16];
    const HtEwIbIdx* x = NULL;
    int i, mi, nal;
    memset(allowed, 0, HT_GW_IB_NMAPS);
    ht_ew_ib_mapname(block, m);
    mi = ht_gw_ib_map_index(m);
    if (mi < 0) return 0;
    allowed[mi] = 1;
    nal = 1;
    for (i = 0; idx && i < nidx; ++i)
        if (!strcmp(idx[i].map, m)) {
            x = &idx[i];
            break;
        }
    for (i = 0; x && i < x->nnb; ++i) {
        const int ni = ht_gw_ib_map_index(x->nb[i]);
        if (ni >= 0 && !allowed[ni]) {
            allowed[ni] = 1;
            ++nal;
        }
    }
    return nal;
}
