/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - hunters_tempest_wet: the wet-ground bbhost plugin (entry points, menu, status page, per-frame work).
 */
#include "bbhost_plugin.h"
#include "ht_gw_auto.h"

#include "ht_boxes.h"
#include "ht_gw_cover.h"
#include "ht_gw_extra.h"
#include "ht_gw_patch.h"
#include "ht_gw_patch2.h"
#include "ht_gw_puddle.h"
#include "ht_gw_rain.h"
#include "ht_gw_ramp.h"
#include "ht_gw_seam.h"
#include "ht_gw_warp.h"
#include "ht_gw_sheen.h"
#include "ht_gw_table.h"
#include "ht_gw_vnorm.h"
#include "ht_gw_wall.h"
#include "ht_gw_wet.h"

#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h> /* GetTickCount64, QueryPerformanceCounter only */

#ifdef HT_TEST_OLDNAME
#define GW_NAME "ht_ground_wet_debug"
#else
#define GW_NAME "hunters_tempest_wet"
#endif
#define GW_OLDNAME "ht_ground_wet_debug"
#define GW_ENEMY_NAME "hunters_tempest_wet_enemy"
#define GW_VERSION "2.0.0" 
#define GW_BANNER_TAG "" 
#include "ht_gw_receiver.h"
#include "ht_gw_rows.h"
#include "ht_geometry_gpu.h"
#include "m35_patch.h"
#include "ht_gw_leaf.h"
#include "ht_shadercache.h"
#include "ht_forms.h"
#ifndef HT_M35_DEFAULT
#define HT_M35_DEFAULT 0
#endif
#ifndef HT_S1_DEFAULT
#define HT_S1_DEFAULT 0  /* config surface1 default Off: DXC +31..43 s a ground shader (6.3 s -> 37..50 s; 14 x the SPIR-V words) */
#endif
#define GW_PATCH_ID HT_GW_PATCH2_ID "+cover+" HT_GW_WET_ID
#define GW_MAX_SLOTS 160
typedef char gw_max_slots_fit[HT_GW_ENTRIES + HT_GW_LEAF_ENTRIES <= GW_MAX_SLOTS ? 1 : -1];
#define GW_STATE_FRAMES 30u    /* shader_state polling period of set overrides */
#define GW_BACKOFF_FIRST 30u    /* frames until the second try of a name not met yet */
#define GW_BACKOFF_PLAIN 300u   /* cap for plain names (never stopped) */
#define GW_BACKOFF_LIFT 600u    /* cap for ~lift rows (stopped after variant_stop_seconds) */
#define GW_POLL_S 0.1           /* rain signal: 10 Hz */
#define GW_STATUS_S 0.5         /* the Status page's values */
#define GW_PAGE "ground_wet"
#define GW_PAGE2 "puddles_film"
#define GW_PAGE3 "fine_tuning"
#define GW_PAGE4 "startup"
#define GW_STATUS_PAGE "status"

#define HOST_HAS(api, field) ((api)->size >= offsetof(BbHostApi, field) + sizeof((api)->field))

/* the one shader-data layout (ht_gw_patch.h) fits the host's 64 KiB, with its reserved blocks */
typedef char gw_data_max_is_host_s[HT_GW_SHADER_DATA_MAX == BB_SHADER_DATA_BYTES ? 1 : -1];
typedef char gw_data_fits_host[sizeof(HtGwData) <= BB_SHADER_DATA_BYTES && HT_GW_RSV_FREE_OFFSET <= BB_SHADER_DATA_BYTES ? 1 : -1];
typedef char gw_vnorm_rows[HT_GW_VNORM_ROWS == HT_GW_ENTRIES ? 1 : -1];

BB_PLUGIN_EXPORT const BbPluginInfo bb_plugin_info = {
    BB_PLUGIN_API_VERSION, BB_PLUGIN_OPT_IN | BB_PLUGIN_LIVE_SWITCH, GW_NAME, "Hunter's Tempest wet", GW_VERSION, "Aoyagarash",
    "Hunter's Tempest 2.0.0: map ground in Hunter's Tempest rain darkens, turns glossy and gathers vanilla-like puddles, and walls "
    "and steep faces get a lighter wet look (ceilings stay dry), on every DOL map G-buffer shader (GXFlver_*DOL*_Gbuf), "
    "dry under HT's rain-stop boxes. Looks and views switch live in its menu; keys F6 View, F7 Rain, F8 Ground wet, "
    "Shift+F6 Film gloss, Shift+F7 Pool gloss, Shift+F8 Puddle amount. Its first row, Rain (also F7), stops all HT rain while the rain item stays in the inventory. "
    "Enemy wet: the enemy plugin hunters_tempest_wet_enemy follows the rows Wetness and Enemy wet of this menu."};

#define GW_WALL_CHOICES "Match Wetness|Off|Light|Medium|Heavy"
#define GW_LOOK_CHOICES "Light|Medium|Heavy|Auto|Auto fast"
#define GW_PLOOK_CHOICES "V0 Now|V1 Mud|V3 Mud+gaps|V4 Clear 0.55|V4 Clear 0.40"
#define GW_DARK_CHOICES "0.20|0.35|Vanilla 0.52|0.70|Off"
#define GW_AMOUNT_CHOICES "Match Wetness|0.30|0.40|0.48"
#define GW_POOL_CHOICES "Small|Vanilla|All pool"
#define GW_FILM_CHOICES "Match Wetness|0.75|0.65|0.55|0.45"
#define GW_FSHINE_CHOICES "Match Wetness|Half|Off"
#define GW_FDARK_CHOICES "Match Wetness|Medium|Light"
#define GW_PGLOSS_CHOICES "0.99|0.93|0.88"
#define GW_SHEEN_CHOICES "Off|Weak|Strong"
#define GW_AREA_CHOICES "Pool|Clean"
#define GW_RIPPLES_CHOICES "Off|Weak|Strong"
#define GW_DOWN_CHOICES "Off|30 deg|45 deg|60 deg"
#define GW_PSLOPE_CHOICES "6-14 deg|12-25 deg|20-35 deg"
#define GW_SNORMAL_CHOICES "Face|Vertex"
#define GW_LBL_LOOK "Wetness"
#define GW_LBL_WALLS "Walls"
#define GW_LBL_PLOOK "Puddle look"
#define GW_LBL_DARK "Puddle dark"
#define GW_LBL_FILM "Film gloss"
#define GW_LBL_AMOUNT "Puddle amount"
#define GW_LBL_VIEW "View"
#define GW_LBL_FDARK "Film dark"
#define GW_LBL_FSHINE "Film shine"
#define GW_LBL_PGLOSS "Pool gloss"
#define GW_LBL_SHEEN "Pool sheen"
#define GW_LBL_AREA "Sheen area"
#define GW_LBL_RIPPLES "Ripples"
#define GW_LBL_DOWN "Down faces"
#define GW_LBL_PSLOPE "Puddle slope"
#define GW_LBL_SNORMAL "Slope normal"
#define GW_LBL_SHELTER "Shelter"
#define GW_LBL_SEDGE "Room edge"
#define GW_SHELTER_CHOICES "On|Off"
#define GW_SEDGE_CHOICES "Smooth|Off"
#define GW_LBL_IBOX "Indoor boxes"
#define GW_IBOX_CHOICES "On|Off"
#define GW_LBL_I30 "Incidence 15"
#define GW_I30_CHOICES "On|Off"
#define GW_LBL_GW "Ground wet"
#define GW_GW_CHOICES "On|Off"
#define GW_LBL_RAIN "Rain"
#define GW_LBL_EW "Enemy wet"
#define GW_EW_CHOICES "On|Off"
#define GW_LBL_LEAVES "Leaves"
#define GW_LEAVES_CHOICES "On|Off"
#define GW_RAIN_CHOICES "On|Off"
BB_PLUGIN_EXPORT const BbOption bb_plugin_options[] = {
    {BB_OPT_HEADING | BB_OPT_PANEL | BB_OPT_MENU, GW_PAGE, "Ground wet", "Hunter's Tempest: wet ground.",
     "Ground wet", 0, 0, NULL},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "rain", GW_LBL_RAIN,
     "F7: Off stops all HT rain", "On", 0, 0, GW_RAIN_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "ground_wet_on", GW_LBL_GW,
     "F8: Off = dry, enemies+objects", "On", 0, 0, GW_GW_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "wetness", GW_LBL_LOOK,
     "Auto: grows with rain.", "Auto", 0, 0, GW_LOOK_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "enemy_wet", GW_LBL_EW,
     "Off: enemies stay dry.", "On", 0, 0, GW_EW_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "leaves", GW_LBL_LEAVES,
     "Off: leaves stay vanilla.", "On", 0, 0, GW_LEAVES_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "shelter", GW_LBL_SHELTER,
     "Roof data; Off = rain boxes only.", "On", 0, 0, GW_SHELTER_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "view", GW_LBL_VIEW,
     "F6: Wet <-> Mask, more views", "Wet", 0, 0,
     "Wet|Debug|Wet+Debug|Mask|Shelter|Tint|Grid"},
    {BB_OPT_BOOL | BB_OPT_LIVE, "keys", "Keys F6-F8",
     "F6 F7 F8 and Shift+F6..F8.", "true", 0, 0, NULL},
    {BB_OPT_HEADING | BB_OPT_PANEL, GW_PAGE2, "Puddles & film", "Puddles and the wet film.", NULL, 0, 0, NULL},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "walls", GW_LBL_WALLS,
     "Wall wetness; Off = dry walls.", "Match Wetness", 0, 0, GW_WALL_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "puddle_look", GW_LBL_PLOOK,
     "How puddles look.", "V4 Clear 0.55", 0, 0, GW_PLOOK_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "puddle_dark", GW_LBL_DARK,
     "Ratio to floor; not V4.", "Vanilla 0.52", 0, 0, GW_DARK_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "puddle_amount", GW_LBL_AMOUNT,
     "Shift+F8: how many puddles", "Match Wetness", 0, 0, GW_AMOUNT_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "pool_size", "Pool size",
     "Flat water in puddles.", "Vanilla", 0, 0, GW_POOL_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "film_gloss", GW_LBL_FILM,
     "Shift+F6: cap on film gloss", "0.65", 0, 0, GW_FILM_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "film_dark", GW_LBL_FDARK,
     "How dark the wet film is.", "Match Wetness", 0, 0, GW_FDARK_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "pool_gloss", GW_LBL_PGLOSS,
     "Shift+F7: lower = wider shine", "0.93", 0, 0, GW_PGLOSS_CHOICES},
    {BB_OPT_HEADING | BB_OPT_PANEL, GW_PAGE3, "Fine tuning", "Finer settings and checks.", NULL, 0, 0, NULL},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "ripples", GW_LBL_RIPPLES,
     "Rain rings on pools.", "Strong", 0, 0, GW_RIPPLES_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "down_faces", GW_LBL_DOWN,
     "Wet slopes facing down.", "30 deg", 0, 0, GW_DOWN_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "puddle_slope", GW_LBL_PSLOPE,
     "Max slope with puddles.", "20-35 deg", 0, 0, GW_PSLOPE_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "slope_normal", GW_LBL_SNORMAL,
     "Vertex: puddles steadier.", "Vertex", 0, 0, GW_SNORMAL_CHOICES},
    {BB_OPT_BOOL | BB_OPT_LIVE, "normal_check", "Normal check",
     "Test colours for normals.", "false", 0, 0,
     NULL},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "shelter_edge", GW_LBL_SEDGE,
     "Dry rooms up to the door.", "Smooth", 0, 0, GW_SEDGE_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "indoor_boxes", GW_LBL_IBOX,
     "Listed rooms stay dry.", "On", 0, 0, GW_IBOX_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "incidence30", GW_LBL_I30,
     "Slanted rain under eaves.", "On", 0, 0, GW_I30_CHOICES},
#ifdef HT_SC_MENU_ROW
    {BB_OPT_HEADING | BB_OPT_PANEL, GW_PAGE4, "Startup", "Used when the game starts.", NULL, 0, 0, NULL},
    {BB_OPT_BOOL | BB_OPT_LIVE, "shader_cache", "Shader cache",
     "Keeps the wet shaders for the next start.", "true", 0, 0, NULL},
#endif
    {BB_OPT_HEADING | BB_OPT_PANEL, GW_STATUS_PAGE, "Ground status", "What the plugin sees now.", NULL, 0, 0, NULL},
    {BB_OPT_END, NULL, NULL, NULL, NULL, 0, 0, NULL}};

/* ---- state (all touched on the game's main thread only: bb_plugin_image, then the host's callbacks) ---- */
static const BbHostApi* g_api;
static int g_on;
static int g_log_detail;
#define GW_LOGD(...) do { if (g_log_detail) g_api->log(__VA_ARGS__); } while (0)

enum { SLOT_WAITING = 0, SLOT_SET = 1, SLOT_REFUSED = 2, SLOT_STOPPED = 3 };
typedef struct Slot {
    char name[160];
    int entry;
    int base;            /* ~lift rows: the plain name's slot; plain rows: -1 */
    int status;          /* SLOT_* */
    int state;           /* last shader_state seen, -1 none */
    int met;             /* shader_source gave a text once */
    int wet;             /* the override text holds the wet layer */
    int vn;
    uint32_t next;       /* frame of the next shader_source try */
    uint32_t interval;   /* back-off, frames */
    unsigned tries;      /* shader_source calls that gave 1 */
    ULONGLONG since_ms;
    int form;
} Slot;
static Slot g_slot[GW_MAX_SLOTS];
static int g_slots;
static int g_shaders_off;  /* shader_source returned 2: overrides do not apply */
static uint32_t g_frame;
static double g_stop_s = 0.0;
static int g_cov_last[7] = {-1, -1, -1, -1, -1, -1, -1};

static HtGwUpload g_up;
#define g_data (g_up.d)
static unsigned g_dbg = HT_GW_FLAG_ON | HT_GW_FLAG_BOXES | HT_GW_FLAG_GRID | HT_GW_FLAG_RING; /* the Debug view's bits */
static float g_range = 100.0f;
static float g_ring = 1.0f;      /* m */
static int g_guard;              /* 1: honour HT_MAP_GUARD (only the current map's guarded boxes) */
static double g_log_s = 1.0;
static double g_last_log = -1.0e9;
static int g_over_logged;
static unsigned g_over_max;
static int g_sub_index = -1;     /* the one SUBTRACT box (2412983) */
static int g_data_fail_logged;
static float g_edge = 0.25f;     /* m: soft box edge */
static int g_normal_blend;       /* config normal_blend: send the look's fN (else 0) */
static int g_normal_x_kept;

typedef struct Cand { float d2; int idx; } Cand;
static Cand g_cand[HT_BOX_COUNT];

/* looks, views, keys */
enum { VIEW_WET = 0, VIEW_DEBUG = 1, VIEW_BOTH = 2, VIEW_MASK = 3, VIEW_SHELTER = 4, VIEW_TINT = 5, VIEW_GRID = 6, VIEW_COUNT = 7 };
static const char* const kViews[VIEW_COUNT] = {"Wet", "Debug", "Wet+Debug", "Mask", "Shelter", "Tint", "Grid"};
enum { LOOK_LIGHT = 0, LOOK_MEDIUM = 1, LOOK_HEAVY = 2, LOOK_AUTO = 3, LOOK_AUTO_FAST = 4, LOOK_ROWS = 5 };
static const char* const kLooks[LOOK_ROWS] = {"Light", "Medium", "Heavy", "Auto", "Auto fast"};
static const uint16_t kFKey[3] = {63, 64, 65}; /* F6 F7 F8 */
static const char* const kFName[3] = {"F6", "F7", "F8"};
#define SC_LCTRL 224
#define SC_LSHIFT 225
#define SC_LALT 226
#define SC_RCTRL 228
#define SC_RSHIFT 229
#define SC_RALT 230
#define GW_MODS 4
static const uint16_t kModKey[GW_MODS] = {SC_LCTRL, SC_LSHIFT, SC_RCTRL, SC_RSHIFT};
static const char* const kModName[GW_MODS] = {"Left Ctrl", "Left Shift", "Right Ctrl", "Right Shift"};
enum { ROW_LOOK, ROW_PLOOK, ROW_FILM, ROW_WALLS, ROW_AMOUNT, ROW_VIEW, ROW_FDARK, ROW_SHEEN, ROW_PGLOSS, ROW_SHELTER, ROW_SVIEW, ROW_GW, ROW_RAIN, ROW_NONE };
static const int kKeyRow[5][3] = {{ROW_VIEW, ROW_RAIN, ROW_GW},          /* F6 View Wet <-> Mask, F7 Rain, F8 Ground wet */
                                  {ROW_FILM, ROW_PGLOSS, ROW_AMOUNT},
                                  {ROW_NONE, ROW_NONE, ROW_NONE},        /* Ctrl+: nothing */
                                  {ROW_NONE, ROW_NONE, ROW_NONE},        /* Alt (+ Ctrl / Shift)+: nothing */
                                  {ROW_NONE, ROW_NONE, ROW_NONE}};
static int g_look = LOOK_AUTO;
static int g_walls = HT_GW_WALLS_DEFAULT;
static int g_plook = HT_GW_PLOOK_V4_055; 
static int g_dark = HT_GW_DARK_DEFAULT;
static int g_plook_fix;
static char g_plook_old[32];                /* that config text, for the log */
static int g_amount = 0; 
static int g_pool = HT_GW_POOL_DEFAULT;
static int g_film = 2; 
static int g_fshine = HT_GW_FSHINE_DEFAULT;
static int g_fdark = HT_GW_FDARK_DEFAULT;
static int g_pgloss = HT_GW_PGLOSS_093; 
static int g_sheen = HT_GW_SHEEN_DEFAULT;
static int g_area = HT_GW_AREA_DEFAULT;
static int g_ripples = HT_GW_RIPPLES_DEFAULT;
static int g_down = HT_GW_DOWN_30; 
static int g_pslope = HT_GW_PSLOPE_20_35; 
static int g_snormal = HT_GW_SNORMAL_DEFAULT;
static int g_view = VIEW_WET;
static int g_normal_check;
static int g_keys_on = 1;
static int g_gw_on = 1;
static int g_leaves_on = 1;
static int g_fprev[3] = {1, 1, 1}; /* F6 F7 F8 held at the last read (1 at the start: a key held then does not step) */

