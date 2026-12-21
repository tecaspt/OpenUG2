#include "fe_dyno_nos.h"
#include <math.h>
#include <string.h>

static float bound(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static float as_byte(const FeDynoNos *n, int i, float physical) {
    return 100.0f + 100.0f * (physical - n->base[i]) / (n->high[i] - n->low[i]);
}
static uint8_t encode(float x) { return (uint8_t)floorf(bound(x, 0, 200) + 0.5f); }
int fe_dyno_nos_configure(FeDynoNos *n, float base0, float low0, float high0,
                          float base1, float low1, float high1) {
    if (!n) return 0;
    memset(n, 0, sizeof *n);
    if (!isfinite(base0) || !isfinite(low0) || !isfinite(high0) || !(high0 > low0) ||
        !isfinite(base1) || !isfinite(low1) || !isfinite(high1) || !(high1 > low1)) return 0;
    n->base[0]=base0; n->low[0]=low0; n->high[0]=high0;
    n->base[1]=base1; n->low[1]=low1; n->high[1]=high1;
    for (int i=0;i<2;i++)
        if (!isfinite(n->high[i]-n->low[i]) || !isfinite(as_byte(n,i,n->low[i])) ||
            !isfinite(as_byte(n,i,n->high[i]))) return 0;
    n->valid=1; return 1;
}
float fe_dyno_nos_position(const FeDynoNos *n, uint8_t depletion) {
    if (!n || !n->valid) return depletion;
    float lo=as_byte(n,0,n->low[0]), hi=as_byte(n,0,n->high[0]);
    return bound(depletion, lo, hi);
}
int fe_dyno_nos_step(const FeDynoNos *n, float *position, uint8_t *depletion,
                     uint8_t *torque, int direction) {
    if (!n || !n->valid || !position || !depletion || !torque || !direction || !isfinite(*position)) return 0;
    float lo=as_byte(n,0,n->low[0]), hi=as_byte(n,0,n->high[0]);
    float old=*position;
    *position=bound(old + (direction < 0 ? -10.0f : 10.0f), lo, hi);
    if (*position == old) return 0;
    *depletion=encode(*position);
    float other=200.0f-*position;
    other=bound(other, as_byte(n,1,n->low[1]), as_byte(n,1,n->high[1]));
    *torque=encode(other);
    return 1;
}
int fe_dyno_nos_graph(const FeDynoNos *n, uint8_t depletion, uint8_t torque, FeDynoNosGraph *out) {
    if (!n || !n->valid || !out) return 0;
    FeDynoNosGraph g = {0};
    const uint8_t bytes[2] = {depletion, torque};
    g.car_low[0] = fminf(1.f, n->low[0]); g.car_high[0] = fmaxf(11.f, n->high[0]);
    g.car_low[1] = fminf(.1f, n->low[1]); g.car_high[1] = fmaxf(.9f, n->high[1]);
    for (int i=0;i<2;i++) {
        float b = bytes[i] > 200 ? 200.f : bytes[i];
        g.value[i] = bound(n->base[i] + (b-100.f)*.01f*(n->high[i]-n->low[i]),
                           g.car_low[i], g.car_high[i]);
        if (!isfinite(g.value[i]) || !isfinite(g.car_high[i]) || !(g.car_high[i] > 0)) return 0;
    }
    g.x = -148.f + 315.f*g.value[0]/g.car_high[0];
    g.y = 122.f - 198.f*g.value[1]/g.car_high[1];
    g.x0 = -148.f + 315.f*n->low[0]/g.car_high[0];
    g.y0 = 122.f - 198.f*n->high[1]/g.car_high[1];
    g.x1 = -148.f + 315.f*n->high[0]/g.car_high[0];
    g.y1 = 122.f - 198.f*n->low[1]/g.car_high[1];
    if (!isfinite(g.x) || !isfinite(g.y) || !isfinite(g.x0) || !isfinite(g.y0) ||
        !isfinite(g.x1) || !isfinite(g.y1)) return 0;
    *out = g;
    return 1;
}

int fe_dyno_nos_view(const FeDynoNos *n,uint8_t depletion,uint8_t torque,FeDynoNosView *out) {
    if (!n || !n->valid || !out) return 0;
    float car_lo[2]={fminf(1.f,n->low[0]),fminf(.1f,n->low[1])};
    float car_hi[2]={fmaxf(11.f,n->high[0]),fmaxf(.9f,n->high[1])};
    float p[2]={depletion,torque}, value[2];
    for (int i=0;i<2;i++) {
        value[i]=bound(n->base[i]+(bound(p[i],0,200)-100.f)*.01f*(n->high[i]-n->low[i]),car_lo[i],car_hi[i]);
        if (!isfinite(value[i]) || !isfinite(car_hi[i]) || !(car_hi[i]>0)) return 0;
    }
    FeDynoNosView v;
    v.input_low=as_byte(n,0,n->low[0]); v.input_high=as_byte(n,0,n->high[0]);
    /* The NOS builder uses the editable minimum as its display minimum. */
    v.display_low=v.input_low; v.display_high=as_byte(n,0,car_hi[0]);
    v.x=-148.f+315.f*value[0]/car_hi[0]; v.y=122.f-198.f*value[1]/car_hi[1];
    v.x_low=-148.f+315.f*n->low[0]/car_hi[0]; v.x_high=-148.f+315.f*n->high[0]/car_hi[0];
    v.y_low=122.f-198.f*n->low[1]/car_hi[1]; v.y_high=122.f-198.f*n->high[1]/car_hi[1];
    if (!isfinite(v.input_low) || !isfinite(v.input_high) || !isfinite(v.display_low) ||
        !isfinite(v.display_high) || !(v.display_high>v.display_low) || !isfinite(v.x) ||
        !isfinite(v.y) || !isfinite(v.x_low) || !isfinite(v.x_high) ||
        !isfinite(v.y_low) || !isfinite(v.y_high)) return 0;
    *out=v; return 1;
}
