/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_extra.c - see ht_gw_extra.h. 0.5.4: + the Puddle slope / Slope normal rows (the slope block); 0.5.2's code unchanged. */
#include "ht_gw_extra.h"

#include "ht_gw_puddle.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const char* const HT_GW_AREA_NAMES[HT_GW_AREAS] = {"Pool", "Clean"};
const char* const HT_GW_RIPPLES_NAMES[HT_GW_RIPPLES_ROWS] = {"Off", "Weak", "Strong"};
const char* const HT_GW_DOWN_NAMES[HT_GW_DOWNS] = {"Off", "30 deg", "45 deg", "60 deg"};
const float HT_GW_DOWN_YF[HT_GW_DOWNS] = {0.0f, -0.5f, -0.70710678f, -0.86602540f};
const HtGwRipplePreset HT_GW_RIPPLE_PRESET[HT_GW_RIPPLES_ROWS] = {
    /* tilt  cell   speed  life   wave    cycle */
    {0.00f, 0.00f, 0.00f, 0.00f, 0.000f, 0.0f}, /* Off */
    {0.06f, 0.50f, 0.30f, 0.80f, 0.065f, 1.0f}, /* Weak */
    {0.12f, 0.35f, 0.30f, 0.80f, 0.065f, 1.0f}, /* Strong */
};

static int clampi(int v, int n, int def) { return v >= 0 && v < n ? v : def; }

void ht_gw_extra_fill(const HtGwExtraIn* in, HtGwExtra* o) {
    const int area = clampi(in->area, HT_GW_AREAS, HT_GW_AREA_DEFAULT);
    const int rip = clampi(in->ripples, HT_GW_RIPPLES_ROWS, HT_GW_RIPPLES_OFF); /* 0.5.6 keys round: out of range = Off as before (the row's default Strong is only the plugin's start value) */
    const int down = clampi(in->down, HT_GW_DOWNS, HT_GW_DOWN_DEFAULT);
    const int plook = clampi(in->plook, HT_GW_PLOOKS, HT_GW_PLOOK_DEFAULT);
    memset(o, 0, sizeof(*o));
    o->kSat = ht_gw_plook_is_clear(plook) ? HT_GW_V4_SAT : 0.0f;
    o->clean = area == HT_GW_AREA_CLEAN ? 1.0f : 0.0f;
    o->yf = HT_GW_DOWN_YF[down];
    o->xkept = in->xkept ? 1.0f : 0.0f;
    if (rip != HT_GW_RIPPLES_OFF) {
        const HtGwRipplePreset* r = &HT_GW_RIPPLE_PRESET[rip];
        double f = in->fade;
        if (!(f > 0.0)) f = 0.0;
        if (f > 1.0) f = 1.0;
        o->rA = r->tilt;
        o->rCell = r->cell;
        o->rT = (float)ht_gw_ripple_time(in->t, rip);
        if (o->rT >= r->cycle * (float)HT_GW_RIPPLE_WRAP) o->rT = 0.0f; /* 63.99999999 s rounds to 64.0f: that is 0 */
        o->rFade = (float)f;
        o->rSpeed = r->speed;
        o->rLife = r->life;
        o->rWave = r->wave;
        o->rCycle = r->cycle;
        o->rPix = in->rpix > 0.0f ? in->rpix : HT_GW_RPIX_DEFAULT;
    }
    o->look = (float)in->look_row;
    o->S = (float)in->S;
    o->rows = (float)(area + 2 * rip + 8 * down + 32 * plook);
}

double ht_gw_ripple_time(double t, int ripples) {
    double p, r;
    ripples = clampi(ripples, HT_GW_RIPPLES_ROWS, HT_GW_RIPPLES_OFF); /* 0.5.6 keys round: as before */
    if (ripples == HT_GW_RIPPLES_OFF || !(t > 0.0)) return 0.0;
    p = (double)HT_GW_RIPPLE_PRESET[ripples].cycle * (double)HT_GW_RIPPLE_WRAP;
    r = fmod(t, p);
    return r >= 0.0 && r < p ? r : 0.0;
}

