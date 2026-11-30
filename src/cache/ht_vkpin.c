/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Keeps the device address of the plugin shader-data buffers the same from launch to launch.
 */
#define WIN32_LEAN_AND_MEAN
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <windows.h>
#include <vulkan/vulkan.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ht_vkpin.h"

int ht_host_is_oc1(void); /* ht_hostinfo.c (with the DXC memo) or ht_hostinfo_stub.c */

#define HT_PIN_MAX 8
#define HT_SD_BYTES 65536ull
#define HT_SD_USAGE (VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
#define HT_PIN_FILE L"ht_vkpin_v1.txt"

enum { MODE_NONE = 0, MODE_REPLAY, MODE_FRESH, MODE_FRESH_RETRY, MODE_PLAIN };
static const char* const kModeName[] = {"-", "replay", "fresh", "fresh(replay refused)", "plain(failed)"};
enum { DEV_WAITING = 0, DEV_PINNING, DEV_PLAIN };
enum { FILE_UNREAD = 0, FILE_NONE, FILE_OK, FILE_CORRUPT, FILE_FOREIGN, FILE_OLD, FILE_RANGE };
static const char* const kFileName[] = {"not read", "none yet", "read", "corrupt: ignored", "other GPU/driver: ignored",
                                        "older format: ignored", "an address outside its capture range: ignored"};
#define HT_OWN_LEN 8

typedef struct {
    int valid;
    uint64_t size;
    uint32_t type;
    uint64_t buf_cap, mem_cap, addr;
    uint64_t range;
} PinRec;

typedef struct {
    VkBuffer buffer;
    VkDeviceMemory memory;
    int bmode, mmode;
    VkResult berr, merr; /* the replay or capture failure that made it fall back */
    uint64_t req_size;
    uint32_t req_bits;
    uint64_t buf_cap, mem_cap, size;
    uint32_t type;
    uint64_t addr;
    int addr_seen;
    int same; /* -1 nothing to compare, 1 the saved address, 0 another one */
    int clash;
    int alias; /* j + 1: the driver placed it over slot j (never saved) */
} PinSlot;

typedef struct {
    const char* name;
    PFN_vkVoidFunction* slot; /* bbhost.exe's import table entry */
    PFN_vkVoidFunction orig;
    PFN_vkVoidFunction hook;
    int patched;
} IatHook;

static VkResult VKAPI_CALL hk_create_device(VkPhysicalDevice, const VkDeviceCreateInfo*, const VkAllocationCallbacks*, VkDevice*);
static VkResult VKAPI_CALL hk_create_buffer(VkDevice, const VkBufferCreateInfo*, const VkAllocationCallbacks*, VkBuffer*);
static VkResult VKAPI_CALL hk_allocate_memory(VkDevice, const VkMemoryAllocateInfo*, const VkAllocationCallbacks*, VkDeviceMemory*);
static VkDeviceAddress VKAPI_CALL hk_get_bda(VkDevice, const VkBufferDeviceAddressInfo*);

enum { H_CREATE_DEVICE = 0, H_CREATE_BUFFER, H_ALLOCATE_MEMORY, H_GET_BDA, H_N };
static IatHook g_hooks[H_N] = {
    {"vkCreateDevice", NULL, NULL, (PFN_vkVoidFunction)hk_create_device, 0},
    {"vkCreateBuffer", NULL, NULL, (PFN_vkVoidFunction)hk_create_buffer, 0},
    {"vkAllocateMemory", NULL, NULL, (PFN_vkVoidFunction)hk_allocate_memory, 0},
    {"vkGetBufferDeviceAddress", NULL, NULL, (PFN_vkVoidFunction)hk_get_bda, 0},
};
/* Read only (never patched): the current entry is called. */
static PFN_vkVoidFunction* g_slot_features2;
static PFN_vkVoidFunction* g_slot_props;
static PFN_vkVoidFunction* g_slot_gdpa;
static PFN_vkVoidFunction* g_slot_memreq;

static SRWLOCK g_lock = SRWLOCK_INIT;      /* the state below */
static SRWLOCK g_save_lock = SRWLOCK_INIT; /* the file */
static volatile LONG g_enabled = 1;
static volatile LONG g_installed = 0;
static volatile LONG g_dev_state = DEV_WAITING;
static volatile LONG g_nmatch = 0;
static VkDevice volatile g_device = VK_NULL_HANDLE;
static VkBuffer volatile g_watch[HT_PIN_MAX]; /* written once per k, read by hk_get_bda without the lock */
static PinSlot g_slot[HT_PIN_MAX];
static PinRec g_saved[HT_PIN_MAX];
static int g_file_state = FILE_UNREAD;
static char g_prev_own[HT_PIN_MAX][HT_OWN_LEN];
static char g_file_own[HT_PIN_MAX][HT_OWN_LEN];
static char g_run_own[HT_PIN_MAX][HT_OWN_LEN]; /* noted in this run */
static int g_order_changed; /* 1: a slot's owner differs from the file's (this run) */
static int g_save_state = 0; /* 0 nothing to save, 1 saved, -1 the write failed */
static int g_supported = -1; /* the GPU's bufferDeviceAddressCaptureReplay */
static int g_turned_on = 0;
static int g_forced_unsupported = 0;
static char g_why[200] = "not installed";
static char g_dev_why[200] = "";
static wchar_t g_path[MAX_PATH * 2];
static HANDLE g_singleton = NULL;
static struct {
    uint32_t vendor, device, driver;
    uint8_t uuid[VK_UUID_SIZE];
    int ok;
} g_key;
static PFN_vkGetBufferOpaqueCaptureAddress g_get_buf_cap;
static PFN_vkGetDeviceMemoryOpaqueCaptureAddress g_get_mem_cap;
static __declspec(thread) int t_pending; /* k + 1 of the buffer whose memory this thread allocates next */

/* ---- small helpers ---- */

static uint32_t crc32_of(const char* p, size_t n) {
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; ++i) {
        c ^= (uint8_t)p[i];
        for (int b = 0; b < 8; ++b) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return ~c;
}

/* [a, a+an) and [b, b+bn) share a byte (0 = no address). */
static int overlaps(uint64_t a, uint64_t an, uint64_t b, uint64_t bn) { return a && b && an && bn && a < b + bn && b < a + an; }

