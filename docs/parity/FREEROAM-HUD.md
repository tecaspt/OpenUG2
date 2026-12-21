# Free-roam style feedback

This note records observations from `cap-showroom-idle.trace` and the installed
PC data. Frame numbers are zero-based. The owner's capture rate is about 25.3
frames/s; frame counts should not be mistaken for engine time.

## Authored objects and style data

`GLOBAL/InGameFreeRoam.bun` contains `HUD_SingleRace.fng`. Its root text
objects `0x27754c7f` and `0x15d0e247` have the samples `HANGY TIMEY!` and
`+ 25`, respectively. The second object's name hashes to `SP_Trick_Point`.
The caption has authored position `(284,-9,100)`, scale `(0.9,0.9)` and
font `ConduitMdITC_TT14i`; the score has position `(284,-2,100)`, scale
`(0.9,0.9)`, right justification and font `Font_ConduitMdITCTT38bi`.
Both have authored colour `(202,244,138,255)`. Each has `animate` (600 ms)
and `fadeout` (900 ms) scripts. The score additionally has `fadeoutCrash`
(900 ms). At the end of `fadeout`, the score posts `0x033b7534` to GUIDs
`0x000e0f8a` and `0x000e0cd7`; `fadeoutCrash` posts `0xbfed9ea5` to the
latter. These are authored script durations and package coordinates, not
measured popup lifetime or screen pixels; dispatch and viewport transforms
still apply. Both objects use the same entrance track deltas: at 0, 400
and 600 ms, x is offset by +30, −10 and 0, scale by +0.1, +0.3 and 0,
and alpha by −255, 0 and 0. In `fadeout`, at 400, 600 and 900 ms the
position deltas are `(0,0)`, `(−10,0)` and `(0,80)`, the scale deltas
are 0, +0.2 and −0.6, and the alpha deltas are 0, 0 and −255. These are
script keys relative to each object's authored base.

The English language table includes `AVOIDED ACCIDENT` (`0xe3fa9491`),
`CLEARED ACCIDENT` (`0x0b4f08df`) and `POWER SLIDE` (`0xd33186ad`).
The corresponding 48-byte style rows in `GLOBAL/GLOBALB.BUN` begin at
`0x76e600`, `0x76e720` and `0x76e870`. Their floats at row `+0x28` are
100, 1000 and 120, respectively. The power-slide row also contains floats
approximately 0.1, 0.3 and 50 at `+0x08`, `+0x0c` and `+0x10`. Their
meaning and the detectors' thresholds are **UNVERIFIED**. The language and
row matches do not establish which events occurred in the capture.

