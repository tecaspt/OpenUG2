#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pass_mix.h"
static unsigned char data[0x3000];
static void put(size_t p,uint32_t v) { for(int i=0;i<4;i++) data[p+i]=(unsigned char)(v>>(8*i)); }
static size_t section(unsigned map,unsigned slot) { return (map==0?0x2400:map==1?0x400:0x1400)+0x100*slot; }
static void fixture(void) {
    memset(data,0,sizeof data);put(0x10,0x2400);put(0x14,0x400);put(0x1c,0x1400);put(0x2400,0);put(0x400,1);put(0x1400,3);
    for(int i=1;i<=6;i++) {put(0x2400+4*i,0x100*i);put(0x400+4*i,0x100*i);put(0x1400+4*i,0x100*i);}
    size_t p=section(0,1);put(p,4);put(p+16+36,0x68000003);put(p+20+36,(uint16_t)-10000);
    p=section(1,1);put(p,7);put(p+16+72,0x67010003);put(p+20+72,779);
    p=section(1,4);put(p,1);put(p+16,0xc0000100);put(p+20,300u<<16);
    p=section(3,3);put(p,1);put(p+16,0xd0030300);put(p+24,0xb2003000);put(p+28,0xb2003002);put(p+32,0x08006003);
    p=section(3,4);put(p,1);put(p+16,0xc0030301);put(p+20,1100u<<16);put(p+28,0x90030000);put(p+32,0x30030000);put(p+36,0x07016006);
    p=section(3,2);put(p,1);put(p+16,0x81030000);put(p+20,0x90030000);put(p+24,0x66440000);
    for(int i=0;i<4;i++) put(p+28+4*i,(70u<<16)|5);
    p=section(3,5);put(p,0xe0030101);put(p+4,0xe2020000);
}
static void synthetic(void) {
    fixture();PassMix m={0};assert(pass_mix_parse(data,sizeof data,&m));
    assert(m.engine_db==-3 && m.base_db==-11 && m.voice_db==0 && m.master==-10000 && m.speed==779);
    assert(mix_speed_input(0)==0 && mix_speed_input(NAN)==0 && mix_speed_input(INFINITY)==0);
    assert(mix_speed_input(-35)==mix_speed_input(35) && mix_speed_input(65)==32767);
    assert(traffic_volume_db(m.master,1,1)==-1 && traffic_volume_db(m.master,1,.499999881f)==-602);
    assert(pass_output_db(&m,traffic_volume_db(m.master,0,1),50)==-10000);
    assert(pass_output_db(NULL,-1,50)==-10000 && pass_level(NULL,(TrafficPosition){1,0},0)==0);
    assert(pass_level(&m,(TrafficPosition){1,0},-10000)==0);
    assert(pass_level(&m,(TrafficPosition){-1,0},200)==0);
    PassMix before=m;
    for(size_t n=0;n<section(0,1)+16+48;n++) {assert(!pass_mix_parse(data,n,&m));assert(!memcmp(&m,&before,sizeof m));}
    fixture();put(section(3,4)+28,0x90030001);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,5)+4,0xe1010000);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,4)+36,0x07016005);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(1,1)+16+72,0x67010004);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(1,1)+24+72,1);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,2)+20,0x90031000);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,3)+32,0x08006002);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(1,1)+20+72,(uint16_t)-25);assert(!pass_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,4)+32,0x90030000);assert(!pass_mix_parse(data,sizeof data,&m));
    assert(!memcmp(&m,&before,sizeof m));
}
static void observed(const PassMix *m,float speed,int metres,unsigned pan,int db,int spatial,int level) {
    TrafficPosition p={metres,(uint16_t)pan};
    int output=pass_output_db(m,traffic_volume_db(m->master,1,1),speed);
    assert(output==db && traffic_spatial_db(&m->distance,p)==spatial);
    assert(pass_level(m,p,output)==level);
}
static void installed(const char *root,const char *suffix,float base) {
    char path[1024];int k=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb",root,suffix);
    assert(k>0 && (size_t)k<sizeof path);FILE *f=fopen(path,"rb");assert(f && !fseek(f,0,SEEK_END));
    long n=ftell(f);assert(n>0 && !fseek(f,0,SEEK_SET));unsigned char *d=malloc((size_t)n);assert(d);
    assert(fread(d,1,(size_t)n,f)==(size_t)n);fclose(f);PassMix m;assert(pass_mix_parse(d,(size_t)n,&m));
    assert(m.base_db==base && m.voice_db==0 && m.speed==779 && !m.distance.from_player);
    const int kind[4]={6,4,6,4};const float near[4]={5,4,1,4},far[4]={70,40,25,40};
    for(int i=0;i<4;i++) assert(m.distance.curve[i]==kind[i] && m.distance.near_m[i]==near[i] && m.distance.far_m[i]==far[i]);
    if (!strcmp(suffix,"DRG")) {
        observed(&m,39.9918f,10,65226,-267,-113,16785);
        observed(&m,48.1191f,12,35936,-92,-1498,4166);
        observed(&m,49.766f,5,8882,-50,-41,23411);
        observed(&m,54.216f,4,41993,61,-143,23655);
        observed(&m,45.9071426f,35,31544,-143,-5490,0);
        observed(&m,52.8674393f,5,56713,25,-21,26027);
    } else if (!*suffix) observed(&m,40.3234f,30,30090,-863,-3625,147);
    free(d);
}
int main(void) {
    synthetic();const char *root=getenv("OPENUG2_DATA");
    if(root && *root) {installed(root,"",-11);installed(root,"URL",-11);installed(root,"DFT",-8);installed(root,"DRG",-5);}
    else puts("installed pass maps: SKIP (OPENUG2_DATA unset)");
    puts("pass mix tests passed");return 0;
}
