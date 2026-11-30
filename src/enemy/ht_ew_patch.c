/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - The wet-look shader patch for character and object pixel shaders.
 */
#include "ht_ew_patch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kHead[] =
    "// ---- ht_enemy_wet_debug: patch HTGW-CHR-5, inserted by the plugin (not the game's code) ----\n"
    "#include \"bbhost.hlsli\"\n";
static const char kBody[] =
    "[[vk::ext_instruction(50, \"GLSL.std.450\")]] float ht_ew_fma(float a0, float a1, float a2);\n"
    "// Shader data (bbhost.hlsli byte offsets; ht_enemy_wet_debug's own, layout 2), written by the plugin once a frame:\n"
    "//     0  uint4   box count (<= 128), flags (bit0: the player capsule is valid), view (0 Off, 1 Tint, 2 Wet), layout 2\n"
    "//    16  float4  W (the area's wetness 0..1), PR (paint gloss R), PG (paint G), dark k\n"
    "//    32  box i at 32 + 32 i: float4 (centre x, y, z, cos yaw), float4 (half x - negative: subtractive -, half y, half z,\n"
    "//        sin yaw): ground-wet 0.5.5's rows\n"
    "//  4128  float4  player capsule: feet x, y, z, inner radius;  4144: inner height, radial margin, height margin, box edge\n"
    "//  4160  float4  post rows: gloss target, F0 target, baked-specular boost kB; Tint strength\n"
    "// Per pixel w = W (1 - box(p)) (1 - player(p)); box(p) = ground-wet 0.5.5's test of HT's rain-stop boxes.\n"
    "// G-buffer: mrt1.x gloss, mrt2.rgb albedo, mrt3.rgb = sqrt(F0), mrt5.rgb baked specular. HT_EW_PAINT rows write only\n"
    "// mrt2.rgb here: the game's own paint math draws the wet gloss, F0 and reflections from the raised paint gloss.\n"
    "#define HT_EW_MAX_BOXES 128u\n"
    "static float3 ht_ew_world;  // absolute world position of this pixel (MSB frame, y up)\n"
    "static float  ht_ew_valid;  // 1 where clip w gave a finite position\n"
    "static float  ht_ew_w;      // Wet: this pixel's w (0 in Off and Tint, where it is dry, under an HT box, on the player)\n"
    "static float  ht_ew_tw;     // Tint: the weight (0.35 dry .. 1 wet, x (1 - player))\n"
    "static float  ht_ew_ts;     // Tint: 1 under an HT box (box(p) > 0.5): orange\n"
    "static float  ht_ew_dg;     // paint rows: what ht_ew_paint added to the paint gloss (Pg'.x - Pg.x)\n"
    "static float  ht_ew_dk;     // paint rows: the darkening weight saturate((Pg'.x - Pg.x) / PR)\n"
    "static float  ht_ew_k;      // paint rows: the material's k (cb dword 24) the game's paint math used (insertion E); else 1\n"
    "static float  ht_ew_df;     // paint rows: what ht_ew_paint added to the paint F0 term (Pg'.y^2 - Pg.y^2)\n"
    "float ht_ew_cb(uint dw) { return asfloat(HT_EW_CB.Load(4u * dw)); }\n"
    "// The soft vertical cylinder of world point p: a = (feet x, y, z, inner radius), h = inner height, m = (radial, height margin).\n"
    "float ht_ew_soft(float3 p, float4 a, float h, float2 m) {\n"
    "    float kr = saturate((a.w + m.x - length(p.xz - a.xz)) / m.x);\n"
    "    float kb = saturate((p.y - a.y + m.y) / m.y);\n"
    "    float kt = saturate((a.y + h + m.y - p.y) / m.y);\n"
    "    return kr * kb * kt;\n"
    "}\n"
    "// Before lifted_main. Off (and Wet where W is 0): nothing. Else the world from HT_EW_POS (PositionInView) and the scene cb's\n"
    "// FC_MatrixInvViewProj (dwords 20-35, row r at 20+4r), each row the fma chain the lifts form (w first, then z, y, x): patch\n"
    "// HTGW-DBG-2's lines; then w and the Tint weights.\n"
    "void ht_ew_pre() {\n"
    "    ht_ew_valid = 0.0f;\n"
    "    ht_ew_w = 0.0f;\n"
    "    ht_ew_tw = 0.0f;\n"
    "    ht_ew_ts = 0.0f;\n"
    "    ht_ew_dg = 0.0f;\n"
    "    ht_ew_dk = 0.0f;\n"
    "    ht_ew_k = 1.0f;\n"
    "    ht_ew_df = 0.0f;\n"
    "    uint4 hdr = bb_data_uint4(0u);\n"
    "    if (hdr.z == 0u) return;\n"
    "    float4 k0 = bb_data_float4(16u);\n"
    "    if (hdr.z != 1u && k0.x <= 0.0f) return;\n"
    "    precise float4 p = HT_EW_POS;\n"
    "    precise float hx = ht_ew_fma(ht_ew_cb(20u), p.x, ht_ew_fma(ht_ew_cb(21u), p.y, ht_ew_fma(ht_ew_cb(22u), p.z, ht_ew_cb(23u) * p.w)));\n"
    "    precise float hy = ht_ew_fma(ht_ew_cb(24u), p.x, ht_ew_fma(ht_ew_cb(25u), p.y, ht_ew_fma(ht_ew_cb(26u), p.z, ht_ew_cb(27u) * p.w)));\n"
    "    precise float hz = ht_ew_fma(ht_ew_cb(28u), p.x, ht_ew_fma(ht_ew_cb(29u), p.y, ht_ew_fma(ht_ew_cb(30u), p.z, ht_ew_cb(31u) * p.w)));\n"
    "    precise float hw = ht_ew_fma(ht_ew_cb(32u), p.x, ht_ew_fma(ht_ew_cb(33u), p.y, ht_ew_fma(ht_ew_cb(34u), p.z, ht_ew_cb(35u) * p.w)));\n"
    "    precise float rw = 1.0f / hw;\n"
    "    precise float3 w = float3(hx * rw, hy * rw, hz * rw);\n"
    "    ht_ew_world = w;\n"
    "    ht_ew_valid = (abs(w.x) < 1.0e6f && abs(w.y) < 1.0e6f && abs(w.z) < 1.0e6f) ? 1.0f : 0.0f;  // NaN and inf fail\n"
    "    if (ht_ew_valid == 0.0f) return;\n"
    "    float4 pa = bb_data_float4(4128u);\n"
    "    float4 eb = bb_data_float4(4144u);                         // player height, margins; the soft box edge\n"
    "    float ex = 0.0f;\n"
    "    if ((hdr.y & 1u) != 0u) {\n"
    "        ex = ht_ew_soft(ht_ew_world, pa, eb.x, max(eb.yz, float2(0.01f, 0.01f)));\n"
    "    }\n"
    "    float keep = 1.0f - ex;\n"
    "    if (keep <= 0.0f) return;                                  // the player: HT's own wetness, untouched\n"
    "    uint nb = min(hdr.x, HT_EW_MAX_BOXES);\n"
    "    float edge = max(eb.w, 0.01f);\n"
    "    float dry = 0.0f;\n"
    "    float sub = 0.0f;\n"
    "    [loop] for (uint i = 0u; i < nb; ++i) {\n"
    "        float4 a = bb_data_float4(32u + 32u * i);\n"
    "        float4 b = bb_data_float4(48u + 32u * i);\n"
    "        float3 d = ht_ew_world - a.xyz;\n"
    "        if (abs(d.y) > b.y) continue;                          // height: hard, as the game's region test\n"
    "        float u = a.w * d.x - b.w * d.z;                       // local x (cos, 0, -sin)\n"
    "        float v = b.w * d.x + a.w * d.z;                       // local z (sin, 0, cos)\n"
    "        float s = saturate(1.0f - max(abs(u) - abs(b.x), abs(v) - b.z) / edge);  // 1 inside, 0 at edge outside (0.3.1: no seam where boxes touch)\n"
    "        if (b.x < 0.0f) sub = max(sub, s); else dry = max(dry, s);\n"
    "    }\n"
    "    float bx = dry * (1.0f - sub);                             // box(p): the subtractive box cancels the dryness\n"
    "    float wa = saturate(k0.x);\n"
    "    if (hdr.z == 1u) {\n"
    "        if (bx > 0.5f) {\n"
    "            ht_ew_ts = 1.0f;\n"
    "            ht_ew_tw = keep * (0.35f + 0.65f * wa);\n"
    "        } else {\n"
    "            ht_ew_tw = keep * (0.35f + 0.65f * wa * (1.0f - bx));\n"
    "        }\n"
    "        return;\n"
    "    }\n"
    "    ht_ew_w = wa * (1.0f - bx) * keep;\n"
    "}\n"
    "// Paint rows: called once in lifted_main right after the paint-gloss sample (insertion D): Pg' = max(Pg, w (PR, PG)).\n"
    "float4 ht_ew_paint(float4 pg) {\n"
    "    if (ht_ew_w <= 0.0f) return pg;                            // Off, Tint, dry, under a box, the player: bit for bit\n"
    "    float4 k0 = bb_data_float4(16u);\n"
    "    float r = max(pg.x, ht_ew_w * k0.y);                       // max: a higher blood gloss or HT's own wet paint stays\n"
    "    ht_ew_dg = r - pg.x;\n"
    "    ht_ew_dk = saturate(ht_ew_dg / max(k0.y, 1.0e-3f));\n"
    "    pg.x = r;\n"
    "    float y = max(pg.y, ht_ew_w * k0.z);\n"
    "    ht_ew_df = y * y - pg.y * pg.y;                            // e003: the F0 term's raise (the game squares Pg.y)\n"
    "    pg.y = y;\n"
    "    return pg;\n"
    "}\n"
    "// After lifted_main. Off: returns at once.\n"
    "void ht_ew_post() {\n"
    "    uint4 hdr = bb_data_uint4(0u);\n"
    "    if (hdr.z == 0u) return;\n"
    "    float4 kp = bb_data_float4(4160u);\n"
    "    if (hdr.z == 1u) {\n"
    "        if (ht_ew_tw <= 0.0f) return;\n"
    "        float3 tc = float3(0.0f, 1.0f, 1.0f);\n"
    "        if (ht_ew_ts > 0.5f) {\n"
    "            tc = float3(1.0f, 0.55f, 0.0f);\n"
    "        }\n"
    "        mrt2.rgb = lerp(mrt2.rgb, tc, kp.w * ht_ew_tw);\n"
    "        return;\n"
    "    }\n"
    "    float4 k0 = bb_data_float4(16u);\n"
    "#ifdef HT_EW_PAINT\n"
    "    if (ht_ew_dk <= 0.0f) return;\n"
    "    float kk = saturate(ht_ew_k);                              // the share of the raise the game's math passed on\n"
    "    float g0 = mrt1.x - kk * ht_ew_dg;                         // the gloss the game would have drawn without the raise\n"
    "    float3 f0 = mrt3.rgb * mrt3.rgb;\n"
    "    float phi = saturate((0.75f - g0) / 0.5f);\n"
    "    float metal = smoothstep(0.2f, 0.3f, (f0.x + f0.y + f0.z) * 0.33333334f);\n"
    "    mrt2.rgb = mrt2.rgb * (1.0f - k0.w * ht_ew_dk * lerp(0.5f, 1.0f, phi) * (1.0f - metal));\n"
    "    float q = 1.0f - kk;                                       // e003: the share the game's math dropped (k < 1)\n"
    "    if (q <= 0.0f) return;                                     // k >= 1 (normal enemies): e002 bit for bit\n"
    "    float g1 = min(mrt1.x + q * ht_ew_dg, 1.0f);               // the gloss a k = A = 1 material gets\n"
    "    mrt1.x = max(mrt1.x, g1);                                  // never lowered\n"
    "    float3 f2 = f0 + q * ht_ew_df;                             // the F0 a k = A = 1 material gets (never lowered)\n"
    "    mrt3.rgb = select(f2 > f0, sqrt(f2), mrt3.rgb);\n"
    "    mrt5.rgb = mrt5.rgb * clamp(f2 / max(f0, float3(1.0e-4f, 1.0e-4f, 1.0e-4f)), float3(1.0f, 1.0f, 1.0f), float3(4.0f, 4.0f, 4.0f)) * (1.0f + kp.z * q * ht_ew_dk);\n"
    "#else\n"
    "    float wt = ht_ew_w;\n"
    "    if (wt <= 0.0f) return;\n"
    "    float g = mrt1.x;\n"
    "    float3 f0 = mrt3.rgb * mrt3.rgb;\n"
    "    float phi = saturate((0.75f - g) / 0.5f);\n"
    "    float metal = smoothstep(0.2f, 0.3f, (f0.x + f0.y + f0.z) * 0.33333334f);\n"
    "    mrt2.rgb = mrt2.rgb * (1.0f - k0.w * wt * lerp(0.5f, 1.0f, phi) * (1.0f - metal));\n"
    "    mrt1.x = max(g, lerp(g, kp.x, wt));\n"
    "    float3 f2 = max(f0, lerp(f0, kp.yyy, wt));\n"
    "    mrt3.rgb = select(f2 > f0, sqrt(f2), mrt3.rgb);\n"
    "    mrt5.rgb = mrt5.rgb * clamp(f2 / max(f0, float3(1.0e-4f, 1.0e-4f, 1.0e-4f)), float3(1.0f, 1.0f, 1.0f), float3(4.0f, 4.0f, 4.0f)) * (1.0f + kp.z * wt);\n"
    "#endif\n"
    "}\n"
    "#undef HT_EW_POS\n"
    "#undef HT_EW_CB\n"
    "#undef HT_EW_PAINT\n"
    "#undef HT_EW_POSTFX\n"
    "// ---- end of patch HTGW-CHR-3 ----\n"
    "\n";
