# M9 — what the airport-flyover NIS bundle actually contains

[Career speech and scene audio](CAREER-SPEECH.md) identifies the external SDATA
streams used by the airport and shop scenes.


Research notes from `tools/nis_dump` (task CI). Read-only tool; nothing here is written into the
game build. Tags: **[observed]** = printed by the tool on retail data, **[inferred]** = my reading
of that evidence, **[unresolved]** = still open, **[refuted]** = a hypothesis I tested and killed —
do not repeat it as a fact.

Corpus: `$OPENUG2_DATA/NIS/*.bun` (42 bundles) plus the sibling `*_EvtTrk.txt` files.
Primary subject: `Scene_CareerNis1_BundleB.bun` (2392 B) — the career-start flyover.

External cross-reference: the only third-party write-up of this container family I found is
`github.com/Octobrimp/NFSU2-3DS`, `docs/formats/bin-archive.md`. It documents the chunk-header
framing only (tag + size, tag 0 = padding, high nibble = container) and says nothing about the
bank or scene payloads, so nothing below is corroborated externally.

## 1. Chunk map [observed]

`Scene_CareerNis1_BundleB.bun`, 3 distinct ids, 5 top-level nodes:

```
  padding: 2 chunks, 176 bytes
  00037030  count=1     bytes=72
  00e34010  count=2     bytes=2096
  80037020  count=1     bytes=80        container
```

Traversal rules are already in `docs/FORMATS.md` and the shared framer `src/asset_chunks.h`
(`asset_chunks_walk`, bounds-checked, visitor returns nonzero to descend). This tool reuses that
framer rather than reimplementing it.

Four payload families exist across the corpus:

| family | ids | what it holds |
|---|---|---|
| 1 | `0x00e34010`, `0x00e34009` | ELF32 relocatable animation banks |
| 2 | `0x80037020` → `0x00037030` (+ `0x00037040` siblings) | scene record |
| 3 | `0xb3300000` | bulk resource blobs, carry `Global\Art\...tpk` paths, `DXT1`, `DRIVER` |
| 4 | `0x80134000/01/08`, `0x80134010`, `0x80134100` | geometry trees (already FORMATS.md) |

[observed] Family 3 and family 4 appear **only** in the `IntroNis*` and `EndingNis*` bundles.
`CareerNis1`, `DemoFlyIn`, `Dyno*`, `Generic*`, `Shop*` are 3 top-level chunks / 2 banks with no
textures and no geometry — the flyover reuses the world and the car asset, it carries nothing new.

## 2. Payload family 1: animation banks [observed]

The chunk payload is a real System V ELF32 relocatable: `class 1`, LSB, `e_machine = 8` (MIPS),
`e_shentsize = 40`, 16-byte symbols, 6 sections. Retail `CareerNis1` bank 0:

```
bank 00000000 tag 00e34010  machine=8  .data=528 B  symbols: bank=1 skeleton=0 bone=0 version=1  rel=18
  bank=bank
  .data 528 B exact-divide-by: 4 8 12 16 24 48
  1/64 leading words are plausible animation f32 magnitudes -> NOT plain f32 (packed / quantised / indexed)
bank 00000500 tag 00e34010  machine=8  .data=304 B  symbols: bank=1 skeleton=0 bone=0 version=1  rel=13
  bank=bank
  .data 304 B exact-divide-by: 4 8 16
  7/64 leading words are plausible animation f32 magnitudes -> NOT plain f32 (packed / quantised / indexed)
summary: banks=2 parsed=2 .data=832 B rels=31 bones=0 skeletons=0
```

Section table, verified byte-for-byte (offsets `sh_offset` and `e_shoff` are measured **from the
ELF header**, not from the chunk payload start; the header itself can sit behind 8 bytes of 0x11
filler):

```
null(0) .data off 0x40 size 528 | .shstrtab off 0x250 size 48 | .strtab off 0x280 size 80
.symtab off 0x2d0 size 64 (4 syms) | .rel.data SHT_REL off 0x310 size 144
.shstrtab = "\0.data\0.shstrtab\0.strtab\0.symtab\0.rel.data\0"
```

