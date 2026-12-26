# Nitrous exhaust flame resource trace

For the traced type-10 effect, the selected emitter is `XES_NOS_FlameA`
and its texture is `SFX_FIREB`. Attachment list 10 includes the two exhaust
tip markers when present; its other markers and availability vary. The
emitter samples a local box around (0, 0, 0.02392578), with widths
(0.05, 0.05, approximately 0), before applying attachment transforms.
Particle lifetime is sampled from 0.04 seconds up to, but excluding, 0.20
seconds before quantization. The call's second
argument controls the emission time window and hence particle count, not a
direct size multiplier. Size and RGBA are cubic functions of remaining
lifetime; at the curve origin the size is 0.35 and colour is (0, 40, 80, 60),
with colour channels in 0..255 units. A particle with a shorter sampled
lifetime starts partway along those curves. The following sections give addresses,
coefficients, selection conditions and limitations.

The data root's `GLOBAL/GLOBALB.BUN` contains an effect record at file offset
`0x747e40` named `XES_NOS_FlameA`, followed at `0x747e80` by `SFX_FIREB`
and at `0x747eb0` by `CARFX_NITRO`. A second `XES_NOS_FlameA` occurs at
`0x74f0e0`. `GLOBAL/InGameCommon.bun` contains the texture name `SFX_FIREB`
at `0xa1c8`; the texture is 128 × 128 DXT3. These offsets are file offsets,
not executable addresses. The record fields and their consumers are traced below.

With the port's uppercase name hash (seed `0xffffffff`, multiply by 33, add
uppercase byte), `CARFX_NITRO` = `0x0027391e`, `XES_NOS_FLAMEA` =
`0x7c597a83`, and `SFX_FIREB` = `0xb3095eb7`. The case-sensitive hash of the
resource spelling `XES_NOS_FlameA` is `0x7eaea303`. None of these four values
occurs as a little-endian immediate in the unpacked executable used by
`re-tools/dis.py`; this does not exclude computed hashes or other identifiers.

In that executable, `0x430c95` passes the string at `0x785f48`
(`CARFX_NITRO`) to the comparison at `0x43dc30`; equality returns type 10 at
`0x430ca7`. The caller at `0x432d52` stores that type at `0x432d5c` while
parsing a record. This establishes a name-to-type mapping, not a nitrous-active
check or a runtime emission call. The installed `speed2.exe` is packed; the
addresses above refer to the unpacked executable used by `dis.py`.

The trigger, resource selection and particle fields are traced below. List 10
includes the port’s exhaust socket hashes when the corresponding markers are present.

## Resource table framing

The first record is in `GLOBALB.BUN` chunk `0x35021` at `0x73fb00`,
payload size `0xc398`. The loader at `0x491c70` aligns the chunk payload to
16 bytes, checks the word at aligned header `+8` for version 4, reads the
record count at `+0xc`, and walks records of `0x220` bytes. Here the aligned
header is at `0x73fb10`, count is 92, and records start at `0x73fb20`.
The flame record is index 61 at `0x747cc0`.

Its little-endian words at record offsets `+8`, `+0xc` and `+0x10` are
respectively `0x7eaea303`, `0xb3095eb7` and `0x0027391e`. The corresponding
fixed-width strings begin at `+0x180`, `+0x1c0` and `+0x1f0` (64, 48 and
48 bytes). At `0x491cc2` the loader passes the word at `+0xc` to `0x4901d0`
and stores the resulting pointer at `+0x14`; the word matches the named
texture hash. The loader overwrites the first two words as list links. Its
neighbor `0x35020` is separately versioned (6) and uses `0xd0`-byte records.

The particle fields, their executable consumers and conditional selection into
the per-car effect list are documented below.

## Runtime trigger (traced 2026-12-19)

`CARFX_*` names map to effect types at `0x430c90`: `CARFX_NITRO` 10,
`CARFX_EXHAUST_SMOKE` 11, `CARFX_EXHAUST_BLOWOFF` 12, `CARFX_NOS_BLOWOFF` 13
(`0x430ce0–0x430cf5`), anything else -1. They are reached from the car
animation script keyword `CAR_TRIGGER_EFFECT` (`0x430b20`, kind 1), parsed into
0x1c-byte events at `0x432d00`. The event executor `0x4392e0` validates the type
range 10..13 (`0x439304–0x43930d`, jump table `0x4395e0`) and latches
(type, float at event `+0x14`, int at `+0x10`) into per-car slots at `0x827cd0`, `0x827d38`,
`0x827db8`, `0x827e28`. The loop at `0x43966d–0x439761` replays each
latched slot whose float is > 0 (`0x7d7d3c`) by calling **`0x61fb00`** on the car render
object (`[0x890080]+4*car+0x1c`) with (type, float, int, 0).

