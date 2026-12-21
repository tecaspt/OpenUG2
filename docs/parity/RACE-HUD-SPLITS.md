# Race HUD split list investigation

Status: name/gap alternation and authored player-colour scripts are connected. Gap values still use shared-gate timestamps because the retail timing-profile constructor is not yet reproduced. See the follow-up trace below.

## Package

The circuit HUD package is `HUD_SingleRace.fng` in `GLOBAL/InGameRace.bun`, raw package chunk at file offset `0x51a00`. Its group `0x5ed609a1` contains four numbered text objects `0x4183e0a1`–`0x4183e0a4`, four right-aligned text objects `0x2af89fd7`–`0x2af89fda`, and eight black backing images. The text is authored RGBA `(192,192,192,255)`, with rows 20 units apart. The follow-up executable trace below identifies this group as the leaderboard.

The settings handler at executable `0x4b7b00–0x4b7b95` reads the per-player byte at `0x83aa78` and selects labels Leader, Lap Record, Best Lap, Last Lap or Off. It does not establish how the race list is updated. The profile layout records default value 0 (Leader).

## Camera

The existing retail camera specification records option 3 as Far chase and the reset default for both players. OpenUG2 also defaults to Far (`src/camera.h`, `src/camera.c`). The gate input `tools/gate_inputs/ax_intro.txt` holds throttle from frame 120 through 5280 and captures frames 3000 and 3600. This does not establish whether the captured broadside orientation results from vehicle motion, a camera override, or another cause. The retail first-race camera transition and its executable addresses remain untraced.

## Career preset

`GLOBAL/GLOBALB.BUN` row 0 starts at file offset `0x76e988`; its name at `0x76e9b0` is `DDAY_PLAYER_CAR` and its car is `350Z`. Four underbody neon keys at row offsets `+0x2b4` through `+0x2c0` (file offsets `0x76ec3c`–`0x76ec48`) each contain `0xa5ac963e`, the `NEON_NONE` key. Thus the preset does not install underbody neon. This does not identify the source of the visible green wash or exclude other lighting effects.

## Follow-up executable trace

The four-row group is the leaderboard. The constructor at `0x4f6130` sets four rows at `0x4f61af`, formats `LBData_%d` (`0x7987c4`), `LBTextBacking_%d` (`0x7987b0`), `LeaderText_%d` (`0x7987a0`) and `LBBacking_%d` (`0x798790`) at `0x4f61e0–0x4f635b`. The resulting keys are `0x2af89fd7`–`da`, `0xfa3d7b71`–`74`, `0x4183e0a1`–`a4`, and `0x4fddd64c`–`4f`, respectively. The controller is allocated at `0x4f8d54` and updated at `0x4ec625 → 0x4da190`. The separate SplitTimeText object has key `0xf59d909f`, resolved at `0x4f6073–0x4f6089`; it is not the four-row list.

`0x4c6f30–0x4c7083` obtains entries in race order, calls `0x5f82d0` to calculate each gap against the player, and `0x4aaed0` selects rows around the player's position. `0x4da234–0x4da2ff` alternates the gap and names views; `0x4aa9f0–0x4aac23` updates the four gap rows and `0x4aa890–0x4aa9e3` the names. The player row uses the `SetPlayerColor` script and the other rows `Init` (`0x4aaa50–0x4aaac6`). The gap formatter at `0x4aabb1–0x4aabd1` invokes `0x577240` with flag 10. `0x5f8435–0x5f8482` compares interpolated track-time values through `0x5edd90`, rather than merely waiting for one of the visual track gates.

OpenUG2 now draws the four authored row pairs and backs, orders the live racers by their existing race-progress values, and displays the player's label and gaps from the most recent shared gate crossing. A dash means no common crossing has been observed. This is a deliberate partial approximation: OpenUG2 does not yet construct the retail track-time interpolation table, and its course gates are derived from the route outline. Consequently gap values and their updates are not retail parity.

The `career-intro` gate in `tools/gates/m1.json` passes no camera override. Its script holds only throttle from frame 120 through frame 5280, taking these shots at frames 3000 and 3600. The HUD is present in those shots, while `src/main.c` suppresses it whenever `flyover_active` is set; the airport flyover is additionally armed only after the prologue in free roam. The gameplay chase camera is therefore the supported path for these captures, not the implemented airport intro pan. The available gate spec log does not record camera pose or car heading, so it cannot establish whether a spin, camera lag, or another effect produced the broadside view.

## Timing-profile and animation follow-up

The leaderboard controller's timer compares against `10.0` at `0x4da2c1` and `2.0` at `0x4da269`, with constants at `0x784560` and `0x7844c0`. The first state displays gaps; the second displays names. `0x4aa8ed–0x4aa905` and `0x4aaa50–0x4aaa68` start `SetPlayerColor` on the player's data text and its `LBBacking` image. The other racers receive `Init` (`0x4aa943–0x4aa95a`, `0x4aaaa9–0x4aaac1`). `0x51cfa1–0x51cfc6` shows that the call with the final argument set resets the selected script to time zero. OpenUG2 binds those scripts from the package for each row and switches the two views on the 10/2-second cycle. Racer names come from the selected race AI source where available; unavailable names are shown as `--`.

The track-time profile is constructed at `0x60528f–0x6052bb` by `0x5f6e70`, in a `0x804`-byte allocation: one float lap time and 256 pairs of floats. The constructor walks route records, uses direction-specific route endpoints at `0x5f6fa4–0x5f7055`, normalizes their race distance at `0x5f7068–0x5f70cc`, and derives bin rates using route geometry, surface-dependent `0x5d5cd0` and a direction-specific record byte at `+0x2c` (`0x5f7124–0x5f724b`). Missing rates fall back to `0x7864d8 / [0x88f2b0]` and the cumulative time is integrated in 1/256 increments (`0x5f7327–0x5f73b4`). `0x5edd90–0x5ede00` interpolates the selected bin and adds complete lap times. The live gap code uses this profile at `0x5f8435–0x5f8482`.

This profile is not a stored array that the current host can read: it is constructed from route and surface state. The existing course loader in `src/ai.c` discards the direction-specific source record and retains XY, links, width and optionally distance and height; `N2Path` carries only XY. The exact route traversal, speed and surface interpretation needed to reproduce `0x5f6e70` has not been recovered. The shared-gate gap therefore remains in place. Treat this as an implementation blocker, not proof that the retail algorithm is intrinsically unrecoverable.

The pure `hud_race_track_time` helper evaluates a supplied profile using the traced 256-bin interpolation and is covered with synthetic multi-lap, fractional-bin and invalid-rate cases. It is not connected to the live leaderboard because no verified profile producer exists yet.
