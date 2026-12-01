/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | ht_ew_player.c - ht_enemy_wet_debug 0.5.0 (e005, option B): the player's paint images (the path: ht_ew_player.h). C17. */
#include "ht_ew_player.h"

#include <string.h>

uint64_t ht_ew_tsharp_base(const uint32_t t[8]) { return ((((uint64_t)(t[1] & 0xffu)) << 32) | (uint64_t)t[0]) << 8; }
uint32_t ht_ew_tsharp_width(const uint32_t t[8]) { return (t[2] & 0x3fffu) + 1u; }
uint32_t ht_ew_tsharp_height(const uint32_t t[8]) { return ((t[2] >> 14) & 0x3fffu) + 1u; }

static uint64_t u64_at(const unsigned char* b, size_t off) {
    uint64_t v;
    memcpy(&v, b + off, 8);
    return v;
}
static uint32_t u32_at(const unsigned char* b, size_t off) {
    uint32_t v;
    memcpy(&v, b + off, 4);
    return v;
}

unsigned ht_ew_player_walk(const HtEwPlCfg* cfg, uint64_t ins, HtEwReadFn rd, void* user, HtEwPlEntry* out, HtEwPlStat* st) {
    unsigned char slots[8 * HT_EW_PL_SLOTS];
    uint64_t parts = 0;
    unsigned n = 0, s;
    memset(st, 0, sizeof(*st));
    if (!ins || rd(ins + 0x4d0u, &parts, 8, user) != 0 || !parts) {
        st->no_parts = 1;
        return 0;
    }
    st->parts = parts;
    if (rd(parts + 0x1a8u, slots, sizeof slots, user) != 0) {
        st->no_parts = 1;
        return 0;
    }
    for (s = 0; s < HT_EW_PL_SLOTS; ++s) {
        unsigned char hb[0x18], sb[0x68];
        uint64_t h = u64_at(slots, 8u * s), set;
        uint32_t width;
        int g;
        if (!h) continue;
        ++st->holders;
        if (rd(h, hb, sizeof hb, user) != 0 || u64_at(hb, 0) != cfg->vt_holder) {
            ++st->bad_holder;
            continue;
        }
        set = u64_at(hb, 0x10);
        if (!set || rd(set, sb, sizeof sb, user) != 0 || u64_at(sb, 0) != cfg->vt_set) {
            ++st->bad_set;
            continue;
        }
        if (sb[0x50] == 0) {
            ++st->not_made;
            continue;
        }
        width = u32_at(sb, 0x60);
        if (width <= 1u) {
            ++st->bad_width;
            continue;
        }
        for (g = 0; g < 2; ++g) {
            unsigned char tb[0x50], vb[0x30];
            uint32_t t[8];
            uint64_t copy = u64_at(sb, g ? 0x10 : 0x08), srv, base;
            unsigned k;
            int dup = 0;
            if (!copy) continue;
            ++st->copies;
            if (rd(copy, tb, sizeof tb, user) != 0 || u64_at(tb, 0) != cfg->vt_copy) {
                ++st->bad_copy;
                continue;
            }
            srv = u64_at(tb, 0x48);
            if (!srv || rd(srv, vb, sizeof vb, user) != 0 || u64_at(vb, 0) != cfg->vt_srv) {
                ++st->bad_srv;
                continue;
            }
            memcpy(t, vb + 0x10, sizeof t);
            base = ht_ew_tsharp_base(t);
            if (!base || ht_ew_tsharp_width(t) <= 1u || ht_ew_tsharp_width(t) != width) {
                ++st->bad_tsharp;
                continue;
            }
            for (k = 0; k < n; ++k)
                if (out[k].base == base) dup = 1;
            if (dup) {
                ++st->dup;
                continue;
            }
            if (n >= HT_EW_PL_KEEP) {
                ++st->over;
                continue;
            }
            out[n].w0 = t[0];
            out[n].w1 = t[1];
            out[n].base = base;
            out[n].width = ht_ew_tsharp_width(t);
            out[n].height = ht_ew_tsharp_height(t);
            out[n].slot = (uint8_t)s;
            out[n].gloss = (uint8_t)g;
            ++n;
        }
    }
    return n;
}
