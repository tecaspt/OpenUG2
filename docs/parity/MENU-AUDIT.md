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
| 3 | EA TRAX | `EA_Trax_Jukebox.fng`: play order, 27 songs, per-song Off / Menu / Racing / both | No screen; the playlist data already drives the music | done with keyboard, pad and touch code; moves are tested up to the saved file, but not yet tried by hand in the game |
| 4 | Gameplay options | Jump Camera, Rearview Mirror, Speedometer Units, Career Difficulty, Explore Map, Race Map, Save (`0x4b736c`..`0x4b7585`) | Five rows in another order | done |
| 5 | Player options | Transmission, Stability Control, Camera, Gauges, Race Position, Lap Info, Split Time, Score, Leaderboard, ... (`0x4b7d2d`..`0x4b8120`) | Another order, no Split Time | done, without Wheel Options (needs a wheel) |
| 6 | Audio options | Master, Menu Music, Game Music, Speech & Movie, Sound Effects, Tire, Engine, Audio Mode (`0x4b6ebf`..`0x4b714c`) | Another order | done |
| 7 | Create profile | Dialog "Create Profile" with "Enter Name:" and a text field | Keyboard: MC_Main dialog; touch/controller: keyboard page, preserving text on switch | implemented; [trace and assumptions](CREATE-PROFILE.md); seen in game, mouse Back and touch switch checked; real keyboard on iPad not tried |
| 8 | Profile Manager | Title and main menu caption "Profile Manager" | "Profile Management", and a title that named a profile while the footer said "No Profile" | done |
| 9 | Customize | "Customize Car Select" first, then "Car Shop" | Straight to a page titled "Customize" | done |
| 10 | Leaving changed options | Saves the profile and says "Save complete." | Saves silently | done, "Save complete." / "Unable to save" with Continue included (automatic saves: only failures): the hub compares on leaving; Off keeps for the session, Prompt asks over the main menu, Autosave saves (`make fe-save-question-test`, six cases against the file; Prompt with Yes also seen in the game). |

Already matching: main menu, mode select, track select (layout, map, three data
fields, footer), car select, display options and display customisation, the
footer pills and the "create a new profile?" question.

Also fixed: Track Select shows the distance in miles or kilometres by the
speedometer units (`0x4ce336`); fresh profiles start with the original's
playlist (songs 1-6 Menu, the rest Racing) and Medium career difficulty.

## Open traces

Row 3: event `0xc519bfc0` toggles the grab state at `0x56b2da–0x56b2ef`;
the first branch enters it at `0x531630–0x5316a6`, and the second exits it
at `0x5316b0–0x5316de`. In that state, Up/Down dispatches through
`0x56b282–0x56b298` to `0x550f10`, which moves the selected list node via
`0x5432a0–0x543403`. Dropping copies track IDs and modes in list order to
the playlist at `0x5316e5–0x5317a4` and following. Sequential playback
looks up playlist entries in order at `0x46b760–0x46b7b5`; the profile
layout is documented in settings SPEC 5.6. The entry and exit paths start
scripts on a selected row object (`0x531640–0x531696`,
`0x5316bb–0x5316d6`, constructed at `0x553e80–0x553efd`). The physical
keyboard and pad bindings, resulting appearance, and touch interaction have not been
verified by the current tests.

Row 10: settings SPEC 3.6 and 5.8 document the snapshot comparison and
the three save settings. Hub Back calls `0x4b6010` at `0x4b61e8–0x4b61fe`;
that function tests the profile and change state at `0x4b6011–0x4b602f`,
invokes the save flow with flags `0x2042` at `0x4b6031–0x4b6049`, or
returns directly at `0x4b605c–0x4b606a`. The gameplay-page transition has separate
confirmation branches using keys `0x22bc94af` and `0xf3568b86`
(`0x49c8ae–0x49c934`, `0x4a7f70–0x4a8007`); these do not by themselves
establish the options-hub save question. Its dialog, answer handling,
completion and failure paths still need tracing. The existing immediate
profile writes also need to be replaced, with write failures surfaced.