/* A replayed record must not land on what another slot holds in this process: the AMD driver (0x008001a0)
   accepts the same opaque address twice and maps two allocations at one device address (test T). Under g_lock. */
static int clash_locked(int k, const PinRec* r) {
    for (int j = 0; j < HT_PIN_MAX; ++j) {
        const PinSlot* o = &g_slot[j];
        if (j == k || !o->buffer) continue;
        if ((o->mem_cap && overlaps(r->mem_cap, r->size, o->mem_cap, o->size)) || (o->buf_cap && overlaps(r->buf_cap, r->size, o->buf_cap, HT_SD_BYTES)) ||
            (o->addr_seen && overlaps(r->addr, HT_SD_BYTES, o->addr, HT_SD_BYTES)))
            return j + 1;
        /* a slot whose memory is not made yet: its own saved record is what it will ask for */
        const PinRec* q = &g_saved[j];
        if (!o->memory && o->bmode == MODE_REPLAY && q->valid && (overlaps(r->mem_cap, r->size, q->mem_cap, q->size) || overlaps(r->addr, HT_SD_BYTES, q->addr, HT_SD_BYTES)))
            return j + 1;
    }
    return 0;
}

static void set_why(char* dst, size_t n, const char* s) {
    if (!n) return;
    size_t i = 0;
    for (; s[i] && i + 1 < n; ++i) dst[i] = s[i];
    dst[i] = 0;
}


/* ---- bbhost.exe's import table ---- */

static PFN_vkVoidFunction* iat_slot(const char* fn) {
    PFN_vkVoidFunction* found = NULL;
    __try {
        BYTE* base = (BYTE*)GetModuleHandleW(NULL);
        const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
        if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;
        const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return NULL;
        const IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dir.VirtualAddress || !dir.Size) return NULL;
        for (const IMAGE_IMPORT_DESCRIPTOR* d = (const IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name && !found; ++d) {
            if (_stricmp((const char*)(base + d->Name), "vulkan-1.dll") != 0) continue;
            IMAGE_THUNK_DATA64* addr = (IMAGE_THUNK_DATA64*)(base + d->FirstThunk);
            if (d->OriginalFirstThunk) {
                const IMAGE_THUNK_DATA64* name = (const IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
                for (; name->u1.AddressOfData; ++name, ++addr) {
                    if (IMAGE_SNAP_BY_ORDINAL64(name->u1.Ordinal)) continue;
                    const IMAGE_IMPORT_BY_NAME* ibn = (const IMAGE_IMPORT_BY_NAME*)(base + name->u1.AddressOfData);
                    if (strcmp((const char*)ibn->Name, fn) == 0) {
                        found = (PFN_vkVoidFunction*)&addr->u1.Function;
                        break;
                    }
                }
            } else {
                /* No name table: the entry that holds the loaded vulkan-1.dll's export of that name. */
                HMODULE vk = GetModuleHandleW(L"vulkan-1.dll");
                const FARPROC want = vk ? GetProcAddress(vk, fn) : NULL;
                for (; want && addr->u1.Function; ++addr)
                    if (addr->u1.Function == (ULONGLONG)(uintptr_t)want) {
                        found = (PFN_vkVoidFunction*)&addr->u1.Function;
                        break;
                    }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        found = NULL;
    }
    return found;
}

static int iat_write(PFN_vkVoidFunction* slot, PFN_vkVoidFunction v) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(slot, &mbi, sizeof(mbi))) return 0;
    const DWORD exec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(slot, sizeof(*slot), (mbi.Protect & exec) ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &old)) return 0;
    *(PFN_vkVoidFunction volatile*)slot = v;
    MemoryBarrier();
    VirtualProtect(slot, sizeof(*slot), old, &tmp);
    return 1;
}

#define NEXT(i, T) ((T)g_hooks[i].orig)
#define CUR(slot, T) ((slot) ? (T)(*(PFN_vkVoidFunction volatile*)(slot)) : (T)0)


static const char* skip_sp(const char* p) {
    while (*p == ' ') ++p;
    return p;
}
static int parse_u64(const char** pp, uint64_t* out, int base) {
    const char* p = skip_sp(*pp);
    uint64_t v = 0;
    int n = 0;
    for (;; ++p, ++n) {
        int d;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (base == 16 && *p >= 'a' && *p <= 'f') d = *p - 'a' + 10;
        else if (base == 16 && *p >= 'A' && *p <= 'F') d = *p - 'A' + 10;
        else break;
        if (n >= 20) return 0;
        v = v * (uint64_t)base + (uint64_t)d;
    }
    if (!n) return 0;
    *out = v;
    *pp = p;
    return 1;
}
static void key_hex(char out[2 * VK_UUID_SIZE + 1]) {
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < VK_UUID_SIZE; ++i) {
        out[2 * i] = hx[g_key.uuid[i] >> 4];
        out[2 * i + 1] = hx[g_key.uuid[i] & 15];
    }
    out[2 * VK_UUID_SIZE] = 0;
}

static int own_ok(const char* t, size_t n) {
    return (n == 6 && !strncmp(t, "ground", 6)) || (n == 5 && !strncmp(t, "enemy", 5)) || (n == 5 && !strncmp(t, "other", 5)) ||
           (n == 5 && !strncmp(t, "mixed", 5));
}

