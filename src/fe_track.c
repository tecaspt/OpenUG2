/* [data] Retail bindings; application flow and map naming are [inferred], see SPEC_GUI_FE. */
#include "fe_menu.h"
#include "fe_binding.h"
#include "race.h"
#include "lan_event.h"
#include "lap_records.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
/* [inferred] Reject missing/blank/numeric language placeholders; no invented event caption. */
int fet_name_is_real(const char *s) {
    if(!s)return 0;
    for(;*s;s++)if(!isspace((unsigned char)*s) && !isdigit((unsigned char)*s))return 1;
    return 0;
}
/* [inferred] Layout aliases require the complete 24-byte path-node records to match. */
int fet_same_layout(const void *a,size_t na,const void *b,size_t nb) {
    return a && b && na>0 && na%24==0 && na==nb && !memcmp(a,b,na);
}
/* [data] Inspected retail TRACKMAP DXT3 RGB is populated while every alpha nibble is zero.
 * [inferred] These map surfaces use opaque RGB, rather than sprite alpha blending. */
int fet_map_opaque(uint8_t *rgba,size_t pixels) {
    if(!rgba || !pixels)return 0;
    for(size_t i=0;i<pixels;i++)if(rgba[i*4+3])return 0;
    for(size_t i=0;i<pixels;i++)rgba[i*4+3]=255;
    return 1;
}
typedef struct {const unsigned char *bytes;size_t len;int count;} FeNodes;
static int find_nodes(void *user,const UgChunkRef *chunk) {
    FeNodes *nodes=user;
    if(chunk->id!=0x34148u)return 0;
    nodes->count++;nodes->bytes=chunk->payload;nodes->len=chunk->size;return 1;
}
static int load_nodes(const UgAssets *a,const GcEvent *e,UgBuf *buffer,FeNodes *nodes) {
    char path[768],error[160];memset(nodes,0,sizeof *nodes);memset(buffer,0,sizeof *buffer);
    snprintf(path,sizeof path,"%s/TRACKS/ROUTES%s/Paths%d.bin",a->dir,e->region,e->id);
    if(!ug_bundle_read(path,buffer,error,sizeof error))return 0;
    return ug_chunks_walk(buffer->data,buffer->len,find_nodes,nodes,error,sizeof error) && nodes->count==1;
}
uint32_t fet_event_name(const GameCatalog *cat,const UgAssets *a,const GcEvent *e,int *map_id) {
    if(map_id)*map_id=0;
    if(fet_name_is_real(ug_strtab_get(&a->strings,e->name_key))){if(map_id)*map_id=e->id;return e->name_key;}
    UgBuf source={0};FeNodes nodes;
    if(!load_nodes(a,e,&source,&nodes)){ug_buf_free(&source);return 0;}
    const char *match=NULL;uint32_t key=0;int map=0,ambiguous=0;
    for(int j=0;j<cat->nev;j++) {
        const GcEvent *candidate=&cat->ev[j];
        const char *name=ug_strtab_get(&a->strings,candidate->name_key);
        if(candidate->kind!=e->kind || strcmp(candidate->region,e->region) || !fet_name_is_real(name))continue;
        UgBuf other={0};FeNodes other_nodes;
        if(load_nodes(a,candidate,&other,&other_nodes) &&
           fet_same_layout(nodes.bytes,nodes.len,other_nodes.bytes,other_nodes.len)) {
            if(match && strcmp(match,name))ambiguous=1;
            else if(!match){match=name;key=candidate->name_key;map=candidate->id;}
        }
        ug_buf_free(&other);
    }
    ug_buf_free(&source);
    if(ambiguous)return 0;
    if(map_id)*map_id=map;
    return key;
}
static void resolve_names(FeChoice *c,const UgAssets *a) {
    for(int k=0;k<c->nevents;k++)c->track_name_keys[k]=fet_event_name(c->cat,a,&c->cat->ev[c->event_indices[k]],&c->track_map_ids[k]);
}
typedef struct {UgTexLib lib;int failed;} FeMapLoad;
static int map_chunk(void *user,const UgChunkRef *chunk) {
    FeMapLoad *load=user;
    if(chunk->id!=0xb3300000u)return 0;
    char error[160];if(!ug_texpack_parse(&load->lib,chunk,error,sizeof error))load->failed=1;
    return 1;
}
static void load_maps(FeChoice *c,UgAssets *a) {
    for(int k=0;k<c->nevents;k++) {
        int id=c->track_map_ids[k];c->map_textures[k]=0;if(!id)continue;
        char name[48];snprintf(name,sizeof name,"TRACKMAP%d",id);
        int tex=gv_texture(a,ug_hash_upper(name));
        if(!tex && c->nmap_buffers<GC_MAX_EVENTS) {
            UgBuf data={0};char path[768],error[160];
            snprintf(path,sizeof path,"%s/TRACKS/TRACKMAP%d.BIN",a->dir,id);
            if(ug_bundle_read(path,&data,error,sizeof error)) {
                FeMapLoad load={0};ug_texlib_init(&load.lib);
                int ok=ug_chunks_walk(data.data,data.len,map_chunk,&load,error,sizeof error);
                if(ok && !load.failed && load.lib.n>0) {
                    int before=a->tex.n,total=before+load.lib.n;
                    UgTexture *grown=realloc(a->tex.t,(size_t)total*sizeof *grown);
                    if(grown) {
                        a->tex.t=grown;a->tex.cap=total;
                        for(int i=0;i<load.lib.n;i++) {
                            a->tex.t[a->tex.n++]=load.lib.t[i];
                            snprintf(a->tex.t[a->tex.n-1].source,sizeof a->tex.t[0].source,"%.639s",path);
                        }
                        load.lib.n=0;c->map_buffers[c->nmap_buffers++]=data;data=(UgBuf){0};
                        ug_texlib_index(&a->tex);tex=gv_texture(a,ug_hash_upper(name));
                    }
                }
                ug_texlib_free(&load.lib);ug_buf_free(&data);
            }
        }
        if(tex) {
            UgTexture *map=&a->tex.t[tex-1];
            if(map->fmt==UG_PF_DXT3 && fet_map_opaque(map->rgba,(size_t)map->w*map->h))map->opaque_mips=1;
        }
        c->map_textures[k]=tex;
    }
}
void fet_free(FeChoice *c) {
    if(!c)return;
    for(int i=0;i<c->nmap_buffers;i++)ug_buf_free(&c->map_buffers[i]);
    c->nmap_buffers=0;
}
static int validate(GvScreen *s,int set) {
    for(int i=0;i<fe_binding_sets[set].count;i++)
        if(fe_identity_find(s->pk,&fe_binding_sets[set].identity[i])<0) {
            snprintf(s->status,sizeof s->status,"%s: identity mismatch",s->name);return 0;
        }
    return 1;
}
static int event_unlocked(const FeChoice *c,int id) {
    const CareerData *cd=c->track_career_data;
    const CareerState *state=c->track_career_state;
    if(!cd)return 1;
    for(int i=0;i<cd->nrace;i++) {
        const CdRace *race=&cd->race[i];
        for(int j=0;j<race->nheat && j<4;j++) if(race->heat[j].track==id) {
            if(race->heat[j].dir&2)return 1;
            if(state)for(int k=0;k<state->nrec;k++)
                if(state->rec[k].hash==race->name_hash && (state->rec[k].flags&CR_REC_WON))return 1;
            break;
        }
    }
    return 0;
}
int fet_selected_unlocked(const FeChoice *c) {
    return c && c->selected>=0 && c->selected<c->nevents && !c->event_locked[c->selected];
}
int fet_build_events(FeChoice *c) {
    static const uint32_t flags[]={0,1,4,2,8,0x800,0x2000};
    if(!c || !c->cat)return 0;
    c->nevents=0;
    for(int locked=0;locked<2;locked++)for(int i=0;i<c->cat->nev;i++) {
        const GcEvent *e=&c->cat->ev[i];int outrun=c->network && c->kind==LAN_RACE_OUTRUN;
        int match=outrun?(e->id>=4091 && e->id<=4094):
            c->kind>=1 && c->kind<=6 && (c->cat->retail_events ? !!(e->flags&flags[c->kind]) : e->kind==c->kind);
        int is_locked=!outrun && !event_unlocked(c,e->id);
        if(match && c->split_session && !c->network && c->kind==N2_RACE_DRIFT && !e->downhill)match=0;
        if(match && is_locked==locked && (!c->network || (e->id!=4000 && e->id!=4801))) {
            int n=c->nevents++;c->event_indices[n]=i;c->event_locked[n]=(uint8_t)is_locked;
        }
    }
    if(!c->nevents)return 0;
    int remembered=c->network?c->network_event:(c->kind>=1 && c->kind<=6?c->remembered[c->kind]:0);
    c->selected=0;
    for(int k=0;k<c->nevents;k++)if(c->cat->ev[c->event_indices[k]].id==remembered &&
        (c->network || !c->event_locked[k])){c->selected=k;break;}
    if(c->network && c->kind==LAN_RACE_OUTRUN){
        uint32_t district=lor_district(c->outrun_seed,LOR_NONE);
        for(int k=0;k<c->nevents;k++)if((uint32_t)c->cat->ev[c->event_indices[k]].id==district)c->selected=k;
    }
    c->event_index=c->event_indices[c->selected];
    if(c->network)c->network_event=c->cat->ev[c->event_index].id;
    else if(c->kind>=1 && c->kind<=6)c->remembered[c->kind]=c->cat->ev[c->event_index].id;
    return 1;
}
int fet_open(FeChoice *c,GvScreen *s,UgAssets *a,int options) {
    if(!c->cat){snprintf(s->status,sizeof s->status,"event catalogue unavailable");return 0;}
    if(!fet_build_events(c)){snprintf(s->status,sizeof s->status,"no events for race kind %d",c->kind);return 0;}
    if(c->kind!=LAN_RACE_OUTRUN){resolve_names(c,a);load_maps(c,a);c->resolved_kind=c->kind;c->resolved_network=c->network;}
    const char *pkg=options?"UI_QRModeOptions.fng":"UI_QRTrackSelect.fng";
    if(!gv_screen_load(s,a,pkg) || !validate(s,options?2:0))return 0;
    if(c->network && c->cat->ev[c->event_index].circuit && c->laps<lan_event_min_laps(c->kind))c->laps=lan_event_min_laps(c->kind);
    if(options)return gv_list_bind_rows(&c->list,s);
    return 1;
}
/* Quick Race option rows. Retail has one page (0x4e2c70); its per-mode builders are circuit 0x4ccf60,
 * sprint 0x4cd2d0, drag 0x4cd530, drift 0x4cd7a0, street cross and URL 0x4b47b0. A row that does not
 * apply is left out. Rows held by Lap KO stay listed but disabled (0x4b3e02, 0x4b38f1). An option value
 * of -1 uses the default of the selected event. */
