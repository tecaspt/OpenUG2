#ifndef OPENUG2_LAN_DRIFT_REPLAY_H
#define OPENUG2_LAN_DRIFT_REPLAY_H

#include "lan_course.h"
#include "lan_drift.h"
#include "physics.h"

/* One cursor per driver. The course owns the scoring state so that the
 * ordinary finish-line rule banks the last active chain exactly once. */
typedef struct {
    uint32_t tick;
    LanDriftProfile profile;
} LanDriftReplay;

/* 1 scores one tick, 2 also finishes, 0 waits or skips old input,
 * -1 rejects a report. A rejected crossing leaves the score intact. */
static inline int lan_drift_replay_step(LanDriftReplay *r,LanCourse *course,
        const LanDriftProfile *profile,const LanDriftSample *s,
        uint32_t tick,uint32_t host_tick) {
    if(!r || !course || !tick || !course->race.active ||
       course->race.kind!=N2_RACE_DRIFT)return -1;
    if(tick<=r->tick)return 0;
    if(course->race.finished || course->race.failed)return -1;
    if(tick!=r->tick+1 || tick>host_tick)return 0;
    if(!lan_drift_profile_valid(profile) || !lan_drift_sample_valid(s) ||
       (r->tick && (profile->vehicle_class!=r->profile.vehicle_class ||
                    profile->reference_speed!=r->profile.reference_speed)))return -1;

    const float dt=1/PHYS_TICKRATE;
    RrDrift next=course->race.drift;
    if(s->recovery)rr_drift_cancel(&next);
    RrDriftInputs input=rr_drift_inputs_default();
    input.vehicle_class=profile->vehicle_class;
    input.wheel_reference_speed=profile->reference_speed;
    input.wheel_nonunit_count=s->wheels;
    input.speed=s->speed;input.angle=s->angle;
    input.directional_trigger=s->negative;
    input.wall_cancel=rr_drift_wall_step(&next.wall,s->impulse,dt);
    next.wall.pending=0;
    rr_drift_step_inputs(&next,&input,dt);

    int result=1;
    if(s->crossed) {
        LanCrossing gate={.number=course->number+1,.tick=tick,
                          .from={s->from[0],s->from[1]},.to={s->to[0],s->to[1]}};
        RrDrift before=course->race.drift;
        course->race.drift=next;
        result=lan_course_cross(course,&gate,host_tick);
        if(result<1){course->race.drift=before;return result;}
    } else course->race.drift=next;
    r->profile=*profile;r->tick=tick;
    return result;
}

#endif
