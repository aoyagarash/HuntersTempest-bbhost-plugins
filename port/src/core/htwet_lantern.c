/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_lantern.c - HTL-1: Lantern Engine (bb-probe.exe) support for the shadPS4 port's version.dll. See htwet_lantern.h.
 * C only, no exceptions; bounded reads of SPIR-V; files only under the folders named in the header; no game memory here. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "htwet_lantern.h"
#include "htwet_spv.h"
#include "htwet_patch.h"
#include "htwet_epatch.h"
#include "htwet_vmark.h" /* HTL-DRY: HTV_MARK_HASH */
#include "htwet_pomrev.h" /* r2: Lantern's POM edit reverted (C2) */
#include "htwet_cldist.h" /* HT 2.0.1: Lantern's NVIDIA clip-distance emulation named as shadPS4's (htcl_fs decides) */

#ifndef HTL_LANTERN_EXES
#define HTL_LANTERN_EXES L"bb-probe.exe" /* test builds may give another list (";" separated) with /DHTL_LANTERN_EXES=... */
#endif

static volatile LONG g_mode;
static wchar_t g_exe_dir[1024];
static wchar_t g_override[1024];
static int g_verbose = 1;
static HtlLogFn g_log;

void htl_set_mode(int lantern) { InterlockedExchange(&g_mode, lantern ? 1 : 0); }
int htl_mode(void) { return g_mode != 0; }

static void logf_(const char* fmt, ...)
{
    char b[1400];
    va_list ap;
    if (!g_log) return;
    va_start(ap, fmt);
    _vsnprintf_s(b, sizeof b, _TRUNCATE, fmt, ap);
    va_end(ap);
    g_log(b);
}

/* ---------------------------------------------------------------- small wide-string helpers (no allocation) */
static int wl(const wchar_t* s) { int n = 0; while (s && s[n]) n++; return n; }
static wchar_t wlow(wchar_t c) { return (c >= L'A' && c <= L'Z') ? (wchar_t)(c + 32) : c; }
static int wcat2(wchar_t* o, int cap, const wchar_t* a, const wchar_t* b)
{
    int na = wl(a), nb = wl(b), i;
    if (na + nb + 1 > cap) { if (cap > 0) o[0] = 0; return 0; }
    for (i = 0; i < na; i++) o[i] = a[i];
    for (i = 0; i < nb; i++) o[na + i] = b[i];
    o[na + nb] = 0;
    return 1;
}
static int file_exists(const wchar_t* p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static int dir_exists(const wchar_t* p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
static void w2a(const wchar_t* w, char* o, int cap)
{
    o[0] = 0;
    if (!w || cap <= 0) return;
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, o, cap, NULL, NULL) <= 0) o[0] = 0;
    o[cap - 1] = 0;
}
static void put(char* o, int cap, const char* s) { if (o && cap > 0) strncpy_s(o, (size_t)cap, s, _TRUNCATE); }

/* ---------------------------------------------------------------- 1. host gate */
static int name_in_list(const wchar_t* name, const wchar_t* list) /* ";" separated, case-insensitive */
{
    int i = 0, n = wl(name);
    while (list[i]) {
        int j = 0;
        while (list[i + j] && list[i + j] != L';') j++;
        if (j == n) {
            int k, same = 1;
            for (k = 0; k < n; k++)
                if (wlow(list[i + k]) != wlow(name[k])) { same = 0; break; }
            if (same) return 1;
        }
        i += j;
        if (list[i] == L';') i++;
    }
    return 0;
}

static int lantern_markers(const wchar_t* exe_dir, char* why, int cap)
{
    wchar_t p[1100];
    if (wcat2(p, 1100, exe_dir, L"\\content.bin") && file_exists(p)) { put(why, cap, "content.bin beside the exe"); return 1; }
    if (wcat2(p, 1100, exe_dir, L"\\..\\lantern.default.ini") && file_exists(p)) { put(why, cap, "..\\lantern.default.ini"); return 1; }
    if (wcat2(p, 1100, exe_dir, L"\\..\\..\\lantern.ini") && file_exists(p)) { put(why, cap, "..\\..\\lantern.ini"); return 1; }
    put(why, cap, "no Lantern files (content.bin, ..\\lantern.default.ini, ..\\..\\lantern.ini)");
    return 0;
}

int htl_host_of(const wchar_t* exe_path, char* why, int cap)
{
    static wchar_t dir[1024];
    const wchar_t* base;
    int i, b = 0, n;
    char mw[160];
    if (why && cap > 0) why[0] = 0;
    if (!exe_path) return HTL_HOST_NONE;
    for (i = 0; exe_path[i]; i++)
        if (exe_path[i] == L'\\' || exe_path[i] == L'/') b = i + 1;
    base = exe_path + b;
    n = b > 0 ? b - 1 : 0;
    if (n >= 1024) return HTL_HOST_NONE;
    for (i = 0; i < n; i++) dir[i] = exe_path[i];
    dir[n] = 0;
    if (name_in_list(base, L"shadps4.exe")) { put(why, cap, "shadPS4.exe"); return HTL_HOST_SHADPS4; }
    if (name_in_list(base, L"ht_e2e_host.exe")) {
        if (lantern_markers(dir, mw, (int)sizeof mw)) {
            _snprintf_s(why, (size_t)cap, _TRUNCATE, "ht_e2e_host.exe with Lantern files (%s): the Lantern test host", mw);
            return HTL_HOST_LANTERN;
        }
        put(why, cap, "ht_e2e_host.exe (shadPS4 test host)");
        return HTL_HOST_SHADPS4;
    }
    if (name_in_list(base, HTL_LANTERN_EXES)) {
        if (lantern_markers(dir, mw, (int)sizeof mw)) {
            _snprintf_s(why, (size_t)cap, _TRUNCATE, "Lantern Engine (%s)", mw);
            return HTL_HOST_LANTERN;
        }
        _snprintf_s(why, (size_t)cap, _TRUNCATE, "a Lantern exe name without Lantern files (%s): passive", mw);
        return HTL_HOST_NONE;
    }
    put(why, cap, "another program: passive");
    return HTL_HOST_NONE;
}

/* ---------------------------------------------------------------- 2. configuration */
void htl_cfg(const wchar_t* exe_dir, const wchar_t* override_dir, int verbose, HtlLogFn log)
{
    g_exe_dir[0] = 0;
    g_override[0] = 0;
    if (exe_dir) wcsncpy_s(g_exe_dir, 1024, exe_dir, _TRUNCATE);
    if (override_dir) wcsncpy_s(g_override, 1024, override_dir, _TRUNCATE);
    g_verbose = verbose;
    g_log = log;
}

/* ---------------------------------------------------------------- 3. cache folder */
static int spv_name(const wchar_t* n, uint64_t* hash) /* "0x" + 16 hex + "_" + digits + ".spv" */
{
    uint64_t h = 0;
    int i;
    if (n[0] != L'0' || (n[1] != L'x' && n[1] != L'X')) return 0;
    for (i = 2; i < 18; i++) {
        wchar_t c = wlow(n[i]);
        if (c >= L'0' && c <= L'9') h = h * 16 + (uint64_t)(c - L'0');
        else if (c >= L'a' && c <= L'f') h = h * 16 + (uint64_t)(c - L'a' + 10);
        else return 0;
    }
    if (n[18] != L'_' || !(n[19] >= L'0' && n[19] <= L'9')) return 0;
    for (i = 19; n[i] >= L'0' && n[i] <= L'9'; i++) {}
    if (wlow(n[i]) != L'.' || wlow(n[i + 1]) != L's' || wlow(n[i + 2]) != L'p' || wlow(n[i + 3]) != L'v' || n[i + 4]) return 0;
    *hash = h;
    return 1;
}

static int count_spv(const wchar_t* dir)
{
    wchar_t pat[1100];
    WIN32_FIND_DATAW fd;
    HANDLE f;
    int n = 0;
    uint64_t h;
    if (!wcat2(pat, 1100, dir, L"\\0x*.spv")) return 0;
    f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && spv_name(fd.cFileName, &h)) n++;
    } while (FindNextFileW(f, &fd) && n < 1000000);
    FindClose(f);
    return n;
}

