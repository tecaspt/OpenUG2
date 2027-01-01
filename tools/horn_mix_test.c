#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "horn_spatial.h"

static unsigned char data[0x3000];
static void put(size_t p,uint32_t v) { for (int i=0;i<4;i++) data[p+i]=(unsigned char)(v>>(8*i)); }
static size_t section(unsigned map,unsigned slot) { return (map==0?0x2400:map==1?0x400:0x1400)+0x100*slot; }

static void fixture(void) {
    memset(data,0,sizeof data); put(0x14,0x400);put(0x1c,0x1400);put(0x400,1);put(0x1400,3);
    for (int i=1;i<=6;i++) { put(0x400+4*i,0x100*i);put(0x1400+4*i,0x100*i); }
    put(0x10,0x2400); put(0x2404,0x100);
    size_t p=section(0,1); put(p,4); put(p+16+36,0x68000003);
    put(p+16+36+4,(uint16_t)-10000);
    p=section(1,4);put(p,1);put(p+16,0xc0000100);put(p+20,300u<<16);put(p+24,0);
    p=section(1,3);put(p,1);put(p+16,0xd0010108);put(p+20,0);put(p+24,0xb2033001);
    p=section(3,3);put(p,1);put(p+16,0xd0030300);put(p+20,0);
    put(p+24,0xb2003000);put(p+28,0xb2003002);put(p+32,0x08006003);
    p=section(3,4);put(p,1);put(p+16,0xc0020302);put(p+20,500u<<16);put(p+24,0);
    put(p+28,0x90030001);put(p+32,0x30030000);
    p=section(3,2);put(p,1);put(p+16,0x81030000);put(p+20,0x90030001);put(p+24,0x22220000);
    for (int j=0;j<4;j++)put(p+28+4*j,(50u<<16)|1);
    p=section(3,5);put(p,0xe0030201);put(p+4,0xe101ff06);
    p=section(3,6);put(p,2);p+=16+28;put(p,0xa2033000);put(p+4,(uint16_t)-120);
    put(p+8,0x40030003);put(p+12,0x40030021);put(p+16,0x8011);put(p+24,0x8011);
}

static void synthetic(void) {
    fixture();HornMix m={0};assert(horn_mix_parse(data,sizeof data,&m));
    assert(m.engine_db==-3 && m.base_db==-5 && m.voice_db==-2.5f && !m.distance.from_player);
    assert(m.wind.amount==-120 && m.wind.attack==17 && m.wind.release==17 && m.wind.attack_kind==8 && m.wind.release_kind==8);
    assert(m.master==-10000 && traffic_volume_db(m.master,1,1)==-1);
    assert(traffic_volume_db(m.master,1,.499999881f)==-602);
    assert(traffic_volume_db(m.master,0,1)==-10000 && traffic_volume_db(m.master,1,0)==-10000);
    assert(!horn_level(&m,(TrafficPosition){1,0},-10000,1));
    assert(!horn_level(&m,(TrafficPosition){1,0},-1,0));
    assert(horn_pitch(1)==4096 && horn_pitch(1.16f)==4325);
    assert(horn_pitch(50)==4915 && horn_pitch(-1)==3276 && horn_pitch(NAN)==4096);
    HornMix before=m;
    assert(!horn_mix_parse(NULL,sizeof data,&m) && !horn_mix_parse(data,sizeof data,NULL));
    for (size_t n=0;n<section(0,1)+16+48;n++) { assert(!horn_mix_parse(data,n,&m)); assert(!memcmp(&m,&before,sizeof m)); }
    fixture();put(section(3,4)+28,0x90030000);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,5)+4,0xe000ff06);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(1,3)+24,0xb2033000);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,6)+16+28+8,0);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,6)+16+28+12,0);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,2)+20,0x90031001);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,5)+4,0xe111ff06);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,6)+16+28+16,0x8000);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,6)+16+28+16,0x7011);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,6)+16+28+24,0xa011);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,6)+16+28+4,30);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,4)+32,0x30030001);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(0,1)+16+36,0x68000004);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,3)+32,0x08006002);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,3)+24,0xb2003002);assert(!horn_mix_parse(data,sizeof data,&m));
    fixture();put(section(3,2)+24,0x26220000);assert(!horn_mix_parse(data,sizeof data,&m));
    assert(!memcmp(&m,&before,sizeof m));
}

static void installed(const char *root,const char *suffix,float base,float engine) {
    char path[1024];int k=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb",root,suffix);
    assert(k>0 && (size_t)k<sizeof path);FILE *f=fopen(path,"rb");assert(f && !fseek(f,0,SEEK_END));
    long n=ftell(f);assert(n>0 && !fseek(f,0,SEEK_SET));unsigned char *d=malloc((size_t)n);assert(d);
    assert(fread(d,1,(size_t)n,f)==(size_t)n);fclose(f);HornMix m;assert(horn_mix_parse(d,(size_t)n,&m));
    assert(m.voice_db==-2.5f && m.distance.loaded && !m.distance.from_player);
    assert(m.wind.amount==-120 && m.wind.attack==17 && m.wind.release==17 && m.wind.attack_kind==8 && m.wind.release_kind==8);
    assert(m.base_db==base && m.engine_db==engine && m.master==-10000);
    if (!*suffix) {
        TrafficPosition near={14,64005}, behind={30,34978};
        assert(horn_level(&m,near,-1,1)==4434);
        assert(horn_level(&m,near,-1,.5f)==2217);
        assert(horn_level(&m,behind,-1,1)==292);
        assert(horn_level(&m,(TrafficPosition){4,9853},-602,1)==2367);
    }
    if (!strcmp(suffix,"DRG")) assert(horn_level(&m,(TrafficPosition){16,29989},-1,1)==1913);
    for (int i=0;i<4;i++) {
        assert(m.distance.near_m[i]==(i==2?2:1));
        assert(m.distance.far_m[i]==(i==2?30:80));
        assert(m.distance.curve[i]==(i==2?4:2));
    }
    free(d);
}

int main(void) {
    synthetic();const char *root=getenv("OPENUG2_DATA");
    if (root && *root) {
        installed(root,"",-14.25f,-3); installed(root,"DRG",-17.25f,0);
        installed(root,"DFT",-13.25f,-4); installed(root,"URL",-14.25f,-3);
    }
    else puts("installed horn maps: SKIP (OPENUG2_DATA unset)");
    puts("horn mix tests passed");return 0;
}