`0x61fb00` is the common car-effect trigger. Its only gameplay call with type 10 is
at **`0x5ebee5–0x5ebee9`**, inside `0x5ebe00` (one caller, `0x6012db`). The path:

- `0x5ebe04–0x5ebe2e`: when the argument differs from `+0x4d0`, sound object
  `+0x968` gets event 1 (vtable `+0x48`), then `+0x4d0` takes the argument.
- `0x5ebe6d–0x5ebe90`: arming flag `bl` is set only if `+0x28 == 1`, `+0x4d0 > 2`,
  the previous latch `+0x4d4` is 0 and `+0x448` is non-zero, which makes it a
  rising edge of `+0x448`.
- `0x5ebe96–0x5ebebb`: v = `0x5995e0([+0x10]+0x2f0, 4)`, which is
  round(float[4] + 0.5); `+0x328` non-zero adds 0.5 (`0x784260`).
- `0x5ebec5–0x5ebed0`: if armed and v >= 2.0 (`0x7844c0`), call
  `0x61fb00(10, v * 0.2857143 (0x7a5d34), [+0x434], 0)`, then sound event 9 on `+0x968`
  (`0x5ebefe–0x5ebf00`).
- On every exit, `+0x4d4 = +0x448` (`0x5ebf03`, `0x5ebf15`, `0x5ebf27`, `0x5ebf3b`).

This is a discrete effect call, not a continuous nitrous-button test. The arm
condition above applies only in one branch; see the correction below. The float
v/3.5 is an emitter input, not an established particle lifetime.

**At this stage of the trace:** the meanings of `+0x448`, `+0x4d0`, `+0x28` and float index 4 of the
`+0x10`→`+0x2f0` block have not been traced to their writers. Writers of `+0x448`
include `0x44bf8d` and `0x6af15a`. Inside `0x61fb00`, the use of the float as a duration
were still unverified. Later sections trace these inputs and the emitter.

### Trigger context: gear change (traced 2026-12-19, later)

The only caller, `0x6012b0`, loads `[this+0x434]` (`0x6012d2`) and passes it
to `0x5ebe00` (`0x6012db`). `+0x434` is therefore the current gear; `0x5ebe00`
compares it against the stored `+0x4d0` (`0x5ebe11`). When the gear has
changed, it plays sound event 1 and stores the new gear (`0x5ebe15–0x5ebe2e`).
The flame gate `+0x4d0 > 2` (`0x5ebe73`) is "gear index above 2". The int
passed to `0x61fb00` is that same gear (`0x5ebed2`).

The initial interpretation of this gate as requiring a gear change was
incorrect; the complete branch distinction is in the correction below. The
effect is accompanied by sound event 9. `+0x448` has no direct integer writer
in the initially inspected class.
Other classes store a float there (`0x44cb9a`, `0x5a6df4`), so it is probably
a float flag that some bulk copy fills. Still open: what `+0x448` means, and
index 4 of `[+0x10]+0x2f0` (`CAR-LIGHT-FLARES.md` notes `+0x2f0` gating at
0.5/0.6 on the input object). The port needs both before emitting.

### Level input (partial)

`[car+0x10]+0x2f0` is a performance-configuration object.
`0x5f03d9–0x5f03df` calls `0x5994f0` with `this = obj+0x2f0`, and that routine
packs the object's bytes `+0x50…` into a bitfield (`0x599527`, `0x599550`, …).
`0x5995e0(4)` reads float index 4 of that object, adds 0.5 and converts it
(`0x5995e4–0x5995ed`). In the port's category order (`PERF-PAINT.md`: 0 weight,
1 transmission, 2 nitrous, 3 engine, 4 turbo, …), index 4 would be the **turbo**
level. That is **unverified**: the retail order of that float array has not been
traced. `+0x328` is `obj+0x38`, a separate flag that adds 0.5.

If confirmed, the burst fires on gear change for gear index > 2 when the rounded
turbo level is >= 2. That reads like a shift backfire on well-upgraded cars, with
the CARFX_NITRO flame sprite reused, rather than a nitrous-button effect.

## 2026-12-21 follow-up (0x5ebe00 body)

