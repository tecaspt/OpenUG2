# Career crib performance tuning / dyno — preliminary retail RE

## Remaining gaps

* Installed component reconstruction is not established for every recompute
  path (`0x59ae40–0x59b0ce`). Some scalar and gear descriptors still use a
  normalized fallback; physical baselines and x87 rounding are approximate
  (`0x5b2800–0x5b3060`, `0x5b3e40–0x5b4715`).
* Slider tab placement, scrolling animation, fill and text animation remain
  approximate (`0x5273a0–0x527404`, `0x530aa0–0x530cc8`,
  `0x5390e0–0x5392e2`).
* The chart reconstructs a car from saved bytes rather than running the live
  vehicle. The progress calculation is available for finite inputs, but the
  20-sample RPM window and finite-input controller transitions are implemented
  and host-tested, but the live RPM producer, controller commands and
  completion timing are not connected (`0x56d440–0x56d49f`, `0x56e722–0x56e7e6`,
  `0x576970–0x576a0b`). The capture-based timing fallback remains.
* Installed aero baselines, unique curve ordering and exceptional floating
  point behavior need further verification (`0x5ac5d7–0x5ac657`,
  `0x5997e0–0x599923`, `0x599d80–0x599e8b`, `0x5ad1aa–0x5ad1d3`).

The host controller now shares the finite-input progress calculation with the
standalone producer, including its extended-precision subtraction and divide
(`0x56d440–0x56d49e`). This does not connect it to the live vehicle.

## Current implementation blockers

* Availability: `0x5225c0–0x52269a` enables a category if any of its IDs
  passes `0x59b080`; `0x549870–0x54987e` omits unavailable rows. The latter
  calls `0x59ae40`, which tests byte `[installed + descriptor.part + 0x50]`
  (`0x59ae64–0x59ae84`), then excludes gears beyond the configured forward
  count (`0x59b0a4–0x59b0ce`). The port applies this gate to its owned
  component mask and actual gear count. The producer of installed
  bytes 56–58 and 65–67 was previously unestablished. The visual-part
  reconstruction below now feeds those descriptors for the ordinary saved-car
  rebuild; other recompute paths still need verification. Unavailable
  categories use the shared carousel fade and focused lock animation below.
* Editor: scalar sliders use the interval width
  multiplied by binary32 `0.03333333507180214` (`0x522579–0x5225a3`),
  then clamp to the editable endpoints (`0x4ff59e–0x4ff625`). **UNVERIFIED:**
  the host uses installed per-car intervals for suspension, steering, final
  drive, brake bias, tire grip and downforce when their conversions are known; it
  retains the normalized `0..200` fallback for other scalar controls. Both
  paths reload their rounded byte after each adjustment. The host repeats held left/right input on the
  slider page using the traced frontend thresholds below. Tab placement and row layout are approximations
  using package objects at chunk `0x4600`; the final retail tab position is
  unverified. Graph and NOS input routing and steps are traced below. The
  numbered scalar bindings and numeric conversion are traced below; complete
  captions, placement and reconstructed physical baselines remain approximate.
  The slider builders pass the English range label pairs Low/High for
  lowering, Soft/Hard for springs, shocks and sway, Less/More for steering,
  Top Speed/Acceleration for final drive, Weak/Strong for tire grip and
  downforce, and Rear/Front for brake bias (`0x549b40–0x549e41`, keys
  resolved against `LANGUAGES/English.bin`). The range-caption placement and
  unit labels still require binding.
  For IDs 0–9 and 18–22, `0x5b2800` uses the affine mapping at `0x401790`
  between the car and display ranges; gear IDs take a separate conversion.
  The host uses the one-thirtieth step with configured installed ranges only
  when the selected display bounds are default or explicitly ascending and
  the interval is inside the reconstructed car bounds. For the inspected
  default-display, rule-1 gear descriptors it instead steps in reciprocal
  speed space and propagates changes through neighboring physical ratios.
  The composed car
  baselines, binary32 rounding and resulting labels remain approximations.
  The bound calculation shares a maximum or minimum for paired front/rear
  parameters, but serialization uses each parameter's own captured baseline
  (`0x5b2980`, `0x5b3ee0`); the host preserves this distinction.
  The sliders FNG at bundle chunk `0x4600` has repeated name and value text
  objects, for example `0xb2980ba8` and `0x9b483b01`, tab image
  `0x7b2dd6db`, and background `0x654668ec`; their runtime assignments
  use the numbered lookup described below.
* Physics: `0x5b4780–0x5b4ba5` applies the stored record to the effective
  block; the setup retains pointers at `0x5b5e30–0x5b607f`. The host driving
  model applies several traced gear, nitrous, aero and curve paths. The chart
  reconstructs the edited car from its bytes, while retail retains live
  physical values; the run timing and full runtime integration remain approximate.

The category builder calls `0x522a70` for all seven entries; its constructor
stores the inverse availability in both entry bytes `+0x20` and `+0x22`
(`0x557680–0x557701`, `0x522aa5–0x522ac2`, `0x522a30–0x522a5e`). The
shared carousel fade uses `+0x20` for a 150 alpha before its edge factor
(`0x51fd84–0x51fdbf`), while `+0x22` controls the focused lock script.
The category list comes from the same zero-flag constructor `0x552330`
(`0x55aa59–0x55aa63`). The inspected `UI_PerformanceTuning_Master.fng`
has a `LOCK_MASTER` image with instantaneous SHOW and HIDE alpha 255 and 0.
The host sets the category fade and lock from availability; its carousel
positions and fade arithmetic are still approximations.

For slider rows the constructor `0x5527ee–0x55285c` installs prefixes
`OPTION_NAME_`, `OPTION_DATA_`, `SLIDER_BASE_`, `SLIDER_KNOB_` and related
names. `0x544550` and `0x5445a0` append the current row number before
looking up the object. The row number begins at 1 (`0x5527c3`, `0x5528cb`)
and increments only after an available row is built (`0x549870–0x549896`,
`0x549a70–0x549a77`). The host packs available rows in the same order.
In the inspected sliders package, the numbered name,
data, base and knob hashes for row 1 are `0xb2980ba8`, `0x9b483b01`,
`0x654668ec` and `0x7b2dd6db`. The value updater `0x53cd30` writes the
converted row value to the option-data text object, formatted to one decimal
place for forward gears and two for other scalar IDs (`0x53cdb1–0x53ce05`).
The host uses this numeric formatting for scalar rows when their display
mapping is configured. Its reconstructed physical baselines, unit captions
and complete widget layout can still differ.
The same updater gets each parameter title from `0x50fe90`, whose dispatch
table at `0x50ff40` covers IDs 0–24. The host resolves those language keys
for its editor labels, with its prior English text as fallback.
The row positioner `0x530aa0` uses the title and data masters for the name,
value, arrow and slider positions. With both endpoint captions, it moves the
arrow/slider line up six units and places the captions below the slider;
the slider starts nine units after the left arrow and ends nine units before
the right arrow (`0x530aef–0x530cc8`). Final drive supplies an additional
ten-unit vertical offset (`0x549d9e–0x549db3`). The updater binds the two
endpoint keys at `0x53ce10–0x53ce2d`; the category builders supply the pairs
listed above. The host uses these anchors and localized captions, while its
fill, tab rendering and text animation remain approximations.
For default display endpoints, `0x5b09a0` converts lowering IDs 3 and 7
by 100 in metric mode or approximately 39.37 otherwise; forward gear IDs
10–15 first use the reciprocal speed conversion and then multiply by 3.6
or approximately 2.237. Curve IDs 23–24 multiply by 1000 or approximately
737.562 (`0x5b09e4–0x5b0a94`, dispatch table `0x5b0b7c–0x5b0ba1`).
Other inspected IDs pass through that default conversion. Explicit display
endpoints replace the corresponding defaults. The host now retains both
endpoints and maps its reconstructed scalar values through them; unconfigured
rows retain the normalized-percentage fallback.
In the inspected descriptor table, spring, shock, sway, tire and downforce
entries use explicit `0..10` display endpoints, and brake bias uses `-1..1`;
the other entries use the default sentinel. This describes the inspected
table, not a guarantee about other data sets.
The row getter `0x5b3e40` reconstructs a value from the saved normalized
byte, the captured baseline and the selected interval, then requests display
conversion (`0x5b3e5b–0x5b3ebf`). In particular, gear text follows the
reloaded byte; it need not equal a value calculated directly from the live
physical ratio immediately after a coupled edit.
For supported default-display gear descriptors, the host now reconstructs
that ratio from the byte and current final-drive envelope and shows the
converted speed to one decimal place. Other gear descriptors keep the
normalized fallback.
`0x50ffb0` supplies the unit key used in the title format `%s (%s)`:
lowering IDs 3 and 7 use keys `0x5e1f61ee`/`0x6382ece0` for metric/imperial,
and gear ID 10 uses `0xcbbc8bf8`/`0x8569ab44`. In the inspected English
table these are cm/in and KM/H/MPH, respectively. IDs 11–15 do not get a
unit suffix from that dispatch table. The host supplies these labels on
configured lowering and first-gear rows.

For gear IDs 10–15, `0x5b2800` calls the reciprocal conversion at
`0x59b5c0` before applying the display mapping. The inspected descriptors are
all rule 1 with default display endpoints. The row builder steps by one
thirtieth of the converted interval (`0x522579–0x5225a3`); an edit calls
`0x5b2ed0` through `0x5b3060` and serializes each available gear at
`0x5b46d2–0x5b4715`. The row then reloads the encoded value, and changes to
final drive refresh the rows through `0x565246–0x56528c`. The host keeps
per-slot physical ratios apart from those displayed bytes, updates neighboring
ratios with the traced 0.05 spacing, and recomputes their envelope using the
live final-drive value. Other descriptor rules or display overrides use the
existing normalized fallback. Host binary32 calculations approximate the
executable's x87 arithmetic.

The retail slider builders order suspension IDs as `3,7,0,4,1,5,2,6,8`
(`0x549b40–0x549c0b`), drivetrain as `10–15,9`
(`0x549c20–0x549db3`), and tires/brakes as `19,20,18`
(`0x549e00–0x549e41`). The port now follows that ordering.

In the inspected GLOBALB descriptor table, the installed component indices
for grades 1/2/3 are: final drive `8/9/11`; forward gears `11` only;
nitrous `12/13/14`; turbo `26/27/28`; springs, shocks and lowering
`29/31/35`; sway bars `30/32/37`; steering `36/35` at grades 2/3;
brake bias `40/41/44`; ECU `48/46/51`; tires `53/54/55`;
front aero `56/57/58`; rear aero `65/66/67`. These are component
indices, not necessarily whole package levels; the table uses the highest
installed matching descriptor (`0x59ae64–0x59ae84`).

## Slider widget evidence

In `GLOBAL/InGamePerformanceTuning.bun`, `UI_PerformanceTuning_Sliders.fng`
at chunk `0x4600` contains nine repeated row objects. The first row includes
name text `0xb2980ba8`, value text `0x9b483b01`, background
`0x654668ec` (`U2_Dyno_sliderBG.tga`, 256 by 16), and tab `0x7b2dd6db`
(`U2_SliderBar_Tab.tga`, 16 by 16). The two endpoint text families start at
`0x8e435402` and `0x8e435843`. Subsequent row hashes increase by one.
These are authored placeholders; their authored coordinates are not by themselves
the runtime row positions.
The generic list constructor resolves `TITLE_MASTER` and `DATA_MASTER`, then
`0x51ff80` reads their top-left positions and dimensions into the screen's
layout fields (`0x55291a–0x552a69`, `0x51ff80–0x52000c`). In the inspected
slider package the masters are centered at `(-151,-46)` and `(131,-45)`,
with sizes approximately `251.41×42.05` and `258.79×41.58`. The title
master's height supplies the row step. The list layout `0x52fdb0` visits the
visible entries, passes successive positions through each row's vtable
`+0x34` (`0x52d990` for a tuning row), and hides the others
(`0x52fdf5–0x52fe46`). The slider-screen constructor sets its visible-row
limit to seven for category 1 and six for the other scalar categories
(`0x55acb3–0x55acc6`). These observations do not yet establish every
scroll transition or the row's final positions under animation.
On ordinary one-row navigation, `0x5390e0` advances the first visible entry
until a downward selection lies inside the window (`0x5391ab–0x53920a`),
and moves it backward until an upward selection is visible
(`0x539292–0x5392e2`). Each change calls `0x52fdb0` again. This establishes
the boundary behavior for those branches; it does not by itself establish
page-jump or animation timing. The host now uses these viewport sizes and
edge transitions, positioning row names from the authored title master.
Its remaining widget placement and animation are still approximate.

The embedded widget vtable at `0x79ae54` selects `0x4ff590` for input and
`0x5273a0` for presentation. Input event `0x9120409e` subtracts the float
step at widget offset `0x38`, clamping to offset `0x4c`; `0xb5971bf1` adds
it, clamping to offset `0x48` (`0x4ff590–0x4ff625`).
Only the endpoint in the direction of travel is checked: an initial value
outside the opposite endpoint can move toward the interval over several
inputs (`0x4ff59e–0x4ff5c0`, `0x4ff5dc–0x4ff5fe`). The host matches that
behavior for finite inputs.

The render routine uses
`(value - input_min) / (display_max - display_min)` and
`(input_max - value) / (display_max - display_min)` for its two fill
fractions (`0x5273a7–0x5273f1`), with an additional offset from the display
minimum (`0x5273f5–0x527404`). The displayed interval and editable limits
are therefore distinct. The tuning callback then passes the physical value to
`0x5b4670` and reloads the converted result (`0x564f39–0x564fc3`). The
host configures traced affine conversions from the installed per-car intervals.
The row reloads the encoded value after each edit, so the next step starts at
the rounded result. Graph input similarly reloads every displayed point via
`0x522e30` after `0x522f10`, while the propagated physical values retain their
precision. The NOS handler `0x523210` reloads its two labels but does not
replace the embedded slider value, which retains its fractional position.
For a scalar row, `0x530d90` supplies the full converted car bounds through
`0x5b0bd0/0x5b0c00` and the editable bounds through `0x5b2ba0/0x5b2bd0`.
Configured host scalar rows now use these separate intervals for the fill and
offset; rows without a reconstructed interval retain the `0..200` fallback.

## Held directional input

`0x504fa0` tracks each controller bit's duration, starting at zero on a new
press. The frontend update at `0x5662e9–0x5662ff` passes the frame interval
scaled by 1,200 to the input manager. At `0x54dc74–0x54dd60`, the first
press dispatches immediately; a held direction dispatches again at 320 timer
units and subsequent repeats use 120. `0x558cf0–0x558d7c` subtracts the
threshold from the accumulated duration, preserves the remainder and copies
the repeat flags for the next update. Release clears the flag. The main clock
quantizes its frame interval to 1/1,800 second at `0x57ec10–0x57ec9a`.
Thus the nominal delays are about 267 ms and 100 ms, subject to frame
quantization and scheduling.

The host applies these thresholds to keyboard and controller left/right holds
on the dyno editor pages, including release and focus-loss handling. It retains
the existing normalized slider fallback; this does not establish physical
interval or value parity. Other frontend screens do not yet use this repeat
producer.

## Graph and nitrous input

The graph object constructor `0x53cfc0` installs vtable `0x79beb8`.
Its left/right slot `+0x1c` is `0x522eb0`: it moves the selected graph
point and wraps at the list sentinel. Its up/down slot `+0x20` is `0x522f10`:
it adjusts the selected physical point and calls `0x522500`. The screen
handler `0x5654d0` supplies left/right as −1/+1 and up/down as +1/−1.
The graph builder sets a point step to one tenth of the supplied range
(`0x549f7c`–`0x549f8d`); those per-point limits are obtained through
`0x5b2ba0` and `0x5b2bd0` (`0x5506a0`–`0x55071a`).

The setter `0x5b2c00` visits the other graph points in alternating order
around the selected point. Its table at `0x7fc674` begins with two `+0.25`
weights followed by six `-0.25` weights. The ninth word is the subnormal
float `0x00000003`; it advances the visit order even if the product rounds to
zero. Further passes apply the remaining error. Each visited value is clamped through its own `0x5b2980` limits, and
`0x5b4754–0x5b4777` serializes all nine points after the edit. The host now
uses this distribution with per-point ranges and saved curves for installed
descriptors with default display conversion. Other descriptors retain the
byte-step fallback. The host's car composition, range reconstruction and
binary32 arithmetic remain approximations.

The nitrous object's vtable `0x79b7f4` instead routes left/right to
`0x523210`, which updates ID 16 (depletion) and reloads IDs 16 and 17;
its up/down slot `0x403170` returns without changing anything. The host now
uses these navigation directions and wraparound. The nitrous builder uses a
step of one tenth of the physical range (`0x54a190`); `0x5b3100` applies the
opposite normalized offset to the paired value, with its own bounds and base.
The inspected ID-16 and ID-17 descriptors use rule 4 and default display
conversion, so the host applies this coupling for matching installed parts.
Other conversions retain the byte-step fallback. The host captures the
nitrous baseline before unique-part additions; its car composition and float
rounding remain approximations.

The NOS presentation is a two-axis graphic, not two independent slider
rows. Its constructor installs vtable `0x79b7f4` and zeroes the graphic
fields (`0x523050–0x523113`); slot `+0x0c` is `0x5312c0`. The builder
`0x550840` obtains the display maxima for the selected ID and ID 16 into
`+0x78` and `+0x84`, the editable minima into `+0x80` and `+0x8c`, and
the editable maxima into `+0x7c` and `+0x88` (`0x5508c1–0x550a93`).
It resolves four image objects by hashes `0x11495cd6`, `0x9c90d375`,
`0x01183698` and `0xd35a7923` into `+0x90..+0x9c`
(`0x550ac4–0x550bf4`). The update reads the serialized display values into
`+0x70` and `+0x74` (`0x523150–0x5231ac`, `0x523285–0x5232d4`). The
presentation routine uses these values, the two maxima, and the graphic
origin and dimensions to position and scale the resolved objects
(`0x5312c0–0x5314e3`). Axis ticks are built separately by `0x54a260`.
That builder binds the duration caption using key `0x035c9376`
(`0x54a26c–0x54a27a`). The caller formats the torque caption from key
`0x38d548d2` and unit key `0x5b81d613` or `0xacb8dff3`
(`0x550d32–0x550dae`); the inspected English strings are Duration (s),
Torque ( %s ), Nm and ft-lbs. The host binds these localized captions.
For the NOS screen, the construction call supplies zero offsets and selects
ID 17 (`0x5578dd–0x557916`); the constructor dimensions are 315 by 198
and the builder adds origin `(-148, 122)` (`0x523107–0x523110`,
`0x550a93–0x550ab7`, constants at `0x79939c–0x7993a8`). The current-value
crosshair position is `(-148 + 315 * ID16 / max16, 122 - 198 * ID17 / max17)`
(`0x5313ca–0x5313f4`). In the inspected NOS package, the four objects are
three `U2_Menu_Box_White.tga` images and a `U2_mini_icon.tga` image; their
stored positions are placeholders before this runtime update. The two
unresolved label and slider details remain separate from this calculation.
For supported default-display rule-4 descriptors, the host now shows the
authored grid and available fixed controls with a reconstructed range line, crosshair,
ticks and slider. It derives the two display maxima from the car ranges and
the marker from the reloaded bytes. Tick text, fill geometry, scaling and
physical baselines remain approximate. Missing rail or tab textures use a
simple line; missing descriptors or required grid resources retain the
two-row fallback.

## Editor host fallback

Configured scalar rows now show the converted value described above; other
rows retain the normalized-percentage fallback. This does not reconstruct the
retail widgets: layout, captions and the host's physical baselines remain
approximate. The NOS graph uses the coupled values for the traced descriptor
case (`0x5b3100–0x5b31d7`) and otherwise retains the two-row fallback. The driving model applies several
traced gear, nitrous, downforce and curve paths, with the limitations described
in `TUNING-PHYSICS.md`.

Status: **phase 1 in progress**. Addresses below are virtual addresses in
`speed2.nocd12.exe`, with file offset = VA − 0x400000. No decompiled code is included.

## Crib entry

The crib builder assigns label key `0x8513f2c0`, icon `0x7a9b397a`, and
entry vtable `0x790d6c` at `0x4af97b–0x4af994`. Its event slot points to
`0x4af780` (table `0x790d70`). On event `0x0c407210`, that handler calls
`0x55dda0` and `0x558790`, passing the dialog package string at `0x790d74`
and several hashes (`0x4af780–0x4af7c4`). The response and session startup are traced below.

## Registered packages

The retail registration entries below identify package name pointers and
factory pointers, not the event handlers or proof of a crib transition. The
packages are in `GLOBAL/InGamePerformanceTuning.bun` (the package layout dump
identifies the bundle). The registration entries are in the executable.

| Package suffix | Registration VA | Factory VA |
|---|---:|---:|
| `PerformanceDyno_MAIN` | `0x7f8810` | `0x55d7f0` |
| `PerformanceTuning_Master` | `0x7f882c` | `0x55d8b0` |
| `PerformanceTuning_Graph` | `0x7f8848` | `0x55db70` |
| `PerformanceTuning_NOS` | `0x7f8864` | `0x55db70` |
| `PerformanceTuning_Sliders` | `0x7f8880` | `0x55db10` |
| `PerformanceTuning_Drivetrain` | `0x7f889c` | `0x55db10` |
| `PerformanceTuning_Setting` | `0x7f88b8` | `0x55d850` |
| `PerformanceDyno_Chart` | `0x7f88d4` | `0x55af20` |
| `PerformanceDyno_Results` | `0x7f88f0` | `0x55af80` |

