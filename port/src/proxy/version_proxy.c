/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | version_proxy.c - HT wet watch w002: VERSION.dll proxy for shadPS4.exe (x64, static CRT, kernel32 only).
 *
 * Exports: all 17 exports of the system version.dll, same names and ordinals, as export FORWARDERS to
 * \\.\GLOBALROOT\SystemRoot\System32\version.dll (unchanged from w001). The Windows loader resolves them.
 *
 * DllMain (process attach): does nothing at all unless the process exe file name is shadPS4.exe (case-insensitive).
 * In shadPS4.exe, unless htwet_watch.ini next to this DLL says enabled=0:
 *   - finds shadPS4.exe's import descriptor(s) of the DLL that provides GetProcAddress
 *     (api-ms-win-core-libraryloader-*.dll, kernel32.dll or kernelbase.dll, matched case-insensitively), finds the
 *     GetProcAddress thunk BY NAME in its import name table, checks the slot (aligned, inside the image, its value
 *     inside a loaded module), makes the 8 bytes writable, swaps the pointer atomically (compare-exchange against the
 *     value it checked) to hook_gpa_N, restores the protection, and pins this DLL. If anything does not match it does
 *     nothing and says why.
 *   - writes htwet_logs\htwet_proxy_<time>_<pid>.txt only with logs = 1 in htwet.ini (2.0.0; default 0): integrity level, "entry: iat-hook",
 *     the slot's RVA next to the research RVA (0x371db98), old and new pointer values.
 * The hook calls the real GetProcAddress first and returns its result unchanged, except when the name is the string
 * "vkGetInstanceProcAddr", the module is a vulkan-1.dll and the real call succeeded: then htwet_top.c decides.
 * The environment-variable route of w001 (VK_ADD_LAYER_PATH) is gone: nothing is set in the environment.
 * DllMain: no LoadLibrary, no threads, no waiting; reads the exe image only with ReadProcessMemory (it returns an error
 * instead of raising an exception); always returns TRUE. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <string.h>
#include "../common/htwet_ini.h"
#include "../core/htwet_hook.h"
#include "../core/htwet_lantern.h" /* HTL-1 */
#include "../core/ht20_version.h"  /* 2.0.0: the version in the proxy file's first line */

#pragma comment(linker, "/export:GetFileVersionInfoA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoA,@1")
#pragma comment(linker, "/export:GetFileVersionInfoByHandle=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoByHandle,@2")
#pragma comment(linker, "/export:GetFileVersionInfoExA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoExA,@3")
#pragma comment(linker, "/export:GetFileVersionInfoExW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoExW,@4")
#pragma comment(linker, "/export:GetFileVersionInfoSizeA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoSizeA,@5")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoSizeExA,@6")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoSizeExW,@7")
#pragma comment(linker, "/export:GetFileVersionInfoSizeW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoSizeW,@8")
#pragma comment(linker, "/export:GetFileVersionInfoW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.GetFileVersionInfoW,@9")
#pragma comment(linker, "/export:VerFindFileA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerFindFileA,@10")
#pragma comment(linker, "/export:VerFindFileW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerFindFileW,@11")
#pragma comment(linker, "/export:VerInstallFileA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerInstallFileA,@12")
#pragma comment(linker, "/export:VerInstallFileW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerInstallFileW,@13")
#pragma comment(linker, "/export:VerLanguageNameA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerLanguageNameA,@14")
#pragma comment(linker, "/export:VerLanguageNameW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerLanguageNameW,@15")
#pragma comment(linker, "/export:VerQueryValueA=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerQueryValueA,@16")
#pragma comment(linker, "/export:VerQueryValueW=\\\\.\\GLOBALROOT\\SystemRoot\\System32\\version.dll.VerQueryValueW,@17")

#define PATH_CAP 1024
#define ENV_CAP 4096

HtHookInfo g_hookinfo;
static int g_host;            /* HTL-1: HTL_HOST_SHADPS4 / HTL_HOST_LANTERN; BBPort: / HTL_HOST_BBPORT */
static char g_host_why[200]; /* HTL-1 */
static char g_online_why[96]; /* BBPort: bbport mode, why this launch is an online / co-op one */
static HMODULE g_self_mod; /* this DLL */

static const char* const RID_TXT[5] = {" (unknown)", " (low)", " (medium)", " (high = elevated)", " (system)"};

