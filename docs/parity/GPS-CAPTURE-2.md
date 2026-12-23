# Second GPS capture (2026-12-19)

The owner recorded a career start, a circuit selection, a wrong highway turn,
a highway U-turn, and arrival. The trace was streamed through the apitrace
reader in `re-tools/trace`; it was not unpacked to disk. The numeric-only
[poses](data/gps2-poses.csv) cover the visible drive, frames 1466–4595. An
empty position means the car transform could not be reconstructed; an empty
heading means the arrow was not reconstructed. There are 284 missing positions
and 2295 recovered arrow headings. The isolated purported pose at frame 4641
was discarded: it was 871 m from the previous stationary pose after the game
had exited the driving view. No positions were interpolated. The reusable streaming decoder is `tools/gps_capture_stream.py` (it needs
the external `atrace.py` reader); postprocessing inserts blank rows for missing
frames and removes the isolated post-drive false pose. The main render
target was chosen per frame by the count of road draws; road, car and arrow
shader constants were decoded as in the earlier capture reconstruction. World
positions near the airport agree with the known spawn. The heading is the
world yaw of the arrow's local -Z axis, not the car's heading.

The stopped position at frames 4493–4595 is (718.62, -506.82, 12.00). The
career data identifies `STAGE_0_CIRCUIT_1`, locator `EV_35`, at (719, -505),
with an 8 m square zone. The locator is also shared by later-stage events;
the stage-zero event is consistent with the owner's account and career data.

| Frames | Observation |
| --- | --- |
| 1804 | Initial career arrow at spawn: 73.69°. |
| 2766–2846 | Arrow last present at 2766, absent from 2767; reappears at 2846 at (1697.03, -886.78), 75.28°. This is consistent with the circuit selection. Frame 2845 has no recovered pose. |
| 2846–3355 | Initial circuit route heads north, then west. |
| 3369–3730 | Continued west and onto the wrong-turn approach; arrow changes from about 180° to -15°. |
| 3749–3890 | Highway reversal: x falls to about 605 at frames 3850–3855, then increases. Arrow remains approximately eastward, -35° to -27° during frames 3830–3890. |
| 3891–4419 | Return east, followed by the approach to the event. Last recovered arrow is frame 4419, at (736.61, -428.83). |
| 4455–4595 | At frame 4455 the car is at (718.78, -497.79, 12.27); by 4493 it is stationary inside the event zone. The 4420–4454 gap prevents identifying the exact arrival frame. |

These intervals describe the observed drive, not an enumeration of retail
recalculations. The arrow rotates smoothly and the pose-only extraction does
not include the minimap route geometry; it cannot distinguish each route
redraw from a normal change of turn cue. In particular it cannot establish a
recalculation trigger distance or time. The owner observed several redraws,
but their exact frames remain unresolved.

## Offline comparison

`tools/gps_capture_compare` used the event zone center (719, -505) and
1/30 s per frame. The start input is frame 2846, after selection. On every
missing pose the tool resets its route and bearing state, so these results do
not reproduce uninterrupted runtime behavior across the gaps. The arrow is
rate-limited, and an instantaneous direction mismatch is not by itself a
route-choice mismatch.

The experimental `src/gps_retail.c` from the local retail-routing branch
was also run with `tools/gps_retail_capture_compare.c`, its branch search, and
the same sampling, bearing, and retry policy as the comparison tool. That tool
requires the branch's `gps_retail` and `road_sectors` source and headers. The original search, before the goal-test correction below, found no route to the exact zone
center (719, -505, 12), so its comparison uses the on-road approach pose
(718.78, -497.79, 12.27), 7.2 m away. This is a different goal and the search
is an incomplete retail model; it is not an exact retail replay. The port
comparison uses the actual zone center. Values below are median absolute
angular error and samples within 15°, with counts shown explicitly.

| Frames | Current graph | Experimental retail network |
| --- | --- | --- |
| 2846–3046 | 1.4°, 180/201 | 1.3°, 180/201 |
| 3052–3355 | 5.3°, 256/301 | 9.8°, 161/301 |
| 3369–3730 | 12.9°, 186/350 | 6.2°, 279/350 |
| 3749–3890 | 171.5°, 0/133 | 5.4°, 73/73 |
| 3891–4103 | 165.9°, 6/213 | 25.6°, 31/213 |
| 4121–4419 | 4.1°, 187/225 | 4.2°, 209/225 |
| 2846–4419 | 9.8°, 815/1423 | 6.2°, 933/1363 |

