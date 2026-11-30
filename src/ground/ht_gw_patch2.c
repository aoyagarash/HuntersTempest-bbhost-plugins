/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Generic G-buffer pixel shader patch: inserts the include, the call and the pre/post hooks.
 */
#include "ht_gw_patch2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kBlockHead[] =
    "// ---- ht_ground_wet_debug: patch HTGW-DBG-2, inserted by the plugin (not the game's code) ----\n"
    "#include \"bbhost.hlsli\"\n";
static const char kBlockBody[] =
    "[[vk::ext_instruction(50, \"GLSL.std.450\")]] float ht_gw_fma(float a0, float a1, float a2);\n"
    "// Shader data (bbhost.hlsli byte offsets), written by the plugin each frame:\n"
    "//    0  float4  player x, y, z (world = MSB frame), ring radius in m (<= 0: 1 m)\n"
    "//   16  uint4   box count (clamped to 128), flags, 0, 0\n"
    "//               flags: bit0 on (0: the shader's own output, unchanged), bit1 boxes red,\n"
    "//               bit2 1 m grid, bit3 player ring, bit4 subtractive volume blue,\n"
    "//               bit5 boxes only on faces with |normal.y| > 0.7\n"
    "//   32  box i at 32 + 32*i: float4 (centre x, y, z, cos yaw), float4 (half x, half y, half z, sin yaw)\n"
    "//       centre = MSB bottom-centre + (0, h/2, 0); half = (w/2, h/2, d/2); half x < 0: subtractive\n"
    "//       box (|half x| is its half width). Local x = (cos, 0, -sin), local z = (sin, 0, cos).\n"
    "#define HT_GW_MAX_BOXES 128u\n"
    "static float3 ht_gw_world;  // absolute world position of this pixel\n"
    "static float  ht_gw_valid;  // 1 where clip w gave a finite position\n"
    "static float2 ht_gw_px;     // metres per pixel along world x and z (fwidth)\n"
    "static float  ht_gw_up;     // |face normal . y|\n"
    "float ht_gw_cb(uint dw) { return asfloat(HT_GW_CB.Load(4u * dw)); }\n"
    "// Before lifted_main (uniform control flow, before any demote / discard): world from\n"
    "// HT_GW_POS (PositionInView) and the scene cb's FC_MatrixInvViewProj (dwords 20-35, row r at\n"
    "// 20+4r), each row the fma chain the lifts form (w first, then z, y, x).\n"
    "// 0.5.7.1 (A', the stripes far from the origin): relative to the eye e = the same cb's dwords 183 / 187 / 191 (the game's\n"
    "// own reads): row'_i = row_i - e_i row_3 (one fma per element), world = e + (row'_i . P) / (row_3 . P); the face normal and\n"
    "// the pixel size from ddx / ddy of that relative part. No large products cancel per pixel any more (0.5.7: 6-40 mm at m36).\n"
    "void ht_gw_pre() {\n"
    "    precise float4 p = HT_GW_POS;\n"
    "    precise float3 e = float3(ht_gw_cb(183u), ht_gw_cb(187u), ht_gw_cb(191u));  // 0.5.7.1: the eye, as the game reads it\n"
    "    precise float hx = ht_gw_fma(ht_gw_fma(-e.x, ht_gw_cb(32u), ht_gw_cb(20u)), p.x, ht_gw_fma(ht_gw_fma(-e.x, ht_gw_cb(33u), ht_gw_cb(21u)), p.y, ht_gw_fma(ht_gw_fma(-e.x, ht_gw_cb(34u), ht_gw_cb(22u)), p.z, ht_gw_fma(-e.x, ht_gw_cb(35u), ht_gw_cb(23u)) * p.w)));\n"
    "    precise float hy = ht_gw_fma(ht_gw_fma(-e.y, ht_gw_cb(32u), ht_gw_cb(24u)), p.x, ht_gw_fma(ht_gw_fma(-e.y, ht_gw_cb(33u), ht_gw_cb(25u)), p.y, ht_gw_fma(ht_gw_fma(-e.y, ht_gw_cb(34u), ht_gw_cb(26u)), p.z, ht_gw_fma(-e.y, ht_gw_cb(35u), ht_gw_cb(27u)) * p.w)));\n"
    "    precise float hz = ht_gw_fma(ht_gw_fma(-e.z, ht_gw_cb(32u), ht_gw_cb(28u)), p.x, ht_gw_fma(ht_gw_fma(-e.z, ht_gw_cb(33u), ht_gw_cb(29u)), p.y, ht_gw_fma(ht_gw_fma(-e.z, ht_gw_cb(34u), ht_gw_cb(30u)), p.z, ht_gw_fma(-e.z, ht_gw_cb(35u), ht_gw_cb(31u)) * p.w)));\n"
    "    precise float hw = ht_gw_fma(ht_gw_cb(32u), p.x, ht_gw_fma(ht_gw_cb(33u), p.y, ht_gw_fma(ht_gw_cb(34u), p.z, ht_gw_cb(35u) * p.w)));\n"
    "    precise float rw = 1.0f / hw;\n"
    "    precise float3 r = float3(hx * rw, hy * rw, hz * rw);  // 0.5.7.1: world - e (row' . P / hw)\n"
    "    precise float3 w = e + r;\n"
    "    ht_gw_world = w;\n"
    "    ht_gw_valid = (abs(w.x) < 1.0e6f && abs(w.y) < 1.0e6f && abs(w.z) < 1.0e6f) ? 1.0f : 0.0f;  // NaN and inf fail\n"
    "    float3 dx = ddx(r);  // 0.5.7.1: of the eye-relative part (e is the same for every pixel)\n"
    "    float3 dy = ddy(r);\n"
    "    ht_gw_px = abs(float2(dx.x, dx.z)) + abs(float2(dy.x, dy.z));\n"
    "    float3 n = cross(dx, dy);\n"
    "    float nl = length(n);\n"
    "    ht_gw_up = nl > 0.0f ? abs(n.y) / nl : 0.0f;\n"
    "}\n"
    "bool ht_gw_in_box(float3 w, float4 a, float4 b) {\n"
    "    float3 d = w - a.xyz;\n"
    "    float u = a.w * d.x - b.w * d.z;  // along local x (cos, 0, -sin)\n"
    "    float v = b.w * d.x + a.w * d.z;  // along local z (sin, 0, cos)\n"
    "    return abs(u) <= abs(b.x) && abs(d.y) <= b.y && abs(v) <= b.z;\n"
    "}\n"
    "// After lifted_main: debug colours on mrt2 (albedo) rgb only; mrt2.a and the other targets untouched.\n"
    "void ht_gw_post() {\n"
    "    uint4 hdr = bb_data_uint4(16u);\n"
    "    uint flags = hdr.y;\n"
    "    if ((flags & 1u) == 0u || ht_gw_valid == 0.0f) return;\n"
    "    float3 w = ht_gw_world;\n"
    "    float3 col = mrt2.rgb;\n"
    "    if ((flags & 2u) != 0u && ((flags & 32u) == 0u || ht_gw_up > 0.7f)) {\n"
    "        uint n = min(hdr.x, HT_GW_MAX_BOXES);\n"
    "        bool add = false;\n"
    "        bool sub = false;\n"
    "        [loop] for (uint i = 0u; i < n; ++i) {\n"
    "            float4 a = bb_data_float4(32u + 32u * i);\n"
    "            float4 b = bb_data_float4(48u + 32u * i);\n"
    "            if (ht_gw_in_box(w, a, b)) {\n"
    "                if (b.x < 0.0f) sub = true; else add = true;\n"
    "            }\n"
    "        }\n"
    "        if (add && !sub) col = lerp(col, float3(1.0f, 0.04f, 0.04f), 0.65f);\n"
    "        else if (sub && (flags & 16u) != 0u) col = lerp(col, float3(0.10f, 0.30f, 1.0f), 0.5f);\n"
    "    }\n"
    "    if ((flags & 4u) != 0u) {\n"
    "        float2 f = abs(frac(w.xz + 0.5f) - 0.5f);              // m to the nearest whole metre (x, z)\n"
    "        float2 t = max(ht_gw_px * 0.75f, 0.006f);               // ~1.5 px wide, at least 12 mm\n"
    "        float2 g = saturate(1.0f - f / t) * saturate(2.0f - 8.0f * ht_gw_px);  // fades out below 8 px per m\n"
    "        col *= 1.0f - 0.8f * max(g.x, g.y);\n"
    "    }\n"
    "    if ((flags & 8u) != 0u) {\n"
    "        float4 pl = bb_data_float4(0u);\n"
    "        float R = pl.w > 0.0f ? pl.w : 1.0f;\n"
    "        float r = length(w.xz - pl.xz);\n"
    "        float t = max(max(ht_gw_px.x, ht_gw_px.y), 0.02f);     // ~2 px wide, at least 4 cm\n"
    "        float ring = saturate(1.0f - abs(r - R) / t) * (abs(w.y - pl.y) <= 2.0f ? 1.0f : 0.0f);\n"
    "        col = lerp(col, float3(1.0f, 0.85f, 0.0f), ring);\n"
    "    }\n"
    "    mrt2.rgb = col;\n"
    "}\n"
    "#undef HT_GW_POS\n"
    "#undef HT_GW_CB\n"
    "// ---- end of patch HTGW-DBG-2 ----\n"
    "\n";
