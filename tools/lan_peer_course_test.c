/* Exercise LAN course preparation against the installed game's events and cars. */
#include "lan_peer_course.h"
#include "lan_course.h"
#include "lan_event.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t event;
    int kind, laps, reverse, players;
    int seat[LAN_PLAYERS];
} Case;

static const char *const stock_cars[] = {
    "PEUGOT", "HUMMER", "GOLF", "FOCUS", "CIVIC", "350Z"
};

typedef struct {
    LanLayout layout;
    float position[LAN_PLAYERS][3];
} View;

static void check_case(const char *data,const Case *test,int own,View *view) {
    const char *car[LAN_PLAYERS]={0};
    for(int k=0;k<test->players;k++)car[test->seat[k]]=stock_cars[k];
    LanRace settings={.event=test->event,.laps=(uint8_t)test->laps,
        .reverse=(uint8_t)test->reverse,.kind=(uint8_t)test->kind};
    WRace race={0};int circuit=-1;
    float position[LAN_PLAYERS][3];
    memset(position,0x7f,sizeof position);

    assert(peer_prepare_course(data,&settings,car,own,&race,&circuit,position));
    assert(race.active && race.ngate>0 && race.ngate<=LAN_LAYOUT_GATES);
    assert(race.ngrid>=test->players && race.grid_named);
    assert(circuit==(test->laps>1) && race.maxlaps==test->laps && race.kind==test->kind);
    LanLayout layout;
    assert(lan_course_export(&layout,&race,circuit));
    assert(layout.count==race.ngate && layout.circuit==circuit);

    int rank[LAN_PLAYERS]={0},next_slot=0;
    for(int k=0;k<test->players;k++)rank[test->seat[k]]=k+1;
    for(int seat=0;seat<LAN_PLAYERS;seat++) {
        if(!rank[seat]) {
            assert(position[seat][0]==0.0f && position[seat][1]==0.0f &&
                   position[seat][2]==0.0f);
            continue;
        }
        for(int axis=0;axis<3;axis++)assert(isfinite(position[seat][axis]));
        /* The grid search may skip unavailable source slots, keeping the
         * roster in compact order. Ground contact sets Z after placement. */
        while(next_slot<race.ngrid && (position[seat][0]!=race.grid[next_slot][0] ||
                                       position[seat][1]!=race.grid[next_slot][1]))next_slot++;
        assert(next_slot<race.ngrid);
        next_slot++;
    }
    view->layout=layout;
    memcpy(view->position,position,sizeof position);
    printf("event=%u kind=%s reverse=%d players=%d own=%d gates=%d PASS\n",
        test->event,n2_race_name(test->kind),test->reverse,test->players,own,race.ngate);
}

static void reject_bad_car(const char *data) {
    const char *car[LAN_PLAYERS]={"NOT_A_STOCK_CAR","GOLF"};
    LanRace settings={.event=4014,.laps=2,.kind=N2_RACE_CIRCUIT};
    WRace race={0};int circuit=-1;float position[LAN_PLAYERS][3];
    assert(!peer_prepare_course(data,&settings,car,0,&race,&circuit,position));
    puts("invalid catalog car rejected PASS");
}

int main(int argc,char **argv) {
    const char *data=argc>1?argv[1]:getenv("OPENUG2_DATA");
    if(!data || !*data) {
        fprintf(stderr,"Usage: lan_peer_course_test DATAROOT\n");
        return 2;
    }
    static const Case cases[]={
        /* Two seats, including the highest available room slot. */
        {4014,N2_RACE_CIRCUIT,2,0,2,{0,5}},
        /* Four seats and both directions of the same Sprint. */
        {4002,N2_RACE_CIRCUIT,2,0,4,{0,2,4,5}},
        {4141,N2_RACE_SPRINT,1,0,4,{0,2,4,5}},
        {4141,N2_RACE_SPRINT,1,1,4,{0,2,4,5}},
        /* The three-seat Drag event has a dedicated room capacity. */
        {4402,N2_RACE_DRAG,1,0,3,{0,3,5}},
        {4603,N2_RACE_STREETX,4,0,4,{0,2,4,5}},
        {4701,N2_RACE_URL,2,0,6,{0,1,2,3,4,5}},
        {4312,N2_RACE_DRIFT,4,0,4,{0,2,4,5}},
        {4174,N2_RACE_DRIFT,1,0,4,{0,2,4,5}},
    };
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++) {
        const Case *test=&cases[i];
        assert(test->players>=2 && test->players<=lan_capacity(test->event,test->kind));
        View a,b;
        check_case(data,test,test->seat[0],&a);
        check_case(data,test,test->seat[test->players-1],&b);
        assert(lan_layout_matches(&a.layout,&b.layout));
        for(int k=0;k<LAN_PLAYERS;k++)
            for(int j=0;j<3;j++)assert(a.position[k][j]==b.position[k][j]);
    }
    reject_bad_car(data);
    return 0;
}
