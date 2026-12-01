/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_ib.c - see htwet_ib.h (w005: bbhost 0.5.7 ht_gw_ib_host.inc on the shadPS4 worker). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "htwet_ib.h"
#include "htwet_shelter.h"

#define IB_MSGS 8
#define IB_MAX_NB 8

static wchar_t g_dir[1100];
static HtGwIbSet g_set;
static int g_state;                 /* HTIB_* */
static int g_tmpl = -1;             /* -1 not chosen yet */
static int g_on = 1;
static unsigned long long g_wtime = ~0ull, g_fsize = ~0ull;
static int g_looked;
static int g_bad_line;
static char g_why[160];
static unsigned g_reads;
static unsigned char g_data[HT_GW_IB_BYTES], g_last[HT_GW_IB_BYTES]; /* w008: the 3072 bytes at slot 4608 */
static int g_idx[HT_GW_IB_SEND];
static unsigned g_nib, g_inrange, g_last_n, g_writes;
static unsigned char g_allowed[HT_GW_IB_NMAPS];
static uint32_t g_allowed_block = 0xffffffffu;
static int g_allowed_known, g_nallowed;
static char g_map[16], g_over_map[16];
static int g_last_area = -1;
static float g_feet[3];
static int g_have_feet;
static char g_msg[IB_MSGS][640]; /* r3: 640 (was 300): a long DLL folder path cut the wet-box lines' ends */
static int g_msg_r, g_msg_w;

static void msg(const char* fmt, ...)
{
    va_list ap;
    if (g_msg_w - g_msg_r >= IB_MSGS) return; /* full: drop (the 1 s line keeps the state) */
    va_start(ap, fmt);
    _vsnprintf_s(g_msg[g_msg_w % IB_MSGS], sizeof g_msg[0], _TRUNCATE, fmt, ap);
    va_end(ap);
    g_msg_w++;
}

int htib_take_msg(char* out, int n)
{
    if (g_msg_r == g_msg_w || n <= 0) return 0;
    strncpy_s(out, (size_t)n, g_msg[g_msg_r % IB_MSGS], _TRUNCATE);
    g_msg_r++;
    return 1;
}

const char* htib_state_text(int state)
{
    switch (state) {
    case HTIB_LOADED: return g_set.crc_given ? "loaded (crc32 ok)" : "loaded (no CRC check)";
    case HTIB_NO_FOLDER: return "no folder";
    case HTIB_NO_FILE: return "no file";
    case HTIB_IGNORED: return "ignored (a check failed)";
    case HTIB_UNREADABLE: return "unreadable";
    default: return "not read";
    }
}

void htib_init(const wchar_t* shelter_dir)
{
    wcsncpy_s(g_dir, 1100, shelter_dir ? shelter_dir : L"", _TRUNCATE);
}

