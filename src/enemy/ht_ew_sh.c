/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shelter layer for enemies, corpses and objects: shader pieces.
 */
#include "ht_ew_sh.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kS1At[] =
    "// Before lifted_main. Off (and Wet where W is 0): nothing. Else the world from HT_EW_POS (PositionInView) and the scene cb's\n";

static const char kS1[] =
    "// ---- ht_enemy_wet_debug e014: the shelter map HTEW-SH-1 (the user's 11-26 plan A), inserted by the plugin ----\n"
    "// The ground's own map: the plugin reads ground-wet's .htws files (read only, its checks) and builds its window with its code\n"
    "// (ht_gw_shelter.c); the functions below are ground-wet 0.5.8.6's ht_gw_split / ht_gw_shelter_level / ht_gw_shelter (HTGW-WET-16)\n"
    "// with the names ht_gw_ -> ht_ew_sh_ and the offsets 4416 / 4432 / 8192 / 8224 -> 7568 / 7584 / 8720 / 8752 only.\n"
    "//  7568  float4  eps top wall 0.15, eps of the floor-like rule (characters: 0.15 too), floor margin 0.5, split softness 0.25\n"
    "//  7584  float4  near -> far band 4, far fade 8, own-cell rule strength 1, 0\n"
    "//  7600  float4  mode (1: the window is on the GPU; 0: e013's lines alone), window seq, 0, 0;  7616: map number, over 2, CRC16, load\n"
    "//  8720  near header, 8752 far header (float4 x0 z0 cs base, uint4 nx nz cells_at valid), cells 8 B (2 records): the ground's\n"
    "//        window 528 bytes higher (its cells_at say 8784 / 41552). 1.1.0-S3: a pixel uses its face normal (ht_ew_fn, turned\n"
    "//        toward the eye at 60048) as the ground does: t, the wall look-ahead half a cell along it, the wall profile (no eye:\n"
    "//        floor-like, t 1). 1.1.0-S4: open30 (i3: Incidence 15 inside an HT box) from the ground's whole open30 block in the\n"
    "//        enemy's GPU slot at the device address of 7632 (vk::RawBufferLoad): +16 near open30, +4112 far open30, +5264 tile\n"
    "//        header, +5280 tile sky bits, +5312 the table's 81 buckets (bucket b at +5312 + 16 b). The open30 is the ground's at the\n"
    "//        pixel (its ht_gw_shelter): gr calls (the ground's eps 0.15 / -0.30 and tie rule), near, and short of full near weight the\n"
    "//        far level too: lerp(far o30 x saturate(far edge / 8), near o30, a). The dryness keeps the enemy's rules.\n"
    "static float ht_ew_sh_o30;  // 0.5.8: written by ht_ew_sh_layer, read right after the call\n"
    "static float3 ht_ew_fn;     // 1.1.0-S3: cross(ddx, ddy) of the world position (S5 in ht_ew_pre; signed, not unit)\n"
    "static uint64_t ht_ew_o30a; // 1.1.0-S4: the device address of the open30 slot (7632), set by ht_ew_sh_layer at i3\n"
    "uint ht_ew_o30u(uint o) { return vk::RawBufferLoad<uint>(ht_ew_o30a + (uint64_t)o, 4); }     // 1.1.0-S4: a slot word\n"
    "uint4 ht_ew_o30u4(uint o) { return vk::RawBufferLoad<uint4>(ht_ew_o30a + (uint64_t)o, 16); }  // 1.1.0-S4: 16 slot bytes\n"
    "// the wall profile's split depth { 0, 0.5, 1, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10, 12, 15, 20, 30 }[k] without an indexed array\n"
    "float ht_ew_sh_split(uint k) {\n"
    "    float f = float(k);\n"
    "    return k <= 6u ? 0.5f * f : (k <= 9u ? f - 3.0f : (k <= 12u ? 2.0f * f - 12.0f : (k == 13u ? 15.0f : (k == 14u ? 20.0f : 30.0f))));\n"
    "}\n"
    "// one window level at p: wetness 0..1 (1 adds nothing); edge = m to its usable border (0 outside); cov = the votes' share in a record\n"
    "// 0.5.8: oq = open30 bytes, (0.5.8.2) the table key's level bit, bits a cell (8 near, 4 far; oq.x 0: none); o30 = the votes' open30\n"
    "float ht_ew_sh_level(uint hb, float3 p, float2 nxz, float t, float4 pr, float s1, uint3 oq, bool gr, out float edge, out float cov, out float o30) {\n"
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
    "    float eps8 = (gr ? lerp(0.15f, -0.30f, t) : lerp(pr.x, pr.y, t)) * 8.0f;  // a record holds y below c + eps (S3 gr: the ground's 4416)\n"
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
    "        bool useA = gr ? inA : (inA && (!inB || y8 < ca - 1.0f));  // 1.1.0 tie rule; S3 gr: the ground's (the lower record)\n"
    "        uint r = useA ? c.x : c.y;                                 // only while y is more than 0.125 m under its ceiling\n"
    "        float c8 = useA ? ca : cb;\n"
    "        float wf = float((r >> 18u) & 15u) * (1.0f / 15.0f);\n"
    "        float d = ht_ew_sh_split((r >> 22u) & 15u);\n"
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
    "            uint ov = (ht_ew_o30u(oq.x + 4u * (bp >> 5u)) >> (bp & 31u)) & ((1u << oq.z) - 1u);  // S4: the slot\n"
    "            uint s0 = ov & ((1u << hw) - 1u);                      // slot 0 = the cell's first uint32 as stored\n"
    "            uint s1v = ov >> hw;\n"
    "            uint sa2 = sw ? s1v : s0;                              // as c after the swap\n"
    "            uint sb2 = sw ? s0 : s1v;\n"
    "            float4 th = asfloat(ht_ew_o30u4(5264u));               // 0.5.8.2: tile x0 z0 (16 m), 13, entries (S4: the slot's +5264)\n"
    "            if (inA || inB) {\n"
    "                uint qv = useA ? sa2 : sb2;                        // the slot's value (a listed slot: its lowest record's)\n"
    "                if (th.w > 0.0f && ((r >> 19u) & 7u) == 0u && (r >> 26u) == 0u) {  // a dry slot: D4 may have merged records\n"
    "                    uint okey = ci | (useA == sw ? 4096u : 0u) | oq.y;  // the cell, the slot as stored, near / far\n"
    "                    bool go = true;                                // fixed counts, no break: the cell loop stays unrolled\n"
    "                    [unroll] for (uint sg = 0u; sg < 2u; ++sg) {      // two entries a slot (three records)\n"
    "                        if (go) {\n"
    "                            uint kk = okey | (sg << 13u);\n"
    "                            uint hh = ((kk * 2654435761u) >> 16u) % 81u;  // the key's two buckets h1, h2 (h2 never h1)\n"
    "                            uint hn = (hh + 1u + ((kk * 2246822519u) >> 16u) % 80u) % 81u;\n"
    "                            uint4 ba = ht_ew_o30u4(5312u + 16u * hh);  // S4: the 81 buckets in a row at the slot's +5312\n"
    "                            uint4 bn = ht_ew_o30u4(5312u + 16u * hn);\n"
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
    "                ko = float((ht_ew_o30u(5280u + 4u * (ti >> 5u)) >> (ti & 31u)) & 1u);  // S4: the slot's +5280\n"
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
    "float4 ht_ew_sh_layer(float3 p, float3 nf, float up, bool i3) {  // 0.5.8b i3: read open30 (i30 and an HT box at p)\n"
    "    float4 pr = bb_data_float4(7568u);                             // eps top wall, eps top floor, floor margin, split softness\n"
    "    float4 pb = bb_data_float4(7584u);                             // near -> far band, far fade, own-cell rule strength, 0\n"
    "    float t = smoothstep(0.50f, 0.80f, up);                        // 1 floor-like, 0 walls and Down faces\n"
    "    float2 nxz = nf.xz * (1.0f - t);\n"
    "    float en, ef, cn, cf, on3, of3;\n"
    "    float dn = 1.0f - ht_ew_sh_level(8720u, p, nxz, t, pr, pb.z, uint3(0u, 0u, 0u), false, en, cn, on3);  // S3: the dryness, the enemy's rules\n"
    "    float a = saturate(en / max(pb.x, 0.01f));\n"
    "    ht_ew_sh_o30 = 0.0f;                                           // S3: 0 unless i3\n"
    "    if (i3) {                                                      // S4: the ground's ht_gw_shelter open30 at this pixel (its eps, tie rule)\n"
    "        uint2 ht_ew_oa = bb_data_uint2(7632u);                     // S4: the slot's device address (i30 1: this window's block)\n"
    "        ht_ew_o30a = ((uint64_t)ht_ew_oa.y << 32u) | (uint64_t)ht_ew_oa.x;\n"
    "        float eh = 0.0f, oh3 = 0.0f;\n"
    "        uint nl = (a >= 1.0f) ? 1u : 2u;                           // S4: the near gr level; not a >= 1 the far one too (the far block is\n"
    "        [loop] for (uint lv = 0u; lv < nl; ++lv) {                 //     in the slot now); one copy of the call, as the compile time asks\n"
    "            float eg, cg, og;\n"
    "            ht_ew_sh_level(lv == 0u ? 8720u : 8752u, p, nxz, t, pr, pb.z, lv == 0u ? uint3(16u, 0u, 8u) : uint3(4112u, 32768u, 4u), true, eg, cg, og);\n"
    "            if (lv == 0u) on3 = og;                                // the ground's near call: on3\n"
    "            else {                                                 // its far call: ef, of3\n"
    "                eh = eg;\n"
    "                oh3 = og;\n"
    "            }\n"
    "        }\n"
    "        ht_ew_sh_o30 = on3;                                        // the ground: the pixel's open30 (near window alone)\n"
    "        if (!(a >= 1.0f)) ht_ew_sh_o30 = lerp(oh3 * saturate(eh / max(pb.y, 0.01f)), on3, a);  // the ground's: far faded (as the dryness)\n"
    "    }\n"
    "    if (a >= 1.0f) return float4(dn, cn, 1.0f, 1.0f);\n"
    "    float df = (1.0f - ht_ew_sh_level(8752u, p, nxz, t, pr, pb.z, uint3(0u, 0u, 0u), false, ef, cf, of3)) * saturate(ef / max(pb.y, 0.01f));\n"
    "    return float4(lerp(df, dn, a), a > 0.0f ? cn : cf, a, (en > 0.0f || ef > 0.0f) ? 1.0f : 0.0f);\n"
    "}\n";

