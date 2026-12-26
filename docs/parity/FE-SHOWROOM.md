# Front-end showroom and Quick Race Car Select

## Retail scene ownership

The decrypted runtime capture `reports/parity/car-fx/speed2-mem-mainmenu.local.bin` uses little-endian load address and length pairs. The instruction segment at `0x401000` has length `0x382000` and file payload offset `0x8`. The read-only segment at `0x783000` has payload offset `0x382010`. The data segment at `0x7e8000` has payload offset `0x3e7018`. The protected executable on disk is a separate source.

- At `0x630e40` the showroom traversal reads the car instance from slot offset `+0x08`. A null instance branches to `0x631236` at `0x630e49`.
- At `0x630e4f` it reads the draw-enable word at slot offset `+0xb64`. A zero word takes the same skip at `0x630e57`.
- The relative call at `0x631229` resolves to the renderer entry at `0x620ae0`. The slot advance starts at `0x631236`.
- The `reports/parity/retail-emu/run-fecar6` captures show the same alley and platform on Main, Quick Race Car Select and the Career submenu. Browsing advances the RSX to the Eclipse. The Eclipse remains on Main and Career after backing out. The earlier capture in `reports/parity/retail-emu/FE-CAR.md` shows the platform with an empty slot while the car resource is pending.

OpenUG2 shares the Showroom.BIN renderer across those three screens. Quick Race binds the car draw to the selected model becoming resident. The room remains visible during the preview debounce and load.

## Retail camera and turntable

- The retail loader selects `FRONTEND/PLATFORMS/SHOWROOM.BIN` at `0x57feea`. The two menu-return paths at `0x55b710` and `0x55e05c` pair `GarageMain.fng` with `UI_Main.fng`. The Quick Race path checks `UI_QRCarSelect.fng` at `0x4e211b`, resolves the GarageMain object at `0x4e2187`, then updates its displayed car via `0x4e21e7 → 0x4d8c70`.
- GarageMain creates the SelectCarCameraMover at `0x4eaec8`. At `0x4eaee3` it indexes the 48-byte default records at `0x7f6088`. The sedan record gives a turntable yaw of **305.772888°** at `0x7f608c` and a nominal full FOV of **32°** at `0x7f6094`. The class update at `0x4d8505–0x4d855b` selects the adjacent SUV camera record using byte `+0x88a` of the GLOBALB car type record. That byte is zero for RSX and Eclipse at record offsets `0x6cf730` and `0x6cffc0` in the decompressed GLOBALB.BUN.
- The call at `0x4eaf13 → 0x445500` copies the default parameters into the mover. Its update calls the view builder at `0x44d105 → 0x444de0` and writes the FOV in 16-bit turn units at `0x44d13b`. The sedan eye is **(0, −4, 1.3997)** at `0x7f60a4–0x7f60ac` and the target is **(0, 4, 1.3)** at `0x7f6098–0x7f60a0`. Executing `0x444de0` with the sedan values from the capture produced view translation `(0, 1.3497452, 4.017132)` in the retail right/down/forward basis. The platform mesh already uses the same scene coordinates. The flat DISC01 bounds in Showroom.BIN give centre `(0, 5.4377415, 0.159692)`. The retail centre-slot table read at `0x4a66d7–0x4a66dd` starts with translation XY `(0, 5.4)` at `0x7f45ac`.
- The constructor stores the initial yaw at `0x4eaf1b`. The input update at `0x4d8a60–0x4d8a7a` advances it by the input value times elapsed seconds times 60. The car transform at `0x4a68d2–0x4a69ce` applies that angle through the Z rotation routine `0x5bae60`. Executing the rotation builder at `0x5bac90` with the default angle gives the forward basis `(0.584554, −0.811355, 0)`. Retail can also change the pose after the idle timeout at `0x4d88e1`, which reads 300 seconds from `0x7f45d4`. OpenUG2 uses the default sedan pose while displaying these menus. The separate lot camera applies the executable’s quantized idle clocks (`0x57a051–0x57a0c9`); its simulation delta remains fixed-step.
- The stock PC projection at `0x5c7f50–0x5c8025` uses independent horizontal and vertical angles. Its view 1/4 branch at `0x5c7f79` reads `1.1` and `0.86956525` from `0x7a27dc` and `0x7a27d8`. Horizontal FOV is `32° × 1.1`. Vertical FOV is horizontal FOV times `height / width / 0.86956525`. At 800×600 these are approximately **35.2° horizontal and 30.36° vertical**. Running `0x5c7ec0` on these inputs gave stock projection scales `(3.1534307, −3.6863055)` with retail down-positive Y. OpenUG2 uses positive Y scale and floating-point angles. The runtime capture has WidescreenFix hooks at `0x5c7f50`, `0x5c7fe8`, `0x5c7ffa` and `0x5c801f`. The stock instructions for the projection probe came from the unprotected retail executable in the Wine install.
- The reference Wine install has `FixFOV=1` and `Scaling=0`. The WidescreenFix view 1/4 hooks use aspect normalization at preferred VAs `0x100665d9–0x1006660c` and vertical factors at `0x10121b60` and `0x10121b68`. The direct RSX draw at `0x669035` gives positive GL scales `(3.1534307, 3.8433506)` at 800×600 from the c10 and c11 row lengths. OpenUG2 holds that vertical scale and normalizes horizontal by the reference width/height ratio. The c12/c13 depth rows give the 0.5 near plane, and view 1 selects 15000 at `0x5c7f0a`.

## Career submenu Eclipse placement

- The direct Eclipse draw uploads c10–c16 at `0x669035` and draws through `0x5cf7c9`. Record 3396 of the retail Career trace in `build/halo-parity/bumper-retail/retry/tap.bin` gives c14–c16 translations `(0.01207781, 0.97382367, 9.43318748)`. Inverting the sedan view from `0x444de0` gives scene XYZ `(0.01207781, 5.4445904, 0.3084)`. The c10/c11 row lengths are `(3.1534307, 3.8433506)` at 800×600, and the rotation agrees with the default sedan yaw.
- The slot path `0x4a66a4 → 0x5b5350` obtains the fitted car record. At `0x4a66ad–0x4a66c2` it seeds the vertical placement with the difference of fitted fields `+0x20` and `+0x18` plus the 0.15 m at `0x7f45a8`. It loads slot XY at `0x4a66d7–0x4a66dd`, builds the yaw transform at `0x4a69ce`, and writes the resolved placement to the slot at `0x4a6e79–0x4a6e85`. The wheel heights use the same 0.15 m plus the four runtime hub values at `0x4a6a6f–0x4a6a81`, `0x4a6ade–0x4a6aea`, `0x4a6b52–0x4a6b5e` and `0x4a6bdf–0x4a6beb`. The front steer input is 30° at `0x7f45a4`, read by `0x4a6e8b`.
- In the same capture, wheel uploads 4291, 4336, 4381 and 4426 give absolute hub heights 0.4884 m front and 0.4784 m rear. Relative to the body XY and in its yaw basis, their hub XY pairs are `(1.176972, 0.812830)`, `(1.268709, −0.817716)`, `(−1.260426, −0.837025)`, and `(−1.260181, 0.831699)`.
- OpenUG2 previously combined the DISC01 centre height (0.159692 m) and the parked driving stance (approximately 0.070 m), putting the body at approximately 0.2297 m. The 0.0787 m shortfall projects to about 10 px at the captured depth. The shared Showroom.BIN now uses the captured Eclipse slot and hub transforms with stock wheels. The contact quads continue to use the disc plane.

