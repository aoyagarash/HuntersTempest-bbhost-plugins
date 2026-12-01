/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_extra.h - ht_ground_wet_debug 0.5.2: the extra block HtGwExtra at 4336 of the shader data (ht_gw_patch.h; read
 * by patch HTGW-WET-8, ht_gw_wet.c) and the three new rows that fill it. Pure C17. The rows only choose numbers:
 * switching them compiles nothing. Every new row at its 0.5.2 default (Pool / Off / Off) sends 4336..4383 as zeros (xkept aside,
 * which is 1 only with the config normal_x = "pos"), and the shader runs none of its new lines. 0.5.6's keys round: Ripples starts
 * at Strong (HT_GW_RIPPLES_DEFAULT), so a toml without a ripples key now sends the Strong ring numbers.
 *
 *   Sheen area   Pool (default; = 0.5.1: the Pool sheen weighted by the pool) / Clean: the sheen weighted by
 *                smoothstep(0.25, 0.75, poolC), poolC = the pool with the same formula but without the kH gap term, so
 *                the sheen of V3 Mud+gaps is no longer broken up around stone tops (the user's 11-21 look: a mottled haze
 *                on cobbles from the far side). Only the sheen's weight changes; albedo, gloss, F0 and the flat normal
 *                keep the 0.5.1 pool.                                                       -> clean 0 / 1
 *   Ripples      Off / Weak / Strong (default since 0.5.6's keys round, 11-22; 0.5.2-0.5.6: Off): animated rain rings on the pool only (weight = the pool), the pool's
 *                flat normal tilted along each ring's radial slope. One drop per cell per cycle at a hashed place and
 *                phase (the integer hash), the 3 x 3 cells around the pixel; the ring grows at 0.30 m/s for 0.80 s, two
 *                wavelengths of 0.065 m wide, its tilt (1 - age / life)^2 x the row's: Weak 0.06 with 0.50 m cells,
 *                Strong 0.12 with 0.35 m cells (tuned with a numpy preview: rings, not noise; speed x life + wavelength
 *                0.305 m stays below the cell, so the 3 x 3 cells hold every ring that reaches a pixel). The time is the
 *                plugin's in-world clock (it stops during loading and world_pause), wrapped at 64 cycles (64 s) - the
 *                shader takes the cycle number modulo 64, so the wrap has no seam. The rain fade goes 0 -> 1 in 2 s when
 *                the rain signal starts and back in 2 s when it stops (0 while it is off). Far away the rings fade
 *                out where a wavelength covers fewer than 4 .. 2 render pixels (rPix = 2 tan(fov_y / 2) / render
 *                height, from frame_info; 1.0e-3 when it is not there).            -> rA rCell rT rFade | rSpeed rLife
 *                                                                                      rWave rCycle | rPix
 *   Down faces   Off (default; = 0.5.1: faces with y <= -0.10 never wet) / 30 deg / 45 deg / 60 deg: down-facing
 *                slopes (corbels under overhangs) to -sin(angle) get the walls' wetness (the Walls row); ceilings stay
 *                dry at every setting (60 deg: nothing at y <= -0.866).                    -> yf 0 / -0.5 / -0.7071 / -0.8660
 * V4 Clear (Puddle look) sets kSat 0.2 (x 1.2 saturation in the pool); every other look 0.
 *
 * 0.5.4: two more rows fill the 16-byte slope block HtGwSlope at 4400 (ht_gw_patch.h; read by HTGW-WET-9's puddle gate):
 *   Puddle slope 6-14 deg / 12-25 deg (default) / 20-35 deg: the puddle flatness gate fl = smoothstep(cos hi, cos lo, up) -
 *                full puddles up to the first angle, none from the second (the user's 11-22 ask: puddles on slightly
 *                tilted dirt and slabs, no patchwork on the Chapel's broken cobbles). "6-14 deg" sends e0 = e1 = 0 and the
 *                shader keeps 0.5.3's literal smoothstep(0.97f, 0.995f, up) (5.7 .. 14.1 deg) bit for bit. Alt+F7 steps it.
 *                                                                                      -> e0 = cos(hi), e1 = cos(lo) | 0, 0
 *   Slope normal Face / Vertex (default): the gate's up from the face normal (ddx / ddy of the world position, 0.5.3) or
 *                from the interpolated vertex normal (the text's own stage input, normalized, on the face normal's side
 *                toward the eye): no derivative wobble at slab seams and on far small triangles, so the puddles do not pop
 *                while the camera moves. Texts without a vertex normal input (the Snow_Gbuf2 family) keep the face normal.
 *                Menu only (no key).                                                   -> vtx 0 / 1
 * Only the puddle gate reads them: the film, wall and down-face gates keep the face normal. "6-14 deg" + Face = 16 zero
 * bytes (0.5.3's shader output bit for bit). */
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
#define HT_GW_RIPPLES_DEFAULT HT_GW_RIPPLES_STRONG /* 0.5.6 keys round (11-22 decision: Ripples Strong): the start value when the toml has no ripples key; an out-of-range row is still Off */
#define HT_GW_DOWN_DEFAULT HT_GW_DOWN_OFF
extern const char* const HT_GW_AREA_NAMES[HT_GW_AREAS];           /* "Pool", "Clean" */
extern const char* const HT_GW_RIPPLES_NAMES[HT_GW_RIPPLES_ROWS]; /* "Off", "Weak", "Strong" */
extern const char* const HT_GW_DOWN_NAMES[HT_GW_DOWNS];           /* "Off", "30 deg", "45 deg", "60 deg" */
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
    int plook;     /* the Puddle look row (HT_GW_PLOOK_*): V4 Clear -> kSat */
    int area;      /* Sheen area row */
    int ripples;   /* Ripples row */
    int down;      /* Down faces row */
    int xkept;     /* config normal_x = "pos" */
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
/* Config / menu text -> the row's index, -1 when unknown (case-insensitive, surrounding blanks and quotes ignored).
 * Down faces also reads "30" / "45" / "60" and "30deg". */
int ht_gw_area_of(const char* v);
int ht_gw_ripples_of(const char* v);
int ht_gw_down_of(const char* v);

/* ---- 0.5.4: Puddle slope and Slope normal (the slope block at 4400) ---- */
enum { HT_GW_PSLOPE_6_14 = 0, HT_GW_PSLOPE_12_25 = 1, HT_GW_PSLOPE_20_35 = 2, HT_GW_PSLOPES = 3 };
enum { HT_GW_SNORMAL_FACE = 0, HT_GW_SNORMAL_VERTEX = 1, HT_GW_SNORMALS = 2 };
#define HT_GW_PSLOPE_DEFAULT HT_GW_PSLOPE_12_25
#define HT_GW_SNORMAL_DEFAULT HT_GW_SNORMAL_VERTEX
extern const char* const HT_GW_PSLOPE_NAMES[HT_GW_PSLOPES];   /* "6-14 deg", "12-25 deg", "20-35 deg" */
extern const char* const HT_GW_SNORMAL_NAMES[HT_GW_SNORMALS]; /* "Face", "Vertex" */
extern const float HT_GW_PSLOPE_DEG[HT_GW_PSLOPES][2];        /* full puddles up to [0], none from [1] (deg; 6-14: 0.5.3's 5.7 / 14.1) */
/* the slope block for the two rows (out of range: the defaults); 6-14 deg + Face = 16 zero bytes */
void ht_gw_slope_fill(int pslope, int snormal, HtGwSlope* out);
/* Config / menu text -> the row's index, -1 when unknown (case-insensitive, blanks and quotes ignored). Puddle slope also reads
 * "6-14" / "12-25" / "20-35" and "6-14deg"; Slope normal "face" / "vertex". */
int ht_gw_pslope_of(const char* v);
int ht_gw_snormal_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
