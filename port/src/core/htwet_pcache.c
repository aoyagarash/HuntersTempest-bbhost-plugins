/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_pcache.c - w006 C1, see htwet_pcache.h. C only, kernel32 file functions, no exceptions. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_pcache.h"
#include "htwet_log.h"

#define HTPC_FORMAT 1u
typedef struct HtPcHdr {
    char magic[4];            /* "HTPC" */
    uint32_t format;          /* HTPC_FORMAT */
    uint32_t hdr_bytes;       /* sizeof(HtPcHdr) */
    uint32_t vendor, device, driver;
    uint8_t uuid[VK_UUID_SIZE];
    char dll[96];             /* HTWET_VERSION (truncated, NUL padded) */
    uint64_t tmpl12, tmpl13, tmple; /* FNV-64 of the template words */
    uint64_t addr;            /* the data address of the run that saved (log only, R1) */
    uint64_t payload_bytes;
    uint64_t payload_fnv;
    uint64_t hdr_fnv;         /* FNV-64 of every byte before this field */
} HtPcHdr;

static int g_on;
static wchar_t g_dir[1100], g_file[1200], g_tmp[1200];
static uint64_t g_t12, g_t13, g_te;
static SRWLOCK g_lk = SRWLOCK_INIT; /* shared: use of the cache; exclusive: create / destroy */
static VkDevice g_dev;
static VkPipelineCache g_cache;
static int g_fb_ok;
static HtPcHdr g_hdr_now;          /* what a save writes */
static PFN_vkGetPipelineCacheData g_get;
static PFN_vkDestroyPipelineCache g_destroy;
static volatile LONG g_hit[PCK_N], g_miss[PCK_N], g_nofb[PCK_N], g_saves, g_save_fail;
static volatile LONG g_dirty;      /* a miss since the last save */
static volatile LONG64 g_last_miss_q; /* QPC of the last miss */
static double g_last_save = -1.0e9;
static uint32_t g_loaded_bytes, g_saved_bytes;
static int g_loaded;               /* initial data given (header ok) */
static int g_first_hit_logged, g_first_miss_logged;
static double g_ms_hit[PCK_N], g_ms_miss[PCK_N];
static SRWLOCK g_ms_lk = SRWLOCK_INIT;
static LONG g_last_logged_sig = -1;

uint64_t pc_fnv64(const void* p, size_t n, uint64_t h)
{
    const unsigned char* b = (const unsigned char*)p;
    size_t i;
    for (i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001b3ull; }
    return h;
}

void pc_cfg(int on, const wchar_t* dll_dir, uint64_t tmpl12, uint64_t tmpl13, uint64_t tmpl_enemy)
{
    g_on = on && dll_dir && dll_dir[0];
    g_t12 = tmpl12;
    g_t13 = tmpl13;
    g_te = tmpl_enemy;
    if (dll_dir) {
        _snwprintf_s(g_dir, 1100, _TRUNCATE, L"%s\\htwet_cache", dll_dir);
        _snwprintf_s(g_file, 1200, _TRUNCATE, L"%s\\pipelines.bin", g_dir);
        _snwprintf_s(g_tmp, 1200, _TRUNCATE, L"%s\\pipelines.bin.htwet-new", g_dir);
    }
}
int pc_on(void) { return g_on; }

static void make_hdr(HtPcHdr* h, const VkPhysicalDeviceProperties* p, uint64_t addr)
{
    memset(h, 0, sizeof *h);
    memcpy(h->magic, "HTPC", 4);
    h->format = HTPC_FORMAT;
    h->hdr_bytes = (uint32_t)sizeof *h;
    h->vendor = p->vendorID;
    h->device = p->deviceID;
    h->driver = p->driverVersion;
    memcpy(h->uuid, p->pipelineCacheUUID, VK_UUID_SIZE);
    strncpy_s(h->dll, sizeof h->dll, HTWET_VERSION, _TRUNCATE);
    h->tmpl12 = g_t12;
    h->tmpl13 = g_t13;
    h->tmple = g_te;
    h->addr = addr;
}

