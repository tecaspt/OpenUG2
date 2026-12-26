# Career shops

## Data evidence

[data] The first GLOBAL/GLOBALB.BUN 0x80034A10 container holds 24 shop records
in 0x34A12, each 160 bytes. Type at +0x50 correlates with platform at +0x40:

| Type | Meaning | Platform | Opening stages / counts |
| --- | --- | --- | --- |
| 0 | Garage / crib | CRIB01.BIN | 0: 1 |
| 1 | Graphics / paint | PAINTSHOP01.BIN | 1: 1, 2: 1, 3: 1, 4: 1 |
| 2 | Body | PARTSSHOP01.BIN | 1: 2, 2: 1, 3: 1, 4: 1, 5: 1 |
| 3 | Performance | PERFSHOP01.BIN | 1: 2, 2: 1, 4: 1, 5: 1 |
| 4 | Car lot | CARLOT01.BIN | 0: 1, 2: 1, 4: 1 |
| 5 | Car specialties | AUDIOSHOP01.BIN | 1: 1, 2: 1, 4: 1, 5: 1 |
| 6 | Uniques (name THE_UNIQUES_SHOP) | PARTSSHOP01.BIN | 10: 1 |

[data] All except THE_UNIQUES_SHOP have a zone and marker. Stage values
are the byte at +0x9D. The career has stages 0..5.

**Finding shops.** A shop whose byte +0x51 is set is closed and off both maps
until it has been found (`0x51313A`, `0x533153`, `0x533424`). In the 1.2 data
that is every graphics, body and specialty shop and four of the five performance
shops; the garage, the car lots and CC_MEGALOW are on the map from their stage.
Driving into the shop's zone finds it (`0x532b90` to `0x512ff0`): the stage must
have been reached, its other condition (+0x9C) need not be met yet, the icon is
added and no message is shown. No text message or award finds a shop. Parts with
unlock type 1 therefore open when the shop is found. Retail keeps up to one
8-byte record per shop (career +0x7afc); the port saves the hashes in the
optional record 18. A save without it keeps every shop of the stages reached so
far [port choice].

[data] tools/fng_dump.py locates these packages in FRONTEND/FrontB.lzc:
UI_ChooseCustomizeCategory, UI_GenericParts_Browser, UI_ChooseRimBrand,
UI_Rims_Browser, UI_ChoosePerformanceCategory, UI_ChoosePerformancePackage,
UI_BuyPerformanceParts, UI_PerformanceBrandSelect, UI_ChoosePaintCategory,
UI_Paint, UI_CustomNeonMain and UI_ChooseUniquePart (all .fng).
The performance category has 56 nodes and the paint category 69; their
retail headers resolve to Performance Shop and Graphics Shop respectively.
Package existence alone does not establish the shop's category population.

[data] English.bin contains questions at 0x0AAB553E (car lot), 0x78DAD861
(body), 0x85D2ED13 (graphics), 0x15D6B438 (generic shop), and 0x72988DBE
(garage). MINIMAP_PERFORMANCE, MINIMAP_BODY and MINIMAP_GRAPHICS resolve
to readable shop labels. Labels.bin identifies the body/graphics question entries as
SHOP_BLURB_PARTS_SHOP_1 and SHOP_BLURB_PAINT_SHOP_1, and the generic
question as ENGAGE_ENTER_SHOP_GENERIC. Their use as entry confirmations
is an application inference, not a recovered control-flow fact.

[data] Labels.bin + English.bin identify these ASK_ENTER keys:

| Type | Header | Message / title |
| --- | --- | --- |
| Crib | ASK_ENTER_CRIB_HEADER | ASK_ENTER_CRIB (garage question) |
| Body | ASK_ENTER_BODY_SHOP_HEADER | ASK_ENTER_BODY_SHOP (Body Shop title) |
| Performance | ASK_ENTER_PERF_SHOP_HEADER | no per-type ASK_ENTER question in Labels.bin |
| Graphics | ASK_ENTER_PAINT_SHOP_HEADER | no per-type ASK_ENTER question in Labels.bin |
| Specialties | ASK_ENTER_ICE_SHOP_HEADER | no per-type ASK_ENTER question in Labels.bin |
| Car lot | ASK_ENTER_CAR_LOT_HEADER | ASK_ENTER_CAR_LOT (car lot question) |

[data] ASK_ENTER_ICE_SHOP_HEADER resolves to Car Specialties Shop. Thus
ICE is a data-backed specialty alias; it is not a performance category.

