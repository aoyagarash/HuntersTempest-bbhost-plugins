/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_l1a.inc - HTL-1A (w013L 0.9.6L): Lantern's shader-module names. #included into htwet_top.c (after
 * create_graphics_pipelines_core, so every static of htwet_top.c is visible); everything here runs in Lantern mode only (the call
 * sites in htwet_top.c check htl_mode() first; shadPS4 mode and the other-exe mode never reach this file).
 *
 * Lantern 0.9.43 (bb-probe.exe a1ade72c..., Lantern_Naming_Study_20261126): PipelineCache::CompileModule creates a module
 * (vkCreateShaderModule) and then, on the SAME thread with no other Vulkan call in between, names it "{stage}_{hash:#018x}_{perm}"
 * (vkSetDebugUtilsObjectNameEXT, resolved through vkGetInstanceProcAddr and again through vkGetDeviceProcAddr: both are this DLL's).
 * Modules warm-loaded from the cache at boot (LoadPipelineStage) get no name: M1 / M2 (HTL-1) stay for them.
 *   1. vkCreateShaderModule (create_shader_module -> l1a_note): the module this thread just made is remembered until the next module
 *      this thread makes: UNKNOWN (not identified by M1 / M2: handle + a copy of its code), PATCHED (identified and handled by M1 / M2:
 *      handle + hash, for the agreement check) or KNOWN (M1 knows its content as a non-target: handle + hash). OpString modules
 *      (shadPS4's shape: the POM floors and effects Lantern recompiles) and HTL-1's untouched ones (SKIP) are never remembered.
 *   2. vkSetDebugUtilsObjectNameEXT (set_object_name -> l1a_name, after the name was forwarded): only a SHADER_MODULE name of exactly
 *      ^(fs|vs)_0x[0-9a-f]{16}_[0-9]+$ on exactly this thread's last module counts. UNKNOWN + a target hash (the floors / enemy
 *      families of htl_prepare, without the POM floors 053bbf3b / 08ccd4c7) -> N1-N4 (htl_normalize with the name's hash) -> the same
 *      patchers as the M1 path (L7 on) -> registered:
 *        async_compile = 1 (default): the patched code goes into the app's module's w006 entry (pm_add2 + em), exactly what the M1
 *                                     path makes: the existing background copy is made and bound later;
 *        async_compile = 0           : a TWIN module (the real vkCreateShaderModule of the patched code, pm / em entries as the M1
 *                                     path's patched module); vkCreateGraphicsPipelines gets the twin in place of the app's module.
 *      PATCHED / KNOWN: the name's hash must equal M1's (M2's); a difference is logged and M1 (M2) is used.
 *   3. vkCreateGraphicsPipelines (any thread, l1a_create_pipelines): stages whose module has a twin get the twin (under the lock: busy
 *      count); the app keeps its own handles; everything below is w012L's pipeline code with the swapped create infos.
 *   4. vkDestroyShaderModule of the app's module: its twin is destroyed (after the last pipeline call that still uses it) and its
 *      mapping dropped; vkDestroyDevice: every twin / record of the device.
 * No Vulkan call while a lock of this file is held. Debug DLL only: the pipeline layout names "Graphics PipelineLayout fs_0x...,..."
 * are compared with the 1A stages of each pipeline (log only). */

enum { L1A_REC_NONE = 0, L1A_REC_UNKNOWN = 1, L1A_REC_PATCHED = 2, L1A_REC_KNOWN = 3 };
#define L1A_REC 128
typedef struct L1aRec { DWORD tid; int kind, via; VkDevice dev; VkShaderModule mod; uint32_t* code; size_t bytes; uint64_t hash; ULONG64 use; } L1aRec;
static L1aRec g_l1a_rec[L1A_REC];
static ULONG64 g_l1a_clock;
static SRWLOCK g_l1a_rl = SRWLOCK_INIT;

#define L1A_TW 4096
typedef struct L1aTw { int used; /* 0 free, 1 live, 2 the app's module is gone, the twin waits for its last pipeline call */
                       VkDevice dev; VkShaderModule orig, twin; uint64_t hash; LONG busy; } L1aTw;
static L1aTw g_l1a_tw[L1A_TW];
static SRWLOCK g_l1a_tl = SRWLOCK_INIT;

static volatile LONG g_l1a_n_names, g_l1a_n_fmt, g_l1a_n_othername, g_l1a_n_othertype, g_l1a_n_norec, g_l1a_n_otherhandle, g_l1a_n_nottarget,
    g_l1a_n_pom, g_l1a_n_agree, g_l1a_n_mismatch, g_l1a_n_known, g_l1a_n_patched, g_l1a_n_refused, g_l1a_n_normfail, g_l1a_n_twins,
    g_l1a_n_twin_freed, g_l1a_n_deferred, g_l1a_n_swapped, g_l1a_n_swapcalls, g_l1a_n_copies, g_l1a_n_evicted, g_l1a_n_full, g_l1a_n_nomem,
    g_l1a_n_drv, g_l1a_n_async, g_l1a_n_lay_ok, g_l1a_n_lay_bad, g_l1a_n_lay_none;

/* ---------------------------------------------------------------- 1. the per-thread records */
static void l1a_rec_set(VkDevice dev, VkShaderModule mod, int kind, int via, uint64_t hash, uint32_t* code, size_t bytes)
{
    const DWORD tid = GetCurrentThreadId();
    uint32_t* old = NULL;
    int i, at = -1, fr = -1, lru = -1;
    AcquireSRWLockExclusive(&g_l1a_rl);
    for (i = 0; i < L1A_REC; i++) {
        if (g_l1a_rec[i].tid == tid) { at = i; break; }
        if (!g_l1a_rec[i].tid) { if (fr < 0) fr = i; }
        else if (lru < 0 || g_l1a_rec[i].use < g_l1a_rec[lru].use) lru = i;
    }
    if (at < 0) {
        if (kind == L1A_REC_NONE) { ReleaseSRWLockExclusive(&g_l1a_rl); return; }
        if (fr >= 0) at = fr;
        else { at = lru; InterlockedIncrement(&g_l1a_n_evicted); }
    }
    old = g_l1a_rec[at].code;
    memset(&g_l1a_rec[at], 0, sizeof g_l1a_rec[at]);
    if (kind != L1A_REC_NONE) {
        g_l1a_rec[at].tid = tid;
        g_l1a_rec[at].kind = kind;
        g_l1a_rec[at].via = via;
        g_l1a_rec[at].dev = dev;
        g_l1a_rec[at].mod = mod;
        g_l1a_rec[at].code = code;
        g_l1a_rec[at].bytes = bytes;
        g_l1a_rec[at].hash = hash;
        g_l1a_rec[at].use = ++g_l1a_clock;
    }
    ReleaseSRWLockExclusive(&g_l1a_rl);
    if (old) HeapFree(GetProcessHeap(), 0, old);
}

/* 1 = this thread's record names (dev, mod): moved into *out (the caller owns out->code); 2 = this thread's record is another module;
 * 0 = this thread has no record */
static int l1a_take(VkDevice dev, VkShaderModule mod, L1aRec* out)
{
    const DWORD tid = GetCurrentThreadId();
    int i, r = 0;
    AcquireSRWLockExclusive(&g_l1a_rl);
    for (i = 0; i < L1A_REC; i++)
        if (g_l1a_rec[i].tid == tid) {
            if (mod && g_l1a_rec[i].dev == dev && g_l1a_rec[i].mod == mod) {
                *out = g_l1a_rec[i];
                memset(&g_l1a_rec[i], 0, sizeof g_l1a_rec[i]);
                r = 1;
            } else r = 2;
            break;
        }
    ReleaseSRWLockExclusive(&g_l1a_rl);
    return r;
}

/* the records of (dev, mod) on any thread (all = every record of dev); returns how many were dropped */
static int l1a_rec_drop(VkDevice dev, VkShaderModule mod, int all)
{
    int i, n = 0;
    AcquireSRWLockExclusive(&g_l1a_rl);
    for (i = 0; i < L1A_REC; i++)
        if (g_l1a_rec[i].tid && g_l1a_rec[i].dev == dev && (all || g_l1a_rec[i].mod == mod)) {
            if (g_l1a_rec[i].code) HeapFree(GetProcessHeap(), 0, g_l1a_rec[i].code);
            memset(&g_l1a_rec[i], 0, sizeof g_l1a_rec[i]);
            n++;
        }
    ReleaseSRWLockExclusive(&g_l1a_rl);
    return n;
}

/* create_shader_module, Lantern mode, every call: kind 0 nothing to note (another device / no data buffer / bad create info),
 * 1 HTL_PASS, 2 HTL_USE (identified by M1 / M2: lvia, hash), 3 HTL_SKIP; m1 = M1's answer for a PASS module (0 none) */
static void l1a_note(int via, VkDevice device, DevEnt* e, const VkShaderModuleCreateInfo* ci, VkResult r, VkShaderModule mod, int kind, int lvia,
                     uint64_t hash, uint64_t m1)
{
    SpvMarker mk;
    uint32_t* c;
    (void)via;
    if (r != VK_SUCCESS || !mod || !e || !e->addr || !ci || !ci->pCode || kind == 0 || kind == 3) {
        l1a_rec_set(device, VK_NULL_HANDLE, L1A_REC_NONE, 0, 0, NULL, 0); /* the next create clears this thread's record */
        return;
    }
    if (kind == 2 && lvia == HTL_VIA_POM) { l1a_rec_set(device, VK_NULL_HANDLE, L1A_REC_NONE, 0, 0, NULL, 0); return; } /* r2: a POM floor (OpString) */
    if (kind == 2) { l1a_rec_set(device, mod, L1A_REC_PATCHED, lvia, hash, NULL, 0); return; }
    if (spv_marker(ci->pCode, ci->codeSize, &mk) != SPV_NO_MARKER) { l1a_rec_set(device, VK_NULL_HANDLE, L1A_REC_NONE, 0, 0, NULL, 0); return; }
    if (m1) { l1a_rec_set(device, mod, L1A_REC_KNOWN, HTL_VIA_M1, m1, NULL, 0); return; }
    c = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, ci->codeSize);
    if (!c) {
        InterlockedIncrement(&g_l1a_n_nomem);
        l1a_rec_set(device, VK_NULL_HANDLE, L1A_REC_NONE, 0, 0, NULL, 0);
        return;
    }
    memcpy(c, ci->pCode, ci->codeSize);
    InterlockedIncrement(&g_l1a_n_copies);
    l1a_rec_set(device, mod, L1A_REC_UNKNOWN, HTL_VIA_NONE, 0, c, ci->codeSize);
}

/* ---------------------------------------------------------------- 2. the 1A modules (twins) */
static int g_l1a_ntw; /* high-water mark (written under g_l1a_tl; read without it only as a hint) */

static int l1a_tw_add(VkDevice dev, VkShaderModule orig, VkShaderModule twin, uint64_t hash)
{
    int i, ok = 0;
    AcquireSRWLockExclusive(&g_l1a_tl);
    for (i = 0; i < g_l1a_ntw; i++)
        if (!g_l1a_tw[i].used) break;
    if (i < L1A_TW) {
        g_l1a_tw[i].used = 1;
        g_l1a_tw[i].dev = dev;
        g_l1a_tw[i].orig = orig;
        g_l1a_tw[i].twin = twin;
        g_l1a_tw[i].hash = hash;
        g_l1a_tw[i].busy = 0;
        if (i == g_l1a_ntw) g_l1a_ntw++;
        ok = 1;
    }
    ReleaseSRWLockExclusive(&g_l1a_tl);
    if (!ok) InterlockedIncrement(&g_l1a_n_full);
    return ok;
}

static void l1a_twin_kill(int via, VkDevice device, VkShaderModule twin)
{
    DevEnt* e;
    PFN_vkDestroyShaderModule dsm = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e);
    pm_remove(device, twin, 0); /* before the handle can come back for another module */
    em_remove(device, twin, 0);
    if (dsm) dsm(device, twin, NULL);
    InterlockedIncrement(&g_l1a_n_twin_freed);
}

/* destroy_shader_module, Lantern mode: the app destroys mod */
static void l1a_destroyed(int via, VkDevice device, VkShaderModule mod)
{
    VkShaderModule kill = VK_NULL_HANDLE;
    int i;
    if (!mod) return;
    l1a_rec_drop(device, mod, 0);
    if (!g_l1a_ntw) return;
    AcquireSRWLockExclusive(&g_l1a_tl);
    for (i = 0; i < g_l1a_ntw; i++)
        if (g_l1a_tw[i].used == 1 && g_l1a_tw[i].dev == device && g_l1a_tw[i].orig == mod) {
            if (g_l1a_tw[i].twin && g_l1a_tw[i].busy > 0) { g_l1a_tw[i].used = 2; InterlockedIncrement(&g_l1a_n_deferred); }
            else { kill = g_l1a_tw[i].twin; memset(&g_l1a_tw[i], 0, sizeof g_l1a_tw[i]); }
            break;
        }
    ReleaseSRWLockExclusive(&g_l1a_tl);
    if (kill) l1a_twin_kill(via, device, kill);
}

/* destroy_device, Lantern mode: every twin and record of the device */
static void l1a_device_gone(int via, VkDevice device)
{
    VkShaderModule kill[64];
    int i, n, more = 1, nk = 0, nrec;
    char t[900];
    nrec = l1a_rec_drop(device, VK_NULL_HANDLE, 1);
    while (more) {
        n = 0;
        more = 0;
        AcquireSRWLockExclusive(&g_l1a_tl);
        for (i = 0; i < g_l1a_ntw; i++)
            if (g_l1a_tw[i].used && g_l1a_tw[i].dev == device) {
                if (n >= 64) { more = 1; break; }
                if (g_l1a_tw[i].twin) kill[n++] = g_l1a_tw[i].twin;
                memset(&g_l1a_tw[i], 0, sizeof g_l1a_tw[i]);
            }
        ReleaseSRWLockExclusive(&g_l1a_tl);
        for (i = 0; i < n; i++) l1a_twin_kill(via, device, kill[i]);
        nk += n;
    }
    l1a_text(t, (int)sizeof t);
    htlog_printf("[1a] vkDestroyDevice: %d twin module(s) destroyed with the device, %d thread record(s) dropped; %s", nk, nrec, t);
}

/* ---------------------------------------------------------------- 3. the patch (the M1 path's calls, with the name's hash) */
/* the patched code pc (pw words) of the app's module orig (original code code / bytes): async = orig's w006 entry (as the M1 path);
 * sync = a twin module. fam >= 0: an enemy family (em entry). 1 = registered; *drv = the driver's answer for the twin */
static int l1a_register(int via, VkDevice device, VkShaderModule orig, const uint32_t* code, size_t bytes, uint32_t h, uint64_t hash64,
                        const uint32_t* pc, size_t pw, int fam, int gloss, int colour, int dry, VkResult* drv)
{
    uint32_t* keep = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, bytes);
    *drv = VK_SUCCESS;
    if (!keep) { InterlockedIncrement(&g_l1a_n_nomem); return 0; }
    memcpy(keep, code, bytes);
    if (g_async) {
        uint32_t* pk = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, pw * 4u);
        if (!pk) { HeapFree(GetProcessHeap(), 0, keep); InterlockedIncrement(&g_l1a_n_nomem); return 0; }
        memcpy(pk, pc, pw * 4u);
        if (!pm_add2(device, orig, keep, bytes, h, pk, pw * 4u)) {
            HeapFree(GetProcessHeap(), 0, pk);
            HeapFree(GetProcessHeap(), 0, keep);
            InterlockedIncrement(&g_l1a_n_full);
            return 0;
        }
        if (fam >= 0) {
            em_add_b(device, orig, fam, 1, gloss, colour);
            if (dry) em_set_dry(device, orig);
        }
        (void)l1a_tw_add(device, orig, VK_NULL_HANDLE, hash64); /* counters / destroy / the debug layout check only */
        InterlockedIncrement(&g_l1a_n_async);
        return 1;
    }
    {
        DevEnt* e2;
        PFN_vkCreateShaderModule csm = (PFN_vkCreateShaderModule)dev_real(device, F_CreateShaderModule, via, &e2);
        PFN_vkDestroyShaderModule dsm = (PFN_vkDestroyShaderModule)dev_real(device, F_DestroyShaderModule, via, &e2);
        VkShaderModuleCreateInfo mi;
        VkShaderModule tw = VK_NULL_HANDLE;
        VkResult r;
        memset(&mi, 0, sizeof mi);
        mi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        mi.codeSize = pw * 4u;
        mi.pCode = pc;
        r = (csm && dsm) ? csm(device, &mi, NULL, &tw) : VK_ERROR_INITIALIZATION_FAILED;
        if (r != VK_SUCCESS || !tw) { HeapFree(GetProcessHeap(), 0, keep); *drv = r != VK_SUCCESS ? r : VK_ERROR_UNKNOWN; return 0; }
        if (!pm_add(device, tw, keep, bytes, h)) {
            dsm(device, tw, NULL);
            HeapFree(GetProcessHeap(), 0, keep);
            InterlockedIncrement(&g_l1a_n_full);
            return 0;
        }
        if (fam >= 0) {
            em_add_b(device, tw, fam, 1, gloss, colour);
            if (dry) em_set_dry(device, tw);
        }
        if (!l1a_tw_add(device, orig, tw, hash64)) {
            pm_remove(device, tw, 0); /* frees keep */
            em_remove(device, tw, 0);
            dsm(device, tw, NULL);
            return 0;
        }
        InterlockedIncrement(&g_l1a_n_twins);
        return 1;
    }
}

