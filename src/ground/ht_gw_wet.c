/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - The wet-look shader patch for the ground pixel shaders.
 */
#include "ht_gw_wet.h"
#include "ht_gw_receiver.h"

#include "ht_gw_cover.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kNfDeclAnchor[] = "static float  ht_gw_up;     // |face normal . y|\n";
static const char kNfDecl[] = "static float3 ht_gw_nf;     // unit face normal cross(ddx, ddy) / length (signed; HTGW-WET-9)\n";
static const char kVyDecl[] = "static float  ht_gw_vy;     // 0.5.4: the vertex normal's y, normalized (2 = no vertex normal in this text; HTGW-WET-9)\n";
static const char kNfSetAnchor[] = "    ht_gw_up = nl > 0.0f ? abs(n.y) / nl : 0.0f;\n";
static const char kNfSet[] = "    ht_gw_nf = nl > 0.0f ? n / nl : float3(0.0f, 0.0f, 0.0f);\n";
static const char kVySet[] =
    "    float3 vn = %s.xyz;  // 0.5.4: the interpolated vertex normal (stage input %s, before normal mapping; G-buffer frame, y up)\n"
    "    float vl = length(vn);\n"
    "    ht_gw_vy = vl > 1.0e-6f ? vn.y / vl : 2.0f;\n";
static const char kVyNone[] = "    ht_gw_vy = 2.0f;  // 0.5.4: no vertex normal input in this text: Slope normal Vertex keeps the face normal\n";
static const char kEndAnchor[] = "#undef HT_GW_POS\n#undef HT_GW_CB\n// ---- end of patch HTGW-DBG-2 ----\n";
static const char kBlockStart[] = "// ---- ht_ground_wet_debug: patch HTGW-DBG-2, inserted by the plugin";
static const char kCall[] = "    ht_gw_wet();\n";

