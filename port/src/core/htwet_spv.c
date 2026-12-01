/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_spv.c - see htwet_spv.h */
#include <string.h>
#include "htwet_spv.h"

#define SPV_MAGIC 0x07230203u
#define OP_SourceContinued 2u
#define OP_Source 3u
#define OP_SourceExtension 4u
#define OP_String 7u
#define OP_Extension 10u
#define OP_ExtInstImport 11u
#define OP_MemoryModel 14u
#define OP_EntryPoint 15u
#define OP_ExecutionMode 16u
#define OP_Capability 17u
#define OP_Variable 59u
#define OP_Decorate 71u
#define OP_ExecutionModeId 331u
#define DEC_Location 30u
#define SC_Input 1u
#define SC_Output 3u
#define PREAMBLE_STEPS 4096

/* Literal string in words [w, end). Copies at most cap-1 bytes into dst (if given).
 * Returns the string length, or -1 if there is no NUL inside the instruction. */
static int lit_string(const uint32_t* code, uint32_t w, uint32_t end, char* dst, size_t cap)
{
    const unsigned char* p = (const unsigned char*)(code + w);
    size_t maxb, i;
    if (end <= w) return -1;
    maxb = (size_t)(end - w) * 4u;
    for (i = 0; i < maxb; i++)
        if (p[i] == 0) break;
    if (i == maxb) return -1;
    if (dst && cap) {
        size_t c = i < cap - 1 ? i : cap - 1;
        memcpy(dst, p, c);
        dst[c] = 0;
    }
    return (int)i;
}

static int parse_hex_marker(const char* s, int n, uint64_t* out)
{
    uint64_t v = 0;
    int i;
    if (n < 3 || n > 18 || s[0] != '0' || s[1] != 'x') return 0;
    for (i = 2; i < n; i++) {
        unsigned c = (unsigned char)s[i], d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return 0;
        v = (v << 4) | d;
    }
    *out = v;
    return 1;
}

static int header_ok(const uint32_t* code, size_t size_bytes)
{
    if (!code || size_bytes < 20 || (size_bytes & 3u) || size_bytes > SPV_MAX_BYTES) return 0;
    return code[0] == SPV_MAGIC;
}

int spv_marker(const uint32_t* code, size_t size_bytes, SpvMarker* out)
{
    uint32_t n, i;
    int exec = -1, steps = 0;
    if (!out) return SPV_BAD;
    out->hash = 0;
    out->exec_model = -1;
    out->words = 0;
    out->marker_at = 0;
    if (!header_ok(code, size_bytes)) return SPV_BAD;
    n = (uint32_t)(size_bytes / 4u);
    out->words = n;
    i = 5;
    while (i < n && steps < PREAMBLE_STEPS) {
        uint32_t w = code[i], wc = w >> 16, op = w & 0xffffu;
        if (wc == 0 || wc > n - i) return SPV_BAD;
        switch (op) {
        case OP_Capability:
        case OP_Extension:
        case OP_ExtInstImport:
        case OP_MemoryModel:
        case OP_ExecutionMode:
        case OP_ExecutionModeId:
        case OP_Source:
        case OP_SourceExtension:
        case OP_SourceContinued:
            break;
        case OP_EntryPoint:
            if (wc >= 2 && exec < 0) exec = code[i + 1] <= 1000u ? (int)code[i + 1] : -2;
            break;
        case OP_String: {
            char s[24];
            uint64_t h = 0;
            int len;
            if (wc < 3) return SPV_BAD;
            len = lit_string(code, i + 2, i + wc, s, sizeof s);
            if (len < 0) return SPV_BAD;
            if (len >= (int)sizeof s) return SPV_NO_MARKER;
            if (!parse_hex_marker(s, len, &h)) return SPV_NO_MARKER;
            out->hash = h;
            out->exec_model = exec;
            out->marker_at = i;
            return SPV_MARKER;
        }
        default:
            return SPV_NO_MARKER; /* any other instruction before an OpString: not a shadPS4 game shader */
        }
        i += wc;
        steps++;
    }
    return SPV_NO_MARKER;
}

typedef struct Pair { uint32_t id, v; } Pair;

void spv_shape(const uint32_t* code, size_t size_bytes, SpvShape* o)
{
    Pair loc[256], var[256];
    int nloc = 0, nvar = 0, a, b;
    uint32_t n, i;
    if (!o) return;
    memset(o, 0, sizeof *o);
    if (!header_ok(code, size_bytes)) return;
    n = (uint32_t)(size_bytes / 4u);
    i = 5;
    while (i < n) {
        uint32_t w = code[i], wc = w >> 16, op = w & 0xffffu;
        if (wc == 0 || wc > n - i) break;
        o->insts++;
        switch (op) {
        case OP_Extension:
            if (wc >= 2 && o->n_ext < SPV_SHAPE_EXT) {
                char tmp[64];
                int dup = 0, k;
                if (lit_string(code, i + 1, i + wc, tmp, sizeof tmp) >= 0) {
                    for (k = 0; k < o->n_ext; k++)
                        if (!strcmp(o->ext[k], tmp)) dup = 1;
                    if (!dup) memcpy(o->ext[o->n_ext++], tmp, sizeof tmp);
                }
            }
            break;
        case OP_ExtInstImport:
            if (wc >= 3 && o->n_imp < SPV_SHAPE_IMP && lit_string(code, i + 2, i + wc, o->imp[o->n_imp], sizeof o->imp[0]) >= 0)
                o->n_imp++;
            break;
        case OP_Decorate:
            if (wc >= 4 && code[i + 2] == DEC_Location && nloc < 256) {
                loc[nloc].id = code[i + 1];
                loc[nloc].v = code[i + 3];
                nloc++;
            }
            break;
        case OP_Variable:
            if (wc >= 4 && (code[i + 3] == SC_Input || code[i + 3] == SC_Output) && nvar < 256) {
                var[nvar].id = code[i + 2];
                var[nvar].v = code[i + 3];
                nvar++;
            }
            break;
        default:
            break;
        }
        i += wc;
    }
    o->complete = (i == n);
    for (a = 0; a < nvar; a++) {
        if (var[a].v == SC_Output) o->outputs++;
        else o->inputs++;
        for (b = 0; b < nloc; b++) {
            if (loc[b].id != var[a].id || loc[b].v >= 32) continue;
            if (var[a].v == SC_Output) o->out_loc_mask |= 1u << loc[b].v;
            else o->in_loc_mask |= 1u << loc[b].v;
        }
    }
}

uint64_t spv_fnv1a64(const uint32_t* code, size_t words)
{
    uint64_t h = 1469598103934665603ull;
    size_t i;
    if (!code) return 0;
    for (i = 0; i < words; i++) {
        h ^= code[i];
        h *= 1099511628211ull;
    }
    return h;
}

const char* spv_stage_name(int m)
{
    switch (m) {
    case 0: return "vs";
    case 1: return "tcs";
    case 2: return "tes";
    case 3: return "gs";
    case 4: return "fs";
    case 5: return "cs";
    default: return "?";
    }
}