/* Under g_lock. */
static void file_load_locked(void) {
    memset(g_saved, 0, sizeof(g_saved));
    memset(g_prev_own, 0, sizeof(g_prev_own));
    memset(g_file_own, 0, sizeof(g_file_own));
    HANDLE h = CreateFileW(g_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        g_file_state = FILE_NONE;
        return;
    }
    char buf[4096];
    DWORD got = 0;
    const BOOL ok = ReadFile(h, buf, (DWORD)sizeof(buf) - 1, &got, NULL);
    CloseHandle(h);
    if (!ok || got == 0 || got >= sizeof(buf) - 1) {
        g_file_state = FILE_CORRUPT;
        return;
    }
    buf[got] = 0;
    if (strlen(buf) != got) { /* a NUL inside */
        g_file_state = FILE_CORRUPT;
        return;
    }
    const char* c = strstr(buf, "\ncrc ");
    uint64_t want = 0;
    const char* cp = c ? c + 5 : NULL;
    if (!c || !parse_u64(&cp, &want, 16) || crc32_of(buf, (size_t)(c + 1 - buf)) != (uint32_t)want) {
        g_file_state = FILE_CORRUPT;
        return;
    }
    PinRec recs[HT_PIN_MAX];
    char own[HT_PIN_MAX][HT_OWN_LEN];
    memset(recs, 0, sizeof(recs));
    memset(own, 0, sizeof(own));
    int header = 0, key = 0;
    for (const char* p = buf; p < c + 1;) {
        const char* e = strchr(p, '\n');
        if (!e) break;
        if (*p == '#' || p == e) {
        } else if (!header) {
            if (!strncmp(p, "HT_VKPIN 1\n", 11)) {
                g_file_state = FILE_OLD;
                return;
            }
            if (strncmp(p, "HT_VKPIN 2\n", 11) != 0) break;
            header = 1;
        } else if (!strncmp(p, "key ", 4)) {
            const char* q = p + 4;
            uint64_t v = 0, d = 0, r = 0;
            if (!parse_u64(&q, &v, 16) || !parse_u64(&q, &d, 16) || !parse_u64(&q, &r, 16)) break;
            q = skip_sp(q);
            char hx[2 * VK_UUID_SIZE + 1];
            key_hex(hx);
            if (v != g_key.vendor || d != g_key.device || r != g_key.driver || (size_t)(e - q) != 2 * VK_UUID_SIZE ||
                strncmp(q, hx, 2 * VK_UUID_SIZE) != 0) {
                g_file_state = FILE_FOREIGN;
                return;
            }
            key = 1;
        } else if (!strncmp(p, "rec ", 4) && key) {
            const char* q = p + 4;
            uint64_t k = 0, sz = 0, ty = 0, bc = 0, mc = 0, ad = 0, rg = 0;
            if (!parse_u64(&q, &k, 10) || !parse_u64(&q, &sz, 10) || !parse_u64(&q, &ty, 10) || !parse_u64(&q, &bc, 16) ||
                !parse_u64(&q, &mc, 16) || !parse_u64(&q, &ad, 16) || !parse_u64(&q, &rg, 16) || k >= HT_PIN_MAX ||
                ty >= VK_MAX_MEMORY_TYPES || !sz || rg > 0xffffffffull || skip_sp(q) != e)
                break;
            if (!ad || (ad >> 32) != rg) {
                g_file_state = FILE_RANGE;
                return;
            }
            recs[k].valid = 1;
            recs[k].size = sz;
            recs[k].type = (uint32_t)ty;
            recs[k].buf_cap = bc;
            recs[k].mem_cap = mc;
            recs[k].addr = ad;
            recs[k].range = rg;
        } else if (!strncmp(p, "own ", 4) && key) {
            const char* q = p + 4;
            uint64_t k = 0;
            if (!parse_u64(&q, &k, 10) || k >= HT_PIN_MAX) break;
            q = skip_sp(q);
            if (!own_ok(q, (size_t)(e - q))) break;
            memcpy(own[k], q, (size_t)(e - q));
            own[k][e - q] = 0;
        } else {
            break;
        }
        p = e + 1;
        if (p == c + 1) {
            if (header && key) {
                /* Records that overlap each other cannot all be right: the whole file is ignored. */
                for (int i = 0; i < HT_PIN_MAX; ++i)
                    for (int j = i + 1; j < HT_PIN_MAX; ++j)
                        if (recs[i].valid && recs[j].valid &&
                            (overlaps(recs[i].mem_cap, recs[i].size, recs[j].mem_cap, recs[j].size) ||
                             overlaps(recs[i].buf_cap, HT_SD_BYTES, recs[j].buf_cap, HT_SD_BYTES) ||
                             overlaps(recs[i].addr, HT_SD_BYTES, recs[j].addr, HT_SD_BYTES))) {
                            g_file_state = FILE_CORRUPT;
                            return;
                        }
                memcpy(g_saved, recs, sizeof(recs));
                memcpy(g_prev_own, own, sizeof(own));
                memcpy(g_file_own, own, sizeof(own));
                g_file_state = FILE_OK;
                return;
            }
        }
    }
    g_file_state = FILE_CORRUPT;
}

static void file_save(void) {
    char buf[2048];
    int n = 0;
    PinRec recs[HT_PIN_MAX];
    char own[HT_PIN_MAX][HT_OWN_LEN];
    char hx[2 * VK_UUID_SIZE + 1];
    int saved = 0;
    AcquireSRWLockExclusive(&g_save_lock);
    AcquireSRWLockExclusive(&g_lock);
    memcpy(recs, g_saved, sizeof(recs));
    memcpy(own, g_file_own, sizeof(own));
    key_hex(hx);
    n = snprintf(buf, sizeof(buf),
                 "# Hunter's Tempest: where bbhost's plugin shader data was placed on this GPU (bufferDeviceAddressCaptureReplay).\n"
                 "# Safe to delete: the next launch captures again.\n"
                 "HT_VKPIN 2\nkey %08x %08x %08x %s\n",
                 g_key.vendor, g_key.device, g_key.driver, hx);
    ReleaseSRWLockExclusive(&g_lock);
    for (int k = 0; k < HT_PIN_MAX && n > 0 && n < (int)sizeof(buf) - 160; ++k)
        if (recs[k].valid)
            n += snprintf(buf + n, sizeof(buf) - (size_t)n, "rec %d %llu %u %016llx %016llx %016llx %08llx\n", k, (unsigned long long)recs[k].size,
                          recs[k].type, (unsigned long long)recs[k].buf_cap, (unsigned long long)recs[k].mem_cap,
                          (unsigned long long)recs[k].addr, (unsigned long long)recs[k].range);
    for (int k = 0; k < HT_PIN_MAX && n > 0 && n < (int)sizeof(buf) - 64; ++k)
        if (own[k][0]) n += snprintf(buf + n, sizeof(buf) - (size_t)n, "own %d %s\n", k, own[k]);
    if (n > 0 && n < (int)sizeof(buf) - 24) {
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "crc %08x\n", crc32_of(buf, (size_t)n));
        wchar_t tmp[MAX_PATH * 2 + 32];
        const int tn = _snwprintf_s(tmp, sizeof(tmp) / sizeof(tmp[0]), _TRUNCATE, L"%ls.%lu.tmp", g_path, GetCurrentProcessId());
        if (tn > 0) {
            HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                DWORD put = 0;
                const BOOL w = WriteFile(h, buf, (DWORD)n, &put, NULL) && put == (DWORD)n && FlushFileBuffers(h);
                CloseHandle(h);
                if (w && MoveFileExW(tmp, g_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) saved = 1;
                else DeleteFileW(tmp);
            }
        }
    }
    AcquireSRWLockExclusive(&g_lock);
    g_save_state = saved ? 1 : -1;
    ReleaseSRWLockExclusive(&g_lock);
    ReleaseSRWLockExclusive(&g_save_lock);
}

