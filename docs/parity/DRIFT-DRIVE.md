# Drift driving

PC 1.2 address trace, read from the locally supplied executable with
`../re-venv/bin/python -P ../re-tools/dis.py`, `xref.py`, and `str.py`.
No game was executed. Addresses are virtual addresses. `E` below is the
effective parameter block copied from the car record at `record+0x110`.
Observations describe the instructions; host mappings and unresolved producers
are explicitly distinguished below. Handling arrays remain in the user's files.

## Mode selection and shared physics

* `0x53f845` sets the drift byte `0x89e7d9` in the quick-race drift setup.
  The event setup at `0x5323ba–0x5323cd` sets it for mode byte `+0xf == 5`,
  except the separate `+0x34 == 2` path. This is separate from route subtype,
  lap count and opponent count. Downhill clears opponents at
  `0x53f8a0–0x53f8c2`; it does not select another tyre/engine solver here.
* Physics readers also accept the alternate drift selector `0x890104` and,
  in several shared family predicates, `0x890114`. Drag selectors
  `0x89e7d8/0x890108` take precedence in those predicates.
  **Not found:** complete writers/reachability of the alternate selectors.
* `0x5b60d2–0x5b6134`, `0x5b59ee–0x5b5a55`,
  `0x5b6c3d–0x5b6ca7` and refresh `0x5b4fc0–0x5b5043` select variant 3
  for drift. `0x5b4dc0` first builds/upgrades/tunes the ordinary effective
  block; variant 3 calls `0x5a7750` at `0x5b4f15`, then rebuilds the
  derived performance curve through `0x5b5ab0`.
* The common preparation `0x5b0520` performs aero, wheel coupling and late
  work; its drift predicate at `0x5b0641–0x5b0670` adds `0x5ac260`.
  It does not replace the engine, clutch, transmission or wheel integration.

## Parameter composition and provenance

`0x5a7755–0x5a779a` chooses three banks using the effective rear drive share
`E+0x1c0`: <0.2, 0.2 through 0.8, >0.8 (threshold words
`0x784554`, `0x7850ec`). Bank address is `0x7fc2e4 + bank*0x144`.
`0x5a7530` reads 22 floats: eleven low endpoints followed by eleven high
endpoints, interpolated by the category's upgrade amount. Those endpoints
are executable data, not literals in the implementation.

| Endpoint index | Effective field / car record source | Operation / instructions |
|---|---|---|
| 0 | brake bias `E+0x27c` / `record+0x38c` | add, then clamp 0..1; `0x5a7633–0x5a7676`, `0x5a7692–0x5a76d7` |
| 1 | rear drive share `E+0x1c0` / `+0x2d0` | add; `0x5a7655–0x5a7676` |
| 2,3 | aero front/rear `E+0x264/+0x268` / `+0x374/+0x378` | multiply; `0x5a7539–0x5a757c` |
| 4 | selected yaw inertia scale `E+0x160` / `+0x270` | multiply; `0x5a7580–0x5a75a0` |
| 5 | mass `E+0x110` / `+0x220` | multiply, rebuild basic inertias; `0x5a75a2–0x5a75bc`, `0x5a76dd–0x5a7739` |
| 6 | centre z `E+8` / `+0x118` | subtract, clamp nonnegative; `0x5a75be–0x5a75d9`, `0x5a7678–0x5a7692` |
| 7,8 | front/rear peak tyre grip `E+0xdc/+0xfc` / `+0x1ec/+0x20c` | multiply; `0x5a75db–0x5a7618` |
| 9,10 | front/rear sliding tyre grip `E+0xe0/+0x100` / `+0x1f0/+0x210` | multiply; `0x5a761a–0x5a7631` |

The category inputs are weight (mass/yaw scale), suspension (centre),
tyres (grip), aero (downforce), brakes (bias), transmission (drive share).
The builder's category values are fractional levels: `0x5a6580` sums the
installed component axes, averages at `0x5a663c`, stores three times the
amount at `0x5a681b–0x5a6827`; `0x5a7530` multiplies by `0x786348`
(one third). Transmission/suspension average three axes, aero two
(`0x5a65a1–0x5a65c9`). The host supplies these means separately from the
gearbox's rounded axis-2 level. The ordinary readers continue reading stock,
upgrades, uniques and tuning from the user's GLOBAL car table.

