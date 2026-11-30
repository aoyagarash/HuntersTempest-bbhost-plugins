// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Aoyagarash
// ---- patch HTGW-LEAF-2 (hunters_tempest_wet 1.1.0-L2): the leaves (GXFlver_Grass_Gbuf_[A], PS dbeccd9c), called after ht_gw_post ----
// 1.1.0-L2 LEAF: world position from frame_info (inv_view_proj at 4480): ht_gw_world is made by the leaf ht_gw_pre from attr2
// (= the VS's gl_Position, y negated to bbhost's clip) and the plugin's upload of BbFrameInfo.now.inv_view_proj (no cb read).
// View Grid shows it: the 1 m pattern must continue from the floor onto the leaves and stay still while the camera is still.
// The look is the floor film's at the same W (4128.x): albedo x (1 - w (a + b phi)), gloss toward gW, F0 toward 0.02 (never
// lowered), the baked specular factor as the film's (this PS writes mrt5.rgb 0); w = W x up gate x (1 - dryness). The dryness
// is the floors' (HT boxes with the soft edge and SUBTRACT, the indoor boxes, the shelter layer, Incidence 15, Surface1's
// receivers). up = the G-buffer normal's y (the game flips back faces: a leaf seen from below faces down and stays dry).
// No puddle, ripple, wall, down-face or normal change. Mask: the film's cyan. Tint / Shelter: the floors' colours.
// Flags: 64 wet, 128 mask, 256 normal check (leaves keep the game's output), 1024 Shelter, 2048 Tint, 4096 View Grid
// (1 m world checker by floor(x) + floor(z), the floors' 1 m lines, white lines every 10 m), 8192 Leaves Off (main sets
// ht_gw_valid 0 before lifted_main, so ht_gw_post and this function leave the game's output).
void ht_gw_leaf() {
    uint4 hdr = bb_data_uint4(16u);
    uint flags = hdr.y;
    if (ht_gw_valid == 0.0f) return;
    if ((flags & 4096u) != 0u) {                               // View Grid (the proof of the world position)
        float2 c = floor(ht_gw_world.xz);
        float ck = frac((c.x + c.y) * 0.5f);                   // 0 / 0.5: a 1 m checker
        float3 col = lerp(mrt2.rgb, ck < 0.25f ? float3(1.0f, 0.55f, 0.05f) : float3(0.05f, 0.45f, 1.0f), 0.75f);
        float2 f = abs(frac(ht_gw_world.xz + 0.5f) - 0.5f);    // m to the nearest whole metre: the floors' 1 m lines (ht_gw_post)
        float2 t = max(ht_gw_px * 0.75f, 0.006f);
        float2 g = saturate(1.0f - f / t) * saturate(2.0f - 8.0f * ht_gw_px);
        col *= 1.0f - 0.8f * max(g.x, g.y);
        float2 f10 = abs(frac(ht_gw_world.xz * 0.1f + 0.5f) - 0.5f) * 10.0f;  // m to the nearest 10 m line
        float2 g10 = saturate(1.0f - f10 / (2.0f * t));
        col = lerp(col, float3(1.0f, 1.0f, 1.0f), max(g10.x, g10.y));
        mrt2.rgb = col;
        return;
    }
    if ((flags & 64u) == 0u || (flags & 256u) != 0u) return;   // the wet look only (the normal check: the game's own output)
    float4 eb = bb_data_float4(4176u);                         // the eye (world), the soft box edge
    float4 k0 = bb_data_float4(4128u);                         // W, P, preset, view
    if (k0.x <= 0.0f && k0.y <= 0.0f && (flags & 1024u) == 0u) return;  // dry: the same for every pixel (as the floors)
    float3 n = mrt0.xyz * 2.0f - 1.0009775f;                   // the G-buffer normal (the game flipped back faces)
    float nl = length(n);
    if (nl <= 0.25f) return;
    n = n / nl;
    float up = n.y;
    float3 nf = float3(-n.x, n.y, n.z);                        // world frame (the floors' G-buffer x negated); only the layer's wall offset reads xz
    float mup = smoothstep(0.50f, 0.80f, up) * smoothstep(0.35f, 0.75f, up);  // the floors' gate (face and G-buffer y: one normal here)
    if (mup <= 0.0f && (flags & 1024u) == 0u) return;          // steep and down-facing leaves: never wet (no walls, no down faces)
    uint nb = min(hdr.x, HT_GW_MAX_BOXES);
    float edge = max(eb.w, 0.01f);
    float dry = 0.0f;
    float sub = 0.0f;
    [loop] for (uint i = 0u; i < nb; ++i) {
        float4 a = bb_data_float4(32u + 32u * i);
        float4 b = bb_data_float4(48u + 32u * i);
        float3 d = ht_gw_world - a.xyz;
        if (abs(d.y) > b.y) continue;                          // height: hard, as the game's region test
        float u = a.w * d.x - b.w * d.z;                       // local x (cos, 0, -sin)
        float v = b.w * d.x + a.w * d.z;                       // local z (sin, 0, cos)
        float s = saturate(1.0f - max(abs(u) - abs(b.x), abs(v) - b.z) / edge);  // 1 inside, 0 at edge outside
        if (b.x < 0.0f) sub = max(sub, s); else dry = max(dry, s);
    }
    float4 pm3 = bb_data_float4(4448u);                        // 4460 = i30 (1: Incidence 15 with this window's open30 block)
    float i30 = 0.0f;
    if (pm3.x > 0.0f && pm3.w > 0.0f) i30 = 1.0f;
    float ib = 0.0f;                                           // the indoor boxes' dryness (0 while none is sent)
    if (hdr.z > 0u) {
        uint nib = min(hdr.z, 64u);
        uint po = 4608u + 32u * nib;
        [loop] for (uint j = 0u; j < nib; ++j) {
            uint o = 4608u + 32u * j;
            float4 a = bb_data_float4(o);
            float4 b = bb_data_float4(o + 16u);
            float3 d = ht_gw_world - a.xyz;
            float u = a.w * d.x - b.w * d.z;
            float v = b.w * d.x + a.w * d.z;
            float s = saturate(1.0f - max(max(abs(u) - abs(b.x), abs(v) - abs(b.z)), abs(d.y) - abs(b.y)) * 4.0f);
            if (s <= 0.0f) continue;
            uint np = (asuint(b.x) >> 31u) | ((asuint(b.y) >> 30u) & 2u) | ((asuint(b.z) >> 29u) & 4u);
            uint pp = po + 16u * ((bb_data_uint(7616u + 4u * (j >> 2u)) >> (8u * (j & 3u))) & 255u);
            float ps = 1.0f;
            [loop] for (uint kp = 0u; kp < np; ++kp) {
                float4 cp = bb_data_float4(pp + 16u * kp);
                ps = min(ps, saturate(1.0f + (dot(cp.xyz, ht_gw_world) - cp.w) * 4.0f));
            }
            ib = max(ib, s * ps);
        }
        if (i30 <= 0.0f) dry = max(dry * (1.0f - sub), ib);    // HT's SUBTRACT cancels the HT boxes only, never an indoor box
        if (i30 <= 0.0f) sub = 0.0f;
    }
    float4 pm = bb_data_float4(4448u);                         // the shelter layer: mode, view, seq, 0
    if (pm.x > 0.0f || (flags & 3072u) != 0u) {
        float bd = dry * (1.0f - sub);
        float4 sl = float4(0.0f, 0.0f, 1.0f, 0.0f);
        float bd0 = bd;
        if ((i30 > 0.0f && bd0 > 0.0f) || (pm.x > 0.0f && (bd < 0.999f || (flags & 1024u) != 0u))) sl = ht_gw_shelter(ht_gw_world, nf, up, i30 > 0.0f && bd0 > 0.0f);
        if (i30 > 0.0f && bd0 > 0.0f) bd = bd0 * (1.0f - smoothstep(0.25f, 0.75f, ht_gw_o30));
        if (i30 > 0.0f) bd = max(bd, ib);
        if (pm.x > 0.0f) dry = max(bd, sl.x);
        if (i30 > 0.0f && bd >= 0.999f && (flags & 1024u) == 0u) dry = bd;
        if (pm.x > 0.0f) sub = 0.0f;
        if ((flags & 1024u) != 0u) {                           // the Shelter view (the floors' colours)
            float ck = frac((floor(ht_gw_world.x * 2.0f) + floor(ht_gw_world.z * 2.0f)) * 0.5f);
            float3 sc = mrt2.rgb * 0.6f;
            if (sl.w <= 0.0f) sc = lerp(sc, float3(0.5f, 0.5f, 0.5f), 0.8f);
            if (sl.y >= 0.5f && sl.x < 0.5f && bd < 0.5f) sc = lerp(sc, float3(1.0f, 0.85f, 0.0f), 0.8f);
            if (sl.x >= 0.5f && bd < 0.5f) sc = lerp(sc, float3(0.10f, 0.35f, 1.0f), 0.85f * sl.x);
            if (bd >= 0.5f && sl.x < 0.5f) sc = lerp(sc, float3(1.0f, 0.10f, 0.05f), 0.85f * bd);
            if (bd >= 0.5f && sl.x >= 0.5f) sc = lerp(sc, float3(0.75f, 0.10f, 1.0f), 0.85f);
            if (bd0 >= 0.5f && bd < 0.5f && sl.x < 0.5f) sc = lerp(sc, float3(1.0f, 0.50f, 0.0f), 0.85f);
            if (sl.x - bd > 0.05f) sc = lerp(sc, float3(0.20f, 0.55f, 1.0f), 0.25f);
            if (ib >= 0.5f) sc = lerp(mrt2.rgb * 0.6f, float3(0.05f, 0.80f, 0.20f), 0.5f + 0.35f * ib);
            if (sl.w > 0.0f && sl.z < 1.0f) sc = sc * (1.0f - 0.7f * ck * (1.0f - sl.z));
            if (up <= -0.10f) sc = mrt2.rgb * 0.6f;
            mrt2.rgb = sc;
            return;
        }
    }
    if (mup > 0.0f && dry * (1.0f - sub) < 1.0f && pm.x > 0.0f && ht_receiver_dry(ht_gw_world, up, (uint)bb_data_float4(4464u).x)) mup = 0.0f;
    float m = mup * (1.0f - dry * (1.0f - sub));
    if ((flags & 2048u) != 0u) {                               // Tint (the floors'): dry in Wet white, the rest cyan
        float td = dry * (1.0f - sub);
        if (td >= 0.5f || mup <= 0.0f) mrt2.rgb = float3(1.0f, 1.0f, 1.0f);
        else mrt2.rgb = lerp(mrt2.rgb, float3(0.0f, 1.0f, 1.0f), (0.35f + 0.65f * saturate(k0.x) * (1.0f - td)) * 0.8f);
        return;
    }
    if (m <= 0.0f) return;
    float4 k1 = bb_data_float4(4144u);                         // a, b, c (not read), T
    float4 k2 = bb_data_float4(4160u);                         // gW (Film gloss caps it), gP (not read), kB, fN (not used: no normal change)
    float g = mrt1.x;
    float3 al = mrt2.rgb;
    float3 f0 = mrt3.rgb * mrt3.rgb;
    float phi = saturate((0.75f - g) / 0.5f);                  // this PS writes gloss 0: phi 1
    float w = saturate(k0.x) * m;
    if ((flags & 128u) != 0u) {                                // Mask: the film's cyan
        mrt2.rgb = lerp(al, float3(0.0f, 1.0f, 1.0f), 0.7f * w);
        return;
    }
    mrt2.rgb = al * (1.0f - w * (k1.x + k1.y * phi));          // the film's darkening
    mrt1.x = lerp(g, max(g, k2.x), w);                         // the film's gloss
    float3 f2 = lerp(f0, max(f0, (0.02f).xxx), w);             // the film's F0 (this PS writes 0)
    mrt3.rgb = sqrt(f2);
    mrt5.rgb = mrt5.rgb * clamp(f2 / max(f0, (1.0e-4f).xxx), (0.25f).xxx, (4.0f).xxx) * (1.0f + k2.z * w);  // the film's line (mrt5.rgb is 0 here)
}
// ---- end of patch HTGW-LEAF-2 ----
