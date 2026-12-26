/* Offline callback checks: replay uses the live sound implementation and restores its voices. */
#include <assert.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"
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
    audio_replay(device,0);
    assert(!memcmp(&sg,&present,sizeof sg) && sfx_active(sg.mix,sg.vskid[0]));
    assert(!memcmp(&engine,&g_engine,sizeof engine) && !memcmp(&aux,&g_aux,sizeof aux) && !memcmp(&road,&road_audio,sizeof road));
    assert(g_hit==.2f && g_skid==.3f && g_scrape==.04f);
    /* Event capture cannot race with callback consumption. */
    audio_tick_impact();audio_impact(.3f);g_hit=0;assert(audio_tick_impact()==.3f && audio_tick_impact()==0);
    SDL_CloseAudioDevice(device);SDL_Quit();g_sfx_game=NULL;sfx_player_destroy(sg.mix);
    puts("replay-audio-test: shared skid/pop, pause/seek silence, impact capture, live voices restored: ok");
    return 0;
}