/* an enemy family (create_enemy_module's WET / DRY path; the VS dry mark is off in Lantern mode) */
static void l1a_enemy(int via, VkDevice device, DevEnt* e, VkShaderModule orig, const uint32_t* code, size_t bytes, const uint32_t* sp, size_t sw,
                      const char* name)
{
    SpvMarker mk;
    int fam, rc, first;
    uint32_t* pc = NULL;
    size_t pw = 0;
    HtEPatchInfo inf;
    char why[256];
    VkResult drv = VK_SUCCESS;
    memset(&inf, 0, sizeof inf);
    why[0] = 0;
    if (spv_marker(sp, sw * 4u, &mk) != SPV_MARKER || (fam = hte_family(mk.hash)) < 0) return; /* sp carries the name's hash (N1) */
    InterlockedIncrement(&g_n_enemy);
    first = InterlockedIncrement(&g_fam_mods[fam]) == 1;
    if (!g_enemy_start) {
        em_add(device, orig, fam, 0);
        if (first) htlog_printf("[enemy] %08x %s SKIPPED (enemy = 0 at the game start: the original is used; " HTL_1A_ID " name %s)", HTE_FAM[fam].hash, HTE_FAM[fam].name, name);
        return;
    }
    rc = HTE_REFUSED;
    if (g_dry_start && hte_dry_row(mk.hash)) {
        rc = hte_patch_ex(sp, sw, e->addr, HTE_VAR_DRY | tint_tbflag(), &pc, &pw, &inf, why, sizeof why);
        if (rc == HTE_PATCHED) inf.variant = HTE_VAR_DRY;
        else { hte_free(pc); pc = NULL; }
    }
    if(mk.hash==HT_GRASS_PS && !g_async){
        em_add(device,orig,fam,0);
        return;
    }
    if (rc != HTE_PATCHED) rc = hte_patch_ex(sp, sw, e->addr, (mk.hash==HT_GRASS_PS?HTE_VAR_GRASS_V:HTE_VAR_WET) | tint_tbflag(), &pc, &pw, &inf, why, sizeof why);
    if (rc == HTE_PATCHED && is_bad((uint32_t)mk.hash)) {
        rc = HTE_REFUSED;
        _snprintf_s(why, sizeof why, _TRUNCATE, "the driver refused this kind's patched code before");
    }
    if (rc == HTE_PATCHED) {
        if (l1a_register(via, device, orig, code, bytes, (uint32_t)mk.hash, mk.hash, pc, pw, fam, inf.paint_set == 0 ? inf.paint_binding : -1,
                         inf.colour_set == 0 ? inf.colour_binding : -1, inf.variant == HTE_VAR_DRY, &drv)) {
            InterlockedIncrement(&g_n_epatched);
            InterlockedIncrement(&g_fam_ok[fam]);
            InterlockedIncrement(&g_l1a_n_patched);
            if (inf.kfill) InterlockedIncrement(&g_n_ekfill);
            if (inf.variant == HTE_VAR_DRY) InterlockedIncrement(&g_n_dry_fs);
            if (first || g_cfg.log_level >= 2)
                htlog_printf("[enemy] %08x %s PATCHED by its Lantern name %s (" HTL_1A_ID ", %s; mode %s%s%s%s, fs_in_attr%u position; %u -> %u words, thread %lu)",
                             HTE_FAM[fam].hash, HTE_FAM[fam].name, name, g_async ? "for the background copy" : "twin module for the pipelines",
                             inf.mode_d ? "D paint" : "P post", inf.mode_d ? (inf.kfill ? ", k fill" : ", NO k fill: ") : "", inf.mode_d && !inf.kfill ? inf.kwhy : "",
                             inf.tint_tb ? ", Tint white (HTEW-TB-1)" : ", Tint by reason", (unsigned)HTE_FAM[fam].pos, inf.words_in, inf.words_out,
                             GetCurrentThreadId());
            hte_free(pc);
            return;
        }
        if (drv != VK_SUCCESS) {
            InterlockedIncrement(&g_n_drv_refused);
            InterlockedIncrement(&g_l1a_n_drv);
            bad_add((uint32_t)mk.hash);
            htlog_printf("[enemy] %08x: the driver refused the twin module (vkCreateShaderModule %d): the original is used, this kind is not "
                         "patched again (" HTL_1A_ID ")", HTE_FAM[fam].hash, (int)drv);
        } else htlog_printf("[enemy] %08x: " HTL_1A_ID " tracking table full or no memory: the original is used", HTE_FAM[fam].hash);
        hte_free(pc);
        InterlockedIncrement(&g_n_erefused);
        InterlockedIncrement(&g_fam_ref[fam]);
        InterlockedIncrement(&g_l1a_n_refused);
        em_add(device, orig, fam, 0);
        return;
    }
    InterlockedIncrement(&g_n_erefused);
    InterlockedIncrement(&g_l1a_n_refused);
    if (InterlockedIncrement(&g_fam_ref[fam]) == 1 || g_cfg.log_level >= 2)
        htlog_printf("[enemy] %08x %s REFUSED (the original is used; " HTL_1A_ID " name %s): %s", HTE_FAM[fam].hash, HTE_FAM[fam].name, name, why);
    hte_free(pc);
    em_add(device, orig, fam, 0);
}

