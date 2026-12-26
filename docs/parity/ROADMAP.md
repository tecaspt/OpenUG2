# Retail parity roadmap

Goal: OpenUG2 should play like the original PC Need for Speed: Underground 2, driven by the player's own retail
data, with the original front end and game systems. This file is the shared plan and status board. Anyone (human
or agent) resuming the work should read it first, then [CHANGELOG.md](CHANGELOG.md) and the active milestone's
plan ([M1-PLAN.md](M1-PLAN.md)).

## Ground rules
- How facts are obtained. Most come from parsing the retail **data** files. Many behavioural facts (rules, timings,
  formulas, table layouts) come from reading and disassembling the player's own copy of the retail executable, and
  from traces of the running game; the documents and source comments cite the addresses. Earlier versions of this file
  said the executable was never read. That was wrong. The people who read the executable also wrote the engine code,
  so this is not a two-team clean-room process.
- Never commit disassembly, decompiler output, copied or translated game code, or retail tables: describe the behaviour,
  write original code, and read tables from the player's own files at run time. Code may be reused only from
  licence-compatible (MIT/BSD/Apache/zlib), non-decompiled projects, with attribution. External reverse-engineering
  notes are tagged `[external-doc]`.
- Every behavioural claim in specs is tagged `[data]` (read from the files), `[observed]` (seen in the retail game or
  a run), `[external-doc]`, or `[inferred]`.
- No retail bytes in the repository: tests use synthetic vectors; checks that need retail data read it at run time
  from `$OPENUG2_DATA`.
- Default behaviour of existing command-line paths must not change unless that is the point of the change. Invariance
  checks: reference `--shot` images on STREAML4RA/STREAML4RB, and the 105-event `race_events_check --drive` summary.

## Status board
Legend: DONE · ACTIVE · NEXT · LATER. "Engine today" summarises what exists before the milestone.

| # | Milestone | Status | Engine today / scope |
|---|---|---|---|
| M0 | Retail language table | DONE (364a0f5) | PC `LANGUAGES/*.bin` (16-byte header) now loads: 3925 English strings. Unlocks every retail caption, `TRACK_NAME_*`, `QR_*`. |
| M1 | Retail Quick Race loop | DONE (+ post-race family, da2d97b) | UI_Main → QR → race → retail post-race results / reward / stats / tournament standings / recap map → menu; measured top/avg speed and best lap. Best lap / best time / drift score per track and direction (TRACK-RECORDS.md). Open: MU_QuickRaceCarSelect shell. |
| M2 | Front-end options, profiles, controls | DONE (core) | Options, profiles, PC controls. Not bound: UI_OptionsController, UI_Wheel_Options, UI_DateEntry, UI_PC_Help_Bar. Help / three-button dialogs: task AL. |
| M3 | Boot / attract | LATER | EA/THX logos, intro FMV (needs a VP6 decoder for `MOVIES/*.vp6`), splash, language select, loading tips. |
| M4 | Front-end 3D scenes | LATER | Showroom platforms (`FRONTEND/PLATFORMS`), car rotate behind Main/Car Select. |
| M5 | Customise car and performance tuning | ACTIVE (~55%) | Customize hub, visual parts, rims; performance shop with all retail upgrade effects (engine, ECU, turbo, transmission, tyres, weight, brakes, suspension, nitrous bottle + NOS torque/grip, 647a386); paint shop with body/rim colour. Vinyls: task AP. Missing: caliper/muffler colour rendering, UI_PerformanceTuning family + dyno, spinners, hydraulics, ICE. |
| M6 | Career core | ACTIVE (~65%) | Career DB, Stage 0 intro + car lot, free roam event zones, retail engage cues, world map + GPS, shops (car lot / perf / paint), SMS delivery + mailbox, rewards, unlocks, save schema 5. sponsors (b8f083b). Next: UI_Status_* career status + magazine/DVD covers (task AS), crib, hidden races. |
| M7 | Race-mode parity | ACTIVE (task F merged f34cd87) | Done: dimensional drag model (drag top speed fixed), drag shift grading/over-rev, drift chains + points ranking, Lap KO and URL tournament rules, race-option host plumbing, career payout on results. Next: FE option rows (task J addendum), HUD captions for shift grade/drift multiplier/KO/URL. |
| M8 | Audio | ACTIVE (~50%) | Retail banks, mixer, impact/skid/road/shift effects; native engine recordings for 12/44 cars (rest on bank fallback), crash levels fixed. Menu sounds (1db5edb); EA Trax decoder, selection page and playback are present. Open: turbo/NOS sounds, surface loops, speech, and remaining music mapping/interactive data. |
| M9 | HUD parity | ACTIVE (~75%) | Speedo/tach, position/laps/time, drag/drift HUDs, minimap (higher quality), GPS arrow, rear mirror, SMS envelope, bank. NOS gauge wired to the bottle (647a386). Missing: music chyron, some M7 captions. |
| M10 | Replay | DONE (core) | From the pause menu and after the finish: cars, engine sound, smoke, tyre marks, nitrous flame, tyre and impact sounds, glow and motion blur; control bar, seek, slow motion. Open: slow-motion engine pitch, the original's automatic cameras; see REPLAY.md. |
| M11 | 2-player split screen | IN PROGRESS | Player-2 car select, split viewport, two HUDs, separate input bindings and 2P results are built. Open: distant-player streaming, some player-2 effects/audio and manual gears; two-view frame time has not been measured on a device. See M11-SPLIT.md. |
| M12 | LAN | ACTIVE | Game list, room, race and results are playable. Outrun runs in rooms too (time limit, points, results; tried with a host here and one real guest on a second machine). Race sync was tried with two real games on two machines; menu flow was tried with one game and a stand-in, not two real games. Not tried on iOS. Open: failed-race reporting, other-car effects/parts and remaining menu features; see M12-LAN.md. |
| M13 | Online | LATER | Same screens as M12 over the internet. Retail used EA/GameSpy servers that no longer exist, so this needs a replacement matchmaking design (owner decision: self-hosted or community server; nothing is exposed from the dev Pi). Builds on M12. |

