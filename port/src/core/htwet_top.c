/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_top.c - HT wet w003: w002's watch layer (TOP of the Vulkan call chain, no loader layer) + the floor wet look.
 *
 * w003 adds (DESIGN_JA.md of w003_study; every addition falls back to w002's plain pass-through):
 *   - vkCreateDevice: when the app enabled bufferDeviceAddress, one 64 KiB HOST_VISIBLE|COHERENT data buffer with a device
 *     address is made with the functions below this DLL, zeroed (= dry, off) before vkCreateDevice returns to the app;
 *   - vkCreateShaderModule: a floor PS of the table (OpString hash, high 32 bits 0) is patched (htwet_patch.c); a refused
 *     module, a patch failure or a driver error on the patched code -> the real function with the app's untouched create info;
 *   - vkCreateGraphicsPipelines: a pipeline that fails while it uses a patched module is made again with the original code
 *     (the driver compiles at this point on AMD);
 *   - the worker: 10 ms ticks; every 100 ms the game state (fixed addresses, htwet_game.c) -> HT rain -> Auto W -> boxes
 *     (htwet_wet.c) -> the data buffer; the ripple time every tick; the INI every 2 s (look / timing / patch-off live).
 * No feature, extension, layout or pipeline-cache data the app sees is changed.
 *
 * Entry: version_proxy.c hooks shadPS4.exe's GetProcAddress. When the real GetProcAddress returned
 * vkGetInstanceProcAddr of a module whose file name is vulkan-1.dll (System32's loader, or a proxy such as
 * BBNextGenSuite's next to the exe), htwet_core_on_gipa() remembers that real function (holding a reference on the
 * module that contains it, so it can never be unloaded under us) and hands out top_GetInstanceProcAddr instead.
 *
 * top_GetInstanceProcAddr / top_GetDeviceProcAddr ask the real function first and return NULL whenever it does;
 * otherwise they return the real pointer, or one of these intercepts:
 *   from vkGetInstanceProcAddr: vkGetInstanceProcAddr vkGetDeviceProcAddr vkCreateInstance vkDestroyInstance
 *                               vkCreateDevice + the device functions below (i-variants)
 *   from vkGetDeviceProcAddr  : vkGetDeviceProcAddr + vkDestroyDevice vkCreateShaderModule vkDestroyShaderModule
 *                               vkCreateGraphicsPipelines vkSetDebugUtilsObjectNameEXT (d-variants)
 * An i-variant calls what the real vkGetInstanceProcAddr returned for that name, a d-variant what the real
 * vkGetDeviceProcAddr returned: the app ends up in exactly the function it would have reached without us.
 * Every intercept passes the same arguments and returns the real result unchanged. It never refuses a call: when a
 * table is full the object is just not tracked (w001 returned an error there).
 * Counting, hash tables, logs and the optional read-only memory watcher are w001's code, unchanged
 * (htwet_stats.c, htwet_spv.c, htwet_log.c, htwet_game.c).
 *
 * Safety (research S15, S19): no C++ and no exceptions; no Vulkan call while one of our locks is held; static tables;
 * handles are matched by value (no memory behind a handle is read before the real function has used it, except the
 * physical device's first word in vkCreateDevice, which the loader reads first thing as well). One worker thread (log
 * flush, 1 s summary, optional memory watcher) starts after the first vkCreateDevice. */
/* w004c (H1, htwet_h1.h): + vkCmdBindPipeline, vkCmdPushDescriptorSetKHR / vkCmdPushDescriptorSet, vkDestroyPipeline,
 * vkDestroyImageView (i- and d-variants as the others). Every pipeline with a patched D-family fragment module gets its pair
 * (the original pipeline; the debug DLL also the magenta one) inside the same vkCreateGraphicsPipelines call, from a fresh
 * module of the kept original code; the pair is destroyed with the app's pipeline (or at vkDestroyDevice). The per-draw hooks
 * pass every other call down with the app's arguments untouched; the bind of a pipeline judged the player's binds its pair. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "htwet_layer.h"
#include "htwet_rainsw.h" /* w015L HTR-OFF */
#include "htwet_lantern.h" /* HTL-1: Lantern Engine (bb-probe.exe) */
#include "htwet_bbp.h"     /* BBPort: bbport's vertex epilogue pre-steps (bbport mode only) */
#define HTB_M2_TEXT "is added (the split pre-step, then the mark with PhysicalStorageBuffer allowed)" /* BBPort: string only */
#define HTB_GRASS_TEXT "get their two B2 outputs behind the last Position store of the world / eye block (the jitter's later Position store stays where it is), so grass is wet in motion pipelines too" /* BBPort: string only */
#include "htwet_slkind.h"  /* r2 F8: vulkan-1.dll / Streamline's sl.interposer.dll */
#include "htwet_log.h"
#include "htwet_hook.h"
#include "htwet_patch.h"
#include "htwet_spv.h"
#include "htwet_wet.h"
#include "htw_geometry.h" /* w016L: GPT S1 render parts (Surface1 / upper cathedral GPU table) */
#include "htw_controls.h"
#include "htwet_ui.h"
#include "htwet_shelter.h"
#include "htwet_ib.h"
#include "htwet_epatch.h"
#include "htwet_enemy.h"
#include "htwet_h1.h"
#include "htwet_pcache.h"
#include "ht_disk.h"
#include "htwet_async.h"
#include "htwet_notice.h"
#include "htwet_toast.h" /* r2h2 B: the key toasts and their route */
#include "htwet_f6.h" /* port_nvidia_fix F6 */
#ifdef HT20_TEST_FAKEGPU
#include "ht_fakegpu.h" /* port_nvidia_fix B9: TEST BUILD only */
#endif
#include "htwet_wload.h"  /* w007 (S1) */
#include "htwet_vmark.h"  /* w010 (stage 4): the VS 3deaa573 dry mark */
#include "htwet_dry.h"    /* w010: dry_enemies.txt, chr_list, the records at enemy +7680 */
#include "../common/htwet_ini.h"

HtCfg g_cfg;
static HtWetCfg g_wcfg;              /* look / timing (live from the INI; worker thread reads, ini_reload writes - same thread) */
static char g_ini_last[HTWET_INI_MAX];
static int g_ini_last_len = -2;
static HMODULE g_self;
static int g_menu_vk = VK_F1;            /* w003b: the settings window's key (0 = no window) */
static char g_menu_name[24] = "F1";
static wchar_t g_ini_path[1200];
static int g_ib_tmpl = 0;                  /* w005: 1 = the floors are patched with HTGW-WET-13 this run (fixed at the start) */
static int g_enemy_start = 1;              /* w004b: INI enemy at the game start: 1 = the 11 enemy families are patched (then live) */
/* w006 (fixed at the start): C1 pipeline_cache, background compile async_compile / async_threads, notice / notice_lang */
static int g_pcache_cfg = 1, g_async = 1, g_async_threads = 2, g_notice = 1, g_notice_lang = 0, g_async_delay = 0;
static volatile LONG g_synchit = 1;        /* the "made at once on a cache hit" rule (off after 3 slow ones) */
static volatile LONG g_synchit_strikes;
static void bad_add(uint32_t h);
static void bad_add_f(uint32_t h, int motion); /* BBPort (htwet_bbpm.inc; bbport mode only) */
static void bbm_second(double now);            /* BBPort */
static void bbm_grass_note(uint64_t hash, const uint32_t* code, size_t words, int ok, const char* why); /* BBPort */
/* w010 (stage 4, fixed at the start): 1 = dry_enemies.txt had a target, patch / enemy / async_compile on: the 9 dry rows get the DRY
 * variant and their background copies P the marked VS 3deaa573 (else every module and every byte as w009) */
static int g_dry_start;
static int g_dry_why;   /* why not: 0 built, 1 no target, 2 patch / enemy off, 3 async_compile = 0 */
static volatile LONG g_n_vs, g_n_vs_marked, g_n_vs_refused, g_n_vs_pipes, g_n_vs_nomark, g_n_dry_fs, g_n_dry_fs_ref;
static volatile LONG g_n_bbp[2][3]; /* BBPort (bbport mode): the pre-steps' results - [0] split (VS 3deaa573) / [1] merge (grass VS); done, nothing, refused */
/* BBPort (bbport mode): the object-motion forms. g_n_bbm[kind][0 seen, 1 patched, 2 refused] (modules; kinds in htwet_bbpm.inc);
 * vertex modules in PhysicalStorageBuffer64 form (and the ones the table could not hold); copies kept out of HT's disk caches */
static volatile LONG g_n_bbm[6][3], g_n_bbm_psb, g_n_bbm_psb_lost, g_n_bbm_nodisk;
static HtEwDm g_dm;     /* w010: the records of the next publish (worker only) */
/* w011 (0.9.4, fixed at the start): INI tint_reason. 0 = Off (the default) = bbhost e016's binary Tint HTEW-TB-1 (View Tint: dry in Wet
 * = white, wet = e015's cyan; the enemy templates DT / PT / DDT); 1 = On = e015's colours by reason (w010's templates word for word) */
static int g_tint_reason;
static int g_tint_reason_bad;   /* 1 = the INI value was not one of On / Off / true / false / yes / no / 1 / 0 (then Off) */
static int tint_tbflag(void) { return g_tint_reason ? 0 : HTE_VAR_TB; }

/* w003b: menu_key from the INI text (absent or empty: Home; "None" / "Off": no window; unknown: Home, *bad = 1) */
static int menu_key_parse(const char* ini, int len, int* bad)
{
    char v[32];
    int vk;
    *bad = 0;
    if (!htwet_ini_get_str(ini, len, "menu_key", v, (int)sizeof v)) {
        htl_menu_default(&vk, g_menu_name, (int)sizeof g_menu_name); /* HTL-1: Home (shadPS4) / Lantern's free key (F3 ...) */
        return vk;
    }
    vk = htui_key_of(v);
    if (vk < 0) { *bad = 1; htl_menu_default(&vk, g_menu_name, (int)sizeof g_menu_name); return vk; } /* HTL-1 */
    if (vk == 0) { g_menu_name[0] = 0; return 0; }
    strncpy_s(g_menu_name, sizeof g_menu_name, v, _TRUNCATE);
    return vk;
}
/* w007 (S2): the row keys key_ground_wet / key_look / key_view / key_shelter / key_film_gloss (absent, empty, None: no key - the
 * default; shadPS4 itself uses F6 / F7 / F8 (global.ini: mouse to gyro, mouse to stick, input reload), so a key there is kept but
 * logged as a clash) */
static int g_row_keys[HTUI_KEYS];
static void row_keys_parse(const char* ini, int len)
{
    int k, vk[HTUI_KEYS];
    for (k = 0; k < HTUI_KEYS; k++) {
        char v[32], cw[48];
        vk[k] = 0;
        if (htwet_ini_get_str(ini, len, HTUI_KEY_INI[k], v, (int)sizeof v)) {
            vk[k] = htui_key_of(v);
            if (vk[k] < 0) { htlog_printf("[ini] %s = \"%s\": unknown key name, no key", HTUI_KEY_INI[k], v); vk[k] = 0; }
            else if (!htl_mode() && vk[k] >= (htl_bbport() ? VK_F7 : VK_F6) && vk[k] <= VK_F8) { /* BBPort: BBPort's own hotkeys are F7 / F8 */
                if (htl_bbport())
                    htlog_printf("[ini] %s = %s: BBPort itself uses F7 / F8 (input.ini: hotkey_toggle_mouse_to_joystick, hotkey_reload_inputs) - both will react", HTUI_KEY_INI[k], v);
                else
                    htlog_printf("[ini] %s = %s: shadPS4 itself uses F6 / F7 / F8 (global.ini) - both will react", HTUI_KEY_INI[k], v);
            }
            else if (vk[k] >= HT16_VK_FIRST(htl_mode()) && vk[k] <= HT16_VK_FIRST(htl_mode()) + 2) { /* r4: htwet_ui.c digit_given_way; r4b: both hosts */
                char kn[8];
                _snprintf_s(kn, sizeof kn, _TRUNCATE, htl_mode() ? "F%d" : "%d", 6 + vk[k] - HT16_VK_FIRST(htl_mode()));
                if (vk[k] == g_menu_vk) /* r4b N2: the menu key wins over both (the key_* loop skips it, the Keys row gives way to it) */
                    htlog_printf("[ini] %s = %s: it is menu_key too - only menu_key reacts (the window); %s and the Keys row's %s / Shift+%s do nothing",
                                 HTUI_KEY_INI[k], v, HTUI_KEY_INI[k], kn, kn);
                else
                    htlog_printf("[ini] %s = %s: the Keys row's %s and Shift+%s give way to it on %s - only %s reacts", HTUI_KEY_INI[k], v, kn, kn,
                                 htl_mode() ? "Lantern" : "shadPS4", HTUI_KEY_INI[k]);
                if (htl_mode() && htl_key_clash(vk[k], cw, (int)sizeof cw)) /* HTL-1, as before */
                    htlog_printf("[ini] %s = %s: Lantern uses it too (%s) - both will react", HTUI_KEY_INI[k], v, cw);
            }
            else if (htl_mode() && htl_key_clash(vk[k], cw, (int)sizeof cw)) /* HTL-1 */
                htlog_printf("[ini] %s = %s: Lantern uses it too (%s) - both will react", HTUI_KEY_INI[k], v, cw);
        }
        if (vk[k] != g_row_keys[k]) htlog_printf("[ini] %s -> %s (vk 0x%02x)", HTUI_KEY_INI[k], vk[k] ? "set" : "none", vk[k]);
        g_row_keys[k] = vk[k];
    }
    htui_publish_keys(g_row_keys);
}
static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static void htl_log(const char* s) { htlog_printf("%s", s); } /* HTL-1 */
/* w016L: the S1 geometry table, read once (first device) from <dll folder>\htwet_shelter; immutable, appended after the 512 KiB legacy
 * buffer of every device (ht16_attach_buffer copies it; htwet_wet.c tags each frame slot with ht16_geometry_frame) */
static Ht16Geometry g_geo;
static int g_geo_tried;
static void geo_log(const char* line, void* user) { (void)user; htlog_printf("[s1] %s", line); }
static void geo_load_once(void)
{
    wchar_t sdw[1100];
    char sd8[1200];
    unsigned flags;
    if (g_geo_tried) return;
    g_geo_tried = 1;
    flags = ht16_geometry_flags(&g_wcfg);
    if (!flags || !g_cfg.dll_dir[0]) { htlog_printf("[s1] Surface1 / upper cathedral / m35 geometry all Off: v3 only"); return; }
    _snwprintf_s(sdw, 1100, _TRUNCATE, L"%s\\htwet_shelter", g_cfg.dll_dir);
    if (!WideCharToMultiByte(CP_ACP, 0, sdw, -1, sd8, (int)sizeof sd8, NULL, NULL)) { htlog_printf("[s1] the shelter path does not fit the code page: v3 only"); return; }
    if (!ht16_geometry_open(sd8, flags, &g_geo, geo_log, NULL)) { ht16_geometry_free(&g_geo); htlog_printf("[s1] geometry build failed: v3 only"); }
}

static void* fn_addr(PFN_vkVoidFunction f) { void* p; memcpy(&p, &f, sizeof p); return p; }
static void* far_addr(FARPROC f) { void* p; memcpy(&p, &f, sizeof p); return p; }

/* ---------------------------------------------------------------- binding to the real vkGetInstanceProcAddr */
static SRWLOCK g_bind_lock = SRWLOCK_INIT;
static PFN_vkGetInstanceProcAddr volatile g_real_gipa; /* vulkan-1.dll's: set once (under g_bind_lock), never changed */
static volatile LONG g_bound;
static HMODULE g_vk_mod;                                /* module handle the app passed */
static HMODULE g_vk_ref;                                /* module holding g_real_gipa (reference held for ever) */
/* r2 F8 (Lantern only, htwet.ini streamline = 1): a second chain above NVIDIA Streamline's sl.interposer.dll. Every pointer HT hands
 * out keeps its loader for ever; the chain whose vkCreateInstance comes FIRST becomes HT's chain (g_active), the other one is then
 * passed through unwatched. shadPS4 and Lantern without Streamline use chain CH_VK1 only = the 2.0.0 path. */
enum { CH_VK1 = 0, CH_SL = 1 };
static PFN_vkGetInstanceProcAddr volatile g_sl_gipa;   /* Streamline's vkGetInstanceProcAddr (the latest lookup until the freeze) */
static HMODULE g_sl_mod, g_sl_ref;                     /* g_sl_ref: taken only at the freeze (if slInit fails, Lantern's FreeLibrary
                                                          must unload it exactly as without HT) */
static volatile LONG g_active = -1;                    /* chain of the first tracked vkCreateInstance; -1 before */
static volatile LONG g_dev_vendor;                     /* r2h2 B2: vendorID of the physical device of the app's last vkCreateDevice (0 = none yet);
                                                          r3 B4: read only through inst_vendor() (instance lookups, the route) */
static volatile LONG g_nv_any;                         /* r3 B4: 1 once any device on an NVIDIA GPU (0x10DE) was made in this process */
static uint32_t inst_vendor(void);                     /* r3 B4 */
#ifdef HT20_TEST_FAKEGPU
static int g_test_route;                               /* r3 C: TEST BUILD only - 0 auto, HTT_ROUTE_GDI / HTT_ROUTE_PRESENT forced */
static char g_test_route_txt[16];
#endif
static volatile LONG g_vk_sl, g_vk_inst_other;
static int g_sl_route = 1;                             /* htwet.ini "streamline" (read once at the start; Lantern mode only) */
static char g_sl_desc[160];                            /* "2,14,16,0 NVIDIA STREAMLINE PRODUCTION" */
static PFN_vkGetInstanceProcAddr act_gipa(void) { return g_active == CH_SL ? g_sl_gipa : g_real_gipa; }
static PFN_vkGetDeviceProcAddr volatile g_fallback_gdpa;
static PFN_vkCreateDevice volatile g_last_CreateDevice;
static PFN_vkDestroyInstance volatile g_last_DestroyInstance;
static volatile LONG g_vk_requests, g_vk_wrapped, g_vk_other, g_vk_not_vulkan, g_vk_noref;

/* ---------------------------------------------------------------- tables (matched by handle value) */
#define MAX_INST 16
#define MAX_DEV 16
enum { F_DestroyDevice, F_CreateShaderModule, F_DestroyShaderModule, F_CreateGraphicsPipelines, F_SetDebugUtilsObjectNameEXT,
       F_CreateDescriptorSetLayout, F_CreatePipelineLayout, F_CmdBindPipeline, F_CmdPushDescriptorSetKHR, F_CmdPushDescriptorSet,
       F_DestroyPipeline, F_DestroyImageView, F_DestroyPipelineLayout, F_CreateSwapchainKHR, F_DestroySwapchainKHR, F_GetSwapchainImagesKHR,
       F_QueuePresentKHR, F_GetDeviceQueue, F_GetDeviceQueue2, F_COUNT };
static const char* const FN_NAME[F_COUNT] = {"vkDestroyDevice", "vkCreateShaderModule", "vkDestroyShaderModule", "vkCreateGraphicsPipelines",
                                             "vkSetDebugUtilsObjectNameEXT", "vkCreateDescriptorSetLayout", "vkCreatePipelineLayout",
                                             "vkCmdBindPipeline", "vkCmdPushDescriptorSetKHR", "vkCmdPushDescriptorSet", "vkDestroyPipeline",
                                             "vkDestroyImageView", "vkDestroyPipelineLayout", "vkCreateSwapchainKHR", "vkDestroySwapchainKHR",
                                             "vkGetSwapchainImagesKHR", "vkQueuePresentKHR", "vkGetDeviceQueue", "vkGetDeviceQueue2"};

typedef struct InstEnt {
    volatile LONG used; /* 0 free, 1 live, 2 being filled */
    VkInstance inst;
    void* key; /* first word of the instance object (the loader's dispatch table); physical devices share it */
    uint32_t api;
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkDestroyInstance DestroyInstance;
    PFN_vkCreateDevice CreateDevice;
    PFN_vkGetDeviceProcAddr GetDeviceProcAddr;
    PFN_vkGetPhysicalDeviceProperties GetPhysicalDeviceProperties;
    PFN_vkGetPhysicalDeviceProperties2 GetPhysicalDeviceProperties2;
    PFN_vkGetPhysicalDeviceMemoryProperties GetPhysicalDeviceMemoryProperties;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties GetPhysicalDeviceQueueFamilyProperties;       /* w006 notice */
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR GetPhysicalDeviceSurfaceCapabilitiesKHR;     /* w006 notice */
    PFN_vkVoidFunction ifn[F_COUNT]; /* what the real vkGetInstanceProcAddr returns for the device functions */
} InstEnt;

typedef struct DevEnt {
    volatile LONG used;
    VkDevice dev;
    void* key; /* w004c: the device's first word (the loader's dispatch table; its command buffers carry the same) */
    DWORD tid; /* thread that created the device (shadPS4: the main thread, which also runs the cache WarmUp) */
    PFN_vkGetDeviceProcAddr gdpa;
    PFN_vkVoidFunction dfn[F_COUNT]; /* real vkGetDeviceProcAddr(dev, name) */
    PFN_vkVoidFunction ifn[F_COUNT]; /* copied from the device's instance */
    /* w003: the data buffer (0 / NULL when this device gets no patch) */
    uint64_t addr;
    DiskDevice* disk;
    void* map;
    VkBuffer buf;
    VkDeviceMemory mem;
    PFN_vkDestroyBuffer DestroyBuffer;
    PFN_vkFreeMemory FreeMemory;
    PFN_vkUnmapMemory UnmapMemory;
    PFN_vkDeviceWaitIdle DeviceWaitIdle;
    VkPhysicalDevice phys; /* w006 */
    uint32_t vendor; /* r3 B4: this device's GPU vendorID (0 = not read): its own lookups use it */
} DevEnt;

static InstEnt g_inst[MAX_INST];
static DevEnt g_dev[MAX_DEV];
static SRWLOCK g_dl = SRWLOCK_INIT;
static SRWLOCK g_disk_lifetime = SRWLOCK_INIT;
static void cmd_fb_note(DevEnt* e);
/* HTL-1A (w013L): Lantern's shader-module names (htwet_l1a.inc, Lantern mode only) */
static void l1a_note(int via, VkDevice device, DevEnt* e, const VkShaderModuleCreateInfo* ci, VkResult r, VkShaderModule mod, int kind, int lvia,
                     uint64_t hash, uint64_t m1);
static void l1a_name(int via, VkDevice device, DevEnt* e, const VkDebugUtilsObjectNameInfoEXT* info);
static void l1a_destroyed(int via, VkDevice device, VkShaderModule mod);
static void l1a_device_gone(int via, VkDevice device);
static void l1a_text(char* o, int n);
static DevEnt* volatile g_one_dev; /* w004c: the device when exactly one is live (shadPS4), else NULL: the command buffer hooks */

static InstEnt* inst_find(VkInstance h)
{
    InstEnt* r = NULL;
    int i;
    if (!h) return NULL;
    AcquireSRWLockShared(&g_dl);
    for (i = 0; i < MAX_INST; i++)
        if (g_inst[i].used == 1 && g_inst[i].inst == h) { r = &g_inst[i]; break; }
    ReleaseSRWLockShared(&g_dl);
    return r;
}

static InstEnt* inst_find_key(void* key)
{
    InstEnt* r = NULL;
    int i;
    if (!key) return NULL;
    AcquireSRWLockShared(&g_dl);
    for (i = 0; i < MAX_INST; i++)
        if (g_inst[i].used == 1 && g_inst[i].key == key) { r = &g_inst[i]; break; }
    ReleaseSRWLockShared(&g_dl);
    return r;
}

static DevEnt* dev_find(VkDevice h)
{
    DevEnt* r = NULL;
    int i;
    if (!h) return NULL;
    AcquireSRWLockShared(&g_dl);
    for (i = 0; i < MAX_DEV; i++)
        if (g_dev[i].used == 1 && g_dev[i].dev == h) { r = &g_dev[i]; break; }
    ReleaseSRWLockShared(&g_dl);
    return r;
}

static int reserve_slot(volatile LONG* used0, size_t stride, int n)
{
    int i;
    AcquireSRWLockExclusive(&g_dl);
    for (i = 0; i < n; i++) {
        volatile LONG* u = (volatile LONG*)((char*)used0 + stride * (size_t)i);
        if (*u == 0) { *u = 2; break; }
    }
    ReleaseSRWLockExclusive(&g_dl);
    return i < n ? i : -1;
}

static void set_used(volatile LONG* u, LONG v)
{
    int i, n = 0;
    DevEnt* one = NULL;
    AcquireSRWLockExclusive(&g_dl);
    *u = v;
    for (i = 0; i < MAX_DEV; i++)
        if (g_dev[i].used == 1) { n++; one = &g_dev[i]; }
    g_one_dev = n == 1 ? one : NULL;
    ReleaseSRWLockExclusive(&g_dl);
}

/* w004c: the device of a command buffer: the only live one (no read behind the handle), else the one whose dispatch key the
 * command buffer carries (a dispatchable handle the app got from the real vkAllocateCommandBuffers: its first word is the key) */
static DevEnt* cb_dev(VkCommandBuffer cb)
{
    DevEnt* r = g_one_dev;
    int i;
    void* key;
    if (r || !cb) return r;
    key = *(void* const*)cb;
    AcquireSRWLockShared(&g_dl);
    for (i = 0; i < MAX_DEV; i++)
        if (g_dev[i].used == 1 && g_dev[i].key == key) { r = &g_dev[i]; break; }
    ReleaseSRWLockShared(&g_dl);
    return r;
}

static int live_instances(void)
{
    int i, n = 0;
    AcquireSRWLockShared(&g_dl);
    for (i = 0; i < MAX_INST; i++)
        if (g_inst[i].used == 1) n++;
    ReleaseSRWLockShared(&g_dl);
    return n;
}

/* ---------------------------------------------------------------- helpers */
static void w2u(const wchar_t* w, char* out, int cap)
{
    out[0] = 0;
    if (!w) return;
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL) <= 0) out[0] = 0;
    out[cap - 1] = 0;
}

static void log_env(const char* name)
{
    char v[1024];
    DWORD n = GetEnvironmentVariableA(name, v, sizeof v);
    if (n == 0) htlog_printf("[env] %s = (not set)", name);
    else if (n >= sizeof v) htlog_printf("[env] %s = (longer than %u)", name, (unsigned)sizeof v);
    else htlog_printf("[env] %s = %s", name, v);
}

static void module_path_of(const void* addr, char* out, int cap)
{
    HMODULE hm = NULL;
    wchar_t w[1024];
    out[0] = 0;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &hm) || !hm) {
        _snprintf_s(out, (size_t)cap, _TRUNCATE, "(no module: %p)", addr);
        return;
    }
    if (!GetModuleFileNameW(hm, w, 1024)) { _snprintf_s(out, (size_t)cap, _TRUNCATE, "(module %p)", (void*)hm); return; }
    w[1023] = 0;
    w2u(w, out, cap);
}

/* "shadPS4.exe+0x1234" for a code address */
static void code_place(const void* addr, char* out, int cap)
{
    HMODULE hm = NULL;
    wchar_t w[1024];
    const wchar_t* b;
    char u[300];
    out[0] = 0;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &hm) || !hm ||
        !GetModuleFileNameW(hm, w, 1024)) {
        _snprintf_s(out, (size_t)cap, _TRUNCATE, "%p", addr);
        return;
    }
    w[1023] = 0;
    b = wcsrchr(w, L'\\');
    w2u(b ? b + 1 : w, u, sizeof u);
    _snprintf_s(out, (size_t)cap, _TRUNCATE, "%s+0x%llx", u, (unsigned long long)((const char*)addr - (const char*)hm));
}

static int in_system32(const wchar_t* path)
{
    wchar_t sys[MAX_PATH];
    size_t n;
    if (!GetSystemDirectoryW(sys, MAX_PATH)) return 0;
    n = wcslen(sys);
    return !_wcsnicmp(path, sys, n) && path[n] == L'\\';
}

