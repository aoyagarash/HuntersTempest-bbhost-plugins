/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Per-enemy drying: target file, records and shader pieces.
 */
#include "ht_ew_dry.h"
#include "ht_ew_patch.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kVsBlock[] =
    "// ---- ht_enemy_wet_debug e013: per-enemy dry mark HTEW-DM-1, inserted by the plugin (not the game's code) ----\n"
    "#include \"bbhost.hlsli\"\n"
    "// Shader data 7680: uint4 count (0..32), generation, layout 1, 0; record i at 7696 + 32 i: float4 (x, y, z, mark radius) = a\n"
    "// target enemy's chr_list position (dry_enemies.txt), uint4 (mode: 1 dry, model, handle, 0). In View Tint and Wet (data 0:\n"
    "// view 1 / 2): bone B's translation - cb2 rows B*3 + r (r 0..2), column 3, the row index times the cb2 stride / 4 as the\n"
    "// game's own reads - within a record's mark radius: param0.w + (mode + 0.5) / 16 (the first such record). Off, no record,\n"
    "// no match: the game's value bit for bit. The paired PS truncate param0.w into the record index: the game's maths never see it.\n"
    "float3 ht_dm_bone(uint b, uint s) {\n"
    "    uint r = b * 3u;\n"
    "    float x = asfloat(cb2.Load(4u * (r * s + 3u)));\n"
    "    float y = asfloat(cb2.Load(4u * ((r + 1u) * s + 3u)));\n"
    "    float z = asfloat(cb2.Load(4u * ((r + 2u) * s + 3u)));\n"
    "    return float3(x, y, z);\n"
    "}\n"
    "float ht_dm_mark(float w, uint b, uint stride) {\n"
    "    uint4 hdr = bb_data_uint4(0u);\n"
    "    if (hdr.z == 0u) return w;                                  // Off: the game's value, bit for bit\n"
    "    uint4 dm = bb_data_uint4(7680u);\n"
    "    if (dm.x == 0u || dm.z != 1u) return w;                     // no record\n"
    "    float3 p = ht_dm_bone(b, stride >> 2u);\n"
    "    uint n = min(dm.x, 32u);\n"
    "    [loop] for (uint i = 0u; i < n; ++i) {\n"
    "        float4 t = bb_data_float4(7696u + 32u * i);\n"
    "        float3 d = p - t.xyz;\n"
    "        if (dot(d, d) < t.w * t.w) {                            // NaN fails\n"
    "            uint m = bb_data_uint4(7712u + 32u * i).x;\n"
    "            if (m >= 1u && m <= 15u) return w + (float(m) + 0.5f) / 16.0f;\n"
    "        }\n"
    "    }\n"
    "    return w;\n"
    "}\n"
    "// ---- end of HTEW-DM-1 ----\n";
static const char kVsLineFmt[] = "    param0.w = ht_dm_mark(param0.w, %s, %s);\n";

static const char kP1At[] =
    "// Before lifted_main. Off (and Wet where W is 0): nothing. Else the world from HT_EW_POS (PositionInView) and the scene cb's\n";
static const char kP1[] =
    "// e013 HTEW-DM-1 (per-enemy drying, dry_enemies.txt): the VS 3deaa573 adds (mode + 0.5) / 16 to param0.w of a draw whose\n"
    "// bone lies within a target's mark radius; this PS only truncates attr0.w into the record index, so the fraction is the\n"
    "// mark (mode 1 = dry; 0 = no mark: every other VS paired with it writes 0.0f or an integer there).\n"
    "static float  ht_ew_md;     // e013: 1 where this draw is marked dry (Wet: View Off's output; Tint: white)\n"
    "uint ht_ew_mark() {\n"
    "    float f = frac(attr0.w);\n"
    "    if (!(f >= 0.0f && f < 1.0f)) return 0u;                   // NaN / inf: no mark\n"
    "    return min(uint(f * 16.0f), 15u);\n"
    "}\n";
static const char kP2At[] =
    "    uint4 hdr = bb_data_uint4(0u);\n"
    "    if (hdr.z == 0u) return;\n"
    "    float4 k0 = bb_data_float4(16u);\n";
