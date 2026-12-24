# M6 — Career core (slice S1 + wiring)

Status: S1 playable loop wired on `parity/m6-career` (2026-11-15). Owner: orchestrator.

Tags: **[data]** read from the player's own retail files; **[inferred]** a policy chosen here that owner captures of
the real game must confirm; **[code]** existing OpenUG2 behaviour. Clean room: only data files, never the executable.

## What works

Main > Career → the retail Career screen (`UI_StartCareer.fng`: Resume Career / Start New Career) → free roam in the career city (STREAML4RA) → drive into an event zone below 30 km/h → the HUD
shows `ENTER RACE: <name> $<purse>` → Enter Race → the event loads in its own region → results → bank cash and
reputation are paid → Continue → back in the city at the pre-race spot → after the stage's wins the next stage's
events appear on the map. Quit to Main saves the free-roam pose; Career then continues the saved career.

Historical headless proof (`--career-dev 1`, before [retail reward parity](CAREER-PAYOUTS.md)): new career, the 5 Stage-1 races won, bank 1250, reputation 500, stage 2 opens,
the stage-2 sponsor popup now asks for a contract. Signing Streetglow adds 1275 (bank 2525);
selected sponsor races pay their existing purse, and URL wins add the contract bonus. A second run
continues the saved career and selected sponsor.

## Modules (pure C99, no SDL/GL)

| File | Role |
|---|---|
| `src/career_data.{c,h}` | Reads GLOBALB.BUN chunk 0x80034A10 (first copy: 224 races x 136 B, 6 stages x 80 B, string blob), PathsFreeRoam.bin 0x3414A (116 locator zones), TrackPosMarkersFreeRoam.bin 0x34146 (markers) [data] |
| `src/career.{c,h}` | State, availability, zone hit, result apply, stage gate, save file `<profile dir>/openug2_career.bin` |
| `src/career_host.{c,h}` | Glue for main.c: begin / zone / engage / result / return / suspend / icons / prompt |

Tests: `make career-data-test` (synthetic, 13634 checks), `make career-test` (198 checks),
`OPENUG2_DATA=... make career-data-check`, `OPENUG2_DATA=... make career-host-check` (a whole Stage 1 under ASan/UBSan).
Data checks exit 77 (SKIP) without `OPENUG2_DATA`.

## Host wiring (main.c, fe_menu, fe_profile)

| Hook | Where |
|---|---|
| Career data load, Main > Career enabled only when it loads | after `fem_create` (`ch_init`, `fem_set_career`) |
| Career screen: Resume (only with a save, focused), New (with a save: a second choice confirms, label `CONFIRM_OVERWRITE_SAVED_GAME`) | `FEM_SCR_CAREER` in fe_menu, entries `fe_career_entries` |
| Career request: 0 = resume, 1 = new | `FEM_REQ_CAREER` → `fem_persist_profile` → `ch_begin` → `gf_start` |
| Enter Race inside a zone (key, pad, touch `enter_race`) | `career_zone` beats the outrun challenge |
| Result → reward + save | `GF_CMD_OPEN_RESULTS` → `ch_on_result` |
| Continue → city at the pre-race pose | `PR_ACT_CONTINUE` → `ch_return`; focus override in `prepare_map_switch`, same-track reload |
| Restart from results = new attempt | `PR_ACT_RESTART` clears `resolved` |
| Quit to Main → save pose, unfinished race = aborted | `GF_CMD_OPEN_MAIN` → `ch_suspend` |
| Map icons (available career events only) and the notice | HUD free-roam block (`ch_icons`, `ch_prompt`) |
| Profile rename keeps the career save | `fep_rename` copies `openug2_career.bin` before removing the old folder |
| Developer automation | `--career-dev PLACE`: engage the first available event, finish in PLACE, Continue |

## Data facts used

- Race record: name/locator strings, hashes, unlock mode/arg, purse (+0x30), type (+0x0F), category (+0x34),
  stage (+0x37), heats (+0x18: event id, dir, laps), AI count (+0x7C), hidden (+0x7F) [data].
- Stage 1 = 4013 L4RA, 4101 L4RA, 4201 L4RB, 4311 L4RC, 4602 L4RF, purse 250 each [data].
- Zones are 8x8 m squares in L4RA coordinates; the race itself runs in the heat's region [data].

## Career start sequence (task AX)

