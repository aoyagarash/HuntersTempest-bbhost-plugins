/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_wet.h - w003 host side of the HT ground-wet look: bbhost ht_ground_wet_debug 0.5.5's on_frame / enter_slot /
 * pick_boxes flow on top of its unchanged C files (src/ht: auto, ramp, rain, puddle, wall, sheen, extra, boxes).
 * Single-threaded (the worker); never calls Vulkan; writes only into the data buffers attached with wet_attach. */
#pragma once
#include <stdint.h>
#include "../ht/ht_gw_patch.h"
#include "../ht/ht_gw_rain.h"

enum { HTW_TIMING_AUTO = 0, HTW_TIMING_AUTO_FAST = 1, HTW_TIMING_FULL = 2 };
/* w003b: the View row. Wet = flags 64 (the wet look); Mask = flags 64 | 128 (bbhost 0.5.5's Mask view, wet.view 3);
 * Off = flags 0 (every patched floor draws the game's own pixels, bit for bit).
 * w004a: Shelter = flags 64 | 0x400 (bbhost 0.5.6 D12 Shelter view: layer dry blue, HT box red, both purple, blow-in yellow,
 * no data grey; shown also while it is dry) */
/* w007: + Tint = flags 64 | 0x800 (bbhost 0.5.6 VIEW_TINT: the wet look tinted light blue where the layer dries more).
 * w008: the stage-2 floor template HTGW-WET-16 draws it (bbhost 0.5.8.6's line). */
enum { HTW_VIEW_WET = 0, HTW_VIEW_MASK = 1, HTW_VIEW_SHELTER = 2, HTW_VIEW_OFF = 3, HTW_VIEW_TINT = 4, HTW_VIEW_DEBUG = 5, HTW_VIEW_BOTH = 6, HTW_VIEW_GRID = 7, HTW_VIEWS = 8 };
#define HTW_FLAG_SHELTER_VIEW 0x400u
#define HTW_FLAG_TINT_VIEW 0x800u
extern const char* const HTW_VIEW_NAMES[HTW_VIEWS];   /* "Wet", "Mask", "Shelter", "Off", "Tint" */
extern const char* const HTW_TIMING_NAMES[3];         /* "Auto", "Auto fast", "Full" */
/* w007 (S2): bbhost's Look row (0.5.2 .. 0.5.8.6): the three fixed looks (their ramps, ht_gw_ramp.c) and Look Auto / Auto fast */
enum { HTW_LOOK_LIGHT = 0, HTW_LOOK_MEDIUM = 1, HTW_LOOK_HEAVY = 2, HTW_LOOK_AUTO = 3, HTW_LOOK_AUTO_FAST = 4, HTW_LOOKS = 5 };
extern const char* const HTW_LOOK_NAMES[HTW_LOOKS];   /* "Light", "Medium", "Heavy", "Auto", "Auto fast" */

/* w004b: the enemy / object rows (bbhost e005's View / Strength / Timing + an On / Off row). INI names: */
enum { HTW_EV_OFF = 0, HTW_EV_WET = 1, HTW_EV_TINT = 2, HTW_EVIEWS = 3 };      /* enemy_view: Off | Wet | Tint (data: 0 / 2 / 1) */
enum { HTW_ES_LIGHT = 0, HTW_ES_MEDIUM = 1, HTW_ES_HEAVY = 2 };                /* enemy_strength */
extern const char* const HTW_EVIEW_NAMES[HTW_EVIEWS];  /* "Off", "Wet", "Tint" */
extern const char* const HTW_ESTR_NAMES[3];            /* "Light", "Medium", "Heavy" */

