/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Map meters for the enemies' area wetness.
 */
#ifndef HT_EW_SEAM_H
#define HT_EW_SEAM_H
#include "ht_ew_area.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HT_EW_SEAM_HT_MAPS 13 /* slots 0..12 = HT_GW_RAIN_MAP */

int ht_ew_seam_rain(int slot, int cur, int rain_cur, int ht_weather, int stone);
/* all 15 signals into rain[] (= ht_gw_seam_rains) */
void ht_ew_seam_rains(int cur, int rain_cur, int ht_weather, int stone, int rain[HT_EW_SLOTS]);
void ht_ew_seam_area(HtEwArea* a, double dt, const int rain[HT_EW_SLOTS], double rate);
void ht_ew_seam_dry(HtEwArea* a);
#ifdef __cplusplus
}
#endif
#endif
