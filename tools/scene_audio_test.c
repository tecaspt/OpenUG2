/* Installed scene effects, shared history and callback ownership. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include "speech.h"

static int locked, reads, drag_missing = -1;
static int camera_reads, fail_play;
static void lock_device(SDL_AudioDeviceID dev) { assert(dev && !locked); locked = 1; }
static void unlock_device(SDL_AudioDeviceID dev) { assert(dev && locked); locked = 0; }
static Speech *read_storm(const char *root, unsigned option, unsigned take) {
    assert(!locked);
    ++reads;
    return speech_load_thunder(root, option, take);
}
static Speech *read_camera(const char *root, unsigned take) {
    assert(!locked);
    ++camera_reads;
    return speech_load_crash_camera(root, take);
}
static int start_clip(Speech *clip, float volume) {
    if (fail_play) { assert(locked); return 0; }
    return speech_play(clip, volume);
}
static Speech *read_failure(const char *root, unsigned take) {
    assert(!locked);
    return (int)take == drag_missing ? NULL : speech_load_blown_engine(root, take);
}
static void free_speech(Speech *clip) { assert(!locked); speech_destroy(clip); }
#define SDL_LockAudioDevice lock_device
#define SDL_UnlockAudioDevice unlock_device
#define speech_load_thunder read_storm
#define speech_load_crash_camera read_camera
#define speech_play start_clip
#define speech_load_blown_engine read_failure
#define speech_destroy free_speech
#include "../src/audio.c"
#include "../src/sfx_game.c"
#undef speech_load_thunder
#undef speech_load_crash_camera
#undef speech_play
#undef speech_load_blown_engine
#undef speech_destroy

static AudioSceneStart tick(AudioSceneEffects *cue, const char *root, float dt, float rain) {
    return audio_scene_frame(1, cue, root, dt, rain, 0, 0, 1, 1, 1);
}
static void same_draw(SceneDraw a, SceneDraw b) {
    assert(a.rng == b.rng);
    for (int i = 0; i < 4; i++) assert(a.recent[i] == b.recent[i]);
}
static void held(const AudioSceneEffects *cue, const AudioSceneEffects *before) {
    same_draw(cue->draw, before->draw);
    assert(cue->clock.elapsed == before->clock.elapsed && cue->clock.count == before->clock.count);
    assert(cue->clock.delay == before->clock.delay && cue->delay_seed == before->delay_seed);
    assert(cue->speech_gate.level == before->speech_gate.level);
}

enum { FRAMES = 512 };
static void movie(void *user, int16_t *out, int frames) {
    *(int *)user += frames;
    memset(out, 0, (size_t)frames * 2 * sizeof *out);
}
static void clear_bus(void) {
    memset(g_mix, 0, sizeof g_mix);
    memset(g_bus, 0, sizeof g_bus);
}
/* Compare with a separately decoded cursor, including the first sample
 * after a replay, seek or pause. The weather level already contains SFX. */
static void compare_blocks(Speech *ref, float gain, int blocks) {
    int signal = 0, stereo = 0;
    for (int b = 0; b < blocks; b++) {
        int16_t pcm[2 * FRAMES] = {0};
        clear_bus();
        mix_speech(FRAMES, 1);
        speech_render_stereo(ref, pcm, FRAMES);
        for (int i = 0; i < 2 * FRAMES; i++) {
            assert(g_mix[i] == pcm[i] * gain);
            signal |= pcm[i] != 0;
            if (i & 1) stereo |= pcm[i] != pcm[i-1];
        }
    }
    assert(signal && stereo);
}

