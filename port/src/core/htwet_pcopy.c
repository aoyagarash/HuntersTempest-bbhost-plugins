/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_pcopy.c - w006 deep copy of a graphics pipeline create info, see htwet_pcopy.h */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_pcopy.h"

#define PC_ARENA (64u * 1024u)
typedef struct Ar { unsigned char* b; size_t used, cap; int bad; char* why; int wn; } Ar;

static void* al(Ar* a, size_t n, const void* src)
{
    void* p;
    size_t at = (a->used + 15u) & ~(size_t)15u;
    if (a->bad) return NULL;
    if (n == 0) return NULL;
    if (at + n > a->cap) { a->bad = 1; _snprintf_s(a->why, (size_t)a->wn, _TRUNCATE, "the create info is larger than 64 KiB"); return NULL; }
    p = a->b + at;
    a->used = at + n;
    if (src) memcpy(p, src, n); else memset(p, 0, n);
    return p;
}
static void refuse(Ar* a, const char* where, int stype)
{
    if (a->bad) return;
    a->bad = 1;
    _snprintf_s(a->why, (size_t)a->wn, _TRUNCATE, "unknown structure sType %d in the pNext chain of %s", stype, where);
}

/* a pNext chain: only the listed sTypes (with their sizes) are copied; the array members are fixed up by kind */
typedef struct Known { int stype; size_t size; } Known;
static const void* chain(Ar* a, const void* src, const char* where, const Known* ok, int nok, int drop_feedback)
{
    const VkBaseInStructure* s;
    VkBaseOutStructure* head = NULL, *tail = NULL;
    int guard = 0, i;
    for (s = (const VkBaseInStructure*)src; s && guard < 32; s = s->pNext, guard++) {
        VkBaseOutStructure* d;
        size_t sz = 0;
        if (drop_feedback && (int)s->sType == (int)VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO) continue;
        for (i = 0; i < nok; i++)
            if (ok[i].stype == (int)s->sType) { sz = ok[i].size; break; }
        if (!sz) { refuse(a, where, (int)s->sType); return NULL; }
        d = (VkBaseOutStructure*)al(a, sz, s);
        if (!d) return NULL;
        d->pNext = NULL;
        switch ((int)s->sType) {
        case VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO: {
            VkPipelineRenderingCreateInfo* r = (VkPipelineRenderingCreateInfo*)d;
            if (r->colorAttachmentCount && r->pColorAttachmentFormats)
                r->pColorAttachmentFormats = (const VkFormat*)al(a, r->colorAttachmentCount * sizeof(VkFormat), r->pColorAttachmentFormats);
            else r->pColorAttachmentFormats = NULL;
            break;
        }
        case VK_STRUCTURE_TYPE_ATTACHMENT_SAMPLE_COUNT_INFO_AMD: {
            VkAttachmentSampleCountInfoAMD* r = (VkAttachmentSampleCountInfoAMD*)d;
            if (r->colorAttachmentCount && r->pColorAttachmentSamples)
                r->pColorAttachmentSamples =
                    (const VkSampleCountFlagBits*)al(a, r->colorAttachmentCount * sizeof(VkSampleCountFlagBits), r->pColorAttachmentSamples);
            else r->pColorAttachmentSamples = NULL;
            break;
        }
        case VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_DIVISOR_STATE_CREATE_INFO_KHR: {
            VkPipelineVertexInputDivisorStateCreateInfoKHR* r = (VkPipelineVertexInputDivisorStateCreateInfoKHR*)d;
            if (r->vertexBindingDivisorCount && r->pVertexBindingDivisors)
                r->pVertexBindingDivisors = (const VkVertexInputBindingDivisorDescriptionKHR*)al(
                    a, r->vertexBindingDivisorCount * sizeof(VkVertexInputBindingDivisorDescriptionKHR), r->pVertexBindingDivisors);
            else r->pVertexBindingDivisors = NULL;
            break;
        }
        case VK_STRUCTURE_TYPE_PIPELINE_COLOR_WRITE_CREATE_INFO_EXT: {
            VkPipelineColorWriteCreateInfoEXT* r = (VkPipelineColorWriteCreateInfoEXT*)d;
            if (r->attachmentCount && r->pColorWriteEnables)
                r->pColorWriteEnables = (const VkBool32*)al(a, r->attachmentCount * sizeof(VkBool32), r->pColorWriteEnables);
            else r->pColorWriteEnables = NULL;
            break;
        }
        default: break; /* plain structures */
        }
        if (a->bad) return NULL;
        if (tail) tail->pNext = d; else head = d;
        tail = d;
    }
    if (s) { refuse(a, where, -1); return NULL; } /* a chain longer than 32 */
    return head;
}