/* DllMain runs once, under the loader lock: static buffers keep the stack small. */
static WCHAR g_exe[PATH_CAP];
static WCHAR g_dir[PATH_CAP];
static WCHAR g_tmp[PATH_CAP];
static WCHAR g_env[ENV_CAP + 1];
static char g_ini[HTWET_INI_MAX];
static char g_log[16384];
static int g_log_len;

static int wlen(const WCHAR* s) { int n = 0; while (s[n]) n++; return n; }
static WCHAR wlc(WCHAR c) { return (c >= L'A' && c <= L'Z') ? (WCHAR)(c + 32) : c; }
static char alc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

static int wieq_n(const WCHAR* a, const WCHAR* b, int n) /* a[0..n) equals b (NUL-terminated) ignoring ASCII case */
{
    int i;
    for (i = 0; i < n; i++) {
        if (!b[i] || wlc(a[i]) != wlc(b[i])) return 0;
    }
    return b[n] == 0;
}

static int wcat(WCHAR* dst, int cap, const WCHAR* src) /* returns 0 if it does not fit */
{
    int n = wlen(dst), m = wlen(src), i;
    if (n + m + 1 > cap) return 0;
    for (i = 0; i <= m; i++) dst[n + i] = src[i];
    return 1;
}

/* ---- status text (UTF-8) ---- */
static void lg_s(const char* s) { while (*s && g_log_len < (int)sizeof g_log - 1) g_log[g_log_len++] = *s++; g_log[g_log_len] = 0; }
static void lg_w(const WCHAR* w)
{
    int room = (int)sizeof g_log - 1 - g_log_len, n;
    if (room <= 0 || !w) return;
    n = WideCharToMultiByte(CP_UTF8, 0, w, -1, g_log + g_log_len, room, NULL, NULL);
    if (n > 0) g_log_len += n - 1; /* n counts the NUL */
    g_log[g_log_len] = 0;
}
static void lg_u(unsigned long long v)
{
    char t[24];
    int i = 0;
    do { t[i++] = (char)('0' + (int)(v % 10)); v /= 10; } while (v && i < 23);
    while (i && g_log_len < (int)sizeof g_log - 1) g_log[g_log_len++] = t[--i];
    g_log[g_log_len] = 0;
}
static void lg_x(unsigned long long v)
{
    char t[20];
    int i = 0;
    do { t[i++] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v && i < 19);
    lg_s("0x");
    while (i && g_log_len < (int)sizeof g_log - 1) g_log[g_log_len++] = t[--i];
    g_log[g_log_len] = 0;
}
static void lg_u2(unsigned v) { char t[3]; t[0] = (char)('0' + (v / 10) % 10); t[1] = (char)('0' + v % 10); t[2] = 0; lg_s(t); }
static void lg_mod(const void* addr) /* "<module path>" of an address, or "(no module)" */
{
    HMODULE hm = NULL;
    if (!addr || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)addr, &hm) || !hm) {
        lg_s("(no module)");
        return;
    }
    g_tmp[0] = 0;
    if (!GetModuleFileNameW(hm, g_tmp, PATH_CAP)) { lg_s("(module "); lg_x((ULONG_PTR)hm); lg_s(")"); return; }
    g_tmp[PATH_CAP - 1] = 0;
    lg_w(g_tmp);
}

/* ---- integrity RID (0x2000 medium, 0x3000 high, 0x4000 system), 0 when unknown ----
 * KernelBase implements GetTokenInformation; it is always loaded, so this needs no LoadLibrary and no advapi32. */
typedef BOOL(WINAPI* PFN_GTI)(HANDLE, TOKEN_INFORMATION_CLASS, LPVOID, DWORD, PDWORD);
#ifdef HTWET_TEST_SIM_RID
/* TEST BUILD ONLY (never placed): the token answer comes from the environment variable HTC_SIM_RID (hex, e.g. 3000;
 * "fail" = the call fails), as in w001_check's chk_elev_proxy.c. The parsing below runs unchanged. */
