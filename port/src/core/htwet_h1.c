/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_h1.c - see htwet_h1.h. Static tables only; the hook paths take one SRW lock for a few loads / stores and never call
 * Vulkan or allocate. The walk, the matching and the health run on the worker thread. w004c: + the active part at the end. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_h1.h"
#include "htwet_log.h"
#include "htwet_epatch.h"
#include "../ew/ht_ew_player.h"

static volatile LONG g_on = 1;     /* the tables and the walk (h1_log || h1) */
static volatile LONG g_logs = 1;   /* the passive [h1] lines (h1_log) */
static volatile LONG g_swap = 1;   /* w004c: INI h1 (live) */
static volatile LONG g_tint = 0;   /* w004c: the enemy view is Tint (the debug DLL binds the magenta pair then) */
static volatile LONG g_build = 1;  /* w004c: INI h1 at the game start: pairs are made */
/* w004c fix round: the D cylinder bit at once (any thread; htwet_top.c gives wet_force_dcyl). Called BEFORE a state that needs the
 * cylinder takes effect: a D pipeline without its pair is handed to the app, the swap stops (INI h1 = 0), H1 stops for the run. */
static void (*volatile g_capsule_now)(void);
void h1_set_capsule_now(void (*fn)(void)) { g_capsule_now = fn; }
static void capsule_now(void)
{
    void (*fn)(void) = g_capsule_now;
    if (fn) fn();
}
/* w004c fix round: H1 stops for the rest of the run (sticky) when the per-draw order is not push -> bind (shadPS4 bf08ce9c's order):
 * no swap after that, the D cylinder stays = w004b's look. 1 bind without its push, 2 push without its bind, 3 command buffer table full */
enum { STOP_NONE = 0, STOP_BIND_NO_PUSH = 1, STOP_PUSH_NO_BIND = 2, STOP_CB_FULL = 3 };
static volatile LONG g_stop;
static int g_stop_logged;
static void stop_h1(LONG why)
{
    if (InterlockedCompareExchange(&g_stop, why, 0) == 0) capsule_now(); /* once: the stop is visible before the cylinder is set */
}
static const char* stop_text(LONG s)
{
    return s == STOP_BIND_NO_PUSH ? "a bind of a paired D pipeline without its push (the per-draw order is not push -> bind)"
         : s == STOP_PUSH_NO_BIND ? "a push for a paired D layout whose previous push had no bind (a bind was skipped)"
         : s == STOP_CB_FULL      ? "the command buffer table is full"
                                  : "-";
}
void h1_cfg(int tables, int logs, int swap, int tint)
{
    if ((g_swap && !swap) || (g_on && !tables)) capsule_now(); /* the cylinder first, then the swap stops (worker thread only) */
    InterlockedExchange(&g_on, tables ? 1 : 0);
    InterlockedExchange(&g_logs, logs ? 1 : 0);
    InterlockedExchange(&g_swap, swap ? 1 : 0);
    InterlockedExchange(&g_tint, tint ? 1 : 0);
}
int h1_on(void) { return g_on != 0; }
void h1_set_build(int build) { InterlockedExchange(&g_build, build ? 1 : 0); }
int h1_build(void) { return g_build != 0; }

static volatile LONG64 g_ticks_hook, g_ticks_worker;
static LONG64 qpc(void) { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart; }

/* ---------------------------------------------------------------- (a) names */
#define NTYPES 64
static volatile LONG g_names[NTYPES];          /* per objectType (63 = any other value) */
static volatile LONG g_parse_ok, g_parse_bad, g_evicted;
#define NV 65536u                               /* power of two */
#define PROBE 16u
typedef struct H1View { uint64_t handle, addr, size; uint32_t w, h, d, seq; } H1View;
static H1View g_v[NV];
static uint32_t g_vseq, g_vused;
static SRWLOCK g_vl = SRWLOCK_INIT;
static char g_bad_example[96];

static int dec(const char** p, uint32_t* out)
{
    uint32_t v = 0;
    int n = 0;
    while (**p >= '0' && **p <= '9' && n < 10) { v = v * 10u + (uint32_t)(**p - '0'); (*p)++; n++; }
    *out = v;
    return n > 0 && n < 10;
}
static int hex(const char** p, uint64_t* out)
{
    uint64_t v = 0;
    int n = 0;
    if ((*p)[0] != '0' || (*p)[1] != 'x') return 0;
    *p += 2;
    for (;;) {
        const char c = **p;
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else break;
        if (n >= 16) return 0;
        v = (v << 4) | d;
        (*p)++;
        n++;
    }
    *out = v;
    return n > 0;
}

/* "ImageView {}x{}x{} {:#x}:{:#x} {}:{} {}:{} ({})" (fmt's {:#x} = lower-case "0x..." ) */
int h1_parse_view_name(const char* s, uint64_t* addr, uint64_t* size, uint32_t* w, uint32_t* h, uint32_t* d)
{
    const char* p = s;
    uint32_t a, b;
    if (!s || strncmp(p, "ImageView ", 10)) return 0;
    p += 10;
    if (!dec(&p, w) || *p++ != 'x' || !dec(&p, h) || *p++ != 'x' || !dec(&p, d) || *p++ != ' ') return 0;
    if (!hex(&p, addr) || *p++ != ':' || !hex(&p, size) || *p++ != ' ') return 0;
    if (!dec(&p, &a) || *p++ != ':' || !dec(&p, &b) || *p++ != ' ') return 0;
    if (!dec(&p, &a) || *p++ != ':' || !dec(&p, &b) || *p++ != ' ' || *p != '(') return 0;
    return 1;
}

static uint32_t hidx(uint64_t h) { return (uint32_t)((h * 0x9E3779B97F4A7C15ull) >> 48) & (NV - 1u); }

void h1_object_named(const VkDebugUtilsObjectNameInfoEXT* info)
{
    LONG64 t0;
    uint64_t addr = 0, size = 0;
    uint32_t w = 0, h = 0, d = 0, i, k, best = 0, best_seq = 0xffffffffu, empty = 0xffffffffu;
    int t;
    if (!info) return;
    t = (int)info->objectType;
    InterlockedIncrement(&g_names[t >= 0 && t < NTYPES - 1 ? t : NTYPES - 1]);
    if (!g_on || info->objectType != VK_OBJECT_TYPE_IMAGE_VIEW) return;
    t0 = qpc();
    if (!info->pObjectName || !h1_parse_view_name(info->pObjectName, &addr, &size, &w, &h, &d)) {
        if (InterlockedIncrement(&g_parse_bad) == 1 && info->pObjectName) {
            AcquireSRWLockExclusive(&g_vl);
            for (k = 0; k < sizeof g_bad_example - 1 && info->pObjectName[k]; k++) g_bad_example[k] = info->pObjectName[k];
            g_bad_example[k] = 0;
            ReleaseSRWLockExclusive(&g_vl);
        }
        InterlockedAdd64(&g_ticks_hook, qpc() - t0);
        return;
    }
    InterlockedIncrement(&g_parse_ok);
    i = hidx(info->objectHandle);
    AcquireSRWLockExclusive(&g_vl);
    for (k = 0; k < PROBE; k++) {
        H1View* e = &g_v[(i + k) & (NV - 1u)];
        if (e->handle == info->objectHandle) { empty = (i + k) & (NV - 1u); break; }
        if (!e->handle && empty == 0xffffffffu) empty = (i + k) & (NV - 1u);
        if (e->handle && e->seq < best_seq) { best_seq = e->seq; best = (i + k) & (NV - 1u); }
    }
    if (empty == 0xffffffffu) { empty = best; g_evicted++; }
    else if (!g_v[empty].handle) g_vused++;
    g_v[empty].handle = info->objectHandle;
    g_v[empty].addr = addr;
    g_v[empty].size = size;
    g_v[empty].w = w;
    g_v[empty].h = h;
    g_v[empty].d = d;
    g_v[empty].seq = ++g_vseq;
    ReleaseSRWLockExclusive(&g_vl);
    InterlockedAdd64(&g_ticks_hook, qpc() - t0);
}

