# Race-start countdown: partial trace

Status: blocked before implementation. This records verified boundaries, not complete parity.
Addresses are PC 1.2 virtual addresses in the local `speed2.nocd12.exe`.
No executable instruction listing is reproduced here.

- The initial parity-note search found countdown listed as future sound work in
  `M8-SFX-GAME.md`. `CAREER-SPEECH.md` explicitly leaves ordinary countdown audio
  unresolved. `M7-RACE-RULES-INTEGRATION.md` already requires state 0 to hold AI.
- The race-manager constructor at `0x5fc730–0x5fc842` clears its start stamps
  and copies the float at `0x7a5688` into member `+0xc` (`0x5fc7ca`,
  `0x5fc804`). That float is approximately 0.9 seconds.
- This is a default, not a universal race timing: the NIS loader at
  `0x437983–0x4379a0` replaces race-manager `+0xc` from scene timing.
  The event name `StartCountdown` is registered at `0x435bab–0x435bb8`.
  Its complete dispatch and per-scene marker timing remain unresolved.
- `0x5fc900–0x5fc99e` records a requested race stage, notifies each car's
  controller and stamps simulation time on entry to countdown stage 3.
  `0x5eea40–0x5eeaf4` converts simulation stamp differences using
  `0x784268` (approximately 1/4000 second), returns 3, 2 and 1 over
  successive intervals, then 4 for GO. The post-start stamp path limits GO
  to one interval. `0x6076f4–0x607711` advances stage 3 to stage 4 when
  the countdown helper returns GO. The exact controller-side player/AI
  hold semantics have not been traced.
- The ordinary HUD constructor creates its countdown component at
  `0x4f8fcc–0x4f8fe6` via `0x4f7340`. That component binds text node
  `0x2da220aa` at `0x4f737d–0x4f73b6`; its update is dispatched at
  `0x4ec65e–0x4ec666`. The update at `0x4ab5b0–0x4ab6f9` hides the
  node when the countdown helper returns zero, prints the numbered value
  otherwise, and selects localized string index `0x535` for GO. It also
  changes alpha and scale with the interval phase. There is no direct
  sound call in that update.
- Asset check: `GLOBAL/InGameRace.bun` / `HUD_SingleRace.fng` contains
  node `0x2da220aa`, text at logical (0,-33,99), font
  `Font_ConduitMdITCTT38bi.ffn`. The authored sample is `+9999`.
  This is distinct from the port's current `HR_BANNER` field. Other
  race packages and their countdown nodes still require verification.
- `0x603c16–0x603c28` requests `GLOBAL\PRERACEANIM.LZC`. That filename
  is absent from both local data installations. IntroNis bundles exist,
  but the relevant selection and timing relationship remain unverified.
- Existing scene-audio evidence is separate: `CAREER-SPEECH.md` traces
  IntroNis selection at `0x484858–0x4848d5` to `NIS_Select_Start` at
  `0x484a60`. Its event is `0x4023`, in `speech/nisaudio`; it has not
  been established as the beep or start-light cue. The port's ordinary
  SFX and FE event interfaces expose no identified countdown cue.

The current port already has a nominal 180-tick countdown in `src/main.c`,
player throttle/motion gates, an AI update restricted to driving/finish,
and text-based 3-2-1/GO rendering. No immediate-start cause was established.
Circuit, sprint, drag, drift, street-x and URL applicability, exact scene
intervals, sounds and controller-side release behavior are still open.

## Scene interval follow-up

The loader at `0x43794c–0x4379a0` establishes more than a generic
scene override. For the selected scene record, let A, B and C be the
signed integer fields at `+0x28`, `+0x2c` and `+0x30`. It stores A/30
at scene-controller `+0x34`, stores C/30 at `+0x30`, registers the
`StartCountdown` event at C/30 (`0x437974–0x43797e`), and sets the
race-manager interval to `(B/30 - C/30) / 3`. The constants are 1 at
`0x784250`, 30 at `0x785bd8`, and approximately 1/3 at `0x786348`.
The event insertion helper is `0x435ea0–0x435ee9`. This identifies
the scheduled marker, but does not yet establish its complete dispatch.

The local `NIS/Scene_IntroNis*_BundleB.bun` scene leaves (`0x37030`)
have different B and C values. Examples, with offsets to scene payloads:

