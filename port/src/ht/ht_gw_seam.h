/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_seam.h - ht_ground_wet_debug 0.5.8.3: one wetness on both sides of a map seam ("map meters"). Pure C17, no host calls.
 *
 * 0.5.8.2 kept each area slot's states (Look Auto's W / c / S, the fixed looks' W / P / wall W, the soak S) only while the player
 * was in that slot: a slot left behind was frozen and dried in closed form on the way back, a slot never entered started dry.
 * The shader takes the current slot's values for every floor on screen, so the floors on the far side of a door switched with
 * the player (Astra, 11-24, the m24_00 / m28_00 door: W 1.00 -> 0.00 -> 1.00 -> 0.08; the 03:15 log of 11-24 the same).
 *
 * 0.5.8.3: every slot runs every frame on the same in-world clock (the caller's dt), each with its own rain signal:
 *   the current slot       : 0.5.8.2's signal (the map's HT flags, the m36 storm, the test stone), unchanged;
 *   another HT map (0..12) : the HT weather OR the stone. HT rains in all its 13 maps while the goods 198612 are held: each
 *                            map's event sets its flag 0.1 s after the player enters and clears it 2.5-3 s after the player
 *                            leaves (m24 maps among themselves 0.25 s; v030_study rain_events_v37.txt), so a map's own flag says
 *                            nothing once the player is out of it. The HT weather is the current map's HT term (S or X) while
 *                            the block is an HT map, else the last one seen in an HT map (held in the Dream, m36, elsewhere);
 *   m36_00, not current    : the stone only (the storm is read only in m36): it dries while away, as in 0.5.8.2;
 *   elsewhere, not current : the stone only.
 * So the 13 HT slots hold the same values at every frame from the plugin's start, and both sides of every HT seam show the same
 * wetness (every index.txt neighbour pair but m35_00 / m36_00 is HT / HT). A running slot's t_last follows the clock (no time
 * away on the way back) and its seen flag is set. The current slot's lines are 0.5.8.2's, so a run that never changes slot
 * uploads 0.5.8.2's bytes; the config key map_meters = off gives 0.5.8.2's per-slot memory exactly (nothing here runs). */
#ifndef HT_GW_SEAM_H
#define HT_GW_SEAM_H
#include "ht_gw_auto.h"
#include "ht_gw_ramp.h"
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_SEAM_SLOTS 15
#define HT_GW_SEAM_HT_MAPS 13 /* slots 0..12 = HT_GW_RAIN_MAP */

/* the rain signal of `slot` (0..14) with the current slot `cur` (its 0.5.8.2 signal rain_cur), the HT weather and the stone */
int ht_gw_seam_rain(int slot, int cur, int rain_cur, int ht_weather, int stone);
/* all 15 signals into rain[] */
void ht_gw_seam_rains(int cur, int rain_cur, int ht_weather, int stone, int rain[HT_GW_SEAM_SLOTS]);
/* every slot but a->cur: Auto's state by dt (>= 0) with rain[slot], as ht_gw_auto_step runs the current one (call it after
 * ht_gw_auto_step, which advanced the clock); t_last = the clock, seen = 1 */
void ht_gw_seam_auto(HtGwAuto* a, double dt, const int rain[HT_GW_SEAM_SLOTS], double rate, double c0, double cmax);
/* the same for the soak S (information only since 0.5.4) */
void ht_gw_seam_soak(HtGwSoak* k, double dt, const int rain[HT_GW_SEAM_SLOTS], double rate);
/* every slot but r->cur: a fixed look's W / P / wall W by dt with rain[slot], through ht_gw_ramp_step itself (call it after
 * ht_gw_ramp_step); t_last = the clock, seen = 1 */
void ht_gw_seam_ramp(HtGwRamp* r, double dt, const int rain[HT_GW_SEAM_SLOTS], const HtGwPreset* p);
/* Look Auto: slot `slot` (not the current one) holds W / P / wall W as ht_gw_ramp_hold gives the current one (call it after
 * ht_gw_ramp_hold); t_last = the clock, seen = 1 */
void ht_gw_seam_hold(HtGwRamp* r, int slot, double W, double P, double Ww);
/* 0.5.8.6 (ht_gw_warp.h, a warp): every slot dry as a first visit - the current one 0 with seen 1 and t_last = the clock (what
 * its _enter leaves on a first visit), every other one all 0 and not seen (map meters start it dry on the next frame) */
void ht_gw_seam_dry_ramp(HtGwRamp* r);
void ht_gw_seam_dry_soak(HtGwSoak* s);
void ht_gw_seam_dry_auto(HtGwAuto* a);
#ifdef __cplusplus
}
#endif
#endif