/* ---------------------------------------------------------------- init (log file, INI) */
static BOOL CALLBACK init_once_fn(PINIT_ONCE once, PVOID param, PVOID* ctx)
{
    wchar_t path[1200], exe[1024];
    char ini[HTWET_INI_MAX], u1[1100], u2[1100];
    int len, n, k;
    DWORD rid;
    (void)once; (void)param; (void)ctx;
    htlog_clock_start(); /* 2.0.0: the worker's clock runs also without a log file */
    g_cfg.enabled = 1;
    g_cfg.layer_log = 0; /* 2.0.0: no log file unless htwet.ini says logs = 1 (decision of 11-29: no log by default) */
    g_cfg.log_cap_mb = 20;
    g_cfg.summary_sec = 1;
    g_cfg.read_memory = 0;
    g_cfg.read_interval_ms = 1000;
    g_cfg.log_watched_modules = 1;
    g_cfg.patch = 1;
    g_cfg.log_level = 1;
    wet_cfg_defaults(&g_wcfg);
    n = (int)GetModuleFileNameW(g_self, g_cfg.dll_dir, 1024);
    if (n <= 0 || n >= 1024) { g_cfg.dll_dir[0] = 0; n = 0; }
    while (n > 0 && g_cfg.dll_dir[n - 1] != L'\\' && g_cfg.dll_dir[n - 1] != L'/') n--;
    if (n > 0) g_cfg.dll_dir[n - 1] = 0;
    len = -1;
    if (g_cfg.dll_dir[0] && _snwprintf_s(path, 1200, _TRUNCATE, L"%s\\%s", g_cfg.dll_dir, HTWET_INI_NAME) > 0) {
        len = htwet_ini_load(path, ini, (int)sizeof ini);
        wcsncpy_s(g_ini_path, 1200, path, _TRUNCATE);
    }
    if (htl_mode()) { /* HTL-1: Lantern mode (decided in DllMain): keymap, fixed base, L7, title, the cache table settings */
        wchar_t xd[1024], ov[1024];
        char ou[1024];
        int xn = (int)GetModuleFileNameW(NULL, xd, 1024);
        if (xn <= 0 || xn >= 1024) xn = 0;
        while (xn > 0 && xd[xn - 1] != L'\\' && xd[xn - 1] != L'/') xn--;
        xd[xn > 0 ? xn - 1 : 0] = 0;
        htl_keymap_load(xd);
        htl_menu_default(&g_menu_vk, g_menu_name, (int)sizeof g_menu_name);
        g_htp_skip_out_loc7 = 1;
        g_hte_skip_out_loc7 = 1;
        game_set_fixed_base(HTL_EBOOT_BASE);
        htui_set_title(L"Hunter's Tempest 設定（Lantern）"); /* 2.0.0: the product name (was "HT Wet 設定") */
        ov[0] = 0;
        if (htwet_ini_get_str(ini, len, "lantern_cache_dir", ou, (int)sizeof ou) && ou[0]) MultiByteToWideChar(CP_UTF8, 0, ou, -1, ov, 1024);
        ov[1023] = 0;
        htl_cfg(xd, ov, htwet_ini_get_int(ini, len, "log_level", 1), htl_log);
    }
    if (htl_bbport()) { /* BBPort: bbport mode (decided in DllMain) = shadPS4 mode + the fixed game base (bb-probe.exe exports no base) + its title */
        game_set_fixed_base(HTL_EBOOT_BASE);
        htui_set_title(L"Hunter's Tempest 設定（BBPort）"); /* BBPort: the name, as （Lantern） above */
        g_htp_skip_out_loc7 = 1; /* BBPort: the object-motion pixel form has one more Output (Location 7, the motion vector): the floor */
        g_hte_skip_out_loc7 = 1; /*      and enemy patchers leave it alone (the two flags Lantern mode sets; bbm_prestep checks the form) */
    }
    g_cfg.ini_found = len >= 0;
    if (len >= 0) {
        g_cfg.enabled = htwet_ini_get_int(ini, len, "enabled", 1) != 0;
        /* 2.0.0: one switch for every file in htwet_logs: logs = 1 (default 0). layer_log / proxy_log = 0 still turn one of the two
         * files off while logs = 1; alone they turn nothing on. */
        g_cfg.layer_log = htwet_ini_get_int(ini, len, "logs", 0) == 1 && htwet_ini_get_int(ini, len, "layer_log", 1) != 0;
        g_cfg.log_cap_mb = htwet_ini_get_int(ini, len, "log_cap_mb", 20);
        g_cfg.summary_sec = htwet_ini_get_int(ini, len, "summary_sec", 1);
        g_cfg.read_memory = htwet_ini_get_int(ini, len, "read_memory", 0) == 1;
        g_cfg.read_interval_ms = htwet_ini_get_int(ini, len, "read_interval_ms", 1000);
        g_cfg.log_watched_modules = htwet_ini_get_int(ini, len, "log_watched_modules", 1) != 0;
        g_cfg.patch = htwet_ini_get_int(ini, len, "patch", 1) != 0;
        g_cfg.log_level = htwet_ini_get_int(ini, len, "log_level", 1);
        wet_cfg_parse(&g_wcfg, ini, len, NULL, 0);
        {
            int bad;
            g_menu_vk = menu_key_parse(ini, len, &bad);
        }
        g_enemy_start = g_wcfg.enemy;
        if (len < (int)sizeof g_ini_last) { memcpy(g_ini_last, ini, (size_t)len); g_ini_last_len = len; }
        g_pcache_cfg = htwet_ini_get_int(ini, len, "pipeline_cache", 1) != 0; /* w006 */
        g_async = htwet_ini_get_int(ini, len, "async_compile", 1) != 0;
        g_async_threads = htwet_ini_get_int(ini, len, "async_threads", 2);
        g_notice = htwet_ini_get_int(ini, len, "notice", 1) != 0;
        g_async_delay = htwet_ini_get_int(ini, len, "async_delay_ms", 0); /* test aid: a pause before each background job */
        g_sl_route = htwet_ini_get_int(ini, len, "streamline", 1) != 0; /* r2 F8: read once here (the 2 s reload never touches it); Lantern only */
        {
            char v[16];
            if (htwet_ini_get_str(ini, len, "notice_lang", v, (int)sizeof v)) g_notice_lang = !_stricmp(v, "en") ? 1 : !_stricmp(v, "ja") ? 2 : 0;
        }
#ifdef HT20_TEST_FAKEGPU
        {   /* port_nvidia_fix B9: TEST BUILD only - test_fake_gpu = off | nv | nv10 | intel | intela */
            char fv[16] = {0};
            (void)htwet_ini_get_str(ini, len, "test_fake_gpu", fv, (int)sizeof fv);
            fakegpu_cfg(fv);
        }
        {   /* r3 C: TEST BUILD only - test_toast_route = gdi | present | auto (missing / other = auto): forces the toast route (Lantern) */
            char tv[16] = {0};
            (void)htwet_ini_get_str(ini, len, "test_toast_route", tv, (int)sizeof tv);
            g_test_route = !_stricmp(tv, "gdi") ? HTT_ROUTE_GDI : !_stricmp(tv, "present") ? HTT_ROUTE_PRESENT : 0;
            _snprintf_s(g_test_route_txt, sizeof g_test_route_txt, _TRUNCATE, "%s", tv[0] ? tv : "(missing)");
        }
#endif
        {   /* w011: tint_reason (e016's key; the same words as shelter etc.: On / Off / true / false / yes / no / 1 / 0) */
            char v[16];
            if (htwet_ini_get_str(ini, len, "tint_reason", v, (int)sizeof v)) {
                if (!_stricmp(v, "on") || !_stricmp(v, "true") || !_stricmp(v, "yes") || !strcmp(v, "1")) g_tint_reason = 1;
                else if (!_stricmp(v, "off") || !_stricmp(v, "false") || !_stricmp(v, "no") || !strcmp(v, "0") || !v[0]) g_tint_reason = 0;
                else { g_tint_reason = 0; g_tint_reason_bad = 1; }
            }
        }
    }
    /* BBPort: in bbport mode HT's own disk caches follow the INI key pipeline_cache with bbport's own default HTB_PCACHE_DEFAULT.
     * BBPort: that default is 1 - key absent or no htwet.ini = ON (as shadPS4 mode without the key); pipeline_cache = 0 = OFF, exactly
     * BBPort (no htwet_cache folder, vkCreateDevice goes to the real function with the app's create info, the data buffer without
     * capture / replay). (earlier builds forced 0 here or had 0 as the default.) */
    if (htl_bbport()) g_pcache_cfg = len >= 0 ? htwet_ini_get_int(ini, len, "pipeline_cache", HTB_PCACHE_DEFAULT) != 0 : HTB_PCACHE_DEFAULT;
    if (g_cfg.log_level < 0) g_cfg.log_level = 0;
    if (g_cfg.log_level > 2) g_cfg.log_level = 2;
    if (g_cfg.log_cap_mb < 1) g_cfg.log_cap_mb = 1;
    if (g_cfg.log_cap_mb > 200) g_cfg.log_cap_mb = 200;
    if (g_cfg.summary_sec < 1) g_cfg.summary_sec = 1;
    if (g_cfg.summary_sec > 600) g_cfg.summary_sec = 600;
    if (g_cfg.read_interval_ms < 100) g_cfg.read_interval_ms = 100;
    if (g_cfg.read_interval_ms > 60000) g_cfg.read_interval_ms = 60000;
    if (g_async_threads < 1) g_async_threads = 1;
    if (g_async_threads > 4) g_async_threads = 4;
    if (!g_cfg.enabled || !g_cfg.patch) { g_async = 0; g_notice = 0; } /* nothing to make in the background */
    {   /* w010 (stage 4): dry_enemies.txt at the start decides the dry path of this run (its messages are logged by the worker) */
        const int nt = htd_init(g_cfg.dll_dir);
        g_dry_why = nt <= 0 ? 1 : !(g_cfg.enabled && g_cfg.patch && g_enemy_start) ? 2 : !g_async ? 3 : 0; /* HTL-DRY: Lantern too (HTL-1 had 4 = Lantern) */
        g_dry_start = g_dry_why == 0;
        if (htl_mode()) htl_set_vs(g_dry_start); /* HTL-DRY: the VS 3deaa573 gets its normalised copy only while the dry path is on */
    }
    /* w010: the C1 key gets the dry template and the VS splice only while the dry path is on (else w009's key);
     * w011: tint_reason Off (the default) keys the binary Tint's templates (DT, PT, M [, DDT]); On keys w010's */
    {   /* r3: the wet boxes file at the start fixes this run's floor template (before the pipeline cache key and before any patch);
         * no usable file: g_htp_wb 0 = r2h2's template, key and bytes */
        wchar_t sd[1100];
        if (g_cfg.dll_dir[0]) _snwprintf_s(sd, 1100, _TRUNCATE, L"%s\\htwet_shelter", g_cfg.dll_dir);
        else sd[0] = 0;
        htib_init(sd);
        g_htp_wb = htwb_start() && g_cfg.enabled && g_cfg.patch;
        {   /* the Status row "Wet boxes" exists when a file was there at the start (fix5), before the UI thread starts */
            HtWbStatus ws;
            htwb_status(&ws);
            htui_set_wb_row(ws.row);
        }
    }
    pc_cfg(g_cfg.enabled && g_cfg.patch && g_pcache_cfg, g_cfg.dll_dir, htp_template_fnv(0), htp_template_fnv(1),
           g_tint_reason ? (g_dry_start ? (hte_template_fnv_dry() ^ htv_template_fnv()) : hte_template_fnv())
                         : (g_dry_start ? (hte_template_fnv_tb(1) ^ htv_template_fnv()) : hte_template_fnv_tb(0)));
    as_cfg(g_async, g_async_threads);
    as_test_delay(g_async_delay);
    nt_cfg(g_async && g_notice, g_notice_lang);
    st_init();
    h1_set_capsule_now(wet_force_dcyl); /* w004c fix round: H1 sets the D cylinder bit at once when it must be on */
    h1_cfg(g_wcfg.h1_log || g_wcfg.h1, g_wcfg.h1_log, g_wcfg.h1, 0);
    h1_set_build(g_cfg.patch && g_wcfg.h1); /* w004c: pairs are made only when the game started with h1 = 1 */
    {   /* w005: the indoor boxes file and the floor template of this run (WET-13 only with patch = 1, indoor_boxes = 1 and the file) */
        wchar_t sd[1100];
        if (g_cfg.dll_dir[0]) _snwprintf_s(sd, 1100, _TRUNCATE, L"%s\\htwet_shelter", g_cfg.dll_dir);
        else sd[0] = 0;
        htib_init(sd);
        g_ib_tmpl = htib_start(g_cfg.enabled && g_cfg.patch, g_wcfg.ibox);
    }
    if (!g_cfg.layer_log) return TRUE;
    if (!htlog_open(g_cfg.dll_dir, (uint64_t)g_cfg.log_cap_mb * 1024u * 1024u)) return TRUE;
#ifdef HT20_TEST_FAKEGPU
    fakegpu_log_cfg(); /* port_nvidia_fix B9: TEST BUILD only */
#endif
    exe[0] = 0;
    GetModuleFileNameW(NULL, exe, 1024);
    exe[1023] = 0;
    w2u(exe, u1, sizeof u1);
    w2u(g_cfg.dll_dir, u2, sizeof u2);
    rid = htwet_integrity_rid();
    {
        SYSTEMTIME st;
        GetLocalTime(&st);
        htlog_printf("[layer] Hunter's Tempest %s active - floor PS patch %s, game memory %s (%04u-%02u-%02u %02u:%02u:%02u)", HTWET_VERSION,
                     g_cfg.patch ? "ON" : "OFF (patch=0: every module as the app made it)",
                     g_cfg.read_memory ? "read (fixed addresses, ReadProcessMemory only)" : "not read (read_memory=0)", st.wYear, st.wMonth,
                     st.wDay, st.wHour, st.wMinute, st.wSecond);
    }
    if (htl_bbport()) /* BBPort: the mode line, in the first lines of the log (BBPort mode only) */
        htlog_printf("[layer] BBPort mode (" HTB_ID ") is active (bb-probe.exe with ..\\run.py + ..\\bbport.ini / "
                     "..\\bbport-files.json) = shadPS4 mode (OpString hashes; settings window F1; keys 6 / 7 / 8 and Shift+6..8; the "
                     "present-time notice) except: the game image at the fixed base 0x%llx (16-byte signature at +0x13cfb60, "
                     "ReadProcessMemory only; no match = no game state and no flag write, checked again every 100 ms); the vertex pre-steps "
                     HBP_ID " in front of the VS 3deaa573 dry mark (split) and the grass VS 3eaa5555 / bc03d90c (merge); "
                     "it covers BBPort's object-motion forms (the same hashes with an Output at Location 7; default ON for RTX / RX 7000+): "
                     "the floor, enemy / character and grass PIXEL forms are patched through an N4-only copy (the 35 motion instructions and "
                     "their store stay word for word; any other shape with a Location 7 output stays the game's); the motion VERTEX forms "
                     "(PhysicalStorageBuffer64): VS 3deaa573 dry mark " HTB_M2_TEXT "; grass VS 3eaa5555 / bc03d90c " HTB_GRASS_TEXT "; "
                     "a driver refusal is kept per hash AND form; pipelines with a motion vertex shader "
                     "are kept out of htwet_cache (session-bound); counters in the \"[bbp] 1s\" line; HT's own disk caches "
                     "follow pipeline_cache in htwet.ini (BBPort default %d; this run: %s); off completely in an " /* BBPort: was OFF (forced) */
                     "online / co-op launch (decided in DllMain: BB_ONLINE=1, BBSC_EMULATOR, BB_PARTY, SHADPS4_BLOODBORNE_SEAMLESS_COOP=1). "
                     "Everything lives beside this DLL (htwet.ini, dry_enemies.txt, htwet_shelter, htwet_logs)", HTL_EBOOT_BASE, HTB_PCACHE_DEFAULT,
                     g_cfg.enabled && g_cfg.patch && g_pcache_cfg
                         ? "ON - htwet_cache beside this DLL, vkCreateDevice asks for HT's additions, every patched copy is made or restored by HT's background threads"
                         : "OFF - no htwet_cache folder, vkCreateDevice passed on unchanged");
    htlog_printf("[layer] entry: iat-hook - %s's GetProcAddress hands out this DLL's vkGetInstanceProcAddr, which sits on top "
                 "of the Vulkan chain (no loader layer, no manifest, no environment variable)", htl_bbport() ? "bb-probe.exe" : "shadPS4.exe"); /* BBPort: the name */
    htlog_printf("[layer] exe %s, pid %lu, integrity 0x%lx%s", u1, GetCurrentProcessId(), rid,
                 rid >= 0x4000 ? " (system)" : rid >= 0x3000 ? " (high = elevated)" : rid >= 0x2000 ? " (medium)" : rid ? " (low)" : " (unknown)");
    htlog_printf("[layer] IAT hook installed in DllMain: %d slot(s), research rva 0x%x matched: %s", g_hookinfo.hooked, HTWET_RESEARCH_GPA_RVA,
                 g_hookinfo.research_match ? "yes" : "no");
    for (k = 0; k < g_hookinfo.hooked && k < HTWET_MAX_SLOTS; k++)
        htlog_printf("[layer]   slot %d: %s GetProcAddress at rva 0x%lx", k, g_hookinfo.dll[k], g_hookinfo.slot_rva[k]);
    htlog_printf("[layer] dll folder %s, ini %s", u2, g_cfg.ini_found ? "found" : "missing (defaults)");
    if (htl_mode()) { /* HTL-1 */
        char km[400], cw[48];
        htl_keymap_text(km, (int)sizeof km);
        htlog_printf("[layer] " HTL_ID " Lantern mode (bb-probe.exe): eboot at the fixed base 0x%llx (signature at +0x13cfb60, ReadProcessMemory only); "
                     "modules identified from the Lantern cache (M1 exact content, M2 signature) and normalised for the patchers only; Location 7 "
                     "outputs left alone; the POM floors 053bbf3b / 08ccd4c7: plain ones patched, Lantern's parallax edit reverted then patched "
                     "(r2), unknown edits untouched; other modules Lantern changed after its cache untouched; DLSS frame generation (Streamline): "
                     "%s; OptiScaler: not supported", HTL_EBOOT_BASE,
                     g_sl_route ? "HT above it (streamline = 1; r2h2: on an NVIDIA GPU no present-time notice, the key toasts and the prep line in a GDI toast window; other GPUs as without it)" : "off (streamline = 0: passed through, as 2.0.0)");
        htlog_printf("[layer] %s; menu_key %s (vk 0x%02x)", km, g_menu_name[0] ? g_menu_name : "none", g_menu_vk);
        htlog_printf("[layer] " HTL_1A_ID " (w013L): a module M1 / M2 did not identify is identified by Lantern's name of it (fs_ / vs_0x<hash>_<perm> on the module the same thread made last; POM floors excluded; M1 / M2 win on a mismatch): %s", g_async ? "async_compile = 1: its patched code goes to the background copy (as M1)" : "async_compile = 0: a twin module replaces it in the pipelines"); /* HTL-1A */
        if (htl_key_clash(g_menu_vk, cw, (int)sizeof cw)) htlog_printf("[ini] menu_key = %s: Lantern uses it too (%s) - both will react", g_menu_name, cw);
    }
    htlog_printf("[layer] settings: enabled=%d layer_log=%d log_cap_mb=%d summary_sec=%d read_memory=%d log_watched_modules=%d "
                 "patch=%d log_level=%d",
                 g_cfg.enabled, g_cfg.layer_log, g_cfg.log_cap_mb, g_cfg.summary_sec, g_cfg.read_memory, g_cfg.log_watched_modules,
                 g_cfg.patch, g_cfg.log_level);
    {
        char t[700];
        wet_cfg_text(&g_wcfg, t, (int)sizeof t);
        htlog_printf("[layer] look: %s", t);
    }
    htlog_printf("[layer] w004c H1 (%s): pairs %s; the player's D draws -> %s; D cylinder off only while H1 is healthy, P keeps it",
#ifdef HTWET_H1_DEBUG
                 "DEBUG build",
#else
                 "production build",
#endif
                 g_cfg.patch && g_wcfg.h1 ? "made at pipeline creation (h1 = 1)" : "NOT made (h1 = 0 or patch = 0 at the start)",
#ifdef HTWET_H1_DEBUG
                 "the magenta pipeline while the enemy view is Tint, else the original pipeline"
#else
                 "their original pipeline"
#endif
                 );
    htlog_printf("[layer] w004b enemy / object wetness (bbhost e005 without option B; w005: + e006 ed6dfb99, e007 7090112d): the 13 families %s; view %s, strength %s, timing %s; "
                 "player cylinder r %.2f h %.2f, margins %.2f / %.2f m; H1 facts %s",
                 !g_cfg.patch ? "not patched (patch=0)" : g_enemy_start ? "patched at creation (then live from the INI)" : "NOT patched (enemy=0 at start)",
                 HTW_EVIEW_NAMES[g_wcfg.eview], HTW_ESTR_NAMES[g_wcfg.estrength], HTW_TIMING_NAMES[g_wcfg.etiming], HTEW_RADIUS, HTEW_HEIGHT,
                 HTEW_MARGIN_R, HTEW_MARGIN_H, g_wcfg.h1_log ? "on ([h1] lines; h1_log=0 turns them off)" : "off (h1_log=0)");
    htlog_printf("[layer] w006: pipeline_cache=%d (own cache file htwet_cache\\pipelines.bin), async_compile=%d (threads %d%s), notice=%d (%s)",
                 pc_on(), as_on(), g_async_threads, g_async_delay > 0 ? ", TEST delay" : "", nt_on(),
                 g_notice_lang == 1 ? "en" : g_notice_lang == 2 ? "ja" : "auto");
    if (htl_mode() && g_dry_start) /* HTL-DRY */
        htlog_printf("[layer] HTL-DRY dry list in Lantern: VS 3deaa573 identified by M1 (exact cache content), normalised, marked in the PSB form "
                     "(Lantern's position record and its PhysicalStorageBuffer code kept as they are)");
    htlog_printf("[layer] w010 dry enemies (e013 HTEW-DM-1): %s", g_dry_start ? "ON this run (dry_enemies.txt had a target): the 9 dry rows get the DRY "
                 "variant, their background copies the marked VS 3deaa573" : g_dry_why == 1 ? "off (no target in dry_enemies.txt at the start: w009's shaders and data)"
                 : g_dry_why == 2 ? "off (patch / enemy off at the start)" : g_dry_why == 4 ? "off (Lantern " HTL_ID ": 29 of Lantern's 37 VS 3deaa573 use PhysicalStorageBuffer64, which the VS mark refuses; every enemy keeps w009's wet look)" : "off (async_compile = 0: the marked VS goes only into background copies)");
    htlog_printf("[layer] w011 tint (e016 HTEW-TB-1): tint_reason %s%s - View Tint: %s; View Off / Wet: the same as w010", g_tint_reason ? "On" : "Off",
                 g_tint_reason_bad ? " (the INI value was not On / Off / true / false / yes / no / 1 / 0: Off)" : "",
                 g_tint_reason ? "by reason as e015 (HT box orange, indoor box green, shelter map blue, dry mark white, else cyan)"
                               : "dry in Wet (bx >= 0.5: HT box, indoor box, shelter map; or the dry mark) white, else e015's cyan; the player as before");
    htlog_printf("[layer] HTR-OFF rain switch (w015L): rain = %s; %s", g_wcfg.rain_off ? "Off" : "On", /* w015L */
                 g_cfg.read_memory ? "every 100 ms the worker keeps HT's F_OFF 70009960 at the setting (writes only the HT-reserved flags 70009960 / "
                 "70009968 of block 70009: 1 byte, WriteProcessMemory after VirtualQuery = committed read-write)" : "read_memory = 0: nothing is read or written");
    if (as_on())
        htlog_printf("[layer] w006 background compile: the app gets the ORIGINAL pipeline at once (dry look); the patched copy is made by %d thread(s) "
                     "and bound once ready (the player's H1 draws stay on the original). Made at once instead: on a cache hit of the original (< 10 ms), "
                     "or when the create info cannot be copied", g_async_threads);
    log_env("VK_INSTANCE_LAYERS");
    log_env("VK_LOADER_LAYERS_ENABLE");
    log_env("VK_LOADER_LAYERS_DISABLE");
    htlog_flush();
    return TRUE;
}
static void ensure_init(void) { InitOnceExecuteOnce(&g_once, init_once_fn, NULL, NULL); }

static LONG64 g_hook_logged_sig = -1;
static void log_hook_counters(const char* why)
{
    htlog_printf("[hook] %s: GetProcAddress calls through the hook %lld; vkGetInstanceProcAddr requests %ld (wrapped %ld, another vulkan-1 "
                 "module %ld, not vulkan-1.dll %ld, no module reference %ld)",
                 why, (long long)htwet_gpa_calls(), g_vk_requests, g_vk_wrapped, g_vk_other, g_vk_not_vulkan, g_vk_noref);
    if (htl_mode()) /* r2 F8: Lantern only (the shadPS4 log stays 2.0.0's) */
        htlog_printf("[hook] %s: Streamline lookups %ld (streamline = %d), HT's chain %s, vkCreateInstance through the other chain %ld", why,
                     g_vk_sl, g_sl_route, g_active == CH_SL ? "Streamline" : g_active == CH_VK1 ? "vulkan-1" : "not decided", g_vk_inst_other);
}

/* ---------------------------------------------------------------- worker thread */
static SRWLOCK g_tl = SRWLOCK_INIT;
static HANDLE g_thread, g_stop;
static HMODULE g_thread_ref;

/* w003 counters (patch / pipelines), read by the status line */
static volatile LONG g_n_floor, g_n_patched, g_n_refused, g_n_drv_refused, g_n_pipe_patched, g_n_pipe_retry, g_n_pipe_retry_ok, g_n_buf;
/* w004b: enemy / object modules (the 11 families) and their pipelines */
static volatile LONG g_n_enemy, g_n_epatched, g_n_erefused, g_n_ekfill, g_n_epipe, g_n_epipe_orig;
/* port_nvidia_fix F6: refusals per class (0 cb / uvec4, 1 F4 interpolation, 2 F5 clip distance, 3 other) for F1 Status and the log */
static volatile LONG g_rc_floor[4], g_rc_enemy[4];
static int ref_class(const char* why)
{
    if (!why) return 3;
    if (!strncmp(why, "F4:", 3)) return 1;
    if (!strncmp(why, "F5:", 3)) return 2;
    if (strstr(why, "scene cb") || strstr(why, "uvec4")) return 0;
    return 3;
}
static const char* const kRefClass[4] = {"cb", "F4 interpolation", "F5 clip distance", "other"};
/* the main class of a refused count (only called when refused > 0) */
static const char* ref_main(volatile LONG* c)
{
    int i, b = 3;
    LONG m = 0;
    for (i = 0; i < 4; i++)
        if (c[i] > m) { m = c[i]; b = i; }
    return kRefClass[b];
}
static void ref_text(char* o, int n, volatile LONG* c)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE, "cb %ld, F4 %ld, F5 %ld, other %ld", c[0], c[1], c[2], c[3]);
}
static volatile LONG g_fam_mods[HTE_FAMILIES], g_fam_ok[HTE_FAMILIES], g_fam_ref[HTE_FAMILIES];
static HtEwValues g_ev;      /* w004b: the 80 enemy bytes of the next publish (worker only) */
static unsigned char g_eib[HTIB_E_BYTES]; /* w009: the enemy indoor boxes (e015 layout 2) of the next publish at enemy +4480 */
static float g_esh[16];      /* w009: the enemy shelter values at enemy +7568 */
static unsigned g_enib;      /* w009: enemy indoor boxes sent in the last publish */
static HtEwStatus g_ews;     /* w004b: the enemy state of the last step */
static float g_fast_pos[3], g_speed;   /* w004b: the 10 ms position and the speed over the last 100 ms (worker only) */
static int g_fast_ok;
static uint32_t g_fast_reads, g_fast_fail;
static int enemy_live(void) { return g_cfg.patch && g_enemy_start && g_wcfg.enemy && g_wcfg.patch && g_wcfg.gw_on; }
static HtGwData g_wd;
static HtShValues g_shv;   /* w004a: the 64 shelter bytes of the next publish */
static HtShStatus g_shs;   /* w004a: the shelter state of the last step (worker only) */
static HtIbStatus g_ibs;   /* w005: the indoor boxes' state of the last step (worker only) */
static unsigned char g_ibr[HT_GW_IB_BYTES]; /* w008: the 3072 bytes of the next publish at 4608 (worker only) */
static const char* const kShRes[7] = {"-", "ok", "no file for this map", "file missing", "file refused", "off", "no map"};
static HtWload g_wl;       /* w007 (S1): the world-load signal (worker only) */
/* w007: "On, none yet" / "On, 2: 971 m m26_00>m24_00" / "Off" (bbhost's Warp reset status row) */
static void warp_text(const HtWetStatus* st, char* o, int n)
{
    if (!g_wcfg.warp) _snprintf_s(o, (size_t)n, _TRUNCATE, "Off");
    else if (!st->warp_count) _snprintf_s(o, (size_t)n, _TRUNCATE, "On, none yet%s", st->warp_armed ? " (armed)" : "");
    else
        _snprintf_s(o, (size_t)n, _TRUNCATE, "On, %d: %.0f m %s>%s%s", st->warp_count, st->warp_jump,
                    st->warp_from >= 0 ? ht_gw_slot_name(st->warp_from) : "-", st->warp_to >= 0 ? ht_gw_slot_name(st->warp_to) : "-",
                    st->warp_armed ? " (armed)" : "");
}

