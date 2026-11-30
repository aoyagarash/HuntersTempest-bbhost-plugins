/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Config parsers for the Room edge and Incidence rows, shared by both plugins.
 */
#include "ht_gw_rows.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

int ht_gw_rows_same_word(const char* a, const char* b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        ++a;
        ++b;
    }
    return *a == *b;
}

/* index of `v` in `names` (case-insensitive, surrounding quotes ignored), else -1 */
int ht_gw_rows_choice(const char* v, const char* const* names, int n) {
    char buf[32];
    size_t l;
    int i;
    if (!v) return -1;
    while (*v == ' ' || *v == '"') ++v;
    snprintf(buf, sizeof buf, "%s", v);
    l = strlen(buf);
    while (l && (buf[l - 1] == ' ' || buf[l - 1] == '"')) buf[--l] = 0;
    for (i = 0; i < n; ++i)
        if (ht_gw_rows_same_word(buf, names[i])) return i;
    return -1;
}

int ht_gw_rows_edge(const char* v, int def) {
    static const char* const kSedge[2] = {"Smooth", "Off"}; /* the ground's kSedgeNames */
    const int i = ht_gw_rows_choice(v, kSedge, 2);
    return i >= 0 ? i : def;
}

int ht_gw_rows_i30(const char* v, int def) {
    static const char* const kOnOff[2] = {"On", "Off"}; /* the ground's kShelterNames */
    const int i = ht_gw_rows_choice(v, kOnOff, 2);
    if (!v) return def;
    if (i >= 0) return i == 0;
    if (ht_gw_rows_same_word(v, "false") || !strcmp(v, "0")) return 0;
    return def;
}

int ht_gw_rows_gw(const char* v, int def) { return ht_gw_rows_i30(v, def); }