The 800×600 local pairs and measurements are in `build/halo-pose`. The no-glow captures suppress the final streak add while keeping the grading pass. Normalized luminance-gradient correlation over the car region (208, 260) to (695, 410) compares each no-glow frame to retail. Registering the local lamp neighbourhoods moves the measurement centres from (507, 397) and (640, 388) to (510, 385) and (642, 377). The halo radii use the 90th percentile of pixels with at least 16 levels of luma gain in the existing below-lamp sectors.

| Capture | Edge offset vs retail (px) | Left radius (px) | Right radius (px) |
| --- | ---: | ---: | ---: |
| Retail | (0, 0) | 23.86 | 27.03 |
| OpenUG2 before | (−2, +10) | 22.36 | 30.45 |
| OpenUG2 after | (−1, −1) | 22.36 | 29.41 |

### Eclipse Career halo at the corrected ride height

The last row above propagates the earlier local lens landmarks. A fresh capture from `3929fbb` in `build/halo-pose/current` reproduced both local PNGs byte for byte. Registering the retail no-streak frame directly to the corrected local no-glow frame gives a shift of (−1, −1) in both lens neighbourhoods. The 25×17 gradient windows have correlations of 0.610 (left) and 0.539 (right), and the registered local centres are (511, 384) and (640, 379). The same paired frames and 16-level threshold give the following results.

| Lens registration | Left p90 px (area) | Right p90 px (area) |
| --- | ---: | ---: |
| Retail landmarks | 23.86 (267) | 27.03 (369) |
| Earlier local landmarks propagated across the ride-height change | 22.36 (241) | 29.41 (411) |
| Local landmarks registered directly to retail | 23.41 (259) | 27.69 (376) |

- In the Eclipse Career pair, the live gate at `0x8a1c68` is zero. The branch at `0x61ace7` bypasses the socket flares, including the size and facing calculations at `0x49129d–0x491399`. The gain at `0x7875b8` was 80 for the lit frames and zero for the paired no-streak frame.
- The Career trace first downsamples and blurs the ungraded scene through `0x5cb834 → 0x5cc8b0` and `0x5cb849 → 0x5cc9a0` (records 5031–5152). The separate glow composite at `0x5cb9d0 → 0x5cccd0` is skipped. Records 5171, 5188 and 5206 grade the full-resolution scene before streak extraction overwrites the half-resolution blur target at record 5262.
- In the Eclipse Career draw trace at `build/halo-parity/bumper-retail/retry/tap.bin`, record 5240 is the single-tap downsample from `0x5cca25` and record 5262 is the extraction from `0x5cca40` with PS constants 129/510 and RGB 150/255. Records 5292–5382 confirm two horizontal/vertical pairs, with offsets of ±1 and ±3 half-resolution texels and weights of 1/3 and 1/6. The quad UVs include the D3D pixel-centre compensation from `0x5c6042/0x5c6064` and `0x5c6ccf/0x5c6cf1`. Record 4992 decays history with ARGB `0xff785aaa` from `0x5cbb57` and zero additional UV offset. Record 5418 subtracts the source at 160/255 through `0x5ccb2c`, record 5451 adds the result to history at 80/255 through `0x5ccba5`, and record 5482 composites through `0x5ccbf0`.
- Applying the same CPU streak model to each no-glow frame at the registered centres predicts 22.61/28.58 px (retail input) and 23.54/27.69 px (local input). The model reproduces the local measurement to 0.13 px and has larger residuals against the retail capture. Direct lens registration accounts for 1.72 px of the original 2.38 px excess on the right. The remaining −0.45/+0.67 px offsets are unresolved.

## Quick Race UI assets

`FRONTEND/FrontB.lzc` contains `UI_QRCarSelect.fng` at chunk `0x507c80`. The filter text is GUID `0xe694b` (name hash `0x3e81de59`). The open filter is English language key `0x6b68362c`, “All Cars”. The make and model images are GUIDs `0xdcac4` and `0xdcac7`. The make tile uses the lot's GLOBALB car-record make lookup (`0x511e60`, lot image binding at `0x4afe16`/ `0x4afe6c`). The model tile carries authored RGB `50, 50, 50`.

The QR package supplies the Customize string key `0xa53039a3` on GUID `0xe471b`. The PC footer uses `UI_PC_Help_Bar.fng` from `GLOBAL/GlobalB.lzc` (chunk `0x787080`). Its 144×24 pills have these authored centres on the centre-origin 640×480 canvas, with the labels as shown in `run-fecar6/carsel-rsx.png`.

| Label | Centre | Image name hash | Text name hash |
| --- | --- | --- | --- |
| Customize | (−72, 203) | `0x62376d1b` | `0xb8a7c6cf` |
| Back | (76, 203) | `0x62376d1a` | `0xb8a7c6ce` |
| Continue | (223, 203) | `0x62376d19` | `0xb8a7c6cd` |
| Quit Game | (223, 226) | `0x62376d18` | `0xb8a7c6cc` |

OpenUG2 routes Customize to its Garage for the resident selection and returns to Car Select when the Garage closes. Back and Continue use the existing Quick Race transitions. Quit Game uses the existing front-end quit request.

## Quick Race stock paint

- The QR controller fetches the selected showroom DB record at `0x4e2141–0x4e2160` and copies the assembled preview into the GarageMain car at `0x4e21cb–0x4e21e7`. The stock record vtable at `0x79aadc` dispatches its assembly method to `0x503a80`. The zero argument at `0x4e215c` reaches `0x637040` through `0x503aac`. The stock rebuild also calls `0x637190` at `0x4e2846`. That wrapper passes zero to `0x637040`, whose slot `0x3f` branch reads the base-paint key from car-type offset `+0x84c` at `0x6370b6`. The alternate `+0x850` read at `0x6370be` requires a nonzero argument.
- RSX's GLOBALB chunk `0x34600` record at `0x6cf730` supplies `0x2d392eeb`. The `0x34604` parts row at `0x71c750` resolves that key to **GLOSS_L2_COLOR09**, RGB **12, 48, 100**, light material **REGPAINTBLUE** (`0x827d95a1`). The stock preview uses the car-type base paint. OpenUG2 previously displayed the generic silver RGB for this selection. It now resolves the stock key through the paint catalog on Quick Race Car Select.

## Car lighting and reflections

