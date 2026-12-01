/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_gw_rain.c - see ht_gw_rain.h. The table is v030_study RESULT.json syn.signal (decoded events of
 * Weather_v37 + TimeOfDay_S11: every xx9887 "IF has 198612 -> IF Player In Map [A,B] -> ... Set S 1"). */
#include "ht_gw_rain.h"

#include <stdio.h>
#include <string.h>

const HtGwRainMap HT_GW_RAIN_MAP[HT_GW_RAIN_MAPS] = {
    {21, 1, 12119878u, 0u, "m21_01"},
    {22, 0, 12209878u, 0u, "m22_00"},
    {23, 0, 12309878u, 0u, "m23_00"},
    {24, 0, 12409888u, 0u, "m24_00"},
    {24, 1, 12419888u, 0u, "m24_01"},
    {24, 2, 12429878u, 0u, "m24_02"},
    {26, 0, 12609878u, 0u, "m26_00"},
    {27, 0, 12709878u, 0u, "m27_00"},
    {28, 0, 12809878u, 12809812u, "m28_00"}, /* X: 12809382 holds it while on hits 2804678/679/680/695 */
    {32, 0, 13209878u, 13209876u, "m32_00"}, /* X: 13209872 latches it on 25 indoor floor hits; 1.1.0: X 1 = NO rain (HTGW-M32X-1) */
    {33, 0, 13309878u, 0u, "m33_00"},
    {34, 0, 13409878u, 0u, "m34_00"},
    {35, 0, 13509878u, 0u, "m35_00"},
};

/* item gate (0.5.8.8 / e017): RainItemGate_20261126\study RULE.txt / probe_table_view.json (play-test view + HT 1.1.0 candidate, the
 * same in both); the rows follow HT_GW_RAIN_MAP */
const HtGwRainProbe HT_GW_RAIN_PROBE[HT_GW_RAIN_MAPS] = {
    {{1100000, 1100001, 1100003}, 0u, 12119531u},          /* m21_01: no stop region */
    {{991000, 991001, 991003}, 12209900u, 12209531u},      /* m22_00 */
    {{1101000, 1101001, 1101003}, 12309900u, 12309531u},   /* m23_00 */
    {{0, 0, 0}, 0u, 0u},                                   /* m24_00: HT clears S on item loss (G = 1) */
    {{0, 0, 0}, 0u, 0u},                                   /* m24_01: the same */
    {{1102000, 1102001, 1102003}, 12429900u, 12429531u},   /* m24_02 */
    {{1103000, 1103001, 1103003}, 12609900u, 12609531u},   /* m26_00 */
    {{990000, 990001, 990003}, 12709900u, 12709531u},      /* m27_00 */
    {{1104000, 1104001, 1104003}, 12809900u, 12809531u},   /* m28_00 (X 12809812 is not cleared on item loss: G covers it) */
    {{1105000, 1105001, 1105003}, 13209900u, 13209531u},   /* m32_00 */
    {{1106000, 1106001, 1106003}, 0u, 13309531u},          /* m33_00: no stop region */
    {{1107000, 1107001, 1107003}, 13409900u, 13409531u},   /* m34_00 (the item-loss loop does not clear 13409900) */
    {{1108000, 1108001, 1108003}, 13509900u, 13509531u},   /* m35_00 (the same for 13509900) */
};

int ht_gw_rain_map_of(uint32_t block) {
    const unsigned a = (block >> 24) & 0xffu, b = (block >> 16) & 0xffu;
    int i;
    for (i = 0; i < HT_GW_RAIN_MAPS; ++i)
        if (HT_GW_RAIN_MAP[i].a == a && HT_GW_RAIN_MAP[i].b == b) return i;
    return -1;
}

int ht_gw_slot_of(uint32_t block) {
    const int m = ht_gw_rain_map_of(block);
    if (m >= 0) return m;
    if (((block >> 24) & 0xffu) == 36u && ((block >> 16) & 0xffu) == 0u) return HT_GW_SLOT_M36;
    return HT_GW_SLOT_ELSEWHERE;
}

