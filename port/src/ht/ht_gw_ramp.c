/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_ramp.c - see ht_gw_ramp.h. Preset numbers: v030_study RESULT.json syn.presets (A/B/C) and syn.ramp
 * (tau tables). Light has no puddles: tau_pin 0 (P never grows) and T 0; its tau_pout (180 s, not in the study)
 * only drains puddles left by another look. fN is the study's value; the plugin sends 0 unless the config key
 * normal_blend is on (the x sign of the G-buffer normal is not confirmed yet).
 * 0.5.0: the wall wetness Ww of each slot (ht_gw_ramp.h); the W and P lines are 0.4.1's, unchanged.
 * 0.5.3: + ht_gw_preset_fast (Auto fast's taus / 10); every 0.5.2 function below is unchanged.
 * 0.5.4: + the rain meter u of Look Auto (ht_gw_meter_*) and ht_gw_ramp_hold; every 0.5.3 function below is unchanged. */
#include "ht_gw_ramp.h"

#include <math.h>
#include <string.h>

const HtGwPreset HT_GW_PRESET[HT_GW_PRESETS] = {
    /* name      a      b      c      T      gW     gP     kB     fN    tau_in tau_out tau_pin tau_pout */
    {"Light",  0.05f, 0.20f, 0.00f, 0.00f, 0.68f, 0.00f, 0.00f, 0.00f, 20.0, 90.0, 0.0, 180.0},
    {"Medium", 0.08f, 0.32f, 0.15f, 0.38f, 0.78f, 0.90f, 0.25f, 0.15f, 30.0, 180.0, 90.0, 300.0},
    {"Heavy",  0.10f, 0.45f, 0.30f, 0.48f, 0.86f, 0.94f, 0.50f, 0.30f, 15.0, 240.0, 60.0, 480.0},
};

void ht_gw_ramp_init(HtGwRamp* r) {
    memset(r, 0, sizeof(*r));
    r->cur = -1;
}

/* only while drying: a rising W starts below the snap and must not be cut */
static void snap(HtGwRampSlot* s) {
    if (s->W < HT_GW_SNAP) s->W = 0.0;
    if (s->P < HT_GW_SNAP) s->P = 0.0;
    if (s->Ww < HT_GW_SNAP) s->Ww = 0.0;
}
static void clamp1(HtGwRampSlot* s) {
    if (s->W > 1.0) s->W = 1.0;
    if (s->P > 1.0) s->P = 1.0;
    if (s->Ww > 1.0) s->Ww = 1.0;
}
/* 0.5.0: the wall wetness never above the film's (exact in the closed forms; this only catches rounding) */
static void wall_le_film(HtGwRampSlot* s) {
    if (s->Ww > s->W) s->Ww = s->W;
}

double ht_gw_ramp_enter(HtGwRamp* r, int slot, const HtGwPreset* p) {
    HtGwRampSlot* s;
    double away = 0.0;
    if (slot < 0 || slot >= 15 || slot == r->cur) return 0.0;
    r->cur = slot;
    s = &r->s[slot];
    if (s->seen) {
        away = r->t - s->t_last;
        if (away > 0.0) {
            s->W *= exp(-away / p->tau_out);
            s->P *= exp(-away / p->tau_pout);
            s->Ww *= exp(-away / (p->tau_out * HT_GW_WALL_DRAIN));
            snap(s);
            wall_le_film(s);
        } else {
            away = 0.0;
        }
    } else {
        s->W = 0.0;
        s->P = 0.0;
        s->Ww = 0.0;
        s->seen = 1;
    }
    s->t_last = r->t;
    return away;
}

void ht_gw_ramp_step(HtGwRamp* r, double dt, int rain, const HtGwPreset* p) {
    HtGwRampSlot* s;
    if (dt < 0.0) dt = 0.0;
    r->t += dt;
    if (r->cur < 0) return;
    s = &r->s[r->cur];
    if (dt > 0.0) {
        if (rain) {
            s->W += (1.0 - s->W) * (1.0 - exp(-dt / p->tau_in));
            if (s->W > HT_GW_PUDDLE_START && p->tau_pin > 0.0) s->P += (1.0 - s->P) * (1.0 - exp(-dt / p->tau_pin));
            s->Ww += (1.0 - s->Ww) * (1.0 - exp(-dt / p->tau_in)); /* 0.5.0: walls wet as the film does */
            clamp1(s);
        } else {
            s->W *= exp(-dt / p->tau_out);
            s->P *= exp(-dt / p->tau_pout);
            s->Ww *= exp(-dt / (p->tau_out * HT_GW_WALL_DRAIN)); /* 0.5.0: and drain twice as fast */
            snap(s);
        }
        wall_le_film(s);
    }
    s->t_last = r->t;
}

/* ---- 0.5.2: the soak S of Look Auto (ht_gw_ramp.h) ---- */

void ht_gw_soak_init(HtGwSoak* k) {
    memset(k, 0, sizeof(*k));
    k->cur = -1;
}

double ht_gw_soak_advance(double S, double dt, int rain, double rate) {
    if (!(S > 0.0)) S = 0.0; /* NaN too */
    if (S > 2.0) S = 2.0;
    if (!(dt > 0.0) || !(rate > 0.0)) return S;
    if (!rain) {
        S -= dt * rate / HT_GW_SOAK_DOWN_S;
        return S > 0.0 ? S : 0.0;
    }
    if (S < 1.0) {
        const double need = (1.0 - S) * HT_GW_SOAK_UP1_S / rate; /* s to reach 1 */
        if (dt < need) return S + dt * rate / HT_GW_SOAK_UP1_S;
        dt -= need;
        S = 1.0;
    }
    S += dt * rate / HT_GW_SOAK_UP2_S;
    return S < 2.0 ? S : 2.0;
}

double ht_gw_soak_enter(HtGwSoak* k, int slot, double rate) {
    double away = 0.0;
    if (slot < 0 || slot >= 15 || slot == k->cur) return 0.0;
    k->cur = slot;
    if (k->seen[slot]) {
        away = k->t - k->t_last[slot];
        if (away > 0.0)
            k->S[slot] = ht_gw_soak_advance(k->S[slot], away, 0, rate);
        else
            away = 0.0;
    } else {
        k->S[slot] = 0.0;
        k->seen[slot] = 1;
    }
    k->t_last[slot] = k->t;
    return away;
}

void ht_gw_soak_step(HtGwSoak* k, double dt, int rain, double rate) {
    if (!(dt > 0.0)) dt = 0.0;
    k->t += dt;
    if (k->cur < 0) return;
    k->S[k->cur] = ht_gw_soak_advance(k->S[k->cur], dt, rain, rate);
    k->t_last[k->cur] = k->t;
}

double ht_gw_soak_now(const HtGwSoak* k) { return k->cur >= 0 ? k->S[k->cur] : 0.0; }

void ht_gw_preset_lerp(double S, HtGwPreset* o, int* lo_out, double* t_out) {
    int lo;
    double td;
    float t, u;
    const HtGwPreset *a, *b;
    if (!(S > 0.0)) S = 0.0;
    if (S > 2.0) S = 2.0;
    lo = S < 1.0 ? 0 : 1;
    td = S - (double)lo;
    t = (float)td;
    u = 1.0f - t;
    a = &HT_GW_PRESET[lo];
    b = &HT_GW_PRESET[lo + 1];
    /* a (1 - t) + b t: exact at both ends (t 0: a, t 1: b) */
    o->name = "Auto";
    o->a = a->a * u + b->a * t;
    o->b = a->b * u + b->b * t;
    o->c = a->c * u + b->c * t;
    o->T = a->T * u + b->T * t;
    o->gW = a->gW * u + b->gW * t;
    o->gP = a->gP * u + b->gP * t;
    o->kB = a->kB * u + b->kB * t;
    o->fN = a->fN * u + b->fN * t;
    o->tau_in = a->tau_in * (1.0 - td) + b->tau_in * td;
    o->tau_out = a->tau_out * (1.0 - td) + b->tau_out * td;
    o->tau_pin = a->tau_pin * (1.0 - td) + b->tau_pin * td;
    o->tau_pout = a->tau_pout * (1.0 - td) + b->tau_pout * td;
    if (lo_out) *lo_out = lo;
    if (t_out) *t_out = td;
}

/* ---- 0.5.3: Auto fast's ramps (ht_gw_ramp.h) ---- */

void ht_gw_preset_fast(const HtGwPreset* p, double k, HtGwPreset* o) {
    *o = *p;
    if (!(k > 0.0)) return;
    o->tau_in = p->tau_in / k;
    o->tau_out = p->tau_out / k;
    o->tau_pin = p->tau_pin / k;
    o->tau_pout = p->tau_pout / k;
}

/* ---- 0.5.4: the rain meter u of Look Auto (ht_gw_ramp.h) ---- */

void ht_gw_meter_init(HtGwMeter* m) {
    memset(m, 0, sizeof(*m));
    m->cur = -1;
}

/* u within HT_GW_METER_SNAP_S of a stage's edge (0, LOW 30, MID 90, HIGH 150 s) is that edge: sums of frame times land on them */
static double meter_snap(double u) {
    static const double kAt[4] = {0.0, HT_GW_METER_LOW_S, HT_GW_METER_LOW_S + HT_GW_METER_STEP_S, HT_GW_METER_MAX_S};
    int i;
    for (i = 0; i < 4; ++i)
        if (fabs(u - kAt[i]) < HT_GW_METER_SNAP_S) return kAt[i];
    return u;
}

double ht_gw_meter_advance(double u, double dt, int rain, double rate) {
    if (!(u > 0.0)) u = 0.0; /* NaN too */
    if (u > HT_GW_METER_MAX_S) u = HT_GW_METER_MAX_S;
    if (!(dt > 0.0) || !(rate > 0.0)) return u;
    if (rain) {
        u += dt * rate;
        return meter_snap(u < HT_GW_METER_MAX_S ? u : HT_GW_METER_MAX_S);
    }
    u -= dt * rate * (HT_GW_METER_MAX_S / HT_GW_METER_DRY_S);
    return meter_snap(u > 0.0 ? u : 0.0);
}

double ht_gw_meter_enter(HtGwMeter* m, int slot, double rate) {
    double away = 0.0;
    if (slot < 0 || slot >= 15 || slot == m->cur) return 0.0;
    m->cur = slot;
    if (m->seen[slot]) {
        away = m->t - m->t_last[slot];
        if (away > 0.0)
            m->u[slot] = ht_gw_meter_advance(m->u[slot], away, 0, rate);
        else
            away = 0.0;
    } else {
        m->u[slot] = 0.0;
        m->seen[slot] = 1;
    }
    m->t_last[slot] = m->t;
    return away;
}

void ht_gw_meter_step(HtGwMeter* m, double dt, int rain, double rate) {
    if (!(dt > 0.0)) dt = 0.0;
    m->t += dt;
    if (m->cur < 0) return;
    m->u[m->cur] = ht_gw_meter_advance(m->u[m->cur], dt, rain, rate);
    m->t_last[m->cur] = m->t;
}

double ht_gw_meter_now(const HtGwMeter* m) { return m->cur >= 0 ? m->u[m->cur] : 0.0; }

static double clamp01d(double x) { return x > 0.0 ? (x < 1.0 ? x : 1.0) : 0.0; } /* NaN: 0 */

double ht_gw_meter_W(double u) { return clamp01d(u / HT_GW_METER_LOW_S); }

double ht_gw_meter_S(double u) {
    const double S = (u - HT_GW_METER_LOW_S) / HT_GW_METER_STEP_S;
    return S > 0.0 ? (S < 2.0 ? S : 2.0) : 0.0;
}

double ht_gw_meter_P(double u) { return clamp01d(ht_gw_meter_S(u)); }

const char* ht_gw_meter_stage(double u) {
    static const double kAt[3] = {HT_GW_METER_LOW_S, HT_GW_METER_LOW_S + HT_GW_METER_STEP_S, HT_GW_METER_MAX_S};
    if (!(u > 0.0)) return "dry";
    if (u < kAt[0]) return "dry..LOW";
    if (u == kAt[0]) return "LOW";
    if (u < kAt[1]) return "LOW..MID";
    if (u == kAt[1]) return "MID";
    if (u < kAt[2]) return "MID..HIGH";
    return "HIGH";
}

void ht_gw_ramp_hold(HtGwRamp* r, double dt, double W, double P, double Ww) {
    HtGwRampSlot* s;
    if (dt < 0.0) dt = 0.0;
    r->t += dt;
    if (r->cur < 0) return;
    s = &r->s[r->cur];
    s->W = clamp01d(W);
    s->P = clamp01d(P);
    s->Ww = clamp01d(Ww);
    wall_le_film(s);
    s->t_last = r->t;
}
