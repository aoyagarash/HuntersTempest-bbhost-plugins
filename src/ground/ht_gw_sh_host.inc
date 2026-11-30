/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shelter layer: host part (files, window, values); included by the plugin source.
 */
#define SH_REBUILD_S 0.25
#define SH_NEAR_MOVE 8.0
#define SH_FAR_MOVE 24.0
#define SH_HEIGHT_MOVE 2.0
#define SH_PICK_NEAR 8.0
#define SH_MAX_INDEX 32
#define SH_MAX_FILE_BYTES (64u << 20)

typedef struct ShIdx {
    char map[16];
    char file[48];
    char nb[HT_GW_SH_MAX_FILES - 1][16];
    int nnb;
} ShIdx;

static char g_sh_dir[520];
static int g_sh_dir_state;
static ShIdx g_sh_idx[SH_MAX_INDEX];
static int g_sh_nidx;
static int g_sh_idx_state;          /* 0 not read, 1 read, -1 missing / unreadable */
static HtGwShFile g_sh_file[HT_GW_SH_MAX_FILES]; /* [0] the current map's, then its neighbours in index order */
static int g_sh_nfile;
static char g_sh_map[16];
static int g_sh_have;               /* g_sh_file[0] holds g_sh_map */
static float g_sh_load_code;        /* information at 4476: 1 ok, 0 nothing yet, < 0 why not (-1 no folder, -2 no index, -3 not in
                                       the index, -4 cannot read, -5 check failed) */
static HtGwShWin g_sh_win, g_sh_last;
static int g_sh_written;            /* g_sh_last is on the GPU for the current files */
static int g_sh_dirty = 1;          /* rebuild at the next frame, not waiting */
static double g_sh_cx, g_sh_cz, g_sh_py, g_sh_t_build = -1.0e9;
static uint32_t g_sh_seq;
static unsigned g_sh_builds, g_sh_writes, g_sh_builds_logged;
static double g_sh_ms_last, g_sh_ms_max;
static HtGwShStats g_sh_st;
static HtGwShO30 g_sh_o30, g_sh_o30_last;
static int g_sh_o30_written;        /* g_sh_o30_last is on the GPU */
static int g_sh_o30_live;           /* the GPU's block belongs to the current window and holds a nonzero bit: i30 = 1 */
static unsigned g_sh_o30_writes;
static int g_sh_o30_fail_logged;
static uint32_t g_sh_block_last;
static int g_sh_block_known;

static void sh_mapname(uint32_t block, char out[16]) {
    snprintf(out, 16, "m%02u_%02u_00_00", (unsigned)((block >> 24) & 0xffu), (unsigned)((block >> 16) & 0xffu));
}

static double sh_now_ms(void) {
    LARGE_INTEGER c;
    if (g_qpc_f <= 0.0) return 0.0;
    QueryPerformanceCounter(&c);
    return 1000.0 * (double)c.QuadPart / g_qpc_f;
}

static void sh_read_index(void) {
    char path[600], line[512];
    FILE* f;
    if (g_sh_idx_state) return;
    g_sh_idx_state = -1;
    if (!g_sh_dir[0]) return;
    snprintf(path, sizeof path, "%sindex.txt", g_sh_dir);
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    if (!f) {
        g_api->log(GW_NAME ": shelter: no index.txt in %s - HT boxes only on every map", g_sh_dir);
        return;
    }
    while (g_sh_nidx < SH_MAX_INDEX && fgets(line, sizeof line, f)) {
        ShIdx* x = &g_sh_idx[g_sh_nidx];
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
        if (x->map[0] == 'm' && x->file[0] && !strchr(x->file, '\\') && !strchr(x->file, '/') && !strstr(x->file, "..")) ++g_sh_nidx;
    }
    fclose(f);
    g_sh_idx_state = 1;
    GW_LOGD(GW_NAME ": shelter: index.txt in %s: %d maps", g_sh_dir, g_sh_nidx);
}

static const ShIdx* sh_index_of(const char* map) {
    int i;
    for (i = 0; i < g_sh_nidx; ++i)
        if (!strcmp(g_sh_idx[i].map, map)) return &g_sh_idx[i];
    return NULL;
}

