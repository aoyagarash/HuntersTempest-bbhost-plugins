/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Indoor dry boxes: host part (file loading, upload, log line); included by the plugin source.
 */
#include "ht_gw_ib.h"

static int g_ib_on = 1;                     /* the Indoor boxes row: On (default) */
static HtGwIbSet g_ib;                      /* the file's boxes (n 0: none) */
static int g_ib_state;                      /* 0 not read, 1 loaded, -1 no folder, -2 no file, -3 ignored (a check), -4 unreadable */
static unsigned long long g_ib_wtime = ~0ull, g_ib_fsize = ~0ull; /* the file's write time and size at the last look (~0: absent) */
static int g_ib_looked;
static HtGwIbPick g_ib_pk;
static unsigned char g_ib_gpu[HT_GW_IB_BYTES];
static unsigned g_ib_gpu_bytes;
static unsigned g_ib_nib, g_ib_inrange, g_ib_gpu_n;
static int g_ib_written;                    /* g_ib_gpu (g_ib_gpu_n records, g_ib_gpu_bytes bytes) is on the GPU */
static unsigned g_ib_writes;
static unsigned char g_ib_allowed[HT_GW_IB_NMAPS];
static uint32_t g_ib_allowed_block;
static int g_ib_allowed_known, g_ib_nallowed;
static char g_ib_over_map[16];
static int g_ib_fail_logged;

static void ib_path(char* out, size_t n) { snprintf(out, n, "%s%s", g_sh_dir, HT_GW_IB_FILE); }

static const char* ib_state_text(void) {
    switch (g_ib_state) {
    case 1: return g_ib.crc_given ? "loaded (crc32 ok)" : "loaded (no CRC check)";
    case -1: return "no plugin folder";
    case -2: return "no file";
    case -3: return "ignored (a check failed)";
    case -4: return "unreadable";
    default: return "not read";
    }
}

static void ib_read(const char* why) {
    char path[600], fails[200];
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long wt, sz;
    FILE* f;
    char* buf;
    HtGwIbSet s;
    int bad = 0, i, k;
    if (g_sh_dir_state <= 0 || !g_sh_dir[0]) {
        if (g_ib_state != -1) g_api->log(GW_NAME ": indoor boxes: the host gave no plugin folder - none (nib 0)");
        g_ib_state = -1;
        return;
    }
    ib_path(path, sizeof path);
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (!g_ib_looked || g_ib_state != -2) g_api->log(GW_NAME ": indoor boxes (%s): no %s - none (nib 0, the 0.5.6 output)", why, path);
        ht_gw_ib_free(&g_ib);
        g_ib_state = -2;
        g_ib_looked = 1;
        g_ib_wtime = g_ib_fsize = ~0ull;
        return;
    }
    wt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (g_ib_looked && wt == g_ib_wtime && sz == g_ib_fsize) return;
    g_ib_looked = 1;
    g_ib_wtime = wt;
    g_ib_fsize = sz;
    ht_gw_ib_free(&g_ib);
    if (sz > HT_GW_IB_MAX_FILE) {
        g_ib_state = -3;
        g_api->log(GW_NAME ": indoor boxes (%s): %s ignored (%llu bytes, over %u) - none (nib 0, as without the file)", why, path, sz, HT_GW_IB_MAX_FILE);
        return;
    }
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    buf = f ? (char*)malloc((size_t)sz + 1u) : NULL;
    if (!f || !buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        if (f) fclose(f);
        free(buf);
        g_ib_state = -4;
        g_ib_wtime = g_ib_fsize = ~0ull; /* try again at the next load */
        g_api->log(GW_NAME ": indoor boxes (%s): cannot read %s - none (nib 0)", why, path);
        return;
    }
    fclose(f);
    buf[sz] = 0;
    if (ht_gw_ib_parse(buf, (size_t)sz, &s, &bad, fails, sizeof fails) != 0) {
        free(buf);
        g_ib_state = -3;
        g_api->log(GW_NAME ": indoor boxes (%s): %s ignored (line %d: %s) - none (nib 0, as without the file)", why, path, bad, fails);
        return;
    }
    free(buf);
    g_ib = s;
    g_ib_state = 1;
    g_ib_allowed_known = 0;
    g_ib_over_map[0] = 0;
    {
        char per[400];
        size_t pl = 0;
        per[0] = 0;
        for (i = 0; i < HT_GW_IB_NMAPS; ++i) {
            if (!g_ib.per_map[i]) continue;
            pl += (size_t)snprintf(per + pl, pl < sizeof per ? sizeof per - pl : 0, "%s%s %d", pl ? ", " : "", HT_GW_IB_MAPS[i], g_ib.per_map[i]);
            if (pl >= sizeof per) pl = sizeof per - 1;
        }
        k = 0;
        for (i = 0; i < g_ib.n; ++i) k += g_ib.box[i].np;
        GW_LOGD(GW_NAME ": indoor boxes (%s): %s loaded: %d boxes (%d with the ground flag, %d cut planes; %s), crc32 %08x %s", why, path, g_ib.n,
                   g_ib.ground, k, pl ? per : "no map", g_ib.crc, g_ib.crc_given ? "ok" : "not given (crc32 -): no CRC check");
    }
}