/* the floor path (create_shader_module's), else the enemy path */
static void l1a_patch(int via, VkDevice device, DevEnt* e, VkShaderModule orig, const uint32_t* code, size_t bytes, uint64_t hash, const char* name)
{
    uint32_t *lan = NULL, *pc = NULL;
    size_t lw = 0, pw = 0;
    HtPatchInfo inf;
    char why[256];
    int rc;
    VkResult drv = VK_SUCCESS;
    memset(&inf, 0, sizeof inf);
    why[0] = 0;
    if (!htl_normalize(code, bytes / 4u, hash, &lan, &lw)) {
        if (InterlockedIncrement(&g_l1a_n_normfail) <= 8)
            htlog_printf("[1a] %08llx (%s): the module could not be normalised (unexpected layout): untouched", (unsigned long long)hash, name);
        return;
    }
    rc = htp_patch_ex(lan, lw, e->addr, g_ib_tmpl, &pc, &pw, &inf, why, sizeof why);
    if (rc == HTP_NOT_FLOOR) {
        htp_free(pc);
        l1a_enemy(via, device, e, orig, code, bytes, lan, lw, name);
        htl_free(lan);
        return;
    }
    {
        const uint32_t h = (uint32_t)inf.hash;
        const int first = first_seen(h);
        InterlockedIncrement(&g_n_floor);
        if (rc == HTP_PATCHED && is_bad(h)) {
            rc = HTP_REFUSED;
            _snprintf_s(why, sizeof why, _TRUNCATE, "the driver refused this kind's patched code before");
        }
        if (rc == HTP_PATCHED) {
            if (l1a_register(via, device, orig, code, bytes, h, hash, pc, pw, -1, -1, -1, 0, &drv)) {
                InterlockedIncrement(&g_n_patched);
                InterlockedIncrement(&g_l1a_n_patched);
                if (first || g_cfg.log_level >= 2)
                    htlog_printf("[patch] %08x PATCHED by its Lantern name %s (" HTL_1A_ID ", %s; fs_in_attr%u position, vertex normal %s, G-buffer "
                                 "normal %s; %u -> %u words, thread %lu; %s)", h, name, g_async ? "for the background copy" : "twin module for the pipelines",
                                 inf.pos_loc, inf.has_vn ? "yes" : "none", inf.has_fc0 ? "yes" : "none", inf.words_in, inf.words_out,
                                 GetCurrentThreadId(), "WET-16");
            } else if (drv != VK_SUCCESS) {
                InterlockedIncrement(&g_n_drv_refused);
                InterlockedIncrement(&g_l1a_n_drv);
                InterlockedIncrement(&g_l1a_n_refused);
                bad_add(h);
                htlog_printf("[patch] %08x: the driver refused the twin module (vkCreateShaderModule %d): the original is used, this kind is "
                             "not patched again (" HTL_1A_ID ")", h, (int)drv);
            } else {
                InterlockedIncrement(&g_l1a_n_refused);
                htlog_printf("[patch] %08x: " HTL_1A_ID " tracking table full or no memory: the original is used", h);
            }
        } else {
            InterlockedIncrement(&g_n_refused);
            InterlockedIncrement(&g_l1a_n_refused);
            if (first_refused(h) || g_cfg.log_level >= 2) htlog_printf("[patch] %08x REFUSED (the original is used; " HTL_1A_ID " name %s): %s", h, name, why);
        }
    }
    htp_free(pc);
    htl_free(lan);
}