/* w004c: vkDestroyImageView - the entry goes before the handle can be reused (a later name of the same value starts clean) */
static volatile LONG g_v_destroyed;
void h1_view_destroyed(uint64_t view)
{
    uint32_t i, k;
    LONG64 t0;
    if (!view) return;
    t0 = qpc();
    i = hidx(view);
    AcquireSRWLockExclusive(&g_vl);
    for (k = 0; k < PROBE; k++) {
        H1View* e = &g_v[(i + k) & (NV - 1u)];
        if (e->handle == view) {
            memset(e, 0, sizeof *e);
            if (g_vused) g_vused--;
            g_v_destroyed++;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_vl);
    InterlockedAdd64(&g_ticks_hook, qpc() - t0);
}
/* the guest range of a named view (shared lock); 1 = named */
static int view_range(uint64_t view, uint64_t* addr, uint64_t* size)
{
    uint32_t i = hidx(view), k;
    int r = 0;
    AcquireSRWLockShared(&g_vl);
    for (k = 0; k < PROBE; k++) {
        const H1View* e = &g_v[(i + k) & (NV - 1u)];
        if (e->handle == view) { *addr = e->addr; *size = e->size; r = 1; break; }
    }
    ReleaseSRWLockShared(&g_vl);
    return r;
}

/* ---------------------------------------------------------------- (b) layouts */
#define NL 8192u
typedef struct H1Dsl { uint64_t h; uint32_t nbind, ndesc, flags; } H1Dsl;
typedef struct H1Pl { uint64_t h; uint32_t nsets, nbind, ndesc, push, missing; } H1Pl;
static H1Dsl g_dsl[NL];
static H1Pl g_pl[NL];
static SRWLOCK g_ll = SRWLOCK_INIT;
static volatile LONG g_n_dsl, g_n_pl, g_n_dsl_push;
static volatile LONG g_fam_pipes[HTE_FAMILIES], g_fam_patched[HTE_FAMILIES], g_fam_push[HTE_FAMILIES], g_fam_nopl[HTE_FAMILIES];
static volatile LONG g_fam_bmax[HTE_FAMILIES];

static uint32_t lidx(uint64_t h) { return (uint32_t)((h * 0x9E3779B97F4A7C15ull) >> 51) & (NL - 1u); }
/* r2h2: the layout filter is here (was with the pairs) because h1_pl_created sets it too. Bits, set with a byte-wide interlocked OR
 * (two writers: h1_pl_created under g_ll, h1_pair_add_ex under g_ppl), never cleared: LF_PAIRED = a paired D layout may hash here
 * (lay_find decides); LF_PUSH = a PUSH_DESCRIPTOR pipeline layout may hash here (watched from its creation: a push for it that is
 * not paired yet leaves "layout + UNJUDGED" in the command buffer slot). 0 = surely neither (the push hook returns at once). */
#define NFILT 65536u
#define LF_PAIRED 1
#define LF_PUSH 2
static volatile uint8_t g_lfilt[NFILT];
static uint32_t fidx(uint64_t h) { return (uint32_t)((h * 0x9E3779B97F4A7C15ull) >> 48) & (NFILT - 1u); }
static void lfilt_set(uint64_t lay, char bit) { _InterlockedOr8((volatile char*)&g_lfilt[fidx(lay)], bit); }

void h1_dsl_created(VkDescriptorSetLayout h, const VkDescriptorSetLayoutCreateInfo* ci)
{
    uint32_t i, k, nd = 0, slot = 0xffffffffu;
    LONG64 t0;
    if (!g_on || !h || !ci) return;
    t0 = qpc();
    for (k = 0; ci->pBindings && k < ci->bindingCount; k++) nd += ci->pBindings[k].descriptorCount;
    i = lidx((uint64_t)h);
    AcquireSRWLockExclusive(&g_ll);
    for (k = 0; k < PROBE; k++) {
        H1Dsl* e = &g_dsl[(i + k) & (NL - 1u)];
        if (e->h == (uint64_t)h || !e->h) { slot = (i + k) & (NL - 1u); break; }
    }
    if (slot == 0xffffffffu) slot = i; /* full there: the oldest guess is overwritten */
    g_dsl[slot].h = (uint64_t)h;
    g_dsl[slot].nbind = ci->bindingCount;
    g_dsl[slot].ndesc = nd;
    g_dsl[slot].flags = (uint32_t)ci->flags;
    ReleaseSRWLockExclusive(&g_ll);
    InterlockedIncrement(&g_n_dsl);
    if (ci->flags & VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR) InterlockedIncrement(&g_n_dsl_push);
    InterlockedAdd64(&g_ticks_hook, qpc() - t0);
}

static const H1Dsl* dsl_find(uint64_t h)
{
    uint32_t i = lidx(h), k;
    for (k = 0; k < PROBE; k++) {
        const H1Dsl* e = &g_dsl[(i + k) & (NL - 1u)];
        if (e->h == h) return e;
        if (!e->h) return NULL;
    }
    return g_dsl[i].h == h ? &g_dsl[i] : NULL;
}

void h1_pl_created(VkPipelineLayout h, const VkPipelineLayoutCreateInfo* ci)
{
    uint32_t i, k, slot = 0xffffffffu, nb = 0, nd = 0, push = 0, miss = 0;
    LONG64 t0;
    if (!g_on || !h || !ci) return;
    t0 = qpc();
    AcquireSRWLockExclusive(&g_ll);
    for (k = 0; ci->pSetLayouts && k < ci->setLayoutCount; k++) {
        const H1Dsl* d = dsl_find((uint64_t)ci->pSetLayouts[k]);
        if (!d) { miss++; continue; }
        nb += d->nbind;
        nd += d->ndesc;
        if (d->flags & VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR) push = 1;
    }
    i = lidx((uint64_t)h);
    for (k = 0; k < PROBE; k++) {
        H1Pl* e = &g_pl[(i + k) & (NL - 1u)];
        if (e->h == (uint64_t)h || !e->h) { slot = (i + k) & (NL - 1u); break; }
    }
    if (slot == 0xffffffffu) slot = i;
    g_pl[slot].h = (uint64_t)h;
    g_pl[slot].nsets = ci->setLayoutCount;
    g_pl[slot].nbind = nb;
    g_pl[slot].ndesc = nd;
    g_pl[slot].push = push;
    g_pl[slot].missing = miss;
    ReleaseSRWLockExclusive(&g_ll);
    if (push) lfilt_set((uint64_t)h, LF_PUSH); /* r2h2 A1: watched from its creation (before any pipeline of it can be paired) */
    InterlockedIncrement(&g_n_pl);
    InterlockedAdd64(&g_ticks_hook, qpc() - t0);
}

int h1_layout_facts(VkPipelineLayout lay, int* push, uint32_t* nbind)
{
    uint32_t i = lidx((uint64_t)lay), k;
    int found = 0;
    *push = 0;
    *nbind = 0;
    AcquireSRWLockShared(&g_ll);
    for (k = 0; k < PROBE; k++) {
        const H1Pl* e = &g_pl[(i + k) & (NL - 1u)];
        if (e->h == (uint64_t)lay) { *push = (int)e->push; *nbind = e->nbind; found = !e->missing; break; }
        if (!e->h) break;
    }
    ReleaseSRWLockShared(&g_ll);
    return found;
}

void h1_enemy_pipeline(int fam, int patched, VkPipelineLayout lay)
{
    H1Pl p;
    uint32_t i, k;
    int found = 0;
    LONG n, m;
    LONG64 t0;
    if (!g_on || fam < 0 || fam >= HTE_FAMILIES) return;
    t0 = qpc();
    memset(&p, 0, sizeof p);
    i = lidx((uint64_t)lay);
    AcquireSRWLockShared(&g_ll);
    for (k = 0; k < PROBE; k++) {
        const H1Pl* e = &g_pl[(i + k) & (NL - 1u)];
        if (e->h == (uint64_t)lay) { p = *e; found = 1; break; }
        if (!e->h) break;
    }
    ReleaseSRWLockShared(&g_ll);
    n = InterlockedIncrement(&g_fam_pipes[fam]);
    if (patched) InterlockedIncrement(&g_fam_patched[fam]);
    if (found && p.push) InterlockedIncrement(&g_fam_push[fam]);
    if (!found) InterlockedIncrement(&g_fam_nopl[fam]);
    do { m = g_fam_bmax[fam]; } while (found && (LONG)p.nbind > m && InterlockedCompareExchange(&g_fam_bmax[fam], (LONG)p.nbind, m) != m);
    if (!g_logs) {
    } else if (found)
        htlog_printf("[h1] pipeline %08x (%s, %s) #%ld: bindings %u (descriptors %u) in %u set(s), push descriptor %s%s", HTE_FAM[fam].hash,
                     HTE_FAM[fam].name, patched ? "patched" : "original", n, p.nbind, p.ndesc, p.nsets, p.push ? "yes" : "no",
                     p.missing ? " (a set layout was not seen)" : "");
    else
        htlog_printf("[h1] pipeline %08x (%s, %s) #%ld: its pipeline layout was not seen (no binding count)", HTE_FAM[fam].hash,
                     HTE_FAM[fam].name, patched ? "patched" : "original", n);
    InterlockedAdd64(&g_ticks_hook, qpc() - t0);
}

/* ---------------------------------------------------------------- (c) the player paint walk */
#define VA_WCM 0x553e878ull
static HtEwPlEntry g_pe[HT_EW_PL_KEEP];
static unsigned g_pn;
static HtEwPlStat g_pst;
static uint32_t g_pgen;
static int g_ins_same = -1, g_walked;
static uint64_t g_ins_e005, g_ins_w004a;
static unsigned g_match_n, g_match_exact;
static unsigned g_gloss_n, g_gloss_inside; /* w004c: gloss images of the list / of them inside a named view (the health) */
static char g_why[96];

static int walk_rd(uint64_t addr, void* out, size_t n, void* user)
{
    (void)user;
    return game_read_mem(addr, out, n) ? 0 : 1; /* e005's callback: 0 = ok */
}

static uint64_t base_shad(const HtEwPlEntry* e) { return ((((uint64_t)(e->w1 & 0x3fu)) << 32) | (uint64_t)e->w0) << 8; } /* AmdGpu::Image::Address */

/* how many images fall inside a named ImageView, how many of them are the base of one ("exact": per image), and the first view of
 * each; worker only. One pass over the table under the shared lock (every image tested per entry), so a view-name hook waits at
 * most one table pass; the text is made after. */
static void match_views(char* detail, size_t dn)
{
    unsigned i, k, hits = 0, exact = 0, n = g_pn < HT_EW_PL_KEEP ? g_pn : HT_EW_PL_KEEP;
    unsigned nv[HT_EW_PL_KEEP], ex[HT_EW_PL_KEEP];
    uint64_t b[HT_EW_PL_KEEP];
    H1View fv[HT_EW_PL_KEEP];
    size_t at = 0;
    if (detail && dn) detail[0] = 0;
    for (i = 0; i < n; i++) {
        b[i] = base_shad(&g_pe[i]);
        nv[i] = 0;
        ex[i] = 0;
    }
    AcquireSRWLockShared(&g_vl);
    for (k = 0; k < NV && n; k++) {
        const H1View* v = &g_v[k];
        if (!v->handle) continue;
        for (i = 0; i < n; i++) {
            if (b[i] < v->addr || b[i] - v->addr >= v->size) continue;
            if (!nv[i]) fv[i] = *v;
            if (v->addr == b[i]) ex[i] = 1;
            nv[i]++;
        }
    }
    ReleaseSRWLockShared(&g_vl);
    g_gloss_n = g_gloss_inside = 0;
    for (i = 0; i < n; i++) {
        if (g_pe[i].gloss) { g_gloss_n++; if (nv[i]) g_gloss_inside++; }
        if (nv[i]) hits++;
        exact += ex[i];
        if (detail && at + 96 < dn) {
            int r;
            if (nv[i])
                r = _snprintf_s(detail + at, dn - at, _TRUNCATE, "%s[%u: %u views%s, first %ux%ux%u 0x%llx:0x%llx]", at ? " " : "", i, nv[i], ex[i] ? ", one starts at its base" : "", fv[i].w,
                                fv[i].h, fv[i].d, (unsigned long long)fv[i].addr, (unsigned long long)fv[i].size);
            else
                r = _snprintf_s(detail + at, dn - at, _TRUNCATE, "%s[%u: no view]", at ? " " : "", i);
            if (r > 0) at += (size_t)r;
        }
    }
    g_match_n = hits;
    g_match_exact = exact;
}

static void hot_list_set(void);
static void log_list(void)
{
    unsigned i;
    char det[1400];
    match_views(det, sizeof det);
    hot_list_set();
    if (!g_logs) return;
    htlog_printf("[h1] paint list #%u: %u images | walk: parts 0x%llx, holders %u (bad %u), sets bad %u, not made %u, width <= 1 %u, copies %u "
                 "(bad %u), srv bad %u, T# dropped %u, duplicates %u, over 32 %u | inside a named ImageView: %u of %u (at a view's base %u)",
                 g_pgen, g_pn, (unsigned long long)g_pst.parts, g_pst.holders, g_pst.bad_holder, g_pst.bad_set, g_pst.not_made, g_pst.bad_width,
                 g_pst.copies, g_pst.bad_copy, g_pst.bad_srv, g_pst.bad_tsharp, g_pst.dup, g_pst.over, g_match_n, g_pn, g_match_exact);
    for (i = 0; i < g_pn; i += 4) {
        char buf[700];
        size_t at = 0;
        unsigned k;
        buf[0] = 0;
        for (k = i; k < g_pn && k < i + 4; k++) {
            const HtEwPlEntry* e = &g_pe[k];
            const uint64_t bs = base_shad(e);
            char sd[48];
            int r;
            sd[0] = 0;
            if (bs != e->base) _snprintf_s(sd, sizeof sd, _TRUNCATE, " (shadPS4 decode 0x%llx)", (unsigned long long)bs);
            r = _snprintf_s(buf + at, sizeof buf - at, _TRUNCATE, "%s[slot %u %s base 0x%llx%s %ux%u T# %08x %08x]", k > i ? " " : "", e->slot,
                            e->gloss ? "gloss" : "colour", (unsigned long long)e->base, sd, e->width, e->height, e->w0, e->w1);
            if (r > 0) at += (size_t)r;
        }
        htlog_printf("[h1] paint list #%u images %u-%u: %s", g_pgen, i, k - 1, buf);
    }
    if (det[0]) htlog_printf("[h1] paint list #%u views: %s", g_pgen, det);
}

void h1_worker_step(const HtGameRead* gr)
{
    LONG64 t0;
    HtEwPlCfg cfg;
    HtEwPlEntry e[HT_EW_PL_KEEP];
    HtEwPlStat st;
    unsigned n = 0;
    uint64_t base, wcm = 0, ins = 0;
    char why[96];
    if (!g_on) return;
    t0 = qpc();
    why[0] = 0;
    memset(&st, 0, sizeof st);
    memset(e, 0, sizeof e); /* the padding too: the list is compared with memcmp */
    base = game_base();
    if (gr->state != GAME_OK || !base) {
        _snprintf_s(why, sizeof why, _TRUNCATE, "no game state");
    } else {
        if (game_read_mem(base + VA_WCM, &wcm, 8) && wcm) game_read_mem(wcm + 0x60, &ins, 8); /* e005's chr_list is_player 1 = [WorldChrMan + 0x60] */
        if (ins != g_ins_e005 || gr->chr != g_ins_w004a) {
            const int same = ins == gr->chr;
            if ((same != g_ins_same || ins != g_ins_e005) && g_logs)
                htlog_printf("[h1] player instance: e005's chain [[base + 0x553e878] + 0x60] = 0x%llx, w004a's reader = 0x%llx: %s", (unsigned long long)ins,
                             (unsigned long long)gr->chr, same ? "the same" : "DIFFERENT");
            g_ins_same = same;
            g_ins_e005 = ins;
            g_ins_w004a = gr->chr;
        }
        if (!ins) _snprintf_s(why, sizeof why, _TRUNCATE, "no player instance");
        else {
            cfg.vt_holder = base + HT_EW_VT_HOLDER;  /* eboot base + ELF VA (bbhost's Rva; shadPS4 maps the eboot at base) */
            cfg.vt_set = base + HT_EW_VT_SET;
            cfg.vt_copy = base + HT_EW_VT_COPY;
            cfg.vt_srv = base + HT_EW_VT_SRV;
            n = ht_ew_player_walk(&cfg, ins, walk_rd, NULL, e, &st);
            if (st.no_parts) _snprintf_s(why, sizeof why, _TRUNCATE, "player 0x%llx: no parts box at +0x4d0", (unsigned long long)ins);
            else if (!n) _snprintf_s(why, sizeof why, _TRUNCATE, "player 0x%llx: no paint image passed the checks", (unsigned long long)ins);
        }
    }
    g_walked++;
    if (n != g_pn || memcmp(e, g_pe, n * sizeof e[0])) {
        memcpy(g_pe, e, n * sizeof e[0]);
        g_pn = n;
        g_pst = st;
        g_pgen++;
        log_list();
    } else {
        g_pst = st;
    }
    if (strcmp(why, g_why)) {
        if (why[0] && g_logs) htlog_printf("[h1] paint walk: %s", why);
        memcpy(g_why, why, sizeof why);
    }
    InterlockedAdd64(&g_ticks_worker, qpc() - t0);
}

static void h1_health_second(double hook_ms);
void h1_second(void)
{
    static const char* const kT[NTYPES] = {
        "unknown", "instance", "physical_device", "device", "queue", "semaphore", "command_buffer", "fence", "device_memory", "buffer",
        "image", "event", "query_pool", "buffer_view", "image_view", "shader_module", "pipeline_cache", "pipeline_layout", "render_pass",
        "pipeline", "descriptor_set_layout", "sampler", "descriptor_pool", "descriptor_set", "framebuffer", "command_pool"};
    char types[700], fam[1400], bad[100];
    size_t at = 0;
    int t, f;
    LARGE_INTEGER fq;
    LONG64 th, tw;
    LONG64 t0;
    uint32_t used;
    if (!g_on) return;
    t0 = qpc();
    types[0] = 0;
    for (t = 0; t < NTYPES; t++) {
        const LONG c = g_names[t];
        int r;
        if (!c) continue;
        r = _snprintf_s(types + at, sizeof types - at, _TRUNCATE, "%s%s %ld", at ? ", " : "", t < 26 ? kT[t] : t == NTYPES - 1 ? "other" : "type", c);
        if (r > 0) at += (size_t)r;
    }
    at = 0;
    fam[0] = 0;
    for (f = 0; f < HTE_FAMILIES; f++) {
        int r;
        if (!g_fam_pipes[f]) continue;
        r = _snprintf_s(fam + at, sizeof fam - at, _TRUNCATE, "%s%08x %ld (patched %ld, push %ld, max bindings %ld%s)", at ? ", " : "", HTE_FAM[f].hash,
                        g_fam_pipes[f], g_fam_patched[f], g_fam_push[f], g_fam_bmax[f], g_fam_nopl[f] ? ", layout not seen" : "");
        if (r > 0) at += (size_t)r;
    }
    if (g_pn) match_views(NULL, 0);
    else g_gloss_n = g_gloss_inside = 0;
    AcquireSRWLockShared(&g_vl);
    used = g_vused;
    strncpy_s(bad, sizeof bad, g_bad_example, _TRUNCATE);
    ReleaseSRWLockShared(&g_vl);
    InterlockedAdd64(&g_ticks_worker, qpc() - t0);
    th = InterlockedExchange64(&g_ticks_hook, 0);
    tw = InterlockedExchange64(&g_ticks_worker, 0);
    QueryPerformanceFrequency(&fq);
    h1_health_second((double)th * 1000.0 / (double)fq.QuadPart);
    if (g_logs) htlog_printf("[h1] 1s: names by type: %s | ImageView table: %u entries, parsed %ld, parse failures %ld%s%s%s, evicted %ld | layouts: set %ld (push %ld), "
                 "pipeline %ld | enemy pipelines: %s | player: e005 chain vs w004a %s, paint images %u, inside a named view %u (at a view's base %u), walks %d | "
                 "cpu this second: hooks %.3f ms, worker %.3f ms",
                 types[0] ? types : "-", used, g_parse_ok, g_parse_bad, bad[0] ? " (first: \"" : "", bad, bad[0] ? "\")" : "", g_evicted, g_n_dsl,
                 g_n_dsl_push, g_n_pl, fam[0] ? fam : "none yet", g_ins_same < 0 ? "-" : g_ins_same ? "same" : "DIFFERENT", g_pn, g_match_n,
                 g_match_exact, g_walked, (double)th * 1000.0 / (double)fq.QuadPart, (double)tw * 1000.0 / (double)fq.QuadPart);
    g_walked = 0;
}

/* ================================================================ w004c: H1 active */
#define NPP 4096u                    /* pipeline pairs (power of two) */
#define NLY 4096u                    /* H1 layouts */
#define NCB 1024u                    /* command buffers */
#define PPROBE 32u
typedef struct H1Pair { uint64_t p, dev, orig, mag, lay; int fam, gloss, colour; uint32_t used; int app_orig; LONG64 live; } H1Pair; /* used 1 live,
                                                    2 gone; w006: app_orig 1 = orig is the app's own pipeline (background compile): never handed back;
                                                    r2h: live = the QPC time a paired entry went live (0 = unpaired) */
typedef struct H1Lay { uint64_t lay; int gloss, colour; uint32_t refs, used; LONG64 live; } H1Lay;      /* gloss -2 = two answers;
                                                    r3 B2: live = the QPC time of the most recent pair add for THIS layout (under g_ppl) */
typedef struct H1Cb { volatile LONG64 key; volatile uint64_t lay; volatile LONG verdict; LONG young; volatile LONG marks; } H1Cb; /* r3 B6:
                                                    marks = UNJUDGED marks made on this slot (a plain add by its recording thread; the worker
                                                    sums them each second for the draw hook cost); r2h2: young (was pad) =
                                                    1 when this judged verdict's push came < 2.0 s after the most recent pair add as of
                                                    that push (finding 2: a skipped draw's push may be left without its bind then) */
#define H1_MARK_NS 3.4 /* r3 B6: the cost of one UNJUDGED mark, ns (unit test 9l: 2.3 - 3.4 ns; the upper value), added to "cpu: draw hooks" */
static LONG64 g_marks_last; /* r3 B6: the marks summed at the last 1 s line */
/* r2h2 A1: V_UNJUDGED = the last push on this command buffer was for a watched push-descriptor layout that is not paired yet
 * (nothing parsed): only a bind of a pair that just went live with exactly that layout is excused by it (the race); never an error
 * when it is left without a bind (unpaired pipelines' binds are not tracked) */
enum { V_NONE = 0, V_PLAYER = 1, V_OTHER = 2, V_UNJUDGED = 3 };
static H1Pair g_pp[NPP];
static H1Lay g_ly[NLY];
static H1Cb g_cbs[NCB];
static SRWLOCK g_ppl = SRWLOCK_INIT;
static volatile uint8_t g_pfilt[NFILT]; /* set at insertion, never cleared: a 0 = surely not ours (no lock); g_lfilt: see (b) */
static volatile LONG g_fam_pair[HTE_FAMILIES], g_fam_unp[HTE_FAMILIES], g_fam_made[HTE_FAMILIES], g_fam_mag[HTE_FAMILIES];
static volatile LONG g_unpaired_live, g_untracked, g_pairs_live, g_pair_fail_logged;
static volatile LONG64 g_pair_n_orig, g_pair_n_mag;
static double g_pair_max_orig, g_pair_max_mag;
/* the player's gloss / colour bases (shadPS4's decode), copied from the walk's list (worker writes, hooks read) */
static uint64_t g_hot_g[HT_EW_PL_KEEP], g_hot_c[HT_EW_PL_KEEP];
static unsigned g_hot_ng, g_hot_nc;
static SRWLOCK g_hl = SRWLOCK_INIT;
/* per-second counters (hooks add, the worker takes) */
static volatile H1Counts g_c;
#define CINC(f) InterlockedIncrement((volatile LONG*)&g_c.f)
static volatile LONG64 g_ticks_draw;
static H1Counts g_last;              /* the last full second (worker) */
static volatile LONG g_healthy, g_health_known, g_judged_seen;
static char g_health_why[200];
static int g_capsule_logged = -1;
static uint64_t g_tot_swapped, g_tot_player, g_tot_dbinds, g_tot_judged;
/* r2h: the race grace. A pair goes live inside the app's vkCreateGraphicsPipelines (often a compile thread) while another thread may
 * already have pushed for its layout (ignored then: not watched yet) and binds the pipeline once the compile returns. For H1_GRACE_S
 * after a pair went live such an order is excused (no stop); older pairs stop H1 exactly as before.
 * r2h2: the bind excuse also needs the UNJUDGED mark of exactly that layout (h1_bind_ex); the push excuse is decided by the left-over
 * push's own time (H1Cb.young, left_over). */
#define H1_GRACE_S 2.0
static volatile LONG64 g_pair_live_last;  /* the QPC time of the most recent paired add (written under g_ppl exclusive) */
static volatile LONG64 g_grace_ticks;     /* H1_GRACE_S in QPC ticks (QueryPerformanceFrequency once, at the first pair add) */
static uint64_t g_tot_exc_bind, g_tot_exc_push;
static LONG64 grace_ticks(void)
{
    LONG64 g = g_grace_ticks;
    if (!g) {
        LARGE_INTEGER fq;
        QueryPerformanceFrequency(&fq);
        g = (LONG64)(H1_GRACE_S * (double)fq.QuadPart);
        InterlockedExchange64(&g_grace_ticks, g);
    }
    return g;
}
/* 1 = live (a QPC time of a paired add) is less than H1_GRACE_S before now */
static int just_live(LONG64 live, LONG64 now) { return live != 0 && now - live < g_grace_ticks; }

static uint32_t pidx(uint64_t h) { return (uint32_t)((h * 0xC2B2AE3D27D4EB4Full) >> 52) & (NPP - 1u); }
static uint32_t cidx(uint64_t h) { return (uint32_t)((h * 0x9E3779B97F4A7C15ull) >> 54) & (NCB - 1u); }

static void hot_list_set(void)
{
    unsigned i;
    AcquireSRWLockExclusive(&g_hl);
    g_hot_ng = g_hot_nc = 0;
    for (i = 0; i < g_pn && i < HT_EW_PL_KEEP; i++) {
        if (g_pe[i].gloss) g_hot_g[g_hot_ng++] = base_shad(&g_pe[i]);
        else g_hot_c[g_hot_nc++] = base_shad(&g_pe[i]);
    }
    ReleaseSRWLockExclusive(&g_hl);
}

void h1_test_set_player(const uint64_t* gloss, unsigned ng, const uint64_t* colour, unsigned nc, int chain_same)
{
    unsigned i;
    AcquireSRWLockExclusive(&g_hl);
    g_hot_ng = ng < HT_EW_PL_KEEP ? ng : HT_EW_PL_KEEP;
    g_hot_nc = nc < HT_EW_PL_KEEP ? nc : HT_EW_PL_KEEP;
    for (i = 0; i < g_hot_ng; i++) g_hot_g[i] = gloss[i];
    for (i = 0; i < g_hot_nc; i++) g_hot_c[i] = colour[i];
    ReleaseSRWLockExclusive(&g_hl);
    g_gloss_n = g_gloss_inside = ng; /* the unit test names every one */
    g_ins_same = chain_same;
}

static int in_list(const uint64_t* l, unsigned n, uint64_t a, uint64_t sz)
{
    unsigned i;
    for (i = 0; i < n; i++)
        if (l[i] >= a && l[i] - a < sz) return 1;
    return 0;
}

/* ---- pairs (creation / destruction) ---- */
static H1Lay* lay_find(uint64_t lay)
{
    uint32_t i = pidx(lay), k;
    for (k = 0; k < PPROBE; k++) {
        H1Lay* e = &g_ly[(i + k) & (NLY - 1u)];
        if (e->used == 1 && e->lay == lay) return e;
        if (!e->used) return NULL;
    }
    return NULL;
}
static H1Pair* pair_find(uint64_t p)
{
    uint32_t i = pidx(p), k;
    for (k = 0; k < PPROBE; k++) {
        H1Pair* e = &g_pp[(i + k) & (NPP - 1u)];
        if (e->used == 1 && e->p == p) return e;
        if (!e->used) return NULL;
    }
    return NULL;
}

int h1_pair_add(uint64_t dev, VkPipeline p, VkPipelineLayout lay, int fam, int gloss, int colour, VkPipeline orig, VkPipeline mag,
                const char* why, double ms_orig, double ms_mag)
{
    return h1_pair_add_ex(dev, p, lay, fam, gloss, colour, orig, mag, why, ms_orig, ms_mag, 0);
}

/* w006: the magenta pipeline of a pair made later (background compile); 1 = stored (H1 then owns it), 0 = no such pair / already set */
int h1_pair_set_mag(uint64_t dev, VkPipeline p, VkPipeline mag)
{
    H1Pair* e;
    int r = 0;
    if (!p || !mag) return 0;
    AcquireSRWLockExclusive(&g_ppl);
    e = pair_find((uint64_t)p);
    if (e && e->dev == dev && e->orig && !e->mag) {
        e->mag = (uint64_t)mag;
        InterlockedIncrement(&g_fam_mag[e->fam]);
        r = 1;
    }
    ReleaseSRWLockExclusive(&g_ppl);
    return r;
}

int h1_pair_add_ex(uint64_t dev, VkPipeline p, VkPipelineLayout lay, int fam, int gloss, int colour, VkPipeline orig, VkPipeline mag,
                   const char* why, double ms_orig, double ms_mag, int orig_is_app)
{
    uint32_t i, k;
    H1Pair* slot = NULL;
    H1Lay* ls = NULL;
    int stored = 0, paired = orig != VK_NULL_HANDLE && gloss >= 0;
    LONG n;
    LONG64 now;
    if (!p || fam < 0 || fam >= HTE_FAMILIES) return 0;
    (void)grace_ticks(); /* r2h: the frequency is read here (creation time), never in a draw hook */
    AcquireSRWLockExclusive(&g_ppl);
    now = qpc(); /* r2h: inside the lock, so the latest paired add's time only grows */
    if (pair_find((uint64_t)p)) { /* a handle value the app re-used without destroying (cannot happen): keep the first */
        ReleaseSRWLockExclusive(&g_ppl);
        return 0;
    }
    i = pidx((uint64_t)p);
    for (k = 0; k < PPROBE && !slot; k++) {
        H1Pair* e = &g_pp[(i + k) & (NPP - 1u)];
        if (e->used != 1) slot = e;
    }
    if (slot && paired) { /* the layout: its gloss binding (shadPS4 makes one layout per pipeline; two answers = no judge) */
        ls = lay_find((uint64_t)lay);
        if (ls) {
            if (ls->gloss != gloss) ls->gloss = -2;
            ls->refs++;
            ls->live = now; /* r3 B2 */
        } else {
            i = pidx((uint64_t)lay);
            for (k = 0; k < PPROBE && !ls; k++) {
                H1Lay* e = &g_ly[(i + k) & (NLY - 1u)];
                if (e->used != 1) {
                    ls = e;
                    e->lay = (uint64_t)lay;
                    e->gloss = gloss;
                    e->colour = colour;
                    e->refs = 1;
                    e->live = now; /* r3 B2 */
                    e->used = 1;
                }
            }
            if (!ls) slot = NULL; /* no room for the layout: not tracked */
        }
        if (ls) lfilt_set((uint64_t)lay, LF_PAIRED); /* r2h2: an OR (h1_pl_created may set LF_PUSH on the same byte) */
    }
    if (slot) {
        slot->p = (uint64_t)p;
        slot->dev = dev;
        slot->orig = paired ? (uint64_t)orig : 0;
        slot->mag = paired ? (uint64_t)mag : 0;
        slot->lay = (uint64_t)lay;
        slot->fam = fam;
        slot->gloss = gloss;
        slot->colour = colour;
        slot->app_orig = orig_is_app ? 1 : 0;
        slot->live = paired ? now : 0; /* r2h: before the entry is used (same lock) */
        if (paired) g_pair_live_last = now;
        slot->used = 1;
        g_pfilt[fidx((uint64_t)p)] = 1;
        stored = 1;
    }
    ReleaseSRWLockExclusive(&g_ppl);
    if (!stored) {
        InterlockedIncrement(&g_untracked);
        capsule_now(); /* before the app gets the pipeline: no draw of it runs without the cylinder */
        htlog_printf("[h1] pair %08x: the pair table is full: this pipeline is not tracked (the D cylinder stays for the rest of the run)",
                     HTE_FAM[fam].hash);
        return 0;
    }
    InterlockedIncrement(&g_fam_made[fam]);
    if (paired) {
        n = InterlockedIncrement(&g_fam_pair[fam]);
        InterlockedIncrement(&g_pairs_live);
        if (mag) InterlockedIncrement(&g_fam_mag[fam]);
        if (ms_orig > 0.0) {
            InterlockedIncrement64(&g_pair_n_orig);
            if (ms_orig > g_pair_max_orig) g_pair_max_orig = ms_orig;
        }
        if (ms_mag > 0.0) {
            InterlockedIncrement64(&g_pair_n_mag);
            if (ms_mag > g_pair_max_mag) g_pair_max_mag = ms_mag;
        }
        if (orig_is_app)
            htlog_printf("[h1] pair %08x (%s) live #%ld: original = the app's pipeline (w006 background compile), gloss binding %d, colour binding %d (inferred)",
                         HTE_FAM[fam].hash, HTE_FAM[fam].name, n, gloss, colour);
        else
            htlog_printf("[h1] pair %08x (%s) live #%ld: original %.1f ms, gloss binding %d, colour binding %d (inferred)", HTE_FAM[fam].hash,
                         HTE_FAM[fam].name, n, ms_orig, gloss, colour);
        if (mag) htlog_printf("[h1] pair %08x: magenta (debug) %.1f ms", HTE_FAM[fam].hash, ms_mag);
    } else {
        InterlockedIncrement(&g_fam_unp[fam]);
        InterlockedIncrement(&g_unpaired_live);
        capsule_now(); /* before the app gets the pipeline: no draw of it runs without the cylinder (not only at the next publish) */
        htlog_printf("[h1] pair %08x (%s): UNPAIRED - %s (the D cylinder stays while it lives)", HTE_FAM[fam].hash, HTE_FAM[fam].name,
                     why && why[0] ? why : "no original pipeline");
    }
    return 1;
}

static void pair_drop(H1Pair* e)
{
    if (e->orig) {
        H1Lay* l = lay_find(e->lay);
        if (l && l->refs && --l->refs == 0) l->used = 2;
        InterlockedDecrement(&g_fam_pair[e->fam]);
        InterlockedDecrement(&g_pairs_live);
        if (e->mag) InterlockedDecrement(&g_fam_mag[e->fam]);
    } else {
        InterlockedDecrement(&g_fam_unp[e->fam]);
        InterlockedDecrement(&g_unpaired_live);
    }
    e->used = 2;
}

int h1_pair_take(uint64_t dev, VkPipeline p, VkPipeline* orig, VkPipeline* mag)
{
    H1Pair* e;
    int r = 0;
    *orig = *mag = VK_NULL_HANDLE;
    if (!p || !g_pfilt[fidx((uint64_t)p)]) return 0;
    AcquireSRWLockExclusive(&g_ppl);
    e = pair_find((uint64_t)p);
    if (e && e->dev == dev) {
        *orig = e->app_orig ? VK_NULL_HANDLE : (VkPipeline)e->orig; /* w006: the app destroys its own */
        *mag = (VkPipeline)e->mag;
        pair_drop(e);
        r = 1;
    }
    ReleaseSRWLockExclusive(&g_ppl);
    return r;
}

int h1_pair_take_device(uint64_t dev, VkPipeline* out, int max)
{
    uint32_t i;
    int n = 0;
    AcquireSRWLockExclusive(&g_ppl);
    for (i = 0; i < NPP && n + 2 <= max; i++) {
        H1Pair* e = &g_pp[i];
        if (e->used != 1 || e->dev != dev) continue;
        if (e->orig && !e->app_orig) out[n++] = (VkPipeline)e->orig;
        if (e->mag) out[n++] = (VkPipeline)e->mag;
        pair_drop(e);
    }
    ReleaseSRWLockExclusive(&g_ppl);
    return n;
}

/* ---- the per-draw hooks ---- */
static H1Cb* cb_slot(uint64_t cb, int claim)
{
    uint32_t i = cidx(cb), k;
    for (k = 0; k < 64u; k++) {
        H1Cb* s = &g_cbs[(i + k) & (NCB - 1u)];
        const uint64_t key = (uint64_t)s->key;
        if (key == cb) return s;
        if (!key) {
            if (!claim) return NULL;
            if (InterlockedCompareExchange64(&s->key, (LONG64)cb, 0) == 0) return s;
            if ((uint64_t)s->key == cb) return s;
        }
    }
    return NULL;
}

/* r2h2 A4: the previous push on this command buffer had no bind (a command buffer is recorded by one thread at a time). A judged
 * verdict left so is excused only when ITS push came < 2.0 s after the most recent pair add as of that push (young, stored then):
 * Lantern records a draw's push and then leaves the draw out while its pipeline compiles (vk_rasterizer.cpp 3816 / 3853), and the
 * pair of that pipeline may have gone live just before the push ran. Otherwise STOP_PUSH_NO_BIND as r2. An UNJUDGED mark left
 * without a bind is never an error. */
static void left_over(const H1Cb* s)
{
    const LONG v = s->verdict;
    if (v != V_PLAYER && v != V_OTHER) return;
    if (s->young) CINC(excused_push);
    else { CINC(push_no_bind); stop_h1(STOP_PUSH_NO_BIND); }
}

void h1_push(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout lay, uint32_t set, uint32_t n, const VkWriteDescriptorSet* w)
{
    LONG64 t0;
    H1Lay* l = NULL;
    H1Cb* s;
    int gloss = -1, colour = -1;
    uint32_t k;
    uint64_t gv = 0, cv = 0, a, sz;
    LONG v;
    LONG64 llive = 0; /* r3 B2: this layout's own pair add time */
    const uint8_t f = g_lfilt[fidx((uint64_t)lay)];
    if (!f || !g_on || g_stop) return; /* every other push (and all after a stop): nothing read, nothing written */
    t0 = (f & LF_PAIRED) ? qpc() : 0;
    if (f & LF_PAIRED) {
        AcquireSRWLockShared(&g_ppl);
        l = lay_find((uint64_t)lay);
        if (l) { gloss = l->gloss; colour = l->colour; llive = l->live; }
        ReleaseSRWLockShared(&g_ppl);
    }
    if (!l) {
        /* r2h2 A1: a watched push-descriptor layout without a pair (yet): "layout + UNJUDGED", nothing parsed, no lock, no clock
         * read (it runs for most of the app's pushes; r3 B6: counted per slot and added to "cpu: draw hooks" as count x H1_MARK_NS).
         * Graphics only (only graphics binds are tracked). No slot left: nothing stored (a bind that needed the mark then stops
         * H1, the safe look; the next push of a paired layout on such a command buffer stops it with STOP_CB_FULL as r2). */
        if ((f & LF_PUSH) && bp == VK_PIPELINE_BIND_POINT_GRAPHICS && (s = cb_slot((uint64_t)cb, 1)) != NULL) {
            left_over(s);
            s->lay = (uint64_t)lay;
            s->young = 0;
            s->verdict = V_UNJUDGED;
            s->marks++; /* r3 B6: no lock, no clock (one slot = one recording thread) */
        }
        if (t0) InterlockedAdd64(&g_ticks_draw, qpc() - t0);
        return;
    }
    CINC(push_h1);
    s = cb_slot((uint64_t)cb, 1);
    if (!s) { CINC(cb_full); stop_h1(STOP_CB_FULL); InterlockedAdd64(&g_ticks_draw, qpc() - t0); return; }
    left_over(s); /* r2h2 A4 (replaces r2h's "any pair live < 2.0 s at this push") */
    if (bp != VK_PIPELINE_BIND_POINT_GRAPHICS || set != 0 || gloss < 0) {
        CINC(odd_set);
        v = V_OTHER;
    } else {
        for (k = 0; w && k < n; k++) {
            const VkWriteDescriptorSet* x = &w[k];
            if (x->dstArrayElement != 0 || x->descriptorCount < 1 || !x->pImageInfo) continue;
            if (x->descriptorType != VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE && x->descriptorType != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER &&
                x->descriptorType != VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)
                continue;
            if ((int)x->dstBinding == gloss) gv = (uint64_t)x->pImageInfo[0].imageView;
            if ((int)x->dstBinding == colour) cv = (uint64_t)x->pImageInfo[0].imageView;
        }
        if (!gv) {
            CINC(no_write);
            v = V_OTHER;
        } else if (!view_range(gv, &a, &sz)) {
            CINC(unnamed);
            v = V_OTHER;
        } else {
            int pl, cl = -1;
            AcquireSRWLockShared(&g_hl);
            pl = in_list(g_hot_g, g_hot_ng, a, sz);
            ReleaseSRWLockShared(&g_hl);
            if (pl && cv && view_range(cv, &a, &sz)) {
                AcquireSRWLockShared(&g_hl);
                cl = in_list(g_hot_c, g_hot_nc, a, sz);
                ReleaseSRWLockShared(&g_hl);
            }
            if (cl == 1) CINC(colour_agree);
            else if (pl) CINC(colour_disagree);
            if (pl) CINC(player);
            else CINC(other);
            v = pl ? V_PLAYER : V_OTHER;
        }
    }
    s->lay = (uint64_t)lay;
    s->young = just_live(llive, t0); /* r3 B2 (r2h2 verifier 2): this push's own time against ITS layout's most recent pair add (r2h2: any
                                      * pipeline's); the Lantern skip case stays excused - its own pair went live just before the push */
    s->verdict = v;
    InterlockedAdd64(&g_ticks_draw, qpc() - t0);
}

VkPipeline h1_bind(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p)
{
    int sw;
    return h1_bind_ex(cb, bp, p, &sw);
}

/* w006: *swapped = 1 when this bind was judged the player's and swapped (to the original or, debug Tint, magenta): the background
 * compile layer then keeps it; 0 = the app's pipeline (the caller may bind its patched copy) */
VkPipeline h1_bind_ex(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p, int* swapped)
{
    LONG64 t0;
    H1Pair* e;
    H1Cb* s;
    uint64_t lay = 0, orig = 0, mag = 0;
    VkPipeline r = p;
    LONG v;
    LONG64 live = 0;
    *swapped = 0;
    if (bp != VK_PIPELINE_BIND_POINT_GRAPHICS || !g_pfilt[fidx((uint64_t)p)] || !g_on) return p; /* every other bind: the app's */
    t0 = qpc();
    AcquireSRWLockShared(&g_ppl);
    e = pair_find((uint64_t)p);
    if (e) { lay = e->lay; orig = e->orig; mag = e->mag; live = e->live; }
    ReleaseSRWLockShared(&g_ppl);
    if (!e) { InterlockedAdd64(&g_ticks_draw, qpc() - t0); return p; }
    CINC(d_binds);
    if (g_stop) { CINC(stopped); InterlockedAdd64(&g_ticks_draw, qpc() - t0); return p; } /* H1 stopped for this run: the app's pipeline */
    s = cb_slot((uint64_t)cb, 0);
    v = s && s->lay == lay ? s->verdict : V_NONE;
    if (s && v != V_NONE) s->verdict = V_NONE; /* one push, one bind (r2h2: an UNJUDGED mark is consumed the same way) */
    if (v == V_NONE || v == V_UNJUDGED) {
        if (orig) { /* an unpaired pipeline's binds are not tracked (normal) */
            if (v == V_UNJUDGED && just_live(live, t0)) {
                /* r2h2 A2: this command buffer's last push was for exactly this pipeline's layout while it was not paired yet, and
                 * this pair went live < 2.0 s ago: the race (the push ran before the compile that made the pair returned), not a
                 * wrong order. No stop, never judged (never makes H1 healthy by itself). INI h1 = 1: the original (the look
                 * before the pair existed); h1 = 0: the app's pipeline (finding 3) */
                CINC(excused_bind);
                if (g_swap) {
                    r = (VkPipeline)orig;
                    *swapped = 1;
                }
            } else {
                CINC(bind_no_push);
                stop_h1(STOP_BIND_NO_PUSH); /* the cylinder is set before this bind returns: this draw already has it */
            }
        }
    } else {
        CINC(judged);
        if (!g_judged_seen) InterlockedExchange(&g_judged_seen, 1); /* the order push -> bind seen once (the health needs it) */
        if (v == V_PLAYER) {
            if (!orig) CINC(missed_nopair);
            else if (!g_swap) CINC(missed_off);
#ifdef HTWET_H1_DEBUG
            else if (g_tint && mag) { r = (VkPipeline)mag; CINC(swapped_mag); *swapped = 1; }
#endif
            else { r = (VkPipeline)orig; CINC(swapped); *swapped = 1; }
        }
    }
    (void)mag;
    InterlockedAdd64(&g_ticks_draw, qpc() - t0);
    return r;
}

static void take_counts(H1Counts* o, int reset)
{
    volatile LONG* src = (volatile LONG*)&g_c;
    int32_t* dst = (int32_t*)o;
    size_t i;
    for (i = 0; i < sizeof(H1Counts) / sizeof(int32_t); i++) dst[i] = reset ? (int32_t)InterlockedExchange(&src[i], 0) : (int32_t)src[i];
}
void h1_test_counts(H1Counts* c, int reset) { take_counts(c, reset); }

/* ---- health (once a second, worker) ---- */
static void h1_health_second(double hook_ms)
{
    char why[200], fam[1400];
    size_t at = 0;
    int ok = 1, f;
    LARGE_INTEGER fq;
    double draw_ms;
    LONG64 td = InterlockedExchange64(&g_ticks_draw, 0);
    take_counts(&g_last, 1);
    g_tot_swapped += (uint64_t)(g_last.swapped + g_last.swapped_mag);
    g_tot_player += (uint64_t)g_last.player;
    g_tot_dbinds += (uint64_t)g_last.d_binds;
    g_tot_judged += (uint64_t)g_last.judged;
    g_tot_exc_bind += (uint64_t)g_last.excused_bind;
    g_tot_exc_push += (uint64_t)g_last.excused_push;
    QueryPerformanceFrequency(&fq);
    draw_ms = (double)td * 1000.0 / (double)fq.QuadPart;
    why[0] = 0;
    if (g_stop && !g_stop_logged) {
        htlog_printf("[h1] STOP for this run: %s. No more swaps; the D cylinder stays (w004b's look) until shadPS4 is restarted", stop_text(g_stop));
        g_stop_logged = 1;
    }
#define NOT(cond, ...) do { if (ok && (cond)) { ok = 0; _snprintf_s(why, sizeof why, _TRUNCATE, __VA_ARGS__); } } while (0)
    NOT(!g_swap, "INI h1 = 0");
    NOT(!g_build, "h1 was 0 at the game start (no pairs)");
    NOT(!g_on, "the H1 tables are off");
    NOT(g_stop, "H1 stopped for this run: %s", stop_text(g_stop));
    NOT(g_parse_ok == 0, "no ImageView name seen yet");
    NOT(g_ins_same != 1, "e005's player chain is not w004a's player (or not read)");
    NOT(g_hot_ng == 0, "no player paint gloss image");
    NOT(g_gloss_inside < g_gloss_n, "%u of %u player gloss images inside a named view", g_gloss_inside, g_gloss_n);
    NOT(g_unpaired_live > 0, "%ld D pipeline(s) without a pair", g_unpaired_live);
    NOT(g_untracked > 0, "%ld D pipeline(s) not tracked (table full)", g_untracked);
    /* fix round: the cylinder goes only with at least one live paired D pipeline whose draw was judged (push -> bind seen) */
    NOT(g_pairs_live <= 0, "no paired D pipeline yet");
    NOT(!g_judged_seen, "no D draw judged yet (push -> bind not seen yet)");
#undef NOT
    InterlockedExchange(&g_healthy, ok);
    InterlockedExchange(&g_health_known, 1);
    strncpy_s(g_health_why, sizeof g_health_why, ok ? "" : why, _TRUNCATE);
    fam[0] = 0;
    for (f = 0; f < HTE_FAMILIES; f++) {
        int r;
        if (!g_fam_made[f]) continue;
        r = _snprintf_s(fam + at, sizeof fam - at, _TRUNCATE, "%s%08x %ld (magenta %ld, unpaired %ld)", at ? ", " : "", HTE_FAM[f].hash,
                        g_fam_pair[f], g_fam_mag[f], g_fam_unp[f]);
        if (r > 0) at += (size_t)r;
    }
    if (g_capsule_logged != (ok ? 0 : 1)) {
        htlog_printf("[h1] D cylinder %s: %s", ok ? "OFF (H1 healthy: the player's D draws use their original pipeline)" : "ON (w004b's look)",
                     ok ? "every condition holds" : why);
        g_capsule_logged = ok ? 0 : 1;
    }
    if (!g_on) return;
    {
        char sw[96], hs[240];
        unsigned cb_used = 0, i;
        LONG64 marks = 0, dm;
        for (i = 0; i < NCB; i++) { cb_used += g_cbs[i].key != 0; marks += g_cbs[i].marks; } /* r2h2: the worker counts (no cost in the hooks) */
        dm = marks - g_marks_last; /* r3 B6: this second's UNJUDGED marks */
        g_marks_last = marks;
        if (dm < 0) dm = 0;
        draw_ms += (double)dm * H1_MARK_NS * 1.0e-6;
#ifdef HTWET_H1_DEBUG
        _snprintf_s(sw, sizeof sw, _TRUNCATE, "%d (to the original %d, to magenta %d)", g_last.swapped + g_last.swapped_mag, g_last.swapped,
                    g_last.swapped_mag);
#else
        _snprintf_s(sw, sizeof sw, _TRUNCATE, "%d (to the original)", g_last.swapped);
#endif
        _snprintf_s(hs, sizeof hs, _TRUNCATE, ok ? "HEALTHY" : "not healthy (%s)", why);
        htlog_printf("[h1] swap 1s: %s | D cylinder %s, P cylinder on | enemy view %s | D binds %d (judged %d), pushes judged %d: player %d, other %d (view not "
                     "named %d, no gloss write %d, odd set %d) | swapped %s, missed: no pair %d, swap off %d | bind without push %d, push without bind %d, "
                     "cb table full %d, binds after a stop %d | player colour binding agrees %d, not %d | pairs live per family: %s | pair ms: original n %lld "
                     "max %.1f, magenta n %lld max %.1f | totals: D binds %llu, judged %llu, player %llu, swapped %llu | cpu: draw hooks %.3f ms, other hooks %.3f ms"
                     " | excused (pair just live): bind %d, push %d, totals: bind %llu, push %llu" /* r2h: appended; every token before is unchanged */
                     " | cb slots used %u of %u" /* r2h2: appended (UNJUDGED marks claim slots for every graphics-push command buffer) */
                     " | push marks %lld (in the draw hooks figure at %.1f ns each)", /* r3 B6: appended */
                     hs, h1_capsule_d() ? "on" : "off", g_tint ? "Tint" : "not Tint", g_last.d_binds, g_last.judged, g_last.push_h1, g_last.player,
                     g_last.other, g_last.unnamed, g_last.no_write, g_last.odd_set, sw, g_last.missed_nopair, g_last.missed_off, g_last.bind_no_push,
                     g_last.push_no_bind, g_last.cb_full, g_last.stopped, g_last.colour_agree, g_last.colour_disagree, fam[0] ? fam : "none yet",
                     g_pair_n_orig, g_pair_max_orig, g_pair_n_mag, g_pair_max_mag, (unsigned long long)g_tot_dbinds, (unsigned long long)g_tot_judged,
                     (unsigned long long)g_tot_player, (unsigned long long)g_tot_swapped, draw_ms, hook_ms, g_last.excused_bind, g_last.excused_push,
                     (unsigned long long)g_tot_exc_bind, (unsigned long long)g_tot_exc_push, cb_used, NCB, (long long)dm, H1_MARK_NS);
    }
}

/* the last health second, and at once (every 100 ms publish) while a D pipeline without its pair lives: no window of a second */
int h1_capsule_d(void)
{
    return !(g_on && g_swap && g_build && g_healthy && g_health_known) || g_unpaired_live > 0 || g_untracked > 0 || g_stop != 0;
}
void h1_test_reset_stop(void)
{
    InterlockedExchange(&g_stop, 0);
    g_stop_logged = 0;
}
void h1_test_age_pairs(double seconds)
{
    LARGE_INTEGER fq;
    LONG64 d;
    uint32_t i;
    QueryPerformanceFrequency(&fq);
    d = (LONG64)(seconds * (double)fq.QuadPart);
    AcquireSRWLockExclusive(&g_ppl);
    for (i = 0; i < NPP; i++)
        if (g_pp[i].live) g_pp[i].live -= d;
    if (g_pair_live_last) g_pair_live_last -= d;
    for (i = 0; i < NLY; i++) /* r3 B2 */
        if (g_ly[i].live) g_ly[i].live -= d;
    ReleaseSRWLockExclusive(&g_ppl);
}

void h1_state_text(char* o, int n)
{
    _snprintf_s(o, (size_t)n, _TRUNCATE, "H1 %s%s%s, D cylinder %s, pairs %ld (unpaired %ld), last second: player %d swapped %d missed %d",
                g_swap && g_build ? (g_healthy ? "healthy" : "not healthy") : "off", g_healthy || !(g_swap && g_build) ? "" : ": ",
                g_healthy || !(g_swap && g_build) ? "" : g_health_why, h1_capsule_d() ? "on" : "off", g_pairs_live, g_unpaired_live,
                g_last.player, g_last.swapped + g_last.swapped_mag, g_last.missed_nopair + g_last.missed_off);
}
