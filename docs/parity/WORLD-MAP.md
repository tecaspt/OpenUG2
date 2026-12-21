# Career World Map — Task S

## Status and clean-room scope

[observed] Research, the screen module, FE/pause adapters and synthetic tests are complete.
Desktop GL and GLES screen checks and full scratch game builds pass against base2037712.
All ten map captures were reviewed by eye. Exact host patches are supplied separately; live
GPS/arrival gameplay and device validation remain NOT RUN for the orchestrator to perform.
Only installed data and existing OpenUG2 readers were inspected. No game executable or external
recompiled/decompiled code was used. Raw dumps, calibration JSON and PNGs stay outside Git,
in the private reports/worldmap directory. This document records format/identity facts, not assets.

## Package identities and authored layout

[data] FRONTEND/FrontB.lzc contains UI_CareerWorldMap.fng:190 nodes (160 images,17 text,13 groups),
23 resource slots. The package dump has no parse diagnostics. Important node GUIDs and roles:

| GUID | Resource / authored sample | Placement or role |
|---|---|---|
|0xe252e|Track4000_map.tga|centre(-91,22),309×309,zero pivot,identity quaternion,UV(0,0,1,1)|
|0xe5555|U2_Menu_Box_Black.tga|same centre/size; map backing|
|0xdee85|World Map, label0xa0c6ae56|screen title|
|0xdb8e9|Region 1|top region caption, with arrows0xdf163/0xdf164|
|0xe3117|U2_mini_icon.tga|16×16, full UV; authored at(-264,24)|
|0xe3116/0xe3118|U2_Menu_Arrow_layer1.tga|vertical selector arrows|
|0xe3115|U2_SliderBar_Tab_layer1.tga|selector slider tab|
|0xe3114|U2_mini_icon_highlight.tga|32×32 selector highlight|
|0xe3112|U2_mini_icon_backing.tga|32×32 selector backing|
|0xe4eaa and other pool GUIDs|U2_mini_icon.tga|81 full-UV placeholders, mostly authored below the viewport|
|0xe25de/0xe336a|Race Type / Sprint|right-side example event details|
|0xe36de/0xe36dd|Race Status / Completed|right-side example event status|
|0xe25dd/0xe33c5|Distance / XXXXX Miles|right-side example distance|
|0xe25dc/0xe33c9|Previous Time /01:30:04|right-side example time|
|0xe6af6|Select Event, label0xdaac95f9|bottom selection hint|

[data] The map corners are(-245.5,-132.5)..(63.5,176.5) in centred640×480 virtual coordinates.
The static package supplies generic mini-icon placeholders, not class-specific atlas crops:
representative pool/selector images have zero pivots, identity rotations and full UVs.
[data] No events/shops/all filter rows or icon-kind legend are identified in this package. Its
region arrows and event-details panel must not be represented as proven filter controls.
[inferred] Runtime placement of available events/shops, selection, category art replacement,
zoom/pan behavior and icon classification cannot be established from the static package alone.
Unimplemented authored example values must be hidden or replaced with actual values.

## Map art and world projection

[data] Track4000_map.tga resolves to TRACKMAP4000 (texture key0xf7600936) in TRACKS/TRACKMAP4000.BIN,
512×512. The alias is explicit in the existing data reader (hud_asset.c). GLOBAL/GLOBALB.BUN
chunk0x34201 has296-byte TrackInfo records: event ID at+140; float originX,originY,squareExtent
at+172,+176,+180. The unique4000 row supplies:

```
originX = -3425.429931640625
originY =  3287.260009765625
extent  =  5633.16015625
u = (worldX-originX)/extent
v = (originY-worldY)/extent
virtualX = -245.5 +309*u
virtualY = -132.5 +309*v
```

[data] Derived: World bounds are X[-3425.429932,2207.730225],Y[-2345.900146,3287.260010].
Positive worldY goes toward texture top; positive worldX goes right. The model must invert the
same transform for cursor/touch tests, reject nonfinite/degenerate inputs, and bind to the live
map node's authored transform rather than guessing screen offsets. TrackInfo and map art are
loaded at runtime, never embedded. Numeric constants above document calibration only.

