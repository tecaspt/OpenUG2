# Two players on one screen (M11)

The PC release ships the data of a two-player mode (menu text and icon, `2PHudTop`/`2PHudBot` and their variants, split-screen titles) but no
menu entry, and its executable neither splits the picture nor separates the controls. The console releases have the mode. OpenUG2 builds it on
that data; everything below that is not a data name is a port decision.

## What the player gets
- "2 Player Split-Screen" (`UI_MAIN_SPLIT_SCREEN`) after Quick Race on the main menu, only while a controller is connected. Without one the
  menu is the PC list.
- Mode, track and options pages of the quick race, with the split-screen titles; Circuit, Sprint and Street X. Drag, drift, URL and Free Run
  are disabled: they use other drive code or a series.
- Two car selections, "1" then "2". Back from the second returns to the first.
- Player one keeps keyboard, touch and the first controller. Player two gets the second controller, or the only one. The controller that
  confirms the second car wins when there are more than two.
- Player one is the top half. Each half has its own camera (Change Camera works per controller), the original's two-player HUD layout, its own
  finish time and place. The results wait for both players and name player two.
- A removed controller of player two pauses the race. Player two's presses never reach player one's car.

## How it works
- `src/local_player.h`: player two drives opponent slot 0 with a full drivetrain (`Stage1Drive`) and an own ground source. Drawing, vehicle
  contacts, places, minimap and results therefore need no second path. After the finish the opponent driver takes the car over.
- `src/main.c`, label `draw_view`: the world pass runs once per view; `scene_target`/`scene_target2` keep a glow history each and are presented
  into their half (`RenderTarget.view_y`, `partial`). Each effect consumes its simulation tick budget once across both views. The rear-view mirror and the motion
  blur are off with two views.
- `src/split_view.c`: the layout and per-view budget. Streaming now unions independent player discs; see [SPLIT-SCREEN.md](SPLIT-SCREEN.md).
- The profile's player-one transmission option applies to both cars; each player's controls shift their own car in manual mode.
- Player two's tyre slip uses the same skid rules and effects mixer as player one, with a second loop.
- `src/exhaust_flame_draw.h`: both local cars use `car_exhaust_frame`, with separate purge/flame particles and socket
  caches. Player two uses its own bottle, throttle, horizontal velocity, loaded car markers and interpolated body pose.
  The purge advances before the first view; gear-change exhaust particles age after the last view, so both views see
  the same particle state. Even a hidden player-one body keeps its effect clock running in split screen.
- `src/local_player.h`: player two samples `stage1_flame_tick` around its own drivetrain step, using the same helpers
  as player one. Exhaust bursts retain the existing latest-event-per-frame policy.
- `src/tyre_smoke.h`: the existing puff emission and aging routines serve both cars. Player two emits from its own
  slip and rear-wheel pose once per simulation tick; both views draw the resulting pools. Its fixed-capacity pool and
  random stream are separate, preserving player one's capacity and random sequence. All smoke constants are unchanged.
- Player two's particle emission distance check uses its own car position, so separation from the first camera cannot
  suppress its emitters. Purge still requires a fitted purge part and its existing sockets; exhaust requires the existing
  drivetrain trigger and exhaust sockets. Missing effect data or textures retain the existing no-effect behavior.
- `src/opponent_audio.h`: player two's engine plays at the player's level, with the revs and load of the real drivetrain.
- `src/touch_controls.c`: the touch buttons stay in the top half.

## Test
`--p2-car NAME --p2-src kb|padN|mirror --fake-pads N --p2-dev-finish A,B` (race ticks at which the players finish), with `--input-script`.
`make nos-purge-test split-view-test touch-controls-test fe-screen-test`.
The purge/split-view tests cover independent particle states, poses and velocities, separate smoke capacity and randomness,
paused frames, multi-tick frames, and one tick budget across both views (including exhaust aging after the second view).

## Open
- Distant-player streaming and its memory-limit hold policy are implemented and covered by headless tests; see [SPLIT-SCREEN.md](SPLIT-SCREEN.md). Device verification remains open.
- A separate continuous, bottle-driven exhaust flame has no player-one implementation to reuse. The existing
  `CARFX_NITRO` is a gear-change burst (`src/exhaust_flame_draw.h:3`); the other nitrous visual is screen stress
  (`src/main.c:16691`). The existing bottle-driven purge is now shared with player two; no new flame timing or data
  selection is invented here.
- Frame time with two views is not measured on a device.