double ht_gw_ripple_fade(double fade, double dt, int rain) {
    if (!(fade > 0.0)) fade = 0.0;
    if (fade > 1.0) fade = 1.0;
    if (!(dt > 0.0)) return fade;
    fade += (rain ? dt : -dt) / HT_GW_RIPPLE_FADE_S;
    return fade < 0.0 ? 0.0 : fade > 1.0 ? 1.0 : fade;
}

float ht_gw_rpix(float fov_y, unsigned render_height) {
    double r;
    if (!(fov_y > 0.01f) || !(fov_y < 3.0f) || render_height < 16u) return 0.0f;
    r = 2.0 * tan(0.5 * (double)fov_y) / (double)render_height;
    return r > 0.0 && r < 1.0 ? (float)r : 0.0f;
}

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

static int name_of(const char* v, const char* const* names, int n) {
    char b[32], t[32];
    int i;
    if (!norm(v, b, sizeof b)) return -1;
    for (i = 0; i < n; ++i)
        if (norm(names[i], t, sizeof t) && !strcmp(b, t)) return i;
    return -1;
}

int ht_gw_area_of(const char* v) { return name_of(v, HT_GW_AREA_NAMES, HT_GW_AREAS); }

int ht_gw_ripples_of(const char* v) { return name_of(v, HT_GW_RIPPLES_NAMES, HT_GW_RIPPLES_ROWS); }

int ht_gw_down_of(const char* v) {
    char b[32];
    int i = name_of(v, HT_GW_DOWN_NAMES, HT_GW_DOWNS);
    if (i >= 0 || !norm(v, b, sizeof b)) return i;
    if (!strcmp(b, "30") || !strcmp(b, "30deg")) return HT_GW_DOWN_30;
    if (!strcmp(b, "45") || !strcmp(b, "45deg")) return HT_GW_DOWN_45;
    if (!strcmp(b, "60") || !strcmp(b, "60deg")) return HT_GW_DOWN_60;
    return -1;
}

/* ---- 0.5.4: Puddle slope and Slope normal ---- */

const char* const HT_GW_PSLOPE_NAMES[HT_GW_PSLOPES] = {"6-14 deg", "12-25 deg", "20-35 deg"};
const char* const HT_GW_SNORMAL_NAMES[HT_GW_SNORMALS] = {"Face", "Vertex"};
const float HT_GW_PSLOPE_DEG[HT_GW_PSLOPES][2] = {{5.73f, 14.07f}, {12.0f, 25.0f}, {20.0f, 35.0f}};
/* the edges the shader gets: cos(hi), cos(lo) (float32 of the double cosine; 6-14 deg: 0, 0 = 0.5.3's literal line) */
static const float kSlopeEdge[HT_GW_PSLOPES][2] = {
    {0.0f, 0.0f},
    {0.90630778703664994f, 0.97814760073380569f}, /* cos 25 deg, cos 12 deg */
    {0.81915204428899180f, 0.93969262078590843f}, /* cos 35 deg, cos 20 deg */
};

void ht_gw_slope_fill(int pslope, int snormal, HtGwSlope* o) {
    const int ps = clampi(pslope, HT_GW_PSLOPES, HT_GW_PSLOPE_DEFAULT);
    const int sn = clampi(snormal, HT_GW_SNORMALS, HT_GW_SNORMAL_DEFAULT);
    memset(o, 0, sizeof(*o));
    o->e0 = kSlopeEdge[ps][0];
    o->e1 = kSlopeEdge[ps][1];
    o->vtx = sn == HT_GW_SNORMAL_VERTEX ? 1.0f : 0.0f;
    o->rows = (float)(ps + 4 * sn);
}

int ht_gw_pslope_of(const char* v) {
    char b[32];
    int i = name_of(v, HT_GW_PSLOPE_NAMES, HT_GW_PSLOPES);
    if (i >= 0 || !norm(v, b, sizeof b)) return i;
    if (!strcmp(b, "6-14") || !strcmp(b, "6-14deg")) return HT_GW_PSLOPE_6_14;
    if (!strcmp(b, "12-25") || !strcmp(b, "12-25deg")) return HT_GW_PSLOPE_12_25;
    if (!strcmp(b, "20-35") || !strcmp(b, "20-35deg")) return HT_GW_PSLOPE_20_35;
    return -1;
}

int ht_gw_snormal_of(const char* v) { return name_of(v, HT_GW_SNORMAL_NAMES, HT_GW_SNORMALS); }
