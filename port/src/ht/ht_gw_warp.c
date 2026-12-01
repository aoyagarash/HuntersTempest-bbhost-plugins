/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_warp.c - see ht_gw_warp.h (0.5.8.6 / e011; 0.5.8.7: the gap rule, the position guard, the shared On / Off parser). */
#include "ht_gw_warp.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

void ht_gw_warp_init(HtGwWarp* w) {
    memset(w, 0, sizeof(*w));
    w->from_slot = w->jfrom = w->jto = w->gap_slot = -1;
}

void ht_gw_warp_forget(HtGwWarp* w) {
    const int count = w->count, jfrom = w->jfrom, jto = w->jto, jgap = w->jgap, gaps = w->gaps;
    const double jump = w->jump;
    ht_gw_warp_init(w);
    w->count = count;
    w->jump = jump;
    w->jfrom = jfrom;
    w->jto = jto;
    w->jgap = jgap;
    w->gaps = gaps;
}

/* arms the check with the last valid position (0.5.8.6's world load; 0.5.8.7: also the end of a gap) */
static void arm(HtGwWarp* w, int cur_slot, int by_gap) {
    if (!w->armed || w->run > 0) { /* loads with no valid frame between keep the first one's slot */
        w->from_slot = cur_slot;
        w->arm_gap = by_gap;
    }
    memcpy(w->from, w->last, sizeof w->from);
    w->armed = 1;
    w->run = 0;
}

void ht_gw_warp_load(HtGwWarp* w, int cur_slot) {
    if (!w->have_last) return; /* the session's first load: no position before it */
    arm(w, cur_slot, 0);
}

int ht_gw_warp_frame(HtGwWarp* w, int valid, const float pos[3], double* jump) {
    double d = 0.0;
    if (!valid) {
        w->run = 0;
        return 0;
    }
    if (w->armed) {
        const double dx = (double)pos[0] - (double)w->from[0], dy = (double)pos[1] - (double)w->from[1],
                     dz = (double)pos[2] - (double)w->from[2];
        d = sqrt(dx * dx + dy * dy + dz * dz);
    }
    memcpy(w->last, pos, sizeof w->last);
    w->have_last = 1;
    if (!w->armed) return 0;
    if (d > HT_GW_WARP_JUMP_M) {
        w->armed = 0;
        w->run = 0;
        ++w->count;
        w->jump = d;
        w->jfrom = w->from_slot;
        w->jgap = w->arm_gap;
        if (jump) *jump = d;
        return 1;
    }
    if (++w->run >= HT_GW_WARP_SETTLE) w->armed = 0;
    return 0;
}

static int pos_ok(const float pos[3]) {
    int k;
    if (!pos) return 0;
    for (k = 0; k < 3; ++k) {
        const double c = (double)pos[k];
        if (!isfinite(c) || fabs(c) > HT_GW_WARP_POS_MAX) return 0;
    }
    return 1;
}

int ht_gw_warp_step(HtGwWarp* w, int gap, double dt, int valid, const float pos[3], int cur_slot, double* jump) {
    if (valid && !pos_ok(pos)) valid = 0; /* NaN / inf / garbage: no position this frame */
    if (!valid) {
        if (w->have_last) { /* a gap counts only after a first valid position (nothing to compare with before) */
            if (!w->in_gap) {
                w->in_gap = 1;
                w->gap_t = 0.0;
                w->gap_slot = cur_slot;
            }
            if (dt > 0.0 && isfinite(dt)) w->gap_t += dt;
        }
        return ht_gw_warp_frame(w, 0, pos, jump);
    }
    if (w->in_gap) {
        w->in_gap = 0;
        w->last_gap = w->gap_t;
        if (gap && w->gap_t >= HT_GW_WARP_GAP_S - 1.0e-9) {
            arm(w, w->gap_slot, 1); /* the position back after a gap: armed as a world load arms it */
            ++w->gaps;
        }
    }
    return ht_gw_warp_frame(w, 1, pos, jump);
}

int ht_gw_warp_onoff(const char* v, int def) {
    static const char* const kOn[4] = {"on", "true", "yes", "1"};
    static const char* const kOff[4] = {"off", "false", "no", "0"};
    char buf[16];
    size_t l, n = 0;
    int i;
    if (!v) return def;
    while (*v == ' ' || *v == '\t' || *v == '"' || *v == '\'') ++v;
    while (v[n] && n + 1 < sizeof buf) {
        buf[n] = (char)tolower((unsigned char)v[n]);
        ++n;
    }
    if (v[n]) return def; /* longer than any of the words */
    buf[n] = 0;
    l = n;
    while (l && (buf[l - 1] == ' ' || buf[l - 1] == '\t' || buf[l - 1] == '"' || buf[l - 1] == '\'' || buf[l - 1] == '\r' ||
                 buf[l - 1] == '\n'))
        buf[--l] = 0;
    for (i = 0; i < 4; ++i) {
        if (!strcmp(buf, kOn[i])) return 1;
        if (!strcmp(buf, kOff[i])) return 0;
    }
    return def;
}
