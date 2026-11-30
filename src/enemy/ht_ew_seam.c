/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Map meters for the enemies' area wetness.
 */
#include "ht_ew_seam.h"

int ht_ew_seam_rain(int slot, int cur, int rain_cur, int ht_weather, int stone) {
    if (slot == cur) return rain_cur ? 1 : 0;
    if (slot >= 0 && slot < HT_EW_SEAM_HT_MAPS) return (ht_weather || stone) ? 1 : 0;
    return stone ? 1 : 0; /* m36_00 and elsewhere, not current: the stone only */
}

void ht_ew_seam_rains(int cur, int rain_cur, int ht_weather, int stone, int rain[HT_EW_SLOTS]) {
    int k;
    for (k = 0; k < HT_EW_SLOTS; ++k) rain[k] = ht_ew_seam_rain(k, cur, rain_cur, ht_weather, stone);
}

void ht_ew_seam_dry(HtEwArea* a) {
    int k;
    for (k = 0; k < HT_EW_SLOTS; ++k) {
        a->W[k] = 0.0;
        a->t_last[k] = 0.0;
        a->seen[k] = 0;
    }
    if (a->cur >= 0 && a->cur < HT_EW_SLOTS) {
        a->seen[a->cur] = 1;
        a->t_last[a->cur] = a->t;
    }
}

void ht_ew_seam_area(HtEwArea* a, double dt, const int rain[HT_EW_SLOTS], double rate) {
    int k;
    if (!(dt > 0.0)) dt = 0.0;
    for (k = 0; k < HT_EW_SLOTS; ++k) {
        if (k == a->cur) continue;
        if (!a->seen[k]) {
            a->W[k] = 0.0; /* as a first visit: dry */
            a->seen[k] = 1;
        }
        a->W[k] = ht_ew_area_advance(a->W[k], dt, rain[k], rate);
        a->t_last[k] = a->t;
    }
}
