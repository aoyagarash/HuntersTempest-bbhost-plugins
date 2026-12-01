/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_game.c - w003 game-state reader (INI read_memory=1). Worker thread only.
 * Reads with ReadProcessMemory(GetCurrentProcess()) only: it returns an error instead of raising an exception, so
 * shadPS4's vectored exception handler never fires (research S19, R01). Never scans: a fixed list of reads per call.
 * w015L HTR-OFF: writes ONLY bytes 120..121 of event-flag block 70009 (the HT-reserved flags 70009960 F_OFF and 70009968 H;
 * the range 70009960..70009991 is the only one accepted), one byte with WriteProcessMemory after VirtualQuery says the page is
 * committed and PAGE_READWRITE / PAGE_EXECUTE_READWRITE (WriteProcessMemory would else change the page protection), read back
 * and checked. The other 7 bits of each byte are HT-reserved and unused, so the 1-byte write cannot lose a game update. Offsets: research FACTS 4.1 (eboot 1.09; signature, flag manager, WorldChrMan -> player -> position confirmed on
 * shadPS4 2026-10; the map block at chr+0x3f8 is confirmed on bbhost only, O02 - PlayRegionID is read next to it to compare). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdio.h>
#include "htwet_layer.h"
#include "htwet_log.h"

#define EBOOT_SYM "?g_eboot_address@MemoryPatcher@@3_KA"
#define OFF_SIG 0x13cfb60ull
#define OFF_FLAGMAN 0x553b100ull
#define OFF_WCM 0x553e878ull
#define WCM_PLAYER 0x60ull
#define CHR_REGION 0x278ull
#define CHR_MODULES 0x3b0ull
#define CHR_BLOCK 0x3f8ull
#define MOD_TRANSFORM 0x68ull
#define TR_POS 0x1e0ull
#define ADDR_MIN 0x400000ull
#define ADDR_MAX 0x600000000000ull

static const unsigned char SIG[16] = {0x44, 0x8B, 0x4F, 0x1C, 0x31, 0xD2, 0x89, 0xF0, 0x41, 0xF7, 0xF1, 0x89, 0xC1, 0x41, 0x89, 0xC8};

static int g_init;
static volatile uint64_t g_fast_tr; /* w004b: the transform the last game_read validated (worker thread only) */
static void* g_pbase;
static uint64_t g_base, g_sig_base;
static int g_sig_ok;
static uint32_t g_reads, g_failed;
static uint32_t g_sw_reads, g_sw_failed, g_sw_writes; /* w015L: the rain switch's own reads (kept apart: the [wet] line stays w014L's) */
static int g_count_sw;                                /* w015L: 1 while the rain switch reads (worker thread only) */
static uint64_t g_last_addr;
static unsigned g_last_mask;
static uint64_t g_fixed_base; /* HTL-1: Lantern (bb-probe.exe): the fixed eboot base; 0 = shadPS4's g_eboot_address export */
void game_set_fixed_base(uint64_t b) { g_fixed_base = b; }

static int rd(uint64_t a, void* out, size_t n)
{
    SIZE_T got = 0;
    if (a < ADDR_MIN || a >= ADDR_MAX || n > 4096 || a + n > ADDR_MAX) return 0;
    if (g_count_sw) g_sw_reads++; else g_reads++;
    if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)(uintptr_t)a, out, n, &got) || got != n) {
        if (g_count_sw) g_sw_failed++; else g_failed++;
        return 0;
    }
    return 1;
}
static int ptr_ok(uint64_t v) { return v && !(v & 7u) && v >= ADDR_MIN && v < ADDR_MAX; }
static int data_ok(uint64_t v) { return v >= ADDR_MIN && v < ADDR_MAX; }
static int rdptr(uint64_t a, uint64_t* out)
{
    uint64_t v = 0;
    if (!rd(a, &v, 8) || !ptr_ok(v)) return 0;
    *out = v;
    return 1;
}
static int finite_f(float f) { return f == f && f < 1e5f && f > -1e5f; }

/* w015L: the address of a flag's byte and its mask (the walk of w014L's flag_get, the same reads in the same order).
 * 1: *addr / *mask set; 0: unreadable; -1: flag block missing. Research G02. */
