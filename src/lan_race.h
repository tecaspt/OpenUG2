/* lan_race.h - other people's cars in a race (docs/parity/M12-LAN.md). Included by main.c.
 *
 * As with split screen, another player takes one of the race's opponent slots, so drawing, contacts, places, the minimap and
 * the results need nothing new. The slot's pose comes from the network instead of a driver. */
#ifndef OPENUG2_LAN_RACE_H
#define OPENUG2_LAN_RACE_H
#include "lan.h"
#include "lan_cli.h"
#include "lan_event.h"
#include "lan_course.h"
#include "lan_timing.h"
#include "lan_drift_host.h"
#include "lan_outrun_game.h"
typedef struct NetRace {
    int on;                          /* asked for: 1 host, 2 join (command line); 3 = through the menus */
    int menus;                       /* the menus own the game (fe_lan.c); on follows its state */
    int want;                        /* host: start when this many are there (development option) */
    unsigned char address[4]; char name[LAN_NAME];
    Lan *lan; double now;
    int cars, player[N_RACE_AI];     /* opponent slot -> network player */
    LanVisual visual[N_RACE_AI]; int visual_ok[N_RACE_AI];
    LanPlayer last[N_RACE_AI];       /* what is known of them, also after they have left */
    int sent, state, own;            /* own: this player's number in the race */
    uint32_t flame_count;             /* own events, reset for each race */
    float flame_strength;
    int outrun_loading,outrun_z_valid;
    float outrun_z,outrun_vz,outrun_pitch;
    LanPlayer outrun_roster[4]; /* preserved when a guest leaves between districts */
    uint32_t outrun_message; double outrun_message_until;
    int outrun_lead; uint32_t outrun_lead_key; int outrun_lead_serial; /* 0 not seen yet, 1 behind, 2 ahead; the last lead message */
    lan_outrun outrun_end; int outrun_ended,outrun_end_own; /* the finished match: the host may reopen the room before the results are shown */
    int finish;                      /* race tick of this player's own finish, 0 before it */
    int timed,drift,quit_pending;
    uint32_t revision;
    LanCourse course[LAN_PLAYERS];
    LanDriftField drift_field;
    LanStandings results;
} NetRace;

static int ng_replayed(const NetRace *g) { return g->timed || g->drift; }

/* Every player uses the host's checkpoint planes. The game's own path
 * indices, grid and player progress belong to the local course. */
static int ng_replay_crossing(void *ctx,int slot,const LanCrossing *event,double elapsed) {
    NetRace *g=ctx;
    if(!g || slot<0 || slot>=LAN_PLAYERS || !isfinite(elapsed) || elapsed<0)return -1;
    double tick=floor(elapsed*PHYS_TICKRATE);
    return lan_course_cross(&g->course[slot],event,tick>=UINT32_MAX?UINT32_MAX:(uint32_t)tick);
}
static int ng_bind_course(NetRace *g,WRace *race,int circuit,AiRace *drivers) {
    const LanRace *settings=lan_race(g->lan);
    if(!settings || settings->revision!=g->revision || settings->kind!=race->kind ||
       settings->laps!=race->maxlaps)return 0;
    const LanPlayer *me=lan_player(g->lan,g->own);
    if(!me)return 0;
    if(me->loaded)return 1;
    if(lan_is_host(g->lan) && !lan_loading_course(g->lan)) {
        LanLayout layout;
        if(!lan_course_export(&layout,race,circuit) ||
           !lan_course_begin(&g->course[0],race,circuit,race->grid[0][0],race->grid[0][1]))return 0;
        for(int k=1;k<LAN_PLAYERS;k++)g->course[k]=g->course[0];
        if(g->drift) {
            if(!lan_drift_bind_host(g->lan,&layout,&g->drift_field,g->course))return 0;
        } else if(!lan_host_course(g->lan,&layout,ng_replay_crossing,g))return 0;
    }
    const LanLayout *layout=lan_loading_course(g->lan);
    if(!layout || !lan_course_apply(race,circuit,layout))return 0;
    for(int k=0;k<g->cars;k++)
        if(!lan_course_apply(&drivers[k].progress,circuit,layout))return 0;
    return 1;
}
static int ng_final(const NetRace *g) {
    return ng_replayed(g) && g->results.revision==g->revision &&
           g->results.by_score==g->drift && lan_standings_valid(&g->results,1);
}
static int ng_race_slot(const NetRace *g,int car) {
    return car>0 && car<=g->cars?g->player[car-1]:car==0?g->own:-1;
}
/* The HUD ranks recorded times even while the last car is still running.
 * The local actor index changes between machines. Room order does not. */
