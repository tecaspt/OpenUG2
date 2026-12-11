/* movie_screen.c - see movie_screen.h.  The ideas (not the code) come from our own SDL host
 * tools/movie_play.c: convert with the BT.601 full-range matrix while flipping the
 * container's bottom-up rows, and never decode inside the audio callback - mp_step() holds
 * the player lock through one frame decode, which would be an audible hitch.  What differs:
 * this host reuses the game's single audio device (mono 44100 Hz, so the 32 kHz stereo
 * soundtrack is down-mixed and resampled), and the picture travels as one RGBA8 texture
 * drawn through rhi.h, so no GL header is needed here at all. */
#include "movie_screen.h"
#include "audio.h"
#include "movie_player.h"
#include "render.h"   /* render_shader_create + this build's GLSL_*_HEADER prologues */
#include "rhi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MS_MAX_SIDE 1024       /* the RGBA picture is allocated up front: keep it bounded */
#define MS_AUDIO_TAIL 0.25     /* hold the last picture this long after the sound ran out */
#define MS_RING_FRAMES 4096    /* the host's own PCM ring: 128 ms at 32 kHz */
#define MS_COVER_SLACK 12      /* cover instead of letterbox when the bars would be under 12 % */

/* One RGBA8 texture per picture rather than one per plane: rhi.h exposes no single- or
 * two-channel format, and RGBA8/GL_UNSIGNED_BYTE is the one upload GLES2 guarantees, so the
 * desktop, GLES and iOS builds share exactly this path. */
struct MovieScreen {
    MoviePlayer *mp;
    char name[128];
    int w, h;                  /* picture size */
    unsigned char *rgb;        /* w*h*4, top-down: the picture the last step decoded */
    long rgb_frame;            /* mp_current_frame() that rgb holds; -1 = nothing converted */

    SDL_AudioDeviceID adev;        /* device the sink is attached to right now, 0 = not */
    SDL_AudioDeviceID adev_want;   /* the device ms_audio() was given, kept for the retry */
    int16_t *pcm;              /* MS_RING_FRAMES * MP_CHANNELS: the queue this host pulls */
    volatile long pcm_head;    /* written by the main thread */
    volatile long pcm_tail;    /* written by the audio thread: the device's position */
    long pulled;               /* main-thread shadow of the write position */
    int starved;               /* 1: the audio thread found nothing to play since the last
                                * step, i.e. the device ran ahead of the decode.  It makes the
                                * next step take the wall clock again, so a stalled decoder
                                * costs one hiccup instead of freezing the picture. */
    AudioSink sink;
    int silent;                /* 1: no audio path - the wall clock paces the video */
    int sound;                 /* 1: the movie carries a soundtrack */

    RhiTexture tex;
    RhiSampler sampler;
    RhiShader shader;
    RhiBuffer vbo;             /* the letterboxed quad, rebuilt when the window resizes */
    RhiVertexLayout layout;
    RhiPipeline pipe;
    int view_w, view_h;        /* window size the quad was built for */
    RhiStateSnapshot saved;
    int prepared;              /* GPU resources exist */

    Uint64 t0;                 /* first ms_step(), in performance ticks; 0 = not started yet */
    Uint64 freq;
    double clock;              /* seconds handed to mp_step: wall clock or audio clock */
    long frames_shown;         /* distinct pictures that reached the screen */
    int ended, skipped, finished;
};

/* ------------------------------------------------------------------ name lookup */

static char ms_lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c; }

/* Case-insensitive, '/' and '\' equal. */
static int ms_equal(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        char x = ms_lower(*a), y = ms_lower(*b);
        if (x == '\\') x = '/';
        if (y == '\\') y = '/';
        if (x != y) return 0;
    }
    return !*a && !*b;
}

static int ms_has_vp6(const char *s) {
    size_t n = strlen(s);
    return n > 4 && ms_equal(s + n - 4, ".vp6");
}

/* A flag names a movie ("THX_logo", "Scene05_en", optionally with a path and a .vp6 suffix).
 * "..", control characters and a foreign extension are refused rather than guessed at. */
