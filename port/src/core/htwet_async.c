/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_async.c - w006 background compile, see htwet_async.h. C only, no exceptions, static tables. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_async.h"
#include "htwet_pcopy.h"
#include "htwet_pcache.h"
#include "ht_disk.h"
#include "htwet_h1.h"
#include "htwet_log.h"

#define NAE 8192u     /* entries (power of two) */
#define APROBE 64u
#define NAF 65536u
#define MAX_THREADS 4
enum { S_FREE = 0, S_QUEUED = 1, S_RUNNING = 2, S_READY = 3, S_FAILED = 4, S_DROPPED = 5, S_GONE = 6 };

typedef struct AsJob {
    HtPCopy* copy;
    uint32_t* code;
    size_t bytes;
    uint32_t* mcode;
    size_t mbytes;
    int fs;
    int vs;             /* w010: the replaced vertex stage of P (-1 none) */
    uint32_t* vcode;
    size_t vbytes;
    uint64_t grass_hash;
    uint64_t app_handle; /* The entry can be recycled before the worker reports its decision. */
    HtAsFns f;
    /* 0.8.1: copied from the caller when the job is made (the entry may be reused once it left S_RUNNING) */
    uint64_t dev;
    uint32_t hash;
    int kind;
    /* 0.8.1: the app's modules this job holds (the stages of the copy that are not replaced) */
    uint64_t mods[8];
    int nmods;
    int form, nodisk; /* BBPort: HtAsJobIn's (0 unless bbport mode set them) */
} AsJob;

typedef struct AsEnt {
    uint64_t app, dev, lay;
    volatile LONG state;
    volatile LONG prio;
    volatile LONG orphan; /* A was destroyed while the job ran: the worker destroys the result */
    LONG64 seq;
    uint64_t pp, pm;
    AsJob* job;
    int kind, fam;
    uint32_t hash;
    double ms;
} AsEnt;

static int g_on, g_threads = 2;
static volatile LONG g_delay_ms;
static AsEnt g_e[NAE];
static volatile uint8_t g_filt[NAF];
static SRWLOCK g_lk = SRWLOCK_INIT;
static LONG64 g_seq;
static volatile LONG g_nq, g_nr;  /* queued, running (background + at once) */
static volatile LONG g_nbr;       /* running on a background thread (the notice counts queued + these) */
static volatile LONG g_lost;
static HANDLE g_sem;
static HANDLE g_thr[MAX_THREADS];
static volatile LONG64 g_wdev[MAX_THREADS]; /* 0.8.1: the device of the job a worker holds (from taking it until after free_job) */
static volatile LONG g_started;
static SRWLOCK g_start_lk = SRWLOCK_INIT;
static HtAsCounts g_c;
static volatile LONG g_refused[32];
static volatile LONG g_refused_form[32]; /* BBPort: the form of each entry (0 unless bbport mode set HtAsJobIn.form) */
static volatile LONG g_nref_w, g_nref_r;
static volatile LONG64 g_ticks[2], g_tick_max[2], g_tick_n[2];
/* per shader hash: jobs not finished yet / finished ok (the "at once on a cache hit" rule asks it) */
#define NHS 2048u
typedef struct HashSt { uint32_t hash; LONG pending, done; } HashSt;
static HashSt g_hs[NHS];
static SRWLOCK g_hlk = SRWLOCK_INIT;
static HashSt* hs_get(uint32_t h, int claim)
{
    uint32_t i = (h * 2654435761u) >> 21, k;
    for (k = 0; k < 64; k++) {
        HashSt* e = &g_hs[(i + k) & (NHS - 1u)];
        if (e->hash == h && (e->pending || e->done || claim)) return e;
        if (!e->hash && !e->pending && !e->done) { if (!claim) return NULL; e->hash = h; return e; }
    }
    return NULL;
}
static void hs_add(uint32_t h, int dp, int dd)
{
    HashSt* e;
    AcquireSRWLockExclusive(&g_hlk);
    e = hs_get(h, 1);
    if (e) { e->pending += dp; e->done += dd; }
    ReleaseSRWLockExclusive(&g_hlk);
}
int as_hash_state(uint32_t h)
{
    HashSt* e;
    int r = 0;
    AcquireSRWLockShared(&g_hlk);
    e = hs_get(h, 0);
    if (e) r = e->pending > 0 ? 1 : e->done > 0 ? 2 : 0;
    ReleaseSRWLockShared(&g_hlk);
    return r;
}

#define CI(f) InterlockedIncrement((volatile LONG*)&g_c.f)

