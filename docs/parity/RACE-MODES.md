# Race mode parity investigation

Addresses refer to the retail PC 1.2 executable. Observed code and asset facts are distinguished from port approximations below; synthetic tests alone do not establish retail parity.

## Drift

The port scores through `rr_drift_step` (`src/race_rules.h`), banks on quiet or finish, cancels an unbanked chain on host fall-through recovery, and ranks by points. The row-0 arithmetic and multiplier controller are traced, but the host still approximates some inputs and scheduling. A hard wall hit cancels the chain by the retail impulse rule, and in downhill drift so does a hard hit on a traffic car; two racers touching never does. The bonus-zone producer remains unidentified. See `DRIFT-SCORING-TRACE.md` for the current address trace and limitations. `0x53f8a0–0x53f8c2` clears the opponent field for the downhill subtype; stadium drift uses the field builder. The drift HUD comes from `InGameDrift.bun`.

## Drag

`0x594f20–0x59501b` computes quality from the fitted per-gear optimum and a class-dependent window; the below-optimum ramp spans 0.95 of that window, and the narrow above-optimum interval ends in an over-rev result. At `0x594fc0–0x594fea`, positive shift samples are quantized. `0x4c73b6–0x4c748e` selects the good/perfect captions at quality 0.5, while `0x4c75d9–0x4c769a` handles short/over-rev. The sample lasts 0.5 seconds (`0x5a16c3–0x5a16e2`); the caption uses the authored `ZoomIn` animation in `HUD_Drag.fng` from `InGameDrag.bun`. English keys are `HUD_SHIFT_PERFECT`, `HUD_SHIFT_GOOD`, `HUD_SHIFT_SHORT` and `HUD_SHIFT_OVER`.

The host caption path uses `hud_race_drag_quality` and the fitted shift window (`src/main.c`); the separate physics `rr_drag_grade_value` still uses provisional fixed RPM thresholds and does not determine the HUD caption. The perfect-shift speed boost remains undecoded. Further detail is in `HUD-GAUGES.md`.

## Lap Knockout

The Quick Race options path at `0x4b4063–0x4b4081` sets three opponents when knockout is selected. `fet_race_options` implements that constraint. The host tracks the leading completed lap and calls `rr_knockout_lap` once per new lap; the last surviving car by progress is eliminated and the last survivor wins. `HUD_KNOCKED_OUT`-family language text is surfaced by the host. See `QUICK-RACE-SETUP.md` and `M7-RACE-RULES.md`.

The retail elimination, tie, and player-exit rules have not been identified; the port's rules and short-lived knockout notice remain inferred. `0x4b4068`, `0x4b3e14`, and `0x4b3903` concern the retail option controllers, not proof of elimination semantics (see `UPSTREAM-BUGS.md`).

## URL tournaments

The executable table at `0x7f7b8c` contains 32-bit place awards 8/6/4/3/2/1. The winner comparison at `0x528737–0x52875c` prefers the player on an equal top total. `rr_url_record` maintains points across heats and `rr_url_undo_last` removes a restarted heat's awards. The Quick Race host builds a three-course sequence from the selected URL course; this grouping remains inferred. Unfinished cars are placed by estimated time when the player finishes (`0x607534–0x607546`), as in every other race.

Career heats come from the race record. Of 224 career races only 19 have more than one heat, all of them URL races; five URL races have a single heat and run and reward like an ordinary race (`0x4c0050`, `0x4c00c0`, `0x5288d6–0x528964`).

| What | Rule | Address |
|---|---|---|
| A heat | its own track, direction and laps | `0x532310–0x53232d` |
| Direction | bit 0 of the heat's direction byte; applies to every career race, 64 heats run backward | `0x532ee4–0x532f0d` |
| Field | opponent count and names from the record, the same in every heat | `0x5260db`, `0x5261ef–0x526203` |
| Carried over | points; the start place of heat 2 onward is the previous finishing place | see `CAREER-PAYOUTS.md` |
| Between heats | round results, standings, then the action menu with Next Race first | `0x513fa0`, `0x4bee6f` |
| Reward | once, after the last heat, for the highest total | `0x528737–0x52875c` |

The port follows this in `src/career_heats.h` and `src/career_data.c`. A point-to-point race runs between its `StartLine` and `FinishLine` markers (`0x5ee679–0x5ee8a7`), which matters for backward drag races whose map outline is longer than the race. Where the lane network stops short of the finish marker (4179), the port carries the course straight on to it over connected ground; that step is the port's own. A start marker's height is replaced by the ground query (`0x5eb7d0–0x5eb7f4`): the highest surface at most a metre above the marker.

Not covered: the record's traffic level (`+0x36`), which picks a count from the track record (`0x4fea20–0x4fea56`). Two backward courses still lose an opponent in `race_events_check --source-ai --reverse`: in 4201 (drag) one car takes the upper road at the fork near (-275, 975) and stops there; in 4002 (circuit) one car stops at a wall corner near (183, -989). The post-race assets include tournament standings and points captions (`InGameRace.bun`).

Retail Quick Race course grouping and non-player tie handling remain unverified; the points table and player-tie comparison do not establish them.

## Street X

Street X is mapped to `N2_RACE_STREETX`, has a dedicated `HUD_Short_Track.fng` layout and uses the ordinary lap/position field. The host disables nitrous for Street X (`src/main.c`); the frontend defaults to three opponents and allows zero to three. Retail Quick Race defaults are set at `0x4b2c45–0x4b2c69`; race setup dispatches at `0x53fc48` to the race-specific setup paths. The available Street X course IDs and frontend evidence are in `QUICK-RACE-SETUP.md`; HUD package selection is in `src/hud_race.c`.

The Street X race-specific executable rules, including the nitrous restriction and any collision or scoring differences, have not been independently recovered here. The existing host restriction is not proof of retail parity.
# Race mode parity blockers

## Lap Knockout

The Quick Race options path at `0x4b405e–0x4b4081` forces three opponents
when the knockout flag is enabled. This establishes setup, not the race-time
elimination or exit policy. The port currently eliminates the least-progressed
survivor on a leader lap, breaks exact ties by entrant ID, and exits when the
player is eliminated or one car remains. The retail elimination trigger,
ranking/tie source, and player-exit transition still need their race controller
and callers identified before these provisional policies can be replaced.

## URL tournaments

The winner selection at `0x528737–0x52875c` compares entrant totals and has
an additional equal-total branch; the decoded player preference and points
flow are described in [Career payouts](CAREER-PAYOUTS.md). Career tournaments
follow the race record. In Quick Race the host's catalog wrapping into three
rounds remains provisional until the retail source that groups event IDs there
is traced.

## Street X

The Quick Race setup defaults to three opponents for non-URL modes at
`0x4b2c45–0x4b2c69`; the installed course IDs and option limits are listed
in [Quick Race setup](QUICK-RACE-SETUP.md). Those setup facts do not establish
Street X's race-time contact, nitrous, ranking, or finish rules. Their mode
controller and its dispatch from the race setup remain unidentified, so the
host's existing shared race handling has not been declared retail parity.