static const char kPre[] = "    ht_gw_pre();\n";
static const char kLeafPre[] =
    "// 1.1.0-L2 LEAF: world position from frame_info (inv_view_proj at 4480), not from a cb. The plugin writes every frame:\n"
    "//   4480..4543  BbFrameInfo.now.inv_view_proj, column-major (element [4c + r] at 4480 + 4 (4c + r)): bbhost's clip -> world times w\n"
    "//   4544        float4 (eye x, y, z = BbFrameInfo.now.camera.position, valid: 1 = a camera known, 0 = none: the game's look)\n"
    "// The game's clip y is up (its G-buffer viewport has a negative height); bbhost's clip y is down (proj[5] = -1 / tan_y):\n"
    "// P = (x, -y, z, w). Relative to the eye e as HTGW-DBG-2's A': row'_i = row_i - e_i row_3, world = e + (row'_i . P) / (row_3 . P).\n"
    "void ht_gw_pre() {\n"
    "    precise float4 p = HT_GW_POS;\n"
    "    p.y = -p.y;\n"
    "    float4 c0 = bb_data_float4(4480u);  // column 0: rows 0..3\n"
    "    float4 c1 = bb_data_float4(4496u);\n"
    "    float4 c2 = bb_data_float4(4512u);\n"
    "    float4 c3 = bb_data_float4(4528u);\n"
    "    float4 ev = bb_data_float4(4544u);  // the eye, valid\n"
    "    precise float3 e = ev.xyz;\n"
    "    precise float hx = ht_gw_fma(ht_gw_fma(-e.x, c0.w, c0.x), p.x, ht_gw_fma(ht_gw_fma(-e.x, c1.w, c1.x), p.y, ht_gw_fma(ht_gw_fma(-e.x, c2.w, c2.x), p.z, ht_gw_fma(-e.x, c3.w, c3.x) * p.w)));\n"
    "    precise float hy = ht_gw_fma(ht_gw_fma(-e.y, c0.w, c0.y), p.x, ht_gw_fma(ht_gw_fma(-e.y, c1.w, c1.y), p.y, ht_gw_fma(ht_gw_fma(-e.y, c2.w, c2.y), p.z, ht_gw_fma(-e.y, c3.w, c3.y) * p.w)));\n"
    "    precise float hz = ht_gw_fma(ht_gw_fma(-e.z, c0.w, c0.z), p.x, ht_gw_fma(ht_gw_fma(-e.z, c1.w, c1.z), p.y, ht_gw_fma(ht_gw_fma(-e.z, c2.w, c2.z), p.z, ht_gw_fma(-e.z, c3.w, c3.z) * p.w)));\n"
    "    precise float hw = ht_gw_fma(c0.w, p.x, ht_gw_fma(c1.w, p.y, ht_gw_fma(c2.w, p.z, c3.w * p.w)));\n"
    "    precise float rw = 1.0f / hw;\n"
    "    precise float3 r = float3(hx * rw, hy * rw, hz * rw);  // world - e\n"
    "    precise float3 w = e + r;\n"
    "    ht_gw_world = w;\n"
    "    ht_gw_valid = (ev.w > 0.5f && abs(w.x) < 1.0e6f && abs(w.y) < 1.0e6f && abs(w.z) < 1.0e6f) ? 1.0f : 0.0f;  // NaN and inf fail\n"
    "    float3 dx = ddx(r);\n"
    "    float3 dy = ddy(r);\n"
    "    ht_gw_px = abs(float2(dx.x, dx.z)) + abs(float2(dy.x, dy.z));\n"
    "    float3 n = cross(dx, dy);\n"
    "    float nl = length(n);\n"
    "    ht_gw_up = nl > 0.0f ? abs(n.y) / nl : 0.0f;\n"
    "}\n";
