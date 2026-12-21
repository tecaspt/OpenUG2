# Career race payouts and reputation (UB-40)

Evidence comes from PC retail 1.2 `speed2.nocd12.exe` (SHA-256
`f9dd86c054878ce6276beb07c1fd61874f7a1e4bf1f241b084c65b73e24168a7`) and
`GLOBAL/GLOBALB.BUN` (SHA-256
`07e1c37a2e5ba4b3e6a17b257e653409c31d5f0b3f9df3464aec36adbbced9d0`).
Addresses are virtual addresses from `objdump -d -Mintel`. Data offsets below
are file offsets. The first `0x80034A10` container starts at `0x751480`.

| Chunk | First row | Rows × stride | Fields used |
|---|---:|---:|---|
| `0x34A11` races | `0x753D94` | 224 × `0x88` | Type `+0x0F`, heats `+0x18`, purse `+0x30`, category `+0x34`, stage `+0x37` |
| `0x34A18` stages | `0x760F6C` | 6 × `0x50` | Index `+0x00`, outrun stake `+0x02`, photo style multiplier `+0x04` |
| `0x34A19` sponsors | `0x760E24` | 20 × `0x10` | Sponsor purse `+0x02`, signing cash `+0x0C` |

The chunk dispatch at `0x512C40` installs the race and sponsor arrays at
`0x512C8C` and `0x512D22`. The stage-array loader at `0x512A70` walks
`0x50`-byte rows. `0x500190` looks up stage rows by their first byte.
`0x514515` stores the stage row at offset `+0x100` in the stage state.

## Cash and result eligibility

- The bank is at career object `+0x7134` (`0x528A66` reads it, `0x514568`
  serializes it). The race award selector at `0x532E50` returns zero if
  the event or winning result is absent. `0x541497–0x5414A7` credits
  its return value. The winning-result check at `0x5287A0` uses first place
  for timed and drift races (`0x528900–0x528964`) and tournament points for
  multi-heat events (`0x5288D6`). The result initializer checks the
  persisted completion byte against 1 at `0x5330AA` and clears the award
  eligibility byte at `0x5330B6`. The bank and reputation write path
  checks that byte at `0x541425–0x541442`.
- Ordinary cash is the event's `+0x30` purse (`0x532E96`). Category 1
  (sponsor race) uses the current stage's signed contract `+0x02`
  (`0x532E73–0x532E90`), falling back to the row purse when unsigned.
  Signing itself adds contract `+0x0C` (`0x532CF0–0x532D2B`,
  `0x5417C1–0x5417D7`).
- Category 2 (URL) pays the event purse. The “Each URL Victory” field
  (node `0x7d8e1791`) is populated by `0x500A40`, which reads the first
  category 2 race's purse for the stage. The “Sponsor Race Purse” field
  (node `0x195d8d22`) reads contract `+0x02`. Both bindings are visible
  on the choice page at `0x495E8D–0x495EB6` and on the signed page at
  `0x4A545D–0x4A5486`. Neither field adds a second award.
- `0x513EB0–0x513F65` sums heat placement points from the table at
  `0x7F7B88` (indices 1–6 are **8, 6, 4, 3, 2, 1**).
  `0x528737–0x52875C` selects the highest total, preferring the player
  (entrant ID 0) on a tie. The bank write is per event, after the winner
  check. For example, Stage 2's `S2_URL_3` has heats 4701 and 4702,
  each four laps, and a single $1100 purse.

The installed career table has these purse values in dollars before
sponsor substitution.

| Stage | World race | Sponsor row | URL |
|---:|---|---:|---:|
| 0 | 200, 400 | — | — |
| 1 | 250 | — | — |
| 2 | 300, 750 | 1000 | 1100 |
| 3 | 350, 850 | 1500 | 1400 |
| 4 | 1200, 2200 | 8000 | 5000 |
| 5 | 2000, 4000, 10000 | 10000 | 7000 |

## Reputation

`0x513FE0` derives a margin from the first two ranked results. With a
positive runner-up metric, the timed margin is 100 × (1 − winner time /
runner-up time) at `0x5140C9–0x514112`. Drift uses scores and multi-heat URL
uses summed placement points. Both use 100 × (winner metric / runner-up
metric − 1) at `0x5140B2–0x5140C7`, `0x514020–0x514063` and
`0x514118–0x514122). The default margin is 100 at `0x514140` when the
runner-up metric is zero. A single-heat URL uses the timed calculation.

The selector at `0x512AE0` chooses an entry in the seven-row table at
`0x7F7AC8` (key, three float thresholds and three float awards, stride 28).
`0x512B50–0x512BFA` applies inclusive lower bounds.

| Race | Under first threshold | First threshold | Second threshold | Third threshold |
|---|---:|---:|---:|---:|
| Circuit, drag, sprint, Street X, URL | 0 | 1% → 100 | 2% → 200 | 5% → 300 |
| Drift | 0 | 10% → 100 | 20% → 200 | 30% → 300 |

`0x513430–0x513482` adds the award and increments the reputation sample
count in the **event's** stage, excluding `DDAY_EVENT_A` and
`DDAY_EVENT_B`. `0x5330D0` gates the results-screen award on a win and
calls the same bucket lookup. `0x4A4250–0x4A426F` rounds the displayed
integer with +0.5. Race row `+0x14` is 100 across the playable rows, but
the award path does not read it.

## Outrun and photo rewards

`0x5F84D7` dispatches the free-roam result to `0x541320`. Wins add the
active stage's signed 16-bit `+0x02` stake (`0x541368–0x54136C`).
Losses subtract the same stake and floor the bank at zero
(`0x5413AA–0x5413BA`). The stake by stage 0–5 is **100, 100, 100, 100,
250, 400**. This path does not call the race reputation calculator.

The separate cover-photo award handler at `0x541210` reads the cover
row's signed `+0x26` cash (500 on all 30 rows in `0x34A16`).
It adds the active stage's signed `+0x04` multiplier times the style
rating from `0x528410`, with +0.005 before truncation
(`0x541254–0x541284`). Stage multipliers are 0, 0, 100, 100, 100, 100.
The photo award flow is outside the race settlement port.

## Verification and limits

`make career-test` with `OPENUG2_DATA` checks the installed career
database against the executable-derived thresholds and checks cash for all 224
race rows.
Examples include Streetglow's $900 sponsor payout versus the $1000
row purse, the $1100 Stage 2 URL purse, and the $400 Stage 5 outrun stake.
The tests also cover second place, replay, and the loss floor.

Retail can synthesize an unfinished entrant's time. `0x607546` calls
`0x5F7EC0`, which uses the difference of two course progress-to-time
lookups when the player has a completed time (`0x5F7F6E–0x5F7FC3`).
The fallback divides elapsed time by the completed race fraction with a
0.01 floor (`0x5F7EDD–0x5F7F32`, `0x5F7FC7–0x5F7FDE`). These
estimated times are separate from the reputation award table. For ordinary
career results the port now projects unfinished entrants with the fallback
fraction rule at the results transition; the URL collector retains its inferred
30-second limit. It uses the existing drift scores for drift. The port retains the existing lifetime
reputation field and sponsor eligibility approximation for save compatibility.
Bank and reputation already present in saves are preserved. No game runs
were used for this trace.