/* reads the file when it is new or its write time / size changed (why: start / map change) */
static void ib_read(const char* why)
{
    wchar_t path[1200];
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long wt, sz;
    HANDLE h;
    char* buf;
    DWORD got = 0;
    HtGwIbSet s;
    int bad = 0, i, k;
    char fails[200];
    if (!g_dir[0] || _snwprintf_s(path, 1200, _TRUNCATE, L"%s\\%s", g_dir, HTIB_FILE_W) < 0) {
        if (g_state != HTIB_NO_FOLDER) msg("[ib] indoor boxes: no htwet_shelter folder name - none (nib 0)");
        g_state = HTIB_NO_FOLDER;
        return;
    }
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        if (!g_looked || g_state != HTIB_NO_FILE) msg("[ib] indoor boxes (%s): no %ls - none (nib 0, the w004c output)", why, path);
        ht_gw_ib_free(&g_set);
        g_state = HTIB_NO_FILE;
        g_looked = 1;
        g_wtime = g_fsize = ~0ull;
        return;
    }
    wt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (g_looked && wt == g_wtime && sz == g_fsize) return; /* unchanged since the last read */
    g_looked = 1;
    g_wtime = wt;
    g_fsize = sz;
    ht_gw_ib_free(&g_set);
    g_allowed_known = 0;
    g_over_map[0] = 0;
    if (sz > HT_GW_IB_MAX_FILE) {
        g_state = HTIB_IGNORED;
        g_bad_line = 0;
        _snprintf_s(g_why, sizeof g_why, _TRUNCATE, "%llu bytes, over %u", sz, HT_GW_IB_MAX_FILE);
        msg("[ib] indoor boxes (%s): %ls ignored (%s) - none (nib 0, as without the file)", why, path, g_why);
        return;
    }
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    buf = h != INVALID_HANDLE_VALUE ? (char*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)sz + 1u) : NULL;
    if (h == INVALID_HANDLE_VALUE || !buf || !ReadFile(h, buf, (DWORD)sz, &got, NULL) || got != (DWORD)sz) {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (buf) HeapFree(GetProcessHeap(), 0, buf);
        g_state = HTIB_UNREADABLE;
        g_wtime = g_fsize = ~0ull; /* try again at the next look */
        msg("[ib] indoor boxes (%s): cannot read %ls - none (nib 0)", why, path);
        return;
    }
    CloseHandle(h);
    buf[sz] = 0;
    if (ht_gw_ib_parse(buf, (size_t)sz, &s, &bad, fails, sizeof fails) != 0) {
        HeapFree(GetProcessHeap(), 0, buf);
        g_state = HTIB_IGNORED;
        g_bad_line = bad;
        strncpy_s(g_why, sizeof g_why, fails, _TRUNCATE);
        msg("[ib] indoor boxes (%s): %ls ignored (line %d: %s) - none (nib 0, as without the file)", why, path, bad, fails);
        return;
    }
    HeapFree(GetProcessHeap(), 0, buf);
    g_set = s;
    g_state = HTIB_LOADED;
    g_bad_line = 0;
    g_why[0] = 0;
    g_reads++;
    {
        char per[400];
        size_t pl = 0;
        per[0] = 0;
        for (i = 0; i < HT_GW_IB_NMAPS; ++i) {
            int r;
            if (!g_set.per_map[i]) continue;
            r = _snprintf_s(per + pl, sizeof per - pl, _TRUNCATE, "%s%s %d", pl ? ", " : "", HT_GW_IB_MAPS[i], g_set.per_map[i]);
            if (r < 0) break;
            pl += (size_t)r;
        }
        k = 0;
        for (i = 0; i < g_set.n; ++i) k += g_set.box[i].np;
        msg("[ib] indoor boxes (%s): %ls loaded: %d boxes (%d with the ground flag, %d cut planes; %s), crc32 %08x %s", why, path, g_set.n,
            g_set.ground, k, pl ? per : "no map", g_set.crc, g_set.crc_given ? "ok" : "not given (crc32 -): no CRC check");
    }
}

int htib_start(int patch, int ini_on)
{
    if (g_tmpl >= 0) return g_tmpl;
    g_on = ini_on != 0;
    ib_read("start");
    g_tmpl = patch && g_state == HTIB_LOADED && g_set.ground > 0; /* w008: the template is WET-16 always; tmpl = the file is in use */
    msg("[ib] indoor boxes this run: %s (patch %d, indoor_boxes %d at the start, file %s, %d box(es) with the ground flag; floors HTGW-WET-16, "
        "up to %d records of 32 bytes, pick by distance)",
        g_tmpl ? "in use" : "none", patch, ini_on, htib_state_text(g_state), g_state == HTIB_LOADED ? g_set.ground : 0, HT_GW_IB_SEND);
    return g_tmpl;
}

int htib_tmpl(void) { return g_tmpl > 0; }

static void maps_for(uint32_t block)
{
    char nb[IB_MAX_NB][16];
    int i, n, mi;
    if (g_allowed_known && block == g_allowed_block) return;
    memset(g_allowed, 0, sizeof g_allowed);
    g_allowed_block = block;
    g_allowed_known = 1;
    g_nallowed = 0;
    n = hts_neighbours(block, g_map, nb, IB_MAX_NB);
    mi = ht_gw_ib_map_index(g_map);
    if (mi < 0) return;
    g_allowed[mi] = 1;
    g_nallowed = 1;
    for (i = 0; i < n; i++) {
        const int ni = ht_gw_ib_map_index(nb[i]);
        if (ni >= 0 && !g_allowed[ni]) {
            g_allowed[ni] = 1;
            g_nallowed++;
        }
    }
}

typedef struct IbDist { float d2; int idx; } IbDist;
static int ib_dist_cmp(const void* a, const void* b)
{
    const IbDist* x = (const IbDist*)a;
    const IbDist* y = (const IbDist*)b;
    if (x->d2 < y->d2) return -1;
    if (x->d2 > y->d2) return 1;
    return x->idx - y->idx;
}

