/* A stand-in second player for trying the network race with one running game: joins the first game found, gets ready, and drives
 * in its authored lane beside the host. With an event it hosts instead and starts whenever the other player is ready.
 * DRESSED=DDAY_PLAYER_CAR OPENUG2_DATA=/path/to/data sends an installed preset look.
 * Usage: lan_peer CAR [seconds to run] [race tick at which it finishes, 0 = with the other] [event to host] [laps, 1 for downhill, 2..10 for URL]
 * In timed and Drift events the stand-in uses stock body geometry. A
 * positive finish tick ends observation and withdraws its own row. With
 * zero it withdraws after the real drivers finish. It never submits
 * checkpoints on the strength of the other player's poses.
 * FAIL_TICK and FAIL_KIND=engine|crash request a terminal failure.
 * OPENUG2_DATA supplies numbered grid markers; missing markers refuse loading.
 * Outrun: host event 4091..4094; OU_POINTS=10|20|30|40|50|100|0,
 * OU_MINUTES=0|2|5|8|10. PEER_NAME distinguishes multiple stand-ins.
 * EFFECTS=away drives ahead; behind parks on its grid; leave follows then
 * leaves at LEAVE_TICK (default 180). Other modes retain visual EFFECTS. */
#include "lan.h"
#include "lan_cli.h"
#include "lan_course.h"
#include "lan_drift_host.h"
#include "lan_timing.h"
#include "lan_peer_course.h"
#include "physics.h"
#include "preset_car.h"
#include "lan_peer_grid.h"
#include "lan_peer_outrun.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static uint32_t part_key(const char *s) {
    uint32_t h=UINT32_MAX;
    for(;*s;s++){unsigned char c=(unsigned char)*s;if(c>='a' && c<='z')c-=32;h=h*33+c;}
    return h;
}
/* DRESSED names an installed preset (for example DDAY_PLAYER_CAR); never
 * synthesize missing parts or colours. This local file read opens no sockets. */
static int dressed(const char *name,PresetCar *pc,LanVisual *v) {
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !pc_load(root,name,pc))return 0;
    *v=(LanVisual){.car=part_key(pc->car),.kit=pc->cfg.body_kit?(uint32_t)pc->cfg.body_kit-1:0,
        .widebody=(uint32_t)(pc->widebody+1),.rim=pc->rim_brand[0]?part_key(pc->rim_brand):0,
        .rim_style=(uint32_t)pc->rim_style};
    for(int k=0;k<11;k++)v->parts[k]=(uint32_t)pc->cfg.parts[k];
    if(pc->cfg.hood_style>=101)v->parts[N2_PART_HOOD]=(uint32_t)pc->cfg.hood_style;
    if(pc->cfg.spoiler_style>=101)v->parts[N2_PART_SPOILER]=1000u+(uint32_t)pc->cfg.spoiler_style-101u;
    for(int k=0;k<4;k++)v->paint[k]=pc->paint[k];
    for(int k=0;k<4;k++){
        v->vinyl[k][0]=pc->vinyl[k].design;
        for(int c=0;c<3;c++)v->vinyl[k][c+1]=pc->vinyl[k].colour[c];
    }
    return lan_visual_valid(v);
}
static int peer_replay(void *ctx,int slot,const LanCrossing *event,double elapsed) {
    LanCourse *course=ctx;
    if(slot<0 || slot>=LAN_PLAYERS || !isfinite(elapsed) || elapsed<0)return -1;
    return lan_course_cross(&course[slot],event,(uint32_t)fmin(UINT32_MAX,floor(elapsed*PHYS_TICKRATE)));
}