static uint32_t fidx(uint64_t h) { return (uint32_t)((h * 0x9E3779B97F4A7C15ull) >> 48) & (NAF - 1u); }
static uint32_t eidx(uint64_t h) { return (uint32_t)((h * 0xC2B2AE3D27D4EB4Full) >> 51) & (NAE - 1u); }

void as_cfg(int on, int threads)
{
    g_on = on ? 1 : 0;
    g_threads = threads < 1 ? 1 : threads > MAX_THREADS ? MAX_THREADS : threads;
}
int as_on(void) { return g_on; }
void as_test_delay(int ms) { InterlockedExchange(&g_delay_ms, ms < 0 ? 0 : ms > 5000 ? 5000 : ms); }

static AsEnt* find(uint64_t app)
{
    uint32_t i = eidx(app), k;
    for (k = 0; k < APROBE; k++) {
        AsEnt* e = &g_e[(i + k) & (NAE - 1u)];
        if (e->state != S_FREE && e->state != S_GONE && e->app == app) return e;
        if (e->state == S_FREE) return NULL;
    }
    return NULL;
}

/* ===== 0.8.1: the app's shader modules a queued job still uses =====
 * The copy keeps the app's handles of the stages that are not replaced (the vertex shader). Vulkan lets the app destroy a module
 * right after vkCreateGraphicsPipelines; a job that runs later must not hand the driver a dead handle. One entry per (device, module)
 * with the number of jobs that hold it; vkDestroyShaderModule of a held module only marks it (the real call is kept: the next
 * layer's function + a copy of the allocator); the last job that lets it go makes the real destroy. While the real destroy waits,
 * the driver cannot give the same handle to a new module. Own lock g_mlk (never taken together with g_lk), no Vulkan call under it. */
#define NMR 4096u
#define MPROBE 64u
enum { MR_EMPTY = 0, MR_USED = 1, MR_TOMB = 2 };
typedef struct ModRef {
    uint64_t dev, mod;
    LONG state, refs, deferred, has_ac;
    PFN_vkDestroyShaderModule dsm;
    VkAllocationCallbacks ac;
} ModRef;
static ModRef g_mr[NMR];
static SRWLOCK g_mlk = SRWLOCK_INIT;
static volatile LONG g_mr_held; /* entries in use (held by at least one job) */
static volatile LONG g_mr_wait; /* destroys deferred and not made yet */
typedef struct ModKill { uint64_t mod; PFN_vkDestroyShaderModule dsm; VkAllocationCallbacks ac; LONG has_ac; } ModKill;

static uint32_t midx(uint64_t dev, uint64_t mod) { return (uint32_t)(((mod ^ (dev * 0x9E3779B97F4A7C15ull)) * 0xFF51AFD7ED558CCDull) >> 52) & (NMR - 1u); }
static ModRef* mr_find(uint64_t dev, uint64_t mod) /* g_mlk held */
{
    uint32_t i = midx(dev, mod), k;
    for (k = 0; k < MPROBE; k++) {
        ModRef* m = &g_mr[(i + k) & (NMR - 1u)];
        if (m->state == MR_EMPTY) return NULL;
        if (m->state == MR_USED && m->mod == mod && m->dev == dev) return m;
    }
    return NULL;
}
static int mr_add(uint64_t dev, uint64_t mod) /* g_mlk held exclusive; 0 = no room near its place */
{
    ModRef* m = mr_find(dev, mod);
    uint32_t i, k;
    if (m) { m->refs++; return 1; }
    i = midx(dev, mod);
    for (k = 0; k < MPROBE; k++) {
        m = &g_mr[(i + k) & (NMR - 1u)];
        if (m->state != MR_USED) {
            memset(m, 0, sizeof *m);
            m->state = MR_USED;
            m->dev = dev;
            m->mod = mod;
            m->refs = 1;
            InterlockedIncrement(&g_mr_held);
            return 1;
        }
    }
    return 0;
}
/* lets the job's modules go; the real destroys of the ones the app destroyed meanwhile are made here (no lock held) */
static void job_unref(AsJob* j)
{
    ModKill x[8];
    int nx = 0, k;
    if (!j || !j->nmods) return;
    AcquireSRWLockExclusive(&g_mlk);
    for (k = 0; k < j->nmods; k++) {
        ModRef* m = mr_find(j->dev, j->mods[k]);
        if (!m || --m->refs > 0) continue;
        if (m->deferred) {
            x[nx].mod = m->mod;
            x[nx].dsm = m->dsm;
            x[nx].ac = m->ac;
            x[nx].has_ac = m->has_ac;
            nx++;
            InterlockedDecrement(&g_mr_wait);
        }
        m->state = MR_TOMB;
        InterlockedDecrement(&g_mr_held);
    }
    j->nmods = 0;
    ReleaseSRWLockExclusive(&g_mlk);
    for (k = 0; k < nx; k++) {
        if (x[k].dsm) x[k].dsm((VkDevice)(uintptr_t)j->dev, (VkShaderModule)x[k].mod, x[k].has_ac ? &x[k].ac : NULL);
        InterlockedIncrement((volatile LONG*)&g_c.mods_freed);
    }
}
/* takes the references of a queued job (every stage of the copy but the replaced FS; w010: the app's VS stays referenced also when
 * P gets the marked VS - the fallback without the mark and the magenta copy M use it); 0 = the table had no room (nothing held) */