Each suffix denotes `UI_<suffix>.fng`. At `0x4a7f24–0x4a7f42`, a
conditional path selects `UI_PerformanceDyno_MAIN.fng` (name `0x7906f0`)
and calls `0x537980`; its relation to the crib dialog remains unproven.
`0x52d1d6–0x52d1e9` checks whether `UI_PerformanceTuning_Master.fng`
(name `0x799bb4`) is present. The slider package dump at bundle chunk
`0x4600` contains repeated option-name and option-data placeholders; it
cannot establish parameter names, limits, increments, or units.

## Remaining evidence needed

Complete the screen transitions and back paths, quantify the per-part and
per-car physical limits, and trace the configured parameters to their downstream
physics consumers. Phase 2 must wait for that evidence.

## Further static trace

The constructors install these vtables; the event callbacks are the third
pointer in each table (factory and constructor are separate functions):

| Package(s) | Constructor | Vtable | Event callback |
|---|---:|---:|---:|
| Dyno MAIN | `0x55a460` | `0x79d30c` | `0x5647e0` |
| Tuning Setting | `0x55a620` | `0x79d328` | `0x55a740` |
| Tuning Master | `0x55aa40` | `0x79d344` | `0x55d910` |
| Tuning Sliders, Drivetrain | `0x55ac10` | `0x79d360` | `0x5650c0` |
| Tuning Graph, NOS | `0x55ad70` | `0x79d374` | `0x5654d0` |
| Dyno Chart | `0x557a10` | `0x79ac60` | `0x54a800` |
| Dyno Results | `0x557bd0` | `0x79cdf4` | `0x53d510` |

Master dispatches a selected category to Sliders, Drivetrain, Graph, or NOS
at `0x55ab80–0x55abef`, with a test before choosing Drivetrain. Slider
construction dispatches four category builders at `0x557780–0x5577b6`;
those builders enumerate IDs `0–8`, `9–15`, `21–22`, and `18–20` at
`0x549b40–0x549e47`. Back events in the slider and graph handlers notify the
Master package at `0x5652cd–0x56533f` and `0x5654fe–0x56554e`. Chart
transitions to Results at `0x54a8a0–0x54a8c6`; Results can return to Chart or
MAIN (`0x53d59d–0x53d628`). The Setting callback's event `0x30ed2368`
selects the crib package when `0x83a640` is zero (`0x55a7a3–0x55a7d4`).

The tuning manager at `0x839c40` maintains five 41-byte slots starting at
manager offset `0x904`; `0x50fc20` copies a current record into the selected
slot and `0x50fc60` copies a slot back. `0x50fae0–0x50fc1a` copies those five
records to the associated object's offsets `0x360`, `0x389`, `0x3b2`,
`0x3db`, and `0x404`, replacing the active slot with the current record.
The current record is at `[manager + 0x900] + 0x14` (`0x50fc20`); the enclosing car serialization is traced below.

`0x59aee0` reads a byte by parameter ID and optional index, converting it with
constants at `0x784258` and `0x78425c` and clamping; `0x59af80` performs the
inverse and clamps stored bytes to `0..200`. The record uses single values for
IDs below 23 and nine-byte arrays for IDs 23 and 24 (`0x59aeea–0x59af2a`,
`0x59afac–0x59afd3`). Default initialization fills the record with decimal 100
(`0x59afe0–0x59affb`). Exact parameter semantics and physical endpoints
remain to be established.

## Parameter IDs and range source

The label lookup switch at `0x50fe90`, jump table `0x50ff40`, maps IDs to
language hashes. Resolving those hashes gives the following identifiers:

| IDs | Parameters |
|---|---|
| 0–3 | Front springs, shocks, sway bar, lowering |
| 4–7 | Rear springs, shocks, sway bar, lowering |
| 8–9 | Steering ratio, final drive ratio |
| 10–15 | First through sixth gear ratio |
| 16–18 | Nitrous depletion rate, nitrous torque, brake bias |
| 19–22 | Front/rear tire grip, front/rear downforce |
| 23–24 | ECU torque curve, turbo torque curve (nine points each) |

The raw slider representation is `(byte - 100) / 100`, clamped to `[-1, 1]`;
byte 100 is neutral, and the setter clamps to `0..200` (`0x59aee0–0x59af71`,
`0x59af80–0x59afd3`; constants `0x784258`, `0x78425c`, `0x7842a0`,
`0x784250`). This is a normalized adjustment, not a universal physical range.
The physical limits depend on installed parts and the baseline car values:
`0x59ae40` selects the highest applicable tuning descriptor; `0x59b160`
applies its type and endpoints to the car-dependent limits, while `0x5b2980`
combines those limits with the baseline. The descriptor table is loaded from
chunk `0x34a1a` by `0x512d54–0x512d60`; in the inspected GLOBALB.BUN the
chunk starts at file offset `0x76114c` and holds 62 records of 24 bytes.
This prevents claiming one absolute range for each named parameter.

The application path `0x5b4780–0x5b4bb0` obtains the baseline for each
available ID, decodes the record and uses the selected limits, then calls
`0x5b4670` for scalar parameters and `0x5b2c00` for curve points. The setter
`0x5b4670–0x5b46bb` calls `0x5b3ee0` to update the byte record and
`0x5b3fa0` to update the underlying parameter object. Gear changes cause
other gear values to be refreshed (`0x5b46d2–0x5b4715`); nitrous values
likewise refresh one another (`0x5b4718–0x5b4751`). The physical parameter
address selection switch is at `0x59b200`, used by `0x5a7da0` and
`0x5b3fa0`. See `TUNING-PHYSICS.md` for the downstream consumers and the
host driving-model integration.

The dialog response `0x34dc1bec` is handled by the crib callback at
`0x4af49f–0x4af4a5` and `0x4af521–0x4af52d`; it calls `0x495af0`, which
calls `0x5309e0` with the value at `0x863480` (`0x495af0–0x495b0e`). The subsequent loading route is traced below.

## Dialog continuation, save and vehicle rebuild

The accepted response `0x34dc1bec` calls `0x495af0`, which passes player 0,
the selected car key at `0x863480`, and source 0 into `0x5309e0`. That
function resolves the key against the profile's car tables (`0x503640`,
`0x503510`, `0x5035c0`), initializes manager `0x839c40` (`0x50f800`), and
calls `0x526970` with 1 (`0x530a1d–0x530a95`). The latter calls `0x4ff160`
(`0x5269cf–0x526a09`), which sets event/track ID `0x1262` (4706) and mode 8
(`0x4ff19d–0x4ff1b3`), then starts the configured event via `0x601600`
(`0x526b4c–0x526b61`). Thus the crib enters the dyno session rather than
opening the tuning master directly. The transition at `0x4a7f24–0x4a7f42`
selects Dyno MAIN when the dyno flag `0x89e7e6` is set, as it is at
`0x5269a0`. The callback conditions and the exact screen sequencing around
loading should still be independently checked.

The manager takes its car pointer from the profile lookup (`0x530a44–0x530a8a`)
and copies its five tune records into working slots on entry
(`0x50f833–0x50f93f`). The 20 saved-car objects have runtime stride `0x434`,
and the five owned garage objects stride `0x7f8` (`0x5035c0–0x50362f`).
The profile deserializer at `0x5344d0–0x5344ff` calls `0x516850`; that copies
`0x418` bytes of each saved-car and garage object's body into runtime offset
`+0x18` (`0x5168f6–0x51691b`, `0x516963–0x5169b5`). This includes all five
records at object offsets `0x360 + slot * 0x29`. In the serialized car record
these begin at `+0x35c + slot * 0x29`, because the runtime vtable occupies
four bytes omitted from the serialized record [inferred from copy loop].
The reverse writer copies the same `0x418`-byte bodies from saved cars at `0x516770–0x516795` and from owned cars at `0x516620–0x516641` (called at `0x516797–0x5167b5`).

During vehicle configuration `0x5b4dc0–0x5b4e1f` builds the parameter object,
tests the tuning descriptor count, and invokes `0x5b4780` to apply the
record. `0x59b200` addresses physical-parameter fields: IDs 0/2/4/6 map to
`+0x174/+0x180/+0x194/+0x1a0`, ID 8 to `+0x270`, ID 9 to `+0x1b8`, IDs
10–15 to indexed gear fields, IDs 16/17 to `+0x2a0/+0x2ac`, ID 18 to
`+0x27c`, IDs 21/22 to `+0x264/+0x268`, and IDs 23/24 to nine floats at
`+0x200/+0x224` respectively. IDs 1/5 select indexed shock fields and IDs
3/7 indexed lowering fields; IDs 19/20 select paired fields at `+0xdc/+0xe0`
and `+0xfc/+0x100`. Field offsets are relative to the object passed to
`0x59b200`; these are retail fields and are not OpenUG2 physics offsets.
`0x5b3fa0` has special paths for paired values, gear ratios and curve points,
so applying every normalized byte as the same multiplier would be incorrect.

## Category routing and descriptor representation

The Master builder supplies seven language-keyed categories at
`0x557680–0x557701`; its dispatch table at `0x55abf4` routes them as follows:

| Category | ID | Editor |
|---|---:|---|
| Suspension | 0 | Sliders (IDs 0–8) |
| Drivetrain | 1 | Drivetrain when ID 10 is available; otherwise Sliders (IDs 9–15) |
| Aerodynamics | 2 | Sliders (IDs 21–22) |
| Tires & Brakes | 3 | Sliders (IDs 18–20) |
| ECU | 4 | Graph (ID 23) |
| Turbo | 5 | Graph (ID 24) |
| Nitrous | 6 | NOS (ID 17 initially; ID 16 coupled [inferred]) |

Editor IDs for the first four categories are established by the builder jump
table `0x5578a4` and builders `0x549b40`, `0x549c20`, `0x549dc0`, and
`0x549e00`. Graph/NOS handlers share `0x5654d0` and dispatch operations
through the object at screen `+0x50` (`0x565509–0x5655b9`).

Each descriptor is 24 bytes; `0x59ae40` matches the signed parameter ID at
`+5`, checks availability using the installed-part reference at `+0`, and
chooses the greatest signed grade byte at `+4`. Descriptor `+6` selects the
range rule; `+8` and `+0xc` are binary32 bounds or adjustments. Rule 1 adds
these to the current baseline and clips against available bounds
(`0x5b2af0–0x5b2b27`). Rule 4 takes them as absolute bounds
(`0x5b2b29–0x5b2b35`). Rules 0, 2 and 3 use the available baseline interval
and additional sign-dependent clipping (`0x5b29eb–0x5b2aee`); treating the
stored pair as absolute units for those rules is incorrect. Availability is
also checked when each slider is created (`0x549870–0x54987e`); forward
gears additionally depend on the transmission's gear count
(`0x59b0a4–0x59b0ce`). Thus a precise physical interval requires both the
part descriptor and the current car's effective configuration, not just its
slider position or parameter ID.

The shared graph/NOS initializer selects ID 23 for ECU, 24 for turbo, and
17 for nitrous at `0x5578c7–0x55794b`. The paired nitrous update at
`0x5b4718–0x5b4751` refreshes the other nitrous ID. The MAIN exit path
`0x53cc70–0x53cd24` selects the crib as the return package when source is 0,
clears tuning globals and requests state 6. The crib entry passes source 0 at
`0x495af0–0x495b06`; the manager applies any changed slot before this path
when the relevant confirmation response arrives (`0x564886–0x5648a2`).

For example, the descriptor table supplies the following absolute endpoints
for type 4, before car-dependent display conversion: ID 16 has grade 1/2/3
bounds `1..3`, `1..7`, `1..11`; ID 17 has `0.4..0.6`, `0.25..0.75`,
`0.1..0.9`; ID 18 has `0.4..0.6`, `0.325..0.675`, `0.25..0.75`.
These are the descriptor records at `GLOBALB.BUN:0x76122c–0x7612bb`
and `0x761574–0x7615bb` (24 bytes per record); descriptor selection and
type-4 behavior are `0x59ae40` and `0x5b2b29–0x5b2b35`. They are
parameter-space endpoints; units and downstream conversion must be verified.

## OpenUG2 implementation notes

The frontend loads the tuning bundle on demand and displays the MAIN,
Setting, Master, Sliders, Drivetrain, Graph, NOS and Chart packages. The
editor uses the retail byte range `0..200`; configured scalar rows use the
display conversion above, and other rows show a normalized percentage.
Part-dependent availability uses
the reconstructed installed mask described below.
Scalar Left/Right input uses the floating slider step and reloads the rounded
value; controls without a traced conversion use an approximate normalized interval.
The Drivetrain editor is selected when the forward-gear availability bit is set. The
Chart page uses the available host driving model to calculate a curve; the run
timing remains approximate. [inferred] Back from MAIN saves the five records
and returns to the crib without the retail save dialog. The career save uses a schema 11 TLV, migrates older
saves to byte 100. Physics integration is partial, as described below.

## Carousel presentation follow-up

The retail builders supply both texture and language hashes: the setting builder
at `0x557410–0x55760b` names the five slots Circuit, Drag, Drift, Street X and
URL Race, rather than numbered settings. The category builder at
`0x557680–0x557701` supplies seven icon/label pairs. The dyno main builder at
`0x53c9e0–0x53cc0a` contains six entries; the current abbreviated flow uses
its Tune Settings and Return to Dyno pairs. The application binds these to the
carousel objects in each package. The editor uses a normalized text overlay and slider package textures with
approximate row and tab placement. Physical conversions and exact widget binding
remain unverified.

## Brake bias application

The scalar setter first calls `0x5b3ee0`, which obtains the applicable interval
from `0x5b2980`, clamps the requested value to that interval, updates the
record and returns the clamped value (`0x5b3f1c–0x5b3f8e`). The caller passes
that result to `0x5b3fa0` (`0x5b46a0–0x5b46bb`), whose scalar path writes ID
18 to effective offset `+0x27c` (`0x59b2dc`, `0x5b4127–0x5b413c`). The
requested value starts at the configured baseline plus the normalized byte
times the interval width (`0x5b48f5–0x5b4927`). ID 18 descriptors in the
inspected data use rule 4, with bounds listed above. The clamp also applies
at neutral if the configured baseline lies outside those bounds.

OpenUG2 now applies the highest installed ID 18 descriptor to its upgraded
brake rear share before brake distribution. The current host selects Circuit
slot 0 for driving [inferred]; race-mode slot selection remains untraced.
Spring and sway tuning are also consumed by the contact reader. See
`TUNING-PHYSICS.md` for the wider driving integration. The dyno chart uses the
host model and retains approximate run timing.

## Further driving integration and chart trace

IDs 8 and 9 are scalar writes to `E+0x270` and both `E+0x1b8/0x1bc`
respectively (`0x59b294`, `0x59b300`, `0x5b40ac–0x5b40c2`). IDs 1/5
and 19/20 first obtain the two-element mean (`0x5a7e05–0x5a7e34`), then
the paired setter maps a clamped position in the mean envelope onto each
individual envelope (`0x5b3ffe–0x5b408c`). IDs 3/7 write the original
wheel-mount values minus the requested lowering (`0x5b40d3–0x5b4113`).
OpenUG2 now connects those settings to steering, final drive, shock damping,
tire grip and the contact and lateral wheel mounts. Spring and sway scalar
application now uses each axle's own captured value and the setter clamp;
the common maximum remains the range helper's reference.

MAIN event `0x526adefc` resets manager state, sets globals `0x83a655` to 0
and `0x83a644` to 1, and invokes `0x5f4240` with 10 (`0x564a26–0x564a73`).
The relationship of that event and argument to starting the measured run is
not yet established. The chart completion path calls `0x523330` after the active run condition
finishes (`0x54a82f–0x54a87b`). That routine obtains peak values through
`0x5b56e0` and `0x5b5810` and copies nine effective primary-curve samples
from `E+0x200..0x220` into a result record (`0x52339d–0x523457`). The
chart's `MAX_TORQUE_DATA` and `MAX_HP_DATA` widgets are populated from that
record at `0x54a629–0x54a7cb`. Torque is scaled by 1000 and optionally by
`0.73756212`; power is optionally multiplied by `1.34102209`
(`0x54a65e–0x54a674`, `0x54a735–0x54a745`; constants `0x79befc`,
`0x79bef0`). Their associated peak positions are rounded for display
(`0x54a6c1–0x54a6d2`, `0x54a792–0x54a7a3`). The power peak routine scans
the engine range and calculates power from interpolated torque and engine
speed (`0x5b56e0–0x5b5797`). The full graph rendering, run initiation and
exact sampling rules remain unverified; these facts alone do not establish
an end-to-end dyno run or justify fabricated chart values.

Later follow-ups trace the transmission-dependent gear interval, nitrous
consumption, curve point cap and correction, and connect corresponding paths
in the host. Downforce composition and runtime behavior retain the limits
described below and in `TUNING-PHYSICS.md`.

## Chart construction and capture follow-up

The chart constructor calls `0x53d0a0` at `0x557aba–0x557acf`. That routine
builds its curve data during construction; this is a curve-space schedule, not
a proven time schedule for the run. At `0x53d317–0x53d375` it constructs an
interpolator from nine stored curve values, with position scaled by
`8/(maximum − minimum)`; interpolation is at `0x5764d0–0x576557`. Its chart
sample step is `(maximum − minimum) * 0.032258063554763794` (binary32
constant at `0x7880bc`, approximately 1/31), repeatedly added to a binary32
RPM value (`0x53d378–0x53d426`, `0x53d460–0x53d4d2`). The series storage is
allocated for 32 points (`0x53d115–0x53d129`, `0x52037c–0x52038e`).
The inclusive comparison and binary32 accumulation can yield 31 or 32 points;
no frame-by-frame growth has been established.
The host retains extended intermediates until the scale, step and interpolator
position are stored, and until metric torque and power are stored
(`0x53d31c–0x53d33b`, `0x5764d8–0x57654b`, `0x53d3d9–0x53d3e7`,
`0x53d477–0x53d48e`). Host `long double` precision is platform-dependent.

The first series multiplies interpolated curve torque by 1000 and optionally
by 0.7375621199607849 (`0x53d3d2–0x53d402`, constants `0x784550`,
`0x79befc`). The second multiplies the same curve torque by 1000, RPM and
0.00010471203859196976, then optionally by 1.34102209
(`0x53d470–0x53d4ae`, constants `0x79bef8`, `0x79bef0`). Their stored base
ARGB words are `0xffaa8000` and `0xff1a95af`; a second record uses a
reduced alpha (`0x53d395–0x53d3c0`, `0x53d43a–0x53d45d`). The
per-series bounds fields receive zero, 10000 and unit-dependent values
600, 813.49077 or 447.4199232 (`0x53d0c7–0x53d0fc`, `0x53d39b–0x53d3c0`,
`0x53d448–0x53d45d`); the later DY6 section traces the renderer mapping.
The peak routines instead scan the interpolated curve at 50 RPM increments
(`0x5b572e–0x5b5797`, `0x5b585e–0x5b58b7`, constant `0x785b80`).

Chart construction with its input flag clear marks the chart active and calls
`0x56d340` (`0x557ad4–0x557b37`); that routine initializes fields `+4 = 1`
and `+8 = 2` (`0x56d340–0x56d439`). The chart callback queries `0x56d440`
and, when its comparison takes the completion path, clears its active byte,
invokes the result builder and updates text (`0x54a82f–0x54a87b`). The
conditions for entering that constructor from MAIN and the complete driving
state transitions are not yet established. These facts do not prove that the
captured frames contain a run or graph.

In the current `SPEED2.trace` index, frame 1640 binds
`PERFORMANCE_DYNO_RUN` to back-buffer call 13706377, and the roller texture
`ARC_METALROLLER_VC` to indexed world draws including call 13694649. Frame
2100 binds `DYNO_STATS_BACKING` to back-buffer calls 37242259 and 37242281
and the roller texture to calls 37203788 and 37203815. The texture and draw
bindings do not prove that a run, roller motion, or the graph is visible. At
frame 2100, the three 34-primitive UP calls 37236959/37236984/37237009 bind
`SHADOWRAMP` and use world-projection constants; their counts must not be
interpreted as chart vertices. The index omits UP vertex payloads and primitive
topology, so graph colours, geometry and sample reveal cannot be independently
confirmed from those calls.

`fe_dyno_chart_points` implements only the independently established curve
math and base colours for a supplied nine-point curve. The host now draws a
chart from its configured car curve and selected unsaved tuning record, using
the host driving model and a capture-derived reveal timer. Camera, roller motion and complete run
behavior remain unverified.

The chart graph object's draw slot is `0x50de90` (vtable `0x79b4f8`). It
maps each adjacent pair of points through `0x4fe050`, then sends line
segments and their series color to `0x50dcd0` (`0x50dfa3–0x50e0ed`).
The value at graph `+0x34` advances a horizontal cutoff between the first
and last data positions, clamps that position to the series bounds, and
interpolates a partially revealed segment at the cutoff
(`0x50df42–0x50df95`, `0x50e04c–0x50e0ed`). If progress is below one,
it also sends a `0xffffff00` marker to the line routine
(`0x50e113–0x50e157`). `0x54a880–0x54a888` copies the value returned by
`0x56d440` to graph `+0x34`; the timing and per-frame values for this capture
remain unproven.

