/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_enemy.c - see htwet_enemy.h. The flow is e005 ht_enemy_wet_debug.c's on_frame (W 529-548, enter_area 532-546,
 * set_timing 717-728, the data 860-886) on w004a's 100 ms worker step: the rain is w004a's (ht_gw_rain_eval of the same flags,
 * without the test stone), the in-world clock runs while the player's block is known (w004a's floor rule). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "htwet_enemy.h"
#include "ht20_frame.h"
#include "../ew/ht_ew_area.h"
#include "../ew/ht_ew_seam.h" /* w007: e009 map meters + e011 warp dry (unchanged copy of e011's) */
#include "../ht/ht_gw_rain.h"

const float HTEW_STR[3][6] = {{0.26f, 0.051f, 0.15f, 0.60f, 0.02f, 0.05f},
                              {0.388f, 0.051f, 0.25f, 0.70f, 0.02f, 0.10f},
                              {0.48f, 0.051f, 0.35f, 0.78f, 0.02f, 0.15f}};

static HtEwArea g_area;
static int g_last_timing = -1, g_rain_last = -1;
static double g_rain_s;
static HtEwStatus g_st;
static int g_mm_ht = 0;                 /* w007: e009 mm_rain - the HT weather (held outside the HT maps) */
static int g_mm_rain[HT_EW_SLOTS];
#define NMSG 8
static char g_msg[NMSG][200];
static int g_msg_r, g_msg_w;

static void msg(const char* fmt, ...)
{
    va_list ap;
    if (g_msg_w - g_msg_r >= NMSG) return;
    va_start(ap, fmt);
    _vsnprintf_s(g_msg[g_msg_w % NMSG], 200, _TRUNCATE, fmt, ap);
    va_end(ap);
    g_msg_w++;
}

int ew_take_msg(char* out, int n)
{
    if (g_msg_r == g_msg_w) return 0;
    strncpy_s(out, (size_t)n, g_msg[g_msg_r % NMSG], _TRUNCATE);
    g_msg_r++;
    return 1;
}

void ew_init(void)
{
    ht_ew_area_init(&g_area);
    g_last_timing = -1;
    g_rain_last = -1;
    g_rain_s = 0.0;
    memset(&g_st, 0, sizeof g_st);
    g_st.slot = -1;
    g_msg_r = g_msg_w = 0;
    g_mm_ht = 0;
    memset(g_mm_rain, 0, sizeof g_mm_rain);
}

static double rate_of(int timing) { return timing == HTW_TIMING_AUTO_FAST ? HT_EW_FAST : 1.0; }

void ew_step(const HtWetCfg* c, double dt, int rain, int have_block, uint32_t block, const HtGwRain* rs, int warp_now)
{
    const double rate = rate_of(c->etiming);
    if (!(dt > 0.0)) dt = 0.0;
    if (dt > 0.25) dt = 0.25;
    if (c->etiming != g_last_timing) { /* e005 set_timing: Auto fast starts the current slot over at dry */
        if (g_last_timing >= 0 && c->etiming == HTW_TIMING_AUTO_FAST && g_area.cur >= 0) {
            msg("[enemy] timing Auto fast: the W of %s starts over at dry (was %.2f); every rate x10", ht_gw_slot_name(g_area.cur), g_area.W[g_area.cur]);
            ht_ew_area_restart(&g_area);
        }
        if (g_last_timing >= 0) msg("[enemy] timing %s", HTW_TIMING_NAMES[c->etiming]);
        g_last_timing = c->etiming;
    }
    if (have_block) {
        const int slot = ht_gw_slot_of(block);
        if (slot != g_area.cur) {
            const double before = slot >= 0 && slot < HT_EW_SLOTS && g_area.seen[slot] ? g_area.W[slot] : 0.0;
            const double away = ht_ew_area_enter(&g_area, slot, rate);
            g_rain_s = 0.0;
            msg("[enemy] area %s: %s, W %.3f -> %.3f (in-world clock %.1f s, timing %s)", ht_gw_slot_name(slot),
                away < 0.0 ? "first visit, starts dry" : c->mm ? "back (map meters: it kept running)" : "back, the time away dried in closed form",
                before, ht_ew_area_now(&g_area), g_area.t, HTW_TIMING_NAMES[c->etiming]);
        }
    }
    if (warp_now) { /* w007: e011 warp_poll - the ground's warp (htwet_wet.c, the same ht_gw_warp.c) starts every slot's W dry */
        ht_ew_seam_dry(&g_area);
        g_rain_s = 0.0;
        msg("[enemy] warp: all map meters reset to dry (W of %s 0)", g_area.cur >= 0 ? ht_gw_slot_name(g_area.cur) : "-");
    }
    if (g_rain_last >= 0 && rain != g_rain_last) g_rain_s = 0.0;
    g_rain_last = rain;
    ht_ew_area_step(&g_area, have_block ? dt : 0.0, rain, rate);
    if (c->mm && rs) { /* w007: e009 map meters (after the current slot's step, e011's order) */
        if (rs->have_block && rs->map >= 0 && rs->map < HT_GW_RAIN_MAPS) g_mm_ht = rs->ht ? 1 : 0;
        ht_ew_seam_rains(g_area.cur, rain, g_mm_ht, rs->test, g_mm_rain);
        ht_ew_seam_area(&g_area, have_block ? dt : 0.0, g_mm_rain, rate);
    }
    if (have_block && rain) g_rain_s += dt;
    g_st.slot = g_area.cur;
    g_st.W_auto = ht_ew_area_now(&g_area);
    g_st.W = c->etiming == HTW_TIMING_FULL ? (rain ? 1.0 : 0.0) : g_st.W_auto;
    g_st.rain_s = g_rain_s;
    g_st.clock = g_area.t;
}

