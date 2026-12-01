/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_notice.c - w006 on-screen notice, see htwet_notice.h. C only, no exceptions, static tables. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_notice.h"
#include "htwet_log.h"
#include "htwet_toast.h" /* r2h2 B: the key toasts */
#include "htwet_lantern.h" /* r4c: htl_mode() for the notice's key (F1 shadPS4 / F3 Lantern) */

#define NT_MAXW 900
#define NT_MAXH 96
#define NT_MAXIMG 8
#define NT_SC 8
#define NT_Q 16
#include "ht_notice_delay.h"

typedef struct NtFns {
    PFN_vkCreateCommandPool ccp;
    PFN_vkDestroyCommandPool dcp;
    PFN_vkAllocateCommandBuffers acb;
    PFN_vkBeginCommandBuffer bcb;
    PFN_vkEndCommandBuffer ecb;
    PFN_vkCmdPipelineBarrier bar;
    PFN_vkCmdCopyBufferToImage cpy;
    PFN_vkQueueSubmit sub;
    PFN_vkCreateFence cf;
    PFN_vkDestroyFence df;
    PFN_vkGetFenceStatus gfs;
    PFN_vkWaitForFences wff;
    PFN_vkResetFences rf;
    PFN_vkCreateSemaphore cs;
    PFN_vkDestroySemaphore ds;
    PFN_vkCreateBuffer cb;
    PFN_vkDestroyBuffer db;
    PFN_vkGetBufferMemoryRequirements gbmr;
    PFN_vkAllocateMemory am;
    PFN_vkFreeMemory fm;
    PFN_vkBindBufferMemory bbm;
    PFN_vkMapMemory mm;
    PFN_vkUnmapMemory um;
} NtFns;

typedef struct NtSc {
    int used;          /* 1 live */
    VkDevice dev;
    VkSwapchainKHR sc;
    VkFormat fmt;
    VkColorSpaceKHR cs;
    VkExtent2D ext;
    int usage_ok, fmt_ok;
    uint32_t nimg;
    VkImage img[NT_MAXIMG];
    /* our objects (made at the first present that shows the notice) */
    int ready, broken;
    uint32_t family;
    VkCommandPool pool;
    VkCommandBuffer cmd[NT_MAXIMG];
    VkFence fence[NT_MAXIMG];
    VkSemaphore sem[NT_MAXIMG];
    VkBuffer buf;
    VkDeviceMemory mem;
    unsigned char* map;
    size_t slot_bytes;
    uint32_t slot_seq[NT_MAXIMG];
    uint32_t slot_w[NT_MAXIMG], slot_h[NT_MAXIMG];
} NtSc;

static int g_on, g_lang;          /* lang resolved: 1 en, 2 ja */
static HtNtDev g_d;
static NtFns F;
static int g_fns_ok;
static NtSc g_sc[NT_SC];
static SRWLOCK g_lk = SRWLOCK_INIT;   /* the swapchain table */
static struct { VkQueue q; uint32_t family; VkDevice dev; } g_q[NT_Q];
static int g_nq;
/* the text mask (worker writes, present reads) */
static SRWLOCK g_mk = SRWLOCK_INIT;
static unsigned char g_mask[NT_MAXW * NT_MAXH];
static uint32_t g_mw, g_mh, g_mseq;
static volatile LONG g_vis;
static volatile LONG g_dead;          /* a failed submit / device lost: off for the run */
static int g_last_n = -1, g_last_px = -1;
static double g_pending_since = -1.0, g_last_render = -1.0e9;
/* port_nvidia_fix F6: the one-time "wet shaders do not match this GPU's shader form" notice (about 10 s, once per run) */
#define NT_MM_SECONDS 10.0
static double g_mm_until = -1.0;
static volatile LONG g_mm_done;
/* r2h2 B: the key toast (htwet_toast.c) is drawn here too while the route is the present-time notice: it replaces the line for 4.0 s
 * (bbhost: one line), the prep line waits until it ends; the F6 line resumes after it while its 10 s last */
static wchar_t g_ktw[96];
static volatile LONG g_seen_present; /* a present came through nt_present (the hook is in the app's chain) */

static uint32_t g_height = 1080;      /* the newest swapchain's height */
static HtNtCounts g_c;
static SRWLOCK g_ck = SRWLOCK_INIT;
static char g_why[200];

void nt_cfg(int on, int lang)
{
    g_on = on ? 1 : 0;
    if (lang == 1 || lang == 2) g_lang = lang;
    else g_lang = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_JAPANESE ? 2 : 1;
}
int nt_on(void) { return g_on; }

