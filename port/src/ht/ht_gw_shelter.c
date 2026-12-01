/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_shelter.c - ht_ground_wet_debug 0.5.8.2: the .htws v2 / v3 reader and the shelter window (ht_gw_shelter.h). C17.
 * 0.5.8.2: fill_cell also says which records a kept slot was merged from (D4); ht_gw_sh_build4 lists the merged slots whose
 * records differ in open30 in the height-record table of the open30 block and puts the sky bits into the 16 m tile map (the
 * window bytes and every other slot value as 0.5.8.1).
 * 0.5.8.2 fix (the v0582 check's stairs overflow): the table has 81 buckets (49 at 64752, 32 at 7680); an entry goes into one of
 * its two buckets (h1, h2), other entries moved along the shortest move path when both are full (ent_put); a slot that does not
 * fit is taken out whole. The slots are kept and listed nearest first (the 2048 nearest candidates when there are more).
 * 0.5.8: v3 = v2 + open30 per record (u8, after the far records) and three header fields (FORMAT_V3_JA.md); the window bytes
 * are 0.5.6's for the same records (ht_gw_sh_build = ht_gw_sh_build3 without the open30 block).
 * The window is the numpy runtime copy's (WetShelter_Design_20261121\allmaps\tools\shelter3.py Shelter._runtime_level with
 * an eye) on the records after STUDY D4's merge (WetShelter_Plugin_Study_20261122\tools\win3.py merge_dry): integer
 * arithmetic in 1/32 m where the numpy copy's float32 values are exact multiples of 1/32 m, doubles where it uses float64.
 * Neighbour files fill the cells whose tile is empty (or outside) in the map's own file (STUDY 3.3 step 1). */
#include "ht_gw_shelter.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t g_crc_tab[256];
static int g_crc_ready;