static const char kWetFn[] =
    "// ---- patch HTGW-WET-16 (ht_ground_wet_debug 0.5.8.5): the wet look, called after ht_gw_post ----\n"
    "// Shader data 4128..4287: 4128 W P preset view | 4144 a b c T | 4160 gW gP kB fN | 4176 eye xyz, soft box edge (m) |\n"
    "// puddle block (0.4.0): 4192 eR eP eE kH | 4208 tint rgb, kA | 4224 gamma L0 gPool F0p | 4240 look rows dark (not\n"
    "// read), kR (0.4.1) | wall block (0.5.0): 4256 aW bW gWall Ww | 4272 kRun runW runL kBW (c and gP are no longer read).\n"
    "// Header flags (bb_data_uint4(16).y): 64 wet look, 128 mask view, 256 normal check.\n"
    "// G-buffer as bb10e440 writes it: mrt0.xyz = 0.5 n + 0.50048876, mrt1.x gloss (lights: power 2^(13 x)),\n"
    "// mrt2.rgb albedo, mrt3.rgb = sqrt(F0), mrt5.rgb baked specular. Never written: mrt1.yzw, mrt4, every .w.\n"
    "// Puddle (v040_study PUDDLES.md 3.2): depth sd = P (T + kH (1 - h)) - noise, h = albedo luminance / L0;\n"
    "// rim (wet mud) = sd / eR, pool (flat water) = (sd - eP) / eE inside it. F0 never lowered, toward F0p in the rim;\n"
    "// gloss gPool and the flat normal only in the pool; albedo toward tint * (lum / L0)^gamma by kA, the tint times the\n"
    "// film's darkening dk when kR is 1 (0.4.1 Puddle dark: the puddle a ratio of the wet floor; kR 0 = 0.4.0).\n"
    "// Walls (0.5.0, v040_study WALLS.md 1.3): faces with -0.10 < face normal y < 0.80 (toward the eye) get the wall\n"
    "// wetness ww = Ww x mask x the box test x vertical runs; up-facing faces (y >= 0.80) run the floor lines alone,\n"
    "// down-facing ones (y <= -0.10) never change, Ww 0 (Walls Off) is 0.4.1's shader. Albedo x (1 - ww (aW + bW phi))\n"
    "// where darker, gloss toward gWall, F0 toward 0.02 (never lowered), baked specular x (1 + kBW ww); no puddle, no\n"
    "// normal change; mask view lime.\n"
    "// Pool sheen (0.5.1, v051_sheen SHEEN.md): only in the pool and only while kS (4304.x) > 0: mrt5 += kS pool F mrt4, F the\n"
    "// game's own environment Fresnel F0 + (1 - F0)(1 - N.V)^5 gloss^2 (GXLightDeferredAO 459-484, EnvDOL Gbuf 1206-1208) with\n"
    "// F0 = f2, N = (0, 1, 0), V toward the eye (4176); mrt4 = the pixel's baked diffuse light stands in for the missing sky.\n"
    "// SSR, where it hits, replaces mrt5 and the sheen with it. kS 0 = 0.5.0's text exactly. mrt4 is read, never written.\n"
    "// 0.5.2 (extra block 4336, each line gated by a value that is 0 at the rows' defaults = 0.5.1's text): 4336 kSat (V4 Clear:\n"
    "// saturation x (1 + kSat pool) in the pool), clean (Sheen area Clean: the sheen weighted by smoothstep(0.25, 0.75, pc), pc the\n"
    "// pool without the kH gap term), yf (Down faces: slopes down to yf get the wall mask), xkept (the ripple normal's x) |\n"
    "// 4352 ripple tilt, cell, time, rain fade | 4368 ring speed, life, wavelength, cycle | 4384.x the pixel's size at 1 m.\n"
    "// 0.5.4 (slope block 4400, 0 at 0.5.3's values = 0.5.3's text): 4400 e0 e1 (Puddle slope: the puddle gate smoothstep(e0, e1, up),\n"
    "// e0 = cos(hi), e1 = cos(lo); 0 = 6-14 deg, 0.5.3's 0.97 / 0.995), vtx (Slope normal Vertex: the gate's up = ht_gw_vy, the\n"
    "// interpolated vertex normal's y from ht_gw_pre, on the face normal's side toward the eye; 2 = none: the face normal), rows.\n"
    "// 0.5.5c-2 (the sheen block's spare 4308 / 4312, both 0 at Film gloss / Film shine By look = WET-9's lines): gWl, kBl = the look's\n"
    "// own gW, kB while the rows lower the film's (4160.x / .z); pk = saturate(sd / eR + 1) fl; gW, kB = film (1 - pk) + look pk:\n"
    "// the rim and the pool (sd >= 0: pk 1 at fl 1) keep the look's gloss and boost exactly; the blend lies one eR outside the rim.\n"
    "uint ht_gw_hash(int2 c) {\n"
    "    uint h = asuint(c.x) * 0x8da6b343u + asuint(c.y) * 0xd8163841u;\n"
    "    h ^= h >> 15u;\n"
    "    h *= 0x2c1b3c6du;\n"
    "    h ^= h >> 12u;\n"
    "    h *= 0x297a2d39u;\n"
    "    h ^= h >> 15u;\n"
    "    return h;\n"
    "}\n"
    "float ht_gw_h01(int2 c) { return float(ht_gw_hash(c) >> 8u) * (1.0f / 16777216.0f); }\n"
    "// value noise, 0..1, smooth between whole-number cells\n"
    "float ht_gw_vnoise(float2 q) {\n"
    "    float2 i = floor(q);\n"
    "    float2 f = q - i;\n"
    "    float2 s = f * f * (3.0f - 2.0f * f);\n"
    "    int2 c = int2(i);\n"
    "    float a = lerp(ht_gw_h01(c), ht_gw_h01(c + int2(1, 0)), s.x);\n"
    "    float b = lerp(ht_gw_h01(c + int2(0, 1)), ht_gw_h01(c + int2(1, 1)), s.x);\n"
    "    return lerp(a, b, s.y);\n"
    "}\n"
    "// 0.5.2 ripples: a drop's place in its cell (0..1, 0..1) for the cycle k (0..63): the integer hash, new each cycle\n"
    "float2 ht_gw_rpos(int2 c, float k) {\n"
    "    uint h = ht_gw_hash(int2(c.y + 7919 * int(k) + 13, c.x - 104729 * int(k)));\n"
    "    return float2(float(h & 65535u), float(h >> 16u)) * (1.0f / 65536.0f);\n"
    "}\n"
    "// 0.5.2 ripples: the slope (world xz) of the rain rings at p. One drop per cell (r0.y m) and cycle (r1.w s) at a hashed\n"
    "// place, each cell at its own hashed phase; the ring grows at r1.x m/s for r1.y s, two wavelengths (r1.z m) wide, tilt\n"
    "// r0.x (1 - age / life)^2; the 3 x 3 cells around p (speed x life + wavelength stays below the cell). r0.z = the in-world\n"
    "// time, wrapped by the host at 64 cycles (the cycle number taken modulo 64: no seam); times the rain fade r0.w.\n"
    "float2 ht_gw_ripple(float2 p, float4 r0, float4 r1) {\n"
    "    float cs = max(r0.y, 0.05f);\n"
    "    float cy = max(r1.w, 0.1f);\n"
    "    float lf = clamp(r1.y, 0.05f, cy);\n"
    "    float wl = max(r1.z, 0.005f);\n"
    "    int2 ci = int2(floor(p / cs));\n"
    "    float2 g = float2(0.0f, 0.0f);\n"
    "    [unroll] for (int dz = -1; dz <= 1; ++dz) {\n"
    "        [unroll] for (int dx = -1; dx <= 1; ++dx) {\n"
    "            int2 c = ci + int2(dx, dz);\n"
    "            float lt = r0.z / cy + ht_gw_h01(c);               // the cell's own phase\n"
    "            float k = floor(lt);\n"
    "            float age = (lt - k) * cy;                         // s since this cycle's drop\n"
    "            if (age < lf) {\n"
    "                float2 v = p - (float2(c) + ht_gw_rpos(c, k - 64.0f * floor(k / 64.0f))) * cs;  // from the drop\n"
    "                float d = length(v);\n"
    "                float x = (d - r1.x * age) / wl;               // wavelengths behind (+) or ahead (-) of the ring\n"
    "                if (abs(x) < 1.0f) {\n"
    "                    float u = 1.0f - x * x;\n"
    "                    float f = 1.0f - age / lf;\n"
    "                    float s = 1.1233f * r0.x * f * f * u * u * sin(6.2831853f * x);  // 1.1233: the profile's peak is 1\n"
    "                    g += v * (s * saturate(d / (0.25f * wl)) / max(d, 1.0e-4f));\n"
    "                }\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    return g * saturate(r0.w);\n"
    "}\n"
    "// 0.5.6 (HTGW-WET-12, the shelter layer v3; WetShelter_Plugin_Study_20261122 STUDY_JA.md D1-D12): 4416 epsTopWall epsTopFloor\n"
    "// floorMargin splitSoft | 4432 band farFade rule1f 0 | 4448 mode view seq 0 (mode 0: WET-11's lines alone) | 4464 information;\n"
    "// the window: 8192 near header, 8224 far header (float4 x0 z0 cs base, uint4 nx nz cells_at valid), cells 8 B (2 records).\n"
    "// dry = max(boxes x (1 - sub), layer), then sub = 0. Views: Shelter (flags 1024: layer blue, box red, both purple, under cover\n"
    "// but wet yellow, no data grey, the far window's share checkered; also in dry weather), Tint (2048; 1.1.0: dry white, else cyan;\n"
    "// the layer's extra light blue moved into the Shelter view).\n"
    "// 0.5.7 (HTGW-WET-13, the indoor dry boxes; the wet look only): hdr.z = their count nib (0: WET-12's lines alone), at 4608 + 96 j\n"
    "// float4 centre, cos(yaw) | float4 half sizes, sin(yaw) | 4 float4 cut planes n, d (dry side dot(n, p) - d >= 0; unused 0, 0, 0, -1).\n"
    "// Right after the HT box loop: ib = max over the boxes of box_soft x planes_soft (0.25 m outward on every face and plane),\n"
    "// dry = max(dry (1 - sub), ib), sub = 0 (HT's SUBTRACT cancels HT boxes only). The Shelter view: green where ib >= 0.5.\n"
    "// 0.5.8 (HTGW-WET-14, Incidence 30; v058 FORMAT_V3_JA.md): 4460 i30 = 1 only while this window's open30 block is on the GPU\n"
    "// (59456 near 8 bits a cell, 63552 far 4 bits a cell, slot 0 in the low half; 0.5.8.2: sky bits by 16 m tile). With i30 the\n"
    "// indoor-box merge waits; ht_gw_shelter also runs inside the HT boxes and leaves ht_gw_o30 = the votes' open30 (the wetness's\n"
    "// 4 cells and weights; a cell holding y in a record its open30, an open cell its sky bit; the far window faded as its dryness);\n"
    "// bd = max(bd (1 - smoothstep(0.25, 0.75, ht_gw_o30)), ib), then the layer as WET-13 (none where bd >= 0.999). i30 0: WET-13.\n"
    "// The Shelter view: orange where an HT box (>= 0.5) drops below 0.5 by 30 deg rain and the layer does not dry.\n"
    "// 0.5.8b: four cells without records vote their sky bits too (no early return before open30); open30 is read only where an\n"
    "// HT box is (ht_gw_shelter's i3 = i30 and bd0 > 0), so open sky outside the boxes keeps the early return.\n"
    "// 0.5.8.2 (HTGW-WET-15, v0582 FORMAT_V3_JA.md 4): a dry slot that D4 merged from records of different open30 takes the open30\n"
    "// of the record holding y (the layer's rule: below c + eps): the height-record table, 81 buckets of 4 uint (0..48 at 64752,\n"
    "// 49..80 at 7680; bits 0-15 the key cell | stored slot << 12 | entry << 13 | far << 15, 16-26 where the record below ends (c),\n"
    "// 27-30 the open30 above it; empty 0xffffffff); a key sits in bucket h1 = (key x 2654435761 >> 16) % 81 or\n"
    "// h2 = (h1 + 1 + (key x 2246822519 >> 16) % 80) % 81. 64704: tile x0 z0 (16 m), 13, entries; 64720 sky.\n"
    "// 0.5.8.5 (HTGW-WET-16, v0585 FORMAT_V3_JA.md 5): the indoor boxes as up to 64 records of 32 bytes at 4608 + 32 j (float4\n"
    "// centre, cos(yaw) | float4 half sizes, sin(yaw); the half sizes' sign bits = the record's plane count 0..4), the planes\n"
    "// right after them (4608 + 32 nib + 16 k), record j's first plane k in byte j of 7616..7679; 32 nib + 16 planes <= 3008.\n"
    "static float ht_gw_o30;  // 0.5.8: written by ht_gw_shelter, read right after the call\n"
    "// the wall profile's split depth { 0, 0.5, 1, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10, 12, 15, 20, 30 }[k] without an indexed array\n"
    "float ht_gw_split(uint k) {\n"
    "    float f = float(k);\n"
    "    return k <= 6u ? 0.5f * f : (k <= 9u ? f - 3.0f : (k <= 12u ? 2.0f * f - 12.0f : (k == 13u ? 15.0f : (k == 14u ? 20.0f : 30.0f))));\n"
    "}\n"
    "// one window level at p: wetness 0..1 (1 adds nothing); edge = m to its usable border (0 outside); cov = the votes' share in a record\n"
    "// 0.5.8: oq = open30 bytes, (0.5.8.2) the table key's level bit, bits a cell (8 near, 4 far; oq.x 0: none); o30 = the votes' open30\n"
    "float ht_gw_shelter_level(uint hb, float3 p, float2 nxz, float t, float4 pr, float s1, uint3 oq, out float edge, out float cov, out float o30) {\n"
    "    float4 g = bb_data_float4(hb);                                 // x0, z0, cell size, base y\n"
    "    uint4 u = bb_data_uint4(hb + 16u);                             // nx, nz, byte offset of the cells, valid\n"
    "    edge = 0.0f;\n"
    "    cov = 0.0f;\n"
    "    o30 = 0.0f;\n"
    "    if (u.w == 0u) return 1.0f;\n"
    "    float cs = g.z;\n"
    "    float2 gc = (p.xz + nxz * (0.5f * cs) - g.xy) / cs - 0.5f;    // walls look half a cell in front of the face\n"
    "    float2 hi = float2(float(u.x), float(u.y)) - 1.0f - gc;\n"
    "    float ed = min(min(gc.x, gc.y), min(hi.x, hi.y)) * cs;\n"
    "    float y8 = (p.y - g.w) * 8.0f;                                 // pixel height, 1/8 m above the base\n"
    "    if (ed <= 0.0f || y8 < 1.0f || y8 > 2047.0f) return 1.0f;\n"
    "    edge = ed;\n"
    "    float2 i0f = floor(gc);\n"
    "    float2 f = gc - i0f;\n"
    "    uint2 i0 = uint2(i0f);\n"
    "    uint2 e[4];\n"
    "    [unroll] for (uint k0 = 0u; k0 < 4u; ++k0) e[k0] = bb_data_uint2(u.z + 8u * ((i0.y + (k0 >> 1u)) * u.x + i0.x + (k0 & 1u)));\n"
    "    bool sky4 = (e[0].x | e[0].y | e[1].x | e[1].y | e[2].x | e[2].y | e[3].x | e[3].y) == 0u;  // the four cells: open sky\n"
    "    if (sky4 && oq.x == 0u) return 1.0f;                           // 0.5.8b: with open30 asked their sky bits vote below\n"
    "    float eps8 = lerp(pr.x, pr.y, t) * 8.0f;                       // a record holds y below c + eps (walls +0.15, floors -0.30)\n"
    "    float mar8 = pr.z * 8.0f;                                      // ... and above its floor - 0.5 m\n"
    "    float kw[4], kwet[4], kin[4], kop[4];\n"
    "    bool kopen[4];\n"
    "    uint knear = (f.x < 0.5f ? 0u : 1u) + (f.y < 0.5f ? 0u : 2u);  // the cell with the largest bilinear weight\n"
    "    bool nearClosed = false;\n"
    "    [unroll] for (uint k = 0u; k < 4u; ++k) {\n"
    "        uint2 c = e[k];\n"
    "        bool ma = (c.y & 2047u) == 0u ? (c.y != 0u) : ((c.x & 2047u) > (c.y & 2047u));  // more records above the two\n"
    "        bool sw = (c.y & 2047u) != 0u && (c.x & 2047u) > (c.y & 2047u);  // 0.5.8: the slots swap below (their open30 with them)\n"
    "        if ((c.y & 2047u) == 0u) c.y = 0u;\n"
    "        else if ((c.x & 2047u) > (c.y & 2047u)) c = c.yx;                              // ascending again\n"
    "        float ca = float(c.x & 2047u), cb = float(c.y & 2047u);\n"
    "        uint sa = (c.x >> 11u) & 127u, sb = (c.y >> 11u) & 127u;\n"
    "        float pa = sa < 64u ? float(sa) * 2.0f : (sa < 127u ? 128.0f + float(sa - 64u) * 14.0f : 1.0e6f);  // span, 1/8 m\n"
    "        float pb = sb < 64u ? float(sb) * 2.0f : (sb < 127u ? 128.0f + float(sb - 64u) * 14.0f : 1.0e6f);\n"
    "        bool inA = ca > 0.0f && y8 < ca + eps8 && y8 >= ca - pa - mar8;\n"
    "        bool inB = cb > 0.0f && y8 < cb + eps8 && y8 >= cb - pb - mar8;\n"
    "        float top = cb > 0.0f ? cb : ca;                           // the highest stored ceiling (slots ascend)\n"
    "        bool open = !inA && !inB && (ca <= 0.0f || (y8 >= top + eps8 && !ma));  // no record, or above every ceiling\n"
    "        uint r = inA ? c.x : c.y;                                  // the lower record wins when both hold y\n"
    "        float c8 = inA ? ca : cb;\n"
    "        float wf = float((r >> 18u) & 15u) * (1.0f / 15.0f);\n"
    "        float d = ht_gw_split((r >> 22u) & 15u);\n"
    "        float wu = float((r >> 26u) & 7u) * (1.0f / 7.0f), wl = float(r >> 29u) * (1.0f / 7.0f);\n"
    "        float delta = (c8 - y8) * 0.125f;                          // m below the ceiling\n"
    "        float ww = d > 0.0f ? lerp(wu, wl, smoothstep(d - pr.w, d + pr.w, delta)) : wl;\n"
    "        float wet = (inA || inB) ? lerp(ww, wf, t) : 1.0f;\n"
    "        float w = ((k & 1u) != 0u ? f.x : 1.0f - f.x) * ((k >> 1u) != 0u ? f.y : 1.0f - f.y);\n"
    "        float2 cen = g.xy + (float2(float(i0.x + (k & 1u)), float(i0.y + (k >> 1u))) + 0.5f) * cs;\n"
    "        w *= saturate(1.0f + dot(cen - p.xz, nxz) / (0.25f * cs)); // walls: cells behind the face do not vote\n"
    "        w = (inA || inB || open) ? w : 0.0f;                       // y inside a solid / between stored layers: no vote\n"
    "        kw[k] = w;\n"
    "        kwet[k] = wet;\n"
    "        kin[k] = (inA || inB) ? 1.0f : 0.0f;\n"
    "        kopen[k] = open;\n"
    "        float ko = 0.0f;                                           // 0.5.8: the cell's open30 at y: its record's, the sky bit when open\n"
    "        if (oq.x > 0u) {\n"
    "            uint ci = (i0.y + (k >> 1u)) * u.x + i0.x + (k & 1u);\n"
    "            uint bp = ci * oq.z;                                   // the cell's first bit (8 or 4 bits a cell)\n"
    "            uint hw = oq.z >> 1u;                                  // bits a slot\n"
    "            uint ov = (bb_data_uint(oq.x + 4u * (bp >> 5u)) >> (bp & 31u)) & ((1u << oq.z) - 1u);\n"
    "            uint s0 = ov & ((1u << hw) - 1u);                      // slot 0 = the cell's first uint32 as stored\n"
    "            uint s1v = ov >> hw;\n"
    "            uint sa2 = sw ? s1v : s0;                              // as c after the swap\n"
    "            uint sb2 = sw ? s0 : s1v;\n"
    "            float4 th = bb_data_float4(64704u);                    // 0.5.8.2: tile x0 z0 (16 m), 13, entries in the table\n"
    "            if (inA || inB) {\n"
    "                uint qv = inA ? sa2 : sb2;                         // the slot's value (a listed slot: its lowest record's)\n"
    "                if (th.w > 0.0f && ((r >> 19u) & 7u) == 0u && (r >> 26u) == 0u) {  // a dry slot: D4 may have merged records\n"
    "                    uint okey = ci | (inA == sw ? 4096u : 0u) | oq.y;  // the cell, the slot as stored, near / far\n"
    "                    bool go = true;                                // fixed counts, no break: the cell loop stays unrolled\n"
    "                    [unroll] for (uint sg = 0u; sg < 2u; ++sg) {      // two entries a slot (three records)\n"
    "                        if (go) {\n"
    "                            uint kk = okey | (sg << 13u);\n"
    "                            uint hh = ((kk * 2654435761u) >> 16u) % 81u;  // the key's two buckets h1, h2 (h2 never h1)\n"
    "                            uint hn = (hh + 1u + ((kk * 2246822519u) >> 16u) % 80u) % 81u;\n"
    "                            uint4 ba = bb_data_uint4(hh < 49u ? 64752u + 16u * hh : 6896u + 16u * hh);  // 49..80 at 7680\n"
    "                            uint4 bn = bb_data_uint4(hn < 49u ? 64752u + 16u * hn : 6896u + 16u * hn);\n"
    "                            uint ev = 0xffffffffu;                     // an empty lane never matches (its key bits are 65535)\n"
    "                            ev = (ba.x & 65535u) == kk ? ba.x : ev;\n"
    "                            ev = (ba.y & 65535u) == kk ? ba.y : ev;\n"
    "                            ev = (ba.z & 65535u) == kk ? ba.z : ev;\n"
    "                            ev = (ba.w & 65535u) == kk ? ba.w : ev;\n"
    "                            ev = (bn.x & 65535u) == kk ? bn.x : ev;\n"
    "                            ev = (bn.y & 65535u) == kk ? bn.y : ev;\n"
    "                            ev = (bn.z & 65535u) == kk ? bn.z : ev;\n"
    "                            ev = (bn.w & 65535u) == kk ? bn.w : ev;\n"
    "                            if (ev == 0xffffffffu || y8 < float((ev >> 16u) & 2047u) + eps8) go = false;  // none above, or y below it (c + eps)\n"
    "                            else qv = (ev >> 27u) & 15u;               // y in the record above: its open30\n"
    "                        }\n"
    "                    }\n"
    "                }\n"
    "                ko = float(qv) / float((1u << hw) - 1u);\n"
    "            } else if (open) {                                     // 0.5.8.2: the sky bit of the cell's 16 m tile\n"
    "                float2 tw = floor((g.xy + float2(float(i0.x + (k & 1u)), float(i0.y + (k >> 1u))) * cs) * 0.0625f) - th.xy;\n"
    "                uint ti = uint(tw.x) + 13u * uint(tw.y);\n"
    "                ko = float((bb_data_uint(64720u + 4u * (ti >> 5u)) >> (ti & 31u)) & 1u);\n"
    "            }\n"
    "        }\n"
    "        kop[k] = ko;\n"
    "        if (k == knear && (inA || inB) && wet <= 0.05f) nearClosed = true;\n"
    "    }\n"
    "    float2 fa = min(f, 1.0f - f);                                  // own-cell rule (D6, smooth): open neighbours of a dry nearest\n"
    "    float s1f = s1 * (1.0f - smoothstep(0.25f, 0.5f, max(fa.x, fa.y)));  // cell vote x (1 - s1f): 1 at its centre, 0 at its border\n"
    "    float ws = 0.0f, wsum = 0.0f, win = 0.0f, wo = 0.0f;\n"
    "    [unroll] for (uint k2 = 0u; k2 < 4u; ++k2) {\n"
    "        float w2 = (nearClosed && kopen[k2]) ? kw[k2] * (1.0f - s1f) : kw[k2];\n"
    "        ws += w2 * kwet[k2];\n"
    "        wsum += w2;\n"
    "        win += w2 * kin[k2];\n"
    "        wo += w2 * kop[k2];                                        // 0.5.8\n"
    "    }\n"
    "    cov = wsum > 1.0e-6f ? win / wsum : 0.0f;\n"
    "    o30 = wsum > 1.0e-6f ? wo / wsum : 0.0f;                        // 0.5.8: the votes' open30\n"
    "    return (wsum > 1.0e-6f && !sky4) ? ws / wsum : 1.0f;          // 0.5.8b: open sky still 1 exactly\n"
    "}\n"
    "// the layer at p: x dryness 0..1, y the share held by records, z the near window's weight (1 inside its band), w 1 inside a window\n"
    "float4 ht_gw_shelter(float3 p, float3 nf, float up, bool i3) {  // 0.5.8b i3: read open30 (i30 and an HT box at p)\n"
    "    float4 pr = bb_data_float4(4416u);                             // eps top wall, eps top floor, floor margin, split softness\n"
    "    float4 pb = bb_data_float4(4432u);                             // near -> far band, far fade, own-cell rule strength, 0\n"
    "    float t = smoothstep(0.50f, 0.80f, up);                        // 1 floor-like, 0 walls and Down faces\n"
    "    float2 nxz = nf.xz * (1.0f - t);\n"
    "    float en, ef, cn, cf, on3, of3;\n"
    "    float dn = 1.0f - ht_gw_shelter_level(8192u, p, nxz, t, pr, pb.z, i3 ? uint3(59456u, 0u, 8u) : uint3(0u, 0u, 0u), en, cn, on3);\n"
    "    float a = saturate(en / max(pb.x, 0.01f));\n"
    "    ht_gw_o30 = on3;                                               // 0.5.8: the pixel's open30 (near window alone)\n"
    "    if (a >= 1.0f) return float4(dn, cn, 1.0f, 1.0f);\n"
    "    float df = (1.0f - ht_gw_shelter_level(8224u, p, nxz, t, pr, pb.z, i3 ? uint3(63552u, 32768u, 4u) : uint3(0u, 0u, 0u), ef, cf, of3)) * saturate(ef / max(pb.y, 0.01f));\n"
    "    ht_gw_o30 = lerp(of3 * saturate(ef / max(pb.y, 0.01f)), on3, a);  // 0.5.8: near / far as the dryness (the far one faded)\n"
    "    return float4(lerp(df, dn, a), a > 0.0f ? cn : cf, a, (en > 0.0f || ef > 0.0f) ? 1.0f : 0.0f);\n"
    "}\n"
    "void ht_gw_wet() {\n"
    "    uint4 hdr = bb_data_uint4(16u);\n"
    "    uint flags = hdr.y;\n"
    "    if ((flags & 320u) == 0u || ht_gw_valid == 0.0f) return;  // neither the wet look (64) nor the normal check (256)\n"
    "    float4 eb = bb_data_float4(4176u);                         // the eye (world), the soft box edge\n"
    "    float3 nf = ht_gw_nf;\n"
    "    if (dot(nf, eb.xyz - ht_gw_world) < 0.0f) nf = -nf;        // the face normal turned toward the eye\n"
    "    float3 n = mrt0.xyz * 2.0f - 1.0009775f;                   // the G-buffer normal\n"
    "    float nl = length(n);\n"
    "    if ((flags & 256u) != 0u) {                                // normal check: R = |n - (-x, y, z)|, G = |n - (x, y, z)|\n"
    "        if (nl > 0.25f) {\n"
    "            float3 nn = n / nl;\n"
    "            mrt2.rgb = 0.5f * float3(length(nn - float3(-nf.x, nf.y, nf.z)), length(nn - nf), 0.0f);\n"
    "        }\n"
    "        return;\n"
    "    }\n"
    "    float4 k0 = bb_data_float4(4128u);                         // W, P, preset, view\n"
    "    if (k0.x <= 0.0f && k0.y <= 0.0f && (flags & 1024u) == 0u) return;  // dry: the same for every pixel (0.5.6: not in the Shelter view)\n"
    "    float up = nf.y;\n"
    "    float mup = smoothstep(0.50f, 0.80f, up) * smoothstep(0.35f, 0.75f, n.y);\n"
    "    float4 kw = bb_data_float4(4256u);                         // walls: aW, bW, gWall, Ww (0: Walls Off - no wall line runs)\n"
    "    float4 kn = bb_data_float4(4336u);                         // 0.5.2: kSat (V4), clean (Sheen area), yf (Down faces), xkept - 0 at the defaults\n"
    "    float mwl = 0.0f;                                          // walls: vertical and steep faces; 0 up-facing (>= 0.80), 0 down-facing (<= -0.10)\n"
    "    if (kw.w > 0.0f && up > -0.10f && up < 0.80f) mwl = (1.0f - smoothstep(0.50f, 0.80f, up)) * smoothstep(-0.10f, -0.02f, up) * smoothstep(-0.70f, -0.30f, n.y);\n"
    "    if (kn.z < 0.0f && kw.w > 0.0f && up > kn.z && up < -0.02f) mwl = smoothstep(kn.z, kn.z + 0.08f, up) * lerp(smoothstep(-0.70f, -0.30f, n.y), smoothstep(kn.z - 0.60f, kn.z - 0.20f, n.y), saturate((-0.02f - up) / 0.08f));  // Down faces (0.5.2): slopes to yf\n"
    "    if (mup <= 0.0f && mwl <= 0.0f && (flags & 1024u) == 0u) return;  // ceilings, undersides, floor texels facing away (walls with Walls Off)\n"
    "    uint nb = min(hdr.x, HT_GW_MAX_BOXES);\n"
    "    float edge = max(eb.w, 0.01f);\n"
    "    float dry = 0.0f;\n"
    "    float sub = 0.0f;\n"
    "    [loop] for (uint i = 0u; i < nb; ++i) {\n"
    "        float4 a = bb_data_float4(32u + 32u * i);\n"
    "        float4 b = bb_data_float4(48u + 32u * i);\n"
    "        float3 d = ht_gw_world - a.xyz;\n"
    "        if (abs(d.y) > b.y) continue;                          // height: hard, as the game's region test\n"
    "        float u = a.w * d.x - b.w * d.z;                       // local x (cos, 0, -sin)\n"
    "        float v = b.w * d.x + a.w * d.z;                       // local z (sin, 0, cos)\n"
    "        float s = saturate(1.0f - max(abs(u) - abs(b.x), abs(v) - b.z) / edge);  // 1 inside, 0 at edge outside (0.3.1: no seam where boxes touch)\n"
    "        if (b.x < 0.0f) sub = max(sub, s); else dry = max(dry, s);\n"
    "    }\n"
    "    float4 pm3 = bb_data_float4(4448u);                        // 0.5.8: 4460 = i30 (1: Incidence 30 with this window's open30 block)\n"
    "    float i30 = 0.0f;                                          // 1: the indoor-box merge waits for the 30 deg reduction (the layer)\n"
    "    if (pm3.x > 0.0f && pm3.w > 0.0f) i30 = 1.0f;\n"
    "    float ib = 0.0f;                                           // 0.5.7: the indoor boxes' dryness (0 while none is sent)\n"
    "    if (hdr.z > 0u) {                                          // 0.5.7 indoor boxes (hdr.z of them; 0: WET-12's lines alone)\n"
    "        uint nib = min(hdr.z, 64u);                            // 0.5.8.5: up to 64 records of 32 bytes, then their planes\n"
    "        uint po = 4608u + 32u * nib;                           // the plane pool: 16 bytes a plane, the records' planes in order\n"
    "        [loop] for (uint j = 0u; j < nib; ++j) {\n"
    "            uint o = 4608u + 32u * j;\n"
    "            float4 a = bb_data_float4(o);                      // centre xyz, cos(yaw)\n"
    "            float4 b = bb_data_float4(o + 16u);                // half sizes xyz (their sign bits: the plane count), sin(yaw)\n"
    "            float3 d = ht_gw_world - a.xyz;\n"
    "            float u = a.w * d.x - b.w * d.z;                   // local x, as the HT boxes\n"
    "            float v = b.w * d.x + a.w * d.z;                   // local z\n"
    "            float s = saturate(1.0f - max(max(abs(u) - abs(b.x), abs(v) - abs(b.z)), abs(d.y) - abs(b.y)) * 4.0f);  // 1 inside, 0 at 0.25 m outside (every face)\n"
    "            if (s <= 0.0f) continue;                           // early out: not at this box (nothing below runs)\n"
    "            uint np = (asuint(b.x) >> 31u) | ((asuint(b.y) >> 30u) & 2u) | ((asuint(b.z) >> 29u) & 4u);  // 0..4 cut planes\n"
    "            uint pp = po + 16u * ((bb_data_uint(7616u + 4u * (j >> 2u)) >> (8u * (j & 3u))) & 255u);  // its first plane (a byte a record at 7616)\n"
    "            float ps = 1.0f;                                   // cut planes n xyz, d: dry where dot(n, p) - d >= 0, 0 at 0.25 m on the wet side\n"
    "            [loop] for (uint kp = 0u; kp < np; ++kp) {\n"
    "                float4 cp = bb_data_float4(pp + 16u * kp);\n"
    "                ps = min(ps, saturate(1.0f + (dot(cp.xyz, ht_gw_world) - cp.w) * 4.0f));\n"
    "            }\n"
    "            ib = max(ib, s * ps);\n"
    "        }\n"
    "        if (i30 <= 0.0f) dry = max(dry * (1.0f - sub), ib);    // HT's SUBTRACT cancels the HT boxes only, never an indoor box\n"
    "        if (i30 <= 0.0f) sub = 0.0f;                           // 0.5.8: with i30 both wait for the layer below\n"
    "    }\n"
    "    float4 pm = bb_data_float4(4448u);                         // 0.5.6 shelter layer: mode (0: WET-11's lines), view, seq, 0\n"
    "    if (pm.x > 0.0f || (flags & 3072u) != 0u) {                // the layer, or the Shelter (1024) / Tint (2048) view\n"
    "        float bd = dry * (1.0f - sub);                         // the HT boxes' dryness (the subtractive box applied here)\n"
    "        float4 sl = float4(0.0f, 0.0f, 1.0f, 0.0f);            // the layer: dryness, share in records, near weight, data\n"
    "        float bd0 = bd;                                        // 0.5.8: the HT boxes before the 30 deg reduction (the view's orange)\n"
    "        if ((i30 > 0.0f && bd0 > 0.0f) || (pm.x > 0.0f && (bd < 0.999f || (flags & 1024u) != 0u))) sl = ht_gw_shelter(ht_gw_world, nf, up, i30 > 0.0f && bd0 > 0.0f);  // 0.5.8: one call; with i30 inside the HT boxes too (its open30)\n"
    "        if (i30 > 0.0f && bd0 > 0.0f) bd = bd0 * (1.0f - smoothstep(0.25f, 0.75f, ht_gw_o30));  // where 30 deg rain reaches\n"
    "        if (i30 > 0.0f) bd = max(bd, ib);                      // then the indoor boxes, never reduced (WET-13 merged them above)\n"
    "        if (pm.x > 0.0f) dry = max(bd, sl.x);                  // dry = the larger of the boxes and the layer\n"
    "        if (i30 > 0.0f && bd >= 0.999f && (flags & 1024u) == 0u) dry = bd;  // 0.5.8: as WET-13, no layer where the boxes leave >= 0.999\n"
    "        if (pm.x > 0.0f) sub = 0.0f;                           // SUBTRACT cancels HT boxes only (in bd), never the layer\n"
    "        if ((flags & 1024u) != 0u) {                           // the Shelter view (as Mask: the albedo only)\n"
    "            float ck = frac((floor(ht_gw_world.x * 2.0f) + floor(ht_gw_world.z * 2.0f)) * 0.5f);  // 0 / 0.5: a 0.5 m checker\n"
    "            float3 sc = mrt2.rgb * 0.6f;                       // open sky: the albedo a little darker\n"
    "            if (sl.w <= 0.0f) sc = lerp(sc, float3(0.5f, 0.5f, 0.5f), 0.8f);  // grey: no data (Shelter Off, no file, outside)\n"
    "            if (sl.y >= 0.5f && sl.x < 0.5f && bd < 0.5f) sc = lerp(sc, float3(1.0f, 0.85f, 0.0f), 0.8f);  // yellow: covered, wet\n"
    "            if (sl.x >= 0.5f && bd < 0.5f) sc = lerp(sc, float3(0.10f, 0.35f, 1.0f), 0.85f * sl.x);  // blue: the layer dries\n"
    "            if (bd >= 0.5f && sl.x < 0.5f) sc = lerp(sc, float3(1.0f, 0.10f, 0.05f), 0.85f * bd);  // red: an HT box dries\n"
    "            if (bd >= 0.5f && sl.x >= 0.5f) sc = lerp(sc, float3(0.75f, 0.10f, 1.0f), 0.85f);  // purple: both\n"
    "            if (bd0 >= 0.5f && bd < 0.5f && sl.x < 0.5f) sc = lerp(sc, float3(1.0f, 0.50f, 0.0f), 0.85f);  // orange (0.5.8): an HT box, but 30 deg rain reaches\n"
    "            if (sl.x - bd > 0.05f) sc = lerp(sc, float3(0.20f, 0.55f, 1.0f), 0.25f);  // 1.1.0: 0.5.6's Tint here (the layer dries more than the boxes)\n"
    "            if (ib >= 0.5f) sc = lerp(mrt2.rgb * 0.6f, float3(0.05f, 0.80f, 0.20f), 0.5f + 0.35f * ib);  // green (0.5.7): an indoor box dries (over every other colour)\n"
    "            if (sl.w > 0.0f && sl.z < 1.0f) sc = sc * (1.0f - 0.7f * ck * (1.0f - sl.z));  // checker: the far window decides\n"
    "            if (up <= -0.10f) sc = mrt2.rgb * 0.6f;            // ceilings, undersides: never wet\n"
    "            mrt2.rgb = sc;\n"
    "            return;\n"
    "        }\n"
    "    }\n"
    "#ifdef HT_UPPER_CATHEDRAL\n"
    "    if ((mup > 0.0f || mwl > 0.0f) && pm.x > 0.0f && dry * (1.0f-sub) < 1.0f) { uint result=ht_geo_query(ht_gw_world,up,(uint)bb_data_float4(4464u).x,true); if(result!=0u)mup=0.0f; if(result==2u)mwl=0.0f; }\n"
    "#else\n"
    "    if (mup > 0.0f && dry * (1.0f - sub) < 1.0f && pm.x > 0.0f && ht_receiver_dry(ht_gw_world, up, (uint)bb_data_float4(4464u).x)) mup = 0.0f;\n"
    "#endif\n"
    "    float m = mup * (1.0f - dry * (1.0f - sub));               // the subtractive box cancels the dryness\n"
    "    float ww = 0.0f;                                           // walls: the wall wetness here, 0..1\n"
    "    float kbw = 0.0f;                                          // walls: the baked-specular boost at ww 1\n"
    "    if (mwl > 0.0f) {\n"
    "        float4 kr = bb_data_float4(4272u);                     // walls: kRun, run width, run length (m), kBW\n"
    "        float rf = 1.0f;\n"
    "        if (kr.x > 0.0f) {                                     // vertical runs: value noise across the face x down it\n"
    "            float3 th = float3(nf.z, 0.0f, -nf.x) / max(length(nf.xz), 1.0e-3f);  // the face's horizontal tangent\n"
    "            float run = ht_gw_vnoise(float2(dot(ht_gw_world, th) / max(kr.y, 0.01f), ht_gw_world.y / max(kr.z, 0.01f)));\n"
    "            rf = lerp(1.0f - kr.x, 1.0f, smoothstep(0.35f, 0.65f, run));\n"
    "        }\n"
    "        ww = saturate(kw.w) * mwl * (1.0f - dry * (1.0f - sub)) * rf;  // the same box rule as the floors\n"
    "        kbw = kr.w;\n"
    "    }\n"
    "    if ((flags & 2048u) != 0u) {                               // 1.1.0 Tint (as the enemy's HTEW-TB-1): dry in Wet white, the rest cyan\n"
    "        float td = dry * (1.0f - sub);                         // the dryness the Wet view uses (boxes, indoor boxes, the layer)\n"
    "        if (td >= 0.5f || (mup <= 0.0f && mwl <= 0.0f)) mrt2.rgb = float3(1.0f, 1.0f, 1.0f);  // dry in Wet (also faces never wet)\n"
    "        else mrt2.rgb = lerp(mrt2.rgb, float3(0.0f, 1.0f, 1.0f), (0.35f + 0.65f * saturate(k0.x) * (1.0f - td)) * 0.8f);\n"
    "        return;\n"
    "    }\n"
    "    if (m <= 0.0f && ww <= 0.0f) return;\n"
    "    float4 k1 = bb_data_float4(4144u);                         // a, b, c (not read since 0.4.0), T\n"
    "    float4 k2 = bb_data_float4(4160u);                         // gW, gP (not read since 0.4.0), kB, fN\n"
    "    float4 q0 = bb_data_float4(4192u);                         // puddle: eR, eP, eE, kH\n"
    "    float4 q1 = bb_data_float4(4208u);                         // puddle: tint rgb, kA\n"
    "    float4 q2 = bb_data_float4(4224u);                         // puddle: gamma, L0, gPool, F0p\n"
    "    float4 q3 = bb_data_float4(4240u);                         // puddle: look, rows, dark (not read), kR (0.4.1)\n"
    "    float g = mrt1.x;\n"
    "    float3 al = mrt2.rgb;\n"
    "    float3 f0 = mrt3.rgb * mrt3.rgb;\n"
    "    float phi = saturate((0.75f - g) / 0.5f);                  // rough (porous) surfaces darken more\n"
    "    float w = saturate(k0.x) * m;\n"
    "    float hr = dot(al, float3(0.2126f, 0.7152f, 0.0722f)) / max(q2.y, 1.0e-3f);  // albedo luminance / the cobble mean L0\n"
    "    float rim = 0.0f;                                          // wet mud (0.3.x: the puddle p)\n"
    "    float pk = 0.0f;                                           // 0.5.5c-2: the puddles' keep weight (1 from the rim's start inward)\n"
    "    float pool = 0.0f;                                         // flat water, never outside the rim\n"
    "    float pc = 0.0f;                                           // 0.5.2 Sheen area Clean: the pool without the gap term\n"
    "    if (k0.y > 0.0f && k1.w > 0.0f) {\n"
    "        float fl = smoothstep(0.97f, 0.995f, up);\n"
    "        float4 ks = bb_data_float4(4400u);                     // 0.5.4 slope block: e0, e1 (Puddle slope), vtx (Slope normal), rows - 0 at 0.5.3's values\n"
    "        if (ks.y > 0.0f || ks.z > 0.0f) {                      // 12-25 / 20-35 deg or Vertex (6-14 deg + Face: 0.5.3's line alone)\n"
    "            float us = up;\n"
    "            if (ks.z > 0.0f && ht_gw_vy <= 1.0f) us = abs(ht_gw_vy);       // Vertex: the vertex normal's y (no ddx / ddy: no flicker),\n"
    "            if (ks.z > 0.0f && ht_gw_vy <= 1.0f && up < 0.0f) us = -us;    // on the side the face normal turned toward the eye has\n"
    "            fl = smoothstep(0.97f, 0.995f, us);                             // 6-14 deg: 0.5.3's edges\n"
    "            if (ks.y > 0.0f) fl = smoothstep(ks.x, ks.y, us);              // full puddles up to the first angle, none from the second\n"
    "        }\n"
    "        if (fl > 0.0f) {\n"
    "            float nu = 0.65f * ht_gw_vnoise(ht_gw_world.xz / 1.5f) + 0.35f * ht_gw_vnoise(ht_gw_world.xz / 0.4f);\n"
    "            float sd = saturate(k0.y) * (k1.w + q0.w * (1.0f - saturate(hr))) - nu;  // kH > 0: dark gaps fill first\n"
    "            rim = saturate(sd / max(q0.x, 1.0e-3f)) * fl * m;\n"
    "            pk = saturate(sd / max(q0.x, 1.0e-3f) + 1.0f) * fl;        // 0.5.5c-2: 1 at sd >= 0 (the rim, the pool), 0 one eR outside\n"
    "            float waterEdge = max(q0.z, 1.0e-3f) + min(0.070f, 2.8f * max(ht_gw_px.x,ht_gw_px.y));\n"
    "            pool = min(saturate((sd - q0.y) / waterEdge) * fl * m, rim);\n"
    "            if (kn.y > 0.0f) pc = min(saturate((saturate(k0.y) * k1.w - nu - q0.y) / waterEdge) * fl * m, saturate((saturate(k0.y) * k1.w - nu) / max(q0.x, 1.0e-3f)) * fl * m);  // Clean (0.5.2): no kH\n"
    "        }\n"
    "    }\n"
    "    if ((flags & 128u) != 0u) {                                // mask view: film cyan, wet-mud rim orange, pool magenta\n"
    "        float3 mc = lerp(al, float3(0.0f, 1.0f, 1.0f), 0.7f * w);\n"
    "        mc = lerp(mc, float3(1.0f, 0.45f, 0.0f), 0.8f * rim);\n"
    "        mrt2.rgb = lerp(mc, float3(1.0f, 0.0f, 0.85f), 0.8f * pool);\n"
    "        if (ww > 0.0f) mrt2.rgb = lerp(mrt2.rgb, float3(0.35f, 1.0f, 0.0f), 0.7f * ww);  // walls: lime\n"
    "        return;\n"
    "    }\n"
    "    float dk = 1.0f - w * (k1.x + k1.y * phi);                 // the film's darkening (0.3.x's factor, named)\n"
    "    float3 film = al * dk;\n"
    "    float ka = q1.w * rim;\n"
    "    float3 tint = q1.rgb * pow(clamp(hr, 0.05f, 4.0f), q2.x);  // the tint with the local pattern to the power gamma\n"
    "    tint *= lerp(1.0f, dk, q3.w);                              // kR 1: relative to the wet floor; kR 0: x 1 (0.4.0)\n"
    "    mrt2.rgb = film * (1.0f - ka) + tint * ka;                 // V0: tint 0, kA = c: 0.3.1's film * (1 - c p)\n"
    "    if (kn.x > 0.0f && pool > 0.0f) mrt2.rgb = max(dot(mrt2.rgb, float3(0.2126f, 0.7152f, 0.0722f)) + (mrt2.rgb - dot(mrt2.rgb, float3(0.2126f, 0.7152f, 0.0722f))) * (1.0f + kn.x * pool), (0.0f).xxx);  // V4 Clear (0.5.2): saturation in the pool\n"
    "    if (ww > 0.0f) mrt2.rgb = min(mrt2.rgb, al * (1.0f - ww * (kw.x + kw.y * phi)));  // walls: their darkening where it is the darker\n"
    "    float4 sh = bb_data_float4(4304u);                         // pool sheen (0.5.1): kS; 0.5.5c-2: gWl, kBl (0 at By look), 0\n"
    "    float gw = k2.x;                                           // 0.5.5c-2: the film's gW (Film gloss caps it)\n"
    "    if (sh.y > 0.0f) gw = k2.x * (1.0f - pk) + sh.y * pk;      // the puddle (pk 1) keeps the look's own gW\n"
    "    float g1 = lerp(g, max(g, gw), w);\n"
    "    if (ww > 0.0f) g1 = max(g1, lerp(g, max(g, kw.z), ww));   // walls: the gloss toward gWall, never lowered\n"
    "    mrt1.x = lerp(g1, max(g1, q2.z), pool);\n"
    "    float3 fw0 = lerp(f0, max(f0, (0.02f).xxx), w);\n"
    "    if (ww > 0.0f) fw0 = max(fw0, lerp(f0, max(f0, (0.02f).xxx), ww));  // walls: F0 toward 0.02, never lowered\n"
    "    float3 f2 = max(fw0, lerp(fw0, q2.www, rim));              // toward F0p in the puddle, never below the film's\n"
    "    mrt3.rgb = sqrt(f2);\n"
    "    float kb = k2.z;                                           // 0.5.5c-2: the film's kB (Film shine scales it)\n"
    "    if (sh.z > 0.0f) kb = k2.z * (1.0f - pk) + sh.z * pk;      // the puddle (pk 1) keeps the look's own kB\n"
    "    mrt5.rgb = mrt5.rgb * clamp(f2 / max(f0, (1.0e-4f).xxx), (0.25f).xxx, (4.0f).xxx) * (1.0f + kb * w);\n"
    "    if (ww > 0.0f) mrt5.rgb *= 1.0f + kbw * ww;                // walls: the baked specular boost\n"
    "    if (sh.x > 0.0f && pool > 0.0f) {                          // the pool (flat water) only, and only while Pool sheen is on\n"
    "        float3 ve = eb.xyz - ht_gw_world;                      // toward the eye, world frame (the eye at 4176)\n"
    "        float nv = saturate(ve.y * rsqrt(max(dot(ve, ve), 1.0e-8f)));  // N.V, N the pool's flat normal (0, 1, 0)\n"
    "        float c1 = 1.0f - nv;\n"
    "        float c5 = c1 * c1 * c1 * c1 * c1;                     // (1 - N.V)^5\n"
    "        float3 fe = f2 + (1.0f - f2) * (c5 * mrt1.x * mrt1.x); // the game's environment Fresnel: F0 + (1 - F0) (1 - N.V)^5 gloss^2\n"
    "        float3 m5 = mrt5.rgb;                                  // 0.5.2: mrt5 before the sheen (Sheen area Clean adds its own)\n"
    "        mrt5.rgb += (sh.x * pool) * fe * max(mrt4.rgb, (0.0f).xxx);  // the stand-in environment: the pixel's own baked light\n"
    "        if (kn.y > 0.0f) mrt5.rgb = m5 + (sh.x * smoothstep(0.25f, 0.75f, pc)) * fe * max(mrt4.rgb, (0.0f).xxx);  // Sheen area Clean (0.5.2)\n"
    "    }\n"
    "    float fw = abs(k2.w) * w;\n"
    "    if (fw > 0.0f || pool > 0.0f) {\n"
    "        float3 nfg = float3(-nf.x, nf.y, nf.z);                // the face normal in the G-buffer frame (x negated)\n"
    "        if (k2.w < 0.0f) nfg = nf;                             // fN < 0: x kept\n"
    "        float3 n1 = normalize(lerp(n / nl, nfg, fw));\n"
    "        float3 n2 = normalize(lerp(n1, float3(0.0f, 1.0f, 0.0f), pool));  // flat only in the pool\n"
    "        float4 r0 = bb_data_float4(4352u);                     // ripples (0.5.2): tilt, cell, time, rain fade - tilt 0 (Off): no ripple line\n"
    "        if (r0.x > 0.0f && r0.w > 0.0f && pool > 0.0f) {       // rain rings, on the pool only\n"
    "            float4 r1 = bb_data_float4(4368u);                 // ring speed, life, wavelength, cycle\n"
    "            float3 vr = eb.xyz - ht_gw_world;                  // toward the eye\n"
    "            float dr = max(length(vr), 1.0e-3f);\n"
    "            float fp = dr * bb_data_float4(4384u).x * rsqrt(max(vr.y / dr, 0.02f));  // m a render pixel covers here\n"
    "            float fa = 1.0f - smoothstep(0.25f, 0.5f, fp / max(r1.z, 0.005f));      // gone below 2 pixels a wavelength\n"
    "            if (fa > 0.0f) {\n"
    "                float2 rg = ht_gw_ripple(ht_gw_world.xz, r0, r1) * fa * smoothstep(0.12f,0.85f,pool);             // the rings' slope, world xz\n"
    "                float3 rn = normalize(float3(rg.x * (1.0f - 2.0f * kn.w), 1.0f, -rg.y));  // their normal, G-buffer frame\n"
    "                n2 = normalize(lerp(n1, rn, pool));\n"
    "            }\n"
    "        }\n"
    "        mrt0.xyz = n2 * 0.5f + 0.50048876f;\n"
    "    }\n"
    "}\n"
    "// ---- end of patch HTGW-WET-16 ----\n";

