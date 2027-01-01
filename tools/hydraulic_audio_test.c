#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "hydraulic_audio.h"

enum { BLOCK=882 };
static int count(const HydraulicAudio *a,int released) {
    int n=0;
    for (int i=0;i<HYD_INSTANCES;i++)
        n+=a->motion[i].graph.direction && a->motion[i].graph.released==released;
    return n;
}
static double block(HydraulicAudio *a,float gain) {
    float out[2*BLOCK]={0};
    hydraulic_audio_render(a,out,BLOCK,2,gain);
    double sum=0;
    for (int i=0;i<BLOCK;i++) {
        assert(isfinite(out[i*2]) && out[i*2]==out[i*2+1]);
        sum+=fabs(out[i*2]);
    }
    return sum;
}
static void motion(HydraulicAudio *a) {
    const int up[4]={2,2,0,0},down[4]={3,3,0,0},rest[4]={0};
    assert(!block(a,1));
    hydraulic_audio_update(a,up,0,5481);
    assert(count(a,0)==1 && !count(a,1));
    assert(block(a,1)>0);
    HydMovement *first=&a->motion[0];
    assert(first->graph.direction==1 && first->corner==0);
    assert(first->note[HYD_START].clip==&a->clip[2] && first->note[HYD_TRAVEL].clip==&a->clip[0]);
    assert(first->note[HYD_START].player==first->note[HYD_TRAVEL].player);
    assert(!first->note[HYD_STOP].clip);
    int loop=first->note[HYD_TRAVEL].handle;
    for (int i=0;i<55;i++) {
        hydraulic_audio_update(a,up,0,5481);
        assert(block(a,1)>0);
    }
    assert(first->note[HYD_TRAVEL].handle==loop);
    assert(!sfx_active(first->note[0].player,first->note[HYD_START].handle));
    hydraulic_audio_update(a,down,0,3000);
    assert(count(a,1)==1 && count(a,0)==1 && first->level==5481);
    assert(block(a,1)>0);
    assert(first->note[HYD_STOP].clip==&a->clip[1]);
    assert(first->note[HYD_TRAVEL].handle==loop);
    HydMovement *second=&a->motion[1];
    assert(second->level==3000 && second->note[HYD_TRAVEL].clip==&a->clip[3]);
    assert(second->note[HYD_START].clip==&a->clip[2]);
    assert(block(a,1)>0 && block(a,1)>0);
    assert(!first->note[HYD_TRAVEL].handle);
    assert(sfx_active(first->note[0].player,first->note[HYD_STOP].handle));
    hydraulic_audio_update(a,rest,0,5481);
    assert(count(a,1)==2 && count(a,0)==0);
    double tail=0;
    for (int i=0;i<50;i++) tail+=block(a,1);
    assert(tail>0 && !count(a,1) && !block(a,1));
    hydraulic_audio_reset(a);
}
static void bounce_and_mute(HydraulicAudio *a) {
    const int level[4]={1,1,1,1},up[4]={0,0,2,2},rest[4]={0};
    hydraulic_audio_update(a,level,15,5481);
    assert(a->bouncing && block(a,1)>0);
    int handle=a->bounce.handle;
    for (int j=0;j<20;j++) {
        hydraulic_audio_update(a,level,15,5481);
        assert(a->bounce.handle==handle && !count(a,0));
        if (j<8) assert(!block(a,0));
        else assert(block(a,1)>0);
    }
    for (int i=0;i<20;i++) block(a,1);
    assert(!a->bouncing && !block(a,1));
    hydraulic_audio_update(a,up,3,5481);
    /* The two front stops take priority over the rear extension. */
    assert(a->bouncing && !count(a,0) && block(a,1)>0 && a->bounce.handle!=handle);
    hydraulic_audio_update(a,up,3,5481);
    assert(!count(a,0));
    hydraulic_audio_update(a,up,3,5481);
    assert(count(a,0)==1 && a->bouncing && block(a,1)>0);
    hydraulic_audio_reset(a);
    assert(!a->bouncing && !a->triggers.attached && !block(a,1));
    hydraulic_audio_update(a,up,1,0);
    assert(count(a,0)==1 && a->bouncing);
    for (int j=0;j<55;j++) assert(!block(a,1));
    assert(!a->bouncing && !count(a,0));
    hydraulic_audio_update(a,up,0,5481);
    assert(!count(a,0) && !block(a,1));
    hydraulic_audio_update(a,rest,0,5481);
    hydraulic_audio_update(a,up,0,5481);
    assert(block(a,1)>0);
    hydraulic_audio_reset(a);
}
static void split_blocks(HydraulicAudio *a,HydraulicAudio *b,int rate) {
    int moving[4]={0};int peak=0;
    for (int tick=0;tick<156;tick++) {
        /* One reversal per simulation tick stresses independent tails. */
        int frames=rate/60;
        moving[0]=tick<100?2+(tick&1):0;
        int level=tick==20?0:5481;
        hydraulic_audio_update(a,moving,tick==11?7:0,level);
        hydraulic_audio_update(b,moving,tick==11?7:0,level);
        float x[2*BLOCK]={0},y[2*BLOCK]={0};int cut=1+(tick*131)%(frames-1);
        hydraulic_audio_render(a,x,frames,2,1);
        hydraulic_audio_render(b,y,cut,2,1);
        hydraulic_audio_render(b,y+2*cut,frames-cut,2,1);
        assert(!memcmp(x,y,2*frames*sizeof(float)) && a->phase==b->phase);
        assert(count(a,0)==(tick<100) && a->seed==b->seed);
        if (count(a,1)>peak) peak=count(a,1);
    }
    assert(peak>32 && peak<HYD_INSTANCES-1 && !count(a,1) && !a->bouncing);
}
static void installed(const char *root) {
    char path[1024];SfxBank bank;
    int k=snprintf(path,sizeof path,"%s/SOUND/NOS/Hydraulics_00_MB.abk",root);
    assert(k>0 && (size_t)k<sizeof path && sfx_bank_open_file(&bank,path));
    HydraulicAudio a,b;
    assert(!hydraulic_audio_create(&a,&bank,0) && !hydraulic_audio_create(NULL,&bank,44100));
    for (int rate=44100;rate<=48000;rate+=3900) {
        assert(hydraulic_audio_create(&a,&bank,rate) && hydraulic_audio_create(&b,&bank,rate));
        if (rate==44100) { motion(&a);bounce_and_mute(&a);b.seed=a.seed; }
        split_blocks(&a,&b,rate);
        hydraulic_audio_destroy(&a);hydraulic_audio_destroy(&b);
        assert(!a.rate && !b.rate);
    }
    sfx_bank_close(&bank);
}
int main(void) {
    HydraulicAudio a={0};
    assert(!hydraulic_audio_create(&a,NULL,44100));
    hydraulic_audio_reset(&a);hydraulic_audio_destroy(&a);
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) installed(root);
    else puts("installed hydraulic audio: SKIP (OPENUG2_DATA unset)");
    puts("hydraulic audio tests passed");return 0;
}