static const char kS2At[] =
    "        bx = max(bx, ib);                                      // the ground's dry = max(dry (1 - sub), ib): SUBTRACT never cancels it\n"
    "    }\n";

static const char kS2[] =
    "    float ht_ew_sbo = bx;                                      // e014: box(p) before the shelter map (Tint: the map's own share)\n"
    "    float ht_ew_shd = 0.0f;                                    // e014: the shelter map's dryness here (0 while mode 0)\n"
    "    float4 ht_ew_sm = bb_data_float4(7600u);                   // e014: mode (1: the ground's window at 8720 is on the GPU), seq; S3: .z i30\n"
    "    float ht_ew_bh = dry * (1.0f - sub);                       // S3: the HT boxes' own dryness (the ground's bd0; before the indoor boxes)\n"
    "    bool ht_ew_i3 = ht_ew_sm.x > 0.0f && ht_ew_sm.z > 0.0f && ht_ew_bh > 0.0f;  // S3: Incidence 15 inside an HT box (the ground's i3)\n"
    "    if (ht_ew_i3 || (ht_ew_sm.x > 0.0f && bx < 0.999f)) {      // e014: the ground's rule (no layer where the boxes leave >= 0.999)\n"
    "        float3 ht_ew_nf = float3(0.0f, 1.0f, 0.0f);            // S3: the face normal toward the eye (floor-like without an eye)\n"
    "        float4 ht_ew_ey = bb_data_float4(60048u);              // S3: the frame_info eye, valid (the plant block)\n"
    "        float ht_ew_fl = dot(ht_ew_fn, ht_ew_fn);\n"
    "        if (ht_ew_ey.w > 0.5f && ht_ew_fl > 1.0e-24f && ht_ew_fl < 1.0e24f) {  // NaN / inf / no area: floor-like\n"
    "            ht_ew_nf = ht_ew_fn * rsqrt(ht_ew_fl);\n"
    "            if (dot(ht_ew_nf, ht_ew_ey.xyz - ht_ew_world) < 0.0f) ht_ew_nf = -ht_ew_nf;  // turned toward the eye (the ground's rule)\n"
    "        }\n"
    "        ht_ew_shd = ht_ew_sh_layer(ht_ew_world, ht_ew_nf, ht_ew_nf.y, ht_ew_i3).x;  // S3: the ground's t, look-ahead, open30 at i3\n"
    "        if (ht_ew_i3) bx = max(ht_ew_bh * (1.0f - smoothstep(0.25f, 0.75f, ht_ew_sh_o30)), ib);  // S3: where 15 deg rain reaches; ib never reduced\n"
    "        ht_ew_sbo = bx;                                        // S3: the boxes after the reduction (Tint)\n"
    "        if (!(ht_ew_i3 && bx >= 0.999f)) bx = max(bx, ht_ew_shd);  // dry = max(box(p), ib, the map); S3: as the ground, none at bx >= 0.999\n"
    "    }\n";

