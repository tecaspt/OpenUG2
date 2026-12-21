#include "tune_range.h"

int tune_curve_set(float primary[9], float secondary[9], int id, unsigned point,
                   float requested, float low, float high) {
    if (!primary || !secondary || (id != 23 && id != 24) || point >= 9 || low > high)
        return 0;
    float old = id == 23 ? primary[point] - secondary[point] : secondary[point];
    if (requested == old) return 1;
    float value = requested < low ? low : requested > high ? high : requested;
    for (unsigned i = 0; i < 9; i++) {
        float component = id == 23 ? primary[i] - secondary[i] : secondary[i];
        if (i == point) component = value;
        if (id == 23) primary[i] = component + secondary[i];
        else {
            primary[i] = primary[i] - secondary[i] + component;
            secondary[i] = component;
        }
    }
    return 1;
}
#include <math.h>
#include <string.h>

int tune_curve_propagate(float primary[9],float secondary[9],int id,unsigned point,
                         float requested,const float low[9],const float high[9],
                         const float weights[9]) {
    if(!primary || !secondary || primary==secondary || !low || !high || !weights ||
       (id!=23 && id!=24) || point>=9 || !isfinite(requested))return 0;
    float component[9],p[9],s[9];
    for(unsigned i=0;i<9;i++) {
        if(!isfinite(primary[i]) || !isfinite(secondary[i]) || !isfinite(low[i]) ||
           !isfinite(high[i]) || low[i]>high[i] || !isfinite(weights[i]))return 0;
        component[i]=id==23?primary[i]-secondary[i]:secondary[i];
        if(!isfinite(component[i]))return 0;
    }
    float delta=requested-component[point];
    if(!isfinite(delta))return 0;
    if(delta==0)return 1;
    component[point]=fmaxf(low[point],fminf(high[point],requested));
    float remaining=delta;
    int step=0,cursor=0;
    while(cursor<20 && fabsf(remaining)>1e-7f) {
        step=-step;
        if(step>=0){step++;if(step>=9)step=1;}
        int i=(int)point+step;
        if(i<0 || i>=9)continue;
        float proposal=cursor<9?delta*weights[cursor]:-remaining;
        if(!isfinite(proposal))return 0;
        if(cursor<9)proposal=remaining>0?fminf(proposal,remaining):fmaxf(proposal,remaining);
        float value=component[i]+proposal;
        if(!isfinite(value))return 0;
        value=fmaxf(low[i],fminf(high[i],value));
        remaining+=value-component[i];
        if(!isfinite(remaining))return 0;
        component[i]=value;
        cursor++;
    }
    for(unsigned i=0;i<9;i++) {
        if(id==23){p[i]=component[i]+secondary[i];s[i]=secondary[i];}
        else {p[i]=primary[i]-secondary[i]+component[i];s[i]=component[i];}
        if(!isfinite(p[i]) || !isfinite(s[i]))return 0;
    }
    memcpy(primary,p,sizeof p);memcpy(secondary,s,sizeof s);
    return 1;
}

int tune_curve_export(const float primary[9],const float secondary[9],int id,
                      const float baseline[9],const float low[9],const float high[9],uint8_t out[9]) {
    if(!primary || !secondary || !baseline || !low || !high || !out || (id!=23 && id!=24))return 0;
    uint8_t bytes[9];
    for(unsigned i=0;i<9;i++) {
        if(!isfinite(primary[i]) || !isfinite(secondary[i]) || !isfinite(baseline[i]) ||
           !isfinite(low[i]) || !isfinite(high[i]) || !(high[i]>low[i]))return 0;
        float component=id==23?primary[i]-secondary[i]:secondary[i];
        if(!isfinite(component))return 0;
        double value=component;
        value=fmax((double)low[i],fmin((double)high[i],value));
        double encoded=100.0*(value-baseline[i])/((double)high[i]-low[i])+100.5;
        if(!isfinite(encoded))return 0;
        bytes[i]=encoded<=0?0:encoded>=200?200:(uint8_t)encoded;
    }
    memcpy(out,bytes,sizeof bytes);
    return 1;
}