const char* ht_gw_slot_name(int slot) {
    if (slot >= 0 && slot < HT_GW_RAIN_MAPS) return HT_GW_RAIN_MAP[slot].name;
    if (slot == HT_GW_SLOT_M36) return "m36_00";
    return "elsewhere";
}

static int read_flag(HtGwFlagFn flag, void* user, uint32_t id, int* rc) {
    int v = 0;
    *rc = flag ? flag(id, &v, user) : 1;
    if (*rc != 0) return 0; /* block missing: counts as 0 */
    return v ? 1 : 0;
}

void ht_gw_rain_eval(HtGwRain* r, int have_block, uint32_t block, HtGwFlagFn flag, HtGwStoneFn stone, void* user) {
    memset(r, 0, sizeof(*r));
    r->have_block = have_block;
    r->block = have_block ? block : 0u;
    r->map = -1;
    r->s = r->x = HT_GW_TERM_NONE;
    r->hg_on = r->hg_clear = r->kos_clear = HT_GW_TERM_NONE;
    r->m36_storm = r->held = r->f_off = r->rain_ok = r->m36_src = HT_GW_TERM_NONE; /* 1.1.0: the m36 gate's terms (none yet) */
    if (have_block) {
        const int m = ht_gw_rain_map_of(block);
        if (m >= 0) {
            r->map = m;
            r->s = read_flag(flag, user, HT_GW_RAIN_MAP[m].s, &r->s_rc);
            if (HT_GW_RAIN_MAP[m].x) r->x = read_flag(flag, user, HT_GW_RAIN_MAP[m].x, &r->x_rc);
            if (HT_GW_M32_X_BLOCKS && HT_GW_RAIN_MAP[m].a == 32u) { /* 1.1.0: m32's X = the HT indoor floor: no rain there */
                r->m32_x_stop = r->x == 1;
                r->ht = r->s == 1 && r->x != 1;
            } else {
                r->ht = r->s == 1 || r->x == 1;
            }
        } else if (ht_gw_slot_of(block) == HT_GW_SLOT_M36) {
            r->map = HT_GW_SLOT_M36;
            r->hg_on = read_flag(flag, user, HT_GW_FLAG_HG_ON, &r->hg_on_rc);
            if (r->hg_on) {
                r->hg_clear = read_flag(flag, user, HT_GW_FLAG_HG_CLEAR, &r->hg_clear_rc);
                r->m36 = !r->hg_clear;
            } else {
                r->kos_clear = read_flag(flag, user, HT_GW_FLAG_KOS_CLEAR, &r->kos_clear_rc);
                r->m36 = !r->kos_clear;
            }
            r->m36_storm = r->m36; /* 1.1.0: the storm alone, before the m36 gate */
        }
    }
    r->stone = stone ? (stone(user) ? 1 : 0) : 0;
    r->test = r->stone;
    r->rain = r->ht || r->m36 || r->test;
    r->ht_raw = r->ht;
    r->gate = HT_GW_TERM_NONE;
}

/* ---- item gate (0.5.8.8 / e017) ---- */

void ht_gw_gate_init(HtGwGate* g, int on) {
    memset(g, 0, sizeof(*g));
    g->on = on ? 1 : 0;
    g->g = 1;
    g->map = -1;
    g->s_last = -1;
    g->sp = g->f900 = g->f531 = HT_GW_TERM_NONE;
    g->why = "start";
    g->close_map = -1;
}

static void gate_open(HtGwGate* g, const char* why) {
    if (!g->g) {
        g->event = 1;
        ++g->opens;
    }
    g->g = 1;
    g->t_off = 0.0;
    g->why = why;
}

void ht_gw_gate_open(HtGwGate* g, const char* why) {
    g->event = 0;
    gate_open(g, why);
    g->s_last = -1;
}

