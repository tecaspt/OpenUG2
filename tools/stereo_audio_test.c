/* Offline tests for stereo placement, callback framing, and the linked peak guard. */
#include <SDL.h>
#include <assert.h>
static int open_case, open_calls, close_calls;
static SDL_AudioDeviceID test_open(const char *device, int capture, const SDL_AudioSpec *want,
                                    SDL_AudioSpec *got, int allowed)
{
    (void)device; (void)capture;
    open_calls++;
    if (open_case == 3 && open_calls == 1) return 0;
    *got = *want;
    if (allowed == SDL_AUDIO_ALLOW_CHANNELS_CHANGE) got->channels = open_case == 1 ? 1 : open_case == 2 ? 6 : 2;
    return 1;
}
static void test_close(SDL_AudioDeviceID device) { (void)device; close_calls++; }
static void test_pause(SDL_AudioDeviceID device, int pause) { (void)device; (void)pause; }
#define SDL_OpenAudioDevice test_open
#define SDL_CloseAudioDevice test_close
#define SDL_PauseAudioDevice test_pause
#include "../src/audio.c"
#include "../src/sfx_game.c"
#include <assert.h>

static int mono_music(void *unused, int16_t *out, int frames, float gain)
{
    (void)unused;
    for (int i = 0; i < frames; i++) out[i] = (int16_t)((i % 127 - 63) * 120 * gain);
    return 0;
}
static int stereo_music(void *unused, int16_t *out, int frames, float gain)
{
    (void)unused;
    for (int i = 0; i < frames; i++) {
        out[2*i] = (int16_t)((i % 127 - 63) * 120 * gain);
        out[2*i+1] = out[2*i];
    }
    return 0;
}
static int city_sound(void *unused, int16_t *out, int frames, float gain)
{
    (void)unused;
    assert(gain == 0);
    for (int i = 0; i < frames * output_channels; i++) out[i] = (int16_t)(1000 + i);
    return 1;
}
static void test_stream_gain(void)
{
    for (int c = 1; c <= 2; c++) {
        output_channels = c;
        g_music_render = city_sound;
        g_music_render_stereo = city_sound;
        g_music_gain_game = 0;
        memset(g_mix, 0, sizeof g_mix);
        mix_music(8, 0, .25f);
        for (int j = 0; j < 8 * c; j++) assert(g_mix[j] == 1000 + j && g_bus[j] == 0);
        g_music_render = mono_music;
        g_music_render_stereo = stereo_music;
        g_music_gain_game = .5f;
        mix_music(8, 0, .25f);
        for (int j = 0; j < 8 * c; j++)
            assert(g_mix[j] == 1000 + j + (j / c - 63) * 15 && g_bus[j] == 0);
    }
    g_music_render = g_music_render_stereo = NULL;
    g_music_gain_game = 1;
}
static void test_pan(void)
{
    float l, r, a, b;
    const float pi = 3.14159265358979323846f;
    audio_pan_gains(0, &l, &r); assert(l == 1 && r == 1);
    audio_pan_gains(pi, &l, &r); assert(fabsf(l-1) < 1e-6f && fabsf(r-1) < 1e-6f);
    audio_pan_gains(pi/2, &l, &r); assert(fabsf(l) < 1e-6f && fabsf(r-sqrtf(2)) < 1e-6f);
    audio_pan_gains(-pi/2, &l, &r); assert(fabsf(r) < 1e-6f && fabsf(l-sqrtf(2)) < 1e-6f);
    audio_pan_gains(.7f, &l, &r); audio_pan_gains(-.7f, &a, &b);
    assert(fabsf(l-b) < 1e-6f && fabsf(r-a) < 1e-6f);
    audio_pan_gains(pi-.7f, &a, &b);
    assert(fabsf(l-a) < 1e-6f && fabsf(r-b) < 1e-6f);
}
static void test_center(void)
{
    enum { N = 1024 };
    int16_t mono[N], stereo[2*N];
    g_audio_menu_only = 1; g_music_render = mono_music; g_music_render_stereo = stereo_music;
    g_mix_guard = 1; output_channels = 1;
    audio_cb(NULL, (Uint8 *)mono, sizeof mono);
    g_mix_guard = 1; output_channels = 2;
    Sint64 before = g_audio_produced;
    audio_cb(NULL, (Uint8 *)stereo, sizeof stereo);
    assert(g_audio_produced - before == N);
    for (int i = 0; i < N; i++) assert(stereo[2*i] == mono[i] && stereo[2*i+1] == mono[i]);
    g_music_render = NULL; g_music_render_stereo = NULL; g_audio_menu_only = 0;
}
static void test_guard(void)
{
    enum { N = 1024 };
    int16_t out[2*N]; output_channels = 2; g_mix_guard = 1;
    for (int i = 0; i < N; i++) { g_mix[2*i] = 64000; g_mix[2*i+1] = 10000; }
    mix_out(out, N, 1);
    assert(out[2*(N-1)] == 32000);
    assert(out[2*(N-1)+1] == 5000);
    assert(g_mix_guard == .5f);
    for (int i = 88; i < N; i++) assert(out[2*i+1] == 5000);
    g_mix_guard = 1;
}
static void test_voice_routes(void)
{
    static int16_t samples[2] = {12000, 12000};
    const float pi = 3.14159265358979323846f;
    float block[16] = {0};
    output_channels = 2; g_audio_spatial_enabled = 1;
    memset(opp_voice, 0, sizeof opp_voice); opp_voices = 1; opp_fresh = 100;
    OpponentVoice *v = &opp_voice[0];
    AudioSampleBand band = {.samples = samples, .sample_count = 2, .srate = 44100};
    v->bands.idle_band = band;
    for (int i = 0; i < 3; i++) v->bands.accel_bands[i] = v->bands.decel_bands[i] = band;
    v->bands.sample_mode = 1; v->rpm_min = 1000; v->rpm_max = 8000; v->detune = 1;
    v->gain = v->cur_gain = 1; v->pitch = v->cur_pitch = 1; v->cutoff = 20000;
    audio_opponent_pan(0, pi / 2);
    opponents_render(block, 8, 1);
    for (int i = 0; i < 8; i++) { assert(fabsf(block[2*i]) < .001f); assert(block[2*i+1] > 100); }
    memset(block, 0, sizeof block); audio_opponent_pan(0, 0);
    opponents_render(block, 8, 1);
    for (int i = 0; i < 8; i++) assert(block[2*i] == block[2*i+1] && block[2*i] > 100);

    memset(&trf_bank, 0, sizeof trf_bank); memset(trf_voice, 0, sizeof trf_voice);
    trf_bank.loaded = 1; trf_bank.loop[0] = (TrsLoop){.frames=2, .rate=44100};
    trf_loop[0] = samples; trf_fresh = 100;
    TrafficVoice *t = &trf_voice[0];
    t->serial = t->cur_serial = 2; t->rate = t->cur_rate = 1;
    t->gain = t->cur_gain = 1; t->volume = t->cur_volume = t->target = 1;
    audio_traffic_pan(0, -pi / 2); memset(block, 0, sizeof block);
    traffic_render(block, 8, 1);
    for (int i = 0; i < 8; i++) { assert(block[2*i] > 100); assert(fabsf(block[2*i+1]) < .001f); }
    g_audio_spatial_enabled = 1; output_channels = 1;
    memset(block, 0, sizeof block); traffic_render(block, 8, 1);
    for (int i = 0; i < 8; i++) assert(block[i] > 100);
    output_channels = 2; g_audio_spatial_enabled = 0; memset(block, 0, sizeof block);
    traffic_render(block, 8, 1);
    for (int i = 0; i < 8; i++) assert(block[2*i] == block[2*i+1] && block[2*i] > 100);
}

