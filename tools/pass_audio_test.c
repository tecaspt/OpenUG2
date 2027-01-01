#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pass_audio.h"

static int16_t pcm[3][64];
static SfgEvent events[STITCH_PASS_COUNT];
static PassAudio audio;
static PassSlot slots[TRS_VOICES];

static void setup(void) {
    memset(&audio,0,sizeof audio);
    memset(events,0,sizeof events);
    memset(slots,0,sizeof slots);
    audio.rate=1000;
    audio.phase=audio.rate;
    audio.seed=1;
    audio.events=events;
    for (int i=0;i<3;i++) {
        for (int j=0;j<64;j++) pcm[i][j]=12000;
        audio.clip[i]=(SfxClip){pcm[i],64,1000};
        audio.bank.sample_gain[i]=1;
    }
    SfgEvent *e=&events[0];
    e->valid=1;e->volume=32767;e->count=3;
    for (int i=0;i<3;i++) {
        e->layer[i]=(SfgLayer){.sample=(uint8_t)i,.bank=1,.gain=32767,.pitch=4096,
                              .delay=(uint16_t)(i==0?0:i==1?20:467),
                              .gain_variance=0,.pitch_variance=0,.flags={5,1}};
        assert(sfx_note_create(&audio.note[0][i],audio.rate));
        assert(sfx_note_create(&audio.note[1][i],audio.rate));
    }
    slots[0]=(PassSlot){.started=3,.event=9};
    pass_audio_update(&audio,slots);
    slots[0].level=32767;
}

static void cleanup(void) {
    for (int i=0;i<TRS_VOICES;i++)
        for (int j=0;j<STITCH_PASS_LAYERS;j++) sfx_note_destroy(&audio.note[i][j]);
    memset(&audio,0,sizeof audio);
}

static void delayed_layers(void) {
    setup();
    float out[1200]={0};
    pass_audio_render(&audio,slots,out,600,2,1);
    assert(out[0]!=0 && out[0]==out[1]);
    assert(out[2*20]==out[2*19]*2);
    assert(out[2*479]==0 && out[2*480]!=0);
    cleanup();
}

static void silent_wait_and_finish(void) {
    setup();
    slots[0].level=0;
    float out[1200]={0};
    pass_audio_render(&audio,slots,out,1,2,1);
    assert(audio.graph[0].playing&1);
    assert(audio.note[0][0].handle!=0 && sfx_active(audio.note[0][0].player,audio.note[0][0].handle));
    pass_audio_render(&audio,slots,out+2,199,2,1);
    assert(audio.graph[0].finished==0 && audio.graph[0].playing==0);
    assert(!sfx_active(audio.note[0][0].player,audio.note[0][0].handle));
    pass_audio_render(&audio,slots,out+400,400,2,1);
    assert(audio.graph[0].finished==1);
    for (int i=0;i<1200;i++) assert(out[i]==0);
    int stale=audio.note[0][0].handle;
    pass_audio_tick(&audio,slots);
    assert(audio.note[0][0].handle==stale);
    assert(slots[0].event==9);
    for (int i=0;i<3;i++) assert(audio.note[0][i].handle!=0);
    pass_audio_update(&audio,slots);
    assert(slots[0].event==0 && audio.graph[0].event==0);
    cleanup();
}

static void cancellation_and_slots(void) {
    setup();
    events[1]=events[0];
    slots[0].pan=0xc000;
    slots[1]=(PassSlot){.started=4,.event=10,.level=32767,.pan=0x4000};
    pass_audio_update(&audio,slots);
    float out[128]={0};
    pass_audio_render(&audio,slots,out,40,2,1);
    assert(audio.graph[0].playing&1);
    assert(audio.graph[1].playing&1);
    pass_detach(&slots[0]);
    pass_audio_update(&audio,slots);
    assert(audio.graph[0].event==0 && audio.graph[0].playing==0);
    assert(!sfx_active(audio.note[0][0].player,audio.note[0][0].handle));
    assert(audio.graph[1].event==10 && (audio.graph[1].playing&1));
    memset(out,0,sizeof out);
    pass_audio_render(&audio,slots,out,20,2,1);
    assert(out[0]==0 && out[1]!=0);
    float tail[1000]={0};
    pass_audio_render(&audio,slots,tail,500,2,1);
    assert(tail[420*2]==0 && tail[420*2+1]!=0);
    assert(!audio.note[0][2].handle);
    cleanup();
}