[data] The 0x34A15 table has 30 records of 380 bytes, with header domains
0..9, 1..3 and 1..4 and four possible 92-byte descriptors. Other undecoded
career leaves include 0x34A1A/1C/1E. These cannot establish the absence of
prices or unlock rules. The visual part flow uses decoded price and unlock rows. See [additional visual part
selection](#additional-visual-part-selection).

## Application policy

[inferred] Career body and specialty configurations are stored with the
career save, independently of openug2_garage.bin. Missing configuration in
older career schemas migrates to stock; no Quick Race setup is imported.
Body shops offer supported exterior meshes, kit presets and rims;
specialty shops offer the supported engine-cover and trunk-audio meshes.
The crib exposes both sets. Compatibility is revalidated by the renderer
before the save callback commits an installation.

[inferred] Existing map legend variants are reused: car lot 0, graphics 1,
performance 2, body 3, specialties 4. No invented unique-shop marker is added.

## Save and entry contract

[inferred] Schema 3 TLV 6 contains one 88-byte configuration per owned car,
in ownership order: four little-endian i32 legacy geometry selectors,
eleven i32 part selectors, a zero-terminated 24-byte rim archive name and
an i32 rim style. Length/count, selector domains and rim names are checked.
Missing configurations migrate to stock. Unknown TLVs remain preserved.
Replacing the career car resets its configuration rather than importing a
Quick Race configuration. The host restores state if persistence fails;
the frontend then requests restoration of the previous rendered config.

Shop entry uses the authored `UI_EngageShopDialog.fng` sheet with Enter Shop and Cancel.
The type header and the shop's `_BODY` lookup are described in [Career purchase and shop entry](DIALOGS.md#career-purchase-and-shop-entry).
Cancel has initial focus and Back cancels. A shop's filtered category page returns directly to free roam on Back. Part selection keeps
the existing preview / acknowledgement / Keep / restoration protocol.

## Remaining fidelity limits

[partial] Open work includes paint/material palette ownership and finish
mapping, vinyl composition and stage eligibility, performance component
activation and effects, separate inventory for uninstalled parts, and exact
decal layout selection. Fixed decal placement counts still exceed the recovered menu evidence.
Full customization and physical-device verification remain open.

[historical] At the time of the entry-only implementation, paint/material palette ownership, vinyl composition and performance
component effects remain undecoded (see GARAGE.md). Their shop entry pages
must state that no installable choices are available; a successful entry
is not a successful paint or performance purchase. There is no claim of
complete retail customization parity until those choices and effects are
implemented and visually verified.

## Touch entry adaptation

[inferred] An engageable career shop sets TC_CTX_SHOP. The enabled overlay
stays visible in that context before the first finger input and after keyboard
or pad input; menus and questions suppress it. Its existing Enter hit circle
uses a dark backing, bright border and explicit ENTER label instead of a
triangle-only icon. This is a platform adaptation, not retail artwork.
The uppercase shop notice and stage-gated minimap/world-map icons identify
the destination. An explicit --no-touch still disables the overlay.

[inferred] Shop-zone detection has no speed gate: the entry action stays
visible while driving through a zone. Choosing entry uses the existing
question/stop flow. Race engagement retains its separate speed restriction.
Before touch input, only the advertised Enter control is drawn in a shop
zone. Once touch driving is active, the normal controls are drawn, with
pause/camera moved to the upper-left to keep the shop notice readable.

## Verification

[observed] Neon menu correction: `make -j2` and `make tests` exit 0;
the career test passes 6,355 checks with zero failures. No game run.

[observed] Decal root correction: `source ../env.sh; make -j2` and
`make tests` exit 0. The career test passes 6,353 checks with zero failures.
No game run was performed for this correction.

[observed] Final desktop/GLES/iOS-host builds exit 0 with 24/29/29 warnings.
All nine requested test targets pass: career 816 checks, career-data 14396,
career-host 362, car-lot 29, game-flow 252 and touch-controls 313, all zero
failures; garage, frontend garage and frontend screen targets also pass.
Additional shop-dialog checks pass 35/35 and pause-menu regressions pass.
Host address/undefined sanitizers run with leak scanning disabled because
this environment's ptrace setup prevents LeakSanitizer startup; leak checking
is NOT RUN.

[observed] Every open shop-zone centre across stages 0..5 resolves at both
0 and 80 km/h and is not masked by an available race at that centre.
Shop-icon counts are 2/8/13/15/20/23. Both INV captures, with rear mirror off
and fresh user directories on the host GPU, are byte-identical to references.

[observed] All four new shop types pass touch entry, question/Yes, matching
page and Back to roam. Body saves KIT01; specialties saves engine-cover
STYLE01 (selector 102). Both use schema 3 and create no Quick Race garage
file. Paint and performance have no installable choices: their purchase
checks are NOT IMPLEMENTED, not passes. Overall retail customization parity
therefore remains partial.

[observed] Car-lot re-entry and crib entry/Back pass. S7 completes all 4201
frames with exit 0, including purchase and stage 0 -> 1 at the crib. That
career-start proof precedes the final drawing-only layout adjustment;
final S7S captures cover the revised lot layout.

[observed] iOS-host at 1170x643, scene scale .75 and the normal rear-mirror
setting shows a labelled Enter button before touch input, then active
controls clear of the readable notice. A real touch Enter event opens the
question, Yes opens the body page, Back returns to roam, and the world map
shows 13 icons including all eight stage-1 shops. Physical-device testing
is NOT RUN. Temporary data-discovery links are removed after the host run.

[observed] Reviewed 42 PNGs: 39 final-layout shots and three S7 logic-reference
shots. Local evidence outside the versioned tree: reports/parity/shops/
(build-*-v3.log, tests-v3.log, capture-v3-results.log,
regression-v3-results.log, touch-extra-v3-results.log, save-check.txt,
final-image-manifest.tsv and review-final/). Raw placement is a zone-input
fixture; its height can leave the car above the road. These captures prove
entry/UI/state transitions, not original shop interiors or cameras.

## Follow-up data-only investigation

[data] Cross-checking the 30 records in 0x34A15 against Labels.bin gives
nonempty performance component identities at record offsets 16, 108, 200
and 292. These are descriptor +4 for the four 92-byte descriptors. Thus
the descriptors contain actual component language hashes, rather than
only opaque references. The corresponding descriptor +8 integers span
0..8000; a price interpretation is plausible but remains [inferred].
Descriptor +12 spans 0..8 and is not a proven career-stage gate.

[data] Descriptor +48, +52, +56 and +60 include IEEE floating-point
values such as -1 and positive fractions. Record offsets +64/+68 therefore
include float bit patterns; distinguish record offsets from descriptor
offsets when inspecting the table. Descriptor +64/+68 at the first
descriptor have signed ranges -1..57 and
-1..58. Header category/level pairs are unique across all 30 records.

[historical] This established named component composition candidates, but
not their activation, unlock, handling or engine attribute mapping. The
existing power-level implementation and documentation draw partly on
executable research and cannot supply the missing data-only proof.
Paint palette identity, finish mapping and per-stage vinyl eligibility
also remain unresolved. Purchases, save extensions and cold-start proof
for these two shop types remain unimplemented; no purchase pass is claimed.

## Additional visual part selection

Addresses are PC 1.2 virtual addresses in `speed2.nocd12.exe`. Package
offsets are chunk offsets in `FRONTEND/FrontB.lzc`.

| Retail menu | Executable evidence | Package and order |
| --- | --- | --- |
| Body | `0x53CCAD`, `0x54FAFB`, `0x545B50–0x545C70` | `UI_ChooseCustomizeCategory.fng` at `0x510100`. Front bumper, rear bumper, skirts, spoilers, hoods, roof scoops, headlights, taillights, mirrors, muffler tips, rims, carbon fibre, widebody. |
| Carbon fibre | `0x545D30–0x545FAD` | Hoods, spoilers, roof scoops, mirrors, trunk and kits. Trunk and kit labels change to revert actions when the corresponding treatment is installed. |
| Specialties | `0x559730–0x5599F2` | `UI_ICEMAIN.fng` at `0x534E00`. Gauges, neon, tint, headlight bulbs, nitrous purge, hydraulics, trunk audio, spinners, split hoods, doors. `UI_ChooseSpinner.fng` is at `0x529600`. |
| Gauges | `0x559734–0x55974B`, `0x564108`, `0x50F650–0x50F70E` | `UI_ChooseCustomHUD.fng` at `0x511680` and `UI_CustomHUDOverlay.fng` at `0x53E200`. Slots 163–166 hold the style, backing, needle and character colours. |
| Neon | `0x548010–0x54805B`, `0x56A5AC` | `UI_CustomNeonMain.fng` at `0x539600`. The builder inserts undercar, engine and trunk. The installed-slot table at `0x802DEC` also names cabin colour and frame slots 156 and 158. |
| Trunk audio | `0x559544–0x5595D8`, `0x55965F–0x5596CC` | Layout and components. The component menu iterates slots 35–46 and checks whether each mount is available. |
| Graphics | `0x548200–0x548389` | `UI_ChoosePaintCategory.fng` at `0x51CC00`. Paints, Vinyls, Decals. The row label hashes are `0x6A4C46A6`, `0x78DEEA1C`, `0x4E933E83`. |
| Paint targets | `0x53BE64–0x53C106` | Body, spoiler, roof scoop, mirror, rim, spinner, brake, engine, exhaust. `0x530872–0x53088C` filters by GROUP. The table at `0x50F61C` maps spoiler, roof and mirrors to GLOSS, and rims and spinners to RIM. Audio paint (slot 72) has no group in this table. |
| Decals | `0x546A00–0x546E66`, `0x56017A` | `UI_DecalMain.fng` at `0x52CD80` uses OPTION_1 through OPTION_8. The root inserts windshield, rear window, left and right doors, then left and right quarters. Door branches enumerate six placements. Quarter branches select one or two according to layout. Hood branches enumerate four or eight placements. |
| Part browser | `0x4A5DB4`, `0x55EF6A` | `UI_GenericParts_Browser.fng` at `0x50B580`. Header `0x42ADB44C`, option title `0x6C9E933E`, bank `0xEB3A688A`, invoice total `0x2F5E7DA3`. |

`0x514280–0x5142DD` obtains the category from the selected slot and
part and extracts the level from part byte `+5`. For levels 1–3 it reads
the signed price at category row offsets `+6`, `+0x12` and `+0x1E`
in `0x34A1C`. Minus one and level 4 return zero. Examples are $100 for
level-1 tint (category 32), $25 for a decal (76), $750 for level-1
hydraulics (36), $2,000 for doors (35), and $150/$300/$1,000 for trunk
layouts (30). Spinner rows in `0x34604` use type 28 and GROUP
`0xC8D1A75E`. Size variants share a style label. The browser presents one
offer per style.

`0x529D60–0x529E21` applies level and category eligibility to browsable
parts. `0x5153A2–0x51544D` obtains the unlock row and checks its shop
reference or stage win count. Types 2, 3 and 4 use the world, URL and sponsor win counters
at `0x5004D0`, `0x500520` and `0x5005A0` for the named stage (see [Career walk](CAREER-WALK.md)). The port checks saved
wins for visual purchases even after advancing. It uses the existing
shop opening stage as its shop-discovery proxy.

Widebody is a level-4 unique separate from the price table. The `0x34A1B`
row at `GLOBALB.BUN:0x7619B4` has Stage 5 at `+4`, outrun trigger 2 at
`+6`, threshold 11 at `+7`, unique action 1 at `+0x14` and category 22
at `+0x15`. The payout handler increments the stage's outrun win field
at `0x5413E5`. `0x533AD4–0x533AFA` compares the current stage and
its win count against that row. The threshold opens the widebody
invitation. Outrun wins are stored in optional career TLV 13.
Earlier saves start with zero recorded outrun wins.

The new rows use the existing carousel and generic part browser. Graphics
target and decal screens return to the originating graphics row. The
transaction rechecks the shop, slot, stock/installed state, price and gate,
then saves cash and the selected slot together. A failed write restores
the previous career state. The browser uses parts-table names and retail
language keys. Zero clears an installed selection. The showroom applies browsed and installed selections using the geometry
and material paths described in [Career shop showroom parts](CAREER-SHOWROOM-PARTS.md).

The port uses the existing mesh flow for legacy body and rim rows. Their price,
gate, name and order come from the parts table too: the key of a part is the
hash of its model name (`CAR_KITnn_FRONT_BUMPER`, `CAR_STYLEnn_HOOD`,
`SPOILER_STYLEnn_HATCH`, `ROOF_STYLEnn_DUAL`, `EXHAUST_STYLEnn_LEVEL1`,
`BRAND_STYLEnn_size_width`), its level is in byte `+5`, and the price categories
at `0x501920` are 18 front bumper, 17 rear bumper, 16 skirts, 11 hood, 15
headlights, 14 taillights, 12 spoiler, 20 scoop, 21 muffler tip and 13 rims.
Saving a changed slot charges it once; stock and installed parts are free.
Charging for these parts follows upstream `05eb4ccc`, which uses the level 1 price
for all of them.

The lock icon `0xa2f11b13` over the focused entry runs its own SHOW and HIDE
scripts (`0x51df00`, entry byte `+0x22`), also after upstream. For a category the
byte comes from `0x539d00`: it counts the open rows (`0x539960`) and locks at 0
or 1 by the byte table at `0x539f1c`. Lists whose stock row counts as open, such
as bumpers and mirrors, never lock.

The neon shop menu now exposes only undercar, engine and trunk, matching
the builder at `0x548010–0x54805B`; cabin slots remain supported for
existing saved selections. The paint target builder at `0x53BE64–0x53C106`
does not insert audio paint, and `0x50F5B0–0x50F5FC` maps slot 72 to zero
rather than GLOSS; it is no longer offered. Existing saved audio paint remains
supported. Fixed decal placement counts expose catalogue entries beyond the retail root builders
listed above. The decal root now contains only the six destinations at
`0x546A00–0x546E66`; the hood branch remains available internally but is
not exposed by that root. The existing rating includes slots 3 and 4, whose parts-table
types contain no selectable rows. Separate inventory for uninstalled parts and exact
decal layout selection remain outside the shop flow.


## Unique award destinations

The eight outrun opportunity rows in `0x34A1B` use the same start
trigger and integer timer fields as magazines. Their award hashes at
`+0x0C` identify shops in `0x34A12`. `0x515082–0x515095`
looks up the hash through `0x4FFE20`, which compares shop `+0x38`,
then resolves the destination trigger from shop `+0x3C`.
`0x54CC71–0x54CC8A` compares that shop hash to the active
opportunity, sets activity state 4 and calls the reward-list builder.

| Shop record in GLOBALB.BUN | Shop hash | Zone hash | Zone hash offset in PathsFreeRoam.bin |
|---|---|---|---|
| `CC_BODYSHOP_1` at `0x75BB7C` | `0x2033AE7C` | `0xAA78B90F` | `0xD200` |
| `CC_GRAPHICS` at `0x75B8FC` | `0xCB1B31D5` | `0x95667BA8` | `0xD390` |
| `CC_PERF_SHOP` at `0x75BF3C` | `0x4E79CD0A` | `0x622E513D` | `0xD458` |

`0x533D4D–0x533DA9` reads action at opportunity `+0x14` and
the reward category bytes beginning at `+0x15`. The visual list
uses action 1 and the performance list uses action 2. The chooser
package is `UI_ChooseUniquePart.fng` in
`FRONTEND/FrontB.lzc:0x523400`. Its confirmation path at
`0x561810–0x561870` writes the selected reward and calls
`0x5419C0`, which marks the event-name record complete and clears
the active opportunity. Multiple invitations can share a destination
shop while retaining distinct completion records.

The runtime starts the timed unique drive at the invitation zone and
opens the chooser on arrival at the associated shop zone. The
performance branch translates the category byte through the jump
table at `0x502290` and skips flags already set, as at
`0x5340D8–0x5340F5`. The confirm call at `0x561826` reaches
`0x521448`, which sets the selected performance flag. The other
confirm branch passes the visual slot and selection at
`0x561837–0x56185C`.

Visual choices use level-four rows. `0x534060–0x5340B8` enumerates
the installed slot returned by the table at `0x50214C`. The category
13 wheel branch uses slot 29 at `0x533E4C`. It groups multiple
size records at `0x533E97–0x534030`. The port matches the
nominal `15_23` records to the wheel archives by part name. LIVIA
(`NFSU_STYLE05`) is not offered: its model has another name inside
`GEOMETRY_NFSU.BIN` (`VEILSIDE_STYLE01`), and the wheel loader selects
by style number only. Saves that hold an NFSU style above 2 load with
the factory wheel.
The category 62 branch enumerates slot 64 and filters the variant
and level bits at `0x533DCE–0x533DFF`. Spoiler families come
from the slot-12 default and per-car overrides in
`GLOBALB.BUN:0x6E0424` (chunk `0x34607`).

Confirmation installs the selected part on the active car for zero
cash and records the invitation hash. Career schema 10, TLV 14,
persists unique completion hashes and per-car performance flags.
The supported performance flags feed the existing car rating and
drivetrain readers using the record fields documented at
`0x5997E0` in [Rating upgrades](RATING-UPGRADES.md#unique-flags).
The installed-data unit test drives the state machine through all
eight destinations, including expiry, invalid selection, completion
and save round trips.
