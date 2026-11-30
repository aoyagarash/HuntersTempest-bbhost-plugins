/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Wall look rows and the wall block of the shader data.
 */
#ifndef HT_GW_WALL_H
#define HT_GW_WALL_H
#include "ht_gw_patch.h"
#include "ht_gw_ramp.h"
#ifdef __cplusplus
extern "C" {
#endif

/* the Walls row's indices */
enum { HT_GW_WALLS_BYLOOK = 0, HT_GW_WALLS_OFF = 1, HT_GW_WALLS_LIGHT = 2, HT_GW_WALLS_MEDIUM = 3, HT_GW_WALLS_HEAVY = 4,
       HT_GW_WALLS_ROWS = 5 };
#define HT_GW_WALLS_DEFAULT HT_GW_WALLS_BYLOOK
extern const char* const HT_GW_WALLS_NAMES[HT_GW_WALLS_ROWS];

typedef struct HtGwWallPreset {
    const char* name;
    float kWall, gWall, kRun, runW, runL;
} HtGwWallPreset;
extern const HtGwWallPreset HT_GW_WALL_PRESET[HT_GW_PRESETS];

/* the wall look the Walls row `row` gives with the Look row `look` (0..2), -1 for Off; out-of-range indices: the
 * defaults (Medium, By look) */
int ht_gw_wall_look(int look, int row);
/* the wall block for the Look row `look`, the Walls row `row` and the slot's wall W `Ww` (clamped to 0..1) */
void ht_gw_wall_fill(int look, int row, double Ww, HtGwWall* out);
void ht_gw_wall_fill_auto(double S, int row, double Ww, HtGwWall* out);
int ht_gw_walls_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
