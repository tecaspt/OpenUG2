# Car FX vs the retail D3D9 capture (lead, 2026-12-14)

## Driving zone transitions and cube orientation (2026-12-18)

The two driving submissions at `0x631879–0x631881` and `0x6318dd–0x6318e5` pass the same fixed rig `0x7f3f00`. Their builders call `0x48ed60` at `0x620ff3` and `0x6165f1`, with the car position and a null optional transform. The builder evaluates the three rig lights and queries world lights at `0x48ef44–0x48ef4d`; `0x48e3d0` traverses loaded spatial records, looks up the sample position at `0x48e4bb–0x48e4d1`, and admits at most ten static candidates (`0x48e4a0–0x48e4a8`); it also traverses a separate dynamic list at `0x48e550–0x48e5a8`. Thus the spatial lookup and the light's sphere can change the gathered list as the car moves. The SH is rebuilt, normalized and rotated per draw at `0x48f3b1–0x48f3fe` and `0x621021` / `0x61661f`. The following `0x440fd0` call copies one vector; it is not a temporal blend.

For eligible type 2/3 world lights, `0x4893a0–0x489444` computes full weight inside the inner radius and `(outer² - distance²)/(outer² - inner²)` between radii, with zero outside; `0x48959b–0x4895c5` stores the weight and `0x48f026–0x48f12f` applies it to RGB before SH accumulation. This is a spatial curve, not a time duration: at 25%, 50%, and 75% of the squared-radius interval the weights are 0.75, 0.5, and 0.25. All ten SH vectors are formed anew from the contributions, then normalized; material min/range and powers are independently computed per draw, not interpolated by this path. The port uses that same distance curve, tested at the boundaries and interior points. **UNVERIFIED:** whether streaming, other callers, or upstream state adds a time-based zone transition, and its duration or interpolated constants. The port's nearest-ten selection, light filtering and cone handling remain approximations; crossing a spatial-tree boundary can change the candidate list independently of the continuous attenuation.

The car shader uses the reflected part-space vector dotted with c14–c16 (VS `IDI_CAR_FX` at resource `0x3604`); these are the part-to-display-view rows, in right/down/forward order. The frame-2600 face capture and camera-basis mapping are recorded in [CAR-ENV-CUBE.md](CAR-ENV-CUBE.md); retail renders +X along camera right, +Y along camera down and +Z along camera forward. The port's `uCarView` uses the GL-to-retail sign matrix `diag(1,-1,-1)` and its driving cube uses the same camera basis. A host test checks a rotated part and camera, including the upload's translation; the shader uses only its three rotation components. **UNVERIFIED:** orientation for every other retail rendering mode and transitions between cube updates.

## Painted body light material

The existing `no-env.log` records `Z_KIT00_TRUNK_A` CARSKIN, flags `0x0180`, using `d6d6080a` and the M9-shaped full-white specular constants. The DDAY_PLAYER_CAR preset body paint key is `3c6ef96e` (`METAL_L2_COLOR10`). In the installed `GLOBALB.BUN`, its parts record begins at file offset `0x71ca1a`; the `LIGHT_MATERIAL_NAME` attribute at `0x6fa380` contains `0b67cf92`. The lookup is data driven, so other METAL, GLOSS and PEARL records supply their own hashes.

Retail `0x61f700–0x61f759` follows the part's attribute list, searches for `0x6ba02c05`, and returns its value. `0x638f07` calls this for a paint part, and `0x638f94–0x638f9d` resolves the returned hash with `0x48f6a0`. The car draw's replacement call at `0x623197–0x6231a8` passes CARSKIN `0xd6d6080a` and the selected light material to `0x48d860`; `0x48d860–0x48d88e` replaces matching entries only when the replacement is non-null. The part retains its authored draw flags. OpenUG2 now selects the active body paint, falling back to stock paint, and performs that replacement in the driving car FX setup. Other material slices retain their authored hashes; missing paint retains CARSKIN.

With the logged trunk flags and reflections disabled as in `no-env.log`, the substituted material gives `uCarMat[0..3]` = `(0.37682,0.39259,0.39923,1.046)`, `(0.56214,0.90393,0.55524,0.177)`, `(0.99720,0.98834,0.98834,0)`, `(0.72413,0.50131,-0.65585,0)` and `[6].xy=(4.1294,0.154)`. These match frame 2030 M6, including draws 5624844 and 5624904, within 0.00015 of the rounded captured c18–c23. M9 matches the old unsubstituted CARSKIN constants, not the selected metallic paint. The capture does not identify mesh names, so this proves a constant match to captured draws, not that any particular M6 draw is the trunk. Environment vectors depend on reflection state and are zero in the no-env comparison; c18–c23 do not capture those vectors.

Validation: `PATH=/tmp/carfx-bin:$PATH make -j4` exit 0; `OPENUG2_DATA=$OPENUG2_DATA make car-lighting-test` exit 0 (PASS). No game run.

## Specular

The captured `vs_216c74b1.bin` is VS 1.1. Its specular instructions use `c24=(0.01,0.5,0,1)` and, with input position P, normal N and local eye c17, compute `V=normalize(c17.xyz-P)`, `f=max(dot(V,N),0.01)`, `R=2*f*N-V`, and `S=SH(R)` using all four channels of c0–c9. The bytecode clamps **S.w** to [0,1], uses `log`/multiply/`exp` to compute `S.w^c22.x` and `f^c22.x`, then writes `oD1.rgb=0.5*S.rgb*S.w^c22.x*(c20.rgb+c21.rgb*f^c22.x)`. Separately `oD1.a=f^c23.x`. D3D vertex color outputs are clamped to [0,1]. There is no upper clamp on f before the powers or reflection calculation. The three OpenUG2 vertex shaders implement these same expressions with `uCarMat[2]`, `[3]` and `[6].xy`, including the output clamp.

