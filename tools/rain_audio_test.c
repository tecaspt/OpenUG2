#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "rain_audio.h"
#include <stdlib.h>
#include <string.h>

static int synthetic(RainAudio *a,uint32_t rate) {
    if (!a) return 0;
    memset(a,0,sizeof *a);
    if (!rate) return 0;
    for (int k=0;k<2;k++) {
        enum { FRAMES=256 };
        int16_t *pcm=malloc(FRAMES*sizeof *pcm);
        if (!pcm) goto fail;
        for (int i=0;i<FRAMES;i++) pcm[i]=(int16_t)(4000+(i*71+k*997)%9000);
        if (!sfx_clip_from_pcm(&a->clip[k],pcm,FRAMES,22050)) {
            free(pcm);
            goto fail;
        }
    }
    for (int i=0;i<4;i++) {
        if (!sfx_note_create(&a->note[i],rate)) goto fail;
        a->voice.bank.sample[i]=i/2;
        a->voice.bank.sample_gain[i]=1.f;
        a->voice.bank.pitch[i]=4096;
    }
    for (int i=0;i<2;i++) {
        SfxCurve *e=&a->voice.bank.envelope[i];
        e->count=3;
        e->segment[0]=(SfxSegment){20.f,32767.f};
        e->segment[1]=(SfxSegment){1000000000.f,32767.f};
        e->segment[2]=(SfxSegment){100.f,0.f};
        a->voice.bank.release[i]=2;
        a->voice.period[i]=i?160:80;
        a->voice.width[i]=i?20:10;
    }
    a->voice.pitch=4096;
    a->voice.offset=100;
    a->voice.rise=200;
    a->voice.pan=1000;
    a->voice.cabin=32767;
    a->voice.scale=1.f/32767.f;
    a->voice.tail_ms=200;
    a->rate=rate;
    return 1;
fail:
    rain_audio_destroy(a);
    return 0;
}

static void equality(RainAudio *a,int frames) {
    RainAudio split=*a,mono=*a;
    assert(rain_audio_replay(&split,a->rate) && rain_audio_replay(&mono,a->rate));
    for (int i=0;i<4;i++) {
        assert(a->note[i].player!=split.note[i].player);
        for (int j=0;j<i;j++) assert(a->note[j].player!=a->note[i].player);
    }
    for (int i=0;i<2;i++) assert(a->clip[i].pcm==split.clip[i].pcm);
    size_t bytes=(size_t)frames*2*sizeof(float);
    float *whole=calloc(1,bytes),*pieces=calloc(1,bytes),*single=calloc(frames,sizeof *single);
    assert(whole && pieces && single);
    rain_audio_play(a,1,2177);
    rain_audio_play(&split,1,2177);
    rain_audio_play(&mono,1,2177);
    rain_audio_render(a,whole,frames,2,.75f);
    rain_audio_render(&mono,single,frames,1,.75f);
    for (int pos=0;pos<frames;) {
        int n=(pos*37)%1203+1;
        if (n>frames-pos) n=frames-pos;
        rain_audio_render(&split,pieces+2*pos,n,2,.75f);
        pos+=n;
    }
    assert(!memcmp(whole,pieces,bytes) && a->phase==split.phase);
    int stereo=0;
    for (int i=0;i<frames;i++) {
        if (fabsf(whole[2*i]-whole[2*i+1])>.1f) stereo=1;
        assert(fabsf(single[i]-(whole[2*i]+whole[2*i+1])*.5f)<.01f);
    }
    assert(stereo);
    for (int i=0;i<4;i++) {
        assert(a->note[i].clip==&a->clip[i/2] && a->note[i].handle>0);
        assert(a->note[i].node==split.note[i].node && a->note[i].node>0);
    }
    rain_audio_destroy(&split);
    rain_audio_destroy(&mono);
    rain_audio_reset(a);
    memset(pieces,0,bytes);
    rain_audio_play(a,1,2177);
    rain_audio_render(a,pieces,frames,2,.75f);
    assert(!memcmp(whole,pieces,bytes));
    free(whole); free(pieces); free(single);
}

static void camera_and_tail(void) {
    RainAudio a={0};
    assert(synthetic(&a,10000));
    float buf[4000]={0};
    rain_audio_play(&a,0,0);
    rain_audio_render(&a,buf,400,2,1);
    int handle=a.note[2].handle;
    assert(!a.note[0].handle && handle && !a.note[2].node);
    for (int i=0;i<800;i++) assert(!buf[i]);
    rain_audio_play(&a,1,16000);
    rain_audio_render(&a,buf,400,2,1);
    assert(a.note[0].handle && a.note[0].node==16000);
    assert(a.note[0].level==(16000/256)/127.f);
    assert(a.note[2].handle==handle && a.note[2].level==16000/32767.f);
    rain_audio_play(&a,0,13000);
    rain_audio_render(&a,buf,200,2,1);
    assert(!a.note[0].handle && !a.note[1].handle && a.note[2].handle==handle);
    rain_audio_stop(&a);
    rain_audio_play(&a,1,24000);
    assert(!a.mounted && a.level==13000);
    rain_audio_render(&a,buf,2000,2,1);
    assert(a.running && a.stop && a.graph.remaining==0);
    rain_audio_render(&a,buf,1,2,1);
    assert(!a.running && !a.phase && !a.stop);
    for (int i=0;i<4;i++) assert(!a.note[i].handle);
    rain_audio_play(&a,0,16000);
    rain_audio_render(&a,buf,400,2,1);
    assert(a.note[2].handle && a.note[2].handle!=handle && a.note[2].node==16000);
    rain_audio_destroy(&a);
}

