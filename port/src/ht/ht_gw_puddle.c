/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_puddle.c - see ht_gw_puddle.h. */
#include "ht_gw_puddle.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

const char* const HT_GW_PLOOK_NAMES[HT_GW_PLOOKS] = {"V0 Now", "V1 Mud", "V3 Mud+gaps", "V4 Clear 0.55", "V4 Clear 0.40"};
const int HT_GW_PLOOK_NUMBER[HT_GW_PLOOKS] = {0, 1, 3, 4, 5};
const float HT_GW_PLOOK_CLEAR_K[HT_GW_PLOOKS] = {0.0f, 0.0f, 0.0f, 0.55f, 0.40f};
/* by code (0.5.1's codes 0..2 kept, the bytes at 4248 too); the menu shows them in HT_GW_DARK_ORDER */
const char* const HT_GW_DARK_NAMES[HT_GW_DARKS] = {"Vanilla 0.52", "0.70", "Off", "0.35", "0.20"};
const float HT_GW_DARK_RATIO[HT_GW_DARKS] = {HT_GW_RATIO_VANILLA, 0.70f, 0.0f, 0.35f, 0.20f};
const int HT_GW_DARK_ORDER[HT_GW_DARKS] = {HT_GW_DARK_020, HT_GW_DARK_035, HT_GW_DARK_VANILLA, HT_GW_DARK_070, HT_GW_DARK_OFF};

int ht_gw_dark_next(int code) {
    int i;
    for (i = 0; i < HT_GW_DARKS; ++i)
        if (HT_GW_DARK_ORDER[i] == code) return HT_GW_DARK_ORDER[(i + 1) % HT_GW_DARKS];
    return HT_GW_DARK_DEFAULT;
}

int ht_gw_plook_is_clear(int look) { return look == HT_GW_PLOOK_V4_055 || look == HT_GW_PLOOK_V4_040; }
/* 1.1.0-S5: index 0 of the Puddle amount, Film gloss, Film shine and Film dark names was "By look" (still read) */
const char* const HT_GW_AMOUNT_NAMES[HT_GW_AMOUNTS] = {"Match Wetness", "0.30", "0.40", "0.48"};
const char* const HT_GW_POOL_NAMES[HT_GW_POOLS] = {"Small", "Vanilla", "All pool"};
const char* const HT_GW_FILM_NAMES[HT_GW_FILMS] = {"Match Wetness", "0.75", "0.65", "0.55", "0.45"};
const float HT_GW_FILM_CAP[HT_GW_FILMS] = {0.0f, HT_GW_FILM_GLOSS_LOW, 0.65f, 0.55f, 0.45f}; /* 0.5.5b: index 1 = 0.4.0's 0.75 */
const char* const HT_GW_FSHINE_NAMES[HT_GW_FSHINES] = {"Match Wetness", "Half", "Off"};
static const float kAmountT[HT_GW_AMOUNTS] = {-1.0f, 0.30f, 0.40f, 0.48f}; /* -1: the look's own T */

/* eP for T = 0.20, 0.22, ... 0.60 (linear between): the pool is 30 % (Small) / 60 % (Vanilla) of the puddle at
 * P = 1, kH 0, pool edge 0.04 - measured on the shader's own noise by tools\puddle_table.py (3,000,000 points). */
#define POOL_TAB_N 21
static const float kPoolSMALL[POOL_TAB_N] = {0.0600f, 0.0659f, 0.0720f, 0.0782f, 0.0844f, 0.0908f, 0.0974f,
                                             0.1042f, 0.1114f, 0.1189f, 0.1267f, 0.1349f, 0.1435f, 0.1525f,
                                             0.1619f, 0.1717f, 0.1820f, 0.1926f, 0.2038f, 0.2153f, 0.2274f};
static const float kPoolVANILLA[POOL_TAB_N] = {0.0367f, 0.0399f, 0.0429f, 0.0460f, 0.0491f, 0.0524f, 0.0558f,
                                               0.0594f, 0.0632f, 0.0672f, 0.0715f, 0.0761f, 0.0809f, 0.0860f,
                                               0.0914f, 0.0972f, 0.1034f, 0.1100f, 0.1169f, 0.1243f, 0.1323f};

static int clampi(int v, int n, int def) { return v >= 0 && v < n ? v : def; }

