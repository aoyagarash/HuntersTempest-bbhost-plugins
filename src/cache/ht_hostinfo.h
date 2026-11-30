/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Tells which bbhost build runs the plugins (version resource of the executable).
 */
#ifndef HT_HOSTINFO_H
#define HT_HOSTINFO_H
#include <stddef.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

int ht_host_is_oc1(void);
size_t ht_host_version(char* buf, size_t n);
int ht_hostinfo_version_keeps_shaders(const char* version);
size_t ht_hostinfo_file_version(const wchar_t* exe_path, char* buf, size_t n);
int ht_hostinfo_file_is_oc1(const wchar_t* exe_path);

#ifdef __cplusplus
}
#endif
#endif