`0x5a77ab` zeros `E+0x2a0`, the NOS capacity (`record+0x3b0`). This is
**not** the speed governor (`record+0x3a0`). No replacement engine torque,
engine-braking or RPM table is written by this variant. Service and handbrake
torque magnitudes are also unchanged by this function.

## Runtime differences

* **Lateral tables:** the common wheel retains the per-axle block supplied
  by `0x5b5e65–0x5b5e76`, stored at wheel `+0x18` by `0x5a81c9`.
  `0x59d510` samples the existing lateral table pointer bank
  `0x7fc7d4..0x7fc7ec`. There is no drift predicate in this sampler.
  **Not found:** a drift replacement of the lateral table pointers or angle,
  load-reference and lateral-factor fields. The implementation retains them.
* **Grip:** `0x5a4dad–0x5a4de8` excludes drift from the ordinary player
  grip factor at `0x7fc060`. `0x5a4faa–0x5a50ba` skips the ordinary
  rear slide/contact-memory bonus entirely in drift. Keep the shared base
  q/location multiplier; omit the ordinary role factor and tilt/slide/contact bonus.
* **Steering:** `0x405e70–0x405e88` bypasses the recent-contact steering
  cut in drift. The keyboard countersteer branch selects curve `0x7e9ec4`
  at `0x406038` instead of ordinary `0x7e9eb0`. The rate branch chooses
  scalar `0x783ae8` at `0x406172` instead of `0x783ae4`.
  Analogue steering likewise has mode branches at `0x406b28–0x406b78`
  (drift latched limit curve `0x7e9fc8`) and `0x406c07–0x406c4b`
  (countersteer `0x7e9ec4`). The existing host Stage1 input boundary is the
  keyboard filter, including its already documented fixed history producers;
  the analogue controller is not introduced by this change.
* **Aero/stabilising:** `0x59e7b4–0x59e806` selects the fourth power of
  nonnegative velocity/forward alignment in drift; ordinary uses the square
  with its lower bound. This is the existing `ResInput.alternate` equation,
  distinct from `alternate_movement` (which disables aero). It is not a
  licence to turn off all body damping or stabilization.
* **Yaw assist:** `0x5ac260–0x5ac3bd` computes wrapped body-heading minus
  velocity-heading in radians. When that angle and steering have positive
  product and >=2 contacts exist, it adds torque along body up. Magnitude is
  `yawCurve(abs(angle))*yaw[layout][difficulty]*steering`. Layout is selected
  from the *modified* effective drive share, difficulty is `0x89e7f4` (0..2).
  Coefficients are `0x7fc2d0 + layout*0x144`. Seven-knot curves are
  initialized at `0x77dfb0` (player/type 2) and `0x77e040` (other role),
  registered at `0x77e0d0/0x77e0f0`, and sampled by `0x40c840`.
  The loader checks each immediate store and destination; it executes no code.
* **Rear peak-grip assist:** `0x5ac3bd–0x5ac49c` blends absolute slide and
  steering with bank `+0xc`, samples `0x7fc910`, multiplies by bank `+0x10`,
  and writes both rear wheel `+0x188` fields. `0x59d673–0x59d6a6` reads
  that multiplier in the peak-grip channel. The port maps it to the existing
  `DrvWheelEnv.peak_scale`, separately from sliding grip and the lateral table.
* **Handbrake:** the shared per-wheel frame refresh remains in
  `0x5a4e90–0x5a4f0b`; the rear eta rule has no drift branch in that range.
  Drift still shapes/distributes the same handbrake input and brakes the rear
  wheels through the same wheel solver. It does not acquire a second brake
  torque or a substituted lateral table here.
* **ROAD_DRIFT, ID 3:** the source surface table is `0x800ee0`, 29 rows of
  `0x98` bytes. Its tyre/body channels at `+0x24/+0x28/+0x2c/+0x30` are
  separate from the mode profile. `0x5a84a7` indexes sliding surface grip
  by wheel surface ID, without a drift remap. `str.py 7a4b18` identifies the
  shared road skid group `XETT_ROAD_SK`; see [TYRE-SMOKE.md](TYRE-SMOKE.md).
  **Not found:** a race-mode writer globally forcing road contacts to ID 3.
  The port retains each collision polygon's ID, including an actual ID 3;
  it does not relabel terrain, kerbs, missing support or ordinary roads.
