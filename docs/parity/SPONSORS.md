# Career sponsor contracts

Clean-room evidence: retail data and source only. No executable code was inspected.

## Contract table

[data] The first career container `0x80034A10` in `GLOBAL/GLOBALB.BUN`
contains `0x34A19`: 320 bytes, exactly twenty 16-byte records. Stages 2–5
reference five contract hashes each; stages 0–1 have none.

| Offset | Type | Interpretation |
|---|---|---|
| 0 | u16 | [data] Name offset into `0x34A1D` |
| 2 | u16 | [inferred] URL victory bonus; matches the authored "Each URL Victory" field |
| 4–6 | three u8 | [data] Required race kinds: 1 circuit, 2 drift, 3 drag, 4 sprint, 5 Street X; independently matches all twenty `SPONSOR_INFO_NAME` texts |
| 7 | u8 | [data] Zero; purpose unknown |
| 8 | u32 | [data] Name hash, matches stage sponsor references |
| 12 | u16 | [inferred] Signing bonus; increasing amounts match the authored bonus fields |
| 14 | u16 | [inferred] Minimum average reputation; 0–275, ascending within each stage |

[data] Names use `SPONSOR_NAME`, `SPONSOR_INFO_NAME` and
`SPONSOR_DETAILS_NAME` language keys. Details describe stage contract totals,
three sponsor victories, URL victories and DVD covers. No separate style
requirement occurs in this table. The threshold's exact retail calculation
cannot be established from static data. The implementation compares lifetime
reputation divided by entered attempts [inferred]. This uses existing career
reputation; it does not fabricate a visual rating.

| Stage | Sponsor | URL bonus | Signing | Threshold | Race selectors |
|---|---|---:|---:|---:|---|
| 2 | STREETGLOW | 900 | 1275 | 0 | 1,1,1 |
| 2 | EUROLITE | 875 | 1325 | 75 | 2,2,2 |
| 2 | EDELBROCK | 875 | 1375 | 150 | 3,3,3 |
| 2 | TOYO | 850 | 1450 | 200 | 1,4,5 |
| 2 | YOKOHAMA | 825 | 1500 | 250 | 2,3,5 |
| 3 | BRIDE | 1150 | 1775 | 0 | 1,4,3 |
| 3 | PIAA | 1125 | 1875 | 75 | 5,1,4 |
| 3 | ALPINE | 1100 | 1950 | 150 | 5,5,5 |
| 3 | OZ_WHEELS | 1050 | 2200 | 200 | 2,2,2 |
| 3 | NITROUS_EXPRESS | 1000 | 2500 | 250 | 3,3,3 |
| 4 | KENWOOD | 2250 | 5200 | 0 | 1,4,2 |
| 4 | SPARCO | 2175 | 5700 | 75 | 2,3,4 |
| 4 | NOS | 2150 | 6000 | 150 | 5,5,5 |
| 4 | ENKEI | 2075 | 6500 | 200 | 1,1,1 |
| 4 | BREMBO | 2000 | 7000 | 250 | 3,3,3 |
| 5 | KONIG | 3225 | 13000 | 0 | 3,4,5 |
| 5 | BILSTEIN | 3175 | 13400 | 125 | 2,3,1 |
| 5 | STILLEN | 3100 | 14000 | 200 | 2,2,2 |
| 5 | NEUSPEED | 3050 | 14500 | 250 | 1,1,1 |
| 5 | GREDDY | 3000 | 15000 | 275 | 5,5,5 |

## Sources and evidence levels

Tags: [data] read directly from retail data; [inferred] our reading of data or
authored text; [recomp] a fact taken from a recompilation project.

[recomp] https://github.com/TalhaMudo/NFSU2Recomp was read for facts only (no
code used). Its `runtime/overrides.c` confirms that `UI_SponsorPopup.fng`
("Select a sponsor!") and `UI_Sponsorship_new.fng` (the sponsor list) are the
two retail sponsor screens and that retail offers only Back on them, which is
consistent with our popup/choice split. It contains no eligibility, reward or
table facts, so none of the contract rules above are [recomp].

A later experiment tied eligibility to per-stage reputation averages and a
per-offer world-win count (stage record bytes 0x1C..0x27). It was dropped: no
source supports the byte meaning or the formula, so it would be an unverified
invention and would add a save schema for derived data. The eligibility rule
stays the [inferred] lifetime reputation per entered race, which needs no new
persisted state; schema 6 and its migration are unchanged.

## Rules and persistence

[inferred] Offer the stage's contracts on entering free roam in stages 2–5,
including continued old careers with no selection. Selection is immutable for
that stage. Signing and its bank credit are one transaction, rolled back on save
failure. Schema 6 adds TLV 9: eight u32 sponsor hashes indexed by stage.
Schemas 1–5 migrate to unsigned contracts, preserving their bank and progress;
there is no retroactive bonus. Unknown TLVs still round-trip.

[inferred] Select the first unused sponsor event matching each race selector in
retail table order. This chooses exactly three events and avoids making all
sponsor races available. Both category and unlock-mode gating apply, since
many sponsor events use the ordinary stage unlock mode. Their first wins count
toward existing sponsor/stage and performance-unlock counters. Sponsor races
pay their existing race purse. First URL victories in the signed stage add the
contract URL bonus to the existing reward, including the final URL before stage
advance. Loss, failure, abort and replay pay no sponsor bonus.