/* Keep prepared slots distinct from compact local grid indices. */
static int course_grid(Lan *l,LanCourse courses[LAN_PLAYERS],LanDriftField *field,float grid[LAN_PLAYERS][3],float *heading) {
    const char *names[LAN_PLAYERS]={0};
    for(int k=0;k<LAN_PLAYERS;k++) {
        const LanPlayer *p=lan_player(l,k);
        if(p)names[k]=p->car;
    }
    WRace race={0};int circuit=0;
    float positions[LAN_PLAYERS][3]={0};
    if(!peer_prepare_course(getenv("OPENUG2_DATA"),lan_race(l),names,lan_slot(l),&race,&circuit,positions))return 0;
    if(lan_is_host(l)) {
        LanLayout layout;
        if(!lan_course_export(&layout,&race,circuit))return 0;
        for(int k=0;k<LAN_PLAYERS;k++)if(names[k] &&
           !lan_course_begin(&courses[k],&race,circuit,positions[k][0],positions[k][1]))return 0;
        if(race.kind==N2_RACE_DRIFT) {
            if(!lan_drift_bind_host(l,&layout,field,courses))return 0;
        } else if(!lan_host_course(l,&layout,peer_replay,courses))return 0;
    } else if(!lan_course_apply(&race,circuit,lan_loading_course(l)))return 0;
    int count=0;
    for(int k=0;k<LAN_PLAYERS;k++)if(names[k]) {
        memcpy(grid[count],positions[k],sizeof positions[k]);
        count++;
    }
    *heading=race.grid_heading;
    printf("peer: observing %d course gates with stock body geometry, no finish claim\n",race.ngate);
    return (1<<count)-1;
}
static int other_drivers_done(const Lan *l) {
    for(int k=0;k<LAN_PLAYERS;k++)if(k!=lan_slot(l)) {
        const LanPlayer *p=lan_player(l,k);
        if(p && !p->failed && !p->quit && !p->finished)return 0;
    }
    return 1;
}
static double seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(int n, char **v) {
    const char *car = n > 1 ? v[1] : "GOLF"; double end = seconds() + (n > 2 ? atof(v[2]) : 120), now; int state = -1, finish = n > 3 ? atoi(v[3]) : 0;
    PresetCar pc;LanVisual visual={0};int have_visual=getenv("DRESSED")!=NULL;
    if(have_visual) {
        if(!dressed(getenv("DRESSED"),&pc,&visual)){fprintf(stderr,"DRESSED needs OPENUG2_DATA and an installed preset name\n");return 2;}
        car=pc.car;
        printf("peer: dressed %s (%s)\n",getenv("DRESSED"),car);
    }
    if(n>1 && !strcmp(v[1],"--no-sockets")) {
        if(have_visual)return 0;
        fprintf(stderr,"--no-sockets needs DRESSED and OPENUG2_DATA\n");return 2;
    }
    static const unsigned char here[4] = {127, 0, 0, 1}; Lan *l = lan_create();
    int event = n > 4 ? atoi(v[4]) : 0, laps = n > 5 ? atoi(v[5]) : 2;
    if(laps<1 || laps>10){fprintf(stderr,"laps must be 1..10\n");return 2;}
    float lane_forward=0,lane_side=0;int reference=-1,placed=0,broken=0;LanPose stopped={0};
    int fail_tick=getenv("FAIL_TICK")?atoi(getenv("FAIL_TICK")):0;
    int fail_kind=getenv("FAIL_KIND") && !strcmp(getenv("FAIL_KIND"),"crash")?LAN_FAIL_CRASH:LAN_FAIL_ENGINE;
    static PeerRoads roads;
    static LanCourse courses[LAN_PLAYERS];
    static LanDriftField drift_field;
    uint32_t ou_tick=0;LanPose grid_pose={0};
    const char *peer_name=getenv("PEER_NAME")?getenv("PEER_NAME"):"Peer";
    double results = 0; LanRace race = {.event = (unsigned)event, .seed = 7, .laps = (uint8_t)laps};
    if(event) {
        const char *data=getenv("OPENUG2_DATA");char file[1200];long bytes=0;N2EventInfo info;
        if(!data){fprintf(stderr,"hosting needs OPENUG2_DATA for event kind\n");lan_destroy(l);return 2;}
        /* The unpacked file first: reads ignore case, so the other name finds the packed one. */
        snprintf(file,sizeof file,"%s/GLOBAL/GLOBALB.BUN",data);
        unsigned char *b=n2_read_file(file,&bytes);
        if(!b){snprintf(file,sizeof file,"%s/GLOBAL/GLOBALB.LZC",data);b=n2_read_file(file,&bytes);}
        int ok=b && n2_event_info(b,bytes,event,&info);free(b);
        if(!ok){fprintf(stderr,"event metadata unavailable\n");lan_destroy(l);return 2;}
        race.kind=(uint8_t)(event>=4091 && event<=4094?LAN_RACE_OUTRUN:info.kind);
        if(race.kind==LAN_RACE_OUTRUN) {
            if(!peer_roads(data,&roads)){fprintf(stderr,"Outrun hosting needs authored free-roam roads\n");lan_destroy(l);return 2;}
            race.laps=1;race.target=(uint8_t)(getenv("OU_POINTS")?atoi(getenv("OU_POINTS")):10);
            race.minutes=(uint8_t)(getenv("OU_MINUTES")?atoi(getenv("OU_MINUTES")):0);
        }
    }
    if (!l || !(event ? lan_host(l, peer_name, car, LAN_PORT) : lan_search(l, LAN_PORT))) {
        fputs("Room unavailable. Check the LAN library and local network.\n",stderr);
        lan_destroy(l);return 1;
    }
    if (event) { lan_set_race(l,&race);lan_cli_show_host(l); } else lan_ask(l, here);
    while ((now = seconds()) < end) {
        struct timespec nap = {0, 8000000}; const LanPlayer *host;
        if(have_visual)lan_set_visual(l,&visual);
        lan_set_paint(l, (float[]){.05f, .15f, .8f}); lan_update(l, now);
        if (lan_state(l) != state) { state = lan_state(l); printf("peer: state %d slot %d reason %d\n", state, lan_slot(l), lan_why(l)); fflush(stdout); results = now; }
        if (state == LAN_LOST) break;
        if (!event && !lan_cli_join(l,NULL,peer_name,car,1)) { lan_destroy(l);return 1; }
        if (state == LAN_LOBBY) { lan_set_ready(l, !getenv("UNREADY")); if (event) lan_start(l, &race); }
        if (state == LAN_LOBBY && getenv("CHAT")) {
            static int said, seen; char line[64];
            if (said < 3) { snprintf(line, sizeof line, "%.40s %d", getenv("CHAT"), said + 1); said += lan_chat_send(l, -1, line); }
            if(seen!=lan_chat_count(l)) {
                seen=lan_chat_count(l);
                printf("peer: %d chat messages received\n",seen);
            }
        }
        if (state == LAN_RESULTS && event && now > results + 3) lan_lobby(l);
        if (state == LAN_LOBBY){placed=0;broken=0;}
        const lan_outrun *ou=lan_outrun_state(l);
        if(ou && lan_outrun_load(l)){placed=0;broken=0;ou_tick=0;}
        if(ou) {
            LanOutrunEvent events[LAN_OUTRUN_EVENTS];int resync,n=lan_outrun_events(l,events,&resync);
            for(int k=0;k<n;k++)printf("peer: Outrun round %u tick %u event %u participant %u%s\n",
                events[k].round,events[k].tick,events[k].kind,events[k].participant,resync?" resync":"");
        }
        int replayed=state>=LAN_LOADING && state<=LAN_RESULTS && lan_replay_mode(lan_race(l)->kind);
        if (state == LAN_LOADING && !placed) {
            if(replayed && !lan_is_host(l) && !lan_loading_course(l)) {
                nanosleep(&nap,NULL);continue;
            }
            float grid[LAN_PLAYERS][3],heading=0;
            int mask=replayed?course_grid(l,courses,&drift_field,grid,&heading):
                peer_grid(getenv("OPENUG2_DATA"),lan_race(l),grid,&heading);
            int own=-1,other=-1,number=0;reference=-1;
            for(int k=0;k<LAN_PLAYERS;k++)if(lan_player(l,k)) {
                if(k==lan_slot(l))own=number;
                else if(reference<0){reference=k;other=number;}
                number++;
            }
            if(ou) {
                for(unsigned k=0;k<ou->count;k++) {
                    int slot=lan_outrun_slot(l,k);
                    if(slot==lan_slot(l))own=(int)ou->grid[k]-1;
                    if(slot==reference)other=(int)ou->grid[k]-1;
                }
            }
            if(own<0 || other<0 || (mask & ((1<<own)|(1<<other)))!=((1<<own)|(1<<other))) {
                fprintf(stderr,"peer: installed numbered grid unavailable for event %u; refusing load\n",lan_race(l)->event);
                lan_destroy(l);return 2;
            }
            float x=grid[own][0]-grid[other][0],y=grid[own][1]-grid[other][1];
            lane_forward=x*cosf(heading)+y*sinf(heading);lane_side=-x*sinf(heading)+y*cosf(heading);
            printf("peer: grid %d reference %d forward %.3f side %.3f\n",own+1,other+1,lane_forward,lane_side);
            memcpy(grid_pose.pos,grid[own],sizeof grid_pose.pos);grid_pose.heading=heading;
            placed=1;lan_loaded(l);
        }
        host = lan_player(l, reference);
        if (state == LAN_RACE && ((host && host->has_pose) || (ou && placed))) {
            LanPose p = host && host->has_pose?host->pose:grid_pose;
            if(host && host->has_pose)peer_beside(&p,lane_forward,lane_side);
            if(ou) {
                unsigned leave=getenv("LEAVE_TICK")?(unsigned)atoi(getenv("LEAVE_TICK")):180;
                if(peer_outrun_effect(&p,&grid_pose,getenv("EFFECTS"),
                    (uint32_t)(lan_race_time(l,now)*60),leave)){lan_leave(l);break;}
            }
            if (!ou && getenv("EFFECTS")) { p.pos[0] += cosf(p.heading) * 7; p.pos[1] += sinf(p.heading) * 7; p.flame_count = p.tick / 30; p.flame_strength = .857f; if (p.tick / 120 % 2) p.flags |= LAN_SLIDING; }
            if(fail_tick>0 && p.tick>=(unsigned)fail_tick && !broken) {
                stopped=p;memset(stopped.vel,0,sizeof stopped.vel);
                stopped.rpm=stopped.revs=stopped.load=0;stopped.flame_strength=0;
                stopped.flags&=LAN_LIGHTS;broken=1;
            }
            if(broken){uint32_t tick=p.tick;p=stopped;p.tick=tick;}
            lan_pose(l, &p);
            if (fail_tick>0 && p.tick>=(unsigned)fail_tick)lan_failure(l,fail_kind);
            else if (!ou && !replayed && (finish ? p.tick >= (unsigned)finish : host->finished)) lan_finished(l, p.tick);
        }
        if(replayed && state==LAN_RACE &&
           (other_drivers_done(l) || (finish>0 && lan_race_time(l,now)*PHYS_TICKRATE>=finish)))
            lan_withdraw(l);
        if(ou && state==LAN_RACE && lan_is_host(l)) {
            uint32_t due=(uint32_t)(lan_race_time(l,now)*60);
            for(unsigned steps=0;ou_tick<due && steps<20 && lan_state(l)==LAN_RACE;steps++,ou_tick++) {
                lan_outrun_sample samples[LAN_PLAYERS]={0};
                for(unsigned k=0;k<ou->count;k++) {
                    int slot=lan_outrun_slot(l,k);const LanPlayer *owner=lan_player(l,slot);
                    LanPose pose;
                    if(owner && lan_sample(owner,ou_tick,60,&pose))samples[slot]=log_sample(&pose,roads.xy,roads.next,roads.n);
                    else if(owner){pose=grid_pose;samples[slot]=log_sample(&pose,roads.xy,roads.next,roads.n);}
                }
                if(lan_outrun_tick(l,samples)<0){fprintf(stderr,"peer: invalid Outrun tick\n");break;}
            }
        }
        nanosleep(&nap, NULL);
    }
    lan_destroy(l);
    return 0;
}