static const char kPre[] = "    ht_ew_pre();\n";
static const char kPost[] = "    ht_ew_post();\n";

static const char kE1At[] = "//  4160  float4  post rows: gloss target, F0 target, baked-specular boost kB; Tint strength\n";
static const char kE1[] =
    "//  4480  uint4   e010 indoor boxes: count n (0..64), generation, layout 2, flag 2 | nph << 16 (the first nph boxes have cut planes);\n"
    "//        box j at 4496 + 32 j: centre xyz, cos yaw; half sizes xyz, sin yaw; box j < nph's 4 plane slots (n xyz, d; unused\n"
    "//        0 0 0 -1) at 4496 + 32 n + 64 j; 32 n + 64 nph <= 3072 (ht_indoor_boxes.txt, ground-wet's boxes)\n";
static const char kE2At[] = "    float bx = dry * (1.0f - sub);                             // box(p): the subtractive box cancels the dryness\n";
static const char kE2[] =
    "    float ib = 0.0f;                                           // e010: the indoor boxes' dryness (0 while none is sent)\n"
    "    uint4 hq = bb_data_uint4(4480u);                           // e010: count, generation, layout 2, flag | nph << 16\n"
    "    if (hq.x > 0u) {                                           // e010 indoor boxes (0: e008's lines alone)\n"
    "        uint nib = min(hq.x, 64u);\n"
    "        uint nph = min(hq.w >> 16u, nib);                      // boxes 0..nph-1 have cut planes\n"
    "        uint ibp = 4496u + 32u * nib;                          // their 4 plane slots each: after the boxes\n"
    "        [loop] for (uint j = 0u; j < nib; ++j) {\n"
    "            uint o = 4496u + 32u * j;\n"
    "            float4 a = bb_data_float4(o);                      // centre xyz, cos(yaw)\n"
    "            float4 b = bb_data_float4(o + 16u);                // half sizes xyz, sin(yaw)\n"
    "            float3 d = ht_ew_world - a.xyz;\n"
    "            float u = a.w * d.x - b.w * d.z;                   // local x, as the HT boxes\n"
    "            float v = b.w * d.x + a.w * d.z;                   // local z\n"
    "            float s = saturate(1.0f - max(max(abs(u) - b.x, abs(v) - b.z), abs(d.y) - b.y) * 4.0f);  // 1 inside, 0 at 0.25 m outside (every face)\n"
    "            if (s <= 0.0f) continue;\n"
    "            if (j < nph) {                                     // cut planes n xyz, d: dry where dot(n, p) - d >= 0, 0 at 0.25 m on the wet side\n"
    "                uint ibq = ibp + 64u * j;\n"
    "                float4 c0 = bb_data_float4(ibq);\n"
    "                float4 c1 = bb_data_float4(ibq + 16u);\n"
    "                float4 c2 = bb_data_float4(ibq + 32u);\n"
    "                float4 c3 = bb_data_float4(ibq + 48u);\n"
    "                float p0 = saturate(1.0f + (dot(c0.xyz, ht_ew_world) - c0.w) * 4.0f);\n"
    "                float p1 = saturate(1.0f + (dot(c1.xyz, ht_ew_world) - c1.w) * 4.0f);\n"
    "                float p2 = saturate(1.0f + (dot(c2.xyz, ht_ew_world) - c2.w) * 4.0f);\n"
    "                float p3 = saturate(1.0f + (dot(c3.xyz, ht_ew_world) - c3.w) * 4.0f);\n"
    "                s = s * min(min(p0, p1), min(p2, p3));\n"
    "            }\n"
    "            ib = max(ib, s);                                   // e009: max(ib, s x min(planes)); no planes: s x 1 = s\n"
    "        }\n"
    "        bx = max(bx, ib);                                      // the ground's dry = max(dry (1 - sub), ib): SUBTRACT never cancels it\n"
    "    }\n";
