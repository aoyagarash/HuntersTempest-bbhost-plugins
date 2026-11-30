/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Look Auto: per-area film, puddle coverage and look step over time.
 */
/* ht_gw_auto.c - see ht_gw_auto.h. */
#include "ht_gw_auto.h"

#include "ht_gw_nucdf.h"
#include "ht_gw_puddle.h"
#include "ht_gw_ramp.h"

#include <string.h>

typedef char gw_nucdf_n[HT_GW_NUCDF_N == 257 ? 1 : -1];
#define NT (HT_GW_NUCDF_N - 1)

double ht_gw_nu_cdf(double T) {
    double x;
    int k;
    if (!(T > 0.0)) return 0.0; /* NaN too */
    if (T >= 1.0) return 1.0;
    x = T * (double)NT;
    k = (int)x;
    if (k >= NT) return HT_GW_NUCDF[NT];
    return HT_GW_NUCDF[k] + (HT_GW_NUCDF[k + 1] - HT_GW_NUCDF[k]) * (x - (double)k);
}

double ht_gw_nu_inv(double c) {
    int lo = 0, hi = NT; /* HT_GW_NUCDF[lo] <= c < HT_GW_NUCDF[hi] */
    if (!(c > 0.0)) return 0.0;
    if (c >= HT_GW_NUCDF[NT]) return 1.0;
    while (hi - lo > 1) {
        const int mid = (lo + hi) / 2;
        if (HT_GW_NUCDF[mid] <= c)
            lo = mid;
        else
            hi = mid;
    }
    return ((double)lo + (c - HT_GW_NUCDF[lo]) / (HT_GW_NUCDF[hi] - HT_GW_NUCDF[lo])) / (double)NT;
}

float ht_gw_auto_T_high(int amount) { return ht_gw_amount_T(&HT_GW_PRESET[2], amount); }

double ht_gw_auto_cmax(int amount) { return ht_gw_nu_cdf((double)ht_gw_auto_T_high(amount)); }

float ht_gw_auto_T(double c) { return c > 0.0 ? (float)ht_gw_nu_inv(c) : 0.0f; }

static double clampd(double x, double lo, double hi) { return x > lo ? (x < hi ? x : hi) : lo; } /* NaN: lo */

/* within HT_GW_AUTO_SNAP of one of the n edges: that edge */
static double snap(double v, const double* e, int n) {
    int i;
    for (i = 0; i < n; ++i)
        if (v > e[i] - HT_GW_AUTO_SNAP && v < e[i] + HT_GW_AUTO_SNAP) return e[i];
    return v;
}

void ht_gw_auto_advance(HtGwAutoState* st, double dt, int rain, double rate, double c0, double cmax) {
    double W, c, S;
    cmax = clampd(cmax, 0.0, 1.0);
    c0 = clampd(c0, 0.0, cmax);
    W = clampd(st->W, 0.0, 1.0);
    c = clampd(st->c, 0.0, cmax);
    S = clampd(st->S, 0.0, 2.0);
    if (dt > 0.0 && rate > 0.0) {
        if (rain) {
            if (W < 1.0) { /* the film first; c and S wait */
                const double need = (1.0 - W) * HT_GW_AUTO_WET_S / rate;
                if (dt < need) {
                    static const double kW[2] = {0.0, 1.0};
                    W = snap(W + dt * rate / HT_GW_AUTO_WET_S, kW, 2);
                    dt = 0.0;
                } else {
                    dt -= need;
                    W = 1.0;
                }
            }
            if (W == 1.0) {
                if (c < c0) c = c0; /* the first puddles at once, at c_start */
                if (dt > 0.0) {
                    c += dt * rate * (cmax - c0) / HT_GW_AUTO_GROW_S;
                    S += dt * rate / HT_GW_AUTO_STEP_S;
                }
            }
        } else {
            W -= dt * rate / HT_GW_AUTO_FILM_DRY_S;
            c -= dt * rate * cmax / HT_GW_AUTO_PUDDLE_DRY_S;
            S -= dt * rate * 2.0 / HT_GW_AUTO_LOOK_DRY_S;
        }
    }
    {
        static const double kS[3] = {0.0, 1.0, 2.0};
        static const double kW[2] = {0.0, 1.0};
        double kc[3];
        kc[0] = 0.0;
        kc[1] = c0;
        kc[2] = cmax;
        st->W = snap(clampd(W, 0.0, 1.0), kW, 2);
        st->c = snap(clampd(c, 0.0, cmax), kc, 3);
        st->S = snap(clampd(S, 0.0, 2.0), kS, 3);
    }
}

void ht_gw_auto_init(HtGwAuto* a) {
    memset(a, 0, sizeof(*a));
    a->cur = -1;
}

double ht_gw_auto_enter(HtGwAuto* a, int slot, double rate, double c0, double cmax) {
    double away = 0.0;
    if (slot < 0 || slot >= 15 || slot == a->cur) return 0.0;
    a->cur = slot;
    if (a->seen[slot]) {
        away = a->t - a->t_last[slot];
        if (away > 0.0)
            ht_gw_auto_advance(&a->s[slot], away, 0, rate, c0, cmax);
        else
            away = 0.0;
    } else {
        memset(&a->s[slot], 0, sizeof(a->s[slot]));
        a->seen[slot] = 1;
    }
    a->t_last[slot] = a->t;
    return away;
}

void ht_gw_auto_step(HtGwAuto* a, double dt, int rain, double rate, double c0, double cmax) {
    if (!(dt > 0.0)) dt = 0.0;
    a->t += dt;
    if (a->cur < 0) return;
    ht_gw_auto_advance(&a->s[a->cur], dt, rain, rate, c0, cmax);
    a->t_last[a->cur] = a->t;
}

HtGwAutoState ht_gw_auto_now(const HtGwAuto* a) {
    HtGwAutoState z;
    if (a->cur >= 0) return a->s[a->cur];
    memset(&z, 0, sizeof z);
    return z;
}

const char* ht_gw_auto_stage(const HtGwAutoState* st, int rain, double cmax) {
    if (!(st->W > 0.0) && !(st->c > 0.0) && !(st->S > 0.0)) return "dry";
    if (!rain) return st->c > 0.0 ? "drying" : "drying, puddles gone";
    if (st->W < 1.0) return "dry..LOW";
    if (st->S < 1.0) return "LOW..MID";
    if (st->S < 2.0 || st->c < cmax) return "MID..HIGH";
    return "HIGH";
}