| Scene | File offset | B | C | Derived interval, seconds |
| --- | --- | --- | --- | --- |
| IntroNis01 | `0xca390` | 296 | 180 | 1.28888889 |
| IntroNis03 | `0x12e490` | 277 | 180 | 1.07777778 |
| IntroNis08 | `0xb8310` | 260 | 180 | 0.888888889 |
| IntroNis12 | `0xed210` | 322 | 200 | 1.35555556 |

All 28 local intro records produce positive intervals, approximately
0.889–1.356 seconds. These are candidate scene intervals, not a
verified mapping to circuit, sprint, drag, drift, Street X or URL.
Neither a universal 0.9-second interval nor the existing one-second
approximation follows from these records. Scene selection still needs
tracing before these values can drive races in the port.

The `IntroNis01` event text contains `CAR_AUDIO_PATTERN` cues; that
does not identify a countdown beep. The scene setup at
`0x435f57–0x435fa8` also visits scene cars and their controllers,
separately from the all-car race-stage callback at
`0x5fc952–0x5fc98a` (controller virtual slot `+0x14`). Neither path
alone proves the requested player/AI hold semantics. Rechecking both
local installations still found no `PRERACEANIM` file. Implementation
remains blocked on scene selection, audio binding and controller tracing.

## HUD package and GO boundary follow-up

The data-only `tools/fng_dump.py` reader confirms text node `0x2da220aa`
in all four race HUD layouts below. All use
`Font_ConduitMdITCTT38bi.ffn`. Coordinates are authored logical x/y/z;
these asset offsets are bundle offsets, not executable addresses.

| Bundle / package | Package chunk | Node index | x/y/z | Scale x/y | Sample |
| --- | --- | --- | --- | --- | --- |
| `GLOBAL/InGameRace.bun` / `HUD_SingleRace.fng` | `0x51a00` | 132 | 0/-33/99 | 1/1 | `+9999` |
| `GLOBAL/InGameRace.bun` / `HUD_Short_Track.fng` | `0x65200` | 64 | 0/-31/99 | 1/1 | `+9999` |
| `GLOBAL/InGameDrag.bun` / `HUD_Drag.fng` | `0x11ff80` | 46 | 0/-41/130 | .95/.95 | `+9999` |
| `GLOBAL/InGameDrift.bun` / `HUD_Drift.fng` | `0x41000` | 66 | 0/-40/99 | 1/1 | `321_Go` |

This closes the asset-presence question for those packages. It does not
prove which retail race families instantiate each component: the port's
package mapping at `src/hud_race.c:14` is not retail dispatch evidence.
Circuit/sprint/URL applicability therefore still needs the retail caller.

The comparison boundaries in `0x5eea99–0x5eeaf0` are precise: for interval
I and countdown elapsed t, the helper returns 3 for t<I, 2 for I<=t<2I,
1 for 2I<=t<3I, and GO for t>=3I. Once the race-start stamp is set,
`0x5eea52–0x5eea79` retains GO through elapsed I inclusive, then returns
zero. The update at `0x6076f4–0x607711` invokes `0x4a3d30` and requests
stage 4 on the first update that observes GO. `0x5fc94a–0x5fc98a`
broadcasts the new/old stages to all non-null car controllers through
virtual slot `+0x14`; `0x5fca26–0x5fca2e` stamps the race start and
clears the countdown stamp. This establishes the shared stage boundary,
but still does not establish how either controller implements the hold.
The call to `0x4a3d30` alone does not identify a beep: that wrapper at
`0x4a3d30–0x4a3d42` submits hash `0xd8692111` and pointer `0x78f170`
to `0x55dda0`; their audio significance has not been established.

The current port resets `racetimer` after successful grid preparation
(`src/main.c:12131`), so preparation time consuming the nominal countdown
is not an established explanation for the reported immediate start.
The existing state transition is at `src/main.c:13481`, the player motion
gate at `src/main.c:12519`, and the AI update gate at `src/main.c:13283`.
No runtime change, guessed sound identifier, or gate bypass was added.

## Scene completion and skip follow-up