[observed] Corpus-wide: 139 top-level bank chunks, 139/139 parse. Every `__AnimationBank:::`
symbol in the corpus is literally `bank` — banks are **not** named after props. Skeleton symbols
elsewhere in the corpus read `Bip02`/`Bip03`/`Bip09`/`Bip11`/`Bip12`/`Bip13`; 2355 `__Bone:::`
symbols exist across the corpus. `CareerNis1`'s two banks have no skeleton/bone symbol at all
(counts are 0 above), only `bank` and the `__EAGL_TOOLLIB_VERSION:::` marker.

**Caveat on `--strings`:** the tool resolves symbol names with `cstr`, which refuses a run that is
unterminated at the region edge. Bank 0's `.strtab` starts with a lone NUL and the section is
recorded as size 80, so the tool prints `bank=1` but `skeleton=0 bone=0`. I confirmed by hand that
the symbol *table* and section table are sound; I did **not** confirm the name-resolution path
against retail data (my own fixture disagreed with the tool here — see §5). The `bank=1` count is
trusted because it comes from a name the tool did resolve.

[unresolved] `.data` layout. [refuted] all four shapes I tested: (a) stride-12 `[f32 t,x,y,z]`
keyframes; (b) `[fmt|payload<<16][sub|tag<<16][0x00141411]` record runs (0 of 199 banks);
(c) `[u16 0x33xx][u32 len][body]` runs inside `0xb3300000` — this "pattern" was an artefact of my
own probe matching any u16 with high byte 0x33 and mixing offset frames; (d) 24-byte 4-char-coded
records. `.data` divides exactly by 4/8/12/16/24 and only 1/64 (bank 0), 7/64 (bank 1) leading
words are plausible animation magnitudes, so keys are **not** plain f32. Every prop object name in
the corpus ends `_q` (quantised) or `_t`, which is my one [inferred] lead: quantised or indexed
keys. Decoding is out of scope for this task.

## 3. Payload family 2: the scene record [observed]

Fixed-offset layout, validated over all 12 scene leaves in the corpus:

```
+0x00 u32  name hash
+0x04 char[] internal name (NUL)
+0x18 u32  small per-scene int
+0x20 u32  == 1
+0x24 u32  == 1        (6 and 4 in IntroNis20/28)
+0x28 u32  frames
+0x2c u32  second/shorter frame count, or 0
+0x30 u32  mirrors +0x28     <- the cross-check that pins these offsets
+0x34 char[] display label (NUL)
```

Career-start flyover:

```
scene 00000910  id=CareerNis1  frames=405 (alt 405)  w18=4  one2=1  label=Career Start NIS   (0x00037040 siblings=0)
```

[observed] `0x00037040` sibling count for this bundle is 0, and the walker counts 1 corpus-wide
(in `IntroNis20`) — **not** the 410 that an earlier probe of mine reported. That 410 came from a
probe bug and must not be repeated. 12 scene leaves exist in the corpus.

[unresolved] frame rate. 405 frames against `Scene_CareerNis1_EvtTrk.txt` event times reaching
270 s cannot be reconciled without knowing fps (405 frames at 20 fps is 20 s, not 270 s), so the
`+0x28/+0x2c` pair is recorded as a frame count and a second count, not as a duration.

## 4. Camera track and audio cues — negative results [observed]

The brief asks for camera keyframes as a table and for the `nisaudio` stream name. For this bundle
both have a documented **negative** answer.

[observed] `CareerNis1` contains **zero** occurrences of `Camera`, `camera`, `Cam`, `LookAt`,
`nisaudio`, `AUDIO`, `Stream`. Its complete printable-string inventory is: the three spotlight part
names, `ZPM_Car1_q`/`ZPM_Car1_t`, the ELF section names, the two `__…:::` symbols, and
`L\`m4CareerNis1` / `Career Start NIS`. Nothing names a camera track and nothing names an audio
stream.

[observed] The coordinate sweep (`--near 1695.2,-883.6,53.5 --radius <r>`, the spawn from the
brief) returns **0 hits** — no literal float triple in the bundle lies near the airport. Combined
with §2 (keys are not plain f32) this is consistent: the flyover is animation-bank driven and
quantised, so there is no readable position table to print as a keyframe list.

