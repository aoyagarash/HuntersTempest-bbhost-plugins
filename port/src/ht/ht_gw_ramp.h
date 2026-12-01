/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_ramp.h - ht_ground_wet_debug 0.3.0: how wet each area is (v030_study RESULT.json syn.ramp). Pure C17.
 *
 * One slot per HT map (13), one for m36_00, one for everywhere else. Each keeps W (film), P (puddles) and the
 * in-world clock time of its last update. The clock advances only while the world runs (the caller gives dt 0
 * during loading, world_pause or with no world). Per frame, R = rain on the player's area:
 *   R 1: W += (1 - W)(1 - e^(-dt/tau_in)); while W > 0.6: P += (1 - P)(1 - e^(-dt/tau_pin))  (tau_pin 0: no puddles)
 *   R 0: W *= e^(-dt/tau_out); P *= e^(-dt/tau_pout)
 *   W, P below 0.002 snap to 0 (the shader's uniform early-out then skips all work).
 * Entering a slot first applies the decay for the in-world time spent away, in closed form. A slot never
 * visited starts dry. A preset change keeps W and P.
 *
 * 0.5.0: each slot also keeps Ww, the WALL wetness (v040_study WALLS.md 1.2: walls hold no standing water and drain
 * faster). From the same rain signal and the same look:
 *   R 1: Ww += (1 - Ww)(1 - e^(-dt/tau_in))         - wets as the film does (the same tau_in, so Ww = W in steady rain)
 *   R 0: Ww *= e^(-dt/(HT_GW_WALL_DRAIN tau_out))   - drains twice as fast (HT_GW_WALL_DRAIN 0.5: Light 45 s,
 *                                                     Medium 90 s, Heavy 120 s against the film's 90 / 180 / 240 s)
 *   the same snap, the same closed form while away, a first visit dry; Ww is never above W (it wets the same way and
 *   dries faster, so Ww <= W holds exactly; the clamp only catches rounding). W and P are computed as in 0.4.1.
 *
 * 0.5.2 (Look Auto; the ramp's W / P / Ww lines unchanged): a soak value S per slot, 0 = Light, 1 = Medium, 2 = Heavy,
 * on the same in-world clock (the caller's dt, 0 during loading and world_pause). While the rain signal is on, S rises
 * linearly 0 -> 1 in 240 s and 1 -> 2 in 360 s; while it is off it falls by 1 per 600 s; the rates x `rate` (1, or 10
 * for "Auto fast"). Entering a slot applies the in-world time away as dry (as the ramp dries W while away); a slot never
 * seen starts at S 0. S lives in memory only. ht_gw_preset_lerp gives the preset between the two looks S lies between,
 * component-wise (a, b, c, T, gW, gP, kB, fN and the four taus); whole S gives that look's preset bit for bit.
 *
 * 0.5.3 (Auto fast dries too; the user's 11-21 evening report: after the rain the puddles were gone in about 2 minutes but
 * the film stayed wet for many): under "Auto fast" the caller runs the ramp with ht_gw_preset_fast(p, HT_GW_RAMP_FAST):
 * the same preset with its four taus / 10, so W, P and Ww wet and dry 10 times faster (the wall drain, HT_GW_WALL_DRAIN x
 * tau_out, follows), in step with S. The ramp's own lines (enter, step, snap, the closed form while away) are unchanged;
 * every other look passes its preset as before.
 *
 * 0.5.4 (Look Auto = one linear rain meter; the user's 11-22 decisions: dry -> Low in 30 s, MID at 1:30, HIGH at 2:30, and
 * after the rain everything at 0 in 3 minutes, our puddles gone before the film): a meter u per slot (seconds of rain, on the
 * same in-world clock, the caller's dt): rain on u += dt x rate up to HT_GW_METER_MAX_S (150 s); rain off u -= dt x rate x
 * 150 / 180 down to 0 (exactly 0 180 s after the top, exactly 30 / 90 / 150 s after 30 / 90 / 150 s of rain: within
 * HT_GW_METER_SNAP_S of a stage's edge 0 / 30 / 90 / 150 s it snaps to it, so sums of frame times land on them). Entering a slot seen before
 * dries the in-world time away at the same rate (the same line in closed form); a slot never seen starts at 0. rate 1, or
 * HT_GW_METER_FAST (10) for Auto fast. Look Auto maps it linearly (clamped): film W = u / 30, look step S = (u - 30) / 60 in
 * 0..2 (S 1 = MID at 90 s, S 2 = HIGH at 150 s), puddles P = min(1, S) (our puddles only while u > 30: they shrink with S
 * while drying and are gone 144 s after the stop, before the film), walls Ww = W. The exponential ramps above are not used
 * in Auto any more: ht_gw_ramp_hold only advances the ramp's clock and gives its current slot the meter's W / P / Ww, so a
 * fixed look chosen later goes on from them. Every 0.5.3 function above is unchanged (the fixed looks use them as before). */
#ifndef HT_GW_RAMP_H
#define HT_GW_RAMP_H
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_PRESETS 3
typedef struct HtGwPreset {
    const char* name;                       /* "Light", "Medium", "Heavy" */
    float a, b, c, T, gW, gP, kB, fN;       /* the shader's parameters (HtGwWet) */
    double tau_in, tau_out, tau_pin, tau_pout; /* s */
} HtGwPreset;
extern const HtGwPreset HT_GW_PRESET[HT_GW_PRESETS];

#define HT_GW_SNAP 0.002
#define HT_GW_PUDDLE_START 0.6
#define HT_GW_WALL_DRAIN 0.5 /* 0.5.0: the walls' drying time constant = 0.5 x the film's tau_out */

typedef struct HtGwRampSlot {
    double W, P;
    double t_last; /* in-world clock at its last update */
    int seen;      /* 0: never entered (dry) */
    double Ww;     /* 0.5.0: the wall wetness, 0..1, never above W */
} HtGwRampSlot;
typedef struct HtGwRamp {
    HtGwRampSlot s[15];
    int cur;   /* -1 before the first slot */
    double t;  /* the in-world clock, s */
} HtGwRamp;

void ht_gw_ramp_init(HtGwRamp* r);
/* Make `slot` current (a new (A,B) or a world load). Returns the in-world seconds it was away (0 for the
 * current slot or a first visit; then nothing changes). */
double ht_gw_ramp_enter(HtGwRamp* r, int slot, const HtGwPreset* p);
/* Advance the clock by dt (s, >= 0) with rain `rain` on the current slot. */
void ht_gw_ramp_step(HtGwRamp* r, double dt, int rain, const HtGwPreset* p);

/* ---- 0.5.2: the soak S of Look Auto ---- */
#define HT_GW_SOAK_UP1_S 240.0   /* S 0 -> 1 in rain (rate 1) */
#define HT_GW_SOAK_UP2_S 360.0   /* S 1 -> 2 in rain */
#define HT_GW_SOAK_DOWN_S 600.0  /* S falls by 1 in this many s without rain */
#define HT_GW_SOAK_FAST 10.0     /* "Auto fast": every rate x 10 (24 s / 36 s / 60 s) */
typedef struct HtGwSoak {
    double S[15];      /* 0..2 */
    double t_last[15]; /* the soak clock at the slot's last update */
    int seen[15];
    int cur;           /* -1 before the first slot */
    double t;          /* the soak clock, s (advanced with the same dt as the ramp's) */
} HtGwSoak;
void ht_gw_soak_init(HtGwSoak* k);
/* S after dt s (>= 0) of rain (1) or none (0) at the rate multiplier `rate` (> 0), from S (clamped to 0..2) */
double ht_gw_soak_advance(double S, double dt, int rain, double rate);
/* make `slot` current: a slot seen before gets the time away as dry; a first visit starts at 0. Returns the time away. */
double ht_gw_soak_enter(HtGwSoak* k, int slot, double rate);
/* advance the clock by dt with rain `rain` on the current slot */
void ht_gw_soak_step(HtGwSoak* k, double dt, int rain, double rate);
/* the current slot's S (0 before any slot) */
double ht_gw_soak_now(const HtGwSoak* k);
/* the preset at soak S (clamped to 0..2; NaN = 0): component-wise lerp of the two looks around it, name "Auto"; whole S =
 * HT_GW_PRESET[S]'s numbers exactly. *lo / *t (may be NULL): the lower look and the share of the upper one (0..1). */
void ht_gw_preset_lerp(double S, HtGwPreset* out, int* lo, double* t);

/* ---- 0.5.3: Auto fast runs the W / P / wall W ramps x 10 as well ---- */
#define HT_GW_RAMP_FAST HT_GW_SOAK_FAST /* the ramps' rate under Auto fast: the soak's x 10 */
/* *out = *p with tau_in, tau_out, tau_pin and tau_pout divided by k (k > 0; any other k: *p unchanged); the name and the
 * shader's parameters (a, b, c, T, gW, gP, kB, fN) as *p has them. tau_pin 0 (Light: no puddles) stays 0. */
void ht_gw_preset_fast(const HtGwPreset* p, double k, HtGwPreset* out);

/* ---- 0.5.4: the rain meter u of Look Auto ---- */
#define HT_GW_METER_MAX_S 150.0  /* u's top: HIGH after 150 s of rain */
#define HT_GW_METER_LOW_S 30.0   /* dry -> Low: the film W reaches 1 */
#define HT_GW_METER_STEP_S 60.0  /* one look step after Low: MID at 90 s, HIGH at 150 s */
#define HT_GW_METER_DRY_S 180.0  /* from the top to 0 without rain (the drying rate 150 / 180 per s) */
#define HT_GW_METER_FAST 10.0    /* "Auto fast": every rate x 10 (Low 3 s, MID 9 s, HIGH 15 s, dry to 0 in 18 s) */
#define HT_GW_METER_SNAP_S 1.0e-9 /* u within this of a stage's edge (0, 30, 90, 150 s) is that edge (sums of dt leave a few 1e-12 s) */
typedef struct HtGwMeter {
    double u[15];      /* 0..HT_GW_METER_MAX_S, s */
    double t_last[15]; /* the meter clock at the slot's last update */
    int seen[15];
    int cur;           /* -1 before the first slot */
    double t;          /* the meter clock, s (advanced with the same dt as the ramp's) */
} HtGwMeter;
void ht_gw_meter_init(HtGwMeter* m);
/* u after dt s (>= 0) of rain (1) or none (0) at the rate multiplier `rate` (> 0; else unchanged), from u (clamped to
 * 0..HT_GW_METER_MAX_S; NaN = 0) */
double ht_gw_meter_advance(double u, double dt, int rain, double rate);
/* make `slot` current: a slot seen before gets the time away as dry (closed form); a first visit starts at 0. Returns the
 * time away (0 for the current slot or a first visit). */
double ht_gw_meter_enter(HtGwMeter* m, int slot, double rate);
/* advance the clock by dt with rain `rain` on the current slot */
void ht_gw_meter_step(HtGwMeter* m, double dt, int rain, double rate);
/* the current slot's u (0 before any slot) */
double ht_gw_meter_now(const HtGwMeter* m);
/* Look Auto's mapping, all linear and clamped: W = u / 30 (0..1), S = (u - 30) / 60 (0..2), P = min(1, S) (0..1) */
double ht_gw_meter_W(double u);
double ht_gw_meter_S(double u);
double ht_gw_meter_P(double u);
/* the stage of u as the logs say it: "dry", "dry..LOW", "LOW", "LOW..MID", "MID", "MID..HIGH", "HIGH" */
const char* ht_gw_meter_stage(double u);
/* Look Auto's ramp: the clock by dt (>= 0) as ht_gw_ramp_step advances it, and the current slot takes W / P / Ww (clamped to
 * 0..1, Ww never above W) and the new clock as its t_last - so a fixed look chosen later goes on from Auto's values */
void ht_gw_ramp_hold(HtGwRamp* r, double dt, double W, double P, double Ww);
#ifdef __cplusplus
}
#endif
#endif