/* reads and checks one map's file into *out; 0 ok, else a load code (-4 / -5) with the reason logged */
static int sh_read_file(const char* map, HtGwShFile* out) {
    const ShIdx* x = sh_index_of(map);
    char path[600], why[160];
    FILE* f;
    long n;
    uint8_t* buf;
    int r;
    if (!x) return -3;
    snprintf(path, sizeof path, "%s%s", g_sh_dir, x->file);
    if (fopen_s(&f, path, "rb") != 0) f = NULL;
    if (!f) {
        g_api->log(GW_NAME ": shelter: %s: cannot open %s - this map has no layer (HT boxes only)", map, path);
        return -4;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 128 || (unsigned long)n > SH_MAX_FILE_BYTES || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        g_api->log(GW_NAME ": shelter: %s: %s has a bad size - this map has no layer (HT boxes only)", map, path);
        return -4;
    }
    buf = (uint8_t*)malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(buf);
        g_api->log(GW_NAME ": shelter: %s: cannot read %s - this map has no layer (HT boxes only)", map, path);
        return -4;
    }
    fclose(f);
    r = ht_gw_sh_parse(out, buf, (size_t)n, map, why, sizeof why);
    if (r != 0) {
        free(buf);
        g_api->log(GW_NAME ": shelter: %s: %s failed the check (%d: %s) - this map has no layer (HT boxes only)", map, x->file, r, why);
        return -5;
    }
    return 0;
}

static void sh_free_all(void) {
    int i;
    for (i = 0; i < g_sh_nfile; ++i) ht_gw_sh_free(&g_sh_file[i]);
    g_sh_nfile = 0;
    g_sh_have = 0;
}

/* the files for `map`: itself first, then its neighbours (files already held are kept, the rest read) */
static void sh_use_map(const char* map, const char* why) {
    HtGwShFile nf[HT_GW_SH_MAX_FILES];
    char want[HT_GW_SH_MAX_FILES][16];
    const ShIdx* x;
    int nw = 0, i, j, n = 0, got = 0, own;
    double t0;
    if (!strcmp(map, g_sh_map) && (g_sh_have || g_sh_load_code < 0.0f)) return; /* already done for this map */
    snprintf(g_sh_map, sizeof g_sh_map, "%s", map);
    g_sh_dirty = 1;
    g_sh_written = 0;
    if (g_sh_dir_state < 0) { g_sh_load_code = -1.0f; sh_free_all(); return; }
    sh_read_index();
    if (g_sh_idx_state < 0) { g_sh_load_code = -2.0f; sh_free_all(); return; }
    x = sh_index_of(map);
    if (!x) {
        g_sh_load_code = -3.0f;
        sh_free_all();
        GW_LOGD(GW_NAME ": shelter: %s (%s): none (HT boxes only) - no file for this map in index.txt", map, why);
        return;
    }
    t0 = sh_now_ms();
    snprintf(want[nw++], 16, "%s", map);
    for (i = 0; i < x->nnb && nw < HT_GW_SH_MAX_FILES; ++i)
        if (sh_index_of(x->nb[i])) snprintf(want[nw++], 16, "%s", x->nb[i]);
    memset(nf, 0, sizeof nf);
    own = 0;
    for (i = 0; i < nw; ++i) {
        int found = -1;
        for (j = 0; j < g_sh_nfile; ++j)
            if (g_sh_file[j].buf && !strcmp(g_sh_file[j].map, want[i])) found = j;
        if (found >= 0) {
            nf[n++] = g_sh_file[found];
            memset(&g_sh_file[found], 0, sizeof g_sh_file[found]);
        } else {
            const int r = sh_read_file(want[i], &nf[n]);
            if (r == 0) {
                ++n;
                ++got;
            } else if (i == 0) {
                g_sh_load_code = (float)r;
                own = r;
            }
        }
        if (i == 0 && n == 0) break; /* the map's own file failed: no layer here (neighbours alone are not used) */
    }
    for (j = 0; j < g_sh_nfile; ++j) ht_gw_sh_free(&g_sh_file[j]);
    memcpy(g_sh_file, nf, sizeof nf);
    g_sh_nfile = n;
    g_sh_have = n > 0 && !strcmp(g_sh_file[0].map, map);
    if (g_sh_have) {
        size_t bytes = 0;
        char names[200];
        size_t nl = 0;
        names[0] = 0;
        for (i = 0; i < n; ++i) {
            bytes += g_sh_file[i].size;
            if (i) nl += (size_t)snprintf(names + nl, nl < sizeof names ? sizeof names - nl : 0, "%s%s", i > 1 ? "," : "", g_sh_file[i].map);
            if (nl >= sizeof names) nl = sizeof names - 1;
        }
        g_sh_load_code = 1.0f;
        GW_LOGD(GW_NAME ": shelter: %s (%s): ok, %d file(s) %.2f MB (%d read now, %.1f ms; CRC32 %08x; neighbours %s) | %s", map, why, n,
                   (double)bytes / 1048576.0, got, sh_now_ms() - t0, g_sh_file[0].crc, n > 1 ? names : "-", g_sh_file[0].tool);
    } else {
        (void)own;
        sh_free_all();
    }
}

