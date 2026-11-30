/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Wet boxes: host part; included by the plugin source.
 */
#include "ht_gw_wb.h"

static HtGwIbSet g_wb;                      /* the file's boxes */
static int g_wb_state;                      /* as g_ib_state: 0 not read, 1 loaded, -1 no folder, -2 no file, -3 ignored, -4 unreadable */
static unsigned long long g_wb_wtime = ~0ull, g_wb_fsize = ~0ull;
static int g_wb_looked;
static int g_wb_bad_line;                   /* the line of the last ignored file (0: the file as a whole) */
static char g_wb_bad_why[160];
static HtGwWbPick g_wb_pk;
static unsigned char g_ibw_data[HT_GW_IB_BYTES];
static unsigned g_wb_sent, g_wb_inrange;
static int g_wb_restart_said;
static char g_wb_over_map[16];
static unsigned g_wb_texts, g_wb_text_fail; /* texts that got / did not get the wet-box lines */

static const char* wb_state_text(void) {
    switch (g_wb_state) {
    case 1: return g_wb.crc_given ? "loaded (crc32 ok)" : "loaded (no CRC check)";
    case -1: return "no plugin folder";
    case -2: return "no file";
    case -3: return "ignored (a check failed)";
    case -4: return "unreadable";
    default: return "not read";
    }
}

static void wb_read(const char* why) {
    char path[600], fails[160];
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long wt, sz;
    FILE* f;
    char* buf;
    HtGwIbSet s;
    int bad = 0, i, k, start = !strcmp(why, "start");
    if (g_sh_dir_state <= 0 || !g_sh_dir[0]) {
        g_wb_state = -1;
        return;
    }
    snprintf(path, sizeof path, "%s%s", g_sh_dir, HT_GW_WB_FILE);
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (start) GW_LOGD(GW_NAME ": wet boxes (start): no %s - the shader texts stay without the wet-box lines (fix4's)", path);
        else if (g_wb_looked && g_wb_state != -2) g_api->log(GW_NAME ": wet boxes (%s): %s is gone - none sent", why, path);
        ht_gw_ib_free(&g_wb);
        g_wb_state = -2;
        g_wb_looked = 1;
        g_wb_wtime = g_wb_fsize = ~0ull;
        g_wb_restart_said = 0;
        return;
    }
    if (start) g_wb_row = 1;
    wt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (g_wb_looked && wt == g_wb_wtime && sz == g_wb_fsize) return;
    g_wb_looked = 1;
    g_wb_wtime = wt;
    g_wb_fsize = sz;
    g_wb_restart_said = 0;
    ht_gw_ib_free(&g_wb);
    g_wb_bad_line = 0;
    g_wb_bad_why[0] = 0;
    if (sz > HT_GW_IB_MAX_FILE) {
        g_wb_state = -3;
        snprintf(g_wb_bad_why, sizeof g_wb_bad_why, "over %u bytes", HT_GW_IB_MAX_FILE);
        g_api->log(GW_NAME ": wet boxes (%s): %s ignored (%llu bytes, over %u) - none sent", why, path, sz, HT_GW_IB_MAX_FILE);
        return;
    }
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    buf = f ? (char*)malloc((size_t)sz + 1u) : NULL;
    if (!f || !buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        if (f) fclose(f);
        free(buf);
        g_wb_state = -4;
        g_wb_wtime = g_wb_fsize = ~0ull; /* try again at the next load */
        g_api->log(GW_NAME ": wet boxes (%s): cannot read %s - none sent", why, path);
        return;
    }
    fclose(f);
    buf[sz] = 0;
    if (ht_gw_wb_parse(buf, (size_t)sz, &s, &bad, fails, sizeof fails) != 0) {
        free(buf);
        g_wb_state = -3;
        g_wb_bad_line = bad;
        snprintf(g_wb_bad_why, sizeof g_wb_bad_why, "%s", fails);
        g_api->log(GW_NAME ": wet boxes (%s): %s ignored - line %d: %s - the whole file unused, none sent%s", why, path, bad, fails,
                   start ? "; the shader texts stay without the wet-box lines (fix4's): fix the file and restart the game" : "");
        return;
    }
    free(buf);
    g_wb = s;
    g_wb_state = 1;
    g_ib_allowed_known = 0; /* the map set is the dry boxes' (index.txt); built again on the next frame */
    g_wb_over_map[0] = 0;
    if (start) g_wb_code = 1; /* the texts of this run carry the wet-box lines */
    {
        char per[400];
        size_t pl = 0;
        unsigned w8 = 0, w2 = 0;
        per[0] = 0;
        for (i = 0; i < HT_GW_IB_NMAPS; ++i) {
            if (!g_wb.per_map[i]) continue;
            pl += (size_t)snprintf(per + pl, pl < sizeof per ? sizeof per - pl : 0, "%s%s %d", pl ? ", " : "", HT_GW_IB_MAPS[i], g_wb.per_map[i]);
            if (pl >= sizeof per) pl = sizeof per - 1;
        }
        k = 0;
        for (i = 0; i < g_wb.n; ++i) {
            k += g_wb.box[i].np;
            if ((g_wb.box[i].flags & 9u) == 8u) ++w8;
            if (!(g_wb.box[i].flags & 9u)) ++w2;
        }
        g_api->log(GW_NAME ": wet boxes (%s): %s loaded: %d boxes (%d with an effect: %u walls only; %u with flag 0 / 2 only, no effect; %d cut "
                   "planes; %s), crc32 %08x %s%s", why, path, g_wb.n, g_wb.ground, w8, w2, k, pl ? per : "no map", g_wb.crc,
                   g_wb.crc_given ? "ok" : "not given (crc32 -): no CRC check",
                   g_wb_code ? "; up to 32 a frame (nearest within 100 m), in the indoor pool after the dry records" : "");
    }
    if (!g_wb_code) {
        g_api->log(GW_NAME ": wet boxes (%s): %s is usable now, but there was no usable file at the start, so this run's shader texts have "
                   "no wet-box lines: RESTART THE GAME to use the wet boxes (none sent until then)", why, path);
        g_wb_restart_said = 1;
    }
}