* **Body mode:** `0x5a49a0–0x5a4bfe` reads vehicle state and lifecycle
  independently of the drift globals; its curve/stabilize/gravity selectors
  continue to apply. The drift parameter variant 3 is **not** a body-state
  code. **Not found:** a drift-specific replacement of the vehicle state or
  inertia selector producer. The opt-in route uses the established local
  active/countdown lifecycle and dynamic body selection.

## Host scope, assumptions and verification

`--drift-drivetrain` enables the shared player adapter for every active
`N2_RACE_DRIFT`, independent of lap/downhill subtype, career and network.
`--no-drivetrain` wins if both options are given. Without the new option,
the drift exclusion, legacy model and all ordinary arithmetic remain unchanged.
No LAN, front-end, GUI or roadmap files are changed. Split-screen drift is
not newly enabled (the front end does not offer it).

Mode transitions save/restore the ordinary composed parameters. Reset keeps
the active variant; a car/tuning rebuild composes it once over new ordinary
data. Mode application and stepping allocate nothing. The only new IO and
allocation is the startup read of the user's `speed2.exe`. `OPENUG2_DRIFT_EXE`
may name another user-supplied executable for this read, independently of the
asset directory. An unreadable,
protected or incompatible layout fails the explicit option; no substitute
profile or assist curve is built in.

Host mappings remain assumptions rather than an execution comparison: the
existing `is_player` maps to the type-2 assist curve, existing race difficulty
maps to `0x89e7f4`, and `peak_scale` is the peak-grip assist boundary shared
with the current coupled wheel implementation. Complete alternate wheel
backend equivalence is not established by this trace. The AI-controller
pedal shaping at `0x41dddf–0x41de49` also reads the family predicate; its
full producer/role mapping was not established and is not substituted for
the local human pedal policy. No AI driving model is replaced here.

Scoring/chains, traffic collisions, and camera code still receive the final
`vel`, heading, speed and body lateral magnitude in their existing units.
Manual selection, engine audio, per-wheel tyre effects and exhaust events now
use the ordinary shared adapter in opted-in drift. No scoring thresholds,
chain rules, traffic counts or camera tuning are changed.

Tests keep ordinary fingerprints `0x88156f94` (Stage1) and `0x4a06bb44`
(Stage5). Invented half-grip fixture data verifies the mode can retain a
slide after ordinary grip sheds it; it is not a measured retail trajectory.
Tests also cover Manual reaching first/second, mode idempotence/restoration,
layout boundaries, upgrade interpolation, reset/reconfiguration, difficulty
and sign/contact gates, contact-cut exclusion, and synthetic PE parsing with
atomic rejection. The supplied readable PC 1.2 executable also passes the
resource parser; the configured asset directory's protected executable is
rejected, so that installation needs the explicit readable-file override.
No game execution, live network/career driving, controller
capture or numerical original-vs-port trajectory comparison was attempted.

Validation (2026-12-25): `drive-stage1-test`, `drive-stage4-test`,
`drive-stage5-test`, `ordinary-mode-test`, `contact-memory-test`,
`nitro-flame-drive-test` and `tyre-fx-test` pass, including installed car
records and tyre-effect assets. A separate loader check passes with the
explicit source-file override. `git diff --check` passes.

The whole `make tests` target is **not green**: without an asset root it
stops at `car-rating-test` (`crat_load failed`); with installed assets it
stops at the unchanged `tools/fe_shoproom_test.c:143` heap-growth assertion.
A standalone rerun reproduces that failure (1,053,504 bytes growth against
a 524,288-byte bound, with unchanged texture/buffer/program counts). That
test links the unchanged showroom/render sources, not the driving adapter.
No front-end files or test thresholds were altered to suppress it.

After the final driving/effects checks,
`. ../env.sh; ../re-tools/fastbuild.sh "$PWD"` returns **rc=0**, with three
format-truncation warnings on unchanged `main.c` diagnostic lines.
