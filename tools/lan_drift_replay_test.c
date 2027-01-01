#include "lan_drift_replay.h"
#include "race.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static WRace drift_course(void) {
    WRace race={0};
    race.kind=N2_RACE_DRIFT;race.active=1;race.maxlaps=1;race.ngate=2;
    race.gate[0]=(WGate){.x=0,.dx=1,.half=4};
    race.gate[1]=(WGate){.x=10,.dx=1,.half=4};
    return race;
}

static void same_drift(const RrDrift *a,const RrDrift *b) {
    assert(a->initialized==b->initialized && a->state==b->state);
    assert(a->bank==b->bank && a->chain==b->chain && a->raw_chain==b->raw_chain);
    assert(a->duration==b->duration && a->quiet==b->quiet);
    assert(a->speed_multiplier==b->speed_multiplier && a->multiplier==b->multiplier);
    assert(a->directional_active==b->directional_active);
    assert(a->directional_elapsed==b->directional_elapsed);
    assert(a->bonus_active==b->bonus_active);
    assert(a->banked_chains==b->banked_chains && a->cancelled_chains==b->cancelled_chains);
    assert(a->wall.pending==b->wall.pending && a->wall.open==b->wall.open);
    assert(a->wall.age==b->wall.age && a->wall.quiet==b->wall.quiet);
}

/* Sample the same values the game produces after its supplied-input step. */
static LanDriftSample reference_step(WRace *race,const LanDriftProfile *profile,
                                      const float velocity[2],int wheels,int recovery,
                                      float impulse) {
    RrDriftInputs input=rr_drift_inputs_default();
    input.vehicle_class=profile->vehicle_class;
    input.wheel_reference_speed=profile->reference_speed;
    input.wheel_nonunit_count=wheels;
    if(recovery)rr_drift_cancel(&race->drift);
    race->drift.wall.pending=impulse;
    race_drift_step_supplied(&race->drift,velocity,0,1.0f/PHYS_TICKRATE,&input);
    return (LanDriftSample){.speed=input.speed,.angle=input.angle,.impulse=impulse,
        .wheels=(uint8_t)wheels,.negative=(uint8_t)input.directional_trigger,
        .recovery=(uint8_t)recovery};
}

static void score_and_finish(void) {
    WRace src=drift_course(),reference=src;
    LanCourse course;LanDriftReplay replay={0};
    const LanDriftProfile profile={.reference_speed=100,.vehicle_class=2};
    assert(lan_course_begin(&course,&src,0,5,0));
    world_race_begin(&reference,5,0);
    for(uint32_t tick=1;tick<=180;tick++) {
        float velocity[2]={(tick>=35 && tick<42)?-.4f:.4f,.3f};
        int wheels=(int)(tick%5),recovery=tick==70;
        float impulse=tick==110?2.99f:tick==111?.02f:0;
        LanDriftSample sample=reference_step(&reference,&profile,velocity,wheels,recovery,impulse);
        if(tick==180) {
            sample.crossed=1;sample.from[0]=9;sample.to[0]=11;
            world_race_rebase(&reference,9,0);
            assert(world_race_progress_update(&reference,0,11,0));
            assert(reference.finished);
        }
        assert(lan_drift_replay_step(&replay,&course,&profile,&sample,tick,tick)==(tick==180?2:1));
        assert(replay.tick==tick && course.race.finished==reference.finished);
        same_drift(&course.race.drift,&reference.drift);
    }
    assert(course.race.drift.bank==reference.drift.bank);
}

static void rejected_reports(void) {
    WRace src=drift_course();LanCourse course;LanDriftReplay replay={0};
    LanDriftProfile profile={100,2};LanDriftSample sample={.speed=10,.angle=.3f};
    assert(lan_course_begin(&course,&src,0,5,0));
    LanCourse old_course=course;LanDriftReplay old_replay=replay;
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,2,2)==0);
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,1,0)==0);
    assert(!memcmp(&course,&old_course,sizeof course));
    assert(!memcmp(&replay,&old_replay,sizeof replay));
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,1,1)==1);
    old_course=course;old_replay=replay;
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,1,1)==0);
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,3,3)==0);
    LanDriftProfile changed=profile;changed.vehicle_class++;
    assert(lan_drift_replay_step(&replay,&course,&changed,&sample,2,2)==-1);
    changed=profile;changed.reference_speed+=1;
    assert(lan_drift_replay_step(&replay,&course,&changed,&sample,2,2)==-1);
    LanDriftSample invalid=sample;invalid.speed=NAN;
    assert(lan_drift_replay_step(&replay,&course,&profile,&invalid,2,2)==-1);
    invalid=sample;invalid.crossed=1;invalid.from[0]=19;invalid.to[0]=21;
    assert(lan_drift_replay_step(&replay,&course,&profile,&invalid,2,2)==-1);
    assert(!memcmp(&course,&old_course,sizeof course));
    assert(!memcmp(&replay,&old_replay,sizeof replay));
}

static void finish_case(int starting,int wall,int recovery) {
    WRace src=drift_course(),reference=src;LanCourse course;LanDriftReplay replay={0};
    const LanDriftProfile profile={100,2};
    const float still[2]={0,0};
    assert(lan_course_begin(&course,&src,0,5,0));world_race_begin(&reference,5,0);
    LanDriftSample sample=reference_step(&reference,&profile,still,0,0,0);
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,1,1)==1);
    reference.drift=(RrDrift){.initialized=1,.state=starting?RR_DRIFT_STARTING:RR_DRIFT_ACTIVE,
                              .bank=75,.chain=150,.raw_chain=25,.multiplier=1};
    course.race.drift=reference.drift;
    sample=reference_step(&reference,&profile,still,0,recovery,wall?3.01f:0);
    sample.crossed=1;sample.from[0]=9;sample.to[0]=11;
    world_race_rebase(&reference,9,0);
    assert(world_race_progress_update(&reference,0,11,0) && reference.finished);
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,2,2)==2);
    same_drift(&course.race.drift,&reference.drift);
    assert(course.race.drift.bank==(starting || wall || recovery?75:225));
    LanCourse old_course=course;LanDriftReplay old_replay=replay;
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,2,2)==0);
    assert(lan_drift_replay_step(&replay,&course,&profile,&sample,3,3)==-1);
    assert(!memcmp(&course,&old_course,sizeof course));
    assert(!memcmp(&replay,&old_replay,sizeof replay));
}

int main(void) {
    score_and_finish();rejected_reports();
    finish_case(0,0,0);finish_case(1,0,0);finish_case(0,1,0);finish_case(0,0,1);
    puts("lan-drift-replay-test: PASS");return 0;
}
