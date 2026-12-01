#define WIN32_LEAN_AND_MEAN /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include <windows.h>
#include <string.h>
#include "ht20_frame.h"
/* Both settings are published by the worker, then copied before the new slot becomes visible. */
static volatile LONG options = 3;
void ht20_options(int plants_on,int room_edge_smooth)
{
    InterlockedExchange(&options, (!!plants_on) | ((!!room_edge_smooth) << 1));
}
int ht20_frame_write(void *slot,size_t bytes)
{
    unsigned char *s = slot;
    LONG v;
    float rule, plants_off;
    if (!s || bytes < 131072u) return 0;
    v = InterlockedCompareExchange(&options,0,0);
    rule = (v & 2) ? 1.f : 0.f;
    plants_off = (v & 1) ? 0.f : 1.f;
    memcpy(s + 4432u + 8u, &rule, sizeof rule);
    memcpy(s + 65536u + 60064u, &plants_off, sizeof plants_off);
    return 1;
}
