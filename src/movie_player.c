/* movie_player.c - drives ea_movie + vp6 + ea_adpcm into a clocked video frame and a
 * pullable PCM queue.  See movie_player.h.  No SDL, no GL, no game headers.
 *
 * Container facts this design rests on (measured over all 32 retail movies; recorded in
 * docs/parity/M3-VP6.md "Player"):
 *   - Video and audio packets interleave: MV0K, SCDl, MV0F, SCDl, ... The first audio
 *     packet sits between video packets 1 and 2, so frame 0 is the only frame that can be
 *     decoded before any of its sound is in hand.
 *   - Packets are NOT a constant 1280 samples (1288 for the first, 280-1372 later), so the
 *     streams cannot be tied by a samples-per-frame constant.  File order is the relation
 *     that is exact: queueing each SCDl payload whole and in order reproduces the reference
 *     decode byte for byte (a frame slot with no packet contributes no samples, instead of
 *     shifting the whole soundtrack as frame-based padding would).
 *   - A movie can hold fewer audio packets than frames (Scene01_en 4469 vs 4545,
 *     StreetXTut_en 825 vs 961), and those gaps are spread through the file, not only at
 *     the end.  Retail never has two such frames in a row.
 *
 * Index convention: `visual_frame` is the number of video packets decoded, and frame k is
 * the one shown while floor(t*fps) == k, so the frame index is visual_frame - 1 and frame
 * k is reached when visual_frame == k + 1.  mp_current_frame() reports that index.
 *
 * Sync model: the host's clock (`now_seconds`) paces the video and nothing else, so
 * mp_step() always lands on frame floor(t*fps), however far the time jumps ahead.  The
 * audio queue only ever bounds *memory*: the pump walks the file until the picture is
 * where the clock says it should be and until the queue holds MP_AUDIO_LEAD seconds of
 * not-yet-handed-out sound, and if the queue is already full it drops the OLDEST queued
 * sound rather than refusing to decode.  A drain-starved host therefore degrades to
 * "the first second of a jump is skipped", never to "the picture stops moving" - and a
 * host that drains normally never fills the queue (a full second of slack against a
 * 64 ms callback), so its soundtrack is never touched.  Because audio and video gaps are
 * the same frames, the pump walks through a gap in the same call.
 *
 * Locking: one mutex guards the decode state *and* the PCM queue, so mp_step() (main
 * thread) and mp_take_audio() (audio callback) may run at the same time.  The callback
 * waits on that lock for the length of one frame decode (0.5-3 ms on a Pi 5 for a
 * 512x512 VP6 frame, ~20x less than the 64 ms period of the 2048-sample callback
 * tools/movie_play.c asks SDL for).  ea_adpcm_r3_decode() also keeps file-static scratch,
 * which the same lock serialises. */
#include "movie_player.h"

#include "ea_adpcm.h"
#include "ea_movie.h"
#include "vp6.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* PCM ring capacity in sample frames: 10 s at 32 kHz (stereo = 1.28 MB). */
#define MP_RING_FRAMES 320000

/* How far the pump may queue audio beyond what the host has already been handed.  One
 * second is enough that a 2048-sample (64 ms) callback never starves and small enough that
 * the ring cannot overflow while the slowest frame decodes. */
#define MP_AUDIO_LEAD 1.0

/* ea_adpcm's own per-packet cap; a larger payload is rejected by the decoder. */
#define MP_PKT_CAP EA_ADPCM_MAX_SAMPLES_PER_PACKET

struct MoviePlayer {
    ea_movie *mov;
    vp6 *dec;

    int width, height;
    double fps;
    uint32_t hdr_frames;

    /* Decode cursor: `visual_frame` counts the video packets decoded so far; the picture on
     * screen is frame visual_frame - 1 (VP6 keeps no history beyond the last frame, so
     * dropping forward is free).  `decode_target` is the frame index the last mp_step()
     * asked for, which a paced pump may not have reached yet. */
    uint32_t packets_frames;
    uint32_t visual_frame;
    uint32_t decode_target;
    int eos;    /* ea_movie_next reported end of data */
    int error;  /* container/decoder error: playback stops, the queue still drains */
    int opened; /* the first frame decoded */

    ea_adpcm_state adpcm;
    int16_t *pkt_pcm; /* per-packet decode scratch: MP_PKT_CAP * MP_CHANNELS samples */
    int16_t *ring;    /* MP_RING_FRAMES * MP_CHANNELS s16 samples, or NULL (no audio) */
    long ring_head, ring_tail;
    long played_frames; /* sample frames handed out by mp_take_audio */

