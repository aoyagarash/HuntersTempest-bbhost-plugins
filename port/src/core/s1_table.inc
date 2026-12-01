/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Load the signed S1 snapshot. The reader checks the source layers independently. */
static uint32_t *exact_file(const char *directory,const char *name,unsigned size,unsigned crc,unsigned *invalid,Ht16GeometryLog log,void *user){
    char path[1024];FILE *f=NULL;
    int n=snprintf(path,sizeof(path),"%s/%s",directory,name);
    if(n<0 || (size_t)n>=sizeof(path))return NULL;
    errno_t status=fopen_s(&f,path,"rb");
    if(status==ENOENT)return NULL;
    if(status || !f){++*invalid;if(log){char line[240];snprintf(line,sizeof line,"%s refused (read error %d)",name,(int)status);log(line,user);}return NULL;}
    uint32_t *p=(uint32_t*)malloc(size);
    int ok=p && fread(p,1,size,f)==size && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if(ok && ~crc_step(UINT32_MAX,p,size)==crc)return p;
    free(p);++*invalid;
    if(log){char line[240];snprintf(line,sizeof line,"%s refused (expected %u bytes, CRC32 %08x)",name,size,crc);log(line,user);}
    return NULL;
}
static int s1_load(const char *dir,Ht16Geometry *g,unsigned requested,Ht16GeometryLog log,void *user){
    if(!dir)return 0;
    g->words=exact_file(dir,"ht11_surfaces.bin",HT_ATLAS_BYTES,HT_ATLAS_CRC,&g->invalid,log,user);
    if(!g->words)return 0;
    g->count=HT_ATLAS_BYTES/4u;
    unsigned ok[96]={0};
    for(unsigned i=0;i<COUNT_OF(sources);++i){
        unsigned slot=sources[i].slot;
        void *data=exact_file(dir,sources[i].name,sources[i].bytes,sources[i].crc,&g->invalid,log,user);
        if(data){free(data);ok[slot]=1;++g->loaded;}
        else {g->words[16+slot*16]=0;}
    }
    const unsigned garden=22u,upper=30u;
    if(!ok[garden] || !ok[garden+1]){
        g->words[16+96*16]=g->words[16+97*16]=0;requested&=~(unsigned)HT16_UPPER;
    }
    if(!ok[upper] || !ok[upper+1])g->words[16+98*16]=g->words[16+99*16]=0;
    if(!g->loaded)requested=0;
    g->flags=requested&(HT16_SURFACE|HT16_FOCUS|HT16_UPPER);
    g->words[4]=((g->flags&HT16_SURFACE)?1u:0u)|((g->flags&HT16_FOCUS)?2u:0u)|((g->flags&HT16_UPPER)?4u:0u);
    return 1;
}
