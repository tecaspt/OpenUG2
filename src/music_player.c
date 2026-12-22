#include "fe_trace.h"
/* See music_player.h. */
#include "music_player.h"
#include "music.h"
#include "music_trax.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define RING (1 << 17)                  /* mono frames, ~3 s at 44.1 kHz */

struct MusicPlayer {
    MusicFile file;
    MusicStream *stream;
    int rate, out_rate, channels;
    MusicTrax trax;
    int context;
    int song;
    int ambient;                        /* 1: stream 0 loops instead of the playlist */
    unsigned serial;
    double phase;                       /* resampler position between in[0] and in[1] */
    float in_prev, in_cur;
    int16_t ring[RING];
    atomic_uint wr, rd;                 /* single producer (pump), single consumer (render) */
    atomic_int paused;                  /* preserve both buffered audio and decoder position */
    atomic_int held;                    /* loading owns presentation and audio */
    atomic_int flush;                   /* consumer drops buffered audio when set */
};

MusicPlayer *music_player_create(const char *dataroot, int device_rate)
{
    MusicPlayer *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    if (!music_open(&p->file, dataroot) || p->file.nsongs <= 0) { music_close(&p->file); free(p); return NULL; }
    p->out_rate = device_rate > 0 ? device_rate : 44100;
    p->song = -1;

    return p;
}

void music_player_destroy(MusicPlayer *p)
{
    if (!p) return;
    music_stream_close(p->stream);
    music_close(&p->file);
    free(p);
}

static void start_next(MusicPlayer *p)
{
    fe_trace("music stop song=%d ambient=%d", p->song, p->ambient);
    music_stream_close(p->stream);
    p->stream = NULL;
    p->song = -1;
    /* Skip unavailable streams, bounded by one cycle. */
    for (int i = 0; i < ST_TRAX_COUNT; i++) {
        int song = music_trax_next(&p->trax, p->context);
        if (song < 0) return;
        int stream = music_song_stream(&p->file, song);
        if (stream < 0) continue;
        p->stream = music_stream_open(&p->file, stream, &p->rate, &p->channels);
        if (!p->stream) continue;
        p->song = song;
        p->serial++;
        fe_trace("music start song=%d serial=%u context=%d ambient=%d", song, p->serial, p->context, p->ambient);
        p->phase = 0; p->in_prev = p->in_cur = 0;
        return;
    }
}

void music_player_configure(MusicPlayer *p, const StProfile *profile)
{
    if (!p || !profile || !music_trax_configure(&p->trax, profile)) return;
    atomic_store(&p->flush, 1);
    if (!atomic_load(&p->held)) start_next(p);
}

void music_player_context(MusicPlayer *p, int in_game)
{
    if (!p || p->context == !!in_game) return;
    p->context = !!in_game;
    /* Owner observation from retail play (2026-12-17): each switch starts the next
     * song in the new context; both lists retain their own selection position. */
    atomic_store(&p->flush, 1);
    if (!atomic_load(&p->held)) start_next(p);
}

void music_player_hold(MusicPlayer *p, int hold)
{
    if (p) atomic_store(&p->held, !!hold);
}

void music_player_menu_ready(MusicPlayer *p)
{
    if (!p || !atomic_load(&p->held)) return;
    p->context = 0;
    p->ambient = 0;
    atomic_store(&p->paused, 0);        /* quitting from the pause menu left the race song frozen */
    atomic_store(&p->flush, 1);
    start_next(p);
    atomic_store(&p->held, 0);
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
            start_next(p);
            continue;
        }
        double step = (double)p->rate / p->out_rate;
        for (int i = 0; i < got; i++) {
            float x = p->channels == 2 ? 0.5f * ((float)buf[2 * i] + (float)buf[2 * i + 1]) : (float)buf[i];
            p->in_prev = p->in_cur; p->in_cur = x;
            while (p->phase < 1.0 && room) {        /* linear interpolation 32 kHz -> device rate */
                float y = p->in_prev + (p->in_cur - p->in_prev) * (float)p->phase;
                p->ring[wr % RING] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
                wr++; room--; p->phase += step;
            }
            p->phase -= 1.0;
        }
        atomic_store(&p->wr, wr);
    }
}

void music_player_render(MusicPlayer *p, int16_t *out, int frames, float gain)
{
    if (!p || atomic_load(&p->held) || atomic_load(&p->paused)) return;
    unsigned rd = atomic_load(&p->rd), wr = atomic_load(&p->wr);
    if (atomic_load(&p->flush)) { atomic_store(&p->rd, wr); atomic_store(&p->flush, 0); return; }
    for (int i = 0; i < frames && rd != wr; i++, rd++) {
        int v = out[i] + (int)(p->ring[rd % RING] * gain);
        out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    atomic_store(&p->rd, rd);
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
        p->phase = 0; p->in_prev = p->in_cur = 0;
    } else {
        start_next(p);                          /* back to the playlist with the next song */
    }
}

void music_player_pause(MusicPlayer *p, int paused)
{
    if (p) atomic_store(&p->paused, !!paused);
}
