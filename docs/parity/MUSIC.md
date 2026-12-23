# In-game music

Data: SDATA/sdat.viv (BIG4) entries pfdata/MusicSFx.mpf (6,840 bytes, magic "xDFP", version 4; a u16 offset table from 0x20, then 16-byte event records) and pfdata/MusicSFx.mus (125,873,408 bytes at archive offset 56,842,816).

MUS stream: EA SCHl/SCCl/SCDl/SCEl blocks. First header PT tags: 0x80=2 (version), 0x85=0x481b20 samples, 0x82=2 (stereo), 0x84=0x7d00 (32000 Hz), 0xa0=0x17 (codec 23). The first SCDl payload is 1,292 bytes for 1,199 samples (about 276 kbit/s for stereo); later packets carry 1,152 or 2,304 samples.

Codec 23 is not the speech MicroTalk (0x16). Decoding the packets with src/mtalk.c gives noise (lag-1 correlation -0.26, 25,038 clipped samples). The 1,152-sample packets and the MPEG-1 long-block scale-factor band table (0,4,8,12,16,20,24,30,36,44,...) stored as int16 at exe file offset 3,993,852 show the executable carries an MPEG layer-3 style decoder: the music is EA's layer-3 variant (MPEG granules in EA packets).

Needed: an MPEG-1/2 layer-3 decoder plus the EA packet repack. Ffmpeg 7 on the Pi reports "revision2=23 not implemented", so it can't serve as a reference decoder.

## Decoder (2026-12-17)

Packet layout, verified on stream 0 (151 packets; every packet's decoded length equals its SCDl count except the first):
- SCDl payload: u32 LE output frame count, 8 bytes of per-packet words, then EA granules from byte 12.
- Granule (EL31): 8-bit flag (0), MPEG version (2 bits, 3 = MPEG-1), rate index (2), channel mode (2), mode extension (2), granule index (1), scfsi (4 per channel, granule 1 only), 59-bit MPEG-1 side info per channel, then the channels' main data (sum of part2_3_length). Each granule ends on a byte boundary. Two granules (index 0, 1) make one 1,152-sample MPEG frame; no bit reservoir is used.
- A byte 0xee at a granule start (exe 0x72ae34) begins an uncompressed block: BE16 count, BE16 offset, then count x channels BE16 samples. The stream's first packet holds granule pair, block (47 frames), granule pair, and outputs 1,199 = 47 + 1,152 frames. The port emits the block then the last decoded frame; the executable's exact placement (0x72ae3d-0x72aedd) is not yet fully traced.
- src/music.c rebuilds a standard MPEG-1 layer-3 frame per granule pair (main_data_begin 0, smallest bitrate that fits) and decodes it with third_party/minimp3 (CC0). The 43 SCHl streams are indexed by walking blocks past the zero padding.

Open: the stream-to-song mapping and the interactive sections in MusicSFx.mpf. Stream 0 is quiet and low-passed (no energy above 4 kHz, L/R correlation 0.17), but streams 1, 5 and 30 decode at full level (RMS 9,000-11,000) with stereo correlation 0.7-0.87 and content above 8 kHz, so the decoder is sound and stream 0 is probably a quiet intro or one layer.

## Song mapping (MPF)

- MusicSFx.mpf ("xDFP", version 4): 162 u16 node offsets (x4 bytes) from 0x20; nodes are 16 or 20 bytes. The file ends with the section table: 43 x (u32 offset / 128, u32 length / 32 samples); every offset matches an SCHl found by walking the .mus.
- Nodes come in six kinds of 27 (bytes 2..7 = 20|40 00 00 10 10|00 01|04). The first 27 nodes of kind `20 00 00 10 10 04` carry, in their first u16, the 1-based section of each song in the exe song-table order (0x7ecd80). Check: song 1 "I Need Speed" -> section 4 -> 3:27; song 2 "I Do" 3:57; song 5 "Lean Back" 4:13; song 23 "Black Betty" 3:25; song 14 "Give it All" 2:48. Song 0 (Riders on the Storm remix) maps to a 6:13 section.
- The `40 ...` node group repeats some sections (1, 14, 15, 42) and is not decoded yet (possibly front-end or in-game variants). Unused sections: 0, 11-16, 23-28, 40, 41 (0-based).

## EA Trax selection

- `0x479220–0x47929f` scans the 27 saved entries at `0x83acb8` (8 bytes each). Modes 1, 2 and 3 set the track-number bit in the first mask, second mask, or both, respectively; mode 0 sets neither. `0x46baa0` copies these into separate configured and remaining masks and resets both sequential cursors.
- `0x46b6f0` chooses one of the masks according to game state. In sequential mode, `0x46b760–0x46b7b5` and `0x46b920–0x46b975` scan the saved entry order, select the next remaining track bit, and clear it. When a remaining mask is empty, it is reloaded from its configured mask and its cursor reset (`0x46b730–0x46b746`, `0x46b8f0–0x46b914`). An empty configured mask returns no selection.
- In random mode, `0x46b7c1–0x46b8d2` and `0x46b981–0x46ba92` count the remaining bits, choose a random ordinal and clear that bit. Thus a cycle consumes each selected track once, not independent random picks with replacement.
- `0x47b0b1–0x47b0d7` and `0x47b196–0x47b1c9` request another selection after channel-state checks.

Playback builds separate FE and IG cycles from the active profile and resets them when Trax settings change. The list is the game state's (`0x46b70d`: `[[0x82b884]+0x90] == 1` or `[0x89e7b0] == 8` selects the front-end mask).

## When the song changes

- The update `0x47b080` asks for a new song only when the stream has ended (`[0x82b974]+0x1a0` clear; `0x47b0b1`, `0x47b196`). In the world it also needs the world object `[0x8900d8]` and no `PC_Loading.fng` (`0x4a9330`).
- Explicit play `0x480c30` (state 1 of `0x47ac50`, stops the stream so the update picks another): the title (`0x4a9240`, argument -2: front-end mask = track 0), entry to the front end (`0x5800ce`, mode 3), EA Trax options (`0x56b279`).
- World load: the world object's constructor `0x60a680` calls `0x481440` (stop, `0x60a888`); the first in-game song follows the loading screen.
- In the world, `0x481210` only pauses and resumes (`0x739030`) or stops; it never selects. Which of its argument values the movie player and each screen pass is not traced.

The port therefore has one input, the game mode (`src/music_mode.h`, `music_player_mode`): a change to front end or world starts one song, screens never do, a race arm in the world starts one (owner observation: race start and restart), movies and loading on the way are silent. Not proven from the executable: shops keeping the song, the shop movie resuming it, and no fade being needed when a movie starts.

## Stream 0: post-race ambience

Stream 0 (distant engines, not a song) plays looped behind the post-race results screen, then the playlist resumes with the next song (src/music_player.c music_player_ambient, called while pr_is_open). Source: owner observation of retail, 2026-12-17. The exe trigger path (controller 0x47b2a0, event table 0x7ecc10, MPF `40` nodes 110/116/119/134/149/152) is still untraced; see codex/ambience notes.
