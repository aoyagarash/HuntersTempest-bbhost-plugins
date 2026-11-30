/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Coverage debug view text built on the generic G-buffer debug patch.
 */
#include "ht_gw_cover.h"

#include "ht_gw_patch2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kCoverFn[] =
    "// Coverage view (flags bit9 together with bit0; debug, off by default): a faint colour per shader\n"
    "// family on mrt2.rgb OUTSIDE the red (and, with bit4, blue) boxes, so surfaces drawn by a shader\n"
    "// this plugin does not patch stay untinted. 0 Bump cyan, 1 Mul green, 2 MulMask magenta,\n"
    "// 3 DirtMask orange, 4 Emi white, 5 Snow / DeepSnow violet, 6 Snow_Gbuf2 pink, 7 Burn olive, 8 Pom sky blue.\n"
    "void ht_gw_cover(uint fam) {\n"
    "    uint4 hdr = bb_data_uint4(16u);\n"
    "    uint flags = hdr.y;\n"
    "    if ((flags & 513u) != 513u || ht_gw_valid == 0.0f) return;\n"
    "    if ((flags & 2u) != 0u && ((flags & 32u) == 0u || ht_gw_up > 0.7f)) {\n"
    "        uint n = min(hdr.x, HT_GW_MAX_BOXES);\n"
    "        bool add = false;\n"
    "        bool sub = false;\n"
    "        [loop] for (uint i = 0u; i < n; ++i) {\n"
    "            float4 a = bb_data_float4(32u + 32u * i);\n"
    "            float4 b = bb_data_float4(48u + 32u * i);\n"
    "            if (ht_gw_in_box(ht_gw_world, a, b)) {\n"
    "                if (b.x < 0.0f) sub = true; else add = true;\n"
    "            }\n"
    "        }\n"
    "        if ((add && !sub) || (sub && (flags & 16u) != 0u)) return;\n"
    "    }\n"
    "    float3 c = float3(0.0f, 1.0f, 1.0f);\n"
    "    if (fam == 1u) c = float3(0.0f, 1.0f, 0.0f);\n"
    "    else if (fam == 2u) c = float3(1.0f, 0.0f, 1.0f);\n"
    "    else if (fam == 3u) c = float3(1.0f, 0.5f, 0.0f);\n"
    "    else if (fam == 4u) c = float3(1.0f, 1.0f, 1.0f);\n"
    "    else if (fam == 5u) c = float3(0.55f, 0.0f, 1.0f);\n"
    "    else if (fam == 6u) c = float3(1.0f, 0.45f, 0.75f);\n"
    "    else if (fam == 7u) c = float3(0.6f, 0.6f, 0.0f);\n"
    "    else if (fam == 8u) c = float3(0.0f, 0.55f, 1.0f);\n"
    "    mrt2.rgb = lerp(mrt2.rgb, c, 0.3f);\n"
    "}\n";
static const char kEndAnchor[] = "#undef HT_GW_POS\n#undef HT_GW_CB\n// ---- end of patch HTGW-DBG-2 ----\n";
static const char kPostAnchor[] = "\n    ht_gw_post();\n";

static int count_of(const char* s, size_t n, const char* pat, size_t* first) {
    const size_t m = strlen(pat);
    int c = 0;
    size_t i;
    if (!m || m > n) return 0;
    for (i = 0; i + m <= n; ++i) {
        if (s[i] == pat[0] && memcmp(s + i, pat, m) == 0) {
            if (!c && first) *first = i;
            ++c;
        }
    }
    return c;
}

char* ht_gw_patch_cover(const char* src, size_t n, const char* attr, const char* cb, const char* header, int family,
                        char* why, size_t why_n) {
    char call[48];
    char* base;
    char* out;
    size_t bn, a = 0, p = 0, pe, fl, cl;
    base = ht_gw_patch2(src, n, attr, cb, header, why, why_n);
    if (!base || family < 0) return base;
    if (family > 255) {
        free(base);
        if (why && why_n) snprintf(why, why_n, "family %d out of range", family);
        return NULL;
    }
    bn = strlen(base);
    if (count_of(base, bn, kEndAnchor, &a) != 1 || count_of(base, bn, kPostAnchor, &p) != 1 || !(a < p) ||
        count_of(base, bn, "ht_gw_cover", NULL) != 0) {
        free(base);
        if (why && why_n) snprintf(why, why_n, "cover: anchors in the HTGW-DBG-2 text not as expected");
        return NULL;
    }
    snprintf(call, sizeof call, "    ht_gw_cover(%du);\n", family);
    fl = sizeof(kCoverFn) - 1;
    cl = strlen(call);
    pe = p + sizeof(kPostAnchor) - 1;
    out = (char*)malloc(bn + fl + cl + 1);
    if (!out) {
        free(base);
        if (why && why_n) snprintf(why, why_n, "out of memory");
        return NULL;
    }
    memcpy(out, base, a);
    memcpy(out + a, kCoverFn, fl);
    memcpy(out + a + fl, base + a, pe - a);
    memcpy(out + fl + pe, call, cl);
    memcpy(out + fl + pe + cl, base + pe, bn - pe);
    out[bn + fl + cl] = 0;
    free(base);
    if (count_of(out, bn + fl + cl, "\n    ht_gw_pre();\n    lifted_main();\n    ht_gw_post();\n    ht_gw_cover(", NULL) != 1) {
        free(out);
        if (why && why_n) snprintf(why, why_n, "cover: self-check failed");
        return NULL;
    }
    return out;
}
