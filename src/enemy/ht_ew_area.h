/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Area wetness W per map slot for enemies and objects.
 */
#ifndef HT_EW_AREA_H
#define HT_EW_AREA_H
#ifdef __cplusplus
extern "C" {
#endif

#define HT_EW_WET_S 30.0   /* = HT_GW_AUTO_WET_S: rain, W 0 -> 1 */
#define HT_EW_DRY_S 180.0  /* = HT_GW_AUTO_FILM_DRY_S: no rain, W 1 -> 0 */
#define HT_EW_FAST 10.0
#define HT_EW_SNAP 1.0e-9  /* = HT_GW_AUTO_SNAP */
#define HT_EW_SLOTS 15

typedef struct HtEwArea {
    double W[HT_EW_SLOTS];
    double t_last[HT_EW_SLOTS]; /* the clock at the slot's last update */
    int seen[HT_EW_SLOTS];
    int cur;
    double t; /* the in-world clock, s */
} HtEwArea;

/* W after dt s (>= 0) of rain (1) or none (0) at the rate multiplier `rate` (> 0; else only the clamp). NaN = 0. */
double ht_ew_area_advance(double W, double dt, int rain, double rate);
void ht_ew_area_init(HtEwArea* a);
double ht_ew_area_enter(HtEwArea* a, int slot, double rate);
/* advance the clock by dt (>= 0) with rain `rain` on the current slot */
void ht_ew_area_step(HtEwArea* a, double dt, int rain, double rate);
double ht_ew_area_now(const HtEwArea* a);
/* the current slot starts over at dry (Auto fast chosen) */
void ht_ew_area_restart(HtEwArea* a);
#ifdef __cplusplus
}
#endif
#endif