float ht_gw_amount_T(const HtGwPreset* p, int amount) {
    const float t = kAmountT[clampi(amount, HT_GW_AMOUNTS, HT_GW_AMOUNT_DEFAULT)];
    if (p->T <= 0.0f) return 0.0f; /* a look without puddles (Light) stays without them */
    if (t < 0.0f) return p->T;
    /* 0.5.2: Look Auto between Light (T 0: no puddles) and Medium: the row's T fades in with the look's T (whole looks:
     * Light returned above, Medium / Heavy have T >= Medium's - unchanged) */
    if (p->T < HT_GW_PRESET[1].T) return t * (p->T / HT_GW_PRESET[1].T);
    return t;
}

/* 0.5.5b: every row but By look is an upper limit of the look's gW (row 1 = 0.4.0's 0.75, the same line as before) */
float ht_gw_film_gW(const HtGwPreset* p, int film) {
    film = clampi(film, HT_GW_FILMS, HT_GW_FILM_DEFAULT);
    return film != 0 && p->gW > HT_GW_FILM_CAP[film] ? HT_GW_FILM_CAP[film] : p->gW;
}

/* 0.5.5b: Film shine - the look's baked-specular boost kB x 1 / x 0.5 / x 0 (By look: p->kB itself) */
float ht_gw_film_kB(const HtGwPreset* p, int shine) {
    shine = clampi(shine, HT_GW_FSHINES, HT_GW_FSHINE_DEFAULT);
    return shine == 1 ? p->kB * 0.5f : shine == 2 ? 0.0f : p->kB;
}

float ht_gw_pool_offset(float T, int pool) {
    const float* tab;
    float x;
    int i;
    pool = clampi(pool, HT_GW_POOLS, HT_GW_POOL_DEFAULT);
    if (pool == 2) return 0.0f;
    tab = pool == 0 ? kPoolSMALL : kPoolVANILLA;
    x = (T - 0.20f) / 0.02f;
    if (x <= 0.0f) return tab[0];
    if (x >= (float)(POOL_TAB_N - 1)) return tab[POOL_TAB_N - 1];
    i = (int)x;
    return tab[i] + (tab[i + 1] - tab[i]) * (x - (float)i);
}

void ht_gw_puddle_fill(const HtGwPreset* p, int look, int amount, int pool, int film, int dark, HtGwPuddle* o) {
    const float T = ht_gw_amount_T(p, amount);
    look = clampi(look, HT_GW_PLOOKS, HT_GW_PLOOK_DEFAULT);
    amount = clampi(amount, HT_GW_AMOUNTS, HT_GW_AMOUNT_DEFAULT);
    pool = clampi(pool, HT_GW_POOLS, HT_GW_POOL_DEFAULT);
    film = clampi(film, HT_GW_FILMS, HT_GW_FILM_DEFAULT);
    dark = clampi(dark, HT_GW_DARKS, HT_GW_DARK_DEFAULT);
    memset(o, 0, sizeof(*o));
    o->eR = HT_GW_RIM_WIDTH;
    o->L0 = HT_GW_L0;
    o->look = (float)HT_GW_PLOOK_NUMBER[look];
    o->rows = (float)(pool + 4 * amount + 16 * film);
    o->dark = (float)dark;
    o->kR = 0.0f;
    if (look == HT_GW_PLOOK_V0) {
        /* 0.3.1: the whole puddle is "pool" (flat, gloss floor gP), albedo x (1 - c p) = toward black by c;
         * F0 toward 0.02 but, since 0.4.0, never below the film's (the shader's max). The dark row does not apply. */
        o->eP = 0.0f;
        o->eE = HT_GW_RIM_WIDTH;
        o->kH = 0.0f;
        o->kA = p->c;
        o->gamma = 1.0f;
        o->gPool = p->gP;
        o->F0p = 0.02f;
        return;
    }
    o->eP = ht_gw_pool_offset(T, pool);
    o->eE = pool == 2 ? HT_GW_RIM_WIDTH : HT_GW_POOL_EDGE; /* All pool: pool == rim exactly */
    o->kH = look == HT_GW_PLOOK_V3 ? 0.06f : 0.0f;
    o->gamma = 0.25f;
    o->gPool = HT_GW_POOL_GLOSS;
    o->F0p = HT_GW_F0_PUDDLE;
    if (ht_gw_plook_is_clear(look)) {
        /* 0.5.2 V4 Clear: V1's numbers, no mud colour (tint 0), kA = 1 - k: under the water the film x k with the stones'
         * pattern; no gap term; the dark row does not apply (kR 0; tint 0 makes it moot anyway) */
        o->kA = 1.0f - HT_GW_PLOOK_CLEAR_K[look];
        return;
    }
    if (dark == HT_GW_DARK_OFF) {
        /* 0.4.0: the vanilla mud's absolute albedo */
        o->tint[0] = HT_GW_MUD_R;
        o->tint[1] = HT_GW_MUD_G;
        o->tint[2] = HT_GW_MUD_B;
        o->kA = HT_GW_MUD_KA;
        return;
    }
    {
        /* 0.4.1: the puddle colour P = r x ((1 - kA) film + kA x L0 dk x chroma x pattern^gamma) on the floor whose film
         * is `film` = albedo x dk. The shader computes film (1 - kA' rim) + tint kA' rim with tint x dk (kR 1), so
         * kA' = 1 - r (1 - kA) and tint = chroma x L0 x r kA / kA'. On the cobble mean (pattern 1): P = r x L0 dk. */
        const double r = (double)HT_GW_DARK_RATIO[dark];
        const double ka = (double)HT_GW_MUD_KA;
        const double ka2 = 1.0 - r * (1.0 - ka);
        const double lm = 0.2126 * (double)HT_GW_MUD_R + 0.7152 * (double)HT_GW_MUD_G + 0.0722 * (double)HT_GW_MUD_B;
        const double s = (double)HT_GW_L0 * r * ka / ka2 / lm;
        o->tint[0] = (float)((double)HT_GW_MUD_R * s);
        o->tint[1] = (float)((double)HT_GW_MUD_G * s);
        o->tint[2] = (float)((double)HT_GW_MUD_B * s);
        o->kA = (float)ka2;
        o->kR = 1.0f;
    }
}

