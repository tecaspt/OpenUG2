#include "fe_trace.h"
/* See music_player.h. */
#include "music_player.h"
#include "music.h"
#include "music_trax.h"
#include "city_ambience_catalog.h"

#include <math.h>

#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>

#define RING (1 << 17)                  /* stereo frames, ~3 s at 44.1 kHz */

typedef enum { PLAYLIST, RESULTS_BED, CITY_BED } StreamSource;

struct MusicPlayer {
    MusicFile file;
    MusicStream *stream;
    int rate, out_rate, channels;
    MusicTrax trax;
    int context;
    double born;                        /* for the song log */
    int song;
    StreamSource source;
    int section, city_zone;
    int scene_managed, world_muted, trax_dirty, unavailable;
    CityAmbienceCatalog city_catalog;
    unsigned serial;
    double phase;                       /* resampler position between in[0] and in[1] */
    float in_prev[2], in_cur[2];
    int16_t ring[RING][2];
    atomic_uint wr, rd;                 /* single producer (pump), single consumer (render) */
    atomic_int paused;                  /* preserve both buffered audio and decoder position */
    atomic_int held;                    /* loading owns presentation and audio */
    atomic_int ring_city;               /* gain class of the published samples */
    _Atomic float city_gain;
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
    p->song = p->section = p->city_zone = -1;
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

static void close_stream(MusicPlayer *p)
{
    music_stream_close(p->stream);
    p->stream = NULL;
    p->song = p->section = -1;
}

static int open_section(MusicPlayer *p, int section, int reset)
{
    if (section < 0) return 0;
    p->stream = music_stream_open(&p->file, section, &p->rate, &p->channels);
    if (!p->stream) return 0;
    p->section = section;
    if (reset) {
        p->phase = 0;
        memset(p->in_prev, 0, sizeof p->in_prev);
        memset(p->in_cur, 0, sizeof p->in_cur);
    }
    return 1;
}

static int start_song(MusicPlayer *p, int song, const char *reason)
{
    if (!open_section(p, music_song_stream(&p->file, song), 1)) return 0;
    p->song = song;
    p->serial++;
    fe_trace("music start song=%d serial=%u context=%d ambient=0", song, p->serial, p->context);
    printf("music: t=%.2f start song=%d list=%s reason=%s\n", now_seconds() - p->born, song,
           p->context ? "world" : "front", reason);
    return 1;
}

static void no_songs(MusicPlayer *p)
{
    if (p->context != MUSIC_WORLD || !p->scene_managed) return;
    p->unavailable = 1;
    p->source = CITY_BED;
    p->city_zone = -1;
    atomic_store(&p->flush, 1);
}

static void start_next(MusicPlayer *p, const char *reason)
{
    fe_trace("music stop song=%d ambient=%d", p->song, p->source == RESULTS_BED);
    close_stream(p);
    for (int i = 0; i < ST_TRAX_COUNT; i++) {
        int song = music_trax_next(&p->trax, p->context);
        if (song < 0) break;
        if (start_song(p, song, reason)) return;
    }
    no_songs(p);
}

void music_player_configure(MusicPlayer *p, const StProfile *profile)
{
    if (!p || !profile) return;
    p->world_muted = !(profile->audio.master > 0 && profile->audio.game_music > 0);
    if (!music_trax_configure(&p->trax, profile)) return;
    p->unavailable = 0;
    if (atomic_load(&p->held) || p->source != PLAYLIST) return;
    if (p->scene_managed && p->context == MUSIC_WORLD) {
        /* Wait for this frame's race type and results state. */
        p->trax_dirty = 1;
        return;
    }
    atomic_store(&p->flush, 1);
    start_next(p, "trax settings");
}

/* EA Trax page, Accept on a song (0x56b20b calls 0x480c10 with its track). */
void music_player_play(MusicPlayer *p, int song)
{
    if (!p || song < 0 || atomic_load(&p->held)) return;
    atomic_store(&p->flush, 1);
    close_stream(p);
    p->source = PLAYLIST;
    p->trax_dirty = 0;
    if (!start_song(p, song, "trax page")) start_next(p, "trax page");
}

/* Resolve the source before opening anything or consuming a playlist
 * entry. Only the producer thread owns the decoder and selection state. */
static void select_stream(MusicPlayer *p, MusicMode mode, StreamSource source, int restart)
{
    int held = atomic_load(&p->held);
    if (mode == MUSIC_SILENT) {
        if (held) return;
        atomic_store(&p->held, 1);
        atomic_store(&p->flush, 1);
        fe_trace("music stop song=%d ambient=%d", p->song, p->source == RESULTS_BED);
        printf("music: t=%.2f stop song=%d\n", now_seconds() - p->born, p->song);
        close_stream(p);
        return;
    }
    if (!held && p->context == (int)mode && p->source == source && !restart && !p->trax_dirty) return;
    atomic_store(&p->flush, 1);
    if (held) atomic_store(&p->paused, 0);
    if ((p->source == RESULTS_BED) != (source == RESULTS_BED))
        fe_trace("music ambient=%d", source == RESULTS_BED);
    p->context = (int)mode;
    p->source = source;
    p->city_zone = -1;
    p->trax_dirty = 0;
    if (source == PLAYLIST) {
        start_next(p, restart ? "race start" : mode == MUSIC_WORLD ? "world entered" : "front end entered");
    } else {
        close_stream(p);
        if (source == RESULTS_BED) open_section(p, 0, 1);
    }
    atomic_store(&p->held, 0);
}

void music_player_scene(MusicPlayer *p, MusicMode mode, int results, int race_start, int quiet_race)
{
    if (!p) return;
    p->scene_managed = 1;
    StreamSource source = PLAYLIST;
    if (mode == MUSIC_WORLD) {
        if (results) source = RESULTS_BED;
        else if (quiet_race || p->world_muted || !p->trax.configured[1] || p->unavailable)
            source = CITY_BED;
    }
    select_stream(p, mode, source, mode == MUSIC_WORLD && !results && race_start);
}

void music_player_mode(MusicPlayer *p, MusicMode mode)
{
    if (!p || (mode != MUSIC_SILENT && !atomic_load(&p->held) && p->context == (int)mode)) return;
    select_stream(p, mode, PLAYLIST, 0);
}

void music_player_race_start(MusicPlayer *p)
{
    if (!p || atomic_load(&p->held)) return;
    select_stream(p, (MusicMode)p->context, p->source == CITY_BED ? CITY_BED : PLAYLIST, 1);
}

void music_player_ambient(MusicPlayer *p, int on)
{
    if (!p || atomic_load(&p->held) || !!on == (p->source == RESULTS_BED)) return;
    select_stream(p, (MusicMode)p->context, on ? RESULTS_BED : PLAYLIST, 0);
}

int music_player_city_bind(MusicPlayer *p, const unsigned char *exe, size_t size)
{
    return p && city_ambience_catalog_read(&p->city_catalog, &p->file, exe, size);
}

int music_player_city_active(const MusicPlayer *p)
{
    return p && !atomic_load(&p->held) && p->source == CITY_BED;
}

void music_player_city_frame(MusicPlayer *p, int zone, int changed, float gain)
{
    if (!music_player_city_active(p) || atomic_load(&p->paused)) return;
    atomic_store(&p->city_gain, isfinite(gain) && gain > 0 ? gain : 0);
    if (!changed && p->city_zone == zone) return;
    p->city_zone = zone;
    atomic_store(&p->flush, 1);
    close_stream(p);
    open_section(p, city_ambience_stream(&p->city_catalog, zone), 1);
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
    int empty = 0;
    while (p->stream) {
        unsigned wr = atomic_load(&p->wr), rd = atomic_load(&p->rd);
        unsigned room = RING - 1 - (wr - rd);
        if (!room || wr - rd > (unsigned)p->out_rate) break;  /* one second ahead is enough */
        int got = music_stream_read(p->stream, buf, 1152);
        if (got <= 0) {
            /* Preserve the loop index and resampler phase at a clean seam.
             * An empty or unreadable section must not spin the game thread. */
            if (p->source != PLAYLIST) {
                int section = p->section;
                close_stream(p);
                if (empty++ || !open_section(p, section, 0)) return;
            } else {
                if (++empty > ST_TRAX_COUNT) {
                    close_stream(p);
                    no_songs(p);
                    return;
                }
                start_next(p, "song ended");
            }
            continue;
        }
        empty = 0;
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
        /* Changing gain class always requires a consumed flush. Natural
         * playlist and loop boundaries keep the same class. Publish it
         * before the new write cursor, never from a selection request. */
        atomic_store(&p->ring_city, p->source == CITY_BED);
        atomic_store(&p->wr, wr);
    }
}

static int render_channels(MusicPlayer *p, int16_t *out, int frames, float gain, int channels)
{
    if (!p || atomic_load(&p->held) || atomic_load(&p->paused)) return 0;
    unsigned rd = atomic_load(&p->rd), wr = atomic_load(&p->wr);
    if (atomic_load(&p->flush)) { atomic_store(&p->rd, wr); atomic_store(&p->flush, 0); return 0; }
    if (rd == wr || frames <= 0) return 0;
    int city = atomic_load(&p->ring_city);
    if (city) gain = atomic_load(&p->city_gain);
    for (int i = 0; i < frames && rd != wr; i++, rd++) {
        for (int c = 0; c < channels; c++) {
            float sample = channels == 2 ? p->ring[rd % RING][c] :
                .5f * ((float)p->ring[rd % RING][0] + p->ring[rd % RING][1]);
            float scaled = sample * gain;
            int v = out[i * channels + c] +
                    (scaled > 65535 ? 65535 : scaled < -65535 ? -65535 : (int)scaled);
            out[i * channels + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
    atomic_store(&p->rd, rd);
    return city;
}

int music_player_render(MusicPlayer *p, int16_t *out, int frames, float gain)
{
    return render_channels(p, out, frames, gain, 1);
}
int music_player_render_stereo(MusicPlayer *p, int16_t *out, int frames, float gain)
{
    return render_channels(p, out, frames, gain, 2);
}

int music_player_song(const MusicPlayer *p, unsigned *serial)
{
    if (!p) return -1;
    if (serial) *serial = p->serial;
    return atomic_load(&p->held) ? -1 : p->song;
}

void music_player_pause(MusicPlayer *p, int paused)
{
    if (p) atomic_store(&p->paused, !!paused);
}