The captured PS 1.1 instructions after `tex t0; tex t1` are `mad r0.rgb, v1.a, c1, c0; mul_x2 r0.rgb, t0, r0; add r0.rgb, r0, v1; mul_x2 r1, t1, v0; mul_x2 r0.rgb, r0, r1.a; add r0.rgb, r0, r1; +mov r0.a, r1.a`. Here t0 is the environment sample, t1 the diffuse sample, v0 D0 and v1 D1. Thus D1 alpha affects the environment range, while D1 RGB is added to the environment before multiplication by twice the diffuse product's alpha. The OpenUG2 car branch uses this ordering and factors. However, its `ta` is `uAlpha` when `uDecal` is set or the draw is untextured, rather than sampled t1 alpha. In particular a painted trunk using that path may have a different highlight mask; the capture does not identify the corresponding trunk draw or its texture alpha, and the available OpenUG2 draw logs stop with the RX8. The bisect isolates the contribution but does not prove a shader arithmetic error or establish the missing 350Z inputs.

Offline cross-check: the installed DDAY_PLAYER_CAR assembly's CARSKIN `Z_KIT00_TRUNK_A` has vertex P=(-1.99324,0.0324398,0.763176), N=(-0.660051,0.139517,0.738152). Using the rounded frame-2030 A1 c0–c9 and c17 above, and M9 c20=(1,1,1), c21=(0,0,0), c22.x=2.8193, c23.x=2 (a numeric material match, not a proven capture of this vertex), gives f=0.678469, R=(0.102077,0.245302,0.964058), S.rgb=0.952580 and S.w=1.114883. Both equations therefore yield D1.rgb=0.476290 after the W clamp and D1.a=0.460320. With zero environment and unit diffuse-product alpha, the PS specular contribution is 0.952580 before output clipping. These calculations use rounded capture constants and a reconstructed asset vertex; they do not prove the actual capture used M9 for that vertex or that the driving render supplied the same constants and alpha.

The calculation above describes the old unsubstituted material, not the corrected paint material. Identifying the corresponding capture mesh and diffuse alpha remains necessary for a complete pixel comparison. Earlier offline validation: `PATH=/tmp/carfx-bin:$PATH make -j4` exit 0; `OPENUG2_DATA=$OPENUG2_DATA make car-lighting-test` exit 0 (PASS). No game run.

Source: owner apitrace capture (~/SPEED2.trace, VMware SVGA II, full shader path), read with re-tools/trace (unsnap, atrace.py, carvs.py).

- Car draws use pixel shader md5 c9c0ae44 (ps_1_1) with vertex shader md5 216c74b1, in the drive (frame 3600: 69 draws) and the lot (frame 4500: 97 draws). World headlight PS is c72ddf95, world PS e41a79a8.
- Frame 3600, first car draw (call 48459819), VS constants:
  - c0..c9 (lighting SH, same layout as our uCarSH): c0 = 0.3252 grey (w 0.3999); c1 0.0762, c2 -0.0762, c3 0.1403, c4 0.0673, c5 -0.0311, c6 -0.061, c7 -0.0151, c8 -0.107, c9 0.5166. All three colour channels are equal: retail car light here is neutral grey.
  - c10..c17: transforms (view/eye); c18 (0.208 grey, 1); c19 (0.611, 0.611, 0.687); c20 (0.248, 0.248, 0.2604); c21 (0.014, 0.014, 0.0016); c22.x 6.4174; c23.x 0.072.
- Correction: these OpenUG2 values were logged before the 350Z selection, while the RX8 was active; they are not airport hand-over values (OPENUG2_LOG_CARFX=1, career-intro): sh0 = (0.2839, 0.2801, 0.2807, w 0.3823), sh1..sh3 -0.0541/0.0541/0.0960.
  - Rotation-free comparison (c0 + c1 + c2 + c3): retail 0.466, ours 0.380, and ours carries a slight warm tint where retail is grey.
  - Caveat: this compares a mid-drive retail frame with an earlier OpenUG2 RX8 draw, so it cannot establish a same-scene difference.

## Airport hand-over frame 2030

The location scan samples every tenth Present from 1970 through 4230. World VS `7c14cddd`, `ba242e68` and `6f08f45c` use c0–c3 as clip-matrix rows. Solving rows 0, 1 and 3 for zero gives the eye in the input geometry’s coordinates. Individual world draws can be local objects, so the scan rejects solutions outside the loaded city bounds, clusters solutions within 2 m and selects the dominant repeated world matrix (ties use the adjacent sample); in frame 2030 three matching groups cover 120 world draws. Retail and OpenUG2 use the same Z-up world coordinates. For the later car draw, the translation in car c14–c16 gives the part origin in retail view coordinates; invert the normalized world view rows and flip the vertical sign to obtain a world-space car estimate. The register c17 is the clamped local eye, not an absolute position. The matrices were rounded to 0.001 in the filtered scan, so positions are approximate; low-support samples are less certain. The filtered records, reproducible scan and frame table are in `build/scratch/carfx-*`; no raw trace was stored.

