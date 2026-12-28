/* Geometry fallback for cars without fitted showroom dimensions. */
#ifndef OPENUG2_FE_SHOWROOM_STANCE_H
#define OPENUG2_FE_SHOWROOM_STANCE_H
#include "nfsu2.h"
#include <math.h>
#include <string.h>

/* The shared car renderer lifts along world Z, independent of chassis up. */
#define N2_CAR_RENDER_Z_LIFT .01f
static void n2_car_render_lift(float model[16]) {
    model[14]+=N2_CAR_RENDER_Z_LIFT;
}

/* Steer the wheel basis in body space while keeping its hub fixed. */
static void fe_showroom_steer_wheel(const float wheel[16],float angle,float out[16]) {
    float c=cosf(angle),s=sinf(angle);
    memcpy(out,wheel,16*sizeof *out);
    for(int col=0;col<3;col++) {
        float x=wheel[4*col],y=wheel[4*col+1];
        out[4*col]=c*x-s*y;
        out[4*col+1]=s*x+c*y;
    }
}

/* Returns the common wheel-model ride and copies parked transforms to out.
 * It retains all hub offsets and lifts the assembly as a whole. Missing or
 * invalid source geometry leaves the caller's fallback. */
static int fe_showroom_seat_wheels(const N2Scene *scene,int stock,int custom,
                                   const float wheel[4][16],float out[4][16],
                                   float *ride) {
    if(!scene || !scene->meshes || !wheel || !out || !ride || scene->count<=0 ||
       (!custom && (stock<0 || stock>=scene->count)))return 0;
    float lows[4]={1e30f,1e30f,1e30f,1e30f};
    for(int i=0;i<scene->count;i++) {
        const N2Mesh *m=&scene->meshes[i];
        if(!custom && (m->car_mount!=N2_MOUNT_WHEEL || m->tierid!=scene->meshes[stock].tierid))continue;
        if(!m->verts || !m->idx || m->nverts<=0 || m->nidx<=0)continue;
        for(int j=0;j<m->nidx;j++) {
            if(m->idx[j]>=m->nverts)return 0;
            const float *v=m->verts+(size_t)m->idx[j]*5;
            for(int k=0;k<4;k++) {
                float z=wheel[k][2]*v[0]+wheel[k][6]*v[1]+wheel[k][10]*v[2]+wheel[k][14];
                if(!isfinite(z))return 0;
                if(z<lows[k])lows[k]=z;
            }
        }
    }
    float lowest=lows[0];
    for(int k=0;k<4;k++) {
        if(lows[k]>=1e20f)return 0;
        if(lows[k]<lowest)lowest=lows[k];
    }
    memcpy(out,wheel,4*16*sizeof(float));
    *ride=-lowest;return 1;
}
#endif