/* ---------------------------------------------------------------- debug: the pipeline layout names */
#ifdef HTWET_H1_DEBUG
#define L1A_LN 4096
typedef struct L1aLay { VkDevice dev; VkPipelineLayout lay; uint64_t h[8]; int n; } L1aLay;
static L1aLay g_l1a_ln[L1A_LN];
static int g_l1a_lnn, g_l1a_lnext;
static SRWLOCK g_l1a_ll = SRWLOCK_INIT;

static void l1a_layout_named(VkDevice device, const VkDebugUtilsObjectNameInfoEXT* info)
{
    static const char P[] = "Graphics PipelineLayout ";
    const char* s = info->pObjectName;
    const VkPipelineLayout lay = (VkPipelineLayout)(uintptr_t)info->objectHandle;
    uint64_t h[8];
    int n = 0, i, at = -1;
    if (strncmp(s, P, sizeof P - 1)) return;
    s += sizeof P - 1;
    while (*s && n < 8) {
        const char* u = s;
        uint64_t v = 0;
        int d = 0;
        while (*u && *u != '_' && *u != ',') u++;
        if (u[0] != '_' || u[1] != '0' || u[2] != 'x') break;
        u += 3;
        while (d < 16 && ((*u >= '0' && *u <= '9') || (*u >= 'a' && *u <= 'f'))) {
            v = v * 16u + (uint64_t)(*u <= '9' ? *u - '0' : *u - 'a' + 10);
            u++;
            d++;
        }
        if (d != 16) break;
        h[n++] = v;
        if (*u != ',') break;
        s = u + 1;
    }
    if (!n || !lay) return;
    AcquireSRWLockExclusive(&g_l1a_ll);
    for (i = 0; i < g_l1a_lnn; i++)
        if (g_l1a_ln[i].dev == device && g_l1a_ln[i].lay == lay) { at = i; break; }
    if (at < 0) {
        if (g_l1a_lnn < L1A_LN) at = g_l1a_lnn++;
        else { at = g_l1a_lnext; g_l1a_lnext = (g_l1a_lnext + 1) % L1A_LN; }
    }
    g_l1a_ln[at].dev = device;
    g_l1a_ln[at].lay = lay;
    g_l1a_ln[at].n = n;
    memcpy(g_l1a_ln[at].h, h, sizeof h);
    ReleaseSRWLockExclusive(&g_l1a_ll);
}

