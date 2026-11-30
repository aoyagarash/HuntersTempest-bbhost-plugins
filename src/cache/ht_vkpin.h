/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Keeps the device address of the plugin shader-data buffers the same from launch to launch.
 */
#ifndef HT_VKPIN_H
#define HT_VKPIN_H

#include <stddef.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

int ht_vkpin_install(const wchar_t* plugin_dir, int enabled);

/* The plugin's setting, at any time. Off: the hooks pass through from the next call on. */
void ht_vkpin_set_enabled(int enabled);

int ht_vkpin_status(char* buf, size_t n);

/* Puts back every import entry that still holds this module's hook (an entry another tool patched after us is
   left as it is; the module stays pinned either way). For the plugin's unload / failed init. */
void ht_vkpin_uninstall(void);

int ht_vkpin_host_is_oc1(void);

int ht_vkpin_slot_addresses(unsigned long long* out, int max);
int ht_vkpin_note_owner(int k, const char* tag);
size_t ht_vkpin_order_text(char* buf, size_t n);
int ht_vkpin_installed(void);

#ifdef __cplusplus
}
#endif

#endif
