# Scenery visibility

Which placed scenery each view draws. Implementation: `src/scenery_cull.h` (rule), `src/world_instance.c` (reads the
data), `src/world_resident.c` (`world_resident_scenery`, bits per batch), `src/main.c` (`scenery_cull_eye`).

## Original rule (executable 1.2)
Every placement is tested per view (0x5d6570), before its box is tested against the frustum:
1. **Section list.** The zone polygon holding the camera (chunk 0x34152) names a 0x34153 record (stride 0xa4: id i16 +8,
   count i32 +0x10, i16 section ids +0x14). Only these sections, plus 2600-2699, are drawn (0x5e96b0, 0x5e9724). The zone
   lookup (0x5e00d0) tries the most recent zone first; on a miss it accepts a polygon within 0.1 m (0x784358). Outside
   all zones the sections with id % 100 < 10 are drawn.
2. **Hidden cells.** i32 +0x1c of the placement (chunk 0x34103) is a row of chunk 0x34106: 128 bytes, one bit per 32 m
   cell of the camera, index (y >> 5 & 31) * 32 + (x >> 5 & 31), positions truncated toward zero. A set bit skips the
   piece in every view. Cells listed in `TRACKS/PrecullerBooBooScript.hoo` (0x5db110) ignore these bits.
3. **Flags**, u16 +0x1a (0x5d65bc, masks built in 0x4888a0): 0x02 not in the main view; 0x40 required by the reflection,
   mirror and cube views; 0x20 also required by the mirror; 0x04 / 0x08 depend on the race direction; 0x10 is a
   switched-off scenery group.
4. **Model.** The off-screen views draw the third model of a type; pieces with flag 0x400 (roads) use the second, and the
   road reflection leaves those out (0x5d6b8b). No such model: not drawn.
5. **Size.** At least 17 pixels in the main view and 32 in the others (0x5d64d0).

**Skyline.** There is no separate pass. The skyline cards (`PAN_*`, for example sections 594 to 599, 797, 799 and 1599)
are ordinary listed scenery: main view, city shaders, depth write and test on, fog on. A zone lists a card in place of
the real district behind it. The main view reaches 15,000 m (0x5c7f0a), so no card is cut off.

**World animations** (searchlights, doors, trains, planes, crane arms) carry flag 0x10 and belong to no scenery group.
In 82 captured frames from 26 zones they are the only pieces drawn from unlisted sections, apart from the event barriers
a race switches on. They appear in the main view from any zone and in none of the other views. The code that draws them
was not found (0x433583, 0x5eaea9, 0x60f880 and 0x61d050 are other effects).

So the original does leave out pieces that would be in view: distant towers, the ground at the end of a road seen from
an elevated one, or a tower whose window layer belongs to another, listed section.

## OpenUG2
- 1 to 4 are evaluated per placement from the user's files. Our batches merge placements, so each batch keeps the index
  range of every piece and a view draws only the runs it may see (`render_draw_batch_view`). Deciding per batch instead
  drew parts of hidden buildings. A mesh kept by `world_dedup` stands for the placements of all dropped copies.
- Doors, loose props and meshes without a known placement are always drawn.
- The bits are recomputed when the camera's zone or 32 m cell, the resident world or the allowed views change, without
  allocation: 0.2 to 0.7 ms on a Raspberry Pi for 9,000 batches in 59,000 ranges. The main view and the road reflection
  share the main camera; the mirror and the car cube use their own eye.
- Free camera and `--world-cull-off` show everything. So does a camera outside all zones, where the original would draw
  fewer sections.
- `OPENUG2_SCENERY_CULL` = `off`, `reflection`, `offscreen` (reflection, mirror, cube; the default outside L4RA), `all` (also the
  main view) or `keep` (`all` plus the rule below). `OPENUG2_SCENERY_LOG` prints every recomputation.
- With the main view culled, listed skyline cards draw with the city and the far plane is 15,000 m. Otherwise the
  separate vista pass of `--tier full` is used as before.
- `keep` is ours, not the original's: where a zone lists a window sheet (`XB_*Window*`) but no body at the same place,
  the bodies are drawn in the main view.

## Evidence for the main view
Places compared with a retail playthrough video (city, outrun, circuits), found by matching our pictures against it:

| Case | Retail | Our `all` |
| --- | --- | --- |
| On-ramp in City Core, towers of card 1599 behind the tunnel mouth | shown | same; `offscreen` leaves them out |
| Same place, teal tower top behind the red hall | hidden | same; `offscreen` draws it |
| Highway towards Beacon Hill (3 spots), bright hotel tower | hidden | same; `offscreen` draws it |
| Highway past the stadium (3 spots), tree line and signs behind the wall | hidden | same; `offscreen` draws them |
| Street at the stadium (1 spot), extra tower and beams | hidden | same |
| Six more spots (highway, stadium, South Market gate) | no clear difference between the settings | same |
| Zone 706, southbound road beside the tunnel: lit windows without their tower | unproven | windows float; `keep` draws the tower |
| Beacon Hill waterfront, low freeway block of card 797 in front of the skyline | unproven | drawn, as listed |
| L4RC track, zone 310: power plant, chimney and towers (sections 306, 307) on the horizon | unproven, on a raced road | hidden in this zone only; the neighbouring zones list 306 |
| L4RC, structure overhead (sections 313, 333; zone 305) | unproven, 37 m from any race path | hidden |
| Coal Harbor, two poses at water level under the bridge | unproven, not a road | far shore replaced by its card |
| Event 4021 intro, highway behind the start | not compared | card 797 fills the gap |

The floating windows are in the data: the sheet is in section 712, which zone 706 lists, and the tower in 1502 and 1528,
which it does not. 30 of the 255 L4RA zones have such sheets, 41 in all.

Road poses every 40 to 60 m along the race paths, both directions (L4RA 3,286, L4RB 100, L4RC 326): the worst losses are
distant towers and ridges; no road or ground is missing in the pictures of the worst poses. L4RF and L4RG were only checked at random poses.

Default: `keep` in the free roam city (L4RA), where all the video evidence is, and `offscreen` in the race regions until
their open cases are settled. `OPENUG2_SCENERY_CULL` overrides both.

Known differences: the size test is not ported (offline estimate: it removes almost nothing after 1 and 2); we always
draw the first model, also off screen; flags 0x04 / 0x08 are not applied (a few start and finish line pieces); flag 0x10
is ignored because the loader already selects the scenery groups (`world_scenery.h`).

Road Reflection level 1 puts no scenery in the target (0x5cab54): see ROAD-REFLECTION.md.

## Cost (Raspberry Pi, 1280x720, parked; draw calls and median frame time)
| Spot | `off` | `offscreen` | `all` | `keep` (default in L4RA) |
| --- | --- | --- | --- | --- |
| CC_BODYSHOP_1 | 7774, 144.0 ms | 4628, 135.6 ms | 1169, 89.5 ms | 1169, 89.5 ms |
| City Core South | 4993, 91.3 ms | 3170, 75.1 ms | 1034, 45.4 ms | not measured |
| Airport start (previous version) | 827, 36.9 ms | 646, 35.9 ms | 679, 33.2 ms | not measured |

One recomputation takes about 0.5 ms. Where no zone lists a sheet alone, `keep` draws exactly what `all` draws; at the
floating windows it adds 2 world draws to 243.
