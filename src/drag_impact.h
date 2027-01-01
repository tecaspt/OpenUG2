/* Observe the impulse of a single resolved Drag contact, in tonne metres per
 * second. The arcade response, sound levels and Drift accumulators are separate. */
#ifndef OPENUG2_DRAG_IMPACT_H
#define OPENUG2_DRAG_IMPACT_H
#include "ai.h"
#include "world.h"

typedef struct {
    float mass, yaw_inertia, half_length, half_width;
    float yaw_rate, vz; /* radians/s and metres/s */
    float peak;
} DragImpact;

/* 0x593a00 and 0x593a40 limit the inverse mass and scale ordinary body inertia.
 * The legacy solver supplies a horizontal normal and the actual contact point.
 * [inferred] Use box inertia when the car has no usable source record. */
static inline float drag_inverse_mass(const DragImpact *body) {
    return 1.0f/fmaxf(1.85f,body->mass);
}
static inline float drag_rotational_term(const DragImpact *body,float arm) {
    float iz=body->yaw_inertia;
    if(!(iz>0) || !isfinite(iz)) {
        float l=body->half_length>1?body->half_length:2.2f;
        float w=body->half_width>.5f?body->half_width:1;
        iz=(body->mass>0?body->mass:1.4f)*(l*l+w*w)/3;
    }
    return .4f*arm*arm/iz;
}

/* Contact speed includes rotation about the body origin. The normal points
 * toward A. For a fixed wall B and its position and velocity are absent. */
static inline float drag_contact_impulse(const DragImpact *a,const float pa[2],const float va[2],
        const DragImpact *b,const float pb[2],const float vb[2],float x,float y,float nx,float ny) {
    float ax=x-pa[0],ay=y-pa[1];
    float vx=va[0]*PHYS_TICKRATE-a->yaw_rate*ay;
    float vy=va[1]*PHYS_TICKRATE+a->yaw_rate*ax;
    float vz=a->vz,ima=drag_inverse_mass(a),imb=0;
    float inverse=ima+drag_rotational_term(a,ax*ny-ay*nx);
    if(b) {
        float bx=x-pb[0],by=y-pb[1];
        vx-=vb[0]*PHYS_TICKRATE-b->yaw_rate*by;
        vy-=vb[1]*PHYS_TICKRATE+b->yaw_rate*bx;
        vz-=b->vz;
        imb=drag_inverse_mass(b);
        inverse+=imb+drag_rotational_term(b,bx*ny-by*nx);
    }
    float closing=-(vx*nx+vy*ny);
    if(!(closing>0) || !isfinite(closing) || !(inverse>0))return 0;
    /* 0x5af31b–0x5af4e4, then 0x5af5d6–0x5af68f. Type 0 also includes
     * traffic. A fixed near-vertical surface uses the vehicle's wall factors. */
    float push=fmaxf((b?1.1f:1.05f)*closing/inverse,.3f/fmaxf(ima,imb));
    float slip=hypotf(vx*ny-vy*nx,vz);
    float friction=slip>1e-5f?(b?.3f:.09f)*fminf(slip,1):0;
    return fminf(40,push*sqrtf(1+friction*friction));
}

static inline void drag_wall_contact(void *user,const PhysWallContact *c,
                                     const float pos[2],const float vel[2]) {
    DragImpact *body=user;
    /* A prop knocked down by the host did not deliver a fixed-wall impulse. */
    if(c->first_prop_hit)return;
    float j=drag_contact_impulse(body,pos,vel,NULL,NULL,NULL,c->cx,c->cy,c->nx,c->ny);
    body->peak=fmaxf(body->peak,j);
}
static inline DragImpact drag_car_body(const AiCar *car) {
    return (DragImpact){.mass=car->mass,.yaw_inertia=car->powertrain.yaw_inertia,
        .half_length=car->half_length,.half_width=car->half_width,
        .yaw_rate=car->turn_rate*PHYS_TICKRATE,.vz=car->ride_ready?car->ride.vz:0};
}
static inline float drag_car_impulse(const AiCar *a,const AiCar *b,const PhysCarObservation *c) {
    if(!c->overlapping)return 0;
    DragImpact first=drag_car_body(a),second=drag_car_body(b);
    /* phys_car_observe points from A to B. */
    return drag_contact_impulse(&first,a->pos,a->vel,&second,b->pos,b->vel,
        c->point[0],c->point[1],-c->normal[0],-c->normal[1]);
}
#endif
