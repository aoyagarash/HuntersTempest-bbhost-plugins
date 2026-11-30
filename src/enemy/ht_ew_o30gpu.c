/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - The enemy plugin's open30 block in its own Vulkan buffer, split into slots.
 */
#define VK_NO_PROTOTYPES
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vulkan/vulkan.h>

#include <stdio.h>
#include <string.h>

#include "ht_ew_o30gpu.h"

#define O30G_HAS(api, field) ((api)->size >= offsetof(BbHostApi, field) + sizeof((api)->field))

static const BbHostApi* g_oapi;
static char g_oname[64];
static volatile LONG g_ostate;     /* 0 not made yet, 1 ready, -1 not available */
static volatile LONG g_oattempt;   /* the hook made its one attempt */
static volatile LONG g_ogone;
static uint8_t* g_omap;            /* the mapped buffer (main thread after g_ostate 1) */
static uint64_t g_obase;           /* its device address */
static uint32_t g_ofif, g_omargin;
static VkBuffer g_obuf;
static VkDeviceMemory g_omem;
static uint64_t g_onow;
static int g_ocur = -1;            /* the slot whose address the shader data holds (-1 none) */
static int g_oput = -1;            /* the slot handed out by the last put and not committed (-1 none) */
static int g_oused[HT_EW_O30G_SLOTS];
static int g_ostamp[HT_EW_O30G_SLOTS];
static uint64_t g_oret[HT_EW_O30G_SLOTS]; /* the 3D frame serial at which a used slot left the shader data */
static unsigned g_onext, g_owrites, g_ofull;

static int g_o_detail;
void ht_ew_o30g_log_detail(int on) { g_o_detail = on; }
int ht_ew_o30g_start(const BbHostApi* api, const char* name) {
    g_oapi = api;
    snprintf(g_oname, sizeof g_oname, "%s", name ? name : "");
    if (!api || !name || !O30G_HAS(api, on_render) || !api->on_render) {
        InterlockedExchange(&g_ostate, -1);
        return HT_EW_O30G_START_NO_RENDER;
    }
    if (!O30G_HAS(api, frame_info) || !api->frame_info) {
        InterlockedExchange(&g_ostate, -1);
        return HT_EW_O30G_START_NO_CLOCK;
    }
    if (api->on_render(g_oname, BB_RENDER_BEFORE_UPSCALE, ht_ew_o30g_render, NULL) != 0) {
        InterlockedExchange(&g_ostate, -1);
        return HT_EW_O30G_START_REFUSED;
    }
    return HT_EW_O30G_START_HOOK;
}

int ht_ew_o30g_state(void) { return (int)InterlockedCompareExchange(&g_ostate, 0, 0); }
int ht_ew_o30g_hook_gone(void) { return (int)InterlockedCompareExchange(&g_ogone, 0, 0); }

static void o30g_drop_hook(void) {
    const int r = g_oapi->on_render(g_oname, 0, ht_ew_o30g_render, NULL);
    InterlockedExchange(&g_ogone, r == 0 ? 1 : -1);
    if (r != 0) g_oapi->log("%s: open30 GPU: taking the render hook away failed (%d) - it stays registered and returns at once", g_oname, r);
}

#define O30G_DEVICE_FN(field, nm) \
    do { \
        BbVkVoidFunction proc_ = v->get_device_proc_addr(v->device, nm); \
        memcpy(&field, &proc_, sizeof(field)); \
        if (!field) goto fail; \
    } while (0)