## DY3 capture inventory (zero-based frames)

These are stage-0 texture-binding intervals, not complete screen boundaries;
the index alone does not establish visibility or menu text. Texture matches
are byte-hash matches and may have aliases. The retail packages and event
addresses above identify the corresponding code, but a draw call number is
not an executable address.

| Capture | Observed bindings |
|---|---|
| `SPEED2.trace` / `idx3_0` | `PERFORMANCE_ICON_TUNE_S` and `PERFORMANCE_ICON_TEST_R` 1626–1648; `PERFORMANCE_DYNO_RUN` 1639–1647, 1742–1749, 1762–1780, 2466–2478. Category art includes `PERFORMANCE_SUSPENSION` 1651–1689, `PERFORMANCE_NITROUS` 1702–1729. `U2_DYNO_SLIDERBG` 1669–1683 and 1715–1724; `DYNO_STATS_BACKING` 1888–2271 and 2443–2450. |
| `SPEED2.1.trace` / `idx3_1` | Generic slider tabs 1453–1474; no indexed binding of the selected dyno-specific names. |
| `SPEED2.2.trace` / `idx3_2` | `PERFORMANCE_ICON_TEST_R` 1928–1977, `PERFORMANCE_ICON_TUNE_S` 1928–1974, `PERFORMANCE_DYNO_RUN` 1971–1980; generic slider art 1250–1277 and 1906–1923. No indexed `DYNO_STATS_BACKING`. |
| `SPEED2.3.trace` / `idx3_3` | Generic slider tabs 1741–1769; no indexed binding of the selected dyno-specific names. |
| `SPEED2.4.trace` / `idx3_4` | Generic slider art 3283–3298, 3316–3317 and 3360; `U2_DYNO_SLIDERBG` handle bound 2329–2334 after upload at frame 1177. Earlier occurrences of that handle predate its upload and cannot be assigned this name. No indexed `DYNO_STATS_BACKING`. |

In frame 1675, `U2_DYNO_SLIDERBG` call 15090634 has raw position
rectangle `(0.0894, 0.1908)–(0.7294, 0.2575)`; eight additional
background quads occupy x `0.5969–1.3969`, with y intervals stepping by
approximately 0.1667 from `-1.8167..-1.75` to `-2.9833..-2.9167`.
The vertex shader is `6f08f45c` and its constants 0–3 are identity at
these draws. These are submitted vertex coordinates, not established pixel
coordinates. The same frame has fill-texture quads with coordinates outside
`[-1,1]`; their binding does not prove that the offscreen rows or their
values are visible. See `TUNING-PHYSICS.md` for the frame-by-frame geometry
comparison. The scratch extraction notes previously referenced here are no
longer present.

At frame 1900, two `DYNO_STATS_BACKING` quads (calls 21189584 and
21189606) each submit rectangle `(0.434, 0.7528)–(1.234, 0.8861)`.
The unidentified 256×128 DXT3 atlas handle 63927552 supplies the following
candidate numeric sprite sequences in the same frame, ordered left to right:
rows at y `0.315..0.360` and `0.4733..0.5183` have UV-origin sequence
`(0.7715,0.2852) (0.2402,0.0039) (0.7715,0.2852) (0.7715,0.2852)`;
the row at y `0.6317..0.6767` has the first three of those origins
(calls 21191718–21191938). The middle sprite is a smaller quad. This
records sprite identity and placement, not decoded digits or proof that these
are run results. The same submitted sequences are present from 1888 through
1978. Retail chart text population is
at `0x54a629–0x54a7cb`.

In the same atlas and coordinate bands, the lower row changes at frame 1979
to UV origins `(0.3730,0.2852) (0.7480,0.2852) (0.2402,0.0039)
(0.3730,0.2852)` and retains that sequence through 2134. The middle row
changes at frame 2009 to `(0.0723,0.0039) (0.4121,0.2852)
(0.2402,0.0039) (0.4121,0.2852) (0.7715,0.2852)` and retains it through
2134; the first of these is a zero-height quad. The upper row remains
unchanged through 2134. These are submitted glyph sequences, not decoded
numbers; alpha, occlusion and final pixel visibility have not been established.

The `vtx.py` UP extraction for 1888–2134 contains triangle fans and triangle
strips. No captured vertex in that interval has RGB `aa8000`, `1a95af`, or
`ffff00`, the documented base series and marker colors from `0x53d395–0x53d45d`
and `0x50e113–0x50e157`. This search does not exclude transformed colors,
other primitives or an unexamined interval in that capture. The chart in
`SPEED2.2.trace` was subsequently identified below. Raw extraction and the position/UV comparison scripts are under
`build/scratch/dy3`.

## DY4 full-stream chart identification

`SPEED2.2.trace` frames 1618–1905 contain the chart's two series colors
`0xaa8000` and `0x1a95af`; frames 1618–1856 also contain the yellow
`0xffff00` marker. The UP draws are two-vertex `D3DPT_LINESTRIP`s, one
per segment, not a single growing strip. This matches the series colors
set at `0x53d395–0x53d3c0` and `0x53d43a–0x53d45d` and the segment and
marker submission at `0x50dfa3–0x50e157`. It identifies the graph more
strongly than a texture binding alone. Submitted positions are raw vertex
coordinates; their final placement still depends on render state/transforms.

| Frame | Segments per series | Yellow marker x | Example call |
|---:|---:|---:|---:|
| 1618 | 1 (zero length) | -0.6316 | 10742280 |
| 1700 | 1 (zero length) | -0.6316 | 13994867 |
| 1750 | 14 | -0.2068 | 15946678 |
| 1800 | 23 | 0.0567 | 17922631 |
| 1850 | 31 | 0.2888 | 19914801 |
| 1856 | 31 | 0.3098 | 20155041 |
| 1860 | 31 | absent | 20320684 |
| 1905 | 31 | absent | 22227961 |

At frame 1750 the first orange segment runs `(-0.6316,-0.4444)` to
`(-0.6012,-0.4320)` (call 15946062); the marker spans y `-0.6042` to
`0.6958`. These coordinates and frame numbers are capture observations,
not executable addresses or a calibrated timing model. The number sprites
and their numerical values have not yet been identified in this capture.

A second occurrence is present in `SPEED2.trace` frames 1600–1615:
each frame submits one two-vertex line per series and one yellow line,
with the yellow line's first x coordinate fixed at `-0.6316`. At frame
1600 the corresponding calls are 12155751, 12155773 and 12155795.
This short interval does not establish a completed run or its result.
Across the five full UP streams, the three exact RGB colors occurred only
in these two captures; this is a color search, not an exclusion of other
render paths or transformed colors.

## DY5 chart construction and mapping

The constructor's current series reads the engine object at `+0x1f0`:
minimum and maximum are at offsets `+0x1f0` and `+0x1f8`, and the nine
primary curve values begin at `+0x200` (`0x53d2cc–0x53d337`). It appends
torque samples at `0x53d3d2–0x53d426` and power samples at
`0x53d470–0x53d4d2`; these loops run when the chart is constructed, not
once per frame. The alternate result curve is read at `0x53d340–0x53d375`.
The engine curve address selector is at `0x59b2a0`; the complete path from car
attributes through installed upgrades to this particular object remains to
be established for the frontend.

The per-coordinate transform at `0x4fe050–0x4fe102` clamps to the source
interval and linearly maps to the destination interval. Chart series set
their x bounds to 0 and 10000 and y bounds to zero and the unit-dependent
maximum (`0x53d39b–0x53d3c0`, `0x53d448–0x53d45d`). The later DY6 section traces the destination rectangle and submitted
coordinates; rasterized pixel placement remains unverified.

The capture's marker stays at x -0.6316 through frame 1709, moves to
-0.6149 at 1710 and 0.3098 at 1856, and disappears at 1857. Segment
counts change irregularly: 1 at 1710, 12 at 1729, 14 at 1750, 23 at
1800 and 31 at 1848. Thus the capture does not support a fixed number of
new points per frame. The x cutoff interpolates the last segment; the
sample spacing is instead the RPM interval divided by 31 above. The
two-vertex line strips establish topology and colors but do not by
themselves establish final pixel width. The yellow marker is conditional
on progress below one (`0x50e113–0x50e157`).

## DY6 chart geometry and progress

The chart constructor passes `(79, 73)` and `(486, 312)` as the graph
origin and size (`0x53d115–0x53d129`, constants `0x7fa3c0` and
`0x7fa3c8`); `0x5202d5–0x5202f4` stores them at graph `+0xc..+0x18`.
The graph maps into `(79,73)–(565,385)` at `0x50de99–0x50dec2`.
`0x50dcd0–0x50ddab` converts these coordinates with x/320−1 and
1−y/240 (constants `0x79ac10`, `0x79ac14`), yielding the submitted
rectangle `(-0.753125,0.695833)–(0.765625,-0.604167)` before later
render state. The chart submits each segment and marker with count 1
(`0x50e022–0x50e032`, `0x50e0c8–0x50e0e8`, `0x50e12d–0x50e152`);
`0x50dcf5–0x50ddbe` emits one line for each count, offsetting subsequent
copies by half a coordinate unit. The observed one-line topology does not
establish rasterized pixel width across targets.

The chart's two unit predicates read the same byte `0x83aa1a`:
`0x5ea8a0` is true for zero and `0x5ea8b0` for one. The gameplay option
handler toggles that byte at `0x49ae97–0x49aec5`; its label selection at
`0x49aef1–0x49af09` distinguishes MPH from KM/H. For the zero branch the
chart converts torque to ft-lbs and power to bhp, both with a 600-unit
vertical maximum. For the one branch it leaves Nm and kW unconverted and
uses maxima 813.49077 and 447.4199232 respectively
(`0x53d0c7–0x53d0fc`, `0x53d3d2–0x53d402`, `0x53d470–0x53d4ae`).
The host uses the selected profile's speedometer units for the chart and
editor conversions, falling back to the host gauge setting without a valid
profile. The host's result text formatting and live curve remain approximate.

`0x56d440–0x56d49f` returns zero when its state is 2 and vehicle `+0x434`
is not 4; otherwise it returns controller `+0x18` divided by engine maximum
at `+0x1f8` minus 200, clamped to 0..1. This is the progress copied to the
graph at `0x54a880–0x54a888`. Controller `+0x18` is the output `+0xc` of
the rolling-average object embedded at controller `+0xc`: `0x576970` inserts a
sample, updates its running sum and divides by the populated count. The
constructor passes 20 to this object (`0x56e629–0x56e632`, `0x579f20`), so
the window holds at most 20 samples. In state 1
`0x56e789` inserts zero; in state 2 `0x56e7b3–0x56e7e6` inserts the selected
global override or vehicle `+0x440`. The same controller is ticked through
vehicle `+0x1e0` by `0x6016bc–0x6016c8` in mode 8.
The override's initial value is 100; the handler uses vehicle `+0x440` when
it equals 100 and the global value otherwise. The full disassembly has reads
but no literal-address stores to `0x7fbed8`; indirect changes are not ruled
out. The controller's caller supplies `0x865154` as its tick delta. The frame
path at `0x58133e`, `0x5813a3`, `0x5813e1` and `0x581428` stores results of
`0x601a60` there, while `0x58145f` copies `0x865198`; initialization and
frame accounting clear it at `0x576d1a` and `0x57a17d`. The vehicle manager
calls the mode-8 update at `0x607774`, reached from `0x60a28f`.

The nearest observed address passed as an object base below the override is
`0x7fbeb8`: `0x585da0–0x585da5` passes it to `0x583300`, which writes only
object offsets `+4`, `+8` and `+0xc` (`0x583300–0x583362`). Those writes
end before `0x7fbed8`. The shifted disassembly also found a byte store at
`0x7fbec9` (`0x58c454`), which does not overlap the four-byte override.
These observations do not exclude indirect or bulk writes to the override.

Two indexed dword stores in the two disassembly scans have lower absolute
bases that could mathematically reach the override. `0x566333` uses base
`0x7f9414` with loop indices 0 and 1 (`0x566304–0x566348`), far below the
index 2737 needed to reach it. `0x49814a` uses base `0x7f4454` and index
`0x85ad28`; index 7841 would reach the override. One writer of that index
copies its argument at `0x4fa2b6`; its three observed direct callers pass
0 or 1 (`0x4fc3a4–0x4fc3a8`, `0x4fc71f–0x4fc723`,
`0x4fc9b2–0x4fc9b6`). Other writers copy an object field
(`0x4f9f3c–0x4f9f40`, `0x4fcb7f–0x4fcb91`). The constructor at `0x4f9d90`
clears that field at `0x4f9dec`; its derived constructor at `0x4fb320` calls
it before installing a different vtable (`0x4fb343–0x4fb35d`). A scan of
explicit displacement stores in `0x4f9d90–0x4fcfff` finds that clear and
the setter at `0x4fa2b3`. Writes through aliases, other code and indirect
calls remain possible, so these observations do not prove a global bound.
The other direct caller of `0x4f9d90`, `0x4fc1ca`, is a factory that
allocates a `0x1b8`-byte object and returns the base constructor's result
(`0x4fc190–0x4fc1ee`); file-backed entries at `0x7f85c8` and `0x7f85e4`
refer to that factory. The constructor installs vtable `0x79770c`; its
slot `+8` is `0x4fc1f0`, whose branch at `0x4fcb7f–0x4fcb91` copies that
object's `+0x5c` into the index. Other methods explicitly check this field
against the range 0–1 before selecting a player record
(`0x4eeb98–0x4eebb4`, `0x4e2300–0x4e231c`), but those checks are not on
the index-copying branch. Searching both full-image scans for stores using any
base at displacement `+0x5c` produces more than a thousand lines including
duplicates and unrelated objects, so the two stores in the local constructor
and setter do not exhaust the possible aliases.

The full-disassembly store scan finds a direct update of vehicle `+0x440` at
`0x5f529f/0x5f52a9`, and a reset from the attached engine's `+0x58` at
`0x5f6d8f`. The former is called by vehicle paths at `0x408c27` and
`0x59f4c9`; it maps the speed-like `+0x430` through a piecewise table with
1000–9000 output values and caps its per-update change at 50. One caller is
the update at `0x59ec80`, installed as slot `+4` of vtable `0x7a2144` by
constructor `0x5a9030`. A vehicle constructor stores that object at `+0x34`
(`0x5f488d–0x5f4895`), and the wrapper at `0x6012b0` dispatches its slot
`+4` at `0x6012c1–0x6012cb`; `0x5a9f25` calls that wrapper. This establishes
the vtable route to the speed-derived writer for that vehicle implementation,
not that every dyno run uses it. Vehicle mode, engine path and tick timing
still need tracing before that behavior can replace the host timer.

A shifted disassembly additionally finds dword stores at displacement
`+0x440` in `0x758910` (`0x759229`, `0x75926d`). Its observed direct caller
passes an embedded object at caller `ebx + 0x81f4` as the destination
(`0x759c3b–0x759c47`); the callee clears 0x4c8 bytes there and parses data
into it (`0x75892b–0x758942`, `0x759201–0x75927e`). This does not identify
it as the vehicle RPM field, and an indirect call could pass another object.
Another scanned `+0x440` store, `0x6ba171`, is in virtual method
`0x6ba12f` at slot `+0x28` of vtable `0x7bbfe0`. Constructor `0x6af129`
installs that vtable, and the method stores the return of `0x699c39` after
that helper allocates a `0x80`-byte object (`0x699c39–0x699c52`). This
identifies an object-handle writer, not a floating-point RPM update.

The dyno initializer requests vehicle implementation 1 at `0x56d3e3–0x56d3e7`.
The selector at `0x5f46a0` can override or substitute it; for case 1 its
constructor is `0x5b5cc0` and its vtable `0x7a25e0` has update slot
`+4 = 0x5b72d0`. That update calls `0x5a5540` at `0x5b74d1`. The exporter
reads an engine object's `+0x14`, converts it by `9.549304`, and updates
vehicle `+0x440` through the aliased vehicle-`+0x40` pointer at `+0x400`.
The final blend is 0.55 times the bounded candidate plus 0.45 times the
previous output (`0x5a5956–0x5a5a51`). Before that blend it may limit the
falling rate using a table and an engine parameter.
For table rows 0–3, the values at `0x7a1a2c` are all `2.5`; the four rows
selected when drivetrain `+0x48` is nonzero and `+0x38 > 2` are all `15`.
The rate limit is the negative table value divided by engine parameter
`+0xc`, and applies only for positive frame delta. The previous value is
the override when it differs from 100, otherwise vehicle `+0x440`
(`0x5a5940–0x5a5a51`). `fe_dyno_rpm_export` models these four valid rows
and the blend for finite inputs using host long-double intermediates. It
does not determine the row, shift flag, or live engine speed.

The constructor stores the engine returned by `0x5aa5a0` at implementation
`+0x48` (`0x5b5fa7–0x5b5fc7`). Its vtable `0x7a235c` returns the address of
engine `+0x14` from slot `+0xc` (`0x5aa700`), so the integrator's write is
indirect: `0x5aa480` obtains that pointer at `0x5aa4cf–0x5aa4d3` and adds
substep times derivative through it at `0x5aa4f3–0x5aa50d`. The derivative
is dispatched via slot `+0x18` to `0x5a1290` by `0x5a0d20` and combines
`0x594300` torque with the engine's `+0x7c` before division by the selected
inertia. These links establish an RPM producer; the host timer still does
not simulate the full dyno run or its discrete control transitions.
`0x5a1290` divides engine torque plus `+0x7c` by parameter `+0xc`, first
multiplying that denominator by `0x7a1920` for drivetrain states 0 and 2.
The inspected initial multiplier is 1. `fe_dyno_engine_derivative` models
this finite-input calculation for caller-supplied torque and load; its
float input can already have rounded the torque returned by `0x594300`.