The retail new-career sequence is: opening movie → a scripted drive in a preset car → the player loose in
Bayview with that car. What the data says about each step:

- **[data] The drive is a real race.** Stage 0 (`0x34A18` row 0) holds 5 races (`0x34A11`): the scripted story
  events `DDAY_EVENT_A` (shop hash `CC_CAR_LOT_1`, `preset_hash = ug_hash("DDAY_PLAYER_CAR")`) and `DDAY_EVENT_B`
  (shop hash `CRIB_1`, unlock arg = `DDAY_EVENT_A`, and the stage's `final_race`), plus three hidden world races.
  `STAGE_0_CIRCUIT_0` is the playable one: event **4011** in L4RA, **2 laps**, purse **400**, rep base **100**,
  `nai` 3, `hidden` 1, unlock mode SCRIPTED with no argument — so it is always available and never on the map.
  Stage 0's `req_total` is 1, met by `DDAY_EVENT_B`.
- **[data] The car is the 350Z.** GLOBALB top-level chunk **0x80030220** (data at 0x76e988, 26 368 B) is the
  scripted-race preset table: **32 records × 824 bytes**, `{u32, u32, char[32] car folder at +0x08, char[32]
  preset name at +0x28, stock-car record}`. Row 0 = **350Z / DDAY_PLAYER_CAR**; `LANCEREVO8 /
  DDAY_PLAYER_CAR_OLD` and `RX8 / DDAY_PLAYER_CAR_OLD_RX8` are the same scripted car in earlier builds, and the
  rest are `DEMO_AI_*`, per-rival (`CALEB_GTO`, `NIKKI_MUSTANGGT`, `SNOOP_DOGG`, …) and `DEMO_PRESET_n` rows.
  A race's `preset_hash` names a row, so `DDAY_EVENT_A` names the 350Z — the owner's report is in the data.
  **The preset rides on the objective, not on the drive**: `STAGE_0_CIRCUIT_0` (row 64) has `preset_hash = 0`,
  only `DDAY_EVENT_A` (row 86) carries `DDAY_PLAYER_CAR`. So a rule that reads the drive row's preset alone finds
  no car and drops the whole prologue — the first version of this task did exactly that and silently fell back to
  the car lot. `cr_intro_lot` finds the stage's scripted objective with no unlock argument and a shop (`DDAY_EVENT_A`;
  `DDAY_EVENT_B` is gated behind it), and `cr_intro_car` uses that row's preset when the drive row has none.
  `career_data.c` reads it (`CdPreset`, `cd_find_preset`); `cd_find_preset(cd, ug_hash("DDAY_PLAYER_CAR")) == 0`.
- **[data] The movie is a named `MOVIES/*.vp6` row.** GLOBALB chunk type **0x39020** at 0x7a2a00 is a run of
  48-byte records (`{u32 type 0x39020, u32 40, 0x11 padding, char[32] name}` at a 0x30 stride); the 29 rows are
  `ealogo`/`ealogo_dn|du|en|fr|gr|it|sp|sw`, `THX_logo`(_fr/_it), `FMVOpening`, `PSA`, `Scene01`,
  `Scene05`–`Scene20`, the tutorial reels (`DragTut`, `DriftTut`, `StreetXTut`, `TeamDriftTut`, `OrganicsTut`)
  and the neighbourhood reels (`IndustEast`, `IndustWest`, `Suburban`, `UpperClass`, `Track11`). `MOVIES/` ships
  exactly those (`Scene01_en.vp6` = 41 MB, the largest). Playback is `GLOBAL/GlobalB.lzc@0x797200
  IG_PlayMovie.fng` (a kind-7 `UG_OBJ_MOVIE` node) driven from `FrontB.lzc`'s `LS_BlankMovie` / `LS_THXMovie` /
  `LS_PSAMovie`; VP6 itself is milestone M3.
  **[inferred]** the career-start cinematic is `Scene01`: the logos and `FMVOpening` are boot/attract material and
  the scene rows are numbered from 1, `Scene01` being the only one that plays before the first race.
  **[inferred: retail order]** the scene after the prologue drive — Rachel at the airport, where the loan is
  handed over — is `Scene05`: the list runs `Scene01`, `Scene05`, `Scene06` … with no `Scene02`–`Scene04`
  anywhere in the table or in `MOVIES/`, so `Scene05` is the next story beat the data can actually name, and
  `MOVIES/Scene05_en.vp6` is shipped. `ch_intro_finish` logs it through the same hook
  (`career: intro movie Scene05 (not played)`) immediately before the hand-over line, so the log reads
  movie, drive, second movie, hand-over, first instruction.