[unresolved] These observations do not locate the flyover camera. The two banks name spotlight
and car channels; the event file has two animation-position cues, not camera coordinates. A
compressed or hashed track elsewhere, or runtime camera logic, remains possible. The bank's
`.data` is still undecoded, so the absence of a readable position table is not proof that no
camera data is encoded there.

## 5. Tool state

`make nis-dump` — **0 warnings** under `-O2 -std=c99 -Wall -Wextra -Wno-unused-function -Isrc`.

`./build/nis_dump --selftest` — **0 failures** after correcting the fixture's symbol-name
indices and writing the oversized section length into the actual section header. The earlier
fixture failures did not verify either symbol resolution or section bounds. The real-data bank
names and camera question still require separate verification.

Dump excerpt: `reports/parity/ci/final-dump.txt`; build log: `reports/parity/ci/make-nis-dump.log`.

## 6. Animation bank decode (2026-12-08) [observed]

Supersedes the [unresolved] `.data` layout in §2. Addresses are speed2.exe VAs (code = file + 0x400ff8).

- Bank symbol `__AnimationBank:::bank`: +0x04 u32 count (read 0x434887), +0x10 → anim offsets[count], +0x14 → name offsets[count] (names hashed by 0x43db50, compared at 0x434890). `.rel.data` entries are R_MIPS_32: *P = S + A, S = the symbol value for symbols defined in `.data`.
- Compound anim, type 0x0f (factory 0x6e2c90, eval 0x6e6820): +4 attribute table, +8 u16 child count (1), +0xa u16 length in keys, +0xc child offset.
- Delta channels, type 0x0a vec3 (eval 0x6e4950) and 0x0b quaternion (eval 0x6e4c50): +4 quant block, +8 u16 key count, +0xa u16 dof[]. Quant block (decoder 0x6efa20): u16 ncomp, u8 bits (16/8/4), pad, ncomp × {f32 dmin, f32 dscale, f32 init}, then (keys − 1) × ncomp codes. Key 0 = init; key k+1 = key k + dmin + dscale × code[k] (0x6efaf7–0x6efb71). Between keys the value is linear in t, quaternions included, with no renormalisation (0x6efe40).
- NIS car: `ZPM_Car<i>_t` and `_q` are attached at 0x43adb7/0x43adc1 with player rate 0.5 (0x43ada8), so key time = scene frame / 2. Check: 2 × (keys − 1) = frames for ShopEnter1 (140), ShopExit1 (120) and DynoExit (180).
- ShopEnter1 car (local, z up, forward +x): frame 0 (1.969, −5.232) yaw 151.1°, still until frame 40, frame 140 (0.934, 6.155) yaw 76.7°. ShopExit1 ends at (0.038, −4.779) yaw −90.6°.
- ShopEnter1 camera: InGameFreeRoam.bun group hash 0xe39ff628, one track, two keys in space 3 (shop-local), lens 60 → 24.
- OpenUG2 roots the shop scene at the shop marker as retail does (section 7).
- Implementation: src/nis_anim.c, test tools/nis_anim_test.c (decodes the installed bundles; values above).

## 7. ShopEnter1 world placement

Code addresses are retail VAs from speed2-mem-mainmenu.local.bin.
Asset addresses are file offsets.

**[observed] The career shop name hash selects the track-position marker.**
The shop dialog branch at 0x4996f1 reaches 0x499737 and then 0x499470.
At 0x4994e0 it passes the selected shop record's +0x38 to 0x430570,
which saves the hash at 0x827edc and sets the entry byte at 0x827ed8.
The 0x34A12 CC_CAR_LOT_1 record in GLOBAL/GLOBALB.BUN starts at 0x763bb4.
Its name hash is 0xec17e618 at 0x763bec and its zone hash is 0xffcc6a4b
at 0x763bf0. The entry value comes from the name hash.

- 0x49950f calls 0x437270 with the entry request armed. The selector at
  0x436880 dispatches index 4 to 0x437004. The shop-entry predicate at
  0x431fb0–0x431fec uses the entry byte, track ID 0x0fa0 and table flags.
  GLOBAL/InGameCommon.bun has the 0x37070 payload at 0x178ea0 and the
  ShopEnter1 row at 0x1791fc (hash 0xe39ff628, bytes 00 40 01 00).
  The next row at 0x179204 is ShopExit1 (hash 0x25f2e1c4, bytes
  00 40 02 00). 0x437370 queues the selected bundle and 0x43bb7a
  starts it through 0x43b8e0 → 0x43b240 → 0x43b000.
