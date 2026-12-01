/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_log.h - the layer's text log: htwet_logs\htwet_layer_<time>_<pid>.log next to the layer DLL.
 * 2.0.0: written only with logs = 1 in htwet.ini (default 0: no file, no folder).
 * Lines go into a locked buffer; the worker thread flushes it every tick (1 s). Capped (log_cap_mb); the final
 * summary may use a 1 MiB reserve beyond the cap. Never raises an exception; on any failure it just stops logging. */
#pragma once
#include <stddef.h>
#include <stdint.h>

int htlog_open(const wchar_t* dll_dir, uint64_t cap_bytes); /* 1 = open */
int htlog_is_open(void);
void htlog_printf(const char* fmt, ...);
void htlog_final_mode(int on); /* allow the reserve beyond the cap (final summary) */
void htlog_exit_mode(void);    /* process exit: try-locks only; write directly if the lock is held */
void htlog_flush(void);
void htlog_close(void);
double htlog_seconds(void);    /* seconds since the layer was initialised (2.0.0: also without a log file) */
void htlog_clock_start(void);  /* 2.0.0: starts that clock (once; htlog_seconds and htlog_open call it too) */
const wchar_t* htlog_path(void);
uint64_t htlog_bytes_written(void);
uint32_t htlog_dropped_lines(void);
