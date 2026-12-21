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
  using 360 at `0x78450c` and zero at `0x7d7d3c`. Each update
  applies at most one subtraction and one addition, rather than a full
  modulo reduction (`0x4d8b2a–0x4d8b6e`).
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
  That function reads the dword at `0x838578`; setters at
  `0x510c50`, `0x510c60` and `0x510c70` write 1, 2 and 0 respectively.
  Their corresponding host states remain unverified.
- **Stepping.** The first preset can start on the arming frame.
  `0x4d8933 → 0x444dc0` checks whether mover elapsed time has reached its
  duration. While the blend is still moving, `0x4d8941` refreshes the
  last-step counter at `0x83592c`. When settled, `0x4d8946–0x4d895a`
  requires strictly more than 1200 frames (`0x7f45d0`, nominally 20 s).
  The scan increments the index at `0x836400`, allows index 49 on the
  first comparison, wraps to zero above it and skips zero enable bytes
  (`0x4d8964–0x4d89b6`). View 0's index 49 addresses view 1's disabled
  first row. View 0's enabled rows 42–48 therefore cycle in order.
  The executable's direct references to `0x836400` occur in that scan only;
  GarageMain construction does not reset it, so the cycle survives re-entry.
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
- OpenUG2 uses fixed-step showroom simulation time and starts a fresh idle
  timer on lot entry. The preset interval counts 60 Hz ticks and requires
  more than 1200, matching `0x4d8946–0x4d895a`; the input clock uses
  rounded 1/4000 s increments. See [CAR-LOT.md](CAR-LOT.md).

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
  and IS300 respectively. These overrides compare the record indices 7,
  0x17 and 0x0e, not the model names (`0x511eb0`, `0x511edf`,
  `0x511efc`, `0x511f19`). The US path uses the record make.
- `0x4afe22–0x4afe52` binds the texture or uses the
  `GENERICPLACEHOLDER` key (string at `0x790324`). In the decoded lot
  FNG (`FrontB.lzc:0x4b6980`), root image 60 is ManufacturerLogo
  (GUID `0xdcac4`, name hash `0x3e01ad1d`). Its centre is
  (−158, −145, 6), size 128×64, and tint opaque white. OpenUG2 swaps
  the texture on that authored node in `src/fe_lot.c`. Its build-region
  selection uses the explicit `OPENUG2_RETAIL_REGION` setting.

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
  The Y count is written to GarageMain +0x24c at `0x4a5e28–0x4a5e34`.
  `0x4d89e2–0x4d89e8` passes the channel block to `0x4a5660`, and
  `0x4a56b5–0x4a56cd` forwards that same value to the vertical mover.
  A held middle button overwrites the orbit vertical channel, including
  with zero on a stationary sample.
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
- The horizontal channel calls `0x4454a0` at `0x4a56a5–0x4a56b0`;
  that function only changes a nonzero mover mode to 1 and does not
  use the supplied value. The vertical channel instead calls
  `0x4454e0` at `0x4a56b5–0x4a56cd`, which writes mover +0x144
  in nonzero mode. `0x44ce49–0x44ce5d` integrates that value into
  eye Z by input × 0.1 × 60 × frame seconds (constant at `0x787120`).
  GarageMain +0x24c is the same vertical channel, relative to the
  +0x23c block passed at `0x4d89e2–0x4d89e8`.
- Lot browsing reaches `0x4affa0` through the left/right front-end
  messages. The delayed preview at `0x4ee058 → 0x4d8ec0 → 0x4d8c70` and
  the class-dependent camera blend at `0x4d855b` have no clock write.
  Plain pointer motion, ordinary button edges and generic front-end
  navigation are outside the three input writers.
- OpenUG2 samples the SDL middle-button state each frame and accumulates
  physical mouse motion for the whole sample before applying that gate,
  matching the combined relative-motion and button poll at
  `0x5bf88a–0x5bf935` and the held-state check at `0x4a5e0e`.
  It also accumulates vertical wheel counts. The lot purchase confirmation supplies the
  wheel dialog gate. Recognized controllers supply horizontal and vertical
  orbit input from the right stick after the existing SDL dead zone. The
  signed vertical channel moves the eye while the mover is settled. The
  callbacks ignore input in blend mode 0, including the completion frame
  (`0x4454c0–0x4454f8`, `0x44ceeb–0x44d0e9`). This is the host mapping for the two orbit channels. Retail device-specific
  bindings and the separately gated in/out channel have no corresponding
  OpenUG2 bindings in this lot.