static const char kS5At[] = "    ht_ew_world = w;\n";
static const char kS5[] = "    ht_ew_fn = cross(ddx(w), ddy(w));                          // 1.1.0-S3: the face normal (S2 turns it toward the eye)\n";

static const char kS3At[] =
    "        if (ib >= 0.5f) ht_ew_ts = 2.0f;                       // e009: green - an indoor box dries\n";

static const char kS3[] =
    "        if (ht_ew_shd >= 0.5f && ht_ew_sbo < 0.5f) ht_ew_ts = 3.0f;  // e014: blue - the shelter map dries (no box did)\n";

static const char kS4At[] =
    "        if (ht_ew_ts > 1.5f) {\n"
    "            tc = float3(0.05f, 0.80f, 0.20f);                  // e009: green, as ground-wet's indoor boxes\n"
    "        }\n";

static const char kS4[] =
    "        if (ht_ew_ts > 2.5f) {\n"
    "            tc = float3(0.10f, 0.35f, 1.0f);                   // e014: blue, as ground-wet's Shelter view (the layer dries)\n"
    "        }\n";

const char* ht_ew_sh_piece(int k) {
    switch (k) {
        case 0: return kS1At;
        case 1: return kS1;
        case 2: return kS2At;
        case 3: return kS2;
        case 4: return kS3At;
        case 5: return kS3;
        case 6: return kS4At;
        case 7: return kS4;
        case 8: return kS5At;
        case 9: return kS5;
        default: return NULL;
    }
}