/* w008: w007's order (box distance, file order) + bbhost 0.5.8.5's 64 cap, pool rule and packing (ht_gw_ib.c ht_gw_ib_pick 432-476) */
unsigned htib_pick_dist(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range,
                        unsigned char data[HT_GW_IB_BYTES], int idx[HT_GW_IB_SEND], unsigned* sent, unsigned* not_pool)
{
    static IbDist cand[HT_GW_IB_TOTAL];
    static int take_idx[HT_GW_IB_SEND];
    const float r2 = range * range;
    unsigned n = 0, take = 0, planes = 0, k, pos, np_left = 0;
    int i;
    memset(data, 0, HT_GW_IB_BYTES);
    for (k = 0; k < (unsigned)HT_GW_IB_SEND; ++k) take_idx[k] = -1;
    for (i = 0; s && i < s->n && n < (unsigned)HT_GW_IB_TOTAL; ++i) {
        const HtGwIbBox* b = &s->box[i];
        float d2;
        if (!(b->flags & 1u) || !allowed[b->map]) continue;
        d2 = ht_gw_ib_dist2(b, at);
        if (!(d2 <= r2)) continue;
        cand[n].d2 = d2;
        cand[n].idx = i;
        ++n;
    }
    qsort(cand, n, sizeof cand[0], ib_dist_cmp);
    for (k = 0; k < n; ++k) {
        const HtGwIbBox* b = &s->box[cand[k].idx];
        const unsigned np = (unsigned)(b->np < 0 ? 0 : b->np);
        if (take >= (unsigned)HT_GW_IB_SEND) continue;
        if (HT_GW_IB_REC_BYTES * (take + 1u) + HT_GW_IB_PLANE_BYTES * (planes + np) > HT_GW_IB_PACK_BYTES) { ++np_left; continue; }
        take_idx[take++] = cand[k].idx;
        planes += np;
    }
    for (k = 0; k < take; ++k) {
        HtGwIbRec r;
        ht_gw_ib_record(&s->box[take_idx[k]], &r);
        memcpy(data + HT_GW_IB_REC_BYTES * k, &r, sizeof r);
    }
    pos = HT_GW_IB_REC_BYTES * take;
    for (k = 0; k < take; ++k) {
        const HtGwIbBox* b = &s->box[take_idx[k]];
        int j;
        data[HT_GW_IB_PACK_BYTES + k] = (unsigned char)((pos - HT_GW_IB_REC_BYTES * take) / HT_GW_IB_PLANE_BYTES);
        for (j = 0; j < b->np && j < HT_GW_IB_PLANES; ++j) {
            memcpy(data + pos, b->pl[j], HT_GW_IB_PLANE_BYTES);
            pos += HT_GW_IB_PLANE_BYTES;
        }
    }
    if (idx) memcpy(idx, take_idx, sizeof take_idx);
    if (sent) *sent = take;
    if (not_pool) *not_pool = np_left;
    return n;
}

/* w009 (stage 3): the ENEMY indoor boxes in bbhost e015's layout 2 (e015 ht_ib64.h: uint4 count, generation, layout 2,
 * 2 | nph << 16; box j at 16 + 32 j: centre xyz, cos yaw; half sizes xyz, sin yaw; the boxes with planes first, each group in file
 * order; box j < nph's 4 plane slots (unused: 0 0 0 -1) at 16 + 32 n + 64 j; 32 n + 64 nph <= 3072, n <= 64). The PICK stays w007's
 * as the ground's (the task: the same pick as w008 / w007): flag 2, the box distance to `at` within `range`, ties by file order, the
 * 64 cap, a box that does not fit the bytes left out whole and the next ones tried (e015's budget rule); bbhost's view tiers and
 * 'low boxes last' are stage S5 (as the ground's). */
