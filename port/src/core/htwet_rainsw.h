/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_rainsw.h - w015L HTR-OFF: the HT rain switch (RainOffSetting 11-26, design D2). Worker thread only.
 * want = rain Off (INI rain, the window's Rain row). Every 100 ms game step (so also at once after every world load):
 *   read F_OFF 70009960; when it differs from want, write it (game_flag_set_reserved: the only write of the DLL, 1 byte, HT-reserved
 *   bits only); while want is 1, set the heartbeat H 70009968 whenever HT's watchdog 19326513 cleared it (the watchdog clears F_OFF
 *   when H stays 0 for 3 s: no DLL = HT rain back). The worker's stop writes F_OFF 0 once when this run wrote 1. One writer thread. */
#pragma once
#include <stdint.h>

enum { RS_IDLE = 0, RS_NOREAD, RS_NOGAME, RS_NOSAVE, RS_UNREAD, RS_OK, RS_REFUSED };
typedef struct HtRainSw {
    int state;      /* RS_* of the last step (-1 none yet) */
    int why;        /* GFS_* of the last refusal */
    int logged_why;
    int last_want;  /* -1 none yet */
    int cur;        /* F_OFF as last read (-1 unknown) */
    int set1;       /* this run wrote F_OFF = 1 at least once */
    uint32_t w_off, w_on, hb, reapply, refusals, steps;
} HtRainSw;

/* want: 1 = rain Off; read_memory: the INI key; game_ok: game_read gave GAME_OK with flags_ok; world_load: this step is a world load */
void rsw_step(HtRainSw* s, int want, int read_memory, int game_ok, int world_load);
/* the worker's stop: the summary line and F_OFF 0 once when this run wrote 1 */
void rsw_release(HtRainSw* s, int read_memory);
/* the window's status text (UTF-8) */
void rsw_text(const HtRainSw* s, int want, char* o, int n);