/* ---- vkCreateDevice ---- */

static size_t chain_size(VkStructureType s) {
    switch (s) {
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2: return sizeof(VkPhysicalDeviceFeatures2);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES: return sizeof(VkPhysicalDeviceVulkan11Features);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES: return sizeof(VkPhysicalDeviceVulkan12Features);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES: return sizeof(VkPhysicalDeviceVulkan13Features);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES: return sizeof(VkPhysicalDeviceVulkan14Features);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES: return sizeof(VkPhysicalDeviceBufferDeviceAddressFeatures);
    case VK_STRUCTURE_TYPE_DEVICE_GROUP_DEVICE_CREATE_INFO: return sizeof(VkDeviceGroupDeviceCreateInfo);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES: return sizeof(VkPhysicalDeviceSynchronization2Features);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES: return sizeof(VkPhysicalDeviceDynamicRenderingFeatures);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES: return sizeof(VkPhysicalDeviceTimelineSemaphoreFeatures);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES: return sizeof(VkPhysicalDeviceDescriptorIndexingFeatures);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_QUERY_RESET_FEATURES: return sizeof(VkPhysicalDeviceHostQueryResetFeatures);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT: return sizeof(VkPhysicalDeviceRobustness2FeaturesEXT);
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONDITIONAL_RENDERING_FEATURES_EXT: return sizeof(VkPhysicalDeviceConditionalRenderingFeaturesEXT);
    default: return 0;
    }
}

static void dev_plain(const char* why) {
    AcquireSRWLockExclusive(&g_lock);
    set_why(g_dev_why, sizeof(g_dev_why), why);
    InterlockedExchange(&g_dev_state, DEV_PLAIN);
    ReleaseSRWLockExclusive(&g_lock);
}

static void dev_ready(VkDevice dev, int turned_on) {
    const PFN_vkGetDeviceProcAddr gdpa = CUR(g_slot_gdpa, PFN_vkGetDeviceProcAddr);
    PFN_vkGetBufferOpaqueCaptureAddress gb = NULL;
    PFN_vkGetDeviceMemoryOpaqueCaptureAddress gm = NULL;
    if (gdpa) {
        gb = (PFN_vkGetBufferOpaqueCaptureAddress)gdpa(dev, "vkGetBufferOpaqueCaptureAddress");
        if (!gb) gb = (PFN_vkGetBufferOpaqueCaptureAddress)gdpa(dev, "vkGetBufferOpaqueCaptureAddressKHR");
        gm = (PFN_vkGetDeviceMemoryOpaqueCaptureAddress)gdpa(dev, "vkGetDeviceMemoryOpaqueCaptureAddress");
        if (!gm) gm = (PFN_vkGetDeviceMemoryOpaqueCaptureAddress)gdpa(dev, "vkGetDeviceMemoryOpaqueCaptureAddressKHR");
    }
    AcquireSRWLockExclusive(&g_lock);
    g_turned_on = turned_on;
    if (!gb || !gm) {
        set_why(g_dev_why, sizeof(g_dev_why), "captureReplay on, but the device gives no opaque capture address functions: buffers left as they are");
        InterlockedExchange(&g_dev_state, DEV_PLAIN);
        ReleaseSRWLockExclusive(&g_lock);
        return;
    }
    g_get_buf_cap = gb;
    g_get_mem_cap = gm;
    file_load_locked();
    g_device = dev;
    set_why(g_dev_why, sizeof(g_dev_why),
            turned_on == 2 ? "captureReplay turned on in the host's device (set in the host's own features for the call, then put back)"
            : turned_on    ? "captureReplay turned on in the host's device"
                           : "captureReplay already on in the host's device");
    InterlockedExchange(&g_dev_state, DEV_PINNING);
    ReleaseSRWLockExclusive(&g_lock);
}

