#pragma once /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
/* Bits 0/1: left/right Shift; 2/3: Ctrl; 4/5: Alt; all others reserved. */
enum {HT16_NONE,HT16_VIEW,HT16_RAIN,HT16_GROUND,HT16_FILM,HT16_POOL,HT16_AMOUNT};
#include "htwet_wet.h"
int ht16_key_code(const char *name);
void ht16_set_wetness(HtWetCfg *cfg,int value);
void ht16_set_rain(HtWetCfg *cfg,int on);
/* The host supplies a focused-window key event. Repeats never toggle a setting. */
int ht16_rain_shortcut(HtWetCfg *cfg,int vk,int down,int repeat,int focused);
int ht16_key_row(int vk,unsigned modifiers,int playing,int down_edge,int keys_enabled);
/* r4: the key rows by host. lantern != 0: F6 / F7 / F8 = ht16_key_row (unchanged); lantern == 0 (shadPS4): the top-row digits
 * 6 / 7 / 8 (VK 0x36-0x38, not the keypad) with the same rows and modifier rules (none -> View / Rain / Ground wet, Shift either side
 * or both -> Film gloss / Pool gloss / Puddle amount, any Ctrl or Alt -> none). HT16_VK_FIRST(lantern) = the host's first key. */
#define HT16_VK_DIGIT6 0x36
#define HT16_VK_FIRST(lantern) ((lantern) ? 0x75 : HT16_VK_DIGIT6)
int ht16_key_row_host(int vk,unsigned modifiers,int lantern,int playing,int down_edge,int keys_enabled);
int ht16_apply_key_row(HtWetCfg *cfg,int row);
unsigned ht16_geometry_flags(const HtWetCfg *cfg);
