# Post-race screen family

[data] Retail layout evidence comes from `tools/fng_dump.py` on
`GLOBAL/InGameRace.bun`: `UI_PostRaceResults.fng`, `UI_PostRace_TournResults.fng`,
`UI_PostRace_TournStandings.fng`, `UI_PostRaceReward.fng`, `UI_PostRaceStats.fng`
and `UI_PostRaceWorldMap.fng`. The existing action carousel is `UI_postrace.fng`.
All driving HUD layers (retail instruments, map, race labels/banners, diagnostic
fallbacks, rear mirror and loading overlays) are suppressed while any post-race
page is open. The 3D scene and HUD state sampling remain available.
The five new identity sets cover every object (440 total), not only dynamic text.
`fe-binding-check` verifies hashes, GUIDs, parent GUIDs, object types and resources.

[observed] For a non-tournament career race, flow is results → reward → action
menu → save confirmation; the HUD finish message precedes it.
A career race with several heats shows round results → standings → action menu after each heat, and the
reward only after the last (`0x4c0050`, `0x4c00c0`, `0x4f3f20`); a URL race with one heat is an ordinary race.
Quick races retain the earlier inferred sequencing, with a statistics page. Next labels are authored on results,
reward and standings; stats has Back, and the map has Accept. These captions do
not establish an executable transition graph: cross-package order and the
forward stats caption are inferred. Race Stats remains available from the menu.

[data] Keyboard Return and controller A advance; Escape/controller B go to the
previous page (or quit on the first page). R/controller X restart. The menu
uses Left/Right or controller D-pad to select Restart, Continue or Quit. Touch
uses bottom-left Back and bottom-right Next/Accept, with carousel arrow/centre
taps on the menu. Restart remains available on the original results caption.
Restart/Continue/Quit are returned to the host only when selected; intermediate
Next actions never launch the next tournament round or credit a second reward.

[data] `PostRaceInfo` is copied on opening. Career cash and reputation come from
`g_career.outcome.reward` after `ch_on_result`, including zero on a failed result.
The outcome contains stage before/after but no list of newly unlocked objects;
no unlock names or counts are fabricated. Quick races have no reward page.
The existing career reward policy is provisional; presentation does not replace
it with a new purse or grant anything itself.

[data] Race time, drift points and banked/cancelled drift counts come from the
host. Per-race speed measurements reset when an event is armed and when racing
begins. Each unpaused physics tick samples planar velocity magnitude in km/h:
top speed is the maximum and average speed is the speed integral divided by
sampled racing time. Countdown, paused and finished ticks are excluded. Lap races
record elapsed time between real lap-line crossings, including the final lap
whose progression counter is clamped at the lap limit. Partial laps, knockouts
and developer-forced finishes do not invent a completed lap; Best Lap remains
empty until a real lap completes. Drag shift counts remain unavailable. Reusable stats row templates are authored outside the visible
frame; their placement and English measurement captions are inferred. URL round
results use that round's places, elapsed times and awarded points. The standings
page sorts cumulative places/points independently. Missing entrants and values
are hidden, including authored sample values and countdowns.

[data] The career post-race map reuses `fe_worldmap.c` loading, TrackInfo projection,
retail `TRACKMAP4000` texture and player marker. Its outer frame is the post-race
package. It shows the finish pose supplied by the host and does not select or
teleport to a destination. [inferred] The earlier recap-before-menu policy remains
in the tournament career flow; retail map eligibility requires further evidence.

[data] `MU_QuickRaceCarSelect.fng` was inspected in FrontB. It is a car-select shell
with Select Car/customize/back tags, not a post-race page. The car-selection module
is outside this task's owned files; its gap remains recorded separately.

## Verification

`make postrace-test` exercises every supported race kind in quick/career flows,
copy isolation, backward navigation and keyboard/controller/finger input without
retail data. `make postrace-check` additionally opens all family packages on retail
data, checks bound values and captures each page in three presentation fixtures.
`POSTRACE_SHOTS` chooses the output directory. Fixtures deliberately distinguish
round order from cumulative standings. Host race scripts supply separate live
career and quick-race evidence. Evidence and exact final check counts are recorded
in the external task log; no data files or workstation paths belong in this tree.

## Action carousel entries (2026-12-10)

The post-race carousel (`UI_PostRace.fng`, InGameRace.bun chunk 0x4dc80) is built by retail builder `0x4bee10` (factory 0x7f8a60 → 0x4f3940 → 0x4e94c0 → 0x4d7160). It inserts entries in this order:

| Entry | Label | Icon | Condition / site |
|---|---|---|---|
| Next Race | 0x23f359b8 | 0x12bb5ea2 | a following heat exists (0x513fa0), 0x4bee6f |
| Return to Explore Mode | 0xc3e5bcdc | 0x62aa0df6 | career ([0x850078]==1, 0x4bee26), 0x4beeb8 |
| Return to World Map | 0x5e670a9e | 0x3109913c | career and map-launched race ([0x85ba67]), 0x4bef17 |
| Restart | 0x80833fc2 | 0xb295a6b6 | 0x4bef64 |
| Race Stats | 0xf82df37e | 0x70bb9626 | 0x4befb1 |
| Replay | 0x7840428a | 0x84d1d864 | recorded replay exists, 0x4bf01c |
| Quit to Main Menu | 0xc7e1420c | 0x4c9e34e6 | 0x4bf065 |

The first entry is centred (`0x4d71e5` → `0x538a30`). The retail video (11:16) shows Return to Explore Mode centred and selected, with Restart to its right and no left arrow.

"Continue" (`0xde02cf84`) is the **footer** button text, not a carousel entry. `0x4983cd` writes it into the `CAR_STATS` object named at `0x78f864`. The footer flags are 0x30404 (`0x7f8a68`, applied at `0x4d7233`): Button1 Continue (`0x9f1b2c7a`), Button2 Back (`0x1c0787e6`).

OpenUG2 (`postrace.c` `menu_entries`) now follows this order. Next Race needs a career race and `url_round < url_rounds`; only it starts the next heat, and Return to Explore Mode leaves the series. Race Stats reopens the stats page and returns to the carousel. Return to World Map and Replay are absent because OpenUG2 tracks neither a map-launched race nor replays, so their retail conditions are false.

The in-panel PC footer pills use the shared PC help-bar artwork; see
[POST-RACE.md](POST-RACE.md) for the first-race re-audit and remaining gaps.