The race-start handler at `0x603bc0` has a path at
`0x603bdf–0x603c08` that updates the scene request through `0x43b930`,
queries the scene manager through `0x432500`, and, when that query is
false, requests race stage 3 before advancing its own state to 4.
The query at `0x432500–0x432531` walks the manager's list and returns
true if any entry has its `+0x50` flag set. The scene initializer sets
that flag at `0x437933`. This establishes a countdown-entry path when
no such scene remains active; it does not identify a race-family mapping.

A second path at `0x603c39–0x603c4e` requires race stage 2, invokes
`0x438760`, and rejoins the same scene-active test. That helper at
`0x438760–0x4387d9` checks the selected scene's `StartCountdown` marker
through `0x437720` and calls `0x430310` when the marker has been reached.
`0x437720–0x437756` compares the marker time against the scene playhead
at `+0x2c`. Separately, the flag-guarded path at
`0x603c50–0x603c7d` explicitly requests stage 3, advances its own state
to 4, then calls `0x43b460`. The latter passes the selected scene's
`StartCountdown` marker time to `0x43af80` (`0x43b48a–0x43b4a5`).
These branches do not establish an immediate-driving bypass: the
explicit race-stage request remains countdown stage 3, not racing stage 4.

This closes another scene/start boundary, but does not resolve the
scene selection for each race type, sound bank/event IDs, or the concrete
player/AI controller handlers. Implementation remains blocked on those
items. No runtime changes or validation runs are claimed.

## GO callback package follow-up

The pointer passed by the GO callback at `0x4a3d30–0x4a3d42` is now
identified: the null-terminated string at `0x78f170` is
`PreRaceStats.fng`. The callback submits message `0xd8692111` to that
package. The callee at `0x55dda0–0x55ddd2` performs a package lookup
through `0x51bb70`, requires non-null lookup fields `+0x18` and `+0x14`,
and forwards the message through `0x55b5c0`. The lookup at
`0x51bb70–0x51bbeb` strips the path prefix, hashes the package basename,
and traverses FE package records. This agrees with the independently
documented message-delivery path in `CRIB-REWARDS.md`.

This establishes an FE package-message boundary, not a countdown sound
bank or event ID. The package receiver and any downstream sound effects
remain untraced; the message hash must not be used as an audio identifier.
Scene-to-race selection and concrete player/AI hold handlers also remain
unresolved. Stopped at the RE blocker without runtime changes, a new host
test, or build/gate validation.

## HUD animation and stage-request guard follow-up

Reinspection of `0x4ab628–0x4ab69a` confirms that the countdown text's
opacity is updated from the interval-phase helper `0x5eeb00`, through
`0x43c370`, with an alpha multiplier of 255 (`0x784544`). The RGB
channels are preserved. The scale update at `0x4ab69f–0x4ab6ec` uses
constants 2 (`0x78e070`) and 1 (`0x784250`) and restores the node's
position after changing its two scale axes. These are animation
parameters, not evidence for a one-second countdown interval. The
phase helper reads the same race-manager interval at `+0xc`
(`0x5eeb00`, `0x5eeb49`, `0x5eeb93`).

The stage-request entry also has an early guard before its previously
documented all-car notification. At `0x5fc905–0x5fc947`, a request for
stage 3 can be diverted through `0x5f94e0`, or return without reaching
the broadcast (`0x5fc935`, target `0x5fca86`), depending on globals
`0x89cf69`, `0x8669f4`, `0x866a14` and `0x89cf48`. Their session
meaning and applicability remain unverified. Consequently the broadcast
alone is insufficient evidence that every race entry takes the same
countdown path. No inference about particular race families or an
ordinary-race skip flag is made from this guard.

The implementation blocker remains scene selection and concrete
controller behavior; audio bank/sound IDs also remain unidentified.
No runtime changes, host test, build or race-gate runs were performed.

## Concrete controller callbacks and unplayed-scene timing follow-up

The vehicle controller selector `0x5eba30–0x5ebb66` supplies concrete
targets for the race-stage virtual slot `+0x14` used by `0x5fc979`:

| Selector | Constructor | Vtable | Stage callback |
| --- | --- | --- | --- |
| 0 | `0x5eb930` | `0x7a5ca8` | `0x402350` |
| 1 | `0x4266d0` | `0x785230` | `0x40a280` |
| 2 | `0x4299c0` | `0x785518` | `0x429b70` |
| 3 | `0x4260b0` | `0x785370` | `0x429b70` |
| 4 | `0x426580` | `0x785428` | `0x408ca0` |
| 5 | `0x426650` | `0x784680` | `0x402350` |