static int flag_addr(uint64_t base, uint32_t id, uint64_t* addr, unsigned* mask)
{
    uint64_t man, head, root, node, found, data;
    uint32_t bs = 0, stride = 0, block = id / 1000u, bit = id % 1000u, key, kind;
    unsigned char nb[0x38];
    int depth;
    if (!rdptr(base + OFF_FLAGMAN, &man)) return 0;
    if (!rd(man + 0x1c, &bs, 4) || !rd(man + 0x20, &stride, 4) || bs != 1000u || stride != 125u) return 0;
    if (!rdptr(man + 0x38, &head) || !rdptr(head + 0x08, &root)) return 0;
    node = root;
    found = head;
    for (depth = 0; depth < 64; depth++) {
        uint64_t next;
        if (!rd(node, nb, sizeof nb)) return 0;
        if (nb[0x19]) break; /* is-nil */
        memcpy(&key, nb + 0x20, 4);
        if (key < block) memcpy(&next, nb + 0x10, 8); /* right */
        else { found = node; memcpy(&next, nb + 0x00, 8); } /* left */
        if (!ptr_ok(next)) return 0;
        node = next;
    }
    if (depth == 64) return 0;
    if (found == head) return -1;
    if (!rd(found, nb, sizeof nb)) return 0;
    memcpy(&key, nb + 0x20, 4);
    if (key != block) return -1;
    memcpy(&kind, nb + 0x28, 4);
    if (kind == 2u) {
        memcpy(&data, nb + 0x30, 8);
    } else if (kind == 1u) {
        uint64_t pool = 0;
        uint32_t idx;
        memcpy(&idx, nb + 0x30, 4);
        if (!rd(man + 0x28, &pool, 8) || !data_ok(pool)) return 0;
        data = pool + (uint32_t)(125u * idx);
    } else {
        return 0;
    }
    if (!data_ok(data)) return 0;
    *addr = data + (bit >> 3);
    *mask = 0x80u >> (bit & 7u);
    return 1;
}

/* 1: *val is 0/1; 0: unreadable; -1: flag block missing (HT counts it as 0). Research G02. */
static int flag_get(uint64_t base, uint32_t id, int* val)
{
    uint64_t a = 0;
    unsigned m = 0;
    unsigned char byte = 0;
    const int rc = flag_addr(base, id, &a, &m);
    if (rc != 1) return rc;
    if (!rd(a, &byte, 1)) return 0;
    *val = (byte & m) ? 1 : 0;
    return 1;
}

/* the HtGwFlagFn of the rain rule: 0 = read (value 0/1), 1 = block missing (0), 2 = unreadable (0) */
int game_flag(uint32_t id, int* value, void* user)
{
    int v = 0, rc;
    (void)user;
    *value = 0;
    if (!g_sig_ok || !g_base) return 2;
    rc = flag_get(g_base, id, &v);
    if (rc == 1) { *value = v; return 0; }
    return rc < 0 ? 1 : 2;
}

/* w015L: the rain switch's read (counted apart) */
int game_flag_sw(uint32_t id, int* value)
{
    int v = 0, rc;
    *value = 0;
    if (!g_sig_ok || !g_base) return 2;
    g_count_sw = 1;
    rc = flag_get(g_base, id, &v);
    g_count_sw = 0;
    if (rc == 1) { *value = v; return 0; }
    return rc < 0 ? 1 : 2;
}

/* w015L: one reserved flag to v. The only write of this file. */
int game_flag_set_reserved(uint32_t id, int v)
{
    MEMORY_BASIC_INFORMATION mbi;
    uint64_t a = 0;
    unsigned m = 0;
    unsigned char b0 = 0, b1, b2 = 0;
    SIZE_T done = 0;
    DWORD prot;
    int rc;
    if (id < HT_RSV_FLAG_LO || id > HT_RSV_FLAG_HI) return GFS_RANGE;
    if (!g_sig_ok || !g_base) return GFS_NOGAME;
    g_count_sw = 1;
    rc = flag_addr(g_base, id, &a, &m);
    if (rc == 1 && !rd(a, &b0, 1)) rc = 0;
    g_count_sw = 0;
    if (rc < 0) return GFS_NOBLOCK;
    if (rc == 0) return GFS_UNREADABLE;
    g_last_addr = a;
    g_last_mask = m;
    if (((b0 & m) != 0) == (v != 0)) return GFS_SAME;
    memset(&mbi, 0, sizeof mbi);
    if (VirtualQuery((LPCVOID)(uintptr_t)a, &mbi, sizeof mbi) != sizeof mbi || mbi.State != MEM_COMMIT) return GFS_PAGE;
    prot = mbi.Protect;
    if ((prot & (PAGE_GUARD | PAGE_NOACCESS)) || ((prot & 0xffu) != PAGE_READWRITE && (prot & 0xffu) != PAGE_EXECUTE_READWRITE)) return GFS_PAGE;
    b1 = v ? (unsigned char)(b0 | m) : (unsigned char)(b0 & ~m);
    if (!WriteProcessMemory(GetCurrentProcess(), (LPVOID)(uintptr_t)a, &b1, 1, &done) || done != 1) return GFS_WRITE;
    g_sw_writes++;
    g_count_sw = 1;
    rc = rd(a, &b2, 1);
    g_count_sw = 0;
    if (!rc || ((b2 & m) != 0) != (v != 0)) return GFS_VERIFY;
    return GFS_WRITTEN;
}

