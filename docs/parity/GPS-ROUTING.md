# Free-roam GPS routing

Addresses refer to the unpacked `speed2.nocd12.exe` image. These are static
observations; the unresolved parts below are not claims of port parity.

## Search and graph

The destination request at `0x529480–0x529502` calls `0x413120`, which calls
`0x40c440`. An idle search object receives the target at `+0x30/+0x34/+0x38`
and state words `+0` and `+4` are set to 1. The dispatcher at
`0x4268b8–0x4268de` calls initialization in state 1 and search in state 2
when `+0x16d0` is 1. Completion at `0x4268e3–0x4269a5` sets result state
and calls the request callback; that completion is not an arrival event.

The road data consumed by the search comes from chunks `0x34121` and `0x34122`.
The loader at `0x5deb80–0x5debd0` passes `0x34121` to `0x5de1c0`, which
indexes road records by their ID at `0x5de212–0x5de216` into the array at
`0x88a334` and advances by `0x8c + 0x38 * count` at `0x5de21a–0x5de228`.
`0x5debc6–0x5debe4` registers `0x34122` records at `0x883db0`, skipping a
four-byte payload prefix and counting 32-byte records. The road-node accessor
`0x5d43c0–0x5d4405` reads indices at node offsets `+0x1c/+0x1e` and resolves
them against that connection array. `0x41ae67–0x41aeef` uses that accessor
while generating search successors; `0x5d8a40–0x5d8a60` resolves a node's
road through `0x88a334`. The port reads these chunks from
`TRACKS/ROUTES*/RoutesFreeRoam.bin` in `src/ai.c`; its geometric junctions are
additional port assumptions, not established retail links.

The open list is sorted on candidate `+8 + +0xc` at `0x40c4d0–0x40c53d`.
`0x420230–0x420252` sets `+0xc` to planar Euclidean distance to the target.
`0x41ad85–0x41ad94` and `0x4203b3–0x4203c6` add the directional projection returned by `0x40cbc0` to `+8`. The latter
projects the XY displacement onto a direction vector (`0x40cbce–0x40cc36`);
it is not simply the 3D Euclidean edge distance used by the port.
More precisely, `0x40cbc0–0x40cc36` takes the dot product of the XY
displacement from the current node to the next node with a direction vector.
For its zero direction argument the vector comes from signed node words
`+0x18/+0x1a`, each multiplied by the runtime value at `0x81e7fc`. For a
nonzero argument, `0x401aa0–0x401b1b` negates those words from the preceding
node, or from the current node if there is no preceding node. This projection
is added both for a branching successor (`0x41ad85–0x41ad94`) and for a
selected connection (`0x4203a7–0x4203c6`).

When advancing without a selected connection, `0x4203e5–0x420427` instead
adds an unsigned 16-bit node field `+0x10`, divided by 256. In one direction
it uses the current node; in the other it uses the preceding node if present,
otherwise the current node (`0x5d89f0`, `0x401a30`). The scaling follows from
the shift by eight and multiplier `1/65536` at `0x784278`. These are distinct
cost paths; the evidence does not yet establish all conditions and input
fields needed to replace the port's search.
The candidate expansion at `0x422f90–0x423325` checks both open and closed
entries by road node and direction and compares `+8`. The list limits are
159 open and 1279 closed entries (`0x42321d`, `0x423267`).

Road eligibility is selected by bits 11, 25, or 27 of node `+0xc`, according
to the search argument (`0x5d8bb0–0x5d8be2`). Direction and connection flags
are tested at `0x41ae91–0x41aefa` and `0x420319–0x4203d8`; their full
semantics and the complete cost function remain to be established.
The successor test compares connection bit 18 with the current direction;
when they differ, it tests connection type via `0x5dcbe0`, `0x5dcb90` and
`0x5dcc30` before emitting an edge (`0x41ae91–0x41aef4`). These helpers
classify the low nibble or the next nibble for search modes 0, 1 and 2:
respectively `{2}`, `{2}`, `{2,8}`; `{7,8}`, `{7}`, `{7}`; and
`{5,10}`, `{5,10}`, `{5,10}`. The new direction is the old direction XOR
connection bit 23 (`0x41aecd–0x41aee7`). These numeric tests alone do not
establish which values represent one-way streets.