void ht_gw_gate_apply(HtGwGate* g, HtGwRain* r, double dt, HtGwFlagFn flag, HtGwSpFn sp, void* user) {
    const HtGwRainProbe* p;
    int k, rc = 0;
    g->event = 0;
    g->sp = g->f900 = g->f531 = HT_GW_TERM_NONE;
    g->sp_id = 0;
    if (!g->on || !r->have_block || r->map < 0 || r->map >= HT_GW_RAIN_MAPS) return; /* m36, elsewhere, no block: G held */
    p = &HT_GW_RAIN_PROBE[r->map];
    if (r->map != g->map) { /* a map change (a door also comes with a world load) */
        gate_open(g, "map");
        g->map = r->map;
        g->s_last = -1;
    }
    if (!p->sp[0]) { /* m24_00 / m24_01: HT clears S itself on item loss */
        g->s_last = r->s;
        return;
    }
    if (g->s_last == 0 && r->s == 1) gate_open(g, "S 0->1");
    g->s_last = r->s == 1 ? 1 : 0;
    if (sp) {
        g->sp = 0;
        for (k = 0; k < 3; ++k)
            if (sp(p->sp[k], user)) {
                g->sp = 1;
                g->sp_id = p->sp[k];
                break;
            }
        if (g->sp) gate_open(g, "RAIN SpEffect");
    }
    if (g->sp == 0 && r->ht_raw) {
        int v = 0;
        if (p->f900) {
            v = 0;
            rc = flag ? flag(p->f900, &v, user) : 1;
            g->f900 = rc == 0 && v ? 1 : 0;
        } else {
            g->f900 = 0;
        }
        v = 0;
        rc = flag ? flag(p->f531, &v, user) : 1;
        g->f531 = rc == 0 && v ? 1 : 0;
        if (!g->f900 && !g->f531) g->t_off += dt > 0.0 ? dt : 0.0;
        if (g->g && g->t_off >= HT_GW_GATE_S - 1.0e-9) {
            g->g = 0;
            g->event = -1;
            ++g->closes;
            g->close_map = r->map;
        }
    }
    r->gate = g->g;
    if (!g->g) {
        r->ht = 0;
        r->rain = r->m36 || r->test;
    }
}

/* ---- 1.1.0: the m36 item gate (HTGW-M36I-1; ItemHeldFlag_20261127\PLUGIN_SPEC_JA.txt) ---- */
void ht_gw_m36_gate_apply(const HtGwM36Gate* g, HtGwRain* r, HtGwFlagFn flag, void* user) {
    if (!g || !g->on || !r->have_block || r->map != HT_GW_SLOT_M36) return;
    r->held = read_flag(flag, user, HT_GW_FLAG_ITEM_HELD, &r->held_rc); /* a missing block counts 0: dry */
    r->m36_src = g->src;
    if (g->src == HT_GW_RAIN_SRC_FOFF) {
        r->f_off = read_flag(flag, user, HT_GW_FLAG_F_OFF, &r->f_off_rc);
        r->rain_ok = !r->f_off;
    } else {
        r->rain_ok = g->rain_on ? 1 : 0;
    }
    r->m36 = r->m36_storm == 1 && r->held == 1 && r->rain_ok == 1;
    r->rain = r->ht || r->m36 || r->test;
}

