#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include "sfx_play.h"
#include <stdio.h>
#include <string.h>
#include "hydraulic_bank.h"

static unsigned char data[0x9e0];
static SfxSample samples[7];
static SfxBank bank;
static void u16(size_t at,uint16_t v) { data[at]=(unsigned char)v;data[at+1]=(unsigned char)(v>>8); }
static void u32(size_t at,uint32_t v) { for(int i=0;i<4;i++)data[at+i]=(unsigned char)(v>>(8*i)); }
static void f32(size_t at,float v) { uint32_t bits;memcpy(&bits,&v,4);u32(at,bits); }

static void curve(size_t at,unsigned type,unsigned count,int lo,int hi,float scale) {
    data[at]=(unsigned char)type;u16(at+2,(uint16_t)count);
    u32(at+4,(uint32_t)lo);u32(at+8,(uint32_t)hi);f32(at+12,scale);
}

static void fixture(void) {
    memset(data,0,sizeof data);memset(samples,0,sizeof samples);memset(&bank,0,sizeof bank);
    memcpy(data,"ABKC",4);
    u32(0x18,0x980);u32(0x1c,0x40);u32(0x34,0x9c0);
    u32(0x40,34);data[0x64]=3;
    u32(0x6c,0x200);u32(0x70,0x4bc);u32(0x74,0x4ac);
    u32(0x7c,0xc4);u32(0x80,0x3dc);u32(0x84,0x438);
    u32(0x88,35);data[0xac]=1;
    u32(0xb4,0x6bc);u32(0xb8,0x104);u32(0xbc,0xf4);u32(0xc4,0x94);
    const size_t node[4]={0x2c4,0x5dc,0x638,0x750};
    const unsigned selector[4]={2,0,1,6};
    for(int i=0;i<4;i++){u32(node[i]+4,0x800);u32(node[i]+0x14,selector[i]);}
    for(int i=0;i<5;i++) {
        const unsigned edge[5]={0x1a8,0x1ec,0x26c,0x2b0,0x33c};
        size_t at=0x200+edge[i];
        u16(at,0x28);data[at+16]=2;u16(at+18,(uint16_t)(i%2?1:-1));
        f32(at+20,0);f32(at+24,40);f32(at+28,(float)(i+10));
        f32(at+32,20);f32(at+36,23);u32(at+40,1);
    }
    u32(0x800,7);
    for(int i=0;i<7;i++) {
        u32(0x804+12*i,0xff00);u32(0x808+12*i,(unsigned)i+1);u32(0x80c+12*i,0);
        samples[i].channels=1;samples[i].decodable=1;samples[i].rate=22050;
        samples[i].frames=32;samples[i].sample_volume=127;
    }
    samples[0].loop_tags=3;samples[0].loop_start=0;samples[0].loop_end=31;
    samples[3].loop_tags=3;samples[3].loop_start=0;samples[3].loop_end=31;
    curve(0x858,2,31,0,30,1);
    for(int i=0;i<31;i++)u16(0x868+2*i,(uint16_t)i);
    curve(0x8a8,1,2,0,32768,1.f/32768.f);
    data[0x8b8]=0;data[0x8b9]=1;
    memcpy(data+0x980,"BNKl",4);
    u32(0x9c0,7);
    const uint32_t refs[7]={0x294,0x2c8,0x344,0x5e0,0x63c,0x720,0x754};
    for(int i=0;i<7;i++)u32(0x9c4+4*i,refs[i]);
    u32(0x294,0x858);u32(0x344,0x8a8);u32(0x720,0x858);
    bank.file=data;bank.file_len=sizeof data;bank.count=7;bank.samples=samples;
}

