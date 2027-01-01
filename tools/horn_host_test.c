/* Offline callback and replay checks with the installed traffic horn bank. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"
enum { BLOCK=877 };
static float direct[2*BLOCK];
static double compare_horn(HornAudio *other,SfxGame *g) {
    double energy=0;
    for (int step=0;step<24;step++) {
        memset(direct,0,sizeof direct);
        horn_audio_render(other,g->traffic.request,direct,BLOCK,2,
                          1.f/powf(10.f,game_mix->horn.engine_db/20.f));
        audio_game_mix(BLOCK);
        for (int i=0;i<2*BLOCK;i++) {
            assert(fabsf(g_mix[i]-direct[i])<.003f);
            energy+=(double)g_mix[i]*g_mix[i];
        }
    }
    return energy;
}

static void horn_run(SDL_AudioDeviceID device,SfxGame *g,TrafficSoundFrame *frame) {
    frame->local[0].speed=0;
    for (int i=0;i<260;i++) audio_traffic_effects_frame(device,frame,.02f,0);
    assert(!g->traffic.request[0].patch);
    frame->local[0].speed=20;
    audio_traffic_effects_frame(device,frame,.02f,0);
    assert(g->traffic.request[0].patch);
}

static double render_energy(int blocks) {
    double energy=0;
    for (int j=0;j<blocks;j++) {
        audio_game_mix(BLOCK);
        for (int i=0;i<2*BLOCK;i++) energy+=(double)g_mix[i]*g_mix[i];
    }
    return energy;
}

/* The emitter is east of the camera. Looking south places it on the
 * left of the screen and looking north puts it on the right. Check the
 * final interleaved samples, independently of the mixer's naming. */
static void speaker_order(SDL_AudioDeviceID device,SfxGame *g,TrafficSoundFrame f) {
    audio_mix_select(device,AUDIO_MIX_ROAD);
    f.eye[0]=9; /* Avoid the gate and the initial seven-bit gain floor. */
    g->horn.chooser.random=0;
    audio_traffic_effects_frame(device,&f,.02f,1);
    horn_run(device,g,&f);
    f.look[0]=0;
    for (int k=0;k<3;k++) {
        f.look[1]=k ? 1 : -1;
        f.center=k==2;
        audio_traffic_effects_frame(device,&f,.02f,0);
        (void)render_energy(2);
        assert(g->horn.graph[0].node>=256 && g->horn.player[0].handle);
        double left=0,right=0;
        for (int n=0;n<6;n++) {
            audio_game_mix(BLOCK);
            for (int i=0;i<BLOCK;i++) {
                left+=fabsf(g_mix[2*i]);
                right+=fabsf(g_mix[2*i+1]);
            }
        }
        assert(left+right>0);
        if (!k) assert(left>right*20);
        else if (k==1) assert(right>left*20);
        else assert(fabs(left-right)<.001);
    }
    audio_traffic_effects_frame(device,NULL,0,1);
}