The first close 350Z draws occur in frame 2029; their car constants and textures match frame 2030 apart from small transform changes, so the adjacent hand-over location is inferred for 2029. Sampled frames 2030–2460 retain a parked car at approximately `(1695.4, -883.8, 23.9)`. By frame 2470 its sampled origin has shifted to approximately `(1695.9, -884.1, 23.9)`; the exact last stationary frame has not been sampled. At frame 2020 the camera is approximately `(1700.6, -1027.9, 32.1)`, before the close view. The OpenUG2 hand-over log records `(1695.2, -883.6, 53.5)` and the route begins around Z 23.75; the marker height and the retail car/deck height differ by about 29.6 m, and the log does not record the rendered 6930 car Z. Retail travels toward increasing Y: camera approximately `(1718.9, -812.3, 26.1)` at frame 2600 and `(1732.4, -741.8, 25.3)` at frame 2640. The logged OpenUG2 route instead starts from `(1709.33, -877.60)` toward `(1701.88, -918.66)` and `(1695.76, -953.91)`; the compared initial route segments diverge. The full logged route has 204 nodes to the lot at `(-720.0, -876.4)`, but only its first eight nodes were printed. Retail frame 4200 is near the same destination: its camera is approximately `(-727.4, -883.8, 19.2)` and its nearby car body approximately `(-727.5, -879.1, 17.5)`. The table contains all 227 ten-frame samples; 1970 and 1980 have low matrix support.

Frame 2030 is pinned by the dominant world transforms: camera approximately (1689.7, -882.8, 25.6), car approximately (1695.4, -883.9, 23.9), matching the airport spawn in XY. The recorded marker height is 53.5, while the car is on the deck near 24; the log does not establish the rendered 6930 height. The 69 selected draws share the same body origin or a nearby part origin within about 2 m, consistent with the body, wheels and other parts of the parked 350Z. Frames count Presents as in `frames.tsv`. Texture numbers are D3D object pointers from `SetTexture`, not asset names; the last observed stage-0 binding is null throughout, stage 1 is listed below, and the last observed stage-2 binding is 2174784 throughout. For every selected draw, the last stage-1 `SetTexture` occurs after the last state-block `Apply`; the recorded pointer is therefore not obscured by a later state-block restore. Pointer reuse across the capture is not an asset identity. Values are rounded to four decimals.

The computed candidates below come from compiling `cl_load` and `cl_material_consts` against the installed 186 material records with reflections off; they include the registered glass alpha overrides. Every group matches at least one candidate across all four diffuse/specular vectors and both powers within 0.00015. Multiple records can have the same constants and the runtime can substitute a material, so the match is not a unique asset identification. Fifteen of the 22 groups also match at least one logged material; M4, M6, M10, M12, M14, M17 and M20 have no exact logged counterpart. The log matches are from the earlier RX8 draws, not a 350Z hand-over log.

For each draw, the A block supplies c0..c17 and the M block supplies c18..c23; this records all 24 registers without repeating identical vectors. The comparison searches logged m0..m3 and m6 against c18..c23, ignoring environment m4/m5. Material matches are numeric, so repeated matches do not uniquely identify a material.

**A1:** c0=(0.2422,0.2422,0.2422,0.2835); c1=(0.0004,0.0004,0.0004,0.0004); c2=(-0.0003,-0.0003,-0.0003,-0.0004); c3=(0.2423,0.2423,0.2423,0.2836); c4=(0.0636,0.0636,0.0636,0.0744); c5=(-0.1988,-0.1988,-0.1988,-0.2326); c6=(0.0096,0.0096,0.0096,0.0112); c7=(-0.1682,-0.1682,-0.1682,-0.1968); c8=(0.0467,0.0467,0.0467,0.0546); c9=(0.5255,0.5255,0.5255,0.615); c10=(0.0026,-1.2206,-0,0.0007); c11=(0.0029,0,1.487,-2.4972); c12=(1,0.0021,-0.0019,5.2532); c13=(1,0.0021,-0.0019,5.7528); c14=(0.0021,-1,-0,0.0005); c15=(-0.0019,-0,-1,1.6794); c16=(1,0.0021,-0.0019,5.7528); c17=(-2.6658,-0.0053,0.7885,1)

**A2:** c0=(0.2422,0.2422,0.2422,0.2835); c1=(0.0004,0.0004,0.0004,0.0004); c2=(-0.0003,-0.0003,-0.0003,-0.0004); c3=(0.2423,0.2423,0.2423,0.2836); c4=(0.0636,0.0636,0.0636,0.0744); c5=(-0.1988,-0.1988,-0.1988,-0.2326); c6=(0.0096,0.0096,0.0096,0.0112); c7=(-0.1682,-0.1682,-0.1682,-0.1968); c8=(0.0467,0.0467,0.0467,0.0546); c9=(0.5255,0.5255,0.5255,0.615); c10=(0.0026,-1.2206,-0,-0.4846); c11=(0.0029,0,1.487,-2.3894); c12=(1,0.0021,-0.0019,3.2686); c13=(1,0.0021,-0.0019,3.7684); c14=(0.0021,-1,-0,-0.3971); c15=(-0.0019,-0,-1,1.6069); c16=(1,0.0021,-0.0019,3.7684); c17=(-2.6658,-0.0053,0.7885,1)