static void reject_unchanged(void) {
    HydraulicBank out={0},before={0};
    before.sample[0]=42;before.pitch.count=9;before.gate=123;
    out=before;
    assert(!hydraulic_bank_parse(&bank,&out));
    assert(!memcmp(&out,&before,sizeof out));
}
static void valid(void) {
    fixture();HydraulicBank out;
    assert(hydraulic_bank_parse(&bank,&out));
    for(int i=0;i<7;i++)assert(out.sample[i]==i && out.sample_gain[i]==1);
    assert(out.pitch.count==31 && out.pitch.lo==0 && out.pitch.hi==30 && out.pitch.value[17]==17);
    assert(out.gate==16384);
    for(int i=0;i<5;i++) {
        assert(out.release[i]==(i%2?1:-1) && out.envelope[i].count==2);
        SfxEnvelope e={0};
        assert(sfx_curve_tick(&e,&out.envelope[i])==0);
        assert(sfx_curve_tick(&e,&out.envelope[i])==(i+10)*.5f);
        assert(sfx_curve_tick(&e,&out.envelope[i])==i+10);
        assert(sfx_curve_tick(&e,&out.envelope[i])==0 && e.stage==2);
    }
    assert(!hydraulic_bank_parse(NULL,&out) && !hydraulic_bank_parse(&bank,NULL));
}
static void bad_links_and_layout(void) {
    fixture();u32(0x1c,UINT32_MAX);reject_unchanged();
    fixture();u32(0x34,UINT32_MAX);reject_unchanged();
    fixture();u32(0x40,33);reject_unchanged();
    fixture();u32(0x88,34);reject_unchanged();
    fixture();u32(0x70,0x520);u32(0x74,0x510);reject_unchanged();
    fixture();data[0x64]=2;reject_unchanged();
    fixture();data[0xac]=2;reject_unchanged();
    fixture();u32(0x720,0x8a8);reject_unchanged();
    fixture();u32(0x18,UINT32_MAX);reject_unchanged();
    fixture();u32(0x1c,0x3c);reject_unchanged();
    fixture();u32(0x750+4,0x804);reject_unchanged();
    fixture();u32(0x74,0x4ab);reject_unchanged();
    fixture();u32(0x80,0x3d8);reject_unchanged();
    fixture();u32(0x84,0x3dc);reject_unchanged();
    fixture();u32(0x9c0,6);reject_unchanged();
    fixture();u32(0x9c0,8);reject_unchanged();
    fixture();u32(0x9c4+4,0x2cc);reject_unchanged();
    fixture();u32(0x9c4+4*3,0x5e4);reject_unchanged();
    fixture();u32(0x9c4+4*6,0x758);reject_unchanged();
    fixture();u32(0x9c4+4*2,0x348);reject_unchanged();
    fixture();u32(0x2d8,3);reject_unchanged();
    fixture();u32(0x800,6);reject_unchanged();
    fixture();u32(0x804,0xff01);reject_unchanged();
    fixture();u32(0x80c,1);reject_unchanged();
}
static void bad_samples(void) {
    fixture();samples[0].loop_tags=0;reject_unchanged();
    fixture();samples[3].loop_end=30;reject_unchanged();
    fixture();samples[0].loop_start=1;reject_unchanged();
    fixture();samples[1].loop_tags=1;reject_unchanged();
    fixture();samples[2].channels=2;reject_unchanged();
    fixture();samples[4].decodable=0;reject_unchanged();
    fixture();samples[5].frames=0;reject_unchanged();
    fixture();samples[6].rate=0;reject_unchanged();
    fixture();samples[6].sample_volume=128;reject_unchanged();
    fixture();u32(0x808+12*6,8);reject_unchanged();
}
static void bad_curves_and_truncation(void) {
    fixture();u16(0x3a8+18,2);reject_unchanged();
    fixture();u32(0x53c+40,0);reject_unchanged();
    fixture();f32(0x46c+24,NAN);reject_unchanged();
    fixture();data[0x858]=3;reject_unchanged();
    fixture();u16(0x85a,257);reject_unchanged();
    fixture();u32(0x85c,30);reject_unchanged();
    fixture();f32(0x864,0);reject_unchanged();
    fixture();u16(0x868+2*8,40000);reject_unchanged();
    fixture();u16(0x868+2*8,(uint16_t)-4096);reject_unchanged();
    fixture();u16(0x868+2*8,4097);reject_unchanged();
    fixture();memmove(data+0x960,data+0x858,78);u32(0x294,0x960);u32(0x720,0x960);
    memcpy(data+0x980,"BNKl",4);reject_unchanged();
    fixture();memmove(data+0x89c,data+0x8a8,18);u32(0x344,0x89c);reject_unchanged();
    fixture();data[0x8a8]=2;reject_unchanged();
    fixture();u16(0x8aa,3);reject_unchanged();
    fixture();u32(0x9c0,UINT32_MAX);reject_unchanged();
    fixture();u32(0x34,0x9c0);bank.file_len=0x9df;reject_unchanged();
    for(size_t n=0;n<sizeof data;n++) {fixture();bank.file_len=n;reject_unchanged();}
}
static void record_u32(unsigned char *p,size_t at,uint32_t v) {
    for(int i=0;i<4;i++)p[at+i]=(unsigned char)(v>>(8*i));
}
static void record_float(unsigned char *p,size_t at,float v) {
    uint32_t bits;memcpy(&bits,&v,sizeof bits);record_u32(p,at,bits);
}
static void record_valid(unsigned char *p,size_t n,int release) {
    memset(p,0,n);
    p[0]=(unsigned char)(0x18+8*2);p[1]=0;
    p[0x10]=2;p[0x12]=(unsigned char)release;p[0x13]=(unsigned char)((unsigned)release>>8);
    record_float(p,0x14,123.f);
    record_float(p,0x18,.0001f);record_float(p,0x1c,0.f);
    record_float(p,0x20,1000000000.f);record_float(p,0x24,65535.f);
    record_u32(p,0x28,1);
}
static void curve_records(void) {
    unsigned char data[0x2c];
    const int accepted[]={-1,0,1};
    for(size_t i=0;i<sizeof accepted/sizeof accepted[0];i++) {
        record_valid(data,sizeof data,accepted[i]);
        SfxCurve curve={0};int release=99;
        assert(sfx_curve_parse(data,sizeof data,&curve,&release));
        assert(curve.count==2 && curve.initial==123.f && release==accepted[i]);
        assert(curve.segment[0].ms>0 && curve.segment[0].ms<.001f);
        assert(curve.segment[1].ms==1000000000.f && curve.segment[1].target==65535.f);
    }
    for(int bad=-2;bad<=2;bad++)if(bad < -1 || bad>1) {
        record_valid(data,sizeof data,bad);
        SfxCurve curve={0};int release=77;
        assert(!sfx_curve_parse(data,sizeof data,&curve,&release));
        assert(curve.count==0 && release==77);
    }
    SfxCurve before,curve;int release;
    memset(&before,0x5a,sizeof before);
    for(size_t n=0;n<sizeof data;n++) {
        record_valid(data,sizeof data,0);curve=before;release=91;
        assert(!sfx_curve_parse(data,n,&curve,&release));
        assert(!memcmp(&curve,&before,sizeof curve) && release==91);
    }
    record_valid(data,sizeof data,0);
#define RECORD_REJECT() do { curve=before;release=91;assert(!sfx_curve_parse(data,sizeof data,&curve,&release));assert(!memcmp(&curve,&before,sizeof curve)&&release==91); } while(0)
    data[0x10]=0;RECORD_REJECT();
    record_valid(data,sizeof data,0);data[0x10]=33;RECORD_REJECT();
    record_valid(data,sizeof data,0);record_float(data,0x18,0);RECORD_REJECT();
    record_valid(data,sizeof data,0);record_float(data,0x18,-.001f);RECORD_REJECT();
    record_valid(data,sizeof data,0);record_float(data,0x20,0);RECORD_REJECT();
    record_valid(data,sizeof data,0);record_float(data,0x14,NAN);RECORD_REJECT();
    record_valid(data,sizeof data,0);record_float(data,0x1c,INFINITY);RECORD_REJECT();
    record_valid(data,sizeof data,0);record_float(data,0x1c,65536.f);RECORD_REJECT();
    record_valid(data,sizeof data,0);record_u32(data,0x28,0);RECORD_REJECT();
    record_valid(data,sizeof data,0);record_u32(data,0x28,2);RECORD_REJECT();
    record_valid(data,sizeof data,0);curve=before;release=91;
    assert(!sfx_curve_parse(NULL,sizeof data,&curve,&release));
    assert(!memcmp(&curve,&before,sizeof curve)&&release==91);
    assert(!sfx_curve_parse(data,sizeof data,NULL,&release)&&release==91);
    assert(!sfx_curve_parse(data,sizeof data,&curve,NULL)&&!memcmp(&curve,&before,sizeof curve));
#undef RECORD_REJECT
}

