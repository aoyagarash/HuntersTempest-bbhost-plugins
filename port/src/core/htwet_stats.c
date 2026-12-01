/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_stats.c - counters of the watch layer: shader modules by shadPS4 hash, the 80 floor hashes and the 2 enemy
 * PS of the ground-wet table, variants (distinct SPIR-V per hash), run-time debug names, pipelines.
 * Everything is observation only. Never calls Vulkan. All tables are static (about 1.2 MB of .bss). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <string.h>
#include <stdio.h>
#include "htwet_layer.h"
#include "htwet_log.h"
#include "htwet_spv.h"
#include "ht_wet_hashes.h"

#define NWATCH (HT_WET_FLOOR_COUNT + HT_WET_ENEMY_COUNT)
#define MAXVAR 16
#define MOD_CAP 32768u /* power of two */
#define MOD_MASK (MOD_CAP - 1u)
#define MOD_LIMIT (MOD_CAP / 4u * 3u)
#define HSET_CAP 16384u
#define HSET_MASK (HSET_CAP - 1u)
#define HSET_LIMIT (HSET_CAP / 4u * 3u)
#define LOG_FIRST 10u

static const char* const FAMILY[9] = {"Bump", "Mul", "MulMask", "DirtMask", "Emi", "Snow", "Snow_Gbuf2", "Burn", "Pom"};

typedef struct Variant {
    uint64_t fnv;
    uint32_t words, out_mask, in_mask, count;
    int exec;
    int dev_thread;
} Variant;

typedef struct Watch {
    uint32_t hash;
    int enemy, family, attr;
    uint32_t created, failed, destroyed, named, pipelines;
    uint32_t stage_mask, perm_mask, nvar, var_overflow;
    double first_s;
    Variant var[MAXVAR];
} Watch;

typedef struct ModEnt {
    uint64_t handle, dev;
    int32_t widx; /* -1: not watched */
    uint8_t used, named, pad[2];
} ModEnt;

typedef struct HEnt {
    uint64_t hash;
    uint32_t created;
    uint8_t used, stage_mask, pad[2];
} HEnt;

typedef struct Counters {
    uint32_t calls, ok, failed, game, host, bad, live, untracked, destroyed;
    uint32_t per_stage[7];
    uint32_t name_calls, named_game, named_unknown;
    uint32_t pipe_calls, pipe_infos, pipe_ok, pipe_failed, pipe_watched, pipe_inline;
    uint32_t hashes, hash_overflow, highbits;
    uint32_t errors;
    uint64_t bytes;
    char last_error[128];
} Counters;

static SRWLOCK g_lock = SRWLOCK_INIT;
static Watch g_w[NWATCH];
static ModEnt g_mod[MOD_CAP];
static HEnt g_hset[HSET_CAP];
static Counters C;
static uint32_t g_gen, g_final_gen = 0xffffffffu;
static volatile LONG g_final_busy;
/* snapshot for the final summary (only one final at a time) */
static Watch g_snap_w[NWATCH];
static Counters g_snap_c;

static uint64_t mix64(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}

void st_init(void)
{
    int i;
    AcquireSRWLockExclusive(&g_lock);
    for (i = 0; i < HT_WET_FLOOR_COUNT; i++) {
        g_w[i].hash = HT_WET_FLOOR_HASHES[i];
        g_w[i].enemy = 0;
        g_w[i].family = HT_WET_FLOOR_FAMILY[i];
        g_w[i].attr = HT_WET_FLOOR_ATTR[i];
    }
    for (i = 0; i < HT_WET_ENEMY_COUNT; i++) {
        g_w[HT_WET_FLOOR_COUNT + i].hash = HT_WET_ENEMY_HASHES[i];
        g_w[HT_WET_FLOOR_COUNT + i].enemy = 1;
        g_w[HT_WET_FLOOR_COUNT + i].family = -1;
        g_w[HT_WET_FLOOR_COUNT + i].attr = -1;
    }
    ReleaseSRWLockExclusive(&g_lock);
}