- Gate: `[this+0x28]==1`, `[this+0x4d0] > 2` (gear), `[this+0x4d4]==0` and
  `[this+0x448]!=0`, so the flame fires on the rising edge of a dword flag.
  `+0x4d4` is set from `+0x448` on every exit path (0x5ebf03 to 0x5ebf44).
- Level: `0x5995e0(4)` on `[this+0x10]+0x2f0` (upgrade-level getter, index 4),
  `+0.5` (0x784260) when `[[this+0x10]+0x328]` is set; the flame fires only
  when the level is at least 2.0 (0x7844c0). Effect call
  `0x61fb00(10, level*0.2857143 (0x7a5d34), [this+0x434], 0)`, then sound
  event 9 via the `[this+0x968]` vtable slot `+0x48`.
- The writer of `+0x448` for this class is still unknown. Candidates checked
  and rejected (different classes): 0x44cb9a (`fstp`, `0x43c`-scaled),
  0x6af15a (ctor zeroing), 0x44bf8d, and the `+0x440` block users at 0x591e4e and
  0x591f05. Next: find this class's vtable/ctor from the
  0x6012db caller and follow bulk copies into `+0x440..0x44c`.

## Correction and gearbox state (2026-12-21)

The earlier description of the gate as requiring a gear change, mode 1, gear
above 2, and a rising edge is incorrect. At `0x5ebe0f`, the arm starts false.
On a gear change, `0x5ebe15–0x5ebe67` sets it true for mode 1, or for other
modes when the elapsed-time comparison at `0x5ebe3c–0x5ebe5f` passes. It also
updates the gear-change timestamp. Only when mode is 1 **and** gear index is
above 2 does `0x5ebe6d–0x5ebe94` replace the arm with the rising-edge result;
in that branch a gear change is not independently required. The level test and
latch update still apply as described above. The threshold at `0x7a5618` and
the complete set of indirect state writers have not been established here.

`0x604260` constructs the vehicle, initializing its embedded physics object at
vehicle `+0x40` via `0x5a93a0` (`0x60428f–0x6042a1`); the vehicle itself has no
vtable installed by this constructor. The separately allocated adapter at
`+0x34` has vtable `0x7a5bb0` and a pointer to that embedded object
(`0x604484–0x6044a0`). The update at `0x5a9f10` receives the vehicle through
its own `+0x130` (`0x5aec9c`) and calls `0x6012b0`, which calls `0x5ebe00`.

Vehicle `+0x448` is embedded physics `+0x408`. Its normal physics export at
`0x5a591a–0x5a592b` sets it to one exactly when gearbox mode `+0x44` is 3;
`0x5b5d16–0x5b5d31` identifies the exported physics pointer as vehicle `+0x40`,
and `0x5b74d1` calls that exporter. Mode 3 is the engaged/locked gearbox state:
`0x5a1555–0x5a157c` sets it after full engagement and the shaft-speed check
at `0x594ed0` (or its alternate gear case). It is not the nitrous button. The
field is also initialized to 1 by `0x59f997`, reached from the embedded
constructor at `0x5a9419` and reset at `0x5f52e1`; `0x5a2da1` writes 1 on an
alternate physics export path. Serialization passes the field by address at
`0x59f75d–0x59f766`, called on vehicle `+0x40` at `0x5fb913–0x5fb917`.
`0x60ab13–0x60ab20` copies the whole embedded object *out* to a separate
snapshot, including this field. These observations do not prove an exhaustive
inventory of indirect writes or snapshot restoration.

Index 4 is turbo: `0x5ac5a1–0x5ac5ae` calls the turbo builder `0x5a6e30`
with the performance object, and `0x5a6e30–0x5a6e40` queries category 4 via
`0x5a6580`; `0x5a6821–0x5a6827` stores its calculated level in that object's
float array at the same category index. The port's category ordering and turbo
application agree (`src/fe_perf.h`, `src/drive_stage1.c`). This supports the
category identification, but the incomplete indirect-writer and timer trace
means no standalone trigger is implemented yet.

### Serialization clarification (2026-12-21)

The indirect serialization writer is confirmed, not just a possible writer.
At `0x59f757–0x59f766`, the embedded object's `+0x408` address is passed to
`0x571640` with a one-byte serialized value and a four-byte destination.
In read mode, `0x571670–0x571685` calls `0x5715b0`, which copies the byte
into the destination (`0x5715e0–0x5715eb`) and sign-extends it into the remaining bytes
(`0x5715f0–0x571626`). The enclosing vehicle serialization invokes this on
vehicle `+0x40` at `0x5fb913–0x5fb917`. Thus loading serialized state can set
vehicle `+0x448` independently of the normal physics export.