static float field(const unsigned char *r, unsigned off) {
    float x; memcpy(&x,r+0x110+off,4); return x;
}
static void expand(const CdTuneDesc *d, float *l, float *h) {
    float width=*h-*l;
    switch(d->rule) {
    case 0: case 1: *l+=d->a; *h+=d->b; break;
    case 2: case 3: *l+=width*d->a; *h+=width*d->b; break;
    case 4: *l=fminf(*l,d->a); *h=fmaxf(*h,d->b); break;
    }
}
int tune_range_apply(const CdTuneDesc *d,float l,float h,float b,float *lo,float *hi) {
    if(!d || !lo || !hi || d->id>24 || d->rule>4 || !isfinite(l) || !isfinite(h) ||
       !isfinite(b) || !isfinite(d->a) || !isfinite(d->b)) return 0;
    float w=h-l; int reverse=d->id==3 || d->id==7 || d->id==9;
    switch(d->rule) {
    case 0: if(reverse) l=fmaxf(l,b-d->b); else h=fminf(h,b+d->b); break;
    case 1: l=fmaxf(l,b+d->a); h=fminf(h,b+d->b); break;
    case 2: if(reverse) l=fmaxf(l,b-w*d->b); else h=fminf(h,b+w*d->b); break;
    case 3: l=fmaxf(l,b+w*d->a); h=fminf(h,b+w*d->b); break;
    case 4: l=d->a; h=d->b; break;
    }
    if(l==h) h+=0.01f;
    *lo=l; *hi=h; return 1;
}
static void include(float x,float *l,float *h) { *l=fminf(*l,x); *h=fmaxf(*h,x); }
int tune_range_car(const unsigned char *r,size_t size,const TuneBaseline *base,
                   const CdTuneDesc *d,unsigned pair,int mean,TuneRange *out) {
    if(!r || size<0x890 || !base || !d || !out || d->id>24 || d->rule>4) return 0;
    unsigned id=d->id; float l=100000.f,h=-100000.f,b;
    if(id>=10 && id<=15) return 0; /* transmission-dependent transform */
    if(id>=23) return 0; /* point constraint needs composed engine curve */
    b=base->scalar[id];
    if(id==0 || id==4) b=fmaxf(base->scalar[0],base->scalar[4]);
    else if(id==2 || id==6) b=fmaxf(base->scalar[2],base->scalar[6]);
    else if(id==21 || id==22) b=fmaxf(base->scalar[21],base->scalar[22]);
    else if(id==3 || id==7) b=fminf(base->scalar[3],base->scalar[7]);
    if(id==0 || id==4 || id==2 || id==6) {
        unsigned off=(id==0 || id==4)?0x174:0x180;
        include(field(r,off),&l,&h); include(field(r,off+0x20),&l,&h);
        include(field(r,off+0x450),&l,&h); include(field(r,off+0x470),&l,&h);
    } else if(id==1 || id==5 || id==19 || id==20) {
        if(pair>1) return 0;
        unsigned off=id==1?0x178:id==5?0x198:id==19?0xdc:0xfc;
        unsigned up=(id==1 || id==5)?0x450:0x470;
        float a[2],z[2];
        for(unsigned i=0;i<2;i++) { a[i]=field(r,off+4*i); z[i]=field(r,off+up+4*i); expand(d,&a[i],&z[i]); }
        l=mean?(a[0]+a[1])*0.5f:a[pair]; h=mean?(z[0]+z[1])*0.5f:z[pair];
        out->car_low=l; out->car_high=h;
        if(!tune_range_apply(d,l,h,b,&out->low,&out->high)) return 0;
        out->baseline=b; return 1;
    } else if(id==3 || id==7) {
        include(-field(r,0x604),&l,&h); include(-field(r,0x608),&l,&h); include(0,&l,&h);
    } else if(id==8) { include(field(r,0x270),&l,&h); include(field(r,0x5bc),&l,&h);
    } else if(id==9) { include(field(r,0x1b8),&l,&h); include(field(r,0x3d8),&l,&h);
    } else if(id==16) { l=1; h=11;
    } else if(id==17) { l=.1f; h=.9f;
    } else if(id==18) { l=0; h=1;
    } else if(id==21 || id==22) {
        for(unsigned i=0;i<2;i++) { float x=field(r,0x264+4*i); include(x,&l,&h); include(x+field(r,0x590+4*i)+field(r,0x5a0+4*i),&l,&h); }
    } else return 0;
    expand(d,&l,&h);
    out->car_low=l; out->car_high=h;
    if(!tune_range_apply(d,l,h,b,&out->low,&out->high)) return 0;
    out->baseline=b; return 1;
}