- **[data] There is no airport *spawn marker*, so the hand-over pose is derived from the airport's geometry.**
  The Airport is a Bayview neighbourhood (`NEIGHBOURHOOD_AIRPORT`, `ENGAGE_TIPS_AIRPORT_SUBJECT/BODY` in
  `LANGUAGES/Labels.bin`, `LOCATION_ICON_AIRPORT` in GLOBALB), and its `SGN_AIRPORTWELCOME` / `XB_AIRPORT*`
  strings are scenery mesh names. `TrackPosMarkersFreeRoam.bin` (0x34146) has 25 hash-only markers and every one
  is a shop name — car lot, crib, … — none for the airport. The prologue's own `STAGE_0_CIRCUIT_0` locator zone,
  `CIRCUIT_0`, polygon (`349,-489 | 357,-489 | 357,-481 | 349,-481`) centre **(353.0, −485.0)**, is therefore not
  the hand-over: it is an 8×8 m race locator on the track the drive just ran, and the retail hand-over is a parked
  car, not a start line. It still has to be named (it is the only Stage-0 scripted/hidden/`CIRCUIT_0` row in the
  table, i.e. the discriminator `cr_intro_spawn` uses to tell a retail-shaped opening from data that has no
  prologue at all), and for data with no such locator `cr_intro_spawn` still falls back to the grid-corner
  derivation.
- **[data] Superseded 2026-11-28: the hand-over pose comes from the retail data.** TRACKS/ROUTESL4RA/TrackPosMarkersFreeRoam.bin (chunk 0x34146) holds exactly one start grid, `ForwardStartingPosition` (name hash 0x8e55c895, 8 slots), on the deck in front of the airport terminal; slot 0 is (1695.2, -883.6, 53.5). `cr_intro_park()` (src/career.c) places the loaned car there with the marker heading, without the road snap, and keeps `CR_INTRO_PARK_*` below only as the fallback for data without the marker. Right after the hand-over the GPS is pointed at the first objective (CC_CAR_LOT_1). The paragraph below records the earlier inferred pose.
- **[inferred: retail gameplay] The measured hand-over pose.** `--career-airport-survey` walks the live city scene
  and prints the world box of every mesh whose short name contains `AIRPORT`; the airport complex spans
  **X[1618.9 .. 1829.7] Y[−1063.3 .. −546.8] Z[23.8 .. 46.1]**, the terminal (`XB_AIRPORTENTB_1A_GH_00`) stands at
  X[1663.5 .. 1700.5] Y[−835.1 .. −754.2] (its front edge **Y = −835.1**, centroid ≈ (1682.0, −794.7)) and the
  multi-storey car park (`XB_IP_AIRPORTPARKBLD_1A_00`) at X[1738.6 .. 1829.7] Y[−817.8 .. −634.2] (centroid ≈
  (1784.2, −726.0)). The pose in front of the glass, in the open deck rather than a road lane, is
  **`CR_INTRO_PARK_*` = (1690.0, −940.0, z 24.4, heading 1.5708)** — 45 m straight ahead of the terminal facade,
  which is the 40–80 m the owner's screenshot shows. `--career-report-pose` confirms it in the live world:
  `area IP` (the airport's own area code, fused onto the nav graph), `nav 13080`, and a 108-node / 2976 m route to
  `CC_CAR_LOT_1`, so the objective arrow points off past the terminal rather than into it. Bank 0 is the free-roam
  default: the pose carries no banking, and the engine snaps the car to the road's own heading on placement
  (pre-existing behaviour, not part of the hand-over).
  **Trap for the next reader:** the L4RA `.BUN` world boxes are *not* the live city's (offline, `TRN_` spans only
  X[−3308 .. 2017]), so this pose had to be measured through the loaded scene, not from the file — offline-only
  derivation puts the car in the wrong place.
- **[data] Nothing at Stage 0 sells the 350Z, and that is the argument for lending it.** The car-unlock table
  0x34A1F lists 24 cars with their unlock races; 350Z unlocks at `S4_URL_2` (stage 4), so no Stage-0 car lot row
  names it. `[inferred: retail gameplay]` Opening the career with a car the player can never buy would make it a
  permanent reward, so `cr_new_intro` writes the preset into `car` only and leaves `owned[]` empty: the 350Z is
  driven, not owned.
