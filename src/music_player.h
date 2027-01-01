/* Music playback on top of music.c: the main thread decodes into a ring, the audio callback mixes.
 * Output preserves the source channels at the device rate. */
#ifndef MUSIC_PLAYER_H
#define MUSIC_PLAYER_H

#include <stddef.h>
#include <stdint.h>
#include "settings.h"

typedef struct MusicPlayer MusicPlayer;

MusicPlayer *music_player_create(const char *dataroot, int device_rate);
void music_player_destroy(MusicPlayer *p);

/* Configure from the active profile; a change resets both selection cycles. */
void music_player_configure(MusicPlayer *p, const StProfile *profile);
/* Play one song of the table now; -1 does nothing. */
void music_player_play(MusicPlayer *p, int song);
/* The one input of the song rule (music_mode.h): game mode, never which screen is open. A change of
 * mode to front end or world starts one song of that list; the same mode again does nothing.
 * MUSIC_SILENT (movies, loading) drops the song until the next front end or world. */
typedef enum { MUSIC_FRONT = 0, MUSIC_WORLD = 1, MUSIC_SILENT = 2 } MusicMode;
void music_player_mode(MusicPlayer *p, MusicMode mode);
/* Resolve a whole game frame before consuming a playlist entry. Results
 * override the world. Drag and Drift use the city stream in the world. */
void music_player_scene(MusicPlayer *p, MusicMode mode, int results, int race_start, int quiet_race);
/* Read installed city references at startup, before pumping the decoder. */
int music_player_city_bind(MusicPlayer *p, const unsigned char *exe, size_t size);
int music_player_city_active(const MusicPlayer *p);
void music_player_city_frame(MusicPlayer *p, int zone, int changed, float gain);
/* A race is armed: a new song when already in the world (docs/parity/MUSIC.md). */
void music_player_race_start(MusicPlayer *p);
/* Freeze playback and retain the current stream and buffered samples. */
void music_player_pause(MusicPlayer *p, int paused);
/* music_player_mode(MUSIC_SILENT) for the return loading frame. */
void music_player_hold(MusicPlayer *p, int hold);
/* After Main is presented: leave results ambience and start one FE song atomically. */
void music_player_menu_ready(MusicPlayer *p);
/* Main thread, every frame: keeps about one second decoded ahead. */
void music_player_pump(MusicPlayer *p);
/* Audio thread, mono or interleaved stereo. Return 1 when the samples
 * were city sounds with their own final gain. Never block or decode. */
int music_player_render(MusicPlayer *p, int16_t *out, int frames, float gain);
int music_player_render_stereo(MusicPlayer *p, int16_t *out, int frames, float gain);

/* Song now playing (song-table index) or -1, and a counter that changes on every new song
 * (for the now-playing caption, docs/parity/MUSIC-CHYRON.md). */
int  music_player_song(const MusicPlayer *p, unsigned *serial);

/* Stream 0 of MusicSFx.mus, an ambient bed of distant engines that is not one of the songs.
 * on=1 loops it in place of the playlist; on=0 resumes the playlist with the next song.
 * Owner observation (2026-12-17): retail plays it behind the post-race results screen. */
void music_player_ambient(MusicPlayer *p, int on);

#endif