/* <user>\cache\CUSA03173, else the <user>\cache\CUSA* folder with the most .spv files */
static int pick_cache(const wchar_t* user, wchar_t* out, int cap)
{
    wchar_t c[1100], pat[1100], best[1100];
    WIN32_FIND_DATAW fd;
    HANDLE f;
    int n, bn = 0;
    if (!user || !user[0] || !wcat2(c, 1100, user, L"\\cache")) return 0;
    if (wcat2(pat, 1100, c, L"\\CUSA03173") && (n = count_spv(pat)) > 0) { wcsncpy_s(out, (size_t)cap, pat, _TRUNCATE); return n; }
    best[0] = 0;
    if (!wcat2(pat, 1100, c, L"\\CUSA*")) return 0;
    f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return 0;
    do {
        wchar_t d[1100], tail[300];
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        tail[0] = L'\\';
        wcsncpy_s(tail + 1, 299, fd.cFileName, _TRUNCATE);
        if (!wcat2(d, 1100, c, tail)) continue;
        n = count_spv(d);
        if (n > bn) { bn = n; wcsncpy_s(best, 1100, d, _TRUNCATE); }
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    if (bn > 0) wcsncpy_s(out, (size_t)cap, best, _TRUNCATE);
    return bn;
}

/* the value after "--user" in a command line (quotes allowed) */
static int arg_user(const wchar_t* cl, wchar_t* out, int cap)
{
    int i = 0, want = 0;
    if (!cl) return 0;
    for (;;) {
        wchar_t tok[1024];
        int t = 0, q = 0;
        while (cl[i] == L' ' || cl[i] == L'\t') i++;
        if (!cl[i]) break;
        while (cl[i] && (q || (cl[i] != L' ' && cl[i] != L'\t'))) {
            if (cl[i] == L'"') q = !q;
            else if (t < 1023) tok[t++] = cl[i];
            i++;
        }
        tok[t] = 0;
        if (want) { wcsncpy_s(out, (size_t)cap, tok, _TRUNCATE); return t > 0; }
        if (!wcscmp(tok, L"--user")) want = 1;
    }
    return 0;
}

int htl_cache_resolve(const wchar_t* exe_dir, const wchar_t* override_dir, const wchar_t* cmdline, wchar_t* out, int cap, char* src, int srccap)
{
    wchar_t u[1100];
    int n;
    out[0] = 0;
    put(src, srccap, "none");
    if (override_dir && override_dir[0]) {
        if ((n = count_spv(override_dir)) > 0) { wcsncpy_s(out, (size_t)cap, override_dir, _TRUNCATE); put(src, srccap, "htwet.ini lantern_cache_dir"); return n; }
        if ((n = pick_cache(override_dir, out, cap)) > 0) { put(src, srccap, "htwet.ini lantern_cache_dir (as the user folder)"); return n; }
    }
    if (GetEnvironmentVariableW(L"BB_GPU_USER_DIR", u, 1100) - 1u < 1099u && (n = pick_cache(u, out, cap)) > 0) {
        put(src, srccap, "BB_GPU_USER_DIR");
        return n;
    }
    if (arg_user(cmdline ? cmdline : GetCommandLineW(), u, 1100) && (n = pick_cache(u, out, cap)) > 0) {
        put(src, srccap, "--user on the command line");
        return n;
    }
    if (GetEnvironmentVariableW(L"BB_USER_DIR", u, 1100) - 1u < 1099u && (n = pick_cache(u, out, cap)) > 0) {
        put(src, srccap, "BB_USER_DIR");
        return n;
    }
    if (exe_dir && exe_dir[0] && wcat2(u, 1100, exe_dir, L"\\..\\..\\user") && (n = pick_cache(u, out, cap)) > 0) {
        put(src, srccap, "default <exe folder>\\..\\..\\user");
        return n;
    }
    out[0] = 0;
    return 0;
}

/* ---------------------------------------------------------------- 4. tables */
#define AMBIG 0xffffffffffffffffull
typedef struct M1E { uint64_t key, val; } M1E;
typedef struct M2E { uint64_t key, val; uint32_t wmin, wmax; } M2E;
static M1E* g_m1;
static M2E* g_m2;
static unsigned char *g_m1u, *g_m2u;
static uint32_t g_m1cap, g_m2cap;
static int g_table_ok;
static HtlTableInfo g_ti;

static int is_target(uint64_t h) { return h == 0x3eaa5555u || h == 0xbc03d90cu || ((h >> 32) == 0 && htp_floor_index((uint32_t)h) >= 0) || hte_family(h) >= 0; }
static volatile LONG g_vs_on; /* HTL-DRY */
void htl_set_vs(int on) { InterlockedExchange(&g_vs_on, on ? 1 : 0); } /* HTL-DRY */

static void m1_put(uint64_t k, uint64_t v)
{
    uint32_t i = (uint32_t)(k ^ (k >> 29)) & (g_m1cap - 1u);
    while (g_m1u[i]) {
        if (g_m1[i].key == k) {
            if (g_m1[i].val != v && g_m1[i].val != AMBIG) { g_m1[i].val = AMBIG; g_ti.m1_ambiguous++; }
            return;
        }
        i = (i + 1u) & (g_m1cap - 1u);
    }
    g_m1u[i] = 1;
    g_m1[i].key = k;
    g_m1[i].val = v;
    g_ti.m1_entries++;
}
static int m1_get(uint64_t k, uint64_t* v)
{
    uint32_t i;
    if (!g_m1) return 0;
    i = (uint32_t)(k ^ (k >> 29)) & (g_m1cap - 1u);
    while (g_m1u[i]) {
        if (g_m1[i].key == k) { *v = g_m1[i].val; return 1; }
        i = (i + 1u) & (g_m1cap - 1u);
    }
    return 0;
}
static void m2_put(uint64_t k, uint64_t v, uint32_t w)
{
    uint32_t i = (uint32_t)(k ^ (k >> 31)) & (g_m2cap - 1u);
    while (g_m2u[i]) {
        if (g_m2[i].key == k) {
            if (g_m2[i].val != v && g_m2[i].val != AMBIG) { g_m2[i].val = AMBIG; g_ti.m2_ambiguous++; }
            if (w < g_m2[i].wmin) g_m2[i].wmin = w;
            if (w > g_m2[i].wmax) g_m2[i].wmax = w;
            return;
        }
        i = (i + 1u) & (g_m2cap - 1u);
    }
    g_m2u[i] = 1;
    g_m2[i].key = k;
    g_m2[i].val = v;
    g_m2[i].wmin = g_m2[i].wmax = w;
    g_ti.m2_entries++;
}
static const M2E* m2_get(uint64_t k)
{
    uint32_t i;
    if (!g_m2) return NULL;
    i = (uint32_t)(k ^ (k >> 31)) & (g_m2cap - 1u);
    while (g_m2u[i]) {
        if (g_m2[i].key == k) return &g_m2[i];
        i = (i + 1u) & (g_m2cap - 1u);
    }
    return NULL;
}

static int cmp_u64(const void* a, const void* b)
{
    const uint64_t x = *(const uint64_t*)a, y = *(const uint64_t*)b;
    return x < y ? -1 : x > y;
}

/* matcher.py sig(): (first OpEntryPoint model, set of (is_f32, value) of the 32-bit OpConstants, counts of the sample / fetch ops) */
uint64_t htl_sig(const uint32_t* w, size_t n)
{
    static const uint32_t SOP[8] = {87, 88, 89, 90, 95, 96, 97, 98};
    uint32_t cnt[8] = {0, 0, 0, 0, 0, 0, 0, 0}, em = 0xffffffffu, f32[16];
    int nf = 0, k;
    size_t i = 5, nc = 0, cap, u, j;
    uint64_t* cs;
    uint64_t h = 1469598103934665603ull;
    if (!w || n < 6 || w[0] != 0x07230203u) return 0;
    cap = n / 4u + 1u;
    cs = (uint64_t*)HeapAlloc(GetProcessHeap(), 0, cap * 8u);
    if (!cs) return 0;
    while (i < n) {
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        if (!wc || wc > n - i) { HeapFree(GetProcessHeap(), 0, cs); return 0; }
        if (op == 15u && em == 0xffffffffu && wc >= 2) em = w[i + 1];
        else if (op == 22u && wc >= 3 && w[i + 2] == 32u) { if (nf < 16) f32[nf++] = w[i + 1]; }
        else if (op == 43u && wc == 4u && nc < cap) {
            int isf = 0;
            for (k = 0; k < nf; k++)
                if (f32[k] == w[i + 1]) isf = 1;
            cs[nc++] = ((uint64_t)isf << 32) | w[i + 3];
        } else {
            for (k = 0; k < 8; k++)
                if (op == SOP[k]) cnt[k]++;
        }
        i += wc;
    }
    qsort(cs, nc, 8, cmp_u64);
    for (u = 0, j = 0; j < nc; j++)
        if (!u || cs[u - 1] != cs[j]) cs[u++] = cs[j];
#define MIX(x) do { h ^= (uint64_t)(x); h *= 1099511628211ull; } while (0)
    MIX(em);
    MIX(u);
    for (j = 0; j < u; j++) { MIX(cs[j] >> 32); MIX(cs[j] & 0xffffffffu); }
    for (k = 0; k < 8; k++) MIX(cnt[k]);
#undef MIX
    HeapFree(GetProcessHeap(), 0, cs);
    return h ? h : 1;
}

void htl_table_free(void)
{
    if (g_m1) HeapFree(GetProcessHeap(), 0, g_m1);
    if (g_m2) HeapFree(GetProcessHeap(), 0, g_m2);
    if (g_m1u) HeapFree(GetProcessHeap(), 0, g_m1u);
    if (g_m2u) HeapFree(GetProcessHeap(), 0, g_m2u);
    g_m1 = NULL; g_m2 = NULL; g_m1u = NULL; g_m2u = NULL;
    g_m1cap = g_m2cap = 0;
    g_table_ok = 0;
}

int htl_table_build(const wchar_t* dir, HtlTableInfo* info)
{
    wchar_t pat[1100];
    WIN32_FIND_DATAW fd;
    HANDLE f;
    LARGE_INTEGER t0, t1, fq;
    uint32_t* buf = NULL;
    size_t bufcap = 0;
    int nfiles = 0;
    uint32_t cap = 64;
    htl_table_free();
    memset(&g_ti, 0, sizeof g_ti);
    QueryPerformanceCounter(&t0);
    if (!dir || !dir[0] || !(nfiles = count_spv(dir))) { if (info) *info = g_ti; return 0; }
    if (nfiles > 200000) nfiles = 200000;
    while (cap < (uint32_t)nfiles * 2u + 16u) cap <<= 1;
    g_m1 = (M1E*)HeapAlloc(GetProcessHeap(), 0, (size_t)cap * sizeof(M1E));
    g_m2 = (M2E*)HeapAlloc(GetProcessHeap(), 0, (size_t)cap * sizeof(M2E));
    g_m1u = (unsigned char*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cap);
    g_m2u = (unsigned char*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cap);
    if (!g_m1 || !g_m2 || !g_m1u || !g_m2u) { htl_table_free(); if (info) *info = g_ti; return 0; }
    g_m1cap = g_m2cap = cap;
    wcat2(pat, 1100, dir, L"\\0x*.spv");
    f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) { htl_table_free(); if (info) *info = g_ti; return 0; }
    do {
        uint64_t h;
        wchar_t p[1400], tail[300];
        HANDLE fh;
        DWORD sz = fd.nFileSizeLow, got = 0;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !spv_name(fd.cFileName, &h)) continue;
        if (g_ti.files >= nfiles) break;
        if (fd.nFileSizeHigh || sz < 24u || (sz & 3u) || sz > SPV_MAX_BYTES || g_ti.bytes + sz > 512ull * 1024u * 1024u) { g_ti.read_fail++; continue; }
        tail[0] = L'\\';
        wcsncpy_s(tail + 1, 299, fd.cFileName, _TRUNCATE);
        if (!wcat2(p, 1400, dir, tail)) { g_ti.read_fail++; continue; }
        if (sz > bufcap) {
            if (buf) HeapFree(GetProcessHeap(), 0, buf);
            bufcap = sz < 262144u ? 262144u : sz;
            buf = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, bufcap);
            if (!buf) { bufcap = 0; g_ti.read_fail++; continue; }
        }
        fh = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (fh == INVALID_HANDLE_VALUE) { g_ti.read_fail++; continue; }
        if (!ReadFile(fh, buf, sz, &got, NULL) || got != sz) { CloseHandle(fh); g_ti.read_fail++; continue; }
        CloseHandle(fh);
        if (buf[0] != 0x07230203u) { g_ti.read_fail++; continue; }
        g_ti.files++;
        g_ti.bytes += sz;
        if (is_target(h)) g_ti.targets++;
        m1_put(spv_fnv1a64(buf, sz / 4u), h);
        {
            const uint64_t s = htl_sig(buf, sz / 4u);
            if (s) m2_put(s, h, sz / 4u);
        }
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    if (buf) HeapFree(GetProcessHeap(), 0, buf);
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&fq);
    g_ti.ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)fq.QuadPart;
    g_table_ok = g_ti.files > 0;
    if (info) *info = g_ti;
    return g_table_ok;
}