At frame 2846 retail points 75.28°, the current graph 70.35°, and the
experimental search 70.52°: all initially choose north. At frame 3749 retail
points -14.64°, the current graph 147.41°, and the experimental search
-18.56°. At frame 3891 the corresponding values are -27.81°, 144.65°, and
-34.33°. The experimental search has fewer samples because it cannot solve
some starts after a pose gap. The large current-graph discrepancy on the
highway is consistent with a different choice, but state resets, the goal
proxy, and lack of route-redraw data preclude attributing it to a particular
retail trigger or U-turn rule. No routing rule was changed on this evidence.

## Follow-up: actual zone goal and both captures

The experimental router and road-sector loader are now in `src/gps_retail.c`
and `src/road_sectors.c`, but are not connected to free roam. Static inspection
of the retail search shows that `0x4202b6–0x4202c3` calls `0x413250` for
its goal test. The latter calls `0x40cd00` and `0x40ce90`: the target must
be within the road's lateral widths and between the preceding segment's
length behind the node and the current segment's length ahead. If there is no
preceding segment, the current length is used for both sides. The target's
height must be within 4 m (`0x413286–0x4132ab`). The earlier model only
accepted the forward half. Both experimental searches now use these bounds;
`gps-retail-goal-test` checks the preceding length and height limit.

With the actual zone center (719, -505, 12), the second capture yields the
same per-segment figures and sample counts shown above for the experimental
network: its initial direction agrees, and the 3891–4103 median error is
25.6° (31/213 within 15°). Frames 3749–3890 provide only 73 of 133 possible
samples because some solves fail after pose gaps. Recalculations remain
unresolved without route geometry. Thus even this comparison does not prove
that the redraw choices match retail.

For the first capture, the exact lot goal height was not recovered. The
experimental search finds no route for (-725, -887.7, 18.7), using the last
arrow position's height as a provisional input. With the last recovered
on-road arrow position (-693.8, -912.6, 18.7) as a clearly different proxy,
frames 1903–2169 have median error 165.0°, 0/231 within 15°; at frame 1903
retail points 73.69° and the model -85.57°. Over frames 1903–3579 the median
is 16.0°, 734/1529 within 15°. The proxy and missing goal height limit the
conclusion, but the experimental model fails the requested first-capture
initial-direction check. Its connection costs and goal selection are not yet a
complete retail implementation. It therefore remains offline rather than
replacing the existing GPS API.

## Start direction: seed along the car heading (2026-12-20)

**Wrong (corrected 2026-12-23).** Retail seeds both start directions
(`0x422dad-0x422ec9`). The heading rule below only looked right because the
heading proxy was the later driving direction; at the car's real start heading
(-0.178) it allows only south, for the circuit too. The route differed because
of the career road closures and the connection cost. See "Career route" at the
end. The text below is kept as the record.

Both captures begin with the car parked at the airport spawn (1695.1, -883.6)
facing north, and in both retail's first route leaves northward. With both
start directions seeded, the experimental router chooses north for the circuit
(north 1827.9 against south 2079.8), but chooses south for the car lot goal (-723, -913, 17)
because south is shorter there (3211.5 against 3861.4). Plain length therefore
cannot produce the first capture's choice. Seeding only the start direction
that agrees with the car heading reproduces both captures.

`gps_retail_set_heading()` (`src/gps_retail.h`) enables this. Direction 1 runs
along the segment vector, and a start direction whose dot product with the
heading is negative is not seeded. `gps-retail-goal-test` checks the rule both
ways on a straight sector. In the offline check below, heading was the
displacement to the first pose at least 5 m away after each solve. That is a
proxy; the game would use the car yaw. Median absolute error and samples
within 15°:

| Capture, frames | Both directions | Heading seed |
| --- | --- | --- |
| 1, 1903–2169 (start) | 165.0°, 0/231 | **5.0°, 231/231** |
| 1, 2170–2600 | 16.4°, 183/421 | 8.4°, 225/421 |
| 1, 1903–3579 | 15.7°, 748/1529 | **6.3°, 1016/1518** |
| 2, 2846–3046 (start) | 1.3°, 180/201 | 1.3°, 180/201 |
| 2, 3369–3730 | 6.2°, 279/350 | 7.9°, 224/350 |
| 2, 3749–3890 (U-turn) | 5.4°, 73/73 | 6.5°, 50/73 |
| 2, 2846–4419 | 6.2°, 933/1363 | 7.2°, 855/1363 |

