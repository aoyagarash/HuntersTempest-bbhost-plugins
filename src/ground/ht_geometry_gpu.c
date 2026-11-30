/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shelter geometry: reads the table file and keeps it in one immutable GPU buffer.
 */
#define VK_NO_PROTOTYPES
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ht_geometry_gpu.h"
#include "geometry_specs.h"

static uint32_t *payload;
static volatile LONG64 published_address;
static const BbHostApi *logger;
static int detail;
static const char *shader;
static LONG attempted;
static VkBuffer retained_buffer;
static VkDeviceMemory retained_memory;
static const char empty[]="bool ht_receiver_dry(float3 pos, float up, uint mapid) { return false; }\n";
static const char geometry_text[]=
#include "geometry_text.inc"
;
static unsigned crc32(const unsigned char *bytes,size_t n) {
    unsigned crc=~0u;
    for(size_t i=0;i<n;++i){
        crc^=bytes[i];
        for(unsigned j=0;j<8;++j)crc=(crc>>1)^((0u-(crc&1u))&0xedb88320u);
    }
    return ~crc;
}
enum { HT_GEO_TAKEN, HT_GEO_ABSENT, HT_GEO_SIZE, HT_GEO_CRC, HT_GEO_UNREAD };
typedef struct { int why; unsigned long long bytes; unsigned crc; } HtGeoSeen;
static void *read_checked(const char *dir,const char *name,unsigned bytes,unsigned crc,HtGeoSeen *seen) {
    FILE *f=NULL;char path[1024];
    seen->why=HT_GEO_ABSENT;seen->bytes=0;seen->crc=0;
    int n=snprintf(path,sizeof(path),"%s/%s",dir,name);
    if(n<0 || (size_t)n>=sizeof(path) || fopen_s(&f,path,"rb") || !f)return NULL;
    long long size=-1;
    if(!_fseeki64(f,0,SEEK_END))size=_ftelli64(f);
    if(_fseeki64(f,0,SEEK_SET)){seen->why=HT_GEO_UNREAD;fclose(f);return NULL;}
    if(size>=0 && size!=(long long)bytes){seen->why=HT_GEO_SIZE;seen->bytes=(unsigned long long)size;fclose(f);return NULL;}
    void *p=malloc(bytes);
    int ok=p && fread(p,1,bytes,f)==bytes && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if(!ok){seen->why=HT_GEO_UNREAD;free(p);return NULL;}
    seen->bytes=bytes;seen->crc=crc32((const unsigned char*)p,bytes);
    if(seen->crc==crc){seen->why=HT_GEO_TAKEN;return p;}
    seen->why=HT_GEO_CRC;free(p);return NULL;
}
static void log_refused(const char *name,unsigned bytes,unsigned crc,const HtGeoSeen *s,const char *then) {
    char found[64];
    if(!logger)return;
    if(s->why==HT_GEO_SIZE)snprintf(found,sizeof found,"%llu bytes",s->bytes);
    else if(s->why==HT_GEO_CRC)snprintf(found,sizeof found,"%llu bytes, CRC %08x",s->bytes,s->crc);
    else snprintf(found,sizeof found,"%s",s->why==HT_GEO_UNREAD?"not readable":"not there");
    logger->log("hunters_tempest_wet: Surface1: %s refused (%s; this build reads %u bytes, CRC %08x): %s",name,found,bytes,crc,then);
}
int ht_geometry_read(const char *dir,unsigned flags) {
    if(payload || ht_geometry_address())return 0;
    if(!dir || !*dir || !flags)return 0;
    HtGeoSeen seen;
    uint32_t *data=read_checked(dir,"ht11_surfaces.bin",HT_ATLAS_BYTES,HT_ATLAS_CRC,&seen);
    if(!data){
        if(seen.why!=HT_GEO_ABSENT)
            log_refused("ht11_surfaces.bin",HT_ATLAS_BYTES,HT_ATLAS_CRC,&seen,seen.why==HT_GEO_SIZE && seen.bytes==HT_ATLAS_PREV_BYTES ?
                        "Surface1 Off, v3 only - an older ht11_surfaces.bin (this version reads the 7346816-byte one)" : "Surface1 Off, v3 only");
        return 0;
    }
    unsigned good[96]={0},refused[96]={0};int n=0;
    for(size_t i=0;i<sizeof sources/sizeof *sources;++i){
        unsigned slot=sources[i].slot;
        void *p=read_checked(dir,sources[i].name,sources[i].bytes,sources[i].crc,&seen);
        if(p){free(p);good[slot]=1;++n;}
        else{
            data[16+16*slot]=0;
            if(seen.why!=HT_GEO_ABSENT){refused[slot]=1;log_refused(sources[i].name,sources[i].bytes,sources[i].crc,&seen,"its layer off");}
        }
    }
    const unsigned garden=((24u-21u)*3u+2u)*2u,upper=(26u-21u)*3u*2u;
    if(!good[garden] || !good[garden+1]){
        data[16+96*16]=data[16+97*16]=0;flags&=~4u;
        if(logger && (refused[garden] || refused[garden+1]))
            logger->log("hunters_tempest_wet: Surface1: m24_02 .hrs / .hrf not both taken - its focus pair (slots 96, 97) and "
                        "upper_cathedral (slots 100-104) off");
    }
    if(!good[upper] || !good[upper+1]){
        data[16+98*16]=data[16+99*16]=0;
        if(logger && (refused[upper] || refused[upper+1]))
            logger->log("hunters_tempest_wet: Surface1: m26 .hrs / .hrf not both taken - its focus pair (slots 98, 99) off");
    }
    if(!n || !flags){free(data);return 0;}
    data[4]=flags;payload=data;shader=geometry_text;return n;
}
uint64_t ht_geometry_address(void){return (uint64_t)InterlockedCompareExchange64(&published_address,0,0);}
const char *ht_geometry_shader(void){return shader ? shader : empty;}
void ht_geometry_configure_log(const BbHostApi *api){logger=api;}
void ht_geometry_log_detail(int on){detail=on;}

