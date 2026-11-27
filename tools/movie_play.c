/* movie_play - desktop host for src/movie_player.c: watch a retail .vp6 movie with sound.
 *
 *   movie_play <movie.vp6> [--dump-frames DIR N] [--wav OUT.wav] [--scale N]
 *                          [--seconds MAX] [--speed X] [--no-audio]
 *
 * Default: opens an SDL window, scales the picture to fit, plays the soundtrack through
 * the SDL audio device, Esc (or closing the window) quits.
 *   --dump-frames DIR N   headless (SDL_VIDEODRIVER=offscreen): write every N-th decoded
 *                         frame into DIR as frame%05d.png (libpng) or frame%05d.ppm when
 *                         the build has no libpng (-DMP_NO_PNG).
 *   --wav OUT.wav         write the whole soundtrack (MP_SAMPLE_RATE Hz stereo s16le).
 * Both options run without a window or a sound card.  Movies are read from the path on the
 * command line and never copied.  The picture is converted with the BT.601 integer matrix
 * and flipped vertically, because EA stores movie frames bottom-up
 * (docs/parity/M3-VP6.md note 7). */
#include "movie_player.h"

#include <SDL.h>
#ifndef MP_NO_PNG
#include <png.h>
#endif

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    MoviePlayer *mp;
    Uint8 *rgb; /* RGBA at the window's logical size */
    int win_w, win_h;
    int audio; /* 0 unknown/off, 1 running */
    volatile int quit;
} Host;

static void sdl_die(const char *what)
{
    fprintf(stderr, "movie_play: %s: %s\n", what, SDL_GetError());
    exit(1);
}

/* The audio callback only drains the player's PCM queue and never decodes: mp_step()
 * holds the player lock while decoding, and blocking there for one frame decode
 * (0.5-3 ms for a 512x512 VP6 frame) would be an audible hitch in a 2048-sample
 * (64 ms) callback.  When the queue runs dry the gap is filled with silence, which keeps
 * the device clock continuous. */
static void fill_audio(void *userdata, Uint8 *stream, int len)
{
    Host *h = (Host *)userdata;
    int frames = len / (int)(sizeof(int16_t) * MP_CHANNELS);
    int got = mp_take_audio(h->mp, (int16_t *)stream, frames);

    if (got < frames)
        memset(stream + (size_t)got * MP_CHANNELS * sizeof(int16_t), 0,
               (size_t)(frames - got) * MP_CHANNELS * sizeof(int16_t));
}

/* Throwaway buffer so a host can ask "is the queue still draining?" without an audio
 * device (mp_take_audio reports 0 for both "no audio" and "not yet queued"). */
static int audio_pending(MoviePlayer *mp)
{
    static int16_t sink[512 * MP_CHANNELS];

    return mp_take_audio(mp, sink, 512) > 0;
}

/* BT.601 full-range YCbCr -> RGB (`dst` is RGB24 when `rgb3` is set, RGBA otherwise),
 * nearest source pixel, with the container's bottom-up row order corrected on the fly so
 * dst row 0 is the top of the picture. */
static void yuv_to_rgb(const MoviePlayer *mp, Uint8 *dst, int dst_w, int dst_h, int rgb3)
{
    const Uint8 *py = mp_frame(mp, 0), *pu = mp_frame(mp, 1), *pv = mp_frame(mp, 2);
    int src_w = mp_width(mp), src_h = mp_height(mp);
    int ys = mp_y_stride(mp), cs = mp_c_stride(mp);
    int bpp = rgb3 ? 3 : 4;
    int x, y;

    if (!py || !pu || !pv || src_w <= 0 || src_h <= 0)
        return;
    for (y = 0; y < dst_h; y++) {
        int sy = (int)(((long)y * 2 + 1) * src_h / (2 * dst_h));
        const Uint8 *ry = py + (size_t)(src_h - 1 - sy) * ys;
        const Uint8 *ru = pu + (size_t)((src_h - 1 - sy) >> 1) * cs;
        const Uint8 *rv = pv + (size_t)((src_h - 1 - sy) >> 1) * cs;
        Uint8 *row = dst + (size_t)y * dst_w * bpp;

        for (x = 0; x < dst_w; x++) {
            int sx = (int)(((long)x * 2 + 1) * src_w / (2 * dst_w));
            int c = (int)ry[sx] - 16, d = (int)ru[sx >> 1] - 128, e = (int)rv[sx >> 1] - 128;
            int r = (298 * c + 409 * e + 128) >> 8;
            int g = (298 * c - 100 * d - 208 * e + 128) >> 8;
            int b = (298 * c + 516 * d + 128) >> 8;
            Uint8 *px = row + (size_t)x * bpp;

            px[0] = (Uint8)(r < 0 ? 0 : (r > 255 ? 255 : r));
            px[1] = (Uint8)(g < 0 ? 0 : (g > 255 ? 255 : g));
            px[2] = (Uint8)(b < 0 ? 0 : (b > 255 ? 255 : b));
            if (!rgb3)
                px[3] = 255;
        }
    }
}