For the PC image's ordinary polled-device path, registration
`0x579410` calls `0x572120` with the event ID and stores the returned table
record in the listener at `+0xc` (`0x579471–0x579490`). The lookup scans
83 records from `0x7fdd10`, stride `0x20`, using the event ID at record `+8`
(`0x572133–0x572188`); none of the file-backed records has an ID in
`0x40..0x4a`. The per-device poll skips a listener whose `+0xc` is zero
(`0x57b1b0–0x57b1c0`), and a device change repeats that lookup
(`0x57b140–0x57b157`). This narrows the ordinary table-backed route for the
registered orbit actions, including in/out. It does not exclude runtime table
changes or other delivery: `0x579390` can queue a registered event by ID
without consulting the listener's table-record pointer
(`0x5793c0–0x5793fd`).
The three direct calls to `0x579390` are in `0x5809c0`: the first reads
the input-log stream (`0x5809dc–0x580a36`), the second consumes a sequence
of two-byte entries from the object at `0x8650b8`
(`0x580b3a–0x580b92`), and the third reads another stream through
`0x575270` (`0x580c00–0x580c3a`). The constructor at `0x57a860` zeros
the sequence counters `+0x24..+0x30`; the playback state machine `0x57be30`
populates a sequence with low-byte IDs `0xbd`, `0x2d`, `0x25` and `0x1e`
(`0x57be5f–0x57bec0`, `0x57bf3a–0x57bfad`). That sequence does not itself
contain the orbit IDs. This is not a complete provenance proof for every
possible sequence or input stream.

The first generated sequence's loop bound comes from `0x4a7c40`: it returns
3 when `0x89e7b0` is zero, 2 when it is 7, and 3 otherwise
(`0x4a7c40–0x4a7c66`). The loop emits four two-byte entries per iteration,
then one final entry; with an unchanged bound it therefore writes 11 or 15
entries including its first two. The last entry is at most object `+0x50`,
before the separate field at `+0x7c` (`0x57be5f–0x57bec0`). This bounds
that generator's writes; it does not establish that no other code modifies
the sequence or the separately read input streams.

On the third queue route, the playback object reads an 8-bit count from stream
channel 0, then reads that many 19-bit event values from the same channel and passes
them to `0x579390` (`0x580bb0–0x580c3a`). `0x575270` either obtains the
next encoded value or uses the channel's stored default when the stream is
exhausted (`0x575270–0x57531b`). The queue helper searches registered
listeners by the value's low byte and appends only if one matches and the
queue has fewer than 256 entries (`0x579390–0x579403`). A stream value can
therefore reach a registered action without the ordinary device-table
lookup, but this code alone does not establish which values a particular
recording contains.

The playback object's stream pointer at `+0x8c` is initially cleared by
`0x57a860`, and may instead be adopted from global `0x86558c`
(`0x57a91a`, `0x57a97c–0x57a98e`). Another path at `0x57aad0` allocates a
`0x40000`-byte buffer, initializes it through `0x575020`, and stores it at
that offset when its guards pass (`0x57aad3–0x57ab1a`,
`0x57ab84–0x57abe2`). The teardown at `0x57a9c0` can transfer the pointer
back to `0x86558c` (`0x57aa15–0x57aa24`). This traces two pointer sources;
it does not determine the event values in a particular stream.

The matching recording path writes the queue count as 8 bits on stream channel 0 and
then packs each queued event's 16-bit word and byte `+2` into a 19-bit
value on the same channel through `0x575140` (`0x580c4a–0x580c6d`,
`0x580ca2–0x580cd9`). Recording is gated by playback-object `+4`, and the
loop takes its entries from the queue at `0x865984`. This ties the channel
format to the event queue; it does not prove which events a recording
contains or eliminate other writers to the stream.

`0x575140` takes value, bit width, then channel; `0x575270` takes bit width
and channel. The three direct calls to the generic recording wrapper
`0x579130` use channels 4, 1 and 2, respectively
(`0x5e6c56–0x5e6c5e`, `0x5ea38c–0x5ea391`,
`0x5fa7ca–0x5fa7d2`). The direct channel-0 calls at
`0x580c6d` and `0x580cd9` therefore encode the count and event fields
shown above. This call-site inventory does not exclude indirect calls or
mutation of the underlying buffer.

`0x579390` shifts the queued event value right by 16 and uses that result
as an index into records at `0x8655a0`, stride `0x1c8`
(`0x579390–0x5793a5`). The static initializer constructs two records there
(`0x77d9c0–0x77d9d6`); the helper itself shows no index check. Normal
recordings may constrain the device byte elsewhere, but the 19-bit stream
field alone permits more than two high-bit values. The recorded values and
all producer constraints must be checked before inferring valid playback
indices.

For the ordinary device-poll producer, initialization assigns record
`+0x1b4` values 0 and 1 at `0x865754` and `0x86591c`
(`0x57955f–0x579569`). The poll loop visits the two records and appends
that byte to each event (`0x580a80–0x580ad8`, `0x57b1e8–0x57b207`).
If those fields retain their initialized values, events from that producer
have valid device indices. The same queue can also receive other producers,
so this does not bound every value that reaches the recording path.

