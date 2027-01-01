#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wind_control.h"

static void helper_checks(void) {
    WindRamp r={0};
    assert(wind_ramp(&r,100,100)==20 && r.target==100);
    assert(wind_ramp(&r,100,100)==40);
    assert(wind_ramp(&r,0,80)==30 && r.target==0);
    assert(wind_ramp(&r,0,80)==20);
    assert(wind_ramp(&r,50,0)==50 && r.step==0);
    assert(wind_sine(0,100)==0 && wind_sine(.25f,100)==100);
    assert(wind_sine(.5f,100)==0 && wind_sine(.75f,100)==-100);
    assert(wind_triangle(0,100)==0 && wind_triangle(.25f,100)==50);
    assert(wind_triangle(.5f,100)==100 && wind_triangle(1,100)==0);
    assert(mix_scale(0,32767)==0 && mix_scale(32767,32767)==32767);
    assert(mix_scale(16384,16384)==8192);
    WindVoice v=wind_voice(99,4096,-20,100,.5f);assert(v.gain==0 && v.pan==0);
    v=wind_voice(100,4096,70000,100,.5f);assert(v.gain==50 && v.pan==65535);
    assert(wind_next(0,1,3)==1 && wind_next(0,-1,3)==2);
    float phase=0;
    for (int i=0;i<5;i++) assert(wind_phase(&phase,400)>=0);
    assert(fabsf(phase-.25f)<.00001f);
    phase=1.f;assert(wind_phase(&phase,400)==0.f && fabsf(phase-.05f)<.00001f);
    WindClock clock={0};int rises=0;
    for (int i=0;i<10;i++) rises+=wind_pulse(&clock,100,0);
    assert(rises==2);
    WindClock sine={0};rises=0;
    for (int i=0;i<4;i++) rises+=wind_pulse(&sine,80,1);
    assert(rises==1);
}
static void camera_zone_checks(void) {
    assert(wind_camera_target(0)==32000 && wind_camera_target(2)==0);
    assert(wind_camera_target(4)==4000);
    assert(wind_camera_update(0,0)==16383);
    assert(wind_camera_update(16383,0)==32000);
    assert(wind_camera_update(32000,2)==15617);
    assert(wind_camera_update(15617,2)==0);
    WindMix map={0};WindZoneState state={.active=WIND_OPEN};
    map.zone[0][WIND_TUNNEL]=(WindZone){8000,6,8,0,0};
    map.zone[1][WIND_TUNNEL]=(WindZone){4000,6,8,0,0};
    WindZoneLevel entering=wind_zone_tick(&map,&state,WIND_TUNNEL,.02f);
    assert(entering.dry>0 && entering.dry<8000 && entering.weather>0 && entering.weather<4000);
    WindZoneLevel leaving=wind_zone_tick(&map,&state,WIND_OPEN,.02f);
    assert(leaving.dry>0 && leaving.dry<entering.dry && leaving.weather>0 && leaving.weather<entering.weather);
    for (int i=0;i<7;i++) leaving=wind_zone_tick(&map,&state,WIND_OPEN,.02f);
    assert(leaving.dry==0 && leaving.weather==0 && !(state.seen&(1u<<WIND_TUNNEL)));
}
static void assert_voices_equal(const WindVoice a[10],const WindVoice b[10]) {
    for (int i=0;i<10;i++) assert(a[i].gain==b[i].gain && a[i].pitch==b[i].pitch && a[i].pan==b[i].pan);
}
static void integration(const char *root) {
    char path[1024];SfxBank dry={0};WindBank drive;WindWeather weather;WindMix map;
    int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/WIND_00_MB.abk",root);
    assert(n>0 && (size_t)n<sizeof path && sfx_bank_open_file(&dry,path));
    n=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT.mxb",root);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *fp=fopen(path,"rb");assert(fp && !fseek(fp,0,SEEK_END));long len=ftell(fp);
    assert(len>0 && !fseek(fp,0,SEEK_SET));unsigned char *bytes=malloc((size_t)len);
    assert(bytes && fread(bytes,1,(size_t)len,fp)==(size_t)len);fclose(fp);
    assert(wind_bank_parse(&dry,&drive) && wind_weather_parse(&dry,&weather));
    assert(wind_mix_parse(bytes,(size_t)len,&map));free(bytes);
    assert(drive.gate==166 && weather.gate==65);
    const int view[2]={0,2};const float speed[3]={0,20,40};
    for (int c=0;c<2;c++) for (int m=0;m<2;m++) for (int k=0;k<3;k++) {
        WindControl a={0},b={0};WindVoice va[10],vb[10];
        for (int tick=0;tick<150;tick++) {
            wind_tick(&a,&drive,&weather,&map,speed[k],view[c],m,WIND_OPEN,va);
            wind_tick(&b,&drive,&weather,&map,speed[k],view[c],m,WIND_OPEN,vb);
            assert_voices_equal(va,vb);
            assert(a.random==b.random && a.camera==b.camera && a.started && b.started);
            assert(a.drive.pitch_index==b.drive.pitch_index && a.weather.pitch_index[0]==b.weather.pitch_index[0]);
            assert(a.weather.pitch_index[1]==b.weather.pitch_index[1]);
            assert(a.camera==wind_camera_target(view[c]));
            for(int i=0;i<10;i++) assert(va[i].gain>=0 && va[i].pan>=0 && va[i].pan<=65535);
        }
        WindControl zone={0};WindVoice vz[10];
        wind_tick(&zone,&drive,&weather,&map,speed[k],view[c],m,WIND_TUNNEL,vz);
        assert(zone.zone.active==WIND_TUNNEL && (zone.zone.seen&(1u<<WIND_TUNNEL)));
    }
    sfx_bank_close(&dry);
    /* Recorded control steps, measured from each module's own start. */
    WindControl state={0};
    WindVoice voices[10];
    for (int j=1;j<=59;j++) {
        wind_tick(&state,&drive,&weather,&map,0,0,0,WIND_OPEN,voices);
        if (j==1) {
            assert(voices[0].pitch==3438-11 && state.drive.layer[0].value==0);
            assert(fabsf(state.drive.pan_phase[0]-20.f/1100)<1.e-6f);
            assert(fabsf(state.drive.pan_phase[1]-.02f)<1.e-6f);
        }
        if (j==3) {
            assert(voices[0].pitch==3522-34 && lroundf(state.drive.layer[0].value)==1638);
            assert(state.drive.pan_jitter>=drive.pan.low && state.drive.pan_jitter<drive.pan.low+drive.pan.count);
        }
        if (j==11) assert(state.drive.pitch_index==12 && state.drive.volume[1].value>0 &&
                          state.drive.volume[0].value==0);
        if (j==13) assert(state.drive.volume[0].value>0);
    }
    assert(state.weather.pitch_index[0]==12 && state.weather.pitch_index[1]==8);
    assert(voices[6].pitch==3707 && voices[7].pitch==3696);
    assert(voices[6].pan==20000 && voices[9].pan==voices[6].pan);
    assert(voices[8].pan==voices[7].pan && voices[7].pan!=voices[6].pan);
    wind_tick(&state,NULL,&weather,&map,22,0,0,WIND_OPEN,voices);
    for (int i=0;i<6;i++) assert(voices[i].gain==0 && voices[i].pitch==0);
    wind_tick(&state,&drive,NULL,&map,22,0,0,WIND_OPEN,voices);
    for (int i=6;i<10;i++) assert(voices[i].gain==0 && voices[i].pitch==0);
}
int main(void) {
    helper_checks();camera_zone_checks();const char *root=getenv("OPENUG2_DATA");
    if(root && *root) integration(root);
    puts("wind control tests passed");return 0;
}