static int ng_timed_place(const NetRace *g,const RrRound *r,int car) {
    if(!r || r->count!=g->cars+1 || r->count>RR_MAX_CARS || car<0 || car>=r->count ||
       !r->done[car] || r->failed[car])return 0;
    int place=1,slot=ng_race_slot(g,car);
    for(int k=0;k<r->count;k++)
        if(r->done[k] && !r->failed[k] && (r->finish_time[k]<r->finish_time[car] ||
           (r->finish_time[k]==r->finish_time[car] && ng_race_slot(g,k)<slot)))place++;
    return place;
}
static void ng_results_poll(NetRace *g) {
    if(!ng_replayed(g) || ng_final(g))return;
    const LanStandings *s=lan_timed_results(g->lan,g->revision);
    if(!s || s->by_score!=g->drift || g->own<0 || g->own>=LAN_PLAYERS || !s->row[g->own].status)return;
    g->results=*s;
    for(int i=0;i<g->cars;i++) {
        const LanStanding *r=&s->row[g->player[i]];
        LanPlayer *p=&g->last[i];
        p->finished=r->status==LAN_ROW_FINISHED;p->finish_tick=r->tick;p->score=r->score;
        p->failed=r->status==LAN_ROW_ENGINE?LAN_FAIL_ENGINE:r->status==LAN_ROW_CRASH?LAN_FAIL_CRASH:0;
        p->quit=r->status==LAN_ROW_EMPTY || r->status==LAN_ROW_QUIT;
    }
}
static int ng_final_after(const NetRace *g,int a,int b) {
    int x=ng_race_slot(g,a),y=ng_race_slot(g,b);
    /* A player can leave after grid preparation but before GO. */
    if(x<0 || y<0)return x<0 && y>=0;
    if(!g->results.row[x].status || !g->results.row[y].status)
        return !g->results.row[x].status && (g->results.row[y].status || x>y);
    return lan_standings_after(&g->results,x,y);
}
/* Publish the same results before game flow and when the round is displayed.
 * Retain local lap history. Only the result rows come from the host. */
static void ng_results_settle(NetRace *g,RrRound *round,WRace *race,int *state,int *place) {
    if(!g->on || !ng_replayed(g) || !race->active || *state<1)return;
    const LanPlayer *p=lan_player(g->lan,g->own);
    if(!ng_final(g)) {
        if(lan_state(g->lan)==LAN_LOST || (p && p->quit)) {
            race->finished=1;race->failed=RR_FAIL_DNF;*place=0;*state=2;
        }
        return;
    }
    const LanStanding *own=&g->results.row[g->own];
    int rank=lan_standings_place(&g->results,g->own);
    if(g->drift)race->drift.bank=(float)own->score;
    for(int k=0;k<=g->cars && k<RR_MAX_CARS;k++) {
        const LanStanding *r=&g->results.row[ng_race_slot(g,k)];
        if(!round || k>=round->count)continue;
        round->done[k]=1;
        round->failed[k]=r->status!=LAN_ROW_FINISHED;
        round->finish_time[k]=(double)r->tick/PHYS_TICKRATE;
    }
    if(round && round->count==g->cars+1)round->ready=1;
    race->finished=1;
    race->failed=own->status==LAN_ROW_FINISHED?RR_FAIL_NONE:own->status==LAN_ROW_ENGINE?RR_FAIL_ENGINE:
                 own->status==LAN_ROW_CRASH?RR_FAIL_CRASH:RR_FAIL_DNF;
    *state=2;*place=race->failed?0:rank;
}

