# Instant Replay — PC 1.2

Static examination of `speed2.nocd12.exe`, SHA-256 `f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`; addresses are virtual, base `0x400000`. No game session was started.

## Reachability and menu conditions

Replay has a conditional PC entry path. There is no constant-false PC check in the traced route; successful playback in a running session remains unverified.
The manager at `[0x8650b8]` starts with availability byte `+0x50ec = 1` (`0x57a99e`). Race setup calls `0x57aad0` at `0x60b517`; the recording update calls `0x5806b0` at `0x5810a9`, and successful checkpoint creation increments `+0xb8` at `0x58086e`.
Pause construction offers Replay in career and other single-player modes, including quick race and Drag: `0x4c2a80–0x4c2ad6` for free roam, `0x4c2dce–0x4c2e1b` during races. Modes 4, 8 and `0x200` omit it; race sessions with `[0x8500d0] >= 3` offer only Quit (`0x4c2be6–0x4c2bf7`).
Its enabled predicate is manager `+0x50ec != 0`, `+0xb8 > 0`, and `[0x88f1a8] == 0` (`0x4c265f–0x4c269b`). The last value counts temporary streaming allocations (`0x5e89bd`, `0x5e962a`). Activation repeats those checks and opens `ui_ReplayControl.fng` (`0x4c26b0–0x4c26ee`); registration `0x7f820c` constructs it through `0x4d7ad0`.
Recording initialization rejects race kind 0 (free roam), kind 7 (the special race), two local players, or the connected-session predicate `0x5f00f0` (`0x57aad3–0x57ab1a`). Thus fresh career/free-run exploration shows a disabled entry, rather than recording city driving. Drag has no additional exclusion in these guards.
Allocation also requires `0x43e910(0) - 0x400 >= 0xf8f40`; failure zeros the recording capacities (`0x57ab72–0x57ac2b`). A failed checkpoint cannot enable the menu. [inferred] Ordinary single-player races can enable it once allocation and capture succeed; menu presence alone does not establish that they did.
After the finish, the action is **absent** unless mode is not 4, availability is set and manager `+0xbc > 0` (`0x4befd0–0x4beff0`); this uses the older-checkpoint count, not pause's `+0xb8`. Its action opens the same package at `0x4bed90`. Finishing stops further recording through `0x60ab58 → 0x571830`, retaining the accumulated replay.

## What recording contains

