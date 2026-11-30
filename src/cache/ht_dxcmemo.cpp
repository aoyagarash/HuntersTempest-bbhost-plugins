/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - DXC memo: stores and serves the compiled modules of Hunter's Tempest's own shader texts.
 */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <unknwn.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "ht_dxcmemo.h"
#include "ht_hostinfo.h"

namespace {

// ---------------------------------------------------------------- COM interfaces (dxcapi.h's vtable order)
constexpr GUID kIUnknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kClsidCompiler = {0x73e22d93, 0xe6ce, 0x47f3, {0xb5, 0xbf, 0xf0, 0x66, 0x4f, 0x39, 0xc1, 0xb0}};
constexpr GUID kIidCompiler3 = {0x228b4687, 0x5a6a, 0x4730, {0x90, 0x0c, 0x97, 0x02, 0xb2, 0x20, 0x3f, 0x54}};
constexpr GUID kIidOperationResult = {0xcedb484a, 0xd4e9, 0x445a, {0xb9, 0x91, 0xca, 0x21, 0xca, 0x15, 0x7d, 0xc2}};
constexpr GUID kIidBlob = {0x8ba5fb08, 0x5195, 0x40e2, {0xac, 0x58, 0x0d, 0x98, 0x9c, 0x3a, 0x01, 0x02}};
constexpr GUID kIidBlobEncoding = {0x7241d424, 0x2646, 0x4191, {0x97, 0xc0, 0x98, 0xe9, 0x6e, 0x42, 0xfc, 0x68}};
constexpr GUID kIidVersionInfo = {0xb04f5b50, 0x2059, 0x4f12, {0xa8, 0xff, 0xa1, 0xe0, 0xcd, 0xe1, 0xcc, 0x7e}};
constexpr GUID kIidVersionInfo2 = {0xfb6904c4, 0x42f0, 0x4b62, {0x9c, 0x46, 0x98, 0x3a, 0xf7, 0xda, 0x7c, 0x83}};

bool same(const GUID& a, const GUID& b) { return std::memcmp(&a, &b, sizeof(GUID)) == 0; }

class ExclusiveLock {
public:
    explicit ExclusiveLock(SRWLOCK& l) : l_(l) { AcquireSRWLockExclusive(&l_); }
    ~ExclusiveLock() { ReleaseSRWLockExclusive(&l_); }
    ExclusiveLock(const ExclusiveLock&) = delete;
    ExclusiveLock& operator=(const ExclusiveLock&) = delete;

private:
    SRWLOCK& l_;
};
class SharedLock {
public:
    explicit SharedLock(SRWLOCK& l) : l_(l) { AcquireSRWLockShared(&l_); }
    ~SharedLock() { ReleaseSRWLockShared(&l_); }
    SharedLock(const SharedLock&) = delete;
    SharedLock& operator=(const SharedLock&) = delete;

private:
    SRWLOCK& l_;
};

#ifdef HT_DXCMEMO_FAULT
bool fault_take(const char* name) {
    static SRWLOCK fl = SRWLOCK_INIT;
    static char used[256];
    char v[256] = {0};
    if (!GetEnvironmentVariableA("HTMEMO_FAULT", v, sizeof v)) return false;
    ExclusiveLock lk(fl);
    const size_t nl = std::strlen(name);
    for (const char* p = std::strstr(v, name); p; p = std::strstr(p + 1, name))
        if ((p == v || p[-1] == ',') && (p[nl] == 0 || p[nl] == ',')) {
            if (std::strstr(used, name)) return false;  // once per process
            strcat_s(used, sizeof used, name);
            strcat_s(used, sizeof used, ";");
            return true;
        }
    return false;
}
#define HT_FAULT(name)                              \
    do {                                            \
        if (fault_take(name)) throw std::bad_alloc(); \
    } while (0)
#else
#define HT_FAULT(name) ((void)0)
#endif

struct DxcBufferX {
    LPCVOID Ptr;
    SIZE_T Size;
    UINT Encoding;
};
struct IBlobX : IUnknown {
    virtual LPVOID STDMETHODCALLTYPE GetBufferPointer() = 0;
    virtual SIZE_T STDMETHODCALLTYPE GetBufferSize() = 0;
};
struct IBlobEncodingX : IBlobX {
    virtual HRESULT STDMETHODCALLTYPE GetEncoding(BOOL* known, UINT32* code_page) = 0;
};
struct IOperationResultX : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetStatus(HRESULT* status) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResult(IBlobX** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetErrorBuffer(IBlobEncodingX** errors) = 0;
};
struct ICompiler3X : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Compile(const DxcBufferX* source, LPCWSTR* args, UINT32 argc, IUnknown* include_handler,
                                              REFIID riid, LPVOID* result) = 0;
    virtual HRESULT STDMETHODCALLTYPE Disassemble(const DxcBufferX* object, REFIID riid, LPVOID* result) = 0;
};
struct IVersionInfoX : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetVersion(UINT32* major, UINT32* minor) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetFlags(UINT32* flags) = 0;
};
struct IVersionInfo2X : IVersionInfoX {
    virtual HRESULT STDMETHODCALLTYPE GetCommitInfo(UINT32* commit_count, char** commit_hash) = 0;
};
using CreateFn = HRESULT(STDMETHODCALLTYPE*)(REFCLSID clsid, REFIID iid, LPVOID* out);
using GetProcFn = FARPROC(WINAPI*)(HMODULE, LPCSTR);

// ---------------------------------------------------------------- SHA-256, CRC32
struct Sha256 {
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    uint8_t buf[64];
    uint64_t total = 0;
    size_t fill = 0;
    static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void block(const uint8_t* p) {
        static const uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
            0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
            0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
            0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
            0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void add(const void* data, size_t n) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        total += n;
        while (n) {
            if (!fill && n >= 64) {
                block(p);
                p += 64;
                n -= 64;
                continue;
            }
            const size_t take = std::min(n, 64 - fill);
            std::memcpy(buf + fill, p, take);
            fill += take;
            p += take;
            n -= take;
            if (fill == 64) {
                block(buf);
                fill = 0;
            }
        }
    }
    void u32(uint32_t v) { add(&v, 4); }
    void u64(uint64_t v) { add(&v, 8); }
    void done(uint8_t out[32]) {
        const uint64_t bits = total * 8;
        const uint8_t one = 0x80, zero = 0;
        add(&one, 1);
        while (fill != 56) add(&zero, 1);
        uint8_t len[8];
        for (int i = 0; i < 8; ++i) len[i] = (uint8_t)(bits >> (56 - 8 * i));
        add(len, 8);
        for (int i = 0; i < 8; ++i)
            for (int j = 0; j < 4; ++j) out[i * 4 + j] = (uint8_t)(h[i] >> (24 - 8 * j));
    }
};

uint32_t crc32_add(uint32_t crc, const void* data, size_t n) {
    static uint32_t table[256];
    static std::atomic<bool> ready{false};
    if (!ready.load(std::memory_order_acquire)) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready.store(true, std::memory_order_release);
    }
    const uint8_t* p = static_cast<const uint8_t*>(data);
    crc = ~crc;
    while (n--) crc = table[(crc ^ *p++) & 0xff] ^ (crc >> 8);
    return ~crc;
}

// ---------------------------------------------------------------- SPIR-V
constexpr uint32_t kSpvMagic = 0x07230203u;
constexpr uint32_t kSentinelHi = (uint32_t)(HT_DXCMEMO_SENTINEL >> 32);

bool spirv_walkable(const uint32_t* w, size_t n) {
    if (!w || n < 5 || w[0] != kSpvMagic || w[3] == 0 || w[4] != 0) return false;
    for (size_t i = 5; i < n;) {
        const uint32_t wc = w[i] >> 16;
        if (wc == 0 || i + wc > n) return false;
        i += wc;
    }
    return true;
}

// Moves the 64-bit integer constants in [from, from + window). -1: not walkable.
int rebase_words(uint32_t* w, size_t n, uint64_t from, uint64_t to, uint64_t window) {
    if (!spirv_walkable(w, n)) return -1;
    std::vector<uint8_t> is64(w[3], 0);
    int moved = 0;
    for (size_t i = 5; i < n;) {
        const uint32_t op = w[i] & 0xffffu, wc = w[i] >> 16;
        if (op == 21 /* OpTypeInt */ && wc >= 4 && w[i + 2] == 64 && w[i + 1] < is64.size()) is64[w[i + 1]] = 1;
        if ((op == 43 /* OpConstant */ || op == 50 /* OpSpecConstant */) && wc == 5 && w[i + 1] < is64.size() && is64[w[i + 1]]) {
            const uint64_t v = (uint64_t)w[i + 3] | ((uint64_t)w[i + 4] << 32);
            if (v >= from && v - from < window) {
                const uint64_t nv = to + (v - from);
                w[i + 3] = (uint32_t)nv;
                w[i + 4] = (uint32_t)(nv >> 32);
                ++moved;
            }
        }
        i += wc;
    }
    return moved;
}