**A3:** c0=(0.2422,0.2422,0.2422,0.2835); c1=(0.0004,0.0004,0.0004,0.0004); c2=(-0.0003,-0.0003,-0.0003,-0.0004); c3=(0.2423,0.2423,0.2423,0.2836); c4=(0.0636,0.0636,0.0636,0.0744); c5=(-0.1988,-0.1988,-0.1988,-0.2326); c6=(0.0096,0.0096,0.0096,0.0112); c7=(-0.1682,-0.1682,-0.1682,-0.1968); c8=(0.0467,0.0467,0.0467,0.0546); c9=(0.5255,0.5255,0.5255,0.615); c10=(0.0026,1.2206,-0,0.4759); c11=(0.0029,-0,1.487,-2.3894); c12=(1,-0.0021,-0.0019,3.267); c13=(1,-0.0021,-0.0019,3.7668); c14=(0.0021,1,-0,0.3898); c15=(-0.0019,0,-1,1.6069); c16=(1,-0.0021,-0.0019,3.7668); c17=(-2.6658,-0.0053,0.7885,1)

**A4:** c0=(0.2422,0.2422,0.2422,0.2835); c1=(0.0004,0.0004,0.0004,0.0004); c2=(-0.0003,-0.0003,-0.0003,-0.0004); c3=(0.2423,0.2423,0.2423,0.2836); c4=(0.0636,0.0636,0.0636,0.0744); c5=(-0.1988,-0.1988,-0.1988,-0.2326); c6=(0.0096,0.0096,0.0096,0.0112); c7=(-0.1682,-0.1682,-0.1682,-0.1968); c8=(0.0467,0.0467,0.0467,0.0546); c9=(0.5255,0.5255,0.5255,0.615); c10=(0.0025,-1.2206,-0.0005,-0.0043); c11=(0.2646,0,1.4633,-1.3312); c12=(0.9841,0.0021,-0.1779,3.3181); c13=(0.984,0.0021,-0.1779,3.8181); c14=(0.0021,-1,-0.0004,-0.0035); c15=(-0.1779,-0,-0.984,0.8952); c16=(0.984,0.0021,-0.1779,3.8181); c17=(-2.6658,-0.0053,0.7885,1)

**A5:** c0=(0,0,0,0); c1=(0,0,0,0); c2=(-0,-0,-0,-0); c3=(0,0,0,0); c4=(0,0,0,0); c5=(-0,-0,-0,-0); c6=(0,0,0,0); c7=(-0,-0,-0,-0); c8=(0,0,0,0); c9=(0,0,0,0); c10=(0.0026,-1.2206,-0,0.0007); c11=(0.0029,0,1.487,-2.4972); c12=(1,0.0021,-0.0019,5.2532); c13=(1,0.0021,-0.0019,5.7528); c14=(0.0021,-1,-0,0.0005); c15=(-0.0019,-0,-1,1.6794); c16=(1,0.0021,-0.0019,5.7528); c17=(-2.6658,-0.0053,0.7885,1)

**A6:** c0=(0.2422,0.2422,0.2422,0.2835); c1=(0.0004,0.0004,0.0004,0.0004); c2=(-0.0003,-0.0003,-0.0003,-0.0004); c3=(0.2423,0.2423,0.2423,0.2836); c4=(0.0636,0.0636,0.0636,0.0744); c5=(-0.1988,-0.1988,-0.1988,-0.2326); c6=(0.0096,0.0096,0.0096,0.0112); c7=(-0.1682,-0.1682,-0.1682,-0.1968); c8=(0.0467,0.0467,0.0467,0.0546); c9=(0.5255,0.5255,0.5255,0.615); c10=(0.0029,-1.2206,0.0006,-0.0055); c11=(-0.3416,-0.0001,1.4473,-1.9184); c12=(0.9733,0.0024,0.2297,3.1328); c13=(0.9733,0.0024,0.2297,3.6326); c14=(0.0024,-1,0.0005,-0.0046); c15=(0.2297,0.0001,-0.9733,1.2901); c16=(0.9733,0.0024,0.2297,3.6326); c17=(-2.6658,-0.0053,0.7885,1)

**A7:** c0=(0.2422,0.2422,0.2422,0.2835); c1=(0.0004,0.0004,0.0004,0.0004); c2=(-0.0005,-0.0005,-0.0005,-0.0006); c3=(0.2423,0.2423,0.2423,0.2836); c4=(0.0812,0.0812,0.0812,0.095); c5=(-0.1988,-0.1988,-0.1988,-0.2326); c6=(0.0123,0.0123,0.0123,0.0144); c7=(-0.1682,-0.1682,-0.1682,-0.1968); c8=(0.0596,0.0596,0.0596,0.0698); c9=(0.5255,0.5255,0.5255,0.615); c10=(0.0026,-1.559,-0,1.1561); c11=(0.0029,0,1.487,-2.2216); c12=(1,0.0027,-0.0019,3.9556); c13=(1,0.0027,-0.0019,4.4553); c14=(0.0021,-1.2772,-0,0.9471); c15=(-0.0019,-0,-1,1.494); c16=(1,0.0027,-0.0019,4.4553); c17=(-2.5526,0.6864,0.8611,1)

**A8:** c0=(0.2422,0.2422,0.2422,0.2835); c1=(0.0004,0.0004,0.0004,0.0004); c2=(-0.0005,-0.0005,-0.0005,-0.0006); c3=(0.2423,0.2423,0.2423,0.2836); c4=(0.0812,0.0812,0.0812,0.095); c5=(0.1988,0.1988,0.1988,0.2326); c6=(-0.0123,-0.0123,-0.0123,-0.0144); c7=(0.1682,0.1682,0.1682,0.1968); c8=(-0.0596,-0.0596,-0.0596,-0.0698); c9=(0.5255,0.5255,0.5255,0.615); c10=(-0.0026,1.559,-0,-1.1614); c11=(-0.0029,-0,1.487,-2.2216); c12=(-1,-0.0027,-0.0019,3.9595); c13=(-1,-0.0027,-0.0019,4.4594); c14=(-0.0021,1.2772,-0,-0.9515); c15=(0.0019,0,-1,1.494); c16=(-1,-0.0027,-0.0019,4.4594); c17=(2.5487,0.7022,0.8598,1)

