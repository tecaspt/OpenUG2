/* Offline callback checks: replay uses the live sound implementation and restores its voices. */
#include <assert.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"
#include "audio_capture_mono.h"
static int count_music(void *user, int16_t *out, int frames, float gain) {
    (void)out; (void)gain; *(int *)user += frames;
    return 0;
}

/* The same synthetic game stream must be independent of callback boundaries. */
static void partition_test(void) {
    static float whole[2038], split[2038]; const size_t ch=(size_t)output_channels;
    EngineSynthState initial=g_engine;
    AuxAudio aux=g_aux; RoadAudio road=road_audio;
    unsigned random=g_rng; float fade=engine_fade, last=engine_last;
    SfxGame *effects=g_sfx_game;
    g_sfx_game=NULL; replay_rate_reset();
    audio_game_mix_slow(1019); memcpy(whole,g_mix,1019*ch*sizeof *whole);
    g_engine=initial; g_aux=aux; road_audio=road; g_rng=random;
    engine_fade=fade; engine_last=last; replay_rate_reset();
    const int sizes[]={1, 2, 4, 17, 61, 3, 257};
    for(int i=0, pos=0; pos<1019; i++) {
        int n=sizes[i % (int)(sizeof sizes/sizeof *sizes)];
        if(n>1019-pos)n=1019-pos;
        audio_game_mix_slow(n); memcpy(split+(size_t)pos*ch,g_mix,(size_t)n*ch*sizeof *split); pos+=n;
    }
    assert(!memcmp(whole,split,1019*ch*sizeof *whole));
    g_engine=initial; g_aux=aux; road_audio=road; g_rng=random;
    engine_fade=fade; engine_last=last; g_sfx_game=effects; replay_rate_reset();
}
static void silent_sink(void *user, int16_t *out, int frames) {
    (void)user; memset(out,0,(size_t)frames*sizeof *out);
}
static void nitrous_sample_test(void) {
    int fresh=0;
    assert(audio_nitrous_live_sample(&fresh,0,0,1)); /* ordinary zero-tick frame */
    assert(!audio_nitrous_live_sample(&fresh,1,0,1) && fresh); /* pause */
    assert(!audio_nitrous_live_sample(&fresh,0,0,1) && fresh); /* release, no new tick */
    assert(!audio_nitrous_live_sample(&fresh,0,1,0) && !fresh); /* fresh released sample */
    assert(audio_nitrous_live_sample(&fresh,0,1,1));
    assert(audio_nitrous_live_sample(&fresh,0,0,1));
}
static void rival_host_test(SDL_AudioDeviceID device) {
    SfxGame g={0}; g.rate=44100; g.mix=sfx_player_create(g.rate); assert(g.mix);
    g_sfx_game=&g; opp_voices=1; opp_fresh=3072;
    g.rival_turbo[0].enabled=1; opp_voice[0].motor.gear=4;
    audio_replay(device,1);
    assert(!g.rival_turbo[0].enabled && !opp_voice[0].motor.gear);
    opp_voice[0].motor.gear=3; audio_replay(device,2);
    assert(!opp_voice[0].motor.gear);
    audio_replay(device,0);
    assert(g.rival_turbo[0].enabled && opp_voice[0].motor.gear==4 && opp_fresh==3072);
    audio_menu_only(device,1);
    assert(!g.rival_turbo[0].enabled && !opp_voice[0].motor.gear);
    audio_menu_only(device,0);
    g.rival_turbo[0].enabled=1; opp_voice[0].motor.gear=2;
    AudioSink sink={silent_sink,NULL}; audio_attach_sink(device,&sink);
    assert(!g.rival_turbo[0].enabled && !opp_voice[0].motor.gear);
    audio_attach_sink(device,NULL);
    g_sfx_game=NULL; opp_voices=opp_fresh=0; sfx_player_destroy(g.mix);
}
static void nitrous_host_test(SDL_AudioDeviceID device) {
    int16_t pcm[4096],out[128];for(int i=0;i<4096;i++)pcm[i]=4000;
    SfxGame g={0};g.rate=44100;g.mix=sfx_player_create(g.rate);assert(g.mix);g.nos_bus=1;
    for(int b=0;b<2;b++) {
        SfgNitrous *v=&g.nos[b];v->loaded=1;
        v->envelope_ms=10;v->delay_ms=1;v->pitch_ms=10;v->pitch_base=1;
        for(int i=0;i<4;i++){v->clip[i]=(SfxClip){pcm,4096,44100};v->sample_gain[i]=1;}
        v->gain[0]=v->gain[1]=v->gain[2]=1;
    }
    SfxClip witness={pcm,4096,44100};
    int keep=sfx_play(g.mix,&witness,1,1,1);assert(keep);
    g_sfx_game=&g;
    SfgInput in={.master=1,.nitrous_active=1,.nitrous_variant=1};
    audio_nitrous_input(device,1,1,0);
    assert(g_nitrous_active && g_nitrous_variant);
    for(int i=0;i<8;i++){memset(out,0,sizeof out);sfg_render(&g,&in,out,128);}
    assert(g.burn[0].on && g.burn[0].bank==1);
    audio_nitrous_input(device,1,1,1);
    assert(!g_nitrous_active && !g.burn[0].dirty && sfx_active(g.mix,keep));
    in.nitrous_active=0;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    assert(!g.burn[0].fading && sfx_active(g.mix,keep));
    in.nitrous_active=1;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    audio_menu_only(device,1);
    assert(!g_nitrous_active && !g.burn[0].dirty && sfx_active(g.mix,keep));
    audio_menu_only(device,0);
    in.nitrous_active=1;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    AudioSink sink={silent_sink,NULL};audio_attach_sink(device,&sink);
    assert(!g_nitrous_active && !g.burn[0].dirty && sfx_active(g.mix,keep));
    audio_attach_sink(device,NULL);
    audio_nitrous_input(device,1,1,0);
    in.nitrous_active=1;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    SfxGame live=g;
    audio_replay(device,1);assert(g.present && !g.burn[0].dirty);
    in.nitrous_variant=0;memset(out,0,sizeof out);sfg_render(&g,&in,out,128);
    assert(g.burn[0].on && g.burn[0].bank==0);
    audio_menu_only(device,1);assert(!g.burn[0].dirty && !g.burn[0].on);
    audio_menu_only(device,0);audio_replay(device,2);assert(!g.burn[0].on);
    audio_replay(device,0);
    assert(!memcmp(&g,&live,sizeof g) && g.burn[0].bank==1 && sfx_active(g.mix,keep));
    sfg_nitrous_reset(&g);sfx_player_destroy(g.mix);g_sfx_game=NULL;
}
int main(void) {
    SfxGame sg={0};int16_t pcm[4096], out[1024];
    for(int i=0;i<4096;i++)pcm[i]=i&1?6000:-6000;
    sg.rate=44100;sg.mix=sfx_player_create(sg.rate);assert(sg.mix);
    sg.have_skid=1;sg.skid=(SfxClip){pcm,4096,44100};
    SfgInput in={.skid=.3f,.skid_gain=1,.master=1,.gear=3};
    memset(out,0,sizeof out);sfg_render(&sg,&in,out,1024);
    assert(sfg_voices(&sg)==1);SfxGame present=sg;
    g_sfx_game=&sg;g_engine.target_rpm=3500;g_engine.load=.6f;
    g_hit=.2f;g_skid=.3f;g_scrape=.04f;g_aux.pop_env=.4f;road_audio.hit=.3f;
    EngineSynthState engine=g_engine;AuxAudio aux=g_aux;RoadAudio road=road_audio;
    /* Device locking is exercised with a dummy SDL device; no game or audio hardware is started. */
    assert(SDL_Init(SDL_INIT_AUDIO)==0);
    SDL_AudioSpec want={0},have;want.freq=44100;want.format=AUDIO_S16SYS;want.channels=1;want.samples=1024;
    SDL_AudioDeviceID device=SDL_OpenAudioDevice(NULL,0,&want,&have,0);assert(device);
    audio_replay(device,1);
    assert(sg.present && sg.mix!=present.mix && !g_hit && !g_skid && !g_aux.pop_env);
    g_engine.target_rpm=7000;g_engine.load=1;g_skid=.25f;audio_impact(.4f);audio_backfire(device,.8f);
    audio_cb(NULL,(Uint8 *)out,sizeof out);assert(g_aux.pop_env>0 && sfg_voices(&sg)==1);
    audio_replay(device,2);assert(!sfg_voices(&sg) && !g_hit && !g_skid && !g_scrape && !g_aux.pop_env && !road_audio.hit);
    audio_menu_only(device,1);audio_cb(NULL,(Uint8 *)out,sizeof out);
    for(int i=0;i<1024;i++)assert(!out[i]);
    audio_menu_only(device,0);g_skid=.25f;audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(sfg_voices(&sg)==1);
    audio_replay(device,2);
    partition_test(); output_channels=2; partition_test(); output_channels=1;
    /* A 400-sample effect is still playing after 1024 Slow output samples,
       while music receives all 1024. Switching back resumes normal speed. */
    SfxClip short_clip={pcm,400,44100};
    int effect=sfx_play(sg.mix,&short_clip,1,1,0); assert(effect);
    int music_frames=0;g_music_render=count_music;g_music_user=&music_frames;
    g_engine.current_rpm=g_engine.target_rpm=1500;
    float phase_before=g_engine.bands[0].phase;
    audio_replay_slow(1);audio_cb(NULL,(Uint8 *)out,sizeof out);
    float elapsed=g_engine.bands[0].phase-phase_before; if(elapsed<0)elapsed+=1;
    assert(fabsf(elapsed-257.f*50.f/44100.f)<.0001f);
    assert(sfx_active(sg.mix,effect) && music_frames==1024 && replay_rate.valid);
    audio_replay_slow(0);audio_cb(NULL,(Uint8 *)out,sizeof out);
    assert(!sfx_active(sg.mix,effect) && music_frames==2048 && !replay_rate.valid);
    g_music_render=NULL;g_music_user=NULL;
    audio_replay_slow(1);audio_cb(NULL,(Uint8 *)out,sizeof out);assert(replay_rate.valid);
    audio_replay(device,2);assert(!replay_rate.valid); /* seek/pause drops endpoints */
    audio_replay(device,0);assert(!SDL_AtomicGet(&replay_slow_requested));
    assert(!memcmp(&sg,&present,sizeof sg) && sfx_active(sg.mix,sg.vskid[0]));
    assert(!memcmp(&engine,&g_engine,sizeof engine) && !memcmp(&aux,&g_aux,sizeof aux) && !memcmp(&road,&road_audio,sizeof road));
    assert(g_hit==.2f && g_skid==.3f && g_scrape==.04f);
    /* Event capture cannot race with callback consumption. */
    audio_tick_impact();audio_impact(.3f);g_hit=0;assert(audio_tick_impact()==.3f && audio_tick_impact()==0);
    g_sfx_game=NULL;sfx_player_destroy(sg.mix);
    nitrous_sample_test();nitrous_host_test(device);rival_host_test(device);
    SDL_CloseAudioDevice(device);SDL_Quit();
    puts("replay-audio-test: Slow bus timing/partitions, music, seek reset, pause and live voices: ok");
    return 0;
}
