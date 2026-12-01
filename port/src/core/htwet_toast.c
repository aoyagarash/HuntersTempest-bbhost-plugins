/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_toast.c - r2h2 B: see htwet_toast.h. C only, static tables. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "htwet_toast.h"
#include "htw_controls.h"
#include "htwet_log.h"

/* bbhost's HT plugin (2.0.0 fix4 ht_ground_wet_debug.c 535-557 GW_LBL_*, 694 kViews,
 * 2277-2341 the key handler; ht_gw_puddle.c 25 / 27 / 203 the value names), copied as text */
static const char* const kViewV[] = {"Wet", "Debug", "Wet+Debug", "Mask", "Shelter", "Tint", "Grid"};
static const char* const kOnOff[] = {"On", "Off"};
static const char* const kFilmV[] = {"Match Wetness", "0.75", "0.65", "0.55", "0.45"};
static const char* const kPoolV[] = {"0.99", "0.93", "0.88"};
static const char* const kAmountV[] = {"Match Wetness", "0.30", "0.40", "0.48"};
typedef struct TRow { const char* label; const char* const* v; int n; } TRow;
static const TRow kRows[HT16_AMOUNT + 1] = {
    {NULL, NULL, 0},
    {"View", kViewV, 7},           /* HT16_VIEW   F6        GW_LBL_VIEW   (the key: Wet <-> Mask) */
    {"Rain", kOnOff, 2},           /* HT16_RAIN   F7        GW_LBL_RAIN */
    {"Ground wet", kOnOff, 2},     /* HT16_GROUND F8        GW_LBL_GW */
    {"Film gloss", kFilmV, 5},     /* HT16_FILM   Shift+F6  GW_LBL_FILM */
    {"Pool gloss", kPoolV, 3},     /* HT16_POOL   Shift+F7  GW_LBL_PGLOSS */
    {"Puddle amount", kAmountV, 4} /* HT16_AMOUNT Shift+F8  GW_LBL_AMOUNT */
};

const char* htt_label(int row) { return row > HT16_NONE && row <= HT16_AMOUNT ? kRows[row].label : NULL; }
int htt_value_count(int row) { return row > HT16_NONE && row <= HT16_AMOUNT ? kRows[row].n : 0; }
const char* htt_value(int row, int i) { return i >= 0 && i < htt_value_count(row) ? kRows[row].v[i] : NULL; }
int htt_key_text(int row, int i, char* o, int n)
{
    const char* l = htt_label(row);
    const char* v = htt_value(row, i);
    if (!o || n < 1) return 0;
    o[0] = 0;
    if (!l || !v) return 0;
    return _snprintf_s(o, (size_t)n, _TRUNCATE, "%s: %s", l, v) > 0;
}

double htt_now(void)
{
    static LONG64 fq;
    LARGE_INTEGER q;
    if (!fq) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        fq = f.QuadPart;
    }
    QueryPerformanceCounter(&q);
    return (double)q.QuadPart / (double)fq;
}

static SRWLOCK g_tl = SRWLOCK_INIT;
static char g_ktext[96];
static double g_kuntil = -1.0e9;
static volatile LONG g_kseq, g_used;
static wchar_t g_ptext[96];
static int g_pvis;
static volatile LONG g_route;
static int g_route_logged = -1;

void htt_key_at(double now, const char* text)
{
    AcquireSRWLockExclusive(&g_tl);
    strncpy_s(g_ktext, sizeof g_ktext, text ? text : "", _TRUNCATE);
    g_kuntil = now + HTT_KEY_SECONDS; /* bbhost: show_text(text, 4.0f, ...); g_key_text_until = g_mono + 4.0 */
    g_kseq++;
    ReleaseSRWLockExclusive(&g_tl);
    InterlockedExchange(&g_used, 1);
}

int htt_key_line(double now, char* o, int n, long* seq)
{
    int on;
    AcquireSRWLockShared(&g_tl);
    on = now < g_kuntil;
    if (on && o && n > 0) strncpy_s(o, (size_t)n, g_ktext, _TRUNCATE);
    if (seq) *seq = (long)g_kseq;
    ReleaseSRWLockShared(&g_tl);
    if (!on && o && n > 0) o[0] = 0;
    return on;
}

void htt_set_prep(int vis, const wchar_t* text)
{
    AcquireSRWLockExclusive(&g_tl);
    g_pvis = vis && text && text[0];
    if (g_pvis) wcsncpy_s(g_ptext, 96, text, _TRUNCATE);
    else g_ptext[0] = 0;
    ReleaseSRWLockExclusive(&g_tl);
    if (vis) InterlockedExchange(&g_used, 1);
}

int htt_prep_line(wchar_t* o, int n)
{
    int vis;
    AcquireSRWLockShared(&g_tl);
    vis = g_pvis;
    if (o && n > 0) wcsncpy_s(o, (size_t)n, vis ? g_ptext : L"", _TRUNCATE);
    ReleaseSRWLockShared(&g_tl);
    return vis;
}

/* the present-time hooks (swapchain / present / queues): r2's F8 rule kept them off the whole Streamline chain; r2h2: only on an
 * NVIDIA GPU (DLSS-G may own the swapchain) or while the GPU is not known yet (before the app's vkCreateDevice) */
int htt_present_hooks_ok(int streamline, uint32_t vendor) { return !streamline || (vendor != 0u && vendor != HTT_VENDOR_NVIDIA); }
/* r3 B4 (r2h2 verifier 4): the vendor a lookup is decided by. No device named (instance level) and the route: NVIDIA once ANY NVIDIA
 * device was made (a later device on another GPU cannot flip it), else the last device's vendor (0 = none yet). A device-level
 * lookup: that device's own vendor when it is known. */
uint32_t htt_inst_vendor(int nv_any, uint32_t last) { return nv_any ? HTT_VENDOR_NVIDIA : last; }
uint32_t htt_dev_vendor(uint32_t dev, int nv_any, uint32_t last) { return dev ? dev : htt_inst_vendor(nv_any, last); }
int htt_route_rule(int streamline, uint32_t vendor, int notice_can_draw)
{
    if (streamline && vendor == HTT_VENDOR_NVIDIA) return HTT_ROUTE_GDI;
    return notice_can_draw ? HTT_ROUTE_PRESENT : HTT_ROUTE_GDI;
}

void htt_set_route(int route, const char* why)
{
    InterlockedExchange(&g_route, route);
    if (!why || !g_used || route == g_route_logged) return; /* logged when first used, then on a change; why NULL = never (shadPS4) */
    g_route_logged = route;
    htlog_printf("[toast] the key toasts and the prep line are drawn by %s: %s",
                 route == HTT_ROUTE_PRESENT ? "the present-time notice (bottom left, in the game picture)"
                 : route == HTT_ROUTE_GDI   ? "a GDI toast window (bottom left of the game window)"
                                            : "nothing",
                 why && why[0] ? why : "-");
}
int htt_route(void) { return (int)g_route; }