The `0x60ab20` bulk copy runs from vehicle `+0x40` to a separate allocated
snapshot, not in the reverse direction (`0x60aade–0x60ab20`). It therefore
reads the flag rather than writing it. This does not establish that all other
bulk-copy and pointer-derived paths have been accounted for. The comparison at
`0x5ebe54` also still needs its constant and clock units established before a
complete trigger rule can be implemented.

### Restore and timer follow-up (2026-12-21)

There is also a snapshot **restore** into the live embedded physics object:
`0x455d7b–0x455d91` copies vehicle `+0x40` into an allocated `0x490`-byte
snapshot; `0x4562f9–0x45630d` copies those `0x124` dwords back to vehicle
`+0x40`. The latter writes vehicle `+0x448` from snapshot `+0x408`.
This is separate from the outward copy at `0x60ab13–0x60ab20`.

The float at `0x7a5618` is 0.5; the signed simulation-tick difference at
`0x5ebe3c–0x5ebe54` is scaled by 0.00025 seconds per tick (`0x784268`).
For modes other than 1, a gear change arms the effect only when that elapsed
time is strictly greater than 0.5 seconds. A gear change updates the timestamp
regardless of whether the effect fires. Mode 1 arms on a gear change when gear
is at most 2; above 2 the arm is instead the rising edge of the gearbox-engaged
flag, even without a gear change. The latch is updated on every call. The
standalone rule accepts the already-converted elapsed time and the integer
result of the upgrade getter; it does not calculate the getter or drive the
renderer. `src/nitro_flame.c` and `tools/nitro_flame_test.c` capture these gates.

The direct and indirect writers identified above include initialization, reset,
normal and alternate exports, serialization, and snapshot restoration. This is
not a proof that every possible alias or bulk-copy path has been found.

### Fixed-size copy census

The other `0x124`-dword `rep movsd` copies at `0x615355`, `0x615400`,
`0x63695a`, and `0x6369fa` target offsets `+0xac8` or `+0xf58`, from
`+0x638`; these are distinct from the identified vehicle `+0x40` restore.
The direct `+0x408` store at `0x5d148c` is to an object held at `[esi+0x1c]`
and is part of a series of resource-name assignments; it is not shown to target
the embedded physics object. This fixed-size census does not exclude other-sized
copies, library calls, or aliases.

### Additional pointer-derived stores

The literal-offset census also finds `0x6b44df–0x6b44f8`, which increments
`[esi+0x408]` through a `lea` pointer, and `0x6b454b`, `0x6b47dd` and
`0x6ba827`, which write that offset directly. Their surrounding code uses the
field as a bounded index into a table at `+0x304` (`0x6b44e5–0x6b44fa`),
so these cannot be identified as the embedded gearbox flag from the offset
alone. Similarly, `0x6b8000–0x6b801d` and `0x6b833b–0x6b8350` set a
`+0x448` field through a derived pointer in a different code context. These
are not evidence of additional vehicle writers. A literal-offset search cannot
prove the absence of arbitrary aliases or variable-size library copies.

### Further derived-pointer checks

`0x5d56b9–0x5d56f5` writes 21 pointers beginning at its object's `+0x440`,
including `+0x448`. Its inputs at `+0x438` and `+0x43c` delimit a record
buffer, and `0x5dec40–0x5decab` initializes the same surrounding layout,
including a 22-dword zero-fill starting at `+0x440` (`0x5dec6d–0x5dec9b`).
That record-buffer context does not identify this object as the vehicle.
Conversely, the embedded physics reset at `0x59f9ec–0x59f9f9` clears 16
dwords starting at physics `+0x440`, after setting physics `+0x408` to 1;
that clear does not overlap vehicle `+0x448` (physics `+0x408`). Likewise,
the serialization-side call using physics `+0x440` at `0x59f7f7–0x59f7fe`
starts beyond the flag. These checks do not establish an exhaustive inventory
of arbitrary aliases or variable-sized copies.

### Byte-store checks

