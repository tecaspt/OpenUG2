# Track and shop presentation investigation

Original inspected read-only: `speed2.nocd12.exe` through
`../re-venv/bin/python -P ../re-tools/dis.py`; the player's own game files.
References: `../reports/parity/retail-vm/r04-trackselect.png`,
`r06-carselect.png`, and read-only `../wt-par/docs/parity`.
No game execution, network access, or commits.

## Event lists and initial selection

The original enumerates actual GLOBALB chunk `0x34201` records (296 bytes)
in source order: `0x4cded0`, `0x5d3e80`. Eligibility at `0x4987c0` reads
the hidden byte at `+0x88` and flags at `+0x94`. Masks are Circuit `1`,
Sprint `4`, Drag `2`, Drift `8`, Street X `0x800`, URL `0x2000`.
LAN/online contexts (`8`, `0x200`) also reject 4000/4801.
These are shared rules, not a list of unwanted event IDs.

The current catalogue previously sorted by kind/ID and included route aliases
with copied metadata from `world.c`. An alias without its own GLOBALB record
cannot qualify under the original enumeration rule. This explains debug drag
entries acquiring a real caption via identical-path name resolution.

Unlock predicate `0x5156f0` → `0x514340–0x5143fd` accepts a matching heat
in the first career table with `dir & 2`, or a completed matching career race.
It checks every matching race: `0x5143e2–0x5143f0` repeatedly calls
`0x4ffcf0(id, previous_record)`, advancing to the next record at `0x4ffd32`.
Within each race, only its first matching heat supplies the default flag.
`0x4987a0` stably puts unlocked entries first. Locked entries stay in the list;
`0x4984b0` chooses the lock texture `0xf05704ac`, otherwise an area/mode icon.
The existing ordinary icon mapping is correct when passed the selected mode.
Shared Track Select acceptance (`0x4efa10`, vtable `0x7974f0+8`) checks
the selected node's lock byte at `0x4efab5–0x4efabd` and returns if locked.
There is no network bypass: local Quick Race, split screen, and LAN all block
locked-track acceptance even though LAN can retain a locked initial selection.

`0x502910` accesses a separate remembered event ID for each mode.
`0x4cdf9a–0x4ce0dd` restores it, with missing/locally locked selections falling
back to the first unlocked entry. LAN may retain a locked selection. A shared
ordinal across mode changes is incorrect.

Persistent mapping was subsequently verified: `0x53459d–0x5345b2` copies the
entire `0x17c` Quick Race object into live object `0x83aab4`. Its known car
key (block +4) comes from profile payload `0xc5ab`, so the block starts at
`0xc5a7`. `0x502910` selects block `+0x18 + 20*original_mode`. Saved track
is u16 at `0xc5bf + 20*original_mode`; direction is u32 at
`0xc5c3 + 20*original_mode`. Original mode IDs are Circuit 0, Sprint 1,
Drag 2, Drift 3, Street X 10, URL 4. LAN uses its separate shared setting.

Player table eligible counts: Circuit 31, Sprint 23, Drag 10, Drift 17,
Street X 8, URL 11. Drag source order:
4201, 4401, 4402, 4212, 4213, 4221, 4222, 4223, 4404, 4211.
Default unlock set: 4001, 4014, 4123, 4174, 4201, 4312, 4603, 4701.
Circuit's first source record is 4011; stable unlock partition makes 4014
(Resort Loop) the initial selection, matching r04.

LAN Outrun bypasses Track Select and chooses 4091–4094:
`0x4b2aa7–0x4b2ace` → `0x4fef50`. Free Run bypasses it and selects 4000
at `0x4b2d04–0x4b2d13`.

## Map and car presentation

Original track-map loading/binding: `0x4cdd40–0x4cdebd` formats TRACKMAP%d,
loads TRACKS/TRACKMAP%d.bin, shows the map object (`0x50ca50`) and assigns
the texture (`0x50c990`). The map transform is updated through `0x498630`.
World-map zero-alpha repair exists separately in `src/fe_worldmap.c`.
The Track Select map implementation in `../wt-par` matches this folder except
the status-message change in commit `c3ad1b8a`; that change cannot darken pixels.
The level-zero DXT3 alpha repair was introduced in `75d9fd7e` (November 15).
`8ef9a67e` (December 8) later introduced authored mip upload through
`ug_tex_mips`. Those smaller levels decode original compressed bytes again,
bypassing the level-zero repair. Minified maps consequently become transparent
even though a large offscreen map is clear. `../wt-par` has the same mip code
and the same latent defect; the error-string change did not cause it.
The fix carries an explicit opaque-mip property only for a map whose all-zero
level-zero alpha was repaired, and applies it to decoded authored mip levels.
It also covers the world-map repair using the shared texture representation.
The inspected 4201 level-zero texture has mean RGB approximately (45,54,53),
all-zero authored DXT3 alpha, and a white/full-alpha map node and ancestors.
Thus replacing the node tint would not address the fault; opacity must also
reach the authored mip levels used by the player's small viewport.

`fec_sync` explicitly forced the authored car-name node `0xdcc1b` visible
with alpha 255 and replaced its text. r06 has the model logo without that
bottom-centre black text. The same force-visible code exists in `../wt-par`.

## Shop loading and pause

Original world-loading handler `0x6038e0` shows HUD_World_Loading.fng
(`0x7a6434`) for loading state 2 (`0x6038ff–0x60397e`), unless the PC loader
is appropriate/already present. Completion removes the world loader at
`0x6039f5–0x603a10`, and removes PC_Loading through `0x4a9310`.
The port's fixed 1.2-second shop-loader minimum and pulse timing were already
documented as inferred in `ENGAGE.md`; they are not proved original timings.

Chyron package selection at `0x4ac950` chooses Chyron_FE for game mode 3,
otherwise Chyron_IG. Track start requests a caption at `0x4ac9f0`;
`0x4ac880` installs title/artist/album and starts its animation. `0x4db9c0`
starts exit after 7.2 seconds; pending initial delay is four seconds, set by
`0x4a9230` → `0x4ac940`. These are independent of shop loading duration.
Exact original simultaneous-loader/chyron stacking remains unproved by these
paths; preventing overlap is a presentation policy, not a recovered timing fact.

Original shop acceptance calls `0x499470`, which writes its request bool to
`0x836350` at `0x49947c`. ShopEnter starts via `0x49950f`/`0x499519`.
Normal pause dispatch calls `0x499460` at `0x6067d7`; that function returns
the shop-transition byte, and a set byte branches at `0x6067de` to the
handled/no-op return. Transition completion clears it at `0x49957c`,
`0x49958d`, `0x499616`, `0x499628`. Thus normal pause is ignored during
the transition; this path does not skip the scene.

## Scroll dot and arrows

The packages author the dot and both arrows at sample places. The retail captures (`r04-trackselect.png`,
`r06-carselect.png`) show the dot at the far left and no left arrow on the first entry of both pages.
`fet_rail` therefore uses the same rule as the main menu row (`gv_carousel_rail`) for tracks and cars.

## Checked in the game (2026-12-26)

Played on Linux with the profile of a running career: circuit list from Resort Loop to the last entry, drag list
starting at Bayview Bridge, a locked track refuses Continue, dot and arrows at first, middle and last entry of
tracks and cars.