static const char kP2AtHead[] =
    "    uint4 hdr = bb_data_uint4(0u);\n"
    "    if (hdr.z == 0u) return;\n";
static const char kP2[] =
    "    ht_ew_md = 0.0f;                                           // e013: the dry mark (VS 3deaa573, dry_enemies.txt)\n"
    "    if (ht_ew_mark() == 1u) ht_ew_md = 1.0f;                   // marked dry: no wetness at all for this draw (1.1.0-S4: its\n"
    "                                                               // return is P4, after the world position and its ddx / ddy)\n";
static const char kP4At[] = "    ht_ew_world = w;\n";
static const char kP4[] =
    "    if (ht_ew_md > 0.5f) return;                               // e013 / 1.1.0-S4: a marked draw ends here (after S5's ddx / ddy)\n";
static const char kP3At[] = "        if (ht_ew_tw <= 0.0f) return;\n";
static const char kP3[] =
    "        if (ht_ew_md > 0.5f) {                                 // e013: marked dry (dry_enemies.txt): white\n"
    "            mrt2.rgb = float3(1.0f, 1.0f, 1.0f);\n"
    "            return;\n"
    "        }\n";

static const char* const kRows[] = {"e21e283a", "70bb42af", "c1986f33", "761f73e3", "2be973ac", "1c4c9a9f", "3d4aa26d", "d655c9f1", "ff0d534a"};

const char* ht_ew_dm_piece(int k) {
    switch (k) {
        case 0: return kVsBlock;
        case 1: return kVsLineFmt;
        case 2: return kP1At;
        case 3: return kP1;
        case 4: return kP2At;
        case 5: return kP2;
        case 6: return kP3At;
        case 7: return kP3;
        case 8: return kP4At;
        case 9: return kP4;
        default: return NULL;
    }
}

int ht_ew_dm_ps_row(const char* ps8) {
    size_t i;
    if (!ps8) return 0;
    for (i = 0; i < sizeof kRows / sizeof kRows[0]; ++i)
        if (!strcmp(kRows[i], ps8)) return 1;
    return 0;
}