**M1** (our computed material matches: 78743ca1; logged matches: 78743ca1): c18=(0.208,0.208,0.208,1); c19=(0.611,0.611,0.6872,0); c20=(0.248,0.248,0.2604,0); c21=(0.014,0.014,0.0016,0); c22=(6.4174,0,0,0); c23=(0.072,0,0,0)

Draw call / A block / stage-1 texture: 5624697/A1/104749920; 5626458/A7/104767680; 5626545/A8/104767680

**M2** (our computed material matches: 2787edab; logged matches: 2787edab): c18=(1,1,1,1); c19=(0,0,0,0); c20=(0.085,0.085,0.085,0); c21=(-0.016,-0.016,-0.016,0); c22=(1.0153,0,0,0); c23=(0.092,0,0,0)

Draw call / A block / stage-1 texture: 5624726/A1/104749920

**M3** (our computed material matches: 12c9453c; logged matches: 12c9453c): c18=(1,1,1,0.3); c19=(0.004,0.004,0.004,0.7); c20=(0.982,0.982,0.982,0); c21=(-0.8294,-0.83,-0.83,0); c22=(1.2705,0,0,0); c23=(0.173,0,0,0)

Draw call / A block / stage-1 texture: 5624757/A1/104749920; 5624875/A1/104749920; 5625239/A1/104749920; 5625899/A1/104983360; 5625986/A1/104983360

**M4** (our computed material matches: 33a26cb6; logged matches: none): c18=(1,1,1,0.4); c19=(0,0,0,0.4); c20=(1,1,1,0); c21=(0,0,0,0); c22=(0.5093,0,0,0); c23=(0,0,0,0)

Draw call / A block / stage-1 texture: 5624786/A1/104749920; 5625870/A1/104983360; 5625957/A1/104983360

**M5** (our computed material matches: 5799e60b,bf0c9cfd,010cb64a; logged matches: 010cb64a): c18=(0,0,0,1); c19=(0,0,0,0); c20=(0,0,0,0); c21=(0,0,0,0); c22=(0,0,0,0); c23=(0,0,0,0)

Draw call / A block / stage-1 texture: 5624815/A1/104749920; 5624935/A1/104749920; 5625304/A1/55264864; 5626080/A2/55268768; 5626138/A3/55268768; 5626516/A7/104767680; 5626603/A8/104767680

**M6** (our computed material matches: 0b67cf92; logged matches: none): c18=(0.3768,0.3926,0.3992,1.046); c19=(0.5621,0.9039,0.5552,0.177); c20=(0.9972,0.9883,0.9883,0); c21=(0.7241,0.5013,-0.6559,0); c22=(4.1294,0,0,0); c23=(0.154,0,0,0)

Draw call / A block / stage-1 texture: 5624844/A1/104749920; 5624904/A1/104749920; 5624995/A1/104749920; 5625086/A4/104749920; 5625117/A1/104749920; 5625148/A1/104749920; 5625210/A1/104749920

**M7** (our computed material matches: 0fedee40; logged matches: 0fedee40): c18=(1,1,1,1); c19=(0,0,0,-0.849); c20=(1,1,1,0); c21=(-0.553,-0.553,-0.553,0); c22=(3.3264,0,0,0); c23=(0.373,0,0,0)

Draw call / A block / stage-1 texture: 5624966/A1/104749920; 5625179/A5/104749920; 5626668/A5/104697568

**M8** (our computed material matches: 54949afd,3b3a1f8d,b51b3acf; logged matches: 54949afd): c18=(0,0,0,1); c19=(0,0,0,0); c20=(1,1,1,0); c21=(0,0,0,0); c22=(4.4,0,0,0); c23=(2,0,0,0)

Draw call / A block / stage-1 texture: 5625026/A2/104749920; 5625055/A3/104749920; 5625658/A1/104975744; 5625747/A1/104975744; 5626362/A1/54599040; 5626393/A1/54599040

**M9** (our computed material matches: 2c420d64; logged matches: a7366ae6, f7fc7674, 0016bdce, 9c645529): c18=(1,1,1,1); c19=(0,0,0,0); c20=(1,1,1,0); c21=(0,0,0,0); c22=(2.8193,0,0,0); c23=(2,0,0,0)

Draw call / A block / stage-1 texture: 5625369/A1/54755936; 5625687/A1/104975744; 5625716/A1/104975744; 5625776/A1/104975744; 5625805/A1/104975744

**M10** (our computed material matches: 721afddc; logged matches: none): c18=(0.58,0.58,0.58,1); c19=(0.4582,0.4277,0.3823,-0.556); c20=(1,1,1,0); c21=(-0.431,-0.431,-0.431,0); c22=(3.0459,0,0,0); c23=(0.523,0,0,0)

Draw call / A block / stage-1 texture: 5625400/A1/54755936

**M11** (our computed material matches: 52bf4c34; logged matches: 52bf4c34): c18=(0.833,0.833,0.833,1); c19=(0.007,0.007,0.007,0); c20=(0,0,0,0); c21=(0,0,0,0); c22=(4.2768,0,0,0); c23=(2,0,0,0)