/* every 1A stage (hs != 0) of each pipeline must be listed in its layout's name (log only) */
static void l1a_layout_check(VkDevice device, uint32_t count, const VkGraphicsPipelineCreateInfo* cis, const uint64_t* hs)
{
    uint32_t i, k, at = 0;
    for (i = 0; i < count; i++) {
        uint64_t lh[8];
        int ln = -1, j, any = 0;
        if (!cis[i].pStages || cis[i].stageCount > 8u) continue;
        for (k = 0; k < cis[i].stageCount; k++) any |= hs[at + k] != 0;
        if (any) {
            AcquireSRWLockShared(&g_l1a_ll);
            for (j = 0; j < g_l1a_lnn; j++)
                if (g_l1a_ln[j].dev == device && g_l1a_ln[j].lay == cis[i].layout) { ln = g_l1a_ln[j].n; memcpy(lh, g_l1a_ln[j].h, sizeof lh); break; }
            ReleaseSRWLockShared(&g_l1a_ll);
            for (k = 0; k < cis[i].stageCount; k++) {
                int found = 0;
                if (!hs[at + k]) continue;
                if (ln < 0) { InterlockedIncrement(&g_l1a_n_lay_none); continue; }
                for (j = 0; j < ln; j++) found |= lh[j] == hs[at + k];
                if (found) InterlockedIncrement(&g_l1a_n_lay_ok);
                else if (InterlockedIncrement(&g_l1a_n_lay_bad) <= 8)
                    htlog_printf("[1a] debug: the name of pipeline layout %p does not list the 1A stage %016llx", (void*)cis[i].layout,
                                 (unsigned long long)hs[at + k]);
            }
        }
        at += cis[i].stageCount;
    }
}
#endif