    /* Audio packets that arrived after the last video packet (no frame slot left to pair
     * them with) and video packets past the header count; both only feed the
     * mp_unpaired_audio_packets() diagnostic and the tail rules below. */
    uint32_t strays;
    uint32_t unpaired_audio;

    pthread_mutex_t lock;
};

static int ring_usedLocked(const MoviePlayer *mp)
{
    return (int)(mp->ring_head - mp->ring_tail);
}

/* Copy [src, src + n * MP_CHANNELS) samples into the ring.  On overflow the oldest audio
 * is dropped: losing sound beats the alternatives of blocking the caller inside a lock the
 * audio callback waits on, or growing an unbounded queue. */
static void ring_writeLocked(MoviePlayer *mp, const int16_t *src, int n)
{
    int i;

    if (!mp->ring || n <= 0)
        return;
    if (n > MP_RING_FRAMES) {
        src += (n - MP_RING_FRAMES) * MP_CHANNELS;
        n = MP_RING_FRAMES;
    }
    if (ring_usedLocked(mp) + n > MP_RING_FRAMES)
        mp->ring_tail += ring_usedLocked(mp) + (long)n - MP_RING_FRAMES;
    for (i = 0; i < n; i++) {
        long slot = (mp->ring_head + i) % MP_RING_FRAMES;

        mp->ring[slot * MP_CHANNELS + 0] = src[i * MP_CHANNELS + 0];
        mp->ring[slot * MP_CHANNELS + 1] = src[i * MP_CHANNELS + 1];
    }
    mp->ring_head += n;
}

/* Decode one SCDl payload and queue it (with no ring, just run the predictor so the sample
 * count and the predictor state stay truthful for a video-only host). */
static void push_audioLocked(MoviePlayer *mp, const ea_packet *p)
{
    int n = ea_adpcm_r3_decode(&mp->adpcm, p->data, p->size, mp->pkt_pcm,
                               (size_t)(mp->pkt_pcm ? MP_PKT_CAP : 0) * MP_CHANNELS);

    if (n < 0) {
        mp->error = 1;
        return;
    }
    if (n == 0)
        return;
    if (mp->packets_frames >= mp->hdr_frames)
        mp->unpaired_audio++;
    ring_writeLocked(mp, mp->pkt_pcm, n);
}

/* Walk the file decoding video packets and queueing audio packets, stopping either at
 * `frames` video packets or as soon as the queue holds `lead` seconds of audio beyond what
 * the host has been given (whichever comes first).  `lead` is MP_AUDIO_LEAD during playback
 * and 0 while a gap must be crossed or the tail drained, which makes those cases simply
 * "keep walking".  A movie with no audio stream has nothing to pace on, so it is never
 * held back.  A full queue never blocks the video: ring_writeLocked() drops the oldest
 * sound, so the pump always makes progress toward `frames`. */
static void pump_locked(MoviePlayer *mp, uint32_t frames, double lead)
{
    ea_packet p;

    while (!mp->error && !mp->eos && mp->packets_frames < frames) {
        int r = ea_movie_next(mp->mov, &p);

        if (r == 0) {
            mp->eos = 1;
            break;
        }
        if (r < 0) {
            mp->error = 1;
            break;
        }
        switch (p.type) {
        case EA_PKT_VIDEO_KEY:
        case EA_PKT_VIDEO_DELTA:
            if (vp6_decode(mp->dec, p.data, p.size) != 0) {
                mp->error = 1;
                return; /* keep the last good picture rather than a torn one */
            }
            mp->packets_frames++;
            if (mp->packets_frames <= mp->hdr_frames)
                mp->visual_frame = mp->packets_frames;
            else
                mp->strays++; /* more video than the header counted */
            if (!mp->opened)
                mp->opened = 1;
            break;
        case EA_PKT_AUDIO_DATA:
            push_audioLocked(mp, &p);
            if (mp->ring && mp->opened &&
                (double)ring_usedLocked(mp) > lead * MP_SAMPLE_RATE)
                return; /* the host still has `lead` seconds of sound to play */
            break;
        default:
            break; /* SCHl / SCCl / SCEl / unknown: nothing to do */
        }
    }
}

/* Frame index whose display window contains `t`: frame k owns [k/fps, (k+1)/fps), so the
 * answer is floor(t*fps) as movie_player.h promises.  A boundary time computed as
 * k * (1/fps) can land a hair below the exact integer (30 fps: 1/30 is not representable),
 * so the product is nudged by half of that worst-case error before flooring; it is far too
 * small to pull a genuinely early time into the next window.  Clamped so a time at or past
 * the end of the stream keeps the last frame on screen. */
