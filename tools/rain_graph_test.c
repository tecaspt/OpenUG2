#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "rain_graph.h"

static RainVoice voice(void) {
    RainVoice v={0};
    v.bank.pitch[0]=100; v.bank.pan[0]=20;
    v.bank.pitch[1]=200; v.bank.pan[1]=-30;
    v.period[0]=80; v.period[1]=160;
    v.width[0]=10; v.width[1]=20;
    v.pitch=1000; v.offset=100; v.rise=200; v.pan=40;
    v.cabin=16384; v.scale=1.f/v.cabin; v.tail_ms=40;
    for(int i=0;i<2;i++) {
        v.bank.envelope[i].count=3;
        v.bank.envelope[i].segment[0]=(SfxSegment){20,32767};
        v.bank.envelope[i].segment[1]=(SfxSegment){1000,32767};
        v.bank.envelope[i].segment[2]=(SfxSegment){40,0};
        v.bank.release[i]=2;
    }
    return v;
}

static void start_and_cabin(void) {
    RainVoice v=voice(); RainGraph s={0}; RainRequest out[4];
    assert(rain_graph_tick(&s,&v,0,16384,10,0,out));
    assert(!out[0].gate && !out[1].gate && out[2].gate && out[3].gate);
    assert(out[2].pitch==1200 && out[2].pan==50 && !out[2].level);
    assert(out[3].pitch==1300 && out[3].pan==-50 && !out[3].level);
    assert(rain_graph_tick(&s,&v,1,16384,10,0,out));
    assert(!out[0].gate && !out[1].gate && out[2].level==16384);
    assert(rain_graph_tick(&s,&v,1,16384,10,0,out));
    assert(out[0].gate && out[1].gate && out[0].level==8192 && out[1].level==8192);
    assert(out[0].pitch==v.bank.pitch[0] && out[1].pan==v.bank.pan[1]);
    assert(rain_graph_tick(&s,&v,0,16384,10,0,out));
    assert(!out[0].gate && !out[1].gate && out[2].gate && out[3].gate);
    assert(rain_graph_tick(&s,&v,1,16384,32767,0,out));
    assert(!out[0].gate && out[2].pan==32767 && out[3].pan==-32767);
}

static void phases(void) {
    RainVoice v=voice(); RainGraph s={0}; RainRequest out[4];
    const int p2[4]={1000,990,1000,1010};
    const int p3[4]={1100,1086,1080,1086};
    for(int i=0;i<4;i++) {
        assert(rain_graph_tick(&s,&v,0,0,0,0,out));
        assert(out[2].pitch==p2[i] && out[3].pitch==p3[i]);
    }
}

static void levels_and_stop(void) {
    RainVoice v=voice(); RainGraph s={0}; RainRequest out[4];
    assert(rain_graph_tick(&s,&v,0,16000,0,0,out));
    assert(!out[2].level);
    assert(rain_graph_tick(&s,&v,0,16000,0,0,out));
    assert(out[2].level==16000);
    assert(rain_graph_tick(&s,&v,0,16000,0,1,out) && out[2].level==16000);
    assert(rain_graph_tick(&s,&v,0,16000,0,0,out) && out[2].level==8000);
    assert(!rain_graph_tick(&s,&v,0,16000,0,0,out));
    for(int i=0;i<4;i++) assert(!out[i].gate && !out[i].level);
    assert(!rain_graph_tick(&s,&v,0,16000,0,1,out));
}

static void installed(const char *root) {
    char path[1024];
    int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/FX_Rain_MB.abk",root);
    assert(n>0 && (size_t)n<sizeof path);
    SfxBank b={0}; RainVoice v; RainGraph s={0}; RainRequest out[4];
    assert(sfx_bank_open_file(&b,path) && rain_voice_parse(&b,&v));
    sfx_bank_close(&b);
    /* The camera controls from the stationary Circuit observation. */
    for(int i=0;i<500;i++) assert(rain_graph_tick(&s,&v,0,1831,7000,0,out));
    assert(!out[0].gate && out[2].level==1831 && out[3].level==1831);
    assert(out[2].pan==19192 && out[3].pan==-19192);
    for(int i=0;i<10;i++) assert(rain_graph_tick(&s,&v,1,2177,7000,0,out));
    assert(out[0].level==1329 && out[1].level==1329);
    assert(out[2].level==2177 && out[3].level==2177);
    int ms=0;
    while(rain_graph_tick(&s,&v,0,1831,7000,1,out)) {
        ms+=SFX_GRAPH_MS;
        assert(ms<=v.tail_ms && !out[1].gate && out[3].gate);
    }
    assert(ms==v.tail_ms);
}
int main(void) {
    start_and_cabin(); phases(); levels_and_stop();
    const char *root=getenv("OPENUG2_DATA");
    if(root && *root) installed(root);
    puts("rain graph passed");
    return 0;
}