/* ---- the file ---- */
static void say(char* why, size_t n, const char* what) {
    if (why && n) snprintf(why, n, "%s", what);
}
static int is_sp(char c) { return c == ' ' || c == '\t' || c == '\r'; }
/* the next whitespace-separated token of [*p, e) into tok (n bytes); 0 when none */
static int token(const char** p, const char* e, char* tok, size_t n) {
    const char* s = *p;
    size_t l = 0;
    while (s < e && is_sp(*s)) ++s;
    if (s >= e) {
        *p = s;
        return 0;
    }
    while (s < e && !is_sp(*s)) {
        if (l + 1 >= n) return -1;
        tok[l++] = *s++;
    }
    tok[l] = 0;
    *p = s;
    return 1;
}
static int dec2(const char* s, unsigned* v) {
    if (s[0] < '0' || s[0] > '9' || s[1] < '0' || s[1] > '9') return 0;
    *v = (unsigned)(s[0] - '0') * 10u + (unsigned)(s[1] - '0');
    return 1;
}
static int map_key(const char* s, uint32_t* key, uint32_t* mask) {
    unsigned a, b, c, d;
    const size_t l = strlen(s);
    if ((l != 6 && l != 12) || s[0] != 'm' || !dec2(s + 1, &a) || s[3] != '_' || !dec2(s + 4, &b)) return 0;
    if (l == 6) {
        *key = (a << 24) | (b << 16);
        *mask = 0xffff0000u;
        return 1;
    }
    if (s[6] != '_' || !dec2(s + 7, &c) || s[9] != '_' || !dec2(s + 10, &d)) return 0;
    *key = (a << 24) | (b << 16) | (c << 8) | d;
    *mask = 0xffffffffu;
    return 1;
}
static int num(const char* s, float* v) {
    char* end = NULL;
    double d;
    if (!s[0]) return 0;
    d = strtod(s, &end);
    if (!end || *end || !isfinite(d) || fabs(d) > 1.0e6) return 0;
    *v = (float)d;
    return 1;
}
int ht_ew_dm_parse(const char* buf, size_t n, HtEwDmSet* out, int* bad_line, char* why, size_t why_n) {
    const char* p = buf;
    const char* end = buf + n;
    int line = 0;
    memset(out, 0, sizeof *out);
    if (bad_line) *bad_line = 0;
    say(why, why_n, "");
    if (n >= 3 && (unsigned char)p[0] == 0xef && (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) p += 3; /* a UTF-8 BOM */
    while (p < end) {
        const char* le = p;
        const char* q;
        char tok[8][40];
        int k = 0, r = 0;
        HtEwDmTarget t;
        unsigned mdl = 0;
        ++line;
        while (le < end && *le != '\n') ++le;
        q = p;
        {
            const char* c = p;
            while (c < le && *c != ';') ++c; /* a comment ends the line */
            while (k < 9) {
                char extra[40];
                r = token(&q, c, k < 8 ? tok[k] : extra, sizeof extra);
                if (r <= 0) break;
                ++k;
            }
        }
        p = le < end ? le + 1 : end;
        if (r < 0) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            say(why, why_n, "a word longer than 39 characters");
            return 1;
        }
        if (k == 0) continue;
        if (k != 8) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            if (why && why_n)
                snprintf(why, why_n, "%d words (want 8: map model x y z select_radius mark_radius mode)", k);
            return 1;
        }
        memset(&t, 0, sizeof t);
        t.line = line;
        if (!map_key(tok[0], &t.key, &t.key_mask)) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            say(why, why_n, "the map is not mAA_BB or mAA_BB_CC_DD");
            return 1;
        }
        snprintf(t.map, sizeof t.map, "%s", tok[0]);
        if (strlen(tok[1]) != 5 || tok[1][0] != 'c' || !isdigit((unsigned char)tok[1][1]) || !isdigit((unsigned char)tok[1][2]) ||
            !isdigit((unsigned char)tok[1][3]) || !isdigit((unsigned char)tok[1][4])) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            say(why, why_n, "the model is not c + 4 digits (c5140)");
            return 1;
        }
        mdl = (unsigned)atoi(tok[1] + 1);
        t.model = mdl;
        if (!num(tok[2], &t.o[0]) || !num(tok[3], &t.o[1]) || !num(tok[4], &t.o[2])) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            say(why, why_n, "x y z are not finite numbers");
            return 1;
        }
        if (!num(tok[5], &t.sel_r) || !num(tok[6], &t.mark_r) || !(t.sel_r > 0.0f) || !(t.mark_r > 0.0f) || t.sel_r > HT_EW_DM_RMAX ||
            t.mark_r > HT_EW_DM_RMAX) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            say(why, why_n, "a radius is not in (0, 100] m");
            return 1;
        }
        if (strcmp(tok[7], "dry") != 0) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            say(why, why_n, "the mode is not 'dry'");
            return 1;
        }
        t.mode = HT_EW_DM_MODE_DRY;
        if (out->n >= HT_EW_DM_TARGETS) {
            out->n = 0;
            if (bad_line) *bad_line = line;
            say(why, why_n, "more than 64 targets");
            return 1;
        }
        out->t[out->n++] = t;
    }
    return 0;
}

int ht_ew_dm_in_block(const HtEwDmSet* s, uint32_t block) {
    int i;
    for (i = 0; s && i < s->n; ++i)
        if ((block & s->t[i].key_mask) == s->t[i].key) return 1;
    return 0;
}

unsigned ht_ew_dm_pick(const HtEwDmSet* s, uint32_t block, const BbChr* chr, size_t n, HtEwDm* out, unsigned* over) {
    unsigned c = 0, ov = 0;
    size_t k;
    memset(out->rec, 0, sizeof out->rec);
    for (k = 0; s && k < n; ++k) { /* chr_list order; each row once, with the first target line it matches */
        const BbChr* r = &chr[k];
        const HtEwDmTarget* hit = NULL;
        int i;
        if (r->is_player == 1) continue;
        for (i = 0; i < s->n && !hit; ++i) {
            const HtEwDmTarget* t = &s->t[i];
            float dx, dy, dz;
            if ((block & t->key_mask) != t->key || r->model != t->model) continue;
            dx = r->pos[0] - t->o[0];
            dy = r->pos[1] - t->o[1];
            dz = r->pos[2] - t->o[2];
            if (dx * dx + dy * dy + dz * dz < t->sel_r * t->sel_r) hit = t; /* NaN fails */
        }
        if (!hit) continue;
        if (c >= HT_EW_DM_MAX) {
            ++ov;
            continue;
        }
        out->rec[c].x = r->pos[0];
        out->rec[c].y = r->pos[1];
        out->rec[c].z = r->pos[2];
        out->rec[c].r = hit->mark_r;
        out->rec[c].mode = hit->mode;
        out->rec[c].model = r->model;
        out->rec[c].handle = r->handle;
        out->rec[c].pad = 0u;
        ++c;
    }
    out->count = c;
    if (over) *over = ov;
    return c;
}