static void ini_reload(void)
{
    char ini[HTWET_INI_MAX], bad[400], t[700];
    wchar_t path[1200];
    int len = -1, old_patch = g_wcfg.patch, old_rm = g_cfg.read_memory, old_enemy = g_wcfg.enemy, old_h1 = g_wcfg.h1_log, old_h1s = g_wcfg.h1;
    const int old_rain = g_wcfg.rain_off; /* w015L HTR-OFF */
    if (g_cfg.dll_dir[0] && _snwprintf_s(path, 1200, _TRUNCATE, L"%s\\%s", g_cfg.dll_dir, HTWET_INI_NAME) > 0)
        len = htwet_ini_load(path, ini, (int)sizeof ini);
    if (len == g_ini_last_len && (len < 0 || !memcmp(ini, g_ini_last, (size_t)len))) return;
    if (len >= 0 && len < (int)sizeof g_ini_last) memcpy(g_ini_last, ini, (size_t)len);
    g_ini_last_len = len;
    if (len < 0) { htlog_printf("[ini] %ls is gone: the settings stay as they are", HTWET_INI_NAME); return; }
    wet_cfg_parse(&g_wcfg, ini, len, bad, (int)sizeof bad);
    {
        int kb, ovk = g_menu_vk;
        g_menu_vk = menu_key_parse(ini, len, &kb);
        if (kb) htlog_printf("[ini] menu_key: unknown key name, %s is used", g_menu_name); /* HTL-1 */
        if (ovk != g_menu_vk) htlog_printf("[ini] menu_key -> %s (vk 0x%02x)%s", g_menu_name[0] ? g_menu_name : "none", g_menu_vk,
                                           g_menu_vk && !htui_state() ? " (the window starts with the next game start)" : "");
    }
    row_keys_parse(ini, len); /* w007 */
    hts_set_edge(g_wcfg.edge); /* w007: the open30 table's box edge (bbhost g_edge) */
    g_cfg.read_memory = htwet_ini_get_int(ini, len, "read_memory", g_cfg.read_memory) == 1;
    g_cfg.log_level = htwet_ini_get_int(ini, len, "log_level", g_cfg.log_level);
    if (g_cfg.log_level < 0) g_cfg.log_level = 0;
    if (g_cfg.log_level > 2) g_cfg.log_level = 2;
    wet_cfg_text(&g_wcfg, t, (int)sizeof t);
    htlog_printf("[ini] changed: read_memory=%d log_level=%d %s", g_cfg.read_memory, g_cfg.log_level, t);
    if (bad[0]) htlog_printf("[ini] unknown values kept as before: %s", bad);
    if (old_patch != g_wcfg.patch)
        htlog_printf("[ini] patch %d -> %d: %s", old_patch, g_wcfg.patch,
                     !g_cfg.patch ? "no effect - the game started with patch=0, no shader was changed (restart to patch)"
                     : g_wcfg.patch ? "the wet look comes back" : "data off: the patched floors draw the game's own pixels");
    if (old_rm != g_cfg.read_memory) htlog_printf("[ini] read_memory %d -> %d", old_rm, g_cfg.read_memory);
    if (old_enemy != g_wcfg.enemy)
        htlog_printf("[ini] enemy %d -> %d: %s", old_enemy, g_wcfg.enemy,
                     !g_cfg.patch || !g_enemy_start ? "no effect now - the enemy shaders were not patched at the game start (restart)"
                     : g_wcfg.enemy ? "enemies and objects get wet again" : "data off: the enemy shaders draw the game's own pixels");
    if (old_h1 != g_wcfg.h1_log) htlog_printf("[ini] h1_log %d -> %d", old_h1, g_wcfg.h1_log);
    if (old_rain != g_wcfg.rain_off) /* w015L HTR-OFF */
        htlog_printf("[ini] rain %s -> %s: %s", old_rain ? "Off" : "On", g_wcfg.rain_off ? "Off" : "On",
                     !g_cfg.read_memory ? "no effect while read_memory = 0" : g_wcfg.rain_off ? "F_OFF 70009960 = 1 at the next game step (HT rain stops)"
                     : "F_OFF 70009960 = 0 at the next game step (HT rain as before)");
    if (old_h1s != g_wcfg.h1)
        htlog_printf("[ini] h1 %d -> %d: %s", old_h1s, g_wcfg.h1, !h1_build() ? "no effect - no pairs were made (h1 was 0 at the game start: restart)"
                     : g_wcfg.h1 ? "the player's D draws are swapped again (the D cylinder goes once H1 is healthy)" : "no swap: the D cylinder is back");
    h1_cfg(g_wcfg.h1_log || g_wcfg.h1, g_wcfg.h1_log, g_wcfg.h1, enemy_live() && g_wcfg.eview == HTW_EV_TINT);
    htui_publish_cfg(&g_wcfg, g_cfg.patch, g_cfg.patch && g_enemy_start, g_menu_vk, g_menu_name);
}

static void rain_switch_text(char* o, int n); /* w015L HTR-OFF */
/* w003b: the settings window's status lines (UTF-8, once a second) */
#include "ht20_ui_status.inc"

static void pipe_time_text(char* o, int n);
static void shelter_text(char* o, int n)
{
    if (!g_wcfg.shelter) { _snprintf_s(o, (size_t)n, _TRUNCATE, "shelter off"); return; }
    _snprintf_s(o, (size_t)n, _TRUNCATE, "shelter %s %s mode %d | win #%u near (%.1f, %.1f) far (%.1f, %.1f) pick y %.2f base %.3f | over2 %u merged %u | "
                "builds %u last %.3f ms max %.3f ms | files %d %.2f MB load %.1f ms",
                g_shs.map[0] ? g_shs.map : "-", g_shs.result >= 0 && g_shs.result < 7 ? kShRes[g_shs.result] : "?", g_shs.mode, g_shs.seq, g_shs.near_x,
                g_shs.near_z, g_shs.far_x, g_shs.far_z, g_shs.pick_y, g_shs.base, g_shs.over2, g_shs.merged, g_shs.builds, g_shs.last_ms, g_shs.max_ms,
                g_shs.files, (double)g_shs.bytes / 1048576.0, g_shs.load_ms);
}

/* w005: the indoor boxes' part of the 1 s line (bbhost 0.5.7 ib_log_second) */
static void ib_text(char* o, int n)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE, "indoor boxes %s, template %s, file %s (%d boxes, %d ground, %d planes) | sent %u of %u in range within %.0f m of "
                "the player (maps: %d) | nearest: %s | player in %d indoor box(es)%s%s, indoor dryness at the feet %.2f | records written %u times",
                g_ibs.on ? "On" : "Off", g_ibs.tmpl ? "WET-16 (file in use)" : "WET-16 (no file)", htib_state_text(g_ibs.state), g_ibs.n, g_ibs.ground, g_ibs.planes,
                g_ibs.nib, g_ibs.inrange, (double)HT_GW_IB_RANGE, g_ibs.nallowed, g_ibs.ids[0] ? g_ibs.ids : "-", g_ibs.npin, g_ibs.npin ? ": " : "",
                g_ibs.pin, (double)g_ibs.dry_feet, g_ibs.writes);
}

static void status_line(double now, const HtGameRead* gr, const HtWetStatus* st)
{
    char sh[2000];
    {   /* w005: the indoor boxes get their own 1 s line (the [wet] line stays w004c's, under the 2 KiB log line limit) */
        char ibl[700];
        ib_text(ibl, (int)sizeof ibl);
        htlog_printf("[ib] t=%.0f %s", now, ibl);
    }
    {   /* r3: the wet boxes' 1 s line (fix5 wb_log_second), only when the code is in or a file was there at the start */
        HtWbStatus ws;
        htwb_status(&ws);
        if (ws.code || ws.row)
            htlog_printf("[wb] t=%.0f wet boxes %s, file %s%s | %d in file | sent %u of %u in range within %.0f m, left out %u (over %d %u, no room %u) | "
                         "%u bytes at %u (after %u dry bytes), header %.0f | first: %s | at the feet: walls %.2f floors %.2f | floors with the lines %u, without 0",
                         now, g_wcfg.ibox ? "On" : "Off (Indoor boxes Off)", htwb_state_text(), ws.code ? "" : " (no wet-box lines in this run's floors)",
                         ws.state == HTIB_LOADED ? ws.n : 0, ws.sent, ws.inrange, (double)HT_GW_WB_RANGE, ws.inrange > ws.sent ? ws.inrange - ws.sent : 0u,
                         HT_GW_WB_SEND, ws.not_cap, ws.not_pool, ws.bytes, HT_GW_IB_OFFSET + ws.start, ws.start, (double)ws.hdr, ws.ids[0] ? ws.ids : "-",
                         (double)ws.w_feet, (double)ws.f_feet, ws.texts);
    }
    if (htl_mode()) { char lt[640]; htl_text(lt, (int)sizeof lt); htlog_printf("[lantern] t=%.0f %s", now, lt); } /* HTL-1; r2: 640 (the POM counters) */
    if (htl_mode()) { char la[900]; l1a_text(la, (int)sizeof la); htlog_printf("[1a] t=%.0f %s", now, la); } /* HTL-1A */
    shelter_text(sh, (int)sizeof sh);
    {   /* w007: the v3 data, map meters, the warp check, the world-load signal */
        char wt[96];
        warp_text(st, wt, (int)sizeof wt);
        htlog_printf("[w008] t=%.0f shelter data v%u open30 %s (built %u times, sent with the window) incidence30 %s i30 %.0f | look %s ground_wet %s | map meters %s HT %s | "
                    "warp reset %s | world loads: block %u player %u position %u", now,
                    g_shs.ver, g_shs.o30_any ? "yes" : "no", g_shs.o30_builds, g_wcfg.incidence ? "On" : "Off", (double)g_shv.pm[3], HTW_LOOK_NAMES[st->look >= 0 && st->look < HTW_LOOKS ? st->look : 3],
                    g_wcfg.gw_on ? "On" : "Off", g_wcfg.mm ? "On" : "Off", st->mm_ht ? "rain" : "dry", wt, g_wl.n_block, g_wl.n_chr, g_wl.n_pos);
    }
    {
        const size_t l = strlen(sh);
        _snprintf_s(sh + l, sizeof sh - l, _TRUNCATE, " | ");
        pipe_time_text(sh + strlen(sh), (int)(sizeof sh - strlen(sh)));
    }
    {   /* w004c: H1 */
        const size_t l = strlen(sh);
        _snprintf_s(sh + l, sizeof sh - l, _TRUNCATE, " | ");
        h1_state_text(sh + strlen(sh), (int)(sizeof sh - strlen(sh)));
    }
    {   /* w004b: the enemy state, the 10 ms player position and speed */
        const size_t l = strlen(sh);
        _snprintf_s(sh + l, sizeof sh - l, _TRUNCATE,
                    " | enemy %s view %s (data %u) strength %s timing %s W %.3f (auto %.3f, slot %s, rain for %.1f s) | enemy modules %ld patched %ld "
                    "(k fill %ld) refused %ld, pipelines patched %ld original %ld | player 10 ms %s(%.2f, %.2f, %.2f) speed %.2f m/s, fast reads %u failed %u",
                    !g_cfg.patch || !g_enemy_start ? "NOT PATCHED" : enemy_live() ? "on" : "off", HTW_EVIEW_NAMES[g_wcfg.eview], g_ews.view,
                    HTW_ESTR_NAMES[g_wcfg.estrength], HTW_TIMING_NAMES[g_wcfg.etiming], g_ews.W, g_ews.W_auto,
                    g_ews.slot >= 0 ? ht_gw_slot_name(g_ews.slot) : "-", g_ews.rain_s, g_n_enemy, g_n_epatched, g_n_ekfill, g_n_erefused, g_n_epipe,
                    g_n_epipe_orig, g_fast_ok ? "" : "none ", g_fast_pos[0], g_fast_pos[1], g_fast_pos[2], g_speed, g_fast_reads, g_fast_fail);
        {   /* w009: the enemy indoor boxes and the shelter map for the enemies (e015's 4480 / 7600) */
            unsigned es = 0, er = 0;
            const size_t l2 = strlen(sh);
            htib_estatus(&es, &er);
            _snprintf_s(sh + l2, sizeof sh - l2, _TRUNCATE, " | enemy indoor boxes %u (in range %u), enemy shelter map %s", es, er,
                        g_esh[8] > 0.0f ? "on (the ground's window)" : "off");
        }
    }
    static const char* const kG[4] = {"no g_eboot_address export (not shadPS4?)", "eboot not loaded", "signature MISMATCH (not BB 1.09?)", "ok"};
    char rain[160];
    if (!g_cfg.read_memory) {
        htlog_printf("[wet] t=%.0f read_memory=0: no game state, floors stay dry | patched %ld refused %ld driver-refused %ld pipelines %ld retry %ld/%ld buffers %ld",
                     now, g_n_patched, g_n_refused, g_n_drv_refused, g_n_pipe_patched, g_n_pipe_retry_ok, g_n_pipe_retry, g_n_buf);
        return;
    }
    if (st->rain.map >= 0 && st->rain.map < HT_GW_RAIN_MAPS)
        _snprintf_s(rain, sizeof rain, _TRUNCATE, "%d (S %d%s)", st->rain.rain, st->rain.s, st->rain.x == HT_GW_TERM_NONE ? "" : st->rain.x ? " X 1" : " X 0");
    else if (st->rain.map == HT_GW_SLOT_M36)
        _snprintf_s(rain, sizeof rain, _TRUNCATE, "%d (9811 %d 9812 %d 13601803 %d)", st->rain.rain, st->rain.hg_on, st->rain.hg_clear, st->rain.kos_clear);
    else
        _snprintf_s(rain, sizeof rain, _TRUNCATE, "%d (not an HT rain map)", st->rain.rain);
    htlog_printf("[wet] t=%.0f game %s base 0x%llx flags %s | player %s block 0x%08x %s region %s%d pos %s(%.2f, %.2f, %.2f) | rain %s | slot %s "
                 "W %.3f c %.2f%% S %.2f %s Ww %.3f | boxes %u (in range %u) flags 0x%x | patched %ld refused %ld driver-refused %ld "
                 "pipelines %ld retry %ld/%ld buffers %ld | reads %u failed %u | %s",
                 now, kG[gr->state & 3], (unsigned long long)gr->base, gr->flags_ok ? "ok" : "unreadable", gr->have_player ? "yes" : "no",
                 gr->block, gr->have_block ? ht_gw_slot_name(ht_gw_slot_of(gr->block)) : "(none)", gr->have_region ? "" : "?", gr->region,
                 gr->have_pos ? "" : "unreadable ", gr->pos[0], gr->pos[1], gr->pos[2], rain,
                 st->slot >= 0 ? ht_gw_slot_name(st->slot) : "-", st->W, 100.0 * st->c, st->S, st->stage ? st->stage : "-", st->Ww, st->boxes,
                 st->in_range, st->flags, g_n_patched, g_n_refused, g_n_drv_refused, g_n_pipe_patched, g_n_pipe_retry_ok, g_n_pipe_retry,
                 g_n_buf, gr->reads, gr->failed, sh);
}

/* ---------------------------------------------------------------- w015L HTR-OFF: the HT rain switch (htwet_rainsw.c; worker thread only) */
static HtRainSw g_rsw;
static void rain_switch_step(const HtGameRead* gr, int world_load)
{
    rsw_step(&g_rsw, g_wcfg.rain_off, g_cfg.read_memory, gr->state == GAME_OK && gr->flags_ok, world_load);
}
static void rain_switch_release(void) { rsw_release(&g_rsw, g_cfg.read_memory); }
static void rain_switch_text(char* o, int n) { rsw_text(&g_rsw, g_wcfg.rain_off, o, n); }

/* port_nvidia_fix F6: the one-time notice when this GPU's shader form matches none of the targets: at least one target module
 * identified, none patched, at least one refused, the background queue empty - held for F6_HOLD seconds (so a run that refuses one
 * module before its first patch, as can happen on AMD at a load, never shows it). Through the notice path (INI notice = 0: never). */
static void f6_check(double now, int pending)
{
    static double since = -1.0;
    const LONG ident = g_n_floor + g_n_enemy, patched = g_n_patched + g_n_epatched;
    const LONG refused = g_n_refused + g_n_drv_refused + g_n_erefused;
    if (!nt_on() || nt_mismatch_shown()) return;
    if (ht_f6_due(now, ident, patched, refused, pending, &since) && nt_mismatch_show(now)) {
        char a[96], b[96];
        ref_text(a, (int)sizeof a, g_rc_floor);
        ref_text(b, (int)sizeof b, g_rc_enemy);
        htlog_printf("[notice] F6 shown: target modules %ld (floor %ld, enemy %ld), patched 0, refused %ld | floor classes: %s | enemy classes: %s",
                     ident, g_n_floor, g_n_enemy, refused, a, b);
    }
}

static DWORD WINAPI worker_main(LPVOID param)
{
    HANDLE stop = (HANDLE)param;
    double last = htlog_seconds(), last_sum = last, last_game = -1.0e9, last_ini = last, last_status = -1.0e9;
    HtGameRead gr;
    HtWetStatus st;
    int last_state = -1, last_block = -2;
    htwl_init(&g_wl);
    memset(&gr, 0, sizeof gr);
    memset(&st, 0, sizeof st);
    st.slot = -1;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    SetThreadDescription(GetCurrentThread(), L"htwet_w003");
    wet_init();
    ew_init();
    {
        wchar_t sd[1100];
        _snwprintf_s(sd, 1100, _TRUNCATE, L"%s\\htwet_shelter", g_cfg.dll_dir);
        hts_init(sd);
        memset(&g_shs, 0, sizeof g_shs);
    }
    {
        char m[720];
        while (htd_take_msg(m, (int)sizeof m)) htlog_printf("%s", m); /* w010: the start's dry_enemies.txt read */
    }
    htlog_printf("[worker] started: 10 ms ticks (ripple time), game state + data every 100 ms, INI every 2 s, read_memory=%d, shelter=%d "
                 "(w004a: files from <dll folder>\\htwet_shelter, read on this thread only)", g_cfg.read_memory, g_wcfg.shelter);
    htui_publish_cfg(&g_wcfg, g_cfg.patch, g_cfg.patch && g_enemy_start, g_menu_vk, g_menu_name);
    htui_publish_ib(g_ib_tmpl); /* w005 */
    {
        char m[640]; /* r3: 640 (htwet_ib.c msg) */
        while (htib_take_msg(m, (int)sizeof m)) htlog_printf("%s", m); /* w005: the start's file read and template choice */
    }
    if (g_menu_vk > 0 && g_ini_path[0]) htui_start(g_self, g_ini_path);
    else htlog_printf("[ui] no settings window (menu_key = none, or no INI path)");
    for (;;) {
        double now, dt;
        float rt;
        static float p100[3];
        static double t100 = -1.0;
        DWORD w = WaitForSingleObject(stop, 10);
        if (w != WAIT_TIMEOUT) break;
        now = htlog_seconds();
        dt = now - last;
        last = now;
        if (htui_take_kick() || now - last_ini >= 2.0) { /* w003b: the window wrote the INI: the same reload at once */
            ini_reload();
            last_ini = now;
        }
        rt = wet_ripple_time(&g_wcfg, dt);
        if (now - last_game >= 0.1 - 0.002) {
            HtWetIn in;
            double gdt = last_game < 0.0 ? 0.0 : now - last_game;
            memset(&in, 0, sizeof in);
            if (g_cfg.read_memory) game_read(&gr);
            else { memset(&gr, 0, sizeof gr); gr.state = GAME_NO_BASE; gr.block = 0xffffffffu; }
            in.have_player = gr.have_player;
            in.have_block = gr.have_block;
            in.block = gr.block;
            in.have_pos = gr.have_pos;
            memcpy(in.pos, gr.pos, sizeof in.pos);
            in.flag = (gr.state == GAME_OK && gr.flags_ok) ? game_flag : NULL; /* no flag manager: every flag 0 -> no rain */
            {   /* w007 (S1): shadPS4's world load = a block change or a new player instance. w009: the position back after a gap is
                 * the shared ht_gw_warp_step's gap rule now (wet_step, INI warp_gap), so the port-only "position back" signal is gone */
                const int why = htwl_step(&g_wl, gr.have_block, gr.block, gr.have_player ? gr.chr : 0u, gr.have_pos);
                in.world_load = (why & (HTWL_BLOCK | HTWL_CHR)) != 0;
                if (in.world_load) htd_reload("world load"); /* w010: dry_enemies.txt again when it changed (bbhost e013's rule) */
                if (in.world_load) htwb_reload("world load"); /* r3: ht_wet_boxes.txt again when it changed (fix5's rule) */
                if (why && g_cfg.log_level >= 1)
                    htlog_printf("[wet] world load (%s%s) at block 0x%08x, position %s", why & HTWL_BLOCK ? "block " : "", why & HTWL_CHR ? "player " : "",
                                 gr.block, gr.have_pos ? "readable" : "unreadable");
                rain_switch_step(&gr, in.world_load); /* w015L HTR-OFF: every 100 ms, so also at once after a world load */
            }
            wet_step(&g_wcfg, gdt, &in, &g_wd, &st);
            {
                char m[240];
                while (wet_take_msg(m, (int)sizeof m)) htlog_printf("%s", m);
            }
            /* w004b: the enemy area W (e005 ht_ew_area on the same rain) and the 80 bytes of this publish;
             * w007: + e009's map meters on the ground's HT weather and e011's warp dry on the ground's warp of this step */
            ew_step(&g_wcfg, gdt, st.rain.rain, gr.have_block, gr.block, wet_rain(), st.warp_now);
            ew_values(&g_wcfg, enemy_live(), gr.have_pos, gr.pos, &g_ev);
            /* w004c: bit0 = the player cylinder of the P families (w004b's flag), bit1 = the D families' one while H1 is not healthy */
            h1_cfg(g_wcfg.h1_log || g_wcfg.h1, g_wcfg.h1_log, g_wcfg.h1, enemy_live() && g_wcfg.eview == HTW_EV_TINT);
            g_ev.flags = (g_ev.flags & 1u) ? (1u | (h1_capsule_d() ? 2u : 0u)) : 0u;
            ew_status(&g_ews);
            {
                char m[220];
                while (ew_take_msg(m, (int)sizeof m)) htlog_printf("%s", m);
            }
            if (gr.have_pos) {
                memcpy(g_fast_pos, gr.pos, sizeof g_fast_pos);
                g_fast_ok = 1;
                if (t100 >= 0.0 && now > t100) {
                    const float dx = gr.pos[0] - p100[0], dy = gr.pos[1] - p100[1], dz = gr.pos[2] - p100[2];
                    g_speed = (float)(sqrtf(dx * dx + dy * dy + dz * dz) / (now - t100));
                }
                memcpy(p100, gr.pos, sizeof p100);
                t100 = now;
            } else {
                g_fast_ok = 0;
                g_speed = 0.0f;
                t100 = -1.0;
            }
            /* w004a: the shelter layer (files and window on this thread; never the render path) */
            (void)hts_step(g_wcfg.shelter, gr.have_block, gr.block, gr.have_pos, gr.pos, now);
            {
                char m[220];
                while (hts_take_msg(m, (int)sizeof m)) htlog_printf("%s", m);
            }
            hts_status(&g_shs);
            hts_values(&g_shv, g_wcfg.view == HTW_VIEW_SHELTER, g_wcfg.room_edge_smooth ? 1.0f : 0.0f, g_wcfg.incidence); /* w008: i30 */
            {   /* w005: the indoor boxes (records at 4608 + their count in the header pad, in the same publish; nib 0 = w004c's bytes) */
                char m[640]; /* r3: 640 (htwet_ib.c msg) */
                const unsigned nib = htib_step(g_wcfg.ibox, gr.have_block, gr.block, gr.have_pos, gr.pos, g_ibr);
                float wbh = 0.0f; /* r3: the wet boxes after the dry records (none without the code: nothing changes) */
                const unsigned nwb = htwb_step(g_wcfg.ibox, gr.have_block, gr.block, gr.have_pos, gr.pos, g_ibr, &wbh);
                while (htib_take_msg(m, (int)sizeof m)) htlog_printf("%s", m);
                if (htwb_code()) g_wd.sheen.s[2] = wbh; /* r3: 4316 = nw + 64 x (W - 4608) / 16 (fix5); without the code it stays 0 */
                htib_status(&g_ibs);
                /* w009 (stage 3): the enemy half at e015's offsets - the HT box count / edge of this publish's ground data (one list),
                 * the enemy indoor boxes (flag 2, w007's pick, layout 2) and the shelter values (mode 1 = the ground's window is on the GPU) */
                ew_values_boxes(&g_ev, g_wd.h.box_count, g_wd.wet.edge);
                g_enib = htib_estep(g_wcfg.ibox && g_ev.view != 0u, gr.have_block, gr.block, gr.have_pos, gr.pos, g_eib);
                ew_shelter_values(g_ev.view != 0u, g_shv.pm[0], g_shv.pm[2], gr.have_block ? gr.block : 0u, (float)g_shv.info[1],
                                  (float)(g_shv.info[2] & 0xffffu), (float)(g_shv.info[2] >> 16), g_esh);
                {   /* w010 (stage 4): the dry records at enemy +7680 (not written while there never was one: w009's bytes) */
                    char dm_msg[720];
                    const int dm_on = htd_step(g_dry_start && enemy_live(), gr.have_block, gr.block, gr.have_player ? gr.wcm : 0u, game_read_mem, &g_dm);
                    while (htd_take_msg(dm_msg, (int)sizeof dm_msg)) htlog_printf("%s", dm_msg);
                    wet_publish_all_e3(&g_wd, &g_shv, g_shs.seq ? (const void*)hts_window() : NULL, g_shs.seq, &g_ev, (nib || nwb) ? g_ibr : NULL, nib,
                                       g_shs.seq ? (const void*)hts_o30(NULL) : NULL, g_eib, g_esh, dm_on ? &g_dm : NULL, nwb != 0); /* w008: + the open30 block with the window; r3: + the wet block */
                }
            }
            /* w004c fix round: the other half of wet_force_dcyl - a D pipeline without its pair or an H1 stop that came after the flags
             * above were made (the publish ends with a locked exchange, the hooks set their state with a locked op before they write) */
            if ((g_ev.flags & 1u) && !(g_ev.flags & 2u) && h1_capsule_d()) wet_force_dcyl();
            if (g_cfg.read_memory) h1_worker_step(&gr); /* w004b: the passive H1 walk (logs only) */
            last_game = now;
            if (gr.state != last_state) {
                htlog_printf("[game] %s (base 0x%llx)", gr.state == GAME_OK ? "eboot base + signature ok" : gr.state == GAME_BAD_SIG ?
                             "the 16 bytes at base+0x13cfb60 do not match: no game state is used" : gr.state == GAME_NO_BASE ?
                             "eboot not loaded yet (or read_memory=0)" : "g_eboot_address is not exported: no game state", (unsigned long long)gr.base);
                last_state = gr.state;
            }
            if ((int)(gr.have_block ? gr.block >> 16 : 0xffffu) != last_block) {
                htlog_printf("[game] map %s (block 0x%08x, region %d)", gr.have_block ? ht_gw_slot_name(ht_gw_slot_of(gr.block)) : "none",
                             gr.block, gr.region);
                last_block = (int)(gr.have_block ? gr.block >> 16 : 0xffffu);
            }
        } else {
            wet_publish_rt(rt);
            if (g_cfg.read_memory && gr.have_pos) { /* w004b: the player's feet every 10 ms (12 bytes at the validated transform) */
                float fp[4];
                if (game_pos_fast(fp)) {
                    fp[3] = HTEW_RADIUS;
                    wet_publish_ew_pos(fp);
                    memcpy(g_fast_pos, fp, sizeof g_fast_pos);
                    g_fast_reads++;
                } else {
                    g_fast_fail++;
                }
            }
        }
        {   /* r2h2 B3: the route of the key toasts and the prep line (logged by htt_set_route when first used / changed) */
            const char* why = NULL;
            const int sl = g_active == CH_SL;
            const uint32_t ven = inst_vendor(); /* r3 B4: NVIDIA when any NVIDIA device was made */
            const int can = as_on() && nt_can_draw(&why);
            const int route = htl_mode() ? htt_route_rule(sl, ven, can) : HTT_ROUTE_PRESENT; /* B4: shadPS4 as before (the notice only, no GDI toasts) */
            char rw[300];
            _snprintf_s(rw, sizeof rw, _TRUNCATE, "%s%s", sl ? (ven == HTT_VENDOR_NVIDIA ? "Streamline on an NVIDIA GPU (DLSS-G may own the swapchain)"
                                                               : ven == 0u ? "Streamline, the GPU vendor not known yet (no device made), " /* r3 B6 */
                                                                                          : "Streamline on a non-NVIDIA GPU, ")
                                                              : "",
                        sl && ven == HTT_VENDOR_NVIDIA ? "" : (why ? why : (as_on() ? "?" : "the present-time notice is off (async_compile = 0)")));
#ifdef HT20_TEST_FAKEGPU
            if (g_test_route && htl_mode()) { /* r3 C: TEST BUILD only - the INI forces the route (Lantern; shadPS4 keeps the notice) */
                const size_t l = strlen(rw);
                _snprintf_s(rw + l, sizeof rw - l, _TRUNCATE, " - TEST BUILD: test_toast_route = %s forces it (the rule gave %s)", g_test_route_txt,
                            route == HTT_ROUTE_GDI ? "gdi" : "present");
                htt_set_route(g_test_route, rw);
            } else
#endif
            htt_set_route(route, htl_mode() ? rw : NULL); /* shadPS4: not logged (its log stays r2h's) */
        }
        if (as_on()) { /* w006: the notice follows the background jobs; refused kinds are not patched again */
            uint32_t hr;
            f6_check(now, as_pending()); /* port_nvidia_fix F6 */
            nt_tick(now, as_pending());
            if (htl_bbport()) { /* BBPort: hash + form (a refused motion form does not switch off the plain form, and the other way round) */
                int hm = 0;
                while ((hr = as_take_refused_f(&hm)) != 0) bad_add_f(hr, hm);
            } else
            while ((hr = as_take_refused()) != 0) bad_add(hr);
        }
        if (now - last_status >= 1.0 - 0.005) {
            {   /* w006: the 1 s lines of the cache, the background compile and the notice (only when they changed) */
                static char w6last[3][900];
                char t[900];
                int k;
                for (k = 0; k < 3; k++) {
                    t[0] = 0;
                    if (k == 0) pc_second(now, t, (int)sizeof t);
                    else if (k == 1 && as_on()) as_text(t, (int)sizeof t);
                    else if (k == 2 && nt_on()) nt_text(t, (int)sizeof t);
                    if (t[0] && strcmp(t, w6last[k]) != 0 && g_cfg.log_level >= 1) {
                        htlog_printf("%s 1s t=%.0f %s", k == 0 ? "[pcache]" : k == 1 ? "[async]" : "[notice]", now, t);
                        strncpy_s(w6last[k], sizeof w6last[k], t, _TRUNCATE);
                    }
                }
            }
            if (g_cfg.log_level >= 1) status_line(now, &gr, &st);
            if (htl_bbport() && g_cfg.log_level >= 1) bbm_second(now); /* BBPort: the object-motion counters (only when they changed) */
            if (g_cfg.log_level >= 1) { /* w010: the dry line (only when it changed) */
                static char dlast[700];
                char dl[700];
                HtDryStatus ds;
                HtAsCounts ac;
                static const char* const kDs[7] = {"no target", "unreadable", "ignored (a bad line)", "no file", "no DLL folder", "not read", "loaded"};
                htd_status(&ds);
                as_counts(&ac);
                _snprintf_s(dl, sizeof dl, _TRUNCATE, "dry enemies %s | file %s (%d target%s, %d at the start) | this map: %u target%s, records %u (gen %u, changes %u, over 32 %u) | "
                            "chr_list rows %u reads %u%s | VS 3deaa573 modules %ld marked %ld refused %ld | dry FS %ld (dry variant refused %ld) | copies with the marked VS %ld "
                            "(dry FS without a marked VS %ld), made %d",
                            g_dry_start ? "ON" : "off", kDs[ds.state >= -5 && ds.state <= 1 ? ds.state + 5 : 5],
                            ds.targets, ds.targets == 1 ? "" : "s", ds.start_targets, ds.here, ds.here == 1 ? "" : "s", ds.count, ds.gen, ds.writes, ds.over,
                            ds.chr_rows, ds.chr_reads, ds.chr_fail ? " (no main player)" : "", g_n_vs, g_n_vs_marked, g_n_vs_refused, g_n_dry_fs, g_n_dry_fs_ref,
                            g_n_vs_pipes, g_n_vs_nomark, ac.vs_done);
                if (strcmp(dl, dlast) != 0 && (g_dry_start || ds.state != HTD_NO_FILE)) {
                    htlog_printf("[dry] 1s t=%.0f %s", now, dl);
                    strncpy_s(dlast, sizeof dlast, dl, _TRUNCATE);
                }
            }
            ui_status(&gr, &st);
            h1_second();
            last_status = now;
        }
        if (now - last_sum >= (double)g_cfg.summary_sec - 0.05) {
            LONG64 sig;
            st_summary_line();
            sig = (LONG64)g_vk_requests * 7 + g_vk_other * 3 + g_vk_not_vulkan;
            if (sig != g_hook_logged_sig) {
                log_hook_counters("counters");
                g_hook_logged_sig = sig;
            }
            last_sum = now;
            htlog_flush();
        }
    }
    rain_switch_release(); /* w015L HTR-OFF */
    htui_stop();
    wet_publish_off();
    hts_free();
    htib_free();
    htlog_printf("[worker] stopped (data buffers set to off)");
    htlog_flush();
    FreeLibraryAndExitThread(g_thread_ref, 0);
}