The byte stores at `0x583fd2` and `0x588032` also use offset `+0x408`.
They initialize a buffer-like object whose `+0x400` and `+0x404` fields are
cleared immediately beforehand. The five direct callers of `0x583fc0`
(`0x5f06c4`, `0x5f9ae9`, `0x5fe92d`, `0x5feeaf`, `0x60196f`) pass stack
addresses; the four direct callers of `0x588010` (`0x589e13`, `0x58c139`,
`0x58c1f9`, `0x58c4d0`) likewise pass stack destinations. These call sites
therefore do not write the live embedded physics flag. Other aliases remain
subject to the limits of the census above.

### Nearby copy checks

A search for `rep movs` and calls to `0x6c...` within 18 instructions of a
`lea` or `add` involving `0x40` also finds the following small copies. The
copies at `0x5c2a99`, `0x5c2aab`, `0x5c7224`, and `0x5cc07c` move 16
dwords at a time; their displayed destination offsets are at most `+0x40`,
so they do not reach `+0x448` from those object bases. `0x447473` moves 0x34
dwords to `+0xd0`, ending before `+0x448`. The calls at `0x686915` and
`0x686934` involve stack-local addresses, and are not established vehicle
copies. This proximity search is only a heuristic: it cannot exclude copies
whose destination is passed through other aliases or prepared earlier.

### Vehicle object identification

`0x5a9f25` calls `0x6012b0` on the pointer at its object's `+0x130`;
`0x6012d2–0x6012db` passes that same pointer as `this` to `0x5ebe00`.
The vehicle is allocated as `0x9e0` bytes at `0x42c787–0x42c7ba` and
`0x6064cd–0x606523`, then constructed by `0x604260`. At
`0x60428f–0x6042a1` that constructor constructs its embedded physics object
at vehicle `+0x40` with `0x5a93a0`. The constructor initializes the gear and
latch at `0x60451a–0x604526`. It does not install a vtable at the vehicle
base; no vehicle-base vtable is established by these call sites. The vtable
at `0x7a25e0` installed at `0x5b5d04` belongs to the separate physics exporter,
which stores vehicle `+0x40` as its destination at `0x5b5d16–0x5b5d31`.
The literal vehicle-offset stores at `0x44bf8d` and `0x44cb9a` occur in a
separate object with the `+0x438..+0x448` float layout, and `0x6af15a` is
in a constructor installing vtable `0x7bbfe0`; these do not establish
additional writes to this vehicle.

## Effect dispatcher and emitter follow-up (2026-12-21)

`0x61fb00` requires a non-null effect manager at car-render object `+0x554`,
a positive second argument, a nonzero type and a clear flag at `+0x5b0`
(`0x61fb01–0x61fb35`). Type 10 takes the ordinary path at `0x61fb6d`,
passing pointers to car-render `+0x50` and `+0xd0`, and, for this call's
null fourth argument, `+0x70`, to `0x615cc0` (`0x61fb76–0x61fb92`). The
special high-word attachment selector applies only to types 3, 4, 8 and 9;
it is zero for type 10. The gear integer is still forwarded.

`0x615cc0` chooses the type-indexed list at manager `+0x458 + type*8`
(`0x615cf0–0x615d0c`); its alternative gear-dependent table is limited to
types 1 through 5 (`0x615d0e–0x615d2b`). It walks that list and an
attachment list selected using a field in each effect record
(`0x615d90–0x615dda`). The attachment's coordinates or referenced transform
are combined with matrices (`0x615df0–0x616244`), then the emitter is called
at `0x61627e–0x616288`. This establishes attachment-driven positions; list construction and its
connection to the port’s exhaust sockets are described below.

At `0x615de0–0x615de5` the dispatcher negates the second argument; the
negative value is passed to `0x491e50`. At `0x491f5a–0x491fa6` that routine
takes its magnitude for a negative input, and `0x492dc0–0x492df0` resets the
emitter's accumulated remainder on that path. The particle allocation loop
uses the resulting interval (`0x492210`, `0x492d46–0x492d51`). Thus v/3.5
controls the amount of emitter time presented to the emitter; it is not shown to be
particle lifetime or a direct sprite-size multiplier. The record's floats at
`+0x34` and `+0x38` feed the generated inter-particle interval at
`0x492127–0x492155` and `0x492cef–0x492d10`: the former is the base rate and
the latter its fractional variation. For this record they are 8 and 0, so
the unmodified interval is 1/8 in the routine's time units. Other runtime
gates and emitter state affect actual allocation.

The matching `0x35021` record and `SFX_FIREB` texture supply the flame
resource. The effect-list construction below traces its selection for type 10
when the relevant chunks are loaded and linked. Particle parameters and render
consumers are traced below.

