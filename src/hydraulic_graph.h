/* Valve opening, direction-dependent travel and the independent release
 * tail. A motion instance stays alive after its wheel stops moving. */
#ifndef OPENUG2_HYDRAULIC_GRAPH_H
#define OPENUG2_HYDRAULIC_GRAPH_H
#include "hydraulic_voice.h"

typedef struct {
    int direction,variation,bend,released,target;
    float ramp,slope,phase[3];
    SfxEnvelope envelope[5];
} HydraulicGraph;

enum { HYD_START, HYD_TRAVEL, HYD_STOP, HYD_PLAYERS };
typedef struct { int row,pitch,level,gate; } HydRequest;

static inline int hyd_ramp(HydraulicGraph *g,const HydraulicVoice *v) {
    int target=g->released ? 0:v->ramp_target;
    if (g->target!=target) {
        g->target=target;
        g->slope=(float)(((double)target-g->ramp)*SFX_GRAPH_MS/(v->ramp_ms*4096.));
    }
    if (g->ramp!=target) {
        float step=g->ramp+v->ramp_step*g->slope;
        if ((g->slope>0 && step>=target) || (g->slope<0 && step<=target)) step=(float)target;
        g->ramp=step;
    }
    return (int)lrintf(g->ramp);
}

/* Retain a single rounding after all factors, including the third
 * envelope factor on the extending loop. */
static inline int hyd_gain(HydGain gain,int level,int factor) {
    return (int)lrintf((float)((double)gain.trim*level*factor*gain.scale));
}
static inline int hyd_pitch(HydPitch p,int bend) {
    return p.base+bend<p.cap ? p.base+bend : p.cap;
}

static inline int hydraulic_graph_begin(HydraulicGraph *g,const HydraulicBank *b,
                                        int direction,int draw,int variation) {
    if (!g || !b || (direction!=1 && direction!=2) || draw<0 || draw>30 ||
        (variation!=1 && variation!=2) || !b->gate) return 0;
    *g=(HydraulicGraph){.direction=direction,.variation=variation,
        .bend=(int)lrintf(trs_curve(&b->pitch,(float)draw))};
    return 1;
}

/* Once released, a reversal starts a separate graph. Only the travel
 * loop follows the ramp. The opening and closing sounds use host gain. */
static inline void hydraulic_graph_tick(HydraulicGraph *g,const HydraulicBank *b,
                                         const HydraulicVoice *v,int host,int release,
                                         HydRequest out[HYD_PLAYERS]) {
    const int retract=g->direction==2;
    if (release) g->released=1;
    int ramp=hyd_ramp(g,v);
    int level=(int)lrintf((float)((double)ramp*host*v->ramp_scale));
    int first=sfx_oscillator(&g->phase[0],v->period[0],v->amplitude[0]);
    int mod=sfx_oscillator(&g->phase[1],v->period[1],v->amplitude[1]);
    int last=sfx_oscillator(&g->phase[2],v->period[2]+mod,v->amplitude[2]);
    int e[5];
    for (int i=0;i<5;i++)
        e[i]=(int)lrintf(sfx_curve_tick(&g->envelope[i],&b->envelope[i]));
    int bend=retract ? e[g->variation==1?2:3] : first+last+e[g->variation==1?0:4];
    out[HYD_START]=(HydRequest){2,hyd_pitch(v->start_pitch,g->bend),hyd_gain(v->start,host,1),1};
    out[HYD_TRAVEL]=(HydRequest){retract?3:0,v->loop_pitch[retract]+g->bend+bend,
        hyd_gain(v->loop[retract],level,retract?1:e[1]),level>=b->gate};
    out[HYD_STOP]=(HydRequest){1,hyd_pitch(v->stop_pitch,g->bend),
        hyd_gain(v->stop[retract],host,1),g->released};
}

static inline HydRequest hydraulic_bounce_note(const HydraulicBank *b,const HydraulicVoice *v,
                                                int host,int draw) {
    if (draw<0 || draw>30 || !b->gate) return (HydRequest){0};
    int bend=(int)lrintf(trs_curve(&b->pitch,(float)draw));
    return (HydRequest){6,hyd_pitch(v->bounce_pitch,bend),hyd_gain(v->bounce,host,1),1};
}
#endif
