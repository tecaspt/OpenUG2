# Race mode parity investigation

Addresses refer to the retail PC 1.2 executable. Observed code and asset facts are distinguished from port approximations below; synthetic tests alone do not establish retail parity.

## Drift

The port scores through `rr_drift_step` (`src/race_rules.h`), banks on quiet or finish, cancels an unbanked chain on host fall-through recovery, and ranks by points. The row-0 arithmetic and multiplier controller are traced, but the host still approximates some inputs and scheduling; the collision boolean is not sufficient to reproduce retail wall cancellation. The bonus-zone producer remains unidentified. See `DRIFT-SCORING-TRACE.md` for the current address trace and limitations. `0x53f8a0–0x53f8c2` clears the opponent field for the downhill subtype; stadium drift uses the field builder. The drift HUD comes from `InGameDrift.bun`.

## Drag

`0x594f20–0x59501b` computes quality from the fitted per-gear optimum and a class-dependent window; the below-optimum ramp spans 0.95 of that window, and the narrow above-optimum interval ends in an over-rev result. At `0x594fc0–0x594fea`, positive shift samples are quantized. `0x4c73b6–0x4c748e` selects the good/perfect captions at quality 0.5, while `0x4c75d9–0x4c769a` handles short/over-rev. The sample lasts 0.5 seconds (`0x5a16c3–0x5a16e2`); the caption uses the authored `ZoomIn` animation in `HUD_Drag.fng` from `InGameDrag.bun`. English keys are `HUD_SHIFT_PERFECT`, `HUD_SHIFT_GOOD`, `HUD_SHIFT_SHORT` and `HUD_SHIFT_OVER`.

The host caption path uses `hud_race_drag_quality` and the fitted shift window (`src/main.c`); the separate physics `rr_drag_grade_value` still uses provisional fixed RPM thresholds and does not determine the HUD caption. The perfect-shift speed boost remains undecoded. Further detail is in `HUD-GAUGES.md`.

## Lap Knockout

The Quick Race options path at `0x4b4063–0x4b4081` sets three opponents when knockout is selected. `fet_race_options` implements that constraint. The host tracks the leading completed lap and calls `rr_knockout_lap` once per new lap; the last surviving car by progress is eliminated and the last survivor wins. `HUD_KNOCKED_OUT`-family language text is surfaced by the host. See `QUICK-RACE-SETUP.md` and `M7-RACE-RULES.md`.

The retail elimination, tie, and player-exit rules have not been identified; the port's rules and short-lived knockout notice remain inferred. `0x4b4068`, `0x4b3e14`, and `0x4b3903` concern the retail option controllers, not proof of elimination semantics (see `UPSTREAM-BUGS.md`).

## URL tournaments

The executable table at `0x7f7b8c` contains 32-bit place awards 8/6/4/3/2/1. The winner comparison at `0x528737–0x52875c` prefers the player on an equal top total. `rr_url_record` maintains points across heats and `rr_url_undo_last` removes a restarted heat's awards. The Quick Race host builds a three-course sequence from the selected URL course; this grouping and its 30-second finish grace remain inferred. Career URL heat grouping is separately authored in career data (see `CAREER-PAYOUTS.md`). The post-race assets include tournament standings and points captions (`InGameRace.bun`).

Retail Quick Race course grouping, finish timeout and non-player tie handling remain unverified; the points table and player-tie comparison do not establish them.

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
flow are described in [Career payouts](CAREER-PAYOUTS.md). The host's catalog
wrapping into three rounds and its 30-second finish grace remain provisional.
The blocker is the retail source that groups event IDs into a tournament and
its round progression/unfinished-entrant handling; the points table alone does
not determine either. The host retains its existing behavior until those paths
are traced.

## Street X

The Quick Race setup defaults to three opponents for non-URL modes at
`0x4b2c45–0x4b2c69`; the installed course IDs and option limits are listed
in [Quick Race setup](QUICK-RACE-SETUP.md). Those setup facts do not establish
Street X's race-time contact, nitrous, ranking, or finish rules. Their mode
controller and its dispatch from the race setup remain unidentified, so the
host's existing shared race handling has not been declared retail parity.