## Particle parameters and sprite curves (2026-12-21)

The `XES_NOS_FlameA` record is selected for type 10 by the list-building
path described below; this does not prove that every car loads the record. Its `+0x5c` word is 10. The dispatcher at
`0x615da1–0x615dbd` uses that word to select the attachment list at manager
`+0x548 + 8*word`; an explicit attachment override can replace it, but the
ordinary type-10 call has none. `0x615df0–0x615e5a` reads either an attachment
transform's translation or coordinates stored in each list node. The number of nodes depends on the markers present on a particular car.

The manager constructor initializes 30 attachment lists at `+0x548`
(`0x6381eb–0x638208`). The marker traversal at `0x6395a0–0x6395e0`
selects list `+0x598` (index 10) for hashes `0xa2799c2b`, `0xa5b28001`,
`0xbcf8a18b`, `0xbd7cf15e`, `0xdf066a41`, and `0xf21be91e`
(`0x63973d–0x639742`, `0x639793–0x6397a3`, `0x6397c9–0x6397d0`,
`0x639828–0x639839`). It copies marker coordinates from `+0x40..+0x48`
and links a node into the selected list at `0x639849–0x6398ae`. The
port uses `0xbcf8a18b` and `0xbd7cf15e` for the two exhaust tip sockets
(`src/car_mod.h:98`, `src/nfsu2.h:2667`), tying those exhaust markers to
this effect list. The other four marker names and the markers present for
each car are not established here; the list is not necessarily limited to
two nodes.

The version-4 `0x35021` record supplies the following fields (offsets relative
to the record):

- `+0x08`, `+0x0c`, `+0x10`: effect, texture and car-effect name hashes;
  names at `+0x180`, `+0x1c0`, `+0x1f0` are `XES_NOS_FlameA`,
  `SFX_FIREB`, `CARFX_NITRO` respectively. The texture is in
  `InGameCommon.bun`, 128 x 128 DXT3.
- `+0x34`, `+0x38`: rate 8 and variation 0. At `0x492cef–0x492d51`
  these set the emission interval; the level argument supplies the time
  window, so it changes the number emitted rather than scaling sprite size.
- `+0x3c`, `+0x40`: base particle lifetime 0.2 seconds and fractional
  variation 0.8. At `0x492161–0x4921a0`, `0x49291e–0x49296c` the
  lifetime is `0.2*(1-0.8) + U*0.2*0.8`, for uniform `U` in [0,1).
  The initial lifetime is quantized to 1/1024 second at `0x492bd3–0x492bfc`;
  `0x493072–0x493084` decrements and expires it.
- `+0x60..+0x68`: local offset approximately (0, 0, 0.02392578);
  `+0x70..+0x78`: box widths approximately (0.05, 0.05, 0).
  `0x49204e–0x492084` loads these and `0x492736–0x4928ab`
  samples and transforms the offset. The attachment and emitter matrices
  still determine the final world position.
- `+0x100..+0x13c`: four cubic coefficient vectors, ordered cubic,
  quadratic, linear, constant, with components RGBA in 0..255 units.
  The vectors are (-198.316772, -473.557220, 1704.325684, -1112.980225),
  (629.806946, 886.858337, -2985.254150, 1714.101685),
  (-281.490173, -378.301056, 1260.928589, -661.121460), and
  (0, 40, 80, 60).
- `+0x140..+0x17c`: cubic vectors for sprite properties. Their first
  components are (-1.754808068, 1.516027093, -0.111218460, 0.35),
  yielding the size curve. Other components are zero for this record.

`0x48c10f–0x48c118` takes the reciprocal of the **base** lifetime; at
`0x48c290–0x48c2e6` it evaluates the colour polynomial at
`t = 1 - remaining/0.2`, using `0x4881d0`. Channels are clamped to 0..255
at `0x48c2eb–0x48c428`. `0x48c45f–0x48c486` evaluates the second cubic;
the first component participates in the size calculation at
`0x48c4ad–0x48c501`, which also includes view-dependent factors and a cap.
This means a short-lived particle starts partway through the curve, rather
than at t=0. The sprite helper in `src/nitro_flame.c` returns the raw size
curve, clamped normalized RGBA, and sampled local offset; it accepts the
already-quantized remaining time and does not model particle motion, camera
scaling, or attachment transforms. Its inputs are not the dispatcher's level
argument. The helper is record-specific; its use does not establish that the resource is
always loaded or that the effect-list construction condition is always met.
It rejects non-finite or non-positive remaining time and random samples outside
the documented [0,1) range without changing the output; this is host API
validation rather than a claim about retail error handling.

