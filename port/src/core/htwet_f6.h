/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | htwet_f6.h - port_nvidia_fix F6 (2.0.0 NVIDIA / Intel fix): when the one-time "wet shaders do not match this GPU's shader form"
 * notice is due. Pure (no globals), so the unit test forces the condition (tests\ht_units.c).
 * Due when: at least one target module identified, none patched, at least one refused, no background job left, and all of it
 * held for F6_HOLD seconds (a run that refuses one module before its first patch, as can happen on AMD at a load, never shows it). */
#pragma once
#define F6_HOLD 15.0
static __inline int ht_f6_due(double now, long ident, long patched, long refused, int pending, double* since)
{
    if (ident >= 1 && patched == 0 && refused >= 1 && pending == 0) {
        if (*since < 0.0) { *since = now; return 0; }
        return now - *since >= F6_HOLD;
    }
    *since = -1.0;
    return 0;
}