// A module compiled at the sentinel: walkable, and the sentinel's high word appears only as the high word of a 64-bit
// constant inside the window (no split halves, no folded arithmetic on the address, no 64-bit constant near the window).
bool sentinel_module_safe(const uint32_t* w, size_t n, int* constants) {
    if (constants) *constants = 0;
    if (!spirv_walkable(w, n)) return false;
    std::vector<uint8_t> is64(w[3], 0);
    size_t hi_words = 0, in_window = 0;
    for (size_t k = 0; k < n; ++k) hi_words += w[k] == kSentinelHi;
    for (size_t i = 5; i < n;) {
        const uint32_t op = w[i] & 0xffffu, wc = w[i] >> 16;
        if (op == 21 && wc >= 4 && w[i + 2] == 64 && w[i + 1] < is64.size()) is64[w[i + 1]] = 1;
        if ((op == 43 || op == 50) && wc == 5 && w[i + 1] < is64.size() && is64[w[i + 1]]) {
            const uint64_t v = (uint64_t)w[i + 3] | ((uint64_t)w[i + 4] << 32);
            if (v >= HT_DXCMEMO_SENTINEL && v - HT_DXCMEMO_SENTINEL < HT_DXCMEMO_WINDOW) {
                ++in_window;  // its high word is kSentinelHi; its low word (0xc0de0000 + offset) never is
            } else if ((v >> 32) == kSentinelHi) {
                return false;  // near the sentinel but outside the window: derived from the address
            }
        }
        i += wc;
    }
    if (constants) *constants = (int)std::min<size_t>(in_window, 0x7fffffff);
    return hi_words == in_window;
}

// ---------------------------------------------------------------- state
std::atomic<long> g_live{0};

struct Key {
    uint8_t b[32];
    bool operator==(const Key& o) const { return std::memcmp(b, o.b, 32) == 0; }
};
struct KeyHash {
    size_t operator()(const Key& k) const {
        size_t h;
        std::memcpy(&h, k.b, sizeof h);
        return h;
    }
};
enum : uint32_t { kKindSpirv = 0, kKindNoMemo = 1, kKindFail = 2, kKindExact = 3 };
// kKindFail's words: [0] status (a failed HRESULT), [1] known, [2] code page (the error buffer's GetEncoding), [3] form
// (0 = the text as DXC gave it), [4] the error buffer's bytes, [5] GetResult's HRESULT, [6] 1 when GetResult gave a blob
// (always empty: a failure with a non-empty object is never kept), then the bytes padded to whole words.
constexpr size_t kFailHead = 7;
struct Entry {
    std::vector<uint32_t> words;  // at the sentinel
    uint32_t kind = kKindSpirv;
    bool prebuilt = false;
};

struct Store {
    std::wstring dir, user_path, prebuilt_path;  // prebuilt_path: made at the first load (it names the DXC version)
    std::string prebuilt_name, prebuilt_state = "not looked for yet";
    std::string tag;
    HANDLE file = INVALID_HANDLE_VALUE;
    bool writable = false, loaded = false;
    uint64_t size = 0;
    SRWLOCK io = SRWLOCK_INIT;
    std::string loaded_version;
    long user_records = 0, prebuilt_records = 0, corrupt = 0, prebuilt_ignored = 0, start_overs = 0;
    uint64_t torn_bytes = 0;
};

struct Slot {
    HMODULE mod = nullptr;
    CreateFn real = nullptr;
    INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    std::string version;
};
constexpr int kSlots = 8;

struct State {
    SRWLOCK lock = SRWLOCK_INIT;  // map, stores, slots
    std::unordered_map<Key, Entry, KeyHash> map;
    std::vector<Store*> stores;
    Slot slots[kSlots];
    std::atomic<bool> enabled{false};
    bool installed = false;
    int mode = 0;  // 0 none, 1 owner, 2 attached
    std::string off_why;
    GetProcFn prev_gpa = nullptr;
    std::vector<std::pair<void**, void*>> patched;  // IAT slots and what they held
    uint64_t cap = HT_DXCMEMO_CAP_BYTES;
    std::atomic<long> hits_user{0}, hits_prebuilt{0}, compiled{0}, passed{0}, rebased{0}, failures{0}, stored{0}, unsafe{0},
        io_errors{0}, constants_moved{0}, no_memo_hits{0};
    std::atomic<long> fail_stored{0}, fail_hits{0}, fail_not_stored{0}, exact_stored{0}, exact_hits{0}, dxc_calls{0};
    SRWLOCK owners_lock = SRWLOCK_INIT;
    std::unordered_map<uint64_t, uint32_t> owners;  // under owners_lock
    std::atomic<uint32_t> owners_seen{0};
    std::atomic<long long> hit_ticks{0}, hit_max_ticks{0};
    // attached: the owner module's exports
    size_t (*owner_status)(char*, size_t) = nullptr;
    std::wstring owner_name;
};
State& st() {
    static State* s = new State;  // never destroyed: live COM objects may outlive static destruction
    return *s;
}

std::string narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 0x80 ? (char)c : '?';
    return s;
}

// ---------------------------------------------------------------- COM objects handed to bbhost
class Blob final : public IBlobEncodingX {
public:
    // `bytes` of `words` (a text blob's last word is padded); known / code_page: GetEncoding's answer.
    Blob(std::vector<uint32_t>&& words, size_t bytes, bool known, UINT32 code_page)
        : words_(std::move(words)), bytes_(std::min(bytes, words_.size() * 4)), known_(known), cp_(code_page) {
        g_live.fetch_add(1);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        if (same(iid, kIUnknown) || same(iid, kIidBlob) || same(iid, kIidBlobEncoding)) {
            AddRef();
            *out = static_cast<IBlobEncodingX*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)refs_.fetch_add(1) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        const long r = refs_.fetch_sub(1) - 1;
        if (r == 0) delete this;
        return (ULONG)r;
    }
    LPVOID STDMETHODCALLTYPE GetBufferPointer() override { return words_.empty() ? (LPVOID)&empty_ : (LPVOID)words_.data(); }
    SIZE_T STDMETHODCALLTYPE GetBufferSize() override { return bytes_; }
    HRESULT STDMETHODCALLTYPE GetEncoding(BOOL* known, UINT32* code_page) override {
        if (known) *known = known_ ? TRUE : FALSE;
        if (code_page) *code_page = cp_;
        return S_OK;
    }

private:
    ~Blob() { g_live.fetch_sub(1); }
    std::atomic<long> refs_{1};
    std::vector<uint32_t> words_;
    size_t bytes_;
    bool known_;
    UINT32 cp_;
    uint32_t empty_ = 0;
};