Draw call / A block / stage-1 texture: 5625465/A1/55344864

**M12** (our computed material matches: 02dddad9; logged matches: none): c18=(1.1,1.1,1.1,1); c19=(-0.055,-0.055,-0.055,0.34); c20=(0.22,0.22,0.22,0); c21=(0.33,0.33,0.33,0); c22=(3.5981,0,0,0); c23=(0.137,0,0,0)

Draw call / A block / stage-1 texture: 5625528/A1/54665696

**M13** (our computed material matches: 05bc3a3c; logged matches: 05bc3a3c): c18=(0.8,0.8,0.8,1); c19=(0,0,0,-0.663); c20=(0.605,0.5,0.5,0); c21=(-0.103,0,0,0); c22=(1.936,0,0,0); c23=(1.663,0,0,0)

Draw call / A block / stage-1 texture: 5625593/A1/104898496; 5625928/A1/104983360; 5626015/A1/104983360

**M14** (our computed material matches: df383366; logged matches: none): c18=(0.247,0.247,0.247,1); c19=(0.248,0.248,0.248,0); c20=(0.206,0.206,0.2163,0); c21=(-0.206,-0.206,-0.2163,0); c22=(6.4174,0,0,0); c23=(0.072,0,0,0)

Draw call / A block / stage-1 texture: 5626109/A2/55268768; 5626167/A3/55268768

**M15** (our computed material matches: 4c95c6f8; logged matches: 4c95c6f8): c18=(1.8725,1.8725,1.8725,1); c19=(0.01,0.01,0.01,0); c20=(0.1323,0.1323,0.1323,0); c21=(-0.0735,-0.0735,-0.0735,0); c22=(4.4495,0,0,0); c23=(0.65,0,0,0)

Draw call / A block / stage-1 texture: 5626232/A6/53897728

**M16** (our computed material matches: 2e65e067; logged matches: 2e65e067): c18=(1.146,1.146,1.1827,1); c19=(-0.071,-0.071,-0.0883,0); c20=(1.11,1.11,1.11,0); c21=(-0.106,-0.106,-0.106,0); c22=(0.968,0,0,0); c23=(0.826,0,0,0)

Draw call / A block / stage-1 texture: 5626297/A4/2264480

**M17** (our computed material matches: fd102a92; logged matches: none): c18=(0.82,0.82,0.9586,1); c19=(0.23,0.23,0.2132,0); c20=(0.97,1,1.07,0); c21=(0.1125,0.116,0.1241,0); c22=(3.124,0,0,0); c23=(2.037,0,0,0)

Draw call / A block / stage-1 texture: 5626487/A7/104767680; 5626574/A8/104767680

**M18** (our computed material matches: 02a05578; logged matches: 02a05578): c18=(1,1,1,1); c19=(0,0,0,0); c20=(0,0,0,0); c21=(0.195,0.195,0.195,0); c22=(1.3915,0,0,0); c23=(2,0,0,0)

Draw call / A block / stage-1 texture: 5627657/A1/104886432; 5627688/A1/104886432; 5627719/A1/104886432; 5628304/A1/104840544; 5628369/A1/104863488

**M19** (our computed material matches: 3ed70c43; logged matches: 3ed70c43): c18=(0.102,0.102,0.102,0.3); c19=(0.014,0.014,0.014,0.7); c20=(0.334,0.334,0.334,0); c21=(-0.1814,-0.182,-0.182,0); c22=(6.127,0,0,0); c23=(0.355,0,0,0)

Draw call / A block / stage-1 texture: 5627795/A1/54972928; 5627853/A1/54972928; 5628009/A1/55456032

**M20** (our computed material matches: d51aaccd; logged matches: none): c18=(0,0,0,0.959); c19=(0,0,0,-0.255); c20=(1,1,1,0); c21=(-0.948,-0.948,-0.948,0); c22=(2.6312,0,0,0); c23=(1.813,0,0,0)

Draw call / A block / stage-1 texture: 5627824/A1/54972928; 5627882/A1/54972928; 5627913/A1/54972928; 5627944/A1/54972928; 5628038/A1/55456032

**M21** (our computed material matches: a6348ee3; logged matches: a6348ee3): c18=(0.99,0.99,0.99,0.4); c19=(0.01,0.01,0.01,0.4); c20=(0.9716,0.962,0.9812,0); c21=(-0.1212,-0.12,-0.1224,0); c22=(5.4131,0,0,0); c23=(3.246,0,0,0)

Draw call / A block / stage-1 texture: 5628103/A1/104972032; 5628134/A1/104972032

**M22** (our computed material matches: d79597d6; logged matches: d79597d6): c18=(0.99,0.99,0.99,1.065); c19=(0.01,0.01,0.01,-0.065); c20=(0.9716,0.962,0.9812,0); c21=(-0.1212,-0.12,-0.1224,0); c22=(5.4131,0,0,0); c23=(2.029,0,0,0)

Draw call / A block / stage-1 texture: 5628199/A1/104979648; 5628228/A1/104979648


## Interpretation