The second queue producer reads each generated sequence entry as two bytes,
combines them as `low + (high << 8)`, and passes that value to
`0x579390` (`0x580b62–0x580b92`). Its upper 16 bits are therefore zero,
so that call selects device record 0. The input-log route separately requests
a 19-bit value and passes the returned value directly to the same helper
(`0x5809fe–0x580a36`); the log's producer and contents still determine its
index.

The corresponding input-log writer is earlier in `0x5809c0`: after the
ordinary poll loop, it writes the queue count with width 8 and channel 2,
then writes each entry's word and device byte as a width-19 value on the
same channel (`0x580ae8–0x580b2f`). Playback of that log takes the branch
at `0x5809dc` and jumps past this poll-and-write section to `0x580b3a`.
The generated-sequence and second-stream queues are also appended only
after the writer. Thus the log written on the ordinary poll path records
the poll queue, before those later producers append their entries. With the
observed device IDs and unchanged listener table, that narrows the source
of logs produced by this path; it does not constrain externally supplied or
modified logs.

For the input-log route specifically, `0x57e2a0` decodes a variable-length
record: the header's low nibble selects a channel and its high nibble gives
the following byte count. The decoder combines those bytes into a 32-bit
register, checks the requested channel, and returns the resulting value
without applying the caller's requested bit width (`0x57e2b0–0x57e39f`).
The paired writer normally supplies a 19-bit value, but an externally
supplied log is not bounded to 19 bits merely by the read call's argument.
Consequently this decoder alone does not bound the high bits used as the
queue helper's device index.

Before registration stores the lookup result, the listener constructor
`0x579360` explicitly clears listener `+0x0c` (`0x579374–0x579379`);
`0x579410` then inserts it and assigns the return from `0x572120`
(`0x579451–0x579490`). The device-change update assigns a fresh result from
that same lookup (`0x57b140–0x57b157`). Thus both shown assignment paths
use the scanned table, with a null initial value. Other stores at the same
displacement occur in unrelated objects, and adjusted-base or indirect
mutations have not been excluded.

A full linear scan for literal references to gate `0x8363f4` found reads
at `0x44ce63`, `0x4a5829`, `0x4a584e`, `0x4a5871`, `0x4a5ec2` and
`0x4d8919`, but no direct literal write. In particular, the first read also
chooses whether the camera's `+0xa8` angle is clamped
(`0x44ce63–0x44cea1`), while the three `0x4a58xx` reads gate the in/out
channel stores. The scan does not exclude adjusted-base, overlapping or
runtime writes, so it does not establish that the gate remains at any value.

The device snapshot serializer `0x57b240` iterates both device records and
24 offsets from `0x7fab48–0x7faba4`, addressing each byte as record
`+0xb8 + table_value` (`0x57b2df–0x57b3b0`). Its read branch can write
through that computed address (`0x57b334–0x57b357`). In the inspected
file-backed table the offsets are between `0x8f` and `0xb0`, so that loop
addresses record bytes `+0x147..+0x168`, not the device index at
`+0x1b4`. The serializer calls other routines before and after the loop;
this bounds the table-driven writes themselves, not all indirect mutations.

A full linear scan for explicit stores at register-relative `+0x1b4`
found 36 candidates outside the two absolute device-index assignments. One
is a copy at `0x401dd7`: `0x401d40` copies fields through `+0x1c9` from
one caller-supplied object to another (`0x401d40–0x401e22`). For example,
the direct call at `0x425761` supplies the receiver at caller `+0x20`.
That shows an additional way a byte at this displacement can change, but
does not identify the device records as its receivers. Other candidates,
overlapping stores and adjusted bases still require their own provenance.

On the newly allocated stream path, `0x57aad0` initializes channel 0's
entry at stream `+0x30` with repeat-count width 8 and default value 0
(`0x57abaa–0x57abad`). If `0x575270` reaches the end of that stream, it
returns the channel default and marks exhaustion (`0x5752b0–0x5752cd`);
for this initialized channel, an exhausted count read therefore returns 0.
A stream adopted from `0x86558c` can have a different history or contents.

Two more `+0x1b4` candidates have identifiable destinations on their shown
call paths. `0x403fc0` copies the byte along with fields through `+0x1c9`;
its direct calls at `0x427623`, `0x42763a` and `0x42bf19` use stack-local
destinations (`0x4275e6–0x42763a`, `0x42bf00–0x42bf19`). This does not
exclude indirect calls or other aliases. The store at `0x559dc3` clears the
byte in the receiver of constructor `0x559c90`, which installs table
`0x79d2d0`; its direct caller allocates `0x250` bytes before invoking it
(`0x559c90–0x559dc3`, `0x55c8d0–0x55c90a`). That allocation path does not
use either static device record. Other candidate stores and aliases remain
to be traced.