static BOOL WINAPI sim_gti(HANDLE tok, TOKEN_INFORMATION_CLASS cls, LPVOID buf, DWORD len, PDWORD got)
{
    WCHAR v[16];
    DWORD n, i, rid = 0;
    BYTE* b = (BYTE*)buf;
    TOKEN_MANDATORY_LABEL* tml = (TOKEN_MANDATORY_LABEL*)buf;
    BYTE* sid;
    (void)tok;
    n = GetEnvironmentVariableW(L"HTC_SIM_RID", v, 16);
    if (cls != TokenIntegrityLevel || n == 0 || n >= 16 || v[0] == L'f') return FALSE;
    for (i = 0; i < n; i++) {
        WCHAR c = v[i];
        rid = rid * 16 + (DWORD)(c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : c >= L'A' && c <= L'F' ? c - L'A' + 10 : 0);
    }
    if (len < sizeof(TOKEN_MANDATORY_LABEL) + 12) return FALSE;
    sid = b + sizeof(TOKEN_MANDATORY_LABEL);
    sid[0] = 1;
    sid[1] = 1;
    sid[2] = 0; sid[3] = 0; sid[4] = 0; sid[5] = 0; sid[6] = 0; sid[7] = 16;
    *(DWORD*)(sid + 8) = rid;
    tml->Label.Sid = (PSID)sid;
    tml->Label.Attributes = SE_GROUP_INTEGRITY;
    *got = sizeof(TOKEN_MANDATORY_LABEL) + 12;
    return TRUE;
}
#endif
DWORD htwet_integrity_rid(void)
{
    __declspec(align(8)) BYTE buf[128];
    DWORD got = 0;
    const BYTE* sid;
    BYTE cnt;
#ifdef HTWET_TEST_SIM_RID
    PFN_GTI gti = sim_gti;
#else
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    PFN_GTI gti = kb ? (PFN_GTI)(void*)GetProcAddress(kb, "GetTokenInformation") : NULL;
#endif
    if (!gti) return 0;
    if (!gti(GetCurrentProcessToken(), TokenIntegrityLevel, buf, sizeof buf, &got) || got < sizeof(TOKEN_MANDATORY_LABEL) || got > sizeof buf)
        return 0;
    sid = (const BYTE*)((TOKEN_MANDATORY_LABEL*)buf)->Label.Sid;
    if (!sid || sid < buf || sid + 8 > buf + got) return 0;
    cnt = sid[1]; /* SID: Revision, SubAuthorityCount, IdentifierAuthority[6], SubAuthority[cnt] */
    if (cnt == 0 || sid + 8 + 4 * (int)cnt > buf + got) return 0;
    return ((const DWORD*)(sid + 8))[cnt - 1];
}

/* ---------------------------------------------------------------- the GetProcAddress hook */
typedef FARPROC(WINAPI* PFN_GPA)(HMODULE, LPCSTR);
static PFN_GPA volatile g_real_gpa[HTWET_MAX_SLOTS]; /* written before the slot is published, never changed after */
static volatile LONG64 g_gpa_calls;

LONG64 htwet_gpa_calls(void) { return g_gpa_calls; }

/* The real call comes first. Only when it succeeded with a string name (so that name is a readable NUL-terminated
 * string: the real function matched it against an export name) do we look at the name. */
static __forceinline FARPROC gpa_common(int i, HMODULE h, LPCSTR name, void* caller)
{
    FARPROC r = g_real_gpa[i](h, name);
    InterlockedIncrement64(&g_gpa_calls);
    if (!r || ((ULONG_PTR)name >> 16) == 0) return r; /* failed, or an ordinal */
    if (name[0] != 'v' || name[1] != 'k' || strcmp(name, "vkGetInstanceProcAddr") != 0) return r;
    return htwet_core_on_gipa(h, r, caller);
}
static FARPROC WINAPI hook_gpa_0(HMODULE h, LPCSTR n) { return gpa_common(0, h, n, _ReturnAddress()); }
static FARPROC WINAPI hook_gpa_1(HMODULE h, LPCSTR n) { return gpa_common(1, h, n, _ReturnAddress()); }
static FARPROC WINAPI hook_gpa_2(HMODULE h, LPCSTR n) { return gpa_common(2, h, n, _ReturnAddress()); }
static FARPROC WINAPI hook_gpa_3(HMODULE h, LPCSTR n) { return gpa_common(3, h, n, _ReturnAddress()); }
static PFN_GPA const HOOKS[HTWET_MAX_SLOTS] = {hook_gpa_0, hook_gpa_1, hook_gpa_2, hook_gpa_3};

/* ---------------------------------------------------------------- reading the exe image (no faults possible) */
static int rd(const void* p, void* out, SIZE_T n)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), p, out, n, &got) && got == n;
}