/* ---- row text ---- */

/* `v` without surrounding blanks and quotes, lower case, into buf; 0 when it does not fit or is empty */
static int norm(const char* v, char* buf, size_t n) {
    size_t l, i;
    if (!v) return 0;
    while (*v == ' ' || *v == '"' || *v == '\t') ++v;
    l = strlen(v);
    while (l && (v[l - 1] == ' ' || v[l - 1] == '"' || v[l - 1] == '\t' || v[l - 1] == '\r' || v[l - 1] == '\n')) --l;
    if (!l || l >= n) return 0;
    for (i = 0; i < l; ++i) buf[i] = (char)tolower((unsigned char)v[i]);
    buf[l] = 0;
    return 1;
}

static int name_of(const char* b, const char* const* names, int n) {
    char t[32];
    int i;
    for (i = 0; i < n; ++i)
        if (norm(names[i], t, sizeof t) && !strcmp(b, t)) return i;
    return -1;
}

int ht_gw_plook_of(const char* v, int* legacy) {
    char b[32];
    int i;
    if (legacy) *legacy = 0;
    if (!norm(v, b, sizeof b)) return -1;
    if ((i = name_of(b, HT_GW_PLOOK_NAMES, HT_GW_PLOOKS)) >= 0) return i;
    if (!strcmp(b, "v0")) return HT_GW_PLOOK_V0;
    if (!strcmp(b, "v1")) return HT_GW_PLOOK_V1;
    if (!strcmp(b, "v3")) return HT_GW_PLOOK_V3;
    if (!strcmp(b, "v4") || !strcmp(b, "v4 clear") || !strcmp(b, "clear")) return HT_GW_PLOOK_V4_055; /* 0.5.2 */
    if (!strcmp(b, "v2 neutral") || !strcmp(b, "v2") || !strcmp(b, "neutral")) { /* 0.4.0's V2: merged into V1 Mud */
        if (legacy) *legacy = 1;
        return HT_GW_PLOOK_V1;
    }
    return -1;
}