int htl_identify(const uint32_t* code, size_t words, int allow_m2, uint64_t* hash, int* via)
{
    uint64_t v = 0;
    *hash = 0;
    *via = HTL_VIA_NONE;
    if (!g_table_ok || !code || words < 6) return 0;
    if (m1_get(spv_fnv1a64(code, words), &v)) {
        if (v == AMBIG) return 0;
        *hash = v;
        *via = HTL_VIA_M1;
        return 1;
    }
    if (allow_m2) {
        const uint64_t s = htl_sig(code, words);
        const M2E* e = s ? m2_get(s) : NULL;
        if (e && e->val != AMBIG && is_target(e->val) && words + (size_t)e->wmin / 20u >= e->wmin && words <= (size_t)e->wmax + e->wmax / 20u) {
            *hash = e->val;
            *via = HTL_VIA_M2;
            return 1;
        }
    }
    return 0;
}

/* ---------------------------------------------------------------- 5. normaliser (normalize.py, byte for byte) */
static size_t enc_str(uint32_t* o, const char* s) /* the words of a NUL-terminated, zero-padded literal */
{
    size_t n = strlen(s) + 1, w = (n + 3) / 4, i;
    unsigned char* b = (unsigned char*)o;
    for (i = 0; i < w * 4; i++) b[i] = (unsigned char)(i < n - 1 ? s[i] : 0);
    return w;
}
typedef struct Var { uint32_t id, sc, ty; } Var;
typedef struct Key3 { uint32_t a, b, c; } Key3;
static int cmp_k3(const void* x, const void* y)
{
    const Key3* p = (const Key3*)x;
    const Key3* q = (const Key3*)y;
    if (p->a != q->a) return p->a < q->a ? -1 : 1;
    if (p->b != q->b) return p->b < q->b ? -1 : 1;
    return 0;
}

/* HT 2.0.1: Lantern's NVIDIA clip-distance emulation (its lifter, NVIDIA driver only: an unnamed float4 Input at Location 0 read only by
 * four discards = OpDemoteToHelperInvocation at the top of the entry block, the game's inputs one Location up) is the same shape as
 * shadPS4's (htwet_cldist.h). A copy whose candidate is named "cldist_attr0" is kept only when htcl_fs, the patchers' own detector,
 * recognises it on that copy: then the r2 F5 path handles it. 1 = recognised. */