/* Table match rule (research S12): upper 32 bits zero and the lower 32 bits in the table. */
static int watch_index(uint64_t h)
{
    uint32_t lo;
    int a = 0, b = HT_WET_FLOOR_COUNT - 1, j;
    if (h >> 32) return -1;
    lo = (uint32_t)h;
    while (a <= b) {
        int m = (a + b) / 2;
        if (HT_WET_FLOOR_HASHES[m] == lo) return m;
        if (HT_WET_FLOOR_HASHES[m] < lo) a = m + 1;
        else b = m - 1;
    }
    for (j = 0; j < HT_WET_ENEMY_COUNT; j++)
        if (HT_WET_ENEMY_HASHES[j] == lo) return HT_WET_FLOOR_COUNT + j;
    return -1;
}

static uint32_t mod_home(uint64_t handle, uint64_t dev) { return (uint32_t)mix64(handle ^ (dev * 0x9e3779b97f4a7c15ull)) & MOD_MASK; }

static int mod_find(uint64_t handle, uint64_t dev)
{
    uint32_t i = mod_home(handle, dev), n;
    for (n = 0; n < MOD_CAP; n++, i = (i + 1) & MOD_MASK) {
        if (!g_mod[i].used) return -1;
        if (g_mod[i].handle == handle && g_mod[i].dev == dev) return (int)i;
    }
    return -1;
}

static int mod_insert(uint64_t handle, uint64_t dev, int widx)
{
    uint32_t i = mod_home(handle, dev), n;
    for (n = 0; n < MOD_CAP; n++, i = (i + 1) & MOD_MASK) {
        if (g_mod[i].used && g_mod[i].handle == handle && g_mod[i].dev == dev) break; /* reused handle: overwrite */
        if (!g_mod[i].used) {
            if (C.live >= MOD_LIMIT) return 0;
            C.live++;
            break;
        }
    }
    if (n == MOD_CAP) return 0;
    g_mod[i].used = 1;
    g_mod[i].handle = handle;
    g_mod[i].dev = dev;
    g_mod[i].widx = widx;
    g_mod[i].named = 0;
    return 1;
}

/* Linear probing deletion with backward shift (no tombstones). */
static void mod_erase(uint32_t i)
{
    uint32_t j = i;
    for (;;) {
        uint32_t k;
        int stays;
        j = (j + 1) & MOD_MASK;
        if (!g_mod[j].used) break;
        k = mod_home(g_mod[j].handle, g_mod[j].dev);
        stays = (i <= j) ? (i < k && k <= j) : (i < k || k <= j);
        if (!stays) {
            g_mod[i] = g_mod[j];
            i = j;
        }
    }
    g_mod[i].used = 0;
    if (C.live) C.live--;
}

static void hset_add(uint64_t h, int exec)
{
    uint32_t i = (uint32_t)mix64(h) & HSET_MASK, n;
    for (n = 0; n < HSET_CAP; n++, i = (i + 1) & HSET_MASK) {
        if (g_hset[i].used && g_hset[i].hash == h) break;
        if (!g_hset[i].used) {
            if (C.hashes >= HSET_LIMIT) { C.hash_overflow++; return; }
            g_hset[i].used = 1;
            g_hset[i].hash = h;
            C.hashes++;
            break;
        }
    }
    if (n == HSET_CAP) return;
    g_hset[i].created++;
    if (exec >= 0 && exec < 6) g_hset[i].stage_mask |= (uint8_t)(1u << exec);
}

static void error_locked(const char* what)
{
    C.errors++;
    strncpy_s(C.last_error, sizeof C.last_error, what ? what : "?", _TRUNCATE);
}

void st_error(const char* what)
{
    AcquireSRWLockExclusive(&g_lock);
    error_locked(what);
    g_gen++;
    ReleaseSRWLockExclusive(&g_lock);
    htlog_printf("[error] %s", what ? what : "?");
}

