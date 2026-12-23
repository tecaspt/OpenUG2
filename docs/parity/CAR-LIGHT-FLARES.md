# Car and street light flares: partial trace

The shared builder at `0x490920` reaches the layer loop at `0x491250` and submits a quad at `0x491824`. The hash table at `0x7f39cc` contains `8868656f`, `88d8e8a2`, and `3394fe62`. Mode 2 instead requests `3394fe62` directly at `0x49125e–0x491272`. The car pass selects marker hashes and gains at `0x61584f–0x615902` and calls the builder at `0x6159de`; `0x61598a–0x6159d1` selects mode 2 with auxiliary argument 1 or 2; `0x615976–0x615988` selects mode 0.

At `0x490f61–0x490ffc` squared distance is faded between the mode-specific thresholds. The executable stores 32000 and 40000 for modes 0 and 2 at `0x78d798–0x78d7a4`, and 3900 and 4000 for mode 1 at `0x78d7a8–0x78d7ac`. Layer facing power and gain feed the interpolated layer size at `0x49129d–0x4912d9`. Depth scaling is selected and capped at `0x49130f–0x49134e`; RGB and doubled, capped alpha are calculated at `0x491355–0x4913b4`. The mode 2 branch at `0x49159a–0x4915ed` scales one quad axis using the runtime value at `0x7f39a0` or half that value, according to a comparison against 4 at `0x78d7b0`; it forces alpha to 255. `0x490957–0x490977` updates that axis scale using view state, so its initial executable value 10 is not a fixed in-game streak length. The colour override is packed at `0x4915f6–0x491641`.

The frame scan `vtx_SPEED2.1.jsonl.gz`, filtered by texture handle 52888000, RGB `6a1414`, and 1.7-by-1.7 edge lengths (tolerance 0.04), yields the following alpha bytes. The first pair follows centres near (1299, -249, 15) at frame 2100; the second follows centres near (1347, -249, 15). These are observed draw colours, not a confirmed evaluation of the fade function, because camera position and submission identity have not been matched.

| Frame | First four squares | Second four squares |
| --- | --- | --- |
| 2100 | 8, 9, 5, 4 | 200, 200, 200, 200 |
| 2101 | 32, 32, 29, 28 | 200, 200, 200, 200 |
| 2102 | 55, 55, 52, 51 | 200, 200, 200, 200 |
| 2103 | 78, 78, 75, 74 | 200, 200, 200, 200 |
| 2104 | 100, 101, 98, 97 | 200, 200, 200, 200 |
| 2105 | 123, 123, 120, 119 | 200, 200, 200, 200 |

The existing showroom path uses the mode 0 arithmetic; the shared helper and its test cover that arithmetic only. Mode 2 forces alpha 255, so it cannot explain the varying square alpha by itself. See `BLOCKED.md` for the missing evidence needed for driving and street flare submission.

## FL2 camera and state investigation

For frames 2100–2105, solving the dominant world-scene VS clip rows 0, 1 and 3 for the eye yields approximately (1485.39, -316.80, 29.14) through (1473.43, -310.44, 28.10). The first red square moves from (1299.02, -248.71, 15.00) to (1297.42, -248.64, 15.04). Its eye distances are approximately 198.92, 196.54, 194.18, 191.79, 189.40 and 187.00 m. Applying the mode-0 distance fade to the observed plateau of 200 gives alpha bytes 10.8, 34.3, 57.3, 80.4, 103.2 and 125.8, versus observed 8, 32, 55, 78, 100 and 123. The 2–3 byte residual remains unexplained; quad centres include the builder's eye offset and are not necessarily the input position. This supports the distance fade but is not an exact fit or a measurement of lamp facing. The matrix extraction is reproducible with `build/scratch/fl2_camera.py` while the scratch files are available.

The producer at `0x5f62b0–0x5f6343` reads a float at the object pointed to by car `+0x30`, offset `+0x214`. Above 0.05 it records the current clock in `+0x948`; for object types other than 2 and 4 it writes that comparison to byte `+0x944`. For types 2 and 4 it instead keeps `+0x944` set for 0.5 seconds after the recorded time, provided that time is valid. The meaning of the source float is not yet established. `0x5f6190–0x5f62a1` writes `+0x93d` from `+0x93c` and a timed state involving `+0x925`, `+0x926`, `+0x928` and `+0x92c–+0x938`; when `+0x925` is clear it sets `+0x93d` to one. These are not evidence that either byte directly represents a gear or a headlight switch.