static void worker_start(void)
{
    AcquireSRWLockExclusive(&g_tl);
    if (!g_thread) { /* w003: the worker also runs without a log (it feeds the data buffer) */
        HMODULE ref = NULL;
        HANDLE ev = CreateEventW(NULL, TRUE, FALSE, NULL);
        if (ev && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void*)&g_cfg, &ref)) {
            g_thread_ref = ref;
            g_thread = CreateThread(NULL, 256 * 1024, worker_main, ev, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
            if (!g_thread) { FreeLibrary(ref); g_thread_ref = NULL; }
        }
        if (g_thread) g_stop = ev;
        else {
            if (ev) CloseHandle(ev);
            ReleaseSRWLockExclusive(&g_tl);
            st_error("worker thread not started: the data buffer stays off (the game's own pixels)");
            return;
        }
    }
    ReleaseSRWLockExclusive(&g_tl);
}

static void worker_stop(void)
{
    HANDLE t, s;
    AcquireSRWLockExclusive(&g_tl);
    t = g_thread;
    s = g_stop;
    g_thread = NULL;
    g_stop = NULL;
    ReleaseSRWLockExclusive(&g_tl);
    if (!t) return;
    SetEvent(s);
    if (WaitForSingleObject(t, 3000) == WAIT_OBJECT_0) CloseHandle(s); /* else the thread still uses s: leave it */
    CloseHandle(t);
}

/* ---------------------------------------------------------------- forward declarations */
static PFN_vkVoidFunction VKAPI_CALL top_GetInstanceProcAddr(VkInstance instance, const char* name);
static PFN_vkVoidFunction VKAPI_CALL top_GetInstanceProcAddr_sl(VkInstance instance, const char* name); /* r2 F8 */
static PFN_vkVoidFunction VKAPI_CALL top_GetDeviceProcAddr(VkDevice device, const char* name);

/* ---------------------------------------------------------------- instance */
static void log_modules(void)
{
    static HMODULE mods[1024];
    DWORD needed = 0, i, n;
    wchar_t w[1024];
    char u[1100];
    int suite = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &needed)) { htlog_printf("[inst] module list unavailable"); return; }
    n = needed / sizeof(HMODULE);
    if (n > 1024) n = 1024;
    for (i = 0; i < n; i++) {
        const wchar_t* base;
        wchar_t low[260];
        size_t k;
        int interesting, in_sys;
        if (!GetModuleFileNameW(mods[i], w, 1024)) continue;
        w[1023] = 0;
        base = wcsrchr(w, L'\\');
        base = base ? base + 1 : w;
        for (k = 0; k < 259 && base[k]; k++) low[k] = (base[k] >= L'A' && base[k] <= L'Z') ? (wchar_t)(base[k] + 32) : base[k];
        low[k] = 0;
        interesting = wcsstr(low, L"vulkan") || wcsstr(low, L"vklayer") || wcsstr(low, L"layer") || wcsstr(low, L"amdvlk") ||
                      wcsstr(low, L"amdxc") || wcsstr(low, L"reshade") || wcsstr(low, L"graphics-hook") || wcsstr(low, L"suite") ||
                      wcsstr(low, L"renderdoc") || wcsstr(low, L"nvoglv") || wcsstr(low, L"htwet") || !wcscmp(low, L"version.dll") ||
                      !wcscmp(low, L"winmm.dll") || wcsstr(low, L"overlay");
        if (!interesting) continue;
        in_sys = in_system32(w);
        w2u(w, u, sizeof u);
        if (!wcscmp(low, L"vulkan-1.dll") && !in_sys) {
            suite = 1;
            htlog_printf("[inst] module %s  <-- vulkan-1.dll NOT from System32 (BBNextGenSuite or another loader proxy)", u);
        } else {
            htlog_printf("[inst] module %s%s", u, in_sys ? " (System32)" : "");
        }
    }
    htlog_printf("[inst] BBNextGenSuite-style vulkan-1.dll proxy present: %s", suite ? "YES" : "no");
}

static void log_instance(const VkInstanceCreateInfo* ci, VkResult r, PFN_vkCreateInstance create, int tracked, PFN_vkGetInstanceProcAddr gipa)
{
    char u[1100];
    uint32_t i, api = 0;
    if (!htlog_is_open()) return;
    if (ci && ci->pApplicationInfo) api = ci->pApplicationInfo->apiVersion;
    htlog_printf("[inst] vkCreateInstance result=%d apiVersion=%u.%u.%u app=\"%s\" engine=\"%s\"%s", (int)r, VK_API_VERSION_MAJOR(api),
                 VK_API_VERSION_MINOR(api), VK_API_VERSION_PATCH(api),
                 (ci && ci->pApplicationInfo && ci->pApplicationInfo->pApplicationName) ? ci->pApplicationInfo->pApplicationName : "",
                 (ci && ci->pApplicationInfo && ci->pApplicationInfo->pEngineName) ? ci->pApplicationInfo->pEngineName : "",
                 tracked ? "" : " (not tracked: instance table full; calls still go to the real functions)");
    if (ci) {
        uint32_t nl = ci->enabledLayerCount > 64 ? 64 : ci->enabledLayerCount, ne = ci->enabledExtensionCount > 128 ? 128 : ci->enabledExtensionCount;
        htlog_printf("[inst] layers in the create info: %u", ci->enabledLayerCount);
        for (i = 0; i < nl && ci->ppEnabledLayerNames; i++)
            htlog_printf("[inst]   layer %u: %s", i, ci->ppEnabledLayerNames[i] ? ci->ppEnabledLayerNames[i] : "(null)");
        htlog_printf("[inst] instance extensions: %u", ci->enabledExtensionCount);
        for (i = 0; i < ne && ci->ppEnabledExtensionNames; i++)
            htlog_printf("[inst]   ext %u: %s", i, ci->ppEnabledExtensionNames[i] ? ci->ppEnabledExtensionNames[i] : "(null)");
    }
    module_path_of(fn_addr((PFN_vkVoidFunction)gipa), u, sizeof u); /* r2 F8: the chain of this create (vulkan-1 = 2.0.0's g_real_gipa) */
    htlog_printf("[inst] below this DLL: real vkGetInstanceProcAddr in %s", u);
    module_path_of(fn_addr((PFN_vkVoidFunction)create), u, sizeof u);
    htlog_printf("[inst] below this DLL: real vkCreateInstance in %s", u);
    log_modules();
    htlog_flush();
}