/* RGBA -> RGB8 file (PNG through libpng, PPM when libpng is not linked in). */
static int save_frame(const char *path, const Uint8 *rgb, int w, int h)
{
#ifdef MP_NO_PNG
    FILE *f = fopen(path, "wb");

    if (!f)
        return 1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    fwrite(rgb, 3, (size_t)w * h, f);
    fclose(f);
    return ferror(f) ? 1 : 0;
#else
    FILE *f = fopen(path, "wb");
    png_structp p;
    png_infop info;
    int bad;
    int y;

    if (!f)
        return 1;
    p = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!p) {
        fclose(f);
        return 1;
    }
    info = png_create_info_struct(p);
    if (!info) {
        png_destroy_write_struct(&p, NULL);
        fclose(f);
        return 1;
    }
    if (setjmp(png_jmpbuf(p))) {
        png_destroy_write_struct(&p, &info);
        fclose(f);
        return 1;
    }
    png_init_io(p, f);
    png_set_IHDR(p, info, (png_uint_32)w, (png_uint_32)h, 8, PNG_COLOR_TYPE_RGB,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(p, info);
    for (y = 0; y < h; y++)
        png_write_row(p, (png_bytep)(rgb + (size_t)y * w * 3));
    png_write_end(p, info);
    png_destroy_write_struct(&p, &info);
    bad = ferror(f);
    fclose(f);
    return bad ? 1 : 0;
#endif
}

/* Walk the whole movie in frame slots and stream its soundtrack into a WAV file.  The
 * soundtrack does not depend on the video clock, so the slot clock is simply
 * 1/fps and the queue is drained after every step. */
