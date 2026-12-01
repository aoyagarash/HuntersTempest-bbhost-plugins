/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_enemy.h - w004b host side of the enemy / object wetness (bbhost ht_enemy_wet_debug e005 without option B): the area W
 * (e005's ht_ew_area.c, copied unchanged into src\ew, on w004a's rain state), Timing Auto / Auto fast / Full, Strength, View and
 * the 80 bytes the shader template reads at slot 4480 (tools\gen_enemy.py). Worker thread only. */
#pragma once
#include <stdint.h>
#include "htwet_wet.h"

typedef struct HtEwValues {            /* w009: e015's layout in the slot's enemy half: 32 bytes at +0, 48 bytes at +4128 */
    uint32_t count, flags, view, layout;   /* +0: HT box count (information: the template reads the ground's rows), bit0 / bit1 player
                                            * capsule (P / D families: H1), 0 Off / 1 Tint / 2 Wet, layout 2 */
    float W, PR, PG, dark;                 /* +16 */
    float feet[3], radius;                 /* +4128 (also the 10 ms writer) */
    float height, margin_r, margin_h, edge;/* +4144: edge = the HT boxes' soft edge (the ground's 4176.w) */
    float gloss, f0, kb, tint;             /* +4160 */
} HtEwValues;
typedef char htew_values_size[sizeof(HtEwValues) == 80 ? 1 : -1];

/* e005 ht_enemy_wet_debug.c 120-122 (Light / Medium / Heavy): PR, PG, dark, post gloss target, F0 target, kB */
extern const float HTEW_STR[3][6];
#define HTEW_RADIUS 0.5f    /* e005 150-151: the player cylinder */
#define HTEW_HEIGHT 1.9f
#define HTEW_MARGIN_R 0.25f
#define HTEW_MARGIN_H 0.30f
#define HTEW_TINT 0.8f      /* e005 EW_TINT */

typedef struct HtEwStatus {
    int slot;           /* area slot (ht_gw_slot_of), -1 none */
    double W;           /* the W sent (after Timing) */
    double W_auto;      /* the Auto / Auto fast W of the current slot */
    double rain_s;      /* seconds of rain in a row on this slot */
    double clock;       /* in-world clock */
    uint32_t view;      /* the data view sent (0 / 1 / 2) */
    int on;             /* enemy effective on (INI enemy and patch live) */
} HtEwStatus;

void ew_init(void);
/* one 100 ms step: dt (s), the HT rain of w004a's rule, the player's block (have_block = the clock runs, as w004a's floors) */
/* w007: rs = the ground's rain state of this step (wet_rain(): the HT weather for e009's map meters, NULL = none),
 * warp_now = the ground's warp of this step (st.warp_now: every slot's W dry, e011) */
void ew_step(const HtWetCfg* c, double dt, int rain, int have_block, uint32_t block, const HtGwRain* rs, int warp_now);
/* the 80 bytes of this publish; on = the enemy rows are live (INI enemy = 1, patch = 1, the enemy modules were patched) */
/* w009: count / edge = the ground's HT box count and soft edge of this publish (HtGwData 16.x / 4176.w) */
void ew_values(const HtWetCfg* c, int on, int have_pos, const float pos[3], HtEwValues* v);
void ew_values_boxes(HtEwValues* v, uint32_t count, float edge);
/* w009 (e014 HTEW-SH-1 on shadPS4): the 64 bytes at enemy +7568: e014's constants; mode 1 while the enemies are live and the ground's
 * window is on the GPU (ground_mode = the ground's 4448.x), seq = the window's, information as e014's (map, over 2, CRC16, load) */
void ew_shelter_values(int on, float ground_mode, float seq, uint32_t block, float over2, float crc16, float load, float out[16]);
void ew_status(HtEwStatus* s);
/* log messages of the area logic (area changes, Auto fast restarts); 0 = none */
int ew_take_msg(char* out, int n);
