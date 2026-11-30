/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Binary tint debug view pieces.
 */
#ifndef HT_EW_TB_H
#define HT_EW_TB_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HT_EW_TB_ID "HTEW-TB-1"
/* the text with T1 and T2 in (malloc'd), or NULL with why (the caller keeps its text) */
char* ht_ew_tb_ps(const char* text, char* why, size_t why_n);
char* ht_ew_tb_ps_strip(const char* text);
/* the pieces and their anchors (tests): 0 T1's anchor, 1 T1, 2 T2's anchor, 3 T2; NULL beyond */
const char* ht_ew_tb_piece(int k);
#ifdef __cplusplus
}
#endif
#endif
