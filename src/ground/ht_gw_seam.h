/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Map meters: one wetness on both sides of a map seam.
 */
#ifndef HT_GW_SEAM_H
#define HT_GW_SEAM_H
#include "ht_gw_auto.h"
#include "ht_gw_ramp.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_SEAM_SLOTS 15
#define HT_GW_SEAM_HT_MAPS 13 /* slots 0..12 = HT_GW_RAIN_MAP */

int ht_gw_seam_rain(int slot, int cur, int rain_cur, int ht_weather, int stone);
/* all 15 signals into rain[] */
void ht_gw_seam_rains(int cur, int rain_cur, int ht_weather, int stone, int rain[HT_GW_SEAM_SLOTS]);
/* every slot but a->cur: Auto's state by dt (>= 0) with rain[slot], as ht_gw_auto_step runs the current one (call it after
 * ht_gw_auto_step, which advanced the clock); t_last = the clock, seen = 1 */
void ht_gw_seam_auto(HtGwAuto* a, double dt, const int rain[HT_GW_SEAM_SLOTS], double rate, double c0, double cmax);
void ht_gw_seam_soak(HtGwSoak* k, double dt, const int rain[HT_GW_SEAM_SLOTS], double rate);
void ht_gw_seam_ramp(HtGwRamp* r, double dt, const int rain[HT_GW_SEAM_SLOTS], const HtGwPreset* p);
/* Look Auto: slot `slot` (not the current one) holds W / P / wall W as ht_gw_ramp_hold gives the current one (call it after
 * ht_gw_ramp_hold); t_last = the clock, seen = 1 */
void ht_gw_seam_hold(HtGwRamp* r, int slot, double W, double P, double Ww);
void ht_gw_seam_dry_ramp(HtGwRamp* r);
void ht_gw_seam_dry_soak(HtGwSoak* s);
void ht_gw_seam_dry_auto(HtGwAuto* a);
#ifdef __cplusplus
}
#endif
#endif
