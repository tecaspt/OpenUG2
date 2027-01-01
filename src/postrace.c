/* [inferred] Results actions follow the M1 contract, not executable-derived behavior. */
#include "postrace.h"
#include "race_clock.h"
#include "lan.h"
#include "race_rules.h"
#include "race.h"
#include "gui_view.h"
#include "fe_binding.h"
#include "fe_sponsor.h"
#include "pause_menu_layout.h"
#include "fe_worldmap.h"
#include "ugui/ugui_gl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define PR_DNF_RANK_SHIFT 18.0f
struct PostRace {
    UgAssets assets;UgSkin skin;UgGL *gl;UgCanvas canvas;UgCtx ui;
    GvScreen result,menu,family,mapbase,help;FeWorldMap map;GvCarousel view;GuiCarousel carousel;GvEntry entries[6];PostRaceInfo info;
    GuiDialog save_dialog;GvDialog save_view;
    int open,visual,pending,pressed,phase,flow[7],flow_count,flow_at,stats_origin;
    char values[12][64];
    char lap_values[PR_STATS_LAPS][2][64];
    char status[256],place[16],time[32],title[384],bank[32];
    char row_points[RR_MAX_CARS][32],row_places[RR_MAX_CARS][16],row_times[RR_MAX_CARS][32];
    char row_finish[RR_MAX_CARS][32],row_behind[RR_MAX_CARS][32];int time_rows,show_behind;float time_age;
};
static void text(GvScreen *s,const char *name,const char *value) {
    int i=ug_scene_find_name(&s->scene,ug_hash_upper(name));
    if(i>=0)s->scene.nodes[i].text_override=value;
}
/* [inferred] The authored rank column fits one digit; DNF needs leftward room. */
static void rank_label(GvScreen *s,const char *name,const char *value) {
    int i=ug_scene_find_name(&s->scene,ug_hash_upper(name));
    if(i<0)return;
    UgNode *n=&s->scene.nodes[i];n->text_override=value;
    if(!strcmp(value,"DNF"))ug_scene_app_set_world_pos(&s->scene,i,n->we-PR_DNF_RANK_SHIFT,n->wf);
}
void pr_info_stats(PostRaceInfo *info,const PrRaceStats *stats) {
    if(!info)return;
    info->have_top_speed=info->have_average_speed=stats && stats->samples>0;
    info->top_speed_kmh=info->have_top_speed?stats->top_speed_kmh:0;
    info->average_speed_kmh=info->have_average_speed?pr_stats_average(stats):0;
    info->have_best_lap=stats && stats->lap_race && stats->laps>0;
    info->best_lap=info->have_best_lap?stats->best_lap:0;
    info->have_shift_counts=stats && stats->active;
    info->shifts=stats?stats->shifts:0;info->perfect_shifts=stats?stats->perfect_shifts:0;
    info->have_laps_led=stats && stats->active && stats->lap_race;
    info->laps_led=stats?stats->laps_led:0;
    info->lap_count=stats?(unsigned)(stats->laps<PR_STATS_LAPS?stats->laps:PR_STATS_LAPS):0;
    memset(info->lap_seconds,0,sizeof info->lap_seconds);memset(info->lap_place,0,sizeof info->lap_place);
    if(stats){memcpy(info->lap_seconds,stats->lap_seconds,sizeof info->lap_seconds);
        memcpy(info->lap_place,stats->lap_place,sizeof info->lap_place);}
}
int pr_flow(const PostRaceInfo *info,int screens[7]) {
    if(!info || !screens)return 0;
    int n=0;
    screens[n++]=info->have_url_standings?PR_SCREEN_TOURN_RESULTS:PR_SCREEN_RESULTS;
    if(info->network)return n;
    if(info->have_url_standings)screens[n++]=PR_SCREEN_TOURN_STANDINGS;
    /* Career page list, 0x4f3f09-0x4f40ab: results (or round results and standings), the reward of a won
     * event, the menu. Race Stats is reached from the menu only. */
    if(info->career){if(info->reward.available)screens[n++]=PR_SCREEN_REWARD;screens[n++]=PR_SCREEN_MENU;return n;}
    screens[n++]=PR_SCREEN_MENU;return n;
}
int pr_screen(const PostRace *p){return p && p->open?p->phase:-1;}
const PostRaceInfo *pr_info(const PostRace *p){return p?&p->info:NULL;}
const char *pr_bound_text(const PostRace *p,uint32_t hash) {
    if(!p)return NULL;
    const GvScreen *s=p->phase==PR_SCREEN_RESULTS?&p->result:p->phase==PR_SCREEN_MENU?&p->menu:p->phase==PR_SCREEN_SAVE?&p->save_view.scr:&p->family;
    int at=ug_scene_find_name(&s->scene,hash);
    return at>=0?s->scene.nodes[at].text_override:NULL;
}
int pr_node_hidden(const PostRace *p,uint32_t hash) {
    if(!p)return 1;
    const GvScreen *s=p->phase==PR_SCREEN_RESULTS?&p->result:p->phase==PR_SCREEN_MENU?&p->menu:p->phase==PR_SCREEN_SAVE?&p->save_view.scr:&p->family;
    int at=ug_scene_find_name(&s->scene,hash);
    return at<0 || s->scene.nodes[at].app_hidden;
}
static void hash_text(GvScreen *s,uint32_t hash,const char *value) {
    int node=ug_scene_find_name(&s->scene,hash);
    if(node>=0){s->scene.nodes[node].text_override=value;s->scene.nodes[node].app_hidden=!value[0];}
}
static void format_time(char out[64],double seconds) {
    if(!isfinite(seconds) || seconds<=0){out[0]=0;return;}
    unsigned c=(unsigned)floor(fmin(seconds,359999)*100+1e-6);
    snprintf(out,64,"%u:%02u.%02u",c/6000,c/100%60,c%100);
}
static void format_stats_time(char out[64],double seconds) {
    if(seconds>=0)race_clock_text(fmin(seconds,359999),0,out);
    else out[0]=0;
}
static const char *failure_text(PostRace *p,int kind,int failure) {
    if(failure==PR_FAIL_DISCONNECTED)return gv_text(&p->assets,0xa7db717fu,"Disconnected");
    if(kind==N2_RACE_DRAG && failure==RR_FAIL_ENGINE)return gv_text(&p->assets,0x01e66364u,"Blown Engine");
    if(kind==N2_RACE_DRAG && failure==RR_FAIL_CRASH)return gv_text(&p->assets,0xb7b75185u,"Totaled");
    return NULL;
}
static int stats_laps(const PostRaceInfo *info) {
    if(info->kind==N2_RACE_DRAG || info->kind==N2_RACE_DRIFT)return 0;
    return info->have_course_type?!info->point_to_point:
        info->kind==N2_RACE_CIRCUIT || info->kind==N2_RACE_STREETX || info->kind==N2_RACE_URL;
}
static void stats_cell(GvScreen *s,uint32_t hash,uint32_t master,int row,int align,float step,const char *value) {
    int at=ug_scene_find_name(&s->scene,hash),m=ug_scene_find_name(&s->scene,master);
    if(at<0 || m<0)return;
    UgNode *n=&s->scene.nodes[at],*box=&s->scene.nodes[m];
    n->text_override=value;n->app_hidden=0;
    float white[4]={255,255,255,255};ug_scene_app_write(&s->scene,at,UG_P_COLOR,4,white);
    float z=-1;ug_scene_app_write(&s->scene,at,UG_P_POS+2,1,&z);
    float width=box->obj->size[0],height=box->obj->size[1];
    float x=box->obj->pos[0]+(align<0?-width*.5f:align>0?width*.5f:0);
    float y=box->obj->pos[1]-height*.5f+row*step;
    ug_scene_app_set_world_pos(&s->scene,at,x,y);
}
/* [data] the post-race screens' words in the exe's screen table (help-bar buttons and layout). The
 * post-race world map is not in it, so that page keeps the touch box. */
