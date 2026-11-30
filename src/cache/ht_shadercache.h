/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shader cache of the two plugins: address pin plus DXC memo, settings and status.
 */
#ifndef HT_SHADERCACHE_H
#define HT_SHADERCACHE_H
#include <stddef.h>
#include "bbhost_plugin.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HT_SC_GROUND "hunters_tempest_wet" /* the ground plugin: its folder and its config section */
#define HT_SC_FOLDER L"shader_cache"
#define HT_SC_SETTLE_MS 10000u
#define HT_SC_HOLD_MS 60000u

int ht_sc_init(const BbHostApi* api, const char* self);
/* From the plugin's on_frame, first thing (also while it is switched off): the counts line. */
void ht_sc_frame(void);
/* The ground plugin's on_option for the row Shader cache (HT_SC_MENU_ROW builds): the value is kept for the next start. */
void ht_sc_option(const char* value);
int ht_sc_active(void);
int ht_sc_hold_overrides(void);
/* bb_plugin_image's result, passed through: `return ht_sc_image_rc(r);`. Nonzero (bbhost unloads the plugin): one log
 * line, and the other HT plugin takes over the counts line. */
int ht_sc_image_rc(int rc);

#ifdef __cplusplus
}
#endif
#endif
