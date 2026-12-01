/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_shelter.c - see htwet_shelter.h. Worker thread only.
 * w007 (S0): the file checks and the window are bbhost 0.5.8.6's (src\ht\ht_gw_shelter.c, unchanged: ht_gw_sh_parse,
 * ht_gw_sh_build4); this file is the host part of its ht_gw_sh_host.inc on shadPS4: index.txt (the same columns and rules), the
 * map's file first and then its listed neighbours (at most HT_GW_SH_MAX_FILES = 8 files; a neighbour that fails is left out, the
 * map's own file failing = no layer), the rebuild rule of sh_frame, and the 64 values (w006's layout: the shader is w006's). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "htwet_shelter.h"
#include "../ht/ht_boxes.h"

#define MAX_NB 12          /* neighbours kept from index.txt (hts_neighbours: the indoor boxes' map list, w005) */
#define MAX_INDEX 64
#define SH_REBUILD_S 0.25  /* bbhost ht_gw_sh_host.inc */
#define SH_NEAR_MOVE 8.0
#define SH_FAR_MOVE 24.0
#define SH_HEIGHT_MOVE 2.0
#define SH_MAX_FILE_BYTES (64u << 20)

typedef struct IndexEnt {
    char name[16], file[64];
    int nnb;
    char nb[MAX_NB][16];
} IndexEnt;

static wchar_t g_dir[1100];
static IndexEnt g_index[MAX_INDEX];
static int g_nindex = -1; /* -1 not read, -2 missing */
static HtGwShFile g_file[HT_GW_SH_MAX_FILES]; /* [0] the map's, then its neighbours in index order (bbhost g_sh_file) */
static int g_nfile;
static HtShWindow g_win;   /* the window sent (bbhost g_sh_last) */
static HtGwShWin g_tmp;    /* the window just built (bbhost g_sh_win) */
static HtGwShO30 g_o30;    /* the open30 block of the window sent (w008: sent with it, same seq) */
static HtGwShO30 g_o30t;   /* w008: the open30 block just built */
static int g_o30_live;     /* w008: the window sent holds a nonzero open30 bit (bbhost g_sh_o30_live) */
static HtGwShStats g_bst;
static HtShStatus g_st;
static int g_have_win, g_dirty = 1;
static double g_last_build = -1.0e9, g_cx, g_cz, g_py;
static int g_enabled_last = -1;
static char g_cur[16];
static float g_edge = 0.25f;

typedef char hts_o30_fits[sizeof(HtGwShO30) == HT_GW_SH_O30_BYTES + HT_GW_SH_O30X_BYTES ? 1 : -1];

static double qpc_ms(void)
{
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}

/* ---------------------------------------------------------------- messages for the log (worker reads them) */
static char g_msg[8][220];
static int g_msg_n;
static void msg(const char* fmt, ...)
{
    va_list a;
    if (g_msg_n >= 8) return;
    va_start(a, fmt);
    _vsnprintf_s(g_msg[g_msg_n], sizeof g_msg[0], _TRUNCATE, fmt, a);
    va_end(a);
    g_msg_n++;
}
int hts_take_msg(char* out, int n)
{
    int i;
    if (g_msg_n <= 0) return 0;
    strncpy_s(out, (size_t)n, g_msg[0], _TRUNCATE);
    for (i = 1; i < g_msg_n; i++) memcpy(g_msg[i - 1], g_msg[i], sizeof g_msg[0]);
    g_msg_n--;
    return 1;
}

/* ---------------------------------------------------------------- files */
/* the whole file into a malloc'd buffer (ht_gw_sh_parse takes it; ht_gw_sh_free frees it); NULL on any failure */
static unsigned char* read_file(const wchar_t* path, uint32_t* size, uint32_t cap)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LARGE_INTEGER sz;
    unsigned char* b;
    DWORD got = 0;
    *size = 0;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (LONGLONG)cap) { CloseHandle(h); return NULL; }
    b = (unsigned char*)malloc((size_t)sz.QuadPart + 1);
    if (!b) { CloseHandle(h); return NULL; }
    if (!ReadFile(h, b, (DWORD)sz.QuadPart, &got, NULL) || got != (DWORD)sz.QuadPart) { free(b); CloseHandle(h); return NULL; }
    CloseHandle(h);
    b[got] = 0;
    *size = got;
    return b;
}