/* r2 F8: the body of 2.0.0's ht_CreateInstance with the chain's vkGetInstanceProcAddr; the first create decides HT's chain */
static VkResult create_instance(int ch, const VkInstanceCreateInfo* ci, const VkAllocationCallbacks* alloc, VkInstance* out)
{
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkCreateInstance create;
    VkResult r;
    int slot = -1, f;
    LONG prev;
    ensure_init();
    AcquireSRWLockExclusive(&g_bind_lock);
    prev = InterlockedCompareExchange(&g_active, ch, -1); /* the freeze */
    gipa = ch == CH_SL ? g_sl_gipa : g_real_gipa;
    ReleaseSRWLockExclusive(&g_bind_lock);
    if (prev < 0 && ch == CH_SL && gipa) { /* Streamline: the module reference only from now on. r3 D: GetModuleHandleExW (the loader
                                            * lock) never inside g_bind_lock - taken outside it (the freeze above fixed gipa: only this
                                            * thread won it), stored under it, a surplus one freed outside it (on_gipa's order) */
        HMODULE ref = NULL;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)fn_addr((PFN_vkVoidFunction)gipa), &ref) && ref) {
            AcquireSRWLockExclusive(&g_bind_lock);
            if (!g_sl_ref) { g_sl_ref = ref; ref = NULL; }
            ReleaseSRWLockExclusive(&g_bind_lock);
            if (ref) FreeLibrary(ref);
        }
    }
    if (prev >= 0 && prev != ch) { /* a create through the other chain after HT chose its chain: passed through, not tracked */
        PFN_vkCreateInstance c = gipa ? (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance") : NULL;
        InterlockedIncrement(&g_vk_inst_other);
        htlog_printf("[inst] vkCreateInstance through the %s chain after HT chose the %s chain: passed through, not tracked",
                     ch == CH_SL ? "Streamline" : "vulkan-1", prev == CH_SL ? "Streamline" : "vulkan-1");
        return c ? c(ci, alloc, out) : VK_ERROR_INITIALIZATION_FAILED;
    }
    if (prev < 0 && ch == CH_SL)
        htlog_printf("[inst] HT's chain: Streamline %s (sl.interposer.dll below this DLL, vulkan-1.dll below Streamline)", g_sl_desc);
    create = gipa ? (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance") : NULL;
    if (!create) { /* cannot happen: this intercept is only handed out when the real one exists */
        if (prev < 0) InterlockedCompareExchange(&g_active, -1, ch);
        st_error("vkCreateInstance: the real function is missing");
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    r = create(ci, alloc, out);
    if (r != VK_SUCCESS && prev < 0) { /* the first create failed: nothing decided yet (Lantern may fall back to vulkan-1) */
        HMODULE drop = NULL;
        AcquireSRWLockExclusive(&g_bind_lock);
        InterlockedCompareExchange(&g_active, -1, ch);
        if (ch == CH_SL) { drop = g_sl_ref; g_sl_ref = NULL; }
        ReleaseSRWLockExclusive(&g_bind_lock);
        if (drop) FreeLibrary(drop); /* outside the lock (loader lock order) */
    }
    if (r == VK_SUCCESS && out && *out) {
        VkInstance h = *out;
        PFN_vkDestroyInstance di = (PFN_vkDestroyInstance)gipa(h, "vkDestroyInstance");
        PFN_vkCreateDevice cd = (PFN_vkCreateDevice)gipa(h, "vkCreateDevice");
        PFN_vkGetDeviceProcAddr gd = (PFN_vkGetDeviceProcAddr)gipa(h, "vkGetDeviceProcAddr");
        if (di) g_last_DestroyInstance = di;
        if (cd) g_last_CreateDevice = cd;
        if (gd) InterlockedCompareExchangePointer((PVOID volatile*)&g_fallback_gdpa, fn_addr((PFN_vkVoidFunction)gd), NULL);
        slot = reserve_slot(&g_inst[0].used, sizeof g_inst[0], MAX_INST);
        if (slot >= 0) {
            InstEnt* e = &g_inst[slot];
            e->inst = h;
            e->key = *(void* const*)h; /* the real function just created it */
            e->gipa = gipa;
            e->api = (ci && ci->pApplicationInfo) ? ci->pApplicationInfo->apiVersion : VK_API_VERSION_1_0;
            e->DestroyInstance = di;
            e->CreateDevice = cd;
            e->GetDeviceProcAddr = gd;
            e->GetPhysicalDeviceProperties = (PFN_vkGetPhysicalDeviceProperties)gipa(h, "vkGetPhysicalDeviceProperties");
            e->GetPhysicalDeviceProperties2 =
                e->api >= VK_API_VERSION_1_1 ? (PFN_vkGetPhysicalDeviceProperties2)gipa(h, "vkGetPhysicalDeviceProperties2") : NULL;
            e->GetPhysicalDeviceMemoryProperties = (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(h, "vkGetPhysicalDeviceMemoryProperties");
            e->GetPhysicalDeviceQueueFamilyProperties = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(h, "vkGetPhysicalDeviceQueueFamilyProperties");
            e->GetPhysicalDeviceSurfaceCapabilitiesKHR = (PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)gipa(h, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
            for (f = 0; f < F_COUNT; f++) e->ifn[f] = gipa(h, FN_NAME[f]);
            set_used(&e->used, 1);
        } else {
            st_error("instance table full (16): this instance is not tracked; its calls still go to the real functions");
        }
    }
    log_instance(ci, r, create, r != VK_SUCCESS || slot >= 0, gipa);
    return r;
}
static VkResult VKAPI_CALL ht_CreateInstance(const VkInstanceCreateInfo* c, const VkAllocationCallbacks* a, VkInstance* o) { return create_instance(CH_VK1, c, a, o); }
static VkResult VKAPI_CALL ht_CreateInstance_sl(const VkInstanceCreateInfo* c, const VkAllocationCallbacks* a, VkInstance* o) { return create_instance(CH_SL, c, a, o); }

static void VKAPI_CALL ht_DestroyInstance(VkInstance instance, const VkAllocationCallbacks* alloc)
{
    InstEnt* e = inst_find(instance);
    PFN_vkDestroyInstance f = e ? e->DestroyInstance : NULL;
    PFN_vkGetInstanceProcAddr ag = act_gipa(); /* r2 F8: HT's chain (vulkan-1 = 2.0.0's g_real_gipa) */
    if (!f && instance && ag) f = (PFN_vkDestroyInstance)ag(instance, "vkDestroyInstance");
    if (!f) f = g_last_DestroyInstance; /* VK_NULL_HANDLE or an instance the real loader does not know: same function */
    if (e) set_used(&e->used, 0);
    if (f) f(instance, alloc);
    else if (instance) st_error("vkDestroyInstance: no real function found: not forwarded");
    htlog_printf("[inst] vkDestroyInstance (tracked instances left: %d)", live_instances());
    if (live_instances() == 0) {
        worker_stop();
        log_hook_counters("at vkDestroyInstance");
        st_final("vkDestroyInstance", 0);
        htlog_flush();
    }
}

/* ---------------------------------------------------------------- device */
static const char* stype_name(VkStructureType s)
{
    switch ((int)s) {
    case 47: return "(loader instance link info)";
    case 48: return "(loader device link info)";
    case 1000059000: return "Features2";
    case 49: return "Vulkan11Features";
    case 51: return "Vulkan12Features";
    case 53: return "Vulkan13Features";
    case 55: return "Vulkan14Features";
    case 1000257000: return "BufferDeviceAddressFeatures";
    case 1000286000: return "Robustness2FeaturesEXT";
    case 1000190002: return "VertexAttributeDivisorFeatures";
    default: return "(other)";
    }
}

static int has_ext(const VkDeviceCreateInfo* ci, const char* name)
{
    uint32_t i, n;
    if (!ci || !ci->ppEnabledExtensionNames) return 0;
    n = ci->enabledExtensionCount > 512 ? 512 : ci->enabledExtensionCount;
    for (i = 0; i < n; i++)
        if (ci->ppEnabledExtensionNames[i] && !strcmp(ci->ppEnabledExtensionNames[i], name)) return 1;
    return 0;
}

static void log_device(InstEnt* ie, VkPhysicalDevice phys, const VkDeviceCreateInfo* ci, VkResult r)
{
    VkPhysicalDeviceProperties p;
    const VkBaseInStructure* s;
    char line[1400];
    size_t used;
    uint32_t i, n;
    int guard, bda = -1;
    if (!htlog_is_open()) return;
    memset(&p, 0, sizeof p);
    if (ie && ie->GetPhysicalDeviceProperties && r == VK_SUCCESS) ie->GetPhysicalDeviceProperties(phys, &p);
    htlog_printf("[dev] vkCreateDevice result=%d gpu=\"%s\" vendor=0x%04x device=0x%04x api=%u.%u.%u driverVersion=0x%08x type=%d",
                 (int)r, p.deviceName, p.vendorID, p.deviceID, VK_API_VERSION_MAJOR(p.apiVersion), VK_API_VERSION_MINOR(p.apiVersion),
                 VK_API_VERSION_PATCH(p.apiVersion), p.driverVersion, (int)p.deviceType);
    htlog_printf("[dev] limits: maxPushConstantsSize=%u maxBoundDescriptorSets=%u maxPerStageResources=%u "
                 "maxPerStageDescriptorSampledImages=%u maxPerStageDescriptorStorageBuffers=%u maxColorAttachments=%u "
                 "maxFragmentOutputAttachments=%u maxDescriptorSetStorageBuffers=%u",
                 p.limits.maxPushConstantsSize, p.limits.maxBoundDescriptorSets, p.limits.maxPerStageResources,
                 p.limits.maxPerStageDescriptorSampledImages, p.limits.maxPerStageDescriptorStorageBuffers, p.limits.maxColorAttachments,
                 p.limits.maxFragmentOutputAttachments, p.limits.maxDescriptorSetStorageBuffers);
    if (ie && ie->GetPhysicalDeviceProperties2 && p.apiVersion >= VK_API_VERSION_1_2) {
        VkPhysicalDeviceProperties2 p2;
        VkPhysicalDeviceDriverProperties drv;
        VkPhysicalDevicePushDescriptorPropertiesKHR pd;
        int want_pd = has_ext(ci, "VK_KHR_push_descriptor") || p.apiVersion >= VK_API_VERSION_1_4;
        memset(&p2, 0, sizeof p2);
        memset(&drv, 0, sizeof drv);
        memset(&pd, 0, sizeof pd);
        p2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        p2.pNext = &drv;
        drv.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        pd.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PUSH_DESCRIPTOR_PROPERTIES_KHR;
        drv.pNext = want_pd ? &pd : NULL;
        ie->GetPhysicalDeviceProperties2(phys, &p2);
        htlog_printf("[dev] driver: id=%d name=\"%s\" info=\"%s\" conformance=%u.%u.%u.%u maxPushDescriptors=%s%u", (int)drv.driverID,
                     drv.driverName, drv.driverInfo, drv.conformanceVersion.major, drv.conformanceVersion.minor,
                     drv.conformanceVersion.subminor, drv.conformanceVersion.patch, want_pd ? "" : "(not queried) ", pd.maxPushDescriptors);
    }
    if (!ci) return;
    n = ci->enabledExtensionCount > 512 ? 512 : ci->enabledExtensionCount;
    htlog_printf("[dev] device extensions: %u", ci->enabledExtensionCount);
    used = 0;
    line[0] = 0;
    for (i = 0; i < n && ci->ppEnabledExtensionNames; i++) {
        int k = _snprintf_s(line + used, sizeof line - used, _TRUNCATE, "%s%s", used ? " " : "",
                            ci->ppEnabledExtensionNames[i] ? ci->ppEnabledExtensionNames[i] : "(null)");
        if (k > 0) used += (size_t)k;
        if (used > 900 || k < 0) {
            htlog_printf("[dev]   %s", line);
            used = 0;
            line[0] = 0;
        }
    }
    if (used) htlog_printf("[dev]   %s", line);
    htlog_printf("[dev] queues: %u create infos, pEnabledFeatures %s", ci->queueCreateInfoCount, ci->pEnabledFeatures ? "set" : "NULL");
    for (s = (const VkBaseInStructure*)ci->pNext, guard = 0; s && guard < 64; s = s->pNext, guard++) {
        switch ((int)s->sType) {
        case 1000059000: {
            const VkPhysicalDeviceFeatures2* f = (const VkPhysicalDeviceFeatures2*)s;
            htlog_printf("[dev] pNext %s: robustBufferAccess=%u shaderInt64=%u shaderInt16=%u fragmentStoresAndAtomics=%u "
                         "independentBlend=%u geometryShader=%u tessellationShader=%u",
                         stype_name(s->sType), f->features.robustBufferAccess, f->features.shaderInt64, f->features.shaderInt16,
                         f->features.fragmentStoresAndAtomics, f->features.independentBlend, f->features.geometryShader,
                         f->features.tessellationShader);
            break;
        }
        case 51: {
            const VkPhysicalDeviceVulkan12Features* f = (const VkPhysicalDeviceVulkan12Features*)s;
            bda = (int)f->bufferDeviceAddress;
            htlog_printf("[dev] pNext %s: bufferDeviceAddress=%u descriptorIndexing=%u timelineSemaphore=%u shaderFloat16=%u "
                         "scalarBlockLayout=%u",
                         stype_name(s->sType), f->bufferDeviceAddress, f->descriptorIndexing, f->timelineSemaphore, f->shaderFloat16,
                         f->scalarBlockLayout);
            break;
        }
        case 53: {
            const VkPhysicalDeviceVulkan13Features* f = (const VkPhysicalDeviceVulkan13Features*)s;
            htlog_printf("[dev] pNext %s: dynamicRendering=%u synchronization2=%u maintenance4=%u", stype_name(s->sType), f->dynamicRendering,
                         f->synchronization2, f->maintenance4);
            break;
        }
        case 1000257000: {
            const VkPhysicalDeviceBufferDeviceAddressFeatures* f = (const VkPhysicalDeviceBufferDeviceAddressFeatures*)s;
            bda = (int)f->bufferDeviceAddress;
            htlog_printf("[dev] pNext %s: bufferDeviceAddress=%u", stype_name(s->sType), f->bufferDeviceAddress);
            break;
        }
        case 1000286000: {
            const VkPhysicalDeviceRobustness2FeaturesEXT* f = (const VkPhysicalDeviceRobustness2FeaturesEXT*)s;
            htlog_printf("[dev] pNext %s: robustBufferAccess2=%u robustImageAccess2=%u nullDescriptor=%u", stype_name(s->sType),
                         f->robustBufferAccess2, f->robustImageAccess2, f->nullDescriptor);
            break;
        }
        default:
            htlog_printf("[dev] pNext sType %d %s", (int)s->sType, stype_name(s->sType));
            break;
        }
    }
    htlog_printf("[dev] bufferDeviceAddress enabled: %s", bda < 0 ? "not in the pNext chain" : bda ? "yes" : "no");
    htlog_flush();
}

/* bufferDeviceAddress as the app enabled it (Vulkan12Features or BufferDeviceAddressFeatures); 0 when absent */
static int bda_enabled(const VkDeviceCreateInfo* ci)
{
    const VkBaseInStructure* s;
    int guard, on = 0;
    if (!ci) return 0;
    for (s = (const VkBaseInStructure*)ci->pNext, guard = 0; s && guard < 64; s = s->pNext, guard++) {
        if ((int)s->sType == 51) on |= ((const VkPhysicalDeviceVulkan12Features*)s)->bufferDeviceAddress != 0;
        else if ((int)s->sType == 1000257000) on |= ((const VkPhysicalDeviceBufferDeviceAddressFeatures*)s)->bufferDeviceAddress != 0;
    }
    return on;
}

/* w003: the data buffer, made with the functions below this DLL before vkCreateDevice returns to the app; zero = off */
static void make_data_buffer(InstEnt* ie, VkPhysicalDevice phys, DevEnt* e, const VkDeviceCreateInfo* ci, int attempt)
{
    uint64_t capture_buf = 0, capture_mem = 0;
    VkBufferOpaqueCaptureAddressCreateInfo bcap = {VK_STRUCTURE_TYPE_BUFFER_OPAQUE_CAPTURE_ADDRESS_CREATE_INFO};
    VkMemoryOpaqueCaptureAddressAllocateInfo mcap = {VK_STRUCTURE_TYPE_MEMORY_OPAQUE_CAPTURE_ADDRESS_ALLOCATE_INFO};
    PFN_vkGetDeviceProcAddr g = e->gdpa;
    PFN_vkCreateBuffer cb;
    PFN_vkGetBufferMemoryRequirements gmr;
    PFN_vkAllocateMemory am;
    PFN_vkBindBufferMemory bm;
    PFN_vkMapMemory mm;
    PFN_vkGetBufferDeviceAddress gba;
    VkBufferCreateInfo bi;
    VkMemoryRequirements mr;
    VkPhysicalDeviceMemoryProperties mp;
    VkMemoryAllocateInfo ai;
    VkMemoryAllocateFlagsInfo fi;
    VkBufferDeviceAddressInfo di;
    VkResult r;
    uint32_t i, type = 0xffffffffu, want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const char* why = NULL;
    if (!g_cfg.patch) { htlog_printf("[data] patch=0: no data buffer, no shader is changed"); return; }
    if (!bda_enabled(ci)) { htlog_printf("[data] the app did not enable bufferDeviceAddress: no data buffer, no shader is changed on this device"); return; }
    if (!g || !ie || !ie->GetPhysicalDeviceMemoryProperties) { htlog_printf("[data] no instance functions for this device: no patch on it"); return; }
    cb = (PFN_vkCreateBuffer)g(e->dev, "vkCreateBuffer");
    gmr = (PFN_vkGetBufferMemoryRequirements)g(e->dev, "vkGetBufferMemoryRequirements");
    am = (PFN_vkAllocateMemory)g(e->dev, "vkAllocateMemory");
    bm = (PFN_vkBindBufferMemory)g(e->dev, "vkBindBufferMemory");
    mm = (PFN_vkMapMemory)g(e->dev, "vkMapMemory");
    gba = (PFN_vkGetBufferDeviceAddress)g(e->dev, "vkGetBufferDeviceAddress");
    if (!gba) gba = (PFN_vkGetBufferDeviceAddress)g(e->dev, "vkGetBufferDeviceAddressKHR");
    e->DestroyBuffer = (PFN_vkDestroyBuffer)g(e->dev, "vkDestroyBuffer");
    e->FreeMemory = (PFN_vkFreeMemory)g(e->dev, "vkFreeMemory");
    e->UnmapMemory = (PFN_vkUnmapMemory)g(e->dev, "vkUnmapMemory");
    e->DeviceWaitIdle = (PFN_vkDeviceWaitIdle)g(e->dev, "vkDeviceWaitIdle");
    if (!cb || !gmr || !am || !bm || !mm || !gba || !e->DestroyBuffer || !e->FreeMemory || !e->UnmapMemory || !e->DeviceWaitIdle) {
        htlog_printf("[data] a device function is missing: no patch on this device");
        return;
    }
    memset(&bi, 0, sizeof bi);
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    geo_load_once(); /* w016L */
    bi.size = (VkDeviceSize)HTW_BUF_BYTES + (VkDeviceSize)g_geo.count * 4u; /* w016L: + the S1 table */
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (attempt) {
        if (attempt == 2) disk_address(e->disk,bi.size,&capture_buf,&capture_mem);
        bcap.opaqueCaptureAddress=capture_buf;bi.flags|=VK_BUFFER_CREATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT;
        bi.pNext=&bcap;
    }
    r = cb(e->dev, &bi, NULL, &e->buf);
    if (r != VK_SUCCESS && attempt && r != VK_ERROR_DEVICE_LOST) {
        e->buf=VK_NULL_HANDLE;
        if (htl_bbport()) /* BBPort mode only: each fall to a lower stage is logged */
            htlog_printf("[bbp] data buffer: stage %d fell at vkCreateBuffer (VkResult %d; recorded capture values buffer 0x%llx, memory 0x%llx): "
                         "trying stage %d", attempt, (int)r, (unsigned long long)capture_buf, (unsigned long long)capture_mem, attempt - 1);
        make_data_buffer(ie,phys,e,ci,attempt-1);return;
    }
    if (r != VK_SUCCESS) { htlog_printf("[data] vkCreateBuffer %d: no patch on this device", (int)r); e->buf = VK_NULL_HANDLE; return; }
    gmr(e->dev, e->buf, &mr);
    ie->GetPhysicalDeviceMemoryProperties(phys, &mp);
    for (i = 0; i < mp.memoryTypeCount && i < 32; i++) /* HOST_VISIBLE | COHERENT, DEVICE_LOCAL preferred */
        if ((mr.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want &&
            (type == 0xffffffffu || ((mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) &&
                                     !(mp.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))))
            type = i;
    if (type == 0xffffffffu) why = "no HOST_VISIBLE|COHERENT memory type";
    if (!why) {
        memset(&ai, 0, sizeof ai);
        memset(&fi, 0, sizeof fi);
        fi.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
        fi.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        if (attempt) {
            fi.flags |= VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT;
            mcap.opaqueCaptureAddress=capture_mem;fi.pNext=&mcap;
        }
        ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ai.pNext = &fi;
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = type;
        r = am(e->dev, &ai, NULL, &e->mem);
        if (r != VK_SUCCESS) { why = "vkAllocateMemory failed"; e->mem = VK_NULL_HANDLE; }
    }
    if (!why && (r=bm(e->dev, e->buf, e->mem, 0)) != VK_SUCCESS) why = "vkBindBufferMemory failed";
    if (!why && ((r=mm(e->dev, e->mem, 0, VK_WHOLE_SIZE, 0, &e->map)) != VK_SUCCESS || !e->map)) { why = "vkMapMemory failed"; e->map = NULL; }
    if (!why) {
        memset(&di, 0, sizeof di);
        di.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
        di.buffer = e->buf;
        e->addr = gba(e->dev, &di);
        if (!e->addr) why = "vkGetBufferDeviceAddress returned 0";
    }
    if (!why && !ht16_attach_buffer(e->map, (size_t)bi.size, g_geo.count ? &g_geo : NULL)) why = "data buffer table full"; /* w016L */
    if (!why && g_geo.count) htlog_printf("[s1] table attached: %zu bytes after the %u legacy bytes, flags %u", g_geo.count * 4u, HTW_BUF_BYTES, g_geo.flags);
    if (why) {
        htlog_printf("[data] %s: no patch on this device", why);
        if (e->map) e->UnmapMemory(e->dev, e->mem);
        e->DestroyBuffer(e->dev, e->buf, NULL);
        if (e->mem) e->FreeMemory(e->dev, e->mem, NULL);
        e->map = NULL;
        e->mem = VK_NULL_HANDLE;
        e->buf = VK_NULL_HANDLE;
        e->addr = 0;
        if (htl_bbport() && attempt && r != VK_ERROR_DEVICE_LOST) /* BBPort mode only: the "[data] ... no patch" line above was this stage only */
            htlog_printf("[bbp] data buffer: stage %d fell (%s, VkResult %d; recorded capture values buffer 0x%llx, memory 0x%llx): trying stage %d",
                         attempt, why, (int)r, (unsigned long long)capture_buf, (unsigned long long)capture_mem, attempt - 1);
        if(attempt && r!=VK_ERROR_DEVICE_LOST) make_data_buffer(ie,phys,e,ci,attempt-1);
        return;
    }
    if(attempt) disk_save_address(e->disk,bi.size,e->buf,e->mem);
    InterlockedIncrement(&g_n_buf);
    htlog_printf("[data] data buffer: %u bytes, memory type %u (flags 0x%x), device address 0x%016llx, zeroed (off) before the app got the device",
                 HTW_BUF_BYTES, type, mp.memoryTypes[type].propertyFlags, (unsigned long long)e->addr);
    if (htl_bbport()) /* BBPort mode only: the stage the buffer was made at, what the address file held and this run's address */
        htlog_printf("[bbp] data buffer made at stage %d = %s (2 = replay of the recorded address, 1 = record only, 0 = plain); recorded capture "
                     "values (buffer-%llu.addr, read at stage 2 only): buffer 0x%llx, memory 0x%llx (0 = none or not read); this run's device address 0x%016llx", attempt, /* BBPort: text */
                     attempt == 2 ? (capture_buf || capture_mem ? "replay of the recorded address" : "record (stage 2, no recorded address yet)")
                                  : attempt == 1 ? "record only (after a fall from stage 2)" : "plain (no capture / replay)",
                     (unsigned long long)bi.size, (unsigned long long)capture_buf, (unsigned long long)capture_mem, (unsigned long long)e->addr);
}

static VkResult VKAPI_CALL ht_CreateDevice(VkPhysicalDevice phys, const VkDeviceCreateInfo* ci, const VkAllocationCallbacks* alloc, VkDevice* out)
{
    InstEnt* ie = phys ? inst_find_key(*(void* const*)phys) : NULL;
    PFN_vkCreateDevice create = ie && ie->CreateDevice ? ie->CreateDevice : g_last_CreateDevice;
    VkResult r;
    int slot = -1, f, disk_enabled=0;
    uint32_t cd_vendor = 0; /* r3 B4 */
    if (!create) { /* cannot happen: handed out only after an instance gave us the real one */
        st_error("vkCreateDevice: the real function is missing");
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if(ie && g_cfg.enabled && g_cfg.patch && g_pcache_cfg) r=disk_device_create(ie->inst,ie->gipa,phys,create,ci,alloc,out,&disk_enabled);
    else r = create(phys, ci, alloc, out);
    if (htl_bbport()) /* BBPort mode only: how the device was made - ht_disk.cpp's silent returns to the app's settings show here */
        htlog_printf("[bbp] vkCreateDevice result %d: %s (pipeline_cache=%d, enabled=%d, patch=%d)", (int)r,
                     r != VK_SUCCESS ? "NO device was made (the call failed; this line says nothing about whose settings were used)" /* BBPort */
                     : disk_enabled ? "made WITH HT's additions for the disk cache (VK_KHR_pipeline_binary, its feature, bufferDeviceAddressCaptureReplay)"
                     : !(ie && g_cfg.enabled && g_cfg.patch && g_pcache_cfg) ? "the app's own settings, HT's disk caches are off (nothing was asked for)"
                     : "the app's OWN settings - HT's additions were NOT applied (an extension or feature is missing, the feature chain is not "
                       "one HT can copy, or the driver declined them): no pipeline binaries on disk and no address replay in this run (pipelines.bin still runs)",
                     (int)g_pcache_cfg, (int)g_cfg.enabled, (int)g_cfg.patch);
    if (r == VK_SUCCESS && out && *out && ie && ie->GetPhysicalDeviceProperties) { /* r2h2 B2: the GPU vendor decides the present-time hooks on Streamline */
        VkPhysicalDeviceProperties vp;
        memset(&vp, 0, sizeof vp);
        ie->GetPhysicalDeviceProperties(phys, &vp);
        InterlockedExchange(&g_dev_vendor, (LONG)vp.vendorID);
        if (vp.vendorID == HTT_VENDOR_NVIDIA) InterlockedExchange(&g_nv_any, 1); /* r3 B4: never cleared (a later device cannot flip it) */
        cd_vendor = vp.vendorID;
    }
    if (r == VK_SUCCESS && out && *out) {
        VkDevice d = *out;
        PFN_vkGetDeviceProcAddr gd = ie && ie->GetDeviceProcAddr ? ie->GetDeviceProcAddr : g_fallback_gdpa;
        slot = reserve_slot(&g_dev[0].used, sizeof g_dev[0], MAX_DEV);
        if (slot >= 0) {
            DevEnt* e = &g_dev[slot];
            e->vendor = cd_vendor; /* r3 B4 */
            e->dev = d;
            e->key = *(void* const*)d; /* the real function just created it */
            e->tid = GetCurrentThreadId();
            e->gdpa = gd;
            for (f = 0; f < F_COUNT; f++) {
                e->dfn[f] = gd ? gd(d, FN_NAME[f]) : NULL;
                e->ifn[f] = ie ? ie->ifn[f] : NULL;
            }
            e->addr = 0;
            e->map = NULL;
            e->buf = VK_NULL_HANDLE;
            e->mem = VK_NULL_HANDLE;
            ensure_init();
            e->phys = phys;
            e->disk=disk_enabled && gd ? disk_open(d,gd,g_cfg.dll_dir) : NULL;
            if (htl_bbport() && disk_enabled) /* BBPort mode only: disk_open's silent NULL returns show here */
                htlog_printf("[bbp] disk_open: %s", !e->disk ? "NOT opened (a pipeline-binary device function, the driver's global key, the graphics "
                             "profile or the folder is missing): no pipeline binaries on disk, the data buffer without capture / replay"
                             : disk_first_batch(e->disk) ? "htwet_cache\\binary-v1 opened beside the DLL; no .bin in it yet (this run fills it)"
                             : "htwet_cache\\binary-v1 opened beside the DLL; it holds .bin files (this run restores what matches)");
            if (g_cfg.enabled) make_data_buffer(ie, phys, e, ci,e->disk ? 2 : 0);
            if (e->addr && ie && ie->GetPhysicalDeviceProperties) { /* w006: the DLL's pipeline cache and the notice of this device */
                VkPhysicalDeviceProperties pp;
                HtNtDev nd;
                int fb;
                memset(&pp, 0, sizeof pp);
                ie->GetPhysicalDeviceProperties(phys, &pp);
                fb = (pp.apiVersion >= VK_API_VERSION_1_3 && ie->api >= VK_API_VERSION_1_3) || has_ext(ci, "VK_EXT_pipeline_creation_feedback");
                pc_device_created(d, gd, &pp, e->addr, fb);
                memset(&nd, 0, sizeof nd);
                nd.dev = d;
                nd.phys = phys;
                nd.gdpa = gd;
                nd.gpmp = ie->GetPhysicalDeviceMemoryProperties;
                nd.gqfp = ie->GetPhysicalDeviceQueueFamilyProperties;
                nd.gsc = ie->GetPhysicalDeviceSurfaceCapabilitiesKHR;
                nt_device(&nd);
            }
            cmd_fb_note(e);
            set_used(&e->used, 1);
        } else {
            st_error("device table full (16): this device is not tracked; its calls still go to the real functions");
        }
    }
    if (!ie) htlog_printf("[dev] note: the physical device's instance is not in this DLL's table (no GPU details; latest vkCreateDevice used)");
    log_device(ie, phys, ci, r);
    if (r == VK_SUCCESS) worker_start();
    return r;
}

/* The real device function: what vkGetInstanceProcAddr (via_inst) or vkGetDeviceProcAddr returned for this device. */
static PFN_vkVoidFunction dev_real(VkDevice device, int f, int via_inst, DevEnt** pe)
{
    DevEnt* e = dev_find(device);
    PFN_vkVoidFunction p = NULL;
    PFN_vkGetDeviceProcAddr g;
    *pe = e;
    if (e) p = via_inst ? e->ifn[f] : e->dfn[f];
    if (p || device == VK_NULL_HANDLE) return p;
    g = (e && e->gdpa) ? e->gdpa : g_fallback_gdpa; /* an untracked device */
    return g ? g(device, FN_NAME[f]) : NULL;
}

/* ---------------------------------------------------------------- w003: patched modules (original code kept for the
 * pipeline fallback); matched by (device, handle) value */
#define MAX_PM 8192
typedef struct PMod { VkDevice dev; VkShaderModule mod; uint32_t* code; size_t bytes; uint32_t hash;
                     uint32_t* pcode; size_t pbytes; } PMod; /* w006 async: mod = the app's ORIGINAL module, pcode = its patched code */
static PMod g_pm[MAX_PM];
static int g_npm;
static SRWLOCK g_pm_lock = SRWLOCK_INIT;
#define MAX_BAD 128
static uint32_t g_bad_hash[MAX_BAD]; /* hashes whose patched code a driver refused: never patched again */
static int g_nbad;
static uint32_t g_seen_hash[256];   /* floor hashes already logged */
static int g_nseen;
static uint32_t g_ref_hash[256];    /* floor hashes whose refusal was logged */
static int g_nref;

static int pm_add2(VkDevice d, VkShaderModule m, uint32_t* code, size_t bytes, uint32_t hash, uint32_t* pcode, size_t pbytes);
static int pm_add(VkDevice d, VkShaderModule m, uint32_t* code, size_t bytes, uint32_t hash) { return pm_add2(d, m, code, bytes, hash, NULL, 0); }
static int pm_add2(VkDevice d, VkShaderModule m, uint32_t* code, size_t bytes, uint32_t hash, uint32_t* pcode, size_t pbytes)
{
    int ok = 0, i;
    AcquireSRWLockExclusive(&g_pm_lock);
    for (i = 0; i < g_npm; i++)
        if (!g_pm[i].mod) break;
    if (i < MAX_PM) {
        g_pm[i].dev = d;
        g_pm[i].mod = m;
        g_pm[i].code = code;
        g_pm[i].bytes = bytes;
        g_pm[i].hash = hash;
        g_pm[i].pcode = pcode;
        g_pm[i].pbytes = pbytes;
        if (i == g_npm) g_npm++;
        ok = 1;
    }
    ReleaseSRWLockExclusive(&g_pm_lock);
    return ok;
}
/* a COPY of the original code of a patched module (HeapAlloc; the caller frees), or NULL */
static uint32_t* pm_original(VkDevice d, VkShaderModule m, size_t* bytes, uint32_t* hash)
{
    uint32_t* c = NULL;
    int i;
    AcquireSRWLockShared(&g_pm_lock);
    for (i = 0; i < g_npm; i++)
        if (g_pm[i].mod == m && g_pm[i].dev == d && m) {
            c = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, g_pm[i].bytes);
            if (c) { memcpy(c, g_pm[i].code, g_pm[i].bytes); *bytes = g_pm[i].bytes; *hash = g_pm[i].hash; }
            break;
        }
    ReleaseSRWLockShared(&g_pm_lock);
    return c;
}
/* w006: a COPY of the patched code of an async module (HeapAlloc; the caller frees), or NULL */
static uint32_t* pm_patched(VkDevice d, VkShaderModule m, size_t* bytes, uint32_t* hash)
{
    uint32_t* c = NULL;
    int i;
    AcquireSRWLockShared(&g_pm_lock);
    for (i = 0; i < g_npm; i++)
        if (g_pm[i].mod == m && g_pm[i].dev == d && m) {
            if (g_pm[i].pcode) {
                c = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, g_pm[i].pbytes);
                if (c) { memcpy(c, g_pm[i].pcode, g_pm[i].pbytes); *bytes = g_pm[i].pbytes; *hash = g_pm[i].hash; }
            }
            break;
        }
    ReleaseSRWLockShared(&g_pm_lock);
    return c;
}
static int pm_is(VkDevice d, VkShaderModule m)
{
    int i, r = 0;
    if (!m) return 0;
    AcquireSRWLockShared(&g_pm_lock);
    for (i = 0; i < g_npm; i++)
        if (g_pm[i].mod == m && g_pm[i].dev == d) { r = 1; break; }
    ReleaseSRWLockShared(&g_pm_lock);
    return r;
}
static void pm_remove(VkDevice d, VkShaderModule m, int all_of_device)
{
    int i;
    AcquireSRWLockExclusive(&g_pm_lock);
    for (i = 0; i < g_npm; i++)
        if (g_pm[i].mod && g_pm[i].dev == d && (all_of_device || g_pm[i].mod == m)) {
            HeapFree(GetProcessHeap(), 0, g_pm[i].code);
            if (g_pm[i].pcode) HeapFree(GetProcessHeap(), 0, g_pm[i].pcode);
            memset(&g_pm[i], 0, sizeof g_pm[i]);
        }
    ReleaseSRWLockExclusive(&g_pm_lock);
}
static int hash_listed(const uint32_t* list, int n, uint32_t h)
{
    int i;
    for (i = 0; i < n; i++)
        if (list[i] == h) return 1;
    return 0;
}
static void bad_add(uint32_t h)
{
    AcquireSRWLockExclusive(&g_pm_lock);
    if (!hash_listed(g_bad_hash, g_nbad, h) && g_nbad < MAX_BAD) g_bad_hash[g_nbad++] = h;
    ReleaseSRWLockExclusive(&g_pm_lock);
}
static int is_bad(uint32_t h)
{
    int r;
    AcquireSRWLockShared(&g_pm_lock);
    r = hash_listed(g_bad_hash, g_nbad, h);
    ReleaseSRWLockShared(&g_pm_lock);
    return r;
}
/* 1 the first time this hash is refused (its reason is logged once per kind at log_level 1) */
static int first_refused(uint32_t h)
{
    int r = 0;
    AcquireSRWLockExclusive(&g_pm_lock);
    if (!hash_listed(g_ref_hash, g_nref, h) && g_nref < 256) { g_ref_hash[g_nref++] = h; r = 1; }
    ReleaseSRWLockExclusive(&g_pm_lock);
    return r;
}
/* 1 the first time this hash is seen (for one log line per kind) */
static int first_seen(uint32_t h)
{
    int r = 0;
    AcquireSRWLockExclusive(&g_pm_lock);
    if (!hash_listed(g_seen_hash, g_nseen, h) && g_nseen < 256) { g_seen_hash[g_nseen++] = h; r = 1; }
    ReleaseSRWLockExclusive(&g_pm_lock);
    return r;
}

/* w004b: modules of the 11 enemy families (patched or not), matched by (device, handle): the family for the pipeline logs and
 * the pipeline-time categories */
#define MAX_EM 4096
typedef struct EMod { VkDevice dev; VkShaderModule mod; int fam; int patched; int gloss, colour; int dry; } EMod; /* w004c: + the paint bindings; w010: + dry */
static EMod g_em[MAX_EM];
static int g_nem;
static void em_add_b(VkDevice d, VkShaderModule m, int fam, int patched, int gloss, int colour);
static void em_add(VkDevice d, VkShaderModule m, int fam, int patched) { em_add_b(d, m, fam, patched, -1, -1); }
static void em_add_b(VkDevice d, VkShaderModule m, int fam, int patched, int gloss, int colour)
{
    int i;
    AcquireSRWLockExclusive(&g_pm_lock);
    for (i = 0; i < g_nem; i++)
        if (!g_em[i].mod) break;
    if (i < MAX_EM) {
        g_em[i].dev = d;
        g_em[i].mod = m;
        g_em[i].fam = fam;
        g_em[i].patched = patched;
        g_em[i].gloss = gloss;
        g_em[i].colour = colour;
        if (i == g_nem) g_nem++;
    }
    ReleaseSRWLockExclusive(&g_pm_lock);
}
/* w010: the module carries the DRY variant (the allow-list of the marked VS) */
static void em_set_dry(VkDevice d, VkShaderModule m)
{
    int i;
    AcquireSRWLockExclusive(&g_pm_lock);
    for (i = 0; i < g_nem; i++)
        if (g_em[i].mod == m && g_em[i].dev == d && m) { g_em[i].dry = 1; break; }
    ReleaseSRWLockExclusive(&g_pm_lock);
}
static int em_dry(VkDevice d, VkShaderModule m)
{
    int i, r = 0;
    if (!m) return 0;
    AcquireSRWLockShared(&g_pm_lock);
    for (i = 0; i < g_nem; i++)
        if (g_em[i].mod == m && g_em[i].dev == d) { r = g_em[i].dry && g_em[i].patched; break; }
    ReleaseSRWLockShared(&g_pm_lock);
    return r;
}
#include "htwet_grass.inc"
#include "htwet_bbpm.inc" /* BBPort: bbport's object-motion forms (reached only from htl_bbport() branches) */
/* w010: the marked code of the app's VS 3deaa573 modules (the app's module stays the original), by (device, handle) */
#define MAX_VM 512
typedef struct VMod { VkDevice dev; VkShaderModule mod; uint32_t* code; size_t bytes; } VMod;
static VMod g_vm[MAX_VM];
static int g_nvm;
static SRWLOCK g_vm_lock = SRWLOCK_INIT;
static int vm_add(VkDevice d, VkShaderModule m, uint32_t* code, size_t bytes) /* takes code (HeapAlloc) on success */
{
    int i, ok = 0;
    AcquireSRWLockExclusive(&g_vm_lock);
    for (i = 0; i < g_nvm; i++)
        if (!g_vm[i].mod) break;
    if (i < MAX_VM) {
        g_vm[i].dev = d; g_vm[i].mod = m; g_vm[i].code = code; g_vm[i].bytes = bytes;
        if (i == g_nvm) g_nvm++;
        ok = 1;
    }
    ReleaseSRWLockExclusive(&g_vm_lock);
    return ok;
}
static uint32_t* vm_code(VkDevice d, VkShaderModule m, size_t* bytes) /* a COPY (HeapAlloc; the caller frees) or NULL */
{
    uint32_t* c = NULL;
    int i;
    if (!m) return NULL;
    AcquireSRWLockShared(&g_vm_lock);
    for (i = 0; i < g_nvm; i++)
        if (g_vm[i].mod == m && g_vm[i].dev == d) {
            c = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, g_vm[i].bytes);
            if (c) { memcpy(c, g_vm[i].code, g_vm[i].bytes); *bytes = g_vm[i].bytes; }
            break;
        }
    ReleaseSRWLockShared(&g_vm_lock);
    return c;
}
static void vm_remove(VkDevice d, VkShaderModule m, int all_of_device)
{
    int i;
    AcquireSRWLockExclusive(&g_vm_lock);
    for (i = 0; i < g_nvm; i++)
        if (g_vm[i].mod && g_vm[i].dev == d && (all_of_device || g_vm[i].mod == m)) {
            htv_free(g_vm[i].code);
            memset(&g_vm[i], 0, sizeof g_vm[i]);
        }
    ReleaseSRWLockExclusive(&g_vm_lock);
}
static int em_find(VkDevice d, VkShaderModule m, int* patched)
{
    int i, f = -1;
    if (!m) return -1;
    AcquireSRWLockShared(&g_pm_lock);
    for (i = 0; i < g_nem; i++)
        if (g_em[i].mod == m && g_em[i].dev == d) { f = g_em[i].fam; if (patched) *patched = g_em[i].patched; break; }
    ReleaseSRWLockShared(&g_pm_lock);
    return f;
}
/* w004c: the paint bindings of a patched module (-1 none) */
static int em_bindings(VkDevice d, VkShaderModule m, int* gloss, int* colour)
{
    int i, f = -1;
    *gloss = *colour = -1;
    if (!m) return -1;
    AcquireSRWLockShared(&g_pm_lock);
    for (i = 0; i < g_nem; i++)
        if (g_em[i].mod == m && g_em[i].dev == d) { f = g_em[i].fam; *gloss = g_em[i].gloss; *colour = g_em[i].colour; break; }
    ReleaseSRWLockShared(&g_pm_lock);
    return f;
}
static void em_remove(VkDevice d, VkShaderModule m, int all_of_device)
{
    int i;
    AcquireSRWLockExclusive(&g_pm_lock);
    for (i = 0; i < g_nem; i++)
        if (g_em[i].mod && g_em[i].dev == d && (all_of_device || g_em[i].mod == m)) memset(&g_em[i], 0, sizeof g_em[i]);
    ReleaseSRWLockExclusive(&g_pm_lock);
}

static void enemy_summary(const char* why)
{
    char b[1200];
    size_t at = 0;
    int f;
    b[0] = 0;
    for (f = 0; f < HTE_FAMILIES; f++) {
        int r = _snprintf_s(b + at, sizeof b - at, _TRUNCATE, "%s%08x %ld/%ld%s", at ? ", " : "", HTE_FAM[f].hash, g_fam_ok[f], g_fam_mods[f],
                            g_fam_ref[f] ? " (refused)" : "");
        if (r > 0) at += (size_t)r;
    }
    htlog_printf("[enemy] summary (%s): modules %ld, patched %ld (k fill %ld), refused %ld | per family patched/modules: %s | pipelines with a "
                 "patched enemy FS %ld, with an original enemy FS %ld", why, g_n_enemy, g_n_epatched, g_n_ekfill, g_n_erefused, b, g_n_epipe, g_n_epipe_orig);
    {   /* port_nvidia_fix F6: the refusal classes */
        char rc[96];
        ref_text(rc, (int)sizeof rc, g_rc_enemy);
        htlog_printf("[enemy] refusal classes (%s): %s", why, rc);
    }
}

static void w003_summary(const char* why)
{
    htlog_printf("[w003] summary (%s): floor modules %ld, patched %ld, refused by the checks %ld, refused by the driver %ld, pipelines with a "
                 "patched FS %ld, pipelines made again with the original code %ld (ok %ld), data buffers %ld, floor kinds seen %d, kinds the "
                 "driver refused %d",
                 why, g_n_floor, g_n_patched, g_n_refused, g_n_drv_refused, g_n_pipe_patched, g_n_pipe_retry, g_n_pipe_retry_ok, g_n_buf, g_nseen,
                 g_nbad);
    {   /* port_nvidia_fix F6: the refusal classes */
        char rc[96];
        ref_text(rc, (int)sizeof rc, g_rc_floor);
        htlog_printf("[w003] refusal classes (%s): %s", why, rc);
    }
}

static void destroy_device(int via, VkDevice device, const VkAllocationCallbacks* alloc)
{
    DevEnt* e;
    PFN_vkDestroyDevice f = (PFN_vkDestroyDevice)dev_real(device, F_DestroyDevice, via, &e);
    if (device) { /* w006: background jobs (dropped / waited for) and their pipelines, the DLL's cache (saved), the notice's objects */
        DevEnt* e3;
        PFN_vkDestroyPipeline dp3 = (PFN_vkDestroyPipeline)dev_real(device, F_DestroyPipeline, via, &e3);
        as_device_destroy(device, dp3);
        nt_device_destroy(device);
        pc_device_destroy(device);
        if(e){AcquireSRWLockExclusive(&g_disk_lifetime);disk_close(e->disk);e->disk=NULL;ReleaseSRWLockExclusive(&g_disk_lifetime);}
    }
    if (e && e->map) { /* the shaders of this device stop reading it before it goes */
        wet_detach(e->map);
        e->DeviceWaitIdle(device);
        e->UnmapMemory(device, e->mem);
        e->FreeMemory(device, e->mem, NULL);
        e->DestroyBuffer(device, e->buf, NULL);
        e->map = NULL;
        e->addr = 0;
        htlog_printf("[data] data buffer freed at vkDestroyDevice");
    }
    if (device) { /* w004c: the H1 pairs of this device (the app destroyed its own pipelines before, as Vulkan requires) */
        PFN_vkDestroyPipeline dp = (PFN_vkDestroyPipeline)dev_real(device, F_DestroyPipeline, via, &e);
        VkPipeline xs[64];
        int n, j, tot = 0;
        while ((n = h1_pair_take_device((uint64_t)(uintptr_t)device, xs, 64)) > 0) {
            for (j = 0; j < n; j++)
                if (dp) dp(device, xs[j], NULL);
            tot += n;
        }
        if (tot) htlog_printf("[h1] vkDestroyDevice: %d pair pipeline(s) the app left were destroyed", tot);
        e = dev_find(device);
    }
    if (device && htl_mode()) l1a_device_gone(via, device); /* HTL-1A: the twins of this device */
    if (device) pm_remove(device, VK_NULL_HANDLE, 1);
    if (device) em_remove(device, VK_NULL_HANDLE, 1);
    if (device) grass_forget(device,VK_NULL_HANDLE);
    if (device && htl_bbport()) bbm_psb_forget(device, VK_NULL_HANDLE); /* BBPort */
    if (device) vm_remove(device, VK_NULL_HANDLE, 1); /* w010 */
    if (e) set_used(&e->used, 0);
    if (f) f(device, alloc);
    else if (device) st_error("vkDestroyDevice: no real function found: not forwarded");
    htlog_printf("[dev] vkDestroyDevice");
    if (htl_bbport()) bbm_summary("vkDestroyDevice"); /* BBPort */
    w003_summary("vkDestroyDevice");
    enemy_summary("vkDestroyDevice");
    st_final("vkDestroyDevice", 0);
}

/* w004b: a module that is not a floor. An enemy family (OpString hash) is patched when the game started with patch = 1 and
 * enemy = 1 (htwet_epatch.c); a refused module, a driver refusal or a hash the driver refused before -> the app's create info.
 * Every other module: the app's create info as it is (w004a). */
static VkResult create_enemy_module(int via, VkDevice device, const VkShaderModuleCreateInfo* ci, const VkAllocationCallbacks* alloc,
                                    VkShaderModule* mod, DevEnt* e, const uint32_t* sp, size_t sw, /* HTL-1: sp / sw = what the patchers read */
                                    int bform) /* BBPort: 1 = sp / sw is the N4-only copy of an object-motion form (bbport mode; 0 elsewhere) */
{
    PFN_vkCreateShaderModule f = (PFN_vkCreateShaderModule)dev_real(device, F_CreateShaderModule, via, &e);
    SpvMarker mk;
    int fam, rc, first;
    VkResult r;
    uint32_t* pc = NULL;
    size_t pw = 0;
    HtEPatchInfo inf;
    char why[256];
    LONG nf;
    memset(&inf, 0, sizeof inf);
    if (spv_marker(sp, sw * 4u, &mk) != SPV_MARKER) return f(device, ci, alloc, mod);
    if ((fam = hte_family(mk.hash)) < 0) {
        if (g_dry_start && mk.hash == (uint64_t)HTV_MARK_HASH) { /* w010: the app's module stays the original; its marked code is kept */
            uint32_t* vc = NULL;
            size_t vw = 0;
            HtVMarkInfo vi;
            const LONG nv = InterlockedIncrement(&g_n_vs);
            r = f(device, ci, alloc, mod);
            if (r != VK_SUCCESS || !*mod) return r;
            {   /* BBPort mode only (this hash only): bbport's projection jitter sits in the OpReturn block - hbp_ret_split puts the
                 * OpReturn alone in a new block for the mark; HBP_NOTHING / HBP_REFUSED: the module as it is (the mark says its own refusal) */
                uint32_t* bc = NULL;
                size_t bw = 0;
                char bwhy[200] = "";
                const int brc = htl_bbport() ? hbp_ret_split(sp, sw, &bc, &bw, bwhy, sizeof bwhy) : HBP_NOTHING;
                if (htl_bbport() && (InterlockedIncrement(&g_n_bbp[0][brc == HBP_DONE ? 0 : brc == HBP_NOTHING ? 1 : 2]) == 1 || g_cfg.log_level >= 2))
                    htlog_printf("[bbp] VS %08x pre-step split: %s - %s", HTV_MARK_HASH, brc == HBP_DONE ? "DONE" : brc == HBP_NOTHING ? "NOTHING" : "REFUSED", bwhy);
                rc = htv_mark_ex(brc == HBP_DONE ? bc : sp, brc == HBP_DONE ? bw : sw, e->addr, (htl_mode() || htl_bbport()) ? HTV_ALLOW_PSB : 0u, &vc, &vw, &vi, why, sizeof why); /* HTL-DRY; BBPort M2: + bbport mode (the same value as before when htl_bbport() == 0) */
                hbp_free(bc);
            }
            if (rc == HTV_PATCHED && vm_add(device, *mod, vc, vw * 4u)) {
                const LONG nm = InterlockedIncrement(&g_n_vs_marked);
                if (nm == 1 || g_cfg.log_level >= 2) htlog_printf("[dry] VS %08x marked (" HTV_MARK_ID "): %s (module %ld, thread %lu)", HTV_MARK_HASH, why, nv, GetCurrentThreadId());
                if (htl_bbport()) bbm_vs_note(sp, sw, 1, why); /* BBPort */
            } else {
                const LONG nr = InterlockedIncrement(&g_n_vs_refused);
                if (rc == HTV_PATCHED) { htv_free(vc); _snprintf_s(why, sizeof why, _TRUNCATE, "the marked-VS table is full"); }
                if (nr == 1 || g_cfg.log_level >= 2) htlog_printf("[dry] VS %08x NOT marked (it stays the game's; its draws are never dry-marked): %s", HTV_MARK_HASH, why);
                if (htl_bbport()) bbm_vs_note(sp, sw, 0, why); /* BBPort */
            }
            return r;
        }
        return f(device, ci, alloc, mod);
    }
    InterlockedIncrement(&g_n_enemy);
    nf = InterlockedIncrement(&g_fam_mods[fam]);
    first = nf == 1;
    if (htl_bbport() && bform) first = first_seen_f((uint32_t)mk.hash, 1); /* BBPort: the first motion form of a hash gets its log line too */
    if (!g_enemy_start) {
        r = f(device, ci, alloc, mod);
        if (r == VK_SUCCESS && *mod) em_add(device, *mod, fam, 0);
        if (first) htlog_printf("[enemy] %08x %s SKIPPED (enemy = 0 at the game start: the original is used)", HTE_FAM[fam].hash, HTE_FAM[fam].name);
        return r;
    }
    rc = HTE_REFUSED;
    if (g_dry_start && hte_dry_row(mk.hash)) { /* w010: the 9 dry rows: the DRY variant (a refusal of it falls back to w009's WET) */
        rc = hte_patch_ex(sp, sw, e->addr, HTE_VAR_DRY | tint_tbflag(), &pc, &pw, &inf, why, sizeof why);
        if (rc == HTE_PATCHED) inf.variant = HTE_VAR_DRY;
        else {
            if (InterlockedIncrement(&g_n_dry_fs_ref) == 1 || g_cfg.log_level >= 2)
                htlog_printf("[dry] %08x: the dry variant was refused (%s): w009's wet variant (no dry mark for this row)", HTE_FAM[fam].hash, why);
            hte_free(pc);
            pc = NULL;
        }
    }
    if(mk.hash==HT_GRASS_PS && !g_async){
        r=f(device,ci,alloc,mod);
        if(r==VK_SUCCESS && mod && *mod)em_add(device,*mod,fam,0);
        return r;
    }
    if (rc != HTE_PATCHED) rc = hte_patch_ex(sp, sw, e->addr, (mk.hash==HT_GRASS_PS?HTE_VAR_GRASS_V:HTE_VAR_WET) | tint_tbflag(), &pc, &pw, &inf, why, sizeof why); /* w011 */
    if (rc == HTE_PATCHED && (htl_bbport() ? is_bad_f((uint32_t)mk.hash, bform) : is_bad((uint32_t)mk.hash))) { /* BBPort: bbport = hash + form */
        rc = HTE_REFUSED;
        _snprintf_s(why, sizeof why, _TRUNCATE, "the driver refused this kind's patched code before");
    }
    if (rc == HTE_PATCHED) {
        uint32_t* keep = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, ci->codeSize);
        VkShaderModuleCreateInfo c2 = *ci;
        VkShaderModule pm = VK_NULL_HANDLE;
        if (!keep) {
            hte_free(pc);
            InterlockedIncrement(&g_n_erefused);
            InterlockedIncrement(&g_rc_enemy[3]); /* port_nvidia_fix F6 */
            InterlockedIncrement(&g_fam_ref[fam]);
            htlog_printf("[enemy] %08x: out of memory for the original copy: the original module is used", HTE_FAM[fam].hash);
            r = f(device, ci, alloc, mod);
            if (r == VK_SUCCESS && *mod) em_add(device, *mod, fam, 0);
            return r;
        }
        memcpy(keep, ci->pCode, ci->codeSize);
        if (g_async) { /* w006: the app's module stays the original; the patched code waits for the background copy */
            uint32_t* pk = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, pw * 4u);
            if (pk) {
                memcpy(pk, pc, pw * 4u);
                r = f(device, ci, alloc, &pm);
                if (r == VK_SUCCESS && pm && pm_add2(device, pm, keep, ci->codeSize, (uint32_t)mk.hash, pk, pw * 4u)) {
                    *mod = pm;
                    InterlockedIncrement(&g_n_epatched);
                    InterlockedIncrement(&g_fam_ok[fam]);
                    if (inf.kfill) InterlockedIncrement(&g_n_ekfill);
                    em_add_b(device, pm, fam, 1, inf.paint_set == 0 ? inf.paint_binding : -1, inf.colour_set == 0 ? inf.colour_binding : -1);
                    if (inf.variant == HTE_VAR_DRY) { em_set_dry(device, pm); InterlockedIncrement(&g_n_dry_fs); } /* w010 */
                    if (first || g_cfg.log_level >= 2)
                        htlog_printf("[enemy] %08x %s PATCHED for the background copy (mode %s%s%s%s%s, fs_in_attr%u position; %u -> %u words, thread %lu)",
                                     HTE_FAM[fam].hash, HTE_FAM[fam].name, inf.mode_d ? "D paint" : "P post", inf.mode_d ? (inf.kfill ? ", k fill" : ", NO k fill: ") : "",
                                     inf.mode_d && !inf.kfill ? inf.kwhy : "", inf.variant == HTE_VAR_DRY ? ", DRY pieces (HTEW-DM-1)" : "",
                                     inf.tint_tb ? ", Tint white (HTEW-TB-1)" : ", Tint by reason", (unsigned)HTE_FAM[fam].pos,
                                     inf.words_in, inf.words_out, GetCurrentThreadId());
                    hte_free(pc);
                    return r;
                }
                HeapFree(GetProcessHeap(), 0, pk);
                HeapFree(GetProcessHeap(), 0, keep);
                hte_free(pc);
                if (r == VK_SUCCESS && pm) { em_add(device, pm, fam, 0); *mod = pm; htlog_printf("[enemy] %08x: tracking table full: the original module is used", HTE_FAM[fam].hash); }
                return r;
            }
            HeapFree(GetProcessHeap(), 0, keep);
            hte_free(pc);
            r = f(device, ci, alloc, mod);
            if (r == VK_SUCCESS && *mod) em_add(device, *mod, fam, 0);
            return r;
        }
        c2.codeSize = pw * 4u;
        c2.pCode = pc;
        r = f(device, &c2, alloc, &pm);
        if (r == VK_SUCCESS && pm && pm_add(device, pm, keep, ci->codeSize, (uint32_t)mk.hash)) {
            *mod = pm;
            InterlockedIncrement(&g_n_epatched);
            InterlockedIncrement(&g_fam_ok[fam]);
            if (inf.kfill) InterlockedIncrement(&g_n_ekfill);
            em_add_b(device, pm, fam, 1, inf.paint_set == 0 ? inf.paint_binding : -1, inf.colour_set == 0 ? inf.colour_binding : -1);
            if (first || g_cfg.log_level >= 2)
                htlog_printf("[enemy] %08x %s PATCHED (mode %s%s%s%s, fs_in_attr%u position; %u -> %u words, thread %lu)", HTE_FAM[fam].hash,
                             HTE_FAM[fam].name, inf.mode_d ? "D paint" : "P post", inf.mode_d ? (inf.kfill ? ", k fill" : ", NO k fill: ") : "",
                             inf.mode_d && !inf.kfill ? inf.kwhy : "", inf.tint_tb ? ", Tint white (HTEW-TB-1)" : ", Tint by reason", (unsigned)HTE_FAM[fam].pos,
                             inf.words_in, inf.words_out, GetCurrentThreadId());
            hte_free(pc);
            return r;
        }
        if (r == VK_SUCCESS && pm) {
            PFN_vkDestroyShaderModule dsm = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e);
            if (dsm) dsm(device, pm, alloc);
            htlog_printf("[enemy] %08x: tracking table full: the original module is used", HTE_FAM[fam].hash);
        } else {
            InterlockedIncrement(&g_n_drv_refused);
            if (htl_bbport()) bad_add_f((uint32_t)mk.hash, bform); else /* BBPort: bbport = hash + form */
            bad_add((uint32_t)mk.hash);
            htlog_printf("[enemy] %08x: the driver refused the patched module (vkCreateShaderModule %d): the original is used, this kind is "
                         "not patched again", HTE_FAM[fam].hash, (int)r);
        }
        HeapFree(GetProcessHeap(), 0, keep);
        hte_free(pc);
        InterlockedIncrement(&g_n_erefused);
        InterlockedIncrement(&g_rc_enemy[3]); /* port_nvidia_fix F6 */
        InterlockedIncrement(&g_fam_ref[fam]);
        r = f(device, ci, alloc, mod);
        if (r == VK_SUCCESS && *mod) em_add(device, *mod, fam, 0);
        return r;
    }
    InterlockedIncrement(&g_n_erefused);
    InterlockedIncrement(&g_rc_enemy[ref_class(why)]); /* port_nvidia_fix F6 */
    if (InterlockedIncrement(&g_fam_ref[fam]) == 1 || g_cfg.log_level >= 2 || (htl_bbport() && bform && first_refused_f((uint32_t)mk.hash, 1))) /* BBPort: + the first refused motion form */
        htlog_printf("[enemy] %08x %s REFUSED (the original is used): %s", HTE_FAM[fam].hash, HTE_FAM[fam].name, why);
    hte_free(pc);
    r = f(device, ci, alloc, mod);
    if (r == VK_SUCCESS && *mod) em_add(device, *mod, fam, 0);
    return r;
}