static int job_ref(AsJob* j)
{
    uint32_t s;
    int ok = 1;
    j->nmods = 0;
    AcquireSRWLockExclusive(&g_mlk);
    for (s = 0; s < j->copy->ci.stageCount && s < 8u; s++) {
        const uint64_t m = (uint64_t)j->copy->ci.pStages[s].module;
        if ((int)s == j->fs || !m) continue;
        if (!mr_add(j->dev, m)) { ok = 0; break; }
        j->mods[j->nmods++] = m;
    }
    ReleaseSRWLockExclusive(&g_mlk);
    if (!ok) job_unref(j); /* nothing of the app was destroyed meanwhile: we are inside its vkCreateGraphicsPipelines */
    return ok;
}
int as_module_destroy(VkDevice dev, VkShaderModule mod, const VkAllocationCallbacks* alloc, PFN_vkDestroyShaderModule dsm)
{
    ModRef* m;
    int r = 0;
    if (!g_on || !mod || !g_mr_held) return 0;
    AcquireSRWLockExclusive(&g_mlk);
    m = mr_find((uint64_t)(uintptr_t)dev, (uint64_t)mod);
    if (m && m->refs > 0) {
        r = 1;
        if (!m->deferred) { /* a second destroy of the same handle (an app error) is swallowed: the job still uses it */
            m->deferred = 1;
            m->dsm = dsm;
            if (alloc) { m->ac = *alloc; m->has_ac = 1; }
            InterlockedIncrement(&g_mr_wait);
            InterlockedIncrement((volatile LONG*)&g_c.mods_deferred);
        }
    }
    ReleaseSRWLockExclusive(&g_mlk);
    return r;
}

static void free_job(AsJob* j)
{
    if (!j) return;
    job_unref(j);
    pcopy_free(j->copy);
    if (j->code) HeapFree(GetProcessHeap(), 0, j->code);
    if (j->mcode) HeapFree(GetProcessHeap(), 0, j->mcode);
    if (j->vcode) HeapFree(GetProcessHeap(), 0, j->vcode);
    HeapFree(GetProcessHeap(), 0, j);
}

static uint32_t* dup_code(const uint32_t* c, size_t bytes)
{
    uint32_t* d;
    if (!c || !bytes) return NULL;
    d = (uint32_t*)HeapAlloc(GetProcessHeap(), 0, bytes);
    if (d) memcpy(d, c, bytes);
    return d;
}

/* makes one pipeline from ci with stage fs replaced by a fresh module of code (w010: and stage vs by one of vcode when vs >= 0);
 * feedback when the cache has it */
