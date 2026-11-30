/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shader cache of the two plugins: address pin plus DXC memo, settings and status.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "ht_shadercache.h"
#include "ht_dxcmemo.h"
#include "ht_hostinfo.h"
#include "ht_vkpin.h"

#define HT_SC_HOST_HAS(api, field) ((api)->size >= offsetof(BbHostApi, field) + sizeof((api)->field))

static const BbHostApi* s_api;
static char s_self[64];
static int s_active;
static int s_on;
static int s_pin;      /* ht_vkpin_install's answer (1 = hooks in) */
static int s_detail;   /* [hunters_tempest_wet] log_detail */
static char s_start[900];
static HANDLE s_mutex; /* kept open for the process's life */
static HANDLE s_peer_map;
static volatile LONG s_image_failed;
static long s_last[HT_DXCMEMO_NCOUNTS];
static int s_last_pin;
static unsigned s_last_owners;
static ULONGLONG s_tick, s_change;
static int s_reported = 1;
static char s_own[8][8]; /* the owner noted per pin slot (this run) */
static int s_other_slots;
typedef int (*PeerQ)(int);
typedef void (*PeerFrame)(void);
static PeerQ s_peer_q;
static PeerFrame s_peer_frame;
static int s_hold = 0;
static ULONGLONG s_hold_t0;

enum { SC_Q_ON = 1, SC_Q_PIN = 2, SC_Q_GROUND_READY = 3, SC_Q_IMAGE_FAILED = 4, SC_Q_ACTIVE = 5 };
typedef struct {
    uint32_t magic, size;
    uint64_t module;
} ScPeerRec;
#define SC_PEER_MAGIC 0x31435348u

static int sc_same_word(const char* a, const char* b) {
    for (; *a && *b; ++a, ++b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return 0;
    }
    return !*a && !*b;
}
/* the plugins' own truthy (ht_ground_wet_debug.c truthy) */
static int sc_truthy(const char* v) {
    return v && (atoi(v) != 0 || !strcmp(v, "true") || !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "True"));
}
/* a setting that defaults to on: only false / off / no / 0 turn it off */
static int sc_setting_on(const char* v) {
    if (!v || !v[0]) return 1;
    return !(sc_same_word(v, "false") || sc_same_word(v, "off") || sc_same_word(v, "no") || !strcmp(v, "0"));
}
static int sc_env_off(char* shown, size_t n) {
    char v[64], *b, *e;
    const DWORD l = GetEnvironmentVariableA("HT_SHADER_CACHE", v, (DWORD)sizeof v);
    if (shown && n) shown[0] = 0;
    if (!l || l >= sizeof v) return 0;
    for (b = v; *b == ' ' || *b == '\t'; ++b) {
    }
    for (e = b + strlen(b); e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'); --e) {
    }
    *e = 0;
    if (shown && n) snprintf(shown, n, "%s", b);
    return !strcmp(b, "0") || sc_same_word(b, "off") || sc_same_word(b, "false") || sc_same_word(b, "no");
}
static void sc_cfg(const char* key, char* out, size_t n) {
    const char* v = s_api && s_api->config ? s_api->config(key) : "";
    snprintf(out, n, "%s", v ? v : "");
}

static const char* sc_pin_text(int r) {
    switch (r) {
    case 1: return "on";
    case 0: return "stood down";
    case -1: return "not available (bbhost.exe has no vulkan-1.dll import it needs)";
    case -2: return "not available (an import entry could not be written)";
    default: return "not available";
    }
}
static const char* sc_memo_text(int r) {
    switch (r) {
    case 0: return "on";
    case 1: return "off";
    case 2: return "stood down (this bbhost keeps its own)";
    case 3: return "not available (bbhost.exe has no GetProcAddress import)";
    default: return "not available (error)";
    }
}

int ht_sc_active(void) { return s_active; }

static void sc_peer_name(wchar_t* b, size_t n) { _snwprintf_s(b, n, _TRUNCATE, L"Local\\HT_ShaderCache_%lu_peer", (unsigned long)GetCurrentProcessId()); }