static VkResult create_shader_module(int via, VkDevice device, const VkShaderModuleCreateInfo* ci, const VkAllocationCallbacks* alloc,
                                     VkShaderModule* mod)
{
    DevEnt* e;
    PFN_vkCreateShaderModule f = (PFN_vkCreateShaderModule)dev_real(device, F_CreateShaderModule, via, &e);
    VkResult r;
    int l1k = 0, l1v = 0;      /* HTL-1A: 0 nothing to note, 1 HTL_PASS, 2 HTL_USE, 3 HTL_SKIP */
    uint64_t l1h = 0, l1m = 0; /* HTL-1A */
    if (!f) { /* cannot happen for a valid device */
        st_error("vkCreateShaderModule: no real function for this device");
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    r = VK_ERROR_UNKNOWN;
    if (e && e->addr && ci && ci->sType == VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO && ci->pCode && ci->codeSize >= 20 &&
        !(ci->codeSize & 3u) && ci->codeSize <= SPV_MAX_BYTES && mod) {
        uint32_t* pc = NULL;
        size_t pw = 0;
        HtPatchInfo inf;
        char why[256];
        /* HTL-1 (Lantern): the patchers read sp / sw = the normalised copy of an identified module, else the app's own code; every
         * "original" (the app's module, the kept code, every fallback) stays ci */
        uint32_t* lan = NULL;
        size_t lw = 0;
        uint64_t lh = 0;
        int lvia = 0, lrc = htl_mode() ? htl_prepare2(ci->pCode, ci->codeSize, &lan, &lw, &lh, &lvia, &l1m) : HTL_PASS; /* HTL-1A: + M1's answer */
        /* BBPort mode only: bform 1 = the object-motion form of a pixel shader: the patchers read bm / bmw = its N4-only copy
         * (htwet_bbpm.inc); 2 = an Output at Location 7 in another shape: untouched, as HTL_SKIP; 0 = everything else (and always 0
         * outside bbport mode: sp / sw / rc below then have their old values and evaluation order) */
        uint32_t* bm = NULL;
        size_t bmw = 0;
        const int bform = htl_bbport() ? bbm_prestep(ci->pCode, ci->codeSize / 4u, &bm, &bmw) : 0;
        const uint32_t* sp = bform == 1 ? bm : lrc == HTL_USE ? lan : ci->pCode;
        const size_t sw = bform == 1 ? bmw : lrc == HTL_USE ? lw : ci->codeSize / 4u;
        int rc;
        memset(&inf, 0, sizeof inf);
        why[0] = 0;
        l1k = lrc == HTL_USE ? 2 : lrc == HTL_SKIP ? 3 : 1; /* HTL-1A */
        l1h = lh;
        l1v = lvia;
        rc = lrc == HTL_SKIP || bform == 2 ? HTP_NOT_FLOOR : htp_patch_ex(sp, sw, e->addr, g_ib_tmpl, &pc, &pw, &inf, why, sizeof why); /* w008: WET-16 (ib only names the run) */
        if (lrc == HTL_SKIP || bform == 2) { /* BBPort: + bform == 2 */
            r = f(device, ci, alloc, mod); /* HTL-1: a target Lantern changed after its cache (POM / effects), or no cache table: untouched */
        } else if (rc == HTP_NOT_FLOOR) {
            r = create_enemy_module(via, device, ci, alloc, mod, e, sp, sw, bform == 1); /* w004b: the enemy families, else the app's create info as it is */
        } else {
            const uint32_t h = (uint32_t)inf.hash;
            const int first = htl_bbport() ? first_seen_f(h, bform == 1) : first_seen(h); /* BBPort: bbport = per hash and form */
            InterlockedIncrement(&g_n_floor);
            if (rc == HTP_PATCHED && (htl_bbport() ? is_bad_f(h, bform == 1) : is_bad(h))) { /* BBPort: bbport = hash + form */
                rc = HTP_REFUSED;
                _snprintf_s(why, sizeof why, _TRUNCATE, "the driver refused this kind's patched code before");
            }
            if (rc == HTP_PATCHED) {
                uint32_t* keep = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, ci->codeSize);
                if (g_htp_wb) htwb_count_text(); /* r3 */
                VkShaderModuleCreateInfo c2 = *ci;
                VkShaderModule pm = VK_NULL_HANDLE;
                if (!keep) {
                    r = f(device, ci, alloc, mod);
                    InterlockedIncrement(&g_n_refused);
                    InterlockedIncrement(&g_rc_floor[3]); /* port_nvidia_fix F6 */
                    htlog_printf("[patch] %08x: out of memory for the original copy: the original module is used", h);
                } else if (g_async) { /* w006: the app's module stays the original; the patched code waits for the background copy */
                    uint32_t* pk = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, pw * 4u);
                    memcpy(keep, ci->pCode, ci->codeSize);
                    r = f(device, ci, alloc, &pm);
                    if (pk) memcpy(pk, pc, pw * 4u);
                    if (r == VK_SUCCESS && pm && pk && pm_add2(device, pm, keep, ci->codeSize, h, pk, pw * 4u)) {
                        *mod = pm;
                        InterlockedIncrement(&g_n_patched);
                        if (first || g_cfg.log_level >= 2)
                            htlog_printf("[patch] %08x PATCHED for the background copy (fs_in_attr%u position, vertex normal %s, G-buffer normal %s; %u -> %u words, "
                                         "thread %lu; %s)", h, inf.pos_loc, inf.has_vn ? "yes" : "none", inf.has_fc0 ? "yes" : "none", inf.words_in,
                                         inf.words_out, GetCurrentThreadId(), "WET-16");
                    } else {
                        if (pk) HeapFree(GetProcessHeap(), 0, pk);
                        HeapFree(GetProcessHeap(), 0, keep);
                        if (r == VK_SUCCESS && pm) { *mod = pm; htlog_printf("[patch] %08x: tracking table full: the original module is used", h); }
                    }
                } else {
                    memcpy(keep, ci->pCode, ci->codeSize);
                    c2.codeSize = pw * 4u;
                    c2.pCode = pc;
                    r = f(device, &c2, alloc, &pm);
                    if (r == VK_SUCCESS && pm && pm_add(device, pm, keep, ci->codeSize, h)) {
                        *mod = pm;
                        InterlockedIncrement(&g_n_patched);
                        if (first || g_cfg.log_level >= 2)
                            htlog_printf("[patch] %08x PATCHED (fs_in_attr%u position, vertex normal %s, G-buffer normal %s; %u -> %u words, "
                                         "thread %lu; %s)", h, inf.pos_loc, inf.has_vn ? "yes" : "none", inf.has_fc0 ? "yes" : "none", inf.words_in,
                                         inf.words_out, GetCurrentThreadId(), "WET-16");
                    } else {
                        if (r == VK_SUCCESS && pm) { /* tracking table full: no fallback possible, use the original */
                            PFN_vkDestroyShaderModule dsm = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e);
                            if (dsm) dsm(device, pm, alloc);
                            htlog_printf("[patch] %08x: tracking table full: the original module is used", h);
                        } else {
                            InterlockedIncrement(&g_n_drv_refused);
                            InterlockedIncrement(&g_rc_floor[3]); /* port_nvidia_fix F6 */
                            if (htl_bbport()) bad_add_f(h, bform == 1); else /* BBPort: bbport = hash + form */
                            bad_add(h);
                            htlog_printf("[patch] %08x: the driver refused the patched module (vkCreateShaderModule %d): the original is used, "
                                         "this kind is not patched again", h, (int)r);
                        }
                        HeapFree(GetProcessHeap(), 0, keep);
                        r = f(device, ci, alloc, mod);
                    }
                }
            } else {
                InterlockedIncrement(&g_n_refused);
                InterlockedIncrement(&g_rc_floor[ref_class(why)]); /* port_nvidia_fix F6 */
                if ((htl_bbport() ? first_refused_f(h, bform == 1) : first_refused(h)) || g_cfg.log_level >= 2) htlog_printf("[patch] %08x REFUSED (the original is used): %s", h, why); /* BBPort: bbport = per hash and form */
                r = f(device, ci, alloc, mod);
            }
        }
        if (bform == 1) bbm_count_ps(device, ci, r, mod); /* BBPort (bform is 0 outside bbport mode) */
        hbp_free(bm);                                    /* BBPort (NULL outside bbport mode) */
        htp_free(pc);
        htl_free(lan); /* HTL-1 */
    } else {
        r = f(device, ci, alloc, mod);
    }
    if(r==VK_SUCCESS && mod && *mod && ci && ci->pCode && e && e->addr){
        SpvMarker marker;
        uint64_t hash=l1h?l1h:l1m;
        if(spv_marker(ci->pCode,ci->codeSize,&marker)==SPV_MARKER)hash=marker.hash;
        if(hash)grass_note(device,*mod,ci->pCode,ci->codeSize,hash);
    }
    if (htl_bbport() && r == VK_SUCCESS && mod && *mod && ci && ci->pCode && ci->codeSize >= 20 && !(ci->codeSize & 3u) &&
        ci->codeSize <= SPV_MAX_BYTES && hbp_vs_psb(ci->pCode, ci->codeSize / 4u))
        bbm_psb_add(device, *mod); /* BBPort: a vertex module in PhysicalStorageBuffer64 form (session-bound GPU addresses inside) */
    if (htl_mode()) l1a_note(via, device, e, ci, r, (r == VK_SUCCESS && mod) ? *mod : VK_NULL_HANDLE, l1k, l1v, l1h, l1m); /* HTL-1A */
    st_module_created((uint64_t)(uintptr_t)device, (r == VK_SUCCESS && mod) ? *mod : VK_NULL_HANDLE, ci, r, e && GetCurrentThreadId() == e->tid);
    return r;
}

static void destroy_shader_module(int via, VkDevice device, VkShaderModule mod, const VkAllocationCallbacks* alloc)
{
    DevEnt* e;
    PFN_vkDestroyShaderModule f = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e);
    st_module_destroyed((uint64_t)(uintptr_t)device, mod); /* before the handle can be reused */
    if (htl_mode()) l1a_destroyed(via, device, mod); /* HTL-1A: its twin (sync) and its record go with it */
    pm_remove(device, mod, 0);
    em_remove(device, mod, 0);
    grass_forget(device,mod);
    vm_remove(device, mod, 0); /* w010 */
    if (htl_bbport()) bbm_psb_forget(device, mod); /* BBPort */
    /* w006 0.8.1 (async on): a queued / running background copy still uses this module (a stage it does not replace): the real
     * destroy waits for the last such job (the handle stays taken until then, so it cannot come back for another module) */
    if (f && as_on() && as_module_destroy(device, mod, alloc, f)) return;
    if (f) f(device, mod, alloc);
    else if (device) st_error("vkDestroyShaderModule: no real function found: not forwarded");
}

/* w004a: pipeline creation time (QueryPerformanceCounter ticks), for the status line */
static volatile LONG64 g_pt_n[5], g_pt_sum[5], g_pt_max[5];
/* w004b: kind 0 others, 1 with a patched floor, 2 with a patched enemy FS, 3 with an original (refused / skipped) enemy FS;
 * w004c: 4 = the H1 pair of one pipeline (the original + the magenta one in the debug DLL; the extra time only) */
static void pipe_time_add(int kind, LONG64 ticks)
{
    LONG64 m;
    const int i = kind >= 0 && kind < 5 ? kind : 0;
    InterlockedIncrement64(&g_pt_n[i]);
    InterlockedAdd64(&g_pt_sum[i], ticks);
    do { m = g_pt_max[i]; } while (ticks > m && InterlockedCompareExchange64(&g_pt_max[i], ticks, m) != m);
}
static void pipe_time_text(char* o, int n)
{
    LARGE_INTEGER f;
    double k;
    QueryPerformanceFrequency(&f);
    k = 1000.0 / (double)f.QuadPart;
    _snprintf_s(o, (size_t)n, _TRUNCATE, "pipeline create ms: with a patched floor %lld (mean %.1f, max %.1f), with a patched enemy %lld (mean %.1f, "
                "max %.1f), with an original enemy %lld (mean %.1f, max %.1f), others %lld (mean %.1f, max %.1f), H1 pairs (extra) %lld (mean %.1f, max %.1f)",
                g_pt_n[1], g_pt_n[1] ? (double)g_pt_sum[1] * k / (double)g_pt_n[1] : 0.0, (double)g_pt_max[1] * k,
                g_pt_n[2], g_pt_n[2] ? (double)g_pt_sum[2] * k / (double)g_pt_n[2] : 0.0, (double)g_pt_max[2] * k,
                g_pt_n[3], g_pt_n[3] ? (double)g_pt_sum[3] * k / (double)g_pt_n[3] : 0.0, (double)g_pt_max[3] * k, g_pt_n[0],
                g_pt_n[0] ? (double)g_pt_sum[0] * k / (double)g_pt_n[0] : 0.0, (double)g_pt_max[0] * k, g_pt_n[4],
                g_pt_n[4] ? (double)g_pt_sum[4] * k / (double)g_pt_n[4] : 0.0, (double)g_pt_max[4] * k);
}

/* w006 C1: one pipeline the DLL creates: with the DLL's cache (when there is one, else the given cache) and the whole-pipeline creation
 * feedback (stage count 0) unless the create info already has one; *fb_out = the feedback flags (0 none) */
int ht_disk_pipe(VkDevice dev, PFN_vkCreateGraphicsPipelines create, const VkGraphicsPipelineCreateInfo* ci, VkPipeline* out, VkResult* r)
{
    DevEnt* e;
    int handled;
    AcquireSRWLockShared(&g_disk_lifetime);
    e=dev_find(dev);
    handled=e && e->disk && disk_pipe(e->disk,create,ci,out,r);
    ReleaseSRWLockShared(&g_disk_lifetime);
    return handled;
}

static VkResult create_with_pc(PFN_vkCreateGraphicsPipelines f, VkDevice device, VkPipelineCache cache, const VkGraphicsPipelineCreateInfo* ci,
                               VkPipeline* out, int kind, uint32_t* fb_out, const VkAllocationCallbacks* alloc)
{
    VkPipelineCache pc = pc_cache(device);
    VkGraphicsPipelineCreateInfo gi = *ci;
    VkPipelineCreationFeedback fb;
    VkPipelineCreationFeedbackCreateInfo fbi;
    const VkBaseInStructure* x;
    LARGE_INTEGER q0, q1, qf;
    VkResult r;
    int guard, has = 0;
    memset(&fb, 0, sizeof fb);
    if (fb_out) *fb_out = 0;
    if (htl_bbport() && bbm_psb_stage(device, ci)) { /* BBPort: a session-bound vertex shader - neither pipelines.bin nor a binary-v1 file */
        if (kind != PCK_ORIG) bbm_nodisk_note(0);
        return f(device, cache, 1, ci, alloc, out);
    }
    if (!alloc && kind != PCK_ORIG && ht_disk_pipe(device,f,ci,out,&r)) return r;
    if (!pc) return f(device, cache, 1, ci, alloc, out);
    for (x = (const VkBaseInStructure*)ci->pNext, guard = 0; x && guard < 32; x = x->pNext, guard++)
        if ((int)x->sType == (int)VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO) has = 1;
    if (!has && pc_feedback_ok(device)) {
        memset(&fbi, 0, sizeof fbi);
        fbi.sType = VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO;
        fbi.pNext = ci->pNext;
        fbi.pPipelineCreationFeedback = &fb;
        gi.pNext = &fbi;
    }
    QueryPerformanceCounter(&q0);
    r = f(device, pc, 1, &gi, alloc, out);
    QueryPerformanceCounter(&q1);
    QueryPerformanceFrequency(&qf);
    if (r == VK_SUCCESS) pc_note(kind, fb.flags, (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart);
    if (fb_out) *fb_out = fb.flags;
    return r;
}

/* w004c: the H1 pairs of the pipelines just made. For each pipeline whose fragment stage is a PATCHED D-family module: the
 * ORIGINAL pipeline = the app's create info with the fragment module made fresh from the kept original code (alive while the
 * pipeline is made, destroyed right after: a pipeline does not need its modules), the app's pipeline cache, no allocator; the
 * debug DLL also makes the MAGENTA one (hte_patch_ex HTE_VAR_MAGENTA of the same original code). Anything that fails ->
 * the pipeline is registered UNPAIRED with the reason (the D cylinder then stays while it lives). */
static void make_pairs(int via, DevEnt* e, VkDevice device, VkPipelineCache cache, uint32_t count, const VkGraphicsPipelineCreateInfo* cis,
                       const VkPipeline* pipes, PFN_vkCreateGraphicsPipelines f, VkResult r)
{
    uint32_t i, k;
    DevEnt* e2;
    PFN_vkCreateShaderModule csm = (PFN_vkCreateShaderModule)dev_real(device, F_CreateShaderModule, via, &e2);
    PFN_vkDestroyShaderModule dsm = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e2);
    PFN_vkDestroyPipeline dp = (PFN_vkDestroyPipeline)dev_real(device, F_DestroyPipeline, via, &e2);
    LARGE_INTEGER qf;
    QueryPerformanceFrequency(&qf);
    if (!e || !cis || !pipes) return;
    for (i = 0; i < count; i++) {
        int fam = -1, gloss = -1, colour = -1, patched = 0, push = 0, fs = -1;
        uint32_t nb = 0;
        char why[200];
        VkPipeline po = VK_NULL_HANDLE, pg = VK_NULL_HANDLE;
        double mso = 0.0, msg = 0.0;
        LONG64 extra = 0;
        if (!pipes[i] || !cis[i].pStages || cis[i].stageCount > 8) continue;
        for (k = 0; k < cis[i].stageCount; k++)
            if (cis[i].pStages[k].stage == VK_SHADER_STAGE_FRAGMENT_BIT) {
                const int f2 = em_find(device, cis[i].pStages[k].module, &patched);
                if (f2 >= 0 && patched && HTE_FAM[f2].paint >= 0) {
                    fam = f2;
                    fs = (int)k;
                    (void)em_bindings(device, cis[i].pStages[k].module, &gloss, &colour);
                }
            }
        if (fam < 0) continue;
        why[0] = 0;
        if (!h1_build()) _snprintf_s(why, sizeof why, _TRUNCATE, "h1 = 0 at the game start (no pairs this run)");
        else if (r != VK_SUCCESS) _snprintf_s(why, sizeof why, _TRUNCATE, "the app's vkCreateGraphicsPipelines returned %d", (int)r);
        else if (gloss < 0) _snprintf_s(why, sizeof why, _TRUNCATE, "the paint gloss image has no binding in set 0");
        else if (!h1_layout_facts(cis[i].layout, &push, &nb)) _snprintf_s(why, sizeof why, _TRUNCATE, "its pipeline layout (or a set layout) was not seen");
        else if (!push) _snprintf_s(why, sizeof why, _TRUNCATE, "its layout has no push descriptors (descriptor sets: no H1 judge for it)");
        else if (nb >= 32) _snprintf_s(why, sizeof why, _TRUNCATE, "%u bindings (32 or more)", nb);
        else if (!csm || !dsm || !dp) _snprintf_s(why, sizeof why, _TRUNCATE, "no real vkCreateShaderModule / vkDestroyShaderModule / vkDestroyPipeline");
        if (!why[0]) {
            size_t bytes = 0;
            uint32_t h = 0;
            uint32_t* code = pm_original(device, cis[i].pStages[fs].module, &bytes, &h);
            if (!code) _snprintf_s(why, sizeof why, _TRUNCATE, "the original code is not kept");
            else {
                VkShaderModuleCreateInfo mi;
                VkShaderModule om = VK_NULL_HANDLE;
                VkResult rm;
                memset(&mi, 0, sizeof mi);
                mi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
                mi.codeSize = bytes;
                mi.pCode = code;
                rm = csm(device, &mi, NULL, &om);
                if (rm != VK_SUCCESS || !om) _snprintf_s(why, sizeof why, _TRUNCATE, "the original module was refused (%d)", (int)rm);
                else {
                    VkGraphicsPipelineCreateInfo gi = cis[i];
                    VkPipelineShaderStageCreateInfo st[8];
                    LARGE_INTEGER q0, q1;
                    VkResult rp;
                    memcpy(st, cis[i].pStages, cis[i].stageCount * sizeof st[0]);
                    st[fs].module = om;
                    gi.pStages = st;
                    if (gi.flags & VK_PIPELINE_CREATE_DERIVATIVE_BIT) { /* one pipeline per call: no index into the app's batch */
                        gi.flags &= ~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_DERIVATIVE_BIT;
                        gi.basePipelineHandle = VK_NULL_HANDLE;
                        gi.basePipelineIndex = -1;
                    }
                    QueryPerformanceCounter(&q0);
                    rp = create_with_pc(f, device, cache, &gi, &po, PCK_ORIG, NULL, NULL); /* w006: the DLL's cache (C1) */
                    QueryPerformanceCounter(&q1);
                    extra += q1.QuadPart - q0.QuadPart;
                    mso = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
                    if (rp != VK_SUCCESS || !po) {
                        po = VK_NULL_HANDLE;
                        _snprintf_s(why, sizeof why, _TRUNCATE, "the driver refused the original pipeline (%d)", (int)rp);
                    }
                    dsm(device, om, NULL);
#ifdef HTWET_H1_DEBUG
                    if (po) { /* the magenta one (debug): the same create info with the magenta module */
                        uint32_t* mc = NULL;
                        size_t mw = 0;
                        HtEPatchInfo inf;
                        char mwhy[200];
                        const int rc = bbm_hte_patch(code, bytes / 4u, e->addr, HTE_VAR_MAGENTA, &mc, &mw, &inf, mwhy, sizeof mwhy); /* BBPort: = hte_patch_ex outside bbport mode */
                        if (rc == HTE_PATCHED) {
                            VkShaderModule mm = VK_NULL_HANDLE;
                            mi.codeSize = mw * 4u;
                            mi.pCode = mc;
                            if (csm(device, &mi, NULL, &mm) == VK_SUCCESS && mm) {
                                st[fs].module = mm;
                                QueryPerformanceCounter(&q0);
                                rp = create_with_pc(f, device, cache, &gi, &pg, PCK_MAG, NULL, NULL);
                                QueryPerformanceCounter(&q1);
                                extra += q1.QuadPart - q0.QuadPart;
                                msg = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
                                if (rp != VK_SUCCESS || !pg) {
                                    pg = VK_NULL_HANDLE;
                                    htlog_printf("[h1] pair %08x: the driver refused the magenta pipeline (%d): the original is bound in Tint too",
                                                 HTE_FAM[fam].hash, (int)rp);
                                }
                                dsm(device, mm, NULL);
                            } else {
                                htlog_printf("[h1] pair %08x: the magenta module was refused: the original is bound in Tint too", HTE_FAM[fam].hash);
                            }
                        } else {
                            htlog_printf("[h1] pair %08x: the magenta variant was refused (%s): the original is bound in Tint too", HTE_FAM[fam].hash, mwhy);
                        }
                        hte_free(mc);
                    }
#endif
                }
                HeapFree(GetProcessHeap(), 0, code);
            }
        }
        if (!h1_pair_add((uint64_t)(uintptr_t)device, pipes[i], cis[i].layout, fam, gloss, colour, po, pg, why, mso, msg)) {
            if (po && dp) dp(device, po, NULL);
            if (pg && dp) dp(device, pg, NULL);
        }
        if (extra) pipe_time_add(4, extra);
    }
}

