# PC driving HUD gauges

Addresses are PE virtual addresses from `objdump -d -Mintel` and
`objdump -s` on `speed2.nocd12.exe`, SHA-256
`f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`.
The accompanying texture and car data are from the same install.

## Speed and tachometer

- The standard HUD binds `3rdPersonNeedle` at `0x4f5203–0x4f5248`
  and the speed text and units at `0x4f5280–0x4f52c2` and
  `0x4f52bd–0x4f52ff`. The update dispatch at `0x4ec5b0` reaches
  `0x4c68d0`. Speed comes from vehicle `+0x430` in m/s.
  `0x4c6940–0x4c69bb` takes the magnitude, multiplies by binary32
  3.6 (`0x7904fc`) or 2.237 (`0x78426c`), stores a float and
  truncates via `0x75bed4`. The format at `0x795ac0` is `%3d`.
  The Drag update at `0x4c7162–0x4c71d1` uses signed speed and
  the same conversion. The format is passed at `0x4c69b5` and
  `0x4c71cb`. The PC HUD formats the native host m/s sample with
  this three-character minimum width, including leading spaces.
- The ordinary single-player needle reads vehicle `+0x440` on the
  usual simulation path (`0x4c68f6–0x4c6939`). The branch also
  prefers replay RPM from the record at vehicle `+0x968`, field
  `+0x58`, if the owner mode is 1 and owner byte `+0x900` is clear.
  Drag applies additional gates at `0x4c70fd–0x4c710f`. Otherwise
  both paths use the override at `0x7fbed8` only if it exceeds
  **100 RPM** (float at `0x784258`; branches
  `0x4c6914–0x4c6939`, `0x4c711a–0x4c713e`).
  The host supplies live fitted or Drag drivetrain RPM and exposes
  the override in the transmission debug panel. The
  routine at `0x4aa0e0–0x4aa15b` clamps RPM divided by the fitted
  limiter to 0–1 and applies a sweep configured at
  `0x4f59df–0x4f5a2a`. The sweep is 235° times the limiter divided
  by the selected dial scale. It starts at zero and the needle stops
  at the limiter, which can fall short of the end of the face.
  Constants for 235°, 7500, 8500, 9500 and 10500 are at
  `0x798510–0x798520`. `0x51ced0` turns the angle into a Z
  rotation for the needle object. The standard call at
  `0x4c69db–0x4c69ea` and the Drag call at `0x4c7216–0x4c7223`
  both write the result immediately. Neither update uses elapsed
  time, the previous angle or any HUD needle damping.
- Drag interpolates the same clamped RPM fraction between the two
  angles at car record `+0x7fc/+0x800`
  (`0x4c7204–0x4c7223`, `0x4ab210–0x4ab2a5`).
  All 46 rows in `GLOBAL/GLOBALB.BUN` chunk `0x34600`
  (file offset `0x6c5d00`, rows at `0x6c5d10` with stride
  `0x890`) contain −43° and +43° for those fields.
  The port uses those endpoints and the live limiter. The old
  Drag code inferred a sweep from the sample quaternion and
  normalized every car to 10,000 RPM.

## Dial and redline art

The constructor calls `0x60fe10` at `0x4f59df` to choose a pair
of dial and redline variants from the fitted limiter and redline
(fields `+0x8` and `+0x4` of the engine record). The retail
table used by the normal driving path is below, with the first matching
row applied. Equality belongs to the higher tier.

| Minimum limiter | Minimum redline | Standard face | Drag face | Redline art suffix |
| ---: | ---: | ---: | ---: | ---: |
| 9000 | 8500 | 10500 | 10000 | 8500 or 9000 |
| 8000 | 7500 | 9500 | 9000 | 7500 or 8000 |
| 7000 | 6500 | 8500 | 8000 | 6500 or 7000 |
| any | any | 7500 | 7000 | 5500 or 6000 |

- The comparisons are at `0x60fe14–0x60fedd`. The higher suffix in
  each pair applies when redline RPM reaches it. `0x5edaf1–0x5edd64`
  maps the index to the texture names, using the prefixes at
  `0x7a5e88` and `0x7a5e94`. The Drag constructor binds the resulting
  marks and redline at `0x4f68df–0x4f691b`. Drag uses the separate
  `DRAG_RPM_REDLINES_*` textures, with an over-rev animation on the
  redline node at `0x4c72b8–0x4c7338`. The frontend preview
  (`0x5490e6–0x549210`) has its own limiter-only face cutoffs and is
  separate from this in-race selector.