static const char kLiftFaces[] =
#include "ht_lift_faces.inc"
;
#include "ht_lift_wet.inc"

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

#define WFAIL(...)                                           \
    do {                                                     \
        if (why && why_n) snprintf(why, why_n, __VA_ARGS__); \
        return NULL;                                         \
    } while (0)

/* one insertion: text `ins` at offset `at` of the growing buffer */
typedef struct Ins { size_t at; const char* text; size_t len; } Ins;

const char* ht_gw_wet_fn_text(void) { return kWetFn; }

static int attr_name(const char* s) {
    size_t i = 4;
    if (!s || strncmp(s, "attr", 4) != 0 || !s[4] || strlen(s) > 8) return 0;
    for (; s[i]; ++i)
        if (s[i] < '0' || s[i] > '9') return 0;
    return 1;
}

static const char* const kVnWhy[6] = {
    "vertex normal used",
    "no vertex normal in the table (face normal only)",
    "V0: not a plain stage-input name",
    "V1/V2: not declared once before the block, or not a stage input once",
    "V3: main's copy not found once before ht_gw_pre",
    "V4/V5: lifted_main does not read it, or something else writes it",
};
const char* ht_gw_vn_reason(int code) { return code >= 1 ? kVnWhy[0] : code >= -4 ? kVnWhy[1 - code] : "?"; }

