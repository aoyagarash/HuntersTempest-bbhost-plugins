/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Tells which bbhost build runs the plugins (version resource of the executable).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

#include "ht_hostinfo.h"

/* One string value of a version resource block (VS_VERSIONINFO): finds the UTF-16 key, then its value after the key's
 * NUL and the 32-bit padding (counted from the block start). ASCII only (other characters become '?'). */
static size_t version_value(const unsigned char* blk, size_t size, const wchar_t* key, char* buf, size_t n) {
    const size_t klen = wcslen(key), kbytes = (klen + 1) * 2;
    size_t at;
    if (!blk || size < kbytes + 8 || !buf || !n) return 0;
    buf[0] = 0;
    for (at = 6; at + kbytes <= size; at += 2) {
        size_t v, out = 0, value_words;
        if (memcmp(blk + at, key, kbytes) != 0) continue;
        value_words = (size_t)(blk[at - 4] | (blk[at - 3] << 8)); /* wValueLength: WORDs for a text value */
        v = (at + kbytes + 3) & ~(size_t)3;
        while (v + 1 < size && value_words--) {
            const unsigned c = (unsigned)(blk[v] | (blk[v + 1] << 8));
            if (!c) break;
            if (out + 1 < n) buf[out++] = c < 0x80 ? (char)c : '?';
            v += 2;
        }
        buf[out] = 0;
        return out;
    }
    return 0;
}

static size_t module_version(HMODULE m, const wchar_t* key, char* buf, size_t n) {
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16) /* RT_VERSION */);
    HGLOBAL g;
    const void* p;
    DWORD sz;
    if (buf && n) buf[0] = 0;
    if (!r) return 0;
    g = LoadResource(m, r);
    sz = SizeofResource(m, r);
    p = g ? LockResource(g) : NULL;
    if (!p || !sz) return 0;
    return version_value((const unsigned char*)p, sz, key, buf, n);
}

int ht_hostinfo_version_keeps_shaders(const char* v) {
    const char* p;
    if (!v) return 0;
    for (p = strstr(v, "-OC"); p; p = strstr(p + 1, "-OC"))
        if (p[3] >= '0' && p[3] <= '9') return 1;
    return 0;
}

static int tok_char(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-';
}

static int bytes_have_oc_version(const unsigned char* p, size_t n) {
    size_t i;
    for (i = 0; i + 4 <= n; ++i) {
        size_t s;
        if (p[i] != '-' || p[i + 1] != 'O' || p[i + 2] != 'C' || p[i + 3] < '0' || p[i + 3] > '9') continue;
        for (s = i; s > 0 && i - s < 64 && tok_char(p[s - 1]); --s) {
        }
        if (s + 1 < i && p[s] == 'v' && p[s + 1] >= '0' && p[s + 1] <= '9') return 1;
    }
    return 0;
}

/* The running image's initialized data sections (no code). */
static int image_has_oc_version(HMODULE m) {
    const unsigned char* base = (const unsigned char*)m;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    const IMAGE_NT_HEADERS* nt;
    const IMAGE_SECTION_HEADER* s;
    WORD i;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    s = IMAGE_FIRST_SECTION(nt);
    for (i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
        const DWORD ch = s->Characteristics;
        if (!(ch & IMAGE_SCN_CNT_INITIALIZED_DATA) || (ch & IMAGE_SCN_MEM_EXECUTE) || !(ch & IMAGE_SCN_MEM_READ)) continue;
        if (bytes_have_oc_version(base + s->VirtualAddress, s->Misc.VirtualSize < s->SizeOfRawData ? s->Misc.VirtualSize : s->SizeOfRawData))
            return 1;
    }
    return 0;
}

static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static int g_oc1;
static char g_version[128];

static BOOL CALLBACK host_once(PINIT_ONCE o, PVOID p, PVOID* c) {
    HMODULE exe = GetModuleHandleW(NULL);
    char pv[128];
    (void)o; (void)p; (void)c;
    pv[0] = 0;
    module_version(exe, L"FileVersion", g_version, sizeof g_version);
    if (g_version[0]) {
        g_oc1 = ht_hostinfo_version_keeps_shaders(g_version);
    } else {
        module_version(exe, L"ProductVersion", pv, sizeof pv);
        g_oc1 = pv[0] ? ht_hostinfo_version_keeps_shaders(pv) : image_has_oc_version(exe);
    }
    return TRUE;
}

int ht_host_is_oc1(void) {
    InitOnceExecuteOnce(&g_once, host_once, NULL, NULL);
    return g_oc1;
}

size_t ht_host_version(char* buf, size_t n) {
    size_t l;
    InitOnceExecuteOnce(&g_once, host_once, NULL, NULL);
    if (!buf || !n) return 0;
    l = strlen(g_version);
    if (l >= n) l = n - 1;
    memcpy(buf, g_version, l);
    buf[l] = 0;
    return l;
}

size_t ht_hostinfo_file_version(const wchar_t* exe_path, char* buf, size_t n) {
    HMODULE m;
    size_t l;
    if (!buf || !n) return 0;
    buf[0] = 0;
    m = LoadLibraryExW(exe_path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!m) return 0;
    l = module_version(m, L"FileVersion", buf, n);
    FreeLibrary(m);
    return l;
}

int ht_hostinfo_file_is_oc1(const wchar_t* exe_path) {
    char a[128], b[128];
    HMODULE m = LoadLibraryExW(exe_path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    int r = 0;
    a[0] = b[0] = 0;
    if (m) {
        module_version(m, L"FileVersion", a, sizeof a);
        if (!a[0]) module_version(m, L"ProductVersion", b, sizeof b);
        r = a[0] ? ht_hostinfo_version_keeps_shaders(a) : ht_hostinfo_version_keeps_shaders(b);
        FreeLibrary(m);
    }
    if (!r && !a[0] && !b[0]) { /* no version resource: the file's bytes */
        HANDLE f = CreateFileW(exe_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        static unsigned char chunk[1 << 20];
        DWORD got = 0;
        size_t keep = 0;
        if (f == INVALID_HANDLE_VALUE) return 0;
        while (!r && ReadFile(f, chunk + keep, (DWORD)(sizeof chunk - keep), &got, NULL) && got) {
            const size_t have = keep + got;
            r = bytes_have_oc_version(chunk, have);
            keep = have >= 72 ? 72 : have; /* a token across the chunk edge */
            memmove(chunk, chunk + have - keep, keep);
        }
        CloseHandle(f);
    }
    return r;
}
