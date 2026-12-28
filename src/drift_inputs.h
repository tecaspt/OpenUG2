#ifndef OPENUG2_DRIFT_INPUTS_H
#define OPENUG2_DRIFT_INPUTS_H

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ug2_track_collision.h"

/* Collision uses the effective event identity to select barriers at load time.
 * Drift ground queries use only NONE and the event's own BARRIERS group. */
int drift_inputs_event_group(const UG2TrackCollision *data,int event);

/* The index bounds per-tick work. Missing geometry/index gives neutral road. */
static inline int drift_inputs_surface(const UG2TrackCollision *data,int event_group,
                                       float x,float y,float z) {
    if(!data || !data->polygons || !isfinite(x) || !isfinite(y) || !isfinite(z))return 1;
    const UG2TrackIndex *ix=&data->index;
    if(!ix->start || !ix->list || ix->gw<=0 || ix->gh<=0)return 1;
    int cx=ug2_tc_index_coord(x,ix->x0,ix->gw),cy=ug2_tc_index_coord(y,ix->y0,ix->gh);
    size_t cell=(size_t)cy*(size_t)ix->gw+(size_t)cx;
    float best=-INFINITY;int surface=1;
    static const int tri[2][3]={{0,1,2},{0,2,3}};
    for(int n=ix->start[cell];n<ix->start[cell+1];n++) {
        size_t k=(size_t)ix->list[n];if(k>=data->count)continue;
        const UG2TrackPolygon *p=&data->polygons[k];
        int group=p->metadata[0];
        if((p->metadata[3]&0x0a) || (group && group!=event_group))continue;
        for(int t=0;t<2;t++) {
            const float *a=p->corners[tri[t][0]],*b=p->corners[tri[t][1]],*c=p->corners[tri[t][2]];
            float d=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1]);
            if(fabsf(d)<1e-9f)continue;
            float u=((b[1]-c[1])*(x-c[0])+(c[0]-b[0])*(y-c[1]))/d;
            float v=((c[1]-a[1])*(x-c[0])+(a[0]-c[0])*(y-c[1]))/d;
            float w=1-u-v;
            if(u<-.01f || v<-.01f || w<-.01f)continue;
            float height=u*a[2]+v*b[2]+w*c[2];
            if(height<=z+1.f && height>best){best=height;surface=p->attribute;}
        }
    }
    return surface;
}

static inline int drift_inputs_wheel_count(const UG2TrackCollision *data,int event_group,
        const float pos[3],float heading,float front_axle,float rear_axle,
        float front_track,float rear_track) {
    if(!pos || !isfinite(heading))return 0;
    float c=cosf(heading),s=sinf(heading);int count=0;
    for(int i=0;i<4;i++) {
        float x=i<2?front_axle:rear_axle;
        float y=(i<2?front_track:rear_track)*.5f*(i&1?-1.f:1.f);
        count+=drift_inputs_surface(data,event_group,pos[0]+c*x-s*y,pos[1]+s*x+c*y,pos[2])!=1;
    }
    return count;
}
#endif
