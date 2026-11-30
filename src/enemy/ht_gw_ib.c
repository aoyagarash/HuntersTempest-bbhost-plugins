/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Indoor dry boxes: file parser, view-based pick and the CPU model of the shader block.
 */
#include "ht_gw_ib.h"

#include <locale.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* const HT_GW_IB_MAPS[HT_GW_IB_NMAPS] = {
    "m21_01_00_00", "m22_00_00_00", "m23_00_00_00", "m24_00_00_00", "m24_01_00_00", "m24_02_00_00", "m26_00_00_00",
    "m27_00_00_00", "m28_00_00_00", "m32_00_00_00", "m33_00_00_00", "m34_00_00_00", "m35_00_00_00", "m36_00_00_00"};

int ht_gw_ib_map_index(const char* map) {
    int i;
    if (!map) return -1;
    for (i = 0; i < HT_GW_IB_NMAPS; ++i)
        if (!strcmp(map, HT_GW_IB_MAPS[i])) return i;
    return -1;
}

static uint32_t crc_more(uint32_t crc, const void* p, size_t n) { /* zlib crc32 continued over more bytes (crc: the value so far, 0 at the start) */
    static uint32_t t[256];
    static int ready;
    const unsigned char* b = (const unsigned char*)p;
    uint32_t c = crc ^ 0xffffffffu;
    size_t i;
    if (!ready) {
        uint32_t k;
        for (k = 0; k < 256u; ++k) {
            uint32_t v = k;
            int j;
            for (j = 0; j < 8; ++j) v = (v & 1u) ? 0xedb88320u ^ (v >> 1) : v >> 1;
            t[k] = v;
        }
        ready = 1;
    }
    for (i = 0; i < n; ++i) c = t[(c ^ b[i]) & 0xffu] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

uint32_t ht_gw_ib_crc32(const void* p, size_t n) { return crc_more(0u, p, n); }

void ht_gw_ib_free(HtGwIbSet* s) {
    if (!s) return;
    free(s->box);
    memset(s, 0, sizeof *s);
}

/* ---- tokens ---- */

#define IB_MAX_TOK 40
typedef struct Toks {
    int n;
    const char* s[IB_MAX_TOK];
    size_t len[IB_MAX_TOK];
} Toks;

static void tokens(const char* a, const char* e, Toks* t) {
    t->n = 0;
    while (a < e) {
        while (a < e && (*a == ' ' || *a == '\t')) ++a;
        if (a >= e) break;
        if (t->n >= IB_MAX_TOK) { t->n = IB_MAX_TOK + 1; return; }
        t->s[t->n] = a;
        while (a < e && *a != ' ' && *a != '\t') ++a;
        t->len[t->n] = (size_t)(a - t->s[t->n]);
        ++t->n;
    }
}

static int tok_is(const Toks* t, int i, const char* w) { return i < t->n && t->len[i] == strlen(w) && !memcmp(t->s[i], w, t->len[i]); }

static int num_syntax(const char* s, size_t n) {
    size_t i = 0, d = 0;
    if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
    while (i < n && s[i] >= '0' && s[i] <= '9') ++i, ++d;
    if (i < n && s[i] == '.') {
        ++i;
        while (i < n && s[i] >= '0' && s[i] <= '9') ++i, ++d;
    }
    if (!d) return 0;
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        size_t e = 0;
        ++i;
        if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
        while (i < n && s[i] >= '0' && s[i] <= '9') ++i, ++e;
        if (!e) return 0;
    }
    return i == n;
}

static double c_strtod(const char* s) {
#ifdef _MSC_VER
    static _locale_t loc;
    static int tried;
    if (!tried) {
        tried = 1;
        loc = _create_locale(LC_NUMERIC, "C");
    }
    if (loc) return _strtod_l(s, NULL, loc);
#endif
    return strtod(s, NULL);
}

/* 0 ok: a finite number in *v; 1 not a number; 2 not finite (too big) */
static int tok_num(const Toks* t, int i, double* v) {
    char b[64];
    if (i >= t->n || t->len[i] >= sizeof b || !num_syntax(t->s[i], t->len[i])) return 1;
    memcpy(b, t->s[i], t->len[i]);
    b[t->len[i]] = 0;
    *v = c_strtod(b);
    if (!isfinite(*v) || fabs(*v) > 1.0e7) return 2; /* 1e7: also the float range, kept far inside */
    return 0;
}

static int tok_uint(const Toks* t, int i, unsigned* v) {
    size_t k;
    unsigned x = 0;
    if (i >= t->n || !t->len[i] || t->len[i] > 6) return 1;
    for (k = 0; k < t->len[i]; ++k) {
        if (t->s[i][k] < '0' || t->s[i][k] > '9') return 1;
        x = x * 10u + (unsigned)(t->s[i][k] - '0');
    }
    *v = x;
    return 0;
}