static const char kE3At[] =
    "        } else {\n"
    "            ht_ew_tw = keep * (0.35f + 0.65f * wa * (1.0f - bx));\n"
    "        }\n";
static const char kE3[] = "        if (ib >= 0.5f) ht_ew_ts = 2.0f;                       // e009: green - an indoor box dries\n";
static const char kE4At[] =
    "        if (ht_ew_ts > 0.5f) {\n"
    "            tc = float3(1.0f, 0.55f, 0.0f);\n"
    "        }\n";
static const char kE4[] =
    "        if (ht_ew_ts > 1.5f) {\n"
    "            tc = float3(0.05f, 0.80f, 0.20f);                  // e009: green, as ground-wet's indoor boxes\n"
    "        }\n";
static const char kEndOld[] = "// ---- end of patch HTGW-CHR-3 ----\n";
static const char kEndNew[] = "// ---- end of patch HTGW-CHR-5 ----\n";

static char* g_body9;
static int g_body9_state;  /* 0 not made, 1 made, -1 failed (then kBody) */

static char* splice_once(const char* s, const char* at, const char* with, int pos);
static const char* body9(void) {
    if (g_body9_state == 0) {
        char* a = splice_once(kBody, kE1At, kE1, 1);
        char* b = a ? splice_once(a, kE2At, kE2, 1) : NULL;
        char* c = b ? splice_once(b, kE3At, kE3, 1) : NULL;
        char* d = c ? splice_once(c, kE4At, kE4, 1) : NULL;
        char* e = d ? splice_once(d, kEndOld, kEndNew, 0) : NULL;
        free(a);
        free(b);
        free(c);
        free(d);
        g_body9 = e;
        g_body9_state = e ? 1 : -1;
    }
    return g_body9_state == 1 ? g_body9 : kBody;
}
int ht_ew_e009_ok(void) { return body9() != kBody; }
const char* ht_ew_e009_piece(int k) {
    switch (k) {
        case 0: return kE1At;
        case 1: return kE1;
        case 2: return kE2At;
        case 3: return kE2;
        case 4: return kE3At;
        case 5: return kE3;
        case 6: return kE4At;
        case 7: return kE4;
        case 8: return kEndOld;
        case 9: return kEndNew;
        default: return NULL;
    }
}
const char* ht_ew_block_body_e008(void) { return kBody; }

static const char kB1At[] = "float ht_ew_cb(uint dw) { return asfloat(HT_EW_CB.Load(4u * dw)); }\n";
static const char kCbLineBiasFmt[] =
    "float ht_ew_cb(uint dw) { return asfloat(HT_EW_CB.Load(4u * (%s + dw))); }  // fix3: + the cb's dword bias, as the game's reads\n";
static const char kB1[] =
    "// e005 B (the user's 11-23 choice, option B): is this the player's own draw? The draw's T# table is user SGPR s[12:13]\n"
    "// (params.user_sgpr[3].xy: bbhost builds it in its ring once the shader dereferences it); slot 41 (+0x520) is the paint\n"
    "// colour. Read through bbhost's page table as its xlate() does; every address is masked into 40 bits and 8 bytes, so no\n"
    "// read can leave the 256-entry L1, an L2 table or a 64 KiB page (the sink included), whatever s[12:13] holds: a bad value\n"
    "// reads the sink or another table and does not match. Words 1-2 of that T# are compared with the plugin's list (4208..).\n"
    "static float  ht_ew_pl;     // e005 B: 1 where this pixel is the player's (B active, within 4 m, slot 41 in the list)\n"
    "uint64_t ht_ew_xlate(uint64_t va) {\n"
    "    uint64_t l2 = vk::RawBufferLoad<uint64_t>(params.l1_table + (((va >> 32u) & 0xffull) << 3u), 8);\n"
    "    uint64_t pg = vk::RawBufferLoad<uint64_t>(l2 + (((va >> 16u) & 0xffffull) << 3u), 8);\n"
    "    return pg + (va & 0xffffull);\n"
    "}\n"
    "bool ht_ew_player_draw(uint n) {\n"
    "    uint64_t tbl = (uint64_t(params.user_sgpr[3].y) << 32u) | uint64_t(params.user_sgpr[3].x);  // s[13]:s[12]\n"
    "    if (tbl == 0ull) return false;\n"
    "    uint64_t va = (tbl + 0x520ull) & 0xfffffffff8ull;           // slot 41: 40 bits, 8-byte aligned\n"
    "    uint2 t = vk::RawBufferLoad<uint2>(ht_ew_xlate(va), 8);      // its words 1-2\n"
    "    uint m = min(n, 32u);\n"
    "    bool hit = false;\n"
    "    [loop] for (uint i = 0u; i < m; ++i) {\n"
    "        uint2 q = bb_data_uint2(4208u + 8u * i);\n"
    "        if (t.x == q.x && t.y == q.y) hit = true;\n"
    "    }\n"
    "    return hit;\n"
    "}\n";
static const char kB2At[] = "    ht_ew_df = 0.0f;\n";
static const char kB2[] = "    ht_ew_pl = 0.0f;\n";
static const char kB3Old[] =
    "    float ex = 0.0f;\n"
    "    if ((hdr.y & 1u) != 0u) {\n"
    "        ex = ht_ew_soft(ht_ew_world, pa, eb.x, max(eb.yz, float2(0.01f, 0.01f)));\n"
    "    }\n";
