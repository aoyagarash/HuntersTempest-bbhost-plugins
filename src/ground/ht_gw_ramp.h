/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Wetness ramp per area slot: film, puddles and wall wetness over time.
 */
#ifndef HT_GW_RAMP_H
#define HT_GW_RAMP_H
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_PRESETS 3
typedef struct HtGwPreset {
    const char* name;
    float a, b, c, T, gW, gP, kB, fN;       /* the shader's parameters (HtGwWet) */
    double tau_in, tau_out, tau_pin, tau_pout; /* s */
} HtGwPreset;
extern const HtGwPreset HT_GW_PRESET[HT_GW_PRESETS];

#define HT_GW_SNAP 0.002
#define HT_GW_PUDDLE_START 0.6
#define HT_GW_WALL_DRAIN 0.5

typedef struct HtGwRampSlot {
    double W, P;
    double t_last; /* in-world clock at its last update */
    int seen;      /* 0: never entered (dry) */
    double Ww;
} HtGwRampSlot;
typedef struct HtGwRamp {
    HtGwRampSlot s[15];
    int cur;
    double t;  /* the in-world clock, s */
} HtGwRamp;

void ht_gw_ramp_init(HtGwRamp* r);
double ht_gw_ramp_enter(HtGwRamp* r, int slot, const HtGwPreset* p);
/* Advance the clock by dt (s, >= 0) with rain `rain` on the current slot. */
void ht_gw_ramp_step(HtGwRamp* r, double dt, int rain, const HtGwPreset* p);

#define HT_GW_SOAK_UP1_S 240.0   /* S 0 -> 1 in rain (rate 1) */
#define HT_GW_SOAK_UP2_S 360.0   /* S 1 -> 2 in rain */
#define HT_GW_SOAK_DOWN_S 600.0  /* S falls by 1 in this many s without rain */
#define HT_GW_SOAK_FAST 10.0
typedef struct HtGwSoak {
    double S[15];      /* 0..2 */
    double t_last[15]; /* the soak clock at the slot's last update */
    int seen[15];
    int cur;
    double t;          /* the soak clock, s (advanced with the same dt as the ramp's) */
} HtGwSoak;
void ht_gw_soak_init(HtGwSoak* k);
/* S after dt s (>= 0) of rain (1) or none (0) at the rate multiplier `rate` (> 0), from S (clamped to 0..2) */
double ht_gw_soak_advance(double S, double dt, int rain, double rate);
double ht_gw_soak_enter(HtGwSoak* k, int slot, double rate);
/* advance the clock by dt with rain `rain` on the current slot */
void ht_gw_soak_step(HtGwSoak* k, double dt, int rain, double rate);
double ht_gw_soak_now(const HtGwSoak* k);
void ht_gw_preset_lerp(double S, HtGwPreset* out, int* lo, double* t);

#define HT_GW_RAMP_FAST HT_GW_SOAK_FAST
void ht_gw_preset_fast(const HtGwPreset* p, double k, HtGwPreset* out);

#define HT_GW_METER_MAX_S 150.0  /* u's top: HIGH after 150 s of rain */
#define HT_GW_METER_LOW_S 30.0   /* dry -> Low: the film W reaches 1 */
#define HT_GW_METER_STEP_S 60.0  /* one look step after Low: MID at 90 s, HIGH at 150 s */
#define HT_GW_METER_DRY_S 180.0  /* from the top to 0 without rain (the drying rate 150 / 180 per s) */
#define HT_GW_METER_FAST 10.0
#define HT_GW_METER_SNAP_S 1.0e-9
typedef struct HtGwMeter {
    double u[15];      /* 0..HT_GW_METER_MAX_S, s */
    double t_last[15]; /* the meter clock at the slot's last update */
    int seen[15];
    int cur;
    double t;          /* the meter clock, s (advanced with the same dt as the ramp's) */
} HtGwMeter;
void ht_gw_meter_init(HtGwMeter* m);
double ht_gw_meter_advance(double u, double dt, int rain, double rate);
double ht_gw_meter_enter(HtGwMeter* m, int slot, double rate);
/* advance the clock by dt with rain `rain` on the current slot */
void ht_gw_meter_step(HtGwMeter* m, double dt, int rain, double rate);
double ht_gw_meter_now(const HtGwMeter* m);
/* Look Auto's mapping, all linear and clamped: W = u / 30 (0..1), S = (u - 30) / 60 (0..2), P = min(1, S) (0..1) */
double ht_gw_meter_W(double u);
double ht_gw_meter_S(double u);
double ht_gw_meter_P(double u);
const char* ht_gw_meter_stage(double u);
void ht_gw_ramp_hold(HtGwRamp* r, double dt, double W, double P, double Ww);
#ifdef __cplusplus
}
#endif
#endif