`0x40a280–0x40a296` passes a boolean equal to requested stage != 4
to vehicle `+0x30`'s virtual slot `+0x1c`. Selector 1 constructs that
input object at `0x4267ae–0x4267c0` through `0x425fc0`; its vtable is
`0x784fc8` (`0x425ff5`). Its slot `+0x1c` is `0x410430`, which stores
the boolean at input `+0x2b4` and calls virtual `+0x30` when clearing
it (`0x410430–0x410443`). This establishes the concrete lock-bit setter
and release notification, but its consumers and controller selection at
each race-family entry still need tracing before claiming a complete
player/AI physics hold.

Selectors 2 and 3 share `0x429b70–0x429ce8`. With global `0x89e7b8`
<= 0 (the comparison constant at `0x7d7d3c` is zero), this callback
also sends requested stage != 4 to the input's `+0x1c` slot. For
selector 3, input vtable `0x784eb0` (`0x425ae2`) supplies `0x410010`,
which stores a boolean at `+0x254` and calls virtual `+0x30` when
cleared. Selector 2 uses input vtable `0x785118` (`0x427f59`), whose
`0x416a30–0x416a3c` forwards this slot to an embedded `0x425fc0`
input at `+0x470` (`0x427f4a–0x427f5f`). With the global > 0,
the callback instead clears the boolean for both stages 3 and 4;
stage 3 sets input values 0, 0, .5 and initializes vehicle velocity
from the global (`0x429bb8–0x429c4a`). Thus an unconditional assertion
that every retail AI remains motionless during countdown is not yet
supported. The global's initialization and session meaning remain open.
Selectors 0 and 5 have a no-op stage callback (`0x402350`). Selector 4
invokes `0x5ed5c0(1)` and `0x5f46a0(2)` for stages 3 and 4
(`0x408ca0–0x408cc5`); it does not use either lock-bit setter here.

There is a second scene-based interval writer in addition to the loader
already documented above. After candidate selection at
`0x436e23–0x436e4c`, `0x436e4e–0x436e55` tests `0x5bf6d0`.
On its false branch, `0x436e5b–0x436f4d` uses the selected intro hash
to derive interval `(B-C)/90`, writes race-manager `+0xc`, and clears
the two scene-selection outputs at `0x436f54–0x436f60`. This branch
has explicit frame pairs, rather than reading the scene leaf:

| Selected name | C | B | Interval, seconds |
| --- | --- | --- | --- |
| IntroNis08 | 180 | 260 | 8/9 |
| IntroNis12 | 200 | 322 | 61/45 |
| IntroNis13 | 180 | 265 | 17/18 |
| IntroNis14 | 200 | 320 | 4/3 |
| IntroNis20 | 200 | 311 | 37/30 |
| IntroNis21 | 180 | 275 | 19/18 |
| Other selected intro | 180 | 260 | 8/9 |

Name comparisons are at `0x436e5e–0x436efc`; frame conversion and
the interval write are at `0x436f08–0x436f4d`. The true branch instead
returns the selected scene's fields (`0x436f6b–0x436f89`). This means
absence of a played intro does not by itself justify retaining the
constructor's 0.9-second default. The precise meaning of `0x5bf6d0`
and the selected record still require caller tracing.

The candidate context initializer `0x431f10–0x431f9f` records participant
count and masks, resolves the event through `0x5d3e40`, and puts the
signed byte at event record `+0xf6` in context `+0x14`
(`0x431f85–0x431f9a`). `0x42fcf0–0x42fd56` compares that field with
candidate byte `+8`, including special handling for value 3 and
`IntroNis13`, and for value 1 with two participants. The numeric field's
race-family mapping and full selection chain remain unresolved; the
table above is not a circuit/sprint/drag/drift/Street X/URL mapping.

