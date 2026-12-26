# Split-screen world streaming

Static trace and implementation, 2026-12-25. Addresses below are virtual addresses in the installed
`speed2.nocd12.exe`, PC 1.2 examination image, **not** a console executable or a runtime observation.
Read with `../re-venv/bin/python -P ../re-tools/dis.py`, `xref.py`, and `str.py`.
Context: [M11](M11-SPLIT.md), [M12](M12-LAN.md), [scenery visibility](SCENERY-CULLING.md).
The PC executable has dormant two-position machinery; this does not establish a reachable stock PC two-player mode.

## What the executable establishes

- **Two independent streaming positions, not a midpoint:** `0x5e5300–0x5e538c` iterates exactly two slots,
  beginning at manager `+0xb0`, stride `0x5c`. The enable byte is slot `+0x14`; each enabled slot goes through
  `0x5e4f20`. Its `+0` source index, if nonnegative, selects a source through `[0x890080]+0x1c`;
  source `+0x60/+0x64` and `+0x70/+0x74` supply position and a prediction vector (`0x5e4f2b–0x5e4f50`).
  Otherwise the stored slot position is used. **Not found:** the binding that enables both slots for the two
  human cars in console split screen. The source array's exact class is not established by this trace.
- **Position predicts section demand:** `0x5e4f53–0x5e501f` calculates vector length, constructs a predicted point,
  and looks up its zone through `0x5e00d0`; `0x5e50dc–0x5e50f6` falls back to the current point's zone.
  The constants' complete units/policy are not decoded here. `0x5e5300` records the resulting two section ids;
  `0x5e7af0–0x5e7bea` installs both and calls `0x5e5110`.
- **Union with per-position ownership:** `0x5e5110–0x5e520a` marks common sections for both slots, including
  2500, 2400 and 2600. `0x5e5220–0x5e52ce` walks both selected ids at stride `0x5c`, obtains each zone's
  required list (or `0x5dff50`, capacity `0x180`, at `0x5e52dc–0x5e52ec`), and calls `0x5dacb0` with slot 0/1.
  `0x5dad27–0x5dad8d` adds a section to one shared resident array only once, ORs `1 << slot` into section `+0xb`,
  and accounts pending count/bytes separately for each slot. This is shared residency with two demand sets.
  `0x5e8706–0x5e871d` connects demand updates to loading; `0x5e6a70` advances loading states.
- **Each view selects its own visible sections:** `0x5e96b0–0x5e96c8` obtains the zone from the supplied view's
  camera position, not a global first-player position. Its list and resident 2600–2699 are selected starting
  at `0x5e9724`; outside zones the fallback accepts section id modulo 100 below 10 (`0x5e96f7–0x5e9718`).
  Per-placement cell bits/flags/model/size are applied by `0x5d6570`; see SCENERY-CULLING.md.
- **Detail/distance facts, not split-specific reductions:** main view type 1 gets 15,000 m at `0x5c7f01–0x5c7f14`.
  Projected size is computed at `0x5d64d0`; other view types can select other models (`0x5d6b8b` and the scenery notes).
  **Not found:** a proven split-screen draw-distance multiplier, LOD reduction, traffic-count reduction, or memory budget.
  Neither the port's 600 m budget nor its four-traffic helper is claimed to be a retail measurement.
- **Separation enforcement not found:** no proven human catch-up, distance reset, maximum separation, or far-behind
  race-ending rule was identified. The traced streaming paths select resources; they do not move either car or end a race.
  This is a bounded negative search of those paths, not proof about the complete console race implementation.
  `str.py 7a51e4` confirms the section-name formatter `%c%d`; no separation rule follows from those names.

## Implemented policy

`main.c` retains player one's original 1400 m disc, 400 m movement trigger and snapped target. A second local player
adds an independent disc with the same radius/trigger. A detached job captures both targets; either target becoming
obsolete rejects its result. Streaming continues while player two finishes after player one. No separation-distance
limit, midpoint focus or leader preference remains in the production path.

The instance builder emits the original primary pass in its original file/section/placement order, then appends the
second disc's additions. Bounds overlapping both discs appear once. Ground prototypes retain their existing global
pass; instanced ground follows the same union as scenery. Event-group filtering and model choices are unchanged.
BUN collision reads the union of two selection boxes, without loading the rectangle/corridor between them, preserves
source order and builds one query index. Both drivetrain sources already point at the shared current scene/collision
owner. Activation checks current support for both cars. Lights/flares were already bundle-wide: no duplicate light load.

Each main view recomputes its own authored section/cell visibility before drawing, including on bundles where the
single-player default only culls offscreen views. The two passes reuse the existing eye storage sequentially.
No extra draw distance cap is applied: none was found in the original. Single-player visibility settings are unchanged.