The routine `0x56c600` indexes these 48-byte rows and reads `+0x14`,
`+0x18`, `+0x28` and byte `+0x06` when comparing an entry; this alone
does not by itself identify the driving conditions that create it. The
row array has one pointer per index (`0x56ecb4–0x56eccc`); the state machine
at `0x56f470–0x56f49c` uses row 21 (`+0x54`) or row 27 (`+0x6c`)
depending on its flag and submits the selected entry when its state is 2.
The preceding path examines a pair of objects and their state at
`0x56f217–0x56f457`; constants read there include 3.0, 1.0, 1.5,
and approximately 35.76218 (`0x79db4c–0x79db58`). Their units and complete
eligibility rules remain **UNVERIFIED**.
The retail style entry constructor at `0x4c7e20` reads row `+0x06` at
`0x4c7e38–0x4c7e47` and the row's first word at `0x4c7e67–0x4c7e79`.
The caption/score script dispatch and the nitrous fill and glow are described
in [HUD-GAUGES.md](HUD-GAUGES.md#nitrous-and-gamebreaker). In particular,
the normal bottle mask sweeps from −180° to −28°; the reserve is separate.

The power-slide pointer is row 34 (`+0x88`). The routine at `0x56f4c0`
tests the absolute result of `0x59fa10`, vehicle `+0x430`, vehicle
`+0x424 == 4`, and a byte at vehicle `+0x3c` / `+0x18`. It computes a
bounded factor from the first two values. At `0x56f5b5–0x56f5d7` it can
send row 34 to `0x56d5c0`; at `0x56f5e3–0x56f60a`, when its predicate
holds, it submits that row to `0x56eab0` with the factor and vehicle
`+0x410`. The first comparison uses 5.0 multiplied by 0.0174532924 (five degrees in radians); the second compares `+0x430` with 17.88109. The bounded factor divides the product by 20.0. The return value of `0x59fa10` and the vehicle field are not yet identified, so these constants cannot safely be assigned to host slip angle or speed. The exact meanings of the predicate, timing and arguments remain
**UNVERIFIED**; these reads alone do not establish host thresholds.

The `0x59fa10` input is not an arbitrary scalar: on its nonzero branch it
jumps to `0x591d90`, which subtracts the angle returned by `0x43c570` for
object fields `+0x30/+0x34` from the 16-bit field `+0x3cc`, wraps that
difference, and converts it to a floating-point angle. The caller passes
vehicle `+0x40` (`0x56f4cc`); its zero-return gate reads object `+0x3ec`
(`0x59fa10–0x59fa2a`). The semantic identities and coordinate conventions of
these fields still need tracing before the angle can be mapped to host velocity
and heading. Vehicle `+0x430`, `+0x424`, and the scoring/reset states likewise
need established host equivalents; the provisional popup remains unchanged.

Further writer trace: these vehicle offsets correspond to `+0x3f0` and
`+0x3e4` relative to the embedded object at vehicle `+0x40`.
`0x592160–0x59219e` stores a three-component vector at object `+0x30`
and its Euclidean magnitude at `+0x3f0`. Another update at
`0x5a2ca3–0x5a2cef` computes the same magnitude from source `+0xa0/+0xa4/+0xa8`;
`0x5a2d23–0x5a2d33` derives the angle field `+0x3cc` from source
`+0x30/+0x34`, and `0x5a2d3a–0x5a2d9b` computes the dot product of
the two three-component vectors into `+0x3ec`. The four indexed bytes at
object `+0x350` contribute to the count at `+0x3e4`: the update at
`0x5a2e4c–0x5a2e8c` adjusts it on each byte's zero/nonzero transition,
and `0x59f80d–0x59f84c` reconstructs it from four bytes. Identifying the
source vectors and byte producers is still necessary to establish the host
mapping and eligibility policy. In particular, `0x5920b0–0x59214d` sets
one of those bytes when a separate per-wheel state is cleared, so the count
must not be equated to contacting wheels from the count alone.

## Capture candidates

The index identifies draw state and texture handles but does not contain UP
vertex payloads. Stage-0 handle `63928192` matches the 14i font atlas in
extracted earlier glyph quads. During frames 1612–3173 it has eight UP draws
in most frames; frame 1650 decodes to `MPH` and `Bank:`. In frame 2082,
16 additional quads decode against the font metadata to `AVOIDED ACCIDENT`
(calls 33054968–33055298). The first glyph begins at raw vertex position
`(0.426,0.060)` and the last begins at `(0.859,0.060)`; the space is a
separate zero-height quad. The submitted colour is `0xff657a45`. These are
vertex positions before later render state, not measured screen pixels.
The atlas has 24 draws in each frame 2082–2097, approximately 0.63 seconds
at the supplied capture rate. The same full glyph sequence was decoded
in all 16 frames. At frame 2097 its first glyph starts at `(0.645,−0.218)`
and submitted colour is `0x34657a45`. Actual pixel visibility is
**UNVERIFIED**.

The 16 extra quads in frame 2986 have the same atlas coordinates as
`AVOIDED ACCIDENT`. Frame 3125 also contains that sequence, but frames
3126–3161 contain 11 extra quads spelling `POWER SLIDE` (including a
zero-height space): 36 frames, approximately 1.42 seconds at 25.3 fps.
At frame 3126 the first glyph begins at `(0.5891,0.0632)` with colour
`0xff657a45`; it reaches `(0.5613,0.0600)` in frames 3135–3153. At
frame 3161 it begins at `(0.7145,−0.2177)` with colour `0x34657a45`.
These are raw vertex coordinates and submitted colours, not screen pixels.
The caption matches the authored 14i text object and animation tracks; the
actual pixel visibility is **UNVERIFIED**. In frame 2135
the extra glyphs instead decode to `Unable to contact satellite`, `Searching`,
and `Connection`; unrelated text also shares the atlas.

## Port and remaining work

The port's signed style queue drives the authored nitrous-label glow; its
only live award source is the clean-lap latch in `src/main.c`. Free roam now displays the avoided-accident caption and +100 using the two
authored text objects and their animate/fadeout scripts. The host detector
requires an approaching traffic car, player speed at least 15 m/s, vertical
separation under 3 m, closest centre distance under 6 m, and departure beyond
8 m without player vehicle contact. It resets on slot respawn and suppresses
the encounter after contact. These host thresholds and the back-to-back script
timing are **UNVERIFIED**: the nearest retail evidence is the pair state path
at `0x56f217–0x56f49c` described above, and the 16 capture frames do not
establish engine timing. Power slide uses the same two authored objects and animation sequence, with
`POWER SLIDE` and a live score based on the captured increments below. Its host detector
runs on simulation ticks, requiring forward speed of 10 m/s, absolute slip
angle of 0.20 radians and a continuous 0.5 seconds, with a single popup until
slip ends. It is limited to free roam, grounded motion and no vehicle contact;
these thresholds, eligibility conditions, scoring formula, and dispatch timing are
**UNVERIFIED**. The observed 36-frame span does not establish exact engine timing or pixel visibility. Nitrous refill
from near misses remains unimplemented. The fitted nitrous gauge and drain already exist;
see [HUD-GAUGES.md](HUD-GAUGES.md#nitrous-and-gamebreaker).

**UNVERIFIED:** Locate nitrous activation
and effects, and trace the event detectors before implementing their host
inputs. The candidate draw counts and static row values are insufficient to
specify those behaviors.

## Score glyphs and executable path

The score uses the `font_conduitmditctt38bi` atlas at stage-0 handle
`109706336`. Matching the first vertex UV of each quad against the English
font metadata decodes every score quad beside the popup captions:

- Frames 2082–2097: `AVOIDED ACCIDENT`, `+100`.
- Frame 2986: `AVOIDED ACCIDENT`, `+100`; frames 2987–3001: `+100 x2`.
- Frame 3125: `AVOIDED ACCIDENT`, `+100 x2`.
- Frames 3126–3140: `POWER SLIDE`, scores `+55`, `+61`, `+67`, `+73`,
  `+79`, `+84`, `+90`, `+95`, `+100`, `+104`, `+108`, `+111`, `+113`,
  `+115`, `+116`, respectively; frames 3141–3161 stay at `+116`.

Thus the slide score changes while its caption remains displayed, and the
multiplier suffix appears one frame after the second avoided-accident
caption. These are submitted quads, not proof of final pixel visibility.

At `0x56f496` avoided accident submits factor 1 to `0x56eab0`; its row
has base 100, byte `+6` zero, multiplier limit 5 at `+0x18`, and
increment 1 at `+0x1c`. `0x56eab0` calls `0x56c740` for this row.
The score calculation multiplies row `+0x28` by the submitted factor,
the entry multiplier at `+0x1c`, and a time/scale argument. On transition
from state 3, `0x56d514–0x56d536` increments the multiplier while it is
below the row limit. The display constructor `0x4c7e20` copies the entry's
score at `+0x24` and multiplier at `+0x1c`. The precise reset conditions
for consecutive events need further tracing; the two `+100` captures do
not alone imply a monotonically increasing multiplier.

Power slide has row byte `+6` set, base 120, threshold 50 at `+0x10`,
and timing values 0.1 and 0.3 at `+0x08` and `+0x0c`. Its submission
passes the bounded factor from `0x56f51f–0x56f54c` into `0x56eab0`.
The timed update at `0x56e9be–0x56e9e7` calls `0x56c740` and stores its
result in entry `+0x24`; this accumulates the scaled base over the update
interval. `0x56ea2e–0x56ea68` checks accumulated `+0x3c` against the
row threshold. The meanings of the retail vehicle inputs and the full
display/reset lifecycle remain unresolved. The host uses a **UNVERIFIED** time-based approximation: it starts at 55 after
the provisional slide threshold, interpolates the captured scores at 25.3 fps,
and continues at the last observed increment while the slide remains active.
The observed plateau is retained when the slide ends; its cause is not traced.
The accident chain uses a **UNVERIFIED** window of 904 / 25.3 = approximately
35.73 seconds, the gap between frames 2082 and 2986. This is only an observed
lower bound, not a measured reset time. The chain increments up to the row limit
of five, and the suffix appears after one capture frame, as a provisional display
rule. Neither extrapolation establishes the retail input or reset behavior.
