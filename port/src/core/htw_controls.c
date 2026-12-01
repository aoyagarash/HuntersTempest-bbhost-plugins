#define WIN32_LEAN_AND_MEAN /* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Hunter's Tempest port (version.dll) */
#include <windows.h>
#include "htw_controls.h"
#include "../ht/ht_gw_puddle.h"
#include "htw_geometry.h"
static int lc(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int eq_lc(const char* a, const char* b)
{
    while (*a && *b && lc((unsigned char)*a) == lc((unsigned char)*b)) { a++; b++; }
    return !*a && !*b;
}

int ht16_key_code(const char* s)
{
    static const struct { const char* n; int vk; } K[] = {
        {"home", VK_HOME}, {"end", VK_END}, {"insert", VK_INSERT}, {"ins", VK_INSERT}, {"pageup", VK_PRIOR}, {"pgup", VK_PRIOR},
        {"pagedown", VK_NEXT}, {"pgdn", VK_NEXT}, {"pause", VK_PAUSE}, {"scrolllock", VK_SCROLL}, {"tab", VK_TAB},
        {"backspace", VK_BACK}, {"delete", VK_DELETE}, {"del", VK_DELETE}, {"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT},
        {"right", VK_RIGHT}, {"space", VK_SPACE}, {"enter", VK_RETURN}, {"escape", VK_ESCAPE}, {"esc", VK_ESCAPE},
        {"capslock", VK_CAPITAL}, {"numlock", VK_NUMLOCK}, {"apps", VK_APPS}, {"menu", VK_APPS}};
    int i, n = 0;
    if (!s) return -1;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s || eq_lc(s, "none") || eq_lc(s, "off")) return 0;
    for (i = 0; i < (int)(sizeof K / sizeof K[0]); i++)
        if (eq_lc(s, K[i].n)) return K[i].vk;
    if ((s[0] == 'f' || s[0] == 'F') && s[1] >= '1' && s[1] <= '9') {
        n = s[1] - '0';
        if (s[2] >= '0' && s[2] <= '9' && !s[3]) n = n * 10 + (s[2] - '0');
        else if (s[2]) n = 0;
        if (n >= 1 && n <= 24) return VK_F1 + n - 1;
        return -1;
    }
    if (!s[1] && ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))) return lc((unsigned char)s[0]) - 32;
    if (!s[1] && s[0] >= '0' && s[0] <= '9') return s[0];
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && s[2]) {
        for (i = 2, n = 0; s[i]; i++) {
            int c = lc((unsigned char)s[i]);
            if (c >= '0' && c <= '9') n = n * 16 + (c - '0');
            else if (c >= 'a' && c <= 'f') n = n * 16 + (c - 'a' + 10);
            else return -1;
            if (n > 0xFE) return -1;
        }
        return n >= 1 ? n : -1;
    }
    return -1;
}

void ht16_set_wetness(HtWetCfg *cfg,int value) {
    if (!cfg || value<0 || value>=HTW_LOOKS) return;
    cfg->look=value;
    cfg->timing=(value==HTW_LOOK_AUTO_FAST)?HTW_TIMING_AUTO_FAST:HTW_TIMING_AUTO;
    cfg->etiming=cfg->timing;
}
int ht16_key_row(int vk,unsigned modifiers,int playing,int down_edge,int keys_enabled) {
    if(!playing || !down_edge || !keys_enabled || vk<0x75 || vk>0x77 || (modifiers&~3u))return HT16_NONE;
    static const int rows[2][3]={{HT16_VIEW,HT16_RAIN,HT16_GROUND},{HT16_FILM,HT16_POOL,HT16_AMOUNT}};
    return rows[modifiers!=0][vk-0x75];
}
/* r4: Lantern = ht16_key_row as it was; shadPS4 = the digits 6 / 7 / 8 mapped onto F6 / F7 / F8's rows (the same rules) */
int ht16_key_row_host(int vk,unsigned modifiers,int lantern,int playing,int down_edge,int keys_enabled) {
    if(lantern)return ht16_key_row(vk,modifiers,playing,down_edge,keys_enabled);
    if(vk<HT16_VK_DIGIT6 || vk>HT16_VK_DIGIT6+2)return HT16_NONE;
    return ht16_key_row(0x75+(vk-HT16_VK_DIGIT6),modifiers,playing,down_edge,keys_enabled);
}
unsigned ht16_geometry_flags(const HtWetCfg *cfg){
    if(!cfg)return 0u;
    return (cfg->surface1?HT16_SURFACE:0u)|(cfg->surface1_focus?HT16_FOCUS:0u)|
           (cfg->upper_cathedral?HT16_UPPER:0u)|(cfg->m35_geometry?HT16_M35:0u);
}
int ht16_apply_key_row(HtWetCfg *cfg,int row) {
    if(!cfg)return 0;
    switch(row){
    case HT16_VIEW:cfg->view=cfg->view==HTW_VIEW_MASK?HTW_VIEW_WET:HTW_VIEW_MASK;break;
    case HT16_RAIN:ht16_set_rain(cfg,cfg->rain_off);break;
    case HT16_GROUND:cfg->gw_on=!cfg->gw_on;break;
    case HT16_FILM:cfg->film=(cfg->film+1)%HT_GW_FILMS;break;
    case HT16_POOL:cfg->pgloss=(cfg->pgloss+1)%HT_GW_PGLOSSES;break;
    case HT16_AMOUNT:cfg->amount=(cfg->amount+1)%HT_GW_AMOUNTS;break;
    default:return 0;
    }
    return 1;
}
void ht16_set_rain(HtWetCfg *cfg,int on) {
    if (cfg) cfg->rain_off=!on;
}
int ht16_rain_shortcut(HtWetCfg *cfg,int vk,int down,int repeat,int focused) {
    if (!cfg || !focused || !down || repeat || !cfg->key_rain || cfg->key_rain!=vk) return 0;
    ht16_set_rain(cfg,cfg->rain_off);
    return 1;
}