static int clip_named_ok(const uint32_t* o, size_t on, uint32_t clip)
{
    size_t i, fn = 0;
    uint32_t v = 0, reg = 0;
    if (on < 6 || on > 0xffffffffu) return 0;
    for (i = 5; i < on;) {
        const uint32_t wc = o[i] >> 16, op = o[i] & 0xffffu;
        if (!wc || wc > on - i) return 0;
        if (op == 54u && !fn) fn = i;
        else if (op == 248u && fn) return htcl_fs(o, (uint32_t)on, (uint32_t)i, &v, &reg, NULL, 0) == 1 && v == clip;
        i += wc;
    }
    return 0;
}

/* HT 2.0.1: the VS twin of clip_named_ok: the named copy is kept only when htcl_vs (the F5 detector htv_mark_ex uses) recognises it. */
static int vclip_named_ok(const uint32_t* o, size_t on, uint32_t vclip)
{
    uint32_t v = 0;
    if (on < 6 || on > 0xffffffffu) return 0;
    return htcl_vs(o, (uint32_t)on, &v, NULL, 0) == 1 && v == vclip;
}

/* HT 2.0.1: the dry-mark VS (HTV_MARK_HASH) in Lantern's NVIDIA clip-distance emulation (lift_stage.cpp 0.9.42 StoreClipDistance :484-498,
 * ExportAttr :571): an unnamed float4 Output at Location 0 with no initializer and no other decoration, written only through
 * OpAccessChain(that output, constant 0..3) + one OpStore of a computed value each (never read, never a constant: the game's own
 * out_attr0 always stores the literal 0.0 into .w, so its plain form never matches), at most one pointer per component; the game's
 * outputs one Location up (exactly one float4 Output at Location 1 = out_attr0). V = the one Output at Location 0. 1 = that shape. */
static int vs_clip_shape(const uint32_t* w, size_t n, uint32_t bound, uint32_t V)
{
    HANDLE hp = GetProcessHeap();
    uint32_t* def = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (size_t)bound * 4u);
    uint32_t ac[4], comp_seen = 0, nac = 0, nst[4] = {0, 0, 0, 0}, nd = 0, fn = 0, k;
    size_t i;
    int ok = 0;
    if (!def) return 0;
    for (i = 5; i < n;) { /* word offsets of the types, constants, undefs and variables */
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        if (!wc || wc > n - i) goto done;
        if (op >= 19u && op <= 39u && wc >= 2 && w[i + 1] < bound) def[w[i + 1]] = (uint32_t)i;
        if ((op == 1u || (op >= 41u && op <= 52u) || op == 59u) && wc >= 3 && w[i + 2] < bound) def[w[i + 2]] = (uint32_t)i;
        i += wc;
    }
    { /* V: OpVariable %ptr Output, no initializer; %ptr = Output pointer to a float4 */
        const uint32_t vd = V < bound ? def[V] : 0u;
        const uint32_t* pt;
        const uint32_t* vt;
        const uint32_t* ft;
        if (!vd || (w[vd] & 0xffffu) != 59u || (w[vd] >> 16) != 4u || w[vd + 3] != 3u) goto done;
        pt = w[vd + 1] < bound && def[w[vd + 1]] ? w + def[w[vd + 1]] : NULL;
        if (!pt || (pt[0] & 0xffffu) != 32u || (pt[0] >> 16) != 4u || pt[2] != 3u) goto done;
        vt = pt[3] < bound && def[pt[3]] ? w + def[pt[3]] : NULL;
        if (!vt || (vt[0] & 0xffffu) != 23u || (vt[0] >> 16) != 4u || vt[3] != 4u) goto done;
        ft = vt[2] < bound && def[vt[2]] ? w + def[vt[2]] : NULL;
        if (!ft || (ft[0] & 0xffffu) != 22u || (ft[0] >> 16) != 3u || ft[2] != 32u) goto done;
    }
    for (i = 5; i < n; i += w[i] >> 16) { /* every use of V */
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        uint32_t j;
        if (op == 54u && !fn) fn = (uint32_t)i;
        if (op == 5u || op == 15u || (size_t)def[V] == i) continue; /* OpName / OpEntryPoint interface / its definition */
        if ((op == 71u || op == 332u || op == 5632u || op == 72u) && wc >= 2 && w[i + 1] == V) {
            nd += (op == 71u && wc == 4u && w[i + 2] == 30u && w[i + 3] == 0u) ? 1u : 2u; /* Location 0 alone */
            continue;
        }
        for (j = 1; j < wc; j++) {
            const uint32_t* c;
            uint32_t cv;
            if (w[i + j] != V) continue;
            if (op != 65u || wc != 5u || j != 3u || !fn || nac >= 4u) goto done; /* only OpAccessChain %p V %k in the function */
            c = w[i + 4] < bound && def[w[i + 4]] ? w + def[w[i + 4]] : NULL;
            if (!c || (c[0] & 0xffffu) != 43u || (c[0] >> 16) != 4u) goto done; /* the component is an OpConstant ... */
            {
                const uint32_t* it = c[1] < bound && def[c[1]] ? w + def[c[1]] : NULL;
                if (!it || (it[0] & 0xffffu) != 21u || it[2] != 32u) goto done; /* ... of a 32-bit integer type */
            }
            cv = c[3];
            if (cv > 3u || (comp_seen & (1u << cv))) goto done; /* 0..3, one pointer per component */
            {
                const uint32_t* pt = w[i + 1] < bound && def[w[i + 1]] ? w + def[w[i + 1]] : NULL;
                const uint32_t* ft = pt && (pt[0] & 0xffffu) == 32u && (pt[0] >> 16) == 4u && pt[2] == 3u && pt[3] < bound && def[pt[3]] ? w + def[pt[3]] : NULL;
                if (!ft || (ft[0] & 0xffffu) != 22u || ft[2] != 32u) goto done; /* an Output float pointer */
            }
            comp_seen |= 1u << cv;
            ac[nac++] = w[i + 2];
        }
    }
    if (nd != 1u || !nac) goto done;
    for (i = 5; i < n; i += w[i] >> 16) { /* every use of the pointers: one OpStore each, of a computed value */
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        uint32_t j;
        if (op == 5u) continue;
        for (j = 1; j < wc; j++)
            for (k = 0; k < nac; k++) {
                if (w[i + j] != ac[k]) continue;
                if (op == 65u && j == 2u) continue; /* its own OpAccessChain */
                if (op != 62u || wc != 3u || j != 1u) goto done;
                {
                    const uint32_t v = w[i + 2], d = v < bound ? def[v] : 0u;
                    if (d && ((w[d] & 0xffffu) == 1u || ((w[d] & 0xffffu) >= 41u && (w[d] & 0xffffu) <= 52u) || (w[d] & 0xffffu) == 59u)) goto done;
                }
                nst[k]++;
            }
    }
    for (k = 0; k < nac; k++)
        if (nst[k] != 1u) goto done;
    ok = 1;
done:
    HeapFree(hp, 0, def);
    return ok;
}