static void sc_publish(void) {
    wchar_t name[96];
    HMODULE self = NULL;
    sc_peer_name(name, sizeof name / sizeof name[0]);
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&ht_sc_init, &self);
    s_peer_map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, (DWORD)sizeof(ScPeerRec), name);
    if (s_peer_map) {
        ScPeerRec* r = (ScPeerRec*)MapViewOfFile(s_peer_map, FILE_MAP_WRITE, 0, 0, sizeof(ScPeerRec));
        if (r) {
            r->size = (uint32_t)sizeof *r;
            r->module = (uint64_t)(uintptr_t)self;
            MemoryBarrier();
            r->magic = SC_PEER_MAGIC;
            UnmapViewOfFile(r);
        }
    }
}

static void sc_find_peer(void) {
    wchar_t name[96];
    HANDLE m;
    HMODULE mod = NULL, check = NULL;
    sc_peer_name(name, sizeof name / sizeof name[0]);
    m = OpenFileMappingW(FILE_MAP_READ, FALSE, name);
    if (!m) return;
    {
        const ScPeerRec* r = (const ScPeerRec*)MapViewOfFile(m, FILE_MAP_READ, 0, 0, sizeof(ScPeerRec));
        if (r) {
            if (r->magic == SC_PEER_MAGIC && r->size >= sizeof *r) mod = (HMODULE)(uintptr_t)r->module;
            UnmapViewOfFile(r);
        }
    }
    CloseHandle(m);
    /* a module really loaded at that address, and not this one */
    if (!mod || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)mod, &check) ||
        check != mod)
        return;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ht_sc_init, &check) &&
        check == mod)
        return;
    s_peer_q = (PeerQ)(void*)GetProcAddress(mod, "ht_shadercache_peer_v1");
    s_peer_frame = (PeerFrame)(void*)GetProcAddress(mod, "ht_shadercache_frame_v1");
}