The engine `+0x7c` term is refreshed within the implementation-1 substep
path. The constructor inserts the engine into the integrator list and passes
it into drivetrain construction, which stores that pointer at drivetrain
`+0x20` (`0x5b5fc0–0x5b5fe1`, `0x5b6068–0x5b608f`,
`0x5af9ef–0x5afa15`). For nonnegative frame time, `0x5b7344–0x5b736a`
selects `trunc(time / 0.0044f) + 1` substeps and divides the frame time by
that count. The host `fe_dyno_substeps` models this calculation with double
intermediates, an approximation to the executable's x87 arithmetic. Each
`0x5b72d0` substep calls `0x5aa480`, which
evaluates derivatives before integrating and then dispatches its owner's
slot `+4` (`0x5b73b9–0x5b73ce`, `0x5aa490–0x5aa495`,
`0x5aa4cf–0x5aa50d`, `0x5aa57f–0x5aa583`). The subobject vtable
`0x7a25d4` selects `0x5b04d0` at that slot and `0x5b0520` at `+8`; the
former calls each list element's slot `+0x1c` before dispatching `+8`
(`0x5b5ce2–0x5b5d0a`, `0x5b04d0–0x5b0517`). The engine vtable
`0x7a235c` selects `0x5aa760` for that list call; it clamps engine speed and
clears engine `+0x7c` (`0x5aa760–0x5aa7b9`). On the path reaching the
following solver, `0x5b0520` calls `0x5abdf0`, which calls `0x594da0`
during its five-iteration loop and `0x5aa830` after it
(`0x5b05aa–0x5b05b3`, `0x5abe60–0x5ac254`). `0x594da0` can call
`0x594a30`, which subtracts a term from the engine at drivetrain `+0x20`;
`0x5aa830` can add terms to that same engine field
(`0x594da4–0x594db9`, `0x594e6d–0x594e79`, `0x594a30–0x594a76`,
`0x5aa836–0x5aa8e3`, `0x5aa8e7–0x5aa94e`). These post-integration writes
can feed a later derivative evaluation; branch conditions, initialization
and any other writers still affect the actual torque term.
When drivetrain current gear is not 1, `0x594a30` adds its input to
drivetrain `+0x70` and subtracts it from engine `+0x7c` after multiplying
by `max(0.25, vehicle_subrecord[+0x3e4] * 0.25)`
(`0x594a30–0x594a76`). The exporter updates that integer by comparing each
of four wheel objects' `+0x11c` byte with the corresponding saved wheel byte
(`0x5a57d6–0x5a580d`); it runs the loop four times
(`0x5a58d8–0x5a58de`). `fe_dyno_drivetrain_transfer` models the engine-side
update for caller-supplied transfer and a wheel count in 0–4. It does not
compute the solver's transfer input or other writes to the accumulator.
The remainder of `0x594a30` distributes the transfer times gear ratio
between front and rear using their factors and drivetrain `+0xec`. For each
axle it derives a wheel share from the two wheel speeds, contact bytes,
vehicle subrecord `+0x42c`, and global `0x7fbffc`; near-zero speed sums use
one half. A wheel whose `+0x10c` is nonzero does not receive its share
(`0x594a79–0x594ca4`). `fe_dyno_drivetrain_distribute` models these
wheel-load writes using caller-supplied fields and bias constant; it uses
host intermediates and is separate from the engine-side update.
The later gear-2 branch at `0x5aa8e7–0x5aa94e` also adjusts engine `+0x7c`
when the existing load is less than engine torque and their float sum is
negative. It interpolates the five `(sum, factor)` pairs at `0x7fc000`:
`(-10,1)`, `(-7.5,0.96)`, `(-3.5,0.925)`, `(-0.3,0.875)`, `(-0.05,0)`.
It multiplies that factor and the sum by the selected float at `0x7a18ac`
before adding the result to the load. The inspected first five multipliers
are `0, -0.2, -0.4, -0.7, 0`; constructor `0x5af9d0` initializes the index
at drivetrain `+0xf0` to 3, and vehicle construction later copies the signed
byte at tune object `+4` there (`0x5afa0b`, `0x5b6139–0x5b6140`).
`fe_dyno_gear2_load` models this branch for indices 0–4 using the inspected
table and host intermediates. It takes the load after earlier solver writes
and does not implement the earlier branch in `0x5aa830`.
For clutch state 3, `0x594da0` forms the candidate transfer from engine
acceleration minus `0x594840`'s driven-wheel acceleration. Its denominator
starts at inverse engine inertia and adds enabled axle terms proportional to
the square of gear ratio times axle factor, the appropriate `+0xec` split,
and inverse wheel inertia (`0x594da0–0x594e79`).
`fe_dyno_solver_transfer` models that candidate with the wheel acceleration
supplied by the caller; the subsequent transfer and wheel updates are
separate, and the host floats approximate retail's x87 intermediates.
`0x594840` derives each wheel contribution as `(wheel[+0x108] -
wheel_parameter[+0x10] * wheel[+0x124]) / wheel[+0x2c]`, combines enabled
axles using their factors and the drive-bias thresholds, then multiplies by
the current gear ratio (`0x594840–0x594902`).
`fe_dyno_drivetrain_acceleration` models that combination from explicit
wheel fields; the wheel torque and state producers remain external.
That earlier branch obtains its drivetrain speed through `0x5945f0`. The
helper averages each axle's two wheel `+0x28` values and multiplies them by
the corresponding parameters `+8` and `+0xc`; bias below `0.001f` omits
the rear axle, bias above `0.999f` omits the front, and the remaining
two-axle case averages their contributions. It then multiplies by the
current-gear table entry (`0x5945f0–0x594664`).
`fe_dyno_drivetrain_speed` models this calculation with explicit inputs;
its float result may round the extended value used by the executable's
caller. Wheel state and the remaining clutch branch still have to be
supplied by the live simulation.
In that earlier branch, gear must differ from 1, clutch state must equal 3,
and the active-wheel count must be positive. When engine `+0x78 > 0.2f`
and `0x5947c0` returns more than `0.1f`, it stores engine speed to
drivetrain `+0x4c` and calls `0x5a12d0` to update wheel state. Otherwise it
clamps `(drivetrain_speed - engine_speed) * parameter[+0x14]` between
`-abs(engine_torque)` and `abs(engine_torque)` and adds it to engine
`+0x7c` (`0x5aa830–0x5aa8e3`, clamp `0x401090`).
`fe_dyno_drivetrain_coupling` models the bounded-load path and reports the
other branch as a synchronization action; it does not perform that wheel
update. Caller-supplied floats may already have rounded x87 values.
`0x5a12d0` takes the engine-speed difference from `0x5945f0` and divides it
by each enabled axle's gear-ratio and axle-factor product before adding it
to that axle's two wheel speeds. For a vehicle speed below 40 after the
`2.237f` conversion, or when both wheel contact bytes on an axle are zero,
it first replaces that axle's pair with their average
(`0x5a12d0–0x5a13fc`). `fe_dyno_drivetrain_sync` models the wheel-speed
writes from explicit inputs, including both drive-bias thresholds. Its
caller-supplied drivetrain speed may already have rounded an x87 value.
`0x5947c0` averages wheel `+0x16c` over the axles enabled by the same
`0.001f` and `0.999f` drive-bias thresholds (`0x5947c0–0x594832`).
`fe_dyno_driven_metric` models that average from caller-supplied wheel values;
its float result can round the extended value used by the retail comparison.
The wheel constructor `0x5a8160` clears `+0x16c` and installs vtable
`0x7a20e8` (`0x5a817d–0x5a81ad`); implementation-1 construction creates
four such objects at `+0x38..+0x44` (`0x5b5e25–0x5b5e7f`). In the
solver's wheel loop, `0x5abe29` calls `0x5a8280`. That routine writes both
wheel `+0x118` and `+0x16c` from parameter `+0x10` times wheel `+0x28`
minus a transformed local value (`0x5a8307–0x5a83d6`). The local value's
upstream vector state and other writers still determine whether the wheel
synchronization branch is taken.
That same `0x5a8280` call prepares wheel `+0x124/+0x128` and sets byte
`+0x160` according to wheel `+0x10c`. When `+0x10c` is zero it initializes
`+0x124` from `wheel[+0x190] / parameter[+0x10] * wheel[+0x108]`
(`0x5a854b–0x5a8624`). The five-iteration loop changes `+0x124` on each
unblocked wheel before calling `0x594da0` (`0x5ac0be`, `0x5ac134`,
`0x5ac1aa`, `0x5ac220`, `0x5ac226`). After those iterations it calls
`0x59d600` for each wheel, where the magnitude of `+0x124/+0x128` can be
bounded using surface and wheel factors (`0x5ac235–0x5ac243`,
`0x59d644–0x59d6f9`). Thus repeatedly calling the transfer helper without
these intervening wheel calculations would not reproduce the solver.
Within `0x59d600`, positive wheel `+0x108` and zero `+0x10c` temporarily
multiply `+0x124` by `0x7fc720` (initially 1.5). The routine computes the
length of `(+0x124,+0x128)` and, when it exceeds both the supplied surface
limit and `0.001f`, scales both components down to that limit. If the cap
does not apply, it reverses the temporary multiplication
(`0x59d610–0x59d719`). `fe_dyno_wheel_force_cap` models those two component
writes from an explicit limit and multiplier; the routine's other outputs
and the surface-limit calculation are not included.
The wheel constructor initializes `+0x190` to 1 (`0x5a81d6–0x5a81f3`).
The wheel stream routine `0x59c980` can also reset it to 1 on a branch
selected by its stream flags (`0x59ca06–0x59ca0c`, `0x59cb5a–0x59cb5f`).
Those observations do not exclude later writes through other aliases.

The drivetrain constructor initializes current gear `+0x3c` and requested
gear `+0x38` to 1 and clutch state `+0x44` to 2 (`0x5afa36–0x5afa50`).
The restore path copies vehicle `+0x3f4` into both gear fields and sets the
clutch state to 3 (`0x5a4979–0x5a4996`); the exporter copies current gear
back to that vehicle field (`0x5a590b–0x5a5914`). Gear selection at
`0x5aa960` can change the requested field, while `0x5a1400` copies it to
current gear during its clutch-state transitions (`0x5aac3c–0x5aacb2`,
`0x5a1483–0x5a1495`, `0x5a15e4–0x5a1603`). The drivetrain vtable
`0x7a2508` selects `0x5a1400` at slot `+0x1c`, which the integrator's
owner calls on list elements after integration. Those two current-gear stores
were missed by both segmented full-image disassemblies, illustrating that
their store searches do not establish completeness. The vehicle update's
`0x5abda9–0x5abdb9` passes a virtual gear request into `0x5aa960` and
returns its result through another virtual call. The implementation-1 update
calls that input routine once before its substep loop (`0x5b732b–0x5b732d`).
For the control object constructed at `0x5eb930`, vtable `0x7855d8` maps
slot `+0x20` to the getter `0x405b20` and slot `+0x28` to setter `0x405b40`;
both use control `+0x1e4`. The vehicle constructor obtains that object from
`0x5eb930` at `0x60445e–0x604470`, and the selector forwards it to the
implementation constructor (`0x5f47b9–0x5f47c5`, `0x5b5d16–0x5b5d2e`).
Dyno initialization calls that setter with `-1` and then 2
(`0x56d3ec–0x56d3f5`, `0x56d426–0x56d42d`).
The actual change is thus mediated by drivetrain state rather than a direct
gear assignment.

The drivetrain's integrator slots use `0x5aa700` to expose `+0x14` and
`0x5949b0` to calculate its derivative (vtable `0x7a2508`, slots `+0xc`
and `+0x18`). Except when drivetrain `+0x60 == 3`, that derivative includes
a multiplier selected by clutch state from the four floats at `0x7fc298`:
`-3`, `0`, `1.5`, `0`. The transition dispatch at `0x5a14a5` uses jump
table `0x5a16ec`, mapping states 0–3 to `0x5a15a3`, `0x5a15e4`,
`0x5a1534` and `0x5a14ac`. A mismatch between requested and current gear in
state 3 enters state 0; state 0 waits for `+0x14` to reach zero, and state 1
copies the requested gear before normally entering state 2
(`0x5a1503–0x5a1518`, `0x5a15bf–0x5a15d7`, `0x5a1600–0x5a161b`).
State 2 can return to 3 after `+0x14` reaches one and a speed-dependent
check passes (`0x5a1555–0x5a157c`, `0x594ed0`). Additional mode, speed,
and interruption branches mean the change cannot be timed from this table
alone.

Engine torque `0x594300` samples the retained nine-point primary curve
through `0x5764d0`, multiplies it by engine `+0x90` and, while limiter byte
`+0x88` is clear, by the product of `+0x78` and `+0x80`. The frame input
path supplies `+0x78` at `0x5abd36`; the clutch-state update writes `+0x80`
at `0x5a14df`, `0x5a154a`, `0x5a15b9`, and `0x5a15fa`. The torque function
also samples a separate three-point curve, applies other modifiers, and may
add the nine-point curve at engine `+0x70` when `+0x84` is positive
(`0x594360–0x5943b4`, `0x594414–0x594491`). Engine construction assigns
that curve pointer to `0x7fbf38`, initializes `+0x90` and `+0x80` to one,
and clears `+0x84` and the limiter byte (`0x5aa646–0x5aa6a0`).
It also clears engine `+0x74`; vehicle implementation construction then
sets that dword from the signed byte at source car-record `+0xd8`
(`0x5aa678–0x5aa67e`, `0x5b5fef–0x5b6000`). The selector passes vehicle
`+0xc` as that constructor argument (`0x5f47b9–0x5f47c5`), and vehicle
setup obtains the record from the `0x890`-byte car table
(`0x60115d–0x60116f`). All 46 rows in the inspected `0x34600` table have
zero at `+0xd8`; other data and later writes can differ. If nonzero,
`0x594326–0x59432d` multiplies the primary curve contribution by the float
at `0x7fbff4`, initially approximately 1.05.
The per-frame path also updates engine `+0x90` through `0x599170`
(`0x5a4bfe–0x5a4c33`, `0x599170–0x5991ab`). Its argument comes from
vehicle `+0x4e4` when nonzero and vehicle `+0x95c` is clear, and otherwise
from vehicle `+0x468`. A global dword at `0x7fc0a0` can instead force the
base value to one; its inspected initial value is 1, and both segmented
scans show reads but no direct writes. When vehicle `+0x95c` and the byte
at its `+0x3c` object's `+0x18` are both nonzero, the engine value is
multiplied by 0.4. One `+0x468` writer, `0x5f6740`, runs from the vehicle
update at `0x6012bc` only after its mode and global checks and computes the
value from a table (`0x5f6740–0x5f67df`). These inputs can change the torque
after construction; their full runtime state is not fixed by the car record.
`fe_dyno_engine_torque` models the finite-input computation in `0x594300`
using caller-supplied primary, three-point braking and boost curves, the
engine scalar inputs and the observed initial multipliers. It includes the
limiter's throttle cut, boost levels 1–3, the `+0x8c` reduction, and the
gear-dependent negative torque scaling. Curve interpolation and intermediate
precision use host approximations, and mutable executable constants are
represented by their inspected initial values. The caller must provide the
live inputs and apply the drivetrain load; the host dyno timer is unchanged.
Vehicle construction clears `+0x4e4` (`0x60441f`). Another explicit
`+0x468` writer, `0x408c80`, stores 1 through its object's `+4` pointer;
vtable `0x785428` exposes it at slot `+0x80`. The constructor at `0x426580`
installs that vtable and forwards its vehicle argument through `0x420500`
to the base constructor, which retains the argument at `+4`
(`0x426599–0x4265ab`, `0x420518–0x420525`, `0x40f64c–0x40f650`). The
observed vtable entry does not establish when that reset runs in the dyno.
Engine `+0x8c` starts at -1. When manager `0x890118` reports mode 4,
`0x5a4b6b–0x5a4bbb` sets it to -1 if both `0x89e7d8` and `0x890108` are
zero; otherwise it raises a negative value to zero. The post-integration
callback calls `0x5a11e0` with substep duration from `0x7fc800`
(`0x5aa7e2–0x5aa7f8`, `0x5b73c8`). For finite inputs that routine leaves
the scalar unchanged when it is negative, at least 2, or the drivetrain is
in gear 2 with `+0x68 > 0`. Otherwise it adds `0.45f * dt` when engine RPM
exceeds engine parameter `+4`, or subtracts `0.1f * dt` at or below it;
negative results clamp to zero and values at least `1.2f` become 2
(`0x5a11e0–0x5a1289`). `fe_dyno_engine_condition` models that scalar update
for caller-supplied values, not the mode gate or live engine simulation.
The inspected nine curve values are `0.3, 0.4, 0.45, 0.5, 0.55, 0.6,
0.7, 1.0, 0.7`. The frame path sets engine `+0x84` from `0x59fa30`
(`0x5abd62–0x5abd6d`); that helper checks the vehicle subrecord's `+0x420`
and can return levels 1–3 according to another sampled value
(`0x59fa30–0x59fa90`). Its full state and the other torque modifiers still
affect the engine calculation.
The dyno controller's throttle and brake calls write control `+0x20c` and
`+0x214` respectively (`0x5eb910`, `0x5eb8f0`). The frame path reads
`+0x20c`, conditionally adjusts it, and stores the result into engine
`+0x78` (`0x5abcac–0x5abd36`).

The engine post-integration callback clamps angular speed to the configured
RPM bounds converted by `0.10471967`, clears accumulated `+0x7c`, then
updates the limiter. For ordered finite values it engages when RPM exceeds
maximum RPM minus 25 and releases when RPM falls below maximum RPM times
`1 - 0.0125f` (`0x5aa766–0x5aa81b`). While set, the limiter substitutes zero
for the throttle product and scales the separate braking curve by two in
`0x594333–0x59435e` and `0x594414–0x594462`. The clamp, limiter hysteresis,
other torque modifiers and drivetrain coupling all feed later substeps.
`fe_dyno_engine_limit` models the finite-input clamp and limiter transitions
with host long-double intermediates; it does not run the surrounding engine
or drivetrain simulation.

In `SPEED2.2.trace` frame 1750, calls 15946062 and 15946678 in the
`vtxfull` stream confirm one-primitive line strips for an orange segment
and the marker. The marker endpoints `(-0.2068,-0.6042)` and
`(-0.2068,0.6958)` agree with the transformed graph's vertical bounds.
The captured render state disables multisample antialiasing at these calls;
the stream does not include a final pixel measurement.

## DY7 curve and live progress follow-up

The chart samples the configured primary array directly with the interpolator
`0x5764d0` at `0x53d3d9` and `0x53d477`, rather than calling a separate
engine-torque evaluator. Configuration calls `0x5b4780` at `0x5b4e1f` after
building the parameter object. For curve IDs 23 and 24, `0x5b4ab0–0x5b4b52`
captures each baseline, computes the tuning target using its selected interval,
and calls `0x5b2c00` without propagation. That setter composes primary and
secondary curves (`0x5b2db8–0x5b2ebd`); installed unique secondary additions
affect both (`0x5998da–0x599923`). The primary-sum correction is invoked at
`0x5b4b6d–0x5b4ba5` and adds the same correction to each primary sample at
`0x59b3c0–0x59b491`. See `TUNING-PHYSICS.md` for the equations and unresolved
installed-part intervals. The career frontend now reconstructs the configured
host curve from the selected record, with the limitations described in DY12.

The progress input is a moving average of RPM, not a timer. In controller state
2, for ordered finite values, `0x56e7b3–0x56e7e6` pushes the override at
`0x7fbed8` when it differs from 100 RPM, otherwise vehicle `+0x440`, into the
2, `0x56e7b3–0x56e7e6` pushes the override at `0x7fbed8` when its
ordered value differs from 100 RPM, otherwise vehicle `+0x440`, into the
averaging object at controller `+0xc`.
`0x576970–0x5769bb` maintains the ring sum and stores its mean at object
`+0xc`, which is controller `+0x18`, read by `0x56d440`. The average is reset
at `0x56d40a–0x56d416`; its configured capacity is 20 (`0x56e629–0x56e632`).
The reset fills the entries and resets the sample count (`0x5769d0–0x576a0b`),
so subsequent updates average the available samples up to 20.
The vehicle field is also the normal HUD RPM source (`0x4c68f6–0x4c6939`).
The controller state transition and accelerator commands are at
`0x56e722–0x56e7ae`; this identifies the input but does not implement a dyno run
or connect a live frontend vehicle.

The controller starts with target gear 2. In state 1 it clears the brake
input; while the observed gear differs from the target it requests that
gear and sets accelerator input to zero. Once they match it sets accelerator
input to one, advances the target at an observed RPM of at least 3,000, and
adds a zero to the moving average. Observed gear 4 advances to state 2
(`0x56d41f–0x56d438`, `0x56e722–0x56e793`; constant `0x79db94`).
In state 2 it clears brake, applies accelerator and samples RPM; reaching
full progress requests gear -1 and advances to state 3. State 3 clears
accelerator, applies brake while gear exceeds 2, and advances when the
speed field is zero. State 4 invokes the vehicle restore routine and clears
controller state (`0x56e798–0x56e864`, `0x56e680–0x56e6c4`).
`fe_dyno_control_begin` and `fe_dyno_control_tick` model these ordered finite
inputs and the 20-sample average, exposing commands for a caller to apply.
`tools/fe_dyno_math_test.c` covers gear transitions, the rolling window,
RPM override, coast and restoration. The retail reset fills the ring with
zero and clears its count without resetting its cursor (`0x5769d0–0x576a0b`);
its following virtual recalculation updates the mean (`0x56d411–0x56d41a`,
`0x576910–0x576967`). The helper starts its equivalent all-zero ring at
cursor zero, which does not change subsequent finite averages. The frontend
still uses its capture-based reveal because it has no connected live dyno vehicle; backend setup, tick
scheduling and exact x87 behavior are outside this helper.

## DY8 composition follow-up

The installed, untuned primary curve is stock primary plus the engine share
times its delta, plus the turbo secondary blended from stock to the turbo
target, plus the ECU share times its delta. Unique engine, ECU and turbo
additions each enter that primary once. The ECU package also changes the RPM
endpoints. This is the composition already used by the rating builder; see
`RATING-UPGRADES.md` for offsets and replay evidence. The physics loader stores
primary and secondary separately and combines them for simulation, so its
combined samples correspond to the chart input before manual curve tuning.
At this point in the trace the ECU/turbo bytes were not applied. The later
physics and frontend integration is described in `TUNING-PHYSICS.md` and DY12.

## DY9 peak readout calculation

The result builder calls the power and torque peak routines with their raw
RPM return selected (`0x5233dd–0x5233fd`). Both start their peak value and
RPM at zero, sample the nine-point primary curve every 50 RPM including the
maximum only when reached, and replace the peak only for a strictly greater
value (`0x5b571a–0x5b5797`, `0x5b584a–0x5b58b7`). Power multiplies
interpolated torque by 1000, RPM, and the constant at `0x79bef8`.
`fe_dyno_peaks` implements this calculation for bounded finite inputs and
the host uses it for the chart readout. Exact x87 rounding and exceptional
inputs remain unverified.

## DY10 readout update gate

The chart callback calls the result builder and then the text updater only on
the completion branch (`0x54a82f–0x54a87b`). The updater selects the torque
format with language key `0x76f2bc60` and the power format with key
`0x43aeef78` (`0x54a6a5–0x54a6e6`, `0x54a776–0x54a7b7`). It selects unit
keys `0xacb8dff3` or `0x5b81d613` for torque, and `0xcbbc6512` or
`0x5b81d5ba` for power, according to `0x5ea8b0`; missing format or unit
strings fall back to `0xc01a6f63`. Non-positive results use key `0xa4c02484`
instead (`0x54a635–0x54a702`, `0x54a70c–0x54a7d0`).

The host shows the readout when its capture-derived timer completes. Its curve
comes from the host driving model with the selected tuning record, so the
readout remains dependent on the model's approximations.

## DY11 owner dyno capture

`cap-dyno.trace`, zero-based frame 2070, has 31 orange and 31 cyan
segments. Frame 2520 has those same lines with alpha `0x82`, plus 31 opaque
segments of each color for the new run. The indexer finished at frame 2779.
The graph is present approximately in frames 1861–2091 and 2307–2541;
these intervals are based on indexed one-primitive draws and are not exact
screen transition boundaries. Frame 2070 spans submitted x `-0.6316..0.3859`,
consistent with 800–7500 RPM under the mapping in DY6. Frame 2520 uses the
same x coordinates. The complete rounded vertices for both opaque graphs
are preserved in `tools/fe_dyno_math_test.c`; they are submitted coordinates,
not measured pixels. The two old series in frame 2520 match frame 2070 at
all 32 rounded endpoints.

Fitting nine equally spaced torque knots to each orange series, assuming the
imperial 0–600 lb-ft axis, gives the following lb-ft values. These are fitted
values, **UNVERIFIED** as the original engine object's exact binary32 samples:

| Knot | Run 1 | Run 2 | Difference |
|---:|---:|---:|---:|
| 0 | 85.362 | 107.372 | +22.010 |
| 1 | 110.982 | 116.381 | +5.399 |
| 2 | 128.058 | 133.441 | +5.384 |
| 3 | 145.123 | 139.562 | -5.561 |
| 4 | 163.908 | 158.247 | -5.660 |
| 5 | 153.668 | 148.311 | -5.358 |
| 6 | 145.143 | 139.888 | -5.255 |
| 7 | 134.888 | 129.235 | -5.653 |
| 8 | 115.236 | 109.980 | -5.256 |

The fitted torque series differ by only 0.050 lb-ft in total. This is
consistent with the sum correction at `0x5b4b6d–0x5b4ba5` and `0x59b3c0`,
but does not establish the editor propagation weights or the underlying car
identity. **UNVERIFIED:** the observed first-column adjustment's full mapping
to the saved bytes and the runtime propagation table. The chart regression
uses the fitted knots and matches each x and torque endpoint within 0.00012
and the power endpoints within 0.00016 submitted-coordinate units, including
vertex rounding to four decimals. This tests the chart formula independently
of car configuration; it does not validate the port's configured curve or
its currently unavailable dyno run. Axis-label and peak-readout glyphs are
not decoded in this capture.

## DY12 frontend implementation

The frontend starts a run on entry and opens the chart; selecting Test from the
main dyno menu makes another run and retains the preceding series faded. The
current circuit slot is used initially, and choosing a tuning slot selects it
for subsequent runs. Runs use the editor's current bytes, including edits not
yet committed to the save.

The host loads the active owned car from GLOBALB and uses the same upgraded
physics reader as driving. On each chart run it supplies the editor's selected
41-byte record, so both ECU and turbo curve bytes use the composed physics
path. The stock primary and secondary nine-sample tables
are the car physics attribute record at `+0x310` and `+0x334`; engine, turbo,
ECU and unique installed parts are composed by `stage1_car_read_upgraded`, and
`drv_car_finalize` combines the two arrays. This supplies the chart curve and
idle/maximum RPM. See `RATING-UPGRADES.md` and `drive_stage1.c` for the data
and upgrade offsets.

The earlier ECU fallback is an empirical approximation, not derived
from the executable. It interprets byte 100 as neutral, 200 as the full
captured first-column change, scales linearly, and translates that response
cyclically for the other eight columns. Neither the byte mapping, scaling,
other-column response nor the capture car's identity is established. This is
not a validated model of installed-part tuning intervals or editor propagation.
The host regression applies this fit to the synthetic run 1 curve and compares
run 2 vertices with the DY11 tolerances (0.00012 torque, 0.00016 power).
The ordinary career chart now rebuilds the configured host car from the
edited bytes; this fit remains a fallback when reconstruction fails. The
chart's timing and live retail simulation are still approximate.

## DY13 owner capture draw-count timing

In the owner capture index, zero-based frames 1861–2091 contain the first
chart's one-primitive draws with vertex shader `6f08f45c` and texture handle
63591680. Their count is 3 through frame 1905, then rises by two per step:
5 at 1906, 21 at 1947, 39 at 2000, and 63 at 2061. It drops to 62 at
2069 and stays there through 2091. The second chart appears at 2307–2541:
its count is 5 through 2348, then 9 at 2349, 45 at 2395, 85 at 2451,
125 at 2508, and 124 at 2516. The completed charts' 62 and 124 draws
match the two and four series respectively at frames 2070 and 2520.
**UNVERIFIED:** Identifying the additional draw as the yellow marker and
all intermediate draws as graph segments requires checking their vertices;
the index alone records draw counts. Under that interpretation, marker removal
occurs 208 and 209 captured frames after the first chart frames, and the
previous series grows alongside the new series in the second run. The capture
frame rate and the elapsed wall-clock duration have not been established.

Raw vertex extraction confirms the yellow marker is at x `-0.6316` on
frame 1861, `-0.6139` at 1904, `-0.6052` at 1905, and `-0.5966` at
1906. Thus the unchanged initial draw count does not mean the marker holds
still throughout that interval; it moves within the first segment before
another segment is submitted.

At frame 2070, font handle 52234656 matches the `conduitmditc_tt21i`
256×256 glyph table in `GLOBALA.BUN`: the captured UV origins correspond to
its glyph rectangles with a half-texel inset. The result quads decode to
`Max Torque: 163.9 ft-lbs` and `@ 4,150 rpm`, followed by
`Max Power: 171.0 bhp` and `@ 6,650 rpm`. In submitted normalized coordinates,
the labels start at x `-0.696`, with torque value at x `-0.110`, torque RPM
at x `-0.129`, power value at x `-0.074`, and power RPM at x `-0.129`.
Their approximate top y coordinates are respectively `0.617`, `0.649`,
`0.568`, `0.430`, `0.478`, and `0.397`; individual glyphs have different
vertical bearings. These are submitted vertices, not final pixel measurements.

In the raw vertices the first yellow marker holds x `-0.6316` through frame
1902, first moves at 1903, and is absent at 2069. At frames 1921, 1961,
2001, 2041 and 2061 its x is respectively `-0.4468`, `-0.2698`, `-0.0311`,
`0.2582` and `0.3548`. The movement is nonlinear. The initial interval is
42 captured frames and the moving interval ends 166 frames after movement
begins; these are frame differences, not a measured frame rate.

Frame 2520 uses the same font and positions; its text reads
`Max Torque: 158.2 ft-lbs` / `@ 4,150 rpm` and
`Max Power: 163.8 bhp` / `@ 6,650 rpm`. In the second run the marker is
at x `-0.6316` from 2307 through 2345, first moves at 2346, reaches
`-0.6051` at 2348, `-0.2444` at 2407, `-0.0043` at 2447,
`0.2592` at 2487 and `0.3833` at 2515, and is absent at 2516. The
first-to-removal interval is 209 frames and the moving interval is 170
frames. These are frame differences; the dyno capture rate remains **UNVERIFIED**.
The vertices confirm the extra draw is the marker. The chart data alone does
not establish a separate needle or live numeric RPM display.

The chart callback at `0x54a82f–0x54a848` obtains progress from `0x56d440`;
that function divides run state `+0x18` by a value derived from the vehicle's
`+0x20` object at `+0x1f8`, and clamps the result. It does not expose a fixed
run duration or establish this capture's frame rate. **UNVERIFIED:** the port
uses approximately 25.3 frames per second, measured independently from the
lot idle capture (7580 frames over 300 seconds), for these marker samples.
This gives approximately 8.22 seconds for the first run and 8.26 for the
second; capture rates can differ, and interpolation remains approximate.

## Aero installed-component follow-up

The tuning object's installed-part pointer is supplied at `0x41348d`–
`0x41349f`. Component bytes are written by the indexed store in
`0x5a6320`–`0x5a63ed`; the record's first word is the component index. The
component table is built from GLOBALB chunk `0x34a15` by `0x500000`
(`0x512cca`–`0x512cd2`), and `0x500150` resolves an index. A separate
restore path expands the packed component bits through `0x5ac4b0`
(`0x5ac4c0`–`0x5ac4e4`).

On the ordinary recomputation branch with flag `0x7fc290` set,
`0x639a9f`–`0x639ba7` clears category 9 and uses levels from visual slots
1, 2, 11 and 12 (front bumper, rear bumper, skirt and spoiler). A level
greater than 3 is clamped to 3. Their component triplets are respectively
56–58, 62–64, 59–61 and 65–67. A nonzero-level widebody in slot 6 instead
installs category 9 through grade 3 (`0x639b27`–`0x639b3d`); the inspected
table's grade-3 package contains 58, 61, 64 and 67. The flag is initialized
to 1 in the inspected executable. Saved-car restoration copies the component
block and invokes this branch with first argument zero (`0x50391d`–
`0x503936`). Another branch derives aero from performance fractions and
still needs its callers and transitions followed.

The widebody branch calls `0x5a64a0` for category 9 through grade 3. That
routine clears the category and visits each listed package in grade order,
calling `0x5a6320` for every component (`0x5a64a0–0x5a655f`). Installation
checks the two prerequisite words at descriptor `+0x54/+0x58` and, with the
recursive flag clear, skips a component if a prerequisite is absent. It then
removes the five descriptor exclusions before setting the installed byte
(`0x5a6374–0x5a63ed`). The individual visual-part branch also uses this
nonrecursive installer through `0x599680` (`0x639b84–0x639b99`). In the
inspected component-package table all prerequisite pairs are `-1`; category-9
exclusions replace other grades of the same visual part. Different tables can
behave differently.

The category clear at `0x5a6450` iterates the component-package table,
selects records whose category word is 9, and removes their components through
`0x5a6400` and `0x5a6320`. The host walks its category-9 package entries
before applying the traced visual slots, including components also indexed
under another category. Its parsed catalogue retains one package per category
and grade, so duplicate package records are not represented.

`cr_perf_effective_mask` reconstructs this saved-car branch from the host's
resolved part records without changing the saved component mask. It installs
widebody packages in grade order and honors component prerequisites and
exclusions for both widebody and individual visual-part installation.
`career_drv_upgrade` uses it for the aero fractions and tuning descriptors;
`tools/career_test.c` covers individual levels, a level above three, stale
flags, package order, prerequisites, exclusions and the widebody branch.
Missing visual catalogue records cannot be resolved by this path.

The alternate recomputation branch is used immediately after a performance
component or package change: `0x5213d0` and `0x521340` call `0x639ce0` with
its first argument set (`0x5213f6`–`0x521400`, `0x52138d`–`0x521399`).
`0x6399d0` then reads category accumulators 8, 5 and 0 through `0x599600`,
averages the three normalized values, clamps the target to 0..1, and passes
it with category 9 to `0x5a6880` (`0x6399e4`–`0x639a71`). That selector
tries package combinations and compares their resulting fraction with the
target; it is not equivalent to directly rounding a body-part level. The host
mapping above implements the separately traced saved-car branch, not this
transient performance-shop recalculation.
For category 9, the selector's fraction helper `0x5a6580` uses two channels
when no explicit channel array is supplied. It visits package grades 1–3 via
`0x500100`; `0x5a61a0` adds a component's `+0x30/+0x34` values for installed
entries, excluding the `-1` sentinel. It averages the channels and, when the
aggregate is outside 0..1, clamps the individual contributions before
recomputing it (`0x5a6580–0x5a6677`). The candidate chooser
`0x5a6210` scans the corresponding 0x5c-byte component records and compares
their channel averages through `0x591130`; `0x5a6880` evaluates candidates
against the target and retains the closer installed-component copy
(`0x5a6980–0x5a6a4d`). This identifies the scoring inputs and comparison, but
not every tie, ordering or exceptional-data behavior of that transient path.

The wheel surface index is supplied by the collision query, rather than a
fixed dyno setting. At `0x59cf0b–0x59cf5a`, the wheel update passes a pointer
for its surface result to `0x5e7e70`, a jump to `0x5e72e0`; it stores that
result at wheel `+0x114` at `0x59d01c`. The query returns the selected polygon's
signed byte `+0xb` (`0x5e774a` or the cached-polygon path `0x5e77ba`), or 1
if there is no collision data or no selected polygon (`0x5e7323`, `0x5e7868`).
The wheel update also forces 1 when any of the four globals tested at
`0x59cf65–0x59cf8c` is set. The query searches spatially indexed collision
records and caches selected polygons; `0x5e0c90` retrieves or creates a polygon,
and its constructor `0x5d7f10` copies record byte `+2` to polygon `+0xb`.
Thus choosing the surface requires the collision geometry and contact query;
the no-polygon fallback alone does not establish the dyno's actual surface.

The force-limit factors also have independent writers. The per-frame helper
`0x599170` writes the same unmodified global-gated argument to all four wheels'
`+0x184` (`0x5991b1–0x5991f3`), even when it applies an additional 0.4
multiplier to the engine's `+0x90`. The wheel constructor initializes
`+0x180`, `+0x184` and `+0x188` to 1 (`0x5a81e7–0x5a81ff`). Wheel `+0x164`
is subsequently computed from contact geometry and a supplied load at
`0x59d1b4–0x59d21b`, or cleared on the other branch. After the solver,
`0x5b0520` may call `0x5ac260` under the global conditions at
`0x5b0641–0x5b0670`; that helper writes both rear wheels' `+0x188` from a
curve and mode-selected multiplier (`0x5ac46e–0x5ac496`). These writes and
substep order are needed to reproduce the cap inputs; constructor defaults
alone are not a complete dyno model.
Wheel `+0x180` is refreshed for each wheel by `0x5a4d80`, including
`0x5990c0` and a nitrous-level factor (`0x5a5099–0x5a510e`), and can be
modified again by `0x5b6300` (`0x5b6415–0x5b64b8` and later branches).
The implementation-1 update calls those helpers in that order before its
substep work (`0x5b7338–0x5b733f`). The existing race drivetrain has its own
host grip and nitrous inputs; sharing it with the frontend requires matching
these per-frame inputs as well as the dyno controller and contact state.

The MAIN event's `0x5f4240(10)` is a queued manager message, not a direct
vehicle update: `0x5f4240` passes message code 8 and argument 10 to
`0x5f41e0`, which appends an entry at manager `+0xc` (`0x5f4240–0x5f424c`,
`0x5f41e0–0x5f4214`). The chart constructor separately queues code 8 with
argument 1 immediately before `0x56d340` (`0x557b19–0x557b32`). The queue
consumer dispatches each message through the table selected by the manager's
current state (`0x600fa0–0x600fe3`); code 8 is ignored by the observed
state-0 and state-1 handlers. These call sites therefore do not by themselves
establish the state in which either message is handled.
Following code 8 through the state jump tables identifies state 6 as the
observed handler: `0x606a1d` first passes the argument to `0x481210`.
Argument 10 takes `0x603de0`, which queues state-exit/entry messages for
state 0 and then code 9 (`0x606adc–0x606af2`, `0x603de0–0x603e15`).
Argument 1 instead requests the manager's saved state at `+0x24` through
`0x603630` (`0x606a2c–0x606a4f`). This is conditional on the manager
still being in state 6 at dispatch; the queue can contain intervening work.
The run initializer tears down and recreates the selected vehicle
implementation (`0x56d346–0x56d351`, `0x56d3e3–0x56d3e7`). Between those
calls it passes the shared vector at `0x86b390` to `0x592160`, which copies
it to vehicle subobject `+0x30..+0x38` and computes its magnitude at
`+0x3f0`; the initializer also copies that vector to `+0xe0..+0xe8`, clears
subobject `+0x400`, `+0x3ec` and four words at `+0x2f0`, and sets `+0x3f4`
to 1 (`0x56d381–0x56d3dd`). These are explicit reset inputs before the new
implementation is created; their indirect writers and runtime values remain
relevant when matching initial conditions.
The parent vehicle constructor clears both the `+0x95c` byte and `+0x4e4`
field (`0x6043fd`, `0x60441f`). The frame torque-factor selector can change
behavior if either is later changed, so their initial values narrow but do not
fix the factor for an entire run. The same constructor sets `+0x4d8` to 1
and clears `+0x4dc/+0x4e0` (`0x604409–0x604419`).
The `+0x80` reset slot has a concrete indirect call site: `0x420810` calls
that slot on its own object at `0x420826–0x42082a`; if its vtable is
`0x785428`, the call reaches `0x408c80` and sets the retained vehicle's
`+0x468` to 1. The routine `0x42abd0` can call `0x420810` at
`0x42adc4` or `0x42b254` after its own state checks. This identifies a
route to the reset without proving that this object and branch execute in
an ordinary dyno run.
An adjusted-base search finds further writers to that same parent field:
`0x40d800` takes its object's `+4` vehicle pointer, adds `0x40`, and stores
its argument at subobject `+0x428` (parent `+0x468`); `0x40d830` writes 1
there (`0x40d800–0x40d848`). The same vtable `0x785428` exposes those
methods at `+0x3c` and `+0x40`. Analogous setters `0x4048d0/0x4048f0`
use the same adjusted base. The preceding reset inventory based only on
literal `+0x468` stores was therefore incomplete; the actual object type,
dispatch and later values must be established at each call site.
At run start, `0x56d340` calls `0x5eba30(0)` before recreating the vehicle
implementation. Selector case 0 constructs the `0x5eb930` controller and
stores it at vehicle `+0x2c` (`0x5eba50–0x5eba8b`, `0x5ebb5e–0x5ebb66`).
Its vtable `0x7a5ca8` assigns `0x4048d0` and `0x4048f0` to slots `+0x3c`
and `+0x40`, respectively (`0x5eb953–0x5eb965`). Thus the adjusted-base
writers are present on the selected controller; this does not establish that
one of those virtual slots is invoked during a run.
The adjusted-base constructor path fixes the initial `+0x468` value: the
vehicle constructor passes parent `+0x40` to `0x5a93a0`
(`0x60428f–0x6042a1`), which calls `0x59f880`; that routine writes 1 at
subobject `+0x428` (`0x5a9411–0x5a9419`, `0x59f9cf–0x59f9d4`). The
vehicle reset at `0x5f52c0` calls the same routine on parent `+0x40`.
Subsequent controller or frame updates can still alter the value.
The `0x5f6740` update is gated by vehicle record `+4 == 1`, record byte
`+0x900 == 0`, global `0x89e7f8 != 0`, and `0x8900bc == 2`
(`0x5f6746–0x5f6771`). The latter is a count: `0x5f1670` appends an object
to the array at `0x8900b4` and increments it, while the corresponding teardown
decrements it (`0x5f1713–0x5f1725`, `0x5f1d99–0x5f1daa`). One producer of
`0x89e7f8` copies a byte returned by `0x5028f0` from the state object at
`0x83aab4` (`0x601e17–0x601e24`); other setup branches write it directly,
including a zero at `0x4fef8c`. Neither initial construction nor the count
alone proves whether the update executes during a particular run.
When that gated update runs, it constructs a four-point interpolator from
loaded chunk `0x34b00` payload `+0xa6c` (`0x5f67a2–0x5f67bb`); the chunk
loader installs the payload at `0x81cb60` (`0x408200–0x408214`). The
inspected GLOBALB contains pairs `(-600, 1.08)`, `(-250, 1.03)`,
`(-120, 1.015)` and `(-50, 1)`. The interpolator clamps outside its end
points and interpolates inside them (`0x576790–0x576849`). Its argument is
formed from fields on the current and selected other object and global
`0x88f2b0` (`0x5f6773–0x5f67da`); those live inputs and the gate determine
whether these data affect a dyno run.

