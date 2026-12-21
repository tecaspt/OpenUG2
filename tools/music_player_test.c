#include "music_player.h"
#include "music.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

struct MusicStream { int song; };
int music_open(MusicFile *m, const char *root) { (void)root; m->nsongs = ST_TRAX_COUNT; return 1; }
void music_close(MusicFile *m) { (void)m; }
int music_song_stream(const MusicFile *m, int song) { (void)m; return song; }
MusicStream *music_stream_open(MusicFile *m, int index, int *rate, int *channels)
{
    (void)m; *rate = 44100; *channels = 1;
    MusicStream *s = malloc(sizeof *s); assert(s); s->song = index; return s;
}
int music_stream_read(MusicStream *s, int16_t *out, int frames)
{ (void)s; (void)out; (void)frames; return 0; }
void music_stream_close(MusicStream *s) { free(s); }

static void expect(MusicPlayer *p, int song, unsigned serial)
{
    unsigned actual = 0;
    assert(music_player_song(p, &actual) == song && actual == serial);
}
int main(void)
{
    StProfile profile = {0};
    profile.trax[0] = (StTraxEntry){5, 1};
    profile.trax[1] = (StTraxEntry){3, 2};
    profile.trax[2] = (StTraxEntry){8, 3};
    MusicPlayer *p = music_player_create("", 44100); assert(p);
    music_player_configure(p, &profile); expect(p, 5, 1);
    music_player_context(p, 1); expect(p, 3, 2);
    music_player_context(p, 0); expect(p, 8, 3);
    music_player_context(p, 1); expect(p, 8, 4);
    music_player_context(p, 1); expect(p, 8, 4);
    music_player_configure(p, &profile); expect(p, 8, 4);
    profile.trax[1].mode = 0;
    music_player_configure(p, &profile); expect(p, 8, 5);
    music_player_context(p, 0); expect(p, 5, 6);
    music_player_destroy(p);
    puts("music player: ok");
    return 0;
}
