/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Shelter geometry GPU buffer (see ht_geometry_gpu.c).
 */
#pragma once
#include "bbhost_plugin.h"
#include <stdint.h>
int ht_geometry_read(const char *shelter_dir,unsigned flags);
void ht_geometry_render(const BbRenderCall *call,void *user);
uint64_t ht_geometry_address(void);
void ht_geometry_configure_log(const BbHostApi *api);
void ht_geometry_log_detail(int on);
const char *ht_geometry_shader(void);