DVD covers remain the career module's existing inferred satisfied condition;
free-car capacity and promotional covers are outside this sponsor slice.

## Retail presentation

All three packages have full runtime identity sets (hash, GUID, parent, type,
resource) in `fe_binding.h`, appended to preserve existing binding indexes.
The popup and choice use the in-game asset set, the reward uses FrontB.
The name, signing bonus, URL bonus and contract lines replace authored examples;
controller tokens and event-handler samples are suppressed. Contract text is
measured and wrapped as one block in the authored column, using its retail font. The selected brand logo uses the
runtime `DECAL_ICON_NAME` texture when present. The race description is the
retail `SPONSOR_INFO_NAME` string. Keyboard arrows/Return/Escape, controller
directions/A/B, and touch left/centre/right plus Back share the menu input path.

[inferred] Back defers the offer until the next career session; entering the
next stage offers its new contract. Signing opens the reward summary before
returning to free roam. Save failure reopens the unsigned choice, with bank
and contract rolled back. The post-race cash total includes the bonus and its
player caption separately identifies the sponsor amount when paid.

## Reproduction

`make sponsor-check fe-sponsor-test career-test` covers all twenty retail
contracts, UI input routing, once-only payouts, eligibility, stage progress,
save round-trip and migration. The host check exercises save-failure rollback.
For screenshots, create an isolated profile with
`build/sponsor_check "$OPENUG2_DATA" "$PROFILE_ROOT" Driver`: it wins the five
stage-1 races using the production rules and saves at stage 2, bank 1250.
Set `ActiveProfile="Driver"` in the isolated settings INI. Launch with isolated XDG roots and `--input-script @tools/gate_inputs/sponsors.txt`,
then cold restart with `@tools/gate_inputs/sponsors-cold.txt`. The expected signed
bank is 2525; a fifth argument to the fixture tool checks the existing save
without replacing it. Runtime screenshots and logs are external report artifacts.

The full empty-profile run uses `--career-dev 1` with
`@tools/gate_inputs/sponsors-story.txt`: the car lot and crib objectives plus
all five stage-1 race result loops run before signing. Verify its log with
`tools/log_specs/sponsors_story.spec`; verify the subsequent cold restart with
`tools/log_specs/sponsors_cold.spec` using `tools/log_assert.py`.

## Brand icon and the reward-page quads (task AT)

The choice page (`UI_Sponsorship_new.fng`) exists only in the in-game asset
set (197 packages; absent from all 154 front-end packages) [data], and its
brand-icon slot (name hash `0xb04669e3`, 118x59 at composed (-146,-92)) is
authored as `(Untextured Simple Image)` with no texture [data]: retail binds
the icon at run time. All twenty `DECAL_ICON_<SPONSOR>` textures carry pixels
in that same in-game set [data - texture-library scan; e.g. STREETGLOW index
606, 128x64], so `fsp_sync` resolves the icon through the set that loaded the
page and shows the box only when a key is genuinely missing; an untextured
quad would otherwise draw as flat placeholder white.

The same package parks five untextured 118x59 quads (`0x4b4e3888..0x4b4e388c`)
far above the visible field as the brand-icon slide-in set [data]. The reward
package (`UI_RewardsSponsor.fng`, front-end set) carries the identical five
nodes composed inside the frame at centres x -372..-442 / y 295..153 with no
animation host [data]; `ug_scene_draw` renders an authored untextured image as
a flat quad [data - ugui_scene.c], so at 16:9 (where the 640x480 logical field
spans the full width) they crop into view bottom-left as grey stair blocks -
measured rgb(184,184,184) rectangles at (0,604)-(65,634), (0,652)-(80,684) and
(0,708)-(103,720) in the pre-fix 1280x720 render, invisible at 4:3 where that
band falls into the pillarbox. Retail never shows them on the reward page;
`fsp_sync` hides the set on page 2 only [inferred from the composed position
plus the choice page's slide-in roles of the same hashes]. Post-fix 1280x720
renders of the signed page contain no light-grey block anywhere (pixel scan in
`reports/parity/at-fixes/analyze.py`).

## Reward-page text slots (task AT2)

The reward package reuses the choice package's node ids [data - `fe_binding.h`
pairs hashes in sets (2,9) and (2,1)]. Authored roles: `0xf13cef3f` carries
the sample "Required race descriptions\n" at composed point (16,85), inside
the "3. REQUIRED RACES" box (y 9..173); `0x4b7ead10` is the label "Sponsor
Race Purse:" at (16,60) and `0x195d8d22` the "- -" money value at (241,61),
both inside row-1 group `0x4335c029` (box y 46..78, 52x32 money cell
`0x089440de`) [data]. An earlier build bound the race-description string to
`0x4b7ead10` on page 2, which drew it across the row-1 box lower edge and the
money cell (measured ink x 666..818, rows 246..270 at 1280x720). `fsp_sync`
now binds the description to its authored slot on both pages and leaves the
purse label/value slots blank: the 16-byte contract table carries no purse
amount (race purses pay through the ordinary race reward) [data], so the row
has no honest number to show. `tools/at_row_probe.c` (`make at-row-probe`)
dumps the signed page's node census and render for this check.