static int id_ok(const char* s, size_t n) {
    size_t k;
    if (!n || n > 31) return 0;
    for (k = 0; k < n; ++k) {
        const char c = s[k];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return 0;
    }
    return 1;
}

#define IBFAIL(ln, ...)                                          \
    do {                                                         \
        if (bad_line) *bad_line = (ln);                          \
        if (why && why_n) snprintf(why, why_n, __VA_ARGS__);     \
        free(box);                                               \
        return 1;                                                \
    } while (0)

int ht_gw_ib_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n) {
    HtGwIbBox* box = NULL;
    int nbox = 0, cap = 0, line = 0, have_end = 0, per_map[HT_GW_IB_NMAPS], ground = 0;
    unsigned end_count = 0;
    int crc_given = 0;
    uint32_t crc_want = 0, crc = 0;
    int crc_started = 0;
    const char* p = text;
    const char* e = text + n;
    memset(per_map, 0, sizeof per_map);
    if (out) memset(out, 0, sizeof *out);
    if (bad_line) *bad_line = 0;
    if (why && why_n) why[0] = 0;
    if (!text || !out) IBFAIL(0, "no text");
    if (n > HT_GW_IB_MAX_FILE) IBFAIL(0, "the file is over %u bytes", HT_GW_IB_MAX_FILE);
    if (n >= 3 && (unsigned char)p[0] == 0xefu && (unsigned char)p[1] == 0xbbu && (unsigned char)p[2] == 0xbfu) p += 3;
    while (p < e || line == 0) {
        const char* a = p;
        const char* le;
        const char* ce;
        const char* semi;
        Toks t;
        le = (const char*)memchr(p, '\n', (size_t)(e - p));
        if (!le) le = e;
        p = le < e ? le + 1 : e;
        ce = le;
        if (ce > a && ce[-1] == '\r') --ce;
        ++line;
        if (memchr(a, 0, (size_t)(ce - a))) IBFAIL(line, "a NUL byte in the line");
        if (have_end) { /* after the end line: empty lines only */
            const char* q = a;
            while (q < ce && (*q == ' ' || *q == '\t')) ++q;
            if (q < ce) IBFAIL(line, "text after the end line");
            if (p >= e) break;
            continue;
        }
        tokens(a, ce, &t);
        if (line == 1) {
            if (!(t.n == 2 && tok_is(&t, 0, "HTIB"))) IBFAIL(1, "line 1 is not \"HTIB 1\"");
            if (!tok_is(&t, 1, "1")) IBFAIL(1, "version %.*s (this build reads version 1 only)", (int)(t.len[1] < 16 ? t.len[1] : 16), t.s[1]);
        }
        if (line > 1 && t.n > 0 && tok_is(&t, 0, "end")) {
            unsigned v = 0;
            if (t.n != 4 || !tok_is(&t, 2, "crc32")) IBFAIL(line, "the end line is not \"end <count> crc32 <8 hex | ->\"");
            if (tok_uint(&t, 1, &v)) IBFAIL(line, "the end count is not a whole number");
            end_count = v;
            if (tok_is(&t, 3, "-")) {
                crc_given = 0;
            } else {
                size_t k;
                uint32_t x = 0;
                if (t.len[3] != 8) IBFAIL(line, "crc32 is not 8 hex digits or -");
                for (k = 0; k < 8; ++k) {
                    const char c = t.s[3][k];
                    const unsigned d = (c >= '0' && c <= '9') ? (unsigned)(c - '0') : (c >= 'a' && c <= 'f') ? (unsigned)(c - 'a' + 10) :
                                       (c >= 'A' && c <= 'F') ? (unsigned)(c - 'A' + 10) : 16u;
                    if (d > 15u) IBFAIL(line, "crc32 is not 8 hex digits or -");
                    x = (x << 4) | d;
                }
                crc_given = 1;
                crc_want = x;
            }
            have_end = line;
            if (p >= e) break;
            continue;
        }
        crc = crc_more(crc_started ? crc : 0u, a, (size_t)(ce - a));
        crc_started = 1;
        crc = crc_more(crc, "\n", 1);
        if (line == 1) {
            if (p >= e) break;
            continue;
        }
        if (t.n == 0 || t.s[0][0] == '#') {
            if (p >= e) break;
            continue;
        }
        if (!tok_is(&t, 0, "box")) IBFAIL(line, "not a box, end, comment or empty line");
        semi = (const char*)memchr(a, ';', (size_t)(ce - a));
        tokens(a, semi ? semi : ce, &t);
        if (t.n > IB_MAX_TOK) IBFAIL(line, "too many values");
        {
            HtGwIbBox b;
            double v[7], pv[4];
            unsigned fl = 0, np = 0;
            int k, j, r, map;
            char mname[16];
            memset(&b, 0, sizeof b);
            if (t.n < 12) IBFAIL(line, "a box line needs 12 values before the planes (has %d)", t.n);
            if (!id_ok(t.s[1], t.len[1])) IBFAIL(line, "the id is not 1-31 of A-Z a-z 0-9 _ - .");
            memcpy(b.id, t.s[1], t.len[1]);
            b.id[t.len[1]] = 0;
            if (t.len[2] >= sizeof mname) IBFAIL(line, "map %.*s is not known", (int)(t.len[2] < 20 ? t.len[2] : 20), t.s[2]);
            memcpy(mname, t.s[2], t.len[2]);
            mname[t.len[2]] = 0;
            map = ht_gw_ib_map_index(mname);
            if (map < 0) IBFAIL(line, "map %s is not known", mname);
            for (k = 0; k < 7; ++k) {
                r = tok_num(&t, 3 + k, &v[k]);
                if (r == 1) IBFAIL(line, "value %d (%.*s) is not a number", 4 + k, (int)(t.len[3 + k] < 20 ? t.len[3 + k] : 20), t.s[3 + k]);
                if (r == 2) IBFAIL(line, "value %d is not finite", 4 + k);
            }
            if (tok_uint(&t, 10, &fl) || fl > 3u) IBFAIL(line, "flags is not 0, 1, 2 or 3");
            if (tok_uint(&t, 11, &np) || np > 4u) IBFAIL(line, "np is not 0..4");
            if (t.n != 12 + 4 * (int)np) IBFAIL(line, "%u plane(s) need %d values, the line has %d", np, 12 + 4 * (int)np, t.n);
            for (k = 0; k < 3; ++k)
                if (!(v[3 + k] >= 0.1 && v[3 + k] <= 200.0)) IBFAIL(line, "half size %c %g is not 0.1..200", "xyz"[k], v[3 + k]);
            if (!(fabs(v[6]) <= 360.0)) IBFAIL(line, "yaw %g is not -360..360", v[6]);
            for (j = 0; j < (int)np; ++j) {
                double L;
                for (k = 0; k < 4; ++k) {
                    r = tok_num(&t, 12 + 4 * j + k, &pv[k]);
                    if (r == 1) IBFAIL(line, "plane %d value %d is not a number", j + 1, k + 1);
                    if (r == 2) IBFAIL(line, "plane %d value %d is not finite", j + 1, k + 1);
                }
                L = sqrt(pv[0] * pv[0] + pv[1] * pv[1] + pv[2] * pv[2]);
                if (!(fabs(L - 1.0) <= 1.0e-3)) IBFAIL(line, "plane %d: |n| = %.6f, not 1", j + 1, L);
                for (k = 0; k < 4; ++k) b.pl[j][k] = (float)pv[k];
            }
            for (; j < HT_GW_IB_PLANES; ++j) b.pl[j][3] = -1.0f; /* unused: (0, 0, 0, -1) */
            for (k = 0; k < nbox; ++k)
                if (!strcmp(box[k].id, b.id)) IBFAIL(line, "id %s is used twice (line %d)", b.id, box[k].line);
            if (per_map[map] >= HT_GW_IB_PER_MAP) IBFAIL(line, "more than %d boxes for %s", HT_GW_IB_PER_MAP, mname);
            if (nbox >= HT_GW_IB_TOTAL) IBFAIL(line, "more than %d boxes", HT_GW_IB_TOTAL);
            b.map = map;
            for (k = 0; k < 3; ++k) {
                b.c[k] = (float)v[k];
                b.h[k] = (float)v[3 + k];
            }
            b.yaw = (float)v[6];
            b.cos_yaw = (float)cos(v[6] * 3.14159265358979323846 / 180.0);
            b.sin_yaw = (float)sin(v[6] * 3.14159265358979323846 / 180.0);
            b.flags = fl;
            b.np = (int)np;
            b.line = line;
            if (nbox == cap) {
                const int nc = cap ? cap * 2 : 64;
                HtGwIbBox* nb = (HtGwIbBox*)realloc(box, (size_t)nc * sizeof *box);
                if (!nb) IBFAIL(line, "out of memory");
                box = nb;
                cap = nc;
            }
            box[nbox++] = b;
            ++per_map[map];
            if (fl & 1u) ++ground;
        }
        if (p >= e) break;
    }
    if (!have_end) IBFAIL(line, "no end line");
    if ((int)end_count != nbox) IBFAIL(have_end, "the end line says %u boxes, the file has %d", end_count, nbox);
    if (crc_given && crc != crc_want) IBFAIL(have_end, "crc32 %08x, the text gives %08x", crc_want, crc);
    out->box = box;
    out->n = nbox;
    memcpy(out->per_map, per_map, sizeof per_map);
    out->crc = crc;
    out->crc_given = crc_given;
    out->ground = ground;
    return 0;
}