int ht_sc_init(const BbHostApi* api, const char* self) {
    char v[160], name[64], host[128] = {0}, envv[64];
    wchar_t dir[MAX_PATH * 2];
    int pin = 0, memo = 1;
    if (!api || api->size < offsetof(BbHostApi, log) + sizeof api->log || !api->log) return 0;
    snprintf(s_self, sizeof s_self, "%s", self ? self : "?");
    if (api->version < 29 || !HT_SC_HOST_HAS(api, config) || !api->config || !HT_SC_HOST_HAS(api, plugin_dir) || !api->plugin_dir) {
        api->log("%s: shader cache off (bbhost API < 29: version %u, table %u bytes)", s_self, (unsigned)api->version, (unsigned)api->size);
        return 0;
    }
    s_api = api;
    sc_cfg(HT_SC_GROUND ".log_detail", v, sizeof v);
    s_detail = sc_truthy(v);
    {
        char key[96];
        snprintf(key, sizeof key, "plugins.%s", s_self);
        sc_cfg(key, v, sizeof v);
    }
    if (!sc_truthy(v)) {
        if (s_detail) api->log("%s: shader cache: not started (the plugin is switched off at the start)", s_self);
        return 0;
    }
    snprintf(name, sizeof name, "Local\\HT_ShaderCache_%lu", (unsigned long)GetCurrentProcessId());
    {
        HANDLE h = CreateMutexA(NULL, FALSE, name);
        if (!h) {
            api->log("%s: shader cache off (no mutex: error %lu)", s_self, (unsigned long)GetLastError());
            return 0;
        }
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(h);
            sc_find_peer();
            if (s_detail) api->log("%s: shader cache: run by the other Hunter's Tempest plugin%s", s_self, s_peer_q ? "" : " (not found)");
            return 0;
        }
        s_mutex = h;
    }
    s_active = 1;
    sc_publish();
    ht_host_version(host, sizeof host);
    sc_cfg(HT_SC_GROUND ".shader_cache", v, sizeof v);
    if (sc_env_off(envv, sizeof envv)) {
        snprintf(s_start, sizeof s_start, "%s: shader cache off (HT_SHADER_CACHE=%s)", s_self, envv);
    } else if (!sc_setting_on(v)) {
        snprintf(s_start, sizeof s_start, "%s: shader cache off ([hunters_tempest_wet] shader_cache = %s)", s_self, v);
    } else if (ht_host_is_oc1()) {
        snprintf(s_start, sizeof s_start, "%s: shader cache off (this bbhost %s keeps the shaders itself)", s_self, host[0] ? host : "?");
    } else {
        const char* pd = api->plugin_dir(HT_SC_GROUND);
        int n = 0;
        if (pd && pd[0]) {
            n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pd, -1, dir, MAX_PATH);
            if (n <= 1) n = MultiByteToWideChar(CP_ACP, 0, pd, -1, dir, MAX_PATH);
        }
        if (n <= 1) {
            snprintf(s_start, sizeof s_start, "%s: shader cache off (no plugin folder)", s_self);
        } else {
            wchar_t* c;
            size_t l;
            DWORD at;
            char d8[MAX_PATH * 3];
            for (c = dir; *c; ++c)
                if (*c == L'/') *c = L'\\';
            l = wcslen(dir);
            while (l > 3 && dir[l - 1] == L'\\') dir[--l] = 0;
            at = GetFileAttributesW(dir);
            if (at == INVALID_FILE_ATTRIBUTES || !(at & FILE_ATTRIBUTE_DIRECTORY)) {
                if (!WideCharToMultiByte(CP_UTF8, 0, dir, -1, d8, (int)sizeof d8, NULL, NULL)) snprintf(d8, sizeof d8, "?");
                snprintf(s_start, sizeof s_start, "%s: shader cache off (the plugin folder is not there: %s)", s_self, d8);
            } else {
                wcscat_s(dir, sizeof dir / sizeof dir[0], L"\\");
                wcscat_s(dir, sizeof dir / sizeof dir[0], HT_SC_FOLDER);
                CreateDirectoryW(dir, NULL);
                at = GetFileAttributesW(dir);
                if (!WideCharToMultiByte(CP_UTF8, 0, dir, -1, d8, (int)sizeof d8, NULL, NULL)) snprintf(d8, sizeof d8, "?");
                if (at == INVALID_FILE_ATTRIBUTES || !(at & FILE_ATTRIBUTE_DIRECTORY)) {
                    snprintf(s_start, sizeof s_start, "%s: shader cache off (cannot make %s)", s_self, d8);
                } else {
                    pin = ht_vkpin_install(dir, 1);
                    memo = ht_dxcmemo_install_ex(dir, 1, NULL); /* NULL: the texts of both plugins */
                    s_pin = pin;
                    s_on = 1;
                    snprintf(s_start, sizeof s_start, "%s: shader cache on (%s): address pin %s, shader memo %s; bbhost %s", s_self, d8,
                             sc_pin_text(pin), sc_memo_text(memo), host[0] ? host : "?");
                }
            }
        }
    }
    api->log("%s", s_start);
    if (s_on && s_detail) {
        char b[2048];
        ht_vkpin_status(b, sizeof b);
        api->log("%s: %s", s_self, b);
        ht_dxcmemo_status(b, sizeof b);
        api->log("%s: %s", s_self, b);
    }
    return 0;
}

static const char* sc_tag_of(unsigned m) {
    if ((m & 3u) == 3u || ((m & 4u) && (m & 3u))) return "mixed";
    if (m & 1u) return "ground";
    if (m & 2u) return "enemy";
    if (m & 4u) return "other";
    return NULL;
}
static void sc_owner_step(void) {
    unsigned long long a[8];
    int n, k, other = 0;
    if (s_pin != 1) return;
    n = ht_vkpin_slot_addresses(a, 8);
    for (k = 0; k < n && k < 8; ++k) {
        const char* tag = a[k] ? sc_tag_of(ht_dxcmemo_owner_mask(a[k])) : NULL;
        if (!tag) continue;
        if (!strcmp(tag, "other")) ++other;
        if (strcmp(s_own[k], tag) != 0) {
            snprintf(s_own[k], sizeof s_own[k], "%s", tag);
            if (ht_vkpin_note_owner(k, tag)) {
                char t[300];
                ht_vkpin_order_text(t, sizeof t);
                s_api->log("%s: shader cache: slot order changed (%s): this start's pipelines for the moved slots are built again", s_self, t);
            }
        }
    }
    s_other_slots = other;
}

