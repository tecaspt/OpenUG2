# LAN Outrun — PC 1.2 static trace

- [traced] Source: installed `speed2.nocd12.exe`; virtual addresses, read with `dis.py`, `xref.py`, `str.py`; no game run or build. [open] Runtime stability: this does not verify or repair the Outrun-screen crash recorded as UB-11 in `UPSTREAM-BUGS.md`.
- [traced] **Selectable in LAN:** `0x4B2F34–0x4B2F39` admits LAN context `0x200` to row construction; `0x4B2F6F–0x4B2F82` installs/adds its vtable. Its handler `0x4B2CD0–0x4B2CEC` accepts selection and passes mode **8** (`0x4B2CE4`) to `0x4B2C00`, which stores the LAN choice at `0x4B2C1D–0x4B2C21`. The common row constructor sets enabled bytes (`0x51F69A`, `0x51F6B6`); this is an actionable row, not just a string.
- [traced] Room maximum defaults to **4** (`0x4B315F–0x4B3172`); its LAN minimum is **2** (`0x4B3164–0x4B3178`, LAN clears the modifying flag at `0x4B45A2`). The selector wraps between those bounds (`0x4B3190–0x4B31F1`). Outrun has its own points/time rows (`0x4B4320–0x4B43DF`); ordinary password, restrictions, collision and Race Breaker rows remain in the common options builder `0x4B41C0–0x4B4790`; laps are forced to one and omitted (`0x4B448F–0x4B4528`). [open] Full effects of the shared restrictions/collision/Breaker switches were not traced here.
- [traced] Time Limit cycles indices at `0x4B36A0–0x4B36CE`: None (`0x4B370C–0x4B3724`), **2 minutes** (`0x78DAA1`), **5 minutes** (`0x78DAA2`), **8 minutes** (`0x78DAA3`), **10 minutes** (`0x78DAA4`); display indexes those bytes at `0x4B3730–0x4B3745`. [derived] Fresh-process default is None: setting `0x850094` lies in the PE zero-filled data tail; its direct writers are menu selection and received options (`0x58B20E`), so later rooms can retain a previous selection.
- [traced] “Number of Points to Win” is the label selected at `0x4B3646` (installed English language lookup); selection wraps at `0x4B35F0–0x4B361E`. Targets are **10** (`0x78DA98`), **20** (`0x78DA99`), **30** (`0x78DA9A`), **40** (`0x78DA9B`), **50** (`0x78DA9C`), **100** (`0x78DA9D`), or Unlimited (`0x4B3659–0x4B3676`). [derived] Fresh LAN default is the first target, from zero-filled setting `0x850090`; it too persists until changed/received.
- [traced] Mode-forward skips the track page for LAN Outrun and chooses randomly (`0x4B2AA7–0x4B2ACE`, `0x4FEF50–0x4FEF5E`): event **4091** (`0x79AA3C`), **4092** (`0x79AA40`), **4093** (`0x79AA44`), **4094** (`0x79AA48`). Subsequent rounds use the shared seed XOR `0x1FE6D397`, retrying selection when it repeats the previous event (`0x5FE403–0x5FE446`), **at most ten draws** (`0x5FE443–0x5FE446`); retail therefore does not strictly guarantee a different district. The port guarantees it with a deterministic fallback after ten repeats. [open] Geographic district names/boundaries and exact start coordinates; the installed English track-name keys all say “Outrun”, so they do not establish district names.
- [traced] Starting order uses the seed-derived shuffle `0x5F9339–0x5F9393`, matches participant IDs to configurations (`0x5F93AB–0x5F93D0`) and writes one-based grid order (`0x5F9435–0x5F9437`). For a continuing LAN Outrun, the designated leader gets the front order (`0x5F9303–0x5F9327`, `0x5F93E7–0x5F9423`); settlement retains the round winner as leader (`0x609609–0x60960F`). Round entry initializes leader from the first race-list participant (`0x609815–0x609825`). [derived] Do not substitute “host always leads” or the career rival-first rule. [open] Complete authored marker placement for these four events.
- [traced] Only the coordinator branch calls the multiplayer lead controller (`0x60B195–0x60B1A9`). It excludes absent/terminal participants, replaces an unavailable leader (`0x5F9D14–0x5F9DFB`), tests separation before passes (`0x5F9F99–0x5F9FC9`), then uses speed/road-direction/position checks (`0x5F9FF2–0x5FA23C`). Handoffs credit the old leader's elapsed lead time and broadcast the new owner (`0x5FA2AB–0x5FA2F0`); the deadline increment **8000 clock units** (`0x5FA2DB`) is **2 seconds** [derived from conversion `0x5FA298`]. The comparison at `0x5FA283–0x5FA2A9` permits handoff **strictly after** that deadline; it does not guard escape, expiry or leader replacement. At 60 Hz a handoff at tick T permits another at T+121, not T+120.
- [traced] Escape threshold is **300 m** (`0x7A56AC`), with **4.9 m** added for imperial (`0x5EEEA0–0x5EEEBE`, constant `0x7A5F48`). The multiplayer controller measures three-dimensional Euclidean separation and individually stamps/sends each contender beyond the threshold (`0x5F9F83–0x5F9FC9`); when no challengers remain it credits/completes the leader (`0x5FA260–0x5FA26F`). [derived] A distant trailer is eliminated from this round; other nearby challengers continue. This is not a two-car win immediately ending the entire room's contest.
- [traced] Zero time index bypasses expiry (`0x5F9E21–0x5F9E28`); otherwise expiry is at-or-after the selected duration (`0x5F9E2E–0x5F9E68`). It stamps remaining contenders, credits the current leader and sets the timed-ranking flag (`0x5F9E80–0x5F9EDE`). Completed entrants carry accumulated lead time into ranking (`0x608ADB–0x608B18`); timed ranking uses `0x5EEEC0` via `0x608B53–0x608B65`. [derived] More accumulated lead time ranks ahead; equal time uses the secondary starting-order field (`0x5EEED5–0x5EEEDB`), not an automatic “current leader wins” rule.
- [traced] Round settlement adds place-based points (`0x6095F0–0x609603`): first gets **10** (`0x7A547C`), second **6** (`0x7A547D`), third **3** (`0x7A547E`), fourth **0** (`0x7A547F`). The target test requires a unique highest score at/above target (`0x5027C0–0x502838`); Unlimited bypasses it (`0x5027B1–0x5027BF`). With opponents remaining, an unfinished contest chooses another district and returns to round setup (`0x609626–0x609726`). [derived] Equal top totals continue instead of declaring a draw; reaching an escape or time limit completes a round, not necessarily the match.
- [traced] Terminal participants are removed from the active controller slots (`0x5F9720–0x5F978B`); a missing/terminal leader is replaced from an eligible contender (`0x5F9D14–0x5F9DFB`). Continuation is cleared when no live opponent remains or the local participant is terminal (`0x60969C–0x6096ED`); final cleanup uses `0x60972F–0x609733`. [open] Exact score/place awarded to a mid-round leaver, host departure/migration policy, disconnect notification and the complete results-to-room transition; do not infer them from this port's timeout policy.
- [traced] Room settings travel as text attributes: points formatting `0x5849F2–0x584A08`, time formatting `0x584A0D–0x584A23`; received `ORP` / `ORT` parse into the settings (`0x58B1D7–0x58B20E`). The chosen event travels through the shared course setting (`0x58B16C–0x58B193`); race setup reads the LAN choice (`0x53FDD3–0x53FDF6`). [derived] Guests use the chosen district, not independent random district rolls.
- [traced] Lead-change message **0x0F** (`0x58975A`) and elimination/completion message **0x10** (`0x5897CA`) each encode an 8-bit participant ID plus 32-bit race-relative stamp (`0x58977F–0x5897A1`, `0x5897EF–0x589811`); both go through `0x5883A0`. Receivers update leader/lead-time bookkeeping (`0x5F0800–0x5F0873`) or completion stamps (`0x5FF190–0x5FF3AC`). [derived] Authority decides passes/escape/expiry; peers reconstruct lead durations and standings from events, while sampling display gaps locally (`0x5FC551–0x5FC5AE`). [open] Complete vehicle-state transport, delivery/recovery guarantees and round-seed packet ownership are outside this event-codec trace.
- [traced] **No LAN traffic:** LAN setup selects Outrun's setup call (`0x53FDBA–0x53FDC2`) and then explicitly clears traffic density (`0x53FE1D`); it also sets the traffic-construction bypass (`0x53FD44`, tested at `0x4FEA11–0x4FEA1A`). [derived] There is no cross-machine traffic agreement to implement for this mode; the career traffic opponent is not the LAN opponent field.
- [traced] Screen data includes participant names and per-car gaps (`0x4C939E–0x4C9413`); network gap sampling measures distance to the designated leader (`0x5FC551–0x5FC5AE`). Getaway bar/message/distance nodes resolve at `0x4F8823–0x4F896F`; green/red lead/trail treatment and unit formatting are at `0x4DACC9–0x4DAEF8`. Network Outrun results select participant-count rows (`0x4EA51A–0x4EA532`); points/time room presentation is `0x4A2A31–0x4A2AC7`. [open] Full multiplayer live clock/points/eliminated/spectator presentation and exact messages; career HUD evidence alone does not establish them.
- [traced] Port reuse: `src/ai.c:1025` computes three-dimensional pair separation, `src/ai.c:1030` provides a road-aware pass approximation, `src/ai.c:1053` compares escape; `src/hud_race.c:333` formats gap/units and `src/hud_race.c:346` scales the authored bar. `src/lan.h:22` already gives the ordinary room capacity; `src/lan_race.h:107` supplies common start, `src/lan_race.h:117` common clock and `src/lan_race.h:157` remote poses. [derived] These are reusable parts, not a multiplayer rules controller; `src/career_host.c:551` settles career rewards and has no LAN role.
- [derived] Missing: Outrun admission (`src/lan_event.h:9` excludes it), district/round transitions and initial/continuing leader-aware grid (`src/lan_race.h:75` currently orders by player number), points/time options and their wire fields (`src/lan.h:65`), authoritative leader/deadline/lead-time/elimination state and recoverable round events (`src/lan.h:56` only has generic finish/failure/drift score), matching ranking and HUD. The pair-only encounter (`src/ai.c:1019`) and finish-time ordering (`src/lan_race.h:138`) cannot carry these rules unchanged. [open] Resolve the explicitly listed gaps before claiming full runtime parity; the standalone rules and tests below do not establish game integration or runtime parity.