void ew_values(const HtWetCfg* c, int on, int have_pos, const float pos[3], HtEwValues* v)
{
    const int s = c->estrength >= 0 && c->estrength < 3 ? c->estrength : 1;
    memset(v, 0, sizeof *v);
    ht20_options(c->plants, c->room_edge_smooth);
    v->view = !on || !c->gw_on || !c->enemy ? 0u : c->eview == HTW_EV_WET ? 2u : c->eview == HTW_EV_TINT ? 1u : 0u;
    v->flags = have_pos ? 1u : 0u;
    v->layout = 2u; /* w009: e015's layout 2 */
    v->W = (float)g_st.W;
    v->PR = HTEW_STR[s][0];
    v->PG = HTEW_STR[s][1];
    v->dark = HTEW_STR[s][2];
    if (have_pos) {
        v->feet[0] = pos[0];
        v->feet[1] = pos[1];
        v->feet[2] = pos[2];
    }
    v->radius = HTEW_RADIUS;
    v->height = HTEW_HEIGHT;
    v->margin_r = HTEW_MARGIN_R;
    v->margin_h = HTEW_MARGIN_H;
    v->tint = HTEW_TINT;
    v->edge = 0.0f; /* w009: ew_values_boxes fills it (and count) from the ground's data of the same publish */
    v->gloss = HTEW_STR[s][3];
    v->f0 = HTEW_STR[s][4];
    v->kb = HTEW_STR[s][5];
    g_st.view = v->view;
    g_st.on = on;
}

void ew_status(HtEwStatus* s) { *s = g_st; }

void ew_values_boxes(HtEwValues* v, uint32_t count, float edge)
{
    v->count = count;
    v->edge = edge;
}

void ew_shelter_values(int on, float ground_mode, float seq, uint32_t block, float over2, float crc16, float load, float out[16])
{
    memset(out, 0, 16 * sizeof(float));
    out[0] = 0.15f;  /* e014 ht_ew_sh_host.inc 356-362: eps top wall, eps characters (HT_EW_SH_CHAR_EPS), floor margin, split softness */
    out[1] = 0.15f;
    out[2] = 0.5f;
    out[3] = 0.25f;
    out[4] = 4.0f;   /* band, far fade, own-cell rule 1 (the ground's default Room edge Smooth), 0 */
    out[5] = 8.0f;
    out[6] = 1.0f;
    out[8] = on && ground_mode > 0.0f ? 1.0f : 0.0f; /* mode: the ground's window is on the GPU (no second copy) */
    out[9] = seq;
    out[12] = (float)(((block >> 24) & 0xffu) * 100u + ((block >> 16) & 0xffu));
    out[13] = over2;
    out[14] = crc16;
    out[15] = load;
}
