/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - hunters_tempest_wet_enemy: the wet enemies and objects bbhost plugin (entry points, menu, status page, per-frame work).
 */
#include "bbhost_plugin.h"

#include "ht_boxes.h"
#include "ht_ew_area.h"
#include "ht_ew_data.h"
#include "ht_ew_ib.h"
#include "ht_ew_patch.h"
#include "ht_ew_player.h"
#include "ht_ew_seam.h"
#include "ht_gw_warp.h"
#include "ht_ew_table.h"
#include "ht_gw_ib.h"
#include "ht_gw_rain.h"
#include "ht_ib64.h"
#include "ht_ew_dry.h"
#include "ht_gw_shelter.h"
#include "ht_ew_sh.h"
#include "ht_ew_tb.h"
#include "ht_ew_o30gpu.h"
#include "ht_shadercache.h"
#include "ht_forms.h"
#define EW_SC_HOLD_FRAMES 15u
#include "ht_gw_rows.h"

#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#ifdef HT_TEST_OLDNAME
#define EW_NAME "ht_enemy_wet_debug"
#define EW_GROUND "ht_ground_wet_debug"
#define EW_DM_FOLDER EW_NAME
#else
#define EW_NAME "hunters_tempest_wet_enemy"
#define EW_GROUND "hunters_tempest_wet"   /* the ground plugin: its rows Wetness and Enemy wet are read from its config section */
#define EW_DM_FOLDER EW_GROUND             /* dry_enemies.txt sits in the ground's data folder */
#endif
#define EW_OLDNAME "ht_enemy_wet_debug"
#define EW_GROUND_OLD "ht_ground_wet_debug"
#define EW_VERSION "2.0.0" 
#define EW_BANNER_TAG "" 
#include "m35_patch.h"
#ifndef HT_M35_DEFAULT
#define HT_M35_DEFAULT 0
#endif
#ifdef HT_EW_E005D
#define EW_BUILD "e017d"
#else
#define EW_BUILD "e017"
#endif
#define EW_B_API 29u /* B leans on bbhost's StageParams / page table / GX ring of this API's host only */
#define EW_PAGE "enemy_wet"
#define EW_STATUS_PAGE "status"
#define EW_STATE_FRAMES 30u  /* shader_state polling period of set overrides */
#define EW_BACKOFF_FIRST 30u
#define EW_BACKOFF_PLAIN 300u
#define EW_BACKOFF_LIFT 600u
#define EW_POLL_S 0.1        /* rain signal: 10 Hz (ground-wet's GW_POLL_S) */
#define EW_STATUS_S 0.5
#define EW_TINT 0.8f

#define HOST_HAS(api, field) ((api)->size >= offsetof(BbHostApi, field) + sizeof((api)->field))

BB_PLUGIN_EXPORT const BbPluginInfo bb_plugin_info = {
    BB_PLUGIN_API_VERSION, BB_PLUGIN_OPT_IN | BB_PLUGIN_LIVE_SWITCH, EW_NAME, "Hunter's Tempest enemy wet", EW_VERSION, "Aoyagarash",
    "Hunter's Tempest 2.0.0: enemies, their weapons and the world's objects get wet where Hunter's Tempest rains, by the ground's rule "
    "(map rain, HT rain-stop boxes, Auto timing, map meters, the ground's indoor boxes), through the game's own paint wet math; "
    "the player is kept out by its own paint images. Works with hunters_tempest_wet (its rows Wetness and Enemy wet)."};

#define EW_VIEW_CHOICES "Off|Tint|Wet"
#define EW_STRENGTH_CHOICES "Light|Medium|Heavy"
#define EW_TIMING_CHOICES "Auto|Auto fast|Full"
BB_PLUGIN_EXPORT const BbOption bb_plugin_options[] = {
    {BB_OPT_HEADING | BB_OPT_PANEL | BB_OPT_MENU, EW_PAGE, "Enemy wet", "Hunter's Tempest: wet enemies and objects.", "Enemy wet", 0, 0, NULL},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "view", "View", "Tint: the wet range in cyan.", "Wet", 0, 0, EW_VIEW_CHOICES},
    {BB_OPT_CHOICE | BB_OPT_LIVE, "strength", "Strength", "How wet they look.", "Medium", 0, 0, EW_STRENGTH_CHOICES},
    {BB_OPT_HEADING | BB_OPT_PANEL, EW_STATUS_PAGE, "Enemy status", "What the plugin sees now.", NULL, 0, 0, NULL},
    {BB_OPT_END, NULL, NULL, NULL, NULL, 0, 0, NULL}};

enum { TIMING_AUTO = 0, TIMING_FAST = 1, TIMING_FULL = 2 };
static const char* const kViews[3] = {"Off", "Tint", "Wet"};
static const char* const kStrengths[3] = {"Light", "Medium", "Heavy"};
static const char* const kTimings[3] = {"Auto", "Auto fast", "Full"};
static const float kStr[3][6] = {{0.26f, 0.051f, 0.15f, 0.60f, 0.02f, 0.05f},
                                 {0.388f, 0.051f, 0.25f, 0.70f, 0.02f, 0.10f},
                                 {0.48f, 0.051f, 0.35f, 0.78f, 0.02f, 0.15f}};

/* ---- state (main thread only: bb_plugin_image, then the host's callbacks) ---- */
static const BbHostApi* g_api;
static int g_on;
static int g_log_detail;
#define EW_LOGD(...) do { if (g_log_detail) g_api->log(__VA_ARGS__); } while (0)

enum { SLOT_WAITING = 0, SLOT_SET = 1, SLOT_REFUSED = 2, SLOT_STOPPED = 3  };
typedef struct Slot {
    char name[160];
    int entry;
    int form;
    int base;       /* ~lift rows: the plain name's slot; plain rows: -1 */
    int status;     /* SLOT_* */
    int state;      /* last shader_state seen, -1 none */
    int met;
    char why[200];  /* the patch's or the host's reason (refused) */
    char lift[17];
    uint32_t next;
    uint32_t interval;
    unsigned tries;
} Slot;
static Slot g_slot[HT_EW_ROWS];
static int g_slots;
static int g_shaders_off;
static uint32_t g_frame;
static char g_sum_sig[HT_EW_ROWS * 2 + 1];

static HtEwData g_data;
static int g_view = 2, g_strength = 1, g_timing = TIMING_AUTO;
static float g_margin_r = 0.25f, g_margin_h = 0.30f;
static float g_player_r = 0.5f, g_player_h = 1.9f;
static float g_range = 100.0f; /* ground-wet's: boxes within this distance of the eye */
static int g_guard;            /* ground-wet's: 1 = honour HT_MAP_GUARD */
static float g_edge = 0.25f;   /* ground-wet's soft box edge */
static int g_esh_i30_row = 1;
static int g_esh_edge_row = HT_GW_ROWS_EDGE_SMOOTH;
static int g_sub_index = -1;
static double g_log_s = 1.0;
static int g_data_fail_logged;
static int g_over_logged;

typedef struct Cand { float d2; int idx; } Cand;
static Cand g_cand[HT_BOX_COUNT];
static unsigned g_in_range, g_sent;

static HtGwRain g_rain;
static int g_rain_valid;
static int g_gate_cfg = 1;
static HtGwM36Gate g_m36 = {1, HT_GW_RAIN_SRC_FOFF, 1};
static int g_ew_cfg = 1;
static int g_gw_cfg = 1;
static int g_ew_row = 1;
static int g_m35_on = HT_M35_DEFAULT;
#define VIEW_EFF() (g_ew_row ? g_view : 0)
static HtGwGate g_gate;
static double g_gate_dt;
static HtEwArea g_area;
static double g_qpc_f, g_step_s, g_mono, g_real_last, g_last_poll = -1.0e9, g_last_status = -1.0e9, g_last_log = -1.0e9;
static double g_rain_s;          /* seconds of rain in a row on the current slot (information) */
static int g_poll_force = 1;
static int g_in_world_last = -1;
static int g_status_rows;
#define EW_STATUS_ROWS 12
static char g_status_val[EW_STATUS_ROWS][64];

static int g_mm_on = 1;
static int g_mm_ht = 0;          /* the HT weather: the current HT map's HT term; held outside the HT maps */
static int g_mm_ht_logged = -1;
static int g_mm_rain[HT_EW_SLOTS];
static int g_warp_on = 1;
static HtGwWarp g_warp;
static int g_warp_gap = 1;

static int g_ib_on = 1;
#define EW_PLANT_AT 59984u
typedef struct EwPlantBlock {
    float m[16];
    float eye[3];
    float valid;     /* 60060: 1 = a camera known (the last good one is kept), 0 = none: the plants keep the game's look */
} EwPlantBlock;
typedef char ew_plant_block_80[sizeof(EwPlantBlock) == 80u ? 1 : -1];
static EwPlantBlock g_plantblk;
static int g_plants = 1;         /* config plants (On; Off = no plant row: the plants keep the game's look) */
static int g_plant_fi = 1;       /* 0: the host has no frame_info - no plant rows */
static int g_plant_logged, g_plant_fail_logged;
static HtGwIbSet g_ib;           /* the file's boxes (n 0: none) */
static int g_ib_state;           /* 0 not read, 1 loaded, -1 no folder, -2 no file, -3 ignored (a check), -4 unreadable */
static int g_ib_enemy;           /* boxes with the enemy flag */
static unsigned long long g_ib_wtime = ~0ull, g_ib_fsize = ~0ull;
static int g_ib_looked;
static char g_ib_dir[600];
static HtEwIbIdx g_ib_idx[HT_EW_IB_MAXIDX];
static int g_ib_nidx, g_ib_idx_state; /* index.txt: 0 not read, 1 read, -1 missing */
static unsigned char g_ib_allowed[HT_GW_IB_NMAPS];
static uint32_t g_ib_allowed_block;
static int g_ib_allowed_known, g_ib_nallowed;
static HtEwIb g_ib_up, g_ib_gpu; /* this frame's / the GPU's (count records) */
static int g_ib_pick_idx[HT_EW_IB_MAX];
static HtIb64Pick g_ib_pk;
static unsigned g_ib_bytes;
static char g_ib_ns_map[16];
static int g_ib_written;
static int g_ib_ever;
static unsigned g_ib_inrange, g_ib_writes;
static uint32_t g_ib_gen;
static int g_ib_fail_logged;
static char g_ib_over_map[16];

static int truthy(const char* v) {
    return v && (atoi(v) != 0 || !strcmp(v, "true") || !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "True"));
}
static int same_word(const char* a, const char* b);
static int onoff(const char* v, int def) {
    char buf[16];
    size_t l;
    while (*v == ' ' || *v == '"') ++v;
    snprintf(buf, sizeof buf, "%s", v);
    l = strlen(buf);
    while (l && (buf[l - 1] == ' ' || buf[l - 1] == '"')) buf[--l] = 0;
    if (same_word(buf, "on") || same_word(buf, "true") || same_word(buf, "yes") || !strcmp(buf, "1")) return 1;
    if (same_word(buf, "off") || same_word(buf, "false") || same_word(buf, "no") || !strcmp(buf, "0")) return 0;
    return def;
}
static int same_word(const char* a, const char* b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        ++a;
        ++b;
    }
    return *a == *b;
}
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
    take = n < HT_EW_MAX_BOXES ? n : HT_EW_MAX_BOXES;
    for (k = 0; k < take; ++k) {
        const unsigned f = HT_BOX_META[g_cand[k].idx].flags;
        if (f & HT_BOX_FLAG_CUT) has_cut = 1;
        if (f & HT_BOX_FLAG_SUBTRACT) has_sub = 1;
    }
    /* A CUT box without the SUBTRACT box would show dry where the game is wet: always send it with them. */
    if (has_cut && !has_sub && g_sub_index >= 0) {
        if (take < HT_EW_MAX_BOXES) ++take;
        g_cand[take - 1].idx = g_sub_index;
        g_cand[take - 1].d2 = box_dist2(HT_BOXES[g_sub_index], at);
    }
    for (k = 0; k < take; ++k) {
        const float* b = HT_BOXES[g_cand[k].idx];
        HtEwBox* o = &g_data.box[k];
        const int sub = (HT_BOX_META[g_cand[k].idx].flags & HT_BOX_FLAG_SUBTRACT) != 0;
        o->cx = b[0];
        o->cy = b[1];
        o->cz = b[2];
        o->cos_yaw = b[3];
        o->hx = sub ? -b[4] : b[4]; /* negative half x = subtractive (ground-wet's encoding) */
        o->hy = b[5];
        o->hz = b[6];
        o->sin_yaw = b[7];
    }
    for (; k < HT_EW_MAX_BOXES; ++k) memset(&g_data.box[k], 0, sizeof(HtEwBox)); /* unused rows: zeros */
    *out_count = take;
    return n;
}
/* the boxes that hold point p (HT's dry rule, for the logs): 1 = dry there */
static int player_dry(const float p[3], int have_block, uint32_t block, int* inside_n) {
    int i, plain = 0, cut = 0, sub = 0;
    *inside_n = 0;
    for (i = 0; i < HT_BOX_COUNT; ++i) {
        unsigned f;
        if (!guard_ok(i, 1, have_block, block) || !box_inside(HT_BOXES[i], p)) continue;
        ++*inside_n;
        f = HT_BOX_META[i].flags;
        if (f & HT_BOX_FLAG_SUBTRACT) sub = 1;
        else if (f & HT_BOX_FLAG_CUT) cut = 1;
        else plain = 1;
    }
    return plain || (cut && !sub);
}

