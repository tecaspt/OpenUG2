#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "rain_weather.h"

static void cycle(void) {
    assert(rain_weather_cycle(0,0)>.99999f);
    assert(rain_weather_cycle(180,0)<.00001f);
    assert(fabsf(rain_weather_cycle(90,0)-.5f)<.00001f);
    assert(rain_weather_cycle(0,-4500)==rain_weather_cycle(270,0));
    assert(rain_weather_cycle(100,4000)==rain_weather_cycle(180,0));
    assert(rain_weather_cycle(1620,0)==rain_weather_cycle(180,0));
    assert(rain_weather_cycle(1e30f,0)>=0 && rain_weather_cycle(1e30f,0)<=1.00001f);
    assert(rain_weather_cycle(0,NAN)==1);
    RainWeather s={.current=.6f};
    assert(rain_weather_step(&s,1,0,0,0,0)==.6f);
    assert(rain_weather_step(&s,1,0,0,0,.009f)==.6f);
    assert(rain_weather_step(&s,1,0,0,0,.5f)==.3f);
    assert(rain_weather_step(&s,1,0,0,0,1)==0);
    rain_weather_track(&s,NULL,0);
    assert(!s.map.ready && !s.current && !s.target);
}
static void installed(const char *root) {
    char path[1024]; int n=snprintf(path,sizeof path,"%s/TRACKS/L4RA.BUN",root);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *f=fopen(path,"rb"); assert(f && !fseek(f,0,SEEK_END));
    long len=ftell(f); assert(len>0 && !fseek(f,0,SEEK_SET));
    unsigned char *data=malloc((size_t)len);
    assert(data && fread(data,1,(size_t)len,f)==(size_t)len); fclose(f);
    RainWeather v={0}; rain_weather_track(&v,data,len); assert(v.map.ready);
    float x=-363.91f,y=92.59f;
    assert(!rain_weather_target(&v.map,500,x,y,0));
    assert(rain_weather_target(&v.map,511,x,y,0)==.7f);
    assert(rain_weather_target(&v.map,511,x,y,1)==.7f/8);
    assert(!rain_weather_target(&v.map,590,x,y,0));
    assert(!rain_weather_target(&v.map,NAN,x,y,0));
    assert(!rain_weather_target(&v.map,511,NAN,y,0));
    assert(fabsf(rain_weather_step(&v,511,x,y,0,1.f/60)-.7f/60)<1e-6f);
    for(int i=1;i<600;i++) rain_weather_step(&v,511+i/60.f,x,y,0,1.f/60);
    assert(fabsf(v.current-.7f)<.0001f);
    float held=v.current;
    assert(rain_weather_step(&v,590,x,y,0,0)==held);
    for(int i=0;i<240;i++) rain_weather_step(&v,590+i/60.f,x,y,0,1.f/60);
    assert(v.current>.01f && v.current<.02f);
    for(int i=0;i<20;i++) rain_weather_step(&v,594+i/60.f,x,y,0,1.f/60);
    assert(!v.current && !v.target);
    rain_weather_track(&v,NULL,0);
    free(data);
}
int main(void) {
    cycle();
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root) installed(root);
    puts("rain weather passed");
    return 0;
}
