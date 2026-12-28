/* Synthetic audio regression checks; includes the private callback for offline rendering. */
#include <errno.h>
#include <SDL.h>
#include <assert.h>
static int test_locked, test_locks, test_loads;
static void test_lock(SDL_AudioDeviceID device) { (void)device; assert(!test_locked); test_locked=1; test_locks++; }
static void test_unlock(SDL_AudioDeviceID device) { (void)device; assert(test_locked); test_locked=0; }
#define SDL_LockAudioDevice test_lock
#define SDL_UnlockAudioDevice test_unlock
#define AUDIO_LOAD_PROBE() (assert(!test_locked), test_loads++)
#include "../src/audio.c"
#include "../src/sfx_game.c"
#include "audio_capture_mono.h"
#include <sys/stat.h>
#include <unistd.h>

static void put32(FILE *f,uint32_t v) {
    unsigned char b[4]={v,v>>8,v>>16,v>>24}; assert(fwrite(b,1,4,f)==4);
}
static void mock_gin(const char *dir,const char *name,unsigned rate) {
    char path[1024];snprintf(path,sizeof path,"%s/%s",dir,name);
    FILE *f=fopen(path,"wb");assert(f);
    assert(fwrite("Gnsu20\0\0",1,8,f)==8);
    float rpm[2]={1000,8000};assert(fwrite(rpm,4,2,f)==2);
    put32(f,2);put32(f,2);put32(f,4096);put32(f,rate);
    for(int j=0;j<2;j++){put32(f,0);put32(f,2048);put32(f,4095);}
    for(int i=0;i<128*19;i++)fputc(0,f);
    assert(!fclose(f));
}
static void test_selection(void) {
    char root[]="build/scratch/audio-ae-XXXXXX",dir[128],path[1024];assert(mkdtemp(root));
    snprintf(dir,sizeof dir,"%s/SOUND",root);assert(!mkdir(dir,0700));
    snprintf(dir,sizeof dir,"%s/SOUND/ENGINE",root);assert(!mkdir(dir,0700));
    const char *names[]={"GIN_GTi_Pull_01b_shrt.gin","GIN_GTi_01b_DCL.gin","GIN_VW_Drag_GTi.gin"};
    for(int i=0;i<3;i++)mock_gin(dir,names[i],i==2?16000:32000);
    assert(audio_load_ginsu_sweeps(root,"GOLF")==2);
    assert(g_engine.gin.accel_sweep.sample_rate==32000);
    assert(g_engine.gin.decel_sweep.sample_rate==32000);
    for(int i=0;i<3;i++){snprintf(path,sizeof path,"%s/%s",dir,names[i]);assert(!unlink(path));}
    assert(!rmdir(dir));snprintf(dir,sizeof dir,"%s/SOUND",root);assert(!rmdir(dir));assert(!rmdir(root));
    free_sweep(&g_engine.gin.accel_sweep);free_sweep(&g_engine.gin.decel_sweep);
    memset(&g_engine.gin,0,sizeof g_engine.gin);
}
static void test_swap(void) {
    char root[]="build/scratch/audio-swap-XXXXXX", dir[128], path[1024];
    assert(mkdtemp(root));
    snprintf(dir,sizeof dir,"%s/SOUND",root); assert(!mkdir(dir,0700));
    snprintf(dir,sizeof dir,"%s/SOUND/ENGINE",root); assert(!mkdir(dir,0700));
    const char *names[]={"GIN_GTi_Pull_01b_shrt.gin","GIN_GTi_01b_DCL.gin"};
    for(int i=0;i<2;i++) mock_gin(dir,names[i],32000);
    test_locks=test_loads=0;
    assert(audio_engine_select(1,root,"GOLF",0)==1);
    assert(test_locks==1 && test_loads>0 && !test_locked);
    int loads=test_loads;
    assert(audio_engine_select(1,root,"GOLF",0)==1);
    assert(test_locks==1 && test_loads==loads);
    g_engine.current_rpm=g_engine.target_rpm=3000;
    g_engine.current_load=g_engine.load=1; g_engine.master_volume=1;
    for(unsigned i=0;i<g_engine.gin.accel_sweep.total_samples;i++)
        g_engine.gin.accel_sweep.samples[i]=10000;
    int16_t out[1024]; audio_cb(NULL,(Uint8 *)out,sizeof out);
    int before=out[1023];
    assert(audio_engine_select(1,root,"GOLF",1)==1);
    assert(test_locks==2 && !test_locked);
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(isfinite(engine_last));
    assert(abs(out[0]-before)<100);
    for(int i=1;i<1024;i++) assert(abs(out[i]-out[i-1])<100);
    int16_t *old=g_engine.gin.accel_sweep.samples;
    for(unsigned i=0;i<g_engine.gin.accel_sweep.total_samples;i++) old[i]=10000;
    for(int i=0;i<2;i++){snprintf(path,sizeof path,"%s/%s",dir,names[i]);assert(!unlink(path));}
    assert(!audio_engine_select(1,root,"GOLF",2));
    assert(test_locks==2 && g_engine.gin.accel_sweep.samples==old);
    loads=test_loads;
    assert(!audio_engine_select(1,root,"GOLF",2));
    assert(test_loads==loads && test_locks==2);
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(abs(out[1023])>100);
    assert(!rmdir(dir)); snprintf(dir,sizeof dir,"%s/SOUND",root); assert(!rmdir(dir)); assert(!rmdir(root));
    free_engine_sound(&g_engine); engine_fade=1; engine_last=0;
    puts("engine swap: staged load, continuity and failure preservation: PASS");
}
static void test_rpm_endpoints(void) {
    uint32_t ascending[3]={100,500,1000},descending[3]={1000,500,100};
    GinsuSweep s;memset(&s,0,sizeof s);
    s.rpm_min=1000;s.rpm_max=7000;s.n_rpm=2;
    s.rpm_pos=ascending;
    assert(gin_rpm_at(&s,50)==1000);assert(gin_rpm_at(&s,1050)==7000);
    assert(gin_rpm_at(&s,300)==2500);assert(gin_rpm_at(&s,750)==5500);
    s.rpm_pos=descending;
    assert(gin_rpm_at(&s,50)==7000);assert(gin_rpm_at(&s,1050)==1000);
    assert(gin_rpm_at(&s,750)==2500);assert(gin_rpm_at(&s,300)==5500);
    puts("RPM curve: ascending/descending interpolation and endpoint clamping: PASS");
}
static void test_sine(float rpm,float load,float hz,unsigned rate) {
    /* Coherent tones through the native grain mixer, measured at 44.1 kHz.
       DFT separates the existing auxiliary turbo tone from the test signal. */
    int16_t src[321],out[44100];uint32_t count=rate/100;
    uint32_t grain[2]={0,count},positions[3]={100,90,80};
    for(unsigned i=0;i<=count;i++)src[i]=(int16_t)(10000*sin(6.283185307179586*hz*i/rate));
    Ginsu20State *g=&g_engine.gin;
    for(int a=0;a<2;a++) {
        GinsuSweep *sw=a?&g->accel_sweep:&g->decel_sweep;
        sw->samples=src;sw->total_samples=count+1;sw->sample_rate=rate;
        sw->n_grain=1;sw->grain=grain;
        sw->rpm_min=1000;sw->rpm_max=7000;sw->n_rpm=2;sw->rpm_pos=positions;
        /* At coast the grain midpoint extends beyond the descending RPM
         * curve. The old clamp pitched this 1 kHz input down to 143 Hz. */
        g->grain_rpm[a]=load ? 3000 : gin_rpm_at(sw,count*.5f);
    }
    g->has_gin_data=1;
    g_engine.current_rpm=g_engine.target_rpm=rpm;
    g_engine.current_load=g_engine.load=load;g_engine.master_volume=1;
    audio_cb(NULL,(Uint8 *)out,sizeof out);
    double re=0,im=0;
    for(int i=0;i<44100;i++) {
        double phase=6.283185307179586*hz*i/44100;
        re+=out[i]*cos(phase);im+=out[i]*sin(phase);
    }
    double amp=2*hypot(re,im)/44100,bus=10000*(load?.554:.303)*MIX_TRIM_GAME*32767/32768;
    double x=3.141592653589793*hz/rate,sinc=sin(x)/x;
    double expected=bus*sinc*sinc; /* first-order-hold frequency response */
    printf("%s sine: rate %u, %.0f Hz in/out, amplitude %.3f, linear-SRC expected %.3f, bus %.3f, loss %.3f dB\n",
           load?"full-load":"coast endpoint",rate,hz,amp,expected,bus,20*log10(amp/bus));
    assert(fabs(amp/expected-1)<.01);
    memset(g,0,sizeof *g);
}
static void test_impact(void) {
    int16_t sine[4410],out[4410]={0};
    for(int i=0;i<4410;i++)sine[i]=(int16_t)(10000*sin(6.283185307179586*1000*i/44100));
    SfxGame g;memset(&g,0,sizeof g);
    g.mix=sfx_player_create(44100);assert(g.mix);
    g.rate=g.since_impact=44100;g.have_impact=1;
    g.nlight=g.nmedium=g.nheavy=1;
    g.impact[0].pcm=sine;g.impact[0].rate=44100;g.impact[0].frames=4410;
    g.impact_gain[0]=.5f;
    SfgInput in;memset(&in,0,sizeof in);in.master=1;in.hit=.45f;
    sfg_render(&g,&in,out,4410);
    double re=0,im=0;
    for(int i=0;i<4410;i++) {
        double phase=6.283185307179586*1000*i/44100;
        re+=out[i]*cos(phase);im+=out[i]*sin(phase);
        assert(abs(out[i]-(int)(sine[i]*.4f))<=1);
    }
    double amp=2*hypot(re,im)/4410;
    assert(fabs(amp-4000)<2);
    printf("impact sine: 1000 Hz in/out, amplitude %.3f, expected 4000, gain %.6f\n",amp,amp/10000);
    /* A burst within the 80 ms guard cannot add another impact. */
    g.since_impact=0;memset(out,0,sizeof out);
    sfg_render(&g,&in,out,441);
    for(int i=0;i<441;i++)assert(out[i]==0);
    g.since_impact=44100;in.master=0;memset(out,0,sizeof out);
    sfg_render(&g,&in,out,441);
    for(int i=0;i<441;i++)assert(out[i]==0);
    sfx_player_destroy(g.mix);
}
static void test_wall_burst(void) {
    audio_wall_contact(0,0,1);g_hit=0;
    int events=0;
    for(int i=0;i<120;i++) {
        audio_wall_contact(20,4,1.0f/60);
        if(g_hit>0)events++;
        g_hit=0;
    }
    assert(events==1);
    audio_wall_contact(0,0,.05f);audio_wall_contact(20,4,.02f);assert(g_hit==0);
    audio_wall_contact(0,0,.13f);audio_wall_contact(20,4,.02f);assert(g_hit>0);
    audio_wall_contact(0,0,1);g_hit=0;
    puts("wall: one event in 120 contact ticks; separation rearms: PASS");
}
static void test_nis_engine(void) {
    assert(audio_nis_engine_step(3, 0));
    assert(g_engine.target_rpm == 1282.5f);
    assert(fabsf(g_engine.load - 0.475f) < 1e-6f);
    assert(audio_nis_engine_step(3, 3));
    assert(g_engine.target_rpm == 2001.0f && g_engine.load == 1.0f);
    assert(audio_nis_engine_step(3, 102));
    assert(g_engine.target_rpm == 2557.0f && g_engine.load == 0.0f);
    assert(audio_nis_engine_step(3, 103));
    assert(g_engine.target_rpm == 2557.0f);
    assert(audio_nis_engine_step(3, 104));
    assert(g_engine.target_rpm == 2057.0f);
    assert(audio_nis_engine_step(3, 107));
    assert(g_engine.target_rpm == 1000.0f && g_engine.load == 0.0f);

    assert(audio_nis_engine_step(4, 0));
    assert(g_engine.target_rpm == 3689.25f);
    assert(fabsf(g_engine.load - 0.48f) < 1e-6f);
    assert(audio_nis_engine_step(4, 118));
    assert(g_engine.target_rpm == 1000.25f);
    assert(audio_nis_engine_step(4, 119));
    assert(g_engine.target_rpm == 1000.25f);
    assert(audio_nis_engine_step(4, 120));
    assert(g_engine.target_rpm == 1000.0f && g_engine.load == 0.0f);
    assert(!audio_nis_engine_step(2, 0));
    assert(g_engine.target_rpm == 1000.0f && g_engine.load == 0.0f);
    static const struct { unsigned pattern, tick; float rpm, load; } samples[] = {
        {5, 0, 1157.75f, 0.207500f},
        {5, 3, 1631.00f, 0.830000f},
        {5, 54, 9487.50f, 0.370000f},
        {5, 106, 1717.00f, 0.000000f},
        {5, 107, 1717.00f, 0.000000f},
        {5, 108, 1217.00f, 0.000000f},
        {5, 140, 1000.00f, 0.000000f},
        {6, 0, 1013.00f, 0.025000f},
        {6, 3, 1052.00f, 0.100000f},
        {6, 44, 9073.25f, 0.682500f},
        {6, 86, 2253.00f, 0.000000f},
        {6, 87, 2253.00f, 0.000000f},
        {6, 88, 1753.00f, 0.000000f},
        {6, 120, 1000.00f, 0.000000f},
        {7, 0, 1075.75f, 0.487500f},
        {7, 3, 1192.00f, 0.540000f},
        {7, 38, 6919.50f, 0.000000f},
        {7, 74, 1882.00f, 0.000000f},
        {7, 75, 1882.00f, 0.000000f},
        {7, 76, 1382.00f, 0.000000f},
        {7, 108, 1000.00f, 0.000000f},
        {8, 0, 2535.50f, 1.000000f},
        {8, 3, 2714.00f, 1.000000f},
        {8, 134, 7247.50f, 1.000000f},
        {8, 266, 2165.00f, 0.000000f},
        {8, 267, 2165.00f, 0.000000f},
        {8, 268, 1665.00f, 0.000000f},
        {8, 300, 1000.00f, 0.000000f},
        {10, 0, 2175.75f, 0.970000f},
        {10, 3, 3111.00f, 1.000000f},
        {10, 68, 5622.00f, 0.407500f},
        {10, 134, 1287.00f, 0.000000f},
        {10, 135, 1287.00f, 0.000000f},
        {10, 136, 1000.00f, 0.000000f},
        {10, 168, 1000.00f, 0.000000f},
        {11, 0, 1412.75f, 0.475000f},
        {11, 3, 2207.00f, 1.000000f},
        {11, 60, 7933.75f, 0.120000f},
        {11, 118, 2956.00f, 0.000000f},
        {11, 119, 2956.00f, 0.000000f},
        {11, 120, 2456.00f, 0.000000f},
        {11, 152, 1000.00f, 0.000000f},
        {12, 0, 1490.00f, 0.475000f},
        {12, 3, 2300.00f, 1.000000f},
        {12, 58, 9711.75f, 0.600000f},
        {12, 114, 4389.25f, 0.000000f},
        {12, 115, 4389.25f, 0.000000f},
        {12, 116, 3889.25f, 0.000000f},
        {12, 148, 1000.00f, 0.000000f},
    };
    for (unsigned i = 0; i < sizeof samples / sizeof *samples; ++i) {
        float rpm, load;
        assert(audio_nis_engine_sample(samples[i].pattern, samples[i].tick, &rpm, &load));
        assert(fabsf(rpm - samples[i].rpm) < 0.01f);
        assert(fabsf(load - samples[i].load) < 1e-6f);
        assert(audio_nis_engine_step(samples[i].pattern, samples[i].tick));
        assert(g_engine.target_rpm == rpm && g_engine.load == load);
    }
    puts("NIS engine: cue, interpolation, final span and idle decay: PASS");
}