/* NUL-terminated ASCII string at image rva into out (cap bytes). 1 = ok. */
static int rd_str(const BYTE* base, DWORD size_img, DWORD rva, char* out, int cap)
{
    SIZE_T got = 0, want;
    int i;
    out[0] = 0;
    if (rva == 0 || rva >= size_img || cap < 2) return 0;
    want = (SIZE_T)cap - 1;
    if (want > size_img - rva) want = size_img - rva;
    ReadProcessMemory(GetCurrentProcess(), base + rva, out, want, &got); /* a partial copy is fine: we need the NUL */
    if (got > want) got = 0;
    for (i = 0; i < (int)got; i++)
        if (!out[i]) return 1;
    out[0] = 0;
    return 0;
}

static int streq_ci(const char* a, const char* b) { while (*a && alc(*a) == alc(*b)) { a++; b++; } return alc(*a) == alc(*b); }

static int is_loader_dll(const char* n)
{
    static const char pre[] = "api-ms-win-core-libraryloader-";
    int i, len = 0;
    while (n[len]) len++;
    if (streq_ci(n, "kernel32.dll") || streq_ci(n, "kernelbase.dll")) return 1;
    if (len < (int)sizeof pre - 1 + 4) return 0;
    for (i = 0; i < (int)sizeof pre - 1; i++)
        if (alc(n[i]) != pre[i]) return 0;
    return streq_ci(n + len - 4, ".dll");
}

typedef struct Found { DWORD rva; char dll[64]; } Found;

/* Do two modules have the same file base name? (another copy of this proxy already hooked the slot) */
static int same_base_name(HMODULE a, HMODULE b)
{
    static WCHAR pa[PATH_CAP], pb[PATH_CAP];
    DWORD na = GetModuleFileNameW(a, pa, PATH_CAP), nb = GetModuleFileNameW(b, pb, PATH_CAP);
    int i, ba = 0, bb = 0;
    if (!na || na >= PATH_CAP || !nb || nb >= PATH_CAP) return 0;
    for (i = 0; pa[i]; i++)
        if (pa[i] == L'\\' || pa[i] == L'/') ba = i + 1;
    for (i = 0; pb[i]; i++)
        if (pb[i] == L'\\' || pb[i] == L'/') bb = i + 1;
    return wieq_n(pa + ba, pb + bb, wlen(pa + ba));
}

/* Step 1: every GetProcAddress thunk of the image at base, found BY NAME in the import name tables of the loader DLLs.
 * Returns the number of slots kept in found[] (at most HTWET_MAX_SLOTS), or -1 when the image cannot be used. Logs. */