class Result final : public IOperationResultX {
public:
    explicit Result(std::vector<uint32_t>&& spirv) : status_(S_OK), result_hr_(S_OK) {
        const size_t bytes = spirv.size() * 4;
        object_ = new Blob(std::move(spirv), bytes, false, 0);
        try {
            errors_ = new Blob({}, 0, true, 65001u);
        } catch (...) {
            object_->Release();
            throw;
        }
        g_live.fetch_add(1);
    }
    Result(HRESULT status, std::vector<uint32_t>&& text_words, size_t text_bytes, bool known, UINT32 cp, HRESULT result_hr, bool result_blob)
        : status_(status), result_hr_(result_hr) {
        errors_ = new Blob(std::move(text_words), text_bytes, known, cp);
        if (result_blob) {
            try {
                object_ = new Blob({}, 0, false, 0);
            } catch (...) {
                errors_->Release();
                throw;
            }
        }
        g_live.fetch_add(1);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        if (same(iid, kIUnknown) || same(iid, kIidOperationResult)) {
            AddRef();
            *out = static_cast<IOperationResultX*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)refs_.fetch_add(1) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        const long r = refs_.fetch_sub(1) - 1;
        if (r == 0) delete this;
        return (ULONG)r;
    }
    HRESULT STDMETHODCALLTYPE GetStatus(HRESULT* status) override {
        if (!status) return E_INVALIDARG;
        *status = status_;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetResult(IBlobX** result) override {
        if (!result) return E_INVALIDARG;
        if (!object_) {
            *result = nullptr;
            return result_hr_;
        }
        object_->AddRef();
        *result = object_;
        return result_hr_;
    }
    HRESULT STDMETHODCALLTYPE GetErrorBuffer(IBlobEncodingX** errors) override {
        if (!errors) return E_INVALIDARG;
        errors_->AddRef();
        *errors = errors_;
        return S_OK;
    }

private:
    ~Result() {
        if (object_) object_->Release();
        errors_->Release();
        g_live.fetch_sub(1);
    }
    std::atomic<long> refs_{1};
    HRESULT status_, result_hr_;
    Blob* object_ = nullptr;
    Blob* errors_ = nullptr;
};

// ---------------------------------------------------------------- memo files
constexpr char kMagic[8] = {'H', 'T', 'D', 'X', 'C', 'M', 'M', '1'};
constexpr uint32_t kFormat = 1, kRecMagic = 0x524d5448u , kFlagPrebuilt = 1;

std::vector<uint8_t> header_bytes(const std::string& version, uint32_t flags) {
    std::vector<uint8_t> h;
    const auto put32 = [&](uint32_t v) { h.insert(h.end(), (uint8_t*)&v, (uint8_t*)&v + 4); };
    const uint32_t vl = (uint32_t)version.size(), vpad = (vl + 3) & ~3u, total = 36 + vpad + 4;
    h.insert(h.end(), kMagic, kMagic + 8);
    put32(kFormat);
    put32(total);
    const uint64_t s = HT_DXCMEMO_SENTINEL;
    h.insert(h.end(), (uint8_t*)&s, (uint8_t*)&s + 8);
    put32((uint32_t)HT_DXCMEMO_WINDOW);
    put32(flags);
    put32(vl);
    h.insert(h.end(), version.begin(), version.end());
    h.resize(36 + vpad, 0);
    put32(crc32_add(0, h.data(), h.size()));
    return h;
}

// The header's length when it is ours for `version` (0: not).
size_t header_ok(const std::vector<uint8_t>& f, const std::string& version) {
    const std::vector<uint8_t> want = header_bytes(version, 0);
    if (f.size() < want.size()) return 0;
    std::vector<uint8_t> got(f.begin(), f.begin() + want.size());
    uint32_t flags;
    std::memcpy(&flags, got.data() + 28, 4);
    if ((flags & ~kFlagPrebuilt) != 0) return 0;
    std::memset(got.data() + 28, 0, 4);
    std::vector<uint8_t> want0 = want;
    if (std::memcmp(got.data(), want0.data(), want.size() - 4) != 0) return 0;
    uint32_t crc;
    std::memcpy(&crc, f.data() + want.size() - 4, 4);
    if (crc != crc32_add(0, f.data(), want.size() - 4)) return 0;
    return want.size();
}

std::vector<uint8_t> record_bytes(const Key& k, uint32_t kind, const std::vector<uint32_t>& words) {
    std::vector<uint8_t> r;
    const auto put32 = [&](uint32_t v) { r.insert(r.end(), (uint8_t*)&v, (uint8_t*)&v + 4); };
    const uint32_t wc = (uint32_t)words.size(), payload = 32 + 4 + 4 + wc * 4 + 4;
    r.reserve(8 + payload);
    put32(kRecMagic);
    put32(payload);
    r.insert(r.end(), k.b, k.b + 32);
    put32(kind);
    put32(wc);
    r.insert(r.end(), (const uint8_t*)words.data(), (const uint8_t*)words.data() + wc * 4);
    put32(crc32_add(0, r.data() + 8, r.size() - 8));
    return r;
}

bool read_all(HANDLE f, std::vector<uint8_t>& out, uint64_t cap) {
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart < 0) return false;
    if ((uint64_t)sz.QuadPart > cap) return false;
    out.resize((size_t)sz.QuadPart);
    LARGE_INTEGER zero{};
    SetFilePointerEx(f, zero, nullptr, FILE_BEGIN);
    size_t at = 0;
    while (at < out.size()) {
        DWORD got = 0;
        const DWORD want = (DWORD)std::min<size_t>(out.size() - at, 1u << 30);
        if (!ReadFile(f, out.data() + at, want, &got, nullptr) || !got) return false;
        at += got;
    }
    return true;
}

bool write_all(HANDLE f, const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    while (n) {
        DWORD put = 0;
        if (!WriteFile(f, b, (DWORD)std::min<size_t>(n, 1u << 30), &put, nullptr) || !put) return false;
        b += put;
        n -= put;
    }
    return true;
}

// Parses records after the header; good ones go to `map` (first wins). Returns the end of the last good record.
size_t parse_records(const std::vector<uint8_t>& f, size_t at, bool prebuilt, std::unordered_map<Key, Entry, KeyHash>& map, long& good,
                     long& corrupt) {
    while (at + 8 <= f.size()) {
        uint32_t magic, payload;
        std::memcpy(&magic, f.data() + at, 4);
        std::memcpy(&payload, f.data() + at + 4, 4);
        if (magic != kRecMagic || payload < 44 || (payload & 3) || payload > f.size() - at - 8) break;  // torn or garbage
        const uint8_t* p = f.data() + at + 8;
        uint32_t kind, wc, crc;
        std::memcpy(&kind, p + 32, 4);
        std::memcpy(&wc, p + 36, 4);
        std::memcpy(&crc, p + payload - 4, 4);
        if ((uint64_t)wc * 4 + 44 != payload) break;
        const uint32_t* w = reinterpret_cast<const uint32_t*>(p + 40);
        const bool fail_ok = kind == kKindFail && wc >= kFailHead && (int32_t)w[0] < 0 && w[3] == 0 && w[4] <= (wc - kFailHead) * 4 &&
                             (wc - kFailHead) * 4 - w[4] < 4 && w[6] <= 1;
        if (crc != crc32_add(0, p, payload - 4) || kind > kKindExact || (kind == kKindFail && !fail_ok) ||
            ((kind == kKindSpirv || kind == kKindExact) && !spirv_walkable(w, wc))) {
            ++corrupt;  // a damaged record whose frame is intact: skipped
        } else {
            Key k;
            std::memcpy(k.b, p, 32);
            if (map.find(k) == map.end()) {
                Entry e;
                e.kind = kind;
                e.prebuilt = prebuilt;
                e.words.assign(reinterpret_cast<const uint32_t*>(p + 40), reinterpret_cast<const uint32_t*>(p + 40) + wc);
                map.emplace(k, std::move(e));
            }
            ++good;
        }
        at += 8 + payload;
    }
    return at;
}

HANDLE open_rw(const std::wstring& path, bool& writable) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    writable = f != INVALID_HANDLE_VALUE;
    if (f == INVALID_HANDLE_VALUE)  // another bbhost has it: read what is there, keep this run's misses in memory
        f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    return f;
}