static void settle(const EngineRecord *r,float T,float delta,float rpm,float out[3]) {
    float state[2]={0,0};
    for(int i=0;i<20;i++)audio_engine_mix(r,T,delta,rpm,state,out);
}
#define NEAR(a,b) assert(fabsf((a)-(b))<(fabsf(b)>100?.01f:2e-4f))
/* 240SX level 0: record 18 with decel record 5, gains before the 0.707 pan. */
static void test_hybrid_mix(void) {
    const EngineRecord r={.bank=18,.has_decel=1,.rpm_max=7037,.rpm_min=1526,.aems_vol=18000,.gin_vol=28500,
        .span=150,.hi={.15f,.9f},.lo={.85f,.15f},.steady={.75f,.15f},.dec_aems=14000,.dec_gin=16500,
        .fade_lo=1120,.fade_hi=7012,.fade_top=.02f,.fade_bottom=.25f,.dec_span=150,
        .dec_hi={.2f,.85f},.dec_lo={.75f,.2f},.cutoff=300};
    float o[3];
    settle(&r,1,150,4000,o);NEAR(o[0],.0824f);NEAR(o[1],.7828f);assert(o[2]==0);
    settle(&r,1,75,4000,o);NEAR(o[0],.2747f);NEAR(o[1],.4566f);
    settle(&r,0,150,4000,o);NEAR(o[0],.0855f);assert(o[1]==0);NEAR(o[2],.4280f);
    settle(&r,0,0,1000,o);NEAR(o[0],.4273f);assert(o[1]==0 && o[2]==0);   /* below the fade */
    EngineRecord n=r;n.has_decel=0;          /* the steady pair belongs to records without decel */
    settle(&n,0,150,4000,o);NEAR(o[0],.4120f);NEAR(o[1],.1305f);assert(o[2]==0);
    assert(audio_engine_record_index("240SX",0)==18 && audio_engine_record_index("240sx",3)==20);
    assert(audio_engine_record_index("GOLF",0)==29 && audio_engine_record_index("A3",1)==21);
    assert(audio_engine_record_index("MUSTANGGT",3)==35 && audio_engine_record_index("RX",0)==-1);
    g_engine.rpm_idle=1000;g_engine.rpm_redline=10000;
    float keep=g_engine.current_rpm;
    const float in[3]={1000,5500,10000},want[3]={1526,4281.5f,7037};
    for(int i=0;i<3;i++) {
        g_engine.current_rpm=in[i];
        NEAR(r.rpm_min+(eng_sound_rpm(&g_engine,&g_hyb)-1000)/9000*(r.rpm_max-r.rpm_min),want[i]);
    }
    g_engine.current_rpm=keep;g_engine.rpm_idle=ENG_IDLE_RPM;g_engine.rpm_redline=ENG_REDLINE_RPM;
    puts("layered engine: record 18 mix fixtures, car records, rpm remap: PASS");
}

