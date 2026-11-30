/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Generic G-buffer pixel shader patch: inserts the include, the call and the pre/post hooks.
 */
#ifndef HT_GW_PATCH2_H
#define HT_GW_PATCH2_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HT_GW_PATCH2_ID "HTGW-DBG-2"

char* ht_gw_patch2(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why,
                   size_t why_n);

char* ht_gw_patch2_leaf(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why,
                        size_t why_n);

char* ht_gw_patch2_leaf_fi(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why,
                           size_t why_n);

#ifdef __cplusplus
}
#endif
#endif
