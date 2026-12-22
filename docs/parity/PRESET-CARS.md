# Retail preset cars (GLOBALB chunk 0x00030220)

`[data]` `GLOBAL/GLOBALB.BUN` carries a table of 32 scripted cars: chunk id `0x00030220` (the chunk walker in
`src/career_data.c` finds it at the top level; `src/preset_car.c` also descends into `0x80..` containers), 32 records of
824 bytes. `src/career_data.c` reads the first 0x48 bytes (car folder and preset name); `src/preset_car.c` decodes the rest.
Rows: 0 `350Z / DDAY_PLAYER_CAR` (the loaned car of the career opening), 1 `RX8 / DDAY_PLAYER_CAR_OLD_RX8`,
2 `LANCEREVO8 / DDAY_PLAYER_CAR_OLD`, 3-12 demo and AI presets, 13-19 rival cars (Caleb, Nikki, Nigel, Tom, Al, Marcus,
Scott), 20-23 `350Z / DEMO_PRESET_1..4`, 24-31 celebrity cars (CHINGY, CAPONE, D3, SHINESTREET, DAVIDCHOE, JAPANTUNING,
SNOOP_DOGG, THE_DOORS).

## Record layout

```
+0x00 u32 x2     record pointers (unused)
+0x08 char[32]   car folder ("350Z")
+0x28 char[32]   preset name ("DDAY_PLAYER_CAR")
+0x48 i32        performance package level, or -1 for explicit component flags
+0x4C..+0x2F3   customisation slots: u32 string hashes, 0 = unset
+0x2F4..+0x337  68 one-byte performance component flags (used when +0x48 = -1)
```

A hash is `h = 0xFFFFFFFF; h = h*33 + upper(c)` over the string, identical to `cd_hash()`. The strings come from
`GLOBAL/GLOBALB.BUN`, `LANGUAGES/Labels.bin`, `CARS/<car>/GEOMETRY.BIN` and `speed2.exe`, plus names that follow the
retail naming patterns but are not stored as one string: `<CAR>_KITnn_<PART>`, `<CAR>_KITWnn_<PART>`,
`<CAR>_STYLEnn_{HOOD,HEADLIGHT,BRAKELIGHT,ENGINE}`, `SPOILER_STYLEnn`, `ROOF_STYLEnn`, `BRAKE_STYLEnn`,
`LICENSE_PLATE_STYLEnn`, `<CAR>_CV`. Of the 880 distinct hash-sized words in the 32 rows, 550 resolve to a string (measured with an offline scan of every data file).

For the retail loader, slot numbers, database records and the current loan-car rendering status, see [LOAN-CAR-PARTS.md](LOAN-CAR-PARTS.md). Some earlier inferences below predate that analysis.

## Slot table (record offsets)

Evidence tags: `[data]` = hash matches a string in the files for the listed rows; `[inferred]` = meaning from the
set of values seen across the 32 rows. "Row 0" column is the 350Z DDAY car.