int main(void) {
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) { puts("horn host needs installed game data"); return 0; }
    assert(SDL_Init(SDL_INIT_AUDIO)==0);
    SDL_AudioSpec want={0},have;
    want.freq=44100;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    SDL_AudioDeviceID device=SDL_OpenAudioDevice(NULL,0,&want,&have,0); assert(device);
    output_channels=2; SfxGame *g=g_sfx_game=sfg_create_builtin(root,44100);
    assert(g && (sfg_groups(g)&SFG_HAS_HORN));
    audio_mix_levels_load(root); g_engine.master_volume=0;g_tire_gain=0;g_sfx_master=1;
    SfxBank bank={0};
    assert(open_bank(&bank,root,SFG_BANK_HORN));
    HornAudio other;
    assert(horn_audio_create(&other,&bank,44100));
    sfx_bank_close(&bank);
    TrafficEmitter cars[2]={0};
    for (int i=0;i<2;i++) {
        cars[i].present=cars[i].enabled=1; cars[i].generation=1;
        cars[i].car.pos[0]=10+i; cars[i].car.velocity[0]=-10;
    }
    TrafficSoundFrame f={.car=cars,.count=1,.locals=1,.look={1,0},.master=1,.effects=1};
    f.local[0].forward[0]=1;f.local[0].speed=20;
    speaker_order(device,g,f);
    for (int profile=0;profile<AUDIO_MIX_COUNT;profile++) {
        audio_mix_select(device,(AudioMixProfile)profile);
        assert(mix_available[profile] && game_mix==&game_profiles[profile] && game_mix->traffic_reference>0);
        f.drag=profile==AUDIO_MIX_DRAG;
        f.effects=g_sfx_master=profile==AUDIO_MIX_ROAD ? .5f : 1;
        horn_audio_reset(&other);
        /* Exercise the squared path as well as a pulsed choice. */
        g->horn.chooser.random=profile==AUDIO_MIX_ROAD ? 0u : 1000u;
        other.chooser=g->horn.chooser;
        audio_traffic_effects_frame(device,&f,.02f,1); horn_run(device,g,&f);
        assert(g->traffic_on && g->traffic.wind_db<0);
        /* Isolate the horn before enabling the wind. The map applies the
         * profile sliders once, including on the quieter road run. */
        assert(!g->wind_on);
        int volume=traffic_volume_db(game_mix->horn.master,1,f.effects);
        int level=horn_level(&game_mix->horn,(TrafficPosition){10,0},volume,1);
        assert(level==g->traffic.request[0].level);
        double energy=compare_horn(&other,g);
        if (profile==AUDIO_MIX_ROAD) {
            /* The squared half-volume request is below the gate here.
             * The event still affects wind and can become audible. */
            assert(g->horn.graph[0].pick==1 && g->horn.graph[0].node<g->horn.envelopes.gate);
            assert(energy==0 && g->traffic.wind_db<0);
            f.effects=g_sfx_master=1;
            audio_traffic_effects_frame(device,&f,.02f,0);
            assert(compare_horn(&other,g)>0);
            /* Return to a nonzero reduced level to catch double volume scaling. */
            f.effects=g_sfx_master=.8f;
            audio_traffic_effects_frame(device,&f,.02f,0);
            assert(compare_horn(&other,g)>0);
        } else assert(energy>0);
        float pos[3]={0}; audio_wind_frame(device,pos,30,4,0);
        assert(render_energy(80)>0);
        assert(g->wind.control.traffic_db==g->traffic.wind_db);
        double time=g->traffic.time; uint64_t phase=g->horn.phase;
        audio_traffic_effects_frame(device,NULL,.02f,0);
        assert(g->traffic.time==time);
        audio_wind_frame(device,NULL,0,0,0);
        assert(render_energy(1)==0 && g->horn.phase==phase);
        audio_wind_frame(device,pos,30,4,0);
        audio_traffic_effects_frame(device,&f,.02f,0);
        g_sfx_master=0; assert(render_energy(3)==0); g_sfx_master=1;
        double live_time=g->traffic.time; unsigned live_generation=g->traffic.generation[0];
        SfxPlayer *player=g->horn.player[0].player;
        phase=g->horn.phase;
        audio_replay(device,1); assert(g->present && g->horn.rate==0);
        audio_traffic_effects_frame(device,&f,.02f,0); (void)render_energy(3);
        audio_replay(device,2);
        assert(!g->traffic_on && !g->horn.rate);
        audio_replay(device,0);
        assert(g->horn.phase==phase && g->horn.player[0].player==player);
        assert(!g->present && g->traffic.time==live_time && g->traffic.generation[0]==live_generation);
        f.count=2; cars[1].generation=1;
        audio_traffic_effects_frame(device,&f,.02f,0); assert(g->traffic.voice[0]==0 && g->traffic.voice[1]==1);
        assert(g->traffic.horn[0].patch);
        cars[0].generation++;
        audio_traffic_effects_frame(device,&f,.02f,0); assert(g->traffic.generation[0]==cars[0].generation);
        assert(!g->traffic.request[0].patch);
        f.count=1;
        audio_traffic_effects_frame(device,&f,.02f,1); assert(!g->traffic.horn[0].patch);
    }
    audio_mix_select(device,AUDIO_MIX_ROAD); assert(!g->traffic_on);
    horn_audio_destroy(&other);
    audio_replay(device,1);
    sfg_destroy(g);g_sfx_game=NULL;SDL_CloseAudioDevice(device);SDL_Quit();
    puts("horn host tests passed"); return 0;
}
