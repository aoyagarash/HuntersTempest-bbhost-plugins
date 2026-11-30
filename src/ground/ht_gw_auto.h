/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Look Auto: per-area film, puddle coverage and look step over time.
 */
#ifndef HT_GW_AUTO_H
#define HT_GW_AUTO_H
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_AUTO_WET_S 30.0         /* rain: the film W 0 -> 1 */
#define HT_GW_AUTO_GROW_S 120.0       /* rain, W 1: c c_start -> c_max (and S 0 -> 2) */
#define HT_GW_AUTO_STEP_S 60.0        /* rain, W 1: one look step (S + 1) */
#define HT_GW_AUTO_FILM_DRY_S 180.0   /* no rain: W 1 -> 0 */
#define HT_GW_AUTO_PUDDLE_DRY_S 150.0 /* no rain: c c_max -> 0 */
#define HT_GW_AUTO_LOOK_DRY_S 150.0   /* no rain: S 2 -> 0 */
#define HT_GW_AUTO_FAST 10.0
#define HT_GW_AUTO_CSTART 0.010
#define HT_GW_AUTO_SNAP 1.0e-9

typedef struct HtGwAutoState {
    double W; /* film, 0..1 */
    double c; /* puddle coverage of a flat floor, 0..c_max */
    double S; /* look step, 0..2 (0 Light, 1 Medium, 2 Heavy) */
} HtGwAutoState;
typedef struct HtGwAuto {
    HtGwAutoState s[15];
    double t_last[15]; /* the clock at the slot's last update */
    int seen[15];
    int cur;
    double t; /* the clock, s (advanced with the same dt as the ramp's) */
} HtGwAuto;

/* CDF(T): the covered fraction of a flat floor at threshold T (0 for T <= 0 or NaN, 1 for T >= 1) */
double ht_gw_nu_cdf(double T);
/* CDF^-1(c) on the same piecewise-linear curve (0 for c <= 0 or NaN, 1 for c >= 1): ht_gw_nu_cdf(ht_gw_nu_inv(c)) == c */
double ht_gw_nu_inv(double c);
float ht_gw_auto_T_high(int amount);
/* c_max = CDF(ht_gw_auto_T_high(amount)) */
double ht_gw_auto_cmax(int amount);
/* the threshold the shader gets for coverage c: (float) CDF^-1(c), 0 for c <= 0 */
float ht_gw_auto_T(double c);

void ht_gw_auto_advance(HtGwAutoState* st, double dt, int rain, double rate, double c0, double cmax);
void ht_gw_auto_init(HtGwAuto* a);
double ht_gw_auto_enter(HtGwAuto* a, int slot, double rate, double c0, double cmax);
/* advance the clock by dt (>= 0) with rain `rain` on the current slot */
void ht_gw_auto_step(HtGwAuto* a, double dt, int rain, double rate, double c0, double cmax);
HtGwAutoState ht_gw_auto_now(const HtGwAuto* a);
const char* ht_gw_auto_stage(const HtGwAutoState* st, int rain, double cmax);
#ifdef __cplusplus
}
#endif
#endif