This is a checkpoint-and-input replay, not an array of car poses at a fixed sampling frequency. `0x57c080` captures a named checkpoint through `0x57bfe0`; the inverse is `0x57c1d0`. Non-manager checkpoints transfer session state and the race coordinator (`0x57c01a–0x57c062`).
The coordinator transfers streaming state, the vehicle manager, race state and every player (`0x60a610–0x60a669`). The vehicle manager walks its entire `+0x1c` pointer array through count `+0x10`, calling `0x5fb5f0` for each (`0x5ff9aa–0x5ff9da`). Its array builder groups vehicle classes 1, 2 and 3 (`0x5f0d20`): [inferred] player cars, opponents and traffic, rather than only the player's car.
Each `Car%d` section saves controller/physics selection, vehicle flags, nested controller state and embedded `CarState` (`0x5fb5f0–0x5fb917`). The latter transfers position, velocity vectors and orientation, four-wheel state, gear, engine and other dynamics (`0x59f520–0x59f7ee`); examples are vehicle position `+0x60`, gear `+0x434`, speed `+0x430`, RPM `+0x440`, and orientation at `+0x90`.
Vehicle-specific continuation includes nitrous-related fields `+0x4d0/+0x4d4`, route state at `+0x8d8`, collision/witness state and timers (`0x5fb973–0x5fbbbf`). Avoidable world objects also have a snapshot section (`0x5ff9a5 → 0x63b690`). These are variable, nested state records; not every field's meaning is established.
Between checkpoints, channel 0 records an 8-bit event count followed by 19-bit event/device values (`0x580c4a–0x580cd9`); channel 1 records the 8-bit timestep (`0x5ea37f–0x5ea391`), channel 2 a consistency byte (`0x5fa7bd–0x5fa7f4`), and channel 4 a streaming selection (`0x5e6c37–0x5e6c5e`).
The timestep is in units of 1/1800 second (`0x576ce0`, constant `0x7a0618`); recording follows simulation updates, not a separate fixed-rate pose sampler. The simulation clock uses 1/4000-second integers (`0x57a0e0–0x57a192`).
Initialization reserves a `0x40000`-byte input stream and eight checkpoint blocks, each with `0x17000` bytes of payload (`0x57ab8a–0x57ac05`, `0x579080`). Input coding compresses repeated channel values (`0x575140`). Therefore its capacity has no fixed duration in seconds.
Two `INSTANT_REPLAY` checkpoints are maintained. The scheduler advances by 300 units of the 60-Hz simulation clock, i.e. five seconds (`0x5806b0–0x5806c6`, `0x57a102–0x57a12b`). With highlights disabled by the initialized zero capacity, it recycles the oldest recent checkpoint (`0x580815–0x58086e`). [inferred] Their older member normally starts about 5–10 seconds before the present, once both exist.
Five `LAP_SNAPSHOT` slots additionally start at 15-second spacing; when full, alternate checkpoints are discarded and spacing doubles (`0x57a8f7`, `0x57ab5c`, `0x57d060–0x57d186`). The name does not mean they are captured only at lap boundaries. Highlight capacity starts at zero (`0x57ab66`).
The input stream does not wrap: approaching its bit limit stops capture and sets manager `+0x80` (`0x579130–0x57917a`). Oversized checkpoints are rejected and returned to the free list (`0x57c147–0x57c171`). Race teardown frees ordinary blocks and the stream (`0x60aa2a–0x60aa4a`, `0x57a9c0`); a newly constructed race manager resets the counts (`0x57a860`).
The player's menu route uses this memory stream, without opening `REPLAY0.BIN` or a Joylog file. The file exporter uses `DEMO_MODE_SNAPSHOT`/`REPLAY_MANAGER_STATE` (`0x57d3f0`, `0x57d1f0`); Joylog setup has separate enable flags and opens `ReplayJoylog.jlg`/`CaptureJoylog.jlg` (`0x57d6e0`). `JOYLOG_*` names describe that diagnostic logging path. `REPLAY_RACE_SNAPSHOT` is the loaded-file restore section (`0x580953`, `0x579190`), not the rolling player checkpoint name; both paths share serialization machinery.

## Playback and return to driving

The screen builds chronological checkpoint choices, keeping one instant checkpoint and filtering older additional lap checkpoints at 20 seconds (`0x4c0bf5–0x4c0ce2`). Normal pause entry chooses the last choice; the post-race predicate `0x430560` instead selects the first (`0x4c0ee7–0x4c0f46`).
Before rewinding from a live pause it captures `THE_PRESENT` (`0x4c10b4–0x4c10dd`). A selected checkpoint first requests its streaming sections; after readiness and a minimum 0.5-second transition, `0x4c1153–0x4c11a6` restores it and requests race-coordinator state 5, `RCSTATE_INSTANT_REPLAY` (name table `0x802184`).
Playback reads recorded events/timing and advances the ordinary simulation (`0x580bb0–0x580c3a`, `0x5ea360`, `0x581382–0x581416`). [inferred] Motion between checkpoints is reconstructed by simulation; no replay-specific interpolation between saved car poses was found. The exact render interpolation path remains unverified.
Play/Pause toggles manager `+0x14` (`0x4a4e80`); Slow toggles `+0x18` only while playing (`0x4a4fb0`). Slow advances on every fourth outer-loop iteration (`0x5810d1–0x5810ef`), giving approximately quarter speed [inferred], rather than rescaling each saved timestep. No fast-play speed or single-frame stepping action occurs in the traced screen controller.
Skip Back finds an earlier checkpoint at least one second behind the current/pending time (`0x4a4d61–0x4a4db9`); Skip Forward selects the next later checkpoint (`0x4a4e15–0x4a4e6a`). They restore checkpoints, rather than stepping individual samples or simulating backwards.
At the recorded end, `0x578e56–0x578e88` sets Pause and posts a screen notification. The controller reveals the controls (`0x4d7cd1`); Play does nothing when no recorded ticks remain (`0x4a4e88–0x4a4e94`). There is no automatic loop in this path.
Exit requests restoration of `THE_PRESENT` when available (`0x4c1220`), then restores the previous coordinator/menu route, retires that checkpoint and restores player cameras (`0x4a50e0–0x4a51f6`, `0x5ffdd0`). [inferred] Driving continues from the entry state, not from a rewound result. Post-race exit uses its separate saved-state route.
Audio has an explicit replay-pause condition at `0x471bfd–0x471c1b`, and replay selects audio state 5 at `0x46d9cc–0x46d9da`. No captured waveform is replayed. Restoring vehicle-manager state resets transient scene state (`0x5ff962–0x5ff984`) and restores world objects; exact smoke, skid, impact and slow-motion audio behaviour is still unknown.