static int wav_write(const char *movie, const char *path)
{
    static int16_t buf[4096 * MP_CHANNELS];
    MoviePlayer *mp = mp_open(movie);
    long slots = 0;  /* the slot clock handed to mp_step(): one slot per 1/fps second */
    long total = 0;  /* frame slots to walk (the container's count plus one for the tail) */
    long pcm_frames = 0;
    long pcm_bytes;
    int bad;
    Uint32 u32;
    Uint16 u16;
    double fps;
    FILE *f;

    if (!mp) {
        fprintf(stderr, "movie_play: cannot open %s\n", movie);
        return 1;
    }
    f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "movie_play: cannot write %s\n", path);
        mp_close(mp);
        return 1;
    }
    fwrite("RIFF", 1, 4, f);
    u32 = 0;
    fwrite(&u32, 4, 1, f); /* chunk size, patched at the end */
    fwrite("WAVEfmt ", 1, 8, f);
    u32 = 16;
    fwrite(&u32, 4, 1, f);
    u16 = 1; /* PCM */
    fwrite(&u16, 2, 1, f);
    u16 = MP_CHANNELS;
    fwrite(&u16, 2, 1, f);
    u32 = MP_SAMPLE_RATE;
    fwrite(&u32, 4, 1, f);
    u32 = MP_SAMPLE_RATE * MP_CHANNELS * 2u;
    fwrite(&u32, 4, 1, f);
    u16 = MP_CHANNELS * 2;
    fwrite(&u16, 2, 1, f);
    u16 = 16;
    fwrite(&u16, 2, 1, f);
    fwrite("data", 1, 4, f);
    u32 = 0;
    fwrite(&u32, 4, 1, f); /* data size, patched at the end */

    /* The soundtrack does not depend on the video clock, so the file is walked in frame
     * slots and the queue is drained straight into the file.  The player paces its decode
     * on the audio it has handed out (src/movie_player.c), so draining is what moves the
     * pump; the slot clock simply runs ahead and the player serves each slot when it can,
     * which also carries the walk through the tail slots that carry no audio packet. */
    fps = mp_fps(mp) > 0.0 ? mp_fps(mp) : 25.0;
    total = (long)mp_frame_count(mp) + 1; /* one slot past the last frame drains the tail */
    for (slots = 0; slots < total; slots++) {
        int n;

        mp_step(mp, (double)slots / fps);
        while ((n = mp_take_audio(mp, buf, 4096)) > 0) {
            if (fwrite(buf, sizeof(int16_t), (size_t)n * MP_CHANNELS, f) !=
                (size_t)n * MP_CHANNELS) {
                fprintf(stderr, "movie_play: write error in %s\n", path);
                fclose(f);
                mp_close(mp);
                return 1;
            }
            pcm_frames += n;
        }
    }
    while (mp_done(mp) == 0 && audio_pending(mp)) {
        int n;

        while ((n = mp_take_audio(mp, buf, 4096)) > 0) {
            if (fwrite(buf, sizeof(int16_t), (size_t)n * MP_CHANNELS, f) !=
                (size_t)n * MP_CHANNELS) {
                fprintf(stderr, "movie_play: write error in %s\n", path);
                fclose(f);
                mp_close(mp);
                return 1;
            }
            pcm_frames += n;
        }
    }

    pcm_bytes = pcm_frames * MP_CHANNELS * (long)sizeof(int16_t);
    fflush(f);
    fseek(f, 4, SEEK_SET);
    u32 = (Uint32)(36 + pcm_bytes);
    fwrite(&u32, 4, 1, f);
    fseek(f, 40, SEEK_SET);
    u32 = (Uint32)pcm_bytes;
    fwrite(&u32, 4, 1, f);
    bad = ferror(f);
    fclose(f);
    fprintf(stderr, "movie_play: wav %s -> %s: %ld sample frames (%.3f s) %d Hz x%d%s\n", movie,
            path, pcm_frames, (double)pcm_frames / MP_SAMPLE_RATE, MP_SAMPLE_RATE, MP_CHANNELS,
            bad ? " WRITE ERROR" : "");
    mp_close(mp);
    return bad ? 1 : 0;
}

/* Write the picture currently on screen as one top-down yuv420p frame (the container's
 * bottom-up rows flipped), which is the byte-exact comparison basis for the oracle check
 * - an RGB PNG compares only up to YCbCr -> RGB rounding (maxdiff 3). */
static int save_yuv(MoviePlayer *mp, const char *path)
{
    static Uint8 row[4096];
    int w = mp_width(mp), h = mp_height(mp);
    int ys = mp_y_stride(mp), cs = mp_c_stride(mp);
    int plane, y;
    FILE *f = fopen(path, "ab");

    if (!f)
        return 1;
    for (plane = 0; plane < 3; plane++) {
        const Uint8 *src = mp_frame(mp, plane);
        int pw = plane ? w / 2 : w, ph = plane ? h / 2 : h;
        int st = plane ? cs : ys;

        if (!src) {
            fclose(f);
            return 1;
        }
        for (y = 0; y < ph; y++) {
            memcpy(row, src + (size_t)(ph - 1 - y) * st, (size_t)pw);
            if (fwrite(row, 1, (size_t)pw, f) != (size_t)pw) {
                fclose(f);
                return 1;
            }
        }
    }
    fclose(f);
    return 0;
}

