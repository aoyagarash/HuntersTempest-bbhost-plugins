/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Extra geometry patch for map m35 (fragment shader text edit).
 */
#pragma once
/* Replaces an allocated, nul-terminated ground/enemy fragment shader on success.
 * Called after the ordinary patch passes so their anchors and rendering stay intact. */
int ht35_patch(char **text, int enemy);