static VkResult make_one(VkDevice dev, const HtAsFns* f, const VkGraphicsPipelineCreateInfo* src, int fs, const uint32_t* code, size_t bytes,
                         int vs, const uint32_t* vcode, size_t vbytes, int kind, VkPipeline* out, double* ms, int nodisk) /* BBPort: + nodisk (0 = as before) */
{
    VkShaderModuleCreateInfo mi;
    VkShaderModule m = VK_NULL_HANDLE, vm = VK_NULL_HANDLE;
    VkGraphicsPipelineCreateInfo gi;
    VkPipelineShaderStageCreateInfo st[8];
    VkPipelineCreationFeedback fbw = {0};
    VkPipelineCreationFeedbackCreateInfo fbi;
    VkPipelineCache cache = nodisk ? VK_NULL_HANDLE : pc_cache(dev); /* BBPort: nodisk = no pipelines.bin for this copy */
    LARGE_INTEGER q0, q1, qf;
    VkResult r;
    *out = VK_NULL_HANDLE;
    *ms = 0.0;
    if (src->stageCount > 8 || fs < 0 || (uint32_t)fs >= src->stageCount) return VK_ERROR_INITIALIZATION_FAILED;
    memset(&mi, 0, sizeof mi);
    mi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    mi.codeSize = bytes;
    mi.pCode = code;
    r = f->csm(dev, &mi, NULL, &m);
    if (r != VK_SUCCESS || !m) return r != VK_SUCCESS ? r : VK_ERROR_INITIALIZATION_FAILED;
    gi = *src;
    memcpy(st, src->pStages, src->stageCount * sizeof st[0]);
    st[fs].module = m;
    if (vs >= 0 && (uint32_t)vs < src->stageCount && vs != fs && vcode && vbytes) { /* w010: the marked VS (P only) */
        mi.codeSize = vbytes;
        mi.pCode = vcode;
        r = f->csm(dev, &mi, NULL, &vm);
        if (r != VK_SUCCESS || !vm) {
            f->dsm(dev, m, NULL);
            return r != VK_SUCCESS ? r : VK_ERROR_INITIALIZATION_FAILED;
        }
        st[vs].module = vm;
    }
    gi.pStages = st;
    if (gi.flags & VK_PIPELINE_CREATE_DERIVATIVE_BIT) {
        gi.flags &= ~(VkPipelineCreateFlags)VK_PIPELINE_CREATE_DERIVATIVE_BIT;
        gi.basePipelineHandle = VK_NULL_HANDLE;
        gi.basePipelineIndex = -1;
    }
    QueryPerformanceCounter(&q0);
    if (!nodisk && ht_disk_pipe(dev,f->cgp,&gi,out,&r)) {cache=VK_NULL_HANDLE;goto pipeline_done;} /* BBPort: nodisk = no binary-v1 file */
    memset(&fbw, 0, sizeof fbw);
    if (pc_feedback_ok(dev)) {
        memset(&fbi, 0, sizeof fbi);
        fbi.sType = VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO;
        fbi.pNext = gi.pNext;
        fbi.pPipelineCreationFeedback = &fbw;
        fbi.pipelineStageCreationFeedbackCount = 0; /* critic R4 */
        fbi.pPipelineStageCreationFeedbacks = NULL;
        gi.pNext = &fbi;
    }
    QueryPerformanceCounter(&q0);
    r = f->cgp(dev, cache, 1, &gi, NULL, out);
pipeline_done:
    QueryPerformanceCounter(&q1);
    QueryPerformanceFrequency(&qf);
    *ms = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart;
    f->dsm(dev, m, NULL);
    if (vm) f->dsm(dev, vm, NULL);
    if (r != VK_SUCCESS || !*out) { *out = VK_NULL_HANDLE; if (r == VK_SUCCESS) r = VK_ERROR_INITIALIZATION_FAILED; }
    if (cache && r == VK_SUCCESS) pc_note(kind, fbw.flags, *ms);
    return r;
}

static void note_refused(uint32_t h, int form) /* BBPort: + form */
{
    const LONG w = InterlockedIncrement(&g_nref_w) - 1;
    if (w - g_nref_r < 32) { g_refused_form[w & 31] = (LONG)form; g_refused[w & 31] = (LONG)h; }
}
uint32_t as_take_refused(void)
{
    uint32_t h;
    if (g_nref_r >= g_nref_w) return 0;
    h = (uint32_t)g_refused[g_nref_r & 31];
    InterlockedIncrement(&g_nref_r);
    return h;
}
uint32_t as_take_refused_f(int* motion) /* BBPort (called in bbport mode only) */
{
    uint32_t h;
    *motion = 0;
    if (g_nref_r >= g_nref_w) return 0;
    h = (uint32_t)g_refused[g_nref_r & 31];
    *motion = (int)g_refused_form[g_nref_r & 31];
    InterlockedIncrement(&g_nref_r);
    return h;
}

/* runs one job (any thread, no lock held); then publishes the result under the lock. 0.8.1: the device, kind and hash come from the
 * job (copied when it was made); e is read only under the lock (once it left S_RUNNING it may be reused for another pipeline). */