static void check_envelopes(const HydraulicBank *h) {
    for (int i=0;i<5;i++) {
        const SfxCurve *c=&h->envelope[i];
        assert(c->count>=5 && c->count<=9 && c->initial==0);
        assert(h->release[i]==((i==0 || i==2)?-1:5));
        SfxEnvelope e={0};
        int peak=0;
        for (int t=0;t<250;t++) {
            float v=sfx_curve_tick(&e,c);
            assert(isfinite(v) && v>=0 && v<=65535 && e.stage<c->count);
            if (v>peak) peak=(int)v;
        }
        assert(peak>0 && e.remaining>1.e9f);
    }
}

static void installed(const char *root) {
    char path[1024]; SfxBank b;
    int k=snprintf(path,sizeof path,"%s/SOUND/NOS/Hydraulics_00_MB.abk",root);
    assert(k>0 && (size_t)k<sizeof path && sfx_bank_open_file(&b,path));
    HydraulicBank h;
    assert(hydraulic_bank_parse(&b,&h));
    check_envelopes(&h);
    assert(h.gate==863 && h.pitch.count==31);
    assert(h.pitch.lo==0 && h.pitch.hi==30 && h.pitch.scale==1);
    float low=0,high=0;
    for (int i=0;i<31;i++) {
        float v=trs_curve(&h.pitch,(float)i);
        if (v<low) low=v;
        if (v>high) high=v;
    }
    assert(low==-150 && high==102);
    for (int i=0;i<7;i++) {
        int id=h.sample[i];
        assert(id>=0 && id<b.count && h.sample_gain[i]>0 && h.sample_gain[i]<=1);
        SfxClip clip={0};
        assert(sfx_clip_from_bank(&clip,&b,id));
        int signal=0;
        for (uint32_t j=0;j<clip.frames;j++) if (clip.pcm[j]) {signal=1;break;}
        assert(signal);
        sfx_clip_free(&clip);
    }
    sfx_bank_close(&b);
    puts("installed hydraulic pitch, loop gate and seven samples verified");
}

int main(void) {
    curve_records();valid();bad_links_and_layout();bad_samples();bad_curves_and_truncation();
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) installed(root);
    else puts("installed hydraulic bank: SKIP (OPENUG2_DATA unset)");
    puts("hydraulic bank metadata tests passed");return 0;
}