static const char kCbFn[] = "float ht_gw_cb(uint dw) {";
static const char kInBox[] = "bool ht_gw_in_box(";
static const char kCbLine[] = "float ht_gw_cb(uint dw) { return asfloat(HT_GW_CB.Load(4u * dw)); }\n";
static const char kCbLineBiasFmt[] =
    "float ht_gw_cb(uint dw) { return asfloat(HT_GW_CB.Load(4u * (%s + dw))); }  // fix3: + the cb's dword bias, as the game's reads\n";

static const char kPost[] = "    ht_gw_post();\n";

#define HT_GW_NAME_MAX 32

/* occurrences of the NUL-terminated `pat` in [s, s+n); the first one's offset in *first */
static int count_of(const char* s, size_t n, const char* pat, size_t* first) {
    const size_t m = strlen(pat);
    int c = 0;
    size_t i;
    if (!m || m > n) return 0;
    for (i = 0; i + m <= n; ++i) {
        if (s[i] == pat[0] && memcmp(s + i, pat, m) == 0) {
            if (!c && first) *first = i;
            ++c;
        }
    }
    return c;
}

/* a plain HLSL identifier, not one of ours, at most HT_GW_NAME_MAX - 1 characters */
static int good_name(const char* s) {
    size_t i, n;
    if (!s) return 0;
    n = strlen(s);
    if (!n || n >= HT_GW_NAME_MAX) return 0;
    for (i = 0; i < n; ++i) {
        const char c = s[i];
        const int alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        const int digit = c >= '0' && c <= '9';
        if (!(alpha || (digit && i > 0))) return 0;
    }
    if (!strncmp(s, "ht_gw_", 6) || !strncmp(s, "HT_GW_", 6)) return 0;
    return 1;
}