static void read_index(void)
{
    wchar_t p[1200];
    uint32_t n = 0;
    unsigned char* b;
    char* line;
    char* ctx = NULL;
    g_nindex = -2;
    if (_snwprintf_s(p, 1200, _TRUNCATE, L"%s\\index.txt", g_dir) < 0) return;
    b = read_file(p, &n, 1u << 20);
    if (!b) { msg("[shelter] %ls\\index.txt not found: no shelter layer on any map (HT boxes only)", g_dir); return; }
    g_nindex = 0;
    for (line = strtok_s((char*)b, "\r\n", &ctx); line && g_nindex < MAX_INDEX; line = strtok_s(NULL, "\r\n", &ctx)) {
        IndexEnt* e = &g_index[g_nindex];
        char* tctx = NULL;
        char* tok = strtok_s(line, " \t", &tctx);
        int col = 0;
        memset(e, 0, sizeof *e);
        for (; tok; tok = strtok_s(NULL, " \t", &tctx), col++) {
            if (col == 0) strncpy_s(e->name, sizeof e->name, tok, _TRUNCATE);
            else if (col == 1) strncpy_s(e->file, sizeof e->file, tok, _TRUNCATE);
            else if (!strncmp(tok, "neighbours=", 11)) {
                char* nctx = NULL;
                char* nb;
                for (nb = strtok_s(tok + 11, ",", &nctx); nb && e->nnb < MAX_NB; nb = strtok_s(NULL, ",", &nctx))
                    if (strcmp(nb, "-")) strncpy_s(e->nb[e->nnb++], 16, nb, _TRUNCATE);
            }
        }
        if (e->name[0] == 'm' && e->file[0] && !strchr(e->file, '\\') && !strchr(e->file, '/') && !strstr(e->file, "..")) g_nindex++;
    }
    free(b);
    msg("[shelter] index.txt: %d maps", g_nindex);
}

static const IndexEnt* index_of(const char* name)
{
    int i;
    for (i = 0; i < g_nindex; i++)
        if (!strcmp(g_index[i].name, name)) return &g_index[i];
    return NULL;
}

/* bbhost sh_read_file: reads and checks one map's file into *out; HTS_OK or a result code (why: the reason) */
static int read_map(const char* map, HtGwShFile* out, char* why, int wn)
{
    const IndexEnt* e = index_of(map);
    wchar_t p[1200];
    uint32_t n = 0;
    unsigned char* b;
    char w2[160];
    int r;
    memset(out, 0, sizeof *out);
    if (!e) { _snprintf_s(why, (size_t)wn, _TRUNCATE, "not in index.txt"); return HTS_NO_INDEX_ENTRY; }
    if (_snwprintf_s(p, 1200, _TRUNCATE, L"%s\\%S", g_dir, e->file) < 0) return HTS_NO_FILE;
    b = read_file(p, &n, SH_MAX_FILE_BYTES);
    if (!b || n < 128u) {
        free(b);
        _snprintf_s(why, (size_t)wn, _TRUNCATE, "%s missing, unreadable or a bad size", e->file);
        return HTS_NO_FILE;
    }
    r = ht_gw_sh_parse(out, b, (size_t)n, map, w2, sizeof w2);
    if (r != 0) {
        free(b);
        memset(out, 0, sizeof *out);
        _snprintf_s(why, (size_t)wn, _TRUNCATE, "%s failed the check (%d: %s)", e->file, r, w2);
        return HTS_BAD_FILE;
    }
    return HTS_OK;
}

static void free_all(void)
{
    int i;
    for (i = 0; i < g_nfile; i++) ht_gw_sh_free(&g_file[i]);
    memset(g_file, 0, sizeof g_file);
    g_nfile = 0;
}

static void map_name(uint32_t block, char* out)
{
    _snprintf_s(out, 16, _TRUNCATE, "m%02u_%02u_00_00", (block >> 24) & 0xffu, (block >> 16) & 0xffu);
}

