/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_wall.h - ht_ground_wet_debug 0.5.0: the wall look's numbers (v040_study\walls\WALLS.md 1.3-1.4). Pure C17.
 * The Walls row (By look / Off / Light / Medium / Heavy) only chooses numbers for the shader data's wall block
 * (HtGwWall at 4256, ht_gw_patch.h): switching it compiles nothing.
 *
 *   per wall look          Light   Medium     Heavy      (WALLS.md 1.4)
 *   kWall (vs the floors)  0.30    0.50       0.70       x the same look's floor film a, b and kB -> aW, bW, kBW
 *   gWall (gloss target)   0.48    0.56       0.64       the gloss at full wall wetness (the floor film: 0.68 / 0.78 / 0.86)
 *   kRun (run contrast)    0.00    0.45       0.60       0: an even film; else the wetness along vertical runs of value
 *                                                        noise goes from 1 - kRun to 1
 *   runW / runL (m)        (0.15 / 1.5, unused) 0.15 / 1.5  0.12 / 2.0  the noise cell across / down the face
 *   a rough wall (phi 1) at full wall W: albedo -7.5 % / -20 % / -38.5 % before runs (the floor film: -25 / -40 / -55 %)
 *
 * By look takes the Look row's look; Light / Medium / Heavy take that one whatever the Look is; Off sends the block's
 * read part (4256..4287) as zeros, so the shader runs 0.4.1's lines alone. The block's Ww is the area slot's wall W
 * (ht_gw_ramp.h: it wets as the film does and drains twice as fast); the wall timing follows the Look row, not the
 * Walls row. Differences from the WALLS.md 1.3 sketch, on purpose: the gloss moves toward gWall by the wall wetness
 * itself (the sketch's lerp by kWall x wetness never reached gWall); the darkening and the baked-specular boost carry
 * kWall (aW, bW, kBW); the wall wetting time is the film's (the study's 1.5 x tau_in is not used). */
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
extern const char* const HT_GW_WALLS_NAMES[HT_GW_WALLS_ROWS]; /* "By look", "Off", "Light", "Medium", "Heavy" */

typedef struct HtGwWallPreset {
    const char* name;              /* "Light", "Medium", "Heavy" (the look's) */
    float kWall, gWall, kRun, runW, runL;
} HtGwWallPreset;
extern const HtGwWallPreset HT_GW_WALL_PRESET[HT_GW_PRESETS];

/* the wall look the Walls row `row` gives with the Look row `look` (0..2), -1 for Off; out-of-range indices: the
 * defaults (Medium, By look) */
int ht_gw_wall_look(int look, int row);
/* the wall block for the Look row `look`, the Walls row `row` and the slot's wall W `Ww` (clamped to 0..1) */
void ht_gw_wall_fill(int look, int row, double Ww, HtGwWall* out);
/* 0.5.2 Look Auto: the wall block at the soak S (0..2). Walls By look: kWall, gWall and kRun lerped between the two wall
 * looks around S, aW / bW / kBW = kWall x the lerped film preset's a / b / kB (ht_gw_preset_lerp), and the run cell
 * sizes held at Heavy's 0.12 x 2.0 m (lerping them would slide the run pattern across the walls as S moves; the contrast
 * kRun brings the runs in); look information = S. The other Walls rows are their fixed looks (ht_gw_wall_fill). */
void ht_gw_wall_fill_auto(double S, int row, double Ww, HtGwWall* out);
/* Config / menu text -> the Walls row's index, -1 when unknown. Case-insensitive, surrounding blanks and quotes
 * ignored; "bylook" for By look. */
int ht_gw_walls_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
