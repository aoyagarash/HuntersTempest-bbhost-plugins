/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_wb.c - fix5: the wet boxes (ht_gw_wb.h): records, the pick into the free part of the indoor pool, the CPU model of the
 * shader lines and the text edit. C17, no host calls. */
#include "ht_gw_wb.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float wb_with_sign(float v, int neg) { /* |v| with the sign bit set when neg */
    uint32_t u;
    memcpy(&u, &v, 4);
    u = (u & 0x7fffffffu) | (neg ? 0x80000000u : 0u);
    memcpy(&v, &u, 4);
    return v;
}

void ht_gw_wb_record(const HtGwIbBox* b, HtGwIbRec* r) {
    float c = b->cos_yaw, s = b->sin_yaw;
    uint32_t uc;
    memcpy(&uc, &c, 4);
    if (uc & 0x80000000u) { /* cos < 0 (or -0): the yaw + 180 deg is the same box (half sizes symmetric) */
        c = -c;
        s = -s;
    }
    ht_gw_ib_record(b, r);  /* centre, np in the half sizes' sign bits */
    r->cos_yaw = wb_with_sign(c, (b->flags & (HT_GW_WB_FLAG_FLOOR | HT_GW_WB_FLAG_WALLS)) == HT_GW_WB_FLAG_WALLS);
    r->sin_yaw = s;
}

typedef struct WbCand { float d2; int idx; } WbCand;
static int wb_cand_cmp(const void* a, const void* b) {
    const WbCand* x = (const WbCand*)a;
    const WbCand* y = (const WbCand*)b;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}

unsigned ht_gw_wb_pick(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range, unsigned pool_used,
                       HtGwWbPick* out) {
    static WbCand cand[HT_GW_IB_TOTAL];
    const float r2 = range * range;
    unsigned n = 0, take = 0, planes = 0, k, pos;
    int i;
    memset(out, 0, sizeof *out);
    out->first_left = -1;
    for (k = 0; k < (unsigned)HT_GW_WB_SEND; ++k) out->idx[k] = -1;
    if (pool_used > HT_GW_IB_PACK_BYTES) pool_used = HT_GW_IB_PACK_BYTES;
    pool_used = (pool_used + 15u) & ~15u; /* always a multiple of 16 already (32 n + 16 P) */
    out->start = pool_used;
    for (i = 0; s && i < s->n && n < (unsigned)HT_GW_IB_TOTAL; ++i) {
        const HtGwIbBox* b = &s->box[i];
        float d2;
        if (!(b->flags & (HT_GW_WB_FLAG_FLOOR | HT_GW_WB_FLAG_WALLS)) || !allowed[b->map]) continue;
        d2 = ht_gw_ib_dist2(b, at);
        if (!(d2 <= r2)) continue;
        cand[n].d2 = d2;
        cand[n].idx = i;
        ++n;
    }
    qsort(cand, n, sizeof cand[0], wb_cand_cmp);
    for (k = 0; k < n; ++k) {
        const HtGwIbBox* b = &s->box[cand[k].idx];
        const unsigned np = (unsigned)(b->np < 0 ? 0 : (b->np > HT_GW_IB_PLANES ? HT_GW_IB_PLANES : b->np));
        int left = 0;
        if (take >= (unsigned)HT_GW_WB_SEND) {
            ++out->not_cap;
            left = 1;
        } else if (pool_used + HT_GW_IB_REC_BYTES * (take + 1u) + HT_GW_IB_PLANE_BYTES * (planes + np) > HT_GW_IB_PACK_BYTES) {
            ++out->not_pool; /* left out whole; smaller ones after it are still tried */
            left = 1;
        }
        if (left) {
            if (out->first_left < 0) out->first_left = cand[k].idx;
            continue;
        }
        out->idx[take++] = cand[k].idx;
        planes += np;
    }
    for (k = 0; k < take; ++k) {
        HtGwIbRec r;
        const HtGwIbBox* b = &s->box[out->idx[k]];
        ht_gw_wb_record(b, &r);
        memcpy(out->data + HT_GW_IB_REC_BYTES * k, &r, sizeof r);
        if ((b->flags & (HT_GW_WB_FLAG_FLOOR | HT_GW_WB_FLAG_WALLS)) == HT_GW_WB_FLAG_WALLS) ++out->walls_only;
    }
    pos = HT_GW_IB_REC_BYTES * take;
    for (k = 0; k < take; ++k) {
        const HtGwIbBox* b = &s->box[out->idx[k]];
        int j;
        for (j = 0; j < b->np && j < HT_GW_IB_PLANES; ++j) {
            memcpy(out->data + pos, b->pl[j], HT_GW_IB_PLANE_BYTES);
            pos += HT_GW_IB_PLANE_BYTES;
        }
    }
    out->inrange = n;
    out->sent = take;
    out->planes = planes;
    out->bytes = pos;
    out->hdr = take ? (float)(take + 64u * (pool_used / 16u)) : 0.0f;
    return n;
}

