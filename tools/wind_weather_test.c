#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wind_weather.h"

enum { SIZE=0x3000, FIRST=0x40, MODULE=0x94, REFS=0x100,
       TABLE=0x400, NODES=0x800, LISTS=0x1000, CURVES=0x1800 };
static unsigned char file[SIZE];
static SfxSample samples[4];

static void u32(size_t at,uint32_t x) {
    file[at]=(unsigned char)x;file[at+1]=(unsigned char)(x>>8);
    file[at+2]=(unsigned char)(x>>16);file[at+3]=(unsigned char)(x>>24);
}

static void put_float(size_t at,float x) { uint32_t bits;memcpy(&bits,&x,4);u32(at,bits); }

static void curve(size_t at,int kind,int count,int lo,int hi,float scale) {
    file[at]=1;file[at+2]=(unsigned char)count;file[at+3]=(unsigned char)(count>>8);
    u32(at+4,(uint32_t)lo);u32(at+8,(uint32_t)hi);put_float(at+12,scale);
    for (int i=0;i<count;i++) file[at+16+i]=(unsigned char)(kind==0?0:kind==1?1:(i&1));
}

static void fixture(void) {
    memset(file,0,sizeof file);memset(samples,0,sizeof samples);memcpy(file,"ABKC",4);
    u32(0x1c,FIRST);u32(0x34,REFS);u32(FIRST,9);file[FIRST+0x24]=6;
    u32(MODULE,25);file[MODULE+0x24]=4;u32(MODULE+0x2c,TABLE);u32(REFS,33);

    /* Four selected sample records; nodes use the observed selector pattern. */
    static const unsigned selector[4]={3,3,2,2}, sample_id[4]={4,4,3,3};
    for (int s=0;s<4;s++) samples[s]=(SfxSample){.rate=22050,.frames=64,.channels=1,.sample_volume=127,.decodable=1};
    for (int i=0;i<4;i++) {
        size_t node=NODES+(size_t)i*0x40,list=LISTS+(size_t)i*64,gate_slot=node-0x10;
        u32(MODULE+0x3c+4*i,(uint32_t)(node-TABLE));u32(node+4,(uint32_t)list);u32(node+0x14,selector[i]);
        u32(REFS+4+4*(26+2*i),(uint32_t)(node+4));
        u32(REFS+4+4*(25+2*i),(uint32_t)gate_slot);
        u32(list,4);
        for (int j=0;j<4;j++) {
            size_t entry=list+4+(size_t)j*12;u32(entry,0xff00);u32(entry+4,(uint32_t)(j+1));
        }
        u32(list+4+(size_t)selector[i]*12+4,sample_id[i]);
        u32(gate_slot,(uint32_t)(CURVES+(size_t)i*0x120));
        curve(CURVES+(size_t)i*0x120,1,256,0,32767,1.f/129.f);
        file[CURVES+(size_t)i*0x120+16]=0;
    }

    /* Five compact synthetic curves at the parser's documented references. */
    static const unsigned index[5]={18,22,19,23,24};
    static const unsigned offset[5]={0x70,0x1e4,0x120,0x240,0x290};
    static const int kind[5]={1,2,2,1,1};
    for (int i=0;i<5;i++) {
        size_t slot=TABLE+offset[i],data=CURVES+0x500+(size_t)i*0x40;
        u32(REFS+4+4*index[i],(uint32_t)slot);u32(slot,(uint32_t)data);
        curve(data,kind[i],3,0,2,1.f);
    }
    u32(TABLE+0x54,12000);u32(TABLE+0x5c,30000);u32(TABLE+0x94,48000);u32(TABLE+0x220,(uint32_t)-120);
    u32(TABLE+0x68,100);u32(TABLE+0x6c,10);u32(TABLE+0x360,500);u32(TABLE+0x364,200);
    u32(TABLE+0xa0,700);u32(TABLE+0xbc,300);
    u32(TABLE+0x204,80);u32(TABLE+0x1d4,1);u32(TABLE+0x1d0,2);file[TABLE+0x1d8]=1;
    u32(TABLE+0x140,90);u32(TABLE+0xf0,0);u32(TABLE+0xec,2);file[TABLE+0xf4]=(unsigned char)-1;
    u32(TABLE+0x230,5);u32(TABLE+0x234,12);u32(TABLE+0x258,100);u32(TABLE+0x25c,900);
}

static SfxBank bank(void) { return (SfxBank){.file=file,.file_len=sizeof file,.samples=samples,.count=4}; }

