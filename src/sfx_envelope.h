/* Checked metadata for one sound envelope record. */
#ifndef OPENUG2_SFX_ENVELOPE_H
#define OPENUG2_SFX_ENVELOPE_H
#include "opponent_sound.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define SFX_SEGMENTS_MAX 32
typedef struct { float ms,target; } SfxSegment;
typedef struct { int count; float initial; SfxSegment segment[SFX_SEGMENTS_MAX]; } SfxCurve;
static inline float sfx_curve_float(const unsigned char *p) {
    uint32_t bits=ops_u32(p);float x;memcpy(&x,&bits,4);return x;
}
/* The signed release index can be absent, even on a multi-stage curve.
 * The trailing input word must fit inside the record and start at 1. */
static inline int sfx_curve_parse(const unsigned char *p,size_t bytes,SfxCurve *out,int *release) {
    if (!p || !out || !release || bytes<0x1c) return 0;
    unsigned count=p[0x10],rel=p[0]|(unsigned)p[1]<<8;
    int stage=(int16_t)(p[0x12]|(unsigned)p[0x13]<<8);
    if (!count || count>SFX_SEGMENTS_MAX || stage < -1 || stage>=(int)count ||
        rel!=0x18+8*count || (size_t)rel>bytes || bytes-rel<4 || ops_u32(p+rel)!=1) return 0;
    SfxCurve result={0};result.count=(int)count;result.initial=sfx_curve_float(p+0x14);
    if (!isfinite(result.initial) || result.initial<0 || result.initial>65535) return 0;
    for (unsigned i=0;i<count;i++) {
        float ms=sfx_curve_float(p+0x18+8*i),target=sfx_curve_float(p+0x1c+8*i);
        if (!isfinite(ms) || ms<=0 || !isfinite(target) || target<0 || target>65535) return 0;
        result.segment[i]=(SfxSegment){ms,target};
    }
    *out=result;*release=stage;return 1;
}

enum { SFX_GRAPH_MS=20 };
typedef struct {
    int started,stage;
    float remaining,slope,value;
} SfxEnvelope;

/* Sine phase is read before stepping. The bank quantizes one turn into
 * 1,024 bins. Compute the signed sample without storing a waveform. */
static inline int sfx_oscillator(float *phase,int ms,int width) {
    if (ms<=0) return 0;
    float x=*phase;
    if (x>=1) x-=floorf(x);
    *phase=x+(float)SFX_GRAPH_MS/ms;
    int bin=(int)lrintf(x*1024)&1023;
    int q=bin&511;
    if (q>256) q=512-q;
    int wave=q==256 ? 65535 : (int)(65536.*sin(q*(6.2831853071795864769/1024)));
    if (bin>=512) wave=-wave;
    return (int)lrintf((float)((double)width*wave/65536.));
}

/* A release index switches to the corresponding stage at
 * the current value. Pass -1 on all other ticks. A single tick never
 * advances through two short stages. Excess time is discarded. */
static inline float sfx_curve_step(SfxEnvelope *s,const SfxCurve *c,int release) {
    if (!s || !c || c->count<1 || c->count>SFX_SEGMENTS_MAX || s->stage<0 ||
        release < -1 || release>=c->count) return 0;
    int enter=0;
    if (release>=0) {
        s->stage=release;
        s->started=enter=1;
    } else if (!s->started) {
        s->value=c->initial;
        s->stage=0;
        s->started=enter=1;
    } else if (s->stage<c->count) {
        s->remaining-=SFX_GRAPH_MS;
        if (s->remaining>0) s->value+=s->slope;
        else {
            s->value=c->segment[s->stage].target;
            s->stage++;
            enter=1;
        }
    }
    if (enter && s->stage<c->count) {
        SfxSegment point=c->segment[s->stage];
        s->remaining=point.ms;
        /* A sub-millisecond stage expires before its slope can be used. */
        s->slope=point.ms<1 ? 0 : (point.target-s->value)*SFX_GRAPH_MS/point.ms;
    }
    return s->stage<c->count ? s->value : 0;
}
static inline float sfx_curve_tick(SfxEnvelope *s,const SfxCurve *c) {
    return sfx_curve_step(s,c,-1);
}
#endif
