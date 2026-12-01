/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Grass vertex/fragment interface. Accept only the post-wind world/eye pattern of the two known vertex families. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ht20_b2.h"
#include "htwet_cbofs.h" /* port_nvidia_fix F1 B2 */
enum { Entry=15,Decorate=71,MemberDecorate=72,Float=22,Int=21,Vector=23,Pointer=32,
       Constant=43,Variable=59,Load=61,Store=62,Access=65,Cast=124,Sub=131,Label=248,Function=54,Construct=80,
       Iadd=128,Srl=194,Bfe=203 /* port_nvidia_fix F1 B2 (a): the offset chain (OpBitFieldUExtract = 203) */ };
enum { Location=30,Builtin=11,Flat=14,Input=1,Output=3,Storage=12,Uniform=2 };
typedef struct { uint32_t at,storage,loc,builtin; } Node;
static int failed(char *why,size_t n,const char *reason) {
    if(why && n) snprintf(why,n,"%s",reason);
    return 0;
}
static uint32_t result_index(unsigned op) {
    switch(op){
        case Float:case Int:case Vector:case Pointer:return 1;
        case Constant:case Variable:case Access:case Load:case Cast:case Iadd:case Srl:case Bfe:return 2;
        default:return 0;
    }
}
typedef struct { const uint32_t *w; uint32_t bound; Node *nodes; } Module;
static const uint32_t *definition(const Module *m,uint32_t id,unsigned op) {
    if(id>=m->bound || !m->nodes[id].at)return NULL;
    const uint32_t *p=m->w+m->nodes[id].at;
    return (p[0]&65535u)==op?p:NULL;
}
static int uint_value(Module *m,uint32_t id,uint32_t *value) {
    const uint32_t *p=definition(m,id,Constant);
    if(!p || (p[0]>>16)!=4)return 0;
    const uint32_t *t=definition(m,p[1],Int);
    if(!t || t[2]!=32)return 0;
    *value=p[3];return 1;
}
/* port_nvidia_fix F1 B2 (b): the htcb_* adapter (ctx = Module) */
static const uint32_t *b2_def(const void *ctx,uint32_t id) {
    const Module *m=(const Module*)ctx;
    return (id && id<m->bound && m->nodes[id].at)?m->w+m->nodes[id].at:NULL;
}
static unsigned eye_source(Module *m,const uint32_t *p,uint32_t f32,uint32_t *eye,uint32_t *cb,uint32_t *off) {
    if(p[1]!=f32)return 0;
    const uint32_t *bc=definition(m,p[4],Cast);
    if(!bc||bc[1]!=f32)return 0;
    const uint32_t *ld=definition(m,bc[3],Load);
    const uint32_t *ac=ld?definition(m,ld[3],Access):NULL;
    uint32_t z,k,o=0;
    if(!ac||(ac[0]>>16)!=6||ac[3]>=m->bound||(m->nodes[ac[3]].storage!=Storage+1&&m->nodes[ac[3]].storage!=Uniform+1)||
       !uint_value(m,ac[4],&z)||z)return 0;
    if(!uint_value(m,ac[5],&k)){ /* port_nvidia_fix: k + the buffer's dword offset (IAdd(k, off), either order) */
        int64_t kk=-1;
        if(!htcb_index(b2_def,m,ac[5],ld[1],&kk,&o,NULL)||kk<0)return 0;
        k=(uint32_t)kk;
    }
    if(k!=183 && k!=187 && k!=191)return 0;
    *eye=bc[2];*cb=ac[3];*off=o;return 1+(k-183)/4;
}
static int splice(const uint32_t *w,size_t n,int vertex,unsigned flags,uint32_t **out,size_t *nout,uint32_t *ev,uint32_t *wv,char *why,size_t cap) {
    if(out)*out=NULL;
    if(nout)*nout=0;
    if(!w||!out||!nout||n<6||n>0x400000u||w[0]!=0x07230203u||w[3]<2||w[3]>0x400000u)
        return failed(why,cap,"invalid SPIR-V header");
    Module m={w,w[3],NULL};
    m.nodes=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,(size_t)m.bound*sizeof *m.nodes);
    if(!m.nodes)return failed(why,cap,"out of memory");
    const char *err="malformed SPIR-V";
    uint32_t sc=vertex?Output:Input,f32=0,v4=0,ptr=0,one=0;
    size_t ep=0,deco_end=0,func=0,store_end=0,last_sub=0;
    for(size_t i=5;i<n;){
        const uint32_t *p=w+i;unsigned wc=p[0]>>16,op=p[0]&65535u;
        if(!wc||wc>n-i)goto fail;
        unsigned ri=result_index(op);
        unsigned need=op==Access?4:op==Store?3:op==Sub?5:op==Float?3:
            op==Entry||op==Int||op==Variable||op==Load||op==Cast||op==Pointer||op==Vector?4:op==Decorate?3:ri?ri+1:1;
        if(wc<need)goto fail;
        if(ri){
            if(!p[ri]||p[ri]>=m.bound||m.nodes[p[ri]].at)goto fail;
            m.nodes[p[ri]].at=(uint32_t)i;
        }
        if(op==Entry){if(ep||p[1]!=(vertex?0u:4u)||wc>=65534)goto fail;ep=i;}
        if(op==Decorate){
            if(p[1]>=m.bound)goto fail;
            if(p[2]==Location||p[2]==Builtin){if(wc!=4)goto fail;
                if(p[2]==Location)m.nodes[p[1]].loc=p[3]+1;
                else m.nodes[p[1]].builtin=p[3]+1;}
        }
        if(op==Decorate||op==MemberDecorate)deco_end=i+wc;
        if(op==Float && p[2]==32){if(f32)goto fail;f32=p[1];}
        if(op==Vector && p[2]==f32 && p[3]==4){if(v4)goto fail;v4=p[1];}
        if(op==Pointer && p[2]==sc && p[3]==v4)ptr=p[1];
        if(op==Constant && wc==4 && p[1]==f32 && p[3]==0x3f800000u)one=p[2];
        if(op==Variable)m.nodes[p[2]].storage=p[3]+1;
        if(op==Function && !func)func=i;
        i+=wc;
    }
    if(!ep||!func||!deco_end||!v4||!f32)goto fail;
    uint32_t pos=0;
    for(uint32_t id=1;id<m.bound;id++){
        Node v=m.nodes[id];
        if(v.storage!=sc+1)continue;
        if(v.loc==HTB2_EYE_LOCATION+1||v.loc==HTB2_WORLD_LOCATION+1){
            err="varying Location 28 or 29 already in use";goto fail;}
        if(vertex && v.builtin==1){if(pos)goto fail;pos=id;}
    }
    uint32_t eye[3]={0},world[3]={0},block=0,common_block=0,common_cb=0,common_off=0;
    int late=0; /* BBPort HTB2_LATE_POSITION: the one later Position store was passed over (never set with flags 0) */
    if(vertex){
        if(!pos){err="missing vertex Position output";goto fail;}
        for(size_t i=func;i<n;){
            const uint32_t *p=w+i;unsigned wc=p[0]>>16,op=p[0]&65535u;
            if(op==Label && wc==2)block=p[1];
            if(op==Sub && wc==5){
                uint32_t id=0,cb=0,off=0,k=eye_source(&m,p,f32,&id,&cb,&off);
                if(k){--k;
                    if(eye[k]||!block||(common_cb&&common_cb!=cb)||(common_cb&&common_off!=off)||(common_block&&common_block!=block)){
                        err="ambiguous post-wind world/eye";goto fail;}
                    eye[k]=id;world[k]=p[3];common_block=block;common_cb=cb;common_off=off;last_sub=i;
                }
            }
            if(op==Store){
                const uint32_t *ac=definition(&m,p[1],Access);
                if(p[1]==pos||(ac&&ac[3]==pos)){
                    if(late){err="a Position store behind the late Position store";goto fail;}
                    if(!block||(common_block&&block!=common_block)){
                        /* BBPort: flags 0 = as before. HTB2_LATE_POSITION: after the three world / eye OpFSub and at least one Position
                         * store were found in ONE block, one plain OpStore to the Position variable itself directly in front of
                         * OpReturn in another block is passed over (store_end stays in the world / eye block) */
                        if((flags&HTB2_LATE_POSITION)&&block&&store_end&&eye[0]&&eye[1]&&eye[2]&&p[1]==pos&&wc==3&&
                           i+wc<n&&w[i+wc]==((1u<<16)|253u)){late=1;i+=wc;continue;}
                        err="Position block mismatch";goto fail;}
                    common_block=block;store_end=i+wc;
                }
            }
            i+=wc;
        }
        if(!store_end||!eye[0]||!eye[1]||!eye[2]){err="missing world/eye or Position store";goto fail;}
        if(last_sub>=store_end){err="post-wind world not available at Position store";goto fail;}
        for(unsigned j=0;j<3;++j)if(m.nodes[eye[j]].at>=store_end){err="eye not available at Position store";goto fail;}
    }
    uint32_t bound=m.bound;
    int addptr=!ptr,addone=vertex&&!one;
    if(addptr)ptr=bound++;
    if(addone)one=bound++;
    uint32_t evar=bound++,wvar=bound++,wcst=bound,ecst=bound+1; if(vertex)bound+=2;
    uint32_t *dst=HeapAlloc(GetProcessHeap(),0,(n+80u)*4u); if(!dst){err="out of memory";goto fail;}
    size_t j=5;memcpy(dst,w,5*4u);dst[3]=bound;
