/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_hook.h - glue between the VERSION.dll part (src/proxy/version_proxy.c: export forwarders, DllMain, the
 * GetProcAddress IAT hook) and the Vulkan watch part (src/core/htwet_top.c), both linked into the one version.dll. */
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define HTWET_MAX_SLOTS 4
#define HTWET_RESEARCH_GPA_RVA 0x371db98u /* research L06: shadPS4 0.21.1 bf08ce9, api-ms-win-core-libraryloader-l1-2-0 */

typedef struct HtHookInfo {
    int active;                 /* 1: shadPS4.exe, enabled, at least one IAT slot replaced */
    int hooked;                 /* number of IAT slots replaced in DllMain */
    int research_match;         /* 1: a replaced slot sits at HTWET_RESEARCH_GPA_RVA */
    DWORD integrity;            /* integrity RID seen in DllMain (0 = unknown) */
    DWORD slot_rva[HTWET_MAX_SLOTS];
    char dll[HTWET_MAX_SLOTS][64];
} HtHookInfo;
extern HtHookInfo g_hookinfo;

/* version_proxy.c */
DWORD htwet_integrity_rid(void);
LONG64 htwet_gpa_calls(void); /* GetProcAddress calls that went through the hook */

/* htwet_top.c */
void htwet_core_set_module(HMODULE self);
void htwet_core_detach(int process_exit);
/* GetProcAddress(h, "vkGetInstanceProcAddr") returned real (non-NULL): returns real or the watch wrapper.
 * Never fails, never changes the thread's last error. caller = return address of the GetProcAddress call. */
FARPROC htwet_core_on_gipa(HMODULE h, FARPROC real, void* caller);
