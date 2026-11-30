/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Up to 64 indoor boxes per camera: view test, order and packing.
 */
#include "ht_ib64.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void ht_ib64_view_from_vp(const float vp[16], float widen, HtIb64View* v) {
    double r[4][4]; /* rows of the column-major matrix: r[row][col] */
    const double k = 1.0 + (double)widen;
    int i, j;
    memset(v, 0, sizeof *v);
    if (!vp) return;
    for (i = 0; i < 16; ++i)
        if (!isfinite(vp[i])) return;
    for (i = 0; i < 4; ++i)
        for (j = 0; j < 4; ++j) r[i][j] = (double)vp[j * 4 + i];
    if (fabs(r[3][0]) + fabs(r[3][1]) + fabs(r[3][2]) < 1.0e-6) return; /* no w row: not a projection */
    if (fabs(r[0][0]) + fabs(r[0][1]) + fabs(r[0][2]) < 1.0e-6 || fabs(r[1][0]) + fabs(r[1][1]) + fabs(r[1][2]) < 1.0e-6) return;
    for (j = 0; j < 4; ++j) {
        v->pl[0][j] = (float)(k * r[3][j] + r[0][j]); /* x >= -w */
        v->pl[1][j] = (float)(k * r[3][j] - r[0][j]); /* x <= w */
        v->pl[2][j] = (float)(k * r[3][j] + r[1][j]); /* y >= -w */
        v->pl[3][j] = (float)(k * r[3][j] - r[1][j]); /* y <= w */
        v->pl[4][j] = (float)r[3][j];                 /* w > 0: in front of the eye (no far plane: the range is 100 m) */
    }
    v->valid = 1;
}

int ht_ib64_in_view(const HtIb64View* v, const HtGwIbBox* b, float margin) {
    const double ex0 = b->cos_yaw, ex2 = -(double)b->sin_yaw, ez0 = b->sin_yaw, ez2 = b->cos_yaw; /* the box's local x / z in the world */
    const double hx = (double)b->h[0] + margin, hy = (double)b->h[1] + margin, hz = (double)b->h[2] + margin;
    int i;
    if (!v || !v->valid) return 1;
    for (i = 0; i < 5; ++i) {
        const double p0 = v->pl[i][0], p1 = v->pl[i][1], p2 = v->pl[i][2], p3 = v->pl[i][3];
        const double e = p0 * b->c[0] + p1 * b->c[1] + p2 * b->c[2] + p3;
        const double rr = hx * fabs(p0 * ex0 + p2 * ex2) + hy * fabs(p1) + hz * fabs(p0 * ez0 + p2 * ez2);
        if (e + rr < 0.0) return 0; /* the whole grown box is outside this plane */
    }
    return 1;
}

int ht_ib64_is_auto(const HtGwIbBox* b) { return b->id[0] == 'k' && b->id[1] >= '0' && b->id[1] <= '9'; }

unsigned ht_ib64_low(const HtGwIbBox* b, const float eye[3]) {
    unsigned f = 0;
    if (!ht_ib64_is_auto(b)) return 0;
    if (8.0f * b->h[0] * b->h[1] * b->h[2] < HT_IB64_TINY_M3) f |= 1u;                         /* tiny */
    if (b->c[1] + b->h[1] + HT_GW_IB_SOFT < eye[1] - HT_IB64_UNDER_M) f |= 2u;                 /* deep under the eye */
    return f;
}

typedef struct Ib64Cand { int tier; float d2; int idx; } Ib64Cand;
static int ib64_cand_cmp(const void* a, const void* b) {
    const Ib64Cand* x = (const Ib64Cand*)a;
    const Ib64Cand* y = (const Ib64Cand*)b;
    if (x->tier != y->tier) return x->tier - y->tier;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}
static const HtGwIbSet* g_ib64_sort_set; /* for the record order */
static int ib64_rec_cmp(const void* a, const void* b) {
    const int x = *(const int*)a, y = *(const int*)b;
    const int px = g_ib64_sort_set->box[x].np > 0, py = g_ib64_sort_set->box[y].np > 0;
    if (px != py) return py - px; /* the boxes with planes first */
    return x - y;                 /* then file order */
}