Scalar slider drawing now converts both the configured editable limits and
full car bounds into the editor's normalized coordinates. It supplies those
separate intervals to `fe_dyno_slider_fill`, so a restricted editable range
is offset within the full track. Rows without both configured ranges retain
the existing fallback. The authored track position and non-scalar row
presentation remain separate questions.
Forward-gear slider geometry uses the configured gearbox's reciprocal speed
conversion: the full displayed interval is 1.1175681–111.75682, and the
editable ratio bounds are converted in reverse order. The current saved ratio
is likewise converted before positioning the tab. This applies when the
rule-1 gear setup is available; other gear rows retain the existing fallback.
Configured gear rows now also display the reloaded-byte speed in KM/H or MPH,
using the default conversion and one decimal place described above.
The `0x88f2b0` multiplier is initialized to 1 through an adjusted base:
startup passes `0x88f298` to `0x5e08b0`, which clears a block beginning at
object `+0x18` and then writes 1 there (`0x77e780–0x77e785`,
`0x5e08c7–0x5e08de`). The segmented scans show no direct absolute-address
store to `0x88f2b0`; writes through the object pointer or bulk operations
can still change it later.
That constructor immediately calls `0x5dec40`, which clears the block again
and restores object `+0x18` to 1 (`0x5e0905`, `0x5dec49–0x5dec57`). The
same reset routine is also called on the global object at `0x5dee16–0x5dee1b`.
The nitrous editor's vtable `0x79b7f4` calls `0x550840` at slot `+4` and
`0x54a190` at slot `+0x10`. `0x550840` reads ID 16's full bounds and current
value, then its editable bounds, and passes the current value and editable
bounds to the latter slot (`0x550854–0x5508bb`, `0x550945–0x55095d`,
`0x5509bd–0x550a22`, `0x550be2–0x550bff`). The initial full envelope for
ID 16 is 1–11 before descriptor expansion (`0x5acda4–0x5acdb2`). This
further identifies the single nitrous slider's inputs. The host now binds
the authored graph and draws a single slider when its NOS graph is available;
its drawn geometry and animation remain approximate.
The inspected `UI_PerformanceTuning_NOS.fng` in
`GLOBAL/InGamePerformanceTuning.bun` contains one slider background and one
tab, with authored positions `(10,176)` and `(-61,179)` and sizes `256x16`
and `16x16`. It also contains separate `Power` and `Duration` labels at
`(-155,165)` and `(172,165)` and graph elements. These are authored package
coordinates, not final positions after the runtime widget updates. The host
binds the authored grid and captions and draws the live graph and slider
itself; final runtime widget positioning and animation remain unverified.
A raw displacement scan found another parent `+0x468` writer missed by both
segmented scans: `0x41773e` stores through the controller's retained vehicle
pointer and also updates controller `+0x770`. The preceding routine uses
controller, vehicle and global state before that store
(`0x4172d0–0x41774f`). Vtables `0x785370` and `0x785518` both put this
routine at slot `+0x80`; selector cases 3 and 2 construct those controller
types (`0x5ebac3–0x5ebb0a`, `0x4260cf–0x4260db`,
`0x4299df–0x4299f4`). The shared controller routine `0x420810` dispatches
slot `+0x80`, but dyno initialization selects case 0, so a later controller
change is needed for this particular dispatch to reach `0x4172d0`.
Several raw `+0x91c` stores are participant-record writes, not established
aliases of vehicle `+0x95c`: `0x532588` and `0x54091f` use the result of
`0x5ed960`, which searches an array with `0x940`-byte stride
(`0x5ed920–0x5ed959`). `0x5fc130` copies fields including `+0x91c` between
records and is called for that same `0x940`-stride array at `0x60165f–0x601665`.
Their matching displacement alone therefore does not identify a vehicle-field
writer.
The nitrous widget's update `0x5312c0` also positions a graph marker from the
reloaded values: its x coordinate is origin x plus `315 * (ID16 / ID16 full
maximum)`, and y is origin y minus `198 * (ID17 / ID17 full maximum)`
(`0x5313ca–0x5313f8`; widths come from `0x7993a4/0x7993a8`). The builder
substitutes 1 for a zero maximum (`0x550a62–0x550a8d`), and the update
positions and sizes the connecting line and guide objects. These equations use
the converted getter results, not the live unrounded coupled values. They
narrow the graph binding needed for the hidden NOS package; final transformed
screen coordinates still depend on its parent placement.
A segmented executable scan also finds stores of 1 at `0x591ed0` and
`0x591f76` through the same apparent `+0x468` displacement. Both occur in
`0x591de0`, which lazily constructs a block beginning at its object
`+0x440` and returns that block (`0x591ded–0x591fab`). Its direct caller
`0x591fc0` uses the returned block in a coordinate calculation. The four
observed direct calls to `0x591fc0` pass a parent pointer advanced by `0x40`
(`0x402a6a–0x402a6d`, `0x402d80–0x402d85`,
`0x40e34e–0x40e355`, `0x42182b–0x42183d`), making these particular
stores parent `+0x4a8`, not parent `+0x468`. A displacement match alone
therefore does not connect them to the dyno factor. The segmented scan can
miss instructions across segment boundaries or after undecodable bytes.
The `0x44c155`, `0x44c1ce` and `0x44c1f0` displacement matches belong to
another allocation. Constructor `0x44bea0` installs vtable `0x787de8` and
uses its receiver for those stores (`0x44bebf–0x44bed5`,
`0x44c14f–0x44c155`, `0x44c1c1–0x44c1f0`). Both observed direct callers
allocate `0x470` bytes, invoke the constructor on that allocation, and put
its result in their owner's `+0x238` pointer (`0x5f2ac8–0x5f2b0c`,
`0x5f2e6b–0x5f2eaf`). These stores are thus relative to that separate
object, not direct writes to the owner's factor at `+0x468`.
Two direct `+0x95c` displacement matches likewise describe other objects.
`0x637840` constructs several subobjects and stores the address of its own
`+0xcf0` subobject at receiver `+0x95c` (`0x63785d–0x6378f9`); its
observed caller constructs it on a separately obtained allocation and links
that result into a list (`0x63aed0–0x63af20`). `0x63b850` initializes
`+0x95c` as one of several float fields (`0x63b8f9–0x63b916`); its observed
callers construct two separate `0xb80`-byte allocations and retain them at
owner `+0x4c` and `+0x50` (`0x4ead34–0x4ead97`). Neither establishes a
write to the vehicle byte at parent `+0x95c`.
The `0x5d1aec` store through `[object + 0x1c]` also targets a separate
allocation: `0x5d0f80` allocates `0x988` bytes and saves that pointer at
its receiver's `+0x1c` (`0x5d0f9f–0x5d0fec`), then initializes its fields
including the dword at allocation `+0x95c` (`0x5d1ad9–0x5d1aec`).
The `0x637470` byte store at `+0x91c` is the constructor initialization
for a participant-style record. At `0x5408d6–0x540903`, the caller constructs
one on its stack with `0x6373e0` and passes it to `0x601600`; the latter
copies it into the `0x940`-stride participant array described above. This
initialization therefore does not establish a write to the vehicle's
adjusted-base `+0x91c` alias.
The `0x4e028c`, `0x4e0301` and `0x511dd7` dword stores at `+0x91c` are
on wrappers using vtable `0x790eac`, rather than demonstrated writes to the
vehicle's byte. One branch explicitly allocates `0x940` bytes and constructs
an embedded tune object at wrapper `+0x20` before initializing the wrapper
fields (`0x4e02b0–0x4e0319`); `0x511db0` installs the same wrapper vtable
and writes its arguments to `+0x918`, `+0x91c` and `+0x920`
(`0x511db0–0x511df6`). The earlier wrapper branch also installs that vtable
and initializes the same fields (`0x4e025a–0x4e02a4`).
A segmented scan for the related `+0x4e4` gate finds `0x74e7fc`, which
stores `-1` in its first argument. One observed route to that store starts
at `0x5909e0`: it creates a wrapper with `0x740f40` and retains it at
receiver `+0xf8` (`0x5909e8–0x590a22`). Wrapper initialization calls
`0x74cf70`, which allocates and clears `0xd6c` bytes, and saves its result at
wrapper `+8` (`0x740e3d–0x740e5f`, `0x74cf8d–0x74cfa7`). The later call
at `0x590bf2` passes that wrapper to `0x740f90`, which passes its `+8`
pointer to `0x74e4f0` (`0x590be0–0x590bf2`, `0x740f90–0x740fd9`). Thus
on this observed route `0x74e7fc` writes within that separately allocated
object; this does not establish a write to the vehicle gate.
The other observed `+0x4e4` candidate, `0x74dba9`, writes through
`0x74db20`'s first argument (`0x74db20–0x74dba9`). One caller passes a
wrapper's `+8` pointer (`0x73f899–0x73f8a5`); `0x5908a0` passes its
`+0xf8` wrapper to that caller (`0x5908a3–0x5908ab`). Along the wrapper
construction path just described, that `+8` pointer is the separate
`0xd6c`-byte allocation. The individual call still depends on which wrapper
is supplied at runtime.
The `0x74f480` and `0x74f52a` dword stores at `+0x95c` occur in
`0x74e8e0`, whose receiver is its first argument (`0x74e8e0–0x74e8f6`).
The observed direct caller `0x740600` passes a wrapper's `+8` pointer
(`0x740600–0x740614`), which is the separate allocation on the construction
path above. Before clearing the field, that routine also calls it as a
function pointer (`0x74f45c–0x74f480`, `0x74f4fa–0x74f52a`); the offset
match alone does not establish a write to the vehicle byte.
Three further `+0x91c` stores use the global current-object pointer at
`0x8b7bb0`: `0x739774` decrements its dword and `0x73be55` and `0x73d57a`
restore a saved dword there. One selection path, `0x73b620`, sets that
global to `0x8b5710 + index * 0x928` for an enabled index from 0 to 3
(`0x73b631–0x73b664`); `0x738e7f` calls it while traversing the same
four-entry array. On that path the stores target a global array entry,
not the vehicle's adjusted-base byte. Other assignments to the global
pointer mean this observation alone does not classify every possible call.
The indexed store at `0x74c617` uses `receiver + 0x91c + 20 * index`:
`0x74c607–0x74c60a` adds five times the index in dwords to the receiver.
For example, `0x74dc00` calls it with index 4 (`0x74dc5f–0x74dc70`),
so that call writes receiver `+0x96c`. Its observed caller passes wrapper
`+8` (`0x73fe82–0x73fea9`), the separate allocation on the wrapper path
described above. Other calls supply their own receiver and index.
Another call at `0x74d485` uses index 0 and therefore does write receiver
`+0x91c`. Its caller `0x73e830` supplies wrapper `+8` as the first argument
(`0x73e817–0x73e830`), so the documented wrapper construction path again
places this particular store in the separate allocation.
The other calls to `0x74c5d0` found in the segmented disassembly use
nonzero indices: `0x74cb86` uses 2 or 4, `0x74d6e6` uses 1,
`0x74d98f` uses 3, `0x74dc70` uses 4, `0x74dd37` uses 1,
`0x74dd54` uses 6, and `0x74deec` uses 7. Their stores at `0x74c617`
therefore land at receiver `+0x930` or later, not receiver `+0x91c`.
The zero-index call at `0x74d485` remains relevant to receiver identity;
the segmented scan does not rule out calls missed at decoding boundaries.
The raw `+0x428` displacement inventory also includes two stores that do
not identify the vehicle factor. At `0x6d7237`, the destination is a fresh
`0x430`-byte allocation made in `0x6d71f0`, and the value stored is that
routine's receiver (`0x6d71f0–0x6d7237`). At `0x516979`, the destination
base was advanced from the receiver by `0x595c` before a five-iteration
copy loop, with a further `0x7f8` advance per iteration
(`0x516850–0x51685a`, `0x516920–0x516979`, `0x5169b5–0x5169bc`).
These specific stores therefore do not write receiver `+0x428`; other
adjusted bases and indirect or bulk stores still require examination.
A further global-object reset at `0x57a6bf–0x57a6c4` calls `0x5d9a60`,
which clears the block starting at object `+0x18` and then writes 1 at
that offset (`0x5d9a60–0x5d9a7e`). The common difference helper `0x5d5cd0`
reads that field for wrapped differences but does not write it
(`0x5d5cd0–0x5d5d02`). This classifies these observed paths without ruling
out other indirect writes.
The setup path can also change the global wrap distance from 1. When
`0x57a6e2` calls `0x5e6a40` with the global object, a successful lookup
passes it to `0x5e5bb0` (`0x5e6a40–0x5e6a64`). That routine resets the
block and initially writes 1 at object `+0x18`, but later calls `0x5e48b0`
with index 0 and stores its result through the retained object `+0x18`
pointer (`0x5e5bba–0x5e5bdc`, `0x5e5ed4–0x5e5eff`). The result depends on
selected route records and their setup (`0x5e48b0–0x5e4b68`); the reset
value alone therefore does not establish the live `0x88f2b0` value.
The caller selects the reset branch when global `0x89e7b0` is zero;
otherwise it looks up the value at `0x89e7a0` in the route table and passes
whether `0x89e7a4` equals 1 (`0x57a6b1–0x57a6e2`). Lookup `0x5d5390`
compares the requested value to the first word of each `0x110`-byte entry
(`0x5d5390–0x5d53c9`); child chunk `0x3414c` supplies that table and its
count (`0x5d9b80–0x5d9b98`). A failed lookup skips the route setup.
The dyno session setup calls `0x4ff160`, which writes mode 8, route ID
`0x1262`, and zero to `0x89e7a4` (`0x526970`,
`0x4ff160–0x4ff1b3`). If those fields survive until the route setup, it
selects the nonzero-mode branch and looks up `0x1262` with the second
argument clear; lookup success and intervening state changes still matter.
Route construction can fail before the wrap-distance assignment: a failed
`0x5d53d0` check branches to the zero return at `0x5e5f50`
(`0x5e5de9–0x5e5df0`). For a nonempty selected sequence, `0x5e48b0`
returns the last processed segment's `+0x84` value after calling
`0x5d52c0`; the latter computes that field from the supplied cumulative
value and a scaled segment value (`0x5e4b25–0x5e4b65`,
`0x5d52c9–0x5d52ed`). An empty sequence returns the initial zero.
The segment setup constructs a curve from its route points, then asks
`0x5778d0` to sample with 16 subdivisions (`0x5d50c8–0x5d5164`,
`0x5d5248–0x5d5256`). That routine evaluates consecutive points through
`0x570640` and accumulates their three-dimensional Euclidean distances
(`0x577962–0x577970`, `0x57799a–0x5779f9`, `0x43ce10–0x43ce40`).
The subsequent endpoint evaluations set the segment's `+0x6c` delta
(`0x5d525b–0x5d52a1`), which enters the cumulative computation above.
A byte scan of the installed `TRACKS/ROUTES*/Paths*.bin` files found 105
plausible `0x3414c` chunks across 113 files, with 105 distinct entry IDs;
none of those entries had ID 4706. The check required the chunk length to
be a positive multiple of 272 and contained in its file. This observation
is limited to the inspected installation and these files; it does not
establish which data the retail loader supplies in a dyno session.
At startup, `0x77e7a0` registers `0x5da490` and `0x5dee00` for container
`0x80034147`; the former forwards the chunk to `0x5d9a90` on the global
route object (`0x77e7a0–0x77e7b4`, `0x5da490–0x5da49f`). The setup
routine `0x57a650` containing the mode-dependent route lookup is reached
by the step-6 branch of `0x57f2d0` (`0x57f93c–0x57f947`). A failed
`0x5d5390` lookup returns from `0x5e6a40` before its route reset, so that
failure alone does not reset a previous wrap distance
(`0x5e6a40–0x5e6a54`).
The dyno session initializer also clears global `0x89e7f8` at `0x4ff16c`,
so immediately after that call the gate for the `0x5f6740` factor update
is false. The other documented writers and update timing still determine
whether it remains clear when a vehicle frame executes.
One later assignment to the factor gate is part of a state read: the
`0x601d90` bit reader fills a temporary byte, and `0x601da2` stores its
nonzero test via `0x5029f0` on object `0x83aab4`. For selector 12 the
setter uses object `+0x119`; otherwise it uses `+0x15 + 20*selector`
(`0x5029f0–0x502a0f`). On the `0x864fac != 0` branch, the subsequent
`0x5028f0` reads the corresponding slot before `0x601e24` copies it to
`0x89e7f8` (`0x601dd2–0x601e24`, `0x5028f0–0x502905`). Thus this path can
replace the dyno initializer's zero, depending on the serialized input and
whether the intervening calls alter the selected slot.
A separate handler can toggle that same selected byte: `0x4b3a10` handles
either event hash `0x9120409e` or `0xb5971bf1` by reading `0x5028f0`,
negating its Boolean value, and writing it with `0x5029f0`
(`0x4b3a10–0x4b3a3e`). It appears at slot `+4` of vtable `0x791410`,
which is installed at several constructor sites including `0x4b49c3`.
This establishes another source of the selected state byte, not by itself
the timing of a later copy to the vehicle factor gate.
Those two event hashes are the frontend Left and Right messages
(`src/ugui/ugui_core.h`), so either direction toggles the selected byte in
this handler. The constructor at `0x4b4982–0x4b49da` allocates the widget,
installs `0x791410`, and adds it to its owning screen.
The widget's display routine sets its label using hash `0x8b8e913a`
(`0x4b3a8a–0x4b3a96`), identified as `QR_OPT_CATCH_UP` in
`M7-RACE-RULES-INTEGRATION.md`. This ties the selected state byte to the
frontend Catch Up control; the separate gate-copy timing remains relevant.
`fe_dyno_catchup_factor` models the conditional `0x5f6740` update for
caller-supplied state, route length, positions and four table pairs. It
leaves the factor unchanged when any gate fails, and interpolates or clamps
when they pass. The helper does not obtain the selected vehicle, route data
or Catch Up state and is not connected to the live dyno timer. Its host
arithmetic approximates retail x87 intermediates.
The `+0x119` byte-store inventory includes unrelated destinations. The
`0x601ab4/0x601ad0` stores use the receiver of `0x601a60`; the observed
update calls pass `0x89cf48`, not the state object at `0x83aab4`
(`0x581333–0x581339`, `0x5813cf–0x5813d8`). The bit updates at
`0x6706ad/0x6706cb` use a separately allocated `0x130`-byte object
(`0x670667–0x67069b`). Matching the offset alone does not connect those
stores to the selected Catch Up byte.
`fe_dyno_vehicle_factor` models the subsequent selection of the regular or
`+0x4e4` override value and the global enable and vehicle-byte gates in
`0x5a4bfe–0x5a4c33` and `0x599170–0x5991ab`. It returns the base and
engine values for caller-supplied state; it does not read or update a live
vehicle.
An adjusted-base writer can also set the Catch Up gate: `0x5ed5f0` clears
its receiver and then stores 1 at receiver `+0x58` (`0x5ed5f0–0x5ed681`).
Several callers pass `0x89e7a0`, making that field `0x89e7f8`, including
`0x53fc23–0x53fc28`, `0x53fd35–0x53fd3a` and
`0x5791cb–0x5791de`. On the last path, the following `0x5ed6b0` also
passes receiver `+0x58` to the state transfer routine at `0x571640`
(`0x5791e3–0x5791e9`, `0x5ed850–0x5ed85c`). This identifies both reset and
serialized transfer paths in addition to the absolute-address stores; their
ordering relative to dyno setup remains necessary.
The merged frontend now has a bound NOS presentation, superseding the
older fallback-only description above. When `fe_dyno_nos_bind` finds the
required scene root and icon, the menu shows the authored fixed elements
and uses `dyno_draw_nos` for the graph, guides and single slider; otherwise
it retains the two-row editor fallback (`src/fe_dyno_nos_view.h`,
`src/fe_menu.c`). Final visual parity and runtime parent placement are not
established by that binding alone.
The vehicle `+0x3c` object used by `0x599194` has a concrete construction
path: `0x601110` allocates it, calls `0x5aec20`, and retains the result at
vehicle `+0x3c` (`0x6011c9–0x60120b`). Constructor `0x5aec20` calls
`0x5a9ce0`, whose base constructor `0x5a04f0` clears object byte `+0x18`
(`0x5aec41–0x5aec5f`, `0x5a9ce0–0x5a9cef`, `0x5a057c–0x5a0582`).
The resulting vtable `0x7a2470` exposes `0x5a0590` at slot `+0x80` and
`0x5929c0` at slot `+0x84`; those methods increment and decrement that byte,
respectively. This establishes its initial state and mutation methods, but
not which dispatches occur during a dyno run.
One route to the counter methods is pair setup and teardown. `0x5a0340`
retains its two object arguments at receiver `+0x238/+0x23c`
(`0x5a0374–0x5a0378`, `0x5a03e8–0x5a03ee`). `0x5a9b10` dispatches slot
`+0x80` on both retained objects, and `0x5ae470` dispatches slot `+0x84`
on both (`0x5a9b58–0x5a9b84`, `0x5ae470–0x5ae498`). If either retained
object has vtable `0x7a2470`, those calls change its byte counter. The pair
construction and actual dispatch still depend on the supplied objects and
runtime state.
A state-transfer path can supply those pair objects from the same registry
used by the vehicle's object constructor. For a nonnegative ID, `0x5a04f0`
stores its receiver in the pointer array at `0x86b298`
(`0x5a0513–0x5a052e`). The read branch at `0x5ae2e0` reads two signed
indices, fetches both array entries, and passes them to `0x5a0340` before
calling `0x5ae220` (`0x5ae30d–0x5ae3a8`). `0x5ae220` can then invoke
`0x5a9b10` when its transferred flag and state-byte conditions pass
(`0x5ae276–0x5ae2a4`). This links a concrete transfer path to the counter
dispatch, conditional on the IDs, successful allocation and state.
The transferred list is named `AllCollisionBodyWitnesses` at `0x7a244c`,
and each pair transfer uses `CollisionBodyWitness` at `0x7a2434`
(`0x5ae2f0–0x5ae2f9`, `0x5ae228–0x5ae230`). These names identify the
observed serialized structures; they do not prove a witness is present in
the dyno session.
A separate `+0x18` byte writer at `0x59e57f` belongs to method
`0x59e530`, which also reads the witness's retained pair and conditionally
updates object `+0x160`. That method occupies slot `+0x84` of a different
vtable, `0x7a2698`, installed by constructors including `0x5b19d0`.
The vehicle construction path above installs `0x7a2470`; a displacement
match does not establish that this alternate method runs on that object.
A full segmented scan for byte stores at displacement `+0x18` finds
other objects as well as the counter methods. For example, `0x56ecad`
writes 1 into a newly allocated object returned at `0x56ec8e`, which is
then stored in an indexed array (`0x56ec87–0x56eccc`). That store is not
itself a write through the vehicle `+0x3c` construction path. The scan is
an inventory of decoded displacement matches, not a proof against adjusted
bases, bulk operations or missed decoding boundaries.
The `0x4599c6`, `0x459a20` and `0x459a37` `+0x18` stores belong to
interpolator methods `0x459990` and `0x4599e0`. Observed calls use
embedded or stack receivers, for example owner `+0xc4` at `0x45efc2`,
owner `+0x70` at `0x46e3d2`, and a stack temporary at `0x46fc96`.
Those observed calls do not establish writes to the vehicle's collision
object, although other receivers would need their own classification.
The `0x46a127` `+0x18` store is in constructor `0x46a080`; one observed
caller constructs it on a newly allocated object and then installs vtable
`0x78bee0` (`0x481dd8–0x481df7`, `0x480bc0–0x480bc8`). The later
`0x46a2c3` write uses the receiver of `0x46a1f0`; callers such as
`0x46a710` forward their own receiver. These observations identify an
alternate object path without ruling out unexamined callers.
The `0x5030fc` byte store is in `0x5030e0`; its observed caller passes
an embedded object at owner `+0x156b0` (`0x53ed58–0x53ed77`). The
`0x54bfc2` store is in `0x54bf70`, called with the object pointer at
`0x8383a4` on the observed `0x5660c5–0x5660cc` path. These particular
receiver paths do not identify the constructed vehicle `+0x3c` object.
The `0x5701da` and `0x577935/0x577a41` byte stores at `+0x18` also
have an observed curve-object path: segment setup allocates and constructs
a curve, retains it at segment `+0xa8`, and passes it to `0x5701d0` and
`0x5778d0` (`0x5d50c8–0x5d510c`, `0x5d524d–0x5d5256`). These particular
calls address the segment curve, not the vehicle's collision-object byte.
The `0x60457c` dword store at displacement `+0x91c` is in the parent
vehicle constructor itself: it retains its receiver in `esi` at `0x604280`
and uses that same register at `0x60457c`. It therefore initializes parent
`+0x91c`, not the `+0x91c` alias reached from parent `+0x40` for the byte
at parent `+0x95c`.
At `0x4ee76d`, the byte store uses an embedded receiver obtained with
`lea edi, [esi+0x1f4]` (`0x4ee73d–0x4ee76d`). The `0x4fe46c` store is in
constructor `0x4fe450`; its observed caller constructs it on a newly
allocated object (`0x566074–0x566082`). Those specific writes do not by
themselves identify the vehicle collision object.
The `0x4cdd6c` byte store uses the receiver of `0x4cdd40`. Its observed
direct callers pass owner `+0x118` or `+0x1f4`
(`0x4d61a4–0x4d61aa`, `0x4e133e–0x4e1344`,
`0x4efc86–0x4efc8c`), so those calls write within embedded objects.
The `0x577a98` `+0x18` store has observed calls with receiver `0x865480`
(`0x57fab6–0x57fac5`, `0x57fad9–0x57faef`); on those calls it writes
absolute byte `0x865498`, not the vehicle collision-object byte.
The stores at `0x58103f`, `0x5819df` and `0x581a0f` occur in scheduler
methods `0x581020`, `0x5819c0` and `0x5819f0`. Their observed direct
callers pass the global receiver `0x865480`, so those calls clear its
byte `0x865498` (`0x526ba6–0x526bb4`, `0x603824–0x603829`,
`0x60384e–0x603853`, `0x6041ee–0x6041f3`).
Vehicle state transfer provides an indirect writer for parent `+0x95c`:
`0x5fb5f0` retains its receiver in `esi`, passes `esi+0x95c` to
`0x5716c0`, and also transfers neighboring byte `+0x95d`
(`0x5fb610`, `0x5fb765–0x5fb77c`). When the transfer object is in read
mode, `0x5716c0` delegates to `0x571640`, which calls `0x5715b0` to copy
data into the supplied address (`0x5716f2–0x5716fd`,
`0x571670–0x571685`, `0x5715b0–0x5715eb`). The observed manager transfer
`0x5ff890` calls `0x5fb5f0` on pointers from its array at `+0x1c`
(`0x5ff9aa–0x5ff9da`); `0x60a636` invokes that manager routine through
`0x890080`. This establishes a possible write path beyond direct displacement
stores, conditional on the supplied object, transfer mode and input data.
The caller of that manager transfer is `0x60a610`, which starts a named
`RaceCoordinator` section (`0x60a610–0x60a636`). One observed caller is
`0x57bfe0`: after matching `REPLAY_MANAGER_STATE`, it transfers the global
session object and then calls `0x60a610` (`0x57bfeb–0x57c05c`). This
connects the vehicle flag transfer to a replay-state path; it does not
establish that a normal dyno run reads such a state.
The same vehicle transfer can also restore both factor inputs. At
`0x5fb914–0x5fb917` it passes parent `+0x40` to `0x59f520`; the latter
passes subobject `+0x428` (parent `+0x468`) to `0x571770`
(`0x59f7a9–0x59f7b2`). Later, `0x5fbb74–0x5fbb7d` passes parent
`+0x4e4` to the same helper. In read mode `0x571770` delegates a four-byte
transfer through `0x571640` (`0x5717d6–0x5717e1`). Together with the
`+0x95c` byte path above, this shows that replay-state input can mutate all
three selector fields even where direct displacement scans did not reveal
a writer. Whether that read path runs in a particular dyno session remains
a separate timing question.
A candidate source for the manager's pointer array is `0x5f0d20`, which
walks a receiver-owned list and fills receiver `+0x1c` onward with entries
whose `+0x14` record has type 1, then type 2, then type 3
(`0x5f0d20–0x5f0db2`). The replay manager walk uses that same array layout,
but the call and receiver identity still need to be established for the
specific transfer invocation.
The replay read has a concrete entry: `0x57c1d0` sets transfer byte
`+0x41` to 1, calls `0x57bfe0`, then clears that byte
(`0x57c1d0–0x57c1eb`). Observed callers include the conditional restore at
`0x4c1166` and two paths that require a successful `0x578fd0` lookup
(`0x57d1aa–0x57d1b8`, `0x57d1d2–0x57d1e0`). If the named section,
manager entries and input bounds are satisfied, this is a read-mode path to
the three vehicle fields above. It remains conditional on replay state and
the selected objects.
The `+0x40` output-mode byte takes precedence in `0x5716c0` and
`0x571640`, so the read-mode conclusion additionally requires that byte to
be clear during the restore (`0x5716c0–0x5716f2`,
`0x571652–0x571685`).
A raw relative-branch search found calls missed by the segmented listing:
`0x6066b1–0x6066b7` and `0x606715–0x60671b` pass the manager at
`0x890080` to `0x5f0d20`. Thus that routine can populate the same manager
array later traversed by `0x5ff890`; the list contents and intervening
changes still determine which vehicles are transferred.
The same search found witness teardown through `0x5b2270`, which forwards
object `+0x64` to `0x5ae470`, and through the destructor path at
`0x5b22f5–0x5b22ff`. It also found `0x5b2784` calling `0x5af0e0`, whose
`0x5af112–0x5af11c` branch can call `0x5a9b10` when pair `+0x244` is
clear. These calls connect more runtime routes to the conditional byte
increment and decrement without proving that a dyno run takes them.
The manager list has a concrete vehicle construction path: `0x606480`
allocates `0x9e0` bytes, constructs a vehicle with `0x604260`, and links
the returned object into the list rooted at `0x890080`
(`0x6064cd–0x60652c`, `0x606578–0x60658c`). The surrounding setup invokes
`0x606480` before calling `0x5f0d20` on that manager
(`0x6065e0–0x6066b7`). This connects constructed vehicles to the array
population path; filtering, subsequent list changes and replay inputs still
determine which particular vehicle fields are read.
One higher-level replay-restore route checks `0x89e7ad` and calls
`0x57d190` only when it is nonzero (`0x60a89e–0x60a8b1`). That routine
first looks up `REPLAY_MANAGER_STATE` and invokes `0x57c1d0` only if found
(`0x57d1a3–0x57d1b8`). The separate lookup uses the name
`REPLAY_RACE_SNAPSHOT`; it is not evidence that the manager-state section
matched. Existing restore-enable paths are detailed in
`TUNING-PHYSICS.md`, and do not alone prove this route runs for a dyno.
The restore check is ordered after vehicle setup within `0x60a680`:
`0x60a774` calls `0x6065b0` to construct and index vehicles, and the same
routine reaches the `0x89e7ad` test at `0x60a89e` before the conditional
restore. The step-6 path calls `0x60a680` immediately after `0x57a650`
(`0x57f93c–0x57f952`). This gives a concrete ordering for that path, while
the restore flag, named record, transfer state and selected entries remain
runtime inputs.
A conditional startup chain connects dyno setup to that ordered restore
check. When `0x8654a4 != 3`, `0x526970` calls `0x581020`, which schedules
`0x580ee0` (`0x526b9b–0x526bb4`, `0x581020–0x581042`). The scheduled
function enters `0x57f210`, which starts the staged loader `0x57dc60`
(`0x580ee0–0x580ee5`, `0x57f2ad–0x57f2b3`). At loader step 5,
`0x57dc60` calls `0x57a580`, whose tail reaches `0x581580` and enters
`0x57f2d0` (`0x57ddd7–0x57dde5`, `0x57a63f–0x57a649`,
`0x581580–0x5815ac`). The latter's step 6 calls `0x60a680`, as above.
The scheduled callbacks must actually run and not be replaced or interrupted;
the chain does not by itself establish the restore flag or replay input.
The staged loader derives the track package from `0x5d3e40`'s record for
the current event ID (`0x57f226–0x57f23e`, `0x57dd46–0x57dd6b`).
`0x5d3e40` searches the loaded `0x34201` table by signed word at record
`+0x8a` with stride `0x128` (`0x5d3e40–0x5d3e79`,
`0x5d3eb0–0x5d3ed8`). In the inspected GLOBALB, ID 4706 is row 123,
named `(4706) Speedway Dyno Testing`, with `L4RG` at record `+0x40`.
The inspected installation contains `TRACKS/L4RG.BUN` and
`TRACKS/STREAML4RG.BUN`. This identifies the local package selection; it
does not show that either package supplies the missing route-catalog row.
At staged-loader step 3, retail formats `Tracks\\Routes%s\\Paths%d.bin`
from the track stem and event ID. For a nonzero mode it calls `0x57cac0`
on that path; if that test fails, it formats `PathsFreeRoam.bin` instead
(`0x57f3e7–0x57f4c8`). For the inspected 4706/L4RG record those names are
`TRACKS/ROUTESL4RG/Paths4706.bin` and `PathsFreeRoam.bin`. The first is
absent from the inspected filesystem; the latter is present and the
inspected file has no raw `0x3414c` chunk marker. The loader's runtime
resource resolution and later state transfers must still be accounted for
before concluding which catalog remains installed.
The registered `0x80034147` unload callback `0x5dee00` calls `0x5dec40`
(`0x5dee00–0x5dee1b`). In addition to resetting wrap distance, `0x5dec40`
clears object `+0x10/+0x14`, the catalog pointer and count used by
`0x5d5390` (`0x5dec6b–0x5dec81`, `0x5d5390–0x5d539f`). Thus, if that
unload runs and no subsequent loaded child `0x3414c` installs a catalog,
the route lookup fails rather than retaining the earlier catalog. Actual
resource ordering and mounted data remain necessary to apply this condition.
A raw little-endian search of the inspected executable for absolute address
`0x7fc0a0` found only the two instruction operands at `0x599170` and
`0x5a3380`; both are reads. This strengthens the direct-reference inventory
but does not exclude writes through an adjusted pointer, overlapping store or
bulk operation.
The `+0x40` indirect dispatch at `0x5f207b` uses the caller's `+0x238`
object (`0x5f2010–0x5f207b`). On the previously traced allocation path,
that pointer is the separate `0x470`-byte object with vtable `0x787de8`;
its slot `+0x40` contains `0x4440a0`, not the dyno controller's reset
method. The dispatch can of course use a different vtable if its receiver
has changed.
The inspected `TRACKS/ROUTESL4RG/PathsFreeRoam.bin` starts with container
`0x80034147` and contains raw child markers `0x3414a` and `0x3414d`; no
`0x34148`, `0x34149` or `0x3414c` marker was found in that file. If this
file is the resource actually loaded after the documented unload reset, the
local data therefore supplies no catalog row for the 4706 lookup. This is a
file observation and conditional inference, not proof of runtime resource
ordering or of data in another installation.
The replay manager orders collision-object and witness transfer: for each
manager vehicle, `0x5ff890` calls `0x5fb5f0`; in read mode that routine
reconstructs the vehicle's `+0x3c` object with `0x5aec20` and calls its
slot `+4` (`0x5fb91c–0x5fb970`). The constructed object initially has
counter zero as described above. After the vehicle loop, the read path calls
`0x5a9bc0` to remove existing witnesses and then calls `0x5ae2d0` to
transfer `AllCollisionBodyWitnesses` (`0x5ff9ef–0x5ffa0e`). The latter is
the registry-backed pair path described above, so transferred witnesses can
subsequently change the counter. This ordering is conditional on a successful
read and does not determine the contents of a replay record.
`0x5a0820` treats object `+0x18` as a signed bound while enumerating
witnesses: it walks the `0x86b490` list, counts entries whose `+0x244` is
nonzero and whose `+0x238` or `+0x23c` equals the receiver, then returns
the requested entry's `+0x244` (`0x5a082a–0x5a089f`). This connects the
increment/decrement byte to active witness enumeration. The `0x599170`
gate tests the byte for nonzero, so a replay-restored or later witness can
matter when the separate vehicle `+0x95c` byte is also nonzero.
The dyno-specific initializer `0x4ff160` clears the Catch Up gate and
several neighboring globals, but its complete body does not write restore
enable byte `0x89e7ad` (`0x4ff160–0x4ff1c9`). Therefore the conditional
restore check cannot be inferred false solely from that initializer; the
prior reset or replay-enable paths still determine the byte.
Vehicle reinitialization is not limited to initial construction. The
observed `0x420030` path iterates a subset of the `0x890080` manager's
`+0x1c` pointer array and calls `0x601110` on each selected vehicle
(`0x420030–0x42006a`, `0x4200a5–0x4200ab`). That routine destroys the old
`+0x3c` object and constructs a new one, so this path can reset the
collision counter as well. Its execution and selected entries remain
conditional.
That reinitialization is the next staged-loader step: `0x57f2d0` step 7
calls `0x420030` (`0x57fa07–0x57fa11`), after step 6's vehicle setup and
conditional restore. The array builder records the boundary after type-2
entries at manager `+0x18` and then appends type-3 entries
(`0x5f0d88–0x5f0db2`); `0x420030` iterates from that boundary to count
`+0x10` (`0x420030–0x42006a`). If the array and boundaries remain as built,
this step reinitializes the type-3 tail, not type-1 entries. Intervening
mutations and callback execution remain relevant.
A scan of decoded `+0x3c` stores includes `0x5a913b` and `0x5a9183`, but
both write within separate freshly allocated `0x60`-byte objects
(`0x5a9108–0x5a9152`, `0x5a9155–0x5a9198`). Their displacement does not
make either a writer of the vehicle's collision-object pointer.
The `0x45178e` `+0x3c` store occurs in constructor `0x451660`, after it
allocates and initializes a `0x90`-byte child (`0x451764–0x45178e`). One
observed caller first allocates a separate `0x60`-byte receiver and passes
it to that constructor (`0x5f220c–0x5f2258`). On that path the store is
within that separate receiver, not the vehicle object.
An address-taking scan finds another indirect `+0x91c` store at
`0x61ff7a`: `0x61ff40` advances its receiver by `0x91c` and can write
through that pointer (`0x61ff4a–0x61ff7a`). Its observed caller
`0x638190` passes its own receiver (`0x6381b3`, `0x638742–0x638748`);
two observed construction paths invoke it on separately allocated
`0x2ec0`-byte objects (`0x63a5b7–0x63a5de`, `0x63a69a–0x63a6bc`).
Those specific paths therefore do not identify the vehicle's adjusted-base
byte.
`0x5fb641` also takes the address of displacement `+0x91c` for state
transfer, but `esi` is the parent receiver retained at `0x5fb610`. That
particular transfer operates on parent `+0x91c`, while the separately
transferred byte at parent `+0x95c` is the selector flag.
The copy loop at `0x51691c` stores through an address formed from its
receiver `+0x54c + 0x434*i + 0x428`, and the later `0x516a32` store uses
receiver `+0x8138 + 0x438*i + 0x428`
(`0x5168b8–0x51691c`, `0x5169c2–0x516a46`). These indirect stores are
therefore not receiver `+0x428`. The earlier `0x51677c` and `0x516810`
address calculations read source fields for the opposite copy direction.
The `0x43008e`, `0x43010e` and `0x43017e` `+0x91c` address calculations
select a table within the pointer at `0x827ad4` and then only read it in
the inspected routines (`0x430070–0x4300e7`, `0x4300f0–0x430150`,
`0x430160–0x4301bd`). At `0x7396b9`, the address is an upper bound for a
copy within the current object at `0x8b7bb0`; on the documented array-entry
selection path that is a global record rather than the vehicle
(`0x7396a0–0x73971d`).
Other consumers show that parent `+0x95c` carries per-index bits, not only
an undifferentiated Boolean. `0x5f64e4–0x5f6511` examines four indices,
requiring the corresponding parent `+0x390+i` byte and bit `1<<i` in
`+0x95c`; `0x5f60d0–0x5f60f1` uses the same bit test while processing those
entries. The engine-factor path tests whether the entire byte is nonzero,
so any set bit can satisfy that part of its gate. The precise provenance of
each bit outside the replay-transfer path still requires tracing.
The nearby `0x5fba0f` address calculation passes parent `+0x914` to
`0x60bd10`, which treats it as a pointer slot and, in read mode, replaces
that slot from a table (`0x60bd10–0x60bd4d`). This observed indirect write
is to `+0x914`; it does not overlap the selector mask at `+0x95c`.
The adjacent byte `+0x95d` is cleared in the vehicle constructor and is
also transferred in the replay path (`0x604403`, `0x5fb773–0x5fb77c`).
The segmented direct-byte inventory finds no other store at that exact
displacement; reads at `0x5f60b5` and `0x5f64e4` gate the per-index mask
processing. Indirect, overlapping and missed-boundary writes remain possible.
A raw executable search for four-byte displacements `0x95d` and `0x91d`
found the previously noted constructor, reads and transfer address, plus
occurrences inside branch encodings at `0x602c1c`, `0x659855` and
`0x659895`. These matches do not add a byte store. This search does not
exclude computed pointers, overlapping or bulk writes.
A normal update path also reaches witness processing: `0x581407` calls
manager update `0x609ce0`, which calls `0x5ffa50` at `0x60a05b`. Its
witness loop calls `0x5b2610` (`0x5ffb90–0x5ffba4`); that routine calls
`0x5af0e0` at `0x5b2784`, and the latter can create the pair state through
`0x5a9b10` when pair `+0x244` is clear (`0x5af105–0x5af11c`). The resulting
slot dispatch can increment the body counter as described above. Actual
witness candidates, manager-update scheduling and body identity determine
whether this happens during a dyno run.
A bounded scan for a base adjustment of `+0x900`, `+0x910`, `+0x918`,
`+0x920` or `+0x940` followed within 40 decoded instructions by a store
at the corresponding offset to parent `+0x95c` found no match. This narrow
pattern check does not track register copies, other adjustments, indirect
calls or decoding gaps; the replay transfer above is a confirmed indirect
writer outside that pattern.
For implementation `0x5b6fc0`, the four parent `+0x390+i` bytes in those
mask consumers are copied from geometry clamp flags; their update path is
traced in `DRIFT-SCORING-TRACE.md` at `0x5a2e45–0x5a2e65` and
`0x5a3795–0x5a37df`. This connects the mask test to those four computed
flags without identifying what sets each mask bit.
A raw displacement match at `0x606656` is a read of participant-record
`+0x91c`, not a vehicle-byte write. The preceding loop advances through
records from `0x89e810` in `0x940`-byte strides; the byte gates use of
that record's following position fields when calling the vehicle constructor
(`0x6065e0–0x60669c`). This further separates participant data from the
vehicle's adjusted-base mask alias.
Two decoded bulk clears do not reach receiver `+0x95c`: `0x5f6ea2`
clears `0x200` dwords starting at receiver `+4`, and `0x5fe00f` clears
`0x89` dwords starting at receiver `+0x24` (`0x5f6e93–0x5f6ea2`,
`0x5fdf82–0x5fdf84`, `0x5fe008–0x5fe00f`). Other bulk operations and
receiver adjustments are not excluded by those bounds.
A bulk-copy path involving the factor runs at `0x60ab20`: it allocates a
separate `0x490`-byte object, constructs it with `0x5a93a0`, and copies
`0x124` dwords from a retained object's `+0x40` into that allocation
(`0x60aade–0x60ab20`). The copied range includes source subobject `+0x428`,
but on this path the bulk destination is the new allocation; the copy does
not itself write the source vehicle's factor.
For this call, `0x6399d0` supplies a one-element category array containing
9. The selector clears that category, copies the installed-component state,
and treats an absolute error strictly below the executable's `0.05f`
constant as sufficient (`0x5a68e0–0x5a6948`). For a finite target in
0..1, its grade limit is at most 3 and is computed from the integer
conversion of `target * 3 + 0.5`, plus 1 (`0x5a68bc–0x5a68d1`,
`0x5a694d–0x5a6962`). It makes three candidate passes per grade, starting
again from the current installed state between passes, and installs the
preceding grade before advancing when needed (`0x5a6a8d–0x5a6ad8`).
A candidate replaces the saved best only for a strictly smaller absolute
error, so an equal-error candidate keeps the earlier best
(`0x5a69ee–0x5a6a54`). These observations assume ordered finite values;
exceptional floating-point values require separate treatment.

