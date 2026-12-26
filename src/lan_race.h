/* lan_race.h - other people's cars in a race (docs/parity/M12-LAN.md). Included by main.c.
 *
 * As with split screen, another player takes one of the race's opponent slots, so drawing, contacts, places, the minimap and
 * the results need nothing new. The slot's pose comes from the network instead of a driver. */
#ifndef OPENUG2_LAN_RACE_H
#define OPENUG2_LAN_RACE_H
#include "lan.h"
#include "lan_event.h"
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
} NetRace;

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
    const lan_outrun *s=ng_outrun(g);if(!s)return;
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
    if (g->menus) g->on = state >= LAN_LOBBY ? 3 : 0;
    if (state == LAN_SEARCHING && !g->menus) { LanGame game; if (lan_games(g->lan, &game, 1) && game.open) lan_join(g->lan, &game, g->name, car); }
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
    g->cars = 0;
    if (state != LAN_RESULTS && state != LAN_LOBBY) { printf("lan: left the race\n"); lan_search(g->lan, LAN_PORT); g->on = 0; }
}
static void ng_leave(NetRace *g) { if (g->lan) lan_destroy(g->lan); g->lan = NULL; g->on = 0; g->cars = 0; }
/* The field is known once the host has started. */
static int ng_field_ready(const NetRace *g) { return !g->on || lan_state(g->lan) >= LAN_LOADING; }
/* Ordinary modes use player order; Outrun uses the shared shuffle/winner grid. */
static int ng_field(NetRace *g, int grid[]) {
    int place = 1;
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
    if (!car) return lan_result_key(round->done[0] && !round->failed[0], round->failed[0], 0);
    const LanPlayer *p = ng_player(g, car - 1);
    return p ? lan_result_key(p->finished, p->failed, p->quit) : lan_result_key(0, 0, 1);
}
/* After this player's finish: somebody still drives, or their finish is not in the standings yet. */
static int ng_others_racing(const NetRace *g, const AiRace *drivers) {
    if(ng_outrun(g))return !lan_outrun_done(g->lan);
    if (lan_state(g->lan) < LAN_RACE) return 0;
    for (int k = 0; k < g->cars; k++) if (!drivers[k].eliminated && !drivers[k].progress.finished && !drivers[k].progress.failed) return 1;
    return 0;
}
static int ng_score_place(const NetRace *g, uint32_t score, int failed) {
    int place = 1, key = lan_result_key(!failed, failed, 0);
    for (int k = 0; k < g->cars; k++) {
        const LanPlayer *p = ng_player(g, k);
        if (p && lan_score_after(key, score, lan_result_key(p->finished, p->failed, p->quit), p->score)) place++;
    }
    return place;
}
/* On the grid: 1 = go. tick is the race clock, set so that the count on screen is everybody's. */
static int ng_go(NetRace *g, int *tick, int countdown) {
    int state = lan_state(g->lan);
    if (state >= LAN_RACE) return 1;                       /* also when the game was lost: race on alone */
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
    lan_set_score(g->lan, score);
    if (finished && failed) lan_failure(g->lan, failed==RR_FAIL_CRASH ? LAN_FAIL_CRASH : LAN_FAIL_ENGINE);
    else if (finished) lan_finished(g->lan, (uint32_t)(g->finish ? g->finish : tick));
}
/* Times and places come from the race ticks at which the cars finished, not from when the news arrived; otherwise two machines
 * could both call their own player the winner. Equal ticks: the lower player number is ahead, on every machine. */
static void ng_settle(NetRace *g, RrRound *round, int tick, int failed, int *place) {
    for (int k = 0; k < g->cars && k + 1 < RR_MAX_CARS; k++) {
        const LanPlayer *p = ng_player(g, k);
        if (p && p->finished && round->done[k + 1])
            round->finish_time[k + 1] = p->finish_tick/PHYS_TICKRATE + g->player[k]*1e-5;
    }
    if (!round->done[0] || failed) return;
    if (!g->finish) g->finish = tick;
    int ahead = 0;
    /* the hundredth of a millisecond per player number only orders equal ticks in the results */
    round->finish_time[0] = g->finish/PHYS_TICKRATE + g->own*1e-5;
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
