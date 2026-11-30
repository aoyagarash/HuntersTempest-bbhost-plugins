/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Leaf shader patch: the wet look for the grass and flower family.
 */
#include "ht_gw_leaf.h"

#include "ht_gw_patch2.h"
#include "ht_gw_receiver.h"
#include "ht_gw_wet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kLeafFn[] =
#include "ht_gw_leaf_fn.inc"
    ;
static const char kEnd[] = "#undef HT_GW_POS\n#undef HT_GW_CB\n// ---- end of patch HTGW-DBG-2 ----\n";
static const char kPreLine[] = "\n    ht_gw_pre();\n";
static const char kPostLine[] = "\n    ht_gw_post();\n";
static const char kOff[] =
    "    if ((bb_data_uint4(16u).y & 8192u) != 0u) ht_gw_valid = 0.0f;  // 1.1.0-L1 Leaves Off: the game's own output\n";
static const char kCallLeaf[] = "    ht_gw_leaf();\n";
static const char kShA[] = "static float ht_gw_o30;";
static const char kShB[] = "void ht_gw_wet() {";

const char* ht_gw_leaf_fn_text(void) { return kLeafFn; }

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

#define LFAIL(...)                                           \
    do {                                                     \
        if (why && why_n) snprintf(why, why_n, __VA_ARGS__); \
        free(base);                                          \
        return NULL;                                         \
    } while (0)

char* ht_gw_patch_leaf(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why, size_t why_n) {
    static const int kMrt[5] = {0, 1, 2, 3, 5};
    const char* wf = ht_gw_wet_fn_text();
    const char* sa = strstr(wf, kShA);
    const char* sb = sa ? strstr(sa, kShB) : NULL;
    const char* rh = ht_receiver_hlsl();
    char* base;
    char* out;
    char pat[64];
    size_t bn, aPre = 0, aPost = 0, aEnd = 0, blk = 0, shl, rl, fl, ol, cl, total, w;
    int j;
    if (why && why_n) why[0] = 0;
    base = ht_gw_patch2_leaf_fi(src, n, attr, cb, header, why, why_n);
    if (!base) return NULL;
    if (!sa || !sb || strstr(sa + 1, kShA)) LFAIL("L2: the shelter functions not found once in the floors' text");
    bn = strlen(base);
    if (count_of(base, bn, "ht_gw_leaf", NULL) || count_of(base, bn, "ht_gw_shelter", NULL) || count_of(base, bn, "ht_gw_o30", NULL) ||
        count_of(base, bn, "ht_gw_split", NULL) || count_of(base, bn, "ht_receiver_dry", NULL))
        LFAIL("L0: the text already holds " HT_GW_LEAF_ID " names");
    if (count_of(base, bn, kPreLine, &aPre) != 1) LFAIL("L1: main's ht_gw_pre line not found once");
    if (count_of(base, bn, kEnd, &aEnd) != 1) LFAIL("L2: end of the HTGW-DBG-2 block not found once");
    if (count_of(base, bn, kPostLine, &aPost) != 1) LFAIL("L3: main's ht_gw_post line not found once");
    if (count_of(base, bn, "// ---- ht_ground_wet_debug: patch HTGW-DBG-2, inserted by the plugin", &blk) != 1)
        LFAIL("L4: the HTGW-DBG-2 block start not found once");
    if (!(blk < aEnd && aEnd < aPre && aPre < aPost)) LFAIL("order: block < end < pre < post does not hold");
    for (j = 0; j < 5; ++j) {
        size_t at = 0;
        snprintf(pat, sizeof pat, "\nstatic float4 mrt%d;\n", kMrt[j]);
        if (count_of(base, bn, pat, &at) != 1 || !(at < blk)) LFAIL("L5: \"static float4 mrt%d;\" not once before the block", kMrt[j]);
        snprintf(pat, sizeof pat, "\n    so.mrt%d = mrt%d;\n", kMrt[j], kMrt[j]);
        if (count_of(base, bn, pat, &at) != 1 || !(at > aPost)) LFAIL("L6: \"so.mrt%d = mrt%d;\" not once after the call", kMrt[j], kMrt[j]);
    }
    shl = (size_t)(sb - sa);
    rl = strlen(rh);
    fl = sizeof(kLeafFn) - 1;
    ol = sizeof(kOff) - 1;
    cl = sizeof(kCallLeaf) - 1;
    total = bn + rl + shl + fl + ol + cl;
    out = (char*)malloc(total + 1);
    if (!out) LFAIL("out of memory");
    w = 0;
    memcpy(out + w, base, aEnd); w += aEnd;                                       /* up to the block end */
    memcpy(out + w, rh, rl); w += rl;
    memcpy(out + w, sa, shl); w += shl;                                           /*     the floors' shelter functions */
    memcpy(out + w, kLeafFn, fl); w += fl;                                        /*     the leaf function */
    memcpy(out + w, base + aEnd, aPre + sizeof(kPreLine) - 1 - aEnd); w += aPre + sizeof(kPreLine) - 1 - aEnd;
    memcpy(out + w, kOff, ol); w += ol;
    memcpy(out + w, base + aPre + sizeof(kPreLine) - 1, aPost + sizeof(kPostLine) - aPre - sizeof(kPreLine));
    w += aPost + sizeof(kPostLine) - aPre - sizeof(kPreLine);
    memcpy(out + w, kCallLeaf, cl); w += cl;
    memcpy(out + w, base + aPost + sizeof(kPostLine) - 1, bn - (aPost + sizeof(kPostLine) - 1));
    w += bn - (aPost + sizeof(kPostLine) - 1);
    out[w] = 0;
    free(base);
    base = NULL;
    if (w != total || count_of(out, w, "\n    ht_gw_pre();\n    if ((bb_data_uint4(16u).y & 8192u) != 0u) ht_gw_valid = 0.0f;", NULL) != 1 ||
        count_of(out, w, "ht_gw_valid = 0.0f;  // 1.1.0-L1 Leaves Off", NULL) != 1 ||
        count_of(out, w, "\n    lifted_main();\n    ht_gw_post();\n    ht_gw_leaf();\n", NULL) != 1 ||
        count_of(out, w, "void ht_gw_leaf() {", NULL) != 1 || count_of(out, w, "ht_gw_leaf();", NULL) != 1 ||
        count_of(out, w, "float4 ht_gw_shelter(", NULL) != 1 || count_of(out, w, "lifted_main();", NULL) != 1 ||
        count_of(out, w, "#include \"bbhost.hlsli\"\n", NULL) != 1 || count_of(out, w, kEnd, NULL) != 1) {
        free(out);
        if (why && why_n) snprintf(why, why_n, "self-check of the " HT_GW_LEAF_ID " text failed");
        return NULL;
    }
    return out;
}