static const char* const kFormName[HT_FORM_COUNT] = {"AMD", "NVIDIA", "Intel"};
/* the form of a lift hash ht_forms.h lists (HT_FORM_*), -1 when it is not there */
static int form_of_lift(const char* h) {
    int i, f;
    for (i = 0; i < HT_FORM_LIFT_ROWS; ++i)
        for (f = 0; f < HT_FORM_COUNT; ++f)
            if (!strcmp(HT_FORM_LIFTS[i][f], h)) return f;
    return -1;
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
    for (i = 0; i < HT_EW_ROWS; ++i) {
        Slot* s = &g_slot[g_slots];
        const HtEwRow* e = &HT_EW_TABLE[i];
        if (ht_ew_is_plant_ps(e->ps) && !(g_plants && g_plant_fi)) continue;
        memset(s, 0, sizeof(*s));
        snprintf(s->name, sizeof(s->name), "%s", e->name);
        s->entry = i;
        s->form = e->lift ? form_of_lift(e->lift16) : -1;
        s->state = -1;
        s->next = 1u;
        s->interval = EW_BACKOFF_FIRST;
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
        EW_LOGD(EW_NAME ": %s: text in the %s print form; its %d ~lift row%s of the other forms stopped (never met on this device)",
                sl->name, kFormName[f], k, k == 1 ? "" : "s");
}
static const char* row_tag(const Slot* s, char* buf, size_t n) {
    const HtEwRow* e = &HT_EW_TABLE[s->entry];
    if (e->lift) snprintf(buf, n, "%s ~%.8s", e->ps, e->lift16);
    else snprintf(buf, n, "%s plain", e->ps);
    return buf;
}
static const char* mode_of(const HtEwRow* e) { return ht_ew_is_plant_ps(e->ps) ? "post, plant (frame_info)" : e->paint ? (e->glow ? "paint, glow kept" : "paint") : "post"; }
static int g_dm_ps_in, g_dm_ps_out;
static int g_esh_ps_in, g_esh_ps_out;
static int g_tb_ps_in, g_tb_ps_out;
static int g_tint_reason;
static void slot_try(Slot* sl) {
    const HtEwRow* e = &HT_EW_TABLE[sl->entry];
    const char* src = NULL;
    size_t n = 0;
    char why[200], tag[40];
    char* text;
    int r = g_api->shader_source(sl->name, &src, &n);
    if (r == 2) {
        g_shaders_off = 1;
        g_api->log(EW_NAME ": shader overrides do not apply (Shaders not HLSL, or overrides off): no wetness of enemies and objects");
        return;
    }
    if (r != 0 || !src) {
        backoff(sl, e->lift ? EW_BACKOFF_LIFT : EW_BACKOFF_PLAIN);
        return;
    }
    if (ht_sc_hold_overrides()) {
        sl->next = g_frame + EW_SC_HOLD_FRAMES;
        return;
    }
    sl->met = 1;
    if (!lift_hash_of(src, n, sl->lift)) snprintf(sl->lift, sizeof sl->lift, "?");
    if (!e->lift) {
        int i;
        int known = !strcmp(sl->lift, e->lift16);
        for (i = 0; i < g_slots && !known; ++i)
            if (g_slot[i].base == (int)(sl - g_slot) && !strcmp(HT_EW_TABLE[g_slot[i].entry].lift16, sl->lift)) known = 1;
        if (!known) EW_LOGD(EW_NAME ": %s first met as lift %s, not in the table (the plain override is made from it)", sl->name, sl->lift);
        for (i = 0; i < g_slots; ++i)
            if (g_slot[i].base == (int)(sl - g_slot)) g_slot[i].next = g_frame; /* its ~lift rows: try at once */
        forms_settle(sl, src, n);
    }
    why[0] = 0;
    text = ht_ew_is_plant_ps(e->ps) ? ht_ew_patch_plant(src, n, e->attr, e->cb, e->header, why, sizeof(why))
                                    : ht_ew_patch(src, n, e->attr, e->cb, e->header, e->paint, e->glow, why, sizeof(why));
    if (!text) {
        sl->status = SLOT_REFUSED;
        snprintf(sl->why, sizeof sl->why, "patch: %s", why);
        g_api->log(EW_NAME ": %s (%s): source %u bytes (lift %s), patch " HT_EW_PATCH_ID " (%s, %s %s) NOT applied (%s); it keeps "
                   "the game's shader", sl->name, row_tag(sl, tag, sizeof tag), (unsigned)n, sl->lift, mode_of(e), e->attr, e->cb, why);
        return;
    }
    if (ht_ew_dm_ps_row(e->ps)) {
        char pw[120];
        char* t2 = ht_ew_dm_ps(text, pw, sizeof pw);
        if (t2) {
            free(text);
            text = t2;
            ++g_dm_ps_in;
        } else {
            ++g_dm_ps_out;
            g_api->log(EW_NAME ": %s: dry pieces not added (%s); the row keeps e011's text (never dried by mark)", sl->name, pw);
        }
    }
    {
        char sw[120];
        char* t3 = ht_ew_sh_ps(text, sw, sizeof sw);
        if (t3) {
            free(text);
            text = t3;
            ++g_esh_ps_in;
        } else {
            ++g_esh_ps_out;
            g_api->log(EW_NAME ": %s: shelter pieces not added (%s); the row keeps e013's text (never dried by the shelter map)", sl->name, sw);
        }
    }
    if (!g_tint_reason) {
        char tw[120];
        char* t4 = ht_ew_tb_ps(text, tw, sizeof tw);
        if (t4) {
            free(text);
            text = t4;
            ++g_tb_ps_in;
        } else {
            ++g_tb_ps_out;
            g_api->log(EW_NAME ": %s: binary Tint pieces not added (%s); the row keeps e015's text (its Tint by reason)", sl->name, tw);
        }
    }
    if (g_m35_on && !ht35_patch(&text, 1))
        g_api->log(EW_NAME ": m35 weather geometry unavailable for %s", sl->name);
    r = g_api->shader_override(EW_NAME, sl->name, text);
    if (r != 0 || g_log_detail) g_api->log(EW_NAME ": %s (%s): source %u bytes (lift %s), patched to %u bytes (" HT_EW_PATCH_ID " %s, %s %s%s%s%s%s), "
               "shader_override -> %d", sl->name, row_tag(sl, tag, sizeof tag), (unsigned)n, sl->lift, (unsigned)strlen(text),
               mode_of(e), e->attr, e->cb, e->paint ? ", paint " : "", e->paint ? e->paint : "",
               e->paint ? (strstr(text, "\n    ht_ew_k = v") ? ", k fill" : ", NO k fill (chain not found)") : "",
               e->paint ? (strstr(text, "bool ht_ew_player_draw(uint n) {") ? (ht_ew_debug_build() ? ", B + magenta" : ", B")
                                                                             : ", NO B (params block not found: cylinder)")
                        : "",
               r);
    free(text);
    sl->status = r == 0 ? SLOT_SET : SLOT_REFUSED;
    if (r != 0) snprintf(sl->why, sizeof sl->why, "shader_override returned %d", r);
}
static const char* state_name(const Slot* s) {
    static const char* const kSt[] = {"NONE", "WAITING", "TAKEN", "REFUSED", "SHADOWED", "OFF"};
    if (s->status == SLOT_REFUSED) return "NOT PATCHED";
    if (s->status == SLOT_WAITING) return s->met ? "PATCHING" : "NOT MET";
    if (s->status == SLOT_STOPPED) return "OTHER FORM";
    return s->state >= 0 && s->state <= 5 ? kSt[s->state] : "SET";
}
static void counts(int c[5]) {
    int i;
    memset(c, 0, 5 * sizeof(int));
    for (i = 0; i < g_slots; ++i) {
        const Slot* s = &g_slot[i];
        if (s->status == SLOT_REFUSED) ++c[1];
        else if (s->status == SLOT_WAITING) ++c[3];
        else if (s->status == SLOT_STOPPED) ++c[4];
        else if (s->state == BB_SHADER_TAKEN) ++c[0];
        else if (s->state == BB_SHADER_REFUSED || s->state == BB_SHADER_SHADOWED || s->state == BB_SHADER_OFF) ++c[1];
        else ++c[2];
    }
}
/* the summary: one line of counts, then one line per pixel shader with each of its names' state (and why) */
static void summary_lines(int force) {
    char sig[HT_EW_ROWS * 2 + 1];
    int c[5], i;
    for (i = 0; i < g_slots; ++i) {
        sig[2 * i] = (char)('a' + g_slot[i].status);
        sig[2 * i + 1] = (char)('a' + 1 + g_slot[i].state + (g_slot[i].met ? 10 : 0));
    }
    sig[2 * g_slots] = 0;
    if (!force && !strcmp(sig, g_sum_sig)) return;
    memcpy(g_sum_sig, sig, sizeof sig);
    counts(c);
    EW_LOGD(EW_NAME ": overrides of %d names (%d PS, %d lifts): %d taken, %d refused, %d set and waiting, %d shader not met yet, "
               "%d of another print form (stopped)", g_slots, HT_EW_PS_COUNT, HT_EW_LIFTS, c[0], c[1], c[2], c[3], c[4]);
    for (i = 0; i < g_slots;) {
        char buf[1200];
        size_t at = 0;
        const char* ps = HT_EW_TABLE[g_slot[i].entry].ps;
        const HtEwRow* e = &HT_EW_TABLE[g_slot[i].entry];
        buf[0] = 0;
        for (; i < g_slots && !strcmp(HT_EW_TABLE[g_slot[i].entry].ps, ps) && at + 260 < sizeof buf; ++i) {
            const Slot* s = &g_slot[i];
            const HtEwRow* r = &HT_EW_TABLE[s->entry];
            char nm[24];
            if (r->lift) snprintf(nm, sizeof nm, "~%.8s", r->lift16);
            else snprintf(nm, sizeof nm, "plain(%s)", s->met ? s->lift : "-");
            at += (size_t)snprintf(buf + at, sizeof buf - at, "%s%s %s%s%s%s", at ? ", " : "", nm, state_name(s), s->why[0] ? " (" : "",
                                   s->why[0] ? s->why : "", s->why[0] ? ")" : "");
        }
        EW_LOGD(EW_NAME ": overrides %s (%s): %s", ps, mode_of(e), buf);
    }
}
static void shaders_poll(void) {
    int i;
    if (g_shaders_off || !g_api->shader_source || !g_api->shader_override) return;
    for (i = 0; i < g_slots; ++i) {
        Slot* s = &g_slot[i];
        if (s->status != SLOT_WAITING) continue;
        if (s->base >= 0 && !g_slot[s->base].met) continue; /* ~lift row: dormant until its plain name is met */
        if ((int32_t)(g_frame - s->next) < 0) continue;
        slot_try(s);
        if (g_shaders_off) return;
    }
    if (g_frame % EW_STATE_FRAMES == 1u && g_api->shader_state) {
        for (i = 0; i < g_slots; ++i) {
            Slot* s = &g_slot[i];
            char why[200], tag[40];
            int st;
            if (s->status != SLOT_SET) continue;
            why[0] = 0;
            st = g_api->shader_state(EW_NAME, s->name, why, sizeof(why));
            if (st != s->state) {
                s->state = st;
                if (st == BB_SHADER_REFUSED || st == BB_SHADER_SHADOWED || st == BB_SHADER_OFF)
                    snprintf(s->why, sizeof s->why, "host: %s", why[0] ? why : "-");
                else if (st == BB_SHADER_TAKEN && why[0])
                    snprintf(s->why, sizeof s->why, "host: %s", why);
                else
                    s->why[0] = 0;
                if (g_log_detail || st >= BB_SHADER_REFUSED) g_api->log(EW_NAME ": %s (%s): override state %s%s%s", s->name, row_tag(s, tag, sizeof tag), state_name(s),
                           why[0] ? ": " : "", why);
            }
        }
    }
    if (g_frame % EW_STATE_FRAMES == 1u) summary_lines(0);
}

/* ---- rain (ground-wet's signal, 10 Hz) ---- */
static int flag_cb(uint32_t id, int* value, void* user) {
    (void)user;
    return g_api->event_flag_get ? g_api->event_flag_get(id, value) : 1;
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
    EW_LOGD(EW_NAME ": item gate: %s", t);
}
static const char* cfgv(const char* key) {
    char k[96];
    const char* v;
    snprintf(k, sizeof k, "%s.%s", EW_NAME, key);
    v = g_api->config(k);
    if (v && v[0]) return v;
    snprintf(k, sizeof k, "%s.%s", EW_OLDNAME, key);
    return g_api->config(k);
}
static const char* ground_cfg(const char* key) {
    char k[96];
    const char* v;
    snprintf(k, sizeof k, "%s.%s", EW_GROUND, key);
    v = g_api->config(k);
    if (v && v[0]) return v;
    snprintf(k, sizeof k, "%s.%s", EW_GROUND_OLD, key);
    return g_api->config(k);
}
static void set_timing(int i, const char* why);
static void ground_rows(const char* why) {
    const char* v = ground_cfg("wetness");
    int fast, ew = 1, gw = 1;
    if (!v || !v[0]) v = ground_cfg("look");
    fast = v && !strcmp(v, "Auto fast");
    set_timing(fast ? TIMING_FAST : TIMING_AUTO, why);
    v = ground_cfg("enemy_wet");
    if (v && v[0]) ew = ht_gw_warp_onoff(v, 1);
    v = ground_cfg("ground_wet_on");
    if (v && v[0]) gw = ht_gw_rows_gw(v, 1);
    if (ew != g_ew_cfg) {
        g_ew_cfg = ew;
        EW_LOGD(EW_NAME ": ground row Enemy wet %s (%s)", ew ? "On" : "Off", why);
    }
    if (gw != g_gw_cfg) {
        g_gw_cfg = gw;
        EW_LOGD(EW_NAME ": ground row Ground wet %s (%s)", gw ? "On" : "Off", why);
    }
    if ((ew && gw) != g_ew_row) {
        g_ew_row = ew && gw;
        EW_LOGD(EW_NAME ": enemy wetness %s (%s): Ground wet %s, Enemy wet %s - view %s", g_ew_row ? "On" : "Off", why,
                   gw ? "On" : "Off", ew ? "On" : "Off",
                   g_ew_row ? kViews[g_view] : "Off (as Enemy wet Off: enemies, objects and plants keep the game's look)");
    }
    {
        int i30 = 1;
        v = ground_cfg("incidence30");
        if (v && v[0]) i30 = ht_gw_rows_i30(v, 1);
        if (i30 != g_esh_i30_row) {
            g_esh_i30_row = i30;
            EW_LOGD(EW_NAME ": ground row Incidence 15 %s (%s): %s", i30 ? "On" : "Off", why,
                       i30 ? "HT box dryness x (1 - smoothstep(0.25, 0.75, open30)) for enemies, objects and plants" : "i30 0 (S2's output)");
        }
    }
    {
        int e = HT_GW_ROWS_EDGE_SMOOTH;
        v = ground_cfg("shelter_edge");
        if (v && v[0]) e = ht_gw_rows_edge(v, HT_GW_ROWS_EDGE_SMOOTH);
        if (e != g_esh_edge_row) {
            g_esh_edge_row = e;
            EW_LOGD(EW_NAME ": ground row Room edge %s (%s): own-cell rule strength %d at 7592", e ? "Off" : "Smooth", why, e ? 0 : 1);
        }
    }
}
static void rain_poll(int have_block, uint32_t block, double dt) {
    HtGwRain r;
    char diff[256], terms[256];
    ground_rows("ground row");
    ht_gw_rain_eval(&r, have_block, block, flag_cb, stone_cb, NULL);
    ht_gw_gate_apply(&g_gate, &r, dt, flag_cb, sp_cb, NULL);
    ht_gw_m36_gate_apply(&g_m36, &r, flag_cb, NULL);
    gate_log(&r);
    ht_gw_rain_terms(&r, terms, (int)sizeof(terms));
    if (!g_rain_valid) {
        EW_LOGD(EW_NAME ": rain %s at %s (block %s0x%08x): first read | %s", r.rain ? "ON" : "OFF",
                   have_block ? ht_gw_slot_name(ht_gw_slot_of(block)) : "no player", have_block ? "" : "none ", r.block, terms);
    } else {
        ht_gw_rain_diff(&g_rain, &r, diff, (int)sizeof(diff));
        if (diff[0] || r.rain != g_rain.rain)
            EW_LOGD(EW_NAME ": rain %s at %s (block %s0x%08x): %s | %s",
                       r.rain != g_rain.rain ? (r.rain ? "ON" : "OFF") : (r.rain ? "stays ON" : "stays OFF"),
                       have_block ? ht_gw_slot_name(ht_gw_slot_of(block)) : "no player", have_block ? "" : "none ", r.block,
                       diff[0] ? diff : "-", terms);
    }
    if (g_rain_valid && r.rain != g_rain.rain) g_rain_s = 0.0;
    g_rain = r;
    g_rain_valid = 1;
}

/* ---- the area wetness W ---- */
static double area_rate(void) { return g_timing == TIMING_FAST ? HT_EW_FAST : 1.0; }
static double area_W(void) {
    if (g_timing == TIMING_FULL) return g_rain.rain ? 1.0 : 0.0;
    return ht_ew_area_now(&g_area);
}
static void enter_area(int slot, const char* why) {
    double before, away;
    if (slot == g_area.cur) return;
    before = g_area.seen[slot] ? g_area.W[slot] : 0.0;
    away = ht_ew_area_enter(&g_area, slot, area_rate());
    g_rain_s = 0.0;
    EW_LOGD(EW_NAME ": area %s (%s): %s, W %.3f -> %.3f (in-world clock %.1f s, timing %s)", ht_gw_slot_name(slot), why,
               away < 0.0 ? "first visit, starts dry" : g_mm_on ? "back (map meters: it kept running)" : "back, the time away dried in closed form",
               before, ht_ew_area_now(&g_area), g_area.t, kTimings[g_timing]);
    if (away > 0.0) EW_LOGD(EW_NAME ": area %s: %.1f s away in the world", ht_gw_slot_name(slot), away);
    if (away >= 0.0 && g_mm_on)
        EW_LOGD(EW_NAME ": area %s: kept running while away (map meters, HT weather %s)", ht_gw_slot_name(slot), g_mm_ht ? "rain" : "dry");
}

static void mm_rain(void) {
    if (g_rain.have_block && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS) g_mm_ht = g_rain.ht ? 1 : 0;
    if (g_mm_ht != g_mm_ht_logged) {
        EW_LOGD(EW_NAME ": map meters: HT weather %s (%s) - every HT map's slot runs on it, the current slot on its own signal",
                   g_mm_ht ? "rain" : "dry", g_rain.have_block && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS ? ht_gw_slot_name(g_rain.map) :
                   "held: the block is not an HT map");
        g_mm_ht_logged = g_mm_ht;
    }
    ht_ew_seam_rains(g_area.cur, g_rain.rain, g_mm_ht, g_rain.test, g_mm_rain);
}

static const char* ib_state_text(void) {
    switch (g_ib_state) {
    case 1: return g_ib.crc_given ? "loaded (crc32 ok)" : "loaded (no CRC check)";
    case -1: return "no data folder";
    case -2: return "no file";
    case -3: return "ignored (a check failed)";
    case -4: return "unreadable";
    default: return g_ib_on ? "not read" : "Off (not read)";
    }
}
static void ib_dir_init(void) {
    const char* d = g_api->data_dir ? g_api->data_dir() : NULL;
    g_ib_dir[0] = 0;
    if (d && d[0] && strlen(d) < sizeof g_ib_dir - 64) {
        const size_t l = strlen(d);
        snprintf(g_ib_dir, sizeof g_ib_dir, "%s%splugins\\" HT_EW_IB_GROUND "\\shelter\\", d, (d[l - 1] == '\\' || d[l - 1] == '/') ? "" : "\\");
    }
}
/* index.txt of the same folder, once (ground-wet's sh_read_index) */
static void ib_read_index(void) {
    char path[700];
    FILE* f;
    char* buf;
    long n;
    if (g_ib_idx_state) return;
    g_ib_idx_state = -1;
    if (!g_ib_dir[0]) return;
    snprintf(path, sizeof path, "%sindex.txt", g_ib_dir);
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    if (!f) {
        g_api->log(EW_NAME ": indoor boxes: no %s - the current map's boxes only", path);
        return;
    }
    buf = NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && n < (1L << 20) && fseek(f, 0, SEEK_SET) == 0 && (buf = (char*)malloc((size_t)n + 1u)) != NULL &&
        fread(buf, 1, (size_t)n, f) == (size_t)n) {
        g_ib_nidx = ht_ew_ib_index_parse(buf, (size_t)n, g_ib_idx);
        g_ib_idx_state = 1;
        EW_LOGD(EW_NAME ": indoor boxes: index.txt in %s: %d maps (the neighbours' boxes count too, as the ground's)", g_ib_dir, g_ib_nidx);
    } else {
        g_api->log(EW_NAME ": indoor boxes: cannot read %s - the current map's boxes only", path);
    }
    free(buf);
    fclose(f);
}
static void ib_read(const char* why) {
    char path[700], fails[200];
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long wt, sz;
    FILE* f;
    char* buf;
    HtGwIbSet s;
    int bad = 0;
    if (!g_ib_on) return;
    if (!g_ib_dir[0]) {
        if (g_ib_state != -1) g_api->log(EW_NAME ": indoor boxes: the host gave no data folder - none (count 0, e008's output)");
        g_ib_state = -1;
        return;
    }
    snprintf(path, sizeof path, "%s%s", g_ib_dir, HT_GW_IB_FILE);
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (!g_ib_looked || g_ib_state != -2) g_api->log(EW_NAME ": indoor boxes (%s): no %s - none (count 0, e008's output)", why, path);
        ht_gw_ib_free(&g_ib);
        g_ib_enemy = 0;
        g_ib_state = -2;
        g_ib_looked = 1;
        g_ib_wtime = g_ib_fsize = ~0ull;
        return;
    }
    wt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (g_ib_looked && wt == g_ib_wtime && sz == g_ib_fsize) return;
    g_ib_looked = 1;
    g_ib_wtime = wt;
    g_ib_fsize = sz;
    ht_gw_ib_free(&g_ib);
    g_ib_enemy = 0;
    if (sz > HT_GW_IB_MAX_FILE) {
        g_ib_state = -3;
        g_api->log(EW_NAME ": indoor boxes (%s): %s ignored (%llu bytes, over %u) - none (count 0, e008's output)", why, path, sz, HT_GW_IB_MAX_FILE);
        return;
    }
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    buf = f ? (char*)malloc((size_t)sz + 1u) : NULL;
    if (!f || !buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        if (f) fclose(f);
        free(buf);
        g_ib_state = -4;
        g_ib_wtime = g_ib_fsize = ~0ull; /* try again at the next load */
        g_api->log(EW_NAME ": indoor boxes (%s): cannot read %s - none (count 0)", why, path);
        return;
    }
    fclose(f);
    buf[sz] = 0;
    if (ht_gw_ib_parse(buf, (size_t)sz, &s, &bad, fails, sizeof fails) != 0) {
        free(buf);
        g_ib_state = -3;
        g_api->log(EW_NAME ": indoor boxes (%s): %s ignored (line %d: %s) - none (count 0, e008's output)", why, path, bad, fails);
        return;
    }
    free(buf);
    g_ib = s;
    g_ib_state = 1;
    g_ib_enemy = ht_ew_ib_with_flag(&g_ib, HT_EW_IB_FLAG);
    g_ib_allowed_known = 0;
    g_ib_over_map[0] = 0;
    EW_LOGD(EW_NAME ": indoor boxes (%s): %s loaded: %d boxes, %d with the enemy flag 2, crc32 %08x %s", why, path, g_ib.n, g_ib_enemy, g_ib.crc,
               g_ib.crc_given ? "ok" : "not given (crc32 -): no CRC check");
    ib_read_index();
}
static void ib_maps_for(uint32_t block) {
    if (g_ib_allowed_known && block == g_ib_allowed_block) return;
    g_ib_allowed_block = block;
    g_ib_allowed_known = 1;
    g_ib_nallowed = ht_ew_ib_allowed(block, g_ib_idx_state > 0 ? g_ib_idx : NULL, g_ib_idx_state > 0 ? g_ib_nidx : 0, g_ib_allowed);
}
static void ib_frame(int have_at, const float at[3], const HtIb64View* view, int have_block, uint32_t block) {
    unsigned sent = 0;
    uint32_t bytes;
    g_ib_inrange = 0;
    memset(&g_ib_up, 0, sizeof g_ib_up);
    memset(&g_ib_pk, 0, sizeof g_ib_pk);
    if (g_ib_on && g_ib_state == 1 && g_ib_enemy > 0 && have_at && have_block) {
        ib_maps_for(block);
        if (g_ib_nallowed) {
            g_ib_inrange = ht_ib64_pick(&g_ib, at, view, g_ib_allowed, HT_GW_IB_RANGE, HT_EW_IB_FLAG, HT_EW_IB_MAX, &g_ib_up, &g_ib_pk);
            sent = g_ib_pk.sent;
            memcpy(g_ib_pick_idx, g_ib_pk.order, sizeof g_ib_pick_idx);
            if (g_ib_pk.not_sent) {
                char m[16];
                ht_ew_ib_mapname(block, m);
                if (strcmp(m, g_ib_ns_map) != 0) {
                    snprintf(g_ib_ns_map, sizeof g_ib_ns_map, "%s", m);
                    EW_LOGD(EW_NAME ": indoor boxes: %u in range within %.0f m of the eye in %s: %u sent, not sent %u (%u past %u boxes, %u past the "
                               "%u-byte budget; the first left out %s); %u in view, %u tiny / under-the-eye auto boxes (logged once per map)",
                               g_ib_inrange, (double)HT_GW_IB_RANGE, m, sent, g_ib_pk.not_sent, g_ib_pk.over_max, HT_EW_IB_MAX, g_ib_pk.over_pool,
                               HT_IB64_BYTES, g_ib_pk.first_out >= 0 && g_ib_pk.first_out < g_ib.n ? g_ib.box[g_ib_pk.first_out].id : "-",
                               g_ib_pk.in_view, g_ib_pk.low);
                }
            }
        }
    }
    if (!sent) memset(g_ib_pick_idx, 0xff, sizeof g_ib_pick_idx);
    g_ib_up.count = sent;
    g_ib_up.layout = HT_EW_IB_LAYOUT;
    g_ib_up.flag = HT_EW_IB_FLAG | (sent ? g_ib_pk.planes << HT_IB64_NPH_SHIFT : 0u);
    if (!g_ib_ever && sent == 0) return;
    bytes = ht_ib64_region_bytes(&g_ib_up);
    if (g_ib_written && g_ib_gpu.count == sent && bytes == g_ib_bytes && memcmp(g_ib_gpu.w, g_ib_up.w, bytes - 16u) == 0) return;
    g_ib_up.gen = g_ib_gen + 1u;
    if (g_api->shader_data(EW_NAME, HT_EW_IB_AT, &g_ib_up, bytes) != 0) {
        if (!g_ib_fail_logged) g_api->log(EW_NAME ": indoor boxes: shader_data refused %u bytes at %u", (unsigned)bytes, HT_EW_IB_AT);
        g_ib_fail_logged = 1;
        g_ib_written = 0;
        return;
    }
    g_ib_gen = g_ib_up.gen;
    g_ib_gpu = g_ib_up;
    g_ib_bytes = bytes;
    g_ib_written = 1;
    g_ib_ever = 1;
    ++g_ib_writes;
}
static void ib_clear(void) {
    if (g_ib_ever) {
        HtEwIb z;
        memset(&z, 0, sizeof z);
        z.layout = HT_EW_IB_LAYOUT;
        z.flag = HT_EW_IB_FLAG;
        z.gen = ++g_ib_gen;
        g_api->shader_data(EW_NAME, HT_EW_IB_AT, &z, 16u);
    }
    memset(&g_ib_gpu, 0, sizeof g_ib_gpu);
    g_ib_written = 0;
    g_ib_ever = 0;
    g_ib_bytes = 0;
}
/* the indoor boxes of `p` with the enemy flag (the current map and its neighbours): how many hold it fully (ib 1), the ids */
static int ib_holding(const float p[3], char* ids, size_t n) {
    int i, c = 0;
    size_t at = 0;
    if (n) ids[0] = 0;
    if (g_ib_state != 1 || !g_ib_allowed_known) return 0;
    for (i = 0; i < g_ib.n; ++i) {
        HtGwIbRec r;
        const HtGwIbBox* b = &g_ib.box[i];
        if (!(b->flags & HT_EW_IB_FLAG) || !g_ib_allowed[b->map]) continue;
        ht_gw_ib_record(b, &r);
        if (ht_gw_ib_dry(&r, 1u, p) < 1.0f) continue;
        if (c < 6 && at < n) {
            const int k = snprintf(ids + at, n - at, "%s%s", c ? " " : "", b->id);
            at = k < 0 ? at : (at + (size_t)k < n ? at + (size_t)k : n - 1);
        }
        ++c;
    }
    return c;
}
static void e010_log_second(int rp, const float pos[3]) {
    char ids[300], pin[160];
    size_t il = 0;
    unsigned k;
    int npin = 0;
    float head[3] = {0.0f, 0.0f, 0.0f};
    ids[0] = pin[0] = 0;
    for (k = 0; k < g_ib_up.count && k < 8u; ++k) {
        const int j = g_ib_pick_idx[k];
        if (j < 0 || j >= g_ib.n) break;
        il += (size_t)snprintf(ids + il, il < sizeof ids ? sizeof ids - il : 0, "%s%s", k ? " " : "", g_ib.box[j].id);
        if (il >= sizeof ids) il = sizeof ids - 1;
    }
    if (g_ib_up.count > 8u) {
        il += (size_t)snprintf(ids + il, il < sizeof ids ? sizeof ids - il : 0, " +%u", g_ib_up.count - 8u);
        if (il >= sizeof ids) il = sizeof ids - 1;
    }
    if (rp == 0) {
        head[0] = pos[0];
        head[1] = pos[1] + 1.0f;
        head[2] = pos[2];
        npin = ib_holding(head, pin, sizeof pin);
    }
    EW_LOGD(EW_NAME ": 1s e010: map meters %s (HT weather %s) W m24_00 %.3f m28_00 %.3f | indoor boxes %s, file %s | sent %u of %u in range within "
               "%.0f m (maps %d), not sent %u (past %u boxes %u, past the bytes %u), %u in view%s, %u low (%u sent), %u with planes, %u bytes, "
               "written %u times | first: %s | player in %d indoor box(es)%s%s, indoor dryness there %.2f",
               g_mm_on ? "On" : "Off", g_mm_ht ? "rain" : "dry", g_area.seen[3] ? g_area.W[3] : 0.0, g_area.seen[8] ? g_area.W[8] : 0.0,
               g_ib_on ? "On" : "Off", ib_state_text(), g_ib_up.count, g_ib_inrange, (double)HT_GW_IB_RANGE, g_ib_nallowed, g_ib_pk.not_sent,
               HT_EW_IB_MAX, g_ib_pk.over_max, g_ib_pk.over_pool, g_ib_pk.in_view, g_ib_pk.view_used ? "" : " (no camera matrix: by distance)",
               g_ib_pk.low, g_ib_pk.low_sent, g_ib_pk.planes, g_ib_up.count ? 16u + g_ib_pk.bytes : 0u, g_ib_writes,
               il ? ids : "-", npin, npin ? ": " : "", pin,
               rp == 0 ? (double)ht_ib64_dry(&g_ib_up, head) : 0.0);
}