#define WRITE(...) do { const uint32_t a[]={__VA_ARGS__}; memcpy(dst+j,a,sizeof a);j+=sizeof a/4; } while(0)
#define INS(o,l) ((uint32_t)(o)|((uint32_t)(l)<<16))
    for(size_t i=5;i<n;){
        const uint32_t wc=w[i]>>16;
        if(i==deco_end){
            WRITE(INS(Decorate,4),evar,Location,HTB2_EYE_LOCATION,INS(Decorate,3),evar,Flat,INS(Decorate,4),wvar,Location,HTB2_WORLD_LOCATION);
        }
        if(i==func){
            if(addptr)WRITE(INS(Pointer,4),ptr,sc,v4);
            if(addone)WRITE(INS(Constant,4),f32,one,0x3f800000u);
            WRITE(INS(Variable,4),ptr,evar,sc,INS(Variable,4),ptr,wvar,sc);
        }
        memcpy(dst+j,w+i,wc*4u);
        if(i==ep){dst[j]+=2u<<16;j+=wc;WRITE(evar,wvar);}else j+=wc;
        i+=wc;
        if(vertex && i==store_end){
            WRITE(INS(Construct,7),v4,wcst,world[0],world[1],world[2],one,INS(Store,3),wvar,wcst);
            WRITE(INS(Construct,7),v4,ecst,eye[0],eye[1],eye[2],one,INS(Store,3),evar,ecst);
        }
    }