enum { ROW_LAPS, ROW_DIR, ROW_KO, ROW_DIFF, ROW_OPP, ROW_TRAFFIC, ROW_CATCH, ROW_LOCK, ROW_PASSWORD, ROW_CONFIRM, ROW_POINTS, ROW_TIME, ROW_MAX };
static const GcEvent *current_event(const FeChoice *c) {
    return c->cat && c->event_index>=0 && c->event_index<c->cat->nev
        ? &c->cat->ev[c->event_index] : NULL;
}

static int cur_downhill(const FeChoice *c) {
    const GcEvent *event=current_event(c);
    return event && event->downhill;
}

static int qr_max_opponents(int kind,int id,int downhill) {
    if(kind==N2_RACE_DRIFT && downhill)return 0;
    if(kind==N2_RACE_DRAG && id==4402)return 2;
    return kind==N2_RACE_URL?5:3;
}

/* The original's new profile starts each mode at Minimum traffic, drift at Moderate. */
static int traffic_level(int kind,int traffic){return traffic<0?(kind==N2_RACE_DRIFT?2:1):traffic;}

RrOptions fet_race_options(RrOptions rules,int kind,int id,int downhill,int allows_reverse) {
    int max=qr_max_opponents(kind,id,downhill);
    if(rules.opponents<0)rules.opponents=max;
    if(rules.opponents>max)rules.opponents=max;
    rules.traffic=traffic_level(kind,rules.traffic);
    rules.reverse=rules.reverse && allows_reverse;
    rules.lap_knockout=rules.lap_knockout && kind==N2_RACE_CIRCUIT;
    if(rules.lap_knockout)rules.opponents=3;
    return rules;
}