/* Decode every frame and write every N-th one, headless, for numeric checks. */
static int dump_frames(const char *movie, const char *dir, int every)
{
    static char path[1024];
    static int16_t sink[4096 * MP_CHANNELS]; /* drains the queue; this mode has no sound */
    MoviePlayer *mp = mp_open(movie);
    uint32_t nframes = mp_frame_count(mp);
    Uint8 *rgb;
    int w = mp_width(mp), h = mp_height(mp), saved = 0;
    uint32_t k;
    double fps = mp_fps(mp);
    int yuv = 0, bad = 0;

    if (!mp) {
        fprintf(stderr, "movie_play: cannot open %s\n", movie);
        return 1;
    }
    rgb = (Uint8 *)malloc((size_t)w * h * 3);
    if (!rgb) {
        fprintf(stderr, "movie_play: out of memory\n");
        mp_close(mp);
        return 1;
    }
    /* mp_step(k/fps) must put frame k on screen (movie_player.h), so frame k is written at
     * its own index.  Draining the queue is not optional: the player paces its decode on the
     * audio the host has taken, so a host that never drains stops getting new frames.  A
     * step that cannot reach frame k is reported rather than quietly writing the previous
     * picture twice.  A DIR ending in ".yuv" appends yuv420p frames to that one file
     * (byte-exact against the oracle); anything else gets one PNG/PPM per frame. */
    fps = mp_fps(mp) > 0.0 ? mp_fps(mp) : 25.0;
    yuv = (strlen(dir) > 4 && !strcmp(dir + strlen(dir) - 4, ".yuv")) ? 1 : 0;
    if (yuv && remove(dir) != 0 && errno != ENOENT) {
        fprintf(stderr, "movie_play: cannot replace %s\n", dir);
        free(rgb);
        mp_close(mp);
        return 1;
    }
    for (k = 0; k < nframes; k++) {
        while (mp_take_audio(mp, sink, 4096) > 0)
            ;
        if (mp_step(mp, (double)k / fps) < 0) {
            fprintf(stderr, "movie_play: %s: decode error before frame %u\n", movie, k);
            bad = 1;
            break;
        }
        if (mp_current_frame(mp) < k) {
            fprintf(stderr, "movie_play: %s: frame %u not decoded at t=%.4f (showing %u)\n",
                    movie, k, (double)k / fps, mp_current_frame(mp));
            bad = 1;
            break;
        }
        if ((int)(k % (uint32_t)every) != 0)
            continue;
        if (yuv) {
            if (save_yuv(mp, dir)) {
                fprintf(stderr, "movie_play: cannot write %s\n", dir);
                bad = 1;
                break;
            }
        } else {
#ifdef MP_NO_PNG
            snprintf(path, sizeof path, "%s/frame%05u.ppm", dir, k);
#else
            snprintf(path, sizeof path, "%s/frame%05u.png", dir, k);
#endif
            yuv_to_rgb(mp, rgb, w, h, 1);
            if (save_frame(path, rgb, w, h)) {
                fprintf(stderr, "movie_play: cannot write %s\n", path);
                bad = 1;
                break;
            }
        }
        saved++;
    }
    fprintf(stderr, "movie_play: dump %s -> %s: %u frames, %d written, %u audio packets "
                    "with no frame slot, %s\n",
            movie, dir, nframes, saved, mp_unpaired_audio_packets(mp), bad ? "PROBLEMS" : "ok");
    free(rgb);
    mp_close(mp);
    return bad;
}

static void window_geometry(const MoviePlayer *mp, int scale, int *win_w, int *win_h)
{
    int src_w = mp_width(mp), src_h = mp_height(mp), max_w = 1920;
    SDL_DisplayMode mode;

    if (SDL_GetDesktopDisplayMode(0, &mode) == 0 && mode.w > 0 && mode.w < max_w)
        max_w = mode.w;
    *win_w = src_w * scale;
    if (*win_w > max_w)
        *win_w = max_w;
    *win_h = (int)((double)*win_w * src_h / src_w);
}

