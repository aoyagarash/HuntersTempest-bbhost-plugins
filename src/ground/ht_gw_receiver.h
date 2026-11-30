/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Returns the shelter geometry HLSL text.
 */
#ifndef HT_GW_RECEIVER_H
#define HT_GW_RECEIVER_H
const char *ht_receiver_hlsl(void);
/* Data is immutable after registration; restart the plugin after replacing the map files. */
int ht_receiver_load(const char *shelter_dir, unsigned *invalid_maps);
#endif