The `0x404fdd` and `0x404ffe` candidates belong to `0x404ef0`, which
caches a selected index at receiver `+0x1b4` alongside a generation at
`+0x1b8`. It traverses receiver points starting at `+0x10` in `0x10`-byte
steps and uses the signed byte at `+0` as their count; the empty case stores
zero (`0x404ef0–0x405017`). The `0x40f87f` candidate updates the same
index after shifting those point records and reducing that count
(`0x40f7a0–0x40f87f`). On the route through `0x4275e0`, two local objects
are initialized by `0x403fc0`, then passed to `0x404ef0`
(`0x427614–0x42763a`, `0x4279c6–0x427a0a`). These calls therefore write
stack-local objects, not the static device records. Other calls to these
helpers use caller-supplied receivers: for example `0x41d160` forwards its
receiver through `0x415590` to `0x404ef0`, and also calls `0x40f7a0`
(`0x41d218–0x41d22c`, `0x415590–0x4155af`). Their full receiver provenance
and other candidate writers remain to be traced.

The `0x4f9e67` candidate is a constructor clear: `0x4f9d90` installs
vtable `0x79770c` and initializes several members, including `+0x1b4` to
zero (`0x4f9db9–0x4f9e67`). One direct factory allocates `0x1b8` bytes
and calls that constructor on the allocation (`0x4fc190–0x4fc1ca`);
another constructor calls it on its own receiver and then replaces the
vtable with `0x797a30` (`0x4fb320–0x4fb35d`). The sole direct call to that derived constructor in the linear scan also
uses a fresh allocation, of `0x1bc` bytes (`0x4fd450–0x4fd48a`). Neither
allocation path initializes the static device records; indirect calls and
other aliases are not excluded.

The `0x449cd0` candidate is indexed through a different layout:
`0x4498a0` computes its destination base as receiver plus `0x88` times
its first argument, reads a selector at base `+0x1a0`, and writes several
adjacent dwords beginning at base `+0x1b4` (`0x4498af–0x4498c7`,
`0x449cad–0x449ce6`). Its caller `0x450470` also accesses receiver
`+0x1c54` and writes the `0x450527` candidate using a base derived from
both supplied indices (`0x450470–0x450527`). The direct call at `0x4554e4`
passes its receiver unchanged and supplies the index read from `+0x1c30`
(`0x4554bf–0x4554e4`). These identify related indexed writes but do not by
themselves bound the indices or establish the receiver's allocation.

Four more matches occur during fresh-object construction on their direct
factory paths. `0x4e1bf0` installs table `0x795d48`, clears `+0x1b4`,
and later stores a lookup result there (`0x4e1c2c–0x4e1c88`,
`0x4e1d1c–0x4e1d30`); `0x4e2050` allocates `0x1b8` bytes for it.
`0x4ea900` installs table `0x7954c0` and stores lookup results at `+0x1b4`
on alternative branches (`0x4ea934`, `0x4eaa32–0x4eaa4c`,
`0x4eab55–0x4eab77`); `0x4eb130` supplies a `0x280`-byte allocation.
These factory paths do not use the static device records, but they do not
exclude indirect calls with other receivers.

At `0x4f63a2`, constructor `0x4f6130` stores a lookup result at receiver
`+0x1b4` after initializing a linked-list header and other members
(`0x4f614f–0x4f6170`, `0x4f6363–0x4f63a2`). Its direct caller at
`0x4f8d54` supplies the result of a `0x290`-byte allocation
(`0x4f8d28–0x4f8d54`), so that invocation does not target either static
device record. The constructor may also be reached indirectly.

The `0x4d4e9c` store is in `0x4d4d50`, which writes a series of lookup
results into its receiver. Constructor `0x4e65b0` calls that helper with
its own receiver after installing table `0x796248`; a direct factory
allocates `0x1cc` bytes for that constructor (`0x4d4e52–0x4d4eb0`,
`0x4e65cd–0x4e65f6`, `0x4e66c3–0x4e66d3`,
`0x4f22f0–0x4f232a`). The `0x5d11cb` store uses the object pointed to by
receiver `+0x1c`. On the constructor path, that pointer is populated from
a fresh `0x988`-byte allocation (`0x5d0f9a–0x5d0fec`); the subsequent
store clears its `+0x1b4` (`0x5d11bf–0x5d11cb`). These shown paths do
not identify the static device records as destinations, and indirect
constructor calls or later pointer changes require separate analysis.

The `0x5a6c5a` candidate writes a dword in an output buffer supplied to
`0x5a6bd0`, along with adjacent values and an eight-dword copy
(`0x5a6c25–0x5a6c6f`). Its direct caller `0x5ac4f0` first copies
`0xac` dwords into that output buffer; `0x5b4dc0` supplies the buffer at
its receiver `+0x30` (`0x5ac4f0–0x5ac54b`,
`0x5b4de2–0x5b4dfc`). Thus on this route the candidate's address is
receiver `+0x1e4`, not receiver `+0x1b4`. The ultimate receiver and other
possible indirect calls still need tracing.