## Standalone rules follow-up (static program inspection)

`src/lan_outrun.h` implements the rules without game, menu, socket or allocation
dependencies. `tools/lan_outrun_test.c` is the only program built/run for this
follow-up, with `make lan-outrun-test` (`-std=c99 -Wall -Wextra -Werror`, UBSan).
The installed executable was inspected with `objdump`; it was not run.

### Exact pass branch and deadline

- [traced] `0x5F9FF2–0x5FA02C`: challenger speed must be **at least** 10 m/s
  when leader speed is at least 10 m/s. When the leader is slower, challenger
  speed has no minimum. This is not a relative-speed comparison.
- [traced] `0x5FA032–0x5FA061`: call `0x5DD360` on the leader's road reference,
  then require the challenger's **3D distance to that reference point <=30 m**.
  It is not a 30 m car-to-car gate. The required road pointers must exist before this
  branch (`0x5F9FDA–0x5F9FEC`). The leader input's `road_valid` means all
  required road data are available for the pair.
- [traced] Leader speed **<10 m/s**, `0x5FA067–0x5FA125`: use leader horizontal
  velocity, falling back to leader heading when horizontal squared speed is
  **<1.929012417793274** (`0x7A6364`, squared 5 km/h). Its dot product with
  challenger horizontal heading must be **>=0**. The 3D dot product of
  `(road reference - challenger position)` with challenger heading must be
  **<0**. The candidate score is the car-to-car 3D separation.