int fet_opponent_car(const GameCatalog *catalog,const char *player,int row_region,uint32_t *seed) {
    static const unsigned char regular[2][26]={
        {27,19,15,22,13,11,16,21,2,14,30,28,26,4,29,3,1,0,24,23,20,17,12,25,5,18},
        {27,19,15,22,13,11,16,21,2,14,30,28,26,4,29,3,1,0,24,23,20,17,12,25,7,6}
    };
    static const unsigned char utility[]={8,9,10};
    const GcCar *ride=NULL;
    for(int i=0;i<catalog->ncar;i++)
        if(!strcmp(catalog->car[i].name,player))ride=&catalog->car[i];
    int suv=ride && ride->retail_type>=8 && ride->retail_type<=10;
    const unsigned char *types=suv?utility:regular[!!row_region];
    int pool[26],n=suv?3:26,count=0;
    for(int i=0;i<n;i++) {
        pool[i]=-1;
        for(int j=0;j<catalog->ncar;j++) {
            const GcCar *car=&catalog->car[j];
            if(car->retail_type!=types[i] || car->traffic || !car->rated || !isfinite(car->rating[1]))continue;
            pool[i]=j;
            if(car!=ride)count++;
            break;
        }
    }
    if(!count)return -1;
    int scored=ride && ride->opponent_scored && isfinite(ride->opponent_score);
    for(int i=0;i<n && scored;i++)
        if(pool[i]>=0 && &catalog->car[pool[i]]!=ride &&
           (!catalog->car[pool[i]].opponent_scored || !isfinite(catalog->car[pool[i]].opponent_score)))scored=0;
    float ceiling=scored ? ride->opponent_score :
        ride && ride->rated && isfinite(ride->rating[1]) ? ride->rating[1] : 1.0f;
    for(int i=0;i<n;i++) {
        int j=(int)(*seed%(unsigned)n);
        uint32_t x=*seed^UINT32_C(0x1d872b41);
        uint32_t y=(x>>5)^x;
        *seed=(y<<27)^y^x;
        int tmp=pool[i];pool[i]=pool[j];pool[j]=tmp;
    }
    /* Fall back to the stock top-speed rating if a score is unavailable. */
    float tolerance=0.006f;
    for(;;) {
        for(int i=0;i<n;i++) {
            if(pool[i]<0 || &catalog->car[pool[i]]==ride)continue;
            if((scored ? catalog->car[pool[i]].opponent_score : catalog->car[pool[i]].rating[1])<=ceiling+tolerance)return pool[i];
        }
        tolerance*=2.0f;
    }
}