The small capture-2 losses fall around the wrong turn and U-turn, where the
future-displacement proxy is a poor heading while the car reverses. This is the
first rule that matches the initial direction of both captures. The retail
code that seeds the search has not been located yet (the setup at
`0x420230–0x420258` is the distance heuristic, 99999 = `0x47c34f80` when
unset). The rule is therefore behaviourally derived, from two captures.

### In-game status (2026-12-20)

The retail search is wired into free roam (`src/main.c`, before the graph router) but
finds no start in the `worldmap_gps` gate. The gate car stands in the car lot at
(-727.6, -876.6, 17.8), 34.6 m from the nearest RoutesAll segment (5749, centre
-737.5,-909.8). The search seeds only a segment that contains the start within
5 m, so every gate solve falls back to the graph router (logged as `GPS retail
router: no route, graph fallback start=...`). Both captures started on the road,
so the offline comparison did not exercise this case. Retail must project an
off-network car onto the network somewhere. That lookup has not been found yet
(0x413440 is a copy constructor, not it). Next: locate retail's start-segment
lookup for off-road positions rather than widen the 5 m tolerance by eye. Not
landed.

Leads for the off-network start lookup: callers of the lateral-bounds helper
`0x40cd00` / longitudinal helper `0x40ce90` other than the goal test are
`0x40f2fb/0x40f307` (function 0x40f180, which has a 0x368-byte frame and is called from 0x4115b8, 0x4115e4 and
0x5ef0d0; it compares against constants 0x78378c, 0x7d7d3c and 0x784e8c after
the bound tests), `0x413729/0x41373e`, and single-helper callers at 0x41884f, 0x41afc6,
0x41b033, 0x41b347 and 0x41b96e. Function 0x40f180 is the first one to inspect.

**Resolved (2026-12-20):** `0x40f180` is retail's road locator. Its caller
(`0x4115b8`) first calls it with flags `|0x28c0`, which require the bound tests and a 4 m height
check (0x78378c); `0x4115e4` then retries with the car's own flags. Candidates
are ranked by the `0x5d4410` segment distance and must be under 90 m
(0x784e8c). `find_seed()` in `src/gps_retail.c` now uses a containing segment
first, otherwise the nearest segment under 90 m. From the gate's lot start, the offline
router now finds a route to the circuit (2057 m, 126 steps).

## Career route (2026-12-23)

The port now does what retail does, and the in-game router is this one.

- Road closures: the `0x3414d` records of `PathsFreeRoam.bin` whose names
  contain `BARRIERS_CAREER<stage>` are active (`0x57826a-0x578296`,
  `0x5d5010`); the search does not cross them. Stages 0-4 have 11, 11, 5, 4
  and 5; outside a career none are active.
- Both start directions. A connection costs the displacement projected on the
  travel direction (`0x40cbc0`, used at `0x41ad85` and `0x4203b3`).
- Goal: the integer x,y,z at +20/+24/+28 of the `0x3414a` zone record (read at
  `0x5294bc`): car lot (-723, -913, 17), circuit EV_35 (719, -505, 11).
- Road file: `RoutesFreeRoam.bin`, the only one the executable names.
- Lookahead: max(100 m, 1.5 x speed in m/s) (`0x40a2a0`).
- Re-solve: when the car is in no segment of the route (5 m margin,
  `0x41af90`, `0x42a5ab`). Waiting for 5 m of movement after a solve that did
  not place the car on its route is a host choice.
- Arrival: under 30 m and |dz| under 4 (`0x42a3b2-0x42a3e2`).

`gps-career-test` replays both captures with the 100 m lookahead (the captures
have no frame times): recorded arrow within 15 degrees on 1529/1544 frames of
the lot drive (before: 915/1544) and 1385/1423 of the circuit (before:
717/1409). Spawn costs: lot 3436.4, circuit 1633.4, both starting north.

Appending the goal to the route line was tried: it changed neither capture,
including the last 15 frames of the lot drive (retail points up to 27 degrees
away from the goal there), so it is only done for a one-point route.

Not established: route existence agrees with retail's search on 286 of 326
sampled queries, mostly differing in areas locked at stage 0, where retail
closes branches. The graph fallback used when no route is found ignores the
closures, and the closure walls are still absent from free-roam collision.