**Port choice: limit and safe hold.** Both areas together may hold 320 MiB of mesh payload (`WINST_UNION_BYTES`), counted before identical meshes are
shared. A census of all 63 Circuit, Sprint and Street X courses, every pair of 400 m centres on each course's own nodes, needs at most 301.6 MiB (event 4107,
centres (-1600,1200) and (0,-800)) and 230.1 MiB for one player, so the limit is a safeguard and is not reached there. An earlier rule, twice player
one's own area, would have refused some separation on 33 of the 63 courses and then held both cars. It does not impose a new limit on single-player loads.
A secondary overflow rejects the entire detached candidate, logs required/budget bytes, and keeps the complete active
world. Failure is remembered until either target changes. Allocation/upload/support failures likewise keep the old world.

Before either local drivetrain advances, the split-only coverage guard includes that tick's travel (host velocities
are metres per tick). A car approaching the active 933 m interior stops and resets drivetrain velocity, rather than
running out of the resident disc. The existing 67 m safety margin plus 400 m loading margin remains outside this guard.
A completed load permits movement again. At persistent exhaustion either or both cars can remain held; player one is
first in allocation order, but the atomic swap does not discard player two's supporting world to let player one continue.
No catch-up teleport or race-ending rule is invented. This hold behavior is our choice, not established retail behavior.

Preparation still uses one worker and one immutable active grid. Both discs share one texture binding/upload/collision
finish sequence, with the existing per-frame quota; there is no second synchronous player-two load. Retirement keeps
the existing sliced path. No new frame allocations were added outside the existing loading/render-buffer growth paths.
With no second player, the original trigger, worker choice, finish quota, primary walk, resource ordering and activation
schedule remain the same; the extra selection pass and movement guards are inactive.

## Memory census and limits

`make split-stream-audit; ./build/split_stream_audit /path/to/TRACKS` runs CPU loading only. It scans GLOBALB's
classified Circuit/Sprint/Street X Paths files, selects the longest Circuit by authored length, and finds the greatest
pairwise XY node separation on each supported course. Linear route segments cannot have a larger diameter than their
endpoints. Positions below are snapped to the production 400 m grid before loading, radius 1400 m, own event group.

Installed data, 64-bit build; CPU columns are retained mesh payload after production dedup and BUN wall emission.
They exclude source archives, generated boundary arrays, grid/visibility/allocator overhead, shared texture cache, partial uploads and retired owners.
GPU columns are **one-copy 36-byte vertex plus u16-index projections**, not measured renderer/driver allocation;
debug batches and batching duplication can add memory. These figures are not a total-process/iPad peak claim.

| Request | Player-one CPU bytes | Union CPU bytes | Added CPU | GPU payload projection P1 → union |
| --- | ---: | ---: | ---: | ---: |
| Longest Circuit 4062, authored length 7835 m; diameter 1640.224 m; centres (-800,2000), (-2400,2400) | 100,242,712 | 113,525,820 | 13,283,108 (12.668 MiB) | 131,129,124 → 147,990,096 |
| Greatest supported-course separation, Sprint 4106; diameter 5215.770 m; centres (-2800,2400), (1200,-800) | 63,200,038 | loads since the limit is 320 MiB | not re-measured | not re-measured |

4062's union has 38,889 scene meshes, 56 vista meshes, and 29,620 selected BUN polygons (P1 alone 25,643).
All loads retain 2,228 lights and 2,120 flares. The farthest request needs about 151 MiB before sharing and now loads; memory on the iPad is not measured.
A moving resident may coexist with a candidate and a retiring owner, as before; union residency increases those
payloads too. Total peak CPU/GPU memory and frame times on iPad remain **unmeasured**.

## Checks

- `make split-view-test world-instance-test world-resident-test ug2-track-collision-test scenery-cull-test`: pass.
  Near/overlapping, distant and opposite-side selections, primary order, duplicate suppression, exact budget boundary,
  rejected-prefix cleanup, retained active owner, independent coverage guards and single-player selection are covered.
- `world_resident_test /path/to/TRACKS STREAML4RA`: synchronous/worker CPU geometry agrees for both one- and two-disc
  jobs; active ground remains queryable throughout preparation. No graphics context is needed.
- A read-only HEAD/current instance-loader comparison at (0,0), (-800,2000), (-2400,2400) gives identical hashes
  for ordered single-player mesh payload/material/provenance, selection statistics and live placement visibility records.
  Unused/padding bytes are excluded. This does not claim measured wall-clock timing equality.
- `. ../env.sh; ../re-tools/fastbuild.sh "$PWD"`: rc=0; final incremental build has no warnings. Earlier compilation
  also reported three pre-existing main.c path-truncation warnings; the instance test retains its existing signedness warning.
- No game process, console runtime, device test, renderer capture, race playthrough or device stutter measurement was run.
