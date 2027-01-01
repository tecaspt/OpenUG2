#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "wind_voice.h"

enum { RATE=44100, FRAMES=1197 };
static int16_t pcm[10][512];
static SfxClip clip[10];
static const SfxClip *clips[10];

static void samples(void) {
    for (int c=0;c<10;c++) {
        for (int i=0;i<512;i++) pcm[c][i]=(int16_t)(700+c*170+((i*37+c*131)%500));
        clip[c]=(SfxClip){pcm[c],512,RATE}; clips[c]=&clip[c];
    }
}

static void voices(WindVoice v[10],int active) {
    static const int pan[4]={0,16384,49152,32768};
    for (int i=0;i<10;i++) v[i]=(WindVoice){active?12000:0,4096,0};
    v[0].pan=pan[0];v[3].pan=pan[1];v[6].pan=pan[2];v[7].pan=pan[3];
    /* Conflicting follower values prove that each group uses its leader. */
    v[1].pan=49152;v[2].pan=16384;v[4].pan=0;v[5].pan=32768;
    v[8].pan=0;v[9].pan=16384;
}

static void pan_checks(void) {
    float l,r;
    sfx_pan_gains(0,&l,&r);assert(fabsf(l-180.f/255.f)<.001f && fabsf(l-r)<.001f);
    sfx_pan_gains(32768,&l,&r);assert(fabsf(l-180.f/255.f)<.001f && fabsf(l-r)<.001f);
    sfx_pan_gains(16384,&l,&r);assert(l==0.f && r==1.f);
    sfx_pan_gains(49152,&l,&r);assert(l==1.f && r==0.f);
}

static void group_checks(void) {
    static const int leader[4]={0,3,6,7};
    static const int expect[4]={0,16384,49152,32768};
    static const int member[4][3]={{0,1,2},{3,4,5},{6,9,-1},{7,8,-1}};
    for (int g=0;g<4;g++) {
        WindPlayer p;WindVoice v[10];float out[32*2]={0};
        assert(wind_player_create(&p,RATE));
        voices(v,0);v[leader[g]].pan=expect[g];
        for (int k=0;k<3 && member[g][k]>=0;k++) v[member[g][k]].gain=12000;
        wind_player_set(&p,clips,v);wind_player_render(&p,out,32,2,1.f);
        assert(out[0]>=0 && out[1]>=0 && out[0]+out[1]>0);
        if (g==1) assert(out[1]>out[0]*20);
        if (g==2) assert(out[0]>out[1]*20);
        if (g==0 || g==3) assert(fabsf(out[0]-out[1])<.01f);
        wind_player_destroy(&p);
    }
}

static void setup(WindPlayer *p) {
    WindVoice v[10];voices(v,1);assert(wind_player_create(p,RATE));wind_player_set(p,clips,v);
}

static void render_checks(void) {
    WindPlayer whole,split,additive,mono_player;float a[FRAMES*2]={0},b[FRAMES*2]={0},c[FRAMES*2],mono[FRAMES]={0};
    setup(&whole);setup(&split);setup(&additive);setup(&mono_player);
    wind_player_render(&whole,a,FRAMES,2,1.f);
    wind_player_render(&split,b,127,2,1.f);wind_player_render(&split,b+254,FRAMES-127,2,1.f);
    for (int i=0;i<FRAMES*2;i++) assert(fabsf(a[i]-b[i])<.01f);
    wind_player_render(&mono_player,mono,FRAMES,1,1.f);
    for (int i=0;i<FRAMES;i++) assert(fabsf(mono[i]-(a[2*i]+a[2*i+1])*.5f)<.01f);
    for (int i=0;i<FRAMES*2;i++) c[i]=123.f;
    wind_player_render(&additive,c,FRAMES,2,1.f);
    for (int i=0;i<FRAMES*2;i++) assert(fabsf((c[i]-123.f)-a[i])<.01f);
    wind_player_destroy(&whole);wind_player_destroy(&split);wind_player_destroy(&additive);wind_player_destroy(&mono_player);
}

static void replay_checks(void) {
    WindPlayer original,reference;float a[64]={0},b[64]={0};WindVoice v[10];
    setup(&original);setup(&reference);
    wind_player_render(&original,a,29,2,1.f);
    wind_player_render(&reference,b,29,2,1.f);
    WindPlayer replay=original;assert(wind_player_create(&replay,RATE));
    voices(v,1);wind_player_reset(&replay);wind_player_set(&replay,clips,v);
    float tmp[12]={0};wind_player_render(&replay,tmp,6,2,1.f);
    wind_player_destroy(&replay);
    wind_player_render(&original,a,32,2,1.f);wind_player_render(&reference,b,32,2,1.f);
    for (int i=0;i<64;i++) assert(fabsf(a[i]-b[i])<.01f);
    wind_player_destroy(&original);wind_player_destroy(&reference);
}

static void stop_check(void) {
    WindPlayer p;WindVoice v[10];float out[64]={0};setup(&p);
    voices(v,0);wind_player_set(&p,clips,v);wind_player_render(&p,out,32,2,1.f);
    for (int i=0;i<64;i++) assert(out[i]==0.f);
    wind_player_destroy(&p);
}

static void invalid(void) {
    WindPlayer p;float a[8]={0};assert(!wind_player_create(&p,0));
    wind_player_render(&p,a,4,2,1);wind_player_destroy(&p);
    setup(&p);wind_player_render(&p,a,4,2,NAN);wind_player_render(&p,a,2,4,1);
    wind_player_set(&p,NULL,NULL);wind_player_render(&p,a,4,2,1);
    for(int i=0;i<8;i++)assert(a[i]==0);
    wind_player_destroy(&p);
}
int main(void) { samples();invalid();pan_checks();group_checks();render_checks();replay_checks();stop_check();puts("wind voice tests passed");return 0; }