int ht_gw_dark_of(const char* v) {
    char b[32];
    int i;
    if (!norm(v, b, sizeof b)) return -1;
    if ((i = name_of(b, HT_GW_DARK_NAMES, HT_GW_DARKS)) >= 0) return i;
    if (!strcmp(b, "vanilla")) return HT_GW_DARK_VANILLA;
    if (!strcmp(b, "off") || !strcmp(b, "absolute")) return HT_GW_DARK_OFF;
    if (b[0] >= '0' && b[0] <= '9') {
        const double t = atof(b);
        if (t > 0.515 && t < 0.525) return HT_GW_DARK_VANILLA;
        if (t > 0.695 && t < 0.705) return HT_GW_DARK_070;
        if (t > 0.345 && t < 0.355) return HT_GW_DARK_035; /* 0.5.2 */
        if (t > 0.195 && t < 0.205) return HT_GW_DARK_020;
    }
    return -1;
}

/* ---- 0.5.1: Film dark and Pool gloss ---- */

const char* const HT_GW_FDARK_NAMES[HT_GW_FDARKS] = {"Match Wetness", "Medium", "Light"};
const char* const HT_GW_PGLOSS_NAMES[HT_GW_PGLOSSES] = {"0.99", "0.93", "0.88"};
const float HT_GW_PGLOSS_VALUE[HT_GW_PGLOSSES] = {HT_GW_POOL_GLOSS, 0.93f, 0.88f};

void ht_gw_film_dark(const HtGwPreset* p, int row, float* a, float* b) {
    const HtGwPreset* q = p; /* By look: the look's own numbers, exactly what 0.5.0 sends */
    row = clampi(row, HT_GW_FDARKS, HT_GW_FDARK_DEFAULT);
    if (row == HT_GW_FDARK_MEDIUM) q = &HT_GW_PRESET[1];
    else if (row == HT_GW_FDARK_LIGHT) q = &HT_GW_PRESET[0];
    *a = q->a;
    *b = q->b;
}

float ht_gw_pool_gloss(float g, int row) {
    row = clampi(row, HT_GW_PGLOSSES, HT_GW_PGLOSS_DEFAULT);
    if (row == HT_GW_PGLOSS_099) return g; /* today's value, bit for bit (V1 / V3 0.99, V0 the look's gP) */
    return g < HT_GW_PGLOSS_VALUE[row] ? g : HT_GW_PGLOSS_VALUE[row];
}

int ht_gw_fdark_of(const char* v) {
    char b[32];
    int i;
    if (!norm(v, b, sizeof b)) return -1;
    if ((i = name_of(b, HT_GW_FDARK_NAMES, HT_GW_FDARKS)) >= 0) return i;
    if (!strcmp(b, "by look") || !strcmp(b, "bylook") || !strcmp(b, "by_look")) return HT_GW_FDARK_BYLOOK; /* 1.1.0-S5: + the old name */
    return -1;
}

int ht_gw_pgloss_of(const char* v) {
    char b[32];
    int i;
    if (!norm(v, b, sizeof b)) return -1;
    if ((i = name_of(b, HT_GW_PGLOSS_NAMES, HT_GW_PGLOSSES)) >= 0) return i;
    if ((b[0] >= '0' && b[0] <= '9') || (b[0] == '.' && b[1] >= '0' && b[1] <= '9')) {
        char* end = NULL;
        const double t = strtod(b, &end);
        if (end && *end == 0)
            for (i = 0; i < HT_GW_PGLOSSES; ++i)
                if (t > (double)HT_GW_PGLOSS_VALUE[i] - 0.0005 && t < (double)HT_GW_PGLOSS_VALUE[i] + 0.0005) return i;
    }
    return -1;
}

/* 0.5.5c: the look's own gW / kB for the puddles while the film rows lower the film's (else 0) */
void ht_gw_film_keep(const HtGwPreset* p, int film, int shine, float* gWl, float* kBl) {
    *gWl = ht_gw_film_gW(p, film) < p->gW ? p->gW : 0.0f;
    *kBl = ht_gw_film_kB(p, shine) != p->kB ? p->kB : 0.0f;
}

/* 0.5.5b: Film shine text -> its index (the names, "bylook" / "by_look"), -1 unknown */
int ht_gw_fshine_of(const char* v) {
    char b[32];
    int i;
    if (!norm(v, b, sizeof b)) return -1;
    if ((i = name_of(b, HT_GW_FSHINE_NAMES, HT_GW_FSHINES)) >= 0) return i;
    if (!strcmp(b, "by look") || !strcmp(b, "bylook") || !strcmp(b, "by_look")) return 0; /* 1.1.0-S5: + the old name */
    return -1;
}