The supplied log’s first SH sample, shared by most of its recorded materials, is `sh0=(0.2839,0.2801,0.2807,0.3823)` and `(red,W)` for sh1..sh9 is `(-0.0541,-0.0784), (0.0541,0.0784), (0.0960,0.1260), (0.2009,0.2629), (0.0495,0.0576), (-0.0919,-0.1399), (0.1847,0.2387), (-0.0692,-0.1141), (0.4319,0.5797)`. The later logged `78743ca1` uses `sh0=(0.2827,0.2788,0.2794,0.3806)` and `(red,W)` sh1..sh9 `(-0.0516,-0.0749), (0.0516,0.0749), (0.0950,0.1249), (0.1919,0.2511), (0.0483,0.0563), (-0.0877,-0.1336), (0.1826,0.2360), (-0.0669,-0.1103), (0.4269,0.5730)`. These are earlier samples, so their differences from A blocks above do not isolate a hand-over lighting error.

- The first close draw (A1) has a grey rotation-invariant diagonal sum `c0+c1+c2+c3 = 0.4846`; the first logged OpenUG2 draw gives red `0.3799`. This is a 21.6% lower red sum, and `sh0` in the log is slightly warmer. This is a cross-frame observation, not proof of a defect: the retail draw is at the airport but the logged SH was taken earlier with the RX8 active, and world lights and camera orientation have not been matched. The log prints only red and W for sh1..sh9, so it cannot establish the other channels' full sums.
- `cl_draw_setup` builds SH through `cl_build_sh_ex`, `add_light` and `sh_add`, normalizes in world space, then `car_light_rotate_sh` rotates it into each part. Retail adds at `0x48f3c0–0x48f3d4`, calls normalization at `0x48f3fe`, and the RGB factor is the largest channel norm at `0x489edf–0x48a154`; luminance weights are applied at `0x48f2be–0x48f2d8`. The driving caller `cfx_setup` also supplies up to ten nearest world lights, whereas the retail spatial-tree ordering has not been reproduced. `n2_light_walk` also discards radii above 5000 and does not retain the light type or cone parameters, while retail handles type 3 cones at `0x48f06c–0x48f0f8`; the shipped moon record has an outer radius near 10000. These are known gather differences, but the capture does not establish whether retail selected the moon or any cone at this frame. Different gathered lights can affect both brightness and hue. No particular cause is proven by this cross-frame comparison, so no SH correction was made.
- The numeric matches above agree with `cl_material_consts`: c18–c21 are the four diffuse/specular minima and ranges (`m0`–`m3`), c22.x is `m6.x`, and c23.x is `m6.y`. Retail calculates diffuse and specular minima/ranges at `0x5bd4b1–0x5bd568`, clears environment terms at `0x5bd6a8–0x5bd6e0`, and submits the two exponents at `0x5bda53–0x5bda96`. Glass alpha registration is handled by `apply_glass_alpha` (retail `0x48e0b7`). The unmatched sets have no identical logged material values; a missing logged match alone does not demonstrate a calculation error or establish the runtime material selection. Environment `m4`/`m5` are intentionally omitted because retail reflections were off.
- The log is not a hand-over SH measurement: all `carfx` lines precede `car switched in process: 350Z`, and the one-line-per-material logger keeps those first values. A same-frame 350Z log with matching view and world lights would be needed to diagnose the SH difference.

Validation: `PATH=/tmp/carfx-bin:$PATH make -j4` exited 0 (the temporary `xxd` entry points to BusyBox); `OPENUG2_DATA=$OPENUG2_DATA make car-lighting-test` exited 0. No game was run.

## Follow-up: hand-over light-set investigation

The `cf4/nowl.log` supplied for this investigation does **not** contain a 350Z car-FX sample: the last `carfx` line is 233, the 350Z switch is line 254, and the hand-over is line 532. All recorded lines are showroom calls made while the RX8 was active. The logger in `cl_draw_setup` deduplicates entries and has a global 64-entry limit, so absence of later lines alone would not prove absence of a call. More decisively, driving `cfx_setup` is gated by `--retail-car-fx`, and the log lacks its `retail car fx: on` initialization message. The showroom draw is separately selected by `room_visible` in `main.c` and uses `fe_showroom.c`'s FE light set; this does not establish that it drew the hand-over world car.

Retail driving submissions at `0x631879` and `0x6318dd` pass the fixed rig at `0x7f3f00`, through `0x620ae0` and `0x6162e0` respectively. The SH builder gathers world lights at `0x48ef4d`, and the normalization gate is `0x82dae4` (`0x489edf–0x48a154`). These static call sites do not identify which submission produced capture call 5624697 or prove its runtime light list or normalization flag.

A reproducible preliminary survey is `cc -O2 -Isrc tools/car_lighting_handover_probe.c src/car_lighting.c -o /tmp/car-lighting-handover -lz -lm && /tmp/car-lighting-handover "$OPENUG2_DATA"`. It evaluates `cl_draw_setup` with no world lights and both RGB normalization settings for the driving rig, fallback, and all ten FrontB records. It uses the captured A1 part-to-view matrix and a world-view approximation rounded to 0.001 from the dominant frame-2030 world matrix. Maximum absolute error covers all 40 values against A1 (some target coefficients are rounded to four decimals). Driving: normalization off gives maximum error 0.16954 and RGB diagonal sum 0.35532; on gives 0.24132 and 0.71663. The best of these no-world-light candidates is record `db050d2c`, normalization off, with error 0.13914. None meets 0.001. These numbers are approximate because the world-view matrix is rounded and the retail light gather is unknown; they are not a fit to the missing world-light contributions.

The `RGB/W ≈ 0.855` ratio cannot by itself determine the rig or normalization flag: W and RGB are normalized independently and W is computed from the pre-normalized colors. A matched runtime trace of the retail light builder, including rig pointer, normalization flag and gathered lights, or an equivalent reconstruction of the retail spatial query at the captured position, is needed before selecting a hand-over-specific rig. No hand-over lighting change is justified by these samples.

