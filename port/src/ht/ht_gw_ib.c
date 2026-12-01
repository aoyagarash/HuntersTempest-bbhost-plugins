/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_ib.c - 0.5.7: the indoor dry boxes (ht_gw_ib.h); 0.5.8.5: 64 boxes in 32-byte records + a plane pool, the pick by view. C17, no host calls. */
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

/* a plain decimal number: [+-] digits [. digits] [e [+-] digits], at least one digit before the exponent; no inf / nan / hex */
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

/* fix5: one grammar for two files. wet 0: the dry file (HTIB 1; flags 0..3; 256 a map; ground = flag 1) exactly as fix4;
 * wet 1: the wet file (HTWB 1; flags 0, 1, 2, 3, 8, 10; no map cap; ground = flag 1 or 8). Both: 1024 boxes at most. */
static int ib_parse_kind(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n, int wet) {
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
            if (!(t.n == 2 && tok_is(&t, 0, wet ? "HTWB" : "HTIB"))) IBFAIL(1, wet ? "line 1 is not \"HTWB 1\"" : "line 1 is not \"HTIB 1\"");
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
        /* the CRC covers this line (line 1 up to the line before "end"), ended by one LF */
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
            if (!wet && (tok_uint(&t, 10, &fl) || fl > 3u)) IBFAIL(line, "flags is not 0, 1, 2 or 3");
            if (wet && (tok_uint(&t, 10, &fl) || !(fl <= 3u || fl == 8u || fl == 10u))) IBFAIL(line, "flags is not 0, 1, 2, 3, 8 or 10");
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
            if (!wet && per_map[map] >= HT_GW_IB_PER_MAP) IBFAIL(line, "more than %d boxes for %s", HT_GW_IB_PER_MAP, mname);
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
            if (fl & (wet ? 9u : 1u)) ++ground;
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

int ht_gw_ib_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n) {
    return ib_parse_kind(text, n, out, bad_line, why, why_n, 0);
}

int ht_gw_wb_parse(const char* text, size_t n, HtGwIbSet* out, int* bad_line, char* why, size_t why_n) { /* fix5 (ht_gw_wb.h) */
    return ib_parse_kind(text, n, out, bad_line, why, why_n, 1);
}

/* ---- 0.5.8.5: the 32-byte records, the plane pool, the pick by view ---- */

static float with_sign(float v, int neg) { /* |v| with the sign bit set when neg */
    uint32_t u;
    memcpy(&u, &v, 4);
    u = (u & 0x7fffffffu) | (neg ? 0x80000000u : 0u);
    memcpy(&v, &u, 4);
    return v;
}

void ht_gw_ib_record(const HtGwIbBox* b, HtGwIbRec* r) {
    const int np = b->np < 0 ? 0 : (b->np > HT_GW_IB_PLANES ? HT_GW_IB_PLANES : b->np);
    memset(r, 0, sizeof *r);
    r->cx = b->c[0];
    r->cy = b->c[1];
    r->cz = b->c[2];
    r->cos_yaw = b->cos_yaw;
    r->hx = with_sign(b->h[0], np & 1);
    r->hy = with_sign(b->h[1], np & 2);
    r->hz = with_sign(b->h[2], np & 4);
    r->sin_yaw = b->sin_yaw;
}

float ht_gw_ib_dist2(const HtGwIbBox* b, const float p[3]) {
    const float dx = p[0] - b->c[0], dy = p[1] - b->c[1], dz = p[2] - b->c[2];
    const float u = b->cos_yaw * dx - b->sin_yaw * dz, v = b->sin_yaw * dx + b->cos_yaw * dz;
    const float eu = fmaxf(fabsf(u) - b->h[0], 0.0f), ey = fmaxf(fabsf(dy) - b->h[1], 0.0f), ev = fmaxf(fabsf(v) - b->h[2], 0.0f);
    return eu * eu + ey * ey + ev * ev;
}

/* m is column-major (m[column * 4 + row]); clip = m (x, y, z, 1); row r = (m[r], m[4 + r], m[8 + r], m[12 + r]) */
static void vp_row(const float m[16], int r, double o[4]) {
    o[0] = m[r];
    o[1] = m[4 + r];
    o[2] = m[8 + r];
    o[3] = m[12 + r];
}

int ht_gw_ib_vp_ok(const float vp[16]) {
    double w[4], x[4], y[4];
    int i;
    if (!vp) return 0;
    for (i = 0; i < 16; ++i)
        if (!isfinite(vp[i])) return 0;
    vp_row(vp, 3, w);
    vp_row(vp, 0, x);
    vp_row(vp, 1, y);
    if (fabs(w[0]) + fabs(w[1]) + fabs(w[2]) < 1.0e-6) return 0; /* no w row: not a projection */
    if (fabs(x[0]) + fabs(x[1]) + fabs(x[2]) < 1.0e-6 || fabs(y[0]) + fabs(y[1]) + fabs(y[2]) < 1.0e-6) return 0;
    return 1;
}

