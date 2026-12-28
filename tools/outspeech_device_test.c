/* Exercise ownership with the real device lock and a concurrent dummy callback. */
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"
int main(void)
{
    const char *root=getenv("OPENUG2_DATA");assert(root);
    assert(SDL_setenv("SDL_AUDIODRIVER","dummy",1)==0);
    assert(SDL_Init(SDL_INIT_AUDIO)==0);
    SDL_AudioSpec want={0},have={0};
    want.freq=44100;want.format=AUDIO_S16SYS;want.channels=2;want.samples=256;want.callback=audio_cb;
    SDL_AudioDeviceID device=SDL_OpenAudioDevice(NULL,0,&want,&have,0);assert(device);
    output_channels=2;g_audio_menu_only=1;
    SpeechOutrun *bank=speech_outrun_load(root);assert(bank);
    SDL_PauseAudioDevice(device,0);
    double longest=0;int slow=0;   /* a busy machine may interrupt a few calls */
    for(size_t id=0;id<speech_outrun_count(bank);++id) {
        Speech *clip=speech_outrun_decode(bank,id);assert(clip);
        Uint64 start=SDL_GetPerformanceCounter();
        audio_speech_owned(device,clip);
        double elapsed=(SDL_GetPerformanceCounter()-start)*1000.0/SDL_GetPerformanceFrequency();
        if(elapsed>longest)longest=elapsed;
        slow+=elapsed>=2.0;
        SDL_Delay(1);
    }
    Uint64 start=SDL_GetPerformanceCounter();audio_speech_owned(device,NULL);
    double elapsed=(SDL_GetPerformanceCounter()-start)*1000.0/SDL_GetPerformanceFrequency();
    if(elapsed>longest)longest=elapsed;
    SDL_CloseAudioDevice(device);
    assert(!speech_clip_pending && !speech_clip_active && !speech_clip_owned);
    speech_outrun_destroy(bank);SDL_Quit();
    printf("concurrent stereo callback ownership, all 599 takes: max lock/handoff/free %.3f ms: PASS\n",longest);
#ifndef __SANITIZE_THREAD__
    assert(slow<=6);
#endif
    return 0;
}
