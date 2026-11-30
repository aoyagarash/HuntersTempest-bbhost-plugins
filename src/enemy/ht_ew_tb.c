/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Binary tint debug view pieces.
 */
#include "ht_ew_tb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kT1At[] =
    "        return;\n"
    "    }\n"
    "    ht_ew_w = wa * (1.0f - bx) * keep;\n";
static const char kT1[] =
    "        if (bx >= 0.5f) {                                      // e016 HTEW-TB-1: dry in Wet (HT box, indoor box, map): white\n"
    "            ht_ew_ts = 4.0f;\n"
    "            ht_ew_tw = keep;                                   // e016: the white's share (1 - player(p))\n"
    "        }\n";
static const char kT2At[] = "        float3 tc = float3(0.0f, 1.0f, 1.0f);\n";
static const char kT2[] =
    "        if (ht_ew_ts > 3.5f) {                                 // e016 HTEW-TB-1: white, as the dry mark; cyan below\n"
    "            if (ht_ew_tw >= 1.0f) mrt2.rgb = float3(1.0f, 1.0f, 1.0f);\n"
    "            else mrt2.rgb = lerp(mrt2.rgb, float3(1.0f, 1.0f, 1.0f), ht_ew_tw);\n"
    "            return;\n"
    "        }\n";

const char* ht_ew_tb_piece(int k) {
    switch (k) {
        case 0: return kT1At;
        case 1: return kT1;
        case 2: return kT2At;
        case 3: return kT2;
        default: return NULL;
    }
}

static void say(char* why, size_t n, const char* what) {
    if (why && n) snprintf(why, n, "%s", what);
}
static int count_of(const char* s, const char* pat, const char** first) {
    const size_t m = strlen(pat);
    int c = 0;
    const char* p = s;
    if (first) *first = NULL;
    while ((p = strstr(p, pat)) != NULL) {
        if (!c && first) *first = p;
        ++c;
        p += m;
    }
    return c;
}
static char* insert_at(const char* s, size_t at, const char* with) {
    const size_t n = strlen(s), wl = strlen(with);
    char* o = (char*)malloc(n + wl + 1);
    if (!o) return NULL;
    memcpy(o, s, at);
    memcpy(o + at, with, wl);
    memcpy(o + at + wl, s + at, n - at + 1);
    return o;
}

char* ht_ew_tb_ps(const char* text, char* why, size_t why_n) {
    const char *a1, *a2, *pre, *post;
    char *t2, *t1;
    size_t o1, o2;
    if (!text) { say(why, why_n, "no text"); return NULL; }
    if (strstr(text, HT_EW_TB_ID)) { say(why, why_n, "already has the binary Tint pieces"); return NULL; }
    if (count_of(text, "\nvoid ht_ew_pre() {\n", &pre) != 1 || count_of(text, "\nvoid ht_ew_post() {\n", &post) != 1 || !(pre < post)) {
        say(why, why_n, "ht_ew_pre / ht_ew_post not exactly once (pre first)"); return NULL;
    }
    if (count_of(text, kT1At, &a1) != 1) { say(why, why_n, "T1's anchor (the end of ht_ew_pre's Tint branch) not exactly once"); return NULL; }
    if (count_of(text, kT2At, &a2) != 1) { say(why, why_n, "T2's anchor (ht_ew_post's cyan) not exactly once"); return NULL; }
    if (!(pre < a1 && a1 < post && post < a2)) { say(why, why_n, "the anchors are not T1 in ht_ew_pre < T2 in ht_ew_post"); return NULL; }
    o1 = (size_t)(a1 - text);
    o2 = (size_t)(a2 - text);
    /* the later insertion point first, so the earlier offset stays valid */
    t2 = insert_at(text, o2, kT2);
    if (!t2) return NULL;
    t1 = insert_at(t2, o1, kT1);
    free(t2);
    say(why, why_n, "T1 T2 in");
    return t1;
}

static char* cut_once(const char* s, const char* piece) {
    const char* p;
    const size_t n = strlen(s), m = strlen(piece);
    char* o;
    if (count_of(s, piece, &p) != 1) return NULL;
    o = (char*)malloc(n - m + 1);
    if (!o) return NULL;
    memcpy(o, s, (size_t)(p - s));
    memcpy(o + (p - s), p + m, n - (size_t)(p - s) - m + 1);
    return o;
}
char* ht_ew_tb_ps_strip(const char* text) {
    char *a, *b;
    if (!text) return NULL;
    a = cut_once(text, kT1);
    b = a ? cut_once(a, kT2) : NULL;
    free(a);
    return b;
}