static int s1_count_at(const char* s, size_t n, const char* cb, const char* base, int k) {
    char head[64], mid[64];
    size_t i, hl, ml;
    int c = 0;
    snprintf(head, sizeof(head), " = %s + %du;\n    uint v", base, k);
    snprintf(mid, sizeof(mid), " = %s.Load(4u * v", cb);
    hl = strlen(head);
    ml = strlen(mid);
    for (i = 0; i + hl <= n; ++i) {
        size_t a0, a1, j, e, al;
        if (memcmp(s + i, head, hl) != 0) continue;
        a1 = i;
        a0 = i;
        while (a0 > 0 && s[a0 - 1] >= '0' && s[a0 - 1] <= '9') --a0;
        if (a0 == a1 || a0 < 11 || memcmp(s + a0 - 11, "\n    uint v", 11) != 0) continue;
        j = i + hl;
        while (j < n && s[j] >= '0' && s[j] <= '9') ++j;
        if (j == i + hl) continue;
        al = a1 - a0;
        if (j + ml + al + 3 > n || memcmp(s + j, mid, ml) != 0) continue;
        e = j + ml;
        if (memcmp(s + e, s + a0, al) != 0 || memcmp(s + e + al, ");\n", 3) != 0) continue;
        ++c;
    }
    return c;
}
static int s1_count(const char* s, size_t n, const char* cb, int k) { return s1_count_at(s, n, cb, "0u", k); }

