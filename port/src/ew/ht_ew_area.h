/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_ew_area.h - ht_enemy_wet_debug 0.2.0 (e002): the area wetness W per map slot, ground-wet 0.5.5's Look Auto film W.
 *
 * The W lines of ht_gw_auto.c (GroundWet_Proto_20261120\v055\plugin\src, ht_gw_auto_advance / _enter / _step / _now) copied
 * with W alone (ground-wet's c and S never feed its W): the same constants, the same order of operations and the same snap,
 * so the characters and the ground agree to the bit on the same clock (the mock host compares them with v055's own code):
 *   rain:    + rate / 30 per s (0 -> 1 in 30 s)          dry: - rate / 180 per s (1 -> 0 in 180 s)
 *   rate 1 (Auto) or 10 (Auto fast); within 1e-9 of 0 / 1 a value snaps to it
 *   15 slots (ht_gw_slot_of: the 13 HT maps, m36_00, elsewhere); entering a slot seen before applies the time away as dry
 *   (closed form, at the rate of that moment); a slot never seen starts dry. Pure C17. */
#ifndef HT_EW_AREA_H
#define HT_EW_AREA_H
#ifdef __cplusplus
extern "C" {
#endif

#define HT_EW_WET_S 30.0   /* = HT_GW_AUTO_WET_S: rain, W 0 -> 1 */
#define HT_EW_DRY_S 180.0  /* = HT_GW_AUTO_FILM_DRY_S: no rain, W 1 -> 0 */
#define HT_EW_FAST 10.0    /* = HT_GW_AUTO_FAST: "Auto fast" */
#define HT_EW_SNAP 1.0e-9  /* = HT_GW_AUTO_SNAP */
#define HT_EW_SLOTS 15

typedef struct HtEwArea {
    double W[HT_EW_SLOTS];
    double t_last[HT_EW_SLOTS]; /* the clock at the slot's last update */
    int seen[HT_EW_SLOTS];
    int cur;  /* -1 before the first slot */
    double t; /* the in-world clock, s */
} HtEwArea;

/* W after dt s (>= 0) of rain (1) or none (0) at the rate multiplier `rate` (> 0; else only the clamp). NaN = 0. */
double ht_ew_area_advance(double W, double dt, int rain, double rate);
void ht_ew_area_init(HtEwArea* a);
/* make `slot` current: a slot seen before gets the time away as dry; a first visit starts dry. Returns the time away (0 for
 * the current slot or a first visit), or -1 for a first visit. */
double ht_ew_area_enter(HtEwArea* a, int slot, double rate);
/* advance the clock by dt (>= 0) with rain `rain` on the current slot */
void ht_ew_area_step(HtEwArea* a, double dt, int rain, double rate);
/* the current slot's W (0 before any slot) */
double ht_ew_area_now(const HtEwArea* a);
/* the current slot starts over at dry (Auto fast chosen) */
void ht_ew_area_restart(HtEwArea* a);
#ifdef __cplusplus
}
#endif
#endif
