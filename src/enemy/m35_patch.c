/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Extra geometry patch for map m35 (fragment shader text edit).
 */
#include "m35_patch.h"
#include <stdlib.h>
#include <string.h>
#include "m35_shader.inc"
int ht35_patch(char **text,int enemy){
    const char *src=*text;
    const char *a=enemy?"    if (ht_ew_valid == 0.0f) return;":"    if ((flags & 320u) == 0u || ht_gw_valid == 0.0f) return;";
    const char *line=enemy?"    if ((hdr.y & 1073741824u) && ht_m35_dry(ht_ew_world)) { ht_ew_valid=0.0f; return; }\n"
                          :"    if (hdr.w == 35u && ht_m35_dry(ht_gw_world)) return;\n";
    const char *anchor=strstr(src,a);
    if(!anchor||strstr(anchor+strlen(a),a))return 0;
    const char *end=strchr(anchor,'\n'), *decl=strstr(src,"#include \"bbhost.hlsli\"");
    if(!decl||!end||decl>anchor)return 0;
    decl=strchr(decl,'\n');
    if(!decl||decl>=anchor)return 0;
    ++decl;++end;
    size_t extra=strlen(line),i;for(i=0;i<sizeof ht35_source/sizeof *ht35_source;i++)extra+=strlen(ht35_source[i]);
    size_t len=strlen(src);if(len+extra>=4u*1024u*1024u)return 0;
    char *dst=(char*)malloc(len+extra+1);if(!dst)return 0;
    char *p=dst;
    size_t n=(size_t)(decl-src);memcpy(p,src,n);p+=n;
    for(i=0;i<sizeof ht35_source/sizeof *ht35_source;i++){n=strlen(ht35_source[i]);memcpy(p,ht35_source[i],n);p+=n;}
    n=(size_t)(end-decl);memcpy(p,decl,n);p+=n;
    n=strlen(line);memcpy(p,line,n);p+=n;
    memcpy(p,end,strlen(end)+1);
    free(*text);*text=dst;return 1;
}
