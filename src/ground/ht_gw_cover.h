/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Coverage debug view text built on the generic G-buffer debug patch.
 */
#ifndef HT_GW_COVER_H
#define HT_GW_COVER_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "ht_gw_patch.h"
char* ht_gw_patch_cover(const char* src, size_t n, const char* attr, const char* cb, const char* header, int family,
                        char* why, size_t why_n);
#ifdef __cplusplus
}
#endif
#endif
