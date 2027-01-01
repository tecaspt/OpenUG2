#ifndef OPENUG2_DRAG_LANE_LIMITS_H
#define OPENUG2_DRAG_LANE_LIMITS_H
#include "pe_image.h"
#include <math.h>

#define DRAG_LANE_LIMITS_MAX 18

/* The player steering controller samples a speed curve, separately from
 * lane-change restrictions. Its performance multiplier is linear. */
typedef struct {
    float distance[10];
    int loaded;
} DragAimCurve;
static inline int drag_aim_curve_read(DragAimCurve *curve,const unsigned char *exe,size_t length) {
    if(!curve)return 0;
    *curve=(DragAimCurve){0};
    const unsigned char *header=exe?pe_at(exe,length,0x7e9d94u,20):NULL;
    if(!header || pe_u32(header)!=10 || pe_f32(header+4)!=0 || pe_f32(header+8)!=160 ||
       pe_f32(header+12)!=9.f/160.f)return 0;
    uint32_t va=pe_u32(header+16);
    const unsigned char *p=pe_at(exe,length,va,40);
    if(!p || va>UINT32_MAX-39 || pe_at(exe,length,va+39,1)!=p+39)return 0;
    DragAimCurve candidate={0};
    for(int k=0;k<10;k++) {
        float v=pe_f32(p+4*k);
        if(!isfinite(v) || v<22.8972f || v>55.9f || (k && v<candidate.distance[k-1]))return 0;
        candidate.distance[k]=v;
    }
    candidate.loaded=1;*curve=candidate;return 1;
}
static inline float drag_aim_distance(const DragAimCurve *curve,int performance,float speed,float prior) {
    float multiplier=performance>=0 && performance<4 ? 1.3f-.2f*performance/3 : 1.1f;
    /* [inferred] With no readable driver image, preserve the current host
     * lookahead but enforce the observed lower bound for this class. */
    if(!curve || !curve->loaded || !isfinite(speed))return fmaxf(prior,22.8972f*multiplier);
    float t=fmaxf(0,fminf(9,speed*(9.f/160.f)));
    int i=(int)t;
    float base=curve->distance[i];
    if(i<9)base+=(t-i)*(curve->distance[i+1]-base);
    return multiplier*base;
}


typedef struct {
    unsigned char from,to,reverse;
    float low,high;
} DragLaneLimit;
typedef struct {
    DragLaneLimit row[DRAG_LANE_LIMITS_MAX];
    int count,event;
} DragLaneLimits;

/* Reads class-1 player restrictions from the supplied image. */
static inline int drag_lane_limits_read(DragLaneLimits *out,const unsigned char *exe,size_t length,int event_id) {
    if(!out)return 0;
    *out=(DragLaneLimits){0};
    uint32_t va;int count;
    switch(event_id) {
    case 4211:va=0x7e9728u;count=16;break;
    case 4212:va=0x7e98a8u;count=18;break;
    case 4213:va=0x7e9a58u;count=12;break;
    default:return 0;
    }
    if(!exe)return 0;
    DragLaneLimits result={0};
    for(int i=0;i<count;i++) {
        uint32_t address=va+(uint32_t)i*24u;
        const unsigned char *p=pe_at(exe,length,address,24);
        if(!p || pe_at(exe,length,address+23,1)!=p+23)return 0;
        uint32_t from=pe_u32(p),to=pe_u32(p+4),reverse=pe_u32(p+20);
        float low=pe_f32(p+8),high=pe_f32(p+12);
        if(from<2 || from>5 || to<2 || to>5 ||
           !(from+1==to || to+1==from) || !isfinite(low) || !isfinite(high) ||
           low<0 || high<low || p[16]>1 || reverse>1)return 0;
        result.row[i]=(DragLaneLimit){(unsigned char)from,(unsigned char)to,(unsigned char)reverse,low,high};
    }
    result.count=count;result.event=event_id;*out=result;return 1;
}

static inline int drag_lane_blocked(const DragLaneLimits *limits,int reverse,float station,int from,int to) {
    if(!limits || limits->count<0 || limits->count>DRAG_LANE_LIMITS_MAX || !isfinite(station))return 0;
    for(int i=0;i<limits->count;i++) {
        const DragLaneLimit *r=&limits->row[i];
        if(r->from==from && r->to==to && r->reverse==!!reverse && station>=r->low && station<=r->high)return 1;
    }
    return 0;
}
#endif