/* ---------------------------------------------------------------- 2. the name call (set_object_name, after the real call) */
static void l1a_name(int via, VkDevice device, DevEnt* e, const VkDebugUtilsObjectNameInfoEXT* info)
{
    L1aRec rc;
    int st = 0, t;
    uint64_t h = 0;
    uint32_t perm = 0;
    char nm[48];
    if (!info || info->sType != VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT || !info->pObjectName) return;
#ifdef HTWET_H1_DEBUG
    if (info->objectType == VK_OBJECT_TYPE_PIPELINE_LAYOUT) { l1a_layout_named(device, info); return; }
#endif
    if (info->objectType != VK_OBJECT_TYPE_SHADER_MODULE) {
        if (htl_name_parse(info->pObjectName, &st, &h, &perm)) InterlockedIncrement(&g_l1a_n_othertype);
        return;
    }
    InterlockedIncrement(&g_l1a_n_names);
    if (!htl_name_parse(info->pObjectName, &st, &h, &perm)) { InterlockedIncrement(&g_l1a_n_othername); return; }
    InterlockedIncrement(&g_l1a_n_fmt);
    memset(&rc, 0, sizeof rc);
    t = l1a_take(device, (VkShaderModule)(uintptr_t)info->objectHandle, &rc);
    if (t == 0) { InterlockedIncrement(&g_l1a_n_norec); return; }
    if (t == 2) { /* not the module this thread just made: Lantern's name is not trusted for it */
        if (InterlockedIncrement(&g_l1a_n_otherhandle) <= 4)
            htlog_printf("[1a] %s names another handle than the module this thread made last: not used", info->pObjectName);
        return;
    }
    strncpy_s(nm, sizeof nm, info->pObjectName, _TRUNCATE);
    if (rc.kind == L1A_REC_PATCHED || rc.kind == L1A_REC_KNOWN) { /* M1 (M2) identified it: the name must agree; M1 (M2) wins */
        if (rc.hash == h) InterlockedIncrement(rc.kind == L1A_REC_PATCHED ? &g_l1a_n_agree : &g_l1a_n_known);
        else if (InterlockedIncrement(&g_l1a_n_mismatch) <= 8 || g_cfg.log_level >= 2)
            htlog_printf("[1a] MISMATCH: %s identified the module as %016llx, Lantern's name says %s: %s is used", rc.via == HTL_VIA_M2 ? "M2" : "M1",
                         (unsigned long long)rc.hash, nm, rc.via == HTL_VIA_M2 ? "M2" : "M1");
        if (rc.code) HeapFree(GetProcessHeap(), 0, rc.code);
        return;
    }
    if (st==1 && rc.code)grass_note(device,rc.mod,rc.code,rc.bytes,h);
    if (!htl_is_target(h)) InterlockedIncrement(&g_l1a_n_nottarget);
    else if (htl_is_pom(h)) {
        if (InterlockedIncrement(&g_l1a_n_pom) <= 2 || g_cfg.log_level >= 2)
            htlog_printf("[1a] %s: a POM floor (053bbf3b / 08ccd4c7) in Lantern's own form: not patched through its name (r2: the shadPS4-shape POM floors are)", nm);
    } else if (e && e->addr && rc.code)
        l1a_patch(via, device, e, rc.mod, rc.code, rc.bytes, h, nm);
    if (rc.code) HeapFree(GetProcessHeap(), 0, rc.code);
}