- The 0x37030 payload in NIS/Scene_ShopEnter1_BundleB.bun starts at
  0x0f10. Its +0x18 is 3 (file 0x0f28). The loader points the scene
  wrapper's +0x10 at the payload (0x4377ba–0x4377c1). Type 3 takes
  0x43b02d–0x43b045, calling 0x431990 with trailing arguments (0, 1, 1).
  This selects 0x431930 with the entry selector set. It uses the hash
  at 0x827edc unless the override at 0x865020 is nonzero. The marker
  lookup at 0x5d8620 → 0x5d85d0 picks the first match by marker +0x08,
  also matching +0x24 when a track filter is supplied. 0x5d8474–0x5d84b8
  registers the 48-byte records from 0x34146.

**[observed] Type-3 transform.** 0x431961–0x43197c reads marker X/Y at
+0x10/+0x14 and subtracts 0x4000 from the u16 heading at +0x20.
0x431ae1 adds 0x4000 back. Z starts at zero (0x4319e7) and is replaced
by the return from 0x5e7e70 → 0x5e72e0 with (X,Y,0) and three null
optional arguments (0x431a5b–0x431a7d). 0x431ab5 builds translation,
0x431ae9 builds yaw, and 0x431d7c writes the composition.
0x43b0b7, 0x43b0c8 and 0x43b0f3 store rotation, translation and the
combined matrix at instance +0x60, +0xa0 and +0xe0. 0x434f20 binds the
skeleton during car setup (0x43adb2). The car path's local matrix is
composed with the instance rotation and translation at
0x430a03–0x430a3b. The player-car Z read at 0x430a40 occurs downstream.

    world = Rz(yaw) * local + T
    yaw   = marker.heading_u16 * (2*pi / 65536)
    T     = (marker.x, marker.y, height_query(marker.x, marker.y, 0))
    Rz    = [ cos(yaw)  -sin(yaw)   0 ]
            [ sin(yaw)   cos(yaw)   0 ]
            [    0          0       1 ]

This is column-vector notation for the retail row-vector matrix at
0x5bacb2–0x5bacea. Positive yaw takes +X toward +Y about +Z. The
unsigned angle scale is at 0x784240 (used by 0x43c2b0), and 0x43c370
adds 0x4000 for cosine.

**CC_CAR_LOT_1.** TRACKS/ROUTESL4RA/TrackPosMarkersFreeRoam.bin record
at file 0x70 has hash 0xec17e618, X = −719.997314, Y = −876.375732,
stored Z = 17.689882 and raw heading 0xc0c8 (271.098633°, equivalent
to −88.901367°). The root translation is
(−719.997314, −876.375732, height_query(−719.997314, −876.375732, 0)).
The height query supplies the third coordinate (0x431a78–0x431a7d).

**Height query reference (speed2.nocd12.exe, 0x5e72e0).** The query's
reference height is input Z + 1.0 (0x5e734f, constant 0x784250). Its
fast-plane prepass (list count +0x2bc, entries +0x2c0) accepts a plane
height h only when 0 <= ref − h < 4.0 (0x5e73ad–0x5e73c9, constant
0x7844f8). Otherwise it falls through to the collision grid walk from
0x5e7405. **[observed]** The ShopEnter1 keys are local to the floor:
ZPM_Car1 Z is 0 at every key and the low camera shots sit 0.3–0.7 above
the root. The root must therefore be the lot floor, not 0. The grid walk (0x5e74f0–0x5e784a) runs
two passes starting from best = −99999 (0xc7c34f80). Pass 1 keeps the
highest plane with h ≤ ref and stops once ref − best < 4. If pass 1
finds nothing, pass 2 sets the limit to FLT_MAX (0x5e766b) and keeps the
highest plane. With input Z 0, a floor at 17.7 is therefore the highest
surface at that XY. OpenUG2 `nis_root_ground` (src/main.c) applies the
same two passes, with the stored marker Z standing in only when no
surface exists.

