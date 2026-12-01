/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_sheen.h - ht_ground_wet_debug 0.5.1: the Pool sheen row's numbers (the sheen block HtGwSheen at 4304 of the
 * shader data, ht_gw_patch.h; read by patch HTGW-WET-7, ht_gw_wet.c). Pure C17. The row only chooses numbers:
 * switching it compiles nothing.
 *
 *   Pool sheen   Off (default) / Weak / Strong
 *   What it is for (the user's 11-21 video): BB has no environment reflection (v040_study\puddles\PUDDLES.md 2.4-2.5),
 *   so a pool looks glossy only where a light, the baked lightmap direction (mrt5) or an on-screen SSR hit sits in
 *   the mirror direction, and like matte mud from the other side. The sheen is a faint always-on reflection in the
 *   pool (flat-water weight "pool" only), stronger at grazing angles, added to the baked specular mrt5 - standing in
 *   for the missing sky (v051_sheen\SHEEN.md):
 *       mrt5.rgb += k x pool x F x max(mrt4.rgb, 0),   F = F0 + (1 - F0) (1 - N.V)^5 gloss^2
 *   F the game's own environment Fresnel with the pool's F0 and gloss, N = (0, 1, 0), V = normalize(eye - world) (the
 *   eye = the wet block's 4176); mrt4 = the pixel's own baked diffuse light (its lightmap term), so the sheen follows
 *   the local brightness. k is the stand-in sky's radiance per unit of that light: 1.0 would be a uniform sky exactly
 *   as bright as the baked light; Weak 0.4, Strong 0.8 (SHEEN.md 3: Cathedral Ward plaza, Heavy, pool / film floor
 *   0.52 with Off -> grazing (N.V 0.2) 0.85 Weak / 1.18 Strong, looking down +8% / +15% on screen; a lamp's highlight
 *   stays 6 to 253 times Strong's grazing sheen).
 *
 *   The block (32 bytes; HTGW-WET-7 reads only 4304.x):
 *               4304  k  s0 s1 s2     k = the row's strength (0 for Off: the shader runs no sheen line); s = spare, 0
 *               4320  c0 c1 c2 row    c = spare, 0; row = information (0 Off, 1 Weak, 2 Strong)
 *   Off sends all 32 bytes as zeros (0.5.0's bytes 0..4303 are unchanged by this row). */
#ifndef HT_GW_SHEEN_H
#define HT_GW_SHEEN_H
#include "ht_gw_patch.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { HT_GW_SHEEN_OFF = 0, HT_GW_SHEEN_WEAK = 1, HT_GW_SHEEN_STRONG = 2, HT_GW_SHEENS = 3 };
#define HT_GW_SHEEN_DEFAULT HT_GW_SHEEN_OFF
extern const char* const HT_GW_SHEEN_NAMES[HT_GW_SHEENS]; /* "Off", "Weak", "Strong" */
extern const float HT_GW_SHEEN_K[HT_GW_SHEENS];           /* 0, 0.4, 0.8 (v051_sheen SHEEN.md) */

/* the sheen block for the Pool sheen row `row` (out of range: the default, Off) */
void ht_gw_sheen_fill(int row, HtGwSheen* out);
/* Config / menu text -> the row's index, -1 when unknown. Case-insensitive, surrounding blanks and quotes ignored. */
int ht_gw_sheen_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
