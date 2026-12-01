/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_ini.h - tiny INI reader shared by the VERSION.dll proxy (no CRT) and the layer.
 * Kernel32 only. Format: "key = value" lines, ';' or '#' comments, [sections] ignored, integer or text values
 * (w003: htwet.ini; text values may be quoted, a trailing "; comment" is cut).
 * Keys are matched case-insensitively; the first occurrence wins. */
#pragma once
#include <windows.h>

#define HTWET_INI_NAME L"htwet.ini"
#define HTWET_INI_MAX 8192

static __inline int htwet_ini_lc(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static __inline int htwet_ini_ws(int c) { return c == ' ' || c == '\t'; }

/* Returns the integer value of key in buf[0..len), or def when the key is absent or has no digits. */
static __inline int htwet_ini_get_int(const char* buf, int len, const char* key, int def)
{
    int i = 0;
    if (!buf || len <= 0 || !key) return def;
    if (len >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) i = 3;
    while (i < len) {
        int le = i, p = i;
        while (le < len && buf[le] != '\n' && buf[le] != '\r') le++;
        while (p < le && htwet_ini_ws(buf[p])) p++;
        if (p < le && buf[p] != ';' && buf[p] != '#' && buf[p] != '[') {
            int k = 0, q = p;
            while (key[k] && q < le && htwet_ini_lc((unsigned char)buf[q]) == htwet_ini_lc((unsigned char)key[k])) { k++; q++; }
            if (!key[k]) {
                while (q < le && htwet_ini_ws(buf[q])) q++;
                if (q < le && buf[q] == '=') {
                    int neg = 0, digits = 0, v = 0;
                    q++;
                    while (q < le && htwet_ini_ws(buf[q])) q++;
                    if (q < le && buf[q] == '-') { neg = 1; q++; }
                    while (q < le && buf[q] >= '0' && buf[q] <= '9' && digits < 9) { v = v * 10 + (buf[q] - '0'); q++; digits++; }
                    if (digits) return neg ? -v : v;
                    return def;
                }
            }
        }
        i = le;
        while (i < len && (buf[i] == '\n' || buf[i] == '\r')) i++;
    }
    return def;
}

/* Copies the text value of key (blanks and one pair of quotes stripped, a " ;" or " #" comment cut) into out.
 * Returns 1 when the key is present with a value, else 0 (out = ""). */
static __inline int htwet_ini_get_str(const char* buf, int len, const char* key, char* out, int cap)
{
    int i = 0;
    if (out && cap > 0) out[0] = 0;
    if (!buf || len <= 0 || !key || !out || cap < 2) return 0;
    if (len >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) i = 3;
    while (i < len) {
        int le = i, p = i;
        while (le < len && buf[le] != 10 && buf[le] != 13) le++;
        while (p < le && htwet_ini_ws(buf[p])) p++;
        if (p < le && buf[p] != ';' && buf[p] != '#' && buf[p] != '[') {
            int k = 0, q = p;
            while (key[k] && q < le && htwet_ini_lc((unsigned char)buf[q]) == htwet_ini_lc((unsigned char)key[k])) { k++; q++; }
            if (!key[k]) {
                while (q < le && htwet_ini_ws(buf[q])) q++;
                if (q < le && buf[q] == '=') {
                    int a, b, n = 0, quoted = 0;
                    q++;
                    while (q < le && htwet_ini_ws(buf[q])) q++;
                    a = q;
                    if (a < le && buf[a] == '"') { quoted = 1; a++; }
                    b = a;
                    if (quoted) { while (b < le && buf[b] != '"') b++; }
                    else {
                        while (b < le && !((buf[b] == ';' || buf[b] == '#') && b > a && htwet_ini_ws(buf[b - 1]))) b++;
                        while (b > a && htwet_ini_ws(buf[b - 1])) b--;
                    }
                    for (; a < b && n < cap - 1; a++) out[n++] = buf[a];
                    out[n] = 0;
                    return n > 0;
                }
            }
        }
        i = le;
        while (i < len && (buf[i] == 10 || buf[i] == 13)) i++;
    }
    return 0;
}

/* Reads up to cap-1 bytes of path into buf (NUL-terminated). Returns the byte count, or -1 if it cannot be opened. */
static __inline int htwet_ini_load(const wchar_t* path, char* buf, int cap)
{
    HANDLE h;
    DWORD got = 0;
    if (!path || !buf || cap < 2) return -1;
    buf[0] = 0;
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;
    if (!ReadFile(h, buf, (DWORD)(cap - 1), &got, NULL)) got = 0;
    CloseHandle(h);
    buf[got] = 0;
    return (int)got;
}