static unsigned bar_mask(const PostRace *p) {
    switch(p->phase) {
    case PR_SCREEN_RESULTS: case PR_SCREEN_TOURN_RESULTS: return 0x80010004u;
    case PR_SCREEN_TOURN_STANDINGS: return 0x4u;
    case PR_SCREEN_REWARD: return 0x404u;
    case PR_SCREEN_STATS: return 0x10400u;
    default: return 0;
    }
}
static int footer_open(PostRace *p,int reward) {
    gv_screen_free(&p->help);
    if(!gv_screen_load(&p->help,&p->assets,"UI_PC_Help_Bar.fng"))return 0;
    p->bank[0]=0;
    if(reward && p->info.have_bank)snprintf(p->bank,sizeof p->bank,"%lld",(long long)p->info.bank);
    unsigned mask=bar_mask(p);
    gv_helpbar_mask(&p->help,&p->assets,mask,GV_BAR_CONTINUE|GV_BAR_BACK,NULL,p->bank[0]?p->bank:NULL);
    p->help.scene.hide_hint_text=0;
    int panel=ug_scene_find_name(&p->help.scene,0x3b949cd0u);
    if(panel>=0 && !p->bank[0])p->help.scene.nodes[panel].app_hidden=1;
    ug_scene_relayout(&p->help.scene);return 1;
}
static int family_load(PostRace *p,const char *name) {
    gv_screen_free(&p->family);
    if(!gv_screen_load(&p->family,&p->assets,name))goto fail;
    for(unsigned k=0;k<sizeof fe_binding_sets/sizeof fe_binding_sets[0];k++) {
        const FeBindingSet *set=&fe_binding_sets[k];if(strcmp(set->package,name))continue;
        for(int j=0;j<set->count;j++)if(fe_identity_find(p->family.pk,&set->identity[j])<0) {
            snprintf(p->family.status,sizeof p->family.status,"postrace: family identity mismatch");goto fail;
        }
        return 1;
    }
    snprintf(p->family.status,sizeof p->family.status,"postrace: missing family identities");
fail:
    p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->family.status);return 0;
}
static void family_open(PostRace *p) {
    static const char *names[]={"UI_PostRaceResults.fng","UI_PostRace_TournResults.fng",
        "UI_PostRace_TournStandings.fng","UI_PostRaceReward.fng","UI_PostRaceStats.fng",
        "UI_PostRaceWorldMap.fng"};
    /* Flow state remains testable when assets/renderer are unavailable. */
    if(!p->gl)return;
    if(p->phase==PR_SCREEN_RESULTS){p->visual=p->result.loaded;if(p->visual)footer_open(p,0);return;}
    if(!family_load(p,names[p->phase]))return;
    p->visual=1;p->status[0]=0;
    GvScreen *s=&p->family;PostRaceInfo *info=&p->info;
    /* Suppress authored sample entrants, timer and controller-token placeholders.
     * Text is exposed explicitly only when its measured value is available. */
    for(int i=0;i<s->scene.n;i++) {
        UgNode *n=&s->scene.nodes[i];const char *t=n->obj->text;
        if(n->obj->is_text && t && (strstr(t,"$JOY") || strstr(t,"Timmy") ||
           strstr(t,"Event Handler") || strstr(t,"Overtime") || strstr(t,"45 Sec")))n->app_hidden=1;
    }
    if(p->phase==PR_SCREEN_REWARD) {
        snprintf(p->values[0],64,"%u",info->reward.reputation);
        snprintf(p->values[1],64,"%u",info->reward.cash);
        hash_text(s,0x18d97a23u,p->values[0]);hash_text(s,0x18d97a24u,p->values[1]);
        hash_text(s,0xeb406fecu,info->profile);
        if(!footer_open(p,1)){p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->help.status);return;}
        hash_text(s,0x0019de3eu,"");hash_text(s,0x5e9e0a8fu,"");
    } else if(p->phase==PR_SCREEN_STATS) {
        /* Templates begin outside the viewport; position them using the package's master rectangles. */
        for(int i=0;i<s->scene.n;i++) {
            UgNode *n=&s->scene.nodes[i];const char *t=n->obj->text;
            if(n->obj->is_text && t && (!strcmp(t,"option_data") || !strcmp(t,"option_name"))) {
                n->app_hidden=1;n->text_override="";
            }
        }
        const int laps=stats_laps(info),drift=info->kind==N2_RACE_DRIFT,drag=info->kind==N2_RACE_DRAG;
        int row=0;uint32_t keys[6];const char *fallback[6];
        memset(p->values,0,sizeof p->values);memset(p->lap_values,0,sizeof p->lap_values);
        if(drift) {
            keys[0]=0xe8aebfafu;keys[1]=0xd7d8ca79u;keys[2]=0x5c17ec47u;
            fallback[0]="SCORE:";fallback[1]="BEST DRIFT SCORE:";fallback[2]="LONGEST DRIFT:";
            if(info->have_drift_points)snprintf(p->values[0],64,"%u",info->drift_points);
            if(info->have_drift_details){snprintf(p->values[1],64,"%u",info->best_drift_points);
                format_stats_time(p->values[2],info->longest_drift);}
            row=3;
        } else {
            keys[0]=0xf9d7f4c2u;keys[1]=0xab44ed8bu;fallback[0]="FINISH TIME:";fallback[1]="TIME BEHIND:";
            format_stats_time(p->values[0],info->seconds);
            const char *reason=failure_text(p,info->kind,info->failed);
            if(reason)snprintf(p->values[1],64,"%s",reason);
            else if(info->finish_place==1 && !info->failed)snprintf(p->values[1],64,"%s",gv_text(&p->assets,0x61c9b7a2u,"--:--.--"));
            else if(info->have_time_behind)race_split_text(info->time_behind,p->values[1]);
            row=2;
        }
        keys[row]=0x5d304669u;fallback[row]="TOP SPEED:";
        keys[row+1]=0x5f38e63eu;fallback[row+1]="AVERAGE SPEED:";
        const char *unit=gv_text(&p->assets,info->imperial_units?0xe74b86f8u:0xe74b7e13u,
                                 info->imperial_units?"mph":"km/h");
        double scale=info->imperial_units?2.237/3.6:1;
        if(info->have_top_speed && isfinite(info->top_speed_kmh) && info->top_speed_kmh>=0)
            snprintf(p->values[row],64,"%.1f %s",info->top_speed_kmh*scale,unit);
        if(info->have_average_speed && isfinite(info->average_speed_kmh) && info->average_speed_kmh>=0)
            snprintf(p->values[row+1],64,"%.1f %s",info->average_speed_kmh*scale,unit);
        row+=2;
        if(drag) {
            keys[row]=0x680ac597u;fallback[row]="PERFECT SHIFTS:";
            if(info->have_shift_counts)snprintf(p->values[row],64,"%u/%u",info->perfect_shifts,info->shifts);
            row++;
        } else if(laps) {
            keys[row]=0xaf6943cbu;fallback[row]="BEST LAP TIME:";
            if(info->have_best_lap || info->have_course_type || info->have_laps_led)
                format_stats_time(p->values[row],info->best_lap);
            row++;keys[row]=0xadbfd917u;fallback[row]="LAPS LED:";
            if(info->have_laps_led && info->laps_total)snprintf(p->values[row],64,"%u/%u",info->laps_led,info->laps_total);
            row++;
        }
        int title=ug_scene_find_name(&s->scene,0xa753c46cu);
        float spacing=title>=0?s->scene.nodes[title].obj->size[1]:36;
        for(int i=0;i<row;i++) {
            stats_cell(s,0xb2980ba8u+(unsigned)i,0xa753c46cu,i,-1,spacing,gv_text(&p->assets,keys[i],fallback[i]));
            stats_cell(s,0x9b483b01u+(unsigned)i,0xc128b184u,i,1,spacing,p->values[i]);
        }
        const uint32_t headers[]={0x16ee2626u,0x16ee2627u};
        for(int i=0;i<2;i++){int at=ug_scene_find_name(&s->scene,headers[i]);if(at>=0)s->scene.nodes[at].app_hidden=!laps;}
        int time_master=ug_scene_find_name(&s->scene,0xb8e8cb19u);
        float lap_spacing=time_master>=0?s->scene.nodes[time_master].obj->size[1]:26;
        for(unsigned i=0;laps && i<info->laps_total && i<PR_STATS_LAPS;i++) {
            char lap_time[64]={0},time_name[32],position_name[32];
            format_stats_time(lap_time,i<info->lap_count?info->lap_seconds[i]:0);
            snprintf(p->lap_values[i][0],64,"%u   %.48s",i+1,lap_time);
            snprintf(p->lap_values[i][1],64,"%d",i<info->lap_count?info->lap_place[i]:0);
            snprintf(time_name,sizeof time_name,"TIME_DATA_%u",i+1);
            snprintf(position_name,sizeof position_name,"POSITION_DATA_%u",i+1);
            stats_cell(s,ug_hash_upper(time_name),0xb8e8cb19u,(int)i,-1,lap_spacing,p->lap_values[i][0]);
            stats_cell(s,ug_hash_upper(position_name),0x154a2affu,(int)i,0,lap_spacing,p->lap_values[i][1]);
        }
        const uint32_t masters[]={0xa753c46cu,0xc128b184u,0xb8e8cb19u,0x154a2affu};
        for(int i=0;i<4;i++){int at=ug_scene_find_name(&s->scene,masters[i]);if(at>=0)s->scene.nodes[at].app_hidden=1;}
        snprintf(p->title,sizeof p->title,"%2d   %s - %s",info->finish_place,
                 info->profile[0]?info->profile:gv_text(&p->assets,0xfa37740bu,"Player"),info->car);
        hash_text(s,0xb4701445u,p->title);
    } else if(p->phase==PR_SCREEN_TOURN_RESULTS || p->phase==PR_SCREEN_TOURN_STANDINGS) {
        int total=p->phase==PR_SCREEN_TOURN_STANDINGS;
        int count=info->standing_count;if(count<0)count=0;if(count>RR_MAX_CARS)count=RR_MAX_CARS;
        PostRaceStanding *field=total?info->standing:info->round_standing;
        int order[RR_MAX_CARS];for(int i=0;i<count;i++)order[i]=i;
        for(int i=1;i<count;i++){int v=order[i],j=i;
            while(j>0 && (field[order[j-1]].place?field[order[j-1]].place:RR_MAX_CARS+1)>(field[v].place?field[v].place:RR_MAX_CARS+1)){order[j]=order[j-1];j--;}order[j]=v;}
        for(int row=0;row<RR_MAX_CARS;row++) {
            PostRaceStanding *entry=row<count && (total || info->have_round_standings)?&field[order[row]]:NULL;
            if(entry){entry->name[31]=entry->car[31]=0;
                snprintf(p->row_places[row],16,entry->place?"%d":"DNF",entry->place);
                if(total)snprintf(p->row_points[row],32,"%u",entry->points);
                else {char value[64];format_time(value,entry->place?entry->seconds:0);snprintf(p->row_points[row],32,"%.31s",value);}
            }
            const uint32_t hashes[]={0xa5cc56b5u,0xda2e9a32u,0xfe58e79eu,total?0xf2028e7eu:0xa3ea9c37u};
            const char *values[]={entry?entry->name:"",entry?p->row_places[row]:"",entry?entry->car:"",entry?p->row_points[row]:""};
            for(int col=0;col<4;col++)hash_text(s,hashes[col]+(unsigned)row,values[col]);
            if(!total) {
                snprintf(p->values[row],64,"%u",entry?entry->points:0);
                hash_text(s,0xf2028e7eu+(unsigned)row,entry?p->values[row]:"");
            }
        }
        hash_text(s,0x9b8c9d7au,"");hash_text(s,0xf6d3c68au,"");
    } else if(p->phase==PR_SCREEN_WORLD_MAP) {
        for(int i=0;i<s->scene.n;i++)if(s->scene.nodes[i].obj->is_text &&
            s->scene.nodes[i].obj->name_hash!=0x42adb44cu)s->scene.nodes[i].app_hidden=1;
        fwm_open(&p->map,NULL,0,info->player_x,info->player_y,info->heading);
        gv_screen_free(&p->mapbase);
        if(!fwm_bind(&p->map,&p->mapbase,&p->assets)) {
            p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->map.status);return;
        }
        for(int i=0;i<p->mapbase.scene.n;i++)p->mapbase.scene.nodes[i].app_hidden=
            p->mapbase.scene.nodes[i].obj->guid!=0xe252e;
        int mapnode=ug_scene_find_guid(&p->mapbase.scene,0xe252e);
        for(int node=mapnode;node>=0;node=p->mapbase.scene.nodes[node].parent)
            p->mapbase.scene.nodes[node].app_hidden=0;
        int hint=ug_scene_find_guid(&p->mapbase.scene,0xe6af6);
        if(hint>=0)p->mapbase.scene.nodes[hint].text_override="";
    }
    uint32_t next=p->phase==PR_SCREEN_WORLD_MAP?0x74806286u:0x0019de3eu;
    int at=ug_scene_find_name(&s->scene,next);
    if(at>=0 && p->phase!=PR_SCREEN_STATS && p->phase!=PR_SCREEN_REWARD && !(bar_mask(p)&GV_BAR_CONTINUE)){for(int j=0;j<s->pkg.nobj;j++)if(s->pkg.obj[j].guid==s->scene.nodes[at].obj->guid)
            s->pkg.obj[j].flags&=~(UG_OF_CONSOLE|UG_OF_INVISIBLE|4u);
        hash_text(s,next,p->phase==PR_SCREEN_WORLD_MAP?"Accept":"Next");
        ug_scene_app_set_world_pos(&s->scene,at,200,180);
    }
    s->scene.hide_hint_text=0;
    if(p->phase!=PR_SCREEN_REWARD && bar_mask(p) && !footer_open(p,0)) {
        p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->help.status);
    }
}