The local driving adapter exposes service brake as `g_stage1.drivetrain.brake`, handbrake separately, and the engaged gear through `stage1_drive_gear()` (reverse is -1). The current player lens path uses a 0.1 brake threshold and the debug night/headlight controls. These are candidate inputs only until the executable source fields and per-marker types are identified.

## FL3 socket census

The geometry marker leaf `0x13401a` contains 80-byte records keyed by hash; the original spelling is not stored in these records. A scan of installed `CARS/*/GEOMETRY.BIN` using the same leaf and padding rules as `fe_showroom_marker` is in `build/scratch/fl3_markers.txt`, reproducible with `build/scratch/fl3_markers.py`. It lists the five submitted socket hashes per car, including absent sockets. It does not establish marker names.

The setup at `0x620520–0x620566` also recognizes `0x7a5bcf69`, assigning it the same class as the two front sockets, but the gain selection at `0x615869–0x615907` has no corresponding case; the census found no instance of that hash. `+0x93d` gates the two front sockets, while `+0x944` changes the gain of both rear sockets and the centre socket. This consumer evidence does not establish the upstream input types or a reverse-lamp socket.

## FL4 producer and selector trace

The input object's `+0x214` has a direct setter at `0x5eb8f0–0x5eb8fa`: its stack argument is copied unchanged. A second path at `0x5f8900–0x5f891b` loads the car through `[this+0x10]`, its input object through `[car+0x30]`, and copies `[argument+0x70]` to that same `+0x214`. Neither path by itself identifies the argument as brake input. The consumer at `0x5f62b0–0x5f6343` then applies the threshold and hold described above. Identifying the callers and source of `[argument+0x70]` remains necessary.

For the front gate, `0x5f61af–0x5f61c6` calls `0x5ec160` with durations 0.5, 0.25, 0.5 and flags 1, 0, 1 when `+0x925` is set. `0x5ec19c–0x5ec1d8` stores these arguments in `+0x930`, `+0x938`, `+0x934`, and `+0x926–+0x928` after its elapsed-time condition. `0x5f61cb–0x5f6258` clears `+0x925`, evaluates the timed state and `+0x93c`, and writes `+0x93d`; `0x5f629a–0x5f62a1` instead clears `+0x925` and sets `+0x93d` when it was initially clear. `0x6045a0–0x6045c5` initializes these bytes. `0x5fb69b–0x5fb70e` passes addresses of `+0x93d`, `+0x93c`, `+0x926–+0x928`, and `+0x944` to `0x571640`, so that path must also be accounted for before treating a local write scan as exhaustive. The timed path alone does not establish a headlight switch or reverse gear.

The selector assigns `9db90133` and `d09091c6` the two front gains at `0x615869–0x6158d7`, gated by `+0x93d` at `0x61587c` and `0x6158b2`. It assigns `31a66786` and `bf700a79` the two rear gains at `0x6158d9–0x615902`, and `a2a2fc7c` the centre gain. At `0x6157d5–0x6157f5`, `+0x944` changes the rear gains and enables/scales the centre gain. The override bit 2 at `0x6157b5–0x6157cf` also sets those gains. No gear test or separate reverse gain appears in this selector: none of these five hashes can therefore be assigned reverse from this code alone.

FL4 used raw-file x86 disassembly with `objdump` and the `0x400000` file-offset adjustment. See FL5 below for the independent Capstone check.

`0x6049c0–0x6049c9` calls the front-state and `+0x214` threshold producers consecutively on the same car. In another input-copy path, `0x427f6a–0x427f7e` copies `[car+0x30]+0x214` into an embedded object's `+0x214` through the setter; `0x427fab–0x427fb7` separately passes `[this+0x684]` to that setter on the enclosing object. `0x5fd923–0x5fd929` passes `this+0x20` to `0x5f8900`, so that copy's source `+0x70` is `this+0x90`; its producer still needs tracing. These copies establish propagation, not the physical control's identity.

## FL5 Capstone verification and input path