static float wsat(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
static float wmx(float a, float b) { return a > b ? a : b; }
static float wmn(float a, float b) { return a < b ? a : b; }

void ht_gw_wb_eval(const unsigned char* pool, float hdr, const float p[3], float* wbw, float* wbf) {
    const unsigned wh = hdr > 0.0f ? (unsigned)hdr : 0u;
    const unsigned nw = (wh & 63u) < 32u ? (wh & 63u) : 32u;
    const unsigned wo = 16u * (wh >> 6u); /* pool offsets (4608 = 0) */
    unsigned wp = wo + HT_GW_IB_REC_BYTES * nw, j, kp;
    float w = 0.0f, f = 0.0f;
    for (j = 0; j < nw; ++j) {
        HtGwIbRec r;
        uint32_t ux, uy, uz, uc;
        unsigned np;
        float s;
        if (wo + HT_GW_IB_REC_BYTES * (j + 1u) > HT_GW_IB_BYTES) break; /* never with the host's bytes */
        memcpy(&r, pool + wo + HT_GW_IB_REC_BYTES * j, sizeof r);
        memcpy(&ux, &r.hx, 4);
        memcpy(&uy, &r.hy, 4);
        memcpy(&uz, &r.hz, 4);
        memcpy(&uc, &r.cos_yaw, 4);
        np = (ux >> 31) | ((uy >> 30) & 2u) | ((uz >> 29) & 4u);
        {
            const float c = fabsf(r.cos_yaw);
            const float dx = p[0] - r.cx, dy = p[1] - r.cy, dz = p[2] - r.cz;
            const float ua = c * dx, ub = r.sin_yaw * dz, va = r.sin_yaw * dx, vb = c * dz;
            const float u = ua - ub, v = va + vb;
            const float m1 = wmx(fabsf(u) - fabsf(r.hx), fabsf(v) - fabsf(r.hz));
            const float m2 = wmx(m1, fabsf(dy) - fabsf(r.hy));
            s = wsat(1.0f - m2 * 4.0f);
        }
        if (s > 0.0f) {
            float ps = 1.0f;
            for (kp = 0; kp < np; ++kp) {
                float c4[4], d, d1, d2;
                if (wp + HT_GW_IB_PLANE_BYTES * (kp + 1u) > HT_GW_IB_PACK_BYTES) break;
                memcpy(c4, pool + wp + HT_GW_IB_PLANE_BYTES * kp, sizeof c4);
                d = c4[0] * p[0];
                d1 = c4[1] * p[1];
                d2 = c4[2] * p[2];
                d = d + d1;
                d = d + d2;
                d = d - c4[3];
                ps = wmn(ps, wsat(1.0f + d * 4.0f));
            }
            w = wmx(w, s * ps);
            if (!(uc & 0x80000000u)) f = wmx(f, s * ps);
        }
        wp += HT_GW_IB_PLANE_BYTES * np;
    }
    *wbw = w;
    *wbf = f;
}

float ht_gw_wb_down(float up) { /* HLSL smoothstep(-0.50, -0.42, up) */
    const float t = wsat((up - -0.50f) / (-0.42f - -0.50f));
    return t * t * (3.0f - 2.0f * t);
}

/* ---- the text edit ---- */

static size_t wb_count(const char* s, const char* pat) {
    size_t c = 0;
    const size_t m = strlen(pat);
    const char* q = s;
    while ((q = strstr(q, pat)) != NULL) {
        ++c;
        q += m;
    }
    return c;
}

/* mode 0: insert `ins` at the start of the line holding `pat`; 1: after that line's '\n'; 2: replace `pat` by `ins` */
static char* wb_put(char* t, const char* pat, int mode, const char* ins, int* ok) {
    const char* at;
    size_t pre, cut, ln, il, tl;
    char* o;
    if (!t || !*ok) return t;
    if (wb_count(t, pat) != 1) {
        *ok = 0;
        return t;
    }
    at = strstr(t, pat);
    tl = strlen(t);
    il = strlen(ins);
    if (mode == 0) {
        while (at > t && at[-1] != '\n') --at;
        pre = (size_t)(at - t);
        cut = 0;
    } else if (mode == 1) {
        const char* e = strchr(at, '\n');
        if (!e) {
            *ok = 0;
            return t;
        }
        pre = (size_t)(e + 1 - t);
        cut = 0;
    } else {
        pre = (size_t)(at - t);
        cut = strlen(pat);
    }
    ln = tl - cut + il;
    o = (char*)malloc(ln + 1u);
    if (!o) {
        *ok = 0;
        return t;
    }
    memcpy(o, t, pre);
    memcpy(o + pre, ins, il);
    memcpy(o + pre + il, t + pre + cut, tl - pre - cut + 1u);
    free(t);
    return o;
}

#define WB_A_PM "    float4 pm = bb_data_float4(4448u);"
#define WB_A_MWL "    float mwl = 0.0f;"
#define WB_A_SC "            if (ib >= 0.5f) sc = lerp(mrt2.rgb * 0.6f, float3(0.05f, 0.80f, 0.20f), 0.5f + 0.35f * ib);"
#define WB_A_M "    float m = mup * (1.0f - dry * (1.0f - sub));"
#define WB_A_WW "ww = saturate(kw.w) * mwl * (1.0f - dry * (1.0f - sub)) * rf;"
#define WB_A_TD "float td = dry * (1.0f - sub);"

static const char kWbLoopHead[] =
    "    float ht_wbf = 0.0f;                                       // fix5 wet boxes (ht_wet_boxes.txt): floors - the flag-1 boxes, 0..1\n"
    "    float ht_wbw = 0.0f;                                       // fix5 wet boxes: walls - every wet box (flags 1 and 8), 0..1\n"
    "    float ht_wmup = mup;                                       // fix5: the floor mask before Surface1 (a wet box undoes its cut)\n";
static const char kWbLoopWalls[] =
    "    float ht_wmwl = mwl;                                       // fix5: the wall mask before Surface1\n";
static const char kWbLoopBody[] =
    "    {\n"
    "        uint ht_wh = (uint)bb_data_float4(4304u).w;            // fix5: 4316 = nw + 64 x (block - 4608) / 16 (0: none sent)\n"
    "        uint ht_wn = min(ht_wh & 63u, 32u);\n"
    "        uint ht_wo = 4608u + 16u * (ht_wh >> 6u);              // in the indoor pool after the dry records: 32-byte records, then their planes\n"
    "        uint ht_wp = ht_wo + 32u * ht_wn;\n"
    "        [loop] for (uint wj = 0u; wj < ht_wn; ++wj) {\n"
    "            float4 wa = bb_data_float4(ht_wo + 32u * wj);      // centre xyz, cos(yaw) >= 0 (its sign bit: flag 8, walls only)\n"
    "            float4 wb4 = bb_data_float4(ht_wo + 32u * wj + 16u);  // half sizes xyz (their sign bits: the plane count), sin(yaw)\n"
    "            uint wnp = (asuint(wb4.x) >> 31u) | ((asuint(wb4.y) >> 30u) & 2u) | ((asuint(wb4.z) >> 29u) & 4u);  // 0..4 cut planes\n"
    "            float3 wd = ht_gw_world - wa.xyz;\n"
    "            float wu = abs(wa.w) * wd.x - wb4.w * wd.z;        // local x, as the HT and indoor boxes\n"
    "            float wv = wb4.w * wd.x + abs(wa.w) * wd.z;        // local z\n"
    "            float ws = saturate(1.0f - max(max(abs(wu) - abs(wb4.x), abs(wv) - abs(wb4.z)), abs(wd.y) - abs(wb4.y)) * 4.0f);  // 1 inside, 0 at 0.25 m outside\n"
    "            if (ws > 0.0f) {\n"
    "                float wps = 1.0f;                              // cut planes n xyz, d: wet where dot(n, p) - d >= 0, 0 at 0.25 m on the other side\n"
    "                [loop] for (uint wk = 0u; wk < wnp; ++wk) {\n"
    "                    float4 wc = bb_data_float4(ht_wp + 16u * wk);\n"
    "                    wps = min(wps, saturate(1.0f + (dot(wc.xyz, ht_gw_world) - wc.w) * 4.0f));\n"
    "                }\n"
    "                ht_wbw = max(ht_wbw, ws * wps);\n"
    "                if (asuint(wa.w) < 2147483648u) ht_wbf = max(ht_wbf, ws * wps);  // flag 8 boxes leave the floors (no indoor puddles)\n"
    "            }\n"
    "            ht_wp += 16u * wnp;                                // the next record's planes\n"
    "        }\n"
    "        float ht_wdn = smoothstep(-0.50f, -0.42f, up);         // never ceilings: faces down past 30 deg (the Down faces angle) keep their dryness\n"
    "        ht_wbf *= ht_wdn;\n"
    "        ht_wbw *= ht_wdn;\n"
    "    }\n";
static const char kWbShelter[] =
    "            if ((up >= 0.80f ? ht_wbf : ht_wbw) >= 0.5f) sc = lerp(mrt2.rgb * 0.6f, float3(0.00f, 0.85f, 0.85f), 0.5f + 0.35f * (up >= 0.80f ? ht_wbf : ht_wbw));  // fix5: teal - a wet box wets (over every other colour)\n";
static const char kWbMWalls[] =
    "    mup = mup + (ht_wmup - mup) * ht_wbf;                      // fix5: a wet box undoes Surface1's cut (floors: flag-1 boxes)\n"
    "    mwl = mwl + (ht_wmwl - mwl) * ht_wbw;                      // fix5: (walls: every wet box)\n"
    "    float m = mup * (1.0f - dry * (1.0f - sub) * (1.0f - ht_wbf));";
static const char kWbMLeaf[] =
    "    mup = mup + (ht_wmup - mup) * ht_wbf;                      // fix5: a wet box undoes Surface1's cut (flag-1 boxes)\n"
    "    float m = mup * (1.0f - dry * (1.0f - sub) * (1.0f - ht_wbf));";
static const char kWbWW[] = "ww = saturate(kw.w) * mwl * (1.0f - dry * (1.0f - sub) * (1.0f - ht_wbw)) * rf;";
static const char kWbTD[] = "float td = dry * (1.0f - sub) * (1.0f - (up >= 0.80f ? ht_wbf : ht_wbw));";

char* ht_gw_wb_text(const char* text, char* why, size_t why_n) {
    size_t walls, n;
    char* t;
    char* head;
    int ok = 1;
    if (why && why_n) why[0] = 0;
    if (!text) return NULL;
    if (strstr(text, "ht_wbf")) {
        if (why && why_n) snprintf(why, why_n, "the text already holds the wet-box lines");
        return NULL;
    }
    walls = wb_count(text, WB_A_MWL);
    if (walls > 1u || wb_count(text, WB_A_PM) != 1u || wb_count(text, WB_A_SC) != 1u || wb_count(text, WB_A_M) != 1u ||
        wb_count(text, WB_A_TD) != 1u || (walls == 1u && wb_count(text, WB_A_WW) != 1u)) {
        if (why && why_n)
            snprintf(why, why_n, "anchors: mwl %u, pm %u, shelter green %u, m %u, td %u, ww %u", (unsigned)walls, (unsigned)wb_count(text, WB_A_PM),
                     (unsigned)wb_count(text, WB_A_SC), (unsigned)wb_count(text, WB_A_M), (unsigned)wb_count(text, WB_A_TD),
                     (unsigned)wb_count(text, WB_A_WW));
        return NULL;
    }
    n = strlen(text);
    t = (char*)malloc(n + 1u);
    if (!t) return NULL;
    memcpy(t, text, n + 1u);
    n = strlen(kWbLoopHead) + (walls ? strlen(kWbLoopWalls) : 0u) + strlen(kWbLoopBody);
    head = (char*)malloc(n + 1u);
    if (!head) {
        free(t);
        return NULL;
    }
    snprintf(head, n + 1u, "%s%s%s", kWbLoopHead, walls ? kWbLoopWalls : "", kWbLoopBody);
    t = wb_put(t, WB_A_PM, 0, head, &ok);
    free(head);
    t = wb_put(t, WB_A_SC, 1, kWbShelter, &ok);
    t = wb_put(t, WB_A_M, 2, walls ? kWbMWalls : kWbMLeaf, &ok);
    if (walls) t = wb_put(t, WB_A_WW, 2, kWbWW, &ok);
    t = wb_put(t, WB_A_TD, 2, kWbTD, &ok);
    if (!ok) {
        free(t);
        if (why && why_n) snprintf(why, why_n, "an edit did not apply");
        return NULL;
    }
    return t;
}