static void run_job(AsEnt* e, AsJob* j, const VkGraphicsPipelineCreateInfo* ci)
{
    VkPipeline pp = VK_NULL_HANDLE, pm = VK_NULL_HANDLE;
    double ms = 0.0, mm = 0.0;
    VkResult r = VK_ERROR_DEVICE_LOST, rm = VK_SUCCESS;
    const VkDevice dev = (VkDevice)(uintptr_t)j->dev;
    const uint32_t hash = j->hash;
    int destroy = 0, lost = 0;
    if (!g_lost) r = make_one(dev, &j->f, ci, j->fs, j->code, j->bytes, j->vs, j->vcode, j->vbytes, j->kind, &pp, &ms, j->nodisk);
    if (r == VK_SUCCESS && j->vcode) CI(vs_done);
    if(j->grass_hash)htlog_printf("[B2] pipeline %p VS %016llx %s (VkResult %d)",(void*)(uintptr_t)j->app_handle,
           (unsigned long long)j->grass_hash,r==VK_SUCCESS?"paired":"original: driver refused paired copy",(int)r);
    if (r != VK_SUCCESS && r != VK_ERROR_DEVICE_LOST && j->vcode && !j->grass_hash && !g_lost) { /* w010: the marked VS refused: P without it (no dry mark) */
        htlog_printf("[async] %08x: the copy with the marked VS 3deaa573 was refused (%d): made again with the app's VS (no dry mark on it)", hash, (int)r);
        r = make_one(dev, &j->f, ci, j->fs, j->code, j->bytes, -1, NULL, 0, j->kind, &pp, &ms, j->nodisk);
    }
    if (r == VK_SUCCESS && j->mcode && !g_lost) {
        rm = make_one(dev, &j->f, ci, j->fs, j->mcode, j->mbytes, -1, NULL, 0, PCK_MAG, &pm, &mm, j->nodisk);
        if (rm != VK_SUCCESS) {
            htlog_printf("[async] %08x: the magenta copy was refused (%d): the original is bound in Tint too", hash, (int)rm);
            pm = VK_NULL_HANDLE;
        }
    }
    if (r == VK_ERROR_DEVICE_LOST || rm == VK_ERROR_DEVICE_LOST) lost = 1;
    {
        const int k = j->kind == 0 ? 0 : 1;
        LONG64 t = (LONG64)(ms * 1000.0), m;
        InterlockedAdd64(&g_ticks[k], t);
        InterlockedIncrement64(&g_tick_n[k]);
        do { m = g_tick_max[k]; } while (t > m && InterlockedCompareExchange64(&g_tick_max[k], t, m) != m);
    }
    hs_add(hash, -1, r == VK_SUCCESS ? 1 : 0);
    AcquireSRWLockExclusive(&g_lk);
    if (e->orphan) {
        destroy = 1;
        e->state = S_GONE;
        e->job = NULL;
        CI(orphaned);
    } else if (r == VK_SUCCESS) {
        e->pp = (uint64_t)pp;
        e->ms = ms;
        e->job = NULL;
        if (pm) {
            /* the debug magenta copy goes to the H1 pair of A (H1 owns it then); no pair -> destroyed */
            if (!h1_pair_set_mag(e->dev, (VkPipeline)(uintptr_t)e->app, pm)) { e->pm = (uint64_t)pm; }
            pm = VK_NULL_HANDLE;
        }
        InterlockedExchange(&e->state, S_READY);
        CI(done);
    } else {
        e->state = S_FAILED;
        e->job = NULL;
        CI(failed);
    }
    ReleaseSRWLockExclusive(&g_lk);
    if (destroy) {
        if (pp) j->f.dp(dev, pp, NULL);
        if (pm) j->f.dp(dev, pm, NULL);
    } else if (pm) {
        j->f.dp(dev, pm, NULL);
    }
    if (r != VK_SUCCESS && !destroy) {
        if (lost) {
            if (InterlockedExchange(&g_lost, 1) == 0) {
                CI(lost);
                htlog_printf("[async] VK_ERROR_DEVICE_LOST while making a patched pipeline: no more background work this run (the originals stay)");
            }
        } else {
            note_refused(hash, j->form);
            htlog_printf("[async] %08x: the driver refused the patched pipeline (%d): the original stays, this kind is not patched again", hash, (int)r);
        }
    }
}

static DWORD WINAPI as_worker(LPVOID p)
{
    const int me = (int)(intptr_t)p & (MAX_THREADS - 1);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    SetThreadDescription(GetCurrentThread(), L"htwet_async");
    for (;;) {
        AsEnt* best = NULL;
        AsJob* j;
        uint32_t i;
        LONG d;
        WaitForSingleObject(g_sem, INFINITE);
        AcquireSRWLockExclusive(&g_lk);
        if (g_nq > 0) {
            for (i = 0; i < NAE; i++) {
                AsEnt* e = &g_e[i];
                if (e->state != S_QUEUED) continue;
                if (!best || (e->prio && !best->prio) || (e->prio == best->prio && e->seq < best->seq)) best = e;
            }
        }
        if (best) {
            best->state = S_RUNNING;
            InterlockedIncrement(&g_nr);
            InterlockedIncrement(&g_nbr);
            InterlockedDecrement(&g_nq);
            InterlockedExchange64(&g_wdev[me], (LONG64)best->dev); /* vkDestroyDevice waits until this goes back to 0 */
        }
        j = best ? best->job : NULL;
        ReleaseSRWLockExclusive(&g_lk);
        if (!best) continue;
        d = g_delay_ms;
        if (d > 0) Sleep((DWORD)d);
        run_job(best, j, &j->copy->ci);
        free_job(j); /* 0.8.1: may make the real destroy of a module the app destroyed meanwhile (the device still lives) */
        InterlockedExchange64(&g_wdev[me], 0);
        InterlockedDecrement(&g_nr);
        InterlockedDecrement(&g_nbr);
    }
}