static void failure_and_pending(const char *root) {
    AudioSceneEffects cue = {.draw.rng=0x456u, .delay_seed=7};
    SceneDraw initial = cue.draw;
    assert(tick(&cue, root, 1, .25f) == AUDIO_SCENE_NONE);
    assert(audio_scene_frame(1, &cue, root, 1, .6f, 1, 0, 1, 1, 1) == AUDIO_SCENE_NONE);
    assert(cue.clock.elapsed == 2 && !cue.clock.count);
    assert(tick(&cue, root, .02f, .5f) == AUDIO_SCENE_HEAVY);
    assert(!speech_intro && scene_effect == SCENE_THUNDER_PENDING && reads == 0);
    assert(cue.clock.count == 1 && cue.clock.delay == 32);
    audio_end_intro(1);
    assert(scene_effect == SCENE_THUNDER_PENDING);
    assert(tick(&cue, root, 40, 0) == AUDIO_SCENE_NONE);
    for (int i = 0; i < 33; ++i) assert(!tick(&cue, root, .025f, .4f));
    assert(!speech_intro && !reads && cue.clock.count == 1);
    same_draw(cue.draw, initial);

    audio_drag_prepare(&cue, root);
    assert(cue.drag_ready);
    assert(audio_drag_failure(1, &cue));
    assert(!cue.drag_ready && scene_effect == SCENE_DRAG && speech_voice(speech_intro));
    audio_end_intro(1);
    assert(scene_effect == SCENE_DRAG && speech_voice(speech_intro));
    SceneDraw next = initial;
    assert(scene_draw(&next, 4) == cue.take);
    same_draw(cue.draw, next);
    cue.clock = (ThunderClock){0};
    uint32_t previous_seed = cue.delay_seed;
    assert(!tick(&cue, root, .02f, .3f));
    assert(cue.delay_seed == previous_seed && !reads && !cue.clock.count);
    assert(scene_effect == SCENE_DRAG && speech_voice(speech_intro));
    audio_intro_speech(1, NULL);
    assert(!tick(&cue, "missing-scene-files", .02f, .4f));
    assert(!speech_intro && scene_effect == SCENE_INTRO && reads == 1);
    same_draw(cue.draw, next);

    /* A damaged take does not cause a different ordinal to be picked. */
    SceneDraw trial = next;
    drag_missing = (int)scene_draw(&trial, 4);
    audio_drag_prepare(&cue, root);
    assert(cue.drag_ready && !audio_drag_failure(1, &cue));
    assert(!cue.drag_ready && !speech_intro);
    for (int i = 0; i < 4; i++) assert(!cue.drag[i]);
    same_draw(cue.draw, next);
    drag_missing = -1;
}