static const Known K_TOP[] = {{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, sizeof(VkPipelineRenderingCreateInfo)},
                              {VK_STRUCTURE_TYPE_ATTACHMENT_SAMPLE_COUNT_INFO_AMD, sizeof(VkAttachmentSampleCountInfoAMD)},
                              {VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT, sizeof(VkPipelineRobustnessCreateInfoEXT)},
                              {VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO_KHR, sizeof(VkPipelineCreateFlags2CreateInfoKHR)}};
static const Known K_STAGE[] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO,
                                 sizeof(VkPipelineShaderStageRequiredSubgroupSizeCreateInfo)},
                                {VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT, sizeof(VkPipelineRobustnessCreateInfoEXT)}};
static const Known K_VI[] = {{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_DIVISOR_STATE_CREATE_INFO_KHR, sizeof(VkPipelineVertexInputDivisorStateCreateInfoKHR)}};
static const Known K_RS[] = {{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_PROVOKING_VERTEX_STATE_CREATE_INFO_EXT,
                              sizeof(VkPipelineRasterizationProvokingVertexStateCreateInfoEXT)},
                             {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_DEPTH_CLIP_STATE_CREATE_INFO_EXT, sizeof(VkPipelineRasterizationDepthClipStateCreateInfoEXT)},
                             {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_LINE_STATE_CREATE_INFO_KHR, sizeof(VkPipelineRasterizationLineStateCreateInfoKHR)},
                             {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_CONSERVATIVE_STATE_CREATE_INFO_EXT,
                              sizeof(VkPipelineRasterizationConservativeStateCreateInfoEXT)}};
static const Known K_VP[] = {{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_DEPTH_CLIP_CONTROL_CREATE_INFO_EXT, sizeof(VkPipelineViewportDepthClipControlCreateInfoEXT)}};
static const Known K_TS[] = {{VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_DOMAIN_ORIGIN_STATE_CREATE_INFO, sizeof(VkPipelineTessellationDomainOriginStateCreateInfo)}};
static const Known K_CB[] = {{VK_STRUCTURE_TYPE_PIPELINE_COLOR_WRITE_CREATE_INFO_EXT, sizeof(VkPipelineColorWriteCreateInfoEXT)}};
#define NK(x) ((int)(sizeof(x) / sizeof((x)[0])))

static int has_dyn(const VkPipelineDynamicStateCreateInfo* d, VkDynamicState s)
{
    uint32_t i;
    if (!d || !d->pDynamicStates) return 0;
    for (i = 0; i < d->dynamicStateCount && i < 256; i++)
        if (d->pDynamicStates[i] == s) return 1;
    return 0;
}