PostRace *pr_create(const char *root) {
    PostRace *p=calloc(1,sizeof *p);if(!p)return NULL;
    ug_cv_init(&p->canvas);ug_ctx_init(&p->ui);
    if(!ug_assets_open_ingame(&p->assets,root,NULL,p->status,sizeof p->status))return p;
    if(!ug_assets_main_face(&p->assets)){snprintf(p->status,sizeof p->status,"postrace: font unavailable");return p;}
    ug_skin_resolve(&p->skin,&p->assets);
    p->gl=ug_gl_create();if(p->gl)ug_gl_set_texlib(p->gl,&p->assets.tex);
    return p;
}
void pr_open(PostRace *p,const PostRaceInfo *info) {
    if(!p || !info)return;
    gv_screen_free(&p->result);p->info=*info;p->info.car[31]=0;
    p->title[0]=0;
    p->flow_count=pr_flow(info,p->flow);p->flow_at=0;p->phase=p->flow[0];p->open=1;p->pending=0;p->pressed=0;p->visual=0;p->stats_origin=0;
    p->time_rows=p->show_behind=0;p->time_age=0;
    if(!p->gl){snprintf(p->status,sizeof p->status,"postrace: renderer unavailable");return;}
    if(!gv_screen_load(&p->result,&p->assets,"UI_PostRaceResults.fng"))goto fail;
    for(int i=0;i<fe_binding_sets[5].count;i++)if(fe_identity_find(p->result.pk,&fe_binding_sets[5].identity[i])<0){
        snprintf(p->result.status,sizeof p->result.status,"postrace: results identity mismatch");goto fail;
    }
    snprintf(p->place,sizeof p->place,"%d",info->finish_place);
    double seconds=isfinite(info->seconds) && info->seconds>0?info->seconds:0;
    char clock[64];format_stats_time(clock,seconds);
    snprintf(p->time,sizeof p->time,"%.31s",clock);
    if((info->kind==N2_RACE_DRIFT && info->have_drift_points) || info->kind==LAN_RACE_OUTRUN) {
        uint32_t points=info->drift_points>(uint32_t)RR_SCORE_LIMIT?(uint32_t)RR_SCORE_LIMIT:info->drift_points;
        const char *title=gv_text(&p->assets,0x70802830u,NULL); /* PRR_POINTS_TITLE */
        if(!title || !*title){snprintf(p->result.status,sizeof p->result.status,"postrace: points caption unavailable");goto fail;}
        snprintf(p->time,sizeof p->time,"%u",points);
        text(&p->result,"Header_Text_3",title);
    }
    text(&p->result,"player_data_1",gv_text(&p->assets,0xfa37740bu,"Player"));   /* LABEL_PLAYER (no PLAYER key in the table) */
    rank_label(&p->result,"ranking_data_1",info->failed?"DNF":p->place);
    text(&p->result,"car_data_1",p->info.car);
    const char *player_failure=failure_text(p,info->kind,info->failed);
    text(&p->result,"time_data_1",player_failure?player_failure:p->time);
    for(int row=2;row<=6;row++) {
        const char *prefix[]={"player_data_","ranking_data_","car_data_","time_data_"};
        for(int k=0;k<4;k++){char name[40];snprintf(name,sizeof name,"%s%d",prefix[k],row);
            int i=ug_scene_find_name(&p->result.scene,ug_hash_upper(name));if(i>=0)p->result.scene.nodes[i].app_hidden=1;}
    }
    if(info->have_standings && !info->have_url_standings) {
        /* M7: the whole field in place order: finishers by time, then the cars still racing, then those out. */
        int count=info->standing_count;
        if(count<1 || count>RR_MAX_CARS) {
            snprintf(p->result.status,sizeof p->result.status,"postrace: invalid standings");goto fail;
        }
        int order[RR_MAX_CARS];
        for(int k=0;k<count;k++) {
            p->info.standing[k].name[31]=p->info.standing[k].car[31]=0;order[k]=k;
            if(p->info.standing[k].place<1 || p->info.standing[k].place>count) {
                snprintf(p->result.status,sizeof p->result.status,"postrace: invalid place");goto fail;
            }
        }
        for(int k=1;k<count;k++) {
            int value=order[k],j=k;
            while(j>0 && p->info.standing[order[j-1]].place>p->info.standing[value].place){order[j]=order[j-1];j--;}
            order[j]=value;
        }
        const char *prefix[]={"player_data_","ranking_data_","car_data_","time_data_"};
        if(!info->network && info->kind!=N2_RACE_DRIFT && info->kind!=LAN_RACE_OUTRUN)p->time_rows=count;
        for(int row=0;row<count;row++) {
            const PostRaceStanding *entry=&p->info.standing[order[row]];
            if(p->info.profile[0] && !strcmp(entry->name,p->info.profile)) {
                int bg=ug_scene_find_name(&p->result.scene,0x949f4946u+(unsigned)row);
                if(bg>=0){float shade[4]={72,72,72,220};ug_scene_app_write(&p->result.scene,bg,UG_P_COLOR,4,shade);}
            }
            double s=isfinite(entry->seconds) && entry->seconds>0?fmin(entry->seconds,359999):0;
            unsigned c=(unsigned)floor(s*100+1e-6);
            if(entry->status==PR_STAND_OUT){snprintf(p->row_places[row],sizeof p->row_places[row],"DNF");
                const char *reason=failure_text(p,info->kind,entry->failure);
                if(reason)snprintf(p->row_times[row],sizeof p->row_times[row],"%s",reason);
                else if(c)snprintf(p->row_times[row],sizeof p->row_times[row],"%u:%02u.%02u",c/6000,c/100%60,c%100);
                else p->row_times[row][0]=0;}
            else {snprintf(p->row_places[row],sizeof p->row_places[row],"%d",entry->place);
                if(info->kind==N2_RACE_DRIFT || info->kind==LAN_RACE_OUTRUN)snprintf(p->row_times[row],sizeof p->row_times[row],"%u",entry->points);
                else if(entry->status==PR_STAND_FINISHED && c){char t[64];format_stats_time(t,s);snprintf(p->row_times[row],sizeof p->row_times[row],"%.31s",t);}
                else p->row_times[row][0]=0;}   /* still racing: no time yet */
            /* The column alternates with the gap to the winner; a car without a time keeps what it shows. */
            memcpy(p->row_finish[row],p->row_times[row],sizeof p->row_finish[row]);
            memcpy(p->row_behind[row],p->row_times[row],sizeof p->row_behind[row]);
            const PostRaceStanding *winner=&p->info.standing[order[0]];
            if(entry->status==PR_STAND_FINISHED && winner->status==PR_STAND_FINISHED && c && winner->seconds>0) {
                char gap[64];
                if(row)race_split_text(entry->seconds-winner->seconds,gap);
                else snprintf(gap,sizeof gap,"%s",gv_text(&p->assets,0x61c9b7a2u,"--:--.--"));
                snprintf(p->row_behind[row],sizeof p->row_behind[row],"%.31s",gap);
            }
            const char *value[]={entry->name,p->row_places[row],entry->car,p->row_times[row]};
            for(int k=0;k<4;k++) {
                char name[40];snprintf(name,sizeof name,"%s%d",prefix[k],row+1);
                int node=ug_scene_find_name(&p->result.scene,ug_hash_upper(name));
                if(node>=0){p->result.scene.nodes[node].app_hidden=!value[k][0];
                    if(k==1)rank_label(&p->result,name,value[k]);else p->result.scene.nodes[node].text_override=value[k];}
                if(node>=0 && p->info.profile[0] && !strcmp(entry->name,p->info.profile)) {
                    float green[4]={202,244,138,255};ug_scene_app_write(&p->result.scene,node,UG_P_COLOR,4,green);
                }
            }
        }
    }
    for(int i=0;i<p->result.scene.n;i++) {
        UgNode *n=&p->result.scene.nodes[i];
        if(n->obj->name_hash==ug_hash_upper("OL_COUNTDOWN_TIMER") || n->obj->guid==0xe73f5)n->app_hidden=1;
    }
    p->result.scene.hide_hint_text=0;
    for(int i=0;i<p->result.pkg.nobj;i++) {
        UgFngObject *o=&p->result.pkg.obj[i];
        if(o->guid==0xe5c74 || o->guid==0xe5c0b || o->guid==0xdeb62)o->flags&=~(UG_OF_CONSOLE|4u);
    }
    p->visual=1;p->status[0]=0;
    if(p->phase==PR_SCREEN_RESULTS && !footer_open(p,0)) {
        p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->help.status);return;
    }
    if(p->phase==PR_SCREEN_TOURN_RESULTS)family_open(p);
    return;
