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

static void empty(const AudioSceneEffects *cue) {
    for (int i = 0; i < 4; i++) assert(!cue->drag[i]);
}

int main(int argc, char **argv) {
    AudioSceneEffects cue = {0};
    audio_drag_prepare(&cue, NULL);
    empty(&cue); assert(!cue.drag_ready && !cue.draw.recent[0] && !cue.draw.recent[1]);
    assert(!audio_drag_failure(0, &cue));
    if (argc < 2) { puts("blown audio: installed checks skipped"); return 0; }

    const char *root = argv[1]; g_speech_volume = 1;
    audio_drag_prepare(&cue, root);
    assert(cue.drag_ready);
    for (int i = 0; i < 4; i++) assert(cue.drag[i]);
    assert(!cue.draw.recent[0] && !cue.draw.recent[1]);
    SceneDraw before = cue.draw;
    assert(!audio_drag_failure(0, &cue) && cue.drag_ready);
    assert(!memcmp(&cue.draw, &before, sizeof before));
    audio_drag_prepare(&cue, NULL);
    empty(&cue); assert(!cue.drag_ready);

    Speech *intro = speech_load_blown_engine(root, 0); assert(intro);
    audio_intro_speech(1, intro);
    audio_drag_prepare(&cue, root);
    assert(cue.drag_ready);
    for (int i = 0; i < 4; i++) assert(cue.drag[i]);
    before = cue.draw;
    assert(!audio_drag_failure(1, &cue) && speech_intro == intro && cue.drag_ready);
    assert(!memcmp(&cue.draw, &before, sizeof before));
    output_channels = 1; drain();

    SceneDraw next = cue.draw;
    unsigned want = scene_draw(&next, 4);
    Speech *prepared = cue.drag[want];
    assert(prepared);
    float gain = cue.gain;
    assert(audio_drag_failure(1, &cue));
    assert(cue.take == want && !cue.drag_ready && speech_intro == prepared);
    for (int i = 0; i < 4; i++) assert(!cue.drag[i]);
    assert(!memcmp(&cue.draw, &next, sizeof next));

    assert(!audio_drag_failure(1, &cue));
    Speech *reference = speech_load_blown_engine(root, want); assert(reference && speech_play(reference, 1));
    int16_t block[256] = {0}, expected[256] = {0};
    g_audio_menu_only = 1;
    for (int i = 0; i < 20; i++) audio_cb(NULL, (Uint8 *)block, sizeof block);
    g_audio_menu_only = 0;
    /* Playback and seeking must hold a live failure at the same sample. */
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
    assert(fabsf(gain - .622047f) < .00001f);
    for (int i = 0; i < 256; i++) assert(g_mix[i] == expected[i] * gain);
    g_speech_volume = 0;
    for (int step = 0; step < 3; step++) {
        g_sfx_master = step * .5f;
        memset(g_mix, 0, sizeof g_mix); memset(expected, 0, sizeof expected);
        mix_speech(256, 1); speech_render(reference, expected, 256);
        int signal = 0;
        for (int i = 0; i < 256; i++) {
            signal |= expected[i] != 0;
            assert(g_mix[i] == expected[i] * (g_sfx_master * gain));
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
        unsigned last[4];
        for (int k = 0; k < 4; k++) last[k] = cue.draw.recent[k];
        audio_drag_prepare(&cue, root);
        assert(cue.drag_ready);
        for (int k = 0; k < 4; k++) assert(cue.drag[k]);
        SceneDraw expected_draw = cue.draw;
        unsigned expected_take = scene_draw(&expected_draw, 4);
        Speech *selected = cue.drag[expected_take];
        assert(selected);
        assert(expected_take + 1 != last[0] && expected_take + 1 != last[1]);
        assert(audio_drag_failure(1, &cue));
        assert(cue.take == expected_take && !cue.drag_ready && speech_intro == selected);
        for (int k = 0; k < 4; k++) assert(!cue.drag[k]);
        assert(!memcmp(&cue.draw, &expected_draw, sizeof expected_draw));
        assert(cue.draw.recent[0] == expected_take + 1);
        for (int k = 1; k < 4; k++) assert(cue.draw.recent[k] == last[k - 1]);
        audio_intro_speech(1, NULL); assert(!speech_intro && !scene_effect);
    }
    audio_drag_prepare(&cue, root); assert(cue.drag_ready);
    assert(audio_drag_failure(1, &cue)); audio_intro_speech(1, NULL);
    audio_drag_prepare(&cue, NULL); empty(&cue); assert(!cue.drag_ready && !locked);
    puts("blown audio: PASS"); return 0;
}