void ht_gw_ib_record(const HtGwIbBox* b, HtGwIbRec* r) {
    int j;
    memset(r, 0, sizeof *r);
    r->cx = b->c[0];
    r->cy = b->c[1];
    r->cz = b->c[2];
    r->cos_yaw = b->cos_yaw;
    r->hx = b->h[0];
    r->hy = b->h[1];
    r->hz = b->h[2];
    r->sin_yaw = b->sin_yaw;
    for (j = 0; j < HT_GW_IB_PLANES; ++j) {
        if (j < b->np) {
            r->pl[j][0] = b->pl[j][0];
            r->pl[j][1] = b->pl[j][1];
            r->pl[j][2] = b->pl[j][2];
            r->pl[j][3] = b->pl[j][3];
        } else {
            r->pl[j][3] = -1.0f;
        }
    }
}

float ht_gw_ib_dist2(const HtGwIbBox* b, const float p[3]) {
    const float dx = p[0] - b->c[0], dy = p[1] - b->c[1], dz = p[2] - b->c[2];
    const float u = b->cos_yaw * dx - b->sin_yaw * dz, v = b->sin_yaw * dx + b->cos_yaw * dz;
    const float eu = fmaxf(fabsf(u) - b->h[0], 0.0f), ey = fmaxf(fabsf(dy) - b->h[1], 0.0f), ev = fmaxf(fabsf(v) - b->h[2], 0.0f);
    return eu * eu + ey * ey + ev * ev;
}