static int vn_check(const char* base, size_t bn, const char* vn, size_t blk) {
    char pat[96];
    size_t at = 0, mh = 0, pre = 0;
    if (!vn) return 0;
    if (!attr_name(vn)) return -1;
    snprintf(pat, sizeof pat, "\nstatic float4 %s;\n", vn);
    if (count_of(base, bn, pat, &at) != 1 || !(at < blk)) return -2;
    snprintf(pat, sizeof pat, "] float4 %s : IN", vn);
    if (count_of(base, bn, pat, NULL) != 1) return -2;
    if (count_of(base, bn, "\nStageOutput main(StageInput si) {\n", &mh) != 1) return -3;
    if (count_of(base, bn, "\n    ht_gw_pre();\n", &pre) != 1) return -3;
    snprintf(pat, sizeof pat, "\n    %s = si.%s;\n", vn, vn);
    if (count_of(base, bn, pat, &at) != 1 || !(mh < at && at < pre)) return -3;
    snprintf(pat, sizeof pat, " = %s;\n", vn);
    if (count_of(base, bn, pat, NULL) < 1) return -4;
    snprintf(pat, sizeof pat, "%s =", vn);
    if (count_of(base, bn, pat, NULL) != 1) return -4;
    snprintf(pat, sizeof pat, "%s.", vn);
    if (count_of(base, bn, pat, NULL) != 0) return -4;
    return 1;
}

