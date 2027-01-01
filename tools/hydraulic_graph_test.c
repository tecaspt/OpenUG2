#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "hydraulic_graph.h"

static void oscillators(void) {
    float x=0;
    for (int i=0;i<1024;i++) {
        float a=(float)i/1024,b=a+.5f;
        int y=sfx_oscillator(&a,100,700);
        assert(y==-sfx_oscillator(&b,100,700) && abs(y)<=700);
    }
    assert(sfx_oscillator(&x,80,40)==0);
    assert(sfx_oscillator(&x,80,40)==40);
    assert(sfx_oscillator(&x,80,40)==0);
    assert(sfx_oscillator(&x,80,40)==-40);
    assert(sfx_oscillator(&x,80,40)==0);
    x=.5f/1024;
    assert(sfx_oscillator(&x,3000,1000)==0);
    x=1.5f/1024;
    assert(sfx_oscillator(&x,3000,1000)==12);
    x=.25f;
    assert(sfx_oscillator(&x,0,500)==0 && x==.25f);
}
static void synthetic(void) {
    HydraulicBank b={.gate=1000};
    b.pitch=(TrsCurve){.count=2,.lo=0,.hi=30,.scale=1.f/30,.value={-12,9}};
    for (int i=0;i<5;i++) {
        float value=i==1 ? 16384.f : 100.f*(i+1);
        b.envelope[i]=(SfxCurve){1,value,{{10000,value}}};
    }
    HydraulicVoice v={.period={80,160,120},.amplitude={0,0,0},
        .ramp_ms=50,.ramp_step=4096,.ramp_target=32767,.ramp_scale=1.f/32767,
        .start={3,.25f},.stop={{1,.25f},{1,.5f}},
        .loop={{1,1.f/32768},{1,1}},.bounce={1,.5f},
        .start_pitch={4096,5000},.stop_pitch={4100,4104},.bounce_pitch={4096,5100},
        .loop_pitch={3500,3700}};
    HydraulicGraph a={0},z={0}; HydRequest req[HYD_PLAYERS];
    assert(!hydraulic_graph_begin(&a,&b,0,0,1));
    assert(!hydraulic_graph_begin(&a,&b,3,0,1));
    assert(!hydraulic_graph_begin(&a,&b,1,-1,1));
    assert(!hydraulic_graph_begin(&a,&b,1,31,1));
    assert(!hydraulic_graph_begin(&a,&b,1,1,0));
    assert(!hydraulic_graph_begin(&a,&b,1,1,3));
    assert(hydraulic_graph_begin(&a,&b,1,0,1));
    hydraulic_graph_tick(&a,&b,&v,2000,0,req);
    assert(req[HYD_START].row==2 && req[HYD_START].pitch==4084 && req[HYD_START].level==1500);
    assert(req[HYD_START].gate && !req[HYD_TRAVEL].gate && !req[HYD_STOP].gate);
    assert(req[HYD_TRAVEL].level==400 && req[HYD_TRAVEL].pitch==3588);
    hydraulic_graph_tick(&a,&b,&v,2000,0,req);
    assert(req[HYD_TRAVEL].gate && req[HYD_TRAVEL].level==800);
    hydraulic_graph_tick(&a,&b,&v,2000,0,req);
    assert(a.ramp==32767 && req[HYD_TRAVEL].level==1000);
    hydraulic_graph_tick(&a,&b,&v,2000,1,req);
    assert(req[HYD_TRAVEL].gate && req[HYD_TRAVEL].level==600);
    assert(req[HYD_STOP].gate && req[HYD_STOP].row==1 && req[HYD_STOP].level==500);
    hydraulic_graph_tick(&a,&b,&v,2000,0,req);
    assert(!req[HYD_TRAVEL].gate && req[HYD_STOP].gate && req[HYD_TRAVEL].level==200);
    hydraulic_graph_tick(&a,&b,&v,2000,0,req);
    assert(a.ramp==0 && req[HYD_STOP].gate && !req[HYD_TRAVEL].level);
    for (int direction=1;direction<=2;direction++) for (int pick=1;pick<=2;pick++) {
        assert(hydraulic_graph_begin(&z,&b,direction,30,pick));
        hydraulic_graph_tick(&z,&b,&v,0,0,req);
        assert(!req[HYD_START].level && req[HYD_START].gate && !req[HYD_TRAVEL].gate);
        assert(req[HYD_TRAVEL].row==(direction==1?0:3));
        assert(req[HYD_TRAVEL].pitch==(direction==1 ? (pick==1?3609:4009) : (pick==1?4009:4109)));
        hydraulic_graph_tick(&z,&b,&v,10000,1,req);
        assert(req[HYD_STOP].gate && req[HYD_STOP].pitch==4104);
        assert(req[HYD_STOP].level==(direction==1?2500:5000));
        assert(req[HYD_TRAVEL].gate && req[HYD_TRAVEL].level==(direction==1?1200:2400));
        assert(a.released && a.ramp==0);
    }
    HydRequest q=hydraulic_bounce_note(&b,&v,1800,0);
    assert(q.row==6 && q.gate && q.level==900 && q.pitch==4084);
    assert(!hydraulic_bounce_note(&b,&v,1800,31).gate);
}
static void installed(const char *root) {
    char path[1024];SfxBank bank;
    int k=snprintf(path,sizeof path,"%s/SOUND/NOS/Hydraulics_00_MB.abk",root);
    assert(k>0 && (size_t)k<sizeof path && sfx_bank_open_file(&bank,path));
    HydraulicBank b;HydraulicVoice v;
    assert(hydraulic_bank_parse(&bank,&b) && hydraulic_voice_parse(&bank,&v));
    sfx_bank_close(&bank);
    for (int dir=1;dir<=2;dir++) for(int pick=1;pick<=2;pick++) for(int draw=0;draw<31;draw++) {
        HydraulicGraph g;HydRequest r[HYD_PLAYERS];
        assert(hydraulic_graph_begin(&g,&b,dir,draw,pick));
        int lo=65536,hi=0;
        for(int tick=0;tick<406;tick++) {
            hydraulic_graph_tick(&g,&b,&v,5481,tick==400,r);
            for (int i=0;i<HYD_PLAYERS;i++) {
                assert(r[i].row>=0 && r[i].row<7 && r[i].pitch>0 && r[i].pitch<8192);
                assert(r[i].level>=0 && r[i].level<=32767);
            }
            assert(r[HYD_START].gate && r[HYD_STOP].gate==(tick>=400));
            assert(r[HYD_TRAVEL].gate==(tick<402));
            int pitch=r[HYD_TRAVEL].pitch;
            if (pitch<lo) lo=pitch;
            if (pitch>hi) hi=pitch;
        }
        assert(hi>lo && g.ramp==0);
    }
    puts("all installed hydraulic pitch selections and loop gates verified");
}
int main(void) {
    oscillators();synthetic();
    const char *root=getenv("OPENUG2_DATA");
    if (root && *root) installed(root);
    else puts("installed hydraulic graph: SKIP (OPENUG2_DATA unset)");
    puts("hydraulic graph tests passed");return 0;
}