/* The limiter: ordinary layers out, redline loop in, a 200 rpm burble; nothing of it below 9800, in a
 * gear change or without the loop. */
static void test_limiter(void) {
    static int16_t loop[64];
    EngineSynthState e={.rpm_idle=1000,.rpm_redline=10000,.current_rpm=9700,.current_load=1};
    EngHybrid h={.started=1,.normal=1};
    for(int i=0;i<60;i++)eng_limiter_update(&e,&h,1);
    assert(!h.limited && h.normal==1 && h.redline==0 && h.burble==0);
    e.current_rpm=11000;
    for(int i=0;i<60;i++)eng_limiter_update(&e,&h,1);
    assert(!h.limited && h.normal==1);                                  /* a bank without the loop */
    e.redline_band=(AudioSampleBand){.samples=loop,.sample_count=64,.srate=22050};
    float low=1e9f,high=0;int in=0,out=0;
    for(int i=1;i<=60;i++) {
        eng_limiter_update(&e,&h,0);
        if(!in && h.redline>=.85f)in=i;
        if(!out && h.normal<=.15f)out=i;
        if(h.burble<low)low=h.burble;
        if(h.burble>high)high=h.burble;
    }
    assert(h.limited && in>=7 && in<=8 && out>=27 && out<=28 && low==0 && high==200);   /* 120 and 450 ms */
    e.shifting=1;for(int i=0;i<3;i++)eng_limiter_update(&e,&h,1);
    assert(!h.limited && h.normal>.999f && h.redline==0 && h.burble==0);
    e.shifting=0;eng_limiter_update(&e,&h,5);
    assert(h.normal==.15f && h.redline==.85f);                          /* high gears: at once */
    puts("engine on the limiter: layer envelopes, burble, gear change: PASS");
}

