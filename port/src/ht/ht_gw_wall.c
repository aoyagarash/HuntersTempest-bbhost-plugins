/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_wall.c - see ht_gw_wall.h. */
#include "ht_gw_wall.h"

#include <ctype.h>
#include <string.h>

/* 1.1.0-S5: index 0 was "By look" (still read: ht_gw_walls_of) */
const char* const HT_GW_WALLS_NAMES[HT_GW_WALLS_ROWS] = {"Match Wetness", "Off", "Light", "Medium", "Heavy"};
const HtGwWallPreset HT_GW_WALL_PRESET[HT_GW_PRESETS] = {
    /* name      kWall  gWall  kRun   runW   runL     (WALLS.md 1.4; Light has no runs, its run sizes are not used) */
    {"Light",  0.30f, 0.48f, 0.00f, 0.15f, 1.5f},
    {"Medium", 0.50f, 0.56f, 0.45f, 0.15f, 1.5f},
    {"Heavy",  0.70f, 0.64f, 0.60f, 0.12f, 2.0f},
};

int ht_gw_wall_look(int look, int row) {
    if (look < 0 || look >= HT_GW_PRESETS) look = 1;
    if (row < 0 || row >= HT_GW_WALLS_ROWS) row = HT_GW_WALLS_DEFAULT;
    if (row == HT_GW_WALLS_OFF) return -1;
    return row == HT_GW_WALLS_BYLOOK ? look : row - HT_GW_WALLS_LIGHT;
}

void ht_gw_wall_fill(int look, int row, double Ww, HtGwWall* o) {
    const int wl = ht_gw_wall_look(look, row);
    const float w = (float)(Ww > 1.0 ? 1.0 : Ww > 0.0 ? Ww : 0.0);
    memset(o, 0, sizeof(*o));
    o->row = (float)(row >= 0 && row < HT_GW_WALLS_ROWS ? row : HT_GW_WALLS_DEFAULT);
    o->look = (float)wl;
    o->Wwall = w;
    if (wl < 0) return; /* Off: 4256..4287 stay 0 - Ww 0, the shader runs no wall line */
    {
        const HtGwWallPreset* p = &HT_GW_WALL_PRESET[wl];
        const HtGwPreset* f = &HT_GW_PRESET[wl];
        o->aW = p->kWall * f->a;
        o->bW = p->kWall * f->b;
        o->gWall = p->gWall;
        o->Ww = w;
        o->kRun = p->kRun;
        o->runW = p->runW;
        o->runL = p->runL;
        o->kBW = p->kWall * f->kB;
        o->kWall = p->kWall;
    }
}

void ht_gw_wall_fill_auto(double S, int row, double Ww, HtGwWall* o) {
    HtGwPreset f;
    int lo;
    double td;
    float t, u, w;
    const HtGwWallPreset *a, *b;
    if (row != HT_GW_WALLS_BYLOOK) { /* a fixed wall look (or Off; out of range = By look below) */
        if (row >= 0 && row < HT_GW_WALLS_ROWS) {
            ht_gw_wall_fill(1, row, Ww, o);
            return;
        }
        row = HT_GW_WALLS_BYLOOK;
    }
    ht_gw_preset_lerp(S, &f, &lo, &td);
    t = (float)td;
    u = 1.0f - t;
    a = &HT_GW_WALL_PRESET[lo];
    b = &HT_GW_WALL_PRESET[lo + 1];
    w = (float)(Ww > 1.0 ? 1.0 : Ww > 0.0 ? Ww : 0.0);
    memset(o, 0, sizeof(*o));
    o->kWall = a->kWall * u + b->kWall * t;
    o->gWall = a->gWall * u + b->gWall * t;
    o->kRun = a->kRun * u + b->kRun * t;
    o->runW = HT_GW_WALL_PRESET[2].runW; /* held: no sliding runs */
    o->runL = HT_GW_WALL_PRESET[2].runL;
    o->aW = o->kWall * f.a;
    o->bW = o->kWall * f.b;
    o->kBW = o->kWall * f.kB;
    o->Ww = w;
    o->Wwall = w;
    o->row = (float)row;
    o->look = (float)(lo + td);
}

int ht_gw_walls_of(const char* v) {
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
    for (k = 0; k < HT_GW_WALLS_ROWS; ++k) {
        const char* n = HT_GW_WALLS_NAMES[k];
        size_t j = 0;
        while (n[j] && b[j] && tolower((unsigned char)n[j]) == b[j]) ++j;
        if (!n[j] && !b[j]) return k;
    }
    if (!strcmp(b, "by look") || !strcmp(b, "bylook") || !strcmp(b, "by_look")) return HT_GW_WALLS_BYLOOK; /* 1.1.0-S5: + the old name */
    return -1;
}
