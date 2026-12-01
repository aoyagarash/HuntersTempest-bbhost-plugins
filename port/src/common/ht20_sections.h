#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include <string.h>
#include "htwet_ini.h"
#define HT20_GROUND_SECTION "hunters_tempest_wet"
#define HT20_ENEMY_SECTION  "hunters_tempest_wet_enemy"
/* Locate the body (without the heading) so writers can change a single option without
   touching the other plugin's same-named view. Unknown sections remain byte-identical. */
static __inline int ht20_ini_section(const char *s,int len,const char *section,int *start,int *end)
{
    int i=0, found=0;
    *start=*end=0;
    while (s && i<len) {
        int a=i,b=i,n;
        while(b<len && s[b]!='\n' && s[b]!='\r')++b;
        i=b;
        while(i<len && (s[i]=='\n' || s[i]=='\r'))++i;
        if (a==0 && b-a>=3 && !memcmp(s,"\xef\xbb\xbf",3))a+=3;
        while(a<b && htwet_ini_ws(s[a]))++a;
        if(a>=b || s[a]!='[')continue;
        n=a+1;
        while(n<b && s[n]!=']')++n;
        if(n==b)continue;
        if(found){*end=a;return 1;}
        if(n-a-1==(int)strlen(section) && !_strnicmp(s+a+1,section,(size_t)(n-a-1))) {
            found=1;*start=i;*end=len;
        }
    }
    return found;
}
static __inline int ht20_ini_ground(const char *s,int len,char *out,int cap)
{
    int g0,g1,e0,e1,used=0;
    if(len<0 || len>=cap)return -1;
    int has_g=ht20_ini_section(s,len,HT20_GROUND_SECTION,&g0,&g1);
    int has_e=ht20_ini_section(s,len,HT20_ENEMY_SECTION,&e0,&e1);
    if(!has_g && !has_e){if(len)memcpy(out,s,len);out[len]=0;return len;}
    /* First occurrence wins. The new ground section takes precedence over values from
       the older [htwet] section or preamble. An enemy-only edit must keep both. */
    if(has_g){memcpy(out,s+g0,g1-g0);used=g1-g0;}
    int first=0;
    while(first<len){
        int a=first,b=first;
        while(b<len && s[b]!='\r' && s[b]!='\n')++b;
        if(!a && b>=3 && !memcmp(s,"\xef\xbb\xbf",3))a+=3;
        while(a<b && htwet_ini_ws(s[a]))++a;
        if(a<b && s[a]=='[')break;
        first=b;while(first<len && (s[first]=='\n'||s[first]=='\r'))++first;
    }
    if(first && used && out[used-1]!='\n' && out[used-1]!='\r')out[used++]='\n';
    if(first)memcpy(out+used,s,first);
    used+=first;
    int legacy0,legacy1;
    if(ht20_ini_section(s,len,"htwet",&legacy0,&legacy1)){
        if(used && out[used-1]!='\n' && out[used-1]!='\r')out[used++]='\n';
        if(legacy1-legacy0>=cap-used)return -1;
        memcpy(out+used,s+legacy0,(size_t)(legacy1-legacy0));
        used+=legacy1-legacy0;
    }
    out[used]=0;return used;
}