HtPCopy* pcopy_make(const VkGraphicsPipelineCreateInfo* src, char* why, int wn)
{
    Ar a;
    HtPCopy* c;
    VkGraphicsPipelineCreateInfo* d;
    uint32_t i;
    int tess = 0, discard = 0;
    why[0] = 0;
    if (!src || src->sType != VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "not a graphics pipeline create info"); return NULL; }
    if (src->renderPass != VK_NULL_HANDLE) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "a render pass is used (not dynamic rendering)"); return NULL; }
    if (!src->pStages || src->stageCount == 0 || src->stageCount > 8) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "%u stages", src->stageCount); return NULL; }
    memset(&a, 0, sizeof a);
    a.b = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, PC_ARENA);
    if (!a.b) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "out of memory"); return NULL; }
    a.cap = PC_ARENA;
    a.why = why;
    a.wn = wn;
    c = (HtPCopy*)al(&a, sizeof *c, NULL);
    d = &c->ci;
    *d = *src;
    d->pNext = chain(&a, src->pNext, "the pipeline", K_TOP, NK(K_TOP), 1);
    c->nstages = src->stageCount;
    c->stages = (VkPipelineShaderStageCreateInfo*)al(&a, src->stageCount * sizeof(VkPipelineShaderStageCreateInfo), src->pStages);
    if (c->stages) {
        for (i = 0; i < src->stageCount && !a.bad; i++) {
            VkPipelineShaderStageCreateInfo* st = &c->stages[i];
            const VkPipelineShaderStageCreateInfo* ss = &src->pStages[i];
            if (ss->stage == VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT || ss->stage == VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT) tess = 1;
            st->pNext = chain(&a, ss->pNext, "a shader stage", K_STAGE, NK(K_STAGE), 0);
            if (!ss->module) { refuse(&a, "a stage without a module (module in pNext)", 0); break; }
            st->pName = ss->pName ? (const char*)al(&a, strnlen(ss->pName, 255) + 1, ss->pName) : NULL;
            if (st->pName) ((char*)st->pName)[strnlen(ss->pName, 255)] = 0;
            if (ss->pSpecializationInfo) {
                const VkSpecializationInfo* si = ss->pSpecializationInfo;
                VkSpecializationInfo* di = (VkSpecializationInfo*)al(&a, sizeof *di, si);
                if (di) {
                    di->pMapEntries = si->mapEntryCount && si->pMapEntries
                                          ? (const VkSpecializationMapEntry*)al(&a, si->mapEntryCount * sizeof(VkSpecializationMapEntry), si->pMapEntries)
                                          : NULL;
                    di->pData = si->dataSize && si->pData ? al(&a, si->dataSize, si->pData) : NULL;
                }
                st->pSpecializationInfo = di;
            }
        }
    }
    d->pStages = c->stages;
    if (src->pDynamicState && !a.bad) {
        const VkPipelineDynamicStateCreateInfo* s = src->pDynamicState;
        VkPipelineDynamicStateCreateInfo* x = (VkPipelineDynamicStateCreateInfo*)al(&a, sizeof *x, s);
        if (s->pNext) refuse(&a, "the dynamic state", ((const VkBaseInStructure*)s->pNext)->sType);
        if (x) {
            x->pDynamicStates = s->dynamicStateCount && s->pDynamicStates ? (const VkDynamicState*)al(&a, s->dynamicStateCount * sizeof(VkDynamicState), s->pDynamicStates) : NULL;
        }
        d->pDynamicState = x;
    }
    if (src->pVertexInputState && !a.bad) {
        const VkPipelineVertexInputStateCreateInfo* s = src->pVertexInputState;
        VkPipelineVertexInputStateCreateInfo* x = (VkPipelineVertexInputStateCreateInfo*)al(&a, sizeof *x, s);
        if (x) {
            x->pNext = chain(&a, s->pNext, "the vertex input state", K_VI, NK(K_VI), 0);
            x->pVertexBindingDescriptions = s->vertexBindingDescriptionCount && s->pVertexBindingDescriptions
                ? (const VkVertexInputBindingDescription*)al(&a, s->vertexBindingDescriptionCount * sizeof(VkVertexInputBindingDescription), s->pVertexBindingDescriptions) : NULL;
            x->pVertexAttributeDescriptions = s->vertexAttributeDescriptionCount && s->pVertexAttributeDescriptions
                ? (const VkVertexInputAttributeDescription*)al(&a, s->vertexAttributeDescriptionCount * sizeof(VkVertexInputAttributeDescription), s->pVertexAttributeDescriptions) : NULL;
        }
        d->pVertexInputState = x;
    }
    if (src->pInputAssemblyState && !a.bad) {
        VkPipelineInputAssemblyStateCreateInfo* x = (VkPipelineInputAssemblyStateCreateInfo*)al(&a, sizeof *x, src->pInputAssemblyState);
        if (src->pInputAssemblyState->pNext) refuse(&a, "the input assembly state", ((const VkBaseInStructure*)src->pInputAssemblyState->pNext)->sType);
        d->pInputAssemblyState = x;
    }
    d->pTessellationState = NULL;
    if (tess && src->pTessellationState && !a.bad) {
        VkPipelineTessellationStateCreateInfo* x = (VkPipelineTessellationStateCreateInfo*)al(&a, sizeof *x, src->pTessellationState);
        if (x) x->pNext = chain(&a, src->pTessellationState->pNext, "the tessellation state", K_TS, NK(K_TS), 0);
        d->pTessellationState = x;
    }
    if (src->pRasterizationState && !a.bad) {
        const VkPipelineRasterizationStateCreateInfo* s = src->pRasterizationState;
        VkPipelineRasterizationStateCreateInfo* x = (VkPipelineRasterizationStateCreateInfo*)al(&a, sizeof *x, s);
        if (x) x->pNext = chain(&a, s->pNext, "the rasterization state", K_RS, NK(K_RS), 0);
        discard = s->rasterizerDiscardEnable && !has_dyn(src->pDynamicState, VK_DYNAMIC_STATE_RASTERIZER_DISCARD_ENABLE);
        d->pRasterizationState = x;
    }
    if (discard) {
        d->pViewportState = NULL;
        d->pMultisampleState = NULL;
        d->pDepthStencilState = NULL;
        d->pColorBlendState = NULL;
    } else {
        if (src->pViewportState && !a.bad) {
            const VkPipelineViewportStateCreateInfo* s = src->pViewportState;
            VkPipelineViewportStateCreateInfo* x = (VkPipelineViewportStateCreateInfo*)al(&a, sizeof *x, s);
            if (x) {
                const int dv = has_dyn(src->pDynamicState, VK_DYNAMIC_STATE_VIEWPORT) || has_dyn(src->pDynamicState, VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT);
                const int ds = has_dyn(src->pDynamicState, VK_DYNAMIC_STATE_SCISSOR) || has_dyn(src->pDynamicState, VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT);
                x->pNext = chain(&a, s->pNext, "the viewport state", K_VP, NK(K_VP), 0);
                x->pViewports = !dv && s->viewportCount && s->pViewports ? (const VkViewport*)al(&a, s->viewportCount * sizeof(VkViewport), s->pViewports) : NULL;
                x->pScissors = !ds && s->scissorCount && s->pScissors ? (const VkRect2D*)al(&a, s->scissorCount * sizeof(VkRect2D), s->pScissors) : NULL;
            }
            d->pViewportState = x;
        }
        if (src->pMultisampleState && !a.bad) {
            const VkPipelineMultisampleStateCreateInfo* s = src->pMultisampleState;
            VkPipelineMultisampleStateCreateInfo* x = (VkPipelineMultisampleStateCreateInfo*)al(&a, sizeof *x, s);
            if (s->pNext) refuse(&a, "the multisample state", ((const VkBaseInStructure*)s->pNext)->sType);
            if (x && s->pSampleMask) {
                const uint32_t words = ((uint32_t)s->rasterizationSamples + 31u) / 32u;
                x->pSampleMask = (const VkSampleMask*)al(&a, (words ? words : 1u) * sizeof(VkSampleMask), s->pSampleMask);
            }
            d->pMultisampleState = x;
        }
        if (src->pDepthStencilState && !a.bad) {
            VkPipelineDepthStencilStateCreateInfo* x = (VkPipelineDepthStencilStateCreateInfo*)al(&a, sizeof *x, src->pDepthStencilState);
            if (src->pDepthStencilState->pNext) refuse(&a, "the depth stencil state", ((const VkBaseInStructure*)src->pDepthStencilState->pNext)->sType);
            d->pDepthStencilState = x;
        }
        if (src->pColorBlendState && !a.bad) {
            const VkPipelineColorBlendStateCreateInfo* s = src->pColorBlendState;
            VkPipelineColorBlendStateCreateInfo* x = (VkPipelineColorBlendStateCreateInfo*)al(&a, sizeof *x, s);
            if (x) {
                x->pNext = chain(&a, s->pNext, "the colour blend state", K_CB, NK(K_CB), 0);
                x->pAttachments = s->attachmentCount && s->pAttachments
                    ? (const VkPipelineColorBlendAttachmentState*)al(&a, s->attachmentCount * sizeof(VkPipelineColorBlendAttachmentState), s->pAttachments) : NULL;
            }
            d->pColorBlendState = x;
        }
    }
    if (a.bad) {
        HeapFree(GetProcessHeap(), 0, a.b);
        if (!why[0]) _snprintf_s(why, (size_t)wn, _TRUNCATE, "the copy failed");
        return NULL;
    }
    c->bytes = a.used;
    (void)HeapReAlloc(GetProcessHeap(), HEAP_REALLOC_IN_PLACE_ONLY, a.b, a.used); /* shrink in place (pointers stay) */
    return c;
}

void pcopy_free(HtPCopy* c)
{
    if (c) HeapFree(GetProcessHeap(), 0, c);
}