- GarageMain selects the light set at `0x4eae1e`, with the SHOWROOM string at `0x4eae72`. FrontB light-set chunk `0x0003b700` at decompressed offset `0x4ac280` contains three camera-relative lights for SHOWROOM. Each row gives heading, elevation, RGB and intensity. The SHOWROOM values are `149, 100, (.90,.80,1), .40`, `303, 36, (.94,1,1), .50` and `76, 22, (1,.95,.90), .50`.
- At `0x620ff3` the showroom renderer calls SH builder `0x48ed60` with a null object transform to build world coefficients. At `0x621021` it calls `0x48f660`, which transforms the polynomial through `0x48e6c0` and sets the local eye through `0x48a6a0`. OpenUG2 builds the world polynomial, rotates its linear vector and quadratic form into part space, then uploads the result. Building a new polynomial from already-rotated lights applies the retail half-weight YZ coefficient in a different basis. The eye stays in object space and the FE clamp is **2.78 to 8.0** (`0x78d790–0x78d794`).
- At `0x5cf54e → 0x5bd4a0` retail builds the minimum and range pairs from the GLOBALB `0x135200` material records. The environment terms carry the 0.5 multiplier at `0x5bd578`, and the reflection gate reads `g_CarEnvironmentMapEnable` at `0x5bd610`. The `IDI_CAR_FX` envmap vertex shader multiplies SH into diffuse **RGB only**. Its c24 halves the vertex diffuse and specular terms. The matching pixel shader at resource offset `0x3448` applies `mul_x2` to the cube product, the diffuse texture product (including alpha), and the combined highlight times that alpha, at `0x358c`, `0x35ac` and `0x35bc`. The last doubled highlight and the doubled diffuse RGB are added before blending. The same diffuse product's alpha supplies the output alpha.
- The cube loader at `0x5b9910` resolves XPOS, XNEG, YPOS, YNEG, ZPOS and ZNEG in that order and copies the level-zero bytes at `0x5b9a1f`. Retail also builds a separate cube-capture view. At `0x61ac46–0x61ac68` retail adds `(0, 0, 0.95)` from `0x803e50` to the displayed car origin. The call at `0x61ac7d → 0x5c3450` builds an eye-to-target view with that point and stores it at `0x871b50` via `0x5c356b`. For the stock RSX car draw, the captured VS c14–c16 match the display WorldView rows. OpenUG2 uses the display basis in retail right/down/forward axes and applies the environment map setting.
- The front-end platform load formats `FRONTEND\PLATFORMS\%s.BIN` at `0x4a7224` and refreshes the cube at `0x4a7316`. The Showroom platform TPK starts at file offset `0x1cd780`. Its face headers run from `0x1cd898` through `0x1cdb04`. All six 256×256 BGRA level-zero payloads are byte-identical to those in the standalone Showroom environment pack. The renderer reads the embedded cube of the active platform.
- Light-material registration calls `0x5bb5b0` at `0x48e0b7`. The WINDSHIELD branch at `0x5bb62b–0x5bb648` overwrites GLOBALB's `(.697, .082)` diffuse alpha endpoints with `(.3, 1)` from `0x7ff060` and `0x7ff070`. This changes both the reflection mask and the glass blend. WINDOWMASK and MOLDINGS share that entry. HEADLIGHTGLASS takes `(.4, .8)` from `0x7ff080/0x7ff084`. The windshield Environment Min and Max from GLOBALB.BUN material payload `0x65c0` are `.9` and `.108` before the executable's half scale, with power `1.4` at payload offset `+0x7c`.
- GLOBALB.BUN material payloads `0xbd8` (CHROME), `0x24c8` (MAGCHROME) and `0x2570` (MAGGUNMETAL) give the RGB environment scales `1.14 → 1.08`, `.518 → .278` and `.235 → .046` before `0x5bd578–0x5bd5ba` halves them. The stock RSX wheel slice has MAGGUNMETAL (`0x12049251`). The replacement-rim path can substitute a wheel light material for MAGCHROME or MAGGUNMETAL at `0x6277cc–0x62786e → 0x48d860`. The showroom keeps the data-driven material per range, including CHROME on the lamp housing and exhaust. REGPAINTBLUE at payload `0x4c28` uses diffuse alpha `.993 → .165`, environment scale `.406 → .446` with its authored RGB and power `.262`. The retail paint remap at `0x6231a8` targets CARSKIN (`0xd6d6080a`).
- The Eclipse keeps its stock paint in the Career showroom after leaving Quick Race Car Select. The BASE_PAINT read at `0x6370b6` resolves GLOBALB car record `0x6cffc0 + 0x84c` to `0x2d392ee4`, RGB `(164, 164, 155)`, and REGPAINTWHITE (`0xd3a9e9fa`). The Career body draw returning to `0x5cf7c9` uploads VS c18 `(1.079, 1.079, 1.045551, 1)`, c22 `3.0074`, and PS c0/c1 RGB `.048`/`.222`. OpenUG2 now resolves the stock record in the shared showroom when there is no saved or preset paint.

### Main-menu RSX lighting

The decrypted image at base `0x400000` selects SHOWROOM at `0x4eae72`, hashes the name at `0x4eae77`, calls the light-set lookup `0x48a2d0` at `0x4eae82` and stores its result in the GarageMain car at `0x4eae91`. The loader checks chunk ID `0x0003b700` at `0x48a284`. The three SHOWROOM rows start at record offsets `+0x20`, `+0x3c` and `+0x58`. Their camera-relative flags, angles in degrees, RGB and intensities are:

| Flag | Heading | Elevation | RGB | Intensity |
| ---: | ---: | ---: | --- | ---: |
| 1 | 149 | 100 | (0.90, 0.80, 1.00) | 0.40 |
| 1 | 303 | 36 | (0.94, 1.00, 1.00) | 0.50 |
| 1 | 76 | 22 | (1.00, 0.95, 0.90) | 0.50 |

The FE call at `0x620ff3` builds world-space harmonics through `0x48ed60`. The angle conversion at `0x48ede0–0x48ee08` offsets heading by 180 degrees and uses 90 degrees minus elevation. The conversion at `0x48a310–0x48a37e` quantizes angles in 1/65536 turns before evaluating sine and cosine. In light-set axes this gives direction components −cos(elevation) cos(heading), −cos(elevation) sin(heading) and sin(elevation). The camera-relative path at `0x48ee15–0x48eef3` permutes those components to right, down and forward as (−y, −z, x) and rotates into world space. The RGB intensity products are at `0x48eef3–0x48ef37`. The luminance channel uses RGB weights (0.29, 0.54, 0.17) at `0x48f2be–0x48f2d2`. The harmonic accumulation call at `0x48f3d4` adds a −0.05 contribution from the opposite direction (`0x489b31–0x489b88`, constant `0x78d948`). The normalization call at `0x48f3fe` receives the RGB normalization flag from `0x82dae4` and the luminance normalization target of 0.8 from `0x7f39c0`. The build uploads ten vectors from context offset `+0x120` at `0x5bd456–0x5bd461`. The part transform at `0x621021 → 0x48f660` rotates the coefficients and sets the local eye. The FE eye clamp at `0x48a7c6–0x48a838` uses 2.78 and 8.0 from `0x78d790` and `0x78d794`.

`IDI_CAR_FX` resource offsets `0x3604` (VS) and `0x3448` (PS) identify the shaders. VS c0–c9 hold the constant, XX, YY, ZZ, XY, XZ, YZ, X, Y and Z harmonic terms. VS c10–c13 hold the clip transform, c14–c16 the view rows and c17 the local eye. VS c18/c19 hold the diffuse minimum and range, c20/c21 the specular minimum and range, and c22/c23 the specular and environment powers. PS c0/c1 hold the environment minimum and range. The executable material upload at `0x5bd4a0` forms min/max products from GLOBALB chunk `0x135200` and converts each maximum to a range. The environment products are halved at `0x5bd578–0x5bd5fc`, with reflection gates at `0x5bd5c7–0x5bd620`. Specular power is scaled by 1.1 at `0x5bda53–0x5bda5f`; environment power is uploaded directly at `0x5bda79–0x5bda96`. VS c24 sets the facing floor to 0.01 and applies half gain to the vertex diffuse and specular colors. PS offsets `0x358c`, `0x35ac` and `0x35bc` double the cube product, diffuse RGBA product and alpha-weighted highlight, respectively.

