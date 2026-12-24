# Road reflection (retail max settings)

Sources: SPEED2.trace frame index idx2 (frames 2005, 2200, 2600, 3000), shader
bytecode idx2/ps_*.bin / vs_*.bin decoded by hand from the SM1 tokens, and
speed2.nocd12.exe. Call numbers are frame 2600 unless noted.

## Retail pipeline

1. Setting `g_RoadReflectionEnable` (string 0x7a3804, value 0x870cd4, 0..3).
2. Targets, 0x5ba060: two 320x240 A8R8G8B8 render-target textures, A = 0x870894
   (surface 0x870890; trace texture 2218624, created at call 5622) and B = 0x87089c
   (surface 0x870898; trace 2219520, call 5625, only created when the level is 3), plus
   a 320x240 depth surface 0x8708a0. View 5's size is set to 0x140 x 0xf0 at 0x5c2363.
3. Render loop 0x5cab15: if level != 0 the reflection view (view 4, 0x48b1e0(4))
   is bound by 0x5ba3c0 (target A, clear). Frame 2600 call 49975097 clears colour to
   0xff000000 (opaque black) and depth to 1.
   - level > 1 (0x5cab54, `jle` past 0x5cabc9): the scenery is queued (0x5d6ad0 with
     argument 8, 0x5cab60) and the cars are drawn (0x566400, 0x631250; calls 49975332..,
     VS 216c74b1 / PS c9c0ae44, 11 draws). World VS 6f08f45c / PS e41a79a8 (= 2 x texture x
     vertex colour, alpha texture x vertex alpha), FOGENABLE FALSE, CULL_NONE (115 draws).
   - always: 0x615490, which walks the list of cars (0x890080), then the queue is flushed
     (0x5cf420). So at level 1 there is no scenery in the target. An earlier version of
     this page had the two swapped.
   - The VS ba242e68 draws, SRCALPHA/ONE without z write, are lamp quads
     (DrawPrimitiveUP with one lamp texture in every sampled frame of idx5), not the sky:
     neither sky texture is bound in the target there, and the sky dome's placement has
     flags 0, which the off-screen views reject (SCENERY-CULLING.md). OpenUG2 still adds
     its sky at level 2 and 3.
   - The road is NOT drawn into the target: no texture of a road draw (PS
     adbbd645/a4393c19) occurs among the target's draws (frames 2600 and 3000).
   - level 3 and game mode 6 (0x5cac33): blur 0x5c7e40.
4. Mirror. For every model drawn both in the target and in the main view,
   main^-1 x target (VS c10,c11,c13 of the car) is exactly diag(1,1,-1) plus a z
   translation: the resulting transform is equivalent to the main camera mirrored
   about a horizontal world plane z = H (world up is +Z). The reflected-object flag at 0x4a7404
   writes m22 = -1 into an object's matrix for view 4. Plane height relative to the
   car body origin: -0.0985 (2005), -0.0947 (2200), -0.1158 (2600), -0.0472 (3000);
   a second car mesh is always 0.0764 lower, i.e. one plane for all car parts.
   No SetClipPlane was used (index has none; the road is simply not drawn).
5. Blur 0x5c7e40 = 0x5c5f70(dst B, src A, 4 taps, table 0x7ff1cc) then
   0x5c5f70(dst A, src B, table 0x7ff19c). Table rows (weight, dx, dy) in texels:
   0x7ff1cc = (1/3, +1, 0) (1/6, +3, 0) (1/3, -1, 0) (1/6, -3, 0) (horizontal),
   0x7ff19c = the same along y. PS 5493f31c: r0 = t0*c0 + t1*c1 + t2*c2 + t3*c3, the
   weights in c0..c3 (captured 1/3, 1/6, 1/3, 1/6); VS 9681a5fd passes position and
   four texcoords from the vertex buffer. The blurred result ends in A.
