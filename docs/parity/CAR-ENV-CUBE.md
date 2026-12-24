# Car environment cube (capture 2, max settings)

Source: ~/SPEED2.trace, frame 2600 (calls 49980143-49989659), cross-checked on frames
1800, 2597-2602, 3000 via re-tools/trace/idx2. Scratch: build/scratch/cube2600.txt, cube.py, faces.py.

## Resource
- Call 5603: `CreateCubeTexture(128, Levels 1, RENDERTARGET, A8R8G8B8, DEFAULT)` = 0x21d420.
  (5602: a separate 256 managed A8R8G8B8 cube, filled by LockRect at 47863-47897; not the driving cube.)
- Calls 5604-5619 face surfaces: +X 0x1f9ac0, -X 0x1f90a0, +Y 0x1ec520, -Y 0x1f9560, +Z 0x202c20,
  -Z 0x1f0380. Each face has its own depth surface (SetDepthStencilSurface after each SetRenderTarget).
- Render order per frame: +Z, +X, -Z, -X, +Y, -Y (49980143, 49982839, 49984773, 49986588, 49988031, 49988579).

## Update rate
All six faces every frame at max settings (frames 1800, 2597-2602, 3000 each show six RT switches).
Matches the existing mask row 12 of 0x7feea0 (quality 3).

Below maximum, `0x5c396b-0x5c39d5` picks a row of the face mask table `0x7feea0` from the frame counter and the quality.
Its columns follow the view array filled at `0x5c33d6-0x5c3426` (views 0x11, 0x13, 0x14, 0x15, 0x10, 0x12), which is
+X, -X, +Y, -Y, +Z, -Z.
- Quality 1: one face a frame, a full cube every 6 frames.
- Quality 2: +X and +Z every frame; -X, +Y, -Y and -Z in turn, each every 4th frame.
- Quality 3: all six every frame.

The faces are in the camera basis while the lookup always uses the current camera, so a face that is not redrawn lags the
view. At quality 2 these include up (-Y) and behind (-Z), which is what the trunk lid and the tail mirror from the chase
camera. OpenUG2 had quality 2 as its built-in default on every platform (a phone or tablet without saved graphics settings
used it too), while its other defaults follow the highest level. The default is now quality 3; a saved level keeps its own
schedule.

Measured on a Raspberry Pi (V3D, 1280x720, unsynchronised, free roam, two runs each, medians): quality 2 draws 1429 calls,
33.5-33.7 ms CPU and 74.7-74.9 ms GPU a frame; quality 3 draws 1779 calls, 40.2-40.4 ms CPU and 76.0-76.2 ms GPU. The cost is
thus about 6.7 ms CPU (20%) and 1.3 ms GPU (2%) there. It has not been measured on a phone or tablet.

## Per-face pass (proven)
- `Clear(TARGET|ZBUFFER, 0xff000000, Z=1)` (e.g. 49980145): opaque black, not the fog colour.
- Viewport 128x128.
- Projection solved from c0-c3 of every face draw: 90 deg square, near 0.5, far 64.0
  (row2/row3 ratio 1.007874, offset -0.504).
- Eye (null point of rows 0,1,3) = (683.28,-530.31,12.72) for all faces; car origin from the car MVP
  (call 50011801, solved against the world VP of 49979806) = (683.55,-530.51,11.79): centre is ~0.93 above
  the car origin, consistent with the existing 0x61ab50 / 0x803e50 +0.95 offset.
- **Face axes are the camera basis, not world axes.** With A = main-view forward, B = main-view screen
  right, C = main-view screen down (normalized rows 3, 0, -1 of the world VP at 49979806):
  +Z = A (-0.719,-0.695,0.001), +X = B (-0.691,0.715,-0.107), +Y = C (0.074,-0.078,-0.994); B = C x A.
- Geometry: only world PS e41a79a8 / VS 6f08f45c (2*tex*diffuse), 209 draws, FOGENABLE FALSE, ZFUNC
  LESSEQUAL, cull none, opaque or alpha-test; 2 additive world draws on +X; plus additive glow sprites
  (VS 0x205260 / PS 0x206b80, 2-tri fans). **No sky draw** (no draw has its eye at its model origin);
  everything beyond 64 m is the black clear.

## Car consumption (VS 216c74b1, PS c9c0ae44)
- VS: r3 = reflect of normalized (c17 - pos) about the local normal (part space); oT0.xyz = (r3.c14,
  r3.c15, r3.c16): c14-16 are the cube basis (camera right/down/forward) in part space;
  oD1.w = max(N.V,0.01)^c23.x.
- PS (constant table names EnvmapMin c0, EnvmapRange c1, envmap_sampler s0, samp s1):
  r0 = (c0 + c1*v1.w); r0 = 2*t0*r0 + v1; r1 = 2*t1*v0; out.rgb = 2*r0*r1.a + r1.rgb; out.a = r1.a.
- Frame 2600 back-buffer constants, selected metallic paint (c18=(0.37682,0.39259,0.39923,1.046)):
  EnvmapMin (0.42306,0.42306,0.46901), EnvmapRange (-0.37488,-0.37256,-0.41851), c23.x 0.154.
  Chrome: (0.57,-0.03), c22 4.4, c23 2.0 (matches tools/car_lighting_test.c expectation).

## OpenUG2 before -> after
- Shader equation and constants (src/shaders/ug2.frag car block, src/car_lighting.c cl_material_consts,
  uCarView = view basis right/down/forward) already matched; unchanged.
- Bug: the cube was rendered with WORLD-axis faces while the lookup vector is in the camera basis, so
  reflections rotated with the camera. Fixed: retail mode builds faces in the camera basis
  (CarEnvironment.axes, set from V in src/main.c before render_car_environment_retail).
- Retail mode now clears black, draws no sky, disables fog, and uses near 0.5 / far 64
  (src/render.c render_car_environment_rate). Legacy (non-cfx) path unchanged.

## Not done / assumed
- Additive glow sprites (0x205260/0x206b80) are not drawn into our cube.
- Our depth compare stays LESS (retail LESSEQUAL).
- The 0.93 vs 0.95 height difference is attributed to car render vs physics origin (not proven).
- The loan 350Z's paint, trunk and widebody constants (c18-c23, EnvmapMin/Range) in a cardraw log equal the free-roam
  capture's, so the reflection strength per panel matches. The lower rear panels still mirror the road more visibly than in
  the reference video, whose graphics settings are unknown; this is open.
