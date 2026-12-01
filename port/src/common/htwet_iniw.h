/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_iniw.h - w003b: writes key values into htwet.ini in place (the settings window's save path).
 * Every line is kept byte for byte (comments, blank lines, sections, unknown keys, the BOM and each line's ending); only the
 * value part of the FIRST uncommented "key = value" line of each given key is replaced (a trailing " ; comment" stays).
 * Keys that are not in the file are appended at the end under one comment line. The new text goes to "htwet.ini.htwet-new"
 * next to the file and replaces it with MoveFileExW (REPLACE_EXISTING): a reader sees the old or the new file, never half.
 * Kernel32 only, no C++ and no exceptions; the matching rule is htwet_ini.h's (keys case-insensitive). */
#pragma once
#include <windows.h>
#include "htwet_ini.h"
#include "ht20_sections.h"

#define HTWET_INIW_OUT_MAX (HTWET_INI_MAX + 2048)

/* builds the new text from old[0..len) (len < 0: no file) into out (cap HTWET_INIW_OUT_MAX); returns its length or -1 */
static __inline int htwet_iniw_build(const char* old, int len, const char* const* keys, const char* const* vals, int n, char* out,
                                     int cap)
{
    int i = 0, o = 0, k, done[32], crlf = 1, added = 0;
    if (n < 0 || n > 32 || !out || cap < 64) return -1;
    for (k = 0; k < n; k++) done[k] = 0;
#define PUT(c)                    \
    do {                          \
        if (o >= cap - 1) return -1; \
        out[o++] = (char)(c);     \
    } while (0)
    if (len > 0) {
        int e = 0;
        while (e < len && old[e] != '\n') e++;
        crlf = e < len && e > 0 && old[e - 1] == '\r';
    }
    while (len > 0 && i < len) {
        int le = i, p = i, hit = -1, a = 0, b = 0, q = 0, x;
        while (le < len && old[le] != '\n' && old[le] != '\r') le++;
        p = i;
        if (i == 0 && len >= 3 && (unsigned char)old[0] == 0xEF && (unsigned char)old[1] == 0xBB && (unsigned char)old[2] == 0xBF) p = 3;
        while (p < le && htwet_ini_ws(old[p])) p++;
        if (p < le && old[p] != ';' && old[p] != '#' && old[p] != '[') {
            for (k = 0; k < n && hit < 0; k++) {
                int kk = 0;
                if (done[k]) continue;
                q = p;
                while (keys[k][kk] && q < le && htwet_ini_lc((unsigned char)old[q]) == htwet_ini_lc((unsigned char)keys[k][kk])) { kk++; q++; }
                if (keys[k][kk]) continue;
                while (q < le && htwet_ini_ws(old[q])) q++;
                if (q >= le || old[q] != '=') continue;
                q++;
                while (q < le && htwet_ini_ws(old[q])) q++;
                a = q;
                if (a < le && old[a] == '"') { /* quoted: replace the quotes too */
                    b = a + 1;
                    while (b < le && old[b] != '"') b++;
                    if (b < le) b++;
                } else {
                    b = a;
                    while (b < le && !((old[b] == ';' || old[b] == '#') && b > a && htwet_ini_ws(old[b - 1]))) b++;
                    while (b > a && htwet_ini_ws(old[b - 1])) b--;
                }
                hit = k;
            }
        }
        if (hit >= 0) {
            const char* v = vals[hit];
            for (x = i; x < a; x++) PUT(old[x]);
            while (*v) PUT(*v++);
            for (x = b; x < le; x++) PUT(old[x]);
            done[hit] = 1;
        } else {
            for (x = i; x < le; x++) PUT(old[x]);
        }
        i = le;
        if (i < len && old[i] == '\r') { PUT('\r'); i++; }
        if (i < len && old[i] == '\n') { PUT('\n'); i++; }
    }
    for (k = 0; k < n; k++) {
        const char *s, *v;
        if (done[k]) continue;
        if (!added) {
            if (o > 0 && out[o - 1] != '\n') { if (crlf) PUT('\r'); PUT('\n'); }
            s = "; added by the settings window (w003b)";
            while (*s) PUT(*s++);
            if (crlf) PUT('\r');
            PUT('\n');
            added = 1;
        }
        for (s = keys[k]; *s; s++) PUT(*s);
        PUT(' '); PUT('='); PUT(' ');
        for (v = vals[k]; *v; v++) PUT(*v);
        if (crlf) PUT('\r');
        PUT('\n');
    }
#undef PUT
    out[o] = 0;
    return o;
}

/* writes the keys into path (see above). Returns 1, or 0 with a reason in why. */
static __inline int ht20_iniw_scoped(const char *old,int len,const char *section,const char *key,
                                     const char *val,char *out,int cap)
{
    int start=0,end=0;
    if(len<0)len=0;
    if(ht20_ini_section(old,len,section,&start,&end)){
        if(start>=cap)return -1;
        memcpy(out,old,(size_t)start);
        if(start>0 && old[start-1]!='\n' && old[start-1]!='\r')out[start++]='\n';
        int a,b;ht20_ini_section(old,len,section,&a,&b);
        int n=htwet_iniw_build(old+a,b-a,&key,&val,1,out+start,cap-start);
        if(n<0 || len-end>=cap-start-n)return -1;
        memcpy(out+start+n,old+end,(size_t)(len-end));out[start+n+len-end]=0;
        return start+n+len-end;
    }
    int g0,g1,e0,e1;
    if(!strcmp(section,HT20_GROUND_SECTION) && !ht20_ini_section(old,len,HT20_ENEMY_SECTION,&e0,&e1) &&
       !ht20_ini_section(old,len,HT20_GROUND_SECTION,&g0,&g1))
        return htwet_iniw_build(old,len,&key,&val,1,out,cap);
    if(len>=cap)return -1;
    if(len)memcpy(out,old,(size_t)len);
    int n=_snprintf_s(out+len,(size_t)(cap-len),_TRUNCATE,"\r\n[%s]\r\n%s = %s\r\n",section,key,val);
    return n<0?-1:len+n;
}

static __inline int htwet_iniw_write_impl(const wchar_t* path, const char* section, const char* const* keys, const char* const* vals, int n, char* why, int why_n)
{
    char* old = NULL;
    char* out = NULL;
    wchar_t tmp[1100];
    int len, olen, ok = 0, i;
    HANDLE h;
    DWORD put = 0;
    const char* msg = NULL;
    if (why && why_n > 0) why[0] = 0;
    if (!path || !path[0]) { msg = "no INI path"; goto fail_nobuf; }
    for (i = 0; path[i] && i < 1000; i++) tmp[i] = path[i];
    if (path[i]) { msg = "INI path too long"; goto fail_nobuf; }
    {
        static const wchar_t sfx[] = L".htwet-new";
        int j;
        for (j = 0; sfx[j]; j++) tmp[i + j] = sfx[j];
        tmp[i + j] = 0;
    }
    old = (char*)HeapAlloc(GetProcessHeap(), 0, HTWET_INI_MAX);
    out = (char*)HeapAlloc(GetProcessHeap(), 0, HTWET_INIW_OUT_MAX);
    if (!old || !out) { msg = "out of memory"; goto fail; }
    len = htwet_ini_load(path, old, HTWET_INI_MAX);
    if (len >= HTWET_INI_MAX - 1) { msg = "htwet.ini is larger than 8 KB: not written"; goto fail; }
    olen = section && n==1 ? ht20_iniw_scoped(old,len,section,keys[0],vals[0],out,HTWET_INIW_OUT_MAX) : htwet_iniw_build(old, len, keys, vals, n, out, HTWET_INIW_OUT_MAX);
    if (olen < 0 || olen >= HTWET_INI_MAX - 1) { msg = "the new text would be larger than 8 KB: not written"; goto fail; }
    h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { msg = "cannot create htwet.ini.htwet-new (folder not writable?)"; goto fail; }
    ok = WriteFile(h, out, (DWORD)olen, &put, NULL) && put == (DWORD)olen;
    if (!FlushFileBuffers(h)) ok = 0;
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp); msg = "write failed"; goto fail; }
    if (!MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp);
        ok = 0;
        msg = "htwet.ini could not be replaced (open in another program?)";
        goto fail;
    }
    HeapFree(GetProcessHeap(), 0, old);
    HeapFree(GetProcessHeap(), 0, out);
    return 1;
fail:
    if (old) HeapFree(GetProcessHeap(), 0, old);
    if (out) HeapFree(GetProcessHeap(), 0, out);
fail_nobuf:
    if (why && why_n > 0 && msg) {
        for (i = 0; msg[i] && i < why_n - 1; i++) why[i] = msg[i];
        why[i] = 0;
    }
    return 0;
}

static __inline int htwet_iniw_write(const wchar_t *path,const char *const *keys,const char *const *values,int n,char *why,int why_n)
{return htwet_iniw_write_impl(path,NULL,keys,values,n,why,why_n);}