[data] Independent controls come from career shops/races plus PathsFreeRoam zone polygons:
UC_CAR_LOT zone centre(-974.037964,412.114166),CRIB_1(654.167542,-101.491867),
EV_68(-888,636),EV_30(1814,-832). Their normalized coordinates are respectively
(0.435172,0.510397),(0.724211,0.601572),(0.450445,0.470652),(0.930105,0.731252).
[data] Spawn-marker positions and zone centres are distinct (e.g. UC_CAR_LOT spawn(-976.587646,
405.059601)); navigation/arrival must use the selected zone rather than confuse it with a spawn.
[data] The rendered shop controls use the actual spawn-marker positions, independently of the
zone-centre destinations used by ch_icons; the two event controls use the locator-zone centres.
[observed] Four rendered controls align with the corresponding map road locations in GL and GLES;
projection/inverse checks recover their world positions within0.001m. This validates registration,
not independent retail input behavior or exact retail category colors.
Existing hand-authored district-name/geography comments are not independent retail calibration.

## Icon snapshot, selection and input contract

[inferred] FeMapIcon carries finite worldXY, explicit event/shop kind and stable data identifier,
plus presentation category metadata. The host supplies only available races/open shops through
fem_open_world_map(menu,icons,n,playerX,playerY,heading); the menu copies a bounded snapshot.
Filtering/selection must preserve identity even for co-located items. HudMapIcon has no ID;
conversion must carry identity during the career enumeration, never guess it from nearest position.
[inferred] Arrow keys/controller D-pad move the cursor and snap to a directional nearby icon.
Touch release on an icon selects it; repeated taps cycle co-located identities. The authored
Select Event caption is a tap-reachable Accept target. Tab/Shift-Tab and pad shoulders cycle the
visible snapshot as an additional selection path. Accept emits the appended
FEM_REQ_SET_DESTINATION request carrying worldXY,kind,id; Back emits FEM_REQ_CAREER_ROAM.
Every screen retains the existing tap-reachable Back adaptation. No teleport or automatic
race/shop engagement is implied. Product controls are inferred adaptations, not observed retail input.
[inferred] Fail closed on a missing/mismatched package, map metadata, texture, required icon or font;
fem_status reports the reason. No replacement native map or invented icon art is drawn.

## Pause and GPS integration requirements

[data] Existing free-roam pause has no World Map entry; Return to World Map is offered by the
race/from_map context. The base adapter also maps Garage to FE_ACTION_WORLD_MAP; this task splits those actions.
TASK-AV 1 withdraws the [inferred] career-free-roam opt-in that this section used to request (the
production host now passes 0 to pause_menu_set_world_map_enabled): [data] calls the retail free-roam
pause's own resume row "Return to Explore Mode" (0x194efa7a plus three siblings), [static] files
`0x5E670A9E` "Return to World Map" as the *race* pause family entry B.1 (SPEC_GUI_ART §2.2) under the
counting rule "Career mode, at most once" (tvg07_pause_entries.json), and free roam is not launched
from the map, so it has no map to return to. Split Garage from Map stays. The map is reached through
the front-end World Map entry. The setter and its injection path remain for the screen check; no
production caller enables them.

[data] The current host accepts GPS worldXY through g_dbg.gps_want_x/y +gps_request. The HUD already
has a GPS selector icon but currently gets a snapped navigation endpoint; the old25m arrival check
also lies inside HUD drawing and does not test career zones.
[inferred] Preserve destination kind/id in host state, revalidate availability, feed the chosen
point to the route request/minimap, clear on entry into the selected zone or race start, and keep
arrival separate from explicit engagement. Exact owner edits belong in WORLD-MAP-INTEGRATION.md.

## Implemented adapter behavior

