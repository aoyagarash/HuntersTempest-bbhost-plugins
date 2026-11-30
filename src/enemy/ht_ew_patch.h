/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - The wet-look shader patch for character and object pixel shaders.
 */
#ifndef HT_EW_PATCH_H
#define HT_EW_PATCH_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define HT_EW_PATCH_ID "HTGW-CHR-5"

char* ht_ew_patch(const char* src, size_t n, const char* attr, const char* cb, const char* header, const char* paint, int glow,
                  char* why, size_t why_n);
char* ht_ew_patch_plant(const char* src, size_t n, const char* attr, const char* cb, const char* header, char* why, size_t why_n);
int ht_ew_is_plant_ps(const char* ps);
int ht_ew_bias_var(const char* s, size_t n, const char* cb, char* var, size_t var_n, char* expr, size_t expr_n);

int ht_ew_paint_var(const char* src, size_t n, const char* paint, char* var, size_t var_n, char* why, size_t why_n);

int ht_ew_k_var(const char* src, size_t n, const char* paint, char* kvar, size_t kvar_n, char* why, size_t why_n);

const char* ht_ew_block_body(void);
const char* ht_ew_block_body_e008(void);
const char* ht_ew_e009_piece(int k);
int ht_ew_e009_ok(void);
/* The block's first two lines (marker + include) */
const char* ht_ew_block_head(void);
/* The two lines inserted in main, around the call. */
const char* ht_ew_pre_line(void);
const char* ht_ew_post_line(void);

#define HT_EW_B_ID "HTGW-CHR-3B"
const char* ht_ew_block_body_b(void);
const char* ht_ew_b_piece(int k);
int ht_ew_debug_build(void);
#ifdef __cplusplus
}
#endif
#endif