The installed Capstone disassembler, copied to `build/scratch/redis.py` to avoid its `dis.py` name shadowing Python's standard library, independently confirms the selector at `0x6157b5–0x615902`, including the front gates, rear/centre gains and override described above. It also confirms the state producer at `0x5f6190–0x5f6343` and the copy at `0x5f8900–0x5f891b`.

The `this+0x90` source in that copy is read through `0x581d90` and converted by `0x582030` at `0x5fd89f–0x5fd8c5`; the adjacent fields `+0x94` and `+0x98` use the same conversion. In the opposite direction, `0x5fd2b2–0x5fd2d9` reads `[car+0x30]+0x214`, converts it with `0x581fe0` and passes it to `0x581d00`. This is a round-trip path for the value, not identification of its original physical input. The brake, headlight switch and reverse-gear producers and a reverse socket remain unconfirmed; see `build/scratch/BLOCKED.md`.

## Input object +0x20c/+0x210/+0x214 (lead, 2026-12-16)

`0x5eb8f0`, `0x5eb900` and `0x5eb910` are three adjacent one-line setters for `+0x214`, `+0x210` and `+0x20c` of the same input object; about forty call sites use `0x5eb8f0` (scan of `e8` rel32 targets). In the player path at `0x407ae6–0x407bde`, `0x5eb900` stores one pedal (`+0x210`), then a second combined value is routed by the branches at `0x407b39–0x407bba` either to `+0x214` (pushed at `0x407bd7–0x407bde`) or to the other slot with the first zeroed, depending on the comparisons against `0x783b2c`/`0x783b30` and the speed-like field `+0x2dc`; `0x407bcf` clamps to 1.0. This is the gas/brake split that swaps roles when the car is moving backwards, which makes `+0x214` the brake-pedal input. With the consumer at `0x5f62b0–0x5f6343`, the rear sockets' brake gain is therefore "brake input > 0.05", held for 0.5 s for object types 2 and 4. Constants: `0x783b2c` = -30.0 and `0x783b30` = -2.0 bound the signed forward speed for the swap; `0x784250` = 1.0 is the clamp; `0x784260` = 0.5 and `0x784564` = 0.6 gate `+0x2f0`. No reverse-lamp socket exists in the selector.

## Lamp gains per state (lead, 2026-12-16, `0x615704–0x615902`)

Initial gains: for cars whose `[[car+0x14]+4]` is not 3, front = `0x7a6680` (1.0) and rear = `0x7a6684` (0.85); for type 3, front = 0 and rear = `0x7a6688` (0.85). Centre starts at 0. Flags: bit 0 from global `0x8a1bf0`, bit 1 from `0x8a1bf4`, bit 2 from `0x8a1bf8`.
- Headlights (`0x61577b–0x6157b1`): when bit 0 is set, or `+0x93d` is set on the car, both front gains become front + 1.0 (`0x784250`). With bit 3 set and neither condition, both front gains are forced to 0.
- Override bit 1 (`0x6157b5–0x6157cf`): rear = 0.85 + 1.0, centre = 1.0.
- Brake (`0x6157d5–0x6157f5`, `+0x944` set): rear = 0.85 + `0x7a6694` (16.0) = 16.85, centre = 0.5 × 16.85.
- `0x6157fd–0x615823`: a car-state check through `0x60c8a0` zeroes the centre gain.
- The two front sockets (`9db90133`, `d09091c6`) are skipped entirely when the car's `+0x93d` is clear (`0x61587c`, `0x6158b2`).
Combined with the input findings above: brake lamps = rear/centre gain boost while brake input > 0.05; headlights = front sockets present and front gain +1 while `+0x93d` (the headlight state) is set.

## Mode 1 trace and callers

The car selector does not select mode 1: the mode argument is `[ebp+0x1c]` at `0x490b13`, and both branches at `0x61599b–0x6159d1` push 2 for it. The adjacent 1 or 2 is `[ebp+0x18]`, a different argument. The district traversal forwards its caller's mode at `0x4918f6–0x49190c`. Its only mode 1 call is `0x5cadd0`, in the environment capture views 16–21: global `0x870cb8` must be nonzero, game mode `0x8654a4` must equal 6, the view must be enabled and have a nonzero `[view+0x58]+0x10`, and `0x870ce4` must be nonzero. The traversal also requires `0x7f3d40`, game mode 6, a section lookup, and a visible section box (`0x491866–0x4918eb`). No independent race, free-roam, night, or camera-mode test is established here.