Status remains blocked: race-family selection and its entry guards,
lock-bit consumers and rolling-start applicability, and countdown audio
bank/event IDs are not established. The existing sound interfaces only
identify collision/skid/road/shift banks (`src/sfx_game.c:10`) and menu
roles (`src/sfx_fe.c:14`); none binds a verified countdown cue. A TODO
with an invented bank/sound ID would not satisfy the requested evidence.
The existing 180-tick port countdown and its immediate-start report
remain unmodified and unverified at runtime. No host test, build or gate
run is claimed for this documentation-only follow-up.


## Participant-source and scene-switch cross-check

Rechecked the existing parity search before implementation, including the
participant-source evidence in `TUNING-PHYSICS.md`. Direct inspection confirms
that participant setup reads `0x864fe0` at `0x54006a` and writes it to
`0x89e7b8` at `0x540086`. Thus the alternate stage-3 controller behavior
above is driven by copied session state, not a local countdown constant.
This check does not establish that state's meaning or exclude its positive
value for any of the six requested race families.

The scene-selection switch at `0x436e4e–0x436e55` calls
`0x5bf6d0–0x5bf6da`, which returns whether global `0x870cd0` is nonzero.
The zero branch still takes the previously traced selected-intro interval
writer. The global's semantic role remains unresolved; its boolean test
does not identify a race type or justify a universal interval.

The candidate loop additionally filters entries through `0x430160` and
`0x430020` (`0x436d95–0x436db7`) before choosing among them through
`0x43be80`, `0x43c140` and `0x43be60` (`0x436e23–0x436e4c`).
The previously traced event byte `+0xf6` alone therefore does not close
scene-to-race selection. No circuit/sprint/drag/drift/Street X/URL mapping
is claimed from this inspection.

Blocked before implementation: retail race-family/scene selection, concrete
hold consumers and mode applicability, and countdown sound bank/ID remain
unresolved. Existing runtime timing and its reported immediate-start cause
remain unverified. No runtime edits, host test, build or gates were performed.

## Candidate eligibility follow-up

Direct inspection of `0x430160–0x4301c0` closes the first candidate
filter's immediate behavior. It selects one of two tables from the object
at `0x827ad4`, searches 12-byte entries by their leading 16-bit key,
and tests a bit in the matching entry's 16-bit field at `+2`. A missing
entry returns true. The caller at `0x436d95–0x436da8` supplies the
candidate index, a caller-provided key, and a boolean derived from whether
another caller argument equals 1 (`0x436d88–0x436d8c`). The meanings of
that key and boolean are still unverified; this is not a race-type map.

The second filter at `0x430020–0x43005e` requires candidate byte `+5`
to contain bit `0x40` and all context-mask bits from context `+8`.
It also requires the participant count at context `+0` to lie within
candidate bytes `+6` and `+7`, then delegates to `0x42ffd0`.
The candidate loop advances through 20-byte records
(`0x436daa–0x436db0`, `0x436df1–0x436e00`). When no candidate survives,
`0x436e0c–0x436e1e` clears both scene outputs and bypasses the selected
intro interval writer. Neither the eligibility checks nor that fallback
establishes a fixed interval for any requested race family.

Blocked before implementation: caller-key semantics, the remaining context
predicate and scene selection, controller hold consumers and rolling-start
applicability, and sound bank/ID remain unresolved. The port's existing
180-tick countdown is not evidence for retail timing. No runtime edits,
new host test, build or race gates were performed; those requirements remain
unvalidated under the instruction to stop on a blocker.

## Remaining context predicate

Direct inspection of `0x42ffd0–0x43000f` closes the predicate called by
`0x430020`: a candidate passes when its byte `+8` equals context `+0x14`.
Otherwise it passes only when context `+0x14` is 3, candidate byte `+8`
is 2, participant count is at most 2, and the candidate name hash is
`IntroNis13`. The name is confirmed by the string at `0x785d54`, used
at `0x42fffa–0x430007`. These numeric values are not yet a verified
race-family mapping. The caller still applies both eligibility filters
before adding a candidate (`0x436d95–0x436db7`); closing this predicate
does not identify the selected scene or interval for an ordinary race.

Implementation remains blocked on that mapping, the concrete hold
consumers and rolling-start applicability, and countdown audio bank/sound
IDs. Port inspection still finds a 180-tick transition (`src/main.c:8713`,
`src/main.c:13481`), preparation-time reset (`src/main.c:12131`), and player
and AI gates (`src/main.c:12519`, `src/main.c:13283`). The HUD supplies its
countdown through `HR_BANNER` (`src/hud_race.c:121`), rather than binding
the verified retail countdown node. This is source inspection only; it
does not reproduce or explain the reported immediate start. Per the stop
instruction, no runtime change, host test, build or gate run was made.

