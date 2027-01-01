#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wind_mix.h"

enum { CAP=0x5000, MAP0=0x100, MAP1=0x1000 };
static unsigned char f[CAP];
static void u32(size_t p,uint32_t v){f[p]=v;f[p+1]=v>>8;f[p+2]=v>>16;f[p+3]=v>>24;}

static uint32_t id(unsigned top,unsigned map,unsigned tag,unsigned count){return top<<28|map<<16|tag<<8|count;}

static size_t section(unsigned map,unsigned slot){return (map?MAP1:MAP0)+0x100+slot*0x100;}

static size_t output(size_t p,unsigned out,int db,const uint32_t *refs,unsigned nref) {
    u32(p,0xc0000000u|(nref<<16)|0x100u|out);u32(p+4,(uint32_t)(-db*100)<<16);u32(p+8,0);
    for(unsigned i=0;i<nref;i++)u32(p+12+4*i,refs[i]);
    return p+12+4*nref;
}

static void fixture(void) {
    memset(f,0,sizeof f);memcpy(f,"MIXS",4);
    u32(0x10,MAP0);u32(0x14,MAP1);
    for(unsigned m=0;m<2;m++) {
        size_t b=m?MAP1:MAP0;u32(b,m);for(int s=1;s<=6;s++)u32(b+4*s,(uint32_t)(0x100+s*0x100));
    }
    /* Section 1 contains the three modifiers consumed by dry wind. */
    size_t p=section(0,1);u32(p,7);
    for(int i=0;i<7;i++)u32(p+16+12*i,0x60000000u|(unsigned)i);
    u32(p+16+12*6,0x6900000e);u32(p+20+12*6,2040);u32(p+24+12*6,0);
    p=section(1,1);u32(p,9);
    for(int i=0;i<9;i++)u32(p+16+12*i,0x60010000u|(unsigned)i);
    u32(p+16+12*4,0x68010006);u32(p+20+12*4,(uint16_t)-720);u32(p+24+12*4,0);
    u32(p+16+12*8,0x69010003);u32(p+20+12*8,1020);u32(p+24+12*8,0x60010032);
    /* Distance groups: output refs 3 and 2, one normal-player variant each. */
    p=section(1,2);u32(p,2);
    u32(p+16,0x810100c0);u32(p+20,0x90011103);u32(p+24,0x00000000);
    for(int q=0;q<4;q++)u32(p+28+4*q,0x00640000|0x0000000a);
    size_t d2=p+44;u32(d2,0x810100b0);u32(d2+4,0x90011102);u32(d2+8,0);
    for(int q=0;q<4;q++)u32(d2+12+4*q,0x00c80000|0x00000014);
    /* One set of linked linear fades, synthetic amounts and rates. */
    p=section(1,6);u32(p,6);
    for(unsigned i=0;i<6;i++) {
        size_t row=p+16+28*i;
        u32(row,0xa2013000);u32(row+4,(uint16_t)(i<3?500:-400));
        u32(row+12,0x60010070+i%3);
        u32(row+16,i<3?0x9003:0x8004);u32(row+24,i<3?0x9005:0x8006);
    }
    p=section(1,3);u32(p,3);
    u32(p+16,0xd0000103);u32(p+24,0xd0060108);
    u32(p+32,0x09006006);u32(p+36,0x08016004);u32(p+40,0x09016008);
    for(int i=0;i<3;i++)u32(p+44+4*i,0xb2013000u+(unsigned)i);
    u32(p+56,0xd0000104);
    p=section(1,4);u32(p,3);
    const uint32_t eng[]={0x30010003},dry[]={0x90010003,0x90010002,0x30010003,0x30010008};
    const uint32_t weather[]={0x30010004,0x09006006,0xb2013003,0xb2013004,0xb2013005};
    p=output(p+16,0,-2,eng,1);p=output(p,10,-5,dry,4);output(p,13,-7,weather,5);
    p=section(1,5);
    u32(p,id(14,1,10,2));u32(p+4,0xe0000000u|(uint16_t)-300);u32(p+8,0xe1110000u|(uint16_t)-600);
    u32(p+12,id(14,1,13,1));u32(p+16,0xe0000000u|(uint16_t)-400);
}

static void valid(void) {
    fixture();WindMix w={0};assert(wind_mix_parse(f,sizeof f,&w));
    assert(w.dry_db==-5 && w.weather_db==-7 && w.engine_db==-2);
    assert(w.dry_voice_db[0]==-3 && w.dry_voice_db[1]==-6 && w.weather_voice_db==-4);
    assert(w.global_modifier==2040 && w.camera_modifier==-720 && w.speed_modifier==1020);
    assert(w.dry_distance[0].loaded && w.dry_distance[1].loaded);
    assert(w.dry_distance[0].from_player && w.dry_distance[1].from_player);
    assert(w.dry_distance[0].near_m[0]==10 && w.dry_distance[0].far_m[0]==100);
}

static void rejected(void) {
    fixture();WindMix out={0},before;assert(wind_mix_parse(f,sizeof f,&out));before=out;
    assert(!wind_mix_parse(NULL,sizeof f,&out) && !wind_mix_parse(f,sizeof f,NULL));
    assert(!wind_mix_parse(f,0x34,&out));
    for (size_t n=0;n<section(1,6)+16+6*28;n++)
        assert(!wind_mix_parse(f,n,&out));
    assert(!wind_mix_parse(f,section(1,6)+16+6*28-1,&out));
    fixture();u32(section(1,4)+48,0x90010003);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,4)+44,0x90010004);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,4)+72,0x30010008);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,2)+16,0x810100a0);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,5)+8,0xe0000000);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,4),0xffffffff);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,3)+32,0x09006005);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,3)+44,0xb2013001);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,6)+32,0xff01);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,6)+20,11000);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,1)+20+12*4,65536);assert(!wind_mix_parse(f,sizeof f,&out));
    fixture();u32(section(1,1)+24+12*8,0);assert(!wind_mix_parse(f,sizeof f,&out));
    assert(!memcmp(&out,&before,sizeof out));
}