bool start_over(Store& s, const std::string& version) {
    State& g = st();
    if (s.file != INVALID_HANDLE_VALUE) CloseHandle(s.file);
    s.file = INVALID_HANDLE_VALUE;
    s.writable = false;
    s.size = 0;
    const std::wstring tmp = s.user_path + L".tmp";
    const std::vector<uint8_t> h = header_bytes(version, 0);
    HANDLE t = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (t == INVALID_HANDLE_VALUE) {
        g.io_errors.fetch_add(1);
        return false;
    }
    const bool ok = write_all(t, h.data(), h.size()) && FlushFileBuffers(t);
    CloseHandle(t);
    if (!ok || !MoveFileExW(tmp.c_str(), s.user_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        g.io_errors.fetch_add(1);
        return false;
    }
    bool w = false;
    s.file = open_rw(s.user_path, w);
    s.writable = w && s.file != INVALID_HANDLE_VALUE;
    s.size = h.size();
    return s.writable;
}

void load_store_locked(Store& s, const std::string& version);
void load_store(Store& s, const std::string& version) {
    ExclusiveLock lk(s.io);
    s.loaded = true;
    try {
        load_store_locked(s, version);
    } catch (...) {
        st().io_errors.fetch_add(1);
        if (s.file != INVALID_HANDLE_VALUE) CloseHandle(s.file);
        s.file = INVALID_HANDLE_VALUE;
        s.writable = false;
        s.prebuilt_state = "not read (no memory)";
    }
}
void load_store_locked(Store& s, const std::string& version) {
    State& g = st();
    s.loaded_version = version;
    bool w = false;
    s.file = open_rw(s.user_path, w);
    s.writable = w;
    if (s.file == INVALID_HANDLE_VALUE) g.io_errors.fetch_add(1);  // no folder or no access: this run's misses stay in memory
    if (s.file != INVALID_HANDLE_VALUE) {
        std::vector<uint8_t> f;
        const bool read = read_all(s.file, f, g.cap);
        const size_t h = read ? header_ok(f, version) : 0;
        if (!h) {
            // empty, another format / DXC / sentinel, unreadable, or past the cap: start over (only a writer may)
            if (!f.empty()) ++s.start_overs;  // (an empty file only gets its header)
            if (s.writable) start_over(s, version);
        } else {
            const size_t end = parse_records(f, h, false, g.map, s.user_records, s.corrupt);
            s.size = end;
            if (end < f.size()) {
                s.torn_bytes += f.size() - end;
                if (s.writable) {  // cut the torn tail: the next record goes after the last good one
                    LARGE_INTEGER at;
                    at.QuadPart = (LONGLONG)end;
                    if (!SetFilePointerEx(s.file, at, nullptr, FILE_BEGIN) || !SetEndOfFile(s.file)) g.io_errors.fetch_add(1);
                }
            }
        }
    }
    {
        char host[128] = {0}, name[260] = {0};
        ht_host_version(host, sizeof host);
        ht_dxcmemo_prebuilt_name(name, sizeof name, host, version.c_str());
        s.prebuilt_name = name;
        s.prebuilt_path = s.dir + L"\\";
        for (const char* c = name; *c; ++c) s.prebuilt_path += (wchar_t)(unsigned char)*c;  // ASCII only (the name's rule)
    }
    HANDLE p = CreateFileW(s.prebuilt_path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (p == INVALID_HANDLE_VALUE) s.prebuilt_state = "missing";
    if (p != INVALID_HANDLE_VALUE) {
        struct Closer {
            HANDLE h;
            ~Closer() { CloseHandle(h); }
        } closer{p};
        std::vector<uint8_t> f;
        if (read_all(p, f, 4 * g.cap)) {
            const size_t h = header_ok(f, version);
            if (h) {
                long bad = 0;
                parse_records(f, h, true, g.map, s.prebuilt_records, bad);
                s.corrupt += bad;
                s.prebuilt_state = "read";
            } else {
                ++s.prebuilt_ignored;  // made with another DXC, sentinel or format
                s.prebuilt_state = "ignored (another DXC or format)";
            }
        } else {
            s.prebuilt_state = "unreadable";
        }
    }
    HT_FAULT("load");  // (tests) a bad_alloc with s.io and g.lock held
}

void append_record(Store& s, const std::vector<uint8_t>& rec, const std::string& version) {
    State& g = st();
    ExclusiveLock lk(s.io);
    HT_FAULT("append");  // (tests) a bad_alloc with s.io held
    if (s.writable && s.size + rec.size() > g.cap) {  // past the cap: begin again (this run keeps its map)
        ++s.start_overs;
        start_over(s, version);
    }  // past the cap: begin again (this run keeps its map)
    if (s.writable) {
        LARGE_INTEGER at;
        at.QuadPart = (LONGLONG)s.size;
        if (SetFilePointerEx(s.file, at, nullptr, FILE_BEGIN) && write_all(s.file, rec.data(), rec.size())) {
            s.size += rec.size();
            g.stored.fetch_add(1);
        } else {
            SetFilePointerEx(s.file, at, nullptr, FILE_BEGIN);
            SetEndOfFile(s.file);
            s.writable = false;  // disk full or similar: memory only from here
            g.io_errors.fetch_add(1);
        }
    }
}

std::string ht_tag(const char* p, size_t n) {
    static const char marker[] = HT_DXCMEMO_MARKER, lead[] = "// ---- ";
    const size_t ml = sizeof marker - 1, ll = sizeof lead - 1;
    for (size_t at = 0; at + ml <= n;) {
        const void* hit = std::memchr(p + at, marker[0], n - at - ml + 1);
        if (!hit) break;
        const size_t i = (size_t)((const char*)hit - p);
        if (std::memcmp(p + i, marker, ml) == 0) {
            size_t b = i;
            while (b > 0 && p[b - 1] != '\n') --b;  // the line's start
            if (i - b > ll && std::memcmp(p + b, lead, ll) == 0) {
                const char* t = p + b + ll;
                const size_t room = i - b - ll;
                for (const char* tag : {HT_DXCMEMO_TAG_GROUND, HT_DXCMEMO_TAG_ENEMY}) {
                    const size_t tl = std::strlen(tag);
                    if (room > tl && std::memcmp(t, tag, tl) == 0 && (t[tl] == ':' || t[tl] == ' ')) return tag;
                }
            }
        }
        at = i + 1;
    }
    return {};
}

int hexv(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    return -1;  // bbhost prints lower case (%016llx)
}

// The index of the define's value argument and the live address; -1 when the arguments are not exactly bbhost's form.
int find_define(LPCWSTR* args, UINT32 argc, uint64_t& live) {
    static const wchar_t pre[] = L"BBHOST_DATA=0x";
    const size_t pl = 14;
    int at = -1, mentions = 0;
    for (UINT32 i = 0; i < argc; ++i) {
        if (!args[i]) return -1;
        if (std::wcsstr(args[i], L"BBHOST_DATA")) ++mentions;
        if (i > 0 && std::wcscmp(args[i - 1], L"-D") == 0 && std::wcsncmp(args[i], pre, pl) == 0) {
            const wchar_t* v = args[i] + pl;
            uint64_t x = 0;
            int k = 0;
            for (; k < 16; ++k) {
                const int d = hexv(v[k]);
                if (d < 0) break;
                x = x << 4 | (uint64_t)d;
            }
            if (k != 16 || std::wcscmp(v + 16, L"ull") != 0) return -1;
            if (at >= 0) return -1;
            at = (int)i;
            live = x;
        }
    }
    return mentions == 1 ? at : -1;
}

std::wstring sentinel_define() {
    wchar_t b[48];
    swprintf(b, 48, L"BBHOST_DATA=0x%016llxull", (unsigned long long)HT_DXCMEMO_SENTINEL);
    return b;
}

Key make_key(const std::string& version, const DxcBufferX* src, LPCWSTR* args, UINT32 argc, const char* kind_tag = "HTDXCMEMO-KEY-1") {
    Sha256 s;
    s.add(kind_tag, std::strlen(kind_tag) + 1);  // with its NUL
    s.u32((uint32_t)version.size());
    s.add(version.data(), version.size());
    s.u32(src->Encoding);
    s.u64((uint64_t)src->Size);
    s.add(src->Ptr, src->Size);
    s.u32(argc);
    for (UINT32 i = 0; i < argc; ++i) {
        const size_t l = std::wcslen(args[i]);
        s.u32((uint32_t)l);
        s.add(args[i], l * sizeof(wchar_t));
    }
    Key k;
    s.done(k.b);
    return k;
}

// ---------------------------------------------------------------- the wrapper compiler
std::string query_version(CreateFn real) {
    ICompiler3X* c = nullptr;
    if (!real || real(kClsidCompiler, kIidCompiler3, (void**)&c) != S_OK || !c) return {};
    char b[160];
    UINT32 major = 0, minor = 0, flags = 0, commits = 0;
    char* hash = nullptr;
    IVersionInfoX* v = nullptr;
    if (c->QueryInterface(kIidVersionInfo, (void**)&v) == S_OK && v) {
        v->GetVersion(&major, &minor);
        v->GetFlags(&flags);
        v->Release();
    }
    IVersionInfo2X* v2 = nullptr;
    if (c->QueryInterface(kIidVersionInfo2, (void**)&v2) == S_OK && v2) {
        v2->GetCommitInfo(&commits, &hash);  // DXC's CoTaskMemAlloc: a few bytes once per library, kept (as bbhost does)
        v2->Release();
    }
    c->Release();
    std::snprintf(b, sizeof b, "%u.%u flags %u (%u %s)", major, minor, flags, commits, hash ? hash : "");
    return b;
}

BOOL CALLBACK slot_version_once(PINIT_ONCE, PVOID p, PVOID*) {
    Slot* s = static_cast<Slot*>(p);
    try {
        s->version = query_version(s->real);
#ifdef HT_DXCMEMO_FAULT
        char sfx[64] = {0};  // (tests) another DXC: HTMEMO_TEST_DXC_SUFFIX is added to the version string
        if (GetEnvironmentVariableA("HTMEMO_TEST_DXC_SUFFIX", sfx, sizeof sfx) && sfx[0]) s->version += sfx;
#endif
    } catch (...) {
        s->version.clear();  // no memory: this library's compiles pass through
    }
    return TRUE;
}

// Every registered store loaded for `version` (first use). g.lock not held.
void ensure_loaded(const std::string& version) {
    State& g = st();
    {
        SharedLock lk(g.lock);
        bool all = true;
        for (Store* s : g.stores) all = all && s->loaded;
        if (all) return;
    }
    ExclusiveLock lk(g.lock);
    for (Store* s : g.stores)
        if (!s->loaded) load_store(*s, version);
}

Store* store_for(const std::string& tag) {
    State& g = st();  // g.lock held (shared is enough: the list only grows at init)
    for (Store* s : g.stores)
        if (s->tag == tag) return s;
    for (Store* s : g.stores)
        if (s->tag.empty()) return s;
    return g.stores.empty() ? nullptr : g.stores[0];
}

void note_owner(uint64_t addr, uint32_t mask) {
    State& g = st();
    g.owners_seen.fetch_or(mask);
    ExclusiveLock lk(g.owners_lock);
    g.owners[addr] |= mask;
}

// What a failed DXC result held, as bbhost's run_compile would read it.
struct FailInfo {
    HRESULT status = S_OK, result_hr = S_OK;
    bool have_errors = false, known = false, result_blob = false;
    UINT32 cp = 0;
    size_t result_size = 0;
    std::string text;  // the error buffer's bytes as GetBufferSize gives them
};
void read_failure(IOperationResultX* r, HRESULT status, FailInfo& f) {
    f.status = status;
    IBlobEncodingX* e = nullptr;
    if (r->GetErrorBuffer(&e) == S_OK && e) {
        struct Rel {
            IUnknown* p;
            ~Rel() { p->Release(); }
        } rel{e};
        BOOL known = FALSE;
        UINT32 cp = 0;
        e->GetEncoding(&known, &cp);
        f.known = known != FALSE;
        f.cp = cp;
        const void* ptr = e->GetBufferPointer();
        const size_t n = e->GetBufferSize();
        f.have_errors = ptr || !n;
        if (ptr && n) f.text.assign(static_cast<const char*>(ptr), n);
    }
    IBlobX* o = nullptr;
    f.result_hr = r->GetResult(&o);
    f.result_blob = o != nullptr;
    if (o) {
        f.result_size = o->GetBufferSize();
        o->Release();
    }
}
bool same_failure(const FailInfo& a, const FailInfo& b) {
    return a.status == b.status && a.have_errors == b.have_errors && a.known == b.known && a.cp == b.cp && a.text == b.text &&
           a.result_hr == b.result_hr && a.result_blob == b.result_blob && a.result_size == b.result_size;
}
bool failure_is_stable(const FailInfo& f) {
    if (!FAILED(f.status) || !f.have_errors || f.text.empty() || f.result_size != 0) return false;
    if (f.status != E_FAIL && HRESULT_FACILITY(f.status) != 0xAA) return false;
    std::string low = f.text;
    for (char& c : low) c = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    return low.find("out of memory") == std::string::npos && low.find("bad_alloc") == std::string::npos &&
           low.find("not enough memory") == std::string::npos;
}
std::vector<uint32_t> fail_words(const FailInfo& f) {
    std::vector<uint32_t> w(kFailHead + (f.text.size() + 3) / 4, 0);
    w[0] = (uint32_t)f.status;
    w[1] = f.known ? 1u : 0u;
    w[2] = f.cp;
    w[3] = 0;
    w[4] = (uint32_t)f.text.size();
    w[5] = (uint32_t)f.result_hr;
    w[6] = f.result_blob ? 1u : 0u;
    if (!f.text.empty()) std::memcpy(w.data() + kFailHead, f.text.data(), f.text.size());
    return w;
}

class Compiler final : public ICompiler3X {
public:
    Compiler(ICompiler3X* inner, Slot* slot) : inner_(inner), slot_(slot) { g_live.fetch_add(1); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_POINTER;
        if (same(iid, kIUnknown) || same(iid, kIidCompiler3)) {
            AddRef();
            *out = static_cast<ICompiler3X*>(this);
            return S_OK;
        }
        return inner_->QueryInterface(iid, out);  // IDxcVersionInfo / 2 / 3 and the rest: the real compiler's
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)refs_.fetch_add(1) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        const long r = refs_.fetch_sub(1) - 1;
        if (r == 0) delete this;
        return (ULONG)r;
    }
    HRESULT STDMETHODCALLTYPE Disassemble(const DxcBufferX* object, REFIID riid, LPVOID* result) override {
        return inner_->Disassemble(object, riid, result);
    }
    HRESULT STDMETHODCALLTYPE Compile(const DxcBufferX* src, LPCWSTR* args, UINT32 argc, IUnknown* include, REFIID riid, LPVOID* result) override {
        State& g = st();
        if (!g.enabled.load(std::memory_order_acquire) || !src || !src->Ptr || !result || include || !same(riid, kIidOperationResult) ||
            (argc && !args)) {
            g.passed.fetch_add(1);
            return inner_->Compile(src, args, argc, include, riid, result);
        }
        std::string tag;
        uint64_t live = 0;
        int def = -1;
        try {
            tag = ht_tag(static_cast<const char*>(src->Ptr), src->Size);
            def = find_define(args, argc, live);
            if (def >= 0) note_owner(live, tag == HT_DXCMEMO_TAG_GROUND ? 1u : tag == HT_DXCMEMO_TAG_ENEMY ? 2u : 4u);
        } catch (...) {
            def = -1;
        }
        if (tag.empty() || def < 0 || live > ~0ull - HT_DXCMEMO_WINDOW) {
            g.passed.fetch_add(1);
            return inner_->Compile(src, args, argc, include, riid, result);
        }
        bool handed = false;  // *result holds an object bbhost will own: never compile over it
        try {
            return memo_compile(src, args, argc, riid, result, def, live, tag, handed);
        } catch (...) {
            if (handed) return S_OK;  // (cannot happen: nothing that throws runs after the hand-out)
            g.failures.fetch_add(1);
            g.dxc_calls.fetch_add(1);
            return inner_->Compile(src, args, argc, include, riid, result);
        }
    }

private:
    ~Compiler() {
        inner_->Release();
        g_live.fetch_sub(1);
    }

    // The stored module (at the sentinel) for the live address; false when it is not safe to hand out (then the caller
    // compiles for real). Checked on every hand-out, whatever file it came from.
    bool give(std::vector<uint32_t>&& words, uint64_t live, LPVOID* result, bool& handed) {
        State& g = st();
        int constants = 0;
        if (!sentinel_module_safe(words.data(), words.size(), &constants)) return false;
        const int moved = rebase_words(words.data(), words.size(), HT_DXCMEMO_SENTINEL, live, HT_DXCMEMO_WINDOW);
        if (moved != constants) return false;
        if (live != HT_DXCMEMO_SENTINEL)
            for (const uint32_t w : words)
                if (w == kSentinelHi) return false;  // (cannot happen after a full rebase; the GPU must never see it)
        IOperationResultX* r = new Result(std::move(words));
        if (moved > 0) {
            g.rebased.fetch_add(1);
            g.constants_moved.fetch_add(moved);
        }
        *result = r;
        handed = true;
        return true;
    }

    bool give_fail(const std::vector<uint32_t>& w, LPVOID* result, bool& handed) {
        if (w.size() < kFailHead || w[3] != 0 || w[4] > (w.size() - kFailHead) * 4) return false;
        std::vector<uint32_t> text(w.begin() + kFailHead, w.end());
        IOperationResultX* r = new Result((HRESULT)w[0], std::move(text), w[4], w[1] != 0, w[2], (HRESULT)w[5], w[6] != 0);
        *result = r;
        handed = true;
        return true;
    }

    bool lookup(const Key& key, Entry& out) {
        State& g = st();
        SharedLock lk(g.lock);
        const auto it = g.map.find(key);
        if (it == g.map.end()) return false;
        out = it->second;
        return true;
    }
    // Puts an entry in the map and returns the store to append it to (nullptr: another thread had it already).
    Store* insert(const Key& key, uint32_t kind, const std::vector<uint32_t>& words, const std::string& tag) {
        State& g = st();
        ExclusiveLock lk(g.lock);
        HT_FAULT("store");  // (tests) a bad_alloc with g.lock held
        if (g.map.find(key) != g.map.end()) return nullptr;
        Entry e;
        e.kind = kind;
        e.words = words;
        g.map.emplace(key, std::move(e));
        return store_for(tag);
    }

    HRESULT exact_compile(const DxcBufferX* src, LPCWSTR* args, UINT32 argc, REFIID riid, LPVOID* result, const std::string& version,
                          const std::string& tag, bool& handed) {
        State& g = st();
        const Key k2 = make_key(version, src, args, argc, "HTDXCMEMO-EXACT-1");
        Entry e;
        if (lookup(k2, e) && e.kind == kKindExact && spirv_walkable(e.words.data(), e.words.size())) {
            IOperationResultX* r = new Result(std::move(e.words));
            *result = r;
            handed = true;
            g.exact_hits.fetch_add(1);
            return S_OK;
        }
        g.dxc_calls.fetch_add(1);
        const HRESULT hr = inner_->Compile(src, args, argc, nullptr, riid, result);
        handed = true;
        if (hr == S_OK && *result) {
            try {
                IOperationResultX* r = static_cast<IOperationResultX*>(*result);
                HRESULT status = E_FAIL;
                r->GetStatus(&status);
                IBlobX* blob = nullptr;
                if (status == S_OK && r->GetResult(&blob) == S_OK && blob) {
                    struct Rel {
                        IUnknown* p;
                        ~Rel() { p->Release(); }
                    } rel{blob};
                    const size_t bytes = blob->GetBufferSize();
                    if (bytes >= 20 && bytes % 4 == 0 && blob->GetBufferPointer()) {
                        std::vector<uint32_t> words(static_cast<const uint32_t*>(blob->GetBufferPointer()),
                                                    static_cast<const uint32_t*>(blob->GetBufferPointer()) + bytes / 4);
                        if (spirv_walkable(words.data(), words.size())) {
                            if (Store* store = insert(k2, kKindExact, words, tag)) {
                                append_record(*store, record_bytes(k2, kKindExact, words), version);
                                g.exact_stored.fetch_add(1);
                            }
                        }
                    }
                }
            } catch (...) {
                // nothing kept; bbhost has DXC's own answer
            }
        }
        return hr;
    }

    HRESULT memo_compile(const DxcBufferX* src, LPCWSTR* args, UINT32 argc, REFIID riid, LPVOID* result, int def, uint64_t live,
                         const std::string& tag, bool& handed) {
        State& g = st();
        InitOnceExecuteOnce(&slot_->once, slot_version_once, slot_, nullptr);
        const std::string& version = slot_->version;
        if (version.empty()) {
            g.passed.fetch_add(1);
            return inner_->Compile(src, args, argc, nullptr, riid, result);
        }
        ensure_loaded(version);
        const std::wstring sdef = sentinel_define();
        std::vector<LPCWSTR> sargs(args, args + argc);
        sargs[def] = sdef.c_str();
        const Key key = make_key(version, src, sargs.data(), argc);

        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        Entry hitv;
        if (lookup(key, hitv)) {
            if (hitv.kind == kKindNoMemo) {  // a text whose module uses the address in a way the rebase does not cover
                g.no_memo_hits.fetch_add(1);
                return exact_compile(src, args, argc, riid, result, version, tag, handed);
            }
            if (hitv.kind == kKindFail) {
                if (give_fail(hitv.words, result, handed)) {
                    g.fail_hits.fetch_add(1);
                    return S_OK;
                }
            } else if (hitv.kind == kKindSpirv && give(std::move(hitv.words), live, result, handed)) {
                (hitv.prebuilt ? g.hits_prebuilt : g.hits_user).fetch_add(1);
                QueryPerformanceCounter(&t1);
                const long long d = t1.QuadPart - t0.QuadPart;
                g.hit_ticks.fetch_add(d);
                long long m = g.hit_max_ticks.load();
                while (d > m && !g.hit_max_ticks.compare_exchange_weak(m, d)) {
                }
                return S_OK;
            }
            g.failures.fetch_add(1);
            g.dxc_calls.fetch_add(1);
            return inner_->Compile(src, args, argc, nullptr, riid, result);
        }

        // A miss: compile at the sentinel.
        IOperationResultX* res = nullptr;
        g.dxc_calls.fetch_add(1);
        HRESULT hr = inner_->Compile(src, sargs.data(), argc, nullptr, kIidOperationResult, (void**)&res);
        struct Rel {
            IOperationResultX*& p;
            ~Rel() {
                if (p) p->Release();
            }
        } rel{res};
        std::vector<uint32_t> words;
        bool keep = false, unsafe = false, failed = false;
        FailInfo fs;
        if (hr == S_OK && res) {
            HRESULT status = E_FAIL;
            res->GetStatus(&status);
#ifdef HT_DXCMEMO_FAULT
            if (status != S_OK && fault_take("oom_status")) status = E_OUTOFMEMORY;  // (tests) a transient failure
#endif
            IBlobX* blob = nullptr;
            if (status == S_OK && res->GetResult(&blob) == S_OK && blob) {
                struct RelB {
                    IUnknown* p;
                    ~RelB() { p->Release(); }
                } relb{blob};
                const size_t bytes = blob->GetBufferSize();
                if (bytes >= 20 && bytes % 4 == 0 && blob->GetBufferPointer()) {
                    words.assign(static_cast<const uint32_t*>(blob->GetBufferPointer()),
                                 static_cast<const uint32_t*>(blob->GetBufferPointer()) + bytes / 4);
                    int constants = 0;
                    keep = sentinel_module_safe(words.data(), words.size(), &constants);
                    unsafe = !keep && spirv_walkable(words.data(), words.size());
                }
            } else if (status != S_OK) {
                failed = true;
                read_failure(res, status, fs);
            }
        }
        if (res) {
            res->Release();
            res = nullptr;
        }
        if (keep || unsafe) {
            if (Store* store = insert(key, keep ? kKindSpirv : kKindNoMemo, keep ? words : std::vector<uint32_t>{}, tag))
                append_record(*store, record_bytes(key, keep ? kKindSpirv : kKindNoMemo, keep ? words : std::vector<uint32_t>{}), version);
        }
        if (keep && give(std::move(words), live, result, handed)) {
            g.compiled.fetch_add(1);
            return S_OK;
        }
        if (unsafe) {  // the module uses the address in another form: DXC for the live arguments, kept exactly
            g.unsafe.fetch_add(1);
            return exact_compile(src, args, argc, riid, result, version, tag, handed);
        }
        g.failures.fetch_add(1);
        g.dxc_calls.fetch_add(1);
        const HRESULT hr2 = inner_->Compile(src, args, argc, nullptr, riid, result);
        handed = true;
        if (failed && hr2 == S_OK && *result) {
            try {
                FailInfo fo;
                IOperationResultX* r = static_cast<IOperationResultX*>(*result);
                HRESULT st2 = S_OK;
                r->GetStatus(&st2);
                read_failure(r, st2, fo);
                if (failure_is_stable(fs) && same_failure(fs, fo)) {
                    const std::vector<uint32_t> w = fail_words(fs);
                    if (Store* store = insert(key, kKindFail, w, tag)) {
                        append_record(*store, record_bytes(key, kKindFail, w), version);
                        g.fail_stored.fetch_add(1);
                    }
                } else {
                    g.fail_not_stored.fetch_add(1);
                }
            } catch (...) {
                g.fail_not_stored.fetch_add(1);
            }
        } else if (failed) {
            g.fail_not_stored.fetch_add(1);
        }
        return hr2;
    }

    std::atomic<long> refs_{1};
    ICompiler3X* inner_;
    Slot* slot_;
};

HRESULT wrapped_create(int k, REFCLSID clsid, REFIID iid, LPVOID* out) {
    State& g = st();
    Slot& s = g.slots[k];
    const CreateFn real = s.real;
    if (!real) return E_FAIL;
    if (!g.enabled.load(std::memory_order_acquire) || !same(clsid, kClsidCompiler) || !same(iid, kIidCompiler3) || !out)
        return real(clsid, iid, out);
    ICompiler3X* inner = nullptr;
    const HRESULT hr = real(clsid, iid, (void**)&inner);
    if (hr != S_OK || !inner) {
        *out = inner;
        return hr;
    }
    Compiler* w = nullptr;
    try {
        w = new Compiler(inner, &s);
    } catch (...) {
        *out = inner;  // no memory for the wrapper: the real compiler
        return hr;
    }
    *out = static_cast<ICompiler3X*>(w);
    return S_OK;
}

template <int K>
HRESULT STDMETHODCALLTYPE create_thunk(REFCLSID clsid, REFIID iid, LPVOID* out) {
    return wrapped_create(K, clsid, iid, out);
}
const CreateFn kThunks[kSlots] = {create_thunk<0>, create_thunk<1>, create_thunk<2>, create_thunk<3>,
                                  create_thunk<4>, create_thunk<5>, create_thunk<6>, create_thunk<7>};

// ---------------------------------------------------------------- the GetProcAddress hook
FARPROC WINAPI hook_get_proc(HMODULE h, LPCSTR name) {
    State& g = st();
    const FARPROC r = g.prev_gpa(h, name);
    if (!r || !name || IS_INTRESOURCE(name) || std::strcmp(name, "DxcCreateInstance") != 0 || !g.enabled.load(std::memory_order_acquire))
        return r;
    ExclusiveLock lk(g.lock);  // (nothing below allocates)
    int k = -1;
    for (int i = 0; i < kSlots; ++i)
        if (g.slots[i].mod == h) {
            k = i;
            break;
        }
    if (k < 0)
        for (int i = 0; i < kSlots; ++i)
            if (!g.slots[i].mod) {
                k = i;
                break;
            }
    if (k >= 0) {
        Slot& s = g.slots[k];
        if (s.mod != h || s.real != reinterpret_cast<CreateFn>(r)) {
            s.mod = h;
            s.real = reinterpret_cast<CreateFn>(r);
            InitOnceInitialize(&s.once);
            s.version.clear();
        }
    }
    return k >= 0 ? reinterpret_cast<FARPROC>(kThunks[k]) : r;
}

bool dll_is(const char* dll, const char* want) { return _stricmp(dll, want) == 0; }

// The exe's import slots for GetProcAddress (KERNEL32 or the api-ms libraryloader set), by name when the import has its
// name table, else by value.
std::vector<void**> gpa_slots(HMODULE exe) {
    std::vector<void**> out;
    auto* base = reinterpret_cast<uint8_t*>(exe);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return out;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return out;
    const IMAGE_DATA_DIRECTORY& d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!d.VirtualAddress) return out;
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll"), kb = GetModuleHandleW(L"kernelbase.dll");
    const void* known[2] = {k32 ? (void*)GetProcAddress(k32, "GetProcAddress") : nullptr, kb ? (void*)GetProcAddress(kb, "GetProcAddress") : nullptr};
    for (auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + d.VirtualAddress); imp->Name; ++imp) {
        const char* dll = reinterpret_cast<const char*>(base + imp->Name);
        if (!dll_is(dll, "kernel32.dll") && _strnicmp(dll, "api-ms-win-core-libraryloader-", 30) != 0) continue;
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        auto* names = imp->OriginalFirstThunk ? reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->OriginalFirstThunk) : nullptr;
        for (size_t i = 0; iat[i].u1.Function; ++i) {
            bool match = false;
            if (names && names[i].u1.AddressOfData && !IMAGE_SNAP_BY_ORDINAL(names[i].u1.Ordinal)) {
                auto* by = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData);
                match = std::strcmp(reinterpret_cast<const char*>(by->Name), "GetProcAddress") == 0;
            } else if (!names) {
                const void* v = reinterpret_cast<void*>(iat[i].u1.Function);
                match = v && (v == known[0] || v == known[1]);
            }
            if (match) out.push_back(reinterpret_cast<void**>(&iat[i].u1.Function));
        }
    }
    return out;
}