- **[code] What "lent" costs, mechanically.** Because every store/upgrade/sell path indexes `owned[]` through the
  active car, a car in `car` but not in `owned[]` is automatically unstorable, un-upgradeable and unsellable — no
  new flag is needed, and `CR_REC_BOOKED` (which the first cut of this task used to book the car-lot objective)
  went away with it: `nowned` stays 0, so the host's must-buy lot is still a must-buy lot, and the objective stays
  open until a real purchase at the lot closes it, which `cr_lot_buy` already does for a car-lot row. `cr_lot_buy`
  replaces `car` with the purchased car, so that is the loan being handed back and nothing has to revoke it; its
  "you already have that one" guard requires `cr_owns`, so being sat in the loaned 350Z blocks neither buying it
  nor buying anything else. A save made before the purchase therefore resumes in the loaned 350Z, not in an owned
  one, and `career_test`/`career_host_check` assert exactly that round trip.
- **[data] The two unlock columns are all-or-nothing.** `cr_region_pick` accepts a column only when *every* car
  its unlock rows name is installed, so a catalogue missing one unlock car (the 350Z among them) has no valid
  column B and a new career lands on column A — whose Stage-0 car lot is a *different* seven starters (adds
  `MIATA`) rather than column B's six. This is a property of the table, not of the prologue; it surprised the host
  check when a test catalogue dropped the 350Z to exercise the no-prologue branch.

OpenUG2 implements the sequence without the movie (see `handoffs/TASK-AX-LOG.md` for the decisions):
`ch_begin(new)` → `career_intro_movie("Scene01")` (logs `career: intro movie Scene01 (not played)`) →
`ch_intro_start` launches `STAGE_0_CIRCUIT_0` in the 350Z → the result goes through `ch_intro_finish`, which
names the second scene (`career: intro movie Scene05 (not played)`), records the post-prologue state
(`cr_new_intro`: stage 0, `intro_done`, the 350Z *lent*, the car-lot objective `DDAY_EVENT_A` left open) and
launches free roam at the airport car park. `ch_post_intro` then names what the first instruction announces
(`career: first message after the hand-over: CC_CAR_LOT_1`), so the log itself carries the retail ordering;
when a save written before the hand-over is continued instead, `ch_begin` prints the same hand-over line from
the same derived numbers, so the sequence is said exactly once on either path. **No schema bump**:
`intro_done` is a new field of the TLV
save and every older save (any stage, and a stage-0 career with no car) keeps its previous behaviour — resume at the
saved pose, forced car lot.
**[inferred: retail gameplay] A hand-over that never reached the results page owes the lot back.** The retail
opening pays its purse on a *finished* drive and the player then drives the loan to the lot themselves. A
headless run closes the drive early two ways — the developer's word (`--career-dev`, which arms the buy) and
the player's own race pause ("Return to Explore Mode", which pays nothing and has no results screen the
promise could live on). Both leave the same state: Stage 0, `nowned == 0`, a borrowed car, a measured 2976 m
route to the lot. So `ch_intro_finish` queues the must-buy lot (`ch->lot_pending`, consumed by `main.c` once
the free-roam launch is live) for either of them; `career_host_check` pins it. The gate steps `s7m` and
`s7s_shop_ask` use that pause path — a bare key on the post-race results page restarts the race instead of
continuing, so the pause is the only player key route out of a drive a script cannot steer.
`cr_intro_race` also excludes shop rows (`!shop_hash`) — the car-lot objective is hidden, SCRIPTED-unlocked and
argument-free like the drive, and only that clause keeps the two apart. Leaving that objective *open* (rather than
booking it, as an earlier cut did) is what makes the hand-over honest: `count_wins` only counts races, and the
Stage-0 `req_total = 1` is now satisfied by the purchase the player actually makes at the lot, not by a cutscene.

## Inferred policies (replace from owner captures)

0. The hand-over spot is the airport car park, `CR_INTRO_PARK_*` = (1690.0, −940.0, z 24.4) heading 1.5708,
   derived from the live airport meshes as above; the pose is named in the log (`spawn airport car park`) and
   pinned by `career_host_check`. For data with no scripted prologue at all `cr_intro_spawn` still falls back to
   the free-roam zone closest to the city's minimum-x/minimum-y corner, printed as `spawn derived corner (x y)`.
   Both print their numbers so one owner capture can replace the constant. The placement line that follows is
   that pose after the host's ordinary road-snapping, so it differs from the stored pose by a few metres and a
   snapped heading; that snapping is pre-existing free-roam behaviour, not part of the hand-over.
