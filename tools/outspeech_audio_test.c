/* Offline checks for selected speech requests through the shared audio bus. */
#include <SDL.h>
#include <assert.h>
static int locked, locks;
static void lock_device(SDL_AudioDeviceID device)
{ (void)device; assert(!locked); locked = 1; ++locks; }
static void unlock_device(SDL_AudioDeviceID device)
{ (void)device; assert(locked); locked = 0; }
#define SDL_LockAudioDevice lock_device
#define SDL_UnlockAudioDevice unlock_device
#include "../src/audio.c"
#include "../src/sfx_game.c"

static void request(Speech *clip, float volume)
{
    int16_t out[128] = {0};
    g_speech_volume = volume;
    g_audio_menu_only = 1;
    audio_speech_clip(1, clip);
    assert(!locked && speech_clip_pending == clip);
    audio_cb(NULL, (Uint8 *)out, sizeof out);
    assert(!speech_clip_pending && speech_clip_active == clip);
    g_audio_menu_only = 0;
}

int main(void)
{
    const char *root = getenv("OPENUG2_DATA");
    assert(root);
    Speech *clip = speech_create(root, 0);
    assert(clip);
    int16_t queued[2048], legacy[2048];
    for (int channels = 1; channels <= 2; ++channels) {
        output_channels = channels;
        request(clip, 0.6f);
        /* The callback already rendered its first block; compare both routes
         * from the same clip position. */
        speech_play(clip, 0.6f);
        memset(g_bus, 0, sizeof queued);
        memset(g_mix, 0, sizeof queued / sizeof(int16_t) * sizeof(float));
        mix_speech(1024, 0);
        for (int i = 0; i < 1024 * channels; ++i) queued[i] = (int16_t)g_mix[i];
        speech_clip_active = NULL;
        g_speech[SPEECH_INTRO_SMS] = clip;
        speech_play(clip, 0.6f);
        memset(g_bus, 0, sizeof legacy);
        memset(g_mix, 0, sizeof legacy / sizeof(int16_t) * sizeof(float));
        mix_speech(1024, 0);
        int audible = 0;
        for (int i = 0; i < 1024 * channels; ++i) {
            legacy[i] = (int16_t)g_mix[i];
            assert(legacy[i] == queued[i]);
            audible |= legacy[i] != 0;
        }
        assert(audible);
        g_speech[SPEECH_INTRO_SMS] = NULL;
        request(clip, 0);
        memset(g_bus, 0, sizeof queued);
        memset(g_mix, 0, sizeof queued / sizeof(int16_t) * sizeof(float));
        mix_speech(1024, 0);
        for (int i = 0; i < 1024 * channels; ++i) assert(g_mix[i] == 0);
    }
    audio_speech_clip(0, clip);
    audio_speech_clip(1, NULL);
    assert(!speech_clip_pending && locks == 4);
    speech_clip_active = NULL;
    speech_destroy(clip);
    SpeechOutrun *bank=speech_outrun_load(root);assert(bank);
    size_t id;assert(speech_outrun_select_id(bank,0x20,0x200,0,&id));
    Speech *owned=speech_outrun_decode(bank,id);assert(owned);
    audio_speech_owned(1,owned);
    assert(speech_clip_pending==owned && speech_clip_owned==owned);
    audio_speech_owned(1,NULL); /* leave before the callback consumes it */
    assert(!speech_clip_pending && !speech_clip_active && !speech_clip_owned);
    owned=speech_outrun_decode(bank,id);assert(owned);
    audio_speech_owned(1,owned);
    int16_t block[256]={0};g_audio_menu_only=1;
    audio_cb(NULL,(Uint8 *)block,sizeof block);g_audio_menu_only=0;
    assert(speech_clip_active==owned && !speech_clip_pending);
    Speech *replacement=speech_outrun_decode(bank,id);assert(replacement);
    Uint64 before=SDL_GetPerformanceCounter();
    audio_speech_owned(1,replacement);
    double handoff_ms=(SDL_GetPerformanceCounter()-before)*1000.0/SDL_GetPerformanceFrequency();
    assert(!speech_clip_active && speech_clip_pending==replacement);
    audio_speech_owned(1,NULL); /* leave after playback started/replaced */
    assert(!speech_clip_pending && !speech_clip_active && !speech_clip_owned);
    /* A shop's menu-only callback must stop rendering a playing rival line. */
    owned=speech_outrun_decode(bank,id);assert(owned);
    g_speech_volume=1;g_audio_menu_only=1;
    audio_speech_owned(1,owned);
    int heard=0;
    for (int i=0;i<512 && !heard;i++) {
        audio_cb(NULL,(Uint8 *)block,sizeof block);
        for (size_t j=0;j<sizeof block/sizeof block[0];j++) heard|=block[j]!=0;
    }
    assert(heard && speech_clip_active==owned);
    audio_speech_owned(1,NULL);
    assert(!speech_clip_pending && !speech_clip_active && !speech_clip_owned);
    memset(block,1,sizeof block);
    audio_cb(NULL,(Uint8 *)block,sizeof block);
    for (size_t j=0;j<sizeof block/sizeof block[0];j++) assert(!block[j]);
    g_audio_menu_only=0;
    puts("playing rival line detached before the shop mix: PASS");
    audio_speech_owned(0,speech_outrun_decode(bank,id)); /* absent device disposes ownership */
    speech_outrun_destroy(bank);
    printf("owned audio detach/replacement max measured handoff %.3f ms: PASS\n",handoff_ms);
    assert(handoff_ms<2.0);
    puts("outspeech audio: locked requests, shared mono/stereo bus and speech mute: PASS");
    return 0;
}
