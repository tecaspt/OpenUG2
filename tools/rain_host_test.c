#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rain_host.h"

static void synthetic(void) {
    RainHost h={0}; RainAudio a={.rate=44100};
    RainMix map={.loaded=1}; RainMixInput in={.master=1,.effects=1,.engine=1,.zone=WIND_OPEN};
    rain_host_tick(&h,&a,&map,in,CAM_BUMPER,.001f,.25f);
    assert(!h.held && !a.running);
    in.effects=0;
    rain_host_tick(&h,&a,&map,in,CAM_BUMPER,.00101f,.25f);
    assert(h.held && a.running && a.level==0);
    rain_host_tick(&h,&a,&map,in,CAM_BUMPER,.001f,.25f);
    assert(h.held && h.stopping && a.stop && h.remaining==9.75f);
    rain_host_tick(&h,&a,&map,in,CAM_BUMPER,1.f,9.75f);
    assert(h.held && h.stopping && h.remaining==0);
    rain_audio_reset(&a); /* graph ended but the host still has a handle */
    rain_host_tick(&h,&a,&map,in,CAM_FAR,1.f,0);
    assert(h.held && !a.running);
    rain_host_tick(&h,&a,&map,in,CAM_BUMPER,1.f,.25f);
    assert(!h.held && !a.running);
    rain_host_tick(&h,&a,&map,in,CAM_BUMPER,1.f,.25f);
    assert(h.held && a.running);
    rain_host_tick(&h,&a,&map,in,CAM_CLOSE,NAN,.1f);
    assert(h.stopping && a.stop);
    rain_host_reset(&h,&a);
    assert(!h.held && !h.stopping && !a.running);
    rain_host_tick(&h,&a,&map,in,CAM_DRIVER,.1f,.02f);
    assert(!a.mounted && a.running);
    rain_host_tick(&h,&a,NULL,in,CAM_BUMPER,1.f,.25f);
    assert(!h.held && !a.running);
}
static void installed(const char *root) {
    char path[1024];
    assert(snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT.mxb",root)<(int)sizeof path);
    FILE *f=fopen(path,"rb"); assert(f && !fseek(f,0,SEEK_END));
    long len=ftell(f); assert(len>0 && !fseek(f,0,SEEK_SET));
    unsigned char *data=malloc((size_t)len); assert(data && fread(data,1,(size_t)len,f)==(size_t)len); fclose(f);
    RainMix map; assert(rain_mix_parse(data,(size_t)len,&map)); free(data);
    assert(snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/FX_Rain_MB.abk",root)<(int)sizeof path);
    SfxBank bank={0}; RainAudio a; RainHost h={0};
    assert(sfx_bank_open_file(&bank,path) && rain_audio_create(&a,&bank,44100)); sfx_bank_close(&bank);
    RainMixInput in={.master=1,.effects=1,.engine=1,.zone=WIND_OPEN};
    rain_host_tick(&h,&a,&map,in,CAM_BUMPER,1,.02f);
    assert(h.held && a.running && a.mounted && a.level==2177);
    rain_host_tick(&h,&a,&map,in,CAM_HOOD,1,.02f);
    assert(a.mounted && a.level==2177);
    rain_host_tick(&h,&a,&map,in,CAM_CLOSE,1,.02f);
    assert(!a.mounted && a.level==1831);
    float block[882*2]={0}; int audible=0;
    for(int i=0;i<20;i++) {
        memset(block,0,sizeof block);
        rain_audio_render(&a,block,882,2,1);
        for(unsigned j=0;j<sizeof block/sizeof block[0];j++) if(block[j]!=0) audible=1;
    }
    assert(audible);
    float phase=a.graph.phase[0];
    rain_host_pause(&a);
    rain_audio_render(&a,block,882,2,0);
    assert(h.held && !h.stopping && a.running && !a.level);
    assert(!a.note[2].node && a.graph.phase[0]!=phase);
    rain_host_tick(&h,&a,&map,in,CAM_FAR,.7f,.02f);
    assert(a.level==1831 && !a.mounted);
    rain_host_tick(&h,&a,&map,in,CAM_FAR,0,.02f);
    assert(h.stopping && h.held);
    for(int i=0;i<400;i++) {
        memset(block,0,sizeof block);
        rain_audio_render(&a,block,882,2,1);
        int view=i<30 ? CAM_FAR : i<70 ? CAM_BUMPER : i<200 ? CAM_HOOD : CAM_CLOSE;
        in.speed_mps=i<80 ? 0 : 14.248556f;
        rain_host_tick(&h,&a,&map,in,view,0,.02f);
        if(i==40) assert(a.stop && a.mounted && a.level==2177 && a.note[0].handle);
        if(i==160) assert(a.stop && a.mounted && a.level<2177 && a.note[0].handle);
        if(i==210) assert(a.stop && !a.mounted && a.level<1831 && !a.note[0].handle);
    }
    assert(a.running && h.held);
    rain_audio_render(&a,block,1,2,1);
    assert(!a.running && h.held);
    rain_host_tick(&h,&a,&map,in,CAM_CLOSE,0,2.1f);
    assert(!h.held);
    rain_audio_destroy(&a);
}
int main(void) {
    synthetic(); const char *root=getenv("OPENUG2_DATA");
    if(root && *root) installed(root);
    puts("rain host passed"); return 0;
}