/* the texts: adds the wet-box lines to one override text (g_wb_code only) */
static void wb_text(char** text, const char* name) {
    char why[200];
    char* t;
    if (!g_wb_code || !text || !*text) return;
    t = ht_gw_wb_text(*text, why, sizeof why);
    if (!t) {
        ++g_wb_text_fail;
        g_api->log(GW_NAME ": wet boxes: %s: wet-box lines NOT added (%s): this shader keeps fix4's text (no wet box there)", name, why);
        return;
    }
    free(*text);
    *text = t;
    ++g_wb_texts;
}

static unsigned ib_frame_wb(int have_at, const float at[3], int have_block, uint32_t block, const float* vp) {
    unsigned sent = 0, nw = 0;
    const int dry_ok = g_ib_on && g_ib_state == 1 && g_ib.ground != 0 && have_at && have_block;
    const int wet_ok = g_ib_on && g_wb_state == 1 && g_wb.ground != 0 && have_at && have_block;
    g_ib_nib = 0;
    g_ib_inrange = 0;
    g_wb_hdr = 0.0f;
    g_wb_sent = 0;
    g_wb_inrange = 0;
    if (!dry_ok && !wet_ok) return 0;
    ib_maps_for(block);
    if (!g_ib_nallowed) return 0;
    if (dry_ok) {
        g_ib_inrange = ht_gw_ib_pick(&g_ib, at, vp, g_ib_allowed, HT_GW_IB_RANGE, &g_ib_pk);
        sent = g_ib_pk.sent;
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
    } else {
        unsigned k;
        memset(&g_ib_pk, 0, sizeof g_ib_pk);
        g_ib_pk.first_left = -1;
        for (k = 0; k < (unsigned)HT_GW_IB_SEND; ++k) g_ib_pk.idx[k] = -1;
    }
    memcpy(g_ibw_data, g_ib_pk.data, sizeof g_ibw_data); /* sent 0: all zeros */
    if (wet_ok) {
        const unsigned used = sent ? g_ib_pk.pack : 0u;
        g_wb_inrange = ht_gw_wb_pick(&g_wb, at, g_ib_allowed, HT_GW_WB_RANGE, used, &g_wb_pk);
        nw = g_wb_pk.sent;
        if (nw) memcpy(g_ibw_data + g_wb_pk.start, g_wb_pk.data, g_wb_pk.bytes);
        if (g_wb_inrange > nw) {
            char m[16];
            sh_mapname(block, m);
            if (strcmp(m, g_wb_over_map) != 0) {
                const HtGwIbBox* fl = g_wb_pk.first_left >= 0 ? &g_wb.box[g_wb_pk.first_left] : NULL;
                snprintf(g_wb_over_map, sizeof g_wb_over_map, "%s", m);
                g_api->log(GW_NAME ": wet boxes: %u in range within %.0f m of the drawn eye in %s: %u sent, left out %u (over %d: %u, no room "
                           "after the %u dry records: %u); nearest left out %s (logged once per map; the 1 s lines keep the count)",
                           g_wb_inrange, (double)HT_GW_WB_RANGE, m, nw, g_wb_inrange - nw, HT_GW_WB_SEND, g_wb_pk.not_cap, sent, g_wb_pk.not_pool,
                           fl ? fl->id : "-");
            }
        }
    } else {
        memset(&g_wb_pk, 0, sizeof g_wb_pk);
        g_wb_pk.first_left = -1;
    }
    if (!sent && !nw) return 0;
    if (!g_ib_written || g_ib_gpu_bytes != HT_GW_IB_BYTES || memcmp(g_ib_gpu, g_ibw_data, HT_GW_IB_BYTES) != 0) {
        if (g_api->shader_data(GW_NAME, HT_GW_IB_OFFSET, g_ibw_data, (uint32_t)HT_GW_IB_BYTES) != 0) {
            if (!g_ib_fail_logged) g_api->log(GW_NAME ": indoor boxes: shader_data refused %u bytes at %u - nib 0, no wet box", HT_GW_IB_BYTES, HT_GW_IB_OFFSET);
            g_ib_fail_logged = 1;
            g_ib_written = 0;
            return 0;
        }
        memcpy(g_ib_gpu, g_ibw_data, HT_GW_IB_BYTES);
        g_ib_gpu_bytes = HT_GW_IB_BYTES;
        g_ib_gpu_n = sent;
        g_ib_written = 1;
        ++g_ib_writes;
    }
    g_ib_nib = sent;
    g_wb_sent = nw;
    g_wb_hdr = g_wb_pk.hdr;
    return sent;
}

