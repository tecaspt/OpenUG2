/* Exercise the timed race adapter through two in-memory network peers. */
#include <SDL.h>
#include "ai.h"
#include "world.h"
#include "lan_race.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

void lan_test_lobby(Lan *,Lan *);
size_t lan_test_packet(Lan *,unsigned char *);
size_t lan_test_sent(Lan *,unsigned char *);

static const unsigned char peer_addr[4]={127,0,0,1};

static void send_packet(Lan *from,Lan *to,double now) {
    unsigned char bytes[LAN_PACKET];
    size_t n=lan_test_packet(from,bytes);
    assert(n>0 && n<=LAN_PACKET);
    lan_receive(to,bytes,n,peer_addr,1234,now);
}

/* Read the last state emitted by the normal update loop. */
static void send_update(Lan *from,Lan *to,double now) {
    unsigned char bytes[LAN_PACKET];
    size_t n=lan_test_sent(from,bytes);
    assert(n>0 && n<=LAN_PACKET);
    lan_receive(to,bytes,n,peer_addr,1234,now);
}

static void prepare_world(World *world,AiRace *driver,float offset) {
    world->city.nev=1;
    world->city.ev[0].id=4141;
    world->city.ev[0].circuit=0;
    world->city.ev[0].info.kind=N2_RACE_SPRINT;
    WRace *race=&world->city.race;
    *race=(WRace){.active=1,.ev=0,.kind=N2_RACE_SPRINT,.maxlaps=1,.ngate=2};
    race->gate[0]=(WGate){.x=offset,.dx=1,.half=4};
    race->gate[1]=(WGate){.x=offset+10,.dx=1,.half=4};
    race->grid[0][0]=offset+5;
    driver[0].progress=*race;
}

static void send_finish(NetRace *g,uint32_t tick) {
    PhysRideState ride={0};
    float pos[3]={11,0,0},vel[2]={0,0};
    assert(lan_record_crossing(g->lan,tick,9,0,11,0));
    ng_send(g,(int)tick,pos,vel,0,&ride,0,800,0,0,0,0,1,0,0);
}

int main(void) {
    /* These objects also exist throughout loading and results in the game. */
    static World worlds[2];
    static AiRace drivers[2][N_RACE_AI];
    static NetRace races[2];
    Lan *host=lan_create(),*guest=lan_create();
    assert(host && guest);
    lan_test_lobby(host,guest);
    double now=1;
    lan_update(host,now);lan_update(guest,now);
    LanRace settings={.event=4141,.kind=N2_RACE_SPRINT,.laps=1};
    assert(lan_set_race(host,&settings));
    send_packet(host,guest,now);
    lan_set_ready(guest,1);
    send_packet(guest,host,now);
    assert(lan_start(host,&settings));
    assert(lan_state(host)==LAN_LOADING);
    send_packet(host,guest,now);
    assert(lan_state(guest)==LAN_LOADING);

    prepare_world(&worlds[0],drivers[0],0);
    prepare_world(&worlds[1],drivers[1],100);
    races[0]=(NetRace){.on=3,.lan=host,.now=now};
    races[1]=(NetRace){.on=3,.lan=guest,.now=now};
    int grid[2][N_RACE_AI+1]={{0}};
    for(int k=0;k<2;k++) {
        assert(ng_field(&races[k],grid[k])==1);
        assert(races[k].timed && races[k].own==k);
        assert(grid[k][0]==k+1 && grid[k][1]==2-k);
    }
    int ticks[2]={0,0};
    /* The guest cannot load until the host publishes its prepared course. */
    assert(!ng_go(&races[1],&ticks[1],300,&worlds[1],drivers[1]));
    assert(!lan_player(guest,1)->loaded);
    assert(!ng_go(&races[0],&ticks[0],300,&worlds[0],drivers[0]));
    assert(lan_player(host,0)->loaded && lan_loading_course(host));
    send_packet(host,guest,now);
    assert(ng_bind_course(&races[1],&worlds[1].city.race,0,drivers[1]));
    assert(worlds[1].city.race.gate[1].x==10);
    assert(drivers[1][0].progress.gate[1].x==10);
    assert(worlds[0].city.race.gate[1].x==10);
    assert(drivers[0][0].progress.gate[1].x==10);
    assert(!ng_go(&races[1],&ticks[1],300,&worlds[1],drivers[1]));
    assert(lan_player(guest,1)->loaded);
    send_packet(guest,host,now);
    now+=.01;lan_update(host,now);
    assert(lan_state(host)==LAN_COUNTDOWN);
    double go=now+lan_go_in(host,now);
    assert(go>now);
    send_update(host,guest,now);
    assert(lan_state(guest)==LAN_COUNTDOWN);

    /* Both machines exchange normal countdown state while time advances. */
    while(now+.5<go) {
        now+=.5;
        lan_update(guest,now);
        send_packet(guest,host,now);
        lan_update(host,now);
        assert(lan_state(host)==LAN_COUNTDOWN);
        send_update(host,guest,now);
        assert(lan_state(guest)==LAN_COUNTDOWN);
    }
    now=go+.01;
    lan_update(host,now);send_update(host,guest,now);
    assert(lan_state(host)==LAN_RACE && lan_state(guest)==LAN_RACE);
    for(int k=0;k<2;k++) {
        races[k].now=now;
        assert(ng_go(&races[k],&ticks[k],300,&worlds[k],drivers[k]));
        assert(ng_others_racing(&races[k],drivers[k]));
    }

    send_finish(&races[1],20);
    now=go+.35;
    send_packet(guest,host,now);lan_update(host,now);
    assert(lan_player(host,1)->finished && lan_player(host,1)->finish_tick==20);
    ng_results_poll(&races[0]);
    assert(!ng_final(&races[0]) && ng_others_racing(&races[0],drivers[0]));
    send_finish(&races[0],30);
    now=go+.52;lan_update(host,now);
    assert(lan_state(host)==LAN_RESULTS);
    ng_results_poll(&races[0]);
    assert(ng_final(&races[0]) && !ng_others_racing(&races[0],drivers[0]));

    RrRound rounds[2]={{.count=2},{.count=2}};
    int state[2]={1,1},place[2]={0,0};
    ng_results_settle(&races[0],&rounds[0],&worlds[0].city.race,&state[0],&place[0]);
    assert(rounds[0].ready && rounds[0].done[0] && rounds[0].done[1]);
    assert(state[0]==2 && place[0]==2 && !worlds[0].city.race.failed);
    assert(rounds[0].finish_time[0]==30.0/PHYS_TICKRATE);
    assert(rounds[0].finish_time[1]==20.0/PHYS_TICKRATE);

    /* The guest misses RESULTS entirely and learns the result in the room. */
    lan_lobby(host);
    assert(lan_state(host)==LAN_LOBBY);
    send_packet(host,guest,now);
    assert(lan_state(guest)==LAN_LOBBY);
    ng_results_poll(&races[1]);
    assert(ng_final(&races[1]) && !ng_others_racing(&races[1],drivers[1]));
    ng_results_settle(&races[1],&rounds[1],&worlds[1].city.race,&state[1],&place[1]);
    assert(rounds[1].ready && rounds[1].done[0] && rounds[1].done[1]);
    assert(state[1]==2 && place[1]==1 && !worlds[1].city.race.failed);
    assert(rounds[1].finish_time[0]==20.0/PHYS_TICKRATE);
    assert(rounds[1].finish_time[1]==30.0/PHYS_TICKRATE);
    lan_destroy(host);lan_destroy(guest);
    puts("lan_grid_timing_test: PASS");
    return 0;
}
