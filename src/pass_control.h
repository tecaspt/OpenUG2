/* Game-thread trigger for stitched traffic passes. */
#ifndef OPENUG2_PASS_CONTROL_H
#define OPENUG2_PASS_CONTROL_H
#include "traffic_listener.h"
#include "stitch_events.h"

typedef struct { unsigned next; } PassSequence;
typedef struct { double started; int event,level; uint16_t pan; } PassSlot;

/* Proximity uses all three coordinates. The speed test and the choice
 * of band both use the length of the planar velocity difference. */
static inline float pass_relative(const TrafficCar *car,const TrafficLocal *p) {
    if (!car || !p) return 0;
    return hypotf(p->velocity[0]-car->velocity[0],p->velocity[1]-car->velocity[1]);
}

static inline void pass_detach(PassSlot *v) {
    if (!v) return;
    v->event=v->level=v->pan=0;
}

static inline void pass_tick(PassSequence *s,PassSlot *v,double now,int enabled,float metres,float relative) {
    if (!s || !v) return;
    if (!(relative>15) || !isfinite(relative)) {
        pass_detach(v);
        return;
    }
    if (v->event || !enabled || !(metres>=0 && metres<5) ||
        !isfinite(now) || now<v->started+3) return;
    /* Scale by 127/128 before truncating to one of three bands. Each
     * start consumes the next of six variants, shared by every slot. */
    float fraction=fminf(.99f,(relative-15)/45.f);
    int band=(int)(fraction*(3*127/128.f));
    v->event=STITCH_PASS_FIRST+6*band+(int)s->next;
    v->started=now;
    s->next=(s->next+1)%6;
}
#endif