/* w006: the stage of ci whose module has a patched variant (async: the app's original module), -1 none */
static int async_stage(VkDevice device, const VkGraphicsPipelineCreateInfo* ci)
{
    uint32_t k;
    if (!ci->pStages || ci->stageCount > 8) return -1;
    for (k = 0; k < ci->stageCount; k++)
        if (ci->pStages[k].stage == VK_SHADER_STAGE_FRAGMENT_BIT && pm_is(device, ci->pStages[k].module)) return (int)k;
    return -1;
}

/* w006 background compile: the app's pipelines are made from its own (original) modules at once - with the DLL's cache and feedback
 * when count is 1 - then each one with a patched variant gets its H1 pair (D families: the original is the app's pipeline) and its
 * patched copy (queued, or made here when the original was a cache hit). */
static VkResult async_create(int via, DevEnt* e, VkDevice device, VkPipelineCache cache, uint32_t count, const VkGraphicsPipelineCreateInfo* cis,
                             const VkAllocationCallbacks* alloc, VkPipeline* pipes, PFN_vkCreateGraphicsPipelines f)
{
    uint32_t i, fbA = 0;
    double msA = 0.0;
    VkResult r;
    DevEnt* e2;
    HtAsFns fns;
    (void)e;
    fns.csm = (PFN_vkCreateShaderModule)dev_real(device, F_CreateShaderModule, via, &e2);
    fns.dsm = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e2);
    fns.cgp = f;
    fns.dp = (PFN_vkDestroyPipeline)dev_real(device, F_DestroyPipeline, via, &e2);
    if (count == 1) {
        LARGE_INTEGER q0, q1, qf;
        QueryPerformanceCounter(&q0);
        r = create_with_pc(f, device, cache, &cis[0], &pipes[0], PCK_ORIG, &fbA, alloc);
        QueryPerformanceCounter(&q1);
        QueryPerformanceFrequency(&qf);
        msA = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
    } else {
        VkPipelineCache pc = htl_bbport() && bbm_psb_any(device, count, cis) ? VK_NULL_HANDLE : pc_cache(device); /* BBPort: as create_with_pc */
        r = f(device, pc ? pc : cache, count, cis, alloc, pipes);
        if (pc && r == VK_SUCCESS) for (i = 0; i < count; i++) pc_note(PCK_ORIG, 0, 0.0);
    }
    for (i = 0; i < count; i++) {
        const int fs = async_stage(device, &cis[i]);
        HtAsJobIn in;
        size_t pbytes = 0;
        uint32_t hash = 0, *pcode;
        uint32_t* mcode = NULL;
        size_t mwords = 0;
        int fam, gloss = -1, colour = -1, now, tracked;
        char why[220];
        if (fs < 0 || !pipes[i]) continue;
        if (!fns.csm || !fns.dsm || !fns.dp) continue;
        fam = em_bindings(device, cis[i].pStages[fs].module, &gloss, &colour);
        pcode = pm_patched(device, cis[i].pStages[fs].module, &pbytes, &hash);
        if (!pcode) continue;
        if (fam >= 0 && HTE_FAM[fam].paint >= 0) { /* H1: the D families' pair (orig = the app's pipeline, magenta made later) */
            int push = 0;
            uint32_t nb = 0;
            why[0] = 0;
            if (!h1_build()) _snprintf_s(why, sizeof why, _TRUNCATE, "h1 = 0 at the game start (no pairs this run)");
            else if (gloss < 0) _snprintf_s(why, sizeof why, _TRUNCATE, "the paint gloss image has no binding in set 0");
            else if (!h1_layout_facts(cis[i].layout, &push, &nb)) _snprintf_s(why, sizeof why, _TRUNCATE, "its pipeline layout (or a set layout) was not seen");
            else if (!push) _snprintf_s(why, sizeof why, _TRUNCATE, "its layout has no push descriptors (descriptor sets: no H1 judge for it)");
            else if (nb >= 32) _snprintf_s(why, sizeof why, _TRUNCATE, "%u bindings (32 or more)", nb);
            (void)h1_pair_add_ex((uint64_t)(uintptr_t)device, pipes[i], cis[i].layout, fam, gloss, colour, why[0] ? VK_NULL_HANDLE : pipes[i],
                                 VK_NULL_HANDLE, why, 0.0, 0.0, 1);
#ifdef HTWET_H1_DEBUG
            if (!why[0]) {
                size_t ob = 0;
                uint32_t oh = 0;
                uint32_t* oc = pm_original(device, cis[i].pStages[fs].module, &ob, &oh);
                if (oc) {
                    HtEPatchInfo inf;
                    char mwhy[200];
                    if (bbm_hte_patch(oc, ob / 4u, e->addr, HTE_VAR_MAGENTA, &mcode, &mwords, &inf, mwhy, sizeof mwhy) != HTE_PATCHED) { /* BBPort: = hte_patch_ex outside bbport mode */
                        hte_free(mcode);
                        mcode = NULL;
                        htlog_printf("[h1] pair %08x: the magenta variant was refused (%s): the original is bound in Tint too", HTE_FAM[fam].hash, mwhy);
                    }
                    HeapFree(GetProcessHeap(), 0, oc);
                }
            }
#endif
        }
        memset(&in, 0, sizeof in);
        in.dev = device;
        in.app = pipes[i];
        in.ci = &cis[i];
        in.fs = fs;
        in.code = pcode;
        in.bytes = pbytes;
        in.mcode = mcode;
        in.mbytes = mwords * 4u;
        in.kind = fam >= 0 ? PCK_ENEMY : PCK_FLOOR;
        in.fam = fam;
        in.hash = hash;
        in.vs = -1;
        if(hash==HT_GRASS_PS){
            in.vcode=grass_pair(device,&cis[i],&in.vs,&in.vbytes,&in.grass_hash);
            if(!in.vcode){
                htlog_printf("[B2] pipeline %p VS %016llx original: %s",(void*)(uintptr_t)pipes[i],
                    (unsigned long long)in.grass_hash,grass_vertex_hash(in.grass_hash)?"B2 vertex output unavailable":"unmatched vertex stage");
                HeapFree(GetProcessHeap(),0,pcode);continue;
            }
        }else
        {   /* w010: the allow-list - a copy P whose FS is a dry row's DRY variant gets the marked VS (when its VS is a marked 3deaa573) */
            in.vcode = NULL;
            in.vbytes = 0;
            if (fam >= 0 && em_dry(device, cis[i].pStages[fs].module)) {
                uint32_t k2;
                for (k2 = 0; k2 < cis[i].stageCount && k2 < 8u; k2++)
                    if (cis[i].pStages[k2].stage == VK_SHADER_STAGE_VERTEX_BIT) {
                        size_t vb = 0;
                        uint32_t* vc = vm_code(device, cis[i].pStages[k2].module, &vb);
                        if (vc) { in.vs = (int)k2; in.vcode = vc; in.vbytes = vb; }
                        break;
                    }
                if (in.vcode) InterlockedIncrement(&g_n_vs_pipes);
                else InterlockedIncrement(&g_n_vs_nomark);
            }
        }
        if (htl_bbport()) { /* BBPort: the form of this copy (for a driver refusal) and whether its vertex shader is session-bound */
            in.form = hbp_ps_loc7(pcode, pbytes / 4u);
            in.nodisk = bbm_psb_stage(device, &cis[i]);
            if (in.nodisk) bbm_nodisk_note(hash);
        }
        /* the rule (decided from the feedback): the original was a hit of the DLL's cache and fast -> the patched copy was saved with it:
         * made here at once (no dry frames). A copy made at once that takes > 20 ms counts as a wrong guess; 3 of them end the rule. */
        /* + no job of this shader may still be running in this run (then the original's hit came from this run, not from the file) */
        /* BBPort: never in bbport mode either - with the cache on, a hit of HT's pipelines.bin would send the restore (or, when the
         * .bin files are missing, a compile) to bbport's own pipeline build threads; there every copy stays on HT's background threads */
        now = !htl_bbport() && count == 1 && g_synchit && (fbA & VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT) &&
              (fbA & VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT) && msA < 10.0 && as_hash_state(hash) != 1;
        {
            LARGE_INTEGER q0, q1, qf;
            QueryPerformanceCounter(&q0);
            /* Only an empty cache before the first watched draw may delay early creation.
             * After the first draw, newly discovered pipelines follow the existing async policy. */
            /* BBPort: never in bbport mode - bbport calls vkCreateGraphicsPipelines from up to 16 preload threads; there the first batch
             * stays on HT's background threads (the shape used with the cache off) */
            int preparing = e && !htl_bbport() && disk_first_batch(e->disk) && as_before_first_draw();
            tracked = as_submit(&in, preparing || now, &fns, why, (int)sizeof why);
            QueryPerformanceCounter(&q1);
            QueryPerformanceFrequency(&qf);
            if (tracked && now && !preparing && (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart > 20.0) {
                const LONG k = InterlockedIncrement(&g_synchit_strikes);
                htlog_printf("[async] %08x: made at once (the original was a cache hit) but took %.1f ms: wrong guess %ld of 3", hash,
                             (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart, k);
                if (k >= 3 && InterlockedExchange(&g_synchit, 0)) htlog_printf("[async] the 'at once on a cache hit' rule is OFF for this run");
            }
        }
        if(!tracked && hash==HT_GRASS_PS)htlog_printf("[B2] pipeline %p VS %016llx original: %s",
            (void*)(uintptr_t)pipes[i],(unsigned long long)in.grass_hash,why[0]?why:"copy unavailable");
        if (!tracked) htlog_printf("[async] %08x: no patched copy (%s): the original stays", hash, why[0] ? why : "-");
        else if (why[0] && g_cfg.log_level >= 1) htlog_printf("[async] %08x: %s", hash, why);
        HeapFree(GetProcessHeap(), 0, pcode);
        if (in.vcode) HeapFree(GetProcessHeap(), 0, (void*)in.vcode); /* w010: the job took its own copy */
        hte_free(mcode);
    }
    return r;
}

/* HTL-1A: w012L's create_graphics_pipelines; cis may carry twin modules (Lantern mode), app_cis = the app's own create infos (stats) */
static VkResult create_graphics_pipelines_core(int via, VkDevice device, VkPipelineCache cache, uint32_t count, const VkGraphicsPipelineCreateInfo* cis,
                                               const VkAllocationCallbacks* alloc, VkPipeline* pipes, const VkGraphicsPipelineCreateInfo* app_cis)
{
    DevEnt* e;
    LONG64 pipe_us = 0;
    PFN_vkCreateGraphicsPipelines f = (PFN_vkCreateGraphicsPipelines)dev_real(device, F_CreateGraphicsPipelines, via, &e);
    VkResult r;
    if (!f) {
        uint32_t i;
        st_error("vkCreateGraphicsPipelines: no real function for this device");
        for (i = 0; pipes && i < count; i++) pipes[i] = VK_NULL_HANDLE;
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    {
        LARGE_INTEGER q0, q1;
        int ours = 0;
        uint32_t i0;
        for (i0 = 0; e && e->addr && cis && pipes && i0 < count && !ours; i0++) ours = async_stage(device, &cis[i0]) >= 0;
        QueryPerformanceCounter(&q0);
        if (ours && g_async) r = async_create(via, e, device, cache, count, cis, alloc, pipes, f); /* w006 background compile */
        else if (ours && pc_cache(device)) { /* w006 C1 with async_compile = 0: the app's call with a patched module -> the DLL's cache */
            if (count == 1) {
                int fam = -1;
                uint32_t k0;
                for (k0 = 0; cis[0].pStages && k0 < cis[0].stageCount && k0 < 8; k0++)
                    if (cis[0].pStages[k0].stage == VK_SHADER_STAGE_FRAGMENT_BIT) fam = em_find(device, cis[0].pStages[k0].module, NULL);
                r = create_with_pc(f, device, cache, &cis[0], &pipes[0], fam >= 0 ? PCK_ENEMY : PCK_FLOOR, NULL, alloc);
            } else {
                if (htl_bbport() && bbm_psb_any(device, count, cis)) r = f(device, cache, count, cis, alloc, pipes); /* BBPort: as create_with_pc */
                else {
                r = f(device, pc_cache(device), count, cis, alloc, pipes);
                if (r == VK_SUCCESS) for (i0 = 0; i0 < count; i0++) pc_note(PCK_FLOOR, 0, 0.0);
                }
            }
        } else r = f(device, cache, count, cis, alloc, pipes);
        QueryPerformanceCounter(&q1);
        pipe_us = (LONG64)(q1.QuadPart - q0.QuadPart);
    }
    if (e && cis && pipes) { /* w004b: the enemy pipelines (H1 b: creation time only) and the time category */
        uint32_t i, k;
        int kind = 0;
        for (i = 0; i < count; i++)
            for (k = 0; cis[i].pStages && k < cis[i].stageCount && k < 8; k++) {
                int patched = 0, fam;
                if (cis[i].pStages[k].stage != VK_SHADER_STAGE_FRAGMENT_BIT) continue;
                fam = em_find(device, cis[i].pStages[k].module, &patched);
                if (fam < 0) continue;
                if (pipes[i] != VK_NULL_HANDLE) {
                    if (patched) InterlockedIncrement(&g_n_epipe); else InterlockedIncrement(&g_n_epipe_orig);
                    h1_enemy_pipeline(fam, patched, cis[i].layout);
                }
                if (kind < 2) kind = patched ? 2 : 3;
            }
        if (!e->addr) pipe_time_add(kind, pipe_us);
        else {
            int floor_any = 0;
            for (i = 0; i < count; i++)
                for (k = 0; cis[i].pStages && k < cis[i].stageCount && k < 8; k++)
                    if (pm_is(device, cis[i].pStages[k].module) && em_find(device, cis[i].pStages[k].module, NULL) < 0) { floor_any = 1; break; }
            pipe_time_add(floor_any ? 1 : kind, pipe_us);
        }
    }
    if (e && e->addr && cis && pipes) {
        uint32_t i, k;
        int any = 0;
        for (i = 0; i < count; i++)
            for (k = 0; cis[i].pStages && k < cis[i].stageCount && k < 8; k++)
                if (pm_is(device, cis[i].pStages[k].module) && em_find(device, cis[i].pStages[k].module, NULL) < 0) {
                    any = 1; InterlockedIncrement(&g_n_pipe_patched); break; }
        any = 0;
        for (i = 0; i < count; i++)
            for (k = 0; cis[i].pStages && k < cis[i].stageCount && k < 8; k++)
                if (pm_is(device, cis[i].pStages[k].module)) { any = 1; break; } /* the fallback below: a patched floor OR enemy module */
        if (any && r < 0 && !g_async) { /* w006: with async_compile the app's modules are the originals already */
            /* the driver failed while a patched module is in use: each failed pipeline again with the original code */
            PFN_vkCreateShaderModule csm = (PFN_vkCreateShaderModule)dev_real(device, F_CreateShaderModule, via, &e);
            PFN_vkDestroyShaderModule dsm = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e);
            VkResult all = VK_SUCCESS;
            for (i = 0; i < count; i++) {
                VkGraphicsPipelineCreateInfo gi;
                VkPipelineShaderStageCreateInfo st[8];
                VkShaderModule tmp[8];
                uint32_t ns, hs = 0;
                int patched_here = 0, made = 1;
                VkResult ri;
                if (pipes[i] != VK_NULL_HANDLE) continue;
                if (!cis[i].pStages || cis[i].stageCount > 8 || !csm || !dsm) { all = r; continue; }
                gi = cis[i];
                ns = cis[i].stageCount;
                memcpy(st, cis[i].pStages, ns * sizeof st[0]);
                for (k = 0; k < ns; k++) {
                    size_t bytes = 0;
                    uint32_t h = 0;
                    uint32_t* code;
                    tmp[k] = VK_NULL_HANDLE;
                    code = pm_original(device, st[k].module, &bytes, &h);
                    if (code) {
                        VkShaderModuleCreateInfo mi;
                        memset(&mi, 0, sizeof mi);
                        mi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
                        mi.codeSize = bytes;
                        mi.pCode = code;
                        if (csm(device, &mi, NULL, &tmp[k]) == VK_SUCCESS) { st[k].module = tmp[k]; patched_here = 1; hs = h; if (htl_bbport()) bad_add_f(h, hbp_ps_loc7(code, bytes / 4u)); else bad_add(h); } /* BBPort: bbport = hash + form */
                        else made = 0;
                        HeapFree(GetProcessHeap(), 0, code);
                    }
                }
                if (!patched_here || !made) { /* not ours, or the original module could not be made: the app's result stays */
                    for (k = 0; k < ns; k++)
                        if (tmp[k]) dsm(device, tmp[k], NULL);
                    all = r;
                    continue;
                }
                gi.pStages = st;
                InterlockedIncrement(&g_n_pipe_retry);
                ri = f(device, cache, 1, &gi, alloc, &pipes[i]);
                for (k = 0; k < ns; k++)
                    if (tmp[k]) dsm(device, tmp[k], NULL);
                if (ri == VK_SUCCESS) InterlockedIncrement(&g_n_pipe_retry_ok);
                else all = ri;
                htlog_printf("[pipe] the driver failed a pipeline with the patched %08x (%d): made again with the original code -> %d; this kind is "
                             "not patched again", hs, (int)r, (int)ri);
            }
            r = all;
        }
    }
    if (e && e->addr && cis && pipes && !g_async) make_pairs(via, e, device, cache, count, cis, pipes, f, r); /* w004c: H1 (w006 async: in async_create) */
    if (!g_async && cis && pipes) {
        for (uint32_t j = 0; j < count; ++j) {
            if (!pipes[j] || !cis[j].pStages) continue;
            for (uint32_t k = 0; k < cis[j].stageCount; ++k) {
                if (cis[j].pStages[k].stage != VK_SHADER_STAGE_FRAGMENT_BIT) continue;
                int fam = em_find(device, cis[j].pStages[k].module, NULL);
                if (fam >= 0 && HTE_FAM[fam].hash == HT_GRASS_PS) {
                    int vs; size_t size; uint64_t hash;
                    uint32_t *copy = grass_pair(device, &cis[j], &vs, &size, &hash);
                    hte_free(copy);
                    htlog_printf("[B2] pipeline %p VS %016llx original: async_compile=0",
                                 (void *)(uintptr_t)pipes[j], (unsigned long long)hash);
                }
                break;
            }
        }
    }
    st_pipelines((uint64_t)(uintptr_t)device, count, app_cis, pipes, r); /* HTL-1A: the app's handles */
    return r;
}

#include "htwet_l1a.inc" /* HTL-1A (w013L): Lantern's shader-module names + the create_graphics_pipelines wrapper */

/* w004c: the pair goes with the app's pipeline (the app destroys a pipeline only when no command buffer that uses it is pending;
 * its pair was bound only in place of it) */
static void destroy_pipeline(int via, VkDevice device, VkPipeline p, const VkAllocationCallbacks* alloc)
{
    DevEnt* e;
    PFN_vkDestroyPipeline f = (PFN_vkDestroyPipeline)dev_real(device, F_DestroyPipeline, via, &e);
    VkPipeline o, m;
    if (p && as_on()) { /* w006: its patched copy first (a queued job is dropped, a running one is destroyed by the worker) */
        VkPipeline ap, am;
        as_take(device, p, &ap, &am);
        if (ap && f) f(device, ap, NULL);
        if (am && f) f(device, am, NULL);
    }
    if (p && h1_pair_take((uint64_t)(uintptr_t)device, p, &o, &m) && f) {
        if (o) f(device, o, NULL);
        if (m) f(device, m, NULL);
    }
    if (f) f(device, p, alloc);
    else if (device) st_error("vkDestroyPipeline: no real function found: not forwarded");
}
static void destroy_image_view(int via, VkDevice device, VkImageView v, const VkAllocationCallbacks* alloc)
{
    DevEnt* e;
    PFN_vkDestroyImageView f = (PFN_vkDestroyImageView)dev_real(device, F_DestroyImageView, via, &e);
    h1_view_destroyed((uint64_t)v); /* before the handle can be reused */
    if (f) f(device, v, alloc);
    else if (device) st_error("vkDestroyImageView: no real function found: not forwarded");
}

/* w004c: the command buffer functions. The real one: what vkGetInstanceProcAddr (via 1) or vkGetDeviceProcAddr (via 0) gave for the
 * command buffer's device; without a match the first one seen (never NULL once a device was made: the call is never dropped). */
static PFN_vkVoidFunction volatile g_cmd_fb[2][F_COUNT];
static volatile LONG g_cmd_nofn;
static PFN_vkVoidFunction cmd_real(VkCommandBuffer cb, int f, int via)
{
    DevEnt* e = cb_dev(cb);
    PFN_vkVoidFunction p = e ? (via ? e->ifn[f] : e->dfn[f]) : NULL;
    if (!p) p = g_cmd_fb[via][f];
    if (!p && InterlockedIncrement(&g_cmd_nofn) == 1) st_error("a command buffer function has no real function (the call is dropped)");
    return p;
}
static void cmd_fb_note(DevEnt* e)
{
    int f;
    for (f = F_CmdBindPipeline; f < F_COUNT; f++) {
        if (f > F_CmdPushDescriptorSet && f != F_QueuePresentKHR) continue; /* w006: the present also goes through cmd_real (queue) */
        if (e->dfn[f]) InterlockedCompareExchangePointer((PVOID volatile*)&g_cmd_fb[0][f], fn_addr(e->dfn[f]), NULL);
        if (e->ifn[f]) InterlockedCompareExchangePointer((PVOID volatile*)&g_cmd_fb[1][f], fn_addr(e->ifn[f]), NULL);
    }
}
/* w006: H1 first (the player's D draw keeps / gets the original or magenta), else the ready patched copy of a background job */
static VkPipeline bind_pick(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p)
{
    int sw = 0;
    VkPipeline r = h1_bind_ex(cb, bp, p, &sw);
    if (!sw && bp == VK_PIPELINE_BIND_POINT_GRAPHICS) r = as_bind(r);
    return r;
}
#define CMD_HOOKS(V, VIA)                                                                                                                  \
    static void VKAPI_CALL ht_##V##_CmdBindPipeline(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p)                             \
    {                                                                                                                                     \
        PFN_vkCmdBindPipeline f = (PFN_vkCmdBindPipeline)cmd_real(cb, F_CmdBindPipeline, VIA);                                            \
        if (f) f(cb, bp, bind_pick(cb, bp, p));                                                                                           \
    }                                                                                                                                     \
    static void VKAPI_CALL ht_##V##_CmdPushDescriptorSetKHR(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout lay, uint32_t set, \
                                                           uint32_t n, const VkWriteDescriptorSet* w)                                     \
    {                                                                                                                                     \
        PFN_vkCmdPushDescriptorSetKHR f = (PFN_vkCmdPushDescriptorSetKHR)cmd_real(cb, F_CmdPushDescriptorSetKHR, VIA);                    \
        h1_push(cb, bp, lay, set, n, w);                                                                                                  \
        if (f) f(cb, bp, lay, set, n, w);                                                                                                 \
    }                                                                                                                                     \
    static void VKAPI_CALL ht_##V##_CmdPushDescriptorSet(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout lay, uint32_t set,    \
                                                        uint32_t n, const VkWriteDescriptorSet* w)                                        \
    {                                                                                                                                     \
        PFN_vkCmdPushDescriptorSet f = (PFN_vkCmdPushDescriptorSet)cmd_real(cb, F_CmdPushDescriptorSet, VIA);                             \
        h1_push(cb, bp, lay, set, n, w);                                                                                                  \
        if (f) f(cb, bp, lay, set, n, w);                                                                                                 \
    }
CMD_HOOKS(d, 0)
CMD_HOOKS(i, 1)

static VkResult set_object_name(int via, VkDevice device, const VkDebugUtilsObjectNameInfoEXT* info)
{
    DevEnt* e;
    PFN_vkSetDebugUtilsObjectNameEXT f = (PFN_vkSetDebugUtilsObjectNameEXT)dev_real(device, F_SetDebugUtilsObjectNameEXT, via, &e);
    VkResult r;
    if (!f) { /* the loader's own trampoline returns VK_SUCCESS when there is nothing below */
        st_error("vkSetDebugUtilsObjectNameEXT: no real function for this device");
        return VK_SUCCESS;
    }
    r = f(device, info);
    st_object_named((uint64_t)(uintptr_t)device, info);
    h1_object_named(info); /* w004b H1 (a): per-type counts; IMAGE_VIEW names into the fixed table (no allocation) */
    if (htl_mode()) l1a_name(via, device, e, info); /* HTL-1A: forwarded above; a Lantern module name may identify a module */
    return r;
}