/* reads the file; returns the payload (HeapAlloc) when every check passes, else NULL with why */
static void* load_file(const HtPcHdr* want, size_t* bytes, char* why, int wn, int* too_big, uint64_t* file_addr)
{
    HANDLE f;
    LARGE_INTEGER sz;
    HtPcHdr h;
    DWORD got = 0;
    void* data = NULL;
    *bytes = 0;
    *too_big = 0;
    *file_addr = 0;
    f = CreateFileW(g_file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        _snprintf_s(why, (size_t)wn, _TRUNCATE, e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? "no file yet (first start)" : "the file cannot be opened (error %lu)", e);
        return NULL;
    }
    if (!GetFileSizeEx(f, &sz)) { CloseHandle(f); _snprintf_s(why, (size_t)wn, _TRUNCATE, "the file size cannot be read"); return NULL; }
    if ((uint64_t)sz.QuadPart > HTPC_MAX_BYTES + sizeof h) {
        CloseHandle(f);
        *too_big = 1;
        _snprintf_s(why, (size_t)wn, _TRUNCATE, "the file is %lld bytes (over the 64 MiB cap): started empty, a fresh file will be saved", sz.QuadPart);
        return NULL;
    }
    if ((uint64_t)sz.QuadPart < sizeof h || !ReadFile(f, &h, (DWORD)sizeof h, &got, NULL) || got != sizeof h) {
        CloseHandle(f);
        _snprintf_s(why, (size_t)wn, _TRUNCATE, "the file is shorter than its header (%lld bytes)", sz.QuadPart);
        return NULL;
    }
    *file_addr = h.addr;
    if (memcmp(h.magic, "HTPC", 4) != 0) _snprintf_s(why, (size_t)wn, _TRUNCATE, "not an HTPC file (foreign header)");
    else if (h.format != HTPC_FORMAT || h.hdr_bytes != sizeof h) _snprintf_s(why, (size_t)wn, _TRUNCATE, "another file format (%u, header %u bytes)", h.format, h.hdr_bytes);
    else if (pc_fnv64(&h, offsetof(HtPcHdr, hdr_fnv), PC_FNV_INIT) != h.hdr_fnv) _snprintf_s(why, (size_t)wn, _TRUNCATE, "the header checksum does not match (broken file)");
    else if (strncmp(h.dll, want->dll, sizeof h.dll) != 0) _snprintf_s(why, (size_t)wn, _TRUNCATE, "DLL changed (file of \"%.40s\")", h.dll);
    else if (h.tmpl12 != want->tmpl12 || h.tmpl13 != want->tmpl13 || h.tmple != want->tmple) _snprintf_s(why, (size_t)wn, _TRUNCATE, "the shader templates changed");
    else if (h.vendor != want->vendor || h.device != want->device) _snprintf_s(why, (size_t)wn, _TRUNCATE, "another GPU (0x%04x / 0x%04x)", h.vendor, h.device);
    else if (h.driver != want->driver || memcmp(h.uuid, want->uuid, VK_UUID_SIZE) != 0) _snprintf_s(why, (size_t)wn, _TRUNCATE, "driver changed (0x%08x)", h.driver);
    else if (h.payload_bytes == 0 || h.payload_bytes > HTPC_MAX_BYTES || h.payload_bytes != (uint64_t)sz.QuadPart - sizeof h)
        _snprintf_s(why, (size_t)wn, _TRUNCATE, "the payload size does not match (%llu in the header, %lld in the file: truncated?)", h.payload_bytes,
                    sz.QuadPart - (LONGLONG)sizeof h);
    else why[0] = 0;
    if (!why[0]) {
        data = HeapAlloc(GetProcessHeap(), 0, (SIZE_T)h.payload_bytes);
        if (!data) _snprintf_s(why, (size_t)wn, _TRUNCATE, "out of memory");
        else if (!ReadFile(f, data, (DWORD)h.payload_bytes, &got, NULL) || got != h.payload_bytes) _snprintf_s(why, (size_t)wn, _TRUNCATE, "the payload cannot be read");
        else if (pc_fnv64(data, (size_t)h.payload_bytes, PC_FNV_INIT) != h.payload_fnv) _snprintf_s(why, (size_t)wn, _TRUNCATE, "the payload checksum does not match (broken file)");
        else {
            const VkPipelineCacheHeaderVersionOne* v = (const VkPipelineCacheHeaderVersionOne*)data;
            if (h.payload_bytes < sizeof *v || v->headerSize < sizeof *v || v->headerVersion != VK_PIPELINE_CACHE_HEADER_VERSION_ONE ||
                v->vendorID != want->vendor || v->deviceID != want->device || memcmp(v->pipelineCacheUUID, want->uuid, VK_UUID_SIZE) != 0)
                _snprintf_s(why, (size_t)wn, _TRUNCATE, "the Vulkan cache header inside does not match this GPU / driver");
        }
        if (why[0] && data) { HeapFree(GetProcessHeap(), 0, data); data = NULL; }
    }
    CloseHandle(f);
    if (data) *bytes = (size_t)h.payload_bytes;
    return data;
}