static void playback(const char *root) {
    AudioSceneEffects cue = {.draw.rng=0x31415926u, .delay_seed=19};
    Speech *intro = speech_load_blown_engine(root, 0);
    assert(intro);
    audio_intro_speech(1, intro);
    int prior = reads;
    assert(!tick(&cue, root, .02f, .7f));
    assert(reads == prior && speech_intro == intro && !cue.draw.recent[0]);
    audio_end_intro(1);
    assert(!speech_intro);
    audio_drag_prepare(&cue, root);
    SceneDraw want = cue.draw;
    unsigned take = scene_draw(&want, 9);
    assert(tick(&cue, root, .02f, .4f) == AUDIO_SCENE_LIGHT);
    assert(cue.take == take && cue.drag_ready && reads == prior+1);
    same_draw(cue.draw, want);
    Speech *voice = speech_intro;
    assert(scene_effect == SCENE_THUNDER && speech_voice(voice));
    assert(!audio_drag_failure(1, &cue) && cue.drag_ready);
    audio_end_intro(1);
    assert(speech_intro == voice && !audio_speech_playing(1));
    float reference = game_mix->scene.engine_gain;
    assert(reference > 0 && scene_effect_gain == 47/(127.f*reference));
    Speech *ref = speech_load_thunder(root, 0, take);
    assert(ref && speech_play(ref, 1));
    output_channels = 2;
    compare_blocks(ref, scene_effect_gain, 40);

    AudioSceneEffects before = cue;
    int16_t pcm[2 * FRAMES] = {0};
    int delivered = 0;
    AudioSink sink = {.user=&delivered, .fill=movie};
    audio_attach_sink(1, &sink);
    assert(!tick(&cue, root, .5f, .35f));
    audio_cb(NULL, (Uint8 *)pcm, sizeof pcm);
    assert(delivered == FRAMES);
    audio_attach_sink(1, NULL);
    g_audio_menu_only = 1;
    for (int j = 0; j < 5; j++) {
        assert(!tick(&cue, root, .5f, .7f));
        audio_cb(NULL, (Uint8 *)pcm, sizeof pcm);
    }
    g_audio_menu_only = 0;
    audio_replay(1, 1);
    for (int i = 0; i < 6; i++) {
        if (i == 3) audio_replay(1, 2);
        assert(!tick(&cue, root, 1, .38f));
        clear_bus(); mix_speech(FRAMES, 1);
        for (int j = 0; j < 2 * FRAMES; j++) assert(g_mix[j] == 0);
    }
    audio_replay(1, 0);
    held(&cue, &before);
    compare_blocks(ref, 47/(127.f*reference), 3);
    g_sfx_master = .5f;
    assert(!audio_scene_frame(1, &cue, root, .02f, .3f, 0, 0, 1, .5f, 1));
    assert(scene_effect_gain == 23/(127.f*reference));
    compare_blocks(ref, scene_effect_gain, 3);
    g_sfx_master = 0;
    compare_blocks(ref, 0, 3);
    g_sfx_master = 1;
    Speech *talk = speech_load_blown_engine(root, 2);
    assert(talk && speech_play(talk, 1));
    g_speech[SPEECH_INTRO_SMS] = talk;
    assert(!tick(&cue, root, .12f, 0));
    assert(scene_effect_gain == 16/(127.f*reference));
    compare_blocks(ref, scene_effect_gain, 3);
    g_speech[SPEECH_INTRO_SMS] = NULL;
    speech_destroy(talk);
    /* The falling edge ends the attack. The next 17 ticks release it. */
    assert(!tick(&cue, root, 1.f/60, 0));
    assert(scene_effect_gain == 16/(127.f*reference));
    assert(!tick(&cue, root, 8.f/60, 0));
    assert(scene_effect_gain > 16/(127.f*reference) && scene_effect_gain < 47/(127.f*reference));
    assert(!tick(&cue, root, 9.f/60, 0));
    assert(scene_effect_gain == 47/(127.f*reference));
    compare_blocks(ref, scene_effect_gain, 3);
    speech_destroy(ref);
    for (int i = 0; i < 900 && speech_voice(voice); i++) {
        clear_bus(); mix_speech(FRAMES, 1);
    }
    assert(!speech_voice(voice) && !locked);
    assert(!tick(&cue, root, .02f, 0));
    assert(!speech_intro && scene_effect == SCENE_INTRO && cue.drag_ready);
    same_draw(cue.draw, want);
    unsigned failure = scene_draw(&want, 4);
    Speech *expected = cue.drag[failure];
    assert(audio_drag_failure(1, &cue));
    assert(speech_intro == expected && cue.take == failure && !cue.drag_ready);
    same_draw(cue.draw, want);
    for (int i = 0; i < 500 && speech_voice(expected); i++) {
        clear_bus(); mix_speech(FRAMES, 1);
    }
    assert(!speech_voice(expected));
    assert(!tick(&cue, root, .02f, 0));
    assert(!speech_intro && scene_effect == SCENE_INTRO && !locked);

    cue.clock = (ThunderClock){0};
    assert(tick(&cue, root, .02f, .7f) == AUDIO_SCENE_HEAVY);
    intro = speech_load_blown_engine(root, 1);
    assert(intro);
    audio_intro_speech(1, intro);
    assert(scene_effect == SCENE_INTRO && speech_intro == intro);
    audio_end_intro(1);
    assert(!speech_intro && !locked);
    same_draw(cue.draw, want);
}

