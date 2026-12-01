#include "htw_geometry.h" /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "m35_words.inc"
#include "geometry_specs.h"

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))
#define ATLAS_TAG 0x36315748u
#define ATLAS_REV 1u
static uint32_t crc_step(uint32_t h,const void *buf,size_t n) {
    const unsigned char *p=(const unsigned char*)buf;
    while(n--) {unsigned j;h^=*p++;for(j=0;j<8;++j)h=(h>>1)^((0u-(h&1u))&0xedb88320u);}
    return h;
}
static int append_words(Ht16Geometry *g,const uint32_t *p,size_t count) {
    size_t size=g->count+count;
    if(size<g->count || size>UINT32_MAX/4u)return 0;
    uint32_t *tmp=(uint32_t*)realloc(g->words,size*sizeof(*tmp));
    if(!tmp)return 0;
    memcpy(tmp+g->count,p,count*sizeof(*p));g->words=tmp;g->count=size;return 1;
}
#include "s1_table.inc"
static int build_geometry(const char *dir,unsigned flags,Ht16Geometry *out,Ht16GeometryLog log,void *user) {
    if(!out || (flags&~15u))return 0;
    Ht16Geometry g={0};
    if(flags&(HT16_SURFACE|HT16_FOCUS|HT16_UPPER))s1_load(dir,&g,flags,log,user);
    if(flags&HT16_M35){
        if(!g.words){g.words=(uint32_t*)calloc(16,sizeof(uint32_t));if(!g.words)return 0;g.count=16;}
        const uint32_t offsets[]={M35_TILES,M35_COLS,M35_HEAD,M35_SPAN,M35_SILL};
        for(unsigned i=0;i<COUNT_OF(offsets);++i)g.words[5+i]=(uint32_t)g.count+offsets[i];
        if(!append_words(&g,m35_words,COUNT_OF(m35_words))){free(g.words);return 0;}
        g.flags|=HT16_M35;
    }
    if(g.count%4u){
        uint32_t zeros[3]={0};if(!append_words(&g,zeros,4u-g.count%4u)){free(g.words);return 0;}
    }
    *out=g;return 1;
}
void ht16_geometry_free(Ht16Geometry *g){if(g){free(g->words);memset(g,0,sizeof(*g));}}
int ht16_geometry_build(const char *dir,unsigned flags,Ht16Geometry *out){
    return build_geometry(dir,flags,out,NULL,NULL);
}
int ht16_geometry_open(const char *dir,unsigned flags,Ht16Geometry *out,Ht16GeometryLog log,void *user){
    int result=build_geometry(dir,flags,out,log,user);
    if(log && result && out->loaded){
        char line[160];snprintf(line,sizeof line,"Surface1: %u of 23 layers, flags %u, %zu GPU bytes",
                               out->loaded,out->flags,out->count*sizeof(uint32_t));
        log(line,user);
    }
    return result;
}
int ht16_geometry_frame(void *slot,size_t size,const Ht16Geometry *g,unsigned map) {
    if(!slot || size!=131072u)return 0;
    uint32_t v[4]={0};
    if(g && g->flags){v[0]=ATLAS_TAG;v[1]=g->flags;v[2]=map;v[3]=ATLAS_REV;}
    memcpy((unsigned char*)slot+size-sizeof(v),v,sizeof(v));return 1;
}
