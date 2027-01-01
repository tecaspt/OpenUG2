#ifndef OPENUG2_CAR_BODY_BOUNDS_H
#define OPENUG2_CAR_BODY_BOUNDS_H

#include "nfsu2.h"
#include <math.h>

/* Preserve the per-car fallback values when no wheel records are present. */
#define WHEEL_SEED_FRONTF 0.639f   /* fallback-only: fraction of front body extent */
#define WHEEL_SEED_REARF  0.597f   /* fallback-only: fraction of rear body extent  */
#define WHEEL_SEED_TRACKF 0.760f   /* fallback-only: fraction of half-width -> track */

/* Use the same validated shell when setting up the grid with or without a renderer. */
static inline int car_body_bounds(const N2Scene *car, float bb[6]) {
    for(int a=0;a<3;a++){bb[a]=1e30f;bb[a+3]=-1e30f;}
    for(int i=0;i<car->count;i++) {
        const N2Mesh*m=&car->meshes[i];
        if(!m->verts || !m->idx || m->nverts<=0 || m->nidx<=0 || m->nidx%3)return 0;
        for(int j=0;j<m->nidx;j++)if(m->idx[j]>=m->nverts)return 0;
        for(int v=0;v<m->nverts;v++) {
            const float*p=m->verts+v*5;
            for(int a=0;a<5;a++)if(!isfinite(p[a]))return 0;
            if(m->cat!=N2_CAR_TIRE && m->car_material!=N2_MAT_LICENSEPLATE)for(int a=0;a<3;a++) {
                bb[a]=fminf(bb[a],p[a]);bb[a+3]=fmaxf(bb[a+3],p[a]);
            }
        }
    }
    for(int a=0;a<3;a++)if(bb[a+3]-bb[a]<0.01f)return 0;
    return 1;
}

#endif