The `0x5b024f` match is another adjusted-base write: constructor
`0x5b0030` sets `eax` to receiver `+0x40`, increments it by four each
iteration, and runs four iterations before storing through `eax +0x1b4`
(`0x5b01dc–0x5b01f6`, `0x5b0240–0x5b0288`). The resulting addresses
are receiver `+0x1f8`, `+0x1fc`, `+0x200` and `+0x204`, rather than
receiver `+0x1b4`. The constructor installs table `0x7a2560`
(`0x5b004b–0x5b0054`); this observation does not rule out aliases from
other bases.

There is a concrete static receiver for the indexed route above. The
three-argument wrapper `0x455af0` forwards its arguments to `0x454970`
with receiver `0x828770`; the branch containing `0x4554e4` retains that
receiver in `esi` (`0x455af0–0x455b04`, `0x454970–0x454979`,
`0x4554bf–0x4554e4`). Startup also calls `0x447c40` on `0x828770`,
clearing its count at `+0x1c2c` and selected index at `+0x1c30`
(`0x77bd80–0x77bd85`, `0x447c40–0x447c5b`). This identifies one
receiver path, but the indexed stores also depend on their supplied indices.
On the branch to `0x4554e4`, the second index is 1 when the state at
receiver `+0x1c34` is 10, 12 or 14, and 0 otherwise
(`0x454973`, `0x4553ec–0x45540b`, `0x4554da–0x4554e4`).

The selected index is subsequently recomputed from the count and the
records at `+0x1a8`, stepping backward by `0x88` bytes
(`0x450c3e–0x450c7a`, `0x4489b7–0x448a02`,
`0x456a17–0x456a60`). One count loader takes a signed byte and caps it at
50, without a lower clamp (`0x4437d0–0x4437e5`); its caller loads the
source from a list and otherwise sets the count to 1
(`0x44a4d0–0x44a50b`). Another path increments the count only when its
previous value is less than 50 (`0x45079c–0x4507ac`,
`0x45085a–0x45086f`). The initialization alone therefore does not
establish a bound on every later index or exclude other receiver aliases.

One ultimate receiver for the `0x5a6c5a` output-buffer route is a local
car object in the event-car builder. `0x5260b0` constructs it at its
stack address `esp +0x50` and passes that same address to `0x5b6ad0`
after pushing three arguments (`0x5260f1–0x5260fc`,
`0x526376–0x526386`). On the valid-record branch, `0x5b6ad0` forwards
its receiver to `0x5b4dc0` (`0x5b6ad0–0x5b6ad7`,
`0x5b6ca0–0x5b6ca7`). The adjusted output store on this path is therefore
inside that stack-local object. Other calls to `0x5b4dc0` and aliases
remain separate paths.

The remaining byte stores at `0x4fc57d` and `0x4fcb8a` are both in
`0x4fc1f0`, which retains its incoming receiver in `esi`
(`0x4fc1f0–0x4fc1f6`). The former clears receiver `+0x1b4`; the latter
sets it to 1 when the tested state is 4 (`0x4fc57b–0x4fc586`,
`0x4fcb7a–0x4fcb91`). The file-backed table installed by `0x4f9d90`
contains `0x4fc1f0` at slot `+8` (`0x797714`), connecting these stores
to the `0x1b8` allocation path described above. The derived constructor
replaces that table with `0x797a30`, whose slot `+8` instead contains
`0x4f2ca0`. This identifies the base-table dispatch target and one
allocation path; it does not establish every receiver of an indirect call.

The indexed float store at `0x44985d` is another write through the
camera-record layout: `0x449520` uses its receiver in `esi`, multiplies
receiver `+0x1c30` by `0x88`, and adds a component-dependent offset
before the store (`0x44952e`, `0x449847–0x44985d`). Its direct caller
`0x456940` retains its receiver in `ebx` and forwards it at `0x4574bf`;
the call at `0x581301` supplies the static receiver `0x828770`
(`0x456968–0x45696b`, `0x4574b6–0x4574bf`, `0x5812f5–0x581301`).
As with the other indexed stores, this identifies a receiver path without
establishing bounds for every possible index.

The `0x45bc02` dword store clears constructor receiver `+0x1b4`;
`0x45bb00` initializes the surrounding members and installs table
`0x789ee0` (`0x45bb18–0x45bb4b`, `0x45bbce–0x45bc20`). The entry
at `0x46df40` requests `0x1d4` bytes and, if allocation succeeds,
tail-calls that constructor with the allocation as receiver
(`0x46df64–0x46df78`). That path does not use either static device
record; other possible callers remain to be examined.

Two further candidates, `0x46e1be` and `0x46e322`, write that same
member in helper `0x46dfe0`. Its direct caller `0x47bdf0` forwards
its receiver (`0x47bdf0–0x47be0e`), and the file-backed table
`0x789ee0` contains `0x47bdf0` at slot `+0x14` (`0x789ef4`). Thus
the constructor's allocation path also supplies a concrete virtual
dispatch path for these stores. This does not exclude calls with other
receivers or later changes to the object's table.

