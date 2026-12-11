# Career Car Lot camera

## Static camera trace

The default Career Car Lot sedan uses the shared GarageMain camera record
at `0x7f6088`. Its settled eye is **(0, −4, 1.399700)**, its target is
**(0, 4, 1.300000)** and its nominal full FOV is **32°**. These are scene
coordinates and the mover's FOV input. Effective projection angles depend
on the front-end view and aspect scaling described in [FE-SHOWROOM.md](FE-SHOWROOM.md).

- The lot constructor requests `GarageMain.fng` at `0x4f9a2d–0x4f9a4b`.
  Its preview call at `0x4ee058 → 0x4d8ec0` passes the selected car, flag
  1 and view index 0. `0x4d8ec9 → 0x4a7830` resolves GarageMain and
  `0x4d8f14 → 0x4d8c70` submits the car to that object.
- GarageMain initializes its camera class to 0 at `0x4eacf9`, constructs
  the SelectCarCameraMover at `0x4eaec8`, indexes the 48-byte records at
  `0x4eaee3` and copies the pose through `0x4eaf13 → 0x445500`. The
  sedan FOV is at `0x7f6094`, target XYZ at `0x7f6098–0x7f60a0` and
  eye XYZ at `0x7f60a4–0x7f60ac`. The mover builds the view at
  `0x44d105 → 0x444de0` and writes the FOV in turn units at `0x44d13b`.
  The class update at `0x4d8505–0x4d855b` reads car-type byte `+0x88a`.
  The adjacent SUV record at `0x7f60b8` holds the same eye, target
  `(0, 4, 1.499600)` and nominal FOV `37°`.
- Lot init at `0x4a22a0–0x4a236c` initializes the three rating bars via
  `0x4a2308`, `0x4a2336` and `0x4a2364`. Its margin is 46.0 at
  `0x4a2300`. The preview path above uses the shared GarageMain yaw.
- The sedan and SUV records both store **305.772888°** at `0x7f608c`
  and `0x7f60bc`. The constructor copies the selected value to
  GarageMain `+0x274` at `0x4eaf18–0x4eaf1b`.
  `0x4d8a60–0x4d8a7a` adds horizontal input times frame seconds times
  60 (constant at `0x787590`). `0x4d8b2a–0x4d8b6e` wraps the angle
  using 360 at `0x78450c` and zero at `0x7d7d3c`.
- The car transform reads that yaw at `0x4a68d2`, converts it to turn
  units at `0x4a6923–0x4a69c3` and calls the Z rotation routine
  `0x5bae60` at `0x4a69ce`. The resulting forward basis is
  approximately `(0.584554, −0.811355, 0)`. With the eye on negative
  Y, the nose points toward the viewer and screen right. OpenUG2 uses
  the same initial angle in `src/fe_showroom.c`.
- The platform loader reads the active shop record's filename at
  `0x57fe90–0x57fea7`. The career shop table's type 4 entry names
  `CarLot01.BIN`. In that file, geometry chunk `0x80134000` starts at
  offset `0x0`. The `DISC01` object header starts at chunk offset
  `0xf8`, with name at file offset `0x1a4` and object translation
  `(0, 5.4, 0)` at `0x170`. This agrees with the centre-slot car XY
  at `0x7f45ac`, read by `0x4a66d7–0x4a66dd`. The asset's chunk
  walk identifies geometry and texture packs. The camera trace above
  resolves the initial pose through the executable table.
- The separate front-end pose override at `0x523d4a–0x523db4` reads
  chunk `0x30230` (registration at `0x5108a4–0x5108af`) and calls
  `0x4c2070 → 0x4a5b70`. Its observed caller is `0x565a7e`. The
  Career Car Lot constructor and preview submission traced here use the
  GarageMain initialization and car update above. The settled default is
  a static result. Live entry transitions and any later camera overrides
  were outside this check.

## Evidence and screenshots

