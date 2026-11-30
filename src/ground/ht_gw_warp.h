/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Warp detection: a warp starts every map meter dry.
 */
#ifndef HT_GW_WARP_H
#define HT_GW_WARP_H
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_WARP_JUMP_M 50.0 /* metres: 7x the largest door step in the logs (6.7 m at 1 s), under half the smallest warp (138 m) */
#define HT_GW_WARP_SETTLE 30   /* valid frames in a row after a world load that end the check */
#define HT_GW_WARP_GAP_S 0.1
#define HT_GW_WARP_POS_MAX 1.0e5

typedef struct HtGwWarp {
    float last[3];    /* the last valid player position */
    int have_last;    /* 0 until the first valid position */
    float from[3];
    int armed;        /* a world load since, not settled yet */
    int from_slot;
    int run;          /* valid frames in a row since the load */
    int count;        /* warps found */
    double jump;      /* the last warp's jump, m */
    int jfrom, jto;
    int in_gap;       /* frames without a position since the last valid one (after a first valid position) */
    double gap_t;     /* the gap's length so far, s (the frames' dt) */
    int gap_slot;     /* the slot when the position went */
    double last_gap;  /* the length of the last gap that ended, s */
    int arm_gap;
    int jgap;         /* the last warp's arm came from a gap (1) or a world load (0) */
    int gaps;         /* gaps of HT_GW_WARP_GAP_S or more that armed the check (information) */
} HtGwWarp;

void ht_gw_warp_init(HtGwWarp* w);
void ht_gw_warp_forget(HtGwWarp* w);
void ht_gw_warp_load(HtGwWarp* w, int cur_slot);
int ht_gw_warp_frame(HtGwWarp* w, int valid, const float pos[3], double* jump);
int ht_gw_warp_step(HtGwWarp* w, int gap, double dt, int valid, const float pos[3], int cur_slot, double* jump);
int ht_gw_warp_onoff(const char* v, int def);
#ifdef __cplusplus
}
#endif
#endif
