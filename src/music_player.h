/* Music playback on top of music.c: the main thread decodes into a ring, the audio callback mixes.
 * Output is mono at the device rate (audio.c opens 44.1 kHz mono). */
#ifndef MUSIC_PLAYER_H
#define MUSIC_PLAYER_H

#include <stdint.h>
#include "settings.h"

typedef struct MusicPlayer MusicPlayer;

MusicPlayer *music_player_create(const char *dataroot, int device_rate);
void music_player_destroy(MusicPlayer *p);

/* Configure from the active profile; a change resets both selection cycles. */
void music_player_configure(MusicPlayer *p, const StProfile *profile);
/* Select front end (0) or in game (1). */
void music_player_context(MusicPlayer *p, int in_game);
/* Freeze playback and retain the current stream and buffered samples. */
void music_player_pause(MusicPlayer *p, int paused);
/* Silence and stop decoding while the return loading frame owns presentation. */
void music_player_hold(MusicPlayer *p, int hold);
/* After Main is presented: leave results ambience and start one FE song atomically. */
void music_player_menu_ready(MusicPlayer *p);
/* Main thread, every frame: keeps about one second decoded ahead. */
void music_player_pump(MusicPlayer *p);
/* Audio thread: adds gain * music into out (mono s16). Never blocks or decodes. */
void music_player_render(MusicPlayer *p, int16_t *out, int frames, float gain);

/* Song now playing (song-table index) or -1, and a counter that changes on every new song
 * (for the now-playing caption, docs/parity/MUSIC-CHYRON.md). */
int  music_player_song(const MusicPlayer *p, unsigned *serial);

/* Stream 0 of MusicSFx.mus, an ambient bed of distant engines that is not one of the songs.
 * on=1 loops it in place of the playlist; on=0 resumes the playlist with the next song.
 * Owner observation (2026-12-17): retail plays it behind the post-race results screen. */
void music_player_ambient(MusicPlayer *p, int on);

#endif