static inline const lan_outrun *ng_outrun(const NetRace *g) {
    return g->on?lan_outrun_state(g->lan):NULL;
}
static inline void ng_outrun_slots(const NetRace *g,int slots[4]) {
    for(unsigned i=0;i<4;i++)slots[i]=lan_outrun_slot(g->lan,i);
}
static inline int ng_outrun_id(const NetRace *g,int slot) {
    int slots[4];ng_outrun_slots(g,slots);
    return log_participant(ng_outrun(g),slots,slot);
}
static inline void ng_outrun_poll(NetRace *g) {
    const lan_outrun *s=ng_outrun(g);
    if(!s) {
        int participant;
        if(g->on && !g->outrun_ended &&
           (s=lan_outrun_result(g->lan,g->revision,g->own,&participant))) {
            g->outrun_end=*s;g->outrun_end_own=participant;g->outrun_ended=1;
        }
        return;
    }
    if(lan_slot(g->lan)>=0)g->own=lan_slot(g->lan);
    int own=ng_outrun_id(g,g->own),resync=0;
    for(unsigned i=0;i<s->count;i++) {
        const LanPlayer *p=lan_player(g->lan,lan_outrun_slot(g->lan,i));
        if(p)g->outrun_roster[i]=*p;
    }
    if(lan_outrun_done(g->lan) && !g->outrun_ended){g->outrun_end=*s;g->outrun_end_own=own;g->outrun_ended=1;}
    LanOutrunEvent events[LAN_OUTRUN_EVENTS];int n=lan_outrun_events(g->lan,events,&resync);
    if(resync){g->outrun_message=0;g->outrun_message_until=0;}
    for(int i=0;i<n;i++) {
        uint32_t key=log_message(events[i].kind,own,events[i].participant);
        if(key){g->outrun_message=key;g->outrun_message_until=g->now+3;}
        printf("lan outrun: round %u tick %u event %u participant %u%s\n",
            events[i].round,events[i].tick,events[i].kind,events[i].participant,resync?" resync":"");
    }
}
/* Samples indexed by compact rules ID. Cars are final simulation poses, never
 * render interpolation. 0x60B195-0x60B1A9: only the coordinator steps rules. */
static inline void ng_outrun_samples(const NetRace *g,const float pos[3],const float vel[2],
                                    float heading,const AiCar *cars,const AiRoadNet *roads,
                                    lan_outrun_sample out[4]) {
    const lan_outrun *s=ng_outrun(g);memset(out,0,4*sizeof *out);
    for(unsigned i=0;s && i<s->count;i++) {
        int slot=lan_outrun_slot(g->lan,i),k=0;
        LanPose p={.pos={pos[0],pos[1],pos[2]},.vel={vel[0]*60,vel[1]*60,g->outrun_vz},.heading=heading,.pitch=g->outrun_pitch};
        if(slot!=lan_slot(g->lan)) {
            for(;k<g->cars && g->player[k]!=slot;k++);
            if(k==g->cars)continue;
            memcpy(p.pos,cars[k].pos,sizeof p.pos);p.heading=cars[k].head;p.pitch=cars[k].ride.pitch;
            p.vel[0]=cars[k].vel[0]*60;p.vel[1]=cars[k].vel[1]*60;
            const LanPlayer *remote=lan_player(g->lan,slot);
            if(remote && remote->has_pose)p.vel[2]=remote->pose.vel[2];
        }
        out[i]=log_sample(&p,roads?roads->xy:NULL,roads?roads->next:NULL,roads?roads->n:0);
        const LanPlayer *owner=lan_player(g->lan,slot);
        out[i].present=owner && !owner->quit;
        out[i].terminal=owner && owner->failed;
    }
}
static inline void ng_outrun_tick(NetRace *g,const float pos[3],const float vel[2],
                                 float heading,const AiCar *cars,const AiRoadNet *roads) {
    if(!ng_outrun(g) || !lan_is_host(g->lan) || lan_state(g->lan)!=LAN_RACE)return;
    lan_outrun_sample compact[4],samples[LAN_PLAYERS]={0};
    ng_outrun_samples(g,pos,vel,heading,cars,roads,compact);
    const lan_outrun *s=ng_outrun(g);
    for(unsigned i=0;i<s->count;i++)samples[lan_outrun_slot(g->lan,i)]=compact[i];
    if(lan_outrun_tick(g->lan,samples)<0)fprintf(stderr,"lan: invalid Outrun race sample\n");
}