/* clocks */
static double g_qpc_f;           /* QueryPerformanceFrequency */
static double g_step_s;
static double g_mono;            /* plugin seconds: real time, or frames * step */
static double g_real_last;       /* real time at the last frame (0: none) */
static double g_last_poll = -1.0e9;
static int g_poll_force = 1;
static double g_last_status = -1.0e9;
static int g_in_world_last = -1;

/* rain and ramp */
static HtGwRain g_rain;
static int g_rain_valid;
static HtGwRamp g_ramp;
static HtGwSoak g_soak;
static HtGwAuto g_auto;
static int g_meter_stage = -1;
static int g_meter_stage_slot = -1;
static HtGwPreset g_auto_p;
static int g_auto_lo;            /* its lower look and the upper look's share */
static double g_auto_t;
static double g_rfade;
static int g_mm_on = 1;
static int g_mm_ht = 0;
static int g_mm_ht_logged = -1;
static int g_mm_rain[HT_GW_SEAM_SLOTS];
static int g_warp_on = 1;
static HtGwWarp g_warp;
static int g_warp_gap = 1;
static int g_gate_cfg = 1;
static int g_m35_on = HT_M35_DEFAULT;
static int g_s1_on = 1;
static HtGwGate g_gate;
static HtGwM36Gate g_m36 = {1, HT_GW_RAIN_SRC_OWN, 1};
static double g_gate_dt;
#define GW_RS_FLAG 70009960u
#define GW_RS_HEART 70009968u    /* H: kept 1 while F_OFF is 1 (HT's watchdog 19326513 clears it every 3 s; H 0 for 3 s -> F_OFF 0) */
#define GW_RS_HINT_S 2.0
enum { RS_NONE = 0, RS_OK = 1, RS_WAIT = 2, RS_NOSET = 3, RS_REFUSED = 4, RS_NOGET = 5 };
static int g_rain_on = 1;        /* the Rain row (config rain): 1 On (HT rain as its data has it), 0 Off (F_OFF held 1) */
static int g_rs_release;         /* switched off: F_OFF 0 once at the next on_frame */
static int g_rs_reassert = 1;    /* the start, a world load, a switch-on, the row: the next check logs what it found */
static const char* g_rs_why = "start";
static int g_rs_state = RS_NONE; /* the last check (RS_*) */
static int g_rs_flag = -1;       /* F_OFF as last read or written (-1: not known) */
static unsigned g_rs_writes;     /* F_OFF writes made */
static unsigned g_rs_backs;
static unsigned g_rs_heart;      /* heartbeat writes */
static double g_rs_s_on;         /* in-world seconds with F_OFF 1 and the current HT map's S still 1 */
static int g_rs_hint;
static float g_rpix;
static int g_params_logged;
static int g_status_rows;
static int g_sh_on = 1;          /* the Shelter row: On (default) */
static int g_sh_edge;            /* the Room edge row: 0 Smooth (rule strength 1), 1 Off (0) */
static const char* const kShelterNames[2] = {"On", "Off"};
static const char* const kSedgeNames[2] = {"Smooth", "Off"};
static void set_shelter(int on, const char* why);
static void set_sedge(int i, const char* why);
static void sh_load_for(uint32_t block, const char* why);
static void ib_read(const char* why);
static void set_ibox(int on, const char* why);
static void ib_forget_gpu(void);
static int g_ib_cfg = 1;
static int g_i30_on = 1;
static void set_i30(int on, const char* why);
static void sh_o30_forget(void);
static int g_wb_code;                            /* the texts of this run carry the wet-box lines (a usable file at the start) */
static int g_wb_row;
static float g_wb_hdr;                           /* this frame's 4316 value (0: none) */
static void wb_read(const char* why);
static void wb_text(char** text, const char* name);
static void wb_status(char* v, size_t n);
static void wb_log_second(int have_pos, const float pos[3]);
static unsigned ib_frame_wb(int have_at, const float at[3], int have_block, uint32_t block, const float* vp);
#define GW_STATUS_ROWS 13
static char g_status_val[GW_STATUS_ROWS][64];
typedef struct GwLeafBlock {
    float m[16];
    float eye[3];
    float valid;     /* 4556: 1 = a camera known (the last good one is kept), 0 = none: the leaves keep the game's look */
    float pad[12];   /* 4560..4607: 0 */
} GwLeafBlock;
typedef char gw_leaf_block_128[sizeof(GwLeafBlock) == 128u ? 1 : -1];
static GwLeafBlock g_leafblk;
static int g_leaf_fi = 1;         /* 0: the host has no frame_info - no leaf rows at all (Leaves off) */
static int g_leaf_first_logged;
static int g_leaf_fail_logged;
static int g_prep_active;
static double g_prep_t0, g_prep_next_show;
static double g_key_text_until = -1.0e9; /* a key's 4 s line is not overwritten by the prep line */
static volatile int g_prep_beat;  /* +1 each on_frame while on: the enemy plugin sees the ground show the combined line */
static void prep_counts(int* done, int* total);

/* ---- small helpers ---- */

static int truthy(const char* v) {
    return v && (atoi(v) != 0 || !strcmp(v, "true") || !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "True"));
}

static int same_word(const char* a, const char* b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        ++a;
        ++b;
    }
    return *a == *b;
}

/* index of `v` in `names` (case-insensitive, surrounding quotes ignored), else -1 */
static int choice_of(const char* v, const char* const* names, int n) {
    char buf[32];
    size_t l;
    int i;
    if (!v) return -1;
    while (*v == ' ' || *v == '"') ++v;
    snprintf(buf, sizeof buf, "%s", v);
    l = strlen(buf);
    while (l && (buf[l - 1] == ' ' || buf[l - 1] == '"')) buf[--l] = 0;
    for (i = 0; i < n; ++i)
        if (same_word(buf, names[i])) return i;
    return -1;
}

static const char* const kOldIndex0[1] = {"By look"};
static int choice_old(const char* v, const char* const* names, int n) {
    const int i = choice_of(v, names, n);
    return i >= 0 ? i : choice_of(v, kOldIndex0, 1) == 0 ? 0 : -1;
}

static int amount_of(const char* v) {
    int i = choice_old(v, HT_GW_AMOUNT_NAMES, HT_GW_AMOUNTS);
    if (i >= 0 || !v) return i;
    while (*v == ' ' || *v == '"') ++v;
    if (v[0] >= '0' && v[0] <= '9') {
        const double t = atof(v);
        if (fabs(t - 0.30) < 0.005) return 1;
        if (fabs(t - 0.40) < 0.005) return 2;
        if (fabs(t - 0.48) < 0.005) return 3;
    }
    return -1;
}
static int pool_of(const char* v) {
    static const char* const kAll[1] = {"all"};
    int i = choice_of(v, HT_GW_POOL_NAMES, HT_GW_POOLS);
    if (i < 0 && choice_of(v, kAll, 1) == 0) i = 2;
    return i;
}

static double real_s(void) {
    LARGE_INTEGER c;
    if (g_qpc_f <= 0.0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        g_qpc_f = (double)f.QuadPart;
    }
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / g_qpc_f;
}

static double frame_dt(void) {
    double t, dt;
    if (g_step_s > 0.0) {
        g_mono += g_step_s;
        return g_step_s;
    }
    t = real_s();
    dt = g_real_last > 0.0 ? t - g_real_last : 0.0;
    g_real_last = t;
    g_mono = t;
    if (dt < 0.0) dt = 0.0;
    if (dt > 0.25) dt = 0.25;
    return dt;
}

/* the world runs: in a world, no loading screen, no world_pause (world_state, API 29; older: a player exists) */
static int world_runs(int have_player, unsigned* flags_out) {
    *flags_out = 0;
    if (HOST_HAS(g_api, world_state) && g_api->world_state) {
        BbWorldState ws;
        memset(&ws, 0, sizeof(ws));
        ws.size = (uint32_t)sizeof(ws);
        if (g_api->world_state(&ws) == 0) {
            *flags_out = ws.flags;
            return (ws.flags & BB_WORLD_IN) && !(ws.flags & (BB_WORLD_LOADING | BB_WORLD_PAUSED));
        }
    }
    return have_player;
}

static int is_auto(void) { return g_look >= LOOK_AUTO; }
static int is_fast(void) { return g_look == LOOK_AUTO_FAST; }
static double soak_rate(void) { return g_look == LOOK_AUTO_FAST ? HT_GW_SOAK_FAST : 1.0; }
static double soak_now(void) { return ht_gw_soak_now(&g_soak); }
static double auto_rate(void) { return is_fast() ? HT_GW_AUTO_FAST : 1.0; }
static double auto_c0(void) { return HT_GW_AUTO_CSTART; }
static double auto_cmax(void) { return ht_gw_auto_cmax(g_amount); }
static HtGwAutoState auto_now(void) { return ht_gw_auto_now(&g_auto); }
static double auto_S(void) { return auto_now().S; }
/* the puddle threshold Auto sends: CDF^-1(c) (0 without puddles) */
static float auto_A(void) { return ht_gw_auto_T(auto_now().c); }
static const char* auto_stage(void) {
    const HtGwAutoState st = auto_now();
    return ht_gw_auto_stage(&st, g_rain.rain, auto_cmax());
}
static double info_S(void) { return is_auto() ? auto_S() : soak_now(); }
static void auto_update(void) { ht_gw_preset_lerp(auto_S(), &g_auto_p, &g_auto_lo, &g_auto_t); }
/* the preset in use: a whole look, or (Auto) the lerp at the current slot's S */
static const HtGwPreset* preset(void) { return is_auto() ? &g_auto_p : &HT_GW_PRESET[g_look]; }
static void auto_hold(double dt) {
    const HtGwAutoState st = auto_now();
    const double th = (double)ht_gw_auto_T_high(g_amount);
    const double P = st.c > 0.0 && th > 0.0 ? (double)auto_A() / th : 0.0;
    ht_gw_ramp_hold(&g_ramp, dt, st.W, P, st.W);
}
static void mm_rain(void) {
    if (g_rain.have_block && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS) g_mm_ht = g_rain.ht ? 1 : 0;
    if (g_mm_ht != g_mm_ht_logged) {
        GW_LOGD(GW_NAME ": map meters: HT weather %s (%s) - every HT map's slot runs on it, the current slot on its own signal",
                   g_mm_ht ? "rain" : "dry", g_rain.have_block && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS ? ht_gw_slot_name(g_rain.map) :
                   "held: the block is not an HT map");
        g_mm_ht_logged = g_mm_ht;
    }
    ht_gw_seam_rains(g_ramp.cur, g_rain.rain, g_mm_ht, g_rain.test, g_mm_rain);
}
static void mm_ramp(double dt) {
    int k;
    if (!is_auto()) {
        ht_gw_seam_ramp(&g_ramp, dt, g_mm_rain, preset());
        return;
    }
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) {
        const HtGwAutoState st = g_auto.s[k];
        const double th = (double)ht_gw_auto_T_high(g_amount);
        const double P = st.c > 0.0 && th > 0.0 ? (double)ht_gw_auto_T(st.c) / th : 0.0;
        if (k == g_ramp.cur) continue;
        ht_gw_seam_hold(&g_ramp, k, st.W, P, st.W);
    }
}
static const char* look_text(char* buf, size_t n) {
    if (!is_auto()) {
        snprintf(buf, n, "%s", kLooks[g_look]);
    } else {
        const HtGwAutoState st = auto_now();
        snprintf(buf, n, "%s W %.2f c %.1f%% S %.2f %s%s", kLooks[g_look], st.W, 100.0 * st.c, st.S, auto_stage(), is_fast() ? " x10" : "");
    }
    return buf;
}
/* the wall block for the wall W `Ww`: the whole look's, or Auto's lerp */
static void wall_block(double Ww, HtGwWall* o) {
    if (is_auto())
        ht_gw_wall_fill_auto(auto_S(), g_walls, Ww, o);
    else
        ht_gw_wall_fill(g_look, g_walls, Ww, o);
}

static void puddle_data(HtGwPuddle* pd, float* T, float* gW) {
    const HtGwPreset* p = preset();
    ht_gw_puddle_fill(p, g_plook, g_amount, g_pool, g_film, g_dark, pd);
    pd->gPool = ht_gw_pool_gloss(pd->gPool, g_pgloss);
    *T = ht_gw_amount_T(p, g_amount);
    *gW = ht_gw_film_gW(p, g_film);
    if (is_auto()) {
        *T = auto_A();
        if (g_plook != HT_GW_PLOOK_V0) pd->eP = ht_gw_pool_offset(*T, g_pool);
    }
}

static float puddle_T(void) { return is_auto() ? auto_A() : ht_gw_amount_T(preset(), g_amount); }

static const char* walls_text(char* buf, size_t n);

static const char* dark_text(void) {
    return g_plook == HT_GW_PLOOK_V0 ? "n/a (V0)" : ht_gw_plook_is_clear(g_plook) ? "n/a (V4)" : HT_GW_DARK_NAMES[g_dark];
}

/* one line with every number the puddle rows give the shader */
static void log_puddle(const char* why) {
    HtGwPuddle pd;
    float T, gW;
    char lt[64];
    puddle_data(&pd, &T, &gW);
    GW_LOGD(GW_NAME ": puddles %s, dark %s, amount %s (T %.2f with look %s), pool %s, film gloss %s (gW %.2f) [%s; data only, "
               "no new shader text] | eR %.3f eP %.4f eE %.3f kH %.2f | tint %.4f %.4f %.4f kA %.4f | gamma %.2f L0 %.3f gPool %.2f "
               "(pool gloss %s) F0p %.4f | kR %.0f (%s)",
               HT_GW_PLOOK_NAMES[g_plook], dark_text(), HT_GW_AMOUNT_NAMES[g_amount], T, look_text(lt, sizeof lt),
               g_plook == HT_GW_PLOOK_V0 ? "all (V0)" : HT_GW_POOL_NAMES[g_pool], HT_GW_FILM_NAMES[g_film], gW, why, pd.eR, pd.eP,
               pd.eE, pd.kH, pd.tint[0], pd.tint[1], pd.tint[2], pd.kA, pd.gamma, pd.L0, pd.gPool, HT_GW_PGLOSS_NAMES[g_pgloss], pd.F0p,
               pd.kR, pd.kR > 0.0f ? "puddle = ratio x the wet floor" : "absolute tint, as 0.4.0");
    if (is_auto())
        GW_LOGD(GW_NAME ": auto puddles (amount %s): P 1 and T = CDF^-1(c) of the shader's noise; c from %.1f %% of a flat floor when the "
                   "film is full (T %.4f) to %.1f %% at HIGH (T %.2f)%s; now c %.2f %% (T %.4f)",
                   HT_GW_AMOUNT_NAMES[g_amount], 100.0 * auto_c0(), ht_gw_auto_T(auto_c0()), 100.0 * auto_cmax(), ht_gw_auto_T_high(g_amount),
                   g_plook == HT_GW_PLOOK_V3 ? ", V3's gap term kH 0.06 makes it a little larger" : "", 100.0 * auto_now().c, auto_A());
}

static void film_ab(float* a, float* b) { ht_gw_film_dark(preset(), g_fdark, a, b); }

static void log_film_shine(const char* why) {
    char lt[64];
    float gwl, kbl;
    ht_gw_film_keep(preset(), g_film, g_fshine, &gwl, &kbl);
    GW_LOGD(GW_NAME ": film shine %s [%s; data only, no new shader text] | the floor film's baked-specular boost 1 + kB w: kB %.3f (look %s's "
               "own %.3f); walls keep kBW, pool gloss and sheen keep their rows; the puddles keep the look's gW / kB (4308 %.2f, 4312 %.3f; 0 = as the film)",
               HT_GW_FSHINE_NAMES[g_fshine], why, ht_gw_film_kB(preset(), g_fshine), look_text(lt, sizeof lt), preset()->kB, gwl, kbl);
}

static void log_film_dark(const char* why) {
    float a, b;
    char lt[64];
    film_ab(&a, &b);
    GW_LOGD(GW_NAME ": film dark %s [%s; data only, no new shader text] | the floor film darkens a %.2f + b %.2f phi (look %s's own: "
               "%.2f + %.2f phi); the puddle follows (a ratio of the film-darkened floor), the walls keep their row",
               HT_GW_FDARK_NAMES[g_fdark], why, a, b, look_text(lt, sizeof lt), preset()->a, preset()->b);
}

static void log_pool_gloss(const char* why) {
    HtGwPuddle pd;
    float T, gW;
    puddle_data(&pd, &T, &gW);
    GW_LOGD(GW_NAME ": pool gloss %s [%s; data only, no new shader text] | gPool %.2f with puddles %s%s",
               HT_GW_PGLOSS_NAMES[g_pgloss], why, pd.gPool, HT_GW_PLOOK_NAMES[g_plook],
               g_plook == HT_GW_PLOOK_V0 ? " (V0: at most its look's own gP)" : "");
}

