/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - DXC memo: stores and serves the compiled modules of Hunter's Tempest's own shader texts.
 */
#ifndef HT_DXCMEMO_H
#define HT_DXCMEMO_H
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HT_DXCMEMO_SENTINEL 0x00a5e7d1c0de0000ull
#define HT_DXCMEMO_WINDOW 0x10000ull
#define HT_DXCMEMO_MARKER "inserted by the plugin (not the game's code) ----"
#define HT_DXCMEMO_TAG_GROUND "ht_ground_wet_debug"
#define HT_DXCMEMO_TAG_ENEMY "ht_enemy_wet_debug"
#define HT_DXCMEMO_USER_FILE L"ht_dxcmemo.bin"
#define HT_DXCMEMO_PREBUILT_PREFIX "prebuilt_"
#define HT_DXCMEMO_PREBUILT_SUFFIX ".htmemo"
#define HT_DXCMEMO_CAP_BYTES (256ull << 20)

int ht_dxcmemo_install(const wchar_t* plugin_dir, int enabled);
/* text_tag: HT_DXCMEMO_TAG_GROUND / HT_DXCMEMO_TAG_ENEMY - this folder's own texts (NULL: any). */
int ht_dxcmemo_install_ex(const wchar_t* plugin_dir, int enabled, const char* text_tag);
size_t ht_dxcmemo_status(char* buf, size_t n);
#define HT_DXCMEMO_NCOUNTS 12
void ht_dxcmemo_counts(long out[HT_DXCMEMO_NCOUNTS]);
unsigned ht_dxcmemo_owner_mask(unsigned long long addr);
unsigned ht_dxcmemo_owners_seen(void);
int ht_dxcmemo_installed(void);
int ht_dxcmemo_dxc_seen(void);
void ht_dxcmemo_uninstall(void);

/* For the export tool and the tests. */
/* Rebases a SPIR-V module in place: every 64-bit integer OpConstant / OpSpecConstant in [from, from + 64 KiB) gets
 * to + (value - from). Returns the number of constants moved, or -1 when the words are not a walkable SPIR-V module. */
int ht_dxcmemo_rebase(uint32_t* words, size_t count, uint64_t from, uint64_t to);
/* 1 when a module compiled at the sentinel is safe to rebase (valid, sentinel high word only in rebased constants). */
int ht_dxcmemo_check_sentinel_module(const uint32_t* words, size_t count, int* constants);
long ht_dxcmemo_live_objects(void);
size_t ht_dxcmemo_prebuilt_name(char* buf, size_t n, const char* bbhost_version, const char* dxc_version);
void ht_dxcmemo_test_set_cap(uint64_t bytes);

#ifdef __cplusplus
}
#endif
#endif