int ht_gw_ib_in_view(const HtGwIbBox* b, const float vp[16]) {
    double w[4], x[4], y[4], pl[5][4];
    const double ex0 = b->cos_yaw, ex2 = -(double)b->sin_yaw, ez0 = b->sin_yaw, ez2 = b->cos_yaw; /* the box's local x / z in the world */
    const double hx = (double)b->h[0] + HT_GW_IB_SOFT, hy = (double)b->h[1] + HT_GW_IB_SOFT, hz = (double)b->h[2] + HT_GW_IB_SOFT;
    int i, k;
    vp_row(vp, 3, w);
    vp_row(vp, 0, x);
    vp_row(vp, 1, y);
    for (k = 0; k < 4; ++k) {
        pl[0][k] = w[k] + x[k]; /* x >= -w */
        pl[1][k] = w[k] - x[k]; /* x <= w */
        pl[2][k] = w[k] + y[k]; /* y >= -w */
        pl[3][k] = w[k] - y[k]; /* y <= w */
        pl[4][k] = w[k];        /* w > 0: in front of the eye (either depth direction; no far plane: the range is 100 m) */
    }
    for (i = 0; i < 5; ++i) {
        const double* p = pl[i];
        const double e = p[0] * b->c[0] + p[1] * b->c[1] + p[2] * b->c[2] + p[3];
        const double r = hx * fabs(p[0] * ex0 + p[2] * ex2) + hy * fabs(p[1]) + hz * fabs(p[0] * ez0 + p[2] * ez2);
        if (e + r < 0.0) return 0; /* the whole grown box is outside this plane */
    }
    return 1;
}

int ht_gw_ib_is_auto(const HtGwIbBox* b) { return b->id[0] == 'k' && b->id[1] >= '0' && b->id[1] <= '9'; }

int ht_gw_ib_minor(const HtGwIbBox* b, const float at[3]) {
    if (!ht_gw_ib_is_auto(b)) return 0;
    if (8.0f * b->h[0] * b->h[1] * b->h[2] < HT_GW_IB_TINY_M3) return 1;            /* tiny */
    return b->c[1] + b->h[1] + HT_GW_IB_SOFT < at[1] - HT_GW_IB_DEEP_M ? 1 : 0;      /* deep under the eye */
}

typedef struct IbCand { unsigned tier; float d2; int idx; } IbCand;
static int ib_cand_cmp(const void* a, const void* b) {
    const IbCand* x = (const IbCand*)a;
    const IbCand* y = (const IbCand*)b;
    if (x->tier != y->tier) return x->tier < y->tier ? -1 : 1;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}

unsigned ht_gw_ib_pick(const HtGwIbSet* s, const float at[3], const float* vp, const unsigned char allowed[HT_GW_IB_NMAPS], float range,
                       HtGwIbPick* out) {
    static IbCand cand[HT_GW_IB_TOTAL];
    const float r2 = range * range;
    const int view = vp && ht_gw_ib_vp_ok(vp);
    unsigned n = 0, take = 0, planes = 0, k, pos;
    int i;
    memset(out, 0, sizeof *out);
    out->first_left = -1;
    out->have_view = view;
    for (k = 0; k < (unsigned)HT_GW_IB_SEND; ++k) out->idx[k] = -1;
    for (i = 0; s && i < s->n && n < (unsigned)HT_GW_IB_TOTAL; ++i) {
        const HtGwIbBox* b = &s->box[i];
        float d2;
        int inv, mi;
        if (!(b->flags & 1u) || !allowed[b->map]) continue;
        d2 = ht_gw_ib_dist2(b, at);
        if (!(d2 <= r2)) continue;
        inv = view ? ht_gw_ib_in_view(b, vp) : 1;
        mi = ht_gw_ib_minor(b, at);
        cand[n].tier = (mi ? 2u : 0u) + (inv ? 0u : 1u); /* 0 in view, 1 not in view, 2 minor in view, 3 minor not in view */
        cand[n].d2 = d2;
        cand[n].idx = i;
        if (view && inv) ++out->in_view;
        if (mi) ++out->minor;
        ++n;
    }
    qsort(cand, n, sizeof cand[0], ib_cand_cmp);
    for (k = 0; k < n; ++k) {
        const HtGwIbBox* b = &s->box[cand[k].idx];
        const unsigned np = (unsigned)(b->np < 0 ? 0 : b->np);
        int left = 0;
        if (take >= (unsigned)HT_GW_IB_SEND) {
            ++out->not_cap;
            left = 1;
        } else if (HT_GW_IB_REC_BYTES * (take + 1u) + HT_GW_IB_PLANE_BYTES * (planes + np) > HT_GW_IB_PACK_BYTES) {
            ++out->not_pool; /* this box's planes do not fit: left out whole; smaller ones after it are still tried */
            left = 1;
        }
        if (left) {
            if (out->first_left < 0) {
                out->first_left = cand[k].idx;
                out->first_left_tier = (unsigned char)cand[k].tier;
            }
            continue;
        }
        out->idx[take] = cand[k].idx;
        out->tier[take] = (unsigned char)cand[k].tier;
        if (view && !(cand[k].tier & 1u)) ++out->sent_in_view;
        if (cand[k].tier & 2u) ++out->sent_minor;
        ++take;
        planes += np;
    }
    for (k = 0; k < take; ++k) {
        HtGwIbRec r;
        ht_gw_ib_record(&s->box[out->idx[k]], &r);
        memcpy(out->data + HT_GW_IB_REC_BYTES * k, &r, sizeof r);
    }
    pos = HT_GW_IB_REC_BYTES * take;
    for (k = 0; k < take; ++k) {
        const HtGwIbBox* b = &s->box[out->idx[k]];
        int j;
        out->data[HT_GW_IB_PACK_BYTES + k] = (unsigned char)((pos - HT_GW_IB_REC_BYTES * take) / HT_GW_IB_PLANE_BYTES); /* its first plane */
        for (j = 0; j < b->np && j < HT_GW_IB_PLANES; ++j) {
            memcpy(out->data + pos, b->pl[j], HT_GW_IB_PLANE_BYTES);
            pos += HT_GW_IB_PLANE_BYTES;
        }
    }
    out->inrange = n;
    out->sent = take;
    out->planes = planes;
    out->pack = pos;
    out->bytes = take ? HT_GW_IB_BYTES : 0u;
    return n;
}