static void set_ibox(int on, const char* why) {
    on = on != 0;
    if (on == g_ib_on) return;
    g_ib_on = on;
    GW_LOGD(GW_NAME ": indoor boxes %s (%s)%s", on ? "On" : "Off", why, on ? "" : ": nib 0, the 0.5.6 output");
}

static void ib_forget_gpu(void) {
    g_ib_written = 0;
    g_ib_gpu_n = 0;
    g_ib_gpu_bytes = 0;
}

/* the maps whose boxes count: the current one and its index.txt neighbours (index.txt read here if the shelter part has not) */
static void ib_maps_for(uint32_t block) {
    char m[16];
    const ShIdx* x;
    int i, mi;
    if (g_ib_allowed_known && block == g_ib_allowed_block) return;
    memset(g_ib_allowed, 0, sizeof g_ib_allowed);
    g_ib_allowed_block = block;
    g_ib_allowed_known = 1;
    g_ib_nallowed = 0;
    sh_mapname(block, m);
    mi = ht_gw_ib_map_index(m);
    if (mi < 0) return;
    g_ib_allowed[mi] = 1;
    g_ib_nallowed = 1;
    sh_read_index();
    x = g_sh_idx_state > 0 ? sh_index_of(m) : NULL;
    for (i = 0; x && i < x->nnb; ++i) {
        const int ni = ht_gw_ib_map_index(x->nb[i]);
        if (ni >= 0 && !g_ib_allowed[ni]) {
            g_ib_allowed[ni] = 1;
            ++g_ib_nallowed;
        }
    }
}

static unsigned ib_frame(int have_at, const float at[3], int have_block, uint32_t block, const float* vp) {
    unsigned sent, bytes;
    if (g_wb_code) return ib_frame_wb(have_at, at, have_block, block, vp);
    g_ib_nib = 0;
    g_ib_inrange = 0;
    if (!g_ib_on || g_ib_state != 1 || g_ib.ground == 0 || !have_at || !have_block) return 0;
    ib_maps_for(block);
    if (!g_ib_nallowed) return 0;
    g_ib_inrange = ht_gw_ib_pick(&g_ib, at, vp, g_ib_allowed, HT_GW_IB_RANGE, &g_ib_pk);
    sent = g_ib_pk.sent;
    bytes = g_ib_pk.bytes;
    if (g_ib_inrange > sent) {
        char m[16];
        sh_mapname(block, m);
        if (strcmp(m, g_ib_over_map) != 0) {
            const HtGwIbBox* fl = g_ib_pk.first_left >= 0 ? &g_ib.box[g_ib_pk.first_left] : NULL;
            snprintf(g_ib_over_map, sizeof g_ib_over_map, "%s", m);
            GW_LOGD(GW_NAME ": indoor boxes: %u in range within %.0f m of the drawn eye in %s: %u sent (%u bytes), not sent %u (over %d: %u, "
                       "plane pool: %u); first left out %s (%s) (logged once per map; the 1 s lines keep the count)",
                       g_ib_inrange, (double)HT_GW_IB_RANGE, m, sent, g_ib_pk.pack, g_ib_inrange - sent, HT_GW_IB_SEND, g_ib_pk.not_cap, g_ib_pk.not_pool,
                       fl ? fl->id : "-", !fl ? "-" : !g_ib_pk.have_view ? "no view" : (g_ib_pk.first_left_tier & 1u) ? "not in view" : "in view");
        }
    }
    if (!sent) return 0;
    if (!g_ib_written || g_ib_gpu_bytes != bytes || memcmp(g_ib_gpu, g_ib_pk.data, bytes) != 0) {
        if (g_api->shader_data(GW_NAME, HT_GW_IB_OFFSET, g_ib_pk.data, (uint32_t)bytes) != 0) {
            if (!g_ib_fail_logged) g_api->log(GW_NAME ": indoor boxes: shader_data refused %u bytes at %u - nib 0", bytes, HT_GW_IB_OFFSET);
            g_ib_fail_logged = 1;
            g_ib_written = 0;
            return 0;
        }
        memcpy(g_ib_gpu, g_ib_pk.data, bytes);
        g_ib_gpu_bytes = bytes;
        g_ib_gpu_n = sent;
        g_ib_written = 1;
        ++g_ib_writes;
    }
    g_ib_nib = sent;
    return sent;
}

