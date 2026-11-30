/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Map meters: one wetness on both sides of a map seam.
 */
#include "ht_gw_seam.h"

#include <string.h>

int ht_gw_seam_rain(int slot, int cur, int rain_cur, int ht_weather, int stone) {
    if (slot == cur) return rain_cur ? 1 : 0;
    if (slot >= 0 && slot < HT_GW_SEAM_HT_MAPS) return (ht_weather || stone) ? 1 : 0;
    return stone ? 1 : 0; /* m36_00 and elsewhere, not current: the stone only */
}

void ht_gw_seam_rains(int cur, int rain_cur, int ht_weather, int stone, int rain[HT_GW_SEAM_SLOTS]) {
    int k;
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) rain[k] = ht_gw_seam_rain(k, cur, rain_cur, ht_weather, stone);
}

void ht_gw_seam_auto(HtGwAuto* a, double dt, const int rain[HT_GW_SEAM_SLOTS], double rate, double c0, double cmax) {
    int k;
    if (!(dt > 0.0)) dt = 0.0;
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) {
        if (k == a->cur) continue;
        if (!a->seen[k]) {
            memset(&a->s[k], 0, sizeof a->s[k]); /* as a first visit: dry */
            a->seen[k] = 1;
        }
        ht_gw_auto_advance(&a->s[k], dt, rain[k], rate, c0, cmax);
        a->t_last[k] = a->t;
    }
}

void ht_gw_seam_soak(HtGwSoak* s, double dt, const int rain[HT_GW_SEAM_SLOTS], double rate) {
    int k;
    if (!(dt > 0.0)) dt = 0.0;
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) {
        if (k == s->cur) continue;
        if (!s->seen[k]) {
            s->S[k] = 0.0;
            s->seen[k] = 1;
        }
        s->S[k] = ht_gw_soak_advance(s->S[k], dt, rain[k], rate);
        s->t_last[k] = s->t;
    }
}

void ht_gw_seam_ramp(HtGwRamp* r, double dt, const int rain[HT_GW_SEAM_SLOTS], const HtGwPreset* p) {
    static HtGwRamp tmp;
    int k;
    if (!(dt > 0.0)) dt = 0.0;
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) {
        HtGwRampSlot s;
        if (k == r->cur) continue;
        if (!r->s[k].seen) {
            memset(&r->s[k], 0, sizeof r->s[k]); /* as a first visit: dry */
            r->s[k].seen = 1;
        }
        tmp = *r;
        tmp.cur = k;
        ht_gw_ramp_step(&tmp, dt, rain[k], p);
        s = tmp.s[k];
        s.t_last = r->t;
        s.seen = 1;
        r->s[k] = s;
    }
}

void ht_gw_seam_dry_ramp(HtGwRamp* r) {
    int k;
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) memset(&r->s[k], 0, sizeof r->s[k]);
    if (r->cur >= 0 && r->cur < HT_GW_SEAM_SLOTS) {
        r->s[r->cur].seen = 1;
        r->s[r->cur].t_last = r->t;
    }
}

void ht_gw_seam_dry_soak(HtGwSoak* s) {
    int k;
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) {
        s->S[k] = 0.0;
        s->t_last[k] = 0.0;
        s->seen[k] = 0;
    }
    if (s->cur >= 0 && s->cur < HT_GW_SEAM_SLOTS) {
        s->seen[s->cur] = 1;
        s->t_last[s->cur] = s->t;
    }
}

void ht_gw_seam_dry_auto(HtGwAuto* a) {
    int k;
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) {
        memset(&a->s[k], 0, sizeof a->s[k]);
        a->t_last[k] = 0.0;
        a->seen[k] = 0;
    }
    if (a->cur >= 0 && a->cur < HT_GW_SEAM_SLOTS) {
        a->seen[a->cur] = 1;
        a->t_last[a->cur] = a->t;
    }
}

void ht_gw_seam_hold(HtGwRamp* r, int slot, double W, double P, double Ww) {
    static HtGwRamp tmp;
    HtGwRampSlot s;
    if (slot < 0 || slot >= HT_GW_SEAM_SLOTS || slot == r->cur) return;
    tmp = *r;
    tmp.cur = slot;
    ht_gw_ramp_hold(&tmp, 0.0, W, P, Ww);
    s = tmp.s[slot];
    s.t_last = r->t;
    s.seen = 1;
    r->s[slot] = s;
}
