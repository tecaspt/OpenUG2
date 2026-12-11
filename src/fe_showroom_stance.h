/* Ground the selected wheel meshes on the showroom's level subdisk. */
#ifndef OPENUG2_FE_SHOWROOM_STANCE_H
#define OPENUG2_FE_SHOWROOM_STANCE_H
#include "nfsu2.h"
#include <math.h>
#include <string.h>

/* Returns the common wheel-model ride and copies parked transforms to out.
 * Each hub's local Z is adjusted independently, so different radii or mount
 * offsets cannot leave one wheel above the plane. The body transform is not
 * changed. Missing or invalid source geometry leaves the caller's fallback. */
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
    for(int k=0;k<4;k++)out[k][14]+=lowest-lows[k];
    *ride=-lowest;return 1;
}
#endif