**Confidence.** High for the normal shop-entry marker lookup, XY, yaw and
root-height calculation from the static call chain. The numeric root Z
with the location streamed is **[unresolved]**. The query can return
the input Z with no geometry (0x5e7301–0x5e734c). The downstream
application of the space-3 camera keys and the conditions that set
the marker override at 0x865020 remain **[unresolved]**.

## 8. Shop door and car audio

Code addresses are retail VAs from `speed2-mem-mainmenu.local.bin`.
BUN addresses are file offsets. The NIS anchor for `CC_CAR_LOT_1` is near
(−719.997, −876.376), yaw 271.10°. The marker name hash is `0xec17e618`
and the shop zone hash is `0xffcc6a4b`.

**Dispatch.** The 28-byte event parser at `0x432d00` stores the frame at
+4. `WORLD_MESSAGE` is event 12 and `DOOR_POSITION` is subtype 1
(`0x430d00`, parse branch `0x432e36`). The target and duration go at
+0x14 and +0x18. The dispatcher compares event frames in seconds using
1/30 at `0x43960f` and calls `0x4392e0` for due events. Subtype 1 at
`0x43952b` sends the float pair via `0x438e30` as
`WAM_NIS_DOOR_CONTROL_MSG` (string `0x786560`, hash initialized at
`0x77ab20` into `0x827f40`). `0x438cc1–0x438d69` matches the loaded
world-animation group's zone fields at +0x20/+0x24 to the shop zone
(`0x827ed4`, saved at `0x4994fc`, override `0x865024)). Its receiver
`0x435720` passes the pair to `0x435660` for the group's animators.
Subtype 2 uses the separate generic world-animation message.

**World binding.** `TRACKS/L4RA.BUN` chunk `0x37090` at `0x56000`
binds group `0xb8a18038` to zone `0xffcc6a4b` in both zone fields
(`0x56030`, `0x56034`). Its placement matrix starts at `0x56050`.
The loader enters at `0x43a460`. Group `0x37110` is at `0x59f80`.
Node records `0x37080` at `0x59d00` through `0x59f00` bind the
`ANM_DOORANIM_RB_00` root and four children by parent and model hash.
`0x438a31–0x438a92` attaches channels by name and `0x435a09–0x435a3f`
evaluates and places the world pose.

| Object in `STREAML4RA.BUN` | Section / placement row | Placement offset | Model hash |
| --- | --- | --- | --- |
| `ANM_DoorAnim_RB_00` | 516 / 65 | `0x3fe4f20` | `0xc1035785` |
| `XO_DoorPieceA_1a_RB_00` | 515 / 155 | `0x3fafa20` | `0x10246183` |
| `XO_DoorPieceB_1a_RB_00` | 515 / 156 | `0x3fafa60` | `0x142ef2a4` |
| `XO_DoorPieceC_1a_RB_00` | 515 / 157 | `0x3fafaa0` | `0x183983c5` |
| `XO_DoorPieceD_1a_RB_00` | 515 / 162 | `0x3fafbe0` | `0x1c4414e6` |

The four closed panel origins share the marker XY and have Z values
23.673, 22.179, 20.685 and 19.191. The controller root is at
(−711.985, −873.060, 17.689), with the same yaw. Other shop placements
can reuse the group, so bind the instance by zone and placement.

**Motion.** The 91-key panel banks are at `L4RA.BUN` ELF offsets
`0x58510` (B), `0x58b10` (A), `0x59110` (C), and `0x59710` (D).
Each panel folds about local X by about −90° and travels along local +Y
and +Z. Local +Y is nearly world +X at the car lot. Decoded pivot travel
from key 0 to key 90, in track units and in A/B/C/D order:

| Panel | Local ΔY | Local ΔZ |
| --- | ---: | ---: |
| A | 8.74 | 0.02 |
| B | 7.25 | 1.52 |
| C | 5.75 | 3.01 |
| D | 4.26 | 4.51 |

The rotation is staggered, reaching the folded pose around keys
20/40/55/70. Translation comes from two active DOFs in the type `0x15`
child, with local X from the bind pose. The decoder at `0x6e78f0` and
`0x6e7a80` reads component quantizers and 8-key blocks (two u16
anchors, then seven pairs of u8 deltas). For each component record
`{base, range, bias_u16, span_u16}`, the anchor is
`base + range*anchor/65535` (no factor 2: the quantiser setup at
`0x6e7967–0x6e798c` multiplies range by 1/65535 only) and each step adds
`range*(2*bias/65535 - 1) + 2*range*span*code/(65535*255)`.
Translation lerps between keys (`0x6e8064–0x6e807a`,
`0x6e8122–0x6e8139`). Rotation uses the type `0x0b` quaternion
channel and componentwise interpolation (`0x6e4c50`, `0x6efe40`).

`0x435660` snaps to the closed or open endpoint when duration is
effectively zero (epsilon 1e−6), setting the endpoint state with the
playhead. For a timed event it sets play mode and rate `clip_length /
duration_frames` at `0x4356fb–0x435709`. The update at `0x435140`
advances in key time using elapsed seconds × 30 × rate, with direction
and endpoint behavior controlled by the player's state and flags. The
timed branch does not use the target float to compute a blend. The
tracks request closed at entry frame 0, opening at frame 21 over 140,
open at exit frame 0, and closing at frame 40 over 70. The exact
runtime direction/endpoint flag transition on shop exit remains to be
verified. `0x4358b4` is a separate reverse-flag writer for
`WAM_FWD_REV_TRACK_CONTROL_MSG`.

**Car audio.** `CAR_AUDIO_PATTERN <car-slot> <pattern-id> <param>` is
event 13. The parser reads int, int, float at `0x432e8c–0x432eb4`.
`0x43954e–0x43958b` resolves the one-based NIS car slot through the
scene car table and sends command 7 to the car's audio object at +0x968.
The float is truncated to an integer by `0x75bed4`. Command 7 at
`0x45959b` latches the pattern ID and stores that integer as a float
at audio object +0xc8. The pattern consumer at `0x46fa79–0x46fc25`
uses the ID to select an engine-control curve. ID 3 selects 26 rows
at `0x7f0238` and ID 4 selects 30 rows at `0x7f02a8`. The update
steps one 4-byte row per four updates and unpacks the row's u16 and u8
values at `0x46fd07–0x46fd95`. Entry starts ID 3 on car 1 at frame 35
and exit starts ID 4 on car 1 at frame 0. Both pass 1.0, which arrives
as 1. The curve-selection path reads the ID. The downstream meaning
of +0xc8 for pattern playback is unresolved.

**Implementation plan**

1. On the shop-drive branch, add event-track parsing alongside
   `nis_car_path_load()` in `src/nis_anim.c`. In `src/main.c`, dispatch
   frame-zero events at the shop NIS start and consume all crossed events
   from the same clock as `nis_car_path_sample()` and
   `nis_scene_camera_sample()` (30 authored frames/s, 60 host ticks/s).
   Keep the animator's state in the resident world so a camera cut does
   not discard a timed command.
2. In `src/world_instance.c`, extend `world_instance_build_for_event()`
   and `winst_build_visit()` to retain animated placement IDs, parent
   transforms and model keys using the installed `0x37090`, `0x37110`
   and `0x37080` records. Reuse animation-bank relocation and quaternion
   decoding and add the `0x15` translation decoder. Evaluate all four
   poses from the same group playhead, compose with the authored root
   matrix and update the moving meshes via the dynamic path in
   `src/render.c:render_world_prop_updates()`. Resolve the retail
   direction flags before finalizing exit playback.
3. In `src/audio.c`, feed the NIS car's selected RPM/load curve into
   the existing engine synthesis, with the current car's installed
   engine data. Confirm the pattern parameter consumer and obtain the
   pattern rows through the installed data path before wiring playback.

**Standalone door pose.** The car-lot placement at `0x56050` and the
static root bind at `0x59d40` form the parent transform. The panel bind
matrices at `0x59dc0`, `0x59e40`, `0x59ec0` and `0x59f40`
supply the inactive X component. The four named channel banks animate
the children of that root. For closed world vertices, the sampler
returns the sampled world panel matrix multiplied by the inverse of
the key-zero world panel matrix.

`door_open_to_key(open01)` maps normalized clip progress linearly to
`open01 * 90`. The travel and fold follow the authored keys. The
constant-rate playhead at `0x435140` supports this mapping for clip
progress. The timed event's target float has the behavior described above.

## 9. Shop NIS engine patterns

[observed] ShopEnter1 sends event 13 with pattern 3 and parameter 1 at
frame 35. ShopExit1 sends pattern 4 and parameter 1 at frame 0. The NIS
clock is 30 scene frames/s (0x43794c–0x437971). The entry cue is at
35/30 s and the exit cue is immediate.

- Command 7 stores the pattern ID at +0xc4, sets the pending byte at
  +0xc0 and converts the unsigned parameter to float at +0xc8
  (0x45959b–0x4595c4). The updater consumes the pending byte and ID
  through its +0x68 pointer (0x46fa79–0x46fa95). At 0x46ff43 it instead
  reads the updater's own +0xc8 and writes that integer to the linked
  object's +0x50. The normal driving path copies the drivetrain gear
  there (0x484d00–0x484d12, 0x484e63–0x484e69). At 0x47007b–0x470085
  that integer is passed to the per-gear RPM lookup (0x5ecd4e–0x5ecd59).
  No read of the command object's float +0xc8 occurs in the pattern
  consumer. Its downstream purpose outside this path is unresolved.
- Each four-byte knot has little-endian u16 RPM at +0 and u8 throttle
  percent at +2. The byte at +3 is zero in both tables and the unpacker
  skips it (0x46fd44–0x46fda6). 0x46fdab–0x46fde1 evaluates both
  channels linearly via 0x4599e0. The outputs at 0x46fed1–0x46ff57 go
  to the linked object's RPM +0x48 and throttle +0x44/+0x54. Throttle is
  clamped to 0–100 and compared with 30 for the load flag
  (0x46fe99–0x46fee5). OpenUG2 maps the continuous percentage to the
  existing engine load crossfade.
- 0x46fd07–0x46fd38 advances a counter once per car-audio update, with
  four updates per knot interval. The event update publishes phase 1/4.
  The audio service gates on elapsed wall time greater than 15 ms
  (0x483bc9–0x483bee, millisecond conversion at 0x43bdaa and 0x43e60c).
  Its manager dispatch at 0x483d1d reaches 0x463bd0 through 0x463f51
  (table 0x78a418, installed at 0x48571f–0x48572b). The car update
  dispatch at 0x463c15 reaches the curve via 0x47c593 (table 0x78a030).
  At 60 Hz service this gives 15 intervals/s. The retail walker counts
  service calls, so missed updates stretch playback. The OpenUG2 entry
  point takes elapsed audio ticks for the host's fixed 60 Hz scene clock.
- The counts at 0x46fad7 and 0x46faf0 are interval counts. Each has one
  additional endpoint read as lookahead. On update 104 or 120 (one-based),
  the updater switches from state 3 to state 1, republishes the previous
  sample, and never reaches the final endpoint. Starting on the following
  update, it subtracts 500 RPM and 15 throttle points per update
  (0x46fcde–0x46fd02), settling at 1000 RPM and zero load. The RPM floor
  is at 0x46fe57/0x46feeb. The upper-limit branch at 0x46fe68 reads a
  different stack slot than the RPM saved at 0x46fe4e. OpenUG2 uses the
  interpolated RPM with the observed floor.

[data] Retail data VAs below use file offset + 0x400fe8. Pairs are
(RPM, throttle percent), in order, including the lookahead knot.

Pattern 3 at `0x7f0238`

```text
(1043,30) (2001,100) (3655,100) (4835,100) (4770,100) (4414,100)
(4190,100) (4109,100) (4168,100) (4376,100) (4737,100) (5253,100)
(5823,100) (6056,40) (5799,0) (5503,0) (5208,0) (4915,0)
(4628,0) (4347,0) (4069,0) (3795,0) (3527,0) (3262,0)
(3002,0) (2746,0) (2494,0)
```

Pattern 4 at `0x7f02a8`

```text
(3682,48) (3711,48) (3746,49) (3782,49) (3819,49) (3845,45)
(3833,40) (3805,39) (3776,39) (3711,26) (3557,16) (3364,5)
(3107,0) (2850,0) (2600,0) (2357,0) (2117,0) (1989,27)
(2019,42) (2059,42) (2099,42) (2140,42) (2179,23) (2217,23)
(2114,0) (1874,0) (1634,0) (1394,0) (1154,0) (1001,0)
(1000,0)
```