[inferred] Available events and shops reuse the genuine generic U2 mini-icon pool style, with the
existing minimap legend tints. Unsupported event tint variants use the generic circuit-event tint;
this is not evidence of retail World Map category colors. The player uses the genuine directional
Minimap_Icon_Car art from GLOBAL/InGameCommon.lzc (with a .bun fallback).
[data] The final real-data check confirms that InGameCommon supplies the player texture;
InGameFreeRoam alone does not.
[inferred] Its heading is derived by projecting
the world heading vector, accounting for the reversed mapY axis. Selection uses the authored
highlight sprite's size/color, and textured triangles are clipped to the affine map rectangle.

[inferred] Directional snapping favors nearby icons aligned with the requested direction. Tab/
Shift-Tab and pad shoulders cycle visible choices; repeated taps cycle co-located identities.
The existing Select Event caption is a touch Accept target. Its authored text node is drawn
explicitly because the shared PC view hides console hint strips. No replacement caption art is used.
A lost/hidden window cancels a pending
tap. Accept locks the menu until the host reacts; repeated updates cannot emit another request.
Unbound player/cash, help, region-selector and example status/distance/time widgets are hidden.

[data] The identity set includes all190 objects and is appended after the existing binding sets,
preserving the numeric indexes currently used by Quick Race Car and PostRace. The pause opt-in is
restricted to career free roam and is default-off. It copies the existing retail World Map entry
and confirmation. The unsupported Garage action resumes; it no longer aliases World Map.

## Task S checks and evidence (before host integration)

| Requested check | Result |
|---|---|
|1. Synthetic World Map and existing FE tests|PASS: all requested targets, plus fe-binding-test; GL/GLES real-data screen checks|
|2. Four-point real-data projection PNG|PASS: car-lot/crib spawn markers and two event zones, round-trip within0.001m; captures reviewed|
|3. GL/GLES screen/destination PNGs|PASS: five captures per backend, fresh isolated storage; reviewed by eye|
|4. Every added language key|PASS for both new lookups:0xa0c6ae56 World Map,0xdaac95f9 Select Event; whole audit retains baseline findings|
|5. Full build and unchanged24 warnings|PASS: desktop baseline24 / modified24, exact normalized warning list unchanged; GLES baseline30 / modified30, also unchanged|

[observed] fe-worldmap-test passes with -Wall -Wextra -Werror. Existing fe-screen-test,
fe-polish-test, gui-art-test, fe-garage-test, fe-lot-test, pause-menu-test and fe-binding-test pass.
fe-screens-check passes in desktop GL and GLES. Both full scratch games build with the exact
Main/HUD/Makefile patches in WORLD-MAP-INTEGRATION.md; no production host files were edited.
GLES has six additional pre-existing warnings in unowned renderer/backend code; no new warning
appears in either backend. Baseline and modified warning messages match after line-number removal.

[observed] The full language audit command exits1 on both baseline and modified source: baseline has
31OK,10MISSING,3LABEL-MISMATCH; modified has33OK with the same10MISSING/3LABEL-MISMATCH. No new
missing/mismatched lookup is introduced. Existing findings include non-language asset hashes, so
the global command is not reported PASS. Reports are language-audit-before.log and language-audit.log.

[data] A bounded independent scan found all139 parsed career zones inside the4000 frame.
[observed] The PNG harness reads real UC_CAR_LOT/CRIB_1 spawn markers and two event locator zones
at runtime, projects and inverse-checks them, tests typed request identity/no repeat emission,
renders four controls plus a touch-selected destination, and checks keyboard/touch Back, focus
cancellation and the opt-in pause confirmation. A fresh standalone menu repeats those checks
without a preceding Quick Race visit, proving the screen loads its own map and player art.
The diagnostic controls are independent of career unlock stage; their presence in this test is
not a claim that those later-stage events are available in a new career.

[observed] The following ten final PNGs were reviewed by eye. Paths are relative to the private
project reports/worldmap directory; screenshots are not committed:

- shots/gl/worldmap-control0.png — UC_CAR_LOT spawn marker.
- shots/gl/worldmap-control1.png — CRIB_1 spawn marker.
- shots/gl/worldmap-control2.png — EV_68 locator zone.
- shots/gl/worldmap-control3.png — EV_30 locator zone.
- shots/gl/worldmap-destination.png — touch-selected event, with player at car lot.
- shots/gles/worldmap-control0.png
- shots/gles/worldmap-control1.png
- shots/gles/worldmap-control2.png
- shots/gles/worldmap-control3.png
- shots/gles/worldmap-destination.png

[observed] Resumable artifacts under the private reports/worldmap directory:

- baseline-source, baseline-build.log, baseline-gles-build.log: immutable base2037712 and measured warning baselines.
- build-gl.log/build-gles.log: final full scratch builds.
- prepare-scratch.py: copies project source into external GL/GLES scratch trees and patches Makefile.
- prepare-host.py/main-helpers.c: generates exact Main/HUD preview patches and applies only to scratch.
- run-checks.sh/checks.status/checks.exit: full validation run, final exit0.
- fresh-checks.status: standalone fresh-menu checks PASS in both backends.
- final-captures.sh/final-captures.status: final GL/GLES captures, separate fresh XDG storage per backend, both PASS.
- worldmap.json/fng-map-geometry.json/map-calibration.json/frame-coverage.json: local-only research evidence.

[observed] Initial validation failures exposed the missing player texture import and test timing/
disabled-row traversal assumptions. The final source loads InGameCommon; pause checks now wait
for dialog transitions and navigate by actual selected row. Failed earlier logs remain retained;
only the final successful runs above support the PASS claims.

[observed] Task S ended with host gameplay hooks awaiting integration; the follow-up
below supersedes that handoff status. Task S itself did not edit production host
files. Optional race-return and unproven legend/filter controls remain unimplemented.
Generic icon tints, directional selection and touch adaptations remain inferred;
retail captures would help refine them. Decorative authored left rails remain inactive.

## Host integration follow-up

[data] The production host validates stable destination identities, feeds the existing GPS solver
and minimap icon contract, and clears guidance inside the selected zone (TASK-AV 1: it no longer
opens the map from the career free-roam pause - see "Pause and GPS integration requirements"). The frame/presentation
order from the scene render-scale integration is preserved. Integration base:
760f585, merged by ea0ef0e; implementation checkpoint: d05a429.

| S2 check | Result |
|---|---|
|1. Desktop / GLES / iOS-host builds|PASS: 24 / 29 / 29 warnings; normalized lists match clean baselines|
|2. Original test commands|FAIL overall: 15 of 16 PASS; career-host-check cannot initialize LeakSanitizer under the execution environment's ptrace restrictions|
|2. Separate sanitizer retry|PASS: career-host-check with ASAN_OPTIONS=detect_leaks=0, 107 checks / 0 failures; ASan/UBSan active, leak detection NOT RUN|
|3. Historical reference PNGs|FAIL: both differ; L4RA 137,738 pixels, L4RB 68,200 pixels|
|3. Fresh current integration control|PASS: both S2 PNG files byte-identical to clean 760f585 controls, 0 differing pixels|
|4. Live race/shop GPS and arrival|PASS: 124 / 35-node routes, destination markers visible, both exact-zone arrivals clear guidance|
|5. Career regressions|PASS: S7 career-start flow reaches persisted stage 1; S13 answers Yes and launches event 4311, 5 / 5 log rules pass|

[observed] The 16 original commands are fe-worldmap-test, fe-screen-test,
fe-polish-test, gui-art-test, fe-garage-test, fe-lot-test, pause-menu-test,
fe-binding-test, postrace-test, career-test, career-host-check, hud-minimap-test,
hud-host-map-test, gps-marker-test, game-flow-test and fe-screens-check. The
additional GLES fe-screens-check passes. Five map captures from each backend were
reviewed. The default career-host-check runtime failure is retained in its log;
the separate leak-disabled retry does not turn that original invocation into PASS.

