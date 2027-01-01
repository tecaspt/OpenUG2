#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "city_ambience_control.h"

static CityAmbienceMix synthetic_mix(void) {
    CityAmbienceMix m={0};m.engine_gain=.5f;m.output=-100;m.destination[0]=-300;m.destination[1]=-200;
    m.master=-600;m.speed=-400;
    m.fade=(WindZone){-10000,2,4,2,2};m.speech=(WindZone){-500,5,17,0,0};
    m.movie=(WindZone){-300,3,7,0,0};m.lift[0]=(WindZone){600,4,4,0,0};m.lift[1]=(WindZone){700,4,4,0,0};
    return m;
}
static CityAmbienceInput full_input(void) { return (CityAmbienceInput){1,1,1,0,0,0,0,0}; }
static void helper_checks(void) {
    assert(city_speed_input(0)==0 && city_speed_input(-10)==city_speed_input(10));
    assert(city_speed_input(30)==32767 && city_speed_input(100)==32767);
    assert(mix_master_input(1,1)==0 && mix_master_input(1,0)==32767 && mix_master_input(0,1)==32767);
    assert(mix_unit(NAN)==0 && mix_unit(INFINITY)==0 && mix_unit(-4)==0 && mix_unit(2)==1);
    CityAmbienceMix m=synthetic_mix();CityAmbienceControl s={0};CityAmbienceInput in=full_input();
    int db=city_mix_controls(&m,&s,in,1);assert(db<0 && db>-2000);
    in.speed_mps=-100;int fast=city_mix_controls(&m,&s,in,1);assert(fast<db);
    in.master=0;assert(city_mix_controls(&m,&s,in,0)<0);
}
static void envelope_checks(void) {
    WindZone z={-10000,4,4,2,2};CityEnvelope e={0};
    city_envelope(&e,&z,1,1,32767);assert(e.active && e.ticks==1);
    int latched=(int)(z.amount*e.level*(32767.f/32768.f));
    city_envelope(&e,&z,0,1,32767);
    float held=e.level;
    assert(!e.active && e.interrupted && held==(float)latched/z.amount);
    city_envelope(&e,&z,0,1,32767);assert(!e.interrupted&&e.level==held);
    city_envelope(&e,&z,0,1,32767);assert(e.level<held && e.level>=0);
    for(int i=0;i<4;i++) city_envelope(&e,&z,0,1,32767);
    assert(!e.active && !e.interrupted && e.level==0);
}
static void speech_checks(void) {
    CityAmbienceMix m=synthetic_mix();
    CityAmbienceControl s={0};
    CityAmbienceInput in=full_input();
    int rest=city_mix_controls(&m,&s,in,1);
    in.speaking=1;
    assert(city_mix_controls(&m,&s,in,5)==rest); /* speech slider down */
    in.speech=1;
    int low=city_mix_controls(&m,&s,in,1);
    assert(low==rest-499);
    in.speaking=0;
    assert(city_mix_controls(&m,&s,in,1)==low);
    int releasing=city_mix_controls(&m,&s,in,5);
    assert(releasing>low && releasing<rest);
    assert(city_mix_controls(&m,&s,in,12)==rest);
    in.movie=1;
    assert(city_mix_controls(&m,&s,in,3)==rest-299);
}
static void zone_checks(void) {
    CityAmbienceMix m=synthetic_mix();CityAmbienceControl s={0};CityAmbienceInput in=full_input();
    CityAmbienceLevel a=city_ambience_tick(&m,&s,0,1.f/60,in);assert(a.changed&&a.zone==0&&!a.pending&&a.slot>0);
    assert(a.volume==(a.slot>>8));assert(fabsf(a.gain-a.volume/(127.f*m.engine_gain))<.00001f);
    a=city_ambience_tick(&m,&s,0,1.f/60,in);assert(!a.changed&&a.zone==0&&!a.pending);
    in.master=0;a=city_ambience_tick(&m,&s,0,1.f/60,in);assert(a.gain==0);
    in.master=1;in.effects=0;a=city_ambience_tick(&m,&s,0,1.f/60,in);assert(a.gain==0);
    in=full_input();a=city_ambience_tick(&m,&s,1,1.f/60,in);assert(a.zone==0&&a.pending&&!a.changed);
    for(int i=0;i<8 && s.pending;i++)a=city_ambience_tick(&m,&s,1,1.f/60,in);
    assert(a.zone==1&&!a.pending&&a.changed&&a.slot==0);
    CityAmbienceControl moving={0};city_ambience_tick(&m,&moving,0,1.f/60,in);
    city_ambience_tick(&m,&moving,1,1.f/60,in);assert(moving.pending&&moving.zone==0);
    a=city_ambience_tick(&m,&moving,2,1.f/60,in);assert(a.zone==0&&a.pending);
    for(int i=0;i<8 && moving.pending;i++)a=city_ambience_tick(&m,&moving,2,1.f/60,in);
    assert(a.zone==2&&!a.pending&&a.changed&&a.slot==0);
    in.speed_mps=NAN;in.master=NAN;in.effects=NAN;in.engine=NAN;
    CityAmbienceControl bounded={0};a=city_ambience_tick(&m,&bounded,0,NAN,in);
    assert(a.changed && a.gain==0 && a.slot>=0 && a.slot<=32767);
}
static CityAmbienceMix installed(const char *root,const char *suffix) {
    char path[1024];int n=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb",root,suffix);
    assert(n>0&&(size_t)n<sizeof path);FILE *fp=fopen(path,"rb");assert(fp);
    assert(!fseek(fp,0,SEEK_END));long len=ftell(fp);assert(len>0&&!fseek(fp,0,SEEK_SET));
    unsigned char *data=malloc((size_t)len);assert(data&&fread(data,1,(size_t)len,fp)==(size_t)len);fclose(fp);
    CityAmbienceMix m;assert(city_ambience_mix_parse(data,(size_t)len,&m));free(data);return m;
}