- The port replaces the live limiter-only face selection and opt-in
  generic radial trim with paired retail textures when telemetry is
  available. Ordinary overlays are in `InGameCommon.bun`; the Drag
  pairs are in `InGameDrag.bun`. Missing telemetry uses the old
  face fallback. The existing opt-in trim is available as an ordinary
  redline fallback.

## Gear and shift

- Both branches use the character table at `0x7f66a4`
  (`0x4c6a6d–0x4c6ac7`, `0x4c7346–0x4c73a9`).
  In retail gear order −1 through 8 it contains `A R N 1 2 3 4 5 6 7`.
  Unmatched states use `X`. Project reverse and neutral are −1 and 0,
  one below the retail indices. The physics export at
  `0x5a591a–0x5a592b` sets physics `+0x408` when gearbox mode
  `+0x44` equals 3. The physics pointer is vehicle `+0x40`
  (`0x5b5d16–0x5b5d31`), so the HUD reads vehicle `+0x448`.
  The transition at
  `0x5a1555–0x5a157c` clamps engagement to 1 and checks shaft
  speed agreement via `0x594ed0` before locking. The standard
  branch at `0x4c6aa6–0x4c6ac7` uses ARGB `0xffc3c3c3` when
  locked and `0xffff8040` otherwise. Drag's branch at
  `0x4c7386–0x4c73a9` uses its saved colour when locked and
  `0xffff8000` otherwise. The port now supplies the fitted
  drivetrain's locked state. The earlier shift-in-progress input
  painted steady first gear orange, as seen at 27 km/h in the
  invariant captures. At 15:10 in the retail reference video,
  first gear is light grey at 29 km/h. The audio-only and simplified
  Drag drivetrains approximate lock with motion outside their shift cut.
- The standard `Shift_light` object is bound at
  `0x4f5646–0x4f5683`. The update at `0x4c6acf–0x4c6b45` shows it
  strictly above the current gear's optimal point less 0.95 times the
  shift window. `0x594f00` indexes the four nine-entry rows at
  `0x7fbf60` by performance class and retail gear, then multiplies by
  the live field at drivetrain `+0xe4` (written at `0x59151f`).
  The fitted drivetrain uses its composed car for the class calculation
  (`0x5b4e31–0x5b4ef1`) and its active gearbox for the RPM.
  `0x5ecd30–0x5ecd62` reads the fitted table through `0x5947b0`
  (drivetrain `+0x84`) or the alternate table at `+0x19c`.
  `0x5afa5f–0x5afa85` builds the fitted table through `0x5ac7d0`.
  The default forward entries are redline minus 100 RPM
  (`0x5ac84c–0x5ac857`, `0x5ac90a–0x5ac913`). The top entry
  is limiter plus 500 RPM (`0x5ac96b–0x5ac975`).
  The alternate search is gated by `0x86b33c`; the alternate
  vehicle table is built by the same routine at `0x5b00ce–0x5b013d`.
  Drag player quality reads the fitted table, class, and multiplier at
  `0x4c77ac–0x4c77d2`; the other branch reads the base window
  at `0x4c777d–0x4c77a5`. The host uses the default forward entry
  for the selected Drag gearbox and supplies limiter plus 500 RPM in
  top gear to both HUD paths. The audio-only path has no retail shift table
  and supplies no shift cue.
- Drag selects `PulseBlue`, `PulseGreen` or `PulseRed`
  (`0x4c777d–0x4c7a68`; strings `0x795ac4–0x795ae4`).
  `0x594f20` gives a rising quality below optimal across 0.95 of the
  window, gives full quality strictly within the remaining 0.05 above
  optimal and returns −1 for later RPM. Quality strictly above 0.5
  selects green and −1 selects red. Blue uses the inclusive cutoff at
  optimal minus the larger of the window and **500 RPM**. The word at
  `0x795ae8` is `0x43fa0000`. The previous 400 RPM reading was
  incorrect. The pending-shift flag at gearbox `+0x48` suppresses
  the cue via `0x4c784e` and `0x5ecd70–0x5ecd86`. Single-player also
  recolours the needle, with the blue branch interpolating toward
  ARGB `0xff0080c0` (`0x4c781c–0x4c7831` and
  `0x4c7a13–0x4c7a57`).