static int bias_var(const char* s, size_t n, const char* cb, char* var, size_t var_n, char* expr, size_t expr_n) {
    char tail[64];
    const char head[] = "\n    uint v";
    const size_t hl = sizeof(head) - 1;
    size_t i, tl, hits = 0;
    int K = 0;
    const char* p;
    if (!cb || cb[0] != 'c' || cb[1] != 'b' || !cb[2]) return 0;
    for (p = cb + 2; *p; ++p) {
        if (*p < '0' || *p > '9' || K > 99) return 0;
        K = K * 10 + (*p - '0');
    }
    if (K > 15) return 0; /* cb_bias_dw is uint4[4]: buffers 0..15 */
    snprintf(expr, expr_n, "params.cb_bias_dw[%d].%c", K >> 2, "xyzw"[K & 3]);
    snprintf(tail, sizeof tail, " = %s;\n", expr);
    tl = strlen(tail);
    for (i = 0; i + hl < n; ++i) {
        size_t j = i + hl, L;
        if (memcmp(s + i, head, hl) != 0) continue;
        while (j < n && s[j] >= '0' && s[j] <= '9' && j - (i + hl) < 9) ++j;
        if (j == i + hl || j + tl > n || memcmp(s + j, tail, tl) != 0) continue;
        L = j - (i + hl - 1);
        if (++hits == 1) {
            if (L + 1 > var_n) return 0;
            memcpy(var, s + i + hl - 1, L);
            var[L] = 0;
        }
    }
    return hits == 1;
}

#define FAIL(...)                                          \
    do {                                                   \
        if (why && why_n) snprintf(why, why_n, __VA_ARGS__); \
        return NULL;                                       \
    } while (0)