int ht_gw_gate_text(const HtGwGate* g, const HtGwRain* r, char* out, int n) {
    int k;
    const char* mn = r->map >= 0 && r->map < HT_GW_RAIN_MAPS ? HT_GW_RAIN_MAP[r->map].name : "-";
    if (n <= 0) return 0;
    if (r->map >= 0 && r->map < HT_GW_RAIN_MAPS && g->event < 0) {
        const HtGwRainMap* m = &HT_GW_RAIN_MAP[r->map];
        const HtGwRainProbe* p = &HT_GW_RAIN_PROBE[r->map];
        char xs[40];
        if (m->x) snprintf(xs, sizeof xs, ", X %u=%d", m->x, r->x);
        else xs[0] = 0;
        k = snprintf(out, (size_t)n, "rain off at %s - S %u=%d%s but no RAIN SpEffect (%d/%d/%d) and flags %u=%d, %u=%d for %.1f s: "
                     "the rain item 198612 is put away (HT keeps S until the next load); the map meters dry from now",
                     mn, m->s, r->s, xs, (int)p->sp[0], (int)p->sp[1], (int)p->sp[2], p->f900, g->f900 == 1, p->f531, g->f531 == 1,
                     g->t_off);
    } else if (g->event > 0) {
        if (g->why && !strcmp(g->why, "RAIN SpEffect"))
            k = snprintf(out, (size_t)n, "rain back at %s (RAIN SpEffect %d: the item is carried again)", mn, (int)g->sp_id);
        else
            k = snprintf(out, (size_t)n, "open again at %s (%s)", mn, g->why ? g->why : "-");
    } else {
        k = snprintf(out, (size_t)n, "%s at %s", g->g ? "open" : "closed", mn);
    }
    return k < 0 ? 0 : (k < n ? k : n - 1);
}

static int put(char* out, int n, int at, const char* fmt, unsigned id, int a, int b) {
    int k;
    char va[8], vb[8];
    if (at >= n) return at;
    snprintf(va, sizeof va, "%s", a == HT_GW_TERM_NONE ? "-" : a ? "1" : "0");
    snprintf(vb, sizeof vb, "%s", b == HT_GW_TERM_NONE ? "-" : b ? "1" : "0");
    k = snprintf(out + at, (size_t)(n - at), fmt, at ? ", " : "", id, va, vb);
    return k < 0 ? at : (at + k < n ? at + k : n - 1);
}

int ht_gw_rain_diff(const HtGwRain* a, const HtGwRain* b, char* out, int n) {
    int at = 0;
    if (n <= 0) return 0;
    out[0] = 0;
    if (a->have_block != b->have_block || (a->block >> 16) != (b->block >> 16)) { /* (A,B) only: the sub bytes are ignored */
        char fa[16], fb[16];
        int k;
        if (a->have_block) snprintf(fa, sizeof fa, "0x%08x", a->block); else snprintf(fa, sizeof fa, "none");
        if (b->have_block) snprintf(fb, sizeof fb, "0x%08x", b->block); else snprintf(fb, sizeof fb, "none");
        k = snprintf(out, (size_t)n, "block %s -> %s", fa, fb);
        at = k < 0 ? 0 : (k < n ? k : n - 1);
    }
    /* flag terms are compared only within the same map, else they are new reads */
    if (a->map == b->map && b->map >= 0 && b->map < HT_GW_RAIN_MAPS) {
        if (a->s != b->s) at = put(out, n, at, "%sS %u %s->%s", HT_GW_RAIN_MAP[b->map].s, a->s, b->s);
        if (a->x != b->x) at = put(out, n, at, "%sX %u %s->%s", HT_GW_RAIN_MAP[b->map].x, a->x, b->x);
        /* item gate: only when it changes here (never while the item is carried) */
        if (a->gate != b->gate && a->gate != HT_GW_TERM_NONE && b->gate != HT_GW_TERM_NONE)
            at = put(out, n, at, "%sitem gate%.0u %s->%s", 0u, a->gate, b->gate);
    } else if (a->map == b->map && b->map == HT_GW_SLOT_M36) {
        if (a->hg_on != b->hg_on) at = put(out, n, at, "%sflag %u %s->%s", HT_GW_FLAG_HG_ON, a->hg_on, b->hg_on);
        if (a->hg_clear != b->hg_clear) at = put(out, n, at, "%sflag %u %s->%s", HT_GW_FLAG_HG_CLEAR, a->hg_clear, b->hg_clear);
        if (a->kos_clear != b->kos_clear) at = put(out, n, at, "%sflag %u %s->%s", HT_GW_FLAG_KOS_CLEAR, a->kos_clear, b->kos_clear);
        /* 1.1.0: the m36 gate's reads */
        if (a->held != b->held) at = put(out, n, at, "%sflag %u %s->%s", HT_GW_FLAG_ITEM_HELD, a->held, b->held);
        if (a->f_off != b->f_off) at = put(out, n, at, "%sflag %u %s->%s", HT_GW_FLAG_F_OFF, a->f_off, b->f_off);
        if (a->rain_ok != b->rain_ok && b->m36_src == HT_GW_RAIN_SRC_OWN && a->rain_ok != HT_GW_TERM_NONE && b->rain_ok != HT_GW_TERM_NONE)
            at = put(out, n, at, "%sRain row%.0u %s->%s", 0u, a->rain_ok, b->rain_ok);
    }
    if (a->stone != b->stone) at = put(out, n, at, "%sstone SpEffect %u %s->%s", (unsigned)HT_GW_SPEFFECT_STONE, a->stone, b->stone);
    return at;
}

