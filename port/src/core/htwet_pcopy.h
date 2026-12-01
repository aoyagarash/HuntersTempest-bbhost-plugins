/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_pcopy.h - w006: a deep copy of one VkGraphicsPipelineCreateInfo (the background compile needs it after the app's call
 * returned). One heap block; every pointer of the copy points into it. Only structures the copy knows are taken (the ones
 * shadPS4 bbc020e5 / Lantern pass: dynamic rendering + AMD sample counts, vertex divisors, provoking vertex, depth clip state /
 * control, line state, subgroup size, colour write enable, tessellation domain origin, robustness, flags2); anything else ->
 * NULL with the sType in why (the caller then makes that pipeline at once, w005's way). A render pass handle is refused too
 * (its lifetime is not watched). Pointers that Vulkan ignores (dynamic viewports / scissors, tessellation without its stages,
 * the fragment states under a static rasterizer discard) are not read and set NULL. A creation feedback struct of the app is
 * dropped from the copy. Handles (layout, modules) are copied by value. */
#pragma once
#include <stdint.h>
#include "htwet_layer.h"

typedef struct HtPCopy {
    VkGraphicsPipelineCreateInfo ci; /* the copy; ci.pStages points at stages */
    VkPipelineShaderStageCreateInfo* stages;
    uint32_t nstages;
    size_t bytes;
} HtPCopy;

HtPCopy* pcopy_make(const VkGraphicsPipelineCreateInfo* src, char* why, int wn);
void pcopy_free(HtPCopy* c);