static void valid(void) {
    fixture();SfxBank b=bank();WindWeather w={0};assert(wind_weather_parse(&b,&w));
    assert(w.gate==65);
    assert(w.sample[0]==3 && w.sample[1]==3 && w.sample[2]==2 && w.sample[3]==2);
    for (int i=0;i<4;i++) assert(w.sample_gain[i]==1.f);
    assert(w.pan_base==30000 && w.pan_limit==12000 && w.pan_turn==48000 && w.pitch_add==-120);
    assert(w.sine_ms==100 && w.sine_width==10 && w.triangle_ms==500 && w.triangle_width==200);
    assert(w.pulse_ms[0]==700 && w.pulse_ms[1]==1000);
    assert(w.pitch_ramp_ms[0]==80 && w.pitch_ramp_ms[1]==90);
    assert(w.pitch_start[0]==1 && w.pitch_start[1]==0);
    assert(w.pitch_steps[0]==3 && w.pitch_steps[1]==3 && w.pitch_step[0]==1 && w.pitch_step[1]==-1);
    assert(w.volume.low==5 && w.volume.count==12 && w.duration.low==100 && w.duration.count==900);
    assert(w.pitch.count==3 && w.wander[0].count==3 && w.wander[1].count==3);
    assert(w.primary.count==3 && w.secondary.count==3);
}

static void reject(void) {
    fixture();SfxBank b=bank();WindWeather out,before;
    assert(wind_weather_parse(&b,&out));before=out;
    fixture();b=bank();u32(NODES+0x14,4);assert(!wind_weather_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();b=bank();u32(LISTS+4+3*12+4,0);assert(!wind_weather_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();b=bank();samples[3].channels=2;assert(!wind_weather_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();b=bank();u32(TABLE+0x25c,0);assert(!wind_weather_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();b=bank();file[TABLE+0x1d8]=0;assert(!wind_weather_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();b=bank();file[CURVES]=0;assert(!wind_weather_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();b=bank();b.file_len=TABLE+0x250;assert(!wind_weather_parse(&b,&out));assert(!memcmp(&out,&before,sizeof out));
    fixture();b=bank();u32(NODES+0x14,1);assert(!wind_weather_parse(&b,&out));
    fixture();u32(REFS+4+4*25,UINT32_MAX);assert(!wind_weather_parse(&b,&out));
    fixture();u32(MODULE+0x3c,UINT32_MAX);assert(!wind_weather_parse(&b,&out));
    fixture();u32(MODULE+0x2c,SIZE);assert(!wind_weather_parse(&b,&out));
    fixture();u32(TABLE+0xa0,60000);assert(!wind_weather_parse(&b,&out));
    fixture();u32(TABLE+0x94,4000);assert(!wind_weather_parse(&b,&out));
    fixture();u32(TABLE+0xf0,4);assert(!wind_weather_parse(&b,&out));
    fixture();u32(TABLE+0x290,SIZE-1);assert(!wind_weather_parse(&b,&out));
    fixture();file[CURVES+0x120+17]=0;assert(!wind_weather_parse(&b,&out));
    fixture();u32(NODES+4,SIZE-50);assert(!wind_weather_parse(&b,&out));
    assert(!wind_weather_parse(NULL,&out));assert(!memcmp(&out,&before,sizeof out));
    assert(!wind_weather_parse(&b,NULL));
}

static void installed(void) {
    const char *root=getenv("OPENUG2_DATA");if(!root || !*root)return;
    char path[1024];int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/WIND_00_MB.abk",root);
    assert(n>0 && (size_t)n<sizeof path);SfxBank b={0};WindWeather w={0};
    assert(sfx_bank_open_file(&b,path));assert(wind_weather_parse(&b,&w));assert(w.gate==65);
    for(int i=0;i<4;i++)assert(w.sample_gain[i]==1.f);
    assert(w.sample[0]==3 && w.sample[1]==3 && w.sample[2]==2 && w.sample[3]==2);
    assert(w.sine_ms==3000 && w.sine_width==500 && w.triangle_ms==2000 && w.triangle_width==32767);
    assert(w.pulse_ms[0]==2000 && w.pulse_ms[1]==2300 && w.pitch_steps[0]==14 && w.pitch_steps[1]==10);
    assert(w.pitch_step[0]==-1 && w.pitch_step[1]==-1 && w.pitch_ramp_ms[0]==1000 && w.pitch_ramp_ms[1]==900);
    assert(w.volume.low==20000 && w.volume.count==12768 && w.duration.low==600 && w.duration.count==901);
    assert(w.pan_base==16000 && w.pan_limit==32767 && w.pan_turn==65535 && w.pitch_add==100);
    sfx_bank_close(&b);
}
int main(void) { valid();reject();installed();puts("weather wind bank tests passed");return 0; }
