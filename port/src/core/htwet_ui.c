/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_ui.c - w003b settings window; see htwet_ui.h.
 *
 * Safety (shadPS4's vectored handler shuts the emulator down on ANY exception it does not handle, also first-chance ones):
 *   - C only, no C++ exceptions, no __try, no RaiseException, no OutputDebugString, no thread naming by exception;
 *   - no COM, no common controls, no edit / combo box: one custom-drawn window (GDI), so no text input exists;
 *   - IME and the text frame service are disabled for this thread before its first window (ImmDisableIME /
 *     ImmDisableTextFrameService with this thread's id); the window never takes the focus (WS_EX_NOACTIVATE,
 *     WM_MOUSEACTIVATE -> MA_NOACTIVATE), so no IME context is ever activated on it;
 *   - WM_GETOBJECT returns 0 (no accessibility proxy is created in-process);
 *   - never SetForegroundWindow / SetFocus / SetActiveWindow; shown with SWP_NOACTIVATE only;
 *   - DPI: this thread is per-monitor aware (v2) when the system has it; sizes follow GetDpiForWindow of the game window.
 * Writes only htwet.ini (through htwet_iniw.h) and its own ".htwet-new" temporary next to it. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_ui.h"
#include "htw_controls.h" /* w016L: the S1 key rows */
#include "htwet_lantern.h"
#include "htwet_log.h"
#include "htwet_toast.h" /* r2h2 B: the key toasts (bbhost parity) */
#include "../common/htwet_ini.h"
#include "../common/htwet_iniw.h"
#include "../ht/ht_gw_puddle.h"
#include "../ht/ht_gw_wall.h"
#include "../ht/ht_gw_sheen.h"
#include "../ht/ht_gw_extra.h"

/* ---------------------------------------------------------------- user32 / gdi32 / imm32 (looked up, never loaded) */
typedef struct UiApi {
    ATOM(WINAPI* RegisterClassExW)(const WNDCLASSEXW*);
    BOOL(WINAPI* UnregisterClassW)(LPCWSTR, HINSTANCE);
    HWND(WINAPI* CreateWindowExW)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
    BOOL(WINAPI* DestroyWindow)(HWND);
    LRESULT(WINAPI* DefWindowProcW)(HWND, UINT, WPARAM, LPARAM);
    BOOL(WINAPI* PeekMessageW)(LPMSG, HWND, UINT, UINT, UINT);
    LRESULT(WINAPI* DispatchMessageW)(const MSG*);
    DWORD(WINAPI* MsgWaitForMultipleObjects)(DWORD, const HANDLE*, BOOL, DWORD, DWORD);
    HWND(WINAPI* GetForegroundWindow)(void);
    DWORD(WINAPI* GetWindowThreadProcessId)(HWND, LPDWORD);
    BOOL(WINAPI* EnumWindows)(WNDENUMPROC, LPARAM);
    BOOL(WINAPI* IsWindow)(HWND);
    BOOL(WINAPI* IsWindowVisible)(HWND);
    BOOL(WINAPI* IsIconic)(HWND);
    HWND(WINAPI* GetWindow)(HWND, UINT);
    int(WINAPI* GetClassNameW)(HWND, LPWSTR, int);
    BOOL(WINAPI* GetClientRect)(HWND, LPRECT);
    BOOL(WINAPI* ClientToScreen)(HWND, LPPOINT);
    BOOL(WINAPI* SetWindowPos)(HWND, HWND, int, int, int, int, UINT);
    BOOL(WINAPI* ShowWindow)(HWND, int);
    BOOL(WINAPI* InvalidateRect)(HWND, const RECT*, BOOL);
    HDC(WINAPI* BeginPaint)(HWND, LPPAINTSTRUCT);
    BOOL(WINAPI* EndPaint)(HWND, const PAINTSTRUCT*);
    int(WINAPI* FillRect)(HDC, const RECT*, HBRUSH);
    int(WINAPI* FrameRect)(HDC, const RECT*, HBRUSH);
    int(WINAPI* DrawTextW)(HDC, LPCWSTR, int, LPRECT, UINT);
    SHORT(WINAPI* GetAsyncKeyState)(int);
    HCURSOR(WINAPI* LoadCursorW)(HINSTANCE, LPCWSTR);
    HCURSOR(WINAPI* SetCursor)(HCURSOR);
    BOOL(WINAPI* TrackMouseEvent)(LPTRACKMOUSEEVENT);
    BOOL(WINAPI* SetLayeredWindowAttributes)(HWND, COLORREF, BYTE, DWORD);
    HWND(WINAPI* GetAncestor)(HWND, UINT);
    UINT(WINAPI* GetDpiForWindow)(HWND);                      /* optional (Windows 10 1607+) */
    HANDLE(WINAPI* SetThreadDpiAwarenessContext)(HANDLE);     /* optional */
    HFONT(WINAPI* CreateFontW)(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR);
    BOOL(WINAPI* DeleteObject)(HGDIOBJ);
    HGDIOBJ(WINAPI* SelectObject)(HDC, HGDIOBJ);
    HDC(WINAPI* CreateCompatibleDC)(HDC);
    HBITMAP(WINAPI* CreateCompatibleBitmap)(HDC, int, int);
    BOOL(WINAPI* BitBlt)(HDC, int, int, int, int, HDC, int, int, DWORD);
    BOOL(WINAPI* DeleteDC)(HDC);
    int(WINAPI* SetBkMode)(HDC, int);
    COLORREF(WINAPI* SetTextColor)(HDC, COLORREF);
    HBRUSH(WINAPI* CreateSolidBrush)(COLORREF);
    BOOL(WINAPI* ImmDisableIME)(DWORD);                      /* optional */
    BOOL(WINAPI* ImmDisableTextFrameService)(DWORD);         /* optional */
} UiApi;
static UiApi A;
static const wchar_t* g_title = L"Hunter's Tempest 設定（shadPS4）"; /* HTL-1; 2.0.0: the product name (was "HT Wet 設定") */
void htui_set_title(const wchar_t* t) { if (t) g_title = t; }

static void* sym(HMODULE m, const char* n)
{
    FARPROC f = m ? GetProcAddress(m, n) : NULL;
    void* p;
    memcpy(&p, &f, sizeof p);
    return p;
}

#define NEED(m, name)                                     \
    do {                                                  \
        void* p_ = sym(m, #name);                         \
        if (!p_) { missing = #name; goto out; }           \
        memcpy(&A.name, &p_, sizeof p_);                  \
    } while (0)
#define OPT(m, name)                                      \
    do {                                                  \
        void* p_ = sym(m, #name);                         \
        memcpy(&A.name, &p_, sizeof p_);                  \
    } while (0)

static int api_bind(const char** why)
{
    const char* missing = NULL;
    HMODULE u = GetModuleHandleW(L"user32.dll"), g = GetModuleHandleW(L"gdi32.dll"), im = GetModuleHandleW(L"imm32.dll");
    memset(&A, 0, sizeof A);
    if (!u) { missing = "user32.dll not loaded"; goto out; }
    if (!g) { missing = "gdi32.dll not loaded"; goto out; }
    NEED(u, RegisterClassExW); NEED(u, UnregisterClassW); NEED(u, CreateWindowExW); NEED(u, DestroyWindow); NEED(u, DefWindowProcW);
    NEED(u, PeekMessageW); NEED(u, DispatchMessageW); NEED(u, MsgWaitForMultipleObjects); NEED(u, GetForegroundWindow);
    NEED(u, GetWindowThreadProcessId); NEED(u, EnumWindows); NEED(u, IsWindow); NEED(u, IsWindowVisible); NEED(u, IsIconic);
    NEED(u, GetWindow); NEED(u, GetClassNameW); NEED(u, GetClientRect); NEED(u, ClientToScreen); NEED(u, SetWindowPos);
    NEED(u, ShowWindow); NEED(u, InvalidateRect); NEED(u, BeginPaint); NEED(u, EndPaint); NEED(u, FillRect); NEED(u, FrameRect);
    NEED(u, DrawTextW); NEED(u, GetAsyncKeyState); NEED(u, LoadCursorW); NEED(u, SetCursor); NEED(u, TrackMouseEvent);
    NEED(u, SetLayeredWindowAttributes); NEED(u, GetAncestor);
    OPT(u, GetDpiForWindow); OPT(u, SetThreadDpiAwarenessContext);
    NEED(g, CreateFontW); NEED(g, DeleteObject); NEED(g, SelectObject); NEED(g, CreateCompatibleDC); NEED(g, CreateCompatibleBitmap);
    NEED(g, BitBlt); NEED(g, DeleteDC); NEED(g, SetBkMode); NEED(g, SetTextColor); NEED(g, CreateSolidBrush);
    if (im) { OPT(im, ImmDisableIME); OPT(im, ImmDisableTextFrameService); }
    return 1;
out:
    *why = missing;
    return 0;
}

#ifdef HTWET_UI_SEAM
HWND (*htui_seam_foreground)(void);
SHORT (*htui_seam_key)(int vk);
static HWND fg_window(void) { return htui_seam_foreground ? htui_seam_foreground() : A.GetForegroundWindow(); }
static SHORT key_state(int vk) { return htui_seam_key ? htui_seam_key(vk) : A.GetAsyncKeyState(vk); }
#else
static HWND fg_window(void) { return A.GetForegroundWindow(); }
static SHORT key_state(int vk) { return A.GetAsyncKeyState(vk); }
#endif

/* ---------------------------------------------------------------- shared with the worker */
static SRWLOCK g_sl = SRWLOCK_INIT;
static HtWetCfg g_sh_cfg;
static int g_sh_have, g_sh_patch0 = 1, g_sh_enemy0 = 1, g_sh_vk = VK_HOME;
static int g_sh_ib0 = 1; /* w005: 1 = the floors use WET-13 this run (the Indoor boxes row works now) */
static LONG g_sh_serial;
static char g_sh_key[24] = "Home";
static char g_sh_lines[HTUI_LINES][200];
static int g_wb_row;                 /* r3: the ground Status page has a 13th row "Wet boxes" (a wet-box file was there at the start; fixed
                                      * before the UI thread starts: no file = the 12 rows and the window of r2h2) */
static char g_sh_wb[200];
static volatile LONG g_kick;
static int g_sh_keys[HTUI_KEYS];          /* w007: the row keys (0 = none) */
const char* const HTUI_KEY_INI[HTUI_KEYS] = {"key_ground_wet", "key_look", "key_view", "key_shelter", "key_film_gloss"};
static const char* const KEY_ROW[HTUI_KEYS] = {"ground_wet_on", "wetness", "view", "shelter", "film_gloss"};

void htui_publish_keys(const int vk[HTUI_KEYS])
{
    int i;
    AcquireSRWLockExclusive(&g_sl);
    for (i = 0; i < HTUI_KEYS; i++) g_sh_keys[i] = vk ? vk[i] : 0;
    g_sh_serial++;
    ReleaseSRWLockExclusive(&g_sl);
}

void htui_publish_cfg(const HtWetCfg* c, int patch_at_start, int enemy_at_start, int menu_vk, const char* menu_name)
{
    int i;
    AcquireSRWLockExclusive(&g_sl);
    g_sh_cfg = *c;
    g_sh_have = 1;
    g_sh_patch0 = patch_at_start;
    g_sh_enemy0 = enemy_at_start;
    g_sh_vk = menu_vk;
    for (i = 0; menu_name && menu_name[i] && i < (int)sizeof g_sh_key - 1; i++) g_sh_key[i] = menu_name[i];
    g_sh_key[menu_name ? i : 0] = 0;
    g_sh_serial++;
    ReleaseSRWLockExclusive(&g_sl);
}

void htui_publish_ib(int tmpl)
{
    AcquireSRWLockExclusive(&g_sl);
    g_sh_ib0 = tmpl != 0;
    g_sh_serial++;
    ReleaseSRWLockExclusive(&g_sl);
}

void htui_set_wb_row(int on) { g_wb_row = on != 0; } /* r3: before htui_start */
void htui_publish_wb(const char* line) /* r3: the "Wet boxes" value (fix5 wb_status) */
{
    AcquireSRWLockExclusive(&g_sl);
    strncpy_s(g_sh_wb, sizeof g_sh_wb, line ? line : "", _TRUNCATE);
    ReleaseSRWLockExclusive(&g_sl);
}

void htui_publish_status(const char* const* lines, int n)
{
    int i;
    AcquireSRWLockExclusive(&g_sl);
    for (i = 0; i < HTUI_LINES; i++) {
        const char* s = i < n && lines[i] ? lines[i] : "";
        strncpy_s(g_sh_lines[i], sizeof g_sh_lines[i], s, _TRUNCATE);
    }
    ReleaseSRWLockExclusive(&g_sl);
}

int htui_take_kick(void) { return InterlockedExchange(&g_kick, 0) != 0; }

static int lc(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int eq_lc(const char* a, const char* b)
{
    while (*a && *b && lc((unsigned char)*a) == lc((unsigned char)*b)) { a++; b++; }
    return !*a && !*b;
}

int htui_key_of(const char* s)
{
    static const struct { const char* n; int vk; } K[] = {
        {"home", VK_HOME}, {"end", VK_END}, {"insert", VK_INSERT}, {"ins", VK_INSERT}, {"pageup", VK_PRIOR}, {"pgup", VK_PRIOR},
        {"pagedown", VK_NEXT}, {"pgdn", VK_NEXT}, {"pause", VK_PAUSE}, {"scrolllock", VK_SCROLL}, {"tab", VK_TAB},
        {"backspace", VK_BACK}, {"delete", VK_DELETE}, {"del", VK_DELETE}, {"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT},
        {"right", VK_RIGHT}, {"space", VK_SPACE}, {"enter", VK_RETURN}, {"escape", VK_ESCAPE}, {"esc", VK_ESCAPE},
        {"capslock", VK_CAPITAL}, {"numlock", VK_NUMLOCK}, {"apps", VK_APPS}, {"menu", VK_APPS}};
    int i, n = 0;
    if (!s) return -1;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s || eq_lc(s, "none") || eq_lc(s, "off")) return 0;
    for (i = 0; i < (int)(sizeof K / sizeof K[0]); i++)
        if (eq_lc(s, K[i].n)) return K[i].vk;
    if ((s[0] == 'f' || s[0] == 'F') && s[1] >= '1' && s[1] <= '9') {
        n = s[1] - '0';
        if (s[2] >= '0' && s[2] <= '9' && !s[3]) n = n * 10 + (s[2] - '0');
        else if (s[2]) n = 0;
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
        return -1;
    }
    if (!s[1] && ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return lc((unsigned char)s[0]) - 32;
    if (!s[1] && s[0] >= '0' && s[0] <= '9') return s[0];
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && s[2]) {
        for (i = 2, n = 0; s[i]; i++) {
            int c = lc((unsigned char)s[i]);
            if (c >= '0' && c <= '9') n = n * 16 + (c - '0');
            else if (c >= 'a' && c <= 'f') n = n * 16 + (c - 'a' + 10);
            else return -1;
            if (n > 0xFE) return -1;
        }
        return n >= 1 ? n : -1;
    }
    return -1;
}

/* ---------------------------------------------------------------- rows */
typedef struct Row {
    const char* key;      /* INI key */
    const wchar_t* en;    /* short English name (bbhost's menu label) */
    const wchar_t* ja;    /* Japanese label */
    int n;                /* values */
    const char* ini[8];   /* the INI text of each value (the names the code accepts) */
    const char* shown[8]; /* what the list shows (NULL: the INI text) */
    int sec;
    const char* help;
} Row;
static const Row ROWS[] = {
    {"rain", L"Rain", L"雨", 2, {"On", "Off"}, {NULL}, 0, "F7: Off stops all HT rain"},
    {"ground_wet_on", L"Ground wet", L"地面の濡れ", 2, {"On", "Off"}, {NULL}, 0, "F8: Off = dry, enemies+objects"},
    {"wetness", L"Wetness", L"濡れ方", 5, {"Light", "Medium", "Heavy", "Auto", "Auto fast"}, {NULL}, 0, "Auto: grows with rain."},
    {"enemy_wet", L"Enemy wet", L"敵と物の濡れ", 2, {"On", "Off"}, {NULL}, 0, "Off: enemies stay dry."},
    {"leaves", L"Leaves", L"葉", 2, {"On", "Off"}, {NULL}, 0, "Off: leaves stay vanilla."},
    {"shelter", L"Shelter", L"雨よけの層", 2, {"On", "Off"}, {NULL}, 0, "Roof data; Off = rain boxes only."}, /* 2.0.0 text */
    {"view", L"View", L"表示", 7, {"Wet", "Debug", "Wet+Debug", "Mask", "Shelter", "Tint", "Grid"}, {NULL}, 0, "F6: Wet <-> Mask, more views"},
    {"keys", L"Keys F6-F8", L"ショートカット", 2, {"true", "false"}, {"On", "Off"}, 0, "F6 F7 F8 and Shift+F6..F8."},
    {"walls", L"Walls", L"壁", 5, {"Match Wetness", "Off", "Light", "Medium", "Heavy"}, {NULL}, 1, "Wall wetness; Off = dry walls."}, /* 2.0.0 text */
    {"puddle_look", L"Puddle look", L"水たまりの見た目", 5, {"V0 Now", "V1 Mud", "V3 Mud+gaps", "V4 Clear 0.55", "V4 Clear 0.40"}, {NULL}, 1, "How puddles look."},
    {"puddle_dark", L"Puddle dark", L"水たまりの暗さ", 5, {"0.20", "0.35", "Vanilla 0.52", "0.70", "Off"}, {NULL}, 1, "Ratio to floor; not V4."},
    {"puddle_amount", L"Puddle amount", L"水たまりの量", 4, {"Match Wetness", "0.30", "0.40", "0.48"}, {NULL}, 1, "Shift+F8: how many puddles"},
    {"pool_size", L"Pool size", L"水面の広さ", 3, {"Small", "Vanilla", "All pool"}, {NULL}, 1, "Flat water in puddles."},
    {"film_gloss", L"Film gloss", L"膜のつや", 5, {"Match Wetness", "0.75", "0.65", "0.55", "0.45"}, {NULL}, 1, "Shift+F6: cap on film gloss"},
    {"film_dark", L"Film dark", L"膜の暗さ", 3, {"Match Wetness", "Medium", "Light"}, {NULL}, 1, "How dark the wet film is."},
    {"pool_gloss", L"Pool gloss", L"水面のつや", 3, {"0.99", "0.93", "0.88"}, {NULL}, 1, "Shift+F7: lower = wider shine"},
    {"ripples", L"Ripples", L"波紋", 3, {"Off", "Weak", "Strong"}, {NULL}, 2, "Rain rings on pools."},
    {"down_faces", L"Down faces", L"下向きの面", 4, {"Off", "30 deg", "45 deg", "60 deg"}, {NULL}, 2, "Wet slopes facing down."},
    {"puddle_slope", L"Puddle slope", L"水たまりができる傾き", 3, {"6-14 deg", "12-25 deg", "20-35 deg"}, {NULL}, 2, "Max slope with puddles."},
    {"slope_normal", L"Slope normal", L"傾きの測り方", 2, {"Face", "Vertex"}, {NULL}, 2, "Vertex: puddles steadier."},
    {"normal_check", L"Normal check", L"法線の確認", 2, {"true", "false"}, {"On", "Off"}, 2, "Test colours for normals."},
    {"shelter_edge", L"Room edge", L"屋内の境界", 2, {"Smooth", "Off"}, {NULL}, 2, "Dry rooms up to the door."},
    {"indoor_boxes", L"Indoor boxes", L"屋内の箱", 2, {"On", "Off"}, {NULL}, 2, "Listed rooms stay dry."}, /* 2.0.0 text */
    {"incidence30", L"Incidence 15", L"斜めの雨 15 度", 2, {"On", "Off"}, {NULL}, 2, "Slanted rain under eaves."}, /* 2.0.0 text */
    {"view", L"View", L"敵の表示", 3, {"Off", "Tint", "Wet"}, {NULL}, 4, "Tint: the wet range in cyan."},
    {"strength", L"Strength", L"敵の濡れの強さ", 3, {"Light", "Medium", "Heavy"}, {NULL}, 4, "How wet they look."},
};
#define NROWS ((int)(sizeof ROWS / sizeof ROWS[0]))

/* the current INI text of a row from the settings (w004b: by key, the rows moved) */
static const char* row_now(int r, const HtWetCfg* c)
{
    const char* k = ROWS[r].key;
    if(ROWS[r].sec==4) return !strcmp(k,"view") ? HTW_EVIEW_NAMES[c->eview] : HTW_ESTR_NAMES[c->estrength];
    if (!strcmp(k, "rain")) return c->rain_off ? "Off" : "On";     /* w015L HTR-OFF */
    if (!strcmp(k, "view")) return HTW_VIEW_NAMES[c->view];
    if (!strcmp(k, "timing")) return HTW_TIMING_NAMES[c->timing];
    if (!strcmp(k, "wetness")) return HTW_LOOK_NAMES[c->look];            /* w007 */
    if (!strcmp(k, "ground_wet_on")) return c->gw_on ? "On" : "Off";   /* w007 */
    if (!strcmp(k, "warp_reset")) return c->warp ? "On" : "Off";       /* w007 */
    if (!strcmp(k, "incidence30")) return c->incidence ? "On" : "Off";  /* w008 */
    if (!strcmp(k, "film_shine")) return HT_GW_FSHINE_NAMES[c->fshine]; /* w007 */
    if (!strcmp(k, "patch")) return c->patch ? "1" : "0";
    if (!strcmp(k, "shelter")) return c->shelter ? "On" : "Off";
    if (!strcmp(k, "leaves")) return c->leaves ? "On" : "Off";
    if (!strcmp(k, "keys")) return c->keys_f6_f8 ? "true" : "false";
    if (!strcmp(k, "normal_check")) return c->normal_check ? "true" : "false";
    if (!strcmp(k, "shelter_edge")) return c->room_edge_smooth ? "Smooth" : "Off"; /* w004a */
    if (!strcmp(k, "indoor_boxes")) return c->ibox ? "On" : "Off"; /* w005 */
    if (!strcmp(k, "enemy_wet")) return c->enemy ? "On" : "Off";     /* w004b */
    if (!strcmp(k, "enemy_view")) return HTW_EVIEW_NAMES[c->eview];
    if (!strcmp(k, "enemy_strength")) return HTW_ESTR_NAMES[c->estrength];
    if (!strcmp(k, "enemy_timing")) return HTW_TIMING_NAMES[c->etiming];
    if (!strcmp(k, "puddle_look")) return HT_GW_PLOOK_NAMES[c->plook];
    if (!strcmp(k, "puddle_amount")) return HT_GW_AMOUNT_NAMES[c->amount];
    if (!strcmp(k, "puddle_dark")) return HT_GW_DARK_NAMES[c->dark];
    if (!strcmp(k, "pool_size")) return HT_GW_POOL_NAMES[c->pool];
    if (!strcmp(k, "film_gloss")) return HT_GW_FILM_NAMES[c->film];
    if (!strcmp(k, "film_dark")) return HT_GW_FDARK_NAMES[c->fdark];
    if (!strcmp(k, "pool_gloss")) return HT_GW_PGLOSS_NAMES[c->pgloss];
    if (!strcmp(k, "pool_sheen")) return HT_GW_SHEEN_NAMES[c->sheen];
    if (!strcmp(k, "sheen_area")) return HT_GW_AREA_NAMES[c->area];
    if (!strcmp(k, "walls")) return HT_GW_WALLS_NAMES[c->walls];
    if (!strcmp(k, "ripples")) return HT_GW_RIPPLES_NAMES[c->ripples];
    if (!strcmp(k, "down_faces")) return HT_GW_DOWN_NAMES[c->down];
    if (!strcmp(k, "puddle_slope")) return HT_GW_PSLOPE_NAMES[c->pslope];
    if (!strcmp(k, "slope_normal")) return HT_GW_SNORMAL_NAMES[c->snormal];
    return "";
}
static int row_index(int r, const HtWetCfg* c)
{
    const char* now = row_now(r, c);
    int i;
    for (i = 0; i < ROWS[r].n; i++)
        if (eq_lc(now, ROWS[r].ini[i])) return i;
    return -1;
}

/* ---------------------------------------------------------------- UI state (UI thread only) */
static HMODULE g_self;
static wchar_t g_ini[1100];
static HANDLE g_thread, g_stop;
static HMODULE g_ref;
static volatile LONG g_state;   /* 1 running, -1 refused */
static HWND g_win, g_game;
static int g_open, g_list = -1, g_hover = -1000, g_tracking, g_shown;
static HtWetCfg g_cfg;
static int g_have_cfg, g_patch0 = 1, g_enemy0 = 1, g_ib0 = 1, g_vk = VK_HOME;
static LONG g_serial_seen = -1;
static char g_keyname[24] = "Home";
static wchar_t g_lines[HTUI_LINES][200];
static wchar_t g_wb_line[200]; /* r3 */
static wchar_t g_msg[200];
static ULONGLONG g_msg_until;
static float g_s = 1.0f;   /* scale: physical pixels per layout unit */
static int g_w, g_h;       /* window size, physical */
static RECT g_last_rect;
static HFONT g_f_title, g_f_norm, g_f_small;
static float g_font_s;
static ULONGLONG g_next_find, g_next_status;
static int g_key_was;
static int g_keys[HTUI_KEYS], g_keys_was[HTUI_KEYS]; /* w007: the row keys and their last state */

/* layout units (96 dpi pixels) */
#define LW 650
#define L_TITLE 34
#define L_SEC 24
#define L_ROW 25
#define L_LINE 18
#define L_PAD 12
#define L_VX 370
#define L_ITEM 24
#include "ht20_ui_info.h"
static int g_page, g_row_y[NROWS], g_status_y, g_help_y, g_foot_y, g_total_h;
static void layout(void)
{
    const int start = L_TITLE + L_SEC + 10;
    for (int i=0;i<NROWS;i++) g_row_y[i]=start + (i%8)*L_ROW;
    g_status_y=start;
    {   /* r3: + the "Wet boxes" row on the ground Status page when a wet-box file was there at the start */
        const int lines = HTUI_LINES / 2 + (g_wb_row ? 1 : 0);
        g_help_y = start + (8 * L_ROW > lines * L_LINE ? 8 * L_ROW : lines * L_LINE) + 8;
    }
    g_foot_y=g_help_y+L_LINE+4;
    g_total_h=g_foot_y+2*L_LINE+8;
}
static const char *row_help(int r,int lantern)
{
    const char *h=ROWS[r].help;
    if (!lantern) {
        /* r4: shadPS4 has the top-row digits 6 / 7 / 8 (+ Shift) for the rows Lantern has on F6 / F7 / F8, so its texts name the
         * digits: "F7: Off stops all HT rain" -> "7: Off stops all HT rain", "Shift+F8: how many puddles" -> "Shift+8: how many
         * puddles" (2.0.0 - r3 dropped the key prefix). The UI thread (and the test) only: one buffer. */
        if (!strcmp(ROWS[r].key,"keys")) return "6 7 8 and Shift+6..8.";
        if (h[0]=='F' && h[1]>='6' && h[1]<='8' && h[2]==':') return h+1;
        if (!strncmp(h,"Shift+F",7) && h[7]>='6' && h[7]<='8' && h[8]==':') {
            static char cap[128];
            _snprintf_s(cap,sizeof cap,_TRUNCATE,"Shift+%s",h+7);
            return cap;
        }
    }
    return h;
}
/* the row's name in the window: Lantern "Keys F6-F8"; r4: shadPS4 "Keys 6-8" (r3: "Keys") */
static const wchar_t *row_label(int r,int lantern)
{
    return !lantern && !strcmp(ROWS[r].key,"keys") ? L"Keys 6-8" : ROWS[r].en;
}
static int S(int v) { return (int)(v * g_s + 0.5f); }

static void fonts(void)
{
    if (g_f_title && g_font_s == g_s) return;
    if (g_f_title) A.DeleteObject(g_f_title);
    if (g_f_norm) A.DeleteObject(g_f_norm);
    if (g_f_small) A.DeleteObject(g_f_small);
    g_f_title = A.CreateFontW(-S(16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
    g_f_norm = A.CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
    g_f_small = A.CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
    g_font_s = g_s;
}

static void u2w(const char* s, wchar_t* w, int cap)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, w, cap);
    if (n <= 0) w[0] = 0;
    w[cap - 1] = 0;
}

static void rect_of_value(int r, RECT* rc)
{
    rc->left = S(L_VX);
    rc->right = S(LW - L_PAD);
    rc->top = S(g_row_y[r] + 2);
    rc->bottom = S(g_row_y[r] + L_ROW - 2);
}
static void rect_of_close(RECT* rc)
{
    rc->left = S(LW - L_PAD - 26);
    rc->right = S(LW - L_PAD);
    rc->top = S(5);
    rc->bottom = S(L_TITLE - 5);
}
/* the open list sits below its value box, or above it when it would leave the window */
static void rect_of_item(int r, int i, RECT* rc)
{
    RECT v;
    int top;
    rect_of_value(r, &v);
    top = v.bottom;
    if (top + S(L_ITEM) * ROWS[r].n > g_h - S(4)) top = v.top - S(L_ITEM) * ROWS[r].n;
    rc->left = v.left;
    rc->right = v.right;
    rc->top = top + S(L_ITEM) * i;
    rc->bottom = rc->top + S(L_ITEM);
}

enum { HIT_INFO0 = 600, HIT_NONE = -1, HIT_CLOSE = -2, HIT_PAGE0 = 100, HIT_ITEM0 = 1000 };
static int in_rect(const RECT* r, POINT p) { return p.x >= r->left && p.x < r->right && p.y >= r->top && p.y < r->bottom; }
static int hit(int x, int y)
{
    RECT rc;
    POINT p;
    int r, i;
    p.x = x;
    p.y = y;
    if (g_list >= 0) {
        for (i = 0; i < ROWS[g_list].n; i++) {
            rect_of_item(g_list, i, &rc);
            if (in_rect(&rc, p)) return HIT_ITEM0 + i;
        }
        return HIT_NONE;
    }
    rect_of_close(&rc);
    if (in_rect(&rc, p)) return HIT_CLOSE;
    for (int page=0;page<6;++page) {
        RECT tab={S(L_PAD+page*(LW-2*L_PAD)/6), S(L_TITLE+3),
                  S(L_PAD+(page+1)*(LW-2*L_PAD)/6), S(L_TITLE+3+L_SEC)};
        if (in_rect(&tab,p)) return HIT_PAGE0+page;
    }
    if (g_page==3 || g_page==5) {
        for(int info=0;info<HTUI_LINES/2;++info)
            if(y>=S(g_status_y+info*L_LINE) && y<S(g_status_y+(info+1)*L_LINE))
                return HIT_INFO0+info+(g_page==5?HTUI_LINES/2:0);
        if (g_page == 3 && g_wb_row && y >= S(g_status_y + (HTUI_LINES / 2) * L_LINE) && y < S(g_status_y + (HTUI_LINES / 2 + 1) * L_LINE))
            return HIT_INFO0 + HTUI_LINES; /* r3: the "Wet boxes" row */
    }
    for (r = 0; r < NROWS; r++) {
        if (ROWS[r].sec!=g_page) continue;
        rect_of_value(r, &rc);
        rc.left = S(L_PAD);
        if (in_rect(&rc, p)) return r;
    }
    return HIT_NONE;
}

/* colours (dark, Bloodborne-like) */
#define C_BG RGB(22, 20, 19)
#define C_TITLE RGB(44, 36, 30)
#define C_TEXT RGB(232, 224, 208)
#define C_DIM RGB(150, 140, 126)
#define C_ACC RGB(214, 182, 120)
#define C_BOX RGB(50, 44, 40)
#define C_HOVER RGB(78, 66, 54)
#define C_LIST RGB(34, 31, 28)
#define C_SEL RGB(112, 82, 42)
#define C_LINE RGB(90, 78, 66)
#define C_WARN RGB(240, 150, 110)

static void fill(HDC dc, const RECT* r, COLORREF c)
{
    HBRUSH b = A.CreateSolidBrush(c);
    if (b) { A.FillRect(dc, r, b); A.DeleteObject(b); }
}
static void frame(HDC dc, const RECT* r, COLORREF c)
{
    HBRUSH b = A.CreateSolidBrush(c);
    if (b) { A.FrameRect(dc, r, b); A.DeleteObject(b); }
}
static void text(HDC dc, HFONT f, COLORREF c, const wchar_t* s, int l, int t, int r, int b, UINT fmt)
{
    RECT rc;
    rc.left = l; rc.top = t; rc.right = r; rc.bottom = b;
    A.SelectObject(dc, f);
    A.SetTextColor(dc, c);
    A.DrawTextW(dc, s, -1, &rc, fmt | DT_NOPREFIX | DT_SINGLELINE);
}

static void shown_text(int r, int i, wchar_t* w, int cap)
{
    const char* s = (i >= 0 && i < ROWS[r].n) ? (ROWS[r].shown[0] ? ROWS[r].shown[i] : ROWS[r].ini[i]) : "?";
    u2w(s, w, cap);
}

static void draw(HDC dc, int w, int h)
{
    RECT rc;
    wchar_t t[260], kn[32];
    int r, i;
    fonts();
    A.SetBkMode(dc, TRANSPARENT);
    rc.left = 0; rc.top = 0; rc.right = w; rc.bottom = h;
    fill(dc, &rc, C_BG);
    frame(dc, &rc, C_LINE);
    rc.left = 1; rc.top = 1; rc.right = w - 1; rc.bottom = S(L_TITLE);
    fill(dc, &rc, C_TITLE);
    u2w(g_keyname, kn, 32);
    text(dc, g_f_title, C_ACC, g_title, S(L_PAD), 0, w - S(L_PAD + 30), S(L_TITLE), DT_LEFT | DT_VCENTER);
    _snwprintf_s(t, 260, _TRUNCATE, L"%s で閉じる", kn[0] ? kn : L"(キーなし)");
    text(dc, g_f_small, C_DIM, t, S(L_PAD), 0, w - S(L_PAD + 34), S(L_TITLE), DT_RIGHT | DT_VCENTER);
    rect_of_close(&rc);
    fill(dc, &rc, g_hover == HIT_CLOSE ? C_HOVER : C_BOX);
    text(dc, g_f_norm, C_TEXT, L"×", rc.left, rc.top, rc.right, rc.bottom, DT_CENTER | DT_VCENTER);
    for (i=0;i<6;i++) {
        RECT tab={S(L_PAD+i*(LW-2*L_PAD)/6),S(L_TITLE+3),
                  S(L_PAD+(i+1)*(LW-2*L_PAD)/6),S(L_TITLE+3+L_SEC)};
        fill(dc,&tab,i==g_page ? C_SEL : g_hover==HIT_PAGE0+i ? C_HOVER : C_BOX);
        text(dc,g_f_small,i==g_page ? C_TEXT : C_DIM,UI_PAGES[i].label,tab.left,tab.top,tab.right,tab.bottom,DT_CENTER|DT_VCENTER);
    }
    for (r = 0; r < NROWS; r++) {
        if (ROWS[r].sec!=g_page) continue;
        int y = S(g_row_y[r]), yb = S(g_row_y[r] + L_ROW), cur = g_have_cfg ? row_index(r, &g_cfg) : -1;
        text(dc, g_f_norm, C_TEXT, row_label(r, htl_mode()), S(L_PAD + 4), y, S(L_PAD + 4 + 112), yb, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        text(dc, g_f_small, C_DIM, ROWS[r].ja, S(L_PAD + 4 + 112), y, S(L_VX - 6), yb, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        rect_of_value(r, &rc);
        fill(dc, &rc, (g_hover == r && g_list < 0) || g_list == r ? C_HOVER : C_BOX);
        if (cur >= 0) shown_text(r, cur, t, 260);
        else if (g_have_cfg) u2w(row_now(r, &g_cfg), t, 260);
        else wcscpy_s(t, 260, L"…");
        if (!strcmp(ROWS[r].key, "patch") && g_have_cfg && !g_patch0) wcscat_s(t, 260, L"（次の起動から）");
        if (!strcmp(ROWS[r].key, "enemy_wet") && g_have_cfg && !g_enemy0) wcscat_s(t, 260, L"（次の起動から）"); /* w004b */
        if (!strcmp(ROWS[r].key, "indoor_boxes") && g_have_cfg && !g_ib0) wcscat_s(t, 260, L"（次の起動から）"); /* w005 */
        text(dc, g_f_norm, C_TEXT, t, rc.left + S(8), rc.top, rc.right - S(20), rc.bottom, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        text(dc, g_f_small, C_DIM, L"▼", rc.right - S(18), rc.top, rc.right - S(4), rc.bottom, DT_CENTER | DT_VCENTER);
    }
    int help_row=g_list>=0 ? g_list : g_hover;
    const char *help=UI_PAGES[g_page].help;
    if(help_row>=0 && help_row<NROWS && ROWS[help_row].sec==g_page) help=row_help(help_row,htl_mode());
    else if(help_row>=HIT_INFO0 && help_row<HIT_INFO0+HTUI_LINES) help=UI_STATUS[help_row-HIT_INFO0].help;
    else if(help_row==HIT_INFO0+HTUI_LINES) help="The wet boxes (ht_wet_boxes.txt)."; /* r3 */
    else if(help_row>=HIT_PAGE0 && help_row<HIT_PAGE0+6) help=UI_PAGES[help_row-HIT_PAGE0].help;
    u2w(help,t,260);
    text(dc,g_f_small,C_ACC,t,S(L_PAD+4),S(g_help_y),w-S(L_PAD),S(g_help_y+L_LINE),DT_LEFT|DT_VCENTER);
    if(g_page==3 || g_page==5) for(i=0;i<HTUI_LINES/2;++i) {
        int id=i+(g_page==5 ? HTUI_LINES/2 : 0);
        int top=S(g_status_y+i*L_LINE), bottom=S(g_status_y+(i+1)*L_LINE);
        text(dc,g_f_small,C_DIM,UI_STATUS[id].label,S(L_PAD+4),top,S(155),bottom,DT_LEFT|DT_VCENTER);
        text(dc,g_f_small,C_TEXT,g_lines[id],S(159),top,w-S(L_PAD),bottom,DT_LEFT|DT_VCENTER|DT_END_ELLIPSIS);
    }
    if (g_page == 3 && g_wb_row) { /* r3: the 13th ground row (fix5: Status row 13 "Wet boxes") */
        const int top = S(g_status_y + (HTUI_LINES / 2) * L_LINE), bottom = S(g_status_y + (HTUI_LINES / 2 + 1) * L_LINE);
        text(dc, g_f_small, C_DIM, L"Wet boxes", S(L_PAD + 4), top, S(155), bottom, DT_LEFT | DT_VCENTER);
        text(dc, g_f_small, C_TEXT, g_wb_line, S(159), top, w - S(L_PAD), bottom, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    if (g_msg[0] && GetTickCount64() < g_msg_until)
        text(dc, g_f_small, g_msg[0] == L'!' ? C_WARN : C_ACC, g_msg[0] == L'!' ? g_msg + 1 : g_msg, S(L_PAD + 4), S(g_foot_y),
             w - S(L_PAD), S(g_foot_y + L_LINE), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    text(dc, g_f_small, C_DIM, L"マウスで選びます。すぐに反映し、htwet.ini に保存します。", S(L_PAD + 4), S(g_foot_y + L_LINE),
         w - S(L_PAD), S(g_foot_y + 2 * L_LINE), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    if (g_list >= 0) {
        int cur = g_have_cfg ? row_index(g_list, &g_cfg) : -1;
        RECT all, last;
        rect_of_item(g_list, 0, &all);
        rect_of_item(g_list, ROWS[g_list].n - 1, &last);
        all.bottom = last.bottom;
        fill(dc, &all, C_LIST);
        for (i = 0; i < ROWS[g_list].n; i++) {
            rect_of_item(g_list, i, &rc);
            if (i == cur) fill(dc, &rc, C_SEL);
            if (g_hover == HIT_ITEM0 + i) frame(dc, &rc, C_ACC);
            shown_text(g_list, i, t, 260);
            text(dc, g_f_norm, C_TEXT, t, rc.left + S(8), rc.top, rc.right - S(4), rc.bottom, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        }
        frame(dc, &all, C_ACC);
    }
}

static void paint_to(HDC target, int w, int h)
{
    HDC m = A.CreateCompatibleDC(target);
    HBITMAP b = m ? A.CreateCompatibleBitmap(target, w, h) : NULL;
    if (m && b) {
        HGDIOBJ old = A.SelectObject(m, b);
        draw(m, w, h);
        A.BitBlt(target, 0, 0, w, h, m, 0, 0, SRCCOPY);
        A.SelectObject(m, old);
    } else {
        draw(target, w, h); /* no memory bitmap: draw directly (flicker only) */
    }
    if (b) A.DeleteObject(b);
    if (m) A.DeleteDC(m);
}

static void message(const wchar_t* s)
{
    wcsncpy_s(g_msg, 200, s, _TRUNCATE);
    g_msg_until = GetTickCount64() + 6000;
}

/* one value chosen: write it into htwet.ini, show it at once, ask the worker to reload (its INI path applies it) */
static int apply(int r, int i)
{
    int ok = 0;
    const char* key = ROWS[r].key;
    const char* val = ROWS[r].ini[i];
    char why[160];
    wchar_t wk[64], wv[64], ww[160], m[200];
    u2w(key, wk, 64);
    u2w(val, wv, 64);
    const char *section=ROWS[r].sec==4 ? HT20_ENEMY_SECTION : HT20_GROUND_SECTION;
    if (htwet_iniw_write_impl(g_ini, section, &key, &val, 1, why, (int)sizeof why)) {
        char line[96];
        int n = _snprintf_s(line, sizeof line, _TRUNCATE, "[%s]\n%s = %s\n", section, key, val);
        if (n > 0) wet_cfg_parse(&g_cfg, line, n, NULL, 0); /* the same parser as the INI reload */
        InterlockedExchange(&g_kick, 1);
        _snwprintf_s(m, 200, _TRUNCATE, L"保存しました: %s = %s", wk, wv);
        ok = 1;
        htlog_printf("[ui] %s = %s written to htwet.ini (the worker reloads it now)", key, val);
    } else {
        u2w(why, ww, 160);
        _snwprintf_s(m, 200, _TRUNCATE, L"!保存できません: %s", ww);
        htlog_printf("[ui] %s = %s NOT written: %s", key, val, why);
    }
    message(m);
    return ok;
}

static void click(int x, int y)
{
    int h = hit(x, y);
    htlog_printf("[ui] click %d,%d -> %s %d", x, y, h >= HIT_ITEM0 ? "item" : h == HIT_CLOSE ? "close" : h >= 0 ? "row" : "nothing",
                 h >= HIT_ITEM0 ? h - HIT_ITEM0 : h);
    if (g_list >= 0) {
        if (h >= HIT_ITEM0) {
            int r = g_list, i = h - HIT_ITEM0;
            g_list = -1;
            if (!g_have_cfg || row_index(r, &g_cfg) != i) apply(r, i);
        } else {
            g_list = -1; /* a click outside the list only closes it */
        }
    } else if (h >= HIT_PAGE0 && h < HIT_PAGE0+6) {
        g_page=h-HIT_PAGE0;
        g_hover=HIT_NONE;
    } else if (h == HIT_CLOSE) {
        g_open = 0;
        htlog_printf("[ui] closed (the x box)");
    } else if (h >= 0 && h < NROWS) {
        g_list = h;
    }
    if (g_win) A.InvalidateRect(g_win, NULL, FALSE);
}

static LRESULT CALLBACK wndproc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_GETOBJECT: return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = A.BeginPaint(w, &ps);
        if (dc) {
            RECT rc;
            A.GetClientRect(w, &rc);
            paint_to(dc, rc.right, rc.bottom);
            A.EndPaint(w, &ps);
        }
        return 0;
    }
    case WM_PRINTCLIENT: {
        RECT rc;
        A.GetClientRect(w, &rc);
        if (wp) paint_to((HDC)wp, rc.right, rc.bottom);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) { A.SetCursor(A.LoadCursorW(NULL, MAKEINTRESOURCEW(32512))); return TRUE; }
        break;
    case WM_LBUTTONDOWN:
        click((short)LOWORD(lp), (short)HIWORD(lp));
        return 0;
    case WM_RBUTTONDOWN:
        if (g_list >= 0) { g_list = -1; A.InvalidateRect(w, NULL, FALSE); }
        return 0;
    case WM_MOUSEMOVE: {
        int h = hit((short)LOWORD(lp), (short)HIWORD(lp));
        if (!g_tracking) {
            TRACKMOUSEEVENT t;
            t.cbSize = sizeof t;
            t.dwFlags = TME_LEAVE;
            t.hwndTrack = w;
            t.dwHoverTime = 0;
            g_tracking = A.TrackMouseEvent(&t) ? 1 : 0;
        }
        if (h != g_hover) { g_hover = h; A.InvalidateRect(w, NULL, FALSE); }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_tracking = 0;
        if (g_hover != -1000) { g_hover = -1000; A.InvalidateRect(w, NULL, FALSE); }
        return 0;
    case WM_DPICHANGED:
        g_last_rect.right = -1; /* the next poll sizes and places the window again from the game window's DPI */
        return 0;
    case WM_CLOSE:
        g_open = 0;
        return 0;
    }
    return A.DefWindowProcW(w, msg, wp, lp);
}

/* ---------------------------------------------------------------- r2h2 B: the key toast and the GDI toast window
 * The text after a Lantern key: bbhost's "<label>: <value>" (htwet_toast.c), 4.0 s. It is drawn by the present-time notice when it can
 * draw (htwet_notice.c), else by this small window: built like the settings window (WS_POPUP owned by the game window,
 * WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | layered, + WS_EX_TRANSPARENT: clicks go through to the game), never takes the
 * focus, made on this thread (IME off), user32 / gdi32 looked up; shown only while the game window is in the foreground, at its
 * bottom left (the notice's margin and text size). The prep line uses it too while the route is GDI. */
#define TOAST_CLASS L"HtWetToastR2h2"
static HWND g_toast;
static int g_toast_class, g_toast_shown, g_toast_px, g_toast_ja = -1, g_toast_failed; /* failed: one try per game window */
static HFONT g_toast_font;
static wchar_t g_toast_text[96];
static RECT g_toast_rect;
static volatile LONG g_toast_paints;

/* the key handler's toast: row = HT16_*, i = the value index it applied (ROWS' order = bbhost's) */
static void key_toast(int row, int i)
{
    char kt[96];
    if (htt_key_text(row, i, kt, (int)sizeof kt)) htt_key_at(htt_now(), kt);
}

/* the key action: write the row, then the toast. r2h2 B1: bbhost's "<label>: <value>", 4.0 s. r3 B6: as bbhost (ht_ground_wet_debug.c
 * 2276-2340, the toast shows the row's value after the key), a value that could not be written shows the row's current value */
static void key_apply(int r, int row, int cur, int next)
{
    if (apply(r, next)) key_toast(row, next);
    else if (cur >= 0) key_toast(row, cur);
}

static void toast_draw(HDC dc, const RECT* rc)
{
    const int pad = g_toast_px / 2 > 4 ? g_toast_px / 2 : 4;
    fill(dc, rc, RGB(14, 13, 12));
    A.SetBkMode(dc, TRANSPARENT);
    if (g_toast_font) text(dc, g_toast_font, RGB(242, 238, 230), g_toast_text, pad, 0, rc->right - pad, rc->bottom, DT_LEFT | DT_VCENTER);
}

static LRESULT CALLBACK toast_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_GETOBJECT: return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = A.BeginPaint(w, &ps);
        if (dc) {
            RECT rc;
            A.GetClientRect(w, &rc);
            toast_draw(dc, &rc);
            A.EndPaint(w, &ps);
            InterlockedIncrement(&g_toast_paints);
        }
        return 0;
    }
    case WM_PRINTCLIENT: {
        RECT rc;
        A.GetClientRect(w, &rc);
        if (wp) toast_draw((HDC)wp, &rc);
        return 0;
    }
    }
    return A.DefWindowProcW(w, msg, wp, lp);
}

static int toast_register(void)
{
    WNDCLASSEXW wc;
    if (g_toast_class) return 1;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = toast_proc;
    wc.hInstance = g_self;
    wc.lpszClassName = TOAST_CLASS;
    g_toast_class = A.RegisterClassExW(&wc) ? 1 : -1;
    if (g_toast_class < 0) htlog_printf("[ui] the toast window class could not be registered (%lu): no GDI toasts", GetLastError());
    return g_toast_class > 0;
}

static int toast_make(void)
{
    if (g_toast) return 1;
    if (!g_game || g_toast_class <= 0 || g_toast_failed) return 0;
    g_toast = A.CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT, TOAST_CLASS,
                                L"Hunter's Tempest", WS_POPUP, 0, 0, 10, 10, g_game, NULL, g_self, NULL);
    if (g_toast) A.SetLayeredWindowAttributes(g_toast, 0, 224, LWA_ALPHA);
    else g_toast_failed = 1;
    g_toast_shown = 0;
    if (g_toast) htlog_printf("[ui] toast window %p made hidden (the GDI route; owned by the game window %p)", (void*)g_toast, (void*)g_game);
    else htlog_printf("[ui] the toast window could not be made (%lu): no GDI toasts for this game window", GetLastError()); /* r3 B6 */
    return g_toast != NULL;
}

static void toast_hide(void)
{
    if (g_toast && g_toast_shown) A.ShowWindow(g_toast, SW_HIDE);
    g_toast_shown = 0;
}

static void toast_destroy(void)
{
    if (g_toast) A.DestroyWindow(g_toast);
    g_toast = NULL;
    g_toast_shown = 0;
    g_toast_failed = 0; /* the next game window gets one try again */
}

/* sized to the text, at the game window's bottom left (the notice's 1.8 % margin and 2.2 % text height) */
static void toast_show(const wchar_t* t)
{
    RECT c, want, m;
    POINT o = {0, 0};
    int px, pad, mg, ja = 0, i, w, h;
    HDC dc;
    if (!g_toast || !g_game || !A.GetClientRect(g_game, &c) || !A.ClientToScreen(g_game, &o) || c.bottom <= 0) return;
    for (i = 0; t[i]; i++) ja |= t[i] > 0x7f;
    px = (int)((double)c.bottom * 0.022 + 0.5);
    if (px < 13) px = 13;
    if (px > 48) px = 48;
    if (!g_toast_font || px != g_toast_px || ja != g_toast_ja) {
        if (g_toast_font) A.DeleteObject(g_toast_font);
        g_toast_font = A.CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     ANTIALIASED_QUALITY, DEFAULT_PITCH, ja ? L"Yu Gothic UI" : L"Segoe UI");
        g_toast_px = px;
        g_toast_ja = ja;
        g_toast_text[0] = 0; /* repaint */
    }
    pad = px / 2 > 4 ? px / 2 : 4;
    m.left = m.top = 0;
    m.right = px * 40;
    m.bottom = px * 2;
    dc = A.CreateCompatibleDC(NULL);
    if (dc) {
        if (g_toast_font) A.SelectObject(dc, g_toast_font);
        A.DrawTextW(dc, t, -1, &m, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        A.DeleteDC(dc);
    }
    w = (m.right - m.left) + 2 * pad;
    h = (m.bottom - m.top) + pad;
    mg = c.bottom * 18 / 1000;
    if (mg < 8) mg = 8;
    want.left = o.x + mg;
    want.top = o.y + c.bottom - mg - h;
    want.right = want.left + w;
    want.bottom = want.top + h;
    if (wcscmp(t, g_toast_text)) {
        wcsncpy_s(g_toast_text, 96, t, _TRUNCATE);
        A.InvalidateRect(g_toast, NULL, FALSE);
    }
    if (!g_toast_shown || memcmp(&want, &g_toast_rect, sizeof want)) {
        A.SetWindowPos(g_toast, HWND_TOPMOST, want.left, want.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
        g_toast_rect = want;
    }
    g_toast_shown = 1;
}

/* every poll: while the route is GDI, the key toast (4.0 s) or else the prep line; only while the game window is in front */
static void toast_poll(int fg)
{
    char kt[96];
    wchar_t t[96];
    long seq = 0;
    int have = 0;
    if (htt_route() == HTT_ROUTE_GDI) {
        if (htt_key_line(htt_now(), kt, (int)sizeof kt, &seq)) have = MultiByteToWideChar(CP_UTF8, 0, kt, -1, t, 96) > 0;
        else have = htt_prep_line(t, 96);
    }
    if (have && fg && g_game && !A.IsIconic(g_game) && (g_toast || toast_make())) toast_show(t);
    else toast_hide();
}

/* ---------------------------------------------------------------- the game window */
typedef struct Find { HWND best; long area; int sdl; } Find;
static BOOL CALLBACK find_cb(HWND w, LPARAM lp)
{
    Find* f = (Find*)lp;
    DWORD pid = 0;
    wchar_t cls[64];
    RECT rc;
    long area;
    int sdl;
    A.GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || w == g_win || !A.IsWindowVisible(w) || A.GetWindow(w, GW_OWNER)) return TRUE;
    cls[0] = 0;
    A.GetClassNameW(w, cls, 64);
    if (!wcscmp(cls, L"HtWetSettingsW003b") || !wcscmp(cls, TOAST_CLASS)) return TRUE;
    if (!A.GetClientRect(w, &rc)) return TRUE;
    area = (long)(rc.right - rc.left) * (long)(rc.bottom - rc.top);
    sdl = !wcscmp(cls, L"SDL_app");
    if (area <= 0) return TRUE;
    if ((sdl && !f->sdl) || ((sdl == f->sdl) && area > f->area)) { f->best = w; f->area = area; f->sdl = sdl; }
    return TRUE;
}

static void destroy_win(void)
{
    toast_destroy(); /* r2h2 B3 */
    if (g_win) A.DestroyWindow(g_win);
    g_win = NULL;
    g_shown = 0;
}

static void find_game(void)
{
    Find f;
    ULONGLONG now = GetTickCount64();
    if (g_game && A.IsWindow(g_game) && g_win) return;
    if (g_game && !A.IsWindow(g_game)) { /* the game window went away: ours goes with it */
        htlog_printf("[ui] the game window is gone");
        destroy_win();
        g_game = NULL;
    }
    if (now < g_next_find) return;
    g_next_find = now + 1000;
    f.best = NULL; f.area = 0; f.sdl = 0;
    if (!g_game) A.EnumWindows(find_cb, (LPARAM)&f);
    else { f.best = g_game; f.sdl = 1; } /* the game window is known, ours could not be made last time */
    if (!f.best) return;
    g_game = f.best;
    g_win = A.CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, L"HtWetSettingsW003b",
                              L"Hunter's Tempest settings", WS_POPUP, 0, 0, 10, 10, g_game, NULL, g_self, NULL);
    if (g_win) A.SetLayeredWindowAttributes(g_win, 0, 248, LWA_ALPHA);
    htlog_printf("[ui] game window %p (%s), settings window %p made hidden", (void*)g_game, f.sdl ? "SDL_app" : "largest of this process",
                 (void*)g_win);
}

static int game_foreground(void)
{
    HWND f = fg_window();
    if (!f || !g_game) return 0;
    if (f == g_game || (g_win && f == g_win) || (g_toast && f == g_toast)) return 1;
    return A.GetAncestor(f, GA_ROOTOWNER) == g_game;
}

/* size and place over the game window's client area (top-left, a margin), scaled by its DPI, shrunk to fit */
static void place(void)
{
    RECT c, want;
    POINT o = {0, 0};
    float s = 1.0f;
    /* this (per-monitor aware) window's own DPI = the monitor it is on; the game window's when ours has none yet */
    UINT dpi = A.GetDpiForWindow ? A.GetDpiForWindow(g_win) : 96;
    if (A.GetDpiForWindow && (dpi < 48 || dpi > 960)) dpi = A.GetDpiForWindow(g_game);
    int m;
    if (!A.GetClientRect(g_game, &c) || !A.ClientToScreen(g_game, &o)) return;
    if (dpi >= 48 && dpi <= 960) s = (float)dpi / 96.0f;
    if (c.bottom > 0 && g_total_h * s > c.bottom * 0.94f) s = c.bottom * 0.94f / (float)g_total_h;
    if (c.right > 0 && LW * s > c.right * 0.94f) s = c.right * 0.94f / (float)LW;
    if (s < 0.5f) s = 0.5f;
    if (s != g_s) { g_s = s; fonts(); }
    g_w = S(LW);
    g_h = S(g_total_h);
    m = S(16);
    want.left = o.x + m;
    want.top = o.y + m;
    want.right = want.left + g_w;
    want.bottom = want.top + g_h;
    if (!g_shown || memcmp(&want, &g_last_rect, sizeof want)) {
        A.SetWindowPos(g_win, HWND_TOPMOST, want.left, want.top, g_w, g_h, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
        g_last_rect = want;
        A.InvalidateRect(g_win, NULL, FALSE);
    }
    g_shown = 1;
}

static void pull_shared(int force_status)
{
    int i, changed = 0;
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockShared(&g_sl);
    if (g_sh_serial != g_serial_seen && g_sh_have) {
        g_serial_seen = g_sh_serial;
        g_cfg = g_sh_cfg;
        g_have_cfg = 1;
        g_patch0 = g_sh_patch0;
        g_enemy0 = g_sh_enemy0;
        g_ib0 = g_sh_ib0;
        g_vk = g_sh_vk;
        memcpy(g_keyname, g_sh_key, sizeof g_keyname);
        memcpy(g_keys, g_sh_keys, sizeof g_keys);
        changed = 1;
    }
    if (force_status || now >= g_next_status) {
        for (i = 0; i < HTUI_LINES; i++) u2w(g_sh_lines[i], g_lines[i], 200);
        if (g_wb_row) u2w(g_sh_wb, g_wb_line, 200); /* r3 */
        g_next_status = now + 1000;
        changed = 1;
    }
    ReleaseSRWLockShared(&g_sl);
    if (changed && g_win && g_shown) A.InvalidateRect(g_win, NULL, FALSE);
}

static void keys_step(int fg); /* r4 */
static void poll(void)
{
    int fg, down;
    find_game();
    pull_shared(0);
    if (!g_game || !g_win) return;
    fg = game_foreground() && !A.IsIconic(g_game);
    down = g_vk > 0 && (key_state(g_vk) & 0x8000) != 0 && !(key_state(VK_MENU) & 0x8000);
    if (fg && down && !g_key_was) {
        g_open = !g_open;
        g_list = -1;
        htlog_printf("[ui] %s (%s)", g_open ? "opened" : "closed", g_keyname);
        if (g_open) pull_shared(1);
    }
    g_key_was = down;
    keys_step(fg); /* r4: the two key blocks of r3's poll, moved into keys_step unchanged (+ shadPS4's digits) */
    toast_poll(fg); /* r2h2 B3 */
    if (g_open && fg) place();
    else if (g_shown) {
        A.ShowWindow(g_win, SW_HIDE);
        g_shown = 0;
        g_list = -1;
    }
}

/* r4: one poll's row keys: the user row keys (w007), then the Keys row's keys (w016L: Lantern F6 / F7 / F8; r4: shadPS4 the top-row
 * digits 6 / 7 / 8 - the same rows, modifier rules, write + reload, toast and log; the toast is drawn by the present-time notice there).
 * A digit that is also the menu key or a user row key (htwet.ini menu_key / key_*) gives way to it: that key alone acts, with or
 * without Shift, so one press never acts twice. r4b (O1): Lantern's F6 / F7 / F8 give way the same way (r3 / r4: both reacted). */
static int g_rk_was[3]; /* the Keys row's three keys' last state (r3: a static inside poll) */
static int digit_given_way(int vk)
{
    int k;
    if (vk == g_vk) return 1;
    for (k = 0; k < HTUI_KEYS; k++)
        if (g_keys[k] > 0 && g_keys[k] != g_vk && g_keys[k] == vk) return 1; /* the user row key loop's own test (it skips the menu key) */
    return 0;
}
static void keys_step(int fg)
{
    {   /* w007: the row keys (htwet.ini key_*; none by default) - a down edge while the game window is in front steps the row,
         * through the same write as a click (htwet.ini, then the worker's reload) */
        int k;
        for (k = 0; k < HTUI_KEYS; k++) {
            const int kd = g_keys[k] > 0 && g_keys[k] != g_vk && (key_state(g_keys[k]) & 0x8000) != 0 && !(key_state(VK_MENU) & 0x8000);
            if (fg && kd && !g_keys_was[k] && g_have_cfg) {
                int r, cur, next;
                for (r = 0; r < NROWS && strcmp(ROWS[r].key, KEY_ROW[k]); r++) {}
                if (r < NROWS) {
                    cur = row_index(r, &g_cfg);
                    if (!strcmp(KEY_ROW[k], "view")) next = g_cfg.view == HTW_VIEW_MASK ? 0 : 3; /* bbhost's view key: Wet <-> Mask */
                    else next = cur < 0 ? 0 : (cur + 1) % ROWS[r].n;
                    htlog_printf("[ui] key %s (vk 0x%02x) -> %s", HTUI_KEY_INI[k], g_keys[k], ROWS[r].ini[next]);
                    apply(r, next);
                    if (g_win && g_shown) A.InvalidateRect(g_win, NULL, FALSE);
                }
            }
            g_keys_was[k] = kd;
        }
    }
    if (g_have_cfg) { /* w016L: bbhost S1's keys - Lantern F6 / F7 / F8; r4: shadPS4 the digits 6 / 7 / 8 (r3: Lantern only) */
        static const char* const name[7] = {NULL, "view", "rain", "ground_wet_on", "film_gloss", "pool_gloss", "puddle_amount"};
        const int lantern = htl_mode();
        int j;
        for (j = 0; j < 3; j++) {
            const int vk = HT16_VK_FIRST(lantern) + j; /* Lantern VK_F6 + j as r3; shadPS4 '6' + j (the top row, not the keypad) */
            const int kd = (key_state(vk) & 0x8000) != 0;
            if (g_cfg.keys_f6_f8 && fg && kd && !g_rk_was[j] && !digit_given_way(vk)) { /* r4b O1: both hosts give way */
                unsigned mods = 0u;
                int row, r, cur, next;
                if (key_state(VK_LSHIFT) & 0x8000) mods |= 1u;
                if (key_state(VK_RSHIFT) & 0x8000) mods |= 2u;
                if (key_state(VK_LCONTROL) & 0x8000) mods |= 4u;
                if (key_state(VK_RCONTROL) & 0x8000) mods |= 8u;
                if (key_state(VK_LMENU) & 0x8000) mods |= 16u;
                if (key_state(VK_RMENU) & 0x8000) mods |= 32u;
                row = ht16_key_row_host(vk, mods, lantern, 1, 1, 1); /* Lantern: = ht16_key_row(vk, mods, 1, 1, 1) as r3 */
                if (row > HT16_NONE && row <= HT16_AMOUNT) {
                    for (r = 0; r < NROWS && strcmp(ROWS[r].key, name[row]); r++) {}
                    if (r < NROWS) {
                        cur = row_index(r, &g_cfg);
                        if (row == HT16_VIEW) next = g_cfg.view == HTW_VIEW_MASK ? 0 : 3;          /* Wet <-> Mask */
                        else if (row == HT16_RAIN || row == HT16_GROUND) next = cur == 0 ? 1 : 0; /* On <-> Off */
                        else next = cur < 0 ? 0 : (cur + 1) % ROWS[r].n;       /* the menu's order, wrapping */
                        htlog_printf(lantern ? "[ui] key F%d%s -> %s %s" : "[ui] key %d%s -> %s %s", 6 + j, mods ? " (Shift)" : "", ROWS[r].key,
                                     ROWS[r].ini[next]);
                        key_apply(r, row, cur, next); /* r2h2 B1 / r3 B6 */
                        if (g_win && g_shown) A.InvalidateRect(g_win, NULL, FALSE);
                    }
                }
            }
            g_rk_was[j] = kd;
        }
    }
}

static DWORD WINAPI ui_main(LPVOID param)
{
    HANDLE stop = (HANDLE)param;
    const char* why = NULL;
    WNDCLASSEXW wc;
    if (!api_bind(&why)) {
        g_state = -1;
        htlog_printf("[ui] REFUSED: %s - no settings window (htwet.ini still works)", why ? why : "?");
        FreeLibraryAndExitThread(g_ref, 0);
    }
    if (A.SetThreadDpiAwarenessContext) A.SetThreadDpiAwarenessContext((HANDLE)(LONG_PTR)-4); /* per monitor v2 */
    if (A.ImmDisableIME) A.ImmDisableIME(GetCurrentThreadId());
    if (A.ImmDisableTextFrameService) A.ImmDisableTextFrameService(GetCurrentThreadId());
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = g_self;
    wc.lpszClassName = L"HtWetSettingsW003b";
    wc.hCursor = A.LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    if (!A.RegisterClassExW(&wc)) {
        g_state = -1;
        htlog_printf("[ui] REFUSED: RegisterClassExW failed (%lu)", GetLastError());
        FreeLibraryAndExitThread(g_ref, 0);
    }
    layout();
    if (htl_mode()) toast_register(); /* r2h2 B3: the toast window class (the window itself is made at its first use); r3 B6: Lantern only */
    g_state = 1;
    htlog_printf("[ui] started: key %s (vk 0x%02x), shown only while the game window is in the foreground, mouse only, never "
                 "takes the focus", g_keyname, g_vk);
    for (;;) {
        MSG m;
        int n = 0;
        DWORD r = A.MsgWaitForMultipleObjects(1, &stop, FALSE, 15, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0) break;
        while (n++ < 64 && A.PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) A.DispatchMessageW(&m);
        poll();
    }
    destroy_win();
    A.UnregisterClassW(L"HtWetSettingsW003b", g_self);
    if (g_toast_class > 0) A.UnregisterClassW(TOAST_CLASS, g_self); /* r2h2 B3 */
    if (g_toast_font) A.DeleteObject(g_toast_font);
    g_toast_font = NULL;
    if (g_f_title) A.DeleteObject(g_f_title);
    if (g_f_norm) A.DeleteObject(g_f_norm);
    if (g_f_small) A.DeleteObject(g_f_small);
    g_f_title = g_f_norm = g_f_small = NULL;
    htlog_printf("[ui] stopped");
    FreeLibraryAndExitThread(g_ref, 0);
}

void htui_start(HMODULE self, const wchar_t* ini_path)
{
    HMODULE ref = NULL;
    HANDLE ev;
    if (g_thread) return;
    g_self = self;
    wcsncpy_s(g_ini, 1100, ini_path ? ini_path : L"", _TRUNCATE);
    AcquireSRWLockShared(&g_sl);
    g_vk = g_sh_vk;
    memcpy(g_keyname, g_sh_key, sizeof g_keyname);
    ReleaseSRWLockShared(&g_sl);
    ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ev) return;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void*)&g_kick, &ref)) { CloseHandle(ev); return; }
    g_ref = ref;
    g_thread = CreateThread(NULL, 256 * 1024, ui_main, ev, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!g_thread) { FreeLibrary(ref); g_ref = NULL; CloseHandle(ev); return; }
    g_stop = ev;
}

void htui_stop(void)
{
    HANDLE t = g_thread, s = g_stop;
    g_thread = NULL;
    g_stop = NULL;
    if (!t) return;
    SetEvent(s);
    if (WaitForSingleObject(t, 2000) == WAIT_OBJECT_0) CloseHandle(s);
    CloseHandle(t);
}

int htui_state(void) { return (int)g_state; }

#ifdef HTWET_UI_SEAM
HWND htui_test_window(void) { return g_win; }
/* r2h2 B5: the key toast the key handler starts, and the GDI toast window driven directly (no foreground gate) */
void htui_test_key_toast(int row, int i) { key_toast(row, i); }
/* r3 B6: the key action with an INI path the test chooses (a folder that does not exist = the write fails); r = the F1 row index */
void htui_test_key_apply(const wchar_t* ini, int r, int row, int cur, int next)
{
    wcsncpy_s(g_ini, 1100, ini ? ini : L"", _TRUNCATE);
    key_apply(r, row, cur, next);
}
/* r4: one poll's key step (the user row keys, then the Keys row's keys) with the settings, INI path, user row keys and menu key the
 * test chooses; the host mode is htl_set_mode's, the key state htui_seam_key's, fg = the game window in front */
void htui_test_keys_setup(const HtWetCfg* c, const wchar_t* ini, const int vk[HTUI_KEYS], int menu_vk)
{
    int k;
    g_cfg = *c;
    g_have_cfg = 1;
    wcsncpy_s(g_ini, 1100, ini ? ini : L"", _TRUNCATE);
    for (k = 0; k < HTUI_KEYS; k++) g_keys[k] = vk ? vk[k] : 0;
    g_vk = menu_vk;
}
void htui_test_keys_step(int fg) { keys_step(fg); }
void htui_test_cfg(HtWetCfg* c) { *c = g_cfg; }
const wchar_t* htui_test_row_label(int row, int lantern) { return row >= 0 && row < NROWS ? row_label(row, lantern) : L""; }
int htui_test_toast_begin(HMODULE self)
{
    const char* why = NULL;
    g_self = self;
    if (!api_bind(&why)) return 0;
    return toast_register();
}
HWND htui_test_toast_make(HWND owner)
{
    g_game = owner;
    return toast_make() ? g_toast : NULL;
}
int htui_test_toast_show(const wchar_t* t, int show)
{
    if (show) toast_show(t);
    else toast_hide();
    return g_toast_shown;
}
void htui_test_toast_rect(RECT* r) { *r = g_toast_rect; }
long htui_test_toast_paints(void) { return (long)g_toast_paints; }
void htui_test_toast_poll(int fg) { toast_poll(fg); }
void htui_test_toast_end(void)
{
    toast_destroy();
    if (g_toast_class > 0) A.UnregisterClassW(TOAST_CLASS, g_self);
    g_toast_class = 0;
    if (g_toast_font) A.DeleteObject(g_toast_font);
    g_toast_font = NULL;
    g_game = NULL;
}
int htui_test_value_box(int row, RECT* r)
{
    if (row < 0 || row >= NROWS) return 0;
    rect_of_value(row, r);
    return 1;
}
int htui_test_list_item(int item, RECT* r)
{
    if (g_list < 0 || item < 0 || item >= ROWS[g_list].n) return 0;
    rect_of_item(g_list, item, r);
    return 1;
}
int htui_test_open(void) { return g_open; }
int htui_test_list_row(void) { return g_list; }
int htui_test_rows(void) { return NROWS; }
const char* htui_test_row_key(int row) { return row >= 0 && row < NROWS ? ROWS[row].key : ""; }
int htui_test_row_values(int row) { return row >= 0 && row < NROWS ? ROWS[row].n : 0; }
const char* htui_test_row_value(int row, int i) { return row >= 0 && row < NROWS && i >= 0 && i < ROWS[row].n ? ROWS[row].ini[i] : ""; }
int htui_test_row_now(int row, const HtWetCfg* c) { return row >= 0 && row < NROWS ? row_index(row, c) : -1; } /* w007 */
/* 2.0.0 parity test: what the window shows for a row / page / status line (test builds only) */
const wchar_t* htui_test_row_en(int row) { return row >= 0 && row < NROWS ? ROWS[row].en : L""; }
const wchar_t* htui_test_row_ja(int row) { return row >= 0 && row < NROWS ? ROWS[row].ja : L""; }
const char* htui_test_row_help(int row, int lantern) { return row >= 0 && row < NROWS ? row_help(row, lantern) : ""; }
int htui_test_row_page(int row) { return row >= 0 && row < NROWS ? ROWS[row].sec : -1; }
const char* htui_test_row_shown(int row, int i)
{
    if (row < 0 || row >= NROWS || i < 0 || i >= ROWS[row].n) return "";
    return ROWS[row].shown[0] ? ROWS[row].shown[i] : ROWS[row].ini[i];
}
int htui_test_pages(void) { return (int)(sizeof UI_PAGES / sizeof UI_PAGES[0]); }
const wchar_t* htui_test_page_label(int p) { return p >= 0 && p < htui_test_pages() ? UI_PAGES[p].label : L""; }
const char* htui_test_page_help(int p) { return p >= 0 && p < htui_test_pages() ? UI_PAGES[p].help : ""; }
const wchar_t* htui_test_status_label(int i) { return i >= 0 && i < HTUI_LINES ? UI_STATUS[i].label : L""; }
const char* htui_test_status_help(int i) { return i >= 0 && i < HTUI_LINES ? UI_STATUS[i].help : ""; }
const wchar_t* htui_test_title(void) { return g_title; }
int htui_test_key(int i) { return i >= 0 && i < HTUI_KEYS ? g_keys[i] : -1; }                               /* w007 */
int htui_test_shared_key(int i) { return i >= 0 && i < HTUI_KEYS ? g_sh_keys[i] : -1; }                     /* w007 */
#endif