static uint32_t frame_at(const MoviePlayer *mp, double t)
{
    uint32_t want = (uint32_t)floor(t * mp->fps + 1e-6);

    if (mp->hdr_frames && want > mp->hdr_frames - 1)
        want = mp->hdr_frames - 1;
    return want;
}

/* Prime frame 0.  The retail stream puts the first audio packet *after* the first video
 * packet, so frame 0 has to be decoded before any sound exists - but nothing further is
 * decoded here.  Decoding eagerly into the next slot would put frame 1 on screen when the
 * host asks for frame 0 (the decoder keeps only the last picture), which is exactly the
 * one-frame skew this whole file is about; the queue can simply start one packet short of
 * MP_AUDIO_LEAD, which the pump makes up on the first step.  The packets between the two
 * video packets are queued by the second pump_locked() call only when it is reached, and it
 * is reached on the first mp_step() with a real time, never at open. */
static void prime_locked(MoviePlayer *mp)
{
    pump_locked(mp, 1, 0.0);
}

MoviePlayer *mp_open(const char *path)
{
    MoviePlayer *mp;

    if (!path)
        return NULL;
    mp = (MoviePlayer *)calloc(1, sizeof(*mp));
    if (!mp)
        return NULL;
    if (pthread_mutex_init(&mp->lock, NULL) != 0) {
        free(mp);
        return NULL;
    }
    mp->mov = ea_movie_open_file(path);
    if (!mp->mov) {
        pthread_mutex_destroy(&mp->lock);
        free(mp);
        return NULL;
    }
    mp->dec = vp6_create();
    mp->pkt_pcm = (int16_t *)malloc((size_t)MP_PKT_CAP * MP_CHANNELS * sizeof(int16_t));
    mp->ring = (int16_t *)malloc((size_t)MP_RING_FRAMES * MP_CHANNELS * sizeof(int16_t));
    mp->width = ea_movie_width(mp->mov);
    mp->height = ea_movie_height(mp->mov);
    mp->fps = ea_movie_fps(mp->mov);
    mp->hdr_frames = ea_movie_frame_count(mp->mov);

    /* A VP6 decoder is mandatory; the audio buffers are not (a movie such as blank.vp6
     * carries no audio stream at all), so degrade to video-only instead of failing. */
    if (!mp->dec || mp->fps <= 0.0 || mp->hdr_frames == 0) {
        mp_close(mp);
        return NULL;
    }
    ea_adpcm_r3_reset(&mp->adpcm, MP_CHANNELS);
    prime_locked(mp);
    if (!mp->opened) {
        mp_close(mp);
        return NULL;
    }
    return mp;
}

void mp_close(MoviePlayer *mp)
{
    if (!mp)
        return;
    pthread_mutex_destroy(&mp->lock);
    vp6_destroy(mp->dec);
    free(mp->pkt_pcm);
    free(mp->ring);
    ea_movie_close(mp->mov);
    free(mp);
}

int mp_width(const MoviePlayer *mp) { return mp ? mp->width : 0; }
int mp_height(const MoviePlayer *mp) { return mp ? mp->height : 0; }
double mp_fps(const MoviePlayer *mp) { return mp ? mp->fps : 0.0; }
uint32_t mp_frame_count(const MoviePlayer *mp) { return mp ? mp->hdr_frames : 0; }
int mp_has_audio(const MoviePlayer *mp) { return mp ? (mp->ring != NULL) : 0; }
uint32_t mp_unpaired_audio_packets(const MoviePlayer *mp)
{
    return mp ? mp->unpaired_audio : 0;
}

const uint8_t *mp_frame(const MoviePlayer *mp, int plane)
{
    if (!mp || !mp->dec || plane < 0 || plane > 2)
        return NULL;
    return vp6_plane(mp->dec, plane, NULL);
}

int mp_y_stride(const MoviePlayer *mp)
{
    int stride = 0;

    if (mp && mp->dec)
        vp6_plane(mp->dec, 0, &stride);
    return stride;
}

int mp_c_stride(const MoviePlayer *mp)
{
    int stride = 0;

    if (mp && mp->dec)
        vp6_plane(mp->dec, 1, &stride);
    return stride;
}

int mp_take_audio(MoviePlayer *mp, int16_t *out, int max_frames)
{
    int taken = 0;

    if (!mp || !mp->ring || !out || max_frames <= 0)
        return 0;
    pthread_mutex_lock(&mp->lock);
    while (taken < max_frames && mp->ring_tail < mp->ring_head) {
        long slot = mp->ring_tail % MP_RING_FRAMES;

        out[taken * MP_CHANNELS + 0] = mp->ring[slot * MP_CHANNELS + 0];
        out[taken * MP_CHANNELS + 1] = mp->ring[slot * MP_CHANNELS + 1];
        mp->ring_tail++;
        taken++;
    }
    mp->played_frames += taken;
    pthread_mutex_unlock(&mp->lock);
    return taken;
}

