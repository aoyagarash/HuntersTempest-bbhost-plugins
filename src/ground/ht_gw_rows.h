/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 Aoyagarash
 * Hunter's Tempest bbhost plugins - Config parsers for the Room edge and Incidence rows, shared by both plugins.
 */
#ifndef HT_GW_ROWS_H
#define HT_GW_ROWS_H
#ifdef __cplusplus
extern "C" {
#endif
#define HT_GW_ROWS_EDGE_SMOOTH 0 /* the ground's g_sh_edge: 0 Smooth (own-cell rule strength 1), 1 Off (0) */
#define HT_GW_ROWS_EDGE_OFF 1
/* the Room edge row's value (key shelter_edge): 0 Smooth, 1 Off; def for anything else (NULL too) */
int ht_gw_rows_edge(const char* v, int def);
/* the Incidence 15 row's value (key incidence30): 1 On, 0 Off; def for anything else (NULL too) */
int ht_gw_rows_i30(const char* v, int def);
int ht_gw_rows_gw(const char* v, int def);
/* the ground's choice_of / same_word, for the tests: index of v in names (case-insensitive, surrounding spaces / quotes
 * ignored), else -1; 1 when a and b are the same word ignoring case */
int ht_gw_rows_choice(const char* v, const char* const* names, int n);
int ht_gw_rows_same_word(const char* a, const char* b);
#ifdef __cplusplus
}
#endif
#endif
