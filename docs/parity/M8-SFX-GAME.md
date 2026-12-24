# M8 — Retail sound effects in the game

Status: wired on `parity/m8-sfx-game` (2026-11-15). Owner: orchestrator. Builds on task D (`sfx_bank`, the .abk reader)
and task G (`sfx_play`, the mixer).

Tags: **[data]** from the player's own retail files; **[inferred]** a choice made here that owner listening or captures
must confirm. Clean room: only data files, never the executable.

## What changed for the player

| Effect | Before | Now |
|---|---|---|
| Collisions (cars, walls) | synthesized noise burst | a retail impact one-shot, light / medium / heavy by strength |
| Tyre slide | synthesized hiss + 920 Hz square | a retail pavement skid loop, level and pitch follow the slide |
| Road / wind bed | low-passed white noise | a retail road-noise loop, level and pitch follow speed (see "Levels") |
| Gear shift | none | a retail shift one-shot (up / down) |
| Wall scrape, engine | unchanged | unchanged (engine keeps its Gnsu20 / bank path) |

Any group whose bank does not load keeps the synthesized sound, so a missing or partial install never goes silent.
The effects follow the FE master volume.

## Design

`src/sfx_game.{c,h}` (pure C99, no SDL) owns the four banks, the decoded clips and one `sfx_play` mixer. It runs entirely
on the audio thread: `audio_cb` reads the values the game thread already publishes (`g_hit` collision latch, `g_skid`,
`g_road_vol`, plus the new `g_sfx_gear` and `g_sfx_master`), builds an `SfgInput` and calls `sfg_render` once per
callback, after the engine has written the buffer; the mixer adds on top with saturation. No locks are needed on the play
path; the pointer `g_sfx_game` is set once under `SDL_LockAudioDevice` after `audio_init` and cleared after the device
closes, before `sfg_destroy`.

## Sample choices ([inferred]; the banks carry no names)

| Group | Bank [data] | Choice | Why |
|---|---|---|---|
| impact | `IG_GLOBAL/MB_Stich_Collision.abk` (94 one-shots) | light < 0.20 s, heavy > 0.45 s, medium between; random within the set, pitch ±8 % | length tracks weight |
| skid | `SKIDS/SKID_PAV_MB.abk` | sample 0, looped | start and end loudness match (a loop) |
| road | `IG_GLOBAL/ROADNOISE_00_MB.abk` | sample 4, looped | the quietest steady loop; 7..13 are bumps |
| shift | `SHIFTING/GEAR_MED_Base.abk` | 0 = up, 1 = down | two one-shots per bank; medium engine class for every car |

Levels: impact 0.25 + 0.55 × strength, shift 0.45, both × master; skid and road as below.
Impacts are at least 80 ms apart; the skid loop is ramped to silence and stopped one callback later (no click).

### Levels of the tyre and road noise

Both buses take their level from the user's `SOUND/MIXMAPS/MAPOUTPUT.mxb` (format in `AUDIO.md`, "Mix map"),
relative to the player's engine, and follow the Tire volume option.

- **Tyre noise.** [retail code] A sliding wheel reports its slip and side speeds; a gripping one reports no slip and
  its side speed (`0x5a85f0`, `0x5a8691`, published at `0x5a587d`). `SFXCTL_Wheel` (`0x46ea60`) adds them per side of
  the car, and `SFXCTL_Skid` (`0x46dfe0`) makes three sounds of them:
  - wheelspin, from a positive slip sum;
  - side speed, only while the slip sum of that side is negative (`0x46e4c8`), so a gripping bend adds nothing;
  - a tyre near its limit: grip use (`0x59d72f`, the same value the tyre marks use) above a threshold and held for a
    moment (`0x46e2ca`), weighted by how far the acceleration points sideways and by the body slip angle, or, with a
    pedal down, by how far it points backwards. Both rise slowly (`0x46e40c`, `0x46e6a7`).

  `tyre_noise_step` follows this with round limits of its own. [inferred] The vector at car `+0x80` is the
  acceleration. The three controls go to the bank separately in retail; the port plays the loudest on one loop, and
  the bank's own loudness curves are not decoded.

  Measured on the production drivetrain with the installed GOLF, 350Z and SUPRA on flat asphalt, noise 0..1: 0 when
  cruising and in bends up to 0.6 g; at most 0.08 at 1.3-1.6 g; 0.3 at full lock (2.2 g); 0.65 under full braking;
  0.58 in a handbrake turn.
- **Road noise.** [retail code] `0x4735e0`: a curve over mph, loudest near 100 mph, times a surface factor; the pitch
  control is linear in speed. The old speed² law was about 11 dB too quiet at 50 km/h. The port uses round
  values and one asphalt factor.

## Checks

- `make sfx-play-test`: task G's mixer test (134 checks).
- `OPENUG2_DATA=... make sfx-game-check`: a scripted 12 s drive (stop, accelerate through 4 gears, crash, slide, stop) on
  the real banks under ASan/UBSan: all four groups load, silence when stopped, road bed audible at speed, crash louder than
  the bed, slide audible and released, effects alone stay below the rails. Missing data returns NULL (host keeps synth).

## Next

Front-end menu sounds (`FE/FE_MB.abk`, 68 samples at 44100 Hz), surface-dependent skid and road loops, gear bank per
engine class and upgrade level, turbo / NOS once those systems exist, traffic and environment beds, countdown.