## Input-lock consumer follow-up

Direct inspection identifies a consumer of the selector-1 input lock.
The input vtable at `0x784fc8` dispatches update slot `+4` to
`0x41e2c0` and release slot `+0x30` to `0x407310`.
After updating input channels through `0x407a30`, the update reads the
lock byte at `+0x2b4` (`0x41e37e–0x41e386`). When set, it assigns
input state `+0x1e4` the value 1 and passes 1.0 to `0x5eb8f0`
(`0x41e388–0x41e399`). That setter writes input channel `+0x214`
(`0x5eb8f0–0x5eb8fa`). This closes the immediate lock consumer;
the channel's downstream dynamics meaning still needs verification before
claiming a complete motion hold. The update also requires a valid input
index at `+0x2ac` (`0x41e2c4–0x41e2cb`).

Clearing the lock invokes `0x407310` through the previously identified
setter at `0x410430`. The release callback selects state 2 for input
mode `+0x2c0` equal to 1 or 3, otherwise state -1
(`0x407313–0x40732f`); it is not itself a vehicle-velocity reset.
The constructor initializes the lock unless the manager at `0x890118`
exists and is already at stage 4 (`0x426029–0x426042`). Thus the
lock is initialized from race stage as well as changed by notifications.

Implementation remains blocked on race-family/scene timing selection,
downstream hold behavior and rolling-start applicability, and countdown
sound bank/ID. No universal interval or unconditional retail AI hold is
established by this consumer. Per the requested stop-on-blocker rule,
no runtime edits, host test, build, or race-gate runs were made.

## Brake-channel cross-check

The channel identification in `CAR-LIGHT-FLARES.md:54` also applies to the
countdown lock consumer above. Fresh inspection of `0x407ae6–0x407bde`
confirms the pedal-routing path to `0x5eb8f0`, including the signed-speed
branches and the 1.0 clamp. Together with `0x41e37e–0x41e399`, this
identifies the locked player's `+0x214` assignment as full brake after
the ordinary input update. It does not establish a velocity clamp or
suppression of every other player input. Stage 4 clears the lock via
`0x40a280–0x40a296` and `0x410430–0x410443`, as traced above.

This narrows the player-lock question without resolving scene selection
for the six race families, the alternate AI stage-3 path, or countdown
bank/sound IDs. Implementation remains blocked; stopped before runtime
changes, host tests, build or gates under the stop-on-blocker instruction.

## Scene-selector entry guards

Fresh inspection of `0x436d29–0x436d61` finds two guards before the
previously documented context initializer and candidate loop. A nonzero
`0x865014`, or `0x850088` equal to 8, branches to the common exit at
`0x43712a`. That exit clears the two output pointers and returns false
(`0x43712a–0x437147`). These paths bypass both candidate selection and
the selected-intro interval writer at `0x436f08–0x436f4d`. The globals'
meanings remain unverified; numeric value 8 is not established as one of
the requested race families, and skipping scene selection does not itself
prove that the race skips countdown.

The requested implementation remains blocked on race-family/scene timing
selection, alternate AI start applicability, and countdown sound bank/ID.
The existing port countdown and its reported immediate-start behavior have
not been reproduced. Stopped under the requested blocker rule without
runtime changes, a new host test, build, tests or race-gate execution.

## Eligible-scene choice and seed

Fresh inspection of `0x436e23–0x436e4c` and its helpers establishes how
the surviving intro candidates are selected. The caller copies global
`0x89d00c` to a local seed, counts the candidate list through
`0x43be80–0x43bea2`, passes that count and the local seed to
`0x43c140–0x43c16c`, and retrieves the resulting zero-based list entry
through `0x43be60–0x43be7c`. The seed helper returns the unsigned seed
modulo the count and updates the pointed-to seed. Here that pointer is
local; this call does not itself write the updated seed back to the global.
The empty-candidate branch at `0x436e02–0x436e1e` bypasses this choice.