static int count_of(const char* s, const char* pat, const char** first) {
    const size_t m = strlen(pat);
    int c = 0;
    const char* p = s;
    if (first) *first = NULL;
    while ((p = strstr(p, pat)) != NULL) {
        if (!c && first) *first = p;
        ++c;
        p += m;
    }
    return c;
}

static int vname_before(const char* start, const char* p, char* out, size_t n) {
    const char* q = p;
    size_t l;
    while (q > start && q[-1] >= '0' && q[-1] <= '9') --q;
    if (q == p || q == start || q[-1] != 'v') return 0;
    --q;
    l = (size_t)(p - q);
    if (l + 1 > n) return 0;
    memcpy(out, q, l);
    out[l] = 0;
    return 1;
}

static char* insert_at(const char* s, size_t n, size_t at, const char* with) {
    const size_t wl = strlen(with);
    char* o = (char*)malloc(n + wl + 1);
    if (!o) return NULL;
    memcpy(o, s, at);
    memcpy(o + at, with, wl);
    memcpy(o + at + wl, s + at, n - at + 1);
    return o;
}

static char* vs_block_bias(const char* e2) {
    static const char kAt[] = "cb2.Load(4u * (";
    const size_t al = sizeof(kAt) - 1, el = strlen(e2) + 3, n = sizeof(kVsBlock) - 1;
    const char* p = kVsBlock;
    char *o, *w;
    if (count_of(kVsBlock, kAt, NULL) != 3) return NULL;
    o = (char*)malloc(n + 3 * el + 1);
    if (!o) return NULL;
    w = o;
    for (;;) {
        const char* q = strstr(p, kAt);
        if (!q) break;
        memcpy(w, p, (size_t)(q - p) + al);
        w += (q - p) + al;
        memcpy(w, e2, el - 3);
        w += el - 3;
        memcpy(w, " + ", 3);
        w += 3;
        p = q + al;
    }
    memcpy(w, p, strlen(p) + 1);
    return o;
}