/* A disc with a protected executable: the record comes from the recordings' own headers. */
static void write_gin(const char *path,float a,float b) {
    unsigned char h[16]="Gnsu20";memcpy(h+8,&a,4);memcpy(h+12,&b,4);
    FILE *f=fopen(path,"wb");assert(f && fwrite(h,1,16,f)==16);fclose(f);
}
static void test_builtin_record(void) {
    EngineRecord r;
    assert(!mkdir("build/ae_disc",0777) || errno==EEXIST);
    assert(!mkdir("build/ae_disc/SOUND",0777) || errno==EEXIST);
    assert(!mkdir("build/ae_disc/SOUND/ENGINE",0777) || errno==EEXIST);
    remove("build/ae_disc/SOUND/ENGINE/GIN_240SX_Decel.gin");
    write_gin("build/ae_disc/SOUND/ENGINE/GIN_Nissan_240SX.gin",1526,7037);
    assert(!audio_engine_record("build/ae_disc",18,&r));                      /* a missing recording */
    write_gin("build/ae_disc/SOUND/ENGINE/GIN_240SX_Decel.gin",7012,1120);    /* decel ranges may descend */
    assert(audio_engine_record("build/ae_disc",18,&r));
    assert(r.bank==18 && r.has_decel && r.rpm_min==1200 && r.rpm_max==7037 && r.fade_lo==1120 && r.fade_hi==7012);
    float o[3];settle(&r,1,150,4000,o);assert(o[1]>.7f && o[1]<.85f && o[2]==0);
    assert(!audio_engine_record("build/ae_disc",43,&r) && !audio_engine_record("build/ae_disc",-1,&r));
    puts("engine record without the executable's table: PASS");
}