bool write_slot(void** slot, void* value, void** old_value) {
    DWORD prot = 0, tmp = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &prot)) return false;
    void* old = InterlockedExchangePointer(slot, value);
    VirtualProtect(slot, sizeof(void*), prot, &tmp);
    FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void*));
    if (old_value) *old_value = old;
    return true;
}

std::wstring trim_dir(const wchar_t* d) {
    std::wstring s = d ? d : L"";
    while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    return s;
}

int register_store(const wchar_t* plugin_dir, const char* tag) {
    State& g = st();
    if (!plugin_dir || !*plugin_dir) return 4;
    Store* s = new Store;
    s->dir = trim_dir(plugin_dir);
    s->user_path = s->dir + L"\\" + HT_DXCMEMO_USER_FILE;
    s->prebuilt_path.clear();
    s->tag = tag ? tag : "";
    for (size_t i = 3; i <= s->dir.size(); ++i)
        if (i == s->dir.size() || s->dir[i] == L'\\' || s->dir[i] == L'/') CreateDirectoryW(s->dir.substr(0, i).c_str(), nullptr);
    ExclusiveLock lk(g.lock);
    for (Store* o : g.stores)
        if (_wcsicmp(o->dir.c_str(), s->dir.c_str()) == 0) {  // the same folder twice: one store
            delete s;
            return 0;
        }
    try {
        g.stores.push_back(s);
    } catch (...) {
        delete s;
        return 4;
    }
    return 0;
}

}  // namespace