The 640×480 main-menu capture uploads the same direct RSX paint and pose as Quick Race Car Select. The constant calls return to `0x669035` and `0x66903d`, with indexed draws returning to `0x5cf7c9`. VS c17 is (6.456305, −4.639528, 0.889327, 1). The actual body upload has c14–c16 translations (−0.011558, 0.926277, 9.432596). The mirrored upload has c15.z +0.999923. The direct upload has −0.999923. The direct headlamp-cover draws at `0x5cf7c9` use the same shader, source-alpha / one blending and depth writes disabled. Their c18 alpha is 0.4, and PS c0 RGB is (0.399500, 0.425468, 0.403495). The installed RSX diffuse sheets have keys `0x55fd3e06` and `0xb4c4ff5f`.

| Register | Direct RSX paint value at `0x669035` or `0x66903d` |
| --- | --- |
| VS c0–c9 red | (0.283879, −0.054067, 0.054067, 0.095991, 0.200929, 0.049483, −0.091852, 0.184748, −0.069220, 0.431915) |
| VS c18 | (0.662000, 0.655380, 0.671930, 0.993000) |
| VS c19 | (0.410000, 0.416620, 0.251062, −0.828000) |
| VS c20 | (1.000000, 1.015000, 1.038000, 0) |
| VS c21 | (−0.365200, −0.406000, −0.458400, 0) |
| VS c22 / c23 | 5.720000 / 0.262000 |
| PS c0 | (0.231014, 0.220255, 0.193662, 0) |
| PS c1 | (−0.008014, 0.002745, 0.029338, 0) |

The managed cube read from `0x87088c` in Main has the same six level-zero payloads as the Quick Race Car Select cube and the installed Showroom.BIN cube. The OpenUG2 direct-body uploads differ from the main-menu capture by at most 0.000021 across the SH terms, 0.000021 across the view rotation and 0.00000002 across the material constants at the calls above. The maximum local-eye component difference is 0.00808.

### Texture slots of light covers and kit skin

A car's meshes name generic slots (`HEADLIGHT_GLASS_LEFT` and so on). `0x638504–0x6385fe`
and `0x636840–0x636ab6` replace each by the texture of the fitted part, whose names
`0x631e20–0x632755` builds: the lamp part's name plus `_OFF`, or `_GLASS_OFF` for its
cover. The covers are mostly black sheets added over the lamp. The port drew them
untextured on every car but the RSX, that is opaque white, and so fed the glow.

Texture slot and light material `a7366ae6` mark the kit skin: bumpers, skirts and the
cladding of stock cars. It takes the paint material (`0x623434–0x623446`) and the body
skin (`0x636918`). It was drawn with the white default material. Only a carbon kit tells
the two apart (`0x634afb–0x634e63`): bumpers and wide panels turn wholly to carbon,
skirts and doors on their kit skin alone.

## Headlamp flare pass

- The FE renderer calls `0x61ace0` at `0x5cac9c`. Its slot checks at `0x61ad32–0x61ad56` precede `0x61ad6c → 0x615630`. `0x620548–0x6205ac` creates type-zero flares for sockets `0x9db90133` and `0xd09091c6` from the geometry markers. The stock RSX markers are at file offsets `0x6c090` and `0x6c0e0`. The FE submission goes through `0x6159de → 0x490920` with mode zero.
- `0x491231` indexes the two layer definitions at `0x7f3a30` and `0x7f3a5c`. Texture lookup uses `0x4908f0` and the hashes at `0x7f39cc`. GLOBALB supplies **HEADLIGHTFLAREINNER** and **HEADLIGHTFLAREOUTER**, each with additive blend flag 2 and depth-write flag 0. `0x49129d–0x491399` applies the facing power, interpolates the size, selects the depth scale, and packs RGB and doubled alpha for the two quads. `0x5c80ad` stores the depth divisor `256 / tan(nominal FOV / 2)`. The mode-zero rotation scale at `0x491407–0x491414` is 240 degrees times projected depth divided by viewport width. The draw goes through `0x491824 → 0x5c7e80`.
- `0x4911eb–0x49124b` derives the initial scale by dividing unshifted view-space depth by the divisor. `0x49130f–0x491323` compares the raw depth with the layer minimum and substitutes that minimum only if the raw depth is smaller. `0x491327–0x49134e` caps the selected scale at the layer maximum and applies it to quad size in world units. `0x4912f1–0x49130a → 0x43d0c0` offsets the quad centre toward the eye.
- OpenUG2 uses the selected geometry’s sockets and the source layer sizes, colours, offsets and facing powers where flare submission is enabled. The shared menu showroom clears the socket-flare gate and retains the Light Glow composite. Retail's `0x8a1c68` was zero on the RSX Quick Race Car Select and Eclipse Career screens. In the Eclipse Career capture, zeroing the FE streak gain at `0x7875b8` isolated the post-process spill in a paired frame.
- The front-end call at `0x61ad58–0x61ad6c` passes null racing state. The headlight gain is `1` at `0x7a6680` through `0x615725/0x61588a/0x6158c0`. The `.85` value at `0x7a6684` feeds the other flare slots. Retail initializes the inner facing power to `2.8` at `0x61aee4` for the main FE view. The layer records contain size ranges `0 → 64` and `28 → 28`, facing powers `2.8` and `3`, eye offsets `.8`, and depth clamps `.01 → .048` and `.01 → .015`. Mode zero fades between squared distances `32000` and `40000` from `0x78d798/0x78d79c`.

## Overbright and light streaks

