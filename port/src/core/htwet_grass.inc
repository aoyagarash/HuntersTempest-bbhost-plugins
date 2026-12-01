/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | B2 vertex outputs belong only to an async pipeline whose fragment shader reads both.
 * Track original handles by device. A pending Vulkan compilation job owns a separate copy. */
#include "ht20_b2.h"
#define HT_GRASS_PS 0xdbeccd9cu
static int grass_vertex_hash(uint64_t h){return h==0x3eaa5555u || h==0xbc03d90cu;}
typedef struct HtGrassVertex {
    VkDevice device;
    VkShaderModule module;
    uint64_t hash;
    uint32_t *words;
    size_t bytes;
} HtGrassVertex;
static SRWLOCK grass_lock=SRWLOCK_INIT;
static HtGrassVertex *grass_vertices;
static size_t grass_count, grass_capacity;
static void grass_forget(VkDevice d,VkShaderModule module){
    AcquireSRWLockExclusive(&grass_lock);
    for(size_t i=grass_count;i>0;--i){
        HtGrassVertex *row=grass_vertices+i-1;
        if(row->device!=d || (module && row->module!=module))continue;
        hte_free(row->words);
        *row=grass_vertices[--grass_count];
        if(module)break;
    }
    if(!grass_count){free(grass_vertices);grass_vertices=NULL;grass_capacity=0;}
    ReleaseSRWLockExclusive(&grass_lock);
}
static void grass_note(VkDevice d,VkShaderModule module,const uint32_t *code,size_t bytes,uint64_t hash){
    uint32_t *out=NULL;size_t words=0;char why[160];
    if(!module || !hash || !code || bytes<24 || bytes%4)return;
    /* The shader's execution model, not a debug-name prefix, identifies a vertex stage. */
    for(size_t i=5;;){
        if(i>=bytes/4)return;
        unsigned wc=code[i]>>16,op=code[i]&65535u;
        if(!wc || wc>bytes/4-i)return;
        if(op==15){if(wc<4 || code[i+1]!=0)return;break;}
        i+=wc;
    }
    if(g_async && grass_vertex_hash(hash))
        (void)ht20_b2_vs(hash,code,bytes/4,&out,&words,why,sizeof why);
    AcquireSRWLockExclusive(&grass_lock);
    for(size_t i=0;i<grass_count;++i)if(grass_vertices[i].device==d && grass_vertices[i].module==module){
        ReleaseSRWLockExclusive(&grass_lock);hte_free(out);return;
    }
    if(grass_count==grass_capacity){
        size_t next=grass_capacity?2u*grass_capacity:64;
        HtGrassVertex *v=(next>grass_capacity && next<=SIZE_MAX/sizeof(*v))?(HtGrassVertex*)realloc(grass_vertices,next*sizeof(*v)):NULL;
        if(!v){ReleaseSRWLockExclusive(&grass_lock);hte_free(out);return;}
        grass_vertices=v;grass_capacity=next;
    }
    HtGrassVertex *v=&grass_vertices[grass_count++];v->device=d;v->module=module;v->hash=hash;v->words=out;v->bytes=words*4u;
    ReleaseSRWLockExclusive(&grass_lock);
}
static uint32_t *grass_pair(VkDevice d,const VkGraphicsPipelineCreateInfo *ci,int *stage,size_t *bytes,uint64_t *hash){
    *stage=-1;*bytes=0;*hash=0;
    if(!ci || !ci->pStages || ci->stageCount>8)return NULL;
    for(uint32_t k=0;k<ci->stageCount;++k){
        VkShaderStageFlagBits s=ci->pStages[k].stage;
        if(s==VK_SHADER_STAGE_VERTEX_BIT)*stage=(int)k;
        if(s!=VK_SHADER_STAGE_VERTEX_BIT && s!=VK_SHADER_STAGE_FRAGMENT_BIT)return NULL;
    }
    if(*stage<0)return NULL;
    VkShaderModule m=ci->pStages[*stage].module;
    uint32_t *result=NULL;
    AcquireSRWLockShared(&grass_lock);
    for(size_t i=0;i<grass_count;++i){
        const HtGrassVertex *v=&grass_vertices[i];
        if(v->device!=d || v->module!=m)continue;
        *hash=v->hash;
        if(v->words && v->bytes){
            result=(uint32_t*)HeapAlloc(GetProcessHeap(),0,v->bytes);
            if(result){memcpy(result,v->words,v->bytes);*bytes=v->bytes;}
        }
        break;
    }
    ReleaseSRWLockShared(&grass_lock);
    return result;
}