static int find_gpa_slots(const BYTE* base, Found* found)
{
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    DWORD size_img, imp_rva, imp_size, i, ndesc = 0;
    int nfound = 0, extra = 0;
    if (!base || !rd(base, &dos, sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < (LONG)sizeof dos || dos.e_lfanew > 0x10000) {
        lg_s("decision  : NOT HOOKED - the exe's DOS header is not as expected. Nothing was changed.\r\n");
        return -1;
    }
    if (!rd(base + dos.e_lfanew, &nt, sizeof nt) || nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC || nt.OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_IMPORT) {
        lg_s("decision  : NOT HOOKED - the exe's PE headers are not x64 as expected. Nothing was changed.\r\n");
        return -1;
    }
    size_img = nt.OptionalHeader.SizeOfImage;
    imp_rva = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    imp_size = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
    lg_s("exe image : base "); lg_x((ULONG_PTR)base); lg_s(", size "); lg_x(size_img); lg_s(", import directory rva "); lg_x(imp_rva);
    lg_s(" size "); lg_x(imp_size); lg_s("\r\n");
    if (!imp_rva || imp_rva >= size_img || imp_size < sizeof(IMAGE_IMPORT_DESCRIPTOR) || imp_size > size_img - imp_rva) {
        lg_s("decision  : NOT HOOKED - the exe has no usable import directory. Nothing was changed.\r\n");
        return -1;
    }
    for (i = 0; i < 4096 && (i + 1) * sizeof(IMAGE_IMPORT_DESCRIPTOR) <= imp_size; i++) {
        IMAGE_IMPORT_DESCRIPTOR d;
        char dll[64];
        DWORD t;
        if (!rd(base + imp_rva + i * sizeof d, &d, sizeof d)) break;
        if (!d.Name && !d.FirstThunk) break;
        ndesc++;
        if (!rd_str(base, size_img, d.Name, dll, sizeof dll) || !is_loader_dll(dll)) continue;
        if (!d.OriginalFirstThunk) {
            lg_s("import    : "); lg_s(dll); lg_s(" has no import name table (bound import): skipped\r\n");
            continue;
        }
        for (t = 0; t < 65536; t++) {
            ULONGLONG th = 0;
            char nm[20];
            DWORD toff = d.OriginalFirstThunk + t * 8, soff = d.FirstThunk + t * 8;
            if (toff > size_img - 8 || soff > size_img - 8) break;
            if (!rd(base + toff, &th, 8) || !th) break;
            if (th & IMAGE_ORDINAL_FLAG64) continue;
            if ((th >> 31) != 0) continue; /* not a valid hint/name RVA */
            if ((DWORD)th > size_img - 3) continue;
            if (!rd_str(base, size_img, (DWORD)th + 2, nm, sizeof nm)) continue;
            if (strcmp(nm, "GetProcAddress") != 0) continue;
            if (nfound < HTWET_MAX_SLOTS) {
                found[nfound].rva = soff;
                memcpy(found[nfound].dll, dll, sizeof dll);
                nfound++;
            } else {
                extra++;
            }
        }
    }
    lg_s("imports   : "); lg_u(ndesc); lg_s(" descriptors read; GetProcAddress found by name in "); lg_u((unsigned)(nfound + extra));
    lg_s(" slot(s)\r\n");
    if (nfound == 0) {
        lg_s("decision  : NOT HOOKED - shadPS4.exe does not import GetProcAddress by name from a loader DLL "
             "(api-ms-win-core-libraryloader-*, kernel32, kernelbase). Nothing was changed.\r\n");
        return 0;
    }
    if (extra) {
        lg_s("note      : more than "); lg_u(HTWET_MAX_SLOTS); lg_s(" slots; only the first "); lg_u(HTWET_MAX_SLOTS); lg_s(" are considered\r\n");
    }
    return nfound;
}

#ifdef HTWET_TEST_SIM_RID
/* TEST BUILD ONLY: step 1 on any mapped image (test\findslots.c maps shadPS4.exe with SEC_IMAGE, read-only, nothing runs). */
__declspec(dllexport) int htwet_test_find_slots(const void* base, DWORD* rvas, char (*dlls)[64], int cap, char* log, int logcap)
{
    Found f[HTWET_MAX_SLOTS + 1];
    int n, i;
    g_log_len = 0;
    g_log[0] = 0;
    n = find_gpa_slots((const BYTE*)base, f);
    for (i = 0; i < n && i < cap; i++) {
        rvas[i] = f[i].rva;
        memcpy(dlls[i], f[i].dll, 64);
    }
    for (i = 0; i < logcap - 1 && i < g_log_len; i++) log[i] = g_log[i];
    if (logcap > 0) log[i < logcap ? i : logcap - 1] = 0;
    return n;
}
#endif

static void iat_install(void)
{
    const BYTE* base = (const BYTE*)GetModuleHandleW(NULL);
    Found found[HTWET_MAX_SLOTS + 1];
    int nfound, k, hooked = 0;
    PFN_GPA kb_gpa = NULL;
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    if (kb) kb_gpa = (PFN_GPA)(void*)GetProcAddress(kb, "GetProcAddress");

    /* 1. find every GetProcAddress thunk, by name */
    nfound = find_gpa_slots(base, found);
    if (nfound <= 0) return;

    /* 2. check and swap each slot */
    for (k = 0; k < nfound; k++) {
        ULONG_PTR* slot = (ULONG_PTR*)(base + found[k].rva);
        ULONG_PTR old = 0, now = 0;
        HMODULE om = NULL;
        DWORD prot = 0, prot2 = 0;
        PVOID prev;
        lg_s("import    : "); lg_s(found[k].dll); lg_s(" GetProcAddress slot rva "); lg_x(found[k].rva);
        lg_s(" (research rva "); lg_x(htl_mode() ? HTL_GPA_RVA : HTWET_RESEARCH_GPA_RVA); /* HTL-1: bb-probe.exe 0.9.43 */
        lg_s(found[k].rva == (htl_mode() ? HTL_GPA_RVA : HTWET_RESEARCH_GPA_RVA) ? ": same)" : htl_mode() ? ": differs - another Lantern build?)" : htl_bbport() ? ": shadPS4's; none is known for bbport)" /* BBPort */ : ": differs - another shadPS4 build?)");
        lg_s("\r\n");
        if (found[k].rva & 7u) { lg_s("  result  : skipped - the slot is not 8-byte aligned\r\n"); continue; }
        if (!rd(slot, &old, sizeof old) || !old) { lg_s("  result  : skipped - the slot is unreadable or empty\r\n"); continue; }
        lg_s("  old     : "); lg_x(old); lg_s(" = "); lg_mod((const void*)old);
        lg_s(kb_gpa && old == (ULONG_PTR)kb_gpa ? " (= kernelbase!GetProcAddress)" : " (not kernelbase!GetProcAddress)");
        lg_s("\r\n");
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)old, &om) || !om) {
            lg_s("  result  : skipped - the old value is not inside a loaded module\r\n");
            continue;
        }
        if (om == g_self_mod) { lg_s("  result  : skipped - already hooked by this DLL\r\n"); continue; }
        if (same_base_name(om, g_self_mod)) {
            lg_s("  result  : skipped - already hooked by another copy of this DLL (a version.dll outside System32)\r\n");
            continue;
        }
        {
            MEMORY_BASIC_INFORMATION mbi;
            DWORD want;
            if (VirtualQuery(slot, &mbi, sizeof mbi) != sizeof mbi || mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE ||
                (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
                lg_s("  result  : skipped - the slot's page is not a committed, accessible page of the exe image\r\n");
                continue;
            }
            /* keep an execute bit if the page has one (an IAT merged into code); normally .rdata = PAGE_READONLY */
            want = (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ? PAGE_EXECUTE_READWRITE
                                                                                                                       : PAGE_READWRITE;
            if (!VirtualProtect(slot, sizeof(ULONG_PTR), want, &prot) &&
                !VirtualProtect(slot, sizeof(ULONG_PTR), want == PAGE_READWRITE ? PAGE_WRITECOPY : PAGE_EXECUTE_WRITECOPY, &prot)) {
                lg_s("  result  : skipped - VirtualProtect failed (error "); lg_u(GetLastError()); lg_s(")\r\n");
                continue;
            }
        }
        g_real_gpa[hooked] = (PFN_GPA)old; /* the hook reads this; it is set before the slot points at the hook */
        MemoryBarrier();
        prev = InterlockedCompareExchangePointer((PVOID volatile*)slot, (PVOID)HOOKS[hooked], (PVOID)old);
        VirtualProtect(slot, sizeof(ULONG_PTR), prot, &prot2);
        if ((ULONG_PTR)prev != old) {
            lg_s("  result  : skipped - the slot changed while hooking (now "); lg_x((ULONG_PTR)prev); lg_s(")\r\n");
            continue;
        }
        rd(slot, &now, sizeof now);
        lg_s("  new     : "); lg_x(now); lg_s(" = "); lg_mod((const void*)now); lg_s(" hook "); lg_u((unsigned)hooked);
        lg_s(" (protection "); lg_x(prot); lg_s(" -> "); lg_x(prot2); lg_s(" while writing -> "); lg_x(prot); lg_s(" restored)\r\n");
        g_hookinfo.slot_rva[hooked] = found[k].rva;
        memcpy(g_hookinfo.dll[hooked], found[k].dll, sizeof found[k].dll);
        if (found[k].rva == (htl_mode() ? HTL_GPA_RVA : HTWET_RESEARCH_GPA_RVA)) g_hookinfo.research_match = 1; /* HTL-1 */
        hooked++;
    }
    g_hookinfo.hooked = hooked;
    if (hooked) {
        HMODULE pin = NULL;
        g_hookinfo.active = 1;
        /* the IAT now points into this DLL: it must never be unloaded */
        int pinned = GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void*)HOOKS[0], &pin) != 0;
        lg_s("decision  : HOOKED "); lg_u((unsigned)hooked);
        lg_s(" slot(s). GetProcAddress(<vulkan-1.dll>, \"vkGetInstanceProcAddr\") will return the watch wrapper; every other call "
             "passes through unchanged. ");
        lg_s(pinned ? "This DLL is pinned (never unloaded).\r\n" : "Pinning this DLL failed (it stays loaded as a static import).\r\n");
    } else {
        lg_s("decision  : NOT HOOKED - no slot passed the checks above. Nothing was changed.\r\n");
    }
}

