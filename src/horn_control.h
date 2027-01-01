/* Traffic horn eligibility and envelopes. A sound slot keeps its own
 * cooldowns across traffic respawns. Only the last start is shared. */
#ifndef OPENUG2_HORN_CONTROL_H
#define OPENUG2_HORN_CONTROL_H
#include "traffic_listener.h"
#include <math.h>
#include <stdint.h>

typedef struct { uint32_t random; double last_start; } HornSequence;
typedef struct {
    double started, ended, refused;
    float duration, gain, release;
    int patch, fading;
} HornSlot;

typedef struct {
    double started;
    int patch,level,pitch;
    uint16_t pan;
} HornRequest;

static inline int horn_direction(float *x,float *y,float z) {
    float dx=*x,dy=*y;
    float len=sqrtf(dx*dx+dy*dy+z*z);
    if (!isfinite(len)) return 0;
    if (len>0) { *x/=len; *y/=len; }
    else { *x=1; *y=0; }
    return 1;
}

/* 0x475b30 takes the sine after truncating each angle to a 16-bit turn. */
static inline float horn_sine(unsigned degrees) {
    unsigned turn=degrees*65536u/360u;
    return sinf(turn*(6.28318530718f/65536.f));
}

static inline int horn_eligible(const TrafficCar *car,const TrafficLocal *locals,int count,int drag) {
    float metres;
    int i=traffic_nearest(car,locals,count,&metres);
    if (i<0 || metres>20 || !isfinite(locals[0].speed) || !(locals[0].speed>15)) return 0;
    const TrafficLocal *p=&locals[i];
    float dx=p->pos[0]-car->pos[0], dy=p->pos[1]-car->pos[1];
    float vx=car->velocity[0], vy=car->velocity[1];
    if (!horn_direction(&vx,&vy,0) || !horn_direction(&dx,&dy,0)) return 0;
    float approach=vx*dx+vy*dy;
    if (drag) return approach>=horn_sine(205);
    float fx=p->forward[0], fy=p->forward[1];
    return approach>=horn_sine(130) && horn_direction(&fx,&fy,p->forward[2]) &&
           vx*fx+vy*fy<=horn_sine(110);
}

/* Use a local stream so an audio decision can never change traffic motion. */
static inline uint32_t horn_draw(HornSequence *s) {
    s->random=s->random*1664525u+1013904223u;
    return s->random;
}

static inline float horn_fraction(HornSequence *s) {
    return (horn_draw(s)>>8)*(1.f/16777216.f);
}

static inline void horn_detach(HornSlot *v,double now) {
    v->patch=v->fading=0;
    v->gain=v->release=0;
    v->ended=now;
}

/* Advance once for each sound update. Losing eligibility does not end a
 * playing horn. Detaching the source or completing its release does. */
static inline void horn_tick(HornSequence *s,HornSlot *v,double now,float dt,int eligible) {
    if (!(dt>0) || !isfinite(dt) || !isfinite(now)) return;
    if (v->patch) {
        if (v->fading) {
            v->release+=dt;
            if (v->release>.150f) horn_detach(v,now);
            else v->gain=1-v->release/.150f;
        } else if (now>=v->started+v->duration) {
            /* The first release update starts at full gain, even on a long frame. */
            v->fading=1;
            v->release=0;
        }
        return;
    }
    if (!eligible || now<=v->ended+3 || now<=v->refused+3) return;
    if (horn_fraction(s)<.3f && now<=s->last_start+5) {
        v->refused=now;
        return;
    }
    v->patch=5+(int)(((uint64_t)horn_draw(s)*3u)>>32);
    v->duration=1.2f+2.8f*horn_fraction(s);
    s->last_start=v->started=now;
    v->release=0;
    v->fading=0;
    v->gain=1;
}
#endif