- Drag shift captions share `ZoomIn` (string at `0x790968`).
  Good and perfect use the positive sample path and the 0.5
  boundary at `0x4c73b6–0x4c748e`. Short and over-rev use zero
  and negative samples on forward upshifts at `0x4c75d9–0x4c769a`.
  The shift sample call at `0x5a1722` sets the quantization flag,
  which maps positive below-optimal results to 0.5 or 0.85
  (`0x594fc0–0x594fea`). `0x5a16c3–0x5a16e2` clears the
  sample at 0.5 seconds (float at `0x7a18cc`). The simplified Drag adapter also
  grades against the class/gear window, supplied before each shift;
  an unavailable window yields no grade. Its perfect-shift speed boost
  remains unresolved.
  Caption lifetime is checked via `0x51d040` from
  `0x4c754f`, `0x4c7595`, `0x4c7709` and `0x4c7748`.
  `HUD_Drag.fng` object `0x497` supplies the 600-unit caption,
  with alpha rising through 300, holding through 540 and returning
  to zero at 600. The port plays the authored color and scale tracks.
- `0x4c7298–0x4c7307` starts `Blink` with a negative shift sample,
  RPM strictly above redline, and over-rev caption latch `+0x8b`
  clear. `0x4c7310–0x4c7338` starts `Init` and clears both
  Blink latches as soon as the predicate fails. `Blink` is a
  looping 600-unit script on `HUD_Drag.fng` redline object
  `0x8a`. The port checks the predicate before admitting a new
  caption, matching the executable's order.

## Nitrous and Gamebreaker

- `0x4c7b20` gets the display level from `0x5925b0`. Normal capacity
  fills the first segment. The excess is normalized separately
  (`0x5925f1–0x59261d`), and the HUD branches at 0 and 1
  (`0x4c7b4e–0x4c7b83`). The constructor binds `NOS_Line`,
  `NOS_GameBreaker`, `NOS_Mask` and `NOS_Fill` at
  `0x4f6acd–0x4f6bcf`. The first two are the regular and reserve
  layers, with object keys `0x11495cd6` and `0x39e180c4`.
- Ordinary single-player rotates the authored mask from −180° to
  −28° with a 152° linear span
  (`0x4c7bf4–0x4c7c24`, constants at `0x795aec` and `0x795af0`).
  Above one bottle it leaves the first segment full and repeats the
  sweep for the reserve (`0x4c7d35–0x4c7d6b`). The colour words
  initialized at `0x4f6bcf` and `0x4f6bd6` are `0x96005a7d`
  and `0x9600b4fa`. The port projects the installed mask's alpha
  onto the authored fill and uses the same rotation and colours.
- Single-player Drag crops the regular layer from the bottom
  (`0x4c7ba8–0x4c7bd9`). With reserve it fills the first layer
  and crops the second in the same way (`0x4c7ce6–0x4c7d2c`).
  `0x4c6709–0x4c674e` normalizes the crop against the texture
  height, using endpoint insets of 45 and −9 texels in this branch.
  The other Drag representation at `0x4c7c67–0x4c7c83` uses
  64 texels at both ends. The reserve layer is
  separate from the `Tach_NOS_Gamebreaker` label.
- The player update takes the delta of the accepted style score at
  `0x601740–0x60177b`. It divides by 15 (`0x7a5458`) and multiplies
  by 0.01 (`0x78425c`). `0x592640–0x592862` adds or subtracts
  the result in bottle units, crossing the normal/reserve boundary as
  needed and clamping to two segments. It stores duration in units
  of 1/4000 second. The host applies signed style awards to the fitted
  bottle ahead of the next simulation tick. The live source is the
  clean-lap latch (`0x56ef44–0x56ef9d`), using the 500-point award
  in `GLOBALB.BUN` chunk `0x34a07`, row 19, field `+0x28`.
  Contacts invalidate the host lap, and a completed lap resets the
  latch. Other retail style detectors have no host feed.
