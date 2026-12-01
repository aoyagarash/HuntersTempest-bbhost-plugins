/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_h1.h - H1 (w005_study ANSWER 3, PLAYER 3): which enemy-family draw is the player's, judged on the CPU per draw.
 * w004b (passive facts, unchanged): (a) vkSetDebugUtilsObjectNameEXT: names counted per objectType; VK_OBJECT_TYPE_IMAGE_VIEW
 *   names in shadPS4 bf08ce9c's format (image_view.cpp 152-157) parsed into a fixed table handle -> (guest address, size, w, h, d);
 *   (b) creation-time binding counts and the PUSH_DESCRIPTOR flag; (c) e005's player paint walk (src\ew\ht_ew_player.c).
 * w004c (active):
 *   - every pipeline whose fragment stage is a PATCHED D family (the 7 Bloody families) gets a pair at creation, made by
 *     htwet_top.c in the same vkCreateGraphicsPipelines call: the ORIGINAL pipeline (the app's create info with the unpatched
 *     module) and, in the debug DLL (HTWET_H1_DEBUG), the MAGENTA one (gen_enemy.py build_m);
 *   - vkCmdPushDescriptorSet(KHR) for such a pipeline's layout: the write of the paint GLOSS binding (fs_img3 / 5 / 9: the
 *     binding decoration of the module) -> its VkImageView -> the name table -> the player's gloss list (e005 walk, shadPS4's
 *     address decode, by range) = "player" or not, kept per command buffer;
 *   - the next vkCmdBindPipeline of that pipeline on that command buffer binds the original (production) or, while the enemy
 *     view is Tint, the magenta pipeline (debug) instead. Every other call: the app's arguments, untouched.
 *   - health (once a second): the swap is on, the player list has gloss images and all are inside a named view, e005's chain is
 *     w004a's player, every live D pipeline has its pair, at least one paired D pipeline lives and at least one of its draws was
 *     judged (push -> bind seen), and H1 has not stopped (fix round: a bind without its push, a push without its bind or a full
 *     command buffer table stops H1 for the run: no swap after that = w004b's look).
 *     r2h (Lantern on NVIDIA): a pair goes live inside the app's vkCreateGraphicsPipelines, often on a compile thread while a
 *     recording thread already pushed for its layout (ignored: not watched yet) and waits for that compile before the bind. So for
 *     2.0 s after a pair went live: a bind of THAT pair's pipeline without its push binds the original (no stop, "excused bind",
 *     never judged), and a push whose previous push had no bind (any pair live < 2.0 s) is replaced (no stop, "excused push").
 *     Older pairs stop H1 as before; a full command buffer table always stops it.
 *     r2h2 (the r2h verifier's findings 1-3): every PUSH_DESCRIPTOR pipeline layout is watched from its creation; a graphics push
 *     for one that is not paired yet stores "layout + UNJUDGED" in the command buffer slot (nothing parsed). The bind excuse needs
 *     that mark for exactly the bound pipeline's layout (and the pair live < 2.0 s); a bind with no push at all, or after a push of
 *     another layout, stops H1 as r2 (so a permanent bind -> push order stops at its first bind again). The excused bind binds the
 *     original only while INI h1 = 1. A judged push left without its bind is excused at the next push only when that left-over
 *     push itself came < 2.0 s after the most recent pair add (kept in the slot); an UNJUDGED mark left without a bind is no error.
 *     Healthy -> the D families' player cylinder is off (flags bit1 = 0); otherwise it stays (w004b's look). P keeps bit0.
 *     Every change that needs the cylinder sets bit1 at once (h1_set_capsule_now), not only at the next 100 ms publish.
 * Hooks never allocate, never call Vulkan, hold an SRW lock only for a few loads / stores. Every log line starts with "[h1]". */
#pragma once
#include <stdint.h>
#include "htwet_layer.h"

/* worker, after an INI (re)load and every 100 ms: tables = the name table / walk run (h1_log || h1); logs = the passive [h1]
 * lines (h1_log); swap = INI h1 (live); tint = the enemy view is Tint and the enemy rows are live (the debug DLL's magenta) */
void h1_cfg(int tables, int logs, int swap, int tint);
int h1_on(void);
/* the game start's INI h1: 0 = no pair is made this run (every D pipeline counts as unpaired: the cylinder stays) */
void h1_set_build(int build);
int h1_build(void);

