/* Hydraulic extension and body impulse, in wheel order FL FR RR RL. */
#ifndef OPENUG2_HYDRAULIC_MOTION_H
#define OPENUG2_HYDRAULIC_MOTION_H
#include "contact.h"
#include "body_response.h"
#include <stdint.h>

typedef struct { float extension[4]; int status[4]; unsigned force; } HydraulicMotion;

/* The rest test precedes the hydraulic update. It sees this frame's bounce
 * requests and the previous substep's movement statuses (0x5992b0). */
static inline int hydraulic_keeps_awake(const HydraulicMotion *m,const float bounce[4]) {
    for (int i=0;i<4;i++)
        if (bounce[i]>0 || m->status[i]==2 || m->status[i]==3) return 1;
    return 0;
}

/* Front and rear pairs first raise the opposite axle. A side pair allows
 * impulses without raising any corners. The tests use nonzero inputs. */
static inline unsigned hydraulic_pair_mask(const float bounce[4]) {
    if (bounce[0]!=0 && bounce[1]!=0) return 12;
    if (bounce[2]!=0 && bounce[3]!=0) return 3;
    if ((bounce[1]!=0 && bounce[2]!=0) || (bounce[0]!=0 && bounce[3]!=0)) return 32;
    return 0;
}

/* Mode 1, finite inputs. The caller clears the force bits once per frame.
 * A retained collision event freezes both extension and status. */
static inline void hydraulic_motion_step(HydraulicMotion *m,const float target[4],
    const float bounce[4],int8_t events,float h,const CtWheel wheel[4],
    ResBody *body,BodyMotion *pose) {
    if (events>0) return;
    unsigned mask=hydraulic_pair_mask(bounce);
    for (int i=0;i<4;i++) {
        float goal=0.2f*target[i], old=m->extension[i];
        if ((mask & (1u<<i)) && goal<0.2f) goal=0.2f;
        if (goal>old) {
            float value=old+0.5f*h;
            m->extension[i]=value<goal?value:goal;
            m->status[i]=2;
        } else if (goal<old) {
            /* Only the lower stop limits the downward stroke. */
            float value=old-0.5f*h;
            m->extension[i]=value>0.0f?value:0.0f;
            m->status[i]=3;
        } else m->status[i]=old>0.0f?1:0;
    }
    if (!mask) return;
    for (int i=0;i<4;i++)
        if (((mask & (1u<<i)) && m->extension[i]<0.2f) ||
            (bounce[i]>0.0f && wheel[i].travel< -0.01f)) return;
    for (int i=0;i<4;i++) if (bounce[i]>0.0f) {
        const float *w=pose->omega, *a=wheel[i].arm;
        float v[3]={w[1]*a[2]-w[2]*a[1],w[2]*a[0]-w[0]*a[2],w[0]*a[1]-w[1]*a[0]};
        for (int j=0;j<3;j++) v[j]+=body->velocity[j];
        double s=res_dot(wheel[i].normal,v);
        if (s<0.0f) continue;
        double k=bounce[i]*(0.9f-0.3f*s);
        if (k>0.0f) {
            float impulse[3];
            for (int j=0;j<3;j++) impulse[j]=(float)(k*body->mass*wheel[i].normal[j]);
            /* 0x59bc60 changes momentum. The next body post publishes
             * velocity and spin, so all four corners see the same inputs. */
            body_impulse(pose,body,impulse,a,1.0f);
            m->force |= 1u<<i;
        }
    }
}
#endif
