/* The first game view samples the Rain map at the camera. Its
 * intensity drives both the weather effect and the car sound. */
#ifndef OPENUG2_RAIN_WEATHER_H
#define OPENUG2_RAIN_WEATHER_H
#include <float.h>
#include "rain_map.h"
#include "retail_sin16.h"

typedef struct {
    RainMap map;
    float current,target;
} RainWeather;

static inline void rain_weather_track(RainWeather *s,const unsigned char *data,long size) {
    if(!s) return;
    s->current=s->target=0;
    rain_map_load(&s->map,data,size);
}

/* One turn in 360 seconds. Moving 50 metres along X advances the
 * local clock by one second. Quantize after adding the two inputs. */
static inline float rain_weather_cycle(float seconds,float x) {
    if(!isfinite(seconds) || !isfinite(x)) return 1;
    double degrees=(double)seconds+(double)x/50;
    if(fabs(degrees)>FLT_MAX) return 1;
    double units=trunc((double)(float)degrees*65536./360.);
    int phase=(int)fmod(units,65536.);
    return fabsf(.5f+.5f*retail_sin16_units((unsigned)(phase+16384)));
}

static inline float rain_weather_target(const RainMap *map,float seconds,float x,float y,int split) {
    float amount,limit;
    if(!isfinite(seconds) || !rain_map_at(map,x,y,&amount,&limit)) return 0;
    if(rain_weather_cycle(seconds,x)>limit) return 0;
    return split ? amount*.125f : amount;
}

/* dt is the elapsed game time of this view update. A one-second
 * approach to the target snaps to zero at the end of a dry fade. */
static inline float rain_weather_step(RainWeather *s,float seconds,float x,float y,int split,float dt) {
    if(!s) return 0;
    if(!isfinite(dt) || dt<=.009f) return s->current;
    s->target=rain_weather_target(&s->map,seconds,x,y,split);
    double next=s->current+((double)s->target-s->current)*dt;
    s->current=next>=1 ? 1.f : next<=0 ? 0.f : (float)next;
    if(!s->target && s->current<=.01f) s->current=0;
    return s->current;
}
#endif
