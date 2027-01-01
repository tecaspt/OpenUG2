/* Installed rain through the gameplay callback and replay lifecycle. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"

enum { BLOCK=882 };
static double energy(void) {
    audio_game_mix(BLOCK);
    double sum=0;
    for(int i=0;i<2*BLOCK;i++) { assert(isfinite(g_mix[i])); sum+=(double)g_mix[i]*g_mix[i]; }
    return sum;
}
static void check_stereo(SfxGame *g,int mounted,int level) {
    RainAudio ref=g->rain;
    assert(rain_audio_replay(&ref,g->rate));
    rain_audio_play(&ref,mounted,level);
    float gain=1.f/powf(10.f,game_mix->rain.engine_db/20.f);
    int stereo=0;
    for(int j=0;j<20;j++) {
        float out[2*BLOCK]={0};
        rain_audio_render(&ref,out,BLOCK,2,gain);
        audio_game_mix(BLOCK);
        for(int i=0;i<2*BLOCK;i++) {
            assert(fabsf(g_mix[i]-out[i])<.003f);
            if(i%2 && fabsf(g_mix[i]-g_mix[i-1])>.1f) stereo=1;
        }
    }
    assert(stereo);
    rain_audio_destroy(&ref);
}
static void publish(SDL_AudioDeviceID dev,int view,int reset,float wet,float master,float effects) {
    const float pos[3]={0};
    audio_wind_frame(dev,pos,0,view,reset);
    audio_rain_frame(dev,wet,.02f,master,effects,1);
}
static void no_bank(void) {
    SfxGame *g=calloc(1,sizeof *g);
    assert(g && !(sfg_groups(g)&SFG_HAS_RAIN));
    RainMix map={.loaded=1};
    float out[2]={17,-13};
    sfg_wind_update(g,1,20,CAM_HOOD,WIND_OPEN,1);
    sfg_rain_update(g,&map,0,1,1,1,.7f,.02f);
    sfg_rain_render(g,out,1,2,1);
    assert(!g->rain_host.held && !g->rain.running && out[0]==17 && out[1]==-13);
    sfg_destroy(g);
}

int main(void) {
    no_bank();
    const char *root=getenv("OPENUG2_DATA");
    if(!root || !*root) { puts("rain game needs installed data"); return 0; }
    assert(!SDL_Init(SDL_INIT_AUDIO));
    SDL_AudioSpec want={0},have;
    want.freq=44100;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    SDL_AudioDeviceID dev=SDL_OpenAudioDevice(NULL,0,&want,&have,0); assert(dev);
    output_channels=2;
    SfxGame *g=g_sfx_game=sfg_create_builtin(root,44100);
    assert(g && (sfg_groups(g)&SFG_HAS_RAIN));
    audio_mix_levels_load(root);
    g_engine.master_volume=0;g_tire_gain=0;g_sfx_master=1;
    for(int p=0;p<AUDIO_MIX_COUNT;p++) {
        assert(mix_available[p] && game_profiles[p].rain.loaded && game_profiles[p].rain_reference>0);
        game_profiles[p].wind_reference=0;
        audio_mix_select(dev,(AudioMixProfile)p);
        publish(dev,CAM_CLOSE,1,1,1,1);
        assert(g->rain.running && g->rain_host.held);
        RainMixState state={0};
        RainMixInput in={.master=1,.effects=1,.engine=1,.zone=WIND_OPEN,
                         .boosted=(p==AUDIO_MIX_DRAG || p==AUDIO_MIX_DRIFT)};
        RainLevels levels=rain_mix_tick(&game_mix->rain,&state,in,.02f);
        assert(g->rain.level==levels.chase);
        check_stereo(g,0,levels.chase);
        publish(dev,CAM_BUMPER,0,1,1,1); assert(g->rain.mounted && g->rain.level==levels.mounted);
        if(p==AUDIO_MIX_ROAD) assert(levels.chase==1831 && levels.mounted==2177);
        publish(dev,CAM_BUMPER,0,1,.5f,1); int half=g->rain.level;
        assert(half>0 && half<levels.mounted);
        in.master=.5f;
        assert(rain_mix_tick(&game_mix->rain,&state,in,.02f).mounted==half);
        in.master=1; in.effects=.5f;
        g_sfx_master=.5f;
        publish(dev,CAM_BUMPER,1,1,1,.5f);
        int quiet=rain_mix_tick(&game_mix->rain,&state,in,.02f).mounted;
        assert(g->rain.level==quiet && quiet>0 && quiet<levels.mounted);
        check_stereo(g,1,quiet);
        g_sfx_master=1;
        publish(dev,CAM_BUMPER,0,1,0,1); assert(g->rain.level==0);
        publish(dev,CAM_BUMPER,0,1,1,1);
        publish(dev,CAM_BUMPER,0,0,1,1); assert(g->rain.stop && g->rain_host.stopping);
        publish(dev,CAM_BUMPER,1,1,1,1); assert(!g->rain.stop && g->rain.running);
    }
    audio_mix_select(dev,AUDIO_MIX_ROAD);
    publish(dev,CAM_CLOSE,1,1,1,1);
    for(int i=0;i<5;i++) energy();
    float old_phase=g->rain.graph.phase[0];
    int16_t pcm[BLOCK*2];
    audio_menu_only(dev,1);audio_cb(NULL,(Uint8 *)pcm,sizeof pcm);audio_menu_only(dev,0);
    for(unsigned i=0;i<sizeof pcm/sizeof pcm[0];i++) assert(!pcm[i]);
    assert(g->rain.graph.phase[0]!=old_phase && !g->rain.note[2].node);
    publish(dev,CAM_CLOSE,0,.7f,1,1);
    assert(g->rain.level==1831 && energy()>0);
    SfxPlayer *live=g->rain.note[0].player;
    uint64_t phase=g->rain.phase;
    float pitch_phase=g->rain.graph.phase[1];
    audio_replay(dev,1); assert(g->present && g->rain.note[0].player!=live);
    publish(dev,CAM_BUMPER,0,1,1,1);energy();
    audio_replay(dev,2); assert(!g->rain.running);
    audio_replay(dev,0); assert(!g->present && g->rain.note[0].player==live && g->rain.phase==phase);
    assert(g->rain.graph.phase[1]==pitch_phase && g->rain_host.held && energy()>0);
    game_profiles[AUDIO_MIX_ROAD].rain.loaded=0;
    publish(dev,CAM_CLOSE,0,1,1,1); assert(!g->rain.running && !g->rain_host.held);
    game_profiles[AUDIO_MIX_ROAD].rain.loaded=1;
    audio_replay(dev,1);sfg_destroy(g);g_sfx_game=NULL;
    SDL_CloseAudioDevice(dev);SDL_Quit();puts("rain game passed");return 0;
}