/* Start a single audible side at half a source frame per sample.
 * The loop must advance through one silent tick, then interpolate
 * from the last sample to the first at output frame 1535. */
static void zero_level_wrap(void) {
    RainAudio a={0};
    assert(synthetic(&a,44100));
    a.voice.rise=a.voice.width[0]=0;
    a.voice.bank.sample_gain[3]=0;
    float buf[1537]={0};
    rain_audio_play(&a,0,0);
    rain_audio_render(&a,buf,882,1,1);
    rain_audio_play(&a,0,32767);
    rain_audio_render(&a,buf+882,655,1,1);
    const int16_t *p=a.clip[1].pcm;
    float scale=.5f*(a.note[2].left+a.note[2].right);
    assert(buf[1534]==p[255]*scale);
    assert(buf[1535]==((p[255]+p[0]+1)/2)*scale);
    assert(buf[1536]==p[0]*scale);
    rain_audio_destroy(&a);
}

static void muted_cursor(void) {
    RainAudio live={0};
    assert(synthetic(&live,44117));
    rain_audio_play(&live,1,25000);
    float muted[4096]={0},reference[4096]={0};
    rain_audio_render(&live,muted,2048,2,0);
    for (int i=0;i<4096;i++) assert(!muted[i]);
    uint64_t phase=live.phase;
    RainAudio replay=live;
    assert(rain_audio_replay(&replay,44117));
    rain_audio_play(&replay,1,25000);
    rain_audio_render(&replay,reference,2048,2,1);
    assert(reference[4094]!=0 && replay.phase==phase);
    memset(reference,0,sizeof reference);
    rain_audio_render(&replay,reference,2048,2,1);
    rain_audio_destroy(&replay);
    assert(live.phase==phase);
    rain_audio_render(&live,muted,2048,2,1);
    assert(!memcmp(muted,reference,sizeof muted));
    replay=live;
    assert(!rain_audio_replay(&replay,0));
    rain_audio_destroy(&replay);
    rain_audio_render(&live,muted,1,2,1);
    rain_audio_destroy(&live);
}

static void installed(const char *root) {
    char path[1024];
    int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/FX_Rain_MB.abk",root);
    assert(n>0 && (size_t)n<sizeof path);
    SfxBank b={0};
    RainAudio a={0};
    assert(sfx_bank_open_file(&b,path));
    RainVoice v;
    assert(rain_voice_parse(&b,&v));
    SfxSample *s=&b.samples[v.bank.sample[2]];
    s->loop_start=1;
    assert(!rain_audio_create(&a,&b,44117) && !a.clip[0].pcm);
    s->loop_start=0; s->loop_end--;
    assert(!rain_audio_create(&a,&b,44117) && !a.clip[0].pcm);
    s->loop_end++;
    assert(rain_audio_create(&a,&b,44117));
    sfx_bank_close(&b);
    assert(a.clip[0].pcm!=a.clip[1].pcm);
    assert(a.clip[0].frames==43285 && a.clip[0].rate==24000);
    assert(a.clip[1].frames==88079 && a.clip[1].rate==32000);
    equality(&a,44117*4);
    /* The main attack is still rising at four seconds. Check the
     * measured steady levels after all of its segments complete. */
    assert(a.note[2].node>0 && a.note[2].node<2177);
    float buf[2048]={0};
    for (int j=0;j<44117*4;j+=1024) {
        int k=44117*4-j;
        rain_audio_render(&a,buf,k>1024?1024:k,2,1);
    }
    assert(a.note[2].node==2177 && a.note[0].node==1329);
    rain_audio_stop(&a);
    for (int i=0;i<8;i++) {
        for (int j=0;j<44117;j+=1024) {
            int k=44117-j;
            rain_audio_render(&a,buf,k>1024?1024:k,2,1);
        }
    }
    assert(a.running && a.graph.remaining==0);
    rain_audio_render(&a,buf,1,2,1);
    assert(!a.running);
    rain_audio_destroy(&a);
}

int main(void) {
    RainAudio a={0};
    SfxBank missing={0};
    assert(!rain_audio_create(&a,&missing,44100));
    assert(!rain_audio_create(&a,NULL,0));
    rain_audio_destroy(&a);
    assert(synthetic(&a,44117));
    rain_audio_play(&a,0,-1);
    rain_audio_play(&a,1,32768);
    assert(!a.running);
    rain_audio_play(&a,0,3200);
    float sentry=123;
    rain_audio_render(&a,&sentry,1,1,NAN);
    rain_audio_render(&a,&sentry,1,3,1);
    rain_audio_render(&a,&sentry,0,1,1);
    assert(sentry==123 && a.phase==a.rate);
    rain_audio_reset(&a);
    equality(&a,23000);
    rain_audio_destroy(&a);
    camera_and_tail();
    muted_cursor();
    zero_level_wrap();
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) installed(root);
    puts("rain audio passed");
    return 0;
}