static const char kB3New[] =
    "    float ex = 0.0f;\n"
    "    uint4 hb = bb_data_uint4(4192u);                           // e005 B: count, generation, active, layout\n"
    "    if (hb.z == 1u && hb.x != 0u) {                            // B active: the player's own draws only, no cylinder\n"
    "        if ((hdr.y & 1u) != 0u) {\n"
    "            float3 dp = ht_ew_world - pa.xyz;\n"
    "            if (dot(dp, dp) < 16.0f) {                         // within 4 m of the player's feet: read the table\n"
    "                if (ht_ew_player_draw(hb.x)) ht_ew_pl = 1.0f;\n"
    "            }\n"
    "        }\n"
    "        ex = ht_ew_pl;\n"
    "    } else if ((hdr.y & 1u) != 0u) {\n"
    "        ex = ht_ew_soft(ht_ew_world, pa, eb.x, max(eb.yz, float2(0.01f, 0.01f)));\n"
    "    }\n";
static const char kB4At[] = "        if (ht_ew_tw <= 0.0f) return;\n";
static const char kB4[] =
    "        if (ht_ew_pl > 0.5f) {                                 // e005d (debug build): the player test is true: magenta\n"
    "            mrt2.rgb = float3(1.0f, 0.0f, 1.0f);\n"
    "            return;\n"
    "        }\n";

/* P_PARAMS1 / P_PARAMS2: bbhost's StageParams as the lift declares it (translate.h: l1_table @0, user_sgpr[16] @16) */
static const char kParams1[] =
    "\nstruct params_t {\n    [[vk::offset(0)]] uint64_t l1_table;\n    [[vk::offset(8)]] uint64_t lds_address;\n"
    "    [[vk::offset(16)]] uint4 user_sgpr[4];\n";
static const char kParams2[] = "\n[[vk::binding(0, 1)]] ConstantBuffer<params_t> params;\n";

static char* g_body_b;      /* kBody with the B pieces, made once (NULL: not made yet or an anchor failed) */
static int g_body_b_state;  /* 0 not made, 1 made, -1 failed */

static char* splice_once(const char* s, const char* at, const char* with, int pos) {
    const size_t n = strlen(s), al = strlen(at), wl = strlen(with);
    const char* p = strstr(s, at);
    char* o;
    size_t k;
    if (!p || strstr(p + 1, at)) return NULL;
    k = (size_t)(p - s);
    o = (char*)malloc(n + wl + 1);
    if (!o) return NULL;
    if (pos > 0) {
        memcpy(o, s, k + al);
        memcpy(o + k + al, with, wl);
        memcpy(o + k + al + wl, p + al, n - k - al + 1);
    } else if (pos < 0) {
        memcpy(o, s, k);
        memcpy(o + k, with, wl);
        memcpy(o + k + wl, p, n - k + 1);
    } else {
        memcpy(o, s, k);
        memcpy(o + k, with, wl);
        memcpy(o + k + wl, p + al, n - k - al + 1);
    }
    return o;
}

const char* ht_ew_block_body_b(void) {
    if (g_body_b_state == 0) {
        char* a = splice_once(body9(), kB1At, kB1, 1);
        char* b = a ? splice_once(a, kB2At, kB2, 1) : NULL;
        char* c = b ? splice_once(b, kB3Old, kB3New, 0) : NULL;
#ifdef HT_EW_E005D
        char* d = c ? splice_once(c, kB4At, kB4, -1) : NULL;
#else
        char* d = c ? (char*)malloc(strlen(c) + 1) : NULL;
        if (d) memcpy(d, c, strlen(c) + 1);
#endif
        free(a);
        free(b);
        free(c);
        g_body_b = d;
        g_body_b_state = d ? 1 : -1;
    }
    return g_body_b;
}
int ht_ew_debug_build(void) {
#ifdef HT_EW_E005D
    return 1;
#else
    return 0;
#endif
}
const char* ht_ew_b_piece(int k) {
    switch (k) {
        case 0: return kB1At;
        case 1: return kB1;
        case 2: return kB2At;
        case 3: return kB2;
        case 4: return kB3Old;
        case 5: return kB3New;
        case 6: return kB4At;
        case 7: return kB4;
        default: return NULL;
    }
}

const char* ht_ew_block_body(void) { return body9(); }
const char* ht_ew_block_head(void) { return kHead; }
const char* ht_ew_pre_line(void) { return kPre; }
const char* ht_ew_post_line(void) { return kPost; }

#define HT_EW_NAME_MAX 32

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