## Corrections (2026-12-23)

Two statements above and below are superseded. Cost is **not** plain distance:
a step along a road adds the segment length, but a connection adds the
displacement projected on the travel direction (`0x40cbc0`). And the start is
seeded in both directions, with no heading rule. The captured north route
comes from the career road closures (`BARRIERS_CAREER<stage>`), which the
search does not cross. The search client's re-solve and arrival rules
(`0x42a360`) are the ones that drive the arrow; see "Career route" in
`GPS-CAPTURE-2.md`.

## Remaining gaps

The result-to-HUD path, rendered node range and line style, recomputation
trigger, arrival radius and arrival/clear event remain unresolved. The port's
proximity joins, Dijkstra costs and runtime thresholds are approximations.

## A second search client

`0x4188c0–0x4188fd` also submits to the shared search object, using its
client's `+0x400` vector as target. Its caller `0x42a360` compares that
vector with the position at the client object's `+4` pointer. When its
`+0x3e4` state is nonzero and both planar distance is below 30 and absolute
height difference is below 4 (`0x42a390–0x42a3d5`, constants at `0x783c54`
and `0x783c58`), it clears that state and calls `0x4131f0` to clear the shared
search (`0x42a3d7–0x42a3e2`). When its route-node selection yields null,
`0x42a5ab–0x42a5b2` requests a new search and clears its local route.
This identifies a search client and its arrival/retry conditions, but the
connection between that client and the world-map GPS callback is not yet proven;
these values must not be assumed to be the world-map arrival radius.

## Result dispatch and HUD gap

At `0x42696e–0x4269a2`, completion translates the result state and dispatches
through the callback object's vtable slot `+0x4c`, passing a result structure.
The indirect call does not by itself identify the HUD consumer or its node
range. The minimap observations in `HUD-MINIMAP.md` identify the map and car
icon, but do not establish a rendered route, one-way display, recomputation,
or world-map destination arrival. The port's ordered graph path is available
in `src/main.c`; its forward-only progress is a port policy, not evidence of
retail draw range.

## Capture reconstruction, SPEED2.trace frames 1903-3579 (2026-12-17)

Method (`tools/gps_capture_reconstruct.py`): on the main render target (1324448) the road shaders f18a832e/6677a798 are drawn with an identity world matrix, so the modal c0..c3 of those draws is the frame's view-projection VP. The last road draw is not reliable (other sections use their own matrices). The arrow core (VS ba242e68, camera-space origin 7.7235 forward / 2.4909 up) gives world = VP^-1 x C; the player car (VS 216c74b1, combined rows c10,c11,c12,c13 with w in 5.5..7) gives the car position. 1544 frames, consecutive-frame jumps <= 7.4 m.

Results:
- The arrow's local -Z yaw follows the direction of travel: median +2.4 deg, p10 -16, p90 +27 (1333 moving samples).
- Arrow world pitch: mean -2.45 deg, sd 1.56, |max| 7.8. It is near level; its correlation with camera pitch is 0.55 and with car pitch 0.04. The port's zero world pitch is within about 2.5 deg.
- Destination: the arrow is last drawn at frame 3579 (-693.8, -912.6); the car parks at about (-725, -888).
- Port router against retail (`tools/gps_capture_compare.c`, goal (-725,-887.7), 1/30 s): 1544 samples, median error 10.3 deg, 878 within 15 deg, p75 48, p90 159.
- Main mismatch, frames 1903-2169: at the start (1695.1, -883.6) retail points 73.7 deg, the way the owner then drives (north to y -586), while the port points -85.7 deg (the opposite way). The port only agrees after its off-route retry, after about 140 m of driving. Shorter 90 deg disagreements of 25-50 frames occur at junctions (2268-2318, 2351-2383, 3271-3295, 3422-3460): the turn arrow switches at a different time.