char* ht_ew_dm_vs(const char* src0, size_t n, char* why, size_t why_n) {
    char* s = (char*)malloc(n + 1);
    const char *fn, *mainp, *p20, *pb, *pst, *psel, *pp0, *pw;
    char vi[24], vb[24], vs0[24], vc[24], vs[24], vp[24], pat[160], line[160];
    char *t1, *t2;
    size_t at1, at2;
    int bias = 0;
    char b0[16] = "", e2[40] = "";
    if (!s) return NULL;
    memcpy(s, src0, n);
    s[n] = 0;
    if (strlen(s) != n) { say(why, why_n, "a NUL inside the text"); free(s); return NULL; }
    if (strstr(s, "ht_pb_") || strstr(s, "ht_dm_") || strstr(s, "bbhost.hlsli") || strstr(s, "ht_ew_")) {
        say(why, why_n, "already patched (ht_pb_ / ht_dm_ / ht_ew_ / bbhost.hlsli)"); free(s); return NULL;
    }
    if (count_of(s, "\nvoid lifted_main() {\n", &fn) != 1 || count_of(s, "\nStageOutput main(StageInput si) {\n", &mainp) != 1 || mainp < fn) {
        say(why, why_n, "lifted_main / main not exactly once (or main first)"); free(s); return NULL;
    }
    if (count_of(s, "] ByteAddressBuffer cb2;\n", NULL) != 1 || count_of(s, "] ByteAddressBuffer cb0;\n", NULL) != 1) {
        say(why, why_n, "cb0 / cb2 not declared exactly once"); free(s); return NULL;
    }
    if (count_of(s, " = 0u + 20u;\n", &p20) != 1 || p20 < fn || !vname_before(fn, p20, vi, sizeof vi)) {
        char e0[40], b2[16];
        bias = 0;
        if (ht_ew_bias_var(s, n, "cb0", b0, sizeof b0, e0, sizeof e0) && ht_ew_bias_var(s, n, "cb2", b2, sizeof b2, e2, sizeof e2)) {
            snprintf(pat, sizeof pat, " = %s + 20u;\n", b0);
            if (count_of(s, pat, &p20) == 1 && p20 >= fn && vname_before(fn, p20, vi, sizeof vi)) {
                snprintf(pat, sizeof pat, " = %s + v", b2); /* the game's own cb2 reads (at a row index): at its bias */
                if (count_of(s, pat, NULL) >= 1) bias = 1;
            }
        }
        if (!bias) { say(why, why_n, "'= 0u + 20u;' (cb0 dword 20) not exactly once in lifted_main"); free(s); return NULL; }
    }
    snprintf(pat, sizeof pat, " = cb0.Load(4u * %s);\n", vi);
    if (count_of(s, pat, &pb) != 1 || pb < p20 || !vname_before(fn, pb, vb, sizeof vb)) { say(why, why_n, "B's cb0 load not exactly once"); free(s); return NULL; }
    if (count_of(s, " = params.cb_stride[0].z;\n", &pst) != 1 || pst < fn || !vname_before(fn, pst, vs0, sizeof vs0)) {
        say(why, why_n, "params.cb_stride[0].z not read exactly once in lifted_main"); free(s); return NULL;
    }
    {
        const char* pc;
        if (count_of(s, " = spec98 != 0u;\n", &pc) != 1 || pc < fn || !vname_before(fn, pc, vc, sizeof vc)) { say(why, why_n, "spec98 test not exactly once"); free(s); return NULL; }
    }
    snprintf(pat, sizeof pat, " = select(%s, spec98, %s);\n", vc, vs0);
    if (count_of(s, pat, &psel) != 1 || !vname_before(fn, psel, vs, sizeof vs)) { say(why, why_n, "the stride select not exactly once"); free(s); return NULL; }
    snprintf(pat, sizeof pat, " = %s >> v", vs);
    if (count_of(s, pat, NULL) < 1) { say(why, why_n, "the stride is never shifted (>> 2) for cb2"); free(s); return NULL; }
    if (count_of(s, "\n    param0 = v", &pp0) != 1 || pp0 < psel || pp0 < pb || pp0 > mainp) { say(why, why_n, "'param0 = v..' not exactly once after B and the stride in lifted_main"); free(s); return NULL; }
    {
        const char* q = pp0 + strlen("\n    param0 = ");
        size_t l = 0;
        while (q[l] && q[l] != ';' && l + 1 < sizeof vp) { vp[l] = q[l]; ++l; }
        vp[l] = 0;
        if (q[l] != ';' || q[l + 1] != '\n' || vp[0] != 'v') { say(why, why_n, "param0's line is not 'param0 = v<N>;'"); free(s); return NULL; }
    }
    snprintf(pat, sizeof pat, "precise float4 %s = float4(", vp);
    if (count_of(s, pat, &pw) != 1) { say(why, why_n, "param0's float4 not built exactly once"); free(s); return NULL; }
    {
        const char* e = strchr(pw, '\n');
        const char* lit = e ? e - strlen(", 0.0f);") : NULL;
        if (!e || lit < pw || strncmp(lit, ", 0.0f);", strlen(", 0.0f);")) != 0) { say(why, why_n, "param0.w is not the literal 0.0f"); free(s); return NULL; }
    }
    if (count_of(s, "param0.w", NULL) != 0) { say(why, why_n, "param0.w already written"); free(s); return NULL; }
    at1 = (size_t)(fn - s) + 1u;
    at2 = (size_t)(pp0 - s) + strlen("\n    param0 = ") + strlen(vp) + 2u;
    snprintf(line, sizeof line, kVsLineFmt, vb, vs);
    t1 = insert_at(s, n, at2, line);
    free(s);
    if (!t1) return NULL;
    if (bias) {
        char* blk = vs_block_bias(e2);
        if (!blk) { free(t1); say(why, why_n, "internal: the block's cb2 reads not found 3 times"); return NULL; }
        t2 = insert_at(t1, strlen(t1), at1, blk);
        free(blk);
    } else {
        t2 = insert_at(t1, strlen(t1), at1, kVsBlock);
    }
    free(t1);
    if (why && why_n) snprintf(why, why_n, "B %s, stride %s, param0 %s%s", vb, vs, vp, bias ? ", cb bias" : "");
    return t2;
}

