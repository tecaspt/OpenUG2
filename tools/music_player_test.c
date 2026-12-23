#include "music_mode.h"
#include "music_player.h"
#include "music.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

struct MusicStream { int song, position; };
int music_open(MusicFile *m, const char *root) { (void)root; m->nsongs = ST_TRAX_COUNT; return 1; }
void music_close(MusicFile *m) { (void)m; }
int music_song_stream(const MusicFile *m, int song) { (void)m; return song; }
MusicStream *music_stream_open(MusicFile *m, int index, int *rate, int *channels)
{
    (void)m; *rate = 44100; *channels = 1;
    MusicStream *s = malloc(sizeof *s); assert(s); s->song = index; s->position = 0; return s;
}
int music_stream_read(MusicStream *s, int16_t *out, int frames)
{ for (int i = 0; i < frames; i++) out[i] = (int16_t)(++s->position); return frames; }
void music_stream_close(MusicStream *s) { free(s); }

static void expect(MusicPlayer *p, int song, unsigned serial)
{
    unsigned actual = 0;
    assert(music_player_song(p, &actual) == song && actual == serial);
}
/* The host's per-frame rule over a scripted career: flow state, flags, race armed; after each step
 * the number of songs started so far (-1 playing means silent). */
typedef struct { const char *what; int state, returning, loading, race, movie; unsigned starts; int silent; } Step;

static void career_chain(const StProfile *profile)
{
    static const Step steps[] = {
        {"main menu",               GF_IDLE,       0, 0, 0, 0, 1, 0},
        {"profile, menu screens",   GF_IDLE,       0, 0, 0, 0, 1, 0},
        {"intro movie",             GF_IDLE,       0, 0, 0, 1, 1, 1},
        {"loading screen",          GF_TRACK,      0, 1, 0, 0, 1, 1},
        {"prologue race armed",     GF_ARM_CHECK,  0, 0, 1, 0, 1, 1},
        {"world appears",           GF_WAIT_RACE,  0, 0, 0, 0, 2, 0},
        {"racing",                  GF_RUNNING,    0, 0, 0, 0, 2, 0},
        {"hand-over reload",        GF_LOADING,    0, 1, 0, 0, 2, 0},
        {"SMS, pause, map, dialog", GF_RUNNING,    0, 0, 0, 0, 2, 0},
        {"car switch at a shop",    GF_CAR,        0, 1, 0, 0, 2, 0},
        {"shop movie",              GF_RUNNING,    0, 0, 0, 0, 2, 0},
        {"race start",              GF_ARM_CHECK,  0, 0, 1, 0, 3, 0},
        {"race restart",            GF_ARM_CHECK,  0, 0, 1, 0, 4, 0},
        {"results",                 GF_RESULTS,    0, 0, 0, 0, 4, 0},
        {"quit",                    GF_QUIT_MAIN,  0, 0, 0, 0, 4, 1},
        {"restoring main",          GF_IDLE,       1, 1, 0, 0, 4, 1},
        {"main menu again",         GF_IDLE,       0, 0, 0, 0, 5, 0},
    };
    MusicPlayer *p = music_player_create("", 44100); assert(p);
    music_player_configure(p, profile);
    MusicMode mode = MUSIC_FRONT;
    for (unsigned i = 0; i < sizeof steps / sizeof *steps; i++) {
        const Step *t = &steps[i];
        if (t->movie) music_player_mode(p, MUSIC_SILENT);
        if (t->race) music_player_race_start(p);
        else if (!t->movie) {
            mode = music_mode_for(mode, 1, t->state, t->returning, t->loading);
            music_player_mode(p, mode);
        }
        if (t->race) { mode = music_mode_for(mode, 1, t->state, t->returning, t->loading); music_player_mode(p, mode); }
        unsigned serial = 0;
        int song = music_player_song(p, &serial);
        printf("  %-24s starts=%u song=%d\n", t->what, serial, song);
        assert(serial == t->starts && (song < 0) == t->silent);
    }
    assert(music_mode_for(MUSIC_FRONT, 0, GF_IDLE, 0, 0) == MUSIC_WORLD);   /* no menu: free roam */
    music_player_destroy(p);
}

int main(void)
{
    StProfile boot = {0};
    for (int i = 0; i < ST_TRAX_COUNT; i++) boot.trax[i] = (StTraxEntry){(unsigned)i, 3};
    boot.audio.trax_order = 1;
    MusicPlayer *first = music_player_create("", 44100); assert(first);
    music_player_configure(first, &boot); expect(first, 0, 1);
    music_player_destroy(first);

    StProfile profile = {0};
    profile.trax[0] = (StTraxEntry){5, 1};
    profile.trax[1] = (StTraxEntry){3, 2};
    profile.trax[2] = (StTraxEntry){8, 3};
    MusicPlayer *p = music_player_create("", 44100); assert(p);
    music_player_configure(p, &profile); expect(p, 5, 1);
    int16_t samples[32] = {0};
    music_player_render(p, samples, 1, 1); /* clear initial flush */
    music_player_pump(p);
    music_player_render(p, samples, 8, 1);
    music_player_pause(p, 1);
    /* The main loop reapplies the profile on every paused frame. */
    music_player_configure(p, &profile);
    music_player_pump(p);
    int16_t paused[8] = {0};
    music_player_render(p, paused, 8, 1);
    for (int i = 0; i < 8; i++) assert(paused[i] == 0);
    expect(p, 5, 1);
    music_player_pause(p, 0);
    int16_t resumed[8] = {0};
    music_player_render(p, resumed, 8, 1);
    assert(resumed[0] == samples[7] + 1);
    expect(p, 5, 1);
    music_player_mode(p, MUSIC_WORLD); expect(p, 3, 2);
    music_player_mode(p, MUSIC_FRONT); expect(p, 8, 3);
    music_player_mode(p, MUSIC_WORLD); expect(p, 8, 4);
    music_player_mode(p, MUSIC_WORLD); expect(p, 8, 4);
    music_player_configure(p, &profile); expect(p, 8, 4);
    profile.trax[1].mode = 0;
    music_player_configure(p, &profile); expect(p, 8, 5);
    music_player_mode(p, MUSIC_FRONT); expect(p, 5, 6);
    music_player_destroy(p);
    for (int i = 0; i < 3; i++) profile.trax[i].mode = 3;
    career_chain(&profile);
    puts("music player: ok");
    return 0;
}