static double ng_seconds(void) { return (double)SDL_GetPerformanceCounter()/(double)SDL_GetPerformanceFrequency(); }
/* Every frame, whatever is on screen: silence would remove this player from the game. */
static void ng_update(NetRace *g, const char *car, const float paint[3], const WEvent *course, int laps) {
    if (!g->on && !g->menus) return;
    int event=course?course->id:0;
    if(!g->menus && course && !lan_event_supported(course->info.kind,course->info.downhill)) {
        fprintf(stderr,"lan: event %d has no supported network race setup\n",event);
        lan_destroy(g->lan);g->lan=NULL;g->on=0;g->cars=0;return;
    }
    g->now = ng_seconds();
    if (g->menus && !g->lan) return;
    if (!g->lan) {
        g->lan = lan_create(); g->state = -1;
        if (!g->lan || !(g->on == 1 ? lan_host(g->lan, g->name, car, LAN_PORT) : lan_search(g->lan, LAN_PORT))) {
            fprintf(stderr, "lan: the network is not available\n"); lan_destroy(g->lan); g->lan = NULL; g->on = 0; return;
        }
        if (g->on == 2) lan_ask(g->lan, g->address);
        if (g->on == 1) lan_cli_show_host(g->lan);
    }
    if(!g->menus && course && lan_is_host(g->lan) && lan_state(g->lan)==LAN_LOBBY) {
        const LanRace *r=lan_race(g->lan);
        if(r->event!=(uint32_t)event || r->kind!=course->info.kind || r->laps!=laps)
            lan_set_race(g->lan,&(LanRace){.event=(uint32_t)event,.kind=(uint8_t)course->info.kind,.laps=(uint8_t)laps});
    }
    lan_set_paint(g->lan, paint);
    lan_update(g->lan, g->now);
    int state = lan_state(g->lan), there = 0;
    for (int k = 0; k < g->cars; k++) {
        const LanPlayer *p = lan_player(g->lan, g->player[k]);
        if (p && state != LAN_LOBBY) g->last[k] = *p; else if (!p && !g->last[k].finished && !g->last[k].failed) g->last[k].quit = 1;
    }
    ng_results_poll(g);
    if (g->menus) g->on = state >= LAN_LOBBY ? 3 : 0;
    if(!g->menus && g->on==2 && !lan_cli_join(g->lan,g->address,g->name,car,0)) {
        lan_destroy(g->lan);g->lan=NULL;g->on=0;g->cars=0;return;
    }
    lan_set_paint(g->lan, paint);
    if (state == LAN_LOBBY && !g->menus) {
        lan_set_ready(g->lan, 1);
        for (int k = 0; k < LAN_PLAYERS; k++) there += lan_player(g->lan, k) != NULL;
        if (g->on == 1 && there >= g->want) lan_start(g->lan, &(LanRace){.event = (uint32_t)event, .kind = course ? (uint8_t)course->info.kind : 0, .laps = (uint8_t)laps});
    }
    ng_outrun_poll(g);
    if (state != g->state) { printf("lan: state %d player %d reason %d\n", state, lan_slot(g->lan), lan_why(g->lan)); fflush(stdout); g->state = state; }
}
/* The race is over for this player: back to the room when everybody has finished, else out of the game and to the list of games
 * ("Quit to LAN Main Menu"). */