static void log_area(const char* why) {
    GW_LOGD(GW_NAME ": sheen area %s [%s; data only, no new shader text] | clean %d: %s", HT_GW_AREA_NAMES[g_area], why,
               g_area == HT_GW_AREA_CLEAN,
               g_area == HT_GW_AREA_CLEAN ? "the Pool sheen weighted by smoothstep(0.25, 0.75, the pool without the gap term kH)"
                                          : "the Pool sheen weighted by the pool (0.5.1)");
}
static void log_ripples(const char* why) {
    const HtGwRipplePreset* r = &HT_GW_RIPPLE_PRESET[g_ripples];
    if (g_ripples == HT_GW_RIPPLES_OFF)
        GW_LOGD(GW_NAME ": ripples Off [%s; data only, no new shader text] | 4352..4387 zero: no ripple line runs", why);
    else
        GW_LOGD(GW_NAME ": ripples %s [%s; data only, no new shader text] | tilt %.2f, cell %.2f m, ring %.2f m/s for %.2f s, "
                   "wavelength %.3f m, cycle %.1f s (time wraps at %.0f s); rain fade %.2f (2 s in / out); far fade below 4..2 "
                   "pixels a wavelength (pixel %.2e at 1 m)",
                   HT_GW_RIPPLES_NAMES[g_ripples], why, r->tilt, r->cell, r->speed, r->life, r->wave, r->cycle,
                   r->cycle * (double)HT_GW_RIPPLE_WRAP, g_rfade, g_rpix > 0.0f ? g_rpix : HT_GW_RPIX_DEFAULT);
}
static void log_down(const char* why) {
    char t[40];
    if (g_down == HT_GW_DOWN_OFF)
        GW_LOGD(GW_NAME ": down faces Off [%s; data only, no new shader text] | yf 0: faces facing down past -0.10 stay dry "
                   "(0.5.1)", why);
    else
        GW_LOGD(GW_NAME ": down faces %s [%s; data only, no new shader text] | yf %.4f: slopes facing down to %s get the wall "
                   "wetness (Walls %s); ceilings (y <= %.3f) stay dry",
                   HT_GW_DOWN_NAMES[g_down], why, HT_GW_DOWN_YF[g_down], HT_GW_DOWN_NAMES[g_down], walls_text(t, sizeof t),
                   HT_GW_DOWN_YF[g_down]);
}

static void log_sheen(const char* why) {
    HtGwSheen sh;
    ht_gw_sheen_fill(g_sheen, &sh);
    GW_LOGD(GW_NAME ": pool sheen %s [%s; data only, no new shader text] | sheen block 4304: k %.3f, spare %g %g %g | %g %g %g, row %.0f%s",
               HT_GW_SHEEN_NAMES[g_sheen], why, sh.k, sh.s[0], sh.s[1], sh.s[2], sh.c[0], sh.c[1], sh.c[2], sh.row,
               g_sheen == HT_GW_SHEEN_OFF ? " (Off: all 32 bytes 0)" : "");
}

static int plook_in(const char* v, const char* where, int* legacy) {
    const int i = ht_gw_plook_of(v, legacy);
    if (i >= 0 && *legacy)
        GW_LOGD(GW_NAME ": puddle look '%s' (%s) is 0.4.0's V2 Neutral, merged into V1 Mud in 0.4.1: V1 Mud", v, where);
    return i;
}

static const char* walls_text(char* buf, size_t n) {
    if (g_walls == HT_GW_WALLS_BYLOOK && is_auto())
        snprintf(buf, n, "Match Wetness (%s S%.2f)", kLooks[g_look], auto_S());
    else if (g_walls == HT_GW_WALLS_BYLOOK)
        snprintf(buf, n, "Match Wetness (%s)", kLooks[g_look]);
    else
        snprintf(buf, n, "%s", HT_GW_WALLS_NAMES[g_walls]);
    return buf;
}

static double wall_W(void) { return g_ramp.cur >= 0 ? g_ramp.s[g_ramp.cur].Ww : 0.0; }

static void log_walls(const char* why) {
    HtGwWall wd;
    const HtGwPreset* rp = preset();
    char t[40];
    wall_block(wall_W(), &wd);
    if (wd.look < 0.0f)
        GW_LOGD(GW_NAME ": walls Off [%s; data only, no new shader text]: the wall block's read part is 0, every pixel as "
                   "0.4.1 (the wall W keeps running: %.3f)",
                   why, wd.Wwall);
    else if (is_auto())
        GW_LOGD(GW_NAME ": walls %s [%s; data only, no new shader text] | kWall %.2f: darkening aW %.4f + bW %.4f phi, gloss "
                   "target %.2f, runs %.2f (%.2f x %.2f m), baked specular kBW %.3f | wall W %.3f = the film W (Auto W %.2f%s)",
                   walls_text(t, sizeof t), why, wd.kWall, wd.aW, wd.bW, wd.gWall, wd.kRun, wd.runW, wd.runL, wd.kBW, wd.Ww, auto_now().W,
                   is_fast() ? ", x10" : "");
    else
        GW_LOGD(GW_NAME ": walls %s [%s; data only, no new shader text] | kWall %.2f: darkening aW %.4f + bW %.4f phi, gloss "
                   "target %.2f, runs %.2f (%.2f x %.2f m), baked specular kBW %.3f | wall W %.3f (drains with %.*f s, the film %.*f s)",
                   walls_text(t, sizeof t), why, wd.kWall, wd.aW, wd.bW, wd.gWall, wd.kRun, wd.runW, wd.runL, wd.kBW, wd.Ww,
                   0, rp->tau_out * HT_GW_WALL_DRAIN, 0, rp->tau_out);
}

static int g_vn_set, g_vn_face; /* overrides set with the vertex normal / with the face normal only (no input, or anchors failed) */
static void log_slope(const char* why) {
    HtGwSlope sl;
    ht_gw_slope_fill(g_pslope, g_snormal, &sl);
    if (g_pslope == HT_GW_PSLOPE_6_14)
        GW_LOGD(GW_NAME ": puddle slope 6-14 deg, slope normal %s [%s; data only, no new shader text] | e0 e1 0: the gate is 0.5.3's "
                   "smoothstep(0.97, 0.995, up) (full puddles up to 5.7 deg, none from 14.1 deg)%s | vtx %.0f",
                   HT_GW_SNORMAL_NAMES[g_snormal], why, g_snormal == HT_GW_SNORMAL_FACE ? ", up = the face normal (0.5.3: the slope block 0)" :
                   ", up = the vertex normal's y where the text has one", sl.vtx);
    else
        GW_LOGD(GW_NAME ": puddle slope %s, slope normal %s [%s; data only, no new shader text] | the gate smoothstep(%.4f, %.4f, up): full "
                   "puddles up to %.0f deg, none from %.0f deg; up = %s | vtx %.0f",
                   HT_GW_PSLOPE_NAMES[g_pslope], HT_GW_SNORMAL_NAMES[g_snormal], why, sl.e0, sl.e1, HT_GW_PSLOPE_DEG[g_pslope][0],
                   HT_GW_PSLOPE_DEG[g_pslope][1], g_snormal == HT_GW_SNORMAL_FACE ? "the face normal (ddx / ddy)" :
                   "the vertex normal's y where the text has one, else the face normal", sl.vtx);
}

static unsigned view_flags(void) {
    unsigned f = 0;
    if (!g_gw_on) return 0u;
    switch (g_view) {
    case VIEW_DEBUG: f = g_dbg; break;
    case VIEW_BOTH: f = HT_GW_FLAG_WET | g_dbg; break;
    case VIEW_MASK: f = HT_GW_FLAG_WET | HT_GW_FLAG_DBG_MASK; break;
    case VIEW_SHELTER: f = HT_GW_FLAG_WET | HT_GW_FLAG_SHELTER; break;
    case VIEW_TINT: f = HT_GW_FLAG_WET | HT_GW_FLAG_TINT; break;
    case VIEW_GRID: f = HT_GW_FLAG_ON | HT_GW_FLAG_GRID | HT_GW_FLAG_LEAF_GRID; break;
    default: f = HT_GW_FLAG_WET; break;
    }
    if (g_normal_check) f |= HT_GW_FLAG_DBG_NORMAL;
    if (f && !g_leaves_on) f |= HT_GW_FLAG_LEAF_OFF;
    return f;
}


/* squared distance from p to the box (0 inside); same local axes as the shader's ht_gw_in_box */
static float box_dist2(const float* b, const float p[3]) {
    const float dx = p[0] - b[0], dy = p[1] - b[1], dz = p[2] - b[2];
    const float c = b[3], s = b[7];
    const float u = c * dx - s * dz, v = s * dx + c * dz;
    const float eu = fmaxf(fabsf(u) - b[4], 0.0f), ey = fmaxf(fabsf(dy) - b[5], 0.0f), ev = fmaxf(fabsf(v) - b[6], 0.0f);
    return eu * eu + ey * ey + ev * ev;
}

static int box_inside(const float* b, const float p[3]) {
    const float dx = p[0] - b[0], dy = p[1] - b[1], dz = p[2] - b[2];
    const float c = b[3], s = b[7];
    const float u = c * dx - s * dz, v = s * dx + c * dz;
    return fabsf(u) <= b[4] && fabsf(dy) <= b[5] && fabsf(v) <= b[6];
}

/* use_guard 1: a GUARDED box counts only while the player is in its map (area, block) - the game's rule */
static int guard_ok(int i, int use_guard, int have_block, uint32_t block) {
    const HtBoxMeta* m = &HT_BOX_META[i];
    if (!use_guard || !(m->flags & HT_BOX_FLAG_GUARDED)) return 1;
    if (!have_block || m->map >= HT_MAP_COUNT) return 0;
    return ((block >> 24) & 0xffu) == HT_MAP_GUARD[m->map][0] && ((block >> 16) & 0xffu) == HT_MAP_GUARD[m->map][1];
}

static int cand_cmp(const void* a, const void* b) {
    const Cand* x = (const Cand*)a;
    const Cand* y = (const Cand*)b;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}

static unsigned pick_boxes(const float at[3], int have_block, uint32_t block, unsigned* out_count) {
    const float r2 = g_range * g_range;
    unsigned n = 0, k, take, has_cut = 0, has_sub = 0;
    int i;
    for (i = 0; i < HT_BOX_COUNT; ++i) {
        float d2;
        if (!guard_ok(i, g_guard, have_block, block)) continue;
        d2 = box_dist2(HT_BOXES[i], at);
        if (d2 <= r2) {
            g_cand[n].d2 = d2;
            g_cand[n].idx = i;
            ++n;
        }
    }
    qsort(g_cand, n, sizeof(Cand), cand_cmp);
    take = n < HT_GW_MAX_BOXES ? n : HT_GW_MAX_BOXES;
    for (k = 0; k < take; ++k) {
        const unsigned f = HT_BOX_META[g_cand[k].idx].flags;
        if (f & HT_BOX_FLAG_CUT) has_cut = 1;
        if (f & HT_BOX_FLAG_SUBTRACT) has_sub = 1;
    }
    /* A CUT box without the SUBTRACT box would show dry where the game is wet: always send it with them. */
    if (has_cut && !has_sub && g_sub_index >= 0) {
        if (take < HT_GW_MAX_BOXES) ++take;
        g_cand[take - 1].idx = g_sub_index;
        g_cand[take - 1].d2 = box_dist2(HT_BOXES[g_sub_index], at);
    }
    for (k = 0; k < take; ++k) {
        const float* b = HT_BOXES[g_cand[k].idx];
        HtGwBox* o = &g_data.box[k];
        const int sub = (HT_BOX_META[g_cand[k].idx].flags & HT_BOX_FLAG_SUBTRACT) != 0;
        o->cx = b[0];
        o->cy = b[1];
        o->cz = b[2];
        o->cos_yaw = b[3];
        o->hx = sub ? -b[4] : b[4]; /* negative half x = subtractive (ht_gw_post, ht_gw_wet) */
        o->hy = b[5];
        o->hz = b[6];
        o->sin_yaw = b[7];
    }
    for (; k < HT_GW_MAX_BOXES; ++k) memset(&g_data.box[k], 0, sizeof(HtGwBox)); /* unused rows: zeros */
    *out_count = take;
    return n;
}

/* ---- shaders: patch the game's own source, per table row ---- */

static const char* const kFormName[HT_FORM_COUNT] = {"AMD", "NVIDIA", "Intel"};
/* the form of a lift hash ht_forms.h lists (HT_FORM_*; *row = its recipe row), -1 when it is not there */
static int form_of_lift(const char* h, int* row) {
    int i, f;
    for (i = 0; i < HT_FORM_LIFT_ROWS; ++i)
        for (f = 0; f < HT_FORM_COUNT; ++f)
            if (!strcmp(HT_FORM_LIFTS[i][f], h)) {
                if (row) *row = i;
                return f;
            }
    return -1;
}
/* 1: a and b are one recipe's lifts (the same variant, in two forms or the same one) */
static int same_recipe(const char* a, const char* b) {
    int ra = -1, rb = -2;
    return form_of_lift(a, &ra) >= 0 && form_of_lift(b, &rb) >= 0 && ra == rb;
}
/* 1: pat occurs in the n bytes at s */
static int text_has(const char* s, size_t n, const char* pat) {
    const size_t m = strlen(pat);
    size_t i;
    for (i = 0; m && i + m <= n; ++i)
        if (s[i] == pat[0] && !memcmp(s + i, pat, m)) return 1;
    return 0;
}
/* the print form of a text bbhost gave (HT_FORM_*) */
static int form_of_text(const char* s, size_t n) {
    if (!text_has(s, n, "params.cb_bias_dw")) return HT_FORM_AMD;
    return text_has(s, n, "RoundingModeRTZ") || text_has(s, n, "spv_to_half") || text_has(s, n, "float16_t") ? HT_FORM_INTEL : HT_FORM_NV;
}

static void slots_init(void) {
    int i, last_plain = -1;
    g_slots = 0;
    for (i = 0; i < HT_GW_ENTRIES && g_slots < GW_MAX_SLOTS; ++i) {
        Slot* s = &g_slot[g_slots];
        const HtGwEntry* e = &HT_GW_TABLE[i];
        memset(s, 0, sizeof(*s));
        snprintf(s->name, sizeof(s->name), "%s", e->name);
        s->entry = i;
        s->state = -1;
        s->next = 1u;
        s->interval = GW_BACKOFF_FIRST;
        s->form = e->lift ? form_of_lift(e->lift16, NULL) : -1;
        if (!e->lift) {
            last_plain = g_slots;
            s->base = -1;
        } else {
            /* the table lists a name's ~lift rows right after its plain row */
            s->base = last_plain;
            if (last_plain < 0 || strncmp(e->name, g_slot[last_plain].name, strlen(g_slot[last_plain].name)) != 0) continue;
        }
        ++g_slots;
    }
    for (i = 0; g_leaf_fi && i < HT_GW_LEAF_ENTRIES && g_slots < GW_MAX_SLOTS; ++i) {
        Slot* s = &g_slot[g_slots];
        const HtGwLeafEntry* e = &HT_GW_LEAF_TABLE[i];
        memset(s, 0, sizeof(*s));
        snprintf(s->name, sizeof(s->name), "%s", e->name);
        s->entry = HT_GW_ENTRIES + i;
        s->state = -1;
        s->next = 1u;
        s->interval = GW_BACKOFF_FIRST;
        s->form = e->lift ? form_of_lift(e->lift16, NULL) : -1;
        if (!e->lift) {
            last_plain = g_slots;
            s->base = -1;
        } else {
            s->base = last_plain;
            if (last_plain < 0 || strncmp(e->name, g_slot[last_plain].name, strlen(g_slot[last_plain].name)) != 0) continue;
        }
        ++g_slots;
    }
}

static int slot_is_leaf(const Slot* s) { return s->entry >= HT_GW_ENTRIES; }
static const HtGwLeafEntry* slot_leaf(const Slot* s) { return &HT_GW_LEAF_TABLE[s->entry - HT_GW_ENTRIES]; }
static const char* slot_lift16(const Slot* s) { return slot_is_leaf(s) ? slot_leaf(s)->lift16 : HT_GW_TABLE[s->entry].lift16; }

static int lift_hash_of(const char* s, size_t n, char out[17]) {
    static const char kTag[] = "\n// lift ";
    const size_t tl = sizeof(kTag) - 1;
    size_t i, j;
    for (i = 0; i + tl + 16 <= n && i < 512; ++i) {
        if (memcmp(s + i, kTag, tl) != 0) continue;
        for (j = 0; j < 16; ++j) {
            const char c = s[i + tl + j];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
            out[j] = c;
        }
        out[16] = 0;
        return 1;
    }
    return 0;
}

static void say_off(void) {
    g_shaders_off = 1;
    g_api->log(GW_NAME ": shader overrides do not apply (Shaders not HLSL, or overrides off): no wet look, no debug colours");
}

static void backoff(Slot* sl, uint32_t cap) {
    ++sl->tries;
    sl->next = g_frame + sl->interval;
    sl->interval = sl->interval * 2u > cap ? cap : sl->interval * 2u;
}

static void forms_settle(Slot* sl, const char* src, size_t n) {
    const int f = form_of_text(src, n);
    int i, k = 0;
    for (i = 0; i < g_slots; ++i) {
        Slot* t = &g_slot[i];
        if (t->base != (int)(sl - g_slot) || t->form < 0 || t->form == f || t->status != SLOT_WAITING) continue;
        t->status = SLOT_STOPPED;
        ++k;
    }
    if (k)
        GW_LOGD(GW_NAME ": %s: text in the %s print form; its %d ~lift row%s of the other forms stopped (never met on this device)",
                sl->name, kFormName[f], k, k == 1 ? "" : "s");
}