The chosen entry supplies the intro hash used by the interval writer
(`0x436e5b–0x436f4d`). Thus selection depends on the eligible list and
seed, rather than solely on the event byte at `+0xf6`. This does not
establish that any particular race family has multiple eligible timings;
the actual candidate tables, eligibility-key semantics and race-family
mapping still require verification. A fixed per-family interval cannot
be inferred from the existing scene examples alone.

Implementation remains blocked on that selection/applicability evidence,
the alternate moving AI start's applicability, and countdown sound bank/ID.
Source reinspection confirms the existing 180-tick countdown and grid-time
reset, without establishing the reported immediate-start cause. Stopped
under the requested blocker rule before runtime changes, a host test,
build, tests or gates. No executable instruction listing is reproduced.

## Installed intro-candidate table

The chunk loader at `0x431870–0x4318c3` accepts parent chunk
`0x80037050` and binds child `0x37070`'s payload to `0x827ad4`
(`0x43189a–0x4318a8`). Its unload counterpart clears that pointer at
`0x4318fa–0x431905`. This identifies the source of the candidate data,
rather than treating the pointer's executable-file contents as a table.
The installed `GLOBAL/InGameCommon.bun` contains that payload at file
offset `0x178ea0`, consistent with the shop-scene evidence in `M9-NIS.md`.

The intro loop reads count `+0xc`, starts at payload `+0x2bc`, and
advances by 20 bytes (`0x436d72–0x436d90`, `0x436df1–0x436e00`).
The installed count is six. Name hashes match the corresponding local
IntroNis scene names; offsets below are asset file offsets, not VAs.

| Row offset | Scene | Flags +5 | Participants +6/+7 | Type byte +8 | Interval from unplayed-scene writer |
| --- | --- | --- | --- | --- | --- |
| `0x17915c` | IntroNis08 | `0x4f` | 1–4 | 1 | 8/9 s |
| `0x179170` | IntroNis12 | `0x4f` | 1–4 | 2 | 61/45 s |
| `0x179184` | IntroNis13 | `0x4f` | 1–4 | 2 | 17/18 s |
| `0x179198` | IntroNis20 | `0x7f` | 3–6 | 3 | 37/30 s |
| `0x1791ac` | IntroNis14 | `0x43` | 2–2 | 5 | 4/3 s |
| `0x1791c0` | IntroNis21 | `0x43` | 2–2 | 4 | 19/18 s |

The eligibility tables used by `0x430160–0x4301c0` have counts at
payload `+0x14`/`+0x18` (54/28 installed) and start at `+0x37c`/`+0x91c`.
These are separate from the six intro records. The numeric type bytes
above still require a retail event-type mapping, and the keyed eligibility
filter still precedes the context predicate. Consequently these records
do not establish timing for circuit, sprint, drag, drift, Street X or URL.

Blocked before implementation: that applicability mapping, the alternate
moving AI start's applicability, and countdown sound bank/ID remain open.
Stopped under the requested blocker rule. No runtime edits, host test,
build, tests or gates were performed; the immediate-start cause remains
unverified. No executable instruction listing is reproduced.

## Countdown scale cross-check

Fresh inspection of `0x4ab628–0x4ab6ec` establishes the scale expression,
beyond the constants identified earlier. The update saves the phase returned
by `0x5eeb00` at `0x4ab633`; `0x4ab6b2–0x4ab6c5` computes `1 + 2 * phase`.
It submits the same value to both scale setters at `0x4ab6cf` and
`0x4ab6d9`, then restores the saved position at `0x4ab6ec`. The constants
are read from `0x78e070` and `0x784250`. This is a shared phase-driven
animation, not a separate authored node for each numeral or GO. Text
selection still uses the single bound node and the GO localization index
documented above (`0x4ab5fe–0x4ab625`). The update itself contains no direct
audio dispatch; that does not exclude audio elsewhere in race startup.

This cross-check does not resolve the race-family/scene timing mapping,
the alternate moving AI start's applicability, or countdown bank/sound IDs.
Stopped under the task's blocker rule before implementation, a host test,
build, tests or gates. The port's reported immediate start remains
unreproduced; its existing nominal countdown is not verified retail timing.

## RESOLVED: scene selection, intervals and what retail shows (2026-12-21)

