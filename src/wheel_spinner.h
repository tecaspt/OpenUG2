#ifndef OPENUG2_WHEEL_SPINNER_H
#define OPENUG2_WHEEL_SPINNER_H

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

/* The four loose faces have their own inertia. Vehicle construction clears
 * both arrays (0x60467e). Repositioning the hubs does not restart them. */
typedef struct {
    float omega[4], phase[4], before[4];
} WheelSpinnerMotion;

/* 0x5ecac0. Use the same signed radians per second as the wheel solver.
 * Advance the unwrapped phase with the new velocity before rounding both
 * stores to single precision. The interpolator is presentation only. */
static inline void wheel_spinner_step(WheelSpinnerMotion *m,const float wheel[4],float dt) {
    if(!(dt>0) || !isfinite(dt))return;
    for(int k=0;k<4;k++) {
        m->before[k]=m->phase[k];
        if(!isfinite(wheel[k]))continue;
        double omega=m->omega[k]+((double)wheel[k]-m->omega[k])*.0035f/.0225f*dt;
        double phase=m->phase[k]+omega*dt;
        if(fabs(omega)>FLT_MAX || fabs(phase)>FLT_MAX)continue;
        m->omega[k]=(float)omega;
        m->phase[k]=(float)phase;
    }
}

static inline float wheel_spinner_sample(const WheelSpinnerMotion *m,int k,float alpha) {
    if(alpha>=1)return m->phase[k];
    if(!(alpha>0))return m->before[k];
    return m->before[k]+(m->phase[k]-m->before[k])*alpha;
}

/* 0x5eca23 and 0x43c2b0. Only the displayed angle wraps, in 16-bit turns. */
static inline float wheel_spinner_angle(float phase) {
    if(!isfinite(phase))return 0;
    int units=(int)fmod((double)phase*10430.3779296875,65536.0);
    return (uint16_t)units*0.0000958738019107841f;
}

/* 0x630f30 and 0x6311aa. All four faces share the incoming angle. A cover
 * holds it, otherwise each car pass advances it by half a degree. */
static inline float wheel_spinner_room(float *degrees,int hold) {
    float angle=*degrees;
    if(!hold) {
        *degrees+=.5f;
        if(*degrees>360)*degrees-=360;
    }
    uint32_t units=(uint32_t)(angle*65536.f)/360u;
    return (uint16_t)units*0.0000958738019107841f;
}

/* The right hub is turned half a revolution around Z after the axle roll.
 * Undo the carrier's roll and apply the independent face angle. This keeps
 * the steering, suspension, tyre scale, handedness and hub centre unchanged. */
static inline void wheel_spinner_matrix(float out[16],const float wheel[16],int right,
                                        float carrier_cos,float carrier_sin,float angle) {
    float c=cosf(angle),s=sinf(angle);
    float dc=c*carrier_cos+s*carrier_sin;
    float ds=(s*carrier_cos-c*carrier_sin)*(right?-1.f:1.f);
    if(out!=wheel)memcpy(out,wheel,16*sizeof *out);
    for(int i=0;i<3;i++) {
        float x=wheel[i],z=wheel[8+i];
        out[i]=dc*x-ds*z;
        out[8+i]=ds*x+dc*z;
    }
}
#endif