static char* patch2_impl(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why,
                         size_t why_n, int s1, int fi) {
    enum { kAnchors = 14 };
    char t[kAnchors][96];
    const char* id[kAnchors] = {"A_FUNC",     "A_CALL",      "A_CALL_ANY", "A_MAIN",     "A_COPY_POS",
                                "A_DECL_POS", "A_IN_POS",    "A_DECL_CB",  "A_DECL_MRT2", "A_OUT_MRT2",
                                "A_SO_MRT2",  "N_INCLUDE",   "N_OURS_LOWER", "N_OURS_UPPER"};
    const int want[kAnchors] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0};
    size_t at[kAnchors];
    char defs[2 * HT_GW_NAME_MAX + 48];
    size_t k, hl, dl, bl, pl, ql, f, c, ce, all, bpa = 0, bpb = 0;
    char* out;
    char* w;
    int bias = 0;
    char bvar[16] = "", bexpr[40] = "", cbline_bias[200] = "";
    if (why && why_n) why[0] = 0;
    if (!good_name(attr)) FAIL("attr: \"%s\" is not a plain identifier", attr ? attr : "(null)");
    if (!good_name(cb)) FAIL("cb: \"%s\" is not a plain identifier", cb ? cb : "(null)");
    if (!src || !n) FAIL("empty text");
    if (memchr(src, '\r', n)) FAIL("CR in the text (the anchors are LF only)");
    if (memchr(src, 0, n)) FAIL("NUL inside the text");
    if (header) {
        const size_t L = strlen(header);
        if (n < L + 1 || memcmp(src, header, L) != 0 || src[L] != '\n')
            FAIL("header: the first line is not \"%s\"", header);
    }
    snprintf(t[0], sizeof t[0], "\nvoid lifted_main() {\n");
    snprintf(t[1], sizeof t[1], "\n    lifted_main();\n");
    snprintf(t[2], sizeof t[2], "lifted_main();");
    snprintf(t[3], sizeof t[3], "\nStageOutput main(StageInput si) {\n");
    snprintf(t[4], sizeof t[4], "\n    %s = si.%s;\n", attr, attr);
    snprintf(t[5], sizeof t[5], "\nstatic float4 %s;\n", attr);
    snprintf(t[6], sizeof t[6], "]] float4 %s : IN", attr);
    snprintf(t[7], sizeof t[7], "] ByteAddressBuffer %s;\n", cb);
    snprintf(t[8], sizeof t[8], "\nstatic float4 mrt2;\n");
    snprintf(t[9], sizeof t[9], "[[vk::location(2)]] float4 mrt2 : SV_Target2;\n");
    snprintf(t[10], sizeof t[10], "\n    so.mrt2 = mrt2;\n");
    snprintf(t[11], sizeof t[11], "bbhost.hlsli");
    snprintf(t[12], sizeof t[12], "ht_gw_");
    snprintf(t[13], sizeof t[13], "HT_GW_");
    for (k = 0; k < kAnchors; ++k) {
        size_t first = 0;
        const int got = count_of(src, n, t[k], &first);
        if (got != want[k]) FAIL("%s: occurs %d times, want %d", id[k], got, want[k]);
        at[k] = first;
    }
    {
        char use[HT_GW_NAME_MAX + 8];
        snprintf(use, sizeof use, " = %s;\n", attr);
        if (count_of(src, n, use, NULL) < 1) FAIL("A_USE_POS: lifted_main never reads %s", attr);
    }
    if (!(at[7] < at[0] && at[5] < at[0] && at[8] < at[0] && at[6] < at[0] && at[9] < at[0]))
        FAIL("order: a declaration comes after lifted_main");
    if (!(at[0] < at[3] && at[3] < at[4] && at[4] < at[1] && at[1] < at[10]))
        FAIL("order: lifted_main / main / %s copy / call / so.mrt2 out of order", attr);
    if (at[2] != at[1] + 5) FAIL("A_CALL: the only lifted_main(); is not main's call line");
    {
        int bad = 0, bad_eye = 0;
        for (k = 20; s1 && !bad && k <= 35; ++k)
            if (s1_count(src, n, cb, (int)k) < 1) bad = (int)k;
        for (k = 183; s1 && !bad && k <= 191; k += 4)
            if (s1_count(src, n, cb, (int)k) < 1) bad = (int)k, bad_eye = 1;
        if (bad) {
            if (!bias_var(src, n, cb, bvar, sizeof bvar, bexpr, sizeof bexpr)) {
                if (bad_eye) FAIL("S1: %s dword %d (the eye) is never loaded with the plain address", cb, bad);
                FAIL("S1: %s dword %d is never loaded with the plain address", cb, bad);
            }
            for (k = 20; k <= 35; ++k)
                if (s1_count_at(src, n, cb, bvar, (int)k) < 1)
                    FAIL("S1: %s dword %d is loaded neither with the plain address nor with its bias %s (%s)", cb, (int)k, bvar, bexpr);
            for (k = 183; k <= 191; k += 4)
                if (s1_count_at(src, n, cb, bvar, (int)k) < 1)
                    FAIL("S1: %s dword %d (the eye) is loaded neither with the plain address nor with its bias %s (%s)", cb, (int)k, bvar, bexpr);
            bias = 1;
        } else if (!s1 && !fi && bias_var(src, n, cb, bvar, sizeof bvar, bexpr, sizeof bexpr)) {
            bias = 1;
        }
    }
    if (bias) {
        snprintf(cbline_bias, sizeof cbline_bias, kCbLineBiasFmt, bexpr);
        if (!strstr(kBlockBody, kCbLine) || strstr(strstr(kBlockBody, kCbLine) + 1, kCbLine)) FAIL("internal: the body's ht_gw_cb line not found once");
    }
    snprintf(defs, sizeof defs, "#define HT_GW_POS %s\n#define HT_GW_CB %s\n", attr, cb);
    hl = sizeof(kBlockHead) - 1;
    dl = strlen(defs);
    bl = sizeof(kBlockBody) - 1;
    {
        const char* a = strstr(kBlockBody, kCbFn);
        const char* b = a ? strstr(a, kInBox) : NULL;
        if (!a || !b || strstr(a + 1, kCbFn) || strstr(b + 1, kInBox)) FAIL("internal: the body's ht_gw_cb / ht_gw_in_box not found once");
        bpa = (size_t)(a - kBlockBody);
        bpb = (size_t)(b - kBlockBody);
        if (fi) bl = bpa + (sizeof(kLeafPre) - 1) + (bl - bpb);
    }
    pl = sizeof(kPre) - 1;
    ql = sizeof(kPost) - 1;
    f = at[0] + 1;
    c = at[1] + 1;
    ce = c + strlen("    lifted_main();\n"); /* after it */
    all = n + hl + dl + bl + pl + ql + 1 + (bias ? strlen(cbline_bias) : 0);
    out = (char*)malloc(all);
    if (!out) FAIL("out of memory");
    w = out;
    memcpy(w, src, f); w += f;
    memcpy(w, kBlockHead, hl); w += hl;
    memcpy(w, defs, dl); w += dl;
    if (!fi && bias) {
        const size_t ca = (size_t)(strstr(kBlockBody, kCbLine) - kBlockBody), cll = sizeof(kCbLine) - 1, bll = strlen(cbline_bias);
        memcpy(w, kBlockBody, ca); w += ca;
        memcpy(w, cbline_bias, bll); w += bll;
        memcpy(w, kBlockBody + ca + cll, bl - ca - cll); w += bl - ca - cll;
    } else if (!fi) {
        memcpy(w, kBlockBody, bl); w += bl;
    } else {
        memcpy(w, kBlockBody, bpa); w += bpa;
        memcpy(w, kLeafPre, sizeof(kLeafPre) - 1); w += sizeof(kLeafPre) - 1;
        memcpy(w, kBlockBody + bpb, sizeof(kBlockBody) - 1 - bpb); w += sizeof(kBlockBody) - 1 - bpb;
    }
    memcpy(w, src + f, c - f); w += c - f;
    memcpy(w, kPre, pl); w += pl;
    memcpy(w, src + c, ce - c); w += ce - c;
    memcpy(w, kPost, ql); w += ql;
    memcpy(w, src + ce, n - ce); w += n - ce;
    *w = 0;
    /* self-check of the result: one include, one call, one pre, one post */
    {
        const size_t m = (size_t)(w - out);
        if (count_of(out, m, "#include \"bbhost.hlsli\"\n", NULL) != 1 || count_of(out, m, "lifted_main();", NULL) != 1 ||
            count_of(out, m, "\n    ht_gw_pre();\n    lifted_main();\n    ht_gw_post();\n", NULL) != 1 ||
            (fi && (count_of(out, m, "ht_gw_cb(", NULL) != 0 || count_of(out, m, "HT_GW_CB.", NULL) != 0 ||
                    count_of(out, m, "bb_data_float4(4480u)", NULL) != 1)) ||
            (bias && (count_of(out, m, cbline_bias, NULL) != 1 || count_of(out, m, "HT_GW_CB.Load(", NULL) != 1 ||
                      count_of(out, m, kCbLine, NULL) != 0))) {
            free(out);
            FAIL("self-check of the patched text failed");
        }
    }
    return out;
}

char* ht_gw_patch2(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why,
                   size_t why_n) {
    return patch2_impl(src, n, attr, cb, header, why, why_n, 1, 0);
}

char* ht_gw_patch2_leaf(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why,
                        size_t why_n) {
    return patch2_impl(src, n, attr, cb, header, why, why_n, 0, 0);
}

char* ht_gw_patch2_leaf_fi(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why,
                           size_t why_n) {
    return patch2_impl(src, n, attr, cb, header, why, why_n, 0, 1);
}