## Rear highlight investigation (2026-12-14)

The supplied OpenUG2 frame 6930 has a broad white highlight on the painted trunk, not just on the two red lamp lenses. The owner reference shows a green highlight on the trunk and red/amber lamps. The views and image sizes differ. This observation alone does not isolate a material or shader term.

A CPU assembly of the installed `DDAY_PLAYER_CAR` using the same configuration transformation as `tools/loan_parts_check.c` finds STYLE04 tail-light parts. Both sides have authored flags `0x180` (lighting and environment enabled): `d79597d6` BRAKELIGHTGLASS (69 indices each), `12c9453c` (135), `33a26cb6` CLEARPLASTIC (33), `f7fc7674` (33) and `05bc3a3c` BRAKELIGHT (180). These counts are per side. The `f7fc7674` role is not established by its hash; because the same assembly contains BRAKELIGHT, `n2_car_tail_lens` does not treat it as the emitting fallback. The numeric capture comparisons below use frame 2030, reflections off, and are not unique geometry identifications:

| Material | Captured matching group | c18 / c19 | c20 / c21 | c22.x / c23.x |
|---|---|---|---|---|
| `05bc3a3c` BRAKELIGHT | M13, calls 5625593, 5625928, 5626015 | (0.8,0.8,0.8,1) / (0,0,0,-0.663) | (0.605,0.5,0.5,0) / (-0.103,0,0,0) | 1.936 / 1.663 |
| `d79597d6` BRAKELIGHTGLASS | M22, calls 5628199, 5628228 | (0.99,0.99,0.99,1.065) / (0.01,0.01,0.01,-0.065) | (0.9716,0.962,0.9812,0) / (-0.1212,-0.12,-0.1224,0) | 5.4131 / 2.029 |
| `12c9453c` | M3, including call 5624757 | (1,1,1,0.3) / (0.004,0.004,0.004,0.7) | (0.982,0.982,0.982,0) / (-0.8294,-0.83,-0.83,0) | 1.2705 / 0.173 |
| `33a26cb6` CLEARPLASTIC | M4, including call 5624786 | (1,1,1,0.4) / (0,0,0,0.4) | (1,1,1,0) / (0,0,0,0) | 0.5093 / 0 |
| `f7fc7674` | M9 has identical computed DEFAULT constants; material identity is ambiguous | (1,1,1,1) / (0,0,0,0) | (1,1,1,0) / (0,0,0,0) | 2.8193 / 2 |
| `4c95c6f8` LICENSEPLATE | M15, call 5626232 | (1.8725,1.8725,1.8725,1) / (0.01,0.01,0.01,0) | (0.1323,0.1323,0.1323,0) / (-0.0735,-0.0735,-0.0735,0) | 4.4495 / 0.65 |

The STYLE04 census does not identify a reverse-light slice independently. The plate's capture match is numeric, not proof of its part identity, and its assembled flags were not established by this probe. Player windows and clear covers use the separate sorted glass pass in `main.c`, which does not call `cfx_setup`; its appearance is not explained by the car-FX constants in the table.

The frame-6930 log says speed 0 and held input 0, but does not print the service-brake, handbrake, reverse gear, night-mode, or per-draw uniforms. In code, night mode defaults on; `render_tail_lamp` sets a red running-light `uEmissive` when running lights are on, and selects a brighter value for braking. There is no separate reverse-light emissive control in this drawing path. However, the retail-car fragment branch returns before the general `uEmissive` addition, so that uniform cannot explain the white highlight on a draw that successfully uses `uCarModel`. The separate additive red road pool is enabled at night and is visible below the car; it is not the white trunk patch. A parked position in the retail capture does not establish pedal or gear state.

The earlier driving `cfx_setup` submitted the mesh material and fell back to DEFAULT for an unknown material; it now substitutes the selected paint light material for CARSKIN as described above. Retail paint-atlas alpha also controls the strength of the highlight (see FE-SHOWROOM.md), while driving has distinct stock, vinyl and untextured paths. The trunk material is now established from the existing log and preset; the capture does not identify the corresponding mesh or its diffuse alpha. In particular, changing the lamp emission or all car highlights would be speculative. The existing opt-in remains in place pending a matched draw and regression evidence.

Validation without a game run: `PATH=/tmp/carfx-bin:$PATH make -j4` exit 0 (target already up to date); `OPENUG2_DATA=$OPENUG2_DATA make car-lighting-test` exit 0, PASS. The local CPU parts probe exited 0. No capture data or owner image was added.

## RGB normalisation is off in retail (2026-12-23)

This supersedes the lines above that describe the port's normalisation as retail behaviour. The gate `0x82dae4` is in bss and its only direct reference in the executable is the read at `0x48f3f1`, so the RGB factor at `0x489edf–0x48a154` is never applied. The captured player-car uploads agree: the RGB norm over the ten terms is 0.684 / 0.519 / 0.642 in the idx5 frames 2004 / 2700 / 3600 (it would be 1.0), and the A1 block of frame 2030 gives 0.684. `cfx_setup` (driving, mirror, reflection, opponents and traffic) now passes `rgb_normalise = 0`, as the showroom already did (FE-SHOWROOM.md: its uploads match the main-menu capture within 0.000021). Only the W channel is still scaled to 0.8. The idx5 values were not recomputed in the port: the car poses and gathered lamps of those frames are not available as inputs.