- [traced] Leader speed **>=10 m/s**, `0x5FA12A–0x5FA23C`: take base road
  direction from `0x401B20(...,0)` and dot it with leader horizontal velocity.
  Below **-1.388888955116272** (`0x7A6360`) select reverse direction; above
  **+1.388888955116272** (`0x7A635C`) select base direction. In the inclusive
  middle interval select reverse when base direction dot leader heading is
  **<=0**, otherwise base. `0x401AA0` supplies the exact negative direction.
  Require chosen direction dot challenger heading **>=0**, and chosen-direction
  projection of `(challenger position - leader position)` **>=0**.
  `0x40CBC0` is a horizontal linear projection, so the common road origin
  cancels; no curved-route distance reconstruction is needed. The projection
  difference is the candidate score.
- [traced] `0x5FA1D4–0x5FA1F5`: choose the **largest** candidate score; ties
  retain the first scanned participant. `0x5FA260–0x5FA2A9`: only after all
  separation/candidate tests, complete the leader if no challengers remain,
  otherwise hand off if the clock is **strictly greater** than the deadline.
  Replacement of an unavailable leader also resets the deadline
  (`0x5F9DDB–0x5F9DFB`) but bypasses the previous deadline.
- [derived] The port derives the scalar speed from the supplied 3D velocity
  magnitude; the program reads its cached scalar at car+`0x42C`. Inputs must
  describe the same velocity/heading/road sample. It uses double arithmetic,
  rather than emulating x87 intermediates; this is mathematical rule parity,
  not a claim of bit-identical floating-point decisions at rounded boundaries.

