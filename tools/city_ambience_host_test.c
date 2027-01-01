/* Synthetic city-host lifetime and fade checks. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "city_ambience_host.h"
static void u32(unsigned char *p,uint32_t v) { for(int i=0;i<4;i++) p[i]=(unsigned char)(v>>(8*i)); }
static uint32_t fbits(float f) { uint32_t v; memcpy(&v,&f,4); return v; }
static size_t chunk(unsigned char *out,uint32_t tag,const void *data,size_t n) {
    u32(out,tag); u32(out+4,(uint32_t)n); memcpy(out+8,data,n); return n+8;
}
static size_t tree(unsigned char *out,uint32_t hash,int first,int second) {
    unsigned char hdr[36]={0},type[4],offset[4]={0},rows[8],nodes[12]={1,1,2,2,0,0,0,0,0,1,0,0};
    unsigned char body[256];size_t n=0;
    u32(hdr,hash); u32(hdr+4,fbits(-10)); u32(hdr+8,fbits(-10));
    u32(hdr+12,fbits(10)); u32(hdr+16,fbits(10));
    u32(hdr+20,3); u32(hdr+24,2); u32(hdr+28,4); u32(hdr+32,1);
    u32(type,1); u32(rows,(uint32_t)first); u32(rows+4,(uint32_t)second);
    n+=chunk(body+n,0x3b602,hdr,sizeof hdr); n+=chunk(body+n,0x3b603,type,sizeof type);
    n+=chunk(body+n,0x3b604,offset,sizeof offset); n+=chunk(body+n,0x3b605,rows,sizeof rows);
    n+=chunk(body+n,0x3b607,nodes,sizeof nodes);
    return chunk(out,0x8003b601u,body,n);
}
static size_t fixture(unsigned char *out,int a,int b,int x,int y) {
    size_t n=tree(out,0x3b055833u,a,b); return n+tree(out+n,0xfa9f8daau,x,y);
}
static CityAmbienceMix mix(void) {
    CityAmbienceMix m={0}; m.engine_gain=1;
    m.fade=(WindZone){-10000,4,4,2,2}; m.speech=(WindZone){-500,4,4,2,2};
    m.menu_speech=m.movie=m.lift[0]=m.lift[1]=m.speech; return m;
}
static void equal(CityAmbienceLevel a,CityAmbienceLevel b) {
    assert(a.zone==b.zone && a.changed==b.changed && a.pending==b.pending && a.slot==b.slot && a.volume==b.volume);
    assert(fabsf(a.gain-b.gain)<1e-6f);
}
int main(void) {
    unsigned char a[1024],b[1024]; size_t an=fixture(a,2,3,111,222),bn=fixture(b,7,8,333,444);
    CityAmbienceHost h={0}; CityAmbienceMix m=mix(),other=mix(); CityAmbienceInput in={.master=1,.effects=1,.engine=1,.speech=1};
    float p[3]={-5,0,0}; city_ambience_track(&h,a,(long)an); assert(h.map.ready);
    CityAmbienceControl expected={0};
    CityAmbienceLevel first=city_ambience_frame(&h,&m,p,1.f/60,in);
    equal(first,city_ambience_tick(&m,&expected,2,1.f/60,in)); assert(first.zone==2 && first.changed);
    p[2]=NAN;
    equal(city_ambience_frame(&h,&m,p,1.f/60,in),city_ambience_tick(&m,&expected,2,1.f/60,in));
    p[0]=5;
    for(int i=0;i<12;i++) equal(city_ambience_frame(&h,&m,p,1.f/60,in),city_ambience_tick(&m,&expected,3,1.f/60,in));
    assert(h.control.zone==3);
    p[0]=-5;
    (void)city_ambience_frame(&h,&m,p,1.f/60,in);
    CityAmbienceControl fresh={0};
    equal(city_ambience_frame(&h,&other,p,1.f/60,in),city_ambience_tick(&other,&fresh,2,1.f/60,in));
    city_ambience_track(&h,b,(long)bn); assert(h.map.ready);
    fresh=(CityAmbienceControl){0};
    equal(city_ambience_frame(&h,&m,p,1.f/60,in),city_ambience_tick(&m,&fresh,7,1.f/60,in));
    CityAmbienceLevel empty=city_ambience_frame(&h,NULL,p,1.f/60,in);
    assert(empty.zone==-1 && empty.gain==0 && !h.control.started);
    (void)city_ambience_frame(&h,&m,p,1.f/60,in);
    p[0]=NAN; empty=city_ambience_frame(&h,&m,p,1.f/60,in);
    assert(empty.zone==-1 && empty.gain==0 && !h.control.started);
    p[0]=0; empty=city_ambience_frame(&h,&m,NULL,1.f/60,in);
    assert(empty.zone==-1 && empty.gain==0 && !h.control.started);
    city_ambience_track(&h,NULL,0); assert(!h.map.ready && !h.control.started);
    empty=city_ambience_frame(&h,&m,p,1.f/60,in); assert(empty.zone==-1 && empty.gain==0);
    city_ambience_track(&h,a,(long)an-1); assert(!h.map.ready);
    puts("city ambience host tests passed"); return 0;
}