typedef struct HtWetCfg {
    int patch;      /* 1: the wet look on (flags 64); 0: flags 0 = the game's own pixels */
    int timing;     /* HTW_TIMING_* (Look Auto / Auto fast; Full = a test: fully wet now, also without rain) */
    int view;       /* w003b: HTW_VIEW_* */
    int shelter;    /* w004a: 1 = the WetShelter v3 layer (htwet_shelter\*.htws), 0 = HT boxes only (the w003b look) */
    int enemy;      /* w004b: 1 = enemy / object wetness (the 11 families); 0 = their data says Off (the game's pixels) */
    int eview;      /* w004b: HTW_EV_* */
    int estrength;  /* w004b: HTW_ES_* */
    int etiming;    /* w004b: HTW_TIMING_* (Auto / Auto fast / Full: e005 ht_ew_area) */
    int h1_log;     /* w004b: 1 = the passive H1 facts ([h1] lines, the ImageView table, the player paint walk) */
    int h1;         /* w004c: 1 = H1 swaps the player's D draws (the game start's value decides whether pairs are made at all) */
    int ibox;       /* w005: 1 = the indoor dry boxes (htwet_shelter\ht_indoor_boxes.txt, bbhost 0.5.7); INI indoor_boxes, default 1.
                     * The game start's value (with the file) decides the floor template (WET-13 or w004c's WET-12) for the whole run */
    int walls, plook, dark, amount, pool, film, fdark, pgloss, sheen, area, ripples, down, pslope, snormal;
    float edge;     /* m, soft box edge (0.25) */
    float range;    /* m, box range around the player (100) */
    /* w007 (S1 / S2: bbhost 0.5.8.6 / e011 rows and config keys) */
    int look;       /* HTW_LOOK_* (INI look; default Auto). timing = Full stays the w003 test (fully wet now) */
    int gw_on;      /* INI ground_wet_on: 1 On; 0 = flags 0 for the floors (bbhost 0.5.8.4 Ground wet Off), the meters run on */
    int fshine;     /* INI film_shine: By look / Half / Off (bbhost 0.5.5b; w008: WET-11's pk lines keep the puddles' gloss / kB) */
    int mm;         /* INI map_meters: 1 = every area slot runs every step (bbhost 0.5.8.3 / e009); 0 = w006's per-slot memory */
    int warp;       /* INI warp_reset: 1 = a warp starts every map meter dry (bbhost 0.5.8.6 / e011); 0 = nothing of it runs */
    int warp_gap;   /* INI warp_gap: 1 = the position coming back after 0.1 s or more without it arms the warp check (w009: the shared
                     * v0587 ht_gw_warp_step gap rule, as bbhost 0.5.8.7 / e015); 0 = only a block change / a new player instance arm it */
    int incidence;  /* w008: INI incidence30 (bbhost's key; the row is named Incidence 15): 1 On = the open30 block and i30 (WET-14),
                     * 0 Off = i30 0 (bbhost 0.5.7's output). Default On (bbhost 0.5.8.6) */
    int rain_off;   /* w015L HTR-OFF: INI rain (On / Off; true / false / yes / no / 1 / 0): Off = 1 = the worker keeps HT's F_OFF 70009960 at 1
                     * (every HT rain event acts as if item 198612 were absent; the item stays). Default On (0). Live. Not in wet_cfg_text */
    int m36_item_gate, surface1, m35_geometry, key_rain;
    int surface1_focus, upper_cathedral, keys_f6_f8;
    int plants, room_edge_smooth, leaves, normal_check;
} HtWetCfg;

/* the author's bbhost settings of 11-22 (the play-test bbhost.toml [ht_ground_wet_debug]) */
void wet_cfg_defaults(HtWetCfg* c);
/* overrides from the INI text; unknown values keep the current one and add a line to `bad` (may be NULL) */
void wet_cfg_parse(HtWetCfg* c, const char* ini, int len, char* bad, int bad_n);
/* "patch=1 timing=Auto plook=V4 Clear 0.55 ..." */
void wet_cfg_text(const HtWetCfg* c, char* out, int n);

/* data buffer layout (the shader templates', tools/gen_wet.py + gen_enemy.py): control at 0 (u32 slot 0..2, u32 serial), slot s at
 * 256 + 131072 s (w008 S3: 512 KiB, 128 KiB slots). A slot's first 64 KiB = bbhost 0.5.8.6's ground layout byte for byte:
 *   0..4415 HtGwData | 4416..4479 shelter values | 4480..4607 the port's enemy values (bbhost: reserved for the port) |
 *   4608..7679 indoor boxes (64 x 32 B + plane pool + first-plane table at 7616) | 7680..8191 height table buckets 49..80 |
 *   8192..59455 window | 59456..65535 open30 block (near, far, tile header 64704, sky bits 64720, buckets 0..48 at 64752).
 * w009 (stage 3): the second 64 KiB (+65536) = bbhost e015's enemy layout at e015's offsets (gen_enemy.py):
 *   +0 uint4 HT box count, flags, view, layout 2 | +16 W PR PG dark | +32..4127 not used (the HT boxes are read from the ground half's
 *   rows, one list for both) | +4128 feet + radius, +4144 height / margins / box edge, +4160 gloss / F0 / kB / Tint strength |
 *   +4192..4463 not used (e005 option B) | +4480..7567 the enemy indoor boxes (layout 2: 16 + 3072 bytes) | +7568..7631 the shelter
 *   values (mode 1 = the ground's window at 8192 is on the GPU) | +7680..8719 reserved for e013's dry records (stage 4) |
 *   +8720.. not used (no second window: the enemy template reads the ground's at 8192). 4480..4607 of the ground half: not used now. */
