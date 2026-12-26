# Tyre skid smoke

Static trace of the unpacked 1.2 executable used by `../re-tools/dis.py`.
Commands: `../re-venv/bin/python -P ../re-tools/dis.py ADDRESS LENGTH`,
`xref.py /path/to/speed2.nocd12.exe ADDRESS`, and `str.py ADDRESS`.
No game execution or visual comparison was performed.

## Trigger and wheel state

`xref.py` finds the tyre call to `0x61fb00` at `0x5f5989`, in
`0x5f5730`. Its caller `0x60a1a0–0x60a1f5` iterates render vehicles,
requires a distance/visibility result below the caller's bound, rejects
`[[car+0x14]+4]==3`, byte `car+0x998`, a clear byte `car+0x550`, or
null `car+0x5cc`. This is not a player-one-only call. The exact meanings of
all these outer flags and vehicle-kind 3 have **not been found** here.
`0x5f1160` obtains the distance/visibility argument from multiple view
positions; this port does not duplicate that outer scheduling/culling gate.

`0x5f57c0–0x5f5b3a` visits four wheels, selects contacting ones by bytes
`car+0x390+i`, and reads their surface IDs at `car+0x394+4*i`.
The wheel selector starts at `0x50000` and advances by `0x10000` to
`0x80000`. Thus both front and rear wheels can emit, independently of
which axle receives engine torque. This is not the old body drift test.

The magnitude is `hypot(car[0x3b4+8*i], car[0x3b8+8*i])`
(`0x5f581d–0x5f5836`). The physics exporter copies those pairs from each
wheel's `+0x100/+0x104` to embedded physics `+0x374/+0x378`
(`0x5a586d–0x5a589d`); embedded physics is vehicle `+0x40`.
The sliding-wheel path computes longitudinal slip as radius times spin minus
longitudinal contact speed (`0x5a83c3–0x5a83d6`), stores that and lateral
contact speed in the pair (`0x5a8436–0x5a8448`, `0x5a85e8–0x5a85f6`).
The gripping branch instead stores zero longitudinal slip and the lateral
component (`0x5a8691–0x5a869b`). The port uses `DrvWheel.slip_speed` and
`DrvWheelEnv.vy`, with an explicit non-gripping gate as requested.

At `0x5f583a–0x5f585a`, the outer distance argument must be below 150
(constant `0x7a55f8`) and magnitude strictly above the surface's lower
endpoint. Passing adds elapsed global clock time to that wheel's accumulator
(`car+0x99c+4*i`, `0x5f5860–0x5f5880`). Global ticks at `0x86518c`
are multiplied by 0.00025 (`0x784268`). Failing the distance/slip gate
clears the accumulator (`0x5f59e3–0x5f59e7`); noncontact wheels skip the
body without clearing it. The port deliberately clears on noncontact and
on gripping, to avoid carrying a slipping timer through flight or grip.

`0x5f5896–0x5f5948` calculates `(magnitude-low)/(high-low)` and multiplies
it by the slipping-time stage: zero below 0.15 seconds, one quarter from
0.15 to 0.7, one half from 0.7 to 2, three quarters from 2 to 4, then one.
Threshold constants are at `0x7a561c–0x7a5628`; multiplier constants at
`0x7d7d3c`, `0x784d28`, `0x784260`, `0x785510`, and `0x784250`.
It clamps the result to [0,1], stores it at `car+0x3e4+4*i`, and only
calls the effect for positive strength (`0x5f5948–0x5f5989`).
For positive/negative wheel channel `car+0x330+4*i`, the alternate path
also supplies a transformed velocity override (`0x5f5990–0x5f59e1`);
its precise channel meaning is **not found**, and that override is not ported.

## Surface selection and resources

The surface table starts at VA `0x800ee0`, with 29 records of `0x98` bytes.
Its `+0x5c` points to the skid group name; `+0x60/+0x64` are the slip
endpoints. `str.py 7a4b18` confirms `XETT_ROAD_SK`.
Dry ROAD (ID 1), ROAD_WET (2), ROAD_DRIFT (3), and ROAD_BRIDGE (7)
all select that group and use endpoints 5 and 40 m/s. Wet road does not
select a distinct skid-smoke resource.

DIRT/GRAVEL select `XETT_DIRTRD_SK`; ROUGH_ROAD, COBBLESTONE, STAIRS and
SIDEWALK select `XETT_RRCSSW_SK`; GRASS selects `XETT_GRASS_SK`.
PUDDLE and DEEP_WATER name `XETT_PUDDLE_SK` and `XETT_DEEPWATER_SK`.
These surfaces use endpoints 5 and 20 m/s. The three coloured ROAD_SMOKE
surfaces name `XEM_ROADSKBLUE`, `XEM_ROADSKYELW`, and `XEM_ROADSKRED`,
with the ordinary road endpoints. NONE and the WOOD-through-CAR rows have
empty skid names. 

`0x5e0620–0x5e06ce` builds the global surface effect lists, hashing these
names and passing them to `0x48b8b0`. `0x615d0e–0x615d2b` selects the
surface-indexed list for types 1..5 using the selector's low word.
`0x5f5985` passes type 3, **CARFX_SKID_SMOKE** (type-name pointer table
`0x8027c0`, string `0x7a8338`). The high word selects wheel attachment
5..8 (`0x61fb3f–0x61fb65`). `0x615da1–0x615dbd` accepts that attachment
override. The generic CARFX name alone would miss the surface group.