/* w005: the indoor boxes' map list (htwet_ib.c) */
int hts_neighbours(uint32_t block, char map[16], char (*nb)[16], int max)
{
    const IndexEnt* x;
    int i, n = 0;
    map_name(block, map);
    if (g_nindex == -1 && g_dir[0]) read_index();
    x = g_nindex > 0 ? index_of(map) : NULL;
    for (i = 0; x && i < x->nnb && n < max; i++) strncpy_s(nb[n++], 16, x->nb[i], _TRUNCATE);
    return n;
}

/* bbhost sh_use_map: the files for `name` - itself first, then its neighbours (index.txt's first 7 that are listed in the index);
 * files already held are kept, the rest read; the map's own file failing = no layer (neighbours alone are not used) */
static void load_set(const char* name)
{
    HtGwShFile nf[HT_GW_SH_MAX_FILES];
    char want[HT_GW_SH_MAX_FILES][16], why[200];
    const IndexEnt* e;
    int nw = 0, i, j, n = 0, got = 0;
    double t0 = qpc_ms();
    strncpy_s(g_st.map, sizeof g_st.map, name, _TRUNCATE);
    g_st.why[0] = 0;
    g_st.ver = 0;
    if (g_nindex == -1) read_index();
    e = g_nindex > 0 ? index_of(name) : NULL;
    if (!e) {
        free_all();
        g_st.result = g_nindex < 0 ? HTS_NO_FILE : HTS_NO_INDEX_ENTRY;
        _snprintf_s(g_st.why, sizeof g_st.why, _TRUNCATE, "%s: no shelter file for this map (HT boxes only)", name);
        msg("[shelter] %s", g_st.why);
        g_st.files = 0;
        g_st.bytes = 0;
        return;
    }
    strncpy_s(want[nw++], 16, name, _TRUNCATE);
    for (i = 0; i < e->nnb && i < HT_GW_SH_MAX_FILES - 1 && nw < HT_GW_SH_MAX_FILES; i++) /* bbhost keeps the first 7 neighbours */
        if (index_of(e->nb[i])) strncpy_s(want[nw++], 16, e->nb[i], _TRUNCATE);
    memset(nf, 0, sizeof nf);
    g_st.result = HTS_OK;
    for (i = 0; i < nw; i++) {
        int found = -1;
        for (j = 0; j < g_nfile; j++)
            if (g_file[j].buf && !strcmp(g_file[j].map, want[i])) found = j;
        if (found >= 0) {
            nf[n++] = g_file[found];
            memset(&g_file[found], 0, sizeof g_file[found]);
        } else {
            const int r = read_map(want[i], &nf[n], why, (int)sizeof why);
            if (r == HTS_OK) {
                ++n;
                ++got;
            } else if (i == 0) {
                g_st.result = r;
                _snprintf_s(g_st.why, sizeof g_st.why, _TRUNCATE, "%s: %s (HT boxes only)", name, why);
            } else {
                msg("[shelter] neighbour %s of %s not used: %s", want[i], name, why);
            }
        }
        if (i == 0 && n == 0) break;
    }
    for (j = 0; j < g_nfile; j++) ht_gw_sh_free(&g_file[j]);
    memcpy(g_file, nf, sizeof nf);
    g_nfile = n;
    if (!(n > 0 && !strcmp(g_file[0].map, name))) {
        free_all();
        if (g_st.result == HTS_OK) g_st.result = HTS_BAD_FILE;
        msg("[shelter] %s", g_st.why[0] ? g_st.why : name);
        g_st.files = 0;
        g_st.bytes = 0;
        return;
    }
    g_st.files = n;
    g_st.bytes = 0;
    for (j = 0; j < n; j++) g_st.bytes += (uint32_t)g_file[j].size;
    g_st.ver = g_file[0].ver;
    g_st.load_ms = qpc_ms() - t0;
    {
        char names[200];
        size_t nl = 0;
        names[0] = 0;
        for (j = 1; j < n && nl < sizeof names - 1; j++) {
            const int k = _snprintf_s(names + nl, sizeof names - nl, _TRUNCATE, "%s%s", j > 1 ? "," : "", g_file[j].map);
            if (k < 0) break;
            nl += (size_t)k;
        }
        msg("[shelter] %s: ok, version %u, %d file(s) %.2f MB (%d read now, %.1f ms; CRC32 %08x; neighbours %s) | %.80s", name, g_file[0].ver, n,
            (double)g_st.bytes / 1048576.0, got, g_st.load_ms, g_file[0].crc, n > 1 ? names : "-", g_file[0].tool);
    }
}

