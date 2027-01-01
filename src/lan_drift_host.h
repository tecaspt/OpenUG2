#ifndef OPENUG2_LAN_DRIFT_HOST_H
#define OPENUG2_LAN_DRIFT_HOST_H
#include "lan_drift_replay.h"
#include "lan_timing.h"

/* The game and the development observer use the same host clock, driver
 * profiles and score calculation. Each course belongs to one room slot. */
typedef struct {
    LanCourse *course;
    LanDriftReplay driver[LAN_PLAYERS];
} LanDriftField;

static inline int lan_drift_host_step(void *ctx,int slot,const LanDriftProfile *profile,
        const LanDriftSample *sample,uint32_t tick,double elapsed,uint32_t *score) {
    LanDriftField *field=ctx;
    if(!field || !field->course || slot<0 || slot>=LAN_PLAYERS ||
       !score || !isfinite(elapsed) || elapsed<0)return -1;
    double limit=floor(elapsed*PHYS_TICKRATE);
    LanCourse *course=&field->course[slot];
    int result=lan_drift_replay_step(&field->driver[slot],course,profile,sample,tick,
                                    limit>=UINT32_MAX?UINT32_MAX:(uint32_t)limit);
    if(result>0)*score=(uint32_t)course->race.drift.bank;
    return result;
}

static inline int lan_drift_bind_host(Lan *l,const LanLayout *layout,
        LanDriftField *field,LanCourse courses[LAN_PLAYERS]) {
    if(!field || !courses || !lan_host_drift_course(l,layout,lan_drift_host_step,field))return 0;
    *field=(LanDriftField){.course=courses};
    return 1;
}
#endif
