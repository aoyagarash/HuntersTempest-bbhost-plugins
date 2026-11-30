/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shelter layer for enemies: host part; included by the plugin source.
 */
#define ESH_REBUILD_S 0.25
#define ESH_NEAR_MOVE 8.0
#define ESH_FAR_MOVE 24.0
#define ESH_HEIGHT_MOVE 2.0
#define ESH_PICK_NEAR 8.0
#define ESH_MAX_INDEX 32
#define ESH_MAX_FILE_BYTES (64u << 20)
#define ESH_GROUND HT_EW_IB_GROUND

typedef struct EshIdx {
    char map[16];
    char file[48];
    char nb[HT_GW_SH_MAX_FILES - 1][16];
    int nnb;
} EshIdx;

static int g_esh_on = 1;             /* config shelter: On (default) / Off */
static char g_esh_dir[620];
static int g_esh_dir_state;
static EshIdx g_esh_idx[ESH_MAX_INDEX];
static int g_esh_nidx;
static int g_esh_idx_state;          /* 0 not read, 1 read, -1 missing / unreadable */
static HtGwShFile g_esh_file[HT_GW_SH_MAX_FILES]; /* [0] the current map's, then its neighbours in index order */
static int g_esh_nfile;
static char g_esh_map[16];
static int g_esh_have;               /* g_esh_file[0] holds g_esh_map */
static float g_esh_load_code;        /* 1 ok, 0 nothing yet, < 0 why not (-1 no folder, -2 no index, -3 not in the index, -4 cannot read,
                                        -5 check failed) - the ground's codes */
static HtGwShWin g_esh_win, g_esh_last; /* the window as built (the ground's bytes) / as on the GPU (cells_at + 528) */
static int g_esh_written;            /* g_esh_last is on the GPU for the current files */
static int g_esh_dirty = 1;
static double g_esh_cx, g_esh_cz, g_esh_py, g_esh_t_build = -1.0e9;
static uint32_t g_esh_seq;
static unsigned g_esh_builds, g_esh_writes, g_esh_pwrites;
static double g_esh_ms_last, g_esh_ms_max, g_esh_ms_sum;
static HtGwShStats g_esh_st;
static uint32_t g_esh_block_last;
static int g_esh_block_known;
static HtEwShPar g_esh_par, g_esh_pgpu; /* this frame's values / the GPU's */
static int g_esh_pever;
static int g_esh_fail_logged;
static unsigned long long g_esh_stamp[2][2];
static HtGwShO30 g_esh_o30;
static HtGwShO30 g_esh_o30last;
static uint64_t g_esh_o30_addr;
static uint32_t g_esh_o30_seq;
static int g_esh_o30_pend;
static unsigned g_esh_o30_waits;
static int g_esh_o30_live;
static unsigned g_esh_o30_writes;
static int g_esh_i30_built;
static int g_esh_o30_start = -1;

static void esh_mapname(uint32_t block, char out[16]) {
    snprintf(out, 16, "m%02u_%02u_00_00", (unsigned)((block >> 24) & 0xffu), (unsigned)((block >> 16) & 0xffu));
}
static double esh_now_ms(void) {
    LARGE_INTEGER c;
    if (g_qpc_f <= 0.0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        g_qpc_f = (double)f.QuadPart;
    }
    QueryPerformanceCounter(&c);
    return 1000.0 * (double)c.QuadPart / g_qpc_f;
}
static void esh_stamp_of(const char* path, unsigned long long out[2]) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    out[0] = out[1] = ~0ull;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return;
    out[0] = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    out[1] = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
}