static void slot_leaf_try(Slot* sl, ULONGLONG now);
static void slot_try(Slot* sl, ULONGLONG now) {
    const HtGwEntry* e = slot_is_leaf(sl) ? &HT_GW_TABLE[0] : &HT_GW_TABLE[sl->entry];
    const char* src = NULL;
    size_t n = 0;
    char why[256], h[17], vt[96];
    char* text;
    int r, wet_ok = 0, vn_ok = 0;
    const char* vn = sl->entry >= 0 && sl->entry < HT_GW_VNORM_ROWS && !strcmp(HT_GW_VNORM[sl->entry].name, e->name) ?
                     HT_GW_VNORM[sl->entry].attr : NULL;
    if (slot_is_leaf(sl)) {
        slot_leaf_try(sl, now);
        return;
    }
    r = g_api->shader_source(sl->name, &src, &n);
    if (r == 2) {
        say_off();
        return;
    }
    if (r != 0 || !src) { /* 1: not met yet this run - ask again later */
        if (e->lift && g_stop_s > 0.0 && sl->since_ms && (double)(now - sl->since_ms) >= g_stop_s * 1000.0) {
            sl->status = SLOT_STOPPED;
            GW_LOGD(GW_NAME ": %s: variant not met within %.0f s after its shader (%u tries); no more tries "
                       "(a lift hash of the dump machine may not exist on this one; the plain override covers the variants "
                       "that share its interface)",
                       sl->name, g_stop_s, sl->tries + 1u);
            return;
        }
        backoff(sl, e->lift ? GW_BACKOFF_LIFT : GW_BACKOFF_PLAIN);
        return;
    }
    sl->met = 1;
    if (!e->lift) {
        /* a plain name gives the first variant met: say which, and wake its ~lift rows */
        int i;
        if (lift_hash_of(src, n, h)) {
            int known = !strcmp(h, e->lift16) || same_recipe(h, e->lift16);
            for (i = 0; i < g_slots && !known; ++i)
                if (g_slot[i].base == (int)(sl - g_slot) && !strcmp(slot_lift16(&g_slot[i]), h)) known = 1;
            if (!known)
                GW_LOGD(GW_NAME ": %s first met as lift %s, not in the table (the plain override is made from it)", sl->name, h);
        }
        for (i = 0; i < g_slots; ++i)
            if (g_slot[i].base == (int)(sl - g_slot) && !g_slot[i].since_ms) {
                g_slot[i].since_ms = now ? now : 1;
                g_slot[i].next = g_frame; /* try at once */
            }
        forms_settle(sl, src, n);
    }
    why[0] = 0;
    text = ht_gw_patch_wet(src, n, e->attr, e->cb, e->header, e->family, vn, &wet_ok, &vn_ok, why, sizeof(why));
    if (!text) {
        sl->status = SLOT_REFUSED;
        g_api->log(GW_NAME ": %s: source %u bytes, patch " GW_PATCH_ID " (%s %s) NOT applied (%s); it keeps the game's shader",
                   sl->name, (unsigned)n, e->attr, e->cb, why);
        return;
    }
    if (!wet_ok)
        g_api->log(GW_NAME ": %s: wet layer " HT_GW_WET_ID " NOT applied (%s): this shader gets the debug-only text, no wet look",
                   sl->name, why);
    sl->wet = wet_ok;
    sl->vn = wet_ok ? vn_ok : 0;
    if (!wet_ok)
        snprintf(vt, sizeof vt, "%s", "");
    else if (vn_ok == 1)
        snprintf(vt, sizeof vt, ", vertex normal %s", vn);
    else if (!vn)
        snprintf(vt, sizeof vt, ", face normal only (no vertex normal input)");
    else
        snprintf(vt, sizeof vt, ", face normal only (vertex normal %s: %s)", vn, ht_gw_vn_reason(vn_ok));
    if (g_m35_on && wet_ok && !ht35_patch(&text, 0))
        g_api->log(GW_NAME ": m35 weather geometry unavailable for %s", sl->name);
    if (wet_ok) wb_text(&text, sl->name);
    r = g_api->shader_override(GW_NAME, sl->name, text);
    if (r != 0 || g_log_detail) g_api->log(GW_NAME ": %s: source %u bytes, patched to %u bytes (" GW_PATCH_ID "%s, %s %s, family %s%s), shader_override -> %d",
               sl->name, (unsigned)n, (unsigned)strlen(text), wet_ok ? "" : " without the wet layer", e->attr, e->cb,
               HT_GW_FAMILY_NAMES[e->family % HT_GW_FAMILY_COUNT], vt, r);
    free(text);
    sl->status = r == 0 ? SLOT_SET : SLOT_REFUSED;
    if (sl->status == SLOT_SET && wet_ok) {
        if (sl->vn == 1) ++g_vn_set; else ++g_vn_face;
    }
}

static void slot_leaf_try(Slot* sl, ULONGLONG now) {
    const HtGwLeafEntry* e = slot_leaf(sl);
    const char* src = NULL;
    size_t n = 0;
    char why[256], h[17];
    char* text;
    int r, i;
    r = g_api->shader_source(sl->name, &src, &n);
    if (r == 2) {
        say_off();
        return;
    }
    if (r != 0 || !src) {
        if (e->lift && g_stop_s > 0.0 && sl->since_ms && (double)(now - sl->since_ms) >= g_stop_s * 1000.0) {
            sl->status = SLOT_STOPPED;
            GW_LOGD(GW_NAME ": %s: variant not met within %.0f s after its shader (%u tries); no more tries", sl->name, g_stop_s,
                       sl->tries + 1u);
            return;
        }
        backoff(sl, e->lift ? GW_BACKOFF_LIFT : GW_BACKOFF_PLAIN);
        return;
    }
    sl->met = 1;
    if (!e->lift) {
        if (lift_hash_of(src, n, h)) {
            int known = !strcmp(h, e->lift16) || same_recipe(h, e->lift16);
            for (i = 0; i < g_slots && !known; ++i)
                if (g_slot[i].base == (int)(sl - g_slot) && !strcmp(slot_lift16(&g_slot[i]), h)) known = 1;
            if (!known)
                GW_LOGD(GW_NAME ": %s first met as lift %s, not in the table (the plain override is made from it)", sl->name, h);
        }
        for (i = 0; i < g_slots; ++i)
            if (g_slot[i].base == (int)(sl - g_slot) && !g_slot[i].since_ms) {
                g_slot[i].since_ms = now ? now : 1;
                g_slot[i].next = g_frame;
            }
        forms_settle(sl, src, n);
    }
    why[0] = 0;
    text = ht_gw_patch_leaf(src, n, e->attr, e->cb, e->header, why, sizeof(why));
    if (!text) {
        sl->status = SLOT_REFUSED;
        g_api->log(GW_NAME ": %s: source %u bytes, patch " HT_GW_PATCH2_ID "+" HT_GW_LEAF_ID " (%s %s) NOT applied (%s); it keeps the "
                   "game's shader", sl->name, (unsigned)n, e->attr, e->cb, why);
        return;
    }
    sl->wet = 1;
    sl->vn = 0;
    wb_text(&text, sl->name);
    r = g_api->shader_override(GW_NAME, sl->name, text);
    if (r != 0 || g_log_detail) g_api->log(GW_NAME ": %s: LEAF: world position from frame_info (inv_view_proj at 4480); source %u bytes, patched to %u bytes ("
               HT_GW_PATCH2_ID " leaf mode, no cb read +" HT_GW_LEAF_ID ", %s, family Leaf), shader_override -> %d", sl->name, (unsigned)n,
               (unsigned)strlen(text), e->attr, r);
    free(text);
    sl->status = r == 0 ? SLOT_SET : SLOT_REFUSED;
}

static void coverage_line(void) {
    int c[7] = {0, 0, 0, 0, 0, 0, 0}, i, changed = 0;
    for (i = 0; i < g_slots; ++i) {
        const Slot* s = &g_slot[i];
        if (s->status == SLOT_WAITING) ++c[0];
        else if (s->status == SLOT_REFUSED) ++c[2];
        else if (s->status == SLOT_STOPPED) ++c[3];
        else if (s->state == BB_SHADER_TAKEN) ++c[1];
        else if (s->state == BB_SHADER_REFUSED || s->state == BB_SHADER_SHADOWED || s->state == BB_SHADER_OFF) ++c[4];
        else ++c[5];
        if (s->status == SLOT_SET && !s->wet) ++c[6];
    }
    for (i = 0; i < 7; ++i)
        if (c[i] != g_cov_last[i]) changed = 1;
    if (!changed) return;
    memcpy(g_cov_last, c, sizeof(c));
    GW_LOGD(GW_NAME ": overrides of %d names: %d taken, %d set and waiting, %d refused/shadowed/off by the host, "
               "%d not patched (anchors or host refusal), %d shader not met yet, %d variants stopped | %d set without the wet layer",
               g_slots, c[1], c[5], c[4], c[2], c[0], c[3], c[6]);
}

static void shaders_poll(void) {
    static const char* const kSt[] = {"NONE", "WAITING", "TAKEN", "REFUSED", "SHADOWED", "OFF"};
    const ULONGLONG now = GetTickCount64();
    int i;
    if (g_shaders_off) return;
    for (i = 0; i < g_slots; ++i) {
        Slot* s = &g_slot[i];
        if (s->status != SLOT_WAITING) continue;
        if (s->base >= 0 && !g_slot[s->base].met) continue; /* ~lift row: dormant until its plain name is met */
        if ((int32_t)(g_frame - s->next) < 0) continue;
        slot_try(s, now);
        if (g_shaders_off) return;
    }
    if (g_frame % GW_STATE_FRAMES == 1u) {
        for (i = 0; i < g_slots; ++i) {
            Slot* s = &g_slot[i];
            char why[256];
            int st;
            if (s->status != SLOT_SET) continue;
            why[0] = 0;
            st = g_api->shader_state(GW_NAME, s->name, why, sizeof(why));
            if (st != s->state) {
                if (g_log_detail || st >= BB_SHADER_REFUSED) g_api->log(GW_NAME ": %s: override state %s%s%s", s->name, st >= 0 && st <= 5 ? kSt[st] : "?",
                           why[0] ? ": " : "", why);
                s->state = st;
            }
        }
        coverage_line();
    }
}

/* ---- rain signal ---- */

static int flag_cb(uint32_t id, int* value, void* user) {
    (void)user;
    return g_api->event_flag_get(id, value);
}

static int stone_cb(void* user) {
    (void)user;
    if (!HOST_HAS(g_api, sp_effect_has) || !g_api->sp_effect_has) return 0;
    return g_api->sp_effect_has(NULL, HT_GW_SPEFFECT_STONE) ? 1 : 0;
}

static int sp_cb(int32_t id, void* user) {
    (void)user;
    return g_api->sp_effect_has(NULL, id) ? 1 : 0;
}

static void gate_log(const HtGwRain* r) {
    char t[400];
    if (!g_gate.event) return;
    ht_gw_gate_text(&g_gate, r, t, (int)sizeof t);
    GW_LOGD(GW_NAME ": item gate: %s", t);
}

static void rain_poll(int have_block, uint32_t block, double dt) {
    HtGwRain r;
    char diff[256], terms[256];
    ht_gw_rain_eval(&r, have_block, block, flag_cb, stone_cb, NULL);
    ht_gw_gate_apply(&g_gate, &r, dt, flag_cb, sp_cb, NULL);
    g_m36.rain_on = g_rain_on;
    ht_gw_m36_gate_apply(&g_m36, &r, flag_cb, NULL);
    gate_log(&r);
    ht_gw_rain_terms(&r, terms, (int)sizeof(terms));
    if (!g_rain_valid) {
        GW_LOGD(GW_NAME ": rain %s at %s (block %s0x%08x): first read | %s", r.rain ? "ON" : "OFF",
                   have_block ? ht_gw_slot_name(ht_gw_slot_of(block)) : "no player", have_block ? "" : "none ", r.block, terms);
    } else {
        ht_gw_rain_diff(&g_rain, &r, diff, (int)sizeof(diff));
        if (diff[0] || r.rain != g_rain.rain)
            GW_LOGD(GW_NAME ": rain %s at %s (block %s0x%08x): %s | %s",
                       r.rain != g_rain.rain ? (r.rain ? "ON" : "OFF") : (r.rain ? "stays ON" : "stays OFF"),
                       have_block ? ht_gw_slot_name(ht_gw_slot_of(block)) : "no player", have_block ? "" : "none ", r.block,
                       diff[0] ? diff : "-", terms);
    }
    g_rain = r;
    g_rain_valid = 1;
}

/* ---- ramp ---- */

static void enter_slot(int slot, const char* why) {
    double W0, P0, Ww0, away, S0;
    HtGwAutoState a0;
    const HtGwPreset* pp = preset();
    char lt[64];
    if (slot == g_ramp.cur) return;
    W0 = g_ramp.s[slot].W;
    P0 = g_ramp.s[slot].P;
    Ww0 = g_ramp.s[slot].Ww;
    S0 = g_soak.seen[slot] ? g_soak.S[slot] : 0.0;
    memset(&a0, 0, sizeof a0);
    if (g_auto.seen[slot]) a0 = g_auto.s[slot];
    {
        const int first = !g_ramp.s[slot].seen;
        HtGwAutoState a1;
        away = ht_gw_ramp_enter(&g_ramp, slot, pp);
        ht_gw_soak_enter(&g_soak, slot, soak_rate());
        ht_gw_auto_enter(&g_auto, slot, auto_rate(), auto_c0(), auto_cmax());
        if (is_auto()) auto_hold(0.0);
        auto_update();
        a1 = auto_now();
        GW_LOGD(GW_NAME ": area %s (%s): %s, W %.3f -> %.3f, P %.3f -> %.3f, wall W %.3f -> %.3f, soak S %.2f -> %.2f, auto W %.3f -> %.3f "
                   "c %.2f %% -> %.2f %% S %.2f -> %.2f (in-world clock %.1f s)",
                   ht_gw_slot_name(slot), why, first ? "first visit, starts dry" : "back after", W0, g_ramp.s[slot].W, P0,
                   g_ramp.s[slot].P, Ww0, g_ramp.s[slot].Ww, S0, soak_now(), a0.W, a1.W, 100.0 * a0.c, 100.0 * a1.c, a0.S, a1.S, g_ramp.t);
        if (!first && g_mm_on)
            GW_LOGD(GW_NAME ": area %s: kept running while away (map meters, HT weather %s; Wetness %s)", ht_gw_slot_name(slot),
                       g_mm_ht ? "rain" : "dry", look_text(lt, sizeof lt));
        else if (!first)
            GW_LOGD(GW_NAME ": area %s: %.1f s away in the world dried in closed form (Wetness %s)", ht_gw_slot_name(slot), away,
                       look_text(lt, sizeof lt));
    }
}

static int stage_index(const char* t) {
    static const char* const kSt[7] = {"dry", "dry..LOW", "LOW..MID", "MID..HIGH", "HIGH", "drying", "drying, puddles gone"};
    int i;
    for (i = 0; i < 7; ++i)
        if (!strcmp(t, kSt[i])) return i;
    return -1;
}
static void meter_log(void) {
    int q;
    char lt[64];
    const double r = auto_rate();
    if (!is_auto() || g_auto.cur < 0) return;
    q = stage_index(auto_stage());
    if (q == g_meter_stage && g_auto.cur == g_meter_stage_slot) return;
    g_meter_stage = q;
    g_meter_stage_slot = g_auto.cur;
    GW_LOGD(GW_NAME ": meter %s: Wetness %s, rain %d | P %.0f T %.4f (rates x%.0f: film full at %.0f s, our puddles from %.1f %% then "
               "to %.1f %% of a flat floor at %.0f s, MID at %.0f s, HIGH at %.0f s of rain; dry: puddles and look 0 in %.0f s, the film in "
               "%.0f s)",
               ht_gw_slot_name(g_auto.cur), look_text(lt, sizeof lt), g_rain.rain, auto_now().c > 0.0 ? 1.0 : 0.0, auto_A(), r,
               HT_GW_AUTO_WET_S / r, 100.0 * auto_c0(), 100.0 * auto_cmax(), (HT_GW_AUTO_WET_S + HT_GW_AUTO_GROW_S) / r,
               (HT_GW_AUTO_WET_S + HT_GW_AUTO_STEP_S) / r, (HT_GW_AUTO_WET_S + 2.0 * HT_GW_AUTO_STEP_S) / r, HT_GW_AUTO_PUDDLE_DRY_S / r,
               HT_GW_AUTO_FILM_DRY_S / r);
}

static void on_world_load(uint32_t block, void* user) {
    (void)user;
    if (!g_on) return;
    if (g_warp_on) ht_gw_warp_load(&g_warp, g_ramp.cur);
    enter_slot(ht_gw_slot_of(block), "world load");
    g_rs_reassert = 1;
    g_rs_why = "world load";
    g_rs_s_on = 0.0;
    g_rs_hint = 0;
    g_poll_force = 1;
    ht_gw_gate_open(&g_gate, "world load");
    if (g_gate.event) GW_LOGD(GW_NAME ": item gate: open again (world load)");
    sh_load_for(block, "world load");
    ib_read("world load");
    wb_read("world load");
}

static void warp_poll(int rp, const float pos[3], double dt) {
    double jump = 0.0;
    if (!g_warp_on || !ht_gw_warp_step(&g_warp, g_warp_gap, dt, rp == 0, pos, g_ramp.cur, &jump)) return;
    g_warp.jto = g_ramp.cur;
    ht_gw_seam_dry_ramp(&g_ramp);
    ht_gw_seam_dry_soak(&g_soak);
    ht_gw_seam_dry_auto(&g_auto);
    auto_update();
    GW_LOGD(GW_NAME ": warp (jump %.1f m, from %s to %s): all map meters reset to dry", jump,
               g_warp.jfrom >= 0 ? ht_gw_slot_name(g_warp.jfrom) : "-", g_ramp.cur >= 0 ? ht_gw_slot_name(g_ramp.cur) : "-");
    if (g_warp.jgap)
        GW_LOGD(GW_NAME ": warp: found by the position gap (%.1f s without a position; no world load armed it)", g_warp.last_gap);
}