Evidence (file:line) for every row is in [M1-PLAN.md](M1-PLAN.md) §(a) and §(b).

## M1 work units
One owner per file; units integrate only through the frozen API in M1-PLAN.md §(c).

| unit | files | status |
|---|---|---|
| W0 string table | `src/ugui/ugui_strtab.c`, `tools/ugui_test_assets.inc` | DONE 364a0f5 — `make ugui-test` 10034/0 |
| U2 catalogue | `src/game_catalog.{c,h}`, `tools/game_catalog_check.c` | DONE 696308b — 104 events / 6 regions / 44 cars (29 player) |
| U3 game flow + input script | `src/game_flow.{c,h}`, `src/input_script.{c,h}`, tests | DONE 4818617 — 252/0, 48/0 |
| U4 touch overlay | `src/touch_controls.{c,h}`, `src/ui_flat.{c,h}`, `src/controls_sdl.{c,h}`, test | DONE 9069f0a — 291/0 (drawing not yet rendered) |
| U1 front-end carousel + menu | `src/fe_entries.*`, `src/fe_screen.*`, `src/fe_menu.*`, test | DONE c832017 — fe_screen_test PASS; retail UI_Main/QR mode/loading render |
| R1 screen-binding research | `docs/cleanroom-settings/SPEC_GUI_FE.md`, `src/fe_binding.h` | DONE (task B, merged 7d7fdba) |
| U5 track select | `src/fe_track.c`, `src/gui_view.{c,h}` | DONE (task B) — track name shows the event number when no name string is found |
| U6 car select | `src/fe_car.c` | DONE (task B) — thumbnails blank (pool assignment unknown) |
| U7 post-race | `src/postrace.{c,h}`, `src/ugui/ugui_assets.c` | DONE (task B) |
| Integration (Phase-1 part) | `src/main.c`, `Makefile` | DONE af10545 — menu on bare launch, Quick Race→race, pause Restart/Quit to menu, Free Run, touch overlay, `--input-script`; gate passed (see CHANGELOG) |
| Integration (Phase-2 part) | `src/main.c`, `Makefile` | DONE a6b5c81 — gate: 91/91 tests, xvfb 4/4, drive + shots identical, S1/S2/S3 + S4 (finish -> results -> restart) pass |

M1 gate (all must pass): full test suite; new unit tests wired into the Makefile; invariance checks above;
scripted end-to-end scenarios S1–S3 from M1-PLAN.md (menu on bare launch; Quick Race drag 4201 with track and car
switch, finish, results, restart, pause, quit to menu, Free Run, quit; same flow on the GLES/iOS host build).

## Platform and collision work outside the milestone table
- iOS/iPadOS (TestFlight) is the owner's main test platform. Build 8 (f34cd87) is the latest; render backing capped at
  ~2.1 Mpx and every launch writes `Documents/OpenUG2-perf.csv`. Rendering performance (scaled scene target, draw cost):
  task L. Frame-time report tool: task K.
- Collisions: highway crash barrels are breakable props; fall-through recovery puts a fallen car back on the road
  (4231243). A barrier pass-through at speed reported on device is being located with `race_events_check --drive
  --escape-audit`.

## Decisions taken (may be revisited by the project owner)
- Front end must be the retail FNG flow; an invented menu only where the retail path is shown to be blocked.
- Main-menu entries not yet implemented are shown disabled with retail art.
- Quick Race offers all player cars until career unlock rules exist.
- Free Run uses region STREAML4RA until the whole city can be streamed.
- Boot goes straight to the main menu until M3.
- Touch overlay is a platform adaptation: shown on first touch, hidden when a pad or keyboard is used.

## Open questions
- Retail captures of the front-end flow (screen order, inserted entries, post-race actions) to replace `[inferred]`.
- EA Trax music streams are not present in the reference install.