## Control package and input

Installed copies of `UI_ReplayControl.fng` are in `GLOBAL/GlobalB.lzc` at `0x799080` and `GLOBAL/InGameCommon.lzc` at `0x120580`; their decoded nodes agree: 71 nodes, comprising 41 images, 15 texts and 15 groups, with 16 resources. Upper/lowercase executable spellings select the same package.
The seven positions, left to right, are `SKIP_BACK`, `REPLAY_PLAY`/`REPLAY_PAUSE` (overlapping), `REPLAY_SLOW`, `SKIP_FORWARD`, `REPLAY_MOVE_CAMERA`, `REPLAY_EXIT`, `REPLAY_HIDE`. Constructor bindings are `0x4c0f4b–0x4c0fd3`; mouse dispatch is `0x4d7b30`.
Needed text names are `CurrentLapTime`, `LapNumber`, `NumberLaps`, the Lap caption and Hide caption; `Event Handler` is off-screen. The separate START and Select captions are hidden at construction (`0x4c0b59–0x4c0b7b`). Seven authored glyph texts, in visual order, name FENG LTRIGGER, SELECT, BUTTON1, RTRIGGER, CANCEL, START and BUTTON0.
Actual controller handlers differ from some authored hints: LTRIGGER = back, activation = Play/Pause, START = Slow, RTRIGGER = forward, BUTTON1 = camera, CANCEL = Exit, BUTTON0 = Hide (`0x4d7c57–0x4d8019`). The package also routes those messages to icon animations, retaining the conflicting Slow/Camera/Exit associations.
The fixed PC keyboard map gives those actions **[**, **Enter/keypad Enter**, **comma**, **]**, **C**, **Escape**, **P**, respectively: keyboard table `0x7fd7e0` (installed at `0x5b88b5`), event mappings `0x7fdd90–0x7fdeb0`, and frontend event bridge `0x7f92a8–0x7f93dc`. These are physical-key defaults, not character-layout guarantees. Hidden controls can be revealed by input/pointer activity (`0x4d7bd6–0x4d7c57`).
`REPLAY_TIME_%d` marks checkpoints and `REPLAY_CURRENT` marks the cursor (`0x4c0e0a–0x4c0edd`); `ScrollBar_Backing`/`ScrollBar_fill` provide the timeline. Time is relative to manager start `+0x84`, formatted through `0x577240` with mode 4 (`0x4d7f54–0x4d7fa5`), matching the authored `01:24.50` minutes/seconds/hundredths example. The selected checkpoint's time is displayed while a seek is pending.

## Cameras

The camera action cycles player 0's six-position selector modulo six (`0x4a50c6 → 0x5fafd0`). Selector zero allows automatic selection; the other positions request view tags 2, 4, 1, 0, 5 from `0x802130`: Bumper, Hood, Close, Far, Drift/Super Far. It skips a redundant first forced view when it already matches the current camera (`0x5faff3–0x5fb01e`).
The screen preserves player camera state on entry (`0x4c1010`) and restores it on exit (`0x4a51c0`). This “Move Camera” action changes the viewing mode, not the car's recorded trajectory. No player-target switch or free-flight movement was found in its handler. The separate `JOY_EVENT_REPLAY_CAMERA_*` names have no entries in the ordinary event-binding table at `0x7fdd10`.

## Still unknown

- Actual successful PC menu entry/playback, low-memory behaviour in a real race, and the complete effect/audio result; static reachability is not a runtime observation.
- Every nested checkpoint field, exact traffic population at capture, complete automatic-camera shot selection, render interpolation and audio pitch during Slow.
- Whether other input contexts expose additional replay controls; the traced package/controller supplies checkpoint skipping, not frame stepping. Controller-device physical bindings and the mismatched authored hints need a live check.