static void set_rain(int on, const char* why) {
    on = on != 0;
    if (on == g_rain_on) return;
    g_rain_on = on;
    g_rs_reassert = 1;
    g_rs_why = why;
    g_rs_s_on = 0.0;
    g_rs_hint = 0;
    GW_LOGD(GW_NAME ": HT rain switch: row Rain %s (%s): flag %u %s at the next frame", on ? "On" : "Off", why, GW_RS_FLAG,
               on ? "back to 0" : "to 1 (heartbeat 70009968 kept 1)");
}

static void rain_switch_step(void) {
    int want, v = 0, rc;
    if (!g_on && !g_rs_release) return;
    want = g_on && !g_rain_on;
    if (!HOST_HAS(g_api, event_flag_get) || !g_api->event_flag_get) {
        if (g_rs_state != RS_NOGET) g_api->log(GW_NAME ": HT rain switch: the host has no event_flag_get; the row Rain does nothing");
        g_rs_state = RS_NOGET;
        g_rs_release = 0;
        return;
    }
    rc = g_api->event_flag_get(GW_RS_FLAG, &v);
    if (rc != 0) {
        if (g_rs_state != RS_WAIT)
            GW_LOGD(GW_NAME ": HT rain switch: flag %u not there yet (event_flag_get -> %d: the title or a load); asked again every frame",
                       GW_RS_FLAG, rc);
        g_rs_state = RS_WAIT;
        g_rs_flag = -1;
        if (!g_on) g_rs_release = 0; /* no save in the world: nothing to put back */
        return;
    }
    v = v != 0;
    if (v != want) {
        if (!HOST_HAS(g_api, event_flag_set) || !g_api->event_flag_set) {
            if (g_rs_state != RS_NOSET)
                g_api->log(GW_NAME ": HT rain switch: the host has no event_flag_set; Rain %s not applied (flag %u stays %d)",
                           g_rain_on ? "On" : "Off", GW_RS_FLAG, v);
            g_rs_state = RS_NOSET;
            g_rs_flag = v;
            g_rs_release = 0;
            return;
        }
        rc = g_api->event_flag_set(GW_RS_FLAG, want);
        if (rc != 0) {
            if (g_rs_state != RS_REFUSED)
                g_api->log(GW_NAME ": HT rain switch: event_flag_set(%u, %d) -> %d; tried again every frame", GW_RS_FLAG, want, rc);
            g_rs_state = RS_REFUSED;
            g_rs_flag = v;
            return;
        }
        ++g_rs_writes;
        if (!g_on) {
            GW_LOGD(GW_NAME ": HT rain switch: plugin switched off - flag %u 1 -> 0 (HT rain back as its data has it)", GW_RS_FLAG);
        } else if (g_rs_reassert) {
            GW_LOGD(GW_NAME ": HT rain switch: %s - flag %u %d -> %d (%s)", want ? "Off" : "On", GW_RS_FLAG, v, want, g_rs_why);
        } else {
            ++g_rs_backs;
            if (g_rs_backs <= 5u || g_rs_backs % 100u == 0u)
                GW_LOGD(GW_NAME ": HT rain switch: flag %u was %d, written back to %d (%u times with no change of ours: HT's watchdog "
                           "after the heartbeat %u stopped, a save or another tool)", GW_RS_FLAG, v, want, g_rs_backs, GW_RS_HEART);
        }
        v = want;
    } else if (g_rs_reassert && want) {
        GW_LOGD(GW_NAME ": HT rain switch: Off kept - flag %u already 1 (%s)", GW_RS_FLAG, g_rs_why);
    }
    g_rs_flag = v;
    if (want) {
        int h = 1;
        if (g_api->event_flag_get(GW_RS_HEART, &h) == 0 && !h && HOST_HAS(g_api, event_flag_set) && g_api->event_flag_set &&
            g_api->event_flag_set(GW_RS_HEART, 1) == 0 && ++g_rs_heart == 1u)
            GW_LOGD(GW_NAME ": HT rain switch: heartbeat %u set (HT's watchdog clears it every 3 s; set again at once while Rain is "
                       "Off)", GW_RS_HEART);
    }
    g_rs_state = RS_OK;
    g_rs_reassert = 0;
    if (!g_on) g_rs_release = 0;
}

static void rain_switch_hint(int runs, double dt) {
    if (g_rain_on || g_rs_flag != 1 || !g_rain_valid || g_rain.map < 0 || g_rain.map >= HT_GW_RAIN_MAPS || g_rain.s != 1) {
        g_rs_s_on = 0.0;
        return;
    }
    g_rs_s_on += runs ? dt : 0.0;
    if (g_rs_s_on >= GW_RS_HINT_S - 1.0e-9 && !g_rs_hint) {
        g_rs_hint = 1;
        g_api->log(GW_NAME ": HT rain switch: flag %u is 1 but S %u of %s is still 1 after %.1f s in the world: the HT data in use "
                   "may not have the switch (HT 1.2 data / the H12 kit); its rain goes on", GW_RS_FLAG, HT_GW_RAIN_MAP[g_rain.map].s,
                   ht_gw_slot_name(g_rain.map), g_rs_s_on);
    }
}

/* ---- status page ---- */