static int is_ident_char(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

/* occurrences of the identifier `id` as a whole word */
static int word_count(const char* s, size_t n, const char* id) {
    const size_t m = strlen(id);
    int c = 0;
    size_t i;
    if (!m || m > n) return 0;
    for (i = 0; i + m <= n; ++i) {
        if (s[i] != id[0] || memcmp(s + i, id, m) != 0) continue;
        if (i > 0 && is_ident_char(s[i - 1])) continue;
        if (i + m < n && is_ident_char(s[i + m])) continue;
        ++c;
    }
    return c;
}

static int good_name(const char* s) {
    size_t i, n;
    if (!s) return 0;
    n = strlen(s);
    if (!n || n >= HT_EW_NAME_MAX) return 0;
    for (i = 0; i < n; ++i) {
        const char c = s[i];
        const int alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
        const int digit = c >= '0' && c <= '9';
        if (!(alpha || (digit && i > 0))) return 0;
    }
    if (!strncmp(s, "ht_ew_", 6) || !strncmp(s, "HT_EW_", 6) || !strncmp(s, "ht_gw_", 6) || !strncmp(s, "HT_GW_", 6)) return 0;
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
int ht_ew_bias_var(const char* s, size_t n, const char* cb, char* var, size_t var_n, char* expr, size_t expr_n) {
    return bias_var(s, n, cb, var, var_n, expr, expr_n);
}

static size_t vname_len(const char* s, size_t n, size_t at) {
    size_t j = at + 1;
    if (at >= n || s[at] != 'v') return 0;
    while (j < n && s[j] >= '0' && s[j] <= '9' && j - at <= 9) ++j;
    if (j == at + 1 || (j < n && is_ident_char(s[j]))) return 0;
    return j - at;
}

static int comp_var(const char* s, size_t n, const char* var, char c, char* out, size_t out_n) {
    char tail[48];
    size_t i, tl, hits = 0;
    const char head[] = "\n    precise float v";
    const size_t hl = sizeof(head) - 1;
    snprintf(tail, sizeof tail, " = %s.%c;\n", var, c);
    tl = strlen(tail);
    for (i = 0; i + hl < n; ++i) {
        size_t L;
        if (memcmp(s + i, head, hl) != 0) continue;
        L = vname_len(s, n, i + hl - 1);
        if (!L || i + hl - 1 + L + tl > n || memcmp(s + i + hl - 1 + L, tail, tl) != 0) continue;
        if (++hits == 1) {
            if (L + 1 > out_n) return 0;
            memcpy(out, s + i + hl - 1, L);
            out[L] = 0;
        }
    }
    return hits == 1;
}

#define HT_EW_CAPS 4
static int line_match(const char* s, size_t n, size_t at, const char* tmpl, char caps[HT_EW_CAPS][16], size_t* end) {
    size_t i = at, ci = 0;
    const char* t;
    for (t = tmpl; *t; ++t) {
        if (*t == '@') {
            const size_t L = vname_len(s, n, i);
            if (!L || L >= 16 || ci >= HT_EW_CAPS) return 0;
            memcpy(caps[ci], s + i, L);
            caps[ci][L] = 0;
            ++ci;
            i += L;
        } else {
            if (i >= n || s[i] != *t) return 0;
            ++i;
        }
    }
    if (end) *end = i;
    return 1;
}

static int lines_matching(const char* s, size_t n, const char* tmpl, char caps[HT_EW_CAPS][16], size_t* start, size_t* end) {
    size_t i;
    int c = 0;
    char tmp[HT_EW_CAPS][16];
    for (i = 1; i < n; ++i) {
        size_t e = 0;
        if (s[i - 1] != '\n' || s[i] != tmpl[0]) continue;
        if (!line_match(s, n, i, tmpl, tmp, &e)) continue;
        if (!c) {
            memcpy(caps, tmp, sizeof tmp);
            if (start) *start = i;
            if (end) *end = e;
        }
        ++c;
    }
    return c;
}

static int k_chain(const char* src, size_t n, const char* xv, size_t after, size_t before, char* kvar, size_t kvar_n, size_t* gend,
                   char* why, size_t why_n) {
    char tm[128], c1[HT_EW_CAPS][16], c2[HT_EW_CAPS][16], c3[HT_EW_CAPS][16], c4[HT_EW_CAPS][16], c5[HT_EW_CAPS][16];
    char T[16], A[16], g[16], D[16], K[16], C[16], I[16];
    size_t s0 = 0, e0 = 0, ks = 0;
    int m, kcb = 0;
    memset(c1, 0, sizeof c1);
    snprintf(tm, sizeof tm, "    precise float @ = spv_fma(@, @, %s);\n", xv);
    m = lines_matching(src, n, tm, c1, NULL, NULL);
    if (m != 1) { snprintf(why, why_n, "K_CHAIN: the paint-gloss fma of %s occurs %d times, want 1", xv, m); return 0; }
    memcpy(T, c1[0], 16); memcpy(A, c1[1], 16); memcpy(g, c1[2], 16);
    snprintf(tm, sizeof tm, "    precise float @ = %s - %s;\n", T, g);
    m = lines_matching(src, n, tm, c2, NULL, NULL);
    if (m == 0) {
        snprintf(tm, sizeof tm, "    precise float @ = %s - %s;\n", T, A);
        if (lines_matching(src, n, tm, c2, NULL, NULL) == 1) {
            memcpy(g, c1[1], 16);
            memcpy(A, c1[2], 16);
            m = 1;
        } else {
            snprintf(tm, sizeof tm, "    precise float @ = %s - %s;\n", T, g);
        }
    }
    if (m != 1) { snprintf(why, why_n, "K_CHAIN: \"%s - %s\" occurs %d times, want 1", T, g, m); return 0; }
    memcpy(D, c2[0], 16);
    snprintf(tm, sizeof tm, "    precise float @ = spv_fma(@, %s, %s);\n", D, g);
    m = lines_matching(src, n, tm, c3, &s0, &e0);
    if (m != 1) { snprintf(why, why_n, "K_CHAIN: the k fma of %s occurs %d times, want 1", D, m); return 0; }
    memcpy(K, c3[1], 16);
    if (!(s0 > after && e0 <= before)) { snprintf(why, why_n, "K_CHAIN: the gloss line is not after the paint sample inside lifted_main"); return 0; }
    snprintf(tm, sizeof tm, "    precise float %s = asfloat(@);\n", K);
    m = lines_matching(src, n, tm, c4, &ks, NULL);
    if (m != 1 || ks >= s0) { snprintf(why, why_n, "K_CHAIN: %s is not one asfloat before the gloss line (%d)", K, m); return 0; }
    memcpy(C, c4[0], 16);
    {
        int d, hits = 0;
        for (d = 0; d <= 9; ++d) {
            snprintf(tm, sizeof tm, "    uint %s = cb%d.Load(4u * @);\n", C, d);
            if (lines_matching(src, n, tm, c5, NULL, NULL) == 1) { ++hits; memcpy(I, c5[0], 16); kcb = d; }
        }
        if (hits != 1) { snprintf(why, why_n, "K_CHAIN: %s is not one plain cb load", C); return 0; }
    }
    snprintf(tm, sizeof tm, "    uint %s = 0u + 24u;\n", I);
    if (lines_matching(src, n, tm, c5, NULL, NULL) != 1) {
        char cbn[8], bv[16], be[40];
        snprintf(cbn, sizeof cbn, "cb%d", kcb);
        if (!bias_var(src, n, cbn, bv, sizeof bv, be, sizeof be)) { snprintf(why, why_n, "K_CHAIN: %s is not dword 24", I); return 0; }
        snprintf(tm, sizeof tm, "    uint %s = %s + 24u;\n", I, bv);
        if (lines_matching(src, n, tm, c5, NULL, NULL) != 1) { snprintf(why, why_n, "K_CHAIN: %s is not dword 24", I); return 0; }
    }
    if (strlen(K) + 1 > kvar_n) { snprintf(why, why_n, "K_CHAIN: name too long"); return 0; }
    memcpy(kvar, K, strlen(K) + 1);
    *gend = e0;
    (void)A;
    return 1;
}

#define FAIL(...)                                            \
    do {                                                     \
        if (why && why_n) snprintf(why, why_n, __VA_ARGS__); \
        return 0;                                            \
    } while (0)

static int paint_line(const char* src, size_t n, const char* paint, char* var, size_t var_n, size_t* ls, size_t* le, char* why,
                      size_t why_n, char* xout, size_t xout_n) {
    char pat[48], xv[16], yv[16], use[64];
    const char head[] = "\n    precise float4 v";
    size_t at = 0, s0, e, i, L;
    int c;
    if (!good_name(paint) || strncmp(paint, "img", 3) != 0) FAIL("paint: \"%s\" is not an image name", paint ? paint : "(null)");
    snprintf(pat, sizeof pat, "= %s.Sample(", paint);
    c = count_of(src, n, pat, &at);
    if (c != 1) FAIL("P_SAMPLE: \"%s\" occurs %d times, want 1", pat, c);
    s0 = at;
    while (s0 > 0 && src[s0 - 1] != '\n') --s0;
    if (s0 < 1 || s0 - 1 + sizeof(head) - 1 > n || memcmp(src + s0 - 1, head, sizeof(head) - 1) != 0)
        FAIL("P_SAMPLE: the %s sample line is not \"    precise float4 v<N> = %s.Sample(...)\"", paint, paint);
    {
        const size_t vat = s0 - 1 + (sizeof(head) - 2); /* the 'v' of v<N> */
        L = vname_len(src, n, vat);
        if (!L || L + 1 > var_n || vat + L + 1 != at) FAIL("P_SAMPLE: no v<N> declared by the %s sample line", paint);
        memcpy(var, src + vat, L);
        var[L] = 0;
    }
    e = at + strlen(pat);
    if (e + 3 > n || memcmp(src + e, "smp", 3) != 0) FAIL("P_SAMPLE: the %s sample has no plain smp<d> sampler", paint);
    e += 3;
    i = e;
    while (e < n && src[e] >= '0' && src[e] <= '9') ++e;
    if (e == i || e + 2 > n || memcmp(src + e, ", ", 2) != 0) FAIL("P_SAMPLE: the %s sample's sampler is not smp<d>", paint);
    e += 2;
    L = vname_len(src, n, e);
    if (!L || e + L + 4 > n || memcmp(src + e + L, ");\n", 3) != 0) FAIL("P_SAMPLE: the %s sample's coordinate is not one v<d>", paint);
    e += L + 3;
    *ls = s0;
    *le = e;
    if (word_count(src, n, var) != 3) FAIL("P_USES: %s is used %d times, want 3 (the sample, .x, .y)", var, word_count(src, n, var));
    if (!comp_var(src, n, var, 'x', xv, sizeof xv)) FAIL("P_X: no single \"precise float v<X> = %s.x;\"", var);
    if (!comp_var(src, n, var, 'y', yv, sizeof yv)) FAIL("P_Y: no single \"precise float v<Y> = %s.y;\"", var);
    {
        size_t k, hits = 0;
        const size_t ul = (size_t)snprintf(use, sizeof use, ", %s);\n", xv);
        for (k = 0; k + ul <= n; ++k) {
            size_t b;
            if (memcmp(src + k, use, ul) != 0) continue;
            b = k;
            while (b > 0 && src[b - 1] != '\n') --b;
            if (count_of(src + b, k - b, "= spv_fma(", NULL) == 1) ++hits;
        }
        if (!hits) FAIL("P_GLOSS: %s (= %s.x) is never the third operand of a spv_fma (the game's gloss add)", xv, var);
    }
    snprintf(use, sizeof use, "= %s * %s;\n", yv, yv);
    if (count_of(src, n, use, NULL) < 1) FAIL("P_F0: %s (= %s.y) is never squared (the game's F0 add)", yv, var);
    if (xout && xout_n > strlen(xv)) memcpy(xout, xv, strlen(xv) + 1);
    return 1;
}

int ht_ew_paint_var(const char* src, size_t n, const char* paint, char* var, size_t var_n, char* why, size_t why_n) {
    size_t ls = 0, le = 0;
    if (why && why_n) why[0] = 0;
    if (!src || !n) FAIL("empty text");
    return paint_line(src, n, paint, var, var_n, &ls, &le, why, why_n, NULL, 0);
}

int ht_ew_k_var(const char* src, size_t n, const char* paint, char* kvar, size_t kvar_n, char* why, size_t why_n) {
    char var[16], xv[16];
    size_t ls = 0, le = 0, ge = 0, mainat = 0;
    if (why && why_n) why[0] = 0;
    if (!src || !n) FAIL("empty text");
    if (!paint_line(src, n, paint, var, sizeof var, &ls, &le, why, why_n, xv, sizeof xv)) return 0;
    if (count_of(src, n, "\nStageOutput main(StageInput si) {\n", &mainat) != 1) FAIL("A_MAIN");
    return k_chain(src, n, xv, le - 1, mainat, kvar, kvar_n, &ge, why, why_n);
}

#undef FAIL
#define FAIL(...)                                            \
    do {                                                     \
        if (why && why_n) snprintf(why, why_n, __VA_ARGS__); \
        return NULL;                                         \
    } while (0)

enum {
    A_FUNC, A_CALL, A_CALL_ANY, A_MAIN, A_COPY_POS, A_DECL_POS, A_IN_POS, A_DECL_CB,
    A_DECL_MRT1, A_DECL_MRT2, A_DECL_MRT3, A_DECL_MRT5,
    A_OUT_MRT1, A_OUT_MRT2, A_OUT_MRT3, A_OUT_MRT5,
    A_SO_MRT1, A_SO_MRT2, A_SO_MRT3, A_SO_MRT5,
    N_MRT6, N_TARGET6, G_DECL6, G_OUT6, G_SO6,
    N_INCLUDE, N_OURS_LOWER, N_OURS_UPPER, N_GW_LOWER, N_GW_UPPER,
    K_ANCHORS
};

static char* patch_core(const char* src, size_t n, const char* attr, const char* cb, const char* header, const char* paint, int glow,
                         int plant, char* why, size_t why_n) {
    static const char* const id[K_ANCHORS] = {
        "A_FUNC", "A_CALL", "A_CALL_ANY", "A_MAIN", "A_COPY_POS", "A_DECL_POS", "A_IN_POS", "A_DECL_CB",
        "A_DECL_MRT1", "A_DECL_MRT2", "A_DECL_MRT3", "A_DECL_MRT5",
        "A_OUT_MRT1", "A_OUT_MRT2", "A_OUT_MRT3", "A_OUT_MRT5",
        "A_SO_MRT1", "A_SO_MRT2", "A_SO_MRT3", "A_SO_MRT5",
        "N_MRT6", "N_TARGET6", "G_DECL6", "G_OUT6", "G_SO6",
        "N_INCLUDE", "N_OURS_LOWER", "N_OURS_UPPER", "N_GW_LOWER", "N_GW_UPPER"};
    static const int kMrt[4] = {1, 2, 3, 5};
    char t[K_ANCHORS][96];
    int want[K_ANCHORS];
    size_t at[K_ANCHORS];
    char defs[3 * HT_EW_NAME_MAX + 80], var[16], dline[64], xv[16], kvar[16], eline[64], kwhy[160];
    size_t k, hl, dl, bl, pl, ql, xl, el, f, c, ce, all, ls = 0, le = 0, ge = 0;
    const char* body;
    char* out;
    char* w;
    int bias = 0;
    char bvar[16] = "", bexpr[40] = "", cbline_bias[200] = "";
    char* body_bias = NULL;
    int use_b = 0;
    if (why && why_n) why[0] = 0;
    if (!good_name(attr)) FAIL("attr: \"%s\" is not a plain identifier", attr ? attr : "(null)");
    if (!good_name(cb)) FAIL("cb: \"%s\" is not a plain identifier", cb ? cb : "(null)");
    if (!src || !n) FAIL("empty text");
    if (memchr(src, '\r', n)) FAIL("CR in the text (the anchors are LF only)");
    if (memchr(src, 0, n)) FAIL("NUL inside the text");
    if (header) {
        const size_t L = strlen(header);
        if (n < L + 1 || memcmp(src, header, L) != 0 || src[L] != '\n') FAIL("header: the first line is not \"%s\"", header);
    }
    snprintf(t[A_FUNC], sizeof t[0], "\nvoid lifted_main() {\n");
    snprintf(t[A_CALL], sizeof t[0], "\n    lifted_main();\n");
    snprintf(t[A_CALL_ANY], sizeof t[0], "lifted_main();");
    snprintf(t[A_MAIN], sizeof t[0], "\nStageOutput main(StageInput si) {\n");
    snprintf(t[A_COPY_POS], sizeof t[0], "\n    %s = si.%s;\n", attr, attr);
    snprintf(t[A_DECL_POS], sizeof t[0], "\nstatic float4 %s;\n", attr);
    snprintf(t[A_IN_POS], sizeof t[0], "]] float4 %s : IN", attr);
    snprintf(t[A_DECL_CB], sizeof t[0], "] ByteAddressBuffer %s;\n", cb);
    for (k = 0; k < 4; ++k) {
        snprintf(t[A_DECL_MRT1 + k], sizeof t[0], "\nstatic float4 mrt%d;\n", kMrt[k]);
        snprintf(t[A_OUT_MRT1 + k], sizeof t[0], "[[vk::location(%d)]] float4 mrt%d : SV_Target%d;\n", kMrt[k], kMrt[k], kMrt[k]);
        snprintf(t[A_SO_MRT1 + k], sizeof t[0], "\n    so.mrt%d = mrt%d;\n", kMrt[k], kMrt[k]);
    }
    snprintf(t[N_MRT6], sizeof t[0], "mrt6");
    snprintf(t[N_TARGET6], sizeof t[0], "SV_Target6");
    snprintf(t[G_DECL6], sizeof t[0], "\nstatic float4 mrt6;\n");
    snprintf(t[G_OUT6], sizeof t[0], "[[vk::location(6)]] float4 mrt6 : SV_Target6;\n");
    snprintf(t[G_SO6], sizeof t[0], "\n    so.mrt6 = mrt6;\n");
    snprintf(t[N_INCLUDE], sizeof t[0], "bbhost.hlsli");
    snprintf(t[N_OURS_LOWER], sizeof t[0], "ht_ew_");
    snprintf(t[N_OURS_UPPER], sizeof t[0], "HT_EW_");
    snprintf(t[N_GW_LOWER], sizeof t[0], "ht_gw_");
    snprintf(t[N_GW_UPPER], sizeof t[0], "HT_GW_");
    for (k = 0; k < K_ANCHORS; ++k) want[k] = k >= N_INCLUDE ? 0 : 1;
    want[N_MRT6] = want[N_TARGET6] = 0;
    for (k = 0; k < K_ANCHORS; ++k) {
        size_t first = 0;
        int got;
        if (glow && (k == N_MRT6 || k == N_TARGET6)) continue; /* a glow text names them: G_* below */
        if (!glow && (k == G_DECL6 || k == G_OUT6 || k == G_SO6)) continue;
        got = count_of(src, n, t[k], &first);
        if (got != want[k]) FAIL("%s: occurs %d times, want %d", id[k], got, want[k]);
        at[k] = first;
    }
    {
        char use[HT_EW_NAME_MAX + 8];
        snprintf(use, sizeof use, " = %s;\n", attr);
        if (count_of(src, n, use, NULL) < 1) FAIL("A_USE_POS: lifted_main never reads %s", attr);
    }
    if (!(at[A_DECL_CB] < at[A_FUNC] && at[A_DECL_POS] < at[A_FUNC] && at[A_IN_POS] < at[A_FUNC]))
        FAIL("order: a declaration comes after lifted_main");
    for (k = 0; k < 4; ++k)
        if (!(at[A_DECL_MRT1 + k] < at[A_FUNC] && at[A_OUT_MRT1 + k] < at[A_FUNC]))
            FAIL("order: mrt%d is declared after lifted_main", kMrt[k]);
    if (glow && !(at[G_DECL6] < at[A_FUNC] && at[G_OUT6] < at[A_FUNC] && at[A_CALL] < at[G_SO6]))
        FAIL("order: the seventh target's declaration / copy is out of place");
    if (!(at[A_FUNC] < at[A_MAIN] && at[A_MAIN] < at[A_COPY_POS] && at[A_COPY_POS] < at[A_CALL]))
        FAIL("order: lifted_main / main / %s copy / call out of order", attr);
    for (k = 0; k < 4; ++k)
        if (!(at[A_CALL] < at[A_SO_MRT1 + k])) FAIL("order: so.mrt%d is copied before the call", kMrt[k]);
    if (at[A_CALL_ANY] != at[A_CALL] + 5) FAIL("A_CALL: the only lifted_main(); is not main's call line");
    {
        int bad = 0;
        for (k = 20; !plant && !bad && k <= 35; ++k)
            if (s1_count(src, n, cb, (int)k) < 1) bad = (int)k;
        if (bad) {
            if (!bias_var(src, n, cb, bvar, sizeof bvar, bexpr, sizeof bexpr))
                FAIL("S1: %s dword %d is never loaded with the plain address", cb, bad);
            for (k = 20; k <= 35; ++k)
                if (s1_count_at(src, n, cb, bvar, (int)k) < 1)
                    FAIL("S1: %s dword %d is loaded neither with the plain address nor with its bias %s (%s)", cb, (int)k, bvar, bexpr);
            bias = 1;
        }
    }
    dline[0] = 0;
    eline[0] = 0;
    if (paint) {
        if (!paint_line(src, n, paint, var, sizeof var, &ls, &le, why, why_n, xv, sizeof xv)) return NULL;
        if (!(ls > at[A_FUNC] && le <= at[A_MAIN])) FAIL("P_SAMPLE: the %s sample line is not inside lifted_main", paint);
        snprintf(dline, sizeof dline, "    %s = ht_ew_paint(%s);\n", var, var);
        if (k_chain(src, n, xv, le - 1, at[A_MAIN], kvar, sizeof kvar, &ge, kwhy, sizeof kwhy) && ge > le && ge <= at[A_CALL])
            snprintf(eline, sizeof eline, "    ht_ew_k = %s;\n", kvar);
        else
            ge = 0;
    }
    snprintf(defs, sizeof defs, "#define HT_EW_POS %s\n#define HT_EW_CB %s\n%s", attr, cb,
             paint ? "#define HT_EW_PAINT 1\n" : "#define HT_EW_POSTFX 1\n");
    body = body9();
    if (paint) {
        size_t p1 = 0, p2 = 0;
        if (count_of(src, n, kParams1, &p1) == 1 && count_of(src, n, kParams2, &p2) == 1 && p1 < at[A_FUNC] && p2 < at[A_FUNC] &&
            ht_ew_block_body_b())
            body = ht_ew_block_body_b();
    }
    use_b = body != body9();
    if (bias) {
        snprintf(cbline_bias, sizeof cbline_bias, kCbLineBiasFmt, bexpr);
        body_bias = splice_once(body, kB1At, cbline_bias, 0);
        if (!body_bias) FAIL("internal: the body's ht_ew_cb line not found once");
        body = body_bias;
    }
    hl = sizeof(kHead) - 1;
    dl = strlen(defs);
    bl = strlen(body);
    pl = sizeof(kPre) - 1;
    ql = sizeof(kPost) - 1;
    xl = strlen(dline);
    el = strlen(eline);
    f = at[A_FUNC] + 1;
    c = at[A_CALL] + 1;
    ce = c + strlen("    lifted_main();\n");
    all = n + hl + dl + bl + xl + el + pl + ql + 1;
    out = (char*)malloc(all);
    if (!out) {
        free(body_bias);
        FAIL("out of memory");
    }
    w = out;
    memcpy(w, src, f); w += f;
    memcpy(w, kHead, hl); w += hl;
    memcpy(w, defs, dl); w += dl;
    memcpy(w, body, bl); w += bl;
    free(body_bias);
    body_bias = NULL;
    if (paint && el) {
        memcpy(w, src + f, le - f); w += le - f;
        memcpy(w, dline, xl); w += xl;
        memcpy(w, src + le, ge - le); w += ge - le;
        memcpy(w, eline, el); w += el;
        memcpy(w, src + ge, c - ge); w += c - ge;
    } else if (paint) {
        memcpy(w, src + f, le - f); w += le - f;
        memcpy(w, dline, xl); w += xl;
        memcpy(w, src + le, c - le); w += c - le;
    } else {
        memcpy(w, src + f, c - f); w += c - f;
    }
    memcpy(w, kPre, pl); w += pl;
    memcpy(w, src + c, ce - c); w += ce - c;
    memcpy(w, kPost, ql); w += ql;
    memcpy(w, src + ce, n - ce); w += n - ce;
    *w = 0;
    {
        const size_t m = (size_t)(w - out);
        if (count_of(out, m, "#include \"bbhost.hlsli\"\n", NULL) != 1 || count_of(out, m, "lifted_main();", NULL) != 1 ||
            count_of(out, m, "\n    ht_ew_pre();\n    lifted_main();\n    ht_ew_post();\n", NULL) != 1 ||
            count_of(out, m, "mrt6", NULL) != count_of(src, n, "mrt6", NULL) ||
            count_of(out, m, "SV_Target", NULL) != count_of(src, n, "SV_Target", NULL) ||
            count_of(out, m, "mrt0", NULL) != count_of(src, n, "mrt0", NULL) ||
            count_of(out, m, "mrt4", NULL) != count_of(src, n, "mrt4", NULL) ||
            count_of(out, m, "ht_ew_paint(", NULL) != (paint ? 2 : 1) ||
            count_of(out, m, "\n    ht_ew_k = ", NULL) != (el ? 2 : 1) ||
            (el && (count_of(out, m, eline, NULL) != 1 || word_count(out, m, kvar) != word_count(src, n, kvar) + 1)) ||
            (paint && (count_of(out, m, dline, NULL) != 1 || word_count(out, m, var) != 5)) ||
            count_of(out, m, "bool ht_ew_player_draw(uint n) {\n", NULL) != (use_b ? 1 : 0) ||
            count_of(out, m, "ht_ew_player_draw(", NULL) != (use_b ? 2 : 0) ||
            count_of(out, m, "user_sgpr", NULL) != count_of(src, n, "user_sgpr", NULL) + (use_b ? 3 : 0) ||
            (bias && (count_of(out, m, cbline_bias, NULL) != 1 || count_of(out, m, "HT_EW_CB.Load(", NULL) != 1 ||
                      count_of(out, m, kB1At, NULL) != 0))) {
            free(out);
            FAIL("self-check of the patched text failed");
        }
    }
    return out;
}

static const char kPlantWorldOld[] =
    "    precise float4 p = HT_EW_POS;\n"
    "    precise float hx = ht_ew_fma(ht_ew_cb(20u), p.x, ht_ew_fma(ht_ew_cb(21u), p.y, ht_ew_fma(ht_ew_cb(22u), p.z, ht_ew_cb(23u) * p.w)));\n"
    "    precise float hy = ht_ew_fma(ht_ew_cb(24u), p.x, ht_ew_fma(ht_ew_cb(25u), p.y, ht_ew_fma(ht_ew_cb(26u), p.z, ht_ew_cb(27u) * p.w)));\n"
    "    precise float hz = ht_ew_fma(ht_ew_cb(28u), p.x, ht_ew_fma(ht_ew_cb(29u), p.y, ht_ew_fma(ht_ew_cb(30u), p.z, ht_ew_cb(31u) * p.w)));\n"
    "    precise float hw = ht_ew_fma(ht_ew_cb(32u), p.x, ht_ew_fma(ht_ew_cb(33u), p.y, ht_ew_fma(ht_ew_cb(34u), p.z, ht_ew_cb(35u) * p.w)));\n"
    "    precise float rw = 1.0f / hw;\n"
    "    precise float3 w = float3(hx * rw, hy * rw, hz * rw);\n"
    "    ht_ew_world = w;\n"
    "    ht_ew_valid = (abs(w.x) < 1.0e6f && abs(w.y) < 1.0e6f && abs(w.z) < 1.0e6f) ? 1.0f : 0.0f;  // NaN and inf fail\n";
static const char kPlantWorldNew[] =
    "    precise float4 p = HT_EW_POS;\n"
    "    p.y = -p.y;                                                // 1.1.0-S2 plants: the world from frame_info (59984), not a cb\n"
    "    float4 c0 = bb_data_float4(59984u);                        // inverse view-projection, column 0 (rows 0..3)\n"
    "    float4 c1 = bb_data_float4(60000u);\n"
    "    float4 c2 = bb_data_float4(60016u);\n"
    "    float4 c3 = bb_data_float4(60032u);\n"
    "    float4 ev = bb_data_float4(60048u);                        // the eye, valid\n"
    "    precise float3 e = ev.xyz;\n"
    "    precise float hx = ht_ew_fma(ht_ew_fma(-e.x, c0.w, c0.x), p.x, ht_ew_fma(ht_ew_fma(-e.x, c1.w, c1.x), p.y, ht_ew_fma(ht_ew_fma(-e.x, c2.w, c2.x), p.z, ht_ew_fma(-e.x, c3.w, c3.x) * p.w)));\n"
    "    precise float hy = ht_ew_fma(ht_ew_fma(-e.y, c0.w, c0.y), p.x, ht_ew_fma(ht_ew_fma(-e.y, c1.w, c1.y), p.y, ht_ew_fma(ht_ew_fma(-e.y, c2.w, c2.y), p.z, ht_ew_fma(-e.y, c3.w, c3.y) * p.w)));\n"
    "    precise float hz = ht_ew_fma(ht_ew_fma(-e.z, c0.w, c0.z), p.x, ht_ew_fma(ht_ew_fma(-e.z, c1.w, c1.z), p.y, ht_ew_fma(ht_ew_fma(-e.z, c2.w, c2.z), p.z, ht_ew_fma(-e.z, c3.w, c3.z) * p.w)));\n"
    "    precise float hw = ht_ew_fma(c0.w, p.x, ht_ew_fma(c1.w, p.y, ht_ew_fma(c2.w, p.z, c3.w * p.w)));\n"
    "    precise float rw = 1.0f / hw;\n"
    "    precise float3 w = e + float3(hx * rw, hy * rw, hz * rw);\n"
    "    ht_ew_world = w;\n"
    "    ht_ew_valid = (ev.w > 0.5f && abs(w.x) < 1.0e6f && abs(w.y) < 1.0e6f && abs(w.z) < 1.0e6f) ? 1.0f : 0.0f;  // NaN and inf fail\n";
static const char kPlantCylOld[] =
    "    if ((hdr.y & 1u) != 0u) {\n"
    "        ex = ht_ew_soft(ht_ew_world, pa, eb.x, max(eb.yz, float2(0.01f, 0.01f)));\n"
    "    }\n";
static const char kPlantCylNew[] = "    // 1.1.0-S2 plants: no player cylinder (ex stays 0)\n";
static char* swap_once(char* s, const char* old, const char* neu) {
    const char* hit = strstr(s, old);
    size_t ls, lo, ln;
    char* out;
    if (!hit || strstr(hit + 1, old)) return NULL;
    ls = strlen(s); lo = strlen(old); ln = strlen(neu);
    out = (char*)malloc(ls - lo + ln + 1);
    if (!out) return NULL;
    memcpy(out, s, (size_t)(hit - s));
    memcpy(out + (hit - s), neu, ln);
    memcpy(out + (hit - s) + ln, hit + lo, ls - (size_t)(hit - s) - lo + 1);
    return out;
}
char* ht_ew_patch(const char* src, size_t n, const char* attr, const char* cb, const char* header, const char* paint, int glow,
                  char* why, size_t why_n) {
    return patch_core(src, n, attr, cb, header, paint, glow, 0, why, why_n);
}
char* ht_ew_patch_plant(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why, size_t why_n) {
    char* a = patch_core(src, n, attr, cb, header, NULL, 0, 1, why, why_n);
    char* b;
    char* c;
    if (!a) return NULL;
    b = swap_once(a, kPlantWorldOld, kPlantWorldNew);
    free(a);
    if (!b) { if (why && why_n) snprintf(why, why_n, "plant: the world block is not in the text exactly once"); return NULL; }
    c = swap_once(b, kPlantCylOld, kPlantCylNew);
    free(b);
    if (!c) { if (why && why_n) snprintf(why, why_n, "plant: the player cylinder test is not in the text exactly once"); return NULL; }
    {
        const size_t m = strlen(c);
        if (count_of(c, m, "bb_data_float4(59984u)", NULL) != 1 || count_of(c, m, "ht_ew_cb(20u)", NULL) != 0 ||
            count_of(c, m, "ht_ew_soft(ht_ew_world", NULL) != 0 || count_of(c, m, "p.y = -p.y;", NULL) != 1) {
            free(c);
            if (why && why_n) snprintf(why, why_n, "plant: self-check of the swapped text failed");
            return NULL;
        }
    }
    return c;
}
int ht_ew_is_plant_ps(const char* ps) { return ps && !strcmp(ps, "dbeccd9c"); }
