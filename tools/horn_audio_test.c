#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "horn_audio.h"

enum { LONG_RUN=44100+17 };
static float whole[LONG_RUN*2],split[LONG_RUN*2];

static void tone(HornAudio *a,int rate) {
    memset(a,0,sizeof *a);
    a->phase=a->rate=(uint32_t)rate;
    a->envelopes.gate=166;
    for (int i=0;i<4;i++) a->envelopes.curve[i]=(HornCurve){2,0,{{1,32767},{10000,32767}}};
    for (int i=0;i<3;i++) {
        int16_t *pcm=malloc(128*sizeof *pcm);
        assert(pcm);
        for (int j=0;j<128;j++) pcm[j]=(int16_t)(1000*(i+1)+j);
        assert(sfx_clip_from_pcm(&a->clip[i],pcm,128,28000));
        a->bank.sample_gain[i]=1;
    }
    for (int i=0;i<TRS_VOICES;i++) assert(sfx_note_create(&a->player[i],rate));
}

static void schedule(void) {
    HornAudio a;
    tone(&a,44100);
    HornRequest input[TRS_VOICES]={{1,5,32767,4096,16384}};
    /* A fixed local seed selects the envelope branch on the first draw. */
    a.chooser.random=1000;
    horn_audio_render(&a,input,whole,882,2,1);
    assert(a.graph[0].pick>1 && a.graph[0].node==0 && !a.player[0].handle);
    for (int i=0;i<882*2;i++) assert(whole[i]==0);
    uint32_t first=a.chooser.random;
    horn_audio_render(&a,input,whole,1,2,1);
    assert(!whole[0] && whole[1]==1000 && a.player[0].handle);
    assert(a.chooser.random==first && a.graph[0].node==32767);
    int h=a.player[0].handle;
    input[0].level=0;
    horn_audio_render(&a,input,whole,881,2,1);
    assert(a.player[0].handle==h);
    horn_audio_render(&a,input,whole,1,2,1);
    assert(!a.player[0].handle && a.graph[0].patch==5 && a.chooser.random==first);
    input[0].level=32767;
    horn_audio_render(&a,input,whole,882,2,1);
    assert(a.player[0].handle && a.player[0].handle!=h && a.chooser.random==first);
    input[0].started=8;
    horn_audio_render(&a,input,whole,882,2,1);
    assert(a.chooser.random!=first && a.graph[0].envelope.stage==0);
    input[0].patch=4;
    horn_audio_render(&a,input,whole,882,2,1);
    assert(!a.player[0].handle && !a.graph[0].patch);
    horn_audio_reset(&a);
    assert(a.phase==a.rate);
    horn_audio_destroy(&a);
    assert(!a.player[0].player && !a.clip[0].pcm && !a.rate);
    horn_audio_destroy(&a);
}

static void compare(HornAudio *a,HornAudio *b) {
    HornRequest input[TRS_VOICES];
    for (int i=0;i<TRS_VOICES;i++)
        input[i]=(HornRequest){1+i,5+i%3,9000+2000*i,3456+193*i,(uint16_t)(13000*i)};
    memset(whole,0,sizeof whole);
    memset(split,0,sizeof split);
    horn_audio_render(a,input,whole,LONG_RUN,2,.75f);
    for (int i=0;i<LONG_RUN;) {
        int n=(i*41+73)%997+1;
        if (n>LONG_RUN-i) n=LONG_RUN-i;
        horn_audio_render(b,input,split+2*i,n,2,.75f);
        i+=n;
    }
    assert(a->phase==b->phase && a->chooser.random==b->chooser.random);
    if (a->rate==LONG_RUN) {
        /* A second at a fractional 882.34 frames per tick spans the
         * initial step, the segment transition and 48 held steps. */
        assert(a->phase==a->rate && a->graph[0].envelope.remaining==10000-48*20);
    }
    assert(!memcmp(whole,split,sizeof whole));
    double energy[2]={0};
    for (int i=0;i<LONG_RUN*2;i++) {
        assert(isfinite(whole[i]));
        energy[i&1]+=fabsf(whole[i]);
    }
    assert(energy[0]>0 && energy[1]>0);
    for (int i=0;i<TRS_VOICES;i++) {
        assert(a->player[i].handle && b->player[i].handle);
        assert(a->graph[i].patch==input[i].patch && a->graph[i].node==b->graph[i].node);
    }
    horn_audio_reset(a);
    for (int i=0;i<TRS_VOICES;i++) assert(!a->player[i].handle && !a->graph[i].patch);
    horn_audio_destroy(b);
    horn_audio_destroy(a);
}

static void installed(const char *root) {
    char path[1024];
    int k=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/ENV_COMMON_MB.abk",root);
    SfxBank bank;
    assert(k>0 && (size_t)k<sizeof path && sfx_bank_open_file(&bank,path));
    HornAudio a,b;
    assert(!horn_audio_create(&a,&bank,0));
    HornBank meta;
    assert(horn_bank_parse(&bank,&meta));
    /* Fail a later decode after an earlier clip has been allocated. */
    SfxSample *last=&bank.samples[meta.sample[2]];
    uint32_t off=last->data_off;
    last->data_off=UINT32_MAX;
    assert(!horn_audio_create(&a,&bank,44100));
    assert(!a.rate && !a.clip[0].pcm && !a.clip[1].pcm);
    last->data_off=off;
    assert(horn_audio_create(&a,&bank,44100));
    assert(horn_audio_create(&b,&bank,44100));
    sfx_bank_close(&bank);
    compare(&a,&b);
}

int main(void) {
    HornAudio a,b;
    assert(!horn_audio_create(&a,NULL,44100));
    horn_audio_destroy(&a);
    schedule();
    tone(&a,44117); tone(&b,44117);
    compare(&a,&b);
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) installed(root);
    else puts("installed horn playback skipped");
    puts("horn audio tests passed");
    return 0;
}