unsigned ht_ib64_pick(const HtGwIbSet* s, const float eye[3], const HtIb64View* view, const unsigned char allowed[HT_GW_IB_NMAPS],
                      float range, unsigned flag, unsigned max_boxes, HtIb64Region* out, HtIb64Pick* info) {
    static Ib64Cand cand[HT_GW_IB_TOTAL];
    const float r2 = range * range;
    const int use_view = view && view->valid;
    unsigned n = 0, k, sent = 0, nph = 0;
    int i;
    HtIb64Pick pk;
    memset(&pk, 0, sizeof pk);
    memset(out, 0, sizeof *out);
    if (max_boxes > HT_IB64_MAX) max_boxes = HT_IB64_MAX;
    for (i = 0; s && i < s->n && n < (unsigned)HT_GW_IB_TOTAL; ++i) {
        const HtGwIbBox* b = &s->box[i];
        float d2;
        int vis, low;
        if (!(b->flags & flag) || !allowed[b->map]) continue;
        d2 = ht_gw_ib_dist2(b, eye);
        if (!(d2 <= r2)) continue;
        vis = ht_ib64_in_view(use_view ? view : NULL, b, HT_IB64_VIEW_MARGIN);
        low = ht_ib64_low(b, eye) != 0u;
        cand[n].tier = (low ? 2 : 0) + (vis ? 0 : 1);
        cand[n].d2 = d2;
        cand[n].idx = i;
        pk.in_view += (unsigned)vis;
        pk.low += (unsigned)low;
        ++n;
    }
    qsort(cand, n, sizeof cand[0], ib64_cand_cmp);
    pk.first_out = -1;
    for (k = 0; k < n; ++k) {
        const HtGwIbBox* b = &s->box[cand[k].idx];
        const unsigned hp = b->np > 0 ? 1u : 0u;
        const unsigned need = HT_IB64_BASE_BYTES * (sent + 1u) + HT_IB64_PLANES_BYTES * (nph + hp);
        if (sent >= max_boxes || need > HT_IB64_BYTES) {
            if (sent >= max_boxes) ++pk.over_max;
            else ++pk.over_pool;
            if (pk.first_out < 0) pk.first_out = cand[k].idx;
            continue;
        }
        pk.order[sent] = cand[k].idx;
        pk.low_sent += (unsigned)(cand[k].tier >= 2);
        pk.view_sent += (unsigned)((cand[k].tier & 1) == 0);
        nph += hp;
        ++sent;
    }
    for (k = sent; k < HT_IB64_MAX; ++k) pk.order[k] = -1;
    memcpy(pk.idx, pk.order, sizeof pk.idx);
    g_ib64_sort_set = s;
    qsort(pk.idx, sent, sizeof pk.idx[0], ib64_rec_cmp); /* the records: the boxes with planes first, each group in file order */
    for (k = 0; k < sent; ++k) {
        const HtGwIbBox* b = &s->box[pk.idx[k]];
        float* w = &out->w[8u * k];
        w[0] = b->c[0];
        w[1] = b->c[1];
        w[2] = b->c[2];
        w[3] = b->cos_yaw;
        w[4] = b->h[0];
        w[5] = b->h[1];
        w[6] = b->h[2];
        w[7] = b->sin_yaw;
        if (k < nph) {
            HtGwIbRec r;
            ht_gw_ib_record(b, &r);
            memcpy(&out->w[8u * sent + 16u * k], r.pl, sizeof r.pl);
        }
    }
    out->count = sent;
    out->layout = HT_IB64_LAYOUT;
    out->flag = flag | (nph << HT_IB64_NPH_SHIFT);
    pk.inrange = n;
    pk.sent = sent;
    pk.planes = nph;
    pk.bytes = HT_IB64_BASE_BYTES * sent + HT_IB64_PLANES_BYTES * nph;
    pk.not_sent = n - sent;
    pk.view_used = use_view;
    if (info) *info = pk;
    return n;
}

unsigned ht_ib64_nph(const HtIb64Region* r) {
    const unsigned n = r->count < HT_IB64_MAX ? r->count : HT_IB64_MAX, p = r->flag >> HT_IB64_NPH_SHIFT;
    return p < n ? p : n;
}

uint32_t ht_ib64_region_bytes(const HtIb64Region* r) {
    const unsigned n = r->count < HT_IB64_MAX ? r->count : HT_IB64_MAX;
    return 16u + HT_IB64_BASE_BYTES * n + HT_IB64_PLANES_BYTES * ht_ib64_nph(r);
}

static float wd(const HtIb64Region* r, unsigned i) { return i < HT_IB64_WORDS ? r->w[i] : 0.0f; }

int ht_ib64_to_rec(const HtIb64Region* r, unsigned j, HtGwIbRec* rec) {
    const unsigned n = r->count < HT_IB64_MAX ? r->count : HT_IB64_MAX;
    unsigned k;
    if (j >= n) return 1;
    memset(rec, 0, sizeof *rec);
    memcpy(rec, &r->w[8u * j], 32);
    for (k = 0; k < 16u; ++k) {
        if (j < ht_ib64_nph(r)) ((float*)rec->pl)[k] = wd(r, 8u * n + 16u * j + k);
        else if (k % 4u == 3u) ((float*)rec->pl)[k] = -1.0f;
    }
    return 0;
}

static float sat(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
static float mx(float a, float b) { return a > b ? a : b; }
static float mn(float a, float b) { return a < b ? a : b; }

float ht_ib64_dry(const HtIb64Region* r, const float p[3]) {
    float ib = 0.0f;
    const unsigned nib = r->count < HT_IB64_MAX ? r->count : HT_IB64_MAX, nph = ht_ib64_nph(r);
    unsigned j;
    int k;
    for (j = 0; j < nib; ++j) {
        const float* a = &r->w[8u * j];
        const float* b = a + 4;
        const float dx = p[0] - a[0], dy = p[1] - a[1], dz = p[2] - a[2];
        const float ua = a[3] * dx, ub = b[3] * dz, va = b[3] * dx, vb = a[3] * dz;
        const float u = ua - ub, v = va + vb;
        const float m1 = mx(fabsf(u) - b[0], fabsf(v) - b[2]);
        const float m2 = mx(m1, fabsf(dy) - b[1]);
        const float m4 = m2 * 4.0f;
        float s = sat(1.0f - m4);
        if (s <= 0.0f) continue;
        if (j < nph) {
            const unsigned q0 = 8u * nib + 16u * j;
            float q[4];
            for (k = 0; k < 4; ++k) {
                const unsigned qi = q0 + 4u * (unsigned)k;
                float d = wd(r, qi) * p[0];
                const float d1 = wd(r, qi + 1u) * p[1], d2 = wd(r, qi + 2u) * p[2];
                float t4;
                d = d + d1;
                d = d + d2;
                d = d - wd(r, qi + 3u);
                t4 = d * 4.0f;
                q[k] = sat(1.0f + t4);
            }
            s = s * mn(mn(q[0], q[1]), mn(q[2], q[3]));
        }
        ib = mx(ib, s);
    }
    return ib;
}