The candidate helper counts non-`-1.0f` values in record `+0x30` through
`+0x3c`, but then sums the first *count* entries and divides by that count
(`0x591130–0x5911b1`). Thus its behavior for gaps differs from simply
averaging all non-sentinel entries, and a zero count reaches floating-point
division by zero. The inspected normal table's ordering and the selector's
prerequisite, exclusion and pass interactions still need to be accounted for
before using this as an implementation rule.

The recalculation can also be followed by a save-state copy: when the
optional car argument to `0x5213d0` or `0x521340` is null, it selects the
manager's car at `+0x940`, recalculates it, and calls `0x503950` on the
manager's `+0x2c` object plus `0x18` (`0x52134b–0x521353`,
`0x52139e–0x5213c4`, `0x5213d5–0x5213dc`, `0x521405–0x521423`).
That routine copies the car's `0x94`-byte component block into its output
at `+0x2b4` (`0x5039ae–0x5039bf`). For example, the paths at
`0x55ca2f–0x55ca37` and `0x55ca64–0x55ca6c` pass a null car argument;
`0x562578–0x562583` passes an explicit car instead. This establishes the
copy on the first two paths, but not when the destination is later written
to persistent storage or how restoration treats it.

In the inspected GLOBALB component-package chunks, category 9 has four
records per grade in order: `56,59,62,65`, `57,60,63,66`, and
`58,61,64,67`. Their four channel values are respectively
`(0.166,0,-1,-1)` or `(0,0.166,-1,-1)` for grade 1,
`(0.33,0,-1,-1)` or `(0,0.33,-1,-1)` for grade 2, and
`(0.5,0,-1,-1)` or `(0,0.5,-1,-1)` for grade 3. Thus there are no
sentinel gaps in these category-9 records and all four records within each
grade have the same `0x591130` score. The two inspected copies of these
records agree; different data or runtime changes are not covered.