0b. The drive ends on a player action, not on a win. The retail race pause offers "Return to Explore Mode"
   and confirms it with a dialog; `FE_ACTION_EXPLORE` had no handler in this host, so the entry resumed the
   still-armed race. It now returns the career through the same call the results page makes
   (`ch_intro_finish` while the opening is pending, `ch_return` afterwards), which resolves the drive and
   places the player at the hand-over pose. Leaving counts as did-not-finish (`RR_FAIL_DNF`), which is also
   what `--career-dev` uses to shorten the drive, so neither pays the 400-dollar purse: a Stage-0 career
   that has not earned it must not be able to buy the lot car. Quit to Main Menu is not this exit — it goes
   through `ch_suspend`, which saves and deactivates the career, and the hand-over never happens.
1. Stage 0 is no longer skipped: a new career runs the opening (movie hook, scripted drive, hand-over) and
   then sits at stage 0 with bank 0, owning the story car, with the crib as its objective. This replaced the
   earlier policy of starting at stage 1; the stage is still 0 and `req_total` is still 1, and the booked
   hand-over does not satisfy it (`CR_REC_BOOKED` is skipped by the win count), so the crib race is still
   required to leave Stage 0.
2. First wins pay the retail purse and margin-based reputation. [Career payout trace](CAREER-PAYOUTS.md).
3. No longer inferred: stage ends, unlocks, contracts and race movies follow the executable, see [CAREER-WALK.md](CAREER-WALK.md).
4. Engage below 30 km/h inside the zone; text `ENTER RACE: <name> $<purse>` (retail ENGAGE_* dialog not yet used).
5. Career screen order Resume, New; New over an existing save needs a second choice; no Load (one career per profile). UI_StartCareer's header text resolves to the Options caption, so the host titles it with `UI_MAIN_CAREER`.
6. Career race difficulty medium; laps from the heat; car = the car in use.
7. Continue returns to the pre-race spot (nearest surface, saved heading).
8. Career needs a saved profile; an in-memory default profile is saved on first Career.

## Not yet (next slices)

The VP6 movie itself (the hook is logged, not played), UI_CareerSelect / world map, ENGAGE dialog art, SMS, multi-heat
URL tournaments and per-race AI count (M7 race rules), DVD/magazine covers, car/part unlocks, shops, retail save import.


## Sponsor contracts

Stages 2–5 now offer their five retail contracts through `UI_SponsorPopup`,
`UI_Sponsorship_new` and `UI_RewardsSponsor`. Selection and signing credit save
atomically; schema 6 migrates older careers to unsigned contracts. Selected
sponsor events unlock and count toward stage progression; first URL wins add
and display the contract bonus. See [SPONSORS.md](SPONSORS.md) for decoded
fields, inferred eligibility/race selection, and remaining DVD-cover limitations.

### Story movie placement vs the retail video (2026-12-12, lead)
The audit video (reports/parity/ref-yt/full.mp4) shows a comic-style story movie at **18:20-19:00**, straight after the
ShopEnter1 drive-in at the first car-lot visit (panels "A little late with Rachel's ride", Rachel reclaiming her car), and
another at **~04:20** ("Welcome to Bayview") before the airport hand-over. Sampling `Scene05_en.vp6` (42.8 s) shows the same
letterboxed green-tint style with Rachel; `Scene06_en.vp6` is 74.7 s. OpenUG2 plays Scene05 at the airport hand-over
([inferred] above) and nothing at the lot. Open: which movie plays at the first lot entry and which at the airport,
from the career stage/movie trigger code (movie list GLOBALB 0x39020, player 0x797200) - not yet traced.
- 2026-12-13: Scene05 now plays from the CC_CAR_LOT_1 shop record at the end of the drive-in when that visit resolves the
  current objective. **Not yet exercised by any automated run**: every gate path reaches the lot either through the
  developer placement (`--career-place-shop`, which opens the must-buy lot directly, career_host.c:371) or on a second
  visit (objective already resolved, so correctly no movie). Needs a first-visit drive test.
