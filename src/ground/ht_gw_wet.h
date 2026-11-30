/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - The wet-look shader patch for the ground pixel shaders.
 */
#ifndef HT_GW_WET_H
#define HT_GW_WET_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HT_GW_WET_ID "HTGW-WET-16"

char* ht_gw_patch_wet(const char* src, size_t n, const char* attr, const char* cb, const char* header, int family, const char* vn,
                      int* wet_ok, int* vn_ok, char* why, size_t why_n);

/* The wet layer alone on a cover text `base` (as ht_gw_patch_cover returned it, `family` as given there; vn / vn_ok as
 * above): NULL with the reason when an anchor does not hold. For the tests. */
char* ht_gw_wet_layer(const char* base, int family, const char* vn, int* vn_ok, char* why, size_t why_n);

/* The inserted functions' text (the same for every shader; for the tests). */
const char* ht_gw_wet_fn_text(void);

const char* ht_gw_vn_reason(int code);
#ifdef __cplusplus
}
#endif
#endif
