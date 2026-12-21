#include "fe_dyno_scalar.h"
#include <math.h>
#include <string.h>
static float bound(float x,float low,float high) { return x<low?low:x>high?high:x; }
int fe_dyno_scalar_configure(FeDynoScalar *s,float base,float low,float high) {
    if (!s) return 0;
    memset(s,0,sizeof *s);
    if (!isfinite(base) || !isfinite(low) || !isfinite(high) || !(high>low)) return 0;
    float width=high-low;
    if (!isfinite(width)) return 0;
    s->low=100.f+100.f*(low-base)/width;
    s->high=100.f+100.f*(high-base)/width;
    if (!isfinite(s->low) || !isfinite(s->high) || !(s->high>s->low)) return 0;
    s->base=base; s->width=width; s->valid=1;return 1;
}
float fe_dyno_scalar_position(const FeDynoScalar *s,uint8_t value) {
    return s && s->valid ? bound(value,s->low,s->high) : value;
}
int fe_dyno_scalar_step(const FeDynoScalar *s,float *position,uint8_t *value,int direction) {
    if (!s || !s->valid || !position || !value || !direction || !isfinite(*position)) return 0;
    float old=*position;
    *position=bound(old+(direction<0?-1.f:1.f)*(100.f*0.03333333507180214f),s->low,s->high);
    if (*position==old) return 0;
    *value=(uint8_t)floorf(bound(*position,0,200)+.5f);
    *position=fe_dyno_scalar_position(s,*value);
    return 1;
}
int fe_dyno_scalar_display_configure(FeDynoScalar *s,float car_low,float car_high,
                                     float display_low,float display_high,int defaults) {
    if (!s || !s->valid) return 0;
    s->display_valid=0;
    if (!isfinite(car_low) || !isfinite(car_high) || !(car_high>car_low) ||
        (!defaults && (!isfinite(display_low) || !isfinite(display_high) || !(display_high>display_low)))) return 0;
    s->car_low=car_low; s->car_high=car_high;
    s->display_low=display_low; s->display_high=display_high;
    s->display_default=defaults!=0; s->display_valid=1; return 1;
}
int fe_dyno_scalar_display(const FeDynoScalar *s,int id,int imperial,uint8_t value,float *out) {
    if (!s || !s->valid || !s->display_valid || !out) return 0;
    float p=fe_dyno_scalar_position(s,value>200 ? 200 : value);
    float physical=bound(s->base+(p-100.f)*.01f*s->width,s->car_low,s->car_high);
    float lo=s->display_low, hi=s->display_high;
    if (s->display_default) {
        float factor=(id==3 || id==7) ? (imperial ? 39.37f : 100.f) : 1.f;
        lo=s->car_low*factor; hi=s->car_high*factor;
    }
    *out=lo+(physical-s->car_low)/(s->car_high-s->car_low)*(hi-lo);
    return isfinite(*out);
}
int fe_dyno_scalar_slider_bounds(const FeDynoScalar *s,float *input_low,float *input_high,
                                 float *display_low,float *display_high) {
    if (!s || !s->valid || !s->display_valid || !input_low || !input_high ||
        !display_low || !display_high) return 0;
    float low=100.f+100.f*(s->car_low-s->base)/s->width;
    float high=100.f+100.f*(s->car_high-s->base)/s->width;
    if (!isfinite(low) || !isfinite(high) || !(high>low)) return 0;
    *input_low=s->low; *input_high=s->high; *display_low=low; *display_high=high;
    return 1;
}
int fe_dyno_scalar_fill(const FeDynoScalar *s,uint8_t value,float *left,float *right,float *offset) {
    if (!s || !s->valid || !s->display_valid || !left || !right || !offset) return 0;
    float lo=100.f+100.f*(s->car_low-s->base)/s->width;
    float hi=100.f+100.f*(s->car_high-s->base)/s->width;
    float width=hi-lo, p=fe_dyno_scalar_position(s,value>200 ? 200 : value);
    if (!isfinite(width) || !(width>0)) return 0;
    *left=(p-s->low)/width; *right=(s->high-p)/width; *offset=(s->low-lo)/width;
    return isfinite(*left) && isfinite(*right) && isfinite(*offset);
}