## What OpenUG2 does

- Records poses, not checkpoints and input: `src/replay_host.c` stores every car of a running race at 60 Hz in a ring of five minutes
  (`src/replay.c`, 56 pose bytes a car). Our simulation is not reproducible from a saved input stream, and poses cannot drift. [deviation]
- Offered in the pause menu of a running single-player race once two ticks exist; not in free roam and not with two players, as the
  original. Entry starts at the last marker. Markers lie every five seconds and at each lap; the timeline has ten marks, so a long
  recording shows every n-th.
- Playback supplies the poses that are drawn: player with body lean and wheel travel, opponents, traffic, brake lights, headlights.
  The paused race is never touched, so Exit returns to the pause menu with the race as it was. The loaded area follows the shown car, and
  driving resumes only when the area around the real car is loaded again.
- The control bar is `UI_ReplayControl.fng`, shown and hidden with the messages its own SHOW and HIDE scripts broadcast.
- After the finish the action menu offers Replay between Race Stats and Quit (`0x4befd0`), starting at the first marker; Exit returns there.
- Records effect inputs, never particles: per-wheel contact/grip/surface, longitudinal and lateral slip, wheel attachment and mark
  centre, wheel velocity/lateral axis/load/utilisation/width; the mark gate and origin; car velocity/throttle, nitrous state and installed
  purge part, flame bursts and pop strength, tyre/scrape levels and discrete impact strength. Engine RPM/load remain recorded as before.
  Wheel offsets are millimetres, speeds centimetres/second, load 1/100 kN, axes 1/127, utilisation/width/pop strength 1/255; signed values saturate.
- Effect inputs cost **160 bytes per affected car per tick**. Only the player has these effects in an ordinary single-player race;
  opponents and traffic have engines, but no live wheel/exhaust effects to add. The ring stores no effect payload for those slots or
  the player's duplicate body slot. At 60 Hz for five minutes and all 26 slots, allocation is **29,376,000 bytes (28.02 MiB)**,
  including 16 bytes of frame header per tick: **2,880,000 bytes (2.75 MiB) extra**. Capacity remains 18,000 ticks and wraps in place.
- Playback feeds the recorded inputs to the live `tyre_fx_update`, `tm_vehicle_update`, legacy ribbon helper and `car_exhaust_frame`;
  separate smoke, marks and exhaust pools leave the paused race's effects intact. Every consumed tick runs once, including catch-up
  frames; Slow consumes one recorded tick per four clock ticks. Seek/back/forward (and an explicit rewind after the end) clear those
  pools before starting at the new tick; there is no smoke or mark pre-roll. Pause freezes particles/marks and silences tyres.
- The engines of the recorded cars sound while it plays; paused is silent (`0x471bfd`). Recorded tyre/scrape levels and impact/flame
  events drive the same sound code as live driving. Replay has a private effects voice pool sharing the loaded banks; seeks and pauses
  clear its tails. Exit restores the live voices, engine and auxiliary sound state. Slow does not rescale recorded engine RPM:
  the original's Slow pitch remains unknown.
- Headless regression targets: `replay-test` includes core field/wrap tests, host seek/pause/slow/catch-up and effect isolation tests,
  and offline sound callback tests for tyre/pop playback, pause/seek silence, impact capture and restoration of live voices.
- Gamepad: A play/pause, B exit, START slow, triggers seek, X hide, Y camera.

### Open
- Seen in the game (Quick Race circuit through the menus): a slide's smoke and tyre marks play again, the end freezes them, and Exit
  returns to the paused race with its own smoke. Not judged yet: exhaust flame and purge in a replay, and the sound balance by ear.
  Seeking starts fresh effects at the selected tick rather than reconstructing smoke or marks from before it. Inputs are quantised,
  and mark ground probes use the streamed static world. No original Slow engine-pitch behaviour is asserted.
- The picture's own memory (glow history, motion blur) follows the replay while it plays, holds when it stands, and starts settled after
  a jump, on opening and on Exit; before, the paused race's glow lay over the whole replay. The layout leaves one frame corner at x 333,
  past the original's 640 units (half is 320); it is not drawn, since wide windows showed it.
- The original's automatic camera choice; the camera button cycles the driver's views instead.
