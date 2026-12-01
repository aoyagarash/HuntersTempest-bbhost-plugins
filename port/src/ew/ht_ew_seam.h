/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_ew_seam.h - ht_enemy_wet_debug 0.9.0 (e009): ground-wet 0.5.8.3's "map meters" for the enemies' area wetness W.
 * Pure C17, no host calls.
 *
 * e008 (= ground-wet 0.5.5 / 0.5.8.2) kept each area slot's W only while the player was in that slot: a slot left behind was
 * frozen and dried in closed form on the way back, a slot never entered started dry. The shader takes the current slot's W
 * for every enemy on screen, so the enemies on the far side of a door switched with the player (the user, 11-24, the church
 * door m24_00 / m28_00: "the ground was fixed at the seam, but the enemies' wetness went away").
 *
 * e009 = ground-wet 0.5.8.3 (GroundWet_Proto_20261120\v0583\plugin\src\ht_gw_seam.c, its rain lines copied here unchanged):
 * every slot runs every frame on the same in-world clock (the caller's dt), each with its own rain signal:
 *   the current slot       : e008's signal (the map's HT flags, the m36 storm, the test stone), unchanged;
 *   another HT map (0..12) : the HT weather OR the stone (HT's per-map flags rise 0.1 s after entering and drop 2.5-3 s after
 *                            leaving, so a map the player is not in cannot use its own flag). The HT weather is the current
 *                            map's HT term (S or X) while the block is an HT map, else the last value seen (the caller holds it);
 *   m36_00, not current    : the stone only (it dries while away, as before);
 *   elsewhere, not current : the stone only.
 * A running slot's t_last follows the clock (no time away on the way back) and its seen flag is set (a slot first run starts
 * dry). The W lines are ht_ew_area_advance (= ground-wet's ht_gw_auto_advance W lines), so the 13 HT slots hold the ground's
 * W bit for bit. The current slot's lines stay e008's: a run that never changes slot uploads e008's bytes; the config key
 * map_meters = Off gives e008's per-slot memory exactly (nothing here runs). */
#ifndef HT_EW_SEAM_H
#define HT_EW_SEAM_H
#include "ht_ew_area.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HT_EW_SEAM_HT_MAPS 13 /* slots 0..12 = HT_GW_RAIN_MAP */

/* the rain signal of `slot` (0..14) with the current slot `cur` (its e008 signal rain_cur), the HT weather and the stone
 * (= ground-wet 0.5.8.3's ht_gw_seam_rain) */
int ht_ew_seam_rain(int slot, int cur, int rain_cur, int ht_weather, int stone);
/* all 15 signals into rain[] (= ht_gw_seam_rains) */
void ht_ew_seam_rains(int cur, int rain_cur, int ht_weather, int stone, int rain[HT_EW_SLOTS]);
/* every slot but a->cur: W by dt (>= 0) with rain[slot] at `rate`, as ht_ew_area_step runs the current one (call it after
 * ht_ew_area_step, which advanced the clock); t_last = the clock, seen = 1 (a slot not seen before starts at 0)
 * (= ground-wet 0.5.8.3's ht_gw_seam_auto, its W lines) */
void ht_ew_seam_area(HtEwArea* a, double dt, const int rain[HT_EW_SLOTS], double rate);
/* e011 (a warp, ht_gw_warp.h): every slot dry as a first visit (= ground-wet 0.5.8.6's ht_gw_seam_dry_auto on the W) */
void ht_ew_seam_dry(HtEwArea* a);
#ifdef __cplusplus
}
#endif
#endif
