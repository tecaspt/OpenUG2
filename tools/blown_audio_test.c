/* Offline shared scene-speech lifecycle checks. */
#include <SDL.h>
#include <assert.h>
static int locked;
static void lock_device(SDL_AudioDeviceID device) { (void)device; assert(!locked); locked = 1; }
static void unlock_device(SDL_AudioDeviceID device) { (void)device; assert(locked); locked = 0; }
#define SDL_LockAudioDevice lock_device
#define SDL_UnlockAudioDevice unlock_device
#include "../src/audio.c"
#include "../src/sfx_game.c"

static void drain(void) {
    for (int i = 0; i < 500 && speech_voice(speech_intro); i++) {
        memset(g_bus, 0, sizeof g_bus); memset(g_mix, 0, sizeof g_mix);
        mix_speech(1024, 1);
    }
    assert(!speech_voice(speech_intro));
}
int main(int argc, char **argv) {
    AudioDragFailure cue = {0};
    audio_drag_prepare(&cue, NULL); assert(!cue.clip && !cue.recent[0] && !cue.recent[1]);
    assert(!audio_drag_failure(0, &cue));
    if (argc < 2) { puts("blown audio: installed checks skipped"); return 0; }
    const char *root = argv[1]; g_speech_volume = 1;
    audio_drag_prepare(&cue, root); assert(cue.clip);
    assert(!audio_drag_failure(0, &cue) && cue.clip && !cue.recent[0]);
    audio_drag_prepare(&cue, NULL); assert(!cue.clip && !cue.recent[0] && !cue.recent[1]);
    Speech *intro = speech_load_blown_engine(root, 0); assert(intro);
    audio_intro_speech(1, intro);
    audio_drag_prepare(&cue, root); assert(cue.clip);
    assert(!audio_drag_failure(1, &cue) && cue.clip && speech_intro == intro && !cue.recent[0]);
    output_channels = 1; drain();
    unsigned take = cue.take; Speech *prepared = cue.clip;
    assert(audio_drag_failure(1, &cue));
    assert(!cue.clip && speech_intro == prepared && cue.recent[0] == take + 1);
    assert(!audio_drag_failure(1, &cue));
    Speech *reference = speech_load_blown_engine(root, take); assert(reference && speech_play(reference, 1));
    int16_t block[256] = {0}, expected[256] = {0};
    g_audio_menu_only = 1;
    for (int i = 0; i < 20; i++) audio_cb(NULL, (Uint8 *)block, sizeof block);
    g_audio_menu_only = 0;
    /* A live failure may still own the stream when a replay starts.
     * Hold it across playback and seeking, then resume at the same sample. */
    audio_replay(1, 1);
    for (int i = 0; i < 20; i++) {
        if (i == 10) audio_replay(1, 2);
        memset(g_bus, 0, sizeof g_bus); memset(g_mix, 0, sizeof g_mix);
        mix_speech(256, 1);
        for (int j = 0; j < 256; j++) assert(g_mix[j] == 0);
    }
    audio_replay(1, 0);
    assert(speech_voice(speech_intro));
    memset(g_bus, 0, sizeof g_bus); memset(g_mix, 0, sizeof g_mix);
    mix_speech(256, 1); speech_render(reference, expected, 256);
    assert(fabsf(cue.gain - .622047f) < .00001f);
    for (int i = 0; i < 256; i++) assert(g_mix[i] == expected[i] * cue.gain);
    g_speech_volume = 0;
    for (int step = 0; step < 3; step++) {
        g_sfx_master = step * .5f;
        memset(g_mix, 0, sizeof g_mix); memset(expected, 0, sizeof expected);
        mix_speech(256, 1); speech_render(reference, expected, 256);
        int signal = 0;
        for (int i = 0; i < 256; i++) {
            signal |= expected[i] != 0;
            assert(g_mix[i] == expected[i] * (g_sfx_master * cue.gain));
        }
        assert(signal);
    }
    g_speech_volume = 1;
    speech_destroy(reference);
    int heard = 0;
    for (int i = 0; i < 100 && !heard; i++) {
        memset(g_bus, 0, sizeof g_bus); memset(g_mix, 0, sizeof g_mix); mix_speech(1024, 1);
        for (int j = 0; j < 1024; j++) heard |= g_mix[j] != 0;
    }
    assert(heard); drain(); assert(!audio_drag_failure(1, &cue));
    assert(speech_play(speech_intro, 1)); output_channels = 2; heard = 0;
    for (int i = 0; i < 100 && !heard; i++) {
        memset(g_bus, 0, sizeof g_bus); memset(g_mix, 0, sizeof g_mix); mix_speech(1024, 1);
        for (int j = 0; j < 1024; j++) { assert(g_mix[2*j] == g_mix[2*j+1]); heard |= g_mix[2*j] != 0; }
    }
    assert(heard); audio_intro_speech(1, NULL); assert(!speech_intro && !scene_effect);
    for (int i = 0; i < 12; i++) {
        unsigned last = cue.recent[0], prior = cue.recent[1];
        audio_drag_prepare(&cue, root); assert(cue.clip);
        assert(cue.take + 1 != last && cue.take + 1 != prior);
        assert(audio_drag_failure(1, &cue) && !cue.clip);
        assert(cue.recent[0] == cue.take + 1 && cue.recent[1] == last);
        audio_intro_speech(1, NULL); assert(!speech_intro && !scene_effect);
    }
    audio_drag_prepare(&cue, root); assert(cue.clip);
    assert(audio_drag_failure(1, &cue)); audio_intro_speech(1, NULL);
    audio_drag_prepare(&cue, NULL); assert(!cue.clip && !locked);
    puts("blown audio: PASS"); return 0;
}
