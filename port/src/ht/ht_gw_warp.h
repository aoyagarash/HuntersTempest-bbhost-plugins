/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_warp.h - ht_ground_wet_debug 0.5.8.6 / ht_enemy_wet_debug 0.9.2 (e011): a warp starts every map meter dry. Pure C17, no
 * host calls. The same file (byte for byte) in both plugins, so both find the same warp on the same frame.
 * 0.5.8.7 (11-26, v0587; design rule: anything that can statically go wrong is guarded): the position-gap rule of the
 * shadPS4 port w007 moved in here (ht_gw_warp_step), so bbhost and shadPS4 share one rule; a position that is not a number or is
 * absurdly far counts as none; one parser for the On / Off keys (ht_gw_warp_onoff); ht_gw_warp_forget for a plugin switched on
 * again. ht_gw_warp_load / ht_gw_warp_frame are 0.5.8.6's, unchanged.
 *
 * Play-test report (11-25): after a warp from the Nightmare of Mensis (m26_00) to the Cathedral Ward (m24_00) the ground was
 * already full of puddles instead of starting dry. Map meters (0.5.8.3 / e009) run every HT map's slot on the HT weather, so a map the
 * player warps into has been raining all along. Walking through a door must stay as it is.
 *
 * A world load alone cannot tell the two apart: the door between m28_00 and m24_00 gives a world load for each side every 1.2 - 2 s
 * while the player walks (play-test log 20261125-220436-855, clock 1900.4 .. 1932.7). The player position can: through a door it goes
 * on (the 40 seamless world loads in the play-test logs of 11-23 .. 11-25: at most 6.7 m between the 1 s lines around the load), while
 * a lamp / Dream / BBE warp and a death far away move it by hundreds of metres (the 23 loads behind a loading screen there: 138 m
 * .. 2112 m; v0586\study\warp_jumps.txt).
 *
 * Rule: a world load arms the check with the last valid player position before it (none yet at the session's start: nothing
 * armed, so the start keeps the old behaviour). While armed, every valid position is compared with it; more than
 * HT_GW_WARP_JUMP_M metres away = a warp (the caller resets every map meter to dry, as a first visit). The check ends when the
 * position has been valid HT_GW_WARP_SETTLE frames in a row without such a jump (a frame without a position starts the count
 * again, so a load the host reports just before its loading screen is still caught on the far side). A title -> continue at the
 * same spot does not jump: no reset.
 *
 * 0.5.8.7 gap rule (ht_gw_warp_step with gap on): the position coming back after at least HT_GW_WARP_GAP_S seconds without it arms
 * the check exactly as a world load would (with the last valid position before the gap, the slot the player was in when it went).
 * Every loading screen takes the position away (the 31 position gaps of the 26 play-test logs of 11-23 .. 11-26 all lie behind one), so
 * a warp is found even when no world load comes with it (shadPS4 has none at all; on bbhost it is a second way in). A shorter
 * dropout never arms; a gap without a jump (the title, a death near the lamp) never resets. With gap off, ht_gw_warp_step is
 * ht_gw_warp_frame exactly (0.5.8.6) for every finite position. */
#ifndef HT_GW_WARP_H
#define HT_GW_WARP_H
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_WARP_JUMP_M 50.0 /* metres: 7x the largest door step in the logs (6.7 m at 1 s), under half the smallest warp (138 m) */
#define HT_GW_WARP_SETTLE 30   /* valid frames in a row after a world load that end the check */
#define HT_GW_WARP_GAP_S 0.1   /* 0.5.8.7: seconds without a position that make a gap (the shadPS4 port's 100 ms step) */
#define HT_GW_WARP_POS_MAX 1.0e5 /* 0.5.8.7: a coordinate beyond +-100 km is not a position (BB's maps lie within a few km) */

typedef struct HtGwWarp {
    float last[3];    /* the last valid player position */
    int have_last;    /* 0 until the first valid position */
    float from[3];    /* armed: the last valid position before the world load */
    int armed;        /* a world load since, not settled yet */
    int from_slot;    /* the area slot before the load (for the log line) */
    int run;          /* valid frames in a row since the load */
    int count;        /* warps found */
    double jump;      /* the last warp's jump, m */
    int jfrom, jto;   /* the last warp's slots (the caller fills jto) */
    /* 0.5.8.7 (ht_gw_warp_step) */
    int in_gap;       /* frames without a position since the last valid one (after a first valid position) */
    double gap_t;     /* the gap's length so far, s (the frames' dt) */
    int gap_slot;     /* the slot when the position went */
    double last_gap;  /* the length of the last gap that ended, s */
    int arm_gap;      /* the arm now in force came from a gap (1) or a world load (0) */
    int jgap;         /* the last warp's arm came from a gap (1) or a world load (0) */
    int gaps;         /* gaps of HT_GW_WARP_GAP_S or more that armed the check (information) */
} HtGwWarp;

void ht_gw_warp_init(HtGwWarp* w);
/* 0.5.8.7: a plugin switched on again - the positions and the arm are forgotten (as at the start), the warp count and the last
 * warp (count, jump, jfrom, jto, jgap) are kept for the Status row */
void ht_gw_warp_forget(HtGwWarp* w);
/* the host's world load (before the slot follows the new block); cur_slot = the slot the player was in (-1: none) */
void ht_gw_warp_load(HtGwWarp* w, int cur_slot);
/* each frame, valid = the host gave a player position (pos). Returns 1 on the frame that ends a warp (*jump: its distance, m),
 * else 0. (0.5.8.6; 0.5.8.7 callers use ht_gw_warp_step) */
int ht_gw_warp_frame(HtGwWarp* w, int valid, const float pos[3], double* jump);
/* 0.5.8.7: each frame. gap = the gap rule on (1) / off (0: ht_gw_warp_frame exactly for a finite position); dt = this frame's
 * time, s (what the frame took, also while the world does not run); valid = the host gave a position (pos); cur_slot = the
 * player's slot now (-1: none). A position with a coordinate that is not finite or beyond HT_GW_WARP_POS_MAX counts as none.
 * Returns 1 on the frame that ends a warp (*jump: its distance, m), else 0. */
int ht_gw_warp_step(HtGwWarp* w, int gap, double dt, int valid, const float pos[3], int cur_slot, double* jump);
/* 0.5.8.7: the config's On / Off (also true / false / yes / no / 1 / 0; any case; spaces and quotes around it ignored);
 * anything else (or NULL / empty) keeps def */
int ht_gw_warp_onoff(const char* v, int def);
#ifdef __cplusplus
}
#endif
#endif