[observed] Current GLES baseline and treatment both have 29 warnings, with identical
normalized text. The older 30-warning baseline had an unused rhi_gl.c parameter
warning removed by the preceding renderer integration. iOS-host is 29 -> 29 and
desktop 24 -> 24, also identical after line-number normalization.

[observed] Historical reference comparisons differ by 137,738 pixels (44.84%, mean
channel delta 1.0) on L4RA and 68,200 pixels (22.20%, mean 0.4) on L4RB. Unmodified
current 760f585 produces exactly the same files as S2 in this environment. The GPU
device directory is absent; an independent context probe reports Mesa llvmpipe,
LLVM 19.1.7, GL 4.5 Compatibility. The historical reference log instead records the
GL 3.3 compatibility request failing and falling back to an implicit context.
[inferred] This is a pre-existing reference/environment mismatch; S2 introduces
no image difference against the current control. The mandatory historical gate
is still FAIL and needs a rerun with the original host GPU path. Reference PNGs
were not changed. No device/system permission change was attempted.

[observed] A live isolated test career opens the map with 18 icons. Selecting race
41837a8a solves 124 nodes / 3295 m; selecting Car Lot be4383fa solves 35 nodes / 833 m.
Both selections show the blue minimap destination marker and road guidance. Moving
into each canonical zone clears active destination, route and marker. The eleven
live captures were reviewed. The explicit --world-map-dev/F8 diagnostic moves XY;
it does not establish physical driving fidelity, and existing fall recovery reset
the test pose between the two legs. Ordinary map selection never moves the car.

[observed] S7 uses the original career-start inputs and automation, stopping at frame
301 after the six-car lot, purchase, crib and stage-0 -> stage-1 transition. The
save inspector confirms stage 1 / 240SX, 2 valid files and 0 refused. Its extended
4201-frame race-completion loop was NOT RUN; the requested career-start flow stops
in stage 1. S13 keeps the original Yes inputs at frames 1000 / 1010, then captures
the active race at frame 1300 and quits at 1301. Both run at 640x480, with fresh
isolated storage, offscreen video, dummy audio and bounded timeouts.

[observed] Reports are under reports/worldmap/s2 outside the repository. Reviewed
captures and evidence:

- live.log, live-assert.status, live.txt: two opens, typed selections, routes, markers and arrival clears.
- live-roam.png, live-pause.png, live-confirm.png.
- live-map-race.png, live-race-selected.png, live-race-route.png, live-race-arrived.png.
- live-map-shop.png, live-shop-selected.png, live-shop-route.png, live-shop-arrived.png.
- probe-roam.png, probe-pause.png, probe-confirm.png, probe-map.png.
- screens-gl/worldmap-control0.png through worldmap-control3.png, worldmap-destination.png.
- screens-gles/worldmap-control0.png through worldmap-control3.png, worldmap-destination.png.
- inv-STREAML4RA.png, inv-STREAML4RB.png: historical gate failures.
- current-ref-STREAML4RA.png, current-ref-STREAML4RB.png: byte-identical current controls.
- s7-lot.png, s7-roam.png, s7-stage1.png, s7-save-inspect.log.
- s13-question.png, s13-yes.png, s13.log, career.status: Yes / engagement order, 5 rules / 0 failures.
- builds.status, tests.status, current-reference.status, warnings-gles.status, warnings-ios.status and context.log.
- career-host-check.log: original LSan failure; career-host-check-no-lsan.log: separate ASan/UBSan retry.

[observed] Source integration and live navigation are complete. The default LSan
and historical-reference gates remain FAIL; rerun both in the normal host execution
context before treating the mandatory suite as fully green. Device checks remain
NOT RUN. Optional filters and race-return remain unimplemented because the core
suite is not fully green. Earlier inferred input/colour choices remain inferred.

## GPS presentation follow-up

[data] Normal guidance uses the 3D retail marker and minimap guidance. The old
2D arrow/distance is opt-in through --hud-nav-arrow-2d. Runtime pose calibration
uses --gps-marker ahead,height,pitch_deg,scale. Current race/pause/front-end state
suppresses the 3D marker before scene presentation.