void pc_device_created(VkDevice dev, PFN_vkGetDeviceProcAddr gdpa, const VkPhysicalDeviceProperties* props, uint64_t addr, int fb_ok)
{
    PFN_vkCreatePipelineCache cpc;
    VkPipelineCacheCreateInfo ci;
    VkPipelineCache c = VK_NULL_HANDLE;
    void* data = NULL;
    size_t bytes = 0;
    char why[300];
    int too_big = 0;
    uint64_t faddr = 0;
    VkResult r;
    if (!g_on || !dev || !gdpa || !props) return;
    AcquireSRWLockExclusive(&g_lk);
    if (g_dev) { ReleaseSRWLockExclusive(&g_lk); htlog_printf("[pcache] a second device: it uses the app's cache argument"); return; }
    cpc = (PFN_vkCreatePipelineCache)gdpa(dev, "vkCreatePipelineCache");
    g_get = (PFN_vkGetPipelineCacheData)gdpa(dev, "vkGetPipelineCacheData");
    g_destroy = (PFN_vkDestroyPipelineCache)gdpa(dev, "vkDestroyPipelineCache");
    if (!cpc || !g_get || !g_destroy) {
        ReleaseSRWLockExclusive(&g_lk);
        htlog_printf("[pcache] a cache function is missing: the DLL's pipelines use the app's cache argument (w005)");
        return;
    }
    make_hdr(&g_hdr_now, props, addr);
    data = load_file(&g_hdr_now, &bytes, why, (int)sizeof why, &too_big, &faddr);
    memset(&ci, 0, sizeof ci);
    ci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    ci.initialDataSize = data ? bytes : 0;
    ci.pInitialData = data;
    r = cpc(dev, &ci, NULL, &c);
    if (r != VK_SUCCESS && data) { /* refused initial data: empty */
        _snprintf_s(why, sizeof why, _TRUNCATE, "vkCreatePipelineCache refused the file's data (%d)", (int)r);
        HeapFree(GetProcessHeap(), 0, data);
        data = NULL;
        ci.initialDataSize = 0;
        ci.pInitialData = NULL;
        r = cpc(dev, &ci, NULL, &c);
    }
    if (r != VK_SUCCESS || !c) {
        ReleaseSRWLockExclusive(&g_lk);
        htlog_printf("[pcache] vkCreatePipelineCache %d: the DLL's pipelines use the app's cache argument (w005)", (int)r);
        if (data) HeapFree(GetProcessHeap(), 0, data);
        return;
    }
    g_dev = dev;
    g_cache = c;
    g_fb_ok = fb_ok;
    g_loaded = data != NULL;
    g_loaded_bytes = (uint32_t)bytes;
    if (too_big) InterlockedExchange(&g_dirty, 1); /* R2: save a fresh one */
    ReleaseSRWLockExclusive(&g_lk);
    if (data) {
        htlog_printf("[pcache] file read: %u KB, header ok (DLL, templates, GPU, driver); data address now 0x%llx, in the file 0x%llx%s. "
                     "Whether it is used shows in the first creation feedback (hits)",
                     (unsigned)(bytes / 1024u), (unsigned long long)addr, (unsigned long long)faddr,
                     faddr == addr ? " (same)" : " (DIFFERENT: the patched pipelines will miss once, the originals still hit)");
        HeapFree(GetProcessHeap(), 0, data);
    } else {
        htlog_printf("[pcache] started EMPTY: %s (data address 0x%llx). The file is written after the first pipelines", why, (unsigned long long)addr);
    }
    htlog_printf("[pcache] file %ls, creation feedback %s", g_file, fb_ok ? "on (whole pipeline, stage count 0)" : "NOT available (API < 1.3): hits unknown");
}

VkPipelineCache pc_cache(VkDevice dev)
{
    VkPipelineCache c = VK_NULL_HANDLE;
    if (!g_on) return VK_NULL_HANDLE;
    AcquireSRWLockShared(&g_lk);
    if (g_dev == dev) c = g_cache;
    ReleaseSRWLockShared(&g_lk);
    return c;
}
int pc_feedback_ok(VkDevice dev) { return g_on && g_dev == dev && g_fb_ok; }

