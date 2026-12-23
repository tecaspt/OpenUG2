# Career road closures

Retail shuts districts of the city by career stage with scenery barriers and
invisible collision walls. Addresses refer to the unpacked
`speed2.nocd12.exe` image; they are static observations.

## Data

Only `L4RA` carries the `BARRIERS_CAREER<n>` groups (scenery groups and
collision activation rows). The road lines are `0x3414d` records in
`PathsFreeRoam.bin`.

| Stage | Visible placements | Collision quads | Road lines |
|---|---|---|---|
| 0, 1 | 33 | 50 | 11 |
| 2 | 19 | 23 | 5 |
| 3 | 16 | 20 | 4 |
| 4 | 8 | 14 | 5 |
| 5 | 0 | 0 | 0 |

The barriers are set at level load (`0x57a689`) and session start
(`0x5f84dc` to `0x5782b0`), in free roam only (`0x578200`, `0x5f5520`), so a
stage change shows after the next load. Stage 5 opens everything, and so does
the online free roam (`0x57824a`-`0x578265`). The player and type-2 cars get the
group on their own collision list (`0x5f54a0`); traffic does not
(`0x5f54a9`-`0x5f54b4`, `0x5e1cbb`-`0x5e1cc7`). The wall query `0x5e5890`
switches the group on around `0x5e0d30`.

## Port

- Scenery selection value: -1 open, -2-stage for stages 0-4, positive for a
  race (`world_scenery.h`, `career_closures.h`). Placements and quads come from
  the same selection. Races, sponsor and URL events, free roam outside a career
  and stage 5 are open. A suspended career keeps its city behind the menu.
- A change of selection rebuilds the city synchronously. Career launches that
  reload the track pass the stage at once.
- Closure quads carry `N2Mesh.career_closure`. Traffic cars (`AiCar.traffic`)
  pass through them.
- Free-roam racers do not take a road edge that crosses an active line
  (`ai.c`, `crosses_closure`). That retail's free-roam rivals are type-2 cars is
  likely but not proven, and no barrier-specific collision response was found;
  the port uses the normal wall response (not traced to the impulse).
- A saved pose that has no route to the car lot with the closures, but has one
  without them, moves to the crib marker (stage 1 on) or the airport spawn
  (stage 0) and is logged. The save format is unchanged. [host choice]

`make career-closures-test` checks the counts and rows above, two
drive-through segments for the player and for traffic, the racer choice, the
old-save check, and that no open shop or current-stage event of stages 0-4
loses a route it has without closures.

## Open

- Shop beams: the port shows the `FREE_ROAM`, `FREE_ROAM_STAGE0` and `STAGE0A`
  beams together. Retail picks one in career: `STAGE0A` or `STAGE0` at stage 0
  (byte `0x86347d`, zero = `STAGE0A`), `FREE_ROAM` later
  (`0x578212`-`0x57823a`), none in races. Not changed here.
- Whether the barrier mesh's texture matches retail's on screen was not compared
  with a retail capture.
- The 200 m sheets of stages 0-3 would also block a deck above or below; this
  is the retail data.