| Offset | Slot | Row 0 | Evidence |
|---|---|---|---|
| +72 | performance package level, or -1 for component flags | 2 | [data, executable] `0x637372` |
| +76 | unresolved, one value per car model (rows of the same car share it) | 621919cb | [inferred] likely the car's base-kit id |
| +80 | front bumper | 350Z_KIT00_FRONT_BUMPER | [data] `<CAR>_KITnn_FRONT_BUMPER`, all rows |
| +84 | rear bumper | 350Z_KIT00_REAR_BUMPER | [data] `..._REAR_BUMPER`, all rows |
| +88/+92 | left / right mirror | unset | [data] `<CAR>_KIT00_{LEFT,RIGHT}_SIDE_MIRROR`, 11 rows |
| +96 | body, stock kit | 350Z_KIT00_BODY | [data] all rows |
| +100 | body, widebody kit (KITWnn) | 350Z_KITW02_BODY | [data] rows 0, 12 (W03), 21 (W00) ... |
| +104 | roof style | ROOF_STYLE00 | [data] `ROOF_STYLEnn` |
| +112 | hood | unresolved | [data] `<CAR>_KIT00_HOOD` (rows 3,4,5,6,9,7,8) or `<CAR>_STYLEnn_HOOD`; row 0's hood is neither |
| +116 | trunk | 350Z_KIT00_TRUNK | [data] |
| +120 | side skirt | 350Z_KIT00_SKIRT | [data] `<CAR>_KITnn_SKIRT` (KIT15 in row 21) |
| +124 | spoiler | SPOILER_STYLE02 | [data] `SPOILER_STYLEnn` |
| +128 | engine cover | 350Z_KIT00_ENGINE | [data] or `<CAR>_STYLE03_ENGINE` |
| +132 | headlight | 350Z_STYLE02_HEADLIGHT | [data] `<CAR>_STYLEnn_HEADLIGHT`, or `KIT00_HEADLIGHT` (stock) |
| +136 | taillight | 350Z_STYLE04_BRAKELIGHT | [data] `<CAR>_STYLEnn_BRAKELIGHT`, or `KIT00_BRAKELIGHT` |
| +140 | exhaust | unresolved | [data] `<CAR>_KIT00_EXHAUST` in row 12 |
| +144..+164 | door L/R, door panel L/R, door sill L/R | 350Z_KITW02_DOOR_LEFT .. DOOR_SILL_RIGHT | [data] six names, KITW02 in row 0 = widebody doors |
| +168/+172 | unresolved, per-car pair | unset | [inferred] |
| +176 | hood underside | 350Z_KIT00_HOOD_UNDER | [data] |
| +180 | trunk underside | 350Z_KIT00_TRUNK_UNDER | [data] |
| +184/+188 | front / rear brake | 350Z_KIT00_FRONT_BRAKE (both) | [data] `BRAKE_STYLEnn` or `KIT00_FRONT_BRAKE` |
| +192/+196 | wheel front / rear (equal in all rows) | unresolved | [inferred] one value per car per rim choice |
| +204 | unresolved | aa4042e6 | |
| +208 | licence plate | LICENSE_PLATE_STYLE01 | [data] all rows share it |
| +212 | trunk audio | 350Z_KIT00_TRUNK_AUDIO | [data] `<CAR>_KITnn_TRUNK_AUDIO` |
| +216..+260 | audio components 0..11 | unset | [data] `AUDIO_COMP_*` (28 rows) |
| +264..+324 | 16 decal slots | +284 350Z_DECAL_HOOD_RECT_MEDIUM | [data] hood decal in rows 0, 20, 21; the other words are constant placeholders |
| +328 | body paint | METAL_L2_COLOR10 | [data] `GLOSS_/METAL_/PEARL..` part key = `cd_hash(name)` (verified against `cd->paint[]`) |
| +332..+344 | vinyl designs 1..4 | ART_F_6, -, -, - | [data] design tokens (ART_F_6, OCTO, STREETREAPER, CHINGY, BODY_02 ...) |
| +348 | hose paint | unset | [data] `HOSES_L1_COLOR05` (row 31) |
| +352 | auxiliary paint | unset | [data] `GLOSS_L1_COLOR07` (rows 26, 29); slot purpose not known |
| +356 / +360 | caliper / muffler paint | unset | [data] `CALIPERS_*` / `MUFFLERS_*` |
| +368 / +372 | rim paint A / B | unset | [data] `RIMS_L*_COLOR*` |
| +384..+444 | vinyl colours, 4 layers x 4 words | unset | [data] `VINYL_L*_COLOR*`; layers without design carry the default 09/02/11/01 pattern |
| +448..+460 | constant c8d313ac (one differs in row 24) | | |
| +688 | window tint | WINDSHIELD_TINT_L1_MED_BLACK | [data] `WINDSHIELD_TINT_*`, `WINDOW_TINT_STOCK` |
| +692..+704 | underbody neon 0..3 | NEON_NONE x4 | [data] `NEON_*` (Labels.bin) |
| +708 | cabin neon | CABIN_NEON_STYLE00 | [data] |
| +712 | interior colour | Stock | [inferred] Stock/red/... |
| +716 | door style | Stock | [inferred] Stock / SCISSOR / SUICIDE |
| +728 | gauge style | Stock | [inferred] Stock / PHANTOM / RETRO |
| +732/+736/+740 | gauge colours | White x3 | [inferred] White/BLUE/GREEN/red/LIME/ORANGE/LAVENDER |
| +752 | car id | 350Z_CV | [data] `<CAR>_CV` |
| +756.. | flag words | not decoded | |