/* the 1 s line (log_detail): what the wet boxes send; the boxes holding the player and the wetness there */
static void wb_log_second(int have_pos, const float pos[3]) {
    char ids[300];
    size_t il = 0;
    unsigned k;
    float w = 0.0f, fl = 0.0f;
    if (!g_wb_code && !g_wb_row) return;
    ids[0] = 0;
    for (k = 0; k < g_wb_sent && k < 8u; ++k) {
        il += (size_t)snprintf(ids + il, il < sizeof ids ? sizeof ids - il : 0, "%s%s", k ? " " : "", g_wb.box[g_wb_pk.idx[k]].id);
        if (il >= sizeof ids) il = sizeof ids - 1;
    }
    if (g_wb_sent > 8u) {
        il += (size_t)snprintf(ids + il, il < sizeof ids ? sizeof ids - il : 0, " +%u", g_wb_sent - 8u);
        if (il >= sizeof ids) il = sizeof ids - 1;
    }
    if (have_pos && g_wb_sent) ht_gw_wb_eval(g_ibw_data, g_wb_hdr, pos, &w, &fl);
    GW_LOGD(GW_NAME ": wet boxes %s, file %s%s | %d in file | sent %u of %u in range within %.0f m, left out %u (over %d %u, no room %u) | "
               "%u bytes at %u (after %u dry bytes), header %.0f | first: %s | at the feet: walls %.2f floors %.2f | texts with the lines %u, without %u",
               g_ib_on ? "On" : "Off (Indoor boxes Off)", wb_state_text(), g_wb_code ? "" : " (no wet-box lines in this run's texts)",
               g_wb_state == 1 ? g_wb.n : 0, g_wb_sent, g_wb_inrange, (double)HT_GW_WB_RANGE, g_wb_inrange > g_wb_sent ? g_wb_inrange - g_wb_sent : 0u,
               HT_GW_WB_SEND, g_wb_sent ? g_wb_pk.not_cap : 0u, g_wb_sent ? g_wb_pk.not_pool : 0u, g_wb_sent ? g_wb_pk.bytes : 0u,
               HT_GW_IB_OFFSET + g_wb_pk.start, g_wb_pk.start, (double)g_wb_hdr, il ? ids : "-", (double)w, (double)fl, g_wb_texts, g_wb_text_fail);
}

static void wb_status(char* v, size_t n) {
    if (g_wb_state == 1 && g_wb_code)
        snprintf(v, n, "%d in file, sent %u, left %u%s", g_wb.n, g_wb_sent, g_wb_inrange > g_wb_sent ? g_wb_inrange - g_wb_sent : 0u,
                 g_ib_on ? "" : " (Indoor boxes Off)");
    else if (g_wb_state == 1)
        snprintf(v, n, "%d in file: restart the game", g_wb.n);
    else if (g_wb_state == -3)
        snprintf(v, n, "file unused: line %d", g_wb_bad_line);
    else if (g_wb_state == -4)
        snprintf(v, n, "file unreadable");
    else
        snprintf(v, n, "no file%s", g_wb_code ? " (none sent)" : "");
}
