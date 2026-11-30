/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Returns the shelter geometry HLSL text.
 */
#include "ht_gw_receiver.h"
#include "ht_geometry_gpu.h"
const char *ht_receiver_hlsl(void){return ht_geometry_shader();}
