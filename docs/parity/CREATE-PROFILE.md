# Create Profile name dialog

Static trace: installed `speed2.nocd12.exe` PC 1.2, virtual addresses. No game run.

`python3 -I tools/fng_dump.py --data "$OPENUG2_DATA" --package MC_Main.fng --text-only`
finds the package in `FRONTEND/FrontB.lzc`, chunk `0x5a6d00`:

| Object | Name hash | Role |
| --- | --- | --- |
| Header_text_02 | `0x426c7b4d` | title, node 35 |
| PC_NAME_ENTRY | `0x6042a783` | name-entry group, node 74 |
| name known by hash only | `0x8c4c1999` | “Enter Name:”, node 75 |
| name known by hash only | `0x5b9d88b9` | editable text, node 77 |

`str.py 78f184 7902b8 79ca58` confirms `MC_Main.fng`, `PC_NAME_ENTRY`,
`Header_text_02`. `xref.py` finds the package references at `0x4a3152` and
`0x4a3162`: shared opener `0x4a3100` chooses the MC_Main package.
`dis.py` confirms the create-name initializer `0x556490`, called at
`0x4e8ea6` and `0x4f3836`. It shows PC_NAME_ENTRY with script “Show” at
`0x5564be–0x5564cb`, sets title key `0xf54cc524` (“Create Profile”) at
`0x5564d3–0x5564d9`, and binds field `0x5b9d88b9` through `0x555f80` at
`0x556515–0x556523`. The installed English table also resolves
`0x7f8537ef` to “Enter Name:”. Object names absent from the executable's
string table remain hashes; no names were invented.

The port uses GdSpec/GuiDialog and GvDialog over Profile Manager, from both
boot Create and the manager's Create row. SDL_TEXTINPUT and Backspace share
the existing keyboard-page buffer/helpers. Enter accepts; Escape cancels.
Creation still goes through fep_new: 1..ST_NAME_MAX bytes (currently 15),
file-name character rules and existing-name rejection. Errors keep the text.

[assumed] The last active input device chooses the presentation: desktop
starts with the dialog, iOS with the keyboard page; a physical key selects
the dialog for the next Create. Touch or controller activity switches an
open dialog to UI_VirtualKeyboard without clearing the name. The switching
gesture is consumed; stick movement requires magnitude above 16000 to avoid
idle drift. These device rules are port policy, not traced original behavior.
[assumed] Shared GD_EXIT_MS governs accept/cancel; existing name rules are
retained rather than interpreting the initializer's push-7 argument as a
new profile-name limit.

`fe-create-profile-test` drives the menu and real profile storage without GL,
and checks the installed MC_Main bindings/visibility when OPENUG2_DATA is set.
It covers open/type/erase/UTF-8 erase/limit, acceptance, cancellation, invalid
and duplicate names, controller/touch transfer and controller-first entry.
Hardware interaction and rendered appearance require a separate manual run.