static void sc_counts_line(const char* why) {
    char pin[1600], memo[2400], own[300], line[4600];
    const char* pre;
    long c[HT_DXCMEMO_NCOUNTS];
    ht_dxcmemo_counts(c);
    ht_vkpin_status(pin, sizeof pin);
    ht_dxcmemo_status(memo, sizeof memo);
    own[0] = 0;
    if (s_pin == 1) ht_vkpin_order_text(own, sizeof own);
    pre = strstr(memo, "; prebuilt ");
    snprintf(line, sizeof line,
             "%s: shader cache (%s): %ld HT shaders from the memo (%ld this PC's, %ld shipped), %ld compiled by DXC, %ld records kept; "
             "known DXC failures %ld from the memo, %ld kept now; DXC ran %ld times for HT texts; slots %s%s; %s | %s",
             s_self, why, c[0] + c[1] + c[10], c[0] + c[10], c[1], c[2], c[5], c[7], c[6], c[11], own[0] ? own : "-",
             s_other_slots ? " (a slot named other is another plugin's shader data, not Hunter's Tempest's)" : "", pre ? pre + 2 : "prebuilt -",
             pin);
    s_api->log("%s", line);
    if (s_detail) s_api->log("%s: %s", s_self, memo);
}

static void sc_frame_impl(void) {
    ULONGLONG now;
    long c[HT_DXCMEMO_NCOUNTS];
    int pn;
    unsigned ow;
    char pb[8];
    if (!s_active || !s_on || !s_api) return;
    now = GetTickCount64();
    if (now - s_tick < 1000u) return;
    s_tick = now;
    sc_owner_step();
    ht_dxcmemo_counts(c);
    pn = ht_vkpin_status(pb, sizeof pb);
    ow = ht_dxcmemo_owners_seen();
    if (memcmp(c, s_last, sizeof c) != 0 || pn != s_last_pin || ow != s_last_owners) {
        if (pn != s_last_pin && s_detail) {
            char b[1600];
            ht_vkpin_status(b, sizeof b);
            s_api->log("%s: %s", s_self, b);
        }
        memcpy(s_last, c, sizeof c);
        s_last_pin = pn;
        s_last_owners = ow;
        s_change = now;
        s_reported = 0;
    } else if (!s_reported && now - s_change >= HT_SC_SETTLE_MS) {
        s_reported = 1;
        sc_counts_line("quiet for 10 s");
    }
}

void ht_sc_frame(void) {
    if (s_active) {
        sc_frame_impl();
        return;
    }
    if (s_peer_q && s_peer_frame && s_peer_q(SC_Q_IMAGE_FAILED)) s_peer_frame();
}

void ht_sc_option(const char* value) {
    if (s_api && s_detail)
        s_api->log("%s: shader cache %s from the next start (row Shader cache; this start keeps what it began with)", HT_SC_GROUND,
                   sc_setting_on(value) ? "On" : "Off");
}

static int sc_ground_ready(void) {
    const unsigned seen = ht_dxcmemo_owners_seen();
    unsigned long long a[1];
    if (s_image_failed) return 1; /* the ground plugin is gone: it makes no shader data */
    if (seen & 1u) return 1;
    return (!ht_dxcmemo_installed() || !ht_dxcmemo_dxc_seen()) && ht_vkpin_slot_addresses(a, 1) >= 1;
}

