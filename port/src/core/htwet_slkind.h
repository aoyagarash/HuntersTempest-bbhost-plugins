/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_slkind.h - r2 F8 (DLSS frame generation through Streamline, Lantern only): which Vulkan loader a module is.
 * The proxy hands EVERY successful GetProcAddress(<module>, "vkGetInstanceProcAddr") of the exe to htwet_core_on_gipa; this
 * decides whether <module> is vulkan-1.dll (unchanged meaning since 2.0.0) or NVIDIA Streamline's sl.interposer.dll.
 * Streamline is recognised only when ALL of these hold (no Streamline function is ever called; reading only):
 *   base name sl.interposer.dll; RT_VERSION CompanyName "NVIDIA" and ProductName starting with "NVIDIA STREAMLINE" (bounded
 *   UTF-16 scan of the resource, VerQueryValue is not used: this DLL is version.dll); the module exports slInit (this DLL's own
 *   KERNEL32 GetProcAddress, never the hooked exe slot); the function handed in lies inside that module.
 * Kernel32 only, no allocation. */
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

enum { HTSL_NONE = 0, HTSL_VULKAN1 = 1, HTSL_STREAMLINE = 2 };

/* path (cap wide chars) = the module's file name ("" when unknown); allow_sl 0 = sl.interposer.dll is NONE (shadPS4 mode / off, as
 * 2.0.0); desc (ASCII) = "<ProductVersion> <ProductName>" for a Streamline module, else "". */
int htsl_module_kind(HMODULE h, const void* real, wchar_t* path, int cap, int allow_sl, char* desc, int desc_cap);
/* bounded: the value of the String "key" in a VS_VERSIONINFO blob; 1 = found (out NUL-terminated, at most cap - 1 chars) */
int htsl_ver_str(const BYTE* blob, DWORD size, const wchar_t* key, wchar_t* out, int cap);