/* Lap KO sets three laps and a full field and holds both rows (0x4b4066..0x4b4081). */
static int row_enabled(const FeChoice *c,int id) {
    int held=!c->network && c->kind==N2_RACE_CIRCUIT && c->rules.lap_knockout;
    return !(held && (id==ROW_LAPS || id==ROW_OPP));
}
static int row_ids(const FeChoice *c,int *ids) {
    const GcEvent *event=current_event(c);
    int n=0,downhill=c->kind==N2_RACE_DRIFT && cur_downhill(c);
    if(c->network && c->lan_create) {
        ids[n++]=ROW_LOCK;
        if(c->password_on){ids[n++]=ROW_PASSWORD;ids[n++]=ROW_CONFIRM;}
    }
    if(c->network && c->kind==LAN_RACE_OUTRUN){
        ids[n++]=ROW_POINTS;ids[n++]=ROW_TIME;return n; /* 0x4b4320..0x4b43df */
    }
    if(event && event->allows_reverse)ids[n++]=ROW_DIR;
    if(c->network) {        /* 0x4b41c0: no traffic, difficulty or computer opponents; no lap row on point-to-point courses */
        if(c->kind==N2_RACE_CIRCUIT || c->kind==N2_RACE_URL || c->kind==N2_RACE_STREETX || (c->kind==N2_RACE_DRIFT && !downhill))ids[n++]=ROW_LAPS;
        return n;
    }
    switch(c->kind) {
    case N2_RACE_CIRCUIT: ids[n++]=ROW_KO;ids[n++]=ROW_LAPS;ids[n++]=ROW_TRAFFIC;break;
    case N2_RACE_SPRINT: ids[n++]=ROW_TRAFFIC;break;
    case N2_RACE_DRAG:      /* 0x4cd5fb: no traffic row on events 4211..4223 */
        if(!event || event->id<4211 || event->id>4223)ids[n++]=ROW_TRAFFIC;
        break;
    case N2_RACE_DRIFT: if(!downhill)ids[n++]=ROW_LAPS;break;
    default: ids[n++]=ROW_LAPS;break;
    }
    if(!downhill)ids[n++]=ROW_OPP;
    ids[n++]=ROW_DIFF;
    if(c->kind!=N2_RACE_DRIFT)ids[n++]=ROW_CATCH;
    else if(downhill)ids[n++]=ROW_TRAFFIC;
    return n;
}
int fet_password_entry(const FeChoice *c) {
    int ids[ROW_MAX], n=row_ids(c,ids);
    if(c->option<0 || c->option>=n)return 0;
    return ids[c->option]==ROW_PASSWORD?1:ids[c->option]==ROW_CONFIRM?2:0;
}
int fet_password_valid(const FeChoice *c) {
    return !c->password_on || (lan_text_valid(c->password,LAN_PASSWORD-1) && strlen(c->password)>=3 &&
        !strcmp(c->password,c->confirmation));
}
int fet_row_count(const FeChoice *c){int ids[ROW_MAX];return row_ids(c,ids);}
int fet_row_enabled(const FeChoice *c,int row){
    int ids[ROW_MAX],n=row_ids(c,ids);return row>=0&&row<n&&row_enabled(c,ids[row]);
}
static int clampi(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static int wrapi(int v,int lo,int hi){return v<lo?hi:v>hi?lo:v;}
/* Every value wraps: laps 1..10 0x4b3d60, difficulty 0x4b3960, traffic 0x4b3ad0, opponents 0x4b37f0;
 * the two-way rows toggle in either direction (0x4b3a10, 0x4b4020, 0x4b40e0). */
static void row_change(FeChoice *c,int id,int dir) {
    RrOptions *r=&c->rules;
    switch(id) {
    case ROW_LOCK: c->password_on=!c->password_on;break;
    case ROW_POINTS: {
        static const uint8_t values[]={10,20,30,40,50,100,0};int k=0;
        while(k<6 && values[k]!=c->outrun_target)k++;
        c->outrun_target=values[(k+dir+7)%7];break;
    }
    case ROW_TIME: {
        static const uint8_t values[]={0,2,5,8,10};int k=0;
        while(k<4 && values[k]!=c->outrun_minutes)k++;
        c->outrun_minutes=values[(k+dir+5)%5];break;
    }
    case ROW_LAPS: c->laps=wrapi(c->laps+dir,c->network?lan_event_min_laps(c->kind):1,10);break;
    case ROW_DIFF: c->difficulty=wrapi(c->difficulty+dir,0,2);break;
    case ROW_DIR: r->reverse=!r->reverse;break;
    case ROW_KO: r->lap_knockout=!r->lap_knockout;if(r->lap_knockout){r->opponents=3;c->laps=3;}break;
    case ROW_OPP: {
        const GcEvent *event=current_event(c);
        int max=qr_max_opponents(c->kind,event?event->id:0,cur_downhill(c));
        int count=r->opponents<0?max:clampi(r->opponents,0,max);
        count+=dir;
        r->opponents=count<0?max:count>max?0:count;
        break;
    }
    case ROW_TRAFFIC: r->traffic=wrapi(traffic_level(c->kind,r->traffic)+dir,0,3);break;
    case ROW_CATCH: r->catch_up=r->catch_up==0;break;
    }
}
void fet_move(FeChoice *c,int dir,int vertical,int options) {
    if(options) {
        int ids[ROW_MAX],n=row_ids(c,ids);
        if(c->option<0||c->option>=n)c->option=0;
        if(vertical) {
            for(int k=1;k<=n;k++) {
                int row=((c->option+(dir<0?-k:k))%n+n)%n;
                if(row_enabled(c,ids[row])){c->option=row;break;}
            }
        } else if(row_enabled(c,ids[c->option]))row_change(c,ids[c->option],dir);
    } else {
        int previous=c->event_index;
        c->selected+=dir;
        if(c->selected<0)c->selected=0;
        if(c->selected>=c->nevents)c->selected=c->nevents-1;
        if(c->selected>=0)c->event_index=c->event_indices[c->selected];
        if(c->event_index!=previous)c->rules.reverse=0;
        if(c->network)c->network_event=c->cat->ev[c->event_index].id;
        else if(c->kind>=1 && c->kind<=6)c->remembered[c->kind]=c->cat->ev[c->event_index].id;
    }
}
static const char *caption(FeChoice *c,const GvScreen *s,const char *key) {
    const char *t=s->assets&&s->assets->have_strings?ug_strtab_get(&s->assets->strings,ug_hash_upper(key)):NULL;
    if(t)return t;
    snprintf(c->track_status,sizeof c->track_status,"caption %s unavailable",key);   /* no guessed label */
    return "";
}
/* Points for drifting, else the time, truncated to hundredths; "0.00" without a record (0x577240). */
static void best_text(FeChoice *c,const GcEvent *e) {
    int drift=c->kind==N2_RACE_DRIFT;
    double best=lap_record(c->records,e->id,c->rules.reverse && e->allows_reverse,drift);
    unsigned cs=(unsigned)(best*100+.0001);
    if(drift)snprintf(c->best,sizeof c->best,"%.0f",best);
    else if(cs<6000)snprintf(c->best,sizeof c->best,"%u.%02u",cs/100,cs%100);
    else snprintf(c->best,sizeof c->best,"%u:%02u.%02u",cs/6000,cs/100%60,cs%100);
}
/* Scroll dot and arrows of the track and car rows. The packages author them at sample places; the original
 * shows the place in the list and hides the arrow at its end (retail captures r04-trackselect, r06-carselect). */
void fet_rail(GvScreen *s,int count,int current) {
    int rail=ug_scene_find_name(&s->scene,ug_hash_upper("ScrollBar_Backing"));
    int lot=rail<0;
    /* UI_CareerCarLot uses its own backing, tab and arrow identities. */
    if(lot)rail=ug_scene_find_name(&s->scene,0x66eaf210u);
    if(rail<0)return;
    const UgNode *n=&s->scene.nodes[rail];
    GuiCarousel all;gc_init(&all,n->obj->size[0]);
    all.rail_cx=n->we;all.rail_cy=n->wf;all.n=count;all.cur=current;
    if(!lot)gv_carousel_rail(s,&all);
    else {
        int tab=ug_scene_find_name(&s->scene,0x95043b2du);
        int left=ug_scene_find_name(&s->scene,0x42aa46bcu);
        int right=ug_scene_find_name(&s->scene,0x42aa46bdu);
        s->scene.nodes[rail].app_hidden=!gc_tab_visible(&all);
        if(tab>=0) {
            s->scene.nodes[tab].app_hidden=!gc_tab_visible(&all);
            if(gc_tab_visible(&all))ug_scene_app_set_world_pos(&s->scene,tab,gc_tab_x(&all),s->scene.nodes[tab].wf);
        }
        if(left>=0)s->scene.nodes[left].app_hidden=!gc_left_arrow_visible(&all);
        if(right>=0)s->scene.nodes[right].app_hidden=!gc_right_arrow_visible(&all);
    }
}
void fet_sync(FeChoice *c,GvScreen *s,float ms,int options) {
    if(options) {
        int ids[ROW_MAX],n=row_ids(c,ids);
        GvListRow rows[ROW_MAX];static char opp[16];   /* the scene keeps the pointer */
        static const char *diff[]={"QR_DIFFICULTY_EASY","QR_DIFFICULTY_MEDIUM","QR_DIFFICULTY_HARD"};
        static const char *fallback[]={"Easy","Medium","Hard"};
        static const char *traf[]={"TRAFFIC_NONE","TRAFFIC_LIGHT","TRAFFIC_MEDIUM","TRAFFIC_HEAVY"};
        c->track_status[0]=0;
        snprintf(c->laps_text,sizeof c->laps_text,"%d",c->laps);
        const GcEvent *event=current_event(c);
        RrOptions rules=fet_race_options(c->rules,c->kind,event?event->id:0,
                                         cur_downhill(c),event && event->allows_reverse);
        for(int i=0;i<n;i++) {
            const RrOptions *r=&rules;
            rows[i].enabled=row_enabled(c,ids[i]);rows[i].value="";
            switch(ids[i]) {
            case ROW_POINTS: /* 0x4b3646, 0x4b3661 */
                rows[i].label=gv_text(s->assets,0x81caa8e6u,"Number of Points to Win");
                snprintf(c->outrun_points,sizeof c->outrun_points,"%u",c->outrun_target);
                rows[i].value=c->outrun_target?c->outrun_points:gv_text(s->assets,0x2f8344eau,"Unlimited");break;
            case ROW_TIME: /* 0x4b36f6, 0x4b3710, 0x4b3726 */
                rows[i].label=gv_text(s->assets,0xfe407a18u,"Time Limit");
                snprintf(c->outrun_time,sizeof c->outrun_time,"%u %s",c->outrun_minutes,gv_text(s->assets,0x542110c3u,"minutes"));
                rows[i].value=c->outrun_minutes?c->outrun_time:gv_text(s->assets,0x53b157fcu,"None");break;
            case ROW_LOCK: rows[i].label=gv_text(s->assets,0x744a80a7u,"Password Protection");rows[i].value=gv_text(s->assets,c->password_on?0xf770u:0x61cu,c->password_on?"Yes":"No");break;
            case ROW_PASSWORD: rows[i].label=gv_text(s->assets,0x9953843bu,"Password");rows[i].value=c->password[0]?"*******":gv_text(s->assets,0xbb298a80u,"");break;
            case ROW_CONFIRM: rows[i].label=gv_text(s->assets,0x97cb518bu,"Confirm Password");rows[i].value=c->confirmation[0]?"*******":gv_text(s->assets,0xbb298a80u,"");break;
            case ROW_LAPS: rows[i].label=caption(c,s,"QR_OPT_LAPS");rows[i].value=c->laps_text;break;
            case ROW_DIR: rows[i].label=caption(c,s,"TRACK_DIRECTION");
                rows[i].value=caption(c,s,r->reverse?"TRACK_DIRECTION_REVERSE":"TRACK_DIRECTION_FORWARD");break;
            case ROW_KO: rows[i].label=caption(c,s,"QR_OPT_LAP_KO");
                rows[i].value=caption(c,s,r->lap_knockout?"UI_COMMON_ON":"UI_COMMON_OFF");break;
            case ROW_DIFF: rows[i].label=caption(c,s,"QR_OPT_DIFFICULTY");
                rows[i].value=gv_text(s->assets,ug_hash_upper(diff[c->difficulty]),fallback[c->difficulty]);break;
            case ROW_OPP: rows[i].label=caption(c,s,"QR_OPT_OPPONENTS");
                snprintf(opp,sizeof opp,"%d",r->opponents);rows[i].value=opp;break;
            case ROW_TRAFFIC: rows[i].label=caption(c,s,"QR_OPT_TRAFFIC_LEVEL");
                rows[i].value=caption(c,s,traf[r->traffic]);break;
            case ROW_CATCH: rows[i].label=caption(c,s,"QR_OPT_CATCH_UP");
                rows[i].value=caption(c,s,r->catch_up==0?"UI_COMMON_OFF":"UI_COMMON_ON");break;
            }
        }
        gv_list_sync_rows(&c->list,rows,n,c->option,ms);
        /* 0x4ef4cd: the title comes from the exe, not from the sheet. */
        if(c->list.header>=0)s->scene.nodes[c->list.header].text_override=
            gv_text(s->assets,0x47597606u,"Quick Race Game Options");
        return;
    }
    if(c->event_index<0 || !c->cat)return;
    const GcEvent *e=&c->cat->ev[c->event_index];
    const char *caption=ug_strtab_get(&s->assets->strings,c->track_name_keys[c->selected]);
    if(!fet_name_is_real(caption))caption="";
    c->track_status[0]=0;
    if(!*caption || !c->map_textures[c->selected])
        snprintf(c->track_status,sizeof c->track_status,"%s",gv_text(s->assets,0xc1ed97cfu,"Load Failed"));
    /* 0x4ce336: miles or kilometres by the profile's speedometer units. */
    best_text(c,e);
    snprintf(c->distance,sizeof c->distance,"%.2f %s",e->length_m/1000.0*(c->metric?1.0:0.6213712),
             c->metric?gv_text(s->assets,0xb5d640b1u,"km"):gv_text(s->assets,0xac3a4f4cu,"mi"));
    static const char *modes[]={"","QR_CIRCUIT","QR_SPRINT","QR_DRAG","QR_DRIFT","QR_STREET_CROSS","QR_URL"};
    int backing=ug_scene_find_name(&s->scene,ug_hash_upper("U2_CarSelect_icon_backing"));
    int pool_slot=0;
    for(int i=0;i<s->scene.n;i++) {
        UgNode *n=&s->scene.nodes[i];
        if(n->obj->guid==0xe2501)n->app_hidden=1;
        /* FrontB UI_QRTrackSelect: untextured cell placeholder, behind the backing.
         * Retail r04-trackselect.png shows the backing without this white quad. */
        if(n->obj->guid==0xddfc3 && n->obj->name_hash==0x1cf6f873u)n->app_hidden=1;
        if(n->obj->guid==0xe231b)n->text_override=gv_text(s->assets,ug_hash_upper(modes[c->kind]),"");
        if(n->obj->guid==0xe231c){n->text_override=c->distance;n->app_hidden=e->length_m<=0;}
        /* The best line (0x4ce3b4..0x4ce49f): caption 0xe2103 by kind of race, value 0xe231d. Retail 1.2 shows
         * "0.00" with no stored lap (reports/parity/retail-vm/r04-trackselect.png). */
        if(n->obj->guid==0xe2103)n->text_override=gv_text(s->assets,c->kind==N2_RACE_DRIFT?0x3b7b9567u:
            c->kind==N2_RACE_SPRINT || c->kind==N2_RACE_DRAG?0xdb0c5efdu:0x3b4a1ecbu,"");
        if(n->obj->guid==0xe231d)n->text_override=c->best;
        /* [inferred] 0xe4ee6 is a parentless 256x256 U2_Menu_Box authored at (175,256), half below the
         * frame; retail 1.2 draws nothing over the info panel there (same capture). */
        if(n->obj->guid==0xe4ee6)n->app_hidden=1;
        if(n->obj->guid==0xdf142)n->text_override=caption;
        /* Retail 0x4cdf4e selects an icon per list entry; 0x4cdf6d applies it. */
        if(n->obj->name_hash==0xf5ff3dbc) {
            int offset=pool_slot++-1, entry=c->selected+offset, tex=0;
            if(entry>=0 && entry<c->nevents) {
                const GcEvent *item=&c->cat->ev[c->event_indices[entry]];
                tex=gv_texture(s->assets,c->event_locked[entry]?0xf05704acu:gcat_track_icon(item->area,c->kind));
                if(!tex)tex=gv_texture(s->assets,0x74ce8c0bu); /* retail 0x4cdf62 */
            }
            n->app_hidden=offset < -1 || offset > 1 || !tex || backing<0;
            if(!n->app_hidden) {
                n->tex_override=tex;
                ug_scene_app_set_size(&s->scene,i,offset?GC_ITEM_W*GC_SMALL:GC_ITEM_W,
                                      offset?GC_ITEM_H*GC_SMALL:GC_ITEM_H);
                ug_scene_app_set_world_pos(&s->scene,i,s->scene.nodes[backing].we+offset*GC_PITCH,s->scene.nodes[backing].wf);
            }
        }
        if(n->obj->guid==0xe2305) {
            int tex=c->map_textures[c->selected];
            n->tex_override=tex;n->app_hidden=!tex;
        }
    }
    fet_rail(s,c->nevents,c->selected);
    ug_scene_relayout(&s->scene);
}