/* ---------------------------------------------------------------- status file and attach */

static void lg_env(const WCHAR* name)
{
    DWORD n = GetEnvironmentVariableW(name, g_env, ENV_CAP);
    lg_s("  ");
    lg_w(name);
    if (n == 0) { lg_s(" = (not set)\r\n"); return; }
    if (n >= ENV_CAP) { lg_s(" = (too long)\r\n"); return; }
    lg_s(" = ");
    lg_w(g_env);
    lg_s("\r\n");
}

static void write_status(const SYSTEMTIME* st)
{
    HANDLE h;
    DWORD wr = 0;
    WCHAR num[16];
    DWORD pid = GetCurrentProcessId();
    int i, k;
    g_tmp[0] = 0;
    if (!wcat(g_tmp, PATH_CAP, g_dir) || !wcat(g_tmp, PATH_CAP, L"\\htwet_logs")) return;
    CreateDirectoryW(g_tmp, NULL); /* ERROR_ALREADY_EXISTS is fine */
    if (!wcat(g_tmp, PATH_CAP, L"\\htwet_proxy_")) return;
    {
        unsigned v[6];
        v[0] = st->wYear; v[1] = st->wMonth; v[2] = st->wDay; v[3] = st->wHour; v[4] = st->wMinute; v[5] = st->wSecond;
        k = 0;
        num[k++] = (WCHAR)(L'0' + (v[0] / 1000) % 10); num[k++] = (WCHAR)(L'0' + (v[0] / 100) % 10);
        num[k++] = (WCHAR)(L'0' + (v[0] / 10) % 10); num[k++] = (WCHAR)(L'0' + v[0] % 10);
        for (i = 1; i < 6; i++) {
            if (i == 3) num[k++] = L'_';
            num[k++] = (WCHAR)(L'0' + (v[i] / 10) % 10);
            num[k++] = (WCHAR)(L'0' + v[i] % 10);
        }
        num[k] = 0;
        if (!wcat(g_tmp, PATH_CAP, num) || !wcat(g_tmp, PATH_CAP, L"_")) return;
    }
    {
        WCHAR t[12], r[12];
        int n = 0;
        do { t[n++] = (WCHAR)(L'0' + pid % 10); pid /= 10; } while (pid && n < 11);
        for (i = 0; i < n; i++) r[i] = t[n - 1 - i];
        r[n] = 0;
        if (!wcat(g_tmp, PATH_CAP, r) || !wcat(g_tmp, PATH_CAP, L".txt")) return;
    }
    h = CreateFileW(g_tmp, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    WriteFile(h, g_log, (DWORD)g_log_len, &wr, NULL);
    CloseHandle(h);
}

static void proxy_attach(HINSTANCE self)
{
    DWORD n, rid;
    int i, base, len, enabled, plog, online = 0; /* BBPort: online */
    SYSTEMTIME st;

    /* 1. exe file name gate: anything but shadPS4.exe -> nothing at all.
     * w006: also ht_e2e_host.exe = our offline test hosts (a stand-in named shadPS4.exe blocked the user's launcher on 11-23;
     * no other program has this name) */
    n = GetModuleFileNameW(NULL, g_exe, PATH_CAP);
    if (n == 0 || n >= PATH_CAP) return;
    base = 0;
    for (i = 0; g_exe[i]; i++)
        if (g_exe[i] == L'\\' || g_exe[i] == L'/') base = i + 1;
    /* HTL-1: the host decides (htwet_lantern.c): shadPS4.exe / ht_e2e_host.exe as before; bb-probe.exe (Lantern Engine) only with
     * Lantern's files beside it (Lantern mode); ht_e2e_host.exe with those files = the Lantern test host; anything else: nothing */
    (void)base;
    g_host = htl_host_of(g_exe, g_host_why, (int)sizeof g_host_why);
    if (g_host == HTL_HOST_NONE) return;
    htl_set_mode(g_host == HTL_HOST_LANTERN);
    htl_set_bbport(g_host == HTL_HOST_BBPORT); /* BBPort: bbport mode = shadPS4 mode (htl_mode() 0) + the places marked BBPort */

    /* 2. this DLL's folder */
    n = GetModuleFileNameW(self, g_dir, PATH_CAP);
    if (n == 0 || n >= PATH_CAP - 64) return;
    len = (int)n;
    while (len > 0 && g_dir[len - 1] != L'\\' && g_dir[len - 1] != L'/') len--;
    if (len <= 1) return;
    g_dir[len - 1] = 0;

    /* 3. INI */
    g_tmp[0] = 0;
    len = -1;
    if (wcat(g_tmp, PATH_CAP, g_dir) && wcat(g_tmp, PATH_CAP, L"\\" HTWET_INI_NAME)) len = htwet_ini_load(g_tmp, g_ini, (int)sizeof g_ini);
    enabled = htwet_ini_get_int(g_ini, len, "enabled", 1);
    /* 2.0.0: the proxy file is written only with logs = 1 (default 0; proxy_log = 0 still turns it off then) */
    plog = htwet_ini_get_int(g_ini, len, "logs", 0) == 1 && htwet_ini_get_int(g_ini, len, "proxy_log", 1) != 0;
    if (!enabled) return; /* enabled=0 switches everything off, including this file */
    /* BBPort mode only: an online / co-op launch switches the DLL off completely - nothing is hooked, so the layer never
     * starts: no shader is changed, no game memory is read, no flag is written. The environment is the launcher's (inherited). */
    if (g_host == HTL_HOST_BBPORT) online = htl_bbport_online(g_online_why, (int)sizeof g_online_why);

    GetLocalTime(&st);
    rid = htwet_integrity_rid();
    g_hookinfo.integrity = rid;

    lg_s("Hunter's Tempest " HT20_VERSION_DISPLAY " proxy (VERSION.dll forwarder + GetProcAddress IAT hook)\r\n");
    /* BBPort: BBPort's "build     : ... a TEST build" line is gone; the host line below names the mode */
    lg_s("time      : ");
    lg_u(st.wYear); lg_s("-"); lg_u2(st.wMonth); lg_s("-"); lg_u2(st.wDay); lg_s(" ");
    lg_u2(st.wHour); lg_s(":"); lg_u2(st.wMinute); lg_s(":"); lg_u2(st.wSecond); lg_s("\r\n");
    lg_s("exe       : "); lg_w(g_exe); lg_s("\r\n");
    lg_s("host      : "); lg_s(g_host == HTL_HOST_LANTERN ? "Lantern mode (" HTL_ID ") - " : g_host == HTL_HOST_BBPORT ? "BBPort mode (" HTB_ID ") - " : "shadPS4 mode - "); lg_s(g_host_why); lg_s("\r\n"); /* HTL-1; BBPort: + bbport */
    lg_s("pid       : "); lg_u(GetCurrentProcessId()); lg_s("\r\n");
    lg_s("dll folder: "); lg_w(g_dir); lg_s("\r\n");
    lg_s("ini       : "); lg_s(len < 0 ? "missing (defaults: enabled=1 logs=0)" : "read"); lg_s("\r\n");
    lg_s("integrity : "); lg_x(rid);
    lg_s(RID_TXT[rid == 0 ? 0 : rid >= 0x4000 ? 4 : rid >= 0x3000 ? 3 : rid >= 0x2000 ? 2 : 1]);
    lg_s("\r\n");
    if (online) { /* BBPort */
        lg_s("decision  : OFF - bbport online / co-op launch: "); lg_s(g_online_why);
        lg_s(". Nothing was hooked: no shader is changed, no game memory is read, no flag is written.\r\n");
        if (plog) write_status(&st);
        return;
    }
    lg_s("entry     : iat-hook (works at any integrity level; no Vulkan layer manifest and no environment variable is used)\r\n");
    iat_install();
    lg_s("env (information only, nothing is set):\r\n");
    lg_env(L"VK_ADD_LAYER_PATH");
    lg_env(L"VK_LAYER_PATH");
    lg_env(L"VK_LOADER_LAYERS_ENABLE");
    lg_env(L"VK_LOADER_LAYERS_DISABLE");
    lg_env(L"VK_INSTANCE_LAYERS");
    if (plog) write_status(&st);
}

/* No DisableThreadLibraryCalls: this DLL links the static CRT (Microsoft's documentation asks static-CRT DLLs to keep
 * the thread notifications). */
BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self_mod = hinst;
        htwet_core_set_module(hinst);
        proxy_attach(hinst);
    } else if (reason == DLL_PROCESS_DETACH) {
        htwet_core_detach(reserved != NULL);
    }
    return TRUE;
}
