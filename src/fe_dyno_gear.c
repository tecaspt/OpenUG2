#include "fe_dyno_gear.h"
#include <math.h>
#include <string.h>
static float bound(float x,float low,float high) { return fmaxf(low,fminf(high,x)); }
int fe_dyno_gear_configure(FeDynoGear *g,int count,float numerator,
                           const float base[6],const float value[6],
                           const float delta_low[6],const float delta_high[6]) {
    if (!g) return 0;
    memset(g,0,sizeof *g);
    if (count<1 || count>6 || !isfinite(numerator) || numerator<=0 ||
        !base || !value || !delta_low || !delta_high) return 0;
    for (int i=0;i<6;i++) {
        if (!isfinite(base[i]) || !isfinite(value[i]) || !isfinite(delta_low[i]) ||
            !isfinite(delta_high[i]) || (i<count && (base[i]<=0 || value[i]<=0))) return 0;
    }
    memcpy(g->base,base,sizeof g->base); memcpy(g->value,value,sizeof g->value);
    memcpy(g->delta_low,delta_low,sizeof g->delta_low);
    memcpy(g->delta_high,delta_high,sizeof g->delta_high);
    g->count=count; g->numerator=numerator; g->valid=1; return 1;
}
/* 0x5b2ed0 returns any distance the neighboring constraints could not absorb. */
static float propagate(float value[6],const float lo[6],const float hi[6],int i,float x) {
    float old=value[i];
    if (x==old) return 0;
    float residual=x-bound(x,lo[i],hi[i]);
    int next=x>old ? i-1 : i+1;
    if (next>=0 && next<6) {
        float target=next<i ? fmaxf(value[next],x+.05f) : fminf(value[next],x-.05f);
        if (target!=value[next]) residual+=propagate(value,lo,hi,next,target);
    }
    value[i]=x-residual;
    return residual;
}
int fe_dyno_gear_step(FeDynoGear *g,float final_drive,int index,int direction,uint8_t bytes[6]) {
    if (!g || !g->valid || !bytes || !isfinite(final_drive) || final_drive<=0 ||
        index<0 || index>=g->count || !direction) return 0;
    float k=g->numerator/final_drive, lo[6],hi[6];
    if (!isfinite(k) || k<=0) return 0;
    for (int i=0;i<6;i++) {
        lo[i]=fmaxf(k/111.75682f,g->base[i]+g->delta_low[i]);
        hi[i]=fminf(k/1.1175681f,g->base[i]+g->delta_high[i]);
        if (i<g->count && (!(hi[i]>lo[i]) || lo[i]<=0)) return 0;
    }
    float width=hi[index]-lo[index];
    float displayed=g->base[index]+((float)bytes[index]-100.f)*.01f*width;
    displayed=bound(displayed,k/111.75682f,k/1.1175681f);
    if (!(displayed>0)) return 0;
    float speed=1.f/displayed, step=(1.f/lo[index]-1.f/hi[index])*0.03333333507180214f;
    float next=bound(speed+(direction<0?-step:step),1.f/hi[index],1.f/lo[index]);
    if (next==speed) return 0;
    float target=bound(1.f/next,lo[index],hi[index]);
    propagate(g->value,lo,hi,index,target);
    for (int i=g->count;i<6;i++) g->value[i]=0;
    for (int i=0;i<g->count;i++) {
        float x=100.f+100.f*(bound(g->value[i],lo[i],hi[i])-g->base[i])/(hi[i]-lo[i]);
        bytes[i]=(uint8_t)floorf(bound(x,0,200)+.5f);
    }
    return 1;
}
int fe_dyno_gear_slider(const FeDynoGear *g,int index,uint8_t value,float *speed,
                        float *input_low,float *input_high,float *display_low,float *display_high) {
    if (!g || !g->valid || index<0 || index>=g->count || !speed || !input_low ||
        !input_high || !display_low || !display_high || !isfinite(g->final_drive) ||
        g->final_drive<=0) return 0;
    const float minimum=1.1175681f, maximum=111.75682f;
    float k=g->numerator/g->final_drive;
    float full_low=k/maximum, full_high=k/minimum;
    float low=fmaxf(full_low,g->base[index]+g->delta_low[index]);
    float high=fminf(full_high,g->base[index]+g->delta_high[index]);
    if (!isfinite(k) || k<=0 || !isfinite(low) || !isfinite(high) || !(high>low) || low<=0) return 0;
    float ratio=bound(g->base[index]+((float)value-100.f)*.01f*(high-low),full_low,full_high);
    if (!(ratio>0)) return 0;
    float v=k/ratio, lo=k/high, hi=k/low;
    if (!isfinite(v) || !isfinite(lo) || !isfinite(hi)) return 0;
    *speed=v; *input_low=lo; *input_high=hi;
    *display_low=minimum; *display_high=maximum;
    return 1;
}
int fe_dyno_gear_display(const FeDynoGear *g,int index,uint8_t value,int imperial,float *out) {
    if (!g || !g->valid || !out || index<0 || index>=g->count ||
        !isfinite(g->final_drive) || g->final_drive<=0) return 0;
    float k=g->numerator/g->final_drive;
    float lo=fmaxf(k/111.75682f,g->base[index]+g->delta_low[index]);
    float hi=fminf(k/1.1175681f,g->base[index]+g->delta_high[index]);
    if (!isfinite(k) || k<=0 || !(hi>lo) || lo<=0) return 0;
    float ratio=g->base[index]+((float)(value>200 ? 200 : value)-100.f)*.01f*(hi-lo);
    ratio=bound(ratio,lo,hi);
    *out=k/ratio*(imperial ? 2.237f : 3.6f);
    return isfinite(*out);
}
