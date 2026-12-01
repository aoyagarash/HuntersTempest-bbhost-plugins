/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_ui.h - w003b settings window (a separate top-level window over the game, EP-style: WS_POPUP owned by the game
 * window, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, shown only while the game window is in the foreground; mouse
 * only, it never takes the keyboard focus). Opened / closed with menu_key (default Home), polled with GetAsyncKeyState while
 * the game window (or this window) is in the foreground - no hooks, no hotkey registration.
 * user32 / gdi32 / imm32 are NOT imported: their functions are looked up with GetModuleHandleW (no LoadLibrary) when the UI
 * thread starts; shadPS4.exe imports all three, so nothing new is loaded. A missing one = no window (logged).
 * The UI thread starts from the worker thread (never in DllMain). */
#pragma once
#include <windows.h>
#include "htwet_wet.h"

#define HTUI_LINES 24 /* 12 live rows each for ground and enemy. */
#define HTUI_KEYS 5    /* w007: key_ground_wet, key_look, key_view, key_shelter, key_film_gloss (htwet.ini; none by default) */
extern const char* const HTUI_KEY_INI[HTUI_KEYS];
/* w007: worker -> UI: the row keys (virtual keys, 0 = none) after each INI reload */
void htui_publish_keys(const int vk[HTUI_KEYS]);

/* worker -> UI: the settings now in force (after start and every INI reload) and the 1 Hz status text (UTF-8) */
/* w004b: enemy_at_start = 1 when the enemy families were patched at the game start (patch = 1 and enemy = 1 then) */
void htui_publish_cfg(const HtWetCfg* c, int patch_at_start, int enemy_at_start, int menu_vk, const char* menu_name);
void htui_publish_status(const char* const* lines, int n);
/* r3: the ground Status page's "Wet boxes" row (only when a wet-box file was there at the start: htui_set_wb_row before htui_start) */
void htui_set_wb_row(int on);
void htui_publish_wb(const char* line);
/* w005: whether the floors use WET-13 this run (0: the Indoor boxes row shows "（次の起動から）") */
void htui_publish_ib(int tmpl);
/* UI -> worker: 1 once after the window wrote htwet.ini (the worker then runs its INI reload at once) */
int htui_take_kick(void);

/* menu_key text -> virtual key (0 = none / switched off); unknown text -> -1 */
int htui_key_of(const char* name);
void htui_set_title(const wchar_t* title); /* HTL-1: "HT Wet 設定（Lantern）" in Lantern mode */

/* starts the UI thread (once; holds a module reference) / asks it to stop and waits up to 2 s */
void htui_start(HMODULE self, const wchar_t* ini_path);
void htui_stop(void);
/* information for the log: 1 running, 0 not started, -1 refused (a user32 / gdi32 function missing) */
int htui_state(void);

#ifdef HTWET_UI_SEAM
/* TEST ONLY (w003b_check): the foreground window and the key state come from these instead of user32 */
extern HWND (*htui_seam_foreground)(void);
extern SHORT (*htui_seam_key)(int vk);
HWND htui_test_window(void);
int htui_test_value_box(int row, RECT* r);   /* client rect of row's value box (1 = ok) */
int htui_test_list_item(int item, RECT* r);  /* client rect of the open list's item */
int htui_test_open(void);                    /* 1 while the window is meant to be open */
int htui_test_list_row(void);                /* the row whose list is open, -1 none */
int htui_test_rows(void);
const char* htui_test_row_key(int row);
int htui_test_row_values(int row);
const char* htui_test_row_value(int row, int i);
int htui_test_row_now(int row, const HtWetCfg* c);  /* w007: the row's value index for these settings */
int htui_test_key(int i);                           /* w007: the UI thread's row key i */
int htui_test_shared_key(int i);                    /* w007: the published row key i */
#endif