/* the 1 s line (HT's line stays HT-only): what is sent, the nearest ids, the boxes holding the player and the dryness at the feet */
static void ib_log_second(int have_pos, const float pos[3], const char* at_what) {
    char ids[300], pin[160];
    size_t il = 0, pl = 0;
    unsigned k;
    int i, npin = 0;
    ids[0] = pin[0] = 0;
    for (k = 0; k < g_ib_nib && k < 8u; ++k) {
        const HtGwIbBox* b = &g_ib.box[g_ib_pk.idx[k]];
        il += (size_t)snprintf(ids + il, il < sizeof ids ? sizeof ids - il : 0, "%s%s", k ? " " : "", b->id);
        if (il >= sizeof ids) il = sizeof ids - 1;
    }
    if (g_ib_nib > 8u) {
        il += (size_t)snprintf(ids + il, il < sizeof ids ? sizeof ids - il : 0, " +%u", g_ib_nib - 8u);
        if (il >= sizeof ids) il = sizeof ids - 1;
    }
    if (have_pos && g_ib_state == 1) {
        for (i = 0; i < g_ib.n; ++i) {
            const HtGwIbBox* b = &g_ib.box[i];
            if (!g_ib_allowed_known || !g_ib_allowed[b->map]) continue;
            if (ht_gw_ib_dry_box(b, pos) < 1.0f) continue;
            if (npin < 6) {
                pl += (size_t)snprintf(pin + pl, pl < sizeof pin ? sizeof pin - pl : 0, "%s%s%s", npin ? " " : "", b->id, (b->flags & 1u) ? "" : "(no ground flag)");
                if (pl >= sizeof pin) pl = sizeof pin - 1;
            }
            ++npin;
        }
    }
    GW_LOGD(GW_NAME ": indoor boxes %s, file %s | sent %u of %u in range within %.0f m of the %s (maps: %d), not sent %u (over %d %u, plane pool %u) | "
               "in view %u of %u%s, minor %u, %u bytes of records + planes (%u planes) | first: %s | player in %d indoor box(es)%s%s, indoor dryness at the feet %.2f | "
               "records written %u times",
               g_ib_on ? "On" : "Off", ib_state_text(), g_ib_nib, g_ib_inrange, (double)HT_GW_IB_RANGE, at_what, g_ib_nallowed,
               g_ib_inrange > g_ib_nib ? g_ib_inrange - g_ib_nib : 0u , HT_GW_IB_SEND,
               g_ib_nib ? g_ib_pk.not_cap : 0u, g_ib_nib ? g_ib_pk.not_pool : 0u, g_ib_nib ? g_ib_pk.sent_in_view : 0u, g_ib_nib ? g_ib_pk.in_view : 0u,
               g_ib_nib && g_ib_pk.have_view ? "" : " (no view: by distance)", g_ib_nib ? g_ib_pk.sent_minor : 0u, g_ib_nib ? g_ib_pk.pack : 0u,
               g_ib_nib ? g_ib_pk.planes : 0u, il ? ids : "-", npin, npin ? ": " : "", pin,
               have_pos && g_ib_nib ? (double)ht_gw_ib_dry(g_ib_pk.data, g_ib_nib, pos) : 0.0, g_ib_writes);
}