void ht_ew_o30g_render(const BbRenderCall* call, void* user) {
    const BbRenderDevice* v;
    VkDevice dev = VK_NULL_HANDLE;
    VkBuffer b = VK_NULL_HANDLE;
    VkDeviceMemory m = VK_NULL_HANDLE;
    PFN_vkCreateBuffer create = NULL;
    PFN_vkDestroyBuffer destroy = NULL;
    PFN_vkGetBufferMemoryRequirements requirements = NULL;
    PFN_vkAllocateMemory allocate = NULL;
    PFN_vkFreeMemory release = NULL;
    PFN_vkBindBufferMemory bind = NULL;
    PFN_vkMapMemory map = NULL;
    PFN_vkGetBufferDeviceAddress address = NULL;
    PFN_vkGetPhysicalDeviceMemoryProperties properties = NULL;
    VkBufferCreateInfo bi;
    VkMemoryRequirements req;
    VkPhysicalDeviceMemoryProperties mp;
    VkMemoryAllocateFlagsInfo af;
    VkMemoryAllocateInfo ai;
    VkBufferDeviceAddressInfo di;
    BbVkVoidFunction fp;
    void* mapped = NULL;
    uint64_t at;
    uint32_t fif = 0;
    unsigned index, i;
    const unsigned want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    (void)user;
    if (!call || !call->device) return; /* no device in this call: the next 3D frame tries (the ground's rule) */
    v = call->device;
    if (InterlockedCompareExchange(&g_oattempt, 1, 0)) return; /* made (or failed) already: the hook is on its way out */
    if (v->size < offsetof(BbRenderDevice, get_device_proc_addr) + sizeof(v->get_device_proc_addr) || !v->device ||
        !v->get_device_proc_addr || !v->get_instance_proc_addr)
        goto fail;
    if (v->size >= offsetof(BbRenderDevice, frames_in_flight) + sizeof(v->frames_in_flight)) fif = v->frames_in_flight;
    dev = (VkDevice)v->device;
    fp = v->get_instance_proc_addr(v->instance, "vkGetPhysicalDeviceMemoryProperties");
    memcpy(&properties, &fp, sizeof(properties));
    if (!properties) goto fail;
    O30G_DEVICE_FN(create, "vkCreateBuffer");
    O30G_DEVICE_FN(destroy, "vkDestroyBuffer");
    O30G_DEVICE_FN(requirements, "vkGetBufferMemoryRequirements");
    O30G_DEVICE_FN(allocate, "vkAllocateMemory");
    O30G_DEVICE_FN(release, "vkFreeMemory");
    O30G_DEVICE_FN(bind, "vkBindBufferMemory");
    O30G_DEVICE_FN(map, "vkMapMemory");
    O30G_DEVICE_FN(address, "vkGetBufferDeviceAddress");
    memset(&bi, 0, sizeof bi);
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = HT_EW_O30G_BYTES;
    bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    if (create(dev, &bi, NULL, &b) != VK_SUCCESS) goto fail;
    requirements(dev, b, &req);
    properties((VkPhysicalDevice)v->physical_device, &mp);
    index = mp.memoryTypeCount;
    for (i = 0; i < mp.memoryTypeCount; ++i)
        if ((req.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) {
            index = i;
            break;
        }
    if (index == mp.memoryTypeCount) goto fail;
    memset(&af, 0, sizeof af);
    af.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    af.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    memset(&ai, 0, sizeof ai);
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.pNext = &af;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = index;
    if (allocate(dev, &ai, NULL, &m) != VK_SUCCESS || bind(dev, b, m, 0) != VK_SUCCESS) goto fail;
    if (map(dev, m, 0, HT_EW_O30G_BYTES, 0, &mapped) != VK_SUCCESS || !mapped) goto fail;
    memset(mapped, 0, HT_EW_O30G_BYTES); /* kept mapped: the slots are written through it */
    memset(&di, 0, sizeof di);
    di.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    di.buffer = b;
    at = address(dev, &di);
    if (!at || (at & 15u)) goto fail;
    g_obuf = b;
    g_omem = m;
    g_omap = (uint8_t*)mapped;
    g_obase = at;
    g_ofif = fif;
    g_omargin = (fif < HT_EW_O30G_MARGIN_MIN_FIF ? HT_EW_O30G_MARGIN_MIN_FIF : (fif > 64u ? 64u : fif)) + HT_EW_O30G_MARGIN_PLUS;
    InterlockedExchange(&g_ostate, 1);
    if (g_oapi) {
        if (g_o_detail) g_oapi->log("%s: open30 GPU ready (1.1.0-S4b): %u slots x %u bytes, host-visible coherent, device address 0x%llx; frames in flight %u, "
                    "a slot is written again %u 3D frames (frame_info's frame, read on the main thread) after it left the shader data; "
                    "the render hook is taken away now (as Surface1's)",
                    g_oname, HT_EW_O30G_SLOTS, HT_EW_O30G_STRIDE, (unsigned long long)at, fif, g_omargin);
        o30g_drop_hook();
    }
    return;
fail:
    if (b && destroy) destroy(dev, b, NULL);
    if (m && release) release(dev, m, NULL);
    InterlockedExchange(&g_ostate, -1);
    if (g_oapi) {
        g_oapi->log("%s: open30 GPU unavailable (1.1.0-S4b) - Incidence 15 for enemies, objects and plants stays off (i30 0: S2's output); "
                    "the render hook is taken away", g_oname);
        o30g_drop_hook();
    }
}

int ht_ew_o30g_slot_of(uint64_t addr) {
    uint64_t d;
    if (!addr || ht_ew_o30g_state() != 1 || addr < g_obase) return -1;
    d = addr - g_obase;
    if (d % HT_EW_O30G_STRIDE != 0u || d / HT_EW_O30G_STRIDE >= HT_EW_O30G_SLOTS) return -1;
    return (int)(d / HT_EW_O30G_STRIDE);
}

static int o30g_now(uint64_t* out) {
    BbFrameInfo fi;
    if (!g_oapi || !O30G_HAS(g_oapi, frame_info) || !g_oapi->frame_info) return 0;
    memset(&fi, 0, sizeof fi);
    fi.size = (uint32_t)sizeof fi;
    if (g_oapi->frame_info(&fi) != 0 || fi.size < offsetof(BbFrameInfo, frame) + sizeof fi.frame || fi.frame == 0u) return 0;
    if (fi.frame > g_onow) g_onow = fi.frame;
    *out = g_onow;
    return 1;
}

uint64_t ht_ew_o30g_clock(void) { return g_onow; }

uint64_t ht_ew_o30g_put(const void* o30, uint32_t seq) {
    uint64_t frame = 0;
    int have, k = -1;
    unsigned i;
    uint32_t head[4];
    if (!o30 || ht_ew_o30g_state() != 1) return 0;
    have = o30g_now(&frame);
    for (i = 0; have && i < HT_EW_O30G_SLOTS; ++i)
        if (g_ostamp[i]) { /* left while frame_info gave none: this frame, never earlier than the true one */
            g_oret[i] = frame;
            g_ostamp[i] = 0;
        }
    if (g_oput >= 0 && g_oput != g_ocur) k = g_oput; /* handed out, never in the shader data: no frame has its address */
    for (i = 0; k < 0 && i < HT_EW_O30G_SLOTS; ++i) {
        const unsigned j = (g_onext + i) % HT_EW_O30G_SLOTS;
        if ((int)j == g_ocur) continue;
        if (!g_oused[j] || (have && frame >= g_oret[j] + g_omargin)) k = (int)j;
    }
    if (k < 0) {
        ++g_ofull;
        return 0;
    }
    g_onext = ((unsigned)k + 1u) % HT_EW_O30G_SLOTS;
    head[0] = HT_EW_O30G_MAGIC;
    head[1] = seq;
    head[2] = (uint32_t)k;
    head[3] = HT_EW_O30G_BLOCK;
    memcpy(g_omap + (size_t)k * HT_EW_O30G_STRIDE, head, sizeof head);
    memcpy(g_omap + (size_t)k * HT_EW_O30G_STRIDE + HT_EW_O30G_HEAD, o30, HT_EW_O30G_BLOCK);
    g_oput = k;
    ++g_owrites;
    return g_obase + (uint64_t)k * HT_EW_O30G_STRIDE;
}

void ht_ew_o30g_commit(uint64_t addr) {
    const int k = ht_ew_o30g_slot_of(addr);
    uint64_t frame = 0;
    if (k == g_ocur) return;
    if (g_ocur >= 0) {
        g_oused[g_ocur] = 1;
        if (o30g_now(&frame)) { /* read after the caller's shader_data call */
            g_oret[g_ocur] = frame;
            g_ostamp[g_ocur] = 0;
        } else {
            g_ostamp[g_ocur] = 1;
        }
    }
    g_ocur = k;
    if (k >= 0) {
        g_oused[k] = 1;
        if (k == g_oput) g_oput = -1;
    }
}

uint32_t ht_ew_o30g_fif(void) { return ht_ew_o30g_state() == 1 ? g_ofif : 0u; }
uint32_t ht_ew_o30g_margin(void) { return ht_ew_o30g_state() == 1 ? g_omargin : 0u; }
unsigned ht_ew_o30g_writes(void) { return g_owrites; }
unsigned ht_ew_o30g_full(void) { return g_ofull; }
