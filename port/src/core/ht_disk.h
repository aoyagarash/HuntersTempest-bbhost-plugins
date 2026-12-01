#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include "htwet_layer.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct DiskDevice DiskDevice;
VkResult disk_device_create(VkInstance inst, PFN_vkGetInstanceProcAddr gi,
                            VkPhysicalDevice phys, PFN_vkCreateDevice create,
                            const VkDeviceCreateInfo *ci,
                            const VkAllocationCallbacks *alloc, VkDevice *out,
                            int *enabled);
DiskDevice *disk_open(VkDevice dev, PFN_vkGetDeviceProcAddr gd,
                      const wchar_t *dir);
int disk_first_batch(const DiskDevice *dc);
void disk_close(DiskDevice *dc);
int disk_address(DiskDevice *dc, VkDeviceSize size, uint64_t *buffer,
                 uint64_t *memory);
void disk_save_address(DiskDevice *dc, VkDeviceSize size, VkBuffer buf,
                       VkDeviceMemory mem);
int disk_pipe(DiskDevice *dc, PFN_vkCreateGraphicsPipelines create,
              const VkGraphicsPipelineCreateInfo *ci, VkPipeline *pipeline,
              VkResult *result);
int ht_disk_pipe(VkDevice dev, PFN_vkCreateGraphicsPipelines create,
                 const VkGraphicsPipelineCreateInfo *ci, VkPipeline *pipeline,
                 VkResult *result);
#ifdef __cplusplus
}
#endif
