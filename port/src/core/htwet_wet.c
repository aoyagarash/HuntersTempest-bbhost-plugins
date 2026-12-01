/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_wet.c - see htwet_wet.h. The flow is ht_ground_wet_debug.c 0.5.5 (on_frame 1608-1769, enter_slot 1088-1118,
 * pick_boxes 823-866, auto_hold 584-589, puddle_data 610-620) with: the Look row fixed to Auto / Auto fast, View Wet / Mask (w003b) / Off,
 * no Debug colours, the box reference = player + (0, 1.6, 0) (bbhost's third choice: no camera address on shadPS4),
 * the clock runs while the player's block is known, no test stone (SpEffect list not read on shadPS4). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xmmintrin.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "htw_geometry.h"
#include "htwet_wet.h"
#include "../common/ht20_sections.h"
#include "ht20_frame.h"
#include "htw_controls.h"
#include "../common/htwet_ini.h"
#include "../ht/ht_gw_auto.h"
#include "../ht/ht_gw_ramp.h"
#include "../ht/ht_gw_puddle.h"
#include "../ht/ht_gw_wall.h"
#include "../ht/ht_gw_sheen.h"
#include "../ht/ht_gw_extra.h"
#include "../ht/ht_boxes.h"
#include "../ht/ht_gw_seam.h"  /* w007: bbhost 0.5.8.3 map meters (unchanged copy) */
#include "../ht/ht_gw_warp.h"  /* w009: ground-wet 0.5.8.7 / e015 shared warp rule (v0587 edit_scripts/new, unchanged copy) */
#include <stdarg.h>


/* ---------------------------------------------------------------- settings */
const char* const HTW_TIMING_NAMES[3] = {"Auto", "Auto fast", "Full"};
const char* const HTW_VIEW_NAMES[HTW_VIEWS] = {"Wet", "Mask", "Shelter", "Off", "Tint", "Debug", "Wet+Debug", "Grid"}; /* w007: + Tint */
const char* const HTW_LOOK_NAMES[HTW_LOOKS] = {"Light", "Medium", "Heavy", "Auto", "Auto fast"}; /* w007: bbhost kLooks */
const char* const HTW_EVIEW_NAMES[HTW_EVIEWS] = {"Off", "Wet", "Tint"};  /* w004b */
const char* const HTW_ESTR_NAMES[3] = {"Light", "Medium", "Heavy"};      /* w004b */
#define kTiming HTW_TIMING_NAMES

void wet_cfg_defaults(HtWetCfg* c)
{
    memset(c, 0, sizeof *c);
    c->m36_item_gate = 1;
    c->patch = 1;
    c->timing = HTW_TIMING_AUTO;
    c->surface1=1;c->surface1_focus=1;c->upper_cathedral=1;c->keys_f6_f8=1;
    c->view = HTW_VIEW_WET;
    c->shelter = 1;                        /* w004a: the layer on */
    c->enemy = 1;                          /* w004b: the user's bbhost e005 settings: On, View Wet, Strength Medium, Timing Auto */
    c->eview = HTW_EV_WET;
    c->estrength = HTW_ES_MEDIUM;
    c->etiming = HTW_TIMING_AUTO;
    c->h1_log = 1;
    c->h1 = 1;                             /* w004c */
    c->ibox = 1;                           /* w005: the indoor boxes On (bbhost 0.5.7's default) */
    /* 2.0.0 (decision of 11-29: the author's bbhost settings become the defaults): Wetness Auto, Puddle look V4 Clear 0.55, Puddle amount Match
     * Wetness, Film gloss 0.65, Pool gloss 0.93, Down faces 30 deg, Puddle slope 20-35 deg; every other row as before. The shared
     * HT_GW_*_DEFAULT macros of src\ht stay as they are (they are also the out-of-range fallback of the copied bbhost code). */
    c->walls = HT_GW_WALLS_BYLOOK;         /* "Match Wetness" */
    c->plook = HT_GW_PLOOK_V4_055;         /* 2.0.0: "V4 Clear 0.55" (was V1 Mud) */
    c->dark = HT_GW_DARK_VANILLA;          /* "Vanilla 0.52" */
    c->amount = 0;                         /* 2.0.0: "Match Wetness" (was 0.40) */
    c->pool = 1;                           /* "Vanilla" */
    c->film = 2;                           /* 2.0.0: "0.65" (was Match Wetness) */
    c->fdark = HT_GW_FDARK_DEFAULT;        /* "Match Wetness" */
    c->pgloss = HT_GW_PGLOSS_093;          /* 2.0.0: "0.93" (was 0.99) */
    c->sheen = HT_GW_SHEEN_OFF;            /* "Off" */
    c->area = HT_GW_AREA_POOL;
    c->ripples = HT_GW_RIPPLES_STRONG;     /* "Strong" */
    c->down = HT_GW_DOWN_30;               /* 2.0.0: "30 deg" (was Off) */
    c->pslope = HT_GW_PSLOPE_20_35;        /* 2.0.0: "20-35 deg" (was 12-25 deg) */
    c->snormal = HT_GW_SNORMAL_VERTEX;     /* "Vertex" */
    c->edge = 0.25f;
    c->range = 100.0f;
    c->look = HTW_LOOK_AUTO;               /* 2.0.0: Wetness "Auto" (was Medium); timing / etiming Auto above */
    c->gw_on = 1;                          /* w007: ground_wet_on = "On" */
    c->fshine = HT_GW_FSHINE_DEFAULT;      /* w007: film_shine = "By look" */
    c->mm = 1;                             /* w007: map meters On (bbhost 0.5.8.3 default) */
    c->warp = 1;                           /* w007: warp_reset On (bbhost 0.5.8.6 default) */
    c->leaves = 1;
    c->plants = 1;
    c->room_edge_smooth = 1;
    c->incidence = 1;                      /* w008: bbhost 0.5.8.6 Incidence 15 On */
    c->warp_gap = 1;                       /* w007: the study's world-load rule (block / player / position back) */
    c->rain_off = 0;                       /* w015L HTR-OFF: rain = On (HT rain as before) */
}

static int lc_eq(const char* a, const char* b)
{
    while (*a && *b) {
        int x = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a, y = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;
        if (x != y) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static int choice(const char* v, const char* const* names, int n)
{
    int i;
    for (i = 0; i < n; i++)
        if (lc_eq(v, names[i])) return i;
    return -1;
}

/* w007: On / Off as bbhost reads them (On, true, 1, yes | Off, false, 0, no), -1 unknown */
static int onoff_of(const char* v)
{
    if (lc_eq(v, "on") || lc_eq(v, "true") || lc_eq(v, "yes") || !strcmp(v, "1")) return 1;
    if (lc_eq(v, "off") || lc_eq(v, "false") || lc_eq(v, "no") || !strcmp(v, "0")) return 0;
    return -1;
}

/* w015L HTR-OFF: rain = On (0) / Off (1), -1 unknown */
static int rain_off_of(const char* v)
{
    const int o = onoff_of(v);
    return o < 0 ? -1 : !o;
}

static void bad_add(char* bad, int bad_n, const char* key, const char* v)
{
    size_t l;
    if (!bad || bad_n <= 0) return;
    l = strlen(bad);
    _snprintf_s(bad + l, (size_t)bad_n - l, _TRUNCATE, "%s%s=\"%s\"", l ? ", " : "", key, v);
}

void wet_cfg_parse(HtWetCfg* c, const char* ini, int len, char* bad, int bad_n)
{
    char v[64], flat[HTWET_INI_MAX+1];
    const char *original=ini;
    int original_len=len, enemy0=0, enemy1=0;
    int i, legacy = 0;
    if (bad && bad_n) bad[0] = 0;
    len=ht20_ini_ground(original,original_len,flat,(int)sizeof flat);
    if (len < 0) return;
    ini=flat;
    c->patch = htwet_ini_get_int(ini, len, "patch", c->patch) != 0;
    c->shelter = htwet_ini_get_int(ini, len, "shelter", c->shelter) != 0; /* w004a */
    c->enemy = htwet_ini_get_int(ini, len, "enemy", c->enemy) != 0;       /* w004b */
    c->h1_log = htwet_ini_get_int(ini, len, "h1_log", c->h1_log) != 0;    /* w004b */
    c->h1 = htwet_ini_get_int(ini, len, "h1", c->h1) != 0;                /* w004c */
    c->ibox = htwet_ini_get_int(ini, len, "indoor_boxes", c->ibox) != 0;  /* w005 */
#define TXT(key, expr, field)                                       \
    if (htwet_ini_get_str(ini, len, key, v, (int)sizeof v)) {      \
        i = (expr);                                                 \
        if (i >= 0) c->field = i; else bad_add(bad, bad_n, key, v); \
    }
    TXT("timing", choice(v, kTiming, 3), timing)
    TXT("view", choice(v, HTW_VIEW_NAMES, HTW_VIEWS), view)
    TXT("walls", ht_gw_walls_of(v), walls)
    TXT("puddle_look", ht_gw_plook_of(v, &legacy), plook)
    TXT("puddle_dark", ht_gw_dark_of(v), dark)
    TXT("puddle_amount", (lc_eq(v,"By look")?0:choice(v, HT_GW_AMOUNT_NAMES, HT_GW_AMOUNTS)), amount)
    TXT("pool_size", choice(v, HT_GW_POOL_NAMES, HT_GW_POOLS), pool)
    TXT("film_gloss", (lc_eq(v,"By look")?0:choice(v, HT_GW_FILM_NAMES, HT_GW_FILMS)), film)
    TXT("film_dark", ht_gw_fdark_of(v), fdark)
    TXT("pool_gloss", ht_gw_pgloss_of(v), pgloss)
    TXT("ripples", ht_gw_ripples_of(v), ripples)
    TXT("down_faces", ht_gw_down_of(v), down)
    TXT("puddle_slope", ht_gw_pslope_of(v), pslope)
    TXT("slope_normal", ht_gw_snormal_of(v), snormal)
    TXT("enemy_view", choice(v, HTW_EVIEW_NAMES, HTW_EVIEWS), eview)      /* w004b */
    TXT("enemy_strength", choice(v, HTW_ESTR_NAMES, 3), estrength)
    /* w007 (S2) */
    TXT("look", choice(v, HTW_LOOK_NAMES, HTW_LOOKS), look)
    TXT("ground_wet_on", onoff_of(v), gw_on)
    TXT("map_meters", onoff_of(v), mm)
    TXT("warp_reset", onoff_of(v), warp)
    TXT("warp_gap", onoff_of(v), warp_gap)
    static const char* const room_edges[] = {"Off", "Smooth"};
    TXT("shelter_edge", choice(v, room_edges, 2), room_edge_smooth)
    TXT("leaves", onoff_of(v), leaves)
    TXT("normal_check", onoff_of(v), normal_check)
    TXT("shelter", onoff_of(v), shelter)
    TXT("indoor_boxes", onoff_of(v), ibox)
    TXT("plants", onoff_of(v), plants)
    TXT("incidence30", onoff_of(v), incidence)   /* w008 */
    TXT("rain", rain_off_of(v), rain_off)        /* w015L HTR-OFF: rain = On -> 0, Off -> 1 */
    TXT("m36_item_gate", onoff_of(v), m36_item_gate)
    TXT("surface1", onoff_of(v), surface1)
    TXT("surface1_focus", onoff_of(v), surface1_focus)
    TXT("upper_cathedral", onoff_of(v), upper_cathedral)
    TXT("keys_f6_f8", onoff_of(v), keys_f6_f8)
    TXT("keys", onoff_of(v), keys_f6_f8)
    TXT("m35_geometry", onoff_of(v), m35_geometry)
    TXT("key_rain", ht16_key_code(v), key_rain)
    TXT("enemy_wet", onoff_of(v), enemy)
#undef TXT
    /* w007: an INI of w006 without a look line: its timing Auto fast is the look Auto fast (timing Full stays the test) */
    if (!htwet_ini_get_str(ini, len, "look", v, (int)sizeof v) && htwet_ini_get_str(ini, len, "timing", v, (int)sizeof v)) {
        if (c->timing == HTW_TIMING_AUTO_FAST) c->look = HTW_LOOK_AUTO_FAST;
        else if (c->timing == HTW_TIMING_AUTO && c->look == HTW_LOOK_AUTO_FAST) c->look = HTW_LOOK_AUTO;
    }
    if (!htwet_ini_get_str(ini,len,"wetness",v,(int)sizeof v) &&
        htwet_ini_get_str(ini,len,"look",v,(int)sizeof v) && !htwet_ini_get_str(ini,len,"timing",v,(int)sizeof v))
        c->timing = c->look==HTW_LOOK_AUTO_FAST ? HTW_TIMING_AUTO_FAST : HTW_TIMING_AUTO;
    if (htwet_ini_get_str(ini,len,"wetness",v,(int)sizeof v)) {
        i=choice(v,HTW_LOOK_NAMES,HTW_LOOKS);
        if (i>=0) ht16_set_wetness(c,i);
        else bad_add(bad,bad_n,"wetness",v);
    }
    if (htwet_ini_get_str(ini,len,"enemy_timing",v,(int)sizeof v)) {
        i=choice(v,kTiming,3);
        if(i>=0)c->etiming=i;
        else bad_add(bad,bad_n,"enemy_timing",v);
    } else c->etiming = c->look==HTW_LOOK_AUTO_FAST ? HTW_TIMING_AUTO_FAST : HTW_TIMING_AUTO;
    if(ht20_ini_section(original,original_len,HT20_ENEMY_SECTION,&enemy0,&enemy1)){
        if(htwet_ini_get_str(original+enemy0,enemy1-enemy0,"view",v,(int)sizeof v)){
            i=choice(v,HTW_EVIEW_NAMES,HTW_EVIEWS);
            if(i>=0)c->eview=i;else bad_add(bad,bad_n,"enemy.view",v);
        }
        if(htwet_ini_get_str(original+enemy0,enemy1-enemy0,"strength",v,(int)sizeof v)){
            i=choice(v,HTW_ESTR_NAMES,3);
            if(i>=0)c->estrength=i;else bad_add(bad,bad_n,"enemy.strength",v);
        }
        if(htwet_ini_get_str(original+enemy0,enemy1-enemy0,"plants",v,(int)sizeof v)){
            i=onoff_of(v);if(i>=0)c->plants=i;else bad_add(bad,bad_n,"enemy.plants",v);
        }
    }
    c->fshine = HT_GW_FSHINE_DEFAULT;
    c->sheen = HT_GW_SHEEN_OFF;
    c->area = HT_GW_AREA_POOL;
}

void wet_cfg_text(const HtWetCfg* c, char* out, int n)
{
    _snprintf_s(out, (size_t)n, _TRUNCATE,
                "patch=%d shelter=%d view=%s timing=%s walls=%s puddle_look=%s puddle_dark=%s puddle_amount=%s pool_size=%s film_gloss=%s film_dark=%s "
                "pool_gloss=%s pool_sheen=%s sheen_area=%s ripples=%s down_faces=%s puddle_slope=%s slope_normal=%s edge=%.2f range=%.0f "
                "enemy=%d enemy_view=%s enemy_strength=%s enemy_timing=%s h1_log=%d h1=%d indoor_boxes=%d look=%s ground_wet_on=%s film_shine=%s "
                "map_meters=%s warp_reset=%s warp_gap=%s incidence30=%s",
                c->patch, c->shelter, HTW_VIEW_NAMES[c->view], kTiming[c->timing], HT_GW_WALLS_NAMES[c->walls], HT_GW_PLOOK_NAMES[c->plook], HT_GW_DARK_NAMES[c->dark],
                HT_GW_AMOUNT_NAMES[c->amount], HT_GW_POOL_NAMES[c->pool], HT_GW_FILM_NAMES[c->film], HT_GW_FDARK_NAMES[c->fdark],
                HT_GW_PGLOSS_NAMES[c->pgloss], HT_GW_SHEEN_NAMES[c->sheen], HT_GW_AREA_NAMES[c->area], HT_GW_RIPPLES_NAMES[c->ripples],
                HT_GW_DOWN_NAMES[c->down], HT_GW_PSLOPE_NAMES[c->pslope], HT_GW_SNORMAL_NAMES[c->snormal], c->edge, c->range,
                c->enemy, HTW_EVIEW_NAMES[c->eview], HTW_ESTR_NAMES[c->estrength], kTiming[c->etiming], c->h1_log, c->h1, c->ibox,
                HTW_LOOK_NAMES[c->look], c->gw_on ? "On" : "Off", HT_GW_FSHINE_NAMES[c->fshine], c->mm ? "On" : "Off", c->warp ? "On" : "Off", c->warp_gap ? "On" : "Off",
                c->incidence ? "On" : "Off");
}

/* ---------------------------------------------------------------- state (worker thread only) */
static HtGwRain g_rain;
static HtGwRamp g_ramp;
static HtGwAuto g_auto;
static HtGwSoak g_soak;          /* w007: bbhost's soak S per slot (a fixed look's S for the extra block; map meters run it too) */
static HtGwPreset g_auto_p;
static int g_auto_lo;
static double g_auto_t;
static double g_rfade;
static double g_rclock;
static int g_runs;
static int g_sub_index = -1;
static int g_look = HTW_LOOK_AUTO; /* w007: the look in force (its rates: Auto fast x10) */
static int g_mm_ht = 0, g_mm_ht_logged = -1;
static int g_mm_rain[HT_GW_SEAM_SLOTS];
static HtGwWarp g_warp;
static int g_warp_on_last = -1;
typedef struct Cand { float d2; int idx; } Cand;
static Cand g_cand[HT_BOX_COUNT];

#define NMSG 8
static char g_msg[NMSG][220];
static int g_msg_r, g_msg_w;
static void msg(const char* fmt, ...)
{
    va_list ap;
    if (g_msg_w - g_msg_r >= NMSG) return;
    va_start(ap, fmt);
    _vsnprintf_s(g_msg[g_msg_w % NMSG], 220, _TRUNCATE, fmt, ap);
    va_end(ap);
    g_msg_w++;
}
int wet_take_msg(char* out, int n)
{
    if (g_msg_r == g_msg_w) return 0;
    strncpy_s(out, (size_t)n, g_msg[g_msg_r % NMSG], _TRUNCATE);
    g_msg_r++;
    return 1;
}
const HtGwRain* wet_rain(void) { return &g_rain; }

void wet_init(void)
{
    int i;
    memset(&g_rain, 0, sizeof g_rain);
    ht_gw_ramp_init(&g_ramp);
    ht_gw_auto_init(&g_auto);
    ht_gw_soak_init(&g_soak);
    memset(&g_auto_p, 0, sizeof g_auto_p);
    g_auto_lo = 0;
    g_auto_t = 0.0;
    g_rfade = 0.0;
    g_rclock = 0.0;
    g_runs = 0;
    g_sub_index = -1;
    g_look = HTW_LOOK_AUTO;
    g_mm_ht = 0;
    g_mm_ht_logged = -1;
    memset(g_mm_rain, 0, sizeof g_mm_rain);
    ht_gw_warp_init(&g_warp);
    g_warp_on_last = -1;
    g_msg_r = g_msg_w = 0;
    for (i = 0; i < HT_BOX_COUNT; ++i)
        if (HT_BOX_META[i].flags & HT_BOX_FLAG_SUBTRACT) g_sub_index = i;
    ht_gw_preset_lerp(0.0, &g_auto_p, &g_auto_lo, &g_auto_t);
}

/* bbhost's helpers on the look in force (g_look) */
static int is_auto(void) { return g_look >= HTW_LOOK_AUTO; }
static int is_fast(void) { return g_look == HTW_LOOK_AUTO_FAST; }
static double soak_rate(void) { return is_fast() ? HT_GW_SOAK_FAST : 1.0; }
static double auto_rate(void) { return is_fast() ? HT_GW_AUTO_FAST : 1.0; }
static double auto_cmax(const HtWetCfg* c) { return ht_gw_auto_cmax(c->amount); }
static HtGwAutoState auto_now(void) { return ht_gw_auto_now(&g_auto); }
static float auto_A(void) { return ht_gw_auto_T(auto_now().c); }
static double info_S(void) { return is_auto() ? auto_now().S : ht_gw_soak_now(&g_soak); }
static void auto_update(void) { ht_gw_preset_lerp(auto_now().S, &g_auto_p, &g_auto_lo, &g_auto_t); }
static const HtGwPreset* preset(void) { return is_auto() ? &g_auto_p : &HT_GW_PRESET[g_look]; }
void wet_menu_look(int value) {
    if(value<0 || value>=HTW_LOOKS || value==g_look)return;
    g_look=value;
    if(value==HTW_LOOK_AUTO_FAST){
        if(g_soak.cur>=0)g_soak.S[g_soak.cur]=0.0;
        if(g_auto.cur>=0)memset(&g_auto.s[g_auto.cur],0,sizeof g_auto.s[g_auto.cur]);
    }
    auto_update();
    if(!is_auto() && g_ramp.cur>=0) {
        HtGwRampSlot *slot=&g_ramp.s[g_ramp.cur];
        slot->W=1.0;slot->Ww=1.0;
        slot->P=HT_GW_PRESET[value].tau_pin>0.0?1.0:0.0;
        slot->seen=1;
    }
}
static void auto_hold(const HtWetCfg* c, double dt)
{
    const HtGwAutoState st = auto_now();
    const double th = (double)ht_gw_auto_T_high(c->amount);
    const double P = st.c > 0.0 && th > 0.0 ? (double)auto_A() / th : 0.0;
    ht_gw_ramp_hold(&g_ramp, dt, st.W, P, st.W);
}

/* bbhost enter_slot: a fixed look's ramp, the soak and Auto's states (closed form for the time away) */
static void enter_slot(const HtWetCfg* c, int slot)
{
    if (slot == g_ramp.cur) return;
    {
        const int first = slot >= 0 && slot < HT_GW_SLOTS ? !g_ramp.s[slot].seen : 1;
        (void)ht_gw_ramp_enter(&g_ramp, slot, preset());
        (void)ht_gw_soak_enter(&g_soak, slot, soak_rate());
        (void)ht_gw_auto_enter(&g_auto, slot, auto_rate(), HT_GW_AUTO_CSTART, auto_cmax(c));
        if (is_auto()) auto_hold(c, 0.0);
        auto_update();
        msg("[wet] area %s: %s (W %.3f, in-world clock %.1f s)%s", ht_gw_slot_name(slot), first ? "first visit, starts dry" : "back after",
            g_ramp.s[slot].W, g_ramp.t, !first && c->mm ? " - kept running while away (map meters)" : "");
    }
}

/* bbhost 0.5.8.3 mm_rain: this step's signal of every slot; the HT weather follows the current HT map's HT term, held elsewhere */
static void mm_rain(int rain_cur)
{
    if (g_rain.have_block && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS) g_mm_ht = g_rain.ht ? 1 : 0;
    if (g_mm_ht != g_mm_ht_logged) {
        msg("[wet] map meters: HT weather %s (%s) - every HT map's slot runs on it, the current slot on its own signal", g_mm_ht ? "rain" : "dry",
            g_rain.have_block && g_rain.map >= 0 && g_rain.map < HT_GW_RAIN_MAPS ? ht_gw_slot_name(g_rain.map) : "held: the block is not an HT map");
        g_mm_ht_logged = g_mm_ht;
    }
    ht_gw_seam_rains(g_ramp.cur, rain_cur, g_mm_ht, g_rain.test, g_mm_rain);
}
/* bbhost mm_ramp: a fixed look runs its lines; Auto holds each slot's Auto state */
static void mm_ramp(const HtWetCfg* c, double dt)
{
    int k;
    if (!is_auto()) {
        ht_gw_seam_ramp(&g_ramp, dt, g_mm_rain, preset());
        return;
    }
    for (k = 0; k < HT_GW_SEAM_SLOTS; ++k) {
        const HtGwAutoState st = g_auto.s[k];
        const double th = (double)ht_gw_auto_T_high(c->amount);
        const double P = st.c > 0.0 && th > 0.0 ? (double)ht_gw_auto_T(st.c) / th : 0.0;
        if (k == g_ramp.cur) continue;
        ht_gw_seam_hold(&g_ramp, k, st.W, P, st.W);
    }
}
/* bbhost 0.5.8.7 warp_poll (w009): a warp starts every map slot's meters dry, as a first visit. The shared v0587 ht_gw_warp.c:
 * ht_gw_warp_step with the gap rule (INI warp_gap), dt = this worker step's time, the slot the player is in now */
static int warp_poll(int gap, double dt, int valid, const float pos[3])
{
    double jump = 0.0;
    if (!ht_gw_warp_step(&g_warp, gap, dt, valid, pos, g_ramp.cur, &jump)) return 0;
    g_warp.jto = g_ramp.cur;
    ht_gw_seam_dry_ramp(&g_ramp);
    ht_gw_seam_dry_soak(&g_soak);
    ht_gw_seam_dry_auto(&g_auto);
    auto_update();
    msg("[wet] warp (jump %.1f m, from %s to %s): all map meters reset to dry", jump, g_warp.jfrom >= 0 ? ht_gw_slot_name(g_warp.jfrom) : "-",
        g_ramp.cur >= 0 ? ht_gw_slot_name(g_ramp.cur) : "-");
    return 1;
}

static float box_dist2(const float* b, const float p[3])
{
    const float dx = p[0] - b[0], dy = p[1] - b[1], dz = p[2] - b[2];
    const float c = b[3], s = b[7];
    const float u = c * dx - s * dz, v = s * dx + c * dz;
    const float eu = fmaxf(fabsf(u) - b[4], 0.0f), ey = fmaxf(fabsf(dy) - b[5], 0.0f), ev = fmaxf(fabsf(v) - b[6], 0.0f);
    return eu * eu + ey * ey + ev * ev;
}

static int cand_cmp(const void* a, const void* b)
{
    const Cand* x = (const Cand*)a;
    const Cand* y = (const Cand*)b;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}

/* bbhost pick_boxes with guard off (its default): the up-to-128 boxes nearest `at` within range; a CUT box brings the
 * SUBTRACT box along */
static unsigned pick_boxes(const HtWetCfg* c, const float at[3], HtGwData* d, unsigned* out_count)
{
    const float r2 = c->range * c->range;
    unsigned n = 0, k, take, has_cut = 0, has_sub = 0;
    int i;
    for (i = 0; i < HT_BOX_COUNT; ++i) {
        const float d2 = box_dist2(HT_BOXES[i], at);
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
    if (has_cut && !has_sub && g_sub_index >= 0) {
        if (take < HT_GW_MAX_BOXES) ++take;
        g_cand[take - 1].idx = g_sub_index;
        g_cand[take - 1].d2 = box_dist2(HT_BOXES[g_sub_index], at);
    }
    for (k = 0; k < take; ++k) {
        const float* b = HT_BOXES[g_cand[k].idx];
        HtGwBox* o = &d->box[k];
        const int sub = (HT_BOX_META[g_cand[k].idx].flags & HT_BOX_FLAG_SUBTRACT) != 0;
        o->cx = b[0];
        o->cy = b[1];
        o->cz = b[2];
        o->cos_yaw = b[3];
        o->hx = sub ? -b[4] : b[4];
        o->hy = b[5];
        o->hz = b[6];
        o->sin_yaw = b[7];
    }
    for (; k < HT_GW_MAX_BOXES; ++k) memset(&d->box[k], 0, sizeof(HtGwBox));
    *out_count = take;
    return n;
}

/* w007: bbhost set_look - a look change keeps every state (the rates change); a fixed look takes the slot's ramp as it is */
static void look_follow(const HtWetCfg* c)
{
    int look = c->look >= 0 && c->look < HTW_LOOKS ? c->look : HTW_LOOK_AUTO;
    if (look == g_look) return;
    msg("[wet] look %s -> %s", HTW_LOOK_NAMES[g_look], HTW_LOOK_NAMES[look]);
    wet_menu_look(look);
    auto_update();
}

void wet_step(const HtWetCfg* c, double dt, const HtWetIn* in, HtGwData* d, HtWetStatus* st)
{
    float at[3] = {0, 0, 0};
    int have_at = 0, rain, warp_now = 0;
    unsigned count = 0, in_range = 0, flags;
    double rdt;
    if (!(dt > 0.0)) dt = 0.0;
    if (dt > 0.25) dt = 0.25;
    look_follow(c);
    g_runs = in->have_block;
    rdt = g_runs ? dt : 0.0;
    ht_gw_rain_eval(&g_rain, in->have_block, in->block, in->flag, NULL, in->user);
    {
        const HtGwM36Gate gate={c->m36_item_gate,HT_GW_RAIN_SRC_FOFF,0};
        ht_gw_m36_gate_apply(&gate,&g_rain,in->flag,in->user);
    }
    rain = g_rain.rain;
    if (c->timing == HTW_TIMING_FULL) rain = 1;
    if (c->warp != g_warp_on_last) { /* warp_reset Off -> On: start the check fresh (bbhost's Off = nothing of it runs) */
        if (g_warp_on_last >= 0) msg("[wet] warp reset %s", c->warp ? "On" : "Off (map meters keep what they had on a warp)");
        if (c->warp && g_warp_on_last == 0) ht_gw_warp_init(&g_warp);
        g_warp_on_last = c->warp;
    }
    /* bbhost on_world_load: the position before the load arms the check, then the slot follows the block */
    if (in->world_load && c->warp) ht_gw_warp_load(&g_warp, g_ramp.cur);
    if (in->have_block) enter_slot(c, ht_gw_slot_of(in->block));
    if (c->warp) warp_now = warp_poll(c->warp_gap, dt, in->have_pos, in->pos); /* w009: dt = the step (clamped 0..0.25, as above) */
    ht_gw_soak_step(&g_soak, rdt, rain, soak_rate());
    ht_gw_auto_step(&g_auto, rdt, rain, auto_rate(), HT_GW_AUTO_CSTART, auto_cmax(c));
    if (c->timing == HTW_TIMING_FULL && g_runs) /* a test: the current slot fully wet now (W 1, c max, S 2) */
        ht_gw_auto_step(&g_auto, 1.0e5, 1, auto_rate(), HT_GW_AUTO_CSTART, auto_cmax(c));
    if (c->mm) {
        mm_rain(rain);
        ht_gw_seam_soak(&g_soak, rdt, g_mm_rain, soak_rate());
        ht_gw_seam_auto(&g_auto, rdt, g_mm_rain, auto_rate(), HT_GW_AUTO_CSTART, auto_cmax(c));
    }
    auto_update();
    if (is_auto())
        auto_hold(c, rdt);
    else if(c->timing==HTW_TIMING_FULL && g_runs)
        ht_gw_ramp_hold(&g_ramp,rdt,1.0,preset()->tau_pin>0 ? 1.0 : 0.0,1.0);
    else
        ht_gw_ramp_step(&g_ramp, rdt, rain, preset());
    if (c->mm) mm_ramp(c, rdt);
    g_rfade = ht_gw_ripple_fade(g_rfade, rdt, rain);
    if (in->have_pos) {
        at[0] = in->pos[0];
        at[1] = in->pos[1] + 1.6f;
        at[2] = in->pos[2];
        have_at = 1;
    }
    flags = c->patch ? HT_GW_FLAG_WET : 0u;
    if (c->view == HTW_VIEW_MASK) flags |= flags ? HT_GW_FLAG_DBG_MASK : 0u; /* bbhost view_flags(): VIEW_MASK = WET | DBG_MASK */
    if (c->view == HTW_VIEW_SHELTER) flags |= flags ? HTW_FLAG_SHELTER_VIEW : 0u; /* w004a: bbhost 0.5.6 D12 (0x400) */
    if (c->view == HTW_VIEW_TINT) flags |= flags ? HTW_FLAG_TINT_VIEW : 0u;       /* w007: bbhost VIEW_TINT (0x800; w008: WET-16 draws it) */
    if (c->view == HTW_VIEW_OFF) flags = 0u;                                 /* the game's own pixels */
    if (c->patch && c->view == HTW_VIEW_DEBUG) flags = 15u;
    if (c->patch && c->view == HTW_VIEW_BOTH) flags = HT_GW_FLAG_WET | 15u;
    if (c->patch && c->view == HTW_VIEW_GRID) flags = HT_GW_FLAG_ON | HT_GW_FLAG_GRID | 0x1000u;
    if (flags && c->normal_check) flags |= HT_GW_FLAG_DBG_NORMAL;
    if (flags && !c->leaves) flags |= 0x2000u;
    if (!c->gw_on) flags = 0u;                                               /* w007: bbhost 0.5.8.4 Ground wet Off */
    memset(d, 0, sizeof *d);
    if (have_at) in_range = pick_boxes(c, at, d, &count);
    else flags = 0; /* no world yet: the game's own output */
    d->h.player[0] = in->pos[0];
    d->h.player[1] = in->pos[1];
    d->h.player[2] = in->pos[2];
    d->h.ring_radius = 1.0f;
    d->h.box_count = count;
    d->h.flags = flags;
    d->h.pad[1] = (flags && in->have_block && in->block == 0x24000000u) ? 36u : 0u; /* w008: bbhost 0.5.8.5 (the m36 lift bricks: hdr.w) */
    {
        const HtGwPreset* p = preset();
        const HtGwRampSlot* s = g_ramp.cur >= 0 ? &g_ramp.s[g_ramp.cur] : NULL;
        const HtGwAutoState a = auto_now();
        d->wet.W = s ? (float)s->W : 0.0f;
        d->wet.P = s ? (float)s->P : 0.0f;
        if (is_auto()) d->wet.P = a.c > 0.0 ? 1.0f : 0.0f; /* 0.5.5: P 1 with T = CDF^-1(c) */
        d->wet.preset = is_auto() ? (float)a.S : (float)g_look;
        d->wet.view = c->view == HTW_VIEW_MASK ? 3.0f : c->view == HTW_VIEW_SHELTER ? 4.0f : c->view == HTW_VIEW_TINT ? 5.0f : 0.0f; /* information: bbhost's view index */
        ht_gw_film_dark(p, c->fdark, &d->wet.a, &d->wet.b);
        d->wet.c = p->c;
        d->wet.gP = p->gP;
        ht_gw_puddle_fill(p, c->plook, c->amount, c->pool, c->film, c->dark, &d->puddle);
        d->puddle.gPool = ht_gw_pool_gloss(d->puddle.gPool, c->pgloss);
        d->wet.T = ht_gw_amount_T(p, c->amount);
        d->wet.gW = ht_gw_film_gW(p, c->film);
        if (is_auto()) { /* 0.5.5: T = CDF^-1(c); the pool's eP from the table at that T (V0: all pool, eP 0) */
            d->wet.T = auto_A();
            if (c->plook != HT_GW_PLOOK_V0) d->puddle.eP = ht_gw_pool_offset(d->wet.T, c->pool);
        }
        d->wet.kB = ht_gw_film_kB(p, c->fshine); /* 0.5.5b: By look = the look's kB bit for bit */
        d->wet.fN = 0.0f; /* normal_blend off (bbhost default) */
        d->wet.eye[0] = at[0];
        d->wet.eye[1] = at[1];
        d->wet.eye[2] = at[2];
        d->wet.edge = c->edge;
        if (is_auto())
            ht_gw_wall_fill_auto(a.S, c->walls, s ? s->Ww : 0.0, &d->wall);
        else
            ht_gw_wall_fill(g_look, c->walls, s ? s->Ww : 0.0, &d->wall);
        ht_gw_sheen_fill(c->sheen, &d->sheen);
        ht_gw_film_keep(p, c->film, c->fshine, &d->sheen.s[0], &d->sheen.s[1]); /* 0.5.5c: 4308 / 4312 (0 at By look; w008: read by WET-16's film rows) */
        {
            HtGwExtraIn xi;
            memset(&xi, 0, sizeof xi);
            xi.plook = c->plook;
            xi.area = c->area;
            xi.ripples = c->ripples;
            xi.down = c->down;
            xi.xkept = 0;
            xi.look_row = g_look;
            xi.S = info_S();
            xi.t = g_rclock;
            xi.fade = g_rfade;
            xi.rpix = 0.0f;
            ht_gw_extra_fill(&xi, &d->extra);
        }
        ht_gw_slope_fill(c->pslope, c->snormal, &d->slope);
        if (st) {
            st->rain = g_rain;
            st->slot = g_ramp.cur;
            st->W = a.W;
            st->c = a.c;
            st->S = a.S;
            st->P = s ? s->P : 0.0;
            st->Ww = s ? s->Ww : 0.0;
            if (!is_auto()) { st->W = s ? s->W : 0.0; st->S = ht_gw_soak_now(&g_soak); }
            st->boxes = count;
            st->in_range = in_range;
            st->flags = flags;
            st->stage = is_auto() ? ht_gw_auto_stage(&a, rain, auto_cmax(c)) : HTW_LOOK_NAMES[g_look];
            st->clock = g_ramp.t;
            st->mm_ht = g_mm_ht;
            st->warp_now = warp_now;
            st->warp_count = g_warp.count;
            st->warp_from = g_warp.jfrom;
            st->warp_to = g_warp.jto;
            st->warp_armed = g_warp.armed;
            st->warp_jump = g_warp.jump;
            st->look = g_look;
        }
    }
}

float wet_ripple_time(const HtWetCfg* c, double dt)
{
    float rt;
    const HtGwRipplePreset* r = &HT_GW_RIPPLE_PRESET[c->ripples >= 0 && c->ripples < HT_GW_RIPPLES_ROWS ? c->ripples : 0];
    if (dt > 0.0 && dt < 0.25 && g_runs) g_rclock += dt;
    if (c->ripples == HT_GW_RIPPLES_OFF) return 0.0f;
    rt = (float)ht_gw_ripple_time(g_rclock, c->ripples);
    if (rt >= r->cycle * (float)HT_GW_RIPPLE_WRAP) rt = 0.0f;
    return rt;
}

/* ---------------------------------------------------------------- data buffers */
#define MAX_BUF 4
static void* volatile g_buf[MAX_BUF];
static unsigned g_geometry_flags[MAX_BUF];
static uint32_t g_slot_win[MAX_BUF][3]; /* w004a: the window seq each slot holds (0 = none) */
static SRWLOCK g_buf_lock = SRWLOCK_INIT;
static uint32_t g_serial;

static void buf_zero(unsigned char* b)
{
    memset(b, 0, HTW_BUF_BYTES);
    MemoryBarrier();
}

int ht16_attach_buffer(void* mapped,size_t size,const Ht16Geometry* geometry)
{
    if (!mapped || size < HTW_BUF_BYTES || (geometry &&
        ((geometry->count && !geometry->words) || geometry->count>(size-HTW_BUF_BYTES)/sizeof(uint32_t))))return 0;
    AcquireSRWLockExclusive(&g_buf_lock);
    int empty=-1;
    for(int i=0;i<MAX_BUF;++i){
        if(g_buf[i]==mapped){ReleaseSRWLockExclusive(&g_buf_lock);return 0;}
        if(!g_buf[i] && empty<0)empty=i;
    }
    if(empty>=0){
        buf_zero((unsigned char*)mapped);
        if(geometry && geometry->count)memcpy((unsigned char*)mapped+HTW_BUF_BYTES,geometry->words,geometry->count*sizeof(uint32_t));
        g_geometry_flags[empty]=geometry?geometry->flags:0;
        g_slot_win[empty][0]=g_slot_win[empty][1]=g_slot_win[empty][2]=0;
        g_buf[empty]=mapped;
    }
    ReleaseSRWLockExclusive(&g_buf_lock);
    return empty>=0;
}
int wet_attach(void* mapped){return ht16_attach_buffer(mapped,HTW_BUF_BYTES,NULL);}

void wet_detach(void* mapped)
{
    int i;
    AcquireSRWLockExclusive(&g_buf_lock);
    for (i = 0; i < MAX_BUF; i++)
        if (g_buf[i] == mapped) {g_buf[i] = NULL;g_geometry_flags[i]=0;}
    ReleaseSRWLockExclusive(&g_buf_lock);
}

void wet_publish(const HtGwData* d) { wet_publish_all(d, NULL, NULL, 0, NULL); }
void wet_publish_sh(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq)
{
    wet_publish_all(d, values64, window, win_seq, NULL);
}

/* w004a: the slot that is written was the current one 2 publishes (200 ms) ago and is not read by any draw now (STUDY 1.6);
 * the values and the window it gets always belong together (the shaders read the control word once). Only the worker calls the
 * publish functions (g_slot_win is worker-only). */
void wet_publish_all(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80)
{
    wet_publish_all_ib(d, values64, window, win_seq, ev80, NULL, 0u, NULL);
}

void wet_publish_all_ib(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                        unsigned nib, const void* o30)
{
    wet_publish_all_e(d, values64, window, win_seq, ev80, ib, nib, o30, NULL, NULL);
}

void wet_publish_all_e(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                       unsigned nib, const void* o30, const void* eib, const void* esh64)
{
    wet_publish_all_e2(d, values64, window, win_seq, ev80, ib, nib, o30, eib, esh64, NULL);
}

void wet_publish_all_e2(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                        unsigned nib, const void* o30, const void* eib, const void* esh64, const void* dm1040)
{
    wet_publish_all_e3(d, values64, window, win_seq, ev80, ib, nib, o30, eib, esh64, dm1040, 0);
}

void wet_publish_all_e3(const HtGwData* d, const void* values64, const void* window, uint32_t win_seq, const void* ev80, const void* ib,
                        unsigned nib, const void* o30, const void* eib, const void* esh64, const void* dm1040, int ib_copy)
{
    int i;
    if (!ib || nib > HTW_IB_MAX) nib = ib ? HTW_IB_MAX : 0u;
    AcquireSRWLockShared(&g_buf_lock);
    g_serial++;
    for (i = 0; i < MAX_BUF; i++) {
        unsigned char* b = (unsigned char*)g_buf[i];
        volatile LONG* ctrl;
        LONG cur, next;
        if (!b) continue;
        ctrl = (volatile LONG*)b;
        cur = *ctrl;
        if (cur < 0 || cur > 2) cur = 0;
        next = (cur + 1) % 3;
        memcpy(b + HTW_SLOT_OFF(next), d, sizeof *d);
        if (values64) memcpy(b + HTW_SLOT_OFF(next) + 4416u, values64, 64);
        else memset(b + HTW_SLOT_OFF(next) + 4416u, 0, 64); /* mode 0: the w003b output */
        /* w004b: the enemy values in the same slot, before the control word changes (w005 SHADER 3) */
        /* w009: e015's offsets in the enemy half: 32 bytes at +0, 48 at +4128; the indoor boxes at +4480, the shelter values at +7568 */
        if (ev80) {
            memcpy(b + HTW_SLOT_OFF(next) + HTW_EV_OFF_BYTES, ev80, HTW_EV_HEAD_BYTES);
            memcpy(b + HTW_SLOT_OFF(next) + HTW_EV2_OFF_BYTES, (const unsigned char*)ev80 + HTW_EV_HEAD_BYTES, HTW_EV_BYTES - HTW_EV_HEAD_BYTES);
        } else {
            memset(b + HTW_SLOT_OFF(next) + HTW_EV_OFF_BYTES, 0, HTW_EV_HEAD_BYTES); /* view 0: the game's pixels */
            memset(b + HTW_SLOT_OFF(next) + HTW_EV2_OFF_BYTES, 0, HTW_EV_BYTES - HTW_EV_HEAD_BYTES);
        }
        if (eib) memcpy(b + HTW_SLOT_OFF(next) + HTW_EIB_OFF_BYTES, eib, HTW_EIB_BYTES);
        else memset(b + HTW_SLOT_OFF(next) + HTW_EIB_OFF_BYTES, 0, 16u); /* count 0: no enemy indoor box */
        if (esh64) memcpy(b + HTW_SLOT_OFF(next) + HTW_ESH_OFF_BYTES, esh64, 64u);
        else memset(b + HTW_SLOT_OFF(next) + HTW_ESH_OFF_BYTES, 0, 64u);   /* mode 0: no shelter map for the enemies */
        ht20_frame_write(b + HTW_SLOT_OFF(next), HTW_SLOT_BYTES);
        if (dm1040) memcpy(b + HTW_SLOT_OFF(next) + HTW_EDM_OFF_BYTES, dm1040, HTW_EDM_BYTES); /* w010: the dry records (e015 7680..8719) */
        /* w005: the indoor box records and their count (the header pad), before the control word changes */
        ((HtGwData*)(b + HTW_SLOT_OFF(next)))->h.pad[0] = nib;
        if (ib && (nib || ib_copy)) memcpy(b + HTW_SLOT_OFF(next) + HTW_IB_OFF_BYTES, ib, HTW_IB_BLOCK_BYTES); /* w008: records, planes, table (7616); r3: + the wet block */
        if (window && win_seq && g_slot_win[i][next] != win_seq) {
            memcpy(b + HTW_SLOT_OFF(next) + 8192u, window, 59456u - 8192u);
            if (o30) { /* w008 (WET-14 / 15): the window's open30 block and the table's buckets 49..80, with the window (same seq) */
                memcpy(b + HTW_SLOT_OFF(next) + HTW_O30_OFF, o30, HTW_O30_BYTES);
                memcpy(b + HTW_SLOT_OFF(next) + HTW_O30X_OFF, (const unsigned char*)o30 + HTW_O30_BYTES, HTW_O30X_BYTES);
            }
            g_slot_win[i][next] = win_seq;
        }
        MemoryBarrier();
        ((volatile LONG*)b)[1] = (LONG)g_serial;
        if(g_geometry_flags[i]){
            uint32_t packed=0;
            if(values64)memcpy(&packed,(const unsigned char*)values64+48,4);
            Ht16Geometry active={0};
            active.flags=g_geometry_flags[i];
            unsigned area=packed>>8,sub=packed&255u;
            if(area<21u || area>36u || sub>2u)active.flags=0;
            ht16_geometry_frame(b+HTW_SLOT_OFF(next),HTW_SLOT_BYTES,&active,area*100u+sub);
        }
        MemoryBarrier();
        InterlockedExchange(ctrl, next); /* the shaders switch to the complete slot */
    }
    ReleaseSRWLockShared(&g_buf_lock);
}

void wet_force_dcyl(void)
{
    int i, s;
    AcquireSRWLockShared(&g_buf_lock);
    for (i = 0; i < MAX_BUF; i++) {
        unsigned char* b = (unsigned char*)g_buf[i];
        if (!b) continue;
        for (s = 0; s < 3; s++) {
            volatile LONG* f = (volatile LONG*)(b + HTW_SLOT_OFF(s) + HTW_EV_OFF_BYTES + 4u);
            LONG v = *f;
            while ((v & 1) && !(v & 2)) {
                const LONG o = InterlockedCompareExchange(f, v | 2, v);
                if (o == v) break;
                v = o;
            }
        }
    }
    ReleaseSRWLockShared(&g_buf_lock);
}

void wet_publish_rt(float rt)
{
    int i;
    AcquireSRWLockShared(&g_buf_lock);
    for (i = 0; i < MAX_BUF; i++) {
        unsigned char* b = (unsigned char*)g_buf[i];
        LONG cur;
        if (!b) continue;
        cur = *(volatile LONG*)b;
        if (cur < 0 || cur > 2) continue;
        *(volatile float*)(b + HTW_SLOT_OFF(cur) + offsetof(HtGwData, extra) + offsetof(HtGwExtra, rT)) = rt;
    }
    ReleaseSRWLockShared(&g_buf_lock);
}

/* w004b: feet x, y, z + inner radius into the current slot (w009: enemy +4128) with one aligned 16-byte store (w004_study 1.6: a
 * torn write would only mix two 10 ms positions). The flag bit (enemy +4) comes with the 100 ms publish. */
void wet_publish_ew_pos(const float xyzr[4])
{
    int i;
    __m128 v = _mm_loadu_ps(xyzr);
    AcquireSRWLockShared(&g_buf_lock);
    for (i = 0; i < MAX_BUF; i++) {
        unsigned char* b = (unsigned char*)g_buf[i];
        LONG cur;
        if (!b) continue;
        cur = *(volatile LONG*)b;
        if (cur < 0 || cur > 2) continue;
        _mm_store_ps((float*)(b + HTW_SLOT_OFF(cur) + HTW_EV2_OFF_BYTES), v); /* w009: enemy +4128 */
    }
    ReleaseSRWLockShared(&g_buf_lock);
}

void wet_publish_off(void)
{
    int i;
    AcquireSRWLockShared(&g_buf_lock);
    for (i = 0; i < MAX_BUF; i++)
        if (g_buf[i]) { buf_zero((unsigned char*)g_buf[i]); g_slot_win[i][0] = g_slot_win[i][1] = g_slot_win[i][2] = 0; }
    ReleaseSRWLockShared(&g_buf_lock);
}