[observed] The owner-supplied Focus still is fitted at 1280x720: retail bounds
115x79 pixels centred (637.5,201.5); final engine bounds 116x79 centred (640,200.5).
The side-by-side is reports/worldmap/s3/gps-straight-side-by-side.png. Engine
capture is parked; reference speed is 173 km/h. Final defaults are ahead 30 m,
height 12.919865 m, pitch +0.45 degrees and scale 3.905761.
[inferred] Metric distance/scale, turn placement, material interpretation and
bob remain partly inferred. Position follows car heading while orientation
follows the route; the opaque core preserves genuine vertex blue, with the
additive rim drawn first. Turn/bob calibration awaits moving retail captures.

[observed] Builds pass with 24/29/29 warnings with unchanged normalized lists; all nine
requested tests pass, including 104 GPS checks in desktop/GLES and 107 career-host
checks with leak detection disabled only after LSan startup fails. Both live
race/shop legs preserve routes, hide through pause/map, restore on Back and clear
at arrival. GLES half-scale capture confirms scene placement and full-resolution
HUD. All final proof PNGs were reviewed.

[observed] Historical reference shots still FAIL in this software-GL environment;
both shots are byte-identical to current S2 controls. No reference was replaced.
Device checks remain NOT RUN. GPS-ARROW.md contains exact parameters, proof paths,
limitations and requested captures. This supersedes S2 guidance presentation;
routing/arrival behaviour is retained.

## In-game map package (2026-12-10)

Retail uses two different World Map packages:

| Where | Package | Evidence |
|---|---|---|
| Driving (M key / action) | `UI_InGame_WorldMap.fng` (GLOBAL/GlobalB.lzc) | in-game action handler case at `0x606895` pushes the string at `0x799ea4` through `0x555e80` when the game mode word at `[0x8900d8]` is ≥ 4 |
| Front-end career menu | `UI_CareerWorldMap.fng` (FRONTEND/FrontB.lzc) | `0x4af710` loads the string at `0x790d4c` on message `0x0c407210` |

OpenUG2 opened the map only while driving, yet used the front-end package. That's why the build-gate audit saw a full-screen layout where the retail video (15:00–15:02) shows the bordered in-game panel. `fe_worldmap.c` now loads the in-game package.

In-game package nodes (by name hash):

- **Map:** `0x90fe80f3` (`Track4000_map.tga`, 352.75 square at 116,6). The map art is overridden with TRACKMAP4000, as before.
- **Icon template:** `0x2c225880` (`Minimap_Icon_Circuit.tga` 10×10).
- **Selector:** `0x4f649313`/`0x4f649314` (`Minimap_GPS_Selector.tga` 50×50).
- **Legend car icons:** `0x7e34c30f`/`0x83f0594b`.
- **Art source:** the selector, car and icon art come from InGameCommon.
- **Template pools:** these sit below the 480-line frame (pos y ≥ 270) and are hidden. The code-side "Event Handler" text `0x47ff4e7c` is hidden as well.
- **Rows:** 14 category rows, `Data_01`…`Data_14` (text `0xa14856cb`… / `0xca53305b`…). Their icon column is `0xa148528a`… and their check column `0xa1484e49`…. The list constructor at `0x4e13c0` seeds `0xa148528a` and builds 7 slots per loop.

**Open:** which categories get rows, their order (the video shows Car Lot, then Sprint), the check column texture, and the footer Back / Activate GPS.

## Current pause entry and remaining trace gaps

The career free-roam pause now exposes the existing World Map action as a host
adaptation. Retail's separate driving action at `0x606895` checks the mode at
`0x6068a6` and opens the package named at `0x799ea4` via `0x555e80` at
`0x6068b2`; this does not establish a retail free-roam pause entry. The package
list identifies `GLOBAL/GlobalB.lzc` offset `0x79a980` as
`UI_InGame_WorldMap.fng`, and `FRONTEND/FrontB.lzc` offset `0x4b8280` as
`UI_CareerWorldMap.fng`.