static void sh_load_for(uint32_t block, const char* why) {
    char m[16];
    if (!g_sh_on) return; /* read at Shelter On */
    sh_mapname(block, m);
    sh_use_map(m, why);
    g_sh_block_last = block;
    g_sh_block_known = 1;
}

static void sh_start(void) {
    const char* d = NULL;
    if (HOST_HAS(g_api, plugin_dir) && g_api->plugin_dir) d = g_api->plugin_dir(GW_NAME);
    if (d && d[0] && strlen(d) < sizeof g_sh_dir - 16) {
        const size_t l = strlen(d);
        snprintf(g_sh_dir, sizeof g_sh_dir, "%s%sshelter\\", d, (d[l - 1] == '\\' || d[l - 1] == '/') ? "" : "\\");
        g_sh_dir_state = 1;
    } else {
        g_sh_dir_state = -1;
        g_sh_load_code = -1.0f;
    }
    GW_LOGD(GW_NAME ": shelter layer v3 (HTWS v2): %s; Shelter %s, Room edge %s; window 8192..59455 (near 64 x 64 x 1 m, far 48 x 48 x 4 m), "
               "values 4416..4479 (mode 0 = the 0.5.5c-2 output)",
               g_sh_dir_state > 0 ? g_sh_dir : "the host gave no plugin folder - HT boxes only", g_sh_on ? "On" : "Off", kSedgeNames[g_sh_edge]);
    GW_LOGD(GW_NAME ": incidence 15 (0.5.8; named Incidence 30 up to 0.5.8.3): HTWS v2 and v3 read; open30 block %u..%u (only with v3 data), i30 at 4460; Incidence 15 %s; "
               "0.5.8.2: the open30 of the height record at the pixel (table %u..%u + %u..%u, %u entries in %u buckets of 4, 2 buckets a key)",
               HT_GW_SH_O30_OFFSET, HT_GW_SH_O30_END - 1u, g_i30_on ? "On" : "Off", HT_GW_SH_O30_ENT, HT_GW_SH_O30_END - 1u, HT_GW_SH_O30X_OFFSET,
               HT_GW_SH_O30X_OFFSET + HT_GW_SH_O30X_BYTES - 1u, HT_GW_SH_ENT_N, HT_GW_SH_ENT_BUCKETS);
}

static void set_shelter(int on, const char* why) {
    on = on != 0;
    if (on == g_sh_on) return;
    g_sh_on = on;
    g_sh_dirty = 1;
    g_sh_written = 0;
    if (!on) {
        sh_free_all();
        g_sh_map[0] = 0;
        g_sh_load_code = 0.0f;
    } else if (g_sh_block_known) {
        char m[16];
        sh_mapname(g_sh_block_last, m);
        sh_use_map(m, why);
    }
    GW_LOGD(GW_NAME ": shelter %s (%s)%s", on ? "On" : "Off", why, on ? "" : ": mode 0, the 0.5.5c-2 output (files released)");
}

static void sh_o30_forget(void) {
    g_sh_o30_written = 0;
    g_sh_o30_live = 0;
    if (g_i30_on) g_sh_dirty = 1;
}