static void reducers(void) {
    assert(mix_q15(1)==32767 && !mix_q15(-10000) && !mix_q15(-9000));
    assert(mix_db(32767)==-1 && mix_db(0)==-10000 && mix_db(16384)==-602);
    assert(mix_q15(-601)==16384 && mix_q15(-602)==16365);
    assert(mix_db(1)==-8429 && mix_db(50)==-5617 && mix_db(512)==-3612);
    int last=0;
    for (int q=1;q<=32767;q++) {
        int value=mix_q15(mix_db(q));
        /* A 32-unit bin and two 0.01 dB roundings, or the quiet cutoff. */
        assert(value>=last);
        assert(value ? abs(value-q)<=32+.00231*q : q<=50);
        last=value;
    }
    assert(mix_modifier(2040,0,32767)==-2);
    assert(mix_modifier(2040,32767,32767)==2038);
    assert(mix_modifier(-720,767,32767)==-696);
    assert(mix_modifier(-720,28767,32767)==-63);
    assert(mix_modifier(1020,32767,32767)==1018 && !mix_modifier(1020,32767,0));
    assert(wind_camera_update(32000,2)==15617 && wind_camera_update(15617,2)==0);
    assert(wind_camera_update(0,4)==4000 && wind_camera_update(4000,5)==20383);
    assert(wind_camera_target(1)==32000 && wind_camera_target(3)==0);
}

static WindMix installed(const char *root,const char *suffix) {
    char path[1024];
    int k=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb",root,suffix);
    assert(k>0 && (size_t)k<sizeof path);
    FILE *fp=fopen(path,"rb");assert(fp);
    assert(!fseek(fp,0,SEEK_END));long n=ftell(fp);assert(n>0 && !fseek(fp,0,SEEK_SET));
    unsigned char *data=malloc((size_t)n);assert(data && fread(data,1,(size_t)n,fp)==(size_t)n);fclose(fp);
    WindMix w={0};assert(wind_mix_parse(data,(size_t)n,&w));
    assert(w.dry_distance[0].loaded && w.dry_distance[1].loaded);
    assert(w.global_modifier==2040 && w.camera_modifier==-720 && w.speed_modifier==1020);
    assert(w.dry_voice_db[0]==-9.5f && w.dry_voice_db[1]==-9.5f && w.weather_voice_db==-12);
    free(data);
    return w;
}

static void profiles(const char *root) {
    WindMix road=installed(root,""),drag=installed(root,"DRG"),drift=installed(root,"DFT"),url=installed(root,"URL");
    assert(road.engine_db==-3 && road.dry_db==-33.5f && road.weather_db==-32);
    assert(drag.engine_db==0 && drag.dry_db==-28.5f && drag.weather_db==-32);
    assert(drift.engine_db==-4 && drift.dry_db==-36.5f && drift.weather_db==-35);
    assert(url.engine_db==-3 && url.dry_db==-33.5f && url.weather_db==-35);
    WindOutputs r=wind_outputs(&road,25,0,32000,0,0);
    assert(r.dry[0]==103 && r.dry[1]==103 && r.weather==205);
    assert(wind_outputs(&road,25,0,0,0,0).dry[0]==230);
    r=wind_outputs(&drag,0,1,32000,0,0);
    assert(r.dry[0]==1922 && r.dry[1]==1922 && r.weather==2154);
    assert(wind_outputs(&drag,65,1,0,0,0).dry[0]==wind_outputs(&drag,100,1,0,0,0).dry[0]);
    assert(wind_outputs(&drag,-25,1,0,0,0).dry[0]==wind_outputs(&drag,25,1,0,0,0).dry[0]);
    assert(wind_outputs(&drift,0,1,0,0,0).weather==1525);
    WindZoneState state={0};
    WindZoneLevel z=wind_zone_tick(&road,&state,WIND_OPEN,.04f);
    assert(!z.dry && !z.weather);
    z=wind_zone_tick(&road,&state,WIND_TUNNEL,.05f);
    assert(z.dry==688 && abs(z.weather+679)<=1);
    z=wind_zone_tick(&road,&state,WIND_TUNNEL,.05f);
    assert(z.dry==688 && z.weather==-838);
    z=wind_zone_tick(&road,&state,WIND_OPEN,.037778f);
    assert(abs(z.dry-238)<=2 && abs(z.weather+633)<=2);
    z=wind_zone_tick(&road,&state,WIND_OPEN,.1f);
    assert(!z.dry && !z.weather);
    z=wind_zone_tick(&road,&state,WIND_OVERPASS,.04f);
    assert(z.dry==599 && z.weather==-1019);
    z=wind_zone_tick(&road,&state,WIND_OPEN,1.f/60);
    assert(z.dry==479 && z.weather==-509);
    z=wind_zone_tick(&road,&state,WIND_GARAGE,.5f);
    assert(z.dry==-9999 && z.weather==-9999);
    r=wind_outputs(&road,15,0,0,z.dry,z.weather);
    assert(!r.dry[0] && !r.dry[1] && !r.weather);
    z=wind_zone_tick(&road,&state,WIND_OPEN,.5f);
    assert(!z.dry && !z.weather && !state.seen);
}
int main(void) {
    valid();rejected();reducers();
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) profiles(root);
    else puts("wind mix data: SKIP (OPENUG2_DATA unset)");
    puts("wind mix tests passed");
    return 0;
}
