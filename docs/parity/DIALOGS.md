# Dialog frames

The package list and node measurements below come from `tools/fng_dump.py` against retail data [data]. Coordinates are centred virtual units; message positions are node positions, not text bounds. `M` is message node `0x1e2640fa`, `T` is title `0x426c7b4d`, `L1/L2/L3` are `0xda473d2f/30/31`, and `B` is help back text `0x426c7b4e`. Text node size is its scale, not a bounding rectangle.

| Package | Nodes (total; text) | Message position (x, y); scale | Other text nodes |
|---|---:|---|---|
| GenericDialog.fng | 55; 6 | 0, -3; 0.75 | T, L1–L3 |
| GenericDialog_SMALL.fng | 55; 6 | 0, -3; 0.75 | T, L1–L3 |
| GenericDialog_MED.fng | 55; 6 | 0, -20; 0.75 | T, L1–L3 |
| GenericDialog_LARGE.fng | 58; 6 | 0, -33; 0.75 | T, L1–L3 |
| GenericDialog_Animate_SMALL.fng | 65; 6 | 0, -3; 0.75 | T, L1–L3 |
| GenericDialog_Animate_MED.fng | 65; 6 | 0, -20; 0.75 | T, L1–L3 |
| GenericDialog_Animate_LARGE.fng | 68; 6 | 0, -33; 0.75 | T, L1–L3 |
| GenericDialog_ThreeButton.fng | 59; 6 | 0, -60; 0.75 | T, L1–L3 |
| IG_GenericDialog_SMALL.fng | 67; 7 | 0, 1; 0.75 | T, L1–L3 |
| IG_GenericDialog_MED.fng | 67; 7 | 0, -10; 0.75 | T, L1–L3 |
| IG_GenericDialog_LARGE.fng | 59; 7 | 0, -26; 0.75 | T, L1–L3 |
| UI_InGameDialog.fng | 67; 7 | 0, 1; 0.75 | T, L1–L3 |
| HelpDialog_SMALL.fng | 51; 5 | -281, -60; 0.9 | T, B |
| HelpDialog_MED.fng | 51; 5 | -278, -107; 0.9 | T, B |
| HelpDialog_LARGE.fng | 51; 5 | -279, -162; 0.9 | T, B |

All packages include additional image and group nodes and an event-handler text node. The in-game packages include an additional text node. Frontend packages are in `FRONTEND/FrontB.lzc`, in-game packages in `GLOBAL/InGameCommon.lzc`; the non-animated Generic packages also occur in `GLOBAL/GlobalB.lzc` [data].

The state layer selects the first preferred size whose estimated capacity holds the message: 4/5/6 lines for generic and in-game, 5/6/7 for help. It counts explicit `^` and newline breaks and estimates wrapping at 50 characters per line (380 units divided by 7.5 units per character). These widths and capacities are heuristics [inferred], not measured font layout; long words, variable-width glyphs, and localization can differ. If no size fits it returns LARGE. An existing frame that fits is retained; explicit package lookup also exposes animated and three-button variants. Existing small defaults are preserved when they fit.

## Authored binding (all three families)

The authored view now binds every dialog family; selecting their metadata provides a working dialog. Two-button sheets keep `button1`/`Button2` with `L1`/`L2` and the two label texts; three-button sheets additionally require `button3` and `L3`, and help sheets require the `B` caption (a sheet missing a required node fails closed and is not drawn). In a help sheet the node `T` carries the title and `M` the body; the console-only glyph `0x35e8f0b2` is hidden on PC, and the sheet has no focusable node (focus value `-1`). Text set by the spec overrides the authored sample; an empty spec text keeps the authored string, and language-table text takes precedence over both when the key exists.

Measured composed geometry [data] (`build/ugui_demo --dump`, `reports/parity/dlghelp/`):

- Three-button row strips are 512 x 42 at composed centres y = 164 (L1, bottom), 120 (L2), 76 (L3, top); `button1` is the bottom row. Navigation steps Up toward L3 and Down toward L1 without wrapping; the initial focus is the middle row.
- Help caption `B` sits at composed centre (220, 87) in SMALL and (220, 137) in MED, extent x 172..268, y ±10; LARGE continues the +50 step to y = 192 [inferred]. The caption row is the only tap target; the body `M` is left-justified at 0.9 scale.
- Help body capacity measured from the authored sheets: SMALL holds 1 message line (30-char sample), MED 2 (46-char), LARGE about 3 (~60) [inferred]. The size picker compares its line estimate against {1, 2, 3}.
- Two-button pills sit at x ±151, y 74 (SMALL), shifted by the frame's button row.