static void watch_label(const Watch* w, char* out, size_t cap)
{
    if (w->enemy) _snprintf_s(out, cap, _TRUNCATE, "enemy-PS");
    else _snprintf_s(out, cap, _TRUNCATE, "%s attr%d", FAMILY[(unsigned)w->family % 9u], w->attr);
}

static void join_ext(const SpvShape* s, char* out, size_t cap)
{
    int k;
    size_t used = 0;
    out[0] = 0;
    for (k = 0; k < s->n_ext; k++) {
        int n = _snprintf_s(out + used, cap - used, _TRUNCATE, "%s%s", k ? "," : "", s->ext[k]);
        if (n < 0) return;
        used += (size_t)n;
    }
    for (k = 0; k < s->n_imp; k++) {
        int n = _snprintf_s(out + used, cap - used, _TRUNCATE, "%s%s", (k || s->n_ext) ? "," : "", s->imp[k]);
        if (n < 0) return;
        used += (size_t)n;
    }
}

void st_module_created(uint64_t devkey, VkShaderModule mod, const VkShaderModuleCreateInfo* ci, VkResult r, int dev_thread)
{
    SpvMarker m;
    SpvShape shape;
    int kind = SPV_BAD, widx = -1, vslot = -1, newvar = 0, log_bad = 0, log_fail = 0, tracked = 1;
    const uint32_t* code = NULL;
    size_t size = 0;
    uint64_t fnv = 0;
    uint32_t first_word = 0, nvar = 0;
    memset(&m, 0, sizeof m);
    memset(&shape, 0, sizeof shape);
    if (ci && ci->sType == VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO) {
        code = ci->pCode;
        size = ci->codeSize;
        kind = spv_marker(code, size, &m);
        if (code && size >= 4) first_word = code[0];
    }
    if (kind == SPV_MARKER) widx = watch_index(m.hash);
    if (widx >= 0) {
        fnv = spv_fnv1a64(code, size / 4u);
        spv_shape(code, size, &shape);
    }

    AcquireSRWLockExclusive(&g_lock);
    C.calls++;
    C.bytes += size;
    if (r == VK_SUCCESS) C.ok++;
    else { C.failed++; log_fail = C.failed <= LOG_FIRST; }
    if (kind == SPV_BAD) { C.bad++; log_bad = C.bad <= LOG_FIRST; }
    else if (kind == SPV_NO_MARKER) C.host++;
    else {
        C.game++;
        C.per_stage[(m.exec_model >= 0 && m.exec_model < 6) ? m.exec_model : 6]++;
        if (m.hash >> 32) C.highbits++;
        hset_add(m.hash, m.exec_model);
        if (r == VK_SUCCESS && mod != VK_NULL_HANDLE) {
            if (!mod_insert((uint64_t)mod, devkey, widx)) { C.untracked++; tracked = 0; }
        }
    }
    if (widx >= 0) {
        Watch* w = &g_w[widx];
        uint32_t v;
        if (r == VK_SUCCESS) w->created++;
        else w->failed++;
        if (w->created + w->failed == 1) w->first_s = htlog_seconds();
        if (m.exec_model >= 0 && m.exec_model < 6) w->stage_mask |= 1u << m.exec_model;
        for (v = 0; v < w->nvar; v++)
            if (w->var[v].fnv == fnv && w->var[v].words == m.words) break;
        if (v < w->nvar) {
            w->var[v].count++;
            vslot = (int)v;
        } else if (w->nvar < MAXVAR) {
            Variant* nv = &w->var[w->nvar];
            nv->fnv = fnv;
            nv->words = m.words;
            nv->out_mask = shape.out_loc_mask;
            nv->in_mask = shape.in_loc_mask;
            nv->count = 1;
            nv->exec = m.exec_model;
            nv->dev_thread = dev_thread;
            vslot = (int)w->nvar++;
            newvar = 1;
        } else {
            w->var_overflow++;
        }
        nvar = w->nvar;
    }
    g_gen++;
    ReleaseSRWLockExclusive(&g_lock);

    if (log_bad)
        htlog_printf("[mod] not SPIR-V or malformed (codeSize=%zu, first word 0x%08x): passed through untouched, result=%d",
                     size, first_word, (int)r);
    if (log_fail)
        htlog_printf("[mod] driver returned %d for a module (codeSize=%zu, marker=%s 0x%llx): passed through", (int)r, size,
                     kind == SPV_MARKER ? "yes" : "no", (unsigned long long)m.hash);
    if (!tracked) htlog_printf("[mod] module table full: handle 0x%llx not tracked", (unsigned long long)(uintptr_t)mod);
    if (widx >= 0 && g_cfg.log_watched_modules) {
        const Watch* w = &g_w[widx];
        char ext[400], lab[32];
        join_ext(&shape, ext, sizeof ext);
        watch_label(w, lab, sizeof lab);
        htlog_printf("[mod] %s %s 0x%08x %s result=%d handle=0x%llx words=%u fnv=%016llx variant %d/%u %s out=0x%x in=0x%x "
                     "outputs=%u inputs=%u insts=%u%s ext=%s thread=%s",
                     w->enemy ? "ENEMY" : "FLOOR", spv_stage_name(m.exec_model), w->hash, lab, (int)r,
                     (unsigned long long)(uintptr_t)mod, m.words, (unsigned long long)fnv, vslot + 1, nvar,
                     newvar ? "NEW" : (vslot >= 0 ? "same" : "overflow"), shape.out_loc_mask, shape.in_loc_mask, shape.outputs,
                     shape.inputs, shape.insts, shape.complete ? "" : " (stream incomplete)", ext[0] ? ext : "-",
                     dev_thread ? "device-thread" : "other");
    }
}

