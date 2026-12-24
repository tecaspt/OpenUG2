# Menu audit against the running original

Method: the original PC 1.2 game was walked with the keyboard at 1024x768 and
photographed screen by screen; OpenUG2 was walked with `--input-script` at the
same size. Rows and orders were then read from the executable, because a
picture shows at most eight rows. Status is updated as items land.

## Ranked differences

| # | Screen | Original | OpenUG2 before | Status |
|---|---|---|---|---|
| 1 | Quick Race options | One page, `UI_QRModeOptions.fng`, "Quick Race Game Options", 7 rows for Circuit | Two pages, both titled "Quick Race Mode Options"; the first used `UI_QRTrackOptions.fng`, a name the executable does not contain | done (settings are shared by all modes; the original keeps one set per mode in the profile) |
| 2 | Options hub | Audio, Display, Gameplay, Player, Controls, EA GAMES TRAX, Credits (`0x4b6240`) | The last two were missing | done, with Controls, which the front end also lacked |
| 3 | EA TRAX | `EA_Trax_Jukebox.fng`: play order, 27 songs, per-song Off / Menu / Racing / both | No screen; the playlist data already drives the music | done, without the reorder ("grab") mode |
| 4 | Gameplay options | Jump Camera, Rearview Mirror, Speedometer Units, Career Difficulty, Explore Map, Race Map, Save (`0x4b736c`..`0x4b7585`) | Five rows in another order | done |
| 5 | Player options | Transmission, Stability Control, Camera, Gauges, Race Position, Lap Info, Split Time, Score, Leaderboard, ... (`0x4b7d2d`..`0x4b8120`) | Another order, no Split Time | done, without Wheel Options (needs a wheel) |
| 6 | Audio options | Master, Menu Music, Game Music, Speech & Movie, Sound Effects, Tire, Engine, Audio Mode (`0x4b6ebf`..`0x4b714c`) | Another order | done |
| 7 | Create profile | Dialog "Create Profile" with "Enter Name:" and a text field | On-screen keyboard page | open: touch needs the keyboard page |
| 8 | Profile Manager | Title and main menu caption "Profile Manager" | "Profile Management", and a title that named a profile while the footer said "No Profile" | done |
| 9 | Customize | "Customize Car Select" first, then "Car Shop" | Straight to a page titled "Customize" | done |
| 10 | Leaving changed options | Saves the profile and says "Save complete." | Saves silently | open: the original asks or saves by the Save setting (settings SPEC 5.8); here every change is saved silently |

Already matching: main menu, mode select, track select (layout, map, three data
fields, footer), car select, display options and display customisation, the
footer pills and the "create a new profile?" question.

Also fixed: Track Select shows the distance in miles or kilometres by the
speedometer units (`0x4ce336`); fresh profiles start with the original's
playlist (songs 1-6 Menu, the rest Racing) and Medium career difficulty.