/* The counters below are mutex-guarded state, so the const handle is cast away here. */
long mp_played_audio_frames(const MoviePlayer *mp)
{
    MoviePlayer *m = (MoviePlayer *)mp;
    long v = 0;

    if (!m)
        return 0;
    pthread_mutex_lock(&m->lock);
    v = m->played_frames;
    pthread_mutex_unlock(&m->lock);
    return v;
}

long mp_queued_audio_frames(const MoviePlayer *mp)
{
    MoviePlayer *m = (MoviePlayer *)mp;
    long v = 0;

    if (!m)
        return 0;
    pthread_mutex_lock(&m->lock);
    v = ring_usedLocked(m);
    pthread_mutex_unlock(&m->lock);
    return v;
}

long mp_total_audio_frames(const MoviePlayer *mp)
{
    MoviePlayer *m = (MoviePlayer *)mp;
    long v = 0;

    if (!m)
        return 0;
    pthread_mutex_lock(&m->lock);
    v = m->ring_head;
    pthread_mutex_unlock(&m->lock);
    return v;
}

uint32_t mp_current_frame(const MoviePlayer *mp)
{
    if (!mp || !mp->visual_frame)
        return 0;
    return mp->visual_frame - 1; /* the index of the picture mp_frame() returns */
}

uint32_t mp_pending_frame(const MoviePlayer *mp)
{
    return mp ? mp->decode_target : 0;
}

int mp_step(MoviePlayer *mp, double now_seconds)
{
    uint32_t want, first;
    int changed;

    if (!mp)
        return -1;
    pthread_mutex_lock(&mp->lock);
    if (!(now_seconds > 0.0)) /* also catches NaN */
        now_seconds = 0.0;

    want = frame_at(mp, now_seconds); /* frame k owns [k/fps, (k+1)/fps) */
    mp->decode_target = want;
    first = mp->visual_frame ? mp->visual_frame - 1 : 0;
    changed = (int)(want > first);

    /* The clock is the only gate on the video: decode straight through to the due frame.
     * Audio rides along, and the queue is the only thing with a size limit - MP_AUDIO_LEAD
     * of slack normally, or the whole ring when the clock jumped past a silent stretch, so
     * that the sound *after* the jump still lands in the queue instead of being skipped
     * (retail has stretches of up to 3.8 s of video with no audio packet, which the 1 s
     * lead alone cannot walk across).  If even the ring fills, ring_writeLocked() drops the
     * oldest sound rather than holding the picture back: a host that drains at a normal
     * rate never gets near either limit, so its soundtrack is never touched. */
    if (want + 1 > mp->visual_frame) {
        double lead = MP_AUDIO_LEAD;

        if ((double)(want - first) * mp->fps > lead)
            lead = (double)MP_RING_FRAMES / MP_SAMPLE_RATE;
        pump_locked(mp, want + 1, lead);
    }
    /* Past the last video packet the remaining audio has no frame to ride with, so drain it
     * here; that is also what eventually lets mp_done() fire. */
    if (mp->packets_frames >= mp->hdr_frames)
        pump_locked(mp, UINT32_MAX, 1e9);

    if (mp->error) {
        pthread_mutex_unlock(&mp->lock);
        return -1;
    }
    pthread_mutex_unlock(&mp->lock);
    return changed;
}

int mp_done(MoviePlayer *mp)
{
    int done;

    if (!mp)
        return 1;
    pthread_mutex_lock(&mp->lock);
    done = (mp->eos || mp->error) && ring_usedLocked(mp) == 0 && mp->opened &&
           (!mp->hdr_frames || mp->packets_frames >= mp->hdr_frames || mp->error);
    pthread_mutex_unlock(&mp->lock);
    return done ? 1 : 0;
}

int mp_rewind(MoviePlayer *mp)
{
    if (!mp)
        return -1;
    pthread_mutex_lock(&mp->lock);
    ea_movie_rewind(mp->mov);
    mp->packets_frames = 0;
    mp->visual_frame = 0;
    mp->decode_target = 0;
    mp->eos = 0;
    mp->error = 0;
    mp->opened = 0;
    mp->strays = 0;
    mp->unpaired_audio = 0;
    mp->ring_head = mp->ring_tail = 0;
    mp->played_frames = 0;
    ea_adpcm_r3_reset(&mp->adpcm, MP_CHANNELS);
    prime_locked(mp);
    if (!mp->opened)
        mp->error = 1;
    pthread_mutex_unlock(&mp->lock);
    return mp->opened ? 0 : -1;
}