static void esh_read_index(void) { /* the ground's sh_read_index */
    char path[700], line[512];
    FILE* f;
    if (g_esh_idx_state) return;
    g_esh_idx_state = -1;
    if (!g_esh_dir[0]) return;
    snprintf(path, sizeof path, "%sindex.txt", g_esh_dir);
    esh_stamp_of(path, g_esh_stamp[0]);
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    if (!f) {
        g_api->log(EW_NAME ": shelter map: no index.txt in %s - no map anywhere (e013's output)", g_esh_dir);
        return;
    }
    while (g_esh_nidx < ESH_MAX_INDEX && fgets(line, sizeof line, f)) {
        EshIdx* x = &g_esh_idx[g_esh_nidx];
        char* tok;
        char* ctx = NULL;
        int col = 0;
        memset(x, 0, sizeof *x);
        for (tok = strtok_s(line, " \t\r\n", &ctx); tok; tok = strtok_s(NULL, " \t\r\n", &ctx), ++col) {
            if (col == 0) snprintf(x->map, sizeof x->map, "%s", tok);
            else if (col == 1) snprintf(x->file, sizeof x->file, "%s", tok);
            else if (!strncmp(tok, "neighbours=", 11)) {
                char* nctx = NULL;
                char* n;
                for (n = strtok_s(tok + 11, ",", &nctx); n && x->nnb < HT_GW_SH_MAX_FILES - 1; n = strtok_s(NULL, ",", &nctx))
                    if (strcmp(n, "-") != 0) snprintf(x->nb[x->nnb++], 16, "%s", n);
            }
        }
        if (x->map[0] == 'm' && x->file[0] && !strchr(x->file, '\\') && !strchr(x->file, '/') && !strstr(x->file, "..")) ++g_esh_nidx;
    }
    fclose(f);
    g_esh_idx_state = 1;
    EW_LOGD(EW_NAME ": shelter map: index.txt in %s: %d maps", g_esh_dir, g_esh_nidx);
}
static const EshIdx* esh_index_of(const char* map) {
    int i;
    for (i = 0; i < g_esh_nidx; ++i)
        if (!strcmp(g_esh_idx[i].map, map)) return &g_esh_idx[i];
    return NULL;
}
/* reads and checks one map's file into *out; 0 ok, else a load code (-4 / -5) with the reason logged (the ground's sh_read_file) */
static int esh_read_file(const char* map, HtGwShFile* out) {
    const EshIdx* x = esh_index_of(map);
    char path[700], why[160];
    FILE* f;
    long n;
    uint8_t* buf;
    int r;
    if (!x) return -3;
    snprintf(path, sizeof path, "%s%s", g_esh_dir, x->file);
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    if (!f) {
        g_api->log(EW_NAME ": shelter map: %s: cannot open %s - this map has no layer (e013's output)", map, path);
        return -4;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 128 || (unsigned long)n > ESH_MAX_FILE_BYTES || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        g_api->log(EW_NAME ": shelter map: %s: %s has a bad size - this map has no layer (e013's output)", map, path);
        return -4;
    }
    buf = (uint8_t*)malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(buf);
        g_api->log(EW_NAME ": shelter map: %s: cannot read %s - this map has no layer (e013's output)", map, path);
        return -4;
    }
    fclose(f);
    r = ht_gw_sh_parse(out, buf, (size_t)n, map, why, sizeof why);
    if (r != 0) {
        free(buf);
        g_api->log(EW_NAME ": shelter map: %s: %s failed the check (%d: %s) - this map has no layer (e013's output)", map, x->file, r, why);
        return -5;
    }
    return 0;
}
static void esh_free_all(void) {
    int i;
    for (i = 0; i < g_esh_nfile; ++i) ht_gw_sh_free(&g_esh_file[i]);
    g_esh_nfile = 0;
    g_esh_have = 0;
}
/* the files for `map`: itself first, then its neighbours (files already held are kept, the rest read) - the ground's sh_use_map */
static void esh_use_map(const char* map, const char* why) {
    HtGwShFile nf[HT_GW_SH_MAX_FILES];
    char want[HT_GW_SH_MAX_FILES][16];
    const EshIdx* x;
    int nw = 0, i, j, n = 0, got = 0;
    double t0;
    if (!strcmp(map, g_esh_map) && (g_esh_have || g_esh_load_code < 0.0f)) return; /* already done for this map */
    snprintf(g_esh_map, sizeof g_esh_map, "%s", map);
    g_esh_dirty = 1;
    g_esh_written = 0;
    if (g_esh_dir_state < 0) { g_esh_load_code = -1.0f; esh_free_all(); return; }
    esh_read_index();
    if (g_esh_idx_state < 0) { g_esh_load_code = -2.0f; esh_free_all(); return; }
    x = esh_index_of(map);
    if (!x) {
        g_esh_load_code = -3.0f;
        esh_free_all();
        EW_LOGD(EW_NAME ": shelter map: %s (%s): none (e013's output) - no file for this map in index.txt", map, why);
        return;
    }
    t0 = esh_now_ms();
    snprintf(want[nw++], 16, "%s", map);
    for (i = 0; i < x->nnb && nw < HT_GW_SH_MAX_FILES; ++i)
        if (esh_index_of(x->nb[i])) snprintf(want[nw++], 16, "%s", x->nb[i]);
    memset(nf, 0, sizeof nf);
    for (i = 0; i < nw; ++i) {
        int found = -1;
        for (j = 0; j < g_esh_nfile; ++j)
            if (g_esh_file[j].buf && !strcmp(g_esh_file[j].map, want[i])) found = j;
        if (found >= 0) {
            nf[n++] = g_esh_file[found];
            memset(&g_esh_file[found], 0, sizeof g_esh_file[found]);
        } else {
            const int r = esh_read_file(want[i], &nf[n]);
            if (r == 0) {
                ++n;
                ++got;
            } else if (i == 0) {
                g_esh_load_code = (float)r;
            }
        }
        if (i == 0 && n == 0) break; /* the map's own file failed: no layer here (neighbours alone are not used) */
    }
    for (j = 0; j < g_esh_nfile; ++j) ht_gw_sh_free(&g_esh_file[j]);
    memcpy(g_esh_file, nf, sizeof nf);
    g_esh_nfile = n;
    g_esh_have = n > 0 && !strcmp(g_esh_file[0].map, map);
    if (g_esh_have) {
        size_t bytes = 0;
        char names[200], path[700];
        size_t nl = 0;
        names[0] = 0;
        for (i = 0; i < n; ++i) {
            bytes += g_esh_file[i].size;
            if (i) nl += (size_t)snprintf(names + nl, nl < sizeof names ? sizeof names - nl : 0, "%s%s", i > 1 ? "," : "", g_esh_file[i].map);
            if (nl >= sizeof names) nl = sizeof names - 1;
        }
        snprintf(path, sizeof path, "%s%s", g_esh_dir, x->file);
        esh_stamp_of(path, g_esh_stamp[1]);
        g_esh_load_code = 1.0f;
        EW_LOGD(EW_NAME ": shelter map: %s (%s): ok, %d file(s) %.2f MB (%d read now, %.1f ms; CRC32 %08x; neighbours %s) | %s", map, why, n,
                   (double)bytes / 1048576.0, got, esh_now_ms() - t0, g_esh_file[0].crc, n > 1 ? names : "-", g_esh_file[0].tool);
    } else {
        esh_free_all();
    }
}
static void esh_load_for(uint32_t block, const char* why) {
    char m[16];
    if (!g_esh_on) return;
    esh_mapname(block, m);
    if (g_esh_dir[0] && !strcmp(m, g_esh_map) && (g_esh_have || g_esh_load_code < 0.0f)) {
        unsigned long long a[2], b[2] = {~0ull, ~0ull};
        char path[700];
        const EshIdx* x;
        snprintf(path, sizeof path, "%sindex.txt", g_esh_dir);
        esh_stamp_of(path, a);
        x = esh_index_of(m);
        if (x) {
            snprintf(path, sizeof path, "%s%s", g_esh_dir, x->file);
            esh_stamp_of(path, b);
        }
        if (memcmp(a, g_esh_stamp[0], sizeof a) != 0 || (g_esh_have && memcmp(b, g_esh_stamp[1], sizeof b) != 0)) {
            EW_LOGD(EW_NAME ": shelter map: %s (%s): index.txt or the map's file changed (time or size) - read again", m, why);
            esh_free_all();
            g_esh_map[0] = 0;
            g_esh_idx_state = 0;
            g_esh_nidx = 0;
            g_esh_load_code = 0.0f;
        }
    }
    esh_use_map(m, why);
    g_esh_block_last = block;
    g_esh_block_known = 1;
}
static void esh_o30_commit(const HtEwShPar* gpu) {
    ht_ew_o30g_commit(((uint64_t)gpu->o30hi << 32) | (uint64_t)gpu->o30lo);
}
static const char* esh_o30_start_text(void) {
    switch (g_esh_o30_start) {
    case -1: return "not made - shelter Off (config shelter): no render hook registered";
    case HT_EW_O30G_START_HOOK: return "a render hook is registered to make it at the first 3D frame; it takes itself away right after";
    case HT_EW_O30G_START_NO_RENDER: return "not available - this host has no on_render: no render hook registered";
    case HT_EW_O30G_START_NO_CLOCK: return "not available - this host has no frame_info (the slots' clock): no render hook registered";
    case HT_EW_O30G_START_REFUSED: return "not available - on_render refused the hook: none registered";
    default: return "not available";
    }
}
static void esh_start(void) {
    const char* d = g_api->data_dir ? g_api->data_dir() : NULL;
    g_esh_dir[0] = 0;
    if (d && d[0] && strlen(d) < sizeof g_esh_dir - 64) {
        const size_t l = strlen(d);
        snprintf(g_esh_dir, sizeof g_esh_dir, "%s%splugins\\" ESH_GROUND "\\shelter\\", d, (d[l - 1] == '\\' || d[l - 1] == '/') ? "" : "\\");
        g_esh_dir_state = 1;
    } else {
        g_esh_dir_state = -1;
        g_esh_load_code = -1.0f;
    }
    EW_LOGD(EW_NAME ": shelter map (e014, " HT_EW_SH_ID "): %s; %s; the ground's files and window code (read only), the window at %u..%u "
               "(the ground's bytes, cells_at + %u), values %u..%u (only when they change); per pixel box(p) = max(box(p), ib, the map) where "
               "the boxes leave < 0.999 (eps %.2f m); Tint blue where the map dries",
               g_esh_dir_state > 0 ? g_esh_dir : "the host gave no data folder", g_esh_on ? "On" : "Off (config shelter) - nothing read, nothing written",
               HT_EW_SH_WIN_AT, HT_EW_SH_WIN_AT + (unsigned)sizeof(HtGwShWin) - 1u, HT_EW_SH_DELTA, HT_EW_SH_PAR_AT,
               HT_EW_SH_PAR_AT + HT_EW_SH_PAR_BYTES - 1u, (double)HT_EW_SH_CHAR_EPS);
    EW_LOGD(EW_NAME ": 1.1.0-S3: the layer along each pixel's face normal (turned toward the frame_info eye at 60048; floor-like without "
               "it): the ground's wall look-ahead and wall profile; Incidence 15 (the ground's row, now %s) inside the HT boxes: box x (1 - "
               "smoothstep(0.25, 0.75, open30)), the indoor boxes never reduced; i30 at 7608",
               g_esh_i30_row ? "On" : "Off");
    EW_LOGD(EW_NAME ": 1.1.0-S4: the ground's whole open30 block (near + far, %u bytes) in a slot of this plugin's GPU buffer (%u x %u "
               "bytes: %s), its device address at %u (the values' fifth row), o30 = the ground's at every pixel "
               "(near, band, far); rule1f (7592) = the ground's Room edge, now %s; nothing at 60064..65535",
               HT_EW_O30G_BLOCK, HT_EW_O30G_SLOTS, HT_EW_O30G_STRIDE, esh_o30_start_text(), HT_EW_SH_O30A_AT, g_esh_edge_row ? "Off" : "Smooth");
}
static void esh_put_par(void) {
    if (!g_esh_pever && g_esh_par.mode == 0.0f) return;
    if (g_esh_pever && !memcmp(&g_esh_par, &g_esh_pgpu, sizeof g_esh_par)) return;
    if (g_api->shader_data(EW_NAME, HT_EW_SH_PAR_AT, &g_esh_par, HT_EW_SH_PAR_BYTES) != 0) {
        if (!g_esh_fail_logged) g_api->log(EW_NAME ": shelter map: shader_data refused the values (%u bytes at %u)", HT_EW_SH_PAR_BYTES, HT_EW_SH_PAR_AT);
        g_esh_fail_logged = 1;
        return;
    }
    g_esh_pgpu = g_esh_par;
    esh_o30_commit(&g_esh_pgpu);
    g_esh_pever = 1;
    ++g_esh_pwrites;
}
static void esh_o30_place(void) {
    uint64_t a;
    if (!g_esh_o30_pend) return;
    if (!g_esh_i30_row || !g_esh_written) {
        g_esh_o30_pend = 0;
        return;
    }
    if (g_esh_o30_addr && memcmp(&g_esh_o30, &g_esh_o30last, sizeof g_esh_o30) == 0) {
        g_esh_o30_live = 1;
        g_esh_o30_pend = 0;
        return;
    }
    a = ht_ew_o30g_put(&g_esh_o30, g_esh_seq);
    if (!a) {
        ++g_esh_o30_waits;
        return;
    }
    memcpy(&g_esh_o30last, &g_esh_o30, sizeof g_esh_o30);
    g_esh_o30_addr = a;
    g_esh_o30_seq = g_esh_seq;
    g_esh_o30_live = 1;
    g_esh_o30_pend = 0;
    ++g_esh_o30_writes;
}
static void esh_frame(int have_at, const float at[3], int have_pos, const float pos[3], int have_block, uint32_t block) {
    HtEwShPar* p = &g_esh_par;
    double py;
    if (g_esh_on && have_block && (!g_esh_block_known || block != g_esh_block_last)) { /* a block switch without a load (m24_00 -> m24_01) */
        char m[16];
        esh_mapname(block, m);
        g_esh_block_last = block;
        g_esh_block_known = 1;
        if (strcmp(m, g_esh_map) != 0) esh_use_map(m, "block");
    }
    memset(p, 0, sizeof *p);
    if (!g_esh_on || !g_esh_have || !have_at) {
        esh_put_par();
        return;
    }
    py = at[1];
    if (have_pos) {
        const double dx = (double)pos[0] - at[0], dy = (double)pos[1] - at[1], dz = (double)pos[2] - at[2];
        if (dx * dx + dy * dy + dz * dz <= ESH_PICK_NEAR * ESH_PICK_NEAR) py = (double)pos[1] + 1.6;
    }
    {
        const double mx = fmax(fabs(at[0] - g_esh_cx), fabs(at[2] - g_esh_cz));
        const int moved = mx >= ESH_NEAR_MOVE || mx >= ESH_FAR_MOVE || fabs(py - g_esh_py) >= ESH_HEIGHT_MOVE;
        if (g_esh_dirty || g_esh_i30_built != g_esh_i30_row || (moved && g_mono - g_esh_t_build >= ESH_REBUILD_S - 1.0e-9)) {
            const HtGwShFile* fl[HT_GW_SH_MAX_FILES];
            double t0, ms;
            int i;
            for (i = 0; i < g_esh_nfile; ++i) fl[i] = &g_esh_file[i];
            t0 = esh_now_ms();
            ht_gw_sh_build4(fl, g_esh_nfile, at[0], py, at[2], HT_BOXES, HT_BOX_COUNT, g_edge, &g_esh_win, g_esh_i30_row ? &g_esh_o30 : NULL,
                            &g_esh_st);
            g_esh_i30_built = g_esh_i30_row;
            ms = esh_now_ms() - t0;
            g_esh_ms_last = ms;
            g_esh_ms_sum += ms;
            if (ms > g_esh_ms_max) g_esh_ms_max = ms;
            ++g_esh_builds;
            g_esh_cx = at[0];
            g_esh_cz = at[2];
            g_esh_py = py;
            g_esh_t_build = g_mono;
            g_esh_dirty = 0;
            {
                HtGwShWin w = g_esh_win; /* 528 bytes higher: the cells move with it */
                w.nearh.cells_at += HT_EW_SH_DELTA;
                w.farh.cells_at += HT_EW_SH_DELTA;
                if (!g_esh_written || memcmp(&w, &g_esh_last, sizeof w) != 0) {
                    if (g_api->shader_data(EW_NAME, HT_EW_SH_WIN_AT, &w, (uint32_t)sizeof w) == 0) {
                        memcpy(&g_esh_last, &w, sizeof w);
                        g_esh_written = 1;
                        ++g_esh_seq;
                        ++g_esh_writes;
                    } else {
                        if (!g_esh_fail_logged)
                            g_api->log(EW_NAME ": shelter map: shader_data refused the window (%u bytes at %u)", (unsigned)sizeof w, HT_EW_SH_WIN_AT);
                        g_esh_fail_logged = 1;
                        g_esh_written = 0;
                    }
                }
            }
            g_esh_o30_live = 0;
            g_esh_o30_pend = g_esh_i30_row && g_esh_written && g_esh_st.o30_any;
            esh_o30_place();
            if (g_esh_builds == 1u || g_esh_builds % 32u == 0u)
                EW_LOGD(EW_NAME ": shelter map %s win #%u (%u written) near (%.0f, %.0f) pick y %.1f base %.3f | records in %u cells, over 2: %u near "
                           "%u far, merged %u, from neighbours %u | build %.3f ms (max %.3f) | incidence 15 %s: block %s (%u written), table %u "
                           "entries, listed slots %u, not listed %u",
                           g_esh_map, g_esh_builds, g_esh_writes, g_esh_win.nearh.x0, g_esh_win.nearh.z0, py, g_esh_win.nearh.base, g_esh_st.cells_rec,
                           g_esh_st.over2, g_esh_st.over2_far, g_esh_st.merged, g_esh_st.from_nb, g_esh_ms_last, g_esh_ms_max,
                           g_esh_i30_row ? "On" : "Off", g_esh_o30_live ? "live (i30 1)" : (g_esh_o30_pend ? "waits for a GPU slot (i30 0)" :
                           (g_esh_i30_row ? "none (i30 0)" : "off")), g_esh_o30_writes,
                           g_esh_st.seg_ent, g_esh_st.seg_in, g_esh_st.seg_over);
        }
    }
    esh_o30_place();
    if (g_esh_written) {
        p->epsTopWall = 0.15f;
        p->epsChar = HT_EW_SH_CHAR_EPS;
        p->floorMargin = 0.5f;
        p->splitSoft = 0.25f;
        p->band = 4.0f;
        p->farFade = 8.0f;
        p->rule1f = g_esh_edge_row == HT_GW_ROWS_EDGE_SMOOTH ? 1.0f : 0.0f;
        p->mode = 1.0f;
        p->seq = (float)(g_esh_seq & 0xffffu);
        p->pad1 = g_esh_i30_row && g_esh_o30_live ? 1.0f : 0.0f;
        if (p->pad1 > 0.0f) {
            p->o30lo = (uint32_t)(g_esh_o30_addr & 0xffffffffu);
            p->o30hi = (uint32_t)(g_esh_o30_addr >> 32);
            p->o30seq = g_esh_o30_seq; /* the slot head's seq (a later window with the same block keeps the slot) */
            p->o30slot = (uint32_t)ht_ew_o30g_slot_of(g_esh_o30_addr);
        }
        p->mapnum = (float)(((block >> 24) & 0xffu) * 100u + ((block >> 16) & 0xffu));
        p->over2 = (float)g_esh_st.over2;
        p->crc16 = (float)(g_esh_file[0].crc & 0xffffu);
        p->load = g_esh_load_code;
    }
    esh_put_par();
}
static void esh_clear(void) {
    if (g_esh_pever) {
        memset(&g_esh_par, 0, sizeof g_esh_par);
        if (g_api->shader_data(EW_NAME, HT_EW_SH_PAR_AT, &g_esh_par, HT_EW_SH_PAR_BYTES) == 0) esh_o30_commit(&g_esh_par);
        g_esh_pgpu = g_esh_par;
    }
    g_esh_written = 0;
    g_esh_dirty = 1;
    g_esh_o30_pend = 0;
    g_esh_o30_live = 0;
}
static const char* esh_load_text(void) {
    if (!g_esh_on) return "Off (config shelter)";
    if (g_esh_load_code >= 1.0f) return "ok";
    if (g_esh_load_code == -1.0f) return "no data folder";
    if (g_esh_load_code == -2.0f) return "no index.txt";
    if (g_esh_load_code == -3.0f) return "no file for this map";
    if (g_esh_load_code == -4.0f) return "cannot read the file";
    if (g_esh_load_code == -5.0f) return "the file failed the check";
    return "not read yet";
}
static void esh_status(char* v, size_t n) {
    if (g_esh_have && g_esh_pgpu.mode > 0.0f)
        snprintf(v, n, "On, %.20s win #%u (%u written)", g_esh_map, g_esh_builds, g_esh_writes);
    else
        snprintf(v, n, "none: %.40s", esh_load_text());
}
static void esh_log_second(void) {
    EW_LOGD(EW_NAME ": 1s e014: shelter map %s %s, %d file(s) | windows built %u, written %u, values written %u | mode %.0f seq %.0f | build %.3f ms "
               "(max %.3f, mean %.3f) | PS rows with the shelter pieces %d (not %d) | S3 incidence 15 %s, i30 %.0f, open30 blocks written %u | "
               "S4 GPU slots %s (written %u, frames waited %u, full %u, frames in flight %u, margin %u), room edge %s",
               g_esh_map, esh_load_text(), g_esh_nfile, g_esh_builds, g_esh_writes, g_esh_pwrites, g_esh_pgpu.mode, g_esh_pgpu.seq, g_esh_ms_last,
               g_esh_ms_max, g_esh_builds ? g_esh_ms_sum / g_esh_builds : 0.0, g_esh_ps_in, g_esh_ps_out, g_esh_i30_row ? "On" : "Off",
               g_esh_pgpu.pad1, g_esh_o30_writes, ht_ew_o30g_state() > 0 ? "ready" : (ht_ew_o30g_state() < 0 ? "unavailable" : "not made yet"),
               ht_ew_o30g_writes(), g_esh_o30_waits, ht_ew_o30g_full(), ht_ew_o30g_fif(), ht_ew_o30g_margin(), g_esh_edge_row ? "Off" : "Smooth");
}
