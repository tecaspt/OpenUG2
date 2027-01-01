#ifndef OPENUG2_LAN_TIMED_FIXTURE_H
#define OPENUG2_LAN_TIMED_FIXTURE_H

/* Synthetic track for the owner-run room lifecycle tests. */
#include "lan_course.h"
#include "lan_timing.h"
#include "lan_drift_host.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>

/* These two endpoints belong to the same test. The on-screen flow
 * compares the same public fingerprint between the two machines. */
static inline void lan_fixture_confirm(Lan *host,Lan *guest) {
    if(lan_join_step(guest)!=LAN_COMPARE)return;
    unsigned char seen[32];
    assert(lan_room_pin(host,seen) && lan_confirm_pin(guest,seen));
}

typedef struct {
    WRace race;
    LanCourse replay[LAN_PLAYERS];
    LanDriftField drift;
    int circuit;
} LanTimedFixture;

static int lan_fixture_replay(void *ctx,int slot,const LanCrossing *event,double elapsed) {
    LanTimedFixture *fixture=ctx;
    assert(slot>=0 && slot<LAN_PLAYERS);
    return lan_course_cross(&fixture->replay[slot],event,(uint32_t)floor(elapsed*60.0));
}

static void lan_fixture_host(LanTimedFixture *fixture,Lan *host,int kind,int laps) {
    *fixture=(LanTimedFixture){0};
    fixture->circuit=kind==N2_RACE_CIRCUIT || kind==N2_RACE_URL || kind==N2_RACE_STREETX;
    fixture->race=(WRace){.active=1,.kind=kind,.maxlaps=laps,.ngate=1};
    fixture->race.gate[0]=(WGate){.x=0,.dx=1,.half=4};
    LanLayout shared;
    assert(lan_course_export(&shared,&fixture->race,fixture->circuit));
    for(int k=0;k<LAN_PLAYERS;k++)
        assert(lan_course_begin(&fixture->replay[k],&fixture->race,fixture->circuit,-1,0));
    if(kind==N2_RACE_DRIFT)assert(lan_drift_bind_host(host,&shared,&fixture->drift,fixture->replay));
    else assert(lan_host_course(host,&shared,lan_fixture_replay,fixture));
}

static void lan_fixture_loaded(const LanTimedFixture *fixture,Lan *peer) {
    const LanLayout *shared=lan_loading_course(peer);
    WRace local=fixture->race;
    assert(shared && lan_course_apply(&local,fixture->circuit,shared));
    lan_loaded(peer);
    assert(lan_player(peer,lan_slot(peer))->loaded);
}

static void lan_fixture_finish(const LanTimedFixture *fixture,Lan *peer,uint32_t finish_tick) {
    unsigned crossings=fixture->circuit?(unsigned)fixture->race.maxlaps:1;
    assert(finish_tick>=crossings);
    for(unsigned n=0;n<crossings;n++)
        assert(lan_record_crossing(peer,finish_tick-crossings+1+n,-1,0,1,0));
    LanPose p={.tick=finish_tick,.pos={1,0,0}};
    lan_pose(peer,&p);
}

/* Queue a full scored slide and independently bank it through the ordinary
 * local race rules. Caller advances the network until the table settles. */
static uint32_t lan_fixture_drift(LanTimedFixture *fixture,Lan *peer,uint32_t finish_tick) {
    assert(fixture->race.kind==N2_RACE_DRIFT && !fixture->circuit && finish_tick<=LAN_DRIFT_PENDING);
    WRace reference=fixture->race;
    world_race_begin(&reference,-1,0);
    LanDriftProfile profile={.reference_speed=95,.vehicle_class=1};
    const float velocity[2]={.4f,.3f};
    for(uint32_t tick=1;tick<=finish_tick;tick++) {
        RrDriftInputs input=rr_drift_inputs_default();
        input.vehicle_class=profile.vehicle_class;input.wheel_reference_speed=profile.reference_speed;
        input.wheel_nonunit_count=4;
        race_drift_step_supplied(&reference.drift,velocity,0,1.0f/PHYS_TICKRATE,&input);
        LanDriftSample sample={.speed=input.speed,.angle=input.angle,.negative=(uint8_t)input.directional_trigger,.wheels=4};
        if(tick==finish_tick) {
            sample.crossed=1;sample.from[0]=-1;sample.to[0]=1;
            world_race_rebase(&reference,-1,0);
            assert(world_race_progress_update(&reference,0,1,0));
            assert(reference.finished);
        }
        assert(lan_record_drift(peer,tick,&profile,&sample));
    }
    LanPose pose={.tick=finish_tick,.pos={1,0,0}};lan_pose(peer,&pose);
    assert(reference.drift.bank>0);
    return (uint32_t)reference.drift.bank;
}

#endif
