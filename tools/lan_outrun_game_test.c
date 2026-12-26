/* Game bridge exercised through real packet readers, with no sockets/window. */
#include <SDL.h>
#include "ai.h"
#include "world.h"
#include "hud.h"
#include "hud_race.h"
#include "postrace.h"
#include "pause_menu.h"
#include "game_flow.h"
#include "lan_race.h"
#include "lan_peer_grid.h"
#include "lan_peer_outrun.h"
#include <assert.h>
DbgState g_dbg;
#include "lan_outrun_world.h"

const char *pause_menu_text(const PauseMenu *p,uint32_t key,const char *fallback) {
    (void)p;(void)key;return fallback?fallback:"message";
}
void lan_test_lobby(Lan *,Lan *);
void lan_test_guest(Lan *,Lan *,int);
size_t lan_test_packet(Lan *,unsigned char *);
size_t lan_test_to(Lan *,int,unsigned char *);
static void deliver(Lan **peers,int n,double t) {
    unsigned char wire[LAN_PACKET],from[4]={127,0,0,1};
    for(int k=1;k<n;k++) {
        size_t bytes=lan_test_to(peers[0],lan_slot(peers[k]),wire);
        lan_receive(peers[k],wire,bytes,from,1234,t);
    }
}
static void report(Lan **peers,int n,double t) {
    unsigned char wire[LAN_PACKET];
    for(int k=1;k<n;k++) {
        unsigned char from[4]={127,0,0,(unsigned char)lan_slot(peers[k])};
        size_t bytes=lan_test_packet(peers[k],wire);lan_receive(peers[0],wire,bytes,from,1234,t);
    }
}
static void ready(Lan **peers,int n,double *t) {
    for(int k=0;k<n;k++)lan_loaded(peers[k]);
    for(int k=0;k<54;k++) {
        *t+=.1;report(peers,n,*t);lan_update(peers[0],*t);deliver(peers,n,*t);
    }
    for(int k=0;k<n;k++)assert(lan_state(peers[k])==LAN_RACE);
}
static void geometry(void) {
    float xy[]={-100,0,100,0};int next[]={1,-1};
    LanPose pose={.pos={10,2,7},.vel={20,0,0}};
    lan_outrun_sample p=log_sample(&pose,xy,next,2);
    assert(p.road_valid && fabs(p.road_reference.x-10)<1e-10 && p.road_reference.y==0 && p.road_reference.z==7);
    assert(p.road_direction.x==1 && p.velocity.x==20);
    pose.pos[1]=31;p=log_sample(&pose,xy,next,2);assert(!p.road_valid);
    lan_outrun s;assert(lan_outrun_init(&s,4,0,7,2,30,0));
    lan_outrun_sample samples[4]={0};samples[1].position.z=40;
    assert(log_gap(&s,1,samples)==-40 && log_gap(&s,0,samples)==0);
    s.eliminated[2]=s.eliminated[3]=0;assert(log_gap(&s,0,samples)==40);
    s.points[0]=s.points[1]=20;s.points[2]=6;s.points[3]=0;
    s.place[0]=2;s.place[1]=1;s.place[2]=3;s.place[3]=4;
    assert(log_place(&s,1)==1 && log_place(&s,0)==2 && log_place(&s,3)==4);
    s.left[0]=1;s.points[0]=1000;assert(log_place(&s,0)==4 && log_place(&s,1)==1);
    s.tick=60;assert(log_remaining(&s)==119);s.minutes=0;assert(log_remaining(&s)==0);
    LanPose grid={.pos={5,6,7},.heading=0};pose=grid;
    assert(!peer_outrun_effect(&pose,&grid,"away",301,180) && pose.pos[0]==306 && pose.vel[0]==60);
    assert(!peer_outrun_effect(&pose,&grid,"behind",123,180) && pose.pos[0]==5 && pose.tick==123);
    assert(!peer_outrun_effect(&pose,&grid,"leave",179,180));
    assert(peer_outrun_effect(&pose,&grid,"leave",180,180));
    assert(log_message(LOR_SETTLED,1,1)==0xdc089c64u && log_message(LOR_SETTLED,1,0)==0x5d1621b2u);
}
static void match(int count) {
    Lan *p[4]={0};NetRace g[4]={0};double t=1;
    for(int k=0;k<count;k++)p[k]=lan_create();
    lan_test_lobby(p[0],p[1]);
    for(int k=2;k<count;k++)lan_test_guest(p[0],p[k],k==2?3:5);
    LanRace race={.event=4091,.kind=LAN_RACE_OUTRUN,.laps=1,.seed=77,.target=30,.minutes=count==4?2:0};
    assert(lan_set_race(p[0],&race));deliver(p,count,t);
    for(int k=1;k<count;k++)lan_set_ready(p[k],1);
    report(p,count,t);assert(lan_start(p[0],lan_race(p[0])));deliver(p,count,t);
    uint32_t previous=0;
    for(int round=1;round<=3;round++) {
        for(int k=0;k<count;k++) {
            g[k].on=3;g[k].lan=p[k];g[k].now=t;
            int grid[N_RACE_AI+1]={0};
            assert(ng_field(&g[k],grid)==count-1);
            const lan_outrun *s=ng_outrun(&g[k]);
            assert(s->round==(unsigned)round && s->district!=previous && grid[0]==(int)s->grid[k]);
            for(int j=0;j<count-1;j++)assert(grid[j+1]==(int)s->grid[ng_outrun_id(&g[k],g[k].player[j])]);
            assert(!lan_outrun_load(p[k]));
            ng_outrun_poll(&g[k]);
            const char *data=getenv("OPENUG2_DATA");
            if(data) {
                float positions[LAN_PLAYERS][3],heading;
                int mask=peer_grid(data,lan_race(p[k]),positions,&heading);
                assert((mask&15)==15 && isfinite(heading));
            }
        }
        previous=ng_outrun(&g[0])->district;ready(p,count,&t);
        /* Ordinary checkpoint completion/score must never settle this mode. */
        PhysRideState ride={.pitch=.25f,.z=11};float sample_pos[3]={0,0,10},sample_vel[2]={0};
        ng_send(&g[0],1,sample_pos,sample_vel,0,&ride,0,800,0,0,0,0,1,0,999);
        sample_pos[2]=11;ng_send(&g[0],2,sample_pos,sample_vel,0,&ride,0,800,0,0,0,0,1,0,999);
        const LanPlayer *owner=lan_player(p[0],0);
        assert(!owner->finished && owner->pose.vel[2]==60 && owner->pose.pitch==.25f);
        /* Samples use the same final car/velocity bridge as main.c. */
        AiCar cars[N_RACE_AI]={0};float pos[3]={0},vel[2]={0};
        for(int k=0;k<count-1;k++)cars[k].pos[0]=400.f*(k+1);
        ng_outrun_tick(&g[0],pos,vel,0,cars,NULL);
        deliver(p,count,t);
        for(int k=0;k<count;k++) {
            ng_outrun_poll(&g[k]);assert(g[k].outrun_message==0xdc089c64u || g[k].outrun_message==0x5d1621b2u);
        }
        assert(lan_state(p[0])==(round==3?LAN_RESULTS:LAN_LOADING));
        if(round<3) {
            GameCatalog cat={0};cat.nev=1;cat.ev[0].id=(int)ng_outrun(&g[0])->district;
            for(int k=0;k<count;k++) {
                GameFlow flow={.enabled=1,.state=GF_RUNNING};
                ng_outrun_launch(&g[k],&cat,&flow);
                assert(flow.state==GF_LOADING && flow.launch.event_id==cat.ev[0].id && g[k].outrun_loading);
            }
        }
    }
    for(int k=0;k<count;k++) {
        WRace wr={.active=1,.kind=LAN_RACE_OUTRUN};int state=1,place=0;
        ng_outrun_finish(&g[k],&wr,&state,&place);assert(state==2 && wr.finished && place==log_place(ng_outrun(&g[k]),(unsigned)k));
        PostRaceInfo info={0};ng_outrun_results(&g[k],&info);
        assert(info.kind==LAN_RACE_OUTRUN && info.standing_count==count && info.finish_place==place);
        assert(info.standing[0].points==30);
        uint32_t total=0;
        for(int i=0;i<count;i++) {
            assert(info.standing[i].points==ng_outrun(&g[k])->points[i]);total+=info.standing[i].points;
        }
        assert(total==(count==2?48u:57u));
        assert(info.standing[0].name[0] && info.standing[1].car[0]);
        HudState h={.racing=1};float pos[3]={0},vel[2]={0};AiCar cars[N_RACE_AI]={0};
        ng_outrun_hud(&g[k],&h,pos,vel,0,cars,NULL,NULL);
        char text[64];assert(h.network_outrun && h.have_outrun && h.outrun_clock==(count==4));
        /* The lead message plays once for each change, not on every frame. */
        int leads=ng_outrun(&g[k])->leader==(unsigned)k,serial=h.outrun_lead_serial;
        assert(g[k].outrun_lead==(leads?2:1));
        ng_outrun_hud(&g[k],&h,pos,vel,0,cars,NULL,NULL);assert(h.outrun_lead_serial==serial);
        g[k].outrun_lead=leads?1:2;ng_outrun_hud(&g[k],&h,pos,vel,0,cars,NULL,NULL);
        assert(h.outrun_lead_serial==serial+1 && g[k].outrun_lead_key==(leads?0xbfd1936fu:0x9b2af3c7u));
        assert(hud_race_text(&h,HR_LAP,text) && (unsigned)atoi(text)==info.standing[k].points);
        assert(hud_race_text(&h,HR_TIME,text)==(count==4) && !hud_race_text(&h,HR_POSITION,text));
    }
    /* The host may reopen the room before a guest's results are shown: the standings stay. */
    lan_lobby(p[0]);deliver(p,count,t+1);assert(lan_state(p[0])==LAN_LOBBY && !ng_outrun(&g[0]));
    for(int k=0;k<count;k++) {
        ng_outrun_poll(&g[k]);PostRaceInfo info={0};ng_outrun_results(&g[k],&info);
        assert(info.standing_count==count && info.finish_place>0 && info.standing[0].points==30 && info.standing[0].name[0]);
        assert(ng_field(&g[k],(int[N_RACE_AI+1]){0})>=0);info=(PostRaceInfo){0};
        ng_outrun_results(&g[k],&info);assert(!info.standing_count);   /* a new race forgets them */
    }
    for(int k=0;k<count;k++)lan_destroy(p[k]);
}
static void departures(void) {
    Lan *p[3]={lan_create(),lan_create(),lan_create()};double t=1;
    lan_test_lobby(p[0],p[1]);lan_test_guest(p[0],p[2],5);
    LanRace race={.event=4091,.kind=LAN_RACE_OUTRUN,.laps=1,.seed=77,.target=100};
    assert(lan_set_race(p[0],&race));deliver(p,3,t);
    lan_set_ready(p[1],1);lan_set_ready(p[2],1);report(p,3,t);
    assert(lan_start(p[0],lan_race(p[0])));deliver(p,3,t);
    NetRace host={.on=3,.lan=p[0]},guest={.on=3,.lan=p[2]};int grid[N_RACE_AI+1];
    assert(ng_field(&host,grid)==2 && ng_field(&guest,grid)==2);
    ng_outrun_poll(&host);ng_outrun_poll(&guest);ready(p,3,&t);
    unsigned char wire[LAN_PACKET],from[4]={127,0,0,1};
    size_t bytes=lan_test_packet(p[1],wire);wire[5]=6; /* existing MSG_BYE fixture */
    lan_receive(p[0],wire,14,from,1234,t);t+=.1;lan_update(p[0],t);
    AiCar cars[N_RACE_AI]={0};float pos[3]={0},vel[2]={0};
    ng_outrun_tick(&host,pos,vel,0,cars,NULL);
    assert(ng_outrun(&host)->left[1] && !ng_outrun(&host)->live[1]);
    /* Old reports cannot return a departed identity. */
    wire[5]=3;lan_receive(p[0],wire,bytes,from,1234,t);assert(!lan_player(p[0],1));
    cars[1].pos[0]=400;ng_outrun_tick(&host,pos,vel,0,cars,NULL);
    assert(lan_state(p[0])==LAN_LOADING && ng_outrun(&host)->points[1]==0);
    bytes=lan_test_to(p[0],5,wire);lan_receive(p[2],wire,bytes,from,1234,t);
    assert(ng_field(&host,grid)==1 && host.player[0]==5 && host.outrun_roster[1].name[0]);
    assert(ng_field(&guest,grid)==1 && guest.own==5);
    wire[5]=6;lan_receive(p[2],wire,14,from,1234,t);
    assert(lan_outrun_done(p[2]) && ng_outrun(&guest)->phase==LOR_ABORTED && lan_slot(p[2])==-1);
    ng_outrun_poll(&guest);
    WRace wr={.active=1,.kind=LAN_RACE_OUTRUN};int state=0,place=0;
    ng_outrun_finish(&guest,&wr,&state,&place);assert(state==2 && place>0);
    PostRaceInfo info={0};ng_outrun_results(&guest,&info);
    assert(info.standing_count==3 && info.standing[1].name[0] && info.finish_place==place);
    for(int k=0;k<3;k++)lan_destroy(p[k]);
}
int main(void) {
    geometry();for(int n=2;n<=4;n++)match(n);departures();
    if(getenv("OPENUG2_DATA")) {
        static PeerRoads roads;assert(peer_roads(getenv("OPENUG2_DATA"),&roads));
        assert(roads.n>1 && roads.n<=PEER_ROAD_POINTS);
    }
    puts("lan-outrun-game-test: sparse fields, three district loads, clocks, notices, results and peer effects ok");
    return 0;
}
