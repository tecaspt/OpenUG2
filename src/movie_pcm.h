/* The movie host's PCM ring between the main thread (mpcm_push) and the audio callback
 * (mpcm_fill): lock-free, single producer, single consumer. 32 kHz stereo in, mono or stereo out. */
#ifndef MOVIE_PCM_H
#define MOVIE_PCM_H

#include <stdint.h>

#define MPCM_CAP  32768   /* sample frames: 1 s */
#define MPCM_LEAD 16000   /* kept decoded ahead of the callback: 500 ms */

typedef struct {
    int16_t pcm[MPCM_CAP * 2];
    volatile long head, tail;       /* stream positions, in sample frames */
    volatile int eof;               /* no more sound is coming: silence is not an underrun */
    volatile long underruns;        /* callback buffers that ran dry */
    volatile long missing;          /* output samples of silence in them */
} MoviePcm;

/* Sample frames the producer should push now. */
static inline int mpcm_room(const MoviePcm *r)
{
    long head = r->head, tail = r->tail < head ? r->tail : head;
    long room = MPCM_LEAD - (head - tail);
    return room > 0 ? (int)room : 0;
}

static inline void mpcm_push(MoviePcm *r, const int16_t *stereo, int frames)
{
    long head = r->head;
    for (int i = 0; i < frames; i++) {
        long slot = (head + i) % MPCM_CAP;
        r->pcm[slot * 2] = stereo[i * 2];
        r->pcm[slot * 2 + 1] = stereo[i * 2 + 1];
    }
    r->head = head + frames;        /* slots are filled before the head moves past them */
}

/* Linear resample, fixed point. An empty ring gives silence. */
static inline void mpcm_fill_channels(MoviePcm *r, int16_t *out, int frames, int in_rate, int out_rate, int channels)
{
    const long step = (long)((double)in_rate / out_rate * 65536.0 + 0.5);
    const long head = r->head;
    long long pos = (long long)(r->tail > head ? head : r->tail) << 16;
    int dry = 0;
    for (int i = 0; i < frames; i++, pos += step) {
        const long idx = (long)(pos >> 16);
        const long frac = (long)(pos & 0xffff);
        if (idx >= head) {
            for (int c = 0; c < channels; c++) out[i * channels + c] = 0;
            dry++; continue;
        }
        const long a = idx % MPCM_CAP, b = (idx + 1 < head ? idx + 1 : idx) % MPCM_CAP;
        int left = r->pcm[a * 2] + (int)(((long)(r->pcm[b * 2] - r->pcm[a * 2]) * frac) >> 16);
        int right = r->pcm[a * 2 + 1] + (int)(((long)(r->pcm[b * 2 + 1] - r->pcm[a * 2 + 1]) * frac) >> 16);
        if (channels == 2) { out[2*i] = (int16_t)left; out[2*i+1] = (int16_t)right; }
        else out[i] = (int16_t)((left + right) / 2);
    }
    r->tail = (long)(pos >> 16);
    if (dry && !r->eof) { r->underruns++; r->missing += dry; }
}

/* Legacy mono capture interface uses exactly the same resampler and accounting. */
static inline void mpcm_fill(MoviePcm *r, int16_t *out, int frames, int in_rate, int out_rate)
{
    mpcm_fill_channels(r, out, frames, in_rate, out_rate, 1);
}
#endif