/* 0x5acc9a, 0x5ace80 and 0x5ac980. The finite positive RPM domain
 * avoids the executable's uncharacterized zero/nonfinite cases. */
int tune_curve_range(const unsigned char *r, size_t size, const TuneBaseline *base,
                     const CdTuneDesc *d, unsigned point, float min_rpm,
                     float max_rpm, TuneRange *out) {
    if (!r || size < 0x890 || !base || !d || !out || d->id < 23 ||
        d->id > 24 || d->rule > 4 || point >= 9 || !isfinite(min_rpm) ||
        !isfinite(max_rpm) || min_rpm <= 0 || max_rpm <= min_rpm ||
        max_rpm > 100000 || max_rpm - min_rpm > 100000) return 0;
    float l=100000.f, h=-100000.f, peak=0.f;
    const float *samples=base->curve[d->id-23];
    for (unsigned i=0;i<9;i++) {
        float a=field(r,(d->id==23?0x200:0x224)+4*i);
        float b=d->id==23 ? (float)((long double)a+field(r,0x420+4*i)+field(r,0x4e0+4*i))
                          : field(r,0x510+4*i);
        if (!isfinite(a) || !isfinite(b) || !isfinite(samples[i])) return 0;
        include(a,&l,&h); include(b,&l,&h);
    }
    expand(d,&l,&h);
    l=fmaxf(0,l); h=fmaxf(0,h);
    for (unsigned i=0;i<9;i++) h=fmaxf(h,samples[i]);
    float step=(float)(8.0L/((long double)max_rpm-min_rpm));
    if (!(step>0)) return 0;
    for (float rpm=min_rpm;rpm<=max_rpm;rpm+=50.f) {
        float pos=(float)(((long double)rpm-min_rpm)*step);
        unsigned i=pos>=8 ? 8 : (unsigned)pos;
        long double v=i==8 ? samples[8] :
            (1-(long double)(pos-i))*samples[i]+(long double)(pos-i)*samples[i+1];
        long double power=v*1000.f*rpm*(float)0.00010471203859196976;
        if (power>peak) peak=(float)power;
    }
    long double rpm=(long double)min_rpm+((long double)max_rpm-min_rpm)*point*0.125f;
    long double power=(long double)h*1000.f*rpm*(float)0.00010471203859196976;
    if (power>peak) h=(float)fmaxl(0,(long double)h+((long double)peak-power)/(rpm*(float)0.10471203923225403));
    out->car_low=fmaxf(0,l); out->car_high=fmaxf(0,h);
    out->baseline=samples[point];
    return tune_range_apply(d,out->car_low,out->car_high,out->baseline,&out->low,&out->high);
}

/* 0x59aee0–0x59af71, 0x5b4b1b–0x5b4b52, 0x5b2c00–0x5b2ebd. */
int tune_curve_point(unsigned id, unsigned char byte, float baseline,
                     float low, float high, float *primary, float *secondary) {
    if ((id != 23 && id != 24) || !primary || !secondary ||
        !isfinite(baseline) || !isfinite(low) || !isfinite(high) || low > high ||
        !isfinite(*primary) || !isfinite(*secondary)) return 0;
    float n = ((float)byte - 100.0f) * 0.01f;
    n = fmaxf(-1.0f, fminf(1.0f, n));
    float requested = baseline + n * (high - low);
    float current = id == 23 ? *primary - *secondary : *secondary;
    if (requested == current) return 1;
    float value = fmaxf(low, fminf(high, requested));
    if (id == 23) *primary = value + *secondary;
    else { *primary = *primary - *secondary + value; *secondary = value; }
    return 1;
}

/* 0x5b4a2a: each addition to the pre-edit target is stored as binary32. */
float tune_curve_sum(const float primary[9]) {
    float sum=0;
    for(unsigned i=0;i<9;i++) sum=(float)((long double)sum+primary[i]);
    return sum;
}

/* 0x5b4b6d and 0x59b3c0: the comparison and correction sum retain x87
 * precision; the factor and threshold are binary32 constants. */
void tune_curve_correct(float primary[9], float target_sum) {
    long double sum=0;
    for(unsigned i=0;i<9;i++) sum+=primary[i];
    long double delta=(long double)target_sum-sum;
    if(fabsl(delta)<=(long double)0.001f) return;
    delta*=(long double)(1.0f/9.0f);
    for(unsigned i=0;i<9;i++) primary[i]=(float)((long double)primary[i]+delta);
}
