/* SPDX-License-Identifier: GPL-3.0-or-later | Copyright (C) 2026 Aoyagarash | Values for ground and enemy Status pages, in their published bbhost order. */
#include "../ht/ht_gw_puddle.h"
#include "../ht/ht_gw_wall.h"
#include "../ht/ht_gw_extra.h"
#include "../ht/ht_gw_sheen.h"
static void ui_status(const HtGameRead* gr, const HtWetStatus* st)
{
    char line[HTUI_LINES][200]={{0}};
    const char *values[HTUI_LINES];
    const char *map=gr->have_block?ht_gw_slot_name(ht_gw_slot_of(gr->block)):"-";
    HtDryStatus dry;
    htd_status(&dry);
#define VALUE(i,...) _snprintf_s(line[i],sizeof line[i],_TRUNCATE,__VA_ARGS__)
    VALUE(0,"%s | rain %d, W %.2f, P %.2f",map,st->rain.rain,st->W,st->P);
    VALUE(1,"%s, %s",map,HTW_LOOK_NAMES[g_wcfg.look]);
    VALUE(2,"HT %d / m36 %d / test %d",st->rain.ht,st->rain.m36,st->rain.test);
    VALUE(3,"%s, T %.2f, %s, %s",HT_GW_PLOOK_NAMES[g_wcfg.plook],g_wd.wet.T,HT_GW_POOL_NAMES[g_wcfg.pool],HT_GW_DARK_NAMES[g_wcfg.dark]);
    VALUE(4,"%s, W %.2f",HT_GW_WALLS_NAMES[g_wcfg.walls],st->Ww);
    VALUE(5,"%s / %s, sheen %s",HT_GW_FDARK_NAMES[g_wcfg.fdark],HT_GW_PGLOSS_NAMES[g_wcfg.pgloss],HT_GW_SHEEN_NAMES[g_wcfg.sheen]);
    VALUE(6,"%s, rip %s, down %s",HT_GW_AREA_NAMES[g_wcfg.area],HT_GW_RIPPLES_NAMES[g_wcfg.ripples],HT_GW_DOWN_NAMES[g_wcfg.down]);
    VALUE(7,"%s, %s",HT_GW_PSLOPE_NAMES[g_wcfg.pslope],HT_GW_SNORMAL_NAMES[g_wcfg.snormal]);
    warp_text(st,line[8],sizeof line[8]);
    rain_switch_text(line[9],sizeof line[9]);
    VALUE(10,"%s",htl_mode()?(g_wcfg.keys_f6_f8?"F6 View, F7 Rain, F8 Ground; Shift+F6..F8":"Off (row Keys)")
                            :(g_wcfg.keys_f6_f8?"6 View, 7 Rain, 8 Ground; Shift+6..8":"Off (row Keys)")); /* r4: shadPS4's digits (r3 "Menu only") */
    VALUE(11,"ready %ld / %ld, refused %ld",g_n_patched,g_n_floor,g_n_refused+g_n_drv_refused);
    if(g_n_refused+g_n_drv_refused>0){ /* port_nvidia_fix F6: + the main refusal class */
        const size_t l=strlen(line[11]);
        _snprintf_s(line[11]+l,sizeof line[11]-l,_TRUNCATE," (%s)",ref_main(g_rc_floor));
    }
    VALUE(12,"%s, rain %d, W %.2f",map,st->rain.rain,g_ews.W);
    VALUE(13,"%s, %s",map,HTW_TIMING_NAMES[g_wcfg.etiming]);
    VALUE(14,"%u / %u",st->boxes,st->in_range);
    if(gr->have_pos) {
        int inside=0;
        for(unsigned j=0;j<g_wd.h.box_count && j<HT_GW_MAX_BOXES;++j){
            const float *a=(const float*)&g_wd.box[j];
            float x=gr->pos[0]-a[0],y=gr->pos[1]-a[1],z=gr->pos[2]-a[2];
            float u=a[3]*x-a[7]*z,v=a[7]*x+a[3]*z;
            if(fabsf(u)<=fabsf(a[4]) && fabsf(y)<=a[5] && fabsf(v)<=a[6])inside|=(a[4]<0?2:1);
        }
        VALUE(15,"%s",inside==1?"in an HT box":"outside");
    } else VALUE(15,"-");
    VALUE(16,"ready %ld / %ld, refused %ld",g_n_epatched,g_n_enemy,g_n_erefused);
    if(g_n_erefused>0){ /* port_nvidia_fix F6 */
        const size_t l=strlen(line[16]);
        _snprintf_s(line[16]+l,sizeof line[16]-l,_TRUNCATE," (%s)",ref_main(g_rc_enemy));
    }
    h1_state_text(line[17],sizeof line[17]);
    VALUE(18,"%s, HT weather %s",g_wcfg.mm?"On":"Off",st->mm_ht?"rain":"dry");
    VALUE(19,"%s, %u sent, up to 64",g_wcfg.ibox?"On":"Off",g_eib[0]);
    warp_text(st,line[20],sizeof line[20]);
    VALUE(21,"%s, %u here, %u records",g_dry_start?"On":"Off",dry.here,dry.count);
    VALUE(22,"%s, %d files, window %u",g_shs.map[0]?g_shs.map:"-",g_shs.files,g_shs.seq);
    VALUE(23,"%s",g_tint_reason?"By reason":"Dry white, wet cyan");
#undef VALUE
    for(int i=0;i<HTUI_LINES;++i)values[i]=line[i];
    htui_publish_status(values,HTUI_LINES);
    {   /* r3: the "Wet boxes" row (fix5 wb_status), published only when the row exists */
        HtWbStatus wbs;
        htwb_status(&wbs);
        if(wbs.row){ char wl[200]; htwb_status_text(wl,sizeof wl); htui_publish_wb(wl); }
    }
}