#define HTW_BUF_BYTES 524288u
#define HTW_SLOT_BYTES 131072u
#define HTW_SLOT_OFF(s) (256u + HTW_SLOT_BYTES * (unsigned)(s))
#define HTW_ENEMY_HALF 65536u
typedef char htw_slots_fit[HTW_SLOT_OFF(2) + HTW_SLOT_BYTES <= HTW_BUF_BYTES && HTW_SLOT_OFF(1) - HTW_SLOT_OFF(0) == 131072u ? 1 : -1];
typedef char htw_data_below_values[sizeof(HtGwData) <= 4416u ? 1 : -1];

typedef struct HtWetIn {
    int world_load;    /* w007 (S1): this step is a world load (htwet_wload.h: block change / player change / position back) */
    int have_player;   /* the player character could be read */
    int have_block;    /* the map block is valid (area 21..36) */
    uint32_t block;
    int have_pos;
    float pos[3];
    HtGwFlagFn flag;   /* event flag reader for the rain rule (NULL: all flags unreadable -> no rain) */
    void* user;
} HtWetIn;

typedef struct HtWetStatus {
    HtGwRain rain;
    int slot;          /* area slot, -1 none */
    double W, c, S, P, Ww;
    unsigned boxes, in_range, flags;
    const char* stage;
    double clock;      /* in-world clock (s) */
    /* w007 */
    int mm_ht;         /* map meters: the HT weather (the current HT map's HT term, held outside them) */
    int warp_now;      /* 1 on the step that found a warp (every map meter was reset to dry) */
    int warp_count, warp_from, warp_to, warp_armed;
    double warp_jump;  /* the last warp's jump, m */
    int look;          /* the look in force (HTW_LOOK_*) */
} HtWetStatus;

void wet_init(void);
void wet_menu_look(int value);
/* one 10 Hz step (dt in s, clamped to 0..0.25 inside): rain, Auto, boxes, the whole HtGwData into *out.
 * w007: map meters (ht_gw_seam.c) and the warp reset (ht_gw_warp.c), bbhost 0.5.8.6's order: the world load arms the check with the
 * last valid position, the slot follows the block, the check runs, then the meters step */
void wet_step(const HtWetCfg* c, double dt, const HtWetIn* in, HtGwData* out, HtWetStatus* st);
/* w007: the rain state of the last wet_step (the enemy module's map meters use the same HT weather) */
const HtGwRain* wet_rain(void);
/* w007: the next log message of wet_step (warps, the HT weather, area switches); 0 = none */
int wet_take_msg(char* out, int n);
/* the ripple time for the 100 Hz writer: advances its clock by dt while the world runs (last wet_step's state) */
float wet_ripple_time(const HtWetCfg* c, double dt);

/* data buffers (one per device): wet_publish writes `d` into the unused slot and then switches the control word */
int wet_attach(void* mapped);   /* 1 = attached */
void wet_detach(void* mapped);
void wet_publish(const HtGwData* d);
/* w004a: d + the 64 shelter bytes (slot 4416) + the window (slot 8192, 51,264 B; copied into a slot only when that slot's copy
 * is older than win_seq; NULL = keep) */
void wet_publish_sh(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq);
/* w004b: + the 80 enemy bytes (NULL = zeros = Off), written in the same publish, before the control word changes.
 * w009: HtEwValues' first 32 bytes go to the enemy half +0, its last 48 to +4128 (e015's offsets) */
