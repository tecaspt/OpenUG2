#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "city_ambience_mix.h"

enum { CAP=0x5000, MAP0=0x100, MAP1=0x1000 };
static unsigned char f[CAP];
static void u32(size_t p,uint32_t v){f[p]=v;f[p+1]=v>>8;f[p+2]=v>>16;f[p+3]=v>>24;}
static size_t section(unsigned map,unsigned slot){return (map?MAP1:MAP0)+0x100+slot*0x100;}
static uint32_t id(unsigned top,unsigned map,unsigned tag,unsigned count){return top<<28|map<<16|tag<<8|count;}
static size_t output(size_t p,unsigned map,unsigned out,int amount,const uint32_t *refs,unsigned n) {
    u32(p,0xc0000000u|(n<<16)|(map<<8)|out);u32(p+4,(uint32_t)amount<<16);u32(p+8,0);
    for(unsigned i=0;i<n;i++)u32(p+12+4*i,refs[i]);
    return p+12+4*n;
}
static void row(unsigned map,unsigned r,uint32_t rowid,int amount,uint32_t secondary,uint32_t gate,unsigned attack,unsigned release) {
    size_t p=section(map,6)+16+28*r;u32(p,rowid);u32(p+4,(uint16_t)amount);u32(p+8,secondary);
    u32(p+12,gate);u32(p+16,attack);u32(p+20,0);u32(p+24,release);
}
static void fixture(int reverse) {
    memset(f,0,sizeof f);memcpy(f,"MIXS",4);u32(0x10,MAP0);u32(0x14,MAP1);
    for(unsigned m=0;m<2;m++){size_t b=m?MAP1:MAP0;u32(b,m);for(int s=1;s<=6;s++)u32(b+4*s,0x100+s*0x100);}
    size_t p=section(0,1);u32(p,4);u32(p+16+12*3,0x68000003);u32(p+20+12*3,(uint16_t)-10000);
    p=section(1,1);u32(p,10);u32(p+16+12*9,0x68010001);u32(p+20+12*9,(uint16_t)-900);u32(p+24+12*9,0x60010034);
    p=section(0,3);u32(p,1);u32(p+16,0xd0000000);u32(p+20,0);
    p=section(1,3);u32(p,1);u32(p+16,0xd0000103);u32(p+20,0);
    const uint32_t engine[]={0x30010003};output(section(1,4)+16,1,0,300,engine,1);
    const uint32_t refs[]={0x30000000,0x08006003,0x08016009,0xb2003000,0xb2003001,
        0xb2003002,0xb000300d,0xb2013000,0xb2013001};
    output(section(0,4)+16,0,4,1234,refs,9);
    p=section(0,5);u32(p,id(14,0,4,2));
    u32(p+4,reverse?0xe0000000u|(uint16_t)-900:0xe1010000u|(uint16_t)-800);
    u32(p+8,reverse?0xe1010000u|(uint16_t)-800:0xe0000000u|(uint16_t)-900);
    u32(section(0,4),1);u32(section(1,4),1);
    u32(section(0,6),14);u32(section(1,6),2);
    row(0,0,0xa2003000,-321,0,0x40000022,0x2005,0x2007);
    row(0,1,0xa2003000,-1234,0x6000000a,0x40000011,0x1005,0x2011);
    row(0,2,0xa2003000,234,0x6000000a,0x40000010,0x3003,0x1009);
    row(0,13,0xa0003000,-567,0,0x6000000f,0x2004,0x1008);
    row(1,0,0xa2013000,600,0,0x60010007,0x200b,0x200b);
    row(1,1,0xa2013000,700,0,0x60010008,0x200b,0x200b);
}
static void valid(void) {
    CityAmbienceMix m={0};fixture(0);assert(city_ambience_mix_parse(f,sizeof f,&m));
    assert(m.output==-1234 && fabsf(m.engine_gain-powf(10.f,-3.f/20.f))<.00001f);
    assert(m.destination[0]==-900 && m.destination[1]==-800 && m.master==-10000 && m.speed==-900);
    assert(m.fade.amount==-321 && m.fade.attack==5 && m.fade.release==7 && m.fade.attack_kind==2);
    assert(m.speech.amount==-1234 && m.speech.attack==5 && m.speech.release==17);
    assert(m.menu_speech.attack==3 && m.movie.amount==-567 && m.lift[0].amount==600 && m.lift[1].amount==700);
    fixture(1);assert(city_ambience_mix_parse(f,sizeof f,&m));assert(m.destination[0]==-900&&m.destination[1]==-800);
}
static void rejected(void) {
    CityAmbienceMix out={0},before;fixture(0);assert(city_ambience_mix_parse(f,sizeof f,&out));before=out;
    fixture(0);u32(section(0,4)+28,0x08006003);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(0,4)+36,0x08006003);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(0,4)+28,0x08106003);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(0,1)+16+12*3,0x68000004);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(0,6)+16+12,0x60000001);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(0,5)+8,0xe1010000u|(uint16_t)-800);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(0,3),0);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(1,3),0);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);u32(section(0,4),0xffffffff);assert(!city_ambience_mix_parse(f,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture(0);assert(!city_ambience_mix_parse(f,section(0,6)+16+14*28-1,&out));assert(!memcmp(&out,&before,sizeof out));
    assert(!city_ambience_mix_parse(NULL,sizeof f,&out));assert(!memcmp(&out,&before,sizeof out));
}
static CityAmbienceMix installed(const char *root,const char *suffix) {
    char path[1024];int k=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT%s.mxb",root,suffix);
    assert(k>0&&(size_t)k<sizeof path);FILE *fp=fopen(path,"rb");assert(fp);
    assert(!fseek(fp,0,SEEK_END));long n=ftell(fp);assert(n>0&&!fseek(fp,0,SEEK_SET));
    unsigned char *data=malloc((size_t)n);assert(data&&fread(data,1,(size_t)n,fp)==(size_t)n);fclose(fp);
    CityAmbienceMix m;assert(city_ambience_mix_parse(data,(size_t)n,&m));free(data);return m;
}
static void profiles(const char *root) {
    CityAmbienceMix base=installed(root,""),drift=installed(root,"DFT"),url=installed(root,"URL"),drag=installed(root,"DRG");
    assert(base.output==-200 && drift.output==-200 && url.output==-200 && drag.output==-600);
    CityAmbienceMix *p[4]={&base,&drift,&url,&drag};
    for(int i=0;i<4;i++) {
        assert(p[i]->destination[0]==-800 && p[i]->destination[1]==-800);
        assert(p[i]->speed==-900 && p[i]->master==-10000);
        assert(p[i]->fade.attack==11 && p[i]->fade.release==11 && p[i]->fade.attack_kind==2 && p[i]->fade.release_kind==2);
        assert(p[i]->speech.attack==5 && p[i]->speech.release==17);
        assert(p[i]->lift[0].amount==600 && p[i]->lift[1].amount==600);
        assert(p[i]->lift[0].attack==11 && p[i]->lift[0].release==11 && p[i]->lift[1].attack==11 && p[i]->lift[1].release==11);
    }
}
int main(void) { valid();rejected();const char *root=getenv("OPENUG2_DATA");if(root&&*root)profiles(root);puts("city ambience mix checks passed");return 0; }