// ---------------------------------------------------------------- exports for the other HT DLL (the hook's owner serves both)
extern "C" __declspec(dllexport) int ht_dxcmemo_attach_v1(const wchar_t* plugin_dir, int enabled, const char* text_tag) {
    if (!enabled || !st().installed) return 1;
    try {
        return register_store(plugin_dir, text_tag);
    } catch (...) {
        return 4;
    }
}
extern "C" __declspec(dllexport) size_t ht_dxcmemo_status_v1(char* buf, size_t n) { return ht_dxcmemo_status(buf, n); }

// ---------------------------------------------------------------- API
namespace {
int install_ex_impl(const wchar_t* plugin_dir, int enabled, const char* text_tag);
}
extern "C" int ht_dxcmemo_install_ex(const wchar_t* plugin_dir, int enabled, const char* text_tag) {
    try {
        return install_ex_impl(plugin_dir, enabled, text_tag);
    } catch (...) {
        st().off_why = "off: no memory at the start";
        return 4;
    }
}
namespace {
int install_ex_impl(const wchar_t* plugin_dir, int enabled, const char* text_tag) {
    State& g = st();
    if (g.mode) return 0;  // once
    if (!enabled) {
        g.off_why = "off (switched off by the plugin)";
        return 1;
    }
    if (ht_host_is_oc1()) {
        char v[128];
        ht_host_version(v, sizeof v);
        g.off_why = std::string("stood down: the host ") + v + " keeps its own module cache (OC1)";
        return 2;
    }
    HMODULE exe = GetModuleHandleW(nullptr);
    const std::vector<void**> slots = gpa_slots(exe);
    if (slots.empty()) {
        g.off_why = "off: the exe has no GetProcAddress import to patch";
        return 3;
    }
    // Another HT DLL's hook already there? Register with it.
    void* cur = *slots[0];
    HMODULE owner = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)cur, &owner) && owner) {
        using AttachFn = int (*)(const wchar_t*, int, const char*);
        using StatusFn = size_t (*)(char*, size_t);
        auto attach = reinterpret_cast<AttachFn>(GetProcAddress(owner, "ht_dxcmemo_attach_v1"));
        auto status = reinterpret_cast<StatusFn>(GetProcAddress(owner, "ht_dxcmemo_status_v1"));
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ht_dxcmemo_install_ex, &self);
        if (attach && owner != self) {
            const int r = attach(plugin_dir, enabled, text_tag);
            if (r == 0) {
                wchar_t name[MAX_PATH];
                const DWORD l = GetModuleFileNameW(owner, name, MAX_PATH);
                g.owner_name = l ? name : L"?";
                g.owner_status = status;
                g.mode = 2;
                return 0;
            }
        }
    }
    if (register_store(plugin_dir, text_tag) != 0) {
        g.off_why = "off: no plugin folder";
        return 4;
    }
    g.prev_gpa = reinterpret_cast<GetProcFn>(cur);
    g.enabled.store(true, std::memory_order_release);
    g.installed = true;
    // Pin this DLL: the IAT and the COM objects handed out point into it for the rest of the process.
    HMODULE pin = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&ht_dxcmemo_install_ex, &pin);
    for (void** s : slots) {
        void* old = nullptr;
        if (write_slot(s, reinterpret_cast<void*>(&hook_get_proc), &old)) g.patched.emplace_back(s, old);
    }
    if (g.patched.empty()) {
        g.enabled.store(false);
        g.installed = false;
        g.off_why = "off: VirtualProtect refused the import table";
        return 4;
    }
    g.mode = 1;
    return 0;
}
}  // namespace