static VkResult VKAPI_CALL hk_create_device(VkPhysicalDevice pd, const VkDeviceCreateInfo* ci, const VkAllocationCallbacks* a, VkDevice* out) {
    const PFN_vkCreateDevice next = NEXT(H_CREATE_DEVICE, PFN_vkCreateDevice);
    if (g_dev_state != DEV_WAITING || !ci || !out || !pd) return next(pd, ci, a, out);
    if (!g_enabled) {
        dev_plain("off by the plugin's setting when the device was made");
        return next(pd, ci, a, out);
    }
    /* What the GPU can do, through the host's own entries (BBsuite's or the loader's). */
    const PFN_vkGetPhysicalDeviceFeatures2 gpf2 = CUR(g_slot_features2, PFN_vkGetPhysicalDeviceFeatures2);
    const PFN_vkGetPhysicalDeviceProperties gpp = CUR(g_slot_props, PFN_vkGetPhysicalDeviceProperties);
    VkPhysicalDeviceProperties props;
    memset(&props, 0, sizeof(props));
    if (gpp) gpp(pd, &props);
    int sup = 0;
    if (gpf2 && gpp && props.apiVersion >= VK_API_VERSION_1_2) {
        VkPhysicalDeviceVulkan12Features q12;
        memset(&q12, 0, sizeof(q12));
        q12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
        VkPhysicalDeviceFeatures2 q;
        memset(&q, 0, sizeof(q));
        q.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        q.pNext = &q12;
        gpf2(pd, &q);
        sup = q12.bufferDeviceAddress && q12.bufferDeviceAddressCaptureReplay;
    }
#ifdef HT_VKPIN_TEST
    {
        wchar_t v[4];
        if (GetEnvironmentVariableW(L"HT_VKPIN_TEST_UNSUPPORTED", v, 4) == 1 && v[0] == L'1') {
            sup = 0;
            g_forced_unsupported = 1;
        }
    }
#endif
    AcquireSRWLockExclusive(&g_lock);
    g_supported = sup;
    g_key.vendor = props.vendorID;
    g_key.device = props.deviceID;
    g_key.driver = props.driverVersion;
    memcpy(g_key.uuid, props.pipelineCacheUUID, VK_UUID_SIZE);
    g_key.ok = gpp != NULL;
    ReleaseSRWLockExclusive(&g_lock);
    if (!sup) {
        dev_plain(g_forced_unsupported ? "the GPU reports no bufferDeviceAddressCaptureReplay (forced by HT_VKPIN_TEST_UNSUPPORTED=1): left as it is"
                                       : "the GPU reports no bufferDeviceAddressCaptureReplay: left as it is");
        return next(pd, ci, a, out);
    }
    /* The features structure that asks for bufferDeviceAddress (gpu.cpp:4697-4699: VkPhysicalDeviceVulkan12Features). */
    const VkBaseInStructure* target = NULL;
    int depth = 0;
    for (const VkBaseInStructure* p = (const VkBaseInStructure*)ci->pNext; p && depth < 64; p = p->pNext, ++depth)
        if (p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES || p->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES) {
            target = p;
            break;
        }
    if (!target) {
        dev_plain("no Vulkan 1.2 or buffer device address features in the device's chain: left as it is");
        return next(pd, ci, a, out);
    }
    /* VkPhysicalDeviceVulkan12Features and VkPhysicalDeviceBufferDeviceAddressFeatures differ in layout. */
    VkBool32 bda, cr;
    if (target->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES) {
        bda = ((const VkPhysicalDeviceVulkan12Features*)target)->bufferDeviceAddress;
        cr = ((const VkPhysicalDeviceVulkan12Features*)target)->bufferDeviceAddressCaptureReplay;
    } else {
        bda = ((const VkPhysicalDeviceBufferDeviceAddressFeatures*)target)->bufferDeviceAddress;
        cr = ((const VkPhysicalDeviceBufferDeviceAddressFeatures*)target)->bufferDeviceAddressCaptureReplay;
    }
    if (!bda) {
        dev_plain("the device does not ask for bufferDeviceAddress: left as it is");
        return next(pd, ci, a, out);
    }
    if (cr) {
        const VkResult r = next(pd, ci, a, out);
        if (r == VK_SUCCESS) dev_ready(*out, 0);
        return r;
    }
    union {
        uint64_t align;
        unsigned char b[4096];
    } arena;
    VkDeviceCreateInfo dci = *ci;
    VkBaseOutStructure* prev = (VkBaseOutStructure*)&dci;
    size_t used = 0;
    int unknown = 0, unknown_type = 0;
    for (const VkBaseInStructure* q = (const VkBaseInStructure*)ci->pNext;; q = q->pNext) {
        const size_t sz = chain_size(q->sType);
        if (!sz || used + sz > sizeof(arena.b)) {
            unknown = 1;
            unknown_type = (int)q->sType;
            break;
        }
        VkBaseOutStructure* c = (VkBaseOutStructure*)(arena.b + used);
        memcpy(c, q, sz);
        used += (sz + 15) & ~(size_t)15;
        prev->pNext = c;
        prev = c;
        if (q == target) break;
    }
    VkResult r;
    if (unknown) {
        VkBool32* f = target->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES
                          ? &((VkPhysicalDeviceVulkan12Features*)(uintptr_t)target)->bufferDeviceAddressCaptureReplay
                          : &((VkPhysicalDeviceBufferDeviceAddressFeatures*)(uintptr_t)target)->bufferDeviceAddressCaptureReplay;
        MEMORY_BASIC_INFORMATION mbi;
        const DWORD wr = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if (!VirtualQuery(f, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mbi.Protect & wr)) {
            char w[200];
            snprintf(w, sizeof(w), "structure type %d before the features is not known and the host's features are not writable: left as it is", unknown_type);
            dev_plain(w);
            return next(pd, ci, a, out);
        }
        const VkBool32 old = *f;
        *f = VK_TRUE;
        r = next(pd, ci, a, out);
        *f = old;
        if (r == VK_SUCCESS) {
            dev_ready(*out, 2);
            return r;
        }
    } else {
        if (prev->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES)
            ((VkPhysicalDeviceVulkan12Features*)prev)->bufferDeviceAddressCaptureReplay = VK_TRUE;
        else
            ((VkPhysicalDeviceBufferDeviceAddressFeatures*)prev)->bufferDeviceAddressCaptureReplay = VK_TRUE;
        r = next(pd, &dci, a, out);
        if (r == VK_SUCCESS) {
            dev_ready(*out, 1);
            return r;
        }
    }
    const VkResult r2 = next(pd, ci, a, out);
    char w[200];
    if (r2 == VK_SUCCESS) {
        snprintf(w, sizeof(w), "the device with captureReplay failed (VkResult %d) and was made without it: off for this run", (int)r);
        dev_plain(w);
    } else {
        /* Not ours: the host tries again (gpu.cpp:4914) and the hook does too. */
        snprintf(w, sizeof(w), "a device failed with captureReplay (%d) and without (%d): waiting for the host's next try", (int)r, (int)r2);
        AcquireSRWLockExclusive(&g_lock);
        set_why(g_dev_why, sizeof(g_dev_why), w);
        ReleaseSRWLockExclusive(&g_lock);
    }
    return r2;
}

/* ---- vkCreateBuffer / vkAllocateMemory / vkGetBufferDeviceAddress ---- */

static int is_shader_data(const VkBufferCreateInfo* ci) {
    return ci && ci->sType == VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO && ci->pNext == NULL && ci->flags == 0 && ci->size == HT_SD_BYTES &&
           ci->usage == HT_SD_USAGE && ci->sharingMode == VK_SHARING_MODE_EXCLUSIVE;
}