static void test_negotiation(void)
{
    for (open_case = 0; open_case < 4; open_case++) {
        open_calls = close_calls = 0;
        assert(audio_init() == 1);
        assert(output_channels == (open_case == 1 || open_case == 3 ? 1 : 2));
        assert(g_audio_callback_spec.channels == output_channels);
        assert(open_calls == (open_case >= 2 ? 2 : 1));
        assert(close_calls == (open_case == 2));
    }
}
static int sink_seen_frames, sink_seen_channels;
static void test_sink_fill(void *user, int16_t *out, int frames)
{
    (void)user;
    sink_seen_frames = frames; sink_seen_channels = audio_output_channels();
    for (int i = 0; i < frames * sink_seen_channels; i++) out[i] = (int16_t)(i + 1);
}
static void test_sink(void)
{
    int16_t out[16];
    g_audio_sink.fill = test_sink_fill;
    for (int c = 1; c <= 2; c++) {
        output_channels = c; sink_seen_frames = 0;
        audio_cb(NULL, (Uint8 *)out, 8 * c * (int)sizeof *out);
        assert(sink_seen_frames == 8 && sink_seen_channels == c);
        assert(out[8*c-1] == 8*c);
    }
    g_audio_sink.fill = NULL;
}

static void test_limited_center(void)
{
    int16_t mono[1024], stereo[2048];
    output_channels=1;g_mix_guard=1;
    for (int i=0;i<1024;i++) g_mix[i]=64000;
    mix_out(mono,1024,1);
    output_channels=2;g_mix_guard=1;
    for (int i=0;i<2048;i++) g_mix[i]=64000;
    mix_out(stereo,1024,1);
    for (int i=0;i<1024;i++) assert(stereo[2*i]==mono[i] && stereo[2*i+1]==mono[i]);
    g_mix_guard=1;
}

int main(void)
{
    test_pan(); test_center(); test_stream_gain(); test_guard(); test_limited_center(); test_voice_routes(); test_negotiation(); test_sink();
    puts("stereo audio: angular pan, centre fold-down, voice routes, negotiation, sink and shared peak guard: PASS");
    return 0;
}