static float sat(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }
static float mx(float a, float b) { return a > b ? a : b; }
static float mn(float a, float b) { return a < b ? a : b; }

/* the HTGW-WET-16 block, in its order (every product and sum a float32 step; 0.5.7's for each record) */
float ht_gw_ib_dry(const unsigned char* data, unsigned n, const float p[3]) {
    float ib = 0.0f;
    unsigned j, po, kp;
    if (n > (unsigned)HT_GW_IB_SEND) n = (unsigned)HT_GW_IB_SEND;
    po = HT_GW_IB_REC_BYTES * n;
    for (j = 0; j < n; ++j) {
        HtGwIbRec r;
        uint32_t ux, uy, uz;
        unsigned np, pp;
        float s, ps;
        memcpy(&r, data + HT_GW_IB_REC_BYTES * j, sizeof r);
        memcpy(&ux, &r.hx, 4);
        memcpy(&uy, &r.hy, 4);
        memcpy(&uz, &r.hz, 4);
        {
            const float dx = p[0] - r.cx, dy = p[1] - r.cy, dz = p[2] - r.cz;
            const float ua = r.cos_yaw * dx, ub = r.sin_yaw * dz, va = r.sin_yaw * dx, vb = r.cos_yaw * dz;
            const float u = ua - ub, v = va + vb;
            const float m1 = mx(fabsf(u) - fabsf(r.hx), fabsf(v) - fabsf(r.hz));
            const float m2 = mx(m1, fabsf(dy) - fabsf(r.hy));
            const float m4 = m2 * 4.0f;
            s = sat(1.0f - m4);
        }
        if (s <= 0.0f) continue;
        np = (ux >> 31) | ((uy >> 30) & 2u) | ((uz >> 29) & 4u);
        pp = po + HT_GW_IB_PLANE_BYTES * data[HT_GW_IB_PACK_BYTES + j]; /* the table byte at 7616 + j */
        ps = 1.0f;
        for (kp = 0; kp < np; ++kp) {
            float c[4], d, d1, d2, t4;
            if (pp + HT_GW_IB_PLANE_BYTES * (kp + 1u) > HT_GW_IB_PACK_BYTES) break; /* never with the host's bytes */
            memcpy(c, data + pp + HT_GW_IB_PLANE_BYTES * kp, sizeof c);
            d = c[0] * p[0];
            d1 = c[1] * p[1];
            d2 = c[2] * p[2];
            d = d + d1;
            d = d + d2;
            d = d - c[3];
            t4 = d * 4.0f;
            ps = mn(ps, sat(1.0f + t4));
        }
        ib = mx(ib, s * ps);
    }
    return ib;
}

float ht_gw_ib_dry_box(const HtGwIbBox* b, const float p[3]) {
    static unsigned char d[HT_GW_IB_BYTES];
    HtGwIbRec r;
    int j;
    memset(d, 0, sizeof d);
    ht_gw_ib_record(b, &r);
    memcpy(d, &r, sizeof r);
    for (j = 0; j < b->np && j < HT_GW_IB_PLANES; ++j) memcpy(d + HT_GW_IB_REC_BYTES + HT_GW_IB_PLANE_BYTES * j, b->pl[j], HT_GW_IB_PLANE_BYTES);
    return ht_gw_ib_dry(d, 1u, p);
}