## Search initialization evidence

`0x413143–0x413157` passes the requesting object's vectors at `+0x60`
and `+0x90` to `0x40c440`, which stores them at search object offsets
`+0x10` and `+0x20` (`0x40c448–0x40c46b`). Initialization at
`0x422c43–0x422c91` computes the dot product of the road node's signed
`+0x18/+0x1a` words with the latter vector and tests its absolute value.
After further eligibility, spatial and height checks (`0x422c97–0x422da7`),
`0x422dad–0x422ec9` creates two candidates for the same node with
direction values derived from the dot-product sign (opposite for a nonzero
dot product). Both are advanced through
`0x420270` and added to the open list. This differs from the port's single
nearest-node start, but does not by itself establish the cause of the capture's
initial route mismatch or the HUD's turn-switch rule.

Port graph check (2026-12-17): from the start pose to the lot, the port's shortest route (south) is 3984 m; the route retail shows (north, via 1748,-679) is 349 + 3785 = 4134 m in the port graph, only 150 m (4%) longer. At the start the car faces -11 deg (east), so both routes begin with a 90 deg turn. Retail's choice is therefore not plain shortest distance on the port graph: candidate causes are retail edge costs (road class/speed weights in the search at 0x420270/0x4201d0) or the two-direction start seeding above. Next step: decode the cost added per edge in 0x420270.

Follow-up disassembly: `0x4201e9–0x4201f2` initializes accumulated cost to
zero; `0x420230–0x420250` sets the separate planar-distance heuristic. The
cost updates in `0x4203a7–0x420427` are the projection and node-length
operations described above; there is no road-class or speed multiplier in
those updates. `0x401a30–0x401a4d` confirms the reverse traversal's node
length is the unsigned word at `+0x10` divided by 256. The executable
evidence here does not identify why the captured route chooses north, or
establish the HUD's turn-switch rule. The port loader currently retains
neither this length nor the direction words, so its geometric graph does not
yet supply the inputs required for those retail cost operations.

## Start seeding, constants (2026-12-17)

- `0x422c86`: the |dot| test compares against `[0x783d48]` = 0.0 (.rdata), so it only drops nodes exactly perpendicular to the requester vector; it is not a heading filter. The scale `[0x81e7fc]` is .bss (set at run time).
- `0x422cad–0x422d72`: the node's `+0x14/+0x16` u16 words ×256×`[0x784278]` (1/65536), i.e. u16/256 m, and `+0x10` give a rectangle; `0x43d410` is called with the requester's along/lateral offset from the node and a 5.0 m margin (`[0x783d3c]`). A start node is accepted only if the car lies inside that segment's rectangle (+5 m), then seeded in both directions.
- Port effect: after the lane-end joins the car's start segment is the same north-south road the port already picks (nodes 4822/6502, x≈1705); both directions are now reachable. The port route south is 3,271 m, north 3,493 m, yet retail goes north. With no heading filter in the seeding, the remaining difference must be in the cost terms (`0x4203a7–0x420427`, directional projection on the node `+0x18/+0x1a` vector) or in a goal node that is not the lot centre. Next: decode those cost terms numerically against the two candidate routes.

## Cost update (2026-12-17)

`0x4203e9–0x42042b`: each step adds the node's `+0x10` length (u16/256 m) or `0x401a30` for the reverse direction; `0x40cbc0` covers the transition at a connection. Cost is plain distance. So with the same graph retail and the port would pick the same shortest route; the start mismatch comes from the graph itself. Retail routes over its road-node network (0x8c-byte nodes with length, widths and direction words), while the port routes over traffic lanes from RoutesFreeRoam.bin. Next: locate and load retail's road-node table, then route over it.
