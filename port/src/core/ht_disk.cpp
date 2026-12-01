#define WIN32_LEAN_AND_MEAN /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#define NOMINMAX
#include "ht_disk.h"
#include <windows.h>
extern "C" {
#include "htwet_log.h"
}
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
namespace fs = std::filesystem;
using Key = VkPipelineBinaryKeyKHR;
using Bytes = std::vector<unsigned char>;
static constexpr size_t limit = 64u << 20;
static Key key_init() { return {VK_STRUCTURE_TYPE_PIPELINE_BINARY_KEY_KHR}; }
// 2.0.0: no C++ exception on the ordinary "not available" paths of this file (the port's rule: no exception inside the
// emulator's process, htwet_ui.c / htwet_top.c headers). Each place that threw before now returns the same fallback the
// catch gave (disk cache off, or the app's own create info); the try / catch blocks stay as a last net.
static std::wstring hexkey(const Key &key) {
  std::wstring value;
  if (!key.keySize || key.keySize > sizeof(key.key))
    return value; // empty = invalid driver key (was: throw)
  for (uint32_t i = 0; i < key.keySize; i++) {
    value += L"0123456789abcdef"[key.key[i] >> 4];
    value += L"0123456789abcdef"[key.key[i] & 15];
  }
  return value;
}
// Clone only the prefix before the replaced feature or flags structure. Unknown
// chains use the ordinary path.
struct Prefix {
  struct Node {
    alignas(16) unsigned char bytes[384];
  };
  std::array<Node, 16> nodes;
  const void *copy(const void *head, const void *until, const void *tail) {
    const auto *s = static_cast<const VkBaseInStructure *>(head);
    size_t n = 0;
    while (s && s != until && n < nodes.size()) {
      size_t sz = 0;
#define STRUCT(type, tag)                                                      \
  case VK_STRUCTURE_TYPE_##tag:                                                \
    sz = sizeof(type);                                                         \
    break
      switch (s->sType) {
        STRUCT(VkPhysicalDeviceFeatures2, PHYSICAL_DEVICE_FEATURES_2);
        STRUCT(VkPhysicalDeviceVulkan11Features,
               PHYSICAL_DEVICE_VULKAN_1_1_FEATURES);
        STRUCT(VkPhysicalDeviceVulkan12Features,
               PHYSICAL_DEVICE_VULKAN_1_2_FEATURES);
        STRUCT(VkPhysicalDeviceVulkan13Features,
               PHYSICAL_DEVICE_VULKAN_1_3_FEATURES);
        STRUCT(VkPipelineRenderingCreateInfo, PIPELINE_RENDERING_CREATE_INFO);
        STRUCT(VkPipelineRobustnessCreateInfoEXT,
               PIPELINE_ROBUSTNESS_CREATE_INFO_EXT);
        STRUCT(VkAttachmentSampleCountInfoAMD,
               ATTACHMENT_SAMPLE_COUNT_INFO_AMD);
      default:
        return nullptr;
      }
#undef STRUCT
      if (sz > sizeof(Node))
        return nullptr;
      memcpy(nodes[n++].bytes, s, sz);
      s = s->pNext;
    }
    if (s != until)
      return nullptr;
    while (n) {
      auto *p = reinterpret_cast<VkBaseInStructure *>(nodes[--n].bytes);
      p->pNext = (const VkBaseInStructure *)tail;
      tail = p;
    }
    return tail;
  }
};
static const VkBaseInStructure *find(const void *head, VkStructureType id) {
  for (auto *s = (const VkBaseInStructure *)head; s; s = s->pNext)
    if (s->sType == id)
      return s;
  return nullptr;
}
extern "C" VkResult disk_device_create(
    VkInstance inst, PFN_vkGetInstanceProcAddr gi, VkPhysicalDevice phys,
    PFN_vkCreateDevice create, const VkDeviceCreateInfo *ci,
    const VkAllocationCallbacks *alloc, VkDevice *out, int *enabled) {
  *enabled = 0;
  try {
    auto features = (PFN_vkGetPhysicalDeviceFeatures2)gi(
        inst, "vkGetPhysicalDeviceFeatures2");
    auto enumerate = (PFN_vkEnumerateDeviceExtensionProperties)gi(
        inst, "vkEnumerateDeviceExtensionProperties");
    const auto *base = (const VkPhysicalDeviceVulkan12Features *)find(
        ci->pNext, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES);
    const auto *legacy =
        (const VkPhysicalDeviceBufferDeviceAddressFeatures *)find(
            ci->pNext,
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES);
    if (!features || !enumerate || (!base && !legacy) ||
        !(base ? base->bufferDeviceAddress : legacy->bufferDeviceAddress))
      return create(phys, ci, alloc, out); // was: throw 0
    uint32_t count = 0;
    if (enumerate(phys, nullptr, &count, nullptr) != VK_SUCCESS)
      return create(phys, ci, alloc, out); // was: throw 0
    std::vector<VkExtensionProperties> ext(count);
    if (enumerate(phys, nullptr, &count, ext.data()) != VK_SUCCESS)
      return create(phys, ci, alloc, out); // was: throw 0
    std::vector<const char *> names;
    for (uint32_t i = 0; i < ci->enabledExtensionCount; i++)
      names.push_back(ci->ppEnabledExtensionNames[i]);
    auto enable = [&](const char *name) {
      if (std::none_of(ext.begin(), ext.end(),
                       [&](auto &x) { return !strcmp(x.extensionName, name); }))
        return false; // was: throw 0
      if (std::none_of(names.begin(), names.end(),
                       [&](auto x) { return !strcmp(x, name); }))
        names.push_back(name);
      return true;
    };
    if (!enable(VK_KHR_MAINTENANCE_5_EXTENSION_NAME) ||
        !enable(VK_KHR_PIPELINE_BINARY_EXTENSION_NAME))
      return create(phys, ci, alloc, out); // a GPU / driver without them
    // keeps the original device and no disk cache, as before
    VkPhysicalDevicePipelineBinaryFeaturesKHR bin{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_BINARY_FEATURES_KHR};
    VkPhysicalDeviceMaintenance5FeaturesKHR maint{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_5_FEATURES_KHR, &bin};
    VkPhysicalDeviceBufferDeviceAddressFeatures addr{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES,
        &maint};
    VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
                                &addr};
    features(phys, &f);
    if (!bin.pipelineBinaries || !addr.bufferDeviceAddressCaptureReplay ||
        !maint.maintenance5)
      return create(phys, ci, alloc, out); // was: throw 0
    VkPhysicalDeviceVulkan12Features b{};
    VkPhysicalDeviceBufferDeviceAddressFeatures l{};
    if (base) {
      b = *base;
      b.bufferDeviceAddressCaptureReplay = VK_TRUE;
    } else {
      l = *legacy;
      l.bufferDeviceAddressCaptureReplay = VK_TRUE;
    }
    Prefix prefix;
    const void *chain =
        prefix.copy(ci->pNext, base ? (const void *)base : legacy,
                    base ? (const void *)&b : &l);
    if (!chain)
      return create(phys, ci, alloc, out); // was: throw 0
    auto *m = (const VkPhysicalDeviceMaintenance5FeaturesKHR *)find(
        chain, maint.sType);
    auto *v14 = (const VkPhysicalDeviceVulkan14Features *)find(
        chain, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES);
    if ((m && !m->maintenance5) || (v14 && !v14->maintenance5))
      return create(phys, ci, alloc, out); // was: throw 0
    if (!m && !v14) {
      maint.pNext = const_cast<void *>(chain);
      chain = &maint;
    }
    auto *old = (const VkPhysicalDevicePipelineBinaryFeaturesKHR *)find(
        chain, bin.sType);
    if (old && !old->pipelineBinaries)
      return create(phys, ci, alloc, out); // was: throw 0
    if (!old) {
      bin.pNext = const_cast<void *>(chain);
      chain = &bin;
    }
    auto local = *ci;
    local.pNext = chain;
    local.enabledExtensionCount = (uint32_t)names.size();
    local.ppEnabledExtensionNames = names.data();
    VkResult r = create(phys, &local, alloc, out);
    if (r == VK_SUCCESS) {
      *enabled = 1;
      return r;
    }
    if (r == VK_ERROR_DEVICE_LOST)
      return r;
    htlog_printf("[disk] optional device features declined (%d), using "
                 "original settings",
                 r);
  } catch (...) {
  }
  return create(phys, ci, alloc, out);
}
struct DiskDevice {
  VkDevice dev;
  ULONGLONG startupEnd = 0;
  fs::path dir;
  PFN_vkCreatePipelineBinariesKHR make;
  PFN_vkDestroyPipelineBinaryKHR destroy;
  PFN_vkGetPipelineBinaryDataKHR data;
  PFN_vkGetPipelineKeyKHR key;
  PFN_vkReleaseCapturedPipelineDataKHR release;
  PFN_vkGetBufferOpaqueCaptureAddress baddr;
  PFN_vkGetDeviceMemoryOpaqueCaptureAddress maddr;
};
// A downstream graphics mod may transform a pipeline after its key is
// requested.
// 2.0.0: false (no disk cache) where it threw before; the digest and so the folder name are unchanged
static bool proxy_profile(const fs::path &dir, std::wstring &out) {
  uint64_t digest = 14695981039346656037ull;
  std::array<char, 32768> buf;
  for (const auto *filename : {L"vulkan-1.dll", L"BBsuite.ini"}) {
    auto path = dir / filename;
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    if (ec)
      return false;
    digest = (digest ^ uint64_t(exists)) * 1099511628211ull;
    if (!exists)
      continue;
    std::ifstream f(path, std::ios::binary);
    if (!f)
      return false; // graphics profile inaccessible
    while (f) {
      f.read(buf.data(), buf.size());
      for (std::streamsize i = 0; i < f.gcount(); ++i)
        digest = (digest ^ static_cast<unsigned char>(buf[(size_t)i])) *
                 1099511628211ull;
    }
    if (!f.eof())
      return false; // graphics profile read failed
  }
  out = std::to_wstring(digest);
  return true;
}
extern "C" DiskDevice *disk_open(VkDevice dev, PFN_vkGetDeviceProcAddr gd,
                                 const wchar_t *dir) {
  try {
    auto d = std::make_unique<DiskDevice>();
    d->dev = dev;
#define FN(dst, name)                                                          \
  d->dst = (PFN_##name)gd(dev, #name);                                         \
  if (!d->dst)                                                                 \
  return nullptr
    FN(make, vkCreatePipelineBinariesKHR);
    FN(destroy, vkDestroyPipelineBinaryKHR);
    FN(data, vkGetPipelineBinaryDataKHR);
    FN(key, vkGetPipelineKeyKHR);
    FN(release, vkReleaseCapturedPipelineDataKHR);
    FN(baddr, vkGetBufferOpaqueCaptureAddress);
    FN(maddr, vkGetDeviceMemoryOpaqueCaptureAddress);
#undef FN
    Key g = key_init();
    if (d->key(dev, nullptr, &g) != VK_SUCCESS)
      return nullptr;
    const std::wstring gkey = hexkey(g);
    std::wstring profile;
    if (gkey.empty() || !proxy_profile(dir, profile))
      return nullptr; // was: an exception, caught below
    d->dir = fs::path(dir) / L"htwet_cache" / L"binary-v1" / gkey / profile;
    std::error_code ec;
    fs::create_directories(d->dir, ec);
    if (ec)
      return nullptr; // e.g. a read-only game folder (was: an exception)
    bool hasBinaries = false;
    for (fs::directory_iterator it(d->dir, ec), end; !ec && it != end;
         it.increment(ec)) {
      if (it->path().extension() == L".bin") {
        hasBinaries = true;
        break;
      }
    }
    if (ec)
      return nullptr;
    if (!hasBinaries)
      d->startupEnd = GetTickCount64() + 300000;

    htlog_printf("[disk] local pipeline binaries enabled");
    return d.release();
  } catch (...) {
    return nullptr;
  }
}
extern "C" int disk_first_batch(const DiskDevice *d) {
  return d && d->startupEnd && GetTickCount64() < d->startupEnd;
}
extern "C" void disk_close(DiskDevice *d) { delete d; }
static uint64_t checksum(const void *data, size_t n) {
  uint64_t h = 14695981039346656037ull;
  for (auto p = (const unsigned char *)data; n--;) {
    h ^= *p++;
    h *= 1099511628211ull;
  }
  return h;
}
static Bytes readfile(const fs::path &p) {
  std::ifstream in(p, std::ios::binary | std::ios::ate);
  if (!in)
    return {};
  auto n = (std::streamoff)in.tellg();
  if (n < 8 || n > (std::streamoff)limit)
    return {};
  in.seekg(0);
  uint64_t h = 0;
  in.read((char *)&h, 8);
  Bytes b((size_t)n - 8);
  if (!in.read((char *)b.data(), b.size()) || checksum(b.data(), b.size()) != h)
    return {};
  return b;
}
static bool writefile(const fs::path &path, const Bytes &bytes) {
  if (bytes.size() > limit - 8)
    return false;
  auto temp = path.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) +
              L"." + std::to_wstring(GetCurrentThreadId()) + L".tmp";
  auto h = checksum(bytes.data(), bytes.size());
  std::ofstream f(temp, std::ios::binary | std::ios::trunc);
  if (!f)
    return false;
  f.write((const char *)&h, 8);
  f.write((const char *)bytes.data(), bytes.size());
  f.close();
  if (f && MoveFileExW(temp.c_str(), path.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    return true;
  DeleteFileW(temp.c_str());
  return false;
}
extern "C" int disk_address(DiskDevice *d, VkDeviceSize size, uint64_t *buf,
                            uint64_t *mem) {
  *buf = *mem = 0;
  if (!d)
    return 0;
  try {
    auto b = readfile(d->dir / (L"buffer-" + std::to_wstring(size) + L".addr"));
    if (b.size() == 16) {
      memcpy(buf, b.data(), 8);
      memcpy(mem, b.data() + 8, 8);
    }
    return 1;
  } catch (...) {
    return 0;
  }
}
extern "C" void disk_save_address(DiskDevice *d, VkDeviceSize size,
                                  VkBuffer buf, VkDeviceMemory mem) {
  try {
    VkBufferDeviceAddressInfo bi{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
                                 nullptr, buf};
    VkDeviceMemoryOpaqueCaptureAddressInfo mi{
        VK_STRUCTURE_TYPE_DEVICE_MEMORY_OPAQUE_CAPTURE_ADDRESS_INFO, nullptr,
        mem};
    uint64_t a = d->baddr(d->dev, &bi), m = d->maddr(d->dev, &mi);
    Bytes bytes(16);
    memcpy(bytes.data(), &a, 8);
    memcpy(bytes.data() + 8, &m, 8);
    writefile(d->dir / (L"buffer-" + std::to_wstring(size) + L".addr"), bytes);
  } catch (...) {
  }
}
namespace {
struct Handles {
  DiskDevice &d;
  std::array<VkPipelineBinaryKHR, 32> list{};
  VkPipelineBinaryHandlesInfoKHR info{
      VK_STRUCTURE_TYPE_PIPELINE_BINARY_HANDLES_INFO_KHR};
  explicit Handles(DiskDevice &device) : d(device) {}
  ~Handles() {
    for (auto h : list)
      if (h)
        d.destroy(d.dev, h, nullptr);
  }
};
bool append(Bytes &b, const void *p, size_t n) {
  if (n > limit - 8 || b.size() > limit - 8 - n)
    return false; // pipeline binary too large (was: throw)
  const auto *bytes = (const unsigned char *)p;
  b.insert(b.end(), bytes, bytes + n);
  return true;
}
bool unpack(const Bytes &b, std::vector<Key> &keys,
            std::vector<VkPipelineBinaryDataKHR> &data) {
  size_t at = 0;
  auto take = [&](void *dst, size_t n) {
    if (n > b.size() - at)
      return false;
    memcpy(dst, b.data() + at, n);
    at += n;
    return true;
  };
  uint32_t count = 0;
  if (!take(&count, 4) || !count || count > 32)
    return false;
  keys.assign(count, key_init());
  data.resize(count);
  for (uint32_t i = 0; i < count; i++) {
    auto &key = keys[i];
    uint32_t size = 0;
    if (!take(&key.keySize, 4) || !key.keySize ||
        key.keySize > sizeof(key.key) || !take(key.key, key.keySize) ||
        !take(&size, 4) || !size || size > b.size() - at)
      return false;
    data[i] = {size, (void *)(b.data() + at)};
    at += size;
  }
  return at == b.size();
}
bool save(DiskDevice &d, VkPipeline pipe, const fs::path &path) {
  VkPipelineBinaryCreateInfoKHR ci{
      VK_STRUCTURE_TYPE_PIPELINE_BINARY_CREATE_INFO_KHR};
  ci.pipeline = pipe;
  Handles handles(d);
  if (d.make(d.dev, &ci, nullptr, &handles.info) != VK_SUCCESS)
    return false;
  uint32_t n = handles.info.pipelineBinaryCount;
  if (!n || n > handles.list.size())
    return false;
  handles.info.pPipelineBinaries = handles.list.data();
  if (d.make(d.dev, &ci, nullptr, &handles.info) != VK_SUCCESS ||
      handles.info.pipelineBinaryCount != n)
    return false;
  Bytes bytes;
  if (!append(bytes, &n, 4))
    return false;
  for (uint32_t i = 0; i < n; i++) {
    VkPipelineBinaryDataInfoKHR di{
        VK_STRUCTURE_TYPE_PIPELINE_BINARY_DATA_INFO_KHR, nullptr,
        handles.list[i]};
    Key key = key_init();
    size_t len = 0;
    if (d.data(d.dev, &di, &key, &len, nullptr) != VK_SUCCESS || !len ||
        len > limit)
      return false;
    Bytes raw(len);
    if (d.data(d.dev, &di, &key, &len, raw.data()) != VK_SUCCESS || !len ||
        len > raw.size() || !key.keySize || key.keySize > sizeof(key.key))
      return false;
    auto size = (uint32_t)len;
    if (!append(bytes, &key.keySize, 4) || !append(bytes, key.key, key.keySize) ||
        !append(bytes, &size, 4) || !append(bytes, raw.data(), size))
      return false;
  }
  return writefile(path, bytes);
}
} // namespace
extern "C" int disk_pipe(DiskDevice *dc, PFN_vkCreateGraphicsPipelines create,
                         const VkGraphicsPipelineCreateInfo *src,
                         VkPipeline *pipe, VkResult *result) {
  if (!dc)
    return 0;
  try {
    auto &d = *dc;
    if (find(src->pNext, VK_STRUCTURE_TYPE_PIPELINE_BINARY_INFO_KHR) ||
        find(src->pNext,
             VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO))
      return 0;
    VkGraphicsPipelineCreateInfo gi = *src;
    Prefix prefix;
    auto *old = (const VkPipelineCreateFlags2CreateInfo *)find(
        gi.pNext, VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO);
    VkPipelineCreateFlags2CreateInfo flags{
        VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO};
    flags.flags = old ? old->flags : gi.flags;
    flags.pNext = old ? old->pNext : gi.pNext;
    if (flags.flags &
        (VK_PIPELINE_CREATE_2_CAPTURE_DATA_BIT_KHR |
         VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT))
      return 0;
    gi.pNext = old ? prefix.copy(gi.pNext, old, &flags) : &flags;
    if (!gi.pNext)
      return 0;
    VkPipelineCreateInfoKHR wrapper{VK_STRUCTURE_TYPE_PIPELINE_CREATE_INFO_KHR,
                                    &gi};
    Key key = key_init();
    if (d.key(d.dev, &wrapper, &key) != VK_SUCCESS)
      return 0;
    const auto id = hexkey(key);
    if (id.empty())
      return 0; // was: an exception, caught below
    auto path = d.dir / (id + L".bin");
    auto bytes = readfile(path);
    std::vector<Key> keys;
    std::vector<VkPipelineBinaryDataKHR> data;
    if (unpack(bytes, keys, data)) {
      VkPipelineBinaryKeysAndDataKHR kd{(uint32_t)keys.size(), keys.data(),
                                        data.data()};
      VkPipelineBinaryCreateInfoKHR ci{
          VK_STRUCTURE_TYPE_PIPELINE_BINARY_CREATE_INFO_KHR};
      ci.pKeysAndDataInfo = &kd;
      Handles handles(d);
      handles.info.pipelineBinaryCount = kd.binaryCount;
      handles.info.pPipelineBinaries = handles.list.data();
      VkResult r = d.make(d.dev, &ci, nullptr, &handles.info);
      if (r == VK_SUCCESS &&
          handles.info.pipelineBinaryCount == kd.binaryCount) {
        VkPipelineBinaryInfoKHR bi{VK_STRUCTURE_TYPE_PIPELINE_BINARY_INFO_KHR,
                                   gi.pNext, kd.binaryCount,
                                   handles.list.data()};
        auto bind = gi;
        bind.pNext = &bi;
        r = create(d.dev, VK_NULL_HANDLE, 1, &bind, nullptr, pipe);
        if (r == VK_SUCCESS) {
          htlog_printf("[disk] restored %ls", id.c_str());
          *result = r;
          return 1;
        }
      }
      if (r == VK_ERROR_DEVICE_LOST) {
        *result = r;
        return 1;
      }
    }
    flags.flags |= VK_PIPELINE_CREATE_2_CAPTURE_DATA_BIT_KHR;
    auto r = create(d.dev, VK_NULL_HANDLE, 1, &gi, nullptr, pipe);
    if (r != VK_SUCCESS) {
      if (r == VK_ERROR_DEVICE_LOST) {
        *result = r;
        return 1;
      }
      return 0;
    }
    bool stored = false;
    try {
      stored = save(d, *pipe, path);
    } catch (...) {
    }
    VkReleaseCapturedPipelineDataInfoKHR ri{
        VK_STRUCTURE_TYPE_RELEASE_CAPTURED_PIPELINE_DATA_INFO_KHR, nullptr,
        *pipe};
    d.release(d.dev, &ri, nullptr);
    htlog_printf("[disk] %s %ls", stored ? "saved" : "could not save",
                 id.c_str());
    *result = r;
    return 1;
  } catch (...) {
    return 0;
  }
}