static void test_contact_episodes(void) {
    SfxGame *saved=g_sfx_game;g_sfx_game=NULL;
    AudioContact c={.key=1,.contact_class=4,.material=-1,.momentum=20,
        .tangent_mps=12,.fallback_hit=.4f};
    audio_contacts_reset(1);g_hit=0;
    audio_contacts(1,&c,1,1.0f/60);assert(g_hit==.4f && g_scrape==.06f);
    for (int i=0;i<120;i++) { g_hit=0;audio_contacts(1,&c,1,1.0f/60);assert(g_hit==0); }
    /* A second identity can hit while the first remains in contact. */
    AudioContact pair[]={c,c};pair[1].key=2;
    audio_contacts(1,pair,2,1.0f/60);assert(g_hit==.4f);g_hit=0;
    audio_contacts(1,pair,2,1.0f/60);assert(!g_hit);
    audio_contacts(1,NULL,0,.3f);assert(fabsf(g_scrape-.06f)<1e-6f);
    audio_contacts(1,NULL,0,.05f);assert(fabsf(g_scrape-.03f)<1e-5f);
    audio_contacts(1,&c,1,.001f);assert(g_hit==.4f);g_hit=0;
    audio_contacts_reset(1);c.momentum=0;
    audio_contacts(1,&c,1,.01f);assert(!g_hit); /* stationary/near contact */
    c.momentum=20;audio_contacts(1,&c,1,.01f);assert(g_hit==.4f);g_hit=0;
    audio_contacts(1,NULL,0,.401f);assert(g_scrape==0);
    c.momentum=NAN;audio_contacts(1,&c,1,.01f);assert(!g_hit);
    audio_contacts_reset(1);g_sfx_game=saved;
    puts("contact identities, stationary contact, retention and scrape release: PASS");
}

int main(void) {
    test_hybrid_mix();test_limiter();test_builtin_record();
    test_selection();test_swap();test_rpm_endpoints();
    float hz[4]={1000,2000,6000,10000};
    for(int i=0;i<4;i++){test_sine(3000,1,hz[i],32000);test_sine(3000,1,hz[i],24000);}
    test_sine(1000,0,1000,32000);
    test_impact();test_wall_burst();test_contact_episodes();test_nis_engine();audio_selftest();
    puts("audio_ae_test: PASS");return 0;
}