void pc_note(int kind, uint32_t fb_flags, double ms)
{
    const int k = kind >= 0 && kind < PCK_N ? kind : 0;
    if (!g_on) return;
    if (!(fb_flags & VK_PIPELINE_CREATION_FEEDBACK_VALID_BIT)) {
        InterlockedIncrement(&g_nofb[k]);
        InterlockedExchange(&g_dirty, 1);
        return;
    }
    if (fb_flags & VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT) {
        InterlockedIncrement(&g_hit[k]);
        AcquireSRWLockExclusive(&g_ms_lk);
        if (ms > g_ms_hit[k]) g_ms_hit[k] = ms;
        ReleaseSRWLockExclusive(&g_ms_lk);
    } else {
        LARGE_INTEGER q;
        InterlockedIncrement(&g_miss[k]);
        QueryPerformanceCounter(&q);
        InterlockedExchange64(&g_last_miss_q, q.QuadPart);
        InterlockedExchange(&g_dirty, 1);
        AcquireSRWLockExclusive(&g_ms_lk);
        if (ms > g_ms_miss[k]) g_ms_miss[k] = ms;
        ReleaseSRWLockExclusive(&g_ms_lk);
    }
}

/* the save (caller holds g_lk shared, the device is live) */
static int save_now(double* ms_out, uint32_t* bytes_out, char* why, int wn)
{
    size_t n = 0;
    void* buf = NULL;
    VkResult r;
    HtPcHdr h;
    HANDLE f;
    DWORD put = 0;
    LARGE_INTEGER q0, q1, qf;
    int ok = 0, tries;
    QueryPerformanceCounter(&q0);
    why[0] = 0;
    for (tries = 0; tries < 3 && !ok; tries++) {
        n = 0;
        r = g_get(g_dev, g_cache, &n, NULL);
        if (r != VK_SUCCESS || n == 0) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "vkGetPipelineCacheData (size) %d", (int)r); break; }
        n += 64 * 1024; /* room for pipelines added between the two calls */
        buf = HeapAlloc(GetProcessHeap(), 0, n);
        if (!buf) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "out of memory"); break; }
        r = g_get(g_dev, g_cache, &n, buf);
        if (r == VK_SUCCESS) ok = 1;
        else {
            HeapFree(GetProcessHeap(), 0, buf);
            buf = NULL;
            if (r != VK_INCOMPLETE) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "vkGetPipelineCacheData %d", (int)r); break; }
        }
    }
    if (!ok) { if (!why[0]) _snprintf_s(why, (size_t)wn, _TRUNCATE, "vkGetPipelineCacheData kept growing"); return 0; }
    h = g_hdr_now;
    h.payload_bytes = n;
    h.payload_fnv = pc_fnv64(buf, n, PC_FNV_INIT);
    h.hdr_fnv = pc_fnv64(&h, offsetof(HtPcHdr, hdr_fnv), PC_FNV_INIT);
    ok = 0;
    CreateDirectoryW(g_dir, NULL);
    f = CreateFileW(g_tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) _snprintf_s(why, (size_t)wn, _TRUNCATE, "cannot write the temporary file (error %lu)", GetLastError());
    else {
        if (WriteFile(f, &h, (DWORD)sizeof h, &put, NULL) && put == sizeof h && WriteFile(f, buf, (DWORD)n, &put, NULL) && put == n) ok = 1;
        else _snprintf_s(why, (size_t)wn, _TRUNCATE, "write failed (error %lu)", GetLastError());
        if (!CloseHandle(f)) ok = 0;
        if (ok && !MoveFileExW(g_tmp, g_file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            ok = 0;
            _snprintf_s(why, (size_t)wn, _TRUNCATE, "the file could not be replaced (error %lu)", GetLastError());
        }
        if (!ok) DeleteFileW(g_tmp);
    }
    HeapFree(GetProcessHeap(), 0, buf);
    QueryPerformanceCounter(&q1);
    QueryPerformanceFrequency(&qf);
    *ms_out = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
    *bytes_out = (uint32_t)n;
    return ok;
}

static void counts_text(char* o, int n)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE, "hits/misses: floors %ld/%ld, enemies %ld/%ld, originals %ld/%ld, magenta %ld/%ld (no feedback %ld); "
                "worst ms hit %.1f miss %.1f",
                g_hit[0], g_miss[0], g_hit[1], g_miss[1], g_hit[2], g_miss[2], g_hit[3], g_miss[3], g_nofb[0] + g_nofb[1] + g_nofb[2] + g_nofb[3],
                g_ms_hit[0] > g_ms_hit[1] ? (g_ms_hit[0] > g_ms_hit[2] ? g_ms_hit[0] : g_ms_hit[2]) : (g_ms_hit[1] > g_ms_hit[2] ? g_ms_hit[1] : g_ms_hit[2]),
                g_ms_miss[0] > g_ms_miss[1] ? (g_ms_miss[0] > g_ms_miss[2] ? g_ms_miss[0] : g_ms_miss[2]) : (g_ms_miss[1] > g_ms_miss[2] ? g_ms_miss[1] : g_ms_miss[2]));
}