static const HtGwIbSet* g_erec_set;
static int erec_cmp(const void* a, const void* b)
{
    const int x = *(const int*)a, y = *(const int*)b;
    const int px = g_erec_set->box[x].np > 0, py = g_erec_set->box[y].np > 0;
    if (px != py) return py - px;
    return x - y;
}
unsigned htib_pick_enemy(const HtGwIbSet* s, const float at[3], const unsigned char allowed[HT_GW_IB_NMAPS], float range,
                         unsigned char out[HTIB_E_BYTES], int idx[HTIB_E_MAX], unsigned* sent, unsigned* over)
{
    static IbDist cand[HT_GW_IB_TOTAL];
    const float r2 = range * range;
    unsigned n = 0, take = 0, nph = 0, k, left = 0;
    uint32_t* hdr = (uint32_t*)out;
    float* w = (float*)(out + 16);
    int order[HTIB_E_MAX];
    int i;
    memset(out, 0, HTIB_E_BYTES);
    for (k = 0; k < HTIB_E_MAX; ++k) order[k] = -1;
    for (i = 0; s && i < s->n && n < (unsigned)HT_GW_IB_TOTAL; ++i) {
        const HtGwIbBox* b = &s->box[i];
        float d2;
        if (!(b->flags & 2u) || !allowed[b->map]) continue;
        d2 = ht_gw_ib_dist2(b, at);
        if (!(d2 <= r2)) continue;
        cand[n].d2 = d2;
        cand[n].idx = i;
        ++n;
    }
    qsort(cand, n, sizeof cand[0], ib_dist_cmp);
    for (k = 0; k < n; ++k) {
        const HtGwIbBox* b = &s->box[cand[k].idx];
        const unsigned hp = b->np > 0 ? 1u : 0u;
        if (take >= HTIB_E_MAX || 32u * (take + 1u) + 64u * (nph + hp) > 3072u) { ++left; continue; }
        order[take++] = cand[k].idx;
        nph += hp;
    }
    g_erec_set = s;
    qsort(order, take, sizeof order[0], erec_cmp);
    for (k = 0; k < take; ++k) {
        const HtGwIbBox* b = &s->box[order[k]];
        float* r = w + 8u * k;
        r[0] = b->c[0]; r[1] = b->c[1]; r[2] = b->c[2]; r[3] = b->cos_yaw;
        r[4] = b->h[0]; r[5] = b->h[1]; r[6] = b->h[2]; r[7] = b->sin_yaw;
        if (k < nph) {
            float* q = w + 8u * take + 16u * k;
            int j;
            for (j = 0; j < HT_GW_IB_PLANES; ++j) {
                if (j < b->np) { q[4 * j] = b->pl[j][0]; q[4 * j + 1] = b->pl[j][1]; q[4 * j + 2] = b->pl[j][2]; q[4 * j + 3] = b->pl[j][3]; }
                else { q[4 * j] = 0.0f; q[4 * j + 1] = 0.0f; q[4 * j + 2] = 0.0f; q[4 * j + 3] = -1.0f; }
            }
        }
    }
    hdr[0] = take;
    hdr[1] = 0u;            /* generation: the caller's */
    hdr[2] = 2u;            /* layout 2 */
    hdr[3] = 2u | (nph << 16);
    if (idx) memcpy(idx, order, sizeof order);
    if (sent) *sent = take;
    if (over) *over = left;
    return n;
}

static unsigned char g_edata[HTIB_E_BYTES], g_elast[HTIB_E_BYTES];
static unsigned g_en, g_einrange, g_egen;
unsigned htib_estep(int on, int have_block, uint32_t block, int have_pos, const float pos[3], unsigned char out[HTIB_E_BYTES])
{
    unsigned sent = 0, over = 0;
    memset(out, 0, HTIB_E_BYTES);
    g_en = 0;
    g_einrange = 0;
    if (!on || g_state != HTIB_LOADED || !have_pos || !have_block) return 0;
    maps_for(block);
    if (!g_nallowed) return 0;
    g_einrange = htib_pick_enemy(&g_set, pos, g_allowed, HT_GW_IB_RANGE, g_edata, NULL, &sent, &over);
    if (memcmp(g_edata, g_elast, sizeof g_edata) != 0) { memcpy(g_elast, g_edata, sizeof g_elast); g_egen++; }
    ((uint32_t*)g_edata)[1] = g_egen;
    memcpy(out, g_edata, HTIB_E_BYTES);
    ((uint32_t*)g_edata)[1] = 0u;
    g_en = sent;
    return sent;
}
void htib_estatus(unsigned* sent, unsigned* inrange)
{
    if (sent) *sent = g_en;
    if (inrange) *inrange = g_einrange;
}