fail:snprintf(p->status,sizeof p->status,"%s",p->result.status);
}
static int hit(float x,float y) {
    if(y>=440 && y<=472 && x>=24 && x<=170)return PR_ACT_QUIT_MAIN;
    /* [data] PC restart label at (-256,170), next label at (147,171). */
    if(y>=385 && y<=435 && x>=24 && x<=190)return PR_ACT_RESTART;
    if(y>=385 && y<=435 && x>=400 && x<=620)return PR_ACT_CONTINUE;
    return 0;
}
static int pointer_hit(const PostRace *p,float x,float y) {
    int action=hit(x,y);
    if(p->phase==PR_SCREEN_STATS)return y>=385 && y<=472 && x<220?-1:0;
    if(p->phase!=PR_SCREEN_MENU && p->phase!=PR_SCREEN_RESULTS) {
        action=0;
        if(y>=385 && y<=472)action=x<220?(p->flow_at>0?-1:PR_ACT_QUIT_MAIN):x>=400?PR_ACT_CONTINUE:0;
        if(p->phase==PR_SCREEN_REWARD)action=x>=465?(y>=425&&y<457?-1:y>=457?PR_ACT_CONTINUE:0):0;
    }
    if(p->phase==PR_SCREEN_RESULTS)      /* Continue on the right, Race Stats or Quit Race on the left. */
        action=(y>=402 && y<=426 && x>=467 && x<=611)?PR_ACT_CONTINUE:
            action==PR_ACT_RESTART?(p->info.network?PR_ACT_QUIT_MAIN:PR_ACT_STATS):0;
    /* The action menu owns the whole screen: the authored results labels below the
     * carousel must not stay live there (they used to fire Continue under the pointer). */
    if(p->phase==PR_SCREEN_MENU) {
        if(y>=286 && y<=315)action=x<175?-1:x>465?12:0;
        else action=y<286?(x<220?10:x>420?11:12):0;
    }
    return action;
}
/* Retail post-race carousel (UI_PostRace.fng): builder 0x4bee10 inserts, in order,
 *   Next Race      0x23f359b8/0x12bb5ea2  a following heat exists and the player finished this one (0x513fa0)
 *   Explore Mode   0xc3e5bcdc/0x62aa0df6  career ([0x850078]==1, 0x4bee26), 0x4beeb8
 *   World Map      0x5e670a9e/0x3109913c  career + map-launched race ([0x85ba67]), 0x4bef17
 *   Restart        0x80833fc2/0xb295a6b6  0x4bef64
 *   Race Stats     0xf82df37e/0x70bb9626  0x4befb1
 *   Replay         0x7840428a/0x84d1d864  a recorded replay exists, 0x4bf01c
 *   Quit           0xc7e1420c/0x4c9e34e6  0x4bf065
 * and centres the first entry (0x4d71e5 -> 0x538a30). Replay is left out with two players (0x4befd0).
 * OpenUG2 tracks no map-launched race, so that entry is absent (its retail condition is false). */
