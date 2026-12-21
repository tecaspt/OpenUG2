# Nitrous exhaust flame resource trace

The data root's `GLOBAL/GLOBALB.BUN` contains an effect record at file offset
`0x747e40` named `XES_NOS_FlameA`, followed at `0x747e80` by `SFX_FIREB`
and at `0x747eb0` by `CARFX_NITRO`. A second `XES_NOS_FlameA` occurs at
`0x74f0e0`. `GLOBAL/InGameCommon.bun` contains the texture name `SFX_FIREB`
at `0xa1c8`; the texture is 128 × 128 DXT3. These offsets are file offsets,
not executable addresses. The nearby binary fields have not been decoded.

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

The runtime connection to nitrous state, exhaust dummy transforms, and meanings
of size, lifetime and colour fields remain unresolved. No emitter is implemented
from these associations alone; an activation trace and decoded parameters are
needed before a host test can establish the intended behavior.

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

The remaining bytes of the flame record include floating-point-looking values,
but their units and roles have not been established by tracing their consumers.
In particular, assigning lifetime, rate, size or colour curves based only on
their numerical appearance would not establish the requested emitter behavior.
The `push 0xa` instructions elsewhere in the executable also require call-target
and context verification before identifying one as a type-10 effect start.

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

So the retail flame is a **one-shot burst on the rising edge of `+0x448`**. Its duration is
v/3.5 for v >= 2. It is not a continuous emitter while nitrous is held.

**Open:** the meanings of `+0x448`, `+0x4d0`, `+0x28` and float index 4 of the
`+0x10`→`+0x2f0` block have not been traced to their writers. Writers of `+0x448`
include `0x44bf8d` and `0x6af15a`. Inside `0x61fb00`, the use of the float as a duration
is still unverified. Nothing is implemented until those are traced.

### Trigger context: gear change (traced 2026-12-19, later)

The only caller, `0x6012b0`, loads `[this+0x434]` (`0x6012d2`) and passes it
to `0x5ebe00` (`0x6012db`). `+0x434` is therefore the current gear; `0x5ebe00`
compares it against the stored `+0x4d0` (`0x5ebe11`). When the gear has
changed, it plays sound event 1 and stores the new gear (`0x5ebe15–0x5ebe2e`).
The flame gate `+0x4d0 > 2` (`0x5ebe73`) is "gear index above 2". The int
passed to `0x61fb00` is that same gear (`0x5ebed2`).

So the retail CARFX_NITRO burst is an **exhaust flame on gear change**, gated by:
- `+0x28 == 1`;
- gear index > 2;
- a rising edge of `+0x448`;
- the level value v >= 2.

It is accompanied by sound event 9. `+0x448` has no direct integer writer.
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