char* ht_gw_wet_layer(const char* base, int family, const char* vn, int* vn_ok, char* why, size_t why_n) {
    static const int kMrt[4] = {0, 1, 3, 5};
    char callpat[96], pat[64];
    char decl[sizeof(kNfDecl) + sizeof(kVyDecl)];
    char set[sizeof(kNfSet) + sizeof(kVySet) + sizeof(kVyNone) + 32];
    size_t bn, a1 = 0, a2 = 0, a3 = 0, a4 = 0, blk = 0, k, total, w, prev;
    Ins ins[6];
    int use_lift;
    char* out;
    int i, j, vc;
    if (vn_ok) *vn_ok = 0;
    if (why && why_n) why[0] = 0;
    if (!base) WFAIL("no base text");
    bn = strlen(base);
    if (count_of(base, bn, "ht_gw_wet", NULL) || count_of(base, bn, "ht_gw_nf", NULL) ||
        count_of(base, bn, "ht_gw_vnoise", NULL) || count_of(base, bn, "ht_gw_hash", NULL) ||
        count_of(base, bn, "ht_gw_ripple", NULL) || count_of(base, bn, "ht_gw_rpos", NULL) || count_of(base, bn, "ht_gw_vy", NULL) ||
        count_of(base, bn, "ht_gw_shelter", NULL) || count_of(base, bn, "ht_gw_split", NULL) ||
        count_of(base, bn, "ht_gw_o30", NULL))
        WFAIL("W7: the text already holds " HT_GW_WET_ID " names");
    if (count_of(base, bn, kNfDeclAnchor, &a1) != 1) WFAIL("W1: ht_gw_up declaration not found once");
    if (count_of(base, bn, kNfSetAnchor, &a2) != 1) WFAIL("W2: ht_gw_up assignment in ht_gw_pre not found once");
    if (count_of(base, bn, kEndAnchor, &a3) != 1) WFAIL("W3: end of the HTGW-DBG-2 block not found once");
    if (family >= 0)
        snprintf(callpat, sizeof callpat, "\n    ht_gw_post();\n    ht_gw_cover(%du);\n", family);
    else
        snprintf(callpat, sizeof callpat, "\n    ht_gw_post();\n");
    if (count_of(base, bn, callpat, &a4) != 1) WFAIL("W4: the call line(s) after lifted_main not found once");
    if (count_of(base, bn, kBlockStart, &blk) != 1) WFAIL("W5: the HTGW-DBG-2 block start not found once");
    if (!(blk < a1 && a1 < a2 && a2 < a3 && a3 < a4)) WFAIL("order: W1 < W2 < W3 < W4 does not hold");
    for (j = 0; j < 4; ++j) {
        size_t at = 0;
        snprintf(pat, sizeof pat, "\nstatic float4 mrt%d;\n", kMrt[j]);
        if (count_of(base, bn, pat, &at) != 1) WFAIL("W5: \"static float4 mrt%d;\" not found once", kMrt[j]);
        if (!(at < blk)) WFAIL("W5: mrt%d is declared after the inserted block", kMrt[j]);
        snprintf(pat, sizeof pat, "\n    so.mrt%d = mrt%d;\n", kMrt[j], kMrt[j]);
        if (count_of(base, bn, pat, &at) != 1) WFAIL("W6: \"so.mrt%d = mrt%d;\" not found once", kMrt[j], kMrt[j]);
        if (!(at > a4)) WFAIL("W6: so.mrt%d is copied before the call line", kMrt[j]);
    }
    {
        size_t at = 0;
        if (count_of(base, bn, "\nstatic float4 mrt4;\n", &at) != 1) WFAIL("W5: \"static float4 mrt4;\" not found once");
        if (!(at < blk)) WFAIL("W5: mrt4 is declared after the inserted block");
    }
    vc = vn_check(base, bn, vn, blk);
    if (vn_ok) *vn_ok = vc;
    snprintf(decl, sizeof decl, "%s%s", kNfDecl, kVyDecl);
    if (vc == 1) {
        char vs[sizeof(kVySet) + 32];
        snprintf(vs, sizeof vs, kVySet, vn, vn);
        snprintf(set, sizeof set, "%s%s", kNfSet, vs);
    } else {
        snprintf(set, sizeof set, "%s%s", kNfSet, kVyNone);
    }
    ins[0].at = a1 + sizeof(kNfDeclAnchor) - 1;
    ins[0].text = decl;
    ins[1].at = a2 + sizeof(kNfSetAnchor) - 1;
    ins[1].text = set;
    use_lift = strstr(base,"// GXFlver_ColDifSpcBumpDOL_Gbuf.ppo (bb10e440)") != NULL || strstr(base,"// GXFlver_ColDifSpcBumpDOL_Gbuf_[A].ppo (1c3953c6)") != NULL;
    ins[2].at = a3;
    ins[2].text = use_lift ? kLiftFaces : "";
    ins[3].at = a3;
    ins[3].text = ht_receiver_hlsl();
    ins[4].at = a3;
    ins[4].text = use_lift ? kWetFnLift : kWetFn;
    ins[5].at = a4 + strlen(callpat);
    ins[5].text = kCall;
    total = bn;
    for (k = 0; k < 6; ++k) {
        ins[k].len = strlen(ins[k].text);
        total += ins[k].len;
    }
    out = (char*)malloc(total + 1);
    if (!out) WFAIL("out of memory");
    w = 0;
    prev = 0;
    for (k = 0; k < 6; ++k) { /* the insertion points ascend (checked above) */
        memcpy(out + w, base + prev, ins[k].at - prev);
        w += ins[k].at - prev;
        memcpy(out + w, ins[k].text, ins[k].len);
        w += ins[k].len;
        prev = ins[k].at;
    }
    memcpy(out + w, base + prev, bn - prev);
    w += bn - prev;
    out[w] = 0;
    /* self-check: one of each insertion, the call right after the existing call line(s) */
    {
        char seq[160];
        if (family >= 0)
            snprintf(seq, sizeof seq, "\n    lifted_main();\n    ht_gw_post();\n    ht_gw_cover(%du);\n    ht_gw_wet();\n", family);
        else
            snprintf(seq, sizeof seq, "\n    lifted_main();\n    ht_gw_post();\n    ht_gw_wet();\n");
        i = count_of(out, w, seq, NULL) == 1 && count_of(out, w, "ht_gw_wet();", NULL) == 1 &&
            count_of(out, w, "void ht_gw_wet() {", NULL) == 1 && count_of(out, w, decl, NULL) == 1 &&
            count_of(out, w, set, NULL) == 1 && count_of(out, w, kEndAnchor, NULL) == 1 &&
            count_of(out, w, "    ht_gw_vy = ", NULL) == 1 && count_of(out, w, "static float  ht_gw_vy;", NULL) == 1 &&
            count_of(out, w, "#include \"bbhost.hlsli\"\n", NULL) == 1 && count_of(out, w, "lifted_main();", NULL) == 1;
        if (!i) {
            free(out);
            WFAIL("self-check of the " HT_GW_WET_ID " text failed");
        }
    }
    return out;
}

char* ht_gw_patch_wet(const char* src, size_t n, const char* attr, const char* cb, const char* header, int family, const char* vn,
                      int* wet_ok, int* vn_ok, char* why, size_t why_n) {
    char* base;
    char* out;
    char wwhy[200];
    if (wet_ok) *wet_ok = 0;
    if (vn_ok) *vn_ok = 0;
    base = ht_gw_patch_cover(src, n, attr, cb, header, family, why, why_n);
    if (!base) return NULL;
    wwhy[0] = 0;
    out = ht_gw_wet_layer(base, family, vn, vn_ok, wwhy, sizeof wwhy);
    if (!out) { /* the debug-only text: the wet look off for this shader */
        if (why && why_n) snprintf(why, why_n, "%s", wwhy);
        return base;
    }
    free(base);
    if (wet_ok) *wet_ok = 1;
    if (why && why_n) why[0] = 0;
    return out;
}