#define HTW_EV_OFF_BYTES (HTW_ENEMY_HALF + 0u)
#define HTW_EV2_OFF_BYTES (HTW_ENEMY_HALF + 4128u)
#define HTW_EV_BYTES 80u
#define HTW_EV_HEAD_BYTES 32u
#define HTW_EIB_OFF_BYTES (HTW_ENEMY_HALF + 4480u) /* w009: the enemy indoor boxes, layout 2 (HtIb64Region: 16 + 3072 bytes) */
#define HTW_EIB_BYTES 3088u
#define HTW_ESH_OFF_BYTES (HTW_ENEMY_HALF + 7568u) /* w009: the enemy shelter values (64 bytes) */
void wet_publish_all(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80);
/* w005: + the indoor box records (nib x 96 bytes at slot 4608, HtGwIbRec) and their count nib in the header pad (h.pad[0], the shader's
 * hdr.z), in the same publish. nib 0 / ib NULL: the header pad 0 and 4608.. not written (w004c's bytes). 4480..4607 are not touched. */
/* w008 (WET-16): ib = the 3072 bytes for 4608..7679 (bbhost 0.5.8.5: nib <= 64 records of 32 B, the plane pool, the table at 7616);
 * o30 = the window's open30 block (HtGwShO30: 6080 bytes at 59456 + 512 at 7680), copied with the window (same seq) or NULL */
#define HTW_IB_OFF_BYTES 4608u
#define HTW_IB_BLOCK_BYTES 3072u
#define HTW_IB_MAX 64u
#define HTW_O30_OFF 59456u
#define HTW_O30_BYTES 6080u
#define HTW_O30X_OFF 7680u
#define HTW_O30X_BYTES 512u
typedef char htw_ib_fits[HTW_IB_OFF_BYTES >= 4480u + HTW_EV_BYTES && HTW_IB_OFF_BYTES + HTW_IB_BLOCK_BYTES == HTW_O30X_OFF &&
                         HTW_O30X_OFF + HTW_O30X_BYTES == 8192u && HTW_O30_OFF + HTW_O30_BYTES == HTW_ENEMY_HALF ? 1 : -1];
void wet_publish_all_ib(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                        unsigned nib, const void* o30);
/* w009: + the enemy half's indoor boxes (eib: HTW_EIB_BYTES, NULL = count 0) and shelter values (esh64, NULL = mode 0), same publish */
void wet_publish_all_e(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                       unsigned nib, const void* o30, const void* eib, const void* esh64);
/* w010: + the dry records (dm1040: HT_EW_DM_BYTES = 1040 bytes for enemy +7680..8719; NULL = not touched: w009's bytes), same publish */
#define HTW_EDM_OFF_BYTES (HTW_ENEMY_HALF + 7680u)
#define HTW_EDM_BYTES 1040u
void wet_publish_all_e2(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                        unsigned nib, const void* o30, const void* eib, const void* esh64, const void* dm1040);
/* r3: + ib_copy = 1: the 3072 bytes are written also with nib 0 (the wet boxes after no dry record); e2 = e3 with ib_copy 0 */
void wet_publish_all_e3(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                        unsigned nib, const void* o30, const void* eib, const void* esh64, const void* dm1040, int ib_copy);
typedef char htw_enemy_fits[HTW_EV2_OFF_BYTES + 48u <= HTW_EIB_OFF_BYTES && HTW_EIB_OFF_BYTES + HTW_EIB_BYTES == HTW_ESH_OFF_BYTES &&
                            HTW_ESH_OFF_BYTES + 64u <= HTW_ENEMY_HALF + 7680u ? 1 : -1];
/* w004b: the current slot's player feet + inner radius (w009: enemy +4128, one aligned 16-byte store) only (the 10 ms writer) */
void wet_publish_ew_pos(const float xyzr[4]);
/* w004c fix round: bit1 (the D families' player cylinder) into the enemy flags word (w009: enemy +4) of every slot whose bit0 (player valid)
 * is set, at once, from any thread (one CAS per slot; no allocation, no Vulkan). The worker keeps it in its next publishes
 * (h1_capsule_d() is 1 by then) and checks h1_capsule_d() again after each publish (htwet_top.c), so a publish made just before
 * cannot clear it. */
void wet_force_dcyl(void);
void wet_publish_rt(float rt);  /* the current slot's ripple time (4360) only */
void wet_publish_off(void);     /* every attached buffer: control slot 0 and every slot zero (dry, flags 0) */
