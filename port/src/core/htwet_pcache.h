/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_pcache.h - w006 C1: the DLL's own pipeline cache file for every pipeline the DLL creates (cache_study_20261123).
 *   <DLL folder>\htwet_cache\pipelines.bin = HtPcHdr + vkGetPipelineCacheData bytes.
 *   - made in vkCreateDevice (after the data buffer, before the app gets the device); one cache per process (the first device
 *     with a data buffer; shadPS4 makes one device);
 *   - header checks: "HTPC", format, header size + FNV-64, DLL version text, the template FNVs (floor WET-12 / WET-13, enemy),
 *     vendorID / deviceID / driverVersion / pipelineCacheUUID, payload size + FNV-64, the payload's own Vulkan header.
 *     Any mismatch -> an empty cache, the reason in the log. The data address is logged only (critic R1: a different address
 *     still loads; the patched pipelines just miss). A file > 64 MiB -> empty, and a fresh one is saved (R2).
 *   - "used" is reported only from creation feedback hits (R3; AMD returns SUCCESS for corrupt initial data);
 *     the feedback has pipelineStageCreationFeedbackCount = 0 (R4).
 *   - saved on the worker (1 s tick) when there were misses, 3 s after the last miss and 10 s after the last save (shadPS4 exits
 *     without vkDestroyDevice), and at vkDestroyDevice. Never at process exit (no Vulkan call in DllMain).
 * INI pipeline_cache = 1 (default) / 0 (w005: the DLL's pipelines use the app's cache argument). Fixed at the start. */
#pragma once
#include <stdint.h>
#include "htwet_layer.h"

#define HTPC_MAX_BYTES (64ull * 1024ull * 1024ull)

/* init (once, before any device): on = INI pipeline_cache, dll_dir = the DLL's folder */
void pc_cfg(int on, const wchar_t* dll_dir, uint64_t tmpl12, uint64_t tmpl13, uint64_t tmpl_enemy);
int pc_on(void);
/* vkCreateDevice (the app's thread): makes the cache of this device (loads the file). fb_ok = the device may get
 * VkPipelineCreationFeedbackCreateInfo (Vulkan 1.3 or VK_EXT_pipeline_creation_feedback). */
void pc_device_created(VkDevice dev, PFN_vkGetDeviceProcAddr gdpa, const VkPhysicalDeviceProperties* props, uint64_t addr, int fb_ok);
/* the cache to use for a pipeline the DLL creates on dev, VK_NULL_HANDLE = none (then the caller uses the app's argument) */
VkPipelineCache pc_cache(VkDevice dev);
int pc_feedback_ok(VkDevice dev);
/* one pipeline the DLL created with pc_cache (any thread): fb = its whole-pipeline feedback (flags 0 = no feedback), ms = time */
enum { PCK_FLOOR = 0, PCK_ENEMY = 1, PCK_ORIG = 2, PCK_MAG = 3, PCK_N = 4 };
void pc_note(int kind, uint32_t fb_flags, double ms);
/* worker, once a second: the save rule; writes the 1 s line text into o (empty when the cache is off) */
void pc_second(double now, char* o, int n);
/* vkDestroyDevice (before the real one): save + destroy the cache */
void pc_device_destroy(VkDevice dev);
/* the start line(s) are logged by pc_device_created; counts for the tests */
typedef struct HtPcCounts { int32_t hit[PCK_N], miss[PCK_N], nofb[PCK_N], saves, save_fail; uint32_t loaded_bytes, saved_bytes; int loaded; } HtPcCounts;
void pc_counts(HtPcCounts* c);
uint64_t pc_fnv64(const void* p, size_t n, uint64_t h);
#define PC_FNV_INIT 0xcbf29ce484222325ull