#define DEVICE_FN(field,name) do { BbVkVoidFunction proc=v->get_device_proc_addr(v->device,name); \
    memcpy(&field,&proc,sizeof(field)); if(!field)goto fail; } while(0)
void ht_geometry_render(const BbRenderCall *call,void *user) {
    (void)user;
    if(!call || !call->device || !payload)return;
    const BbRenderDevice *v=call->device;
    if(!v->device || !v->get_device_proc_addr || !v->get_instance_proc_addr)return;
    if(InterlockedCompareExchange(&attempted,1,0))return;
    VkDevice dev=(VkDevice)v->device;VkBuffer b=VK_NULL_HANDLE;VkDeviceMemory m=VK_NULL_HANDLE;
    PFN_vkCreateBuffer create=NULL;PFN_vkDestroyBuffer destroy=NULL;
    PFN_vkGetBufferMemoryRequirements requirements=NULL;
    PFN_vkAllocateMemory allocate=NULL;PFN_vkFreeMemory release=NULL;PFN_vkBindBufferMemory bind=NULL;
    PFN_vkMapMemory map=NULL;PFN_vkUnmapMemory unmap=NULL;PFN_vkGetBufferDeviceAddress address=NULL;
    PFN_vkGetPhysicalDeviceMemoryProperties properties=NULL;
    BbVkVoidFunction fp=v->get_instance_proc_addr(v->instance,"vkGetPhysicalDeviceMemoryProperties");
    memcpy(&properties,&fp,sizeof(properties));if(!properties)goto fail;
    DEVICE_FN(create,"vkCreateBuffer");DEVICE_FN(destroy,"vkDestroyBuffer");DEVICE_FN(requirements,"vkGetBufferMemoryRequirements");
    DEVICE_FN(allocate,"vkAllocateMemory");DEVICE_FN(release,"vkFreeMemory");DEVICE_FN(bind,"vkBindBufferMemory");
    DEVICE_FN(map,"vkMapMemory");DEVICE_FN(unmap,"vkUnmapMemory");DEVICE_FN(address,"vkGetBufferDeviceAddress");
    VkBufferCreateInfo bi={0};bi.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;bi.size=HT_ATLAS_BYTES;
    bi.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    if(create(dev,&bi,NULL,&b)!=VK_SUCCESS)goto fail;
    VkMemoryRequirements req;requirements(dev,b,&req);
    VkPhysicalDeviceMemoryProperties mp;properties((VkPhysicalDevice)v->physical_device,&mp);
    unsigned index=mp.memoryTypeCount;
    const unsigned want=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for(unsigned i=0;i<mp.memoryTypeCount;++i)if((req.memoryTypeBits&(1u<<i)) && (mp.memoryTypes[i].propertyFlags&want)==want){index=i;break;}
    if(index==mp.memoryTypeCount)goto fail;
    VkMemoryAllocateFlagsInfo af={0};af.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;af.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    VkMemoryAllocateInfo ai={0};ai.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;ai.pNext=&af;ai.allocationSize=req.size;ai.memoryTypeIndex=index;
    if(allocate(dev,&ai,NULL,&m)!=VK_SUCCESS || bind(dev,b,m,0)!=VK_SUCCESS)goto fail;
    void *mapped=NULL;
    if(map(dev,m,0,HT_ATLAS_BYTES,0,&mapped)!=VK_SUCCESS)goto fail;
    memcpy(mapped,payload,HT_ATLAS_BYTES);unmap(dev,m);
    VkBufferDeviceAddressInfo di={0};di.sType=VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;di.buffer=b;
    uint64_t at=address(dev,&di);if(!at || (at&15u))goto fail;
    retained_buffer=b;retained_memory=m;
    free(payload);payload=NULL;
    InterlockedExchange64(&published_address,(LONG64)at);
    if(logger){
        if (detail) logger->log("hunters_tempest_wet: Surface1 GPU ready (%u immutable bytes)",HT_ATLAS_BYTES);
        logger->on_render("hunters_tempest_wet",0,ht_geometry_render,NULL);
    }
    return;
fail:
    if(b && destroy)destroy(dev,b,NULL);
    if(m && release)release(dev,m,NULL);
    free(payload);payload=NULL;
    if(logger){
        logger->log("hunters_tempest_wet: Surface1 GPU unavailable; using v3");
        logger->on_render("hunters_tempest_wet",0,ht_geometry_render,NULL);
    }
}
#ifdef HT_GPU_TEST
/* The offline device owner calls this only after its last use has completed. */
void ht_test_geometry_release(VkDevice device,PFN_vkDestroyBuffer destroy,PFN_vkFreeMemory release) {
    InterlockedExchange64(&published_address,0);
    if(retained_buffer)destroy(device,retained_buffer,NULL);
    if(retained_memory)release(device,retained_memory,NULL);
    retained_buffer=VK_NULL_HANDLE;retained_memory=VK_NULL_HANDLE;
}
#endif