/* ---------------------------------------------------------------- build */
static void build_now(double ex, double ey, double ez, HtGwShWin* w, HtGwShO30* o30, HtGwShStats* st)
{
    const HtGwShFile* fl[HT_GW_SH_MAX_FILES];
    int i;
    for (i = 0; i < g_nfile; i++) fl[i] = &g_file[i];
    (void)ht_gw_sh_build4(fl, g_nfile, ex, ey, ez, HT_BOXES, HT_BOX_COUNT, g_edge, w, o30, st);
}

/* ---------------------------------------------------------------- API */
void hts_init(const wchar_t* dir)
{
    wcsncpy_s(g_dir, 1100, dir ? dir : L"", _TRUNCATE);
    free_all();
    memset(&g_st, 0, sizeof g_st);
    g_nindex = -1;
    g_have_win = 0;
    g_dirty = 1;
    g_cur[0] = 0;
    g_enabled_last = -1;
    g_last_build = -1.0e9;
    g_msg_n = 0;
}

void hts_set_edge(float edge)
{
    if (edge == edge && edge >= 0.0f && edge <= 10.0f) g_edge = edge;
}

void hts_free(void)
{
    free_all();
    g_have_win = 0;
    g_dirty = 1;
}

int hts_step(int enabled, int have_block, uint32_t block, int have_pos, const float pos[3], double now)
{
    double ex, ey, ez, mx;
    int moved;
    if (enabled != g_enabled_last) {
        msg("[shelter] layer %s", enabled ? "on (shelter = 1)" : "off (shelter = 0: HT boxes only, the w003b look; files released)");
        if (!enabled) { free_all(); g_cur[0] = 0; g_have_win = 0; }
        g_enabled_last = enabled;
        g_dirty = 1;
    }
    if (!enabled) { g_st.mode = 0; return 0; }
    if (have_block) {
        char nm[16];
        map_name(block, nm);
        if (strcmp(nm, g_cur)) { /* a map switch (bbhost: the world load or the block): the set again, rebuild at once */
            strncpy_s(g_cur, sizeof g_cur, nm, _TRUNCATE);
            load_set(nm);
            g_have_win = 0;
            g_dirty = 1;
        }
    }
    if (!g_cur[0]) { g_st.result = HTS_NO_MAP; g_st.mode = 0; return 0; }
    if (g_st.result != HTS_OK) { g_st.mode = 0; g_have_win = 0; return 0; }
    if (!have_pos) { g_st.mode = g_have_win; return 0; }
    ex = (double)pos[0];
    ey = (double)pos[1] + 1.6; /* D5: the eye (= the player + 1.6 m here) is within 8 m of the player: the feet + 1.6 m */
    ez = (double)pos[2];
    mx = fmax(fabs(ex - g_cx), fabs(ez - g_cz));
    moved = mx >= SH_NEAR_MOVE || mx >= SH_FAR_MOVE || fabs(ey - g_py) >= SH_HEIGHT_MOVE;
    if (g_dirty || (moved && now - g_last_build >= SH_REBUILD_S - 1.0e-9)) {
        const double t0 = qpc_ms();
        memset(&g_bst, 0, sizeof g_bst);
        build_now(ex, ey, ez, &g_tmp, &g_o30t, &g_bst); /* w008: the open30 block is built with it and sent with it */
        g_cx = ex;
        g_cz = ez;
        g_py = ey;
        g_last_build = now;
        g_dirty = 0;
        g_st.builds++;
        g_st.last_ms = qpc_ms() - t0;
        if (g_st.last_ms > g_st.max_ms) g_st.max_ms = g_st.last_ms;
        g_st.near_x = g_st.far_x = (float)ex;
        g_st.near_z = g_st.far_z = (float)ez;
        g_st.pick_y = (float)ey;
        g_st.base = g_tmp.nearh.base;
        g_st.over2 = g_bst.over2;
        g_st.merged = g_bst.merged;
        g_st.o30_any = g_bst.o30_any;
        g_st.o30_cells = g_bst.o30_cells;
        g_st.o30_sky = g_bst.o30_sky;
        g_st.seg_in = g_bst.seg_in;
        g_st.seg_ent = g_bst.seg_ent;
        g_st.seg_over = g_bst.seg_over;
        if (g_bst.o30_any) g_st.o30_builds++;
        if (!g_have_win || memcmp(&g_tmp, &g_win, sizeof g_win) || memcmp(&g_o30t, &g_o30, sizeof g_o30)) { /* written only when its bytes changed (w008: or the open30 block's) */
            memcpy(&g_win, &g_tmp, sizeof g_win);
            memcpy(&g_o30, &g_o30t, sizeof g_o30);
            g_o30_live = g_bst.o30_any ? 1 : 0;
            g_st.seq++;
            g_have_win = 1;
            g_st.mode = 1;
            return 1;
        }
        g_have_win = 1;
    }
    g_st.mode = g_have_win;
    return 0;
}

