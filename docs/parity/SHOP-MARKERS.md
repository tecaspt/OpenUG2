# Shop markers

The beams, icon, ring and smoke in front of a shop in career free roam.
Addresses refer to the unpacked `speed2.nocd12.exe` image; they are static
observations. "Unproven" marks what no trace or address settles.

## Which shops show a marker

One rule covers beams and particles: a scenery group must be active. Retail
picks it at load and session start (`0x578200`-`0x57823a`):

| State | Active group | Beam, spotlight and post rows in L4RA |
|---|---|---|
| any race, or not career mode | none | 0 |
| career, stage 1 or later | `FREE_ROAM` | 54 |
| career, stage 0, no car owned | `FREE_ROAM_STAGE0A` | 2 (one car lot) |
| career, stage 0, a car owned | `FREE_ROAM_STAGE0` | 5 (that lot and the garage) |

- The race test is `0x89e7b0`, career mode is `0x850078` = 1, the stage is
  `0x862838`. The path has no test for a shop being discovered, unlocked or for
  the time of day.
- "A car owned" is byte `0x86347d` (career object `0x85ad40` + `0x873d`). The
  career reset clears it (`0x532923`). It is set together with the id of the
  current car (+`0x8740`) when a career car is added (`0x54154e`, called from
  `0x4ee111`) and when one is selected (`0x500bd4`, from `0x4e00e7`). It is
  saved and loaded with the career (`0x5145fb`, `0x5292ff`). Its readers use the
  current car when it is set and the prologue car when it is not (`0x4df1d7`).
  That the caller `0x4ee111` is the car lot's purchase is inferred.
- No row of the three groups belongs to any other group.

Port: `career_marker_group` (`src/career_closures.h`) chooses the group,
separately from the closures, and `wg_selection_open` (`src/world_scenery.h`)
shows its rows. Behind a menu the group stays as it is. Buying the first car
changes only the group, so the city is rebuilt in the background once the player
is back on the road [host choice: retail changes it at the next load].

`make career-closures-test` checks the rows of each state and that the closures
do not change with the group.

## Where the effects are stored

- Placements: chunk `0x35020` of the STREAM bundle, `0xd0`-byte records.
  Definitions: chunk `0x35021` of the region's L4R bundle, `0x220`-byte records.
  Both start with a 16-byte header at the next 16-byte file offset: version at
  +8 (6 and 4; other versions are ignored, `0x491db7`, `0x491d7b`), count at +12.
- A placement names its definition by hash (+`0x0c`) and its scenery group by
  hash (+`0x2c`, test `0x492e61`-`0x492e75`), and has a matrix at +`0x40`.
- Each site has four parts: icon, ring, SmokeA (from the lamp) and SmokeB (from
  the ring). L4RA has 23 sites; L4RD has some, the other regions none.
- The fields of a definition, with their offsets, are listed at `ShopFxDef` in
  `src/shop_markers.h`.

Port: `shop_markers_read` runs with the city load when a marker group is active.
The name match and the chunk walk started from upstream OpenUG2 `93a1aa2a`.
`make shop-markers-test` checks the reader on made-up records and, with game
data, the site counts of each group.

## How the particles move

Emitter `0x491e50`, update `0x492f90`, port `src/shop_fx.h`.

- An emitter runs while its group is active and the camera is nearer than
  +`0x80`, measured in 3D. There is no fade: outside it stops, and its live
  particles finish.
- The first particle comes at once, then one every 1 / rate seconds, at most 240
  a second. Rate, life and speed vary downwards from the stored value.
- Start point: a box in the placement's axes. Direction: the placement's z axis
  turned by up to half the cone angle about each axis, or, with +`0x18` = 1,
  outward to any side (SmokeB).
- Each velocity component is slowed by drag times its square; +`0x84` pulls down.
  There is no ground test.
- Colour, size and rotation are cubics in the used-up part of the life. The four
  stored keys are met at key time / 3.
- With the particle option off (`0x870cec`, test `0x492b83`) only definitions
  with +`0x21` = 0 stop.

Choices of the port: lives and velocities are floats (retail: 1/1024 s ticks and
a packed direction), a step covers at most 0.1 s, the random sequence of an
emitter starts from its index, and an emitter holds 48 particles. SmokeA's
velocity inheritance (+`0x54`) is not read; the placements do not move.

`make shop-markers-test` checks steady counts, both drags, the cone, the outward
mode, both stops, repeatability, and with game data the curves against the keys.

## How they are drawn

Renderer `0x48bdf0`, port `shop_fx_sprite` (rules), `render_sprites` (quads, from
upstream OpenUG2 `93a1aa2a`) and `src/shop_marker_draw.h` (textures, one call per
frame).

- Icon and smoke face the camera; the ring lies flat in world XY. Billboards come
  first, flat quads after them.
- Retail's PC billboards ignore the stored rotation (`0x5c0e10` never reads it),
  so only the ring turns.
- A billboard with alpha 20 or less is skipped (`0x5bb45b`); a flat quad is not.
- A particle is at most 512 pixels wide unless +`0x8c` gives less.
- The pixel shader doubles rgb and leaves alpha. It has no fog.
- Ring and icon textures blend additively, smoke normally. Icons are in GLOBALB,
  ring and smoke in InGameCommon.

Choices of the port:

- In a frame wider than 1280 the 512-pixel limit scales with the width, so the
  icon keeps the share of the picture that it has at 1280.
- Particles that share a texture are drawn together: additive billboards, then
  smoke, then the flat quads. Retail goes site by site.

Unproven:

- The effect slot (`0x86eb5c`) and with it the depth state. The port tests depth
  and does not write it.
- How far retail draws the beam meshes. They follow the ordinary scenery path.
- The view scale behind the 512-pixel limit in retail's main view.

The orange sign that the port drew at shops is gone. Race starts keep theirs.

## Option and cost

"Particle System" in the graphics options is retail's particle option: off, the
smoke stops and ring and icon stay. One icon and one ring definition of the body
shops (`_02`) are not marked to stay, so at those sites they stop too.

Measured on a Raspberry Pi 5 (V3D) at 1280x720, parked in the ring of a body
shop, median of 700 frames, two runs each:

| | Frame | Draws |
|---|---|---|
| no particles | 144.3 and 144.4 ms | 7771 |
| particles | 154.1 and 154.2 ms | 7774 |
| particles, option off (one run, 400 frames) | 145.2 ms | 7773 |

Moving the particles and building the quads takes 0.02 ms of it; the rest is the
smoke's fill. Reading the records takes 5 ms at each city load. Not measured on
an iPad.
