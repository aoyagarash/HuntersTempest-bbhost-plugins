/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_async.h - w006 background compile (11-23 request: the wet shaders are made in the background without stopping the game; until one is ready, that floor or
 * enemy is drawn with its original, dry look).
 * With INI async_compile = 1 (fixed at the start) the app's modules stay the ORIGINAL code; the app's pipeline A is made at once
 * from them (the original look). The patched copy P (+ the debug magenta copy M of a D family) is made by up to async_threads
 * worker threads from a deep copy of A's create info (htwet_pcopy.h) with modules made from the kept patched code, the DLL's
 * pipeline cache (C1) and the same layout. vkCmdBindPipeline of A binds P once P is ready (the H1 player swap comes first).
 * Rules:
 *   - a pending A that gets bound moves to the front of the queue;
 *   - vkDestroyPipeline of A: a queued job is dropped, a running job is left to finish and its result destroyed by the worker,
 *     a ready P is handed back to destroy with A;
 *   - vkDestroyPipelineLayout: queued jobs with that layout are dropped (A stays original), the app's thread waits for a running
 *     one with that layout (the layout must live while the driver uses it);
 *   - vkDestroyDevice: queued jobs dropped, running ones waited for (max 10 s), every P / M destroyed;
 *   - VK_ERROR_DEVICE_LOST from a job: every queued job is dropped, nothing more is started (A stays);
 *   - a driver refusal of the patched pipeline / module: A stays original, the hash is reported back (not patched again);
 *   - 0.8.1: the copy keeps the app's module handles of the stages that are not replaced (the vertex shader). Vulkan lets the app
 *     destroy a module right after vkCreateGraphicsPipelines (check_runtime ADV3b: the job then crashed inside the driver). Every
 *     queued job holds a reference on those modules; vkDestroyShaderModule of a held module is deferred: the real destroy is made by
 *     the last job that lets it go (made, refused, dropped or cancelled, on whatever thread that happens); vkDestroyDevice drops /
 *     waits for the jobs first (the workers leave the device), so the deferred modules go before the device. A module the table
 *     cannot hold -> that copy is made at once (inside the app's call, where the app's modules are alive).
 *   - w010: a copy P can replace its vertex stage too (the marked VS of a dry row's pipeline): its own VS module is made from the
 *     copied code right before vkCreateGraphicsPipelines and destroyed right after, like the FS one. The job still holds its reference
 *     on the app's VS module (as w009): a driver refusal of P with the marked VS makes P again with the app's VS (no mark), and the
 *     debug magenta copy M always uses the app's VS.
 * Every lock is held only for a few loads / stores; no Vulkan call is made under a lock. */
#pragma once
#include <stdint.h>
#include "htwet_layer.h"

typedef struct HtAsFns {
    PFN_vkCreateShaderModule csm;
    PFN_vkDestroyShaderModule dsm;
    PFN_vkCreateGraphicsPipelines cgp;
    PFN_vkDestroyPipeline dp;
} HtAsFns;

typedef struct HtAsJobIn {
    VkDevice dev;
    VkPipeline app;          /* A */
    const VkGraphicsPipelineCreateInfo* ci; /* A's create info (the app's; deep-copied when queued) */
    int fs;                  /* the stage index whose module is replaced */
    const uint32_t* code;    /* the patched code (copied) */
    size_t bytes;
    const uint32_t* mcode;   /* debug: the magenta code (copied) or NULL */
    size_t mbytes;
    int kind;                /* PCK_FLOOR / PCK_ENEMY */
    int fam;                 /* enemy family (HTE_FAM index) or -1 */
    uint32_t hash;
    /* w010 (stage 4): the marked VS 3deaa573 (e013 HTEW-DM-1) for this copy P: its stage index (-1 none) and code (copied). Only the
     * patched copy P gets it (the FS is a dry row's DRY variant: the allow-list); the debug magenta copy M keeps the app's VS. */
    int vs;
    const uint32_t* vcode;
    size_t vbytes;
    uint64_t grass_hash; /* B2 requires both replacement stages. */
    /* BBPort (set only in bbport mode; 0 everywhere else = the behaviour without the form) */
    int form;   /* 1 = the object-motion form of this hash: a driver refusal is reported with it (as_take_refused_f) */
    int nodisk; /* 1 = the vertex shader is session-bound: this copy uses neither HT's pipeline cache nor its binary files */
} HtAsJobIn;

void as_cfg(int on, int threads);
int as_on(void);
/* the app's thread, after A was made. now = 1: the patched copy is made here and now (the caller decided it is a cache hit, or the
 * create info cannot be copied); else it is queued. Returns 1 tracked (A is then bound through as_bind), 0 not tracked (A stays). */
int as_submit(const HtAsJobIn* in, int now, const HtAsFns* f, char* why, int wn);
/* the bind hook: the pipeline to bind in place of p (p itself while nothing is ready) */
VkPipeline as_bind(VkPipeline p);
/* vkDestroyPipeline(A), before the real call: *pp / *pm = what the caller destroys (VK_NULL_HANDLE none) */
void as_take(VkDevice dev, VkPipeline p, VkPipeline* pp, VkPipeline* pm);
void as_layout_destroyed(VkDevice dev, VkPipelineLayout lay);
void as_device_destroy(VkDevice dev, PFN_vkDestroyPipeline dp);
/* 0.8.1: vkDestroyShaderModule of the app, before the real call (async on only). 1 = a background job still uses this module: the
 * real destroy (dsm, with a copy of *alloc) is deferred to the last job that lets it go; 0 = destroy it now. */
int as_module_destroy(VkDevice dev, VkShaderModule mod, const VkAllocationCallbacks* alloc, PFN_vkDestroyShaderModule dsm);
/* queued + running jobs (the notice) */
int as_pending(void);
/* a hash whose patched pipeline the driver refused (the caller adds it to its refusal list); returns 0 when none */
uint32_t as_take_refused(void);
/* BBPort: the same, + *motion = the job's form (HtAsJobIn.form) */
uint32_t as_take_refused_f(int* motion);
/* the jobs of a shader hash in this run: 0 none, 1 one is not finished yet, 2 finished (ok) */
int as_hash_state(uint32_t hash);
/* the 1 s line */
void as_text(char* o, int n);
typedef struct HtAsCounts {
    int32_t submitted, queued, now, done, failed, cancelled, orphaned, lost, binds_ready, binds_pending, bumps, layout_waits, layout_drops,
        peak_pending, untracked, mods_deferred, mods_freed, mods_full;
    int32_t vs_jobs, vs_done; /* w010: jobs with the marked VS, and the ones made */
} HtAsCounts;
int as_before_first_draw(void);
void as_counts(HtAsCounts* c);
/* test only: a pause before each job (ms), so a test can bind before ready */
void as_test_delay(int ms);