void nt_device(const HtNtDev* d)
{
    if (!g_on || !d || !d->gdpa || g_d.dev) return;
    g_d = *d;
    F.ccp = (PFN_vkCreateCommandPool)d->gdpa(d->dev, "vkCreateCommandPool");
    F.dcp = (PFN_vkDestroyCommandPool)d->gdpa(d->dev, "vkDestroyCommandPool");
    F.acb = (PFN_vkAllocateCommandBuffers)d->gdpa(d->dev, "vkAllocateCommandBuffers");
    F.bcb = (PFN_vkBeginCommandBuffer)d->gdpa(d->dev, "vkBeginCommandBuffer");
    F.ecb = (PFN_vkEndCommandBuffer)d->gdpa(d->dev, "vkEndCommandBuffer");
    F.bar = (PFN_vkCmdPipelineBarrier)d->gdpa(d->dev, "vkCmdPipelineBarrier");
    F.cpy = (PFN_vkCmdCopyBufferToImage)d->gdpa(d->dev, "vkCmdCopyBufferToImage");
    F.sub = (PFN_vkQueueSubmit)d->gdpa(d->dev, "vkQueueSubmit");
    F.cf = (PFN_vkCreateFence)d->gdpa(d->dev, "vkCreateFence");
    F.df = (PFN_vkDestroyFence)d->gdpa(d->dev, "vkDestroyFence");
    F.gfs = (PFN_vkGetFenceStatus)d->gdpa(d->dev, "vkGetFenceStatus");
    F.wff = (PFN_vkWaitForFences)d->gdpa(d->dev, "vkWaitForFences");
    F.rf = (PFN_vkResetFences)d->gdpa(d->dev, "vkResetFences");
    F.cs = (PFN_vkCreateSemaphore)d->gdpa(d->dev, "vkCreateSemaphore");
    F.ds = (PFN_vkDestroySemaphore)d->gdpa(d->dev, "vkDestroySemaphore");
    F.cb = (PFN_vkCreateBuffer)d->gdpa(d->dev, "vkCreateBuffer");
    F.db = (PFN_vkDestroyBuffer)d->gdpa(d->dev, "vkDestroyBuffer");
    F.gbmr = (PFN_vkGetBufferMemoryRequirements)d->gdpa(d->dev, "vkGetBufferMemoryRequirements");
    F.am = (PFN_vkAllocateMemory)d->gdpa(d->dev, "vkAllocateMemory");
    F.fm = (PFN_vkFreeMemory)d->gdpa(d->dev, "vkFreeMemory");
    F.bbm = (PFN_vkBindBufferMemory)d->gdpa(d->dev, "vkBindBufferMemory");
    F.mm = (PFN_vkMapMemory)d->gdpa(d->dev, "vkMapMemory");
    F.um = (PFN_vkUnmapMemory)d->gdpa(d->dev, "vkUnmapMemory");
    g_fns_ok = F.ccp && F.dcp && F.acb && F.bcb && F.ecb && F.bar && F.cpy && F.sub && F.cf && F.df && F.gfs && F.wff && F.rf && F.cs && F.ds && F.cb &&
               F.db && F.gbmr && F.am && F.fm && F.bbm && F.mm && F.um && d->gpmp;
    htlog_printf("[notice] on (%s), device functions %s; drawn at present (bottom-left) after wet shaders have been pending continuously for more than %.1f s",
                 g_lang == 2 ? "ja" : "en", g_fns_ok ? "ok" : "MISSING (no notice)", NT_DELAY);
}

void nt_queue(VkDevice dev, VkQueue q, uint32_t family)
{
    int i;
    if (!g_on || !q) return;
    AcquireSRWLockExclusive(&g_lk);
    for (i = 0; i < g_nq; i++)
        if (g_q[i].q == q) break;
    if (i == g_nq && g_nq < NT_Q) g_nq++;
    if (i < NT_Q) { g_q[i].q = q; g_q[i].family = family; g_q[i].dev = dev; }
    ReleaseSRWLockExclusive(&g_lk);
}

static int fmt_kind(VkFormat f)
{
    switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM: case VK_FORMAT_B8G8R8A8_SRGB: return 1;
    case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: return 2;
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return 3;
    case VK_FORMAT_A2R10G10B10_UNORM_PACK32: return 4;
    default: return 0;
    }
}