static void status_init(void) {
    static const BbOption rows[GW_STATUS_ROWS] = {
        {BB_OPT_INFO, "state", "Rain here", "Rain, film W, puddles P.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "area", "Area / wetness", "Area slot and Wetness.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "signal", "Signal", "What says it rains.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "puddle", "Puddles", "Look, T, pool, dark.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "walls", "Walls", "Walls row, wall W.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "pool", "Film / pool", "Film dark, gloss, sheen.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "extra", "Sheen / rip / down", "Area, ripples, down faces", "-", 0, 0, NULL},
        {BB_OPT_INFO, "slope", "Slope", "Puddle slope, its normal.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "warp", "Warp reset", "A warp: all maps dry.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "rain", "Rain switch", "HT flag 70009960.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "keys", "Keys", "The six keys.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "prep", "Wet look", "Shaders ready / all.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "wbox", "Wet boxes", "In file, sent, left out.", "-", 0, 0, NULL},
    };
    if (!HOST_HAS(g_api, panel_rows) || !g_api->panel_rows) return;
    g_status_rows = g_api->panel_rows(GW_NAME, GW_STATUS_PAGE, rows, g_wb_row ? GW_STATUS_ROWS : GW_STATUS_ROWS - 1) == 0;
    if (!g_status_rows) g_api->log(GW_NAME ": panel_rows for the Status page refused; the menu shows no status");
}

static const char* film_tag(void) {
    static const char* const kTag[HT_GW_FILMS] = {"", " g0.75", " g0.65", " g0.55", " g0.45"};
    return kTag[g_film >= 0 && g_film < HT_GW_FILMS ? g_film : 0];
}

static void status_update(void) {
    static const char* const kKey[GW_STATUS_ROWS] = {"state", "area", "signal", "puddle", "walls", "pool", "extra", "slope", "warp", "rain",
                                                     "keys", "prep", "wbox"};
    char v[GW_STATUS_ROWS][64];
    const HtGwRampSlot* s = g_ramp.cur >= 0 ? &g_ramp.s[g_ramp.cur] : NULL;
    int i;
    if (!g_status_rows || !HOST_HAS(g_api, panel_value) || !g_api->panel_value) return;
    if (is_auto()) {
        const HtGwAutoState st = auto_now();
        snprintf(v[0], sizeof v[0], "%s W %.2f c %.1f%% S %.2f%s", g_rain.rain ? "yes" : "no", st.W, 100.0 * st.c, st.S, is_fast() ? " x10" : "");
    }
    else
        snprintf(v[0], sizeof v[0], "%s W %.2f P %.2f", g_rain.rain ? "yes" : "no", s ? s->W : 0.0, s ? s->P : 0.0);
    if (is_auto())
        snprintf(v[1], sizeof v[1], "%s %s %s%s", g_ramp.cur >= 0 ? ht_gw_slot_name(g_ramp.cur) : "-", kLooks[g_look], auto_stage(),
                 is_fast() ? " x10" : "");
    else
        snprintf(v[1], sizeof v[1], "%s %s", g_ramp.cur >= 0 ? ht_gw_slot_name(g_ramp.cur) : "-", kLooks[g_look]);
    if (g_rain.ht && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS)
        snprintf(v[2], sizeof v[2], "HT flag %u", g_rain.s == 1 ? HT_GW_RAIN_MAP[g_rain.map].s : HT_GW_RAIN_MAP[g_rain.map].x);
    else if (g_rain.gate == 0 && g_rain.ht_raw && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS)
        snprintf(v[2], sizeof v[2], "none: item away (HT flag %u kept)",
                 g_rain.s == 1 ? HT_GW_RAIN_MAP[g_rain.map].s : HT_GW_RAIN_MAP[g_rain.map].x);
    else if (g_rain.m36)
        snprintf(v[2], sizeof v[2], "hamlet storm");
    else if (g_rain.map == HT_GW_SLOT_M36 && g_rain.m36_storm == 1 && g_rain.m36_src != HT_GW_TERM_NONE)
        snprintf(v[2], sizeof v[2], "%s", g_rain.rain_ok != 1 ? "none: m36: Rain Off" : "none: m36: item away");
    else if (g_rain.m32_x_stop)
        snprintf(v[2], sizeof v[2], "none: m32 indoor (HT flag %u)", HT_GW_RAIN_MAP[g_rain.map].x);
    else if (g_rain.test)
        snprintf(v[2], sizeof v[2], "test stone");
    else
        snprintf(v[2], sizeof v[2], "none");
    if (ht_gw_plook_is_clear(g_plook))
        snprintf(v[3], sizeof v[3], "V4 T%.2f %s k%.2f%s", puddle_T(), HT_GW_POOL_NAMES[g_pool],
                 HT_GW_PLOOK_CLEAR_K[g_plook], film_tag());
    else
        snprintf(v[3], sizeof v[3], "%.2s T%.2f %s%s%s%s", HT_GW_PLOOK_NAMES[g_plook], puddle_T(),
                 g_plook == HT_GW_PLOOK_V0 ? "Now" : HT_GW_POOL_NAMES[g_pool], g_plook == HT_GW_PLOOK_V0 ? "" : " d",
                 g_plook == HT_GW_PLOOK_V0 ? "" : g_dark == HT_GW_DARK_VANILLA ? "0.52" : HT_GW_DARK_NAMES[g_dark], film_tag());
    snprintf(v[4], sizeof v[4], "%s%s%s Ww %.2f", HT_GW_WALLS_NAMES[g_walls], g_walls == HT_GW_WALLS_BYLOOK ? " " : "",
             g_walls == HT_GW_WALLS_BYLOOK ? kLooks[g_look] : "", s ? s->Ww : 0.0);
    {
        HtGwPuddle pd;
        float T, gW;
        puddle_data(&pd, &T, &gW);
        snprintf(v[5], sizeof v[5], "%s g%.2f %s%s%s", HT_GW_FDARK_NAMES[g_fdark], pd.gPool, HT_GW_SHEEN_NAMES[g_sheen],
                 g_fshine ? ", shine " : "", g_fshine ? HT_GW_FSHINE_NAMES[g_fshine] : "");
    }
    snprintf(v[6], sizeof v[6], "%s, rip %s, down %s", HT_GW_AREA_NAMES[g_area], HT_GW_RIPPLES_NAMES[g_ripples], HT_GW_DOWN_NAMES[g_down]);
    snprintf(v[7], sizeof v[7], "%s %s, vtx %d/%d", HT_GW_PSLOPE_NAMES[g_pslope], HT_GW_SNORMAL_NAMES[g_snormal], g_vn_set,
             g_vn_set + g_vn_face);
    if (!g_warp_on)
        snprintf(v[8], sizeof v[8], "Off");
    else if (!g_warp.count)
        snprintf(v[8], sizeof v[8], "On, none yet%s", g_warp_gap ? "" : ", no gap");
    else
        snprintf(v[8], sizeof v[8], "On, %d: %.0f m %s>%s%s%s", g_warp.count, g_warp.jump,
                 g_warp.jfrom >= 0 ? ht_gw_slot_name(g_warp.jfrom) : "-", g_warp.jto >= 0 ? ht_gw_slot_name(g_warp.jto) : "-",
                 g_warp.jgap ? " gap" : "", g_warp_gap ? "" : ", no gap");
    if (g_rain_on && g_rs_state == RS_OK)
        snprintf(v[9], sizeof v[9], "On");
    else if (g_rain_on)
        snprintf(v[9], sizeof v[9], "On%s", g_rs_state == RS_WAIT ? " (no save yet)" : g_rs_state == RS_NONE ? "" : " (flag not read)");
    else if (g_rs_state == RS_WAIT)
        snprintf(v[9], sizeof v[9], "Off: waiting for the save");
    else if (g_rs_state == RS_NOSET || g_rs_state == RS_NOGET)
        snprintf(v[9], sizeof v[9], "Off: host cannot write");
    else if (g_rs_state == RS_REFUSED)
        snprintf(v[9], sizeof v[9], "Off: write refused, retrying");
    else if (g_rs_hint)
        snprintf(v[9], sizeof v[9], "Off: HT data has no switch?");
    else
        snprintf(v[9], sizeof v[9], "Off (%u=%d)", GW_RS_FLAG, g_rs_flag);
    snprintf(v[10], sizeof v[10], "%s", g_keys_on ? "F6 View, F7 Rain, F8 Ground; Shift+F6..F8" : "Off (row Keys)");
    {
        int d, t;
        prep_counts(&d, &t);
        if (t == 0) snprintf(v[11], sizeof v[11], "no shader met yet");
        else if (d < t) snprintf(v[11], sizeof v[11], "preparing %d / %d", d, t);
        else snprintf(v[11], sizeof v[11], "ready %d / %d%s", d, t, g_leaf_fi ? "" : ", no Leaves");
    }
    wb_status(v[12], sizeof v[12]);
    for (i = 0; i < (g_wb_row ? GW_STATUS_ROWS : GW_STATUS_ROWS - 1); ++i) {
        if (!strcmp(v[i], g_status_val[i])) continue;
        memcpy(g_status_val[i], v[i], sizeof v[i]);
        g_api->panel_value(GW_NAME, GW_STATUS_PAGE, kKey[i], v[i]);
    }
}

/* ---- options ---- */

static void set_look(int look, const char* why) {
    char lt[64];
    if (look < 0 || look >= LOOK_ROWS || look == g_look) return;
    g_look = look;
    if (look == LOOK_AUTO_FAST && g_soak.cur >= 0)
        g_soak.S[g_soak.cur] = 0.0;
    if (look == LOOK_AUTO_FAST && g_auto.cur >= 0) {
        const HtGwAutoState st = g_auto.s[g_auto.cur];
        GW_LOGD(GW_NAME ": Wetness Auto fast: Auto's state of %s starts over at dry (was W %.2f c %.1f %% S %.2f); every rate x10 (film "
                   "full at %.0f s, puddles from %.1f %% to %.1f %% at %.0f s, MID at %.0f s, HIGH at %.0f s of rain; dry: puddles 0 in %.0f s, "
                   "the film in %.0f s)",
                   ht_gw_slot_name(g_auto.cur), st.W, 100.0 * st.c, st.S, HT_GW_AUTO_WET_S / HT_GW_AUTO_FAST, 100.0 * auto_c0(),
                   100.0 * auto_cmax(), (HT_GW_AUTO_WET_S + HT_GW_AUTO_GROW_S) / HT_GW_AUTO_FAST,
                   (HT_GW_AUTO_WET_S + HT_GW_AUTO_STEP_S) / HT_GW_AUTO_FAST, (HT_GW_AUTO_WET_S + 2.0 * HT_GW_AUTO_STEP_S) / HT_GW_AUTO_FAST,
                   HT_GW_AUTO_PUDDLE_DRY_S / HT_GW_AUTO_FAST, HT_GW_AUTO_FILM_DRY_S / HT_GW_AUTO_FAST);
        memset(&g_auto.s[g_auto.cur], 0, sizeof g_auto.s[g_auto.cur]);
    }
    if (is_auto()) auto_hold(0.0);
    if (!is_auto() && g_ramp.cur >= 0) {
        HtGwRampSlot* rs = &g_ramp.s[g_ramp.cur];
        rs->W = 1.0;
        rs->Ww = 1.0;
        rs->P = HT_GW_PRESET[g_look].tau_pin > 0.0 ? 1.0 : 0.0;
        rs->seen = 1;
    }
    auto_update();
    g_meter_stage = -1;
    GW_LOGD(GW_NAME ": Wetness %s (%s; %s)", look_text(lt, sizeof lt), why,
               is_auto() ? "W, puddles and wall W follow Auto's states" : "1.1.0-L3: the current area starts full (W 1, wall W 1, puddles 1; Light none), its own ramp from here");
    log_puddle("look");
    if (g_walls == HT_GW_WALLS_BYLOOK) log_walls("look");
}


static void set_walls(int i, const char* why) {
    if (i < 0 || i >= HT_GW_WALLS_ROWS || i == g_walls) return;
    g_walls = i;
    log_walls(why);
}
static void set_plook(int i, const char* why) {
    if (i < 0 || i >= HT_GW_PLOOKS || i == g_plook) return;
    g_plook = i;
    log_puddle(why);
}
static void set_dark(int i, const char* why) {
    if (i < 0 || i >= HT_GW_DARKS || i == g_dark) return;
    g_dark = i;
    log_puddle(why);
}
static void set_amount(int i, const char* why) {
    if (i < 0 || i >= HT_GW_AMOUNTS || i == g_amount) return;
    g_amount = i;
    log_puddle(why);
}
static void set_pool(int i, const char* why) {
    if (i < 0 || i >= HT_GW_POOLS || i == g_pool) return;
    g_pool = i;
    log_puddle(why);
}
static void set_film(int i, const char* why) {
    if (i < 0 || i >= HT_GW_FILMS || i == g_film) return;
    g_film = i;
    log_puddle(why);
}
static void set_fshine(int i, const char* why) {
    if (i < 0 || i >= HT_GW_FSHINES || i == g_fshine) return;
    g_fshine = i;
    log_film_shine(why);
}
static void set_view(int i) {
    if (i < 0 || i >= VIEW_COUNT || i == g_view) return;
    g_view = i;
    GW_LOGD(GW_NAME ": view %s (flags 0x%03x)", kViews[g_view], view_flags());
}
static void set_fdark(int i, const char* why) {
    if (i < 0 || i >= HT_GW_FDARKS || i == g_fdark) return;
    g_fdark = i;
    log_film_dark(why);
}
static void set_pgloss(int i, const char* why) {
    if (i < 0 || i >= HT_GW_PGLOSSES || i == g_pgloss) return;
    g_pgloss = i;
    log_pool_gloss(why);
}
static void set_sheen(int i, const char* why) {
    if (i < 0 || i >= HT_GW_SHEENS || i == g_sheen) return;
    g_sheen = i;
    log_sheen(why);
}
static void set_area(int i, const char* why) {
    if (i < 0 || i >= HT_GW_AREAS || i == g_area) return;
    g_area = i;
    log_area(why);
}
static void set_ripples(int i, const char* why) {
    if (i < 0 || i >= HT_GW_RIPPLES_ROWS || i == g_ripples) return;
    g_ripples = i;
    log_ripples(why);
}
static void set_down(int i, const char* why) {
    if (i < 0 || i >= HT_GW_DOWNS || i == g_down) return;
    g_down = i;
    log_down(why);
}
static void set_pslope(int i, const char* why) {
    if (i < 0 || i >= HT_GW_PSLOPES || i == g_pslope) return;
    g_pslope = i;
    log_slope(why);
}
static void set_snormal(int i, const char* why) {
    if (i < 0 || i >= HT_GW_SNORMALS || i == g_snormal) return;
    g_snormal = i;
    log_slope(why);
}

static void keys_warn(void) {
    int k;
    if (!HOST_HAS(g_api, key_bound) || !g_api->key_bound) return;
    for (k = 0; k < 3; ++k)
        if (g_api->key_bound(kFKey[k]) == 1)
            g_api->log(GW_NAME ": WARNING: key %s is bound to a game action too (Key Bindings); it presses both", kFName[k]);
    for (k = 0; k < GW_MODS; ++k)
        if (g_api->key_bound(kModKey[k]) == 1)
            GW_LOGD(GW_NAME ": note: %s is bound to a game action too (Key Bindings): held with F6-F8 it presses that as well",
                       kModName[k]);
}

static void set_keys(int on, const char* why) {
    on = on != 0;
    if (on == g_keys_on) return;
    g_keys_on = on;
    g_fprev[0] = g_fprev[1] = g_fprev[2] = 1;
    GW_LOGD(GW_NAME ": keys F6-F8 %s (%s)", on ? "on" : "off", why);
    if (on) keys_warn();
}

static void set_leaves(int on, const char* why) {
    on = on != 0;
    if (on == g_leaves_on) return;
    g_leaves_on = on;
    GW_LOGD(GW_NAME ": leaves %s (%s): flags 0x%04x", on ? "On" : "Off - the leaves keep the game's own output", why, view_flags());
}

static void set_gw(int on, const char* why) {
    on = on != 0;
    if (on == g_gw_on) return;
    g_gw_on = on;
    if (on)
        GW_LOGD(GW_NAME ": ground wet On (%s): view %s, flags 0x%03x", why, kViews[g_view], view_flags());
    else
        GW_LOGD(GW_NAME ": ground wet Off (%s): flags 0x000 - every pixel the game's own output; the meters, the shelter window "
                   "and the indoor boxes keep running", why);
}

static void turn(int on) {
    if (on == g_on) return;
    g_on = on;
    g_real_last = 0.0; /* no jump of the clock over the time off */
    g_poll_force = 1;
    g_fprev[0] = g_fprev[1] = g_fprev[2] = 1;
    if (on) ib_forget_gpu();
    if (on) sh_o30_forget();
    if (on) ht_gw_warp_forget(&g_warp);
    if (on) {
        ht_gw_gate_open(&g_gate, "switch on");
        g_gate_dt = 0.0;
        if (g_gate.event) GW_LOGD(GW_NAME ": item gate: open again (switch on)");
    }
    g_rs_release = !on;
    g_rs_reassert = 1;
    g_rs_why = on ? "switch on" : "switch off";
    g_rs_s_on = 0.0;
    g_rs_hint = 0;
    GW_LOGD(GW_NAME ": switched %s%s", on ? "on" : "off",
               on ? "" : " (W and P kept; the host turns the overrides off with the plugin; nothing runs until it is on)");
}

static void on_option(const char* key, const char* value, void* user) {
    (void)user;
    if (!key) return;
    if (!key[0]) {
        turn(truthy(value));
        return;
    }
    if (!strcmp(key, "wetness") || !strcmp(key, "look")) {
        set_look(choice_of(value, kLooks, LOOK_ROWS), "menu");
    } else if (!strcmp(key, "enemy_wet")) {
        GW_LOGD(GW_NAME ": Enemy wet %s (menu; " GW_ENEMY_NAME " reads it at its next rain poll)", value ? value : "-");
    } else if (!strcmp(key, "walls")) {
        set_walls(ht_gw_walls_of(value), "menu: walls");
    } else if (!strcmp(key, "view")) {
        set_view(choice_of(value, kViews, VIEW_COUNT));
    } else if (!strcmp(key, "normal_check")) {
        const int b = truthy(value);
        if (b != g_normal_check) {
            g_normal_check = b;
            GW_LOGD(GW_NAME ": normal check %s (flags 0x%03x)", b ? "on" : "off", view_flags());
        }
    } else if (!strcmp(key, "keys")) {
        set_keys(truthy(value), "menu");
    } else if (!strcmp(key, "puddle_look")) {
        int legacy = 0;
        set_plook(plook_in(value, "menu", &legacy), "menu: puddle look");
    } else if (!strcmp(key, "puddle_dark")) {
        set_dark(ht_gw_dark_of(value), "menu: puddle dark");
    } else if (!strcmp(key, "puddle_amount")) {
        set_amount(amount_of(value), "menu: puddle amount");
    } else if (!strcmp(key, "pool_size")) {
        set_pool(pool_of(value), "menu: pool size");
    } else if (!strcmp(key, "film_gloss")) {
        set_film(choice_old(value, HT_GW_FILM_NAMES, HT_GW_FILMS), "menu: film gloss");
    } else if (!strcmp(key, "film_shine")) {
    } else if (!strcmp(key, "film_dark")) {
        set_fdark(ht_gw_fdark_of(value), "menu: film dark");
    } else if (!strcmp(key, "pool_gloss")) {
        set_pgloss(ht_gw_pgloss_of(value), "menu: pool gloss");
    } else if (!strcmp(key, "pool_sheen") || !strcmp(key, "sheen_area")) {
    } else if (!strcmp(key, "ripples")) {
        set_ripples(ht_gw_ripples_of(value), "menu: ripples");
    } else if (!strcmp(key, "down_faces")) {
        set_down(ht_gw_down_of(value), "menu: down faces");
    } else if (!strcmp(key, "puddle_slope")) {
        set_pslope(ht_gw_pslope_of(value), "menu: puddle slope");
    } else if (!strcmp(key, "slope_normal")) {
        set_snormal(ht_gw_snormal_of(value), "menu: slope normal");
    } else if (!strcmp(key, "shelter")) {
        const int i = choice_of(value, kShelterNames, 2);
        if (i >= 0) set_shelter(i == 0, "menu: shelter");
    } else if (!strcmp(key, "shelter_edge")) {
        set_sedge(choice_of(value, kSedgeNames, 2), "menu: room edge");
    } else if (!strcmp(key, "indoor_boxes")) {
        const int i = choice_of(value, kShelterNames, 2); /* On / Off */
        if (i >= 0) set_ibox(i == 0, "menu: indoor boxes");
    } else if (!strcmp(key, "incidence30")) {
        const int i = choice_of(value, kShelterNames, 2); /* On / Off */
        if (i >= 0) set_i30(i == 0, "menu: incidence 15");
    } else if (!strcmp(key, "ground_wet_on")) {
        const int i = choice_of(value, kShelterNames, 2); /* On / Off */
        if (i >= 0) set_gw(i == 0, "menu: ground wet");
    } else if (!strcmp(key, "leaves")) {
        set_leaves(ht_gw_warp_onoff(value, g_leaves_on), "menu");
    } else if (!strcmp(key, "rain")) {
        set_rain(ht_gw_warp_onoff(value, g_rain_on), "menu");
    }
#ifdef HT_SC_MENU_ROW
    else if (!strcmp(key, "shader_cache")) {
        ht_sc_option(value);
    }
#endif
}

static void key_step(int row, const char* combo) {
    char why[32], text[64];
    const char* key = "";
    const char* label = "";
    const char* value = "";
    int r = -1;
    snprintf(why, sizeof why, "key %s", combo);
    switch (row) {
    case ROW_LOOK:
        set_look((g_look + 1) % LOOK_ROWS, why);
        key = "wetness"; label = GW_LBL_LOOK; value = kLooks[g_look];
        break;
    case ROW_PLOOK:
        set_plook((g_plook + 1) % HT_GW_PLOOKS, why);
        key = "puddle_look"; label = GW_LBL_PLOOK; value = HT_GW_PLOOK_NAMES[g_plook];
        break;
    case ROW_FILM:
        set_film((g_film + 1) % HT_GW_FILMS, why);
        key = "film_gloss"; label = GW_LBL_FILM; value = HT_GW_FILM_NAMES[g_film];
        break;
    case ROW_WALLS:
        set_walls((g_walls + 1) % HT_GW_WALLS_ROWS, why);
        key = "walls"; label = GW_LBL_WALLS; value = HT_GW_WALLS_NAMES[g_walls];
        break;
    case ROW_AMOUNT:
        set_amount((g_amount + 1) % HT_GW_AMOUNTS, why);
        key = "puddle_amount"; label = GW_LBL_AMOUNT; value = HT_GW_AMOUNT_NAMES[g_amount];
        break;
    case ROW_VIEW:
        set_view(g_view == VIEW_MASK ? VIEW_WET : VIEW_MASK);
        key = "view"; label = GW_LBL_VIEW; value = kViews[g_view];
        break;
    case ROW_FDARK:
        set_fdark((g_fdark + 1) % HT_GW_FDARKS, why);
        key = "film_dark"; label = GW_LBL_FDARK; value = HT_GW_FDARK_NAMES[g_fdark];
        break;
    case ROW_SHEEN:
        set_sheen((g_sheen + 1) % HT_GW_SHEENS, why);
        key = "pool_sheen"; label = GW_LBL_SHEEN; value = HT_GW_SHEEN_NAMES[g_sheen];
        break;
    case ROW_PGLOSS:
        set_pgloss((g_pgloss + 1) % HT_GW_PGLOSSES, why);
        key = "pool_gloss"; label = GW_LBL_PGLOSS; value = HT_GW_PGLOSS_NAMES[g_pgloss];
        break;
    case ROW_SHELTER:
        set_shelter(!g_sh_on, why);
        key = "shelter"; label = GW_LBL_SHELTER; value = g_sh_on ? "On" : "Off";
        break;
    case ROW_SVIEW:
        set_view(g_view == VIEW_SHELTER ? VIEW_WET : VIEW_SHELTER);
        key = "view"; label = GW_LBL_VIEW; value = kViews[g_view];
        break;
    case ROW_GW:
        set_gw(!g_gw_on, why);
        key = "ground_wet_on"; label = GW_LBL_GW; value = g_gw_on ? "On" : "Off";
        break;
    case ROW_RAIN:
        set_rain(!g_rain_on, why);
        key = "rain"; label = GW_LBL_RAIN; value = g_rain_on ? "On" : "Off";
        break;
    default:
        return;
    }
    if (HOST_HAS(g_api, option_set) && g_api->option_set) r = g_api->option_set(GW_NAME, key, value);
    GW_LOGD(GW_NAME ": key %s -> %s %s (option_set -> %d)", combo, label, value, r);
    snprintf(text, sizeof text, "%s: %s", label, value);
    if (HOST_HAS(g_api, show_text) && g_api->show_text) g_api->show_text(text, 4.0f, 0.02f, 0.96f, 0.7f, BB_TEXT_LEFT | BB_TEXT_BOTTOM);
    g_key_text_until = g_mono + 4.0;
}

static void key_poll(unsigned wflags, int have_ws) {
    BbInput in;
    int k, play, ctrl, shift, alt;
    if (!g_keys_on || !HOST_HAS(g_api, input_as) || !g_api->input_as) return;
    memset(&in, 0, sizeof(in));
    if (g_api->input_as(GW_NAME, &in) != 0) {
        g_fprev[0] = g_fprev[1] = g_fprev[2] = 1; /* no read: count nothing as an edge until a read shows the key up */
        return;
    }
    play = have_ws ? ((wflags & BB_WORLD_IN) && !(wflags & (BB_WORLD_LOADING | BB_WORLD_CUTSCENE | BB_WORLD_MENU | BB_WORLD_PAUSED)))
                   : in.playing;
    ctrl = in.key[SC_LCTRL] || in.key[SC_RCTRL];
    shift = in.key[SC_LSHIFT] || in.key[SC_RSHIFT];
    alt = in.key[SC_LALT] || in.key[SC_RALT];
    for (k = 0; k < 3; ++k) {
        const int down = in.key[kFKey[k]] != 0;
        if (down && !g_fprev[k] && play) {
            const int mod = alt ? 3 : ctrl && shift ? 4 : ctrl ? 2 : shift ? 1 : 0;
            char combo[20];
            snprintf(combo, sizeof combo, "%s%s", mod == 4 ? "Ctrl+Shift+" : mod == 3 ? "Alt+" : mod == 2 ? "Ctrl+" : mod == 1 ? "Shift+" : "",
                     kFName[k]);
            key_step(kKeyRow[mod][k], combo);
        }
        g_fprev[k] = down;
    }
}

#include "ht_gw_sh_host.inc"
#include "ht_gw_ib_host.inc"
#include "ht_gw_wb_host.inc"


/* frame_info's camera, when it is this frame's (BB_FRAME_CAMERA) and every number is finite and the matrix is not all 0, into the
 * leaf block (else the last good one stays) */
static void leaf_take(const BbFrameInfo* fi) {
    int k, nz = 0;
    if (!(fi->flags & BB_FRAME_CAMERA) || fi->size < offsetof(BbFrameInfo, prev)) return;
    for (k = 0; k < 16; ++k) {
        const float v = fi->now.inv_view_proj[k];
        if (!(v == v) || v > 1.0e30f || v < -1.0e30f) return;
        if (v != 0.0f) nz = 1;
    }
    for (k = 0; k < 3; ++k) {
        const float v = fi->now.camera.position[k];
        if (!(v == v) || v > 1.0e7f || v < -1.0e7f) return;
    }
    if (!nz) return;
    memcpy(g_leafblk.m, fi->now.inv_view_proj, sizeof g_leafblk.m);
    memcpy(g_leafblk.eye, fi->now.camera.position, sizeof g_leafblk.eye);
    g_leafblk.valid = 1.0f;
    if (!g_leaf_first_logged) {
        g_leaf_first_logged = 1;
        GW_LOGD(GW_NAME ": LEAF: first camera from frame_info (frame %llu): eye %.2f %.2f %.2f", (unsigned long long)fi->frame,
                   fi->now.camera.position[0], fi->now.camera.position[1], fi->now.camera.position[2]);
    }
}


/* done = overrides the host TAKEN, REFUSED, SHADOWED or OFF, or the patch refused; total = done + set and waiting. Shaders not met
 * yet (and variants stopped) are in neither: bbhost compiles an override only after the game drew its shader once. */
static void prep_counts(int* done, int* total) {
    int i, d = 0, t = 0;
    for (i = 0; i < g_slots; ++i) {
        const Slot* s = &g_slot[i];
        if (s->status == SLOT_REFUSED) {
            ++d;
            ++t;
        } else if (s->status == SLOT_SET) {
            ++t;
            if (s->state == BB_SHADER_TAKEN || s->state == BB_SHADER_REFUSED || s->state == BB_SHADER_SHADOWED || s->state == BB_SHADER_OFF) ++d;
        }
    }
    *done = d;
    *total = t;
}

/* the enemy plugin's counts, when it is loaded in this process (its export ht_prep_enemy_counts); 0 when not */
#ifdef HT_TEST_OLDNAME
#define GW_ENEMY_DLL "ht_enemy_wet_debug.dll"
#else
#define GW_ENEMY_DLL "hunters_tempest_wet_enemy.dll"
#endif
typedef int (*GwEnemyCountsFn)(int* done, int* total);
static int enemy_counts(int* done, int* total) {
    HMODULE m = GetModuleHandleA(GW_ENEMY_DLL);
    GwEnemyCountsFn fn;
    *done = *total = 0;
    if (!m) return 0;
    fn = (GwEnemyCountsFn)(void (*)(void))GetProcAddress(m, "ht_prep_enemy_counts");
    if (!fn) return 0;
    return fn(done, total) == 0;
}

static void prep_tick(void) {
    int gd, gt, ed, et, pend;
    char t[160];
    const int show = HOST_HAS(g_api, show_text) && g_api->show_text != NULL;
    prep_counts(&gd, &gt);
    enemy_counts(&ed, &et);
    pend = (gt - gd) + (et - ed);
    if (pend > 0) {
        if (!g_prep_active) {
            g_prep_active = 1;
            g_prep_t0 = g_mono;
            g_prep_next_show = g_mono;
            GW_LOGD(GW_NAME ": wet look: preparing shaders - ground %d / %d ready, enemies %d / %d (bbhost compiles each override; "
                       "until it is ready that surface draws without the wet look)", gd, gt, ed, et);
        }
        if (show && g_mono >= g_prep_next_show - 1.0e-9 && g_mono >= g_key_text_until) {
            if (et > 0)
                snprintf(t, sizeof t, "Hunter's Tempest: preparing the wet look %d / %d, enemies %d / %d", gd, gt, ed, et);
            else
                snprintf(t, sizeof t, "Hunter's Tempest: preparing the wet look %d / %d", gd, gt);
            g_api->show_text(t, 1.5f, 0.02f, 0.96f, 0.7f, BB_TEXT_LEFT | BB_TEXT_BOTTOM);
            g_prep_next_show = g_mono + 1.0;
        }
    } else if (g_prep_active) {
        g_prep_active = 0;
        GW_LOGD(GW_NAME ": wet look ready: ground %d, enemies %d shaders in %.1f s", gt, et, g_mono - g_prep_t0);
        if (show && g_mono >= g_key_text_until) g_api->show_text("Hunter's Tempest: wet look ready", 3.0f, 0.02f, 0.96f, 0.7f, BB_TEXT_LEFT | BB_TEXT_BOTTOM);
    }
}

/* for the enemy plugin: +1 each frame while this plugin runs */
BB_PLUGIN_EXPORT int ht_prep_ground_frames(void) { return g_prep_beat; }

/* ---- per frame ---- */

static void log_second(int rp, const float pos[3], float yaw, int rb, uint32_t block, unsigned in_range, unsigned sent,
                       const char* at_what, const float at[3], int runs, unsigned wflags) {
    float cam[3] = {0, 0, 0}, focus[3] = {0, 0, 0};
    BbFrameInfo fi;
    int rc, rf, i, inside_n = 0;
    int v_add = 0, v_sub = 0;              /* the shader view: guard as configured (g_guard) */
    int g_plain = 0, g_cut = 0, g_sub = 0; /* the game's rule: guard always */
    char ids[160];
    size_t idl = 0;
    const HtGwRampSlot* s = g_ramp.cur >= 0 ? &g_ramp.s[g_ramp.cur] : NULL;
    char wt[40], lt[64];
    GW_LOGD(GW_NAME ": wet: area %s rain %d W %.3f P %.3f wall W %.3f%s | Wetness %s, walls %s, view %s%s, flags 0x%03x | puddles %s "
               "T %.2f pool %s film %s dark %s | film dark %s (a %.2f b %.2f), pool gloss %s (gPool %.2f), pool sheen %s (k %.2f), "
               "sheen area %s, ripples %s (fade %.2f), down faces %s, keys %s | puddle slope %s, slope normal %s | in-world clock %.1f s "
               "(%s, world 0x%02x)",
               g_ramp.cur >= 0 ? ht_gw_slot_name(g_ramp.cur) : "-", g_rain.rain, s ? s->W : 0.0, s ? (is_auto() ? (double)g_data.wet.P : s->P) : 0.0,
               s ? s->Ww : 0.0,
               g_walls == HT_GW_WALLS_OFF ? " (not sent)" : "", look_text(lt, sizeof lt), walls_text(wt, sizeof wt), kViews[g_view],
               g_gw_on ? "" : " (ground wet Off)", g_data.h.flags, HT_GW_PLOOK_NAMES[g_plook], g_data.wet.T, g_plook == HT_GW_PLOOK_V0 ? "all (V0)" : HT_GW_POOL_NAMES[g_pool],
               HT_GW_FILM_NAMES[g_film], dark_text(), HT_GW_FDARK_NAMES[g_fdark], g_data.wet.a, g_data.wet.b, HT_GW_PGLOSS_NAMES[g_pgloss],
               g_data.puddle.gPool, HT_GW_SHEEN_NAMES[g_sheen], g_data.sheen.k, HT_GW_AREA_NAMES[g_area], HT_GW_RIPPLES_NAMES[g_ripples],
               g_rfade, HT_GW_DOWN_NAMES[g_down], g_keys_on ? "F6-F8 on" : "off", HT_GW_PSLOPE_NAMES[g_pslope],
               HT_GW_SNORMAL_NAMES[g_snormal], g_ramp.t, runs ? "running" : "stopped", wflags);
    rc = g_api->camera_get(cam, focus);
    memset(&fi, 0, sizeof(fi));
    fi.size = (uint32_t)sizeof(fi);
    rf = g_api->frame_info(&fi);
    GW_LOGD(GW_NAME ": player %s %.3f %.3f %.3f yaw %.3f | block %s 0x%08x (m%02u_%02u_%02u_%02u)", rp ? "none" : "at",
               pos[0], pos[1], pos[2], yaw, rb ? "none" : "is", block, (block >> 24) & 0xffu, (block >> 16) & 0xffu,
               (block >> 8) & 0xffu, block & 0xffu);
    GW_LOGD(GW_NAME ": follow cam %s %.3f %.3f %.3f focus %.3f %.3f %.3f", rc ? "none" : "at", cam[0], cam[1], cam[2],
               focus[0], focus[1], focus[2]);
    if (rf == 0) {
        const float* e = fi.now.camera.position;
        const float ddx = e[0] - cam[0], ddy = e[1] - cam[1], ddz = e[2] - cam[2];
        GW_LOGD(GW_NAME ": drawn eye %.3f %.3f %.3f (frame %llu flags 0x%x) | eye - follow cam %.3f m%s", e[0], e[1], e[2],
                   (unsigned long long)fi.frame, fi.flags, sqrtf(ddx * ddx + ddy * ddy + ddz * ddz), rc ? " (no follow cam)" : "");
    } else {
        GW_LOGD(GW_NAME ": frame_info not yet (%d)", rf);
    }
    /* which boxes hold the player (CPU, same test as the shader) */
    ids[0] = 0;
    if (rp == 0) {
        for (i = 0; i < HT_BOX_COUNT; ++i) {
            unsigned f;
            int in_map;
            if (!box_inside(HT_BOXES[i], pos)) continue;
            f = HT_BOX_META[i].flags;
            in_map = guard_ok(i, 1, rb == 0, block);
            if (guard_ok(i, g_guard, rb == 0, block)) {
                if (f & HT_BOX_FLAG_SUBTRACT) v_sub = 1; else v_add = 1;
            }
            if (in_map) {
                if (f & HT_BOX_FLAG_SUBTRACT) g_sub = 1;
                else if (f & HT_BOX_FLAG_CUT) g_cut = 1;
                else g_plain = 1;
            }
            if (inside_n < 6 && idl + 28 < sizeof(ids)) {
                idl += (size_t)snprintf(ids + idl, sizeof(ids) - idl, "%s%u(%s%s%s)", inside_n ? " " : "", HT_BOX_META[i].id,
                                        HT_MAP_NAMES[HT_BOX_META[i].map],
                                        (f & HT_BOX_FLAG_SUBTRACT) ? ",SUB" : (f & HT_BOX_FLAG_CUT) ? ",CUT" : "",
                                        in_map ? "" : ",other map");
            }
            ++inside_n;
        }
    }
    GW_LOGD(GW_NAME ": boxes in range %u within %.0f m of the %s %.1f %.1f %.1f, sent %u | player in %d box(es)%s%s | "
               "red here (shader rule add&&!sub, guard %s) %s, HT dry rule (plain||(cut&&!sub), map guard) %s",
               in_range, g_range, at_what, at[0], at[1], at[2], sent, inside_n, inside_n ? ": " : "", ids,
               g_guard ? "on" : "off", (v_add && !v_sub) ? "YES" : "no", (g_plain || (g_cut && !g_sub)) ? "DRY" : "wet");
    ib_log_second(rp == 0, pos, at_what);
    wb_log_second(rp == 0, pos);
}

static void params_once(void) {
    char a[64], b[64];
    int ra = 1, rb = 1;
    if (g_params_logged || !HOST_HAS(g_api, param_get) || !g_api->param_get) return;
    g_params_logged = 1;
    a[0] = b[0] = 0;
    ra = g_api->param_get("SpEffectParam", (uint32_t)HT_GW_SPEFFECT_STONE, "effectEndurance", a, sizeof a);
    rb = g_api->param_get("EquipParamGoods", 198612u, "isDrop", b, sizeof b);
    GW_LOGD(GW_NAME ": self-check: SpEffectParam %d effectEndurance %s | EquipParamGoods 198612 isDrop %s",
               HT_GW_SPEFFECT_STONE, ra == 0 ? a : "(not read)", rb == 0 ? b : "(not read)");
}

static void on_frame(void* user) {
    float pos[3] = {0, 0, 0}, yaw = 0.0f, at[3] = {0, 0, 0}, cam[3], focus[3];
    uint32_t block = 0;
    int rp, rb, have_at = 0, runs, have_vp = 0;
    float vp[16];
    unsigned in_range = 0, count = 0, flags, wflags = 0;
    const char* at_what = "nothing";
    BbFrameInfo fi;
    double dt;
    (void)user;
    ht_sc_frame();
    rain_switch_step();
    if (!g_on) return; /* BB_PLUGIN_LIVE_SWITCH: switched off - the host still calls on_frame */
    ++g_frame;
    ++g_prep_beat;
    dt = frame_dt();
    if (g_plook_fix) {
        g_plook_fix = 0;
        if (g_plook == HT_GW_PLOOK_V1 && HOST_HAS(g_api, option_set) && g_api->option_set) {
            const int r = g_api->option_set(GW_NAME, "puddle_look", HT_GW_PLOOK_NAMES[HT_GW_PLOOK_V1]);
            GW_LOGD(GW_NAME ": puddle look: the config's '%s' (0.4.0's V2) written back as '%s' (option_set -> %d)", g_plook_old,
                       HT_GW_PLOOK_NAMES[HT_GW_PLOOK_V1], r);
        }
    }

    shaders_poll();

    rp = g_api->player_position(pos, &yaw);
    rb = g_api->player_block(&block);
    runs = world_runs(rb == 0, &wflags);
    if (runs != g_in_world_last) {
        GW_LOGD(GW_NAME ": in-world clock %s (world_state 0x%02x, player %s)", runs ? "runs" : "stopped", wflags, rb == 0 ? "yes" : "no");
        g_in_world_last = runs;
    }
    if (rb == 0) params_once();

    g_gate_dt += runs ? dt : 0.0;
    if (g_poll_force || g_mono - g_last_poll >= GW_POLL_S - 1.0e-9) {
        g_poll_force = 0;
        g_last_poll = g_mono;
        rain_poll(rb == 0, block, g_gate_dt);
        g_gate_dt = 0.0;
    }
    rain_switch_hint(runs, dt);
    if (rb == 0) enter_slot(ht_gw_slot_of(block), "block");
    warp_poll(rp, pos, dt);
    ht_gw_soak_step(&g_soak, runs ? dt : 0.0, g_rain.rain, soak_rate());
    ht_gw_auto_step(&g_auto, runs ? dt : 0.0, g_rain.rain, auto_rate(), auto_c0(), auto_cmax());
    if (g_mm_on) mm_rain();
    if (g_mm_on) ht_gw_seam_soak(&g_soak, runs ? dt : 0.0, g_mm_rain, soak_rate());
    if (g_mm_on) ht_gw_seam_auto(&g_auto, runs ? dt : 0.0, g_mm_rain, auto_rate(), auto_c0(), auto_cmax());
    auto_update();
    meter_log();
    if (is_auto())
        auto_hold(runs ? dt : 0.0);
    else
        ht_gw_ramp_step(&g_ramp, runs ? dt : 0.0, g_rain.rain, preset());
    if (g_mm_on) mm_ramp(runs ? dt : 0.0);
    g_rfade = ht_gw_ripple_fade(g_rfade, runs ? dt : 0.0, g_rain.rain);

    /* the camera that draws: frame_info's eye (its first call returns 1 and starts it), else the follow camera */
    memset(&fi, 0, sizeof(fi));
    fi.size = (uint32_t)sizeof(fi);
    if (g_api->frame_info(&fi) == 0) {
        at[0] = fi.now.camera.position[0];
        at[1] = fi.now.camera.position[1];
        at[2] = fi.now.camera.position[2];
        have_at = 1;
        at_what = "drawn eye";
        memcpy(vp, fi.now.view_proj, sizeof vp);
        if (g_leaf_fi) leaf_take(&fi);
        have_vp = ht_gw_ib_vp_ok(vp);
        {
            const float rpx = ht_gw_rpix(fi.now.camera.fov_y, fi.render_height);
            if (rpx > 0.0f) g_rpix = rpx;
        }
    } else if (g_api->camera_get(cam, focus) == 0) {
        at[0] = cam[0];
        at[1] = cam[1];
        at[2] = cam[2];
        have_at = 1;
        at_what = "follow cam";
    } else if (rp == 0) {
        at[0] = pos[0];
        at[1] = pos[1] + 1.6f;
        at[2] = pos[2];
        have_at = 1;
        at_what = "player";
    }

    flags = view_flags();
    if (have_at) {
        in_range = pick_boxes(at, rb == 0, block, &count);
    } else {
        flags = 0; /* no world yet (title, loading): the shader's own output */
        memset(g_data.box, 0, sizeof(g_data.box));
    }
    if (rp != 0) flags &= ~HT_GW_FLAG_RING;
    if (in_range > HT_GW_MAX_BOXES) {
        if (!g_over_logged) {
            GW_LOGD(GW_NAME ": %u boxes in range (> %u) within %.0f m of the %s %.1f %.1f %.1f: only the nearest %u are sent "
                       "(logged once; the 1 s lines keep the count)",
                       in_range, HT_GW_MAX_BOXES, g_range, at_what, at[0], at[1], at[2], HT_GW_MAX_BOXES);
            g_over_logged = 1;
        }
        if (in_range > g_over_max) g_over_max = in_range;
    }

    g_data.h.player[0] = pos[0];
    g_data.h.player[1] = pos[1];
    g_data.h.player[2] = pos[2];
    g_data.h.ring_radius = g_ring;
    g_data.h.box_count = count;
    g_data.h.flags = flags;
    g_data.h.pad[0] = 0;
    g_data.h.pad[1] = g_m35_on && flags && rb == 0 && (block >> 16) == 0x2300u ? 35u :
                      (flags && rb == 0 && block == 0x24000000u) ? 36u : 0u;
    {
        const HtGwPreset* p = preset();
        const HtGwRampSlot* s = g_ramp.cur >= 0 ? &g_ramp.s[g_ramp.cur] : NULL;
        const float fn = g_normal_blend ? p->fN : 0.0f;
        g_data.wet.W = s ? (float)s->W : 0.0f;
        g_data.wet.P = s ? (float)s->P : 0.0f;
        if (is_auto()) g_data.wet.P = auto_now().c > 0.0 ? 1.0f : 0.0f;
        g_data.wet.preset = is_auto() ? (float)auto_S() : (float)g_look;
        g_data.wet.view = (float)g_view;
        film_ab(&g_data.wet.a, &g_data.wet.b);
        g_data.wet.c = p->c;
        g_data.wet.gP = p->gP;
        puddle_data(&g_data.puddle, &g_data.wet.T, &g_data.wet.gW); /* T: Puddle amount, gW: Film gloss */
        g_data.wet.kB = ht_gw_film_kB(p, g_fshine);
        g_data.wet.fN = g_normal_x_kept ? -fn : fn;
        g_data.wet.eye[0] = at[0];
        g_data.wet.eye[1] = at[1];
        g_data.wet.eye[2] = at[2];
        g_data.wet.edge = g_edge;
        wall_block(s ? s->Ww : 0.0, &g_data.wall);
        ht_gw_sheen_fill(g_sheen, &g_data.sheen);
        ht_gw_film_keep(p, g_film, g_fshine, &g_data.sheen.s[0], &g_data.sheen.s[1]);
        {
            HtGwExtraIn xi;
            memset(&xi, 0, sizeof xi);
            xi.plook = g_plook;
            xi.area = g_area;
            xi.ripples = g_ripples;
            xi.down = g_down;
            xi.xkept = g_normal_x_kept;
            xi.look_row = g_look;
            xi.S = info_S();
            xi.t = g_ramp.t;
            xi.fade = g_rfade;
            xi.rpix = g_rpix;
            ht_gw_extra_fill(&xi, &g_data.extra);
        }
        ht_gw_slope_fill(g_pslope, g_snormal, &g_data.slope);
    }
    g_data.h.pad[0] = ib_frame(have_at && flags != 0u, at, rb == 0, block, have_vp ? vp : NULL);
    g_data.sheen.s[2] = g_wb_hdr;
    sh_frame(have_at, at, rp == 0, pos, rb == 0, block);
    { uint64_t address=ht_geometry_address();memcpy(g_data.sheen.c,&address,sizeof(address)); }
    if (g_api->shader_data(GW_NAME, 0, &g_up, (uint32_t)sizeof(g_up)) != 0 && !g_data_fail_logged) {
        g_api->log(GW_NAME ": shader_data refused (%u bytes)", (unsigned)sizeof(g_up));
        g_data_fail_logged = 1;
    }
    if (g_leaf_fi && g_api->shader_data(GW_NAME, HT_GW_IB_RSV_OFFSET, &g_leafblk, (uint32_t)sizeof(g_leafblk)) != 0 && !g_leaf_fail_logged) {
        g_api->log(GW_NAME ": LEAF: shader_data at %u refused (%u bytes)", HT_GW_IB_RSV_OFFSET, (unsigned)sizeof(g_leafblk));
        g_leaf_fail_logged = 1;
    }
    prep_tick();

    key_poll(wflags, HOST_HAS(g_api, world_state) && g_api->world_state);
    if (g_mono - g_last_status >= GW_STATUS_S) {
        g_last_status = g_mono;
        status_update();
    }
    if (g_mono - g_last_log >= g_log_s - 1.0e-9) {
        g_last_log = g_mono;
        log_second(rp, pos, yaw, rb, block, in_range, count, at_what, at, runs, wflags);
    }
}

/* ---- entry ---- */

static const char* cfgv(const char* key) {
    char k[96];
    const char* v;
    snprintf(k, sizeof k, "%s.%s", GW_NAME, key);
    v = g_api->config(k);
    if (v && v[0]) return v;
    snprintf(k, sizeof k, "%s.%s", GW_OLDNAME, key);
    return g_api->config(k);
}

static void read_config(void) {
    const char* v;
    int i;
    if ((v = cfgv("log_detail")) && v[0]) g_log_detail = truthy(v);
    if ((v = cfgv("flags")) && v[0]) {
        const unsigned f = (unsigned)strtoul(v, NULL, 0);
        g_dbg = (f & HT_GW_DEBUG_BITS) | ((f & HT_GW_FLAG_COVER_020) ? HT_GW_FLAG_COVER : 0u);
    }
    if ((v = cfgv("coverage")) && v[0]) {
        if (truthy(v)) g_dbg |= HT_GW_FLAG_COVER; else g_dbg &= ~HT_GW_FLAG_COVER;
    }
    if ((v = cfgv("range")) && v[0]) {
        const float f = (float)atof(v);
        if (f > 1.0f && f < 2000.0f) g_range = f;
    }
    if ((v = cfgv("ring_radius")) && v[0]) {
        const float f = (float)atof(v);
        if (f > 0.05f && f < 50.0f) g_ring = f;
    }
    if ((v = cfgv("guard")) && v[0]) g_guard = truthy(v);
    if ((v = cfgv("log_seconds")) && v[0]) {
        const double s = atof(v);
        if (s >= 0.1 && s <= 60.0) g_log_s = s;
    }
    if ((v = cfgv("variant_stop_seconds")) && v[0]) {
        const double s = atof(v);
        if (s >= 0.0 && s <= 3600.0) g_stop_s = s;
    }
    if ((v = cfgv("wetness")) && v[0] && (i = choice_of(v, kLooks, LOOK_ROWS)) >= 0) g_look = i;
    else if ((v = cfgv("look")) && v[0] && (i = choice_of(v, kLooks, LOOK_ROWS)) >= 0) g_look = i;
    if ((v = cfgv("walls")) && v[0] && (i = ht_gw_walls_of(v)) >= 0) g_walls = i;
    if ((v = cfgv("view")) && v[0] && (i = choice_of(v, kViews, VIEW_COUNT)) >= 0) g_view = i;
    if ((v = cfgv("normal_check")) && v[0]) g_normal_check = truthy(v);
    if ((v = cfgv("keys")) && v[0]) g_keys_on = truthy(v);
    if ((v = cfgv("film_dark")) && v[0] && (i = ht_gw_fdark_of(v)) >= 0) g_fdark = i;
    if ((v = cfgv("pool_gloss")) && v[0] && (i = ht_gw_pgloss_of(v)) >= 0) g_pgloss = i;
    if ((v = cfgv("ripples")) && v[0] && (i = ht_gw_ripples_of(v)) >= 0) g_ripples = i;
    if ((v = cfgv("down_faces")) && v[0] && (i = ht_gw_down_of(v)) >= 0) g_down = i;
    if ((v = cfgv("puddle_slope")) && v[0] && (i = ht_gw_pslope_of(v)) >= 0) g_pslope = i;
    if ((v = cfgv("slope_normal")) && v[0] && (i = ht_gw_snormal_of(v)) >= 0) g_snormal = i;
    if ((v = cfgv("puddle_look")) && v[0]) {
        int legacy = 0;
        if ((i = plook_in(v, "config", &legacy)) >= 0) g_plook = i;
        if (i >= 0 && legacy) {
            g_plook_fix = 1;
            snprintf(g_plook_old, sizeof g_plook_old, "%s", v);
        }
    }
    if ((v = cfgv("puddle_dark")) && v[0] && (i = ht_gw_dark_of(v)) >= 0) g_dark = i;
    if ((v = cfgv("puddle_amount")) && v[0] && (i = amount_of(v)) >= 0) g_amount = i;
    if ((v = cfgv("pool_size")) && v[0] && (i = pool_of(v)) >= 0) g_pool = i;
    if ((v = cfgv("film_gloss")) && v[0] && (i = choice_old(v, HT_GW_FILM_NAMES, HT_GW_FILMS)) >= 0) g_film = i;
    if ((v = cfgv("shelter")) && v[0]) {
        i = choice_of(v, kShelterNames, 2);
        if (i >= 0) g_sh_on = i == 0;
        else if (same_word(v, "false") || !strcmp(v, "0")) g_sh_on = 0;
    }
    if ((v = cfgv("shelter_edge")) && v[0]) g_sh_edge = ht_gw_rows_edge(v, g_sh_edge);
    if ((v = cfgv("indoor_boxes")) && v[0]) {
        i = choice_of(v, kShelterNames, 2);
        if (i >= 0) g_ib_cfg = i == 0;
        else if (same_word(v, "false") || !strcmp(v, "0")) g_ib_cfg = 0;
    }
    if ((v = cfgv("incidence30")) && v[0]) g_i30_on = ht_gw_rows_i30(v, g_i30_on);
    if ((v = cfgv("ground_wet_on")) && v[0]) {
        i = choice_of(v, kShelterNames, 2);
        if (i >= 0) g_gw_on = i == 0;
        else if (same_word(v, "false") || !strcmp(v, "0")) g_gw_on = 0;
    }
    /* ... and config-only keys */
    if ((v = cfgv("normal_blend")) && v[0]) g_normal_blend = truthy(v);
    if ((v = cfgv("normal_x")) && v[0]) g_normal_x_kept = same_word(v, "pos") || same_word(v, "\"pos\"");
    if ((v = cfgv("edge")) && v[0]) {
        const float f = (float)atof(v);
        if (f >= 0.01f && f <= 5.0f) g_edge = f;
    }
    if ((v = cfgv("map_meters")) && v[0]) {
        i = choice_of(v, kShelterNames, 2);
        if (i >= 0) g_mm_on = i == 0;
        else if (same_word(v, "false") || !strcmp(v, "0")) g_mm_on = 0;
    }
    if ((v = cfgv("warp_reset")) && v[0]) g_warp_on = ht_gw_warp_onoff(v, g_warp_on);
    if ((v = cfgv("warp_gap")) && v[0]) g_warp_gap = ht_gw_warp_onoff(v, g_warp_gap);
    if ((v = cfgv("item_gate")) && v[0]) g_gate_cfg = ht_gw_warp_onoff(v, g_gate_cfg);
    if ((v = cfgv("rain")) && v[0]) g_rain_on = ht_gw_warp_onoff(v, g_rain_on);
    if ((v = cfgv("leaves")) && v[0]) g_leaves_on = ht_gw_warp_onoff(v, g_leaves_on);
    if ((v = cfgv("m35_geometry")) && v[0]) g_m35_on = ht_gw_warp_onoff(v, g_m35_on);
    if ((v = cfgv("surface1")) && v[0]) g_s1_on = ht_gw_warp_onoff(v, g_s1_on);
    if ((v = cfgv("m36_item_gate")) && v[0]) g_m36.on = ht_gw_warp_onoff(v, g_m36.on);
    if ((v = cfgv("clock_step_ms")) && v[0]) {
        const double s = atof(v);
        if (s > 0.0 && s <= 1000.0) g_step_s = s / 1000.0;
    }
}

BB_PLUGIN_EXPORT int bb_plugin_init(const BbHostApi* api) {
    (void)ht_sc_init(api, GW_NAME);
    return 0;
}

BB_PLUGIN_EXPORT int bb_plugin_image(const BbHostApi* api) {
    int i, lifts = 0;
    if (api->version < 27 || !HOST_HAS(api, shader_data)) {
        api->log(GW_NAME ": needs plugin API 27 (this host has %u); not loaded", api->version);
        return ht_sc_image_rc(1);
    }
    g_api = api;
    for (i = 0; i < HT_BOX_COUNT; ++i)
        if (HT_BOX_META[i].flags & HT_BOX_FLAG_SUBTRACT) g_sub_index = i;
    read_config();
    g_leaf_fi = 0;
    slots_init();
    ht_gw_ramp_init(&g_ramp);
    ht_gw_soak_init(&g_soak);
    ht_gw_auto_init(&g_auto);
    ht_gw_warp_init(&g_warp);
    ht_gw_gate_init(&g_gate, g_gate_cfg && HOST_HAS(api, sp_effect_has) && api->sp_effect_has);
    auto_update();
    for (i = 0; i < g_slots; ++i)
        if (g_slot[i].base >= 0) ++lifts;
    g_on = truthy(api->config("plugins." GW_NAME));
    {
        char wt[40];
        api->log(GW_NAME " " GW_VERSION GW_BANNER_TAG ": host API %u (table %u bytes); %d boxes compiled in (subtractive %u); Wetness %s, walls %s, "
                 "view %s, normal check %s, film dark %s, pool gloss %s, pool sheen %s, sheen area %s, ripples %s, down faces %s, "
                 "keys F6-F8 %s; debug flags 0x%03x (coverage %s), "
                 "range %.0f m, ring %.2f m, guard %d, soft edge %.2f m, normal blend %s (x %s); %d DOL Gbuf pixel shaders (%d plain names "
                 "+ %d known lifts), patch " GW_PATCH_ID ", variants stop %.0f s after their shader; shader data %u bytes; puddle slope %s, "
                 "slope normal %s (%d of the %d rows have a vertex normal); %s%s",
                 api->version, api->size, HT_BOX_COUNT, g_sub_index >= 0 ? HT_BOX_META[g_sub_index].id : 0u, kLooks[g_look],
                 walls_text(wt, sizeof wt), kViews[g_view], g_normal_check ? "on" : "off", HT_GW_FDARK_NAMES[g_fdark],
                 HT_GW_PGLOSS_NAMES[g_pgloss], HT_GW_SHEEN_NAMES[g_sheen], HT_GW_AREA_NAMES[g_area], HT_GW_RIPPLES_NAMES[g_ripples],
                 HT_GW_DOWN_NAMES[g_down], g_keys_on ? "on" : "off", g_dbg,
                 (g_dbg & HT_GW_FLAG_COVER) ? "on" : "off", g_range, g_ring, g_guard, g_edge, g_normal_blend ? "on" : "off",
                 g_normal_x_kept ? "kept" : "negated", g_slots, g_slots - lifts, lifts, g_stop_s, (unsigned)sizeof(HtGwData),
                 HT_GW_PSLOPE_NAMES[g_pslope], HT_GW_SNORMAL_NAMES[g_snormal], HT_GW_VNORM_WITH, HT_GW_VNORM_ROWS,
                 g_on ? "switched on" : "switched off (nothing runs until it is on)", g_step_s > 0.0 ? "; TEST CLOCK: fixed step per frame" : "");
    }
    GW_LOGD(GW_NAME ": map meters (0.5.8.3): %s", g_mm_on ? "On - every area slot runs every frame; the HT maps on the HT weather "
             "(the current HT map's flags, held outside the HT maps), so both sides of a door show the same wetness" :
             "Off (config map_meters) - 0.5.8.2's per-slot memory: a slot left behind dries in closed form, a first visit starts dry");
    GW_LOGD(GW_NAME ": warp reset (0.5.8.6): %s", g_warp_on ? "On - a world load across which the player moves more than 50 m "
             "(a lamp, the Dream, a death far away) starts every map's meters dry; through a door nothing changes" :
             "Off (config warp_reset) - 0.5.8.5's meters: a warp keeps what the maps had");
    GW_LOGD(GW_NAME ": warp gap (0.5.8.7): %s", !g_warp_on ? "- (warp reset Off)" : g_warp_gap ?
             "On - the position back after 0.1 s or more without it arms the check as a world load does (a warp with no world load "
             "is found too); a position that is not a number counts as none" :
             "Off (config warp_gap) - 0.5.8.6's check: only a world load arms it");
    GW_LOGD(GW_NAME ": item gate (0.5.8.8, " HT_GW_GATE_ID "): %s", g_gate.on ?
             "On - HT keeps S at 1 after the rain item 198612 is put away; the HT term closes after 3.0 s of S (or X) with none of the "
             "map's 3 probe SpEffects, x9900 and x9531 (m24_00 / m24_01: HT clears S itself), opens again at a load, a switch-on, a map "
             "change, S 0->1 or a probe SpEffect; with the item carried it never closes" :
             !g_gate_cfg ? "Off (config item_gate) - 0.5.8.7's rain term" : "Off - the host has no sp_effect_has (0.5.8.7's rain term)");
    GW_LOGD(GW_NAME ": m36 item gate (1.1.0, HTGW-M36I-1): %s", g_m36.on ? "On - the hamlet storm wets m36 only while the rain item "
             "198612 is in the inventory (flag 70009976, HT 1.1 data) and the row Rain is On" : "Off (config m36_item_gate) - the storm alone (0.5.8.9)");
    GW_LOGD(GW_NAME ": m32 indoor floors (1.1.0, HTGW-M32X-1): HT flag 13209876 = 1 counts as NO rain on m32 (was rain); m28's 12809812 stays rain");
    GW_LOGD(GW_NAME ": HT rain switch (0.5.8.9, HTGW-RAINSW-1): Rain %s - %s; event_flag_set %s", g_rain_on ? "On" : "Off",
             g_rain_on ? "flag 70009960 kept 0: HT rain as its data has it" :
             "flag 70009960 held 1 (heartbeat 70009968 kept 1): every HT rain event acts as if the rain item 198612 were away; the item "
             "stays (HT data with the switch needed)",
             HOST_HAS(api, event_flag_set) && api->event_flag_set ? "there" : "MISSING (the row cannot write)");
    g_rs_reassert = 1;
    g_rs_why = "start";
    if (g_leaf_fi)
        GW_LOGD(GW_NAME ": LEAF: world position from frame_info (inv_view_proj at 4480) - 1.1.0-L2 family Leaf (PS dbeccd9c "
                 "GXFlver_Grass_Gbuf_[A], %d rows, attr2 with y negated, no cb read); row Leaves %s; View Grid: floors 1 m lines, "
                 "leaves 1 m checker + 10 m lines", HT_GW_LEAF_ENTRIES, g_leaves_on ? "On" : "Off (config leaves)");
    else
        GW_LOGD(GW_NAME ": LEAF (1.1.0-S2): moved to " GW_ENEMY_NAME " (plants get the object look there); no leaf override here, the "
                 "row Leaves does nothing");
    GW_LOGD(GW_NAME ": ground wet (0.5.8.4): %s", g_gw_on ?"On (the row Ground wet, F8; Off = the game's own output everywhere)" :
             "Off (the row Ground wet, F8): flags 0x000 - every pixel the game's own output; the meters, the shelter window and the "
             "indoor boxes keep running");
    sh_start();
    {
        unsigned modes = (g_s1_on ? 1u : 0u)
            | (ht_gw_warp_onoff(cfgv("surface1_focus"),1) ? 2u : 0u)
            | (ht_gw_warp_onoff(cfgv("upper_cathedral"),1) ? 4u : 0u);
        ht_geometry_log_detail(g_log_detail);
        ht_geometry_configure_log(api);
        int loaded=0;
        if (modes && HOST_HAS(api,on_render) && api->on_render) {
            loaded=ht_geometry_read(g_sh_dir,modes);
            if (loaded && api->on_render(GW_NAME,BB_RENDER_BEFORE_UPSCALE,ht_geometry_render,NULL))
                api->log(GW_NAME ": Surface1 GPU callback unavailable; using v3");
        }
        GW_LOGD(GW_NAME ": Surface1 GPU: %d input layers, full %s, focus %s, upper_cathedral %s",loaded,
                 (modes&1u)?"On":"Off",(modes&2u)?"On":"Off",(modes&4u)?"On":"Off");
        GW_LOGD(GW_NAME ": m35 geometry (GPT M35): %s", g_m35_on ? "On - m35 research-hall floors and walls where its tables say roofed stay the game's own (hdr.w 35 on m35)" : "Off (config m35_geometry) - not in the texts");
    }
    log_puddle("start");
    log_walls("start");
    log_film_dark("start");
    log_film_shine("start");
    log_pool_gloss("start");
    log_sheen("start");
    log_area("start");
    log_ripples("start");
    log_down("start");
    log_slope("start");
    if (HOST_HAS(api, on_option) && api->on_option) api->on_option(GW_NAME, on_option, NULL);
    if (HOST_HAS(api, on_world_load) && api->on_world_load) api->on_world_load(on_world_load, NULL);
    wb_read("start");
    status_init();
    g_ib_on = g_ib_cfg;
    GW_LOGD(GW_NAME ": indoor boxes (0.5.7): %s; up to %d records at %u..%u (4480..%u untouched), nib in the header pad; Indoor boxes %s",
             g_sh_dir_state > 0 ? HT_GW_IB_FILE " in the shelter folder" : "no plugin folder", HT_GW_IB_SEND, HT_GW_IB_OFFSET,
             HT_GW_IB_OFFSET + HT_GW_IB_SEND * HT_GW_IB_REC_BYTES - 1u, HT_GW_IB_OFFSET - 1u, g_ib_on ? "On" : "Off");
    ib_read("start");
    if (g_keys_on) {
        GW_LOGD(GW_NAME ": keys (1.1.0-L3) on (start): F6 View Wet <-> Mask, F7 Rain On / Off, F8 Ground wet On / Off, Shift+F6 "
                 "Film gloss, Shift+F7 Pool gloss, Shift+F8 Puddle amount (while playing); every other combination (Ctrl+, Alt+, Ctrl+Shift+) does nothing; "
                 "Wetness, Walls, Shelter, the views and the rest: menu only");
        keys_warn();
    }
    return ht_sc_image_rc(api->on_frame(on_frame, NULL));
}
