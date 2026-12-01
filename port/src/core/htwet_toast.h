/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_toast.h - r2h2 B (Lantern, bbhost parity): the on-screen line after F6 / F7 / F8 / Shift+F6..F8.
 * bbhost's HT plugin shows "<label>: <value>" for 4.0 s at the bottom left (show_text(text, 4.0, 0.02, 0.96, 0.7, LEFT | BOTTOM)) and
 * holds its "preparing" line back until that ends (g_key_text_until). The same here:
 *   - the text: bbhost's labels and value names (GW_LBL_*, kViews, On / Off, HT_GW_FILM / PGLOSS / AMOUNT_NAMES), by key row;
 *   - the timing: htt_key_at (the UI thread, at the key) -> the line for HTT_KEY_SECONDS; the prep line waits while it shows;
 *   - the route: the present-time notice (htwet_notice.c) when it can draw, else a small GDI toast window (htwet_ui.c).
 *     Streamline on an NVIDIA GPU (vendor 0x10DE) never draws at present (DLSS-G may own the swapchain); Streamline on another
 *     vendor draws at present as without Streamline (DLSS-G cannot run there).
 * No allocation, no Vulkan; one SRW lock for the texts. The route line is logged once when the route is first used, and again only
 * when it changes. */
#pragma once
#include <stdint.h>
#include <wchar.h>

#define HTT_KEY_SECONDS 4.0
#define HTT_VENDOR_NVIDIA 0x10DEu
enum { HTT_ROUTE_NONE = 0, HTT_ROUTE_PRESENT = 1, HTT_ROUTE_GDI = 2 };

/* rows = htw_controls.h HT16_VIEW .. HT16_AMOUNT (1..6); NULL / 0 for any other */
const char* htt_label(int row);
int htt_value_count(int row);
const char* htt_value(int row, int i);
/* "<label>: <value i>" (bbhost's snprintf "%s: %s"); 1 = written */
int htt_key_text(int row, int i, char* o, int n);

/* QPC seconds (the clock of every caller below) */
double htt_now(void);
/* a key toast starts now (UI thread) */
void htt_key_at(double now, const char* text);
/* 1 while a key toast shows (copies its text; *seq = its number, changes with every key) */
int htt_key_line(double now, char* o, int n, long* seq);
/* the prep line as the notice would show it now (worker; vis 0 = none); text = the notice's own words */
void htt_set_prep(int vis, const wchar_t* text);
int htt_prep_line(wchar_t* o, int n);

/* the route rules (pure): present-time hooks on this chain / vendor, and the route for the toasts */
int htt_present_hooks_ok(int streamline, uint32_t vendor);
int htt_route_rule(int streamline, uint32_t vendor, int notice_can_draw);
/* r3 B4: the vendor for instance-level lookups and the route (any NVIDIA device -> NVIDIA) and for one device's own lookups */
uint32_t htt_inst_vendor(int nv_any, uint32_t last);
uint32_t htt_dev_vendor(uint32_t dev, int nv_any, uint32_t last);
/* worker, every tick: the route now and why (logged on first use / change; why NULL = not logged: shadPS4, whose route is always the
 * present-time notice as before) */
void htt_set_route(int route, const char* why);
int htt_route(void);
