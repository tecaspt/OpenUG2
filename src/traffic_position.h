/* Whole-metre controls for pass-by effects and traffic horns. */
#ifndef OPENUG2_TRAFFIC_POSITION_H
#define OPENUG2_TRAFFIC_POSITION_H
#include "mix_math.h"
#include "opponent_sound.h"

typedef struct { int metres; uint16_t pan; } TrafficPosition;
typedef struct { float ratio[4], sum; int count, next, previous; } TrafficDoppler;

/* Subdivide the remaining distance to a pole more finely near it.
 * Interpolate each inverse-sine interval analytically. The base turn and
 * the distance along the interval truncate separately. */
static inline int traffic_asin_turn(double dot) {
    double x=fabs(dot),step=1./32.;
    if (x>=1) return dot<0 ? -16384 : 16384;
    while (step>1./65536. && 16*step>=1-x) step*=.5;
    double lo=floor(x/step)*step;
    double scale=65536./6.283185307179586;
    double a=asin(lo)*scale,b=asin(lo+step)*scale;
    int turn=(int)a+(int)((b-a)*(x-lo)/step);
    return dot<0 ? -turn : turn;
}

/* The original measures position on the road plane. Its mixer consumes
 * a 16-bit turn. Stereo folding and byte rounding happen at playback. */
static inline TrafficPosition traffic_position(float dx,float dy,float fx,float fy) {
    double d=hypot(dx,dy),forward=hypot(fx,fy);
    if (!isfinite(d) || !isfinite(forward)) return (TrafficPosition){-1,0};
    TrafficPosition result={d>=32768 ? 32768 : (int)d,0};
    if (d==0 || forward==0) return result;
    double dot=((double)dx*fx+(double)dy*fy)/(d*forward);
    int angle=16384-traffic_asin_turn(dot);
    if ((double)fx*dy>(double)fy*dx) angle=65535-angle;
    result.pan=(uint16_t)angle;
    return result;
}

static inline int traffic_distance_curve(const OpsMix *m,int metres,int sector,int kind) {
    float lo=m->near_m[sector],hi=m->far_m[sector];
    if (!(hi>lo) || !isfinite(hi) || !(lo>=0)) return 0;
    int q=metres<=lo ? 0 : metres>=hi ? 32767 : (int)(32767.*(metres-lo)/(hi-lo));
    return mix_curve_sample(kind,q);
}

static inline int traffic_spatial_db(const OpsMix *m,TrafficPosition p) {
    if (!m || !m->loaded || p.metres<0) return -10000;
    int a=p.pan>>14, b=(a+1)&3, fraction=2*(p.pan&16383);
    if (p.metres>m->far_m[a] && p.metres>m->far_m[b]) return -10000;
    /* Both distances use the starting sector's curve. Quantize the two
     * weighted gains separately, then add before conversion to dB. */
    int qa=traffic_distance_curve(m,p.metres,a,m->curve[a]);
    int qb=traffic_distance_curve(m,p.metres,b,m->curve[a]);
    return mix_db(((qa*(32767-fraction))>>15)+((qb*fraction)>>15));
}

/* The four-sample history belongs to the position controller. Keep it
 * while the slot is silent and across changes of the assigned car. */
static inline float traffic_doppler_tick(TrafficDoppler *s,int metres,float dt) {
    if (dt>0 && isfinite(dt)) {
        float value=1;
        if (s->count && metres>=0 && s->previous>=0) {
            float denom=343.f+((float)metres-s->previous)/dt;
            if (isfinite(denom) && denom!=0) value=343.f/denom;
        }
        if (s->count<4) ++s->count;
        s->ratio[s->next]=value;
        /* Sum in physical slot order. Subtracting the old ratio from a
         * running total leaves a small pitch error after motion stops. */
        s->sum=0;
        for (int i=0;i<s->count;i++) s->sum+=s->ratio[i];
        s->next=(s->next+1)%4;
        s->previous=metres;
    }
    return s->count ? s->sum/s->count : 1;
}
#endif