/* w004b H1 (b): creation-time only - the binding counts and the PUSH_DESCRIPTOR flag (logs; the app's call is unchanged) */
static VkResult create_dsl(int via, VkDevice device, const VkDescriptorSetLayoutCreateInfo* ci, const VkAllocationCallbacks* alloc,
                           VkDescriptorSetLayout* out)
{
    DevEnt* e;
    PFN_vkCreateDescriptorSetLayout f = (PFN_vkCreateDescriptorSetLayout)dev_real(device, F_CreateDescriptorSetLayout, via, &e);
    VkResult r;
    if (!f) { st_error("vkCreateDescriptorSetLayout: no real function for this device"); return VK_ERROR_INITIALIZATION_FAILED; }
    r = f(device, ci, alloc, out);
    if (r == VK_SUCCESS && out) h1_dsl_created(*out, ci);
    return r;
}
static VkResult create_pl(int via, VkDevice device, const VkPipelineLayoutCreateInfo* ci, const VkAllocationCallbacks* alloc, VkPipelineLayout* out)
{
    DevEnt* e;
    PFN_vkCreatePipelineLayout f = (PFN_vkCreatePipelineLayout)dev_real(device, F_CreatePipelineLayout, via, &e);
    VkResult r;
    if (!f) { st_error("vkCreatePipelineLayout: no real function for this device"); return VK_ERROR_INITIALIZATION_FAILED; }
    r = f(device, ci, alloc, out);
    if (r == VK_SUCCESS && out) h1_pl_created(*out, ci);
    return r;
}

/* w006: the pipeline layout must live while a background job uses it */
static void destroy_pl(int via, VkDevice device, VkPipelineLayout lay, const VkAllocationCallbacks* alloc)
{
    DevEnt* e;
    PFN_vkDestroyPipelineLayout f = (PFN_vkDestroyPipelineLayout)dev_real(device, F_DestroyPipelineLayout, via, &e);
    if (lay) as_layout_destroyed(device, lay);
    if (f) f(device, lay, alloc);
    else if (device) st_error("vkDestroyPipelineLayout: no real function found: not forwarded");
}
/* w006 notice: the swapchain, its images, the queues, the present */
static VkResult create_sc(int via, VkDevice device, const VkSwapchainCreateInfoKHR* ci, const VkAllocationCallbacks* alloc, VkSwapchainKHR* sc)
{
    DevEnt* e;
    PFN_vkCreateSwapchainKHR f = (PFN_vkCreateSwapchainKHR)dev_real(device, F_CreateSwapchainKHR, via, &e);
    VkSwapchainCreateInfoKHR c2;
    VkResult r;
    int use2;
    if (!f) { st_error("vkCreateSwapchainKHR: no real function"); return VK_ERROR_INITIALIZATION_FAILED; }
    use2 = nt_swapchain_ci(device, ci, &c2);
    r = f(device, use2 ? &c2 : ci, alloc, sc);
    if (r != VK_SUCCESS && use2) { htlog_printf("[notice] vkCreateSwapchainKHR with TRANSFER_DST added returned %d: made again as the app asked", (int)r); use2 = 0; r = f(device, ci, alloc, sc); }
    if (r == VK_SUCCESS && sc && *sc) nt_swapchain_created(device, use2 ? &c2 : ci, *sc);
    return r;
}
static void destroy_sc(int via, VkDevice device, VkSwapchainKHR sc, const VkAllocationCallbacks* alloc)
{
    DevEnt* e;
    PFN_vkDestroySwapchainKHR f = (PFN_vkDestroySwapchainKHR)dev_real(device, F_DestroySwapchainKHR, via, &e);
    nt_swapchain_destroy(device, sc);
    if (f) f(device, sc, alloc);
}
static VkResult sc_images(int via, VkDevice device, VkSwapchainKHR sc, uint32_t* n, VkImage* imgs)
{
    DevEnt* e;
    PFN_vkGetSwapchainImagesKHR f = (PFN_vkGetSwapchainImagesKHR)dev_real(device, F_GetSwapchainImagesKHR, via, &e);
    VkResult r;
    if (!f) return VK_ERROR_INITIALIZATION_FAILED;
    r = f(device, sc, n, imgs);
    if (r == VK_SUCCESS && imgs && n) nt_swapchain_images(device, sc, *n, imgs);
    return r;
}
static void get_queue(int via, VkDevice device, uint32_t fam, uint32_t idx, VkQueue* q)
{
    DevEnt* e;
    PFN_vkGetDeviceQueue f = (PFN_vkGetDeviceQueue)dev_real(device, F_GetDeviceQueue, via, &e);
    if (!f) { if (q) *q = VK_NULL_HANDLE; return; }
    f(device, fam, idx, q);
    if (q && *q) nt_queue(device, *q, fam);
}
static void get_queue2(int via, VkDevice device, const VkDeviceQueueInfo2* qi, VkQueue* q)
{
    DevEnt* e;
    PFN_vkGetDeviceQueue2 f = (PFN_vkGetDeviceQueue2)dev_real(device, F_GetDeviceQueue2, via, &e);
    if (!f) { if (q) *q = VK_NULL_HANDLE; return; }
    f(device, qi, q);
    if (q && *q && qi) nt_queue(device, *q, qi->queueFamilyIndex);
}
static VkResult present(int via, VkQueue q, const VkPresentInfoKHR* pi)
{
    PFN_vkQueuePresentKHR f = (PFN_vkQueuePresentKHR)cmd_real((VkCommandBuffer)(void*)q, F_QueuePresentKHR, via);
    if (!f) return VK_ERROR_INITIALIZATION_FAILED;
    return nt_present(q, pi, f);
}
static void VKAPI_CALL ht_d_DestroyPipelineLayout(VkDevice d, VkPipelineLayout l, const VkAllocationCallbacks* a) { destroy_pl(0, d, l, a); }
static void VKAPI_CALL ht_i_DestroyPipelineLayout(VkDevice d, VkPipelineLayout l, const VkAllocationCallbacks* a) { destroy_pl(1, d, l, a); }
static VkResult VKAPI_CALL ht_d_CreateSwapchainKHR(VkDevice d, const VkSwapchainCreateInfoKHR* c, const VkAllocationCallbacks* a, VkSwapchainKHR* s)
{ return create_sc(0, d, c, a, s); }
static VkResult VKAPI_CALL ht_i_CreateSwapchainKHR(VkDevice d, const VkSwapchainCreateInfoKHR* c, const VkAllocationCallbacks* a, VkSwapchainKHR* s)
{ return create_sc(1, d, c, a, s); }
static void VKAPI_CALL ht_d_DestroySwapchainKHR(VkDevice d, VkSwapchainKHR s, const VkAllocationCallbacks* a) { destroy_sc(0, d, s, a); }
static void VKAPI_CALL ht_i_DestroySwapchainKHR(VkDevice d, VkSwapchainKHR s, const VkAllocationCallbacks* a) { destroy_sc(1, d, s, a); }
static VkResult VKAPI_CALL ht_d_GetSwapchainImagesKHR(VkDevice d, VkSwapchainKHR s, uint32_t* n, VkImage* i) { return sc_images(0, d, s, n, i); }
static VkResult VKAPI_CALL ht_i_GetSwapchainImagesKHR(VkDevice d, VkSwapchainKHR s, uint32_t* n, VkImage* i) { return sc_images(1, d, s, n, i); }
static void VKAPI_CALL ht_d_GetDeviceQueue(VkDevice d, uint32_t f, uint32_t i, VkQueue* q) { get_queue(0, d, f, i, q); }
static void VKAPI_CALL ht_i_GetDeviceQueue(VkDevice d, uint32_t f, uint32_t i, VkQueue* q) { get_queue(1, d, f, i, q); }
static void VKAPI_CALL ht_d_GetDeviceQueue2(VkDevice d, const VkDeviceQueueInfo2* qi, VkQueue* q) { get_queue2(0, d, qi, q); }
static void VKAPI_CALL ht_i_GetDeviceQueue2(VkDevice d, const VkDeviceQueueInfo2* qi, VkQueue* q) { get_queue2(1, d, qi, q); }
static VkResult VKAPI_CALL ht_d_QueuePresentKHR(VkQueue q, const VkPresentInfoKHR* p) { return present(0, q, p); }
static VkResult VKAPI_CALL ht_i_QueuePresentKHR(VkQueue q, const VkPresentInfoKHR* p) { return present(1, q, p); }

/* d = handed out by vkGetDeviceProcAddr, i = handed out by vkGetInstanceProcAddr */
static void VKAPI_CALL ht_d_DestroyDevice(VkDevice d, const VkAllocationCallbacks* a) { destroy_device(0, d, a); }
static void VKAPI_CALL ht_i_DestroyDevice(VkDevice d, const VkAllocationCallbacks* a) { destroy_device(1, d, a); }
static VkResult VKAPI_CALL ht_d_CreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo* c, const VkAllocationCallbacks* a, VkShaderModule* m)
{
    return create_shader_module(0, d, c, a, m);
}
static VkResult VKAPI_CALL ht_i_CreateShaderModule(VkDevice d, const VkShaderModuleCreateInfo* c, const VkAllocationCallbacks* a, VkShaderModule* m)
{
    return create_shader_module(1, d, c, a, m);
}
static void VKAPI_CALL ht_d_DestroyShaderModule(VkDevice d, VkShaderModule m, const VkAllocationCallbacks* a) { destroy_shader_module(0, d, m, a); }
static void VKAPI_CALL ht_i_DestroyShaderModule(VkDevice d, VkShaderModule m, const VkAllocationCallbacks* a) { destroy_shader_module(1, d, m, a); }
static VkResult VKAPI_CALL ht_d_CreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n, const VkGraphicsPipelineCreateInfo* ci,
                                                        const VkAllocationCallbacks* a, VkPipeline* p)
{
    return create_graphics_pipelines(0, d, c, n, ci, a, p);
}
static VkResult VKAPI_CALL ht_i_CreateGraphicsPipelines(VkDevice d, VkPipelineCache c, uint32_t n, const VkGraphicsPipelineCreateInfo* ci,
                                                        const VkAllocationCallbacks* a, VkPipeline* p)
{
    return create_graphics_pipelines(1, d, c, n, ci, a, p);
}
static VkResult VKAPI_CALL ht_d_SetDebugUtilsObjectNameEXT(VkDevice d, const VkDebugUtilsObjectNameInfoEXT* i) { return set_object_name(0, d, i); }
static VkResult VKAPI_CALL ht_i_SetDebugUtilsObjectNameEXT(VkDevice d, const VkDebugUtilsObjectNameInfoEXT* i) { return set_object_name(1, d, i); }
static VkResult VKAPI_CALL ht_d_CreateDescriptorSetLayout(VkDevice d, const VkDescriptorSetLayoutCreateInfo* c, const VkAllocationCallbacks* a,
                                                          VkDescriptorSetLayout* o) { return create_dsl(0, d, c, a, o); }
static VkResult VKAPI_CALL ht_i_CreateDescriptorSetLayout(VkDevice d, const VkDescriptorSetLayoutCreateInfo* c, const VkAllocationCallbacks* a,
                                                          VkDescriptorSetLayout* o) { return create_dsl(1, d, c, a, o); }
static void VKAPI_CALL ht_d_DestroyPipeline(VkDevice d, VkPipeline p, const VkAllocationCallbacks* a) { destroy_pipeline(0, d, p, a); }
static void VKAPI_CALL ht_i_DestroyPipeline(VkDevice d, VkPipeline p, const VkAllocationCallbacks* a) { destroy_pipeline(1, d, p, a); }
static void VKAPI_CALL ht_d_DestroyImageView(VkDevice d, VkImageView v, const VkAllocationCallbacks* a) { destroy_image_view(0, d, v, a); }
static void VKAPI_CALL ht_i_DestroyImageView(VkDevice d, VkImageView v, const VkAllocationCallbacks* a) { destroy_image_view(1, d, v, a); }
static VkResult VKAPI_CALL ht_d_CreatePipelineLayout(VkDevice d, const VkPipelineLayoutCreateInfo* c, const VkAllocationCallbacks* a,
                                                     VkPipelineLayout* o) { return create_pl(0, d, c, a, o); }
static VkResult VKAPI_CALL ht_i_CreatePipelineLayout(VkDevice d, const VkPipelineLayoutCreateInfo* c, const VkAllocationCallbacks* a,
                                                     VkPipelineLayout* o) { return create_pl(1, d, c, a, o); }

/* ---------------------------------------------------------------- proc addr */
/* w006: these only when their feature is on at the start (else w005's list exactly) */
/* r3 B4: the vendor for lookups that name no device (instance level) and for the route: NVIDIA once any NVIDIA device was made,
 * else the last device's (non-NVIDIA) vendor, 0 before any device */
static uint32_t inst_vendor(void) { return htt_inst_vendor(g_nv_any != 0, (uint32_t)g_dev_vendor); }
static PFN_vkVoidFunction w006_intercept(const char* n, int via_i, uint32_t vendor)
{
    ensure_init();
    if (as_on() && !strcmp(n, "vkDestroyPipelineLayout")) return via_i ? (PFN_vkVoidFunction)ht_i_DestroyPipelineLayout : (PFN_vkVoidFunction)ht_d_DestroyPipelineLayout;
    /* r2 F8: no swapchain / present intercept on the Streamline chain (DLSS-G owns them). r2h2 B2: only on an NVIDIA GPU (vendor 0x10DE)
     * or while the device is not made yet; Streamline on another vendor (DLSS-G cannot run there) gets them as without Streamline */
    if (!nt_on() || !htt_present_hooks_ok(g_active == CH_SL, vendor)) return NULL; /* r3 B4: the looked-up device's own vendor */
    if (!strcmp(n, "vkCreateSwapchainKHR")) return via_i ? (PFN_vkVoidFunction)ht_i_CreateSwapchainKHR : (PFN_vkVoidFunction)ht_d_CreateSwapchainKHR;
    if (!strcmp(n, "vkDestroySwapchainKHR")) return via_i ? (PFN_vkVoidFunction)ht_i_DestroySwapchainKHR : (PFN_vkVoidFunction)ht_d_DestroySwapchainKHR;
    if (!strcmp(n, "vkGetSwapchainImagesKHR")) return via_i ? (PFN_vkVoidFunction)ht_i_GetSwapchainImagesKHR : (PFN_vkVoidFunction)ht_d_GetSwapchainImagesKHR;
    if (!strcmp(n, "vkQueuePresentKHR")) return via_i ? (PFN_vkVoidFunction)ht_i_QueuePresentKHR : (PFN_vkVoidFunction)ht_d_QueuePresentKHR;
    if (!strcmp(n, "vkGetDeviceQueue")) return via_i ? (PFN_vkVoidFunction)ht_i_GetDeviceQueue : (PFN_vkVoidFunction)ht_d_GetDeviceQueue;
    if (!strcmp(n, "vkGetDeviceQueue2")) return via_i ? (PFN_vkVoidFunction)ht_i_GetDeviceQueue2 : (PFN_vkVoidFunction)ht_d_GetDeviceQueue2;
    return NULL;
}
static PFN_vkVoidFunction instance_intercept(const char* n)
{
    if (n[0] != 'v' || n[1] != 'k') return NULL;
    if (!strcmp(n, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)top_GetInstanceProcAddr;
    if (!strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)top_GetDeviceProcAddr;
    if (!strcmp(n, "vkCreateInstance")) return (PFN_vkVoidFunction)ht_CreateInstance;
    if (!strcmp(n, "vkDestroyInstance")) return (PFN_vkVoidFunction)ht_DestroyInstance;
    if (!strcmp(n, "vkCreateDevice")) return (PFN_vkVoidFunction)ht_CreateDevice;
    if (!strcmp(n, "vkDestroyDevice")) return (PFN_vkVoidFunction)ht_i_DestroyDevice;
    if (!strcmp(n, "vkCreateShaderModule")) return (PFN_vkVoidFunction)ht_i_CreateShaderModule;
    if (!strcmp(n, "vkDestroyShaderModule")) return (PFN_vkVoidFunction)ht_i_DestroyShaderModule;
    if (!strcmp(n, "vkCreateGraphicsPipelines")) return (PFN_vkVoidFunction)ht_i_CreateGraphicsPipelines;
    if (!strcmp(n, "vkSetDebugUtilsObjectNameEXT")) return (PFN_vkVoidFunction)ht_i_SetDebugUtilsObjectNameEXT;
    if (!strcmp(n, "vkCreateDescriptorSetLayout")) return (PFN_vkVoidFunction)ht_i_CreateDescriptorSetLayout; /* w004b H1 (b) */
    if (!strcmp(n, "vkCreatePipelineLayout")) return (PFN_vkVoidFunction)ht_i_CreatePipelineLayout;
    if (!strcmp(n, "vkCmdBindPipeline")) return (PFN_vkVoidFunction)ht_i_CmdBindPipeline; /* w004c H1 */
    if (!strcmp(n, "vkCmdPushDescriptorSetKHR")) return (PFN_vkVoidFunction)ht_i_CmdPushDescriptorSetKHR;
    if (!strcmp(n, "vkCmdPushDescriptorSet")) return (PFN_vkVoidFunction)ht_i_CmdPushDescriptorSet;
    if (!strcmp(n, "vkDestroyPipeline")) return (PFN_vkVoidFunction)ht_i_DestroyPipeline;
    if (!strcmp(n, "vkDestroyImageView")) return (PFN_vkVoidFunction)ht_i_DestroyImageView;
    return w006_intercept(n, 1, inst_vendor()); /* r3 B4: no device named: any NVIDIA device -> NVIDIA */
}

static PFN_vkVoidFunction device_intercept(const char* n, uint32_t vendor)
{
    if (n[0] != 'v' || n[1] != 'k') return NULL;
    if (!strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)top_GetDeviceProcAddr;
    if (!strcmp(n, "vkDestroyDevice")) return (PFN_vkVoidFunction)ht_d_DestroyDevice;
    if (!strcmp(n, "vkCreateShaderModule")) return (PFN_vkVoidFunction)ht_d_CreateShaderModule;
    if (!strcmp(n, "vkDestroyShaderModule")) return (PFN_vkVoidFunction)ht_d_DestroyShaderModule;
    if (!strcmp(n, "vkCreateGraphicsPipelines")) return (PFN_vkVoidFunction)ht_d_CreateGraphicsPipelines;
    if (!strcmp(n, "vkSetDebugUtilsObjectNameEXT")) return (PFN_vkVoidFunction)ht_d_SetDebugUtilsObjectNameEXT;
    if (!strcmp(n, "vkCreateDescriptorSetLayout")) return (PFN_vkVoidFunction)ht_d_CreateDescriptorSetLayout; /* w004b H1 (b) */
    if (!strcmp(n, "vkCreatePipelineLayout")) return (PFN_vkVoidFunction)ht_d_CreatePipelineLayout;
    if (!strcmp(n, "vkCmdBindPipeline")) return (PFN_vkVoidFunction)ht_d_CmdBindPipeline; /* w004c H1 */
    if (!strcmp(n, "vkCmdPushDescriptorSetKHR")) return (PFN_vkVoidFunction)ht_d_CmdPushDescriptorSetKHR;
    if (!strcmp(n, "vkCmdPushDescriptorSet")) return (PFN_vkVoidFunction)ht_d_CmdPushDescriptorSet;
    if (!strcmp(n, "vkDestroyPipeline")) return (PFN_vkVoidFunction)ht_d_DestroyPipeline;
    if (!strcmp(n, "vkDestroyImageView")) return (PFN_vkVoidFunction)ht_d_DestroyImageView;
    return w006_intercept(n, 0, vendor);
}

/* The real answer first: NULL stays NULL (never advertise what the real chain does not have).
 * r2 F8: one body, two entry points (chain CH_VK1 = 2.0.0's top_GetInstanceProcAddr; CH_SL above Streamline). After HT chose its
 * chain at the first vkCreateInstance, the other chain's entry point passes every name through. */
static PFN_vkVoidFunction top_common(int ch, VkInstance instance, const char* name)
{
    PFN_vkGetInstanceProcAddr real_gipa = ch == CH_SL ? g_sl_gipa : g_real_gipa;
    PFN_vkVoidFunction real, mine;
    LONG act;
    if (!name || !real_gipa) return NULL;
    real = real_gipa(instance, name);
    if (!real) return NULL;
    act = g_active;
    if (act >= 0 && act != ch) return real; /* the other chain after the freeze: passed through, unwatched */
#ifdef HT20_TEST_FAKEGPU
    {   /* port_nvidia_fix B9: TEST BUILD only - the fake GPU's property / extension wrappers */
        PFN_vkVoidFunction fk = fakegpu_intercept(name, real);
        if (fk) return fk;
    }
#endif
    if (ch == CH_SL && name[0] == 'v' && name[1] == 'k') { /* the chain's own entry points */
        if (!strcmp(name, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)top_GetInstanceProcAddr_sl;
        if (!strcmp(name, "vkCreateInstance")) return (PFN_vkVoidFunction)ht_CreateInstance_sl;
    }
    mine = instance_intercept(name);
    return mine ? mine : real;
}
static PFN_vkVoidFunction VKAPI_CALL top_GetInstanceProcAddr(VkInstance instance, const char* name) { return top_common(CH_VK1, instance, name); }
static PFN_vkVoidFunction VKAPI_CALL top_GetInstanceProcAddr_sl(VkInstance instance, const char* name) { return top_common(CH_SL, instance, name); }

static PFN_vkVoidFunction VKAPI_CALL top_GetDeviceProcAddr(VkDevice device, const char* name)
{
    DevEnt* e;
    PFN_vkGetDeviceProcAddr g;
    PFN_vkVoidFunction real, mine;
    if (!name || device == VK_NULL_HANDLE) return NULL;
    e = dev_find(device);
    g = (e && e->gdpa) ? e->gdpa : g_fallback_gdpa;
    if (!g) return NULL;
    real = g(device, name);
    if (!real) return NULL;
    mine = device_intercept(name, htt_dev_vendor(e ? e->vendor : 0u, g_nv_any != 0, (uint32_t)g_dev_vendor)); /* r3 B4: per device */
    return mine ? mine : real;
}

/* ---------------------------------------------------------------- entry from the GetProcAddress hook */
/* r2 F8 (Lantern mode only): GetProcAddress(sl.interposer.dll, "vkGetInstanceProcAddr") of NVIDIA Streamline. Until HT's chain is
 * decided (the first vkCreateInstance) the latest Streamline lookup is remembered (no module reference) and top_GetInstanceProcAddr_sl
 * is handed out; after the freeze on vulkan-1 the real function goes back. streamline = 0: passed through (2.0.0). */
static FARPROC on_gipa_sl(HMODULE h, FARPROC real, PFN_vkGetInstanceProcAddr rg, const wchar_t* path, const char* desc, void* caller, DWORD le)
{
    char u[1100], cp[400];
    LONG k = InterlockedIncrement(&g_vk_sl);
    LONG act;
    int took = 0;
    ensure_init();
    w2u(path, u, sizeof u);
    code_place(caller, cp, sizeof cp);
    if (!g_sl_route) {
        if (k <= 4) htlog_printf("[hook] GetProcAddress(%s, \"vkGetInstanceProcAddr\") from %s: Streamline %s: route off (streamline = 0): passed through "
                                 "(as 2.0.0: HT does not work under DLSS frame generation)", u, cp, desc);
        SetLastError(le);
        return real;
    }
    AcquireSRWLockExclusive(&g_bind_lock);
    act = g_active;
    if (act < 0) {
        g_sl_gipa = rg;
        g_sl_mod = h;
        strncpy_s(g_sl_desc, sizeof g_sl_desc, desc, _TRUNCATE);
        took = 1;
    } else if (act == CH_SL && rg == g_sl_gipa) took = 1;
    ReleaseSRWLockExclusive(&g_bind_lock);
    if (!took) {
        if (k <= 4) htlog_printf("[hook] GetProcAddress(%s, \"vkGetInstanceProcAddr\") from %s: Streamline %s after HT chose the %s chain: passed through "
                                 "unwatched", u, cp, desc, act == CH_SL ? "Streamline (another sl.interposer function)" : "vulkan-1");
        SetLastError(le);
        return real;
    }
    if (k <= 8) {
        char ur[1100];
        module_path_of(far_addr(real), ur, sizeof ur);
        htlog_printf("[hook] GetProcAddress(%s, \"vkGetInstanceProcAddr\") from %s (thread %lu): Streamline %s: HT above Streamline - the watch wrapper %p over "
                     "the real vkGetInstanceProcAddr %p in %s (decided at the first vkCreateInstance; lookup %ld)",
                     u, cp, GetCurrentThreadId(), desc, fn_addr((PFN_vkVoidFunction)top_GetInstanceProcAddr_sl), far_addr(real), ur, k);
        htlog_flush();
    }
    SetLastError(le);
    return (FARPROC)top_GetInstanceProcAddr_sl;
}

FARPROC htwet_core_on_gipa(HMODULE h, FARPROC real, void* caller)
{
    DWORD le = GetLastError();
    PFN_vkGetInstanceProcAddr rg;
    FARPROC out = real;
    HMODULE ref = NULL;
    wchar_t path[1024];
    int won = 0, same = 0, kind;
    LONG nreq;
    char sld[160];
    memcpy(&rg, &real, sizeof rg);
    nreq = InterlockedIncrement(&g_vk_requests);
    if (g_sl_gipa && rg == g_sl_gipa && g_active != CH_VK1) { /* r2 F8 fast path (Lantern's second Streamline lookup); Lantern mode only */
        InterlockedIncrement(&g_vk_sl);
        SetLastError(le);
        return (FARPROC)top_GetInstanceProcAddr_sl;
    }
    if (g_bound) { /* fast path */
        if (rg == g_real_gipa) {
            InterlockedIncrement(&g_vk_wrapped);
            if (nreq <= 8) {
                char cp[400], u[1100];
                ensure_init();
                code_place(caller, cp, sizeof cp);
                module_path_of(far_addr(real), u, sizeof u);
                htlog_printf("[hook] GetProcAddress(%p = %s, \"vkGetInstanceProcAddr\") from %s -> the watch wrapper again (request %ld)", (void*)h, u,
                             cp, nreq);
            }
            out = (FARPROC)top_GetInstanceProcAddr;
            SetLastError(le);
            return out;
        }
    }
    /* r2 F8: module_kind = 2.0.0's module_is_vulkan1 + (Lantern mode only) Streamline; shadPS4 mode: sl.interposer.dll is NONE as before */
    kind = htsl_module_kind(h, far_addr(real), path, 1024, htl_mode(), sld, (int)sizeof sld);
    if (kind == HTSL_STREAMLINE) return on_gipa_sl(h, real, rg, path, sld, caller, le);
    if (kind != HTSL_VULKAN1) {
        LONG k = InterlockedIncrement(&g_vk_not_vulkan);
        if (k <= 4) {
            char u[1100], cp[400];
            ensure_init();
            w2u(path, u, sizeof u);
            code_place(caller, cp, sizeof cp);
            htlog_printf("[hook] GetProcAddress(%s, \"vkGetInstanceProcAddr\") from %s: not a vulkan-1.dll: passed through", u[0] ? u : "(exe)", cp);
        }
        SetLastError(le);
        return real;
    }
    /* hold a reference on the module that holds the real function, so it can never be unloaded under the wrapper */
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)far_addr(real), &ref) || !ref) {
        LONG k = InterlockedIncrement(&g_vk_noref);
        if (k <= 4) {
            ensure_init();
            htlog_printf("[hook] vkGetInstanceProcAddr %p is not inside a loaded module: passed through unwatched", far_addr(real));
        }
        SetLastError(le);
        return real;
    }
    AcquireSRWLockExclusive(&g_bind_lock);
    if (!g_bound) {
        g_vk_mod = h;
        g_vk_ref = ref;
        g_real_gipa = rg;
        ref = NULL;
        InterlockedExchange(&g_bound, 1);
        won = 1;
    }
    same = (g_real_gipa == rg);
    ReleaseSRWLockExclusive(&g_bind_lock);
    if (ref) FreeLibrary(ref); /* another thread bound first; the module stays loaded by its other references */
    if (same) {
        InterlockedIncrement(&g_vk_wrapped);
        out = (FARPROC)top_GetInstanceProcAddr;
    } else {
        InterlockedIncrement(&g_vk_other);
    }
    ensure_init();
    {
        char u[1100], ur[1100], cp[400];
        w2u(path, u, sizeof u);
        module_path_of(far_addr(real), ur, sizeof ur);
        code_place(caller, cp, sizeof cp);
        if (won)
            htlog_printf("[hook] GetProcAddress(%s, \"vkGetInstanceProcAddr\") from %s (thread %lu): bound the watch wrapper %p to the real "
                         "vkGetInstanceProcAddr %p in %s (System32: %s; module reference held)",
                         u, cp, GetCurrentThreadId(), fn_addr((PFN_vkVoidFunction)top_GetInstanceProcAddr), far_addr(real), ur,
                         in_system32(path) ? "yes" : "NO - BBNextGenSuite-style proxy");
        else if (same)
            htlog_printf("[hook] GetProcAddress(%s, \"vkGetInstanceProcAddr\") from %s -> the watch wrapper (bound by another thread)", u, cp);
        else if (g_vk_other <= 4)
            htlog_printf("[hook] GetProcAddress(%s, \"vkGetInstanceProcAddr\") from %s: a second vulkan-1.dll (real %p in %s): passed through "
                         "unwatched (the wrapper stays bound to the first one)",
                         u, cp, far_addr(real), ur);
        htlog_flush();
    }
    SetLastError(le);
    return out;
}

/* ---------------------------------------------------------------- module glue */
void htwet_core_set_module(HMODULE self) { g_self = self; }

void htwet_core_detach(int process_exit)
{
    if (!htlog_is_open()) return;
    if (process_exit) { /* other threads are gone, maybe while holding a lock */
        htlog_exit_mode();
        log_hook_counters("at process exit");
        w003_summary("process exit");
        enemy_summary("process exit");
        st_final("process exit", 1);
        htlog_printf("[layer] process exit");
    } else { /* FreeLibrary (cannot happen once the hook is installed: the DLL is pinned) */
        st_final("unloaded", 0);
        htlog_printf("[layer] unloaded");
    }
    htlog_close();
}