static void ng_end(NetRace *g) {
    int state = lan_state(g->lan);
    g->cars = g->timed = g->drift = 0;
    if (state != LAN_RESULTS && state != LAN_LOBBY) { printf("lan: left the race\n"); lan_search(g->lan, LAN_PORT); g->on = 0; }
}
static void ng_leave(NetRace *g) { if (g->lan) lan_destroy(g->lan); g->lan = NULL; g->on = 0; g->cars = g->timed = g->drift = 0; }
/* Losing the room before GO cancels the launch. During a live race the
 * existing local finish policy still applies. */
static int ng_start_cancelled(int previous, int state) {
    return (previous==LAN_LOADING || previous==LAN_COUNTDOWN) &&
           (state==LAN_LOBBY || state==LAN_LOST || state==LAN_OFF);
}
static int ng_field_ready(const NetRace *g) {
    int state=lan_state(g->lan);
    return !g->on || (state>=LAN_LOADING && state<=LAN_RACE);
}
/* Ordinary modes use player order; Outrun uses the shared shuffle/winner grid. */
static int ng_field(NetRace *g, int grid[]) {
    int place = 1;
    const LanRace *race=lan_race(g->lan);
    g->timed=race && lan_timed_mode(race->kind);
    g->drift=race && race->kind==N2_RACE_DRIFT;
    g->revision=race?race->revision:0;
    g->results=(LanStandings){0};
    const lan_outrun *ou=ng_outrun(g);
    g->outrun_ended=0;g->outrun_lead=0;g->outrun_loading=0;g->outrun_z_valid=0;g->outrun_vz=g->outrun_pitch=0;
    if(ou)(void)lan_outrun_load(g->lan); /* initial district already being armed */
    g->flame_count = 0; g->flame_strength = 0;
    g->cars = 0; g->sent = -1; g->finish = 0; g->own = lan_slot(g->lan);
    for (int k = 0; k < LAN_PLAYERS; k++) {
        int id=ou?ng_outrun_id(g,k):-1;
        if(ou && (id<0 || !ou->live[id]))continue;
        if (k == lan_slot(g->lan)) grid[0] = place++;
        else if (lan_player(g->lan, k) && g->cars < N_RACE_AI) { g->visual_ok[g->cars]=lan_visual(g->lan,k,&g->visual[g->cars]); g->last[g->cars] = *lan_player(g->lan, k); g->player[g->cars++] = k; grid[g->cars] = place++; }
    }
    if(ou) {
        grid[0]=(int)ou->grid[ng_outrun_id(g,g->own)];
        for(int k=0;k<g->cars;k++)grid[k+1]=(int)ou->grid[ng_outrun_id(g,g->player[k])];
    }
    return g->cars;
}
static const LanPlayer *ng_player(const NetRace *g, int slot) { return g->on && slot >= 0 && slot < g->cars ? &g->last[slot] : NULL; }
/* Class of results row `car` (0: this player). A car nobody drives counts as quit. */
static int ng_result_key(const NetRace *g, const RrRound *round, int car) {
    if(ng_final(g)) {
        int slot=ng_race_slot(g,car);
        int status=slot>=0 && slot<LAN_PLAYERS?g->results.row[slot].status:LAN_ROW_EMPTY;
        return lan_result_key(status==LAN_ROW_FINISHED,status==LAN_ROW_ENGINE || status==LAN_ROW_CRASH,
                              status==LAN_ROW_QUIT || status==LAN_ROW_EMPTY);
    }
    if (!car) return lan_result_key(round->done[0] && !round->failed[0], round->failed[0], 0);
    const LanPlayer *p = ng_player(g, car - 1);
    return p ? lan_result_key(p->finished, p->failed, p->quit) : lan_result_key(0, 0, 1);
}
/* After this player's finish: somebody still drives, or their finish is not in the standings yet. */
static int ng_others_racing(const NetRace *g, const AiRace *drivers) {
    if(ng_outrun(g))return !lan_outrun_done(g->lan);
    if(ng_replayed(g))return lan_state(g->lan)==LAN_RACE && !ng_final(g);
    if (lan_state(g->lan) < LAN_RACE) return 0;
    for (int k = 0; k < g->cars; k++) if (!drivers[k].eliminated && !drivers[k].progress.finished && !drivers[k].progress.failed) return 1;
    return 0;
}
/* Terminal scores come from the retained table even after leaving the room. */
static uint32_t ng_score_value(const NetRace *g,int car,uint32_t local) {
    if(ng_final(g)) {
        int slot=ng_race_slot(g,car);
        return slot>=0 && slot<LAN_PLAYERS?g->results.row[slot].score:0;
    }
    const LanPlayer *peer=car?ng_player(g,car-1):NULL;
    return car?(peer?peer->score:0):local;
}
static int ng_score_place(const NetRace *g, uint32_t score, int failed) {
    if(ng_final(g))return lan_standings_place(&g->results,g->own);
    if(failed)return 0;
    int place = 1, key = lan_result_key(!failed, failed, 0);
    for (int k = 0; k < g->cars; k++) {
        const LanPlayer *p = ng_player(g, k);
        if (p && lan_score_after(key, score, lan_result_key(p->finished, p->failed, p->quit), p->score)) place++;
    }
    return place;
}
/* On the grid: 1 = go. tick is the race clock, set so that the count on screen is everybody's. */
static int ng_go(NetRace *g, int *tick, int countdown, World *world, AiRace *drivers) {
    int state = lan_state(g->lan);
    if(state==LAN_LOADING && !ng_replayed(g) && lan_replay_mode(world->city.race.kind) && !ng_outrun(g)) {
        *tick=0;return 0;
    }
    if (state == LAN_RACE) return 1;
    if(state==LAN_LOADING && ng_replayed(g)) {
        WRace *race=&world->city.race;
        int n=race->ev;
        if(n<0 || n>=world->city.nev || (uint32_t)world->city.ev[n].id!=lan_race(g->lan)->event ||
           !ng_bind_course(g,race,world->city.ev[n].circuit,drivers)) {
            *tick=0;return 0;
        }
    }
    if (state != LAN_COUNTDOWN) lan_loaded(g->lan);
    double left = state == LAN_COUNTDOWN ? lan_go_in(g->lan, g->now)*PHYS_TICKRATE : countdown;
    *tick = left >= countdown ? 0 : countdown - (int)left;
    return 0;
}
/* Simulation steps for this frame. In the race every machine keeps to the time since the common start, whatever its frame rate and
 * whether or not a menu is open; after a long stall it catches up over several frames. -1: the game's own clock counts. */