static void say(char* why, size_t n, const char* what) {
    if (why && n) snprintf(why, n, "%s", what);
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
static char* insert_at(const char* s, size_t at, const char* with) {
    const size_t n = strlen(s), wl = strlen(with);
    char* o = (char*)malloc(n + wl + 1);
    if (!o) return NULL;
    memcpy(o, s, at);
    memcpy(o + at, with, wl);
    memcpy(o + at + wl, s + at, n - at + 1);
    return o;
}

char* ht_ew_sh_ps(const char* text, char* why, size_t why_n) {
    const char *a1, *a2, *a3, *a4, *a5;
    char *t4, *t3, *t2, *t5, *t1;
    size_t o1, o2, o3, o4, o5;
    if (!text) { say(why, why_n, "no text"); return NULL; }
    if (strstr(text, "ht_ew_sh_") || strstr(text, "ht_ew_shd") || strstr(text, "ht_ew_sbo")) { say(why, why_n, "already has a shelter piece"); return NULL; }
    if (count_of(text, kS1At, &a1) != 1) { say(why, why_n, "S1's anchor (ht_ew_pre's doc line) not exactly once"); return NULL; }
    if (count_of(text, kS2At, &a2) != 1) { say(why, why_n, "S2's anchor (box(p) = max(box(p), ib)) not exactly once"); return NULL; }
    if (count_of(text, kS3At, &a3) != 1) { say(why, why_n, "S3's anchor (the indoor boxes' green) not exactly once"); return NULL; }
    if (count_of(text, kS4At, &a4) != 1) { say(why, why_n, "S4's anchor (the green colour) not exactly once"); return NULL; }
    if (count_of(text, kS5At, &a5) != 1) { say(why, why_n, "S5's anchor (ht_ew_pre's world position) not exactly once"); return NULL; }
    if (!(a1 < a5 && a5 < a2 && a2 < a3 && a3 < a4)) { say(why, why_n, "the anchors are not in the order S1 < S5 < S2 < S3 < S4"); return NULL; }
    o1 = (size_t)(a1 - text);
    o2 = (size_t)(a2 - text) + strlen(kS2At);
    o3 = (size_t)(a3 - text) + strlen(kS3At);
    o4 = (size_t)(a4 - text) + strlen(kS4At);
    o5 = (size_t)(a5 - text) + strlen(kS5At);
    /* the last insertion point first, so the earlier offsets stay valid */
    t4 = insert_at(text, o4, kS4);
    if (!t4) return NULL;
    t3 = insert_at(t4, o3, kS3);
    free(t4);
    if (!t3) return NULL;
    t2 = insert_at(t3, o2, kS2);
    free(t3);
    if (!t2) return NULL;
    t5 = insert_at(t2, o5, kS5);
    free(t2);
    if (!t5) return NULL;
    t1 = insert_at(t5, o1, kS1);
    free(t5);
    say(why, why_n, "S1 S5 S2 S3 S4 in");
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
char* ht_ew_sh_ps_strip(const char* text) {
    char *a, *b, *c, *d, *e;
    if (!text) return NULL;
    a = cut_once(text, kS1);
    b = a ? cut_once(a, kS2) : NULL;
    c = b ? cut_once(b, kS3) : NULL;
    d = c ? cut_once(c, kS4) : NULL;
    e = d ? cut_once(d, kS5) : NULL;
    free(a);
    free(b);
    free(c);
    free(d);
    return e;
}