static void set_i30(int on, const char* why) {
    on = on != 0;
    if (on == g_i30_on) return;
    g_i30_on = on;
    g_sh_dirty = 1; /* the next frame builds the block (On) or drops it (Off) */
    sh_o30_forget();
    GW_LOGD(GW_NAME ": incidence 15 %s (%s)%s", on ? "On" : "Off", why,
               on ? ": HT box dryness x (1 - smoothstep(0.25, 0.75, open30)) where the .htws v3 data has open30" : ": i30 0, the 0.5.7 output");
}

static void set_sedge(int i, const char* why) {
    if (i < 0 || i > 1 || i == g_sh_edge) return;
    g_sh_edge = i;
    GW_LOGD(GW_NAME ": room edge %s (%s): the own-cell rule at strength %d", kSedgeNames[i], why, i == 0 ? 1 : 0);
}

static void sh_frame(int have_at, const float at[3], int have_pos, const float pos[3], int have_block, uint32_t block) {
    HtGwShParams* p = &g_up.s;
    double py;
    if (g_sh_on && have_block && (!g_sh_block_known || block != g_sh_block_last)) { /* a block switch without a load (m24_00 -> m24_01) */
        char m[16];
        sh_mapname(block, m);
        g_sh_block_last = block;
        g_sh_block_known = 1;
        if (strcmp(m, g_sh_map) != 0) sh_use_map(m, "block");
    }
    memset(p, 0, sizeof *p);
    if (!g_sh_on || !g_sh_have || !have_at) return;
    py = at[1];
    if (have_pos) {
        const double dx = (double)pos[0] - at[0], dy = (double)pos[1] - at[1], dz = (double)pos[2] - at[2];
        if (dx * dx + dy * dy + dz * dz <= SH_PICK_NEAR * SH_PICK_NEAR) py = (double)pos[1] + 1.6;
    }
    {
        const double mx = fmax(fabs(at[0] - g_sh_cx), fabs(at[2] - g_sh_cz));
        const int moved = mx >= SH_NEAR_MOVE || mx >= SH_FAR_MOVE || fabs(py - g_sh_py) >= SH_HEIGHT_MOVE;
        if (g_sh_dirty || (moved && g_mono - g_sh_t_build >= SH_REBUILD_S - 1.0e-9)) {
            const HtGwShFile* fl[HT_GW_SH_MAX_FILES];
            double t0, ms;
            int i;
            for (i = 0; i < g_sh_nfile; ++i) fl[i] = &g_sh_file[i];
            t0 = sh_now_ms();
            ht_gw_sh_build4(fl, g_sh_nfile, at[0], py, at[2], HT_BOXES, HT_BOX_COUNT, g_edge, &g_sh_win, g_i30_on ? &g_sh_o30 : NULL,
                            &g_sh_st);
            ms = sh_now_ms() - t0;
            g_sh_ms_last = ms;
            if (ms > g_sh_ms_max) g_sh_ms_max = ms;
            ++g_sh_builds;
            g_sh_cx = at[0];
            g_sh_cz = at[2];
            g_sh_py = py;
            g_sh_t_build = g_mono;
            g_sh_dirty = 0;
            if (!g_sh_written || memcmp(&g_sh_win, &g_sh_last, sizeof g_sh_win) != 0) {
                if (g_api->shader_data(GW_NAME, HT_GW_SH_WIN_OFFSET, &g_sh_win, (uint32_t)sizeof g_sh_win) == 0) {
                    memcpy(&g_sh_last, &g_sh_win, sizeof g_sh_win);
                    g_sh_written = 1;
                    g_sh_o30_written = 0;
                    ++g_sh_seq;
                    ++g_sh_writes;
                } else {
                    g_api->log(GW_NAME ": shelter: shader_data refused the window (%u bytes at %u)", (unsigned)sizeof g_sh_win, HT_GW_SH_WIN_OFFSET);
                    g_sh_written = 0;
                }
            }
            g_sh_o30_live = 0;
            if (g_i30_on && g_sh_written && g_sh_st.o30_any) {
                if (g_sh_o30_written && memcmp(&g_sh_o30, &g_sh_o30_last, sizeof g_sh_o30) == 0) {
                    g_sh_o30_live = 1;
                } else if (g_api->shader_data(GW_NAME, HT_GW_SH_O30_OFFSET, &g_sh_o30, HT_GW_SH_O30_BYTES) == 0 &&
                           g_api->shader_data(GW_NAME, HT_GW_SH_O30X_OFFSET, &g_sh_o30.ent[4 * HT_GW_SH_ENT_BUCKETS_A], HT_GW_SH_O30X_BYTES) == 0) {
                    memcpy(&g_sh_o30_last, &g_sh_o30, sizeof g_sh_o30);
                    g_sh_o30_written = 1;
                    g_sh_o30_live = 1;
                    ++g_sh_o30_writes;
                } else {
                    g_sh_o30_written = 0;
                    if (!g_sh_o30_fail_logged) {
                        g_api->log(GW_NAME ": shelter: shader_data refused the open30 block (%u bytes at %u, %u at %u) - i30 0 (the 0.5.7 output)",
                                   HT_GW_SH_O30_BYTES, HT_GW_SH_O30_OFFSET, HT_GW_SH_O30X_BYTES, HT_GW_SH_O30X_OFFSET);
                        g_sh_o30_fail_logged = 1;
                    }
                }
            }
            if (g_sh_builds - g_sh_builds_logged >= 1u && (g_sh_builds == 1u || g_mono - g_last_log >= g_log_s - 1.0e-9 || g_sh_builds % 32u == 0u)) {
                g_sh_builds_logged = g_sh_builds;
                GW_LOGD(GW_NAME ": shelter %s win #%u (%u written) near (%.0f, %.0f) pick y %.1f base %.3f | records in %u cells, over 2: %u near "
                           "%u far, merged %u, from neighbours %u | build %.3f ms (max %.3f) | incidence 15 %s: open30 cells %u, sky cells %u, "
                           "block %s (%u written) | height records (0.5.8.2): mixed slots %u, at boxes %u, listed %u (%u entries), not listed %u, "
                           "cut %u, sky check %u | not listed within 30 m %u, moved %u, table %u",
                           g_sh_map, g_sh_builds, g_sh_writes, g_sh_win.nearh.x0, g_sh_win.nearh.z0, py, g_sh_win.nearh.base, g_sh_st.cells_rec,
                           g_sh_st.over2, g_sh_st.over2_far, g_sh_st.merged, g_sh_st.from_nb, g_sh_ms_last, g_sh_ms_max, g_i30_on ? "On" : "Off",
                           g_sh_st.o30_cells, g_sh_st.o30_sky, g_sh_o30_live ? "live (i30 1)" : (g_i30_on ? "none (v2 data, i30 0)" : "off"),
                           g_sh_o30_writes, g_sh_st.seg_slots, g_sh_st.seg_box, g_sh_st.seg_in, g_sh_st.seg_ent, g_sh_st.seg_over, g_sh_st.seg_cut,
                           g_sh_st.sky_bad, g_sh_st.seg_over30, g_sh_st.seg_moved, HT_GW_SH_ENT_N);
            }
        }
    }
    if (!g_sh_written) { /* nothing on the GPU yet: mode 0 */
        g_sh_o30_live = 0;
        return;
    }
    p->epsTopWall = 0.15f;
    p->epsTopFloor = -0.30f;
    p->floorMargin = 0.5f;
    p->splitSoft = 0.25f;
    p->band = 4.0f;
    p->farFade = 8.0f;
    p->rule1f = g_sh_edge == 0 ? 1.0f : 0.0f;
    p->mode = 1.0f;
    p->view = (float)g_view;
    p->seq = (float)(g_sh_seq & 0xffffu);
    p->pad1 = g_i30_on && g_sh_o30_live ? 1.0f : 0.0f;
    p->mapnum = (float)(((block >> 24) & 0xffu) * 100u + ((block >> 16) & 0xffu));
    p->over2 = (float)g_sh_st.over2;
    p->crc16 = (float)(g_sh_file[0].crc & 0xffffu);
    p->load = g_sh_load_code;
}
