#include "fe_trace.h"
/* See music_player.h. */
#include "music_player.h"
#include "music.h"
#include "music_trax.h"

#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>

#define RING (1 << 17)                  /* stereo frames, ~3 s at 44.1 kHz */

struct MusicPlayer {
    MusicFile file;
    MusicStream *stream;
    int rate, out_rate, channels;
    MusicTrax trax;
    int context;
    double born;                        /* for the song log */
    int song;
    int ambient;                        /* 1: stream 0 loops instead of the playlist */
    unsigned serial;
    double phase;                       /* resampler position between in[0] and in[1] */
    float in_prev[2], in_cur[2];
    int16_t ring[RING][2];
    atomic_uint wr, rd;                 /* single producer (pump), single consumer (render) */
    atomic_int paused;                  /* preserve both buffered audio and decoder position */
    atomic_int held;                    /* loading owns presentation and audio */
    atomic_int flush;                   /* consumer drops buffered audio when set */
};

static double now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}

MusicPlayer *music_player_create(const char *dataroot, int device_rate)
{
    MusicPlayer *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    if (!music_open(&p->file, dataroot) || p->file.nsongs <= 0) { music_close(&p->file); free(p); return NULL; }
    p->out_rate = device_rate > 0 ? device_rate : 44100;
    p->song = -1;
    p->born = now_seconds();
    return p;
}

void music_player_destroy(MusicPlayer *p)
{
    if (!p) return;
    music_stream_close(p->stream);
    music_close(&p->file);
    free(p);
}

static int start_song(MusicPlayer *p, int song, const char *reason)
{
    int stream = music_song_stream(&p->file, song);
    if (stream < 0) return 0;
    p->stream = music_stream_open(&p->file, stream, &p->rate, &p->channels);
    if (!p->stream) return 0;
    p->song = song;
    p->serial++;
    fe_trace("music start song=%d serial=%u context=%d ambient=%d", song, p->serial, p->context, p->ambient);
    p->phase = 0; memset(p->in_prev, 0, sizeof p->in_prev); memset(p->in_cur, 0, sizeof p->in_cur);
    printf("music: t=%.2f start song=%d list=%s reason=%s\n", now_seconds() - p->born, song,
           p->context ? "world" : "front", reason);
    return 1;
}

static void start_next(MusicPlayer *p, const char *reason)
{
    fe_trace("music stop song=%d ambient=%d", p->song, p->ambient);
    music_stream_close(p->stream);
    p->stream = NULL;
    p->song = -1;
    /* Skip unavailable streams, bounded by one cycle. */
    for (int i = 0; i < ST_TRAX_COUNT; i++) {
        int song = music_trax_next(&p->trax, p->context);
        if (song < 0) return;
        if (start_song(p, song, reason)) return;
    }
}

void music_player_configure(MusicPlayer *p, const StProfile *profile)
{
    if (!p || !profile || !music_trax_configure(&p->trax, profile)) return;
    atomic_store(&p->flush, 1);
    if (!atomic_load(&p->held)) start_next(p, "trax settings");
}

/* EA Trax page, Accept on a song (0x56b20b calls 0x480c10 with its track). */
void music_player_play(MusicPlayer *p, int song)
{
    if (!p || song < 0 || atomic_load(&p->held)) return;
    atomic_store(&p->flush, 1);
    music_stream_close(p->stream);
    p->stream = NULL;
    p->song = -1;
    if (!start_song(p, song, "trax page")) start_next(p, "trax page");
}

/* Frontend setup enters audio mode 1, including shop loads. World loading
 * stops playback until PC_Loading is gone. The frontend and the world
 * keep independent lists. */
void music_player_mode(MusicPlayer *p, MusicMode mode)
{
    if (!p) return;
    if (mode == MUSIC_SILENT) {
        if (atomic_load(&p->held)) return;
        atomic_store(&p->held, 1);
        atomic_store(&p->flush, 1);
        fe_trace("music stop song=%d ambient=%d", p->song, p->ambient);
        printf("music: t=%.2f stop song=%d\n", now_seconds() - p->born, p->song);
        music_stream_close(p->stream);
        p->stream = NULL;
        p->song = -1;
        return;
    }
    int held = atomic_load(&p->held);
    if (!held && p->context == (int)mode) return;
    p->context = (int)mode;
    if (held) {
        p->ambient = 0;
        atomic_store(&p->paused, 0);    /* quitting from the pause menu left the world song frozen */
    }
    atomic_store(&p->flush, 1);
    start_next(p, mode == MUSIC_WORLD ? "world entered" : "front end entered");
    atomic_store(&p->held, 0);
}

