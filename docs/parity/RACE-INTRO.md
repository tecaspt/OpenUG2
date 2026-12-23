# Retail race intro ("IntroNisNN")

Status: hold, start-line anchor, scripted camera, car paths (`src/race_intro.c`), characters, the player's
engine patterns, the start stream and burnout smoke are in the port. Nitrous purge is not.

## Data
| What | Where |
| --- | --- |
| Scene record | `NIS/Scene_IntroNisNN_BundleB.bun`, chunk 0x37030: name hash +0, +0x18 type (0 in all 28), +0x24 cars, +0x28 A (end), +0x2c B (GO), +0x30 C (StartCountdown). Frames are 1/30 s. |
| Candidates | `GLOBAL/InGameCommon.bun`, chunk 0x37070: count at +0xc; rows of 20 bytes at +0x2bc (name hash, +5 flags (0x40), +6/+7 car range, +8 type, +0x0b+slot camera track). Per-event candidate mask: count +0x14, 12-byte entries at +0x37c (u16 event, u16 mask). |
| Event type | `GLOBALB.BUN` chunk 0x34201 record +0xf6 |
| Camera | `GLOBAL/InGameRace.bun`, chunk 0x3b210, group hash = scene name, "Track n", keys in space 3 (anchor local) |
| Car paths | scene bundle animation bank, `ZPM_Car1..N` (`_t`, `_q`) |
| Anchor | `TRACKS/ROUTES<region>/TrackPosMarkersAll.bin`, chunk 0x34146, `ForwardStartLine` / `BackwardStartLine` record of the event |

Selector 0x436d20. Track = row byte `[0x0b + slot]`, slot = the player's 1-based driver slot
(0x436fdd-0x436fe9). The port's slot is the player's grid slot + 1 [inferred]; the port puts the player
last, so a 4-car circuit plays IntroNis08 track 1. With several candidates the port picks by the race seed
(event id when there is none) [inferred]. Type 3 with two cars or fewer also takes IntroNis13. Drift and
drag types (6, 7) have no candidate.

| Scene | A/B/C | Cars | Hold, first start | Restart / skip |
| --- | --- | --- | --- | --- |
| 08 | 429/260/180 | 4 | 520 | 160 |
| 12 | 450/322/200 | 4 | 644 | 244 |
| 13 | 429/265/180 | 4 | 530 | 170 |
| 20 | 450/311/200 | 6 | 622 | 222 |

Holds are 60 Hz ticks: 2*B, and 2*(B-C) from StartCountdown. No scene (types 6/7, missing data): 162
(3 x 0.9 s, 0x7a5688).

## World placement
`world = Rz(marker.heading) * local + (marker.x, marker.y, ground(x, y))`; local +Y is the driving
direction. The ground rule is that of `nis_root_ground`. `ZPM_Car(k+1)` belongs to grid slot k.

## Sequence
1. Race start: the scene begins (0x603bdf).
2. Frames 0 to C: scripted camera (time = playhead / C, 0x44ff0c-0x44ff15), cars on their paths, control
   locked (0x4099b0).
3. Frame C (0x43ac3c-0x43acd8): control unlocks, race camera, countdown starts. Cars stay at the path ends.
4. Frame B: GO.
5. Retail characters continue to A.

- Skip: seek to C (0x603c50-0x603c7d); the countdown is never skipped. Port: Return, keypad Enter, Space,
  the Enter Race binding, controller A or Start, left click or any touch [the retail button is not traced].
- Restart: starts at C (0x43b9a0).
- HUD: only the tachometer before GO, and no 3/2/1/GO text (observed in retail; code not traced).

## Port behaviour
- Scripted and capture runs (`--input-script`, `--shot`, audits) skip the intro and keep the 180-tick
  start, so existing gate steps stay deterministic. `--race-intro` turns it on for them.
- Free roam and non-event circuits are unchanged. There is no split screen in this host.
- The player's physics body runs from the first scene tick (brake set) and is carried along its path
  (`stage1_drive_carry`), then stays running until the first pedal, so the suspension does not move at C or GO.
- Test: `make race-intro-test`.

## Open
Nitrous purge effect; burnout length (the port reads the event argument as frames [inferred]); opponent
engine voices; the retail skip handoff of the start stream (the port stops it); whether the camera release at C
is a cut (the retail sheet looks like one).
