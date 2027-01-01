#ifndef RACE_INTRO_MOTION_H
#define RACE_INTRO_MOTION_H

#include <math.h>
#include <limits.h>

typedef struct {
    float previous[2];
    int tick, valid;
    float phase[4], delta[4], slip[4];
} RaceIntroMotion;

static inline void race_intro_motion_hold(RaceIntroMotion *m) {
    for(int k=0;k<4;k++) m->delta[k]=m->slip[k]=0;
    m->valid=0;
}

/* The path moves the car without driving its gearbox. Project adjacent
   samples onto its forward axis for the wheel-speed rule at 0x5ab88a.
   Intro tracks have no front brake multiplier cue, so it stays at one. */
static inline void race_intro_motion_step(RaceIntroMotion *m,int tick,const float pos[3],
    float heading,float dt,const float radius[4],float rear_share,float burnout_rps) {
    const float tau=6.2831853071795864769f;
    for(int k=0;k<4;k++) m->delta[k]=m->slip[k]=0;
    if(!isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2]) ||
       !isfinite(heading) || !isfinite(dt) || dt<=0) {
        m->valid=0;
        return;
    }
    if(m->valid && m->tick<INT_MAX && tick==m->tick+1) {
        float v=((pos[0]-m->previous[0])*cosf(heading)+
                 (pos[1]-m->previous[1])*sinf(heading))/dt;
        if(isfinite(v)) {
            if(fabsf(v)<0.1f) v=0;
            float extra[2]={0};
            if(isfinite(rear_share) && rear_share>=0 && isfinite(burnout_rps)) {
                if(rear_share<.2f) extra[0]=tau*burnout_rps;
                else if(rear_share>.8f) extra[1]=tau*burnout_rps;
                else if(v>0) extra[0]=extra[1]=tau*burnout_rps;
            }
            for(int k=0;k<4;k++) {
                if(!isfinite(radius[k]) || radius[k]<=0) continue;
                float speed=v/radius[k]+extra[k/2];
                float delta=speed*dt;
                if(isfinite(delta)) {
                    /* Contact speed minus tyre surface speed (0x5ab6c7).
                       Rolling cancels out, leaving only the scripted slip. */
                    m->slip[k]=-extra[k/2]*radius[k];
                    m->delta[k]=delta;
                    m->phase[k]=fmodf(m->phase[k]+fmodf(delta,tau),tau);
                }
            }
        }
    }
    m->previous[0]=pos[0]; m->previous[1]=pos[1];
    m->tick=tick; m->valid=1;
}

static inline float race_intro_motion_sample(const RaceIntroMotion *m,int wheel,float alpha) {
    if(wheel<0 || wheel>=4 || !isfinite(alpha) || alpha<0 || alpha>1) return 0;
    return m->phase[wheel]-(1-alpha)*m->delta[wheel];
}
#endif