void game_flag_last_addr(uint64_t* addr, unsigned* mask)
{
    *addr = g_last_addr;
    *mask = g_last_mask;
}

void game_sw_counters(uint32_t* reads, uint32_t* failed, uint32_t* writes)
{
    *reads = g_sw_reads;
    *failed = g_sw_failed;
    *writes = g_sw_writes;
}

void game_read(HtGameRead* g)
{
    uint64_t base = 0, wcm = 0, chr = 0, mods = 0, tr = 0;
    SIZE_T got = 0;
    memset(g, 0, sizeof *g);
    g_fast_tr = 0; /* w004b: re-validated below (title, loading, a new base: no fast reads) */
    g->block = 0xffffffffu;
    if (!g_init) {
        HMODULE exe = GetModuleHandleW(NULL);
        FARPROC f = exe ? GetProcAddress(exe, EBOOT_SYM) : NULL;
        memcpy(&g_pbase, &f, sizeof g_pbase); /* a data export */
        g_init = 1;
    }
    if (g_fixed_base) { /* HTL-1 (Lantern): the fixed base; until its signature matches it is checked again at every read */
        base = g_fixed_base;
        if (!g_sig_ok) g_sig_base = 0;
    } else {
    if (!g_pbase) { g->state = GAME_NO_EXPORT; return; }
    if (!ReadProcessMemory(GetCurrentProcess(), g_pbase, &base, 8, &got) || got != 8) { g->state = GAME_NO_BASE; return; }
    } /* HTL-1 */
    g->base = base;
    if (base == 0) { g->state = GAME_NO_BASE; g_base = 0; g_sig_ok = 0; g_sig_base = 0; return; } /* a later base is checked again */
    if (base != g_sig_base) { /* once per base */
        unsigned char sig[16];
        g_sig_base = base;
        g_sig_ok = rd(base + OFF_SIG, sig, sizeof sig) && !memcmp(sig, SIG, sizeof sig);
    }
    g_base = base;
    if (!g_sig_ok) { g->state = GAME_BAD_SIG; return; }
    g->state = GAME_OK;
    {
        uint64_t man = 0;
        uint32_t bs = 0, st = 0;
        g->flags_ok = rdptr(base + OFF_FLAGMAN, &man) && rd(man + 0x1c, &bs, 4) && rd(man + 0x20, &st, 4) && bs == 1000u && st == 125u;
    }
    if (!rdptr(base + OFF_WCM, &wcm) || !rdptr(wcm + WCM_PLAYER, &chr)) return; /* title screen or loading */
    g->have_player = 1;
    g->chr = chr;
    g->wcm = wcm;
    if (rd(chr + CHR_BLOCK, &g->block, 4)) {
        const uint32_t a = (g->block >> 24) & 0xffu;
        g->have_block = g->block != 0xffffffffu && a >= 21u && a <= 36u;
    }
    g->have_region = rd(chr + CHR_REGION, &g->region, 4);
    if (rdptr(chr + CHR_MODULES, &mods) && rdptr(mods + MOD_TRANSFORM, &tr) && rd(tr + TR_POS, g->pos, sizeof g->pos) && finite_f(g->pos[0]) &&
        finite_f(g->pos[1]) && finite_f(g->pos[2])) {
        g->have_pos = 1;
        g_fast_tr = tr;
    }
    g->reads = g_reads;
    g->failed = g_failed;
}

int game_pos_fast(float pos[3])
{
    float p[3];
    const uint64_t tr = g_fast_tr;
    if (!tr || !rd(tr + TR_POS, p, sizeof p) || !finite_f(p[0]) || !finite_f(p[1]) || !finite_f(p[2])) return 0;
    memcpy(pos, p, sizeof p);
    return 1;
}

int game_read_mem(uint64_t addr, void* out, size_t n) { return rd(addr, out, n); }
uint64_t game_base(void) { return g_sig_ok ? g_base : 0; }

void game_counters(uint32_t* reads, uint32_t* failed)
{
    *reads = g_reads;
    *failed = g_failed;
}