static void warp_poll(int rp, const float pos[3], double dt) {
    double jump = 0.0;
    if (!g_warp_on || !ht_gw_warp_step(&g_warp, g_warp_gap, dt, rp == 0, pos, g_area.cur, &jump)) return;
    g_warp.jto = g_area.cur;
    ht_ew_seam_dry(&g_area);
    g_rain_s = 0.0;
    EW_LOGD(EW_NAME ": warp (jump %.1f m, from %s to %s): all map meters reset to dry", jump,
               g_warp.jfrom >= 0 ? ht_gw_slot_name(g_warp.jfrom) : "-", g_area.cur >= 0 ? ht_gw_slot_name(g_area.cur) : "-");
    if (g_warp.jgap)
        EW_LOGD(EW_NAME ": warp: found by the position gap (%.1f s without a position; no world load armed it)", g_warp.last_gap);
}

static void dm_read(const char* why);
static void esh_load_for(uint32_t block, const char* why);
static void on_world_load(uint32_t block, void* user) {
    (void)user;
    if (!g_on) return;
    EW_LOGD(EW_NAME ": world load (block 0x%08x)", block);
    if (g_warp_on) ht_gw_warp_load(&g_warp, g_area.cur);
    enter_area(ht_gw_slot_of(block), "world load");
    g_poll_force = 1;
    ht_gw_gate_open(&g_gate, "world load");
    if (g_gate.event) EW_LOGD(EW_NAME ": item gate: open again (world load)");
    ib_read("world load");
    dm_read("world load");
    esh_load_for(block, "world load");
}