### Rules API and state recovery

`lan_outrun_init` accepts 2–4 stable IDs (contiguous slots), host ID, shared seed,
time in minutes, target points, and imperial flag. Zero minutes/target disable
those limits; numeric inputs are independent of menu choices. Times are integer
60 Hz ticks; lead duration is credited on handoff and completion, with the current
uncredited interval represented by `tick - lead_since`. Race tick resets each
round, while revision increases across the entire match. Exhausting either
counter returns failure without mutation, rather than wrapping.

`lan_outrun_step` consumes one tick and returns at most `LOR_MAX_EVENTS` events.
`lan_outrun_next_round` explicitly starts the next round after settlement, keeping
the winner in front and as leader. Every event includes participant ID, race tick,
and a complete authoritative state with a monotonic revision. The last event of
each tick also publishes ordinary clock state. `lan_outrun_apply` validates a
snapshot and keeps the greatest revision, so any permutation and duplication of
valid events converges to the coordinator's latest state, including across round
boundaries. Receivers start with the same match initialization. This assumes one
trusted coordinator and eventual delivery of the newest event or a full state;
authentication, transport, new-match identity and host migration are outside scope.

`lan_outrun_write/read` define a **196-byte**, versioned, canonical little-endian
state record, independent of struct layout, with all four slots and reserved zeros.
The reader checks exact length, version, ranges, unique grid/places, phase and
participant consistency, elimination stamps, durations and clock invariants,
and leaves the destination unchanged on failure. Event objects are in-memory
rules results; no packet/event wire format is defined.

### Explicit port rules and remaining limits

- **Mid-round leavers:** absent/terminal participants remain out for this match,
  rank below every participant who stayed, and receive zero new points. Earlier
  earned points remain. Existing escape stamps are preserved. Ties among leavers
  use grid order, then stable ID order when no grid remains. If the leader leaves,
  the first eligible stable ID replaces it. With no eligible replacement, abort.
- **Host departure:** abort immediately, preserving existing scores; no migration.
- **Simultaneous escape eliminations:** later stamps rank before earlier stamps,
  current winner first; equal stamps use ascending grid order. The accepted trace
  did not establish the exact simultaneous-elimination tie policy, so that tie
  break is a port rule. Timed ranking uses accumulated lead time then ascending
  grid order as in the accepted trace; settlement retains its winner as leader.
- **Shared seed lifetime:** the port owns the shared seed, advancing it once per
  new round with `0x43C140`. Shuffle uses seed XOR `0xE59314F2` and the traced
  n-1 random-index swaps (`0x5F9339–0x5F9393`); shuffled *grid values* are assigned
  in stable participant order. District selection uses seed XOR `0x1FE6D397`,
  old-seed modulo `0x7FFFFFFF`, then low two bits (`0x4FEF50`). Initial selection
  uses the same district helper. Exact retail initial/round seed ownership and
  advance schedule remain open, so identical retail district sequences are not
  claimed. Ten repeat draws fall back to the next numbered district, ensuring
  the required strict no-repeat property.
- **Numeric limits:** scores saturate at `UINT32_MAX`; clocks and revisions refuse
  to wrap. These are port representation rules, not retail overflow claims.

Validation covers 2–4 participants; individual and vertical/imperial escape
boundaries; handoff/back, equal candidate scores and exact lockout boundary;
leader/host departures and no re-entry; expiry during lockout and equal lead
clock ranking; target victory and tied totals continuing; all four districts and
1,000 round transitions; strict malformed/truncated state rejection; and 40,336
exhaustive event-order permutations with repeated delivery (including old-round
events after a new round). No game, fastbuild or peer executable was built/run.

## Room and transport follow-up (step 2)

- LAN mode 8 is now `LAN_RACE_OUTRUN`, independently of the single-player
  `N2_RACE_*` enum. Protocol **13** adds numeric target/minutes to `LanRace`.
  The LAN carousel replaces Free Run with Outrun after URL
  (`0x4B2D60–0x4B2F82`), using icon `0x086C74CB` and label `0x613D3106`
  (`0x4B2F5E–0x4B2F6F`). Single-player entries and kind mapping are unchanged.