static int ms_name_ok(const char *name) {
    const char *p;
    if (!name || !*name || strlen(name) >= 96) return 0;
    for (p = name; *p; p++)
        if ((unsigned char)*p < 32 || *p == ':' || *p == '*' || *p == '?') return 0;
    if (strstr(name, "..")) return 0;
    p = strrchr(name, '/');
    p = p ? p + 1 : name;
    if (!*p || *p == '.') return 0;
    if (p == name) {
        const char *dot = strrchr(p, '.');
        if (dot && !ms_has_vp6(p)) return 0;    /* "THX_logo.txt" is not what was asked for */
    }
    return 1;
}

/* The stem to print in the log lines: no directory, no .vp6 suffix. */
static void ms_stem(char *out, size_t n, const char *name) {
    const char *p = strrchr(name, '/');
    size_t len;
    p = p ? p + 1 : name;
    len = strlen(p);
    if (ms_has_vp6(p)) len -= 4;
    if (len >= n) len = n - 1;
    memcpy(out, p, len);
    out[len] = 0;
}

/* Retail reels live in <dataroot>/MOVIES with exactly these names (docs/parity/M3-VP6.md);
 * a name that already carries a directory, or the suffix, is taken as given.  A stem is
 * tried both in MOVIES/ and directly under the data root, so the flag does not care whether
 * the caller spells the folder out. */
static MoviePlayer *ms_open_try(const char *root, const char *name) {
    char path[1200];
    int n;
    if (strchr(name, '/'))
        n = snprintf(path, sizeof path, "%s/%s", root, name);
    else if (ms_has_vp6(name))
        n = snprintf(path, sizeof path, "%s/MOVIES/%s", root, name);
    else {
        n = snprintf(path, sizeof path, "%s/MOVIES/%s.vp6", root, name);
        if (n < (int)sizeof path) {
            MoviePlayer *mp = mp_open(path);
            if (mp) return mp;
        }
        n = snprintf(path, sizeof path, "%s/%s.vp6", root, name);
    }
    if (n >= (int)sizeof path) return NULL;
    return mp_open(path);
}

/* ------------------------------------------------------------------ the picture */

/* BT.601 full-range YCbCr -> RGBA, one source pixel per picture pixel, the container's rows
 * flipped so rgb row 0 is the top of the picture (docs/parity/M3-VP6.md note 7); the same
 * matrix tools/movie_play.c uses, so the two hosts agree to the byte. */
static void ms_to_rgb(MovieScreen *ms) {
    const uint8_t *py = mp_frame(ms->mp, 0), *pu = mp_frame(ms->mp, 1), *pv = mp_frame(ms->mp, 2);
    int ys = mp_y_stride(ms->mp), cs = mp_c_stride(ms->mp);
    int y, x;
    if (!py || !pu || !pv) return;
    for (y = 0; y < ms->h; y++) {
        const uint8_t *ry = py + (size_t)(ms->h - 1 - y) * ys;
        const uint8_t *ru = pu + (size_t)((ms->h - 1 - y) >> 1) * cs;
        const uint8_t *rv = pv + (size_t)((ms->h - 1 - y) >> 1) * cs;
        unsigned char *row = ms->rgb + (size_t)y * ms->w * 4;
        for (x = 0; x < ms->w; x++) {
            int c = (int)ry[x] - 16, d = (int)ru[x >> 1] - 128, e = (int)rv[x >> 1] - 128;
            int r = (298 * c + 409 * e + 128) >> 8;
            int g = (298 * c - 100 * d - 208 * e + 128) >> 8;
            int b = (298 * c + 516 * d + 128) >> 8;
            row[x * 4 + 0] = (unsigned char)(r < 0 ? 0 : (r > 255 ? 255 : r));
            row[x * 4 + 1] = (unsigned char)(g < 0 ? 0 : (g > 255 ? 255 : g));
            row[x * 4 + 2] = (unsigned char)(b < 0 ? 0 : (b > 255 ? 255 : b));
            row[x * 4 + 3] = 255;
        }
    }
}