unsigned htib_step(int on, int have_block, uint32_t block, int have_pos, const float pos[3], unsigned char data[HT_GW_IB_BYTES])
{
    unsigned sent = 0, notpool = 0;
    const int area = have_block ? (int)(block >> 16) : -1;
    if ((on != 0) != g_on) {
        g_on = on != 0;
        msg("[ib] indoor boxes %s%s", g_on ? "On" : "Off",
            g_on ? (g_tmpl > 0 ? "" : " - no boxes this run (no file with ground-flag boxes at the start)")
                 : ": nib 0 (no indoor box dries)");
    }
    if (area != g_last_area) { /* bbhost reads the file again at a world load: here at a map change, when it changed */
        if (g_last_area != -1 && g_tmpl > 0 && have_block) ib_read("map change");
        g_last_area = area;
    }
    g_nib = 0;
    g_inrange = 0;
    g_have_feet = have_pos;
    if (have_pos) memcpy(g_feet, pos, sizeof g_feet);
    memset(data, 0, HT_GW_IB_BYTES);
    if (!g_on || g_tmpl <= 0 || g_state != HTIB_LOADED || g_set.ground == 0 || !have_pos || !have_block) return 0;
    maps_for(block);
    if (!g_nallowed) return 0;
    g_inrange = htib_pick_dist(&g_set, pos, g_allowed, HT_GW_IB_RANGE, g_data, g_idx, &sent, &notpool);
    if (g_inrange > (unsigned)HT_GW_IB_SEND && strcmp(g_map, g_over_map) != 0) {
        strncpy_s(g_over_map, sizeof g_over_map, g_map, _TRUNCATE);
        msg("[ib] indoor boxes: %u in range (> %d) within %.0f m of the player in %s: only the nearest %d are sent (logged once per map; the "
            "1 s lines keep the count)", g_inrange, HT_GW_IB_SEND, (double)HT_GW_IB_RANGE, g_map, HT_GW_IB_SEND);
    }
    if (sent != g_last_n || memcmp(g_last, g_data, sizeof g_data) != 0) {
        memcpy(g_last, g_data, sizeof g_last);
        g_last_n = sent;
        g_writes++;
    }
    if (sent) memcpy(data, g_data, HT_GW_IB_BYTES);
    (void)notpool;
    g_nib = sent;
    return sent;
}

void htib_status(HtIbStatus* s)
{
    size_t il = 0, pl = 0;
    unsigned k;
    int i;
    memset(s, 0, sizeof *s);
    s->state = g_state;
    s->tmpl = g_tmpl > 0;
    s->on = g_on;
    s->n = g_set.n;
    s->ground = g_set.ground;
    for (i = 0; i < g_set.n; i++) s->planes += g_set.box[i].np;
    s->crc = g_set.crc;
    s->crc_given = g_set.crc_given;
    s->bad_line = g_bad_line;
    strncpy_s(s->why, sizeof s->why, g_why, _TRUNCATE);
    s->nib = g_nib;
    s->inrange = g_inrange;
    s->nallowed = g_nallowed;
    s->writes = g_writes;
    s->reads = g_reads;
    strncpy_s(s->map, sizeof s->map, g_map, _TRUNCATE);
    for (k = 0; k < g_nib && k < 8u; k++) {
        const int r = _snprintf_s(s->ids + il, sizeof s->ids - il, _TRUNCATE, "%s%s", k ? " " : "", g_set.box[g_idx[k]].id);
        if (r < 0) break;
        il += (size_t)r;
    }
    if (g_nib > 8u && il < sizeof s->ids) (void)_snprintf_s(s->ids + il, sizeof s->ids - il, _TRUNCATE, " +%u", g_nib - 8u);
    if (g_have_feet && g_state == HTIB_LOADED && g_allowed_known) {
        for (i = 0; i < g_set.n; i++) {
            const HtGwIbBox* b = &g_set.box[i];
            if (!g_allowed[b->map]) continue;
            if (ht_gw_ib_dry_box(b, g_feet) < 1.0f) continue;
            if (s->npin < 6 && pl < sizeof s->pin) {
                const int rr = _snprintf_s(s->pin + pl, sizeof s->pin - pl, _TRUNCATE, "%s%s%s", s->npin ? " " : "", b->id,
                                           (b->flags & 1u) ? "" : "(no ground flag)");
                if (rr > 0) pl += (size_t)rr;
            }
            s->npin++;
        }
        s->dry_feet = ht_gw_ib_dry(g_data, g_nib, g_feet);
    }
}

/* ---- r3: the wet boxes (htwet_ib.h; fix5 ht_gw_wb_host.inc in the port's form: the worker thread, the dry boxes' folder, map set
 * and pick centre; the logs through msg like the dry boxes' lines) ---- */