uint32_t ht_gw_crc32(const void* p, size_t n) {
    const uint8_t* b = (const uint8_t*)p;
    uint32_t c = 0xffffffffu;
    size_t i;
    if (!g_crc_ready) {
        uint32_t k, v;
        int j;
        for (k = 0; k < 256u; ++k) {
            v = k;
            for (j = 0; j < 8; ++j) v = (v & 1u) ? 0xedb88320u ^ (v >> 1) : v >> 1;
            g_crc_tab[k] = v;
        }
        g_crc_ready = 1;
    }
    for (i = 0; i < n; ++i) c = g_crc_tab[(c ^ b[i]) & 0xffu] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

static uint32_t rd32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
static float rdf(const uint8_t* p) {
    float v;
    memcpy(&v, p, 4);
    return v;
}
static uint16_t rd16(const uint8_t* p) {
    uint16_t v;
    memcpy(&v, p, 2);
    return v;
}

#define PFAIL(code, ...)                                     \
    do {                                                     \
        if (why && why_n) snprintf(why, why_n, __VA_ARGS__); \
        free(pre);                                           \
        return code;                                         \
    } while (0)

int ht_gw_sh_parse(HtGwShFile* f, uint8_t* buf, size_t n, const char* want_map, char* why, size_t why_n) {
    char name[17];
    float csn, csf, x0, z0, yb;
    uint32_t ntx, ntz, nn, nf, nt, flags, crc, t, ver, o30off = 0u, o30stride = 0u, o30n = 0u;
    char o30tag[5] = {0, 0, 0, 0, 0};
    unsigned long long need;
    uint16_t* pre = NULL;
    size_t o;
    if (why && why_n) why[0] = 0;
    memset(f, 0, sizeof *f);
    if (!buf || n < 128u) PFAIL(1, "shorter than the 128-byte header (%u bytes)", (unsigned)n);
    if (memcmp(buf, "HTWS", 4) != 0) PFAIL(2, "not an HTWS file");
    ver = rd32(buf + 4);
    if (ver != 2u && ver != 3u) PFAIL(3, "version %u (want 2 or 3)", ver);
    memcpy(name, buf + 8, 16);
    name[16] = 0;
    if (want_map && strcmp(name, want_map) != 0) PFAIL(4, "map name '%s' (want %s)", name, want_map);
    csn = rdf(buf + 24);
    csf = rdf(buf + 28);
    x0 = rdf(buf + 32);
    z0 = rdf(buf + 36);
    ntx = rd32(buf + 40);
    ntz = rd32(buf + 44);
    yb = rdf(buf + 48);
    nn = rd32(buf + 56);
    nf = rd32(buf + 60);
    nt = rd32(buf + 64);
    flags = rd32(buf + 68);
    crc = rd32(buf + 72);
    if (ver == 3u) { /* 0.5.8: FORMAT_V3_JA.md 2 (the data part's bake3e.py layout): +76 "O30A", +80 offset, +84 stride 4, +88 count */
        memcpy(o30tag, buf + 76, 4);
        o30off = rd32(buf + 80);
        o30stride = rd32(buf + 84);
        o30n = rd32(buf + 88);
    }
    if (ht_gw_crc32(buf + 128, n - 128u) != crc) PFAIL(5, "CRC32 of the body differs from the header's %08x", crc);
    if (ver == 3u && memcmp(o30tag, "O30A", 4) != 0) PFAIL(16, "v3 open30 block tag '%.4s' (want O30A)", o30tag);
    if (ver == 3u && o30stride != 4u) PFAIL(18, "v3 open30 stride %u (want 4)", o30stride);
    if (csn != 1.0f || csf != 4.0f) PFAIL(6, "cell sizes %g / %g (want 1 / 4)", csn, csf);
    if (!(x0 == floorf(x0) && z0 == floorf(z0)) || fmodf(x0, 16.0f) != 0.0f || fmodf(z0, 16.0f) != 0.0f || fabsf(x0) > 1.0e6f ||
        fabsf(z0) > 1.0e6f)
        PFAIL(7, "grid origin %g %g not on the 16 m tiles", x0, z0);
    if (!(yb * 32.0f == floorf(yb * 32.0f)) || fabsf(yb) > 1.0e5f) PFAIL(8, "base height %g not a multiple of 1/32 m", yb);
    if (ntx < 1u || ntz < 1u || ntx > 4096u || ntz > 4096u) PFAIL(9, "tiles %u x %u", ntx, ntz);
    if (ver == 3u && (unsigned long long)o30n != (unsigned long long)nn + nf) PFAIL(17, "v3 open30 count %u (want near + far = %llu)", o30n,
                                                                          (unsigned long long)nn + nf);
    if (ver == 3u && (unsigned long long)o30off != 128ull + 4ull * ntx * ntz + 280ull * nt + 8ull * ((unsigned long long)nn + nf))
        PFAIL(19, "v3 open30 block at %u (want right after the far records)", o30off);
    need = 128ull + 4ull * ntx * ntz + 280ull * nt + 8ull * ((unsigned long long)nn + nf) + (ver == 3u ? 4ull * ((unsigned long long)nn + nf) : 0ull);
    if (need > (unsigned long long)n) PFAIL(10, "sizes: %llu bytes needed, the file has %u", need, (unsigned)n);
    o = 128u;
    f->tdir = (const uint32_t*)(void*)(buf + o);
    o += 4u * (size_t)ntx * ntz;
    f->tiles = buf + o;
    o += 280u * (size_t)nt;
    f->nrec = buf + o;
    o += 8u * (size_t)nn;
    f->frec = buf + o;
    o += 8u * (size_t)nf;
    if (ver == 3u) { /* 0.5.8: 4 bytes a record (floor, upper wall, lower wall, 0): the near records, then the far records */
        size_t i;
        f->no30 = buf + o;
        o += 4u * (size_t)nn;
        f->fo30 = buf + o;
        o += 4u * (size_t)nf;
        for (i = 0; i < (size_t)nn + nf; ++i) f->o30_nonzero += (f->no30[4u * i] | f->no30[4u * i + 1u] | f->no30[4u * i + 2u]) != 0u;
    }
    pre = (uint16_t*)malloc(sizeof(uint16_t) * 274u * (nt ? nt : 1u));
    if (!pre) PFAIL(11, "out of memory");
    for (t = 0; t < ntx * ntz; ++t) {
        const uint32_t d = rd32(buf + 128u + 4u * (size_t)t);
        if (d != 0xffffffffu && d >= nt) PFAIL(12, "tile %u points at row %u of %u", t, d, nt);
    }
    for (t = 0; t < nt; ++t) {
        const uint8_t* tr = f->tiles + 280u * (size_t)t;
        const uint32_t n0 = rd32(tr), f0 = rd32(tr + 260);
        uint32_t s = 0, k;
        for (k = 0; k < 256u; ++k) {
            if (tr[4 + k] > HT_GW_SH_MAX_REC) PFAIL(13, "tile row %u cell %u: %u records", t, k, tr[4 + k]);
            pre[274u * t + k] = (uint16_t)s;
            s += tr[4 + k];
        }
        pre[274u * t + 256u] = (uint16_t)s;
        if ((unsigned long long)n0 + s > nn) PFAIL(14, "tile row %u: near records past the end", t);
        s = 0;
        for (k = 0; k < 16u; ++k) {
            if (tr[264 + k] > HT_GW_SH_MAX_REC) PFAIL(13, "tile row %u far cell %u: %u records", t, k, tr[264 + k]);
            pre[274u * t + 257u + k] = (uint16_t)s;
            s += tr[264 + k];
        }
        pre[274u * t + 273u] = (uint16_t)s;
        if ((unsigned long long)f0 + s > nf) PFAIL(15, "tile row %u: far records past the end", t);
    }
    snprintf(f->map, sizeof f->map, "%s", name);
    f->buf = buf;
    f->size = n;
    f->x0 = (int32_t)x0;
    f->z0 = (int32_t)z0;
    f->ntx = (int)ntx;
    f->ntz = (int)ntz;
    f->yb32 = (int32_t)(yb * 32.0f);
    f->nn = nn;
    f->nf = nf;
    f->nt = nt;
    f->flags = flags;
    f->crc = crc;
    f->pre = pre;
    f->ver = ver;
    f->o30flags = ver == 3u ? HT_GW_SH_O30_SKY_OPEN : 0u; /* v3: open cells inside the grid count as reached (bake3e's reader) */
    { /* the trailer's first line: information */
        size_t i = 0;
        for (; o < n && i + 1 < sizeof f->tool && buf[o] != '\n' && buf[o] != '\r'; ++o) f->tool[i++] = buf[o] >= 32 && buf[o] < 127 ? (char)buf[o] : '?';
        f->tool[i] = 0;
    }
    return 0;
}

void ht_gw_sh_free(HtGwShFile* f) {
    if (!f) return;
    free(f->buf);
    free(f->pre);
    memset(f, 0, sizeof *f);
}

/* ---- window ---- */
#define NOF (-2147483647 - 1) /* no floor */

typedef struct Rec {
    int32_t c32, f32;  /* absolute, 1/32 m; f32 NOF = no floor */
    int wf, k, wu, wl; /* the file's u8 values (k 0..15) */
    int o30;           /* 0.5.8: open30 0..255 (0 for v2) */
    int own;           /* 0.5.8.2: the record's own open30 (o30 before a D4 merge raised it) */
    int ok;            /* 0: merged into the next one */
} Rec;

/* the records of one world cell: the first file whose tile holds it (near: 1 m cells; far: 4 m cells) */
static int cell_recs(const HtGwShFile* const* files, int nfiles, int far, int64_t wx, int64_t wz, Rec* r, int* from) {
    int i;
    for (i = 0; i < nfiles; ++i) {
        const HtGwShFile* f = files[i];
        const int per = far ? 4 : 16; /* cells per tile side */
        int64_t gx, gz;
        uint32_t d, start, cnt, k;
        const uint8_t* tr;
        const uint8_t* base;
        const uint8_t* o30;
        if (!f || !f->buf) continue;
        gx = far ? (wx - f->x0) / 4 : wx - f->x0; /* far: wx, x0 are multiples of 4 */
        gz = far ? (wz - f->z0) / 4 : wz - f->z0;
        if (gx < 0 || gz < 0 || gx >= (int64_t)f->ntx * per || gz >= (int64_t)f->ntz * per) continue;
        d = f->tdir[(gz / per) * f->ntx + gx / per];
        if (d == 0xffffffffu) continue;
        tr = f->tiles + 280u * (size_t)d;
        {
            const uint32_t lc = (uint32_t)((gz % per) * per + gx % per);
            if (far) {
                start = rd32(tr + 260) + f->pre[274u * d + 257u + lc];
                cnt = tr[264 + lc];
                base = f->frec;
                o30 = f->fo30;
            } else {
                start = rd32(tr) + f->pre[274u * d + lc];
                cnt = tr[4 + lc];
                base = f->nrec;
                o30 = f->no30;
            }
        }
        for (k = 0; k < cnt; ++k) {
            const uint8_t* p = base + 8u * (size_t)(start + k);
            const uint16_t c = rd16(p), fl = rd16(p + 2);
            r[k].c32 = f->yb32 + (int32_t)c;
            r[k].f32 = fl ? f->yb32 + (int32_t)fl : NOF;
            r[k].wf = p[4];
            r[k].k = p[5] & 15;
            r[k].wu = p[6];
            r[k].wl = p[7];
            if (o30) { /* 0.5.8: one value a record: the largest of floor, upper wall, lower wall (FORMAT_V3_JA.md 4) */
                const uint8_t* q = o30 + 4u * (size_t)(start + k);
                r[k].o30 = q[0] > q[1] ? (q[0] > q[2] ? q[0] : q[2]) : (q[1] > q[2] ? q[1] : q[2]);
            } else {
                r[k].o30 = 0;
            }
            r[k].own = r[k].o30;
            r[k].ok = 1;
        }
        *from = i;
        return (int)cnt;
    }
    *from = -1;
    return 0;
}

/* 0.5.8: the file whose grid holds the cell (the first in order; -1 none) - the sky bit's file when no file has records there */
static int cell_grid_file(const HtGwShFile* const* files, int nfiles, int far, int64_t wx, int64_t wz) {
    int i;
    for (i = 0; i < nfiles; ++i) {
        const HtGwShFile* f = files[i];
        const int per = far ? 4 : 16;
        int64_t gx, gz;
        if (!f || !f->buf) continue;
        gx = far ? (wx - f->x0) / 4 : wx - f->x0;
        gz = far ? (wz - f->z0) / 4 : wz - f->z0;
        if (wx - f->x0 < 0 || wz - f->z0 < 0) continue;
        if (gx < (int64_t)f->ntx * per && gz < (int64_t)f->ntz * per) return i;
    }
    return -1;
}

static int dryrec(const Rec* a) { return a->wf <= 12 && a->wu <= 12 && a->wl <= 12; } /* u8 / 255 <= 0.05 (12 / 255 = 0.047) */

static uint32_t rint4(int64_t n) { /* round half to even of n / 4, n >= 0 (np.rint) */
    const int64_t q = n / 4, r = n % 4;
    return (uint32_t)(r < 2 ? q : r > 2 ? q + 1 : ((q & 1) ? q + 1 : q));
}

static uint32_t span_code(int32_t c32, int32_t f32) { /* shelter3.span_code (ceil; > 124.5 m or no floor: 127) */
    double s, k;
    if (f32 == NOF) return 127u;
    s = (double)(c32 - f32) / 32.0;
    k = s <= 15.75 ? ceil(s / 0.25 - 1e-9) : 64.0 + ceil((s - 16.0) / 1.75 - 1e-9);
    if (!(s <= 124.5)) k = 127.0;
    if (k < 1.0) k = 1.0;
    if (k > 127.0) k = 127.0;
    return (uint32_t)k;
}

static uint32_t pack(const Rec* a, int32_t cc32, int64_t base32) {
    uint32_t c = rint4((int64_t)cc32 - base32);
    if (c < 1u) c = 1u;
    if (c > 2047u) c = 2047u;
    return c | (span_code(cc32, a->f32) << 11) | ((uint32_t)((a->wf * 30 + 255) / 510) << 18) | ((uint32_t)a->k << 22) |
           ((uint32_t)((a->wu * 14 + 255) / 510) << 26) | ((uint32_t)((a->wl * 14 + 255) / 510) << 29);
}

/* one window cell (STUDY 3.3): merge, the base filter, the 2 nearest to ey, the pack. 0.5.8.2: kidx = the record of each stored
 * slot (-1 none), first[i] = the first record merged into record i (first[i] .. i, consecutive; i itself when not merged) */
static void fill_cell(Rec* r, int n, double ey, int64_t base32, uint32_t out[2], int o30[2], int kidx[2], int* first, unsigned* over2,
                      unsigned* merged) {
    int i, keep[2] = {-1, -1}, nk = 0, valid = 0;
    int32_t cc[HT_GW_SH_MAX_REC];
    double dist[HT_GW_SH_MAX_REC];
    int32_t top;
    int more = 0;
    for (i = 0; i < n; ++i) first[i] = i;
    for (i = 0; i + 1 < n; ++i) /* D4: consecutive dry records become one [lower floor, upper ceiling) */
        if (r[i].ok && r[i + 1].ok && dryrec(&r[i]) && dryrec(&r[i + 1])) {
            first[i + 1] = first[i]; /* 0.5.8.2 */
            r[i + 1].f32 = r[i].f32;
            if (r[i].wf > r[i + 1].wf) r[i + 1].wf = r[i].wf;
            if (r[i].wu > r[i + 1].wu) r[i + 1].wu = r[i].wu;
            if (r[i].wl > r[i + 1].wl) r[i + 1].wl = r[i].wl;
            if (r[i].o30 > r[i + 1].o30) r[i + 1].o30 = r[i].o30; /* 0.5.8: the larger open30 */
            r[i].ok = 0;
            ++*merged;
        }
    for (i = 0; i < n; ++i) {
        dist[i] = INFINITY;
        cc[i] = 0;
        if (!r[i].ok || (int64_t)r[i].c32 < base32 + 4) continue; /* below base + 1/8 m */
        cc[i] = (int64_t)r[i].c32 > base32 + 4 * 2047 ? (int32_t)(base32 + 4 * 2047) : r[i].c32;
        {
            const double lo = r[i].f32 == NOF ? -INFINITY : (double)r[i].f32 / 32.0, c = (double)cc[i] / 32.0;
            dist[i] = ey < lo ? lo - ey : ey > c ? ey - c : 0.0;
        }
        ++valid;
    }
    for (i = 0; i < n; ++i) { /* the two smallest distances, stable */
        if (dist[i] == INFINITY) continue;
        if (keep[0] < 0 || dist[i] < dist[keep[0]]) {
            keep[1] = keep[0];
            keep[0] = i;
        } else if (keep[1] < 0 || dist[i] < dist[keep[1]]) {
            keep[1] = i;
        }
    }
    nk = (keep[0] >= 0) + (keep[1] >= 0);
    out[0] = out[1] = 0u;
    o30[0] = o30[1] = 0;
    kidx[0] = kidx[1] = -1;
    if (valid > 2) ++*over2;
    if (!nk) return;
    if (nk == 2 && cc[keep[1]] < cc[keep[0]]) { /* ascending c (ties keep the distance order) */
        const int t = keep[0];
        keep[0] = keep[1];
        keep[1] = t;
    }
    top = cc[keep[nk - 1]];
    for (i = 0; i < n; ++i)
        if (dist[i] != INFINITY && cc[i] > top) more = 1;
    if (nk == 1) {
        out[0] = pack(&r[keep[0]], cc[keep[0]], base32);
        out[1] = more ? 0x800u : 0u;
        o30[0] = r[keep[0]].o30;
        kidx[0] = keep[0];
    } else if (more) { /* descending: "more records above" */
        out[0] = pack(&r[keep[1]], cc[keep[1]], base32);
        out[1] = pack(&r[keep[0]], cc[keep[0]], base32);
        o30[0] = r[keep[1]].o30;
        o30[1] = r[keep[0]].o30;
        kidx[0] = keep[1];
        kidx[1] = keep[0];
    } else {
        out[0] = pack(&r[keep[0]], cc[keep[0]], base32);
        out[1] = pack(&r[keep[1]], cc[keep[1]], base32);
        o30[0] = r[keep[0]].o30;
        o30[1] = r[keep[1]].o30;
        kidx[0] = keep[0];
        kidx[1] = keep[1];
    }
}

static uint32_t q4(int o) { return (uint32_t)((o * 30 + 255) / 510); } /* 0..255 -> 0..15, round half up (as pack's wf) */
static uint32_t q2(int o) { return (uint32_t)((o * 6 + 255) / 510); }  /* 0..255 -> 0..3 */

/* ---- 0.5.8.2: the height-record table ---- */
typedef struct Cand {
    uint32_t key;      /* cell | stored slot << 12 | far << 15 (the entry number goes in at << 13) */
    double d2;         /* to (ex, ez), the cell centre */
    int far, ci, slot;
    int nent;          /* 1..4 */
    uint32_t ent[HT_GW_SH_ENT_SEGS]; /* split << 16 | value << 27 (key added when placed) */
    uint32_t base;     /* the lowest record's value */
} Cand;
static Cand g_cand[HT_GW_SH_CAND_MAX];
static int g_box_sel[1024];

static int cand_cmp(const void* a, const void* b) {
    const Cand* x = (const Cand*)a;
    const Cand* y = (const Cand*)b;
    if (x->far != y->far) return x->far - y->far;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->key < y->key ? -1 : x->key > y->key ? 1 : 0;
}

/* 0.5.8.2 fix: an entry's two buckets (the shader's h1 / h2; h2 is never h1) */
static uint32_t ent_h1(uint32_t kk) { return ((kk * HT_GW_SH_ENT_M1) >> 16) % HT_GW_SH_ENT_BUCKETS; }
static uint32_t ent_h2(uint32_t kk) {
    return (ent_h1(kk) + 1u + ((kk * HT_GW_SH_ENT_M2) >> 16) % (HT_GW_SH_ENT_BUCKETS - 1u)) % HT_GW_SH_ENT_BUCKETS;
}

/* 0.5.8.2 fix: one entry word into the table: a free lane of h1, else of h2, else the shortest path of moves (breadth first over
 * the buckets from h1, h2; a full bucket leads to the other bucket of each of its 4 entries) to the first free lane met; the
 * entries on the path move one step each. 0 when no path reaches a free lane (nothing moved). */
static int ent_put(uint32_t* ent, uint32_t w, unsigned* moved) {
    int q[HT_GW_SH_ENT_BUCKETS], pb[HT_GW_SH_ENT_BUCKETS], pl[HT_GW_SH_ENT_BUCKETS];
    unsigned char seen[HT_GW_SH_ENT_BUCKETS];
    int qh = 0, qt = 0, fb = -1, fl = -1;
    const uint32_t kk = w & 65535u;
    memset(seen, 0, sizeof seen);
    q[qt] = (int)ent_h1(kk);
    seen[q[qt]] = 1;
    pb[q[qt]] = -1;
    ++qt;
    q[qt] = (int)ent_h2(kk);
    seen[q[qt]] = 1;
    pb[q[qt]] = -1;
    ++qt;
    while (qh < qt && fb < 0) {
        const int b = q[qh++];
        int ln;
        for (ln = 0; ln < 4 && fb < 0; ++ln)
            if (ent[4 * b + ln] == HT_GW_SH_ENT_EMPTY) {
                fb = b;
                fl = ln;
            }
        if (fb >= 0) break;
        for (ln = 0; ln < 4; ++ln) {
            const uint32_t ik = ent[4 * b + ln] & 65535u;
            const int a = (int)(ent_h1(ik) == (uint32_t)b ? ent_h2(ik) : ent_h1(ik));
            if (!seen[a]) {
                seen[a] = 1;
                pb[a] = b;
                pl[a] = ln;
                q[qt++] = a;
            }
        }
    }
    if (fb < 0) return 0;
    while (pb[fb] >= 0) { /* from the free lane back to h1 / h2: each entry one bucket on (to its other bucket) */
        const int b = pb[fb], ln = pl[fb];
        ent[4 * fb + fl] = ent[4 * b + ln];
        fb = b;
        fl = ln;
        ++*moved;
    }
    ent[4 * fb + fl] = w;
    return 1;
}

/* the file whose records or grid give the 16 m tile at (wx, wz) its sky bit (as cell_recs, then cell_grid_file) */
static int tile_file(const HtGwShFile* const* files, int nfiles, int64_t wx, int64_t wz) {
    int i;
    for (i = 0; i < nfiles; ++i) {
        const HtGwShFile* f = files[i];
        int64_t gx, gz;
        if (!f || !f->buf) continue;
        gx = wx - f->x0;
        gz = wz - f->z0;
        if (gx < 0 || gz < 0 || gx >= (int64_t)f->ntx * 16 || gz >= (int64_t)f->ntz * 16) continue;
        if (f->tdir[(gz / 16) * f->ntx + gx / 16] == 0xffffffffu) continue;
        return i;
    }
    return cell_grid_file(files, nfiles, 0, wx, wz);
}

int ht_gw_sh_build(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, HtGwShWin* out, HtGwShStats* st) {
    return ht_gw_sh_build4(files, nfiles, ex, ey, ez, NULL, 0, 0.0f, out, NULL, st);
}

int ht_gw_sh_build3(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, HtGwShWin* out, HtGwShO30* o30,
                    HtGwShStats* st) {
    return ht_gw_sh_build4(files, nfiles, ex, ey, ez, NULL, 0, 0.0f, out, o30, st);
}

int ht_gw_sh_build4(const HtGwShFile* const* files, int nfiles, double ex, double ey, double ez, const float (*boxes)[8], int nboxes,
                    float edge, HtGwShWin* out, HtGwShO30* o30, HtGwShStats* st) {
    const int64_t base8 = (int64_t)floor((ey - 128.0) * 8.0);
    const int64_t base32 = base8 * 4;
    int64_t ox, oz, tx0 = 0, tz0 = 0;
    int i, j, lv, ncand = 0, nsel = 0, cand_full = 0;
    HtGwShStats s;
    memset(&s, 0, sizeof s);
    memset(out, 0, sizeof *out);
    if (o30) {
        memset(o30, 0, sizeof *o30);
        for (i = 0; i < HT_GW_SH_ENT_N; ++i) o30->ent[i] = HT_GW_SH_ENT_EMPTY;
        { /* 0.5.8.2: the tile grid starts at the far window's first tile */
            const int64_t fx = (int64_t)floor(ex / 4.0) * 4 - (int64_t)(HT_GW_SH_FAR_N / 2) * 4;
            const int64_t fz = (int64_t)floor(ez / 4.0) * 4 - (int64_t)(HT_GW_SH_FAR_N / 2) * 4;
            tx0 = (int64_t)floor((double)fx / 16.0);
            tz0 = (int64_t)floor((double)fz / 16.0);
            o30->th[0] = (float)tx0;
            o30->th[1] = (float)tz0;
            o30->th[2] = (float)HT_GW_SH_TILE_N;
            for (j = 0; j < HT_GW_SH_TILE_N; ++j)
                for (i = 0; i < HT_GW_SH_TILE_N; ++i) {
                    const int sf = tile_file(files, nfiles, (tx0 + i) * 16, (tz0 + j) * 16);
                    const uint32_t ti = (uint32_t)(i + HT_GW_SH_TILE_N * j);
                    if (sf >= 0 && (files[sf]->o30flags & HT_GW_SH_O30_SKY_OPEN)) o30->tsky[ti >> 5] |= 1u << (ti & 31u);
                }
        }
        if (boxes && nboxes > 0) { /* the boxes near the far window (a box's circle) */
            const double fx = floor(ex / 4.0) * 4.0 - (HT_GW_SH_FAR_N / 2) * 4.0, fz = floor(ez / 4.0) * 4.0 - (HT_GW_SH_FAR_N / 2) * 4.0;
            const double R = (double)edge * 1.4143 + 3.457 * 4.0 + 4.0;
            for (i = 0; i < nboxes && nsel < (int)(sizeof g_box_sel / sizeof g_box_sel[0]); ++i) {
                const float* b = boxes[i];
                const double rr = sqrt((double)b[4] * b[4] + (double)b[6] * b[6]) + R;
                if (b[0] + rr < fx || b[0] - rr > fx + HT_GW_SH_FAR_N * 4.0 || b[2] + rr < fz || b[2] - rr > fz + HT_GW_SH_FAR_N * 4.0) continue;
                g_box_sel[nsel++] = i;
            }
        }
    }
    for (lv = 0; lv < 2; ++lv) {
        const int far = lv == 1, nside = far ? HT_GW_SH_FAR_N : HT_GW_SH_NEAR_N, cs = far ? 4 : 1;
        HtGwShHdr* h = far ? &out->farh : &out->nearh;
        ox = (int64_t)floor(ex / cs) * cs - (int64_t)(nside / 2) * cs;
        oz = (int64_t)floor(ez / cs) * cs - (int64_t)(nside / 2) * cs;
        h->x0 = (float)ox;
        h->z0 = (float)oz;
        h->cs = (float)cs;
        h->base = (float)((double)base8 / 8.0);
        h->nx = (uint32_t)nside;
        h->nz = (uint32_t)nside;
        h->cells_at = far ? HT_GW_SH_FAR_CELLS : HT_GW_SH_NEAR_CELLS;
        h->valid = 1u;
        for (j = 0; j < nside; ++j)
            for (i = 0; i < nside; ++i) {
                Rec r[HT_GW_SH_MAX_REC];
                int from = -1, ov[2], kidx[2], lo[HT_GW_SH_MAX_REC];
                const int64_t wx = ox + (int64_t)i * cs, wz = oz + (int64_t)j * cs;
                const int n = cell_recs(files, nfiles, far, wx, wz, r, &from);
                uint32_t* c = far ? out->fcell[j * nside + i] : out->ncell[j * nside + i];
                fill_cell(r, n, ey, base32, c, ov, kidx, lo, far ? &s.over2_far : &s.over2, &s.merged);
                if (!far && c[0]) ++s.cells_rec;
                if (!far && from > 0) ++s.from_nb;
                if (o30) { /* 0.5.8: FORMAT_V3_JA.md 4 */
                    const int ci = j * nside + i;
                    const int sf = from >= 0 ? from : cell_grid_file(files, nfiles, far, wx, wz);
                    const uint32_t sky = sf >= 0 && (files[sf]->o30flags & HT_GW_SH_O30_SKY_OPEN) ? 1u : 0u;
                    int sl;
                    { /* 0.5.8.2: the tile bit must be this cell's 0.5.8.1 bit */
                        const int64_t ttx = (int64_t)floor((double)wx / 16.0) - tx0, ttz = (int64_t)floor((double)wz / 16.0) - tz0;
                        uint32_t tb = 2u;
                        if (ttx >= 0 && ttz >= 0 && ttx < HT_GW_SH_TILE_N && ttz < HT_GW_SH_TILE_N) {
                            const uint32_t ti = (uint32_t)(ttx + HT_GW_SH_TILE_N * ttz);
                            tb = (o30->tsky[ti >> 5] >> (ti & 31u)) & 1u;
                        }
                        if (tb != sky) ++s.sky_bad;
                    }
                    if (far) {
                        const uint32_t v = q2(ov[0]) | (q2(ov[1]) << 2);
                        o30->fb2[ci >> 1] |= (uint8_t)(v << ((ci & 1) * 4));
                        if (v || sky) s.o30_any = 1u;
                    } else {
                        const uint32_t v = q4(ov[0]) | (q4(ov[1]) << 4);
                        o30->nb4[ci] = (uint8_t)v;
                        if (v) ++s.o30_cells;
                        if (sky) ++s.o30_sky;
                        if (v || sky) s.o30_any = 1u;
                    }
                    for (sl = 0; sl < 2; ++sl) { /* 0.5.8.2: a slot merged from records of different open30 */
                        const int x = kidx[sl];
                        int m, nb = 0, near_box = 0;
                        uint32_t qv[HT_GW_SH_MAX_REC], spl[HT_GW_SH_MAX_REC], val[HT_GW_SH_MAX_REC];
                        if (x < 0 || lo[x] == x) continue;
                        for (m = lo[x]; m <= x; ++m) qv[m] = far ? q2(r[m].own) : q4(r[m].own);
                        for (m = lo[x]; m < x; ++m)
                            if (qv[m] != qv[m + 1]) {
                                uint32_t c8 = rint4((int64_t)r[m].c32 - base32); /* where record m ends, as pack's c */
                                if (c8 < 1u) c8 = 1u;
                                if (c8 > 2047u) c8 = 2047u;
                                spl[nb] = c8;
                                val[nb] = qv[m + 1];
                                ++nb;
                            }
                        if (!nb) continue;
                        ++s.seg_slots;
                        if (boxes && nboxes > 0) {
                            const double R = (double)edge * 1.4143 + 3.457 * cs + 0.7072 * cs, ccx = (double)wx + 0.5 * cs, ccz = (double)wz + 0.5 * cs;
                            int b;
                            for (b = 0; b < nsel && !near_box; ++b) {
                                const float* q = boxes[g_box_sel[b]];
                                const double dx = ccx - q[0], dz = ccz - q[2];
                                const double u = q[3] * dx - q[7] * dz, v = q[7] * dx + q[3] * dz;
                                const double du = fmax(fabs(u) - fabs((double)q[4]), 0.0), dv = fmax(fabs(v) - fabs((double)q[6]), 0.0);
                                if (du * du + dv * dv <= R * R) near_box = 1;
                            }
                        } else {
                            near_box = 1;
                        }
                        if (!near_box) continue;
                        ++s.seg_box;
                        {
                            Cand nc;
                            Cand* cd = &nc;
                            const double dx = (double)wx + 0.5 * cs - ex, dz = (double)wz + 0.5 * cs - ez;
                            int e;
                            memset(cd, 0, sizeof *cd);
                            cd->far = far;
                            cd->ci = ci;
                            cd->slot = sl;
                            cd->key = (uint32_t)ci | ((uint32_t)sl << 12) | (far ? 32768u : 0u);
                            cd->d2 = dx * dx + dz * dz;
                            cd->base = qv[lo[x]];
                            if (nb > HT_GW_SH_ENT_SEGS) { /* more than 3 records: the 2nd boundary gets the largest value above it */
                                uint32_t mv = 0u;
                                for (m = HT_GW_SH_ENT_SEGS - 1; m < nb; ++m) mv = val[m] > mv ? val[m] : mv;
                                val[HT_GW_SH_ENT_SEGS - 1] = mv;
                                nb = HT_GW_SH_ENT_SEGS;
                                ++s.seg_cut;
                            }
                            cd->nent = nb;
                            for (e = 0; e < nb; ++e) cd->ent[e] = (spl[e] << 16) | (val[e] << 27);
                            if (ncand < HT_GW_SH_CAND_MAX) {
                                g_cand[ncand++] = nc;
                            } else { /* 0.5.8.2 fix: keep the 2048 nearest (the table holds far fewer) */
                                int w = 0, q;
                                for (q = 1; q < ncand; ++q)
                                    if (cand_cmp(&g_cand[q], &g_cand[w]) > 0) w = q;
                                ++cand_full;
                                if (cand_cmp(&nc, &g_cand[w]) < 0) {
                                    if (g_cand[w].d2 <= HT_GW_SH_NEAR30) ++s.seg_over30;
                                    g_cand[w] = nc;
                                } else if (nc.d2 <= HT_GW_SH_NEAR30) {
                                    ++s.seg_over30;
                                }
                            }
                        }
                    }
                }
            }
    }
    if (o30 && ncand > 0) { /* 0.5.8.2: list the slots, near before far, nearest first; a slot goes in whole or not at all */
        static uint32_t snap[HT_GW_SH_ENT_N];
        int k, e;
        qsort(g_cand, (size_t)ncand, sizeof g_cand[0], cand_cmp);
        for (k = 0; k < ncand; ++k) {
            Cand* cd = &g_cand[k];
            unsigned mv = 0u;
            int ok = 1;
            if (cd->nent > 1) memcpy(snap, o30->ent, sizeof snap);
            for (e = 0; e < cd->nent && ok; ++e) /* 0.5.8.2 fix: h1 / h2, entries moved when both are full */
                ok = ent_put(o30->ent, cd->key | ((uint32_t)e << 13) | cd->ent[e], &mv);
            if (!ok) { /* the slot out again whole: the table as before it */
                if (cd->nent > 1) memcpy(o30->ent, snap, sizeof snap);
                ++s.seg_over;
                if (cd->d2 <= HT_GW_SH_NEAR30) ++s.seg_over30;
                continue;
            }
            s.seg_moved += mv;
            s.seg_ent += (unsigned)cd->nent;
            ++s.seg_in;
            if (cd->far) { /* the slot's own value: its lowest record's */
                const int sh = (cd->ci & 1) * 4 + cd->slot * 2;
                o30->fb2[cd->ci >> 1] = (uint8_t)((o30->fb2[cd->ci >> 1] & ~(3u << sh)) | (cd->base << sh));
            } else {
                const int sh = cd->slot * 4;
                o30->nb4[cd->ci] = (uint8_t)((o30->nb4[cd->ci] & ~(15u << sh)) | (cd->base << sh));
            }
        }
        o30->th[3] = (float)s.seg_ent; /* (a listed slot has a nonzero value, so o30_any is already 1: 0.5.8.1's rule) */
    }
    s.seg_over += (unsigned)cand_full;
    if (st) *st = s;
    return 0;
}
