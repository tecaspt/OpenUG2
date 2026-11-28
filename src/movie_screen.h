/* movie_screen.h - plays one retail movie full-screen inside the game (task BL), opt-in
 * through `--boot-movie NAME`; without the flag none of this runs.  Video comes from
 * src/movie_player.c (Y/U/V planes on a wall clock, EA ADPCM soundtrack in a queue); this
 * file owns the two things the pure player deliberately leaves to a host: putting a picture
 * on the game's own window and getting the soundtrack out of the game's one audio device.
 *
 * Design (see docs/parity/M3-VP6.md "In-game playback"):
 *  - One RGBA8 texture per new picture, filled on the CPU with the BT.601 matrix and the
 *    container's bottom-up rows flipped (the same conversion tools/movie_play.c uses for its
 *    --dump-frames mode), then drawn as one clipped full-screen quad with letterboxing.
 *    A 512x512 picture at 25 fps costs ~3.5 MPixel/s of conversion and one 1 MB upload.
 *    The RHI exposes no single- or two-channel texture format, which is why the planes are
 *    not uploaded as Y/U/V textures; RGB also keeps the desktop and the GLES/iOS builds on
 *    exactly one code path (GLES2 cannot sample LUMINANCE, and 512x512 is power-of-two
 *    anyway, so no texture-filtering or NPOT questions arise).
 *  - Audio: the game opens one mono 44.1 kHz SDL device (src/audio.c), so a second device is
 *    out of the question.  The movie's 32 kHz stereo stream is down-mixed to mono and
 *    resampled by linear interpolation inside the game's existing audio callback, which the
 *    movie owns through audio_attach_sink() until ms_close()/ms_skip() hand it back.  The
 *    picture is paced by the wall clock, as tools/movie_play.c paces it: the player's audio
 *    queue is what ties picture and sound together, not the device's position (a mono 44.1 kHz
 *    device drains a stereo 32 kHz reel at 0.73x, so pacing off it would crawl the picture).
 *  - Everything except the audio callback runs on the main thread between rhi_frame_begin()
 *    and rhi_frame_end().
 *
 * Usage (src/main.c):
 *   MovieScreen *ms = ms_open(dataroot, "THX_logo");   // NULL: not found / unsupported
 *   ms_audio(ms, adev);                                // the movie owns the device now
 *   while (!ms_finished(ms)) { ms_step(ms); ms_draw(ms); ms_pump_event(ms, &event); }
 *   ms_close(ms);                                      // prints the end line, restores audio
 *
 * Ownership: ms_open/ms_close create and destroy every GPU resource they need, so the state
 * the game finds on return is what it left. */
#ifndef MOVIE_SCREEN_H
#define MOVIE_SCREEN_H

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MovieScreen MovieScreen;

/* The two lines a run is checked for (they are a test, so the text is fixed):
 *   movie: start NAME WxH FPSfps
 *   movie: end NAME frames=N skipped=0|1
 * NAME is the stem the flag asked for. */
/* Opens NAME from <dataroot>/MOVIES/NAME.vp6 (case-insensitive; a name that already carries
 * a directory or the .vp6 suffix is taken as given).  Returns NULL when nothing playable is
 * found, or when the movie's size cannot be displayed (over 1024x1024, an odd side: the RGBA
 * picture is allocated up front).  A NULL return is not an error - the host just continues,
 * exactly as without the flag.  Prints the `movie: start NAME WxH FPSfps` line on success;
 * ms_close prints `movie: end NAME frames=N skipped=0|1`.  Both go to stdout. */
MovieScreen *ms_open(const char *dataroot, const char *name);
void ms_close(MovieScreen *ms);
const char *ms_name(const MovieScreen *ms);   /* the stem ms_open() was asked for */

/* Route the movie's soundtrack through the game's audio device `adev` (the one src/audio.c
 * opened, mono 44100 Hz S16).  Returns 1 on success, 0 when there is no running device or the
 * movie has no audio; either way the video keeps playing, silently.  While attached, the
 * game's own synthesis is replaced by the movie's sound; ms_close()/ms_skip() hand the device
 * back.  Call after ms_open() and before the first ms_step(). */
int ms_audio(MovieScreen *ms, SDL_AudioDeviceID adev);

/* Advance the clock, decode what is due and fill the audio queue.  Returns 1 while the movie
 * is still on screen, 0 once it has run to the end (or been skipped).  Call once per frame;
 * it paces nothing itself - the frame limiter stays the game's. */
int ms_step(MovieScreen *ms);

/* Draws the current picture (letterboxed, black around it) over whatever the caller already
 * drew.  Call between rhi_frame_begin() and rhi_frame_end(), after the scene/overlay draws
 * you want covered.  A no-op once ms_step() returned 0. */
void ms_draw(MovieScreen *ms);

/* Ends playback now (a key, mouse button, gamepad button or a scripted quit).  The end log
 * line carries skipped=1.  Safe to call twice. */
void ms_skip(MovieScreen *ms);

/* 1 once playback is over: either the movie ended on its own (after its soundtrack ran out)
 * or ms_skip() was called. */
int ms_finished(const MovieScreen *ms);

/* Feeds one SDL event: any key-down, mouse-button-down, controller-button-down or finger-down
 * skips the movie.  A window close (SDL_QUIT) or resize does not: the front end has to come up
 * afterwards, and Quit-to-desktop while a movie is up would leave nothing to log.  Returns 1
 * when the event was the skip. */
int ms_pump_event(MovieScreen *ms, const SDL_Event *e);

/* Frames of real video decoded so far (for the host's own logging); the frames=N of the end
 * line is exactly this count. */
long ms_frames_shown(const MovieScreen *ms);

#ifdef __cplusplus
}
#endif
#endif /* MOVIE_SCREEN_H */