- Points label `0x81CAA8E6`, Unlimited `0x2F8344EA`
  (`0x4B3646–0x4B3676`); time label `0xFE407A18`, None `0x53B157FC`,
  minute unit `0x542110C3` (`0x4B36F6–0x4B3745`). Creation defaults to
  10 points and no time limit. There is no track page, lap row or traffic;
  the host chooses a district in 4091–4094. Common password rows remain.
- `0x4A2A18–0x4A2AC7` supplies the points/time labels and numeric formatting
  for the game-info presentation. **Port layout:** its four node names are
  absent from the installed `PC_OL_GameRoom.fng`. The room instead uses its
  authored Laps/Direction rows for these values, restoring both labels and
  values when changing away from Outrun. The room's ordinary course/direction/
  lap setup is `0x4E464D–0x4E4703`; retail itself gives Outrun N/A laps
  (`0x4E46C2–0x4E46FE`). This layout adaptation is not a retail-layout claim.
- Host snapshots carry the complete canonical 196-byte rules state, a stable
  compact-participant-to-room-slot map, and the latest eight non-clock event
  notices (revision, round, tick, kind, participant). Each host envelope has a
  monotonic sequence; Outrun guests reject repeated/older envelopes and rule
  revisions, including packets from the previous district or room configuration.
  Rule state always recovers exactly upon receipt of the latest full packet.
  A maximal six-pose envelope plus full journal is **1043 bytes**; four racers
  with the two empty room slots require **913 bytes**, below the 1200-byte cap.
- The documented `lan.h` adapter takes one host sample step per 60 Hz race tick.
  Call `lan_outrun_units` before Start for the host's shared metric/imperial
  escape rule (metric by default). Read state, poll event notices, consume a
  district-load request, call `lan_loaded`, and follow the existing loading /
  all-loaded / countdown / race states. Each district bumps the race revision
  and clears loaded/pose/terminal flags; old loaded reports cannot release the
  next countdown. Results occur only when the match ends or aborts.
- Events are a bounded presentation journal, not an unbounded replay log. If
  more than eight non-clock notifications pass unread/undelivered, polling
  reports `resync`: refresh from the complete state. Clocks come from that
  state. Readers polling normally get each retained notice once, despite loss,
  duplication and reordering. Leavers never re-enter this match; sparse room
  slots keep stable identities. Host loss aborts with the existing lost-room
  reason and a final host-left notice; there is no host migration.

Validation: socket-free transport tests cover every points/time combination
broadcast to four peers, three rounds to target, district changes, stale loaded
reports, truncated/duplicate/reordered snapshots, journal overflow recovery,
maximal pose packets, sparse slots, guest departure/no re-entry, host loss and
ordinary modes. Front-end tests exercise LAN-only ordering, option cycling,
authored room/options bindings, Change Event in both directions and the real
menu Start action. Loopback scenarios in `tools/lan_test.c` add three rounds,
a mid-round guest departure and host departure during a new match; those socket
scenarios are provided for the owner's run, not executed here.


## Game integration follow-up (step 3)

- `main.c` delegates to `lan_outrun_game.h`, `lan_outrun_world.h` and the
  race adapter. The room Start action now launches normally. No wire or rules
  changes. Each coordinator simulation tick samples the final local/remote
  simulation poses; only the host steps the rules (`0x60B195–0x60B1A9`).
  Local vertical velocity is measured between race ticks; remote vertical
  velocity uses the existing pose field. Display interpolation never feeds rules.
- Districts use the installed forward numbered markers, with their heading and
  the existing ground-support query. Inspection found all four events' markers
  in `ROUTESL4RA/TrackPosMarkersAll.bin`; no coordinates are copied into source.
  The shared shuffle/front-leader grid (`0x5F9339–0x5F9437`) selects those exact
  slots, without the ordinary AI route/grid search. There are no checkpoint
  finishes, AI opponents, traffic, lap-knockout or URL tournament collectors.
- Every peer consumes district-load requests and enters the ordinary launch,
  residency, loaded barrier and countdown again, retaining the match and room.
  Settlement/next-district events (`0x6095F0–0x609726`) supply round notices.
  Match end and lost-host abort are handled per frame, even when no further
  race tick is due. Departed names/cars are retained for results; host migration
  is not added. Quitting uses the ordinary network quit-to-room/list path.
- **Road-reference assumption:** nearest authored free-roam segment within 30 m
  approximates `0x5DD360`, with the segment tangent for `0x401B20`. The port's
  `AiRoadNet` has no heights: reference Z uses car Z. Passing on stacked roads
  and exact retail road ownership remain unverified. Missing road data disables
  passing, while the independent 3D escape test continues. Scalar velocity and
  pitched heading come from the same simulation pose, not a racing-line score.
