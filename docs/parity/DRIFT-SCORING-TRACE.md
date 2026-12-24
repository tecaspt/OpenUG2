# Retail drift scoring trace (incomplete)

This is a static trace, not live-validated retail parity. `rr_drift_step` now
uses the traced row-0 arithmetic through an explicit input structure, but the
legacy host arguments cannot express several inputs below. In particular, a boolean
collision cannot reproduce the retail collision timing/severity paths; the
four wheel-surface values, traffic proximity, and bonus-zone state also remain
approximate or unavailable. The player class is calculated at initialization as described
below; opponents still use a class-0 fallback.
The edge-zone producer and its contribution to the total still need identification.
Do not treat the numbers below as a complete equation or the existing host tests
as evidence of retail parity.

## Inputs and HUD anchors

PC executable: `speed2.nocd12.exe`, SHA-256
`f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`.
Addresses are image VAs for this executable. `InGameDrift.bun` SHA-256
`49b6710009a1725001c42ac9b608ce5e4d91a98ad12438623cc57fe8ee287587`.
`GLOBALB.BUN` SHA-256
`07e1c37a2e5ba4b3e6a17b257e653409c31d5f0b3f9df3464aec36adbbced9d0`.

`HUD_Drift.fng` contains `SP_Drift_Point` (`0x39972fa3`, sample `+9999`),
`SP_DRIFT_TOTAL` (`0x39dfbebd`), `drift_multiplier_text` (`0xe5d37182`),
`SpeedTrap_Speed_DATA` (`0x6a4beef0`, sample `88888`) and
`NextSpeeed_Trap_Indicator` (`0x9a2d54c6`, sample `GAIN X2 WITH`). The last
is a next-tier indicator, not necessarily the current drift points. The EXE
contains none of these five hashes as literal little-endian words: the
constructor at `0x4f7cc9`, `0x4f7db1`, `0x4f7e65`, `0x4f7e9f`, and
`0x4f7edc` passes string addresses to the case-insensitive hash at `0x505450`.

At `0x4c86f3–0x4c87a3`, the HUD follows race `+0x1d8`: its `+0x20` is the
next-tier number and `+0x1c` is displayed with `X%d`; the indicator uses
`+0x1c + 1`. The writer reads the points object through `[[race+0x1d8]+0]`.
At `0x4c85fe` the value at points `+0x44` is formatted, and at `0x4c86b9`
points `+0x2c` is formatted for the total. The precise role of every HUD
field and every points subobject still needs checking against live behavior.

`0x5f7a48–0x5f7b53` constructs and updates the `+0x1d8` object, calling
`0x56ed40`. At `0x56ed5f–0x56edd9`, that routine calls input producers and
forms a product of the values returned by `0x56c940`, `0x56ca80`, `0x56e030`,
`0x56e0a0`, and object `+0x38`, with factor at `0x79dae4` (1.0). It sends
this value to the points object via `0x56eab0` at `0x56ee4b–0x56ee70`.
`0x56c740` combines the points object's input, multiplier, elapsed time,
existing points and row configuration. `0x56e920–0x56eaa2` handles its
updates and state transitions; `0x56d620–0x56d64c` adds the converted current
value to the banked field. This is the scoring path, not merely presentation.

Useful independently checkable observations:

- `0x56c940–0x56ca78` obtains an absolute angle via `0x59fa10`, applies a
  5-degree check (`0x79daf4`, radians conversion `0x784244`), selects a
  threshold from tables at `0x79da50`/`0x79da60`, and computes a term from
  `([vehicle+0x430] / 8.33333397)^2 * abs(angle)` on its scoring branch.
  This corrects the earlier reversed stack-slot interpretation: the squared
  quantity is speed and the angle is in radians. The
  selected table entry depends on `0x5b5330` and another state condition;
  the previous state and a directional-state timer also gate the branch. Units and
  the mapping of all car classes need independent verification.
- `0x56cb50–0x56ccc6` changes multiplier with speed thresholds, a 1.5 s
  hysteresis timer (`0x79db08`), and points thresholds at `0x79da88`:
  `[350,1400,4200,11200]`, `[300,1200,3600,9600]`,
  `[250,1000,3000,8000]`, `[200,800,2400,6400]`. These are selected by an
  index obtained from the vehicle, not one universal 1000-point interval.
  The initial next threshold is set at `0x56d7f9–0x56d81a`.
- `0x56ca80–0x56cb47` counts four per-wheel fields and uses vehicle speed and
  a value returned by `0x5b5930`; a single grounded flag is insufficient to
  recover its input. `0x56e0a0–0x56e1c3` adds a nearby-vehicle term from
  distance and speed, using data at `0x7fa70c–0x7fa720`; `0x56e030–0x56e08f`
  also uses another participant's position. These are not proven edge-zone
  calculations.
- `GLOBALB.BUN` chunk `0x34a07` begins at file offset `0x76e200`; aligned rows
  start at `0x76e210`, 0x30 bytes each. The object construction at
  `0x56ebe0–0x56ed02` selects rows by mode. Row 0 has floats at offsets
  `+8=0.1`, `+0xc=0.3`, `+0x10=50`, `+0x14=0`, `+0x18=5`,
  `+0x1c=0`, `+0x20=0.5`, `+0x24=0.5`, `+0x28=120`.
  `0x56e971–0x56e9b9` compares elapsed time with row `+0xc`, but the state
  and activation rules matter: it is not justified to replace the host's
  entire bank policy with an unconditional 0.3 seconds.
- `0x56dca0–0x56dd4e` consults collision-related state; `0x56eddb–0x56ee48`
  compares it against 0.2 and 5.0 and may call `0x56d5c0`. The connection
  between contact production, severity, this cancellation, and bonus zones is
  not fully resolved. Immediate loss on every contact is not established.

## Address ranges examined

Ranges below are disassembly windows, including adjacent functions and any
unaligned leading bytes; endings are exclusive. A prior broad linear disassembly was used for reference searches only,
not manually reviewed in full. The retained `build/scratch/drift-full-dis.txt`
stops at `0x41146f`; it is not suitable for whole-executable searches. The
separate `build/scratch/gear-exe-dis.txt` covers the code section and is used
for the follow-up searches below, with candidates checked using `dis.py`. Raw byte searches covered the complete EXE. Data inspection at
`0x800d40–0x800dd0` found a string-pointer table including `DRIFT_HOT_SPOT`;
no direct code reference to that individual entry was identified, so this
does not establish a zone scoring producer.

| Range | Finding / why not the scorer |
| --- | --- |
| `0x4f6000–0x4f9000` | HUD construction and nearby UI. `0x4f6d70–0x4f6ed0` and `0x4f7c50–0x4f7fb0` resolve object names; `0x4f8060–0x4f8490` initializes formatting. No point accumulation. Unaligned `0x4f7b50–0x4f7c70` did not decode usefully. |
| `0x4c85a0–0x4c8900` | HUD formatting and presentation; reads the scoring state, does not accumulate it. |
| `0x505450–0x5054d0` | Case-insensitive string hash and adjacent helpers, not scoring. |
| `0x58a390–0x58a480`, `0x58a800–0x58aa00` | Tier-related text/configuration and unrelated event/participant handling; not the accumulator. |
| `0x569d50–0x569e50` | Mostly unaligned bytes and adjacent setup; no established scorer. |
| `0x56dfc0–0x56e0c0` | Reset, participant eligibility and proximity helper. `0x56e030` contributes an input, but is not the points accumulator. |
| `0x56e0a0–0x56e400` | Proximity input producer, followed by unrelated matrix/vehicle calculations; not the accumulator. |
| `0x56c400–0x56c7f0`, `0x56c7d0–0x56c8f0` | Chunk registration, points configuration, per-update arithmetic at `0x56c740`, and banked-total aggregation. The arithmetic is part of the scoring path. |
| `0x56c8f0–0x56ce10` | Initialization, angle/speed input, wheel factor, multiplier, and score state helpers; input calculation and multiplier are part of the scorer. |
| `0x56cdf0–0x56d060`, `0x56d050–0x56d150` | Collision/auxiliary object initialization and helpers; not the main accumulator. |
| `0x56d500–0x56d720`, `0x56d710–0x56d7a0` | Score state transitions, cancellation, banking, and end-of-race processing; parts of the scoring path. |
| `0x56d7a0–0x56e0a0` | Initialization, table setup, participant ranking and collision helper. `0x56dca0` is an input to the scorer, not the accumulation body. |
| `0x56e890–0x56eab0` | Adjacent vehicle updates then points state/update and banking at `0x56e920`; scoring path. |
| `0x56eab0–0x56ed40` | Points input/activation, row-object construction and dispatch; scoring path setup, not the drift equation itself. |
| `0x56ed40–0x56f540` | Main drift input product and score dispatch at `0x56ed40–0x56eed9`; following functions handle separate bonuses and vehicle conditions. |
| `0x56f4c0–0x56f5c0`, `0x56f560–0x56f670`, `0x56f620–0x56f7d0` | Separate bonus/vehicle and contact-state checks; not the primary drift accumulator. |
| `0x56f850–0x56f960`, `0x56f8d0–0x56f9d0`, `0x56f900–0x56f9b0` | Separate bonus and collision-timer checks, including unaligned starts; not the primary accumulator. |
| `0x591d90–0x591e90`, `0x59fa10–0x59fac0` | Angular measurement helpers; provide an input, not points. |
| `0x5b5330–0x5b53a0` | Vehicle property byte getter used for table selection; not scoring. |
| `0x5f7880–0x5f7ad0`, `0x5f7ad6–0x5f7be6` | Race state initialization/ownership and the call into `0x56ed40`; not the accumulation body. |
| `0x6074f0–0x6075d0`, `0x608040–0x608150` | Participant lifecycle and cleanup references to an unrelated `+0x1d8` layout; not scoring. |

Next: identify the edge-zone producer and contact event timestamps/severity,
trace the selected row and vehicle class through a live drift, verify the
points-state scheduler and its rounding, and compare the host inputs and
address-cited vectors with a live drift.

## Port details and remaining uncertainty

`src/race_rules.h` exposes wheel count, vehicle class, angular state, nearby
vehicle distances, the other participant, the points multiplier, and object
`+0x38` separately. The legacy caller supplies neutral proximity, zone and
wall inputs and a neutral wheel factor; it now runs the traced
multiplier controller and accepts a separately calculated class. The edge-zone factor and wall cancellation
are distinct provisional inputs. No ordinary collision boolean is interpreted
as an immediate cancellation. The port uses row 0 and a per-call scheduler
approximation; retail clock quantization and ordering require live validation.

At `0x56ca12` the angle must exceed 5 degrees and speed must exceed the
selected threshold. The four binary32 speed thresholds at `0x79da50` are
13.8888893, 12.5, 11.1111116, 8.33333397; at `0x79da60` they are
11.1111116, 9.72222233, 8.33333397, 6.94444466. The high table is used
when points state is nonzero or when the signed angular values have opposite
signs and the auxiliary magnitude exceeds 0.1. `0x56e030` returns one when
the other participant is absent, or eligible and less than 30 metres away.
`0x56e0a0` adds each nearby vehicle's clamped distance and speed contribution
only in points state zero.

Further wall trace: `0x56dca0` checks a timestamp at contact object `+0x2c`,
uses a 0.5-second window, reads `+0x30`, and latches when `+0x34 == 3` or
`+0x38` is set. `0x56eddb` uses that latch and a value above 0.2 for the
cancellation path. The writes that establish the timestamp, type and value are traced in the
follow-up below; they do not justify mapping host collision booleans directly
to the cancellation input.

## Follow-up: multiplier, class and collision producer

`0x56d7d0` caches the signed byte returned by `0x5b5330` in drift `+0xc`.
The lazy calculation at `0x5b4dc0–0x5b4ef4` integrates a positive difference
between sampled engine output and a speed-dependent resistance term in steps
of the float at `0x7a1a80`, then compares the result strictly above 500, 401,
273 and 0 (`0x7a1a84`) to select classes 0, 1, 2 and 3. A special vehicle
flag forces class 3. The integral is calculated before optional mode-specific
post-class tuning. The player adapter now calculates a class from the source
curve, gearing/resistance inputs and special-vehicle flag, with the qualifications
described below. The legacy adapter defaults to class 0 when its caller supplies
no class. Independent class selection from an already calculated integral is
implemented and tested.

`0x56ed80` calls `0x56cb50` before submitting the returned multiplier to the
points object. That controller uses the class-specific threshold rows above,
strict score comparisons, speed thresholds 8.333334, 11.111112, 13.888889,
16.666668 m/s, a 1.388889 m/s margin and a 1.5 s decrement cooldown. The
controller now runs in the host adapter using its available speed, current
points and provisional class. It uses elapsed `dt` rather than the retail
integer clock. The regular static update order is traced below; the host
combined scheduler and live execution order still need validation. An explicit positive multiplier remains available to
callers that already supply one.

Collision dispatch `0x5a98e0–0x5a9951` resolves up to two vehicle participants
and calls `0x56fb20` on each participant's race `+0x1dc` contact object. The
callback filters the collision event, including event `+0x60 >= 3` and age
at most 0.1 seconds; other participant/vehicle-state filters at
`0x56fb66–0x56fba2` also apply. It writes clock to contact `+0x2c`, event
`+0x60` to `+0x30`, type 3 for the non-pair branch or type 0 for the pair
branch, and sets `+0x38` when a pair participant has type 3. The pair branch
also sends a separate row-16 award through `0x56ed10`. The `0x56dca0` latch
consumes this record once while age is strictly below 0.5 seconds; the main
drift routine cancels for a latched magnitude strictly greater than 0.2 and
resets the speed multiplier. Values over 5 also clear three contact flags.
A separate guarded route `0x6009f5–0x6009fe` calls `0x56dfa0` through
race `+0x1d8`; `0x56dfa0` resets the multiplier, cancels an active or starting
row 0 and resets that row’s multiplier. Its callers at `0x601324` and `0x6034aa`
are filtered by vehicle and mode state; the triggering event has not been
identified as an ordinary wall collision. The filtered record and latch are
host primitives, and wall hits now feed them; see "Wall hits" below.

The collision event's magnitude has a further producer: `0x5a9430` initializes
event `+0x50..+0x58` and `+0x60` to zero and stamps `+0x08` from the clock at
`0x5a94ea`. For each call, `0x5a9620–0x5a967c` adds its second vector argument
componentwise to `+0x50..+0x58` and adds that vector's Euclidean length to
`+0x60`. Thus the callback's magnitude is a sum of vector lengths over the
event lifetime, not a single contact value or the length of the accumulated
vector. The direct caller at `0x5af77a` passes a negated three-component vector
prepared at `0x5af74a–0x5af773`. `rr_drift_collision_accumulate` implements
this event accumulation for callers with equivalent vectors.

### Wall hits

The vector is the contact solver's impulse (`0x5af0e0`), in tonne metres per
second, so the event magnitude is momentum exchanged:

- A new touch gives `max((1 + e) * closing / (1/m + 0.4 * lever^2 / Iz), 0.3 * m)`.
  The lower bound is applied at `0x5af4a7-0x5af4e4`.
- Mass counts as at least 1.85 t (`0x593a00`); the inertia factor 0.4 is the
  ordinary vehicle state (`0x593a40`). Restitution against a near-vertical wall
  is 0.1 * 0.5 (`0x5a0c90`) and friction 0.3 * 0.3 (`0x5a0be0`).
- An event is taken when its magnitude reaches 3 within 0.1 s of its creation, and
  closes 0.3 s after its last touch. The record is consumed once per 0.5 s; severity
  above 0.2 cancels. Banked points stay and the multiplier returns to one.
- A hit between two cars counts only when one of them is a traffic car
  (`0x56fbc0-0x56fbf8`). Two racers touching never cancels.