For mode 1 the distance visibility test at `0x490f61–0x490fce` rejects squared eye distance `d2 >= 4000`; its fade is 1 through 3900 and `(4000-d2)/100` above 3900 (`0x490fde–0x490ffc`). The pre-layer visibility test constructs a box about the transformed position using `0x7f3d4c` (stored float 2.0; `0x43d610` expands each axis by that value) and rejects it if `0x5bc300` returns zero (`0x490cb6–0x490d79`); `0x5bc3c0–0x5bc442` tests that box against six view planes.

The layer calculations are shared: if record flag bit 2 is set, intensity is `min(pow(facing, power)*gain, 1)`, otherwise it is gain (`0x49128b–0x4912c2`); size before depth scaling is `lo+(hi-lo)*intensity` and is rejected if nonpositive (`0x4912cc–0x4912eb`). The scale is the projected depth divided by the view divisor, replaced by the layer minimum when the comparison at `0x49130f` selects it, then capped at the layer maximum (`0x4911eb–0x4911f6`, `0x49130f–0x49134e`). RGB is layer RGB times intensity; alpha is `min(255, 2*layer_alpha*intensity*fade)` (`0x491355–0x4913b4`). Mode 1 uses the unrotated axes (`0x4913b8–0x4913bd`, `0x49157f–0x491595`) and the ordinary packed colour or optional override (`0x4915ef–0x491641`).

The direct-call census for `0x490920` has three call sites: district `0x49190c`, object list `0x494346`, and car selector `0x6159de`. The district traversal has five direct calls: mode 2 at `0x5cac8c`, mode 1 at `0x5cadd0`, and mode 0 at `0x5caee5`, `0x5cb5f6`, `0x5cbc68`. The object-list caller `0x494270` uses mode 1 when its flags argument has bit 0 (`0x494319–0x494328`); its four calls use flags 1 at `0x5caca5` (view 4, reflection pass; `0x870cd4` and `0x870ce4` nonzero, view enabled and its target present), 4 at `0x5cadd9`, and 0 at `0x5cb60c` and `0x5cbc8b`. The flags 4 and 0 paths submit mode 0. Object-list records come from the separate `0x80134010` world-object path, filtered by list and per-record masks at `0x494276–0x494317`; type 13 has an additional gate. Their physical identities, including whether traffic signals are represented, are **UNVERIFIED**. The car selector submits modes 0 and 2, not 1.

The district pack contains type 9 flares associated with at least one illumination source by exact position, as documented in `STREET-FLARES.md`; it does not prove that every record is a street lamp. The mode 1 fade and unrotated layer quad are implemented and host tested. The port submits type 9 district records in mode 1 to enabled environment cube faces, with a 2-unit view box; the ordinary street renderer remains mode 0. Section visibility, record-facing flags and the original capture-pass globals are not modeled. Other district types and object-list records remain unidentified and are not submitted.

## Mode 2: road-reflection pass (2026-12-22)

`[ebp+0x18]` of `0x615630` selects mode 0 when zero (`0x61596f–0x615988`) and mode 2 otherwise (`0x61598a–0x6159d1`). The only nonzero driving call is `0x5cac94`: it passes 1 to `0x61ae90`, which forwards it at `0x61afe1` and `0x61b1a2`. This is **view 4**, obtained at `0x5cab21–0x5cab28`, not the main view, mirror, or environment cube. Calls `0x5caed2`, `0x5cb5fd`, and `0x5cbc6f` pass zero; the separate selector call `0x61ad6c` also passes zero. Environment views 16–21 submit district/object flares (`0x5cadd0`, `0x5cadd9`), not this car mode-2 call.

Conditions:

- Road reflection setting `0x870cd4` must be nonzero (`0x5cab15`); view 4 must be enabled and `[view+0x58]+0x10` must be nonzero (`0x5cab2a–0x5cab3e`). View 4 is initialized enabled (`0x5c30e1–0x5c30fc`), sharing view 1's camera and view-state object (`0x5c30f5`, `0x5c310f`). Level > 1 gates reflected car meshes, **not** car flares (`0x5cab54`, `0x5cac81–0x5cacaa`).
- `0x870ce4`, `0x8026c8`, and `0x7f3d40` must be nonzero (`0x5cac81–0x5cac87`, `0x61ae99–0x61aebd`). The last two global meanings remain unidentified; they are existing flare enable gates, not evidence of wetness.
- `0x60d570` rejects the camera-associated car, an unset car byte `+0x550`, the exclusion predicate `0x60d4f0`, and a missing per-view bit in car `+0x5b4` (`0x60d570–0x60d5bc`). The selector additionally tests its projected size and car bounds (`0x6156a7–0x6156fe`), socket state and positive gain (`0x615869–0x615935`).
- No separate wet-road, rain, night, or race-intro condition occurs in this call chain. Reflection application uses the authored road texture/vertex alpha, not a wetness multiplier (ROAD-REFLECTION.md). Headlight and brake socket gates still apply.

### Target and order

`0x5ba3c0` binds the view-4 target and records it in `0x870848` (`0x5ba3db`, `0x5ba496`). World drawing and optional level-3/race-mode blur precede car mode 2 (`0x5cac06–0x5cac94`). Blur `0x5c7e40` writes A to B and B to A; `0x5c649a–0x5c64c4` restores the target/depth from `0x870848`, so the flare call still writes **reflection target A**. Switching render context to `0x86eb5c` at `0x5cac4a` does not bind the main framebuffer. The reflected flare coordinates use the unmirrored view matrix; applying the reflection matrix again would mirror them twice.

### Geometry

For dynamic cars (`[car+0x424] < 3`) the selector requests a ground query through auxiliary argument 1; other cars use auxiliary 2 and a supplied transformed marker height (`0x61598a–0x6159d1`). The query stores a reflected height, `2*ground - world_lamp_z` (`0x490a93–0x490ad5`). Mode 2 rejects height sentinels 999 and 9999 (`0x490b4f–0x490b65`), builds a box spanning source and reflected positions, expands it by S, and performs the six-plane visibility test (`0x490b6b–0x490c4a`). It also negates the emitting direction's Z component (`0x490c50–0x490cac`, `0x487320–0x487350`). Distance, facing, eye offset and projected depth use the reflected position.

The unrotated right/down half-axes receive the ordinary layer half-size (`0x49113f–0x491178`, `0x49157f–0x491595`). **Down is not multiplied continuously by ground distance.** Its extra multiplier is S/2 when the source-minus-reflected record height is below 4; equality and above use S (`0x4915a0–0x4915e2`). In the world-space adapter this difference is twice the lamp's height above ground. S is `1.2 + 8.8*t`, with t at `[view+0x64]+0x509c` (`0x490957–0x490977`). The previous adapter reversed the comparison and compared a single height difference against 4.

The four corners are `centre ± right_half ± down_half` (`0x491641–0x4917fc`), with centre at the reflected lamp plus the layer eye offset (`0x4912f1–0x49130a`). **Neither end is anchored at the source lamp.** Alpha is 255 (`0x4915cf–0x4915f6`); texture is `0x3394fe62` for every submitted layer (`0x49125e–0x491275`). Numeric fixture: half-size 1, source Z 1, ground 0, t 1, zero eye offset gives width 2, height 10, centre Z -1 and vertical endpoints 4/-6. At source Z 2, height becomes 20, centre -2, endpoints 8/-12.

### Port and verification

Player and opponent front/rear/centre mode-2 layers are collected independently of mode-0 facing, with ground lookup failure and expanded-box visibility rejection, then submitted only into ready reflection target A after blur. The target pass uses additive blending without depth test/write; main-view lamps retain mode 0. Opponent reflection visibility does not inherit the main-view car-frustum rejection. The road shader supplies the surface mask.

`tools/car_lamp_flares_test.c` covers view/target/quality gates, numeric dimensions on both sides of the height threshold (including equality), reflected centre/endpoints, tilted emitting axes, eye offset, distance rejection, invalid ground and six-plane visibility. `tools/weather_render_test.c` additionally reads back a synthetic red quad from target A after blur and verifies that the main framebuffer stays black. The adapter still uses t=1: retail initializes it to 0 (`0x61e1a4`), sets selected views to 1 (`0x61e0fc`, `0x61e11a`), and updates it toward `+0x5098` (`0x61f257–0x61f2e0`). That view-state transition and the original per-car view masks/projected-size threshold remain unmodeled. The port queries supporting ground for all cars rather than reproducing the static-car supplied-height branch.
