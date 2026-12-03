/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_lantern.h - HTL-1 (11-26): the shadPS4 port's version.dll inside Lantern Engine (engine\out\bb-probe.exe).
 *
 * NEW file (re-applied onto later port trees by tools\apply_lantern.py together with small call sites marked "HTL").
 * What it adds (everything else is the shadPS4 port unchanged):
 *   1. host gate: shadPS4.exe / ht_e2e_host.exe as before; bb-probe.exe only with Lantern's files beside it
 *      (exe folder content.bin, ..\lantern.default.ini or ..\..\lantern.ini); ht_e2e_host.exe with those files = the
 *      Lantern test host. Decided once in DllMain (version_proxy.c).
 *   2. game base: bb-probe.exe has no g_eboot_address export: the fixed base 0x800000000 + the 16-byte signature at
 *      base+0x13cfb60 (htwet_game.c, ReadProcessMemory only; no match = no game state, checked again later).
 *   3. module identification: Lantern's own lifter writes no OpString "0x<hash>". At the first shader module of a patched
 *      device the user's Lantern cache folder (<user>\cache\CUSA03173, 0x<hash>_<perm>.spv) is read once:
 *        M1 = content FNV-64 (spv_fnv1a64 over all words) -> game hash (two hashes with the same bytes: ambiguous, unused)
 *        M2 = signature (entry model, the set of 32-bit OpConstants, image-sample op counts) -> game hash (ambiguous: unused;
 *             only floors / enemy families, only modules without OpString, size within the cached sizes +-5 %)
 *      A module without OpString that M1 / M2 names as a floor or enemy family gets a NORMALISED COPY for the patchers only
 *      (N1 OpString "0x<hash>", N2 OpName fs_in_attr<rank> / fs_img<k> / fs_samp<k>, N3 Int64 + u64, N4 OpReturn alone in
 *      its block = the study's normalize.py, byte for byte). The app's own bytes stay what the app gets whenever nothing is
 *      patched, and they are the kept "original" of every patched module.
 *      A module WITH OpString that is a target must be byte-identical to its cache file (M1), else Lantern changed it after
 *      the cache (POM cavity, effects): it stays untouched (HTL_SKIP).
 *      Not identified = untouched. No cache folder = every target untouched.
 *   4. keys: the settings window's default key is the first of F3 F4 F5 F6 F7 F8 F11 F12 Insert PageUp PageDown Pause that
 *      Lantern's keymap (..\lantern.default.ini + ..\..\lantern.ini bind.* lines + F1 debug menu, F2 co-op, F9 pad recording)
 *      does not use; an explicit menu_key is kept (a clash is logged).
 * Not in Lantern mode (HTL-1): the e013 dry list (VS 3deaa573 mark): 29 of Lantern's 37 VS use PhysicalStorageBuffer64,
 * which htwet_vmark.c refuses; the dry path stays off (w009 shaders and data for every enemy).
 * Never: writes outside the DLL folder's htwet_* files, reads of game memory other than htwet_game.c's, any wide scan. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

#define HTL_ID "HTL-1"
#define HTL_EBOOT_BASE 0x800000000ull
#define HTL_GPA_RVA 0x11d0960u /* bb-probe.exe 0.9.43 (sha256 a1ade72c...): KERNEL32 GetProcAddress IAT slot (information only) */

enum { HTL_HOST_NONE = 0, HTL_HOST_SHADPS4 = 1, HTL_HOST_LANTERN = 2 };
enum { HTL_PASS = 0, HTL_USE = 1, HTL_SKIP = 2 };
enum { HTL_VIA_NONE = 0, HTL_VIA_M1 = 1, HTL_VIA_M2 = 2, HTL_VIA_POM = 3 }; /* r2: HTL_VIA_POM = a POM floor decided by pom_decide */

/* ---- host / mode (DllMain) ---- */
/* exe_path = full path of the process exe. why (ASCII) says what decided it. No allocation, kernel32 only. */
int htl_host_of(const wchar_t* exe_path, char* why, int cap);
void htl_set_mode(int lantern);
int htl_mode(void); /* 1 = Lantern mode */

/* ---- configuration (init) ---- */
typedef void (*HtlLogFn)(const char* line);
/* exe_dir = folder of the exe; override = INI lantern_cache_dir (wide, may be empty / NULL); verbose 0..2 */
void htl_cfg(const wchar_t* exe_dir, const wchar_t* override_dir, int verbose, HtlLogFn log);

/* ---- cache folder ---- */
/* the first candidate whose cache folder holds 0x*_*.spv files: override, BB_GPU_USER_DIR, --user (command line), BB_USER_DIR,
 * <exe_dir>\..\..\user. The cache folder = <user>\cache\CUSA03173, else the <user>\cache\CUSA????? with the most .spv files.
 * cmdline may be NULL (= GetCommandLineW). Returns the number of .spv files (0 = none found; out = ""). */
int htl_cache_resolve(const wchar_t* exe_dir, const wchar_t* override_dir, const wchar_t* cmdline, wchar_t* out, int cap, char* src, int srccap);

/* ---- tables ---- */
typedef struct HtlTableInfo {
    int files, read_fail, m1_entries, m1_ambiguous, m2_entries, m2_ambiguous, targets;
    double ms;
    uint64_t bytes;
} HtlTableInfo;
int htl_table_build(const wchar_t* cache_dir, HtlTableInfo* info); /* 1 = built (replaces any older table; not thread safe) */
void htl_table_free(void);
/* 1 = identified (*hash, *via) */
int htl_identify(const uint32_t* code, size_t words, int allow_m2, uint64_t* hash, int* via);
uint64_t htl_sig(const uint32_t* code, size_t words); /* M2 key (0 = malformed) */

/* ---- normaliser (normalize.py N1..N4) ---- */
/* *out = HeapAlloc'ed words (free with htl_free). 1 = ok.
 * HT 2.0.1: N2 for a fragment shader whose one Location 0 input is Lantern's NVIDIA clip-distance emulation (unnamed float4 read only by
 * four OpDemoteToHelperInvocation discards at the top of the entry block): that input is named "cldist_attr0" and the game's inputs
 * fs_in_attr<rank without it>, kept only when htcl_fs (htwet_cldist.h) recognises the named copy; else the names are as before.
 * HT 2.0.1: the same for the dry-mark VS (HTV_MARK_HASH) in Lantern's NVIDIA VS clip emulation (its one Location 0 output an unnamed float4
 * without initializer, written only per component with computed values, never read; the game's outputs one Location up): that output
 * is named "cldist_attr0" and the Location 1 output "out_attr0" (htwet_vmark.c's r2 F5 path), kept only when htcl_vs recognises the
 * named copy; else the names are as before. */
int htl_normalize(const uint32_t* code, size_t words, uint64_t hash, uint32_t** out, size_t* out_words);
void htl_free(uint32_t* p);

/* ---- the vkCreateShaderModule step (Lantern mode only; thread safe; the table is built on the first call) ----
 * HTL_PASS: go on with the app's code as before; HTL_USE: *out / *out_words = the normalised copy for the patchers (the caller
 * frees it); HTL_SKIP: a target module that must stay untouched (create the app's module as it is). */
int htl_prepare(const uint32_t* code, size_t bytes, uint32_t** out, size_t* out_words, uint64_t* hash, int* via);
void htl_text(char* o, int n); /* counters for the 1 s line */
/* HTL-DRY (11-26): 1 = htl_prepare also normalises VS 3deaa573 (the e013 dry mark), identified by M1 (exact cache content) only.
 * Set once at the start (htwet_top.c, Lantern mode, = the dry path of this run); 0 (the default) = HTL-1 (the VS stays untouched). */
void htl_set_vs(int on);

/* ---- HTL-1A (w013L): Lantern's shader-module names "{stage}_{hash:#018x}_{perm}" (htwet_l1a.inc) ---- */
#define HTL_1A_ID "HTL-1A"
#define HTL_POM_FLOOR_A 0x053bbf3bu /* the two POM floors: r2 patched in Lantern (plain; Lantern's parallax edit reverted first) */
#define HTL_POM_FLOOR_B 0x08ccd4c7u
/* htl_prepare + *m1_any = M1's game hash for this content whether it is a target or not (0 = M1 does not know it) */
int htl_prepare2(const uint32_t* code, size_t bytes, uint32_t** out, size_t* out_words, uint64_t* hash, int* via, uint64_t* m1_any);
/* 1 = name is exactly ^(fs|vs)_0x[0-9a-f]{16}_[0-9]{1,9}$ (*stage 0 fs / 1 vs, *hash, *perm) */
int htl_name_parse(const char* name, int* stage, uint64_t* hash, uint32_t* perm);
int htl_is_target(uint64_t hash); /* the floors / enemy families htl_prepare patches (the POM floors included) */
int htl_is_pom(uint64_t hash);
/* r2 (test seam, used by htl_prepare2): the POM floor step for an OpString module of a POM hash; same results as in htl_prepare2 */
int htl_pom_decide(const uint32_t* code, size_t words, uint64_t hash, uint32_t** out, size_t* out_words, int* via);

/* ---- keys ---- */
/* loads <exe_dir>\..\lantern.default.ini and <exe_dir>\..\..\lantern.ini (bind.* lines); returns the number of keys bound */
int htl_keymap_load(const wchar_t* exe_dir);
/* the settings window's default key in this mode (shadPS4: Home) */
void htl_menu_default(int* vk, char* name, int cap);
/* 1 = Lantern uses vk (what = "bind.debug_menu" ...) */
int htl_key_clash(int vk, char* what, int cap);
int htl_key_of(const char* lantern_name); /* Lantern's key names -> VK (0 none / mouse, -1 unknown) */
void htl_keymap_text(char* o, int n);