static void measured_controls(const CityAmbienceMix *m) {
    CityAmbienceInput in=full_input();
    in.master=.849999964f;in.engine=.799999952f;in.effects=.899999976f;
    assert(mix_master_input(in.master,in.effects)==8387);
    CityAmbienceControl s={0};
    CityAmbienceLevel a=city_ambience_tick(m,&s,1,.02f,in);
    assert(a.slot==4846 && a.volume==18);
    in.speed_mps=35;
    city_ambience_tick(m,&s,1,.02f,in);
    a=city_ambience_tick(m,&s,1,.02f,in);
    assert(a.slot==2392 && a.volume==9);
    in.special_camera=1;
    city_ambience_tick(m,&s,1,.21f,in);
    a=city_ambience_tick(m,&s,1,.02f,in);
    assert(a.slot==4768 && a.volume==18);
    in.special_camera=0;
    in.master=.499999881f;in.engine=.399999857f;in.effects=.649999917f;
    assert(mix_master_input(in.master,in.effects)==25249);
    s=(CityAmbienceControl){0};
    a=city_ambience_tick(m,&s,1,.02f,in);
    assert(a.slot==1214 && a.volume==4);
    in=full_input();
    in.speed_mps=40;
    s=(CityAmbienceControl){0};
    city_ambience_tick(m,&s,1,.02f,in);
    a=city_ambience_tick(m,&s,5,.02f,in);
    assert(a.pending && a.zone==1 && a.volume==9);
    a=city_ambience_tick(m,&s,5,.0227777778f,in);
    assert(a.pending && a.slot==1504 && a.volume==5);
    a=city_ambience_tick(m,&s,5,.0305555556f,in);
    assert(a.pending && a.slot==246 && a.volume==0 && !a.changed);
    a=city_ambience_tick(m,&s,5,.025f,in);
    assert(!a.pending && a.changed && a.slot==0 && a.zone==5);
    for(int i=0;i<20;i++) a=city_ambience_tick(m,&s,5,.02f,in);
    assert(a.zone==5 && !a.changed && !a.pending && a.slot==2308);
}

static void profiles(const char *root) {
    CityAmbienceMix base=installed(root,""),drift=installed(root,"DFT"),url=installed(root,"URL"),drag=installed(root,"DRG");
    measured_controls(&drag);
    CityAmbienceMix *m[4]={&base,&drift,&url,&drag};
    for(int i=0;i<4;i++) {
        CityAmbienceControl s={0};CityAmbienceInput in=full_input();
        CityAmbienceLevel idle=city_ambience_tick(m[i],&s,0,1.f/60,in);
        int want_slot=i==3?6514:10325,want_volume=i==3?25:40;
        assert(idle.slot==want_slot&&idle.volume==want_volume);
        in.speed_mps=30;
        CityAmbienceLevel pending_speed=city_ambience_tick(m[i],&s,0,1.f/60,in);
        assert(pending_speed.slot==want_slot);
        CityAmbienceLevel fast=city_ambience_tick(m[i],&s,0,1.f/60,in);
        assert(fast.slot==(i==3?2308:3658)&&fast.volume==(i==3?9:14));
    }
}
int main(void) {
    helper_checks();envelope_checks();speech_checks();zone_checks();
    const char *root=getenv("OPENUG2_DATA");
    if(root&&*root)profiles(root);
    puts("city ambience control checks passed");return 0;
}