Result codes (`GdResult` in `src/gui_dialog.h`, host-facing values from `pause_menu_take_confirm`): `GD_RES_NONE = 0`, `GD_RES_FIRST = 1` and `GD_RES_SECOND = 2` keep their historic values; `GD_RES_THIRD = 3` (the L3 row of a three-row sheet) and `GD_RES_CANCEL = 4` occur only on three-row and help sheets. Back answers `GD_RES_CANCEL` there but keeps the historic `GD_RES_SECOND` on two-button sheets (the pause undim path and the career shop depend on it); Back or Enter or a caption tap closes a help sheet. The profile-delete dialog (`GD_DELETE_PROFILE`) uses the three-button sheet. Its rows stack bottom-to-top: button1 Delete (`0x56b00632`, L1, the bottom row, composed centre y=164), button2 No (`0x61c`, L2, middle, y=120), button3 Cancel (`0x541389e5`, L3, top, y=76) — each a 512x42 strip (±21) [data — composed box groups at 76/120/164 in `GenericDialog_ThreeButton.fng` (`reports/parity/dlghelp/dump_3button.txt`), whose row labels read Cancel/No/Delete top-to-bottom]. Keyboard focus opens on the middle row and counts up toward L3 (the top) and down toward L1 (the bottom) without wrapping, so one Down step from the default reaches Delete; `tools/dialog_retail_test.c` clicks the top strip at +76 expecting `GD_RES_THIRD`. Its message (`0x2c8ec31d`) keeps the literal `%s` placeholder — the state layer does not format it; hosts substitute the profile name before opening. The help dialog (`GD_HELP`) defaults its title to Help (`0x169268`) and its caption to Back (`0x1335f0`).

Hosts: the pause adapter shows a lone dialog over the running scene with `pause_menu_confirm(p, kind)`, then `pause_menu_dialog_prepare(p)` binds the authored package; the update returns `FE_ACTION_RESUME` when it closes and `pause_menu_take_confirm(p)` reports the answer. Pause-screen entries choose their sheet through the additive `PauseEntry.dialog` field (0 keeps the two-button default). The front-end profile manager now hosts the three-button question itself (task AT): with a host delete hook installed (`fem_set_profile_delete`), the Delete row opens `GD_DELETE_PROFILE` over the manager, the question is modal (keyboard, controller and mouse all route to `gd_input`/`gd_pointer_click`), and only the first row (Delete, `GD_RES_FIRST`) runs the hook; No/Cancel/Back return to the manager, and a tap outside every row strip is the retail Back gesture. A left press over the sheet answers it and the release of that click is swallowed so the list behind never sees the gesture's tail. Without a hook the historic confirm-again guard stays in force. The options-screen help bar remains unreachable in our PC front end: the retail PC help bar carries only "Quit Game" and "Back" pills, and the `Help`/`$JOY_EVENT_FENG_HELP$` package objects are console-only (flag 0x40, not drawn on PC) [observed — docs/cleanroom-settings/SPEC_GUI.md §7], so no `GD_HELP` caller exists in the front end and none was fabricated. `make dialog-retail-test` renders each family over the user-supplied install and checks the results end to end; `make fe-sponsor-dialog-test` covers the front-end host end to end (keyboard, controller and tap answers, delete-only-on-Delete-row, historic path).

## Career purchase and shop entry

Addresses below are virtual addresses in `speed2.nocd12.exe`. Chunk offsets refer to decoded retail bundles. The panel and text coordinates come from the FNG objects in centered 640 × 480 units.

| Dialog | Executable evidence | Package evidence |
|---|---|---|
| Stock purchase | `0x4edb69–0x4edba8` passes the selected model's display name, message key `0xda8f3e96`, and button keys `0xf770` and `0x61c` to the two-button call at `0x4edcac`. Yes returns `0xd05fc3a3`. No and Back return `0x34dc1bcf`. The empty package override at `0x783fe5` uses the size selector at `0x526c40`. Its standard short-message return at `0x526d34` names `GenericDialog_SMALL.fng`. | `FRONTEND/FrontB.lzc:0x4e7480`. The question is at (0, −3). The 562 × 198 fill is centered at (0, 8), with rounded sides extending to x ±297. Button groups sit at (±150, 74). Object `0x014245e2` is the 1070 × 650 backdrop dimmer. |
| Shop entry | The shop dispatch at `0x498d4a` references `UI_EngageShopDialog.fng` at `0x78f910`. The binding at `0x4999fa–0x499a64` writes the body to `0x04a04e7c`, type header to `0x02edbde5`, and Enter Shop (`0x054b17dc`) to `0xd72f002a`. The Car Lot header comes from `0x4ffed7` (`0x4dc0a646`). The language lookup at `0x512961` tries the shop record name with a `_BODY` suffix and falls back at `0x51297c` to `0x15d6b438`. | `GLOBAL/InGameCommon.lzc:0x143b80`. The 562 × 328 fill is centered at approximately (−1, 1), with rounded sides extending to x −298 and +296. The `UG_load_logo.tga` object `0x188301dd` is 312 × 39 at (−162, −124). Header and body anchors are (269, −127) and (−1, 3). The button groups sit at (±150, 132). The authored right label `0x63857de0` uses Cancel (`0x541389e5`). |

`LANGUAGES/English.bin` resolves the purchase template to “Do you want this stock %s?” and the generic entry question to “Would you like to enter the Shop?”. Both packages' event handler `0x47ff4e7c` has a 180 ms Call and a 140 ms Forward script. The lot scene's own handler has Dim (`0x00009e99`) and Undim (`0x03d8eabc`) scripts.

The audit's retail video at **19:18** visually confirms the centered stock purchase modal and dimmed showroom. At **18:14** it confirms the taller shop sheet with the game logo, Car Lot header, Enter Shop, and Cancel.
