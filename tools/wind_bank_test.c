#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wind_bank.h"

enum { SIZE=0xe00, MODULE=0x40, REFS=0x100, TABLE=0x200,
       NODES=0x700, LISTS=0x900, CURVES=0xb00 };
static unsigned char file[SIZE];
static SfxSample samples[3];

static void put32(size_t at,uint32_t x) {
    file[at]=(unsigned char)x;file[at+1]=(unsigned char)(x>>8);
    file[at+2]=(unsigned char)(x>>16);file[at+3]=(unsigned char)(x>>24);
}
static void curve(size_t at,int seed) {
    file[at]=1;file[at+2]=3;put32(at+4,0);put32(at+8,2);
    uint32_t bits;float scale=1;memcpy(&bits,&scale,4);put32(at+12,bits);
    file[at+16]=(unsigned char)(seed-1);file[at+17]=(unsigned char)seed;
    file[at+18]=(unsigned char)(seed+1);
}
static void fixture(void) {
    memset(file,0,sizeof file);memset(samples,0,sizeof samples);
    memcpy(file,"ABKC",4);put32(0x1c,MODULE);put32(0x34,REFS);
    put32(MODULE,9);file[MODULE+0x24]=6;put32(MODULE+0x2c,TABLE);
    put32(REFS,33);
    const unsigned curves[12]={0x84,0xb0,0xc0,0x148,0x26c,0x27c,0x28c,0x2fc,0x30c,0x33c,0x360,0x370};
    for(int i=0;i<12;i++) {
        unsigned data=CURVES+0x20*i;
        put32(REFS+4+4*i,TABLE+curves[i]);put32(TABLE+curves[i],data);curve(data,i+1);
        if(i==4 || i==5 || (i>=7 && i<=10)) {
            file[data+16]=0;file[data+17]=1;file[data+18]=1;
            put32(data+8,32767);
            float k=2.f/32767;uint32_t bits;memcpy(&bits,&k,4);put32(data+12,bits);
        }
    }
    put32(TABLE+0x134,2);put32(TABLE+0x138,2);
    put32(TABLE+0x13c,1);
    put32(TABLE+0x110,380);put32(TABLE+0x17c,450);
    put32(TABLE+0x64,9);put32(TABLE+0x3c0,90);
    for(int i=0;i<2;i++) {
        unsigned level=i?0x1c4:0x1b4, time=i?0x200:0x1d4;
        put32(TABLE+level,100);put32(TABLE+level+4,200);
        put32(TABLE+time,40);put32(TABLE+time+4,50);
    }
    put32(TABLE+0x3a8,(uint32_t)-2);put32(TABLE+0x3ac,5);
    for(int i=0;i<6;i++) {
        size_t node=NODES+(size_t)i*0x40,list=LISTS+(size_t)i*52;
        put32(MODULE+0x3c+4*i,(uint32_t)(node-TABLE));put32(node+4,(uint32_t)list);
        put32(node+0x14,(uint32_t)(i%3));put32(list,4);
        for(int j=0;j<4;j++) {
            size_t e=list+4+(size_t)j*12;put32(e,0xff00);put32(e+4,(uint32_t)(j%3+1));
        }
    }
    for(int i=0;i<2;i++) {uint32_t bits;float trim=.5f;memcpy(&bits,&trim,4);put32(TABLE+(i?0x2c8:0x31c),bits);put32(TABLE+(i?0x2cc:0x320),1);}
    put32(TABLE+0xa4,200);put32(TABLE+0xe0,200);put32(TABLE+0xfc,200);
    put32(TABLE+0x168,50);put32(TABLE+0x388,1000);
    for(int i=0;i<3;i++) {
        samples[i]=(SfxSample){.rate=22050,.frames=100,.channels=1,.sample_volume=127,.decodable=1};
        put32(TABLE+0x2b4+8*i,(uint32_t)(i-1));
    }
}
static SfxBank bank(void) {
    return (SfxBank){.file=file,.file_len=sizeof file,.samples=samples,.count=3};
}
static void speed(void) {
    WindSpeed s=wind_speed(0);
    assert(s.speed==52 && s.gain_q15==1638 && s.weather==1);
    assert(wind_speed(-20).speed==520 && wind_speed(20).gain_q15==16383);
    assert(fabsf(wind_speed(-20).weather-(1-.75f*20*2.237f/70))<.00001f);
    assert(wind_speed(40).gain_q15==32767 && wind_speed(40).speed==1040);
    s=wind_speed(nextafterf(40,41));
    assert(s.speed==1038 && s.gain_q15==32726 && s.weather==.25f);
    assert(wind_speed(NAN).speed==52 && wind_speed(INFINITY).gain_q15==1638);
}
static void valid(void) {
    fixture();SfxBank b=bank();WindBank w={0};
    assert(wind_bank_parse(&b,&w));
    for(int i=0;i<3;i++){assert(w.sample[i]==i);assert(w.sample_gain[i]==1);assert(w.gain[i].count==3);assert(w.pitch_trim[i]==1-i);}
    assert(w.pitch_step==1);
    assert(w.pitch.count==3 && w.trim[0]==.5f && w.trim[1]==.5f && w.trim[2]==1);
    assert(w.ramp_ms==200 && w.pitch_ramp_ms==50 && w.pan_period_ms==1000);
    assert(w.pitch_period_ms==380 && w.long_period_ms==450 && w.pitch_start==2);
    assert(w.pan.low==-2 && w.pan.count==5 && w.pan_width==9 && w.pan_offset[0]==90 && !w.pan_offset[1]);
    assert(w.volume[1].low==100 && w.duration[0].count==50 && w.gate==8192);
}
static void reject(void) {
    SfxBank b;WindBank out,before;
    fixture();b=bank();
    memset(&out,0x5a,sizeof out);before=out;
    put32(0x1c,SIZE);assert(!wind_bank_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();put32(MODULE+0x3c,UINT32_MAX);assert(!wind_bank_parse(&b,&out));
    fixture();put32(MODULE+0x40,SIZE-TABLE-0x1b);assert(!wind_bank_parse(&b,&out));
    fixture();put32(NODES+0x40+0x14,0);assert(!wind_bank_parse(&b,&out));
    fixture();put32(LISTS+4+4,4);assert(!wind_bank_parse(&b,&out));
    fixture();samples[0].channels=2;assert(!wind_bank_parse(&b,&out));
    fixture();{uint32_t bits;float nan=NAN;memcpy(&bits,&nan,4);put32(TABLE+0x31c,bits);}assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x31c,UINT32_MAX);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x2b4,0x7fffffffu);assert(!wind_bank_parse(&b,&out));
    fixture();file[CURVES+17]=255;assert(!wind_bank_parse(&b,&out));
    fixture();file[CURVES+0xc0+18]=0;assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x1b8,0);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x1c8,UINT32_MAX);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x3a8,(uint32_t)-50);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x134,3);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x138,4);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x13c,0);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x110,0);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x64,65535);assert(!wind_bank_parse(&b,&out));
    fixture();file[CURVES+0x80+18]=0;assert(!wind_bank_parse(&b,&out));
    fixture();file[CURVES+0xa0+17]=0;assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0xe0,300);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x168,0);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x388,0);assert(!wind_bank_parse(&b,&out));
    fixture();put32(REFS+4,TABLE+0xc0);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x28c,SIZE-16);assert(!wind_bank_parse(&b,&out));
    fixture();put32(NODES+4,SIZE-3);assert(!wind_bank_parse(&b,&out));
    fixture();put32(NODES+0x14,32);assert(!wind_bank_parse(&b,&out));
    fixture();put32(LISTS+52*3+8,2);assert(!wind_bank_parse(&b,&out));
    fixture();put32(LISTS+8,2);put32(LISTS+52*3+8,2);assert(!wind_bank_parse(&b,&out));
    fixture();put32(TABLE+0x31c,0x7fc00000);assert(!wind_bank_parse(&b,&out));
    fixture();samples[1].channels=2;assert(!wind_bank_parse(&b,&out));
    fixture();samples[0].sample_volume=128;assert(!wind_bank_parse(&b,&out));
    fixture();samples[2].decodable=0;assert(!wind_bank_parse(&b,&out));
    fixture();b.file_len=TABLE+0x38b;assert(!wind_bank_parse(&b,&out));
    b.file_len=0;assert(!wind_bank_parse(&b,&out));
    assert(!wind_bank_parse(NULL,&out));
    assert(!wind_bank_parse(&b,NULL));
    assert(!memcmp(&out,&before,sizeof out));
}
static void installed(void) {
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root) {puts("wind bank data: SKIP (OPENUG2_DATA unset)");return;}
    char path[1024];
    int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/WIND_00_MB.abk",root);
    assert(n>0 && (size_t)n<sizeof path);
    SfxBank b={0};WindBank w={0};
    assert(sfx_bank_open_file(&b,path) && b.count==4);
    assert(wind_bank_parse(&b,&w));
    for(int i=0;i<4;i++)assert(b.samples[i].channels==1 && b.samples[i].rate==28000 && b.samples[i].decodable);
    for(int i=0;i<3;i++) {
        assert(w.sample[i]==i && w.sample_gain[i]==1 && w.pitch_trim[i]==-200);
        assert(w.gain[i].lo==0 && w.gain[i].hi==1040);
    }
    assert(w.trim[0]>0 && w.trim[0]<w.trim[1] && w.trim[1]<w.trim[2] && w.trim[2]==1);
    assert(w.ramp_ms==200 && w.pan_period_ms==400 && w.pitch_ramp_ms==500);
    assert(w.pitch_period_ms==400 && w.long_period_ms==450 && w.wander.count==14);
    assert(w.pan_time.count==45 && w.pan_width==11 && w.pan_offset[0]==100 && !w.pan_offset[1]);
    assert(w.pitch_start==13 && w.pitch_step==-1 && w.gate==166);
    assert(w.volume[0].low==12000 && w.volume[1].count==20768 && w.duration[0].low==100);
    assert(w.pan.low==-250 && w.pan.count==651);
    assert(w.pitch.lo==0 && w.pitch.hi==1024);
    assert(trs_curve(&w.gain[0],0)==0 && trs_curve(&w.gain[0],297)>0);
    assert(trs_curve(&w.gain[2],1038)>0);
    sfx_bank_close(&b);
}
int main(void) { speed();valid();reject();installed();puts("wind bank tests passed");return 0; }