static int start_threads(void)
{
    int k, n = 0;
    if (g_started) return 1;
    AcquireSRWLockExclusive(&g_start_lk);
    if (!g_started) {
        HMODULE ref = NULL;
        g_sem = CreateSemaphoreW(NULL, 0, 0x7fffffff, NULL);
        for (k = 0; g_sem && k < g_threads; k++) {
            /* each thread holds a reference on this DLL (it is pinned anyway) */
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)(void*)&g_on, &ref)) break;
            g_thr[k] = CreateThread(NULL, 256 * 1024, as_worker, (LPVOID)(intptr_t)k, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
            if (!g_thr[k]) { FreeLibrary(ref); break; }
            n++;
        }
        InterlockedExchange(&g_started, n > 0 ? 1 : -1);
        htlog_printf("[async] %d background thread(s) started (async_threads = %d, below normal priority)", n, g_threads);
    }
    ReleaseSRWLockExclusive(&g_start_lk);
    return g_started > 0;
}

int as_submit(const HtAsJobIn* in, int now, const HtAsFns* f, char* why, int wn)
{
    AsEnt* slot = NULL;
    AsJob* j;
    uint32_t i, k;
    LONG pend;
    why[0] = 0;
    if (!g_on || !in->app || !in->ci) return 0;
    if (g_lost) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "the device was lost"); return 0; }
    j = (AsJob*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof *j);
    if (!j) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "out of memory"); return 0; }
    j->f = *f;
    j->fs = in->fs;
    j->bytes = in->bytes;
    j->mbytes = in->mbytes;
    j->dev = (uint64_t)(uintptr_t)in->dev;
    j->hash = in->hash;
    j->kind = in->kind;
    j->grass_hash = in->grass_hash;
    j->form = in->form;     /* BBPort */
    j->nodisk = in->nodisk; /* BBPort */
    j->app_handle = (uint64_t)(uintptr_t)in->app;
    j->code = dup_code(in->code, in->bytes);
    j->mcode = in->mcode ? dup_code(in->mcode, in->mbytes) : NULL;
    j->vs = -1;
    if (in->vcode && in->vbytes && in->vs >= 0 && in->vs != in->fs && in->ci && (uint32_t)in->vs < in->ci->stageCount) { /* w010 */
        j->vs = in->vs;
        j->vbytes = in->vbytes;
        j->vcode = dup_code(in->vcode, in->vbytes);
        if (!j->vcode) { free_job(j); _snprintf_s(why, (size_t)wn, _TRUNCATE, "out of memory"); return 0; }
    }
    if (!j->code || (in->mcode && !j->mcode)) { free_job(j); _snprintf_s(why, (size_t)wn, _TRUNCATE, "out of memory"); return 0; }
    if (!now) {
        char cw[200];
        j->copy = pcopy_make(in->ci, cw, (int)sizeof cw);
        if (!j->copy) { now = 1; _snprintf_s(why, (size_t)wn, _TRUNCATE, "made at once: %s", cw); }
        else if (!start_threads()) { now = 1; _snprintf_s(why, (size_t)wn, _TRUNCATE, "made at once: no background thread"); }
        else if (!job_ref(j)) { /* 0.8.1: the app's modules of the copy must stay alive until the job ends */
            now = 1;
            CI(mods_full);
            _snprintf_s(why, (size_t)wn, _TRUNCATE, "made at once: the module table is full");
        }
    }
    AcquireSRWLockExclusive(&g_lk);
    if (!find((uint64_t)in->app)) {
        i = eidx((uint64_t)in->app);
        for (k = 0; k < APROBE && !slot; k++) {
            AsEnt* e = &g_e[(i + k) & (NAE - 1u)];
            if (e->state == S_FREE || e->state == S_GONE) slot = e;
        }
    }
    if (slot) {
        memset(slot, 0, sizeof *slot);
        slot->app = (uint64_t)in->app;
        slot->dev = (uint64_t)(uintptr_t)in->dev;
        slot->lay = (uint64_t)in->ci->layout;
        slot->kind = in->kind;
        slot->fam = in->fam;
        slot->hash = in->hash;
        slot->seq = ++g_seq;
        slot->job = j;
        g_filt[fidx((uint64_t)in->app)] = 1;
        if (now) { slot->state = S_RUNNING; InterlockedIncrement(&g_nr); }
        else { slot->state = S_QUEUED; InterlockedIncrement(&g_nq); }
    }
    ReleaseSRWLockExclusive(&g_lk);
    if (!slot) {
        free_job(j);
        CI(untracked);
        _snprintf_s(why, (size_t)wn, _TRUNCATE, "the background table is full: this pipeline stays original");
        return 0;
    }
    CI(submitted);
    if (j->vcode) CI(vs_jobs);
    hs_add(in->hash, 1, 0);
    pend = g_nq + g_nr;
    if (pend > g_c.peak_pending) g_c.peak_pending = pend;
    if (now) {
        CI(now);
        run_job(slot, j, in->ci);
        free_job(j);
        InterlockedDecrement(&g_nr);
    } else {
        CI(queued);
        ReleaseSemaphore(g_sem, 1, NULL);
    }
    return 1;
}