Unresolved but set in row 0: +76, +112 (hood), +140 (exhaust), +192/+196 (wheels), +204, +288..+324, +448..+460,
+624, +656, +720.

## Mapping into OpenUG2 (`src/preset_car.c`)

| Retail slot | OpenUG2 | Row 0 |
|---|---|---|
| front bumper kit `KITnn` | `N2CarConfig.body_kit = 1+nn` | 1 |
| rear bumper / skirt / exhaust kit differing from the front kit | `parts[REAR/SKIRT/EXHAUST] = 1+nn` | 0 |
| `SPOILER_STYLEnn` | `spoiler_style = 101+nn` | 103 |
| `<CAR>_STYLEnn_HOOD` | `hood_style = 101+nn` | 0 (hood unresolved) |
| `ROOF_STYLEnn`, nn > 0 | `parts[SCOOP] = 101+nn` | 0 |
| headlight / taillight / engine cover `STYLEnn` | `parts[HEADLIGHT/TAILLIGHT/ENGINE] = 101+nn` | 103 / 105 / 0 |
| body, caliper, muffler, rim A paint | `paint[0..3]` part keys (hash of the name) | paint[0] = hash METAL_L2_COLOR10 |
| vinyl design n + 3 colours | `CrVinyl{design, colour[3]}` | layer 1 = ART_F_6, stock colours |

Not representable yet: widebody (`KITWnn`, row 0 = KITW02; KITW00 means none), hood decals (`DECAL_HOOD_*`), neon and
cabin neon, window tint levels, door style, gauge style/colour, hose and auxiliary paint, rim B paint, audio
components, licence plate style, wheel (rim style) choice because +192/+196 is not resolved.

## Row 0 look vs the retail airport-start frame (task CG, 2026-11-30)

Evidence: the retail emulator capture `reports/parity/retail-emu/ref-retail-airport-gameplay.png`
(800x600, chase cam at the career-start parking spot) and our own capture of the same sequence
(`reports/parity/cg/`, scripts there re-derive every number).

- Vinyl colours [data]: all 16 words of +384..+444 in row 0 are `0x00000000` (re-read of the chunk, not the
  summary above). The design token ART_F_6 exists, so the retail engine composites it with a colour the record
  does not carry. No paint table entry anywhere near the frame's lime band exists in the VINYL group either
  (brightest there: VINYL_L3_COLOR12 = 97,160,42), so a "default colour hash" theory has no candidate.
- Neon [data]: +692..+704 = NEON_NONE x4, cabin = CABIN_NEON_STYLE00. The lime band in the retail frame is
  therefore not underglow, not vinyl colour, and not a paint slot.
- The lime band itself [inferred]: one exact RGB (196,243,126), 2184 px, a flat rectangle y=406..436 at the
  car's rear *and a second copy* at y=97..119 x=364..439 — the same width, the upper copy centred in the
  HUD's rear-view mirror x-range. Two flat unlit copies of one colour, the wider one inside the mirror, is
  a HUD/mirror-duplicated glow sprite rather than a body customization; what emits it is not settled from
  this capture alone (`UNDRGND`, the plate text the retail frame shows, appears nowhere in the dumped data
  files). Nothing in row 0's record carries such a slot, so it stays open rather than faked.