extern "C" int ht_dxcmemo_install(const wchar_t* plugin_dir, int enabled) { return ht_dxcmemo_install_ex(plugin_dir, enabled, nullptr); }

extern "C" void ht_dxcmemo_uninstall(void) {
    State& g = st();
    if (g.mode != 1) {
        g.mode = g.mode == 2 ? 2 : 0;  // attached: the owner keeps serving (its folder stays registered)
        return;
    }
    g.enabled.store(false, std::memory_order_release);
    for (auto& [slot, old] : g.patched)
        if (*slot == reinterpret_cast<void*>(&hook_get_proc)) write_slot(slot, old, nullptr);  // only when still ours
    g.off_why = "off (uninstalled)";
}

namespace {
size_t status_impl(char* buf, size_t n);
}
extern "C" size_t ht_dxcmemo_status(char* buf, size_t n) {
    if (!buf || !n) return 0;
    try {
        return status_impl(buf, n);
    } catch (...) {
        const char m[] = "ht_dxcmemo: status not available (no memory)";
        const size_t l = std::min(sizeof m - 1, n - 1);
        std::memcpy(buf, m, l);
        buf[l] = 0;
        return l;
    }
}
namespace {
size_t status_impl(char* buf, size_t n) {
    State& g = st();
    std::string s;
    if (g.mode == 2) {
        s = "ht_dxcmemo: served by " + narrow(g.owner_name) + ": ";
        char inner[1024] = {0};
        if (g.owner_status) g.owner_status(inner, sizeof inner);
        s += inner;
    } else if (g.mode == 0 || !g.installed) {
        s = "ht_dxcmemo: " + (g.off_why.empty() ? std::string("not installed") : g.off_why);
    } else {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        const long hits = g.hits_user + g.hits_prebuilt;
        const double avg = hits ? 1000.0 * (double)g.hit_ticks.load() / (double)f.QuadPart / hits : 0.0;
        const double mx = 1000.0 * (double)g.hit_max_ticks.load() / (double)f.QuadPart;
        char b[1400];
        std::string ver, pre;
        long ur = 0, pr = 0, bad = 0, ign = 0, overs = 0;
        uint64_t torn = 0, bytes = 0;
        size_t folders = 0;
        {
        SharedLock lk(g.lock);
        for (Store* x : g.stores) {
            if (pre.empty() && x->loaded) pre = x->prebuilt_name + " " + x->prebuilt_state;
            ur += x->user_records;
            pr += x->prebuilt_records;
            bad += x->corrupt;
            ign += x->prebuilt_ignored;
            overs += x->start_overs;
            torn += x->torn_bytes;
            bytes += x->size;
            if (ver.empty()) ver = x->loaded_version;
        }
        folders = g.stores.size();
        }
        std::snprintf(b, sizeof b,
                      "ht_dxcmemo: %s (DXC %s, %zu folders); hits user %ld / hits prebuilt %ld / compiled %ld / passed through %ld / "
                      "rebased %ld / failures %ld; known failures stored %ld served %ld not kept %ld; exact stored %ld served %ld; "
                      "DXC calls for HT texts %ld; stored %ld, unsafe %ld, kept-out %ld, io errors %ld, %ld constants moved; "
                      "loaded %ld user + %ld prebuilt records, %ld corrupt skipped, %llu torn bytes cut, %ld start-overs, "
                      "%ld prebuilt files of another DXC; memo %.1f MiB; hit avg %.3f ms max %.3f ms; prebuilt %s",
                      g.enabled.load() ? "on" : "off", ver.empty() ? "not used yet" : ver.c_str(), folders, g.hits_user.load(),
                      g.hits_prebuilt.load(), g.compiled.load(), g.passed.load(), g.rebased.load(), g.failures.load(), g.fail_stored.load(),
                      g.fail_hits.load(), g.fail_not_stored.load(), g.exact_stored.load(), g.exact_hits.load(), g.dxc_calls.load(),
                      g.stored.load(), g.unsafe.load(), g.no_memo_hits.load(), g.io_errors.load(), g.constants_moved.load(), ur, pr, bad,
                      (unsigned long long)torn, overs, ign, (double)bytes / 1048576.0, avg, mx, pre.empty() ? "not looked for yet" : pre.c_str());
        s = b;
    }
    const size_t l = std::min(s.size(), n - 1);
    std::memcpy(buf, s.data(), l);
    buf[l] = 0;
    return l;
}
}  // namespace

