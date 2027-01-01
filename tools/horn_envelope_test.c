#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "horn_envelope.h"

static unsigned char data[2048];
static SfxBank bank;

static void u32(size_t at,uint32_t v) { for (int i=0;i<4;i++) data[at+i]=(unsigned char)(v>>(8*i)); }

static void f32(size_t at,float f) { uint32_t v; memcpy(&v,&f,4);u32(at,v); }

static void fixture(void) {
    memset(data,0,sizeof data);memset(&bank,0,sizeof bank);memcpy(data,"ABKC",4);
    u32(0x1c,0x40);u32(0x18,0x700);u32(0x40,7);data[0x64]=1;u32(0x6c,0x100);u32(0x7c,0x4b0);memcpy(data+0x700,"BNKl",4);
    u32(0x34,0x90);u32(0x90,2);u32(0x94,0x530);u32(0x530,0x600);
    u32(0x3d0,3);u32(0x4ec,4);
    data[0x600]=1;data[0x602]=2;u32(0x608,32767);f32(0x60c,1.f/32767);
    data[0x611]=1;
    const int offsets[4]={0xa0,0x154,0x210,0x388};
    for (int i=0;i<4;i++) {
        size_t at=0x100+offsets[i];data[at]=0x28;data[at+16]=2;data[at+18]=data[at+19]=0xff;
        f32(at+20,0);f32(at+24,10);f32(at+28,20000);f32(at+32,20);f32(at+36,0);u32(at+40,1);
    }
    bank.file=data;bank.file_len=sizeof data;
}

static void reject(void) {
    HornEnvelopes out={0},before;out.curve[0].count=42;before=out;
    assert(!horn_envelopes_parse(&bank,&out));assert(!memcmp(&out,&before,sizeof out));
}

static void synthetic(void) {
    fixture();HornEnvelopes h;assert(horn_envelopes_parse(&bank,&h));
    for (int i=0;i<4;i++)assert(h.curve[i].count==2 && h.curve[i].segment[0].ms==10 && h.curve[i].segment[0].target==20000);
    assert(!horn_envelopes_parse(NULL,&h) && !horn_envelopes_parse(&bank,NULL));
    fixture();f32(0x1a0+28,32875);f32(0x1a0+32,4.295e10f);
    assert(horn_envelopes_parse(&bank,&h) && h.curve[0].segment[0].target==32875);
    assert(h.gate==16384);
    fixture();u32(0x3d0,2);reject();
    fixture();u32(0x4ec,5);reject();
    fixture();u32(0x34,UINT32_MAX);reject();
    fixture();u32(0x90,0);reject();
    fixture();u32(0x94,0x534);reject();
    fixture();u32(0x530,UINT32_MAX);reject();
    fixture();memcpy(data+0x550,data+0x600,18);u32(0x530,0x550);reject();
    fixture();memcpy(data+0x710,data+0x600,18);u32(0x530,0x710);reject();
    fixture();data[0x611]=0;reject();
    fixture();data[0x610]=1;reject();
    fixture();u32(0x40,8);reject();
    fixture();u32(0x7c,0x310);reject();
    fixture();u32(0x6c,0);reject();
    fixture();u32(0x18,0x54f);memcpy(data+0x54f,"BNKl",4);reject();
    fixture();data[0x1a0+16]=33;reject();
    fixture();data[0x1a0+16]=0;reject();
    fixture();data[0x1a0+18]=0;reject();
    fixture();data[0x1a0]=0x2c;reject();
    fixture();u32(0x1a0+40,0);reject();
    fixture();f32(0x1a0+20,NAN);reject();
    fixture();f32(0x1a0+24,0);reject();
    fixture();f32(0x1a0+24,INFINITY);reject();
    fixture();f32(0x1a0+28,-1);reject();
    fixture();f32(0x1a0+28,65536);reject();
    fixture();u32(0x18,0x48c);reject();
    fixture();u32(0x6c,UINT32_MAX);reject();
    fixture();
    for (size_t n=0;n<0x704;n++) { bank.file_len=n;reject(); }
}

static void clock_and_gain(void) {
    HornCurve c={4,15,{{1,8000},{45,30500},{10,0},{20,27001}}};
    HornEnvelopeState s={0};
    assert(horn_curve_tick(&s,&c)==15 && s.stage==0 && s.remaining==1);
    assert(horn_curve_tick(&s,&c)==8000 && s.stage==1 && s.remaining==45);
    assert(horn_curve_tick(&s,&c)==18000 && s.remaining==25);
    assert(horn_curve_tick(&s,&c)==28000 && s.remaining==5);
    assert(horn_curve_tick(&s,&c)==30500 && s.stage==2);
    assert(horn_curve_tick(&s,&c)==0 && s.stage==3);
    assert(horn_curve_tick(&s,&c)==27001 && s.stage==4);
    assert(horn_curve_tick(&s,&c)==27001 && s.stage==4);
    assert(horn_node_gain(3276,1,0)==328);
    assert(horn_node_gain(3276,2,32804)==3280);
    assert(horn_node_gain(3276,3,32804)==3280);
    assert(horn_node_gain(32767,2,65535)==65535);
    assert(horn_node_gain(4096,2,0)==0 && horn_node_gain(4096,4,32767)==0);
    assert(horn_node_gain(65536,1,10)==0 && horn_node_gain(1000,3,65536)==0);
    assert(horn_node_gain(0,3,32767)==0);
}

static void installed(const char *root) {
    char path[1024];int k=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/ENV_COMMON_MB.abk",root);
    assert(k>0 && (size_t)k<sizeof path);SfxBank b;assert(sfx_bank_open_file(&b,path));
    HornEnvelopes h;assert(horn_envelopes_parse(&b,&h));const int counts[]={19,11,17,9};
    assert(h.gate==166);
    const int plateau_ms[]={960,580,920,820};
    for (int i=0;i<4;i++) {
        assert(h.curve[i].count==counts[i]); int plateau=0;
        for (int j=0;j<h.curve[i].count;j++) if (h.curve[i].segment[j].ms>1e8f) {
            assert(h.curve[i].segment[j].target==(i==1?32658:32767)); plateau++;
        }
        assert(plateau==1);
        HornEnvelopeState s={0};
        for (int t=0;t<=1200;t+=HORN_GRAPH_MS) {
            int q=horn_curve_tick(&s,&h.curve[i]);
            assert(q>=0 && q<=65535 && s.stage<counts[i]);
            if (t==0) assert(!q);
            assert((s.remaining>1e8f)==(t>=plateau_ms[i]));
            if (t>=plateau_ms[i]) assert(q==(i==1?32658:32767) && s.slope==0);
        }
    }
    sfx_bank_close(&b);
}

int main(void) {
    synthetic();clock_and_gain();const char *root=getenv("OPENUG2_DATA");
    if (root && *root) installed(root);else puts("installed horn envelopes: SKIP (OPENUG2_DATA unset)");
    puts("horn envelope tests passed");return 0;
}