This section supersedes the "blocked" statements above.

**Event key.** The caller argument at `[ebp+0xc]` (`0x436d42`, `0x436d98`) is the event id: the same
value is searched by `0x5d3e40` (chunk `0x34201`, stride `0x128`, signed id at `+0x8a`) and used as
the key of the eligibility table in `0x430160`. The race-type byte is the record's `+0xf6`.
`0x89d00c` modulo the candidate count picks one of the survivors.

**Computed from the installed files** (131 event records; same result with either eligibility table):

| Type `+0xf6` | Events | Example ids | Candidates (seconds per count) |
| --- | --- | --- | --- |
| 1 | 77 | 4001 family, 4011, 4081 | IntroNis08 (0.8889) |
| 2 | 16 | 4013, 4101, 4311-4315, 4600-4608 | IntroNis12 (1.3556) or IntroNis13 (0.9444) |
| 2 | 6 | 4301-4306 | IntroNis12 (1.3556) only |
| 3 | 11 | 4701-4705, 4711-4716 | 3-6 cars: IntroNis20 (1.2333); 1-2 cars: IntroNis13 (0.9444) |
| 6 | 11 | 4174-4179, 4402, 4706-4709 | none: constructor default, about 0.9 |
| 7 | 10 | 4090-4099 | none: constructor default, about 0.9 |

IntroNis14 (type 5) and IntroNis21 (type 4) match no installed event.

**Observed in retail** (1.2 under Wine, Quick Race circuit, 4 cars; about 8-14x slower than real time,
so only order is measured, not duration):
- First start: loading, then the IntroNis scene (flag girl, camera past the grid), then the race camera.
- Restart from the pause menu: loading, then directly the race camera with the flag girl.
- Before GO only the tachometer is drawn (gear N), player brake lights on. Minimap, position, laps and
  timer appear at GO, when the gear becomes 1.
- No 3/2/1/GO text was visible in any of the frames between the race camera and GO (per-pixel maximum
  over the whole interval). The flag girl's arm gestures carry the count. Whether the text node is shown
  for event types without an intro scene (6, 7) is not observed.
- After GO the flag girl walks off to the player's right while the opponents leave.

Still open: the count sound, the GO text for types 6 and 7, and the rolling AI start (`0x864fe0` > 0).

## RESOLVED: the player's controls before GO (2026-12-23)

This supersedes the open "hold semantics" notes above.

- **From StartCountdown to GO** the car is held by its controller, not by blocked input. The update
  (`0x41e2c0`) routes the pedals as usual, throttle included (`0x407aed` to `+0x210`); then, while the lock
  byte `+0x2b4` is set, it writes gear command 1, neutral (`0x41e38f`), and full service brake
  (`0x41e399`). So the engine revs freely in neutral and the car stays put. A capture of retail agrees:
  gear N and brake lights before GO.
- **GO** (stage 4) clears the lock. `0x407310` then hands the gearbox back: automatic, or first gear for a
  manual box. The engine keeps the revs it had. No launch bonus was found on this path.
- **During the scripted camera** (before StartCountdown) the controls are off; `0x43ac3c-0x43ac8e` calls the
  release `0x409a30` at frame C.
- **Pedal exclusivity** applies with the full brake: a throttle below one half counts as none.
- **Sound.** In races with an intro scene the engine *sound* does not follow the pedal before GO:
  `0x47c542-0x47c57c` keeps the scene's scripted patterns (`CAR_AUDIO_PATTERN`) until stage 4. Drift and drag have
  no scene, so there the pedal is heard.

Port: `Stage1Drive.start_hold`, set by the host each tick, applies the same three inputs; the step also puts the
car back on its mark, because locked wheels crept about a centimetre. It also drops a gear
still pending from the scripted camera, which otherwise went in on the first throttle and left the engine at idle. [deviation] The scripted patterns stop at
the player's first throttle after StartCountdown, so the revs are heard in every race; nobody touching the
throttle hears the retail patterns. Drag and drift drive on their own adapters; there the full drivetrain only turns
the engine before GO, for the sound and the tachometer, and their staging, launch and gear state are untouched. So
at GO their revs start from the adapter's idle rather than carrying over. Test: `make drive-stage5-test` (ten seconds on the limiter, movement under 1 mm).
