/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_ew_area.c - see ht_ew_area.h. The W lines are ground-wet 0.5.5's ht_gw_auto.c, line for line. */
#include "ht_ew_area.h"

#include <string.h>

static double clampd(double x, double lo, double hi) { return x > lo ? (x < hi ? x : hi) : lo; } /* NaN: lo */

/* within HT_EW_SNAP of one of the n edges: that edge */
static double snap(double v, const double* e, int n) {
    int i;
    for (i = 0; i < n; ++i)
        if (v > e[i] - HT_EW_SNAP && v < e[i] + HT_EW_SNAP) return e[i];
    return v;
}

double ht_ew_area_advance(double W0, double dt, int rain, double rate) {
    static const double kW[2] = {0.0, 1.0};
    double W = clampd(W0, 0.0, 1.0);
    if (dt > 0.0 && rate > 0.0) {
        if (rain) {
            if (W < 1.0) { /* ht_gw_auto_advance: the film first */
                const double need = (1.0 - W) * HT_EW_WET_S / rate;
                if (dt < need) {
                    W = snap(W + dt * rate / HT_EW_WET_S, kW, 2);
                    dt = 0.0;
                } else {
                    dt -= need;
                    W = 1.0;
                }
            }
        } else {
            W -= dt * rate / HT_EW_DRY_S;
        }
    }
    return snap(clampd(W, 0.0, 1.0), kW, 2);
}

void ht_ew_area_init(HtEwArea* a) {
    memset(a, 0, sizeof(*a));
    a->cur = -1;
}

double ht_ew_area_enter(HtEwArea* a, int slot, double rate) {
    double away = 0.0;
    if (slot < 0 || slot >= HT_EW_SLOTS || slot == a->cur) return 0.0;
    a->cur = slot;
    if (a->seen[slot]) {
        away = a->t - a->t_last[slot];
        if (away > 0.0)
            a->W[slot] = ht_ew_area_advance(a->W[slot], away, 0, rate);
        else
            away = 0.0;
    } else {
        a->W[slot] = 0.0;
        a->seen[slot] = 1;
        away = -1.0;
    }
    a->t_last[slot] = a->t;
    return away;
}

void ht_ew_area_step(HtEwArea* a, double dt, int rain, double rate) {
    if (!(dt > 0.0)) dt = 0.0;
    a->t += dt;
    if (a->cur < 0) return;
    a->W[a->cur] = ht_ew_area_advance(a->W[a->cur], dt, rain, rate);
    a->t_last[a->cur] = a->t;
}

double ht_ew_area_now(const HtEwArea* a) { return a->cur >= 0 ? a->W[a->cur] : 0.0; }

void ht_ew_area_restart(HtEwArea* a) {
    if (a->cur >= 0) a->W[a->cur] = 0.0;
}
