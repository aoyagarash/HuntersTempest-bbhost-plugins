/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Extra shader-data block: sheen area, ripples, down faces and slope rows.
 */
#ifndef HT_GW_EXTRA_H
#define HT_GW_EXTRA_H
#include "ht_gw_patch.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { HT_GW_AREA_POOL = 0, HT_GW_AREA_CLEAN = 1, HT_GW_AREAS = 2 };
enum { HT_GW_RIPPLES_OFF = 0, HT_GW_RIPPLES_WEAK = 1, HT_GW_RIPPLES_STRONG = 2, HT_GW_RIPPLES_ROWS = 3 };
enum { HT_GW_DOWN_OFF = 0, HT_GW_DOWN_30 = 1, HT_GW_DOWN_45 = 2, HT_GW_DOWN_60 = 3, HT_GW_DOWNS = 4 };
#define HT_GW_AREA_DEFAULT HT_GW_AREA_POOL
#define HT_GW_RIPPLES_DEFAULT HT_GW_RIPPLES_STRONG
#define HT_GW_DOWN_DEFAULT HT_GW_DOWN_OFF
extern const char* const HT_GW_AREA_NAMES[HT_GW_AREAS];
extern const char* const HT_GW_RIPPLES_NAMES[HT_GW_RIPPLES_ROWS];
extern const char* const HT_GW_DOWN_NAMES[HT_GW_DOWNS];
extern const float HT_GW_DOWN_YF[HT_GW_DOWNS];                    /* 0, -sin 30, -sin 45, -sin 60 */

typedef struct HtGwRipplePreset {
    float tilt;  /* the ring's max normal tilt (slope) */
    float cell;  /* m: one drop per cell per cycle */
    float speed; /* m/s: the ring's growth */
    float life;  /* s */
    float wave;  /* m: the wavelength */
    float cycle; /* s */
} HtGwRipplePreset;
extern const HtGwRipplePreset HT_GW_RIPPLE_PRESET[HT_GW_RIPPLES_ROWS]; /* Off: all 0 */
#define HT_GW_RIPPLE_FADE_S 2.0 /* the rain fade in and out, s */
#define HT_GW_RPIX_DEFAULT 1.0e-3f /* the render pixel's size at 1 m without frame_info (about 1080 lines, 60 deg) */

/* what the extra block is made from */
typedef struct HtGwExtraIn {
    int plook;
    int area;      /* Sheen area row */
    int ripples;   /* Ripples row */
    int down;      /* Down faces row */
    int xkept;
    int look_row;  /* the Look row 0..4 (information) */
    double S;      /* the current slot's soak (information) */
    double t;      /* the in-world clock, s */
    double fade;   /* the rain fade 0..1 */
    float rpix;    /* the render pixel's size at 1 m (<= 0: HT_GW_RPIX_DEFAULT) */
} HtGwExtraIn;
/* the block (out-of-range rows: their defaults) */
void ht_gw_extra_fill(const HtGwExtraIn* in, HtGwExtra* out);
/* the ripple time the shader gets: t modulo HT_GW_RIPPLE_WRAP cycles of the row's cycle (0 for Off) */
double ht_gw_ripple_time(double t, int ripples);
/* the rain fade after dt s (>= 0): up by dt / 2 s while it rains, down by dt / 2 s while not, within 0..1 */
double ht_gw_ripple_fade(double fade, double dt, int rain);
/* the render pixel's size at 1 m from a vertical field of view (radians) and the render height (pixels); 0 when unusable */
float ht_gw_rpix(float fov_y, unsigned render_height);
int ht_gw_area_of(const char* v);
int ht_gw_ripples_of(const char* v);
int ht_gw_down_of(const char* v);

enum { HT_GW_PSLOPE_6_14 = 0, HT_GW_PSLOPE_12_25 = 1, HT_GW_PSLOPE_20_35 = 2, HT_GW_PSLOPES = 3 };
enum { HT_GW_SNORMAL_FACE = 0, HT_GW_SNORMAL_VERTEX = 1, HT_GW_SNORMALS = 2 };
#define HT_GW_PSLOPE_DEFAULT HT_GW_PSLOPE_12_25
#define HT_GW_SNORMAL_DEFAULT HT_GW_SNORMAL_VERTEX
extern const char* const HT_GW_PSLOPE_NAMES[HT_GW_PSLOPES];
extern const char* const HT_GW_SNORMAL_NAMES[HT_GW_SNORMALS];
extern const float HT_GW_PSLOPE_DEG[HT_GW_PSLOPES][2];
void ht_gw_slope_fill(int pslope, int snormal, HtGwSlope* out);
int ht_gw_pslope_of(const char* v);
int ht_gw_snormal_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