int htl_normalize(const uint32_t* w, size_t n, uint64_t hash, uint32_t** out, size_t* out_words)
{
    HANDLE hp = GetProcessHeap();
    uint32_t bound, *loc = NULL, *bnd = NULL, *ptr = NULL, *tyop = NULL, *o = NULL, *names = NULL;
    Var* vars = NULL;
    Key3* srt = NULL;
    size_t i, nvar = 0, nret = 0, ocap, on = 0, nn = 0, namecap;
    long long last_cap = -1, last_em = -1, first_int = -1;
    int has_int64 = 0, has_u64 = 0, has_names = 0, ok = 0;
    uint32_t clip = 0, n_ep = 0, ep_model = 0xffffffffu; /* HT 2.0.1: the clip-emulation candidate (0 = none: today's naming) */
    uint32_t vclip = 0, vout0 = 0; /* HT 2.0.1: the dry-mark VS's clip-emulation output (0 = none: today's naming) and its out_attr0 */
    int cap_demote = 0;
    *out = NULL;
    *out_words = 0;
    if (!w || n < 6 || w[0] != 0x07230203u || w[3] < 2u || w[3] > 4u * 1024u * 1024u) return 0;
    bound = w[3];
    loc = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (size_t)bound * 4u);
    bnd = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (size_t)bound * 4u);
    ptr = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (size_t)bound * 4u);
    tyop = (uint32_t*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (size_t)bound * 4u);
    vars = (Var*)HeapAlloc(hp, 0, (n / 4u + 1u) * sizeof(Var));
    if (!loc || !bnd || !ptr || !tyop || !vars) goto done;
    /* pass 1: what normalize.py reads (loc / bind = the LAST decoration wins, as a dict) */
    for (i = 5; i < n;) {
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        if (!wc || wc > n - i) goto done;
        switch (op) {
        case 17:
            last_cap = (long long)i;
            if (wc >= 2 && w[i + 1] == 11u) has_int64 = 1;
            if (wc >= 2 && w[i + 1] == 5379u) cap_demote = 1; /* HT 2.0.1: DemoteToHelperInvocation */
            break;
        case 15: case 16: case 331:
            last_em = (long long)i;
            if (op == 15u && wc >= 2) { n_ep++; ep_model = w[i + 1]; } /* HT 2.0.1 */
            break;
        case 5: has_names = 1; break;
        case 21: if (first_int < 0) first_int = (long long)i; if (wc >= 3 && w[i + 2] == 64u) has_u64 = 1; break;
        case 71:
            if (wc >= 4 && w[i + 1] < bound) {
                if (w[i + 2] == 30u) loc[w[i + 1]] = w[i + 3] + 1u;
                else if (w[i + 2] == 33u) bnd[w[i + 1]] = w[i + 3] + 1u;
            }
            break;
        case 32: if (wc >= 4 && w[i + 1] < bound) ptr[w[i + 1]] = w[i + 3]; break;
        case 25: case 26: case 27: if (wc >= 2 && w[i + 1] < bound) tyop[w[i + 1]] = op; break;
        case 59:
            if (wc >= 4 && nvar < n / 4u + 1u) { vars[nvar].ty = w[i + 1]; vars[nvar].id = w[i + 2]; vars[nvar].sc = w[i + 3]; nvar++; }
            break;
        case 253: nret++; break;
        default: break;
        }
        i += wc;
    }
    if (last_cap < 0 || last_em < 0 || first_int < 0) goto done; /* normalize.py would stop here (max / min of nothing) */
    /* N2 names (only when the module has no OpName at all) */
    namecap = (nvar + 1u) * 8u;
    names = (uint32_t*)HeapAlloc(hp, 0, namecap * 4u);
    srt = (Key3*)HeapAlloc(hp, 0, (nvar + 1u) * sizeof(Key3));
    if (!names || !srt) goto done;
    if (!has_names && n_ep == 1u && ep_model == 4u && cap_demote) { /* HT 2.0.1: a fragment shader with demote: its one Input at Location 0 */
        size_t k, n0 = 0;
        for (k = 0; k < nvar; k++)
            if (vars[k].sc == 1u && vars[k].id < bound && loc[vars[k].id] == 1u) { clip = vars[k].id; n0++; }
        if (n0 != 1u) clip = 0;
    }
    if (!has_names && n_ep == 1u && ep_model == 0u && hash == (uint64_t)HTV_MARK_HASH) { /* HT 2.0.1: the dry-mark VS: its Location 0 / 1 outputs */
        size_t k, n0 = 0, n1 = 0;
        uint32_t c0 = 0, c1 = 0;
        for (k = 0; k < nvar; k++)
            if (vars[k].sc == 3u && vars[k].id < bound) {
                if (loc[vars[k].id] == 1u) { c0 = vars[k].id; n0++; }
                else if (loc[vars[k].id] == 2u) { c1 = vars[k].id; n1++; }
            }
        if (n0 == 1u && n1 == 1u && vs_clip_shape(w, n, bound, c0)) { vclip = c0; vout0 = c1; }
    }
retry: /* HT 2.0.1: once more with clip = 0 (today's naming) when htcl_fs does not recognise the named copy (HT 2.0.1: or htcl_vs, vclip = 0) */
    if (!has_names) {
        size_t k, m = 0, r;
        unsigned ri = 0; /* HT 2.0.1: the rank among the game's inputs (= r without a clip candidate) */
        char nm[32];
        for (k = 0; k < nvar; k++)
            if (vars[k].sc == 1u && vars[k].id < bound && loc[vars[k].id]) { srt[m].a = loc[vars[k].id] - 1u; srt[m].b = vars[k].id; srt[m].c = 0; m++; }
        qsort(srt, m, sizeof(Key3), cmp_k3);
        for (r = 0; r < m; r++) {
            size_t sw;
            if (clip && srt[r].b == clip) strcpy_s(nm, sizeof nm, "cldist_attr0"); /* HT 2.0.1 */
            else _snprintf_s(nm, sizeof nm, _TRUNCATE, "fs_in_attr%u", ri++);
            sw = enc_str(names + nn + 2, nm);
            names[nn] = ((uint32_t)(sw + 2u) << 16) | 5u;
            names[nn + 1] = srt[r].b;
            nn += sw + 2u;
        }
        if (vclip) { /* HT 2.0.1: shadPS4's names for the emulation output and the game's out_attr0 (htwet_vmark.c's r2 F5 path reads them) */
            size_t sw = enc_str(names + nn + 2, "cldist_attr0");
            names[nn] = ((uint32_t)(sw + 2u) << 16) | 5u;
            names[nn + 1] = vclip;
            nn += sw + 2u;
            sw = enc_str(names + nn + 2, "out_attr0");
            names[nn] = ((uint32_t)(sw + 2u) << 16) | 5u;
            names[nn + 1] = vout0;
            nn += sw + 2u;
        }
        for (k = 0, m = 0; k < nvar; k++)
            if (vars[k].sc == 0u) {
                const uint32_t pt = vars[k].ty, pointee = pt < bound ? ptr[pt] : 0u;
                srt[m].a = (vars[k].id < bound && bnd[vars[k].id]) ? bnd[vars[k].id] - 1u : 999u;
                srt[m].b = vars[k].id;
                srt[m].c = (pt < bound && ptr[pt] && pointee < bound) ? tyop[pointee] : 0u;
                m++;
            }
        qsort(srt, m, sizeof(Key3), cmp_k3);
        {
            unsigned ki = 0, ks = 0;
            for (r = 0; r < m; r++) {
                size_t sw;
                if (srt[r].c == 25u || srt[r].c == 27u) _snprintf_s(nm, sizeof nm, _TRUNCATE, "fs_img%u", ki++);
                else if (srt[r].c == 26u) _snprintf_s(nm, sizeof nm, _TRUNCATE, "fs_samp%u", ks++);
                else continue;
                sw = enc_str(names + nn + 2, nm);
                names[nn] = ((uint32_t)(sw + 2u) << 16) | 5u;
                names[nn + 1] = srt[r].b;
                nn += sw + 2u;
            }
        }
    }
    ocap = n + nret * 4u + nn + 32u;
    o = (uint32_t*)HeapAlloc(hp, 0, ocap * 4u);
    if (!o) goto done;
    memcpy(o, w, 5u * 4u);
    on = 5;
    for (i = 5; i < n;) {
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        if (op == 253u) { /* N4: ... OpBranch %new ; %new = OpLabel ; OpReturn */
            const uint32_t lab = bound++;
            o[on++] = (2u << 16) | 249u; o[on++] = lab;
            o[on++] = (2u << 16) | 248u; o[on++] = lab;
            o[on++] = (1u << 16) | 253u;
            i += wc;
            continue;
        }
        memcpy(o + on, w + i, (size_t)wc * 4u);
        on += wc;
        if ((long long)i == last_cap && !has_int64) { o[on++] = (2u << 16) | 17u; o[on++] = 11u; }               /* N3 */
        if ((long long)i == last_em) {                                                                           /* N1 + N2 */
            char s[24];
            size_t sw;
            _snprintf_s(s, sizeof s, _TRUNCATE, "0x%llx", (unsigned long long)hash);
            sw = enc_str(o + on + 2, s);
            o[on] = ((uint32_t)(sw + 2u) << 16) | 7u;
            o[on + 1] = bound++;
            on += sw + 2u;
            memcpy(o + on, names, nn * 4u);
            on += nn;
        }
        if ((long long)i == first_int && !has_u64) { o[on++] = (4u << 16) | 21u; o[on++] = bound++; o[on++] = 64u; o[on++] = 0u; } /* N3 */
        i += wc;
    }
    o[3] = bound;
    if ((clip && !clip_named_ok(o, on, clip)) || (vclip && !vclip_named_ok(o, on, vclip))) { /* HT 2.0.1: not the emulation: today's names */
        HeapFree(hp, 0, o);
        o = NULL;
        clip = 0;
        vclip = 0; /* HT 2.0.1 */
        vout0 = 0;
        nn = 0;
        on = 0;
        bound = w[3];
        goto retry;
    }
    *out = o;
    *out_words = on;
    o = NULL;
    ok = 1;