/* ---- status page ---- */
static void status_init(void) {
    static const BbOption rows[EW_STATUS_ROWS] = {
        {BB_OPT_INFO, "rain", "Rain here", "HT rain and the area W.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "area", "Area / timing", "Area slot and timing.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "boxes", "Boxes", "HT boxes sent / in range.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "player", "Player", "In an HT box? (dry there)", "-", 0, 0, NULL},
        {BB_OPT_INFO, "shaders", "Overrides", "Taken / refused shaders.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "player_b", "Player images", "The player's paint images.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "meters", "Map meters", "Wetness across map seams.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "indoor", "Indoor boxes", "The ground's indoor boxes, up to 64.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "warp", "Warp reset", "A warp: all maps dry.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "dry", "Dry enemies", "Enemies in dry_enemies.txt.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "shelter", "Shelter map", "The ground's shelter files.", "-", 0, 0, NULL},
        {BB_OPT_INFO, "tint", "Tint colours", "View Tint: dry white, wet cyan.", "-", 0, 0, NULL},
    };
    if (!HOST_HAS(g_api, panel_rows) || !g_api->panel_rows) return;
    g_status_rows = g_api->panel_rows(EW_NAME, EW_STATUS_PAGE, rows, sizeof(rows) / sizeof(rows[0])) == 0;
    if (!g_status_rows) g_api->log(EW_NAME ": panel_rows for the Status page refused; the menu shows no status");
}
static int g_pl_dry, g_pl_inside;

static int g_b_host;
static HtEwPlCfg g_b_cfg;
static HtEwPl g_b_sent;
static int g_b_force = 1;        /* write the region at the next frame (switch on, first frame) */
static uint32_t g_b_gen;
static char g_b_why[96];
static char g_b_why_logged[96];
#define EW_CHR_MAX 1024
static BbChr g_chr[EW_CHR_MAX];
static int b_read(uint64_t addr, void* out, size_t n, void* user) {
    (void)user;
    return g_api->read(addr, out, n);
}
static void b_init(void) {
    const BbHostApi* a = g_api;
    int is109 = 0;
    g_b_host = 0;
    if (a->version == EW_B_API && HOST_HAS(a, chr_list) && a->chr_list && a->read && a->guest_addr && a->eboot_is_109) {
        is109 = a->eboot_is_109();
        if (is109) {
            g_b_cfg.vt_holder = a->guest_addr(HT_EW_VT_HOLDER + HT_EW_BN_BASE);
            g_b_cfg.vt_set = a->guest_addr(HT_EW_VT_SET + HT_EW_BN_BASE);
            g_b_cfg.vt_copy = a->guest_addr(HT_EW_VT_COPY + HT_EW_BN_BASE);
            g_b_cfg.vt_srv = a->guest_addr(HT_EW_VT_SRV + HT_EW_BN_BASE);
            g_b_host = g_b_cfg.vt_holder && g_b_cfg.vt_set && g_b_cfg.vt_copy && g_b_cfg.vt_srv;
        }
    }
    if (g_log_detail) a->log(EW_NAME ": B (player paint images): host API %u (B needs %u), eboot 1.09 %d, vtables holder 0x%llx set 0x%llx copy 0x%llx "
           "srv 0x%llx: %s", a->version, EW_B_API, is109, (unsigned long long)g_b_cfg.vt_holder, (unsigned long long)g_b_cfg.vt_set,
           (unsigned long long)g_b_cfg.vt_copy, (unsigned long long)g_b_cfg.vt_srv,
           g_b_host ? "B can run (the 13 Bloody PS use it once the list has an image)" : "B off: the 13 Bloody PS keep the cylinder");
}
static void b_log_list(const HtEwPl* p, const HtEwPlEntry* e, unsigned n, const HtEwPlStat* st) {
    unsigned i;
    EW_LOGD(EW_NAME ": B list gen %u: %u images, active %u | walk: parts 0x%llx, holders %u (bad %u), sets bad %u, not made %u, "
               "width <= 1 %u, copies %u (bad %u), srv bad %u, T# dropped %u, duplicates %u, over 32 %u", p->gen, p->count, p->active,
               (unsigned long long)st->parts, st->holders, st->bad_holder, st->bad_set, st->not_made, st->bad_width, st->copies,
               st->bad_copy, st->bad_srv, st->bad_tsharp, st->dup, st->over);
    for (i = 0; i < n; i += 4) {
        char buf[640];
        size_t at = 0;
        unsigned k;
        buf[0] = 0;
        for (k = i; k < n && k < i + 4; ++k)
            at += (size_t)snprintf(buf + at, sizeof buf - at, "%s[slot %u %s base 0x%llx %ux%u T# %08x %08x]", k > i ? " " : "",
                                   e[k].slot, e[k].gloss ? "gloss" : "colour", (unsigned long long)e[k].base, e[k].width, e[k].height,
                                   e[k].w0, e[k].w1);
        EW_LOGD(EW_NAME ": B list gen %u images %u-%u: %s", p->gen, i, k - 1, buf);
    }
}
static void b_frame(void) {
    HtEwPlEntry e[HT_EW_PL_KEEP];
    HtEwPlStat st;
    HtEwPl p;
    unsigned n = 0, i;
    memset(&st, 0, sizeof st);
    memset(&p, 0, sizeof p);
    g_b_why[0] = 0;
    if (!g_b_host) {
        snprintf(g_b_why, sizeof g_b_why, "not on this host / eboot");
    } else {
        size_t count = 0;
        uint64_t ins = 0;
        if (g_api->chr_list(g_chr, EW_CHR_MAX, &count) != 0) {
            snprintf(g_b_why, sizeof g_b_why, "no world (chr_list)");
        } else {
            const size_t m = count < EW_CHR_MAX ? count : EW_CHR_MAX;
            size_t k;
            for (k = 0; k < m; ++k)
                if (g_chr[k].is_player == 1 && g_chr[k].ins) {
                    ins = (uint64_t)(uintptr_t)g_chr[k].ins;
                    break;
                }
            if (!ins) snprintf(g_b_why, sizeof g_b_why, "no is_player 1 in chr_list (%u)", (unsigned)count);
        }
        if (ins) {
            n = ht_ew_player_walk(&g_b_cfg, ins, b_read, NULL, e, &st);
            if (st.no_parts) snprintf(g_b_why, sizeof g_b_why, "player 0x%llx: no parts box at +0x4d0", (unsigned long long)ins);
            else if (!n) snprintf(g_b_why, sizeof g_b_why, "player 0x%llx: no paint image passed the checks", (unsigned long long)ins);
        }
    }
    p.count = n;
    p.active = (g_b_host && n >= 1u) ? 1u : 0u;
    p.layout = HT_EW_PL_LAYOUT;
    for (i = 0; i < n; ++i) {
        p.t[i][0] = e[i].w0;
        p.t[i][1] = e[i].w1;
    }
    p.gen = g_b_sent.gen;
    if (g_b_force || memcmp(&p, &g_b_sent, sizeof p) != 0) {
        const int changed = memcmp(&p, &g_b_sent, sizeof p) != 0 || g_b_gen == 0u;
        p.gen = ++g_b_gen;
        if (g_api->shader_data(EW_NAME, HT_EW_PL_AT, &p, (uint32_t)sizeof p) == 0) {
            g_b_sent = p;
            g_b_force = 0;
        }
        if (changed) b_log_list(&p, e, n, &st);
    }
    if (strcmp(g_b_why, g_b_why_logged) != 0) {
        if (g_b_why[0]) EW_LOGD(EW_NAME ": B: the list is empty (%s): the 13 Bloody PS keep the cylinder", g_b_why);
        memcpy(g_b_why_logged, g_b_why, sizeof g_b_why);
    }
}
static void b_clear(void) { /* switched off: the region says nothing (count 0, active 0) */
    HtEwPl z;
    memset(&z, 0, sizeof z);
    z.layout = HT_EW_PL_LAYOUT;
    g_api->shader_data(EW_NAME, HT_EW_PL_AT, &z, (uint32_t)sizeof z);
    z.gen = g_b_sent.gen;
    g_b_sent = z;
    g_b_force = 1;
    g_b_why_logged[0] = 0;
}

typedef struct DmVs {
    const char* name;
    int status, state, met;
    uint32_t next, interval;
    char why[200];
} DmVs;
static DmVs g_dmvs[2] = {{HT_EW_DM_VS, SLOT_WAITING, -1, 0, 1u, EW_BACKOFF_FIRST, ""},
                         {HT_EW_DM_VS "~" HT_EW_DM_VS_LIFT, SLOT_WAITING, -1, 0, 1u, EW_BACKOFF_FIRST, ""}};
static HtEwDmSet g_dm_set;       /* the file's targets */
static int g_dm_state;           /* 0 not read, 1 loaded (>= 1 target), -1 no data folder, -2 no file, -3 ignored (a bad line), -4 unreadable, -5 no target */
static int g_dm_bad_line;
static char g_dm_bad_why[120];
static unsigned long long g_dm_wtime = ~0ull, g_dm_fsize = ~0ull;
static int g_dm_looked;
static char g_dm_path[700];
static HtEwDm g_dm_up, g_dm_gpu; /* this frame's / the GPU's (count records) */
static uint32_t g_dm_gen;
static int g_dm_written, g_dm_ever, g_dm_fail_logged, g_dm_chr_fail;
static unsigned g_dm_bytes, g_dm_over, g_dm_writes, g_dm_here;
static BbChr g_dm_chr[EW_CHR_MAX];

static void dm_vs_try(DmVs* v) {
    const char* src = NULL;
    size_t n = 0;
    char why[200];
    char* text;
    int r = g_api->shader_source(v->name, &src, &n);
    if (r == 2) {
        v->status = SLOT_REFUSED;
        snprintf(v->why, sizeof v->why, "overrides do not apply");
        return;
    }
    if (r != 0 || !src) {
        v->next = g_frame + v->interval;
        v->interval = v->interval * 2u > EW_BACKOFF_LIFT ? EW_BACKOFF_LIFT : v->interval * 2u;
        return;
    }
    if (ht_sc_hold_overrides()) {
        v->next = g_frame + EW_SC_HOLD_FRAMES;
        return;
    }
    if (!g_dmvs[0].met && !g_dmvs[1].met) {
        const int f = form_of_text(src, n);
        if (f != HT_FORM_AMD && g_dmvs[1].status == SLOT_WAITING) {
            g_dmvs[1].status = SLOT_STOPPED;
            EW_LOGD(EW_NAME ": dry mark " HT_EW_DM_ID ": %s: text in the %s print form; its ~lift row of the AMD form stopped (never met "
                    "on this device)", v->name, kFormName[f]);
        }
    }
    v->met = 1;
    why[0] = 0;
    text = ht_ew_dm_vs(src, n, why, sizeof why);
    if (!text) {
        v->status = SLOT_REFUSED;
        snprintf(v->why, sizeof v->why, "mark: %s", why);
        g_api->log(EW_NAME ": dry mark " HT_EW_DM_ID ": %s: source %u bytes, NOT patched (%s); the VS keeps the game's own (no draw is "
                   "marked: e011's look)", v->name, (unsigned)n, why);
        return;
    }
    r = g_api->shader_override(EW_NAME, v->name, text);
    if (r != 0 || g_log_detail) g_api->log(EW_NAME ": dry mark " HT_EW_DM_ID ": %s: source %u bytes, patched to %u bytes (%s), shader_override -> %d", v->name, (unsigned)n,
               (unsigned)strlen(text), why, r);
    free(text);
    v->status = r == 0 ? SLOT_SET : SLOT_REFUSED;
    if (r != 0) snprintf(v->why, sizeof v->why, "shader_override returned %d", r);
}
static void dm_vs_poll(void) {
    int i;
    if (g_shaders_off || !g_api->shader_source || !g_api->shader_override) return;
    for (i = 0; i < 2; ++i) {
        DmVs* v = &g_dmvs[i];
        if (v->status == SLOT_WAITING && (int32_t)(g_frame - v->next) >= 0) dm_vs_try(v);
        if (v->status == SLOT_SET && g_frame % EW_STATE_FRAMES == 1u && g_api->shader_state) {
            char why[200];
            int st;
            why[0] = 0;
            st = g_api->shader_state(EW_NAME, v->name, why, sizeof why);
            if (st != v->state) {
                v->state = st;
                if (g_log_detail || st >= BB_SHADER_REFUSED) g_api->log(EW_NAME ": dry mark " HT_EW_DM_ID ": %s: shader_state %d%s%s", v->name, st, why[0] ? " - " : "", why);
            }
        }
    }
}
static const char* dm_vs_state(const DmVs* v) {
    static const char* const kSt[] = {"NONE", "WAITING", "TAKEN", "REFUSED", "SHADOWED", "OFF"};
    if (v->status == SLOT_REFUSED) return "NOT PATCHED";
    if (v->status == SLOT_WAITING) return v->met ? "PATCHING" : "NOT MET";
    if (v->status == SLOT_STOPPED) return "OTHER FORM";
    return v->state >= 0 && v->state <= 5 ? kSt[v->state] : "SET";
}
static const char* dm_state_text(char* buf, size_t n) {
    switch (g_dm_state) {
    case 1: snprintf(buf, n, "loaded (%d target%s)", g_dm_set.n, g_dm_set.n == 1 ? "" : "s"); break;
    case -1: snprintf(buf, n, "no data folder"); break;
    case -2: snprintf(buf, n, "no file"); break;
    case -3: snprintf(buf, n, "ignored (line %d: %s)", g_dm_bad_line, g_dm_bad_why); break;
    case -4: snprintf(buf, n, "unreadable"); break;
    case -5: snprintf(buf, n, "no target in the file"); break;
    default: snprintf(buf, n, "not read"); break;
    }
    return buf;
}
static void dm_read(const char* why) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long wt, sz;
    FILE* f;
    char* buf;
    HtEwDmSet s;
    int bad = 0, i;
    char fails[120], list[700];
    size_t at = 0;
    if (!g_dm_path[0]) {
        if (g_dm_state != -1) g_api->log(EW_NAME ": dry enemies (%s): the host gave no data folder - no targets (e011's output)", why);
        g_dm_state = -1;
        g_dm_set.n = 0;
        return;
    }
    if (!GetFileAttributesExA(g_dm_path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (g_dm_state != -2) g_api->log(EW_NAME ": dry enemies (%s): no %s - no targets (e011's output)", why, g_dm_path);
        g_dm_set.n = 0;
        g_dm_state = -2;
        g_dm_looked = 1;
        g_dm_wtime = g_dm_fsize = ~0ull;
        return;
    }
    wt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (g_dm_looked && g_dm_state != -2 && wt == g_dm_wtime && sz == g_dm_fsize) return;
    g_dm_looked = 1;
    g_dm_wtime = wt;
    g_dm_fsize = sz;
    g_dm_set.n = 0;
    if (sz > HT_EW_DM_FILE_MAX) {
        g_dm_state = -3;
        g_dm_bad_line = 0;
        snprintf(g_dm_bad_why, sizeof g_dm_bad_why, "%llu bytes, over %u", sz, HT_EW_DM_FILE_MAX);
        g_api->log(EW_NAME ": dry enemies (%s): %s ignored (%s) - no targets (e011's output)", why, g_dm_path, g_dm_bad_why);
        return;
    }
    if (fopen_s(&f, g_dm_path, "rb") != 0) f = NULL;
    buf = f ? (char*)malloc((size_t)sz + 1u) : NULL;
    if (!f || !buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        if (f) fclose(f);
        free(buf);
        g_dm_state = -4;
        g_dm_wtime = g_dm_fsize = ~0ull; /* try again at the next load */
        g_api->log(EW_NAME ": dry enemies (%s): cannot read %s - no targets", why, g_dm_path);
        return;
    }
    fclose(f);
    buf[sz] = 0;
    if (ht_ew_dm_parse(buf, (size_t)sz, &s, &bad, fails, sizeof fails) != 0) {
        free(buf);
        g_dm_state = -3;
        g_dm_bad_line = bad;
        snprintf(g_dm_bad_why, sizeof g_dm_bad_why, "%s", fails);
        g_api->log(EW_NAME ": dry enemies (%s): %s ignored (line %d: %s) - no targets (e011's output)", why, g_dm_path, bad, fails);
        return;
    }
    free(buf);
    g_dm_set = s;
    g_dm_state = s.n > 0 ? 1 : -5;
    list[0] = 0;
    for (i = 0; i < s.n && i < 6 && at < sizeof list; ++i) {
        const HtEwDmTarget* t = &s.t[i];
        const int k = snprintf(list + at, sizeof list - at, "%s[line %d: %s c%04u at %.3f %.3f %.3f, select %.1f m, mark %.1f m, dry]", i ? " " : "",
                               t->line, t->map, t->model, t->o[0], t->o[1], t->o[2], t->sel_r, t->mark_r);
        at = k < 0 ? at : (at + (size_t)k < sizeof list ? at + (size_t)k : sizeof list - 1);
    }
    EW_LOGD(EW_NAME ": dry enemies (%s): %s loaded: %d target%s%s%s%s", why, g_dm_path, s.n, s.n == 1 ? "" : "s", s.n ? ": " : " - no targets (e011's output)",
               list, s.n > 6 ? " ..." : "");
}
static void dm_log_records(void) {
    char buf[900];
    size_t at = 0;
    unsigned k;
    buf[0] = 0;
    for (k = 0; k < g_dm_gpu.count && k < 6u && at < sizeof buf; ++k) {
        const HtEwDmRec* r = &g_dm_gpu.rec[k];
        const int c = snprintf(buf + at, sizeof buf - at, "%s[h 0x%08x c%04u pos %.3f %.3f %.3f, mark %.1f m %s]", k ? " " : "", r->handle, r->model,
                               r->x, r->y, r->z, r->r, r->mode == HT_EW_DM_MODE_DRY ? "dry" : "?");
        at = c < 0 ? at : (at + (size_t)c < sizeof buf ? at + (size_t)c : sizeof buf - 1);
    }
    EW_LOGD(EW_NAME ": dry enemies: %u record%s at %u (gen %u, %u bytes)%s%s%s", g_dm_gpu.count, g_dm_gpu.count == 1u ? "" : "s", HT_EW_DM_AT,
               g_dm_gpu.gen, g_dm_bytes, g_dm_gpu.count ? ": " : "", buf, g_dm_gpu.count > 6u ? " ..." : "");
}
static void dm_frame(int have_block, uint32_t block) {
    unsigned n = 0;
    uint32_t bytes;
    int changed_count;
    dm_vs_poll();
    g_dm_over = 0;
    g_dm_here = 0;
    memset(&g_dm_up, 0, sizeof g_dm_up);
    if (g_dm_state == 1 && have_block && ht_ew_dm_in_block(&g_dm_set, block)) {
        size_t count = 0;
        int i;
        for (i = 0; i < g_dm_set.n; ++i)
            if ((block & g_dm_set.t[i].key_mask) == g_dm_set.t[i].key) ++g_dm_here;
        if (HOST_HAS(g_api, chr_list) && g_api->chr_list && g_api->chr_list(g_dm_chr, EW_CHR_MAX, &count) == 0) {
            n = ht_ew_dm_pick(&g_dm_set, block, g_dm_chr, count < EW_CHR_MAX ? count : EW_CHR_MAX, &g_dm_up, &g_dm_over);
            g_dm_chr_fail = 0;
        } else {
            g_dm_chr_fail = 1;
        }
    }
    g_dm_up.count = n;
    g_dm_up.layout = HT_EW_DM_LAYOUT;
    g_dm_up.flags = 0u;
    if (!g_dm_ever && n == 0u) return;
    bytes = 16u + 32u * n;
    if (g_dm_written && g_dm_gpu.count == n && memcmp(g_dm_gpu.rec, g_dm_up.rec, 32u * n) == 0) return;
    g_dm_up.gen = g_dm_gen + 1u;
    if (g_api->shader_data(EW_NAME, HT_EW_DM_AT, &g_dm_up, bytes) != 0) {
        if (!g_dm_fail_logged) g_api->log(EW_NAME ": dry enemies: shader_data refused %u bytes at %u", (unsigned)bytes, HT_EW_DM_AT);
        g_dm_fail_logged = 1;
        g_dm_written = 0;
        return;
    }
    changed_count = !g_dm_written || g_dm_gpu.count != n;
    g_dm_gen = g_dm_up.gen;
    g_dm_gpu = g_dm_up;
    g_dm_bytes = bytes;
    g_dm_written = 1;
    g_dm_ever = 1;
    ++g_dm_writes;
    if (changed_count) dm_log_records();
}
static void dm_clear(void) {
    if (g_dm_ever) {
        HtEwDm z;
        memset(&z, 0, sizeof z);
        z.layout = HT_EW_DM_LAYOUT;
        z.gen = ++g_dm_gen;
        g_api->shader_data(EW_NAME, HT_EW_DM_AT, &z, 16u);
    }
    memset(&g_dm_gpu, 0, sizeof g_dm_gpu);
    g_dm_written = 0;
    g_dm_ever = 0;
    g_dm_bytes = 0;
}
static void dm_log_second(void) {
    char st[200];
    EW_LOGD(EW_NAME ": 1s e013: dry enemies %s, %u target%s in this map | records %u (gen %u, written %u times, over 32: %u)%s | VS plain %s, ~%.8s %s | "
               "PS rows with the dry pieces %d (not %d)", dm_state_text(st, sizeof st), g_dm_here, g_dm_here == 1u ? "" : "s", g_dm_gpu.count,
               g_dm_gpu.gen, g_dm_writes, g_dm_over, g_dm_chr_fail ? " | chr_list failed" : "", dm_vs_state(&g_dmvs[0]), HT_EW_DM_VS_LIFT,
               dm_vs_state(&g_dmvs[1]), g_dm_ps_in, g_dm_ps_out);
}
static void dm_init(void) {
    const char* d = g_api->data_dir ? g_api->data_dir() : NULL;
    g_dm_path[0] = 0;
    if (d && d[0] && strlen(d) < sizeof g_dm_path - 80) {
        const size_t l = strlen(d);
        snprintf(g_dm_path, sizeof g_dm_path, "%s%splugins\\" EW_DM_FOLDER "\\" HT_EW_DM_FILE, d, (d[l - 1] == '\\' || d[l - 1] == '/') ? "" : "\\");
    }
    EW_LOGD(EW_NAME ": dry enemies (e013, " HT_EW_DM_ID "): file %s (read only, at the start and at a world load when its time or size "
               "changed); the chr_list rows of its targets in the current map block -> up to %u records at shader data %u..%u (only when "
               "they change); VS %s (+ ~%s) marks a draw whose bone lies within a record's mark radius (View Tint / Wet); the 9 paired PS "
               "keep the game's own look for a marked draw (Tint: white)", g_dm_path[0] ? g_dm_path : "(no data folder)", HT_EW_DM_MAX,
               HT_EW_DM_AT, HT_EW_DM_AT + HT_EW_DM_BYTES - 1u, HT_EW_DM_VS, HT_EW_DM_VS_LIFT);
    dm_read("start");
}

#include "ht_ew_sh_host.inc"

static void status_update(void) {
    static const char* const kKey[EW_STATUS_ROWS] = {"rain", "area", "boxes", "player", "shaders", "player_b", "meters", "indoor", "warp", "dry",
                                                     "shelter", "tint"};
    char v[EW_STATUS_ROWS][64];
    int c[5], i;
    if (!g_status_rows || !HOST_HAS(g_api, panel_value) || !g_api->panel_value) return;
    counts(c);
    snprintf(v[0], sizeof v[0], "%s, W %.2f", g_rain.rain ? "yes" : g_rain.gate == 0 && g_rain.ht_raw ? "no (item away)" : "no",
             area_W());
    snprintf(v[1], sizeof v[1], "%s %s", g_area.cur >= 0 ? ht_gw_slot_name(g_area.cur) : "-", kTimings[g_timing]);
    snprintf(v[2], sizeof v[2], "%u of %u in %.0f m", g_sent, g_in_range, g_range);
    snprintf(v[3], sizeof v[3], "%s (%d boxes)", g_pl_dry ? "under an HT box" : "open", g_pl_inside);
    snprintf(v[4], sizeof v[4], "%d taken, %d refused", c[0], c[1]);
    if (g_b_sent.active) snprintf(v[5], sizeof v[5], "on, %u images (gen %u)", g_b_sent.count, g_b_sent.gen);
    else snprintf(v[5], sizeof v[5], "off: %.40s", g_b_why[0] ? g_b_why : "-");
    snprintf(v[6], sizeof v[6], "%s, HT weather %s", g_mm_on ? "On" : "Off", g_mm_ht ? "rain" : "dry");
    if (g_ib_on && g_ib_state == 1) snprintf(v[7], sizeof v[7], "On, %u sent of %u, not sent %u", g_ib_up.count, g_ib_inrange, g_ib_pk.not_sent);
    else snprintf(v[7], sizeof v[7], "%s: %.40s", g_ib_on ? "On" : "Off", ib_state_text());
    if (!g_warp_on)
        snprintf(v[8], sizeof v[8], "Off");
    else if (!g_warp.count)
        snprintf(v[8], sizeof v[8], "On, none yet%s", g_warp_gap ? "" : ", no gap");
    else
        snprintf(v[8], sizeof v[8], "On, %d: %.0f m %s>%s%s%s", g_warp.count, g_warp.jump,
                 g_warp.jfrom >= 0 ? ht_gw_slot_name(g_warp.jfrom) : "-", g_warp.jto >= 0 ? ht_gw_slot_name(g_warp.jto) : "-",
                 g_warp.jgap ? " gap" : "", g_warp_gap ? "" : ", no gap");
    if (g_dm_state == 1)
        snprintf(v[9], sizeof v[9], "%u marked, %u target%s here", g_dm_gpu.count, g_dm_here, g_dm_here == 1u ? "" : "s");
    else {
        char st[200];
        snprintf(v[9], sizeof v[9], "none: %.50s", dm_state_text(st, sizeof st));
    }
    esh_status(v[10], sizeof v[10]);
    if (g_tint_reason)
        snprintf(v[11], sizeof v[11], "by reason (tint_reason On)");
    else if (g_tb_ps_out)
        snprintf(v[11], sizeof v[11], "dry white, wet cyan (%d rows by reason)", g_tb_ps_out);
    else
        snprintf(v[11], sizeof v[11], "dry white, wet cyan");
    for (i = 0; i < EW_STATUS_ROWS; ++i) {
        if (!strcmp(v[i], g_status_val[i])) continue;
        memcpy(g_status_val[i], v[i], sizeof v[i]);
        g_api->panel_value(EW_NAME, EW_STATUS_PAGE, kKey[i], v[i]);
    }
}

/* ---- options ---- */
static void set_view(int i) {
    if (i < 0 || i > 2 || i == g_view) return;
    g_view = i;
    EW_LOGD(EW_NAME ": view %s", kViews[i]);
}
static void set_strength(int i) {
    if (i < 0 || i > 2 || i == g_strength) return;
    g_strength = i;
    EW_LOGD(EW_NAME ": strength %s (paint PR %.3f PG %.3f, dark k %.2f; post rows gloss %.2f, F0 %.2f, kB %.2f)", kStrengths[i],
               kStr[i][0], kStr[i][1], kStr[i][2], kStr[i][3], kStr[i][4], kStr[i][5]);
}
static void set_timing(int i, const char* why) {
    if (i < 0 || i > 2 || i == g_timing) return;
    g_timing = i;
    if (i == TIMING_FAST && g_area.cur >= 0) {
        EW_LOGD(EW_NAME ": timing Auto fast: the W of %s starts over at dry (was %.2f); every rate x10 (wet in %.0f s, dry in %.0f s)",
                   ht_gw_slot_name(g_area.cur), g_area.W[g_area.cur], HT_EW_WET_S / HT_EW_FAST, HT_EW_DRY_S / HT_EW_FAST);
        ht_ew_area_restart(&g_area);
    }
    EW_LOGD(EW_NAME ": timing %s (%s): %s", kTimings[i], why,
               i == TIMING_FULL ? "W = 1 while it rains, 0 when not (the Auto W keeps running behind)"
                                : i == TIMING_FAST ? "x10" : "the ground's timing: wet in 30 s of rain, dry in 180 s");
}
static void turn(int on) {
    if (on == g_on) return;
    g_on = on;
    g_real_last = 0.0;
    g_poll_force = 1;
    if (on) ht_gw_warp_forget(&g_warp);
    if (on) {
        ht_gw_gate_open(&g_gate, "switch on");
        g_gate_dt = 0.0;
        if (g_gate.event) EW_LOGD(EW_NAME ": item gate: open again (switch on)");
    }
    if (!on) { /* the overrides go with the plugin; the data says Off as well */
        summary_lines(1);
        memset(&g_data, 0, sizeof(g_data));
        g_data.h.layout = HT_EW_LAYOUT;
        g_api->shader_data(EW_NAME, 0, &g_data, (uint32_t)sizeof(g_data));
        b_clear();
        ib_clear();
        dm_clear();
        esh_clear();
    }
    EW_LOGD(EW_NAME ": switched %s%s", on ? "on" : "off", on ? "" : " (the data says Off; nothing runs until it is on)");
}
static void on_option(const char* key, const char* value, void* user) {
    (void)user;
    if (!key) return;
    if (!key[0]) {
        turn(truthy(value));
        return;
    }
    if (!strcmp(key, "view")) set_view(choice_of(value, kViews, 3));
    else if (!strcmp(key, "strength")) set_strength(choice_of(value, kStrengths, 3));
}

/* ---- per frame ---- */
static void log_second(int runs, unsigned wflags, int rp, const float pl[3], const char* at_what, const float at[3]) {
    EW_LOGD(EW_NAME ": 1s: area %s rain %d W %.3f (%s%s, rain for %.1f s) | timing %s, strength %s (PR %.3f), view %s | boxes "
               "sent %u of %u in %.0f m of the %s %.1f %.1f %.1f | player %s %.2f %.2f %.2f%s | in-world clock %.1f s (%s, world 0x%02x)",
               g_area.cur >= 0 ? ht_gw_slot_name(g_area.cur) : "-", g_rain.rain, area_W(), kTimings[g_timing],
               g_timing == TIMING_FULL ? "" : g_timing == TIMING_FAST ? " x10" : "", g_rain_s, kTimings[g_timing],
               kStrengths[g_strength], kStr[g_strength][0], kViews[VIEW_EFF()], g_sent, g_in_range, g_range, at_what, at[0], at[1], at[2],
               rp == 0 ? "at" : "none", pl[0], pl[1], pl[2], rp == 0 ? (g_pl_dry ? " (under an HT box)" : " (open)") : "", g_area.t,
               runs ? "running" : "stopped", wflags);
}

static void ew_prep_counts(int* done, int* total) {
    int i, d = 0, t = 0;
    for (i = 0; i < g_slots + 2; ++i) {
        const int st = i < g_slots ? g_slot[i].status : g_dmvs[i - g_slots].status;
        const int sv = i < g_slots ? g_slot[i].state : g_dmvs[i - g_slots].state;
        if (st == SLOT_REFUSED) {
            ++d;
            ++t;
        } else if (st == SLOT_SET) {
            ++t;
            if (sv == BB_SHADER_TAKEN || sv == BB_SHADER_REFUSED || sv == BB_SHADER_SHADOWED || sv == BB_SHADER_OFF) ++d;
        }
    }
    *done = d;
    *total = t;
}
/* for the ground plugin (one combined line): 0 while this plugin runs, 1 while it is off */
BB_PLUGIN_EXPORT int ht_prep_enemy_counts(int* done, int* total) {
    if (!done || !total) return 1;
    *done = *total = 0;
    if (!g_on || !g_api) return 1;
    ew_prep_counts(done, total);
    return 0;
}
#ifdef HT_TEST_OLDNAME
#define EW_GROUND_DLL "ht_ground_wet_debug.dll"
#else
#define EW_GROUND_DLL "hunters_tempest_wet.dll"
#endif
typedef int (*EwGroundBeatFn)(void);
static int g_ep_active, g_ep_last_beat = -1;
static double g_ep_t0, g_ep_next_show, g_ep_beat_at = -1.0e9;
/* 1: the ground plugin ran within the last second (it shows the combined line) */
static int ground_shows(void) {
    HMODULE m = GetModuleHandleA(EW_GROUND_DLL);
    EwGroundBeatFn fn;
    int b;
    if (!m) return 0;
    fn = (EwGroundBeatFn)(void (*)(void))GetProcAddress(m, "ht_prep_ground_frames");
    if (!fn) return 0;
    b = fn();
    if (b != g_ep_last_beat) {
        g_ep_last_beat = b;
        g_ep_beat_at = g_mono;
    }
    return g_mono - g_ep_beat_at <= 1.0;
}
static void ew_prep_tick(void) {
    int d, t;
    char txt[128];
    const int show = HOST_HAS(g_api, show_text) && g_api->show_text != NULL && !ground_shows();
    ew_prep_counts(&d, &t);
    if (d < t) {
        if (!g_ep_active) {
            g_ep_active = 1;
            g_ep_t0 = g_mono;
            g_ep_next_show = g_mono;
            EW_LOGD(EW_NAME ": wet look: preparing shaders - enemies %d / %d ready (bbhost compiles each override; until it is ready "
                       "those enemies draw without the wet look)", d, t);
        }
        if (show && g_mono >= g_ep_next_show - 1.0e-9) {
            snprintf(txt, sizeof txt, "Hunter's Tempest: preparing the wet look, enemies %d / %d", d, t);
            g_api->show_text(txt, 1.5f, 0.02f, 0.96f, 0.7f, BB_TEXT_LEFT | BB_TEXT_BOTTOM);
            g_ep_next_show = g_mono + 1.0;
        }
    } else if (g_ep_active) {
        g_ep_active = 0;
        EW_LOGD(EW_NAME ": wet look ready: enemies %d shaders in %.1f s", t, g_mono - g_ep_t0);
        if (show) g_api->show_text("Hunter's Tempest: enemies' wet look ready", 3.0f, 0.02f, 0.96f, 0.7f, BB_TEXT_LEFT | BB_TEXT_BOTTOM);
    }
}

static void plant_take(const BbFrameInfo* fi) {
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
    memcpy(g_plantblk.m, fi->now.inv_view_proj, sizeof g_plantblk.m);
    memcpy(g_plantblk.eye, fi->now.camera.position, sizeof g_plantblk.eye);
    g_plantblk.valid = 1.0f;
    if (!g_plant_logged) {
        g_plant_logged = 1;
        EW_LOGD(EW_NAME ": plants: first camera from frame_info (frame %llu): eye %.2f %.2f %.2f", (unsigned long long)fi->frame,
                   fi->now.camera.position[0], fi->now.camera.position[1], fi->now.camera.position[2]);
    }
}
static void on_frame(void* user) {
    float pos[3] = {0, 0, 0}, yaw = 0.0f, at[3] = {0, 0, 0}, cam[3], focus[3];
    uint32_t block = 0;
    int rp, rb, runs, have_at = 0;
    HtIb64View view;
    unsigned wflags = 0, count = 0;
    const char* at_what = "nothing";
    double dt;
    (void)user;
    ht_sc_frame();
    if (!g_on) return;
    ++g_frame;
    dt = frame_dt();
    shaders_poll();
    b_frame();
    rp = g_api->player_position ? g_api->player_position(pos, &yaw) : 1;
    rb = g_api->player_block ? g_api->player_block(&block) : 1;
    runs = world_runs(rb == 0, &wflags);
    if (runs != g_in_world_last) {
        EW_LOGD(EW_NAME ": in-world clock %s (world_state 0x%02x, player %s)", runs ? "runs" : "stopped", wflags, rb == 0 ? "yes" : "no");
        g_in_world_last = runs;
    }
    g_gate_dt += runs ? dt : 0.0;
    if (g_poll_force || g_mono - g_last_poll >= EW_POLL_S - 1.0e-9) {
        g_poll_force = 0;
        g_last_poll = g_mono;
        rain_poll(rb == 0, block, g_gate_dt);
        g_gate_dt = 0.0;
    }
    if (rb == 0) enter_area(ht_gw_slot_of(block), "block");
    warp_poll(rp, pos, dt);
    dm_frame(rb == 0, block);
    ht_ew_area_step(&g_area, runs ? dt : 0.0, g_rain.rain, area_rate());
    if (g_mm_on) mm_rain();
    if (g_mm_on) ht_ew_seam_area(&g_area, runs ? dt : 0.0, g_mm_rain, area_rate());
    if (runs && g_rain.rain) g_rain_s += dt;

    /* the camera that draws (ground-wet's order): frame_info's eye, else the follow camera, else the player's head */
    memset(&view, 0, sizeof view);
    {
        BbFrameInfo fi;
        memset(&fi, 0, sizeof(fi));
        fi.size = (uint32_t)sizeof(fi);
        if (HOST_HAS(g_api, frame_info) && g_api->frame_info && g_api->frame_info(&fi) == 0) {
            at[0] = fi.now.camera.position[0];
            at[1] = fi.now.camera.position[1];
            at[2] = fi.now.camera.position[2];
            have_at = 1;
            at_what = "drawn eye";
            ht_ib64_view_from_vp(fi.now.view_proj, HT_IB64_WIDEN, &view);
            if (g_plant_fi) plant_take(&fi);
        } else if (g_api->camera_get && g_api->camera_get(cam, focus) == 0) {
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
    }
    if (have_at) {
        g_in_range = pick_boxes(at, rb == 0, block, &count);
    } else {
        g_in_range = 0;
        memset(g_data.box, 0, sizeof(g_data.box));
    }
    g_sent = count;
    if (g_in_range > HT_EW_MAX_BOXES && !g_over_logged) {
        EW_LOGD(EW_NAME ": %u boxes in range (> %u) within %.0f m of the %s %.1f %.1f %.1f: only the nearest %u are sent (logged once)",
                   g_in_range, HT_EW_MAX_BOXES, g_range, at_what, at[0], at[1], at[2], HT_EW_MAX_BOXES);
        g_over_logged = 1;
    }
    ib_frame(have_at && VIEW_EFF() != 0, at, &view, rb == 0, block);
    esh_frame(have_at, at, rp == 0, pos, rb == 0, block);
    if (rp == 0) {
        const float head[3] = {pos[0], pos[1] + 1.0f, pos[2]};
        g_pl_dry = player_dry(head, rb == 0, block, &g_pl_inside);
    } else {
        g_pl_dry = 0;
        g_pl_inside = 0;
    }

    g_data.h.count = count;
    g_data.h.flags = rp == 0 ? HT_EW_FLAG_PLAYER : 0u;
    if (g_m35_on && rb == 0 && (block >> 16) == 0x2300u) g_data.h.flags |= 0x40000000u;
    g_data.h.view = (uint32_t)VIEW_EFF();
    g_data.h.layout = HT_EW_LAYOUT;
    g_data.h.W = (float)area_W();
    g_data.h.PR = kStr[g_strength][0];
    g_data.h.PG = kStr[g_strength][1];
    g_data.h.dark = kStr[g_strength][2];
    g_data.t.player[0] = rp == 0 ? pos[0] : 0.0f;
    g_data.t.player[1] = rp == 0 ? pos[1] : 0.0f;
    g_data.t.player[2] = rp == 0 ? pos[2] : 0.0f;
    g_data.t.player[3] = g_player_r;
    g_data.t.player_h = g_player_h;
    g_data.t.margin_r = g_margin_r;
    g_data.t.margin_h = g_margin_h;
    g_data.t.edge = g_edge;
    g_data.t.gloss = kStr[g_strength][3];
    g_data.t.f0 = kStr[g_strength][4];
    g_data.t.kb = kStr[g_strength][5];
    g_data.t.tint = EW_TINT;
    g_data.t.timing = (float)g_timing;
    g_data.t.strength = (float)g_strength;
    g_data.t.slot = (float)g_area.cur;
    g_data.t.rain = (float)g_rain.rain;
    if (g_api->shader_data(EW_NAME, 0, &g_data, (uint32_t)sizeof(g_data)) != 0 && !g_data_fail_logged) {
        g_api->log(EW_NAME ": shader_data refused (%u bytes)", (unsigned)sizeof(g_data));
        g_data_fail_logged = 1;
    }
    if (g_plant_fi && g_api->shader_data(EW_NAME, EW_PLANT_AT, &g_plantblk, (uint32_t)sizeof(g_plantblk)) != 0 &&
        !g_plant_fail_logged) {
        g_api->log(EW_NAME ": shader_data refused the plant block (%u bytes at %u)", (unsigned)sizeof(g_plantblk), EW_PLANT_AT);
        g_plant_fail_logged = 1;
    }
    ew_prep_tick();
    if (g_mono - g_last_status >= EW_STATUS_S) {
        g_last_status = g_mono;
        status_update();
    }
    if (g_mono - g_last_log >= g_log_s - 1.0e-9) {
        g_last_log = g_mono;
        log_second(runs, wflags, rp, pos, at_what, at);
        if (g_mm_on || g_ib_on) e010_log_second(rp, pos);
        if (g_dm_state == 1) dm_log_second();
        if (g_esh_have) esh_log_second();
    }
}

/* ---- entry ---- */
static void read_config(void) {
    const char* v;
    int i;
    if ((v = ground_cfg("log_detail")) && v[0]) g_log_detail = truthy(v);
    ht_ew_o30g_log_detail(g_log_detail);
    if ((v = cfgv("view")) && v[0] && (i = choice_of(v, kViews, 3)) >= 0) g_view = i;
    if ((v = cfgv("strength")) && v[0] && (i = choice_of(v, kStrengths, 3)) >= 0) g_strength = i;
    if ((v = cfgv("range")) && v[0]) {
        const float f = (float)atof(v);
        if (f > 1.0f && f < 2000.0f) g_range = f;
    }
    if ((v = cfgv("guard")) && v[0]) g_guard = truthy(v);
    if ((v = cfgv("map_meters")) && v[0]) g_mm_on = onoff(v, g_mm_on);
    if ((v = cfgv("warp_reset")) && v[0]) g_warp_on = ht_gw_warp_onoff(v, g_warp_on);
    if ((v = cfgv("warp_gap")) && v[0]) g_warp_gap = ht_gw_warp_onoff(v, g_warp_gap);
    if ((v = cfgv("item_gate")) && v[0]) g_gate_cfg = ht_gw_warp_onoff(v, g_gate_cfg);
    if ((v = cfgv("m36_item_gate")) && v[0]) g_m36.on = ht_gw_warp_onoff(v, g_m36.on);
    if ((v = cfgv("indoor_boxes")) && v[0]) g_ib_on = onoff(v, g_ib_on);
    if ((v = cfgv("shelter")) && v[0]) g_esh_on = onoff(v, g_esh_on);
    if ((v = cfgv("plants")) && v[0]) g_plants = onoff(v, g_plants);
    if ((v = cfgv("tint_reason")) && v[0]) g_tint_reason = onoff(v, g_tint_reason);
    if ((v = cfgv("edge")) && v[0]) {
        const float f = (float)atof(v);
        if (f >= 0.01f && f <= 5.0f) g_edge = f;
    }
    if ((v = cfgv("margin_r")) && v[0]) {
        const float f = (float)atof(v);
        if (f >= 0.02f && f <= 3.0f) g_margin_r = f;
    }
    if ((v = cfgv("margin_h")) && v[0]) {
        const float f = (float)atof(v);
        if (f >= 0.02f && f <= 3.0f) g_margin_h = f;
    }
    if ((v = cfgv("player_radius")) && v[0]) {
        const float f = (float)atof(v);
        if (f >= 0.0f && f <= 3.0f) g_player_r = f;
    }
    if ((v = cfgv("player_height")) && v[0]) {
        const float f = (float)atof(v);
        if (f >= 0.0f && f <= 5.0f) g_player_h = f;
    }
    if ((v = cfgv("log_seconds")) && v[0]) {
        const double s = atof(v);
        if (s >= 0.1 && s <= 60.0) g_log_s = s;
    }
    if ((v = cfgv("clock_step_ms")) && v[0]) {
        const double s = atof(v);
        if (s > 0.0 && s <= 1000.0) g_step_s = s / 1000.0;
    }
}

BB_PLUGIN_EXPORT int bb_plugin_init(const BbHostApi* api) {
    (void)ht_sc_init(api, EW_NAME);
    return 0;
}

BB_PLUGIN_EXPORT int bb_plugin_image(const BbHostApi* api) {
    int i, lifts = 0;
    if (api->version < 27 || !HOST_HAS(api, shader_data) || !api->shader_data) {
        api->log(EW_NAME ": needs plugin API 27 with shader_data (this host has %u); not loaded", api->version);
        return ht_sc_image_rc(1);
    }
    g_api = api;
    for (i = 0; i < HT_BOX_COUNT; ++i)
        if (HT_BOX_META[i].flags & HT_BOX_FLAG_SUBTRACT) g_sub_index = i;
    ht_ew_area_init(&g_area);
    ht_gw_warp_init(&g_warp);
    read_config();
    ht_gw_gate_init(&g_gate, g_gate_cfg && HOST_HAS(api, sp_effect_has) && api->sp_effect_has);
    ground_rows("start");
    { const char* v35 = ground_cfg("m35_geometry"); if (v35 && v35[0]) g_m35_on = ht_gw_warp_onoff(v35, g_m35_on); }
    g_plant_fi = HOST_HAS(api, frame_info) && api->frame_info ? 1 : 0;
    slots_init();
    for (i = 0; i < g_slots; ++i)
        if (g_slot[i].base >= 0) ++lifts;
    g_on = truthy(api->config("plugins." EW_NAME));
    api->log(EW_NAME " " EW_VERSION EW_BANNER_TAG ": host API %u (table %u bytes); view %s, strength %s, timing %s; boxes: %d compiled "
             "in (subtractive %u), the nearest %u within %.0f m of the eye, guard %d, soft edge %.2f m; player capsule r %.2f h %.2f, "
             "margins %.2f / %.2f m; %d override names (%d plain + %d lifts, %d distinct lifts, %d PS), patch " HT_EW_PATCH_ID
             "; shader data %u bytes (layout %u); %s%s",
             api->version, api->size, kViews[g_view], kStrengths[g_strength], kTimings[g_timing], HT_BOX_COUNT,
             g_sub_index >= 0 ? HT_BOX_META[g_sub_index].id : 0u, HT_EW_MAX_BOXES, g_range, g_guard, g_edge, g_player_r, g_player_h,
             g_margin_r, g_margin_h, g_slots, g_slots - lifts, lifts, HT_EW_LIFTS, HT_EW_PS_COUNT, (unsigned)sizeof(HtEwData),
             HT_EW_LAYOUT, g_on ? "switched on" : "switched off (nothing runs until it is on)",
             g_step_s > 0.0 ? "; TEST CLOCK: fixed step per frame" : "");
    EW_LOGD(EW_NAME ": plants (1.1.0-S2): %s", !g_plants ? "Off (config plants) - the Grass family keeps the game's look" :
             !g_plant_fi ? "this bbhost has no frame_info - no plant row (the Grass family keeps the game's look)" :
             "On - the Grass family (PS dbeccd9c: grass, ivy, tree leaves, the starflowers) gets the object look on every face; world from "
             "frame_info at 59984, no player cylinder; the same boxes, indoor boxes and shelter map as the objects");
    b_init();
    dm_init();
    if (g_esh_on) g_esh_o30_start = ht_ew_o30g_start(api, EW_NAME);
    esh_start();
    EW_LOGD(EW_NAME ": map meters (e009): %s", g_mm_on ? "On - every area slot runs every frame; the HT maps on the HT weather (the current "
             "HT map's flags, held outside the HT maps), so the enemies on both sides of a door keep the ground's W" :
             "Off (config map_meters) - e008's per-slot memory: a slot left behind dries in closed form, a first visit starts dry");
    EW_LOGD(EW_NAME ": warp reset (e011): %s", g_warp_on ? "On - a world load across which the player moves more than 50 m (a lamp, "
             "the Dream, a death far away) starts every map's W dry (ground-wet 0.5.8.6's rule); through a door nothing changes" :
             "Off (config warp_reset) - e010's meters: a warp keeps what the maps had");
    EW_LOGD(EW_NAME ": warp gap (ground-wet 0.5.8.7): %s", !g_warp_on ? "- (warp reset Off)" : g_warp_gap ?
             "On - the position back after 0.1 s or more without it arms the check as a world load does (a warp with no world load "
             "is found too); a position that is not a number counts as none" :
             "Off (config warp_gap) - e011's check: only a world load arms it");
    EW_LOGD(EW_NAME ": item gate (e017, ground-wet 0.5.8.8's " HT_GW_GATE_ID "): %s", g_gate.on ?
             "On - HT keeps S at 1 after the rain item 198612 is put away; the HT term closes after 3.0 s of S (or X) with none of the "
             "map's 3 probe SpEffects, x9900 and x9531 (m24_00 / m24_01: HT clears S itself), opens again at a load, a switch-on, a map "
             "change, S 0->1 or a probe SpEffect; with the item carried it never closes" :
             !g_gate_cfg ? "Off (config item_gate) - e016's rain term" : "Off - the host has no sp_effect_has (e016's rain term)");
    EW_LOGD(EW_NAME ": tint (e016, " HT_EW_TB_ID "): %s", g_tint_reason ?
             "by reason (config tint_reason On) - e015's texts and colours: HT box orange, indoor box green, shelter map blue, "
             "dry mark white, wet cyan" :
             "dry white, wet cyan (tint_reason Off, the default) - in View Tint a pixel the Wet view leaves dry (bx >= 0.5 after the "
             "HT boxes, the indoor boxes and the shelter map, or a dry mark) is white, the rest cyan as before; View Off / Wet unchanged");
    if (g_ib_on) {
        ib_dir_init();
        EW_LOGD(EW_NAME ": indoor boxes (e010): On; the ground's file %s%s (read only), the boxes with the enemy flag 2, up to %u boxes at "
                 "%u..%u (header at %u; layout %u: 32-byte records + their planes, 32 n + 16 planes <= %u bytes), in view first, then by distance, "
                 "tiny / under-the-eye auto boxes last; written only when they change; per pixel box(p) = max(box(p), ib)",
                 g_ib_dir[0] ? g_ib_dir : "(no data folder)", HT_GW_IB_FILE, HT_EW_IB_MAX, HT_EW_IB_REC_AT, HT_EW_IB_REC_AT + HT_IB64_BYTES - 1u,
                 HT_EW_IB_AT, HT_EW_IB_LAYOUT, HT_IB64_BYTES);
        ib_read("start");
    } else {
        EW_LOGD(EW_NAME ": indoor boxes (e010): Off (config indoor_boxes) - nothing read, nothing written: e008's output");
    }
    if (!ht_ew_e009_ok()) api->log(EW_NAME ": the e010 shader pieces did not go in: the texts are e008's (no indoor boxes in the shader)");
    if (HOST_HAS(api, on_option) && api->on_option) api->on_option(EW_NAME, on_option, NULL);
    if (HOST_HAS(api, on_world_load) && api->on_world_load) api->on_world_load(on_world_load, NULL);
    status_init();
    return ht_sc_image_rc(api->on_frame(on_frame, NULL));
}