For example, one particle initially quantized to 179 ticks can later have 90
or 1 tick remaining. The helper returns raw sizes approximately 0.35654,
0.45494 and 0.01135, and alpha approximately 1.69, 31.97 and 2.75 in 0..255
units, respectively. These are curve values before renderer modulation; the
alpha progression is not a linear fade. The local position is sampled as
`center[i] + (U[i] - 0.5) * width[i]`; each attachment transform places that
offset in the world. The second argument to `0x61fb00` does not enter these
curves.

### Effect-list construction (2026-12-21)

The two resource tables connect the candidate to type 10 when these chunks
are loaded and the manager takes its normal list-building path. In
`GLOBAL/GLOBALB.BUN`, version-6 chunk `0x35020` at `0x74bea0` has aligned
header at `0x74beb0`; its index-61, `0xd0`-byte record begins at `0x74f050`.
The record's `+0x0c` is `0x7eaea303`, matching the version-4 flame record's
`+0x08`, and its name at `+0x90` is `XES_NOS_FlameA`. The `0x35020`
loader at `0x491d10–0x491d21` calls `0x48bc00`, which searches loaded
`0x35021` records by their `+0x08` and stores the match at the `0x35020`
record's `+0x1c` (`0x48bc0d–0x48bc39`).

At `0x60c6bc–0x60c6d8`, initialization hashes the names in the effect-type
table. The type-10 name pointer at `0x802810` is `0x785f48`,
`CARFX_NITRO`. When the condition at `0x63994f–0x639955` permits list
construction, `0x639957–0x639982` walks that table and calls `0x48b8b0`
for each type except index 13. That routine walks the loaded `0x35020`
records and compares the linked `0x35021` record's `+0x10` against the
requested type hash (`0x48b8cc–0x48b8ea`); matching entries are copied
into the manager's corresponding list (`0x48b8f7–0x48b90f`). The flame
record's `+0x10` is the `CARFX_NITRO` hash. Thus, with both records loaded
and linked, it is selected for list 10; the static trace does not guarantee
chunk load order, successful allocation, the construction condition, or that
no other matching emitters are present. This resolves the earlier uncertainty
about the selection mechanism, without claiming the effect appears on every car.

## Lifetime sampling API and verification

`nitro_flame_particle(age_ticks, lifetime_sample, random_xyz, sprite)` adds
the emitter's sampled lifetime and expiration to the existing raw curve helper.
The caller supplies one fixed lifetime sample and three fixed position samples
per particle. Both helpers are pure C and require no graphics context or assets.
They describe the local sprite before motion, attachment transforms and camera
modulation; they do not schedule bursts or draw the effect.

The installed `GLOBALB.BUN` record at `0x747cc0` was read again to verify
the rate, lifetime, attachment index, offset box and cubic coefficients above.
In particular, the stored lifetime floats are `0.20000000298023224` and
`0.800000011920929`. `0x492161–0x492168` computes their product (variation),
`0x492195–0x4921a0` subtracts it from the base, and
`0x492938–0x49296c` adds the random fraction of that variation.
`0x492bd3–0x492bfc` multiplies by **1024** (constant `0x78a194`) and calls
`0x75bed4`, whose integer conversion truncates toward zero
(`0x75bed4–0x75bf48`). Thus samples 0, 0.5 and the largest binary32 value
below 1 produce lifetimes of 40, 122 and 204 ticks. Even the longest sampled
particle starts after the mathematical curve origin, since 0.2 seconds is
204.8 ticks. Curve-origin values above describe the unquantized polynomial.

Each update similarly truncates `dt*1024` at `0x492e23–0x492e33`;
`0x493072–0x493084` subtracts that integer and expires at remaining ticks
<= 0. The API therefore takes accumulated **quantized update ticks**. Rounding
the total elapsed seconds once can differ from summing individually truncated
updates. Tests check all live ticks of the three representative lifetimes,
the exact expiration boundary, stable local offsets and invalid inputs. Existing
curve fixtures independently check size and nonlinear RGBA values.

The age API also has independent numerical fixtures for a midpoint lifetime
sample (122 ticks), at ages 0, 61 and 121 ticks. These check local offsets,
size and all four normalized colour channels against evaluations of the stored
record coefficients rather than calling the raw sprite helper for expected
values. In particular, alpha is clamped to zero at age 0, rises to approximately
0.218 at age 61 and falls to approximately 0.010799 on the final live tick;
expiration occurs at age 122. The fixture needs no asset files at test time.