6. Road, main view: PS adbbd645 with VS f18a832e, and PS a4393c19 with VS 6677a798
   (world headlight variant). Decoded:
   - VS f18a832e: oT1.xy = 0.5 x (clip.x + clip.w, clip.w - clip.y), oT1.zw =
     clip.zw (projected: the fragment's screen position); oFog = clamp((c7.x -
     dot(v0,c6)) x c7.y, c7.z, 1) (c7 = 250, 0.008, 0.6: linear fog, floor 0.6).
   - PS adbbd645: base = 2 x t0 x v0 (rgb); out.rgb = t1 x (t0.a x v0.a) + base;
     out.a = 1. t1 = target A.
   - PS a4393c19: r0 = t1 x t2 x c0 + v0 (headlight texture x clip ramp x colour +
     vertex colour); base = 2 x t0 x r0; out.rgb = t3 x (t0.a x v0.a) + base, t3 =
     target A via VS 6677a798 oT3 (same projection).
   So the reflection is ADDED with weight = road texture alpha x road vertex alpha;
   no fresnel, no wetness, no distance term; vertex fog applies to the sum.

## OpenUG2 implementation

- `render_road_reflection_target` / `render_road_reflection_apply` /
  `free_road_reflection_target` (src/render.c, src/render.h): 320x240 RGBA8 A and B,
  D16 depth, separate capture program. Target pass: clear black, MVP x mirror(z = H),
  sky additive, non-reflective world batches (opaque, then blend/add) with the uEmissiveTex 3
  path (2 x texture x vertex colour, no fog). Level 3: two blur passes A->B (x) and
  B->A (y) with ug2.frag `uRoadReflection` 3.
- Apply: after the world, batches whose source solid selects the reflection effect are drawn again
  with depth EQUAL, blend SRC_ALPHA/ONE, ug2.frag `uRoadReflection` 2: rgb = target at
  gl_FragCoord / viewport, alpha = texture alpha x vertex alpha x fog.
- Default ON at level 3 (`g_dbg.road_reflection_level`, settings Road Reflection
  Detail 0..3 via `DetailPolicy.road_reflection_level`, `--no-road-reflections` = 0).
- The old screen-space trace (`render_road_reflections`, `uRoadReflection` 1) is
  unchanged and still opt-in via `--road-reflections`.

## Road alpha

The single streamed trace pass stopped on Present 2300 (zero-based frame 2299),
with 51 PS adbbd645 draws. Level-zero uploads give this texel alpha histogram;
columns are counts in inclusive byte ranges. IDs are capture object pointers.

| Texture ID | Format, dimensions | 0–63 | 64–127 | 128–191 | 192–255 | Mean |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 391099360 | A8R8G8B8, 64x512 | 22205 | 7932 | 2423 | 208 | 51.71 |
| 385662912 | A8R8G8B8, 64x512 | 24035 | 6997 | 1736 | 0 | 44.47 |
| 378590528 | DXT3, 64x512 | 23416 | 7544 | 1722 | 86 | 44.45 |
| 108160512 | A8R8G8B8, 64x512 | 23975 | 7213 | 1496 | 84 | 44.46 |
| 383956896 | A8R8G8B8, 64x64 | 3491 | 541 | 64 | 0 | 32.30 |
| 387474496 | A8R8G8B8, 256x256 | 18265 | 36591 | 10092 | 588 | 89.61 |
| 385838144 | A8R8G8B8, 64x512 | 24170 | 6681 | 1782 | 135 | 44.60 |
| 389536000 | DXT3, 64x256 | 4687 | 3515 | 6095 | 2087 | 113.53 |

The exact per-value histograms are produced by `build/scratch/road_trace_report.py`.
The DXT3 alpha nibbles were expanded by 17. Draws 35375432, 35375467 and
35375502 use declaration stream 0, stride 24, D3DCOLOR at byte 12 and buffers
110812192, 110824992 and 393016384; their respective 184, 135 and 134 vertices
all have alpha 130. The decoded local textures for keys 0xd1c901ef, 0x7aa659ff,
0x1ada178b, 0xc38d3f54, 0xde762fdd, 0xd1c98e50 and 0xec4807c1 respectively
match the complete alpha histograms of IDs 385662912, 378590528, 108160512,
383956896, 387474496, 385838144 and 389536000. Nearby N2_ROAD slices have
vertex alpha 130, so those measured channels agree with retail.