done:
    if (o) HeapFree(hp, 0, o);
    if (loc) HeapFree(hp, 0, loc);
    if (bnd) HeapFree(hp, 0, bnd);
    if (ptr) HeapFree(hp, 0, ptr);
    if (tyop) HeapFree(hp, 0, tyop);
    if (vars) HeapFree(hp, 0, vars);
    if (names) HeapFree(hp, 0, names);
    if (srt) HeapFree(hp, 0, srt);
    return ok;
}

void htl_free(uint32_t* p) { if (p) HeapFree(GetProcessHeap(), 0, p); }

/* ---------------------------------------------------------------- 6. vkCreateShaderModule step */
static INIT_ONCE g_build_once = INIT_ONCE_STATIC_INIT;
static volatile LONG g_n_calls, g_n_m1, g_n_m2, g_n_mk_same, g_n_mk_changed, g_n_unknown, g_n_normfail, g_n_notable;
static volatile LONG g_n_pom_plain, g_n_pom_plain_m1, g_n_pom_edit, g_n_pom_edit_m1, g_n_pom_other, g_n_pom_n4; /* r2 POM */
static SRWLOCK g_seen_lock = SRWLOCK_INIT;
static uint64_t g_seen[512];
static int g_nseen;
static wchar_t g_cache_dir[1100];

static int first_time(uint64_t h, int kind)
{
    int i, r = 1;
    const uint64_t k = h ^ ((uint64_t)kind << 60);
    AcquireSRWLockExclusive(&g_seen_lock);
    for (i = 0; i < g_nseen; i++)
        if (g_seen[i] == k) { r = 0; break; }
    if (r && g_nseen < 512) g_seen[g_nseen++] = k;
    ReleaseSRWLockExclusive(&g_seen_lock);
    return r;
}

static BOOL CALLBACK build_fn(PINIT_ONCE once, PVOID p, PVOID* ctx)
{
    char src[96], u[1200];
    int n;
    HtlTableInfo ti;
    (void)once; (void)p; (void)ctx;
    n = htl_cache_resolve(g_exe_dir, g_override, NULL, g_cache_dir, 1100, src, (int)sizeof src);
    if (n <= 0) {
        logf_("[lantern] " HTL_ID ": no Lantern cache folder with 0x*_*.spv files found (htwet.ini lantern_cache_dir, BB_GPU_USER_DIR, --user, "
              "BB_USER_DIR, <exe>\\..\\..\\user\\cache\\CUSA03173): no module is identified, every floor / enemy shader stays the game's this run");
        return TRUE;
    }
    w2a(g_cache_dir, u, (int)sizeof u);
    htl_table_build(g_cache_dir, &ti);
    logf_("[lantern] " HTL_ID ": cache %s (from %s): %d files (%.1f MB, %d unreadable), %d of the port's targets; M1 %d contents (%d ambiguous), "
          "M2 %d signatures (%d ambiguous); %.0f ms", u, src, ti.files, (double)ti.bytes / 1048576.0, ti.read_fail, ti.targets, ti.m1_entries,
          ti.m1_ambiguous, ti.m2_entries, ti.m2_ambiguous, ti.ms);
    return TRUE;
}

/* r2: perm 1 (Lantern's object-motion variant writes Location 7 in the OpReturn block): an N4-only copy (OpBranch %new ; %new =
 * OpLabel ; OpReturn, as htl_normalize's N4) so the floor patch can put its tail before the OpReturn. 1 = made, 0 = not needed,
 * -1 = needed but failed. */
static int pom_n4(const uint32_t* w, size_t n, uint32_t** out, size_t* out_words)
{
    size_t i, prev = 0, on = 0;
    uint32_t bound, loc7 = 0, *o, nret = 0;
    int need = 0, j;
    uint32_t l7[8], nl7 = 0;
    size_t cap;
    *out = NULL;
    *out_words = 0;
    if (n < 6 || w[3] < 2u || w[3] >= (1u << 22)) return -1;
    for (i = 5; i < n;) { /* the Location 7 outputs */
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        if (!wc || wc > n - i) return -1;
        if (op == 71u && wc == 4u && w[i + 2] == 30u && w[i + 3] == 7u && nl7 < 8) l7[nl7++] = w[i + 1];
        i += wc;
    }
    for (i = 5; i < n;) {
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        if (op == 59u && wc >= 4u && w[i + 3] == 3u)
            for (j = 0; j < (int)nl7; j++)
                if (l7[j] == w[i + 2]) loc7 = 1;
        if (op == 253u && prev && (w[prev] & 0xffffu) != 248u) need = 1;
        if (op == 253u) nret++;
        prev = i;
        i += wc;
    }
    if (!need || !loc7) return 0;
    bound = w[3];
    cap = n + 4u * (size_t)nret + 4u;
    o = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, cap * 4u);
    if (!o) return -1;
    memcpy(o, w, 20u);
    on = 5;
    for (i = 5; i < n;) {
        const uint32_t wc = w[i] >> 16, op = w[i] & 0xffffu;
        if (op == 253u) {
            const uint32_t lab = bound++;
            o[on++] = (2u << 16) | 249u; o[on++] = lab;
            o[on++] = (2u << 16) | 248u; o[on++] = lab;
            o[on++] = (1u << 16) | 253u;
            i += wc;
            continue;
        }
        memcpy(o + on, w + i, (size_t)wc * 4u);
        on += wc;
        i += wc;
    }
    o[3] = bound;
    *out = o;
    *out_words = on;
    return 1;
}

/* r2 (POM stage 1 + 2, C2): 053bbf3b / 08ccd4c7 in shadPS4's shape (OpString).
 *   plain (no mark of Lantern's parallax edit): HTL_PASS - the floor patch as in shadPS4 mode (this PC, Intel, GTX 10, RTX with
 *          the effect off in the old recompiler); "cache match" = byte-identical to its cache file
 *   Lantern-edited (htwet_pomrev.c recognised every part): HTL_USE with the reverted copy (the C2 look = shadPS4 / bbhost);
 *          "cache match" = the reverted copy is byte-identical to its cache file
 *   anything else: HTL_SKIP (untouched, the reason once per hash)
 * perm 1 (Location 7 in the OpReturn block): the N4-only copy of what the patcher reads (HTL_USE). */
