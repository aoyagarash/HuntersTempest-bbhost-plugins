/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_log.c - see htwet_log.h */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "htwet_log.h"

#define LOG_BUF (256 * 1024)
#define LOG_FLUSH_AT (192 * 1024)
#define FINAL_RESERVE (1024 * 1024)

static SRWLOCK g_lock = SRWLOCK_INIT;
static HANDLE g_file = INVALID_HANDLE_VALUE;
static char g_buf[LOG_BUF];
static size_t g_len;
static uint64_t g_written;
static uint64_t g_cap = 20ull * 1024 * 1024;
static int g_final;
static int g_exiting;
static int g_cap_hit;
static uint32_t g_dropped;
static LARGE_INTEGER g_qpc0, g_qpf;
static wchar_t g_path[1024];

/* 2.0.0: the clock no longer depends on the log file. Before, g_qpf / g_qpc0 were set only by htlog_open, so with no log file
 * (layer_log = 0, now the default) htlog_seconds() stayed 0.0 and the worker's 10 ms / 100 ms / 2 s steps never advanced. */
static INIT_ONCE g_clock_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK clock_once_fn(PINIT_ONCE once, PVOID param, PVOID* ctx)
{
    (void)once; (void)param; (void)ctx;
    QueryPerformanceFrequency(&g_qpf);
    QueryPerformanceCounter(&g_qpc0);
    return TRUE;
}
void htlog_clock_start(void) { InitOnceExecuteOnce(&g_clock_once, clock_once_fn, NULL, NULL); }

double htlog_seconds(void)
{
    LARGE_INTEGER now;
    htlog_clock_start();
    if (!g_qpf.QuadPart) return 0.0;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - g_qpc0.QuadPart) / (double)g_qpf.QuadPart;
}

const wchar_t* htlog_path(void) { return g_path; }
uint64_t htlog_bytes_written(void) { return g_written + g_len; }
uint32_t htlog_dropped_lines(void) { return g_dropped; }
int htlog_is_open(void) { return g_file != INVALID_HANDLE_VALUE; }

static void write_out_locked(void)
{
    DWORD wr = 0;
    if (g_file == INVALID_HANDLE_VALUE || g_len == 0) { g_len = 0; return; }
    if (!WriteFile(g_file, g_buf, (DWORD)g_len, &wr, NULL)) {
        /* give up quietly: close the file, keep running */
        CloseHandle(g_file);
        g_file = INVALID_HANDLE_VALUE;
    }
    g_written += wr;
    g_len = 0;
}

int htlog_open(const wchar_t* dll_dir, uint64_t cap_bytes)
{
    SYSTEMTIME st;
    int n;
    HANDLE h;
    htlog_clock_start(); /* 2.0.0: the same time base with or without the file */
    if (!dll_dir || !dll_dir[0]) return 0;
    if (cap_bytes < 64 * 1024) cap_bytes = 64 * 1024;
    g_cap = cap_bytes;
    n = _snwprintf_s(g_path, 1024, _TRUNCATE, L"%s\\htwet_logs", dll_dir);
    if (n <= 0) return 0;
    CreateDirectoryW(g_path, NULL);
    GetLocalTime(&st);
    n = _snwprintf_s(g_path, 1024, _TRUNCATE, L"%s\\htwet_logs\\htwet_layer_%04u%02u%02u_%02u%02u%02u_%lu.log", dll_dir,
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, GetCurrentProcessId());
    if (n <= 0) { g_path[0] = 0; return 0; }
    h = CreateFileW(g_path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { g_path[0] = 0; return 0; }
    AcquireSRWLockExclusive(&g_lock);
    g_file = h;
    g_len = 0;
    g_written = 0;
    ReleaseSRWLockExclusive(&g_lock);
    return 1;
}

static void append_locked(const char* s, size_t n)
{
    uint64_t limit = g_cap + (g_final ? FINAL_RESERVE : 0);
    if (g_file == INVALID_HANDLE_VALUE) return;
    if (g_written + g_len + n > limit) {
        if (!g_cap_hit && !g_final) {
            static const char msg[] = "[log] size cap reached: further lines are dropped (the final summary still gets written)\r\n";
            g_cap_hit = 1;
            if (g_len + sizeof msg - 1 > LOG_BUF) write_out_locked();
            memcpy(g_buf + g_len, msg, sizeof msg - 1);
            g_len += sizeof msg - 1;
        }
        g_dropped++;
        return;
    }
    if (g_len + n > LOG_BUF) write_out_locked();
    if (n > LOG_BUF) return;
    memcpy(g_buf + g_len, s, n);
    g_len += n;
    if (g_len >= LOG_FLUSH_AT) write_out_locked();
}

void htlog_printf(const char* fmt, ...)
{
    char line[2048];
    int p, n;
    va_list ap;
    if (g_file == INVALID_HANDLE_VALUE || !fmt) return;
    p = _snprintf_s(line, sizeof line, _TRUNCATE, "[%9.3f %5lu] ", htlog_seconds(), GetCurrentThreadId());
    if (p < 0) p = 0;
    va_start(ap, fmt);
    n = _vsnprintf_s(line + p, sizeof line - (size_t)p - 2, _TRUNCATE, fmt, ap);
    va_end(ap);
    if (n < 0) n = (int)strlen(line + p); /* truncated */
    p += n;
    line[p++] = '\r';
    line[p++] = '\n';
    if (g_exiting) {
        if (TryAcquireSRWLockExclusive(&g_lock)) {
            append_locked(line, (size_t)p);
            ReleaseSRWLockExclusive(&g_lock);
        } else if (g_file != INVALID_HANDLE_VALUE) {
            DWORD wr = 0; /* a terminated thread may hold the lock: write directly */
            WriteFile(g_file, line, (DWORD)p, &wr, NULL);
        }
        return;
    }
    AcquireSRWLockExclusive(&g_lock);
    append_locked(line, (size_t)p);
    ReleaseSRWLockExclusive(&g_lock);
}

void htlog_final_mode(int on)
{
    if (g_exiting) { g_final = on; return; }
    AcquireSRWLockExclusive(&g_lock);
    g_final = on;
    ReleaseSRWLockExclusive(&g_lock);
}

void htlog_exit_mode(void) { g_exiting = 1; }

void htlog_flush(void)
{
    if (g_exiting) {
        if (TryAcquireSRWLockExclusive(&g_lock)) {
            write_out_locked();
            ReleaseSRWLockExclusive(&g_lock);
        }
        return;
    }
    AcquireSRWLockExclusive(&g_lock);
    write_out_locked();
    ReleaseSRWLockExclusive(&g_lock);
}

void htlog_close(void)
{
    if (g_exiting) {
        if (TryAcquireSRWLockExclusive(&g_lock)) {
            write_out_locked();
            if (g_file != INVALID_HANDLE_VALUE) CloseHandle(g_file);
            g_file = INVALID_HANDLE_VALUE;
            ReleaseSRWLockExclusive(&g_lock);
        }
        return;
    }
    AcquireSRWLockExclusive(&g_lock);
    write_out_locked();
    if (g_file != INVALID_HANDLE_VALUE) CloseHandle(g_file);
    g_file = INVALID_HANDLE_VALUE;
    ReleaseSRWLockExclusive(&g_lock);
}
