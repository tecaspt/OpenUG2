# First career race post-race re-audit


Retail's finish-message path uses the `HUD_SingleRace.fng` object
`0xa7806ddb` (sample text `Race Over Message Goes Here` in
`GLOBAL/InGameRace.bun`). At `0x4c8056` the executable resolves language
key `0xc2878ebc` (Your time), and at `0x4c80a7`–`0x4c80b6` formats it
with the finish message and time into that object. The winning caption key is
`0xe815bc6d` (language table; referenced by the table at `0x7f66b8`).
The retail capture at 11:10 shows this over the driving scene.

The post-race package dispatch at `0x4fbe58`–`0x4fbe77` selects either
`UI_PostRace.fng` (`0x78f098`) or `UI_PostRaceResults.fng` (`0x78f158`),
according to the byte at `0x7f45a1`. This branch alone does not establish
the complete transition order or the byte's meaning. The 11:12 and 11:16
captures show results followed by the action carousel in the observed race.
`0x4e9ade` clears that byte and opens `UI_PostRaceStats.fng` (string at
`0x78f0e8`), while `0x4bed26` sets it before opening the same package.
The owner-provided sequence shows results → reward → menu, followed by a
save confirmation and loading; it supersedes the earlier inferred order.

`UI_PostRaceReward.fng` is at `GLOBAL/InGameRace.bun` chunk `0x47100`,
and its executable name pointer is `0x78f100` (registered at `0x7f89b4`).
It has profile text `0xeb406fec`, reputation value `0x18d97a23`, bank value
`0x18d97a24`, and captions `0x44d0fa6a` / `0x44d0fa6b`. The reward footer
uses the PC help-bar buttons. The shared footer's cash object `0xeb3a688a`
is resolved at `0x537e79` and updated from global `0x861e74` at
`0x537f28`–`0x537f38`; `0x521b23`–`0x521b30` subtracts purchase costs
from that global. It is the current bank, not a separately captured pre-award
balance. OpenUG2 supplies its current bank after applying the result.

The confirmation uses `GenericDialog_LARGE.fng` (package name at
`0x790038`), the Save/Load title key `0xb19f8b41` (references `0x4bebe7`,
`0x5446d7`), and the package's Yes/No buttons, with No focused. Retail's
profile-save confirmation at `0x4a3c10` uses key `0x2a9ba6f9`
(`SAVELOAD_CONFIRM_SAVE_THE_PROFILE` in `Labels.bin`), formats the profile
name at `0x4a3c58`–`0x4a3c6e`, and is called from the save/load state machine
at `0x4e8ecb`. OpenUG2 uses that localized prompt; the precise transition from
the post-race menu into this state remains unverified. The career result remains in memory until
the Yes choice writes the profile; No continues without writing it at this
prompt. The existing game-flow loading transition then returns to free roam.

`UI_PostRaceResults.fng` in `GLOBAL/InGameRace.bun` contains six rows. The
first row's name, rank, car and time hashes are `0xa5cc56b5`, `0xda2e9a32`,
`0xfe58e79e` and `0xa3ea9c37`; the following row increments each hash by one.
OpenUG2 populates these slots from the collected field, in finish order.

The menu's authored Back and Select captions are objects `0x1c7fcf8b` and
`0x93b5083a` in `UI_postrace.fng` (chunk `0x4dc80`). The PC footer labels
resolve to Continue `0x9f1b2c7a` and Back `0x1c0787e6` in the executable at
`0x52d337` and `0x52d412`. OpenUG2 places the corresponding
`UI_PC_Help_Bar.fng` button art within the menu panel.

For a non-tournament career race OpenUG2 displays the HUD finish banner, then
the results package, reward, action menu and save confirmation. In the state-7 path, `0x60787e`–`0x6078ac`
counts active player entries; once none remain, `0x6078ae`–`0x6078f4` walks
the remaining racers and dispatches their state updates. Retail's racer state path sets state 7
at `0x6073c4`; `0x607534`–`0x607546` assigns a place and calls `0x5f7ec0`
for an unfinished entrant. When course progress-to-time data is available,
`0x5f7f60`–`0x5f7fc3` uses the difference of two lookups. Its fallback at
`0x5f7edd`–`0x5f7f32` and `0x5f7fc7`–`0x5f7fde` divides elapsed time by
completed race fraction, floored at 0.01. OpenUG2 uses that fallback at the
existing three-second results transition; the exact retail transition timing
and course-time lookup remain unresolved. URL heats use the
same estimate and no longer wait for the field. Failed entrants remain DNF.

Retail's 53 computer-name pointers start at `0x7f6cd0` in the unpacked PC 1.2
executable. `0x4fe9a2`–`0x4fe9c6` chooses non-repeating entries; career field
construction calls it at `0x53eed8` and uses the resulting names at
`0x53ef60`–`0x53ef78`. The names occupy a contiguous string block ending at
`0x79a9e0` in that executable; the installed protected executable has the same
block four bytes later. OpenUG2 reads and validates the block from the user's
installed executable and selects distinct names using an event-derived seed;
the retail random state is not reproduced. If the executable is unavailable
or the block fails validation, generic labels remain. The player name comes
from the active profile. The menu draws over the live world, as in the owner
reference; another recorded event used a spectator crowd.

The action builder at `0x4bee26` gates both Next Race and Explore Mode on
career mode; Next Race additionally requires `0x513fa0`. Restart, Race Stats
and Quit are unconditional; World Map and Replay have additional conditions.
The port does not track map-launched races or recorded replays. The return
spawn uses the stored pre-race pose (`ch_engage` / `ch_return`); whether retail
uses that pose is **UNVERIFIED**. Finish-to-results timing, the course-time
lookup, and the menu-to-save transition also remain **UNVERIFIED**.

One relevant executable path does save a vehicle pose: `0x499b10` calls
`0x541160` with the selected career record. When the vehicle pointer is
present, `0x5411dc`–`0x541200` copies three coordinates and a 16-bit heading
into `0x863490`–`0x8634a0`. The free-roam setup at `0x54069e`–`0x5406eb`
copies those fields into its launch descriptor if `0x863484` is set. This
does not establish which post-race paths set the flag or whether later
placement snaps the pose. The source is the current vehicle position and heading, not a marker or a ground query; the port stores all four supplied pose components at engagement (`src/career_host.c`, `ch_engage`).

For shop exits, the executable's return setup at `0x5404e8`–`0x54052a`
passes the selected shop record's name hash (`+0x38`) to `0x430580`,
which sets an exit flag and stores that hash. The type-3 marker selector
at `0x431930`–`0x43197c` uses the exit hash when its entry argument is
clear, and reads marker X, Y and heading; its caller queries surface height
at `0x431a5b`–`0x431a7d`. This identifies the scene anchor, not by itself
the final player pose or speed after the scene. The port roots its shop exit
animation at the shop marker and resets speed when it finishes
(`src/main.c`, `shop_nis_leaving`). The final retail handoff, crib-specific
path, and post-race position source still require tracing.

