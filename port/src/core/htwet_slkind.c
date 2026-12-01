/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_slkind.c - see htwet_slkind.h (r2 F8). */
#include <string.h>
#include <stdio.h>
#include <wchar.h>
#include "htwet_slkind.h"

int htsl_ver_str(const BYTE* blob, DWORD size, const wchar_t* key, wchar_t* out, int cap)
{
    const size_t kl = wcslen(key);
    DWORD i;
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (!blob || size < 16u || !kl || kl > 64u) return 0;
    /* String = wLength, wValueLength, wType, szKey (UTF-16, NUL), padding to 4, Value (UTF-16, NUL); keys sit at even offsets */
    for (i = 6; i + (DWORD)(kl + 1u) * 2u + 4u <= size; i += 2) {
        DWORD v;
        WORD vlen;
        int n = 0;
        if (memcmp(blob + i, key, kl * 2u) || *(const WCHAR*)(blob + i + kl * 2u) != 0) continue;
        vlen = *(const WORD*)(blob + i - 4u);
        v = (i + (DWORD)(kl + 1u) * 2u + 3u) & ~3u;
        while (n < cap - 1 && n < (int)vlen && v + (DWORD)n * 2u + 2u <= size) {
            const WCHAR c = *(const WCHAR*)(blob + v + (DWORD)n * 2u);
            if (!c) break;
            out[n++] = c;
        }
        out[n] = 0;
        return n > 0;
    }
    return 0;
}

int htsl_module_kind(HMODULE h, const void* real, wchar_t* path, int cap, int allow_sl, char* desc, int desc_cap)
{
    const wchar_t* b;
    DWORD n;
    if (desc && desc_cap > 0) desc[0] = 0;
    if (!path || cap <= 0) return HTSL_NONE;
    path[0] = 0;
    if (!h) return HTSL_NONE; /* GetProcAddress(NULL, ...) looks in the exe */
    n = GetModuleFileNameW(h, path, (DWORD)cap);
    if (n == 0 || n >= (DWORD)cap) { path[0] = 0; return HTSL_NONE; }
    b = wcsrchr(path, L'\\');
    b = b ? b + 1 : path;
    if (!_wcsicmp(b, L"vulkan-1.dll")) return HTSL_VULKAN1; /* the 2.0.0 test, unchanged */
    if (!allow_sl || _wcsicmp(b, L"sl.interposer.dll")) return HTSL_NONE;
    {
        HRSRC rs = FindResourceW(h, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16)); /* VS_VERSION_INFO in RT_VERSION */
        HGLOBAL rh = rs ? LoadResource(h, rs) : NULL;
        const BYTE* blob = rh ? (const BYTE*)LockResource(rh) : NULL;
        const DWORD sz = rs ? SizeofResource(h, rs) : 0;
        wchar_t co[64], pr[96], ver[32];
        HMODULE in = NULL;
        if (!blob || sz < 64u || sz > 65536u) return HTSL_NONE;
        if (!htsl_ver_str(blob, sz, L"CompanyName", co, 64) || _wcsicmp(co, L"NVIDIA")) return HTSL_NONE;
        if (!htsl_ver_str(blob, sz, L"ProductName", pr, 96) || _wcsnicmp(pr, L"NVIDIA STREAMLINE", 17)) return HTSL_NONE;
        if (!GetProcAddress(h, "slInit")) return HTSL_NONE; /* this DLL's KERNEL32 import: never the hooked exe slot */
        if (!real || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)real, &in) ||
            in != h)
            return HTSL_NONE; /* the function must live in that module */
        ver[0] = 0;
        (void)htsl_ver_str(blob, sz, L"ProductVersion", ver, 32);
        if (desc && desc_cap > 0) _snprintf_s(desc, (size_t)desc_cap, _TRUNCATE, "%ls %ls", ver, pr);
        return HTSL_STREAMLINE;
    }
}
