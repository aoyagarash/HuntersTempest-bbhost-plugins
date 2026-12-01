/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_sheen.c - see ht_gw_sheen.h. */
#include "ht_gw_sheen.h"

#include <ctype.h>
#include <string.h>

const char* const HT_GW_SHEEN_NAMES[HT_GW_SHEENS] = {"Off", "Weak", "Strong"};
const float HT_GW_SHEEN_K[HT_GW_SHEENS] = {0.0f, 0.4f, 0.8f}; /* Off, Weak, Strong (v051_sheen SHEEN.md: 1.0 = a sky as bright as the baked light) */

void ht_gw_sheen_fill(int row, HtGwSheen* o) {
    if (row < 0 || row >= HT_GW_SHEENS) row = HT_GW_SHEEN_DEFAULT;
    memset(o, 0, sizeof(*o)); /* Off: all 32 bytes 0 */
    if (row == HT_GW_SHEEN_OFF) return;
    o->k = HT_GW_SHEEN_K[row];
    /* o->s[0..2], o->c[0..2]: spare, 0 (HTGW-WET-7 reads only k) */
    o->row = (float)row;
}

int ht_gw_sheen_of(const char* v) {
    char b[32];
    size_t l, i;
    int k;
    if (!v) return -1;
    while (*v == ' ' || *v == '"' || *v == '\t') ++v;
    l = strlen(v);
    while (l && (v[l - 1] == ' ' || v[l - 1] == '"' || v[l - 1] == '\t' || v[l - 1] == '\r' || v[l - 1] == '\n')) --l;
    if (!l || l >= sizeof b) return -1;
    for (i = 0; i < l; ++i) b[i] = (char)tolower((unsigned char)v[i]);
    b[l] = 0;
    for (k = 0; k < HT_GW_SHEENS; ++k) {
        const char* n = HT_GW_SHEEN_NAMES[k];
        size_t j = 0;
        while (n[j] && b[j] && tolower((unsigned char)n[j]) == b[j]) ++j;
        if (!n[j] && !b[j]) return k;
    }
    return -1;
}
