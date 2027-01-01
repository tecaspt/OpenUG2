#ifndef OPENUG2_LAN_DRIFT_H
#define OPENUG2_LAN_DRIFT_H

#include "lan_crossing.h"
#include <stddef.h>

enum { LAN_DRIFT_PENDING = 512, LAN_DRIFT_BATCH = 24 };

typedef struct {
    float reference_speed;
    int vehicle_class;
} LanDriftProfile;

typedef struct {
    float speed, angle, impulse, from[2], to[2];
    uint8_t wheels, negative, recovery, crossed;
} LanDriftSample;

/* count and ack are absolute ticks. The first tick is one. */
typedef struct {
    uint32_t count, ack;
    LanDriftSample history[LAN_DRIFT_PENDING];
} LanDriftQueue;

static inline int lan_drift_profile_valid(const LanDriftProfile *p) {
    return p && isfinite(p->reference_speed) && p->reference_speed>0 &&
           p->vehicle_class>=0 && p->vehicle_class<=3;
}

static inline int lan_drift_sample_valid(const LanDriftSample *s) {
    const float pi=0x1.921fb6p+1f;
    return s && isfinite(s->speed) && s->speed>=0 &&
           isfinite(s->angle) && s->angle>=-pi && s->angle<=pi &&
           isfinite(s->impulse) && s->impulse>=0 && s->wheels<=4 &&
           s->negative<=1 && s->recovery<=1 && s->crossed<=1 &&
           (!s->crossed || (lan_crossing_position(s->from[0],s->from[1]) &&
                            lan_crossing_position(s->to[0],s->to[1])));
}

static inline int lan_drift_record(LanDriftQueue *q,uint32_t tick,
                                   const LanDriftSample *s) {
    if(!q || q->ack>q->count || q->count-q->ack>=LAN_DRIFT_PENDING ||
       q->count==UINT32_MAX || tick!=q->count+1 || !lan_drift_sample_valid(s))return 0;
    q->history[(tick-1)%LAN_DRIFT_PENDING]=*s;
    q->count=tick;
    return 1;
}

static inline const LanDriftSample *lan_drift_pending(const LanDriftQueue *q,uint32_t tick) {
    if(!q || q->ack>q->count || q->count-q->ack>LAN_DRIFT_PENDING ||
       tick<=q->ack || tick>q->count)return NULL;
    return &q->history[(tick-1)%LAN_DRIFT_PENDING];
}

static inline int lan_drift_ack(LanDriftQueue *q,uint32_t tick) {
    if(!q || q->ack>q->count || q->count-q->ack>LAN_DRIFT_PENDING ||
       tick<=q->ack || tick>q->count)return 0;
    q->ack=tick;
    return 1;
}
#endif
