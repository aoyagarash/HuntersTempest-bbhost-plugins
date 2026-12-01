/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_rain.h - ht_ground_wet_debug 0.3.0: is it raining on the player's area? (v030_study RESULT.json syn.signal)
 * Pure C17: the host reads go through the caller's callbacks, so the mock host and the tests drive the same code.
 *
 *   rain_ht   = (A,B) in the 13-map table AND (flag S OR flag X)     (HT's per-map rain-sound flag; X: m28 only)
 *             m32: (A,B) = (32,0) AND flag S AND NOT flag X 13209876   (1.1.0, HTGW-M32X-1: X = the player stands on an HT
 *             indoor floor in m32 - HT stopped the rain and its sound there; it is NO rain. m28's X 12809812 stays "rain on")
 *   rain_m36  = (A,B) == (36,0) AND storm AND (gate On: I 70009976 == 1 AND Rain On)   (1.1.0, HTGW-M36I-1;
 *             ItemHeldFlag_20261127\PLUGIN_SPEC_JA.txt) storm = (flag 9811 ? !flag 9812 : !flag 13601803), the game's own storm;
 *             I = 1 while the rain item 198612 is in the inventory (HT common 19326514); Rain On = the ground's own Rain row
 *             (src OWN) or F_OFF 70009960 == 0 (src FOFF: the enemy). Gate Off (config m36_item_gate Off): storm alone (0.5.8.9).
 *   rain_test = SpEffect 1986102 on the main player (the Weather test stone; any map)
 *   rain      = rain_ht OR rain_m36 OR rain_test
 * A = (block >> 24) & 0xff, B = (block >> 16) & 0xff; the two sub bytes are ignored. A flag read that fails
 * (its block missing) counts as 0. Without a player block every map term is 0.
 *
 * Item gate: when the rain item is put away, the wet meter dries and ripples stop.
 * after the rain item 198612 is put away, until the next world load (x9620 / x9621 clear the sound, the probe SpEffects, the
 * stop-region flag, but not S; m24_00 / m24_01 clear S themselves). The gate, per poll (10 Hz) of the current HT map m:
 *   rain_ht(m) = (S_m OR X_m) AND G_m                (m24_00, m24_01: G_m = 1 always)
 *   RAIN_m     = any of the map's 3 probe SpEffects on the main player (sp_effect_has(NULL, id))
 *   G_m := 1 at the start, a world load, a switch-on, a map change, an S_m 0->1 edge, and whenever RAIN_m is on;
 *          each of these also sets t_off := 0
 *   t_off += the in-world seconds since the last poll, only while (S_m OR X_m) = 1 AND RAIN_m off AND F900_m = 0 AND F531_m = 0
 *          (else it holds)
 *   G_m := 0 when t_off >= 3.0 s
 * With the item carried, RAIN, F900 (the stop region) or F531 (the probe's first miss: under a roof) is 1 with gaps of at most
 * about 1 s, so G stays 1 and the rain term is the old one exactly. No sp_effect_has in the host, or the gate switched off
 * (config item_gate Off): G stays 1 (ground 0.5.8.7 / enemy e016 exactly). */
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
#define HT_GW_GATE_S 3.0               /* item gate: seconds of S with no probe sign before the rain term closes */
#define HT_GW_GATE_ID "HTGW-GATE-1"
#define HT_GW_FLAG_ITEM_HELD 70009976u /* 1.1.0: HT common 19326514: 1 = goods 198612 in the inventory (read only) */
#define HT_GW_FLAG_F_OFF 70009960u     /* 1.1.0: HT rain switch: 1 = Rain Off */
#define HT_GW_M32_X_BLOCKS 1           /* 1.1.0: m32's X 13209876 = no rain (HT indoor floor) */
#define HT_GW_RAIN_SRC_OWN 0           /* 1.1.0 m36 gate: Rain On = the caller's own Rain row */
#define HT_GW_RAIN_SRC_FOFF 1          /* 1.1.0 m36 gate: Rain On = F_OFF 70009960 read 0 */

typedef struct HtGwRainMap {
    unsigned char a, b; /* area, block */
    uint32_t s;         /* the rain-sound flag HT sets 0.1 s after the player enters with goods 198612 */
    uint32_t x;         /* 0, or the extra latch OR-ed in (m28 12809812, m32 13209876) */
    const char* name;   /* "m27_00" */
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
/* "m27_00", "m36_00", "elsewhere" */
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
    int ht_raw;        /* item gate: S OR X before the gate */
    int gate;          /* item gate: G of this map (0/1), HT_GW_TERM_NONE when the gate does not apply here */
    int m32_x_stop;    /* 1.1.0: 1 when m32's X 13209876 read 1 and held the HT term at 0 (HT indoor floor); 0 otherwise */
    /* 1.1.0 m36 gate (HT_GW_TERM_NONE unless the gate ran on m36) */
    int m36_storm;     /* the storm term alone (before the gate) */
    int held, held_rc; /* I 70009976 and its read result */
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
    int event;       /* this poll: 0 nothing, -1 G closed, +1 G opened again (it was 0) */
    const char* why; /* why it opened last: "start", "world load", "switch on", "map", "S 0->1", "RAIN SpEffect" */
    int closes, opens;   /* counts (information) */
    int close_map;       /* the map of the last close (-1 none) */
} HtGwGate;

void ht_gw_gate_init(HtGwGate* g, int on);
/* a world load or a switch-on: G := 1, t_off := 0 (event +1 when G was 0) */
void ht_gw_gate_open(HtGwGate* g, const char* why);
/* After ht_gw_rain_eval: dt = the in-world seconds since the last poll. Reads the map's probe signs, steps the latch, and when
 * G is 0 clears r->ht (r->rain = r->m36 OR r->test). r->gate = G in a gated map, else HT_GW_TERM_NONE. */
void ht_gw_gate_apply(HtGwGate* g, HtGwRain* r, double dt, HtGwFlagFn flag, HtGwSpFn sp, void* user);
/* The gate's line for a log: "closed at m23_00: S 12309878=1, no RAIN SpEffect (1101000/1101001/1101003), 12309900=0,
 * 12309531=0 for 3.0 s" / "open again at m23_00 (RAIN SpEffect 1101000)". Returns the length. */
int ht_gw_gate_text(const HtGwGate* g, const HtGwRain* r, char* out, int n);

/* ---- 1.1.0: the m36 item gate (HTGW-M36I-1) ---- */
typedef struct HtGwM36Gate {
    int on;      /* 1: the rule runs (config m36_item_gate On, the default); 0: the storm alone (0.5.8.9 exactly) */
    int src;     /* HT_GW_RAIN_SRC_OWN (rain_on below) / HT_GW_RAIN_SRC_FOFF (F_OFF read) */
    int rain_on; /* src OWN: the caller's Rain row (1 On / 0 Off), set before each call */
} HtGwM36Gate;
/* After ht_gw_gate_apply: on m36 with a block, r->m36 = storm AND I == 1 AND Rain On (an I or F_OFF read that fails counts 0:
 * I 0 -> dry; F_OFF 0 -> Rain On), then r->rain = r->ht OR r->m36 OR r->test. Elsewhere, or gate Off: nothing changes. */
void ht_gw_m36_gate_apply(const HtGwM36Gate* g, HtGwRain* r, HtGwFlagFn flag, void* user);

/* What changed from `a` to `b`, as text ("S 12709878 0->1, stone 1->0"); "" when nothing. Returns the length. */
int ht_gw_rain_diff(const HtGwRain* a, const HtGwRain* b, char* out, int n);
/* One line of the state: "HT 1 (S 12709878=1, X -) m36 - stone 0" (", item away" after X while the gate holds the term at 0) */
int ht_gw_rain_terms(const HtGwRain* r, char* out, int n);
#ifdef __cplusplus
}
#endif
#endif