const HtShWindow* hts_window(void) { return &g_win; }

const HtGwShO30* hts_o30(int* any)
{
    if (any) *any = g_have_win && g_o30_live;
    return &g_o30;
}

void hts_values(HtShValues* v, int view, float onecell, int incidence)
{
    memset(v, 0, sizeof *v);
    v->pr[0] = 0.15f; v->pr[1] = -0.30f; v->pr[2] = 0.5f; v->pr[3] = 0.25f;
    v->pb[0] = 4.0f; v->pb[1] = 8.0f; v->pb[2] = onecell; v->pb[3] = 0.0f;
    v->pm[0] = g_st.mode && g_have_win ? 1.0f : 0.0f;
    v->pm[1] = view ? 1.0f : 0.0f;
    v->pm[2] = (float)g_st.seq;
    v->pm[3] = (incidence && g_st.mode && g_have_win && g_o30_live) ? 1.0f : 0.0f; /* w008: i30 (bbhost 0.5.8 pad1 = Incidence 15 On and the
                                                                                 * window on the GPU holds a nonzero open30 bit) */
    {
        unsigned a = 0, s = 0;
        if (g_cur[0] && sscanf_s(g_cur, "m%u_%u", &a, &s) == 2) v->info[0] = (a << 8) | s;
    }
    v->info[1] = g_st.over2;
    v->info[2] = (g_nfile ? (g_file[0].crc & 0xffffu) : 0u) | ((uint32_t)g_st.result << 16);
    v->info[3] = g_st.merged;
}

void hts_status(HtShStatus* s) { *s = g_st; }

int hts_test_load(const char* map)
{
    strncpy_s(g_cur, sizeof g_cur, map, _TRUNCATE);
    load_set(map);
    g_dirty = 1;
    return g_st.result == HTS_OK;
}

int hts_test_build1(double ex, double ey, double ez, HtShWindow* out, HtGwShO30* o30)
{
    static HtGwShWin w;
    HtGwShStats st;
    if (g_st.result != HTS_OK || !g_nfile) return 0;
    memset(&st, 0, sizeof st);
    build_now(ex, ey, ez, &w, o30, &st);
    memcpy(out, &w, sizeof w);
    return 1;
}

int hts_test_build(double near_x, double near_z, double far_x, double far_z, double pick_y, HtShWindow* out)
{
    static HtShWindow f;
    if (!hts_test_build1(near_x, pick_y, near_z, out, NULL)) return 0;
    if (far_x != near_x || far_z != near_z) { /* w006's two-centre test call: the far level from its own centre */
        if (!hts_test_build1(far_x, pick_y, far_z, &f, NULL)) return 0;
        out->far_h = f.far_h;
        memcpy(out->far_c, f.far_c, sizeof out->far_c);
    }
    return 1;
}
