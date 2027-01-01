#ifndef OPENUG2_LAN_OUTRUN_WORLD_H
#define OPENUG2_LAN_OUTRUN_WORLD_H
/* World ownership stays with the ordinary launch/residency/countdown path. */
static inline int ng_outrun_arm(NetRace *g,World *w,const char *root,int event,char *error,size_t cap) {
    const lan_outrun *s=ng_outrun(g);if(!s)return 0;
    (void)world_race_start_direction(w,root,event,1,0,error,cap);
    /* No race corridor/finish: LAN Outrun explicitly disables traffic
     * (0x53FE1D / 0x53FD44); district boundaries remain untraced. */
    world_set_mode(w,MODE_FREEROAM,-1);w->city.active_ev=event;
    WRace *r=&w->city.race;
    r->active=r->grid_named && r->ngrid>=(int)s->count;
    r->kind=LAN_RACE_OUTRUN;r->ngate=0;
    if(!r->active && error && cap)snprintf(error,cap,"Outrun numbered starting grid unavailable");
    return r->active;
}
static inline int ng_outrun_place(const NetRace *g,const World *w,const N2Scene *scene,
                                 int slot,float pos[3],float *heading) {
    const lan_outrun *s=ng_outrun(g);int id=ng_outrun_id(g,slot);
    if(!s || id<0 || !s->grid[id] || s->grid[id]>(unsigned)w->city.race.ngrid)return 0;
    const float *grid=w->city.race.grid[s->grid[id]-1];
    memcpy(pos,grid,3*sizeof *pos);*heading=w->city.race.grid_heading;
    /* Retain authored XY; use the existing marker-ground check for Z.
     * Failed support seeds residency but never releases the loaded barrier. */
    return world_race_grid_ground(scene,&w->city.ev[w->city.race.ev],grid,&pos[2]);
}
static inline int ng_outrun_prepare(NetRace *g,World *w,const N2Scene *scene,N2Path *path,
                                   AiCar *cars,AiRace *drivers,AiCar *player) {
    free(path->xy);*path=(N2Path){0};memset(drivers,0,N_RACE_AI*sizeof *drivers);
    if(!ng_outrun_place(g,w,scene,lan_slot(g->lan),player->pos,&player->head))return -1;
    for(int k=0;k<g->cars;k++) {
        if(!ng_outrun_place(g,w,scene,g->player[k],cars[k].pos,&cars[k].head))return -1;
        cars[k].vel[0]=cars[k].vel[1]=cars[k].spd=0;cars[k].ride_ready=0;
        drivers[k].progress=w->city.race;
    }
    return g->cars;
}
static inline void ng_outrun_launch(NetRace *g,const GameCatalog *cat,GameFlow *flow) {
    if(!ng_outrun(g) || (flow->state!=GF_RUNNING && flow->state!=GF_WAIT_RACE))return;
    uint32_t district=lan_outrun_load(g->lan);if(!district)return;
    GfLaunch launch=flow->launch;
    for(int i=0;i<cat->nev;i++)if((uint32_t)cat->ev[i].id==district) {
        launch.event_id=(int)district;launch.laps=1;
        for(int r=0;r<cat->nregion;r++)if(!strcmp(cat->region[r].stem,cat->ev[i].region))
            snprintf(launch.track,sizeof launch.track,"%s",cat->region[r].track);
        g->outrun_loading=1;gf_start(flow,&launch);return;
    }
    /* Missing local course: leave through the ordinary network quit path. */
    lan_leave(g->lan);gf_pause_action(flow,FE_ACTION_QUIT);snprintf(g_dbg.race_error,sizeof g_dbg.race_error,"Outrun district %u unavailable",district);
}
/* A later district may lose the host after it is armed and before GO.
 * Only the matching world can use the normal results flow. A pending
 * track switch might still expose the previous district. */