int htl_pom_decide(const uint32_t* code, size_t words, uint64_t hash, uint32_t** out, size_t* out_words, int* via)
{
    uint64_t v = 0;
    HtPomRev pr;
    uint32_t* r = NULL;
    size_t rw = 0;
    uint32_t* n4 = NULL;
    size_t n4w = 0;
    int cls, cm, k;
    *out = NULL;
    *out_words = 0;
    *via = HTL_VIA_POM;
    cls = htpr_revert(code, words, &r, &rw, &pr);
    if (cls == HTPR_OTHER) {
        InterlockedIncrement(&g_n_pom_other);
        if (g_verbose >= 2 || first_time(hash, 5))
            logf_("[lantern] %08llx (OpString, POM floor: an unknown Lantern edit (%s)): untouched", (unsigned long long)hash, pr.why);
        return HTL_SKIP;
    }
    if (cls == HTPR_LANTERN) {
        cm = m1_get(spv_fnv1a64(r, rw), &v) && v == hash;
        InterlockedIncrement(&g_n_pom_edit);
        if (cm) InterlockedIncrement(&g_n_pom_edit_m1);
        if (g_verbose >= 2 || first_time(hash, 6))
            logf_("[lantern] %08llx (OpString, POM floor: Lantern's parallax edit recognised (jitter, %d phi operands, %d step, cavity on %d stores; "
                  "%d additions from id %u); %u -> %u words; reverted copy %s): the shadPS4-shape floor patch is used on the reverted copy",
                  (unsigned long long)hash, pr.phis, pr.steps, pr.cavity, pr.additions, pr.n0, pr.words_in, pr.words_out,
                  cm ? "= its cache file" : "has no cache file to confirm");
    } else {
        cm = m1_get(spv_fnv1a64(code, words), &v) && v == hash;
        InterlockedIncrement(&g_n_pom_plain);
        if (cm) InterlockedIncrement(&g_n_pom_plain_m1);
        if (g_verbose >= 2 || first_time(hash, 7))
            logf_("[lantern] %08llx (OpString, POM floor, plain recompiler output%s): the shadPS4-shape floor patch is used", (unsigned long long)hash,
                  cm ? ": byte-identical to its cache file" : ": no cache match");
    }
    k = pom_n4(r ? r : code, r ? rw : words, &n4, &n4w);
    if (k < 0) {
        htpr_free(r);
        InterlockedIncrement(&g_n_pom_other);
        if (first_time(hash, 8)) logf_("[lantern] %08llx (POM floor, Location 7 variant): the OpReturn split failed: untouched", (unsigned long long)hash);
        return HTL_SKIP;
    }
    if (k > 0) {
        htpr_free(r);
        InterlockedIncrement(&g_n_pom_n4);
        *out = n4;
        *out_words = n4w;
        return HTL_USE;
    }
    if (r) {
        *out = r;
        *out_words = rw;
        return HTL_USE;
    }
    return HTL_PASS;
}

int htl_prepare2(const uint32_t* code, size_t bytes, uint32_t** out, size_t* out_words, uint64_t* hash, int* via, uint64_t* m1_any) /* HTL-1A */
{
    SpvMarker mk;
    int rc;
    uint64_t h = 0, v = 0;
    const size_t words = bytes / 4u;
    if (m1_any) *m1_any = 0; /* HTL-1A */
    *out = NULL;
    *out_words = 0;
    *hash = 0;
    *via = HTL_VIA_NONE;
    if (!g_mode || !code || bytes < 24u || (bytes & 3u) || bytes > SPV_MAX_BYTES) return HTL_PASS;
    rc = spv_marker(code, bytes, &mk);
    if (rc == SPV_BAD) return HTL_PASS;
    InterlockedIncrement(&g_n_calls);
    InitOnceExecuteOnce(&g_build_once, build_fn, NULL, NULL);
    if (rc == SPV_MARKER) { /* shadPS4's recompiler (Lantern keeps it for POM / effects): only the cache's exact bytes */
        if (!is_target(mk.hash)) return HTL_PASS;
        *hash = mk.hash;
        if (!g_table_ok) { InterlockedIncrement(&g_n_notable); return HTL_SKIP; }
        if (htl_is_pom(mk.hash)) return htl_pom_decide(code, words, mk.hash, out, out_words, via); /* r2: the POM floors (stage 1 + 2) */
        if (m1_get(spv_fnv1a64(code, words), &v) && v == mk.hash) {
            /* w012L: byte-identical to its cache file, an OpString target other than the POM floors stays untouched (as before) */
            InterlockedIncrement(&g_n_mk_same);
            *via = HTL_VIA_M1;
            if (g_verbose >= 2 || first_time(mk.hash, 4))
                logf_("[lantern] %08llx (OpString, shadPS4 shape) is byte-identical to its cache file: untouched (w012L)", (unsigned long long)mk.hash);
            return HTL_SKIP;
        }
        if (InterlockedIncrement(&g_n_mk_changed) <= 8 || first_time(mk.hash, 3))
            logf_("[lantern] %08llx (OpString) is not byte-identical to its cache file (Lantern changed it after the cache: effects): "
                  "untouched", (unsigned long long)mk.hash);
        return HTL_SKIP;
    }
    if (!g_table_ok) return HTL_PASS;
    if (!htl_identify(code, words, 1, &h, via)) { InterlockedIncrement(&g_n_unknown); return HTL_PASS; }
    if (m1_any && *via == HTL_VIA_M1) *m1_any = h; /* HTL-1A: M1's answer, target or not */
    if (!is_target(h) && !(g_vs_on && h == (uint64_t)HTV_MARK_HASH && *via == HTL_VIA_M1)) { *via = HTL_VIA_NONE; return HTL_PASS; } /* HTL-DRY: + the VS by M1 */
    *hash = h;
    if (!htl_normalize(code, words, h, out, out_words)) {
        if (InterlockedIncrement(&g_n_normfail) <= 8)
            logf_("[lantern] %08llx: the module could not be normalised (unexpected layout): untouched", (unsigned long long)h);
        *via = HTL_VIA_NONE;
        return HTL_PASS;
    }
    InterlockedIncrement(*via == HTL_VIA_M1 ? &g_n_m1 : &g_n_m2);
    if (g_verbose >= 2 || first_time(h, *via))
        logf_("[lantern] %08llx identified by %s (%u words -> %u normalised for the patchers; the app's bytes stay the kept original)",
              (unsigned long long)h, *via == HTL_VIA_M1 ? "M1 exact content" : "M2 signature", (unsigned)words, (unsigned)*out_words);
    return HTL_USE;
}

int htl_prepare(const uint32_t* code, size_t bytes, uint32_t** out, size_t* out_words, uint64_t* hash, int* via) /* HTL-1A: = w012L */
{
    return htl_prepare2(code, bytes, out, out_words, hash, via, NULL);
}

/* HTL-1A (w013L): Lantern's module names */
int htl_is_target(uint64_t h) { return is_target(h); }
int htl_is_pom(uint64_t h) { return (h >> 32) == 0 && ((uint32_t)h == HTL_POM_FLOOR_A || (uint32_t)h == HTL_POM_FLOOR_B); }
int htl_name_parse(const char* s, int* stage, uint64_t* hash, uint32_t* perm) /* bounded: stops at the first byte that does not fit */
{
    uint64_t h = 0;
    uint32_t p = 0;
    int i, d, st;
    if (!s) return 0;
    if (s[0] == 'f' && s[1] == 's') st = 0;
    else if (s[0] == 'v' && s[1] == 's') st = 1;
    else return 0;
    if (s[2] != '_' || s[3] != '0' || s[4] != 'x') return 0;
    for (i = 5; i < 21; i++) {
        const char c = s[i];
        if (c >= '0' && c <= '9') h = h * 16u + (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f') h = h * 16u + (uint64_t)(c - 'a' + 10);
        else return 0;
    }
    if (s[21] != '_') return 0;
    for (i = 22, d = 0; s[i] >= '0' && s[i] <= '9'; i++, d++) {
        if (d >= 9) return 0;
        p = p * 10u + (uint32_t)(s[i] - '0');
    }
    if (!d || s[i]) return 0;
    *stage = st;
    *hash = h;
    *perm = p;
    return 1;
}

void htl_text(char* o, int n)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE, "lantern: modules %ld, identified M1 %ld / M2 %ld, POM floors plain %ld (cache match %ld) / "
                "Lantern-edited %ld (reverted = cache %ld) / unknown (untouched) %ld / Location 7 split %ld; other OpString untouched %ld "
                "(same %ld / changed %ld), not identified %ld, normalise failed %ld, no table %ld", g_n_calls, g_n_m1, g_n_m2, g_n_pom_plain,
                g_n_pom_plain_m1, g_n_pom_edit, g_n_pom_edit_m1, g_n_pom_other, g_n_pom_n4, g_n_mk_same + g_n_mk_changed, g_n_mk_same,
                g_n_mk_changed, g_n_unknown, g_n_normfail, g_n_notable);
}