/* ---------------------------------------------------------------- 3. vkCreateGraphicsPipelines: the twins in place of the app's modules */
static VkResult l1a_create_pipelines(int via, VkDevice device, VkPipelineCache cache, uint32_t count, const VkGraphicsPipelineCreateInfo* cis,
                                     const VkAllocationCallbacks* alloc, VkPipeline* pipes)
{
    HANDLE hp = GetProcessHeap();
    uint32_t i, k, tot = 0, at;
    int nsw = 0, nany = 0, nkill = 0, j;
    unsigned char* blk;
    int* slot;
    uint64_t* hs;
    VkShaderModule *tw, *kill;
    VkGraphicsPipelineCreateInfo* gi = NULL;
    VkPipelineShaderStageCreateInfo* st = NULL;
    VkResult r;
    for (i = 0; i < count; i++)
        if (cis[i].pStages && cis[i].stageCount <= 8u) tot += cis[i].stageCount;
    if (!tot) return create_graphics_pipelines_core(via, device, cache, count, cis, alloc, pipes, cis);
    blk = (unsigned char*)HeapAlloc(hp, HEAP_ZERO_MEMORY, (size_t)tot * (sizeof(int) + sizeof(uint64_t) + 2u * sizeof(VkShaderModule)));
    if (!blk) { InterlockedIncrement(&g_l1a_n_nomem); return create_graphics_pipelines_core(via, device, cache, count, cis, alloc, pipes, cis); }
    hs = (uint64_t*)blk;
    tw = (VkShaderModule*)(blk + (size_t)tot * sizeof(uint64_t));
    kill = tw + tot;
    slot = (int*)(kill + tot);
    AcquireSRWLockExclusive(&g_l1a_tl);
    for (i = 0, at = 0; i < count; i++) {
        if (!cis[i].pStages || cis[i].stageCount > 8u) continue;
        for (k = 0; k < cis[i].stageCount; k++, at++) {
            const VkShaderModule m = cis[i].pStages[k].module;
            slot[at] = -1;
            if (!m) continue;
            for (j = 0; j < g_l1a_ntw; j++)
                if (g_l1a_tw[j].used == 1 && g_l1a_tw[j].dev == device && g_l1a_tw[j].orig == m) {
                    hs[at] = g_l1a_tw[j].hash;
                    nany++;
                    if (g_l1a_tw[j].twin && !g_async) { tw[at] = g_l1a_tw[j].twin; slot[at] = j; g_l1a_tw[j].busy++; nsw++; }
                    break;
                }
        }
    }
    ReleaseSRWLockExclusive(&g_l1a_tl);
#ifdef HTWET_H1_DEBUG
    if (nany) l1a_layout_check(device, count, cis, hs);
#else
    (void)nany;
#endif
    if (nsw) {
        gi = (VkGraphicsPipelineCreateInfo*)HeapAlloc(hp, 0, (size_t)count * sizeof *gi);
        st = (VkPipelineShaderStageCreateInfo*)HeapAlloc(hp, 0, (size_t)tot * sizeof *st);
        if (gi && st) {
            memcpy(gi, cis, (size_t)count * sizeof *gi);
            for (i = 0, at = 0; i < count; i++) {
                if (!cis[i].pStages || cis[i].stageCount > 8u) continue;
                memcpy(st + at, cis[i].pStages, cis[i].stageCount * sizeof *st);
                for (k = 0; k < cis[i].stageCount; k++)
                    if (tw[at + k]) st[at + k].module = tw[at + k];
                gi[i].pStages = st + at;
                at += cis[i].stageCount;
            }
            InterlockedIncrement(&g_l1a_n_swapcalls);
            InterlockedAdd(&g_l1a_n_swapped, nsw);
        } else {
            InterlockedIncrement(&g_l1a_n_nomem);
            if (gi) HeapFree(hp, 0, gi);
            if (st) HeapFree(hp, 0, st);
            gi = NULL;
            st = NULL;
        }
    }
    r = create_graphics_pipelines_core(via, device, cache, count, gi ? gi : cis, alloc, pipes, cis);
    if (nsw) { /* the twins' busy counts; a twin whose app module went meanwhile goes now */
        AcquireSRWLockExclusive(&g_l1a_tl);
        for (at = 0; at < tot; at++) {
            L1aTw* x;
            if (slot[at] < 0) continue;
            x = &g_l1a_tw[slot[at]];
            if (x->busy > 0) x->busy--;
            if (x->used == 2 && x->busy == 0) { kill[nkill++] = x->twin; memset(x, 0, sizeof *x); }
        }
        ReleaseSRWLockExclusive(&g_l1a_tl);
        for (j = 0; j < nkill; j++) l1a_twin_kill(via, device, kill[j]);
    }
    if (gi) HeapFree(hp, 0, gi);
    if (st) HeapFree(hp, 0, st);
    HeapFree(hp, 0, blk);
    return r;
}