int main(int argc, char **argv)
{
    const char *movie = NULL, *wav = NULL, *dump_dir = NULL;
    double speed = 1.0, max_seconds = 0.0;
    int dump_every = 0, scale = 1, want_audio = 1, i;
    Host host;
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    SDL_Texture *tex = NULL;
    SDL_AudioDeviceID adev = 0;
    double t0;

    memset(&host, 0, sizeof(host));
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--wav") && i + 1 < argc)
            wav = argv[++i];
        else if (!strcmp(argv[i], "--dump-frames") && i + 2 < argc) {
            dump_dir = argv[++i];
            dump_every = atoi(argv[++i]);
            if (dump_every < 1)
                dump_every = 1;
        } else if (!strcmp(argv[i], "--scale") && i + 1 < argc)
            scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc)
            max_seconds = atof(argv[++i]);
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc)
            speed = atof(argv[++i]);
        else if (!strcmp(argv[i], "--no-audio"))
            want_audio = 0;
        else if (!movie && argv[i][0] != '-')
            movie = argv[i];
        else {
            fprintf(stderr, "movie_play: unknown or incomplete argument %s\n", argv[i]);
            return 2;
        }
    }
    if (!movie) {
        fprintf(stderr, "usage: movie_play <movie.vp6> [--dump-frames DIR N] [--wav OUT.wav]\n"
                        "                  [--scale N] [--seconds MAX] [--speed X] [--no-audio]\n");
        return 2;
    }
    if (scale < 1)
        scale = 1;
    if (!(speed > 0.0))
        speed = 1.0;

    /* The two check modes must not depend on a display or a sound card, so they run
     * before SDL is touched at all. */
    if (dump_dir || wav) {
        int rc = 0;

        if (dump_dir)
            rc |= dump_frames(movie, dump_dir, dump_every);
        if (wav)
            rc |= wav_write(movie, wav);
        return rc ? 1 : 0;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0)
        sdl_die("SDL_Init");
    host.mp = mp_open(movie);
    if (!host.mp) {
        fprintf(stderr, "movie_play: cannot open %s\n", movie);
        SDL_Quit();
        return 1;
    }
    window_geometry(host.mp, scale, &host.win_w, &host.win_h);
    win = SDL_CreateWindow(movie, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, host.win_w,
                           host.win_h, 0);
    if (!win)
        sdl_die("SDL_CreateWindow");
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren)
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren)
        sdl_die("SDL_CreateRenderer");
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING,
                            host.win_w, host.win_h);
    if (!tex)
        sdl_die("SDL_CreateTexture");
    host.rgb = (Uint8 *)malloc((size_t)host.win_w * host.win_h * 4);
    if (!host.rgb)
        sdl_die("malloc");

    if (want_audio && mp_has_audio(host.mp)) {
        SDL_AudioSpec want, got;

        memset(&want, 0, sizeof want);
        want.freq = MP_SAMPLE_RATE;
        want.format = AUDIO_S16SYS;
        want.channels = MP_CHANNELS;
        want.samples = 2048;
        want.callback = fill_audio;
        want.userdata = &host;
        adev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
        if (!adev)
            fprintf(stderr, "movie_play: no audio device (%s): playing silent\n", SDL_GetError());
        else {
            if (got.freq != want.freq || got.channels != want.channels || got.format != want.format)
                fprintf(stderr, "movie_play: device changed the format to %u Hz x%u fmt %u\n",
                        got.freq, got.channels, got.format);
            SDL_PauseAudioDevice(adev, 0);
            host.audio = 1;
        }
    }

    fprintf(stderr, "movie_play: %s %dx%d %.3f fps %u frames, window %dx%d, audio %s\n", movie,
            mp_width(host.mp), mp_height(host.mp), mp_fps(host.mp), mp_frame_count(host.mp),
            host.win_w, host.win_h, host.audio ? "on" : "off");
    t0 = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
    while (!host.quit) {
        double t = (SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency() - t0) * speed;
        SDL_Event ev;

        if (max_seconds > 0.0 && t >= max_seconds)
            break;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT)
                host.quit = 1;
            else if (ev.type == SDL_KEYDOWN &&
                     (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_q))
                host.quit = 1;
        }
        if (mp_step(host.mp, t) < 0)
            fprintf(stderr, "movie_play: decode error at t=%.3f\n", t);
        yuv_to_rgb(host.mp, host.rgb, host.win_w, host.win_h, 0);
        SDL_UpdateTexture(tex, NULL, host.rgb, host.win_w * 4);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        /* Keep the last frame on screen until the soundtrack really ran out. */
        if (mp_done(host.mp) && (!host.audio || t * speed >= mp_played_audio_frames(host.mp) /
                                                           (double)MP_SAMPLE_RATE + 0.25))
            break;
        SDL_Delay(1);
    }
    SDL_Delay(host.audio ? 400 : 60); /* let the device drain before teardown */

    if (adev)
        SDL_CloseAudioDevice(adev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    mp_close(host.mp);
    SDL_Quit();
    printf("movie_play: done\n");
    return 0;
}