typedef struct IbCand { float d2; int idx; } IbCand;
static int ib_cand_cmp(const void* a, const void* b) {
    const IbCand* x = (const IbCand*)a;
    const IbCand* y = (const IbCand*)b;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}

unsigned ht_gw_ib_pick(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range,
                       HtGwIbRec rec[HT_GW_IB_SEND], int idx[HT_GW_IB_SEND], unsigned* sent) {
    static IbCand cand[HT_GW_IB_TOTAL];
    const float r2 = range * range;
    unsigned n = 0, take, k;
    int i;
    for (i = 0; s && i < s->n; ++i) {
        const HtGwIbBox* b = &s->box[i];
        float d2;
        if (!(b->flags & 1u) || !allowed[b->map]) continue;
        d2 = ht_gw_ib_dist2(b, at);
        if (d2 <= r2) {
            cand[n].d2 = d2;
            cand[n].idx = i;
            ++n;
        }
    }
    qsort(cand, n, sizeof cand[0], ib_cand_cmp);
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

static float sat(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
static float mx(float a, float b) { return a > b ? a : b; }
static float mn(float a, float b) { return a < b ? a : b; }

/* the HTGW-WET-13 block, in its order (every product and sum a float32 step) */
float ht_gw_ib_dry(const HtGwIbRec* rec, unsigned n, const float p[3]) {
    float ib = 0.0f;
    unsigned j;
    int k;
    if (n > (unsigned)HT_GW_IB_SEND) n = (unsigned)HT_GW_IB_SEND;
    for (j = 0; j < n; ++j) {
        const HtGwIbRec* r = &rec[j];
        const float dx = p[0] - r->cx, dy = p[1] - r->cy, dz = p[2] - r->cz;
        const float ua = r->cos_yaw * dx, ub = r->sin_yaw * dz, va = r->sin_yaw * dx, vb = r->cos_yaw * dz;
        const float u = ua - ub, v = va + vb;
        const float m1 = mx(fabsf(u) - r->hx, fabsf(v) - r->hz);
        const float m2 = mx(m1, fabsf(dy) - r->hy);
        const float m4 = m2 * 4.0f;
        float s = sat(1.0f - m4), ps;
        float q[HT_GW_IB_PLANES];
        if (s <= 0.0f) continue;
        for (k = 0; k < HT_GW_IB_PLANES; ++k) {
            float d = r->pl[k][0] * p[0];
            const float d1 = r->pl[k][1] * p[1], d2 = r->pl[k][2] * p[2];
            float t4;
            d = d + d1;
            d = d + d2;
            d = d - r->pl[k][3];
            t4 = d * 4.0f;
            q[k] = sat(1.0f + t4);
        }
        ps = mn(mn(q[0], q[1]), mn(q[2], q[3]));
        ib = mx(ib, s * ps);
    }
    return ib;
}