#undef WRITE
#undef INS
    *out=dst;*nout=j;if(ev)*ev=evar;if(wv)*wv=wvar;
    if(why&&cap)why[0]=0;
    HeapFree(GetProcessHeap(),0,m.nodes);return 1;
fail:
    HeapFree(GetProcessHeap(),0,m.nodes);return failed(why,cap,err);
}
int ht20_b2_vs_ex(uint64_t hash,const uint32_t *w,size_t n,unsigned flags,uint32_t **o,size_t *no,char *why,size_t cap){
    if(o)*o=NULL;if(no)*no=0;
    if(hash!=0x3eaa5555u&&hash!=0xbc03d90cu)return failed(why,cap,"unrecognized grass VS");
    return splice(w,n,1,flags,o,no,NULL,NULL,why,cap);
}
int ht20_b2_vs(uint64_t hash,const uint32_t *w,size_t n,uint32_t **o,size_t *no,char *why,size_t cap){
    return ht20_b2_vs_ex(hash,w,n,0u,o,no,why,cap); /* BBPort: flags 0 = exactly the function as it was */
}
int ht20_b2_inputs(const uint32_t *w,size_t n,uint32_t **o,size_t *no,uint32_t *eye,uint32_t *world,char *why,size_t cap){
    return splice(w,n,0,0u,o,no,eye,world,why,cap);
}
uint64_t ht20_b2_template_fnv(uint64_t seed){
    const unsigned words[]={2,0x3eaa5555u,0xbc03d90cu,HTB2_EYE_LOCATION,Flat,HTB2_WORLD_LOCATION,183,187,191,Construct,Store,0x3f800000u};
    for(size_t i=0;i<sizeof words/sizeof words[0];++i){seed^=words[i];seed*=0x100000001b3ull;}
    return seed;
}