Three remaining dword/float candidates share an output-buffer chain.
`0x48a3b0` copies members from its argument into its receiver, including
the float at `+0x1b4` (`0x48a3b0–0x48a3b9`, `0x48a655–0x48a691`).
`0x48e6c0` passes its first argument as that receiver and subsequently
writes the same output's `+0x1b4` at `0x48ed3a`
(`0x48e6f1–0x48e6fa`, `0x48ed33–0x48ed51`). Its direct caller
`0x48f660` forwards its own first argument to that output
(`0x48f660–0x48f671`). Separately, `0x48ed60` writes its first
argument's `+0x1b4` at `0x48f5e9` (`0x48f2df`,
`0x48f5da–0x48f5fe`). Several callers pass adjusted buffers, such as
the `+0x1c0` destination at `0x61914e–0x619156`; the base pointer's
provenance and the other caller paths still need tracing.

The two `0x5f78d3` and `0x5f7920` stores clear the same member in
initializer `0x5f7840`, which uses its incoming receiver as `edx`
(`0x5f7840–0x5f7845`, `0x5f78c1–0x5f7926`). Constructor `0x5fc730`
passes that initializer to an array helper for six `0x1f0`-byte elements
starting at its own `+0x30` (`0x5fc748–0x5fc777`). On the direct
startup path, the constructor receiver comes from a `0x2780`-byte
allocation (`0x60a6de–0x60a6fd`). This identifies those array elements
on that path rather than either static device record.

The `0x569d8d` dword clear is in constructor `0x569cc0`, which keeps
its receiver in `esi` and clears surrounding members as well
(`0x569cdc`, `0x569d69–0x569dbd`). The direct factory `0x56c150`
allocates `0x1e8` bytes and supplies that allocation to the constructor
(`0x56c166–0x56c18a`), giving another path distinct from the static
device records. Indirect invocations are not ruled out.

The stores at `0x7483aa` and `0x74856d` operate on a different
allocated context. `0x748580` requests `0x1cc` bytes, keeps the result
in `esi`, stores it in its first argument at `+0x44`, and registers
`0x748500` as a callback (`0x748583–0x7485af`,
`0x748625–0x74863a`). The callback reloads that pointer from its
argument's `+0x44`, increments its `+0x1b4` on one branch, and on the
other passes it to `0x748360`, which clears the field
(`0x748500–0x74851e`, `0x748565–0x748574`,
`0x748375–0x7483aa`). This traces the allocation-and-callback route;
the callback argument or its pointer could also be supplied by other paths.

At `0x702513`, the store targets the pointer returned by `0x702370`,
not the wrapper passed to `0x7024d7` (`0x7024db–0x702513`). The
helper requests `0x4954` bytes through `0x702edf`, clears the returned
buffer, and returns it on its successful path (`0x70237d–0x7023c4`,
`0x70241a`). The allocation helper can dispatch through a configured
allocator or fall back to `0x75c6c8` (`0x702edf–0x702eec`,
`0x70247f–0x7024af`), so the ultimate address depends on that allocator.

The `0x708004` candidate also reaches that allocated context on a shown
path. `0x700b92` gives `0x7024d7` the address of its receiver's `+4`,
where the allocator result is stored; later `0x700c31` passes that
`+4` value to `0x702e47` (`0x700b84–0x700b92`,
`0x700c1a–0x700c31`). The latter forwards it in `ebx` through
`0x702c9d` and `0x7081db`; `0x707cf8` retains it in `esi` through the
store (`0x702e47–0x702e54`, `0x702cb7–0x702cc4`,
`0x7081db–0x7081e6`, `0x707cf8–0x707d00`, `0x707ff3–0x708004`).
This establishes that route, without excluding other callers or pointer
updates between initialization and use.

The two `esp +0x1b4` scan matches are stack writes on their shown
paths. `0x48bf9b` occurs after allocating a `0x3e4`-byte frame and
initializes a run of stack dwords (`0x48bdf3–0x48bdf6`,
`0x48bf38–0x48bfbc`). `0x60ebc3` writes a temporary in a routine with
a `0xab4`-byte frame, then immediately reads it for arithmetic
(`0x60d7f3–0x60d7f6`, `0x60ebb5–0x60ebdc`). Neither match by itself
identifies a store to a static device record.

A follow-up linear scan found no explicit byte, word, dword, qword or
xmmword register-relative memory-destination instruction with displacement
`+0x1b1`, `+0x1b2` or `+0x1b3`. Those are the immediately preceding
starts from which a multi-byte store could overlap `+0x1b4`. This result
does not cover larger stores starting farther away, adjusted bases, string
operations, or instructions missed by the linear disassembly.