int ht_sc_hold_overrides(void) {
    ULONGLONG now;
    if (s_hold == 2) return 0;
    if (s_active || !s_peer_q || !s_peer_q(SC_Q_PIN)) {
        if (s_hold == 1 && s_api && s_detail) s_api->log("%s: shader cache: overrides start (the address pin does not run)", s_self);
        s_hold = 2;
        return 0;
    }
    now = GetTickCount64();
    if (!s_hold) {
        s_hold = 1;
        s_hold_t0 = now;
        if (s_api && s_detail) s_api->log("%s: shader cache: first override waits for the ground plugin's shader data (at most %u s)", s_self, HT_SC_HOLD_MS / 1000u);
    }
    if (s_peer_q(SC_Q_GROUND_READY)) {
        if (s_api && s_detail)
            s_api->log("%s: shader cache: overrides start: the ground plugin's shader data exists (waited %.1f s)", s_self, (double)(now - s_hold_t0) / 1000.0);
        s_hold = 2;
        return 0;
    }
    if (now - s_hold_t0 >= HT_SC_HOLD_MS) {
        if (s_api)
            s_api->log("%s: shader cache: the ground plugin made no shader data within %u s: overrides start now (the slot order may differ from the last start)",
                       s_self, HT_SC_HOLD_MS / 1000u);
        s_hold = 2;
        return 0;
    }
    return 1;
}

int ht_sc_image_rc(int rc) {
    if (rc != 0 && s_active && s_api) {
        InterlockedExchange(&s_image_failed, 1);
        s_api->log("%s: shader cache: this plugin's image phase failed (%d) and bbhost unloads it; the cache keeps serving, and its counts "
                   "line comes from the other Hunter's Tempest plugin while that one runs",
                   s_self, rc);
    }
    return rc;
}

__declspec(dllexport) int ht_shadercache_peer_v1(int q) {
    switch (q) {
    case SC_Q_ON: return s_active && s_on;
    case SC_Q_PIN: return s_active && s_on && s_pin == 1 && ht_vkpin_installed();
    case SC_Q_GROUND_READY: return sc_ground_ready();
    case SC_Q_IMAGE_FAILED: return s_image_failed ? 1 : 0;
    case SC_Q_ACTIVE: return s_active;
    default: return 0;
    }
}
__declspec(dllexport) void ht_shadercache_frame_v1(void) { sc_frame_impl(); }
/* For offline hosts: the enemy's wait as the enemy plugin asks it. */
__declspec(dllexport) int ht_shadercache_hold_v1(void) { return ht_sc_hold_overrides(); }
/* For offline hosts: what the plugin's on_frame does first (ht_sc_frame). */
__declspec(dllexport) void ht_shadercache_tick_v1(void) { ht_sc_frame(); }
/* For offline hosts: as the plugin's image phase would end with rc. */
__declspec(dllexport) int ht_shadercache_image_rc_v1(int rc) { return ht_sc_image_rc(rc); }

/* For offline hosts: the start line and both parts' status, one line. */
__declspec(dllexport) size_t ht_shadercache_status_v1(char* buf, size_t n) {
    char pin[1600], memo[2400], own[300];
    int len;
    long c[HT_DXCMEMO_NCOUNTS];
    if (!buf || !n) return 0;
    pin[0] = memo[0] = own[0] = 0;
    if (s_on) {
        ht_vkpin_status(pin, sizeof pin);
        ht_dxcmemo_status(memo, sizeof memo);
        if (s_pin == 1) ht_vkpin_order_text(own, sizeof own);
    }
    ht_dxcmemo_counts(c);
    len = snprintf(buf, n,
                   "active %d on %d by %s | start: %s | counts user %ld prebuilt %ld compiled %ld passed %ld failed %ld stored %ld failstored %ld "
                   "failhits %ld failnotkept %ld exactstored %ld exacthits %ld dxc %ld | hold %d imagefailed %d peer %d | slots %s | %s | %s",
                   s_active, s_on, s_self[0] ? s_self : "-", s_start[0] ? s_start : "-", c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8],
                   c[9], c[10], c[11], s_hold, (int)s_image_failed, s_peer_q != NULL, own[0] ? own : "-", memo, pin);
    return len < 0 ? 0 : (size_t)len < n ? (size_t)len : n - 1;
}
