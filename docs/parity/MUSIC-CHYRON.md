# Music chyron (now-playing caption)

Executable facts (speed2.nocd12.exe):
- Packages: `Chyron_IG.fng` (0x790b28, in game) and `Chyron_FE.fng` (0x790014, front end). 0x4ac950 picks FE when game mode [0x8654a4]==3, else IG. The constructor 0x4ac740 (vtable 0x790b38) preloads Chyron_IG when [0x83aa14] is set and the mode is not 3.
- Song table: 0x7ecd80, 16 bytes per track: title, artist, album pointers + one more word. Entry 0 is "Riders on the Storm (Fredwreck Remix)" / Snoop Dogg feat. The Doors. Index = track number (0x47b021-0x47b02d: track << 4). The strings live only in the executable, so the port must read them from the user's speed2.exe at runtime, as race_rules.c does.
- Triggers: 0x4ac9f0 (called on track start at 0x47b02d, 0x47b115, 0x47b20f) hides any current chyron (0x5379a0) and shows the new one. 0x4aca40 (from 0x56637d) hides it.
- Text: 0x4ac880 sets three text objects: hash 0xf5387816 = title, 0x11db9e17 = artist, 0x48097852 = album.
- Animation by the longest of the three strings (0x4ac7d0): <= 17 chars "SHORT"/"SHORT_GO", <= 35 "MID"/"MID_GO", else "LONG"/"LONG_GO" (0x790b48-0x790b70). Show plays the first one through message 0x47ff4e7c.
- Timing (update 0x4db9c0, ticks at [0x8651ac], 1 tick = 0.00025 s at 0x784268): after 7.2 s (0x78e09c) on screen it plays the *_GO (exit) animation (0x4cb1d0). If a show delay [0x8364dc] (seconds; set to 4 at 0x4a9230) is pending, the show waits that long after the request.

Data: the music is present. It is inside SDATA/sdat.viv (BIG4 archive, 10 entries): pfdata/MusicSFx.mus (125,873,408 bytes, the streams) and pfdata/MusicSFx.mpf (6,840 bytes, the map), next to the speech banks the port already reads. The music player reads the map and streams at runtime.

## Port implementation

`src/music_chyron.c` reads the three strings for each track from the user's `speed2.exe` and builds scenes from both original FNG packages. Some installations store the table at 0x7ecd80 in protected form on disk, so the port uses the version 1.2 table's string addresses as a fallback after checking a string-layout signature; it still reads the text from the installed executable. Unrecognized or missing data disables the overlay.

A music-player serial change replaces the current caption. The initial pending delay is four seconds (0x4a9230); 0x4db9c0 clears the delay after use, so subsequent tracks appear immediately unless another delay is requested. The longest string selects the entry and exit scripts at 0x4ac7d0, and the exit starts after 7.2 seconds (0x4db9c0). The table really has the same artist and album for track 13 (both point to 0x789968, "Killing Joke"); track 0 has a distinct album at 0x789bdc. The frontend scene is used for open frontend menus and the in-game scene during driving; changing context carries the caption to the corresponding package. The host test loads both packages, checks the three text objects and length boundaries, and exercises serial and timing transitions without a window.