#include "../ht/ht_gw_wb.h"

static HtGwIbSet g_wb;
static int g_wb_state;                  /* HTIB_* */
static unsigned long long g_wb_wtime = ~0ull, g_wb_fsize = ~0ull;
static int g_wb_looked, g_wb_bad_line, g_wb_restart_said;
static int g_wb_code = -1;              /* -1: the start has not run; 0 / 1 fixed for the run */
static int g_wb_row;                    /* a file was there at the start */
static char g_wb_why[160];
static char g_wb_over_map[16];
static HtGwWbPick g_wb_pk;
static unsigned char g_wb_bytes[HT_GW_IB_BYTES]; /* this step's 3072 bytes (dry + wet), for the 1 s line's value at the feet */
static unsigned g_wb_sent, g_wb_inrange;
static float g_wb_hdr;
static volatile LONG g_wb_texts;

const char* htwb_state_text(void)
{
    switch (g_wb_state) {
    case HTIB_LOADED: return g_wb.crc_given ? "loaded (crc32 ok)" : "loaded (no CRC check)";
    case HTIB_NO_FOLDER: return "no folder";
    case HTIB_NO_FILE: return "no file";
    case HTIB_IGNORED: return "ignored (a check failed)";
    case HTIB_UNREADABLE: return "unreadable";
    default: return "not read";
    }
}

/* fix5 wb_read: reads the file when it is new or its write time / size changed (why: start / world load) */
static void wb_read(const char* why)
{
    wchar_t path[1200];
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long wt, sz;
    HANDLE h;
    char* buf;
    DWORD got = 0;
    HtGwIbSet s;
    int bad = 0, i, k;
    char fails[160];
    const int start = !strcmp(why, "start");
    if (!g_dir[0] || _snwprintf_s(path, 1200, _TRUNCATE, L"%s\\%s", g_dir, HTWB_FILE_W) < 0) {
        g_wb_state = HTIB_NO_FOLDER;
        return;
    }
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        /* fix5: the start's "no file" line is log_detail only - the port's log gets no line without a file (r2h2's log) */
        if (!start && g_wb_looked && g_wb_state != HTIB_NO_FILE) msg("[wb] wet boxes (%s): %ls is gone - none sent", why, path);
        ht_gw_ib_free(&g_wb);
        g_wb_state = HTIB_NO_FILE;
        g_wb_looked = 1;
        g_wb_wtime = g_wb_fsize = ~0ull;
        g_wb_restart_said = 0;
        return;
    }
    if (start) g_wb_row = 1; /* the Status row: a file was there at the start (usable or not) */
    wt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (g_wb_looked && wt == g_wb_wtime && sz == g_wb_fsize) return; /* unchanged since the last read */
    g_wb_looked = 1;
    g_wb_wtime = wt;
    g_wb_fsize = sz;
    g_wb_restart_said = 0;
    ht_gw_ib_free(&g_wb);
    g_wb_bad_line = 0;
    g_wb_why[0] = 0;
    if (sz > HT_GW_IB_MAX_FILE) {
        g_wb_state = HTIB_IGNORED;
        _snprintf_s(g_wb_why, sizeof g_wb_why, _TRUNCATE, "over %u bytes", HT_GW_IB_MAX_FILE);
        msg("[wb] wet boxes (%s): %ls ignored (%llu bytes, over %u) - none sent", why, path, sz, HT_GW_IB_MAX_FILE);
        return;
    }
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    buf = h != INVALID_HANDLE_VALUE ? (char*)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)sz + 1u) : NULL;
    if (h == INVALID_HANDLE_VALUE || !buf || !ReadFile(h, buf, (DWORD)sz, &got, NULL) || got != (DWORD)sz) {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        if (buf) HeapFree(GetProcessHeap(), 0, buf);
        g_wb_state = HTIB_UNREADABLE;
        g_wb_wtime = g_wb_fsize = ~0ull; /* try again at the next load */
        msg("[wb] wet boxes (%s): cannot read %ls - none sent", why, path);
        return;
    }
    CloseHandle(h);
    buf[sz] = 0;
    if (ht_gw_wb_parse(buf, (size_t)sz, &s, &bad, fails, sizeof fails) != 0) {
        HeapFree(GetProcessHeap(), 0, buf);
        g_wb_state = HTIB_IGNORED;
        g_wb_bad_line = bad;
        strncpy_s(g_wb_why, sizeof g_wb_why, fails, _TRUNCATE);
        msg("[wb] wet boxes (%s): %ls ignored - line %d: %s - the whole file unused, none sent%s", why, path, bad, fails,
            start ? "; the floors stay without the wet-box lines (r2h2's): fix the file and restart the game" : "");
        return;
    }
    HeapFree(GetProcessHeap(), 0, buf);
    g_wb = s;
    g_wb_state = HTIB_LOADED;
    g_wb_over_map[0] = 0;
    if (start) g_wb_code = 1; /* the floors of this run carry the wet-box lines */
    {
        char per[400];
        size_t pl = 0;
        unsigned w8 = 0, w2 = 0;
        per[0] = 0;
        for (i = 0; i < HT_GW_IB_NMAPS; ++i) {
            int r;
            if (!g_wb.per_map[i]) continue;
            r = _snprintf_s(per + pl, sizeof per - pl, _TRUNCATE, "%s%s %d", pl ? ", " : "", HT_GW_IB_MAPS[i], g_wb.per_map[i]);
            if (r < 0) break;
            pl += (size_t)r;
        }
        k = 0;
        for (i = 0; i < g_wb.n; ++i) {
            k += g_wb.box[i].np;
            if ((g_wb.box[i].flags & 9u) == 8u) ++w8;
            if (!(g_wb.box[i].flags & 9u)) ++w2;
        }
        msg("[wb] wet boxes (%s): %ls loaded: %d boxes (%d with an effect: %u walls only; %u with flag 0 / 2 only, no effect; %d cut planes; "
            "%s), crc32 %08x %s%s", why, path, g_wb.n, g_wb.ground, w8, w2, k, pl ? per : "no map", g_wb.crc,
            g_wb.crc_given ? "ok" : "not given (crc32 -): no CRC check",
            g_wb_code > 0 ? "; up to 32 a step (nearest within 100 m of the player), in the indoor pool after the dry records" : "");
    }
    if (g_wb_code <= 0) {
        msg("[wb] wet boxes (%s): %ls is usable now, but there was no usable file at the start, so this run's floor shaders have no "
            "wet-box lines: RESTART THE GAME to use the wet boxes (none sent until then)", why, path);
        g_wb_restart_said = 1;
    }
}