void pc_second(double now, char* o, int n)
{
    LARGE_INTEGER q, qf;
    double since_miss;
    char why[200], c[400];
    if (o && n) o[0] = 0;
    if (!g_on) return;
    AcquireSRWLockShared(&g_lk);
    if (!g_dev || !g_cache) {
        ReleaseSRWLockShared(&g_lk);
        if (o) _snprintf_s(o, (size_t)n, _TRUNCATE, "pcache: no cache (no device yet)");
        return;
    }
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&qf);
    since_miss = g_last_miss_q ? (double)(q.QuadPart - g_last_miss_q) / (double)qf.QuadPart : 1.0e9;
    if (g_dirty && since_miss >= 3.0 && now - g_last_save >= 10.0) {
        double ms = 0.0;
        uint32_t bytes = 0;
        InterlockedExchange(&g_dirty, 0);
        if (save_now(&ms, &bytes, why, (int)sizeof why)) {
            InterlockedIncrement(&g_saves);
            g_saved_bytes = bytes;
            htlog_printf("[pcache] saved %u KB in %.1f ms (save #%ld)", bytes / 1024u, ms, g_saves);
        } else {
            InterlockedIncrement(&g_save_fail);
            InterlockedExchange(&g_dirty, 1);
            htlog_printf("[pcache] save FAILED: %s (tried again later)", why);
        }
        g_last_save = now;
    }
    ReleaseSRWLockShared(&g_lk);
    counts_text(c, (int)sizeof c);
    if (o) _snprintf_s(o, (size_t)n, _TRUNCATE, "pcache %s%u KB: %s; saves %ld (last %u KB), failed %ld", g_loaded ? "loaded " : "started empty, read ",
                       g_loaded_bytes / 1024u, c, g_saves, g_saved_bytes / 1024u, g_save_fail);
    {
        const LONG sig = g_hit[0] + g_hit[1] + g_hit[2] + g_hit[3] + 1000 * (g_miss[0] + g_miss[1] + g_miss[2] + g_miss[3]);
        if (!g_first_hit_logged && g_hit[0] + g_hit[1] + g_hit[2] + g_hit[3] > 0) {
            g_first_hit_logged = 1;
            htlog_printf("[pcache] the cache is USED: first hits seen (%s)", c);
        }
        if (!g_first_miss_logged && g_loaded && g_miss[0] + g_miss[1] + g_miss[2] + g_miss[3] > 0 && g_hit[0] + g_hit[1] + g_hit[2] + g_hit[3] == 0) {
            g_first_miss_logged = 1;
            htlog_printf("[pcache] note: the file was read but the first pipelines MISSED (the driver may have dropped its data)");
        }
        g_last_logged_sig = sig;
    }
}

void pc_device_destroy(VkDevice dev)
{
    double ms = 0.0;
    uint32_t bytes = 0;
    char why[200];
    if (!g_on) return;
    AcquireSRWLockExclusive(&g_lk);
    if (!g_dev || g_dev != dev) { ReleaseSRWLockExclusive(&g_lk); return; }
    if (g_dirty) {
        if (save_now(&ms, &bytes, why, (int)sizeof why)) {
            InterlockedIncrement(&g_saves);
            g_saved_bytes = bytes;
            htlog_printf("[pcache] saved at vkDestroyDevice: %u KB in %.1f ms", bytes / 1024u, ms);
        } else {
            InterlockedIncrement(&g_save_fail);
            htlog_printf("[pcache] save at vkDestroyDevice FAILED: %s", why);
        }
        InterlockedExchange(&g_dirty, 0);
    }
    g_destroy(g_dev, g_cache, NULL);
    g_cache = VK_NULL_HANDLE;
    g_dev = NULL;
    ReleaseSRWLockExclusive(&g_lk);
}

void pc_counts(HtPcCounts* c)
{
    int k;
    memset(c, 0, sizeof *c);
    for (k = 0; k < PCK_N; k++) { c->hit[k] = g_hit[k]; c->miss[k] = g_miss[k]; c->nofb[k] = g_nofb[k]; }
    c->saves = g_saves;
    c->save_fail = g_save_fail;
    c->loaded_bytes = g_loaded_bytes;
    c->saved_bytes = g_saved_bytes;
    c->loaded = g_loaded;
}
