/* Offline parser and voice-lifetime checks against installed data. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sfx_game.c"
static void put32(unsigned char *p, unsigned x) { p[0]=x;p[1]=x>>8;p[2]=x>>16;p[3]=x>>24; }
static long long energy(const int16_t *p,int n) {
    long long v=0;for(int i=0;i<n;i++) v+=(long long)p[i]*p[i];return v;
}
static void check_early_release(void) {
    int16_t loop[512],silence[512]={0},out[512];
    for (int i=0;i<512;i++) loop[i]=12000;
    SfxGame g={0};g.rate=44100;g.mix=sfx_player_create(g.rate);assert(g.mix);
    g.nos_bus=1;SfgNitrous *v=&g.nos[0];v->loaded=1;
    v->envelope_ms=450;v->delay_ms=10000;v->pitch_ms=6000;v->pitch_base=1;
    for (int i=0;i<4;i++) { v->clip[i]=(SfxClip){i<2?silence:loop,512,44100};v->sample_gain[i]=1; }
    v->gain[0]=v->gain[1]=v->gain[2]=1;
    SfgInput in={.master=1,.nitrous_active=1};
    for (int i=0;i<8;i++) { memset(out,0,sizeof out);sfg_render(&g,&in,out,512); }
    in.nitrous_active=0;long long last=-1;
    for (int i=0;i<12;i++) {
        memset(out,0,sizeof out);sfg_render(&g,&in,out,512);
        long long now=energy(out,512);if (last>=0) assert(now<=last);last=now;
    }
    in.nitrous_active=1;memset(out,0,sizeof out);sfg_render(&g,&in,out,512);
    assert(g.burn[0].on && !g.burn[0].fading);
    in.master=0;for(int i=0;i<3;i++){memset(out,0,sizeof out);sfg_render(&g,&in,out,512);}
    assert(!energy(out,512));
    sfx_player_destroy(g.mix);
}
/* Reset only the nitrous clips, including overlapping attacks and releases. */
static void check_nitrous_reset(void) {
    int16_t pcm[4096], out[128];
    for(int i=0;i<4096;i++) pcm[i]=8000;
    SfxGame g={0};g.rate=44100;g.mix=sfx_player_create(g.rate);assert(g.mix);
    g.nos_bus=1;
    for(int b=0;b<2;b++) {
        SfgNitrous *v=&g.nos[b];v->loaded=1;
        v->envelope_ms=10;v->delay_ms=1;v->pitch_ms=10;v->pitch_base=1;
        for(int i=0;i<4;i++){v->clip[i]=(SfxClip){pcm,4096,44100};v->sample_gain[i]=1;}
        v->gain[0]=v->gain[1]=v->gain[2]=1;
    }
    SfxClip witness={pcm,4096,44100};
    int keep=sfx_play(g.mix,&witness,1,1,1);assert(keep);
    SfgInput in={.master=1,.nitrous_active=1};
    for(int i=0;i<8;i++){memset(out,0,sizeof out);sfg_render(&g,&in,out,128);}
    assert(g.burn[0].on && sfx_active(g.mix,g.burn[0].voice[0]) && sfx_active(g.mix,g.burn[0].voice[1]));
    int a=sfx_play(g.mix,&g.nos[0].clip[0],1,1,0);
    int b=sfx_play(g.mix,&g.nos[1].clip[1],1,1,0);
    assert(a && b);
    sfg_nitrous_reset(&g);
    assert(!g.burn[0].dirty && !g.burn[0].on && !g.burn[0].fading);
    assert(!sfx_active(g.mix,a) && !sfx_active(g.mix,b) && sfx_active(g.mix,keep));
    in.nitrous_active=0;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    assert(!g.burn[0].on && !g.burn[0].fading && sfx_active(g.mix,keep));
    in.nitrous_active=1;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    assert(g.burn[0].on);
    in.nitrous_active=0;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    assert(!g.burn[0].on && g.burn[0].fading); /* a normal release still fades */
    in.nitrous_active=1;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    assert(g.burn[0].on);
    in.master=0;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    assert(!g.burn[0].dirty && !g.burn[0].on && sfx_active(g.mix,keep));
    assert(!sfx_active(g.mix,g.burn[0].voice[0]) && !sfx_active(g.mix,g.burn[0].voice[1]));
    sfx_player_destroy(g.mix);
}
static void check_partition(const char *root) {
    SfxGame *a=sfg_create(root,44100),*b=sfg_create(root,44100);assert(a && b);
    enum { COUNT=32768 }; int16_t *x=calloc(COUNT,sizeof *x),*y=calloc(COUNT,sizeof *y);assert(x && y);
    SfgInput in={.master=1,.nitrous_active=1};
    for (int i=0;i<COUNT;i+=1024) { in.nitrous_active=i<16384; sfg_render(a,&in,x+i,1024); }
    for (int i=0;i<COUNT;i+=64) { in.nitrous_active=i<16384; sfg_render(b,&in,y+i,64); }
    assert(!memcmp(x,y,COUNT*sizeof *x));
    free(x);free(y);sfg_destroy(a);sfg_destroy(b);
}
int main(int argc,char **argv) {
    if (argc!=2) { fprintf(stderr,"usage: driving_sound_test DATAROOT\n"); return 2; }
    SfxGame *g=sfg_create(argv[1],44100); assert(g && g->have_road && g->have_road_map);
    assert(road_sound_type(1)==5 && road_sound_type(3)==5);
    assert(road_sound_type(2)==4 && road_sound_type(13)==4);
    assert(road_sound_type(8)==7 && road_sound_type(26)==7);
    assert(road_sound_type(9)==0 && road_sound_type(10)==0 && road_sound_type(15)==0);
    assert(road_sound_type(11)==2 && road_sound_type(12)==2 && road_sound_type(17)==2);
    assert(road_sound_type(14)==3 && road_sound_type(16)==1 && road_sound_type(25)==6);
    assert(road_sound_sample(&g->road_map,8)==g->road_map.sample[6]);
    assert(road_sound_sample(&g->road_map,26)==road_sound_sample(&g->road_map,25));
    assert(road_sound_type(-1)<0 && road_sound_type(0)<0 && road_sound_type(29)<0);
    unsigned char *copy=malloc(g->broad.file_len);assert(copy);
    size_t n=g->broad.file_len;memcpy(copy,g->broad.file,n);
    RoadSound parsed;assert(road_sound_parse(copy,n,g->broad.count,&parsed));
    size_t refs=road_u32(copy+0x34),slot=road_u32(copy+refs+32),list=road_u32(copy+slot);
    put32(copy+list+8,2);assert(road_sound_parse(copy,n,g->broad.count,&parsed) && parsed.sample[0]==1);
    put32(copy+list+8,0);assert(!road_sound_parse(copy,n,g->broad.count,&parsed));
    assert(!road_sound_parse(copy,list+5,g->broad.count,&parsed));
    put32(copy+slot,0xffffffffu);assert(!road_sound_parse(copy,n,g->broad.count,&parsed));free(copy);
    assert(g->nos[0].loaded && g->nos[1].loaded && g->nos_bus>0);
    {
        SfgNitrous invalid={0};size_t z=g->nos[0].bank.file_len;
        unsigned char *data=malloc(z);assert(data);memcpy(data,g->nos[0].bank.file,z);
        invalid.bank=g->nos[0].bank;invalid.bank.file=data;
        size_t module=pe_u32(data+0x1c),t=pe_u32(data+module+0x2c),node=t+pe_u32(data+module+0x3c);
        put32(data+node+0x14,0xffffffffu);assert(!nitrous_parse(&invalid));
        memcpy(data,g->nos[0].bank.file,z);put32(data+node+4,0xffffffffu);assert(!nitrous_parse(&invalid));
        memcpy(data,g->nos[0].bank.file,z);put32(data+t+0x54,0x7fc00000u);assert(!nitrous_parse(&invalid));
        memcpy(data,g->nos[0].bank.file,z);put32(data+t+0x1a0,0);assert(!nitrous_parse(&invalid));
        invalid.bank.file=NULL;assert(!nitrous_parse(&invalid));
        free(data);
    }
    int16_t out[1024]={0};SfgInput in={.master=1,.road_gain=1,.road=.3f,.speed=20};
    sfg_render(g,&in,out,1024);assert(sfx_active(g->mix,g->vroad));
    in.road_surface_valid=1;in.road_surface[0]=15;in.road_surface[1]=2;
    sfg_render(g,&in,out,1024);assert(!sfx_active(g->mix,g->vroad));
    assert(g->road_side_index[0]==0 && g->road_side_index[1]==4);
    in.road_surface[0]=99;sfg_render(g,&in,out,1024);assert(g->road_side_index[0]==-1);
    in.road_surface_valid=0;sfg_render(g,&in,out,1024);assert(sfx_active(g->mix,g->vroad) && !sfx_active(g->mix,g->vroad_side[0]));
    in.nitrous_active=1;sfg_render(g,&in,out,1024);assert(g->burn[0].on && g->burn[0].elapsed==1024);
    for (int i=0;i<12;i++) sfg_render(g,&in,out,1024);
    assert(sfx_active(g->mix,g->burn[0].voice[0]) && sfx_active(g->mix,g->burn[0].voice[1]));
    in.nitrous_active=0;sfg_render(g,&in,out,1024);assert(g->burn[0].fading && !g->burn[0].on);
    for (int i=0;i<40;i++) sfg_render(g,&in,out,1024);
    assert(!g->burn[0].fading && !sfx_active(g->mix,g->burn[0].voice[0]) && !sfx_active(g->mix,g->burn[0].voice[1]));
    in.nitrous_variant=1;in.nitrous_active=1;sfg_render(g,&in,out,1024);
    assert(g->burn[0].on && g->burn[0].bank==1);
    assert(sfg_replay(g,1));assert(!g->burn[0].on && !sfg_voices(g));assert(sfg_replay(g,0));
    assert(g->burn[0].on && g->burn[0].bank==1);
    /* opponents: own state each, quieter by their map and by distance, silent out of range */
    in.nitrous_active=in.nitrous_variant=0;in.road=0;for (int i=0;i<40;i++) sfg_render(g,&in,out,1024);
    assert(!g->burn[0].on && !g->burn[0].fading && g->rival_nos_bus>0 && g->rival_nos_bus<g->nos_bus);
    double power[3]={0};
    for (int turn=0;turn<3;turn++) {
        sfg_nitrous_reset(g);in.nitrous_active=turn==0;in.rival_nos[1].active=turn>0;in.rival_nos[1].gain=turn==1?1:.25f;
        for (int i=0;i<40;i++) {
            memset(out,0,sizeof out);sfg_render(g,&in,out,1024);
            for (int j=0;j<1024;j++) power[turn]+=(double)out[j]*out[j];
        }
        assert(g->burn[0].on==(turn==0) && g->burn[2].on==(turn>0) && !g->burn[1].on);
    }
    printf("nitrous power: player %.3g, opponent near %.3g, far %.3g\n",power[0],power[1],power[2]);
    assert(power[0]>power[1]*1.5 && power[1]>power[2]*4 && power[2]>0);
    in.rival_nos[1].gain=0;in.rival_nos[0].active=1;in.rival_nos[0].gain=1;in.rival_nos[0].variant=1;
    sfg_render(g,&in,out,1024);assert(!g->burn[2].on && g->burn[2].fading && g->burn[1].on && g->burn[1].bank==1);
    sfg_destroy(g);check_partition(argv[1]);check_early_release();check_nitrous_reset();puts("driving_sound_test: PASS");return 0;
}
