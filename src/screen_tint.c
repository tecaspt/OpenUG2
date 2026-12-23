#include "screen_tint.h"
#include "asset_chunks.h"
#include <limits.h>
#include <math.h>
#include <string.h>

static float f32(const unsigned char *p) { uint32_t u=asset_chunk_u32(p); float f; memcpy(&f,&u,4); return f; }
typedef struct { ScreenTintCurve *c; uint32_t hash; unsigned channels; int selected; } Reader;
static int visit(const unsigned char *d,uint32_t tag,long p,long e,void *arg) {
    Reader *r=arg; size_t n=(size_t)(e-p); ScreenTintCurve *c=r->c;
    if(tag==0x3b602) {
        r->selected=n==36 && asset_chunk_u32(d+p)==r->hash && asset_chunk_u32(d+p+32)==r->channels;
        if(r->selected) for(int i=0;i<4;i++) c->bounds[i]=f32(d+p+4+i*4);
    } else if(r->selected && tag==0x3b603 && n==4*r->channels) c->types=d+p;
    else if(r->selected && tag==0x3b604 && n==4*r->channels) c->offsets=d+p;
    else if(r->selected && tag==0x3b605) { c->palette=d+p; c->palette_size=n; }
    else if(r->selected && tag==0x3b608) { c->nodes=d+p; c->nodes_size=n; }
    return (tag & 0x80000000u)!=0;
}
int screen_curve_load(ScreenTintCurve *c,const void *bundle,size_t size,uint32_t hash,unsigned channels) {
    if(!c || !bundle || size>LONG_MAX || !channels || channels>16) return 0;
    memset(c,0,sizeof(*c)); c->channels=channels; Reader r={c,hash,channels,0};
    size_t stride=channels*4;
    if(!asset_chunks_walk(bundle,0,(long)size,visit,&r) || !c->types || !c->offsets || !c->palette || !c->nodes || c->palette_size<stride || c->palette_size%stride || c->nodes_size<8 || c->nodes_size%8) goto fail;
    for(unsigned i=0;i<channels;i++) if(asset_chunk_u32(c->types+4*i)>1 || asset_chunk_u32(c->offsets+4*i)>stride-4) goto fail;
    c->ready=1; return 1;
fail: memset(c,0,sizeof(*c)); return 0;
}
int screen_tint_load(ScreenTint *t,const void *bundle,size_t size) {
    if(!t) return 0;
    memset(t,0,sizeof(*t));
    if(!screen_curve_load(&t->sunrise,bundle,size,0x2d6c6d87,7) || !screen_curve_load(&t->night,bundle,size,0xefb65db8,7)) { memset(t,0,sizeof(*t)); return 0; }
    return 1;
}
static unsigned u16(const unsigned char *p) { return p[0] | (unsigned)p[1]<<8; }
static int sample(ScreenTintCurve *c,float x,float y,float distance) {
    size_t index=0, count=c->nodes_size/8;
    float x0=c->bounds[0],y0=c->bounds[1],x1=c->bounds[2],y1=c->bounds[3];
    if(x>=x0 && x<x1 && y>=y0 && y<y1) {
        size_t steps=0;
        while(u16(c->nodes+index*8)) {
            if(++steps>count) return 0;
            float mx=(x0+x1)*0.5f,my=(y0+y1)*0.5f;
            unsigned q=(x>=mx?2:0)+(y>=my?1:0);
            index=u16(c->nodes+index*8+q*2);
            if(index>=count) return 0;
            if(x<mx) x1=mx; else x0=mx;
            if(y<my) y1=my; else y0=my;
        }
        index=u16(c->nodes+index*8+2);
    }
    if(index>=c->palette_size/(c->channels*4)) return 0;
    float a=c->sampled ? fminf(hypotf(x-c->last_x,y-c->last_y)/distance,1.0f) : 1.0f;
    for(unsigned i=0;i<c->channels;i++) {
        const unsigned char *p=c->palette+index*c->channels*4+asset_chunk_u32(c->offsets+4*i);
        float v=asset_chunk_u32(c->types+4*i) ? (float)(int32_t)asset_chunk_u32(p) : f32(p);
        c->value[i]=c->sampled ? c->value[i]*(1.0f-a)+v*a : v;
        if(asset_chunk_u32(c->types+4*i)) c->value[i]=truncf(c->value[i]);
    }
    c->last_x=x; c->last_y=y; c->sampled=1; return 1;
}
int screen_curve_sample(ScreenTintCurve *c,float x,float y,float distance,float *out) {
    if(!c || !c->ready || !out || !isfinite(x) || !isfinite(y) || !isfinite(distance) || distance<=0) return 0;
    if(!sample(c,x,y,distance)) return 0;
    memcpy(out,c->value,c->channels*sizeof(float)); return 1;
}
int screen_tint_sample(ScreenTint *t,float x,float y,float f,float out[7]) {
    if(!t || !out || !t->sunrise.ready || !t->night.ready || !isfinite(x) || !isfinite(y) || !isfinite(f)) return 0;
    if(!sample(&t->sunrise,x,y,50.0f) || !sample(&t->night,x,y,50.0f)) return 0;
    /* 0x5d79ae-0x5d7a47: f = 0x60fa80() weighs Sunrise, 1-f weighs Night. */
    for(int i=0;i<7;i++) out[i]=t->sunrise.value[i]*f+t->night.value[i]*(1.0f-f);
    return 1;
}

void screen_fog_blend(const float normal[8],const float night[8],float factor,float rgb[3],float *start,float *floor_visibility) {
    float v[8];
    for(int i=0;i<8;i++) v[i]=normal[i]*factor+night[i]*(1.0f-factor);
    /* Retail packs curve channels 4, 3, 2 into R, G, B. */
    for(int i=0;i<3;i++) rgb[i]=floorf(floorf(fminf(fmaxf(v[4-i],0.0f),255.0f))*0.75f)/255.0f;
    *start=v[1]; *floor_visibility=fminf(fmaxf(1.0f-v[0],0.0f),0.6f);
}