int htwb_start(void)
{
    if (g_wb_code >= 0) return g_wb_code;
    g_wb_code = 0;
    wb_read("start");
    return g_wb_code;
}

int htwb_code(void) { return g_wb_code > 0; }

void htwb_reload(const char* why)
{
    if (g_wb_code < 0) return;
    wb_read(why ? why : "world load");
}

void htwb_count_text(void) { InterlockedIncrement(&g_wb_texts); }

/* fix5 ib_frame_wb's wet half: the dry pick of this step stays as htib_step made it (its bytes, table and nib untouched) */
unsigned htwb_step(int on, int have_block, uint32_t block, int have_pos, const float pos[3], unsigned char data[HT_GW_IB_BYTES], float* hdr)
{
    unsigned used = 0, nw, k;
    const int wet_ok = on && g_wb_code > 0 && g_wb_state == HTIB_LOADED && g_wb.ground != 0 && have_pos && have_block;
    *hdr = 0.0f;
    g_wb_hdr = 0.0f;
    g_wb_sent = 0;
    g_wb_inrange = 0;
    if (!wet_ok) {
        memset(&g_wb_pk, 0, sizeof g_wb_pk);
        g_wb_pk.first_left = -1;
        return 0;
    }
    maps_for(block);
    if (!g_nallowed) return 0;
    if (g_nib) { /* the dry pick's bytes: 32 n + 16 P (htib_pick_dist's packing) */
        used = HT_GW_IB_REC_BYTES * g_nib;
        for (k = 0; k < g_nib; ++k) {
            const int np = g_set.box[g_idx[k]].np;
            used += HT_GW_IB_PLANE_BYTES * (unsigned)(np < 0 ? 0 : (np > HT_GW_IB_PLANES ? HT_GW_IB_PLANES : np));
        }
    }
    g_wb_inrange = ht_gw_wb_pick(&g_wb, pos, g_allowed, HT_GW_WB_RANGE, used, &g_wb_pk);
    nw = g_wb_pk.sent;
    if (nw) memcpy(data + g_wb_pk.start, g_wb_pk.data, g_wb_pk.bytes);
    if (g_wb_inrange > nw && strcmp(g_map, g_wb_over_map) != 0) {
        const HtGwIbBox* fl = g_wb_pk.first_left >= 0 ? &g_wb.box[g_wb_pk.first_left] : NULL;
        strncpy_s(g_wb_over_map, sizeof g_wb_over_map, g_map, _TRUNCATE);
        msg("[wb] wet boxes: %u in range within %.0f m of the player in %s: %u sent, left out %u (over %d: %u, no room after the %u dry "
            "records: %u); nearest left out %s (logged once per map; the 1 s lines keep the count)", g_wb_inrange, (double)HT_GW_WB_RANGE, g_map,
            nw, g_wb_inrange - nw, HT_GW_WB_SEND, g_wb_pk.not_cap, g_nib, g_wb_pk.not_pool, fl ? fl->id : "-");
    }
    memcpy(g_wb_bytes, data, sizeof g_wb_bytes);
    g_wb_sent = nw;
    g_wb_hdr = g_wb_pk.hdr;
    *hdr = g_wb_pk.hdr;
    return nw;
}