The in-game category builder hides fourteen rows at `0x4ee480`, compares
category identities at `0x4ee4e0`, constructs a new row at `0x4ee50f`, and
advances the row number at `0x4ee585`. This establishes row deduplication,
not the complete mapping from career records to retail markers. The current
host enumerates available race locator zones followed by open shop zones and
uses their polygon centres; this is an adaptation, not a fully traced retail
marker list.

Retail zoom/pan limits and input, the executable's world-to-map calculation,
and the retail set-destination handler have not been established by these
addresses. The current screen has directional marker selection but no zoom or
pan; its projection and GPS handoff use the existing OpenUG2 data and routing
implementation. These remain parity blockers, not verified retail behavior.

## Executable trace: map windows and GPS selection

The in-game list controller constructed at `0x4ee320` installs message handler
`0x4e08e0` (vtable `0x797f20`). Left trigger (`0x5073ef13`) calls
`0x4cbda0` with 3 at `0x4e0920`; right trigger (`0xd9feec59`) calls it with 2
at `0x4e0abe`. The routine decrements or increments its window index and wraps
it at `0x4cbdd0`–`0x4cbe06`, then updates the map at `0x4cbe06`. Its upper
index comes from the pointer table at `0x7f4328`, indexed by `[0x862838]` at
`0x4cbda3`. The seven pointer entries select maximum indices 1, 1, 2, 3, 4,
5, 5 respectively. The origin of that global's progression value remains to be
traced before binding these limits to career state.

The six records at `0x7f42c8` are `(left, top, size)` in the 512-square map
texture: `(0,0,512)`, `(186,175,307)`, `(147,114,223)`, `(23,0,233)`,
`(251,299,213)`, `(132,341,171)`. `0x4b09e0` indexes the records by 16
bytes and uses `1/512` at `0x4b0a1b`; these are discrete region windows,
including their fixed pans. The trace does not establish a continuous free-pan
control. The current implementation does not yet apply these windows to both
texture UVs and marker clipping.

For marker selection, `0x4ecb3d`–`0x4ecb67` enumerates the list owned by
`0x85ad40` and calls `0x4ec8c0`; the latter derives a category via `0x500de0`
and `0x4ac1e0` at `0x4ec904`–`0x4ec90a`, averages the record's coordinate
pairs at offsets `+0x20` through `+0x2c` at `0x4ec90f`–`0x4ec935`, and
creates an indicator at `0x4ec93a`. Some indicators are rejected by the check
at `0x4ec8d2`–`0x4ec8e6`. The precise association of this list and its category
values with the parsed race/shop records is still unresolved.

The select flow calls `0x4b10c0` from `0x4cbecc`. When an indicator is selected,
`0x4b1124`–`0x4b1157` presents a confirmation whose positive message is
`0x51123592`. The controller receives that message at `0x4e0905` and calls
`0x529480` at `0x4e0973` with the selected indicator's payload. That routine
copies signed integer coordinates at the target record's `+0x34`, `+0x38`,
`+0x3c` into destination state at `0x5294ba`–`0x5294d1`, calls `0x413120`
at `0x5294fd`, and sets its active byte at `0x529502`. Its identity branches
at `0x52950b`–`0x52955e` depend on the target payload's record pointers. The
current host instead routes to a validated zone centre; equivalence to those
retail target coordinates is not established.


The confirmation call at `0x4b1124`–`0x4b1157` passes an empty package
name to the automatic generic dialog selector, the language key `0x63477036`
("Are you sure you want to engage the GPS system?"), Yes `0xf770` and No
`0x61c`. The positive message is `0x51123592`; No and Back use `0xb4623f67`.
The host uses the small generic frame, keeps the map open after the positive
answer, and requests GPS guidance without teleporting the car. The selected
zone-centre coordinates remain an approximation as described above. The
confirmation and both answers are exercised by `tools/fe_screens_check.c`;
package and string keys are checked by `tools/gui_art_test.c`.