static AudioSceneStart camera_tick(AudioSceneEffects *cue, const char *root, float rain) {
    return audio_scene_frame(1, cue, root, .02f, rain, 0, 1, 1, 1, 1);
}

static void crash_playback(const char *root) {
    AudioSceneEffects cue = {.draw.rng=0x519u, .delay_seed=23};
    SceneDraw want = cue.draw;
    int seen = camera_reads;
    assert(!camera_tick(NULL, root, .4f));
    assert(!camera_tick(&cue, NULL, 0));
    assert(!audio_scene_frame(1, &cue, root, .02f, .4f, 1, 1, 1, 1, 1));
    assert(!speech_intro && camera_reads == seen);
    Speech *intro = speech_load_blown_engine(root, 1);
    assert(intro);
    audio_intro_speech(1, intro);
    assert(!camera_tick(&cue, root, .4f));
    assert(speech_intro == intro && speech_voice(intro) && camera_reads == seen);
    same_draw(cue.draw, want);
    audio_end_intro(1);

    /* A real thunder voice survives a failed read or failed start. */
    assert(tick(&cue, root, .02f, .4f) == AUDIO_SCENE_LIGHT);
    assert(scene_draw(&want, SPEECH_THUNDER_TAKES) == cue.take);
    Speech *storm = speech_intro;
    assert(storm && scene_effect == SCENE_THUNDER);
    assert(!camera_tick(&cue, "missing-scene-files", 0));
    ++seen;
    assert(camera_reads == seen && speech_intro == storm && speech_voice(storm));
    same_draw(cue.draw, want);
    fail_play = 1;
    assert(!camera_tick(&cue, root, 0));
    fail_play = 0;
    ++seen;
    assert(camera_reads == seen && speech_intro == storm && speech_voice(storm));
    assert(scene_effect == SCENE_THUNDER);
    same_draw(cue.draw, want);

    GameplayMix no_crash = *game_mix;
    const GameplayMix *saved = game_mix;
    no_crash.scene.has_crash = 0;
    game_mix = &no_crash;
    assert(!camera_tick(&cue, root, 0));
    game_mix = saved;
    assert(camera_reads == seen && speech_intro == storm && speech_voice(storm));
    same_draw(cue.draw, want);

    /* The camera can take the shared stream once. A second request is blocked. */
    unsigned take = scene_draw(&want, SPEECH_CRASH_TAKES);
    assert(camera_tick(&cue, root, 0) == AUDIO_SCENE_CRASH);
    Speech *camera = speech_intro;
    assert(camera && scene_effect == SCENE_CRASH && speech_voice(camera));
    ++seen;
    assert(camera_reads == seen && cue.take == take);
    same_draw(cue.draw, want);
    assert(!camera_tick(&cue, root, .4f));
    audio_end_intro(1);
    assert(camera_reads == seen && speech_intro == camera && speech_voice(camera));
    assert(!audio_speech_playing(1));
    same_draw(cue.draw, want);
    float reference = game_mix->scene.engine_gain;
    assert(reference > 0 && scene_effect_gain == 56/(127.f*reference));
    Speech *ref = speech_load_crash_camera(root, take);
    assert(ref && speech_play(ref, 1));
    output_channels = 2;
    compare_blocks(ref, scene_effect_gain, 36);

    AudioSceneEffects before = cue;
    int delivered = 0;
    AudioSink sink = {.user=&delivered, .fill=movie};
    audio_attach_sink(1, &sink);
    assert(!camera_tick(&cue, root, .4f));
    audio_attach_sink(1, NULL);
    g_audio_menu_only = 1;
    assert(!camera_tick(&cue, root, .4f));
    g_audio_menu_only = 0;
    audio_replay(1, 1);
    assert(!camera_tick(&cue, root, .4f));
    clear_bus(); mix_speech(FRAMES, 1);
    for (int i = 0; i < 2 * FRAMES; i++) assert(!g_mix[i]);
    audio_replay(1, 0);
    held(&cue, &before);
    compare_blocks(ref, scene_effect_gain, 4);
    assert(!audio_scene_frame(1, &cue, root, .02f, .4f, 0, 0, 1, .5f, 1));
    assert(scene_effect_gain > 0 && scene_effect_gain < 56/(127.f*reference));
    compare_blocks(ref, scene_effect_gain, 4);
    g_sfx_master = 0;
    compare_blocks(ref, 0, 4);
    g_sfx_master = 1;

    /* Exiting the camera leaves the clip on the ordinary output clock. */
    assert(!tick(&cue, root, .02f, 0));
    assert(scene_effect_gain == 56/(127.f*reference));
    compare_blocks(ref, scene_effect_gain, 4);
    for (int i = 0; i < 500 && speech_voice(camera); i++) {
        clear_bus(); mix_speech(FRAMES, 1);
    }
    assert(!speech_voice(camera));
    assert(!tick(&cue, root, .02f, 0));
    assert(!speech_intro && scene_effect == SCENE_INTRO && !locked);
    speech_destroy(ref);
    same_draw(cue.draw, want);

    /* A pending heavy request and a playing Drag failure can each yield. */
    cue.clock = (ThunderClock){0};
    assert(tick(&cue, root, .02f, .7f) == AUDIO_SCENE_HEAVY);
    assert(scene_effect == SCENE_THUNDER_PENDING && !speech_intro);
    assert(camera_tick(&cue, root, 0) == AUDIO_SCENE_CRASH);
    assert(scene_draw(&want, SPEECH_CRASH_TAKES) == cue.take);
    same_draw(cue.draw, want);
    audio_intro_speech(1, NULL);
    audio_drag_prepare(&cue, root);
    assert(audio_drag_failure(1, &cue) && scene_effect == SCENE_DRAG);
    assert(scene_draw(&want, 4) == cue.take);
    assert(camera_tick(&cue, root, 0) == AUDIO_SCENE_CRASH);
    assert(scene_draw(&want, SPEECH_CRASH_TAKES) == cue.take);
    assert(scene_effect == SCENE_CRASH && speech_voice(speech_intro));
    same_draw(cue.draw, want);
    audio_intro_speech(1, NULL);

    /* A coincident wet attempt is consumed without selecting a storm. */
    cue.clock = (ThunderClock){0};
    uint32_t previous_seed = cue.delay_seed;
    int storms = reads;
    assert(camera_tick(&cue, root, .4f) == AUDIO_SCENE_CRASH);
    assert(scene_draw(&want, SPEECH_CRASH_TAKES) == cue.take);
    assert(cue.delay_seed == previous_seed && !cue.clock.count && reads == storms);
    same_draw(cue.draw, want);
    audio_intro_speech(1, NULL);
    assert(!speech_intro && !locked);
}

int main(int argc, char **argv) {
    AudioSceneEffects cue = {0};
    assert(!audio_scene_frame(0, &cue, NULL, 1, 1, 0, 0, 1, 1, 1));
    assert(!tick(NULL, NULL, 1, 1));
    assert(!tick(&cue, NULL, 0, .35f) && !tick(&cue, NULL, NAN, .6f));
    assert(!cue.clock.elapsed && !reads && !locked);
    /* Before a valid map is available even a wet attempt stays silent. */
    assert(!tick(&cue, "no-controls", .02f, .4f));
    assert(cue.clock.count == 1 && !reads && !speech_intro && !locked);
    if (argc < 2) { puts("SKIP installed scene checks: no sound data"); return 0; }
    audio_mix_levels_load(argv[1]);
    assert(game_mix->scene.engine_gain > 0);
    failure_and_pending(argv[1]);
    playback(argv[1]);
    crash_playback(argv[1]);
    puts("scene effects: crash camera, shared draws, pending, stereo, ducking, pause and replay PASS");
    return 0;
}