static inline int ng_outrun_loaded_result(const NetRace *g,const GameFlow *flow,
                                           const WRace *race,uint32_t armed) {
    return g->outrun_ended && g->outrun_end.round>1 &&
           g->outrun_end.phase>=LOR_MATCH_OVER && g->outrun_end_own>=0 &&
           (flow->state==GF_WAIT_RACE || flow->state==GF_RUNNING) &&
           race->active && race->kind==LAN_RACE_OUTRUN && armed==g->outrun_end.district;
}
/* Results/host loss may arrive without any further simulation ticks. */
static inline void ng_outrun_finish(const NetRace *g,WRace *race,int *state,int *place) {
    if(!g->outrun_ended || !race->active || race->kind!=LAN_RACE_OUTRUN)return;
    const lan_outrun *s=&g->outrun_end;int own=g->outrun_end_own;
    *place=own>=0?log_place(s,(unsigned)own):0;*state=2;race->finished=1;
}
static inline void ng_outrun_results(const NetRace *g,PostRaceInfo *info) {
    if(!g->outrun_ended)return;
    const lan_outrun *s=&g->outrun_end;int own=g->outrun_end_own;
    info->kind=LAN_RACE_OUTRUN;info->have_standings=1;info->have_url_standings=0;
    info->standing_count=(int)s->count;info->finish_place=own>=0?log_place(s,(unsigned)own):0;
    info->have_top_speed=info->have_average_speed=info->have_best_lap=0;
    for(unsigned i=0;i<s->count;i++) {
        PostRaceStanding *row=&info->standing[i];
        row->place=log_place(s,i);row->points=s->points[i];row->status=PR_STAND_FINISHED;
        snprintf(row->name,sizeof row->name,"%s",g->outrun_roster[i].name);
        snprintf(row->car,sizeof row->car,"%s",g->outrun_roster[i].car);
    }
}
static inline void ng_outrun_hud(NetRace *g,HudState *h,const float pos[3],const float vel[2],
                                float heading,const AiCar *cars,const AiRoadNet *roads,PauseMenu *menu) {
    const lan_outrun *s=ng_outrun(g);if(!s)return;
    int own=ng_outrun_id(g,g->own);if(own<0)return;
    lan_outrun_sample samples[4];ng_outrun_samples(g,pos,vel,heading,cars,roads,samples);
    h->network_outrun=1;h->have_outrun=1;h->outrun_lead_m=(float)log_gap(s,(unsigned)own,samples);
    h->imperial_units=(int)s->imperial;h->outrun_goal_m=s->imperial?304.9f:300;
    h->outrun_points=s->points[own];h->outrun_clock=s->minutes!=0;
    h->outrun_remaining_seconds=log_remaining(s);
    h->outrun_points_label=pause_menu_text(menu,0x70802830u,"Points");
    h->outrun_time_label=pause_menu_text(menu,0x001d380eu,"Time:");
    h->have_race_time=1;h->elapsed_seconds=s->tick/60.0;
    h->route_xy=NULL;h->route_n=0;h->route_next=-1;h->wrong_way=0;
    int row=0;
    for(int k=0;k<=g->cars;k++) {
        int id=k?ng_outrun_id(g,g->player[k-1]):own;if(id<0 || (k && s->left[id]))continue;
        h->leaderboard_name[row]=g->outrun_roster[id].name;
        h->leaderboard_progress[row]=-(float)id; /* stable rows, no invented live ranking */
        h->outrun_gaps[row++]=(float)sqrt(lor_len2(lor_sub(samples[id].position,samples[s->leader].position)));
    }
    h->leaderboard_count=row;
    /* 0x4DACD7-0x4DAD14, 0x4DAE60-0x4DAEA5: said once, when this player gains or loses the lead;
     * 0x4DADB2-0x4DADEA: the starting leader hears it before the start. */
    int lead=s->leader==(unsigned)own?2:1;
    if(lead!=g->outrun_lead) {
        if(lead==2 || g->outrun_lead) {g->outrun_lead_key=lead==2?0xbfd1936fu:0x9b2af3c7u;g->outrun_lead_serial++;}
        g->outrun_lead=lead;
    }
    h->outrun_lead_serial=g->outrun_lead_serial;
    h->outrun_lead_text=g->outrun_lead_serial?pause_menu_text(menu,g->outrun_lead_key,NULL):NULL;
    uint32_t key=g->now<g->outrun_message_until?g->outrun_message:0;
    if(s->phase==LOR_ABORTED)key=0x18daea6du;
    else if(lan_outrun_done(g->lan))key=s->winner==(unsigned)own?0xdc089c64u:0x5d1621b2u;
    h->race_over_text=key?pause_menu_text(menu,key,NULL):NULL;
}
#endif