static int ng_steps(const NetRace *g, int tick, PhysClock *clock) {
    if(ng_outrun(g) && lan_state(g->lan)!=LAN_RACE)return 0;
    if (!g->on || lan_state(g->lan) != LAN_RACE) return -1;
    double due = lan_race_time(g->lan, g->now)*PHYS_TICKRATE; int whole = (int)due;
    clock->remainder = (due - whole)/PHYS_TICKRATE;
    return whole <= tick ? 0 : whole - tick > 20 ? 20 : whole - tick;
}
/* One race tick of this player's own car. */
static void ng_send(NetRace *g, int tick, const float pos[3], const float vel[2], float heading, const PhysRideState *ride,
                    float steer, float rpm, float revs, float load, uint32_t purge_key, int flags, int finished, int failed, uint32_t score) {
    if (!g->on || tick == g->sent) return;
    if(ng_outrun(g)) {
        g->outrun_vz=g->outrun_z_valid && tick>g->sent?(pos[2]-g->outrun_z)*PHYS_TICKRATE/(tick-g->sent):0;
        g->outrun_z=pos[2];g->outrun_z_valid=1;g->outrun_pitch=ride->pitch;
    }
    g->sent = tick;
    lan_pose(g->lan, &(LanPose){.tick = (uint32_t)tick, .pos = {pos[0], pos[1], pos[2]}, .heading = heading, .pitch = ride->pitch, .roll = ride->roll,
        .vel = {vel[0]*PHYS_TICKRATE, vel[1]*PHYS_TICKRATE, ng_outrun(g)?g->outrun_vz:0}, .steer = steer, .lift = ride->z - pos[2], .rpm = (uint16_t)fmaxf(0, fminf(65535, rpm)), .flags = (uint8_t)flags,
        .revs = (uint8_t)lroundf(255*fmaxf(0,fminf(1,revs))), .load = (uint8_t)lroundf(255*fmaxf(0,fminf(1,load))),
        .flame_count = g->flame_count, .flame_strength = g->flame_strength, .purge_key = purge_key});
    if(ng_outrun(g))return; /* only rules settle Outrun; no checkpoint finish/score */
    if(!g->drift)lan_set_score(g->lan,score);
    if (ng_replayed(g) && finished && failed && failed!=RR_FAIL_ENGINE && failed!=RR_FAIL_CRASH)
        lan_withdraw(g->lan);
    else if (finished && failed) lan_failure(g->lan, failed==RR_FAIL_CRASH ? LAN_FAIL_CRASH : LAN_FAIL_ENGINE);
    else if (finished && !ng_replayed(g)) lan_finished(g->lan, (uint32_t)(g->finish ? g->finish : tick));
}
/* Times and places come from the race ticks at which the cars finished, not from when the news arrived; otherwise two machines
 * could both call their own player the winner. Equal ticks: the lower player number is ahead, on every machine. */
