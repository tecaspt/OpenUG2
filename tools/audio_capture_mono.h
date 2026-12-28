/* Existing mono evidence formats now capture the stereo callback and explicitly fold it.
 * Include after audio.c. Never installed in the game; caller owns/pauses any device. */
#ifndef AUDIO_CAPTURE_MONO_H
#define AUDIO_CAPTURE_MONO_H
#ifndef AUDIO_CAPTURE_LEGACY
static void audio_capture_mono_cb(void *user, Uint8 *stream, int len)
{
    int16_t stereo[2048], *mono = (int16_t *)stream;
    int frames = len / (int)sizeof *mono, saved_channels = output_channels;
    output_channels = 2;
    while (frames > 0) {
        int n = frames < 1024 ? frames : 1024;
        audio_cb(user, (Uint8 *)stereo, n * 2 * (int)sizeof *stereo);
        for (int i = 0; i < n; i++) mono[i] = (int16_t)(((int)stereo[2*i] + stereo[2*i+1]) / 2);
        mono += n; frames -= n;
    }
    output_channels = saved_channels;
}
#define audio_cb audio_capture_mono_cb
#endif
#endif