- Vinyl design [data]: +332 = ART_F_6. The 350Z catalogue contains the prefixed
  `350Z_ART_F_6` slot, which the preset path resolves. The part has REMAP=0 and the
  decoded artwork carries an authored magenta/grey palette; the preset compositor reads
  that palette when its colour words are unset. See [VINYLS.md](VINYLS.md).
- Plate style [data]: +208 = LICENSE_PLATE_STYLE01 (one value in all 32 rows); now decoded as
  `PresetCar.plate_style` (no renderer for plate styles exists yet).
- Rims [data]: +368/+372 are unset, so the loan car keeps the rim material the geometry ships with; the
  retail frame's dark rims match that (no rim colour key is invented). Wheel style +192/+196 remains
  unresolved, so the rim *shape* parity stays open.
- Frame-level gap: our capture is darker and cooler than retail at the same spot (mean luminance 68 vs 75,
  p75 96 vs 112; our sky (35,39,48) vs retail (53,29,36)). That is world lighting/tone mapping in
  `src/main.c` outside the career-car look paths, so it is out of scope here; noted for a lighting task.

## Row 0 performance (2026-12-13)
The preset itself supplies the performance package. `0x4df1fd` selects `DDAY_PLAYER_CAR` and calls `0x637270`.
After the visual slots, `0x637372` reads preset +0x48: if it is -1, `0x637380–0x6373a8` applies the 68 component
flags at +0x2F4; otherwise `0x6373be–0x6373c7` passes that word and category -1 to `0x5a64a0`. Row 0 has
+0x48 = 2 and zero flag bytes, so the flags do not determine its performance. `0x5a6450` clears the selected
categories; `0x5a64db–0x5a655f` installs levels 1 through 2 for categories 0 through 9. `0x5a6320–0x5a63ed`
applies component requirements and exclusions. These are the Street and Pro packages from GLOBALB chunk 0x34A15.

After exclusions, the installed component indices are: weight 0,1,2,3; transmission 6,7,9,10; nitrous 13;
engine 16,17,18,19,20,21; turbo 27; suspension 30,31,32,36; brakes 39,41,42; ECU 45,46,47,48,49,50;
tires 54; aero 57,60,63,66. The resulting main-axis fractions for nitrous, engine, turbo and ECU are
0.667, 0.600, 0.660 and 0.630 respectively. The ECU fraction rounds to level 2 for the rpm block; components
45 and 46 disable the governor. OpenUG2 builds the temporary loan state from the preset and package data, without
adding the parts to the player's owned cars.

The D-Day references investigated do not supply this package: `0x51343a–0x51345f` excludes the two event hashes
from an accumulated statistic; `0x534263–0x534276` selects event A; and `0x54cb90–0x54cbe8` transitions from
event A to B and clears B when finished.

## Loan aero selection (2026-12-21)

The physics builder consumes **performance component flags**, not visual part
pointers. `0x5a6320` is the component installer, rather than a fraction reader:
`0x5a632d–0x5a6371` checks or clears an existing flag, `0x5a6380–0x5a63ac`
checks prerequisites (optionally installing them through `0x599680`),
`0x5a63c0–0x5a63e4` removes conflicts, and `0x5a63ed` sets the selected
component byte. The index wrapper `0x599680–0x5996a7` resolves the descriptor
through `0x500150` and calls this installer at `0x5996a1`. Package installation
calls it at `0x5a651f`; package clearing reaches it through
`0x5a6450–0x5a6482` and `0x5a6400–0x5a642c`.