enum { PRE_NEXT, PRE_EXPLORE, PRE_RESTART, PRE_STATS, PRE_REPLAY, PRE_QUIT, PRE_COUNT };
static int menu_entries(const PostRace *p,int kinds[6]) {
    int n=0;
    if(p->info.career && p->info.have_url_standings && p->info.url_round<p->info.url_rounds && !p->info.failed)kinds[n++]=PRE_NEXT;
    if(p->info.career)kinds[n++]=PRE_EXPLORE;
    kinds[n++]=PRE_RESTART;kinds[n++]=PRE_STATS;if(p->info.replay)kinds[n++]=PRE_REPLAY;kinds[n++]=PRE_QUIT;
    return n;
}
static int entry_action(int kind){
    return kind==PRE_RESTART?PR_ACT_RESTART:kind==PRE_QUIT?PR_ACT_QUIT_MAIN:kind==PRE_STATS?PR_ACT_STATS:kind==PRE_NEXT?PR_ACT_NEXT:kind==PRE_REPLAY?PR_ACT_REPLAY:PR_ACT_CONTINUE;
}
static int menu_actions(const PostRace *p,int actions[6]) {
    int kinds[6],n=menu_entries(p,kinds);
    for(int i=0;i<n;i++)actions[i]=entry_action(kinds[i]);
    return n;
}
static int menu_activate(const PostRace *p) {
    int actions[6],n=menu_actions(p,actions);
    int cur=p->carousel.cur;
    /* gc_step never leaves [0,n-1] once gc_set_entries ran; cur outside that range means the
     * menu never got its focus (no package), where the select key pages on like any page. */
    if(cur<0 || cur>=n)return PR_ACT_CONTINUE;
    return actions[cur];
}
/* Test hook: the number of action-menu entries a completed race offers. */
int pr_menu_entries(const PostRace *p){int a[6];return p?menu_actions(p,a):0;}
void pr_event(PostRace *p,const SDL_Event *e,SDL_Window *win) {
    if(!p || !p->open || p->pending)return;
    if(p->phase==PR_SCREEN_SAVE) {
        GdInput in=GD_IN_NONE;
        if(e->type==SDL_KEYDOWN && !e->key.repeat) {
            if(e->key.keysym.sym==SDLK_LEFT)in=GD_IN_LEFT;
            else if(e->key.keysym.sym==SDLK_RIGHT)in=GD_IN_RIGHT;
            else if(e->key.keysym.sym==SDLK_RETURN)in=GD_IN_ACCEPT;
            else if(e->key.keysym.sym==SDLK_ESCAPE)in=GD_IN_BACK;
        } else if(e->type==SDL_CONTROLLERBUTTONDOWN) {
            if(e->cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_LEFT)in=GD_IN_LEFT;
            else if(e->cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)in=GD_IN_RIGHT;
            else if(e->cbutton.button==SDL_CONTROLLER_BUTTON_A)in=GD_IN_ACCEPT;
            else if(e->cbutton.button==SDL_CONTROLLER_BUTTON_B)in=GD_IN_BACK;
        } else if(e->type==SDL_FINGERUP) {
            float x=e->tfinger.x*640,y=e->tfinger.y*480;
            if(win){int w,h;SDL_GetWindowSize(win,&w,&h);if(w>0 && h>0)pause_menu_to_virtual(pause_menu_transform(w,h),e->tfinger.x*w,e->tfinger.y*h,&x,&y);}
            gd_pointer_click(&p->save_dialog,x-320,y-240);
        } else if(e->type==SDL_MOUSEBUTTONUP && e->button.button==SDL_BUTTON_LEFT && win) {
            int w,h;float x,y;SDL_GetWindowSize(win,&w,&h);
            if(w>0 && h>0){pause_menu_to_virtual(pause_menu_transform(w,h),e->button.x,e->button.y,&x,&y);gd_pointer_click(&p->save_dialog,x-320,y-240);}
        }
        if(in!=GD_IN_NONE)gd_input(&p->save_dialog,in);
        return;
    }
    if(e->type==SDL_KEYDOWN && !e->key.repeat) {
        if(e->key.keysym.sym==SDLK_RETURN && p->phase!=PR_SCREEN_STATS)p->pending=p->phase==PR_SCREEN_MENU?menu_activate(p):PR_ACT_CONTINUE;
        if(p->phase==PR_SCREEN_MENU && e->key.keysym.sym==SDLK_LEFT)gc_step(&p->carousel,-1);
        if(p->phase==PR_SCREEN_MENU && e->key.keysym.sym==SDLK_RIGHT)gc_step(&p->carousel,1);
        if(e->key.keysym.sym==SDLK_r && p->phase!=PR_SCREEN_STATS)p->pending=(p->phase==PR_SCREEN_RESULTS || p->phase==PR_SCREEN_TOURN_RESULTS) && !p->info.network?PR_ACT_STATS:PR_ACT_RESTART;
        if(e->key.keysym.sym==SDLK_ESCAPE)p->pending=(p->phase==PR_SCREEN_STATS || p->flow_at>0)?-1:PR_ACT_QUIT_MAIN;
    } else if(e->type==SDL_CONTROLLERBUTTONDOWN) {
        if(e->cbutton.button==SDL_CONTROLLER_BUTTON_A && p->phase!=PR_SCREEN_STATS)p->pending=p->phase==PR_SCREEN_MENU?menu_activate(p):PR_ACT_CONTINUE;
        if(p->phase==PR_SCREEN_MENU && e->cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_LEFT)gc_step(&p->carousel,-1);
        if(p->phase==PR_SCREEN_MENU && e->cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)gc_step(&p->carousel,1);
        if(e->cbutton.button==SDL_CONTROLLER_BUTTON_X && p->phase!=PR_SCREEN_STATS)p->pending=(p->phase==PR_SCREEN_RESULTS || p->phase==PR_SCREEN_TOURN_RESULTS) && !p->info.network?PR_ACT_STATS:PR_ACT_RESTART;
        if(e->cbutton.button==SDL_CONTROLLER_BUTTON_B)p->pending=(p->phase==PR_SCREEN_STATS || p->flow_at>0)?-1:PR_ACT_QUIT_MAIN;
    } else if(win && (e->type==SDL_MOUSEBUTTONDOWN || e->type==SDL_MOUSEBUTTONUP) && e->button.button==SDL_BUTTON_LEFT && e->button.which!=SDL_TOUCH_MOUSEID) {
        int w,h;float x,y;SDL_GetWindowSize(win,&w,&h);if(w<=0 || h<=0)return;
        pause_menu_to_virtual(pause_menu_transform(w,h),e->button.x,e->button.y,&x,&y);
        int action=pointer_hit(p,x,y);
        if(e->type==SDL_MOUSEBUTTONDOWN)p->pressed=action;
        else {
            if(p->pressed==action) {
                if(action==10 || action==11)gc_step(&p->carousel,action==10?-1:1);
                else if(action==12)p->pending=menu_activate(p);
                else p->pending=action;
            }
            p->pressed=0;
        }
    } else if(e->type==SDL_FINGERDOWN || e->type==SDL_FINGERUP) {
        float x=e->tfinger.x*640,y=e->tfinger.y*480;
        if(win){int w,h;SDL_GetWindowSize(win,&w,&h);if(w<=0 || h<=0)return;
            pause_menu_to_virtual(pause_menu_transform(w,h),e->tfinger.x*w,e->tfinger.y*h,&x,&y);}
        int action=pointer_hit(p,x,y);
        if(e->type==SDL_FINGERDOWN)p->pressed=action;
        else {if(action && action==p->pressed) {
            if(action==10 || action==11)gc_step(&p->carousel,action==10?-1:1);
            else p->pending=action==12?menu_activate(p):action;
        }p->pressed=0;}
    } else if(e->type==SDL_WINDOWEVENT && e->window.event==SDL_WINDOWEVENT_FOCUS_LOST)p->pressed=0;
}
/* Finish times for 4.5 s, gaps to the winner for 1.75 s, and so on (0x4e9b8b). */
static void time_column_step(PostRace *p,float seconds) {
    if(!p->time_rows || p->phase!=PR_SCREEN_RESULTS)return;
    if(p->time_age<=(p->show_behind?1.75f:4.5f)){if(seconds>0)p->time_age+=seconds;return;}
    p->time_age=0;p->show_behind=!p->show_behind;
    hash_text(&p->result,0xa4ec03beu,p->show_behind?gv_text(&p->assets,0xe2f9334du,"Time Behind"):
                                                 gv_text(&p->assets,0xc97a2d22u,"Finish Time"));
    for(int row=0;row<p->time_rows;row++)
        memcpy(p->row_times[row],p->show_behind?p->row_behind[row]:p->row_finish[row],sizeof p->row_times[row]);
}
int pr_update(PostRace *p,float seconds) {
    if(!p || !p->open)return 0;
    time_column_step(p,seconds);
    if(p->phase==PR_SCREEN_SAVE) {
        gd_update(&p->save_dialog,seconds);
        if(p->visual){gv_dialog_sync(&p->save_view,&p->save_dialog,seconds>0?seconds*1000:0);
            int title=ug_scene_find_name(&p->save_view.scr.scene,0x426c7b4du);
            if(title>=0){float green[4]={202,244,138,255};p->save_view.scr.scene.nodes[title].app_hidden=0;
                ug_scene_app_write(&p->save_view.scr.scene,title,UG_P_COLOR,4,green);}
            for(int i=0;i<2;i++){int node=i?p->save_view.lbl2:p->save_view.lbl1;
                float active[4]={202,244,138,255},inactive[4]={190,190,190,255};
                if(node>=0)ug_scene_app_write(&p->save_view.scr.scene,node,UG_P_COLOR,4,p->save_dialog.focus==i?active:inactive);}
            ug_scene_relayout(&p->save_view.scr.scene);}
        GdResult result=gd_poll(&p->save_dialog);
        if(result!=GD_RES_NONE){p->open=0;return result==GD_RES_FIRST?PR_ACT_SAVE:PR_ACT_CONTINUE;}
        return 0;
    }
    int action=p->pending;p->pending=0;
    if(p->info.network && action)action=PR_ACT_QUIT_MAIN;
    if(action==PR_ACT_CONTINUE && p->phase==PR_SCREEN_MENU && p->info.save_prompt) {
        GdSpec spec;gv_save_question(&spec,&p->assets,p->info.profile,p->title,sizeof p->title);
        gd_open(&p->save_dialog,&spec);p->phase=PR_SCREEN_SAVE;
        if(p->gl) {
            gv_dialog_close(&p->save_view);
            if(!gv_dialog_open(&p->save_view,&p->assets,&p->save_dialog)) {
                p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->save_view.scr.status);
            } else {
                int title=ug_scene_find_name(&p->save_view.scr.scene,0x426c7b4du);
                if(title>=0){p->save_view.scr.scene.nodes[title].text_override=gv_text(&p->assets,0xb19f8b41u,"Save/Load");
                    p->save_view.scr.scene.nodes[title].app_hidden=0;
                    for(int i=0;i<p->save_view.scr.pkg.nobj;i++)if(p->save_view.scr.pkg.obj[i].guid==p->save_view.scr.scene.nodes[title].obj->guid)
                        p->save_view.scr.pkg.obj[i].flags&=~(UG_OF_CONSOLE|UG_OF_INVISIBLE|4u);}
                int icon=ug_scene_find_name(&p->save_view.scr.scene,0xc26a8d5cu);
                if(icon>=0)p->save_view.scr.scene.nodes[icon].app_hidden=1;
            }
        }
        return 0;
    }
    if(action==PR_ACT_STATS && (p->phase==PR_SCREEN_MENU || p->phase==PR_SCREEN_RESULTS || p->phase==PR_SCREEN_TOURN_RESULTS)) {
        p->stats_origin=p->phase+1;p->phase=PR_SCREEN_STATS;family_open(p);return 0;
    }
    if(p->phase==PR_SCREEN_STATS && action==-1) {
        int origin=p->stats_origin-1;p->stats_origin=0;
        if(origin==PR_SCREEN_MENU) {
            p->phase=PR_SCREEN_RESULTS;action=PR_ACT_CONTINUE;p->flow_at=p->flow_count-1;
        } else {p->phase=origin;family_open(p);return 0;}
    }
    if(action==-1) {if(p->flow_at>0)p->phase=p->flow[--p->flow_at];family_open(p);return 0;}
    if(action==PR_ACT_CONTINUE && p->phase!=PR_SCREEN_MENU) {
        if(p->flow_at+1<p->flow_count) p->phase=p->flow[++p->flow_at];
        if(p->phase!=PR_SCREEN_MENU && p->phase!=PR_SCREEN_RESULTS) {family_open(p);return 0;}
        gv_screen_free(&p->menu);
        /* The entry count is decided before the art loads: it depends only on where the
         * race can go next, never on whether the package is present. */
        int kinds[6],n=menu_entries(p,kinds);
        gc_init(&p->carousel,GC_RAIL_PAUSE);gc_set_entries(&p->carousel,n,NULL);
        action=0;
        int valid=gv_screen_load(&p->menu,&p->assets,"UI_postrace.fng");
        if(valid)for(int i=0;i<fe_binding_sets[4].count;i++)
            if(fe_identity_find(p->menu.pk,&fe_binding_sets[4].identity[i])<0) {
                valid=0;snprintf(p->menu.status,sizeof p->menu.status,"postrace menu identity mismatch");break;
            }
        if(!valid || !gv_carousel_bind(&p->view,&p->menu,&p->carousel)) {
            snprintf(p->status,sizeof p->status,"%s",p->menu.status);p->visual=0;
            gc_init(&p->carousel,GC_RAIL_PAUSE);   /* no focus to show without the art */
            return 0;
        }
        gv_screen_free(&p->help);
        if(!gv_screen_load(&p->help,&p->assets,"UI_PC_Help_Bar.fng")) {
            snprintf(p->status,sizeof p->status,"%s",p->help.status);p->visual=0;return 0;
        }
        gv_helpbar(&p->help,NULL,gv_text(&p->assets,0x1c0787e6u,"Back"),
                   gv_text(&p->assets,0x9f1b2c7au,"Continue"),NULL,NULL,NULL);
        p->help.scene.hide_hint_text=0;
        int player_panel=ug_scene_find_name(&p->help.scene,0x3b949cd0u);
        if(player_panel>=0)p->help.scene.nodes[player_panel].app_hidden=1;
        const uint32_t buttons[]={0x62376d1au,0xb8a7c6ceu,0x62376d19u,0xb8a7c6cdu};
        for(int i=0;i<4;i++) {
            int node=ug_scene_find_name(&p->help.scene,buttons[i]);
            if(node>=0){ug_scene_app_set_world_pos(&p->help.scene,node,i<2?-214:214,i%2?60:62);
                if(!(i%2))ug_scene_app_set_size(&p->help.scene,node,108,14);}
        }
        ug_scene_relayout(&p->help.scene);
        p->phase=PR_SCREEN_MENU;p->flow_at=p->flow_count-1;
        /* Art is authored per action, so it is looked up by action, never by row: the
         * Quick Race row takes the quit icon straight from the career third slot. */
        static const uint32_t icons[PRE_COUNT]={0x12bb5ea2,0x62aa0df6,0xb295a6b6,0x70bb9626,0x84d1d864,0x4c9e34e6};
        static const uint32_t labels[PRE_COUNT]={0x23f359b8,0xc3e5bcdc,0x80833fc2,0xf82df37e,0x7840428a,0xc7e1420c};
        static const char *fallback[PRE_COUNT]={"Next Race","Return to Explore Mode","Restart","Race Stats","Replay","Quit to Main Menu"};
        for(int i=0;i<n;i++) {
            p->entries[i].tex=gv_texture(&p->assets,icons[kinds[i]]);
            p->entries[i].label=gv_text(&p->assets,labels[kinds[i]],fallback[kinds[i]]);
        }
    }
    if(action==PR_ACT_REPLAY)return action;
    if(action){p->open=0;return action;}
    if(p->phase==PR_SCREEN_MENU && p->visual) {
        gc_update(&p->carousel,seconds);
        gv_screen_update(&p->menu,seconds>0?seconds*1000:0);
        gv_carousel_apply(&p->view,&p->carousel,p->entries,p->carousel.n,NULL,0,0);
        gv_screen_update(&p->help,seconds>0?seconds*1000:0);
        return 0;
    }
    if(p->visual && p->phase!=PR_SCREEN_RESULTS) {
        gv_screen_update(&p->family,seconds>0?seconds*1000:0);
        uint32_t next=p->phase==PR_SCREEN_WORLD_MAP?0x74806286u:0x0019de3eu;
        int at=ug_scene_find_name(&p->family.scene,next);
        if(at>=0 && p->phase!=PR_SCREEN_STATS && p->phase!=PR_SCREEN_REWARD && !(bar_mask(p)&GV_BAR_CONTINUE)){float alpha=255;p->family.scene.nodes[at].app_hidden=0;
            ug_scene_app_write(&p->family.scene,at,UG_P_COLOR+3,1,&alpha);}
        ug_scene_relayout(&p->family.scene);
        if(p->phase==PR_SCREEN_REWARD)gv_screen_update(&p->help,seconds>0?seconds*1000:0);
        if(p->phase==PR_SCREEN_WORLD_MAP) {
            gv_screen_update(&p->mapbase,seconds>0?seconds*1000:0);fwm_sync(&p->map,&p->mapbase);
        }
        return 0;
    }
    if(p->visual) {
        gv_screen_update(&p->result,seconds>0?seconds*1000:0);
        /* [inferred] Expose the authored PC action captions, without joystick tokens. */
        for(int i=0;i<p->result.scene.n;i++)if(p->result.scene.nodes[i].obj->guid==0xe5c74) {
            p->result.scene.nodes[i].app_hidden=0;
            float alpha=255;ug_scene_app_write(&p->result.scene,i,UG_P_COLOR+3,1,&alpha);
        }
        /* The secondary results action opens the statistics detail view. */
        int restart=ug_scene_find_name(&p->result.scene,ug_hash_upper("restart"));
        if(restart>=0){p->result.scene.nodes[restart].app_hidden=0;
            if(p->info.network)p->result.scene.nodes[restart].text_override=gv_text(&p->assets,0xfe4b4cfau,"Quit Race");   /* 0x4e9731 */
            else p->result.scene.nodes[restart].text_override=gv_text(&p->assets,0xf82df37eu,"Race Stats");
            float alpha=255;ug_scene_app_write(&p->result.scene,restart,UG_P_COLOR+3,1,&alpha);
            ug_scene_app_set_world_pos(&p->result.scene,restart,-256,180);}
        int next=ug_scene_find_name(&p->result.scene,ug_hash_upper("next"));
        if(next>=0)p->result.scene.nodes[next].app_hidden=1;
        ug_scene_relayout(&p->result.scene);
        if(p->info.career && !p->info.have_url_standings) {
            const uint32_t hidden[]={0x0019de3eu,0x97b71ddeu};
            for(int k=0;k<2;k++){int i=ug_scene_find_name(&p->result.scene,hidden[k]);if(i>=0)p->result.scene.nodes[i].app_hidden=1;}
            ug_scene_relayout(&p->result.scene);
            gv_screen_update(&p->help,seconds>0?seconds*1000:0);
        }
    }
    return 0;
}
void pr_draw(PostRace *p,int w,int h) {
    if(!p || !p->open || !p->visual || w<=0 || h<=0)return;
    const UgFace *old=ug_text_face();const UgSkin *skin=ug_kit_skin();UgSkin saved;if(skin)saved=*skin;
    ug_text_set_face(ug_assets_main_face(&p->assets));ug_kit_set_skin(&p->skin);ug_cv_clear(&p->canvas);
    if(p->phase==PR_SCREEN_SAVE) {
        if(!gv_screen_draw(&p->save_view.scr,&p->ui,&p->canvas)){p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->save_view.scr.status);}
        if(p->visual)ug_gl_render_overlay(p->gl,&p->canvas,w,h);
        ug_text_set_face(old);ug_kit_set_skin(skin?&saved:NULL);return;
    }
    GvScreen *screen=p->phase==PR_SCREEN_MENU?&p->menu:p->phase==PR_SCREEN_RESULTS?&p->result:&p->family;
    if(!gv_screen_draw(screen,&p->ui,&p->canvas)){p->visual=0;snprintf(p->status,sizeof p->status,"%s",screen->status);}
    if(p->visual && p->phase==PR_SCREEN_WORLD_MAP) {
        if(!gv_screen_draw(&p->mapbase,&p->ui,&p->canvas) || !fwm_draw(&p->map,&p->mapbase,&p->canvas)) {
            p->visual=0;snprintf(p->status,sizeof p->status,"postrace: map draw failed");
        }
    }
    int footer=p->phase==PR_SCREEN_MENU || bar_mask(p);
    if(p->visual && footer && !gv_screen_draw(&p->help,&p->ui,&p->canvas)) {
        p->visual=0;snprintf(p->status,sizeof p->status,"%s",p->help.status);
    }
    if(p->visual) {
        if(!footer)gv_touch_back(&p->canvas,&p->assets);
        ug_text_set_face(ug_assets_main_face(&p->assets));
        ug_gl_render_overlay(p->gl,&p->canvas,w,h);
    }
    ug_text_set_face(old);ug_kit_set_skin(skin?&saved:NULL);
}
int pr_is_open(const PostRace *p){return p && p->open;}
const char *pr_status(const PostRace *p){return p?p->status:"postrace allocation unavailable";}
void pr_destroy(PostRace *p){if(!p)return;gv_screen_free(&p->result);gv_screen_free(&p->menu);gv_screen_free(&p->family);gv_screen_free(&p->mapbase);gv_screen_free(&p->help);gv_dialog_close(&p->save_view);fwm_destroy(&p->map);ug_gl_destroy(p->gl);ug_cv_free(&p->canvas);ug_assets_close(&p->assets);free(p);}