void st_module_destroyed(uint64_t devkey, VkShaderModule mod)
{
    int i;
    if (mod == VK_NULL_HANDLE) return;
    AcquireSRWLockExclusive(&g_lock);
    C.destroyed++;
    i = mod_find((uint64_t)mod, devkey);
    if (i >= 0) {
        if (g_mod[i].widx >= 0) g_w[g_mod[i].widx].destroyed++;
        mod_erase((uint32_t)i);
    }
    g_gen++;
    ReleaseSRWLockExclusive(&g_lock);
}

/* shadPS4 names run-time compiled modules "fs_0x%016x_%d" (vk_pipeline_cache.cpp:694-696); cache-loaded ones get none. */
void st_object_named(uint64_t devkey, const VkDebugUtilsObjectNameInfoEXT* info)
{
    char name[96];
    int i, widx = -1, first = 0, perm = -1;
    size_t k = 0;
    if (!info || info->objectType != VK_OBJECT_TYPE_SHADER_MODULE) {
        AcquireSRWLockExclusive(&g_lock);
        C.name_calls++;
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    name[0] = 0;
    if (info->pObjectName) {
        while (k < sizeof name - 1 && info->pObjectName[k]) { name[k] = info->pObjectName[k]; k++; }
        name[k] = 0;
    }
    {
        /* permutation index after the last '_' */
        int j = (int)k - 1, v = 0, digits = 0;
        while (j >= 0 && name[j] >= '0' && name[j] <= '9') j--;
        if (j >= 0 && name[j] == '_') {
            int q;
            for (q = j + 1; q < (int)k && digits < 6; q++, digits++) v = v * 10 + (name[q] - '0');
            if (digits) perm = v;
        }
    }
    AcquireSRWLockExclusive(&g_lock);
    C.name_calls++;
    i = mod_find(info->objectHandle, devkey);
    if (i >= 0) {
        if (!g_mod[i].named) {
            g_mod[i].named = 1;
            first = 1;
            C.named_game++;
            widx = g_mod[i].widx;
            if (widx >= 0) {
                g_w[widx].named++;
                if (perm >= 0 && perm < 32) g_w[widx].perm_mask |= 1u << perm;
            }
        }
    } else {
        C.named_unknown++;
    }
    g_gen++;
    ReleaseSRWLockExclusive(&g_lock);
    if (widx >= 0 && first)
        htlog_printf("[name] %s 0x%08x module 0x%llx named \"%s\": compiled at run time (not from the pipeline cache)",
                     g_w[widx].enemy ? "ENEMY" : "FLOOR", g_w[widx].hash, (unsigned long long)info->objectHandle, name);
}

static int marker_of_inline(const VkPipelineShaderStageCreateInfo* st)
{
    const VkBaseInStructure* p = (const VkBaseInStructure*)st->pNext;
    int guard = 0;
    for (; p && guard < 32; p = p->pNext, guard++) {
        if (p->sType == VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO) {
            const VkShaderModuleCreateInfo* ci = (const VkShaderModuleCreateInfo*)p;
            SpvMarker m;
            if (spv_marker(ci->pCode, ci->codeSize, &m) == SPV_MARKER) return watch_index(m.hash);
            return -1;
        }
    }
    return -1;
}

void st_pipelines(uint64_t devkey, uint32_t count, const VkGraphicsPipelineCreateInfo* cis, const VkPipeline* out, VkResult r)
{
    uint32_t i, n = count > 4096u ? 4096u : count;
    int log_r = 0;
    AcquireSRWLockExclusive(&g_lock);
    C.pipe_calls++;
    C.pipe_infos += count;
    if (r != VK_SUCCESS) log_r = C.pipe_calls <= LOG_FIRST || C.pipe_failed < LOG_FIRST;
    for (i = 0; i < n && cis; i++) {
        const VkGraphicsPipelineCreateInfo* ci = &cis[i];
        int seen[8], nseen = 0, any = 0;
        uint32_t s, ns;
        if (!out || out[i] == VK_NULL_HANDLE) { C.pipe_failed++; continue; }
        C.pipe_ok++;
        if (ci->sType != VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO || !ci->pStages) continue;
        ns = ci->stageCount > 8u ? 8u : ci->stageCount;
        for (s = 0; s < ns; s++) {
            const VkPipelineShaderStageCreateInfo* st = &ci->pStages[s];
            int widx = -1, q, dup = 0;
            if (st->module != VK_NULL_HANDLE) {
                int e = mod_find((uint64_t)st->module, devkey);
                if (e >= 0) widx = g_mod[e].widx;
            } else {
                C.pipe_inline++;
                widx = marker_of_inline(st);
            }
            if (widx < 0) continue;
            for (q = 0; q < nseen; q++)
                if (seen[q] == widx) dup = 1;
            if (dup) continue;
            seen[nseen++] = widx;
            g_w[widx].pipelines++;
            any = 1;
        }
        if (any) C.pipe_watched++;
    }
    g_gen++;
    ReleaseSRWLockExclusive(&g_lock);
    if (log_r) htlog_printf("[pipe] vkCreateGraphicsPipelines returned %d for %u create infos: passed through", (int)r, count);
}

static uint32_t mem_mb(void)
{
    PROCESS_MEMORY_COUNTERS pmc;
    memset(&pmc, 0, sizeof pmc);
    pmc.cb = sizeof pmc;
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return 0;
    return (uint32_t)(pmc.PagefileUsage / (1024u * 1024u));
}

typedef struct Agg { uint32_t seen, mods, vars, named, pipes; } Agg;

static void aggregate(const Watch* w, int from, int to, Agg* a)
{
    int i;
    memset(a, 0, sizeof *a);
    for (i = from; i < to; i++) {
        if (w[i].created + w[i].failed) a->seen++;
        a->mods += w[i].created;
        a->vars += w[i].nvar;
        a->named += w[i].named;
        a->pipes += w[i].pipelines;
    }
}

void st_summary_line(void)
{
    Counters c;
    Agg f, e;
    AcquireSRWLockShared(&g_lock);
    c = C;
    aggregate(g_w, 0, HT_WET_FLOOR_COUNT, &f);
    aggregate(g_w, HT_WET_FLOOR_COUNT, NWATCH, &e);
    ReleaseSRWLockShared(&g_lock);
    htlog_printf("[sum] modules %u (game %u, host %u, malformed %u, failed %u) live %u, hashes %u | floor %u/%u hashes, %u modules, "
                 "%u variants, %u run-time named, %u pipelines | enemy %u/%u, %u modules, %u pipelines | pipelines %u (%u with a "
                 "watched shader) | names %u | errors %u | pagefile %u MB",
                 c.calls, c.game, c.host, c.bad, c.failed, c.live, c.hashes, f.seen, HT_WET_FLOOR_COUNT, f.mods, f.vars, f.named, f.pipes,
                 e.seen, HT_WET_ENEMY_COUNT, e.mods, e.pipes, c.pipe_ok, c.pipe_watched, c.name_calls, c.errors, mem_mb());
}

static void stage_str(uint32_t mask, char* out, size_t cap)
{
    int s;
    size_t used = 0;
    out[0] = 0;
    for (s = 0; s < 6; s++) {
        if (mask & (1u << s)) {
            int n = _snprintf_s(out + used, cap - used, _TRUNCATE, "%s%s", used ? "+" : "", spv_stage_name(s));
            if (n < 0) return;
            used += (size_t)n;
        }
    }
    if (!used) _snprintf_s(out, cap, _TRUNCATE, "-");
}

static void print_watch(const Watch* w)
{
    char st[32], lab[32];
    uint32_t v;
    stage_str(w->stage_mask, st, sizeof st);
    watch_label(w, lab, sizeof lab);
    htlog_printf("  0x%08x %-16s: created %u (run-time named %u, unnamed %u = cache/warm-up), failed %u, variants %u%s, "
                 "pipelines %u, stages %s, perms 0x%x, destroyed %u, first at %.1f s",
                 w->hash, lab, w->created, w->named, w->created >= w->named ? w->created - w->named : 0, w->failed, w->nvar, w->var_overflow ? " (+overflow)" : "",
                 w->pipelines, st, w->perm_mask, w->destroyed, w->first_s);
    for (v = 0; v < w->nvar; v++)
        htlog_printf("     v%u fnv=%016llx words=%u out=0x%x in=0x%x count=%u stage=%s thread=%s", v + 1,
                     (unsigned long long)w->var[v].fnv, w->var[v].words, w->var[v].out_mask, w->var[v].in_mask, w->var[v].count,
                     spv_stage_name(w->var[v].exec), w->var[v].dev_thread ? "device-thread" : "other");
}

void st_final(const char* reason, int exiting)
{
    Agg f, e;
    int i, missing = 0;
    char line[160];
    size_t used = 0;
    if (InterlockedExchange(&g_final_busy, 1)) return;
    if (exiting) {
        if (!TryAcquireSRWLockShared(&g_lock)) {
            htlog_printf("[final] statistics are locked by a terminated thread: final summary skipped (%s)", reason);
            InterlockedExchange(&g_final_busy, 0);
            return;
        }
    } else {
        AcquireSRWLockShared(&g_lock);
    }
    if (g_final_gen == g_gen) { /* nothing new since the last final summary */
        ReleaseSRWLockShared(&g_lock);
        InterlockedExchange(&g_final_busy, 0);
        return;
    }
    g_final_gen = g_gen;
    memcpy(g_snap_w, g_w, sizeof g_w);
    g_snap_c = C;
    ReleaseSRWLockShared(&g_lock);

    htlog_final_mode(1);
    aggregate(g_snap_w, 0, HT_WET_FLOOR_COUNT, &f);
    aggregate(g_snap_w, HT_WET_FLOOR_COUNT, NWATCH, &e);
    htlog_printf("==== final summary (%s) ====", reason);
    htlog_printf("modules: %u calls, %u ok, %u failed | game %u, host (no marker) %u, malformed %u | distinct hashes %u "
                 "(upper 32 bits non-zero: %u modules) | destroyed %u, live %u, untracked %u | %llu bytes of SPIR-V",
                 g_snap_c.calls, g_snap_c.ok, g_snap_c.failed, g_snap_c.game, g_snap_c.host, g_snap_c.bad, g_snap_c.hashes,
                 g_snap_c.highbits, g_snap_c.destroyed, g_snap_c.live, g_snap_c.untracked, (unsigned long long)g_snap_c.bytes);
    htlog_printf("stages (game modules): vs %u, tcs %u, tes %u, gs %u, fs %u, cs %u, unknown %u", g_snap_c.per_stage[0],
                 g_snap_c.per_stage[1], g_snap_c.per_stage[2], g_snap_c.per_stage[3], g_snap_c.per_stage[4], g_snap_c.per_stage[5],
                 g_snap_c.per_stage[6]);
    htlog_printf("debug names: %u calls, %u game modules named (= compiled at run time), %u names for unknown modules",
                 g_snap_c.name_calls, g_snap_c.named_game, g_snap_c.named_unknown);
    htlog_printf("pipelines: %u calls, %u create infos, %u created, %u failed, %u with a watched shader, %u inline stages",
                 g_snap_c.pipe_calls, g_snap_c.pipe_infos, g_snap_c.pipe_ok, g_snap_c.pipe_failed, g_snap_c.pipe_watched,
                 g_snap_c.pipe_inline);
    htlog_printf("floor hashes seen: %u/%u (%u modules, %u variants, %u run-time named, %u pipelines)", f.seen, HT_WET_FLOOR_COUNT,
                 f.mods, f.vars, f.named, f.pipes);
    for (i = 0; i < HT_WET_FLOOR_COUNT; i++)
        if (g_snap_w[i].created + g_snap_w[i].failed) print_watch(&g_snap_w[i]);
    line[0] = 0;
    for (i = 0; i < HT_WET_FLOOR_COUNT; i++) {
        if (g_snap_w[i].created + g_snap_w[i].failed) continue;
        missing++;
        {
            int n = _snprintf_s(line + used, sizeof line - used, _TRUNCATE, "%s%08x", used ? " " : "", g_snap_w[i].hash);
            if (n > 0) used += (size_t)n;
        }
        if (used > 100) {
            htlog_printf("  not seen: %s", line);
            used = 0;
            line[0] = 0;
        }
    }
    if (used) htlog_printf("  not seen: %s", line);
    htlog_printf("floor hashes not seen: %d", missing);
    htlog_printf("enemy PS seen: %u/%u (%u modules, %u pipelines)", e.seen, HT_WET_ENEMY_COUNT, e.mods, e.pipes);
    for (i = HT_WET_FLOOR_COUNT; i < NWATCH; i++) print_watch(&g_snap_w[i]);
    htlog_printf("errors: %u (last: %s)", g_snap_c.errors, g_snap_c.errors ? g_snap_c.last_error : "none");
    htlog_printf("log: %llu bytes so far, %u dropped lines; pagefile %u MB", (unsigned long long)htlog_bytes_written(),
                 htlog_dropped_lines(), mem_mb());
    htlog_printf("==== end of final summary ====");
    htlog_final_mode(0);
    htlog_flush();
    InterlockedExchange(&g_final_busy, 0);
}

#ifdef HTWET_TEST
/* test-only accessors (unit_test.c) */
uint32_t st_test_live(void) { return C.live; }
int st_test_tracked(uint64_t handle, uint64_t dev) { return mod_find(handle, dev) >= 0; }
uint32_t st_test_untracked(void) { return C.untracked; }
uint32_t st_test_hashes(void) { return C.hashes; }
#endif