static void ng_settle(NetRace *g, RrRound *round, int tick, int failed, int *place) {
    if(ng_final(g))return;
    for (int k = 0; k < g->cars && k + 1 < RR_MAX_CARS; k++) {
        const LanPlayer *p = ng_player(g, k);
        if (p && p->finished && round->done[k + 1])
            round->finish_time[k + 1] = (double)p->finish_tick/PHYS_TICKRATE;
    }
    if (!round->done[0] || failed) return;
    if (!g->finish) g->finish = tick;
    int ahead = 0;
    round->finish_time[0] = (double)g->finish/PHYS_TICKRATE;
    for (int k = 0; k < g->cars && k + 1 < RR_MAX_CARS; k++) {
        const LanPlayer *p = ng_player(g, k);
        if (!p || !p->finished) continue;
        ahead += p->finish_tick < (uint32_t)g->finish || (p->finish_tick == (uint32_t)g->finish && g->player[k] < g->own);
    }
    if (*place) *place = ahead + 1;
}
/* One race tick of another player's car. */
static void ng_drive(const LanPlayer *p, int tick, AiCar *car) {
    LanPose s;
    if (!lan_sample(p, tick, PHYS_TICKRATE, &s)) return;
    memcpy(car->pos, s.pos, sizeof car->pos); car->head = s.heading;
    for (int k = 0; k < 2; k++) car->vel[k] = s.vel[k]/PHYS_TICKRATE;
    car->spd = car->vel[0]*cosf(s.heading) + car->vel[1]*sinf(s.heading);
    car->steer = car->wheel_steer[0] = car->wheel_steer[1] = s.steer; car->braking = !!(s.flags & LAN_BRAKE);
    car->ride.z = s.pos[2] + s.lift; car->ride.pitch = s.pitch; car->ride.roll = s.roll; car->ride.body_roll = 0;
    memset(car->ride.compression, 0, sizeof car->ride.compression); car->ride.contact_mask = 15; car->ride_ready = 1;
}
#endif
