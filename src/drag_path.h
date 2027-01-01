/* Turning consumes more of the driver's lookahead than a straight line. */
#ifndef OPENUG2_DRAG_PATH_H
#define OPENUG2_DRAG_PATH_H
#include <math.h>

typedef struct {
    float xyz[3];
    int sample;
} DragPathPoint;

static inline float drag_path_length(const float a[3],const float b[3]) {
    float x=b[0]-a[0],y=b[1]-a[1],z=b[2]-a[2];
    return sqrtf(x*x+y*y+z*z);
}

/* 0x404cd0. Test spacing and direction before appending a sample. */
static inline int drag_path_accept(const DragPathPoint *path,int count,const float pos[3],
                                   const DragPathPoint *next) {
    if(count>=20)return 0;
    if(count<=0)return 1;
    const float *last=path[count-1].xyz;
    float dx=next->xyz[0]-last[0],dy=next->xyz[1]-last[1];
    float gap2=dx*dx+dy*dy;
    if(gap2<1.f)return 0;
    if(gap2<400.f) {
        const float *prev=count==1?pos:path[count-2].xyz;
        if((last[0]-prev[0])*dx+(last[1]-prev[1])*dy<0)return 0;
    }
    return 1;
}

/* 0x415630. The first leg starts at the car, not the preceding road node.
 * The corner cost changes five seconds into the race. Beyond the last
 * sample continue along the final leg instead of aiming back at the line. */
static inline int drag_path_aim(const DragPathPoint *path,int count,const float pos[3],
                                const float vel[2],float budget,float seconds,float target[2]) {
    target[0]=pos[0];target[1]=pos[1];
    if(count<=0)return -1;
    float vx=vel[0],vy=vel[1];
    if(vx==0 && vy==0)vx=1;
    int i=0;
    while(i<count-1 && (path[i].xyz[0]-pos[0])*vx+(path[i].xyz[1]-pos[1])*vy<=0)i++;
    const float *prev=pos,*a=pos;
    float prior=0,weight=seconds<5.f?7.f:1.f;
    for(;i<count;i++) {
        const float *b=path[i].xyz;
        float leg=drag_path_length(a,b);
        float bend=a==pos?0:fmaxf(0,prior+leg-drag_path_length(prev,b));
        float cost=leg+weight*bend;
        if(budget<=cost && cost>0) {
            float t=budget/cost;
            target[0]=a[0]+t*(b[0]-a[0]); target[1]=a[1]+t*(b[1]-a[1]);
            return i;
        }
        budget-=cost;
        prev=a;a=b;prior=leg;
    }
    const float *end=path[count-1].xyz;
    const float *start=count>1?path[count-2].xyz:pos;
    float leg=drag_path_length(start,end);
    float t=leg>0?budget/leg:0;
    target[0]=end[0]+t*(end[0]-start[0]); target[1]=end[1]+t*(end[1]-start[1]);
    return count-1;
}
#endif
