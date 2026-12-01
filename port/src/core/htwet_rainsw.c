/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_rainsw.c - w015L HTR-OFF: the HT rain switch (see htwet_rainsw.h). Worker thread only; its only write is
 * game_flag_set_reserved (htwet_game.c: HT-reserved flags 70009960..70009991, 1 byte after VirtualQuery). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "htwet_layer.h"
#include "htwet_log.h"
#include "htwet_rainsw.h"

static const char* gfs_text(int rc)
{
    switch (rc) {
    case GFS_RANGE: return "not an HT-reserved flag";
    case GFS_NOGAME: return "no game state";
    case GFS_NOBLOCK: return "flag block 70009 missing (title screen / loading)";
    case GFS_UNREADABLE: return "flag unreadable";
    case GFS_PAGE: return "the page is not committed read-write (nothing written)";
    case GFS_WRITE: return "WriteProcessMemory failed";
    case GFS_VERIFY: return "the read-back differs";
    default: return "ok";
    }
}
static const char* const kRs[7] = {"idle", "read_memory=0: the switch cannot write (rain stays as HT decides)", "waiting for the game (eboot / flag manager)",
                                   "waiting for the save (flag block 70009 missing)", "F_OFF unreadable", "ok", "write refused"};

void rsw_step(HtRainSw* s, int want, int read_memory, int game_ok, int world_load)
{
    int st, cur = 0, rc, w;
    want = want ? 1 : 0;
    s->steps++;
    if (want != s->last_want) {
        if (s->steps > 1 || want)
            htlog_printf("[rain] switch -> %s (rain = %s): F_OFF 70009960 goes to %d", want ? "Off" : "On", want ? "Off" : "On", want);
        s->last_want = want;
        s->state = -1; /* log the state again */
    }
    if (!read_memory) st = RS_NOREAD;
    else if (!game_ok) st = RS_NOGAME;
    else {
        rc = game_flag_sw(HT_FLAG_F_OFF, &cur);
        if (rc == 1) st = RS_NOSAVE;
        else if (rc != 0) st = RS_UNREAD;
        else {
            st = RS_OK;
            if (cur != want) {
                w = game_flag_set_reserved(HT_FLAG_F_OFF, want);
                if (w == GFS_WRITTEN) {
                    if (want) { s->w_off++; s->set1 = 1; } else s->w_on++;
                    if (world_load) s->reapply++;
                    htlog_printf("[rain] F_OFF 70009960 = %d written (was %d)%s: %s", want, cur, world_load ? " right after a world load" : "",
                                 want ? "HT rain off (as if item 198612 were put away; the item stays)" : "HT rain as before (On)");
                    cur = want;
                } else if (w != GFS_SAME) {
                    st = RS_REFUSED;
                    s->why = w;
                    s->refusals++;
                }
            }
            if (want && st == RS_OK) { /* the heartbeat for HT's watchdog */
                int h = 1;
                if (game_flag_sw(HT_FLAG_HB, &h) == 0 && !h) {
                    w = game_flag_set_reserved(HT_FLAG_HB, 1);
                    if (w == GFS_WRITTEN) {
                        if (!s->hb++) htlog_printf("[rain] heartbeat 70009968 = 1 written (first; HT's watchdog clears it every 3 s while F_OFF = 1)");
                    } else if (w != GFS_SAME) {
                        st = RS_REFUSED;
                        s->why = w;
                        s->refusals++;
                    }
                }
            }
        }
        s->cur = rc == 0 ? cur : -1;
    }
    if (st != RS_OK && st != RS_REFUSED) s->cur = -1;
    if ((st != s->state || (st == RS_REFUSED && s->why != s->logged_why)) && (want || s->state == RS_REFUSED || st == RS_REFUSED)) {
        htlog_printf("[rain] switch %s: %s%s%s", want ? "Off" : "On", kRs[st], st == RS_REFUSED ? ": " : "", st == RS_REFUSED ? gfs_text(s->why) : "");
        s->logged_why = st == RS_REFUSED ? s->why : 0;
    }
    s->state = st;
}

void rsw_release(HtRainSw* s, int read_memory)
{
    int cur = 0, w;
    if (s->last_want == 1 || s->w_off || s->w_on || s->refusals) {
        uint32_t r = 0, f = 0, n = 0;
        game_sw_counters(&r, &f, &n);
        htlog_printf("[rain] summary: F_OFF written Off %u / On %u (right after a world load %u), heartbeats %u, refusals %u | switch reads %u "
                     "failed %u, bytes written %u", s->w_off, s->w_on, s->reapply, s->hb, s->refusals, r, f, n);
    }
    if (!s->set1 || !read_memory) return;
    if (game_flag_sw(HT_FLAG_F_OFF, &cur) != 0) {
        htlog_printf("[rain] stop: F_OFF not readable now (HT's watchdog clears it 3 s after the heartbeat stops)");
        return;
    }
    if (!cur) return;
    w = game_flag_set_reserved(HT_FLAG_F_OFF, 0);
    if (w == GFS_WRITTEN) { s->w_on++; s->set1 = 0; }
    htlog_printf("[rain] stop: F_OFF 70009960 = 0 %s", w == GFS_WRITTEN ? "written (HT rain as before without this DLL)" : gfs_text(w));
}

void rsw_text(const HtRainSw* s, int want, char* o, int n)
{
    if (!want) _snprintf_s(o, (size_t)n, _TRUNCATE, "雨の設定 On");
    else if (s->state == RS_OK) _snprintf_s(o, (size_t)n, _TRUNCATE, "雨の設定 Off（HT の雨を止めています）");
    else if (s->state == RS_NOSAVE || s->state == RS_NOGAME || s->state < 0 || s->state == RS_IDLE) _snprintf_s(o, (size_t)n, _TRUNCATE, "雨の設定 Off（セーブの読み込み待ち）");
    else if (s->state == RS_NOREAD) _snprintf_s(o, (size_t)n, _TRUNCATE, "雨の設定 Off（read_memory=0 のため効きません）");
    else _snprintf_s(o, (size_t)n, _TRUNCATE, "雨の設定 Off（書けません。ログを見てください）");
}