In the installed `GLOBAL/GLOBALB.BUN`, version-4 `0x35021` definitions and
version-6 `0x35020` placements link as documented in NITROUS-FLAME.md.
The road definition is at file offset `0x74b840`, emitter
`XETT_RoadSk_SmkA`, group `XETT_ROAD_SK`, texture `SFX_SMOKE_A_CS`.
Its stored rate is one. Dirt's skid definition is at `0x749ec0`, grass's at
`0x74a740`, and rough-road's at `0x748760`. Dirt/grass use
`SFX_SMOKE_B_CS`, rough road uses `SFX_SMOKE_A_CS`. All particle fields,
placement axes, inheritance, curves, atlas framing and texture blend modes
are read from the user's BUN files through the existing purge reader.
No recovered particle or numeric surface tables are compiled into this path.

**Missing records:** this installed definition table contains no skid-group
matches for the coloured roads, puddle, or deep water. Their drive-over and
water-drive/sliding groups are distinct effects; they are not substituted
for skid smoke. Those skid groups stay silent. Other releases/bundles may
supply them; their presence has not been established.

## Frequency, count and scope

There is one potential call per contacting wheel per invocation of
`0x5f5730`; no additional every-N-frame wheel timer was found. The elapsed
clock grows the strength ramp; it is not multiplied into the burst window.
`0x615de0–0x615de5` negates strength for `0x491e50`; the negative-input
path resets the emission remainder (`0x492dc0–0x492df0`). The allocation
loop starts at time zero and consumes the supplied emission interval
(`0x492210`, `0x492d46–0x492d51`). With an unvarying rate R, this gives
`1+floor(R*strength)` particles per emitter per wheel call, subject to
culling/allocation. Road therefore requests one at strengths strictly between
zero and one, two at strength one. Exact global update frequency and all
allocation/LOD limits have **not been established** here. The port uses one
such call per 60 Hz host simulation tick and the existing bounded emitter.

`src/tyre_fx.h` supplies wheel gates and emission, `src/tyre_fx_draw.h`
loads resources once and draws textured sprite batches. Both local
simulations use wheel contact points, not car-relative rear-wheel guesses.
Simulation ticks emit/age each car once; every view draws the same pool,
including split screen, regardless of whether the car body is hidden.
No frame allocations are added. Pool saturation drops new particles, as in
the existing purge implementation. Its documented float lifetime/motion and
random-number approximations remain; this is not complete emitter parity.
The effect is placed at the wheel's centre, one wheel radius above the contact point: lists 5..8 (`+0x548`) are the four wheels,
and the road record's own offset (about 0.27 down) then puts the smoke at the road **[inferred]**.
Wheel attachment orientation is approximated by car heading and world up;
retail wheel transforms, the velocity override above, and all outer visibility
gates are not reproduced. Velocity inheritance uses the host horizontal car
velocity. No view-dependent clock or emission cull is added.

The two slip ranges and the time steps are constants with their addresses in `src/tyre_fx.h`, because the installed `speed2.exe`
is packed and its table cannot be read at run time.

Race intro: the burnout event smokes the rear wheels at full slip **[assumed]**, one pool per car, until its frame has passed.

LAN protocol 7 adds `LAN_SMOKE_FRONT` and `LAN_SMOKE_REAR`; LAN_SLIDING
continues to describe the old body drift state. The sender derives smoke flags
from actual emitting wheel decisions. **Network approximation:** a flagged
axle emits at both supported wheels, since individual slip/strength and
surface state are not transmitted. The receiver queries local surface and
support, and uses the speed as slip.
This is not remote per-wheel physics parity. The socket-free LAN test checks
flag combinations, wire version, serialization and rejection of unknown bits.

The old drift/`--no-drivetrain` route uses its existing body slide condition
for the rear wheels and the same resource/particle path; support queries and
ride contact bits suppress airborne emission. The hand-made puffs of
`tyre_smoke.h` are gone.
The original outer vehicle loop is broader than players, but its class-3
exclusion remains unidentified. This port's ordinary AI has `AiDrive` path
following and `PhysRideState`, not `Stage1Drive`/`DrvWheel` slip state.
AI smoke is therefore omitted. Player two, despite occupying an AI grid
slot, has the real drivetrain and is included. Traffic, AI skid-state
reconstruction and replay particle reconstruction were not attempted.

## Verification

`make tyre-fx-test split-view-test nos-purge-test lan-test-no-sockets`
checks the staged condition, gripping/airborne rejection, wheel-specific
positions/counts, independent per-car pools, zero-tick preservation,
batched versus individual ticks, asset loading, existing emitters, and
LAN flags without opening sockets. The final check is
`. ../env.sh; ../re-tools/fastbuild.sh "$PWD"`.
No sockets, game execution, commits, branch changes or SSH are involved.

Seen in the game (one car, handbrake turn, Particle System on): faint while the car moves, a visible cloud once it stands. The sprite is
faint by itself (texture alpha at most 68 of 255). With the option off nothing is drawn, as for the other particles.
