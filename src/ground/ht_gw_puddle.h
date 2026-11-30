/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Puddle look rows and the numbers they send to the shader.
 */
#ifndef HT_GW_PUDDLE_H
#define HT_GW_PUDDLE_H
#include "ht_gw_patch.h"
#include "ht_gw_ramp.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { HT_GW_PLOOK_V0 = 0, HT_GW_PLOOK_V1 = 1, HT_GW_PLOOK_V3 = 2, HT_GW_PLOOK_V4_055 = 3, HT_GW_PLOOK_V4_040 = 4, HT_GW_PLOOKS = 5 };
enum { HT_GW_DARK_VANILLA = 0, HT_GW_DARK_070 = 1, HT_GW_DARK_OFF = 2, HT_GW_DARK_035 = 3, HT_GW_DARK_020 = 4, HT_GW_DARKS = 5 };
enum { HT_GW_AMOUNTS = 4, HT_GW_POOLS = 3, HT_GW_FILMS = 5, HT_GW_FSHINES = 3 };
extern const char* const HT_GW_PLOOK_NAMES[HT_GW_PLOOKS];
extern const int HT_GW_PLOOK_NUMBER[HT_GW_PLOOKS];         /* 0, 1, 3, 4, 5 */
extern const float HT_GW_PLOOK_CLEAR_K[HT_GW_PLOOKS];
#define HT_GW_V4_SAT 0.2f
extern const char* const HT_GW_DARK_NAMES[HT_GW_DARKS];
extern const float HT_GW_DARK_RATIO[HT_GW_DARKS];
extern const int HT_GW_DARK_ORDER[HT_GW_DARKS];
int ht_gw_dark_next(int code);
int ht_gw_plook_is_clear(int look);
extern const char* const HT_GW_AMOUNT_NAMES[HT_GW_AMOUNTS];
extern const char* const HT_GW_POOL_NAMES[HT_GW_POOLS];
extern const char* const HT_GW_FILM_NAMES[HT_GW_FILMS];
extern const float HT_GW_FILM_CAP[HT_GW_FILMS];
extern const char* const HT_GW_FSHINE_NAMES[HT_GW_FSHINES];
#define HT_GW_PLOOK_DEFAULT HT_GW_PLOOK_V1
#define HT_GW_DARK_DEFAULT HT_GW_DARK_VANILLA
#define HT_GW_AMOUNT_DEFAULT 2
#define HT_GW_POOL_DEFAULT 1   /* Vanilla */
#define HT_GW_FILM_DEFAULT 0   /* By look */
#define HT_GW_FSHINE_DEFAULT 0

#define HT_GW_MUD_R 0.109f
#define HT_GW_MUD_G 0.085f
#define HT_GW_MUD_B 0.063f
#define HT_GW_L0 0.175f        /* pure ground_301 albedo luminance (linear) */
#define HT_GW_F0_PUDDLE 0.1178f
#define HT_GW_POOL_GLOSS 0.99f
#define HT_GW_FILM_GLOSS_LOW 0.75f
#define HT_GW_RIM_WIDTH 0.08f
#define HT_GW_POOL_EDGE 0.04f
#define HT_GW_MUD_KA 0.85f
#define HT_GW_RATIO_VANILLA 0.52f

float ht_gw_amount_T(const HtGwPreset* p, int amount);  /* the T the shader gets */
float ht_gw_film_gW(const HtGwPreset* p, int film);     /* the gW the shader gets: min(p->gW, the row's cap); By look p->gW */
float ht_gw_film_kB(const HtGwPreset* p, int shine);
int ht_gw_fshine_of(const char* v);
void ht_gw_film_keep(const HtGwPreset* p, int film, int shine, float* gWl, float* kBl);
float ht_gw_pool_offset(float T, int pool);             /* eP of Small / Vanilla (from the table), 0 for All pool */
/* The puddle block for the look `p` and the five rows (indices out of range: the defaults). `look` is the Puddle
 * look row's index (HT_GW_PLOOK_*), `dark` the Puddle dark row's. */
void ht_gw_puddle_fill(const HtGwPreset* p, int look, int amount, int pool, int film, int dark, HtGwPuddle* out);

int ht_gw_plook_of(const char* v, int* legacy);
int ht_gw_dark_of(const char* v);

enum { HT_GW_FDARK_BYLOOK = 0, HT_GW_FDARK_MEDIUM = 1, HT_GW_FDARK_LIGHT = 2, HT_GW_FDARKS = 3 };
enum { HT_GW_PGLOSS_099 = 0, HT_GW_PGLOSS_093 = 1, HT_GW_PGLOSS_088 = 2, HT_GW_PGLOSSES = 3 };
extern const char* const HT_GW_FDARK_NAMES[HT_GW_FDARKS];
extern const char* const HT_GW_PGLOSS_NAMES[HT_GW_PGLOSSES];
extern const float HT_GW_PGLOSS_VALUE[HT_GW_PGLOSSES];
#define HT_GW_FDARK_DEFAULT HT_GW_FDARK_BYLOOK
#define HT_GW_PGLOSS_DEFAULT HT_GW_PGLOSS_099
/* the film darkening a, b the shader gets for the look `p` and the Film dark row `row` (By look: p's own, bit for bit;
 * out of range: By look) */
void ht_gw_film_dark(const HtGwPreset* p, int row, float* a, float* b);
float ht_gw_pool_gloss(float g, int row);
int ht_gw_fdark_of(const char* v);
int ht_gw_pgloss_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