extern "C" int ht_dxcmemo_rebase(uint32_t* words, size_t count, uint64_t from, uint64_t to) {
    return rebase_words(words, count, from, to, HT_DXCMEMO_WINDOW);
}
extern "C" int ht_dxcmemo_check_sentinel_module(const uint32_t* words, size_t count, int* constants) {
    return sentinel_module_safe(words, count, constants) ? 1 : 0;
}
namespace {
// [A-Za-z0-9.+-] kept, any other run of characters one '-', no '-' at either end, at most `cap` characters.
std::string name_token(const char* s, size_t cap) {
    std::string t;
    bool dash = false;
    for (; s && *s && t.size() < cap; ++s) {
        const char c = *s;
        const bool keep = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-';
        if (keep) {
            if (dash && !t.empty()) t += '-';
            dash = false;
            t += c;
        } else {
            dash = true;
        }
    }
    while (!t.empty() && t.back() == '-') t.pop_back();
    while (!t.empty() && t.front() == '-') t.erase(t.begin());
    return t;
}
}  // namespace

extern "C" size_t ht_dxcmemo_prebuilt_name(char* buf, size_t n, const char* bbhost_version, const char* dxc_version) {
    if (!buf || !n) return 0;
    std::string host = name_token(bbhost_version, 64);
    if (host.empty()) host = "unknown";
    unsigned major = 0, minor = 0, flags = 0, commits = 0;
    char hash[65] = {0};
    std::string dxc;
    if (dxc_version && sscanf_s(dxc_version, "%u.%u flags %u (%u %64[0-9A-Za-z])", &major, &minor, &flags, &commits, hash,
                                (unsigned)sizeof hash) == 5) {
        char b[128];
        std::snprintf(b, sizeof b, "%u.%u.%u.%s", major, minor, commits, hash);
        dxc = b;
        if (flags) dxc += "-f" + std::to_string(flags);
    } else {
        dxc = name_token(dxc_version, 64);
    }
    if (dxc.empty()) dxc = "unknown";
    const std::string s = std::string(HT_DXCMEMO_PREBUILT_PREFIX) + host + "_" + dxc + HT_DXCMEMO_PREBUILT_SUFFIX;
    const size_t l = std::min(s.size(), n - 1);
    std::memcpy(buf, s.data(), l);
    buf[l] = 0;
    return l;
}

extern "C" void ht_dxcmemo_counts(long out[HT_DXCMEMO_NCOUNTS]) {
    if (!out) return;
    State& g = st();
    out[0] = g.hits_user.load();
    out[1] = g.hits_prebuilt.load();
    out[2] = g.compiled.load();
    out[3] = g.passed.load();
    out[4] = g.failures.load();
    out[5] = g.stored.load();
    out[6] = g.fail_stored.load();
    out[7] = g.fail_hits.load();
    out[8] = g.fail_not_stored.load();
    out[9] = g.exact_stored.load();
    out[10] = g.exact_hits.load();
    out[11] = g.dxc_calls.load();
}

extern "C" unsigned ht_dxcmemo_owner_mask(unsigned long long addr) {
    State& g = st();
    SharedLock lk(g.owners_lock);
    const auto it = g.owners.find(addr);
    return it == g.owners.end() ? 0u : it->second;
}
extern "C" unsigned ht_dxcmemo_owners_seen(void) { return st().owners_seen.load(); }
extern "C" int ht_dxcmemo_installed(void) { return st().mode == 1 && st().enabled.load() ? 1 : 0; }
extern "C" int ht_dxcmemo_dxc_seen(void) {
    State& g = st();
    SharedLock lk(g.lock);
    for (const Slot& s : g.slots)
        if (s.mod) return 1;
    return 0;
}

extern "C" long ht_dxcmemo_live_objects(void) { return g_live.load(); }
extern "C" void ht_dxcmemo_test_set_cap(uint64_t bytes) { st().cap = bytes ? bytes : HT_DXCMEMO_CAP_BYTES; }