static void l1a_text(char* o, int n)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE,
                HTL_1A_ID ": module names %ld (Lantern format %ld, other %ld; Lantern format on other object types %ld), patched %ld (%s; refused %ld, "
                "driver refused %ld, normalise failed %ld), M1/M2 agree %ld, known to M1 %ld, MISMATCH %ld (M1/M2 used), no module of this thread %ld, "
                "another handle %ld, not a target %ld, POM floor %ld; twins made %ld, freed %ld (deferred %ld), live %ld; pipeline calls with a twin "
                "%ld (stages %ld); code copies %ld, evicted %ld, table full %ld, no memory %ld"
#ifdef HTWET_H1_DEBUG
                "; debug layout names: listed %ld, NOT listed %ld, no layout name %ld"
#endif
                , g_l1a_n_names, g_l1a_n_fmt, g_l1a_n_othername, g_l1a_n_othertype, g_l1a_n_patched, g_async ? "background copies" : "twin modules",
                g_l1a_n_refused, g_l1a_n_drv, g_l1a_n_normfail, g_l1a_n_agree, g_l1a_n_known, g_l1a_n_mismatch, g_l1a_n_norec, g_l1a_n_otherhandle,
                g_l1a_n_nottarget, g_l1a_n_pom, g_l1a_n_twins, g_l1a_n_twin_freed, g_l1a_n_deferred, g_l1a_n_twins - g_l1a_n_twin_freed,
                g_l1a_n_swapcalls, g_l1a_n_swapped, g_l1a_n_copies, g_l1a_n_evicted, g_l1a_n_full, g_l1a_n_nomem
#ifdef HTWET_H1_DEBUG
                , g_l1a_n_lay_ok, g_l1a_n_lay_bad, g_l1a_n_lay_none
#endif
    );
}

/* the wrapper (shadPS4 mode, the other-exe mode and Lantern without 1A modules: the w012L function as it is) */
static VkResult create_graphics_pipelines(int via, VkDevice device, VkPipelineCache cache, uint32_t count, const VkGraphicsPipelineCreateInfo* cis,
                                          const VkAllocationCallbacks* alloc, VkPipeline* pipes)
{
    if (!htl_mode() || !g_l1a_ntw || !cis || !count || !pipes) return create_graphics_pipelines_core(via, device, cache, count, cis, alloc, pipes, cis);
    return l1a_create_pipelines(via, device, cache, count, cis, alloc, pipes);
}
