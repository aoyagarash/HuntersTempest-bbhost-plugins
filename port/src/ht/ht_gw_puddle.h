/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_puddle.h - ht_ground_wet_debug 0.4.1: the puddle look's numbers (v040_study\puddles\PUDDLES.md 3.2-3.5, 4.2).
 * Pure C17. The five menu rows only choose numbers for the shader data (HtGwPuddle, wet.T, wet.gW): switching
 * them compiles nothing.
 *
 *   Puddle look   V0 Now      0.3.1's puddle: albedo x (1 - c p), gloss floor gP, flat normal, all of it "pool";
 *                             the one change: F0 is no longer lowered (0.3.1 forced it to 0.02). Puddle dark: none.
 *                 V1 Mud      vanilla mud chroma (0.109, 0.085, 0.063) with the cobble pattern (lum / 0.175)^0.25;
 *                             F0 0.1178 in the puddle; pool gloss 0.99 and flat normal in the pool core only, the rim
 *                             keeps its normal
 *                 V3 Mud+gaps V1 + the luminance height proxy kH 0.06: dark gaps fill first, stone tops poke out
 *                 (0.4.0's V2 Neutral is merged into V1: an old "V2" / "Neutral" / "V2 Neutral" reads as V1 Mud)
 *   Puddle dark   Vanilla 0.52 / 0.70 / Off   0.4.1: the puddle (rim and pool) is the ratio r x the film-darkened
 *                 floor: on the cobble mean (lum L0, the film's darkening dk = 1 - w (a + b phi)) the puddle colour
 *                 has luminance r x L0 x dk. r 0.52 = the vanilla frame (pool 0.091 / dry cobbles 0.175,
 *                 PUDDLES.md 1.3). The puddle is composed as 0.4.0's - (1 - 0.85) of the floor's pattern and 0.85 of
 *                 mud x pattern^0.25 - and then scaled by r, so the cobble pattern hides as before. In the shader
 *                 data that is kR 1, kA' = 1 - r (1 - 0.85) and tint = chroma(mud) x L0 x r x 0.85 / kA' (the shader
 *                 multiplies the tint by dk). Off: 0.4.0's absolute mud (tint = mud, kA 0.85, kR 0).
 *   Puddle amount By look / 0.30 / 0.40 / 0.48   T (Light keeps 0: it has no puddles). Fewer puddles = placement
 *                 option (a) of PUDDLES.md 3.4; (b) the per-map zone mask is a later round.
 *   Pool size     Small / Vanilla / All pool     share of the puddle that is flat water, about 30 % / 60 % / 100 %
 *                 at P = 1 (eP from a table over T, see ht_gw_puddle.c); V0 ignores it (all pool, as 0.3.1)
 *   Film gloss    By look / 0.75                 the film's gloss floor gW, or at most 0.75 (PUDDLES.md 3.5)
 *                 0.5.5b: By look / 0.75 / 0.65 / 0.55 / 0.45 - each an upper limit of the look's gW (11-22 decision:
 *                 a lower "rain level" gloss for the film, as HT caps the player's rain gloss below soaked); index 1
 *                 is 0.4.0's 0.75, so an old config value reads the same
 *   Film shine    By look / Half / Off (0.5.5b)  the look's kB (wet.kB at 4168: the film's baked-specular boost
 *                 1 + kB w) x 1 / x 0.5 / x 0; By look sends the look's kB bit for bit
 * 0.5.1 adds two rows that change numbers 0.5.0 already sends (their defaults send 0.5.0's bytes):
 *   Film dark     By look / Medium / Light       the floor film's darkening a + b phi (wet.a, wet.b at 4144): the
 *                 look's own, or the Medium preset's 0.08 / 0.32 or the Light preset's 0.05 / 0.20 whatever the look
 *                 (the user, 11-21: Heavy darkens more than Medium - 0.10 / 0.45). Floor film only: the puddle follows
 *                 by itself (kR 1: a ratio of the film-darkened floor), the walls keep their own row (aW / bW).
 *   Pool gloss    0.99 / 0.93 / 0.88             the pool's gloss floor gPool (4232): 0.99 = today's (V1 / V3 0.99;
 *                 V0 its look's gP), 0.93 / 0.88 = AT MOST that (V1 / V3: exactly 0.93 / 0.88; V0: min(gP, it) -
 *                 Medium's 0.90 stays 0.90 at 0.93). Lower = a lamp's or the torch's highlight spreads wider.
 * 0.5.2 (the user's 11-21 look at 0.5.1: torch-lit V1 / V3 pools read as flat tan mud):
 *   Puddle look   + V4 Clear 0.55 / V4 Clear 0.40: water you see the stones through - every number as V1 Mud except
 *                 tint 0 (no mud colour), kA = 1 - k (0.45 / 0.60: the floor under the water = the wet film x k, the
 *                 stone pattern kept), kH 0, kR 0. Puddle dark does not apply. The extra block's kSat (0.2) adds a
 *                 slight saturation in the pool (HTGW-WET-8; 0 for every other look). Numbers 4 / 5 at 4240.
 *   Puddle dark   + 0.35 / 0.20: ratios to the wet floor like 0.52 / 0.70 (kR 1). The menu lists the row in darkness
 *                 order "0.20|0.35|Vanilla 0.52|0.70|Off"; the index (and the information at 4248) keeps 0.5.1's codes
 *                 (0 Vanilla 0.52, 1 0.70, 2 Off) and adds 3 = 0.35, 4 = 0.20, so 0.5.1's bytes stay. F8 steps in
 *                 darkness order (HT_GW_DARK_ORDER).
 *   Look Auto     the preset between two looks (ht_gw_ramp.h ht_gw_preset_lerp) works with every function here; the one
 *                 change for fractional looks: Puddle amount 0.30 / 0.40 / 0.48 scales by T / Medium's T while the
 *                 look's T is below Medium's (Light's "no puddles" fading in; whole looks are unchanged bit for bit). */
#ifndef HT_GW_PUDDLE_H
#define HT_GW_PUDDLE_H
#include "ht_gw_patch.h"
#include "ht_gw_ramp.h"
#ifdef __cplusplus
extern "C" {
#endif

/* the Puddle look row's indices (0.4.1: three; HT_GW_PLOOK_NUMBER gives 0.4.0's numbers 0 / 1 / 3) */
enum { HT_GW_PLOOK_V0 = 0, HT_GW_PLOOK_V1 = 1, HT_GW_PLOOK_V3 = 2, HT_GW_PLOOK_V4_055 = 3, HT_GW_PLOOK_V4_040 = 4, HT_GW_PLOOKS = 5 };
enum { HT_GW_DARK_VANILLA = 0, HT_GW_DARK_070 = 1, HT_GW_DARK_OFF = 2, HT_GW_DARK_035 = 3, HT_GW_DARK_020 = 4, HT_GW_DARKS = 5 };
enum { HT_GW_AMOUNTS = 4, HT_GW_POOLS = 3, HT_GW_FILMS = 5, HT_GW_FSHINES = 3 }; /* 0.5.5b: films 5, + Film shine */
extern const char* const HT_GW_PLOOK_NAMES[HT_GW_PLOOKS];  /* "V0 Now", "V1 Mud", "V3 Mud+gaps", "V4 Clear 0.55", "V4 Clear 0.40" */
extern const int HT_GW_PLOOK_NUMBER[HT_GW_PLOOKS];         /* 0, 1, 3, 4, 5 */
extern const float HT_GW_PLOOK_CLEAR_K[HT_GW_PLOOKS];      /* 0.5.2: the floor under V4's water = film x k (0.55 / 0.40); 0 others */
#define HT_GW_V4_SAT 0.2f                                  /* 0.5.2: V4's saturation boost in the pool (x 1.2) */
extern const char* const HT_GW_DARK_NAMES[HT_GW_DARKS];    /* by code: "Vanilla 0.52", "0.70", "Off", "0.35", "0.20" */
extern const float HT_GW_DARK_RATIO[HT_GW_DARKS];          /* by code: 0.52, 0.70, 0 (Off: absolute), 0.35, 0.20 */
extern const int HT_GW_DARK_ORDER[HT_GW_DARKS];            /* 0.5.2: the menu's (darkness) order: 0.20, 0.35, Vanilla 0.52, 0.70, Off */
int ht_gw_dark_next(int code);                             /* 0.5.2: the next code in the menu's order (wraps; F8) */
int ht_gw_plook_is_clear(int look);                        /* 0.5.2: 1 for V4 Clear 0.55 / 0.40 */
extern const char* const HT_GW_AMOUNT_NAMES[HT_GW_AMOUNTS]; /* "By look", "0.30", "0.40", "0.48" */
extern const char* const HT_GW_POOL_NAMES[HT_GW_POOLS];     /* "Small", "Vanilla", "All pool" */
extern const char* const HT_GW_FILM_NAMES[HT_GW_FILMS];     /* "By look", "0.75", "0.65", "0.55", "0.45" (0.5.5b) */
extern const float HT_GW_FILM_CAP[HT_GW_FILMS];             /* 0.5.5b: 0 (By look: none), 0.75, 0.65, 0.55, 0.45 */
extern const char* const HT_GW_FSHINE_NAMES[HT_GW_FSHINES]; /* 0.5.5b: "By look", "Half", "Off" */
#define HT_GW_PLOOK_DEFAULT HT_GW_PLOOK_V1
#define HT_GW_DARK_DEFAULT HT_GW_DARK_VANILLA
#define HT_GW_AMOUNT_DEFAULT 2 /* 0.40 */
#define HT_GW_POOL_DEFAULT 1   /* Vanilla */
#define HT_GW_FILM_DEFAULT 0   /* By look */
#define HT_GW_FSHINE_DEFAULT 0 /* 0.5.5b: By look */

/* the vanilla puddle's numbers (PUDDLES.md 1.3, 2.3) */
#define HT_GW_MUD_R 0.109f
#define HT_GW_MUD_G 0.085f
#define HT_GW_MUD_B 0.063f
#define HT_GW_L0 0.175f        /* pure ground_301 albedo luminance (linear) */
#define HT_GW_F0_PUDDLE 0.1178f
#define HT_GW_POOL_GLOSS 0.99f
#define HT_GW_FILM_GLOSS_LOW 0.75f
#define HT_GW_RIM_WIDTH 0.08f  /* = 0.3.x's puddle ramp */
#define HT_GW_POOL_EDGE 0.04f
#define HT_GW_MUD_KA 0.85f     /* the mud's share of the puddle colour (15 % of the floor's pattern kept), 0.4.0's kA */
#define HT_GW_RATIO_VANILLA 0.52f /* PUDDLES.md: the vanilla pool 0.091 vs the dry cobbles 0.175 around it (0.52) */

float ht_gw_amount_T(const HtGwPreset* p, int amount);  /* the T the shader gets */
float ht_gw_film_gW(const HtGwPreset* p, int film);     /* the gW the shader gets: min(p->gW, the row's cap); By look p->gW */
float ht_gw_film_kB(const HtGwPreset* p, int shine);   /* 0.5.5b: the kB the shader gets: By look p->kB (bit for bit), Half
                                                         * p->kB x 0.5, Off 0; out of range: By look */
int ht_gw_fshine_of(const char* v);                     /* 0.5.5b: Film shine text -> index (names, "bylook"), -1 unknown */
/* 0.5.5c: what the puddles keep (the sheen block's spare 4308 / 4312, read by HTGW-WET-10): *gWl = p->gW while the Film gloss
 * row lowers the film's gW below it (ht_gw_film_gW < p->gW), else 0; *kBl = p->kB while the Film shine row changes the film's
 * kB (ht_gw_film_kB != p->kB, i.e. Half / Off of a kB > 0), else 0. Both 0 at By look / By look (and wherever the row changes
 * nothing): 0.5.5b's bytes, the shader runs 0.5.5's lines. */
void ht_gw_film_keep(const HtGwPreset* p, int film, int shine, float* gWl, float* kBl);
float ht_gw_pool_offset(float T, int pool);             /* eP of Small / Vanilla (from the table), 0 for All pool */
/* The puddle block for the look `p` and the five rows (indices out of range: the defaults). `look` is the Puddle
 * look row's index (HT_GW_PLOOK_*), `dark` the Puddle dark row's. */
void ht_gw_puddle_fill(const HtGwPreset* p, int look, int amount, int pool, int film, int dark, HtGwPuddle* out);

/* Config / menu text -> row index, -1 when unknown. Case-insensitive, surrounding blanks and quotes ignored.
 * Puddle look: the row's names, the short forms "V0" / "V1" / "V3", and 0.4.0's "V2 Neutral" / "V2" / "Neutral",
 * which read as V1 Mud with *legacy set to 1 (else 0; legacy may be NULL); 0.5.2: "V4" / "V4 Clear" read as V4 Clear 0.55.
 * Puddle dark: the row's names, "Vanilla" / "0.52", "0.7" / "0.70", "Off" / "absolute"; 0.5.2: "0.35", "0.2" / "0.20". */
int ht_gw_plook_of(const char* v, int* legacy);
int ht_gw_dark_of(const char* v);

/* ---- 0.5.1: Film dark and Pool gloss ---- */
enum { HT_GW_FDARK_BYLOOK = 0, HT_GW_FDARK_MEDIUM = 1, HT_GW_FDARK_LIGHT = 2, HT_GW_FDARKS = 3 };
enum { HT_GW_PGLOSS_099 = 0, HT_GW_PGLOSS_093 = 1, HT_GW_PGLOSS_088 = 2, HT_GW_PGLOSSES = 3 };
extern const char* const HT_GW_FDARK_NAMES[HT_GW_FDARKS];   /* "By look", "Medium", "Light" */
extern const char* const HT_GW_PGLOSS_NAMES[HT_GW_PGLOSSES]; /* "0.99", "0.93", "0.88" */
extern const float HT_GW_PGLOSS_VALUE[HT_GW_PGLOSSES];       /* 0.99, 0.93, 0.88 */
#define HT_GW_FDARK_DEFAULT HT_GW_FDARK_BYLOOK
#define HT_GW_PGLOSS_DEFAULT HT_GW_PGLOSS_099
/* the film darkening a, b the shader gets for the look `p` and the Film dark row `row` (By look: p's own, bit for bit;
 * out of range: By look) */
void ht_gw_film_dark(const HtGwPreset* p, int row, float* a, float* b);
/* the pool gloss floor the shader gets from the puddle block's own `g` (ht_gw_puddle_fill) and the Pool gloss row
 * `row`: row 0.99 (and out of range) returns g unchanged; 0.93 / 0.88 return min(g, that) */
float ht_gw_pool_gloss(float g, int row);
/* Config / menu text -> the row's index, -1 when unknown (case-insensitive, blanks and quotes ignored). Film dark: the
 * names and "bylook" / "by_look". Pool gloss: the names and numbers within 0.0005 of them ("0.930", ".88"). */
int ht_gw_fdark_of(const char* v);
int ht_gw_pgloss_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