The second argument is deliberately absent from this particle API:
`0x615de0–0x615de5` negates it for the emission-time path, whereas particle
size and colour read the lifetime fields and curves. No level-dependent size
factor was found on this type-10 path. The gear integer likewise does not select
the alternative table, whose range is types 1..5 (`0x615d0e–0x615d2b`).

## Position bounds verification

The sprite helper returns emitter-space offsets. The port's
`n2_car_attach_exhaust` (`src/nfsu2.h`) converts authored exhaust mesh axes
before applying a socket frame. The particle path samples the emitter's
own local box and transforms it at `0x492822–0x4928ab`. Applying the mesh's
`(z,y,-x)` conversion to the sprite helper's offsets would add an unverified
transform. The returned offsets remain in emitter space.

Re-reading the record at file offset `0x747cc0` confirms that the Z width is
`6.51925802e-9`, rather than exactly zero. With samples 0 and the largest
binary32 value below 1, the local coordinate bounds are approximately
(-0.0250000134, -0.0249996204, 0.0239257743) and
(0.0249999881, 0.0249996174, 0.0239257808). The host tests check all eight
corners against these independently calculated bounds and verify that changing
position samples leaves size and RGBA unchanged at a fixed particle age.
The existing pure parameter implementation and age API are retained; this
verification requires no renderer or game execution.

## Full quantized curve verification

The dispatcher, attachment index, lifetime quantization and expiration paths
were rechecked with `dis.py` at `0x61fb00`, `0x615d90`, `0x491e50`,
`0x492bd3` and `0x493072`. Reading the installed `GLOBALB.BUN` record again
confirmed the fields and coefficient vectors above. The existing
`nitro_flame_sprite` and `nitro_flame_particle` functions supply the requested
GL-free parameters; no renderer integration is required for these helpers.

`particle_full_curve_test` now checks every remaining lifetime from 1 through
204 ticks, using the longest sampled particle. Its reference uses the stored
coefficient vectors in file order and expanded powers in double precision,
independently of the implementation's single-precision Horner evaluation.
It checks size within 0.000001 and normalized RGBA within 0.000003, including
the intervals where negative curve values clamp to zero. This complements
the fixed numerical fixtures, lifetime boundaries and position-box tests;
it verifies local parameters, not rendered visual parity. The normal build
also tracks `src/nitro_flame.h` as a prerequisite so API changes rebuild it.

## Coverage of every sampled lifetime

The host test now samples all 165 attainable initial lifetimes (40 through
204 ticks), choosing an interior sample for each bin and explicit samples at
the distribution endpoints. For each lifetime it checks the first sprite,
the final live tick, expiration and an update past expiration. All lifetimes
reach the same final size and RGBA at one remaining tick: the renderer uses
the asset's base lifetime, rather than normalizing by each particle's sampled
life. Expiration leaves the caller's output unchanged.

The existing pure parameter functions remain the implementation for this task.
Rechecking `0x615d90–0x615de5` confirms attachment index `+0x5c` and the
negated emission-time argument; `0x492bd3–0x492bfc` confirms the lifetime
conversion and particle store. A read of the installed `GLOBALB.BUN` record
at file offset `0x747cc0` confirms the hashes, attachment index 10, rate,
lifetime, position box and coefficient vectors documented above. This
verification does not add a level-dependent size factor or a world-space
motion model to the local sprite API.

## In OpenUG2 (2026-12-25)
`src/exhaust_flame_draw.h` draws the effect with the emitter routine of the nitrous purge (`src/nos_purge.h`, the same `0x491e50`): record, texture
and blend mode (additive, from the texture) come from the user's files, positions from the two exhaust markers of the car. A burst of strength
v/3.5 emits 1 + floor(8 v/3.5) particles per tip: 5 at turbo level 2, 7 at level 3. The record's axis turns its "up" to the rear of the car, so
the particles leave the tip backwards at 2.4 to 6 m/s plus the car's velocity.
`make nos-purge-test` checks count, place, direction and life against the installed data; `--dev-flame V` fires a burst of strength V every half
second. [assumed] A burst starts at the car's drawn position of that frame, not at the position of the simulation tick.
Open: opponents, the second player, network players, Instant Replay; the four other marker names of list 10.
