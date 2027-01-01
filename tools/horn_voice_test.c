#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "horn_voice.h"

enum { RATE=44100, FRAMES=1300 };
static int16_t pcm_a[1024], pcm_b[1024];
static SfxClip a={pcm_a,1024,RATE}, b={pcm_b,1024,RATE};

static void init(void) {
    for (int i=0;i<1024;i++) {
        pcm_a[i]=16000;
        pcm_b[i]=(int16_t)(i*20-10000);
    }
}
static void close_to(float got,float want) { assert(fabsf(got-want)<1.1f); }
static void create(SfxNote *p) { assert(sfx_note_create(p,RATE)); }
static void destroy(SfxNote *p) { sfx_note_destroy(p); }

static void first_gain(void) {
    SfxNote p; float out[4]={0}; create(&p);
    horn_player_set(&p,&a,10000,166,4096,49152,.5f);
    assert(p.handle && sfx_active(p.player,p.handle));
    sfx_note_render(&p,out,1,2,1);
    close_to(out[0],16000.f*(39.f/127.f)*.5f);
    assert(out[1]==0);
    /* A later update uses the unquantized Q15 node level. */
    horn_player_set(&p,&a,20000,166,4096,49152,.5f);
    float ramp[600]={0}; sfx_note_render(&p,ramp,300,2,1);
    close_to(ramp[598],16000.f*(20000.f/32767.f)*.5f);
    destroy(&p);
}

static void threshold_and_retrigger(void) {
    SfxNote p; float out[500]={0}; create(&p);
    horn_player_set(&p,&a,166,166,4096,32768,1);
    int first=p.handle;
    assert(first && sfx_active(p.player,first));
    sfx_note_render(&p,out,1,1,1);
    assert(out[0]==0 && p.handle==first && sfx_active(p.player,first));
    horn_player_set(&p,&a,166,166,4400,1024,1);
    sfx_note_render(&p,out+1,300,1,1);
    assert(out[300]==0 && p.handle==first);
    horn_player_set(&p,&a,167,166,4400,1024,1);
    sfx_note_render(&p,out+1,300,1,1);
    assert(out[300]>0 && p.handle==first);
    horn_player_set(&p,&a,166,166,4096,32768,1);
    assert(p.level==166/32767.f);
    horn_player_set(&p,&a,165,166,4096,0,1);
    assert(!p.handle && !sfx_active(p.player,first));
    horn_player_set(&p,&a,200,166,4096,0,1);
    assert(p.handle && p.handle!=first && sfx_active(p.player,p.handle));
    horn_player_set(&p,&b,32767,166,4096,49152,1);
    memset(out,0,sizeof out);
    sfx_note_render(&p,out,100,2,1);
    assert(out[0]!=out[198]);
    horn_player_set(&p,&b,165,166,4096,49152,1);
    horn_player_set(&p,&b,32767,166,4096,49152,1);
    sfx_note_render(&p,out+200,1,2,1);
    assert(out[0]==out[200] && out[201]==0);
    destroy(&p);
}

static void pans(void) {
    const int pan[4]={16384,49152,0,32768};
    for (int k=0;k<4;k++) {
        SfxNote p; float out[2]={0}; create(&p);
        horn_player_set(&p,&a,32767,166,4096,pan[k],1);
        sfx_note_render(&p,out,1,2,1);
        if (k==0) assert(out[1]>15999 && out[0]==0);
        else if (k==1) assert(out[0]>15999 && out[1]==0);
        else close_to(out[0],out[1]);
        destroy(&p);
    }
}

static void rate_and_replacement(void) {
    SfxNote p; float out[8]={0}; create(&p);
    horn_player_set(&p,&b,32767,166,8192,49152,1);
    int old=p.handle; assert(old && sfx_active(p.player,old));
    sfx_note_render(&p,out,4,2,1);
    for (int i=0;i<4;i++) close_to(out[2*i],(float)(-10000+i*40));
    horn_player_set(&p,&a,32767,166,4096,49152,1);
    assert(p.handle && p.handle!=old && !sfx_active(p.player,old));
    memset(out,0,sizeof out); sfx_note_render(&p,out,1,2,1);
    assert(out[0]>15999 && out[1]==0);
    destroy(&p);
}

static void render_modes(void) {
    SfxNote whole,split,mono_p,add; float mono[FRAMES]={0},x[FRAMES*2]={0},y[FRAMES*2]={0};
    create(&whole);create(&split);create(&mono_p);create(&add);
    SfxNote *all[]={&whole,&split,&mono_p,&add};
    for (int i=0;i<4;i++) horn_player_set(all[i],&a,12000,166,4096,0,1);
    sfx_note_render(&whole,x,FRAMES,2,1);
    sfx_note_render(&split,y,127,2,1);sfx_note_render(&split,y+254,FRAMES-127,2,1);
    for (int i=0;i<FRAMES*2;i++) close_to(x[i],y[i]);
    sfx_note_render(&mono_p,mono,FRAMES,1,1);
    for (int i=0;i<FRAMES;i++) close_to(mono[i],(x[2*i]+x[2*i+1])*.5f);
    for (int i=0;i<FRAMES*2;i++) y[i]=123;
    sfx_note_render(&add,y,FRAMES,2,1);
    for (int i=0;i<FRAMES*2;i++) close_to(y[i]-123,x[i]);
    for (int i=0;i<4;i++) destroy(all[i]);
}

static void single_note(void) {
    SfxNote p; float out[FRAMES]={0}; create(&p);
    sfx_note_set(&p,&a,32767,4096,0,1,0);
    int handle=p.handle; assert(handle);
    sfx_note_render(&p,out,FRAMES,1,1);
    assert(!sfx_active(p.player,handle));
    sfx_note_set(&p,&a,32767,4096,0,1,0);
    assert(p.handle==handle && !sfx_active(p.player,handle));
    sfx_note_reset(&p); sfx_note_set(&p,&a,32767,4096,0,1,0);
    assert(p.handle && sfx_active(p.player,p.handle));
    destroy(&p);
}

int main(void) {
    init();first_gain();threshold_and_retrigger();pans();rate_and_replacement();render_modes();single_note();
    puts("horn voice tests passed");return 0;
}