An indexed writer can reach the device index despite not using a literal
`+0x1b4` displacement. In the queue-consumption loop, `0x580d51` writes
the high byte of the event word to `0x865658 + device * 0x1c8 + low`,
provided the event's low byte is nonzero (`0x580d20–0x580d51`). Since
`0x865658` is device-record base `+0xb8`, low byte `0xfc` addresses
record `+0x1b4`. The write changes only the low byte of that dword. A
queued event with device byte 0 or 1 and low byte `0xfc` would therefore
write the corresponding device index byte; this is a conditional address
calculation, not evidence that such an event is normally queued.
Low bytes `0xfd`, `0xfe` and `0xff` similarly address the next three
bytes of that index dword. The constructor's explicitly cleared input-byte
region ends at low-byte index `0xf8`, so these addresses lie beyond that
initialized region even though they remain within the record.

The ordinary poll requires a nonnull listener lookup result, and the 83
file-backed entries inspected at `0x7fdd10` contain no event ID `0xfc`.
The stream routes instead call `0x579390`, which queues only when it finds
a listener whose ID matches the low byte (`0x5793a5–0x5793fd`). Thus an
unchanged ordinary lookup table prevents this particular polled event,
while stream delivery still depends on whether an `0xfc` listener can be
registered and on the stream contents. Other mutations of the records or
table are not excluded.

That poll-path inference also depends on the callback return values.
The inspected 83 lookup records reference six distinct callback addresses:
`0x571bd0`, `0x571c10`, `0x571c70`, `0x571cc0`, `0x571d50`, and
`0x5795c0`. Their nonzero event returns combine a listener's ID at
`+8` with a value in the high byte, or return that ID with `0x100` added
(`0x571bf3–0x571c05`, `0x571c58–0x571c60`,
`0x571cab–0x571cbd`, `0x571d32–0x571d44`,
`0x571e21–0x571e4c`, `0x571f71–0x571f99`,
`0x579664–0x579672`). The file-backed lookup IDs are all below `0xf0`,
so these shown callbacks cannot produce low byte `0xfc` from an
unchanged matching table entry. Runtime callback or table changes remain
separate cases.
Within the decoded callback bodies at `0x571bd0–0x571f9f` and
`0x5795c0–0x5796c6`, the inspected explicit stores do not target a
register-relative `+8`; the callbacks do update other listener fields.
This narrows direct changes to the listener ID during these callbacks,
but does not exclude adjusted bases, nested calls or other callback
implementations.

The device-record constructor also uses an implicit string store worth
separating from the index. `0x57c240` clears `0x3e` dwords starting at
receiver `+0xb8`, then one byte at `+0x1b0`
(`0x57c2f1–0x57c302`). Those writes end before `+0x1b4`. Both static
records lie in the same zero-filled `.data` virtual tail described below;
their index dwords therefore start as zero at load, before the explicit
assignments of 0 and 1 at `0x57955f–0x579569`.

The gate `0x8363f4` lies in the executable's `.data` virtual tail:
that section begins at `0x7e8000`, has virtual size `0xd35f8`, and has
only `0x35000` bytes of file-backed data. A normal PE loader therefore
initializes this byte to zero before startup code runs. This initial value
does not exclude later writes through adjusted pointers or other runtime
mechanisms; the earlier literal-reference scan alone cannot establish its
value when the camera input is processed.
Searching the file bytes for the little-endian address `0x8363f4` finds
only the six instruction operands already listed in the literal-reference
scan, with no additional exact pointer in the file-backed data. This does
not rule out a pointer constructed from a neighboring address or supplied
at runtime.

One adjusted-base writer can reach the gate: message handler `0x4a1690`
passes the string returned by `0x50ced0` to unbounded copy `0x43dbd0`
with destination `0x836390` (`0x4a16a5–0x4a16b7`). The gate is byte
`0x64` of that destination, so a source string of length at least 100
causes the copy to write it. When its receiver `+0xc` is nonzero,
`0x50ced0` returns `0x83a8b0` (`0x50ced0–0x50cedc`). The handler is
slot `+8` of screen table `0x794f00`; its constructor starts the editor
with an empty string and maximum 12 (`0x4bd332–0x4bd3a2`,
`0x555fc4–0x555fe8`, `0x4ff3b0–0x4ff3ea`). The `0x551270` input path
checks the current position against that maximum before appending
(`0x5512f8–0x55130d`). Thus this shown initialization and input path
stays short of the gate, but other writes to the source buffer, limit or
copy destination remain separate cases.
On the confirmed-entry path, `0x5512ad` calls `0x54c7f0`, which sends
message `0xda5b8712` through the screen's virtual slot `+8` before
clearing the editor buffers (`0x54c818–0x54c847`). The cancellation path
`0x54c8a0` first copies the original buffer back to `0x83a8b0` with a
256-byte bound, but sends message `0xc9d30688` instead and then clears
both buffers (`0x54c8a3–0x54c8fc`). This distinguishes the shown commit
and cancellation routes; other buffer writers still need classification.
Another direct copy to `0x83a8b0` at `0x54e5f5–0x54e604` restores the
original editor buffer with a 256-byte bound, then immediately clears
both buffers before calling `0x51dc80` (`0x54e609–0x54e643`). The
separate cleanup `0x51dc80` also clears each 256-byte buffer with
`rep stosd` (`0x51dc9c–0x51dcb3`). These paths do not themselves show
a long string surviving to the confirm callback.
Two other direct calls copy fixed strings to neighboring address
`0x8363a0`: `0x4d6476` copies the empty string and `0x4e789a` copies
the 18-byte `UI_OLX_Message.fng` string. The gate is 84 bytes beyond
that destination, so neither of these fixed-source copies reaches it.
The other direct use of `0x836390` as an immediate pointer passes it to
`0x4bcdb0` (`0x4e6833–0x4e683a`). That helper passes the argument as
the source of a copy into its stack buffer (`0x4bcdc9–0x4bcde8`), so
the copy itself reads the neighboring buffer rather than writing the gate.