int nt_swapchain_ci(VkDevice dev, const VkSwapchainCreateInfoKHR* ci, VkSwapchainCreateInfoKHR* ci2)
{
    VkSurfaceCapabilitiesKHR caps;
    if (!g_on || !ci || (ci->imageUsage & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return 0;
    if (!g_d.gsc || dev != g_d.dev) return 0;
    memset(&caps, 0, sizeof caps);
    if (g_d.gsc(g_d.phys, ci->surface, &caps) != VK_SUCCESS || !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) return 0;
    *ci2 = *ci;
    ci2->imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    htlog_printf("[notice] vkCreateSwapchainKHR: TRANSFER_DST added to the image usage (the surface allows it; the app's images are unchanged otherwise)");
    return 1;
}

static void free_objs(NtSc* s)
{
    uint32_t i;
    if (!s->ready) return;
    if (F.wff) {
        for (i = 0; i < s->nimg; i++)
            if (s->fence[i]) F.wff(s->dev, 1, &s->fence[i], VK_TRUE, 1000000000ull);
    }
    for (i = 0; i < NT_MAXIMG; i++) {
        if (s->fence[i]) F.df(s->dev, s->fence[i], NULL);
        if (s->sem[i]) F.ds(s->dev, s->sem[i], NULL);
        s->fence[i] = VK_NULL_HANDLE;
        s->sem[i] = VK_NULL_HANDLE;
        s->cmd[i] = VK_NULL_HANDLE;
    }
    if (s->pool) F.dcp(s->dev, s->pool, NULL);
    if (s->map) F.um(s->dev, s->mem);
    if (s->buf) F.db(s->dev, s->buf, NULL);
    if (s->mem) F.fm(s->dev, s->mem, NULL);
    s->pool = VK_NULL_HANDLE;
    s->buf = VK_NULL_HANDLE;
    s->mem = VK_NULL_HANDLE;
    s->map = NULL;
    s->ready = 0;
}

void nt_swapchain_created(VkDevice dev, const VkSwapchainCreateInfoKHR* ci, VkSwapchainKHR sc)
{
    int i;
    NtSc* s = NULL;
    if (!g_on || !sc || !ci) return;
    AcquireSRWLockExclusive(&g_lk);
    for (i = 0; i < NT_SC && !s; i++)
        if (!g_sc[i].used) s = &g_sc[i];
    if (s) {
        memset(s, 0, sizeof *s);
        s->used = 1;
        s->dev = dev;
        s->sc = sc;
        s->fmt = ci->imageFormat;
        s->cs = ci->imageColorSpace;
        s->ext = ci->imageExtent;
        s->usage_ok = (ci->imageUsage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0;
        s->fmt_ok = fmt_kind(ci->imageFormat) != 0 && ci->imageArrayLayers >= 1;
        if (ci->imageExtent.height) g_height = ci->imageExtent.height;
    }
    ReleaseSRWLockExclusive(&g_lk);
    AcquireSRWLockExclusive(&g_ck);
    g_c.recreated++;
    ReleaseSRWLockExclusive(&g_ck);
    htlog_printf("[notice] swapchain %ux%u format %d colour space %d usage 0x%x: notice %s", ci->imageExtent.width, ci->imageExtent.height,
                 (int)ci->imageFormat, (int)ci->imageColorSpace, ci->imageUsage,
                 !s ? "not tracked (table full)" : !s->usage_ok ? "OFF (no TRANSFER_DST usage)" : !s->fmt_ok ? "OFF (format not handled)" : "possible");
}

void nt_swapchain_images(VkDevice dev, VkSwapchainKHR sc, uint32_t n, const VkImage* imgs)
{
    int i;
    uint32_t k;
    if (!g_on || !imgs) return;
    AcquireSRWLockExclusive(&g_lk);
    for (i = 0; i < NT_SC; i++) {
        NtSc* s = &g_sc[i];
        if (!s->used || s->sc != sc || s->dev != dev) continue;
        s->nimg = n > NT_MAXIMG ? 0 : n;
        for (k = 0; k < s->nimg; k++) s->img[k] = imgs[k];
    }
    ReleaseSRWLockExclusive(&g_lk);
}

void nt_swapchain_destroy(VkDevice dev, VkSwapchainKHR sc)
{
    int i;
    NtSc tmp;
    int found = 0;
    if (!g_on || !sc) return;
    AcquireSRWLockExclusive(&g_lk);
    for (i = 0; i < NT_SC; i++) {
        NtSc* s = &g_sc[i];
        if (!s->used || s->sc != sc || s->dev != dev) continue;
        tmp = *s;
        s->used = 0;
        found = 1;
        break;
    }
    ReleaseSRWLockExclusive(&g_lk);
    if (found) free_objs(&tmp); /* outside the lock: Vulkan calls (the app does not present on a swapchain it destroys) */
}

void nt_device_destroy(VkDevice dev)
{
    int i;
    if (!g_on) return;
    for (i = 0; i < NT_SC; i++) {
        NtSc tmp;
        int found = 0;
        AcquireSRWLockExclusive(&g_lk);
        if (g_sc[i].used && g_sc[i].dev == dev) { tmp = g_sc[i]; g_sc[i].used = 0; found = 1; }
        ReleaseSRWLockExclusive(&g_lk);
        if (found) free_objs(&tmp);
    }
    if (g_d.dev == dev) { memset(&g_d, 0, sizeof g_d); g_fns_ok = 0; }
}

/* our objects for s (present thread; the app presents on one thread per swapchain) */
static int make_objs(NtSc* s, VkQueue q)
{
    VkCommandPoolCreateInfo pci;
    VkCommandBufferAllocateInfo cai;
    VkFenceCreateInfo fci;
    VkSemaphoreCreateInfo sci;
    VkBufferCreateInfo bi;
    VkMemoryRequirements mr;
    VkPhysicalDeviceMemoryProperties mp;
    VkMemoryAllocateInfo ai;
    uint32_t i, type = 0xffffffffu, fam = 0xffffffffu;
    int k;
    const char* why = NULL;
    memset(&mr, 0, sizeof mr);
    AcquireSRWLockShared(&g_lk);
    for (k = 0; k < g_nq; k++)
        if (g_q[k].q == q) fam = g_q[k].family;
    ReleaseSRWLockShared(&g_lk);
    if (fam == 0xffffffffu) why = "the present queue was not seen in vkGetDeviceQueue";
    if (!why && g_d.gqfp) {
        VkQueueFamilyProperties qp[16];
        uint32_t nq = 16;
        g_d.gqfp(g_d.phys, &nq, qp);
        if (fam >= nq || !(qp[fam].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT))) why = "the present queue cannot copy";
    }
    if (!why && (s->nimg == 0 || s->nimg > NT_MAXIMG)) why = "no swapchain images seen";
    s->family = fam;
    if (!why) {
        memset(&pci, 0, sizeof pci);
        pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT | VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pci.queueFamilyIndex = fam;
        if (F.ccp(s->dev, &pci, NULL, &s->pool) != VK_SUCCESS) { s->pool = VK_NULL_HANDLE; why = "vkCreateCommandPool failed"; }
    }
    if (!why) {
        memset(&cai, 0, sizeof cai);
        cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cai.commandPool = s->pool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = s->nimg;
        if (F.acb(s->dev, &cai, s->cmd) != VK_SUCCESS) why = "vkAllocateCommandBuffers failed";
    }
    for (i = 0; !why && i < s->nimg; i++) {
        memset(&fci, 0, sizeof fci);
        fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        memset(&sci, 0, sizeof sci);
        sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (F.cf(s->dev, &fci, NULL, &s->fence[i]) != VK_SUCCESS) { s->fence[i] = VK_NULL_HANDLE; why = "vkCreateFence failed"; }
        else if (F.cs(s->dev, &sci, NULL, &s->sem[i]) != VK_SUCCESS) { s->sem[i] = VK_NULL_HANDLE; why = "vkCreateSemaphore failed"; }
    }
    if (!why) {
        s->slot_bytes = ((size_t)NT_MAXW * NT_MAXH * 4u + 255u) & ~(size_t)255u;
        memset(&bi, 0, sizeof bi);
        bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bi.size = s->slot_bytes * s->nimg;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (F.cb(s->dev, &bi, NULL, &s->buf) != VK_SUCCESS) { s->buf = VK_NULL_HANDLE; why = "vkCreateBuffer failed"; }
    }
    if (!why) {
        F.gbmr(s->dev, s->buf, &mr);
        g_d.gpmp(g_d.phys, &mp);
        for (i = 0; i < mp.memoryTypeCount && i < 32; i++)
            if ((mr.memoryTypeBits & (1u << i)) &&
                (mp.memoryTypes[i].propertyFlags & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) ==
                    (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) { type = i; break; }
        if (type == 0xffffffffu) why = "no host visible memory";
    }
    if (!why) {
        memset(&ai, 0, sizeof ai);
        ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = type;
        if (F.am(s->dev, &ai, NULL, &s->mem) != VK_SUCCESS) { s->mem = VK_NULL_HANDLE; why = "vkAllocateMemory failed"; }
        else if (F.bbm(s->dev, s->buf, s->mem, 0) != VK_SUCCESS) why = "vkBindBufferMemory failed";
        else if (F.mm(s->dev, s->mem, 0, VK_WHOLE_SIZE, 0, (void**)&s->map) != VK_SUCCESS || !s->map) { s->map = NULL; why = "vkMapMemory failed"; }
    }
    s->ready = 1; /* free_objs frees whatever was made */
    if (why) {
        free_objs(s);
        s->broken = 1;
        strncpy_s(g_why, sizeof g_why, why, _TRUNCATE);
        htlog_printf("[notice] OFF for this swapchain: %s", why);
        return 0;
    }
    for (i = 0; i < NT_MAXIMG; i++) s->slot_seq[i] = 0xffffffffu;
    htlog_printf("[notice] objects made: %u images, queue family %u, %u KB staging", s->nimg, fam, (unsigned)(s->slot_bytes * s->nimg / 1024u));
    return 1;
}

/* the mask -> the swapchain's pixels (a dark box, light text) */
static void fill_slot(const NtSc* s, unsigned char* dst, uint32_t w, uint32_t h, const unsigned char* m)
{
    const int k = fmt_kind(s->fmt);
    const int pq = s->cs == VK_COLOR_SPACE_HDR10_ST2084_EXT;
    uint32_t i, n = w * h;
    uint32_t* d32 = (uint32_t*)dst;
    /* 8-bit: bg 22,22,26  fg 236,236,236; 10-bit: the same in sRGB, PQ: bg 0.10 fg 0.56 */
    const float bg8[3] = {22.0f, 22.0f, 26.0f}, fg8[3] = {236.0f, 236.0f, 236.0f};
    for (i = 0; i < n; i++) {
        const float a = (float)m[i] * (1.0f / 255.0f);
        float c[3];
        int j;
        for (j = 0; j < 3; j++) c[j] = bg8[j] + (fg8[j] - bg8[j]) * a;
        if (k == 1) d32[i] = (uint32_t)(c[2] + 0.5f) | ((uint32_t)(c[1] + 0.5f) << 8) | ((uint32_t)(c[0] + 0.5f) << 16) | 0xff000000u;
        else if (k == 2) d32[i] = (uint32_t)(c[0] + 0.5f) | ((uint32_t)(c[1] + 0.5f) << 8) | ((uint32_t)(c[2] + 0.5f) << 16) | 0xff000000u;
        else {
            uint32_t v[3];
            for (j = 0; j < 3; j++) {
                float x = pq ? (0.10f + (0.56f - 0.10f) * a) : c[j] / 255.0f;
                v[j] = (uint32_t)(x * 1023.0f + 0.5f);
                if (v[j] > 1023u) v[j] = 1023u;
            }
            if (k == 3) d32[i] = v[0] | (v[1] << 10) | (v[2] << 20) | 0xc0000000u; /* A2B10G10R10: R low */
            else d32[i] = v[2] | (v[1] << 10) | (v[0] << 20) | 0xc0000000u;        /* A2R10G10B10: B low */
        }
    }
}

VkResult nt_present(VkQueue q, const VkPresentInfoKHR* pi, PFN_vkQueuePresentKHR real)
{
    NtSc* s = NULL;
    int i;
    uint32_t idx, w, h, x0, y0;
    LARGE_INTEGER q0, q1, qf;
    VkPresentInfoKHR p2;
    VkSubmitInfo si;
    VkPipelineStageFlags stages[16];
    VkImageMemoryBarrier b;
    VkBufferImageCopy rg;
    VkCommandBufferBeginInfo bi;
    VkResult r;
    if (!g_seen_present) InterlockedExchange(&g_seen_present, 1); /* r2h2 B: the route needs to know the hook runs */
    if (!g_vis || g_dead || !g_fns_ok || !pi || pi->swapchainCount != 1 || !pi->pImageIndices || pi->waitSemaphoreCount > 16) {
        if (g_vis) InterlockedIncrement((volatile LONG*)&g_c.frames_pass);
        return real(q, pi);
    }
    QueryPerformanceCounter(&q0);
    AcquireSRWLockShared(&g_lk);
    for (i = 0; i < NT_SC; i++)
        if (g_sc[i].used && g_sc[i].sc == pi->pSwapchains[0]) { s = &g_sc[i]; break; }
    ReleaseSRWLockShared(&g_lk);
    if (!s || !s->usage_ok || !s->fmt_ok || s->broken || s->dev != g_d.dev) { InterlockedIncrement((volatile LONG*)&g_c.frames_pass); return real(q, pi); }
    if (!s->ready && !make_objs(s, q)) return real(q, pi);
    idx = pi->pImageIndices[0];
    if (idx >= s->nimg) return real(q, pi);
    if (F.gfs(s->dev, s->fence[idx]) != VK_SUCCESS) { InterlockedIncrement((volatile LONG*)&g_c.frames_skipped_busy); return real(q, pi); }
    AcquireSRWLockShared(&g_mk);
    w = g_mw;
    h = g_mh;
    if (w && h && w <= s->ext.width && h + 8 <= s->ext.height) {
        if (s->slot_seq[idx] != g_mseq || s->slot_w[idx] != w || s->slot_h[idx] != h) {
            fill_slot(s, s->map + s->slot_bytes * idx, w, h, g_mask);
            s->slot_seq[idx] = g_mseq;
            s->slot_w[idx] = w;
            s->slot_h[idx] = h;
        }
    } else {
        w = h = 0;
    }
    ReleaseSRWLockShared(&g_mk);
    if (!w) { InterlockedIncrement((volatile LONG*)&g_c.frames_pass); return real(q, pi); }
    {   /* bottom-left, a margin of 1.8 % of the height */
        uint32_t mg = s->ext.height * 18u / 1000u;
        if (mg < 8) mg = 8;
        x0 = mg;
        y0 = s->ext.height > h + mg ? s->ext.height - h - mg : 0;
        if (x0 + w > s->ext.width) x0 = 0;
    }
    F.rf(s->dev, 1, &s->fence[idx]);
    memset(&bi, 0, sizeof bi);
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    r = F.bcb(s->cmd[idx], &bi);
    if (r == VK_SUCCESS) {
        memset(&b, 0, sizeof b);
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask = 0;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = s->img[idx];
        b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        b.subresourceRange.levelCount = 1;
        b.subresourceRange.layerCount = 1;
        F.bar(s->cmd[idx], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        memset(&rg, 0, sizeof rg);
        rg.bufferOffset = s->slot_bytes * idx;
        rg.bufferRowLength = w;
        rg.bufferImageHeight = h;
        rg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        rg.imageSubresource.layerCount = 1;
        rg.imageOffset.x = (int32_t)x0;
        rg.imageOffset.y = (int32_t)y0;
        rg.imageExtent.width = w;
        rg.imageExtent.height = h;
        rg.imageExtent.depth = 1;
        F.cpy(s->cmd[idx], s->buf, s->img[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = 0;
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        F.bar(s->cmd[idx], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        r = F.ecb(s->cmd[idx]);
    }
    if (r == VK_SUCCESS) {
        uint32_t k;
        for (k = 0; k < pi->waitSemaphoreCount; k++) stages[k] = VK_PIPELINE_STAGE_TRANSFER_BIT;
        memset(&si, 0, sizeof si);
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.waitSemaphoreCount = pi->waitSemaphoreCount;
        si.pWaitSemaphores = pi->pWaitSemaphores;
        si.pWaitDstStageMask = stages;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &s->cmd[idx];
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &s->sem[idx];
        r = F.sub(q, 1, &si, s->fence[idx]);
    }
    if (r != VK_SUCCESS) {
        /* nothing was submitted: the app's semaphores are still to be waited on by its own present */
        if (InterlockedExchange(&g_dead, 1) == 0) {
            InterlockedIncrement((volatile LONG*)&g_c.broken);
            htlog_printf("[notice] OFF for the run: recording / vkQueueSubmit returned %d", (int)r);
        }
        return real(q, pi);
    }
    p2 = *pi;
    p2.waitSemaphoreCount = 1;
    p2.pWaitSemaphores = &s->sem[idx];
    QueryPerformanceCounter(&q1);
    r = real(q, &p2);
    QueryPerformanceFrequency(&qf);
    {
        const double ms = (double)(q1.QuadPart - q0.QuadPart) * 1000.0 / (double)qf.QuadPart; /* our part only (the real present not counted) */
        AcquireSRWLockExclusive(&g_ck);
        g_c.frames_drawn++;
        g_c.ms_sum += ms;
        if (ms > g_c.ms_max) g_c.ms_max = ms;
        ReleaseSRWLockExclusive(&g_ck);
    }
    if (r == VK_ERROR_DEVICE_LOST && InterlockedExchange(&g_dead, 1) == 0) htlog_printf("[notice] OFF for the run: VK_ERROR_DEVICE_LOST at present");
    return r;
}

/* ---- the text (worker thread, GDI looked up, never loaded) ---- */
typedef HDC(WINAPI* PFN_CCDC)(HDC);
typedef HBITMAP(WINAPI* PFN_CDIB)(HDC, const BITMAPINFO*, UINT, void**, HANDLE, DWORD);
typedef HGDIOBJ(WINAPI* PFN_SO)(HDC, HGDIOBJ);
typedef BOOL(WINAPI* PFN_DO)(HGDIOBJ);
typedef BOOL(WINAPI* PFN_DDC)(HDC);
typedef HFONT(WINAPI* PFN_CF)(int, int, int, int, int, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR);
typedef int(WINAPI* PFN_SBM)(HDC, int);
typedef COLORREF(WINAPI* PFN_STC)(HDC, COLORREF);
typedef BOOL(WINAPI* PFN_GTE)(HDC, LPCWSTR, int, LPSIZE);
typedef BOOL(WINAPI* PFN_TO)(HDC, int, int, LPCWSTR, int);
typedef BOOL(WINAPI* PFN_GF)(void);
/* port_nvidia_fix F6: the words of the one-time notice (also read by the unit test).
 * r4c: the page is named the way each host opens it - the settings window's key (shadPS4 F1, Lantern F3: htl_menu_default) and the
 * tab "Ground status" (r4b's name; there is no "Status" tab any more). */
void nt_mismatch_text(int ja, int lantern, wchar_t* o, int n)
{
    const wchar_t* key = lantern ? L"F3" : L"F1";
    if (ja) /* 濡れのシェーダーがこの GPU の形式に合いません（F1 > Ground status） */
        _snwprintf_s(o, (size_t)n, _TRUNCATE, L"\x6FE1\x308C\x306E\x30B7\x30A7\x30FC\x30C0\x30FC\x304C\x3053\x306E GPU \x306E\x5F62\x5F0F\x306B\x5408\x3044\x307E\x305B\x3093\xFF08" L"%ls > Ground status\xFF09", key);
    else _snwprintf_s(o, (size_t)n, _TRUNCATE, L"Wet shaders do not match this GPU's shader form (see %ls > Ground status)", key);
}

/* the prep line's words (r2h2: one place, also published for the GDI route) */
static int nt_prep_text(int n, wchar_t* t, int cap)
{
    if (g_lang == 2) return _snwprintf_s(t, (size_t)cap, _TRUNCATE, L"\x6FE1\x308C\x306E\x30B7\x30A7\x30FC\x30C0\x30FC\x3092\x6E96\x5099\x4E2D %d", n); /* 濡れのシェーダーを準備中 */
    return _snwprintf_s(t, (size_t)cap, _TRUNCATE, L"Preparing wet shaders %d", n);
}

static int render(int n, int px, int kind)
{
    static unsigned char tmp[NT_MAXW * NT_MAXH];
    HMODULE g = GetModuleHandleW(L"gdi32.dll");
    PFN_CCDC ccdc;
    PFN_CDIB cdib;
    PFN_SO so;
    PFN_DO dob;
    PFN_DDC ddc;
    PFN_CF cf;
    PFN_SBM sbm;
    PFN_STC stc;
    PFN_GTE gte;
    PFN_TO to;
    PFN_GF gf;
    wchar_t t[96];
    HDC dc;
    HBITMAP bm;
    HFONT f;
    BITMAPINFO bmi;
    void* bits = NULL;
    SIZE sz;
    int len, pad, w, h, i, ok = 0;
    if (!g) { strncpy_s(g_why, sizeof g_why, "gdi32 is not loaded", _TRUNCATE); return 0; }
#define LK(v, T, name) v = (T)(void*)GetProcAddress(g, name)
    LK(ccdc, PFN_CCDC, "CreateCompatibleDC"); LK(cdib, PFN_CDIB, "CreateDIBSection"); LK(so, PFN_SO, "SelectObject"); LK(dob, PFN_DO, "DeleteObject");
    LK(ddc, PFN_DDC, "DeleteDC"); LK(cf, PFN_CF, "CreateFontW"); LK(sbm, PFN_SBM, "SetBkMode"); LK(stc, PFN_STC, "SetTextColor");
    LK(gte, PFN_GTE, "GetTextExtentPoint32W"); LK(to, PFN_TO, "TextOutW"); LK(gf, PFN_GF, "GdiFlush");
#undef LK
    if (!ccdc || !cdib || !so || !dob || !ddc || !cf || !sbm || !stc || !gte || !to || !gf) { strncpy_s(g_why, sizeof g_why, "a gdi32 function is missing", _TRUNCATE); return 0; }
    if (kind == 1) nt_mismatch_text(g_lang == 2, htl_mode(), t, 96); /* port_nvidia_fix F6; r4c: + the host */
    if (kind == 2) wcsncpy_s(t, 96, g_ktw, _TRUNCATE); /* r2h2 B: the key toast */
    if (kind == 1 || kind == 2) len = (int)wcslen(t);
    else len = nt_prep_text(n, t, 96);
    if (len <= 0) return 0;
    dc = ccdc(NULL);
    if (!dc) return 0;
    f = cf(-px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
           g_lang == 2 ? L"Yu Gothic UI" : L"Segoe UI");
    if (f) so(dc, f);
    if (!gte(dc, t, len, &sz)) { sz.cx = px * len; sz.cy = px + px / 3; }
    pad = px / 2 > 4 ? px / 2 : 4;
    w = sz.cx + 2 * pad;
    h = sz.cy + pad;
    if (w > NT_MAXW) w = NT_MAXW;
    if (h > NT_MAXH) h = NT_MAXH;
    memset(&bmi, 0, sizeof bmi);
    bmi.bmiHeader.biSize = sizeof bmi.bmiHeader;
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    bm = cdib(dc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bm && bits) {
        HGDIOBJ old = so(dc, bm);
        memset(bits, 0, (size_t)w * (size_t)h * 4u);
        sbm(dc, TRANSPARENT);
        stc(dc, RGB(255, 255, 255));
        to(dc, pad, pad / 2, t, len);
        gf();
        for (i = 0; i < w * h; i++) {
            const unsigned char* p = (const unsigned char*)bits + (size_t)i * 4u;
            unsigned m = p[0] > p[1] ? p[0] : p[1];
            tmp[i] = (unsigned char)(m > p[2] ? m : p[2]);
        }
        so(dc, old);
        ok = 1;
    }
    if (bm) dob(bm);
    if (f) dob(f);
    ddc(dc);
    if (!ok) { strncpy_s(g_why, sizeof g_why, "CreateDIBSection failed", _TRUNCATE); return 0; }
    AcquireSRWLockExclusive(&g_mk);
    memcpy(g_mask, tmp, (size_t)w * (size_t)h);
    g_mw = (uint32_t)w;
    g_mh = (uint32_t)h;
    g_mseq++;
    ReleaseSRWLockExclusive(&g_mk);
    return 1;
}

/* port_nvidia_fix F6: start the mismatch notice now (once per run; htwet_top.c f6_check decides when). 1 = started now */
int nt_mismatch_show(double now)
{
    if (!g_on || g_dead || InterlockedCompareExchange(&g_mm_done, 1, 0) != 0) return 0;
    g_mm_until = now + NT_MM_SECONDS;
    htlog_printf("[notice] F6: wet shaders do not match this GPU's shader form: shown for %.0f s (once per run)", NT_MM_SECONDS);
    return 1;
}
int nt_mismatch_shown(void) { return g_mm_done != 0; }

void nt_tick(double now, int pending)
{
    int vis, px, mm, want, key, prep;
    char kt[96];
    long kseq = 0;
    if (!g_on) { if (g_vis) InterlockedExchange(&g_vis, 0); htt_set_prep(0, NULL); return; } /* INI notice = 0: no prep line anywhere */
    /* r2h2 B: a key toast (4.0 s) replaces the line; the prep line waits until it ends (bbhost g_key_text_until) */
    key = htt_key_line(htt_now(), kt, (int)sizeof kt, &kseq);
    prep = ht_notice_due(now, pending, &g_pending_since);
    {   /* the prep line for the GDI route (htwet_ui.c): the same words */
        wchar_t pt[96];
        if (prep && !key && nt_prep_text(pending, pt, 96) > 0) htt_set_prep(1, pt);
        else htt_set_prep(0, NULL);
    }
    if (g_dead || htt_route() != HTT_ROUTE_PRESENT) { /* r2h2 B: the GDI route draws (or nothing) */
        if (g_vis) InterlockedExchange(&g_vis, 0);
        g_last_n = -1;
        return;
    }
    mm = g_mm_until > now; /* port_nvidia_fix F6 */
    vis = key || prep || mm;
    px = (int)((double)g_height * 0.022 + 0.5);
    if (px < 13) px = 13;
    if (px > 48) px = 48;
    if (!key && mm && px > (g_lang == 2 ? 26 : 24)) px = g_lang == 2 ? 26 : 24; /* the F6 line is longer: it stays inside the 900-pixel box
                                                                               * (r4c: en 24 px - "... (see F1 > Ground status)" is 959 px wide
                                                                               * at 26 px, 895 at 24; ja 832 at 26 as before) */
    want = key ? -1000 - (int)(kseq & 0xffffff) : mm ? -3 : pending;
    if (key) MultiByteToWideChar(CP_UTF8, 0, kt, -1, g_ktw, 96);
    if (vis && (want != g_last_n || px != g_last_px) && (now - g_last_render >= 0.2 || g_last_n < 0 || want < 0 || px != g_last_px || pending == 0)) {
        if (render(pending, px, key ? 2 : mm ? 1 : 0)) {
            g_last_n = want;
            g_last_px = px;
            g_last_render = now;
            AcquireSRWLockExclusive(&g_ck);
            g_c.renders++;
            ReleaseSRWLockExclusive(&g_ck);
        } else if (g_c.renders == 0 && g_last_n != -2) {
            g_last_n = -2;
            htlog_printf("[notice] the text could not be drawn: %s", g_why);
        }
    }
    if (!vis && g_last_n != -1) g_last_n = -1;
    if ((LONG)vis != g_vis) {
        InterlockedExchange(&g_vis, vis);
        htlog_printf("[notice] %s (background jobs %d%s)", vis ? "SHOWN" : "hidden", pending, vis && key ? ", a key toast" : "");
    }
    g_c.visible = vis;
}

/* r2h2 B: 1 = the present-time notice can draw now (on, not failed, device functions, the present hook runs, a swapchain it can
 * draw on); *why = the first reason it cannot */
int nt_can_draw(const char** why)
{
    int i, sc = 0;
    const char* w = NULL;
    if (!g_on) w = "the present-time notice is off (INI notice = 0 or async_compile = 0)";
    else if (g_dead) w = "the present-time notice failed earlier (off for the run)";
    else if (!g_d.dev || !g_fns_ok) w = "the present-time notice has no device functions";
    else if (!g_seen_present) w = "no present came through the notice's hook (not in the app's chain)";
    else {
        AcquireSRWLockShared(&g_lk);
        for (i = 0; i < NT_SC; i++)
            if (g_sc[i].used && g_sc[i].usage_ok && g_sc[i].fmt_ok && !g_sc[i].broken) sc = 1;
        ReleaseSRWLockShared(&g_lk);
        if (!sc) w = "no swapchain the notice can draw on (TRANSFER_DST / format)";
    }
    if (why) *why = w ? w : "the present-time notice can draw";
    return w == NULL;
}

void nt_text(char* o, int n)
{
    HtNtCounts c;
    nt_counts(&c);
    _snprintf_s(o, (size_t)n, _TRUNCATE, "notice %s%s: frames drawn %d (busy skips %d, passed %d), text renders %d, swapchains %d, cost per drawn frame (CPU, our part) mean %.3f ms max %.3f ms", !g_on ? "off" : g_dead ? "OFF (failed)" : c.visible ? "SHOWN" : "hidden", g_on && g_lang == 2 ? " ja" : g_on ? " en" : "",
                c.frames_drawn, c.frames_skipped_busy, c.frames_pass, c.renders, c.recreated, c.frames_drawn ? c.ms_sum / c.frames_drawn : 0.0, c.ms_max);
}

void nt_counts(HtNtCounts* c)
{
    AcquireSRWLockShared(&g_ck);
    *c = g_c;
    ReleaseSRWLockShared(&g_ck);
    c->visible = g_vis;
}
