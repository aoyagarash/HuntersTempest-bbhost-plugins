/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Pool sheen row and its shader block.
 */
#ifndef HT_GW_SHEEN_H
#define HT_GW_SHEEN_H
#include "ht_gw_patch.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { HT_GW_SHEEN_OFF = 0, HT_GW_SHEEN_WEAK = 1, HT_GW_SHEEN_STRONG = 2, HT_GW_SHEENS = 3 };
#define HT_GW_SHEEN_DEFAULT HT_GW_SHEEN_OFF
extern const char* const HT_GW_SHEEN_NAMES[HT_GW_SHEENS];
extern const float HT_GW_SHEEN_K[HT_GW_SHEENS];

/* the sheen block for the Pool sheen row `row` (out of range: the default, Off) */
void ht_gw_sheen_fill(int row, HtGwSheen* out);
/* Config / menu text -> the row's index, -1 when unknown. Case-insensitive, surrounding blanks and quotes ignored. */
int ht_gw_sheen_of(const char* v);
#ifdef __cplusplus
}
#endif
#endif
