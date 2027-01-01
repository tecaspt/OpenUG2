/* Two fixed-pitch camera voices over the continuous stereo pair. */
#ifndef OPENUG2_RAIN_GRAPH_H
#define OPENUG2_RAIN_GRAPH_H
#include "rain_voice.h"
#include "mix_math.h"

typedef struct {
    SfxEnvelope envelope[2];
    float phase[2];
    int stopping,remaining;
} RainGraph;
typedef struct { int gate,pitch,level,pan; } RainRequest;

/* One bank update every 20 ms. The stop input releases the main
 * envelope. Its tail timer expires before the host drops its handle. */
static inline int rain_graph_tick(RainGraph *s,const RainVoice *v,int cabin,int level,
                                  int spread,int stop,RainRequest out[4]) {
    if(!out) return 0;
    for(int i=0;i<4;i++) out[i]=(RainRequest){0};
    if(!s || !v || level<0 || level>32767 || spread<0 || spread>32767) return 0;
    int release=stop && !s->stopping;
    if(release) { s->stopping=1; s->remaining=v->tail_ms; }
    if(s->stopping) {
        if(s->remaining<=0) return 0;
        s->remaining-=SFX_GRAPH_MS;
    }
    const RainBank *b=&v->bank;
    if(!cabin) s->envelope[0]=(SfxEnvelope){0};
    int inner=cabin ? (int)lrintf(sfx_curve_tick(&s->envelope[0],&b->envelope[0])) : 0;
    int main=(int)lrintf(sfx_curve_step(&s->envelope[1],&b->envelope[1],release?b->release[1]:-1));
    int gain=mix_scale(main,level);
    /* Round at the output, after both envelope levels are quantized. */
    int second=(int)lrint((double)level*main*inner*v->cabin/(32767.*32767.*32767.));
    int pitch=v->pitch+(int)lrintf((float)((double)level*v->scale*v->rise));
    int pan=v->pan+spread;
    if(pan>32767) pan=32767;
    for(int i=0;i<2;i++) {
        int mod=sfx_oscillator(&s->phase[i],v->period[i],v->width[i]);
        out[i]=(RainRequest){inner>0,b->pitch[i],second,b->pan[i]};
        out[i+2]=(RainRequest){1,pitch+(i?v->offset:0)-mod,gain,i?-pan:pan};
    }
    return 1;
}
#endif