For aero, `0x5a74a4–0x5a74b3` requests category 9 with two output axes from
`0x5a6580`. That reader visits tiers 1–3 (`0x5a65d5–0x5a6602`) and calls
`0x5a61a0` for each package. `0x5a61d0–0x5a61ea` checks each component's
installed byte at selection-state +0x50+index and adds its axis share from
descriptor +0x30/+0x34, skipping the unused-axis sentinel. The reader bounds
the fractions and derives the category level (`0x5a6604–0x5a6827`). Front
downforce then gains `(car[0x6a0] + car[0x6b0]) * axis0`
(`0x5a74c7–0x5a74e1`), and rear gains
`(car[0x6a4] + car[0x6b4]) * axis1` (`0x5a74e7–0x5a74fd`). Car offsets here
include the 0x110-byte header; the builder receives a pointer after it.

Visual parts can **replace the component selection during a separate rebuild**.
`0x639ce8–0x639cf4` forwards its first argument as a boolean to `0x6399d0`,
with a zero second argument. A nonzero first argument chooses aero from cached
weight, suspension and tire levels (`0x6399e4–0x639a71`); zero reaches the
visual path at `0x639a92`. With flag `0x7fc290` enabled, a positive-level
widebody pointer at vehicle +0x5a8 installs the complete level-3 aero package
(`0x639a9f`, `0x639b27–0x639b3d`). Otherwise it clears category 9 at
`0x639b44–0x639b4c`, then selects components from front bumper, rear bumper,
skirt and spoiler levels (visual slots 1, 2, 11, 12;
`0x639aab–0x639b1f`, `0x639b60–0x639ba7`, `0x639c30–0x639c3e`). Direct
callers at `0x5263e5` and `0x5322af` instead pass a nonzero first argument.
The inspected executable initializes `0x7fc290` to 1; its only literal code
references found are the reads at `0x639a92` and `0x5ac5df`.

The opening loan follows the preset path: `0x4df1fd–0x4df20f` selects and
loads `DDAY_PLAYER_CAR`. Visual resolution happens first
(`0x6372e0–0x63736c`); then preset +0x48 installs performance level 2 across
all categories (`0x637372`, `0x6373be–0x6373c7`,
`0x5a64db–0x5a655f`). Explicit-flag presets instead use
`0x637380–0x63739f`. Both paths build physics **directly** through
`0x5b4fc0(1,1,1)` (`0x6373ab–0x6373b4`, `0x6373cd–0x6373d6`), without
calling `0x6399d0`. `0x5b5038–0x5b5043` forwards to `0x5b4dc0`, and
`0x5b4de2–0x5b4dfc` supplies the existing selection to `0x5ac4f0`. Its
nonzero argument skips package reselection at `0x5ac512`; flag `0x7fc290`
also skips the alternative automatic aero selector at `0x5ac5df–0x5ac652`.
It reaches the aero builder at `0x5ac65d`. The opening then copies the
preset vehicle at `0x4df25f–0x4df269`. This establishes the preset-build
selection; it is not a claim that arbitrary later visual edits preserve it.

Consequently the loan uses components 57, 60, 63 and 66 from its level-2
package: both aero axes are 0.66. With the installed 350Z record, front
downforce is 0.145 + 0.66 * 0.0395 = 0.17107, and rear is
0.150 + 0.66 * 0.0675 = 0.19455. Rebuilding from the port's empty temporary
visual configuration erroneously removes those flags; copying the decoded
widebody into that configuration would instead select level 3, also differing
from the preset-build path.

The port now passes the temporary loan's installed mask straight to the
fraction reader through `ch_physics_performance`, shared by
`career_drv_upgrade_slot` and the host regression. Owned cars retain
`cr_perf_effective_mask` and its visual rebuild. `career-host-check` checks
the loan fractions and the actual Stage-2 reader's downforce values using
installed data, and verifies that an owned stock 350Z retains zero aero
fractions and its original downforce.

Rechecking the selection boundary also verifies that the loan passes its exact
installed mask, while an owned stock 350Z carrying that same package mask still
rebuilds category 9 from its stock visuals (`0x639b44–0x639ba7`). This guards
the distinction between the preset's direct physics build (`0x6373c7–0x6373d6`)
and the owned-car visual rebuild; the loan exception does not bypass the latter.
