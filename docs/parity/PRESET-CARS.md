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
+0x48..+0x337    customisation block: u32 string hashes, 0 = unset
+0x2F4.. (756..) one-byte flag words (0x01 patterns), not decoded
```

A hash is `h = 0xFFFFFFFF; h = h*33 + upper(c)` over the string, identical to `cd_hash()`. The strings come from
`GLOBAL/GLOBALB.BUN`, `LANGUAGES/Labels.bin`, `CARS/<car>/GEOMETRY.BIN` and `speed2.exe`, plus names that follow the
retail naming patterns but are not stored as one string: `<CAR>_KITnn_<PART>`, `<CAR>_KITWnn_<PART>`,
`<CAR>_STYLEnn_{HOOD,HEADLIGHT,BRAKELIGHT,ENGINE}`, `SPOILER_STYLEnn`, `ROOF_STYLEnn`, `BRAKE_STYLEnn`,
`LICENSE_PLATE_STYLEnn`, `<CAR>_CV`. Of the 880 distinct hash-sized words in the 32 rows, 550 resolve to a string (measured with an offline scan of every data file).

## Slot table (record offsets)

Evidence tags: `[data]` = hash matches a string in the files for the listed rows; `[inferred]` = meaning from the
set of values seen across the 32 rows. "Row 0" column is the 350Z DDAY car.

| Offset | Slot | Row 0 | Evidence |
|---|---|---|---|
| +72 | version/flags (1 or 2) | 2 | [data] u32 small, 11 rows |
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