static VkResult VKAPI_CALL hk_create_buffer(VkDevice d, const VkBufferCreateInfo* ci, const VkAllocationCallbacks* a, VkBuffer* out) {
    const PFN_vkCreateBuffer next = NEXT(H_CREATE_BUFFER, PFN_vkCreateBuffer);
    if (g_dev_state != DEV_PINNING || !g_enabled || d != g_device || !out || !is_shader_data(ci)) return next(d, ci, a, out);
    AcquireSRWLockExclusive(&g_lock);
    const int k = g_nmatch < HT_PIN_MAX ? (int)g_nmatch : -1;
    PinRec rec;
    memset(&rec, 0, sizeof(rec));
    if (k >= 0) {
        rec = g_saved[k];
        if (rec.valid && (g_slot[k].clash = clash_locked(k, &rec)) != 0) rec.valid = 0;
        InterlockedIncrement(&g_nmatch);
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (k < 0) return next(d, ci, a, out);

    VkBufferCreateInfo c = *ci;
    c.flags |= VK_BUFFER_CREATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT;
    VkBufferOpaqueCaptureAddressCreateInfo oc;
    memset(&oc, 0, sizeof(oc));
    oc.sType = VK_STRUCTURE_TYPE_BUFFER_OPAQUE_CAPTURE_ADDRESS_CREATE_INFO;
    oc.opaqueCaptureAddress = rec.buf_cap;
    int mode = rec.valid ? MODE_REPLAY : MODE_FRESH;
    if (rec.valid && rec.buf_cap) c.pNext = &oc;
    VkResult err = VK_SUCCESS;
    VkResult r = next(d, &c, a, out);
    if (r != VK_SUCCESS && c.pNext) {
        err = r;
        c.pNext = NULL;
        mode = MODE_FRESH_RETRY;
        r = next(d, &c, a, out);
    }
    if (r != VK_SUCCESS) {
        if (err == VK_SUCCESS) err = r;
        mode = MODE_PLAIN;
        r = next(d, ci, a, out);
    }
    uint64_t bcap = 0;
    VkMemoryRequirements req;
    memset(&req, 0, sizeof(req));
    if (r == VK_SUCCESS) {
        if (mode != MODE_PLAIN) {
            VkBufferDeviceAddressInfo bi;
            memset(&bi, 0, sizeof(bi));
            bi.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
            bi.buffer = *out;
            bcap = g_get_buf_cap(d, &bi);
        }
        const PFN_vkGetBufferMemoryRequirements gmr = CUR(g_slot_memreq, PFN_vkGetBufferMemoryRequirements);
        if (gmr) gmr(d, *out, &req);
    }
    AcquireSRWLockExclusive(&g_lock);
    PinSlot* s = &g_slot[k];
    s->bmode = r == VK_SUCCESS ? mode : MODE_PLAIN;
    s->berr = err;
    if (r == VK_SUCCESS) {
        s->buffer = *out;
        s->buf_cap = bcap;
        s->req_size = req.size;
        s->req_bits = req.memoryTypeBits;
        g_watch[k] = *out;
    }
    s->same = -1;
    ReleaseSRWLockExclusive(&g_lock);
    t_pending = (r == VK_SUCCESS && mode != MODE_PLAIN) ? k + 1 : 0;
    return r;
}

static VkResult VKAPI_CALL hk_allocate_memory(VkDevice d, const VkMemoryAllocateInfo* ai, const VkAllocationCallbacks* a, VkDeviceMemory* out) {
    const PFN_vkAllocateMemory next = NEXT(H_ALLOCATE_MEMORY, PFN_vkAllocateMemory);
    const int k1 = t_pending;
    if (!k1) return next(d, ai, a, out);
    if (!ai || !out || d != g_device) return next(d, ai, a, out); /* another device's: the pending one stays */
    const VkMemoryAllocateFlagsInfo* fi = (const VkMemoryAllocateFlagsInfo*)ai->pNext;
    const int k = k1 - 1;
    PinRec rec;
    uint64_t req_size;
    uint32_t req_bits;
    int bmode, clash;
    AcquireSRWLockShared(&g_lock);
    rec = g_saved[k];
    req_size = g_slot[k].req_size;
    req_bits = g_slot[k].req_bits;
    bmode = g_slot[k].bmode;
    clash = rec.valid ? clash_locked(k, &rec) : 0; /* again: another thread's slot may have been made since */
    ReleaseSRWLockShared(&g_lock);
    const int shape = fi && fi->sType == VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO && fi->pNext == NULL &&
                      fi->flags == VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT && (req_size ? ai->allocationSize == req_size : ai->allocationSize >= HT_SD_BYTES) &&
                      ai->memoryTypeIndex < 32 && (!req_bits || (req_bits & (1u << ai->memoryTypeIndex)));
    if (!shape) return next(d, ai, a, out); /* not that buffer's memory: wait for it */
    t_pending = 0; /* the buffer has the capture-replay flag: its memory gets it too, setting or not */

    VkMemoryAllocateFlagsInfo f = *fi;
    f.flags |= VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT;
    VkMemoryOpaqueCaptureAddressAllocateInfo oc;
    memset(&oc, 0, sizeof(oc));
    oc.sType = VK_STRUCTURE_TYPE_MEMORY_OPAQUE_CAPTURE_ADDRESS_ALLOCATE_INFO;
    oc.opaqueCaptureAddress = rec.mem_cap;
    const int replay = rec.valid && rec.mem_cap && bmode == MODE_REPLAY && !clash && rec.size == ai->allocationSize && rec.type == ai->memoryTypeIndex;
    if (replay) f.pNext = &oc;
    VkMemoryAllocateInfo m = *ai;
    m.pNext = &f;
    int mode = replay ? MODE_REPLAY : MODE_FRESH;
    VkResult err = VK_SUCCESS;
    VkResult r = next(d, &m, a, out);
    if (r != VK_SUCCESS && replay) {
        err = r;
        f.pNext = NULL;
        mode = MODE_FRESH_RETRY;
        r = next(d, &m, a, out);
    }
    if (r != VK_SUCCESS) {
        if (err == VK_SUCCESS) err = r;
        mode = MODE_PLAIN;
        r = next(d, ai, a, out);
    }
    uint64_t mcap = 0;
    if (r == VK_SUCCESS && mode != MODE_PLAIN) {
        VkDeviceMemoryOpaqueCaptureAddressInfo mi;
        memset(&mi, 0, sizeof(mi));
        mi.sType = VK_STRUCTURE_TYPE_DEVICE_MEMORY_OPAQUE_CAPTURE_ADDRESS_INFO;
        mi.memory = *out;
        mcap = g_get_mem_cap(d, &mi);
    }
    AcquireSRWLockExclusive(&g_lock);
    PinSlot* s = &g_slot[k];
    s->mmode = r == VK_SUCCESS ? mode : MODE_PLAIN;
    s->merr = err;
    if (clash && !s->clash) s->clash = clash;
    if (r == VK_SUCCESS) {
        s->memory = *out;
        s->mem_cap = mcap;
        s->size = ai->allocationSize;
        s->type = ai->memoryTypeIndex;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return r;
}

static void on_address(int k, VkDeviceAddress addr) {
    int save = 0;
    AcquireSRWLockExclusive(&g_lock);
    PinSlot* s = &g_slot[k];
    if (!s->addr_seen) {
        s->addr_seen = 1;
        s->addr = addr;
        const int captured = s->bmode != MODE_NONE && s->bmode != MODE_PLAIN && s->mmode != MODE_NONE && s->mmode != MODE_PLAIN && addr;
        for (int j = 0; j < HT_PIN_MAX && !s->alias; ++j)
            if (j != k && g_slot[j].addr_seen && overlaps(addr, HT_SD_BYTES, g_slot[j].addr, HT_SD_BYTES)) s->alias = j + 1;
        if (captured && !s->alias) {
            PinRec* r = &g_saved[k];
            if (r->valid) s->same = r->addr == addr;
            PinRec nr;
            nr.valid = 1;
            nr.size = s->size;
            nr.type = s->type;
            nr.buf_cap = s->buf_cap;
            nr.mem_cap = s->mem_cap;
            nr.addr = addr;
            nr.range = addr >> 32;
            if (!r->valid || r->size != nr.size || r->type != nr.type || r->buf_cap != nr.buf_cap || r->mem_cap != nr.mem_cap || r->addr != nr.addr ||
                r->range != nr.range) {
                *r = nr;
                save = g_key.ok;
            }
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (save) file_save();
}

static VkDeviceAddress VKAPI_CALL hk_get_bda(VkDevice d, const VkBufferDeviceAddressInfo* info) {
    const VkDeviceAddress addr = NEXT(H_GET_BDA, PFN_vkGetBufferDeviceAddress)(d, info);
    const LONG n = g_nmatch;
    if (n && info && info->buffer && d == g_device)
        for (int k = 0; k < n && k < HT_PIN_MAX; ++k)
            if (g_watch[k] == info->buffer) {
                on_address(k, addr);
                break;
            }
    return addr;
}

/* ---- the API ---- */

int ht_vkpin_host_is_oc1(void) { return ht_host_is_oc1() ? 1 : 0; }

void ht_vkpin_set_enabled(int enabled) { InterlockedExchange(&g_enabled, enabled ? 1 : 0); }

int ht_vkpin_install(const wchar_t* plugin_dir, int enabled) {
    if (g_installed) return 1;
    InterlockedExchange(&g_enabled, enabled ? 1 : 0);
    if (!enabled) {
        set_why(g_why, sizeof(g_why), "off (switched off by the plugin): nothing installed");
        return 0;
    }
    if (ht_vkpin_host_is_oc1()) {
        set_why(g_why, sizeof(g_why), "stood down: this bbhost build keeps the shader data address itself (OC1)");
        return 0;
    }
    if (!plugin_dir || !plugin_dir[0]) {
        set_why(g_why, sizeof(g_why), "not installed: no plugin folder given");
        return -1;
    }
    const size_t dl = wcslen(plugin_dir);
    if (dl + 2 + wcslen(HT_PIN_FILE) >= sizeof(g_path) / sizeof(g_path[0])) {
        set_why(g_why, sizeof(g_why), "not installed: the plugin folder's path is too long");
        return -1;
    }
    wchar_t mname[64];
    _snwprintf_s(mname, 64, _TRUNCATE, L"Local\\HT_vkpin_%lu", GetCurrentProcessId());
    HANDLE m = CreateMutexW(NULL, FALSE, mname);
    if (!m) {
        set_why(g_why, sizeof(g_why), "not installed: no process marker");
        return -1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(m);
        set_why(g_why, sizeof(g_why), "stood down: another HT module holds the pin in this process");
        return 0;
    }
    PFN_vkVoidFunction* slots[H_N];
    for (int i = 0; i < H_N; ++i) slots[i] = iat_slot(g_hooks[i].name);
    g_slot_features2 = iat_slot("vkGetPhysicalDeviceFeatures2");
    g_slot_props = iat_slot("vkGetPhysicalDeviceProperties");
    g_slot_gdpa = iat_slot("vkGetDeviceProcAddr");
    g_slot_memreq = iat_slot("vkGetBufferMemoryRequirements");
    for (int i = 0; i < H_N; ++i)
        if (!slots[i] || !*slots[i]) {
            char w[160];
            snprintf(w, sizeof(w), "not installed: the host exe has no vulkan-1.dll import of %s", g_hooks[i].name);
            set_why(g_why, sizeof(g_why), w);
            CloseHandle(m);
            return -1;
        }
    if (!g_slot_features2 || !g_slot_props || !g_slot_gdpa) {
        set_why(g_why, sizeof(g_why), "not installed: the host exe lacks vkGetPhysicalDeviceFeatures2 / Properties / vkGetDeviceProcAddr imports");
        CloseHandle(m);
        return -1;
    }
    memcpy(g_path, plugin_dir, dl * sizeof(wchar_t));
    size_t pl = dl;
    if (g_path[pl - 1] != L'\\' && g_path[pl - 1] != L'/') g_path[pl++] = L'\\';
    memcpy(g_path + pl, HT_PIN_FILE, (wcslen(HT_PIN_FILE) + 1) * sizeof(wchar_t));
    /* Never unloaded from here on: an entry can never point at unmapped code. */
    HMODULE self = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)g_path, &self);
    for (int i = 0; i < H_N; ++i) {
        g_hooks[i].slot = slots[i];
        g_hooks[i].orig = *slots[i];
    }
    for (int i = 0; i < H_N; ++i) {
        if (!iat_write(slots[i], g_hooks[i].hook)) {
            for (int j = 0; j < i; ++j) {
                iat_write(slots[j], g_hooks[j].orig);
                g_hooks[j].patched = 0;
            }
            set_why(g_why, sizeof(g_why), "not installed: an import entry could not be written");
            CloseHandle(m);
            return -2;
        }
        g_hooks[i].patched = 1;
    }
    g_singleton = m;
    InterlockedExchange(&g_installed, 1);
    set_why(g_why, sizeof(g_why), "on (bbhost.exe imports vkCreateDevice vkCreateBuffer vkAllocateMemory vkGetBufferDeviceAddress)");
    return 1;
}

void ht_vkpin_uninstall(void) {
    if (!g_installed) return;
    int left = 0;
    for (int i = 0; i < H_N; ++i) {
        if (!g_hooks[i].patched) continue;
        if (*(PFN_vkVoidFunction volatile*)g_hooks[i].slot == g_hooks[i].hook) {
            if (iat_write(g_hooks[i].slot, g_hooks[i].orig)) g_hooks[i].patched = 0;
            else ++left;
        } else {
            ++left; /* patched again after us: theirs chains to us, so it stays (the module is pinned) */
        }
    }
    InterlockedExchange(&g_installed, 0);
    if (g_singleton) {
        CloseHandle(g_singleton);
        g_singleton = NULL;
    }
    char w[160];
    if (left) snprintf(w, sizeof(w), "uninstalled (%d import entries left as they are: patched again by another tool)", left);
    else snprintf(w, sizeof(w), "uninstalled (import entries restored)");
    set_why(g_why, sizeof(g_why), w);
}

int ht_vkpin_status(char* buf, size_t n) {
    if (!buf || !n) return (int)g_nmatch;
    AcquireSRWLockShared(&g_lock);
    int k = 0, len;
    const int nm = (int)g_nmatch;
    len = snprintf(buf, n, "ht_vkpin: %s; %s", g_why, g_enabled ? "setting on" : "setting off");
    if (g_supported >= 0 && len > 0 && (size_t)len < n)
        len += snprintf(buf + len, n - (size_t)len, "; GPU %04x:%04x driver 0x%08x captureReplay %s%s", g_key.vendor, g_key.device, g_key.driver,
                        g_supported ? "supported" : "not supported", g_forced_unsupported ? " (forced)" : "");
    if (g_dev_why[0] && len > 0 && (size_t)len < n) len += snprintf(buf + len, n - (size_t)len, "; %s", g_dev_why);
    if (g_dev_state == DEV_PINNING && len > 0 && (size_t)len < n)
        len += snprintf(buf + len, n - (size_t)len, "; file %s%s", kFileName[g_file_state],
                        g_save_state == 1 ? ", saved" : g_save_state < 0 ? ", SAVE FAILED" : "");
    if (len > 0 && (size_t)len < n) len += snprintf(buf + len, n - (size_t)len, "; shader data buffers matched %d", nm);
    for (k = 0; k < nm && k < HT_PIN_MAX && len > 0 && (size_t)len < n; ++k) {
        const PinSlot* s = &g_slot[k];
        len += snprintf(buf + len, n - (size_t)len, " | k%d buffer %s memory %s address 0x%016llx%s", k, kModeName[s->bmode], kModeName[s->mmode],
                        (unsigned long long)s->addr, !s->addr_seen ? " (not read yet)" : s->same == 1 ? " = saved" : s->same == 0 ? " != saved (record replaced)" : "");
        if ((s->berr != VK_SUCCESS || s->merr != VK_SUCCESS) && len > 0 && (size_t)len < n)
            len += snprintf(buf + len, n - (size_t)len, " (VkResult buffer %d memory %d)", (int)s->berr, (int)s->merr);
        if (s->clash && len > 0 && (size_t)len < n)
            len += snprintf(buf + len, n - (size_t)len, " (saved record not replayed: it overlaps k%d)", s->clash - 1);
        if (s->alias && len > 0 && (size_t)len < n)
            len += snprintf(buf + len, n - (size_t)len, " (ALIAS: same address as k%d, not saved)", s->alias - 1);
        if (g_file_own[k][0] && len > 0 && (size_t)len < n) len += snprintf(buf + len, n - (size_t)len, " owner %s", g_file_own[k]);
    }
    ReleaseSRWLockShared(&g_lock);
    return nm;
}


int ht_vkpin_slot_addresses(unsigned long long* out, int max) {
    AcquireSRWLockShared(&g_lock);
    const int nm = (int)g_nmatch;
    for (int k = 0; out && k < max && k < HT_PIN_MAX; ++k) out[k] = k < nm && g_slot[k].addr_seen ? g_slot[k].addr : 0;
    ReleaseSRWLockShared(&g_lock);
    return nm;
}

int ht_vkpin_note_owner(int k, const char* tag) {
    int save = 0, changed = 0;
    if (k < 0 || k >= HT_PIN_MAX || !tag || !own_ok(tag, strlen(tag))) return 0;
    AcquireSRWLockExclusive(&g_lock);
    if (g_dev_state == DEV_PINNING && g_slot[k].addr_seen) memcpy(g_run_own[k], tag, strlen(tag) + 1);
    if (g_dev_state == DEV_PINNING && g_slot[k].addr_seen && strcmp(g_file_own[k], tag) != 0) {
        if (g_prev_own[k][0] && strcmp(g_prev_own[k], tag) != 0 && !g_order_changed) changed = g_order_changed = 1;
        memcpy(g_file_own[k], tag, strlen(tag) + 1);
        save = g_key.ok;
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (save) file_save();
    return changed;
}

size_t ht_vkpin_order_text(char* buf, size_t n) {
    int len = 0;
    if (!buf || !n) return 0;
    buf[0] = 0;
    AcquireSRWLockShared(&g_lock);
    for (int k = 0; k < HT_PIN_MAX && len >= 0 && (size_t)len < n; ++k)
        if (g_run_own[k][0]) { /* this run's owners; the file's where it had another */
            const int was = g_prev_own[k][0] && strcmp(g_prev_own[k], g_run_own[k]) != 0;
            len += snprintf(buf + len, n - (size_t)len, "%sk%d %s%s%s%s", len ? ", " : "", k, g_run_own[k], was ? " (was " : "", was ? g_prev_own[k] : "",
                            was ? ")" : "");
        }
    ReleaseSRWLockShared(&g_lock);
    return len < 0 ? 0 : (size_t)len < n ? (size_t)len : n - 1;
}

int ht_vkpin_installed(void) { return g_installed ? 1 : 0; }
