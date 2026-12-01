#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#define NT_DELAY 3.0
static inline int ht_notice_due(double now, int pending, double* since)
{
    if (pending <= 0) {
        *since = -1.0;
        return 0;
    }
    if (*since < 0.0) *since = now;
    return now - *since > NT_DELAY;
}