Retail's 0x5cc2b0..0x5cc31a reads the aligned `0x134900` solid header and passes
it to 0x5c58a0. At 0x5c58cf..0x5c591b that function tests the flags at header
+0x0c against the ordered table at 0x800464: bit 0x01 selects effect 4 (bone),
otherwise bit 0x40 selects effect 2 (`IDI_WORLDREFLECT_FX`), otherwise bit 0x80
selects effect 5 (car), otherwise effect 0 (world). The resource table at
0x7ff7d0 uses 0x8c-byte entries; effect 3 is
`IDI_WORLDHEADLIGHTREFLECT_FX`. During drawing, 0x5c5953..0x5c59d9 uses the
tables at 0x7ff090/0x7ff0b4/0x7ff0d8 to select headlight and enabled/disabled
reflection variants. The flag is per solid, not inferred from its name, texture,
or the physics category.

In the Present-2300 frame's main-world pass (calls 35359481..35379176), all 51
adbbd645 draws' vertex-buffer bytes match 13 STREAML4RA solid vertex leaves,
each with flag 0x40. All six a4393c19 draws also match flag-0x40 leaves, and all
343 e41a79a8 draws match leaves whose solid flags are zero. At the hand-over
position (1695.2, -883.6), the instance loader places the surface under the car
in `TRN_IP_TERRAINA_CHOP_Q18_R2`. Its solid flag is also 0x40, although its
physics category is N2_TERRAIN. Its 146 source vertices have alpha 130/255;
its 256x256 decoded parking texture has alpha 15..79, mean 40.09/255, and its
draw mode is opaque. The batcher carries the solid flag through both world
loaders and separates the resulting reflected and ordinary batches; it does not
change physics categories.

In zero-based frame 2029 the parking texture's uploaded alpha histogram identifies
capture texture 376118144. Main-target draw 26730905 binds it with PS a4393c19;
its vertex-buffer bytes match `TRN_IP_TERRAINA_CHOP_Q16_R0`, whose solid flag is
0x40. All 2 adbbd645 and all 30 a4393c19 main-target draws in this frame match
flagged solid vertex leaves. Of 156 indexed e41a79a8 main-target draws, 154
match unflagged solid leaves; two share an unmatched buffer (one is the sky
shader). Another 175 e41a79a8 draws use immediate-mode vertex data and are not
solid-buffer comparisons. Off-screen cube-map draws may use e41a79a8 with a
flagged solid: the view overrides the base effect, so they are not negative
tests of the solid flag. Matching complete vertex-buffer bytes is stronger than
matching texture IDs alone, but does not identify a unique placement when
different bundles contain identical leaves.

## Assumed / not yet matched

- Plane height H: **UNVERIFIED**. The pre-pass uses the presented body mesh origin
  minus 0.08905, the arithmetic mean of the four measured offsets above. This
  is a capture-based approximation, not a decoded retail formula; it follows
  body motion but cannot reproduce any variation in the retail anchor.
  - View 4 shares view 1's camera object (`0x5c2fce`, `0x5c30f5`). The
    per-frame loop `0x5d2940..0x5d2972` updates each active view, and
    `0x5c7eee..0x5c7ef0` copies that camera's matrix into the view matrix.
    This initial update does not install a separate reflected camera; a later
    matrix modification has not been ruled out.
  - The view-4 world list receives flag `0x800` at `0x5b9d2f..0x5b9d3d`.
    `0x5d6793..0x5d67ae` copies an object's position and negates its matrix
    element +0x28 for that flag. This is a local object reflection and does
    not prove one scene-wide H. The message path `0x56640d..0x56642a` selects
    the reflected handler `0x4a7330`, which writes a zero-translation Z flip
    at `0x4a73fc..0x4a7404`.
  - In race mode `0x63128e..0x6312ab` selects player 0 for view 4;
    `0x631391..0x6313ba` copies its matrix at +0xd0 (or +0x560), and
    `0x6313f0..0x631625` applies a Z-axis sign change on both sides of
    that matrix on the ordinary branch. `0x631648..0x63169e` passes the
    car position at +0x50 (or +0x5a0) to its draw routine. The relationship between
    that position, the reflected mesh matrices and captured H still needs to
    be traced. No road-height or wheel-contact input has been identified in
    these paths. The `0.15` at `0x7f45a8`, used by `0x630efb..0x630f07`,
    belongs to the non-race path (`0x630dec..0x630df6`) and is not used as a
    race-plane constant.
