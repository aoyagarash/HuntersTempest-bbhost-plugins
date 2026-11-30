/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - The enemy plugin's open30 block in its own Vulkan buffer, split into slots.
 */
#ifndef HT_EW_O30GPU_H
#define HT_EW_O30GPU_H
#include <stddef.h>
#include <stdint.h>

#include "bbhost_plugin.h"
#ifdef __cplusplus
extern "C" {
#endif
#define HT_EW_O30G_SLOTS 16u
#define HT_EW_O30G_STRIDE 8192u
#define HT_EW_O30G_HEAD 16u
#define HT_EW_O30G_BLOCK 6592u                                    /* sizeof(HtGwShO30): the ground's whole open30 block */
#define HT_EW_O30G_SLOT_BYTES (HT_EW_O30G_HEAD + HT_EW_O30G_BLOCK) /* 6608 */
#define HT_EW_O30G_BYTES (HT_EW_O30G_SLOTS * HT_EW_O30G_STRIDE)     /* 131072 */
#define HT_EW_O30G_MAGIC 0x30335448u
#define HT_EW_O30G_NEAR 16u
#define HT_EW_O30G_FAR 4112u
#define HT_EW_O30G_TILE 5264u
#define HT_EW_O30G_TSKY 5280u
#define HT_EW_O30G_ENT 5312u
#define HT_EW_O30G_MARGIN_MIN_FIF 2u
#define HT_EW_O30G_MARGIN_PLUS 4u
typedef char ht_ew_o30g_layout[(HT_EW_O30G_SLOT_BYTES <= HT_EW_O30G_STRIDE && HT_EW_O30G_STRIDE % 256u == 0u &&
                                HT_EW_O30G_FAR == HT_EW_O30G_NEAR + 4096u && HT_EW_O30G_TILE == HT_EW_O30G_FAR + 1152u &&
                                HT_EW_O30G_TSKY == HT_EW_O30G_TILE + 16u && HT_EW_O30G_ENT == HT_EW_O30G_TSKY + 32u &&
                                HT_EW_O30G_ENT + 81u * 16u == HT_EW_O30G_SLOT_BYTES && HT_EW_O30G_TILE % 16u == 0u &&
                                HT_EW_O30G_ENT % 16u == 0u)
                                   ? 1
                                   : -1];

/* start results (ht_ew_o30g_start) */
#define HT_EW_O30G_START_HOOK 0        /* the hook is registered: it makes the buffer at the first 3D frame, then takes itself away */
#define HT_EW_O30G_START_NO_RENDER 1   /* the host has no on_render: no hook, no buffer */
#define HT_EW_O30G_START_NO_CLOCK 2    /* the host has no frame_info (the slots' clock): no hook, no buffer */
#define HT_EW_O30G_START_REFUSED 3     /* on_render refused the hook: no buffer */
/* registers the hook (on_render, BB_RENDER_BEFORE_UPSCALE) for the plugin `name`; HT_EW_O30G_START_HOOK when registered, else one
 * of the other results (the state -1, put always returns 0) */
int ht_ew_o30g_start(const BbHostApi* api, const char* name);
void ht_ew_o30g_log_detail(int on);
void ht_ew_o30g_render(const BbRenderCall* call, void* user);
/* 0 not made yet, 1 ready, -1 not available (no on_render / frame_info, or making it failed) */
int ht_ew_o30g_state(void);
/* 1 the hook took itself away, -1 that on_render call failed, 0 not yet (still registered, or never registered) */
int ht_ew_o30g_hook_gone(void);
uint64_t ht_ew_o30g_put(const void* o30, uint32_t seq);
void ht_ew_o30g_commit(uint64_t addr);
/* main thread: the slots' clock - the last 3D frame serial frame_info gave (0: none yet) */
uint64_t ht_ew_o30g_clock(void);
uint32_t ht_ew_o30g_fif(void);
uint32_t ht_ew_o30g_margin(void);
unsigned ht_ew_o30g_writes(void);
unsigned ht_ew_o30g_full(void);
int ht_ew_o30g_slot_of(uint64_t addr);
#ifdef __cplusplus
}
#endif
#endif