The decrypted runtime capture is
`reports/parity/car-fx/speed2-mem-mainmenu.local.bin` in the shared
development directory. For code, use binary i386 disassembly with VMA
adjustment `0x400ff8`. Table VA `0x7f6088` maps to file offset
`0x3f50a0` using the captured data section at VA `0x7e8000`, file
offset `0x3e7018`. The installed platform was inspected with
`tools/chunkwalk.py` and little-endian float reads.

- Before — `reports/parity/lot/gate-cam1/s7s_shop_ask/s7s_lot.png` in
  the shared development directory.
- After — `build/lotpose/s7s_shop_ask/s7s_lot.png` in this worktree.

## Showroom slots (static placement)

- Slot table at `0x7f45ac`, 3 floats per slot. Slot 0 `(0, 5.4, 0)` is the centre, slot 1 is `(4.7, −2.7, 0)`, and slot 2 is `(−4.7, −2.7, 0)`. `0x4a66d7–0x4a66dd` loads slot XY.
- The initial Z at `0x4a66ad–0x4a66c2` uses fitted car geometry and the 0.15 m offset at `0x7f45a8`. The wheel-height additions are at `0x4a6a6f–0x4a6beb`. The resolved placement is stored at `0x4a6e79–0x4a6e85`. See [the Eclipse draw trace](FE-SHOWROOM.md#career-submenu-eclipse-placement) for the corresponding live values in Showroom.BIN.
- `0x4a66fd` reads the slot rotation from `0x8363f0`. `0x4a68d2` reads the GarageMain yaw from `+0x274`. Both rotations feed the static placement. Live lot entry motion remains unverified.

## Entry transition (static trace)

- Shop type 4 selects `UI_CareerCarLot.fng` at `0x5285ce` (name
  `0x799f34`). A freshly constructed GarageMain starts at the sedan pose
  above. The mover starts in mode 1 with zero input and zero elapsed time
  and duration (`0x44cc47`, `0x44cd84–0x44cd9c`). The pose copy at
  `0x4eaf13 → 0x445500` seeds the current pose directly. The first update
  takes the input branch at `0x44ce19` and builds the view at `0x44d105`.
  This path has no previous-screen start pose, entry interpolation duration
  or easing. The sedan preview stays in class 0 at `0x4d851c–0x4d8524`
  and is placed directly in slot 0 through `0x4a6670`.
- The same mover can blend from its **current showroom pose**
  (`0x451207–0x451281`). A car class change can start that blend at
  `0x4d855b → 0x4533b0 → 0x451200`. Duration is computed per move at
  `0x44d190–0x44d374`, using the frame delta at `0x865198`, with the
  fresh mover's 2.5 s cap at `0x787114`. The update uses a half-cosine
  ease-in/out (`0x44cf0b–0x44cf86 → 0x43c2b0`). The separate idle
  camera preset path goes through `0x4d88c1–0x4d89cf → 0x4a5bd0`.
  GarageMain clears its enable byte at `0x4eb052`. Its eligibility check
  uses the 300-second threshold at `0x7f45d4` and also checks the state
  returned by `0x510c30`.
- `FRONTEND/FrontB.lzc` chunk `0x4b6980` contains the lot FNG. Offsets
  below are relative to its decoded package including the eight-byte
  `0x30203` wrapper. The event handler `0x47ff4e7c` chains Init
  (`0x2aa8`) into CALL (`0x2acc`). CALL sends FadeIn message
  `0xbdfd2df9` at 0 ms to the nine targets at `0x6510`, sets
  object `0x000dcac4` as the current button at 0 ms
  (`0x2ae8`, `0x534d55–0x534d60`), and sends
  `INIT_COMPLETE` (`0x35f8620b`) to the app at 180 ms.
- FadeIn script `0x5b0d9106` has alpha keys at **40 ms** (transparent)
  and **180 ms** (final opacity) for the rating and title groups, scroller
  tab, menu box, selection boxes and arrows
  (`0x798`, `0x2dc4`, `0x4188`, `0x451c`, `0x4a60`,
  `0x4df4`, `0x566c`, `0x5d58`). The footer group receives the
  same message at `0x1a7c`, with no matching FadeIn script on that object
  (`0x1924–0x1a4c`). The exit handler at `0x2b2c` posts FadeOut to
  the targets at `0x6578` at 0 ms and exit complete at 140 ms.
- These entry fades are UI-object tracks. `GarageMain.fng`
  (`FrontB.lzc` chunk `0x4e3300`) has three zero-length Init scripts
  with no tracks (`0x15c`, `0x1f4`, `0x28c`). A separate
  full-screen fade during the free-roam loading handoff was not verified.

## Idle camera cycle (static trace, speed2.nocd12.exe)

- **Clocks and arming.** `0x57a050–0x57a0c9` advances the 60 Hz
  counter at `0x7fb708` with fractional carry and a minimum increment of
  one. The separate input clock at `0x8651ac` advances in rounded 1/4000 s
  units. GarageMain clears the armed flag at `0x4eb052`, clears the last
  step counter and seeds the last-input timestamp at `0x4eb0a5–0x4eb0ab`.
  `0x4d88c1–0x4d8913` arms after strictly more than 300 s
  (`0x7f45d4`) when `0x510c30` returns zero.
- **Stepping.** The first preset can start on the arming frame.
  `0x4d8933 → 0x444dc0` checks whether mover elapsed time has reached its
  duration. While the blend is still moving, `0x4d8941` refreshes the
  last-step counter at `0x83592c`. When settled, `0x4d8946–0x4d895a`
  requires strictly more than 1200 frames (`0x7f45d0`, nominally 20 s).
  The scan increments the index at `0x836400`, allows index 49 on the
  first comparison, wraps to zero above it and skips zero enable bytes
  (`0x4d8964–0x4d89b6`). View 0's index 49 addresses view 1's disabled
  first row. View 0's enabled rows 42–48 therefore cycle in order.
- **Arguments.** The 60-byte rows at `0x7f4608` start with an enable byte,
  name pointer at +4 and ID at +8. The lot uses view 0. At `0x4a5c07–0x4a5c47`
  row +0xc supplies car yaw and +0x10 supplies front-wheel steer.
  The nine mover arguments at `0x451200` are **FOV** (+0x14),
  **target XYZ** (+0x18–0x20), **eye XYZ** (+0x24–0x2c), and
  two auxiliary camera scalars (+0x30, +0x34). The destination writes
  are at `0x45128b–0x4512db`. `0x444df1–0x444e5b` builds target minus eye,
  `0x44d116–0x44d13b` writes FOV in turn units, and
  `0x44d14b–0x44d166` copies the two scalars into camera +0xb8 and +0xb4.
  Both scalars are zero in all seven rows. The final row float at +0x38
  is 20 and is read by the separate path at `0x4a560f`.
- **View 0 Animate Camera1–7.** IDs are `0x40302010–0x40302016`.

  | Row VA | Car yaw | Front steer | FOV | Target XYZ | Eye XYZ |
  | --- | ---: | ---: | ---: | --- | --- |
  | `0x7f4fe0` | 125.2885 | 24 | 30 | (0.19976, 4, 1.3596) | (−0.3001, −4, 1.23) |
  | `0x7f501c` | 115.8436 | 33 | 20 | (0.09904, 4, 1.1585) | (−0.201, −4, 1.3216) |
  | `0x7f5058` | 63.8488 | −20 | 30 | (−0.0004, 4, 1.3996) | (0, −4, 3.1688) |
  | `0x7f5094` | 248.8915 | −28 | 17 | (−0.3004, 4, 0.99888) | (−0.4007, −4, 1.27) |
  | `0x7f50d0` | 359 | 25 | 33 | (−0.1001, 4, 1.83836) | (−0.2003, −4, 3.5981) |
  | `0x7f510c` | 233.1009 | −35 | 20 | (−0.1004, 4, 0.99888) | (0.19932, −4, 1.27) |
  | `0x7f5148` | 307 | 20 | 30 | (0.09996, 4, 1.2) | (0, −4, 1.27) |

- **Duration.** The two arguments following the nine camera values are
  current and destination car yaw (`0x4a5c0d–0x4a5c18`).
  `0x4512d7–0x4512e7` forwards those to `0x44d190`, which takes the
  maximum of the raw absolute yaw difference, each FOV or auxiliary scalar
  difference divided by (50 × frame seconds), and each target/eye travel
  divided by (2.2 × frame seconds). `0x44d34b–0x44d374` scales the maximum
  by 0.0055 and caps it at mover +0x150, initialized to 2.5 s at
  `0x44cd72–0x44cd7d`. The resulting mover +0x14c is copied into GarageMain
  +0x124 at `0x4a5c5e–0x4a5c64` for the car rotations.
- **Blend and cancellation.** The camera uses half-cosine easing
  (`0x44cf0b–0x44cf86`). `0x4a5c76–0x4a5d3a` chooses the shortest yaw arc
  independently of the duration calculation. `0x4d8a85–0x4d8b09` uses the
  shared duration with linear progress for yaw and steer. The input
  paths and their camera effects are listed below.
- **Front steer.** `0x4eaf24` seeds `0x7f45a4` from camera record +8
  (30° for sedan and SUV). `0x4a6e8b–0x4a6ebf` converts degrees to turn
  units and `0x4a6fba–0x4a6fc3` applies a local Z rotation to only the
  first two of four hub matrices. `0x4a700d–0x4a7030` supplies the hub
  translation after the rotation. `0x4a70cb–0x4a70fc` stores these
  matrices at car +0xa60, passed to the renderer at `0x6311ff–0x631229`.
- OpenUG2 measures both thresholds in front-end frame seconds so the
  nominal hold time stays the same across display refresh rates. It
  starts a fresh idle timer on lot entry.

## Performance bars

- Selection refresh at `0x4afef1`, `0x4aff17` and `0x4aff34` reaches
  `0x496160`. It resolves the selected physics block via `0x511e00`
  and reads acceleration (`0x496175 → 0x5b53a0`), top speed
  (`0x49619d → 0x5b6a20`), then handling (`0x4961c5 → 0x5b5490`).
  Each result goes through `0x4ff550` to its slider. The alternate
  refresh at `0x4a2370–0x4a23e2` uses the same three ratings.
- The range loader `0x599440` reads 15 min/max pairs from GLOBALB
  chunk `0x34a32` into `0x86b3d0`. Each input uses
  Nₖ(x) = (x − minₖ) / (maxₖ − minₖ) before weighting. The final
  three results are clamped to [0.03, 1] by their rating routines.
  The builder at `0x5b4dc0` starts with GLOBALB chunk `0x34600`
  (0x890-byte car records) and builds the acceleration curve at
  `0x5b5ab0` from torque, gearing, wheel radius and mass.
- Acceleration (`0x5b53a0`) is 0.82 × N₁ of the integrated excess
  acceleration plus 0.10 × N₄ of nitrous capacity times its torque
  multiplier, plus 0.08 × rounded transmission level / 3. The raw
  integral at `0x59a350` samples in 1.3410819 m/s steps up to 44.7027 m/s,
  ending early when drag exceeds acceleration.
- Top speed (`0x5b6a20`) is 0.915 × N₀ of the raw speed plus
  0.085 × N₄ of the same nitrous product. The search at `0x5b5930`
  finds the first step where drag exceeds acceleration and caps the
  result by the car's positive speed governor when present.
- Handling (`0x5b5490`) weights nine terms in this order: grip per
  mass (N₇), brake force per mass (N₈), effective suspension stiffness
  per mass (N₆), inverse normalized mass (1 − N₉), rear drive share
  (piecewise around 0.6), inverse normalized centre height (1 − N₁₀),
  inverse normalized yaw scale (1 − N₁₁), and the two aero terms
  (N₁₂, N₁₃). The weights at `0x7a1a94` are
  0.14, 0.10, 0.15, 0.15, 0.10, 0.15, 0.15, 0.08, 0.08.
- In the decoded lot FNG from `FrontB.lzc:0x4b6980`, nodes 4, 3 and
  2 are the acceleration, top-speed and handling backings. Their
  composed centres on the 640×480 centre-origin canvas are
  (−202.316, 179.105), (−0.32, 179.11) and (197.68, 179.11).
  Each backing is 256×32. Handles are nodes 15, 16 and 14 (16×16),
  fills are 10, 12 and 9 (authored 52×6), and caps are 11, 13 and 8.
  The binding strings are at `0x78f61c–0x78f6a4`. Slider setup uses
  margins of 46 (`0x4a2300`, `0x540d04–0x540d18`), giving a
  164-unit track. The ordinary draw at `0x540d20` positions the
  handle at the rated point and sizes the fill by the rated fraction.
  OpenUG2 reads stock ratings from the installed GLOBALB via
  `src/car_rating.c` when binding the lot and applies the layout through
  `src/fe_rating_bars.h`.
- Stock check values from the retail main-menu runtime image, recorded in
  the lot rating report, to three decimals (acceleration, top speed,
  handling): MIATA (0.093, 0.030, 0.405) and SKYLINE
  (0.249, 0.275, 0.509).

## Manufacturer image

- `0x4afe0c` reads the selected car type index. `0x4afe16 → 0x511e60`
  indexes GLOBALB's 0x890-byte records (`0x511e73`), reads the make
  string at record +0xc0 (`0x610170`), and hashes
  `CARSELECT_MANUFACTURER_%s` (`0x511e8e`). Region overrides at
  `0x511ea7–0x511f2c` use VAUXHALL for English Europe's CORSA, OPEL
  for other non-US CORSA cases, and NISSAN and TOYOTA for Japan's G35
  and IS300 respectively. The US path uses the record make.
- `0x4afe22–0x4afe52` binds the texture or uses the
  `GENERICPLACEHOLDER` key (string at `0x790324`). In the decoded lot
  FNG (`FrontB.lzc:0x4b6980`), root image 60 is ManufacturerLogo
  (GUID `0xdcac4`, name hash `0x3e01ad1d`). Its centre is
  (−158, −145, 6), size 128×64, and tint opaque white. OpenUG2 swaps
  the texture on that authored node in `src/fe_lot.c`. Its build-region
  selection uses installed-file markers.

## Idle-clock writers and manual input

- The spin gate at `0x4a5e0e` reads `0x8763f7`, mouse state
  `0x8763d0` + 0x27. The poll at `0x5bf8ce–0x5bf935` stores DIMOUSESTATE
  as wheel +0x1c and, per button, held/pressed/released bytes: button 0 at
  +0x21–0x23, button 1 at +0x24–0x26 and button 2 at +0x27–0x29. The
  spin therefore uses **rgbButtons[2] held, the middle button**, set at
  `0x5bf935`. The second button, at `0x5bf911`, is not the spin gate.
  `0x4a5e0e–0x4a5e34` scales signed horizontal mouse counts by 0.5
  (`0x784260)). `0x4d8a60–0x4d8a7a` adds the resulting input
  times frame seconds times 60 to the model yaw. One count contributes
  +0.5° at 60 Hz. `0x4d8b2a–0x4d8b6e` wraps the angle and
  `0x4a68d2–0x4a69ce` applies it about the showroom Z axis, using
  the same sign as the yaw used to produce the initial forward basis.
- With zero input the ordinary integration branch holds the current
  yaw. The constructor clears the idle preset enable at `0x4eb052`.
  The separate eligible preset path checks 300 seconds at `0x4d88e1`
  and can use the scripted yaw branch at `0x4d8a85–0x4d8b09`.
  OpenUG2 uses the ordinary lot path with SDL middle-button motion and
  the existing UI frame step. The scripted presets follow the static
  trace above.
The direct references to last-input timestamp `0x837aa0` in
`speed2.nocd12.exe` are one read at `0x4d88c1` and seven writes. All seven
copy the clock at `0x8651ac`.

| Write | Trigger |
| --- | --- |
| `0x4eb0ab` | GarageMain construction. |
| `0x4a5bdc` | Idle preset dispatch, called at `0x4d89cf`. The armed flag stays set between presets. |
| `0x4c1d53` | Explicit camera preset selection through `0x4c2100 → 0x4c1d40`. |
| `0x4c1fbd` | Explicit camera preset exit through `0x4c2140 → 0x4c1fa0`, also used before the pose override at `0x4c208f`. |
| `0x4a5e05` | Vertical wheel delta is nonzero, or this is the first zero sample after a nonzero delta. |
| `0x4a5e46` | Middle mouse button is held, including stationary frames. |
| `0x4d8a11` | A car-select orbit channel is nonzero, as reported by `0x4a5660`. |

- **Wheel.** DirectInput stores the relative wheel count at
  `0x5bf8d5` (mouse state +0x1c, VA `0x8763ec`). The latch at
  `0x83640d` records whether the last eligible sample was nonzero
  (`0x4a5dc5–0x4a5e05`). A nonzero result from `0x510c30` skips the
  mouse path. `GenericDialog.fng` or `UI_GenericParts_Browser.fng`
  skips the wheel check and still allows the middle button check
  (`0x4a5d93–0x4a5dc3`).
- **Middle button.** `0x5bf8ce–0x5bf935` records held, pressed and released
  bytes for each DirectInput button. The spin gate reads `rgbButtons[2]`'s
  held byte at `0x8763f7` (`0x5bf935`). `0x4a5e16–0x4a5e34` scales
  signed X and Y counts by 0.5 (`0x784260`), and `0x4d8a60–0x4d8a7a`
  integrates X into yaw at 0.5° per count at 60 Hz. Both mouse writers
  clear the idle arm directly (`0x4a5dff`, `0x4a5e40`).
- **Orbit.** `0x4eb167 → 0x4ea9e6–0x4eaa00 → 0x4c16f3–0x4c1713`
  registers the event list at `0x7f45d8` for both player slots
  (`0x5794b0–0x5794d8`). The event-name table at
  `0x7fad70–0x7fadc4` identifies the IDs. The callback at
  `0x4c16a0 → 0x4a5740` accepts the following camera actions.

  | Channel in `0x4a5660` | `JOY_EVENT_CARSEL_ORBIT_` suffixes and IDs |
  | --- | --- |
  | Horizontal (+0xc) | LEFT `0x42`, RIGHT `0x43`, LEFTRIGHT `0x48` |
  | Vertical (+0x10) | UP `0x44`, DOWN `0x45`, UPDOWN `0x49` |
  | In/out (+0x14) | IN `0x46`, OUT `0x47`, INOUT `0x4a`, gated by `0x8363f4` |

  The digital actions supply signed magnitudes. The analog actions
  subtract the neutral byte 128 (`0x784540`). `0x4a5664–0x4a5696`
  compares the three stored floats to zero each update. A held nonzero
  value keeps the clock reset. The callback skips changes while
  `0x510c30` is nonzero, and `0x4a5703–0x4a5738` clears the stored
  channels if the input slot becomes unavailable. On active orbit,
  `0x4d8a05–0x4d8a25` clears the arm and restores the saved camera via
  `0x453380` if it was armed. `0x4a56ef–0x4a56fe` separately releases
  mover mode through `0x453320` when needed.
- Lot browsing reaches `0x4affa0` through the left/right front-end
  messages. The delayed preview at `0x4ee058 → 0x4d8ec0 → 0x4d8c70` and
  the class-dependent camera blend at `0x4d855b` have no clock write.
  Plain pointer motion, ordinary button edges and generic front-end
  navigation are outside the three input writers.
- OpenUG2 samples the SDL middle-button state each frame and accumulates
  vertical wheel counts. The lot purchase confirmation supplies the
  wheel dialog gate. Recognized controllers supply horizontal and vertical
  orbit activity from the right stick after the existing SDL dead zone.
  This is the host mapping for the two orbit channels. Retail device-specific
  bindings and the separately gated in/out channel have no corresponding
  OpenUG2 bindings in this lot.
