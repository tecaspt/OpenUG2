/* Socket-free checks of the race-side owner mapping and final standings. */
#include <SDL.h>
#include "ai.h"
#include "world.h"
#include "lan_race.h"
#include <assert.h>

void lan_test_lobby(Lan *,Lan *);
void lan_test_guest(Lan *,Lan *,int);
void lan_test_pair(Lan *,Lan *);
size_t lan_test_packet(Lan *,unsigned char *);
size_t lan_test_to(Lan *,int,unsigned char *);

int main(void) {
    Lan *peers[LAN_PLAYERS];
    for(int k=0;k<LAN_PLAYERS;k++)peers[k]=lan_create();
    lan_test_lobby(peers[0],peers[1]);
    for(int k=2;k<LAN_PLAYERS;k++)lan_test_guest(peers[0],peers[k],k);
    for(int k=1;k<LAN_PLAYERS;k++) {
        unsigned char packet[LAN_PACKET],from[4]={127,0,0,1};
        size_t n=lan_test_to(peers[0],k,packet);
        lan_receive(peers[k],packet,n,from,1234,1);
    }
    const unsigned ticks[]={100,90,90,120,110,130},scores[]={100,300,300,200,250,50};
    const int finish_order[]={1,2,0,4,3,5},score_place[]={5,1,1,4,3,6};
    for(int own=0;own<LAN_PLAYERS;own++) {
        NetRace g={.on=3,.lan=peers[own]};int grid[N_RACE_AI+1]={0};
        assert(ng_field(&g,grid)==5 && g.own==own && grid[0]==own+1);
        RrRound round={.count=6};round.done[0]=1;
        for(int k=0;k<g.cars;k++) {
            int id=g.player[k];assert(id!=own && grid[k+1]==id+1);
            g.last[k].finished=1;g.last[k].finish_tick=ticks[id];g.last[k].score=scores[id];
            round.done[k+1]=1;
        }
        int place=1;ng_settle(&g,&round,(int)ticks[own],0,&place);
        int expected=0;while(finish_order[expected]!=own)expected++;
        assert(place==expected+1);
        int order[]={0,1,2,3,4,5};
        for(int a=1;a<LAN_PLAYERS;a++) {
            int v=order[a],b=a;
            while(b && lan_result_after(ng_result_key(&g,&round,order[b-1]),round.finish_time[order[b-1]],0,
                                       ng_result_key(&g,&round,v),round.finish_time[v],0)) {
                order[b]=order[b-1];b--;
            }
            order[b]=v;
        }
        for(int k=0;k<LAN_PLAYERS;k++)assert((order[k]?g.player[order[k]-1]:own)==finish_order[k]);
        /* Scores win over time, and equal banked scores share a place. */
        assert(ng_score_place(&g,scores[own],0)==score_place[own]);
        ng_settle(&g,&round,9999,0,&place);assert(g.finish==(int)ticks[own]);
        for(int k=0;k<g.cars;k++) {
            g.last[k].finished=0;g.last[k].failed=1;g.last[k].score=LAN_SCORE_MAX;
        }
        assert(ng_score_place(&g,0,0)==1);
        for(int k=0;k<g.cars;k++){g.last[k].failed=0;g.last[k].quit=1;}
        assert(ng_score_place(&g,0,1)==1);
    }
    /* The actual sender carries each local Drag failure, and both are DNF.
     * A remote failure does not disappear, count as a finisher or keep waiting. */
    for(int reason=RR_FAIL_ENGINE;reason<=RR_FAIL_CRASH;reason++) {
        Lan *a=lan_create(),*b=lan_create();lan_test_pair(a,b);
        NetRace g={.on=3,.lan=b,.sent=-1};PhysRideState ride={0};
        float pos[3]={1,2,3},vel[2]={0,0};
        ng_send(&g,10,pos,vel,0,&ride,0,800,0,0,0,0,1,reason,0);
        unsigned char packet[LAN_PACKET],from[4]={127,0,0,1};size_t n=lan_test_packet(b,packet);
        lan_receive(a,packet,n,from,1234,1);
        assert(lan_player(a,1)->failed==reason && !lan_player(a,1)->finished);
        NetRace host={.on=3,.lan=a};int grid[N_RACE_AI+1];assert(ng_field(&host,grid)==1);
        RrRound round={.count=2,.done={1,1}};AiRace drivers[N_RACE_AI]={0};
        drivers[0].progress.failed=reason;
        assert(!ng_others_racing(&host,drivers));
        assert(ng_result_key(&host,&round,1)==2 && ng_result_key(&host,&round,0)==0);
        int place=2;ng_settle(&host,&round,100,0,&place);assert(place==1);
        AiCar car={0};ng_drive(&host.last[0],10,&car);
        assert(car.pos[0]==1 && car.pos[1]==2); /* failed cars still have an owner pose */
        lan_destroy(a);lan_destroy(b);
    }
    /* A departed guest leaves no hole in the next race's grid numbers. */
    {
        Lan *a=lan_create(),*b=lan_create(),*d=lan_create();lan_test_lobby(a,b);lan_test_guest(a,d,3);
        unsigned char packet[LAN_PACKET],from[4]={127,0,0,1};size_t n=lan_test_to(a,3,packet);
        lan_receive(d,packet,n,from,1234,1);
        NetRace g={.on=3,.lan=d};int grid[N_RACE_AI+1]={0};
        assert(ng_field(&g,grid)==2 && grid[0]==3 && grid[1]==1 && grid[2]==2);
        lan_destroy(a);lan_destroy(b);lan_destroy(d);
    }
    for(int k=0;k<LAN_PLAYERS;k++)lan_destroy(peers[k]);
    puts("lan_race_test: PASS (six owners, grid numbers, finish ticks/ties, score ties, failure/quit order)");
    return 0;
}