- **Presentation adaptation:** reuse the single-player getaway distance/bar and
  green/red treatment (`0x4F8823–0x4F896F`, `0x4DACC9–0x4DAEF8`). A chaser's
  gap is to the designated leader (`0x5FC551–0x5FC5AE`); the leader's bar uses
  the nearest live challenger. Existing lap/time text rows show total points
  and time remaining; None hides the clock. Participant rows show names/gaps in stable ID order; live ranks are omitted.
  The lead message is its own HUD object, `Out_Run_Message` (`0x798D3C`), and plays its `ZoomIn` script
  (`0x790968`) once when the player gains or loses the lead (`0x4DACD7–0x4DAD14`, `0x4DAE60–0x4DAEA5`);
  the starting leader hears it before the start (`0x4DADB2–0x4DADEA`). Players who left have no row.
  Captions use installed keys: points `0x70802830`, lead/trail `0xBFD1936F` /
  `0x9B2AF3C7` (selected at `0x4DACF5` / `0x4DAE86`), round/match win/loss
  `0xDC089C64` / `0x5D1621B2`; host loss `0x18DAEA6D`. Reusing those captions
  does not establish retail multiplayer message scheduling or layout parity.
- Results reuse the authored participant rows (`0x4EA51A–0x4EA532`): place,
  retained room name, car and total points. **Port presentation rule:** leavers
  follow live participants; points descend; ties use final round place then ID.
  The unchanged rules decide victory, including tied totals continuing.
- **Omitted/untraced:** district boundary enforcement/names; multiplayer-specific
  live clock/points positioning/ranks, eliminated/spectator UI and controls, dedicated
  round-number/overtime messages and their scheduling, exact final tie/leaver
  presentation, and any separate results-to-room animation. No authored layouts,
  coordinates, extra messages or gameplay switches are invented for these gaps.

### Headless validation and manual game test

`make lan-outrun-test` now also runs the game bridge test (C99, warnings as
errors, UBSan). It exercises 2–4 participants with sparse room slots; initial and
continuing shared grids; three district loads and the normal loaded/countdown
barrier; notices, points/optional remaining clock and final standings; guest
leave/no re-entry and host loss without another simulation tick; road projection
and the stand-in effects. With `OPENUG2_DATA`, it also reads shipped district
markers and free-roam roads. Socket-free room/transport and ordinary race adapter
regressions remain separate targets. These do not establish window/runtime parity.

For the lead's run, use separate terminals from this worktree:

```sh
. ../env.sh
export TMPDIR="$PWD/build/scratch"
make lan-peer
./nfsu2 "$OPENUG2_DATA" --menu
```

In the real game create a LAN Outrun room: maximum 4, target 30, time None
(or 2 minutes to exercise expiry). Before pressing Start, run each stand-in in
its own terminal with the same environment:

```sh
PEER_NAME=Runner EFFECTS=away build/scratch/lan_peer GOLF 600
PEER_NAME=Trailer EFFECTS=behind build/scratch/lan_peer GOLF 600
PEER_NAME=Leaver EFFECTS=leave LEAVE_TICK=180 build/scratch/lan_peer GOLF 600
```

`away` moves 60 m/s ahead relative to its reference car; `behind` remains at
its authored grid; `leave` follows its lane until tick 180, then leaves. Expect
an individual elimination, retained scores, a different district with the winner
in front, another loaded/countdown barrier, then points results at the target.
No round-duration override is added: `away` gives roughly five-second escape
rounds when the reference car stays still. For two/three-player checks launch
only one/two stand-ins. For guest-side loading and host loss, start this host
stand-in instead, join it from the real game, drive past/away, then stop the
host during a subsequent round and check the existing lost-room/results path:

```sh
OU_POINTS=30 OU_MINUTES=2 PEER_NAME=Coordinator EFFECTS=behind build/scratch/lan_peer GOLF 600 0 4091 1
```

Validation completed: `../re-tools/fastbuild.sh "$PWD"` returned **0**, with
only the three existing `main.c` path-format truncation warnings;
`make lan-outrun-test fe-track-test race-options-test` returned **0**.
The socket-free room/transport/race-adapter targets and the existing HUD race
unit test passed. `lan-peer` built without warnings and was not executed.
No game or socket scenarios were run for this integration.