The category values read by `0x6399d0` are cached in the component block:
`0x599600` loads the indexed dword and multiplies it by `1/3`
(`0x599600–0x59960d`). The fraction helper writes the recomputed fraction
multiplied by 3 back to that dword (`0x5a681b–0x5a6827`). By contrast,
`0x5a6320` changes installed bytes and does not itself refresh those
cached dwords (`0x5a6320–0x5a63fa`). On the direct `0x5213d0` path the
component install is followed immediately by the `0x639ce0` recalculation,
so its aero target reads the cache as it stands at that point
(`0x5213e2–0x521400`). This can differ from recomputing the target from
the newly changed installed bytes; the actual cache history must be traced
before substituting a freshly computed host fraction.

The `0x503950` copy includes those ten cached dwords at the start of the
`0x94`-byte block, not only the installed bytes at block `+0x50`.
The restore path copies the entire block back before calling `0x639ce0`
with first argument zero (`0x50391d–0x503936`). This identifies how that
state can cross the copy boundary; subsequent recomputation and the host's
separate save representation still determine observable behavior.

The later descriptor refresh in `0x639ce0` follows the selector: for a
valid descriptor it reaches `0x5b4dc0`, which passes its component block at
`+0x2e0` into `0x5ac4f0` (`0x639cf1–0x639d0b`,
`0x5b5038–0x5b5043`, `0x5b4de2–0x5b4dfc`). That helper clears the ten
cached dwords before invoking the category calculations
(`0x5ac533–0x5ac54b`). On this route the target reads the pre-refresh
cache and the following descriptor work then starts rebuilding it. Exact
cache values still depend on the earlier state and category calculations.

There is a second conditional selector call inside that later refresh:
when its third argument is nonzero and `0x7fc290` is zero, `0x5ac4f0`
recomputes the target from the now-rebuilt cache at offsets `+0x20`,
`+0x14` and `+0`, clamps it, and calls `0x5a6880` for category 9
(`0x5ac5d7–0x5ac652`). The inspected image initializes `0x7fc290` to 1,
so that particular call is skipped while the initial value holds. This is
a separate possible ordering if the flag changes.

For finite scores, `0x5a6210` retains the first equal-scoring record it
encounters: one direction replaces the current candidate only when the new
score is larger, and the other only when it is smaller
(`0x5a627e–0x5a62c6`). The caller starts its three passes in those two
directions and alternates the direction during the third pass
(`0x5a6994–0x5a69bb`, `0x5a6a56–0x5a6a7d`). With the inspected
category-9 data, equal scores make package order relevant; installation,
exclusions and the stop tolerance still govern the resulting sequence.

The full linear disassembly contains only the two literal reads of
`0x7fc290` at `0x639a92` and `0x5ac5df`. No direct literal write appears
in that scan; adjusted-base or runtime writes remain possible.

`0x500100` returns the first matching category-and-grade record, or null
when it finds none (`0x500100–0x500145`). The selector's candidate helper
immediately reads the returned record's count without a null check
(`0x5a6252–0x5a6266`), so its normal candidate walk assumes that the
requested grade exists. This is separate from the host catalogue's handling
of missing packages and should not be inferred from normal retail data.

In the inspected image, the override at `0x7fbed8` and the comparison
constant are both `100.0f`. For an ordered unequal override, that state
feeds the override into the accumulator; when equal it feeds node `+0x440`
(`0x56e7b3–0x56e7e6`). For ordinary finite values, `0x56d440` returns zero
when update state is 2 and node `+0x434` is not 4; otherwise it divides
by the float at `[node +0x20] +0x1f8` minus `200.0f` and clamps to 0..1
(`0x56d440–0x56d49e`). Zero denominators and exceptional values require
the floating-point behavior to be considered separately.
The linear disassembly's literal references to `0x7fbed8` are reads; this
does not exclude writes through an adjusted base or runtime patching.

A full-linear-disassembly scan for explicit writes at displacement
`+0x440` finds `0x5f529f`, `0x5f52a9`, and `0x5f6d8f` among its
candidates, plus unrelated or stack candidates. `0x5f50a0` computes a
value from node `+0x430`, node `+0x540`, globals and the table near
`0x8021dc`, then writes node `+0x434` and `+0x440` (or the global
override) (`0x5f50a0–0x5f52a9`); its two direct calls occur at
`0x408c27` and `0x59f4c9`. Separately, `0x5f6d50` can copy
`[node +0x968] +0x58` into node `+0x440` when its type and pointer checks
pass (`0x5f6d50–0x5f6d8f`). This narrows the ordinary average input but
does not prove all writers, table histories, or the update cadence.

In the inspected executable, the table used by `0x5f50a0` contains
thresholds approximately `25.38, 40.89, 56.47, 72.06, 80, 89.51` at
`0x802208–0x80221c`, paired output endpoints near `0x8021d4–0x802200`,
and limits `1.0` and `50.0` at `0x802224` and `0x802220`. The routine
first chooses between global `0x8900fc` and node `+0x430`, limits its
change against node `+0x540`, and stores the result there
(`0x5f50a0–0x5f512d`). These file-backed values explain the lookup inputs;
the callers' object histories and dynamic data still determine the result.

The `+0x968` pointer used by `0x5f6d50` is cleared during node setup,
then conditionally filled by `0x4690e0` when `0x7faaa8` is nonzero
(`0x6046fe–0x604718`). For the type-1 path with data byte `+0x900`
clear, `0x4690e0` selects manager `+0xac` and invokes its slot `+0x10`
with the node (`0x4690e0–0x469151`). The manager installed at `0x82b884`
is constructed by `0x4585a0`, which initially zeros its pointer array
starting at `+0xa8` (`0x485a15–0x485a2e`, `0x45861d–0x458632`). Node
destruction calls `0x469160` and clears `+0x968` when nonnull
(`0x5f45d0–0x5f45e4`). Later registration, the selected table and the
object's `+0x58` value still need tracing.

In the descriptor refresh, the callers rebuilding cached categories 0 and 8
supply one output channel to `0x5a6580`, while the category-5 caller supplies
three (`0x5a6b50–0x5a6b60`, `0x5a6fa0–0x5a6fb3`,
`0x5a7360–0x5a7370`). `0x5a61a0` traverses every component in each
selected package, checks the installed byte and adds non-sentinel channel
values (`0x5a61a0–0x5a6209`). These are the inputs to a refresh; they do
not guarantee the pre-refresh cache at the earlier selector call equals a
fresh calculation from the new component flags.

The node's engine pointer at `+0x20` is initialized to zero during node
construction, then `0x601110` assigns it from `0x5b5350`
(`0x604440–0x604443`, `0x60469b–0x6046aa`,
`0x601144–0x60115a`). On that route the helper receives node-data `+0x20`,
may refresh the descriptor if its byte `+4` is `0xff`, and returns its
`+0x30` address (`0x5b5350–0x5b5370`). Thus the denominator's `+0x1f8`
field is node-data `+0x248` on this constructed route. The subsequent
`0x639ce0` call can refresh that descriptor (`0x60116c–0x601185`); other
pointer writers, data lifetimes and table inputs still require tracing.

During the descriptor refresh, `0x5ac4f0` copies `0xac` dwords from the
selected car record into the engine destination, then invokes
`0x5a71c0` (`0x5ac503–0x5ac50c`, `0x5ac5c5–0x5ac5c9`). That helper
recomputes category 7, and for rounded category levels 1 through 3 adds the
selected `0x40`-stride record's `+8` value to engine `+0x1f8`
(`0x5a71c0–0x5a725f`). Consequently the base car field alone is not enough
to establish the active denominator; the category state and selected record
also contribute.

On the `0x5b4dc0 → 0x5ac4f0` refresh route, the source begins at selected
`0x890`-byte car record `+0x110`, so the initial engine `+0x1f8` comes
from record `+0x308` before upgrade adjustments
(`0x5b4dd1–0x5b4dfc`, `0x5ac503–0x5ac50c`). The record base comes from
`0x8a1ccc` and the descriptor's first dword selects its index; this trace
still relies on the selected index and loaded table being valid.

The full disassembly contains other explicit `+0x1f8` stores. For example,
`0x5b15f2` writes through an object just returned by `0x5a7f30`, using
source `+0xb8` (`0x5b15b6–0x5b15f2`); `0x5b5ddf` writes through another
freshly allocated `0x5a7f30` result, using source `+8`
(`0x5b5d5f–0x5b5d7d`, `0x5b5dc9–0x5b5ddf`). These are different pointer
provenance from the node-data descriptor route above. The scan also contains
unrelated structures, adjusted bases are unclassified, and the fresh-object
observations alone do not rule out later aliasing.

For category level `L` in 1..3, the adjustment read at `0x5a7256` is
car-record offset `0x568 + 0x40*(L-1)`. The existing host reader uses the
same base maximum at `0x308` and adjustment offsets in
`stage1_car_read_upgraded`; `tools/drive_stage1_test.c` exercises the
maximum-RPM change. The host applies finite and range checks to these data,
so this correspondence does not establish parity for malformed records.

On one node-creation route, `0x6065b0` walks the configuration records at
`0x89e810` in `0x940`-byte steps, bounded by `0x89e814`, and selects a
record whose leading byte and participant index match
(`0x6065e0–0x606613`). It passes that record in `edx` to `0x606480`,
which refreshes its car object at record `+0x10`, then passes the record as
the first argument to node constructor `0x604260`
(`0x6064a1–0x6064be`, `0x6064f3–0x606509`,
`0x606519–0x606523`). The constructor retains that pointer at node `+0x14`
(`0x6042dc–0x604309`). This connects the engine descriptor to a selected
configuration record on that route; the configured record contents and
other construction paths still require their own provenance.

When initialization reaches the enabled manager setup, `0x4853c0` creates
the manager's `+0xac` object with table `0x78a3b0` and calls its `+4`
slot with 1 and 2 (`0x485687–0x4856d5`); that slot stores those arguments
at object `+0xc` and `+0x14` (`0x463ad0`). The table's `+0x10` slot is
`0x463cc0`. It walks the list at manager-object `+0x10`, calls each entry's
slot `+0x2c`, and compares the result with the node's configuration pointer
at `+0x14`. It accepts an entry only if that value matches and entry
`+0x30` is null, calls the entry's slot `+0x0c` with the node, and returns
the entry (`0x463cc0–0x463d01`). Therefore the pointer later read at node
`+0x968` is a selected list entry, not simply the manager object. The list
population, concrete entry tables and their `+0x58` writers remain to trace.

For this manager's table, slot `+8` is `0x476a80`. It walks the current
configuration records and, for each record with type 1 and byte `+0x900`
clear, obtains an entry from `0x476990` and invokes its slot `+0x28` with
that record (`0x476a80–0x476ad8`). `0x476990` searches a registry rooted
at `0x82bec4`, invokes the chosen descriptor's factory, links the returned
object under manager `+0x10`, and increments the count (`0x476990–0x476a77`).
On the file-backed registrations at `0x47fb80–0x47fc02`, descriptor
`0x7ecb68` has manager type 1 and factory `0x483ec0`. That factory allocates
`0x100` bytes and constructs table `0x78bf88`; its base constructor clears
entry `+0x58` (`0x483ec0–0x483ef8`, `0x481720–0x481751`,
`0x479660–0x4796ba`). Registry mutation, the virtual binding and later
updates still need tracing before the runtime value can be inferred.

For table `0x78bf88`, slot `+0x28` is `0x4593b0`, which stores the supplied
configuration pointer at entry `+0x74` (`0x4593b0–0x4593ba`); slot `+0x2c`
is `0x4796f0`, which returns that field. On this factory path the earlier
list lookup therefore compares the configuration pointer assigned when the
entry was created with the node's retained configuration pointer. This
identifies the matching key, but not the evolution of entry `+0x58`.
The same table's slot `+0x0c` is `0x464ba0`, which stores the supplied node
at entry `+0x30`; the lookup tests that field before binding it. This ties
the returned entry's lifecycle to that node on the traced path.

One full-scan candidate for a floating-point store at `+0x58` is
`0x46f9bf`. It stores through the pointer at receiver `+0x68`, after
interpolating between fields `+0x78` and `+0x7c` of receiver `+0x74` using
a value at receiver `+0xc4` (`0x46f99a–0x46f9bf`). Its receiver comes from
the `0x46f1b0` constructor on one factory path (`0x47bfd0–0x47c008`),
but the provenance of its `+0x68` pointer requires a binding path. The
component's table `0x789f70` has `0x45c550` at slot `+0x1c`. Given an
argument whose `+0x14` is 1, 2 or 3, that method stores the argument at
component `+0x68` and `+0x44` (`0x45c550–0x45c58d`). An entry created by
`0x476990` for the manager at `+0xac` receives manager type 1 at entry
`+0x14` (`0x476a2e–0x476a3a`, `0x463ad0`). If that entry is passed to this
binding method, `0x46f9bf` writes its `+0x58`. The factory registry and
the intervening virtual calls still need to establish whether that binding
and subsequent update occur on the particular node route.

The component registry at `0x82c6a4` includes descriptor `0x7ed2c4`
(`0x47fa1f–0x47fa29`), whose file-backed type is 1, component ID is 5,
and factory is `0x47bfd0`. The dependency resolver `0x47f710` requests
components through `0x476f80`; when a component is missing, that helper
uses the `0x82c6a4` registry via `0x476890`, then calls the new object's
slot `+0x1c` with its parent entry (`0x47f723–0x47f750`,
`0x476fa0–0x476fb4`, `0x476890–0x476975`). For example, dependency method
`0x45cb40` returns ID 5 for its first argument. These edges establish how
the entry could be bound to the `0x46f1b0` component; the selected
dependencies and registry precedence for this particular entry remain to
be demonstrated.

There is a concrete dependency chain in the file-backed registrations.
The manager passes mask `0x5fff` to entry initialization
(`0x476aae–0x476acf`); `0x483740` first creates its masked root objects
and then resolves their dependencies (`0x483740–0x483751`,
`0x47f660–0x47f6c1`). Bit 2 is set. Descriptor `0x7ed3a8`, registered in
the root registry `0x82bebc`, has type 1, ID 2 and factory `0x47ca70`;
that factory constructs table `0x78ac10` (`0x47f87b–0x47f885`,
`0x47ca70–0x47caa8`, `0x472480–0x4724c2`). Its slot `+0x0c` is
`0x45eae0`, which returns dependency 5 for index 2 after 3 and 8
(`0x45eae0–0x45eb05`). If these allocations and registry selections succeed,
the resolver can therefore create and bind the component described above.

The bound entry's table `0x78bf88` has update slot `+0x14` at
`0x479610`. When entry `+0x30` is nonnull, that method calls `0x464c10`,
which walks its dependency list and invokes each member's update slot
`+0x14` (`0x479610–0x479626`, `0x464c3b–0x464c58`). The `0x789f70`
component's update reaches `0x46f7d0` through a virtual `+0x24` call
(`0x47c150–0x47c171`), which leads to the `+0x58` store above. Calls
before the dependency update and dynamic registry/list changes still affect
whether that store runs and what it writes at a specific frame.

The smoothing object at component `+0xb8` is constructed with two slots
(`0x46f213–0x46f225`). `0x576970` replaces a ring sample, updates its sum
and stores the average at object `+0x0c` (`0x576970–0x5769c1`), which is
component `+0xc4`. The value fed to it can come from the bound entry's
`+0x48` or a dependency's `+0x154`, with additional state-dependent
adjustments (`0x46f7d0–0x46f981`). This explains the two-sample stage
before the `+0x58` interpolation, distinct from the dyno's later average.

Another dependency closes one source route for entry `+0x48`. Component
ID 5's slot `+0x0c` method `0x45c670` requests IDs 3, 4, 0 and 8. The
registered type-1 ID-0 descriptor `0x7ed2f4` selects factory `0x470a00`,
whose `0x45d210` constructor installs table `0x78a008`
(`0x47fa3d–0x47fa47`, `0x470a00–0x470a38`, `0x45d210–0x45d269`). Its
binding method `0x45d4f0` stores a type-1 parent at component `+0x68` and
stores the component at parent `+0x40` (`0x45d4f0–0x45d524`). On its
ordinary update branch, `0x484c50` follows parent `+0x30` to the node,
selects the override or node `+0x440`, maps it using component `+0x78`
and `+0x7c`, and writes the result at parent `+0x48`
(`0x484de2–0x484e35`). Initialization obtains those bounds from engine
descriptor `+0x1f0` and `+0x1f8` (`0x45d370–0x45d3ad`). This is a
feedback path from node RPM through the entry, not proof that every update
uses it: the update has an alternate branch, and the smoother has other
input choices.

After dependency creation, `0x47f710` calls `0x464a10`, which rebuilds
the dependency list in ascending order of `(component +0x4c >> 4) & 0x7f`
(`0x47f79b–0x47f7a7`, `0x464a2f–0x464abe`). The factory encodes the
component ID in those low seven bits (`0x476951–0x476970`). Subject to the
list remaining intact, ID 0 therefore precedes ID 5 when `0x464c10` walks
it. On the ordinary branches above, the ID-0 write to entry `+0x48` can
precede the ID-5 read in the same dependency update. This ordering does not
eliminate the earlier virtual call in `0x479610`, the alternate branches, or
the separate timing of the node's `0x5f6d50` copy.

The ID-5 component's dependency binding table maps ID 0 to its own
`+0x74` (`0x46f3e0–0x46f415`, table `0x46f43c`). On the ordinary ID-0
update, entry `+0x48` is `(selected_rpm - idle) / (maximum - idle)`
scaled by `0x78c194` and offset by `0x784550`
(`0x484de2–0x484e35`). The later ID-5 store subtracts `0x784550` from
its two-sample average, multiplies by `0x78a290` and the bound ID-0
component's `maximum - idle`, then adds `idle` (`0x46f99a–0x46f9bf`).
The smoother does not always take entry `+0x48`, and zero denominators or
non-finite inputs need the original floating-point behavior considered
separately. The branch and timing conditions therefore remain material.

For the dyno state machine, `0x56e6e0` dispatches states 1 through 4 at
`0x56e722`, `0x56e798`, `0x56e814` and `0x56e860`, respectively
(`0x56e70e–0x56e71b`, table `0x56e8d8`). State 2 feeds the 20-sample
accumulator; after its completion test it sets state 3
(`0x56e7b3–0x56e80b`). State 3 performs the deceleration condition and
sets state 4 when that test succeeds (`0x56e814–0x56e857`). State 4 calls
`0x56e680` with 1; that route calls `0x5f6d50` and resets the state to 0
(`0x56e860–0x56e864`, `0x56e680–0x56e6c3`). The separate front-end call
at `0x54a946` passes 0 and sets state 3 instead. Therefore this copy of
entry `+0x58` is on the state-4 completion route; it is not shown as a
per-frame source for the state-2 accumulator.

The two other ID-5 inputs are active state machines, rather than constant
fallbacks. The registered type-1 ID-3 descriptor `0x7ed2b4` uses factory
`0x46f170`, constructor `0x45c490`, and table `0x789f4c`; its update slot
`+0x14` is `0x483130` (`0x47fa5b–0x47fa65`, `0x46f170–0x46f1a8`,
`0x45c490–0x45c498`). Its initialization at `0x45c3d0` clears `+0x78`,
and `0x483130` compares values reached through component `+0x6c` before
calling `0x46ec70` or `0x46ee60` and then `0x482d50`. For example,
`0x46ec70` can set `+0x78` to 1 and initialize the `+0xdc` and `+0x154`
inputs; the later dispatch can set `+0x78` to other states
(`0x48314d–0x483193`, `0x46ec77–0x46ee26`, `0x482db6–0x482ed0`).

Type-1 ID 4 similarly uses descriptor `0x7ed2d4`, factory `0x46ffa0`,
constructor `0x45c9c0`, table `0x789fb8`, and update slot `0x4831a0`.
Its initializer `0x45cb10` clears `+0xc8`; its update reacts to parent
`+0x4c` transitions and can call `0x45cb70` or `0x45cc30`, which set
`+0xc8` to 1 or 2 and initialize the interpolation containing `+0x88`
(`0x4831bb–0x48323c`, `0x45cb70–0x45cbb2`, `0x45cc30–0x45cc8a`).
In dependency order ID 0 can update parent `+0x4c` before ID 4 examines
it, and IDs 3 and 4 can update their state before ID 5 selects its input.
The exact branch depends on these state transitions and their inputs, so
the initial zeros do not establish the value throughout a dyno run.