- Retail registers `g_OverBrightEnable`, `g_LightGlowEnable` and `g_LightStreaksEnable` at `0x5bed1b`, `0x5bec45` and `0x5bec18`. The retail reference registry enables all three. `0x5cb768–0x5cb785` selects the combined path, with a separate flare draw at `0x5cbc76` and a filter/composite at `0x5cba14 → 0x5cca00`. The call at `0x5cb31f` is gated by Motion Blur.
- The overbright extraction at `0x5cca40/0x5cca61 → 0x5c5f70` uses `IDI_OVERBRIGHT_FX` PS bytecode at resource offset `0xcd8`. Its `mad_x4_sat` at resource offset `0xe34` subtracts the offset, multiplies by four and clamps. The shader multiplies that result by a greyscale dot product and squares it. The capture's `129` at `0x7ff10c` is scaled by `1/255 × .5` at `0x5c6426–0x5c643c`. RGB greyscale weights are each `150/255` at `0x5c63eb–0x5c6402`. Retail updates the offset via `0x5bc180 → 0x5bc100`, using the FE input `.45` at `0x7a20a8` and the response constants at `0x7ff0fc/0x7ff100`, `0x800b90` and `0x7ff120/0x7ff124`.
- Half-resolution targets are allocated at `0x5bbb49–0x5bbb8f`. The filter applies two horizontal/vertical pairs (`0x7ff110`, `0x5cca69–0x5ccac1`). The weights and pixel offsets in the `0x7ff1cc` and `0x7ff19c` tables are `1/3` at ±1 and `1/6` at ±3. `0x5ccae5–0x5ccb2c` reverse-subtracts the half-size source with FE factor `160/255`. `0x5ccb59–0x5ccba5` adds the remainder with FE factor `80/255` at `0x7875b8`.
- In the earlier 800×600 Eclipse Career comparison, the measured retail spill radii are 23.86 and 27.03 px. OpenUG2 with socket flares gated off measured 28.44 and 30.74 px before resolving stock paint, and 23.03 and 30.39 px afterwards. Applying the same CPU glow model to the original OpenUG2 graded frame gives 28.46 and 31.06 px. The raw frame gives 27.33 and 30.84 px. Disabling only vertex specular in the local diagnostic gives 24.35 and 30.34 px from the graded frame. Disabling only the cube contribution gives 27.34 and 30.38 px. The stock paint mismatch accounts for the excess at the left lamp. The right spill radius exceeded retail by 3.36 px before the ride-height and lens-registration updates above.
- The keys-only RSX capture behind Quick Race Game Options in `build/fe-showroom/continuation/pass/draw-state.txt` shows the streak target at `0x86ff70` surviving across frames. The quad from `0x5cbb91` uses ZERO / BLENDFACTOR with ARGB `0xff785aaa` from `0x5cbb57`, retaining RGB `(120, 90, 170) / 255`. Records 12480–12485 contain no flare draws. At `0x5ccba5` the filtered overbright adds to the target, and `0x5ccbf0` adds its texture `0x86f2e4` at unit gain before UI rendering. OpenUG2 retains and composites the same colour history. The dynamic offset and flare submissions into the streak target outside the captured Quick Race frame remain outstanding.
- Records 12657, 12674 and 12692 apply gain, saturation tint and cool tint before extraction. Their `IDI_SCREENFILTER_FX` PS offsets are `0x3600`, `0x2d70` and `0x2484` (`pass/shaders.txt`). The gain lookup uses luminance weights `(.30, .59, .11)` from the first shader. Retail fills a 32×32 lookup at `0x5bbe80` using gain `0.247999966` from the live `0x7ff14c–0x7ff158` and pivot `0.4` at `0x7ff7ac`. The curve at `0x5bbdb0` uses `s = (1 − x/pivot) × (1/gain − 2)`, with `x/(1+s)` below the pivot and `(x−s)/(1−s)` above it. Record 12674 uploads saturation `0.4` and RGB tint `(.105, .105, .105)`. Record 12692 uploads cool blend `0.2`, and the 1×256 blue lookup generation at `0x5bc07a–0x5bc0c7` uses `0.45` at `0x7ff18c`. OpenUG2 applies these operations together before the Light Glow filter. It evaluates the blue curve directly and rounds the gain and saturation results to their intermediate 8-bit precision.

### IDI_CAR_FX setup and remaining renderer differences

The runtime effect descriptor at `0x7ffb0c` pairs `fx\car.efx` at `0x7a2bd4` with `IDI_CAR_FX` at `0x7a2bc8`. The extracted effect names `car_fixed_envmap` at resource offset `0x1120` and `car_fixed` at `0x1538`. The live RSX program pair matches the environment technique at offsets `0x3604` and `0x3448`. The draw dispatcher calls the transform setter at `0x5cf526 → 0x5bdaa0`, lighting at `0x5cf53a → 0x5bd140` and material setup at `0x5cf54e → 0x5bd4a0`. The active effect pointer is read from `0x870910`. The shader constant tables at resource offsets `0x360c` and `0x3450` identify the register assignments listed above.

| Input | Retail source | OpenUG2 showroom |
| --- | --- | --- |
| Light direction and RGB | FrontB light set selected at `0x4eae82`. Camera-relative orientation at `0x48ee15`, RGB × intensity at `0x48eef3–0x48ef37`. Local world lights are gathered at `0x48ef4d → 0x48e3d0`. | Uses the FrontB lights and rotates the assembled SH into part space. The builder includes only the three authored directions. |
| Ambient and specular lighting | VS c0 is the constant term of the SH accumulated at `0x4895e0`. VS c0–c9 supply diffuse RGB and reflected-vector RGB/luminance. The resource lists AmbientCoeff at `+0x360` and in state expressions at `+0x2028` and `+0x2a90`. The active VS/PS constant tables have no independent ambient register. | Evaluates the same ten terms for both directions. RGB normalization follows the captured setting of zero at `0x82dae4`. |
| Diffuse, specular and environment parameters | GLOBALB light-material floats at record `+0x30`. Setup forms the diffuse vectors at `0x5bd4b1–0x5bd520` and specular vectors at `0x5bd524–0x5bd568`. The environment vectors use 0.5 from `0x784260`. Specular power multiplies record `+0x58` by 1.1 from `0x800b94` at `0x5bda53`. Envmap power comes from record `+0x7c` at `0x5bda79`. | Uses the same products and powers. The captured RSX paint and windshield material vectors match. |
| Paint selection and mask | Stock BASE_PAINT at car record `+0x84c` via `0x6370b6`. The part supplies the light material substituted for CARSKIN at `0x6231a8`. RGB and GLOSS come through the s1 atlas built at `0x611f10`. | Uses the reconstructed atlas for resolved base paints and vinyl stacks on CARSKIN draws. Atlas draws sample diffuse alpha at resource offset `0x35ac`. Uniform and separate decal draws use the selected part’s GLOSS byte divided by 255 as the base alpha, or 1 without a resolved part. |

- **Angle conversion.** The previous builder evaluated unquantized angles. It now applies the offsets from `0x48ede0–0x48ee08` and the turn-unit truncation from `0x48a317–0x48a376`. Executing `0x48a310` from the capture with an adjusted heading of 180° and polar angles of 0.004°, 0.006° and −0.006° gave X components of 0, −0.0000958738 and +0.0000958738. OpenUG2 uses standard sine and cosine on the quantized angle. Retail evaluates a polynomial at `0x43c390`, so numerical identity is unverified.
- **Missing light set.** On a missing key or empty table, the lookup returns the record at `0x7f3e10` via `0x48a300`. The retail executable (SHA-256 prefix `f9dd86c054878ce6`) stores the lights at `0x7f3e30`, `0x7f3e4c` and `0x7f3e68` (file offsets `0x3f3e30` through `0x3f3e83`). The three lights are camera-relative and white, each with intensity 0.2 and heading/elevation pairs (149°, 100°), (303°, 36°) and (76°, 22°). OpenUG2 uses these lights when light materials are available and the requested platform set or the entire FrontB light-set table is missing.
- **Per-draw material gates.** The range table loader at `0x5cc2dd–0x5cc2ef` points into the aligned `0x134B02` payload. Submission reads each 60-byte range's flags at `+0x38` (`0x5c5ba1`, stride at `0x5c5bc3`), queues them at `0x5cebdf` and passes them to material setup at `0x5cf549–0x5cf54e`. Installed RSX GEOMETRY.BIN has `0x4080` at file offset `0x9bc4` and `0x4180` at `0x9c3c`, confirming both lighting-only and environment-enabled ranges.
- Executing retail `0x5bd4a0` through the gate output at `0x5bd6e8` with material floats 1 through 28 confirmed that `0x4080` zeros both environment vectors and `0x4180` retains environment minimum RGB `(231, 241.5, 252)` with `0x870cb8` enabled. The synthetic `0x100` case zeros both diffuse and both specular vectors with that global enabled. Clearing the global restores diffuse and specular and zeros environment. These branches are at `0x5bd5c7–0x5bd6e0`. OpenUG2 keeps ranges with different gate bits separate through body, wheel, rim and glass submissions. Generated meshes and untrusted ranges use the previous scene-level reflection policy. The alternate fixed path at `0x5bd6f1–0x5bd8fa` remains outstanding.
- **Pixel alpha and precision.** The active resource shader outputs the diffuse product's alpha at `+0x35dc` through the co-issued alpha move. The showroom substitutes one for surfaces it marks opaque and uses floating-point intermediate products. The opaque alpha substitution and the D3D9 precision differences have no isolated frame measurement.
- **Driving scope.** The showroom uses the IDI_CAR_FX equations. The driving renderer sets its own gloss, specular gain and clearcoat in `src/main.c:13211`. The retail car material dispatcher at `0x5cf54e` is the reference for that comparison. The driving path was outside the tested showroom subset.