Port: `rr_drift_wall_*` and `rr_drift_traffic_hit` in `src/race_rules.h`, for the
player and the opponents. [inferred] The contact point is the leading box corner,
or the middle of a flat side; yaw inertia comes from the body box; the lower bound
applies to new touches only. For traffic hits the momentum is the player's mass
times its change of velocity in the host's own car contact. `make
race-drift-rules-test` covers the thresholds, timing and both sources.

The scoring object dispatcher at `0x56ed10` selects a configured row by index;
`0x56eab0` either starts a timed row or, for an immediate row, computes and
banks its award through `0x56d620`. The timed scheduler is `0x56fe64–0x56fec6`.
The separate producer at `0x56f960–0x56f9a4` queries spatial type 11, marks
its returned object's `+0x1a` once, and submits row 20 with input 1; row 20 has
an immediate 200-point base. The row is labelled SHORTCUT in the language
tables; its region type has not independently been named. Its mode mask is `0x49`,
so treating this as the requested drift producer would be speculative. The
row-0 drift product has no established edge-zone factor; the exposed factor
remains provisional. To finish the edge trace, identify the drift-enabled row
and its caller or show that the type-11 query can feed it, then establish how
its independently banked points are aggregated with row 0. No live retail
capture was available to resolve these identities or verify callback order.

## Follow-up: type-11 region state

The spatial lookup at `0x5d9bf0` indexes the manager's region ranges at
`+0x440 + type*4` and `+0x444 + type*4`, then tests the point against the
region's bounds and polygon (`0x43d410`, `0x43d890`). Type 11 therefore uses
`+0x46c..+0x470`. The manager routine `0x5decb0`, called at `0x5ff99f` as
part of a larger state transfer, iterates exactly this range using each
region's signed `+0x42` stride and passes its `+0x1a` word to `0x571710`.
The latter transfers two bytes in either direction according to the stream
mode (`0x571550`, `0x5715b0`); this supports persistence of the marker in
that state-transfer path, but does not identify the region's gameplay name.
The producer at `0x56f960` sets the marker *before* checking whether its
row-20 object exists and is enabled, so an unavailable row can still consume
the region. Its caller `0x56ff30` invokes it in a sequence of bonus checks,
subject to the outer state gate at `0x56ff33–0x56ff49`. This trace does not
establish that type 11 is the drift edge-zone producer or that it is enabled in
drift mode. Further work is in progress on the region data and row selection.

The range index is built at `0x5d56b1–0x5d5707` from records sorted by the
32-bit type at `+0`, with the signed size at `+0x42`. An offline scan of the
113 local `TRACKS/ROUTES*/Paths*.bin` files with a `0x3414a` chunk found two
sets of type-11 records: 52 files contain none, and 61 contain the same four
100-byte records, byte for byte. For example, `PathsFreeRoam.bin` stores them
at `0x4e24`, `0x4e88`, `0x4eec`, and `0x4f50`; `Paths4001.bin` stores the
same records at `0xd054`, `0xd0b8`, `0xd11c`, and `0xd180`. Their bounding
boxes (`+0x20`) are respectively `(-1578.23,500.28)–(-1563.54,534.43)`,
`(-1060.11,663.90)–(-1026.93,723.74)`,
`(-1432.44,206.57)–(-1409.04,232.95)`, and
`(-1243.46,756.03)–(-1214.05,802.03)`. These shared world regions provide no
evidence for a per-drift-track edge-zone factor; their exact purpose and which
modes activate row 20 still require tracing.

## Follow-up: score row labels

The row hashes are keys in the installed `LANGUAGES/English.bin` and
`LANGUAGES/Labels.bin` tables. Row 0 is `STYLE_DRIFT`, row 1 is
`STYLE_CHAINED_DRIFT`, row 2 is `STYLE_BONUS_ZONE`, and row 3 is
`STYLE_WALL_IMPACT`; rows 8–14 are labelled drift milestones. Row 20 is
`STYLE_SHORTCUT`. No matching label was found for row 4 in either table.
Thus row 2 is a concrete bonus-zone candidate, and row 20's label supports
the shortcut interpretation of its type-11 producer. The labels do not
identify row 2's input producer, zone geometry, or its relationship to row 0.

## Follow-up: region row selection and score aggregation

The row masks resolve one part of that uncertainty. In the cited GLOBALB
chunk, row 0 has mask `0x04` at `+7`, while row 20 has mask `0x49`.
The constructor at `0x56ec10–0x56ec85` gives precedence to either the byte
at `0x89e7d9` or the word at `0x890104` and selects mask `0x04` when either
is nonzero. Those same conditions select the drift scoring object at
`0x5f7ad6–0x5f7b26`. Thus, for that drift selection, row 20 is not allocated
by this constructor: `0x49 & 0x04` is zero. This conclusion does not depend
on identifying the type-11 regions by name, and does not exclude a different
producer or configuration in other builds. The rows whose masks include
`0x04` are 0–4 and 8–14; these are the candidates for a separately configured
drift award in this table.

The common total routine at `0x56c7d0–0x56c898`, when asked to refresh,
iterates all 39 row slots. For each existing row whose `+0x10` and `+0x18`
bytes are nonzero, it converts row `+0x2c` through `0x75bed4` and adds the
result to the aggregate at `+0x9c`. Accordingly, enabled immediate-row
awards can contribute to the same aggregate as row 0; row 20 cannot do so
under the drift mask above. The conversion helper at `0x75bed4–0x75bf48`
converts toward zero, correcting the x87 integer result when necessary; the
caller uses its low 32 bits as a signed integer. Banking at
`0x56d624–0x56d642` uses the same conversion before adding to the row total.
This identifies the conversion for ordinary finite scores; overflow and
non-finite behavior have not been established for the host. The edge-zone
producer remains under investigation.

## Follow-up: row-0 object factor

The drift object's `+0x38` is initialized by `0x56d7d0`, called at
`0x5f7b2c` after construction. At `0x56d81d–0x56d845`, it is 1.0 unless
the participant's `+0x14` object has type 2 at `+4`. For type 2 it reads
the float indexed by global `0x89e7f4` at `0x79dae8`: indices 0, 1, and 2
give 1.0, 1.25, and 1.5. The next float at `0x79daf4` is also used as the
5-degree threshold, so the trace does not establish a fourth table entry.
The value is selected at initialization rather than computed from position on
each update; this path does not identify an edge-zone producer.

The setting is initialized to zero in one drift setup at `0x4ff070–0x4ff0a7`.
Other setup paths copy a per-event byte into the same global, for example
`0x5267c8–0x5267e6` and `0x601e29–0x601e3b` (the latter calls the byte getter
`0x502730`). Its full provenance and participant type names remain to be
traced. `rr_drift_object_factor` exposes the established entries for callers
that already know those two inputs; it rejects unestablished indices. The
legacy adapter retains its neutral default.

## Follow-up: difficulty setting provenance

The event-setting getter `0x502730` reads byte `+0x102` when the selected
index is 12, otherwise byte `+0x12 + index*20`. Its matching setter
`0x502990` writes the same locations. A whole-image disassembly search for
byte stores at `+0x102` and `+0x12` found the setter's stores at `0x50299b`
and `0x5029ab`; this search alone cannot exclude overlapping wider writes or
bulk copies. The setter has direct calls at `0x4b399a` and `0x601dbf`.
The first cycles values 0–2 on left/right input; the display at
`0x4b39cb–0x4b3a03` maps them to the Easy, Medium and Hard string hashes
identified in `docs/cleanroom-settings/SPEC.md` §5.7. The second receives a
32-bit value transferred by `0x581d90` before the getter's result is copied
to `0x89e7f4` at `0x601e29–0x601e3b`. Thus this setting is a difficulty
selection, although other global writers and the participant type still need
tracing before wiring it into the host adapter.

The scoring initialization gate at `0x5f7a1a–0x5f7a48` normally admits
participant type 1 when its `+0x900` byte is zero; it admits type 2 only
when global `0x802228` is nonzero. This is a separate condition from the
factor selection at `0x56d822` and is not by itself enough to identify either
participant type or map the host player to one of them.

One update path now establishes a concrete ordering: `0x6016a0` calls the
contact/bonus update `0x56ff30` at `0x6016f3`, the points scheduler
`0x56fd10` at `0x601709`, and the drift input producer `0x5f7a00` at
`0x601722`. The latter calls `0x56ed40` at `0x5f7b53`. Consequently this
path schedules existing row input before submitting the current drift input.
Other callers of `0x5f7a00`, clock quantization, and the host's combined
scheduler still need examination; this observation does not establish a
universal frame order.

The object containing the type and `+0x900` flag is initialized by
`0x6373e0`: it stores its second argument at `+4` (`0x637415`) and clears
`+0x900` (`0x63743d`). For example, setup `0x526020–0x52602a` passes type 1,
and setup `0x5263fb–0x526408` passes type 2; both register the constructed
record through `0x601600`. The setup at `0x5264a0` iterates the registered
records at stride `0x940`, groups types 1 and 2, and assigns their `+3`
bytes sequentially. This traces a writer and callers for the type field but
does not yet identify their semantic names or show that every setup uses the
same relationship to the host's player.

## Follow-up: score submission callers

A search of the retained code-section disassembly for direct calls to
`0x56eab0` and `0x56ed10`, followed by checks of the decoded callers, narrows
the bonus-row search. `0x56ed40` submits row 0 directly. The other direct
`0x56eab0` callers obtain rows 17–22, 25, 27 and 33–38 from fixed array
offsets; `0x56f825–0x56f844` instead uses a local table containing row
indices 32, 31, 30, 29 and 28. The five direct `0x56ed10` calls pass indices
23, 24, 16, 26 and 15. These observations distinguish those producers from
rows 1–4 and 8–14, which are enabled by the drift mask in the cited table.
They do not prove that the latter rows cannot receive input: indirect calls,
direct writes to row state, and other executable paths require separate
investigation. No edge-zone behavior is inferred from this search alone.

A code-section search for stores at `+0x1a` also found the region manager
reset at `0x5d59c0–0x5d59fe`: it walks the complete region buffer using
each record's signed `+0x42` size and clears the word at `+0x1a`. The
initialization routine at `0x5ff490` calls this reset at `0x5ff64d`; its
direct caller at `0x60a733` invokes that routine on a newly allocated object.
Thus type-11 markers are reset in this initialization path as well as being
transferred by the previously traced state stream. This does not establish
when every possible race transition invokes the path.

## Follow-up: participant record propagation

A whole-code-section search for instructions addressing `+0x900`, followed by
inspection of the byte stores, found the clear at `0x5f0d0e`, the constructor
clear at `0x63743d`, and the copy at `0x5fc167`. The copy routine also copies
record type `+4`; `0x601665` uses it when registering a record, and
`0x5fc26f` uses it while compacting the registered array after a removal.
Registration at `0x601600–0x601690` separately counts nonzero-`+0x900`
records by type, while only type-1 records with this byte zero are considered
for its two slots at manager `+0x68`. The later removal path decrements the
corresponding count. This explains propagation of the flag through these
paths, but the offset search cannot rule out stores through an adjusted base,
wide writes or bulk copies.

The caller at `0x5324bd–0x5324f2` constructs and registers one type-1 record,
then calls `0x5260b0`, which constructs type-2 records from the supplied
structure. This establishes that these types coexist in that setup; it does
not alone establish their player/AI identities. The setup at `0x526720`
copies the event difficulty byte to `0x89e7f4` before calling `0x525ed0` to
construct type-1 records. Additional writes to the difficulty global occur in
other setup paths, so the value must still be traced for each host entry path.

A further setup path at `0x5322e0` copies `0x83ac30` to `0x89e7f4`
(`0x532306–0x53230b`) before setting the drift-selection byte when its
input's `+0x34` is not 2 and its `+0xf` is 5 (`0x5323ba–0x5323d4`).
The direct writer found for `0x83ac30`, `0x49af20–0x49af4e`, cycles 0–2
on the two input hashes; `0x49af70–0x49afc7` displays the same Easy, Medium,
and Hard hashes documented in `docs/cleanroom-settings/SPEC.md` §5.7. Thus
this particular drift-selection path also takes its factor index from a
difficulty control. The search for direct references does not exclude
indirect or bulk writes to the global, and the factor still depends on the
participant type at construction.

## Follow-up: collision-event ownership

The collision pair owns the accumulated event at `+0x244`. In
`0x5af105–0x5af12a`, the solver loads the pair through its own `+0x14`;
if that pointer is null it calls `0x5a9b10` and then reloads it. The latter
allocates and initializes the event with `0x5a9430`, stores it at pair
`+0x244`, and passes it to both pair participants through virtual slot
`+0x80` (`0x5a9b25–0x5a9b84`). Subsequent solver calls for the same pair
reuse the pointer and accumulate into the same event. Pair creation also
initializes `+0x244` to zero at `0x5a03f4`; the clear at `0x5ae4be` follows
slot `+0x84` calls on both participants, event cleanup at `0x5a9570`, and
pool release. Pair destruction calls that cleanup when the pointer is
nonzero (`0x5b22f5–0x5b2304`). The virtual forwarding thunk at `0x5b2270`
provides another route to the same cleanup.

These observations bound the event lifetime to the owning pair's retained
pointer, rather than one solver invocation. They do not establish the full
pair lifetime, the meanings of the participant virtual slots, or equivalence
between the accumulated solver vector and the host's wall impulse. Searches
for direct `+0x244` stores also return unrelated object layouts, and cannot
exclude adjusted-base writes or bulk operations.

The event has two clock fields: `+0x08` is stamped on creation, while
`+0x0c` is stamped on creation and refreshed on each accumulation at
`0x5a967f–0x5a9684`. After solver processing, the loop at
`0x5ffd3c–0x5ffd6c` calls `0x592bd0` for each event and invokes the cleanup
thunk when it returns zero. For ordinary clock differences, `0x592bd0`
returns one while `(clock - event[+0x0c]) * 0.00025 < 0.3` and zero at
or above 0.3 seconds. Thus this path can release an inactive event without
requiring destruction of its owning pair; the next solver call may allocate a
new one. This is separate from the callback's creation-age filter and the
contact latch's age window described above.
`rr_drift_collision_event_active` exposes this timeout for callers that
already have the signed elapsed tick count; managing the pair and updating
that count remain the caller's responsibility.

The participant tables at `0x7a2470` and `0x7a2698` both put `0x5a9d40`
in slot `+0x20` and `0x593700` in slot `+0x38`. The former copies the
three supplied components into the location returned by slot `+8`; the
latter calls slot `+4` on participant `+0x64` only if participant `+0x5c`
is nonzero. The tables at `0x7a22a8` and `0x7a23a0` instead use a no-op
at `+0x38`. All four tables use `0x5a0590` at `+0x80`, which increments
participant byte `+0x18`; three use `0x5929c0` at `+0x84`, which decrements
it. The `0x7a2698` table uses `0x59e530` for `+0x84`, which also conditionally
stamps participant `+0x160` before decrementing the byte. These observations
identify concrete implementations, but do not assign gameplay meanings to
the callback or prove which participant table covers every collision.
For two concrete constructor paths, `0x5aec20` passes type 0 to
`0x5a9ce0` before installing table `0x7a2470`, and `0x5aa0b0` passes type
3 to `0x5a04f0` before installing table `0x7a22a8`. The base constructor
stores that argument in participant `+0x11` at `0x5a050a`. These are
collision-participant types, distinct from the race record types described
above; the constructor paths do not establish exhaustive type mappings.

There is also a state-transfer creation path: `0x5ae220` transfers an
existing-event flag, calls `0x5a9b10` on the read path when that flag is set,
and passes the resulting event to `0x592b40`. That routine transfers both
clock fields, the vectors at `+0x20`, `+0x30`, and `+0x50`, the accumulated
magnitude at `+0x60`, and the four bytes at `+0x10`. Consequently event data can
also be restored by a bulk transfer, independently of the direct stores in
the constructor and accumulator. This does not establish how the host should
restore a retail pair.
The cleanup's classification helper `0x5a0160` tests either participant for
collision type 3 and an absolute float at its `+0x60` object's `+0x78`
strictly below the binary32 value 0.1. In that case the event constructor
increments the other participant's `+0x120`, and cleanup decrements it with a
zero floor. Otherwise, when both participants have collision type 0, the
constructor increments both `+0x124` counters and cleanup decrements them
with a zero floor. The field at `+0x78` and the gameplay meanings of these
counters remain to be established.

For the type-3 constructor at `0x5aa0b0`, participant `+0x60` is returned by
`0x5e0c90`; when this creates a surface record, `0x5d7f10` builds the vector
at `+0x70..+0x78` from two edge differences using the cross-product helper
`0x43d1e0` and normalization helper `0x43cf10`. Thus `+0x78` is its third
component in this creation path, and the strict `abs(+0x78) < 0.1` test
selects a near-vertical surface when this coordinate system's third axis is
vertical. The degenerate-vector fallback in `0x43cf10` is `(1,0,0)` and also
passes that test. `0x5e0c90` can alternatively return an existing indexed
surface record, so this trace alone does not prove that every type-3
participant has this geometry or that the host's wall flag matches the
complete event filters.
`rr_drift_surface_near_vertical` exposes the finite normal-component test
for a caller with an equivalent surface normal; it does not construct an
event or bypass the callback filters.

In `0x56fb66–0x56fba2`, that same near-vertical type-3 test and the
both-type-0 test each bypass the remaining vehicle-state rejection. If
neither is true, the callback rejects the event when the vehicle object has
signed `+0x424 > 0` and float `+0xb8 > 0.9` (for ordinary finite values).
It then assigns the non-pair contact type 3 even when the near-vertical test
was false. Therefore the recorded type 3 alone is not proof of a wall.

A full code-section search for direct stores to `+0x424` found the zero
initialization at `0x5a93cb` among unrelated layouts. In the vehicle
constructor `0x604260`, the initialized subobject begins at parent `+0x40`;
thus its `+0x424` aliases parent `+0x464`. The store at `0x5f3e21` writes
that parent field from byte `+0x21` of the associated race object, and its
caller `0x5f437b` performs the association for selected vehicles. One
race-object constructor `0x5f1670` sets the byte at `0x5f17f8` from
`0x83aa7a + index*40`. This traces a further writer and input table, but does
not yet identify the byte's meaning or prove all writes and entry paths;
adjusted bases, bulk copies, and other object layouts require separate care.
The byte's setting identity is established for this constructor path:
`0x4b7690` toggles the same `0x83aa7a + index*40` byte, and its display
routine `0x4b76f0` uses the Stability Control label `0xdf06ed22` documented
in `docs/cleanroom-settings/SPEC.md` §5.7. Values 0 and 1 display On and
Off respectively. The parent-field writer therefore propagates Stability Control Off as a
positive value in this setup. The callback pointer has not been shown to
address that embedded subobject, so this does not establish its `+0x424`
identity; the float at `+0xb8` also needs its own producer trace.

## Follow-up: region-name table and masked queries

The consecutive pointers at `0x800d80` name `NO_WRONG_WAY`, `WRONG_WAY`,
`RESET`, `RESET_TO_POINT`, `GUIDED_RESET`, `TUNNEL`, `OVERPASS`,
`OVERPASS_SMALL`, `DRIFT_GATE`, `DRIFT_HOT_SPOT`, `TUTORIAL`, and
`SHORTCUT` in that order. If the first pointer corresponds to region type
zero, `DRIFT_GATE`, `DRIFT_HOT_SPOT`, and `SHORTCUT` would be types 8, 9,
and 11. That indexing is a hypothesis: this pointer array has not been tied
to the region manager's type values, and its adjacency to route-name pointers
makes a table boundary an assumption.

The manager helper `0x5d9c70` iterates set bits 0–20 of a supplied mask and
calls `0x5d9bf0` for each corresponding type. Its callers include masks
`0x20`, `0x40`, `0x80`, `0xe000`, and `0x100000`; these exercise types
5, 6, 7, 13–15, and 20, respectively. Fixed-type callers of `0x5d9bf0`
include types 0–4, 11, 12, and 16–19. The search does not exclude dynamic
masks, indirect calls or other ways to read regions; it does not establish a
drift hot-spot award. The hypothesis and these query paths are recorded to
focus the next table and caller trace.

A further offline walk of all 113 local `TRACKS/ROUTES*/Paths*.bin` files
with a `0x3414a` chunk found no records whose type word is 8 or 9; every
record stride in this scan remained within its chunk. The same walk found
type 11 in 61 files, with four unique byte-identical records, consistent
with the earlier type-11 scan. This limits the available evidence for the
hypothesized type-8/type-9 interpretation; it does not exclude other assets,
other builds, or dynamic region data.
A whole-file search for little-endian 32-bit literals of the entry addresses
`0x56eab0` and `0x56ed10` found no occurrences. This narrows the possibility
of dispatch via a table containing either unmodified absolute address, but
cannot rule out computed targets, relative encodings, aliases, runtime writes,
or direct row-state changes.

## Follow-up: other direct drift-update callers

Besides the regular update at `0x601722`, the code-section search found
five direct calls to `0x5f7a00`: `0x606d86`, `0x6073f4`, `0x607e85`,
`0x6083d5`, and `0x60871b`. Each is reached only after a non-null points
object is passed to `0x56d710`, the drift-selection check succeeds, and the
signed byte at race `+9` is below the compared `+0xbe8` value. The state
transfer `0x56d710` banks row `+0x24` and sets state 3 for enabled rows in
state 0; it calls `0x56d5c0` for state 1, which clears the current value and
sets state 2. Since `0x56eab0` rejects state 3 but can accept state 2, the
post-transfer drift update need not have the same behavior for those two
prior states. These paths do not call the ordinary scheduler at `0x56fd10`
in the examined windows. Their surrounding transition conditions, indirect
callers, and impact on the host's end-of-event order still require tracing.

Inside `0x5f7a00` itself, the successful scoring path calls `0x56ed40` at
`0x5f7b53`, then calls the same `0x56d710` at `0x5f7b6f` when global
`0x89e7bc` is positive and equals the signed byte at race `+9`. This is a
second finalization condition after the drift input, distinct from the five
pre-update calls above. The regular caller `0x607760–0x607774` iterates
race entries and calls `0x6016a0` for entries whose `+0x10` word is zero,
or when global `0x89e7b0` is zero. The meanings of these fields and the
other transition gates must be established before changing host scheduling.

The `+0x424` and `+0xb8` vehicle-state inputs have more concrete candidate
writers through the embedded layout. `0x601880–0x601891` supplies a vehicle
from the manager array to `0x5fc2a0`, which stores it as race `+0` at
`0x5fc2bf`; `0x56cdf0` retains that race pointer for the callback. In the
vehicle construction path at `0x60428f–0x6042a1`, the subobject passed to
`0x5a93a0` begins at vehicle `+0x40`, so vehicle `+0x424` and `+0xb8`
alias subobject `+0x3e4` and `+0x78` respectively. The former is adjusted
when individual bytes at subobject `+0x350 + index` change between zero and
nonzero at `0x5a2e4c–0x5a2e8c` and `0x5a57d6–0x5a580d`.
`0x5a2c53–0x5a2c5b` and `0x5a5568–0x5a5576` copy a 4-by-4 block to
subobject `+0x50` using `0x4012b0`, making `+0x78` its third row's third
component in those paths. The source-object associations and exact gameplay
meanings still require tracing; these offset relationships do not justify
substituting host wheel counts or orientation without that work.

The earlier Stability Control writer is at vehicle `+0x464`, not callback
vehicle `+0x424`: it is a separate field and must not be used for this
filter. `rr_drift_contact_vehicle_allows` exposes the established finite-value
branch test with explicit inputs; event magnitude, age, participant and
surface checks remain separate.

## Follow-up: class integral termination

The class integral loop at `0x5b4e42–0x5b4ebd` starts at the curve's
`+4` float and samples through its `+8` float inclusively for ordinary finite
values. Each next sample adds the binary32 step `1.3410818576812744` from
`0x7a1a80`. At `0x5b4e6c–0x5b4e8d`, the comparison is sampled curve output
against `(sample * [object+0x290] * sample) / [object+0x140]`. A strictly
smaller curve output exits the entire loop; equality contributes zero and
continues. Positive differences contribute difference times step to the
binary32 accumulator. The previous description of integrating a positive
difference should not be read as skipping negative samples and continuing.
The drift adapter's mapping to the existing host calculation still needs
tracing.
The sampler `0x5764d0` used by this loop computes
`u = (sample - curve[+4]) * curve[+0xc]`, clamps negative `u` to the
first value and indices at or beyond `count - 1` to the last value, and
linearly interpolates adjacent floats at curve `+0x10` for ordinary finite
inputs between those bounds. The curve is built by `0x5b5ab0` from several
object inputs before classification; the interpolation alone does not
establish that the host's available torque curve has the same units or
construction.

At `0x5b4df1–0x5b4dfc`, the source of the tuning copy is the selected
vehicle-data record `+0x110`, and the destination is class object `+0x30`.
`0x5ac4f0` begins with a 0x2b0-byte copy from source to destination. That
copy covers the eventual class object's `+0x290` and `+0x140` fields, whose
initial values therefore come from vehicle-data record `+0x370` and
`+0x220` respectively. The intervening tuning calls can alter the copied
block: in particular `0x5997e0` conditionally changes destination `+0x110`
(class object `+0x140`) when its associated modification field `+0x28` is
nonzero. This is not yet a complete account of all tuning writes.

The repository already implements the sampler and class score in
`src/car_rating.c` (`sample`, `accel_curve`, and `crat_shift_score`), and
`src/main.c` computes stock and fitted classes for shift feedback. The drift
adapter now computes a separate class for the player at drift initialization,
using slot 2 as described below; a duplicate sampler is unnecessary. The effective
record specification identifies `E+0x110` as mass and `E+0x260` as drag
(`docs/cleanroom-driving-physics/test350z-effective/SPEC.md`).

The host class lifecycle is narrower than a drift-class input: stock class is
calculated by `publish_performance_source` when a car is loaded, while fitted
class is calculated at stage initialization and after a successful car swap.
`career_stage_set` can include installed parts, but `career_drv_upgrade`
currently selects tuning slot 0 with an explicitly inferred mode mapping.
Drift uses the legacy driving path. Neither value alone is proven to represent
the drift-specific effective profile for every host entry and tuning change;
the drift adapter therefore computes its own class at initialization below.

## Follow-up: drift tuning slot in one setup

The drift setup at `0x53f830` sets `0x89e7d9` to one and calls `0x525ed0`
at `0x53fa03` with its second argument equal to 2. For each type-1 record,
`0x525fed–0x525ffb` forwards that argument as the third argument of virtual
slot `+0xc` on the selected car object. The object initialized by `0x516b30`
has vtable `0x79b12c`, whose slot `+0xc` is `0x516ca0`. That forwards the
argument to `0x516ac0`, which multiplies it by `0x29` and copies 41 bytes
from saved-car `+0x360 + slot*0x29` to the constructed car at `+0x398`.
Thus this particular drift setup selects tuning slot 2 when the dispatched
object has that vtable. Other drift entry paths, overrides and host reload
timing still require separate verification.

A second setup has the same slot under a different dispatch. In `0x5322e0`,
when input `+0x34 != 2` and byte `+0xf == 5`, the code sets the drift byte.
The jump table at `0x5325a4` selects `edi = 2` for `+0xf == 5`; that value
is passed to `0x528600` at `0x5324a2–0x5324b8`. If neither of the two
special car overrides at `0x528603–0x528624` is available, `0x528600`
forwards that slot through the selected saved car's virtual `+0xc` at
`0x52865f`. With vtable `0x79b12c`, this reaches the same slot-2 copy above.
The special-override branch constructs the car differently and is not covered
by that conclusion.

The player drift adapter now loads the selected car data when its drift
state is first initialized and computes the class with `crat_shift_score`
and the existing stage readers. For an owned career car it supplies saved
tuning slot 2; the forced-class flag at row `+0x844` selects class 3. If
the data cannot be read or the score is invalid, the adapter retains the
previous class-0 fallback. Other participants still use their legacy
fallback, and host upgrade-descriptor filtering and special retail override
paths remain qualified above. The class is held for the race, consistent
with retail selecting it during initialization.

The `+0x3e4` count's byte source can be followed one step further in the
four-element path. `0x5b056f–0x5b05a8` iterates four objects, passing each
object's `+0x80` value to `0x59d160`; the latter stores its low byte at
`+0x11c` (`0x59d173`). `0x5a57d6–0x5a580d` copies that byte to the
corresponding `+0x350` entry and updates `+0x3e4` on zero/nonzero
transitions. In one producer at `0x5a8812–0x5a885d`, object `+0x80` becomes
zero when a computed value is below the bound at configuration `+0x18`,
and one on the remaining branches (for ordinary finite values). These facts explain a source and the
transition accounting, but do not by themselves establish that the host's
single grounded boolean reproduces the four retail values.

A special setup at `0x526970` maps selector value 2 to `0x4ff070`, which
sets the drift byte, and passes that selector through the saved-car virtual
slot `+0xc` at `0x526b09`. Immediately afterward, however,
`0x526b0c–0x526b2a` overwrites the constructed car's 41-byte tuning block
with bytes from global `0x83a611`. Thus the ordinary slot-2 finding does not
establish the final tuning values in this special path. The current host
player-class integration uses the ordinary saved-career profile; it does not
model that special override.

A code-section search for direct references to `0x802228` found four reads
(`0x53f8d8`, `0x53fa08`, `0x5f7a2f`, `0x5fc369`) and no direct stores.
The inspected executable's initial 32-bit value at that address is 1, so
those reads admit the type-2 paths initially. This does not exclude indirect
or bulk writes, and it does not by itself identify type 2 with every host
AI participant.

## Follow-up: participant flag transfer

The participant's `+0x900` also has an indirect state-transfer writer.
`0x631d60` passes its address to the one-byte stream helper `0x5716c0` at
`0x631dae–0x631db7`, alongside the type and adjacent participant fields.
`0x5ed6b0` walks the participant array at stride `0x940` and calls this
routine at `0x5ed8ca`; its direct callers include `0x5791e9` and
`0x57c025`. Depending on stream direction, this can restore the flag rather
than using a direct byte store. An adjusted-stack producer is identified below;
the flag's full gameplay identity remains unproven.
`tools/drift_class_source_test.c` checks the stock stage-reader/class-score
path against all 31 retail-stock class vectors. This covers the player
adapter's source calculation for stock cars; the slot-2 career integration
and special overrides still lack live retail comparison.

In the event-record setup `0x5260b0`, byte `+0x7c` supplies the count of
records constructed as participant type 2. The loop starts at event `+0x42`,
advances by 12 bytes, and reads the difficulty-indexed byte at
`event + 0x48 + 12*i + difficulty` (`0x5261e0–0x5261ef`). The host's
`race_ai_source.h` parses that same event layout: count at `+0x7c` and each
opponent's three difficulty bytes at `+0x48 + 12*i`. This establishes a
specific relationship between source-backed host opponents and the type-2
construction path; it does not identify every generated or fallback opponent.

## Follow-up: collision solver vector decomposition

The solver's accumulated vector is assembled from two components. After
`0x594000` supplies a direction `N`, `0x5af282–0x5af2fe` forms a
three-component difference `D`, its dot product with `N`, and
`T = D - (D dot N) * N` using `0x43d0c0`. On the branch that reaches the
accumulator, `0x5af5f1–0x5af68f` obtains the length of `T` and forms a
scaled `T` when that length exceeds the binary32 threshold at `0x7845a0`
(approximately `1e-5`); otherwise its tangential component is zero.
`0x5af68f–0x5af773` combines that component with a separately scaled `N`
and negates the resulting vector before `0x5a9620`. The scalar terms depend
on participant virtual slots, the selected coefficient from `0x5941c0`,
and additional solver conditions. This narrows the calculation, but does
not yet establish the full coefficient or equate it with a host wall impulse.

For host opponents backed by that parsed event source, `ai_race_step` now
uses the traced type-2 factor for the selected difficulty: 1.0, 1.25, or
1.5. Generated or otherwise unsourced opponents retain the neutral factor;
their retail participant mapping has not been established. The host still
uses the provisional class-0 fallback for opponents and the other approximate
inputs documented above.

The generic row-state stream `0x56c680` can transfer the state and input
fields of an enabled row. Its direct caller `0x56c8a0` loops all 39 slots;
the only direct call to that dispatcher is `0x5ee13b`. That call is gated
on both drift selectors `0x89e7d9` and `0x890104` being zero, as well as
other mode checks (`0x5ee116–0x5ee138`). It therefore does not explain an
ordinary drift row-2 producer in that path. Indirect or differently based
state writes and other executable paths still need examination.

The host wall value has now been checked at its writer. `phys_ride_wall_contact`
computes `hypot(after.x-before.x, after.y-before.y) * PHYS_TICKRATE`, where
`before` and `after` are the planar velocities around `world_body_walls_move`.
It is one net velocity-change magnitude, whereas retail event `+0x60`
accumulates lengths of individual three-component solver vectors over an
event lifetime. The host can also adjust the airborne velocity after
calculating that value. These operations are not sufficient to reconstruct
the retail event sum or its callback timing.

In the retained code-section disassembly, the direct calls to `0x5d9bf0`
with fixed type arguments use 0–4, 11, 12, and 16–19; its variable-type
call at `0x5d9ca3` is the masked helper above. The observed direct calls to
`0x5d9c70` pass masks whose set bits are among 5–7, 13–15, and 20. Neither
direct-call group requests type 8 or 9. This constrains the earlier table
hypothesis but does not disprove it: indirect calls, other lookup routines,
computed data, and code not captured by linear decoding remain possible.

The row state mutators also have a whole-array finalizer at `0x56d710`.
It visits all 39 row pointers, finalizing active state 0 via `0x56d500`
with state 3 and state 1 via `0x56d5c0`; it does not supply a new row-2
input or start an inactive row. Its six direct callers are `0x5f7b6f`,
`0x606d61`, `0x6073cf`, `0x607e5a`, `0x6083aa`, and `0x6086f0`.
The latter five call it at participant state transitions immediately before
checks of the drift selectors, so this finalization path can include drift;
it still does not identify what activated the bonus-zone row.

## Follow-up: collision coefficient dispatch

The selection at `0x5941c0` calls both participants' slot `+0x74`.
For finite values, it selects the larger result, except for a type-0/type-3
pair, where it selects the type-0 result. The analogous slot `+0x70`
selection is inlined at `0x5af31b–0x5af370`. The participant vtable
installed by `0x5b3293` (`0x7a2698`) maps these slots to `0x5b1cb0` and
`0x5b1cc0`: they return the floats at the participant's `+0x148` target
at offsets `+0xcc` and `+0xe0`, respectively. The constructor at
`0x5b1540`, reached from `0x5b32fa`, stores its argument there and clamps
those two fields to at most 0.005 and at least 0.3, respectively
(`0x5b1842–0x5b1884`, for finite values).
The type-3 constructor at `0x5aa0b0` installs vtable `0x7a22a8`, whose
slots `+0x70` and `+0x74` both return approximately 0.001 via `0x5aa050`.

One additional writer for the `+0x148` target is `0x5b6233–0x5b6245`:
under the type-2 and mode conditions at `0x5b618e–0x5b61c0`, valid skill
indices 0 through 9 select a row of chunk `0x34b00` via the pointer set at
`0x40820f`. The row stride is `0x68`; target `+0xcc` and `+0xe0` receive
row offsets `+0x38` and `+0x44` (rows start at chunk payload `+0x520`).
The constructor's clamps apply at its later initialization point. Other
configuration writers and the remaining solver terms still require tracing;
these values alone do not reproduce the event vector.

A byte-signature scan of every file under the local `TRACKS` directory found
124 size-bounded candidates for chunk ID `0x3414a`: the 113 Paths files
above, plus 11 occurrences in `STREAML4RA.BUN` and `STREAML4RD.BUN`. All 11
extra occurrences start at offsets congruent to 2 modulo 4, with lengths
zero or `0xff0000`; they are not established chunk boundaries. This scan does
not cover compressed or externally supplied track data and is not proof that
additional region records cannot exist.

The full code-section search for direct `+0x900` stores with any base
register also finds participant initialization at `0x5f0d0e` and
`0x63743d`, both writing zero, and structure copy `0x5fc161–0x5fc167`,
which copies the source flag. The `0x6373e0` constructor is called by the
ordinary drift setup at `0x53fa03`'s construction path (`0x52602a`) and
by the other traced setup at `0x5324d2`; these constructors do not explain a
nonzero value. Other same-offset stores belong to layouts not yet established
as this participant, while adjusted-base and stream writes remain possible.

The `0x579190` transfer path is specifically a replay-snapshot read: it
selects the stream named `REPLAY_RACE_SNAPSHOT`, resets its cursor, sets
stream byte `+0x41`, and calls `0x5ed6b0`. With stream byte `+0x40` clear,
`0x571640` dispatches that read to `0x5715b0`, which copies bytes from the
stream into the supplied destination. The direct caller of `0x579190` is
`0x4fef60`. This shows a concrete restore route for `+0x900`, but it does
not explain how a nonzero value first entered a recorded snapshot; the stream
mode qualification matters because `+0x40` takes precedence over `+0x41`.

The other `0x5ed6b0` caller, `0x57bfe0`, compares the stream name with
`REPLAY_MANAGER_STATE`; a different name enters the participant transfer.
Its caller at `0x57c120` sets stream `+0x40` while collecting a snapshot,
which makes `0x5716c0` copy the participant byte into the stream. Its caller
at `0x57c1e6` instead sets `+0x41` for a restore. Consequently this path
preserves an existing flag value across recording and playback; the observed
snapshot writer is not itself an independent source of a nonzero flag.

The target object used by the `0x5b6233` writer is created by `0x5af9d0`
and retained at owner `+0x4c` (`0x5b607f–0x5b608f`). Its constructor
initializes `+0xcc` from global `0x7fc294` (initial binary32 value -100)
and `+0xe0` from `0x7a18c4` (0). The whole code-section search found no
direct stores to `0x7fc294`, though indirect writes are not excluded. If
those initial values survive until the vehicle constructor's clamps, the two
slot results become -100 and 0.3. The skill-row writes above can replace
them before that constructor, so the defaults are not universal.

## Follow-up: drift cancellation on recovery

The request at vehicle `+0x96c` gates one caller of `0x6009a0` at
`0x6012fe–0x601324`; that function calls `0x56dfa0` in drift and then
chooses a repositioning path using region type 4 or stored road poses
(`0x600afb–0x600df1`). A whole code-section search for direct stores to
`+0x96c` found several producers. One is `0x5ecba0`, called at `0x6012f9`:
when its configuration byte is set and vehicle `+0x424` is 4, a successful
`0x5e7e70` ground query sets the request if the returned height exceeds
vehicle Z by more than 0.25. Other writers and their calling conditions are
not equivalent to that one trigger.

The host's separate fall-through recovery uses an inferred saved-pose policy,
not that retail ground-query threshold. When it actually repositions the
player during drift, it now calls `rr_drift_cancel`: an active or starting
chain is cancelled, banked points are preserved, and the speed multiplier is
reset. The host test covers both states and repeated cancellation. This maps
the recovery action to the traced cancellation; it does not claim that the
host and retail recovery triggers or chosen poses are identical.

The four-object contact flag's source calculation also goes beyond a plain
boolean ground hit. `0x59d250` calls `0x5e7e70`, adds owner `+0x18c` to a
successful height, substitutes -10000 on a failed query, and adds a further
value from `0x5d3ca0`. It divides a projected offset by a direction/matrix
component; if that denominator is below approximately 0.001 it instead
returns -100 and clears an output flag. `0x5a8812` then adds another
configuration value before the bounds and the `+0x80` decision described
above. The host contact mask does not contain these intermediate values, so
its set-bit count is not yet a demonstrated equivalent of retail `+0x424`.

`0x5d3ca0` obtains that additional height adjustment from the surface table
at `0x800ee0`, with stride `0x98`: it scales the two input coordinates by
row `+0x18`, combines values from a 16-float table at `0x800bf8`, and scales
the result by row `+0x1c`. In the inspected executable, rows 0–7 (including
`ROAD_DRIFT`, row 3) have `+0x1c = 0`, so that term is zero for finite
inputs on those rows. For example `DIRT`, row 8, has amplitude 0.05 and
`GRAVEL`, row 9, has 0.02. This isolates a special case but does not recover
the other terms or prove that the host surface ID maps to this retail row.

The region-name ordering has an independent semantic cross-check:
`0x5eb090` queries numeric type 17, reads the returned record's `+0x30`,
resolves it through `0x5d3de0`, and formats the result using the literal
`NEIGHBOURHOOD_%s` (`0x5eb0ad–0x5eb0c5`). Index 17 of the hypothesized
name sequence is `NEIGHBOURHOOD`. This supports the proposed index alignment
but does not by itself prove the entries at indices 8 and 9 or identify their
score producer.

The creation and release virtual slots can now be identified for two
concrete participant vtables. Both `0x7a2698` and `0x7a22a8` use
`0x5a0590` at `+0x80`, incrementing participant byte `+0x18` on event
creation. At `+0x84`, `0x7a22a8` uses `0x5929c0` to decrement that byte;
`0x7a2698` uses `0x59e530`, which also decrements it and conditionally stamps
participant `+0x160` if an event pair contains a type-0 participant with a
non-null `+0x130`. These slots track ownership/lifetime effects rather than
supplying the accumulated collision vector.

The event callback ordering is also explicit inside `0x5a9620`: the routine
updates vector sum and magnitude at `0x5a963d–0x5a967c`, refreshes the
clock at `0x5a967f–0x5a9684`, and later reaches the participant callback
at `0x5a9951`. The branch at `0x5a96bb` skips intervening effects directly
to the participant loop; it does not skip the loop. Thus the callback sees
the updated cumulative magnitude for that solver invocation, subject to its
own participant and age filters.

A separate writer of the wheel object's surface word is `0x59d01c` in
`0x59cb90`: its value comes from an output argument to the `0x5e7e70`
ground query at `0x59cf5a`. Before the store, the code forces that word to
1 when any of selector byte `0x89e7d8`, selector word `0x890108`, selector
byte `0x89e7e3`, or selector word `0x89010c` is nonzero
(`0x59cf65–0x59cf8e`). The previously traced drift selectors are distinct
(`0x89e7d9` and `0x890104`), so this override alone does not establish a
drift-wide surface ID. A separate path in `0x59d2d4` has a narrower pair of
selector checks and also changes the surface output to 1.

The descriptor's `+0` use is narrower than the earlier filter uncertainty:
`0x59ae40` treats that 32-bit value as an index, tests byte
`installed_object + 0x50 + descriptor[+0]`, and selects the highest signed
grade among matching enabled descriptors. The class constructor at
`0x5a78c5` points the tuning object's installed-object field at class object
`+0x2e0`. An enabling path at `0x5a6320–0x5a63ed` sets
`installed_object + 0x50 + part_record[+0]` and also walks referenced part
records. This supports the host descriptor filter's index interpretation;
the correspondence of every host ownership bit and retail recursive part
transition still requires verification.

The part-record walk explains one existing host behavior. When enabling a
part, `0x5a6320` visits up to five indices at part-record `+0x40` and
recursively disables the matching installed records before setting the new
byte (`0x5a63ae–0x5a63ed`). `career.c`'s `perf_install` likewise clears the
five parsed `excl` indices before setting the new bit. Retail also checks two
references at `+0x54` and can call `0x599680` for missing ones; the host's
`CdPerfComp` does not currently retain those references. This supports the
exclusion mapping while keeping dependency and full saved-state equivalence
qualified.

In the inspected GLOBALB, both size-valid `0x34a15` chunks at file offsets
`0x75ccf0` and `0x764dc8` have 30 package rows. For every listed part in
those rows, both reference fields at part-record `+0x54` and `+0x58` are
-1. Thus the missing-reference branch does not add dependencies for the
listed records in these two local chunks; this is a data-specific observation,
not a guarantee for other files or dynamically altered records.

An adjusted-base store does produce a nonzero value. In `0x601eb0`, the
temporary participant begins at `[esp+0x20]`; `0x601ee4` clears its
`+0x900`. After reading participant fields through `0x5f97d0`, the code
pushes the temporary pointer, then `0x601f36` writes 1 to `[esp+0x924]`.
The push moved `esp` by four bytes, so this is the temporary's `+0x900`;
`0x601f42` passes it to `0x601600`, which copies it into the participant
array via `0x5fc130`. The two direct callers of `0x601eb0` are `0x58c164`
and `0x58c50f`, both passing a decoded input stream. This explains one
nonzero origin and why a search for the literal displacement `+0x900`
alone missed it. It does not show that ordinary local or source-backed AI
participants take this path.

For this input-derived participant, the flag has observable scoring effects:
`0x5f7a1f–0x5f7a3f` admits type 1 only when `+0x900` is zero, while a
type-2 participant follows the separate `0x802228` gate. The proximity helper
`0x56dff0` returns false immediately when the flag is nonzero. The class
object's `+0x38` assignment at `0x56d81d–0x56d83d` itself depends on
participant type, not this flag. These observations do not make a local host
opponent equivalent to an input-derived participant.

The nearby-vehicle loop has a more specific source than its earlier generic
description. Manager rebuild `0x5f0d20` appends type-1 entries, then type-2
entries, sets manager `+0x18` to the current count, and finally appends
type-3 entries. `0x56e0a0` iterates indices from that saved boundary to
manager `+0x10`, so with this rebuild it considers only the type-3 suffix,
and only when each candidate's `+0x28` is nonzero. That field is a state
value, not simply a vehicle pointer: `0x5f46a0` clears it while changing
state and stores the selected value at `0x5f48f7`; the setter has numerous
callers. Mapping the host traffic list and its active states to this exact
suffix still needs proof before using it as a scoring input.

One type-3 population source is `0x4fe9f0`: it determines a count capped at
16, repeatedly obtains a template from `0x40bde0`, constructs a type-3
participant at `0x4fea92`, and inserts it with `0x601600`. This connects the
proximity suffix to that population path, but the selected state `+0x28`
and the host's traffic lifecycle still prevent treating the two lists as
identical without further checks.

A complementary raw signature scan of the 286 local `.bun`, `.bin`, and
`.lzc` files outside `TRACKS` found no size-bounded `0x3414a` candidate.
It does not decompress containers and therefore cannot exclude region data
inside compressed content or formats without those filename extensions.

The proximity constants at `0x7fa70c–0x7fa720` initialize to
`[1, 20, 2.7777779, 44.4444466, 0, 1]`; the full code-section search found
only the reads in `0x56e0a0` for those exact addresses. Indirect or bulk
writes remain possible. These values support the existing pure proximity
arithmetic, while the candidate-state mapping above remains separate.

The distance passed into that calculation is three-dimensional: `0x56e0f4`
calls `0x43ce10`, which subtracts and squares all three coordinates before
its square root. A planar-only host distance would overstate proximity for
vehicles separated vertically, even if their list eligibility were matched.

The wheel factor's reference speed is not an arbitrary constant.
`0x5b5930` samples the already-built acceleration curve from its start in
steps of approximately 1.34108186, stopping at its end or when
`speed * effective[+0x290] * speed / effective[+0x140]` exceeds the sample
(`0x5b594c–0x5b59e3`). After lazy configuration it applies a positive
`effective[+0x2c0]` limit multiplied by approximately 0.44702727
(`0x5b5a5a–0x5b5a9f`). `src/car_rating.c` already has analogous stock
curve and capped top-speed calculations in `accel_curve` and `top_raw`.
The current drift adapter has no proven count of nonunit wheel flags, so this
reference speed alone is insufficient to replace its neutral wheel factor.

Both traced ordinary drift setups reach that type-3 population function:
`0x53fa2d` jumps to `0x4fe9f0` after constructing the race field, and
`0x5324fa` calls it before its mode jump table. Whether any type-3 entries
are actually added depends on the function's count and other guards. This
makes their potential relevance to drift proximity concrete without equating
every host traffic car with an eligible retail entry.

The `0x4fe9f0` population count uses the track row from `0x5d3e40`
(chunk `0x34201`, stride `0x128`). If selector `0x89e7a8` is zero it
uses zero; otherwise it reads the signed byte at track row `+0xec +
2*selector + 0x89e7a4` and caps it at 16. In the `0x53f830` drift setup,
`0x53f9be–0x53f9ef` sets this selector to zero unless track ID lies in
`0x104e..0x1053` (4174–4179, the local downhill drift rows); that setup
therefore creates no type-3 population through this path on the other drift
tracks. The separate `0x5322e0` setup takes its selector from input byte
`+0x36`, so the same conclusion cannot be generalized to that path.

The direction helper `0x594000` first averages the pair's three-component
values at `+0xc0` and `+0xd0` for the contact position. If the first
participant byte `+0x12` is zero it calls `0x593df0`; if only the second is
zero it calls the same helper with reversed participants and negates its
result. The type-3 constructor at `0x5aa102` writes zero to that byte,
while the base used by the `0x7a2698` vehicle writes one at `0x5a9d32`.
When both bytes are nonzero, `0x5940f9` normalizes the difference between
the two pair vectors; below approximately `1e-6` it instead uses the
difference of positions returned by the participants' virtual `+8` slots.
For the zero-byte path `0x593df0` consults participant `+0x60` data and a
virtual `+0x7c` result, among other conditions. A host wall normal alone is
therefore not established as the exact direction for every pair.

## Follow-up: wheel factor's four values

The four values counted by `0x56ca80` have now been traced through the
embedded vehicle layout: parent `+0x394 + 4*i` aliases subobject
`+0x354 + 4*i`. The adjusted-base store at `0x59cfb9` writes the surface
word obtained from the `0x5e7e70` ground query described above. Another
writer is `0x592080`; `0x5f6d08–0x5f6d28` calls it four times on the
vehicle's `+0x40` subobject, passing surface value 1 for each index. A
full direct-offset search also found `0x59213c` clearing indexed parent-like
`+0x394` fields in its own object layout, so that same spelling cannot be
assumed to refer to the scoring vehicle without following the base.

This means the factor counts the four stored values unequal to 1; it is not
simply the number of ungrounded wheels. The host's legacy ride state carries
only a support mask, while the separate Stage 5 contact path has per-wheel
surface values and is not the drift driving path. A correct integration needs
to establish equivalent query, fallback, override and timing behavior for the
legacy drift vehicle, as well as the reference speed traced above.

The query's surface output has explicit fallback behavior. `0x5e72e0`
returns surface 1 when its backing object is absent (`0x5e730a–0x5e7323`)
or no polygon is selected (`0x5e784f–0x5e7868`). For a selected polygon,
`0x5e774a` and `0x5e77ba` sign-extend its byte `+0xb` into the surface
output. The host's separate `stage5_world_query` also uses the collision
polygon attribute with fallback 1, but its height selection, caches, reach
window and special-mode override have not yet been shown equivalent to this
retail query for legacy drift.

The host collision-attribute selector is explicitly based on a reachable
height window, nearest-height ordering and a rising-ramp preference
(`src/ug2_track_collision.h`, `ug2_tc_polygon_select`). Retail
`0x5e72e0` maintains its own candidate cache and polygon traversal before
returning the attribute. The two paths therefore share the stored attribute
and default ID but not a proven selection algorithm; substituting the host
selector here would be an approximation, especially at stacked surfaces.

In one uncached polygon traversal of `0x5e72e0`, the query sets an upper
height bound to input Z plus 1 (`0x5e734f–0x5e7361`), filters candidate
records by grid mask, bounds and activation (`0x5e7530–0x5e75e0`), and
compares candidate height with the current best and that bound
(`0x5e77f1–0x5e781a`). For ordinary finite values on that branch, the
candidate must be higher than the previous best and no higher than the upper
bound. Other flag-dependent and cached branches remain; this is already a
material distinction from the host selector's nearest-height policy.

There is another concrete selector mismatch: retail filters polygon flags
`+3 & 0x0a` and checks the referenced activation record's byte `+8`
(`0x5e754e–0x5e7557`, `0x5e75c9–0x5e75e0`). The host loader retains
polygon metadata and activation records, but `ug2_tc_polygon_select` does
not apply those tests. A direct legacy drift integration would therefore need
more than exposing that existing selector's result.

The other-participant eligibility check at `0x56dff0` reads that
participant's drift object `+0x34`; the ordinary update writes this field
from `0x56c940` at `0x56edbf–0x56edc2`. That helper computes the gated
angle/speed factor, so a positive value reflects the other object's latest
qualifying input rather than its banked score. The pointer being tested by
`0x56e030` is initialized to zero by `0x56c92d` and `0x56d7fc`; a search
for a direct store through the same register within 40 instructions after a
load of race `+0x1d8` found none. Adjusted bases, copies and other ways of
reaching the object are not covered by that heuristic, so its assignment
and ordinary-mode use are not resolved.

## Follow-up: angle-factor collision gate

The early `0x56c940` gate reads `vehicle[+0x3c][+0x120]`. The vehicle
initializer at `0x6011e6–0x60120b` constructs that pointer through
`0x5aec20`, whose base constructor initializes `+0x120` to zero
(`0x5a9ce0–0x5a9d2c`). The full code-section search found an increment at
`0x5a952d` in collision-event construction and a saturating decrement at
`0x5a95ad–0x5a95c0` on event cleanup. `0x5a0160` supplies the predicate:
at least one participant is type 3 with absolute normal Z at `+0x60+0x78`
below 0.1. The increment applies to the opposite participant selected by that routine.
Thus a positive retained-event count suppresses the angle factor even
before the separate magnitude/age cancellation path. Pair lifetime and the
host's event identity are still needed to represent this gate accurately;
the per-frame collision boolean alone does not provide the count.

The timer at drift object `+0x28`, which gates the angle calculation, is
updated by `0x56dee0` immediately before `0x56c940`. For ordinary finite
values it is active when vehicle `+0x42c` is negative, or when the type-1
participant's object at vehicle `+0x18` has byte `+0x248` set; otherwise
`0x56df82` clears it. The timestamp uses clock `0x8651ac`, with bounds 1
and 4 seconds (`0x79db10`, `0x79db14`). Vehicle `+0x42c` aliases the
embedded object's `+0x3ec`: `0x5a563c–0x5a5655` writes the dot product of
vectors at `+0x30` and `+0x50`, while `+0x3f0` is the magnitude of the
former. This identifies a directional-state gate, not the retained wall-event
counter above. The exact producer and full meaning of the separate `+0x248`
byte still need verification before mapping the timer to host input.

The host adapter now supplies the negative planar forward-velocity case to
the directional gate. `rr_drift_step_inputs` accepts a separate explicit
trigger for callers that know the other condition, resets it when clear, and
approximates the four-second timestamp with accumulated `dt`. Tests cover the
negative-forward adapter, release, and expiry. The host calculation uses its
planar heading and elapsed frame time rather than retail's three-dimensional
basis and quantized clock, and the `+0x248` flag remains neutral in ordinary
host calls. Its later-identified writer and predicate are described below.

The object providing the extra `+0x248` byte is attached to the vehicle at
`0x5f3e1a` by `0x5f3e10`, called from `0x5f437b`. Its construction path
initializes that byte from a zero register at `0x5f1ad1`; another reader at
`0x5f3a9a` uses it in a control-state decision. A full literal `+0x248`
search did not reveal another direct byte store to this identified layout;
other same-offset stores use different or unproven bases. Adjusted-base,
indirect and copied writes have not been ruled out.

The controller constructor is `0x5f1670`: it clears `ebx` at `0x5f168f`,
then uses `bl` for the `+0x248` initialization. Its two direct call sites
`0x5f42c4` and `0x5f4312` occur in the same setup routine that later calls
`0x5f3e10` at `0x5f437b`. This supports the zero initialization for those
constructed controllers, without excluding subsequent adjusted-base writes.

One producer of candidate state `+0x28` is the mode selected by `0x5f4400`
and passed to `0x5f46a0` at `0x5f6dc9`. That selector checks participant
`+0x900`, vehicle `+0x24`, a controller virtual `+0x50`, and mode globals;
it returns several distinct values including zero. The setter can replace a
nonzero request with 0 or 4 when vehicle byte `+0x5c0` is clear
(`0x5f471e–0x5f473e`). Therefore an allocated type-3 entry alone does not
establish the nonzero eligibility required by `0x56e0a0`.

To check the linear decoder's call-site coverage, an additional byte scan
considered every possible `E8` or `E9` position in the executable code
range through file offset `0x37b000`, resolving its signed relative target.
It found exactly the same 16 sites for `0x56eab0`, five for `0x56ed10`,
one for `0x56d620`, and five for `0x56d500` as the retained disassembly.
This covers potentially unaligned direct calls and jumps in that scanned
range, but cannot exclude indirect calls, other entry points, or inlined
state changes; it adds no newly identified row-2 producer.

The three installed top-level `.lzc` files (`GlobalB`, `InGameCommon`,
`FrontB`) were also decompressed in memory with the repository's existing
codec and scanned for size-bounded `0x3414a` signatures. None was found.
This covers those decoded streams, not arbitrary nested compressed payloads
or assets outside the installed local data set.

A scan of the installed language string tables also found row-2 key
`0x1f26fdd1` in the additional readable language files, with translated
bonus-zone text where populated. Row-4 key `0x51073523` was absent from all
successfully parsed tables. `Korean.bin` was not covered because the local
string-table parser rejected its code-map length; this language scan does
not identify row 2's code producer.

The event-backed opponent class cannot generally be recovered by treating its
preset hash as a fixed car. In `0x526140–0x5261c2`, record byte `+0x42`
selects rating inputs, and the hash at `+0x44` is compared with the hash of
`RANDOM`; that branch calls `0x4feaf0` to construct a car using the player
and event context. In the two local `0x34a11` chunks, 672 of 679 listed
opponents in the first and all 18 in the second use the `RANDOM` hash
`0x7710f0e0`; their record mode bytes are 1 or 3. This explains why the
host's parsed preset key alone is insufficient to determine each opponent's
retail performance class. The current opponent class-0 fallback remains an
approximation.

The `RANDOM` constructor itself has additional variability: absent its
configured overrides, `0x4feb93–0x4fec29` chooses a list of 26 entries or a
three-entry list according to vehicle/event fields, allocates a pointer
array, and swaps entries using `0x43c1c0`. It then evaluates candidates using
the supplied context. The visual opponent chosen by the current host setup is
therefore not evidence that retail selected the same configured car or class.

The repository already has the corresponding bounded contact arithmetic:
`ct_bump` implements the surface adjustment and `ct_ground_distance` handles
the height projection and fallback in `src/contact.c`; `tools/drive_stage5_test.c`
exercises the override and steep-normal cases. These routines belong to the
separate Stage 5 path, so their existence does not establish that the legacy
drift adapter currently exports the four retail surface values.

The raw relative-branch scan was extended to targets inside
`0x56eab0–0x56ed3f`, looking for entry into the middle of those routines.
Apart from the five known `0x56ed10` dispatcher calls, the only outside
candidates target row construction at `0x56ebe0` (`0x5f7a81`, `0x5fc3b9`).
No outside direct call or jump into another interior address was found in the
same scanned range. Indirect control flow and inlined writes remain outside
this check.

The other angle gate, `0x56c96d–0x56c97b`, compares race-object `+0x14`
with the maximum previously seen at drift object `+0x30`. A writer at
`0x5f7e5a–0x5f7e71` calls `0x5ee9b0`, adds a signed byte from race
`+8`, and stores the result into race `+0x14` and `+0x20`; its enclosing
routine `0x5f7c30` is called at `0x5fc476` and `0x6016d1`. The helper
normalizes or wraps position using track values (`0x5ee9b0–0x5eea36`).
The host has a separate gate-chord progress estimate in
`world_race_progress_value`; its normalization and traversal have not been
shown equivalent, so the existing neutral `angle_gate` remains qualified.

The input to `0x5ee9b0` comes from vehicle `+0x8f8`, scaled by 100 at
`0x5f7c5d`. That field aliases `+0x20` in the embedded route-tracking object
at vehicle `+0x8d8`, constructed by `0x5da2f0` at `0x6042cb`. Its updater
`0x5da330` calls `0x5d9e30` after a position-change threshold. The latter
sets the field to zero if it cannot find a route (`0x5d9ed9`); otherwise it
selects a route segment, including connected-segment and alternate-route
comparisons (`0x5d9efa–0x5da0b3`), and stores a normalized value at
`0x5da225`. This is a route-derived quantity with stateful selection, not
merely the current checkpoint-chord fraction. The host's `N2Path` carries
only point coordinates, and its race progress uses the separate `WRace` gate
state, so those representations alone do not establish this gate's retail
input.

Correction to the controller-byte investigation above: the full offset
search also finds a nonzero writer at `0x602678`. The writer's receiver comes
from the array at `0x8900b4`; the controller constructor `0x5f1670` inserts
its own pointer into that array at `0x5f1718`, so this is the same object
whose `+0x248` byte is read by `0x56dee0`. The update loop calls `0x602650`
at `0x60a247`. It passes the prior byte to `0x600710`, then replaces the byte
with the helper's nonzero result.

`0x600710` uses the embedded route tracker, its route direction at vehicle
`+0x900/+0x904`, the vehicle heading at `+0x40c`, and, at sufficient speed,
the vehicle motion direction at `+0x70/+0x74`. Its angle constants at
`0x7a5574/+0x7a5578` are both 110 degrees, and the 10-degree value at
`0x7a557c` gives the previous-state path hysteresis. It also checks route
region types via `0x5ded10`, forward speed against 10 mph, and vehicle state
`+0x424`. Thus the previously unmodeled byte is a stateful route-direction
condition; the host's backward-velocity test covers the other disjunct, but
cannot reproduce this byte without equivalent route and region tracking.

In that helper, spatial type 0 immediately clears the flag, while type 1
supplies a direction from region `+0x0c/+0x10`; types 2 and 3 invoke the
reset handler and can also clear it. A follow-up walk using the same bounded
`0x3414a` parser over all 113 local Paths files found no type-0, type-1, or
type-2 records; 65 files contain type 3, with two distinct records across the
set. This is a local asset observation, not proof that other runtime data
cannot supply the missing types. Even when none is present, matching the
remaining test still requires the route tracker's direction and vehicle state.

`rr_drift_wrong_way_geometry` captures the geometric tail of `0x600710`
with 16-bit-turn inputs: both angle cutoffs are 20024 units, the previous
state adds 1820 units to each comparison, speed at or below 10 mph retains
only an already-set flag, and a new flag at higher speed also requires
vehicle state at least 4. Host tests exercise both angular boundaries,
hysteresis, speed, state, and angular wrap. The helper is deliberately not
wired into scoring: the retail route direction, region override/reset side
effects, and vehicle state still need equivalent inputs.

The local refinement at `0x5d5a00` uses the selected 24-byte node's `+8`
segment index to locate a 220-byte `0x34149` record, then checks the two
adjacent node intervals within that segment's `+0x1c..+0x1e` range. Its
`0x5d4e30` helper measures XY distance to each interval, including endpoint
cases, and supplies a nearest endpoint index. This refinement precedes the
connected/alternate segment selection above. The corresponding host `N2Path`
loader discards those segment indices and segment records, so reconstructing
this tracker requires retaining source topology rather than just its XY list.

The legacy adapter no longer converts a missing support mask into four
non-default surface IDs with a zero reference speed. Retail `0x56ca80`
counts the independent surface-query outputs, and the query's no-surface
fallback is ID 1. The adapter now leaves this factor neutral for both support
states until it has the four actual surface results; this is still an
approximation for non-default surfaces. A host test checks that support alone
does not change the score factor.

The progress normalizer's endpoint indices at `+0xbf6/+0xbf7` are written
in `0x5ee679–0x5ee8a7`. Forward setup looks up `ForwardStartLine` and, when
a finish line is configured, `ForwardFinishLine`; the reverse branch uses
`BackwardStartLine`. The shared marker helper `0x5ee4f0` initializes a route
tracker at the found marker via `0x5ded90`, stores its `+0x20` multiplied by
100 in the indexed `+0xbf8` table, and returns that index. Thus the endpoints
are themselves derived from the same route tracker as the vehicle, rather
than simply numbered checkpoint gates. Marker lookup has a fallback branch
when a named marker is unavailable.

There is an existing source for part of the needed topology: the temporary
AI course builder `race_route_topology` reads both `0x34148` and `0x34149`,
validates segment ownership and ranges, and builds a graph. It then discards
the records and retains an event-outline route for driving, so its output is
not the stateful retail tracker. `race_load_grid_named` also reads the marker
chunk but deliberately skips start-line markers; a future progress tracker can
reuse these asset formats while preserving the original segment and marker
state.

For the candidate-state selector's virtual `+0x50` call, the vehicle
constructor stores a `0x5eb930` object at vehicle `+0x2c`
(`0x60445e–0x60446a`). Its constructor installs vtable `0x7a5ca8`; that
vtable's `+0x50` slot is `0x404800`, which returns false. This establishes
the default object's result, subject to later replacement or vtable changes;
it does not by itself establish the candidate's final `+0x28` state, since
the selector and setter have the other branches documented above.

The `+0x5c0` condition in the candidate-state setter is a collision-query
availability flag rather than an observed support bit: `0x5f6cd0` calls
`0x5e68d0` with the vehicle position and sets the byte according to whether
the query object at vehicle `+0x5c4` has a non-null `+8` pointer
(`0x5f6ce8–0x5f6d00`). On transition to null it resets all four wheel
surface values to 1 (`0x5f6d10–0x5f6d28`). This further limits any attempt to
map the setter directly to the host's per-wheel contact mask.

The embedded tracker's update threshold has a participant-specific default.
Its constructor clears `+0x38` (`0x5da321`), while vehicle construction sets
its alias `+0x910` to 16.0 when participant type is 3 (`0x6043c4–0x6043cd`).
`0x5da330` compares the sum of absolute XY displacement with that value
before updating. Other writes through aliases or later state changes are not
excluded; this identifies the initialization path, not every possible value.

At `0x5da18e–0x5da210`, the route tracker normalizes the XY vector produced
by `0x570640` through `0x43ce50`, conditionally reverses it based on the
selected segment's direction value `+0x7c`, and stores it at tracker
`+0x28/+0x2c` (vehicle `+0x900/+0x904`). The normalization helper uses
`(1,0)` for a zero-length vector. This is the direction consumed by the
wrong-way calculation; choosing the matching segment and reproducing
`0x570640` are still necessary before feeding it to the host rule.

`0x570640` is not a straight nearest-node tangent: it selects an interval,
computes its fractional parameter through `0x5704a0`, and passes control
points to `0x570440`. The latter constructs `[1,t,t²,t³]` and applies a
64-byte coefficient matrix at spline object `+0x28` through `0x43c9b0`, then
applies the resulting coefficients to the control points. Boundary cases can
construct an extended four-point window. Replacing the tracker direction with
a raw chord would therefore be a separate approximation.

The spline's default coefficient storage is initialized by `0x56ffa0` and
selected when `0x57a300` receives a null coefficient pointer; `0x5d5090`
uses that constructor for route segments. Its derivative matrix is the
one indexed by the `1` passed at `0x5da171`. The host helper
`rr_drift_route_tangent` evaluates this four-control-point XY derivative,
normalizes it with the zero-vector fallback, and applies the direction sign.
Host tests cover a curved interval, reversal, and a degenerate vector. It is
not connected to the drift gate: retail's interval, control points, and
segment selection still need to be supplied by a matching tracker.

The spline parameter is found by `0x5774c0` at `0x5da137`, seeded with the
selected node index and a `0.05` tolerance. Its iteration evaluates both
spline position and first derivative (`0x577520–0x577551`) and tests their
relationship to the query point, with a bounded iteration counter. The
separate host tangent primitive assumes that parameter and the four control
points have already been selected; it does not approximate this search.

In that search, the error is the query-to-spline displacement projected onto
the normalized first derivative (`0x57758d–0x5775b3`). It starts with a
maximum parameter step of 1, estimates a slope from the preceding step and
error when available, clamps each step, and halves the maximum after a step
changes sign (`0x5775d1–0x5776cb`). The loop is bounded by the initialized
`0x3e6` counter. A zero derivative or zero estimated slope exits early. These
termination and step rules matter near bends and endpoints; an unconstrained
nearest-point search would not automatically reproduce the retail result.

The signed byte added to normalized progress is updated when the tracked
position crosses the indexed finish boundary: `0x5f7ce6–0x5f7cf5` increments
it on the forward crossing, while `0x5f7e17–0x5f7e31` decrements it on the
opposite crossing with a bound derived from the previously reached count.
Those updates occur in the same routine before the normalized value is stored.
A matching progress gate therefore also needs the boundary-crossing state,
not just the current spline position.

A raw little-endian pointer scan of the installed executable found no literal
occurrence of `0x56eab0`, `0x56ed10`, `0x56d620`, or `0x56d500`. Alongside
the relative-branch census above, this rules out a straightforward static
function-pointer table containing those four entry addresses in that file.
It does not exclude computed pointers, runtime writes, other entry points, or
inlined state transitions, and does not by itself identify row 2's producer.

A further linear def-use check searched the full disassembly for a register
loaded from an object `+0x1d4` (the race object's score-manager field), then
an access to that same register at `+8` within the next 20 instructions,
which would directly select row 2. It found no such sequence. This narrow
pattern does not follow register copies, indexed addressing, longer paths, or
other objects that happen to use `+0x1d4`, so it is supporting evidence only.

The same bounded scan was repeated for the indirect route through race
`+0x1d8`: load that pointer, load its first word (the drift object's saved
score-manager pointer), then access the resulting register at `+8`, with at
most 20 instructions between each step. No match was found. Register copies,
indexed access, and longer or inlined paths remain outside the pattern.

The segment direction/scale `+0x7c` is initialized by `0x5d52c0`: it stores
the supplied scale for one ordering and its negation for the reverse branch
(`0x5d52f3–0x5d5313`). The same routine updates node `+0x14` from evaluated
spline values using this signed scale and segment base. Its route-assembly
caller therefore determines both the tangent sign and progress direction.

The opponent candidate shuffle's `0x43c1c0` reads and advances the shared
state at `0x7ea624`, returning the old state's remainder modulo the requested
candidate count. Other calls to `0x43c1c0` and `0x43c1f0` also advance that
same state, and `0x581765–0x58179f` can replace it during setup. Thus knowing
the opponent record and candidate list does not determine the shuffle
without the actual state and intervening calls. The selection loop
`0x4fec2b–0x4fece4` then retries candidates with a growing rating tolerance;
the chosen candidate's constructed tuning still determines its class.

A companion pattern looked for scaled-index (`base + register*4`) accesses
within 20 instructions of the direct race `+0x1d4` load; it found no match.
This does not follow aliases or other ways to obtain the score-manager
pointer, and so is not a proof that dynamic row indexing is absent.

A separate scan for `JDLZ` headers inside installed `TRACKS` files found 55
size-bounded version-`0x1002` streams, all in `LOC4DYNTEX.BIN`. All 55
decoded with the existing local codec; none contained a size-bounded
`0x3414a` signature. This covers those embedded JDLZ streams, not other
compression formats or payloads outside the installed assets.

The corresponding scan found three version-`0x1001` HUFF streams in the same
file. All three decoded with the existing codec when the 16-byte header was
included in addition to the stated compressed payload length; no size-bounded
`0x3414a` signature appeared in their output.

The embedded-stream scan also decoded 217 JDLZ and 28 HUFF streams in the
installed `GLOBAL` bundles and 153 JDLZ streams in `FRONTEND` bundles,
using bounded headers and a 64 MiB decoded-size cap. None contained a
size-bounded `0x3414a` signature; no candidate stream in these folders
failed decoding. This does not cover the many compressed car and wheel
textures or unknown compression formats.

The remaining `CARS` bundle scan used the repository's C decoders for 2,272
JDLZ and 55,983 HUFF streams, including wheel assets, subject to the same
bounded-header and 64 MiB limits. Every candidate decoded. Eleven bounded
`0x3414a` byte signatures occurred inside vinyl streams, but all declare a
zero-length payload and therefore contain no region records. This is a byte
signature census, not proof that arbitrary nested or other-format streams
cannot contain route data.

`rr_drift_route_find_parameter` now models that search for the open XY route
spline, using caller-supplied prepared controls, linear endpoint extrapolation,
and the traced 998-iteration limit and adaptive step. Host guards reject
nonfinite inputs and bound the parameter to avoid unsafe integer conversion;
these are host constraints, not claimed retail behavior. Tests cover a curved
projection, a straight interior point, extrapolation, and a zero derivative.
The caller still needs the retail segment selection and prepared endpoints;
this primitive is not yet connected to scoring.

When `0x5d9e30` has no cached route node, it calls `0x5d57a0` for an active
route node. With a cached node it repeats that search when the XY distance
from the previously tracked position exceeds 128 metres (`0x5d9e73–0x5d9eb2`,
constant `0x784540`). In the active-route branch, `0x5d57a0` walks selected
segment lists, requires a prepared spline pointer at segment `+0xa8`, checks
the segment bounds, then compares XY distances to its node range. The
cached-node and active-segment constraints are inputs to the subsequent local
and connected-segment refinement; a global nearest node alone is insufficient.

Spline endpoint controls are prepared during selected-route assembly. In
`0x5e48e2–0x5e4b20`, the preceding and following selected segments provide
endpoint difference vectors, with each neighbor's direction selecting which
end is used. Those vectors are added to the current segment's stored endpoint
positions and passed to `0x5d5090`; a missing neighbor leaves that endpoint
argument null. `0x5d5090` copies the current segment's node XY values into its
control array and uses the supplied or fallback endpoints. Thus the same raw
node range can yield different boundary controls depending on route assembly.

For an alternate node, `0x5d9f6b–0x5d9fbb` and
`0x5da046–0x5da098` add 1 to its geometric distance and add
`max(0,(abs(route_delta)-40)*0.25)` before comparing it with the current
candidate. `route_delta` comes from `0x5d5cd0`, which applies wrap correction
when the route manager's loop flag is set. The link branch examines up to
three node links at `+0x0c/+0x0e/+0x10`, subject to the target segment having
a prepared spline. These penalties and loop state must accompany the nearest
node search to reproduce a branch choice.

The selected-route list itself is built by `0x5e5bb0`: for successive event
outline points it finds nodes and their owning segments, chooses an initial
direction from the outline and node vectors, then calls the recursive segment
search at `0x5d53d0`. That search checks segment eligibility, avoids repeated
segments, bounds traversal depth and accumulated length, and compares
successful alternatives before the caller appends segment pointers and
direction bytes (`0x5e5dbd–0x5e5e7d`). The host AI graph builder also uses
the outline, but its graph search and pruning are not established as this
retail search.

The segment graph's raw link layout is now identified. `0x5d5630` reads
counts at segment `+0x22/+0x23`, then for each group walks eight-byte records
starting at `+0x24/+0x44`. It resolves each record's `u16` segment index at
`+0` into the runtime pointer at `+4`; `0x5d53d0` reads the direction byte
at record `+2` during traversal. A local scan of 105 installed Paths files
with `0x34149` found 2,923 segment records and 6,100 links; both group counts
were at most four, all indices were in range, and all direction bytes were 0
or 1. This establishes the source adjacency and direction fields, while the
retail route search's remaining filters still govern which links are usable.

Segment event eligibility is checked by `0x5d4f60` before the recursive route
search. Bytes `+0xac/+0xad` are allowlist and denylist counts, and the shared
`u16` ID list starts at `+0xae`. A nonempty allowlist admits only listed IDs;
otherwise a nonempty denylist excludes listed IDs; two zero counts admit all.
The host helper `rr_drift_route_segment_allowed` implements this rule with
host tests. In the 105 local files, 2,911 of 2,923 segment records have both
counts zero and 12 have nonempty allowlists; no denylist was present. The
helper is not yet connected to a retail-equivalent segment search.

A second route eligibility condition depends on barrier state. `0x5d53d0`
reads a signed count at segment `+0xbc` and signed 16-bit indices at
`+0xbe`, rejecting the segment if any referenced 36-byte `0x3414d` record has
byte `+0x10` set. `0x5d5010` sets that byte when the hash of a supplied name
matches a record's hash list; its setup callers construct names including
`BARRIERS_%d`, `PLAYER_BARRIERS_%d`, and `BARRIERS_CAREER%d`
(`0x5780e4–0x578296`). A local scan of the same 105 Paths files found 4,395
such segment references, all within their `0x3414d` record counts; 1,337 of
2,923 segments have at least one. Matching active barrier state is therefore
necessary for the retail traversal filter, even though the host now has the
separate event-ID rule.

The host does have scenery-group selection in `src/world_scenery.h`, including
numeric `BARRIERS_` and `PLAYER_BARRIERS_` names. Its own comment describes a
conservative preview policy and excludes career/demo closures in isolated
races. It does not expose the retail `0x3414d` active-byte table or all
career/direction choices, so its visible-geometry selection alone is not a
verified replacement for the route-search barrier filter.

In `0x3414d` records, `0x5d5010` reads the name-hash count at `+0x11` and
hashes at `+0x14` in four-byte steps, setting bytes `+0x10/+0x12` on a match;
`0x5d4fe0` clears the active byte `+0x10` before setup. Across 113 local
Paths files, all 118,729 record occurrences begin with `+0x10 == 0`, and their
hash counts are between one and four. The other byte `+0x12` is already set
in many source records, so it must not be conflated with the runtime active
byte used by the traversal filter.

For each of the 105 numeric local Paths files, an offline calculation marked
`0x3414d` records whose hash lists contain that file's `BARRIERS_<id>` or
`PLAYER_BARRIERS_<id>` name. Those names marked 3,763 record occurrences in
aggregate, but none of the file's segments referenced a marked record. This
is limited to those two names and the file-name event ID; career barriers,
other runtime group names, and mismatched loaded event/path combinations are
not covered, so it does not eliminate the barrier filter generally.

The target-segment case of the recursive route search now has a host primitive,
`rr_drift_route_find_path`. Given resolved directed links, per-segment event
filters and barrier states, it visits the direction-selected group, avoids
repeated non-target segments, and retains the first least-cost successful
path. It preserves the retail ordering in which the target is accepted before
the non-target cost/depth checks. Host tests exercise competing paths,
direction, event filters, barriers, the cost boundary, and depth. The host
adds finite/nonnegative cost validation, starts with an empty visit list, and
requires its caller to prepare links and barrier state; it is not wired into
race setup or scoring, and does not model `0x5d53d0`'s null-target branch.

The path search adds each segment's stored float at `+0x64`. Across the 2,923
local event segment records, every value was finite and nonnegative. Only 935
were within 0.01 metres of the sum of their node-to-node XY chord lengths;
for example, one `Paths4601.bin` segment stores 351.024 versus 348.642 metres
of chords. Recomputing cost from the host's raw polyline is therefore not an
exact substitute for this field. The host primitive accepts the stored cost
from its caller and rejects invalid or negative values.

The node bytes at `0x34148 +0x0a/+0x0b` control when that refinement
considers alternatives. If `+0x0a` is `0xff`, it skips these branches.
Otherwise `0x5d9f12–0x5d9f2d` compares twice the current node-interval XY
distance with unsigned `+0x0b`: at or above that upper value it searches for
another node within 128 metres; below it, `0x5d9fc9–0x5d9fdd` compares the
same doubled distance with unsigned `+0x0a` and considers linked nodes only
at or above that lower value. An offline walk of 18,064 local node records
found the `0xff` lower sentinel in 2,084 records. These bytes are not simply
opaque flags in this use; their comparison scale is half a distance unit.

`rr_drift_route_alternative` implements these three outcomes for a supplied
finite interval distance, with host tests at both inclusive boundaries and the
`0xff` sentinel. It is not connected to scoring while node and interval
selection are still being reproduced.

`rr_drift_route_alternative_cost` also exposes the traced alternate distance
penalty for a caller-supplied wrapped route delta. Boundary tests cover zero
penalty at 40 and the signed-delta case; the route-manager wrap itself remains
a separate input.

`0x5d5cd0` subtracts the two route positions and, for a loop, adds one route
length below the negative half-length or subtracts one above the positive
half-length; equality is unchanged. Route setup writes the length and its
half at manager `+0x18/+0x1c` (`0x5e5eec–0x5e5f0b`).
`rr_drift_route_delta` implements this single-wrap operation, with tests for
both directions, the boundary, and a non-loop route.

`rr_drift_route_nearest_node` and `rr_drift_route_interval` now model the
local XY interval/endpoint refinement from `0x5d5a00` and `0x5d4e30`,
including the 9,999,999 initial distance bound and degenerate intervals.
Tests cover each adjacent interval and the zero-length case. The helper
returns failure for an invalid or single-node range; it still needs the cached
node and selected segment from the retail route state before it can feed the
alternative search.

A broader linear alias scan starts at all 60 matching register loads from
`+0x1d4/+0x1d8`, follows register-to-register copies and the drift object's
first-word manager pointer for up to 80 instructions, and looks for a manager
`+8` row load. It found no matches. The scan stops at returns and unconditional
jumps and does not model stack spills, indexed loads, indirect calls, or
control-flow joins; unrelated objects sharing those offsets are included.

`rr_drift_route_choose_candidate` applies the alternate-node penalty in
encounter order to already prepared candidates, skips the `0xff` node gate,
and retains an improved candidate's penalized distance and route position for
subsequent comparisons, as the linked-node loop does. A host test covers
loop wrapping, a skipped sentinel, and a later improved candidate. Finding
and preparing the candidates remains the caller's responsibility.

`rr_drift_route_prepare` now constructs the XY control array from a segment's
nodes and stored endpoints, accepting the optional neighboring controls
prepared by the route assembler. Without an override it applies the endpoint
extrapolation at `0x5d5191–0x5d51c7` and `0x5d51ee–0x5d522b`.
Host tests cover both supplied and fallback endpoints and the output-capacity
guard. Selecting neighboring segments and producing their controls remains a
separate step.

`0x5d5090` calls `0x5778d0` with 16 samples per spline interval. The latter
walks control points, stores the accumulated distance in each point's W
component, and sums distances between consecutive sampled spline positions
(`0x577900–0x577a2c`). For these route controls Z is initialized to zero.
`rr_drift_route_distances` implements the XY calculation for supplied prepared
controls, with bounded host input sizes; tests cover straight and curved
intervals. This supplies the control-distance data, but route progress still
needs the selected segment's scale, base, and assembled route length.

At `0x5da1bf–0x5da225`, the tracker evaluates the spline W component at the
selected parameter, subtracts segment `+0x70`, applies direction/scale
`+0x7c` and base `+0x74`, then divides by the assembled route length.
`0x5d5090` sets `+0x70` from the spline at parameter 1. The host
`rr_drift_route_progress` implements this normalized calculation from sampled
W controls and caller-supplied route values; tests cover forward and reverse
scale and reject a zero route length. The remaining route-assembly and marker
state is still required before it can feed the scoring gate.

`rr_drift_marker_progress` now implements `0x5ee9b0` and the subsequent
signed lap addition. Distinct start/finish percentages use their ratio, with
one subtraction when it exceeds one; equal endpoints use the percentage
delta, the loop's single wrap, and a negative-delta adjustment. Host tests
cover forward and reverse endpoints, ratio wrap, and equal-endpoint loops.
The tracker-derived marker values and crossing count are still inputs, so the
helper is not yet attached to the live scoring adapter.

The route and marker primitives live in `src/drift_route.h`, included by the
race rules for the host tests. They do not yet constitute an attached retail
route tracker; the remaining input and state requirements are described above.

`rr_drift_route_nearest_active` models the active-segment node search in
`0x5d57a0` for an ordered, caller-supplied list of bounds and node ranges.
The first encountered node in an intersecting box establishes the best distance even if
it exceeds the initial radius; later nodes must be closer. A host test covers
that detail and selection of a later active segment. The host still needs to
construct the same ordered active segment list and bounds from route state.

The `0x34149` segment bounds used by that search are four floats at
`+0x98..+0xa4` (minimum XY, maximum XY). All 2,923 segment records in the
105 local event Paths files had finite bounds containing every node in their
recorded range. The runtime search still uses the stored bounds and its
current best-distance margin, not just this observed containment property.

`rr_drift_route_update_due` and `rr_drift_route_reacquire` expose the traced
Manhattan update gate and 128-metre cached-node refresh decision. Host tests
cover the inclusive update threshold, strict refresh threshold, and absent
cache. Their inputs are still supplied by the future route tracker.

`tools/drift_route_source_test.c` makes the sampled-length audit repeatable:
it prepares each local event segment's fallback controls, samples at the
retail 16 subdivisions, and compares the node-span length with segment
`+0x64`. The host test checked all 2,923 installed vectors with no failures
at a 0.01-metre tolerance; the largest observed error was 0.001221 metres.
It is included in `make tests` and does not execute the game.

`rr_drift_route_decode_segment` now reads a bounded `0x34149` record into the
host route structures, validating node ranges, finite bounds/cost, directed
link indices, event IDs, and barrier references. The caller supplies the
current `0x3414d` active-byte table; the decoded segment remains inactive
until route assembly selects it. The source test decodes all 2,923 installed
segments, and focused tests cover a blocked link and malformed direction.
This reader does not yet load the assembled race route or supply scoring.

A full-disassembly offset scan for byte stores at `+0x10`, narrowed to uses
within 45 instructions of loading the `+0x49c` group-table pointer with the
same base register, found the reset at `0x5d4ff6` and the hash-match set at
`0x5d506d`. `0x5d5456` reads that byte. This pattern does not follow register
copies, stack spills, or other aliases and therefore is not an exhaustive
proof of every possible write.

A companion `0x34148` census over the 105 event Paths files found 18,064
nodes and 19,409 nonempty node links. Every node's segment index and every
nonempty signed link index were within their file's segment and node counts,
and all XY and stored `+0x14` values were finite. This is a local asset
validation, not a substitute for validating input when loading other files.

The eight installed `TrackPosMarkersAll.bin` files contain 121
`ForwardStartLine` records, 99 `BackwardStartLine` records, 43
`ForwardFinishLine` records, and 36 `BackwardFinishLine` records. Their
record `+0x0c` values are 0 for starts and 1 for finishes in this local
census. The marker helper can additionally match that field when its caller
supplies a selector (`0x5ee53b–0x5ee574`), so choosing solely by name and
track ID does not cover every branch.

If a requested marker is absent, `0x5ee4f0` stores its nonnegative fallback
percentage and returns its table index; a negative fallback instead returns
`-1`. The start lookup uses 5.0 as its fallback. When a separate finish is
requested, the fallback is start plus 95.0, with one subtraction of 100 only
when the result exceeds 100 (`0x5ee4f9–0x5ee524`, `0x5ee710–0x5ee73b`,
`0x5ee850–0x5ee876`). Otherwise setup copies the start index as the finish.
The fallback marker position output remains zero when no marker is found.

Marker lookup `0x5d85d0` matches the name hash at `+8` and, when nonzero, the
current track ID at `+0x24`; it returns the requested matching occurrence.
`0x5ee4f0` starts with occurrence zero, then, for a nonzero selector, walks
all matching occurrences and retains the last whose `+0x0c` equals that
selector. If none matches the selector, the initial occurrence remains the
fallback. A zero track ID acts as a wildcard in the lookup.

The full `+0x120` offset search also finds floating-point stores at
`0x5ab38f–0x5ab3b6`. Their enclosing routine `0x5ab190` is reached by
`0x5ab880`; the latter is vtable entry `0x7a25cc` in the object constructed
at `0x5b7102–0x5b7107`. The angle gate instead follows vehicle `+0x3c` to
the `0x5aec20` object whose constructor installs vtable `0x7a2470`. These
same-offset stores belong to a different constructed object path, so they do
not establish another writer of the gate's collision counter. Other aliases
still require separate evidence.

The host route reader now also validates `0x34148` nodes, derives barrier
active bytes from caller-supplied group-name hashes, and selects marker rows
using the traced name/track/slot order. Segment decoding now checks its input
length and documents the caller-owned event-ID storage. The source test
validates 18,064 nodes and the two event-named barrier groups across the 105
local event files, in addition to the 2,923 spline-length vectors. Focused
tests cover malformed nodes and groups, active-byte reset, and marker slot
fallback. Runtime selection of all barrier names and the assembled route is
still separate.

`rr_drift_route_prepare_selected` prepares spline endpoints from an ordered
selection. At `0x5e4956–0x5e49c6`, the preceding segment contributes its
first forward edge when reversed, or the negative of its last edge when
forward. At `0x5e49e2–0x5e4a45`, the following segment contributes its
first edge when forward, or the negative of its last edge when reversed. The
current segment's direction chooses which stored endpoint receives each
vector. Open routes omit the missing neighbor; loops wrap to the other end.
Host tests cover both directions, open endpoints, and loop wrapping. The caller
still has to construct the ordered selection and supply the segment nodes.

`rr_drift_route_append_path` models the main route's append loop at
`0x5e5e04–0x5e5e8a`: it skips the immediately preceding segment and, for a
loop, the first segment; another repeated segment fails assembly. Earlier
entries appended during that call remain on failure. Host tests cover overlap,
loop closure, repeated segments, and the host capacity guard. Outline-node
selection and the full route setup are still separate.

`rr_drift_route_initial_direction` implements the first outline pair's
direction choice at `0x5e5c9e–0x5e5d7a`. It compares normalized outline and
node edges, using the previous node edge when the selected node is the last
in its segment; `0x43ce50` substitutes `(1,0)` for a zero-length edge. A
strictly positive dot product selects direction 0, otherwise direction 1.
Tests cover both signs, a perpendicular last-node edge, and degenerate edges.
The nearest-node lookup and outline input remain caller-supplied.

For outline setup, `0x5e5c70–0x5e5c7a` and `0x5e5d8e–0x5e5d9c`
call `0x5d57a0` with its active-only argument clear and radius `-1`.
That branch walks every segment in table order, without checking its spline
pointer, applies the stored bounds, and then compares each segment's nodes
(`0x5d58fa–0x5d59a5`). The existing nearest-active primitive can model this
search if its caller supplies all segment bounds in table order with their
active flags set; node-to-segment ownership is still needed afterward.

`rr_drift_route_place` implements `0x5d52c0` for prepared distance controls:
the segment length is the difference between the last and first node's W
values, multiplied by the supplied scale. Forward segments use the supplied
base and scale; reverse segments use the resulting end as base and negate
the scale. Node `+0x14` values follow from those values and the first node's
W origin. Tests exercise both directions and the host input guard. The caller
still has to choose the selected route and accumulate its segment bases.

For the contact filter's matrix value, the source of one copy is now traced
through the update pair. `0x5a2a60` passes owner `+0x30`'s `+0x50` block
to `0x59b9b0`, which copies it to owner `+0x20`'s `+0x30` block
(`0x5a2aac–0x5a2ac7`, `0x59b9cd–0x59b9df`). Later `0x5a2b60` copies that
source block back to owner `+0x30`'s `+0x50` (`0x5a2b6c–0x5a2b6e`,
`0x5a2c53–0x5a2c5b`). Both `0x5ab0a2` and `0x5ab52f` call the latter after
their update loops. This identifies the transfer cycle, not the intervening
matrix evolution or an equivalent host orientation value.

Each of those loops also calls `0x5bb0d0` in place on owner `+0x20`'s
`+0x30` block immediately before the copy-back. That routine normalizes a
three-component vector, forms a cross product with the next vector,
normalizes that result, and forms a second cross product before writing the
three vectors and homogeneous matrix terms (`0x5bb0d0–0x5bb18e`). This
identifies an orthonormalization step, but not every preceding update to the
block or its correspondence to the host's orientation.

Route placement's base is not simply the sum of the preceding selected
segments. For each selected segment, `0x5e4b00–0x5e4b3c` constructs a
temporary tracker at the segment's direction-selected stored endpoint and
passes tracker `+0x24` as the base to `0x5d52c0`. The tracker constructor
`0x5ded90` initializes that field to zero and calls `0x5d9e30` for
finite endpoint coordinates, including the initial zero position. If no active route node is
found, `0x5d9ed9` leaves the base at zero; otherwise `0x5da1bf–0x5da217`
stores the unnormalized spline position in `+0x24` (and divides it by the
manager route length for `+0x20`). This lookup uses the active route state
available during assembly. A cumulative host base would therefore need
separate evidence before replacing that lookup.

The placement pass returns the final selected segment's `+0x84` end value
on the x87 stack (`0x5e4b41–0x5e4b68`); an empty selection returns its
initial zero. Main-route setup calls it with scale 1, stores the result in
manager `+0x38` and `+0x40`, and uses it as the route length
(`0x5e5edc–0x5e5f05`). For an auxiliary path, setup first places it with
scale 1, computes a scale from the desired attachment interval divided by
the resulting interval, and places it again with that scale
(`0x5e60a6–0x5e60f8`). The endpoint tracker lookup is still performed for
each segment on both passes; this does not establish a cumulative-base rule.

Route setup enters `0x5e5bb0` through `0x5e6a40`, which first calls
`0x5d5390` to find the requested event ID in the manager's 0x110-byte outline
records. A missing record returns failure before assembly. The assembler walks
successive outline pairs in stored order, or from the final point backward
when its reverse argument is set (`0x5e5c2e–0x5e5c6c`). It uses the last
selected direction after the first pair and supplies maximum depth 10 and
initial cost bound 9,999,999 to each target-segment search
(`0x5e5d7c–0x5e5de9`). `rr_drift_route_outline_pair` implements the pair
ordering with host tests for both directions and invalid indices; loading and
assembling the complete route remains separate.

The direct caller at `0x57a6cb–0x57a6e2` supplies event ID from `0x89e7a0`
and sets the reverse argument exactly when `0x89e7a4` equals 1. Its preceding
branch uses a different setup call when `0x89e7b0` is zero, so this call does
not establish the route setup used in every mode.

`rr_drift_route_select_outline` combines the nearest-node search, initial
direction, target-segment search, and append rules for caller-supplied decoded
nodes, owners, bounds, graph, and outline. Tests cover forward and reverse
ordering and a blocked segment. It prepares the selected list only: barrier
names, route placement, tracker state, and runtime integration remain separate.

The contact update loop's call immediately before orthonormalization is
`0x5aa480` with receiver owner `+8`. It first calls `0x5a0d20`, then walks a
linked list of state objects. For each object it calls virtual slots `+4`,
`+0x0c`, and `+0x20`; the first gives the number of floats and the second a
destination pointer. The loop adds the corresponding values returned through
the first call, multiplied by its time-step argument, to that destination
(`0x5aa48a–0x5aa567`). This identifies an integration stage before matrix
normalization, but the list members and their virtual targets still need to
be tied to the matrix before its evolution can be reproduced.
`0x5a0d20` walks that same list and invokes each member's virtual `+0x18`
with its slice of the output array; virtual `+4` advances the slice by the
member's float count (`0x5a0d20–0x5a0d78`). The per-member `+0x18` targets
therefore determine the values used by the integration loop.

For the owner constructed at `0x5b6fc0`, this dispatch does include the
matrix-bearing object. The constructor creates it with `0x5a7f30`, stores it
at owner `+0x20`, and links its embedded `+4` node into the integration list
(`0x5b7048–0x5b7085`). Its vtable `0x7a20c4` supplies `0x5a80b0` at
slot `+4` (32 floats), `0x5a80c0` at slot `+0x0c` (object `+0x20`),
and `0x59c1e0` at slot `+0x18`. Thus the integrated slice includes the
matrix at object `+0x30`, starting four floats into the slice.

In that derivative routine, `0x59c39f–0x59c3a9` calls `0x59c120` with
destination output `+0x10`, object vector `+0xc0`, and matrix `+0x30`.
The helper writes the three matrix-vector cross-product derivatives at
output offsets `+0`, `+0x10`, and `+0x20`, and writes the remaining
homogeneous terms explicitly (`0x59c120–0x59c1d6`). The caller also copies
object `+0xa0` into the first three output floats. This traces one concrete
matrix derivative dispatch; the evolution and host correspondence of its
`+0xc0` vector still require investigation.

One writer of that vector is the same transfer routine: `0x59babb–0x59bac9`
copies its fourth vector argument into object `+0xc0..+0xc8`. The call at
`0x5a2aac–0x5a2ac7` supplies owner `+0x30`'s `+0xd0` vector as that argument.
The initialized 32-float integration slice ends before object `+0xc0`, so
the list's in-place addition does not itself update this vector. Other calls
to the transfer routine and indirect or aliased writes still need tracing.
The update's copy-back at `0x5a2cf5–0x5a2d1d` transfers object
`+0xc0..+0xc8` back to owner `+0x30`'s `+0xd0..+0xd8`. This is a second
transfer cycle alongside the matrix copy; it does not by itself establish
the source vector's evolution between transfers.

The object's slot `+0x1c` is `0x59c5f0`, invoked by the list walk at
`0x5a0d80`. That method writes object `+0xc0` through a call to `0x43c9c0`
using object `+0x80` and a temporary matrix derived from object `+0x30` and
one of two blocks selected by object `+0x158` (`0x59c71a–0x59c774`). It then
limits the resulting vector's magnitude to the value at `0x7a1b1c`
(`0x59c779–0x59c7cd`). This identifies another writer through an aliased
destination pointer, beyond literal `+0xc0` stores; the inputs and timing of
that list walk still need to be tied to the host.
Within the same integration slice, object `+0x80..+0x88` receives the
derivative copied from object `+0x120..+0x128` by
`0x59c3ce–0x59c3e8`. Therefore the vector used to derive `+0xc0` can change
during the integration pass, even though `+0xc0` itself lies outside the
slice.

For the `0x5b6fc0` construction path, owner `+8` initially has vtable
`0x7a2584`, with slot `+4` pointing to `0x5a4410`. The end of `0x5a2a60`
calls that slot twice (`0x5a2b43–0x5a2b4f`); `0x5a4410` walks the list and
calls each member's slot `+0x1c` (`0x5a4457–0x5a447b`). Thus this path
recalculates the vector during the transfer/update setup, subject to any
later vtable replacement. The list walk also invokes other members and the
virtual `+8` continuation, so this alone does not establish a standalone host
update order.

A full literal `+0x120` store search also reaches `0x59bc20`, which adds a
caller-supplied three-component vector to object `+0x120..+0x128`. Calls at
`0x5a35f9`, `0x5a36c2`, and `0x5a36ec` pass owner `+0x20` as the receiver;
the first and last supply a computed stack vector, while the middle supplies
zero. This is one producer of the integrated `+0x80` derivative, not a
complete account of all forces or aliases.

The accumulator has additional writers on this construction path. When
owner `+0x34`'s `+0x38` is not 1 and owner `+0x24`'s byte `+0x138` is
clear, `0x5a3410` checks owner `+0x34`'s `+0x424`. If it is less than 2,
`0x5a344a–0x5a34e0` adds the negative of object `+0xc0..+0xc8`, scaled by
object `+0x164` and a lookup evaluated at that vector's magnitude, to object
`+0x120..+0x128`. `0x5ab130` calls this routine conditionally at `0x5ab16e`.
That function is slot `+8` of owner `+8`'s vtable `0x7a2584`, so the
`0x5a4410` list walk can reach it through its continuation after visiting the
members (`0x5a448a–0x5a4490`).
The lookup object at `0x86b498` is initialized with three pairs at
`0x7fc8e0` (`0x77df60–0x77df6c`): `(0, 0)`, `(0.1, 0)`, and `(2, 20)`
in the local executable. `0x576790` clamps outside its endpoints and
interpolates between pairs. The vector and gates still need to be matched to
host state. The existing `body_opposing` law uses a 0.4 breakpoint and an
additional 0.5 magnitude gate; those differ from this local table and the
shown branch. Whether the two paths represent the same operation requires
further tracing before changing the host law.

Another writer is `0x59bb00`, which limits its first input vector's
magnitude and adds it to object `+0x110..+0x118`. It also takes the cross
product of the original first input and the second input, limits that result,
and adds it to `+0x120..+0x128`
(`0x59bb00–0x59bc0f`). The local executable's two limits are 1200 and 100,
respectively (`0x7a1ad8`, `0x7a1adc`). Its direct callers include the point-force path at
`0x59e8cc` and `0x59e906`, as well as `0x5ab829`. The latter uses receiver
`+0x14` of the object constructed at `0x5b7102`; the constructor passes
owner `+0x20` and stores it in that field (`0x5b70f7–0x5b7102`,
`0x5b0192–0x5b01ac`). Thus that call also reaches the matrix-bearing object.
`0x5ab540` is slot `+0x14` in that object's vtable `0x7a25b0`. It calls
`0x5a46a0` at `0x5ab86c`; this adds two
matrix-weighted terms and global offsets to the first two components of the
accumulator, preserving its third component (`0x5a46a0–0x5a4735`).

The slot `+0x1c` method also snapshots `+0x120..+0x128` into
`+0x140..+0x148` and clears the accumulator (`0x59c8ba–0x59c90c`). It may
then call `0x59bb00` with a force based on object `+0x160` and `+0x164`
(`0x59c912–0x59c96b`). The snapshot and reset occur inside the list dispatch
already described above; they make the order of force production and list
walks material to any host mapping.

The `+0x424` gate in `0x5a3410` is the same vehicle field discussed above,
not the similarly numbered field of the embedded subobject: the call to
`0x5b6fc0` at `0x5f48cb–0x5f48da` passes the vehicle as its first argument,
which that constructor stores at owner `+0x34`. Consequently the gate uses
the embedded subobject's `+0x3e4` four-byte count. `0x59f880` initializes
the four `+0x350` bytes to one and the count to four
(`0x59f8f0–0x59f939`); `0x592040` changes the count only when an indexed
byte crosses zero (`0x592040–0x592074`). Loading through `0x59f520`
recomputes the count by summing the four signed bytes
(`0x59f80d–0x59f837`). The `+0x424` member serialized within that same
subobject is vehicle `+0x464`, a different field. The `0x5a3410` threshold
therefore checks this count below two, but the equivalence of the four bytes
to host wheel contacts remains to be established.

The input to the `+0x80` producer also has a traceable geometry path.
`0x5a8790` transforms its `+0x90` vector by the matrix at its `+0xa4`
object's `+0x30`, adds the latter object's `+0x20` position, and passes
the result to `0x59d250` (`0x5a87a0–0x5a880d`). That helper calls
`0x5e7e70`, adds `+0x18c` to its result when the returned byte is set,
and otherwise substitutes the constant at `0x7a1ca4`
(`0x59d264–0x59d290`). It also uses `0x5d3ca0` and a matrix-vector dot
product before returning the value used by the bounds test. This identifies
additional dependencies of the four-byte count without equating it to the
host's grounded flag.

`0x5e7e70` jumps to `0x5e72e0`, which first refreshes the query at the supplied
position through `0x5e68d0`. If the query object's `+8` pointer is null,
it clears the caller's result byte and returns the input position's third
component (`0x5e72fc–0x5e734c`); `0x59d250` then replaces that return with
its fallback constant. The populated-query branch examines candidate geometry
instead (`0x5e734f` onward), so the no-query fallback is not a general
height result.

A full-disassembly search for stores at `+0x350` and `+0x3e4` finds
more than the setter and loader above. In the copy-back routine,
`0x5a2e45–0x5a2e8c` copies an indexed byte from owner `+0x24` into
the embedded subobject's `+0x350` array, incrementing or decrementing
`+0x3e4` on zero/nonzero transitions. Later in the same loop it also
copies that byte into another object's `+0x11c` (`0x5a2ee6–0x5a2ef2`).
Separately, `0x5a57dd–0x5a580d` copies each of four objects' `+0x11c`
bytes into the array addressed by its receiver's `+0x58`, again adjusting
the count on transitions. These stores need to be considered when mapping
the count to the host; the standalone setter is not its only runtime writer.

There are explicit non-contact-query paths as well. If the vehicle's
`+0x5c4` query changes from populated to empty, `0x5f6cd0` calls the setter
with value 1 for each of the four indices (`0x5f6ce8–0x5f6d28`). The
same transition also sets the corresponding `+0x354` values to 1 via
`0x592080`. Another setter, `0x5920b0`, writes an indexed `+0x350` byte
to 1 on its reset branch without adjusting `+0x3e4`
(`0x5920ec–0x59214d`). These paths prevent assuming that the count is
always the number of independently sampled ground contacts.

One source of an object's `+0x11c` byte is `0x59d160`, which copies its
first argument there. The four-entry loop at `0x5b0580–0x5b05a8` calls it
with each entry's `+0x80` value and receiver `+0xa0`; the source and
update order of those entries remain to be established. A geometry update
for the object constructed by `0x5a86c0` writes its `+0x80`: after the
`0x59d250` query and an added `+0x10` value, `0x5a8812–0x5a8867`
clamps against the limits at its `+0x14` object's `+0x14` and `+0x18`.
It sets `+0x80` to zero on the `+0x18` clamp branch and to one on the
other two branches. The construction loop at `0x5b5e25–0x5b5ee5` pairs
these objects with the four entries constructed by `0x5a8160`; the exact
dispatch and ordering still matter when relating this path to `0x5b0520`.
`0x59cf9f` and
`0x59d010` also set an indexed byte and an object `+0x11c` to 1 on a
geometry path. This is further evidence of shared state propagation, not
yet a complete equivalence to the host's grounded flag.

For the object constructed at `0x5b5cc0`, the ordering is more specific.
Its embedded interface has vtable `0x7a25d4`: slot `+4` is `0x5b04d0`
and slot `+8` is `0x5b0520`. The constructor appends each `0x5a8160`
object and then its paired `0x5a86c0` object to the interface's list
(`0x5b5ef2–0x5b5f36`). The latter's vtable `0x7a210c` has `0x5a8790`
at slot `+0x1c`. The slot `+4` method walks the list and invokes each
member's `+0x1c`, calls `0x5abb00`, and then dispatches its own slot `+8`
(`0x5b04d0–0x5b0517`). Thus the geometry update precedes the four-entry
`0x59d160` loop during this dispatch. The intervening `0x5abb00` can invoke
another list walk through `0x5a0d80` when `0x5a5e20` returns nonzero, a
per-entry fallback triggers, or the global `0x86b31c` branch is taken
(`0x5abb1e–0x5abbd9`). That walk invokes the members' slot `+0x1c` again,
so geometry can be refreshed more than once before the four-entry loop.
Other dispatch paths still matter when relating this ordering to host state.
This is a distinct construction case from the `0x5b6fc0` path above:
the vehicle setup switch calls `0x5b5cc0` at `0x5f47c5` and `0x5b6fc0`
at `0x5f48da`, storing either result in vehicle `+0x34`. The ordering just
traced therefore cannot be transferred to the latter implementation merely
because both are selected by the same setup routine.

The scale at matrix object `+0x164` used by `0x5a3410` has a concrete
configuration source. `0x59b940` copies the first float of the object at
matrix object `+0x14` into `+0x164`, and stores its reciprocal in `+0x168`
(`0x59b94c–0x59b970`). In the `0x5b6fc0` path, the constructor passes
owner `+0x2c` plus `0x110` to `0x5a7f30`, which saves that pointer at
matrix object `+0x14` and calls `0x59b940` (`0x5b7048–0x5b7054`,
`0x5a7f4e–0x5a7f62`, `0x5a8078–0x5a807a`). Vehicle setup supplies vehicle
`+0x20` as owner `+0x2c` (`0x5f48cb–0x5f48da`, `0x5b6ff8–0x5b7004`).
The same refresh is also called on owner `+0x20` at `0x5a29c7`. The source
configuration's writers and its correspondence to host state need tracing.
For the separate `0x5b5cc0` path, its `+0x54` input comes from
`0x5b5350` at `0x5f47ad–0x5f47c5`; that helper returns class object
`+0x30`. This constructor also passes its input `+0x110` to `0x5a7f30`
(`0x5b5d61–0x5b5d6d`), so the scale there is the effective class object
`+0x140` described above. In addition to the documented `0x5997e0` writer,
`0x5ac4f0` calls `0x5a6b50`, which may multiply the destination block's
`+0x110` by a configuration-dependent factor (`0x5ac53f–0x5ac542`,
`0x5a6b9e–0x5a6bb8`). The other path's vehicle `+0x20` pointer is also
initialized from `0x5b5350`: vehicle setup calls it
at `0x601152` and saves the returned effective block at vehicle `+0x20`
(`0x601144–0x60115a`). Thus both construction paths source the scale from
effective class object `+0x140`, initially vehicle-data record `+0x220`.
The host reads that record field as mass in `src/drive_contact.c`; matching
this input alone does not resolve the differing lookup and gate behavior
described above.

The continuation's condition is not just the two gates inside `0x5a3410`.
With a non-null vehicle, `0x5ab130` skips that call if either `0x5ed290`
or `0x5ed300` returns true (`0x5ab150–0x5ab16e`). For ordinary finite
inputs, `0x5ed290` checks whether any of four floats at vehicle `+0x30`'s
`+0x1ec..+0x1f8` is positive (`0x5ed290–0x5ed2f7`). The second predicate
also reads vehicle and vehicle `+0x30` fields; their producers must be
traced before equating these gates with the host's state code.

For ordinary finite inputs, `0x5ed300` returns true if any of the four
vehicle floats at `+0x3f8..+0x404` or any of the four floats at vehicle
`+0x30`'s `+0x1fc..+0x208` is positive (`0x5ed33d–0x5ed3dd`). Its
first group is embedded subobject `+0x3b8..+0x3c4`. The constructor
`0x5a93a0` clears those four floats using an incremented pointer
(`0x5a93dd–0x5a93fd`), a writer that a search for direct stores to each
offset alone would miss. In the `0x5b6fc0` construction path, refresh
`0x5a29a0` copies that same group into owner `+0x24`'s
`+0x1e8..+0x1f4` (`0x5a29cc–0x5a2a0e`); this is separate from the
predicate's second group. The copy-back loop at `0x5a2db3` also uses
an incremented pointer into the embedded group and passes a difference
involving its current value to `0x59cb90` (`0x5a2dfd–0x5a2e40`). These
relationships do not yet establish the runtime writers or host equivalent of
either predicate group.

In that copy-back loop, the apparent pointer arithmetic can be reduced per
entry: owner `+0x24`'s floats at `+0x20 + 4*i` and `+0x30 + 4*i` are
read, and the latter is capped by a value from owner `+0x2c` before
subtracting embedded subobject `+0x3b8 + 4*i`
(`0x5a2dd0–0x5a2e21`). The resulting difference is an argument to
`0x59cb90`. That callee obtains its index from its receiver's `+0x14`
object's `+0x18`, and writes the difference to the embedded subobject's
`+0x340 + 4*index` (`0x59cb9c–0x59cbdf`). It also writes the other two
float arguments to `+0x2f0 + 4*index` and `+0x300 + 4*index`. Thus this
call consumes the `+0x3b8` group; it is not itself a direct store back to
that group. The index's provenance and any aliased writers still need
separate tracing.

The two arrays on vehicle `+0x30` have indexed runtime writers. In
`0x4392e0`, record type 2 stores record `+0x14` at the selected vehicle's
`+0x30` object `+0x1ec + 4*(record +0xc)`; type 3 stores it at
`+0x1fc + 4*(record +0xc)` (`0x43939a–0x439406`). Both branches select
the vehicle through the index table at `0x827ba8` and the vehicle array at
`0x890080`, and skip negative table indices. The caller at `0x439662`
dispatches consecutive `0x1c`-byte records as its cursor advances
(`0x4395f0–0x43966a`). These stores are indexed, so searching only for
unindexed destinations misses them. The record producers and the range of
their indices still require tracing.
The cursor update is called on its owner's embedded object `+0x124` from
`0x43ac37`; another call at `0x43afb3` first clears its elapsed value and
cursor (`0x43afa4–0x43afb3`). Both calls pass their caller's float argument
through to the cursor update. The owner setup calls `0x432c00` on the same
embedded object (`0x43b2c0–0x43b2cb`). That routine obtains entries using
`0x43e4a0`, dispatches slot `+4` for each one, and sorts the resulting
`0x1c`-byte records (`0x432c60–0x432cb3`). A candidate record reader at
`0x432d00` maps a type-2 or type-3 entry's string through `0x430d40` into
record `+0xc` and reads its float into `+0x14` (`0x432d82–0x432dca`).
`0x430d40` returns indices 0 through 3 for its four recognized strings and
minus one otherwise (`0x430d40–0x430da3`). Confirming that this reader is
the dispatched slot and tracing the source data remain necessary.

One construction path establishes initial values for both arrays. Vehicle
setup at `0x5fb873–0x5fb89f` constructs `0x5eb930` and assigns its `+8`
object to vehicle `+0x30`. That constructor allocates the object and calls
`0x423330`, whose loop clears four entries at both `+0x1ec` and `+0x1fc`
(`0x5eb958–0x5eb98f`, `0x42339a–0x4233ae`). Other vehicle construction
paths and later updates must be considered separately.

The candidate reader is the dispatched method on this construction path:
`0x438f30` installs vtable `0x7860d0` at owner `+0x124`; its slot `+4`
contains `0x432d00`. The input file pattern passed by `0x432c00` is
`NIS\\Scene_%s_EvtTrk.txt`, and its entry selector is `EVENT:`. The
type strings mapped by `0x430b20` identify type 2 as
`CAR_HYDRAULIC_BOUNCE` and type 3 as `CAR_HYDRAULIC_EXTEND`. Thus the
stores at `0x4393c8` and `0x4393ff` write authored bounce intensity and
extension amount, respectively, into the predicate's two arrays. The four
recognized wheel strings map FL, FR, RR, RL to indices 0, 1, 2, 3
(`0x430d40–0x430da3`). Unrecognized strings map to -1, and the shown
dispatcher does not validate that index before the indexed store; the
0–3 range therefore applies to recognized inputs, not arbitrary malformed
tracks. The local `Scene_IntroNis04_EvtTrk.txt` contains both event types,
and `Scene_IntroNis15_EvtTrk.txt` contains extension events. These establish
an authored cinematic source, not exclusive ownership of the fields or a
complete mapping to ordinary host driving state.

The extension array also has an adjusted-pointer writer outside the event
track. `0x5fd360` conditionally decodes four values into its receiver's
`+0x80..+0x8c` when bit 2 of its flag argument is set
(`0x5fd7fe–0x5fd848`). It then passes receiver `+0x20` to `0x5f8900`
(`0x5fd923–0x5fd929`). That callee obtains the vehicle from its receiver's
`+0x10`, then copies the argument's `+0x60..+0x6c` into vehicle `+0x30`'s
`+0x1fc..+0x208` using incremented source and destination pointers
(`0x5f8900–0x5f8951`). The copy occurs even when the flag skips the decode,
so it can propagate previously held values. This is a separate writer from
the cinematic event dispatcher; the origin and use of the encoded stream,
and whether this path runs in ordinary local driving, are not established.
The construction at `0x5fcb00` installs vtable `0x7a63d8` and stores its
vehicle argument at receiver `+0x10` (`0x5fcb26`, `0x5fcb9c–0x5fcb9f`).
That vtable's slot `+0x0c` is the decode routine `0x5fd360`, establishing
an indirect dispatch route; its callers still need to be identified.
Vehicle setup conditionally allocates this object at `0x6046cd–0x6046f8`,
passes the vehicle to its constructor, and stores the result at vehicle
`+0x918`. The allocation depends on three global conditions
(`0x6046b5–0x6046cb`), whose meanings are not established here.
The same vtable's slot `+4`, `0x5fcd60`, provides the corresponding
encoded output: when its flag includes bit 2, `0x5fd223–0x5fd264` reads
vehicle `+0x30`'s same four extension floats and passes each through
`0x581fe0` and `0x581d00`. The decode uses the same parameter object
`0x89e3b0` and width at `0x89e4dc` (`0x5fd813–0x5fd839`). This traces a
serialization round trip, not a new independent source of extension values.

The embedded `+0x3b8..+0x3c4` predicate group has runtime writers that
use an offset held in a register rather than a literal memory displacement.
In the `0x5b6fc0` path, `0x5a2fd0` iterates an offset from `0x3b8` to
`0x3c4` and stores through owner `+0x30` plus that offset
(`0x5a30b3–0x5a31aa`). The constructor receives vehicle `+0x40` for that
pointer (`0x5f48cb–0x5f48da`, `0x5b7007–0x5b7026`), so these are the
four floats at vehicle `+0x3f8..+0x404` read by `0x5ed300`. Each iteration
reads the corresponding input from owner `+4`'s `+0x1fc..+0x208`, scales
it, and moves the destination toward it by a bounded step, with a zero
floor on the decreasing branch. A mask derived from the four bounce inputs
at owner `+4`'s `+0x1ec..+0x1f8` can impose an additional minimum on the
target (`0x5a2fef–0x5a317a`). `0x5ab130` calls this update immediately
before checking both hydraulic predicates (`0x5ab146–0x5ab16e`), so a
positive extension can influence the gate through both the input array and
its evolving copy. The update also has an early exit based on a byte under
owner `+0x34` (`0x5a2fdd–0x5a2fe9`).

The alternative `0x5b5cc0` implementation has a similar indexed writer in
`0x5a51b0` (`0x5a5293–0x5a5399`), reached from `0x5b0677`. Its owner
`+0x58` is vehicle `+0x40` (`0x5b5d1a–0x5b5d31`), and its corresponding
input and mask are likewise based on the two arrays at owner `+4`. These
writers connect the previously separate predicate groups, but their timing,
configuration constants and applicability to host driving still require
tracing before changing the host's opposing-force behavior.
The step in both writers uses global `0x7fc800`. On one `0x5b6fc0`
update path, `0x5ab037–0x5ab081` divides the supplied interval by a
computed iteration count, stores that subinterval in the global, and passes
it to `0x5aa480`; the latter invokes its interface's slot `+4`
(`0x5aa57f–0x5aa583`). That dispatch can reach `0x5ab130` via `0x5a4410`
as described above. A different list refresh explicitly sets the global to
zero before dispatch (`0x5abbcc–0x5abbd9`), so the step cannot be assumed
constant across every invocation.

Both hydraulic writers' early exit follows the same vehicle collision
participant: `0x5b6fc0` saves its vehicle argument at owner `+0x34`, while
`0x5b5cc0` saves it at owner `+0x5c` (`0x5b7004`, `0x5b5d1a`). Each update
then reads vehicle `+0x3c`'s signed byte `+0x18` and returns early when it
is positive (`0x5a2fdd–0x5a2fe9`, `0x5a51bd–0x5a51c9`). Vehicle setup
constructs this participant through `0x5aec20`; its base constructor clears
the byte at `0x5a057f`. Its installed vtable `0x7a2470` uses the event
creation and release callbacks described above, which increment and
decrement that byte. This connects the hydraulic update gate to retained
collision-event callbacks, distinct from the participant's `+0x120`
near-vertical-event count used by the drift angle gate. The operations are
byte-sized and the branch is signed, so a simple unsigned count is not an
exact replacement in overflow or unbalanced-callback cases. Other writers,
event timing, and a host equivalent still require investigation.
The early return exits the hydraulic update itself; in the `0x5b6fc0` path
its caller still evaluates the two hydraulic predicates and may call
`0x5a3410` afterward (`0x5ab14b–0x5ab16e`). A positive collision byte alone
therefore does not prove that the opposing-force routine is skipped.

For ordinary finite bounce values, the shared mask selection has ordered
cases: nonzero FL and FR select `0x0c`; otherwise nonzero RR and RL select
`0x03`; otherwise nonzero FR and RR, or nonzero FL and RL, select `0x20`
(`0x5a2fef–0x5a3096`, `0x5a51cf–0x5a5276`). The per-wheel loop tests
only bits 0 through 3, so `0x20` activates the later mask-present check
without selecting a wheel for the minimum-target adjustment. Case order
matters when three or four inputs are nonzero. These tests are for nonzero,
not strictly positive; later bounce-force branches separately require a
positive input.

The two implementations also differ in their per-wheel status on an equal
finite target and current value. The `0x5b6fc0` path writes status 1
unconditionally on that equality branch (`0x5a317a`), while the
`0x5b5cc0` path writes 1 only when the target is positive, leaving its
initial zero otherwise (`0x5a535c–0x5a5369`). Both write 2 for an
increasing target and 3 for a decreasing target. The status destinations
are owner `+0x48 + 4*i` and `+0x74 + 4*i`, respectively; their consumers
and the effect of this distinction still need tracing.
The `0x5b6fc0` owner's state-transfer routine `0x5a2900` passes each of
its four status words at `+0x48` to `0x571640` (`0x5a2958–0x5a2986`).
That helper selects a transfer direction from the stream object's flags,
so status can also be restored through this path; the update routine is not
the only possible writer. This identifies a serialization consumer without
establishing a gameplay consumer for the status.

When either hydraulic routine applies its later per-wheel force, it sets
embedded subobject `+0x3c8 + i` (`0x5a3346`, `0x5a5505`), corresponding
to vehicle `+0x408 + i` on the construction paths above. The separate
`0x56f9b0` routine counts these four bytes and, when at least two are set,
can invoke `0x56eab0` through the entry at its owner `+4`'s `+0x84`
(`0x56f9b6–0x56fa13`). This gives the force's flag a downstream consumer,
but that callback also checks the entry pointer and its `+0x10` byte; it
is not sufficient evidence to apply a score from a hydraulic flag alone.
That pointer is row slot 33 (`0x84 / 4`). In the previously traced
GLOBALB table and drift-mask construction, only slots 0–4 and 8–14 are
allocated, so this particular callback cannot award row 33 through that
constructor. Other score configurations are not covered by that conclusion.
`0x5b72d0` clears the four bytes at its owner's `+0x58` object's
`+0x3c8` before its substep loop (`0x5b72e0–0x5b7301`,
`0x5b73c0–0x5b73ce`). For an owner constructed by `0x5b5cc0`, that
pointer is vehicle `+0x40`, so the clear and later hydraulic writes address
the same vehicle bytes. This establishes ordering within that update, not
when the bonus callback runs relative to every vehicle update.

A direct-store scan for the bounce array also finds `0x511b17–0x511b3b`,
but its containing routine `0x511900` copies a `0x224`-byte record, and
`0x525d10` calls it in a six-record loop with that stride. Its other direct
caller `0x515db0` copies from an object at `+0x24` into its supplied record.
These sites cannot be identified as the four-wheel input object merely from
the shared displacements. The scan still cannot rule out indirect copies or
adjusted-base stores to the actual input object.
In the `0x5b5cc0` implementation, the force pass also returns early if
any positive bounce input has its paired geometry object's `+0x1c` below
the threshold at `0x7fc090` (`0x5a53b4–0x5a53ef`). The constructor places
the four `0x5a86c0` objects at owner `+0x28 + 4*i`
(`0x5b5e25–0x5b5eef`), and the previously traced `0x5a8790` geometry update
writes their clamped query values to `+0x1c`. Thus this is a gate on those
clamped geometry results, not just on the bounce input or extension value.

In the `0x5b6fc0` path the byte copied back to vehicle `+0x390 + i`
comes from owner `+0x24`'s dword at `+0x60 + 4*i`: `0x5a2e45–0x5a2e65`
uses its low byte. The owner's `+0x24` object is constructed at `0x5b7102`.
Its `0x5a3700` update computes four geometry values and writes each flag
at `+0x60 + 4*i`: for ordinary finite values it writes zero when the
computed value is below the corresponding lower clamp, and one on the
other branches (`0x5a3795–0x5a37df`). It also stores the clamped value at
`+0x30 + 4*i`. The flag is therefore a result of a clamp test, not a direct
copy of the query's success byte.

That update first calls `0x598d50` for four query results. The callee
constructs a transformed position per entry, calls `0x5e7e70`, adds the
corresponding owner `+0x1f8` float, and writes the result to the supplied
array (`0x598d91–0x598eac`). As described above, an empty query returns the
input position's third component; this caller does not replace that return
with the fallback used by `0x59d250`. The clamp calculation also uses
matrix components and configuration data (`0x5a3740–0x5a379c`), so the
result still cannot be equated to an independent host grounded flag.

On the `0x5ab037` substep path, the list walk `0x5a4410` invokes each
member's slot `+0x1c` before dispatching its own slot `+8`
(`0x5a4477–0x5a4491`). The `0x5b7102` object is on that list and its
slot `+0x1c` is `0x5ab880`, which calls `0x5ab190` and then `0x5a3700`.
The continuation `0x5ab130` subsequently evaluates the opposing-force
gate. The copy from that object's four clamp flags to the vehicle bytes and
count is in `0x5a2b60`, called after the substep loop at `0x5ab09b–0x5ab0a2`.
Thus this particular continuation observes the vehicle count before that
outer update's copy-back, even though its source flags were refreshed in the
substep. Other calls that alter the vehicle count can still affect it.

The empty-query branch also writes `(0, 0, -1)` to the supplied normal
when that output pointer is present (`0x5e7329–0x5e7339`). `0x598d50`
supplies the per-entry normal at its owner's `+0xe0 + 0x10*i`; the
following `0x5a3700` clamp calculation uses that normal in a dot product
with the matrix object's `+0x50..+0x58`. Consequently the empty-query
case affects both the returned height and the normal used to derive the
flag.
The host's `ct_spring` likewise sets `contact` from `candidate >= lower`
and clamps the travel to the lower and upper limits (`src/contact.c`). This
matches the finite comparison shape of the `0x5a3700` flag, but not yet
its complete input or timing contract: the host candidate comes through
`ct_ground_distance`, including its independent no-ground policy, and the
retail count can also change through the other setters and copy paths above.
A conditional input precedes that query update: when global `0x89e7b0`
equals 8, `0x5a4410` calls `0x56d4a0` for each saved position at the
`0x5b7102` object's `+0x210 + 0x10*i`, and stores the result at
`+0x1f8 + 4*i` before the list walk (`0x5a4410–0x5a4454`). For ordinary
finite results, `0x56d4a0` takes the maximum of zero and four evaluations
by `0x56d080` (`0x56d4a0–0x56d4e6`). Those values are added to the four
query returns by `0x598d50`. This branch uses positions held before the
subsequent geometry update; its mode and geometry sources need separate
mapping.
One concrete source of mode 8 is the dyno session setup: `0x526970` calls
`0x4ff160`, which writes 8 at `0x4ff1a3`; the route and dyno flag are
traced in `docs/parity/CRIB-DYNO.md`. This identifies a dyno path to the
adjustment, without proving that every mode-8 session is a dyno.
In that mode, `0x5fc4ad–0x5fc4ef` allocates the object stored at vehicle
`+0x1c`'s `+0x1e0` and initializes it with `0x56d1a0`. The initializer
builds four records at stride `0xd0`, deriving their positions from vehicle
configuration and transforms and optionally querying the vehicle's
`+0x5c4` geometry (`0x56d1c1–0x56d32e`). The four evaluations in
`0x56d4a0` use these records; this is a concrete object source for the
mode-dependent query adjustment.
The `0x5b7102` object's four clamp flags also participate in state
transfer: `0x5a2900` calls `0x598840` on owner `+0x24`
(`0x5a2925–0x5a2929`), and the latter loops over the low bytes at
`+0x60 + 4*i`, passing each to `0x571640`
(`0x598880–0x5988ad`, `0x59892e–0x59893c`). A read-direction transfer can
therefore restore those dwords independently of a fresh clamp calculation.
The requested transfer reads one byte into a four-byte destination with
sign extension: `0x5715b0` fills the remaining bytes from the sign bit
(`0x5715e0–0x571626`). For example, a stored `0xff` restores `-1`, not 255.
An out-of-bounds stream read follows a separate path and does not perform
that fill (`0x5715c4–0x5715c9`, `0x57162a`).
At construction, `0x5b0030` clears the four full flag dwords and the
four query adjustments with an incremented pointer
(`0x5b01ed–0x5b024f`, `0x5b0278–0x5b0288`). It initializes the saved
positions used by the mode-8 branch from the three globals at
`0x86b390..0x86b398` in the same loop. These initial flags are zero even
though the separate vehicle bytes and count are initialized to one and four
by `0x59f880`; their convergence depends on the later copy-back.

A populated query can also find no candidate: `0x5e76d1` branches to
`0x5e784f` when the selected candidate is null. That branch returns the
input position's third component and supplies the same `(0, 0, -1)` normal
(`0x5e784f–0x5e788d`). With a zero query adjustment and a normal/matrix dot
product above `0.001`, the numerator in `0x5a3772–0x5a3783` is then zero,
so the candidate reduces to the configured wheel-radius field. If that
radius is above the lower clamp, the resulting flag is one even on this
no-candidate path. The host's no-ground fallback instead uses a height of
`-10000` in `ct_ground_distance`; this is a concrete case where the two
services need not produce the same flag, despite sharing the later clamp
comparison.
This signed restoration matters to the copied vehicle count. For example,
if the four vehicle bytes are initially 1 with count 4, copying a restored
`0xff` over one of them leaves the count at 4 because neither byte is zero
(`0x5a2e6c–0x5a2e8c`). The state-transfer recomputation instead sign-extends
each byte and would sum those same four bytes to 2
(`0x59f80d–0x59f837`). That recomputation is guarded by the stream object's
`+0x40` or `+0x41` flags, so it is not restricted to just one transfer
direction. Ordinary freshly calculated clamp flags are 0 or 1, but a
noncanonical restored byte prevents assuming the count is always a popcount.

The encoded extension decoder's indirect callers are now bounded more
closely. `0x5f9840` obtains the vehicle with `0x5f0e30`, reads vehicle
`+0x918`, and dispatches slot `+0x0c` at `0x5f9910–0x5f9921`. It requires
a present indexed entry, more than one unit reported by `0x581cb0`, a
non-null vehicle array and vehicle, and a type comparison whose direction
changes when global `0x89cf48` exceeds 4 (`0x5f9849–0x5f990a`). Direct
callers at `0x58918d` and `0x589696` first compare an incoming value to
the entry's `+0x26c` and update it when larger. This shows a concrete
stream-dispatch chain for the extension writer, but does not establish that
ordinary local driving supplies these records.
The `0x5890e0` caller reads an index, a 32-bit value, and an 8-bit value
from its supplied bitstream via `0x581d90` before the lookup and dispatch
(`0x5890f0–0x58918d`). The second caller `0x5895c0` has a separate indexed
entry lookup and reads 32-bit and 8-bit values before the same dispatch
(`0x5895c0–0x589696`); it also requires `0x866a14 >= 3` and an entry in
its five-record table. `0x58f0d3–0x58f0f1` reaches the latter through a
jump-table branch. These are stream-driven paths with additional mode and
entry conditions, not unconditional writers on every simulation step.

A further input-object path has direct writers for both hydraulic arrays.
The factory branch at `0x5eba95–0x5ebab9` constructs `0x4266d0`, which
allocates an object through `0x425fc0` and stores it at its `+8`
(`0x42678a–0x4267c0`). That constructor calls the same `0x423330` base
initializer and stores its vehicle argument at `+0x2a8`
(`0x425fc0–0x42600e`). The factory assigns its selected object's `+8` to
vehicle `+0x30` (`0x5ebb75–0x5ebb81`). Thus this is a concrete alternative
to the `0x5eb930` construction, not merely an unrelated same-offset object.

The subtype's update calls `0x407400` (`0x41e421–0x41e466`). On an
enabled-to-disabled transition, that function clears both arrays
(`0x407411–0x407457`); in mode 2 it clears and populates bounce entries
from its `+0x304` and `+0x308` inputs (`0x4074c4–0x407594`), while in
mode 1 it can write zero or one into selected extension entries
(`0x407594–0x4076ac`). `0x410480` registers `0x4078a0` for input IDs
`0xa5..0xae`; that callback writes the four control floats after checking
its enable byte (`0x4078a0–0x4079c0`). This is a separate input-driven
writer from the cinematic and encoded-stream writers above.

The enable helper `0x407370` returns zero when either drift-selection
flag `0x89e7d9` or `0x890104` is nonzero, as well as for two other flags
(`0x4073d0–0x4073f6`). The callback tests the resulting saved enable byte
before accepting these input events. This qualifies the control-driven path
for the traced drift selection, but other writers can still populate the
arrays and an initially disabled state alone does not clear them.
The subtype's state-transfer routine `0x406df0` also transfers all eight
array floats with `0x571770`, using pointers advanced through both arrays
(`0x406ff8–0x40701a`). It transfers the enable, mode and control fields in
the preceding block as well. This is another adjusted-pointer writer when
reading state, and explains why a direct displacement search for stores to
`+0x1ec` alone does not enumerate every route.
The jump table at `0x4079fc` maps `0xa5` and `0xaa` to the button branch
`0x4078f2`; `0xa6`/`0xa8` to the `+0x308` writer; `0xa7`/`0xa9` to
`+0x304`; `0xab`/`0xad` to `+0x310`; and `0xac`/`0xae` to `+0x30c`.
The last branch additionally requires the tested level to exceed one
(`0x4079a2`). The axis branches convert the unsigned event byte using
the constants at `0x784540` and `0x78453c`; the enable check and the
vehicle's `+0x10` object's signed `+0x581` value gate this dispatch
(`0x4078a0–0x4078eb`). Registration is reached at `0x41e22a`.

The `0x5b5cc0` construction has its own opposing-torque routine,
`0x5a5b60`, called from its continuation before the hydraulic update
(`0x5b062e–0x5b0677`). For ordinary finite inputs it skips vehicle states
1 and 2, requires vehicle `+0x424 < 2`, and requires the magnitude of the
matrix object's `+0xc0..+0xc8` vector to be strictly below the threshold
at `0x7a1a50`. It looks up that magnitude through `0x86b4a0`, multiplies
by matrix `+0x164`, negates it, and applies the scaled vector as a moment
(`0x5a5b6c–0x5a5c12`). The lookup object is initialized separately from
`0x86b498`: `0x77df90–0x77df9c` supplies three pairs at `0x7fc8f8`.
This routine has the same gate and moment structure as the host's
`body_opposing`; the earlier `0x5a3410` routine belongs to the other
construction and must not be substituted for it merely because both use
the same vector and count.

For this `0x5b5cc0` path, `0x5b72d0` performs the substep dispatch first
and calls `0x5a5540` afterward (`0x5b73c0–0x5b73ce`, `0x5b74cf–0x5b74d1`).
The latter's loop copies the wheel objects' `+0x11c` bytes to the vehicle
and adjusts the count (`0x5a57dd–0x5a580d`). Consequently the opposing-torque
call inside those substeps sees the vehicle count before this copy-back,
just as the separate `0x5b6fc0` update does. The host currently supplies
`inertia_selector` to `body_opposing`; matching the retail count's timing
and other writers requires more than renaming that argument.
A freshly constructed `0x425fc0` subtype begins with the base's eight
zero floats; it also clears the saved enable, button and extension latch
bytes (`0x426070–0x42607c`), while `0x4076c0` clears the mode and four
control floats (`0x40772a–0x407748`). Thus a fresh instance with either
traced drift flag continuously set does not acquire a nonzero control mode
through this callback. The state-transfer and authored-event paths above
are separate, so that conclusion cannot be promoted to an unconditional
zero-array invariant after restoration or cinematic events.
The caller `0x41e2c0` returns before `0x407400` when its input index
`+0x2ac` is `-1` (`0x41e2c4–0x41e2cb`). Therefore even the transition
clear requires this update path to run; changing the drift flags alone does
not synchronously clear an already populated array.
The host `body_opposing` law uses a `(0, 0)`, `(0.4, 0)`, `(2, 20)`
curve and a `0.5` magnitude cutoff. The table identity at `0x7fc8f8`
and threshold address above still need a section-aware value check before
claiming an exact numeric match to this executable. The distinct
`0x5a3410` lookup uses the previously documented `0.1` breakpoint instead.

The selector table at `0x5f493c` resolves the two opposing-torque paths:
index 1 enters `0x5f4792` and constructs `0x5b5cc0`, while index 5 enters
`0x5f48ad` and constructs `0x5b6fc0`. After selection `0x5f48f4–0x5f48f7`
stores the chosen index at vehicle `+0x28`. A normal selector call can
produce index 1 (`0x5f4494`); index 5 can be supplied through the override
at `0x8021ac` or other callers of `0x5f46a0`. The existing query-availability
remapping and override checks still apply before construction, so participant
type alone does not determine which torque law runs.
The `0x5ebbc4` factory table maps selector 1 to the `0x5eba95` branch.
`0x5f6d50` supplies that selector when the vehicle participant's `+4` is
1 and its `+0x900` byte is zero (`0x5f6d53–0x5f6d79`). This identifies
a concrete participant path to the input-driven subtype; it does not make
all participant or replay paths equivalent.

In the `0x5b5cc0` geometry path, the previously unresolved `0x5d3ca0`
call uses the query position's first two components and the returned surface
index. It selects a `0x98`-byte surface row, uses its `+0x18` frequency and
`+0x1c` amplitude, and interpolates four values from the 16-entry table at
`0x800bf8` (`0x5d3ca0–0x5d3dd7`). `0x59d250` stores this result at wheel
object `+0x168` and adds it to the queried height before its normal/matrix
division. This is structurally the same surface-bump input used by host
`ct_bump`, though the query result, surface selection and fallback still
need to agree before the resulting clamp flags can be equated.
The order of the surface override is also observable: `0x59d250` computes
and stores that bump first, then forces the output surface index to 1 if
either `0x89e7d8` or `0x890108` is set (`0x59d2ac–0x59d2d7`). Host
`ct_post` likewise samples bump from the query surface before
`ct_ground_distance` applies its supplied override. This confirms ordering
for these branches, without proving that the host override producer matches
the two globals.

The callback's level gate now has a part-data source. Car-object
initialization `0x610270` clears byte `+0x581` (`0x610288–0x61029a`). In
`0x61bcd0`, when part slot `0xa1` has a non-null entry, the loop copies
the entry's byte `+5` shifted right by five into that car byte
(`0x61bd00–0x61bd0d`, `0x61bdf6–0x61be14`). Slot `0xa1` is the
hydraulics part slot documented in `docs/parity/LOAN-CAR-PARTS.md`.
The callback reads this byte through vehicle `+0x10`, but a global override
at `0x7e949c` replaces it when greater than -1 (`0x4078a4–0x4078c1`).
The shown null-slot branch does not write `+0x581`; clearing or rebuilding
it on all part-removal paths would need separate evidence.
Two car-object copy routines propagate the level byte unchanged:
`0x413440` copies it at `0x4134b0–0x4134b6`, and `0x633a40` does so at
`0x633a7f–0x633a85`. They are additional writers besides initialization
and the part refresh. A part refresh is called after a successful part
lookup at `0x639c63–0x639c6f`; the source and lifecycle of a copied car
object still govern the effective level.

There is a concrete route to the `0x5b5cc0` torque path. If vehicle `+0x24` is not 4, participant
`+4` is 1, participant `+0x900` and vehicle `+0x18`'s `+0x9a8` are zero,
global `0x89008c` is zero, the `0x8021ac` override is -1, and vehicle
`+0x5c0` is nonzero, `0x5f4400` selects index 1 and `0x5f46a0` retains it
(`0x5f4418–0x5f4440`, `0x5f4494–0x5f44ba`,
`0x5f471e–0x5f474b`). In the same selector path, if `+0x5c0` is zero and
vehicle `+0x24` is 1, the setter instead substitutes index 0. These are
conditional traces rather than a claim about every player or frame.
`body_opposing` now accepts a signed supplied count and tests it against 2;
its state gate excludes 1 and 2 as in `0x5a5b60`. The focused host test
covers negative counts, the count-2 boundary, states 1–3, and the 0.5
magnitude boundary. The live adapter still supplies its independent
`inertia_selector` policy, bounded to preserve its previous behavior for
large unsigned values; it does not yet supply the retail vehicle count.
In the current live setup, `src/main.c` calls `stage5_drive_body` with
selector 1, so the existing adapter supplies 1 to this gate regardless of
the exported wheel mask. This differs from a reconstructed signed vehicle
count when that count is at least 2; replacing it with a host popcount would
still miss the documented copy timing, no-query, reset and restoration
cases.
Count/popcount divergence can occur with canonical bytes too. Starting from
four ones and count 4, `0x592040` can set one byte to zero and reduce the
count to 3; if `0x5920b0` then takes its reset branch for that index, it
writes the byte back to one without incrementing `+0x3e4`
(`0x5920ec–0x59214d`). All four bytes can therefore be one while the
stored count is 3. Repeating that conditional sequence on two other indices
would leave count 1 with four one bytes, crossing the opposing-torque gate.
Whether a particular gameplay session reaches that sequence is not
established. This is separate from the signed-byte transfer example.
A full linear-disassembly search found one direct call to `0x5920b0`:
`0x633ec0–0x633ed1` calls it for all four indices with value 1 during
`0x633e70`, itself called at `0x63a3d0`. That call can increment the
separate `+0x3e8` count but cannot take the zero-value reset branch just
described. The canonical divergence example is therefore a conditional
state-machine result; this direct caller does not establish that it occurs.
Indirect calls, other entry points and inlined writes are not ruled out.

At the outer manager update `0x609ce0`, the first vehicle loop calls
`0x5f6cd0` before the controller and input-object dispatch loops
(`0x609d04–0x609d20`, `0x609ef0–0x609fc2`). A second vehicle loop calls
it after those input dispatches (`0x609fe7–0x60a003`), and a third follows
the global list dispatch through `0x5f0f00` (`0x60a02c–0x60a053`). Each
call can perform the query-transition count update. This bounds several
ordering points, but the list members' virtual `+0x2c` methods must still
be resolved before identifying every physics dispatch in that list.

The torque state at vehicle `+0x38` has a concrete update before the
selected physics object's slot `+4`: `0x6012b0` calls `0x5fc050` and then
dispatches that slot (`0x6012b7–0x6012cb`). From state 0, `0x5fc050` sets
state 2 when collision-participant byte `+0x18` is signed-positive. From
state 2 it returns to 0 only when that byte is exactly zero and vehicle
count `+0x424` is exactly 4. State 1 also requires byte zero and count 4,
then applies the additional timer check at `0x5fc085–0x5fc0bc`. Values
other than 0, 1 and 2 bypass these transitions. `0x5f6be0` is an explicit
state setter; its direct caller at `0x59fcc3–0x59fcca` supplies 1. Vehicle
state transfer passes `+0x38` as a signed one-byte-to-four-byte value
(`0x5fb902–0x5fb90e`), so noncanonical restored states can reach the
supplied-input gate even though normal production still needs full tracing.
The `0x5aec20` collision participant uses `0x5a04f0`, which inserts it in
the list headed by `0x86b4c8` (`0x5a0562–0x5a057a`); its intermediate
constructor sets byte `+0x12` to 1 (`0x5a9d32`). `0x5f0f00` gathers list
members with that byte set and invokes their slot `+0x2c`
(`0x5f0f00–0x5f0f61`). Separately, `0x5a9f10` calls `0x6012b0` on the
vehicle at participant `+0x130`, initialized by `0x5aec20`. This connects
the vehicle update to that participant type, but slot identity and any
later list or flag mutations still need confirmation before asserting the
complete manager-to-vehicle order.
For a finite vector magnitude between the host curve's nonzero breakpoint
and its cutoff, state 0 and a reconstructed count of 4 make `0x5a5b60`
return without this torque, while the current live adapter's supplied 1
permits it. This is a gate mismatch for those supplied values; it does not
establish that a host wheel mask is a valid substitute for the retail count.
The state-1 setter's direct caller is inside `0x59fb70`, invoked by the
collision event accumulator at `0x5a969f`. That routine measures the
supplied vector, limits the measured value against `0x7a1858`, and compares
it with `0x7a1868`. On the shown state-1 branch it also requires both pair
participants' type bytes `+0x11` to be zero and the target vehicle not
already to be in state 1 (`0x59fb7c–0x59fbcf`, `0x59fc71–0x59fcca`).
The numeric thresholds and remaining pair callbacks matter, so a generic
host collision boolean is not a demonstrated replacement for this input.
The `+0x918` allocation condition is also exactly the predicate returned
by `0x5f00f0` when called on global object `0x89cf48`: its byte `+0x21`
is `0x89cf69`, and the other two tests are `0x8669f4 > 0` or
`0x866a14 > 0` (`0x5f00f0–0x5f0111`, `0x6046b5–0x6046cb`). This
connects the serializer allocation to a shared session predicate without
assigning unsupported names or proving which ordinary sessions satisfy it.
For stock configuration, the traced `0x5b5cc0` constructor passes wheel
`E+0x10+0x30*i` and axle `E+0x170+0x20*(i/2)` blocks, with `E` based on
vehicle-data row `+0x110` as documented in `TUNING-PHYSICS.md`. The wheel
radius at wheel block `+0x10` corresponds to row `+0x130+0x30*i`, and the
upper/lower bounds at axle block `+0x14/+0x18` correspond to row
`+0x294/+0x298` with the rear axle `+0x20`. Those are the stock fields read
by `stage5_car_read_upgraded`. Effective upgrades, world-query behavior and
the count's other writers still distinguish the complete runtime paths.
The same car byte is also passed by address to the state-transfer helper
`0x5716c0` at `0x631ac5–0x631ace`, within `0x631a70`. The helper writes or
reads a byte depending on the stream mode, so restored level values need not
have just been recomputed from the part slot. Direct callers of `0x631a70`
include `0x40bd5a`, `0x412795`, `0x412ee7`, and `0x631da9`.
One writer of the allocation predicate's `0x866a14` component is
`0x58f490`: it sets the value to 1 and installs `0x58f020` at global
`0x866754` (`0x58f4ce–0x58f50a`). The installed function is the
jump-table dispatcher that can reach the hydraulic bitstream decoder above.
Other code writes different values to the same global, so this is one
session setup path rather than an exhaustive mode identification.
Vehicle construction initializes `+0x38` to zero at `0x6044fc`. A
full-disassembly search for direct stores to displacement `+0x38` includes
many unrelated layouts; the identified vehicle writers above are the
constructor, `0x5f6be0`, and the transitions in `0x5fc050`, plus the
adjusted-pointer state transfer. That search alone cannot exclude other
aliases or inlined/bulk stores.
Under narrower assumptions, a useful correspondence follows: if the four
vehicle bytes start at 1 with count 4, every later change comes solely from
the zero-crossing copy-back, and each copied byte is exactly 0 or 1, the
stored count equals the number of set bytes after each copy-back. If the
host's exported contacts also match those four source bytes, its preceding
frame's exported mask would then supply the same count during the next
substep loop. This is a conditional invariant, not a basis for enabling the
mapping while the independently traced reset, transfer and query paths can
violate its premises.

The `0x7a2470` participant table resolves the earlier slot question:
its `+0x2c` entry at `0x7a249c` is `0x5a9f10`. Thus, for an active
`0x5aec20` participant still carrying that table and its initialized
vehicle pointer, the middle list dispatch reaches `0x6012b0` between the
second and third `0x5f6cd0` vehicle loops. The table is installed after
the constructor sets participant byte `+0x12`; later mutations and other
participant types remain separate cases. In particular, table `0x7a2698`
uses `0x5b1dd0` at its `+0x2c` slot, so the two tables must not be treated
as identical dispatch paths.
The list walker collects eligible participant pointers before calling any
of their slots (`0x5f0f28–0x5f0f46`); it reads each participant's current
vtable only during the later dispatch loop. Eligibility for that pass is
therefore determined at collection, while slot identity is determined at
invocation. The walk preserves the encountered list order in its temporary
array; this does not establish a fixed order between different participants.
At `0x5a5bb2–0x5a5bcf`, the magnitude is stored to binary32 before the
cutoff comparison, and the x87 status test also rejects unordered values.
The host gate now uses a rounded float for this comparison and rejects NaN;
a synthetic vector whose double magnitude is below the cutoff but rounds
to the cutoff, and a NaN input, cover these two cases. This does not claim
bit-for-bit equivalence for the subsequent lookup and torque accumulation.
The availability check before each such transition is itself cached.
With the zero margin supplied by `0x5f6cd0`, `0x5e68d0` first compares the
sum of absolute XY displacement from cached coordinates with the cached
radius (`0x5e68d4–0x5e68fd`). Only if that fast check permits it does
`0x5dfeb0` perform a Euclidean XY distance test and possibly update the
cached position and region pointer. A newly selected nonzero region ID is
resolved through `0x591380`; a changed ID can instead result in a null
pointer (`0x5e6915–0x5e6967`). Thus repeated manager passes can reuse the
same availability result even as the vehicle moves; a fresh geometric
query on every pass would not automatically reproduce this transition.
A section-aware check resolves the earlier table-value qualification for
this executable: the `.rdata` section has equal virtual and raw offsets
`0x383000`, and `.data` has equal virtual and raw offsets `0x3e8000`.
The threshold at `0x7a1a50` is binary32 0.5. The three float pairs at
`0x7fc8f8` are `(0, 0)`, `(0.4, 0)`, and `(2, 20)` (0.4 is the corresponding
binary32 value). These are the host curve's knots and cutoff; arithmetic
rounding and the caller's count remain independent parity questions.
The same stored binary32 magnitude is also passed to the interpolation
helper at `0x576790`, which searches consecutive table knots and evaluates
the linear segment (`0x5a5bba`, `0x5a5bd7–0x5a5be5`,
`0x5767cc–0x576839`). The current host uses the rounded magnitude for its
gate but retains its double magnitude in the curve; values close enough to
round together can therefore receive different host moments. This narrower
rounding mismatch is distinct from the unresolved live count producer.
The host now feeds the rounded magnitude into its curve as well. A host test
uses two different vectors whose magnitudes round to the same float and whose
common component previously received different opposing moments. Their
common-component moments now agree; other floating-point differences from
the executable's extended-precision arithmetic are not ruled out.
The repeated-list-walk predicate has a concrete classifier:
`0x5a5e20` calls `0x5992b0`, saves its result, and returns nonzero for
classifier results 1 and 2, but zero for result 0
(`0x5a5e35–0x5a5e56`, `0x5a5f38–0x5a5f49`,
`0x5a6037–0x5a6073`, `0x5a60b0–0x5a60e6`). The classifier immediately
returns 0 if `0x5ed290` is true; otherwise it inspects all four
`0x5ed470` results, the stored contact count and other vehicle fields,
vector magnitudes, matrix components, and additional predicates before
returning 0, 1 or 2 (`0x5992b0–0x59942e`). In particular, a positive
hydraulic bounce input suppresses this specific reason for an extra walk;
the independent fallback and global branches can still cause one.
This also resolves one previously unidentified status consumer in the
`0x5b5cc0` path. When vehicle selector `+0x28` equals 1, `0x5ed470`
returns physics owner `+0x74 + 4*i`; for other selectors it returns 0
(`0x5ed470–0x5ed486`). `0x5992b0` returns classifier result 0 if any
of the four values is 2 or 3 (`0x5992d0–0x5992f6`), suppressing that
classifier's extra integration-list walk. Thus the increasing/decreasing
hydraulic statuses have an observable ordering effect. Status 1 and 0 both
pass this particular pair of comparisons; the equal-target distinction may
still matter to other consumers.
A full-code search for direct calls to `0x5ed470` also finds the scoring
routine `0x56f9b0`. It counts statuses 2 and 3 over the four wheels
(`0x56f9cf–0x56f9f1`), then, when that count is positive and `0x5ed290`
is false, can send a count-scaled value to score entry slot 38 (`+0x98`)
if that entry exists and is enabled (`0x56fa18–0x56fa4f`). Like slot 33,
slot 38 is absent from the previously traced drift-mask constructor, whose
allocated slots are 0–4 and 8–14. The status distinction therefore has a
scoring consumer in configurations with that entry, but the identified
drift-mask construction does not allocate it.
The local input object's `0x407400` update distinguishes statuses 0 and
1 as well. With its extension mode byte `+0x2fb` equal to 1 and latch
`+0x2fc` initially zero, it examines selected wheel bits: status 0 sets the
latch to 1, while status 1 sets it to -1 if it is still zero
(`0x407594–0x40766d`). A later selected status 0 can replace -1 with 1.
A nonzero latch then writes 1 or 0, according to its sign, to selected
`+0x1fc` extension inputs (`0x40766f–0x4076ac`). Thus the previously
observed 0-versus-1 equal-target distinction can feed back into future
extension commands on this input path; it is not merely cosmetic. A separate
caller at `0x47ddae` caches each returned status in another object.
The same callback clears the latch at `0x4079f0` only when both
extension-axis magnitudes at `+0x30c` and `+0x310` compare strictly below
binary32 0.2 (`0x4079c6–0x4079f0`). The input-object state-transfer path
also takes the latch by address at `0x406fb4`, and construction clears it
at `0x42607c`; a complete host feedback model must preserve its state
across updates rather than recomputing it from the latest status alone.
For finite axis values, extension-mode mask selection tests `+0x310` first:
values below -0.8 select `0x0c`, and values above 0.8 select `0x03`.
Otherwise `+0x30c` below -0.8 selects `0x06`, and above 0.8 selects
`0x09`; values on the thresholds do not select those branches
(`0x4075a1–0x407606`). Since `0x5ed470` returns 0 for selectors other than
1, any selected wheel in such a case sets an initially zero latch to 1.
The host currently has no driving hydraulic-input adapter, so this traced
state machine alone does not establish a safe live integration point.
`hydraulic_extension_event` and `hydraulic_extension_update` implement
this supplied-input latch and extension-mask behavior, with host tests for
axis priority, status precedence, persistent and cleared latches, threshold
boundaries, non-finite axes, and disabled mode. The caller supplies accepted
axis events, mode and four statuses; event registration, enabling, timing,
serialization and the driving adapter are not provided by this helper.
Section-aware inspection identifies the axis conversion constants as
128 and `-1/128`: an accepted unsigned event byte produces
`(128 - value) / 128` at the selected axis. The host helper now accepts
the four extension-axis event IDs and reproduces the level and saved-enable
gates, conversion and latch reset. Its tests cover ignored events, both
level gates, endpoints and neutral reset; registration and enable production
remain caller responsibilities.
In mode 2, `0x407400` clears the four bounce inputs, then selects the
first axis outside ±0.8: `+0x308` negative writes its magnitude to wheels
2 and 3, positive to 0 and 1; otherwise `+0x304` negative writes wheels
1 and 2, positive to 0 and 3 (`0x4074c4–0x407594`). The supplied-input
helper now implements that update and the corresponding four axis-event IDs,
using the same level, enable and byte-conversion rules. Host tests cover all
four directions, axis priority, the strict boundary and inactive mode.
The `0xa5` and `0xaa` button events record the current tick on an initial
press; release clears a nonzero mode and its timer (`0x4078f2–0x40793e`).
The update ignores timer values 0 and `0x7fffffff`; otherwise it interprets
the wrapped tick difference as signed, scales it by binary32 0.00025, and
compares strictly above binary32 0.22 (`0x40745d–0x4074be`). On expiry,
when the separately evaluated enable check and button are nonzero, `0xaa`
selects mode 1 and `0xa5` selects mode 2; the timer is then cleared even
if the enable check fails. The supplied-input button helper and host tests
cover the threshold, wrap, sentinels, release and disabled expiry. The
caller still supplies the current tick and enable decisions.
On the enabled-to-disabled transition, the same update clears all bounce
and extension outputs, mode, axes `+0x304`, `+0x308` and `+0x310`
(`0x407411–0x407457`). It does not clear axis `+0x30c`, the latch, held
button or timer in that block. The supplied-input control helper now models
this transition; its test also verifies that staying disabled does not repeat
the clear. Other update and restore paths can still change those fields.
The supplied-input control wrapper combines these pieces in update order:
enable transition, button timer, then the active bounce or extension mode.
An event wrapper dispatches the traced `0xa5..0xae` IDs against the saved
enable byte. A host sequence test covers press, axis input, delayed mode
selection and disable. It still requires external tick, level, enable and
wheel-status producers and is not connected to the driving adapter.
The `0x59d250` no-result fallback at `0x7a1ca4` is binary32 -10000,
matching the numerical fallback in host `ct_ground_distance`. In the
null-region branch, `0x5e72e0` also supplies surface 1 and normal
`(0,0,-1)` before the fallback (`0x5e730a–0x5e7340`); the host's world
query initializes its normal to `(0,0,1)` and supplies surface 1 on a miss.
Coordinate conventions, query-cache behavior and the subsequent dot test
must be accounted for before equating the complete results.
For a concrete no-region example, if the retail matrix row used by
`0x59d250` is `(0,0,1)`, its dot product with the fallback normal is -1,
so the steep branch returns binary32 -100 and forces surface 0
(`0x59d2dd–0x59d319`). With the host's identity up vector and its default
miss normal `(0,0,1)`, the host instead takes its regular division branch.
Both can still produce a zero clamp flag when their respective candidates
are below the lower bound, but the numerical distances and surface IDs are
different. This comparison assumes the stated matrix and miss inputs; it is
not a claim that either query system always supplies them.
The button's tick is global `0x86518c`. A full-disassembly direct-store
search finds initialization to 4000 at `0x576d01`, the usual increment at
`0x57a170`, and a separate replacement at `0x601bb2`. On the increment
path, `0x57a0e0` converts `0x865154 * 4000 + 0.5` to an integer and adds
it to the tick (`0x57a14c–0x57a170`), then clears that float. In the
`0x5813c4` manager path, `0x601a60` supplies that float and `0x609ce0`
runs before `0x57a0e0` advances the tick (`0x5813c4–0x581407`,
`0x5814e5–0x5814ea`). Other scheduler branches set the float differently,
and the replacement writer prevents treating this as an unconditional fixed
frame counter. The supplied-input button helper consequently leaves tick
production to its caller.
For the two calls in `0x407400`, `0x407370` selects binary32 threshold 30
for argument 0 and 10 for argument 1. With the master byte `0x7e94a0`
set and all four disabling globals clear, it disables the input when vehicle
`+0x430`, multiplied by binary32 2.237, is strictly above that threshold
(`0x407370–0x4073fb`). The host supplied-input predicate models these two
checks, including the unordered comparison, and tests values on either side
of the regular limit. Its `blocked` argument combines the four global flags;
their production and the vehicle-speed source remain external.
The master byte at `0x7e94a0` is initialized to 1 in the executable's
`.data` section. A full linear-disassembly search found the read at
`0x407388` and no other direct code references to that absolute address;
this does not rule out indirect configuration or bulk writes. The helper
therefore accepts the master byte as an input rather than hard-coding it.
The speed used by the enable predicate has a concrete physics producer.
Vehicle `+0x430` is embedded subobject `+0x3f0`: in the `0x5b5cc0` path,
`0x5a5540` copies matrix object `+0xa0..+0xa8` to subobject `+0x30` and
stores that vector's magnitude at `+0x3f0` (`0x5a55b0–0x5a55f0`). The
other construction performs the analogous copy at `0x5a2cb0–0x5a2cef`.
Both copies occur in the post-substep routines traced above. Separately,
`0x592160` accepts a supplied vector and writes the same magnitude field;
initialization and state-transfer paths are additional sources. In the
traced manager order, the input update before participant dispatch can
therefore observe a preceding physics copy, subject to those other writers.
The count initialization is also reachable after construction. Vehicle
routine `0x5f52c0` saves its current physics selector, requests 0, calls
`0x59f880` on vehicle `+0x40` (resetting the four count bytes to 1 and
count to 4), and later requests the saved value again
(`0x5f52cd–0x5f52e1`, `0x5f53dd–0x5f53e4`). Direct calls reach this
routine at `0x5fbd74` and `0x5fbfcb`; both then perform additional vehicle
and tracker updates. A host count derived only from the preceding wheel mask
would need to account for this reset path as well.
One concrete caller of that reset is the previously traced recovery path:
`0x6009a0` reaches `0x5fbd60` at `0x600df1` on its stored-pose branch,
which in turn calls `0x5f52c0`. Thus that recovery branch resets the
contact bytes and count as well as affecting drift scoring; the other
recovery branches require their own caller and selection conditions.
The `0x5b5cc0` owner's vtable `0x7a25e0` supplies `0x5a47b0` at slot
`+8`. That transfer routine loops over all four status words at owner
`+0x74 + 4*i` and passes each to `0x571640` as a one-byte-to-four-byte
value (`0x5a47fb–0x5a4834`). Restoring that state can therefore supply
signed noncanonical statuses independently of the hydraulic update, just as
the separate construction's status transfer can. The supplied-input host
helper accepts the status values explicitly for this reason.
For a fresh `0x5b5cc0` owner, the construction loop starts with a pointer
to owner `+0x38`, clears `+0x3c` relative to that pointer, and advances it
four bytes per wheel (`0x5b5e25`, `0x5b5f4e–0x5b5f62`). The resulting
four statuses at owner `+0x74..+0x80` start at 0 before updates or state
transfer; this supplies the initial status for the feedback path above.
The availability and wheel-query caches are the same object on the traced
`0x5b5cc0` construction. `0x604260` passes vehicle `+0x5c4` to the
vehicle `+0x40` subobject constructor, which stores it at subobject `+4`
(`0x60428f–0x6042a1`, `0x5a93a0–0x5a93c6`). The physics constructor passes
that subobject to each wheel constructor, which stores it at wheel `+0x20`;
`0x59d250` calls `0x5e7e70` using the subobject's `+4` pointer
(`0x5b5e4b–0x5b5e76`, `0x5a8160–0x5a8193`, `0x59d264–0x59d275`).
The wheel query refreshes this cache with margin 9 at `0x5e72f0–0x5e72fc`,
while `0x5f6cd0` refreshes it with margin 0 and compares availability with
the saved byte. Thus a wheel sample may change the shared region pointer
between manager transition passes; whether it does depends on the cached
geometry and queried positions.
A separate copy path at `0x60aaa0` allocates a `0x490`-byte subobject,
initializes it with the current vehicle's query and data pointers, then
copies `0x124` dwords from vehicle `+0x40` into it
(`0x60aade–0x60ab20`). That snapshot includes the four contact bytes and
count as stored, without the signed-byte recomputation in `0x59f520`.
Direct calls reach this routine at `0x60b5bd` and `0x60b5de`; the shown
copy goes out of the vehicle, so it does not by itself establish a restore
writer or a live count change.
The `0x59d250` wheel's added height field `+0x18c` starts at zero in
`0x5a8160` (`0x5a81b9–0x5a81bf`). Its wheel transfer routine `0x59c980`,
called for each of the four wheels by `0x5a47b0`, also clears `+0x18c`
when either stream direction flag is set (`0x59ca06–0x59cb6b`). A
full-disassembly search for direct stores at that displacement found other
object layouts as well; those stores do not by themselves establish a
writer of this wheel field. Aliased and bulk writes remain possible.
One same-displacement store is distinguishable by its caller:
`0x5a6ff9` writes `+0x18c` and `+0x1ac` in the effective configuration
block passed by `0x5ac4f0` at `0x5ac5b7`, using 0x20-byte spacing. It
is not the identified four wheel objects' `+0x18c` store. This classification
does not exclude other aliases to the wheel field.
Another direct `+0x18c` store at `0x593b31` belongs to the collision
participant path: `0x593a40` reads its vehicle pointer at `+0x130`, writes
matrix-like fields beginning at `+0x150`, and is slot `+0x60` of the
participant table `0x7a2470`. That receiver is not the wheel constructed
by `0x5a8160`, so the shared displacement does not make this a wheel-height
writer.
For the two additional hydraulic-disabling flags, full direct-address
searches find several writers of byte `0x89e7e3`. One setup at `0x4ff0e0`
sets it to 1 (`0x4ff100–0x4ff124`), while `0x5322e0` sets it to 1 only
when record bytes `+0x34 != 2` and `+0x0f == 2`, otherwise clearing it
(`0x532386–0x532399`). Direct calls reach these routines at `0x5269fb`
and `0x5325f3`/`0x58192a`, respectively; other writers remain distinct.
The direct-address search for dword `0x89010c` found reads but no explicit
store. Indexed, aliased and bulk writers are not excluded, so neither flag
is assumed constant by the host predicate.
A whole-disassembly search for `0x124`-dword copies found a separate
snapshot-and-restore pair. `0x455d40–0x455d91` allocates and initializes a
`0x490`-byte subobject, copies vehicle `+0x40` into it, and saves the pointer
at owner `+0xc0`. On the branch at `0x4562bc–0x45630d`, after calling
`0x5fbd60`, the code copies those `0x124` dwords back to that vehicle's
`+0x40`. This restores the stored contact bytes and count verbatim after the
reset, rather than recalculating the count from the bytes. The branch requires
the two compared owner floats to compare equal; the complete state-machine
entry conditions and other bulk-copy paths remain separate. This is a real
bulk writer distinct from the outgoing-only `0x60aaa0` snapshot.
Both copies are inside the state transition routine `0x455c80`. Its first
jump table dispatches the outgoing state 0 to the snapshot path; its second
jump table dispatches incoming state 0 to the restore branch
(`0x455c99–0x455ccd`, `0x4561db–0x45627a`, tables `0x4568b8` and
`0x4568f8`). For example, `0x443719` requests state 4 after a successful
preceding check, and `0x45699b` requests state 0 after its own nonzero
check. The restore's float-equality condition still applies; these calls alone
do not prove that a particular session takes both sides of the pair.
On the outgoing-state-0 snapshot path, `0x455cd4–0x455d13` obtains the
vehicle from global `0x890080`'s `+0x1c`, saves it at owner `+0x1c78`,
clears both comparison fields `+0x1c64` and `+0x1c68`, and requests physics
selector 0 before copying. The transition routine can subsequently change
`+0x1c64` for incoming states above 8 (`0x4561fc–0x456268`). Consequently
the equal-field restore is conditional on the intervening state changes,
not an unconditional inverse of every snapshot.
A section-aware inspection of the 16 binary32 values at `0x800bf8`
confirms the samples used by host `ct_bump`: `[-0.5,-0.2,0.5,0.2,
-0.4,-0.1,0.2,0.5,-0.2,-0.5,0.4,-0.3,0.3,0,-0.2,0.1]`, with each
decimal interpreted as its binary32 value. The executable's index arithmetic
uses `-5*i*j - 3*(i+1)*(j+1)` masked by 15 (`0x5d3d40–0x5d3d51`),
matching the host's periodic sample selection for ordinary finite coordinates.
This does not settle out-of-range conversion or intermediate-rounding cases.
Vehicle transfer `0x5fb5f0` dispatches the selected physics object's slot
`+8` before transferring vehicle state `+0x38` and then its embedded
subobject through `0x59f520` (`0x5fb8f0–0x5fb917`). For selector 1,
that first dispatch reaches the four status transfers above; the later
subobject transfer can recompute the contact count from signed bytes. A
manager loop calls the vehicle transfer at `0x5ff9c6` for each entry in its
vehicle array. The serialized statuses and reconstructed count are thus
separate inputs even within the same transfer sequence.
The vehicle-array transfer is reached through `0x5ff890`, called by
`0x60a610` at `0x60a636`; the latter is called from the stream path at
`0x57c05c`. Stream direction flags and the earlier stream setup control
whether it records or restores, so the call chain establishes a concrete
transfer route without asserting that ordinary live frames restore state.
`rr_drift_route_refine` now composes the local interval refinement and the
traced alternate-node branch for caller-supplied nodes, bounds, active
segments and route positions. In the linked branch it rereads the current
best node before each of the three link slots (`0x5d9fee–0x5da0a9`), so an
improved candidate can change later links. The host tests cover that chain,
the radius-search branch, and a linked node whose sentinel changes after
local refinement. The caller still supplies a valid cached node, prepared
segment state and matching point array; route assembly and live tracking are
not wired by this helper.
`rr_drift_route_track` composes the supplied-data portion of `0x5d9e30`:
cache reacquisition, node refinement, the prior-parameter or local-index
seed, the 0.05-tolerance spline search, projected position, signed tangent
and normalized progress. It also reproduces the no-active-node fallback.
Host tests cover a straight route, reversed placement and that fallback.
The caller must supply prepared active segments, spline controls, placement,
matching node arrays and a positive route length; route assembly, update
scheduling and scoring integration remain separate. The host rejects invalid
inputs and does not claim bit-for-bit extended-precision equivalence.
The tracker constructor initializes its update threshold `+0x38` to zero
(`0x5dedc6`). Its first Manhattan-distance comparison tests only the x87
less-than flag; finite distance zero therefore reaches `0x5d9e30`, as does
any positive finite distance (`0x5dedc9–0x5dedf3`). This corrects the earlier
zero-position interpretation. An unordered comparison takes the skip path.
`rr_drift_route_step` applies the position-change gate before the
supplied-data tracker update. A host test verifies that a sub-threshold move
leaves the previous tracking state intact and that equality triggers the
update. Its threshold remains caller-supplied; constructor initialization
uses zero as described above.
The local source test also projects a supplied midpoint node through the
new tracker for each of the 2,923 installed segments, using its fallback
endpoint controls and sampled distances. All 2,923 projections stayed
within 0.01 metres. This tests real segment geometry with a single supplied
active segment; it does not validate multi-segment assembly or live tracking.
The local source test now decodes each event's nodes, segments, barrier
state and matching `0x3414c` outline together, and calls the supplied-data
route selector in both directions. All 105 installed event files produced a
nonempty selection in both directions. This is an assembly and input
compatibility check, not a comparison against recorded retail selections;
placement, auxiliary paths and runtime lifecycle still require tracing.
Main-route setup first calls `0x5d9a00`, which frees and clears every
segment's spline pointer, then initializes manager length `+0x18` and wrap
threshold `+0x1c` both to 1 (`0x5e5bb9–0x5e5bdc`, `0x5d9a00–0x5d9a54`).
The first placement's endpoint tracker therefore has no prepared segment and
gets base 0; later iterations can see splines already prepared by earlier
iterations. During this initial pass the wrap threshold is 1, not half the
length. `rr_drift_route_delta_with_half` exposes the independently supplied
threshold, with a host boundary test; the existing convenience helper remains
appropriate after setup sets the threshold to half the final route length.
For the initial 1/1 values, the difference between the two wrap thresholds
occurs only for absolute deltas at most 1, below the alternate-cost penalty's
40-unit threshold. Other manager states still need their actual values.
`rr_drift_route_place_main` now composes the fresh main-route placement pass
with caller-owned controls and distance buffers. It clears prepared flags,
tracks each direction-selected endpoint against earlier prepared segments,
constructs its neighbor-dependent spline, samples distances, places its nodes,
and activates it for the next iteration. Host tests exercise a two-segment
route in both directions. The helper uses manager length 1 during this pass;
the initial independent wrap-threshold distinction above cannot change the
finite alternate cost because both outcomes fall below its 40-unit penalty.
The caller still supplies decoded records, selection order and buffers, and
auxiliary paths and live integration remain separate.
The local source test now also performs that fresh placement pass after
each of the 105 forward and reverse selections. All produced finite positive
lengths with caller-owned buffers. This is a structural and input-coverage
check; it does not compare the resulting bases or lengths with retail runtime
state, and it does not exercise auxiliary paths.
Auxiliary discovery is enabled by outline byte `+4`. For each existing
path's segment it examines four outgoing links in the direction-selected
group, starting a null-target `0x5d53d0` search only when the linked segment
has no prepared spline (`0x5e5f0e–0x5e6026`). On reaching a prepared
segment, the null-target branch requires the stored direction to match,
uses that segment's entry position, substitutes total route length for a
zero entry only on a loop, and rejects an entry before the start or an
advance smaller than half the accumulated branch cost
(`0x5d5470–0x5d54f0`). The host `rr_drift_route_find_connection` now models
this supplied-data search, including link order, cost/depth limits and loop
fallback. Tests cover the half-cost boundary, direction and zero-entry
branches. The host rejects nonpositive accumulated cost and invalid inputs;
this primitive does not yet discover or place the complete auxiliary paths.
For the local forward and reverse main-route selections with auxiliary
search enabled, the source test now checks the first wave of outgoing links
to unprepared segments. All 284 such starts found a connection using the
supplied-data search and placed main route. This is a local structural check;
it does not compare the chosen paths with retail output or add the discovered
paths before looking for later waves.
The placement pass now also has a supplied-data auxiliary wrapper. It leaves
previously prepared paths active, temporarily deactivates each segment while
tracking its endpoint, places once at scale 1, derives the attachment scale,
and places again at that scale (`0x5e4903–0x5e4939`,
`0x5e60a6–0x5e60f3`). The auxiliary path is open even when the manager's
main route is a loop, so the helper keeps those two choices separate. A host
test places a curved branch between two points on a prepared straight route
and checks the scaled endpoints. The host rejects invalid or nonpositive
first-pass intervals; callers still own path discovery, storage and lifecycle.
The local source test now places each of those 284 first-wave auxiliary
connections independently against its prepared main route. Both passes
completed with finite results for all 284. The test removes each trial path
before the next one, so it does not cover the retail loop's later waves or
compare resulting attachment scales against runtime values.
`rr_drift_route_expand_aux` now walks the prepared main path and newly
added paths in order, searches unprepared outgoing links, performs both
placement passes, and makes each added path available to later searches.
The host enforces the traced 16-path and 128-segment limits and reports
capacity or invalid-input failures rather than silently truncating. A focused
branch test passes. On the local 105 event files in both directions, the
source test completed all 210 expansions and added 332 auxiliary paths.
Those counts are structural checks against local inputs, not recorded retail
path comparisons; event loading and runtime scoring integration remain
separate.
`RrDriftRoute` now owns decoded caller-supplied node, segment and barrier
chunks, builds the selected main and auxiliary routes, retains spline buffers,
and updates a tracker. Its first update always initializes the tracker,
including at `(0,0)`; later updates use the supplied distance threshold.
The local source test creates and destroys all 210 directional route objects,
compares their lengths and path counts with the independently assembled
supplied-data pass, exercises tracker updates, and rejects malformed input.
The same local test passed with undefined-behavior instrumentation. This is
not connected to the race lifecycle or scoring, and matching those paths and
retail runtime outputs still requires further work.
`rr_drift_route_marker` now combines the traced marker selection and a
separate temporary route tracker, returning marker position and percentage or
the nonnegative fallback with the single >100 wrap. The host rejects malformed
or non-finite matching rows. The local test exercises found, absent, malformed
and fallback cases against each owned route, and checks that marker lookup does
not change the live tracker. Marker names, track selection, start/finish
configuration and live scoring remain caller responsibilities.
For the ordinary marker-setup branch, `rr_drift_route_markers` now selects
the forward or backward start and optional finish names, supplies the 5 and
start-plus-95 fallbacks, and copies the start result when no separate finish
is requested. The backward finish lookup passes selector 0 at `0x5ee850`,
while the forward finish passes the supplied selector at `0x5ee710–0x5ee73b`.
Tests cover that difference, both fallback forms and the case-sensitive name
hash. Other setup modes that bypass this branch remain outside the helper.

The forward start lookup at `0x5ee65f–0x5ee66c` passes selector 0, whereas
the backward start at `0x5ee79a–0x5ee7ac` passes `0x89e7d4`. The host helper
uses those direction-dependent selectors; a multi-record test checks both.
The selector is settings object `0x89e7a0 + 0x34`. Its constructor
`0x5ed5f0` clears the object and explicitly writes zero at `0x5ed648`.
The settings transfer routine passes that field to `0x571640` at
`0x5ed7a1–0x5ed7ad`; `0x579190` resets the object and invokes the transfer,
and `0x57bfe0` also invokes it before the vehicle transfer. The transfer
dispatches by its stream flags (`0x571652–0x5716b4`), so initialization
alone does not prove a restored session's selector remains zero. A direct
absolute-address scan finds the two marker reads but no absolute store;
stores through settings-object aliases remain possible.
The route source test also loads each event directory's `0x34146` marker
chunk and evaluates start and finish lookup on all 210 local event directions.
It checks successful finite results, including fallback when a name is absent;
this is an asset compatibility check rather than a retail output comparison.

A follow-up scan for the score-manager pointer loaded from an object
`+0x1d4` followed register-to-register copies for up to 100 linear
instructions and looked for an access at manager `+8` (row 2). It found no
match. The scan stops on return or loss of all tracked registers and does
not model stack spills, calls, control-flow merges, pointer arithmetic or
indirect stores, so it does not exclude a row-2 producer through those paths.

The ordinary setup also looks up `SplitTimeBoundary1` and
`SplitTimeBoundary2`, in that order for forward and the opposite order for
backward. Their fallback percentages are start plus 33 and 66, each wrapped
once above 100. If a separate finish is present, `0x5ee8e0–0x5ee998`
compares each resulting percentage for equality to its default and replaces
an equal value with start plus respectively 0.33 or 0.66 times the
finish-minus-start span. The x87 comparison uses the unrounded intermediate
start-plus-offset; the host retains that distinction for finite inputs.
`rr_drift_route_markers` returns these two split results as well. Focused
tests cover direction, fallback and replacement. The 210 local routes also
exercise the installed marker chunks; a census of those chunks found no
records with the three split names, so these checks use fallbacks there.
The optional `SplitTimeBoundary3` lookup is returned when present. The names above correct an
earlier transcription of the executable's string data.

Connecting the new tracker tangent to the wrong-way predicate requires the
retail vector-to-turn conversion as well. `0x600710` sends both route and
motion XY vectors to `0x43e6d0`, which chooses a quadrant and calls
`0x43c490` on a normalized component (`0x43e70c–0x43e7cc`). The latter
uses indexed entries at `0x7ea628` and `0x7ea62c` and an integer conversion
(`0x43c4d8–0x43c562`), rather than calling a library atan2 directly.
Consequently the existing tangent vector alone does not establish exact
16-bit angle values at the 110-degree comparison boundaries. Region
overrides and the retail count supplied to the same predicate remain separate
inputs.

`rr_drift_wrong_way` now combines that existing supplied-angle geometry with
the region branches at `0x600710`: no route clears the flag; type 0 clears
it; type 1 substitutes its supplied direction; and types 2 and 3 request the
reset side effect, clearing the flag on a successful reset. The caller must
perform that side effect and supply its result. Tests cover each branch,
including a reset request with no route. Region lookup, exact turn conversion,
and the live scoring connection remain outside this supplied-input helper.

`0x5ded10` searches region types 0, 1, 2 and 3 in that order. For each type,
`0x5d9bf0` walks its range by signed record size, first applying the inclusive
XY bounds at `+0x20/+0x28`, then the polygon at `+0x44` with its signed
vertex count at `+0x40`. For ordinary finite points, `0x43d890` uses a
horizontal parity ray with a half-open vertical edge interval and a strict
rightward intersection. `rr_drift_wrong_way_region` implements this search
on bounded supplied `0x3414a` records and rejects malformed lengths and
non-finite used coordinates. Tests cover overlap priority, edge inclusion,
invalid size and all 105 local event region chunks. The host computes polygon
intersections in double precision; exact x87 behavior at extremely close
boundaries is not established. Reset side effects and conversion of a type-1
direction vector to retail turn units are still supplied separately.

For region types 2 and 3, reset handler `0x5fbe00` accepts a zero `+0x14`
threshold directly; a nonzero threshold additionally requires vehicle `+0x5cc`
and vehicle `+0x68` strictly below that threshold. Type 2 sets vehicle
`+0x96c` to 1; type 3 calls `0x5fbd60` with the region pose, except when
region `+0x30` matches the hash of `PCDEMO`, in which case it returns zero.
`rr_drift_region_reset` models this decision for finite supplied values; it
does not perform the vehicle mutation or pose reset. Tests cover both effects,
the excluded tag, the threshold boundary and the readiness gate. An offline
census of the 113 local Paths files found type-3 records with that excluded
tag in 61 files and tag zero in four, all with zero threshold. Other assets
and non-finite fields are outside that census.

The enclosing update orders the controller-byte refresh before drift scoring:
`0x60a240–0x60a254` iterates controllers through `0x602650`, then, when the
race manager exists, calls `0x6076d0` at `0x60a28f`. That routine iterates
eligible race entries and calls `0x6016a0` at `0x607774`; the latter calls
`0x5f7a00` for the drift selectors, which reaches `0x56ed40` and its
`0x56dee0` byte read. Entry and scoring gates still apply, but this path
uses the refreshed byte in the same outer update.

The type-2 pending flag has a scoring consequence on a later eligible vehicle
update. `0x6012fe–0x601338` checks vehicle `+0x96c`; for participant type 1
with participant `+0x900` clear, it calls controller `0x6009a0` and clears
the flag. Under either drift selector, that controller calls `0x56dfa0`
(`0x6009e3–0x6009fe`). The latter sets drift object `+0x1c` and, if row 0 is
enabled and in state 0 or 1, calls `0x56d5c0`; it also restores row 0's
`+0x1c` multiplier to 1 when the row is enabled. The vehicle update precedes
the controller region pass in the traced outer loop, so a flag newly set by
that pass is consumed on a subsequent eligible vehicle update. This chain
does not make the host collision boolean equivalent to the reset event.

`rr_drift_route_create_package` now finds the single node, segment, group and
outline chunks in a supplied Paths file, selects the requested event outline,
and constructs the owned route using caller-supplied direction and barrier
hashes. It rejects malformed framing, missing or duplicate required chunks,
and absent event outlines. The source test constructs all 210 local event
directions through both package and individual-chunk entry points and compares
their lengths and path counts; this is not yet a race-lifecycle integration.

For an accepted type-3 region, `0x5fbe98` calls `0x5fbd60` immediately.
That routine calls the vehicle reset `0x5f52c0`, then requests an update of
the embedded route tracker from vehicle position `+0x60` via `0x5da330`
(`0x5fbd74–0x5fbd83`), before its later vehicle-query refresh. Thus an
accepted region can change both the physical state and the tracked position
before the subsequent score pass; simply clearing the wrong-way flag does
not model that side effect.

The package constructor now owns a copy of an optional `0x3414a` region
chunk. `rr_drift_route_region` applies the type-0-through-3 lookup to the
owned tracker's last sampled position after its first update, and returns a
route-owned record pointer or no match. The local package test compares this
lookup against the original chunk for all 210 event directions and checks
that it cannot be used before tracker initialization. Reset effects, angle
conversion and integration with vehicle state are still caller inputs.

A corresponding linear alias scan for the other-participant pointer follows
register copies after loads from an object `+0x1d8`, for up to 100
instructions, and looks for a store at the resulting pointer's `+0x10`.
It found none. As with the row-2 scan, this does not model spills, pointer
arithmetic, indirect calls or control-flow merges and does not establish that
the pointer cannot be assigned by another path.

Correction to the earlier directional timer description and host approximation:
`0x56df3d–0x56df65` adds the constants 4 and 1 before comparing elapsed time,
so the timestamp is cleared when elapsed exceeds 5 seconds, not 4. The
separate remaining-time field is set to `5 - elapsed` only after elapsed
exceeds 1; the angle gate tests the timestamp itself. The replay clock at
`0x8651ac` is advanced by `0x57a050` using the supplied frame value at
`0x865198`, multiplication by 4000, addition of 0.5 and truncation
(`0x57a08b–0x57a0c9`); its direct caller is `0x5814e5`.
`rr_drift_directional_tick` models the supplied-clock timestamp, sentinel,
signed wrapped difference, binary32 tick scale and remaining field. For the
stored tick scale, 20,000 ticks is already just over 5 seconds. The host's
existing elapsed-time approximation now uses 5 seconds; it still does not
use the retail clock or reproduce the zero-timestamp sentinel. Tests cover
expiry, the one-second threshold, wrap, reset and the corrected host gate.

Another direct writer of vehicle `+0x96c` is `0x5ecba0`, called from the
vehicle update `0x6012f9` when participant `+0x900` is clear. It requires
vehicle `+0x3c` participant byte `+0x18` nonzero, vehicle `+0x424` equal
to 4, and a successful `0x5e7e70` query whose returned height is strictly
greater than vehicle `+0x68` plus 0.25. `rr_drift_ground_reset_pending`
implements this finite supplied-input condition; the actual participant,
wheel count and cached terrain query remain separate inputs. Tests cover each
gate and the exact height boundary.

The participant byte has a concrete pair-lifetime source. Base constructor
`0x5a057f` clears it. For the vehicle participant table `0x7a2470`, slot
`+0x80` is `0x5a0590`, which increments the byte, and slot `+0x84` is
`0x5929c0`, which decrements it. Pair creation `0x5a9b10` invokes `+0x80`
on both participants (`0x5a9b6f`, `0x5a9b84`); pair cleanup `0x5ae470`
invokes `+0x84` on both (`0x5ae483`, `0x5ae498`). These byte operations wrap
and count pair callbacks for that table; they are distinct from the
near-vertical event counter at participant `+0x120`.
The type-3 table `0x7a22a8` uses the same two methods. A normal solver path
at `0x5af105–0x5af11c` calls pair creation only when the pair's existing
event pointer is null; the other direct creation call is the previously
documented state-transfer path at `0x5ae2a4`. Cleanup is called at
`0x5b22ff`. These are pair creation/cleanup callback counts rather than
individual solver impulses, and the transfer path can also change them.
The creation routine calls both virtual methods even if event allocation
returns null, so the byte is not invariably the number of retained events.

Vehicle update `0x604740`, called at `0x60a076`, has two further pending
reset writes. Every 32 frames under the `(frame + 7) mod 32 == 0` test,
when physics selector `+0x28` and cached region `+0x5cc` are nonzero, it
queries the current XY point, X plus 1, and Y plus 1 via `0x5e7e80`; if
all three fail it sets `+0x96c` (`0x6048a0–0x604928`). Separately, if the
distance between the tracker's sampled and projected positions exceeds 5000
and global `0x81cb88` is zero, it sets the same flag (`0x604932–0x60496d`).
`rr_drift_route_reset_pending` models these conditions from supplied query
results and distance, with tests for phase, selector, query and threshold
boundaries. It does not substitute the host's different region-query cache.

The controller update also sets `+0x96c` at `0x602719` on an open, prepared
route in race state 4. It computes start percentage minus tracker progress
times 100, requires that value positive, requires route length times the
stored difference times the binary32 0.01 constant to exceed 30, and then
requires the negated dot product of route tangent and planar vehicle
velocity to exceed 1. `0x5e5bb0` initializes manager `+0x24` from the
outline's loop byte and sets manager `+0x26` after setup; those are globals
`0x88f2bc` and `0x88f2be` in this path. `rr_drift_start_reset_pending`
implements the finite supplied-input calculation and tests its mode,
direction and threshold gates. The live tracker, clock order and pending
vehicle-reset side effects still need integration.

Vehicle transfer can also restore pending reset state. On the read branch,
`0x5fba4f–0x5fba6e` obtains a byte through `0x5716c0`, writes its low
nibble to `+0x96c` and its high nibble to `+0x970`; the write branch packs
the corresponding bytes at `0x5fba76–0x5fba92`. The consumer tests
`+0x96c` for nonzero, so restored values 2–15 also request the subsequent
reset. This path is part of the already traced vehicle state transfer, not
evidence that ordinary live updates always restore the flag.

The generic setter `0x5ebf60` writes vehicle `+0x96c = 1`; direct callers
include `0x42427b`, `0x42af7a`, `0x42c448` and `0x5a5f22`. The last is in
the previously traced physics classifier `0x5a5e20`, called by
`0x5ab0dc` and `0x5abb1e`. When classifier result is 2, this path can set
the reset after its clock difference exceeds 1 second, provided the final
physics-owner argument is non-null and `0x5ee250` is false. The timer is
initialized when zero or `0x7fffffff`; an earlier orientation and player
eligibility branch can clear it. `0x5ee250` itself returns true only when
the race object's word `+0x10` and global mode `0x89e7b0` are both nonzero.
Thus classifier output alone does not determine the reset. The other three
setter callers have their own input/control predicates and are not represented
by the supplied reset helpers above.

One of those setter callers is the update at `0x424210`, slot `+8` of the
table installed by constructor `0x4241c0` (`0x7857e8`). The constructor saves
clock `0x86518c` and clears a one-shot byte; the update requests a reset at
`0x42427b` when the signed wrapped clock difference times the binary32 tick
scale reaches 5 seconds and the byte is clear, then sets that byte. The
constructor's direct callers include `0x426485`, `0x4273ae`, `0x42d323`,
`0x42d923` and `0x42dc7b`. `rr_drift_delayed_reset` models the supplied
clock and latch; tests cover the threshold, wrap and one-shot behavior.
The host does not yet reproduce the surrounding controller state's lifecycle.

The separate caller at `0x42c448` first tests `0x5ebfa0` and skips the
request while that predicate is true. `0x5ebfa0` rejects timestamp 0 and
`0x7fffffff`, then compares the signed wrapped `0x86518c` difference times
the binary32 tick scale strictly below vehicle `+0x978`; `0x5fbd60` and
`0x5ebf70` can write the timestamp and duration. `rr_drift_reset_cooldown`
implements this supplied-clock comparison with tests for sentinels, wrap and
the boundary. The surrounding `0x42c448` input and state predicates still
need their own callers and producers before live integration.

In that path, `0x42c3d2–0x42c3ed` adds `abs(race +0x18) * route_length`
to the window at controller `+0x73c`. `0x576970` increments its sample
count up to capacity, adds the new sample and subtracts the overwritten one,
updates the circular index, and stores the mean. `0x42c423–0x42c448`
requires a full window with mean strictly below binary32 0.2, a false reset
cooldown and a supplied `0x5f1160` distance of at least 50. Its outer gates
also require a prepared route, selected modes, a controller subobject, an
eligible race and an expired sample timer. `rr_drift_sample_push` implements
the finite supplied-storage window, and `rr_drift_stalled_reset_pending`
implements the final gates with outer eligibility supplied. Tests cover
window fill, replacement, threshold, cooldown and distance. The source of all
outer eligibility and the live sample cadence remain separate.
The constructor at `0x420617–0x4206b2` initializes the `+0x738` countdown
to 1.5 seconds and constructs the `+0x73c` sample window with capacity 10
via `0x579f20`. When the other outer gates allow it, `0x42c3a3–0x42c3cd`
steps that countdown and restarts it at 1.5 seconds before adding the sample.
The countdown initializer rounds `seconds * 4000` by adding 0.5 and
truncating (`0x401840`); `0x577310` subtracts truncated `dt * 4000`, clears
negative results and treats zero and `0x7fffffff` as inactive.
`rr_drift_countdown_start` and `rr_drift_countdown_step` implement those
operations for bounded nonnegative supplied times, with cadence and sentinel
tests. The controller's outer eligibility gates still affect when it runs.

At setter caller `0x42af7a`, the controller's `+0x6fc` object must exist and
its virtual `+0x1c` must return nonzero; mode 7 takes another branch. One
construction path at `0x42c8ad–0x42c8b8` supplies an object built by
`0x40caf0`, which installs table `0x7848a0`. Its `+0x1c` is `0x40ca10`;
that method returns true only when its own slot `+0xc` returns 3. This table's
`+0xc` is `0x40cb20`, which returns 1, so that particular constructed object
does not trigger this reset branch. Other writers of controller `+0x6fc`
and their tables remain separate cases.
The sibling construction at `0x42c849–0x42c854` uses `0x40cb30` and table
`0x784900`. Its `+0x1c` is also `0x40ca10`, while its `+0xc` is
`0x408cd0`, returning 2. That sibling also returns false at `+0x1c`.

`0x5ee150` compares current and previous route percentages against each
marker using the route's single +/-100 wrap when looping. A current
difference whose absolute value exceeds 25 is rejected; a previous negative
and current nonnegative difference is a forward crossing, while previous
nonnegative and current negative is backward. It derives a tick estimate
from the current difference and route length only when forward speed exceeds
1, using the binary32 0.01 factor and the 4000-Hz conversion.
`rr_drift_marker_crossing` models these finite supplied-input decisions.
`rr_drift_crossing_apply` models the corresponding signed-byte lap and
maximum-lap updates, finish-only backward clamp, and forward marker ordinal
at `0x5f7ce6–0x5f7d1f` and `0x5f7e07–0x5f7e31`. Tests cover forward,
backward, loop wrap, the distance and speed gates, and the lap clamp. The
other per-marker timing arrays and live race lifecycle are not modeled by
these helpers.
`rr_drift_progress_step` now composes those operations in supplied marker
array order and computes the resulting marker-relative progress with the
updated signed lap. It leaves the state unchanged on malformed inputs and
has forward/backward finish-crossing tests. Its caller supplies eligibility,
the actual marker array and previous percentage; retail's timing arrays and
the race lifecycle remain outside this composition.
`rr_drift_route_marker_array` now produces the lookup order and start/finish
indices for the ordinary setup branch: start first; optional boundary 3
before the two directional splits for backward or after them for forward;
and an optional separate finish last. Without a separate finish, its index is
the start index. Tests cover both directions, the optional boundary and the
copied-finish case. This supplied array can be passed to
`rr_drift_progress_step`; lifecycle and timing arrays remain separate.
The local source test composes installed marker chunks, ordered arrays and a
sample progress update for all 210 event directions; this checks compatibility
and finite output rather than comparing against captured retail progress.

At 19:18 UTC, the focused route-source and drift-rule tests pass, including
the new marker composition; the drift-rule vectors also pass undefined-
behavior instrumentation. The required full build and suite were started
before the latest marker changes and remain in progress under heavy disk I/O.
Run the required build and suite again against the final committed sources
after that run completes. Continue the row-2 writer/alias investigation,
the exact vector-to-turn table, and the vehicle/query/reset lifecycle before
connecting these supplied-data helpers to scoring.

For the local `0x34a07` table at `GLOBALB.BUN` offset `0x76e210`, row 2
has row/type bytes 2/2, timed byte `+6 = 1`, drift mask `+7 = 0x04`, and
float fields `+8 = 0`, `+0xc = 0.3`, `+0x10 = 10`, `+0x14 = 0`,
`+0x18 = 1`, `+0x1c = 1`, `+0x20 = 1`, `+0x24 = 1`, and `+0x28 = 100`.
The row is allocated by the drift constructor and has timed-row data, but
these table values do not identify a producer or establish that a bonus is
activated in an ordinary drift. The other row-state and alias paths above
remain under investigation.
The table pointer `0x864624` is assigned by the `0x34a07` chunk callback
`0x56c4c0`, which aligns the payload address to 16 bytes, and cleared by the
matching unload callback `0x56c4e0`. A direct-address store scan finds those
two writers. A size-bounded signature scan of the installed `GLOBALB.BUN`
found the single `0x76e200` candidate used above; this does not exclude
other loaded files, aliases or replacement data at runtime.

The earlier full build and test suite finished successfully at approximately
19:21 UTC. A new required build and suite were started afterward against the
latest committed implementation; their output is in `build/scratch` as
`drift-latest-build.log` and `drift-latest-tests.log`. The earlier run began
before the final marker-array changes, so its success alone does not verify
the final build.

A further full-disassembly scan for immediate dword stores of 0 or 1 to
`+0x14` found 337 sites. Restricting to the same register also accessing at
least two of `+0x1c`, `+0x24`, `+0x28`, `+0x2c`, `+0x34`, `+0x38` within
20 instructions leaves 12 non-stack sites: `0x44404a`, `0x4440aa`,
`0x44cdc3`, `0x44d3d8`, `0x44dc98`, `0x44de20`, `0x44e2e1`, `0x45a306`,
`0x522a41`, `0x573155`, `0x5d4a51` and `0x67617b`. The first pair accesses
an object whose `+0x1c` target has `+0x280/+0x284` fields; `0x522a41`
initializes an object with vtable `0x79b78c`; and `0x573155` is an
initializer called at `0x44bf05/1c/33/4a`. These observations do not make
those receivers score rows. The remaining candidates still require caller
and object classification; the scan also misses register-valued stores,
indexed or adjusted-base writes and control-flow aliases.
The five `0x44cdc3`, `0x44d3d8`, `0x44dc98`, `0x44de20` and `0x44e2e1`
sites install table `0x787cf0` and copy from a `+0x1c` target's
`+0x280/+0x284` before calling `0x48f760`, matching the unrelated layout
at `0x44404a/0x4440aa`. The `0x67617b` store is an argument at `[ebp+0x14]`
in a stack frame rather than an object field. The `0x45a306` receiver also
sets `+0`, `+4`, `+8` and `+0x24` to `-1` in its surrounding cleanup; it
needs its own caller trace before any stronger identification.
At `0x45a2a0`, that receiver is selected from a global array at `0x82a5d8`
with stride 40 after `0x45a0c0` returns an index; its `+0x14` is passed to
a callback before being cleared. Its direct callers are `0x45a3b5` and
`0x73b07d`. The nearby `0x45a213` writes that field from `0x45a100`, so this
site is an array-entry pointer cleanup rather than an identified score-row
state write.
The `0x5d4a51` store belongs to constructor `0x5d4a20`, which initializes
two linked structures at offsets 0 and `0xd0`. Its direct call at `0x5e8abe`
constructs array entries at stride `0x190`, supplying adjacent entries and
records at stride `0x38`; that is a different object layout from the score
row allocation. The scan's candidates still do not exhaust other stores.
All 12 candidates from this particular proximity filter have now been
classified as stack/array entries or different constructed layouts; none
establishes a row-2 writer. Continue with the broader store forms and
alias paths excluded by the filter.

At 19:24 UTC, the current focused drift-rule test and its undefined-behavior
run pass, as does the installed-route marker/progress composition test. The
fresh `drift-latest-build.log` / `drift-latest-tests.log` run is still in
progress; inspect its result and rerun the required build and suite if it was
interrupted. The row-2 investigation has not yet covered register-valued,
indexed, indirect or adjusted-base writes. The exact vector-to-turn data
table and live vehicle/query/reset lifecycle also remain to be traced.

A follow-up scan found 2,750 direct register-valued dword stores to `+0x14`.
Restricting to non-stack receivers with nearby same-register `+8`, byte
`+0x10`, and at least two of `+0x1c/+0x24/+0x28/+0x2c/+0x34/+0x38`
within 35 instructions leaves `0x4855d2`. Its constructor writes vtable
`0x789ec8` at `+0`, clears `+8/+0xc`, and stores the object at owner
`+0x9c` (`0x4855bb–0x4855e1`), a different layout from the score row.
The broader list has 255 non-stack sites under a looser three-field filter
and is saved in `build/scratch/score-register-store-candidates.txt` for
continued classification. Neither filter covers aliases, indexed stores or
all code paths.
Within the `0x56xxxx` range the looser list contains `0x56c6ba`, the
previously traced row-state transfer, and `0x560e8c`, whose constructor
installs vtable `0x79be44` and initializes a different object layout. The
other address ranges in the saved list still require classification.
For example, `0x5da228` writes the previously traced route tracker `+0x14`
alongside its `+0x10`, normalized progress and tangent; `0x5ed61e` is the
race-settings constructor, and `0x5fc7e4` is the race-manager constructor.
These are different receivers despite the shared displacement.
`0x5f6874/0x5f688b` initialize matrix-like blocks with repeated diagonal
values at `+0/+0x14/+0x28/+0x3c` and other components cleared, so those
two candidates also do not identify a score row.

A full saved-disassembly search for direct stores to displacement `+0x6fc`
finds additional controller-object replacement paths beyond the two setup
cases above. `0x402070` calls the old object's virtual `+0x48` with controller
`+0x54`, then, if it still exists, calls virtual `+0` with 1 and clears the
field. `0x42aa20` invokes that cleanup before selecting constructors through
a jump table; its branches include `0x40ca20`, `0x40ca70`, `0x40cab0`,
`0x40caf0`, `0x40cb30`, `0x40cb80` and `0x40daf0`. If no object is
installed, its fallback allocates an object with table `0x784900` and type
8, or leaves the field null if allocation fails. Direct calls include
`0x42c092/0x42c0a6/0x42c0ae` with selectors 1/3/2, `0x42c662` with 7,
`0x42ca53` with 7 or 8, and `0x42b332` with 11. The selector-to-table
mapping and virtual slots for the remaining tables still need verification;
the displacement search alone does not exclude adjusted-base writes.

Other replacements are made by `0x428510` (table `0x784ba8`, type 6),
`0x4285a0` (table `0x784b58`, type 5), `0x429b00` (table `0x784af8`,
type 4), and `0x428630` (constructor `0x40dba0`, table `0x784bf8`, type 9).
The first two reuse an existing object of the same type; otherwise they call
`0x402070` before replacement. The type-9 path likewise updates an existing
type-9 object or replaces it; direct callers include `0x42a819` and
`0x42a920`. `0x429c63` calls the type-4 replacement, and `0x42ef36` calls
the type-5 replacement for participant types 2, 3 or 4 after an additional
predicate. These paths do not yet establish the result of virtual `+0x1c`
in the reset branch.

The neighboring conversion `0x43c570` is a separate quadrant routine using
byte lookup at `0x7eacb0` and quantizing entries in steps of 32; it is called
from several physics paths, but the wrong-way path specifically calls
`0x43e6d0` and `0x43c490`. `0x43e6d0` applies quadrant transforms of the
computed first-quadrant value as `angle`, `0x10000-angle`, `0x8000-angle`,
or `0x8000+angle` (`0x43e7d0–0x43e812`). These observations do not supply
the entries or establish exact turn values near the threshold.

For those four additional tables, disassembling the table words and target
methods resolves the reset test: tables `0x784af8`, `0x784b58` and
`0x784ba8` all use `0x40ca10` at virtual `+0x1c` and `0x40ca50` at
virtual `+0xc`. The latter returns 3, so `0x40ca10` returns true for the
type-4, type-5 and type-6 objects. Table `0x784bf8` also uses `0x40ca10`
at `+0x1c`, but its `+0xc` is `0x40cbb0`, returning 4, so the type-9
object returns false. This establishes the virtual predicate for these
construction paths, not the surrounding reset eligibility or lifecycle.

In the same controller update, the type-dependent reset is also gated by
`0x428720`: a nonzero result branches past the reset test at `0x42af53`.
Otherwise the controller calls virtual `+0x1c` on a non-null `+0x6fc`
object, and for a true result outside mode 7 calls `0x5ebf60` followed by
`0x41bf80` before returning (`0x42af5b–0x42af9a`). Earlier in that update,
when `+0x710` is zero it can create the object through controller virtual
`+0x88` if the field is null and calls object virtual `+0x44` if non-null.
The inputs and side effects of `0x428720`, mode 7 and these lifecycle
operations remain to be traced before integrating this condition.

The turn-conversion data at `0x7ea628` is present in the executable's
initialized `.data` section, not an external route chunk. Entries have an
8-byte stride: a 16-bit turn value at `+0` and a binary32 slope at `+4`.
For finite nonnegative binary32 inputs below 1, the integer index produced
by `0x43c4d8–0x43c524` ranges from 0 through 207; the final bucket has 32
entries rather than 16 because the halving loop stops after 11 iterations.
The local executable has zero padding in the intervening 16-bit fields,
and those 208 turn values increase monotonically from 0 to 16326. A further
entry follows at `0x7eaca8`; the byte table used by the separate `0x43c570`
routine begins at `0x7eacb0`. `0x43c490` handles magnitudes at least 1
before indexing. Its interpolation also uses the conversion helper at
`0x75bed4`, so the data and index range alone do not verify a host
implementation at rounding boundaries.

The reset gate `0x428720` is stateful. It starts with a prospective true
return, but if the controller's `+0x320` count is zero after its updates,
it clears controller `+4`, sets byte `+0x308` to `0xff`, and returns false
(`0x428c57–0x428ccd`). If the argument's `+0xc` is null, it calls
`0x411be0` on controller `+0x31c` and clears the prospective result
(`0x428984–0x428c52`). With a nonzero count it also calls `0x6148e0` and
compares a selected controller float against the final list entry's `+0x54`
before returning either false or the prospective result. Earlier branches
can call the argument's virtual `+0x30`, update list entries, and assign
the argument's `+0x10`. These effects and the associated list selection
must be accounted for before treating the gate as a pure reset predicate.

Two more loose `+0x14` register-store candidates, `0x404126` and
`0x4041d6`, are in the same routine `0x4040a0`. Its first output writes
successive coordinate and matrix-like components, including 1.0 at `+0x38`,
and the second site advances through output records starting at `+0x68`.
The two direct callers `0x42795a/0x4279b0` pass local stack-array addresses
as the output pointer. These sites therefore do not establish writes to
heap-allocated score-row objects; other candidates and aliases still need
classification.
The candidate at `0x4301e8` is the initializer `0x4301d0`, which installs
vtable `0x785da0` and is called at `0x77ab85` with the fixed global object
`0x827e88`. The candidate at `0x43123e` is initializer `0x431220`, which
installs vtable `0x785fb4`; the branch at `0x433053–0x433065` allocates
`0x38` bytes and tail-calls it. These layouts and allocation paths differ
from the score-row objects. Other indirect callers are not excluded by the
direct-call search.
`0x43481d` belongs to initializer `0x434810`, which installs vtable
`0x7862f0`; its direct caller at `0x434954` obtains a `0x3c`-byte object
from the allocator configured at `0x434920–0x43492e`. `0x43c799` is the
`+0x14` diagonal of the four-by-four identity matrix initialized by
`0x43c780`. For example, caller `0x40f0e1` supplies a stack buffer and
scales its components. These observations classify those two candidates,
not every call or adjusted-base store in the executable.

The conversion helper at `0x75bed4` is not a plain x87 `fistp`: it saves
an initial binary32 copy for its sign, rounds the x87 operand to a 64-bit
integer, reloads that integer, and uses the signed fractional difference to
correct the result toward zero (`0x75bed4–0x75bf47`). Thus, for finite
in-range values with a representable nonzero correction, it implements
truncation toward zero rather than simply inheriting the x87 integer-rounding
mode. The subtraction and float stores, and the caller's extended-precision
intermediates, still need boundary verification before substituting a host
conversion. In particular, the first call in `0x43c490` determines the
lookup bucket, while the second determines the interpolated adjustment;
rounding errors in either can change a returned turn unit.

The other `0x42aa20` constructor branches also resolve the virtual test.
`0x40ca20`, `0x40ca70`, and `0x40cab0` install types 1, 2, and 3
with tables `0x784768`, `0x7847d0`, and `0x784830`, respectively.
Each table has `0x40ca50` at `+0xc` and `0x40ca10` at `+0x1c`, so
all three return true for the reset predicate. `0x40cb80` installs
type 11 with table `0x784968`; its `+0xc` is `0x40cbb0` (returns 4)
and its `+0x1c` is `0x40ca10`, yielding false. Finally `0x40daf0`
installs type 5 and the already classified table `0x784b58`, yielding
true. These results depend on successful allocation and do not resolve
which selector reaches each branch or whether the stateful gate allows a
reset.
The jump table at `0x42aba0` maps selectors 1, 2, 3, 5, 7, 8 and 11
respectively to types 1, 2, 3, 5, 7, 8 and 11. Selectors 4, 6, 9 and
10, as well as out-of-range selectors, go to the common fallback: after
the old object has been cleaned up, they attempt to install type 8. The
virtual predicate is therefore true for successful selections 1, 2, 3 and
5; false for successful selections 7, 8 and 11; and false for successful
fallback type 8. Allocation failure can instead leave the field null.

Two further loose register-store candidates have been traced. `0x43505a`
clears `+0x14` in initializer `0x435010`, which also initializes fields
through `+0x70` and writes 1.0 at `+0x40` and `+0x5c`. Its direct call at
`0x438984` initializes an allocation obtained through the allocator selected
by `0x827efc`; the caller stores that result at its own `+0x14` and then
writes the new object's `+0x1c`. This is a separate initialization path,
not evidence that the allocated object is a score row.

`0x43ca5e` is part of `0x43c9d0`, which reads a 4-by-4 block and writes
its transpose, including destination `+0x14`. Direct call `0x46e251`
uses a stack destination; calls `0x570197`, `0x5701a6`, and `0x5701b5`
operate on fixed global blocks. Other callers and use through pointers remain
possible, so the shared copy routine cannot be dismissed for every alias.

`0x447d2d` is in initializer `0x447c40`, whose direct call at `0x77bd85`
passes the fixed global `0x828770`; it also initializes fields through
`+0x1cd6`. `0x44aba9` is in `0x44ab90`, which installs vtable `0x787cf0`
and follows the `+0x1c` target's `+0x280/+0x284` fields. For example,
`0x44ba10` calls it and replaces the vtable with `0x787d98`. These two
candidates therefore describe distinct initialized layouts; they do not
identify the row-2 state writer.

The loose register-store sites `0x44b1d7`, `0x44c30b`, `0x44ef19`, and
`0x44f271` have the same `0x787cf0` table and `+0x1c` target layout.
Each conditionally clears receiver `+0x14`, copies the target's
`+0x280/+0x284` to receiver `+0x24/+0x28`, and calls `0x48f760` before
returning. They are additional instances of that previously classified
object family, rather than evidence of a score-row write.

`0x444f29` writes an output block in `0x444de0`; the same sequence fills
matrix-spaced fields through `+0x3c` and stores 1.0 at `+0x3c`. The sole
direct call in the saved disassembly, `0x44d105`, passes a local stack
address as that output. Indirect calls are not excluded by this observation.

The `0x464a08` candidate belongs to `0x4649e0`, an initializer installing
vtable `0x78a588`. At `0x476f67–0x476f75`, a successful 0x3c-byte
allocation is passed to it by a tail jump. The same table appears in the
teardown sequences at `0x47707d` and `0x479740`. This identifies a distinct
vtable-bearing object path; it does not resolve other adjusted-base stores.

Further `+0x14` candidates belong to independently allocated layouts.
`0x4609b5` initializes a 0x48-byte allocation in `0x4608d0`, which stores
it in an array beginning at owner `+0xb0`; `0x473ba0` calls that routine
and the owner constructor installs table `0x78ae90` (`0x473bf0–0x473c13`).
`0x46139a` clears a separately allocated 0x6c-byte object, stores it at its
owner's `+0xb0`, and initializes its key from owner `+0x9c`'s `+0x80`
target (`0x461340–0x461413`). Neither allocation path identifies a score
row; further aliases and candidates remain to be examined.

The stores at `0x477012`, `0x477052`, `0x4770d2`, and `0x479192`
initialize objects with tables `0x78b694`, `0x78b6c4`, `0x78b6ec`, and
`0x78ba48`. Their respective allocator wrappers `0x47f7b0`, `0x47f7f0`,
`0x47fc10`, and `0x47f600` allocate 0x48, 0x3c, 0x70, and 0x48 bytes
before tail-calling those initializers. Likewise, `0x4795f2` installs table
`0x78ba78` in a 0x48-byte allocation via `0x4816e0`, while `0x47967c`
installs `0x78baa8` in an object initialized through `0x481770` or extended
by `0x481720`. These are distinct constructor paths, not identified row-2
state writers. This does not exclude calls through unobserved aliases.

The next loose `+0x14` candidates include several distinct paths. At
`0x47da05`, `0x47d920` initializes a 0x6c-byte allocation, deriving its key
from owner `+0x9c` and registering it through `0x7358c0`; the same
allocation size and key source occur in the previously traced `0x46139a`
path. At `0x4851f5`, the surrounding allocation is 0x30 bytes, stores its
owner at `+8`, registers through `0x7358c0`, and is saved at owner `+0xb4`.
At `0x48549b`, a 0x60-byte allocation installs table `0x78a6c4` and is saved
at owner `+0xcc`. These are allocation-specific observations, not an
exhaustive alias analysis.

`0x47f5e2` is in the initializer `0x47f5c0`, which installs table
`0x78bcf4`; `0x483700` allocates 0x48 bytes before tail-calling it.
`0x483f3e` is in `0x483f20`, which installs table `0x78bfe0` and initializes
two self-linked list heads; `0x4869a0` allocates 0x4c bytes and saves the
result at owner `+0x3c` (`0x4869f5–0x486a21`). These allocation paths do
not identify the score row.

The candidate pair `0x487282/0x4872ce` belongs to `0x487270`, which clears
and then copies a 0x40-byte block. Its direct calls at `0x490b0e`,
`0x49118e`, and `0x6219ab` all pass stack destinations. In contrast,
`0x49cae7` is a member of the copy routine `0x49cad0`: its direct call at
`0x4b890f` copies between objects reached through `+0x2c`. The latter
observation does not rule out other aliases or indirect calls. The candidate
`0x477c64` writes the output of `0x468050` after `0x468160` to receiver
`+0x14`; it has no direct call in the saved linear disassembly, so its
indirect callers and receiver still need tracing.
A little-endian pointer search of the executable finds `0x477c30` at
`0x78a5f8`, slot `+8` of table `0x78a5f0`. The table is installed at
`0x47808c` on a pool allocation obtained from `0x82af38`; the object is
placed in an indexed array at owner `+0x2c`. Its virtual `+4` slot is
`0x4674e0`, which initializes `+4`, `+8`, `+0xc`, `+0x14`, and `+0x18`
from supplied records. This associates `0x477c64` with that table-bearing
array-entry family, although dynamic dispatch sites and pool aliases are
not exhaustively resolved.
The `0x82af38` pool is created by `0x4678c0` with a 0x1c-byte element
size (`0x4678e7–0x4678fe`), further distinguishing its allocated objects
from the larger score rows.

The `0x4a73c8`, `0x4a7438`, and `0x4a7719` stores set diagonal elements
to binary32 1.0, while `0x4a74da` and `0x4a7622` clear off-diagonal
matrix elements with an adjusted base. They occur in `0x4a7330`, whose two
direct calls are `0x4d8dfa` and `0x4d8e86`; its first matrix buffer is
obtained from `0x401e80`. Their matrix layouts do not establish a score
row write.

The continuation build (`source ../env.sh; make -j2`) and full `make tests`
completed successfully. Logs are in `build/scratch/drift-continuation-build.log`
and `build/scratch/drift-continuation-tests.log`.

Continuing the broader `+0x14` register-store scan, `0x4ae825` clears
part of the object initialized by `0x4ae7f0`, which also initializes two
six-element arrays and fields through `+0x140`. The call at `0x4d023b`
passes a stack address. `0x4aec6a` clears a block through `+0x58` in
`0x4aec40`; its only direct call in the saved disassembly is `0x4c6606`,
after a `0x5c`-byte allocation. That caller clears the same allocation
again, including the candidate at `0x4c6624`, and stores it at owner `+8`.
These observations classify those call paths, not indirect calls or aliases.

The pair `0x4b1273/0x4b12f7` writes the same sign-extended word from the
constructor argument's `+0x18` into a separate `0x30`-byte allocation,
stored at the receiving object's `+0x30`. Depending on a lookup, neighboring
fields are initialized from another record or defaults. Caller `0x4b1439`
constructs the receiver in a `0x38`-byte allocation, while `0x4e0b75`
calls the constructor with a null argument. This does not identify a score
row or exhaust indirect and adjusted-base stores.

`0x4cbfaa` and `0x4cc5ea` initialize separately allocated `0x34`-byte
objects with table `0x79b9d4` and a self-linked head at `+0xc`; the enclosing
routines are called directly at `0x4ee856` and `0x4e1b42`, respectively.
`0x4cde49` saves the result of `0x57cf70` in receiver `+0x14` in
`0x4cdd40`, which also passes the old value to `0x580e90` and clears it on
another branch. Its direct calls at `0x4d61aa`, `0x4e1344`, and `0x4efc8c`
use embedded receivers at owner `+0x118`, `+0x1f4`, and `+0x118`. These
paths do not establish a score-row state writer; indirect aliases remain.
The same `0x34`-byte allocation and table occur at `0x4d1d07`, `0x4d1dbc`,
`0x4d2c0e`, and `0x4d30ce`. At `0x4d1d81`, the first object's `+0x14` is
subsequently assigned a lookup result and the object is stored at owner
`+0x11a4`. The other candidate stores are initializations in this same
table-bearing family, rather than evidence of a score-row state assignment.
The same table and self-linked layout also occur at `0x4d3f8e`, `0x4d4d77`,
`0x4d59b4`, `0x4d5da4`, `0x4d64ee`, and `0x4d6e64`; the allocation is
`0x38` bytes at `0x4d4d77` and `0x34` at the other sites. `0x4e140f`
initializes a similarly linked `0x34`-byte object with table `0x795d30`.
`0x4e0bd4` instead initializes the `0x30`-byte allocation stored at receiver
`+0x30` by the `0x4e0b50` constructor, using a value from the indexed table
at `0x7f4388`. It follows a null-argument call to `0x4b1200`, connecting it
to the allocation family described above without identifying it as a row.
`0x4e1d7c` and `0x4e1e44` also initialize table `0x79b9d4` allocations;
the first is followed by a lookup assignment at `0x4e1e10` and insertion
through owner `+0x50`.
`0x4e3f04` and `0x4e7464` initialize further `0x34`-byte objects of that
family. The stores at `0x4e2ff3` and `0x4ee76a` initialize embedded objects
with table `0x78f8c8` at owner `+0x118` and `+0x1f4`, respectively, matching
the embedded receivers observed at the direct calls to `0x4cdd40` above.
`0x4f2f16` is another initialization of a `0x79b9d4` object. The candidates
`0x4f5136`, `0x4f6064`, and `0x4f6c37` are constructors for self-linked
objects allocated by a common caller: it allocates `0xc8`, `0x48`, and
`0xa0` bytes and saves them at owner `+0x18`, `+0x48`, and `+0x2c`,
respectively (`0x4f8d5b–0x4f8f7f`). Their initialized layouts do not
identify a score row.

Continuing the loose register-store scan, `0x4fe225` is in the 0x34-byte
copy routine `0x4fe200`. Its sole direct call in the saved disassembly,
`0x523390`, copies from argument `+0x1a0` into a local stack block; that
caller subsequently replaces several fields with vehicle-derived values.
The callers at `0x54a873` and `0x54a939` pass the same object as that
argument. This establishes those direct paths, not all possible aliases or
indirect calls.

`0x4ff447` clears `+0x14` in constructor `0x4ff430`, which installs table
`0x78f544` and initializes through `+0x40`. For example, `0x4f263d`,
`0x4f264d`, and `0x4f265d` construct three instances embedded at owner
offsets `+0x54`, `+0x98`, and `+0xdc`. The stores at `0x50c3de` and
`0x50c449` write the diagonal and then optionally copy an indexed 0x40-byte
matrix in `0x50c3d0`; the saved disassembly contains no direct call to that
routine, so its indirect callers and destination aliases remain to trace.
The executable contains a pointer to `0x50c3d0` at `0x79bd04`, slot
`+0x2c` of table `0x79bcd8`. Constructor `0x5372e0` installs that table,
allocates a separate `0x5254`-byte object, and creates a pool using the
string at `0x79bcc0` (`LevelSorterSlotPool`). This identifies a dispatch
family but does not establish every destination passed to the matrix slot.

`0x50fa55` is another block copy, in `0x50fa30`. Its two direct calls,
`0x52348e` and `0x52349c`, write fixed global destinations `0x83a6c8` or
`0x83a734`, and `0x83a65c`, respectively. The same caller constructs the
local source block described above. `0x510508` initializes an object with
table `0x79aa90` and a `0x78f544` subobject at `+8`; direct caller
`0x5315b0` initializes two such objects at offsets 0 and `+0xdc`.
`0x511d94` clears a field in the `0x79ad28` initializer `0x511d70`. Its
direct call at `0x551a90` receives an object from `0x54beb0` using global
`0x839c30`; after construction, `0x551ab5` copies an input record's `+0xc`
into that object's `+0x14`. These observations do not exclude indirect
calls or adjusted-base aliases.

`0x515770` clears a field among repeated small records in `0x515750`.
Its direct caller `0x525ca0` initializes eight records with a 0xc-byte
stride, and `0x52a26a` invokes that caller on owner `+0x100` after
initializing twelve 0x14-byte records. The candidate `0x51a870` is in
`0x51a7e0`, whose direct call at `0x53736d` receives the `0x5254`-byte
object held by the `0x79bcd8` table owner described above. These paths
identify distinct layouts but do not cover indirect calls.

`0x51b8f8` clears `+0x14` in constructor `0x51b8e0`, which installs
`0x79b15c` and inspects the argument's chunk identifiers `0x30203` and
`0x30210`. The direct caller `0x51bca0` allocates `0x54` bytes and links
the resulting object into a global list. Stores `0x51dfdd`, `0x51e0ad`,
and `0x51e1cd` copy the first word of an argument into `+0x14` in related
constructors that install `0x79b2f8`, `0x79b338`, and `0x79b378`. One
direct path at `0x4b65bf–0x4b65f5` allocates `0x38` bytes for the first
constructor and then replaces its table with `0x790bd8`; the numerous other
callers and potential indirect uses require their own analysis.

Further candidates initialize other table-bearing objects. `0x51f691` is in
constructor `0x51f670`, which installs `0x79b4d8`; for example,
`0x4aee48–0x4aee90` allocates 0x48 bytes, calls the constructor, replaces the
table with `0x790c50`, and passes the result to the owner's virtual `+0x18`
slot. That direct path does not identify a score row; the many other callers
and indirect uses remain to be examined.

`0x5202e6` copies a word from an argument in constructor `0x5202b0`, which
installs table `0x79b4f8`. Its direct call at `0x53d101–0x53d13b` constructs
a 0x38-byte allocation and saves it at global `0x838564`. The stores at
`0x520cbe` and `0x520d1e` clear fields in constructors installing tables
`0x79b568` and `0x79b570`; `0x520d60` calls them on 0x4c-byte and 0x48-byte
allocations respectively, then passes each result to an owner's virtual
`+0x18` slot. The same routine initializes further 0x4c-byte `0x79b568`
objects inline at `0x520dc6`, `0x520e24`, and `0x520ebd` and passes them to
that slot. These are observations about those paths, not an exhaustive
analysis of possible aliases.

`0x520fc1` and `0x5210ae` initialize similar layouts with tables `0x79b604`
and `0x79b578`. Their direct calls at `0x521017` and `0x53acc8` use 0x54-byte
and 0x50-byte allocations respectively and pass the results to an owner's
virtual `+0x18` slot. Another call at `0x5300f8` uses a 0x54-byte allocation.
The constructors' other possible uses have not been exhausted.

In `0x5227e0`, the inline stores `0x52281a`, `0x522874`, `0x5228ce`, and
`0x52299e` clear fields in separately allocated 0x48-byte objects. Those
objects install tables `0x79b748`, `0x79b750`, `0x79b730`, and `0x79b760`
and are passed to receiver virtual slot `+0x18`. The same caller allocates
0x48 bytes for each of constructors `0x522710` and `0x5226c0`, which clear
`+0x14` at `0x52274d` and `0x5226ce` and install `0x79b768` and `0x79b758`.
This establishes those specific allocation paths; it does not exclude other
uses of the constructors.

`0x521f71` is in the `0x521f40` constructor, which installs `0x79b604`
and initializes fields through `+0x58`. Direct caller `0x53bc90` supplies
a 0x5c-byte allocation, sets its `+0x54`, and passes it to receiver virtual
slot `+0x18`. `0x52208e` and `0x5220de` are in constructors `0x522080` and
`0x5220d0`; direct calls `0x5483af/0x5483cf` and `0x522217` supply 0x48-byte
and 0x4c-byte allocations, respectively, and pass their results to the same
slot offset. Those direct call paths are separate from the score-row layout;
indirect calls and other aliases have not been exhausted.

`0x52306e` clears a field in constructor `0x523050`, which installs
`0x79b7f4` and initializes fields through at least `+0x70`; direct caller
`0x557909` supplies a 0xa8-byte allocation. `0x52407d` clears a 0x4c-byte
allocation that installs `0x79b840` and is passed to virtual `+0x18` in
`0x5240c2`. `0x528a91` writes an output block supplied to `0x528a60`;
its sole direct call in the saved disassembly (`0x4e1ba3`) passes the fixed
address `0x835c00`. Other calls and output aliases remain possible.

`0x52af38` clears a field in constructor `0x52af20`, which installs
`0x79b8e0` and initializes through `+0x58`. One direct caller, `0x495630`,
replaces the table with `0x78f53c` and initializes further fields at `+0x64`
and beyond. `0x53049d` clears a 0x4c-byte allocation installing `0x79b5ac`
before passing it to receiver virtual `+0x18`.

The stores `0x52ecee` and `0x52edb2` instead copy owner `+0x38` into an
entry when owner byte `+0x30` is set. The former path allocates a 0x2c-byte
entry with table `0x79afdc` and links it at owner `+4`. The latter accepts
an entry argument: for example, `0x53a630–0x53a689` initializes an entry
with table `0x79be34` and passes it to `0x52ed80` on owner `+0x4c`. Other
callers and possible entry aliases still need inspection.

Two further direct `0x52ed80` calls, `0x4e0d99` and `0x53a52f`, pass
separate 0x30-byte allocations initialized with table `0x79afdc`. The first
uses the owner at `+0x138`; the second obtains the owner from a saved local.
Both initialize the supplied entry's `+0x14` before the call. These examples
do not establish the origins of the remaining entry arguments.

Further `0x52ed80` direct callers at `0x53bb4a`, `0x53c33a`, and
`0x55f967` each pass a newly allocated 0x30-byte entry initialized with
`0x79afdc`, including a cleared `+0x14` and a value copied from a list
record to both `+0xc` and `+0x2c`. The `0x55f967` path uses the owner
embedded at `+0x150`. The calls at `0x54580b` and `0x5458e9` instead pass
new 0x40-byte entries with table `0x79be34` and a self-linked list at
`+0x38`; the first is constructed at `0x545723–0x54576d`. The four calls
at `0x545e31`, `0x545e94`, `0x545f4c`, and `0x545faf` likewise pass
0x40-byte `0x79be34` entries, with different constants at `+0xc` and
`+0x2c`. The `0x545ae0` path passes the 0x40-byte `0x79be34` entry
allocated and initialized at `0x54593e–0x545988`; the constructor saves
that allocation into its argument's stack slot before the call. In
`0x52ed80`, owner byte `+0x30`
selects whether owner `+0x38` is copied into entry `+0x14` or `+0x18`;
the routine then adds a dimension and spacing to owner `+0x38` before
linking the entry. These observations describe these paths and do not rule
out other entry aliases.

The remaining direct calls at `0x5602be`, `0x5603af`, `0x5607bf`, and
`0x561317` also pass newly allocated 0x30-byte `0x79afdc` entries. The
first clears their `+0xc` and `+0x2c`, while the others copy a list
record's `+8` to both fields. The `0x5607bf` receiver is embedded at
owner `+0x50`, and the `0x561317` receiver at owner `+0x150`. Together
with the preceding observations, these account for the direct calls to
`0x52ed80` found in the saved linear disassembly, without excluding
indirect calls or adjusted aliases.

Continuing the `+0x14` candidate scan, `0x532f7e` copies a word from a
stack block into an entry selected with a `0xd24` stride at owner `+0x54`;
the same path copies the adjacent words and calls `0x525d10` on entry
`+0x30`. This identifies that indexed destination, not all possible aliases.
`0x53618c` clears a field in `0x536170`, which initializes through at least
`+0x4130`. Its direct call at `0x537330` constructs the `0x5254`-byte
allocation held by the `0x79bcd8` owner described above.

`0x53a6d2` clears a field in constructor `0x53a6c0`, which installs
`0x79be44` and initializes a self-linked head at `+0x4c`; direct caller
`0x5463ed` supplies a `0x54`-byte allocation. `0x53aa09` clears the same
field in the `0x53a9d0` constructor, which installs `0x79b604` and
initializes through at least `+0x54`; its callers include derived
constructors at `0x53aa9a` and `0x53aaef` that replace the table. The
inline `0x53ad3e` store initializes a `0x4c`-byte allocation with table
`0x79b578` before passing it to receiver virtual slot `+0x18`.

In `0x53c9e0`, stores `0x53ca04`, `0x53ca5e`, `0x53cab8`, `0x53cb12`,
`0x53cb6c`, and `0x53cbc6` initialize separate `0x48`-byte allocations
with tables `0x79b720`, `0x79b728`, `0x79b748`, `0x79b738`, `0x79b740`,
and `0x79b760`, respectively. Each allocation is passed to the receiver's
virtual `+0x18` slot. `0x53cfde` clears a field in the `0x53cfc0`
constructor, which installs `0x79beb8` and initializes a self-linked head
at `+0x20`; its direct caller at `0x557931` uses a `0x30`-byte allocation.
These allocation paths do not identify a score row; indirect calls and
adjusted-base aliases remain unaccounted for.

Continuing the loose `+0x14` register-store scan, `0x542aec` clears a
field in the `0x542ac0` initializer, which starts with four byte fields
and initializes through `+0x54`. For example, `0x4e2fb3` calls it on an
object embedded at owner `+0xc0`; `0x543ae9` calls it on an object embedded
at `+0x38`. The related `0x543615` store copies an argument into the
`0x5435d0` initializer, which installs table `0x79b948` and initializes a
self-linked head at `+4`. The same `0x4e2f50` path calls that initializer
on owner `+0x5c` (`0x4e2f89–0x4e2f97`). The `0x543893` store clears a
field in initializer `0x543840`, which installs table `0x795cbc` and also
initializes a self-linked head at `+4`; `0x543a90` calls it before replacing
the table with `0x79c0f4` and constructing the embedded `+0x38` object.
These specific paths have different layouts from the score row, but do not
exclude indirect calls or adjusted aliases.

The stores `0x548225`, `0x548289`, and `0x548347` initialize separate
`0x50`-byte allocations with table `0x79b6e4`; each is passed to the
receiver's virtual `+0x18` slot. `0x549e7f` initializes a `0x4c`-byte
allocation with 1.0 at both `+0x14` and `+0x1c` and table pointers at
`+8` and `+0x24`. `0x54b35f` initializes a `0x3c`-byte allocation with
self-linked head at `+0xc` and table `0x79b9d4`; it is linked into the
owner's list and passed to `0x51efd0`. These observations classify those
allocation paths, not all potential aliases.

The remaining `0x543ca5` candidate copies owner `+0xe0` to a supplied
entry's `+0x14` in `0x543c10`, then links the entry at owner `+4` and
advances owner `+0xe0` by values including its `+0x24` float. The saved
linear disassembly has no direct call to that routine, but the executable
contains its pointer at `0x79c0fc`, slot `+8` of the `0x79c0f4` table
installed by `0x543a90`. The direct construction call `0x552384` places
that object at owner `+0x4c`. This identifies a dispatch path for the
store; the entry arguments supplied to the virtual slot have not all been
traced, so it does not exclude score-row aliases.

At `0x551af3`, the receiver comes from the same `0x54beb0` allocator and
installs the same `0x79ad28` table as the neighboring `0x511d70` path
noted above. The store `0x55f48f` clears a `0x54`-byte allocation that
installs table `0x79be44` and initializes a self-linked head at `+0x4c`.
The five stores `0x557434`, `0x557492`, `0x5574f4`, `0x557556`, and
`0x5575b8` initialize separate `0x4c`-byte allocations with table
`0x79b784`, then pass them to receiver virtual `+0x18`. These specific
allocation paths do not identify a score row.

The vector-to-turn lookup used by `0x43c490` is present in the executable:
its first 208 entries at `0x7ea628` have stride
8, a 16-bit base turn at `+0`, two zero bytes at `+2`, and a binary32
slope at `+4`. The base values increase from 0 to 16326; the corresponding
slopes range from approximately 0.1592 to 57.6203. The next entry has base
16383 and slope approximately -0.0003. For finite normalized input in
`[0, 1)`, the integer selected at `0x43c4e4` is in `0..65535`, and the
branch and shift sequence at `0x43c4ee–0x43c522` indexes entries `0..207`;
input at least 1 takes the earlier `0x4000` return. The interpolation uses
the integer grid point scaled by `1/65536`, the table slope, and `-65536`
before the integer conversion and 16-bit subtraction. This narrows the
data needed for the wrong-way angle conversion, but does not yet verify a
host implementation's x87 intermediate precision and conversion behavior.

Further candidates in the saved `+0x14` register-store list have distinct
construction paths. `0x554338` clears a field in `0x554300`, which installs
`0x79b8e0` and initializes a separately allocated buffer at `+0x2c`; one
caller, `0x5545d0`, allocates `0x5c` bytes for the object. The three stores
`0x556e8b`, `0x556fa2`, and `0x55703f` initialize separate `0x4c`, `0x50`,
and `0x4c` allocations, installing tables `0x79b604`, `0x79b60c`, and
`0x79b614` before passing each to receiver virtual `+0x18`. The enclosing
routine `0x556e60` is called at `0x559eae`. At `0x57503d`, initializer
`0x575020` stores an argument in `+0x14` and clears a variable-sized block;
its call at `0x57aba5` uses a `0x40000` allocation. Finally, `0x57a8c7`
clears a field in `0x57a860`, whose call at `0x60a6c4` uses a `0x50f0`
allocation. These paths do not identify a score row and do not rule out
other aliases or indirect calls.

`0x57afc0` clears a field in initializer `0x57afa0`; its direct call at
`0x77d945` uses fixed global `0x865564`. `0x583233` is one of a sequence
of clearing stores in `0x583220`; for example, `0x58750d` and `0x58751a`
call it on subobjects at `+0x10` and `+0xa8` of the same owner. The
`0x5a2946` and `0x5a4860` stores clear `+0x14` in pointers loaded from
owner `+0x28` and `+0x50`, respectively, in branches that also set the
target's `+8`, `+0x30`, and `+0x34` to 1.0. Their target allocations and
other aliases need separate tracing.

For `0x5a2946`, the executable pointer at `0x7a2540` is slot `+0x38` of
table `0x7a2508`, installed by `0x5af9d0`. That constructor copies its
fourth argument's second pointer into owner `+0x28`. In the direct setup
path at `0x5b6069–0x5b607f`, the argument is owner `+0x38`; the pointer at
`+0x3c` is the second of four objects built by `0x5a8160` in the loop at
`0x5b5e25–0x5b5f62`. That initializer installs `0x7a20e8` and initializes
through `+0x198`, including the wheel field `+0x18c`. This identifies the
receiver on that setup path; it does not exclude other table installations
or argument aliases.

For `0x5a4860`, `0x5a47b0` is slot `+8` of table `0x7a25e0`, installed
by `0x5b5cc0`. The same constructor obtains owner `+0x50` from the
allocation at `0x5b6260–0x5b626c`, initializes the target's `+0`, `+4`,
`+8`, `+0xc`, `+0x10`, `+0x14`, and `+0x30`, and stores it at `+0x50`
at `0x5b62a8`. The allocation uses pool handle `0x86b2f4`; `0x598f93–0x598fb4`
creates that pool with a `0x40` size argument and the string
`AerodynamicsSlotPool`. This construction path identifies a separate target
from the wheel object above; aliases and replacement paths still need
examination.

Further tracing of the `0x543ca5` candidate shows that the successful
`0x543c10` path also writes the supplied entry's `+0x10`, `+0x1c` and
the two links at `+4/+8` (`0x543c84`, `0x543ca8`, `0x543ce5–0x543cf0`).
On lookup failure it instead calls the supplied entry's virtual slot zero
when the argument is non-null (`0x543c48–0x543c54`). The base initializer
`0x543840` installs `0x795cbc`; its adjacent insertion routine `0x5439b0`
also links the supplied entry through `+4/+8` (`0x543a33–0x543a44`).
These requirements would overwrite a score row's configuration pointer
at `+8`, so this is not evidence of an ordinary score-row state update;
they do not rule out a reused or adjusted alias. The containing constructor
`0x552330` has many direct callers, including derived construction at
`0x56aed4`, which replaces the enclosing object's table with `0x79d8ec`
and initializes separate list heads at `+0x158` and `+0x160`.

One concrete dispatch is `0x5464bc–0x5464c6`: `0x5463b0` allocates a
`0x54`-byte entry, constructs it with `0x53a6c0` (table `0x79be44`), and
passes that entry to the enclosing receiver's embedded `+0x4c` virtual
`+8` slot. `0x546520` calls `0x5463b0` repeatedly with different constants;
`0x553070` calls `0x552330` and then `0x546520` on the same receiver,
so this path reaches the `0x79c0f4` embedded table. This identifies the
entry on that path, not all callers of the slot or possible aliases.

The `AerodynamicsSlotPool` handle has two other allocation uses in the
saved disassembly, at `0x5b6eb3` and `0x5b71c6`. Both initialize `+0` from
owner `+0x2c` adjusted by `0x260`, `+4` from owner `+0x20`, `+8/+0xc/+0x30`
to 1.0, and `+0x10/+0x14` to zero, then store the result at owner `+0x28`.
The destructor at `0x5aff60` returns its owner `+0x28` to this pool at
`0x5affaa–0x5affba`. The `0x7a25e0` destructor at `0x5b0370` likewise
returns owner `+0x50` to the pool at `0x5b0457–0x5b0461`, tying the
`0x5a4860` receiver to the pool allocation over that object's lifetime.
These are the direct pool-handle allocation and release references found in
the saved linear disassembly; they do not prove the absence of aliases or
writes through other pointers.
The two other allocations occur in constructors `0x5b6d00` and `0x5b6fc0`.
Their respective direct calls at `0x5f4853` and `0x5f48da` are alternative
branches of the same setup routine; each saves the constructed object at
owner `+0x34` (`0x5f485b`, `0x5f48e6`). This ties those pool entries to
vehicle setup on these paths, without identifying every use of the entries.

Another loose register-store candidate, `0x5eae61`, is in `0x5eac90`.
That routine reserves a `0x40`-byte block from the global cursor at
`0x82da5c` with a limit at `0x82da60` (`0x5eac9c–0x5eaccd`), fills it
as a four-by-four block with zeroes at `+0xc/+0x1c/+0x2c` and 1.0 at
`+0x3c`, and passes it to `0x5c5930`. The direct callers at `0x5f3b84`,
`0x5f3d98`, and `0x5f3de9` supply position-like arguments from an object
or local storage. This identifies the destination on those paths as the
cursor-allocated block, not a row-state update; cursor initialization and
possible aliases remain separate questions.
The cursor's initialization at `0x48cd60–0x48cda6` obtains two separate
`0x64000`-byte buffers and sets the cursor and limit from the first;
`0x488852–0x488887` switches the buffers and resets the cursor and limit.
The shared cursor has many other allocation sites, so these observations do
not classify every object occupying the transient buffers.

The `0x5f73da` and `0x5f7409` candidates are duplicate clears in initializer
`0x5f73d0`, which also clears `+8`, the score row's configuration pointer.
The direct call at `0x4fe1e9` supplies an embedded object at owner `+0x10c`;
`0x511802` supplies one at `+0xfc` in entries advanced by `0x224` bytes.
The call at `0x522499` uses owner `+0xa1c`, while `0x52333a` uses a
stack block. These account for the direct calls in the saved disassembly;
indirect calls and adjusted aliases remain possible.

At `0x5ec82b`, `0x5ec7f0` writes the `+0x14` diagonal of a supplied
matrix-shaped output, setting its `+0/+0x14/+0x28/+0x3c` to 1.0 and
clearing the other components before further updates. Both direct callers
found in the saved disassembly (`0x631389` and `0x63181c`) pass stack
buffers. That classifies these calls, without excluding indirect output
aliases.

The related initializer `0x5ede10` clears `+0x14` at `0x5ede3b` and also
clears `+8`. Two direct callers, `0x5224af` and `0x523365`, use the same
embedded and stack blocks passed to `0x5f73d0` above. The score-adjacent
call at `0x56d361` instead passes `[[receiver]+0x1c]+0x1a0`, after calls
to `0x5eba30` and `0x5f46a0`; this identifies its adjusted receiver on
that path, not a row-state write. The call at `0x50fa08` loops over three embedded blocks beginning at owner
`+0xa1c` with stride `0x6c`. These account for the direct calls in the saved
disassembly; indirect uses remain possible.

Further `+0x14` candidates have distinct receivers. `0x5afa46` clears a
field in the `0x5af9d0` constructor, which installs table `0x7a2508`;
its direct caller at `0x5b607f` saves the result at owner `+0x4c`.
`0x5b7615` clears a field in initializer `0x5b7600`, which also clears
`+8` and initializes fields through `+0x74`. No direct call to that
initializer appears in the saved linear disassembly, so indirect uses remain
unresolved.

`0x5cead3` and `0x5cebdf` write entries allocated from pool handle
`0x87091c` in the sibling routines `0x5cea30` and `0x5ceb30`. The pool is
created with a `0x2c` size argument at `0x5bd033–0x5bd045`. The first
routine links its entry through `+0/+4` at `0x5ceafe–0x5ceb0b`; one direct
caller is `0x5cec6c`. These are particular pool and list paths, not proof
that every adjusted alias has been found.

The stores `0x60f5a7` and `0x60f5c7` occur in `0x60f550`, which selects
entries at `[[argument]+0x554]+0x1fbc` with stride `0x68`. Entry zero
receives the enclosing object's `+0x380` value or zero, while subsequent
entries receive words from table `0x80293c`. Direct calls at `0x6317df`
and `0x631979` pass the enclosing object. These paths do not identify a
score-row state update.

`0x522011` is in initializer `0x521ff0`, which installs table `0x79b604`
and sets four consecutive fields `+0x34..+0x40` to 1.0. One call at
`0x53bda5` constructs a newly allocated `0x4c`-byte object; further direct
calls occur in the same selection routine. `0x53ae29` clears a field in
initializer `0x53adf0`, whose direct call at `0x77d595` supplies fixed
global `0x838980`; the initializer also sets up embedded objects at `+0x50`
and `+0x940`. These direct construction paths do not identify score rows.

The stores `0x53a657` and `0x5458b7` initialize separate `0x40`-byte
allocations with table `0x79be34` and a self-linked head at `+0x38`, then
pass them to the owner's embedded `+0x4c` list insertion at `0x52ed80`.
Their enclosing routines are called at `0x545c46` and `0x545c57`,
respectively. This classifies those allocations without excluding aliases
or other callers of the insertion routine.

The candidate `0x5d4d05` belongs to the general copy routine `0x5d4ce0`,
which copies the supplied source into the receiver through `+0x38`, including
`+8` and `+0x14`. The four direct calls found in the saved disassembly are
`0x5e8dc2`, `0x5e8e22`, `0x5e8e43`, and `0x5e8e7e`. Their surrounding
code derives receivers and sources from indexed blocks with a `0xc0` stride
and adjusts the pointers before copying. The copy itself accepts pointers,
so these call sites do not exclude indirect calls or other aliases.

Following those four calls further, the indexed blocks originate in a
fresh allocation at `0x5e8a03–0x5e8a1e`, whose requested size is the
accumulated count multiplied by `0x190` (`0x5e894b–0x5e894f`). The
pointer is saved at `[esp+0x14]` and used to construct `0x190`-byte
entries via `0x5d4a20` at `0x5e8aa0–0x5e8abe`. The loop at
`0x5e8c61–0x5e8c9e` derives both bases used by the four copies from
that allocation and indexed `0x190`-byte entries. Subsequent loops at
`0x5e8f3b–0x5e8fae` walk the same allocation in `0x190`-byte strides.
Thus these direct copy calls operate within that constructed array on this
path; this does not classify indirect uses of the general copy routine.

The initializer `0x5b7600` also has two tail-jump entry paths: `0x77e550`
supplies fixed receiver `0x870cb0`, and `0x77e560` supplies fixed receiver
`0x8764c8`. The initializer sets receiver `+4` to `0x78` and clears
`+8` and `+0x14`. The first fixed receiver and its successive fields are
passed to indirect calls in `0x5bea54–0x5beab7` and
`0x5bef05–0x5bef59`; these paths identify global receivers but do not
account for other possible callers of the initializer.

The saved linear disassembly has one direct call to each pool-entry
routine: `0x5cec6c` calls `0x5cea30`, and `0x5c5ba7` calls `0x5ceb30`.
The latter inserts its `0x87091c` allocation into a list rooted at the
separately allocated object's `+0x18` (`0x5cec0b–0x5cec18`) and copies
arguments into the entry's `+0x10`, `+0x14`, and `+0x18..+0x28`
(`0x5cebd0–0x5cec04`). Its direct caller advances an input pointer by
`0x3c` per iteration (`0x5c5bbb–0x5c5bd0`). Indirect callers and aliases
remain outside this direct-call accounting.

Another register-store candidate, `0x5baa60`, writes the output supplied as
the first argument of `0x5ba9a0`. The same path writes a matrix-shaped block:
it clears `+0xc/+0x1c/+0x2c/+0x30/+0x34/+0x38`, sets `+0x3c` to 1.0,
and fills the remaining three-by-three entries (`0x5baa41–0x5baa96`).
At `0x4443cf` and `0x5c2e58` the output is a stack buffer; at `0x5f38ab`
it is the caller's embedded `+0x190` block, subsequently passed to
`0x444530`. These particular calls do not identify a score-row update;
the routine accepts an output pointer and other callers remain to be checked.

The candidate `0x5bacbc` likewise writes a supplied matrix-shaped output in
`0x5bac90`: it sets `+0x28/+0x3c` to 1.0, clears the other off-axis
fields, and computes the first two axes from `0x43c370` and `0x43c2b0`.
The direct calls at `0x48c71e`, `0x5bae72`, and `0x61ea23` pass stack
outputs. The store at `0x5baf5d` is part of `0x5baf30`, which initializes
the diagonal of another supplied matrix-shaped block to 1.0 and copies
three input words into `+0x30..+0x38`; its direct call at `0x431ab5`
passes `esi` as output. These routines accept pointers, so their layouts and
the cited calls do not exclude indirect uses or adjusted aliases.

The initializer `0x5bb1c0` clears `+0x14` at `0x5bb1f3` along with `+8`,
sets several fields through `+0x6c`, and clears byte `+0x70`. At `0x51a037`
it receives an object at `+0x10` of a newly allocated entry; its caller
then links that entry and accesses fields through `+0x90`
(`0x51a000–0x51a06c`). Other calls include stack and embedded receivers;
this individual construction path does not establish a score-row write.
Similarly, `0x5bb3b0` clears `+0x14` at `0x5bb3c3` while initializing
fields through `+0x48`; its one direct call in the saved disassembly,
`0x613c17`, supplies a stack block. Indirect calls remain unaccounted for.

The store `0x5ed61e` belongs to initializer `0x5ed5f0`, which first clears
`0x80` bytes and then sets `+8` to 3 among other defaults. All four direct
calls in the saved disassembly (`0x53fc28`, `0x53fd3a`, `0x5791de`, and
`0x57ff4b`) supply fixed receiver `0x89e7a0`. This accounts for those
direct calls, not possible indirect uses of the initializer.

The candidate `0x5f4fd2` writes a supplied output in `0x5f49f0` as part
of a block populated through `+0x2c`. Its only direct call in the saved
disassembly, `0x5f503b`, passes the enclosing receiver's `+0x90` as output
and its `+0x60` and `+0x5c4` as other arguments. This identifies that
direct path, without excluding indirect output aliases.

At `0x5f6874` and `0x5f688b`, `0x5f6820` writes the `+0x14` diagonals
of two supplied matrix-shaped outputs. On that branch both have diagonals
set to 1.0 and the other fields cleared before translation components are
filled. Both direct callers found (`0x631376` and `0x631803`) supply stack
buffers for both outputs. Indirect calls and output aliases remain possible.

The `0x5bb13d` store is in `0x5bb0d0`, which fills another supplied
matrix-shaped output, clearing `+0xc/+0x1c/+0x2c/+0x30/+0x34/+0x38`
and setting `+0x3c` to 1.0 at `0x5bb170–0x5bb184`. Calls at `0x5ab08e`,
`0x5ab51c`, and `0x5b744d` pass the same pointer, derived from owner
`+0x20` and adjusted by `+0x30`, as both arguments. This identifies those
dispatches without ruling out other output aliases.

The initializer `0x601070` clears `+0x14` at `0x6010a9`, initializes a
self-linked head at `+0xc`, and clears `+8`. Its only direct call in the
saved disassembly (`0x57f295`) constructs a freshly allocated `0x50`-byte
object and stores the result in global `0x8900d8` (`0x57f279–0x57f29e`).
Indirect calls or adjusted aliases are not accounted for by that path.

At `0x60f99f`, `0x60f880` writes the `+0x14` diagonal of a `0x40`-byte
block taken from the transient cursor at `0x82da5c`; the same path sets
the other diagonal entries and clears off-diagonal entries before further
updates (`0x60f958–0x60f9ec`). The saved disassembly has direct calls at
`0x5cad40` and `0x5cb227`. The cursor's buffer initialization and swap are
described above; its many other allocation sites remain separate questions.

A follow-up search for a `lea` of `+0x14` followed within eight decoded
instructions by a call to `0x571640`, `0x5716c0`, or `0x571770` found
additional pointer-based transfer candidates. At `0x56cedf`, `0x56ce50`
passes receiver `+0x14` to `0x5716c0`; the direct call at `0x5ee107`
supplies the race object's `+0x1dc` pointer, not its `+0x1d4` row manager.
At `0x5ee3fe`, `0x5ee3b0` passes receiver `+0x14` to `0x571770`;
its direct caller at `0x60a642` supplies the object in global `0x890118`.
At `0x432314`, `0x432280` passes `+0x14` of an object reached through
two linked-list levels and an additional `+0x14` pointer. Its direct caller
at `0x5ffa3e` obtains the outer receiver through `0x430670` from global
`0x827b88`; that getter returns global-object `+0xc`. These paths identify
particular transfer receivers, not every possible alias or indirect call.
The search is limited to those instruction forms, call targets and window.

Other transfer candidates in that search have identifiable direct callers.
`0x5ed716` transfers `+0x14` in `0x5ed6b0`; both direct calls in the saved
linear disassembly (`0x5791e9` and `0x57c025`) use fixed receiver
`0x89e7a0`. The first follows its initialization by `0x5ed5f0`.
`0x5edf10` transfers `+0x14` in `0x5edec0`; its direct caller at
`0x5ee0d3` supplies the enclosing race object's embedded `+0x1a0`.
`0x59424e` and `0x5944bc` transfer `+0x14` in `0x594220` and `0x5944a0`;
their direct calls at `0x5a483a` and `0x5a4843` use the enclosing object's
`+0x48` and `+0x4c` pointers, respectively. These caller observations
leave indirect calls and adjusted aliases unaccounted for.

The `0x4087dd` transfer is virtual slot `+8` of table `0x78456c`.
Constructor `0x408740` installs that table, initializes `+0x14` from its
argument's `+0x40c`, and initializes fields through `+0x20`. Its direct
caller at `0x5f4802` supplies a fresh `0x24`-byte allocation and saves
it at the owner's `+0x34`. This establishes that construction path's
receiver; other ways to obtain the table or an adjusted pointer are not
excluded.

`0x40486b` passes receiver `+0x14` to `0x571640` with a `0x40`-byte
size argument. Before that transfer, `0x404820` calls slot `+8` on the
pointer at receiver `+8`. The routine is itself slot `+8` in tables
`0x7843f0` and `0x7a5ca8`; constructor `0x5eb930` installs the latter
and constructs a separate `0x220`-byte object at receiver `+8`. The
three direct calls to `0x404820` found in the saved disassembly are
`0x40a169`, `0x4185c2`, and `0x428279`; they pass their own receiver
unchanged. This identifies the documented construction and dispatch path,
without proving all possible aliases of the transfer destination.

The enclosing `0x5a47b0` transfer routine is slot `+8` of table
`0x7a25e0`, the vehicle-object table whose `+0x50` pool entry is described
above. Thus its `+0x48` and `+0x4c` transfer receivers are selected from
that enclosing object on this dispatch, rather than directly from the
score-row manager. This identifies that table dispatch, not every possible
receiver supplied to the transfer routines.
For the `0x5b5cc0` constructor of that owner, `+0x48` receives the result
of `0x5aa5a0` at `0x5b5fc7`, and `+0x4c` receives the result of
`0x5af9d0` at `0x5b608f`. Both are obtained from separate pool allocations
and linked into the owner's embedded list. These construction paths connect
both transfer receivers to the vehicle object without proving that the
transfer functions cannot be called on other pointers.

The `0x5eb930` construction path also appears in owner initialization at
`0x604461`, which stores the resulting object at owner `+0x2c` and its
nested `+8` object at owner `+0x30`. In the stream restore path at
`0x5fb843–0x5fb8eb`, a new `0x5eb930` object initially replaces owner
`+0x2c`, and its nested object is copied to owner `+0x30` and to the
object at owner `+0x34`. The same restore branch then calls `0x5eba30`
with a transferred selector, which may replace owner `+0x2c` again. The
virtual `+8` dispatch at `0x5fb8f0–0x5fb8f6` therefore uses the final
object selected on that path; the initial construction alone does not prove
that this dispatch reaches `0x404820` for every restored selector.
The jump table at `0x5ebbc4` selects the `0x5eb930` construction for
selector 0; selectors 1–5 select constructors `0x4266d0`, `0x4299c0`,
`0x4260b0`, `0x426580`, and `0x426650` respectively. The selector is
stored at owner `+0x24` by `0x5eba30`. The stream restore first transfers
that selector through a local variable and then passes it to `0x5eba30`,
so the final dispatch is conditional on the restored value.
Selector 5's constructor `0x426650` installs table `0x784680`; its slot
`+8` points to `0x40a150`, which calls `0x404820` at `0x40a169` before
transferring fields at `+0x54`, `+0x58`, and `+0x5c`. Thus selectors 0
and 5 both reach that base transfer on their successful construction paths,
though the enclosing objects are distinct.
Selector 1 installs table `0x785230`, whose slot `+8` is `0x418580`;
that routine also calls the base transfer at `0x4185c2`. Selector 3
installs table `0x785370`, whose slot `+8` is `0x429a70`; it calls
`0x428260`, which calls the base transfer at `0x428279`. Selector 2 installs
table `0x785518`, whose slot `+8` is `0x42bfe0`; this calls `0x429a70`
and thus follows the same base-transfer chain. These observations identify
the dispatch for successful allocations, not the contents of the stream.
Selector 4 installs table `0x785428`; slot `+8` is `0x429cf0`, which
calls `0x428260` at `0x429d7f`. All six restored selectors therefore have
a construction path reaching `0x404820`, with different surrounding field
transfers. The transfer still accepts an object pointer and does not by itself
rule out adjusted aliases on other paths.
For selectors 0 and 5, the nested allocation installed at receiver `+8`
uses table `0x7855d8`, whose slot `+8` is `0x5eb860`. That method
transfers fields at nested offsets `+0x1e0`, `+0x1e4`, `+0x1e8`, and
`+0x20c..+0x214`, then passes nested `+0x10` to `0x4049f0` before the
outer method transfers its own `+0x14` block. The nested dispatch therefore
has a separate receiver from the outer transfer destination on these two
construction paths.

A separate scan of the saved code-section disassembly for indexed memory
destinations with literal `+0x14`, a non-stack base and another scaled
register found 35 sites for the selected move, floating-store and arithmetic
mnemonics. This does not cover adjusted bases, other instruction forms or
nonlinear decoding. Two sites, `0x5de216` and `0x5e4043`, respectively
insert and clear pointers indexed by a record's word `+0xa` in a receiver
whose counters extend to `+0x4684`. The insert is called at `0x5deb93`
with fixed receiver `0x88a320` when the supplied chunk ID is `0x34121`;
the clearing routine walks `0x5dc` entries. These identify that indexed
table path, not a row-state write. The remaining indexed candidates still
need classification.
The byte store `0x57b8c9` uses a counter at receiver `+0x34`, masked to
31, to index a byte array at `+0x14`, then increments the counter. Its
direct call at `0x55dc12` passes fixed receiver `0x865930` when global byte
`0x865934` is set. This identifies that caller's array receiver without
excluding indirect calls to the routine.
The stores `0x41d0d1` and `0x41e6f6` update packed words in a 16-entry
array beginning at receiver `+0x14`, selecting free entries by bit 0 and
combining a 13-bit identifier with status bits. The related `0x41d0e0`
walker is called with the controller receiver at `0x42af45`, alongside its
`+0x6fc` object, and at `0x42cb06` after a loop clears low bits in all 16
entries. Those paths identify a controller array rather than a scalar row
state, while other aliases of the routines remain possible.
The indexed float store at `0x5be102` uses global pointer `0x870958`
and a counter at `0x870968` to address entries at stride `0x18`.
`0x5bdfe0` obtains that pointer from the pool at `0x870954` and resets
the counters; `0x5cec40–0x5cec6c` subsequently passes the buffer to the
pool-entry routine described above. This identifies the global buffer used
by that store, without excluding unrelated aliases or other indexed forms.
At `0x518472`, the destination belongs to an allocation at `[owner]+0x68`
made at `0x518403–0x51840b` with size `count * 0x18`; the loop copies six
words per entry and advances both pointers by `0x18`. Its direct caller
`0x55579c` follows several data-load checks. At `0x5736b3`, the store
instead appends a pointer to a receiver array capped at 16 entries by
`0x5735f4–0x5735fa`. The direct call at `0x57e9b3` supplies a freshly
initialized receiver and walks the list rooted at `0x865220`. These are
specific allocation and caller paths, not a proof about indirect calls.

Further indexed-store checks: `0x443657` is in `0x4435c0`, which copies
words from receiver-relative records spaced `0x88` bytes into a destination
based on receiver `+0xbc`; its two direct calls (`0x456594` and `0x45662f`)
pass the same receiver later used at offsets `+0x1c30` and `+0x1c44`.
The literal `+0x14` is one position in this copy loop, not a proven row
field. `0x452b31` clears offset `+0x14` in a `0x18`-byte entry selected
from the array at receiver `+0`; its direct caller `0x4548cc` iterates
that array at stride `0x18` and compares its accumulated result with the
receiver's `+0x10`. These observations identify the direct paths, while
adjusted aliases and indirect calls are still open.

`0x459f6d` and `0x47b760` insert their receiver into an indexed pointer
array reached through receiver `+0x24` only when the indexed slot is null.
Both also write receiver `+0x28/+0x2c` around that operation. The latter
routine `0x47b710` has direct calls at `0x482a59` and `0x4842ea` in the
saved disassembly. At `0x459fba` the same indexed slot is cleared on a
failure branch, conditional on its already being null. These sites describe
pointer-array operations and do not establish the row-state producer.

The indexed candidates `0x75d280` and `0x7610a0` occur in two similar
backward copy sequences: each copies consecutive dwords from an indexed
source to an indexed destination and has a `rep movsd` path. These generic
copies can write an adjusted row address, so their presence does not exclude
an indirect row-state update. At `0x5353fd`, the destination and source use
separate offsets from two objects' `+0x8c` fields into a common base, and
neighboring words through `+0x1c` are copied as well. Its sole direct call
in the saved disassembly is `0x554807` in `0x554710`; that routine is
called at `0x55486e` with a fresh `0xc8`-byte receiver. Indirect calls
and adjusted aliases remain open.

At `0x66fa5b`, the store writes a loop index as a word into entries at
stride `0xb4` in the array at owner `+0xa4`; the loop passes each entry to
`0x66b60d`. Inside that call path, `0x66b7c6` writes the entry's word
`+0x14` into another array at entry `+0x38`, indexed at stride `0x38`.
This identifies those two connected indexed-store paths but does not rule
out aliases or indirect callers.

The float stores `0x6f2a8c`, `0x6f2bee`, `0x6f2d4e`, `0x6f2ead`,
and `0x6f3077` lie in `0x6f28c0`. On the first path, it writes four
adjacent float components at `+0x10..+0x1c` of an output indexed in
`0x30`-byte steps, interpolating between values decoded from words.
The saved disassembly has one direct call, `0x6f3eac`; the routine also
accepts an output pointer, leaving indirect dispatches and output aliases
to investigate.
The same routine's `0x6f313b/0x6f3158/0x6f3176` and
`0x6f3224/0x6f3245/0x6f3266` stores write decoded word components into
that supplied output on other branches; the apparent repeated `+0x14`
operands include increments of the index register between components.

`0x64beab` writes into freshly allocated `0x20`-byte array entries in
`0x64bdf5`; direct calls occur at `0x64bf48`, `0x64c68a`, and `0x64c761`.
The analogous `0x661cf3` writes into freshly allocated `0x28`-byte entries
in `0x661c3e`, called directly at `0x66a8a2`, `0x66bdf4`, and `0x66bf3a`.
At `0x64bf48` and `0x66bdf4` the respective allocations are conditional on
an existing array pointer being null. The allocation paths identify these
indexed destinations, while not excluding other calls or aliases.

`0x6e8b71` writes an indexed float in the buffer returned by the virtual
allocator at `0x6e8a20`. The allocation size is the count in input
`+0xe` times `0x30`, and the loop advances the destination index by `0x30`
per record. Its sole direct call in the saved disassembly is `0x6e978d`,
which initializes the receiver when its `+0x18` pointer is null. Other
entry paths and allocator behavior remain separate questions.

`0x6ff8a1` belongs to `0x6ff501`, which scans a supplied byte buffer for
newline and tab delimiters and allocates an array with `0x34`-byte entries
at `0x6ff66c–0x6ff6a2`. The store uses that array and an offset advanced
by `0x34` at each newline. The saved disassembly has no direct call to
`0x6ff501`; indirect callers and their input buffers remain unclassified.

Additional register-store paths: `0x50dddd` is in initializer `0x50ddd0`,
passed as the element initializer for a freshly allocated array of
`0x30`-byte entries at `0x520321–0x520363`. The `0x51a077` write is to
`+0x14` of the embedded block initialized at `0x51a037` in the linked entry
path described above. `0x545749` clears a field of a fresh `0x40`-byte
object and installs table `0x79be34`; calls from `0x545b50` create a series
of such objects using different supplied identifiers. These construction
paths do not establish a row-state producer; other uses remain open.
The stores `0x545960`, `0x545df7`, `0x545e5a`, `0x545f12`, and
`0x545f75` initialize the same `0x40`-byte table-`0x79be34` layout on
other allocation paths. `0x545960` is in `0x545920`, called repeatedly at
`0x546056–0x546257`; the other four are conditional allocations in
`0x545b50` and insert the result through `0x52ed80`. These are concrete
construction paths, not a census of all uses of the table.

`0x5dca62`, `0x5e0bd8`, and `0x5e0c1f` clear the same group of fields
`+0xc/+0x10/+0x14` and set `+0x18` to `0xc479c000`, around calls to
`0x43d220` and `0x5dc9c0`. The latter two occur in the linked-object
initializer `0x5e0b40` and cleanup `0x5e0bf0`; the initializer links the
receiver into the list rooted at `0x88f748`. One `0x5dca30` caller at
`0x593190` passes the pointer at owner `+0x60`. Separately, `0x5def60`
clears a field in a receiver initialized through `+0x298`; the tail entry
at `0x77e7c0` supplies global receiver `0x88eb00`. These observations do
not account for every direct or indirect call to these routines.

At `0x5e4c0e` the destination is one of the linked nodes constructed inside
`0x5e4b70`; its direct caller at `0x5e4ed7` stores the constructed object at
owner `+0x6a4`. `0x61b38b` initializes `+0x14` in an entry at receiver
`+0x1fbc`, stride `0x68`, selecting owner `+0x380` for the first entry and
table `0x80293c` thereafter. The enclosing initializer is directly called
at `0x63a5f8` on the object saved at owner `+0x554`. The score-adjacent
`0x5fc483` clears `+0x14` of the enclosing race object itself, alongside
`+0x18/+0x1c/+0x24`, after the score-manager pointer was stored at race
`+0x1d4`; it is not itself a write to a manager row.

`0x61ff8c` and `0x6200e0` are in `0x61ff40`, updating repeated records
at receiver `+0x91c` and `+0x13ec` respectively. The former copies from
`0x8a435c` and conditionally resets adjacent fields to `-1`; the latter
uses a stack-supplied eight-entry selection and the same conditional reset.
The saved disassembly's direct call at `0x638748` passes its own receiver.
At `0x636d2c`, the write stores a pointer derived from a loaded chunk while
handling chunk ID `0x80034602`; nearby writes publish pointers to globals
`0x8a1cb0..0x8a1cc8`. Those paths do not identify a row-state update.

`0x63797c` clears a field in initializer `0x637940`, which also builds
seven self-linked heads at `+0x28..+0x58`; its direct call at `0x77f665`
passes fixed receiver `0x8a3288`. `0x63d190` copies a diagonal word in a
supplied 4-by-4 matrix-shaped output, while `0x63d7fa` writes a supplied
diagonal value and clears the off-diagonal entries. Both accept output
pointers, so their instruction patterns alone cannot exclude adjusted row
aliases. Calls through the dispatch stub `0x63d12c` must also account for
its indirect target at `0x803f00`.
`0x63debe/0x63df2f` in `0x63dd0b` and `0x63e1fe/0x63e26a` in
`0x63e04a` similarly write the `+0x14` diagonal of supplied matrix-shaped
outputs on alternate branches. The saved disassembly has no direct calls
to either body; the adjacent wrappers dispatch through indirect
targets, so caller and output aliases require separate tracing.

`0x64770b` copies an argument into `+0x14` in `0x6476e0`; its direct call
at `0x64bdce` constructs a fresh `0x2c`-byte entry. The stores
`0x672851/0x672883` construct table-`0x7b77ec` objects, and `0x6733a5`
sets that field in a fresh `0x30`-byte object after a virtual clone of the
source's `+0x14`. The related `0x672adc/0x672bd4/0x672d56` clear fields
in constructors for other table-bearing layouts, with fields extending to
at least `+0x3c`. These specific construction paths leave arbitrary pointer
aliases and indirect callers open.

`0x698e97` clears a field in `0x698e7d`; one caller, `0x699caf`, supplies
a fresh `0x74`-byte allocation. `0x69971d` initializes a field to `-1`
alongside fields through `+0x74` in `0x6996f5`; caller `0x699c74` supplies
a fresh `0x80`-byte allocation. `0x699796` copies a supplied object's field
in `0x699765`, which accepts pointers and has many direct callers. These
examples identify particular construction paths, not all aliases of the
copy routine.

`0x6c16e1/0x6c171d` initialize fields of table-`0x7bd434` objects;
`0x6c183c` copies the field into a fresh `0x2c`-byte instance constructed
at `0x6c1824`. The argument-taking constructor is directly called at
`0x687500`, `0x6875ec`, and `0x6879ea`. These paths establish particular
layouts and allocation, while the routines' indirect uses remain open.

`0x6d532e` stores an allocator result into receiver `+0x14` alongside
separately allocated arrays at `+0x10/+0x18/+0x24`. `0x6d80d5` stores an
argument in a `0x30`-byte object; direct caller `0x434733` passes a fresh
allocation and retains the result at owner `+0x20`. `0x6dab98` stores an
argument in a global-linked registration record; its direct call at
`0x7813ed` supplies fixed receiver `0x8ab668`. The general initializer and
allocation paths do not exclude indirect calls or adjusted aliases.

`0x6db74c` initializes a supplied block through `+0x40` in `0x6db740`;
its direct calls include `0x6dbf0c` and `0x780335`. `0x6db7c6` sets the
`+0x14` diagonal in a matrix-shaped block, and caller `0x6dbad8` supplies
a fresh `0x58`-byte allocation from `0x6dba80`. That caller also clears
its own receiver's `+0x14` at `0x6dba9e` before retaining the matrix pointer
at `+4`. These observations identify the cited paths, not all possible
callers of the supplied-pointer initializers.

The stores `0x6e3ce3/0x6e3d68/0x6e3de3/0x6e3e4c` occur in alternate
branches of `0x6e3c70`, copying components to an output advanced by `0x30`
per record while the source advances by `0x70`. The output is supplied by
the caller, so its possible aliases remain to be checked.

`0x6e5c9b/0x6e5de3/0x6e5f90/0x6e6197/0x6e62e3` are alternate
component writes in `0x6e5ba0`. Each copies seven words from stack outputs
of `0x6db9c0` to a selected destination's `+0x10..+0x28`; nearby code
selects records at stride `0x30` from the supplied array. The saved
linear disassembly has no direct call to the entry, and the supplied array
and indirect dispatches still need tracing.

`0x6ea230`, `0x6eb9d0`, `0x6ecc30`, and `0x6eeb98` initialize
`+0x14` in different table-bearing objects. Their direct calls at
`0x6e2b37`, `0x6e2b25`, `0x6e2b13`, and `0x6e2a55` are alternate branches
of factory `0x6e2950`, which obtains a receiver through the virtual
allocator at `0x8ab294` and selects the constructor by its argument.
Those factory paths do not classify other possible calls or aliases.

`0x6f4a1e` is a clear in `0x6f4a00`, which clears fields through at
least `+0x94`; direct caller `0x6f4aa3` passes its receiver unchanged.
`0x6f8328/0x6f8435/0x6f8544` copy constructor arguments into `+0x14` of
three different table-bearing layouts. Their direct callers at `0x6f77e3`,
`0x6f781e`, and `0x6f7853` each start with a `0x40`-byte allocation.
Other callers and aliases are not ruled out by those paths.

`0x6f8d51/0x6f8dac/0x6f8e19` initialize `+0x14` in entries obtained
from the free list rooted at `0x8ad634` by `0x6f886b`. The related
`0x6f8ada` saves an indirect call result in that entry and passes it to
`0x6f77bc`. Separately, `0x700970` clears a field in `0x700940`, which
installs table `0x7c35b8` and initializes two self-linked heads. These
specific layouts do not establish a score-row write; their remaining callers
and pointer aliases are not exhausted.

`0x72c099/0x72c265` compute the same shifted difference of receiver
`+0x24/+0x28/+0x34` in `0x72bf23` and `0x72c0a4`; `0x72c270` calls one
or the other based on byte `+0x48`. `0x72d670` shifts words through a
supplied processing state while iterating input samples. `0x739186` clears
a field of a supplied output block; direct calls to `0x739130` appear at
`0x4826ef` and `0x73b5f0`. These observations do not exclude indirect
calls or adjusted aliases of those supplied pointers.

`0x73ab54` updates flags at `+0x14` in the buffer supplied to `0x73aa10`,
which first clears `0x110` bytes of that buffer. Its sole direct call in the
saved disassembly, `0x459f97`, passes the enclosing receiver's embedded
`+0x10c` block. This identifies that caller's destination without excluding
other ways to call the routine.

`0x696c22` and `0x6975c2` are in `0x696aed` and `0x6973bc` respectively;
both occur in `0x40`-byte record-copy loops, with source and destination
advanced together. Their direct callers are `0x698cf0/0x698d3c` and
`0x698dd3/0x698e1f` respectively. `0x6953e8` expands a word from receiver
`+0x18` into a supplied output at `+0x14` in `0x6953a0`; no direct call
to that entry appears in the saved disassembly. Output and indirect caller
aliases remain to be examined.

`0x6d4950` initializes `+0x14` in `0x6d491b`, while `0x6d4995` copies
it in `0x6d4963`. Their direct calls at `0x699c14` and `0x699d1b`
respectively use fresh `0x34`-byte allocations. `0x6ee5e7` updates the
cached pointer at receiver `+0x14` from its `+0x10`, then loads the latter
from an indexed pointer array. Its containing routine `0x6ee370` is called
at `0x6ee76e` with the same enclosing receiver. These paths do not rule
out indirect calls or other aliases.

`0x730192` copies one word in `0x730127`'s larger component rearrangement;
the saved disassembly calls it at `0x72c019` and `0x72c1d1`. The
`0x665cc7` store writes a zero-extended owner word into an output selected
by its surrounding routine; one allocation path at `0x665bd8–0x665beb`
constructs a fresh `0x50`-byte output before reaching it. Other branches,
indirect callers, and adjusted output aliases remain to be followed.

A further scan of saved linear instructions with literal `+0x14` in the
first memory operand checked the floating-integer store and MMX `movd`
forms omitted from the earlier move scan. Excluding `esp` and `ebp` bases, it found
no `fist/fistp` destination and two `movd` destinations: `0x6900a8` and
`0x691798`. Both write supplied matrix-shaped outputs alongside fields
through `+0x38`; neither entry has a direct call in the saved disassembly.
This mnemonic and literal-displacement scan does not cover adjusted bases,
other write instructions, or indirect calls and output aliases.
The `ebp+0x14` integer-store candidates in that scan are stack slots:
`0x695638/0x6959ba` use frames established by `0x6955fc/0x69597e`,
and `0x72fec3` uses the stack-relative base established at `0x72fd96`.
The latter subsequently copies the converted word to a separate output;
that output still requires the ordinary alias analysis.

A separate scan includes literal `[ebp+0x14]` stores, because `ebp` can
hold an object rather than a frame. A bounded 150-instruction backward
heuristic selected 38 sites whose last apparent `ebp` assignment was not
`mov ebp,esp`; the candidate list is in
`build/scratch/drift-ebp-14-rebased.txt`. This heuristic also selects false
positives across returns or long functions and misses other reassignments.
For example, `0x4847bc–0x484839` use a stack frame established at
`0x484511`; the intervening `pop ebp` belongs to another branch.

The `0x46bd27` destination is instead loaded from the global pointer array
`0x82b620` and also has fields at `+0x64..+0x6c`. `0x46cd05` initializes
a byte of an object with table `0x789ec8`; its constructor is called at
`0x48643a`. `0x4d6f69` and `0x4f3013` write fresh `0x34`-byte objects
with table `0x79b9d4`, created at `0x4d6e48` and `0x4f2ef8`.
`0x551c2b/0x551c5a` clear and copy fields in the table-`0x79ad28`
constructor `0x551be0`, directly called at `0x554503`. `0x551874` uses an
entry selected at stride `0x38` from an owner's `+0x20` array. The remaining
`ebp` candidates and indirect aliases still require examination.

Among the `ebp` candidates, `0x61c86b` clears a receiver field after
walking its list at `+0x58`, then tail-calls `0x63b160`. That routine
calls `0x63aa20`, whose `0x63ab41` updates the same receiver's field.
`0x63b1e9` instead updates a node taken from that list; its later accesses
reach node `+0x95c`. `0x63366c/0x6336ca` initialize a separate block
whose direct caller `0x637898` supplies owner `+0xc78`; the latter store
copies a pointer from its input object's `+0x604`. `0x6d7289/0x6d734d`
use an object obtained from the `0x430`-byte allocation at `0x6d71fe` on
the successful branch. These concrete receivers are distinct from an
identified score-row update; other callers and aliases remain open.
