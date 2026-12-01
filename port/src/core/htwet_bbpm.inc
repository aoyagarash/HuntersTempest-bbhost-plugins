/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_bbpm.inc - BBPort: bbport's OBJECT-MOTION forms (included by htwet_top.c; every function here is called only from a branch on
 * htl_bbport(), so shadPS4 mode and Lantern mode never reach this file).
 *
 * With object motion ON (the default for RTX / RX 7000+ players) bbport 1.9.8.6 draws most geometry through other forms of the same
 * programs (same OpString hash): the pixel form has one more Output (Location 7, the motion vector) and 35 instructions in the block
 * of OpReturn; the vertex form is in PhysicalStorageBuffer64 and carries two GPU addresses of this session as constants.
 *   - bbm_prestep: what the pixel patchers read for a motion form = hbp_ps_motion's N4-only copy (htwet_bbp.c);
 *   - "hash + form" lists: a driver refusal of a motion form does not switch off the plain form of the same hash, and the other
 *     way round (bad_add_f / is_bad_f); the first-time log lines per form (first_seen_f / first_refused_f);
 *   - the vertex modules in PhysicalStorageBuffer64 form (bbm_psb_*): a pipeline with one is session-bound (the engine itself never
 *     reloads such a shader from its cache: vk_pipeline_serialization.cpp "Motion vertex shaders embed session-local buffer device
 *     addresses"), so neither the app's pipeline nor HT's copy of it goes through HT's pipelines.bin or binary-v1 files: a file made
 *     from it could never be hit again and the folder has no clean-up;
 *   - the "[bbp]" counters. */
enum { BBM_FLOOR, BBM_ENEMY, BBM_GRASS, BBM_VSMARK, BBM_GRASSVS, BBM_OTHER, BBM_KINDS };

static uint32_t g_bad_hash_m[MAX_BAD]; /* motion forms whose patched code a driver refused (g_bad_hash keeps the plain forms) */
static int g_nbad_m;
static uint32_t g_seen_hash_m[256], g_ref_hash_m[256];
static int g_nseen_m, g_nref_m;

static void bad_add_f(uint32_t h, int motion)
{
    if (!motion) { bad_add(h); return; }
    AcquireSRWLockExclusive(&g_pm_lock);
    if (!hash_listed(g_bad_hash_m, g_nbad_m, h) && g_nbad_m < MAX_BAD) g_bad_hash_m[g_nbad_m++] = h;
    ReleaseSRWLockExclusive(&g_pm_lock);
}
static int is_bad_f(uint32_t h, int motion)
{
    int r;
    if (!motion) return is_bad(h);
    AcquireSRWLockShared(&g_pm_lock);
    r = hash_listed(g_bad_hash_m, g_nbad_m, h);
    ReleaseSRWLockShared(&g_pm_lock);
    return r;
}
static int first_seen_f(uint32_t h, int motion)
{
    int r = 0;
    if (!motion) return first_seen(h);
    AcquireSRWLockExclusive(&g_pm_lock);
    if (!hash_listed(g_seen_hash_m, g_nseen_m, h) && g_nseen_m < 256) { g_seen_hash_m[g_nseen_m++] = h; r = 1; }
    ReleaseSRWLockExclusive(&g_pm_lock);
    return r;
}
static int first_refused_f(uint32_t h, int motion)
{
    int r = 0;
    if (!motion) return first_refused(h);
    AcquireSRWLockExclusive(&g_pm_lock);
    if (!hash_listed(g_ref_hash_m, g_nref_m, h) && g_nref_m < 256) { g_ref_hash_m[g_nref_m++] = h; r = 1; }
    ReleaseSRWLockExclusive(&g_pm_lock);
    return r;
}

/* the kind of a pixel program by its OpString hash */
static int bbm_ps_kind(uint64_t hash)
{
    if (!hash) return BBM_OTHER;
    if ((uint32_t)hash == HT_GRASS_PS && (hash >> 32) == 0) return BBM_GRASS;
    if (hte_family(hash) >= 0) return BBM_ENEMY;
    if ((hash >> 32) == 0 && htp_floor_index((uint32_t)hash) >= 0) return BBM_FLOOR;
    return BBM_OTHER;
}
static const char* const kBbmKind[BBM_KINDS] = {"floor PS", "enemy PS", "grass PS", "VS 3deaa573", "grass VS", "other PS"};

/* in front of the pixel patchers (every module bbport creates): 0 = the plain form (or not a pixel module): nothing made;
 * 1 = the motion form: *out / *out_words = the N4-only copy the patchers read (hbp_free); 2 = an Output at Location 7 in a shape
 * that is not the engine's motion form: the caller leaves the module untouched (logged once per hash for HT's own programs). */
static int bbm_prestep(const uint32_t* code, size_t words, uint32_t** out, size_t* out_words)
{
    char why[260];
    SpvMarker mk;
    uint64_t hash = 0;
    int kind;
    const int rc = hbp_ps_motion(code, words, out, out_words, why, sizeof why);
    if (rc == HBP_NOTHING) return 0;
    /* BBPort: a refusal BEFORE the form was known (the header or the declarations could not be read: SPIR-V version above 1.6, bound
     * above 0x3fffff, a broken stream, more than 8 ids at Location 7) is not "a pixel module with an Output at Location 7": such a
     * module is handed on as it is, like a plain form (the behaviour without the pre-step) - the patchers and the vertex mark say their own refusal */
    if (rc == HBP_REFUSED && !hbp_ps_loc7(code, words)) return 0;
    if (spv_marker(code, words * 4u, &mk) == SPV_MARKER) hash = mk.hash;
    kind = bbm_ps_kind(hash);
    if (rc == HBP_DONE) {
        if (kind != BBM_OTHER && (first_seen_f((uint32_t)hash ^ 0x5bd1e995u, 1) || g_cfg.log_level >= 2))
            htlog_printf("[bbp] %s %08x object-motion form: pre-step DONE - %s", kBbmKind[kind], (uint32_t)hash, why);
        return 1;
    }
    InterlockedIncrement(&g_n_bbm[kind][0]);
    InterlockedIncrement(&g_n_bbm[kind][2]);
    if (kind != BBM_OTHER && (first_refused_f((uint32_t)hash ^ 0x5bd1e995u, 1) || g_cfg.log_level >= 2))
        htlog_printf("[bbp] %s %08x has an Output at Location 7 but is not the known object-motion form: REFUSED (the module stays the game's) - %s",
                     kBbmKind[kind], (uint32_t)hash, why);
    return 2;
}

/* after a motion-form pixel module was made (bbm_prestep gave 1): seen + patched (the module carries patched code) or refused */
static void bbm_count_ps(VkDevice device, const VkShaderModuleCreateInfo* ci, VkResult r, const VkShaderModule* mod)
{
    SpvMarker mk;
    const int kind = spv_marker(ci->pCode, ci->codeSize, &mk) == SPV_MARKER ? bbm_ps_kind(mk.hash) : BBM_OTHER;
    InterlockedIncrement(&g_n_bbm[kind][0]);
    if (kind == BBM_OTHER) return;
    InterlockedIncrement(&g_n_bbm[kind][r == VK_SUCCESS && mod && *mod && pm_is(device, *mod) ? 1 : 2]);
}

/* the vertex mark's result for one VS 3deaa573 module (motion form only: counted and its first result logged) */
static void bbm_vs_note(const uint32_t* code, size_t words, int marked, const char* why)
{
    if (!hbp_vs_psb(code, words)) return;
    InterlockedIncrement(&g_n_bbm[BBM_VSMARK][0]);
    if (InterlockedIncrement(&g_n_bbm[BBM_VSMARK][marked ? 1 : 2]) == 1 || g_cfg.log_level >= 2)
        htlog_printf("[bbp] VS %08x object-motion form (PhysicalStorageBuffer64): %s - %s", HTV_MARK_HASH,
                     marked ? "dry mark added to HT's kept copy" : "NOT marked (its draws are never dry-marked while object motion is on)", why ? why : "");
}

/* the grass VS's B2 result in bbport mode: the reason is logged (first time per hash and form), motion forms are counted */
static void bbm_grass_note(uint64_t hash, const uint32_t* code, size_t words, int ok, const char* why)
{
    const int motion = hbp_vs_psb(code, words);
    if (motion) {
        InterlockedIncrement(&g_n_bbm[BBM_GRASSVS][0]);
        InterlockedIncrement(&g_n_bbm[BBM_GRASSVS][ok ? 1 : 2]);
    }
    if (ok && motion && (first_seen_f((uint32_t)hash ^ 0x9e3779b9u, 1) || g_cfg.log_level >= 2)) /* BBPort */
        htlog_printf("[bbp] grass VS %08x object-motion form (PhysicalStorageBuffer64): B2 outputs added (Locations 28 / 29, written behind the last "
                     "Position store of the world / eye block; the motion code, Outputs 30 / 31 and the jitter stay word for word) - %s",
                     (uint32_t)hash, why && why[0] ? why : "-");
    if (!ok && (first_refused_f((uint32_t)hash ^ 0x9e3779b9u, motion) || g_cfg.log_level >= 2))
        htlog_printf("[bbp] grass VS %08x%s: no B2 outputs (%s): its grass stays the game's (the grass PS of such a pipeline is never replaced)",
                     (uint32_t)hash, motion ? " object-motion form (PhysicalStorageBuffer64)" : "", why && why[0] ? why : "-");
}

/* ---- the vertex modules in PhysicalStorageBuffer64 form, by (device, handle) ---- */
typedef struct BbmPsb { VkDevice d; VkShaderModule m; } BbmPsb;
static SRWLOCK g_psb_lock = SRWLOCK_INIT;
static BbmPsb* g_psb;
static size_t g_npsb, g_cpsb;

static void bbm_psb_add(VkDevice d, VkShaderModule m)
{
    size_t i;
    AcquireSRWLockExclusive(&g_psb_lock);
    for (i = 0; i < g_npsb; i++)
        if (g_psb[i].d == d && g_psb[i].m == m) break;
    if (i == g_npsb) {
        if (g_npsb == g_cpsb) {
            const size_t next = g_cpsb ? 2u * g_cpsb : 256u;
            BbmPsb* v = (BbmPsb*)(g_psb ? HeapReAlloc(GetProcessHeap(), 0, g_psb, next * sizeof *v) : HeapAlloc(GetProcessHeap(), 0, next * sizeof *v));
            if (v) { g_psb = v; g_cpsb = next; }
        }
        if (g_npsb < g_cpsb) { g_psb[g_npsb].d = d; g_psb[g_npsb].m = m; g_npsb++; InterlockedIncrement(&g_n_bbm_psb); }
        else InterlockedIncrement(&g_n_bbm_psb_lost);
    }
    ReleaseSRWLockExclusive(&g_psb_lock);
}
static void bbm_psb_forget(VkDevice d, VkShaderModule m) /* m = VK_NULL_HANDLE: every module of the device */
{
    size_t i;
    AcquireSRWLockExclusive(&g_psb_lock);
    for (i = g_npsb; i > 0; i--) {
        if (g_psb[i - 1].d != d || (m && g_psb[i - 1].m != m)) continue;
        g_psb[i - 1] = g_psb[--g_npsb];
        if (m) break;
    }
    ReleaseSRWLockExclusive(&g_psb_lock);
}
/* 1 = a vertex stage of ci is one of those modules */
static int bbm_psb_stage(VkDevice d, const VkGraphicsPipelineCreateInfo* ci)
{
    uint32_t k;
    size_t i;
    int r = 0;
    if (!ci || !ci->pStages || ci->stageCount > 8) return 0;
    AcquireSRWLockShared(&g_psb_lock);
    for (k = 0; k < ci->stageCount && !r; k++) {
        if (ci->pStages[k].stage != VK_SHADER_STAGE_VERTEX_BIT) continue;
        for (i = 0; i < g_npsb; i++)
            if (g_psb[i].d == d && g_psb[i].m == ci->pStages[k].module) { r = 1; break; }
    }
    ReleaseSRWLockShared(&g_psb_lock);
    return r;
}
static int bbm_psb_any(VkDevice d, uint32_t count, const VkGraphicsPipelineCreateInfo* cis)
{
    uint32_t i;
    for (i = 0; cis && i < count; i++)
        if (bbm_psb_stage(d, &cis[i])) return 1;
    return 0;
}
/* a copy of a pipeline with such a vertex shader was kept out of HT's disk caches */
static void bbm_nodisk_note(uint32_t hash)
{
    if (InterlockedIncrement(&g_n_bbm_nodisk) == 1)
        htlog_printf("[bbp] disk cache: the copy of %08x has an object-motion vertex shader (PhysicalStorageBuffer64, GPU addresses of this session inside): "
                     "it is made by the background threads without pipelines.bin and without a binary-v1 file, this session and every "
                     "session (such copies are counted in the [bbp] 1s line)", hash);
}

static void bbm_text(char* o, int n)
{
    int nb, nbm;
    AcquireSRWLockShared(&g_pm_lock);
    nb = g_nbad;
    nbm = g_nbad_m;
    ReleaseSRWLockShared(&g_pm_lock);
    _snprintf_s(o, (size_t)n, _TRUNCATE, "object-motion forms, modules seen / patched / refused: floor PS %ld / %ld / %ld, enemy PS %ld / %ld / %ld, grass PS %ld / %ld / %ld, "
                "VS 3deaa573 dry mark %ld / %ld / %ld, grass VS %ld / %ld / %ld | other pixel modules with a motion output %ld | motion vertex modules %ld%s | "
                "copies kept out of htwet_cache (motion vertex shader) %ld | driver-refused kinds: plain %d, motion %d",
                g_n_bbm[BBM_FLOOR][0], g_n_bbm[BBM_FLOOR][1], g_n_bbm[BBM_FLOOR][2], g_n_bbm[BBM_ENEMY][0], g_n_bbm[BBM_ENEMY][1], g_n_bbm[BBM_ENEMY][2],
                g_n_bbm[BBM_GRASS][0], g_n_bbm[BBM_GRASS][1], g_n_bbm[BBM_GRASS][2], g_n_bbm[BBM_VSMARK][0], g_n_bbm[BBM_VSMARK][1], g_n_bbm[BBM_VSMARK][2],
                g_n_bbm[BBM_GRASSVS][0], g_n_bbm[BBM_GRASSVS][1], g_n_bbm[BBM_GRASSVS][2], g_n_bbm[BBM_OTHER][0], g_n_bbm_psb,
                g_n_bbm_psb_lost ? " (table full for some)" : "", g_n_bbm_nodisk, nb, nbm);
}
/* the 1 s line (only when it changed; nothing while no motion form was seen and nothing was refused) */
static void bbm_second(double now)
{
    static char last[900];
    char t[900];
    if (!g_n_bbm_psb && !g_n_bbm[BBM_FLOOR][0] && !g_n_bbm[BBM_ENEMY][0] && !g_n_bbm[BBM_GRASS][0] && !g_n_bbm[BBM_OTHER][0] && !g_nbad && !g_nbad_m) return;
    bbm_text(t, (int)sizeof t);
    if (strcmp(t, last) != 0) {
        htlog_printf("[bbp] 1s t=%.0f %s", now, t);
        strncpy_s(last, sizeof last, t, _TRUNCATE);
    }
}
static void bbm_summary(const char* why)
{
    char t[900];
    bbm_text(t, (int)sizeof t);
    htlog_printf("[bbp] summary (%s): %s", why, t);
}

#ifdef HTWET_H1_DEBUG
/* the debug magenta variant is made from the kept ORIGINAL code: in bbport mode a motion form gets the same N4-only copy first;
 * with htl_bbport() == 0 this is hte_patch_ex itself */
static int bbm_hte_patch(const uint32_t* code, size_t words, uint64_t addr, int variant, uint32_t** out, size_t* out_words, HtEPatchInfo* inf,
                         char* why, size_t wn)
{
    uint32_t* bm = NULL;
    size_t bw = 0;
    int rc;
    if (!htl_bbport() || hbp_ps_motion(code, words, &bm, &bw, NULL, 0) != HBP_DONE) return hte_patch_ex(code, words, addr, variant, out, out_words, inf, why, wn);
    rc = hte_patch_ex(bm, bw, addr, variant, out, out_words, inf, why, wn);
    hbp_free(bm);
    return rc;
}
#endif