VkPipeline as_bind(VkPipeline p)
{
    AsEnt* e;
    VkPipeline r = p;
    LONG st = S_FREE;
    if (!g_on || !p || !g_filt[fidx((uint64_t)p)]) return p;
    AcquireSRWLockShared(&g_lk);
    e = find((uint64_t)p);
    if (e) {
        st = e->state;
        if (st == S_READY && e->pp) r = (VkPipeline)e->pp;
        else if (st == S_QUEUED && !e->prio && InterlockedExchange(&e->prio, 1) == 0) CI(bumps);
    }
    ReleaseSRWLockShared(&g_lk);
    if (e) {
        if (r != p) CI(binds_ready);
        else if (st == S_QUEUED || st == S_RUNNING) CI(binds_pending);
    }
    return r;
}

void as_take(VkDevice dev, VkPipeline p, VkPipeline* pp, VkPipeline* pm)
{
    AsEnt* e;
    AsJob* drop = NULL;
    *pp = *pm = VK_NULL_HANDLE;
    if (!g_on || !p || !g_filt[fidx((uint64_t)p)]) return;
    AcquireSRWLockExclusive(&g_lk);
    e = find((uint64_t)p);
    if (e && e->dev == (uint64_t)(uintptr_t)dev) {
        switch (e->state) {
        case S_QUEUED:
            drop = e->job;
            e->job = NULL;
            e->state = S_GONE;
            InterlockedDecrement(&g_nq);
            CI(cancelled);
            hs_add(e->hash, -1, 0);
            break;
        case S_RUNNING:
            e->orphan = 1; /* the worker destroys what it makes */
            e->app = 0;    /* the handle may be reused by the app at once */
            break;
        case S_READY:
            *pp = (VkPipeline)e->pp;
            *pm = (VkPipeline)e->pm;
            e->state = S_GONE;
            break;
        default:
            e->state = S_GONE;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_lk);
    free_job(drop);
}

void as_layout_destroyed(VkDevice dev, VkPipelineLayout lay)
{
    uint32_t i;
    int running, dropped = 0, waited = 0, loops;
    AsJob* drops[64];
    int nd;
    if (!g_on || !lay) return;
    for (loops = 0; loops < 20000; loops++) {
        running = 0;
        nd = 0;
        AcquireSRWLockExclusive(&g_lk);
        for (i = 0; i < NAE; i++) {
            AsEnt* e = &g_e[i];
            if (e->dev != (uint64_t)(uintptr_t)dev || e->lay != (uint64_t)lay) continue;
            if (e->state == S_QUEUED && nd < 64) {
                drops[nd++] = e->job;
                e->job = NULL;
                e->state = S_DROPPED; /* A stays (its original look) */
                InterlockedDecrement(&g_nq);
                hs_add(e->hash, -1, 0);
                dropped++;
                CI(layout_drops);
            } else if (e->state == S_RUNNING) running = 1;
        }
        ReleaseSRWLockExclusive(&g_lk);
        if (nd == 64) { while (nd > 0) free_job(drops[--nd]); continue; } /* more queued ones: next round at once */
        while (nd > 0) free_job(drops[--nd]);
        if (!running) break;
        if (!waited) { waited = 1; CI(layout_waits); }
        Sleep(1);
    }
    if (dropped || waited) htlog_printf("[async] vkDestroyPipelineLayout: %d queued job(s) dropped, %s", dropped, waited ? "waited for a running one" : "none running");
}

void as_device_destroy(VkDevice dev, PFN_vkDestroyPipeline dp)
{
    uint32_t i;
    int loops, running = 1, n = 0;
    if (!g_on) return;
    for (loops = 0; loops < 10000 && running; loops++) { /* drop the queue, wait for the running jobs (10 s at most) */
        AsJob* drops[64];
        int nd = 0;
        running = 0;
        AcquireSRWLockExclusive(&g_lk);
        for (i = 0; i < NAE; i++) {
            AsEnt* e = &g_e[i];
            if (e->dev != (uint64_t)(uintptr_t)dev) continue;
            if (e->state == S_QUEUED && nd < 64) {
                drops[nd++] = e->job;
                e->job = NULL;
                e->state = S_DROPPED;
                InterlockedDecrement(&g_nq);
                CI(cancelled);
                hs_add(e->hash, -1, 0);
            } else if (e->state == S_RUNNING || e->state == S_QUEUED) running = 1;
        }
        ReleaseSRWLockExclusive(&g_lk);
        while (nd > 0) free_job(drops[--nd]); /* 0.8.1: the deferred module destroys of the dropped jobs are made here */
        { /* 0.8.1: a worker stays on this device until after its free_job (the orphan's destroy, the module destroys) */
            int k;
            for (k = 0; k < MAX_THREADS; k++)
                if (g_wdev[k] == (LONG64)(uintptr_t)dev) running = 1;
        }
        if (running) Sleep(1);
    }
    { /* 0.8.1: the app's modules still held now = held by a job that did not end in 10 s: their real destroy is not made later on a
       * dead device (the driver frees them with the device) */
        int held = 0, waiting = 0;
        AcquireSRWLockExclusive(&g_mlk);
        for (i = 0; i < NMR; i++) {
            ModRef* m = &g_mr[i];
            if (m->state != MR_USED || m->dev != (uint64_t)(uintptr_t)dev) continue;
            held++;
            if (m->deferred) { waiting++; m->dsm = NULL; }
        }
        ReleaseSRWLockExclusive(&g_mlk);
        htlog_printf("[async] vkDestroyDevice: app modules: destroys deferred this run %d, made %d, waiting now %ld; still held by a job %d (%d of them destroyed by "
                     "the app)", g_c.mods_deferred, g_c.mods_freed, g_mr_wait, held, waiting);
    }
    for (;;) {
        VkPipeline xs[64];
        int nx = 0;
        AcquireSRWLockExclusive(&g_lk);
        for (i = 0; i < NAE && nx + 2 <= 64; i++) {
            AsEnt* e = &g_e[i];
            if (e->dev != (uint64_t)(uintptr_t)dev || e->state == S_FREE || e->state == S_GONE || e->state == S_RUNNING) continue;
            if (e->pp) xs[nx++] = (VkPipeline)e->pp;
            if (e->pm) xs[nx++] = (VkPipeline)e->pm;
            e->pp = e->pm = 0;
            e->state = S_GONE;
        }
        ReleaseSRWLockExclusive(&g_lk);
        if (!nx) break;
        n += nx;
        while (nx > 0) if (dp) dp(dev, xs[--nx], NULL);
    }
    htlog_printf("[async] vkDestroyDevice: %d patched pipeline(s) destroyed%s", n, running ? " (a job was still running after 10 s)" : "");
}

int as_pending(void) { return g_on ? (int)(g_nq + g_nbr) : 0; }

void as_text(char* o, int n)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE, "async %s: pending %ld (queued %ld, running %ld), submitted %d (background %d, at once %d), ready %d, refused %d, dropped %d "
                "(layout %d), orphaned %d, untracked %d | binds: patched %d, original while pending %d, moved to the front %d | background ms: floors n %lld mean %.1f max %.1f, "
                "enemies n %lld mean %.1f max %.1f | app modules held %ld, destroys deferred %d (made %d, waiting %ld), table full %d | marked VS jobs %d made %d",
                g_on ? "on" : "off", g_nq + g_nr, g_nq, g_nr, g_c.submitted, g_c.queued, g_c.now, g_c.done, g_c.failed, g_c.cancelled, g_c.layout_drops,
                g_c.orphaned, g_c.untracked, g_c.binds_ready, g_c.binds_pending, g_c.bumps, g_tick_n[0],
                g_tick_n[0] ? (double)g_ticks[0] / 1000.0 / (double)g_tick_n[0] : 0.0, (double)g_tick_max[0] / 1000.0, g_tick_n[1],
                g_tick_n[1] ? (double)g_ticks[1] / 1000.0 / (double)g_tick_n[1] : 0.0, (double)g_tick_max[1] / 1000.0, g_mr_held, g_c.mods_deferred,
                g_c.mods_freed, g_mr_wait, g_c.mods_full, g_c.vs_jobs, g_c.vs_done);
}

int as_before_first_draw(void)
{
    return InterlockedCompareExchange((volatile LONG*)&g_c.binds_ready,0,0)==0 &&
           InterlockedCompareExchange((volatile LONG*)&g_c.binds_pending,0,0)==0;
}
void as_counts(HtAsCounts* c) { *c = g_c; }