/* ------------------------------------------------------------------ the draw */

/* Positions are clip-space, so the letterbox maths is the only geometry here.  The
 * container stores rows bottom-up, but ms_to_rgb already flips them so rgb row 0 (uploaded as
 * texture row v = 0) is the picture's top: v = 0 sits on the quad's top edge. */
static const char ms_vs_body[] =
    "attribute vec2 aPos;\n"
    "attribute vec2 aUV;\n"
    "varying vec2 vUV;\n"
    "void main(void) {\n"
    "    gl_Position = vec4(aPos, 0.0, 1.0);\n"
    "    vUV = aUV;\n"
    "}\n";

static const char ms_fs_body[] =
    "varying vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "void main(void) {\n"
    "    gl_FragColor = texture2D(uTex, vUV);\n"
    "}\n";

static int ms_gpu_prepare(MovieScreen *ms) {
    static const char *const attribs[] = {"aPos", "aUV"};
    RhiTextureDesc td;
    RhiBufferDesc bd;
    RhiPipelineDesc pd;

    ms->shader = render_shader_create("movie", GLSL_VS_HEADER,
                                      (const unsigned char *)ms_vs_body,
                                      (unsigned)(sizeof ms_vs_body - 1),
                                      GLSL_FS_HEADER,
                                      (const unsigned char *)ms_fs_body,
                                      (unsigned)(sizeof ms_fs_body - 1),
                                      attribs, 2, NULL, 0);
    if (!ms->shader.id) return 0;
    ms->sampler = rhi_sampler_create(&(RhiSamplerDesc){RHI_FILTER_LINEAR, RHI_FILTER_LINEAR,
                                                      RHI_MIP_NONE, RHI_WRAP_CLAMP,
                                                      RHI_WRAP_CLAMP, 1.0f});
    if (!ms->sampler.id) return 0;
    memset(&td, 0, sizeof td);
    td.type = RHI_TEXTURE_2D;
    td.format = RHI_FORMAT_RGBA8;
    td.width = ms->w;
    td.height = ms->h;
    td.usage = RHI_TEXTURE_SAMPLED;
    ms->tex = rhi_texture_create(&td);
    if (!ms->tex.id) return 0;
    rhi_texture_set_sampler(ms->tex, ms->sampler);
    memset(&bd, 0, sizeof bd);
    /* STREAM rather than STATIC: this buffer's whole contents are replaced whenever the window
     * changes size, which is rhi_buffer_replace's contract (rhi_buffer_update is for rare
     * partial updates of a static buffer). The draw that follows a replace sees the new
     * contents either way, so the difference is only which contract the backend may rely on. */
    bd.usage = RHI_BUFFER_VERTEX;
    bd.update = RHI_UPDATE_STREAM;
    ms->vbo = rhi_buffer_create(&bd);
    if (!ms->vbo.id) return 0;
    ms->layout.attrib_count = 2;
    ms->layout.attribs[0].location = 0;
    ms->layout.attribs[0].stream = 0;
    ms->layout.attribs[0].offset = 0;
    ms->layout.attribs[0].format = RHI_VERTEX_FLOAT2;
    ms->layout.attribs[1].location = 1;
    ms->layout.attribs[1].stream = 0;
    ms->layout.attribs[1].offset = 2 * (uint32_t)sizeof(float);
    ms->layout.attribs[1].format = RHI_VERTEX_FLOAT2;
    ms->layout.stride[0] = 4 * (uint32_t)sizeof(float);
    rhi_pipeline_desc_init(&pd);
    pd.shader = ms->shader;
    pd.vertex = ms->layout;
    pd.primitive = RHI_PRIMITIVE_TRIANGLES;
    pd.cull = RHI_CULL_NONE;
    pd.depth_test = 0;
    pd.depth_write = 0;
    ms->pipe = rhi_pipeline_create(&pd);
    if (!ms->pipe.id) return 0;
    ms->prepared = 1;
    return 1;
}

/* Samplers and pipelines are created by value and live as long as the backend (see rhi.h), so
 * only the shader, the texture and the buffer are this file's to release; {0} handles are
 * ignored, which makes a release after a failed prepare safe. */
static void ms_gpu_release(MovieScreen *ms) {
    if (!ms->prepared) return;
    rhi_buffer_destroy(ms->vbo);
    rhi_texture_destroy(ms->tex);
    rhi_shader_destroy(ms->shader);
    ms->vbo = (RhiBuffer){0};
    ms->tex = (RhiTexture){0};
    ms->shader = (RhiShader){0};
    ms->pipe = (RhiPipeline){0};
    ms->view_w = ms->view_h = 0;
    ms->prepared = 0;
}

/* The picture with its aspect kept and centred, black around it.  Retail reels are square
 * (512x512), so on a 16:9 window that means wide bars: filling the window would crop the
 * burned-in logos and stretching would distort them.  When the window's aspect is within
 * MS_COVER_SLACK per cent of the picture's, the fit grows to cover instead - bars that thin
 * read as a bug, a few per cent of crop does not. */
static void ms_rect(int win_w, int win_h, int pic_w, int pic_h, float out[4]) {
    double sx = (double)win_w / pic_w, sy = (double)win_h / pic_h;
    double fit = sx < sy ? sx : sy, cover = sx > sy ? sx : sy;
    double s = fit, w, h;
    if (fit > 0.0 && (cover - fit) / fit * 100.0 < (double)MS_COVER_SLACK) s = cover;
    w = pic_w * s;
    h = pic_h * s;
    if (w > win_w) w = win_w;
    if (h > win_h) h = win_h;
    out[0] = (float)(-(w * 0.5) / win_w * 2.0);
    out[1] = (float)(-(h * 0.5) / win_h * 2.0);
    out[2] = (float)((w * 0.5) / win_w * 2.0);
    out[3] = (float)((h * 0.5) / win_h * 2.0);
}

/* Two triangles that share the letterbox rectangle.  UVs run top-down because ms_to_rgb()
 * already flipped the container's bottom-up rows, so v=0 is the top of the picture and r[1]
 * (the rectangle's near edge, the larger clip-space y) pairs with it. */
static int ms_gpu_quad(MovieScreen *ms, int win_w, int win_h) {
    float r[4], v[24];
    /* square reels are 4:3 pictures stored anamorphic at 512x512 (the blank reel is 640x480, M3-VP6.md;
     * logos and wheels are visibly narrow drawn square), so they display at 4:3 */
    ms_rect(win_w, win_h, ms->w == ms->h ? ms->h * 4 / 3 : ms->w, ms->h, r);
    v[0] = r[0];  v[1] = r[1];  v[2] = 0.0f; v[3] = 1.0f;
    v[4] = r[2];  v[5] = r[1];  v[6] = 1.0f; v[7] = 1.0f;
    v[8] = r[0];  v[9] = r[3];  v[10] = 0.0f; v[11] = 0.0f;
    v[12] = r[0]; v[13] = r[3]; v[14] = 0.0f; v[15] = 0.0f;
    v[16] = r[2]; v[17] = r[1]; v[18] = 1.0f; v[19] = 1.0f;
    v[20] = r[2]; v[21] = r[3]; v[22] = 1.0f; v[23] = 0.0f;
    if (rhi_buffer_replace(ms->vbo, sizeof v, v) != RHI_OK) return 0;
    ms->view_w = win_w;
    ms->view_h = win_h;
    return 1;
}

/* Covers the whole main target with the current picture.  rhi_cmd_clear_main sets the
 * viewport to the target's size, which is exactly what a full-window movie needs; the
 * caller's state (the game's own target selection, blend, depth, buffers and texture
 * bindings included) is saved around it, so a helper that draws after this one is none the
 * wiser.  The vertex array state stays clean: rhi_cmd_bind_vertex_buffer applies the bound
 * pipeline's layout, which leaves attributes 0 and 1 pointing at our own buffer - and the
 * game rebinds its buffers and layout before its next draw, as the scene target's draws do. */
void ms_draw(MovieScreen *ms) {
    int32_t w = 0, h = 0;
    if (!ms || !ms->frames_shown) return;
    rhi_drawable_size(&w, &h);
    if (w <= 0 || h <= 0) return;
    if (!ms->prepared && !ms_gpu_prepare(ms)) {
        ms->finished = 1;              /* no picture is possible: carry on to the front end */
        fprintf(stderr, "movie: %s cannot draw on this backend\n", ms->name);
        return;
    }
    if ((ms->view_w != w || ms->view_h != h) && !ms_gpu_quad(ms, w, h)) return;
    rhi_cmd_save_state(&ms->saved);
    /* the scene pass may leave a scaled viewport behind (iOS --render-scale 0.75): the reel fills the drawable */
    rhi_cmd_set_viewport(0, 0, w, h);
    rhi_cmd_clear_main((const float[4]){0.0f, 0.0f, 0.0f, 1.0f}, 1.0f);
    rhi_cmd_bind_pipeline(ms->pipe);
    rhi_cmd_bind_vertex_buffer(0, ms->vbo, 0);
    rhi_cmd_bind_texture(0, ms->tex);
    rhi_cmd_draw(6, 0);
    rhi_cmd_restore_state(&ms->saved);
}

/* ------------------------------------------------------------------ audio */

/* The audio thread.  The movie's 32 kHz stereo ring is down-mixed to mono and resampled by
 * linear interpolation, in fixed point so the 44100/32000 ratio costs no float divide per
 * sample.  It never calls mp_take_audio() (that lock is held through a frame decode) and
 * never decodes; on an empty ring it emits silence and flags the main thread, which then
 * holds the picture instead of running ahead of the sound. */
static void ms_audio_fill(void *user, int16_t *out, int frames) {
    MovieScreen *ms = (MovieScreen *)user;
    const long step = (long)(((double)MP_SAMPLE_RATE / 44100.0) * 65536.0 + 0.5);
    const long head = ms->pcm_head;
    /* Start at the oldest sample still in the ring rather than wherever the sink's position was
     * left. pcm_head and pcm_tail count samples of the reel's own 32 kHz stream from the first one
     * this host ever pulled, while the ring holds only MS_RING_FRAMES of them and ms_audio_pump()
     * indexes it with % MS_RING_FRAMES - so a tail that has run ahead of the head names a slot the
     * ring can no longer answer, `idx >= head` then holds for every sample of every buffer, and the
     * starvation branch below emits zeros for the whole reel while the picture, the ring and the
     * attach all look healthy. That is reachable whenever the sink attaches after the host has been
     * pulling audio for a while, which is what a late attach is. Head only grows, so this bites
     * once, at the attach; afterwards the tail advances legitimately with playback. */
    long pos = (ms->pcm_tail > head ? head : ms->pcm_tail) << 16;
    int i;
    for (i = 0; i < frames; i++) {
        const long idx = pos >> 16;
        const long frac = pos & 0xffff;
        int v;
        if (idx >= head) {
            ms->starved = 1;
            out[i] = 0;
            pos += step;
            continue;
        }
        {
            const long a = idx % MS_RING_FRAMES;
            const long b = (idx + 1 < head ? idx + 1 : idx) % MS_RING_FRAMES;
            int left = ms->pcm[a * 2] +
                       (int)(((long)(ms->pcm[b * 2] - ms->pcm[a * 2]) * frac) >> 16);
            int right = ms->pcm[a * 2 + 1] +
                        (int)(((long)(ms->pcm[b * 2 + 1] - ms->pcm[a * 2 + 1]) * frac) >> 16);
            v = (left + right) / 2;
        }
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        out[i] = (int16_t)v;
        pos += step;
    }
    ms->pcm_tail = pos >> 16;
}

/* Pull what the player has decoded but not handed out into this host's ring.  The player's
 * own queue is bounded (src/movie_player.c), so this loop is bounded.  The ring is 128 ms
 * deep against a callback that consumes 1024 frames (23 ms of movie sound) every 23 ms, so
 * the drain keeps up unless the main thread stalls for over half a ring; an overrun drops
 * the oldest half rather than blocking the audio thread. */
static void ms_audio_pump(MovieScreen *ms) {
    static int16_t buf[512 * MP_CHANNELS];
    int got;
    if (ms->silent) {   /* nobody plays the sound: drain it, or mp_done() never sees the ring empty */
        while (mp_take_audio(ms->mp, buf, 512) > 0) {}
        return;
    }
    while ((got = mp_take_audio(ms->mp, buf, 512)) > 0) {
        int i;
        if (ms->pulled + got > ms->pcm_tail + MS_RING_FRAMES) {
            long keep = ms->pulled - MS_RING_FRAMES / 2;
            if (keep > ms->pcm_tail) ms->pcm_tail = keep;
        }
        for (i = 0; i < got; i++) {
            const long slot = (ms->pulled + i) % MS_RING_FRAMES;
            ms->pcm[slot * 2] = buf[i * 2];
            ms->pcm[slot * 2 + 1] = buf[i * 2 + 1];
        }
        ms->pulled += got;
        ms->pcm_head = ms->pulled;     /* slots are filled before the head moves past them */
    }
}

static void ms_audio_stop(MovieScreen *ms) {
    if (ms->adev) {
        /* The player's audio thread may still be inside a frame decode when the host loses
         * interest (a skip cuts a reel short), and SDL_LockAudioDevice does not interrupt it:
         * the lock is taken again at the top of every callback, so one callback slot can be
         * held up to the length of a decode.  Handing the device back without waiting would
         * therefore let the game's own mix run while the decoder still holds its lock, and the
         * front end's first frames would be silent until it freed.  Pause first: SDL_PauseAudioDevice
         * waits for the callback in flight, so by the time the sink is cleared nobody can call
         * fill() any more and the game's sound resumes on a quiet device. */
        SDL_PauseAudioDevice(ms->adev, 1);
        audio_attach_sink(ms->adev, NULL);
        SDL_PauseAudioDevice(ms->adev, 0);
        ms->adev = 0;
        ms->silent = 1;
    }
}

/* ------------------------------------------------------------------ open / close */

MovieScreen *ms_open(const char *dataroot, const char *name) {
    const char *root = dataroot && *dataroot ? dataroot : ".";
    MovieScreen *ms;
    if (!ms_name_ok(name)) return NULL;
    ms = (MovieScreen *)calloc(1, sizeof *ms);
    if (!ms) return NULL;
    ms->mp = ms_open_try(root, name);
    if (!ms->mp) { free(ms); return NULL; }
    ms_stem(ms->name, sizeof ms->name, name);
    ms->w = mp_width(ms->mp);
    ms->h = mp_height(ms->mp);
    ms->rgb_frame = -1;
    if (ms->w <= 0 || ms->h <= 0 || ms->w > MS_MAX_SIDE || ms->h > MS_MAX_SIDE ||
        (ms->w & 1) || (ms->h & 1)) {
        fprintf(stderr, "movie: %s size %dx%d cannot be displayed\n", ms->name, ms->w, ms->h);
        mp_close(ms->mp);
        free(ms);
        return NULL;
    }
    ms->rgb = (unsigned char *)malloc((size_t)ms->w * (size_t)ms->h * 4);
    ms->pcm = (int16_t *)calloc((size_t)MS_RING_FRAMES * MP_CHANNELS, sizeof(int16_t));
    if (!ms->rgb || !ms->pcm) {
        free(ms->rgb);
        free(ms->pcm);
        mp_close(ms->mp);
        free(ms);
        return NULL;
    }
    ms->freq = SDL_GetPerformanceFrequency();
    if (!ms->freq) ms->freq = 1000;
    ms->view_w = ms->view_h = -1;
    ms->silent = 1;                    /* until ms_audio() says otherwise */
    printf("movie: start %s %dx%d %.0ffps\n", ms->name, ms->w, ms->h, mp_fps(ms->mp));
    return ms;
}

/* Attach the reel's soundtrack to the device, or retry an attach that failed earlier (called
 * again from ms_step while the reel is still running).
 *
 * The format is not the question and was never the question. The game opens its one device with
 * allowed_changes = 0 (src/audio.c), which in SDL2 means SDL keeps the *wanted* spec as the
 * callback spec and converts to whatever the hardware took inside SDL_RunAudio, after the
 * callback has filled the buffer (SDL_audio.c: device->callbackspec = *obtained, then
 * callback(..., device->callbackspec.size) and only then device->stream). So this fill() really
 * does get 44100 Hz mono S16 on the iPad too, where the hardware itself runs at 48 kHz stereo
 * float (SDL_coreaudio.m setPreferredSampleRate: / session.sampleRate). Following the obtained
 * spec down here would be wrong: it describes the buffer SDL hands the hardware, not ours.
 * src/audio.c logs both specs once, at the open, for the device log.
 *
 * What can leave a reel silent is the attach window. SDL's status call reports only this process's
 * own pause flag (SDL_audio.c SDL_GetAudioDeviceStatus reads device->paused), so "playing" here
 * is no promise the hardware is running - but "not playing" is a promise that it is not, and a
 * device still paused when the reel opens used to sentence the whole movie to silence with no
 * second try. An AVAudioSession interruption or a route change lands exactly there on a phone or
 * tablet, whereas a desktop is up and running before the process ever reaches this line.
 * Re-checking costs one status read per frame, so a reel that starts inside that window recovers
 * instead of playing two minutes of picture with nothing on it. */
static int ms_audio_try(MovieScreen *ms) {
    const SDL_AudioDeviceID adev = ms->adev_want;
    if (!adev || !mp_has_audio(ms->mp)) return 0;
    if (!audio_device_playing(adev)) return 0;
    ms->sink.fill = ms_audio_fill;
    ms->sink.user = ms;
    audio_attach_sink(adev, &ms->sink);
    ms->adev = adev;
    ms->silent = 0;
    ms->sound = 1;
    /* Where the reel's soundtrack starts on the device's side. audio_produced_frames() counts
     * device frames at 44.1 kHz, not samples of the reel's 32 kHz stream: the two scales differ by
     * 1.378 and must not be assigned to each other, which is why this is only a log line and
     * ms_audio_fill() resumes at the ring's own head instead. */
    printf("movie: audio %s attached, sink at device frame %lld (%s, source %d Hz stereo)\n",
           ms->name, (long long)audio_produced_frames(), audio_sink_format_text(),
           MP_SAMPLE_RATE);
    return 1;
}

int ms_audio(MovieScreen *ms, SDL_AudioDeviceID adev) {
    if (!ms || ms->t0 || !adev) return 0;
    ms->adev_want = adev;
    if (ms_audio_try(ms)) return 1;
    /* One line per reel, to stderr, and only when the reel really does have a soundtrack. */
    if (!mp_has_audio(ms->mp)) return 0;
    fprintf(stderr, "movie: %s plays silent (the game's audio device is not running)\n",
            ms->name);
    return 0;
}

void ms_close(MovieScreen *ms) {
    if (!ms) return;
    ms_audio_stop(ms);
    ms->adev_want = 0;             /* nothing left to retry: the reel is over */
    printf("movie: end %s frames=%ld skipped=%d\n", ms->name, ms->frames_shown,
           ms->skipped ? 1 : 0);
    ms_gpu_release(ms);
    free(ms->rgb);
    free(ms->pcm);
    mp_close(ms->mp);
    free(ms);
}

const char *ms_name(const MovieScreen *ms) { return ms ? ms->name : ""; }
long ms_frames_shown(const MovieScreen *ms) { return ms ? ms->frames_shown : 0; }
int ms_finished(const MovieScreen *ms) { return !ms || ms->finished; }

void ms_skip(MovieScreen *ms) {
    if (!ms || ms->finished) return;
    ms->skipped = 1;
    ms->ended = 1;
    ms->finished = 1;
    ms_audio_stop(ms);                 /* the game's own mix is back in charge at once */
}

/* Any deliberate press skips; a window close or resize does not, because the front end still
 * has to come up afterwards (a Quit during the movie would leave nothing to log). */
int ms_pump_event(MovieScreen *ms, const SDL_Event *e) {
    if (!ms || ms->finished || !e) return 0;
    switch (e->type) {
    case SDL_KEYDOWN:
    case SDL_MOUSEBUTTONDOWN:
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_JOYBUTTONDOWN:
    case SDL_FINGERDOWN:
        ms_skip(ms);
        return 1;
    default:
        return 0;
    }
}

/* ------------------------------------------------------------------ per frame */

/* One call per frame, inside the game's frame loop (so its limiter paces us too).  Returns 1
 * while there is a picture worth drawing. */
int ms_step(MovieScreen *ms) {
    double fps, wall;
    long shown;

    if (!ms || ms->finished) return 0;
    fps = mp_fps(ms->mp) > 0.0 ? mp_fps(ms->mp) : 25.0;
    if (!ms->t0) {
        ms->t0 = SDL_GetPerformanceCounter();
        /* The first picture has to reach the screen before the clock starts, so frame 0 is
         * shown for the whole of its own slot instead of being skipped by a step that already
         * asks for frame 1 (mp_step(0) is frame 0's window). */
        if (mp_step(ms->mp, 0.0) < 0) {
            fprintf(stderr, "movie: %s cannot decode its first frame\n", ms->name);
            ms->finished = 1;
            ms_audio_stop(ms);
            return 0;
        }
    }
    ms_audio_pump(ms);
    /* A reel whose attach was refused (the device was not PLAYING yet when ms_audio() ran) gets
     * one cheap re-check per frame until it lands; see ms_audio_try(). */
    if (ms->silent && ms->adev_want) ms_audio_try(ms);
    wall = (double)(SDL_GetPerformanceCounter() - ms->t0) / (double)ms->freq;
    /* The wall clock paces the picture, exactly as tools/movie_play.c does.  Pacing it off the
     * sound instead - which is what I tried first, on the theory that a picture must never
     * outrun its soundtrack - cannot work against this device: the game mixes mono at 44.1 kHz
     * while the reel is stereo at 32 kHz, so the sink consumes 0.73 movie frames per device
     * frame; the audio clock therefore reached only ~18 fps and the picture crawled at a third
     * of speed while the soundtrack played at full pitch and finished first.  The player's own
     * queue is what keeps picture and sound honest: mp_step() decodes audio along with the
     * video and will not run past the ring, so a host that drains it as here cannot get ahead of
     * its own soundtrack by more than the queue's lead. */
    ms->clock = wall;
    ms->starved = 0;

    if (mp_step(ms->mp, ms->clock) < 0) {
        fprintf(stderr, "movie: %s decode error at t=%.3f\n", ms->name, ms->clock);
        ms->ended = 1;
        ms->finished = 1;
        ms_audio_stop(ms);
        return 0;
    }
    shown = (long)mp_current_frame(ms->mp) + 1;
    if (shown > ms->frames_shown) {
        ms->frames_shown = shown;
        if (shown - 1 != ms->rgb_frame) {
            ms->rgb_frame = shown - 1;
            ms_to_rgb(ms);
            if (ms->prepared &&
                rhi_texture_upload(ms->tex, 0, 0, ms->rgb,
                                   (size_t)ms->w * (size_t)ms->h * 4) != RHI_OK)
                fprintf(stderr, "movie: %s texture upload failed\n", ms->name);
        }
    }

    /* The last picture holds for MS_AUDIO_TAIL past the end of the reel - that covers the
     * samples the device still had queued - and then the movie is over.  The bound is the wall
     * clock rather than the queue because retail reels stop their soundtrack before their last
     * picture (THX_logo: 125 audio frames of 150 video per `vp6_test scan`), so waiting for the
     * queue alone could outlast the reel and leave the host staring at a freeze frame. */
    if (mp_done(ms->mp)) {
        ms->ended = 1;
        if (!ms->sound ||
            wall >= (double)mp_frame_count(ms->mp) / fps + MS_AUDIO_TAIL) {
            ms->finished = 1;
            ms_audio_stop(ms);
        }
    }
    return 1;
}