/* hooks (any thread) */
void h1_object_named(const VkDebugUtilsObjectNameInfoEXT* info);
void h1_view_destroyed(uint64_t view);
void h1_dsl_created(VkDescriptorSetLayout h, const VkDescriptorSetLayoutCreateInfo* ci);
void h1_pl_created(VkPipelineLayout h, const VkPipelineLayoutCreateInfo* ci);
/* a pipeline whose fragment stage is enemy family `fam` (htwet_epatch.h HTE_FAM index); patched = its module was patched */
void h1_enemy_pipeline(int fam, int patched, VkPipelineLayout lay);
/* the layout's facts from (b): 1 = seen; push = PUSH_DESCRIPTOR set layout; nbind = bindings over all sets */
int h1_layout_facts(VkPipelineLayout lay, int* push, uint32_t* nbind);

/* pairs (creation / destruction time). orig / mag may be VK_NULL_HANDLE (then the pipeline is "unpaired": why says why).
 * Returns 1 when stored; 0 = the table is full (the caller destroys orig / mag; the pipeline counts as unpaired for ever). */
int h1_pair_add(uint64_t dev, VkPipeline p, VkPipelineLayout lay, int fam, int gloss, int colour, VkPipeline orig, VkPipeline mag,
                const char* why, double ms_orig, double ms_mag);
/* w006: orig_is_app = 1: orig is the app's own pipeline p (background compile); take / take_device never hand it back */
int h1_pair_add_ex(uint64_t dev, VkPipeline p, VkPipelineLayout lay, int fam, int gloss, int colour, VkPipeline orig, VkPipeline mag,
                   const char* why, double ms_orig, double ms_mag, int orig_is_app);
/* w006: the magenta pipeline made later (debug); 1 = stored (H1 owns it from then on), 0 = the caller destroys it */
int h1_pair_set_mag(uint64_t dev, VkPipeline p, VkPipeline mag);
/* vkDestroyPipeline: 1 = p was a tracked pipeline (its orig / mag are handed back to destroy) */
int h1_pair_take(uint64_t dev, VkPipeline p, VkPipeline* orig, VkPipeline* mag);
/* vkDestroyDevice: hands back up to max extra pipelines of dev and removes their entries; call until it returns 0 */
int h1_pair_take_device(uint64_t dev, VkPipeline* out, int max);

/* the per-draw hooks: h1_push before the app's push goes down (the arguments are only read); h1_bind returns the pipeline to bind */
void h1_push(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout lay, uint32_t set, uint32_t n, const VkWriteDescriptorSet* w);
VkPipeline h1_bind(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p);
/* w006: the same; *swapped = 1 when the player's draw was swapped (to the original / magenta) */
VkPipeline h1_bind_ex(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p, int* swapped);

/* worker: every 100 ms (the walk), once a second (the 1 s lines and the health) */
void h1_worker_step(const HtGameRead* gr);
void h1_second(void);
/* 1 = the D families keep the player cylinder (flags bit1), 0 = H1 is healthy (the player's D draws are swapped instead) */
int h1_capsule_d(void);
/* fix round: fn sets the D cylinder bit in the data at once (any thread). H1 calls it before a D pipeline without its pair goes to
 * the app, before the swap stops (h1_cfg: INI h1 = 0) and when H1 stops for the run (a per-draw order that is not push -> bind:
 * a bind without its push, a push without its bind, or a full command buffer table; sticky, logged as "[h1] STOP"). */
void h1_set_capsule_now(void (*fn)(void));
/* a short state for the status line */
void h1_state_text(char* o, int n);

/* TEST ONLY */
int h1_parse_view_name(const char* s, uint64_t* addr, uint64_t* size, uint32_t* w, uint32_t* h, uint32_t* d);
/* sets the player's gloss / colour lists directly (the unit test; the DLL uses the e005 walk) */
void h1_test_set_player(const uint64_t* gloss, unsigned ng, const uint64_t* colour, unsigned nc, int chain_same);
typedef struct H1Counts {
    int32_t d_binds, push_h1, player, other, unnamed, no_write, swapped, swapped_mag, missed_nopair, missed_off, bind_no_push, cb_full,
        colour_agree, colour_disagree, odd_set, judged, push_no_bind, stopped,
        excused_bind, excused_push; /* r2h: appended (the order above is unchanged) */
} H1Counts;
void h1_test_counts(H1Counts* c, int reset);
/* clears the stop (the unit test runs several stop cases in one process; the DLL never calls it) */
void h1_test_reset_stop(void);
/* r2h: shifts every pair's live time (and the latest one) back by `seconds` (the unit test steps past the 2.0 s grace; the DLL never
 * calls it) */
void h1_test_age_pairs(double seconds);