/* ---- the PS pieces ---- */
char* ht_ew_dm_ps(const char* text, char* why, size_t why_n) {
    const char *a1, *a2, *a3, *a4;
    char *t1, *t2, *t3, *t4;
    size_t o1, o2, o3, o4;
    if (!text) { say(why, why_n, "no text"); return NULL; }
    if (count_of(text, kP1At, &a1) != 1) { say(why, why_n, "P1's anchor (ht_ew_pre's doc line) not exactly once"); return NULL; }
    if (count_of(text, kP2At, &a2) != 1) { say(why, why_n, "P2's anchor (ht_ew_pre's Off return) not exactly once"); return NULL; }
    if (count_of(text, kP3At, &a3) != 1) { say(why, why_n, "P3's anchor (ht_ew_post's Tint branch) not exactly once"); return NULL; }
    if (count_of(text, kP4At, &a4) != 1) { say(why, why_n, "P4's anchor (ht_ew_pre's world position) not exactly once"); return NULL; }
    if (!(a1 < a2 && a2 < a4 && a4 < a3)) { say(why, why_n, "the anchors are not in the order P1 < P2 < P4 < P3"); return NULL; }
    if (count_of(text, "[[vk::location(0)]] float4 attr0 : IN0;", NULL) != 1 || count_of(text, "\nstatic float4 attr0;\n", NULL) != 1 ||
        count_of(text, "\n    attr0 = si.attr0;\n", NULL) != 1) {
        say(why, why_n, "attr0 is not the location-0 input copied once"); return NULL;
    }
    if (strstr(text, "ht_ew_md") || strstr(text, "ht_ew_mark") || strstr(text, "ht_pb_") || strstr(text, "hpf")) {
        say(why, why_n, "already has a mark piece"); return NULL;
    }
    o1 = (size_t)(a1 - text);
    o2 = (size_t)(a2 - text) + strlen(kP2AtHead);
    o3 = (size_t)(a3 - text);
    o4 = (size_t)(a4 - text) + strlen(kP4At);
    /* from the last insertion point to the first, so the earlier offsets stay valid */
    t3 = insert_at(text, strlen(text), o3, kP3);
    if (!t3) return NULL;
    t4 = insert_at(t3, strlen(t3), o4, kP4);
    free(t3);
    if (!t4) return NULL;
    t2 = insert_at(t4, strlen(t4), o2, kP2);
    free(t4);
    if (!t2) return NULL;
    t1 = insert_at(t2, strlen(t2), o1, kP1);
    free(t2);
    say(why, why_n, "P1 P2 P4 P3 in");
    return t1;
}

static char* cut_once(const char* s, const char* piece) {
    const char* p;
    const size_t n = strlen(s), m = strlen(piece);
    char* o;
    if (count_of(s, piece, &p) != 1) return NULL;
    o = (char*)malloc(n - m + 1);
    if (!o) return NULL;
    memcpy(o, s, (size_t)(p - s));
    memcpy(o + (p - s), p + m, n - (size_t)(p - s) - m + 1);
    return o;
}
char* ht_ew_dm_ps_strip(const char* text) {
    char *a, *b, *c, *d;
    if (!text) return NULL;
    a = cut_once(text, kP1);
    b = a ? cut_once(a, kP2) : NULL;
    c = b ? cut_once(b, kP3) : NULL;
    d = c ? cut_once(c, kP4) : NULL;
    free(a);
    free(b);
    free(c);
    return d;
}
