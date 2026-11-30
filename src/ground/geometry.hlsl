// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Aoyagarash
// The plugin publishes the address of its immutable Vulkan storage buffer.
// Its absence keeps the original weather result. All offsets are uint words.
uint64_t ht_geo_addr() {
    uint2 addr=bb_data_uint2(4320u);
    return ((uint64_t)addr.y<<32u)|(uint64_t)addr.x;
}
uint ht_geo_word(uint64_t a,uint w){return vk::RawBufferLoad<uint>(a+(uint64_t)w*4ull,4);}
uint4 ht_geo_four(uint64_t a,uint w){return vk::RawBufferLoad<uint4>(a+(uint64_t)w*4ull,16);}
bool ht_geo_has(uint64_t a,uint slot,float3 world) {
    uint d=16u+16u*slot;
    uint4 head=ht_geo_four(a,d);
    if(head.x==0u)return false;
    int3 scale=(int3)ht_geo_four(a,d+12u).xyz;
    int3 ij=(int3)floor(world*float3(scale));
    int3 tile=int3(ij.x>>2,ij.y,ij.z>>2)-asint(ht_geo_four(a,d+4u).xyz);
    if(any(tile<0)||any((uint3)tile>ht_geo_four(a,d+8u).xyz))return false;
    uint k=(uint)tile.x|((uint)tile.z<<head.z)|((uint)tile.y<<(2u*head.z));
    uint h=k^(k>>16u);h*=0x7feb352du;h^=h>>15u;
    uint bit=(uint)(ij.x&3)+4u*(uint)(ij.z&3);
    [loop] for(uint j=0u;j<head.w;++j){
        uint i=head.x+2u*((h+j)&head.y);
        uint2 e=vk::RawBufferLoad<uint2>(a+(uint64_t)i*4ull,8);
        if(e.y==0u)return false;
        if(e.x==k)return (e.y&(1u<<bit))!=0u;
    }
    return false;
}
// 2 suppresses wall and film, 1 suppresses film only. Keep one compiled
// copy of the hash lookup on ground shaders, including full Surface1.
uint ht_geo_query(float3 p,float up,uint mapid,bool architecture) {
    uint area=mapid/100u,sub=mapid%100u;
    if(area<21u||area>36u||sub>2u)return 0u;
    uint64_t a=ht_geo_addr();if(a==0ull)return 0u;
    uint mode=ht_geo_word(a,4u);
    uint arch=(architecture && mapid==2402u && (mode&4u)!=0u) ? (up>0.5f?5u:1u):0u;
    bool full=(mode&1u)!=0u;
    bool focus=(mode&2u)!=0u && (mapid==2402u||mapid==2600u);
    uint surfaces=(up>0.5f && (full||focus))?2u:0u;
    uint pair=full?2u*((area-21u)*3u+sub):((mapid==2402u)?96u:98u);
    [loop] for(uint j=0u;j<arch+surfaces;++j){
        uint slot=(j<arch)?100u+j:pair+(j-arch);
        if(ht_geo_has(a,slot,p))return (j<arch)?2u:1u;
    }
    return 0u;
}
bool ht_receiver_dry(float3 p,float up,uint mapid){return ht_geo_query(p,up,mapid,false)!=0u;}