void music_player_race_start(MusicPlayer *p)
{
    if (!p || atomic_load(&p->held)) return;
    p->ambient = 0;
    atomic_store(&p->flush, 1);
    start_next(p, "race start");
}

void music_player_hold(MusicPlayer *p, int hold)
{
    if (hold) music_player_mode(p, MUSIC_SILENT);
}

void music_player_menu_ready(MusicPlayer *p)
{
    if (!p || !atomic_load(&p->held)) return;
    music_player_mode(p, MUSIC_FRONT);
    fe_trace("music return-ready");
}

void music_player_pump(MusicPlayer *p)
{
    if (!p || atomic_load(&p->held) || atomic_load(&p->paused) || atomic_load(&p->flush)) return;      /* wait until the callback has dropped old audio */
    int16_t buf[2 * 1152];
    while (p->stream) {
        unsigned wr = atomic_load(&p->wr), rd = atomic_load(&p->rd);
        unsigned room = RING - 1 - (wr - rd);
        if (wr - rd > (unsigned)p->out_rate) break;  /* one second ahead is enough */
        int got = music_stream_read(p->stream, buf, 1152);
        if (got <= 0 && p->ambient) {               /* ambient bed loops */
            music_stream_close(p->stream);
            p->stream = music_stream_open(&p->file, 0, &p->rate, &p->channels);
            continue;
        }
        if (got <= 0) {                             /* song ended: next playlist entry */
            start_next(p, "song ended");
            continue;
        }
        double step = (double)p->rate / p->out_rate;
        for (int i = 0; i < got; i++) {
            for (int c = 0; c < 2; c++) {
                p->in_prev[c] = p->in_cur[c];
                p->in_cur[c] = buf[p->channels == 2 ? 2 * i + c : i];
            }
            while (p->phase < 1.0 && room) {        /* linear interpolation 32 kHz -> device rate */
                for (int c = 0; c < 2; c++) {
                    float y = p->in_prev[c] + (p->in_cur[c] - p->in_prev[c]) * (float)p->phase;
                    p->ring[wr % RING][c] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
                }
                wr++; room--; p->phase += step;
            }
            p->phase -= 1.0;
        }
        atomic_store(&p->wr, wr);
    }
}

static void render_channels(MusicPlayer *p, int16_t *out, int frames, float gain, int channels)
{
    if (!p || atomic_load(&p->held) || atomic_load(&p->paused)) return;
    unsigned rd = atomic_load(&p->rd), wr = atomic_load(&p->wr);
    if (atomic_load(&p->flush)) { atomic_store(&p->rd, wr); atomic_store(&p->flush, 0); return; }
    for (int i = 0; i < frames && rd != wr; i++, rd++) {
        for (int c = 0; c < channels; c++) {
            float sample = channels == 2 ? p->ring[rd % RING][c] :
                .5f * ((float)p->ring[rd % RING][0] + p->ring[rd % RING][1]);
            int v = out[i * channels + c] + (int)(sample * gain);
            out[i * channels + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
    atomic_store(&p->rd, rd);
}

void music_player_render(MusicPlayer *p, int16_t *out, int frames, float gain)
{
    render_channels(p, out, frames, gain, 1);
}
void music_player_render_stereo(MusicPlayer *p, int16_t *out, int frames, float gain)
{
    render_channels(p, out, frames, gain, 2);
}

int music_player_song(const MusicPlayer *p, unsigned *serial)
{
    if (!p) return -1;
    if (serial) *serial = p->serial;
    return atomic_load(&p->held) ? -1 : p->song;
}

void music_player_ambient(MusicPlayer *p, int on)
{
    if (!p || atomic_load(&p->held) || !!on == p->ambient) return;
    fe_trace("music ambient=%d", !!on);
    p->ambient = !!on;
    atomic_store(&p->flush, 1);
    if (p->ambient) {
        music_stream_close(p->stream);
        p->stream = music_stream_open(&p->file, 0, &p->rate, &p->channels);
        p->song = -1;
        p->phase = 0; memset(p->in_prev, 0, sizeof p->in_prev); memset(p->in_cur, 0, sizeof p->in_cur);
    } else {
        start_next(p, "after results");         /* back to the playlist with the next song */
    }
}

void music_player_pause(MusicPlayer *p, int paused)
{
    if (p) atomic_store(&p->paused, !!paused);
}
