/* Listener and emitter geometry shared by traffic effects. */
#ifndef OPENUG2_TRAFFIC_LISTENER_H
#define OPENUG2_TRAFFIC_LISTENER_H
#include <math.h>

typedef struct { float pos[3], forward[3], speed, velocity[3]; } TrafficLocal;
typedef struct { float pos[3], velocity[2]; } TrafficCar;

/* Sound allocation and the horn cone both use the nearest local car
 * in 3D. The speed test (0x475690) consults the first local separately. */
static inline int traffic_nearest(const TrafficCar *car,const TrafficLocal *locals,int count,float *metres) {
    if (!car || !locals || count<1 || count>2) return -1;
    int best=-1;
    float range=INFINITY;
    for (int i=0;i<count;i++) {
        const float *p=locals[i].pos;
        float x=p[0]-car->pos[0], y=p[1]-car->pos[1], z=p[2]-car->pos[2];
        float d=x*x+y*y+z*z;
        if (d<range) { range=d; best=i; }
    }
    if (metres && best>=0) *metres=sqrtf(range);
    return best;
}

/* The speed gate uses signed velocity along the full vehicle axis.
 * Velocity components arrive in metres per second, including vertical. */
static inline TrafficLocal traffic_listener(const float pos[3],const float velocity[3],const float forward[3]) {
    TrafficLocal result={0};
    for (int i=0;i<3;i++) {
        result.pos[i]=pos[i];
        result.velocity[i]=velocity[i];
        result.forward[i]=forward[i];
        result.speed+=velocity[i]*forward[i];
    }
    return result;
}

static inline float traffic_magnitude(const TrafficLocal *p) {
    return p ? hypotf(hypotf(p->velocity[0],p->velocity[1]),p->velocity[2]) : 0;
}
#endif
