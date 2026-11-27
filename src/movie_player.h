/* movie_player.h - reusable EA/VP6 movie player: video frames on a wall clock plus
 * the EA ADPCM soundtrack in sync.  Pure C: no SDL, no GL, so both the desktop game
 * and the iOS build can drive it (see tools/movie_play.c for an SDL host).
 *
 * Clock model: the caller owns time.  mp_step(mp, now) decodes every video frame whose
 * display window has opened by `now` (frame k shows while floor(now*fps) == k) and
 * decodes the audio packets that belong to those frames into a PCM queue, which the
 * caller drains from its audio callback with mp_take_audio().  Because the retail
 * container interleaves one video frame and one audio packet per frame slot
 * (docs/parity/M3-VP6.md), queueing audio together with frames keeps both streams
 * aligned; mp_drain() pulls any trailing audio that has no video frame of its own.
 *
 * Usage:
 *   MoviePlayer *mp = mp_open("movie.vp6");
 *   while (!mp_done(mp)) {
 *       mp_step(mp, t);                       // t in seconds from the stream start
 *       show(mp_frame(mp, 0), mp_frame(mp, 1), mp_frame(mp, 2),
 *            mp_width(mp), mp_height(mp), mp_y_stride(mp));  // EA rows are bottom-up:
 *                                                            // flip vertically to display
 *       ... in the audio callback: mp_take_audio(mp, out, frames);
 *   }
 *   mp_close(mp);
 *
 * Frame ownership: mp_frame() returns the player's own planes, valid until the next
 * mp_step()/mp_rewind().  Audio ownership: mp_take_audio() copies samples out and
 * consumes them; mp_take_audio() is safe to call from an audio thread (it takes a
 * short mutex), mp_step()/mp_frame()/mp_done() are the main-thread calls. */
#ifndef MOVIE_PLAYER_H
#define MOVIE_PLAYER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MoviePlayer MoviePlayer;

/* Sample rate of the movie soundtrack. Retail NFSU2 movies are all 32 kHz stereo
 * (docs/parity/M3-VP6.md "Audio"); mp_open() rejects a file whose audio stream does not
 * match it rather than resampling. */
#define MP_SAMPLE_RATE 32000
#define MP_CHANNELS 2

/* Open a movie (container + first video frame decoded eagerly, so width/height/frame
 * count and the first picture are available before the first mp_step).
 * Returns NULL if the file cannot be read, is not an EA movie, has no decodable video
 * frame, or carries audio at another sample rate. */
MoviePlayer *mp_open(const char *path);
void mp_close(MoviePlayer *mp);

/* Container facts (valid from mp_open until mp_close). */
int mp_width(const MoviePlayer *mp);
int mp_height(const MoviePlayer *mp);
double mp_fps(const MoviePlayer *mp);
uint32_t mp_frame_count(const MoviePlayer *mp);
int mp_has_audio(const MoviePlayer *mp);

/* Latest decoded picture: three planes (Y, U, V, yuv420p), valid until the next mp_step.
 * Returns NULL before the first frame.  Read the row pitch through mp_y_stride() /
 * mp_c_stride(); the planes are tightly packed, so the stride is the plane width.
 * The rows are in the decoder's own order, which is bottom-up for EA movies
 * (docs/parity/M3-VP6.md note 7): row 0 of a plane is the *bottom* of the picture, so a
 * host must flip vertically when displaying or writing RGB (tools/movie_play.c does). */
const uint8_t *mp_frame(const MoviePlayer *mp, int plane);
int mp_y_stride(const MoviePlayer *mp);
int mp_c_stride(const MoviePlayer *mp);

/* Decode forward to wall time `now_seconds` (seconds since the stream started; frame k
 * is the picture for floor(now_seconds * fps)).  Repeated calls with a time inside the
 * current frame's window decode nothing.  Returns 1 when a new frame became visible by
 * this call, 0 when the picture is unchanged, -1 on a container/decoder error.
 * If `now` jumps ahead (a stalled host), frames are decoded and dropped until the due
 * one; if it falls behind, the current frame is kept (audio keeps draining).
 * The decode is paced by the audio the host has actually drained (see the file note in
 * movie_player.c), so a request can be held back: mp_pending_frame() then reports the
 * frame that is still owed, and a host that needs no sound (a WAV writer, a frame dumper)
 * must keep calling mp_take_audio() to let the pump move on. */
int mp_step(MoviePlayer *mp, double now_seconds);

/* Pull up to `max_frames` stereo frames (max_frames * MP_CHANNELS samples) of pending
 * PCM into `out` (s16 interleaved, MP_SAMPLE_RATE).  Returns the number of sample
 * *frames* copied; a short return only means the queue was not that full (or `mp` is
 * NULL), never an error.  Called from the audio callback. */
int mp_take_audio(MoviePlayer *mp, int16_t *out, int max_frames);

/* Progress, for hosts that must key their clock to audio instead of the wall clock, or
 * that have no audio device at all (the --wav mode of tools/movie_play.c):
 *   mp_played_audio_frames() - sample frames handed out by mp_take_audio() so far, i.e.
 *     the audio position of the host's clock.
 *   mp_queued_audio_frames() - sample frames decoded but not yet handed out (the lead).
 *   mp_total_audio_frames()  - sample frames decoded from the stream so far.  Retail
 *     movies have no sample-accurate length in their header, so this only reaches the
 *     true total once the stream ran to the end.
 *   mp_current_frame()       - index of the frame mp_frame() currently shows (the frame
 *     count decoded so far); 0 before the first frame. */
long mp_played_audio_frames(const MoviePlayer *mp);
long mp_queued_audio_frames(const MoviePlayer *mp);
long mp_total_audio_frames(const MoviePlayer *mp);
uint32_t mp_current_frame(const MoviePlayer *mp);
/* The frame the last mp_step() asked for.  Larger than mp_current_frame() while the pump
 * is waiting for the host to drain audio. */
uint32_t mp_pending_frame(const MoviePlayer *mp);

/* 1 once the last video frame is displayed and no audio is pending (or the stream hit
 * an error / end of file early), else 0. */
int mp_done(MoviePlayer *mp);

/* Rewind to the first frame and reset the audio predictor and queue (the movie restarts
 * at t = 0).  Returns 0 on success, -1 when the stream cannot be replayed. */
int mp_rewind(MoviePlayer *mp);

/* Diagnostic: how many video / audio packets the container still holds that this player
 * cannot pair with a frame (retail movies have a few frames without an audio packet, see
 * docs/parity/M3-VP6.md). Not needed for playback. */
uint32_t mp_unpaired_audio_packets(const MoviePlayer *mp);

#ifdef __cplusplus
}
#endif

#endif /* MOVIE_PLAYER_H */