int ht_gw_rain_terms(const HtGwRain* r, char* out, int n) {
    int k;
    char ht[128], m36[200];
    if (r->map >= 0 && r->map < HT_GW_RAIN_MAPS) {
        const HtGwRainMap* m = &HT_GW_RAIN_MAP[r->map];
        char xs[64];
        if (m->x)
            snprintf(xs, sizeof xs, "X %u=%d%s%s", m->x, r->x, r->x_rc ? "(missing)" : "",
                     r->m32_x_stop ? " indoor floor: no rain" : ""); /* 1.1.0: m32's X */
        else
            snprintf(xs, sizeof xs, "X -");
        snprintf(ht, sizeof ht, "HT %d (S %u=%d%s, %s%s)", r->ht, m->s, r->s, r->s_rc ? "(missing)" : "", xs,
                 r->gate == 0 ? ", item away" : ""); /* 0.5.8.8 / e017: the item gate holds the term at 0 */
    } else {
        snprintf(ht, sizeof ht, "HT -");
    }
    if (r->map == HT_GW_SLOT_M36) {
        char gs[96];
        gs[0] = 0;
        if (r->m36_src != HT_GW_TERM_NONE) { /* 1.1.0: the m36 gate ran: storm, item, rain */
            if (r->m36_src == HT_GW_RAIN_SRC_FOFF)
                snprintf(gs, sizeof gs, "; storm %d, item %u=%d%s, %u=%d%s", r->m36_storm, HT_GW_FLAG_ITEM_HELD, r->held,
                         r->held_rc ? "(missing)" : "", HT_GW_FLAG_F_OFF, r->f_off, r->f_off_rc ? "(missing)" : "");
            else
                snprintf(gs, sizeof gs, "; storm %d, item %u=%d%s, Rain %s", r->m36_storm, HT_GW_FLAG_ITEM_HELD, r->held,
                         r->held_rc ? "(missing)" : "", r->rain_ok ? "On" : "Off");
        }
        if (r->hg_on == 1)
            snprintf(m36, sizeof m36, "m36 %d (9811=1, 9812=%d%s%s)", r->m36, r->hg_clear, r->hg_clear_rc ? "(missing)" : "", gs);
        else
            snprintf(m36, sizeof m36, "m36 %d (9811=0%s, 13601803=%d%s%s)", r->m36, r->hg_on_rc ? "(missing)" : "", r->kos_clear,
                     r->kos_clear_rc ? "(missing)" : "", gs);
    } else {
        snprintf(m36, sizeof m36, "m36 -");
    }
    k = snprintf(out, (size_t)n, "%s, %s, stone %d", ht, m36, r->stone);
    return k < 0 ? 0 : k;
}
