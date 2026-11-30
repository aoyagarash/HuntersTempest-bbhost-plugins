/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Rain signal: is it raining on the player's area (event flags, item gate).
 */
#ifndef HT_GW_RAIN_H
#define HT_GW_RAIN_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define HT_GW_RAIN_MAPS 13
#define HT_GW_SLOT_M36 13       /* ramp slot of the Fishing Hamlet m36_00 */
#define HT_GW_SLOT_ELSEWHERE 14 /* ramp slot of every other map (the test stone there) */
#define HT_GW_SLOTS 15
#define HT_GW_FLAG_HG_ON 9811u     /* Dreamer's Hourglass: the hamlet storm follows 9812 */
#define HT_GW_FLAG_HG_CLEAR 9812u  /* Dreamer's Hourglass: 1 = no storm */
#define HT_GW_FLAG_KOS_CLEAR 13601803u /* vanilla: the storm sound is off (Orphan of Kos dead) */
#define HT_GW_SPEFFECT_STONE 1986102   /* set by common 19326501 while 198611 and 198612 are both carried */
#define HT_GW_GATE_S 3.0
#define HT_GW_GATE_ID "HTGW-GATE-1"
#define HT_GW_FLAG_ITEM_HELD 70009976u
#define HT_GW_FLAG_F_OFF 70009960u
#define HT_GW_M32_X_BLOCKS 1
#define HT_GW_RAIN_SRC_OWN 0
#define HT_GW_RAIN_SRC_FOFF 1

typedef struct HtGwRainMap {
    unsigned char a, b; /* area, block */
    uint32_t s;
    uint32_t x;         /* 0, or the extra latch OR-ed in (m28 12809812, m32 13209876) */
    const char* name;
} HtGwRainMap;
extern const HtGwRainMap HT_GW_RAIN_MAP[HT_GW_RAIN_MAPS];

/* item gate: the map's probe signs (same rows as HT_GW_RAIN_MAP). sp[0] == 0: no gate (m24_00, m24_01 clear S themselves);
 * f900 == 0: the map has no stop region (m21_01, m33_00: read as 0). */
typedef struct HtGwRainProbe {
    int32_t sp[3];  /* the RAIN SpEffects the item-gated probe x9990 sets (X000 / X001 / X003) */
    uint32_t f900;  /* x9900: the stop region holds the player (set by the item-gated x9992) */
    uint32_t f531;  /* x9531: the probe's first miss (under a roof); 0 when it sees sky */
} HtGwRainProbe;
extern const HtGwRainProbe HT_GW_RAIN_PROBE[HT_GW_RAIN_MAPS];

/* table index of the block's (A,B), or -1 */
int ht_gw_rain_map_of(uint32_t block);
/* ramp slot: 0..12 the HT maps, 13 m36_00, 14 elsewhere */
int ht_gw_slot_of(uint32_t block);
const char* ht_gw_slot_name(int slot);

/* A flag's value through the host: 0 or 1 into *value; the call's result (0 ok, 1 its block missing). */
typedef int (*HtGwFlagFn)(uint32_t id, int* value, void* user);
/* sp_effect_has on the main player (1 / 0) */
typedef int (*HtGwStoneFn)(void* user);
/* item gate: sp_effect_has(NULL, id) on the main player (1 / 0) */
typedef int (*HtGwSpFn)(int32_t id, void* user);

#define HT_GW_TERM_NONE (-1) /* a term not read for this block */
typedef struct HtGwRain {
    int have_block;
    uint32_t block;
    int map;          /* table index, HT_GW_SLOT_M36 for m36_00, -1 elsewhere */
    int s, x;         /* the HT flags as read (0/1), HT_GW_TERM_NONE when not this block's */
    int s_rc, x_rc;   /* their read results (1 = flag block missing) */
    int hg_on, hg_clear, kos_clear;          /* m36 flags (HT_GW_TERM_NONE elsewhere; hg_clear only with hg_on) */
    int hg_on_rc, hg_clear_rc, kos_clear_rc;
    int stone;        /* 0/1 */
    int ht, m36, test; /* the three terms (ht: after the item gate) */
    int rain;          /* their OR */
    int ht_raw;
    int gate;          /* item gate: G of this map (0/1), HT_GW_TERM_NONE when the gate does not apply here */
    int m32_x_stop;
    int m36_storm;
    int held, held_rc;
    int f_off, f_off_rc; /* F_OFF 70009960 and its read result (src FOFF only) */
    int rain_ok;       /* Rain On (1 / 0) */
    int m36_src;       /* HT_GW_RAIN_SRC_* the gate used (HT_GW_TERM_NONE: no gate) */
} HtGwRain;

/* Reads only what the block needs. (No gate: ht = ht_raw, gate = HT_GW_TERM_NONE.) */
void ht_gw_rain_eval(HtGwRain* out, int have_block, uint32_t block, HtGwFlagFn flag, HtGwStoneFn stone, void* user);

/* ---- item gate ---- */
typedef struct HtGwGate {
    int on;          /* 1: the gate runs (config item_gate On, sp_effect_has in the host); 0: G stays 1 */
    int g;           /* the latch G of map `map` */
    int map;         /* the HT map index the latch belongs to, -1 none yet */
    int s_last;      /* S at the last poll of `map` (-1: none since the last open by a load / start) */
    double t_off;    /* seconds counted toward the close */
    int sp;          /* the last RAIN read: 1 one of the 3 on, 0 none, HT_GW_TERM_NONE not read */
    int32_t sp_id;   /* the SpEffect found on (0 none) */
    int f900, f531;  /* the last reads (HT_GW_TERM_NONE: not read this poll) */
    int event;
    const char* why;
    int closes, opens;   /* counts (information) */
    int close_map;       /* the map of the last close (-1 none) */
} HtGwGate;

void ht_gw_gate_init(HtGwGate* g, int on);
void ht_gw_gate_open(HtGwGate* g, const char* why);
/* After ht_gw_rain_eval: dt = the in-world seconds since the last poll. Reads the map's probe signs, steps the latch, and when
 * G is 0 clears r->ht (r->rain = r->m36 OR r->test). r->gate = G in a gated map, else HT_GW_TERM_NONE. */
void ht_gw_gate_apply(HtGwGate* g, HtGwRain* r, double dt, HtGwFlagFn flag, HtGwSpFn sp, void* user);
int ht_gw_gate_text(const HtGwGate* g, const HtGwRain* r, char* out, int n);

typedef struct HtGwM36Gate {
    int on;
    int src;     /* HT_GW_RAIN_SRC_OWN (rain_on below) / HT_GW_RAIN_SRC_FOFF (F_OFF read) */
    int rain_on;
} HtGwM36Gate;
void ht_gw_m36_gate_apply(const HtGwM36Gate* g, HtGwRain* r, HtGwFlagFn flag, void* user);

int ht_gw_rain_diff(const HtGwRain* a, const HtGwRain* b, char* out, int n);
int ht_gw_rain_terms(const HtGwRain* r, char* out, int n);
#ifdef __cplusplus
}
#endif
#endif