static void reset_and_split_callbacks(void) {
    setup();
    float whole[400]={0},split[400]={0};
    pass_audio_render(&audio,slots,whole,200,2,1);
    pass_audio_reset(&audio);
    slots[0]=(PassSlot){.started=3,.event=9,.level=32767};
    pass_audio_update(&audio,slots);
    pass_audio_render(&audio,slots,split,73,2,1);
    pass_audio_render(&audio,slots,split+146,127,2,1);
    for (int i=0;i<400;i++) assert(fabsf(whole[i]-split[i])<1e-4f);
    cleanup();
}

/* Run all installed events in groups of six. Bank progress and PCM must
 * agree for full graph periods and an irregular callback split. */
static void installed(const char *root) {
    char path[1024];
    int n=snprintf(path,sizeof path,"%s/GLOBAL/InGameCommon.bun",root);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *f=fopen(path,"rb"); assert(f);
    SfgEvent e[STITCH_PASS_COUNT];
    assert(stitch_read(f,NULL,e)==STITCH_PASSES);
    fclose(f);
    n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/MB_Stitch_Whoosh.abk",root);
    assert(n>0 && (size_t)n<sizeof path);
    SfxBank b; assert(sfx_bank_open_file(&b,path));
    PassAudio a,other;
    assert(!pass_audio_create(&a,&b,NULL,44100));
    assert(!pass_audio_create(&a,&b,e,0));
    e[17].valid=0;
    assert(!pass_audio_create(&a,&b,e,44100));
    pass_audio_destroy(&a);
    e[17].valid=1;
    assert(pass_audio_create(&a,&b,e,44100) && pass_audio_create(&other,&b,e,44100));
    sfx_bank_close(&b);
    for (int i=0;i<PASS_SAMPLES;i++) assert(!!a.clip[i].pcm==(i<10));
    enum { period=882 };
    int opened=0;
    for (int first=0;first<STITCH_PASS_COUNT;first+=TRS_VOICES) {
        PassSlot v[TRS_VOICES]={0},w[TRS_VOICES]={0};
        unsigned seen[TRS_VOICES]={0};
        for (int i=0;i<TRS_VOICES;i++)
            v[i]=w[i]=(PassSlot){.started=4.+first,.event=STITCH_PASS_FIRST+first+i,.level=19000,.pan=(uint16_t)(i*9700)};
        pass_audio_update(&a,v);
        pass_audio_update(&other,w);
        double energy=0;
        for (int t=0;t<150;t++) {
            float x[period*2]={0},y[period*2]={0};
            pass_audio_render(&a,v,x,period,2,1);
            pass_audio_render(&other,w,y,159,2,1);
            pass_audio_render(&other,w,y+318,period-159,2,1);
            assert(!memcmp(x,y,sizeof x));
            for (int k=0;k<period*2;k++) energy+=(double)x[k]*x[k];
            for (int i=0;i<TRS_VOICES;i++) {
                const PassGraph *g=&a.graph[i];
                const SfgEvent *event=&e[first+i];
                for (int j=0;j<event->count;j++) {
                    const SfgLayer *l=&event->layer[j];
                    unsigned bit=1u<<j;
                    if ((seen[i]&bit) || !(g->playing&bit)) continue;
                    assert(t==(l->delay+19)/20);
                    assert(g->gain[j]<=l->gain && (l->gain_variance ? l->gain-g->gain[j]<l->gain_variance : l->gain==g->gain[j]));
                    assert(g->pitch[j]<=l->pitch && l->pitch-g->pitch[j]<-l->pitch_variance);
                    assert(a.note[i][j].clip==&a.clip[l->sample]);
                    assert(a.note[i][j].node==(v[i].level*g->gain[j])>>15);
                    seen[i]|=bit;
                    opened++;
                }
            }
            pass_audio_update(&a,v);
            pass_audio_update(&other,w);
        }
        assert(energy>0 && isfinite(energy));
        for (int i=0;i<TRS_VOICES;i++) {
            assert(seen[i]==(1u<<e[first+i].count)-1);
            assert(!v[i].event && !w[i].event && !a.graph[i].event);
        }
    }
    assert(opened==62);
    pass_audio_destroy(&a);
    pass_audio_destroy(&other);
    puts("18 passing events, 62 scheduled onsets and six concurrent sources verified");
}

int main(void) {
    delayed_layers();
    silent_wait_and_finish();
    cancellation_and_slots();
    reset_and_split_callbacks();
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) installed(root);
    else puts("installed pass audio: SKIP (OPENUG2_DATA unset)");
    puts("pass audio tests passed");
    return 0;
}