/* ---------------------------------------------------------------- 7. keys */
typedef struct KmE { int vk; char what[48]; } KmE;
static KmE g_km[192];
static int g_nkm, g_km_loaded;
static int g_def_vk = VK_HOME;
static char g_def_name[16] = "Home";
static char g_km_src[160];

int htl_key_of(const char* s)
{
    static const struct { const char* n; int vk; } K[] = {
        {"home", VK_HOME}, {"end", VK_END}, {"insert", VK_INSERT}, {"delete", VK_DELETE}, {"pageup", VK_PRIOR}, {"pagedown", VK_NEXT},
        {"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT}, {"right", VK_RIGHT}, {"space", VK_SPACE}, {"escape", VK_ESCAPE},
        {"return", VK_RETURN}, {"enter", VK_RETURN}, {"backspace", VK_BACK}, {"tab", VK_TAB}, {"leftalt", VK_MENU}, {"rightalt", VK_MENU},
        {"alt", VK_MENU}, {"leftshift", VK_SHIFT}, {"rightshift", VK_SHIFT}, {"shift", VK_SHIFT}, {"leftctrl", VK_CONTROL},
        {"rightctrl", VK_CONTROL}, {"ctrl", VK_CONTROL}, {"pause", VK_PAUSE}, {"scrolllock", VK_SCROLL}, {"printscreen", VK_SNAPSHOT},
        {"capslock", VK_CAPITAL}, {"numlock", VK_NUMLOCK}, {"none", 0}};
    char t[32];
    int i, n = 0;
    if (!s) return -1;
    for (i = 0; s[i] && n < 31; i++)
        if (s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n') t[n++] = (char)((s[i] >= 'A' && s[i] <= 'Z') ? s[i] + 32 : s[i]);
    t[n] = 0;
    if (!n) return 0;
    if (!strncmp(t, "mouse", 5)) return 0;
    for (i = 0; i < (int)(sizeof K / sizeof K[0]); i++)
        if (!strcmp(t, K[i].n)) return K[i].vk;
    if (t[0] == 'f' && t[1] >= '1' && t[1] <= '9') {
        int f = t[1] - '0';
        if (t[2] >= '0' && t[2] <= '9' && !t[3]) f = f * 10 + (t[2] - '0');
        else if (t[2]) return -1;
        return f >= 1 && f <= 24 ? VK_F1 + f - 1 : -1;
    }
    if (!t[1] && t[0] >= 'a' && t[0] <= 'z') return t[0] - 32;
    if (!t[1] && t[0] >= '0' && t[0] <= '9') return t[0];
    return -1;
}

static void km_add(int vk, const char* what)
{
    if (vk <= 0 || g_nkm >= (int)(sizeof g_km / sizeof g_km[0])) return;
    g_km[g_nkm].vk = vk;
    strncpy_s(g_km[g_nkm].what, sizeof g_km[g_nkm].what, what, _TRUNCATE);
    g_nkm++;
}

/* bind.<name>=<keys> lines of one file into names[] / vals[] (a later file replaces the same name) */
#define KM_MAX 160
static char g_kn[KM_MAX][40], g_kv[KM_MAX][80];
static int g_nk;
static int km_file(const wchar_t* path)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    static char b[65536];
    DWORD got = 0;
    int i = 0, lines = 0;
    if (h == INVALID_HANDLE_VALUE) return -1;
    if (!ReadFile(h, b, sizeof b - 1, &got, NULL)) got = 0;
    CloseHandle(h);
    b[got] = 0;
    if (got >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) i = 3; /* UTF-8 BOM */
    while (b[i]) {
        int s = i, e, eq = -1, k;
        while (b[i] && b[i] != '\n') { if (b[i] == '=' && eq < 0) eq = i; i++; }
        e = i;
        if (b[i]) i++;
        while (s < e && (b[s] == ' ' || b[s] == '\t')) s++;
        if (eq < 0 || e - s < 6 || strncmp(b + s, "bind.", 5)) continue;
        {
            char nm[40], vl[80];
            int a = 0, c = 0, j;
            for (j = s + 5; j < eq && a < 39; j++) if (b[j] != ' ' && b[j] != '\t') nm[a++] = b[j];
            nm[a] = 0;
            for (j = eq + 1; j < e && c < 79; j++) if (b[j] != '\r') vl[c++] = b[j];
            vl[c] = 0;
            for (k = 0; k < g_nk; k++)
                if (!strcmp(g_kn[k], nm)) break;
            if (k == g_nk) { if (g_nk >= KM_MAX) continue; g_nk++; }
            strncpy_s(g_kn[k], 40, nm, _TRUNCATE);
            strncpy_s(g_kv[k], 80, vl, _TRUNCATE);
            lines++;
        }
    }
    return lines;
}

int htl_keymap_load(const wchar_t* exe_dir)
{
    static const struct { int vk; const char* n; } CAND[] = {{VK_F3, "F3"}, {VK_F4, "F4"}, {VK_F5, "F5"}, {VK_F6, "F6"}, {VK_F7, "F7"}, {VK_F8, "F8"},
        {VK_F11, "F11"}, {VK_F12, "F12"}, {VK_INSERT, "Insert"}, {VK_PRIOR, "PageUp"}, {VK_NEXT, "PageDown"}, {VK_PAUSE, "Pause"}};
    wchar_t p[1100];
    int a = -1, b = -1, k, c;
    g_nkm = 0;
    g_nk = 0;
    if (exe_dir && wcat2(p, 1100, exe_dir, L"\\..\\lantern.default.ini")) a = km_file(p);
    if (exe_dir && wcat2(p, 1100, exe_dir, L"\\..\\..\\lantern.ini")) b = km_file(p);
    for (k = 0; k < g_nk; k++) {
        char v[80], what[48];
        int i = 0;
        strncpy_s(v, sizeof v, g_kv[k], _TRUNCATE);
        _snprintf_s(what, sizeof what, _TRUNCATE, "bind.%s", g_kn[k]);
        while (v[i]) {
            char one[40];
            int j = 0, vk;
            while (v[i] && v[i] != ',') { if (j < 39) one[j++] = v[i]; i++; }
            one[j] = 0;
            if (v[i] == ',') i++;
            vk = htl_key_of(one);
            if (vk > 0) km_add(vk, what);
        }
    }
    km_add(VK_F1, "Lantern debug menu (F1)");
    km_add(VK_F2, "Lantern co-op menu (F2)");
    km_add(VK_F9, "Lantern pad recording (F9 stops it)");
    g_def_vk = 0;
    for (c = 0; c < (int)(sizeof CAND / sizeof CAND[0]); c++) {
        int used = 0;
        for (k = 0; k < g_nkm; k++)
            if (g_km[k].vk == CAND[c].vk) used = 1;
        if (!used) { g_def_vk = CAND[c].vk; strncpy_s(g_def_name, sizeof g_def_name, CAND[c].n, _TRUNCATE); break; }
    }
    if (!g_def_vk) { g_def_vk = VK_F3; strncpy_s(g_def_name, sizeof g_def_name, "F3", _TRUNCATE); }
    _snprintf_s(g_km_src, sizeof g_km_src, _TRUNCATE, "lantern.default.ini %s, lantern.ini %s", a < 0 ? "missing" : "read", b < 0 ? "missing" : "read");
    g_km_loaded = 1;
    return g_nkm;
}

void htl_menu_default(int* vk, char* name, int cap)
{
    *vk = g_mode ? VK_F3 : VK_F1;
    put(name,cap,g_mode ? "F3" : "F1");
}

int htl_key_clash(int vk, char* what, int cap)
{
    int k;
    if (what && cap > 0) what[0] = 0;
    if (!g_mode || vk <= 0) return 0;
    for (k = 0; k < g_nkm; k++)
        if (g_km[k].vk == vk) { put(what, cap, g_km[k].what); return 1; }
    return 0;
}

void htl_keymap_text(char* o, int n)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE, "Lantern keymap: %d keys (%s; + F1 debug menu, F2 co-op menu, F9 pad recording); settings window default %s",
                g_nkm, g_km_src[0] ? g_km_src : "not read", g_def_name);
}