- Models in the target: done. Level >= 2 draws the player car's opaque meshes (wheel
  tier, glass and clear lamp covers excluded) into target A after the clear and before
  the world (retail order), through `draw_player_car_opaque` (src/main.c), the same
  function the main pass uses. Reflection variant: MVP x mirror x model, view x mirror
  for the car lighting, eye mirrored about the plane, cull face flipped (BACK -> FRONT)
  for the mirrored winding. Assumed: retail's 11 car draws in the target equal our
  opaque set; lighting with the unmirrored model from the mirrored eye.
- Four additive world-space quads with the unmirrored main VP (calls 49979815..884,
  tex 52888224) drawn into target A after the blur are not reproduced (unidentified).
- Retail adds before vertex fog and output saturation; the separate additive pass
  equals f x (base + refl x w) only while base + refl x w <= 1.
- Vulkan: same sampling formula (gl_FragCoord / viewport); a backend y flip applies to
  both the target and the main view, and each blur pass is a full-target 1:1 draw.

## Lead decode: race reflection matrix (2026-12-17)

- `0x631391–0x6313ba` copies the player's 4x4 matrix (+0xd0, or +0x560) to a local; `0x6313cd–0x6313e7` negates its third row (local Z axis); `0x6313f0–0x631623` multiplies by a constant matrix whose only non-zero off-identity term is -1 (`[0x7842a0]` = -1.0, `[0x7d7d3c]` = 0.0), i.e. negates the Z column, including the translation's Z. Result: M' = S·M·S with S = diag(1,1,-1): a mirror about z = 0 *in the space of that matrix*.
- `0x631648–0x63169e` then draws with the car position at +0x50 (or +0x5a0) passed separately to `0x620ae0`. So the matrix is relative to that position and the mirror plane is at the height of the car position (+0x50), not the body mesh origin. The body's offset inside the matrix (suspension/ride height) is what the captures measured as 0.05–0.12 m below the mesh origin, and it varies with suspension, matching the spread of the four capture offsets.
- Port rule (to implement): H = z of the player's physics/root position (the +0x50 equivalent), not render_player.pos minus a constant. Next: identify the port's equivalent of +0x50 vs +0xd0 (physics root vs presented body transform) and use the root z; then drop the 0.08905 mean.
- Port mapping check: the port's render_player.pos is the contact plane (mat_car adds car_body_ride, >= 0.05 m and typically the wheel ride height, along up), so "plane = render_player.pos z" would sit a full ride height below the body, not the 0.05-0.12 m the captures show. Retail +0x50 is therefore not the contact point; it is the rigid-body position, about 0.09 m below the presented body origin. Next: trace the writer of player +0x50 vs +0xd0 translation (body offset term) in the physics update to get that offset from the exe, then implement plane = body origin - that offset (body_model[14] minus the exe-derived term), replacing the capture mean.
- Correction (2026-12-18): at `0x631648–0x63169e` the argument taken from car +0x50 (or +0x5a0) is a pointer to a block that may itself be a 4x4 matrix (the pair mirrors +0xd0/+0x560 used for the reflected copy), not a position vector; `0x620ae0` also receives the reflected local matrix and a 0x401 flag. The "plane = car position z" reading above is therefore UNVERIFIED. Resolve by decoding how `0x620ae0` composes these two matrices before choosing the port's plane source.

## Plane source decoded (2026-12-18)

`0x620e5b–0x620eb9` (inside the car draw `0x620ae0`, reflected path when its flag argument is set): the reflected local matrix from `0x6313cd–0x631623` gets its translation from the car position argument (+0x50), except Z: `0x5e7e70` (world query on object +0x5c4) returns the ground height h under that position, and Z is written as `h - (z - h)` = 2h - z (`0x620e9b–0x620eac`). So the mirror plane is the road surface under the car. The capture offsets (0.05–0.12 m below the body origin) are the body origin's height above the road. Port: `road_reflection_plane_z(world_ground_z(x, y, pos z))`, replacing the capture mean. The earlier notes on S·M·S and the +0x50 argument stand; the "plane = car position" and capture-mean readings are superseded.
