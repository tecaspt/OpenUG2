# Airport hand-over camera

The parked 350Z capture uses the ordinary far chase camera. Its base 350Z
record already matches the captured distance, height and essentially level
pitch; the capture does not support replacing those values with different
ones. The dynamic-body renderer did, however, use a different origin from
its camera. The camera now follows the same interpolated body origin and
height offset as the drawn model. This corrects the relative vertical anchor;
its effect on the gate image has not been measured because no game was run.

## Capture and reconstruction

Frames count Presents from zero. World draws using vertex shaders `7c14cddd`,
`ba242e68`, or `6f08f45c` supply clip rows c0–c3. For each frame, solve
rows 0, 1 and 3 for the eye, reject local-object matrices more than 10 m
from the hand-over and select the largest cluster within 0.1 m. Normalize
row 0 to right, row 1 to up and row 3 to forward. The corresponding view
rows are those three vectors with translation `-dot(axis, eye)`; this is a
right/up/forward view, not the OpenGL forward-negative convention. The
row lengths of c0/c1 are the horizontal/vertical projection scales. For D3D
depth, row 2 is `a*row3 + (0,0,0,b)`; near is `-b/a`, far is `-b/(a-1)`.
Far is ill-conditioned because `a` is very close to one and the uploaded
constants are floats.

Full-precision results for all 432 frames, including explicit missing rows,
are in `build/scratch/handover-camera.tsv`. Frames 2174 and 2175 have no
qualifying draws and cannot be recovered by this method. The remaining 430
have scale `(1.2206496–1.2206499, 1.4870193–1.4870195)`, horizontal and
vertical FOV approximately 78.6511° and 67.8406°, near approximately 0.5 m,
and far approximately 15000 m (individual estimates 14952–15012 m due to
precision). Pitch ranges from -0.1283° to -0.1250°. The position is nearly
stationary. The nominal FOV is not the same quantity as either effective
angle; the horizontal and vertical angles are independently calculated.
Projection scales alone cannot establish the raster viewport aspect. The last
explicit `SetViewport` before the Presents of frames 2029, 2030, 2174, 2175 and 2460 specifies
640×480 (4:3); this does not exclude a state-block restore before a world draw.

For frame 2030, call 5620278, shader `7c14cddd`, the full clip matrix is:

```text
-0.229758516  -1.198831439  -0.000000682  -669.838806152
 0.003212494  -0.000616528   1.487015724   -44.075263977
 0.982156098  -0.188232258  -0.002199856 -1825.776000977
 0.982123315  -0.188225970  -0.002199783 -1825.215087891
```

Its derived eye is `(1689.35985, -882.51242, 25.62455)` and the view is:

```text
-0.188226408 -0.982125664 -0.000000559  -548.755947
 0.002160358 -0.000414606  0.999997580   -29.640008
 0.982123285 -0.188225964 -0.002199783 -1825.215032
 0            0            0                 1
```

Car shader `216c74b1`, call 5624697, independently gives c10–c13 clip
rows with the same scale lengths; c14–c16 are car-to-view rows. Their
translation is `(0.000488, 1.679365, 5.752808)` in right/down/forward
coordinates. Inverting the view gives body-part origin approximately
`(1695.0061, -883.5950, 23.9325)`. The camera is approximately 5.75 m
behind and 1.68 m above that origin in view coordinates. The earlier location
survey rounded clip rows before solving, causing its less accurate eye and
car estimates; the world-matrix translation amplifies that rounding.
The car draw can represent a part origin and is not proof of the physical
centre of the car.

Reproduce the table without writing a decompressed trace (NumPy required):

```sh
<workspace>/re-tools/trace/unsnap ~/SPEED2.trace | \
  python3 tools/trace_handover_extract.py <workspace>/re-tools/trace | \
  OPENBLAS_NUM_THREADS=1 python3 tools/trace_handover_reduce.py > build/scratch/handover-camera.tsv
```

## Comparison with our camera

`gamecam_load_car` loads the 350Z GLOBALB primary FAR record: forward -5.8 m,
up 1.7 m, lateral 0 and pitch 0 BAU. At rest `cam_base_offsets` points along
the car heading at the same height as the eye. FAR tuning is 13020 BAU;
with main-view scaling and the 4:3 reference this gives scales
`(1.220172, 1.486711)`, within 0.04% of the capture. The capture corresponds
to half-angles 7159 and 6175 BAU, while our reference calculation truncates
to 7161 and 6176; the capture alone does not distinguish a tuning difference
from the runtime projection hooks or angle conversion. The default wide policy preserves the vertical scale and
widens horizontally above 4:3, so at the gate's 1280×720 it intentionally
uses a smaller horizontal scale than the capture. The trace alone does not
establish that the capture had the gate's aspect or that the Hor+ policy is
wrong. The gameplay near plane is 0.5 m; our world far plane follows fog,
unlike the captured approximately 15000 m. Changing the far plane does not
explain the car's apparent size or screen position.

The dynamic body model uses `dynamic_render.origin + up * (car_body_ride -
car_ride)`. Previously the camera used `render_player.pos + up *
car_body_ride`, where `render_player.pos` is a contact-plane approximation;
these are not generally the same origin. The camera now uses the model's
expression when that body is active. The non-dynamic path is unchanged.
Set `OPENUG2_CAMERA_TRACE=1` to log the rendered camera's body anchor, eye,
look, lens, viewport and column-major OpenGL view matrix every 60 frames for
future comparisons. Collision and shake can alter the final view; the log
is emitted after both. No runtime gate measurement is claimed here.

The retail projection code is at `0x5c7f50–0x5c8025`, with the main-view
factors at `0x7a27dc` and `0x7a27d8`; view 1 selects a 15000 far plane at
`0x5c7f0a` (see FE-SHOWROOM.md for the executable and hook caveat). The
per-car record is in GLOBALB chunk `0x00034600`, at record offsets `+0x730`
(primary entries) and `+0x790` (secondary); these are data offsets, not
executable addresses. No retail executable addresses for the per-car chase
parameters have been established by this capture.

## Direct comparison (lead, 2026-12-14)

OPENUG2_CAMERA_TRACE in the career-intro hand-over (branch claude/visual) against capture frame 2029:
- Eye: ours (1689.27, -882.43, 25.58), retail (1689.36, -882.51, 25.62); within 0.1.
- View heading: ours forward (0.9817, -0.1905), retail (0.9821, -0.1882): about 0.13 degrees apart; pitch level in both.
- Projection: vertical scale 1.4867 in both. Horizontal scale ours 0.915 (1280x720), retail 1.2206 (capture machine aspect): Hor+ widening, same vertical FOV.
- Conclusion: the hand-over camera matches retail; framing differences against the owner's 1924x1070 screenshot come from that machine's aspect/widescreen handling, not from our camera.
