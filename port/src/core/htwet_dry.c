/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_dry.c - see htwet_dry.h. Worker thread only (htd_init: the DLL's start, before the worker). C only, kernel32 file reads. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include "htwet_dry.h"
#include "htwet_chr.h"

static wchar_t g_path[1200];
static HtEwDmSet g_set;
static int g_state, g_bad_line, g_start, g_looked;
static char g_why[120];
static unsigned long long g_wt = ~0ull, g_sz = ~0ull;
static HtEwDm g_up, g_gpu;
static uint32_t g_gen;
static int g_ever, g_written, g_chr_fail;
static unsigned g_here, g_over, g_writes, g_rows;
static uint32_t g_reads;
static BbChr g_chr[HTCHR_MAX];
#define NMSG 16
static char g_msg[NMSG][700];
static int g_mr, g_mw;
static void msg(const char* fmt, ...)
{
    va_list a;
    if (g_mw - g_mr >= NMSG) return;
    va_start(a, fmt);
    _vsnprintf_s(g_msg[g_mw % NMSG], 700, _TRUNCATE, fmt, a);
    va_end(a);
    g_mw++;
}
int htd_take_msg(char* out, int n)
{
    if (g_mr >= g_mw) return 0;
    strncpy_s(out, (size_t)n, g_msg[g_mr % NMSG], _TRUNCATE);
    g_mr++;
    return 1;
}

static void loaded_text(const HtEwDmSet* s, char* o, size_t n)
{
    size_t at = 0;
    int i;
    o[0] = 0;
    for (i = 0; i < s->n && i < 4 && at < n; i++) {
        const HtEwDmTarget* t = &s->t[i];
        const int r = _snprintf_s(o + at, n - at, _TRUNCATE, "%s[line %d: %s c%04u at %.3f %.3f %.3f, select %.1f m, mark %.1f m, dry]", i ? " " : "", t->line, t->map,
                                  t->model, t->o[0], t->o[1], t->o[2], t->sel_r, t->mark_r);
        if (r > 0) at += (size_t)r;
    }
    if (s->n > 4 && at < n) _snprintf_s(o + at, n - at, _TRUNCATE, " ...");
}

static void parse_into(const char* buf, size_t n, const char* why)
{
    HtEwDmSet s;
    int bad = 0;
    char fails[120], list[480];
    g_set.n = 0;
    if (ht_ew_dm_parse(buf, n, &s, &bad, fails, sizeof fails) != 0) {
        g_state = HTD_IGNORED;
        g_bad_line = bad;
        _snprintf_s(g_why, sizeof g_why, _TRUNCATE, "%s", fails);
        msg("[dry] dry enemies (%s): %ls ignored (line %d: %s) - no targets (w009's output)", why, g_path, bad, fails);
        return;
    }
    g_set = s;
    g_state = s.n > 0 ? HTD_LOADED : HTD_NO_TARGET;
    g_bad_line = 0;
    g_why[0] = 0;
    loaded_text(&s, list, sizeof list);
    msg("[dry] dry enemies (%s): %ls loaded: %d target%s%s%s", why, g_path, s.n, s.n == 1 ? "" : "s", s.n ? ": " : " - no targets (w009's output)", list);
}

/* bbhost e013 dm_read: the file when it is new or its write time / size changed */
static void read_file(const char* why)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long wt, sz;
    HANDLE h;
    char* buf;
    DWORD got = 0;
    if (!g_path[0]) {
        if (g_state != HTD_NO_FOLDER) msg("[dry] dry enemies (%s): no DLL folder - no targets (w009's output)", why);
        g_state = HTD_NO_FOLDER;
        g_set.n = 0;
        return;
    }
    if (!GetFileAttributesExW(g_path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (g_state != HTD_NO_FILE) msg("[dry] dry enemies (%s): no %ls - no targets (w009's output)", why, g_path);
        g_set.n = 0;
        g_state = HTD_NO_FILE;
        g_looked = 1;
        g_wt = g_sz = ~0ull;
        return;
    }
    wt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (g_looked && g_state != HTD_NO_FILE && wt == g_wt && sz == g_sz) return; /* unchanged since the last read */
    g_looked = 1;
    g_wt = wt;
    g_sz = sz;
    g_set.n = 0;
    if (sz > HT_EW_DM_FILE_MAX) {
        g_state = HTD_IGNORED;
        g_bad_line = 0;
        _snprintf_s(g_why, sizeof g_why, _TRUNCATE, "%llu bytes, over %u", sz, HT_EW_DM_FILE_MAX);
        msg("[dry] dry enemies (%s): %ls ignored (%s) - no targets (w009's output)", why, g_path, g_why);
        return;
    }
    h = CreateFileW(g_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    buf = (char*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)sz + 1u);
    if (h == INVALID_HANDLE_VALUE || !buf || (sz && (!ReadFile(h, buf, (DWORD)sz, &got, NULL) || got != (DWORD)sz))) {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (buf) HeapFree(GetProcessHeap(), 0, buf);
        g_state = HTD_UNREADABLE;
        g_wt = g_sz = ~0ull; /* try again at the next load */
        msg("[dry] dry enemies (%s): cannot read %ls - no targets", why, g_path);
        return;
    }
    CloseHandle(h);
    parse_into(buf, (size_t)sz, why);
    HeapFree(GetProcessHeap(), 0, buf);
}

int htd_init(const wchar_t* dll_dir)
{
    g_path[0] = 0;
    if (dll_dir && dll_dir[0]) _snwprintf_s(g_path, 1200, _TRUNCATE, L"%s\\%S", dll_dir, HTD_FILE_NAME);
    read_file("start");
    g_start = g_state == HTD_LOADED ? g_set.n : 0;
    return g_start;
}

void htd_reload(const char* why)
{
    const int was = g_state == HTD_LOADED ? g_set.n : 0;
    read_file(why);
    if (!g_start && g_state == HTD_LOADED && !was)
        msg("[dry] dry enemies: the file has targets now, but the run started without any - the dry shaders were not made (restart the game)");
}

int htd_test_text(const char* buf, size_t n)
{
    parse_into(buf, n, "test");
    return g_state == HTD_LOADED ? g_set.n : 0;
}

static void log_records(void)
{
    char b[600];
    size_t at = 0;
    unsigned k;
    b[0] = 0;
    for (k = 0; k < g_gpu.count && k < 6u && at < sizeof b; ++k) {
        const HtEwDmRec* r = &g_gpu.rec[k];
        const int q = _snprintf_s(b + at, sizeof b - at, _TRUNCATE, "%s[h 0x%08x c%04u pos %.3f %.3f %.3f, mark %.1f m %s]", k ? " " : "", r->handle, r->model,
                                  r->x, r->y, r->z, r->r, r->mode == HT_EW_DM_MODE_DRY ? "dry" : "?");
        if (q > 0) at += (size_t)q;
    }
    msg("[dry] dry enemies: %u record%s at enemy +%u (gen %u)%s%s%s", g_gpu.count, g_gpu.count == 1u ? "" : "s", HT_EW_DM_AT, g_gpu.gen, g_gpu.count ? ": " : "", b,
        g_gpu.count > 6u ? " ..." : "");
}

int htd_step(int built, int have_block, uint32_t block, uint64_t wcm, int (*rdf)(uint64_t, void*, size_t), HtEwDm* out)
{
    unsigned n = 0;
    int changed_count;
    g_over = 0;
    g_here = 0;
    memset(&g_up, 0, sizeof g_up);
    if (built && g_state == HTD_LOADED && have_block && ht_ew_dm_in_block(&g_set, block)) {
        size_t count = 0;
        int i;
        for (i = 0; i < g_set.n; ++i)
            if ((block & g_set.t[i].key_mask) == g_set.t[i].key) ++g_here;
        if (wcm && rdf && htchr_list(wcm, (HtChrReadFn)rdf, g_chr, HTCHR_MAX, &count, &g_reads) == 0) {
            n = ht_ew_dm_pick(&g_set, block, g_chr, count < HTCHR_MAX ? count : HTCHR_MAX, &g_up, &g_over);
            g_rows = (unsigned)count;
            g_chr_fail = 0;
        } else {
            g_chr_fail = 1;
            g_rows = 0;
        }
    }
    g_up.count = n;
    g_up.layout = HT_EW_DM_LAYOUT;
    g_up.flags = 0u;
    if (!g_ever && n == 0u) return 0; /* never a record: enemy +7680.. stays as w009 left it (0) */
    if (!(g_written && g_gpu.count == n && memcmp(g_gpu.rec, g_up.rec, sizeof g_up.rec) == 0)) {
        changed_count = !g_written || g_gpu.count != n;
        g_up.gen = ++g_gen;
        g_gpu = g_up;
        g_written = 1;
        g_ever = 1;
        ++g_writes;
        if (changed_count) log_records();
    }
    *out = g_gpu; /* every publish (the 3 slots rotate) */
    return 1;
}

void htd_status(HtDryStatus* s)
{
    memset(s, 0, sizeof *s);
    s->state = g_state;
    s->targets = g_state == HTD_LOADED ? g_set.n : 0;
    s->start_targets = g_start;
    s->bad_line = g_bad_line;
    strncpy_s(s->why, sizeof s->why, g_why, _TRUNCATE);
    s->here = g_here;
    s->count = g_gpu.count;
    s->over = g_over;
    s->writes = g_writes;
    s->gen = g_gen;
    s->ever = g_ever;
    s->chr_fail = g_chr_fail;
    s->chr_rows = g_rows;
    s->chr_reads = g_reads;
}