- The `Tach_NOS_Gamebreaker` label is bound at `0x4f7c4f–0x4f7c91`.
  The retail style update selects a queued entry at
  `0x4da715–0x4da741` and checks both active glow scripts before
  advancing the popup (`0x4da75d–0x4da7a7`). The age check at
  `0x4da7af–0x4da804` uses 1 second for a single local player
  and 0.5 second for more than one (floats at `0x78e078` and
  `0x78e074`). The port applies the shorter age limit to split HUD
  queues. The popup selects `fadeoutCrash` for a negative result
  and `fadeout` otherwise (`0x4ab99f–0x4ab9c3`).
  The clean-lap row begins at file offset `0x76e5a0` and has a zero
  at `+0x06`, the flag copied by `0x4c7e38–0x4c7e47`.
  The first popup pass starts `animate` and stamps its timer
  (`0x4ab910–0x4ab938`, `0x4ab9cd–0x4ab9e4`). The clear
  flag admits `fadeout` on the next pass (`0x4ab969–0x4ab98c`).
  In `HUD_SingleRace.fng`, `SP_Trick_Point` posts `0x033b7534` or
  `0xbfed9ea5` to label GUID `0x000e0cd7` at 900 script units
  into the fadeout. The label responses start `GLOW` or `GLOW_2`,
  each 800 units. The port queues signed style awards and resolves
  that timed message and response from the installed package. The
  `--hud-nos-glow` spelling still enables the HUD as an alias
  for `--hud`. Glow is driven by style awards by default.

## Remaining integration limits

- The replay selector accepts an eligible replay sample, but the live
  host has no retail replay feed. The audio-only path still supplies
  virtual gearbox RPM. Missing limiter or redline telemetry uses fallback
  faces and sweep.
- Drag uses the default fitted table rule and the host's available
  performance class. The optional retail shift-point search and specialized
  race/tutorial caption handling have no host equivalents.
- Ordinary nitrous fill projects mask alpha in the renderer. Pixel parity
  for the ordinary mask and both Drag crop paths remains unmeasured.
  Clean lap is the only live style award and uses host contact signals.
  Signed awards can reach the bottle and glow helpers, but the live host
  never emits a negative award. The HUD queue covers the single-player
  style fadeout and its label response, including the split-screen age
  limit. It does not model retail combo priorities, popup text or
  multiplayer dispatch.

## Texture blend byte

Retail picks the HUD blend state per texture from the texture record's blend byte
(record +0x56) in the switch at 0x5bccbc: 1 = SRCALPHA/INVSRCALPHA, 2 = SRCALPHA/ONE
(0x5bccf3), 5 = DESTALPHA/INVDESTALPHA (0x5bccfa), 6 = DESTALPHA/ONE (0x5bcd06).
Ignoring it (ordinary alpha everywhere) drew TACH_NOS, which is opaque black (type 6),
as a dark wedge under the nitrous arc.

The port reads the byte as `Texture.blend` (src/hud.c) and chooses the pipeline with
`ha_blend_pipe()` (src/hud_asset.c): type 2, and the NOS-mask fill (type 6 drawn with
the mask supplying destination alpha), use `add_pipe`; everything else uses ordinary
alpha. Applied in `quad()` and `icon_quad()`. Type 5 is used by no HUD texture in
InGameFreeRoam/Common/Race/Drag/Drift, so it is not implemented.

Types found in those bundles: 6 = TACH_NOS; 2 = TACH_NOS_ALPHA, 3RDPERSON_TURBORED_1/2,
GETAWAY_DISTANCE_BAR, 3RDPERSON_REDLINE_*, SHIFTUP, SHIFTDOWN, SS_NOS_OVERLAY, the
masks (NOS_MASK, MINIMAP_MASK, RVM_MASK), and in InGameDrag DRAG_HEAT_FILL,
DRAG_NOS_FILL, DRAG_RPM_REDLINES_*, DRAG_TURBO_RED_LINE_*, SS_DRAG_NOS, SS_RPM_01..12.

Test: `make hud-blend-test` (part of `make tests`).