void htwb_status(HtWbStatus* s)
{
    size_t il = 0;
    unsigned k;
    int i;
    memset(s, 0, sizeof *s);
    s->code = g_wb_code > 0;
    s->row = g_wb_row;
    s->state = g_wb_state;
    if (g_wb_state == HTIB_LOADED) {
        s->n = g_wb.n;
        s->ground = g_wb.ground;
        for (i = 0; i < g_wb.n; i++) {
            s->planes += g_wb.box[i].np;
            if ((g_wb.box[i].flags & 9u) == 8u) s->walls_only++;
        }
    }
    s->bad_line = g_wb_bad_line;
    strncpy_s(s->why, sizeof s->why, g_wb_why, _TRUNCATE);
    s->sent = g_wb_sent;
    s->inrange = g_wb_inrange;
    s->not_cap = g_wb_sent ? g_wb_pk.not_cap : 0u;
    s->not_pool = g_wb_sent ? g_wb_pk.not_pool : 0u;
    s->bytes = g_wb_sent ? g_wb_pk.bytes : 0u;
    s->start = g_wb_pk.start;
    s->hdr = g_wb_hdr;
    for (k = 0; k < g_wb_sent && k < 8u; k++) {
        const int r = _snprintf_s(s->ids + il, sizeof s->ids - il, _TRUNCATE, "%s%s", k ? " " : "", g_wb.box[g_wb_pk.idx[k]].id);
        if (r < 0) break;
        il += (size_t)r;
    }
    if (g_wb_sent > 8u && il < sizeof s->ids) (void)_snprintf_s(s->ids + il, sizeof s->ids - il, _TRUNCATE, " +%u", g_wb_sent - 8u);
    if (g_have_feet && g_wb_sent) ht_gw_wb_eval(g_wb_bytes, g_wb_hdr, g_feet, &s->w_feet, &s->f_feet);
    s->texts = (unsigned)g_wb_texts;
}

/* fix5 wb_status */
void htwb_status_text(char* v, size_t n)
{
    if (g_wb_state == HTIB_LOADED && g_wb_code > 0)
        _snprintf_s(v, n, _TRUNCATE, "%d in file, sent %u, left %u%s", g_wb.n, g_wb_sent, g_wb_inrange > g_wb_sent ? g_wb_inrange - g_wb_sent : 0u,
                    g_on ? "" : " (Indoor boxes Off)");
    else if (g_wb_state == HTIB_LOADED)
        _snprintf_s(v, n, _TRUNCATE, "%d in file: restart the game", g_wb.n);
    else if (g_wb_state == HTIB_IGNORED)
        _snprintf_s(v, n, _TRUNCATE, "file unused: line %d", g_wb_bad_line);
    else if (g_wb_state == HTIB_UNREADABLE)
        _snprintf_s(v, n, _TRUNCATE, "file unreadable");
    else
        _snprintf_s(v, n, _TRUNCATE, "no file%s", g_wb_code > 0 ? " (none sent)" : "");
}

void htib_free(void)
{
    ht_gw_ib_free(&g_set);
    ht_gw_ib_free(&g_wb); /* r3 */
    g_state = HTIB_NOT_READ;
    g_looked = 0;
    g_wtime = g_fsize = ~0ull;
}