For the two-device registration wrapper `0x5794b0`, the linear scan's
direct calls use four immediate IDs (`0x48`, `0x49`, `0x51`, `0x52`)
or one of two file-backed ID lists (`0x44f2bd–0x44f2ec`,
`0x4c16ee–0x4c1713`, `0x52cddd–0x52ce1a`). The first list contains
`0x40..0x4a`; the second has 21 IDs ranging from `0x1e` to `0x33`.
Neither contains `0xfc`. This constrains those shown wrapper calls, not
all direct calls to `0x579410`, indirect registration, or runtime changes
to the lists.

One nonconstant argument in the direct registration inventory is also
bounded: before the `0x4566ba` call, `0x456686–0x4566ab` computes
`esi` as `0xd3` when receiver `+0x1c34` equals 11 and `0xd4` otherwise;
that register is the ID passed to `0x579410`. Neither value is `0xfc`.
The other registration paths still require their own provenance checks.
Within `0x456355–0x45689b`, every direct registration uses an immediate
ID in `0xd3..0xf8` except the already bounded `esi` argument at
`0x4566ba`; branch tails at `0x456393`, `0x456666` and `0x456799`
also supply immediate IDs in that range. None of these paths supplies
`0xfc`. This includes IDs above the normal poll table's maximum, so the
absence of `0xfc` cannot be inferred merely from that poll table.

The direct registration calls in `0x60600c–0x606343` use immediate event
IDs between `0x4c` and `0xc2`, including shared branch tails at
`0x6062f6–0x6062ff`. They therefore do not register `0xfc` on these
paths. The device argument is separately supplied from receiver `+8` on
most of these calls; this observation does not constrain indirect calls
or other registration routines.
The other direct-call groups identified in the linear scan pass immediate
IDs: `0xa5..0xae` at `0x410489–0x41056a`, `0xb8..0xbb` at
`0x416b2e–0x416b90`, `0x8f..0xa0` at `0x41e081–0x41e220`,
`0x4d..0x55` at `0x451117–0x4511c6`, and `0x56..0x69` at
`0x453401–0x453559`. Startup and reset paths register IDs 1 or 2
(`0x579523–0x579534`, `0x579587–0x579598`,
`0x57c39b–0x57c3a5`); `0x52ce25` registers `0x34`. None of these
direct paths registers `0xfc`. Indirect calls, entry into shared tails,
and changes to existing listener records remain separate possibilities.
The file contains no exact little-endian pointer to `0x579410`; its direct
calls use relative displacements. This reduces evidence for a static
function-pointer entry but does not exclude computed pointers, jump stubs,
or calls supplied at runtime.
The listener constructor `0x579360` copies its first argument to listener
`+8`; its only direct call found in the linear scan is the allocation path
inside `0x579410` (`0x579360–0x57936a`, `0x579451–0x57945e`). The
queue lookup compares the full listener dword against the event's low
byte (`0x5793ad–0x5793c3`). The identified direct registration IDs thus
cannot match `0xfc` while those stored IDs remain unchanged; later writes
to listener records and indirect construction remain unclassified.

A separate indexed device-byte writer occurs at `0x57b357`: when receiver
`+0x41` is set and its buffer bounds check passes, it copies a byte from
receiver `+0x1e8 + position` to device base `+0xb8 + table_value`
(`0x57b2f0–0x57b357`). The loop uses 24 dwords at
`0x7fab48–0x7faba4` and iterates both device records
(`0x57b395–0x57b3b0`). The file-backed values range from `0x8f` to
`0xb0`, so with that table unchanged these writes reach record offsets
`+0x147..+0x168`, not the index at `+0x1b4`. A changed table or adjusted
device base would require separate analysis.