### Stock RSX paint reflection mask

- A direct stock paint draw returning to `0x5cf7c9` uploads REGPAINTBLUE at `0x669035` and `0x66903d` and binds its diffuse texture to s1 through the call returning to `0x668db4`. Level-zero readback of that bound texture gives a 512×512 A8R8G8B8 atlas. Exactly 218,360 of 262,144 texels are RGBA **(12, 48, 100, 128)**. The alpha range is 79–255. The sampler updates returning to `0x668d6d` set linear minification and magnification on the cube, and anisotropic minification and magnification on the diffuse atlas.
- In `IDI_CAR_FX`, `0x3570` samples the diffuse atlas. `0x35ac` computes twice the diffuse texture times interpolated oD0, including alpha. `0x35bc` multiplies the sum of environment and specular by twice that result's alpha. Substituting alpha 255 for alpha 128 therefore multiplies both highlights by **255/128** on the flat paint texels at the same facing term.
- Base paint part `0x2d392eeb` at GLOBALB.BUN file offset `0x71c750` resolves `GLOSS` to **128** at `0x6f9ee8 + 4`. Retail looks up `GLOSS` at `0x61d84c–0x61d867` and packs it into the alpha byte with RGB at `0x61d86e–0x61d87d`. The atlas compositor call at `0x61ddf0 → 0x611f10` fills the level-zero base at `0x61204f–0x612079`.
- Stock texture keys come from the suffixes selected at `0x612bff` and `0x612ccf`. RSX TEXTURES.BIN has **RSX_DOORLINE** (`0x7a671257`, payload `0x4740`) and **RSX_DOORLINE_MASK** (`0xe1759142`, payload `0x6b8c0`). The compositor reads the mask's green byte at `0x6120eb`. At weight zero it leaves the base texel, and at weights 128 and above it writes the overlay via the branch at `0x612161–0x612168`. For intermediate weights, `0x612184` scales the mask by 1/128 from `0x787af0`, and `0x6121da → 0x611b00` uses the per-channel truncation and sum at `0x611e27–0x611ea9`. The resulting per-channel formula is `(base × (128 − m) >> 7) + (doorline × m >> 7)` with `m = min(mask.g, 128)`. Reconstructing from the installed paint part and the two installed textures matched all **262,144** RGBA texels read from s1 at the `0x5cf7c9` draw.
- The selected paint supplies the packed base at `0x61d86e–0x61d87d`. The fill at `0x61204f–0x612079` precedes the doorline blend, which sums both weighted alpha bytes at `0x611e96–0x611ea9`. OpenUG2 now builds the same RGBA atlas for a selected non-stock paint without vinyl. With GLOSS 65 and doorline alpha 131, mask greens 0, 64 and 200 produce atlas alphas 65, 97 and 131. Executing retail `0x611b00` under x86 emulation with base RGBA `(13,49,101,65)`, overlay `(11,21,31,131)` and equal weights returned `(11,34,65,97)`. The focused test exercises those bytes through the atlas selector and checks the partial-coverage highlight in the showroom shader.
- The [paired captures](MAIN-MENU-COMPARE.md#stock-paint-alpha-diagnostic) measure the effect of replacing OpenUG2's untextured stock paint alpha with the dominant retail atlas value.

### Vinyl atlas layers and remapping

- Retail resolves the vinyl's `_MASK` at `0x61dafa–0x61db19`. Vinyl records occupy slots 1–4 at `0x61d9e3–0x61da34`, and the doorline occupies slot 5 at `0x61dac8–0x61dade`. The 32-bit compositor walks those records in order at `0x6121f9–0x612215`. For an artwork record with REMAP zero, `0x6120e0–0x6120f3` reads its BGRA texel and the mask's green byte. The blend at `0x612161–0x6121e2` applies the same two truncated products as the doorline to all four channels. Mask green 128 or greater copies the artwork alpha.
- Installed 350Z VINYLS.BIN contains the indexed artwork `350Z_ART_F_6` (`0xc06cd071`) and `350Z_ART_F_6_MASK` (`0x23682f9c`). Mask palette entries 0, 1 and 9 have green bytes 0, 5 and 255 respectively, with alpha 255 in all three entries. OpenUG2 expands these authored palettes for uncoloured ART_F presets and composes vinyl before the doorline. The showroom shader then samples the atlas alpha for the highlight.
- Executing retail `0x612093–0x61221b` with paint RGBA `(13,49,101,65)`, vinyl `(129,23,134,255)` and mask green bytes 0, 64, 128 and 255 produced alphas **65, 159, 255 and 192**. The last texel included a subsequent doorline blend at green 64 with doorline alpha 131. With the same base paint and installed 350Z artwork, mask and doorline inputs, the showroom atlas matched all **262,144 RGBA texels** from that executed retail loop. The focused paint test checks the synthetic blend bytes and the partial-coverage highlight.
- Retail reads the part's TEXTURE at `0x61d654–0x61d6b8` and REMAP at `0x61dbad–0x61dbe1`. Installed GLOBALB.BUN row `0x71f8b2` names TEARS_804 via string offset `0x6e6ab8` and sets REMAP to 1 via attribute `0x6f6368`. Row `0x720e30` names ART_F_6 and sets REMAP to 0 via `0x6f8d80`. The showroom resolves these attributes for career selections.
- The 32-bit routine applies the artwork's R, G and B weights to the three respective selected paints at `0x6120f9–0x612159`. Retail packs paint RGB and GLOSS at `0x61dc01–0x61dc8b`. An empty paint slot supplies its RGB basis color with zero alpha at `0x61dc8f–0x61dc96`. At `0x611e07–0x611e94`, weights at or below 1/255 are skipped, RGB sums truncated products, and alpha takes the maximum of the weighted GLOSS bytes. The outputs clamp to bytes at `0x611ebb–0x611efc`. Each remapped texel then uses the same mask-green blend as an authored texel.
- The showroom composes the four saved or preset slots in order. Retail suppresses duplicate part selections at `0x61da10–0x61da1a` and blends the doorline after the vinyls. A 350Z atlas built from the three layer selections and paint keys in installed DEMO_PRESET_2 (GLOBALB.BUN row `0x772d20`) matched all **262,144 RGBA texels** from executing `0x612093–0x61221b` with the same decoded inputs. The focused test covers channel order, RGB clipping, max-alpha remapping, overlapping masks, doorline order and the shader highlight. The retail indexed output path at `0x61dde4 → 0x612280` and the world-rendered shop and driving decals remain outside this verification.

### Main-menu controls for paired captures

- `0x5bed40` registers `g_BleachByPassEnable` at `0x870d00`. `0x5cb9d8–0x5cb9ff` tests it before calling the gain, saturation and cool-tint path at `0x5c68d0`.
- The front-end streak addition loads 80.0 from `0x7875b8` at `0x5ccb59` and uses `BLENDFACTOR / ONE` at `0x5ccba5 → 0x5c6be0`. The decay call at `0x5cb590 → 0x5cbb00` remains active when the addition's gain is zero.
- `0x5bd610–0x5bd618` tests `0x870cb8` and branches to `0x5bd6a8–0x5bd6e0` to zero the two environment vectors. Specular power comes from `0x5bda53–0x5bda76`. The car vertex shader at resource offset `0x3604` reads position, normal and UV. It uses SH and the material terms for diffuse and specular and has no vertex-color or ambient-register read. The shader cube bound for the front end at `0x5bcaf5–0x5bcafe` is the managed one-level texture created at `0x5ba51a`.

### Main-menu streak inputs

- The stock RSX trace uploads PS c0 `(0.25294119, 0, 0, 0)` and c1 `(0.58823532, 0.58823532, 0.58823532, 0.78431374)` at `0x66903d` for the extraction draw returning to `0x5c6487`. The draw samples the half-size texture at `0x86ff7c` copied from the graded scene at `0x5cca25`.
- The half-size texture at `0x86ff74` and render surface at `0x86ffa8` refer to the same level zero via `0x5bbb8f` and `0x5bbba5`. The vertical filter at `0x5ccab1` writes that surface, the reverse subtract at `0x5ccb2c` samples `0x86ff7c` into it, and `0x5ccba5` samples the resulting `0x86ff74` into the history.
- The full-size history texture at `0x86f2e4` is allocated at `0x5bba18`, and its level-zero surface is stored at `0x86ff70` via `0x5bba31`. The main-menu trace uses that surface for both the decay draw called at `0x5cbb91` and the filtered-overbright addition called at `0x5ccba5`. The compositor at `0x5ccbf0` samples the same texture.

## Capture comparison

The 800×600 comparisons use `run-fecar6` on the left and OpenUG2 on the right. The local images are in `build/fe-showroom/camera`.

| Screen | Comparison |
| --- | --- |
| Quick Race Car Select (RSX) | `compare-carsel-rsx.png` |
| Main Menu with Career selected (Eclipse) | `compare-career-main-menu.png` |
| Career submenu (Eclipse) | `compare-career-menu.png` |

The updated 800×600 Quick Race comparison is `build/fe-showroom/car-fx/compare-carsel-rsx.png` with retail on the left. The broad retail windshield highlight, wheel highlights, blue-violet nose sweep and lamp spill remain stronger. The comparison verifies the capture and bounds the remaining differences. It leaves the retail render state for these draws and the complete streak composite unresolved. Build and check output are in `build/fe-showroom/car-fx/new-verify.log`.

### Live retail RSX draw state

The keys-only 800×600 rerun landed on Quick Race Car Select with the RSX. Weston used GL on `/dev/dri/renderD128`. The draw capture in `build/fe-showroom/retail-draw/draws.txt` copies the register payload at the D3D9 calls and tracks the bound shaders and textures through the indexed draws. The shader bytecode matches `IDI_CAR_FX` at resource offsets `0x3604` (VS) and `0x3448` (PS). Records 219 and 822 carry the paint and windshield constants. Both use the managed 256×256 one-level A8R8G8B8 cube created through the slot at `0x87088c` and bound on pixel sampler 0. A second RSX run read back all six live level-zero faces with read-only D3D9 locks. Every face matches its Showroom.BIN payload byte for byte and the OpenUG2 GL upload after BGRA-to-RGBA conversion (`cube-compare.txt`).

| Register | Paint | Windshield |
| --- | --- | --- |
| VS c18 DiffuseMin | (.662000, .655380, .671930, .993000) | (.831000, .969000, .738000, .300000) |
| VS c19 DiffuseRange | (.410000, .416620, .251062, −.828000) | (−.464000, −.607505, −.379441, .700000) |
| VS c22 / c23 power | 5.720000 / .262000 | 2.631200 / 1.400000 |
| PS c0 EnvmapMin | (.231014, .220255, .193662, 0) | (.450000, .450000, .450000, 0) |
| PS c1 EnvmapRange | (−.008014, .002745, .029338, 0) | (−.396000, −.396000, −.396000, 0) |

Both draws upload the same c0–c17. The red-channel SH terms c0–c9 are `(.283879, −.054067, .054067, .095991, .200929, .049483, −.091852, .184748, −.069220, .431915)`. The c5/c6 pair follows rotation of the world XZ/YZ cross terms after the half-weight YZ coefficient has been applied. The c14–c16 orientation matches the display basis. In particular, c15.xyz is `(.010111, −.007284, −.999923)`. The prior OpenUG2 upload aimed the cube toward the car and used `(.020828, −.015007, −.999670)`. The material vectors already match, including VS c20/c21. OpenUG2 stores both scalar powers in one vector and binds the platform cube on GL texture unit 5. The final GL upload differs from retail by at most 0.000021 across the 40 SH components and 0.0000201 across the nine WorldView orientation components (`upload-compare.txt`).

The retail lamp-flare gate at `0x8a1c68` was zero with a resident, draw-enabled RSX and Light Glow enabled (`flare-gates.txt`). The branch at `0x61ace7` skips the socket flare pass. The stride-32 quads observed at `0x5c5731` return to `0x620ad8` through the car shadow path. The lamp call at `0x491824` would have returned to `0x491829`, which was absent from the capture. There are no lamp-flare vertices in this stock frame. OpenUG2 now suppresses its socket quads on Quick Race Car Select and still runs the glow filter.

The earlier comparison uses `build/fe-showroom/retail-draw/compare.png` with retail on the left and OpenUG2 at frame 90 on the right. That frame used the stock camera projection, parked OpenUG2 stance and one-frame glow. Retail's c17 was `(6.456305, −4.639528, .889327, 1)` and the earlier OpenUG2 upload was `(6.439534, −4.639710, 1.002746, 1)`. RGB mean absolute error in the 500×205 car crop changed from 30.614 to 30.595 on an 8-bit scale (`image-metrics.txt`).

### RSX regression review

The reference is the same 800×600 retail Quick Race screenshot. The 500×205 car crop starts at (150, 245). Errors are mean absolute RGB differences on an 8-bit scale.

| Capture | Full frame | Car crop |
| --- | ---: | ---: |
| Baseline | 18.762 | 28.283 |
| Rejected pass | 16.692 | 29.799 |
| Rejected pass with earlier car shader | 15.168 | 22.651 |
| Rejected pass with parked body height | 18.981 | 41.010 |
| Rejected pass with stock PC projection | 17.116 | 30.719 |
| Rejected pass with current-frame glow only | 15.995 | 26.669 |
| Corrected full pipeline | 14.373 | 22.442 |

- The car shader ablation isolated the brightening. The doubled diffuse product had been using opaque white for unresolved glass, and the doubled highlight then amplified the same alpha. Retail draw records 12210–12362 use the shared 128×128 BGRA WINDOW texture for the stock panes and WINDOWMASK, with REAR_DEFROSTER drawn separately. The source is GLOBALB key `0x834b8017`. The two stock RSX lamp sheets in TEXTURES.BIN are `0x55fd3e06` and `0xb4c4ff5f`. The latter carries the lens alpha. Records 12379 and 12394 use SRCALPHA / ONE for those covers. The car shader retains the bytecode multipliers and uses the authored masks.
- Records 1239, 1652, 1680, 1708 and 1736 in `live-registers.txt` give the direct body and wheel transforms. The body origin is 0.12 m below the four hub origins. The front pair steers through 0.523567 radians. The preview places the captured hub offsets on the platform using the rendered tyre height, with the body offset relative to that same basis. The platform projection comes from the same capture. The flat DISC01 subdisk uses the world shader's texture-by-vertex-colour product with its authored colour.
- The streak history widened the bright areas. The three screen-filter steps use 8-bit intermediate values before extraction. Retail draw 12968 adds the streak to the graded RGBA8 scene and draw 12999 copies the result to the backbuffer before UI. The renderer follows that order. The larger color difference on the outer platform persisted with the history disabled and came from the platform colour product.

The corrected frame is on the right in `build/fe-showroom/continuation/compare.png`.

### Driving car light set: where it comes from (2026-12-10, in progress)

- Light-set records (chunk 0x3B700, 0x74 bytes) are loaded by 0x48a280 into [0x82dadc]/[0x82dae0]. In the installed data, only FRONTEND/FrontB.lzc carries the chunk (10 sets). GlobalB, InGameCommon, GLOBAL/*.BUN and the L4R* track bundles have none.
- Lookup 0x48a2d0 (falls back to 0x7f3e10) has three callers, all front-end platforms: 0x4eae82 (showroom), 0x4a726f (platform table 0x7f60e8: NONE, SHOWROOM, AUDIOSHOP01, CARLOT01, CRIB01, MEGALOSHOP01, PAINTSHOP01, PARTSSHOP01, PERFSHOP01) and 0x4a79a9 (by hash). All three store the result at render object +0x904, with a float at +0x900.
- Car-light builder 0x600a2f reads +0x904/+0x900 only while byte [0x88f2be] is set. Otherwise it derives the light from [esi+0x2c]+0xc via 0x401b20, which is the in-game path. Next step: trace 0x401b20 and the 0x600a2f tail to identify the driving light source (world-light gather 0x48e3d0) before porting IDI_CAR_FX to main.c's driving draw (currently tuned values near main.c:13237).

## Car behind the menus without an owned career car (2026-12-26)

### Selection in the original

UI_Main.fng registration at 0x7f7dc8 names factory 0x4ed6b0; its call at 0x4ed6ea constructs Main through 0x4df140. Main sets front-end mode 2 at 0x4df18b and tests career owns-car byte 0x86347d at 0x4df1d7–0x4df1e6. When clear, 0x4df1fd–0x4df20f hashes literal DDAY_PLAYER_CAR (0x797500) and assembles it through 0x637270. Thus no profile AND a profile without an owned career car both select this preset.

When set, 0x4df1e8–0x4df1f6 assembles the selected database record through 0x515d00. In mode 2, 0x515d36 reads front-end selected key 0x83aab8. Only mode 1 reads career selected key 0x863480. Owning a career car therefore enables the selected front-end record, which can be a previously browsed Quick Race car; it does not invariably force the career's current car. Main copies the result to shared appearance 0x8371b0 at 0x4df264–0x4df269, then updates GarageMain through 0x4d8c70 at 0x4df285. Quick Race browsing replaces that same assembly; its Car Select retains independent selection.

There is no stable no-profile/no-career empty-turntable branch. Generic hide event 0x0a110b22 at 0x4d8d68 clears both slot draw enables; paired show event 0x0c330d44 at 0x4d8d8e restores them. These contain no profile check. The render gate at 0x630e40–0x630e57 also skips absent/pending car instances before renderer call 0x631229.

### Appearance

DDAY_PLAYER_CAR is the 350Z: KITW02 over KIT00, carbon STYLE07 hood, SPOILER_STYLE02, STYLE02 headlights, STYLE04 taillights, STYLE08 exhaust, RACINGHART STYLE07 CP-FTUNE R wheels, METAL_L2_COLOR10 body paint, ART_F_6 vinyl. Vinyl colour words are zero: REMAP0 uses the authored magenta/grey palette. Rim paint is zero, retaining authored chrome. No guessed recolour or stance constant is needed.

Preset hood word 0x117e4a59 resolves at GLOBALB 0x7132e4; exhaust 0x5306e1a1 at 0x731360; matching front/rear rim words 0x025f1121 at 0x72d968, model RACINGHART_STYLE07_20_26. Widebody overrides bumpers/skirt through 0x635790–0x6357e5. Existing ch_preset_look, preset decoding, vinyl composition, rim loading and fitted-car seating own these conversions. tools/preset_car_check.c already checks the decoded parts.

### Empty reference frames

../reports/parity/retail-emu/FE-CAR.md diagnoses missing RSX textures in the capture installation: busy word 0x8a329c stays set, later requests wait, showroom instances remain null/disabled. Ready chain: 0x61ca10 to 0x610910; normal callback: 0x610a30; missing-file path: 0x4933f0; manager enqueue: 0x63a820. Restoring files rendered RSX and Eclipse.

ref-retail-mainmenu-career.png (Player, empty platform) is consistent with that diagnosed resource failure, not evidence for a profile-based empty rule. A screenshot cannot prove its exact live queue state. The same limitation applies to retail-vm/r02-main.png. The Main constructor establishes selection and the earlier No Profile green 350Z capture agrees; the known queue failure explains how a selected car can be invisible.

### Customization without a profile

Accept updates an in-memory car record independently of disk saving. Body acceptance at 0x561837–0x561847 calls 0x55c230. That function installs the selected slot with 0x631d20, copies the kept appearance, updates the shared scene, and serializes the configuration into the selected record at 0x55c34a through 0x503950. The latter copies car identity, 170 part slots and additional configuration bytes into memory at 0x503950–0x5039cb, with no profile-name check or disk I/O. Rim acceptance likewise reaches record serialization at 0x55f2db–0x55f2ec.

Save prompting belongs to outer navigation/dirty handling (0x55bdf0, dirty check 0x52a4c0, save flow 0x4a3100), separate from per-part acceptance. A missing profile must not reject a successfully applied part or restore its old configuration. Kept choices need session storage per car to survive leaving/reopening Customize and browsing another car.

Existing language key 0xa959b6be supplies “Save Failed”. Numeric storage codes must remain internal rather than interpolated into player-visible status text.

Disassembly excerpts are in build/scratch/menu4-evidence/. Investigation was read-only; no original executable was launched. ../re-venv/bin/python -P ../re-tools/dis.py avoids the tool filename shadowing Python's standard dis module.
